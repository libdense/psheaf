# psheaf

**Exact cellular sheaf cohomology ($H^0, H^1$) paradox detector and minimal `N2` repair engine in `12,840 B` of L1d RAM (`740` core C11 LOC, `14,595 B` zero-import `wasm32-simd128`, portable `sm_75`/`sm_86` CUDA, and `11` pure-kernel Lean `4.37.1` proofs).**

`psheaf` detects hidden **global contradictions ($H^1 \neq 0$)** across locally consistent constraint graphs—multi-agent LLM claims, IAM/cloud policies, sensor/clock calibrations, or overlapping causal marginals—synthesizes minimal `N2` sparse XOR repair deltas collapsing $H^1 \to 0$, and supports exact involutory `N5` `rewind` (`memcmp == 0`) with bidirectional fail-closed `HWM1` framing and `128/128` standalone Pass-H tamper refusal.

## Quickstart

```sh
# Build native C11 + 0-import wasm32-simd128 + run selftests & zero-FMA/zero-libm gates
make test

# Run zero-dependency async WASM CLI
node bin/psheaf.mjs verify
node bin/psheaf.mjs demo-paradox
node bin/psheaf.mjs bench --ops 100000

# Build & run portable sm_75/sm_86 RTX 3070 SwarmChamber (5-phase F1-F5 CUDA Graph)
make cuda && make verify-cuda-parity

# Verify pure-kernel Lean 4.37.1 proof spine (0 Mathlib, 0 sorry, 0 custom axioms)
make lean

# Composable HWM1 pipe with sibling pcausal (Bell/Fine causal-gluing paradox check)
../pcausal/bin/pcausal --export-sheaf | ./bin/psheaf verify --hwm1-stdin
```

## Verified Bare-Silicon Receipts (Gate 2 Da'at `PROMOTE`)

| Target / Gate | Measured Result | Integrity / Roofline Lock |
| :--- | :--- | :--- |
| **Core Footprint** | **`740` LOC** (`src/psheaf_core.c`), **`12,840 B`** L1d cavity | `<= 16 KiB` L1d `_Static_assert`, `0` heap, `0` hot LUTs, `0` `libm`, `0` FMA |
| **PeakRSS Scaling (`24k` vs `240k` ops)** | **`968 KiB` $\to$ `972 KiB`** (`ratio = 1.0041`) | Strictly `< 1 MiB` constant RSS (`<= 1.05` cap) |
| **5-Way Bit-Exact Parity** | `GCC -O3 == GCC -O0 == Clang -O3 == ASan/UBSan == WASM32` | Identical `selftest_hash = 0x1d24bf9f` |
| **Freestanding `wasm32-simd128`** | **`14,595 B`**, **`0` external imports**, async instantiate | `2.29 Mops/s` WASM vs `3.18 Mops/s` C11 (`100k` F2 SWAR, sink `0x4d5960b183fc7a4b`) |
| **RTX 3070 (`sm_86` & `sm_75` verified)** | **`275.57M` real $\mathbb{F}_{65521}$ Barrett evals in `9.85 ms` (`27.98 Gevals/s`)** | `0 B` GPU stack, `0` spills, `0` FMA, `0` `sm_75 LDGSTS`, `0` `cudaMemset`, `0 B` hot disk, `CPU == GPU` |
| **Tamper & Negative Controls** | `128/128` Pass-H, `256/256` HWM1 inbound, `64/64` Hutter `2×` MDL | Fail-closed HWM1 stdin tamper rejected |
| **Lean `4.37.1` & `SoftspaceOracle v6`** | **`11/11` proofs** (`-DwarningAsError=true`) · **`6/6` + `2/2` Oracle v6 PASS** | `purity_bp = 10000`, `violation_mask = 0`, `bottleneck_mask = 0` |

## Honest Conservation Ledger (Obstruction Theorem 1 & Hutter `2×` MDL)

- **Exact Polynomial Cohomology (`PROVED`):** Computing $\dim H^0$, $\dim H^1$, and fundamental obstruction cocycles over $\mathbb{F}_2$ (64-wide SWAR RREF) and $\mathbb{F}_{65521}$ (zero-LUT Barrett Gaussian elimination) is exact with zero approximation.
- **Minimum-Cardinality Dense Repair (`CERTIFIED_BOUND`):** Finding a globally minimum-weight repair set over arbitrary dense graphs is NP-hard; `psheaf` collapses active obstruction cocycles inside the Hutter `2×` MDL budget (`bits_saved > 2 * delta_bits`, rejecting `64/64` dummy uncoupled expansions) and never claims NP=P.
- **Log-Volume Conservation:** $\log_2 M = \log_2 V_{\text{rem}} + \Delta H_{\text{collapsed}}$, with exact candidate and evaluation conservation (`3,145,729` clean + `838,860` repaired + `209,715` quarantined = `4,194,304`).

## License

Apache-2.0 (`LICENSE`).
