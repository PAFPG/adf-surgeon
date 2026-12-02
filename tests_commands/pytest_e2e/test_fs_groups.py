"""Regression tests for the canonical filesystem command group."""

from __future__ import annotations

import os
import subprocess
from pathlib import Path

import pytest

from conftest import PROG, expected_errorlevel

REPO_ROOT = Path(__file__).resolve().parents[2]

EXPECTED_OPERATIONS = (
    "bam",
    "comment",
    "compare",
    "copy-dates",
    "date",
    "delete",
    "dir",
    "extract",
    "extract-all",
    "hash-chain",
    "import",
    "info",
    "mkdir",
    "normalize-dates",
    "protect",
    "rename",
    "repair",
    "repair-saddam",
    "replace",
    "type",
    "undelete",
)


def _run(cwd: Path, *arguments: str) -> subprocess.CompletedProcess[bytes]:
    environment = dict(os.environ)
    environment["TEST_MODE"] = "1"
    return subprocess.run(
        [PROG, *arguments],
        cwd=cwd,
        env=environment,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )


def _output(result: subprocess.CompletedProcess[bytes]) -> str:
    return result.stdout.decode("latin-1").replace("\r\n", "\n")


def test_fs_help_lists_canonical_operations() -> None:
    result = _run(REPO_ROOT, "fs")
    output = _output(result)

    assert result.returncode == expected_errorlevel(9000)
    assert "Usage: " in output
    assert " fs <operation> " in output
    listed_operations = [
        line[5:].split(",", 1)[0].split(" ", 1)[0]
        for line in output.splitlines()
        if line.startswith("  fs ")
    ]
    assert listed_operations == list(EXPECTED_OPERATIONS)
    for operation in EXPECTED_OPERATIONS:
        assert f"  fs {operation}" in output
    assert "\n  fs:\n" not in output
    assert output.count("  fs dir") == 1
    assert output.count("  fs type") == 1


@pytest.mark.parametrize("operation", EXPECTED_OPERATIONS)
def test_fs_operation_help_uses_grouped_name(operation: str) -> None:
    result = _run(REPO_ROOT, "fs", operation, "--help")
    output = _output(result)

    assert result.returncode == expected_errorlevel(9000)
    assert f" fs {operation} " in output
    assert f" as {operation} " not in output


@pytest.mark.parametrize(
    "legacy_command",
    (
        "bam",
        "clone-dates",
        "comment",
        "compare-dir",
        "date",
        "delete",
        "entry",
        "extract-adf",
        "extract-file",
        "fix-dates",
        "fix-saddam",
        "hashchain",
        "import-file",
        "mkdir",
        "protect",
        "rename",
        "replace-file",
        "repair",
        "type",
        "undelete",
    ),
)
def test_legacy_filesystem_command_is_rejected(legacy_command: str) -> None:
    result = _run(REPO_ROOT, legacy_command, "--help")

    assert result.returncode == expected_errorlevel(9003)
