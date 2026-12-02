[CmdletBinding()]
param(
  [ValidateSet('dev', 'release', 'memwatch', 'unit', 'asan')]
  [string]$BuildType = 'dev',

  [ValidateSet('TCC', 'clang')]
  [string]$Compiler = 'TCC',

  [ValidateSet('win32', 'win64')]
  [string]$Arch = 'win64',

  [ValidateSet('native', 'sse2', 'sse42', 'avx2')]
  [string]$Optimization = 'native',

  [ValidateSet('msvc', 'mingw-ucrt', 'mingw-msvcrt')]
  [string]$Toolchain = 'mingw-ucrt',

  [ValidateSet('static', 'dynamic')]
  [string]$MsvcRuntime = 'static',

  [ValidateSet('no', 'yes')]
  [string]$Upx = 'no',

  [string]$OutputPath,
  [hashtable]$VersionMetadata
)

$ErrorActionPreference = 'Stop'

$repoRoot = $PSScriptRoot
Set-Location $repoRoot

$buildDir = Join-Path $repoRoot 'build'
$exeName = 'as.exe'
$versionFile = Join-Path $repoRoot 'version.h'
$releasesDir = Join-Path $buildDir 'releases'
$upxExe = Join-Path $buildDir 'upx.exe'
$rcScript = Join-Path $repoRoot 'scripts\generate_release_rc_version.ps1'
$rcFile = Join-Path $repoRoot 'resources\adf_surgeon_release.rc'
$rcTmpDir = Join-Path $repoRoot 'scripts\tmp'
$resourcesDir = Join-Path $repoRoot 'resources'

$unitExeName = 'test_tcc.exe'

# ============================================================================
# OUTPUT HELPERS
# ============================================================================

function Write-Status {
  param([string]$Message, [string]$Color = 'Yellow')
  Write-Host "   $Message   " -BackgroundColor $Color -ForegroundColor Black
}

function Write-Success { param([string]$Message); Write-Status $Message 'Green' }
function Write-BuildError { param([string]$Message); Write-Status $Message 'Red' }

# ============================================================================
# SOURCE FILE DEFINITIONS
# ============================================================================

$rootSources = @(
  'main.c',
  'utils\adfw.c', 'utils\constants.c', 'utils\print.c', 'utils\globals.c', 'utils\pl_enc.c',
  'utils\color.c', 'utils\bootblocks.c', 'utils\bootblock.c', 'utils\utils.c', 'utils\utils-file.c', 'utils\adf_links.c', 'utils\adf_sector_usage.c',
  'utils\utils-gfx.c', 'utils\utils-ppm.c', 'utils\font.c', 'utils\icon.c', 'utils\import_file.c',
  'utils\blocks.c', 'utils\mfm.c', 'utils\eadf.c', 'utils\ipf.c', 'utils\adf_operations.c', 'utils\adf_extract.c', 'utils\adf_print_sector_details.c', 'utils\adf_repair.c',
  'utils\adf_checksums.c', 'utils\adf_integrity.c', 'utils\adf_filesystem_integrity.c', 'utils\adf_issues.c', 'utils\lfn.c',
  'utils\adf_summary.c', 'utils\adf_file_recovery.c', 'utils\adf_root_dates.c', 'utils\adf_repair_details.c',
  'utils\salvage.c', 'utils\hashchain.c', 'utils\dir_traversal.c', 'utils\adf_file_matching.c',
  'utils\search_token.c', 'utils\search_pattern.c', 'utils\search_engine.c', 'utils\logs.c',
  'utils\xml.c', 'utils\tosec.c', 'utils\file_database.c', 'utils\preferences.c',
  'utils\8svx_parse.c', 'utils\8svx_play.c', 'utils\keymap.c', 'utils\tiny_regex.c', 'utils\version_parse.c', 'utils\dll_diagnostics.c'
)

$commandSources = 'commands\*.c'
$hashSources = 'hashes\*.c'
$entitySources = 'entities\*.c'
$archiveSources = @('archives\*.c', 'archives\dms\*.c', 'archives\lzx\lzx.c', 'archives\pp\pp.c')
$unitTestSources = 'unit_tests\*.c'

$mainSources = $rootSources + @($commandSources) + @($hashSources) + @($entitySources) + $archiveSources

