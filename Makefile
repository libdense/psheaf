CC       ?= gcc
CLANG    ?= clang
WASM_CC  ?= clang
NVCC     ?= nvcc
NVCC_CC  ?= clang-14
LEAN     ?= lean

CFLAGS   := -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off
WFLAGS   := --target=wasm32 -Oz -msimd128 -mbulk-memory -fno-builtin -nostdlib -fvisibility=hidden -ffp-contract=off -Wall -Wextra -Werror -Wl,--strip-all

.PHONY: all native wasm cuda lean test bench verify-asan-ubsan verify-zero-fma verify-cuda-parity check-loc clean

all: native wasm

native: bin/psheaf

bin/psheaf: include/psheaf_abi.h src/psheaf_core.c
	@mkdir -p bin
	$(CC) $(CFLAGS) -DPSHEAF_NATIVE_MAIN src/psheaf_core.c -o bin/psheaf.tmp && mv -f bin/psheaf.tmp bin/psheaf

wasm: wasm/psheaf.wasm

wasm/psheaf.wasm: include/psheaf_abi.h src/psheaf_core.c
	@mkdir -p wasm
	$(WASM_CC) $(WFLAGS) -Wl,--no-entry -Wl,--export-dynamic -Wl,--gc-sections src/psheaf_core.c -o wasm/psheaf.wasm.tmp && mv -f wasm/psheaf.wasm.tmp wasm/psheaf.wasm

cuda: bin/psheaf_gpu

bin/psheaf_gpu: include/psheaf_abi.h cuda/psheaf_gpu.cu
	@mkdir -p bin
	$(NVCC) -ccbin $(NVCC_CC) -arch=sm_86 -O3 --fmad=false -I include -Xptxas=-v,--warn-on-local-memory-usage,--warn-on-spills cuda/psheaf_gpu.cu -o bin/psheaf_gpu.tmp && mv -f bin/psheaf_gpu.tmp bin/psheaf_gpu

lean:
	$(LEAN) -DwarningAsError=true lean/PsheafProofs.lean

verify-asan-ubsan: include/psheaf_abi.h src/psheaf_core.c
	$(CLANG) $(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=all -DPSHEAF_NATIVE_MAIN src/psheaf_core.c -o bin/psheaf_asan
	./bin/psheaf_asan verify
	rm -f bin/psheaf_asan

verify-zero-fma: bin/psheaf
	@! objdump -d bin/psheaf | grep -qE '\b(v?fmadd|v?fmsub|v?fnmadd|v?fnmsub)'
	@! ldd bin/psheaf | grep -q 'libm\.so'
	@echo "CPU zero-FMA and zero-libm gates PASS"

verify-cuda-parity: bin/psheaf_gpu
	./bin/psheaf_gpu 4194304

check-loc:
	@LOC=$$(wc -l < src/psheaf_core.c); echo "psheaf_core.c LOC=$$LOC (budget <= 1100)"; test "$$LOC" -le 1100

test: native wasm verify-asan-ubsan verify-zero-fma check-loc
	@./bin/psheaf verify
	@node bin/psheaf.mjs verify

bench: native wasm
	@./bin/psheaf bench --ops 100000
	@./bin/psheaf bench --ops 25000 --f65521
	@node bin/psheaf.mjs bench --ops 100000

clean:
	rm -f bin/psheaf bin/psheaf_gpu bin/psheaf_asan wasm/psheaf.wasm
