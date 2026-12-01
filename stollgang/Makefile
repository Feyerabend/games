CC       ?= cc
WASMCC   ?= clang
CFLAGS   ?= -std=c99 -O2 -Wall -Wextra
WASMFLAGS = --target=wasm32 -std=c99 -O2 -Wall -Wextra -ffreestanding -nostdlib \
            -mbulk-memory -Wl,--no-entry -Wl,-z,stack-size=131072

CORE = game.c map.c fov.c dmap.c screen.c
HDRS = rng.h map.h fov.h dmap.h game.h screen.h

all: stollgang.wasm stollgang.wasm.js test_core

stollgang.wasm: $(CORE) wasm.c $(HDRS)
	$(WASMCC) $(WASMFLAGS) -o $@ $(CORE) wasm.c

# The module as base64 in a script, so index.html works when opened
# straight from disk: browsers refuse fetch() on file:// but load scripts.
stollgang.wasm.js: stollgang.wasm
	printf 'window.STOLLGANG_WASM = "%s";\n' "$$(base64 < stollgang.wasm | tr -d '\n')" > $@

test_core: test_core.c $(CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_core.c $(CORE)

test: test_core
	./test_core

clean:
	rm -f stollgang.wasm stollgang.wasm.js test_core

.PHONY: all test clean