$testRootSources = @(
  'utils\utils.c', 'utils\utils-file.c', 'utils\adf_links.c', 'utils\adf_sector_usage.c', 'utils\adfw.c', 'utils\print.c', 'utils\mfm.c', 'utils\eadf.c',
  'utils\ipf.c', 'utils\adf_operations.c', 'utils\adf_extract.c', 'utils\adf_print_sector_details.c', 'utils\salvage.c', 'utils\hashchain.c', 'utils\font.c', 'utils\icon.c',
  'utils\adf_checksums.c', 'utils\adf_integrity.c', 'utils\adf_filesystem_integrity.c', 'utils\adf_issues.c', 'utils\lfn.c',
  'utils\adf_summary.c', 'utils\adf_file_recovery.c', 'utils\adf_root_dates.c', 'utils\adf_repair_details.c',
  'utils\adf_repair.c', 'utils\dir_traversal.c', 'utils\adf_file_matching.c', 'utils\blocks.c', 'utils\bootblocks.c',
  'utils\bootblock.c', 'utils\color.c', 'utils\globals.c', 'utils\pl_enc.c', 'utils\constants.c',
  'utils\search_token.c', 'utils\search_pattern.c', 'utils\search_engine.c', 'utils\logs.c', 'utils\xml.c',
  'utils\tosec.c', 'utils\file_database.c', 'utils\tiny_regex.c', 'utils\version_parse.c', 'utils\dll_diagnostics.c'
)
$testSources = $testRootSources + @('commands\command.c', 'commands\search.c') + @($entitySources) + @($hashSources) + @($unitTestSources) + $archiveSources

# ============================================================================
# TOOL RESOLUTION
# ============================================================================

function Invoke-ExternalCommand {
  param(
    [Parameter(Mandatory = $true)][string]$FilePath,
    [string[]]$Arguments = @(),
    [Parameter(Mandatory = $true)][string]$FailureMessage
  )

  & $FilePath @Arguments
  if ($LASTEXITCODE -ne 0) {
    throw $FailureMessage
  }
}

function Get-ConfiguredEnvironmentVariable {
  param([Parameter(Mandatory = $true)][string]$Name)

  $configured = [Environment]::GetEnvironmentVariable($Name, [EnvironmentVariableTarget]::Process)
  if (-not $configured) {
    $configured = [Environment]::GetEnvironmentVariable($Name, [EnvironmentVariableTarget]::User)
  }
  return $configured
}

# Resolution order: the environment variable (process, then user), then the command on PATH.
function Resolve-ConfiguredCommand {
  param(
    [Parameter(Mandatory = $true)][string]$EnvironmentVariable,
    [Parameter(Mandatory = $true)][string]$CommandName,
    [Parameter(Mandatory = $true)][string]$FailureMessage
  )

  $configured = Get-ConfiguredEnvironmentVariable -Name $EnvironmentVariable
  if ($configured) {
    if (Test-Path -LiteralPath $configured -PathType Leaf) {
      return (Resolve-Path -LiteralPath $configured).Path
    }

    $configuredCommand = Get-Command $configured -ErrorAction SilentlyContinue
    if ($configuredCommand) {
      return $configuredCommand.Source
    }

    throw "$EnvironmentVariable is set to '$configured', but that command could not be resolved. Set it to a valid executable or clear it to use PATH."
  }

  $command = Get-Command $CommandName -ErrorAction SilentlyContinue
  if ($command) {
    return $command.Source
  }

  throw $FailureMessage
}

function Resolve-Tcc {
  $name = if ($Arch -eq 'win32') { 'TCC_X86' } else { 'TCC_X64' }
  return Resolve-ConfiguredCommand -EnvironmentVariable $name -CommandName 'tcc.exe' -FailureMessage "TCC not found. Configure $name."
}

