[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)][string]$ExePath,
  [Parameter(Mandatory = $true)][string]$SuiteRoot,
  [switch]$Full
)

$ErrorActionPreference = 'Stop'
$exe = Get-Item -LiteralPath $ExePath
if ($exe.PSIsContainer) { throw "Not an executable file: $ExePath" }
$runner = Join-Path $SuiteRoot 'tests_commands\pytest_e2e\run-pytest.cmd'
if (-not (Test-Path -LiteralPath $runner -PathType Leaf)) {
  throw "Release E2E runner not found: $runner"
}

# Use command-level assertions rather than legacy snapshots captured against a dev build.
$tests = @(
  'test_block_recover_clean_groups.py', 'test_fs_groups.py', 'test_image_groups.py',
  'test_lfn.py', 'test_mkdir.py', 'test_output_modes.py', 'test_patch.py',
  'test_sector_groups.py', 'test_system_configuration.py',
  'test_show_dev_groups.py::test_usage_colors_names_and_switches',
  'test_show_dev_groups.py::test_legacy_format_and_developer_command_is_rejected'
)
if ($Full) {
  # This list exists only in the extended fixture checkout.
  $extended = Join-Path $SuiteRoot 'tests_commands\pytest_e2e\release-full.psd1'
  if (-not (Test-Path -LiteralPath $extended -PathType Leaf)) {
    throw "Extended release E2E selection not found: $extended"
  }
  $tests += (Import-PowerShellDataFile -LiteralPath $extended).Tests
}

$environment = @{
  ADF_PROG = $exe.FullName
  ADF_USE_RAMDISK = '0'
  ADF_ARTIFACT_DIR = $null
}
$original = @{}
$scratch = Join-Path $exe.DirectoryName ('.release-e2e-' + [guid]::NewGuid().ToString('N'))
try {
  foreach ($name in $environment.Keys) {
    $original[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
    [Environment]::SetEnvironmentVariable($name, $environment[$name], 'Process')
  }
  & $runner --basetemp "$scratch" -p no:cacheprovider @tests
  if ($LASTEXITCODE -ne 0) {
    throw "Release E2E failed with exit code $LASTEXITCODE. Release aborted before packaging."
  }
}
finally {
  foreach ($name in $original.Keys) {
    [Environment]::SetEnvironmentVariable($name, $original[$name], 'Process')
  }
  if (Test-Path -LiteralPath $scratch) { Remove-Item -LiteralPath $scratch -Recurse -Force }
}
