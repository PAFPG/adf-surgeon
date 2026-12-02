[CmdletBinding()]
param(
  [string]$SourcePath = (Join-Path $PSScriptRoot '..\dist'),
  [string]$ManifestPath = (Join-Path $PSScriptRoot '..\release-packages.psd1'),
  [Parameter(Mandatory = $true)]
  [ValidatePattern('^\d+$')]
  [string]$BuildNumber,
  [switch]$IncludeUpx,
  [string]$TosecCachePath,
  [string]$FullDatabasesPath
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$sourceRoot = (Get-Item -LiteralPath $SourcePath).FullName.TrimEnd('\') + '\'
$manifest = Import-PowerShellDataFile -LiteralPath $ManifestPath
if (-not $manifest.Common -or -not $manifest.Packages) {
  throw 'The manifest must contain Common and Packages lists.'
}

function Resolve-PackageFiles {
  param([string[]]$Patterns, [string]$Root)

  foreach ($pattern in $Patterns) {
    if ([System.IO.Path]::IsPathRooted($pattern)) {
      throw "Package paths must be relative: $pattern"
    }
    if ($pattern -split '[\\/]' -contains '..') {
      throw "Package path is outside SourcePath: $pattern"
    }
    $fullPattern = Join-Path $Root $pattern
    if (-not (Test-Path -Path $fullPattern)) {
      throw "No package files match: $pattern"
    }
    $matches = @(Get-ChildItem -Path $fullPattern -Force)
    if ($matches.Count -eq 0) {
      throw "No package files match: $pattern"
    }
    foreach ($match in $matches) {
      if ($match.PSIsContainer) {
        Get-ChildItem -LiteralPath $match.FullName -Recurse -File -Force
      }
      else {
        $match
      }
    }
  }
}

# Resolve every package before writing any archive, so missing inputs fail early.
$packages = @()
$names = @{}
foreach ($package in $manifest.Packages) {
  if ($package.ContainsKey('Upx') -and $package.Upx -and -not $IncludeUpx) {
    continue
  }
  $isTosecPackage = $package.ContainsKey('TosecCache') -and $package.TosecCache
  if ($isTosecPackage -and -not $TosecCachePath) { continue }
  $root = $sourceRoot
  if ($package.ContainsKey('FullDatabases') -and $package.FullDatabases) {
    if (-not $FullDatabasesPath) { continue }
    $root = (Get-Item -LiteralPath $FullDatabasesPath).Parent.FullName.TrimEnd('\') + '\'
  }
  $name = $package.Name.Replace('{build_number}', $BuildNumber)
  if ($name -notmatch '^[^\\/:*?"<>|{}]+\.zip$' -or $names.ContainsKey($name)) {
    throw "Invalid or duplicate package name: $name"
  }
  $names[$name] = $true
  $patterns = @(
    foreach ($pattern in $package.Files) {
      if ($pattern -eq '{common}') {
        $manifest.Common
        if ($manifest.ContainsKey('Generated')) { $manifest.Generated }
      }
      else { $pattern }
    }
  )
  if ($patterns.Count -eq 0) {
    throw "Package has no file patterns: $name"
  }
  if ($package.ContainsKey('OptionalFiles')) {
    $patterns += @($package.OptionalFiles | Where-Object { Test-Path -LiteralPath (Join-Path $root $_) -PathType Leaf })
  }
  $entryOverrides = @{}
  if ($isTosecPackage) {
    $cache = Get-Item -LiteralPath $TosecCachePath
    if ($cache.PSIsContainer) { throw "TOSEC cache is not a file: $TosecCachePath" }
    $entryOverrides[$cache.FullName] = 'databases/tosec.cache'
    $files = @($cache)
  }
  else {
    $files = @(Resolve-PackageFiles -Patterns $patterns -Root $root | Sort-Object FullName -Unique)
  }
  if ($files.Count -eq 0) {
    throw "Package has no files: $name"
  }
  $packages += @{ Name = $name; Files = $files; Root = $root; EntryOverrides = $entryOverrides }
}
if ($packages.Count -eq 0) {
  throw 'The manifest selected no packages.'
}

foreach ($package in $packages) {
  $destination = Join-Path $sourceRoot $package.Name
  $temporaryPath = Join-Path $sourceRoot ([guid]::NewGuid().ToString('N') + '.zip')
  try {
    $archive = [System.IO.Compression.ZipFile]::Open($temporaryPath, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
      $entryNames = @{}
      foreach ($file in $package.Files) {
        $entryName = if ($package.EntryOverrides.ContainsKey($file.FullName)) {
          $package.EntryOverrides[$file.FullName]
        }
        else { $file.FullName.Substring($package.Root.Length).Replace('\', '/') }
        if ($entryName -notlike '*/*' -and $file.Extension -match '^\.(md|avif|bmp|gif|ico|jpe?g|png|svg|tiff?|webp)$') {
          $entryName = "docs/$entryName"
        }
        if ($entryNames.ContainsKey($entryName)) { throw "Duplicate ZIP entry: $entryName" }
        $entryNames[$entryName] = $true
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
          $archive, $file.FullName, $entryName, [System.IO.Compression.CompressionLevel]::Optimal
        ) | Out-Null
      }
    }
    finally {
      $archive.Dispose()
    }
    Move-Item -LiteralPath $temporaryPath -Destination $destination -Force
    Write-Host "[package] ZIP -> $destination"
    Get-Item -LiteralPath $destination
  }
  finally {
    if (Test-Path -LiteralPath $temporaryPath) {
      Remove-Item -LiteralPath $temporaryPath -Force
    }
  }
}