function Resolve-Clang {
  $name = switch ($Toolchain) {
    'msvc' { 'CLANG_MSVC' }
    'mingw-ucrt' { 'CLANG_MINGW_UCRT' }
    'mingw-msvcrt' { 'CLANG_MINGW_MSVCRT' }
  }
  if ($Toolchain -ne 'msvc' -and -not (Get-ConfiguredEnvironmentVariable -Name $name)) {
    throw "$name must point to the matching llvm-mingw bin\clang.exe."
  }
  $path = Resolve-ConfiguredCommand -EnvironmentVariable $name -CommandName 'clang.exe' -FailureMessage "Clang not found. Configure $name."
  $triple = (& $path -print-target-triple | Out-String).Trim()
  $expected = if ($Toolchain -eq 'msvc') { 'windows-msvc' } else { 'windows-gnu' }
  if ($LASTEXITCODE -ne 0 -or $triple -notmatch "$expected$") {
    throw "Target mismatch: $name must select a $expected compiler; got '$triple'."
  }
  if ($BuildType -eq 'asan') {
    $cpu = if ($Arch -eq 'win32') { 'i386' } else { 'x86_64' }
    $prefix = if ($Toolchain -eq 'msvc') { '' } else { 'lib' }
    $dllName = "${prefix}clang_rt.asan_dynamic-$cpu.dll"
    $runtimeDir = (& $path '-print-runtime-dir' | Out-String).Trim()
    $bin = Split-Path -Parent $path
    $candidates = @(
      (Join-Path $runtimeDir $dllName),
      (Join-Path $bin $dllName),
      (Join-Path $bin "..\i686-w64-mingw32\bin\$dllName")
    )
    $script:asanRuntime = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    if (-not $script:asanRuntime) { throw "ASan runtime $dllName is unavailable for $Toolchain/$Arch." }
  }
  return $path
}

function Resolve-OutputPath {
  if ($OutputPath) {
    if ([System.IO.Path]::IsPathRooted($OutputPath)) { return $OutputPath }
    return Join-Path $repoRoot $OutputPath
  }

  switch ($BuildType) {
    'dev' {
      if ($Compiler -eq 'clang') { return Join-Path $repoRoot 'as_clang.exe' }
      return Join-Path $repoRoot $exeName
    }
    'release' {
      if ($Compiler -eq 'clang') {
        if ($Arch -eq 'win64' -and $Optimization -eq 'native') {
          return Join-Path $repoRoot 'as_clang_release.exe'
        }
        return Join-Path $repoRoot ("dist\as-{0}-{1}.exe" -f $Arch, $Optimization)
      }
      return Join-Path $repoRoot $exeName
    }
    'memwatch' {
      if ($Compiler -eq 'clang') { return Join-Path $repoRoot 'as_clang_memwatch.exe' }
      return Join-Path $repoRoot $exeName
    }
    'unit' {
      if ($Compiler -eq 'clang') { return Join-Path $repoRoot 'test_clang.exe' }
      return Join-Path $repoRoot $unitExeName
    }
    'asan' {
      return Join-Path $repoRoot 'as_asan.exe'
    }
  }
}

function Initialize-OutputDirectory {
  param([Parameter(Mandatory = $true)][string]$Path)
  $parent = Split-Path -Parent $Path
  if ($parent -and -not (Test-Path -LiteralPath $parent)) {
    New-Item -ItemType Directory -Path $parent -Force | Out-Null
  }
}

# ============================================================================
# VERSION MANAGEMENT
# ============================================================================

function Update-Version {
  param([hashtable]$Metadata)
  @"
#ifndef VERSION_H
#define VERSION_H

#define VERSION $($Metadata.BuildNumber)
#define VERSION_STRING "$($Metadata.Version)"
#define COMPILE_DATE "$($Metadata.BuildDate)"

#endif
"@ | Out-File -FilePath $versionFile -Encoding ASCII -Force
}

function Invoke-WithVersionRollback {
  param([Parameter(Mandatory = $true)][scriptblock]$Action)

  . (Join-Path $repoRoot 'scripts\version-common.ps1')
  Invoke-VersionedAction -RepoRoot $repoRoot -GeneratedPaths 'version.h' -Metadata $VersionMetadata -Action {
    param($metadata)
    Update-Version -Metadata $metadata
    & $Action $metadata.BuildNumber
    if ($Upx -eq 'yes') { Compress-WithUpx -Source $resolvedOutput }
  }
}

# ============================================================================
# COMPILER FLAG BUILDERS
# ============================================================================

