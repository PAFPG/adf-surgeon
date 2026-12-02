"""Run the unit test program with its disk images unpacked only for the duration of the run.

The images in unit_tests/fixtures are stored compressed (*.adf.zst, Zstandard). The C test
program reads plain *.adf files, so this script unpacks them, runs the program from the
repository root, and removes the files it unpacked afterwards (also when the tests fail or
the run is interrupted). Nothing is unpacked by the build.

    python unit_tests/run_unit_tests.py [path\\to\\test.exe] [test program arguments]

Without an explicit path it uses test_tcc.exe or test_clang.exe from the repository root,
whichever `build.ps1 -BuildType unit` produced (the newer one if both exist).

Needs Python 3.14+ (standard library `compression.zstd`) or `pip install zstandard`.
"""
from __future__ import annotations

import subprocess
import sys
from pathlib import Path

try:
    from compression import zstd  # Python 3.14+

    def decompress(data: bytes) -> bytes:
        return zstd.decompress(data)

except ImportError:
    try:
        import zstandard

        def decompress(data: bytes) -> bytes:
            return zstandard.ZstdDecompressor().decompressobj().decompress(data)

    except ImportError:
        sys.exit("Unpacking unit test fixtures needs Python 3.14+ or the 'zstandard' package (pip install zstandard).")

REPO = Path(__file__).resolve().parents[1]
FIXTURES = Path(__file__).resolve().parent / "fixtures"


def find_test_program() -> Path:
    candidates = [REPO / name for name in ("test_tcc.exe", "test_clang.exe") if (REPO / name).is_file()]
    if not candidates:
        sys.exit("No test program found; build it with `build.ps1 -BuildType unit`.")
    return max(candidates, key=lambda path: path.stat().st_mtime)


def main(argv: list[str]) -> int:
    program = Path(argv[0]) if argv and argv[0].lower().endswith(".exe") else find_test_program()
    arguments = argv[1:] if argv and argv[0].lower().endswith(".exe") else argv

    unpacked: list[Path] = []
    try:
        for source in sorted(FIXTURES.glob("*.zst")):
            target = source.with_suffix("")  # drops the .zst
            if target.exists():
                continue  # somebody's plain copy: use it, do not delete it
            target.write_bytes(decompress(source.read_bytes()))
            unpacked.append(target)
        if not program.is_absolute():
            program = (REPO / program) if (REPO / program).is_file() else program.resolve()
        return subprocess.run([str(program), *arguments], cwd=REPO).returncode
    finally:
        for target in unpacked:
            target.unlink(missing_ok=True)


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
