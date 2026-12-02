"""Pytest E2E harness for ADF Surgeon.

Replaces the legacy run-all.cmd runner. Each legacy ``*.test`` fixture becomes
one parametrized pytest case. A fixture passes when:

* running ``as <decoded args>`` produces combined stdout+stderr matching the
  ``.test`` body *and* exits with the ERRORLEVEL recorded in that file's footer;
* if a sibling ``.adf`` exists, the produced ``result.adf`` matches it by CRC32;
* if a sibling ``.dat`` exists, the produced ``result.dat`` matches it by CRC32.

Why pytest and not the old .cmd / a bash runner: Python's subprocess reports the
program's *full* 32-bit exit code on Windows (e.g. 9000), whereas a bash/MSYS
runner truncates it to 8 bits (9000 -> 40). Keeping full ERRORLEVELs lets us
compare against the existing .test footers byte-for-byte.

Fixtures are auto-discovered, so adding a new ``.test`` file needs no edits here.
Limit a run to one feature dir with ``-k`` or the ``--feature`` option.
"""

from __future__ import annotations

import os
import shutil
import sys
import zlib
from dataclasses import dataclass
from pathlib import Path

import pytest

import zstd_io

# tests_commands/ (parent of this pytest_e2e/ directory)
TESTS_ROOT = Path(__file__).resolve().parent.parent
REPO_ROOT = TESTS_ROOT.parent

# The binary under test. We resolve it to a full path (Windows subprocess needs
# the extension) but launch it with argv[0]="as" (see test_e2e._run_program), so
# its usage text prints "as ..." exactly like the .test fixtures expect.
# ADF_PROG overrides the path (e.g. to test as_asan.exe).
def _resolve_prog() -> str:
    override = os.environ.get("ADF_PROG")
    if override:
        return override
    exe = REPO_ROOT / "as.exe"
    return str(exe)


PROG = _resolve_prog()


def expected_errorlevel(code: int) -> int:
    """Return the process status for an ADF Surgeon application error."""
    if sys.platform == "linux" and (9000 <= code <= 9008 or code == 0xFFFFFFFF):
        return code & 0xFF
    return code


# Note: check.exe (in TESTS_ROOT) is NOT used at run time — the output/CRC
# comparison is reimplemented in pure Python (see test_e2e.diff_like_check_exe),
# cross-validated against check.exe on all fixtures.


@pytest.fixture(autouse=True)
def cleanup_tmp_path(tmp_path: Path):
    yield
    shutil.rmtree(tmp_path, ignore_errors=True)


def _decode_test_name(name: str) -> str:
    """Decode a .test filename back into the ``as`` command line.

    Mirrors the encoding used by tas.cmd (fixture generator) and decoded by
    run-all.cmd's :run_test:
        !   -> "   _X0 -> "   _X1 -> /   _X2 -> :   _X3 -> *   _X4 -> |   _X5 -> ?
    """
    name = name.replace("!", '"')
    name = name.replace("_X0", '"')
    name = name.replace("_X1", "/")
    name = name.replace("_X2", ":")
    name = name.replace("_X3", "*")
    name = name.replace("_X4", "|")
    name = name.replace("_X5", "?")
    return name


@dataclass(frozen=True)
class Case:
    feature: str          # feature directory name, e.g. "date"
    name: str             # test basename without .test, == decoded command source
    feature_dir: Path     # absolute path to the feature directory
    test_file: Path       # the .test expectation file
    adf_expected: Path | None  # sibling .adf expectation, if any
    dat_expected: Path | None  # sibling .dat expectation, if any

    @property
    def command(self) -> str:
        return _decode_test_name(self.name)

    def __str__(self) -> str:  # pytest test id
        return f"{self.feature}/{self.name}"


def discover_cases(feature_filter: str | None = None) -> list[Case]:
    """Find every ``<feature>/tests/*.test`` fixture under TESTS_ROOT."""
    cases: list[Case] = []
    for feature_dir in sorted(p for p in TESTS_ROOT.iterdir() if p.is_dir()):
        tests_dir = feature_dir / "tests"
        if not tests_dir.is_dir():
            continue
        if feature_filter and feature_dir.name != feature_filter:
            continue
        for test_file in sorted(tests_dir.glob("*.test")):
            base = test_file.stem  # filename without .test
            adf = tests_dir / f"{base}.adf"
            if not adf.is_file():
                adf = tests_dir / f"{base}.adf{zstd_io.SUFFIX}"  # expected image stored compressed
            dat = tests_dir / f"{base}.dat"
            cases.append(
                Case(
                    feature=feature_dir.name,
                    name=base,
                    feature_dir=feature_dir,
                    test_file=test_file,
                    adf_expected=adf if adf.is_file() else None,
                    dat_expected=dat if dat.is_file() else None,
                )
            )
    return cases


def crc32(path: Path) -> int:
    """CRC32 of a file, matching check.exe crc semantics (zlib IEEE CRC32).

    A ``.zst`` file is decompressed in memory first, so the CRC is that of the original image.
    """
    if zstd_io.is_compressed(path):
        return zlib.crc32(zstd_io.read_bytes(path)) & 0xFFFFFFFF
    crc = 0
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 16), b""):
            crc = zlib.crc32(chunk, crc)
    return crc & 0xFFFFFFFF


def pytest_addoption(parser: pytest.Parser) -> None:
    parser.addoption(
        "--feature",
        action="store",
        default=None,
        help="Run only this feature directory (e.g. --feature date).",
    )


def pytest_ignore_collect(collection_path: Path, config: pytest.Config) -> bool:
    """Keep a feature run limited to its parametrized E2E fixtures."""
    feature_filter = config.getoption("--feature")
    allowed_test_files = {"test_e2e.py", f"test_{feature_filter}.py"}
    return bool(feature_filter and collection_path.suffix == ".py" and collection_path.name not in allowed_test_files)


def pytest_generate_tests(metafunc: pytest.Metafunc) -> None:
    if "case" not in metafunc.fixturenames:
        return
    feature_filter = metafunc.config.getoption("--feature")
    cases = discover_cases(feature_filter)
    feature_test = Path(__file__).resolve().parent / f"test_{feature_filter}.py" if feature_filter else None
    if feature_filter and not cases and not (feature_test and feature_test.is_file()):
        raise pytest.UsageError(f"Unknown E2E feature: {feature_filter}")
    metafunc.parametrize("case", cases, ids=[str(c) for c in cases])
