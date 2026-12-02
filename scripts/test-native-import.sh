#!/bin/sh
set -eu
as=$1
export LC_ALL=C TEST_MODE=1
work=$(dirname -- "$as")/import-smoke-$$
mkdir "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
must_fail() {
    status=0
    "$@" >"$work/error" 2>&1 || status=$?
    test "$status" -ne 0 && test "$status" -lt 128 || { cat "$work/error" >&2; echo "Unexpected status $status: $*" >&2; exit 1; }
}

mkdir -p "$work/Tree/Sub Dir" "$work/Tree/Empty"
printf 'one\n' > "$work/Tree/Sub Dir/greeting"
printf 'two\n' > "$work/second"
: > "$work/zero"
"$as" image create "$work/tree.adf" "--from-dir=$work/Tree" --fs=ffs --bootable
test "$("$as" image label "$work/tree.adf")" = Tree
test "$("$as" fs type "$work/tree.adf" 'Sub Dir/greeting')" = one
sha256sum "$work/tree.adf" > "$work/inputs"
"$as" fs import "$work/tree.adf" "$work/second" 'Sub Dir/' "--out=$work/added.adf" --update-rootblock
test "$("$as" fs type "$work/added.adf" 'Sub Dir/second')" = two
sha256sum "$work/added.adf" >> "$work/inputs"
"$as" fs replace "$work/added.adf" 'Sub Dir/greeting' "$work/second" "--out=$work/replaced.adf" --update-rootblock
test "$("$as" fs type "$work/replaced.adf" 'Sub Dir/greeting')" = two
"$as" fs replace "$work/added.adf" 'Sub Dir/greeting' "$work/zero" "--out=$work/empty.adf"
test -z "$("$as" fs type "$work/empty.adf" 'Sub Dir/greeting')"
"$as" image create "$work/file.adf" --hd --fs=ofs "--from-file=$work/second" --ss
test "$(wc -c < "$work/file.adf")" -eq 1802240
test "$("$as" fs type "$work/file.adf" s/startup-sequence)" = second
test "$("$as" fs type "$work/file.adf" second)" = two
sha256sum "$work/file.adf" >> "$work/inputs"

"$as" fs import "$work/tree.adf" "$work/zero" --dry-run
"$as" fs replace "$work/added.adf" 'Sub Dir/greeting' "$work/second" "--out=$work/no.adf" --dry-run
"$as" image create "$work/no.adf" "--from-dir=$work/Tree" --dry-run
"$as" image create "$work/no.adf" "--from-file=$work/zero" --dry-run
cp "$work/tree.adf" "$work/import.adf"
"$as" fs import "$work/import.adf" "$work/second"
test "$("$as" fs type "$work/import.adf" second)" = two
cmp "$work/tree.adf" "$work/import__1.adf"
must_fail "$as" fs import "$work/added.adf" "$work/second" 'sub dir/SECOND' "--out=$work/no.adf"
must_fail "$as" fs replace "$work/added.adf" missing "$work/second" "--out=$work/no.adf" --quiet
must_fail "$as" fs replace "$work/added.adf" missing "$work/second" --parent=0 "--out=$work/no.adf"
must_fail "$as" fs replace "$work/added.adf" 'Sub Dir/greeting' "$work/second" --force-sectors=1 "--out=$work/no.adf"
must_fail "$as" fs replace "$work/added.adf" 'Sub Dir/greeting' "$work/second" "--out=$work/tree.adf"
must_fail "$as" image create "$work/file.adf" "--from-file=$work/second"
must_fail "$as" image create "$work/file.adf" "--from-dir=$work/Tree"
ln -s . "$work/Tree/loop"
must_fail "$as" image create "$work/no.adf" "--from-dir=$work/Tree"
rm "$work/Tree/loop"
ln -s second "$work/link"
must_fail "$as" fs import "$work/tree.adf" "$work/link" "--out=$work/no.adf"
must_fail "$as" fs replace "$work/added.adf" 'Sub Dir/greeting' /dev/null "--out=$work/no.adf"
# DrvFS does not support creating FIFOs or (by default) case-distinct names.
if mkfifo "$work/Tree/pipe" 2>/dev/null; then
    must_fail "$as" image create "$work/no.adf" "--from-dir=$work/Tree"
    must_fail "$as" fs replace "$work/added.adf" 'Sub Dir/greeting' "$work/Tree/pipe" "--out=$work/no.adf"
    rm "$work/Tree/pipe"
fi
touch "$work/Tree/name"
if [ ! -e "$work/Tree/NAME" ]; then
    touch "$work/Tree/NAME"
    must_fail "$as" image create "$work/no.adf" "--from-dir=$work/Tree"
fi
test ! -e "$work/no.adf"
sha256sum -c "$work/inputs" >/dev/null
printf '%s\n' 'Native filesystem import/replace and image creation passed.'
