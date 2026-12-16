#!/bin/sh
# Compare unmodified stock Lua 5.5 against tam-moon (JIT off, on, always) across
# CLI options, environment handling, package paths, native modules, portable
# runtime tests, P06 tools/make-timer.lua, tests/programs/, and tests/luna/.
#
# Usage: sh tests/compat/run.sh <tam-moon-binary>
#
# Environment:
#   LUA          Stock Lua 5.5 binary (default: lua)
#   TMF_TESTLIB  Path to build/ffi/testlib.so
#   TMC_NATIVELIB Directory containing native_mod.so
#   SKIP         Space-separated tests/luna basenames to skip (matching Makefile)
#   JOBS         Parallel workers for tests/luna comparison (default: nproc)
set -u

# Worker mode for parallel tests/luna stock-Lua comparison.
if [ "${1:-}" = --luna-one ]; then
    lua_bin=$2
    tm_bin=$3
    out=$4
    f=$5
    name=$(basename "$f" .lua)
    for tag in lua tm; do
        work="$out/$name/$tag"
        mkdir -p "$work"
        cp "$f" "$work/$name.lua" || exit 1
        if [ "$tag" = lua ]; then
            (cd "$work" && timeout "${LIMIT:-400}" "$lua_bin" "$name.lua") \
                >"$out/$name/$tag.out" 2>"$out/$name/$tag.err" </dev/null
            st=$?
        else
            (cd "$work" && TAM_MOON_JIT=on timeout "${LIMIT:-400}" "$tm_bin" "$name.lua") \
                >"$out/$name/$tag.out" 2>"$out/$name/$tag.err" </dev/null
            st=$?
        fi
        printf '%s\n' "$st" >"$out/$name/$tag.status"
        if [ "$st" -eq 124 ]; then
            echo "$name: out of time ($tag)"
            echo "$name" >>"$out/bad"
        elif [ "$st" -ge 128 ]; then
            echo "$name: killed by signal ($tag, status $st)"
            echo "$name" >>"$out/bad"
        fi
    done
    # Normalize only exact runner path/basename prefix on diagnostic lines.
    lua_base=$(basename "$lua_bin")
    tm_base=$(basename "$tm_bin")
    for tag in lua tm; do
        if [ "$tag" = lua ]; then
            rbin=$lua_bin
            rbase=$lua_base
        else
            rbin=$tm_bin
            rbase=$tm_base
        fi
        awk -v b="$rbin" -v bn="$rbase" '{
            if (index($0, b ":") == 1) {
                $0 = "<RUNNER>:" substr($0, length(b) + 2)
            } else if (index($0, bn ":") == 1) {
                $0 = "<RUNNER>:" substr($0, length(bn) + 2)
            }
            print
        }' "$out/$name/$tag.err" >"$out/$name/$tag.err.norm"
    done
    if ! cmp -s "$out/$name/lua.status" "$out/$name/tm.status" ||
       ! cmp -s "$out/$name/lua.out" "$out/$name/tm.out" ||
       ! cmp -s "$out/$name/lua.err.norm" "$out/$name/tm.err.norm"; then
        echo "$name" >>"$out/bad"
        echo "FAIL luna/$name differs from stock lua:"
        echo "  status: lua=$(cat "$out/$name/lua.status") tm=$(cat "$out/$name/tm.status")"
        diff -u "$out/$name/lua.out" "$out/$name/tm.out" | head -n 10
        diff -u "$out/$name/lua.err.norm" "$out/$name/tm.err.norm" | head -n 10
    fi
    exit 0
fi

