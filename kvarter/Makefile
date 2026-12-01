CC       ?= cc
WASMCC   ?= clang
CFLAGS   ?= -std=c99 -O2 -Wall -Wextra
WASMFLAGS = --target=wasm32 -std=c99 -O2 -Wall -Wextra -ffreestanding -nostdlib \
            -mbulk-memory -Wl,--no-entry -Wl,-z,stack-size=131072

CORE = city.c raster.c draw.c anim.c
HDRS = rng.h city.h raster.h draw.h anim.h

all: kvarter.wasm kvarter.wasm.js test_core

kvarter.wasm: $(CORE) wasm.c $(HDRS)
	$(WASMCC) $(WASMFLAGS) -o $@ $(CORE) wasm.c

# The module as base64 in a script, so index.html works when opened
# straight from disk: browsers refuse fetch() on file:// but load scripts.
kvarter.wasm.js: kvarter.wasm
	printf 'window.KVARTER_WASM = "%s";\n' "$$(base64 < kvarter.wasm | tr -d '\n')" > $@

test_core: test_core.c $(CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_core.c $(CORE)

test: test_core
	./test_core

clean:
	rm -f kvarter.wasm kvarter.wasm.js test_core

.PHONY: all test clean
