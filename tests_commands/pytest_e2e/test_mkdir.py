"""End-to-end tests for mkdir path creation."""

from __future__ import annotations

import os
import zstd_io
import subprocess
from pathlib import Path

from conftest import PROG


FIXTURE = Path(__file__).resolve().parent.parent / "mkdir" / "disk.adf"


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


def test_mkdir_creates_missing_parent_directories(tmp_path: Path) -> None:
    image = tmp_path / FIXTURE.name
    image.write_bytes(zstd_io.read_bytes(FIXTURE.with_suffix(".adf.zst")))

    output = _run_as(tmp_path, "fs", "mkdir", str(image), "some/non/existent/dir/long/path", "--parents")
    assert "Directory tree created successfully." in output

    for directory_path in ("some", "some/non", "some/non/existent", "some/non/existent/dir", "some/non/existent/dir/long", "some/non/existent/dir/long/path"):
        entry = _run_as(tmp_path, "fs", "info", str(image), directory_path)
        assert f"Full Path : {directory_path}" in entry


def test_mkdir_parents_uses_dir_header_for_final_directory(tmp_path: Path) -> None:
    image = tmp_path / FIXTURE.name
    image.write_bytes(zstd_io.read_bytes(FIXTURE.with_suffix(".adf.zst")))

    _run_as(tmp_path, "fs", "mkdir", str(image), "some/non/existent", "--parents", "--dir-header=1000")

    entry = _run_as(tmp_path, "fs", "info", str(image), "some/non/existent")
    assert "Sector : 1000" in entry