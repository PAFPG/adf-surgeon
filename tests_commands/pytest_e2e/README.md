# ADF Surgeon E2E tests (pytest)

An end-to-end suite that runs the `as` binary and checks three things per case:

1. **Console output** - combined stdout+stderr must match the body of the
   case's `.test` file.
2. **ERRORLEVEL** - the process exit code must match the `ERRORLEVEL` footer of
   the `.test` file.
3. **External artifacts** - if the case has a sibling `.adf` / `.dat`, the
   produced `result.adf` / `result.dat` must match it by CRC32.

Each `<feature>/tests/*.test` file becomes one parametrized pytest case, found
automatically at collection time, so adding a case needs no change to the
harness. The output comparison is implemented in pure Python (line by line,
insensitive to the EOL style), so no helper executable is needed.

## Test data

The disk images used by the cases are generated from scratch by
`tests_commands/_shared/generate_shared_fixtures.py` (it needs a built `as.exe`) and
contain no third-party content: a small OFS disk (`pub1.adf`) with directories, text,
binary and `$VER` files, a modified copy (`pub2.adf`), an FFS disk with duplicated
data, disks with deleted files, orphans, damaged boot/root blocks, bad dates, a
damaged bitmap, bad-sector markers, a blank disk, truncated and over-long dumps, and a
DMS archive. Cases name the image they use on the command line, and only that file is
copied into the sandbox. Usage texts, unit conversion, name hashing and the like need
no image at all. Add your own `.test` cases and fixtures next to the existing ones to
cover more.

The expected outputs are a record of the program's current behaviour. After changing
the generator, re-record the affected cases.

## Running

From Windows `cmd`:

```cmd
tests_commands\pytest_e2e\run-pytest.cmd            :: all features
tests_commands\pytest_e2e\run-pytest.cmd date       :: only the `date` feature
tests_commands\pytest_e2e\run-pytest.cmd date -v    :: feature + pytest args
tests_commands\pytest_e2e\run-pytest.cmd -k report  :: any pytest args
```

Directly with pytest:

```cmd
cd tests_commands\pytest_e2e
python -m pytest                 :: all
python -m pytest --feature date  :: one feature
python -m pytest -k "format"     :: substring match on test ids
```

Requires Python with pytest. Disk images are stored compressed (`*.adf.zst`, Zstandard)
and unpacked in memory or into the case's sandbox by the runner (about a millisecond per
image), which needs Python 3.14+ (standard library `compression.zstd`) or
`pip install zstandard`.

## Which binary is tested

By default the suite runs `..\..\as.exe` relative to `tests_commands/`, i.e. the
**dev build** (`build.ps1 -BuildType dev -Compiler TCC`). That matters: dev-only
commands such as `dev name-hash` exist only in the dev build, and the expected outputs
were captured against it. Point the suite at a different binary with:

```cmd
set ADF_PROG=C:\path\to\as.exe
```

The program is launched with `argv[0]` presented as bare `as`, so its usage text
prints `as ...` exactly as in the expected outputs.

## RAM-disk artifacts

`run-pytest.cmd` detects `R:` or creates a 1 GB ImDisk RAM disk when
`imdisk.exe` is available. It keeps test inputs in pytest's local sandbox and
redirects only `result.adf` and `result.dat` artifacts to
`R:\adf-surgeon-pytest-artifacts`; CRC checks run against those files there.
The default RAM-disk artifact directory is cleared at the start of each wrapper
run.

To compare the local-output mode, disable the RAM disk for one invocation:

```cmd
set ADF_USE_RAMDISK=0
tests_commands\pytest_e2e\run-pytest.cmd
```

Set `ADF_ARTIFACT_DIR` to use a custom output directory instead of `R:`.

## Filename encoding

`.test` filenames encode characters that are illegal in Windows filenames; the
decoder is `conftest._decode_test_name`:

| In filename  | Decodes to |
| ------------ | ---------- |
| `!` or `_X0` | `"`        |
| `_X1`        | `/`        |
| `_X2`        | `:`        |
| `_X3`        | `*`        |
| `_X4`        | `\|`       |
| `_X5`        | `?`        |

## Sandbox per case

Every case copies its feature directory (without `tests/`) into pytest's
temporary directory and runs there, so a run never modifies the repository.