# Flags shared by all TCC invocations regardless of build type.
# Force-include platform_compat.h before any TU, then add all include paths.
$tccBaseFlags = @(
  $(if ($Arch -eq 'win32') { '-m32' } else { '-m64' }),
  '-include', "$repoRoot/utils/platform_compat.h",
  "-I$buildDir/include", "-I$repoRoot", "-I$repoRoot/utils", "-I$repoRoot/archives"
)

# Flags shared by all clang invocations regardless of build type.
# -std=c99: enforce C99 (stdint.h, stdbool.h, etc. guaranteed; matches TCC dialect)
# -D_CRT_SECURE_NO_WARNINGS: silence MSVC "unsafe" deprecation warnings
# -Wno-everything: suppress all clang diagnostics — TCC is the authoritative warning source
# -include platform_compat.h: force-include before every TU for Windows compatibility shims
$clangBaseFlags = @(
  '-fuse-ld=lld',
  '-std=c99',
  '-D_CRT_SECURE_NO_WARNINGS',
  '-Wno-everything',
  '-include', "$repoRoot/utils/platform_compat.h",
  "-I$repoRoot", "-I$repoRoot/utils", "-I$repoRoot/include"
)
if ($Toolchain -eq 'msvc') {
  $runtime = if ($MsvcRuntime -eq 'dynamic') { 'dll' } else { 'static' }
  $clangBaseFlags += "-fms-runtime-lib=$runtime"
}

# Link libraries required by every build.
$linkLibs = @('-lole32', '-loleaut32', '-lwinmm')

function Get-TccCompileFlags {
  param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('dev', 'release', 'memwatch', 'unit')]
    [string]$Type
  )

  switch ($Type) {
    'release' {
      # No extra flags — TCC's default -O1 is sufficient for a small, fast release binary.
      return @()
    }
    'dev' {
      return @(
        '-DDEBUG',
        '-DMEMWATCH', '-DMW_STDIO',   # enable memwatch leak tracker
        '-Wimplicit-function-declaration',
        '-Wall',
        '-bench'                       # print compile-time stats
      )
    }
    'memwatch' {
      return @(
        '-DDEBUG',
        '-DMEMWATCH', '-DMW_STDIO',
        '-Wimplicit-function-declaration',
        '-Wall',
        '-bench'
      )
    }
    'unit' {
      return @(
        '-DDEBUG',
        '-DMEMWATCH', '-DMW_STDIO'
      )
    }
  }
}

function Get-ClangBuildTypeFlags {
  param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('dev', 'release', 'memwatch', 'unit', 'asan')]
    [string]$Type
  )

  switch ($Type) {
    'dev' {
      return @(
        '-O1',                                  # light optimisation, fast incremental builds
        '-g',                                   # DWARF debug symbols for debugger attach
        '-fuse-ld=lld',                         # faster linking than the default linker
        '-DADF_SURGEON_USAGE_BUILD_FLAVOR_DEBUG'
      )
    }
    'release' {
      return @(
        '-O3',                                  # full optimisation
        '-flto',                                # link-time optimisation across all TUs
        '-fuse-ld=lld',                         # LTO requires LLD on Windows
        '-ffunction-sections',                  # one ELF section per function …
        '-fdata-sections',                      # … and per data object, enables linker dead-strip
        $(if ($Toolchain -eq 'msvc') { '-Wl,/OPT:REF,/OPT:ICF,/DEBUG:NONE' } else { '-Wl,--gc-sections,--strip-all' }),
        '-fno-unwind-tables',                   # drop .pdata table (no C++ exceptions here)
        '-fno-asynchronous-unwind-tables'       # drop .xdata table, shrinks binary further
      )
    }
    'memwatch' {
      return @(
        '-O0',                                  # no optimisation so memwatch line numbers are exact
        '-g',
        '-fno-omit-frame-pointer',              # keep frame pointer for readable memwatch stack traces
        '-DDEBUG',
        '-DMEMWATCH', '-DMW_STDIO'
      )
    }
    'unit' {
      return @(
        '-O0',
        '-g',
        '-fno-omit-frame-pointer',              # keep frame pointer for readable stack traces on failure
        '-DDEBUG',
        '-DMEMWATCH', '-DMW_STDIO'
      )
    }
    'asan' {
      return @(
        '-O1',                                  # light optimisation; keeps ASan overhead manageable
        '-g',
        '-fsanitize=address',                   # AddressSanitizer: detect heap/stack/global OOB and UAF
        '-fno-omit-frame-pointer',              # preserve frame pointer so ASan stack traces are readable
        '-fno-asynchronous-unwind-tables'       # not needed at runtime, saves space
      )
    }
  }
}

