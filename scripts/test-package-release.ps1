$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Add-Type -AssemblyName System.IO.Compression.FileSystem

$packager = Join-Path $PSScriptRoot 'package-release.ps1'
$manifestPath = Join-Path $PSScriptRoot '..\release-packages.psd1'
$manifest = Import-PowerShellDataFile -LiteralPath $manifestPath
$testRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('adf-package-' + [guid]::NewGuid().ToString('N'))
$source = Join-Path $testRoot 'dist with spaces'
New-Item -ItemType Directory -Path $source -Force | Out-Null

function Assert-Equal {
  param($Actual, $Expected, [string]$Message)
  if ($Actual -cne $Expected) {
    throw "$Message`nExpected: $Expected`nActual: $Actual"
  }
}

function Assert-Fails {
  param([scriptblock]$Action, [string]$MessagePattern)
  try { & $Action | Out-Null }
  catch {
    if ($_.Exception.Message -notmatch $MessagePattern) { throw }
    return
  }
  throw "Expected failure matching: $MessagePattern"
}

function Write-TestFile {
  param([string]$RelativePath, [string]$Content)
  $path = Join-Path $source $RelativePath
  New-Item -ItemType Directory -Path (Split-Path -Parent $path) -Force | Out-Null
  [System.IO.File]::WriteAllText($path, $Content)
}

