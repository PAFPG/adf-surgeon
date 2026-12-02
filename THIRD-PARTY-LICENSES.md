# Third-Party Licenses And Notices

This is the third-party notice file for ADF Surgeon. The name is intentional:
`THIRD-PARTY-LICENSES.md` is a common, clear name for a document that combines
licenses, attributions, source URLs, and distribution requirements.

It covers source code compiled by the project, optional runtime dependencies,
plug-ins, and bundled reference databases. It does not grant any right to
third-party material; the applicable upstream terms control. The inventory was
reviewed on 2026-08-05.

## Release Rules

- `LICENSE.md` licenses only ADF Surgeon code written for this project under
  the MIT License. It does not override the notices below.
- A release must include this file and the MIT license text in `LICENSE.md`.
- Optional libraries loaded with `LoadLibrary` are separate programs/libraries,
  but their own licenses and redistribution conditions still apply when they are
  placed in an ADF Surgeon release.

## Components Compiled Into ADF Surgeon

| Component                  | Location in this repository                                   | Author / copyright holder                                                  | License or status                                                                                                                                                                | Source / terms                                                    |
| -------------------------- | ------------------------------------------------------------- | -------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------- |
| xDMS v1.3                  | `archives/dms/`                                               | Andre Rodrigues de la Rocha (`adlroc@usa.net`)                             | Public domain, as declared in every imported source header. `u_deep.c` also credits LZHUF routines by Haruyasu Yoshizaki.                                                        | https://aminet.net/package/util/arc/xDMS                          |
| Native PowerPacker decoder | `archives/pp/pp.c`, `archives/pp/pp.h`                        | ADF Surgeon contributors                                                   | Project code, covered by `LICENSE.md`. The decoder is implemented in-tree and has no runtime dependency.                                                                         | PowerPacker PP20 format support.                                  |
| UnLZX-derived decompressor | `archives/lzx/lzx.c`, `archives/lzx/lzx.h`                    | Original author unknown; pipe support added by Erik Meusel                 | Unlicense / public domain dedication. The original source identifies no author                                                                                                   | https://aminet.net/package/misc/unix/unlzx.c                      |
| tiny-regex-c               | `third_party/tiny-regex-c/`, included by `utils/tiny_regex.c` | Not named in the local license file; project attribution is `tiny-regex-c` | Unlicense / public domain dedication. Preserve `third_party/tiny-regex-c/LICENSE`.                                                                                               | https://github.com/kokke/tiny-regex-c                             |
| C.A.P.S. Access API        | `third_party/ipf/` headers and plug-in source                 | C.A.P.S. - The Classic Amiga Preservation Society, copyright (c) 2004      | C.A.P.S. Access API Open License Agreement. The local `third_party/ipf/LICENSE.txt` is the controlling copy for this API.                                                        | http://www.caps-project.org                                       |
| ADF format FAQ             | `docs/adf_info.txt` (referenced by comments; not redistributed) | Laurent Clévy, copyright (c) 1997-1999                                     | Documentation reference only; ADF Surgeon does not include ADFlib code. The FAQ may be freely distributed only with the author's name and addresses included and without charge. | https://github.com/adflib/ADFlib/blob/master/doc/FAQ/adf_info.txt |
| SHA-1 implementation       | `hashes/sha1.c`, `hashes/sha1.h`                              | Steve Reid (`steve@edmweb.com`)                                            | Public domain, as declared by the source headers.                                                                                                                                | https://github.com/clibs/sha1                                     |
| MD5 implementation         | `hashes/md5.c`, `hashes/md5.h`                                | Bryce Wilson (`Zunawe`)                                                    | Unlicense / public domain dedication. The local implementation matches the source repository; the RSA reference is an algorithm attribution. Preserve the upstream `UNLICENSE`.  | https://github.com/Zunawe/md5-c                                   |

## Development And Test Components

These items are not linked into release version. MEMWATCH is a development tool
and is not redistributed with the project: `utils/memwatch.c` and
`utils/memwatch.h` may be placeholders; download the original files (see below)
to use them. `utils/memwatch.c` is linked by development builds; the MinUnit
sources are linked by unit-test targets.