function Get-ClangArchFlags {
  $cpu = if ($Arch -eq 'win32') { 'i686' } else { 'x86_64' }
  $abi = if ($Toolchain -eq 'msvc') { 'pc-windows-msvc' } else { 'w64-windows-gnu' }
  $targetTriple = @("--target=$cpu-$abi")

  switch ($Arch) {
    'win64' {
      switch ($Optimization) {
        'native' { return $targetTriple + @('-march=native') }
        'sse2' { return $targetTriple + @('-march=x86-64', '-mtune=generic') }  # baseline x86-64 (SSE2 only)
        'sse42' { return $targetTriple + @('-march=x86-64-v2', '-mtune=generic') }  # x86-64-v2 = SSE4.2 + POPCNT
        'avx2' { return $targetTriple + @('-march=x86-64-v3', '-mtune=generic') }  # x86-64-v3 = AVX2 + FMA
      }
    }
    'win32' {
      switch ($Optimization) {
        'native' { return $targetTriple + @('-march=native') }
        'sse2' { return $targetTriple + @('-msse2', '-mfpmath=sse') }
        'sse42' { return $targetTriple + @('-mssse3', '-msse4.2', '-mpopcnt') }
        'avx2' { return $targetTriple + @('-mavx2', '-mfma', '-mbmi', '-mbmi2') }
      }
    }
  }

  throw "Unsupported arch/optimization: Arch=$Arch Optimization=$Optimization"
}

# ============================================================================
# POST-BUILD STEPS
# ============================================================================

function Get-FileSize {
  param([string]$Path)
  if (Test-Path $Path) { return (Get-Item $Path).Length }
  return 0
}

# Build a .res object from resources\adf_surgeon_release.rc using llvm-rc.
# The .rcinc with version macros is generated first into scripts\tmp\,
# then llvm-rc gets /I flags for that directory and resources (icon.ico lookup).
function New-ReleaseResourceObject {
  param([Parameter(Mandatory = $true)][string]$OriginalFilename)

  # llvm-rc.exe ships next to clang.exe; fall back to PATH.
  $llvmRcPath = Join-Path (Split-Path -Parent (Resolve-Clang)) 'llvm-rc.exe'
  if (-not (Test-Path -LiteralPath $llvmRcPath -PathType Leaf)) {
    $llvmRcCommand = Get-Command 'llvm-rc.exe' -ErrorAction SilentlyContinue
    if (-not $llvmRcCommand) {
      throw 'llvm-rc.exe not found next to clang.exe or in PATH. Use a full LLVM installation for clang release builds.'
    }
    $llvmRcPath = $llvmRcCommand.Source
  }

  $rcinc = Join-Path $rcTmpDir 'adf_surgeon_release_version.rcinc'
  $resObj = Join-Path $rcTmpDir 'adf_surgeon_release.res'

  & $rcScript -HeaderPath $versionFile -OutputPath $rcinc -OriginalFilename $OriginalFilename

  Remove-Item -LiteralPath $resObj -Force -ErrorAction SilentlyContinue
  Invoke-ExternalCommand -FilePath $llvmRcPath `
    -Arguments @('/I', $rcTmpDir, '/I', $resourcesDir, '/fo', $resObj, $rcFile) `
    -FailureMessage 'llvm-rc failed to compile release resources.'

  Write-Status 'Resources compiled (icon + version info)' 'Green'
  return $resObj
}

function Remove-ReleaseResourceTemp {
  Remove-Item -LiteralPath (Join-Path $rcTmpDir 'adf_surgeon_release_version.rcinc') -Force -ErrorAction SilentlyContinue
  Remove-Item -LiteralPath (Join-Path $rcTmpDir 'adf_surgeon_release.res')            -Force -ErrorAction SilentlyContinue
}

