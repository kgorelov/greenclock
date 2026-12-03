#!/usr/bin/env python3
"""
Generates Standard MIDI File (SMF Format 1) binary arrays in
src/services/sound/midi_patterns.hpp for Pico-Clock-Green alarm melodies.

Each arrangement includes separate tracks for:
  - Track 0: Tempo / Meta
  - Track 1 (Channel 0, Program 80 Square Lead): Main Melody
  - Track 2 (Channel 1, Program 38 Synth Bass): Bassline
  - Track 3 (Channel 9, GM Percussion): Kick (36), Snare (38), Hi-Hat (42/46)
"""

from pathlib import Path
import struct

PPQN = 480

# MIDI Note Numbers
NOTE_MAP = {
    "C": 0, "C#": 1, "Db": 1, "D": 2, "D#": 3, "Eb": 3,
    "E": 4, "F": 5, "F#": 6, "Gb": 6, "G": 7, "G#": 8,
    "Ab": 8, "A": 9, "A#": 10, "Bb": 10, "B": 11,
}


def n(name: str) -> int:
    if len(name) >= 3 and name[1] in ("#", "b"):
        pc, octv = name[:2], int(name[2:])
    else:
        pc, octv = name[:1], int(name[1:])
    return (octv + 1) * 12 + NOTE_MAP[pc]


def vlq(value: int) -> bytes:
    buf = [value & 0x7F]
    value >>= 7
    while value > 0:
        buf.append((value & 0x7F) | 0x80)
        value >>= 7
    return bytes(reversed(buf))


def encode_track(events: list[tuple[int, bytes]]) -> bytes:
    """Encodes [(abs_tick, raw_msg_bytes), ...] into an MTrk chunk."""
    events_sorted = sorted(events, key=lambda item: item[0])
    payload = bytearray()
    prev_tick = 0
    for tick, msg in events_sorted:
        delta = max(0, tick - prev_tick)
        prev_tick = tick
        payload.extend(vlq(delta))
        payload.extend(msg)
    # End of Track meta event
    payload.extend(vlq(0))
    payload.extend(b"\xFF\x2F\x00")
    return b"MTrk" + struct.pack(">I", len(payload)) + bytes(payload)


def build_smf(bpm: float, tracks_events: list[list[tuple[int, bytes]]]) -> bytes:
    tempo_us = int(round(60_000_000.0 / bpm))
    tempo_bytes = tempo_us.to_bytes(3, "big")
    tempo_track = [(0, b"\xFF\x51\x03" + tempo_bytes)]

    all_tracks = [tempo_track] + tracks_events
    header = b"MThd" + struct.pack(">IHHH", 6, 1, len(all_tracks), PPQN)
    body = b"".join(encode_track(tr) for tr in all_tracks)
    return header + body


def seq_notes(
    channel: int,
    program: int | None,
    items: list[tuple[str | int | None, int, float, int]],
    start_tick: int = 0,
) -> list[tuple[int, bytes]]:
    """
    items: [(note_name_or_midi_or_None, duration_ticks, gate_ratio, velocity), ...]
    """
    events: list[tuple[int, bytes]] = []
    if program is not None:
        events.append((0, bytes([0xC0 | channel, program & 0x7F])))
    tick = start_tick
    for pitch, dur, gate, vel in items:
        if pitch is not None:
            midi_num = n(pitch) if isinstance(pitch, str) else int(pitch)
            gate_ticks = max(1, int(round(dur * gate)))
            events.append((tick, bytes([0x90 | channel, midi_num & 0x7F, vel & 0x7F])))
            events.append((tick + gate_ticks, bytes([0x80 | channel, midi_num & 0x7F, 0])))
        tick += dur
    return events


