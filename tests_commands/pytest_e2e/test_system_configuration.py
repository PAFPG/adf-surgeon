"""Focused end-to-end coverage for system-configuration previews."""

from __future__ import annotations

import os
import re
import shutil
import subprocess
from pathlib import Path

from conftest import PROG, REPO_ROOT


CONFIG_ROOT = REPO_ROOT / "tests_commands" / "system-configuration"
ANSI_ESCAPE = re.compile(rb"\x1b\[[0-?]*[ -/]*[@-~]")


def _visible_preview_lines(output: bytes) -> list[bytes]:
    return [ANSI_ESCAPE.sub(b"", line) for line in output.splitlines()]


def _run_configuration(
    fixture: Path, tmp_path: Path, *arguments: str
) -> subprocess.CompletedProcess[bytes]:
    tmp_path.mkdir(parents=True, exist_ok=True)
    fixture_path = tmp_path / fixture.name
    shutil.copy2(fixture, fixture_path)
    environment = dict(os.environ)
    environment["TEST_MODE"] = "1"
    return subprocess.run(
        ["as", "show", "system-configuration", fixture_path.name, *arguments],
        executable=PROG,
        cwd=tmp_path,
        env=environment,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )


def test_pointer_display_verbose_and_high_res(tmp_path: Path) -> None:
    fixture = CONFIG_ROOT / "system-configuration-tank"

    default = _run_configuration(fixture, tmp_path / "default")
    assert default.returncode == 0
    assert b"Amiga Preferences" not in default.stdout
    assert b"AmigaDOS colors (Workbench 2.0)" in default.stdout
    assert b"Pointer" in default.stdout
    assert b"Copyright (c) 1985-1991 Commodore-Amiga, Inc." in default.stdout
    assert b"All rights reserved." in default.stdout
    assert b"\x1b[48;2;" in default.stdout
    assert default.stdout.count(b"\n") > 16

    high_res = _run_configuration(fixture, tmp_path / "high-res", "--hi-res")
    assert high_res.returncode == 0
    assert b"Amiga Preferences" not in high_res.stdout
    assert b"AmigaDOS colors (Workbench 2.0)" in high_res.stdout
    assert b"\x1b[48;2;" in high_res.stdout
    assert high_res.stdout.count(b"\n") > 8

    verbose = _run_configuration(fixture, tmp_path / "verbose", "--verbose")
    assert verbose.returncode == 0
    assert b"Amiga Preferences" in verbose.stdout
    assert b"Pointer Settings" in verbose.stdout
    assert b"\x1b[48;2;" in verbose.stdout


def test_amigados_cli_preview_uses_requested_workbench_style(tmp_path: Path) -> None:
    fixture = CONFIG_ROOT / "system-configuration-tank"

    wb13 = _run_configuration(fixture, tmp_path / "wb13", "--wb13")
    assert wb13.returncode == 0
    assert b"AmigaDOS colors (Workbench 1.3)" in wb13.stdout
    assert b"Release 1.3" in wb13.stdout
    assert b" [_] [x]" in wb13.stdout
    assert b"\x1b[48;2;" in wb13.stdout
    wb13_lines = _visible_preview_lines(wb13.stdout)
    wb13_title_index = next(index for index, line in enumerate(wb13_lines) if line.startswith(b"|AmigaDOS"))
    assert wb13_lines[wb13_title_index + 1].startswith(b"|Copyright")

    wb20 = _run_configuration(fixture, tmp_path / "wb20", "--wb20")
    assert wb20.returncode == 0
    assert b"AmigaDOS colors (Workbench 2.0)" in wb20.stdout
    assert b"Release 1.3" not in wb20.stdout
    assert b" [o] [x]" in wb20.stdout
    assert b"\x1b[48;2;" in wb20.stdout
    wb20_lines = _visible_preview_lines(wb20.stdout)
    wb20_copyright_line = next(line for line in wb20_lines if line.startswith(b"|Copyright"))
    assert len(wb20_copyright_line) == 60

    unicode_preview = _run_configuration(fixture, tmp_path / "unicode", "--wb13", "--utf8=force")
    assert unicode_preview.returncode == 0
    assert b"\xe2\x94\x80" in unicode_preview.stdout
    assert b"\xe2\x96\x88" in unicode_preview.stdout


def test_utf8_output_mode_can_be_disabled_or_forced(tmp_path: Path) -> None:
    fixture = CONFIG_ROOT / "system-configuration-tank"

    auto = _run_configuration(fixture, tmp_path / "auto", "--wb13", "--utf8=auto")
    assert auto.returncode == 0
    assert b"\xe2\x94\x80" not in auto.stdout

    disabled = _run_configuration(fixture, tmp_path / "disabled", "--wb13", "--utf8=no")
    assert disabled.returncode == 0
    assert b"\xe2\x94\x80" not in disabled.stdout

    forced = _run_configuration(fixture, tmp_path / "forced", "--wb13", "--utf8=force")
    assert forced.returncode == 0
    assert b"\xe2\x94\x80" in forced.stdout


def test_pointer_ppm_export(tmp_path: Path) -> None:
    fixture = CONFIG_ROOT / "system-configuration-tank"
    process = _run_configuration(fixture, tmp_path, "--save-as-ppm")

    assert process.returncode == 0
    assert b"PPM saved to " in process.stdout

    ppm = (tmp_path / "system-configuration-tank_pointer.ppm").read_bytes()
    assert ppm.startswith(b"P6\n16 16\n255\n")
    assert len(ppm) == len(b"P6\n16 16\n255\n") + 16 * 16 * 3
