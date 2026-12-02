"""Focused coverage for global color output modes."""

from __future__ import annotations

import os
import re
import subprocess

import pytest

from conftest import PROG, REPO_ROOT, expected_errorlevel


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


def _run_help(*arguments: str) -> subprocess.CompletedProcess[bytes]:
    return _run("--help", *arguments)


def test_color_output_mode_auto_no_and_force() -> None:
    auto = _run_help("--color=auto")
    assert auto.returncode == expected_errorlevel(9004)
    assert b"\x1b[" not in auto.stdout

    disabled = _run_help("--color=no")
    assert disabled.returncode == expected_errorlevel(9004)
    assert b"\x1b[" not in disabled.stdout

    forced = _run_help("--color=force")
    assert forced.returncode == expected_errorlevel(9004)
    assert b"\x1b[" in forced.stdout


@pytest.mark.parametrize(
    ("arguments", "command", "switches"),
    [
        (("--help2",), "fingerprint", ("--crc32", "--md5", "--sha1")),
        (("show", "--help2"), "show 8svx", ("--no-play", "--device")),
        (("show", "8svx", "--help"), "show 8svx", ("--winmm", "--wasapi", "-v")),
        (("report", "--help"), "report", ("--brief", "--verbose")),
        (("sector", "copy"), "sector copy", ()),
        (("dir", "--help"), "fs dir, dir", ()),
    ],
)
def test_usage_colors_preserve_plain_text(
    arguments: tuple[str, ...], command: str, switches: tuple[str, ...]
) -> None:
    forced = _run(*arguments, "--color=force")
    disabled = _run(*arguments, "--color=no")
    automatic = _run(*arguments, "--color=auto")

    assert forced.returncode == disabled.returncode == automatic.returncode
    assert b"\x1b[" not in disabled.stdout
    assert b"\x1b[" not in automatic.stdout
    assert re.sub(rb"\x1b\[[0-9;]*m", b"", forced.stdout) == disabled.stdout == automatic.stdout

    output = forced.stdout.decode("latin-1")
    assert re.search(rf"\x1b\[0;94m{re.escape(command)}\s*\x1b\[0m", output)
    for switch in switches:
        assert f"\x1b[0;95m{switch}\x1b[0m" in output


@pytest.mark.parametrize(
    ("arguments", "command", "switch"),
    [
        (("show", "8svx", "--help"), "show 8svx", "--no-play"),
        (("report", "--help"), "report", "--brief"),
        (("sector", "copy", "--help"), "sector copy", None),
    ],
)
def test_usage_examples_color_commands_and_switches(
    arguments: tuple[str, ...], command: str, switch: str | None
) -> None:
    result = _run(*arguments, "--color=force")
    assert result.returncode == expected_errorlevel(9000)
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")
    assert "Examples:\n" in output
    examples = output.split("Examples:\n", 1)[1]
    assert f"  \x1b[0;94m{command}\x1b[0m " in examples
    if switch is not None:
        assert f"\x1b[0;95m{switch}\x1b[0m" in examples


@pytest.mark.parametrize(
    ("arguments", "params"),
    [
        (("unused.local", "extra", "extra"), "<file|adf> [amiga_file_pattern]"),
        (("unused.adf",), "<adf> <amiga_file_pattern>"),
        (("unused.local", "extra"), "<file>"),
    ],
)
def test_version_argument_errors_use_colored_grouped_usage(
    arguments: tuple[str, ...], params: str
) -> None:
    result = _run("show", "version", *arguments, "--color=force")
    assert result.returncode == expected_errorlevel(9000)
    output = result.stdout.decode("latin-1")
    assert "\x1b[0;94mshow version\x1b[0m" in output
    assert (
        f"Usage: as show version {params} [switches]"
        in re.sub(r"\x1b\[[0-9;]*m", "", output)
    )


@pytest.mark.parametrize(
    ("arguments", "placeholders"),
    [
        (("--help",), ("<command>", "<arguments>", "[switches]")),
        (("--help2",), ("<adf>", "<sectors>")),
        (("show", "--help2"), ("<operation>", "<arguments>", "[8svx-path]")),
        (("report", "--help"), ("<adf>",)),
        (("show", "8svx", "--help"), ("<8svx-file|adf>", "[8svx-path]")),
        (("search", "--help"), ("<hex|string>", "<adf_pattern>")),
        (("show", "version", "unused.adf"), ("<adf>", "<amiga_file_pattern>", "[switches]")),
    ],
)
def test_usage_colors_positional_placeholders(
    arguments: tuple[str, ...], placeholders: tuple[str, ...]
) -> None:
    forced = _run(*arguments, "--color=force")
    disabled = _run(*arguments, "--color=no")
    assert forced.returncode == disabled.returncode
    assert re.sub(rb"\x1b\[[0-9;]*m", b"", forced.stdout) == disabled.stdout
    output = forced.stdout.decode("latin-1")
    for placeholder in placeholders:
        assert f"\x1b[0;93m{placeholder}\x1b[0m" in output