def make_pacman() -> bytes:
    # 100 BPM: 16th = 120 ticks, 32nd = 60, dotted-16th = 180, 8th = 240
    S = PPQN // 4       # 120 (16th = 150 ms)
    T32 = PPQN // 8     # 60  (32nd = 75 ms)
    D16 = S + T32       # 180 (dotted-16th = 225 ms)
    E = PPQN // 2       # 240 (8th = 300 ms)

    lead = [
        # Bar 1 (B major)
        ("B5", S, 0.78, 127), ("B6", S, 0.78, 127), ("F#6", S, 0.78, 125), ("D#6", S, 0.78, 125),
        ("B6", T32, 0.72, 124), ("F#6", D16, 0.80, 126), ("D#6", E, 0.82, 126),
        # Bar 2 (C major)
        ("C6", S, 0.78, 127), ("C7", S, 0.78, 127), ("G6", S, 0.78, 125), ("E6", S, 0.78, 125),
        ("C7", T32, 0.72, 124), ("G6", D16, 0.80, 126), ("E6", E, 0.82, 126),
        # Bar 3 (B major)
        ("B5", S, 0.78, 127), ("B6", S, 0.78, 127), ("F#6", S, 0.78, 125), ("D#6", S, 0.78, 125),
        ("B6", T32, 0.72, 124), ("F#6", D16, 0.80, 126), ("D#6", E, 0.82, 126),
        # Bar 4 (Chromatic rising turnaround + breathing rest)
        ("D#6", T32, 0.72, 122), ("E6", T32, 0.72, 122), ("F6", S, 0.78, 125),
        ("F6", T32, 0.72, 122), ("F#6", T32, 0.72, 122), ("G6", S, 0.78, 125),
        ("G6", T32, 0.72, 122), ("G#6", T32, 0.72, 122), ("A6", S, 0.78, 126),
        ("B6", E, 0.84, 127), (None, E * 2, 1.0, 0),
    ]

    bass = [
        # B major bar
        ("B3", E, 0.75, 112), ("F#3", E, 0.75, 108), ("B3", E, 0.75, 112), ("F#3", E, 0.75, 108),
        # C major bar
        ("C4", E, 0.75, 112), ("G3", E, 0.75, 108), ("C4", E, 0.75, 112), ("G3", E, 0.75, 108),
        # B major bar
        ("B3", E, 0.75, 112), ("F#3", E, 0.75, 108), ("B3", E, 0.75, 112), ("F#3", E, 0.75, 108),
        # Turnaround
        ("E3", E, 0.72, 110), ("F3", E, 0.72, 112), ("F#3", E, 0.75, 115), ("B3", E, 0.80, 118),
        (None, E * 2, 1.0, 0),
    ]

    K, SN, HH = 36, 38, 42
    drums: list[tuple[str | int | None, int, float, int]] = []
    # Leave bar 1 tick 0 clear of drum transient so lead onset shines, enter on beat 2
    drums.extend([(None, S, 1.0, 0), (HH, S, 0.5, 85), (SN, E, 0.5, 105),
                  (K, S, 0.5, 112), (HH, S, 0.5, 85), (SN, E, 0.5, 105)])
    for _ in range(2):
        drums.extend([(K, S, 0.5, 115), (HH, S, 0.5, 85), (SN, S, 0.5, 108), (HH, S, 0.5, 85),
                      (K, S, 0.5, 115), (HH, S, 0.5, 85), (SN, S, 0.5, 108), (HH, S, 0.5, 85)])
    drums.extend([(K, S, 0.5, 112), (HH, S, 0.5, 85), (K, S, 0.5, 112), (HH, S, 0.5, 85),
                  (SN, S, 0.5, 110), (SN, S, 0.5, 114), (K, E, 0.5, 118), (None, E * 2, 1.0, 0)])

    return build_smf(
        100.0,
        [
            seq_notes(0, 80, lead),
            seq_notes(1, 38, bass),
            seq_notes(9, None, drums),
        ],
    )


