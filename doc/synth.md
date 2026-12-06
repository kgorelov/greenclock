  Implemented the CLI sound menu reorganization and added the interactive /system/sounds/synth, /system/sounds/patch, and /system/sounds/midi tools.

  Changes Summary

  1. Menu Reorganization (src/cli/cli_types.hpp, src/cli/cli_schema.cpp)
      • Moved /settings/sounds (list, play, stop, diag) to /system/sounds (DirId::SystemSounds).
      • Moved /settings/sounds/sound and /settings/sounds/volume to /settings/alarm/sound and /settings/alarm/volume (DirId::SettingsAlarm), and updated /settings get and
      /settings export accordingly.
  2. Live Patch Tweaking & Factory Reset (src/services/sound/synth_patch.hpp, src/services/sound/synth_patch.cpp, src/cli/cli_modes.cpp:350-433)
      • Backed the 10 SynthPatch presets (lead_square..drum_tom) with runtime storage initialized from constexpr kDefaultPatches, adding get_mutable_synth_patch,
      reset_synth_patch, reset_all_synth_patches, and parse_patch_id.
      • Exposed /system/sounds/patch with list, select <0..9|name>, play [<patch>], reset [all|<patch>], stop, plus get/set fields (active, osc-mode, priority, sweep-
      start, sweep-end, sweep-ms, scoop, scoop-ms, vib-depth, vib-delay, vib-period, duty-start, duty-sustain, filter-ms, shimmer-depth, shimmer-ms, attack, decay,
      sustain, release, max-dur, freq-comp, is-bass) with Tab completion (src/cli/cli_completer.cpp:98-108).
      • set under /system/sounds/patch and /system/sounds/synth modifies runtime state in-memory without writing flash.
  3. Human-Readable Synth Playback & Hexdump MIDI Player (src/cli/sound_lab.hpp, src/cli/sound_lab.cpp, src/services/sound/sound_service.cpp:67-84,
  src/services/tty_cli.cpp)
      • /system/sounds/synth: encodes space-separated note tokens (A4, F#5, Bb3, -/r rests, optional :ms duration) into a persistent Format 0 SMF buffer (1024 bytes) for
      SoundService::play_preview_midi using the active patch (set patch=... note-ms=... velocity=...). Works with play <notes...> or direct shorthand (C5 E5 G5:400 -:200).
      • Updated src/cli/cli_parser.cpp:53-59 and src/cli/cli_parser.hpp:12-16 so # comments only start at token boundaries (allowing sharp notes like F#4) and raised
      TokenStream::kMaxTokens to 48.
      • /system/sounds/midi: supports inline hex (play <hex> or direct hex tokens) and multi-line paste (paste or play with no args, ending on . or empty line, Ctrl-C to
      cancel) into a fixed 4096-byte buffer (CliMode::MidiHexPaste), ignoring whitespace, commas/colons/semicolons, and 0x prefixes.
      • Added parse_i32_range in domain:: for signed range parsing.
  4. Tests & Build Config (CMakeLists.txt, tests/CMakeLists.txt, tests/test_tty_cli.cpp, tests/test_cli_completer.cpp)
      • Updated CLI/completer tests for the moved /settings/alarm and /system/sounds paths and added test_patch_menu, test_synth_menu, and test_midi_menu.


  Verification

  • ./test.sh: 14/14 host unit tests passed under ASan/UBSan (0 failures).
  • ./build.sh: pico_clock_green RP2040 firmware target built cleanly.
  • Checked src/, tests/, and CMakeLists.txt with rg -n "[[:blank:]]+$": no trailing whitespace found.




  Here are practical examples for the reorganized menus and the new sound experimentation commands (configured in src/cli/cli_schema.cpp and src/cli/sound_lab.cpp). Tab
  completion and prefix matching (sys → system, pa → patch, sel → select, etc.) work throughout.
  ──────
  1. Reorganized Alarm & System Sound Menus

    # Alarm volume and melody settings (persisted to flash)
    /settings/alarm get
    /settings/alarm set volume=60 sound=tetris
    /settings export

    # Built-in melody playback & PWM hardware diagnostics (no flash write)
    /system/sounds list
    /system/sounds play tetris
    /system/sounds stop
    /system/sounds diag sweep 1800 3200 400 100
    /system/sounds diag env burst
  ──────
  2. Tweaking Synth Patches (/system/sounds/patch)

  Patch edits take effect immediately for /system/sounds/synth, /system/sounds/midi, and built-in MIDI melodies (pacman, tetris, mario, mortalkombat), and are kept in RAM
  (no flash wear).
    # Enter the patch menu
    /system/sounds/patch

    # List all 10 patches (* marks the currently active one)
    list

    # Inspect current parameters of the active patch
    get

    # Switch to 'pluck' and audition its default sound
    select pluck
    play

    # Tweak ADSR envelope, PWM duty filter, vibrato, and frequency compensation
    set attack=4 decay=260 sustain=20 release=45
    set duty-start=75 duty-sustain=30 filter-ms=180
    set shimmer-depth=8 shimmer-ms=45 freq-comp=off

    # Audition the updated 'pluck', or test with a full built-in song
    play
    /system/sounds play tetris

    # Switch to another patch and adjust it on one line (fields apply left-to-right)
    set active=synth_bass attack=2 decay=140 sustain=60 scoop=-15 scoop-ms=18

    # Try turning a kick drum deeper and punchier
    select drum_kick
    set sweep-start=680 sweep-end=180 sweep-ms=38 max-dur=45
    play

    # Reset only the active patch back to compile-time defaults
    reset

    # Or reset a specific patch, or all 10 patches at once
    reset pluck
    reset all
  Editable fields:

  • Selection / mode: active, osc-mode (pulse, sweep, noise), priority (0..10), is-bass (on/off), freq-comp (on/off)
  • Pitch / sweep / modulation: sweep-start, sweep-end (0..20000 Hz), sweep-ms (0..5000), scoop (-127..127 permille), scoop-ms (0..1000), vib-depth (0..255), vib-delay
  (0..5000), vib-period (0..5000)
  • Duty filter / shimmer: duty-start (0..100), duty-sustain (0..100), filter-ms (0..5000), shimmer-depth (0..100), shimmer-ms (0..5000)
  • Envelope: attack (0..5000), decay (0..5000), sustain (0..100), release (0..5000), max-dur (0..10000)
  ──────
  3. Playing Note Strings (/system/sounds/synth)

  Notes use <Note>[#|b]<Octave>[:ms] (C4 = middle C, A4 = 440 Hz, octaves -1..9, durations 10..10000 ms). Rests use - or r. Inside /system/sounds/synth, play is optional.

    /system/sounds/synth

    # Set default patch, note length (ms), and velocity (1..127)
    set patch=lead_square note-ms=140 velocity=115
    get

    # Play a simple arpeggio with custom durations and a rest
    play C5 E5 G5 C6:360 -:140 G5 E5 C5:400

    # Shorthand inside /system/sounds/synth (no 'play' keyword needed)
    E5:120 F#5:120 G#5:240 - Bb4:180 A4:320

    # Switch patch from synth menu directly and play a bassline
    set patch=synth_bass note-ms=160
    play E2 E2 G2 A2 -:120 B2 D3 E3:320

    # Audition a drum patch (repeated hits with rests)
    set patch=drum_kick
    play C4 -:120 C4 -:120 C4:80 -:80 C4

    # One-liner from root without changing directory
    /system/sounds/synth C5:120 D5:120 E5:240 -:100 G5:360

    # Stop playback early
    stop
  ──────
  4. Playing Raw SMF MIDI Hexdumps (/system/sounds/midi)

  Accepts Standard MIDI File (.mid) hex bytes up to 4096 bytes. Separators (spaces, newlines, ,, :, ;) and 0x prefixes are ignored.

  Short inline hexdump (single line; play is optional inside /system/sounds/midi):

    /system/sounds/midi

    # Play a 35-byte Format 0 SMF containing A4 (0x45) for ~500 ms
    play 4D546864000000060000000101E04D54726B0000000D00904564836080450000FF2F00

    # Spaces or 0x prefixes also work inline
    4D 54 68 64 00 00 00 06 00 00 00 01 01 E0 4D 54 72 6B 00 00 00 0D 00 90 45 64 83 60 80 45 00 00 FF 2F 00

  Long multi-line paste mode (great for full .mid files formatted via xxd -p or hexdump):

    /system/sounds/midi paste
    4D 54 68 64 00 00 00 06 00 00 00 01 01 E0
    4D 54 72 6B 00 00 00 1B
    00 C0 50 00 90 3C 64 81 70 80 3C 00
    00 90 40 64 81 70 80 40 00
    00 90 43 64 83 60 80 43 00 00 FF 2F 00
    .

  • Type . or submit an empty line to finish pasting and start playback (Ctrl-C cancels).
  • Tip for generating compact lines from a .mid file on Linux: xxd -p -c 32 song.mid produces clean 64-char hex lines well under the 160-char line editor buffer limit,
  which you can paste directly after paste (or play with no arguments), followed by ..


////////////////////////////////////////////////////////////////////////////////

  In synthesizer terminology, a patch is a saved instrument sound preset — originally named after the patch cables used to wire oscillators, filters, and envelopes
  together on modular analog synths.

  In this firmware, a patch is a services::SynthPatch struct (defined in src/services/sound/synth_patch.hpp:44-60 with presets in
  src/services/sound/synth_patch.cpp:101-112). Because the clock drives a single PWM piezo buzzer (not a DAC), each patch is a recipe describing how a note's frequency,
  PWM duty cycle, and loudness envelope evolve over time from a single square/pulse wave.

  What a SynthPatch controls

  1. Oscillator / Pitch (osc_mode, sweep-*, scoop*, vib-*)
      • pulse: Plays the MIDI note's pitch with an optional short startup pitch bend (onset_scoop_permille / onset_scoop_ms) and vibrato LFO (vibrato_*).
      • sweep: Ignores note pitch and sweeps downward from sweep_start_hz to sweep_end_hz over sweep_ms (used by drum_kick and drum_tom).
      • noise: Pseudo-random jitter between sweep_start_hz and sweep_end_hz using xorshift PRNG (used by drum_snare, drum_hat_c, drum_hat_o).
  2. Harmonic Filter (SynthFilter: duty-start, duty-sustain, filter-ms, shimmer-*, freq-comp)
      • Sweeping the PWM duty cycle changes harmonic brightness on a piezo buzzer (50% sounds hollow/flute-like; wider/narrower ratios sound thinner/buzzier).
      • shimmer-depth / shimmer-ms subtly modulates duty cycle for warmth; freq-comp blends in frequency compensation at higher notes so they stay loud and clean.
  3. Amplitude Envelope (SynthEnvelope: attack, decay, sustain, release, max-dur)
      • Standard ADSR shaping (attack_ms rise → decay_ms drop → sustain_pct hold → release_ms fade after Note Off).
      • Setting max_duration_ms > 0 turns the patch into a fixed-length one-shot sound regardless of how long a note is held (used by drum patches).
  4. Monophonic Piezo Mixing Hints (priority, is-bass)
      • In src/services/sound/voice_pool.cpp:178-240, only one voice can sound on the buzzer at a time, so the mixer chooses among active MIDI voices using these hints:
          • Drums win over melody (pick_drum_voice) using priority.
          • Among melodic voices, higher priority wins, while is_bass=true voices get interleaved via short time-slices (64 ms cycle) and octave-folded upward if below
          ~247 Hz so basslines remain audible on the piezo.



  How patches relate to MIDI & /system/sounds/synth

  • Built-in presets (10 total): lead_square, lead_pulse, synth_bass, pluck, pad, drum_kick, drum_snare, drum_hat_c, drum_hat_o, drum_tom.
  • When playing any MIDI file (/system/sounds/midi or tetris/mario/pacman/mortalkombat), incoming GM ProgramChange events on channels 0..15 (or drum notes on channel 9)
  map to one of those 10 patches, and VoicePool reads the active runtime SynthPatch parameters dynamically — so tweaking a patch in /system/sounds/patch changes how all
  melodies and /system/sounds/synth phrases using that patch sound.
