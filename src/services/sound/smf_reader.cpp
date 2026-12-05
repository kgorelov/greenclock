#include "services/sound/smf_reader.hpp"

#include <algorithm>
#include <cstring>

namespace services {

namespace {

uint16_t read_be16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t read_be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

bool read_vlq(const uint8_t* data, size_t len, size_t& pos, uint32_t& out) {
    uint32_t value = 0;
    for (uint8_t i = 0; i < 4; ++i) {
        if (pos >= len) {
            return false;
        }
        const uint8_t byte = data[pos++];
        value = (value << 7) | (byte & 0x7Fu);
        if ((byte & 0x80u) == 0) {
            out = value;
            return true;
        }
    }
    return false;
}

uint8_t midi_event_data_bytes(uint8_t status_hi) {
    switch (status_hi) {
        case 0xC0:
        case 0xD0:
            return 1;
        case 0x80:
        case 0x90:
        case 0xA0:
        case 0xB0:
        case 0xE0:
            return 2;
        default:
            return 0;
    }
}

MidiEvent read_meta_event(TrackCursor& track) {
    if (track.pos >= track.length) {
        track.ended = true;
        return {MidiEventType::EndOfTrack};
    }
    const uint8_t meta_type = track.data[track.pos++];
    uint32_t meta_len = 0;
    if (!read_vlq(track.data, track.length, track.pos, meta_len) ||
        track.pos + meta_len > track.length) {
        track.ended = true;
        return {MidiEventType::EndOfTrack};
    }

    MidiEvent ev{};
    if (meta_type == 0x2Fu) {
        track.ended = true;
        ev.type = MidiEventType::EndOfTrack;
    } else if (meta_type == 0x51u && meta_len == 3) {
        const uint8_t* p = track.data + track.pos;
        const uint32_t us = (static_cast<uint32_t>(p[0]) << 16) |
                            (static_cast<uint32_t>(p[1]) << 8) |
                            static_cast<uint32_t>(p[2]);
        ev.type = MidiEventType::Tempo;
        ev.tempo_us_per_qn = std::max<uint32_t>(us, 10'000u);
    }
    track.pos += meta_len;
    return ev;
}

}  // namespace

bool SmfReader::parse_file(const uint8_t* data,
                           size_t size,
                           SmfHeader& header_out,
                           TrackCursor* tracks_out,
                           size_t max_tracks,
                           uint16_t& parsed_tracks_out) {
    parsed_tracks_out = 0;
    if (data == nullptr || tracks_out == nullptr || size < 14) {
        return false;
    }
    if (std::memcmp(data, "MThd", 4) != 0) {
        return false;
    }

    const uint32_t header_len = read_be32(data + 4);
    if (header_len < 6 || (8u + header_len) > size) {
        return false;
    }

    const uint16_t format = read_be16(data + 8);
    const uint16_t num_tracks = read_be16(data + 10);
    const uint16_t division = read_be16(data + 12);
    if ((format != 0 && format != 1) || num_tracks == 0 ||
        (division & 0x8000u) != 0 || division == 0) {
        return false;
    }

    size_t offset = 8u + header_len;
    uint16_t parsed_tracks = 0;
    while (offset + 8 <= size && parsed_tracks < max_tracks) {
        const uint32_t chunk_len = read_be32(data + offset + 4);
        offset += 8;
        if (offset + chunk_len > size) {
            return false;
        }
        if (std::memcmp(data + offset - 8, "MTrk", 4) == 0) {
            TrackCursor& tr = tracks_out[parsed_tracks++];
            tr = TrackCursor{};
            tr.data = data + offset;
            tr.length = chunk_len;
            tr.ended = false;
        }
        offset += chunk_len;
    }

    if (parsed_tracks == 0) {
        return false;
    }

    header_out = {format, num_tracks, division};
    parsed_tracks_out = parsed_tracks;
    return true;
}

bool SmfReader::prime_track(TrackCursor& track) {
    if (track.ended || track.pos >= track.length) {
        track.ended = true;
        return false;
    }
    uint32_t delta = 0;
    if (!read_vlq(track.data, track.length, track.pos, delta)) {
        track.ended = true;
        return false;
    }
    track.next_tick += delta;
    return true;
}

MidiEvent SmfReader::read_next_event(TrackCursor& track) {
    if (track.pos >= track.length) {
        track.ended = true;
        return {MidiEventType::EndOfTrack};
    }

    uint8_t status = track.data[track.pos];
    if ((status & 0x80u) != 0) {
        ++track.pos;
        if (status < 0xF0u) {
            track.running_status = status;
        } else if (status == 0xF0u || status == 0xF7u) {
            track.running_status = 0;
        }
    } else {
        if (track.running_status == 0) {
            track.ended = true;
            return {MidiEventType::EndOfTrack};
        }
        status = track.running_status;
    }

    if (status == 0xFFu) {
        return read_meta_event(track);
    }

    if (status == 0xF0u || status == 0xF7u) {
        uint32_t sysex_len = 0;
        if (!read_vlq(track.data, track.length, track.pos, sysex_len) ||
            track.pos + sysex_len > track.length) {
            track.ended = true;
            return {MidiEventType::EndOfTrack};
        }
        track.pos += sysex_len;
        return {};
    }

    const uint8_t hi = static_cast<uint8_t>(status & 0xF0u);
    const uint8_t ch = static_cast<uint8_t>(status & 0x0Fu);
    const uint8_t n_data = midi_event_data_bytes(hi);
    if (n_data == 0 || track.pos + n_data > track.length) {
        track.ended = true;
        return {MidiEventType::EndOfTrack};
    }

    const uint8_t d0 = track.data[track.pos++];
    const uint8_t d1 = (n_data > 1) ? track.data[track.pos++] : 0;

    switch (hi) {
        case 0x80:
            return {MidiEventType::NoteOff, ch, d0, d1, 0};
        case 0x90:
            return {d1 == 0 ? MidiEventType::NoteOff : MidiEventType::NoteOn, ch, d0, d1, 0};
        case 0xB0:
            return {MidiEventType::ControlChange, ch, d0, d1, 0};
        case 0xC0:
            return {MidiEventType::ProgramChange, ch, d0, 0, 0};
        case 0xE0:
            return {MidiEventType::PitchBend, ch, d0, d1, 0};
        default:
            return {};
    }
}

}  // namespace services
