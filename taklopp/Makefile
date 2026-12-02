CC       ?= cc
WASMCC   ?= clang
# no fused multiply-add: the same C must round the same way everywhere
COMMON    = -std=c99 -O2 -Wall -Wextra -ffp-contract=off -fno-math-errno
CFLAGS   ?= $(COMMON)
WASMFLAGS = --target=wasm32 $(COMMON) -ffreestanding -nostdlib \
            -mbulk-memory -Wl,--no-entry -Wl,-z,stack-size=262144

CORE = level.c player.c solve.c art.c game.c render.c
HDRS = rng.h level.h player.h solve.h art.h game.h render.h

all: taklopp.wasm taklopp.wasm.js test_core

taklopp.wasm: $(CORE) wasm.c $(HDRS)
	$(WASMCC) $(WASMFLAGS) -o $@ $(CORE) wasm.c

# The module as base64 in a script, so index.html works when opened
# straight from disk: browsers refuse fetch() on file:// but load scripts.
taklopp.wasm.js: taklopp.wasm
	printf 'window.TAKLOPP_WASM = "%s";\n' "$$(base64 < taklopp.wasm | tr -d '\n')" > $@

test_core: test_core.c $(CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_core.c $(CORE)

test: test_core
	./test_core

clean:
	rm -f taklopp.wasm taklopp.wasm.js test_core

.PHONY: all test clean
