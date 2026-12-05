The MIDI synthesizer supports 10 built-in instruments (patches), and the 4 built-in MIDI melodies currently use 6 of them (5 per song).
──────
1. Supported Instruments (10 Total)
Defined in enum class PatchId in src/services/sound/synth_patch.hpp:13-24 and kPatches[] in src/services/sound/synth_patch.cpp:91-102:

 PatchId            │ Name        │ Osc Mode             │ Role / Mapping
────────────────────┼─────────────┼──────────────────────┼────────────────────────────────────────────────────────
 0 LeadSquare       │ lead_square │ Pulse                │ Default on Ch 0/3..8/10..15; GM program 80 or fallback
 1 LeadPulse        │ lead_pulse  │ Pulse                │ Default on Ch 1; GM programs 81..86
 2 SynthBass        │ synth_bass  │ Pulse (is_bass)      │ Default on Ch 2; GM programs 32..39, 87
 3 Pluck            │ pluck       │ Pulse                │ GM programs 0..31, 40..47, 104..111
 4 Pad              │ pad         │ Pulse                │ GM programs 48..55, 88..95
 5 DrumKick         │ drum_kick   │ SweepDown (is_bass)  │ Ch 9 notes 35, 36
 6 DrumSnare        │ drum_snare  │ Noise                │ Ch 9 notes 37..40
 7 DrumHiHatClosed  │ drum_hat_c  │ Noise                │ Ch 9 fallback for unmapped drum notes (e.g. 42)
 8 DrumHiHatOpen    │ drum_hat_o  │ Noise                │ Ch 9 notes 46, 49, 51, 52, 55, 57, 59
 9 DrumTom          │ drum_tom    │ SweepDown            │ Ch 9 notes 41, 43, 45, 47, 48, 50

(Channel 9 is always percussion; notes below ~247 Hz on melodic channels are octave-folded upward by midi_note_to_freq_hz in src/services/sound/synth_patch.cpp:197-231
so basslines stay audible on the piezo.)
──────
2. How Instruments Are Configured
Currently, patch definitions live in compile-time constexpr tables in src/services/sound/synth_patch.cpp:91-102 using make_pulse_patch(), make_sweep_drum(), and
make_noise_drum(). Each SynthPatch in src/services/sound/synth_patch.hpp:26-60 exposes four parameter groups:
1. Oscillator & Multiplexer Priority
    • osc_mode: Pulse (pitched square/PWM), SweepDown (linear sweep sweep_start_hz -> sweep_end_hz over sweep_ms), or Noise (xorshift32 frequency jitter in
    [sweep_start_hz, sweep_end_hz)).
    • priority: Ranks competing voices in src/services/sound/voice_pool.cpp:166-246. Drums interrupt melodic notes; held is_bass voices time-slice with leads (0..43 ms
    lead / 44..63 ms bass per 64 ms cycle); multiple leads arpeggiate every 32 ms.
2. Pitch Expression (Pulse mode)
    • shimmer_depth, shimmer_period_ms: Triangle-wave PWM duty modulation (+/-shimmer_depth%).
    • freq_compensate_duty: Averages filter duty with compensated_note_duty(freq_hz) (66..92%) to counter piezo loudness rolloff at high frequencies.
4. ADSR Envelope (SynthEnvelope)
    • attack_ms, decay_ms, sustain_pct (0..100), release_ms, and max_duration_ms (0 = hold until Note Off; >0 = one-shot drum gate).


Runtime / MIDI & CLI controls already supported without rebuilding:

• Inside MIDI streams (src/services/sound/voice_pool.cpp:20-51): Program Change (0xC0), Note Velocity (0x90), CC1 Modulation (0xB0 1), CC7 Channel Volume (0xB0 7), and
Pitch Bend (0xE0, ±200 cents).
• Over serial CLI: settings sounds diag env <none|duty|burst> switches how SoundEngine maps the envelope onto piezo PWM duty in
src/services/sound/sound_engine.cpp:211-260 (above the ~195 us turn-on pulse threshold), and settings sounds play <5..8> / diag ... let you audition changes immediately.
──────
3. Instruments Used by Our MIDI Files

Per tools/gen_midi_patterns.py:6-11 (which generates src/services/sound/midi_patterns.hpp), every song uses 5 instruments (2 melodic + 3 drums), totaling 6 distinct
patches across all 4 songs:

• pacman, tetris, mortalkombat:
    • Ch 0 (Program 80) -> LeadSquare
    • Ch 1 (Program 38) -> SynthBass
    • Ch 9 (Notes 36, 38, 42) -> DrumKick, DrumSnare, DrumHiHatClosed
• mario:
    • Ch 0 (Program 81) -> LeadPulse
    • Ch 1 (Program 38) -> SynthBass
    • Ch 9 (Notes 36, 38, 42) -> DrumKick, DrumSnare, DrumHiHatClosed


Unused in the current songs (4 patches): Pluck, Pad, DrumHiHatOpen, and DrumTom.
