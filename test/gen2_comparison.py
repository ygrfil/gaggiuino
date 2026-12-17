"""Run Gen 2 pressure and fill routines on the host with synthetic inputs only."""

from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
GEN2 = "bddc57a63552b921a9f54024e41bc04965fa8dd8"
FILTER = ROOT / ".pio/libdeps/all-pcb-stlink/SimpleKalmanFilter/src"


def original(path):
    return subprocess.check_output(
        ["git", "show", f"{GEN2}:src/{path}"], cwd=ROOT, text=True
    )


def section(source, start, end):
    begin = source.index(start)
    return source[begin:source.index(end, begin)]


def run():
    # Build only the pinned functions under test. No board SDK or upload target.
    sketch = original("gaggiuino.ino")
    headers = original("gaggiuino.h")
    sensor = original("peripherals/pressure_sensor.cpp")
    constants = [line for line in headers.splitlines() if line.startswith(
        ("#define BOILER_FILL_", "#define GET_PRESSURE_READ_EVERY ")
    )]
    if len(constants) != 4:
        raise ValueError("Unexpected Gen 2 constants")
    routines = [
        *constants,
        section(sensor, "#if defined SINGLE_BOARD", "//Serial.print"),
        section(sketch, "static void sensorsReadPressure(void) {", "static long sensorsReadFlow"),
        section(sketch, "static unsigned long getTimeSinceInit(void) {", "static void cpsInit"),
    ]
    if not (FILTER / "SimpleKalmanFilter.cpp").is_file():
        raise SystemExit("Install the project's all-pcb-stlink dependencies first.")
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        (tmp / "Arduino.h").write_text("#pragma once\n#include <stdint.h>\n")
        (tmp / "reference.inc").write_text("\n".join(routines))
        template = ROOT / "test/utils/gen2_comparison.cpp.in"
        source = tmp / "comparison.cpp"
        source.write_text(template.read_text())
        binary = tmp / "comparison"
        subprocess.run([
            "c++", "-std=c++17", "-Wall", "-Wextra", "-I", str(tmp),
            "-I", str(ROOT / "src"), "-I", str(ROOT / "lib/Common"),
            "-I", str(FILTER), str(source), str(FILTER / "SimpleKalmanFilter.cpp"),
            "-o", str(binary),
        ], check=True, cwd=tmp)
        subprocess.run([str(binary)], check=True, cwd=tmp)


if __name__ == "__main__":
    run()
