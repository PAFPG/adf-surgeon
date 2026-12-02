# Optional External DLLs

This directory contains optional runtime DLLs and is intentionally excluded
from version control. ADF Surgeon loads dependencies only from this directory.

Place the following files here when their related features are needed:

| File or directory          | Download                            | Purpose                                               |
| -------------------------- | ----------------------------------- | ----------------------------------------------------- |
| `7z.dll`                   | https://www.7-zip.org/download.html | Archive and container support. Use the x64 DLL.       |
| `7z_plugins\\<plugin>.dll` | The relevant plug-in vendor         | Optional 7-Zip format handlers (nrg, bin, iso, etc.). |
| `CAPSImg.dll`              | https://www.softpres.org/download   | Read-only IPF image support. Use the x64 DLL.         |

Run `as --diag-dll` to verify which DLLs were found and opened, inspect their
version metadata and architecture, and list the registered 7-Zip formats.

## Tested versions

The following x64 DLL set was verified with the archive and search E2E suites:

| DLL                        | Version |
| -------------------------- | ------- |
| `7z.dll`                   | 26.02   |
| `CAPSImg.dll`              | 5.1.0.1 |
| `7z_plugins\\Iso7z.64.dll` | 1.8.7   |

The `archive` suite passed 99 tests and the `search` suite passed 119 tests.

Read `THIRD-PARTY-LICENSES.md` before redistributing any of these files.