def make_tetris() -> bytes:
    # 150 BPM: quarter = 480, 8th = 240, dotted-quarter = 720, half = 960
    Q = PPQN
    E = PPQN // 2
    DQ = Q + E
    H = Q * 2

    lead = [
        # A1 (Bars 1-4)
        ("E6", Q, 0.85, 127), ("B5", E, 0.80, 124), ("C6", E, 0.80, 124),
        ("D6", Q, 0.85, 127), ("C6", E, 0.80, 124), ("B5", E, 0.80, 124),
        ("A5", Q, 0.85, 127), ("A5", E, 0.80, 124), ("C6", E, 0.80, 124),
        ("E6", Q, 0.85, 127), ("D6", E, 0.80, 124), ("C6", E, 0.80, 124),
        ("B5", DQ, 0.87, 127), ("C6", E, 0.80, 124), ("D6", Q, 0.85, 126), ("E6", Q, 0.85, 127),
        ("C6", Q, 0.85, 126), ("A5", Q, 0.85, 125), ("A5", Q, 0.85, 125), (None, Q, 1.0, 0),
        # A2 (Bars 5-8)
        (None, E, 1.0, 0), ("D6", Q, 0.85, 127), ("F6", E, 0.80, 125),
        ("A6", Q, 0.85, 127), ("G6", E, 0.80, 125), ("F6", E, 0.80, 125),
        ("E6", DQ, 0.87, 127), ("C6", E, 0.80, 124), ("E6", Q, 0.85, 127),
        ("D6", E, 0.80, 124), ("C6", E, 0.80, 124),
        ("B5", Q, 0.85, 126), ("B5", E, 0.80, 124), ("C6", E, 0.80, 124),
        ("D6", Q, 0.85, 126), ("E6", Q, 0.85, 127),
        ("C6", Q, 0.85, 126), ("A5", Q, 0.85, 125), ("A5", Q, 0.85, 125), (None, Q, 1.0, 0),
        # B Section (Bars 9-16)
        ("E6", H, 0.89, 127), ("C6", H, 0.89, 126),
        ("D6", H, 0.89, 127), ("B5", Q, 0.85, 125), ("C6", Q, 0.85, 125),
        ("A5", H, 0.89, 126), ("G#5", H, 0.89, 125), ("B5", Q, 0.85, 125), (None, Q, 1.0, 0),
        ("E6", H, 0.89, 127), ("C6", H, 0.89, 126),
        ("D6", H, 0.89, 127), ("B5", Q, 0.85, 125), ("C6", Q, 0.85, 125),
        ("E6", Q, 0.85, 127), ("A6", H, 0.89, 127), ("G#6", H, 0.89, 126), (None, Q + E, 1.0, 0),
    ]

    # Classic Russian oom-pah bassline across all 16 bars
    def oompah(root_lo: str, root_hi: str) -> list[tuple[str | int | None, int, float, int]]:
        return [
            (root_lo, E, 0.72, 114), (root_hi, E, 0.72, 108),
            (root_lo, E, 0.72, 112), (root_hi, E, 0.72, 108),
        ]

    bass: list[tuple[str | int | None, int, float, int]] = []
    # Bars 1-4: E7 - Am - E7 - Am
    bass += oompah("E3", "E4") + oompah("E3", "E4")
    bass += oompah("A3", "E4") + oompah("A3", "E4")
    bass += oompah("E3", "E4") + oompah("E3", "E4")
    bass += oompah("A3", "E4") + [("A3", Q, 0.75, 114), ("G#3", Q, 0.75, 110)]
    # Bars 5-8: Dm - Am - E7 - Am
    bass += oompah("D3", "A3") + oompah("D3", "A3")
    bass += oompah("C3", "G3") + oompah("C3", "G3")
    bass += oompah("B3", "E4") + oompah("E3", "E4")
    bass += oompah("A3", "E4") + [("A3", Q, 0.75, 114), (None, Q, 1.0, 0)]
    # Bars 9-16: B section (Am - C - G/B - E - Am - C - B/E - E)
    bass += oompah("A3", "E4") + oompah("A3", "E4")
    bass += oompah("G3", "D4") + oompah("G3", "D4")
    bass += oompah("A3", "E4") + oompah("E3", "E4") + oompah("E3", "E4") + [("E3", Q, 0.75, 110), (None, Q, 1.0, 0)]
    bass += oompah("A3", "E4") + oompah("A3", "E4")
    bass += oompah("G3", "D4") + oompah("G3", "D4")
    bass += oompah("A3", "E4") + oompah("A3", "E4") + oompah("E3", "E4") + [(None, Q + E, 1.0, 0)]

    K, SN, HH = 36, 38, 42
    drums: list[tuple[str | int | None, int, float, int]] = []
    # Bar 1 beat 1 rests so E6 attacks cleanly, then polka groove kicks in
    drums += [(None, Q, 1.0, 0), (SN, E, 0.5, 108), (HH, E, 0.5, 86),
              (K, E, 0.5, 115), (HH, E, 0.5, 86), (SN, E, 0.5, 108), (HH, E, 0.5, 86)]
    for bar in range(1, 16):
        if bar in (3, 7, 11):
            drums += [(K, Q, 0.5, 116), (SN, Q, 0.5, 110), (K, Q, 0.5, 115), (None, Q, 1.0, 0)]
        elif bar == 15:
            drums += [(K, Q, 0.5, 116), (SN, E, 0.5, 112), (SN, E, 0.5, 115),
                      (K, Q, 0.5, 118), (None, Q + E, 1.0, 0)]
        else:
            drums += [(K, E, 0.5, 115), (HH, E, 0.5, 86), (SN, E, 0.5, 108), (HH, E, 0.5, 86),
                      (K, E, 0.5, 115), (HH, E, 0.5, 86), (SN, E, 0.5, 108), (HH, E, 0.5, 86)]

    return build_smf(
        150.0,
        [
            seq_notes(0, 80, lead),
            seq_notes(1, 38, bass),
            seq_notes(9, None, drums),
        ],
    )