def test_params_color_positional_names_without_coloring_explanations() -> None:
    result = _run("report", "--help", "--color=force")
    assert result.returncode == expected_errorlevel(9000)
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")
    params = output.split("Params:\n", 1)[1].split("Examples:\n", 1)[0]
    assert "  \x1b[0;93madf\x1b[0m = path to the ADF file\n" in params
    assert "\x1b[0;95m--verbose\x1b[0m, \x1b[0;95m-v\x1b[0m" in params

    result = _run("sector", "convert-position", "--help", "--color=force")
    assert result.returncode == expected_errorlevel(9000)
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")
    assert "  \x1b[0;93mfrom\x1b[0m         Position in file " in output


@pytest.mark.parametrize("arguments", [("show", "8svx"), ("recover", "orphans")])
def test_missing_arguments_color_canonical_examples(arguments: tuple[str, ...]) -> None:
    result = _run(*arguments, "--color=force")
    assert result.returncode == expected_errorlevel(9000)
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")
    examples = output.split("Examples:\n", 1)[1]
    assert f"  \x1b[0;94m{' '.join(arguments)}\x1b[0m " in examples
    assert "\x1b[0;93m" in examples


@pytest.mark.parametrize(
    ("arguments", "values", "explanation"),
    [
        (("report",), ("disk.adf",), "display disk.adf information and report issues"),
        (("sector", "copy"), ("disk1.adf", "0,1", "T41.0-T49.1"), "copy sectors 0,1 (bootblock)"),
        (("sector", "patch"), ("1000", "20", '"DE AD"'), 'patch hex bytes "DE AD"'),
        (
            ("search",),
            ('"4B 52 5A 59"', '"0:3=$01"'),
            "find files whose size is between 1000 and 6000 bytes",
        ),
    ],
)
def test_examples_color_values_without_coloring_explanations(
    arguments: tuple[str, ...], values: tuple[str, ...], explanation: str
) -> None:
    forced = _run(*arguments, "--help", "--color=force")
    disabled = _run(*arguments, "--help", "--color=no")
    assert forced.returncode == disabled.returncode == expected_errorlevel(9000)
    assert re.sub(rb"\x1b\[[0-9;]*m", b"", forced.stdout) == disabled.stdout
    output = forced.stdout.decode("latin-1").replace("\r\n", "\n")
    examples = output.split("Examples:\n", 1)[1]
    for value in values:
        assert f"\x1b[0;93m{value}\x1b[0m" in examples
    assert explanation in examples
    if arguments == ("search",):
        assert '\x1b[0;95m--file-content\x1b[0m=\x1b[0;95m"(22 Jun 1988)"\x1b[0m' in examples


@pytest.mark.parametrize(
    ("arguments", "switch", "value"),
    [
        (("--help",), "--color", "[auto|no|force]"),
        (("--help",), "--out", "<adf>"),
        (("--help2",), "--amiga-path-regex", "<regex>"),
        (("fs", "--help2"), "--amiga-path-regex", "<regex>"),
        (("fs", "dir", "--help"), "--amiga-path-regex", "<regex>"),
        (("show", "8svx", "--help"), "--device", "<id>"),
        (("search", "--help"), "--file-size", "<number>|<min>-<max>"),
        (("search", "--help"), "--file-name", "icon.library"),
        (("search", "--help"), "--file-size", "1000-6000"),
        (("search", "--help"), "--file-content", '"(22 Jun 1988)"'),
    ],
)
def test_switch_values_use_switch_color(
    arguments: tuple[str, ...], switch: str, value: str
) -> None:
    forced = _run(*arguments, "--color=force")
    disabled = _run(*arguments, "--color=no")
    automatic = _run(*arguments, "--color=auto")
    assert forced.returncode == disabled.returncode == automatic.returncode
    assert re.sub(rb"\x1b\[[0-9;]*m", b"", forced.stdout) == disabled.stdout == automatic.stdout
    assert b"\x1b[" not in disabled.stdout
    output = forced.stdout.decode("latin-1")
    assert f"\x1b[0;95m{switch}\x1b[0m=\x1b[0;95m{value}\x1b[0m" in output
    assert f"\x1b[0;95m{switch}\x1b[0m=\x1b[0;93m" not in output
