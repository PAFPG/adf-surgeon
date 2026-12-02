#!/bin/sh
set -eu
as=$1
export LC_ALL=C TEST_MODE=1
# Keep disposable images alongside the binary, never next to the fixtures.
work=$(dirname -- "$as")/smoke-$$
mkdir "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM

must_fail() { if "$@" >/dev/null 2>&1; then echo "Unexpected success: $*" >&2; exit 1; fi; }
contains() { grep -Eiq -- "$1" "$2" || { echo "Missing '$1' in $2" >&2; exit 1; }; }

"$as" --help > "$work/help"
# The two image create forms share a command name; dev operations are not registered by default.
printf '%s\n' archive 'block checksum-recalculate' 'block install-bb' 'block list' 'block references' \
    'block show' 'clean deleted' 'clean orphans' fingerprint 'fs bam' 'fs comment' 'fs compare' \
    'fs copy-dates' 'fs date' 'fs delete' 'fs dir' 'fs extract' 'fs extract-all' 'fs hash-chain' \
    'fs import' 'fs info' 'fs mkdir' 'fs normalize-dates' 'fs protect' 'fs rename' 'fs repair' \
    'fs repair-saddam' 'fs replace' 'fs type' 'fs undelete' identify 'image create' 'image date' \
    'image format' 'image label' 'recover files' 'recover orphans' report search 'sector compare' \
    'sector convert-position' 'sector copy' 'sector dump' 'sector duplicates' 'sector export' \
    'sector fill' 'sector import' 'sector list-bad' 'sector patch' 'sector restore-bad' 'sector wipe' \
    'sector wipe-matching' 'show 8svx' 'show font' 'show icon' 'show keymap' \
    'show system-configuration' 'show version' > "$work/expected"
# In shared --help, commands precede Switches and aliases follow a comma (e.g. "fs dir, dir").
command_names() {
    awk '/^Available commands/ { commands=1; next } /^Switches:/ { exit }
         commands && /^  / { sub(/^  /, ""); sub(/[[:space:]]+- .*/, ""); sub(/,.*/, ""); print }' "$1" | sort
}
command_names "$work/help" > "$work/commands"
diff -u "$work/expected" "$work/commands"
"$as" show 8svx --help > "$work/audio-help" 2>&1
contains '8svx-path' "$work/audio-help"
must_fail grep -Ei -- '--(devices?|playback-rate|no-play|winmm|wasapi|amp)([^[:alnum:]-]|$)' "$work/help" "$work/audio-help"

command -v zstd >/dev/null || { echo 'make smoke needs zstd to unpack its public fixtures.' >&2; exit 1; }
fixture="$work/pub1.adf"
bad="$work/pub-bad.adf"
lfn="$work/dos7-lfn.adf"
zstd -dc tests_commands/_shared/pub1.adf.zst > "$fixture"
zstd -dc tests_commands/_shared/pub-bad.adf.zst > "$bad"
zstd -dc tests_commands/dir/dos7-lfn.adf.zst > "$lfn"
sha256sum "$fixture" "$bad" "$lfn" > "$work/inputs.sha256"

"$as" image create "$work/blank.adf"
test "$(wc -c < "$work/blank.adf")" -eq 901120
"$as" image create "$work/hd.adf" --hd
test "$(wc -c < "$work/hd.adf")" -eq 1802240
sha256sum "$work/blank.adf" "$work/hd.adf" >> "$work/inputs.sha256"
"$as" image format "$work/hd.adf" "--out=$work/hd-ofs.adf"
test "$(od -An -tx1 -N4 "$work/hd-ofs.adf" | tr -d ' ')" = 444f5300
test "$("$as" image label "$work/hd-ofs.adf")" = Empty
"$as" image format "$work/blank.adf" --fs=ffs --bootable "--out=$work/formatted.adf"
test "$(od -An -tx1 -N4 "$work/formatted.adf" | tr -d ' ')" = 444f5301
sha256sum "$work/formatted.adf" >> "$work/inputs.sha256"
test "$("$as" fs dir "$work/formatted.adf")" = 'Directory empty.'
"$as" fs dir "$lfn" > "$work/listing"
grep -Fxq '123456789012345678901234567890abcdefghijklmnopqrstuvwxyz.lha' "$work/listing"
test "$("$as" image label "$work/formatted.adf")" = Empty
"$as" image label "$work/formatted.adf" 'Linux smoke' "--out=$work/labeled.adf"
test "$("$as" image label "$work/labeled.adf")" = 'Linux smoke'
test "$("$as" image label "$work/formatted.adf")" = Empty

