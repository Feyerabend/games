CC       ?= cc
WASMCC   ?= clang
# no fused multiply-add: the same C must round the same way everywhere
COMMON    = -std=c99 -O2 -Wall -Wextra -ffp-contract=off -fno-math-errno
CFLAGS   ?= $(COMMON)
WASMFLAGS = --target=wasm32 $(COMMON) -ffreestanding -nostdlib \
            -mbulk-memory -Wl,--no-entry -Wl,-z,stack-size=262144

CORE = terrain.c flight.c game.c render.c
HDRS = rng.h mathx.h terrain.h flight.h game.h render.h

all: fjallpost.wasm fjallpost.wasm.js test_core

fjallpost.wasm: $(CORE) wasm.c $(HDRS)
	$(WASMCC) $(WASMFLAGS) -o $@ $(CORE) wasm.c

# The module as base64 in a script, so index.html works when opened
# straight from disk: browsers refuse fetch() on file:// but load scripts.
fjallpost.wasm.js: fjallpost.wasm
	printf 'window.FJALLPOST_WASM = "%s";\n' "$$(base64 < fjallpost.wasm | tr -d '\n')" > $@

test_core: test_core.c $(CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_core.c $(CORE) -lm

test: test_core
	./test_core

clean:
	rm -f fjallpost.wasm fjallpost.wasm.js test_core

.PHONY: all test clean
