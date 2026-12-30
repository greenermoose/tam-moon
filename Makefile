# tam-moon: Lua 5.5 with a JIT.
#
#   make              build build/tam-moon
#   make test         run the tests
#   make sanitize     run the tests with internal checks and sanitizers
#   make bench        compare with Lua 5.5
#   make install      install under PREFIX
#   make uninstall    remove what make install installed
#   make clean        remove build output

VERSION := $(shell cat VERSION)
PREFIX ?= $(HOME)/.local
LUA_CMODDIR ?= $(PREFIX)/lib/lua/5.5
DESTDIR ?=
CC ?= cc
LUA ?= lua5.5
TIMING ?= 1
export TIMING

# Build the stock Lua modules before starting a timed session.
# Cleaning and uninstalling must also work without a previous build.
LUA_ENV = env LUA_CPATH_5_5="$(CURDIR)/build/lua55/?.so;;"
HAVE_LUA := $(shell command -v $(LUA) 2>/dev/null)
MAKE_TIMER = $(if $(HAVE_LUA),$(LUA) -e 'package.cpath="$(CURDIR)/build/lua55/?.so;"..package.cpath' $(CURDIR)/tools/make-timer.lua,)
RUN_SESSION = $(if $(MAKE_TIMER),$(MAKE_TIMER) session,sh -c 'shift; exec "$$@"' _)
RUN_STAGE = $(if $(MAKE_TIMER),$(MAKE_TIMER) run,sh -c 'shift; exec "$$@"' _)
RUN_EACH     = $(if $(MAKE_TIMER),$(MAKE_TIMER) each,sh -c 'shift; for c; do sh -c "$$c" || exit 1; done' _)
# Build stages use every CPU, or share the jobs of an outer "make -j".
JOBS        ?= $(shell nproc)
PAR          = $(if $(findstring jobserver,$(MAKEFLAGS)),,-j$(JOBS))

# B is the output directory, so test builds do not disturb the real one.
B ?= build
OPT ?= -O3 -g
EXTRA ?=

# Look for modules where the distribution's lua looks.
LUA_PATHS = -DLUA_PATH_DEFAULT='"/usr/local/share/lua/5.5/?.lua;/usr/local/share/lua/5.5/?/init.lua;/usr/share/lua/5.5/?.lua;/usr/share/lua/5.5/?/init.lua;/usr/local/lib/lua/5.5/?.lua;/usr/local/lib/lua/5.5/?/init.lua;/usr/lib/lua/5.5/?.lua;/usr/lib/lua/5.5/?/init.lua;./?.lua;./?/init.lua"' \
	-DLUA_CPATH_DEFAULT='"/usr/local/lib/lua/5.5/?.so;/usr/lib/lua/5.5/?.so;/usr/local/lib/lua/5.5/loadall.so;/usr/lib/lua/5.5/loadall.so;./?.so"'
CPPFLAGS += -DTAM_MOON_VERSION='"$(VERSION)"' -DLUA_USE_LINUX -Isrc/lua -Isrc
# Lua keeps its upstream language standard and flags.
LUA_CFLAGS = -std=c99 -fno-plt -fno-semantic-interposition -Wall -Wextra $(OPT) -fno-stack-protector -fno-common $(EXTRA)
# Our own C follows the Tamlinux C standard.
JIT_CFLAGS = -std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Wpedantic $(OPT) -fno-common $(EXTRA)
LDFLAGS += -Wl,-E $(EXTRA)
LIBS = -lm -ldl

