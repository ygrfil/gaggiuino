"""Hardware-free protocol and macOS pseudo-terminal tests."""

import os
from pathlib import Path
import pty
import select
import subprocess
import sys
import tempfile
import termios
import unittest
from unittest.mock import patch
import zlib

if __package__:
    from . import capture_startup as capture
else:
    import capture_startup as capture


def report(body=b"boot,0\npressure,201,166\n", count=None, crc=None):
    count = body.count(b"\n") if count is None else count
    crc = zlib.crc32(body) if crc is None else crc
    return (b"GAGGIUINO_BENCH_V1 BEGIN\n" + body
            + f"GAGGIUINO_BENCH_V1 END {count} {crc:08X}\n".encode())


class FrameTests(unittest.TestCase):
    def test_join_mid_record_and_read_one_byte_at_a_time(self):
        data = report()[30:] + report() + report(b"other,1\n")
        self.assertEqual(capture.verified_frame(bytes([c]) for c in data), report())

    def test_skip_invalid_reports_and_resync(self):
        for bad in (report(count=3), report(crc=0), report(b"bad,\xff\n"),
                    report(b"no columns\n"), report(b""), report(b"bad,1\r\n"),
                    report().replace(b"V1", b"V2"), report().replace(b"166", b"16"),
                    capture.BEGIN + b"partial,1\n"):
            with self.subTest(bad=bad):
                self.assertIsNone(capture.verified_frame([bad]))
                self.assertEqual(capture.verified_frame([bad + report()]), report())

    def test_bounds_and_recovery(self):
        for bad in (report(b"field,1\n" * 32768), capture.BEGIN + b"x," + b"a" * 270000 + b"\n"):
            data = bad + report()
            chunks = (data[i:i + 8192] for i in range(0, len(data), 8192))
            self.assertEqual(capture.verified_frame(chunks), report())

    def test_no_guessing_between_devices(self):
        with patch.object(capture.glob, "glob", return_value=[]) as find:
            self.assertIsNone(capture.auto_port())
            find.assert_called_once_with("/dev/cu.usbmodem*")
            find.return_value = ["one"]
            self.assertEqual(capture.auto_port(), "one")
            find.return_value = ["one", "two"]
            with self.assertRaisesRegex(ValueError, "--port"):
                capture.auto_port()


class SerialTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.cwd = Path(folder.name)
        self.port = self.cwd / "mock-port"

    def connect(self):
        master, slave = pty.openpty()
        self.addCleanup(os.close, slave)
        master = os.fdopen(master, "wb", buffering=0)
        self.addCleanup(master.close)
        self.port.symlink_to(os.ttyname(slave))
        return master, slave

    def launch(self, *args, timeout="5"):
        process = subprocess.Popen(
            [sys.executable, "-B", capture.__file__, "--port", str(self.port),
             "--timeout", timeout, *args], cwd=self.cwd, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, bufsize=0)
        self.addCleanup(process.__exit__, None, None, None)
        self.addCleanup(process.kill)
        return process

    def listening(self, process):
        for _ in range(2):
            self.assertTrue(select.select([process.stderr], [], [], 3)[0], "collector did not start")
            line = process.stderr.readline()
            if line.startswith(b"Listening on "):
                return
        self.fail(line)

    def test_default_unique_logs_raw_port_and_no_transmission(self):
        master, slave = self.connect()
        for n in (1, 2):
            proc = self.launch()
            self.listening(proc)
            attrs = termios.tcgetattr(slave)
            self.assertEqual(attrs[4:6], [termios.B115200] * 2)
            self.assertFalse(attrs[3] & (termios.ICANON | termios.ECHO))
            master.write(report()[32:] + report(crc=1) + report())
            out, err = proc.communicate(timeout=4)
            self.assertEqual(proc.returncode, 0, err)
            self.assertFalse(select.select([master], [], [], 0)[0])
            logs = list((self.cwd / ".pio/diagnostics").glob("startup-*.log"))
            self.assertEqual(len(logs), n)
            self.assertTrue(any(str(p.resolve()).encode() in out for p in logs))
            self.assertTrue(all(p.read_bytes() == report() for p in logs))

    def test_wait_for_port_and_reconnect_after_partial_frame(self):
        proc = self.launch("--output", "bench.log")
        self.assertTrue(select.select([proc.stderr], [], [], 3)[0])
        self.assertIn(b"Waiting", proc.stderr.readline())
        master, _ = self.connect()
        self.listening(proc)
        master.write(capture.BEGIN + b"boot,0\n")
        self.port.unlink()
        master.close()
        new_master, _ = self.connect()
        self.listening(proc)
        expected = report(b"reconnected,1\n")
        new_master.write(report()[len(capture.BEGIN + b"boot,0\n"):] + expected)
        out, err = proc.communicate(timeout=4)
        self.assertEqual(proc.returncode, 0, err)
        self.assertIn(b"bench.log", out)
        self.assertEqual((self.cwd / "bench.log").read_bytes(), expected)

    def test_wrong_device_times_out_without_creating_log(self):
        master, _ = self.connect()
        proc = self.launch(timeout="0.5")
        self.listening(proc)
        master.write(b"unrelated serial data\n" + report(crc=1))
        _, err = proc.communicate(timeout=3)
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn(b"No complete, valid", err)
        self.assertFalse((self.cwd / ".pio").exists())

    def test_existing_file_never_overwritten(self):
        output = self.cwd / "mine.log"
        output.write_bytes(b"keep")
        proc = self.launch("--output", str(output))
        _, err = proc.communicate(timeout=3)
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn(b"already exists", err)
        with self.assertRaises(FileExistsError):
            capture.save(report(), output)
        self.assertEqual(output.read_bytes(), b"keep")


if __name__ == "__main__":
    unittest.main()
