#!/bin/sh
set -eu
export LC_ALL=C TEST_MODE=1
as=$(realpath "$1")
fixtures=$(realpath tests_commands)
work=$(dirname "$as")/formats-$$
mkdir "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
cd "$work"

must_fail() { if "$@" >result 2>&1; then echo "Unexpected success: $*" >&2; exit 1; fi; }
zstd -dc "$fixtures/_shared/pub1.adf.zst" > pub1.adf
"$as" show version "$fixtures/version/version-string" > result
grep -Fq '$VER: TestTool | version 1.2' result
"$as" show version pub1.adf 'libs/*.library' > result
grep -Fq '$VER: test.library | version 1.2' result
grep -Fq '$VER: other.library | version 40.7' result
must_fail "$as" show version pub1.adf 'missing/*.library'
must_fail "$as" show version "$fixtures/version/version-string" --devices
must_fail "$as" show version "$fixtures/_shared/pub1.dms" 'libs/*.library'

"$as" show system-configuration "$fixtures/system-configuration/system-configuration-tank" --wb13 --verbose > result
grep -Fq 'AmigaDOS colors (Workbench 1.3)' result
grep -Fq 'Pointer Settings' result
"$as" show system-configuration pub1.adf --save-as-ppm --test-run
test ! -e pub1_pointer.ppm
"$as" show system-configuration pub1.adf --save-as-ppm
printf 'P6\n16 16\n255\n' > header
cmp -n "$(wc -c < header)" header pub1_pointer.ppm
test "$(wc -c < pub1_pointer.ppm)" -eq 781
printf sentinel > pub1_pointer.ppm
must_fail "$as" show system-configuration pub1.adf --save-as-ppm
test "$(cat pub1_pointer.ppm)" = sentinel

# Small original examples: no Workbench disks or third-party fonts/keymaps/icons.
# A two-pixel, single-plane DiskObject with a black and a grey WB2.0 pixel.
{ printf '\343\020\000\001'; head -c 74 /dev/zero; printf '\000\000\000\000\000\002\000\001\000\001\000\000\000\001\001\000\000\000\000\000\200\000'; } > pair.info
"$as" show icon pair.info --save-as-ppm --wb20
printf 'P6\n2 1\n255\n\000\000\000\252\252\252' > expected
cmp expected pair_image1.ppm
must_fail "$as" show icon pair.info --save-as-ppm
cmp expected pair_image1.ppm

# Single-glyph TextFont: A has one two-pixel row (lit, unlit).
{ head -c 110 /dev/zero; printf '\000\001\000\000\000\002'; head -c 6 /dev/zero;
  printf 'AA\000\000\000\156\000\001\000\000\000\157'; head -c 8 /dev/zero;
  printf '\200\000\000\000\002\000\000\000\000'; } > miniature
"$as" show font miniature A --save-as-pbm
printf 'P4\n2 1\n\100' > expected
cmp expected miniature_1.pbm
must_fail "$as" show font miniature A --inverse --save-as-pbm
cmp expected miniature_1.pbm

# Amiga HUNK keymap. The high/low halves share tables: types at 48,
# mappings at 112, caps/repeat at 368. All words fit in the low 16 bits.
words() { for n do printf "\\000\\000\\$(printf '%03o' "$((n / 256))")\\$(printf '%03o' "$((n % 256))")"; done; }
{
    words 1011 0 1 0 0 94 1002 94  # HUNK_HEADER, HUNK_DATA (376 bytes)
    head -c 10 /dev/zero
    words 46 48 112 368 368 48 112 368 368
    head -c 194 /dev/zero; words 97; head -c 132 /dev/zero  # map key 0x20 to 'a'
    words 1004 9 0 10 14 18 22 26 30 34 38 42 0 1010  # RELOC32, END
} > one.keymap
"$as" show keymap one.keymap > result
grep -Eq '^0x20[[:space:]]*\|[[:space:]]*A[[:space:]]*\|[[:space:]]*a[[:space:]]*$' result
must_fail "$as" show keymap "$fixtures/version/version-string"
printf '%s\n' 'Native format inspectors passed.'
