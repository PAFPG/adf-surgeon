param(
  [Parameter(Mandatory = $false)]
  [string]$HeaderPath = 'version.h',

  [Parameter(Mandatory = $false)]
  [string]$OutputPath = 'scripts\tmp\adf_surgeon_release_version.rcinc',

  [Parameter(Mandatory = $false)]
  [string]$OriginalFilename = 'as.exe'
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot

$resolvedHeaderPath = if ([System.IO.Path]::IsPathRooted($HeaderPath)) {
  $HeaderPath
} else {
  Join-Path $repoRoot $HeaderPath
}

$resolvedOutputPath = if ([System.IO.Path]::IsPathRooted($OutputPath)) {
  $OutputPath
} else {
  Join-Path $repoRoot $OutputPath
}

if (-not (Test-Path -LiteralPath $resolvedHeaderPath)) {
  throw "Version header not found: $resolvedHeaderPath"
}

$content = Get-Content -LiteralPath $resolvedHeaderPath -Raw -Encoding Ascii

function Get-DefineValue {
  param([string]$Text, [string]$Name)
  $match = [regex]::Match($Text, ('(?m)^#define\s+' + [regex]::Escape($Name) + '\s+(.+?)\s*$'))
  if (-not $match.Success) { throw "Missing define: $Name" }
  return $match.Groups[1].Value.Trim()
}

$build = Get-DefineValue -Text $content -Name 'VERSION'
$date  = (Get-DefineValue -Text $content -Name 'COMPILE_DATE').Trim('"')

$version = (Get-DefineValue -Text $content -Name 'VERSION_STRING').Trim('"')
$parts = $version.Split('.')
if ($parts.Length -eq 2) { $parts += '0' }
$rcFileVersion = ($parts -join ',') + ",$build"
$rcVersionString = "$version build $build ($date)"
$rcOriginalFilename = Split-Path -Leaf $OriginalFilename

$rcContent = '#define ADF_SURGEON_RC_FILEVERSION '    + $rcFileVersion    + "`r`n" +
             '#define ADF_SURGEON_RC_VERSION_STRING "' + $rcVersionString  + '"'    + "`r`n" +
             '#define ADF_SURGEON_RC_ORIGINAL_FILENAME "' + $rcOriginalFilename + '"' + "`r`n"

$outputDir = Split-Path -Parent $resolvedOutputPath
if ($outputDir -and -not (Test-Path -LiteralPath $outputDir)) {
  New-Item -ItemType Directory -Path $outputDir -Force | Out-Null
}

[System.IO.File]::WriteAllText(
  $resolvedOutputPath,
  $rcContent + [Environment]::NewLine,
  [System.Text.Encoding]::ASCII
)
