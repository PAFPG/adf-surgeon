"""Sector patch bounds, status, and write-safety regressions."""

import re
import stat

import pytest

from conftest import Case, TESTS_ROOT, expected_errorlevel
from test_e2e import _make_sandbox, _run_program


def run_patch(tmp_path, mode, offset, value, use_output):
    command = f'sector patch {mode} pub1.adf 20 {offset} !{value}!'
    if use_output:
        command += ' --out=!result.adf!'
    case = Case("patch", command, TESTS_ROOT / "patch",
                TESTS_ROOT / "patch" / "tests" / "sector patch.test", None, None)
    sandbox = _make_sandbox(case, tmp_path)
    image = sandbox / "pub1.adf"
    image.chmod(stat.S_IREAD | stat.S_IWRITE)
    before = image.read_bytes()
    (sandbox / "memwatch.log").unlink(missing_ok=True)
    output, anomalies, artifact_dir = _run_program(case, sandbox)
    assert anomalies == 0, output
    log = sandbox / "memwatch.log"
    if log.exists():
        diagnostics = log.read_text(errors="replace")
        assert "U)nfreed bytes totals      : 0" in diagnostics, diagnostics
        assert not re.search(r"NULL free|unfreed:|double-free|wild-free|overflow|underflow",
                             diagnostics, re.I), diagnostics
    return image, before, output, artifact_dir


@pytest.mark.parametrize("use_output", [False, True])
@pytest.mark.parametrize("mode,offset,value,message", [
    ("byte", "512", "255", b"Invalid offset"),
    ("byte", "-1", "255", b"Invalid offset"),
    ("byte", "nonsense", "255", b"Invalid offset"),
    ("byte", "999999999999999999999999", "255", b"Invalid offset"),
    ("word", "511", "65535", b"Data exceeds sector size"),
    ("long", "509", "305419896", b"Data exceeds sector size"),
    ("string", "511", "AB", b"Data exceeds sector size"),
    ("hex", "511", "DE AD", b"Data exceeds sector size"),
    ("hex", "0", "GG", b"Unable to decode hex patch data"),
])
def test_rejected_patch_does_not_write(tmp_path, mode, offset, value, message, use_output):
    image, before, output, artifact_dir = run_patch(tmp_path, mode, offset, value, use_output)
    assert f"ERRORLEVEL {expected_errorlevel(9000)} ".encode("ascii") in output, output
    assert message in output, output
    assert b"Sector patched." not in output, output
    assert image.read_bytes() == before
    assert not (artifact_dir / "result.adf").exists()
    assert not list(image.parent.glob(f"{image.stem}__*.adf"))


@pytest.mark.parametrize("use_output", [False, True])
@pytest.mark.parametrize("mode,offset,value,expected", [
    ("byte", 511, "255", b"\xff"),
    ("word", 510, "4660", b"\x12\x34"),
    ("long", 508, "305419896", b"\x12\x34\x56\x78"),
    ("string", 510, "AB", b"AB"),
    ("hex", 510, "DE AD", b"\xde\xad"),
])
def test_patch_can_end_at_sector_boundary(tmp_path, mode, offset, value, expected, use_output):
    image, before, output, artifact_dir = run_patch(tmp_path, mode, offset, value, use_output)
    assert b"ERRORLEVEL 0 " in output, output
    assert b"Sector patched." in output, output
    patched = bytearray(before)
    start = 20 * 512 + offset
    patched[start:start + len(expected)] = expected
    result = artifact_dir / "result.adf" if use_output else image
    assert result.read_bytes() == bytes(patched)
    if use_output:
        assert image.read_bytes() == before