The input columns count disk images per invocation (or per wildcard match), not
output images. Other supported image formats can be used where the command
supports them. `No ADF` means a mode accepts no input image; it may still require
a local file, archive, or directory. `Writes ADF?` includes creating an output
image and optional write modes. `Sector Range?` means an explicit sector list or
range is accepted, not merely that sectors can be displayed. `Wildcard filename`
refers to the host-side image/input path, not paths inside an image.

`dev db-add`, `dev name-hash`, and `dev wipe-by-header-key` are available only in dev builds.
`db-add` writes the file-identification database, not the source ADF.
Commands marked as not writing an ADF can still write extracted files, previews,
or caches; `identify --rename` can rename the source image on the host.

Raw sector operations use the canonical `sector <operation>` form. The former
ungrouped sector spellings are unsupported and are not aliases.
Image-level operations use the canonical `image <operation>` form. The former
`create`, `make-adf`, `format`, `label`, and `disk-time` spellings are
unsupported and are not aliases.
Block operations use the canonical `block <operation>` form, recovery uses
`recover files` and `recover orphans`, and cleanup uses `clean deleted` and
`clean orphans`. Their former top-level spellings are unsupported and are not
aliases.
Format inspection uses `show <operation>` for `8svx`, `font`, `icon`,
`system-configuration`, and `version`. Developer-only commands use
`dev db-add`, `dev name-hash`, and `dev wipe-by-header-key`; their former
top-level spellings are unsupported and are not aliases.

| Command                     | No ADF | 1 ADF | 2 ADFs | Writes ADF? | Sector Range? | Wildcard filename |
| --------------------------- | ------ | ----- | ------ | ----------- | ------------- | ----------------- |
| **show 8svx**               | ✅      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **archive**                 | ✅      | ✅     | ❌      | ✅           | ❌             | ✅                 |
| **fs bam**                  | ❌      | ✅     | ❌      | ✅           | ✅             | ✅                 |
| **fs copy-dates**           | ❌      | ❌     | ✅      | ✅           | ❌             | ❌                 |
| **fs comment**              | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **fs compare**              | ❌      | ❌     | ✅      | ❌           | ❌             | ❌                 |
| **sector compare**          | ❌      | ✅     | ✅      | ❌           | ✅             | ✅                 |
| **sector convert-position** | ✅      | ❌     | ❌      | ❌           | ❌             | ❌                 |
| **sector copy**             | ❌      | ❌     | ✅      | ✅           | ✅             | ❌                 |
| **image create**            | ✅      | ❌     | ❌      | ✅           | ❌             | ❌                 |
| **image create --from-dir** | ✅      | ❌     | ❌      | ✅           | ❌             | ❌                 |
| **fs date**                 | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **dev db-add**              | ❌      | ✅     | ❌      | ❌           | ❌             | ❌                 |
| **fs delete**               | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **fs dir**                  | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **image date**              | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **fs info**                 | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **sector export**           | ❌      | ✅     | ❌      | ❌           | ✅             | ✅                 |
| **fs extract-all**          | ❌      | ✅     | ❌      | ❌           | ❌             | ❌                 |
| **fs extract**              | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **recover orphans**         | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **sector fill**             | ❌      | ✅     | ❌      | ✅           | ✅             | ❌                 |
| **sector duplicates**       | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **block references**        | ❌      | ✅     | ❌      | ❌           | ✅             | ✅                 |
| **fingerprint**             | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **show font**               | ✅      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **sector restore-bad**      | ❌      | ❌     | ✅      | ✅           | ❌             | ❌                 |
| **block checksum-recalculate** | ❌      | ✅     | ❌      | ✅           | ✅             | ✅                 |
| **fs normalize-dates**      | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **fs repair-saddam**        | ❌      | ✅     | ❌      | ✅           | ❌             | ✅                 |
| **image format**            | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **dev name-hash**           | ✅      | ❌     | ❌      | ❌           | ❌             | ❌                 |
| **fs hash-chain**           | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **sector dump**             | ❌      | ✅     | ❌      | ❌           | ✅             | ✅                 |
| **show icon**               | ✅      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **identify**                | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **sector import**           | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **fs import**               | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **block install-bb**        | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **show keymap**             | ✅      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **image label**             | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **sector list-bad**         | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **block list**             | ❌      | ✅     | ❌      | ❌           | ✅             | ✅                 |
| **fs mkdir**                | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **sector patch**            | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **fs protect**              | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **fs rename**               | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **fs replace**              | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **report**                  | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **fs repair**               | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **recover files**           | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **search**                  | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **sector wipe-matching**    | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **block show**              | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **show system-configuration** | ✅    | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **fs type**                 | ❌      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **fs undelete**             | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **show version**            | ✅      | ✅     | ❌      | ❌           | ❌             | ✅                 |
| **sector wipe**             | ❌      | ✅     | ❌      | ✅           | ✅             | ❌                 |
| **dev wipe-by-header-key**  | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **clean deleted**           | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |
| **clean orphans**           | ❌      | ✅     | ❌      | ✅           | ❌             | ❌                 |

## Raw output

`--raw` (`-r`) emits one value per line. `--raw2` (`-r2`) emits comma-separated
values for list modes. The following command modes provide data-only output:

| Command                   | Mode                           | Raw values                                   |
| ------------------------- | ------------------------------ | -------------------------------------------- |
| `sector compare`          | `adf`, `adf-to-adf`, `--brief` | Differing sector numbers                     |
| `sector convert-position` | any conversion                 | Converted positions                          |
| `sector duplicates`       | `sectors`, `tracks`            | Duplicate sector numbers or tracks           |
| `block references`        |                                | Sectors that reference the requested sectors |
| `fingerprint`             | `disk`                         | Requested checksum values                    |
| `sector restore-bad`      |                                | Repaired sector numbers                      |
| `block checksum-recalculate` |                             | Sector numbers with recalculated checksums   |
| `dev name-hash`           | dev builds                     | Directory-entry hash value                   |
| `sector list-bad`         |                                | Bad sector numbers or tracks (`--tracks`)    |
| `block list`              |                                | Displayed sector numbers                     |
| `search`                  | `token`                        | Matching sector numbers                      |
| `sector wipe-matching`    |                                | Wiped sector numbers                         |
