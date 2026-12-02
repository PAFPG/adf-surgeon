#!/bin/sh
set -eu
export LC_ALL=C TEST_MODE=1
as=$(realpath "${1:-build/native/as}")
work=$(dirname "$as")/in-place-smoke-$$
umask 077
mkdir "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
cd "$work"
mkdir edits failure outputs

must_fail() {
    status=0
    "$@" >"$work/error" 2>&1 || status=$?
    if [ "$status" -eq 0 ] || [ "$status" -ge 128 ]; then
        cat "$work/error" >&2
        echo "Unexpected status $status: $*" >&2
        exit 1
    fi
}
# Match the entire directory, including hidden staging files, after each operation.
entries() {
    dir=$1; shift
    printf '%s\n' "$@" | sort > "$work/expected-entries"
    find "$dir" -mindepth 1 -maxdepth 1 -printf '%f\n' | sort > "$work/actual-entries"
    diff -u "$work/expected-entries" "$work/actual-entries"
}
patch() {
    image_arg=$1; value=$2; shift 2
    "$as" sector patch byte "$image_arg" 20 3 "$value" "$@"
}

"$as" image create original.adf
for pair in 'A' 'B'; do
    cp original.adf "$pair.adf"
    printf %s "$pair" | dd of="$pair.adf" bs=1 seek=$((20*512+3)) conv=notrunc status=none
done
leaf='test.disk.adf'
image="edits/$leaf"
one='test.disk__1.adf'
two='test.disk__2.adf'
cp original.adf "$image"
patch "$image" 65 --dry-run
cmp original.adf "$image"
entries edits "$leaf"
patch "$image" 65
cmp original.adf "edits/$one"
cmp A.adf "$image"
entries edits "$leaf" "$one"
patch "$image" 66
cmp A.adf "edits/$two"
cmp B.adf "$image"
entries edits "$leaf" "$one" "$two"
patch "$image" 66
patch "$image" 65 --no-backup
cmp A.adf "$image"
patch "$image" 66 -nb
cmp B.adf "$image"
cmp original.adf "edits/$one"
cmp A.adf "edits/$two"
entries edits "$leaf" "$one" "$two"

patch "$image" 65 --out=outputs/copy.adf
cmp A.adf outputs/copy.adf
must_fail patch "$image" 0 --out=outputs/copy.adf
must_fail patch "$image" 0 "--out=$image"
cmp A.adf outputs/copy.adf
cmp B.adf "$image"
entries outputs copy.adf
entries edits "$leaf" "$one" "$two"

ln -s "$image" link.adf
must_fail patch link.adf 65 --no-backup
[ -L link.adf ]
cmp B.adf "$image"

mkdir batch
"$as" image format original.adf --fs=ffs --out=formatted.adf
cp formatted.adf batch/input.adf
printf '\001' | dd of=batch/input.adf bs=1 seek=$((880*512+20)) conv=notrunc status=none
cp batch/input.adf damaged.adf
"$as" block checksum-recalculate 'batch/*.adf' 880
cmp formatted.adf batch/input.adf
cmp damaged.adf batch/input__1.adf
entries batch input.adf input__1.adf

# An input with a NAME_MAX-byte leaf is writable but its numbered backup cannot fit.
# Use a relative filename so this tests the component limit rather than total path length.
(
    cd failure
    max=$(getconf NAME_MAX .)
    long=$(printf '%0*d.adf' "$((max-4))" 0)
    cp ../original.adf "$long"
    must_fail patch "$long" 65
    cmp ../original.adf "$long"
    entries . "$long"
    patch "$long" 65 --no-backup
    cmp ../A.adf "$long"
    entries . "$long"
)

printf 'sample\n' > payload
"$as" image create outputs/tree.adf --from-file=payload
cp outputs/tree.adf reference.adf
"$as" fs extract outputs/tree.adf payload outputs/file
cmp payload outputs/file
must_fail "$as" image create outputs/tree.adf
printf 'keep' > outputs/file
must_fail "$as" fs extract outputs/tree.adf payload outputs/file
printf 'keep' | cmp - outputs/file
cmp reference.adf outputs/tree.adf
entries outputs copy.adf tree.adf file
printf '%s\n' 'Native in-place image edits passed.'
