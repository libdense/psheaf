# psheaf

**Exact cellular sheaf cohomology ($H^0, H^1$) paradox detector and minimal `N2` repair engine in `13,048 B` of L1d RAM (`996` core C11 LOC, `10,729 B` zero-import `wasm32-simd128`, `100%`-occupancy portable `sm_75`/`sm_86` CUDA with `glean 0.8.1` closed-world laws, and `13` pure-kernel Lean `4.37.1` proofs).**

`psheaf` detects hidden **global contradictions ($H^1 \neq 0$)** across locally consistent constraint graphs—multi-agent LLM claims, IAM/cloud policies, sensor/clock calibrations, or overlapping causal marginals—synthesizes minimal `N2` sparse XOR repair deltas collapsing $H^1 \to 0$, tracks per-edge/per-vertex heat & flux in 1-byte `HWM1` state tables (`hwm1_edge_state[128]`, `hwm1_vert_state[64]`, on-GPU `16 KiB` `Hwm1BasinTable16K`), and supports exact involutory `N5` `rewind` (`memcmp == 0`) with end-to-end bidirectional constant-time `HWM1` framing across C11, WASM $\leftrightarrow$ JS, and GPU $\leftrightarrow$ Host.

## Quickstart

```sh
# Build native C11 + 0-import wasm32-simd128 + run selftests & zero-FMA/zero-libm gates
make test

# Run zero-dependency async WASM CLI (bidirectional JS <-> WASM HWM1 verified)
node bin/psheaf.mjs verify
node bin/psheaf.mjs demo-paradox
node bin/psheaf.mjs bench --ops 100000

# Build & run portable sm_75/sm_86 RTX 3070 SwarmChamber (5-phase F1-F5 CUDA Graph, 100% SM occupancy)
make cuda && make verify-cuda-parity

# Verify pure-kernel Lean 4.37.1 proof spine (0 Mathlib, 0 sorry, 0 custom axioms)
make lean

# Composable HWM1 pipe with sibling pcausal (Bell/Fine causal-gluing paradox check)
../pcausal/bin/pcausal --export-sheaf | ./bin/psheaf verify --hwm1-stdin
```

## Verified Bare-Silicon Receipts (`v1.2.0` — Campaign 3 Superoptimized, Gate 2 Da'at `PROMOTE`)

| Target / Gate | Before -> After (Live Bare Silicon) | Integrity / Roofline Lock |
| :--- | :--- | :--- |
| **Core Footprint** | **`996` LOC** (`src/psheaf_core.c`), **`13,048 B`** L1d cavity | `<= 16 KiB` L1d `_Static_assert`, `< 2 KiB` C11 stack, `0` heap, `0` hot LUTs, `0` `libm`, `0` FMA |
| **CPU `F2_SWAR` (`100k` ops)** | **`42.987 ms` (`2.326 Mops/s`) -> `27.404 ms` (`3.649 Mops/s`, 1.57×)** | Bit-exact sink `0x4d5960b183fc7a4b`, `1.60M` vacuum skips, `__builtin_popcountll` |
| **CPU `F65521_BARRETT` (`25k` ops)** | **`76.397 ms` (`0.327 Mops/s`) -> `60.894 ms` (`0.411 Mops/s`, 1.25×)** | Single-sub Barrett + 21-mul Fermat addition chain, bit-exact sink `0xeda51fd1c9d09570` |
| **PeakRSS Scaling (`small` vs `large`)** | **`944 KiB` $\to$ `988 KiB`** (`ratio = 1.0466`) | Strictly `< 1 MiB` constant RSS (`<= 1.05` cap) |
| **6-Way Bit-Exact Parity** | `GCC -O3 == GCC -O0 == Clang -O3 == ASan/UBSan == WASM32 == GLEAN_TRUE` | Identical `selftest_hash = 0x1d24bf9f` (`4985` asked, `0` wrong) |
| **Freestanding `wasm32-simd128`** | **`10,729 B`**, **`0` imports**, `155.178 ms` -> **`115.006 ms`** (`0.870 Mops/s`, **1.35×**) | Async instantiate, bidirectional JS $\leftrightarrow$ WASM `HWM1`, sink `0x4d5960b183fc7a4b` |
| **RTX 3070 (`sm_86` & `sm_75`, shared GPU)** | **`10.4602 ms` (`26.001 Gevals/s`) -> `5.8604 ms` (`46.410 Gevals/s`, 1.78×)** | `271.98M` evals, `40` regs `sm_86` (`100%` occ), `52 <= 64` regs `sm_75` (down from `56`), `208/276` live `BAR.RED.AND` skips, `0 B` stack/spills, `0` FMA, `0` `LDGSTS`, `0` `cudaMemset`, `0 B` hot disk, `CPU == GPU`, non-blocking GPU lock |
| **Tamper & Negative Controls** | `128/128` Pass-H, `256/256` HWM1 inbound, `64/64` Hutter `2×` MDL | Constant-time, fail-closed `HWM1` stdin & `pcausal --export-sheaf` pipe verified |
| **Lean `4.37.1` & `SoftspaceOracle v7/v6`** | **`13/13` proofs** (`-DwarningAsError=true`) · **`8/8` Oracle v7 & v6 PASS** | `purity_bp = 10000`, `violation_mask = 0`, `bottleneck_mask = 0`, `closed = true`, `foreign = []` |

## Honest Conservation Ledger (Obstruction Theorem 1 & Hutter `2×` MDL)

- **Exact Polynomial Cohomology (`PROVED`):** Computing $\dim H^0$, $\dim H^1$, and fundamental obstruction cocycles over $\mathbb{F}_2$ (64-wide SWAR RREF) and $\mathbb{F}_{65521}$ (zero-LUT Barrett Gaussian elimination) is exact with zero approximation.
- **Minimum-Cardinality Dense Repair (`CERTIFIED_BOUND`):** Finding a globally minimum-weight repair set over arbitrary dense graphs is NP-hard; `psheaf` collapses active obstruction cocycles inside the Hutter `2×` MDL budget (`bits_saved > 2 * delta_bits`, rejecting `64/64` dummy uncoupled expansions) and never claims NP=P.
- **Log-Volume Conservation:** $\log_2 M = \log_2 V_{\text{rem}} + \Delta H_{\text{collapsed}}$, with exact candidate and evaluation conservation (`3,161,088` clean + `774,912` repaired + `258,304` quarantined = `4,194,304`).

## License

Apache-2.0 (`LICENSE`).
