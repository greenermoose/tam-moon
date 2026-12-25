#!/bin/sh
# Run small programs with stock Lua 5.5 and with the JIT off, on, and
# compiling everything, and check that they print the same and exit the same.
#
#   tests/compare.sh <binary> <file or directory> ...
#
# LIMIT is the most seconds one run may take; a run that takes longer
# counts as a failure, as does one that a signal ends. JOBS programs run at
# once, each in all its modes side by side. SKIP names programs to leave out,
# separated by spaces. LUA is the stock Lua (default: lua).
set -u

# The same script, called by xargs below, handles one program.
if [ "$1" = --one ]; then
	bin=$2 out=$3 f=$4
	name=${f##*/}
	name=${name%.lua}
	at=$out/$name
	modes="off on always"
	case " $LUA_DIFFERS " in *" $name "*) ;; *) modes="$modes lua" ;; esac
	mkdir -p "$at/off" "$at/on" "$at/always" "$at/lua"
	tee "$at/off/$name.lua" "$at/on/$name.lua" "$at/always/$name.lua" \
		"$at/lua/$name.lua" <"$f" >/dev/null
	for mode in $modes; do
		(
			cd "$at/$mode" || exit 1
			run=$bin
			[ "$mode" = lua ] && run=$LUA
			TAM_MOON_JIT=$mode timeout "${LIMIT:-400}" "$run" "$name.lua" \
				>"$at/$mode.txt" 2>&1 </dev/null
			status=$?
			echo "exit $status" >>"$at/$mode.txt"
			if [ "$status" -eq 124 ]; then
				echo "$name: out of time ($mode)"
				echo "$name" >>"$out/bad"
			elif [ "$status" -ge 128 ]; then
				# Crashing alike in every mode is still a crash.
				echo "$name: killed by a signal ($mode)"
				tail -n 3 "$at/$mode.txt"
				echo "$name" >>"$out/bad"
			fi
		) &
	done
	wait
	if [ -f "$at/lua.txt" ]; then
		# Lua's own messages start with the program's name; allow only that.
		sed "s|^$LUA:|<RUNNER>:|" "$at/lua.txt" >"$at/lua.norm"
		sed "s|^$bin:|<RUNNER>:|" "$at/on.txt" >"$at/on.norm"
		if ! cmp -s "$at/lua.norm" "$at/on.norm"; then
			echo "$name" >>"$out/bad"
			echo "$name differs from stock Lua:"
			diff -a "$at/lua.norm" "$at/on.norm" | head -6
		fi
	fi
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
LUA=$(command -v "${LUA:-lua}") || { echo "stock Lua not found"; exit 1; }
"$LUA" -e 'assert(_VERSION == "Lua 5.5")' || exit 1
make -s -C "$here/.." -f tools/lua-modules.mk modules || exit 1
export LUA_CPATH_5_5="$here/../build/lua55/?.so;;"
# Known differences from stock Lua 5.5.1; these compare only the JIT modes.
# - B1 post-5.5.1 upstream Lua fixes (commit f762767): lua-fixes,
#   818_sub_zero_after_and_or_55, 984_sub_zero_55 (-0.0 - 0),
#   853_numeric_for, 983_for_nan_55, 1008_numeric_for_prep (NaN numeric for)
# - Internal Proto struct size probe via collectgarbage("count") (+32 B for
#   two Protos holding jit/hot fields): 1025_gc_count_local_names
export LUA LUA_DIFFERS="lua-fixes 818_sub_zero_after_and_or_55 853_numeric_for 983_for_nan_55 984_sub_zero_55 1008_numeric_for_prep 1025_gc_count_local_names"
: >"$out/bad"
find "$@" -name '*.lua' -exec realpath {} + | sort >"$out/all"
cp "$out/all" "$out/list"
for name in ${SKIP:-}; do
	grep -v "/$name.lua\$" "$out/list" >"$out/rest"
	mv "$out/rest" "$out/list"
done
skipped=$(($(wc -l <"$out/all") - $(wc -l <"$out/list")))
xargs -P "${JOBS:-$((($(nproc) + 1) / 2))}" -I '{}' \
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