test "$("$as" sector convert-position sector 1234 all --raw)" = 'T56.0;631808;9a400'
"$as" sector dump "$fixture" 0 > "$work/result"
contains '44 4f 53 00' "$work/result"
"$as" sector list-bad "$fixture" > "$work/result"
contains 'no bad sectors' "$work/result"
status=0
"$as" sector list-bad "$bad" > "$work/result" || status=$?
test "$status" -eq 3
for sector in 900 1296 1297; do contains "sector[[:space:]]+$sector:" "$work/result"; done
"$as" block list "$fixture" 880-881 > "$work/result"
contains '880.*Rootblock' "$work/result"
contains '881.*Block Allocation Map' "$work/result"
"$as" block references "$fixture" 881 > "$work/result"
contains '880.*bm_pages\[0\].*881' "$work/result"
"$as" fs info "$fixture" docs/readme.txt > "$work/result"
contains 'docs/readme\.txt' "$work/result"
contains 'sector[^0-9]*910' "$work/result"
"$as" fs type "$fixture" docs/readme.txt > "$work/result"
contains '^Virus protection is not included in this sample disk\.' "$work/result"
contains '^Second line\.' "$work/result"
"$as" report "$fixture" > "$work/result"
contains 'label.*PUB1' "$work/result"
contains '1760' "$work/result"

"$as" block show "$fixture" 880 > "$work/result"
contains 'Block Type.*Rootblock' "$work/result"
contains 'Disk Name.*PUB1' "$work/result"
must_fail "$as" block show "$fixture" 1760
"$as" fs hash-chain "$fixture" > "$work/result"
grep -Fxq '880 [RootBlock][8] -> 882 [Dir: c][34] -> 883 [File: Dir]' "$work/result"
test "$("$as" fingerprint disk "$fixture" --md5 --raw)" = "$(md5sum "$fixture" | cut -d' ' -f1)"
test "$("$as" fingerprint disk "$work/hd.adf" --sha1 --raw)" = "$(sha1sum "$work/hd.adf" | cut -d' ' -f1)"
"$as" fingerprint tracks "$work/hd.adf" > "$work/result"
test "$(grep -Ec '^Track T[0-9]+\.[01]:' "$work/result")" -eq 160
hd_track_md5=$(dd if="$work/hd.adf" bs=11264 count=1 2>/dev/null | md5sum | cut -d' ' -f1)
contains "^Track T0\.0:.*$hd_track_md5" "$work/result"

second="$work/pub2.adf"
zstd -dc tests_commands/_shared/pub2.adf.zst > "$second"
sha256sum "$second" >> "$work/inputs.sha256"
"$as" fs compare "$fixture" "$second" --only-diff > "$work/result"
contains '^docs/changes\.txt[[:space:]]+\|[[:space:]]+2010[[:space:]]+\|[[:space:]]+-+[[:space:]]*$' "$work/result"
contains '^docs/newfile\.txt[[:space:]]+\|[[:space:]]+-+[[:space:]]+\|[[:space:]]+32[[:space:]]*$' "$work/result"
must_fail grep -F 'docs/readme.txt' "$work/result"

"$as" sector compare adf-to-adf "$fixture" "$fixture" --brief > "$work/result" 2>&1
contains 'all sectors are identical' "$work/result"
status=0
"$as" sector compare adf "$fixture" 0 880 --brief > "$work/result" 2>&1 || status=$?
test "$status" -eq 1
contains 'not identical' "$work/result"
must_fail "$as" sector compare adf-to-adf "$fixture"
must_fail "$as" sector compare adf-to-adf "$work/hd.adf" "$fixture" 1760
# A POSIX shell must not interpret 256 differing sectors as success (256 mod 256).
cp "$work/blank.adf" "$work/changed.adf"
dd if=/dev/zero bs=512 count=256 2>/dev/null | tr '\000' '\001' | dd of="$work/changed.adf" conv=notrunc 2>/dev/null
status=0
"$as" sector compare adf-to-adf "$work/blank.adf" "$work/changed.adf" --brief > "$work/result" 2>&1 || status=$?
test "$status" -eq 255
contains '256 different sectors' "$work/result"

