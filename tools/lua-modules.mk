# Export the bundled libraries through Lua 5.5's normal C module loader.
modules := build/lua55
flags := -std=c17 -D_DEFAULT_SOURCE -O3 -Wall -Wextra -Wpedantic -fPIC \
         -shared -Isrc -Isrc/lua
headers := $(wildcard src/ffi/*.h src/lua/*.h) tools/lua-modules.mk

.PHONY: modules
modules: $(modules)/bit.so $(modules)/ffi.so

$(modules)/bit.so: src/ffi/bit.c $(headers)
	@mkdir -p $(@D)
	$(CC) $(flags) -Dtmf_openbit=luaopen_bit -o $@ $< -lm

$(modules)/ffi.so: $(filter-out src/ffi/bit.c,$(wildcard src/ffi/*.c)) $(headers)
	@mkdir -p $(@D)
	$(CC) $(flags) -Dtmf_openffi=luaopen_ffi -o $@ $(filter %.c,$^) -ldl -lm
