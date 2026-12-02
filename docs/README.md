# ADF Surgeon

![ADF Surgeon](../logo.jpg)

## Table of Contents

- [General Information](#general-information)
- [Installation](#installation)
- [Usage](#usage)
- [Commands index](#commands-index)
- [Commands descriptions](#commands-descriptions)
- [Supported formats](#supported-formats)
- [Switches](#global-switches)
- [Examples](#examples)
- [Author & License](#author--license)
- [Changelog](CHANGELOG.md)

## General Information

ADF Surgeon is a powerful command-line utility specifically designed for comprehensive management and manipulation of Amiga Disk File (ADF) images. The tool provides an extensive suite of over 55 specialized commands that enable users to perform a wide range of operations on ADF files, from basic file extraction and directory listing to advanced disk fingerprinting, forensics and data recovery.

**Key Capabilities:**

- **File System Operations**: List, extract, import, replace, rename, protect, comment on, and delete files and directories within ADF images
- **Disk Inspection and Integrity**: Inspect AmigaDOS blocks, allocation maps, checksums, dates, protection attributes, disk labels, and filesystem issues
- **Recovery and Repair**: Recover deleted or orphaned files, repair bad sectors and Saddam virus damage, restore bootblocks, and rebuild allocation maps
- **Sector-Level Work**: Copy, compare, export, import, patch, fill, wipe, and inspect individual sectors using sector or cylinder/head/sector addressing
- **Search and Forensics**: Search disk sectors, files, metadata, and nested containers; detect duplicate sectors or tracks; calculate entropy and report structural issues
- **Identification and Fingerprinting**: Calculate disk, track, and sector checksums; identify images through TOSEC and ADF-Workshop databases; optionally rename matches
- **Archive and Image Support**: Inspect and extract supported archives and disk-image containers, including Extended ADF, DMS, IPF, LZX, PowerPacker, ADZ/GZip, and 7-Zip-supported formats
- **Amiga Content Tools**: Inspect and render icons, bitmap fonts, system configuration files, and 8SVX audio from local files or ADF images

The tool was developed specifically for Amiga emulation enthusiasts, digital preservation specialists, and retro computing communities. It serves as an essential utility for maintaining and recovering vintage Amiga software collections.

**Technical Features:**

- Supports standard DD 880KB and HD 1760KB Amiga floppy disk images, Extended ADF images (read-only), standard DD IPF images (read-only), and compressed containers (read-only) like Disk Masher images (.dms) and .adz/.gz
- Supports both Old File System (OFS) and Fast File System (FFS) formats
- Compatible with cylinder/head/sector addressing and various numbering schemes
- Includes wildcard pattern matching for batch operations on multiple files
- Provides detailed block-level analysis with multiple output formats
- Offers comprehensive error handling and data integrity verification
- Supports searching within archives/containers through 7z.dll, including built-in formats and optional 7-Zip plugins
- Supports database file formats:
  - Amiga Bootblock Reader v4+ (`brainfile.xml`) for bootblock identification
  - TOSEC database (`*.xml` files) for disk identification
  - ADF-Workshop (`*.db` files) for disk identification

ADF Surgeon bridges the gap between simple disk image viewers and professional forensic tools, making advanced ADF manipulation accessible to both casual users and preservation experts.

## Installation

ADF Surgeon is a portable x64 Windows executable. Extract `as.exe` to a directory and run it from a terminal there, or add that directory to `PATH`.

Native ADF, DMS, LZX, and PowerPacker support works without additional files. For optional components, database files, download sources, and installation paths, see [Optional Component Installation](../INSTALLATION.md).

| Command                                                     | Description                                                                                                        |
| :---------------------------------------------------------- | :----------------------------------------------------------------------------------------------------------------- |
| [`show 8svx`](#show-8svx)                                   | Inspect and play Amiga IFF 8SVX audio files directly or from an ADF image                                          |
| [`archive`](#archive)                                       | Show, list, or extract supported archive contents                                                                  |
| [`fs bam`](#fs-bam)                                         | Show, get, mark sectors used or free in BAM, or rebuild BAM                                                        |
| [`fs copy-dates`](#fs-copy-dates)                           | Clone dates of same files/dirs from source ADF to dest ADF                                                         |
| [`fs comment`](#fs-comment)                                 | Set comment of file or directory in ADF                                                                            |
| [`fs compare`](#fs-compare)                                 | Compare directories of adf1 and adf2                                                                               |
| [`image`](#image-create)                                    | Create, format, and update image-level metadata                                                                    |
| [`fs date`](#fs-date)                                       | Get/set date of file/directory in ADF                                                                              |
| [`fs delete`](#fs-delete)                                   | Delete file/dir in ADF                                                                                             |
| [`fs dir`](#fs-dir)                                         | List directory of ADF file                                                                                         |
| [`fs info`](#fs-info)                                       | Show complete details and integrity of an Amiga file or directory entry                                            |
| [`fs extract-all`](#fs-extract-all)                         | Extract the full ADF directory tree                                                                                |
| [`fs extract`](#fs-extract)                                 | Extract file from ADF to local file                                                                                |
| [`recover orphans`](#recover-orphans)                       | Extract orphaned files (files without headers and/or incomplete blocks) from ADF                                   |
| [`block references`](#block-references)                     | Find references to given sector number(s) in blocks                                                                |
| [`fingerprint`](#fingerprint)                               | Calculate ADF fingerprints (checksums)                                                                             |
| [`show font`](#show-font)                                   | Display an Amiga bitmap font from a .font file, TextFont descriptor, or ADF image                                  |
| [`block checksum-recalculate`](#block-checksum-recalculate) | Recalculate checksum of given block (if it contains checksum)                                                      |
| [`fs normalize-dates`](#fs-normalize-dates)                 | Fix wrong dates (set to future or unset) setting them to the date of last disk modification (taken from rootblock) |
| [`fs repair-saddam`](#fs-repair-saddam)                     | Repair Saddam virus damages. Decrypt encrypted sectors and correct BAM entries in rootblock                        |
| [`fs hash-chain`](#fs-hash-chain)                           | List the hash chain tree starting from the rootblock                                                               |
| [`show icon`](#show-icon)                                   | Display an Amiga icon from a .info file or an ADF image                                                            |
| [`identify`](#identify)                                     | Try to identify disk (.adf, .dms, .ipf) using TOSEC or ADF-W databases                                             |
| [`fs import`](#fs-import)                                   | Import a local file into an ADF                                                                                    |
| [`block install-bb`](#block-install-bb)                     | Install standard bootblock (useful for removing bootblock viruses)                                                 |
| [`show keymap`](#show-keymap)                               | Display key mappings from an Amiga keymap file or an ADF image                                                     |
| [`block list`](#block-list)                                 | List all blocks on disk and their types                                                                            |
| [`fs mkdir`](#fs-mkdir)                                     | Create new directory at given path                                                                                 |
| [`fs protect`](#fs-protect)                                 | Change protection attributes of file or directory in ADF                                                           |
| [`fs rename`](#fs-rename)                                   | Rename file or directory in ADF                                                                                    |
| [`fs replace`](#fs-replace)                                 | Replace file in ADF with input file. Input file does not need to be exact size as file in ADF.                     |
| [`report`](#report)                                         | Display ADF information and report issues                                                                          |
| [`fs repair`](#fs-repair)                                   | Repair damaged ADF filesystem metadata while preserving recoverable sectors                                        |
| [`recover files`](#recover-files)                           | Recover files from an ADF without relying on filesystem anchors                                                    |
| [`search`](#search)                                         | Search for sectors which contains given string/hex or files matching given parameters (name, size, content)        |
| [`sector`](#sector-compare)                                 | Compare, convert, copy, export, fill, inspect, import, patch, and wipe raw sectors                                 |
| [`block show`](#block-show)                                 | Show detailed AmigaDOS blocks fields description                                                                   |
| [`show system-configuration`](#show-system-configuration)   | Show details of system configuration file (directly or from ADF image)                                             |
| [`fs type`](#fs-type)                                       | Print given file in terminal                                                                                       |
| [`fs undelete`](#fs-undelete)                               | Undelete file/dir in ADF, if possible                                                                              |
| [`show version`](#show-version)                             | Display Amiga version strings from a file or an ADF image                                                          |
| [`clean deleted`](#clean-deleted)                           | Wipe sectors of deleted files                                                                                      |
| [`clean orphans`](#clean-orphans)                           | Wipe sectors which belongs to orphaned files                                                                       |
| [`dev db-add`](#dev-db-add)                                 | Add files from an ADF to the CRC32 identification database (dev builds only)                                                         |
| [`dev name-hash`](#dev-name-hash)                           | Calculate an AmigaDOS directory-entry name hash (dev builds only)                                                |
| [`dev wipe-by-header-key`](#dev-wipe-by-header-key)         | Wipe sectors referencing a file or directory header (dev builds only)                                            |

## Commands descriptions

### show 8svx

Inspect and play an Amiga IFF 8SVX audio file directly or from an ADF image.
PCM, Fibonacci-delta, and Exponential-delta samples are decoded before Windows
playback.

`<8svx-file|adf>` `[8svx-path]` `[--devices]` `[--no-play]` `[--amp]` `[--winmm|--wasapi]` `[--device=<id>]` `[--playback-rate=<hz>]` `[--verbose]`

|                  Param | Explanation                                                        |
| ---------------------: | :----------------------------------------------------------------- |
|            `8svx-file` | path to an IFF `FORM 8SVX` audio file                              |
|                  `adf` | ADF image containing an IFF `FORM 8SVX` audio file                 |
|            `8svx-path` | Amiga path to the 8SVX file inside the ADF                         |
|            `--devices` | list Windows audio devices and exit                                |
|              `--winmm` | play through the WinMM/waveOut backend (default)                   |
|             `--wasapi` | play through the WASAPI backend; cannot be combined with `--winmm` |
|        `--device=<id>` | select a WinMM audio device; defaults to `WAVE_MAPPER`             |
| `--playback-rate=<hz>` | override the stored sample rate (300-192000 Hz)                    |
|            `--no-play` | decode and display metadata without starting audio playback        |
|                `--amp` | normalize decoded samples to full amplitude before playback        |
|            `--verbose` | display parsed IFF chunk details                                   |

> **Example:** Inspect a compressed 8SVX file without playback
>
> ```bash
> as show 8svx robocop-fibonacci.8svx --no-play --verbose
> ```

> **Example:** Play an 8SVX file stored in an ADF image
>
> ```bash
> as show 8svx disk.adf sounds/robocop.8svx
> ```

> **Example:** Play at a different sample rate through device `0`
>
> ```bash
> as show 8svx sample.8svx --device=0 --playback-rate=22050
> ```

> **Example:** Play using the WASAPI backend
>
> ```bash
> as show 8svx sample.8svx --wasapi
> ```

---

### archive

Show, list, or extract supported archive contents.

Encrypted DMS images are opened automatically by searching the 16-bit encryption key space and checking track checksums. No password is required. Encrypted images with invalid track data are rejected rather than extracted with ignored errors; the source DMS is not modified.

`<show|list|extract>` `<archive>`

|     Param | Explanation                                                                                                                                                                                                                                                                                                                                                                                               |
| --------: | :-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `archive` | path to a supported archive or disk image. The default allowlist is `.adf`, `.eadf`, `.adz`, `.dms`, `.ipf`, `.lzx`, `.pp`, `.gz`, `.gzip`, `.tgz`, `.7z`, `.zip`, `.rar`, `.r00`, `.arj`, `.tar`, `.lha`, `.lzh`, `.iso`, `.udf`, `.ccd`, `.img`, `.cdi`, `.bin`, `.isz`, `.mdf`, `.cso`, and `.nrg`. Use `--archive-exts` to explicitly add another extension supported by `7z.dll` or a loaded plugin. |

#### show

Display DMS or IPF image metadata, or entries from another supported archive or disk image.

> **Example:** Show information about `disk.dms` file
>
> ```bash
> as archive show disk.dms
> ```

#### list

List entries in a supported archive.

> **Example:** List entries in a LZH archive
>
> ```bash
> as archive list archive.lzh
> ```

#### extract

Convert a DMS or IPF image to an ADF. For LZX archives, extract every archive entry; for other supported archive formats, extract the first archive entry. IPF and Extended ADF conversions are lossy: copy protection and other nonstandard disk data are discarded as not supported by ADF format, so their ADF output is for data access only and may not boot or run. Extended ADF images can be listed and searched as read-only ADF images. Standard sectors are recovered independently from raw MFM tracks; missing, unformatted, or nonstandard sectors are zero-filled and reported instead of causing the entire image to be rejected.

> **Example:** Convert disk.dms to disk.adf
>
> ```bash
> as archive extract disk.dms
> ```

> **Example:** Convert disk.dms to game.adf (change file name inherited from archive)
>
> ```bash
> as archive extract disk.dms --out=game.adf
> ```

> **Example:** Convert an IPF image to an ADF
>
> ```bash
> as archive extract disk.ipf
> ```

### fs bam

Show, get, mark sectors used or free in Block Allocation Map. Rebuild BAM from scratch.

`<subcommand>` [`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`[sectors]`](#sectors) `[--verbose]`

| subcommand  | adf        | params    | switches (optional) |
| ----------- | ---------- | --------- | ------------------- |
| `show`      | `disk.adf` |           | `--verbose`         |
| `get`       | `disk.adf` | `sectors` |                     |
| `mark-free` | `disk.adf` | `sectors` |                     |
| `mark-used` | `disk.adf` | `sectors` |                     |
| `rebuild`   | `disk.adf` |           |

|       Param | Explanation                                                                               |
| ----------: | :---------------------------------------------------------------------------------------- |
| `--verbose` | show an additional ruler with sector numbers and block types; useful with `--color=force` |

#### show

Show BAM as ASCII map - free and used sectors are marked with `.` and `O`.

> **Example:**
>
> ```bash
> as fs bam show disk.adf
> ```

> Output:
>
> ```bash
>    0: bb........ .......... .......... .......... ..........
>   50: .......... .......... .......... ........OO O........O
>  100: OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO
>  150: OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO
>  200: OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO
>  250: OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO OOOOOOOOOO
>  ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~
> 1700: .......... .......... .......... .......... ..........
> 1750: ..........
> ```

#### get

Shows status of given sector - used/free.

> **Example:** get sector 520 status in BAM
>
> ```bash
> as fs bam get disk.adf 520
> ```
>
> **Output:**
>
> ```bash
> Sector 100: USED
> ```
>
> **Error level**: `1` if block is **USED**, `0` if block is **FREE**

#### mark-used

Mark the given sector as used.

> **Example:** Set sector 520 as used (not free) and correct BAM checksum
>
> ```bash
> as fs bam mark-used disk.adf 520
> ```

> **Error level**: Set sector 520 as used (not free) and correct BAM checksum

#### mark-free

Mark the given sector as free.

> **Example:** Set sector 520 as unused (free) and correct BAM checksum
>
> ```bash
> as fs bam mark-free disk.adf 520
> ```

#### rebuild

Recreates Block Allocation Map at current sector. Sets proper flag in Rootblock to make disk validated again.

If rebuilding makes no changes (including the validation flag and checksums), reports `BAM is already valid; no rebuild needed.` and skips writing the image. With `--test-run`, a needed rebuild reports `BAM rebuild needed (test run; no changes saved).` without saving changes.

The comparison includes an `Allocation changes` count for sectors in the image. It separately reports changed unused bitmap bits beyond the end of the image (not visible in the sector map), and shows changed BAM checksums, rootblock validation flags, and rootblock checksums as before/after values. A zero allocation count can therefore still require metadata corrections.

> **Example:** Validate disk.adf and save it as disk-validated.adf
>
> ```bash
> as fs bam rebuild disk.adf --out=disk-validated.adf
> ```

---

### fs copy-dates

Clone dates of same files/dirs from source ADF to dest ADF

[`<source_adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<dest_adf>`](#adf-adf1-adf2-source_adf-dest_adf)

> **Example:** Clone dates from source.adf to dest.adf
>
> ```bash
> as fs copy-dates source.adf dest.adf
> ```

---

### fs compare

Compare directories of adf1 and adf2

[`<adf1>`](#adf-adf1-adf2-source_adf-dest_adf) [`<adf2>`](#adf-adf1-adf2-source_adf-dest_adf) `[--crc32]` `[--date]` `[--protection]` `[--comment]` `[--only-diff]` `[--verbose]`

|          Param | Explanation                                   |
| -------------: | :-------------------------------------------- |
|         `adf1` | path to the ADF file                          |
|         `adf2` | path to the ADF file                          |
|      `--crc32` | compare crc32 checksum of files               |
|       `--date` | compare dates                                 |
| `--protection` | compare protection bits                       |
|    `--comment` | compare file/dir comments                     |
|  `--only-diff` | show only entries with differences            |
|    `--verbose` | show the number of entries read from each ADF |

> **Example:** Compare filenames and sizes + dates + crc32 of directory entires between disk1.adf and disk2.adf
>
> ```bash
> as fs compare disk1.adf disk2.adf --date --crc32
> ```

---

### sector compare

Raw sector and disk-position operations. Use `as sector <operation> ...`.

Compare source ADF with dest ADF on sector/block level (or just given sectors)

`<mode>` [`<source_adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`[dest_adf]`](#adf-adf1-adf2-source_adf-dest_adf) [`[sectors]`](#sectors) [`[sectors]`](#sectors) `[--brief]` `[--only-diff]` [`[--type=X]`](#block-type)

|                     Param | Explanation                                                                            |
| ------------------------: | :------------------------------------------------------------------------------------- |
|                    `mode` | `adf` compares sectors within one ADF; `adf-to-adf` compares sectors between two ADFs. |
|                 `--brief` | show the sectors that differ without details                                           |
|             `--only-diff` | show only fields with differences                                                      |
| [`--type=X`](#block-type) | override automatic block type detection for damaged blocks                             |

> **Example:** Compare sectors 5 and 10 in file1.adf
>
> ```bash
> as sector compare adf file1.adf 5 10
> ```

> **Example:** Compare sectors 5 and 10 in file1.adf, show detailed diff with just differences displayed
>
> ```bash
> as sector compare adf file1.adf 5 10 --only-diff
> ```

> **Example:** Compare all sectors of file1.adf with same sectors in file2.adf
>
> ```bash
> as sector compare adf-to-adf file1.adf file2.adf
> ```

> **Example:** Compare sector 5 between file1.adf and file2.adf, show brief view
>
> ```bash
> as sector compare adf-to-adf file1.adf file2.adf 5 --brief
> ```

> **Example:** Compare sector 5 of file1.adf with sector 10 of file2.adf, show detailed view in color
>
> ```bash
> as sector compare adf-to-adf file1.adf file2.adf 5 10 --color=force
> ```

---

### sector convert-position

Convert between units: cylinder/head/sector, sector or dec/hex offset in file

`<from_format>` `<from>` `<to>`

|         Param | Explanation                                                  |
| ------------: | :----------------------------------------------------------- |
| `from_format` | source format: `ch`, `sector`, `dec`, or `hex`               |
|        `from` | position to convert, for example `7`, `T5.1`, or `07d0`      |
|          `to` | target format: `ch`, `chs`, `sector`, `dec`, `hex`, or `all` |

> **Example:** Convert track 40.0 into sector numbers
>
> ```bash
> as sector convert-position ch T40.0 sector
> ```

> **Example:** Convert sector 1000 into cylinder/head notation
>
> ```bash
> as sector convert-position sector 1000 ch
> ```

> **Example:** Convert sector 880 into hex offset in ADF
>
> ```bash
> as sector convert-position sector 880 hex
> ```

> **Example:** Convert offset 400000 in ADF to all types (sector, cylinder, head, sector in track, hex)
>
> ```bash
> as sector convert-position dec 400000 all
> ```

---

### sector copy

Copy given sectors from source ADF to destination ADF

[`<source_adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<dest_adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<sectors>`](#sectors)

> **Example:** Copy sectors 0,1 (bootblock) from disk1.adf to disk2.adf
>
> ```bash
> as sector copy disk1.adf disk2.adf 0,1
> ```

> **Example:** Copy tracks 40-49 from disk1.adf to disk2.adf
>
> ```bash
> as sector copy disk1.adf disk2.adf T41.0-T49.1
> ```

---

### image create

Create an ADF image. By default, this creates a zero-filled image without an
AmigaDOS filesystem. Use `--from-dir` to create a formatted image populated
from a local directory tree. Use `--from-file` to import one local file into
the root directory, and `--ss` to create `s/startup-sequence`.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) `[--blank|--hd]` `[--from-file=<file>]` `[--ss[=<content>]]` `[--from-dir=<directory>]` `[--fs=ofs|ffs]` `[--bootable]`

|         Param | Explanation                                                             |
| ------------: | :---------------------------------------------------------------------- |
|     `--blank` | create an empty image without a filesystem (the default)                |
|        `--hd` | create an HD ADF image (3760 sectors, 1.71 MB)                          |
| `--from-file` | import one local file into the root directory                           |
|        `--ss` | create `s/startup-sequence`; without a value, use the imported filename |
|  `--from-dir` | create a formatted image from a local directory tree                    |
|        `--fs` | filesystem for directory import: `ofs` (default) or `ffs`               |
|  `--bootable` | make a directory-imported image bootable                                |

> **Example:** Create a new empty disk.adf ADF file
>
> ```bash
> as image create empty.adf --blank
> ```

> **Example:** Create an FFS ADF from a local directory
>
> ```bash
> as image create games.adf --from-dir=games --fs=ffs
> ```

> **Example:** Import a file and use its basename as `s/startup-sequence`
>
> ```bash
> as image create disk.adf --from-file=Startup --ss
> ```

> **Example:** Create a startup-sequence with explicit content
>
> ```bash
> as image create disk.adf --ss="echo hello<NL>echo world"
> ```

---

### fs date

Get/set date of file/directory in ADF

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<amiga_path>`](#amiga_path-amiga_filedir_path) [`[new_date]`](#date)

> **Example:** Display date of _s/startup-sequence_ file
>
> ```bash
> as fs date disk.adf s/startup-sequence
> ```

> **Example:** Set date of _fonts_ directory to given value
>
> ```bash
> as fs date disk.adf fonts "20.02.2024 12:34:56.78"
> ```

---

### image date

Change one of the timestamps stored in the ADF rootblock.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) `<created|modified|root-modified>` [`<new_date>`](#date)

|           Param | Explanation                    |
| --------------: | :----------------------------- |
|       `created` | filesystem creation time       |
|      `modified` | last disk alteration time      |
| `root-modified` | last RootBlock alteration time |

> **Example:** Set the last disk alteration time
>
> ```bash
> as image date disk.adf modified "20.02.2024 12:34:56.78"
> ```

---

### fs delete

Delete file/dir in ADF

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<amiga_path>`](#amiga_path-amiga_filedir_path) [`[--header=<sector>]`](#sector) `[--wipe]`

|      Param | Explanation                                         |
| ---------: | :-------------------------------------------------- |
| `--header` | sector containing the FileHeader or DirectoryHeader |
|   `--wipe` | wipe the deleted file's sectors                     |

> **Example:** Delete s/startup-sequence
>
> ```bash
> as fs delete disk.adf s/startup-sequence
> ```

> **Example:** Delete fonts directory (with contents)
>
> ```bash
> as fs delete disk.adf fonts
> ```

---

### fs info

Show all available header details and the full integrity report for matching Amiga
files or directories. Known files also show their original name, path, source ADF,
and description from `databases/files.xml`. Both the image and the path inside it
accept wildcards.

[`<adf_pattern>`](#adf_pattern) [`<amiga_path_pattern>`](#amiga_path_pattern-amiga_filedir_pattern)

> **Example:** Show details for startup-sequence
>
> ```bash
> as fs info disk.adf s/startup-sequence
> ```

> **Example:** Show matching font entries in every matching image
>
> ```bash
> as fs info "disks/*.adf" "fonts/*"
> ```

---

### fs dir

List directory of ADF file with some additional information if needed (list of sectors, checksums, file identification, entropy, detected versions). List can be filtered using wildcards. Deleted entries could be displayed. Orphan sectors could be listed if needed.

[`<adf_pattern>`](#adf_pattern) [`[amiga_path_pattern|--amiga-path-regex=<regex>]`](#amiga_path_pattern-amiga_filedir_pattern) `[--sectors]` `[--crc32]` `[--id]` `[--entropy]` `[--date]` `[--protection]` `[--version]` `[--comment]` `[--integrity]` `[--header]` `[--parent]` `[--first-data]` `[--chain]` `[--deleted]` `[--orphans]` `[--ranges]` `[--path]` `[--all]` `[--from-rootblock]`

|                        Param | Explanation                                                                                     |
| ---------------------------: | :---------------------------------------------------------------------------------------------- |
| `--amiga-path-regex=<regex>` | filter full Amiga paths with a regular expression; mutually exclusive with `amiga_path_pattern` |
|                  `--sectors` | show occupied sectors                                                                           |
|                    `--crc32` | show file CRC32 checksums                                                                       |
|                       `--id` | identify files by CRC32 using `databases/files.xml`                                             |
|                  `--entropy` | show file entropy from 0 to 8                                                                   |
|                     `--date` | show dates                                                                                      |
|               `--protection` | show protection bits                                                                            |
|                  `--version` | show detected Amiga HUNK executable and resident-library versions                               |
|                  `--comment` | show comments; always kept, even when every comment is empty                                    |
|                `--integrity` | show file and directory integrity status, coloured green when `OK` and red otherwise            |
|                   `--header` | show file or directory header sectors                                                           |
|                   `--parent` | show file or directory parent sectors                                                           |
|               `--first-data` | show first data sectors                                                                         |
|                    `--chain` | show next hash-chain sectors                                                                    |
|                      `--all` | show all additional columns; the comment column is dropped when no entry has a comment          |
|                     `--path` | show full Amiga paths                                                                           |
|                  `--deleted` | show entries absent from hash tables                                                            |
|                  `--orphans` | show data sectors without file headers                                                          |
|                   `--ranges` | display `--sectors` values as ranges, for example `100-103`                                     |
|           `--from-rootblock` | traverse from the RootBlock as AmigaDOS does, rather than scanning all sectors                  |

> **Note:** the `date` column is shortened to minutes, for example
> `25.12.1999 14:03`.

> **Undo status:** `YES` can be recovered. If its original parent is unavailable, recover the file with `fs undelete --header=<sector> --dir-header=<destination>` or reconstruct its `lost-dir@sector` parent. `NO` cannot be recovered safely.

> **Example:** Show direcotry of disk1.adf with additional date and crc32 columns
>
> ```bash
> as fs dir disk1.adf --date --crc32
> ```

> **Example:** Show directory entries starting with "data"
>
> ```bash
> as fs dir disk1.adf data*
> ```

> **Example:** Show directory entries including deleted + list of orphans
>
> ```bash
> as fs dir disk1.adf --deleted --orphans
> ```

---

### sector export

Save specified sectors to local file. If local file exists, it will be overwritten.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<output_file_path>`](#output_file_path) [`<sectors>`](#sectors)

> **Example:** Save sector 20 to file sector_20.dat
>
> ```bash
> as sector export disk.adf sector_20.dat 20
> ```

---

### fs extract-all

Extract the complete ADF directory tree to a local directory. File and directory modification dates are restored; an Amiga entry without `W` is written as a read-only Windows entry.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`[output_dir]`](#output_dir-directory)

> **Example:** Extract all files to a chosen directory
>
> ```bash
> as fs extract-all disk.adf files
> ```

> **Example:** Extract using the default directory name
>
> ```bash
> as fs extract-all disk.adf
> ```

---

### fs extract

Extract file from ADF to local file. If local file exists, it will be overwritten.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<amiga_file_path>`](#amiga_file_path) [`[output_file_path]`](#output_file_path) [`[--file-header=<sector>]`](#sector) `[--use-seq]` [`[--start-data-block=<sector>]`](#sector)

|                                    Param | Explanation                                                                   |
| ---------------------------------------: | :---------------------------------------------------------------------------- |
|      [`--file-header=<sector>`](#sector) | sector containing the FileHeader                                              |
|                              `--use-seq` | use sequence numbers in OFS data-block headers instead of the FileHeader      |
| [`--start-data-block=<sector>`](#sector) | start at a block and follow its OFS data-block sequence; requires `--use-seq` |

> **Example:** Extract statup-sequence file to ss.txt
>
> ```bash
> as fs extract disk.adf s/startup-sequence ss.txt
> ```

> **Example:** Extract file with FileHeaderBlock located at sector 1048
>
> ```bash
> as fs extract disk.adf does-not-matter somefile.txt --file-header=1048
> ```

> **Example:** Extract file game.exe, but use OFS DataBlock sequence as a method
>
> ```bash
> as fs extract disk.adf game.exe game.exe --use-seq
> ```

> **Example:** Extract file fragment starting at block 450 and following sequence (OFS only)
>
> ```bash
> as fs extract disk.adf does-not-matter damaged.dat --use-seq --start-data-block=450
> ```

---

### recover orphans

Extract orphaned files (files without headers or files with incomplete blocks) from ADF

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`[output_dir]`](#output_dir-directory)

> **Example:** Extract orphans from disk.adf to current directory
>
> ```bash
> as recover orphans disk.adf
> ```

> **Example:** Extract orphans from disk.adf to my_dir\disk1 directory
>
> ```bash
> as recover orphans disk.adf my_dir\disk1
> ```

---

### fs repair

Repair damaged filesystem metadata while preserving recoverable sectors. The command can restore a missing bootblock, reconstruct the rootblock and BAM, rebuild directory hash chains, repair checksums and dates, and normalize DD/HD image size. Unresolved ambiguous structures are reported as TODO items.

`Issue` lines identify detected problems using the same descriptions as `report`. `Repaired` lines list only sectors whose bytes changed, with their block type, changed fields (`date`, `checksum`, `metadata`), and owning file or directory path when available. These details are shown by default; `--verbose` additionally includes issue codes. `--test-run` labels proposed changes as `Would repair`; an incomplete repair labels partial changes as `Changed`. Remaining problems use `Unresolved` lines with sector and path details. Low-level messages without sector context are suppressed during repair.

A standard-size AmigaDOS image without detected issues is left unchanged: `Filesystem is already valid; no repairs needed.` No output image or backup is created in that case. Valid hash-chain ordering and unused bitmap bits are preserved rather than normalized unnecessarily. Date validation compares local Amiga date components, avoiding daylight-saving shifts.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) `[--verbose]`

> **Example:** Repair an image missing its bootblock and rootblock
>
> ```bash
> as fs repair damaged.adf
> ```

---

### recover files

Recover files from an ADF by scanning file headers and OFS data blocks directly. This is intended for images missing a bootblock, rootblock, or both; recovered files are written flat to the output directory. If the output directory is omitted, a directory named after the ADF file without its extension is created.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`[output_dir]`](#output_dir-directory)

> **Example:** Recover files from an image with damaged filesystem anchors
>
> ```bash
> as recover files damaged.adf recovered
> ```

> **Example:** Recover files to a directory named after the ADF file
>
> ```bash
> as recover files damaged.adf
> ```

---

### sector fill

Fill given sectors with string or hex values

[`<string|hex>`](#hexstring) [`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<sectors>`](#sectors) `<fill_string|fill_hex>`

> **Example:** Fills sector 150 with "DOS" string
>
> ```bash
> as sector fill string disk.adf 150 "DOS"
> ```

> **Example:** Fills track 40.0 with hex value 0xDEADBEEF
>
> ```bash
> as sector fill hex disk.adf T40.0 DEADBEEF
> ```

---

### sector duplicates

Find duplicated sectors or tracks in ADF

`<subcommand>` [`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) `[--skip-empty]`

|          Param | Explanation                          |
| -------------: | :----------------------------------- |
|   `subcommand` | `tracks` or `sectors`                |
| `--skip-empty` | do not check empty sectors or tracks |

> **Example:** List duplicated tracks in disk.adf
>
> ```bash
> as sector duplicates tracks disk.adf
> ```

> **Example:** List duplicated sectors in disk.adf, but skip empty sectors
>
> ```bash
> as sector duplicates sectors disk.adf --skip-empty
> ```

> **Error level**: Number of duplicated tracks/sectors

---

### block references

Find references to given sector number(s) in blocks

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<sectors>`](#sectors)

> **Example:** Find blocks mentioning sector 1370
>
> ```bash
> as block references disk.adf 1370
> ```

---

### fingerprint

Calculate image, track, or sector checksums for an ADF. Disk-level fingerprints
can be limited to selected hash algorithms; track and sector output uses CRC16.

`<item>` [`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) `[--crc32]` `[--md5]` `[--sha1]`

|                        Param | Explanation                                                                                 |
| ---------------------------: | :------------------------------------------------------------------------------------------ |
|                       `item` | `disk`, `tracks`, or `sectors` to calculate checksums for the whole ADF, tracks, or sectors |
| `--crc32`, `--md5`, `--sha1` | select disk-level checksums; without these switches, all three are displayed                |

> **Example:** Show checksums for ADF (crc32, md5, sha1)
>
> ```bash
> as fingerprint disk disk.adf
> ```

> **Example:** Show checksums for each track
>
> ```bash
> as fingerprint tracks disk.adf
> ```

> **Example:** Show checksums for each sector
>
> ```bash
> as fingerprint sectors disk.adf
> ```

> **Example:** Calculate only the MD5 fingerprint for an ADF
>
> ```bash
> as fingerprint disk disk.adf --md5
> ```

---

### show font

Display Amiga bitmap fonts from local `.font` files, TextFont descriptors, or disk
images. Local files, images, and font paths inside images accept wildcards.

`<font-file-pattern> [text] | <image-pattern>` [`<amiga_file_pattern>`](#amiga_file_pattern) `[text] [--verbose] [--hi-res] [--inverse] [--save-as-pbm]`

|                Param | Explanation                                                         |
| -------------------: | :------------------------------------------------------------------ |
|  `font-file-pattern` | local `.font` file, TextFont descriptor, directory, or wildcard     |
|      `image-pattern` | ADF, EADF, DMS, or IPF file, directory, or wildcard                 |
| `amiga_file_pattern` | Amiga file pattern for fonts inside every image                     |
|               `text` | text to render; defaults to `Abc`                                   |
|          `--verbose` | display FontContents and descriptor metadata before the preview     |
|           `--hi-res` | display only the graphical preview with doubled vertical resolution |
|          `--inverse` | invert preview colors in the console and PBM files                  |
|      `--save-as-pbm` | export one PBM preview for each available font size                 |

> **Example:** Display a local font with metadata
>
> ```bash
> as show font helvetica.font "Hello" --verbose
> ```

> **Example:** Display a single local TextFont descriptor
>
> ```bash
> as show font Helvetica/18 "Hello" --hi-res
> ```

> **Example:** Export previews from a font stored in an ADF
>
> ```bash
> as show font disk.adf Fonts/Helvetica.font "Hello" --save-as-pbm
> ```

> **Example:** Display matching fonts from every matching image
>
> ```bash
> as show font "disks/*.adf" "Fonts/*.font" "Hello"
> ```

---

### sector restore-bad

Copy good sectors from source ADF to destination ADF (if it contains [`bad sector`](#sectors-considered-bad) in corresponding sector).

[`<source_adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<dest_adf>`](#adf-adf1-adf2-source_adf-dest_adf)

> **Example:** Fix bad sectors in disk2.adf using good sectors from disk1.adf
>
> ```bash
> as sector restore-bad disk1.adf disk2.adf
> ```

---

### block checksum-recalculate

Recalculate the stored checksum of each selected block that contains a checksum.
The checksum is calculated from the current block contents; this does not recover
damaged data or prove that the contents are correct.
If any selected block cannot be recalculated, the command fails without changing
the input image or creating an output image with `--out`.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<sectors>`](#sectors)

> **Example:** Fix checksum in sector 1200
>
> ```bash
> as block checksum-recalculate disk.adf 1200
> ```

> **Example:** Fix checksum of bootblock
>
> ```bash
> as block checksum-recalculate disk.adf 0
> ```

> **Example:** Fix checksum of rootblock
>
> ```bash
> as block checksum-recalculate disk.adf 880
> ```

---

### fs normalize-dates

Fix wrong dates (set to future or unset) setting them to the date of last disk modification (taken from rootblock)

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf)

> **Example:** Fix dates on disk.adf
>
> ```
> as fs normalize-dates disk.adf
> ```

---

### fs repair-saddam

Repair Saddam virus damages. Decrypt encrypted sectors and correct BAM entries in rootblock.

[`<adf_pattern>`](#adf_pattern)

> **Example:** Repair disk.adf damaged by Saddam virus
>
> ```bash
> as fs repair-saddam disk.adf
> ```

---

### image format

Format disk (wipe all sectors, create minimal Bootblock, Rootblock and BAM). ADF file have to exist on disk. If you need new formatted ADF, use create + format commands in sequence.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) `[--fs=ofs|ffs]` `[--bootable]`

|        Param | Explanation                                                             |
| -----------: | :---------------------------------------------------------------------- |
|       `--fs` | filesystem: `ofs` (DOS0, default) or `ffs` (DOS1)                       |
| `--bootable` | make the disk bootable by writing OFS or FFS boot code to the BootBlock |

> **Example:** Format disk.adf - write DOSx to bootblock, create RootBlock and BAM
>
> ```bash
> as image format disk.adf
> ```

> **Example:** Format disk.adf in FFS and make it bootable - write bootblock with bootcode, create RootBlock and BAM
>
> ```bash
> as image format disk.adf --bootable --fs=ffs
> ```

---

### fs hash-chain

List the hash chain tree for all active entries, starting from the rootblock.
The `->` link marks an entry stored directly in its parent hash table; `=>`
marks an entry reached through the preceding entry's collision `hash_chain`.
Each link also shows the parent hash-table bucket used by that chain.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf)

> **Example:** List every entry path from the rootblock
>
> ```bash
> as fs hash-chain disk.adf
> ```

---

---

### sector dump

Print sector(s) as hex view

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<sectors>`](#sectors)

> **Example:** Print sector 10
>
> ```bash
> as sector dump disk.adf 10
> ```

> **Example:** Print sectors 0 and 1 (bootblock)
>
> ```bash
> as sector dump disk.adf 0,1
> ```

---

### identify

Identify ADF, DMS, or IPF images from their contents using the bundled TOSEC
or ADF-Workshop databases. A file path, wildcard, or directory can be supplied;
directories and wildcards are processed recursively with `--recursive`.

[`<adf_pattern>`](#adf_pattern) `[--tosec]` `[--adfw]` `[--crc32|--md5|--sha1]` `[--rename]` `[--rebuild-cache]`

|             Param | Explanation                                                   |
| ----------------: | :------------------------------------------------------------ |
|         `--tosec` | search TOSEC; default and first when combined with `--adfw`   |
|         `--crc32` | identify with TOSEC CRC32; default for TOSEC                  |
|           `--md5` | identify with TOSEC MD5                                       |
|          `--sha1` | identify with TOSEC SHA-1                                     |
|          `--adfw` | search ADF-Workshop after a TOSEC miss when both are selected |
|        `--rename` | rename a matching image to its database entry name            |
| `--rebuild-cache` | rebuild the database cache before identification              |

TOSEC data is loaded from `databases/TOSEC` and ADF-Workshop data from
`databases/ADF-W`. The TOSEC hash-selection switches apply only with `--tosec`;
when neither database switch is present, TOSEC with CRC32 matching is used.
At least one matching database must be installed: use TOSEC data for the
default/`--tosec` lookup, or ADF-Workshop data for `--adfw`.

**How a name is selected:** TOSEC is an exact CRC32, MD5, or SHA-1 lookup and
uses the matching TOSEC entry name. With `--tosec --adfw`, TOSEC has priority;
ADF-Workshop is consulted only when TOSEC has no match. When used alone,
`--adfw` first tries exact disk signatures, then falls back to track similarity.
For multiple ADF-W candidates, the best track-match ratio wins, followed by
agreement with the rootblock disk label and a more specific entry name. A nearby
descriptive ADF-W name can be preferred over a generic catalog-disk name.

> **Example:** Identify an image using the default TOSEC CRC32 lookup
>
> ```bash
> as identify disk.adf
> ```

> **Example:** Identify every ADF in a directory by MD5 and rename matches
>
> ```bash
> as identify "disks/*.adf" --tosec --md5 --rename
> ```

> **Example:** Use ADF-Workshop only when TOSEC has no match
>
> ```bash
> as identify "disks/*.adf" --tosec --adfw
> ```

> **Example:** Search the ADF-Workshop database
>
> ```bash
> as identify disk.adf --adfw
> ```

---

### sector import

Import sector(s) from file

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<input_file>`](#input_file) [`<starting_sector>`](#sector)

> **Example:** Import sector from file to sector 100 in disk.adf
>
> ```bash
> as sector import disk.adf sector.dat 100
> ```

> **Example:** Import multiple sectors from file starting at sector 200 in disk.adf
>
> ```bash
> as sector import disk.adf sectors.dat 200
> ```

---

### fs import

Import a local file into an ADF. Without `amiga_file_path`, the input filename is used in the disk root. A destination of `/` or `.` also imports into the root. A path ending in `/`, or an existing directory path, imports the file into that directory. The imported entry keeps the source file's last-modification time and mapped Windows protection attributes (`READONLY`, `ARCHIVE`, readable, writable, and executable mode).

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<input_file>`](#input_file) [`[amiga_file_path]`](#amiga_file_path) `[--update-rootblock]`

With `--update-rootblock`, advance the rootblock's last modification date to the imported entry's date. For an entry directly in the root directory, also advance the last root alteration date. Later rootblock dates and the filesystem creation date are preserved. Without this flag, rootblock dates are unchanged.

> **Example:** Import local `startup-sequence` into the `s` directory
>
> ```bash
> as fs import disk.adf startup-sequence s/
> ```

> **Example:** Import local `readme.txt` as `s/startup-sequence`
>
> ```bash
> as fs import disk.adf readme.txt s/startup-sequence
> ```

---

### block install-bb

Install standard bootblock (useful for removing bootblock viruses)

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) `[--fs=ofs1|ofs2|ffs]`

|  Param | Explanation                                                         |
| -----: | :------------------------------------------------------------------ |
| `--fs` | bootblock filesystem: `ofs1`, `ofs2`, or `ffs`; detected if omitted |

> **Example:** Install Old File System bootblock
>
> ```bash
> as block install-bb disk.adf --fs=ofs1
> ```

> **Example:** Install Fast File System bootblock
>
> ```bash
> as block install-bb disk.adf --fs=ffs
> ```

> **Example:** Install a bootblock matching the filesystem detected from data blocks
>
> ```bash
> as block install-bb disk.adf
> ```

---

### image label

Get or set DOS disk label

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`[new_label]`](#new_label)

> **Example:** Show current disk label
>
> ```bash
> as image label disk.adf
> ```

> **Example:** Change disk.adf label to "MyNewLabel"
>
> ```bash
> as image label disk.adf MyNewLabel
> ```

---

### fs comment

Set a comment of up to 79 characters on a file or directory in an ADF.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<amiga_path>`](#amiga_path-amiga_filedir_path) [`<comment>`](#comment)

> **Example:** Set a comment on startup-sequence
>
> ```bash
> as fs comment disk.adf s/startup-sequence "Boot script"
> ```

---

### sector list-bad

List [`bad sectors`](#sectors-considered-bad) on disk

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) `[--tracks]`

|      Param | Explanation                              |
| ---------: | :--------------------------------------- |
| `--tracks` | display tracks instead of sector numbers |

> **Example:** Show bad sectors
>
> ```bash
> as sector list-bad disk.adf
> ```

> **Example:** Show bad tracks
>
> ```bash
> as sector list-bad disk.adf --tracks
> ```

> **Error level**: Number of bad sectors

---

### block list

List blocks on disk and their types, contents, checksum. You can filter it by range, type, good/bad, BAM usage, etc.

An otherwise unrecognized sector whose checksum is valid when interpreted as a
BAM is reported as `Old Block Allocation Map`. This can identify a previous BAM
left on disk after the RootBlock was updated.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`[sectors]`](#sectors) `[--only-bad]` `[--only-unrecognized]` `[--skip-unrecognized]` `[--skip-ok]` `[--skip-checksumless]` `[--skip-empty]` `[--skip-used]` `[--only-free]` `[--skip-free]` `[--only-used]` `[--skip-zero]` [`[--type=X]`](#block-type) `[--tracks]`

|                     Param | Explanation                                                         |
| ------------------------: | :------------------------------------------------------------------ |
| [`--type=X`](#block-type) | show only the selected block type                                   |
|              `--only-bad` | show only bad sectors and wrong-checksum sectors                    |
|     `--only-unrecognized` | show only unrecognized sectors                                      |
|     `--skip-unrecognized` | skip unrecognized sectors                                           |
|               `--skip-ok` | skip sectors with valid checksums; sectors without checksums remain |
|     `--skip-checksumless` | skip sectors without checksums                                      |
|            `--skip-empty` | skip empty sectors                                                  |
|             `--only-used` | show sectors marked as used in BAM (same as `--skip-free`)          |
|             `--skip-used` | skip sectors marked as used in BAM (same as `--only-free`)          |
|             `--only-free` | show sectors marked as free in BAM (same as `--skip-used`)          |
|             `--skip-free` | skip sectors marked as free in BAM (same as `--only-used`)          |
|             `--skip-zero` | skip sectors filled with zeroes (`0x00`)                            |
|                `--tracks` | show track notation instead of sector numbers                       |

> **Example:** List all disk sectors
>
> ```bash
> as block list disk.adf
> ```

> **Example:** List used sectors with checksum problems
>
> ```bash
> as block list disk.adf --skip-ok --skip-checksumless --skip-free
> ```

> **Example:** List only unrecognized sectors
>
> ```bash
> as block list disk.adf --only-unrecognized
> ```

---

### fs mkdir

Create new directory at given path

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<amiga_dir_path>`](#amiga_dir_path) `[--parents]` [`[--dir-header=<sector>]`](#sector)

|                              Param | Explanation                                                                                |
| ---------------------------------: | :----------------------------------------------------------------------------------------- |
|                        `--parents` | create missing parent directories                                                          |
| [`--dir-header=<sector>`](#sector) | use the specified sector for the new DirectoryHeaderBlock instead of the first free sector |

> **Example:** Create fonts directory in disk root directory
>
> ```bash
> as fs mkdir disk.adf fonts
> ```

> **Example:** Create `topaz` inside the existing `fonts` directory
>
> ```bash
> as fs mkdir disk.adf fonts/topaz
> ```

> **Example:** Create a complete directory tree
>
> ```bash
> as fs mkdir disk.adf some/non/existent/dir --parents
> ```

> Without `--parents`, the parent directory must already exist. With `--parents`, `--dir-header` applies only to the final directory.

> **Example:** Create a directory with its header at sector 1000
>
> ```bash
> as fs mkdir disk.adf fonts --dir-header=1000
> ```

---

### sector patch

Write bytes at a byte offset relative to the start of a selected sector. The
value can be a hexadecimal byte sequence, a literal string, or a decimal
byte, word, or longword. Words and longwords are written in Amiga big-endian
order. This command modifies raw image data; it does not search for matches.

`<hex|string|byte|word|long>` [`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<sector>`](#sector) [`<offset>`](#offset) `<string|hex|byte|word|long>`

| Param                                     | Explanation                                                          |
| ----------------------------------------- | -------------------------------------------------------------------- |
| `hex`                                     | write the supplied hexadecimal bytes                                 |
| `string`                                  | write the literal string without a terminating NUL byte              |
| <code>byte &#124; word &#124; long</code> | write a decimal numeric value as 1, 2, or 4 bytes                    |
| `sector`                                  | sector at which the write is based; use a single sector, not a range |
| `offset`                                  | decimal byte offset relative to the start of the sector              |

> **Example:** Patch hex bytes "DE AD" at offset 20 in sector 1000
>
> ```bash
> as sector patch hex disk.adf 1000 20 "DE AD"
> ```

> **Example:** Write the big-endian longword `123456` at offset 16
>
> ```bash
> as sector patch long disk.adf 1000 16 123456
> ```

---

### fs rename

Rename file or directory in ADF

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<amiga_path>`](#amiga_path-amiga_filedir_path) [`<amiga_name>`](#amiga_name-amiga_filedir_name) [`[--header=<sector>]`](#sector)

|      Param | Explanation                                         |
| ---------: | :-------------------------------------------------- |
| `--header` | sector containing the FileHeader or DirectoryHeader |

> **Example:** Rename startup-sequence in s directory to startup-sequence.old
>
> ```bash
> as fs rename disk.adf s/startup-sequence startup-sequence.old
> ```

> **Example:** Rename devs directory to devices
>
> ```bash
> as fs rename disk.adf devs devices
>
> ```

---

### fs protect

Change protection attributes of a file or directory in an ADF.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<amiga_path>`](#amiga_path-amiga_filedir_path) `<attributes>`

|        Param | Explanation                                                                                   |
| -----------: | :-------------------------------------------------------------------------------------------- |
| `attributes` | one or more of `h`, `s`, `p`, `a`, `r`, `w`, `e`, `d`; prefix with `+` to set or `-` to clear |

> **Example:** Set script and pure attributes
>
> ```bash
> as fs protect disk.adf s/startup-sequence +sp
> ```

---

### fs replace

Replace file in ADF with input file. Input file does not need to be exact size as file in ADF.

With `--update-rootblock`, advance the rootblock's last modification date to the written entry's date. For an entry directly in the root directory, also advance the last root alteration date. Later rootblock dates and the filesystem creation date are preserved. Replacement keeps the existing file date; the flag does not copy the input file's timestamp. Without this flag, rootblock dates are unchanged.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<amiga_file_path>`](#amiga_file_path) [`<input_file>`](#input_file) [`[--file-header=<sector>]`](#sector) [`[--parent=<sector>]`](#sector) [`[--exclude-sectors=<sectors>]`](#sectors) [`[--prefer-sectors=<sectors>]`](#sectors) [`[--force-sectors=<sectors>]`](#sectors) `[--update-rootblock]`

|                                     Param | Explanation                                     |
| ----------------------------------------: | :---------------------------------------------- |
|       [`--file-header=<sector>`](#sector) | sector containing the FileHeader                |
|            [`--parent=<sector>`](#sector) | parent directory sector                         |
| [`--exclude-sectors=<sectors>`](#sectors) | exclude these sectors during block allocation   |
|  [`--prefer-sectors=<sectors>`](#sectors) | try these sectors first during block allocation |
|   [`--force-sectors=<sectors>`](#sectors) | force use of these sectors                      |
|                   `--update-rootblock` | advance rootblock dates to the written entry date |

> **Example:** Replace startup-sequence in s directory in ADF with startup-sequence file from current directory
>
> ```bash
> as fs replace disk.adf s/startup-sequence startup-sequence
> ```

---

### report

Display ADF information and report detected issues.

The `Directory` table carries an `integrity` column summarising each entry's
health (`OK`, or the failing parts: `HDR`, `PARENT`, `DATE`, `EXT`, `BLK`,
`BAM`), coloured green or red and placed before the comment column. The comment
column itself is dropped when no entry has a comment.

Each entry in `Detected issues` names the sector the problem sits in, describes
it in plain words and, where the raw number means something, spells that out
too. Issues found while walking a file also name the file they belong to:

```
Issue : Sector 548 - file data block has the wrong primary type (found type 0x4C414D45, in Utilities/MultiView)
Issue : Sector 880 - BAM validity flag is invalid
```

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) `[--brief]` `[--verbose]`

|       Param | Explanation                                                                                                   |
| ----------: | :------------------------------------------------------------------------------------------------------------ |
|   `--brief` | print only a few lines with the overall health verdict                                                        |
| `--verbose` | display BootBlock and Block Allocation Map field details, and append the internal code to each detected issue |

With `--brief` the command reports only what needs attention: a line each for
the bootblock (including virus detection), the filesystem (rootblock, BAM and
whether the disk is validated - each marked and coloured on its own, so a mixed
line shows green and red side by side), damaged files, media
problems (bad blocks, duplicated tracks, over/underdump) and detected issues.
Healthy areas are omitted, so a clean image prints just the `Verdict` line,
which is `OK` (green), `Warning` (yellow) or `NOT OK` (red). The exit code is
unchanged. Status markers render as `[OK]`/`[WARN]`/`[ERR]`, or as
check/warning/cross glyphs with `--utf8`.

> **Example:** Display information and issues for disk.adf
>
> ```bash
> as report disk.adf
> ```

> **Example:** Display a short health summary of disk.adf
>
> ```bash
> as report disk.adf --brief
> ```

---

### search

Search ADF images and supported containers by sector data, token expression, or
file metadata and contents.

In addition to native ADF images, search automatically opens Extended ADF images
(`.adf` or `.eadf`) and supported containers: `.adz`, `.dms`, `.ipf`, `.lzx`,
`.pp`, `.gz`, `.gzip`, `.tgz`, `.lha`, `.lzh`, `.7z`,
`.zip`, `.rar`, `.r00`, `.arj`, `.tar`, `.iso`, `.udf`, `.ccd`, `.img`, `.cdi`,
`.bin`, `.isz`, `.mdf`, `.cso`, and `.nrg`. With `--recursive`, search also
visits subdirectories; supported containers are searched recursively even when
they are nested inside another container. Use `--archive-exts` to add container
extensions, `--no-archive-exts` to exclude them, or `--scan-all-files` to probe
every file as a possible container.

#### `hex` or `string`

`hex|string` [`<adf_pattern>`](#adf_pattern) [`<hex|string>`](#hexstring)

The first argument is the literal mode keyword: use `hex` for hexadecimal bytes
or `string` for text. The final argument is the value to find in sectors.

#### `token`

`token` [`<adf_pattern>`](#adf_pattern) `<token_query|token_query_file>`

Search sector fields and values using a token expression or a file containing
one or more token expressions.

|              Param | Explanation                                                       |
| -----------------: | :---------------------------------------------------------------- |
|      `token_query` | token expression: `<block>:<offset><operator><value_type><value>` |
| `token_query_file` | path to a file containing tokens                                  |

For token searches, `fn:r:<regex>` matches file names and `fc:<offset>:r<regex>`
matches file contents. Use `fc:*:r<regex>` to search the whole file, or a numeric
offset (including a negative offset from the end) to match at one position. Token
regex matches keep the existing one-match-per-file and token-group (`+`/`|`)
reporting behavior. File-content regex cannot match across or against embedded NUL
bytes; each non-NUL segment is searched separately.

#### `file`

`file` [`<adf_pattern>`](#adf_pattern) `[--file-name=<pattern>|--file-name-regex=<regex>]` `[--file-size=<number>|<min>-<max>]` `[--disk-name=<pattern>|--disk-name-regex=<regex>]` `[--file-content=<string>|--file-content-regex=<regex>]` `[--file-content-hex=<hex_data>]` `[--file-content-offset=<start>|--file-content-range=<start>-<end>]` `[--file-crc32=<hex_crc32>]` `[--case-insensitive|-i]` `[--collect-adfs=<dir>]` `[--collect-files=<dir>]`

Search file and disk names, file sizes, checksums, and file contents.

|                                Param | Explanation                                                                                                                                                          |
| -----------------------------------: | :------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
|              `--file-name=<pattern>` | find file or directory names containing a wildcard pattern                                                                                                           |
|          `--file-name-regex=<regex>` | find file or directory names matching a regular expression                                                                                                           |
|                        `--file-size` | find files with an exact size or within an inclusive size range                                                                                                      |
|              `--disk-name=<pattern>` | find ADFs with a matching disk name                                                                                                                                  |
|          `--disk-name-regex=<regex>` | find ADFs with a disk name matching a regular expression                                                                                                             |
|            `--file-content=<string>` | find text in file contents, for example `mathtrans 31.64`                                                                                                            |
|       `--file-content-regex=<regex>` | find a regular expression in each non-NUL content segment                                                                                                            |
|      `--file-content-hex=<hex_data>` | find hexadecimal data in file contents, for example `00 FF`                                                                                                          |
|      `--file-content-offset=<start>` | search file contents from byte offset `start`                                                                                                                        |
| `--file-content-range=<start>-<end>` | search file contents within the half-open byte range $[start,end)$                                                                                                   |
|           `--case-insensitive`, `-i` | search without case sensitivity                                                                                                                                      |
|           `--file-crc32=<hex_crc32>` | find files with the given CRC32                                                                                                                                      |
|               `--collect-adfs=<dir>` | collect matching ADFs in a directory; output names include CRC32                                                                                                     |
|              `--collect-files=<dir>` | collect matching files in a directory; output names include AmigaDOS names, CRC32, recognized version metadata, and `[crunched]` for high-entropy unrecognized files |

The `--file-name` and `--disk-name` options keep their existing `*` and `?` wildcard behavior. Use the corresponding `*-regex` option for regular expressions. All `<regex>` values use the bundled tiny-regex-c syntax described in the [`regex`](#regex) parameter reference. The wildcard and regex variant of each option are mutually exclusive.

#### Token format

|               Param | Explanation                                                            |
| ------------------: | :--------------------------------------------------------------------- |
|       `token_query` | `token` followed by an optional AND or OR operator and another `token` |
| <code>&#124;</code> | OR operator                                                            |
|                 `+` | AND operator                                                           |

`+` requires every token in its group to match the same ADF image. Tokens in
an AND group are evaluated independently across the whole image; `+` does not
require their matches to be in the same sector. The group count is the lowest
count of its tokens. OR groups are added together, so `A+B|C` means
`(A+B)|C`, with `+` evaluated before `|`.

|   Param | Explanation                                          |
| ------: | :--------------------------------------------------- |
| `token` | `block` `:` `offset` `operator` `value_type` `value` |

- `block` = `*` | `block_number` | [`block_type_letter`](#block-type)
  - `block_number` = [0—*blocks_in_adf*] (usually 1759 in DD and 3518 in HD)

- `offset` = `*` | `$00-$01FF` | `0-511` | `field` | `field[index]`
  - `*` - any offset in block
  - `field` - named field from the structure matching [`block_type_letter`](#block-type)
  - `field[index]` - indexed element of an array field, e.g. `bm_pages[0]`
  - Named fields use the member names from `utils/blocks.h` and are available with block type letters.
- `operator` = `=`(`:`) | `!` | `>` | `<`
  - `=` or `:` - equal
  - `!` - not equal
  - `>` - greater than (numeric `b`, `w`, or `l` values)
  - `<` - lower than (numeric `b`, `w`, or `l` values)
- `value_type` = `s` | `$` | `l` | `w` | `b` | `r` | `*`
  - `s` - string
  - `$` - hexadecimal value (max. 255 bytes decoded)
  - `l` - long word - 4 bytes (will be swapped to big-endian for matching)
  - `w` - word - 2 bytes (will be swapped to big-endian for matching)
  - `b` - 1 byte
  - `r` - regular expression (used by `fn` and `fc` file tokens)
  - `*` - value doesn't matter / don't check - just find for sectors matching `<block>`
- `value` = `string` | `hex` | `long` | `word` | `byte`
  - `string` = some text
  - `hex` = hexadecimal value, e.g. 2fa1
  - `long` = `$hex_value` | `decimal_value`, e.g. $a1a2a3a4 or 133512
  - `word` = `$hex_value` | `decimal_value`, e.g. $a1a2 or 65000
  - `byte` = `$hex_value` | `decimal_value`, e.g. $fe or 128

#### Named block-field reference

Named offsets use the field identifiers from `utils/blocks.h` and are resolved
with `offsetof`. The offset is relative to the beginning of the 512-byte
sector. For an array field, the table gives the offset formula and the valid
index range. A field name without `[index]` refers to the first byte or element
of that field.

The `Type` column is the recommended token value type: `l` reads a 4-byte
longword, `w` reads a 2-byte word, `b` reads one byte, and `s` reads text. The
parser currently resolves a named field to an offset only; it does not enforce
the recommended type. Using a different numeric type changes the read width:
`l` on a `w` or `b` field reads four bytes starting at that offset, while `w` or
`b` on an `l` field reads only the first two or one byte. Such a read can include
bytes from the next field. An error is reported only when the requested value
would extend beyond the end of the sector.

##### `b` - BootBlock

| Field ID            | Offset (dec) | Offset (hex) | Type         | Meaning                              |
| ------------------- | -----------: | -----------: | ------------ | ------------------------------------ |
| `diskType`          |            0 |     `0x0000` | `s` / `b[i]` | `DOS` signature and filesystem flags |
| `chksum`            |            4 |     `0x0004` | `l`          | Boot block checksum                  |
| `rootblock`         |            8 |     `0x0008` | `l`          | Root block sector number             |
| `bootblock_code[i]` |     `12 + i` | `0x000C + i` | `b`          | Boot code byte, `i=0..1011`          |

##### `R` - RootBlock

| Field ID      | Offset (dec) |      Offset (hex) | Type         | Meaning                                     |
| ------------- | -----------: | ----------------: | ------------ | ------------------------------------------- |
| `type`        |            0 |          `0x0000` | `l`          | Primary block type, `T_HEADER`              |
| `header_key`  |            4 |          `0x0004` | `l`          | Unused root block header key                |
| `high_seq`    |            8 |          `0x0008` | `l`          | Unused sequence value                       |
| `ht_size`     |           12 |          `0x000C` | `l`          | Hash table size in longwords                |
| `first_data`  |           16 |          `0x0010` | `l`          | Unused first data pointer                   |
| `chksum`      |           20 |          `0x0014` | `l`          | Root block checksum                         |
| `ht[i]`       |   `24 + 4*i` | `0x0018 + 0x04*i` | `l`          | Directory hash table entry, `i=0..71`       |
| `bm_flag`     |          312 |          `0x0138` | `l`          | BAM validity flag, `0xFFFFFFFF` means valid |
| `bm_pages[i]` |  `316 + 4*i` | `0x013C + 0x04*i` | `l`          | Bitmap block pointer, `i=0..24`             |
| `bm_ext`      |          416 |          `0x01A0` | `l`          | First bitmap extension block                |
| `r_days`      |          420 |          `0x01A4` | `l`          | Last root alteration date                   |
| `r_mins`      |          424 |          `0x01A8` | `l`          | Last root alteration time in minutes        |
| `r_ticks`     |          428 |          `0x01AC` | `l`          | Last root alteration time in ticks          |
| `name_len`    |          432 |          `0x01B0` | `b`          | Volume name length                          |
| `diskname[i]` |    `433 + i` |      `0x01B1 + i` | `s` / `b[i]` | Volume name, `i=0..29`                      |
| `UNUSED1`     |          463 |          `0x01CF` | `b`          | Reserved byte                               |
| `UNUSED2`     |          464 |          `0x01D0` | `l`          | Reserved longword                           |
| `UNUSED3`     |          468 |          `0x01D4` | `l`          | Reserved longword                           |
| `v_days`      |          472 |          `0x01D8` | `l`          | Last disk alteration date                   |
| `v_mins`      |          476 |          `0x01DC` | `l`          | Last disk alteration time in minutes        |
| `v_ticks`     |          480 |          `0x01E0` | `l`          | Last disk alteration time in ticks          |
| `c_days`      |          484 |          `0x01E4` | `l`          | Filesystem creation date                    |
| `c_mins`      |          488 |          `0x01E8` | `l`          | Filesystem creation time in minutes         |
| `c_ticks`     |          492 |          `0x01EC` | `l`          | Filesystem creation time in ticks           |
| `next_hash`   |          496 |          `0x01F0` | `l`          | Unused hash chain pointer                   |
| `parent_dir`  |          500 |          `0x01F4` | `l`          | Unused parent directory pointer             |
| `extension`   |          504 |          `0x01F8` | `l`          | First directory cache block                 |
| `sec_type`    |          508 |          `0x01FC` | `l`          | Secondary type, `ST_ROOT`                   |

##### `E` - FileExtensionBlock

| Field ID         | Offset (dec) |      Offset (hex) | Type | Meaning                                  |
| ---------------- | -----------: | ----------------: | ---- | ---------------------------------------- |
| `type`           |            0 |          `0x0000` | `l`  | Primary block type, `T_LIST`             |
| `header_key`     |            4 |          `0x0004` | `l`  | Self pointer                             |
| `high_seq`       |            8 |          `0x0008` | `l`  | Number of data block pointers            |
| `UNUSED1`        |           12 |          `0x000C` | `l`  | Reserved longword                        |
| `UNUSED2`        |           16 |          `0x0010` | `l`  | Reserved longword                        |
| `chksum`         |           20 |          `0x0014` | `l`  | Block checksum                           |
| `data_blocks[i]` |   `24 + 4*i` | `0x0018 + 0x04*i` | `l`  | Data block pointer, `i=0..71`            |
| `info[i]`        |  `312 + 4*i` | `0x0138 + 0x04*i` | `l`  | Reserved information longword, `i=0..45` |
| `UNUSED3`        |          496 |          `0x01F0` | `l`  | Reserved longword                        |
| `parent`         |          500 |          `0x01F4` | `l`  | File header block pointer                |
| `extension`      |          504 |          `0x01F8` | `l`  | Next file extension block                |
| `sec_type`       |          508 |          `0x01FC` | `l`  | Secondary type, `ST_FILE`                |

##### `D` - DirectoryHeaderBlock

| Field ID     | Offset (dec) |      Offset (hex) | Type         | Meaning                               |
| ------------ | -----------: | ----------------: | ------------ | ------------------------------------- |
| `type`       |            0 |          `0x0000` | `l`          | Primary block type, `T_HEADER`        |
| `header_key` |            4 |          `0x0004` | `l`          | Self pointer                          |
| `UNUSED1[i]` |    `8 + 4*i` | `0x0008 + 0x04*i` | `l`          | Reserved longword, `i=0..2`           |
| `chksum`     |           20 |          `0x0014` | `l`          | Block checksum                        |
| `ht[i]`      |   `24 + 4*i` | `0x0018 + 0x04*i` | `l`          | Directory hash table entry, `i=0..71` |
| `UNUSED2[i]` |  `312 + 4*i` | `0x0138 + 0x04*i` | `l`          | Reserved longword, `i=0..1`           |
| `protect`    |          320 |          `0x0140` | `l`          | Protection flags                      |
| `UNUSED3`    |          324 |          `0x0144` | `l`          | Reserved longword                     |
| `comm_len`   |          328 |          `0x0148` | `b`          | Comment length                        |
| `comment[i]` |    `329 + i` |      `0x0149 + i` | `s` / `b[i]` | Comment text, `i=0..79`               |
| `UNUSED4[i]` |    `409 + i` |      `0x0199 + i` | `b`          | Reserved padding byte, `i=0..10`      |
| `days`       |          420 |          `0x01A4` | `l`          | Last access date                      |
| `mins`       |          424 |          `0x01A8` | `l`          | Last access time in minutes           |
| `ticks`      |          428 |          `0x01AC` | `l`          | Last access time in ticks             |
| `name_len`   |          432 |          `0x01B0` | `b`          | Directory name length                 |
| `dirname[i]` |    `433 + i` |      `0x01B1 + i` | `s` / `b[i]` | Directory name, `i=0..30`             |
| `UNUSED5[i]` |  `464 + 4*i` | `0x01D0 + 0x04*i` | `l`          | Reserved longword, `i=0..1`           |
| `next_link`  |          472 |          `0x01D8` | `l`          | Hardlink chain pointer                |
| `UNUSED6[i]` |  `476 + 4*i` | `0x01DC + 0x04*i` | `l`          | Reserved longword, `i=0..4`           |
| `hash_chain` |          496 |          `0x01F0` | `l`          | Next entry with the same hash         |
| `parent`     |          500 |          `0x01F4` | `l`          | Parent directory block                |
| `extension`  |          504 |          `0x01F8` | `l`          | First directory cache block           |
| `sec_type`   |          508 |          `0x01FC` | `l`          | Secondary type, `ST_USERDIR`          |

##### `F` - FileHeaderBlock

| Field ID         | Offset (dec) |      Offset (hex) | Type         | Meaning                          |
| ---------------- | -----------: | ----------------: | ------------ | -------------------------------- |
| `type`           |            0 |          `0x0000` | `l`          | Primary block type, `T_HEADER`   |
| `header_key`     |            4 |          `0x0004` | `l`          | Self pointer                     |
| `high_seq`       |            8 |          `0x0008` | `l`          | Number of data block pointers    |
| `data_size`      |           12 |          `0x000C` | `l`          | Unused data size field           |
| `first_data`     |           16 |          `0x0010` | `l`          | First data block pointer         |
| `chksum`         |           20 |          `0x0014` | `l`          | Block checksum                   |
| `data_blocks[i]` |   `24 + 4*i` | `0x0018 + 0x04*i` | `l`          | Data block pointer, `i=0..71`    |
| `UNUSED1`        |          312 |          `0x0138` | `l`          | Reserved longword                |
| `UID`            |          316 |          `0x013C` | `w`          | User ID                          |
| `GID`            |          318 |          `0x013E` | `w`          | Group ID                         |
| `protect`        |          320 |          `0x0140` | `l`          | Protection flags                 |
| `byte_size`      |          324 |          `0x0144` | `l`          | File size in bytes               |
| `comm_len`       |          328 |          `0x0148` | `b`          | Comment length                   |
| `comment[i]`     |    `329 + i` |      `0x0149 + i` | `s` / `b[i]` | Comment text, `i=0..78`          |
| `UNUSED2[i]`     |    `408 + i` |      `0x0198 + i` | `b`          | Reserved padding byte, `i=0..11` |
| `days`           |          420 |          `0x01A4` | `l`          | Last change date                 |
| `mins`           |          424 |          `0x01A8` | `l`          | Last change time in minutes      |
| `ticks`          |          428 |          `0x01AC` | `l`          | Last change time in ticks        |
| `name_len`       |          432 |          `0x01B0` | `b`          | Filename length                  |
| `filename[i]`    |    `433 + i` |      `0x01B1 + i` | `s` / `b[i]` | Filename, `i=0..29`              |
| `UNUSED3`        |          463 |          `0x01CF` | `b`          | Reserved byte                    |
| `UNUSED4`        |          464 |          `0x01D0` | `l`          | Reserved longword                |
| `real_entry`     |          468 |          `0x01D4` | `l`          | Real file or directory pointer   |
| `next_link`      |          472 |          `0x01D8` | `l`          | Hardlink chain pointer           |
| `UNUSED5[i]`     |  `476 + 4*i` | `0x01DC + 0x04*i` | `l`          | Reserved longword, `i=0..4`      |
| `hash_chain`     |          496 |          `0x01F0` | `l`          | Next entry with the same hash    |
| `parent`         |          500 |          `0x01F4` | `l`          | Parent directory block           |
| `extension`      |          504 |          `0x01F8` | `l`          | First file extension block       |
| `sec_type`       |          508 |          `0x01FC` | `l`          | Secondary type, `ST_FILE`        |

##### `d` - DataBlockOFS

| Field ID     | Offset (dec) | Offset (hex) | Type | Meaning                      |
| ------------ | -----------: | -----------: | ---- | ---------------------------- |
| `type`       |            0 |     `0x0000` | `l`  | Primary block type, `T_DATA` |
| `header_key` |            4 |     `0x0004` | `l`  | File header block pointer    |
| `seq_num`    |            8 |     `0x0008` | `l`  | Data block sequence number   |
| `data_size`  |           12 |     `0x000C` | `l`  | Number of data bytes         |
| `next_data`  |           16 |     `0x0010` | `l`  | Next data block pointer      |
| `chksum`     |           20 |     `0x0014` | `l`  | Data block checksum          |
| `data[i]`    |     `24 + i` | `0x0018 + i` | `b`  | File data byte, `i=0..487`   |

For an FFS data sector, the raw payload is `data[i]` at offset `i`, with
`i=0..511`. It has no separate block-type letter.

##### `B` and `G` - BitmapAllocationBlock

Both block letters use the same bitmap layout.

| Field ID | Offset (dec) |      Offset (hex) | Type | Meaning                         |
| -------- | -----------: | ----------------: | ---- | ------------------------------- |
| `chksum` |            0 |          `0x0000` | `l`  | Bitmap block checksum           |
| `map[i]` |    `4 + 4*i` | `0x0004 + 0x04*i` | `l`  | Bitmap map longword, `i=0..126` |

##### `H` and `h` - HardLink

Both hardlink block letters use the same layout.

| Field ID     | Offset (dec) |      Offset (hex) | Type         | Meaning                          |
| ------------ | -----------: | ----------------: | ------------ | -------------------------------- |
| `type`       |            0 |          `0x0000` | `l`          | Primary block type, `T_HEADER`   |
| `header_key` |            4 |          `0x0004` | `l`          | Self pointer                     |
| `UNUSED1[i]` |    `8 + 4*i` | `0x0008 + 0x04*i` | `l`          | Reserved longword, `i=0..2`      |
| `chksum`     |           20 |          `0x0014` | `l`          | Block checksum                   |
| `UNUSED2[i]` |   `24 + 4*i` | `0x0018 + 0x04*i` | `l`          | Reserved longword, `i=0..73`     |
| `protect`    |          320 |          `0x0140` | `l`          | Protection flags                 |
| `UNUSED3`    |          324 |          `0x0144` | `l`          | Reserved longword                |
| `comm_len`   |          328 |          `0x0148` | `b`          | Comment length                   |
| `comment[i]` |    `329 + i` |      `0x0149 + i` | `s` / `b[i]` | Comment text, `i=0..78`          |
| `UNUSED4[i]` |    `408 + i` |      `0x0198 + i` | `b`          | Reserved padding byte, `i=0..11` |
| `days`       |          420 |          `0x01A4` | `l`          | Last access date                 |
| `mins`       |          424 |          `0x01A8` | `l`          | Last access time in minutes      |
| `ticks`      |          428 |          `0x01AC` | `l`          | Last access time in ticks        |
| `name_len`   |          432 |          `0x01B0` | `b`          | Hardlink name length             |
| `name[i]`    |    `433 + i` |      `0x01B1 + i` | `s` / `b[i]` | Hardlink name, `i=0..30`         |
| `UNUSED5`    |          464 |          `0x01D0` | `l`          | Reserved longword                |
| `real_entry` |          468 |          `0x01D4` | `l`          | Real file or directory pointer   |
| `next_link`  |          472 |          `0x01D8` | `l`          | Hardlink chain pointer           |
| `UNUSED6[i]` |  `476 + 4*i` | `0x01DC + 0x04*i` | `l`          | Reserved longword, `i=0..4`      |
| `hash_chain` |          496 |          `0x01F0` | `l`          | Next entry with the same hash    |
| `parent`     |          500 |          `0x01F4` | `l`          | Parent directory block           |
| `UNUSED7`    |          504 |          `0x01F8` | `l`          | Reserved longword                |
| `sec_type`   |          508 |          `0x01FC` | `l`          | `ST_LDIR` or `ST_LFILE`          |

##### `S` - SoftLink

| Field ID           | Offset (dec) |      Offset (hex) | Type         | Meaning                          |
| ------------------ | -----------: | ----------------: | ------------ | -------------------------------- |
| `type`             |            0 |          `0x0000` | `l`          | Primary block type, `T_HEADER`   |
| `header_key`       |            4 |          `0x0004` | `l`          | Self pointer                     |
| `UNUSED1[i]`       |    `8 + 4*i` | `0x0008 + 0x04*i` | `l`          | Reserved longword, `i=0..2`      |
| `chksum`           |           20 |          `0x0014` | `l`          | Block checksum                   |
| `symbolic_name[i]` |     `24 + i` |      `0x0018 + i` | `s` / `b[i]` | Referenced path, `i=0..286`      |
| `UNUSED2[i]`       |  `312 + 4*i` | `0x0138 + 0x04*i` | `l`          | Reserved longword, `i=0..2`      |
| `protect`          |          324 |          `0x0144` | `l`          | Protection flags                 |
| `comm_len`         |          328 |          `0x0148` | `b`          | Comment length                   |
| `comment[i]`       |    `329 + i` |      `0x0149 + i` | `s` / `b[i]` | Comment text, `i=0..78`          |
| `UNUSED3[i]`       |    `408 + i` |      `0x0198 + i` | `b`          | Reserved padding byte, `i=0..11` |
| `days`             |          420 |          `0x01A4` | `l`          | Last access date                 |
| `mins`             |          424 |          `0x01A8` | `l`          | Last access time in minutes      |
| `ticks`            |          428 |          `0x01AC` | `l`          | Last access time in ticks        |
| `name_len`         |          432 |          `0x01B0` | `b`          | Softlink name length             |
| `slname[i]`        |    `433 + i` |      `0x01B1 + i` | `s` / `b[i]` | Softlink name, `i=0..30`         |
| `UNUSED4[i]`       |  `464 + 4*i` | `0x01D0 + 0x04*i` | `l`          | Reserved longword, `i=0..7`      |
| `hash_chain`       |          496 |          `0x01F0` | `l`          | Next entry with the same hash    |
| `parent`           |          500 |          `0x01F4` | `l`          | Parent directory block           |
| `UNUSED5`          |          504 |          `0x01F8` | `l`          | Reserved longword                |
| `sec_type`         |          508 |          `0x01FC` | `l`          | Secondary type, `ST_SOFTLINK`    |

##### `C` - DirectoryCacheBlock

Only the raw sector header fields are available as token offsets. The
`records` member is an in-memory pointer to parsed entries, not a sector field.

| Field ID     | Offset (dec) | Offset (hex) | Type | Meaning                              |
| ------------ | -----------: | -----------: | ---- | ------------------------------------ |
| `type`       |            0 |     `0x0000` | `l`  | Directory cache block type, `T_DIRC` |
| `header_key` |            4 |     `0x0004` | `l`  | Self pointer                         |
| `parent`     |            8 |     `0x0008` | `l`  | Parent directory block               |
| `records_nb` |           12 |     `0x000C` | `l`  | Number of directory cache records    |
| `next_dirc`  |           16 |     `0x0010` | `l`  | Next directory cache block           |
| `chksum`     |           20 |     `0x0014` | `l`  | Directory cache checksum             |

> **Example tokens:**

> `0:3=b$01+*:0=sIRAK+*:4!sR+880:320>b$12`

> `0:3=b$01` - Block 0, offset 3, byte value $01

> `*:0=sIRAK` - Any block, offset 0, string value equal "IRAK"

> `*:*=sIRAK` - Any block \*, offset any, string value equal "IRAK"

> `*:4!sR` - Any block \*, offset 4, string value NOT equal "R"

> `880:320>b$12` - Block 880, offset 320, byte value greater $12

> `b:3:b$03` - Bootblock, offset 3, byte value equal $03

> `R:bm_flag=l$FFFFFFFF` - RootBlock with a valid BAM

> `R:bm_pages[0]!l$FFFFFFFF` - RootBlock whose first bitmap page is not the invalid marker

|                  Param | Explanation                                                              |
| ---------------------: | :----------------------------------------------------------------------- |
| `filepath_with_tokens` | token expression loaded from a file; it does not need surrounding quotes |

> **Example token file**: `invalid_bitmap.token`

```text
R:bm_flag!l$FFFFFFFF
```

#### Usage examples

> **Example:** find sectors containing PARADOX string
>
> ```bash
> as search string disk.adf PARADOX
> ```

> **Example:** find sectors with given hex value
>
> ```bash
> as search hex disk.adf "4B 52 5A 59"
> ```

> **Example:** find sectors infected with Saddam virus
>
> ```bash
> as search token disk.adf "*:0:sIRAK"
> ```

> **Example:** find disks with tokens defined in file `valid_bitmap.token`
>
> ```bash
> as search token disk.adf valid_bitmap.token
> ```

> **Example:** find disks with value $01 at offset $03 in bootblock (sector 0)
>
> ```bash
> as search token disk.adf "0:3=$01"
> ```

> **Example:** find file with name icon.library, size 5688 and content containing "(22 Jun 1988)"
>
> ```bash
> as search file disk.adf --file-name=icon.library --file-size=5688 --file-content="(22 Jun 1988)"
> ```

> **Example:** find file with name startup-sequence and content containing "Cracked by"
>
> ```bash
> as search file disk.adf --file-name="s/startup-sequence" --file-content="Cracked by"
> ```

---

### sector wipe-matching

Wipe sectors that contain the supplied string or hex pattern.
If no sectors are wiped, the input stays unchanged and no backup or `--out` image is created.

[`<hex|string>`](#hexstring) [`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<hex|string>`](#hexstring) `[--starts-with]`

|           Param | Explanation                                           |
| --------------: | :---------------------------------------------------- |
| `--starts-with` | match only sectors that start with the supplied value |

> **Example:** Wipe sectors containing PARADOX string
>
> ```bash
> as sector wipe-matching string disk.adf PARADOX
> ```

> **Example:** Wipe sectors which starts with given hex value
>
> ```bash
> as sector wipe-matching hex disk.adf "4B 52 5A 59" --starts-with
> ```

---

### block show

Show detailed AmigaDOS block fields. For more details, including all fields and indexes, use `--verbose`.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<sector>`](#sector) [`[--type=X]`](#block-type)

|                     Param | Explanation                             |
| ------------------------: | :-------------------------------------- |
| [`--type=X`](#block-type) | override automatic block type detection |

> **Example:** Show Rootblock details
>
> ```bash
> as block show disk.adf 880
> ```

> **Example:** Show block 1045 details, show ALL fields
>
> ```bash
> as block show disk.adf 1045 --verbose
> ```

---

### fs type

Print files in the terminal. The image argument and the AmigaDOS file path both
accept wildcards; every matching file from every matching image is printed.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<amiga_file_pattern>`](#amiga_file_pattern) `[--text]` `[--hex]`

|    Param | Explanation                                                   |
| -------: | :------------------------------------------------------------ |
| `--text` | treat the file as text, overriding automatic type detection   |
|  `--hex` | treat the file as binary, overriding automatic type detection |

> **Example:** Print executable file as hex (auto)
>
> ```bash
> as fs type disk.adf c/Assign
> ```

> **Example:** Print startup-sequence file as text (auto)
>
> ```bash
> as fs type disk.adf s/startup-sequence
> ```

> **Example:** Print dict file as hex (override)
>
> ```bash
> as fs type disk.adf dict --hex
> ```

> **Example:** Print every startup script from matching images
>
> ```bash
> as fs type "disks/*.adf" "s/startup*" --text
> ```

---

### fs undelete

Undelete file/dir in ADF, if possible.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`[amiga_path_pattern]`](#amiga_path_pattern-amiga_filedir_pattern) [`[--header=<sector>]`](#sector) [`[--dir-name=<name>]`](#amiga_name-amiga_filedir_name) [`[--dir-header=<sector>]`](#sector)

|                                                 Param | Explanation                                                                         |
| ----------------------------------------------------: | :---------------------------------------------------------------------------------- |
|                        [`--header=<sector>`](#sector) | use a file or directory header sector when a wiped parent prevents path lookup      |
| [`--dir-name=<name>`](#amiga_name-amiga_filedir_name) | name for a recreated `lost-dir@sector`; defaults to `lost-dir-<sector>`             |
|                    [`--dir-header=<sector>`](#sector) | restore the entry under the given existing DirectoryHeaderBlock or RootBlock sector |

> **Tip:** If one or more parent directories are deleted, undeleting a file restores the highest missing parent and its complete subtree. Use `--dir-header` only to relocate the requested entry under an existing directory or rootblock.

> **Note:** `fs delete --wipe` erases a directory header, so that directory cannot be restored with its original name or contents. Deleted children with a valid header are listed as `YES`; recover one directly with `lost-dir@<sector>/<name> --dir-header=<existing sector>`, or use `--header=<sector>` and `--dir-header=<existing sector>`.

> **Tip:** To reconstruct the erased directory itself, pass the `lost-dir@sector` shown by `fs dir --deleted --path`. The sector must not be referenced by the active filesystem; its raw contents and BAM state may be damaged. `--dir-header` selects its new parent, and all directly orphaned files and directories are restored into the reconstructed directory.

> **Example:** Undeletes s/startup-sequence
>
> ```bash
> as fs undelete disk.adf s/startup-sequence
> ```

> **Example:** Undeletes fonts directory
>
> ```bash
> as fs undelete disk.adf fonts
> ```

> **Example:** Undeletes all deleted text files in `A/B`
>
> ```bash
> as fs undelete disk.adf A/B/*.txt
> ```

> **Example:** Recovers a file whose parent directory header was wiped, under the rootblock at sector 880
>
> ```bash
> as fs undelete disk.adf --header=884 --dir-header=880
> ```

> **Example:** Recovers `needle.txt` from a wiped parent into the rootblock at sector 880
>
> ```bash
> as fs undelete disk.adf lost-dir@883/needle.txt --dir-header=880
> ```

> **Example:** Recreates `lost-dir@883` as `C` below sector 882
>
> ```bash
> as fs undelete disk.adf lost-dir@883 --dir-name=C --dir-header=882
> ```

---

### sector wipe

Wipe sectors (with zeroes)

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<sectors>`](#sectors) `[--update-bam]`

|          Param | Explanation                                            |
| -------------: | :----------------------------------------------------- |
| `--update-bam` | mark wiped sectors as free in the Block Allocation Map |

> **Example:** Wipe sectors 1000 and 1010 and mark them as free in BAM
>
> ```bash
> as sector wipe disk.adf 1000,1010 --update-bam
> ```

---

### clean deleted

Wipe sectors of deleted files.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf)

> **Example:** Wipe sectors which belongs to deleted files
>
> ```bash
> as clean deleted disk.adf
> ```

---

### clean orphans

Wipe sectors which belongs to orphaned files (data blocks with lost header)

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf)

> **Example:** Wipe sectors with files orphans
>
> ```bash
> as clean orphans disk.adf
> ```

---

### show version

Display Amiga version strings found in local files or in files stored in disk images.
Local files and images can be selected individually, by wildcard, or by directory;
use `--recursive` to include subdirectories.

This command reports versions of the inspected Amiga files, not the version of
ADF Surgeon itself.

`<file|adf> [amiga_file_pattern]`

|                Param | Explanation                                                |
| -------------------: | :--------------------------------------------------------- |
|               `file` | local file, directory, or wildcard to scan                 |
|                `adf` | ADF, EADF, DMS, or IPF file, directory, or wildcard        |
| `amiga_file_pattern` | Amiga file pattern (`*` and `?` allowed) inside each image |

> **Example:** Scan matching local files
>
> ```bash
> as show version libs/*.library
> ```

> **Example:** Scan matching files inside DMS images
>
> ```bash
> as show version disks/*.dms libs/*.library
> ```

---

### show icon

Display Amiga icons from local `.info` files or disk images. Both the host-side
input and the AmigaDOS path inside each image accept wildcards and directories.

`<info-file-pattern|image-pattern> [amiga_file_pattern] [--verbose] [--hi-res] [--save-as-ppm] [--wb13|--wb20|--mwb]`

|                Param | Explanation                                                   |
| -------------------: | :------------------------------------------------------------ |
|  `info-file-pattern` | local `.info` file, directory, or wildcard                    |
|      `image-pattern` | ADF, EADF, DMS, or IPF file, directory, or wildcard           |
| `amiga_file_pattern` | Amiga file pattern for `.info` files inside every image       |
|          `--verbose` | display condensed icon information and an RGB preview         |
|           `--hi-res` | display only the RGB preview with doubled vertical resolution |
|      `--save-as-ppm` | write PPM files without displaying output                     |
|             `--wb13` | use the Workbench 1.3 icon palette                            |
|             `--wb20` | use the Workbench 2.0 icon palette (default)                  |
|              `--mwb` | use the Magic Workbench icon palette                          |

> **Example:** Display a local icon
>
> ```bash
> as show icon Disk.info --verbose
> ```

> **Example:** Display every root icon from every matching image
>
> ```bash
> as show icon "disks/*.adf" "*.info"
> ```

> **Example:** Read an icon from an ADF and save it as PPM
>
> ```bash
> as show icon disk.adf Disk.info --save-as-ppm
> ```

---

### show keymap

Display active key mappings from a classic Amiga HUNK keymap file or a keymap
stored inside an ADF image. Output is a table with `raw_code`, `key`, and
`value` columns; raw codes are shown in hexadecimal and qualifiers are prefixed
in the order `Ctrl+Alt+Shift+`. A space value is shown as a literal space in
the value column.

`<keymap-file|adf> [keymap-path]`

|         Param | Explanation                                  |
| ------------: | :------------------------------------------- |
| `keymap-file` | path to a local Amiga HUNK keymap file       |
|         `adf` | ADF image containing a keymap file           |
| `keymap-path` | Amiga path to the keymap file inside the ADF |

> **Example:** Display a local keymap
>
> ```bash
> as show keymap usa1
> ```

> **Example:** Display the USA keymap stored in an ADF
>
> ```bash
> as show keymap disk.adf devs/KeyMaps/usa-pol
> ```

---

### show system-configuration

Display details of an Amiga system-configuration file directly or from an ADF image.

`<system-configuration-file|adf>` `[--wb13|--wb20]` `[--hi-res]` `[--verbose]` `[--save-as-ppm]`

|                       Param | Explanation                                                                     |
| --------------------------: | :------------------------------------------------------------------------------ |
| `system-configuration-file` | path to an Amiga system-configuration file                                      |
|                       `adf` | path to an ADF containing `devs/system-configuration` or `system-configuration` |
|                    `--wb13` | render the AmigaDOS CLI color preview in Workbench 1.3 style                    |
|                    `--wb20` | render the AmigaDOS CLI color preview in Workbench 2.0 style (default)          |
|                  `--hi-res` | display the pointer preview with doubled vertical resolution                    |
|                 `--verbose` | display all decoded preference fields before previews                           |
|             `--save-as-ppm` | save the pointer preview as a PPM file without displaying previews              |

With `--utf8=force`, the CLI preview uses Unicode box-drawing
characters and a full-block cursor; otherwise it uses an ASCII-compatible frame.

> **Example:** Display details from an ADF image
>
> ```bash
> as show system-configuration disk.adf
> ```

> **Example:** Display the CLI color preview with Workbench 1.3 window chrome
>
> ```bash
> as show system-configuration system-configuration --wb13
> ```

---

### Dev-only commands

The following commands are available only in dev builds (`build.ps1 -BuildType dev`).

#### dev db-add

Add matching files from an ADF to the CRC32 file-identification database in
`databases/files.xml`. The source image is not modified.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<amiga_file_pattern>`](#amiga_file_pattern)

> **Example:** Add files from the `C` directory to the identification database
>
> ```bash
> as dev db-add workbench.adf "C/*"
> ```

---

#### dev name-hash

Calculate hash for directory entry (Rootblock, FileHeader and DirHeader hash tables)

[`<hex|string>`](#hexstring) `<name to hash as hex|string>` `[--intl]`

|    Param | Explanation                                      |
| -------: | :----------------------------------------------- |
| `--intl` | use International Mode when calculating the hash |

> **Example:** Show hash value for name "asl.library"
>
> ```bash
> as dev name-hash string asl.library
> ```

> **Example:** Show hash value for name "KRZYŻÓWKI" (written as hex values) in International Mode
>
> ```bash
> as dev name-hash hex "4B 52 5A 59 DE D3 57 4B 49" --intl
> ```

---

#### dev wipe-by-header-key

Wipe sectors having reference to this header (file/dir)

The header sector accepts decimal digits only; for example, `1058` addresses
sector 1058. Hexadecimal forms such as `0x422` and `$422` are not accepted.
Invalid values and sectors outside the image's range are rejected before modification.

[`<adf>`](#adf-adf1-adf2-source_adf-dest_adf) [`<header>`](#header)

> **Example:** Wipe sectors with reference to 1000 as file/dir header
>
> ```bash
> as dev wipe-by-header-key disk.adf 1000
> ```

## Supported formats

| Format                                    | Extensions / identification                                                    | Access and limitations                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   |
| :---------------------------------------- | :----------------------------------------------------------------------------- | :----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Amiga Disk File (ADF)                     | `.adf`; standard DD 880KB or HD 1760KB images                                  | DOS0-DOS3 have full filesystem support (OFS/FFS, including International mode). DOS4-DOS5 and DOS6-DOS7 support most filesystem operations with the limitations described below.                                                                                                                                                                                                                                                                                                                                         |
| UAE Extended ADF (EADF)                   | `.adf` or `.eadf`; `UAE-1ADF` header                                           | Read-only. Standard DD sectors are decoded in memory for inspection, directory listing, searching, and archive operations. Raw tracks use their exact declared bit length and support standard single- or double-sync Amiga MFM sectors. Missing, unformatted, and nonstandard sectors are zero-filled and reported. Extracting to ADF is lossy: copy protection and other nonstandard disk data are discarded because the ADF format does not support them. The output is for data access only and may not boot or run. |
| Interchangeable Preservation Format (IPF) | `.ipf`; requires `CAPSImg.dll`                                                 | Read-only. Standard DD Amiga MFM sectors are decoded for listing, searching, and extraction. Converting to ADF is lossy: copy protection and other nonstandard disk data are discarded because the ADF format does not support them. The output is for data access only and may not boot or run.                                                                                                                                                                                                                         |
| Disk Masher System (DMS)                  | `.dms`                                                                         | Read-only container. Can be listed, searched, and extracted to an ADF.                                                                                                                                                                                                                                                                                                                                                                                                                                                   |
| ADF GZip                                  | `.adz`, `.gz`, `.gzip`, `.tgz`                                                 | Read-only compressed container. The extracted ADF can be inspected or saved separately.                                                                                                                                                                                                                                                                                                                                                                                                                                  |
| LZX and PowerPacker                       | `.lzx`, `.pp`                                                                  | Read-only archives. Entries can be listed, searched, and extracted.                                                                                                                                                                                                                                                                                                                                                                                                                                                      |
| 7-Zip-backed containers                   | `.7z`, `.zip`, `.rar`, `.r00`, `.arj`, `.tar`, `.lha`, `.lzh`                  | Read-only containers. Entries can be listed, searched recursively, and extracted. Use `--archive-exts` to explicitly enable another extension advertised by `7z.dll` or a loaded plugin.                                                                                                                                                                                                                                                                                                                                 |
| Optical-image containers                  | `.iso`, `.udf`, `.ccd`, `.img`, `.cdi`, `.bin`, `.isz`, `.mdf`, `.cso`, `.nrg` | Read-only containers opened through 7-Zip when supported.                                                                                                                                                                                                                                                                                                                                                                                                                                                                |

ADF Surgeon recognizes these AmigaDOS bootblock types:

| Type   | Filesystem and features                  | Support status and limitations                                                                                                                                                                  |
| :----- | :--------------------------------------- | :---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `DOS0` | OFS                                      | Full filesystem support.                                                                                                                                                                        |
| `DOS1` | FFS                                      | Full filesystem support.                                                                                                                                                                        |
| `DOS2` | OFS with International mode              | Full filesystem support.                                                                                                                                                                        |
| `DOS3` | FFS with International mode              | Full filesystem support.                                                                                                                                                                        |
| `DOS4` | OFS with DirCache and International mode | Most filesystem operations are supported, but DirCache blocks are read and tracked without being updated or rebuilt after mutations                                                             |
| `DOS5` | FFS with DirCache and International mode | Most filesystem operations are supported, but DirCache blocks are read and tracked without being updated or rebuilt after mutations                                                             |
| `DOS6` | OFS with Long Filename (LFN) support     | LFN-aware filesystem operations are implemented in the main file and directory mutation paths. Completely error-free write behavior cannot be guaranteed for every operation and image variant. |
| `DOS7` | FFS with Long Filename (LFN) support     | LFN-aware filesystem operations are implemented in the main file and directory mutation paths. Completely error-free write behavior cannot be guaranteed for every operation and image variant. |

DirCache and LFN images are exceptionally rare. They can be inspected, listed, searched, reported, and
extracted. DOS4-DOS5 mutations currently update the normal filesystem metadata
but do not maintain DirCache records or chains. DOS6-DOS7 mutations use the LFN
header layouts in the main file and directory operation paths.

## Parameters (and accepted format)

### adf, adf1, adf2, source_adf, dest_adf

> Path to the ADF file
> `disk.adf`
> `subdir\game.adf`
> `c:\amiga\games\lemmings.adf`

### adf_pattern

> Path to ADF file or directory (can use wildcard `*`, `?`)
> `game-disk*.adf`
> `work\utils-10?.adf`
> `c:\amiga\games` (= `c:\amiga\games\*.*`)

### amiga_dir

> **Name** of _directory_ in ADF
> `devs`
> `topaz`

### amiga_dir_path

> **Full path** to _directory_ in ADF
> `devs`
> `fonts/topaz`

### amiga_file_path

> **Full path** to _file_ in ADF
> `system-configuration`
> `c/Shell`
> `libs/req.library`
> `fonts/topazpl/8`

### amiga_file_pattern

> **Full path pattern** to _file_ in ADF (can use wildcard `*`, `?`)
> `s/startup*`
> `libs/req?.library`
> `icons/*.info`

### amiga_name (amiga_filedir_name)

> **Name** (without path) of _file/directory_ in ADF
> `devs`
> `Assign`

### amiga_path (amiga_filedir_path)

> **Full path** to _file/directory_ in ADF
> `devs`
> `c/Assign`

### amiga_path_pattern (amiga_filedir_pattern)

> **Full path** to _file/directory_ in ADF (can use wildcard `*`, `?`) in ADF
> `file*`
> `file0??.iff`

### date

> Date in one of following formats
> `"DD.MM.YYYY HH:MM:SS.XX"` (you can skip milliseconds/seconds or time)
> `"29.02.2024 12:34:56"`
> `"29.02.2024 12:34"`
> `"29.02.2024"`

### header

> Sector referenced as header by file/dir blocks [0—*blocks_in_adf*] (usually 1759 in DD and 3518 in HD) for regular disks or [0..3599] for HD disks

### input_file

> Path to a local file used as command input.

### sector

> Sector number [0—*blocks_in_adf*] (usually 1759 in DD and 3518 in HD) for regular disks or [0..3599] for HD disks
> `1`
> `880`

### output_file_path

> Path to a local output file. Parent directories are created when needed.

### output_dir, directory

> Path to a local directory. `output_dir` is a destination; `directory` is the source tree for `image create --from-dir`.

### new_label

> New DOS disk label.

### comment

> Comment to assign to an Amiga file or directory.

### offset

> Byte offset within a sector.

### sectors

> Sector numbers [0-1759] for regular disks or [0..3599] for HD disks, or ranges, comma separated
> `1,2,3`
> `1-10,20-30`
> `0-1,880,881`

### hex|string

> Data in hexadecimal format
> `"00 02 f5"`
> `000008`
> `FA`
> or text format
> `sometext`
> `"some text with spaces"`

> Tip: Use `"` to surround text if it contains spaces.

### regex

> A regular expression interpreted by the bundled tiny-regex-c engine. Matching
> is byte-oriented, not Unicode-aware.

| Atom                           | Meaning                                                                                                                                                                   |
| ------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Literal character              | Matches that byte. Escape a metacharacter with `\`, for example `\.` matches a literal dot.                                                                               |
| `.`                            | Any byte except NUL (`0x00`).                                                                                                                                             |
| `^`, `$`                       | Beginning and end of a string or non-NUL content segment. Use both for an exact match.                                                                                    |
| `[abc]`, `[^abc]`              | One byte inside, or outside, the character class. Ranges are supported: `[a-zA-Z0-9]`.                                                                                    |
| `\d`, `\D`                     | Digit (`[0-9]`) or non-digit.                                                                                                                                             |
| `\w`, `\W`                     | Word character (`[a-zA-Z0-9_]`) or non-word character.                                                                                                                    |
| `\s`, `\S`                     | Whitespace (space, tab, form feed, carriage return, newline, or vertical tab) or non-whitespace.                                                                          |
| `\xNN`                         | One byte specified as two hexadecimal digits, for example `\x1B`.                                                                                                         |
| `*`, `+`, `?`                  | The preceding simple atom zero or more, one or more, or zero or one times. `*` and `+` are greedy.                                                                        |
| `{n}`, `{n,}`, `{,m}`, `{n,m}` | The preceding simple atom exactly `n`, at least `n`, at most `m`, or from `n` to `m` times. Values must be from `1` to `32767`; in `{n,m}`, `m` must be greater than `n`. |
| Vertical bar                   | Alternative. Parentheses group an expression; groups do not capture text and cannot be referenced later.                                                                  |

The engine does not support PCRE-specific features such as word boundaries
(`\b`), lookarounds, backreferences, named groups, or Unicode character
classes. A backslash before any other character makes that character literal.

Without `^`, a regex can match at any position in a filename, disk label, or
content segment. `--file-content-regex` checks each non-NUL segment of a file
separately, so a match never crosses an embedded NUL byte. In a token,
`fc:<offset>:r<regex>` starts matching exactly at `offset`; use `fc:*:r<regex>`
to search any position in the file.

> **Example:** Match the complete Amiga path `s/startup-sequence`
>
> ```bash
> as search file disk.adf --file-name-regex="^s/startup-sequence$"
> ```

> **Example:** Find a `.library` file with a one- to three-digit version number
> in its contents
>
> ```bash
> as search file disk.adf --file-name-regex="\.library$" --file-content-regex="Version [0-9]{1,3}"
> ```

> **Example:** Find an exact filename with a token regex
>
> ```bash
> as search token disk.adf "fn:r:^icon\.library$"
> ```

> **Example:** Search all file content for either `LoadWB` or `Execute`
>
> ```bash
> as search token disk.adf "fc:*:r:(LoadWB|Execute)"
> ```

<a id="block-type"></a>

### Block type (`--type=X` / `block_type_letter`)

| Letter | Block type                     |
| -----: | :----------------------------- |
|    `b` | Boot Block                     |
|    `R` | Root Block                     |
|    `B` | Block Allocation Map           |
|    `G` | Block Allocation Map Extension |
|    `d` | Data Block                     |
|    `F` | File Header                    |
|    `E` | File Extension                 |
|    `D` | Directory Header               |
|    `C` | Directory Cache                |
|    `H` | Hard Link (directory)          |
|    `h` | Hard Link (file)               |
|    `S` | Soft Link                      |

## Explanations

### Sectors considered bad

- Greaseweazle bad sector marker (filled with `-=[BAD SECTOR]=-`)
- AmigaDOS blocks with bad CRC
- Wrong DMS decoded sectors (filled with `DMS!!ERRDMS!!ERR`)
- Wrong MFM decoded sectors (starting with `UUU]`)

## Backups

By default, ADF Surgeon creates a backup of the original file before making any modifications (and only when there are some modifications). The backup follows this naming scheme `filename__X.adf`, where `X` is incremented with each backup (lower number means earlier backup, first backup will have `1`):

**Original file**: `disk.adf`  
**Backup file**: `disk__1.adf`

### Alternative Save Options

You can modify this default behavior using several command-line flags:

#### 1. Disable Backup Creation

```bash
as <command> <arguments> --no-backup
```

```bash
as <command> <arguments> -nb
```

> **⚠️ WARNING**: This overwrites the original ADF file directly with no backup protection!

#### 2. Save to Different Output File

```bash
as <command> <arguments> --out=newfile.adf
```

```bash
as <command> <arguments> -o=newfile.adf
```

This saves the modified version to a user defined file while leaving the original untouched.

#### 3. Test Mode (No Saving)

```bash
as <command> <arguments> --test-run
```

```bash
as <command> <arguments> -t
```

This performs all operations in memory only - no files are modified or created on disk. Perfect for testing commands safely.

## Example Usage

```bash
# Default: Creates disk__.adf backup, modifies disk.adf
as image format disk.adf --fs=ffs

# No backup: Directly modifies disk.adf (dangerous!)
as image format disk.adf --fs=ffs --no-backup

# Save to new file: Original disk.adf untouched, creates formatted_disk.adf
as image format disk.adf --fs=ffs --out=formatted_disk.adf

# Test mode: No files created or modified
as image format disk.adf --fs=ffs --test-run
```

## Global switches

| Switch                                      | Explanation                                                                 |
| :------------------------------------------ | :-------------------------------------------------------------------------- |
| `--help`, `-h`                              | show command descriptions                                                   |
| `--help2`, `-h2`                            | show command parameters                                                     |
| `--test-run`, `--dry-run`, `-t`             | do not save anything to disk; all changes are made in memory only           |
| `--color=[auto\|no\|force]`                 | colorize output; default: `auto`                                            |
| `--quiet`, `-q`                             | do not write to standard output                                             |
| `--verbose`, `-v`                           | display additional information for supported commands                       |
| `--debug`                                   | display debug information, including examined sector details                |
| `--search-debug`                            | display search diagnostics, including processed files                       |
| `--archive-debug`                           | display 7-Zip and archive-plugin loading diagnostics                        |
| `--no-archive-plugins`                      | disable external 7-Zip archive-format plugins                               |
| `--list-libs`                               | list optional external DLLs and 7-Zip formats                               |
| `--list-db`                                 | list available ABR, TOSEC, and ADF-W database entries                       |
| `--raw`, `-r`                               | output raw values on separate lines, useful for further processing          |
| `--raw2`, `-r2`                             | output raw values separated by commas, useful for further processing        |
| `--stats`, `-s`                             | display processing-time and count statistics                                |
| `--no-backup`, `-nb`                        | do not create a backup before overwriting the ADF                           |
| `--out=<adf>`, `-o=`                        | save output to the specified file instead of creating a backup              |
| `--bam=<sector>`                            | assume the Block Allocation Map is at the given sector                      |
| `--pl=[amigapl\|xjp\|mazovia\|latin2\|biw]` | convert Polish characters for display or export using the selected encoding |
| `--save-log`                                | save output to `as.log` and diagnostics to `as.err`                         |
| `--utf8=[auto\|no\|force]`                  | control UTF-8 output and icons; default: `auto`                             |

See [Raw output](COMMANDS-TABLE.md#raw-output) for command modes that produce raw values.

With color enabled, help output highlights command names in blue and switch names
and their values in magenta (for example, `--amiga-path-regex=<regex>`).
Positional placeholders (such as `<adf>` and `[amiga_path]`), positional parameter
names in `Params`, and positional argument values in `Examples` are yellow. This also applies
to `--help2` parameter lists. Explanatory text keeps its normal color.
`--color=no` disables these highlights; `--color=auto` omits them when output is redirected.

## Configuration file (`as.cfg`)

If you use some global switches all the time, you can put them into `as.cfg` file - one switch per line, like :

```ini
--color=force
--utf8=force
--no-backup
--save-log
--stats
```

This way you don't have to repeat them in command-line every time. They will be loaded from config file and used.

## Examples

### Example 1: Copy Sectors Between Two ADF Files

```bash
as sector copy source.adf dest.adf 0-79
```

This will copy sectors 0 through 79 from `source.adf` to `dest.adf`.

### Example 2: Extract a File from ADF

```bash
as fs extract game.adf gamesave.sav savefile.sav
```

This command extracts `gamesave.sav` from the ADF file and saves it as `savefile.sav`.

## Author & License

ADF Surgeon was written by [**ZeeWolf**](mailto:zeewolf16@gmail.com) of the [Polish Amiga Floppy Preservation Group](https://www.pafpg.pl), with coding assistance by various AI tools.
ADF Surgeon code is distributed under the **MIT License**. Third-party code, optional runtime libraries, plug-ins, and databases retain their own terms; see [LICENSE.md](../LICENSE.md) and [THIRD-PARTY-LICENSES.md](../THIRD-PARTY-LICENSES.md) before redistributing a release.

See [CHANGELOG.md](CHANGELOG.md) for release history.

## Future Plans

- Track and fix remaining bugs found
- Implement more features and commands - like HDF support
- Improve documentation and examples

> ℹ️ Check out our github page for more exciting tools useful for every Amiga enthusiast/archivist: [https://www.github.com/PAFPG](https://www.github.com/PAFPG)

## Support

For support, suggestions, or bug reports please visit our [GitHub page](https://www.github.com/PAFPG/adf-surgeon).
Don't hesitate to visit our website at [https://www.pafpg.pl](https://www.pafpg.pl).