if [ $# -lt 1 ]; then
    echo "usage: sh tests/compat/run.sh <tam-moon-binary>" >&2
    exit 2
fi

tm_bin=$1
case $tm_bin in
    /*) ;;
    *) tm_bin=$PWD/$tm_bin ;;
esac
lua_cmd=${LUA:-lua}
lua_bin=$(command -v "$lua_cmd" 2>/dev/null || true)
if [ -z "$lua_bin" ] || [ ! -x "$lua_bin" ]; then
    echo "FAIL stock lua not found: $lua_cmd" >&2
    exit 1
fi
dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$dir/../.." && pwd)
tm_dir=$(dirname "$tm_bin")

# Ensure stock Lua 5.5 ffi/bit modules, FFI testlib, and native_mod exist.
make -s -C "$root" -f tools/lua-modules.mk modules || exit 1
TMF_TESTLIB=${TMF_TESTLIB:-$root/build/ffi/testlib.so}
if [ ! -f "$TMF_TESTLIB" ]; then
    make -s -C "$root" build/ffi/testlib.so || exit 1
fi
TMC_NATIVELIB=${TMC_NATIVELIB:-$tm_dir/compat}
if [ ! -f "$TMC_NATIVELIB/native_mod.so" ]; then
    if [ -f "$root/build/compat/native_mod.so" ]; then
        TMC_NATIVELIB="$root/build/compat"
    else
        make -s -C "$root" build/compat/native_mod.so || exit 1
        TMC_NATIVELIB="$root/build/compat"
    fi
fi
export TMF_TESTLIB

"$lua_bin" -e 'assert(_VERSION == "Lua 5.5")' || {
    echo "FAIL reference lua is not Lua 5.5" >&2
    exit 1
}

BASE_CPATH="$root/build/lua55/?.so;;"
export LUA_CPATH_5_5="$BASE_CPATH"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT INT TERM

passed=0
failed=0
lua_base=$(basename "$lua_bin")
tm_base=$(basename "$tm_bin")

# Normalize ONLY the exact runner executable path/basename prefix on diagnostic
# lines (unavoidable argv[0] difference in Lua's top-level error messages).
normalize_runner() {
    rbin=$1
    rbase=$2
    awk -v b="$rbin" -v bn="$rbase" '{
        if (index($0, b ":") == 1) {
            $0 = "<RUNNER>:" substr($0, length(b) + 2)
        } else if (index($0, bn ":") == 1) {
            $0 = "<RUNNER>:" substr($0, length(bn) + 2)
        }
        print
    }'
}

# Compare fixture directories created by two runs (manifest + byte-for-byte contents).
compare_trees() {
    ref_dir=$1
    got_dir=$2
    label=$3
    (cd "$ref_dir" && find . -type f | sort) >"$tmp/ref.files"
    (cd "$got_dir" && find . -type f | sort) >"$tmp/got.files"
    if ! cmp -s "$tmp/ref.files" "$tmp/got.files"; then
        echo "FAIL $label: file manifest differs"
        diff -u "$tmp/ref.files" "$tmp/got.files"
        return 1
    fi
    while IFS= read -r rel; do
        if ! cmp -s "$ref_dir/$rel" "$got_dir/$rel"; then
            echo "FAIL $label: file contents differ ($rel)"
            diff -u "$ref_dir/$rel" "$got_dir/$rel" | head -n 12
            return 1
        fi
    done <"$tmp/ref.files"
    return 0
}

# Run a shell command function for lua and tam-moon (off, on, always).
# Usage: check_case <name> <norm_mode: raw|err|both> <runner_fn> [extra args...]
# runner_fn receives: <runner_bin> <workdir> <mode_label> [extra args...]
check_case() {
    cname=$1
    norm=$2
    fn=$3
    shift 3
    cdir="$tmp/case_$cname"
    mkdir -p "$cdir"
    ok=1

    for tag in lua off on always; do
        wdir="$cdir/$tag/work"
        mkdir -p "$wdir"
        if [ "$tag" = lua ]; then
            rbin=$lua_bin
            rbase=$lua_base
            (unset TAM_MOON_JIT; "$fn" "$rbin" "$wdir" "$tag" "$@") \
                >"$cdir/$tag.out" 2>"$cdir/$tag.err"
            st=$?
        else
            rbin=$tm_bin
            rbase=$tm_base
            (TAM_MOON_JIT=$tag "$fn" "$rbin" "$wdir" "$tag" "$@") \
                >"$cdir/$tag.out" 2>"$cdir/$tag.err"
            st=$?
        fi
        printf '%s\n' "$st" >"$cdir/$tag.status"

        case $norm in
            raw)
                cp "$cdir/$tag.out" "$cdir/$tag.out.cmp"
                cp "$cdir/$tag.err" "$cdir/$tag.err.cmp"
                ;;
            err)
                cp "$cdir/$tag.out" "$cdir/$tag.out.cmp"
                normalize_runner "$rbin" "$rbase" <"$cdir/$tag.err" >"$cdir/$tag.err.cmp"
                ;;
            both)
                normalize_runner "$rbin" "$rbase" <"$cdir/$tag.out" >"$cdir/$tag.out.cmp"
                normalize_runner "$rbin" "$rbase" <"$cdir/$tag.err" >"$cdir/$tag.err.cmp"
                ;;
            timer)
                sed -E 's/[0-9]+\.[0-9]+s/<TIME>/g' "$cdir/$tag.out" >"$cdir/$tag.out.cmp"
                normalize_runner "$rbin" "$rbase" <"$cdir/$tag.err" >"$cdir/$tag.err.cmp"
                ;;
        esac
    done

    for tag in off on always; do
        if ! cmp -s "$cdir/lua.status" "$cdir/$tag.status"; then
            ok=0
            echo "FAIL $cname ($tag): exit status lua=$(cat "$cdir/lua.status") vs $tag=$(cat "$cdir/$tag.status")"
        fi
        if ! cmp -s "$cdir/lua.out.cmp" "$cdir/$tag.out.cmp"; then
            ok=0
            echo "FAIL $cname ($tag): stdout differs from stock lua"
            diff -u "$cdir/lua.out.cmp" "$cdir/$tag.out.cmp" | head -n 15
        fi
        if ! cmp -s "$cdir/lua.err.cmp" "$cdir/$tag.err.cmp"; then
            ok=0
            echo "FAIL $cname ($tag): stderr differs from stock lua"
            diff -u "$cdir/lua.err.cmp" "$cdir/$tag.err.cmp" | head -n 15
        fi
        if ! compare_trees "$cdir/lua/work" "$cdir/$tag/work" "$cname ($tag)"; then
            ok=0
        fi
    done

    if [ "$ok" -eq 1 ]; then
        passed=$((passed + 1))
    else
        failed=$((failed + 1))
    fi
}

# --- 1. CLI, invocation, shebangs, stdin, -e, -l, --, args, env, paths, cwd ---

fx="$tmp/fixtures"
mkdir -p "$fx/mods/pkg" "$fx/other_cwd"

cat >"$fx/a script.lua" <<'LUA'
print("script-ok", arg[0]:match("a script%.lua$"), arg[1], arg[2], arg[3], #arg)
LUA

cat >"$fx/exit7.lua" <<'LUA'
print("before-exit")
os.exit(7)
LUA

cat >"$fx/exitfalse.lua" <<'LUA'
os.exit(false, true)
LUA

cat >"$fx/syntax_err.lua" <<'LUA'
local x = (1 + )
LUA

cat >"$fx/runtime_err.lua" <<'LUA'
local function inner()
    error("kaboom")
end
inner()
LUA

cat >"$fx/shebang.lua" <<'LUA'
#!/usr/bin/env lua
local line = debug.getinfo(1, "l").currentline
print("shebang", line, arg[1], arg[2])
LUA
chmod +x "$fx/shebang.lua"

cat >"$fx/-dash.lua" <<'LUA'
print("dash-script", arg[1], arg[2])
LUA

cat >"$fx/mods/foo.lua" <<'LUA'
return { val = 42, name = "foo" }
LUA

cat >"$fx/mods/pkg/init.lua" <<'LUA'
return { kind = "pkg-init" }
LUA

cat >"$fx/mods/pkg/sub.lua" <<'LUA'
return { kind = "pkg-sub" }
LUA

cat >"$fx/init_file.lua" <<'LUA'
INIT_FROM_FILE = "loaded-from-at-file"
LUA

cat >"$fx/other_cwd/localmod.lua" <<'LUA'
return { where = "other_cwd" }
LUA

run_script_spaces() {
    "$1" "$fx/a script.lua" "two words" "" "-v"
}
check_case cli_script_spaces raw run_script_spaces

run_exit7() { "$1" "$fx/exit7.lua"; }
check_case cli_exit7 raw run_exit7

run_exitfalse() { "$1" "$fx/exitfalse.lua"; }
check_case cli_exitfalse raw run_exitfalse

run_missing_file() { "$1" "$fx/does_not_exist.lua"; }
check_case cli_missing_file err run_missing_file

run_syntax_err() { "$1" "$fx/syntax_err.lua"; }
check_case cli_syntax_err err run_syntax_err

run_runtime_err() { "$1" "$fx/runtime_err.lua"; }
check_case cli_runtime_err err run_runtime_err

# Kernel #! execution of the exact same executable script via per-runner PATH shim.
run_shebang_kernel() {
    shim="$2/../shim"
    mkdir -p "$shim"
    ln -sf "$1" "$shim/lua"
    PATH="$shim:$PATH" "$fx/shebang.lua" alpha "beta gamma"
}
check_case cli_shebang_kernel raw run_shebang_kernel

run_shebang_direct() { "$1" "$fx/shebang.lua" one two; }
check_case cli_shebang_direct raw run_shebang_direct

run_stdin_bare() {
    printf 'local s = 0; for i = 1, 300 do s = s + i end; print("stdin-bare", s)\n' | "$1"
}
check_case cli_stdin_bare raw run_stdin_bare

run_stdin_dash_args() {
    printf '#!/ignored/shebang\nprint("stdin-dash", arg[0], arg[1], arg[2], #arg)\n' | "$1" - first "sec ond"
}
check_case cli_stdin_dash_args raw run_stdin_dash_args

run_stdin_ioread() {
    printf 'hello\nworld\n' | "$1" -e 'print("read", io.read("a"):gsub("\n", "|"))'
}
check_case cli_stdin_ioread raw run_stdin_ioread

run_dash_e_multi() {
    "$1" -e 'X = 10' -e 'X = X + 5' -e 'print("e-multi", X)'
}
check_case cli_e_multi raw run_dash_e_multi

run_dash_e_before_script() {
    "$1" -e 'PRE = "before"' "$fx/a script.lua" p1 p2
}
check_case cli_e_before_script raw run_dash_e_before_script

run_dash_e_error_stops() {
    "$1" -e 'error("stop-early")' "$fx/a script.lua"
}
check_case cli_e_error_stops err run_dash_e_error_stops

run_dash_W() {
    "$1" -W -e 'warn("warn-visible")'
}
check_case cli_W err run_dash_W

run_dash_W_default_off() {
    "$1" -e 'warn("warn-hidden")'
}
check_case cli_W_default_off err run_dash_W_default_off

run_dash_l_order() {
    LUA_PATH_5_5="$fx/mods/?.lua;$fx/mods/?/init.lua;;" \
        "$1" -l foo -l p=pkg -l bit -l ffi \
        -e 'print("l-order", foo.val, p.kind, bit.band(7, 3), type(ffi.cdef))'
}
check_case cli_l_order raw run_dash_l_order

run_dash_l_missing() {
    "$1" -l no_such_module_xyz
}
check_case cli_l_missing err run_dash_l_missing

run_double_dash() {
    (cd "$fx" && "$1" -- -dash.lua --flag "a b")
}
check_case cli_double_dash raw run_double_dash

run_signal_sigterm() {
    "$1" -e 'local ffi = require("ffi"); ffi.cdef"int raise(int);"; ffi.C.raise(15)'
}
check_case cli_signal_sigterm raw run_signal_sigterm

run_env_init_inline() {
    LUA_INIT_5_5='INIT_VAR = "inline-55"' CUSTOM_ENV="ok-val" \
        "$1" -e 'print("init-inline", INIT_VAR, os.getenv("CUSTOM_ENV"))'
}
check_case env_init_inline raw run_env_init_inline

run_env_init_file() {
    LUA_INIT_5_5="@$fx/init_file.lua" \
        "$1" -e 'print("init-file", INIT_FROM_FILE)'
}
check_case env_init_file raw run_env_init_file

run_env_init_fallback() {
    (unset LUA_INIT_5_5; LUA_INIT='FALLBACK_INIT = "generic"' \
        "$1" -e 'print("init-fallback", FALLBACK_INIT)')
}
check_case env_init_fallback raw run_env_init_fallback

run_env_dash_E() {
    LUA_INIT_5_5='SHOULD_NOT_RUN = true' \
    LUA_PATH_5_5="$fx/mods/?.lua" \
        "$1" -E -e 'print("dash-E", SHOULD_NOT_RUN, package.searchpath("foo", package.path) == nil)'
}
check_case env_dash_E raw run_env_dash_E

run_paths_different_cwd() {
    (cd "$fx/other_cwd" && \
        LUA_PATH_5_5="$fx/mods/?.lua;$fx/mods/?/init.lua;;" \
        LUA_CPATH_5_5="$TMC_NATIVELIB/?.so;$BASE_CPATH" \
        "$1" -e '
            local foo = require("foo")
            local pkg = require("pkg")
            local sub = require("pkg.sub")
            local loc = require("localmod")
            local nm = require("native_mod")
            print("cwd-paths", foo.val, pkg.kind, sub.kind, loc.where, nm.add(20, 22))
        ')
}
check_case env_paths_different_cwd raw run_paths_different_cwd

# --- 2. Portable runtime compatibility scripts (tests/compat/*.lua) ---

run_compat_lua() {
    script=$4
    (cd "$2" && \
        LUA_CPATH_5_5="$TMC_NATIVELIB/?.so;$BASE_CPATH" \
        "$1" "$script")
}

for f in "$dir"/*.lua; do
    [ -e "$f" ] || continue
    base=$(basename "$f" .lua)
    check_case "compat_$base" raw run_compat_lua "$f"
    if [ "$(cat "$tmp/case_compat_$base/lua.status")" -ne 0 ]; then
        echo "FAIL compat_$base: non-zero exit $(cat "$tmp/case_compat_$base/lua.status")"
        failed=$((failed + 1))
    fi
done

# --- 3. P06 in-repo command parity (tools/make-timer.lua) ---

run_make_timer_ok() {
    (cd "$2" && unset TAM_MAKE_TIMING_FILE TAM_MAKE_STAGE_WAIT_FILE && \
        TIMING=1 "$1" "$root/tools/make-timer.lua" session "compat-sess" \
            "$1" "$root/tools/make-timer.lua" run "compat-stage" /usr/bin/true)
}
check_case p06_make_timer_ok timer run_make_timer_ok

run_make_timer_exit7() {
    (cd "$2" && unset TAM_MAKE_TIMING_FILE TAM_MAKE_STAGE_WAIT_FILE && \
        TIMING=1 "$1" "$root/tools/make-timer.lua" run "fail-stage" /bin/sh -c 'exit 7')
}
check_case p06_make_timer_exit7 timer run_make_timer_exit7

run_make_timer_wait() {
    (cd "$2" && unset TAM_MAKE_TIMING_FILE TAM_MAKE_STAGE_WAIT_FILE && \
        TIMING=1 "$1" "$root/tools/make-timer.lua" wait /usr/bin/true)
}
check_case p06_make_timer_wait timer run_make_timer_wait

# --- 4. Portable tests/programs/*.lua against stock Lua 5.5 ---
# lua-fixes.lua specifically tests the 11 post-5.5.1 upstream Lua fixes (B1)
# not yet present in unmodified Arch lua 5.5.1-1; it remains covered across all
# JIT modes by tests/compare.sh.

run_program_file() {
    script=$4
    (cd "$2" && "$1" "$script")
}

b1_documented=0
for f in "$root"/tests/programs/*.lua; do
    [ -e "$f" ] || continue
    base=$(basename "$f" .lua)
    if [ "$base" = "lua-fixes" ]; then
        b1_documented=$((b1_documented + 1))
        continue
    fi
    check_case "program_$base" err run_program_file "$f"
done

# --- 5. tests/luna/*.lua against stock Lua 5.5 (parallel) ---
# Documented baseline differences against unmodified Arch lua 5.5.1-1
# (all still verified across JIT off/on/always by tests/compare.sh):
# - B1 post-5.5.1 upstream Lua fixes (commit f762767):
#     818_sub_zero_after_and_or_55, 984_sub_zero_55 (-0.0 - 0)
#     853_numeric_for, 983_for_nan_55, 1008_numeric_for_prep (NaN numeric for)
# - Internal Proto struct size probe via collectgarbage("count") (+32 B for
#   two Protos holding jit/hot fields):
#     1025_gc_count_local_names
LUNA_KNOWN_DIFF="818_sub_zero_after_and_or_55 853_numeric_for 983_for_nan_55 984_sub_zero_55 1008_numeric_for_prep 1025_gc_count_local_names"

luna_out="$tmp/luna"
mkdir -p "$luna_out"
: >"$luna_out/bad"
find "$root/tests/luna" -name '*.lua' -exec realpath {} + | sort >"$luna_out/all"
cp "$luna_out/all" "$luna_out/list"
for name in ${SKIP:-} $LUNA_KNOWN_DIFF; do
    grep -v "/$name.lua\$" "$luna_out/list" >"$luna_out/rest" || true
    mv "$luna_out/rest" "$luna_out/list"
done
luna_total=$(wc -l <"$luna_out/list")
luna_skipped=$(($(wc -l <"$luna_out/all") - luna_total))

xargs -P "${JOBS:-$(nproc)}" -I '{}' \
    sh "$dir/run.sh" --luna-one "$lua_bin" "$tm_bin" "$luna_out" '{}' <"$luna_out/list"

luna_bad=$(sort -u "$luna_out/bad" | wc -l)
if [ "$luna_bad" -gt 0 ]; then
    failed=$((failed + luna_bad))
else
    passed=$((passed + luna_total))
fi

# --- 6. tam-moon extension controls & JIT compilation proof ---

ext_fail=0
check_ext() {
    ename=$1
    shift
    if ! "$@"; then
        echo "FAIL ext_$ename"
        ext_fail=$((ext_fail + 1))
    fi
}

check_ext joff sh -c '"$1" -joff -e "local on = jit.status(); assert(on == false)"' _ "$tm_bin"
check_ext jon sh -c '"$1" -jon -e "local on = jit.status(); assert(on == true)"' _ "$tm_bin"
check_ext jalways sh -c '"$1" -jalways -e "local on, st = jit.status(); assert(on == true and st.compiled >= 1)"' _ "$tm_bin"
check_ext jbad sh -c '! "$1" -jnotamode -e "print(1)" >/dev/null 2>&1' _ "$tm_bin"
check_ext env_jit sh -c 'TAM_MOON_JIT=off "$1" -e "assert(jit.status() == false)"' _ "$tm_bin"
check_ext env_E_ignores_jit sh -c 'TAM_MOON_JIT=off "$1" -E -e "assert(jit.status() == true)"' _ "$tm_bin"
check_ext jit_api sh -c '"$1" -jon -e "jit.off(); assert(jit.status() == false); jit.on(); assert(jit.status() == true)"' _ "$tm_bin"
check_ext version_banner sh -c '"$1" -v 2>&1 | grep -q "tam-moon " && "$1" -v 2>&1 | grep -q "Lua 5.5"' _ "$tm_bin"

# Record which tests/compat/*.lua cases actually compiled under -jon and -jalways.
compiled_summary=""
for f in "$dir"/*.lua; do
    [ -e "$f" ] || continue
    base=$(basename "$f" .lua)
    pdir="$tmp/probe_$base"
    mkdir -p "$pdir"
    c_on=$(cd "$pdir" && LUA_CPATH_5_5="$TMC_NATIVELIB/?.so;$BASE_CPATH" \
        "$tm_bin" -jon -e "assert(loadfile('$f'))(); io.stderr:write('COMPILED=' .. select(2, jit.status()).compiled .. '\n')" \
        >/dev/null 2>"$pdir/on.err" && sed -n 's/^COMPILED=//p' "$pdir/on.err" | tail -n 1)
    c_always=$(cd "$pdir" && LUA_CPATH_5_5="$TMC_NATIVELIB/?.so;$BASE_CPATH" \
        "$tm_bin" -jalways -e "assert(loadfile('$f'))(); io.stderr:write('COMPILED=' .. select(2, jit.status()).compiled .. '\n')" \
        >/dev/null 2>"$pdir/always.err" && sed -n 's/^COMPILED=//p' "$pdir/always.err" | tail -n 1)
    if [ -z "$c_on" ] || [ -z "$c_always" ] || [ "$c_on" -lt 1 ] || [ "$c_always" -lt 1 ]; then
        echo "FAIL compile_probe_$base: on=${c_on:-err} always=${c_always:-err}"
        ext_fail=$((ext_fail + 1))
    else
        compiled_summary="$compiled_summary $base(on=$c_on,always=$c_always)"
    fi
done

if [ "$ext_fail" -gt 0 ]; then
    failed=$((failed + ext_fail))
else
    passed=$((passed + 8))
fi

echo "compat compiled:$compiled_summary"
echo "compat: $passed passed, $failed failed, $luna_total luna compared ($luna_skipped documented/skipped: SKIP + 5 B1 + 1 Proto-size), $b1_documented B1 program exception (lua-fixes)"
[ "$failed" -eq 0 ]
