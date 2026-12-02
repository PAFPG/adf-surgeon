# Optional Component Installation

The components below are for the Windows CLI. The [native Linux CLI](docs/BUILD.md#native-linux-core) needs none of them: it handles raw DD/HD ADF images and built-in archive formats without Windows DLLs. 8SVX inspection does not require audio playback. Windows playback and device selection are unchanged.

ADF Surgeon works with `.adf`, `.dms`, `.lzx`, and `.pp` images without
additional files. The components below add support for IPF images, general
archives, and disk or bootblock identification.

All paths are resolved relative to the directory that contains `as.exe`, not
the terminal's current working directory. In this document, `<as-directory>`
means that directory.

## Bundled Data

`databases\files.xml` is the only data file that ships with ADF Surgeon. It is a
list of known Amiga system files (names, CRC32 values, source disks, and short
descriptions adapted from the AmigaOS documentation) used by `fs dir --id` to
recognize files in an image. Copy the `databases` directory next to `as.exe`
together with any optional databases below. `dev db-add` extends the list. See
[THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md) for the sources of the
descriptions.

## Optional Files And Databases

Extract `databases.zip` next to `as.exe` to install the TOSEC cache, or use
`databases-full.zip` to also install ABR and the ADF-Workshop cache. The full
archive does not contain TOSEC DAT or ADF-Workshop DB source files. Cache files
are not tracked in the source repository. To build the database archives, see
[Building a release](docs/BUILD.md#release-bundle).

| Component                                                                                                                   | Download                                                                                                                                                                                                    | Install location                                       | Commands and purpose                                                                                                                                                                                                                                                                                                               |
| --------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `7z.dll` x64                                                                                                                | [Official 7-Zip installer](https://www.7-zip.org/download.html)                                                                                                                                             | `<as-directory>\external_dlls\7z.dll`                  | `archive show`, `archive list`, and `archive extract` open formats supported by 7-Zip, including `.7z`, `.zip`, `.rar`, `.lha`, `.lzh`, `.gz`, `.tar`, and optical-disc images. `search` uses the same engine when scanning archive contents and nested archives.                                                                  |
| 7-Zip format plug-ins (`*.dll`)                                                                                             | The selected plug-in author's website; for example, [Iso7z](https://www.tc4shell.com/en/7zip/iso7z/)                                                                                                        | `<as-directory>\external_dlls\7z_plugins\<plugin>.dll` | Extends the formats supported by `archive` and `search`. All DLLs in this directory are probed automatically. `--no-archive-plugins` disables them, and `--archive-debug --verbose` displays loading diagnostics. Iso7z is subject to Dec Software's terms; do not include it in a public package without the author's permission. |
| `CAPSImg.dll` x64                                                                                                           | [Software Preservation Society](https://www.softpres.org/download)                                                                                                                                          | `<as-directory>\external_dlls\CAPSImg.dll`             | Reads standard `.ipf` images. In practice, `dir`, `report`, and `identify` can open IPF files through the shared image loader. IPF support is read-only                                                                                                                                                                            |
| Amiga Bootblock Reader [`brainfile.xml`](https://github.com/jasonthesmith79/AmigaBootBlockReader/blob/master/brainfile.xml) | [AmigaBootBlockReader](https://github.com/jasonthesmith79/AmigaBootBlockReader)                                                                                                                             | `<as-directory>\databases\ABR\brainfile.xml`           | `report <image>` identifies bootblocks from CRC32 values and code characteristics, then displays the name, class, and recognition method.                                                                                                                                                                                          |
| ADF-Workshop databases (`*.db`)                                                                                             | https://ftp2.grandis.nu/turran/FTP/Non%20Amiga/Tools%20for%20Amiga/ADF-Workshop/, https://ftp2.grandis.nu/turran/FTP/~Uploads/Crashdisk/ (0Dayz), https://eab.abime.net/showthread.php?t=71922 (EAB Thread) | `<as-directory>\databases\ADF-W\*.db`                  | `identify <image> --adfw` identifies disks using ADF-W databases. `identify --rebuild-cache` rebuilds the cache after `.db` files change.                                                                                                                                                                                          |
| TOSEC DAT files for Commodore Amiga ADFs (`Commodore Amiga*.dat`)                                                           | [TOSEC Downloads](https://www.tosecdev.org/downloads)                                                                                                                                                       | `<as-directory>\databases\TOSEC\*.dat`                 | `identify <image>` uses TOSEC by default; `--tosec` forces that mode. `--crc32`, `--md5`, and `--sha1` choose the comparison method, while `--rename` renames an identified image. `identify --rebuild-cache` refreshes the index.                                                                                                 |

## Example Directory Layout

Not all files are required at once. Create only the directories needed for the
features you use.

```text
<as-directory>\
  as.exe
  external_dlls\
    7z.dll
    CAPSImg.dll
    7z_plugins\
      Iso7z.64.dll
  databases\
    ABR\
      brainfile.xml
    ADF-W\
      <name1>.db
      <name2>.db
    TOSEC\
      <name1>.dat
      <name2>.dat
    adfw.cache
    tosec.cache
```

## Database Caches

ADF Surgeon creates cache files when it first reads large databases:

| Database     | Cache                                  | Refresh command                            |
| ------------ | -------------------------------------- | ------------------------------------------ |
| ADF-Workshop | `<as-directory>\databases\adfw.cache`  | `identify <image> --adfw --rebuild-cache`  |
| TOSEC        | `<as-directory>\databases\tosec.cache` | `identify <image> --tosec --rebuild-cache` |

The cache is derived from its database files. It can be safely deleted or
rebuilt with `--rebuild-cache` after adding, removing, or replacing database
files.

## Troubleshooting

- Use 64-bit DLLs with the 64-bit `as.exe`.
- Without `external_dlls\7z.dll`, native `.adf`, `.dms`, `.lzx`, and `.pp` support continues
  to work; only formats handled by 7-Zip and its plug-ins are unavailable.
- If a plug-in does not load, run the relevant command with
  `--archive-debug --verbose`; incompatible plug-ins are skipped without
  stopping the program.
- If `identify` cannot find a database, check the directory next to `as.exe`,
  not the directory from which the terminal was launched.
- Before downloading or redistributing a component, read its terms in
  `THIRD-PARTY-LICENSES.md`. This is particularly important for Iso7z and the
  databases.
