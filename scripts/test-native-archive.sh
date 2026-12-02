#!/bin/sh
set -eu
export LC_ALL=C TEST_MODE=1
as=$(realpath "$1")
fixtures=$(realpath tests_commands/_shared)
work=$(dirname "$as")/archive-$$
mkdir "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
cd "$work"
must_fail() { if "$@" >log 2>&1; then echo "Unexpected success: $*" >&2; exit 1; fi; }

"$as" archive show "$fixtures/pub1.dms" >log
grep -q 'Compression mode.*HEAVY2' log
"$as" archive list "$fixtures/pub1.dms" >log
grep -Fq 'docs/readme.txt' log
"$as" archive extract "$fixtures/pub1.dms" --out=disk.adf
zstd -dc "$fixtures/pub1.adf.zst" >expected.adf
cmp expected.adf disk.adf
must_fail "$as" archive extract "$fixtures/pub1.dms" --out=disk.adf
cmp expected.adf disk.adf

# The public unit test's PP20 literal-only stream expands to a single A.
printf 'PP20\011\012\013\013\004\020\000\000\001\000' >letter.pp
"$as" archive extract letter.pp --out=unpacked --test-run
test ! -e unpacked
"$as" archive extract letter.pp --out=unpacked
printf A >expected
cmp expected unpacked
must_fail "$as" archive extract letter.pp
ln -s unpacked link
must_fail "$as" archive extract letter.pp --out=link
ln -s . alias
must_fail "$as" archive extract letter.pp --out=alias/unwanted
test ! -e unwanted

# Original two-member stored LZX: 'one' contains A, '../two' contains B.
perl -e 'print "LZX", "\0" x 7, pack("H*", join "", @ARGV)' \
    000001000000010000000a00000000000000000000008b9ed9d3e25c0a39036f6e6541 \
    000001000000010000000a000000000000000000000031cfd04a5bd7d95e062e2e2f74776f42 >pair.lzx
"$as" archive show pair.lzx >log
grep -Eq 'Archive headers *: 2' log
"$as" archive extract pair.lzx one --out=first
cmp expected first
cp pair.lzx damaged.lzx
printf Z | dd of=damaged.lzx bs=1 seek=44 conv=notrunc status=none
must_fail "$as" archive extract damaged.lzx one --out=damaged-output
test ! -e damaged-output
must_fail "$as" archive extract pair.lzx --out=ambiguous
must_fail "$as" archive extract pair.lzx ../two --out=rejected
test ! -e ambiguous && test ! -e rejected

printf 'PP20\011\012\013\013\000\000\001\000' >truncated.pp
must_fail "$as" archive list truncated.pp
head -c 512 disk.adf >truncated.adf
must_fail "$as" archive list truncated.adf
for ext in ipf 7z lha; do
    printf unsupported >unknown."$ext"
    must_fail "$as" archive extract unknown."$ext" --out=unsupported
    grep -Fq 'Unsupported archive format' log
done
test ! -e unsupported
printf '%s\n' 'Native archive smoke passed.'
