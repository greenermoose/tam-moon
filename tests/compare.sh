#!/bin/sh
# Run small programs with the JIT off, on, and compiling everything, and
# check that they print the same and exit the same.
#
#   tests/compare.sh <binary> <file or directory> ...
#
# LIMIT is the most seconds one run may take; a run that takes longer
# counts as a failure, as does one that a signal ends. JOBS programs run at
# once. SKIP names programs to leave out, separated by spaces.
set -u

# The same script, called by xargs below, handles one program.
if [ "$1" = --one ]; then
	bin=$2 out=$3 f=$4
	name=$(basename "$f" .lua)
	for mode in off on always; do
		work="$out/$name/$mode"
		mkdir -p "$work"
		cp "$f" "$work" && cd "$work" || exit 1
		TAM_MOON_JIT=$mode timeout "${LIMIT:-400}" "$bin" "$name.lua" \
			>"$out/$name/$mode.txt" 2>&1 </dev/null
		status=$?
		echo "exit $status" >>"$out/$name/$mode.txt"
		if [ "$status" -eq 124 ]; then
			echo "$name: out of time with the JIT $mode"
			echo "$name" >>"$out/bad"
		elif [ "$status" -ge 128 ]; then
			# Crashing alike in every mode is still a crash.
			echo "$name: killed by a signal with the JIT $mode"
			tail -n 3 "$out/$name/$mode.txt"
			echo "$name" >>"$out/bad"
		fi
	done
	for mode in on always; do
		if ! cmp -s "$out/$name/off.txt" "$out/$name/$mode.txt"; then
			echo "$name" >>"$out/bad"
			echo "$name differs with the JIT $mode:"
			diff -a "$out/$name/off.txt" "$out/$name/$mode.txt" | head -6
		fi
	done
	exit 0
fi

here=$(cd "$(dirname "$0")" && pwd)
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
shift
out=$(dirname "$bin")/compare
rm -rf "$out"
mkdir -p "$out"
: >"$out/bad"
find "$@" -name '*.lua' -exec realpath {} + | sort >"$out/all"
cp "$out/all" "$out/list"
for name in ${SKIP:-}; do
	grep -v "/$name.lua\$" "$out/list" >"$out/rest"
	mv "$out/rest" "$out/list"
done
skipped=$(($(wc -l <"$out/all") - $(wc -l <"$out/list")))
xargs -P "${JOBS:-$(nproc)}" -I '{}' \
	sh "$here/compare.sh" --one "$bin" "$out" '{}' <"$out/list"

# A check that never compiled anything proves nothing.
compiled=$("$bin" -jalways -e 'print(select(2, jit.status()).compiled)')
if [ "$compiled" -lt 1 ]; then
	echo "the JIT compiled nothing; is it built in?"
	exit 1
fi
bad=$(sort -u "$out/bad" | wc -l)
echo "$(wc -l <"$out/list") programs compared, $bad bad, $skipped skipped"
[ "$bad" -eq 0 ]
