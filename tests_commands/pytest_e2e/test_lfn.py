"""End-to-end tests for LFN filesystem mutations."""

from __future__ import annotations

import os
import re
import zstd_io
import subprocess
from pathlib import Path

import pytest

from conftest import PROG


FIXTURE_DIR = Path(__file__).resolve().parent.parent / "dir"
LFN_FIXTURES = ["dos6-lfn.adf", "dos7-lfn.adf"]
LFN_SOURCE_NAME = "LhA.guide"
LFN_FILE_NAME = "123456789012345678901234567890abcdefghijklmnopqrstuvwxyz.lha"
SHORT_COMMENT = "short LFN comment"
LONG_COMMENT = "1234567890123456789012345678901234567890123456789012345678901234567890"
SHORT_DIRECTORY_NAME = "short-dir"
LONG_DIRECTORY_NAME = "directory-with-a-long-lfn-name"
SHORT_RENAMED_NAME = "renamed"
LONG_RENAMED_NAME = "renamed-file-with-a-long-lfn-name"


def _run_as(workdir: Path, *args: str) -> str:
    environment = dict(os.environ)
    environment["TEST_MODE"] = "1"
    process = subprocess.run(
        [PROG, *args],
        cwd=workdir,
        env=environment,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        check=False,
    )
    output = process.stdout.decode("latin-1")
    assert process.returncode == 0, output
    return output


def _copy_lfn_fixture(tmp_path: Path, fixture_name: str) -> Path:
    fixture = FIXTURE_DIR / fixture_name
    image = tmp_path / fixture_name
    image.write_bytes(zstd_io.read_bytes(fixture.with_suffix(".adf.zst")))
    return image


def _header_key(entry: str) -> int:
    match = re.search(r"Header Key\s*:.*\((\d+)\)", entry)
    assert match, entry
    return int(match.group(1))


def _comment_block_sectors(workdir: Path, image: Path) -> list[int]:
    output = _run_as(workdir, "block", "list", str(image))
    return [int(sector) for sector in re.findall(r"Sector\s+(\d+)\s+\|\s+Comment Block", output)]


def _comment_block_for_entry(workdir: Path, image: Path, entry_header_key: int) -> tuple[int, str] | None:
    for sector in _comment_block_sectors(workdir, image):
        details = _run_as(workdir, "block", "show", str(image), str(sector))
        match = re.search(r"Entry Header Key\s*:.*\((\d+)\)", details)
        if match and int(match.group(1)) == entry_header_key:
            return sector, details
    return None


@pytest.mark.parametrize("fixture_name", LFN_FIXTURES)
def test_lfn_mkdir_supports_short_and_long_names(tmp_path: Path, fixture_name: str) -> None:
    image = _copy_lfn_fixture(tmp_path, fixture_name)

    for directory_name in (SHORT_DIRECTORY_NAME, LONG_DIRECTORY_NAME):
        _run_as(tmp_path, "fs", "mkdir", str(image), directory_name)
        entry = _run_as(tmp_path, "fs", "info", str(image), directory_name)
        assert f"Full Path : {directory_name}" in entry
        assert "Header : OK" in entry
        assert "BAM : OK" in entry


@pytest.mark.parametrize("fixture_name", LFN_FIXTURES)
def test_lfn_rename_supports_short_and_long_names(tmp_path: Path, fixture_name: str) -> None:
    image = _copy_lfn_fixture(tmp_path, fixture_name)

    _run_as(tmp_path, "fs", "rename", str(image), LFN_SOURCE_NAME, SHORT_RENAMED_NAME)
    short_entry = _run_as(tmp_path, "fs", "info", str(image), SHORT_RENAMED_NAME)
    assert f"Full Path : {SHORT_RENAMED_NAME}" in short_entry
    assert "Header : OK" in short_entry
    assert "BAM : OK" in short_entry

    _run_as(tmp_path, "fs", "rename", str(image), SHORT_RENAMED_NAME, LONG_RENAMED_NAME)
    long_entry = _run_as(tmp_path, "fs", "info", str(image), LONG_RENAMED_NAME)
    assert f"Full Path : {LONG_RENAMED_NAME}" in long_entry
    assert "Header : OK" in long_entry
    assert "BAM : OK" in long_entry


@pytest.mark.parametrize("fixture_name", LFN_FIXTURES)
def test_lfn_comment_switches_between_nac_and_comment_block(tmp_path: Path, fixture_name: str) -> None:
    image = _copy_lfn_fixture(tmp_path, fixture_name)
    header_key = _header_key(_run_as(tmp_path, "fs", "info", str(image), LFN_FILE_NAME))

    _run_as(tmp_path, "fs", "comment", str(image), LFN_FILE_NAME, SHORT_COMMENT)
    short_entry = _run_as(tmp_path, "fs", "info", str(image), LFN_FILE_NAME)
    assert SHORT_COMMENT in short_entry
    assert "Header : OK" in short_entry
    assert "BAM : OK" in short_entry

    _run_as(tmp_path, "fs", "comment", str(image), LFN_FILE_NAME, LONG_COMMENT)
    long_entry = _run_as(tmp_path, "fs", "info", str(image), LFN_FILE_NAME)
    assert LONG_COMMENT in "".join(long_entry.split())
    comment_block = _comment_block_for_entry(tmp_path, image, header_key)
    assert comment_block is not None
    comment_sector, comment_details = comment_block
    assert "Block Type : Comment Block" in comment_details
    assert f"({header_key})" in comment_details
    assert LONG_COMMENT in "".join(comment_details.split())

    _run_as(tmp_path, "fs", "comment", str(image), LFN_FILE_NAME, SHORT_COMMENT)
    final_entry = _run_as(tmp_path, "fs", "info", str(image), LFN_FILE_NAME)
    assert SHORT_COMMENT in final_entry
    assert "Header : OK" in final_entry
    assert "BAM : OK" in final_entry
    assert _comment_block_for_entry(tmp_path, image, header_key) is None
    assert comment_sector not in _comment_block_sectors(tmp_path, image)