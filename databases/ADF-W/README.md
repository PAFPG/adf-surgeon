# ADF-W database

ADF-W database files and `../adfw.cache` are not bundled with ADF Surgeon.

Users who have a database they are legally entitled to use may place its `.db` files here. ADF Surgeon then creates a local cache from those sources for ADF-W identification.

Expected files:
- `*.db`

Download source:
- https://ftp2.grandis.nu/turran/FTP/Non%20Amiga/Tools%20for%20Amiga/ADF-Workshop/
- https://ftp2.grandis.nu/turran/FTP/~Uploads/Crashdisk/ (0Dayz)
- https://eab.abime.net/showthread.php?t=71922 (EAB Thread)

Huge thanks to the ADF-Workshop author (Crashdisk/TOSEC) for his tremendous effort in providing a public database of Amiga ADF files.

When this directory contains no `*.db` files, the application uses the existing cache without source-manifest revalidation.