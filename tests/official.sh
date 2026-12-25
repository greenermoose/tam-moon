#!/bin/sh
# Run the official Lua tests with one tam-moon binary.
#
#   tests/official.sh <binary> [off | on | always]
#
# The tests write files beside themselves, so they run in a scratch copy
# under the binary's build directory.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
work=$(dirname "$bin")/official-${2:-on} # its own copy, so modes can run together
export TAM_MOON_JIT="${2:-on}"
rm -rf "$work"
mkdir -p "$work"
cp -R "$here/lua/." "$work"
# One test expects /bin/sh to fork for the last command of "sh -c". bash
# replaces itself instead, so plain Lua fails that test too. Make it fork.
sed -i "s/kill -s HUP \$\$'\", \"exit\"/kill -s HUP \$\$'; exit \$?\", \"exit\"/" "$work/files.lua"

(cd "$work/libs" && make -s LUA_DIR="$here/../src/lua" CC="${CC:-cc}" >/dev/null)
cd "$work"
# One test needs an input that cannot seek, so give it a pipe.
if ! : | "$bin" -W all.lua >log 2>&1; then
	tail -25 log
	echo "official tests failed; full log in $work/log"
	exit 1
fi
grep -q 'final OK' log || { tail -25 log; exit 1; }
echo "official tests, JIT $TAM_MOON_JIT: final OK"
