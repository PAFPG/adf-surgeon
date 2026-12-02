"""Regression tests for the canonical image command group."""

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
        [PROG, *arguments],
        cwd=cwd,
        env=environment,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )


def test_image_help_lists_canonical_operations() -> None:
    result = _run(REPO_ROOT, "image")
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")

    assert result.returncode == expected_errorlevel(9000)
    assert "Usage: " in output
    assert " image <operation> " in output
    assert "  image create" in output
    assert "  image date" in output
    assert "  image format" in output
    assert "  image label" in output
    assert output.count("  image create") == 1
    assert "\n  image:\n" not in output


@pytest.mark.parametrize("operation", ("create", "format", "label", "date"))
def test_image_operation_help_uses_grouped_name(operation: str) -> None:
    result = _run(REPO_ROOT, "image", operation, "--help")
    output = result.stdout.decode("latin-1").replace("\r\n", "\n")

    assert result.returncode == expected_errorlevel(9000)
    assert f" image {operation} " in output
    assert f" as {operation} " not in output


def test_image_create_blank_executes(tmp_path: Path) -> None:
    output_image = tmp_path / "blank.adf"

    result = _run(tmp_path, "image", "create", str(output_image), "--test-run")
    output = result.stdout.decode("latin-1")

    assert result.returncode == 0, output
    assert "Disk created successfully." in output
    assert not output_image.exists()


def test_image_create_from_directory_executes(tmp_path: Path) -> None:
    source_directory = tmp_path / "source"
    source_directory.mkdir()
    (source_directory / "readme.txt").write_text("image group\n", encoding="ascii")
    output_image = tmp_path / "imported.adf"

    result = _run(
        tmp_path,
        "image",
        "create",
        str(output_image),
        f"--from-dir={source_directory}",
        "--test-run",
    )
    output = result.stdout.decode("latin-1")

    assert result.returncode == 0, output
    assert "Created " in output
    assert str(output_image) in output
    assert "1 files" in output
    assert not output_image.exists()


def test_image_create_from_file_imports_into_root(tmp_path: Path) -> None:
    source_file = tmp_path / "payload.txt"
    source_file.write_text("root payload\n", encoding="ascii")
    output_image = tmp_path / "imported-file.adf"

    result = _run(tmp_path, "image", "create", str(output_image), f"--from-file={source_file}")
    output = result.stdout.decode("latin-1")

    assert result.returncode == 0, output
    assert output_image.exists()

    type_result = _run(tmp_path, "fs", "type", str(output_image), "payload.txt", "--text")
    type_output = type_result.stdout.decode("latin-1")
    assert type_result.returncode == 0, type_output
    assert "root payload" in type_output


def test_image_create_startup_sequence_defaults_to_imported_basename(tmp_path: Path) -> None:
    source_file = tmp_path / "payload.bin"
    source_file.write_bytes(b"payload")
    output_image = tmp_path / "startup-default.adf"

    result = _run(
        tmp_path,
        "image",
        "create",
        str(output_image),
        f"--from-file={source_file}",
        "--ss",
    )
    output = result.stdout.decode("latin-1")

    assert result.returncode == 0, output
    assert output_image.exists()

    type_result = _run(tmp_path, "fs", "type", str(output_image), "s/startup-sequence", "--text")
    type_output = type_result.stdout.decode("latin-1")
    assert type_result.returncode == 0, type_output
    assert type_output.strip() == "payload.bin"


@pytest.mark.parametrize("content", ("ONE<NL>TWO<CR>THREE<ENTER>FOUR<LF>FIVE", "ONE\r\nTWO\rTHREE\nFOUR"))
def test_image_create_startup_sequence_normalizes_newlines(tmp_path: Path, content: str) -> None:
    output_image = tmp_path / "startup-tokens.adf"

    result = _run(
        tmp_path,
        "image",
        "create",
        str(output_image),
        f"--ss={content}",
    )
    output = result.stdout.decode("latin-1")

    assert result.returncode == 0, output

    type_result = _run(tmp_path, "fs", "type", str(output_image), "s/startup-sequence", "--text")
    type_output = type_result.stdout.decode("latin-1")
    assert type_result.returncode == 0, type_output
    assert type_output.strip().splitlines() == ["ONE", "TWO", "THREE", "FOUR", "FIVE"] if "<" in content else ["ONE", "TWO", "THREE", "FOUR"]


def test_image_create_startup_sequence_preserves_plain_newline_words(tmp_path: Path) -> None:
    output_image = tmp_path / "startup-words.adf"

    result = _run(
        tmp_path,
        "image",
        "create",
        str(output_image),
        "--ss=CR ENTER LF",
    )
    output = result.stdout.decode("latin-1")

    assert result.returncode == 0, output

    type_result = _run(tmp_path, "fs", "type", str(output_image), "s/startup-sequence", "--text")
    type_output = type_result.stdout.decode("latin-1")
    assert type_result.returncode == 0, type_output
    assert type_output.strip() == "CR ENTER LF"


@pytest.mark.parametrize("legacy_command", ("create", "make-adf", "format", "label", "disk-time"))
def test_legacy_image_command_is_rejected(legacy_command: str) -> None:
    result = _run(REPO_ROOT, legacy_command, "--help")

    assert result.returncode == expected_errorlevel(9003)