def make_mario() -> bytes:
    # 190 BPM: 8th = 240, quarter = 480, triplet-quarter = 320
    E = PPQN // 2       # 240 (~158 ms)
    Q = PPQN            # 480 (~316 ms)
    TQ = (PPQN * 2) // 3  # 320 (~210 ms)
    DQ = Q + E          # 720 (~474 ms)

    lead = [
        # Intro
        ("E6", E, 0.74, 127), ("E6", E, 0.74, 127), (None, E, 1.0, 0), ("E6", E, 0.74, 127),
        (None, E, 1.0, 0), ("C6", E, 0.74, 126), ("E6", Q, 0.78, 127),
        ("G6", Q, 0.78, 127), (None, Q, 1.0, 0), ("G5", Q, 0.78, 124), (None, Q, 1.0, 0),
        # Main Phrase A x2
        ("C6", Q, 0.78, 127), (None, E, 1.0, 0), ("G5", Q, 0.78, 125), (None, E, 1.0, 0),
        ("E5", Q, 0.78, 125), (None, E, 1.0, 0), ("A5", Q, 0.78, 126),
        ("B5", Q, 0.78, 126), ("Bb5", E, 0.76, 124), ("A5", Q, 0.78, 126),
        ("G5", TQ, 0.80, 125), ("E6", TQ, 0.80, 127), ("G6", TQ, 0.80, 127),
        ("A6", Q, 0.78, 127), ("F6", E, 0.76, 125), ("G6", E, 0.76, 126), (None, E, 1.0, 0),
        ("E6", Q, 0.78, 127), ("C6", E, 0.76, 125), ("D6", E, 0.76, 125),
        ("B5", Q, 0.78, 126), (None, E, 1.0, 0),

        ("C6", Q, 0.78, 127), (None, E, 1.0, 0), ("G5", Q, 0.78, 125), (None, E, 1.0, 0),
        ("E5", Q, 0.78, 125), (None, E, 1.0, 0), ("A5", Q, 0.78, 126),
        ("B5", Q, 0.78, 126), ("Bb5", E, 0.76, 124), ("A5", Q, 0.78, 126),
        ("G5", TQ, 0.80, 125), ("E6", TQ, 0.80, 127), ("G6", TQ, 0.80, 127),
        ("A6", Q, 0.78, 127), ("F6", E, 0.76, 125), ("G6", E, 0.76, 126), (None, E, 1.0, 0),
        ("E6", Q, 0.78, 127), ("C6", E, 0.76, 125), ("D6", E, 0.76, 125),
        ("B5", Q, 0.78, 126), (None, E, 1.0, 0),

        # Phrase B
        (None, Q, 1.0, 0), ("G6", E, 0.76, 127), ("F#6", E, 0.76, 125),
        ("F6", E, 0.76, 125), ("D#6", Q, 0.78, 126), ("E6", E, 0.76, 126), (None, E, 1.0, 0),
        ("G#5", E, 0.76, 122), ("A5", E, 0.76, 124), ("C6", E, 0.76, 126), (None, E, 1.0, 0),
        ("A5", E, 0.76, 124), ("C6", E, 0.76, 126), ("D6", E, 0.76, 126),
        (None, Q, 1.0, 0), ("G6", E, 0.76, 127), ("F#6", E, 0.76, 125),
        ("F6", E, 0.76, 125), ("D#6", Q, 0.78, 126), ("E6", E, 0.76, 126), (None, E, 1.0, 0),
        ("C7", Q, 0.78, 127), ("C7", E, 0.76, 126), ("C7", DQ, 0.82, 127),
        (None, Q * 2, 1.0, 0),
    ]

    bass: list[tuple[str | int | None, int, float, int]] = [
        # Intro D/G
        ("D4", E, 0.70, 112), ("D4", E, 0.70, 112), (None, E, 1.0, 0), ("D4", E, 0.70, 112),
        (None, E, 1.0, 0), ("D4", E, 0.70, 112), ("D4", Q, 0.75, 114),
        ("G4", Q, 0.75, 116), (None, Q, 1.0, 0), ("G3", Q, 0.75, 112), (None, Q, 1.0, 0),
    ]
    phrase_a_bass = [
        ("G3", Q, 0.75, 112), (None, E, 1.0, 0), ("E3", Q, 0.75, 110), (None, E, 1.0, 0),
        ("C3", Q, 0.75, 110), (None, E, 1.0, 0), ("F3", Q, 0.75, 112),
        ("G3", Q, 0.75, 112), ("F#3", E, 0.72, 110), ("F3", Q, 0.75, 112),
        ("E3", TQ, 0.75, 110), ("C4", TQ, 0.75, 112), ("E4", TQ, 0.75, 114),
        ("F4", Q, 0.75, 114), ("D4", E, 0.72, 112), ("E4", E, 0.72, 112), (None, E, 1.0, 0),
        ("C4", Q, 0.75, 112), ("A3", E, 0.72, 110), ("B3", E, 0.72, 110),
        ("G3", Q, 0.75, 112), (None, E, 1.0, 0),
    ]
    bass += phrase_a_bass + phrase_a_bass + [
        # Phrase B bass
        ("C4", Q, 0.75, 114), ("E4", E, 0.72, 112), (None, E, 1.0, 0),
        ("G4", Q, 0.75, 114), ("C4", Q, 0.75, 112), ("C4", E, 0.72, 110),
        ("F4", Q, 0.75, 114), ("C4", Q, 0.75, 112), ("C4", Q, 0.75, 112), ("F4", E, 0.72, 112),
        ("C4", Q, 0.75, 114), ("E4", E, 0.72, 112), (None, E, 1.0, 0),
        ("G4", Q, 0.75, 114), ("C4", Q, 0.75, 112), ("G4", E, 0.72, 114),
        ("G3", Q, 0.75, 112), ("G3", E, 0.72, 110), ("C4", DQ, 0.80, 116),
        (None, Q * 2, 1.0, 0),
    ]

    K, SN, HH = 36, 38, 42
    # Sum total lead ticks to align drums nicely
    total_lead_ticks = sum(item[1] for item in lead)
    drums: list[tuple[str | int | None, int, float, int]] = [
        (None, Q, 1.0, 0), (HH, E, 0.5, 86), (SN, E, 0.5, 108),
        (None, E, 1.0, 0), (HH, E, 0.5, 86), (K, Q, 0.5, 116),
        (K, Q, 0.5, 116), (None, Q, 1.0, 0), (SN, Q, 0.5, 110), (None, Q, 1.0, 0),
    ]
    used_ticks = sum(item[1] for item in drums)
    groove_end = total_lead_ticks - (Q * 2)
    while used_ticks + Q <= groove_end:
        drums.extend([(K, E, 0.5, 114), (HH, E, 0.5, 84), (SN, E, 0.5, 108), (HH, E, 0.5, 84)])
        used_ticks += Q * 2
    if total_lead_ticks > used_ticks:
        drums.append((None, total_lead_ticks - used_ticks, 1.0, 0))

    return build_smf(
        190.0,
        [
            seq_notes(0, 81, lead),  # LeadPulse
            seq_notes(1, 38, bass),  # SynthBass
            seq_notes(9, None, drums),
        ],
    )


