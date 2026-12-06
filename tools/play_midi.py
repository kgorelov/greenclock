#!/usr/bin/env python3
"""Stream a Standard MIDI File (.mid) to GreenClock over its USB TTY CLI."""

from __future__ import annotations

import argparse
import glob
from pathlib import Path
import struct
import sys
import time

try:
    import serial
except ImportError:
    serial = None

MAX_MIDI_BYTES = 4096
MAX_SMF_TRACKS = 8
MAX_LINE_HEX_CHARS = 128  # Safely within cli::LineEditor::kLineCapacity (160)


def find_default_port() -> str | None:
    by_id = sorted(glob.glob("/dev/serial/by-id/usb-Raspberry_Pi_Pico*"))
    if by_id:
        return by_id[0]
    acm = sorted(glob.glob("/dev/ttyACM*"))
    if acm:
        return acm[0]
    return None


def validate_smf(data: bytes) -> tuple[int, int, int]:
    if len(data) == 0:
        raise ValueError("MIDI file is empty")
    if len(data) > MAX_MIDI_BYTES:
        raise ValueError(
            f"MIDI file is {len(data)} bytes, exceeding firmware {MAX_MIDI_BYTES}-byte buffer"
        )
    if len(data) < 14 or data[:4] != b"MThd":
        raise ValueError("Not a valid Standard MIDI File (missing MThd header)")

    hdr_len, fmt, tracks, division = struct.unpack(">IHHH", data[4:14])
    if hdr_len < 6:
        raise ValueError(f"Invalid MThd header length: {hdr_len}")
    if fmt not in (0, 1):
        raise ValueError(f"Unsupported SMF format {fmt} (firmware supports format 0 and 1)")
    if tracks == 0 or tracks > MAX_SMF_TRACKS:
        raise ValueError(
            f"Unsupported track count {tracks} (firmware supports 1..{MAX_SMF_TRACKS})"
        )
    if division & 0x8000:
        raise ValueError("SMPTE time division is not supported (requires PPQN)")
    if division == 0:
        raise ValueError("Invalid PPQN division 0")

    return fmt, tracks, division


def read_until_any(ser, needles: tuple[bytes, ...], timeout_s: float, verbose: bool) -> tuple[bytes, bytes | None]:
    deadline = time.monotonic() + timeout_s
    buf = bytearray()
    while time.monotonic() < deadline:
        waiting = ser.in_waiting
        chunk = ser.read(waiting if waiting > 0 else 1)
        if chunk:
            buf.extend(chunk)
            if verbose:
                sys.stdout.buffer.write(chunk)
                sys.stdout.buffer.flush()
            for needle in needles:
                if needle in buf:
                    return bytes(buf), needle
        else:
            time.sleep(0.005)
    return bytes(buf), None


def drain_input(ser, quiet_s: float = 0.08) -> bytes:
    out = bytearray()
    deadline = time.monotonic() + quiet_s
    while time.monotonic() < deadline:
        n = ser.in_waiting
        if n > 0:
            out.extend(ser.read(n))
            deadline = time.monotonic() + quiet_s
        else:
            time.sleep(0.01)
    return bytes(out)


def sync_prompt(ser, verbose: bool) -> None:
    drain_input(ser, 0.15)
    ser.write(b"\x03")
    ser.flush()
    out, matched = read_until_any(ser, (b"> ",), 2.5, verbose)
    if matched is None:
        # Retry once in case initial DTR open overlapped with banner/sleep
        ser.write(b"\n")
        ser.flush()
        out2, matched2 = read_until_any(ser, (b"> ",), 2.0, verbose)
        if matched2 is None:
            raise TimeoutError(
                f"Did not receive CLI prompt '> ' from device (got: {out + out2!r})"
            )


def send_command(ser, cmd: str, timeout_s: float, verbose: bool) -> str:
    ser.write(cmd.encode("ascii") + b"\n")
    ser.flush()
    raw, matched = read_until_any(ser, (b"> ",), timeout_s, verbose)
    if matched is None:
        raise TimeoutError(f"Timed out waiting for prompt after {cmd!r}: {raw!r}")
    return raw.decode("utf-8", errors="replace")


