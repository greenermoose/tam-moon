# tam-moon: Lua 5.5 with a JIT.
#
#   make              build build/tam-moon
#   make test         run the tests
#   make sanitize     run the tests with internal checks and sanitizers
#   make bench        compare with plain Lua and LuaJIT
#   make install      install under PREFIX
#   make uninstall    remove what make install installed
#   make clean        remove build output

VERSION := $(shell cat VERSION)
PREFIX ?= $(HOME)/.local
DESTDIR ?=
CC ?= cc
LUAJIT ?= luajit
TIMING ?= 1
export TIMING

# The timer needs LuaJIT. Without it, stages run with no report.
HAVE_LUAJIT := $(shell command -v $(LUAJIT) 2>/dev/null)
MAKE_TIMER := $(if $(HAVE_LUAJIT),$(LUAJIT) $(CURDIR)/tools/make-timer.lua,)
RUN_SESSION = $(if $(MAKE_TIMER),$(MAKE_TIMER) session,sh -c 'shift; exec "$$@"' _)
RUN_STAGE = $(if $(MAKE_TIMER),$(MAKE_TIMER) run,sh -c 'shift; exec "$$@"' _)

# B is the output directory, so test builds do not disturb the real one.
B ?= build
OPT ?= -O2 -g
EXTRA ?=

# Look for modules where the distribution's lua looks.
LUA_PATHS = -DLUA_PATH_DEFAULT='"/usr/local/share/lua/5.5/?.lua;/usr/local/share/lua/5.5/?/init.lua;/usr/share/lua/5.5/?.lua;/usr/share/lua/5.5/?/init.lua;/usr/local/lib/lua/5.5/?.lua;/usr/local/lib/lua/5.5/?/init.lua;/usr/lib/lua/5.5/?.lua;/usr/lib/lua/5.5/?/init.lua;./?.lua;./?/init.lua"' \
	-DLUA_CPATH_DEFAULT='"/usr/local/lib/lua/5.5/?.so;/usr/lib/lua/5.5/?.so;/usr/local/lib/lua/5.5/loadall.so;/usr/lib/lua/5.5/loadall.so;./?.so"'
CPPFLAGS += -DTAM_MOON_VERSION='"$(VERSION)"' -DLUA_USE_LINUX -Isrc/lua -Isrc
# Lua keeps its upstream language standard and flags.
LUA_CFLAGS = -std=c99 -Wall -Wextra $(OPT) -fno-stack-protector -fno-common $(EXTRA)
LDFLAGS += -Wl,-E $(EXTRA)
LIBS = -lm -ldl

LUA_OBJS := $(patsubst src/lua/%.c,$(B)/lua/%.o,$(wildcard src/lua/*.c))
OBJS = $(LUA_OBJS)

.PHONY: all _all test _test sanitize _sanitize bench _bench install _install \
	uninstall _uninstall clean _clean binary

all:
	+@$(RUN_SESSION) "tam-moon: all" $(MAKE) --no-print-directory _all

_all:
	+@$(RUN_STAGE) "Build tam-moon" $(MAKE) --no-print-directory binary

binary: $(B)/tam-moon

$(B)/tam-moon: $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

$(B)/lua/%.o: src/lua/%.c Makefile VERSION
	@mkdir -p $(@D)
	$(CC) $(LUA_CFLAGS) $(CPPFLAGS) $(LUA_PATHS) -MMD -MP -c -o $@ $<

test:
	+@$(RUN_SESSION) "tam-moon: test" $(MAKE) --no-print-directory _test

_test:
	+@$(RUN_STAGE) "Build tam-moon" $(MAKE) --no-print-directory binary
	@$(RUN_STAGE) "Official Lua tests" sh tests/official.sh $(B)/tam-moon

# ltests.h turns on Lua's assertions and internal test library, and moves
# the stack and collects garbage at every opportunity.
CHECK_OPT = -O1 -g -DLUAI_ASSERT
ifeq ($(CHECK),1)
CPPFLAGS += -DLUA_USER_H='"ltests.h"'
endif
SAN = -fsanitize=address,undefined -fno-sanitize-recover=undefined

sanitize:
	+@$(RUN_SESSION) "tam-moon: sanitize" $(MAKE) --no-print-directory _sanitize

_sanitize:
	+@$(RUN_STAGE) "Build with assertions" $(MAKE) --no-print-directory B=build/check CHECK=1 OPT="$(CHECK_OPT)" binary
	@$(RUN_STAGE) "Official tests with assertions" sh tests/official.sh build/check/tam-moon
	+@$(RUN_STAGE) "Build with sanitizers" $(MAKE) --no-print-directory B=build/san OPT="$(CHECK_OPT)" EXTRA="$(SAN)" binary
	@$(RUN_STAGE) "Official tests with sanitizers" sh tests/official.sh build/san/tam-moon

bench:
	+@$(RUN_SESSION) "tam-moon: bench" $(MAKE) --no-print-directory _bench

_bench:
	+@$(RUN_STAGE) "Build tam-moon" $(MAKE) --no-print-directory binary
	@$(RUN_STAGE) "Benchmarks" $(B)/tam-moon tests/bench/run.lua $(B)/tam-moon lua5.5 $(LUAJIT)

install:
	+@$(RUN_SESSION) "tam-moon: install" $(MAKE) --no-print-directory _install

_install:
	+@$(RUN_STAGE) "Build tam-moon" $(MAKE) --no-print-directory binary
	@$(RUN_STAGE) "Install" install -D -m 755 $(B)/tam-moon $(DESTDIR)$(PREFIX)/bin/tam-moon

uninstall:
	+@$(RUN_SESSION) "tam-moon: uninstall" $(MAKE) --no-print-directory _uninstall

_uninstall:
	@$(RUN_STAGE) "Uninstall" rm -f $(DESTDIR)$(PREFIX)/bin/tam-moon

clean:
	+@$(RUN_SESSION) "tam-moon: clean" $(MAKE) --no-print-directory _clean

_clean:
	@$(RUN_STAGE) "Remove build output" rm -rf build

-include $(OBJS:.o=.d)
