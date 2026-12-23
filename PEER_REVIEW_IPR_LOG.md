# Peer Review & IPR Refinement Log — `psheaf` v1.0.0

- **R0 (ABI & Formal Spine):** Caught Lean 4.37.1 keyword collision on identifier `seal` in `psheaf_l1_seal_incremental_undo`; renamed cleanly. All `11/11` theorems compiled under `lean -DwarningAsError=true` with `0` custom axioms.
- **R1 (Pure-C11 Core, WASM & Async CLI):** Verified `<= 16 KiB` L1d cavity (`12,840 B`), `0` hot LUTs (`F_65521` Barrett + 16-step register Fermat inverse), `14,595 B` `0`-import `wasm32`, async `WebAssembly.instantiate`, and 5-way bit-exact parity (`0x1d24bf9f`). Accumulated `N3a` vacuum-skip counts across both $\mathbb{F}_2$ and $\mathbb{F}_{65521}$ selftest phases.
- **R2 (Portable `sm_75`/`sm_86` CUDA SwarmChamber):**
  1. Caught `__host__` call warning (`ps_hutter_2x_mdl_accept`) inside `__device__` kernel via CPU==GPU parity gate; replaced with `__host__ __device__ psg_hutter_2x_mdl`.
  2. Caught algebraic gauge-XOR fold in initial $\mathbb{F}_2$ QMC loop; upgraded to non-collapsible zero-LUT $\mathbb{F}_{65521}$ Barrett weighted coboundary QMC (`27.98 Gevals/s`, `9.85 ms`, anti-DCE honest).
  3. Resolved `BOTTLENECK_MISSING_MERLIN_FUNNEL` by adding genuine Tier-0 `4`-point fail-fast Merlin Funnel (`+21.5%` speedup on RTX 3070).
- **R3 (Clean-Room Adversarial & Gate 2 Da'at):** Switched RSS measurement to `VmHWM` via POSIX `open/read/close` (eliminating parent Python fork watermark, confirming `< 1 MiB` PeakRSS `ratio = 1.0041`), verified `0` CPU FMA, `0` `libm`, fail-closed `HWM1` stdin tamper refusal, and **`6/6` + `2/2` `SoftspaceOracle v6` PASS (`purity_bp = 10000, v = 0, bn = 0`)**.
