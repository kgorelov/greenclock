#include <array>
#include <cassert>
#include <cstdio>

#include "services/sound/smf_reader.hpp"

namespace {

using services::MidiEvent;
using services::MidiEventType;
using services::SmfHeader;
using services::SmfReader;
using services::TrackCursor;

void test_malformed_and_truncated_headers_rejected() {
    SmfHeader hdr{};
    std::array<TrackCursor, 4> tracks{};
    uint16_t parsed = 0;

    assert(!SmfReader::parse_file(nullptr, 32, hdr, tracks.data(), tracks.size(), parsed));

    static constexpr uint8_t kTooShort[] = {'M', 'T', 'h', 'd', 0, 0, 0, 6};
    assert(!SmfReader::parse_file(kTooShort, sizeof(kTooShort), hdr, tracks.data(), tracks.size(), parsed));

    static constexpr uint8_t kWrongMagic[] = {'R', 'I', 'F', 'F', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96};
    assert(!SmfReader::parse_file(kWrongMagic, sizeof(kWrongMagic), hdr, tracks.data(), tracks.size(), parsed));

    // Format 2 is unsupported
    static constexpr uint8_t kFmt2[] = {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 2, 0, 1, 0, 96};
    assert(!SmfReader::parse_file(kFmt2, sizeof(kFmt2), hdr, tracks.data(), tracks.size(), parsed));

    // SMPTE division bit (0x8000) or 0 division rejected
    static constexpr uint8_t kSmpte[] = {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x80, 24};
    assert(!SmfReader::parse_file(kSmpte, sizeof(kSmpte), hdr, tracks.data(), tracks.size(), parsed));

    // Truncated MTrk chunk length exceeds buffer
    static constexpr uint8_t kTruncChunk[] = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96,
        'M', 'T', 'r', 'k', 0, 0, 0, 20, 0x00, 0xFF, 0x2F, 0x00,
    };
    assert(!SmfReader::parse_file(kTruncChunk, sizeof(kTruncChunk), hdr, tracks.data(), tracks.size(), parsed));

    // Header only with no MTrk chunks
    static constexpr uint8_t kNoTracks[] = {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96};
    assert(!SmfReader::parse_file(kNoTracks, sizeof(kNoTracks), hdr, tracks.data(), tracks.size(), parsed));
}

void test_vlq_running_status_sysex_tempo_and_truncation() {
    // 2-byte VLQ (0x81 0x00 = 128), Tempo meta (0x51 = 400000 us/qn), SysEx skip,
    // ProgramChange, NoteOn, running-status NoteOn with vel=0 (NoteOff), EndOfTrack.
    static constexpr uint8_t kMidi[] = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 120,
        'M', 'T', 'r', 'k', 0, 0, 0, 28,
        0x00, 0xFF, 0x51, 0x03, 0x06, 0x1A, 0x80,  // Tempo = 400000 us/qn
        0x00, 0xF0, 0x03, 0x7E, 0x7F, 0x09,        // SysEx (clears running status)
        0x00, 0xC0, 80,                            // Program 80 on ch 0
        0x81, 0x00, 0x90, 69, 100,                 // Delta 128: NoteOn A4 vel=100
        0x10, 69, 0,                               // Delta 16 (running status 0x90): NoteOff A4
        0x00, 0xFF, 0x2F, 0x00,                    // EndOfTrack
    };

    SmfHeader hdr{};
    std::array<TrackCursor, 2> tracks{};
    uint16_t parsed = 0;
    assert(SmfReader::parse_file(kMidi, sizeof(kMidi), hdr, tracks.data(), tracks.size(), parsed));
    assert(parsed == 1 && hdr.ppqn == 120);

    TrackCursor& tr = tracks[0];
    assert(SmfReader::prime_track(tr) && tr.next_tick == 0);
    const MidiEvent e0 = SmfReader::read_next_event(tr);
    assert(e0.type == MidiEventType::Tempo && e0.tempo_us_per_qn == 400'000u);

    assert(SmfReader::prime_track(tr));
    const MidiEvent e1 = SmfReader::read_next_event(tr);
    assert(e1.type == MidiEventType::None);  // SysEx skipped cleanly

    assert(SmfReader::prime_track(tr));
    const MidiEvent e2 = SmfReader::read_next_event(tr);
    assert(e2.type == MidiEventType::ProgramChange && e2.channel == 0 && e2.data0 == 80);

    assert(SmfReader::prime_track(tr) && tr.next_tick == 128);
    const MidiEvent e3 = SmfReader::read_next_event(tr);
    assert(e3.type == MidiEventType::NoteOn && e3.data0 == 69 && e3.data1 == 100);

    assert(SmfReader::prime_track(tr) && tr.next_tick == 144);
    const MidiEvent e4 = SmfReader::read_next_event(tr);
    assert(e4.type == MidiEventType::NoteOff && e4.data0 == 69);

    assert(SmfReader::prime_track(tr));
    const MidiEvent e5 = SmfReader::read_next_event(tr);
    assert(e5.type == MidiEventType::EndOfTrack && tr.ended);

    // Truncated event inside track ends track safely without out-of-bounds read.
    static constexpr uint8_t kBadTrackData[] = {0x90, 60};  // Missing velocity
    TrackCursor bad_tr{kBadTrackData, sizeof(kBadTrackData), 0, 0, 0, false};
    const MidiEvent e_bad = SmfReader::read_next_event(bad_tr);
    assert(e_bad.type == MidiEventType::EndOfTrack && bad_tr.ended);

    // Unterminated 5-byte VLQ fails prime_track cleanly.
    static constexpr uint8_t kBadVlq[] = {0x81, 0x81, 0x81, 0x81, 0x00};
    TrackCursor bad_vlq_tr{kBadVlq, sizeof(kBadVlq), 0, 0, 0, false};
    assert(!SmfReader::prime_track(bad_vlq_tr) && bad_vlq_tr.ended);
}

}  // namespace

int main() {
    test_malformed_and_truncated_headers_rejected();
    test_vlq_running_status_sysex_tempo_and_truncation();

    std::printf("All SmfReader tests passed.\n");
    return 0;
}
