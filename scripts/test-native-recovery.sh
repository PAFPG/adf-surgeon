#!/bin/sh
set -eu
export LC_ALL=C TEST_MODE=1
as=$(realpath "$1")
work=$(dirname "$as")/recovery-$$
mkdir -m 700 "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
must_fail() { if "$@" >"$work/error" 2>&1; then echo "Unexpected success: $*" >&2; exit 1; fi; }

zstd -dc tests_commands/_shared/pub-nobb-rb.adf.zst > "$work/unanchored.adf"
zstd -dc tests_commands/_shared/pub-orphans.adf.zst > "$work/orphans.adf"
cd "$work"
sha256sum unanchored.adf orphans.adf > inputs.sha256
"$as" recover files unanchored.adf > log
grep -Fq 'Salvaged 23 file(s).' log
"$as" recover orphans orphans.adf > log
cmp unanchored/docs/readme.txt 'orphans__file_$38e.dat'
test "$(wc -c < 'orphans__file_$384.dat')" -eq 2010

printf 'keep' > unanchored/c/Dir
must_fail "$as" recover files unanchored.adf
test "$(cat unanchored/c/Dir)" = keep
printf 'keep' > 'orphans__file_$384.dat'
must_fail "$as" recover orphans orphans.adf
test "$(cat 'orphans__file_$384.dat')" = keep

mkdir outside blocked
ln -s "$work/outside" blocked/c
must_fail "$as" recover files unanchored.adf blocked
ln -s "$work/outside" linked
must_fail "$as" recover orphans orphans.adf linked/subdir
must_fail "$as" recover files unanchored.adf blocked/../outside
ln -s "$work/outside/dangling" 'blocked/orphans__file_$384.dat'
must_fail "$as" recover orphans orphans.adf blocked
test -z "$(ls -A outside)"

# First intact file header (883); its parent directory header is at 882.
# Neither an unsafe file name nor an unsafe directory name may turn into a path.
for sector in 883 882; do
    cp unanchored.adf bad-name.adf
    printf '\012../escaped' | dd of=bad-name.adf bs=1 seek=$((sector * 512 + 432)) conv=notrunc status=none
    must_fail "$as" recover files bad-name.adf "names-$sector"
    test -z "$(ls -A "names-$sector")"
done
sha256sum -c inputs.sha256 > /dev/null
