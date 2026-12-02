# Building ADF Surgeon

Run commands from the repository root. `.\build.ps1` defaults to a TCC Win64
development build at `as.exe`. See the [README](../README.md) for command usage.

## Windows HTML documentation

The Windows release and the VS Code **Build: HTML documentation** task require
Pandoc. Install it with `winget install --id JohnMacFarlane.Pandoc`. The build
checks `PATH` first and also detects a per-user installation at
`%LOCALAPPDATA%\Pandoc\pandoc.exe` when VS Code still has the old `PATH`.

## Native Linux core

On Debian (including WSL), install `build-essential` to build and `zstd` to
unpack the public test fixtures for `make smoke`. Run from the checkout:

```sh
make -j4
make smoke
build/native/as --help
build/native/as image create blank.adf
build/native/as image format blank.adf --fs=ffs --out=formatted.adf
build/native/as fs dir formatted.adf
build/native/as sector dump formatted.adf 0
```

The native executable uses the same command registry and handlers as Windows,
with no separate Linux source tree. `build/native/as --help` lists 58 regular
commands. Run `make dev` for `build/native-dev/as`, which additionally registers
`dev name-hash`, `dev db-add` and `dev wipe-by-header-key`.

| Group | Operations |
| --- | --- |
| `image` | `create` (including `--from-file` and `--from-dir`), `format`, `date`, `label` |
| `fs` | `bam`, `comment`, `compare`, `copy-dates`, `date`, `delete`, `dir`, `extract`, `extract-all`, `hash-chain`, `import`, `info`, `mkdir`, `normalize-dates`, `protect`, `rename`, `repair`, `repair-saddam`, `replace`, `type`, `undelete` |
| `sector` | `compare`, `convert-position`, `copy`, `dump`, `duplicates`, `export`, `fill`, `import`, `list-bad`, `patch`, `restore-bad`, `wipe`, `wipe-matching` |
| `block` | `checksum-recalculate`, `install-bb`, `list`, `references`, `show` |
| `recover` / `clean` | `recover files`, `recover orphans`, `clean deleted`, `clean orphans` |
| `show` | `8svx`, `font`, `icon`, `keymap`, `system-configuration`, `version` |
| Standalone | `archive`, `fingerprint`, `identify`, `report`, `search` |

`sector compare` and `sector duplicates` return the number of differing or
duplicated units. On Linux the exit status for a count above 255 is 255, not
zero; use the normal (non-quiet) output for the full count. For example:

```sh
build/native/as sector compare adf-to-adf first.adf second.adf --brief
build/native/as fingerprint disk first.adf --md5 --raw
build/native/as block show first.adf 880
build/native/as fs hash-chain first.adf
```

**Linux output policy:** editing a standard DD/HD raw ADF normally saves the
original as `disk__1.adf` (or the next available number) and atomically replaces
`disk.adf` with the updated image. A failed backup leaves the original unchanged.
Use `--no-backup` (`-nb`) to replace the image without a copy, `--out=new.adf`
to write a separate new image, or `--dry-run` to write nothing. In-place editing
refuses symbolic links as the source filename. Host exports and new images
still require unused output names. For example:

```sh
build/native/as fs mkdir disk.adf Work --out=with-work.adf
build/native/as fs import with-work.adf notes.txt Work/notes.txt --out=with-notes.adf
build/native/as fs extract with-notes.adf Work/notes.txt restored.txt
```

**Platform-specific limits:**

- `archive show/list/extract` uses the built-in ADF/Extended ADF, DMS, LZX and
  PowerPacker readers. For extraction specify a new `--out`; use the member name
  when extracting one of several files. Windows DLL/plugin formats (7-Zip, IPF)
  are not included. Ordinary disk commands still take raw ADF, not archive names.
- `identify` uses optional TOSEC or ADF-W data installed beside the binary;
  it does not rename files or rebuild caches on Linux. `search` is read-only;
  collection of matching files/ADFs is not enabled. `--list-db` reports counts.
- `show 8svx` inspects metadata without playing audio or enumerating devices.
  Windows playback remains unchanged. Directory-cache images have restrictions
  on filesystem edits; commands reject writes they cannot perform safely.
