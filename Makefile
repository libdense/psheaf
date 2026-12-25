CC       ?= gcc
CLANG    ?= clang
WASM_CC  ?= clang
NVCC     ?= nvcc
NVCC_CC  ?= clang-14
LEAN     ?= $(shell command -v lean 2>/dev/null || echo $(HOME)/.elan/bin/lean)
GLEAN    ?= $(shell command -v glean 2>/dev/null || echo $(HOME)/colony-workflows/glean/.build/toolchain/bin/glean)

LAW_INCS := build/psheaf_cohomology.inc build/psheaf_repair_hwm1.inc

CFLAGS   := -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -Iinclude -Ibuild
WFLAGS   := --target=wasm32 -Oz -msimd128 -mbulk-memory -fno-builtin -nostdlib -fvisibility=hidden -ffp-contract=off -Wall -Wextra -Werror -Iinclude -Ibuild -Wl,--strip-all
NVCC_FLAGS := -ccbin $(NVCC_CC) -O3 --fmad=false -Iinclude -Ibuild -Xptxas=-v,--warn-on-local-memory-usage,--warn-on-spills

.PHONY: all laws native wasm cuda lean test bench glean-true verify-glean-true verify-asan-ubsan verify-zero-fma verify-cuda-parity check-loc clean

all: laws native wasm

laws: $(LAW_INCS)

build/%.inc: law/%.lean
	@mkdir -p build receipts
	$(GLEAN) --law-cuda --opt --cuda-occ --seal-out receipts/seal_$*.json law/$*.lean > $@.tmp && mv -f $@.tmp $@

native: bin/psheaf

bin/psheaf: include/psheaf_abi.h src/psheaf_core.c $(LAW_INCS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -DPSHEAF_NATIVE_MAIN src/psheaf_core.c -o bin/psheaf.tmp && mv -f bin/psheaf.tmp bin/psheaf

wasm: wasm/psheaf.wasm

wasm/psheaf.wasm: include/psheaf_abi.h src/psheaf_core.c $(LAW_INCS)
	@mkdir -p wasm
	$(WASM_CC) $(WFLAGS) -Wl,--no-entry -Wl,--export-dynamic -Wl,--gc-sections src/psheaf_core.c -o wasm/psheaf.wasm.tmp && mv -f wasm/psheaf.wasm.tmp wasm/psheaf.wasm

cuda: bin/psheaf_gpu bin/psheaf_gpu_sm75.cubin

bin/psheaf_gpu: include/psheaf_abi.h cuda/psheaf_gpu.cu $(LAW_INCS)
	@mkdir -p bin
	$(NVCC) -arch=sm_86 $(NVCC_FLAGS) cuda/psheaf_gpu.cu -o bin/psheaf_gpu.tmp && mv -f bin/psheaf_gpu.tmp bin/psheaf_gpu

bin/psheaf_gpu_sm75.cubin: include/psheaf_abi.h cuda/psheaf_gpu.cu $(LAW_INCS)
	@mkdir -p bin
	$(NVCC) -arch=sm_75 -cubin $(NVCC_FLAGS) cuda/psheaf_gpu.cu -o bin/psheaf_gpu_sm75.cubin.tmp && mv -f bin/psheaf_gpu_sm75.cubin.tmp bin/psheaf_gpu_sm75.cubin

lean:
	$(LEAN) -DwarningAsError=true lean/PsheafProofs.lean

glean-true: verify-glean-true

verify-glean-true: include/psheaf_abi.h src/psheaf_core.c $(LAW_INCS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -DGLEAN_TRUE -DPSHEAF_NATIVE_MAIN src/psheaf_core.c -o bin/psheaf_glean_true
	@OUT=$$(./bin/psheaf_glean_true verify 2>&1); echo "$$OUT"; echo "$$OUT" | grep -q "and 0 of them were wrong"
	@rm -f bin/psheaf_glean_true

verify-asan-ubsan: include/psheaf_abi.h src/psheaf_core.c $(LAW_INCS)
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

test: laws native wasm verify-glean-true verify-asan-ubsan verify-zero-fma check-loc
	@./bin/psheaf verify
	@node bin/psheaf.mjs verify

bench: native wasm
	@./bin/psheaf bench --ops 100000
	@./bin/psheaf bench --ops 25000 --f65521
	@node bin/psheaf.mjs bench --ops 100000

clean:
	rm -f bin/psheaf bin/psheaf_gpu bin/psheaf_gpu_sm75.cubin bin/psheaf_asan bin/psheaf_glean_true wasm/psheaf.wasm $(LAW_INCS)
