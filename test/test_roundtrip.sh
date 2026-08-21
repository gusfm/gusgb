#!/bin/bash
#
# ROM -> assembly -> ROM, checking the result is byte-identical.
#
# This exercises objdump and gbas against each other over whatever
# instruction encodings a real ROM happens to contain, which is far more
# coverage than the unit tests can spell out by hand. No ROMs are committed,
# so point it at your own:
#
#   ./test/test_roundtrip.sh build/gbas build/objdump roms/*.gb
#
set -u

if [ $# -lt 3 ]; then
    echo "usage: $0 <gbas> <objdump> <rom>..." >&2
    exit 2
fi

GBAS=$1
OBJDUMP=$2
shift 2

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

pass=0
fail=0
for rom in "$@"; do
    name=$(basename "$rom")
    if [ ! -s "$rom" ]; then
        echo "SKIP $name (empty)"
        continue
    fi
    if ! "$OBJDUMP" "$rom" "$tmp/out.asm" >/dev/null 2>&1; then
        echo "FAIL $name (disassembly failed)"
        fail=$((fail + 1))
        continue
    fi
    if ! "$GBAS" -o "$tmp/out.gb" "$tmp/out.asm" >"$tmp/err" 2>&1; then
        echo "FAIL $name (reassembly failed)"
        head -5 "$tmp/err" | sed 's/^/     /'
        fail=$((fail + 1))
        continue
    fi
    if cmp -s "$rom" "$tmp/out.gb"; then
        echo "OK   $name"
        pass=$((pass + 1))
    else
        differing=$(cmp -l "$rom" "$tmp/out.gb" 2>/dev/null | wc -l)
        echo "FAIL $name ($differing bytes differ)"
        fail=$((fail + 1))
    fi
done

echo
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
