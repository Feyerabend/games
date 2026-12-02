CC       ?= cc
WASMCC   ?= clang
# no fused multiply-add: the same C must round the same way everywhere
COMMON    = -std=c99 -O2 -Wall -Wextra -ffp-contract=off -fno-math-errno
CFLAGS   ?= $(COMMON)
WASMFLAGS = --target=wasm32 $(COMMON) -ffreestanding -nostdlib \
            -mbulk-memory -Wl,--no-entry -Wl,-z,stack-size=262144

CORE = track.c car.c race.c raster.c sprites.c road.c
HDRS = rng.h mathx.h track.h car.h race.h raster.h sprites.h road.h

all: serpentin.wasm serpentin.wasm.js test_core

serpentin.wasm: $(CORE) wasm.c $(HDRS)
	$(WASMCC) $(WASMFLAGS) -o $@ $(CORE) wasm.c

# The module as base64 in a script, so index.html works when opened
# straight from disk: browsers refuse fetch() on file:// but load scripts.
serpentin.wasm.js: serpentin.wasm
	printf 'window.SERPENTIN_WASM = "%s";\n' "$$(base64 < serpentin.wasm | tr -d '\n')" > $@

test_core: test_core.c $(CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_core.c $(CORE)

test: test_core
	./test_core

clean:
	rm -f serpentin.wasm serpentin.wasm.js test_core

.PHONY: all test clean
