CC       ?= cc
WASMCC   ?= clang
COMMON    = -std=c99 -O2 -Wall -Wextra -ffp-contract=off -fno-math-errno
CFLAGS   ?= $(COMMON)
WASMFLAGS = --target=wasm32 $(COMMON) -ffreestanding -nostdlib \
            -mbulk-memory -Wl,--no-entry -Wl,-z,stack-size=65536

CORE = board.c game.c
HDRS = board.h game.h

all: snoborg.wasm snoborg.wasm.js test_core

snoborg.wasm: $(CORE) wasm.c $(HDRS)
	$(WASMCC) $(WASMFLAGS) -o $@ $(CORE) wasm.c

# The module as base64 in a script, so index.html works when opened
# straight from disk: browsers refuse fetch() on file:// but load scripts.
snoborg.wasm.js: snoborg.wasm
	printf 'window.SNOBORG_WASM = "%s";\n' "$$(base64 < snoborg.wasm | tr -d '\n')" > $@

test_core: test_core.c $(CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_core.c $(CORE)

test: test_core
	./test_core

clean:
	rm -f snoborg.wasm snoborg.wasm.js test_core

.PHONY: all test clean
