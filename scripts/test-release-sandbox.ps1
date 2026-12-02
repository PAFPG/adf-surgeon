[CmdletBinding()]
param(
  [Parameter(Mandatory)]
  [string]$PackageRoot,
  [AllowEmptyString()]
  [string]$FixtureRoot,
  [Parameter(Mandatory)]
  [string]$WorkRoot
)

$ErrorActionPreference = 'Stop'
$exe = Join-Path $PackageRoot 'as.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
  throw "Baseline executable missing from package: $exe"
}

$blankAdf = Join-Path $WorkRoot 'blank.adf'
$formattedAdf = Join-Path $WorkRoot 'formatted.adf'
$expectedSize = 901120

Push-Location -LiteralPath $WorkRoot
try {
  & $exe image create $blankAdf | Out-Host
  if ($LASTEXITCODE -ne 0) { throw "image create failed (exit $LASTEXITCODE)." }
  if ((Get-Item -LiteralPath $blankAdf).Length -ne $expectedSize) {
    throw 'image create did not write a standard 880 KiB ADF.'
  }

  & $exe image format $blankAdf --fs=ffs "--out=$formattedAdf" | Out-Host
  if ($LASTEXITCODE -ne 0) { throw "image format failed (exit $LASTEXITCODE)." }
  if ((Get-Item -LiteralPath $formattedAdf).Length -ne $expectedSize) {
    throw 'image format did not write a standard 880 KiB ADF.'
  }
  $signature = [System.IO.File]::ReadAllBytes($formattedAdf)
  if ([System.BitConverter]::ToString($signature, 0, 4) -ne '44-4F-53-01') {
    throw 'Formatted ADF does not have the expected DOS/1 (FFS) signature.'
  }

  $dirOutput = & $exe fs dir $formattedAdf | Out-String
  if ($LASTEXITCODE -ne 0 -or $dirOutput -notmatch 'Directory empty') {
    throw "fs dir did not report an empty directory (exit ${LASTEXITCODE}): $dirOutput"
  }
  Write-Host '[smoke] Packaged as.exe created, formatted, and listed an empty FFS disk.'
}
finally {
  Pop-Location
}
