@{
  Common    = @(
    'databases\files.xml'
    'databases\ABR\README.md'
    'databases\ADF-W\README.md'
    'databases\TOSEC\README.md'
    'external_dlls\README.md'
    'docs\README.md'
    'docs\CHANGELOG.md'
    'LICENSE.md'
    'THIRD-PARTY-LICENSES.md'
    'INSTALLATION.md'
    'logo.jpg'
  )
  Generated = @('docs\README.html')
  Packages  = @(
    @{
      Name       = 'databases.zip'
      Files      = @('databases\tosec.cache')
      TosecCache = $true
    }
    @{
      Name          = 'databases-full.zip'
      Files         = @('databases\tosec.cache', 'databases\adfw.cache', 'databases\files.xml', 'databases\ABR\README.md', 'databases\ADF-W\README.md', 'databases\TOSEC\README.md')
      OptionalFiles = @('databases\ABR\brainfile.xml')
      FullDatabases = $true
    }
    @{
      Name  = 'adf-surgeon-{build_number}.zip'
      Files = @('{common}', 'as.exe')
    }
    @{
      Name  = 'adf-surgeon-{build_number}-win32.zip'
      Files = @('{common}', 'as-win32.exe')
    }
    @{
      Name  = 'adf-surgeon-{build_number}-sse42.zip'
      Files = @('{common}', 'as-sse42.exe')
    }
    @{
      Name  = 'adf-surgeon-{build_number}-avx2.zip'
      Files = @('{common}', 'as-avx2.exe')
    }
    @{
      Name  = 'adf-surgeon-{build_number}-upx.zip'
      Files = @('{common}', 'as-upx.exe')
      Upx   = $true
    }
    @{
      Name  = 'adf-surgeon-{build_number}-win32-upx.zip'
      Files = @('{common}', 'as-win32-upx.exe')
      Upx   = $true
    }
    @{
      Name  = 'adf-surgeon-{build_number}-sse42-upx.zip'
      Files = @('{common}', 'as-sse42-upx.exe')
      Upx   = $true
    }
    @{
      Name  = 'adf-surgeon-{build_number}-avx2-upx.zip'
      Files = @('{common}', 'as-avx2-upx.exe')
      Upx   = $true
    }
  )
}