function Add-TccReleaseResources {
  param([string]$ExePath, [hashtable]$Metadata)

  $strings = @{
    FileDescription = 'ADF Surgeon - Inspect, repair, and preserve Amiga disk images'
    LegalCopyright = 'Copyright (c) 2026 Polish Amiga Floppy Preservation Group'
    ProductName = 'ADF Surgeon'
    CompanyName = 'Polish Amiga Floppy Preservation Group'
    Comments = 'https://github.com/PAFPG/adf-surgeon'
    LegalTrademarks = 'https://www.pafpg.pl'
    InternalName = 'ADF Surgeon'
    OriginalFilename = [IO.Path]::GetFileName($ExePath)
  }
  Set-VersionResource -RepoRoot $repoRoot -ExePath $ExePath -Metadata $Metadata -Strings $strings
  Write-Status 'Icon and metadata updated (Windows resources)' 'Green'
}

function Compress-WithUpx {
  param([string]$Source)

  if (-not (Test-Path $upxExe)) {
    throw "UPX requested, but upx.exe was not found at $upxExe."
  }

  $nameNoExt = [System.IO.Path]::GetFileNameWithoutExtension($Source)
  $ext = [System.IO.Path]::GetExtension($Source)
  $upxOutput = Join-Path (Split-Path -Parent $Source) "$nameNoExt-upx$ext"

  Remove-Item $upxOutput -ErrorAction SilentlyContinue
  $origSize = Get-FileSize $Source
  & $upxExe --brute -qq "-o$upxOutput" $Source
  if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $upxOutput)) {
    throw "UPX compression failed for $Source."
  }
  $compSize = Get-FileSize $upxOutput
  $ratio = if ($origSize -gt 0) { [math]::Round($compSize / $origSize * 100, 2) } else { 0 }
  Write-Host "[build] UPX: $origSize -> $compSize bytes ($ratio%)"
}

function Invoke-BackupRelease {
  param([string]$ExePath, [int]$Counter)

  if (-not (Test-Path $releasesDir)) {
    New-Item -ItemType Directory -Path $releasesDir -Force | Out-Null
  }

  $nameNoExt = [System.IO.Path]::GetFileNameWithoutExtension($ExePath)
  $ext = [System.IO.Path]::GetExtension($ExePath)
  $destPath = Join-Path $releasesDir "$nameNoExt-$Counter$ext"
  if (Test-Path $ExePath) {
    Copy-Item -Path $ExePath -Destination $destPath -Force
  }
}

function Show-BuildResult {
  param([string]$ExePath)
  $item = Get-Item -LiteralPath $ExePath
  Write-Host ("[build] OK: {0} ({1} bytes)" -f $item.FullName, $item.Length)
}

# ============================================================================
# CONFIGURATION GUARD
# ============================================================================

# MEMWATCH (third-party leak tracker) is optional: utils\memwatch.c/.h can be placeholders
# until the original files are downloaded. -BuildType memwatch needs it; TCC dev and unit builds
# simply leave the leak tracker out.
$memwatchSourcePath = Join-Path $repoRoot 'utils\memwatch.c'
$memwatchAvailable = (Test-Path -LiteralPath $memwatchSourcePath -PathType Leaf) -and
  -not ((Get-Content -LiteralPath $memwatchSourcePath -Raw) -match 'PLACEHOLDER')
$memwatchSourceList = if ($memwatchAvailable) { @('utils\memwatch.c') } else { @() }

function Get-MemwatchAdjustedFlags {
  param([string[]]$Flags)
  if ($memwatchAvailable) { return $Flags }
  return @($Flags | Where-Object { $_ -notin @('-DMEMWATCH', '-DMW_STDIO') })
}

