import glean.speak
open glean

/-!
  psheaf / law/psheaf_cohomology.lean
  Closed-world cellular sheaf cohomology (H^0, H^1), F_2 & F_65521 coboundary/restriction
  operators, cocycle defect accumulation, and GPU/CPU WAFOM QMC coboundary witness step.

  ZERO hot LUTs, ZERO division/modulo in F_65521 Barrett arithmetic, ZERO hand-written inverses:
    - `psheaf_f2_coboundary_build_back`      = mechanically synthesized F_2 row un-build
    - `psheaf_f2_elim_pivot_back`            = mechanically synthesized F_2 pivot un-elimination
    - `psheaf_f2_target_offset_back`         = mechanically synthesized F_2 target un-compute
    - `psheaf_fq_coboundary_target_back`     = mechanically synthesized F_65521 target un-compute
    - `psheaf_h0_rank_update_back`           = mechanically synthesized H^0/rank rollback
    - `psheaf_h1_cocycle_accum_back`         = mechanically synthesized H^1 cocycle rollback
    - `psheaf_wafom_coboundary_step_back`    = mechanically synthesized WAFOM QMC witness rollback
-/

world psheaf_cohomology closed where
  registers
    f2_row[z < 1]     : u64       -- F_2 coboundary row bitmask (up to 64 vertices)
    f2_rhs[z < 1]     : u64       -- F_2 coboundary RHS bit (0 or 1)
    cocycle_lo[z < 1] : u64       -- H^1 cocycle obstruction edge mask (edges 0..63)
    cocycle_hi[z < 1] : u64       -- H^1 cocycle obstruction edge mask (edges 64..127)
    fq_target[z < 1]  : u32       -- F_2 / F_65521 coboundary target offset
    dim_h0[z < 1]     : u32       -- H^0 dimension (n_verts - rank)
    dim_h1[z < 1]     : u32       -- H^1 cocycle obstruction dimension
    rank[z < 1]       : u32       -- coboundary linear rank
    wafom_acc[z < 1]  : u32       -- WAFOM QMC coboundary witness accumulator
    wafom_pass[z < 1] : u32       -- WAFOM QMC coboundary pass counter
    wire[k]           : u64 lent  -- lent scratch wire for reversible coboundary braiding
  fns
    gl_ps_q_est(a) = shrl(mull(a, 65551), 32)
    gl_ps_r0(a) = subl(a, mull(gl_ps_q_est(a), 65521))
    gl_ps_sub_q(r) = subl(r, 65521 & subl(0, (shrl(subl(r, 65521), 63) & 1) ^ 1))
    gl_ps_fq_reduce(a) = gl_ps_sub_q(gl_ps_sub_q(gl_ps_r0(a)))
    gl_ps_fq_add(a, b) = gl_ps_sub_q(addl(a, b))
    gl_ps_fq_sub(a, b) = gl_ps_sub_q(subl(addl(a, 65521), b))
    gl_ps_fq_mul(a, b) = gl_ps_fq_reduce(mull(a, b))
    gl_ps_is_zero64(x) = (shrl(x | subl(0, x), 63) & 1) ^ 1
    gl_ps_bit_lo(ei, en) = shll(en & 1, ei & 63) & subl(0, shrl(subl(ei, 64), 63) & 1)
    gl_ps_bit_hi(ei, en) = shll(en & 1, subl(ei, 64) & 63) & subl(0, (shrl(subl(ei, 64), 63) & 1) ^ 1)

/-- Reversible F_2 cellular sheaf coboundary row & RHS construction. -/
law psheaf_f2_coboundary_build(u, v, rho_u, rho_v, offset) of psheaf_cohomology {
  f2_row[0] ^= shll(rho_u & 1, u & 63)
  f2_row[0] ^= shll(rho_v & 1, v & 63)
  f2_rhs[0] ^= offset & 1
}

/-- Reversible F_2 Gaussian elimination pivot reduction step. -/
law psheaf_f2_elim_pivot(piv_row, piv_rhs_bit) of psheaf_cohomology {
  f2_row[0] ^= piv_row
  f2_rhs[0] ^= piv_rhs_bit & 1
}

/-- Reversible F_2 restriction target offset for minimal N2 repair. -/
law psheaf_f2_target_offset(rho_u, su, rho_v, sv) of psheaf_cohomology {
  fq_target[0] ^= ((rho_u & 1) & (su & 1)) ^ ((rho_v & 1) & (sv & 1))
}

/-- Reversible F_65521 zero-LUT Barrett restriction target: rho_u * su - rho_v * sv (mod 65521). -/
law psheaf_fq_coboundary_target(rho_u, su, rho_v, sv) of psheaf_cohomology {
  borrow wire[1] {
    wire[0] ^= gl_ps_fq_sub(gl_ps_fq_mul(rho_u, su), gl_ps_fq_mul(rho_v, sv))
    fq_target[0] ^= wire[0] & 65535
    wire[0] ^= gl_ps_fq_sub(gl_ps_fq_mul(rho_u, su), gl_ps_fq_mul(rho_v, sv))
  }
}

/-- Reversible H^0 / coboundary rank accounting step. -/
law psheaf_h0_rank_update(is_pivot) of psheaf_cohomology {
  rank[0] += is_pivot & 1
  dim_h0[0] -= is_pivot & 1
}

/-- Reversible H^1 cocycle defect accumulation & edge obstruction bitmask update. -/
law psheaf_h1_cocycle_accum(edge_idx, is_defect) of psheaf_cohomology {
  dim_h1[0] += is_defect & 1
  cocycle_lo[0] ^= gl_ps_bit_lo(edge_idx, is_defect)
  cocycle_hi[0] ^= gl_ps_bit_hi(edge_idx, is_defect)
}

/-- Reversible F_65521 WAFOM QMC coboundary check step (CPU/CUDA shared law). -/
law psheaf_wafom_coboundary_step(alpha, off0, off1, off2, is_byz) of psheaf_cohomology {
  borrow wire[2] {
    wire[0] ^= gl_ps_fq_add(gl_ps_fq_mul(alpha, off0), gl_ps_fq_mul(alpha, off1))
    wire[1] ^= gl_ps_fq_mul(alpha, off2)
    wafom_acc[0] ^= (shll(wire[0], 16) ^ wire[1]) & 4294967295
    wafom_pass[0] += gl_ps_is_zero64(gl_ps_fq_sub(wire[0], wire[1])) & ((is_byz & 1) ^ 1)
    wire[1] ^= gl_ps_fq_mul(alpha, off2)
    wire[0] ^= gl_ps_fq_add(gl_ps_fq_mul(alpha, off0), gl_ps_fq_mul(alpha, off1))
  }
}

def main : IO Unit := speak "" psheaf_cohomology [
  psheaf_f2_coboundary_build.c,
  psheaf_f2_elim_pivot.c,
  psheaf_f2_target_offset.c,
  psheaf_fq_coboundary_target.c,
  psheaf_h0_rank_update.c,
  psheaf_h1_cocycle_accum.c,
  psheaf_wafom_coboundary_step.c
]
