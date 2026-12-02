"""ADF Surgeon end-to-end tests.

One parametrized case per legacy ``.test`` fixture (see conftest.discover_cases).
Run everything::

    python -m pytest tests_commands/pytest_e2e

Run a single feature::

    python -m pytest tests_commands/pytest_e2e --feature date
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import warnings
from pathlib import Path

import pytest

import zstd_io

# The dev build's MEMWATCH prints this to stderr when it detects leaks:
#   "\n\e[37;41m   Warning: MEMWATCH detected N anomalies !   \e[0m\n"
# (memwatch.c). The fixtures were captured without leaks, so we strip the line
# (and its leading blank line) before diffing and report the leak separately,
# mirroring the legacy runner's :check_memwatch. Colors are always present.
_MEMWATCH_RE = re.compile(
    rb"\r?\n\x1b\[37;41m   Warning: MEMWATCH detected (\d+) anomalies !   \x1b\[0m\r?\n"
)
_ELAPSED_TIME_RE = re.compile(
    rb"(?:Found in )? ?(->(?:\x1b\[[0-9;]*m)* )(?:\d+\.\d{3}|<0\.001)( s)"
)
_DATABASE_CACHE_PATH_RE = re.compile(
    rb"[A-Za-z]:\\[^\r\n]*\\(?:tosec|database)\.cache"
)
_ARTIFACT_DIR_ENV = "ADF_ARTIFACT_DIR"

from conftest import (
    PROG,
    Case,
    crc32,
    expected_errorlevel,
)


def _split_lines(data: bytes) -> list[str]:
    """Split into logical lines, ignoring CR/LF differences (as check.exe does).

    check.exe compares line-by-line after stripping the line terminator, so
    CRLF vs LF never matters. A trailing terminator does NOT create a final
    empty line (``a\\r\\nb\\r\\n`` -> ["a", "b"]).
    """
    text = data.decode("latin-1")  # byte-preserving; output is compared verbatim
    text = text.replace("\r\n", "\n").replace("\r", "\n")
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    return lines


def _normalize_elapsed_times(data: bytes) -> bytes:
    """Replace machine-dependent timer values while retaining ANSI colors."""
    return _ELAPSED_TIME_RE.sub(rb"\1<elapsed>\2", data)


def _normalize_environment_paths(data: bytes) -> bytes:
    """Replace machine-specific database cache paths in command output."""
    return _DATABASE_CACHE_PATH_RE.sub(rb"<database-cache-path>", data)


def diff_like_check_exe(expected: bytes, actual: bytes, skip_line: int | None = None) -> str | None:
    """Reproduce ``check.exe diff`` exactly. Returns None on match, else a message.

    Semantics probed from check.exe:
      * compare line-by-line, EOL-insensitive;
      * ``skip_line`` (1-based) is ignored when comparing;
      * a mismatch on any expected line fails;
      * actual having MORE lines than expected fails ("extra line");
      * actual having FEWER lines than expected passes (check.exe does not
        report missing lines). We mirror this faithfully rather than "fixing"
        it, so results match the legacy runner.
    """
    exp = _split_lines(expected)
    act = _split_lines(actual)
    if exp and (footer := re.fullmatch(r"(ERRORLEVEL )(\d+)( *)", exp[-1])):
        prefix, code, suffix = footer.groups()
        exp[-1] = f"{prefix}{expected_errorlevel(int(code))}{suffix}"

    for i, exp_line in enumerate(exp):
        lineno = i + 1
        if skip_line is not None and lineno == skip_line:
            continue
        if i >= len(act):
            break  # actual shorter -> check.exe treats as OK
        if act[i] != exp_line:
            return (
                f"line {lineno}:\n"
                f"  Expected: {exp_line!r}\n"
                f"    Actual: {act[i]!r}"
            )

    if len(act) > len(exp):
        return f"Actual file has extra line at line {len(exp) + 1}:\n  {act[len(exp)]!r}"

    return None


CASE_SANDBOX_EXCLUSIONS: dict[str, frozenset[str]] = {
    "search": frozenset({"archive", "unicomp"}),
}


def _make_sandbox(case: Case, tmp_path: Path) -> Path:
    """Copy the feature dir's input files into an isolated sandbox.

    When ``ADF_ARTIFACT_DIR`` is set, expected output files are redirected
    there; otherwise outputs remain in this sandbox. The ``tests/`` subdir and
    debug ``memwatch.log`` are runtime artifacts, not command input.
    """
    excluded_entries = {"tests", "memwatch.log"}
    excluded_entries.update(CASE_SANDBOX_EXCLUSIONS.get(case.feature, ()))
    for entry in case.feature_dir.iterdir():
        if entry.name in excluded_entries:
            continue
        if entry.is_dir():
            shutil.copytree(entry, tmp_path / entry.name)
        elif zstd_io.is_compressed(entry):
            # fixtures stored as *.zst are unpacked on the fly
            (tmp_path / zstd_io.uncompressed_name(entry.name)).write_bytes(zstd_io.read_bytes(entry))
        else:
            destination = tmp_path / entry.name
            if entry.name == "startup-sequence":
                destination.write_bytes(entry.read_bytes().replace(b"\r\n", b"\n"))
                shutil.copystat(entry, destination)
            else:
                shutil.copy2(entry, destination)

    # Images and files shared by many features live in tests_commands/_shared; only the
    # ones named in the command are copied (they are large and most cases need one or two).
    shared_dir = case.feature_dir.parent / "_shared"
    if shared_dir.is_dir():
        command = case.command.lower()
        for entry in shared_dir.iterdir():
            name = zstd_io.uncompressed_name(entry.name)
            if entry.is_file() and not name.lower().endswith((".py", ".log")) and name.lower() in command:
                destination = tmp_path / name
                if destination.exists():
                    continue
                if zstd_io.is_compressed(entry):
                    destination.write_bytes(zstd_io.read_bytes(entry))
                else:
                    shutil.copy2(entry, destination)
    return tmp_path


def _artifact_directory(case: Case, cwd: Path) -> Path:
    """Return the per-case artifact directory, optionally outside the sandbox."""
    artifact_root = os.environ.get(_ARTIFACT_DIR_ENV)
    if not artifact_root:
        return cwd

    safe_case_name = re.sub(r"[^A-Za-z0-9._-]+", "_", case.name)
    artifact_dir = Path(artifact_root) / case.feature / safe_case_name
    artifact_dir.mkdir(parents=True, exist_ok=True)
    return artifact_dir


def _redirect_artifact_arguments(args: list[str], case: Case, artifact_dir: Path) -> list[str]:
    """Redirect expected result files without moving the test input tree."""
    redirected = list(args)
    adf_output = str(artifact_dir / "result.adf")
    dat_output = str(artifact_dir / "result.dat")
    has_adf_output = False

    for index, argument in enumerate(redirected):
        if argument.startswith("--out="):
            redirected[index] = f"--out={adf_output}"
            has_adf_output = True
        elif argument.startswith("-o="):
            redirected[index] = f"-o={adf_output}"
            has_adf_output = True
        elif argument in ("--out", "-o") and index + 1 < len(redirected):
            redirected[index + 1] = adf_output
            has_adf_output = True
        elif argument == "result.dat":
            redirected[index] = dat_output

    if case.adf_expected is not None and not has_adf_output:
        redirected.append(f"--out={adf_output}")

    return redirected


def _normalize_artifact_paths(data: bytes, artifact_dir: Path, cwd: Path) -> bytes:
    """Keep output snapshots stable when commands print redirected paths."""
    if artifact_dir == cwd:
        return data

    for filename in ("result.adf", "result.dat"):
        redirected_path = str(artifact_dir / filename).encode("latin-1")
        data = data.replace(redirected_path, filename.encode("latin-1"))
    return data


def _run_program(case: Case, cwd: Path) -> tuple[bytes, int, Path]:
    """Run ``as <decoded args>`` in ``cwd``.

    Returns ``(output, memwatch_anomalies, artifact_dir)`` where output is combined
    stdout+stderr with the ``--- `` / ``ERRORLEVEL <n> `` footer appended
    (trailing space + CRLF, as run-all.cmd did) and any MEMWATCH warning
    stripped. ``memwatch_anomalies`` is the leak count from that warning (0 if
    none), reported separately like the legacy :check_memwatch step.
    """
    env = dict(os.environ)
    env["TEST_MODE"] = "1"  # keep output stable regardless of as.cfg (see AGENTS.md)
    artifact_dir = _artifact_directory(case, cwd)
    args = _shell_split(case.command)
    if env.get(_ARTIFACT_DIR_ENV):
        args = _redirect_artifact_arguments(args, case, artifact_dir)

    # Run the resolved as.exe but present argv[0] as bare "as": the program
    # derives its usage/program name from argv[0], and the .test fixtures were
    # captured with ``set prog=as`` (see run-all.cmd), so they say "as ...".
    proc = subprocess.run(
        ["as"] + args,
        executable=PROG,
        cwd=cwd,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )

    stdout, anomalies = _strip_memwatch(proc.stdout)
    stdout = _normalize_artifact_paths(stdout, artifact_dir, cwd)
    footer = b"--- \r\n" + f"ERRORLEVEL {proc.returncode} \r\n".encode("latin-1")
    return stdout + footer, anomalies, artifact_dir


def _strip_memwatch(data: bytes) -> tuple[bytes, int]:
    """Remove the MEMWATCH leak warning; return (cleaned, anomaly_count)."""
    m = _MEMWATCH_RE.search(data)
    if not m:
        return data, 0
    anomalies = int(m.group(1))
    return _MEMWATCH_RE.sub(b"", data), anomalies


def _shell_split(command: str) -> list[str]:
    """Split a command line the way cmd.exe would for the .test fixtures.

    Fixtures use double quotes (decoded from ! / _X0) to group arguments that
    contain spaces, e.g. ``date 1.adf fonts "20.02.2024 12:34:56.78"``. A simple
    quote-aware splitter matches the legacy runner, which relied on cmd's own
    tokenisation.
    """
    args: list[str] = []
    cur = ""
    in_quotes = False
    started = False
    for ch in command:
        if ch == '"':
            in_quotes = not in_quotes
            started = True
        elif ch == " " and not in_quotes:
            if started:
                args.append(cur)
                cur = ""
                started = False
        else:
            cur += ch
            started = True
    if started:
        args.append(cur)
    return args


def test_e2e(case: Case, tmp_path: Path) -> None:
    # Run in an isolated copy so writes never touch the repo (tmp_path is
    # created fresh per test and auto-removed by pytest).
    sandbox = _make_sandbox(case, tmp_path)
    output, memwatch_anomalies, artifact_dir = _run_program(case, cwd=sandbox)

    # A dev-build memory leak is surfaced as a warning, not a failure, so it
    # doesn't mask output regressions (mirrors the legacy :check_memwatch).
    if memwatch_anomalies:
        warnings.warn(
            f"MEMWATCH detected {memwatch_anomalies} leak(s) in: as {case.command}",
            stacklevel=2,
        )

    # The general banner keeps the volatile build number on line 6.
    skip = 6 if case.feature == "_general" else None

    expected = _normalize_environment_paths(_normalize_elapsed_times(case.test_file.read_bytes()))
    output = _normalize_environment_paths(_normalize_elapsed_times(output))
    msg = diff_like_check_exe(expected, output, skip_line=skip)
    assert msg is None, (
        f"output/ERRORLEVEL mismatch for: as {case.command}\n{msg}"
    )

    if case.adf_expected is not None:
        _assert_result_crc(case, artifact_dir, case.adf_expected, "result.adf", "ADF")
    if case.dat_expected is not None:
        _assert_result_crc(case, artifact_dir, case.dat_expected, "result.dat", "external file")


def _assert_result_crc(
    case: Case, artifact_dir: Path, expected_file: Path, produced_name: str, label: str
) -> None:
    produced = artifact_dir / produced_name
    assert produced.is_file(), (
        f"{label} check for 'as {case.command}': expected {produced_name} "
        f"to be produced, but it does not exist"
    )
    expected_crc = crc32(expected_file)
    actual_crc = crc32(produced)
    assert actual_crc == expected_crc, (
        f"{label} CRC mismatch for 'as {case.command}': "
        f"expected {expected_crc:08X}, got {actual_crc:08X}"
    )
