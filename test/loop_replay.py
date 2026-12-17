"""Compile the operating loop on the desktop with simulated peripherals."""
from pathlib import Path
import argparse
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
MOCKS = ROOT / "test/utils/replay"
KALMAN = ROOT / ".pio/libdeps/all-pcb-stlink/SimpleKalmanFilter/src"
SOURCES = [
    "lib/Common/inactivity_tracker.cpp", "lib/Common/profiling_phases.cpp",
    "lib/Common/utils.cpp", "lib/Common/pid_controller.cpp", "lib/Common/pressure_controller.cpp",
    "src/eeprom_data/eeprom_data.cpp", "src/functional/descale.cpp", "src/functional/just_do_coffee.cpp",
    "src/peripherals/temperature_control.cpp", "src/peripherals/pump.cpp", "src/lcd/nextion.cpp",
]


def run():
    parser = argparse.ArgumentParser()
    parser.add_argument("--analyze", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / "loop"
        flags = [
            "-std=c++17", "-O1", "-I", str(MOCKS), "-iquote", ".", "-Isrc",
            "-Ilib/Common", "-Itest-lib/mocks", "-I", str(KALMAN), "-DSINGLE_BOARD",
            '-DAUTO_VERSION="test"', "-DEEPROM=mockFlashStorage", "-x", "c++",
            str(MOCKS / "loop.cpp.in"), str(KALMAN / "SimpleKalmanFilter.cpp"),
            *SOURCES,
        ]
        if args.analyze:
            result = subprocess.run(
                ["clang++", "--analyze", "-Xanalyzer", "-analyzer-output=text", *flags],
                cwd=ROOT, text=True, stderr=subprocess.PIPE, check=True,
            )
            if "warning:" in result.stderr:
                raise SystemExit(result.stderr)
            print("Clang analysis passed")
            return
        subprocess.run(["c++", *flags, "-o", str(binary)], cwd=ROOT, check=True)
        for slot in range(5):
            traces = [subprocess.check_output([binary, str(case), str(slot)]) for case in range(7)]
            # Tare may settle water at an earlier pressure than the next rate sample.
            for a, b in zip(traces[5].splitlines(), traces[6].splitlines(), strict=True):
                if a.split()[:4] != b.split()[:4]:
                    raise AssertionError((slot, a, b))
            saved = subprocess.check_output([binary, "7", str(slot)])
            subprocess.run([binary, "8", str(slot)], input=saved, check=True)
            subprocess.run([binary, "9", str(slot)], check=True)
        print("40 operating-loop replays and five profile power cycles passed")


if __name__ == "__main__":
    run()