try {
  $commonFiles = @(
    foreach ($pattern in $manifest.Common) {
      if ($pattern -eq 'docs\*.md') { 'docs\guide.md'; 'docs\second.md' }
      else { $pattern }
    }
  )
  $commonFiles += $manifest.Generated
  $binaryPackages = @($manifest.Packages | Where-Object { -not $_.ContainsKey('TosecCache') -and -not $_.ContainsKey('FullDatabases') })
  foreach ($name in $commonFiles) { Write-TestFile $name "asset: $name" }
  foreach ($package in $binaryPackages) {
    foreach ($name in $package.Files) {
      if ($name -ne '{common}') { Write-TestFile $name "binary: $name" }
    }
  }
  Write-TestFile 'unlisted.exe' 'not a release artifact'
  Write-TestFile 'databases\local.cache' 'not distributed'

  $archives = @(& $packager -SourcePath $source -BuildNumber 123 -ManifestPath $manifestPath)
  Assert-Equal $archives.Count 4 'Default release must contain four ZIPs'
  Assert-Equal (@(Get-ChildItem -LiteralPath $source -Filter '*upx.zip').Count) 0 'UPX must be opt-in'

  $archives = @(& $packager -SourcePath $source -BuildNumber 123 -ManifestPath $manifestPath -IncludeUpx)
  Assert-Equal $archives.Count 8 'UPX release must contain eight ZIPs'
  foreach ($package in $binaryPackages) {
    $name = $package.Name.Replace('{build_number}', '123')
    $archive = [System.IO.Compression.ZipFile]::OpenRead((Join-Path $source $name))
    try {
      $expected = @($commonFiles) + @($package.Files | Where-Object { $_ -ne '{common}' })
      $expected = @($expected | ForEach-Object {
        $entryPath = $_.Replace('\', '/')
        if ($entryPath -in @('INSTALLATION.md', 'LICENSE.md', 'THIRD-PARTY-LICENSES.md', 'logo.jpg')) { "docs/$entryPath" }
        else { $entryPath }
      } | Sort-Object)
      $actual = @($archive.Entries | ForEach-Object { $_.FullName } | Sort-Object)
      Assert-Equal ($actual -join '|') ($expected -join '|') "Incorrect contents: $name"
      foreach ($entry in $archive.Entries) {
        $stream = $entry.Open()
        $reader = [System.IO.StreamReader]::new($stream)
        try {
          $originalPath = Join-Path $source $entry.FullName.Replace('/', '\')
          if (-not (Test-Path -LiteralPath $originalPath)) { $originalPath = Join-Path $source $entry.Name }
          $original = [System.IO.File]::ReadAllText($originalPath)
          Assert-Equal ($reader.ReadToEnd()) $original "Incorrect payload: $($entry.FullName)"
        }
        finally { $reader.Dispose() }
      }
    }
    finally { $archive.Dispose() }
  }

  $customManifest = Join-Path $testRoot 'custom.psd1'
  [System.IO.File]::WriteAllText($customManifest, @'
@{
  Common = @('docs')
  Packages = @(
    @{ Name = 'custom-{build_number}.zip'; Files = @('{common}', 'docs\*.md') }
  )
}
'@)
  Write-TestFile 'docs\nested\third.md' 'nested content'
  $custom = @(& $packager -SourcePath $source -BuildNumber 456 -ManifestPath $customManifest)
  $archive = [System.IO.Compression.ZipFile]::OpenRead($custom[0].FullName)
  try {
    Assert-Equal $archive.Entries.Count 4 'Directories must recurse and duplicate paths must be deduplicated'
    Assert-Equal (@($archive.Entries | Where-Object { $_.FullName -eq 'docs/nested/third.md' }).Count) 1 'Nested path must be preserved'
  }
  finally { $archive.Dispose() }

  Remove-Item -LiteralPath (Join-Path $source 'as-avx2.exe')
  Assert-Fails { & $packager -SourcePath $source -BuildNumber 999 -ManifestPath $manifestPath } 'Cannot find path|No package files match'
  Assert-Equal (@(Get-ChildItem -LiteralPath $source -Filter '*999*.zip').Count) 0 'Missing input must fail before writing any ZIP'

  foreach ($invalid in @(
      "@{ Common = @('docs'); Packages = @(@{ Name = '../escape.zip'; Files = @('{common}') }) }",
      "@{ Common = @('..\outside.txt'); Packages = @(@{ Name = 'escape.zip'; Files = @('{common}') }) }",
      "@{ Common = @('docs'); Packages = @(@{ Name = 'empty.zip'; Files = @() }) }",
      "@{ Common = @('docs'); Packages = @(@{ Name = 'same.zip'; Files = @('docs') }, @{ Name = 'same.zip'; Files = @('docs') }) }"
    )) {
    [System.IO.File]::WriteAllText($customManifest, $invalid)
    Assert-Fails { & $packager -SourcePath $source -BuildNumber 1 -ManifestPath $customManifest } 'Invalid or duplicate|outside SourcePath|no file patterns'
  }

  Assert-Equal (@(Get-ChildItem -LiteralPath $source -Filter '*.zip').Count) 9 'Failures must not leave temporary ZIPs'

  Write-TestFile 'as-avx2.exe' 'binary: as-avx2.exe'
  $localDatabases = Join-Path $testRoot 'local\databases'
  $databasePackage = $manifest.Packages | Where-Object { $_.ContainsKey('FullDatabases') }
  foreach ($name in $databasePackage.Files) {
    $path = Join-Path (Split-Path -Parent $localDatabases) $name
    New-Item -ItemType Directory -Path (Split-Path -Parent $path) -Force | Out-Null
    [System.IO.File]::WriteAllText($path, "local: $name")
  }
  $tosecOverride = Join-Path $testRoot 'custom TOSEC.cache'
  [System.IO.File]::WriteAllText($tosecOverride, 'external TOSEC')
  $archives = @(& $packager -SourcePath $source -BuildNumber 123 -ManifestPath $manifestPath `
      -TosecCachePath $tosecOverride -FullDatabasesPath $localDatabases)
  Assert-Equal $archives.Count 6 'Database inputs must add exactly two ZIPs'
  $archive = [System.IO.Compression.ZipFile]::OpenRead((Join-Path $source 'databases.zip'))
  try {
    Assert-Equal $archive.Entries.Count 1 'TOSEC ZIP must contain only the TOSEC cache'
    $reader = [System.IO.StreamReader]::new($archive.GetEntry('databases/tosec.cache').Open())
    try { Assert-Equal ($reader.ReadToEnd()) 'external TOSEC' 'TOSEC ZIP must use the supplied cache' }
    finally { $reader.Dispose() }
  }
  finally { $archive.Dispose() }
  $archive = [System.IO.Compression.ZipFile]::OpenRead((Join-Path $source 'databases-full.zip'))
  try {
    $cacheNames = @($archive.Entries.FullName | Where-Object { $_ -like '*.cache' } | Sort-Object)
    Assert-Equal ($cacheNames -join '|') 'databases/adfw.cache|databases/tosec.cache' 'Full ZIP must contain both local caches'
  }
  finally { $archive.Dispose() }
  Assert-Equal (Test-Path -LiteralPath (Join-Path $source 'databases\tosec.cache')) $false 'TOSEC cache must not be copied to dist'
  Write-Host 'All release packaging tests passed.'
}
finally {
  Remove-Item -LiteralPath $testRoot -Recurse -Force
}