- `fs dir` with no options retains the short root-based listing; patterns and
  detail switches use the shared listing implementation. Quote host wildcards
  (e.g. `'images/*.adf'`) to pass them to the CLI instead of the shell.

The native build reads the version header without reserving a build number;
Linux binaries are not packaged for release.

## Build contract

Parameters, in order:

| Parameter | Values | Default |
|---|---|---|
| `BuildType` | `dev`, `release`, `memwatch`, `unit`, `asan` | `dev` |
| `Compiler` | `TCC`, `clang` | `TCC` |
| `Arch` | `win32`, `win64` | `win64` |
| `Optimization` | `native`, `sse2`, `sse42`, `avx2` | `native` |
| `Toolchain` | `msvc`, `mingw-ucrt`, `mingw-msvcrt` | `mingw-ucrt` |
| `MsvcRuntime` | `static`, `dynamic` | `static` |
| `Upx` | `no`, `yes` | `no` |
| `OutputPath` | executable path, relative to the repository or absolute | build-dependent |

Clang honors architecture and CPU selection for every build type. Win64 `sse2`,
`sse42`, and `avx2` target x86-64, x86-64-v2, and x86-64-v3 respectively.
TCC supports both architectures, but only `native`, meaning its normal baseline,
not host CPU tuning. `Toolchain` is ignored for TCC. Release and memwatch never
change the selected compiler. Clang uses LLD, with explicit MSVC
`-fms-runtime-lib=static` or `-fms-runtime-lib=dll`; `MsvcRuntime dynamic` is
invalid outside Clang/MSVC.

```powershell
.\build.ps1 -Compiler clang
.\build.ps1 -BuildType release -Compiler TCC
.\build.ps1 -BuildType release -Compiler clang -Arch win32 -Optimization sse2
.\build.ps1 -Compiler clang -Toolchain msvc -MsvcRuntime dynamic
.\build.ps1 -BuildType asan -Compiler clang
```

