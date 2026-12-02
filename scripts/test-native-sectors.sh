#!/bin/sh
set -eu
as=${1:-build/native/as}
export LC_ALL=C TEST_MODE=1
work=$(dirname -- "$as")/sector-smoke-$$
umask 077
mkdir "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM

must_fail() { if "$@" >/dev/null 2>&1; then echo "Unexpected success: $*" >&2; exit 1; fi; }
expect_count() { expected=$1; shift; rc=0; "$@" || rc=$?; test "$rc" -eq "$expected"; }

# Use the last sector to exercise both geometries, including HD sectors above 1759.
for sectors in 1760 3520; do
    dir="$work/$sectors"
    mkdir "$dir"
    src="$dir/source.adf"
    last=$((sectors - 1))
    truncate -s $((sectors * 512)) "$src"
    printf 'sector import data' > "$dir/input.bin"
    sha256sum "$src" "$dir/input.bin" > "$dir/inputs.sha256"
    "$as" sector import "$src" "$dir/input.bin" "$last" "--out=$dir/import.adf"
    cp "$src" "$dir/expected"
    dd if="$dir/input.bin" of="$dir/expected" bs=512 seek="$last" conv=notrunc status=none
    cmp "$dir/expected" "$dir/import.adf"
    "$as" sector copy "$dir/import.adf" "$src" "$last" "--out=$dir/copy.adf"
    cmp "$dir/expected" "$dir/copy.adf"
    "$as" sector fill string "$src" "$last" B "--out=$dir/fill.adf"
    "$as" sector patch hex "$dir/fill.adf" "$last" 510 CAFE "--out=$dir/patch.adf"
    "$as" sector export "$dir/patch.adf" "$dir/out.bin" "$last"
    dd if=/dev/zero bs=510 count=1 status=none | tr '\000' B > "$dir/expected-sector"
    printf '\312\376' >> "$dir/expected-sector"
    cmp "$dir/expected-sector" "$dir/out.bin"
    "$as" sector wipe "$dir/patch.adf" "$last" "--out=$dir/wipe.adf"
    cmp "$src" "$dir/wipe.adf"
    expect_count 1 "$as" sector wipe-matching hex "$dir/patch.adf" CAFE "--out=$dir/match.adf"
    cmp "$src" "$dir/match.adf"
    cp "$dir/patch.adf" "$dir/match-in-place.adf"
    expect_count 1 "$as" sector wipe-matching hex "$dir/match-in-place.adf" CAFE
    cmp "$src" "$dir/match-in-place.adf"
    cmp "$dir/patch.adf" "$dir/match-in-place__1.adf"
    expect_count 0 "$as" sector wipe-matching hex "$src" CAFE "--out=$dir/no-match.adf"
    expect_count 0 "$as" sector wipe-matching hex "$src" CAFE
    test ! -e "$dir/no-match.adf"
    test ! -e "$dir/source__1.adf"

    must_fail "$as" sector patch byte "$src" 2 0 42 "--out=$src"
    must_fail "$as" sector fill string "$src" 5 overwrite "--out=$dir/copy.adf"
    cmp "$dir/expected" "$dir/copy.adf"
    must_fail "$as" sector export "$src" "$dir/out.bin" 0
    cmp "$dir/expected-sector" "$dir/out.bin"
    must_fail "$as" sector export "$src" "$src" 0
    ln -s input.bin "$dir/symlink.bin"
    must_fail "$as" sector export "$src" "$dir/symlink.bin" 0
    must_fail "$as" sector wipe "$src" 5 --update-bam "--out=$dir/invalid.adf"
    "$as" sector patch byte "$src" 2 0 42 --dry-run
    "$as" sector patch byte "$src" 2 0 42 --dry-run "--out=$dir/dry.adf"
    "$as" sector export "$src" "$dir/dry.bin" 0 --dry-run
    test ! -e "$dir/dry.adf" && test ! -e "$dir/dry.bin" || exit 1
    must_fail "$as" sector fill string "$src" 5 '' "--out=$dir/invalid.adf"
    must_fail "$as" sector wipe-matching hex "$src" '?' "--out=$dir/invalid.adf"
    test ! -e "$dir/invalid.adf"
    sha256sum --status -c "$dir/inputs.sha256"
done

src="$work/1760/source.adf"
for count in 255 256; do
    "$as" sector fill string "$src" "2-$((count + 1))" X "--out=$work/count-$count.adf" >/dev/null
    expect_count 255 "$as" sector wipe-matching string "$work/count-$count.adf" X --starts-with --test-run >/dev/null
done
expect_count 41 "$as" sector wipe-matching string "$work/count-256.adf" X --starts-with "--out=$src" >/dev/null 2>&1

must_fail "$as" sector copy "$work/3520/source.adf" "$work/1760/source.adf" 3000 "--out=$work/oversized.adf"
test ! -e "$work/oversized.adf"
good="$work/3520/import.adf"
cp "$good" "$work/bad.adf"
# UUU] marks a sector from a failed MFM decode.
printf 'UUU]' | dd of="$work/bad.adf" bs=512 seek=3519 conv=notrunc status=none
sha256sum "$work/bad.adf" "$good" > "$work/restore.sha256"
expect_count 1 "$as" sector restore-bad "$good" "$work/bad.adf" "--out=$work/restored.adf"
cmp "$good" "$work/restored.adf"
sha256sum --status -c "$work/restore.sha256"
printf '%s\n' 'Native sector commands passed.'
