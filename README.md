# ADF Surgeon

![ADF Surgeon](logo.jpg)

ADF Surgeon is a command-line tool for inspecting, repairing, searching, and
modifying Amiga disk images. It is available as a Windows executable (`as.exe`)
and as a native Linux build from source (`as`). It works on standard DD (880 KB) and
HD (1760 KB) ADF images with OFS and FFS file systems, and reads Extended ADF,
IPF, DMS, LZX, PowerPacker, ADZ/GZip, and archives supported by 7-Zip.

![Language: C](https://img.shields.io/badge/C-00599C?style=flat-square&logo=c&logoColor=white) [![License: MIT](https://img.shields.io/badge/License-MIT-2E7D32?style=flat-square)](LICENSE.md) [![Windows binaries, Linux source](https://img.shields.io/badge/Windows%20binaries%20%7C%20Linux%20source-555555?style=flat-square)](docs/BUILD.md)

## Features

- **File system operations**: list, extract, import, replace, rename, protect, comment on, and delete files and directories.
- **Inspection and integrity**: AmigaDOS blocks, allocation maps, checksums, dates, protection attributes, disk labels, and file system issues.
- **Recovery and repair**: recover deleted or orphaned files, repair bad sectors and Saddam virus damage, restore bootblocks, and rebuild allocation maps.
- **Sector-level work**: copy, compare, export, import, patch, fill, wipe, and inspect sectors by number or cylinder/head/sector.
- **Search and forensics**: search sectors, files, metadata, and nested containers; find duplicated sectors or tracks; calculate entropy.
- **Identification**: calculate disk, track, and sector checksums, identify images with TOSEC and ADF-Workshop databases, and recognize known system files with the bundled `databases/files.xml`.
- **Amiga content viewers**: icons, bitmap fonts, system configuration, keymaps, and 8SVX audio.

More than 55 commands are described in [docs/README.md](docs/README.md); the
command table is in [docs/COMMANDS-TABLE.md](docs/COMMANDS-TABLE.md).

## Usage

```text
as <group> <command> [parameters]
```

Run `as` without arguments to list the command groups and `as <command>` for the
help of a single command. For example:

> [!CAUTION]
> Commands that modify an image can replace the input. Work on a copy or use
> `--out` where supported to write to a separate file.

```powershell
as image create blank.adf
as image format blank.adf --fs=ffs --out=formatted.adf
as dir game.adf
as fs extract civlization-d1.adf "saves/gamesave.sav" mysave.sav
as sector copy source.adf dest.adf 0,1
as identify game.adf
```

> [!TIP]
> Add the directory containing `as.exe` to your `PATH` to run it from any directory.

Optional components (7-Zip and IPF libraries, identification databases) are
described in [INSTALLATION.md](INSTALLATION.md).

## Screenshots

![ADF Surgeon command-line help](docs/screenshots/adf-surgeon.webp)

*&#128247; Command-line help*

## Notes

The native Linux build does not use optional Windows DLLs or provide audio
playback. Image edits save a numbered backup unless `--no-backup` or `--out` is
specified.

## References

- [User guide](docs/README.md) and [command table](docs/COMMANDS-TABLE.md).
- [Build and test guide](docs/BUILD.md) for Windows and Linux.

## Credits & AI Disclosure

[![Polish Amiga Floppy Preservation Group](docs/userbar-blue.png)](https://www.pafpg.pl)

Written by **ZeeWolf** <zeewolf16@gmail.com> of the
[Polish Amiga Floppy Preservation Group](https://www.pafpg.pl), with coding
assistance by various AI tools.

## License

ADF Surgeon's own code is licensed under the MIT License, see
[LICENSE.md](LICENSE.md). Third-party code, optional libraries, and databases keep
their own terms, see [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md).