ASan requires Clang, available sanitizer runtime files, and `Upx no`. The matching
architecture's sanitizer DLL and available MinGW C++/unwind dependencies are staged
beside the executable. `Upx yes` requires `build\upx.exe`, checks success, and writes
a companion `-upx.exe`, preserving the original. Direct script calls default to
`Upx=no`; the VS Code **Release** task explicitly passes `-Upx yes`, creating
four original and four compressed executables.
The interactive **Build** task prompts for all eight common parameters. An empty
output path uses the profile default. Values are passed as environment data,
preserving spaces and PowerShell metacharacters in output paths.
The version counter is in `build\counter.txt`; versioned builds update `version.h`.
Only release builds embed `resources\icon.ico`, for either compiler, before UPX
compression. Clang compiles icon/version resources using `llvm-rc.exe`; TCC uses
`build\rcedit-x64.exe` from [electron/rcedit](https://github.com/electron/rcedit/releases).
This local tool is ignored by Git, like UPX; provision it separately on another
computer. A missing icon/tool or a failed update fails the build instead of
skipping the icon or metadata. Other profiles do not embed the application icon.
Custom output locations still resolve application assets relative to the executable:
stage `external_dlls\CAPSImg.dll` for IPF and `databases\files.xml` for file
identification at those subpaths when running relocated binaries.

## Compiler paths and VS Code

Use **Configure: Compiler paths** or:

```powershell
.\configure-compiler-path.ps1 -CompilerTarget mingw-ucrt -CompilerPath C:\llvm-mingw\bin\clang.exe
```

Targets `msvc`, `mingw-ucrt`, `mingw-msvcrt`, `tcc-x86`, and `tcc-x64` save
`CLANG_MSVC`, `CLANG_MINGW_UCRT`, `CLANG_MINGW_MSVCRT`, `TCC_X86`, and `TCC_X64`
respectively. Builds read process variables first, then saved user values.
A saved path works immediately when its process variable is unset; an existing
process value takes precedence until cleared or VS Code restarts.
An explicitly invalid path fails without fallback. MinGW requires its matching
configured variable, because the GNU target triple alone cannot identify its CRT.
Clang/MSVC and TCC can otherwise use PATH, with Clang target validation.
TCC needs complete Windows API headers. If an older Win32 package lacks
`include\winapi\winnls.h`, copy that architecture-neutral header from the matching
complete TCC Win64 installation.
The same applies to missing COM/RPC headers and their header dependencies; preserve
existing files. Some old Win32 import definitions also lack
`TzSpecificLocalTimeToSystemTime`: back up `lib\kernel32.def` before adding that
export. Do not copy Win64 binary libraries into the Win32 installation.
Win32 IPF support requires a Win32 `external_dlls\CAPSImg.dll`; a Win64 DLL cannot
be loaded by the Win32 executable.

VS Code uses `Build: <compiler> (<type>)` labels and defaults to **Build: tcc (dev)**.
Both checkouts share the **Release**, **Test: E2E**, and generic build tasks.
In the private checkout, open `adf-surgeon-private.code-workspace` to also use
**Format: clang-format** and the private integration tasks.

## MEMWATCH (optional)

MEMWATCH is an optional third-party leak tracker in `utils\memwatch.c` and
`utils\memwatch.h`. If these files are absent or placeholders, `BuildType memwatch`
fails clearly; TCC dev and unit builds omit instrumentation instead.
Install the original files from <https://github.com/linkdata/memwatch> when needed.
Both compilers support memwatch when its implementation is available.

## Release bundle

```powershell
.\release.ps1                              # OutputPath=dist, Upx=no
.\release.ps1 -Upx yes -OutputPath dist
```

Exactly four Clang/MinGW release variants are packaged: `as.exe` (Win64/SSE2, recommended), `as-win32.exe`
(Win32/SSE2/MSVCRT), `as-sse42.exe` (Win64/x86-64-v2), and `as-avx2.exe`
(Win64/x86-64-v3). TCC and machine-specific `native` variants are not published.
Win64 uses UCRT; Win32 uses MSVCRT. Configure both `CLANG_MINGW_UCRT` and
`CLANG_MINGW_MSVCRT` before packaging.
Each binary is smoke-tested by creating, formatting, and listing a blank image.
After building, the script stages shared assets in the output directory and creates
ZIPs according to [release-packages.psd1](../release-packages.psd1). Its `Common`
list contains file paths or wildcard patterns relative to the repository when
staging and relative to the output directory when packaging. The default includes
`databases\files.xml`, `docs\*.md`, the README, installation guide, logo, and both
license files; executable bundles never include database caches.

Cache files are ignored by Git and used only as inputs to the database ZIPs.
With no cache files a clean clone builds the executable bundles only. When
`databases\tosec.cache` exists locally, the release also builds `databases.zip`;
when both that file and `databases\adfw.cache` exist, it also builds
`databases-full.zip`. To use inputs outside the checkout, pass `-TosecCachePath`
with the TOSEC cache file or `-FullDatabasesPath` with a `databases` directory
containing both caches and the shared database assets. Only use caches you are
allowed to redistribute.

Each entry in `Packages` defines `Name` and `Files`. `{common}` in `Files` expands
the shared list; `{build_number}` in `Name` expands the final value of
`build\counter.txt` after all four builds. This is the common release identifier,
not a promise that every executable has the same embedded version (each build
increments the counter). For example:

```powershell
@{
  Common = @('databases\files.xml', 'docs\*.md', 'LICENSE.md')
  Packages = @(
    @{
      Name = 'adf-surgeon-{build_number}.zip'
      Files = @('{common}', 'as.exe')
    }
  )
}
```

The default names are `adf-surgeon-<number>.zip`, plus `-win32`, `-sse42`, and
`-avx2` variants. With `-Upx yes`, another four ZIPs with an `-upx` suffix are
created; manifest entries marked `Upx = $true` are otherwise skipped.
Each archive contains exactly its selected executable and shared assets, with
relative directory structure preserved and no enclosing `dist` folder.
Missing inputs fail packaging. Unlisted files in the output directory are ignored.
`SHA256SUMS.txt` covers all executables and ZIPs generated by the release.
Only known obsolete bundle files are removed; arbitrary output directory contents
are never recursively cleared.

### Release E2E command tests

The VS Code **Release** task prompts for a command E2E suite (default `smoke`)
and, independently, for Windows Sandbox (default `no`). From PowerShell:

```powershell
.\release.ps1 -E2E smoke
.\release.ps1 -E2E full -RunReleaseTests
```

| E2E selection | What runs before packaging |
| --- | --- |
| `none` | No pytest suite. The built-in executable checks still run for all variants. This is the default when invoking `release.ps1` directly. |
| `smoke` | The public release-compatible command E2E selection, using the public checkout's fixtures. |
| `full` | The public selection plus additional command E2E cases with the extended private fixtures. |

When the suite lives in the other checkout, the script expects the matching
`github\adf-surgeon` and `private\adf-surgeon` trees under a common parent. A
missing requested suite or a failed test stops the release. Both selections test
only the freshly built Win64/SSE2 `as.exe` from the chosen `-OutputPath`, not the
fixture checkout's executable.

These are CLI integration tests, not the C unit tests (`BuildType=unit`). They use
release-compatible command assertions, not legacy dev-build output snapshots,
dev-only commands, or tests that need optional archives/DLLs or database caches
outside the selection. The standalone **Test: E2E** task and `run-pytest.cmd`
still default to the dev executable and their usual collection. The Release
selections require Python with pytest and Zstandard support, as described in
[the E2E guide](../tests_commands/pytest_e2e/README.md).

### Windows Sandbox release smoke test

Run `.\release.ps1 -RunReleaseTests` on a Windows host with Windows Sandbox
installed and enabled. The existing per-binary host smoke tests still run. After
packaging and before generating checksums, Sandbox tests the freshly built
`adf-surgeon-<number>.zip` (Win64/SSE2, non-UPX even with `-Upx yes`). It runs the
packaged `as.exe` to create, format, and list an empty FFS disk image. The test
uses no fixtures; a failure stops the release before checksum generation.

To check an existing baseline ZIP without rebuilding (replace `6820` with its
actual build number):

```powershell
.\scripts\invoke-sandbox-smoke.ps1 `
    -PackagePath (Resolve-Path .\dist\adf-surgeon-6820.zip).Path `
    -TestScript (Resolve-Path .\scripts\test-release-sandbox.ps1).Path
```

### Packaging without rebuilding

To package an already prepared directory without rebuilding, use the standalone
tool (the build number is explicit so old binaries are not silently mislabeled):

```powershell
.\scripts\package-release.ps1 -SourcePath dist -BuildNumber 6820
.\scripts\package-release.ps1 -SourcePath dist -BuildNumber 6820 -IncludeUpx
.\scripts\package-release.ps1 -SourcePath dist -BuildNumber 6820 -ManifestPath custom.psd1
```

This tool only writes ZIPs; it neither stages assets nor regenerates checksums.
Run its self-contained regression tests with
`powershell -NoProfile -File scripts\test-package-release.ps1`.

## Unit tests

```powershell
.\build.ps1 -BuildType unit              # TCC, writes test_tcc.exe
.\build.ps1 -BuildType unit -Compiler clang
python unit_tests\run_unit_tests.py       # unpack images, run tests, clean up
```

The actual MinUnit suite lives in `unit_tests`. Without installed MEMWATCH it
builds without instrumentation. Its fixtures come from `unit_tests\fixtures`;
run binaries from the repository root. Disk images remain compressed as
`*.adf.zst`; `unit_tests\run_unit_tests.py` temporarily unpacks them and removes
only its own unpacked files, even on failure. It requires Python 3.14+ or
`zstandard`. The build itself does not unpack images.
`unit_tests\fixtures\generate_fixtures.py` needs a built `as.exe` and generates
images without third-party content. Fixture macros are listed in
`unit_tests\test_adf_operations.c`. IPF tests require `IPF_TEST_IMAGE` and
`external_dlls\CAPSImg.dll`; they skip when the image is absent.

E2E tests use `tests_commands\pytest_e2e\run-pytest.cmd`.
See the [E2E guide](../tests_commands/pytest_e2e/README.md) for output, exit-code,
and image comparisons. Use the PowerShell scripts `scripts\test-version.ps1`
and `scripts\test-windows-resources.ps1` to check version metadata and the
post-link resource update, including rollback on failure.
