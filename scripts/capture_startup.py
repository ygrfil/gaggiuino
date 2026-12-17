#!/usr/bin/env python3
"""Passively collect one verified Blackpill bench report over macOS USB serial."""

import argparse
from contextlib import closing
import errno
import glob
import math
import os
from pathlib import Path
import re
import select
import sys
import tempfile
import termios
import time
import zlib


BEGIN = b"GAGGIUINO_BENCH_V1 BEGIN\n"
END = re.compile(rb"GAGGIUINO_BENCH_V1 END ([0-9]{1,6}) ([0-9a-fA-F]{8})\n")
ROW = re.compile(rb"[ -~]+\n")
MAX_BYTES = 256 * 1024


def verified_frame(chunks):
    """Ignore noise and truncated or corrupt reports until a complete repeat arrives."""
    tail = b""
    payload = None
    for chunk in chunks:
        *lines, tail = (tail + chunk).split(b"\n")
        for line in lines:
            line += b"\n"
            if line == BEGIN:
                payload = bytearray()
            elif payload is None:
                continue
            elif len(BEGIN) + len(payload) + len(line) > MAX_BYTES:
                payload = None
            elif end := END.fullmatch(line):
                if (payload and payload.count(b"\n") == int(end[1])
                        and zlib.crc32(payload) == int(end[2], 16)):
                    return BEGIN + payload + line
                payload = None
            elif b"," in line and ROW.fullmatch(line):
                payload.extend(line)
            else:
                payload = None
        if len(tail) > MAX_BYTES:
            # Discard the rest of an unterminated line, even across reads.
            tail = b"?"
            payload = None
    return None


def auto_port():
    ports = sorted(glob.glob("/dev/cu.usbmodem*"))
    if len(ports) > 1:
        raise ValueError("Multiple USB modems found. Choose one with --port from " + ", ".join(ports))
    return ports[0] if ports else None


def serial_chunks(port, deadline):
    fd = os.open(port, os.O_RDONLY | os.O_NONBLOCK | os.O_NOCTTY)
    try:
        if not os.isatty(fd):
            raise ValueError(f"{port} is not a serial terminal")
        # Raw 8N1 with no echo, software flow control or hangup on close.
        attrs = termios.tcgetattr(fd)
        attrs[0] = attrs[1] = attrs[3] = 0
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[4] = attrs[5] = termios.B115200
        attrs[6][termios.VMIN] = 1
        attrs[6][termios.VTIME] = 0
        termios.tcsetattr(fd, termios.TCSANOW, attrs)
        print(f"Listening on {port}", file=sys.stderr, flush=True)
        while (remaining := deadline - time.monotonic()) > 0:
            if not select.select([fd], [], [], min(remaining, 0.25))[0]:
                if not os.path.exists(port):
                    return
                continue
            try:
                chunk = os.read(fd, 8192)
            except BlockingIOError:
                continue
            if not chunk:
                return
            yield chunk
    finally:
        os.close(fd)


def capture(port, timeout):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        device = port or auto_port()
        if device:
            try:
                # Never join pieces from different connections.
                with closing(serial_chunks(device, deadline)) as chunks:
                    frame = verified_frame(chunks)
                if frame:
                    return frame
            except (OSError, termios.error) as exc:
                if exc.args[0] not in (errno.ENOENT, errno.EIO, errno.ENODEV, errno.ENXIO, errno.EBUSY):
                    raise
        time.sleep(max(0, min(0.2, deadline - time.monotonic())))
    raise TimeoutError(f"No complete, valid bench report received within {timeout:g} seconds")


def save(frame, output):
    if output:
        stream = output.open("xb")
    else:
        folder = Path.cwd() / ".pio" / "diagnostics"
        folder.mkdir(parents=True, exist_ok=True)
        stream = tempfile.NamedTemporaryFile(dir=folder, prefix="startup-", suffix=".log", delete=False)
    with stream:
        stream.write(frame)
    return Path(stream.name).absolute()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="Serial path (default: the only /dev/cu.usbmodem* device)")
    parser.add_argument("--timeout", type=float, default=90, help="Total wait in seconds (default: 90)")
    parser.add_argument("--output", type=Path, help="New log path (default: .pio/diagnostics/startup-*.log)")
    args = parser.parse_args()
    if not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error("--timeout must be a positive finite number")
    if args.output and os.path.lexists(args.output):
        parser.error(f"Output already exists at {args.output}")
    try:
        print("Waiting for a complete Blackpill bench report", file=sys.stderr, flush=True)
        frame = capture(args.port, args.timeout)
        print(f"Saved verified startup log to {save(frame, args.output)}")
    except (OSError, termios.error, ValueError) as exc:
        parser.exit(1, f"Capture failed. {exc}\n")
    except KeyboardInterrupt:
        parser.exit(130, "Capture cancelled\n")


if __name__ == "__main__":
    main()
