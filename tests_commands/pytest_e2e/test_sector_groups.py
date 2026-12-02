"""Regression tests for the canonical sector command group."""

from __future__ import annotations

import os
import subprocess
from pathlib import Path

import pytest

from conftest import PROG, expected_errorlevel

REPO_ROOT = Path(__file__).resolve().parents[2]


def _run(cwd: Path, *arguments: str) -> subprocess.CompletedProcess[bytes]:
    environment = dict(os.environ)
    environment["TEST_MODE"] = "1"
    return subprocess.run(
        ["as", *arguments],
        executable=PROG,
        cwd=cwd,
        env=environment,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )


def test_convert_position_group_command_executes() -> None:
    result = _run(REPO_ROOT, "sector", "convert-position", "sector", "1234", "all")

    assert result.returncode == 0
    assert b"Sector" in result.stdout


def test_copy_group_command_executes(tmp_path: Path) -> None:
    # Source: a freshly formatted image; destination: a blank one. No fixture files needed.
    assert _run(tmp_path, "image", "create", "blank.adf").returncode == 0
    assert _run(tmp_path, "image", "format", "blank.adf", "--fs=ffs", "--out=source.adf").returncode == 0
    assert _run(tmp_path, "image", "create", "destination.adf").returncode == 0
    output_file = tmp_path / "result.adf"

    result = _run(
        tmp_path,
        "sector",
        "copy",
        "source.adf",
        "destination.adf",
        "0,880",
        f"--out={output_file}",
    )

    assert result.returncode == 0
    assert output_file.is_file()


def test_sector_operation_help_uses_grouped_name() -> None:
    result = _run(REPO_ROOT, "sector", "copy", "--help")
    output = result.stdout.decode("latin-1")

    assert result.returncode == expected_errorlevel(9000)
    assert "Usage:\r\n  as sector copy " in output or "Usage:\n  as sector copy " in output
    assert "Usage:\r\n  as copy " not in output
    assert "Usage:\n  as copy " not in output


def test_sector_help_lists_compact_and_verbose_operations() -> None:
    compact = _run(REPO_ROOT, "unknown")
    verbose = _run(REPO_ROOT, "--help")
    params = _run(REPO_ROOT, "--help2")

    compact_output = compact.stdout.decode("latin-1").replace("\r\n", "\n")
    verbose_output = verbose.stdout.decode("latin-1").replace("\r\n", "\n")
    params_output = params.stdout.decode("latin-1").replace("\r\n", "\n")
    assert "  sector <compare | convert-position | copy" in compact_output
    assert "  sector compare             " in verbose_output
    assert "  sector compare             " in params_output
    assert "  sector copy                " in params_output
    assert "<source_adf> <dest_adf> <sectors>" in params_output


@pytest.mark.parametrize(
    "legacy_command",
    ("compare-sectors", "convert-unit", "find-duplicated", "hex-dump", "list-bads", "fix-bads", "search-and-wipe"),
)
def test_legacy_sector_command_is_rejected(legacy_command: str) -> None:
    result = _run(REPO_ROOT, legacy_command, "--help")

    assert result.returncode == expected_errorlevel(9003)
