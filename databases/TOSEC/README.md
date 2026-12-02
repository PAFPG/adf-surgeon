# TOSEC database

`../tosec.cache` is a lookup cache that ADF Surgeon generates from the DAT files placed in this directory (`identify <image> --rebuild-cache` refreshes it). The DAT files themselves are not bundled with ADF Surgeon.

Place TOSEC DAT files in this directory.

It will allow `--id` to identify restored backups and properly name your ADF files

Expected files:
- `*.dat` (the importer keeps only Commodore Amiga entries with `.adf` or `.ipf` ROM names; other platforms and formats are ignored)

Download source:
- https://www.tosecdev.org/
- https://www.tosecdev.org/downloads/category/22-datfiles

Huge thanks to the TOSEC team for their tremendous effort in providing a public database of Amiga ADF checksums and metadata.