function Assert-Configuration {
  if (-not $memwatchAvailable -and $BuildType -eq 'memwatch') {
    throw "MEMWATCH is not available: download memwatch.c and memwatch.h from https://github.com/linkdata/memwatch into utils\ to use -BuildType $BuildType."
  }
  if ($BuildType -eq 'asan' -and $Compiler -ne 'clang') {
    throw 'ASan builds require -Compiler clang.'
  }
  if ($Compiler -eq 'TCC' -and $Optimization -ne 'native') {
    throw 'TCC supports only -Optimization native (its normal baseline, not host-specific SIMD).'
  }
  if ($MsvcRuntime -eq 'dynamic' -and ($Compiler -ne 'clang' -or $Toolchain -ne 'msvc')) {
    throw '-MsvcRuntime dynamic applies only to clang builds using -Toolchain msvc.'
  }
  if ($BuildType -eq 'asan' -and $Upx -eq 'yes') {
    throw 'ASan builds cannot be compressed with UPX.'
  }
  if ($Upx -eq 'yes' -and -not (Test-Path -LiteralPath $upxExe -PathType Leaf)) {
    throw "UPX requested, but upx.exe was not found at $upxExe."
  }
}

Assert-Configuration

# ============================================================================
# MAIN BUILD LOGIC
# ============================================================================

$resolvedOutput = Resolve-OutputPath
Initialize-OutputDirectory -Path $resolvedOutput

if (Test-Path -LiteralPath $resolvedOutput) {
  Remove-Item -LiteralPath $resolvedOutput -Force
}

