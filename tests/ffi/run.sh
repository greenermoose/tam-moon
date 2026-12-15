#!/bin/sh
# Run every tests/ffi/*.lua file with the given tam-moon binary in each
# JIT mode. All modes must print the same and exit 0. Files without a
# "-- tam-moon only" first-line marker must also match luajit exactly.
# Usage: sh tests/ffi/run.sh <binary>

set -u

bin=$1
case $bin in
    /*) ;;
    *) bin=$PWD/$bin ;;
esac
luajit=${LUAJIT:-luajit}
dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
# The test library the calls tests load, for tam-moon and luajit alike.
TMF_TESTLIB=${TMF_TESTLIB:-$dir/../../build/ffi/testlib.so}
export TMF_TESTLIB
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT INT TERM

ran=0
compared=0
failed=0
have_luajit=1
command -v "$luajit" >/dev/null 2>&1 || have_luajit=0

for f in "$dir"/*.lua; do
    [ -e "$f" ] || continue
    ran=$((ran + 1))
    base=$(basename "$f" .lua)
    ok=1
    for mode in off on always; do
        if ! TAM_MOON_JIT=$mode "$bin" "$f" \
                >"$tmp/$mode.out" 2>"$tmp/$mode.err"; then
            ok=0
            echo "FAIL $base (JIT $mode)"
            cat "$tmp/$mode.err"
        fi
    done
    if ! cmp -s "$tmp/off.out" "$tmp/on.out"; then
        ok=0
        echo "FAIL $base (JIT on differs from off)"
        diff "$tmp/off.out" "$tmp/on.out" || true
    fi
    if ! cmp -s "$tmp/off.out" "$tmp/always.out"; then
        ok=0
        echo "FAIL $base (JIT always differs from off)"
        diff "$tmp/off.out" "$tmp/always.out" || true
    fi
    if grep -q '^-- tam-moon only' "$f"; then
        :
    elif [ "$have_luajit" -eq 0 ]; then
        :
    else
        compared=$((compared + 1))
        if ! "$luajit" "$f" >"$tmp/luajit.out" 2>"$tmp/luajit.err"; then
            ok=0
            echo "FAIL $base (luajit)"
            cat "$tmp/luajit.err"
        elif ! cmp -s "$tmp/off.out" "$tmp/luajit.out"; then
            ok=0
            echo "FAIL $base (differs from luajit)"
            diff "$tmp/off.out" "$tmp/luajit.out" || true
        fi
    fi
    if [ "$ok" -eq 0 ]; then
        failed=$((failed + 1))
    fi
done

if [ "$have_luajit" -eq 0 ]; then
    echo "luajit not found: $ran file(s) not compared with it"
fi
echo "ffi: $ran file(s) ran, $compared compared with luajit, $failed failed"
[ "$failed" -eq 0 ]
