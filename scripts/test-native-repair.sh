#!/bin/sh
set -eu
as=$1
export LC_ALL=C TEST_MODE=1
work=$(dirname -- "$as")/repair-smoke-$$
mkdir "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM

must_fail() { if "$@" >"$work/log" 2>&1; then echo "Unexpected success: $*" >&2; exit 1; fi; }
golden() {
    expected="tests_commands/$1/tests/$2 --out=!result.adf!.adf.zst"
    zstd -dc "$expected" > "$work/expected.adf"
    cmp "$work/expected.adf" "$work/out.adf"
    rm "$work/out.adf"
}
for f in pub1 pub2 pub-badbam pub-baddates pub-deleted pub-nobb pub-orphans; do
    zstd -dc "tests_commands/_shared/$f.adf.zst" > "$work/$f.adf"
done
sha256sum "$work"/*.adf > "$work/inputs"
out="--out=$work/out.adf"

"$as" fs bam get "$work/pub1.adf" 1750 > "$work/log"
grep -Eq '1750: FREE' "$work/log"
status=0
"$as" fs bam get "$work/pub1.adf" 889 > "$work/log" || status=$?
test "$status" -eq 1
grep -Eq '889: USED' "$work/log"
"$as" fs bam mark-free "$work/pub1.adf" 889 "$out"
golden bam 'fs bam mark-free pub1.adf 889'
"$as" fs bam rebuild "$work/pub-badbam.adf" "$out"
golden bam 'fs bam rebuild pub-badbam.adf -c'
"$as" fs bam rebuild "$work/pub-badbam.adf" "--out=$work/rebuilt.adf"
"$as" fs bam rebuild "$work/rebuilt.adf" -c "$out" > "$work/log"
grep -Fq 'BAM is already valid; no rebuild needed.' "$work/log"
test ! -e "$work/out.adf"
must_fail "$as" fs bam show "$work/pub1.adf" "$out"
must_fail "$as" fs bam mark-free "$work/pub1.adf" "$out"
must_fail "$as" fs bam mark-free "$work/pub1.adf" 0 "$out"
test ! -e "$work/out.adf"

"$as" fs repair "$work/pub-nobb.adf" "$out"
golden repair 'fs repair pub-nobb.adf'
"$as" fs normalize-dates "$work/pub-baddates.adf" "$out"
golden fix-dates 'fs normalize-dates pub-baddates.adf'
"$as" fs copy-dates "$work/pub1.adf" "$work/pub2.adf" "$out"
golden clone-dates 'fs copy-dates pub1.adf pub2.adf'
"$as" fs undelete "$work/pub-deleted.adf" c/echo "$out"
golden undelete 'fs undelete pub-deleted.adf c_X1echo'
must_fail "$as" fs undelete "$work/pub1.adf" docs/readme.txt "$out"
test ! -e "$work/out.adf"
"$as" clean deleted "$work/pub-deleted.adf" "$out"
golden wipe-deleted 'clean deleted pub-deleted.adf'
"$as" clean orphans "$work/pub-orphans.adf" "$out"
golden wipe-orphans 'clean orphans pub-orphans.adf'

# A signature alone must not trigger changes to a sector or the rootblock.
cp "$work/pub1.adf" "$work/marker.adf"
printf IRAK | dd of="$work/marker.adf" seek=$((1750 * 512)) bs=1 conv=notrunc 2>/dev/null
"$as" fs repair-saddam "$work/marker.adf" "$out" > "$work/log"
grep -Eq 'Restored 0 .*skipped 1 ' "$work/log"
cmp "$work/marker.adf" "$work/out.adf"
rm "$work/out.adf"

"$as" clean deleted "$work/pub-deleted.adf" --test-run "$out"
test ! -e "$work/out.adf"
cp "$work/pub-deleted.adf" "$work/edit.adf"
"$as" clean deleted "$work/edit.adf"
cmp "$work/edit__1.adf" "$work/pub-deleted.adf"
mv "$work/edit.adf" "$work/out.adf"
golden wipe-deleted 'clean deleted pub-deleted.adf'
must_fail "$as" fs repair "$work/pub-nobb.adf" "--out=$work/pub1.adf"
must_fail "$as" fs copy-dates "$work/pub1.adf" "$work/pub2.adf" "--out=$work/pub2.adf"
sha256sum --status -c "$work/inputs"
printf '%s\n' 'Native filesystem repair smoke passed.'