LUA_OBJS := $(patsubst src/lua/%.c,$(B)/lua/%.o,$(wildcard src/lua/*.c))
JIT_OBJS = $(B)/jit/tmj.o $(B)/jit/tmj_helpers.o $(B)/jit/tmj_x64.o $(B)/jit/tmj_loop_x64.o
FFI_OBJS := $(patsubst src/ffi/%.c,$(B)/ffi/%.o,$(wildcard src/ffi/*.c))
OBJS = $(LUA_OBJS) $(JIT_OBJS) $(FFI_OBJS)
# A plain Lua, built first, runs DynASM.
HOST_OBJS := $(patsubst src/lua/%.c,$(B)/host/%.o,$(filter-out src/lua/ltests.c,$(wildcard src/lua/*.c))) $(B)/host/tmj.o

.PHONY: all _all test _test sanitize _sanitize bench _bench install _install \
	uninstall _uninstall clean _clean binary

all:
	+@$(RUN_SESSION) "tam-moon: all" $(MAKE) --no-print-directory _all

_all:
	+@$(RUN_STAGE) "Build tam-moon" $(MAKE) $(PAR) --no-print-directory binary

include tools/lua-modules.mk
all test sanitize bench install: modules
clean _clean uninstall _uninstall: MAKE_TIMER :=

binary: $(B)/tam-moon

$(B)/tam-moon: $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

# Only the CLI and JIT version query use TAM_MOON_VERSION.
$(B)/lua/lua.o $(B)/jit/tmj.o $(B)/host/lua.o $(B)/host/tmj.o: VERSION

$(B)/lua/%.o: src/lua/%.c Makefile
	@mkdir -p $(@D)
	$(CC) $(LUA_CFLAGS) $(CPPFLAGS) $(LUA_PATHS) -MMD -MP -c -o $@ $<

$(B)/ffi/%.o: src/ffi/%.c Makefile
	@mkdir -p $(@D)
	$(CC) $(JIT_CFLAGS) $(CPPFLAGS) -MMD -MP -c -o $@ $<

# A C program that checks the call and callback code without Lua.
$(B)/ffi/calltest: tests/ffi/call.c src/ffi/x64.c src/ffi/arm64.c src/ffi/call.h Makefile
	@mkdir -p $(@D)
	$(CC) $(JIT_CFLAGS) -Isrc -o $@ tests/ffi/call.c src/ffi/x64.c src/ffi/arm64.c

# The shared library the FFI tests load through TMF_TESTLIB. It is
# built without sanitizer flags in every mode, so the sanitizer run
# loads the same plain library into the instrumented binary.
$(B)/ffi/testlib.so: tests/ffi/testlib.c Makefile
	@mkdir -p $(@D)
	$(CC) $(JIT_CFLAGS) -fPIC -shared -o $@ tests/ffi/testlib.c

# Plain native Lua 5.5 C module loaded by tests/compat/run.sh under both
# stock lua and tam-moon (including sanitizer builds).
$(B)/compat/native_mod.so: tests/compat/native_mod.c Makefile
	@mkdir -p $(@D)
	$(CC) $(JIT_CFLAGS) -Isrc/lua -fPIC -shared -o $@ tests/compat/native_mod.c

$(B)/jit/%.o: src/jit/%.c Makefile
	@mkdir -p $(@D)
	$(CC) $(JIT_CFLAGS) $(CPPFLAGS) -MMD -MP -c -o $@ $<

# By design, DynASM offsets null buffer pointers and writes machine code
# unaligned, which x86 allows. It also expects int to wrap around.
DYNASM_CFLAGS = -Wno-unused-function -fwrapv
ifneq ($(findstring sanitize,$(EXTRA)),)
DYNASM_CFLAGS += -fno-sanitize=pointer-overflow,alignment
endif

.SECONDARY: $(B)/jit/tmj_x64.c $(B)/jit/tmj_loop_x64.c

$(B)/jit/%_x64.o: $(B)/jit/%_x64.c Makefile
	$(CC) $(JIT_CFLAGS) $(DYNASM_CFLAGS) $(CPPFLAGS) -MMD -MP -c -o $@ $<

$(B)/jit/%_x64.c: src/jit/%_x64.dasc src/jit/tmj_x64.inc $(wildcard src/dynasm/*.lua) $(B)/host/lua
	@mkdir -p $(@D)
	LUA_PATH="src/dynasm/?.lua" $(B)/host/lua src/dynasm/dynasm.lua -I src/jit -o $@ $<

$(B)/host/lua: $(HOST_OBJS)
	$(CC) -Wl,-E -o $@ $(HOST_OBJS) $(LIBS)

$(B)/host/%.o: src/lua/%.c Makefile
	@mkdir -p $(@D)
	$(CC) -std=c99 -O1 -DTMJ_DISABLE -DTAM_MOON_VERSION='"$(VERSION)"' -DLUA_USE_LINUX -Isrc/lua -Isrc -MMD -MP -c -o $@ $<

$(B)/host/tmj.o: src/jit/tmj.c Makefile
	@mkdir -p $(@D)
	$(CC) -std=c17 -O1 -DTMJ_DISABLE -DTAM_MOON_VERSION='"$(VERSION)"' -Isrc/lua -Isrc -MMD -MP -c -o $@ $<

# Takes five minutes, most of it filling a million stack slots.
SLOW = 1012_stack_edge_errors
LIB_ENV = LUA="$(LUA)" TMF_TESTLIB=$(CURDIR)/$(B)/ffi/testlib.so TMC_NATIVELIB=$(CURDIR)/$(B)/compat

test:
	+@$(RUN_SESSION) "tam-moon: test" $(MAKE) --no-print-directory _test

_test:
	+@$(RUN_STAGE) "Build tam-moon" $(MAKE) $(PAR) --no-print-directory binary
	+@$(RUN_STAGE) "Build test helpers" $(MAKE) $(PAR) --no-print-directory $(B)/ffi/calltest $(B)/ffi/testlib.so $(B)/compat/native_mod.so
	@$(RUN_STAGE) "Stock Lua modules" $(MAKE) --no-print-directory -f tools/lua-modules.mk modules
	@$(LIB_ENV) $(RUN_EACH) "Checks" \
		"sh tests/official.sh $(B)/tam-moon off" \
		"sh tests/official.sh $(B)/tam-moon on" \
		"sh tests/official.sh $(B)/tam-moon always" \
		$(B)/ffi/calltest \
		"sh tests/ffi/run.sh $(B)/tam-moon" \
		"$(B)/tam-moon tests/tools/habits.lua $(B)/tam-moon" \
		"sh tests/tools/compare-script.sh" \
		"sh tests/compat/run.sh $(B)/tam-moon" \
		"sh tests/install/run.sh"
	@$(RUN_STAGE) "Compare with stock Lua and between JIT modes" env LUA="$(LUA)" SKIP="$(SLOW)" sh tests/compare.sh $(B)/tam-moon tests/programs tests/luna

# ltests.h turns on Lua's assertions and internal test library, and moves
# the stack and collects garbage at every opportunity.
CHECK_OPT = -O1 -g
ifeq ($(CHECK),1)
CPPFLAGS += -DLUA_USER_H='"ltests.h"'
endif
# Lua 5.5.1 itself breaks its stack assertion in this program, with the JIT
# off too: luaL_argerror pushes two values before it checks for room. They
# fit in the spare slots every Lua stack has. "make test" runs it.
SAN_SKIP = $(SLOW) 1013_unpack_at_the_limit
SAN = -fsanitize=address,undefined -fno-sanitize-recover=undefined

sanitize:
	+@$(RUN_SESSION) "tam-moon: sanitize" $(MAKE) --no-print-directory _sanitize

_sanitize:
	+@$(RUN_STAGE) "Build with assertions" $(MAKE) $(PAR) --no-print-directory B=build/check CHECK=1 OPT="$(CHECK_OPT)" binary
	@$(RUN_EACH) "Assertions, JIT on and always" "sh tests/official.sh build/check/tam-moon on" "sh tests/official.sh build/check/tam-moon always"
	+@$(RUN_STAGE) "Build with sanitizers" $(MAKE) $(PAR) --no-print-directory B=build/san OPT="$(CHECK_OPT) -DLUAI_ASSERT" EXTRA="$(SAN)" binary
	@$(RUN_STAGE) "Sanitizers, JIT always" sh tests/official.sh build/san/tam-moon always
	+@$(RUN_STAGE) "Sanitizers, C calls and callbacks" sh -c '$(MAKE) --no-print-directory B=build/san OPT="$(CHECK_OPT)" EXTRA="$(SAN)" build/san/ffi/calltest && build/san/ffi/calltest'
	@$(RUN_STAGE) "Sanitizers, compare JIT modes" env ASAN_OPTIONS=allocator_may_return_null=1:log_path=$(CURDIR)/build/san/asan LUA="$(LUA)" SKIP="$(SAN_SKIP)" sh tests/compare.sh build/san/tam-moon tests/programs tests/luna
	@$(RUN_STAGE) "FFI test library" $(MAKE) --no-print-directory build/ffi/testlib.so
	# Bound ASan's freed-chunk quarantine so tests/ffi/r1.lua's VmRSS
	# leak check sees released memory instead of 100+ MB of quarantined
	# allocations; LeakSanitizer still checks for real leaks at exit.
	@$(RUN_STAGE) "FFI with sanitizers" env ASAN_OPTIONS=quarantine_size_mb=1:thread_local_quarantine_size_kb=256 TMF_TESTLIB=$(CURDIR)/build/ffi/testlib.so sh tests/ffi/run.sh build/san/tam-moon
	@$(RUN_STAGE) "Compat native module" $(MAKE) --no-print-directory build/compat/native_mod.so
	@$(RUN_STAGE) "Stock Lua compatibility with sanitizers" env LUA="$(LUA)" ASAN_OPTIONS=allocator_may_return_null=1:quarantine_size_mb=1:thread_local_quarantine_size_kb=256:log_path=$(CURDIR)/build/san/asan TMF_TESTLIB=$(CURDIR)/build/ffi/testlib.so TMC_NATIVELIB=$(CURDIR)/build/compat sh tests/compat/run.sh build/san/tam-moon

bench:
	+@$(RUN_SESSION) "tam-moon: bench" $(MAKE) --no-print-directory _bench

_bench:
	+@$(RUN_STAGE) "Build tam-moon" $(MAKE) $(PAR) --no-print-directory binary
	@$(RUN_STAGE) "Benchmarks" $(LUA_ENV) $(B)/tam-moon tests/bench/run.lua $(B)/tam-moon $(LUA)

install:
	+@$(RUN_SESSION) "tam-moon: install" $(MAKE) --no-print-directory _install

_install:
	+@$(RUN_STAGE) "Build tam-moon" $(MAKE) $(PAR) --no-print-directory binary
	@$(RUN_STAGE) "Install" sh -c 'install -D -m 755 "$$1" "$$4/bin/tam-moon" && install -D -m 755 "$$2" "$$5/ffi.so" && install -D -m 755 "$$3" "$$5/bit.so"' _ "$(B)/tam-moon" "$(modules)/ffi.so" "$(modules)/bit.so" "$(DESTDIR)$(PREFIX)" "$(DESTDIR)$(LUA_CMODDIR)"

uninstall:
	+@$(RUN_SESSION) "tam-moon: uninstall" $(MAKE) --no-print-directory _uninstall

_uninstall:
	@$(RUN_STAGE) "Uninstall" rm -f "$(DESTDIR)$(PREFIX)/bin/tam-moon" "$(DESTDIR)$(LUA_CMODDIR)/ffi.so" "$(DESTDIR)$(LUA_CMODDIR)/bit.so"

clean:
	+@$(RUN_SESSION) "tam-moon: clean" $(MAKE) --no-print-directory _clean

_clean:
	@$(RUN_STAGE) "Remove build output" rm -rf build

-include $(OBJS:.o=.d) $(HOST_OBJS:.o=.d)
