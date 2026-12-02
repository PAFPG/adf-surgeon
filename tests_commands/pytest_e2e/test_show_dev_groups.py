"""Regression tests for the show and developer command groups."""

from __future__ import annotations

import os
import re
import subprocess
from pathlib import Path

import pytest

from conftest import PROG, expected_errorlevel

REPO_ROOT = Path(__file__).resolve().parents[2]

EXPECTED_GROUPS = {
    "show": ("8svx", "font", "icon", "keymap", "system-configuration", "version"),
    "dev": ("db-add", "name-hash", "wipe-by-header-key"),
}

LEGACY_COMMANDS = (
    "8svx",
    "font",
    "icon",
    "keymap",
    "system-configuration",
    "version",
    "db-add",
    "hash",
    "wipe-by-header-key",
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


def test_usage_colors_names_and_switches() -> None:
    result = _run("show", "8svx", "--help", "--color=force")
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")

    assert result.returncode == expected_errorlevel(9000)
    assert "\x1b[0;94mshow 8svx\x1b[0m" in output
    assert "\x1b[0;95m--no-play\x1b[0m" in output

    result = _run("show", "--help", "--color=force")
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")

    assert result.returncode == expected_errorlevel(9000)
    assert re.search(r"\x1b\[0;94mshow 8svx\s+\x1b\[0m", output)

    result = _run("--help", "--color=force")
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")

    for command in ("archive", "fingerprint", "identify", "report", "search"):
        assert re.search(rf"\x1b\[0;94m{command}\s+\x1b\[0m", output)
    assert "\x1b[0;95m--help\x1b[0m" in output

    result = _run("show", "8svx", "--help", "--color=no")
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")

    assert "\x1b[" not in output


@pytest.mark.parametrize("legacy_command", LEGACY_COMMANDS)
def test_legacy_format_and_developer_command_is_rejected(legacy_command: str) -> None:
    result = _run(legacy_command, "--help")

    assert result.returncode == expected_errorlevel(9003)