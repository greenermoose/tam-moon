#!/bin/sh
# Run small programs with the JIT off, on, and compiling everything, and
# check that they print the same and exit the same.
#
#   tests/compare.sh <binary> <directory> ...
set -u
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
shift
out=$(dirname "$bin")/compare
rm -rf "$out"
mkdir -p "$out"
trap 'rm -rf "$out"' EXIT
count=0
bad=0
for dir in "$@"; do
	dir=$(cd "$dir" && pwd)
	for f in "$dir"/*.lua; do
		count=$((count + 1))
		for mode in off on always; do
			work="$out/$mode"
			mkdir -p "$work"
			(cd "$work" && cp "$f" . && TAM_MOON_JIT=$mode \
				timeout "${LIMIT:-60}" "$bin" "$(basename "$f")" \
				>"$out/$mode.txt" 2>&1 </dev/null
			echo "exit $?" >>"$out/$mode.txt")
		done
		for mode in on always; do
			if ! cmp -s "$out/off.txt" "$out/$mode.txt"; then
				bad=$((bad + 1))
				echo "$(basename "$f") differs with the JIT $mode:"
				diff -a "$out/off.txt" "$out/$mode.txt" | head -${SHOW:-6}
			fi
		done
	done
done
# A check that never compiled anything proves nothing.
compiled=$("$bin" -jalways -e 'print(select(2, jit.status()).compiled)')
if [ "$compiled" -lt 1 ]; then
	echo "the JIT compiled nothing; is it built in?"
	exit 1
fi
echo "$count programs compared, $bad differences"
[ "$bad" -eq 0 ]
