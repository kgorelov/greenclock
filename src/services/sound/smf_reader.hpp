#pragma once

#include <cstddef>
#include <cstdint>

namespace services {

enum class MidiEventType : uint8_t {
    None = 0,
    NoteOn,
    NoteOff,
    ControlChange,
    ProgramChange,
    PitchBend,
    Tempo,
    EndOfTrack,
};

struct MidiEvent {
    MidiEventType type = MidiEventType::None;
    uint8_t channel = 0;
    uint8_t data0 = 0;
    uint8_t data1 = 0;
    uint32_t tempo_us_per_qn = 0;
};

struct TrackCursor {
    const uint8_t* data = nullptr;
    size_t length = 0;
    size_t pos = 0;
    uint64_t next_tick = 0;
    uint8_t running_status = 0;
    bool ended = true;
};

struct SmfHeader {
    uint16_t format = 0;
    uint16_t track_count = 0;
    uint16_t ppqn = 480;
};

/**
 * Zero-allocation Standard MIDI File (Format 0/1) header, chunk, VLQ, and
 * track-event decoder.
 */
class SmfReader {
public:
    static bool parse_file(const uint8_t* data,
                           size_t size,
                           SmfHeader& header_out,
                           TrackCursor* tracks_out,
                           size_t max_tracks,
                           uint16_t& parsed_tracks_out);

    static bool prime_track(TrackCursor& track);
    static MidiEvent read_next_event(TrackCursor& track);
};

}  // namespace services