ffs="$work/pub-ffs.adf"
zstd -dc tests_commands/_shared/pub-ffs.adf.zst > "$ffs"
sha256sum "$ffs" >> "$work/inputs.sha256"
status=0
"$as" sector duplicates sectors "$ffs" --skip-empty > "$work/result" || status=$?
test "$status" -eq 48
contains 'Found 48 duplicated sectors' "$work/result"
status=0
"$as" sector duplicates tracks "$work/hd.adf" > "$work/result" || status=$?
test "$status" -eq 160
contains 'Found 160 duplicated tracks' "$work/result"
status=0
"$as" sector duplicates sectors "$work/hd.adf" > "$work/result" || status=$?
test "$status" -eq 255
contains 'Found 3520 duplicated sectors' "$work/result"

# Minimal mono 8SVX: VHDR (8000 Hz, two samples) and a two-byte PCM BODY.
sample="$work/sample.8svx"
printf 'FORM\000\000\000\0528SVXVHDR\000\000\000\024\000\000\000\002\000\000\000\000\000\000\000\000\037\100\001\000\000\001\000\000BODY\000\000\000\002\000\177' > "$sample"
sha256sum "$sample" >> "$work/inputs.sha256"
"$as" show 8svx "$sample" --verbose > "$work/result"
contains 'sample rate[^0-9]*8000 Hz' "$work/result"
contains 'samples[^0-9]*2' "$work/result"
contains 'BODY Decoded samples' "$work/result"
must_fail grep -i 'backend' "$work/result"
must_fail "$as" show 8svx "$sample" --winmm
head -c 49 "$sample" > "$work/truncated.8svx"
must_fail "$as" show 8svx "$work/truncated.8svx"

must_fail "$as" fs dir "$work/blank.adf"
must_fail "$as" image format "$work/blank.adf" "--out=$work/blank.adf"
cp "$work/formatted.adf" "$work/relabel.adf"
"$as" image label "$work/relabel.adf" Changed
test "$("$as" image label "$work/relabel.adf")" = Changed
cmp "$work/formatted.adf" "$work/relabel__1.adf"
"$as" archive list "$fixture" > "$work/result"
contains 'docs/readme\.txt' "$work/result"
cp "$sample" "$work/invalid.dms"
must_fail "$as" archive list "$work/invalid.dms"
mkdir "$work/tree"
cp tests_commands/_shared/hello.bin "$work/tree/hello.bin"
"$as" image create "$work/from-dir.adf" "--from-dir=$work/tree" --dry-run
test ! -e "$work/from-dir.adf"
must_fail "$as" image create "$work/formatted.adf" "--from-dir=$work/tree"
"$as" sector wipe "$fixture" 0 --dry-run "--out=$work/wiped.adf"
test ! -e "$work/wiped.adf"
"$as" fs delete "$fixture" docs/readme.txt --dry-run "--out=$work/deleted.adf"
test ! -e "$work/deleted.adf"
must_fail "$as" show 8svx --devices

# Optional second executable: sh scripts/test-native-cli.sh build/native/as build/native-dev/as
if [ "$#" -ge 2 ]; then
    # The default database is executable-relative; never probe writes beside an installed binary.
    dev="$work/dev-as"
    cp -- "$2" "$dev"
    mkdir "$work/databases"
    "$dev" --help > "$work/dev-help"
    command_names "$work/dev-help" > "$work/dev-commands"
    { cat "$work/expected"; printf '%s\n' 'dev db-add' 'dev name-hash' 'dev wipe-by-header-key'; } | sort > "$work/dev-expected"
    diff -u "$work/dev-expected" "$work/dev-commands"
    test "$("$dev" dev name-hash hex '45 52 52 4F 52' --raw)" = 23
    "$dev" dev db-add "$fixture" c/Dir --dry-run "--out=$work/dev.xml" > "$work/result"
    contains 'Matched[[:space:]]*:[[:space:]]*1[[:space:]]*$' "$work/result"
    test ! -e "$work/dev.xml"
    must_fail "$dev" dev db-add "$fixture" c/Dir
    test ! -e "$work/databases/files.xml"
    "$dev" dev db-add "$fixture" c/Dir "--out=$work/dev.xml"
    contains '<File crc32="126a837f" path="c/Dir"' "$work/dev.xml"
    contains '<Disk id="1" name="pub1\.adf"' "$work/dev.xml"
    sha256sum "$work/dev.xml" >> "$work/inputs.sha256"
    must_fail "$dev" dev db-add "$fixture" c/Echo "--out=$work/dev.xml"
    "$dev" dev wipe-by-header-key "$fixture" 889 --dry-run "--out=$work/dev-wiped.adf" > "$work/result"
    contains 'header key 889 would be wiped' "$work/result"
    test ! -e "$work/dev-wiped.adf"
fi
sha256sum --status -c "$work/inputs.sha256"
printf '%s\n' 'Native CLI smoke passed.'