def make_mortalkombat() -> bytes:
    # 139 BPM: 8th = 240, dotted-8th = 360, 16th = 120 (1920 ticks = 4/4 bar)
    E = PPQN // 2       # 240 (~216 ms)
    DE = E + PPQN // 4  # 360 (~324 ms)
    S = PPQN // 4       # 120 (~108 ms)

    lead = [
        # Section A: Bar 1 (A minor)
        ("A5", E, 0.76, 127), ("A5", E, 0.76, 127), ("C6", E, 0.76, 127), ("A5", E, 0.76, 127),
        ("D6", E, 0.76, 127), ("A5", E, 0.76, 127), ("E6", E, 0.76, 127), ("D6", E, 0.76, 127),
        # Bar 2 (C major)
        ("C6", E, 0.76, 127), ("C6", E, 0.76, 127), ("E6", E, 0.76, 127), ("C6", E, 0.76, 127),
        ("G6", E, 0.76, 127), ("C6", E, 0.76, 127), ("E6", E, 0.76, 127), ("C6", E, 0.76, 127),
        # Bar 3 (G major)
        ("G5", E, 0.76, 126), ("G5", E, 0.76, 126), ("B5", E, 0.76, 126), ("G5", E, 0.76, 126),
        ("C6", E, 0.76, 127), ("G5", E, 0.76, 126), ("D6", E, 0.76, 127), ("C6", E, 0.76, 127),
        # Bar 4 (F major)
        ("F5", E, 0.76, 126), ("F5", E, 0.76, 126), ("A5", E, 0.76, 126), ("F5", E, 0.76, 126),
        ("C6", E, 0.76, 127), ("F5", E, 0.76, 126), ("C6", E, 0.76, 127), ("B5", E, 0.76, 126),
        # Section B: Bar 5 (A minor)
        ("A5", DE, 0.80, 127), ("A5", DE, 0.80, 127), ("A5", E, 0.76, 127),
        ("C6", E, 0.76, 127), ("D6", E, 0.76, 127), ("C6", E, 0.76, 127), ("B5", E, 0.76, 127),
        # Bar 6 (C major)
        ("C6", DE, 0.80, 127), ("C6", DE, 0.80, 127), ("C6", E, 0.76, 127),
        ("E6", E, 0.76, 127), ("G6", E, 0.76, 127), ("E6", E, 0.76, 127), ("D6", E, 0.76, 127),
        # Bar 7 (G major)
        ("B5", DE, 0.80, 127), ("B5", DE, 0.80, 127), ("B5", E, 0.76, 127),
        ("C6", E, 0.76, 127), ("D6", E, 0.76, 127), ("C6", E, 0.76, 127), ("B5", E, 0.76, 127),
        # Bar 8 (F major -> E-minor 16th turnaround + loop rest)
        ("A5", DE, 0.80, 127), ("A5", DE, 0.80, 127), ("A5", E, 0.76, 127),
        ("F5", E, 0.76, 126), ("G5", E, 0.76, 126),
        ("E5", S, 0.72, 125), ("G5", S, 0.72, 125), ("B5", S, 0.72, 126), ("E6", S, 0.75, 127),
        (None, E * 3, 1.0, 0),
    ]

    # Driving 8th-note techno octave bassline
    def tech_bass(lo: str, hi: str) -> list[tuple[str | int | None, int, float, int]]:
        return [(lo, E, 0.72, 114), (hi, E, 0.68, 108)] * 4

    bass = (
        tech_bass("A3", "A4") +
        tech_bass("C4", "C5") +
        tech_bass("G3", "G4") +
        tech_bass("F3", "F4") +
        tech_bass("A3", "A4") +
        tech_bass("C4", "C5") +
        tech_bass("G3", "G4") +
        [( "F3", E, 0.72, 114), ("F4", E, 0.68, 108), ("F3", E, 0.72, 114), ("F4", E, 0.68, 108),
         ("F3", E, 0.72, 114), ("G3", E, 0.72, 114), ("E3", E * 2, 0.75, 116), (None, E * 3, 1.0, 0)]
    )

    K, SN, HH = 36, 38, 42
    # Bar 1 starts clean on Lead A5 at tick 0 (drums enter on beat 2) for crisp riff opening
    drums: list[tuple[str | int | None, int, float, int]] = [
        (None, E * 2, 1.0, 0), (SN, E, 0.5, 112), (HH, E, 0.5, 86),
        (K, E, 0.5, 118), (HH, E, 0.5, 86), (SN, E, 0.5, 112), (HH, E, 0.5, 86),
    ]
    # Bars 2-7: four-on-the-floor techno beat
    for _ in range(6):
        drums.extend([
            (K, E, 0.5, 120), (HH, E, 0.5, 88),
            (K, E, 0.5, 116), (SN, E, 0.5, 112),
            (K, E, 0.5, 120), (HH, E, 0.5, 88),
            (K, E, 0.5, 116), (SN, E, 0.5, 114),
        ])
    # Bar 8 turnaround + rest
    drums.extend([
        (K, E, 0.5, 120), (HH, E, 0.5, 88), (K, E, 0.5, 116), (SN, E, 0.5, 112),
        (K, E, 0.5, 120), (SN, S, 0.5, 114), (SN, S, 0.5, 116),
        (K, E * 2, 0.5, 120), (None, E * 3, 1.0, 0),
    ])

    return build_smf(
        139.0,
        [
            seq_notes(0, 80, lead),
            seq_notes(1, 38, bass),
            seq_notes(9, None, drums),
        ],
    )


