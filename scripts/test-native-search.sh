#!/bin/sh
set -eu
export LC_ALL=C TEST_MODE=1
as=$1
work=$(dirname -- "$as")/search-smoke-$$
mkdir "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM

mkdir -p "$work/inputs/nested" "$work/bin/databases/TOSEC"
disk="$work/inputs/nested/Disk [1].ADF"
zstd -dc tests_commands/_shared/pub1.adf.zst > "$disk"
sha256sum "$disk" > "$work/input.sha256"
# Directory symlinks are not descended; a cycle must not duplicate matches.
ln -s .. "$work/inputs/nested/loop"

run_count() {
    expected=$1; shift
    rc=0; "$as" "$@" > "$work/result" || rc=$?
    test "$rc" = "$expected" || { cat "$work/result" >&2; echo "Expected $expected, got $rc: $*" >&2; exit 1; }
}
run_count 1 search string "$disk" DF0
grep -Fq 'Match (DF0)' "$work/result"
run_count 1 search hex "$work/inputs/*.ADF" '44 46 30' --recursive
run_count 1 search file "$disk" --file-content=Virus --file-content-range=7-12
grep -Fq 'VirEx_notes' "$work/result"
run_count 0 search string "$disk" __no_such_sector_marker__
"$as" sector patch hex "$disk" 1759 0 '514C460A454E44' "--out=$work/query.adf" >/dev/null
printf 'QLF\nEND' > "$work/lf.txt"
printf 'QLF\r\nEND' > "$work/crlf.txt"
run_count 1 search string "$work/query.adf" "$work/lf.txt"
run_count 1 search string "$work/query.adf" "$work/crlf.txt"
: > "$work/empty.txt"
printf 'QLF\000END' > "$work/nul.txt"
for invalid_query in "$work/empty.txt" "$work/nul.txt"; do
    if "$as" search string "$work/query.adf" "$invalid_query" > "$work/result" 2>&1; then exit 1; fi
    grep -Fq 'Cannot read non-empty text query' "$work/result"
done
oversized_query=$(printf '%0513d' 0)
if "$as" search string "$disk" "$oversized_query" > "$work/result" 2>&1; then exit 1; fi
grep -Fq 'Expected a string query of 1 to 512 bytes.' "$work/result"
if "$as" search string "$disk" DF0 extra > "$work/result" 2>&1; then exit 1; fi
grep -Fq 'Unexpected search argument.' "$work/result"
for collect in --collect-files --collect-adfs; do
    if "$as" search file "$disk" --file-size=55 "$collect=$work/collected" > "$work/result" 2>&1; then exit 1; fi
    grep -Fq 'collection is unavailable' "$work/result"
    test ! -e "$work/collected"
done

# Isolate database discovery from any user-installed database or cache.
cp "$as" "$work/bin/as"
cat > "$work/bin/databases/TOSEC/public.dat" <<'EOF'
<datafile><header><name>Commodore Amiga Public Test</name></header><game name="Public"><rom name="Public Fixture.adf" size="901120" crc="b46ded36" md5="35170d1700d06d3dcb6ceff6b605f7ae" sha1="e1b4a7bada8b0df018a2d6f17af2f7653ba1e36b"/></game></datafile>
EOF
for hash in --crc32 --md5 --sha1; do
    "$work/bin/as" identify "$disk" --tosec "$hash" > "$work/result"
    grep -Fq '=> Public Fixture.ADF' "$work/result"
done
for unsupported in --rename --rebuild-cache; do
    if "$work/bin/as" identify "$disk" "$unsupported" > "$work/result" 2>&1; then exit 1; fi
    grep -Fq 'read-only' "$work/result"
done
test ! -e "$work/bin/databases/tosec.cache"
rm "$work/bin/databases/TOSEC/public.dat"
if "$work/bin/as" identify "$disk" > "$work/result" 2>&1; then exit 1; fi
grep -Fq 'Cannot load TOSEC' "$work/result"
mkdir "$work/bin/databases/ADF-W"
printf '%s\n' header '000100020003;B46DED361122334455667788;!;0;Synthetic Recognition (2026)' > "$work/bin/databases/ADF-W/catalog.DB"
"$work/bin/as" identify "$disk" --adfw > "$work/result"
grep -Fq 'Synthetic Recognition' "$work/result"
test ! -e "$work/bin/databases/adfw.cache"
rm "$work/bin/databases/ADF-W/catalog.DB"
if "$work/bin/as" identify "$disk" --adfw > "$work/result" 2>&1; then exit 1; fi
sha256sum -c "$work/input.sha256" >/dev/null
printf 'Native search and identification passed.\n'
