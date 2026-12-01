CC       ?= cc
WASMCC   ?= clang
CFLAGS   ?= -std=c99 -O2 -Wall -Wextra
WASMFLAGS = --target=wasm32 -std=c99 -O2 -Wall -Wextra -ffreestanding -nostdlib \
            -mbulk-memory -Wl,--no-entry -Wl,-z,stack-size=65536

CORE = game.c view.c model.c
HDRS = vec.h model.h view.h game.h

all: tradrymd.wasm tradrymd.wasm.js test_core

tradrymd.wasm: $(CORE) wasm.c $(HDRS)
	$(WASMCC) $(WASMFLAGS) -o $@ $(CORE) wasm.c

# The same module as base64 in a script, so index.html also works when
# opened straight from disk: browsers refuse fetch() on file:// but still
# load <script src>.
tradrymd.wasm.js: tradrymd.wasm
	printf 'window.TRADRYMD_WASM = "%s";\n' "$$(base64 < tradrymd.wasm | tr -d '\n')" > $@

test_core: test_core.c $(CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_core.c $(CORE) -lm

test: test_core
	./test_core

# Not needed to play; handy when the page should fetch tradrymd.wasm itself.
serve: tradrymd.wasm
	@echo "http://localhost:8000/"
	python3 -m http.server 8000

clean:
	rm -f tradrymd.wasm tradrymd.wasm.js test_core

.PHONY: all test serve clean
