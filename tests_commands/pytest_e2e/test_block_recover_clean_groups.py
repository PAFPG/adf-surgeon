"""Regression tests for the block, recovery, and cleanup command groups."""

from __future__ import annotations

import os
import subprocess
from pathlib import Path

import pytest

from conftest import PROG, expected_errorlevel

REPO_ROOT = Path(__file__).resolve().parents[2]

EXPECTED_GROUPS = {
    "block": ("references", "checksum-recalculate", "install-bb", "list", "show"),
    "recover": ("orphans", "files"),
    "clean": ("deleted", "orphans"),
}

LEGACY_COMMANDS = (
    "list-blocks",
    "find-refs",
    "fix-checksum",
    "install-bb",
    "salvage",
    "extract-orphans",
    "wipe-deleted",
    "wipe-orphans",
)


def _run(*arguments: str) -> subprocess.CompletedProcess[bytes]:
    environment = dict(os.environ)
    environment["TEST_MODE"] = "1"
    return subprocess.run(
        ["as", *arguments],
        executable=PROG,
        cwd=REPO_ROOT,
        env=environment,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )


@pytest.mark.parametrize("group, operations", EXPECTED_GROUPS.items())
def test_group_help_lists_canonical_operations(group: str, operations: tuple[str, ...]) -> None:
    result = _run(group)
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")

    assert result.returncode == expected_errorlevel(9000)
    assert f" {group} <operation> " in output
    for operation in operations:
        assert f"  {group} {operation}" in output
    assert f"\n  {group}:\n" not in output


@pytest.mark.parametrize(
    ("group", "operation"),
    [(group, operation) for group, operations in EXPECTED_GROUPS.items() for operation in operations],
)
def test_operation_help_uses_grouped_name(group: str, operation: str) -> None:
    result = _run(group, operation, "--help")
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")

    assert result.returncode == expected_errorlevel(9000)
    assert f" as {group} {operation} " in output
    assert f" as {operation} " not in output


@pytest.mark.parametrize("legacy_command", LEGACY_COMMANDS)
def test_legacy_block_recovery_and_cleanup_command_is_rejected(legacy_command: str) -> None:
    result = _run(legacy_command, "--help")

    assert result.returncode == expected_errorlevel(9003)