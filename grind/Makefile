CC       ?= cc
WASMCC   ?= clang
# no fused multiply-add: the same C must round the same way everywhere
COMMON    = -std=c99 -O2 -Wall -Wextra -ffp-contract=off -fno-math-errno
CFLAGS   ?= $(COMMON)
WASMFLAGS = --target=wasm32 $(COMMON) -ffreestanding -nostdlib \
            -mbulk-memory -Wl,--no-entry -Wl,-z,stack-size=65536

CORE = machine.c render.c
HDRS = machine.h render.h

all: grind.wasm grind.wasm.js test_core

grind.wasm: $(CORE) wasm.c $(HDRS)
	$(WASMCC) $(WASMFLAGS) -o $@ $(CORE) wasm.c

# The module as base64 in a script, so index.html works when opened
# straight from disk: browsers refuse fetch() on file:// but load scripts.
grind.wasm.js: grind.wasm
	printf 'window.GRIND_WASM = "%s";\n' "$$(base64 < grind.wasm | tr -d '\n')" > $@

test_core: test_core.c $(CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_core.c $(CORE)

test: test_core
	./test_core

clean:
	rm -f grind.wasm grind.wasm.js test_core

.PHONY: all test clean
