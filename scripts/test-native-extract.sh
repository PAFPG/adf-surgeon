#!/bin/sh
set -eu
export LC_ALL=C TZ=UTC TEST_MODE=1
as=$(realpath "$1")
work=$(dirname "$as")/extract-smoke-$$
mkdir "$work"
trap 'chmod -R u+w "$work"; rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
fail() { if "$@" >/dev/null 2>&1; then echo "unexpected success: $*" >&2; exit 1; fi; }

ofs=$work/ofs.adf
ffs=$work/ffs.adf
zstd -dc tests_commands/_shared/pub1.adf.zst > "$ofs"
zstd -dc tests_commands/_shared/pub-ffs.adf.zst > "$ffs"
zstd -dc tests_commands/dir/dos7-lfn.adf.zst > "$work/long.adf"
sha256sum "$ofs" "$ffs" "$work/long.adf" > "$work/inputs"
golden='tests_commands/extract-file/tests/fs extract pub1.adf docs_X1changes.txt result.dat.dat'

"$as" fs extract "$ofs" docs/changes.txt "$work/single/nested/file"
cmp "$golden" "$work/single/nested/file"
(cd "$work" && "$as" fs extract "$ofs" docs/changes.txt --use-seq)
cmp "$golden" "$work/changes.txt"
"$as" fs extract "$ofs" ignored "$work/header" --file-header=900
cmp "$golden" "$work/header"
"$as" fs extract "$ofs" ignored "$work/fragment" --use-seq --start-data-block=902
dd if="$golden" bs=488 skip=1 status=none | cmp - "$work/fragment"
fail "$as" fs extract "$ofs" ignored "$work/bad" --file-header=invalid
fail "$as" fs extract "$ffs" readme.txt "$work/bad" --use-seq
test ! -e "$work/bad"

# A file without data blocks still produces a new zero-length regular file.
cp "$ofs" "$work/empty.adf"
for offset in 8 16 308 324; do
    dd if=/dev/zero of="$work/empty.adf" bs=1 count=4 seek=$((910*512+offset)) conv=notrunc status=none
done
"$as" fs extract "$work/empty.adf" docs/readme.txt "$work/empty-file"
test -f "$work/empty-file"
test ! -s "$work/empty-file"

"$as" fs extract-all "$ofs" "$work/tree"
cmp "$golden" "$work/tree/docs/changes.txt"
test "$(find "$work/tree" -type f | wc -l)" -eq 23
test "$(find "$work/tree" -type d | wc -l)" -eq 8
test "$(stat -c %Y "$work/tree/docs/readme.txt")" -eq "$(date -d '2026-10-22 11:44:22 UTC' +%s)"
"$as" fs extract-all "$ffs"
dd if="$ffs" bs=1 skip=$((934*512)) count=5000 status=none | cmp - "$work/ffs/data/unique.bin"
"$as" fs extract-all "$work/long.adf"
test -f "$work/long/123456789012345678901234567890abcdefghijklmnopqrstuvwxyz.lha"

"$as" fs extract "$ofs" docs/changes.txt "$work/dry/file" --test-run
"$as" fs extract-all "$ofs" "$work/dry/tree" --test-run
test ! -e "$work/dry"
printf keep > "$work/keep"
fail "$as" fs extract "$ofs" docs/readme.txt "$work/keep"
fail "$as" fs extract-all "$ofs" "$work/tree"
ln -s "$work/keep" "$work/link"
ln -s "$work" "$work/linked-dir"
fail "$as" fs extract "$ofs" docs/readme.txt "$work/link"
fail "$as" fs extract "$ofs" docs/readme.txt "$work/linked-dir/wrong"
fail "$as" fs extract-all "$ofs" "$work/linked-dir/wrong"
fail "$as" fs extract "$ofs" docs/readme.txt "$work/tree/../wrong"
test ! -e "$work/wrong"
test "$(cat "$work/keep")" = keep

# Change an on-disk BCPL name in a copy; unsafe or duplicate components must
# fail before creating even the output root.
for name in ../bad /bad 'bad\name' changes.txt; do
    cp "$ofs" "$work/name.adf"
    { printf "\\$(printf '%03o' "${#name}")"; printf %s "$name"; } |
        dd of="$work/name.adf" bs=1 seek=$((910*512+432)) conv=notrunc status=none
    fail "$as" fs extract-all "$work/name.adf" "$work/rejected"
    test ! -e "$work/rejected"
done
sha256sum -c "$work/inputs" >/dev/null
