"""Identify firmware inputs even for local edits and exported sources."""
import hashlib
from pathlib import Path

Import("env")

root = Path(env.subst("$PROJECT_DIR"))
digest = hashlib.sha256()
for pattern in ("platformio.ini", "extra_defines.ini", "src/**/*", "lib/Common/**/*", "scripts/*.py"):
    for path in sorted(root.glob(pattern)):
        if not path.is_file() or path.suffix not in {".ino", ".cpp", ".c", ".h", ".hpp", ".ini", ".py"}:
            continue
        digest.update(path.relative_to(root).as_posix().encode() + b"\0")
        digest.update(hashlib.sha256(path.read_bytes()).digest())

target = env.subst("$PIOENV")
digest.update(target.encode())
version = "G2-" + digest.hexdigest()[:12]
print("Firmware source ID", version)
env.Append(BUILD_FLAGS=['-DAUTO_VERSION=\\"' + version + '\\"',
                        "-fmacro-prefix-map=" + str(root) + "=."])