| Component             | Location in this repository                    | Author / copyright holder                | License or status                                                                                                                                                                              | Source / terms                             |
| --------------------- | ---------------------------------------------- | ---------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------ |
| MemWatch 2.71         | `utils/memwatch.c`, `utils/memwatch.h` (may be placeholders)  | Johan Lindh, copyright (c) 1992-2003     | GNU GPL v2 or later, as declared in the source headers. It is linked only by non-distributed development and sanitizer builds, not `-BuildType release`; binaries that link it remain subject to GPL. | https://sourceforge.net/projects/memwatch/ |
| MinUnit               | `unit_tests/minunit.c`, `unit_tests/minunit.h` | David Sinuela Pastor, copyright (c) 2012 | MIT License, included in both local source headers.                                                                                                                                            | https://github.com/siu/minunit             |
| MinUnit timer helpers | `unit_tests/minunit.c`                         | David Robert Nadeau                      | Creative Commons Attribution 3.0 Unported                                                                                                                                                      | http://NadeauSoftware.com/                 |

## Optional Runtime Libraries And Plug-ins

None of these DLLs is compiled into `as.exe`. The program loads them at runtime
only from `external_dlls` next to the executable.

| Component                           | Expected location                                                      | Author / copyright holder                                                                      | License or status                                                                                                                                                                                   | Release requirement / source                                                        |
| ----------------------------------- | ---------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------- |
| 7-Zip `7z.dll`                      | `external_dlls/7z.dll`; not stored in this repository                  | Igor Pavlov; some 7-Zip code has additional Apple, Facebook, and Yann Collet copyright notices | Main license: GNU LGPL. `7z.dll` also includes BSD 3-clause and BSD 2-clause code and uses unRAR code subject to its no-RAR-creation restriction.                                                   | https://www.7-zip.org and https://www.7-zip.org/license.txt                         |
| `CAPSImg.dll` / SPS Decoder Library | `external_dlls/CAPSImg.dll`; not stored in this repository             | Software Preservation Society (formerly C.A.P.S.)                                              | The DLL is separately licensed under the SPS Freeware License Agreement supplied in its download. It is distinct from the Access API headers.                                                       | https://www.softpres.org/download                                                   |
| Iso7z 1.8.7 (`Iso7z.64.dll`)        | `external_dlls/7z_plugins/Iso7z.64.dll`; not stored in this repository | Dec Software, copyright (c) 2018-2023 in the supplied README; website copyright (c) 2014-2026  | Proprietary. The supplied README provides no license grant. The vendor's Terms of Use reserve all rights and prohibit copying or redistribution unless expressly authorized by the applicable EULA. | https://www.tc4shell.com/en/7zip/iso7z/ and https://www.tc4shell.com/en/termsofuse/ |

## Bundled External Databases

The following files are data, not code owned by the ADF Surgeon authors (except
`databases/files.xml`, see its row). They must not be relicensed under MIT. The release checks below apply to the database
files themselves, even if the executable is licensed correctly.

| Data source                            | Location in this repository   | Author / copyright holder                                                         | License or status                                                                                                                                                  | Release requirement / source                                |
| -------------------------------------- | ----------------------------- | --------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ----------------------------------------------------------- |
| Amiga Bootblock Reader `brainfile.xml` | `databases/ABR/brainfile.xml` | Jason and Jordan Smith; ABR v6 states "(C) 2025 by Jason and Jordan Smith"        | No standalone license file was found in the bundled database or at the upstream repository root during this review.                                                | https://github.com/jasonthesmith79/AmigaBootBlockReader     |
| ADF-Workshop databases                 | `databases/ADF-W/*.db`        | Crashdisk / TOSEC; ADF-Workshop v20240501 copyright (c) 2012-2024 Crashdisk/TOSEC | Freeware license: free redistribution only when no charge is made and the complete distribution package is included unmodified.                                    | https://www.tosecdev.org/downloads/category/25-adf-workshop |
| TOSEC DAT files                        | `databases/TOSEC/`            | TOSEC Project and its contributors                                                | No license/readme file is bundled with these DAT files. The project website retains copyright notices and publishes current datpacks with their own documentation. | https://www.tosecdev.org/                                   |
| Known files list (`files.xml`) | `databases/files.xml` | ADF Surgeon contributors; command and library descriptions are adapted from the AmigaOS documentation | Compiled for this project: file names, CRC32 values, and disk names are factual data, shipped with ADF Surgeon and used by `fs dir --id`. The descriptions are adapted from the sources linked here and remain subject to their terms. | https://wiki.amigaos.net/wiki/AmigaOS_Manual%3A_AmigaDOS_Command_Reference, https://developer.amigaos3.net/autodocs/ |
