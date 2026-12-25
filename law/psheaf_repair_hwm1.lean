import glean.speak
open glean

/-!
  psheaf / law/psheaf_repair_hwm1.lean
  Closed-world minimal N2 sparse XOR repair, 1-byte HWM1 edge/vertex heat-flux updates,
  O(1) L1 incremental seal delta, SipARX-64 reversible 3-round mixer, and mechanically
  synthesized N5 involutory rewind (`*_back`).

  ZERO hot LUTs, ZERO hand-written inverses:
    - `psheaf_n2_edge_repair_back`       = mechanically synthesized exact N5 edge & HWM1 rewind!
    - `psheaf_hwm1_edge_heat_step_back`  = mechanically synthesized exact HWM1 edge heat rollback!
    - `psheaf_hwm1_vert_flux_step_back`  = mechanically synthesized exact HWM1 vertex flux rollback!
    - `psheaf_l1_seal_delta_back`        = mechanically synthesized exact N5 L1 seal rewind!
    - `psheaf_siparx_rounds_back`        = mechanically synthesized exact inverse SipARX-64!
-/

world psheaf_repair_hwm1 closed where
  registers
    seal_xor[z < 1]    : u64       -- L1 O(1) incremental seal XOR accumulator
    seal_sum[z < 1]    : u64       -- L1 O(1) incremental seal modular sum accumulator
    sip_v0[z < 1]      : u64       -- SipARX-64 state lane 0
    sip_v1[z < 1]      : u64       -- SipARX-64 state lane 1
    edge_offset[z < 1] : u32       -- 16-bit edge offset
    edge_rho_v[z < 1]  : u32       -- 16-bit edge restriction rho_v
    edge_hwm1[z < 1]   : u32       -- 1-byte HWM1 edge state [2b N3a | 3b heat | 3b flux]
    vert_hwm1_u[z < 1] : u32       -- 1-byte HWM1 vertex u state
    vert_hwm1_v[z < 1] : u32       -- 1-byte HWM1 vertex v state
    seal_cnt[z < 1]    : u32       -- L1 O(1) incremental seal change counter
    rot[k]             : u64 lent  -- lent scratch wire for bijective 64-bit rotations
  fns
    gl_ps_rotl64(x, r) = shll(x, r) | shrl(x, 64 - r)
    gl_ps_rotr64(x, r) = shrl(x, r) | shll(x, 64 - r)
    gl_ps_pack_hwm1_xor(n3a_x, heat_x, flux_x) = shll(n3a_x & 3, 6) | shll(heat_x & 7, 3) | (flux_x & 7)

/-- Minimal N2 sparse XOR repair on an edge + 1-byte HWM1 state update (`_back` = exact N5 rewind!). -/
law psheaf_n2_edge_repair(xor_off, xor_rho_v, n3a_xor, heat_xor) of psheaf_repair_hwm1 {
  edge_offset[0] ^= xor_off & 65535
  edge_rho_v[0] ^= xor_rho_v & 65535
  edge_hwm1[0] ^= gl_ps_pack_hwm1_xor(n3a_xor, heat_xor, 0)
}

/-- 1-byte HWM1 edge defect-heat & N3a regime update (`_back` = exact rollback). -/
law psheaf_hwm1_edge_heat_step(n3a_xor, heat_xor) of psheaf_repair_hwm1 {
  edge_hwm1[0] ^= gl_ps_pack_hwm1_xor(n3a_xor, heat_xor, 0)
}

/-- 1-byte HWM1 vertex coupling-flux & N3a update on edge insertion (`_back` = exact rollback). -/
law psheaf_hwm1_vert_flux_step(u_n3a_xor, u_flux_xor, v_n3a_xor, v_flux_xor) of psheaf_repair_hwm1 {
  vert_hwm1_u[0] ^= gl_ps_pack_hwm1_xor(u_n3a_xor, 0, u_flux_xor)
  vert_hwm1_v[0] ^= gl_ps_pack_hwm1_xor(v_n3a_xor, 0, v_flux_xor)
}

/-- O(1) L1 incremental seal delta (`_back` = exact N5 incremental seal rewind!). -/
law psheaf_l1_seal_delta(old_dig, new_dig) of psheaf_repair_hwm1 {
  seal_xor[0] ^= old_dig ^ new_dig
  seal_sum[0] -= old_dig
  seal_sum[0] += new_dig
  seal_cnt[0] += 1
}

/-- Reversible 3-round SipARX-64 permutation (100% branchless CT, bit-exact with ps_siparx_mix). -/
law psheaf_siparx_rounds() of psheaf_repair_hwm1 {
  sip_v0[0] += sip_v1[0]
  borrow rot[1] {
    rot[0] ^= gl_ps_rotl64(sip_v1[0], 13)
    sip_v1[0] <-> rot[0]
    rot[0] ^= gl_ps_rotr64(sip_v1[0], 13)
  }
  sip_v1[0] ^= sip_v0[0]
  borrow rot[1] {
    rot[0] ^= gl_ps_rotl64(sip_v0[0], 32)
    sip_v0[0] <-> rot[0]
    rot[0] ^= gl_ps_rotr64(sip_v0[0], 32)
  }
  sip_v0[0] += sip_v1[0]
  borrow rot[1] {
    rot[0] ^= gl_ps_rotl64(sip_v1[0], 17)
    sip_v1[0] <-> rot[0]
    rot[0] ^= gl_ps_rotr64(sip_v1[0], 17)
  }
  sip_v1[0] ^= sip_v0[0]
  borrow rot[1] {
    rot[0] ^= gl_ps_rotl64(sip_v0[0], 21)
    sip_v0[0] <-> rot[0]
    rot[0] ^= gl_ps_rotr64(sip_v0[0], 21)
  }
  sip_v0[0] += sip_v1[0]
  borrow rot[1] {
    rot[0] ^= gl_ps_rotl64(sip_v1[0], 16)
    sip_v1[0] <-> rot[0]
    rot[0] ^= gl_ps_rotr64(sip_v1[0], 16)
  }
  sip_v1[0] ^= sip_v0[0]
}

def main : IO Unit := speak "" psheaf_repair_hwm1 [
  psheaf_n2_edge_repair.c,
  psheaf_hwm1_edge_heat_step.c,
  psheaf_hwm1_vert_flux_step.c,
  psheaf_l1_seal_delta.c,
  psheaf_siparx_rounds.c
]
