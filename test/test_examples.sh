#!/bin/bash
#
# Assemble every example, then check each ROM survives a trip through
# objdump and back.
#
# Each example names the gbas flags it wants in a comment near the top:
#
#   ; gbas-flags: -C -t COLORBARS
#
# Examples without one are assembled with -g.
#
#   ./test/test_examples.sh build/gbas build/objdump src/as/examples build/examples
#
set -u

if [ $# -lt 4 ]; then
    echo "usage: $0 <gbas> <objdump> <exampledir> <outdir>" >&2
    exit 2
fi

GBAS=$1
OBJDUMP=$2
SRCDIR=$3
OUTDIR=$4
HERE=$(dirname "$0")

if ! mkdir -p "$OUTDIR"; then
    echo "cannot create '$OUTDIR'" >&2
    exit 2
fi

pass=0
fail=0
set --

for asm in "$SRCDIR"/*.asm; do
    [ -e "$asm" ] || continue
    name=$(basename "$asm" .asm)
    rom="$OUTDIR/$name.gb"

    flags=$(sed -n 's/^;[[:space:]]*gbas-flags:[[:space:]]*//p' "$asm" | head -1)
    [ -n "$flags" ] || flags="-g"

    # PRINT/PRINTLN go to stdout and are part of what an example demonstrates.
    # Anything on stderr is a warning or an error, and neither belongs in a
    # working example.
    errfile="$OUTDIR/$name.err"
    # shellcheck disable=SC2086
    if ! "$GBAS" -i "$SRCDIR" $flags -o "$rom" "$asm" >/dev/null 2>"$errfile"; then
        echo "FAIL $name.asm (assembly failed)"
        head -5 "$errfile" | sed 's/^/     /'
        fail=$((fail + 1))
        continue
    fi
    if [ -s "$errfile" ]; then
        echo "FAIL $name.asm (assembled, but with warnings)"
        head -5 "$errfile" | sed 's/^/     /'
        fail=$((fail + 1))
        continue
    fi
    rm -f "$errfile"

    size=$(wc -c <"$rom")
    if [ "$size" -ne 32768 ]; then
        echo "FAIL $name.asm (expected a 32768 byte ROM, got $size)"
        fail=$((fail + 1))
        continue
    fi

    echo "OK   $name.asm"
    pass=$((pass + 1))
    set -- "$@" "$rom"
done

echo
echo "assembled: $pass passed, $fail failed"

if [ "$fail" -ne 0 ]; then
    exit 1
fi
if [ $# -eq 0 ]; then
    echo "no examples found in '$SRCDIR'" >&2
    exit 1
fi

# The examples double as the ROM corpus for the round-trip check, which has
# no committed ROMs of its own.
echo
echo "round-tripping:"
exec "$HERE/test_roundtrip.sh" "$GBAS" "$OBJDUMP" "$@"
