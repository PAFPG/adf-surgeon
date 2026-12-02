@echo off
rem Run the ADF Surgeon E2E suite (pytest) from Windows cmd.
rem
rem Usage:
rem   run-pytest.cmd                 - run every feature
rem   run-pytest.cmd date            - run only the `date` feature
rem   run-pytest.cmd -k report       - pass extra args straight to pytest
rem   run-pytest.cmd date -v         - feature + extra pytest args
rem
rem The binary under test defaults to ..\..\as.exe (the dev build, which is the
rem only build that includes dev-only commands like `dev name-hash`). Override with:
rem   set ADF_PROG=C:\path\to\as.exe
rem
rem Requires Python with pytest. Nothing else: comparison logic is pure Python,
rem so check.exe is not needed at run time.
setlocal ENABLEDELAYEDEXPANSION

set "SCRIPT_DIR=%~dp0"

rem Find a Python launcher.
set "PY="
where py  >nul 2>&1 && set "PY=py"
if not defined PY where python >nul 2>&1 && set "PY=python"
if not defined PY (
    echo ERROR: Python not found on PATH. Install Python 3 with pytest.
    exit /b 1
)

set "RAM_DISK_DRIVE=r"
set "RAM_ARTIFACT_DIR=%RAM_DISK_DRIVE%:\adf-surgeon-pytest-artifacts"
set "RAM_PYTEST_TMP_DIR=%RAM_DISK_DRIVE%:\adf-surgeon-pytest-tmp-%RANDOM%-%RANDOM%"
set "EXTERNAL_ARTIFACT_DIR=%ADF_ARTIFACT_DIR%"
set "PYTEST_TMP_ARG="

if defined EXTERNAL_ARTIFACT_DIR goto artifact_dir_ready
if /i "%ADF_USE_RAMDISK%"=="0" goto ramdisk_disabled
if exist "%RAM_DISK_DRIVE%:\" goto ramdisk_ready

echo RAM-Disk not found on drive %RAM_DISK_DRIVE%:. Trying to create a 1 GB RAM-Disk...
where imdisk.exe >nul 2>&1
if errorlevel 1 goto ramdisk_unavailable
imdisk -a -s 1024M -m %RAM_DISK_DRIVE%: -o rem -p "/fs:NTFS /Q /Y /a:512 /V:RamDisk"
if errorlevel 1 goto ramdisk_unavailable
if not exist "%RAM_DISK_DRIVE%:\" goto ramdisk_unavailable

:ramdisk_ready
set "ADF_ARTIFACT_DIR=%RAM_ARTIFACT_DIR%"
set "PYTEST_TMP_ARG=--basetemp=%RAM_PYTEST_TMP_DIR%"
if exist "%ADF_ARTIFACT_DIR%" rmdir /s /q "%ADF_ARTIFACT_DIR%"

:artifact_dir_ready
if not exist "%ADF_ARTIFACT_DIR%" mkdir "%ADF_ARTIFACT_DIR%"
echo E2E artifacts: %ADF_ARTIFACT_DIR%
if defined PYTEST_TMP_ARG echo E2E pytest sandbox: %RAM_PYTEST_TMP_DIR%
goto parse_args

:ramdisk_disabled
echo RAM-Disk artifacts disabled; outputs remain in the pytest sandbox.
goto parse_args

:ramdisk_unavailable
echo RAM-Disk unavailable; outputs remain in the pytest sandbox.

:parse_args
rem If the first arg is a bare feature name (not a -flag), turn it into
rem --feature <name>; forward the rest to pytest verbatim (quotes preserved).
rem NOTE: goto/labels cannot live inside a parenthesised ( ) block in batch, so
rem the arg-collection loop is written flat, at top level.
set "FEATURE="
set "REST="
set "FIRST=%~1"
if "%FIRST%"=="" goto run
if "%FIRST:~0,1%"=="-" (
    rem First arg is a pytest flag: forward everything unchanged.
    set "REST=%*"
    goto run
)

rem First arg is a feature name: consume it, collect the rest with quotes.
set "FEATURE=--feature %FIRST%"
shift
:collect
if "%~1"=="" goto run
if defined REST (set "REST=%REST% %1") else (set "REST=%1")
shift
goto collect

:run
pushd "%SCRIPT_DIR%"
%PY% -m pytest %FEATURE% %REST% %PYTEST_TMP_ARG%
set "RC=%ERRORLEVEL%"
popd
if defined PYTEST_TMP_ARG rmdir /s /q "%RAM_PYTEST_TMP_DIR%" >nul 2>&1
exit /b %RC%