def stream_midi_paste(
    ser, data: bytes, chunk_bytes: int, verbose: bool
) -> str:
    ser.write(b"/system sounds midi paste\n")
    ser.flush()
    raw, matched = read_until_any(ser, (b"Paste MIDI hex", b"> "), 2.5, verbose)
    if matched != b"Paste MIDI hex":
        raise RuntimeError(f"Unexpected response entering paste mode: {raw!r}")
    drain_input(ser, 0.05)

    hex_str = data.hex()
    hex_step = chunk_bytes * 2
    for offset in range(0, len(hex_str), hex_step):
        line = hex_str[offset : offset + hex_step].encode("ascii") + b"\n"
        ser.write(line)
        ser.flush()
        echo, hit = read_until_any(ser, (b"\n", b"Error:"), 2.0, verbose)
        if hit == b"Error:" or b"Error:" in echo:
            rest = drain_input(ser, 0.1)
            ser.write(b"\x03")
            ser.flush()
            raise RuntimeError(
                f"Device rejected MIDI hex chunk: {(echo + rest).decode('utf-8', errors='replace').strip()}"
            )
        if hit is None:
            raise TimeoutError(f"Timed out waiting for line echo at offset {offset // 2}")

    ser.write(b".\n")
    ser.flush()
    resp_bytes, hit = read_until_any(ser, (b"> ",), 3.0, verbose)
    if hit is None:
        raise TimeoutError(f"Timed out waiting for playback confirmation: {resp_bytes!r}")
    return resp_bytes.decode("utf-8", errors="replace")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Play a .mid file on GreenClock via the /system/sounds/midi TTY interface."
    )
    parser.add_argument(
        "midi_file",
        nargs="?",
        type=Path,
        help="Path to a Standard MIDI File (.mid, <= 4096 bytes, format 0 or 1, <= 8 tracks).",
    )
    parser.add_argument(
        "-p",
        "--port",
        default=None,
        help="Serial TTY device path (auto-detects Pico /dev/serial/by-id or /dev/ttyACM*).",
    )
    parser.add_argument(
        "-b",
        "--baud",
        type=int,
        default=115200,
        help="Serial baud rate (default: 115200).",
    )
    parser.add_argument(
        "-c",
        "--chunk-bytes",
        type=int,
        default=32,
        help="Bytes per pasted hex line, 1..64 (default: 32).",
    )
    parser.add_argument(
        "--stop",
        action="store_true",
        help="Stop active sound playback instead of (or without) playing a file.",
    )
    parser.add_argument(
        "-v",
        "--verbose",
        action="store_true",
        help="Print raw serial responses.",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()

    if not args.stop and args.midi_file is None:
        print("Error: specify a .mid file or --stop", file=sys.stderr)
        return 2

    if args.chunk_bytes < 1 or (args.chunk_bytes * 2) > MAX_LINE_HEX_CHARS:
        print(
            f"Error: --chunk-bytes must be 1..{MAX_LINE_HEX_CHARS // 2}",
            file=sys.stderr,
        )
        return 2

    midi_data: bytes | None = None
    if args.midi_file is not None:
        midi_data = args.midi_file.read_bytes()
        try:
            fmt, tracks, ppqn = validate_smf(midi_data)
        except ValueError as exc:
            print(f"Error: {exc}", file=sys.stderr)
            return 1
        print(
            f"{args.midi_file.name}: SMF format {fmt}, {tracks} track(s), "
            f"{ppqn} PPQN, {len(midi_data)} bytes"
        )

    if serial is None:
        print("Error: pyserial is required (pip install pyserial)", file=sys.stderr)
        return 2

    port = args.port or find_default_port()
    if port is None:
        print("Error: no Pico serial device found (pass --port)", file=sys.stderr)
        return 2

    with serial.Serial(port, args.baud, timeout=0.1, write_timeout=2.0) as ser:
        ser.dtr = True
        ser.rts = True
        sync_prompt(ser, args.verbose)

        if args.stop:
            resp = send_command(ser, "/system sounds stop", 2.0, args.verbose)
            for line in resp.splitlines():
                if "Sound stopped." in line:
                    print(line.strip())
                    break
            else:
                print("Sent /system sounds stop")
            if midi_data is None:
                return 0

        assert midi_data is not None
        resp = stream_midi_paste(ser, midi_data, args.chunk_bytes, args.verbose)
        for line in resp.splitlines():
            clean = line.strip()
            if clean.startswith("Playing MIDI") or clean.startswith("Error:"):
                print(clean)
                if clean.startswith("Error:"):
                    return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