def format_cpp_array(name: str, data: bytes) -> str:
    lines = [f"inline constexpr std::array<uint8_t, {len(data)}> {name} = {{{{"]
    for i in range(0, len(data), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in data[i : i + 16])
        lines.append(f"    {chunk},")
    lines.append("}};")
    return "\n".join(lines)


def main() -> None:
    patterns = [
        ("kPacmanMidi", make_pacman()),
        ("kTetrisMidi", make_tetris()),
        ("kMarioMidi", make_mario()),
        ("kMortalKombatMidi", make_mortalkombat()),
    ]
    out_path = Path(__file__).resolve().parent.parent / "src/services/sound/midi_patterns.hpp"
    parts = [
        "#pragma once",
        "",
        "#include <array>",
        "#include <cstdint>",
        "",
        "// Auto-generated by tools/gen_midi_patterns.py (Standard MIDI File Format 1).",
        "namespace services::sound_patterns {",
        "",
    ]
    for name, blob in patterns:
        parts.append(format_cpp_array(name, blob))
        parts.append("")
    parts.append("}  // namespace services::sound_patterns")
    parts.append("")
    out_path.write_text("\n".join(parts), encoding="utf-8")
    for name, blob in patterns:
        print(f"Generated {name}: {len(blob)} bytes")


if __name__ == "__main__":
    main()
