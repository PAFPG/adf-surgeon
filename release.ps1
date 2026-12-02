[CmdletBinding()]
param(
  [ValidateSet('no', 'yes')]
  [string]$Upx = 'no',
  [string]$OutputPath = 'dist',
  [string]$TosecCachePath,
  [string]$FullDatabasesPath,
  [switch]$RunReleaseTests,
  [ValidateSet('none', 'smoke', 'full')]
  [string]$E2E = 'none'
)

$ErrorActionPreference = 'Stop'

$localDatabases = Join-Path $PSScriptRoot 'databases'
$localTosecCache = Join-Path $localDatabases 'tosec.cache'
if (-not $PSBoundParameters.ContainsKey('FullDatabasesPath') -and
    (Test-Path -LiteralPath $localTosecCache -PathType Leaf) -and
    (Test-Path -LiteralPath (Join-Path $localDatabases 'adfw.cache') -PathType Leaf)) {
  $FullDatabasesPath = $localDatabases
}
if ($FullDatabasesPath) {
  $FullDatabasesPath = (Resolve-Path -LiteralPath $FullDatabasesPath).Path
  if (-not (Test-Path -LiteralPath $FullDatabasesPath -PathType Container) -or
      (Split-Path -Leaf $FullDatabasesPath) -ne 'databases') {
    throw 'FullDatabasesPath must point to a databases directory.'
  }
  foreach ($name in @('tosec.cache', 'adfw.cache')) {
    if (-not (Test-Path -LiteralPath (Join-Path $FullDatabasesPath $name) -PathType Leaf)) {
      throw "The full database package requires $name in $FullDatabasesPath."
    }
  }
}
if (-not $PSBoundParameters.ContainsKey('TosecCachePath')) {
  if ($FullDatabasesPath) { $TosecCachePath = Join-Path $FullDatabasesPath 'tosec.cache' }
  elseif (Test-Path -LiteralPath $localTosecCache -PathType Leaf) { $TosecCachePath = $localTosecCache }
}
if ($TosecCachePath) {
  if (-not (Test-Path -LiteralPath $TosecCachePath -PathType Leaf)) {
    throw "TOSEC cache is not a file: $TosecCachePath"
  }
  $TosecCachePath = (Resolve-Path -LiteralPath $TosecCachePath).Path
}
$repoRoot = $PSScriptRoot
$e2eRoot = $repoRoot
if ($E2E -ne 'none') {
  $suiteDir = 'tests_commands\pytest_e2e'
  $fullSelection = Join-Path $suiteDir 'release-full.psd1'
  $isPrivate = ((Split-Path -Leaf (Split-Path -Parent $repoRoot)) -eq 'private') -or
    (Test-Path -LiteralPath (Join-Path $repoRoot $fullSelection) -PathType Leaf)
  $sibling = if ($E2E -eq 'smoke' -and $isPrivate) { 'github' }
    elseif ($E2E -eq 'full' -and -not $isPrivate) { 'private' }
  if ($sibling) {
    $e2eRoot = [IO.Path]::GetFullPath((Join-Path $repoRoot "..\..\$sibling\$(Split-Path -Leaf $repoRoot)"))
  }
  $requiredFiles = @((Join-Path $suiteDir 'run-pytest.cmd'))
  if ($E2E -eq 'full') { $requiredFiles += $fullSelection }
  foreach ($file in $requiredFiles) {
    $requiredPath = Join-Path $e2eRoot $file
    if (-not (Test-Path -LiteralPath $requiredPath -PathType Leaf)) {
      throw "Release E2E ($E2E) requires $requiredPath. Release aborted."
    }
  }
}
Set-Location $repoRoot
. (Join-Path $repoRoot 'scripts\version-common.ps1')
Invoke-VersionedAction -RepoRoot $repoRoot -GeneratedPaths 'version.h' -Action {
param($releaseMetadata)

$resolvedDistDir = if ([System.IO.Path]::IsPathRooted($OutputPath)) {
  $OutputPath
}
else {
  Join-Path $repoRoot $OutputPath
}

if ($Upx -eq 'yes' -and -not (Test-Path -LiteralPath (Join-Path $repoRoot 'build\upx.exe') -PathType Leaf)) {
  throw 'UPX requested, but build\upx.exe is unavailable.'
}
New-Item -ItemType Directory -Path $resolvedDistDir -Force | Out-Null

# as.exe (clang, Win64, SSE2 baseline) is the recommended general-purpose download.
# Machine-specific `native` builds are not part of the bundle.
$variants = @(
  @{ Compiler = 'clang'; Toolchain = 'mingw-ucrt'; Arch = 'win64'; Optimization = 'sse2';  Output = 'as.exe' },
  @{ Compiler = 'clang'; Toolchain = 'mingw-msvcrt'; Arch = 'win32'; Optimization = 'sse2';  Output = 'as-win32.exe' },
  @{ Compiler = 'clang'; Toolchain = 'mingw-ucrt'; Arch = 'win64'; Optimization = 'sse42'; Output = 'as-sse42.exe' },
  @{ Compiler = 'clang'; Toolchain = 'mingw-ucrt'; Arch = 'win64'; Optimization = 'avx2';  Output = 'as-avx2.exe' }
)

# Only remove names owned by this bundle; never recursively clear OutputPath.
foreach ($name in @('as-tcc.exe', 'as-tcc-upx.exe', 'as-win64-sse2.exe', 'as-win64-sse42.exe', 'as-win64-avx2.exe', 'as-win32-sse2.exe')) {
  Remove-Item -LiteralPath (Join-Path $resolvedDistDir $name) -Force -ErrorAction SilentlyContinue
}
if ($Upx -eq 'no') {
  foreach ($variant in $variants) {
    Remove-Item -LiteralPath (Join-Path $resolvedDistDir ($variant.Output -replace '\.exe$', '-upx.exe')) -Force -ErrorAction SilentlyContinue
  }
}

$buildPs1 = Join-Path $repoRoot 'build.ps1'

foreach ($variant in $variants) {
  $targetPath = Join-Path $resolvedDistDir $variant.Output
  $buildParams = @{
    BuildType    = 'release'
    Compiler     = $variant.Compiler
    Toolchain    = $variant.Toolchain
    Arch         = $variant.Arch
    Optimization = $variant.Optimization
    OutputPath   = $targetPath
    Upx          = $Upx
    VersionMetadata = $releaseMetadata
  }
  Write-Host ("[release] Building $($variant.Compiler) $($variant.Arch)/$($variant.Optimization) -> $targetPath")

  & $buildPs1 @buildParams
  if ($LASTEXITCODE -ne 0) {
    throw "Release build failed for $($variant.Compiler) $($variant.Arch)/$($variant.Optimization)."
  }

  # Smoke test without any fixtures: create a blank image, format it and list the (empty) root directory.
  Assert-VersionIdentity -ExePath $targetPath -Metadata $releaseMetadata -Arguments @() -ExpectedExitCode 9004
  if ($Upx -eq 'yes') {
    Assert-VersionIdentity -ExePath ($targetPath -replace '\.exe$', '-upx.exe') -Metadata $releaseMetadata -Arguments @() -ExpectedExitCode 9004
  }
  Write-Host "[release] Smoke-testing $($variant.Output)"
  $smokeDir = Join-Path $repoRoot ('build\release-smoke-' + [guid]::NewGuid().ToString('N'))
  New-Item -ItemType Directory -Path $smokeDir -Force | Out-Null
  try {
    $blankAdf = Join-Path $smokeDir 'blank.adf'
    $formattedAdf = Join-Path $smokeDir 'formatted.adf'
    & $targetPath image create $blankAdf | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Smoke test: image create failed for $($variant.Output)." }
    & $targetPath image format $blankAdf --fs=ffs "--out=$formattedAdf" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Smoke test: image format failed for $($variant.Output)." }
    $dirOutput = (& $targetPath fs dir $formattedAdf 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0 -or $dirOutput -notmatch 'Directory empty') {
      throw "Smoke test: fs dir did not report an empty directory for $($variant.Output)."
    }
  }
  finally {
    Remove-Item -LiteralPath $smokeDir -Recurse -Force -ErrorAction SilentlyContinue
  }

}

if ($E2E -ne 'none') {
  $testBinary = Join-Path $resolvedDistDir 'as.exe'
  Write-Host "[release] Running E2E tests ($E2E) from $e2eRoot against $testBinary"
  & (Join-Path $repoRoot 'scripts\invoke-release-e2e.ps1') -SuiteRoot $e2eRoot `
    -ExePath $testBinary -Full:($E2E -eq 'full')
}

$bundleFiles = @($variants | ForEach-Object { Join-Path $resolvedDistDir $_.Output })
if ($Upx -eq 'yes') { $bundleFiles += @($bundleFiles | ForEach-Object { $_ -replace '\.exe$', '-upx.exe' }) }
$manifestPath = Join-Path $repoRoot 'release-packages.psd1'
$manifest = Import-PowerShellDataFile -LiteralPath $manifestPath
foreach ($pattern in $manifest.Common) {
  $assets = @(Get-ChildItem -Path (Join-Path $repoRoot $pattern) -Force)
  if ($assets.Count -eq 0) {
    throw "No release assets match: $pattern"
  }
  foreach ($asset in $assets) {
    $relativePath = $asset.FullName.Substring($repoRoot.Length + 1)
    $destination = Join-Path $resolvedDistDir $relativePath
    New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force | Out-Null
    if ($asset.FullName -ne $destination) {
      Copy-Item -LiteralPath $asset.FullName -Destination $destination -Recurse -Force
    }
  }
}
& (Join-Path $repoRoot 'docs\build-html.ps1') -OutputDirectory $resolvedDistDir
if (-not $TosecCachePath) {
  Write-Warning 'databases.zip not built. Provide a local TOSEC cache or pass -TosecCachePath.'
}
$packages = @(& (Join-Path $repoRoot 'scripts\package-release.ps1') `
    -SourcePath $resolvedDistDir -ManifestPath $manifestPath -BuildNumber $releaseMetadata.BuildNumber -IncludeUpx:($Upx -eq 'yes') `
    -TosecCachePath $TosecCachePath -FullDatabasesPath $FullDatabasesPath)
if ($RunReleaseTests) {
  $baselineName = "adf-surgeon-$($releaseMetadata.BuildNumber).zip"
  $baseline = @($packages | Where-Object { $_.Name -eq $baselineName })
  if ($baseline.Count -ne 1) {
    throw "Expected exactly one newly packaged baseline ZIP: $baselineName"
  }
  & (Join-Path $repoRoot 'scripts\invoke-sandbox-smoke.ps1') -PackagePath $baseline[0].FullName `
    -TestScript (Join-Path $repoRoot 'scripts\test-release-sandbox.ps1')
}
$bundleFiles += @($packages | ForEach-Object { $_.FullName })
$checksumLines = $bundleFiles | ForEach-Object { Get-Item -LiteralPath $_ } |
Sort-Object Name |
ForEach-Object { '{0} *{1}' -f (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant(), $_.Name }
$checksumPath = Join-Path $resolvedDistDir 'SHA256SUMS.txt'
[System.IO.File]::WriteAllText($checksumPath, (($checksumLines -join "`n") + "`n"), [System.Text.UTF8Encoding]::new($false))
Write-Host "[release] SHA-256 checksums -> $checksumPath"

Write-Host ""
Write-Host "[release] All variants built in: $resolvedDistDir"
Get-ChildItem -LiteralPath $resolvedDistDir -Filter '*.exe' |
Sort-Object Name |
Select-Object Name, @{ Name = 'KB'; Expression = { [math]::Round($_.Length / 1KB, 1) } } |
Format-Table -AutoSize |
Out-Host
}
