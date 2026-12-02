#!/bin/sh
set -eu
as=${1:-build/native/as}
export LC_ALL=C TEST_MODE=1
work=$(dirname -- "$as")/metadata-$$
mkdir "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM

fail() { echo "$*" >&2; exit 1; }
must_fail() { if "$@" >"$work/log" 2>&1; then fail "Unexpected success: $*"; fi; }
remember() { sha256sum "$1" >> "$work/inputs.sha256"; }
# Exercise the shared safety contract for every mutator before accepting its output.
edit() {
    out=$1; shift
    "$as" "$@" --dry-run >/dev/null
    must_fail "$as" "$@" "--out=$work/blank.adf"
    "$as" "$@" --dry-run "--out=$out" >/dev/null
    test ! -e "$out" || fail "Dry run wrote $out"
    "$as" "$@" "--out=$out" >/dev/null
    remember "$out"
}

blank=$work/blank.adf
ffs=$work/ffs.adf
"$as" image create "$blank"
remember "$blank"
"$as" image format "$blank" --fs=ffs "--out=$ffs"
test "$(wc -c < "$ffs")" -eq 901120
remember "$ffs"

edit "$work/tree.adf" fs mkdir "$ffs" Parent/Child --parents --dir-header=1000
"$as" fs hash-chain "$work/tree.adf" > "$work/result"
grep -Fq '1000 [Dir: Child]' "$work/result"
edit "$work/renamed.adf" fs rename "$work/tree.adf" Parent/Child Renamed
"$as" fs hash-chain "$work/renamed.adf" > "$work/result"
grep -Fq '1000 [Dir: Renamed]' "$work/result"
if grep -Fq '[Dir: Child]' "$work/result"; then fail 'Old hash chain entry remains'; fi

edit "$work/protected.adf" fs protect "$work/renamed.adf" Parent/Renamed +sp
edit "$work/comment.adf" fs comment "$work/protected.adf" Parent/Renamed 'Native metadata'
stamp='20.02.2024 12:34:56.78'
edit "$work/dated.adf" fs date "$work/comment.adf" Parent/Renamed "$stamp"
test "$("$as" fs date "$work/dated.adf" Parent/Renamed)" = "$stamp"
"$as" fs info "$work/dated.adf" Parent/Renamed > "$work/result"
for field in 'Protection : -SP-RWED' 'Comment : Native metadata' 'Problems : none'; do
    grep -Fq "$field" "$work/result" || fail "Missing $field"
done
for field in created modified root-modified; do
    case $field in
        created) label='Filesystem Creation';;
        modified) label='Last Disk Alteration';;
        root-modified) label='Last Root Alteration';;
    esac
    edit "$work/$field.adf" image date "$work/dated.adf" "$field" "$stamp"
    "$as" block show "$work/$field.adf" 880 > "$work/result"
    grep -Fq "$label : $stamp" "$work/result"
done

edit "$work/deleted.adf" fs delete "$work/dated.adf" Parent/Renamed --wipe
"$as" fs hash-chain "$work/deleted.adf" > "$work/result"
grep -Fq '[Dir: Parent]' "$work/result"
if grep -Fq '[Dir: Renamed]' "$work/result"; then fail 'Deleted entry remains linked'; fi
dd if="$work/deleted.adf" bs=512 count=1 skip=1000 status=none | cmp -n 512 - /dev/zero

edit "$work/boot.adf" block install-bb "$ffs"
"$as" block show "$work/boot.adf" 0 > "$work/result"
grep -Fq 'AmigaDOS, Bootable, FFS' "$work/result"
grep -Fq 'Checksum correct : Yes' "$work/result"
cmp -i 1024 "$ffs" "$work/boot.adf"
cp "$work/boot.adf" "$work/damaged.adf"
for offset in 4 $((880*512+20)); do
    printf '\001\002\003\004' | dd of="$work/damaged.adf" bs=1 seek="$offset" conv=notrunc status=none
done
remember "$work/damaged.adf"
edit "$work/repaired.adf" block checksum-recalculate "$work/damaged.adf" 0,880
cmp "$work/repaired.adf" "$work/boot.adf"

# The public OFS fixture has real data blocks; renaming must keep them readable.
command -v zstd >/dev/null || fail 'The metadata test needs zstd for the public OFS fixture.'
zstd -dc tests_commands/_shared/pub1.adf.zst > "$work/pub1.adf"
remember "$work/pub1.adf"
"$as" fs type "$work/pub1.adf" docs/readme.txt > "$work/before"
edit "$work/file.adf" fs rename "$work/pub1.adf" docs/readme.txt Notes
"$as" fs type "$work/file.adf" docs/Notes > "$work/after"
cmp "$work/before" "$work/after"
edit "$work/gone.adf" fs delete "$work/file.adf" docs/Notes --wipe
must_fail "$as" fs type "$work/gone.adf" docs/Notes
must_fail "$as" fs mkdir "$work/pub1.adf" docs/readme.txt/Child "--out=$work/rejected.adf"
must_fail "$as" fs rename "$work/pub1.adf" docs devs "--out=$work/rejected.adf"
must_fail "$as" block checksum-recalculate "$work/damaged.adf" 0,1500 "--out=$work/rejected.adf"
must_fail "$as" block checksum-recalculate "$work/damaged.adf" 0,1500
test ! -e "$work/damaged__1.adf"
must_fail "$as" fs mkdir "$work/tree.adf" Parent "--out=$work/rejected.adf"
must_fail "$as" fs mkdir "$blank" Parent "--out=$work/rejected.adf"
must_fail "$as" fs mkdir "$ffs" Wrong --dir-header=0 "--out=$work/rejected.adf"
must_fail "$as" fs delete "$work/tree.adf" Parent --header=invalid "--out=$work/rejected.adf"
must_fail "$as" fs rename "$work/tree.adf" Parent/Child "--out=$work/rejected.adf"
test ! -e "$work/rejected.adf"
sha256sum --status -c "$work/inputs.sha256"
printf '%s\n' 'Native filesystem and block metadata tests passed.'