try {
  switch ($BuildType) {

    'dev' {
      Write-Status "Compiling dev build ($Compiler $Arch)" 'Yellow'

      if ($Compiler -eq 'TCC') {
        $tccExe = Resolve-Tcc
        $devFlags = Get-TccCompileFlags 'dev'
        $memwatchSources = @()
        if ($memwatchAvailable) {
          $memwatchSources = @('utils\memwatch.c')
        }
        else {
          $devFlags = @($devFlags | Where-Object { $_ -notin @('-DMEMWATCH', '-DMW_STDIO') })
          Write-Host '[build] MEMWATCH is not available; building without the leak tracker.'
        }
        Invoke-WithVersionRollback {
          param([int]$Counter)
          $compileArgs = $tccBaseFlags + $devFlags + $memwatchSources + $mainSources + $linkLibs + @("-o$resolvedOutput")
          Invoke-ExternalCommand -FilePath $tccExe -Arguments $compileArgs -FailureMessage 'TCC dev build failed.'
        }
      }
      else {
        $clangExe = Resolve-Clang
        Invoke-WithVersionRollback {
          param([int]$Counter)
          $compileArgs = (Get-ClangBuildTypeFlags 'dev') + $clangBaseFlags + (Get-ClangArchFlags) + $mainSources + $linkLibs + @('-o', $resolvedOutput)
          Invoke-ExternalCommand -FilePath $clangExe -Arguments $compileArgs -FailureMessage 'Clang dev build failed.'
        }
      }

      Write-Success 'Dev Compilation OK'
      Show-BuildResult $resolvedOutput
    }

    'release' {
      Write-Status "Compiling release build ($Compiler $Arch $Optimization)" 'Yellow'

      if ($Compiler -eq 'TCC') {
        $tccExe = Resolve-Tcc
        Invoke-WithVersionRollback {
          param([int]$Counter)
          $compileArgs = $tccBaseFlags + (Get-TccCompileFlags 'release') + $mainSources + $linkLibs + @("-o$resolvedOutput")
          Invoke-ExternalCommand -FilePath $tccExe -Arguments $compileArgs -FailureMessage 'TCC release build failed.'
          Add-TccReleaseResources -ExePath $resolvedOutput -Metadata $metadata
          Invoke-BackupRelease -ExePath $resolvedOutput -Counter $Counter
        }
      }
      else {
        $clangExe = Resolve-Clang
        Invoke-WithVersionRollback {
          param([int]$Counter)
          $resObj = $null
          try {
            $resObj = New-ReleaseResourceObject -OriginalFilename ([System.IO.Path]::GetFileName($resolvedOutput))
            $compileArgs = (Get-ClangBuildTypeFlags 'release') + $clangBaseFlags + (Get-ClangArchFlags) + $mainSources + @($resObj) + $linkLibs + @('-o', $resolvedOutput)
            Invoke-ExternalCommand -FilePath $clangExe -Arguments $compileArgs -FailureMessage 'Clang release build failed.'
          }
          finally {
            Remove-ReleaseResourceTemp
          }
          Invoke-BackupRelease -ExePath $resolvedOutput -Counter $Counter
        }
      }

      Write-Success 'Release Compilation OK'
      Show-BuildResult $resolvedOutput
    }

    'memwatch' {
      Write-Status "Compiling memwatch build ($Compiler $Arch)" 'Yellow'

      if ($Compiler -eq 'TCC') {
        $tccExe = Resolve-Tcc
        Invoke-WithVersionRollback {
          param([int]$Counter)
          $compileArgs = $tccBaseFlags + (Get-TccCompileFlags 'memwatch') + @('utils\memwatch.c') + $mainSources + $linkLibs + @("-o$resolvedOutput")
          Invoke-ExternalCommand -FilePath $tccExe -Arguments $compileArgs -FailureMessage 'TCC memwatch build failed.'
        }
      }
      else {
        $clangExe = Resolve-Clang
        Invoke-WithVersionRollback {
          param([int]$Counter)
          $compileArgs = (Get-ClangBuildTypeFlags 'memwatch') + $clangBaseFlags + (Get-ClangArchFlags) + @('utils\memwatch.c') + $mainSources + $linkLibs + @('-o', $resolvedOutput)
          Invoke-ExternalCommand -FilePath $clangExe -Arguments $compileArgs -FailureMessage 'Clang memwatch build failed.'
        }
      }

      Write-Success 'Memwatch Compilation OK'
      Show-BuildResult $resolvedOutput
    }

    'unit' {
      Write-Status "Compiling unit tests ($Compiler $Arch)" 'Yellow'

      if ($Compiler -eq 'TCC') {
        $tccExe = Resolve-Tcc
        Invoke-WithVersionRollback {
          param([int]$Counter)
          $compileArgs = $tccBaseFlags + (Get-MemwatchAdjustedFlags (Get-TccCompileFlags 'unit')) + $memwatchSourceList + $testSources + $linkLibs + @("-o$resolvedOutput")
          Invoke-ExternalCommand -FilePath $tccExe -Arguments $compileArgs -FailureMessage 'TCC unit test build failed.'
        }
      }
      else {
        $clangExe = Resolve-Clang
        Invoke-WithVersionRollback {
          param([int]$Counter)
          $compileArgs = (Get-MemwatchAdjustedFlags (Get-ClangBuildTypeFlags 'unit')) + $clangBaseFlags + (Get-ClangArchFlags) + $memwatchSourceList + $testSources + $linkLibs + @('-o', $resolvedOutput)
          Invoke-ExternalCommand -FilePath $clangExe -Arguments $compileArgs -FailureMessage 'Clang unit test build failed.'
        }
      }

      Write-Success 'Unit Tests Compilation OK'
      Show-BuildResult $resolvedOutput
    }

    'asan' {
      Write-Status "Compiling ASan build (clang $Arch)" 'Yellow'

      $clangExe = Resolve-Clang
      Invoke-WithVersionRollback {
        param([int]$Counter)
        $compileArgs = (Get-ClangBuildTypeFlags 'asan') + $clangBaseFlags + (Get-ClangArchFlags) + $mainSources + $linkLibs + @('-o', $resolvedOutput)
        Invoke-ExternalCommand -FilePath $clangExe -Arguments $compileArgs -FailureMessage 'ASan build failed.'

        Write-Success 'ASan Compilation OK'
        $runtimeOutput = Join-Path (Split-Path -Parent $resolvedOutput) (Split-Path -Leaf $asanRuntime)
        if ([IO.Path]::GetFullPath($asanRuntime) -ne [IO.Path]::GetFullPath($runtimeOutput)) {
          Copy-Item -LiteralPath $asanRuntime -Destination $runtimeOutput -Force
        }
        if ($Toolchain -ne 'msvc') {
          foreach ($name in @('libc++.dll', 'libunwind.dll')) {
            $dependency = Join-Path (Split-Path -Parent $asanRuntime) $name
            if (Test-Path -LiteralPath $dependency -PathType Leaf) {
              $destination = Join-Path (Split-Path -Parent $resolvedOutput) $name
              if ([IO.Path]::GetFullPath($dependency) -ne [IO.Path]::GetFullPath($destination)) {
                Copy-Item -LiteralPath $dependency -Destination $destination -Force
              }
            }
          }
        }
        Show-BuildResult $resolvedOutput
      }
    }
  }
}
catch {
  Write-BuildError "Build failed: $_"
  exit 1
}
