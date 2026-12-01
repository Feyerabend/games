CC       ?= cc
WASMCC   ?= clang
CFLAGS   ?= -std=c99 -O2 -Wall -Wextra
WASMFLAGS = --target=wasm32 -std=c99 -O2 -Wall -Wextra -ffreestanding -nostdlib \
            -mbulk-memory -Wl,--no-entry -Wl,-z,stack-size=65536

CORE = game.c view.c model.c
HDRS = vec.h model.h view.h game.h

all: tradrymd.wasm test_core

tradrymd.wasm: $(CORE) wasm.c $(HDRS)
	$(WASMCC) $(WASMFLAGS) -o $@ $(CORE) wasm.c

test_core: test_core.c $(CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_core.c $(CORE) -lm

test: test_core
	./test_core

# The page loads the module with fetch(), which needs http, not file://.
serve: tradrymd.wasm
	@echo "http://localhost:8000/"
	python3 -m http.server 8000

clean:
	rm -f tradrymd.wasm test_core

.PHONY: all test serve clean
