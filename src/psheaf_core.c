#define _POSIX_C_SOURCE 200809L
/* psheaf_core.c — Pure-Softspace Cellular Sheaf Cohomology (H^0, H^1) & Minimal N2 Repair v1.1.0
 * Zero heap allocation, zero hot LUTs, zero libm, <= 16 KiB L1d hot cavity, stack < 1 KiB.
 * 1-byte HWM1 state tables, L1 seal memoization, bidirectional HWM1 across all seams (incl. WASM).
 */
#include "../include/psheaf_abi.h"

#ifdef PSHEAF_NATIVE_MAIN
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#endif

static void ps_zero_bytes(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0u; i < n; ++i) p[i] = 0u;
}

static void ps_copy_bytes(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0u; i < n; ++i) d[i] = s[i];
}

static int ps_cmp_bytes(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0u; i < n; ++i) {
        if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    }
    return 0;
}

static void ps_l1_seal_apply(PsIncSeal20 *s, uint64_t old_digest, uint64_t new_digest) {
    psheaf_repair_hwm1 rw;
    rw.seal_xor[0] = s->xor_acc;
    rw.seal_sum[0] = s->sum_acc;
    rw.seal_cnt[0] = s->change_count;
    psheaf_l1_seal_delta(&rw, (int64_t)old_digest, (int64_t)new_digest);
    s->xor_acc = rw.seal_xor[0];
    s->sum_acc = rw.seal_sum[0];
    s->change_count = rw.seal_cnt[0];
}

static uint64_t ps_edge_digest(const PsEdge16 *e, uint64_t key) {
    uint64_t w0 = ((uint64_t)e->u) | ((uint64_t)e->v << 16u) |
                  ((uint64_t)e->rho_u << 32u) | ((uint64_t)e->rho_v << 48u);
    uint64_t w1 = ((uint64_t)e->offset) | ((uint64_t)e->weight << 16u) |
                  ((uint64_t)e->pass_h_tag << 32u);
    return ps_siparx_mix(w0, w1, key);
}

static void ps_set_active_bit(PsCavity16K *cav, uint32_t idx, int active) {
    if (idx < 64u) {
        uint64_t bit = 1ULL << idx;
        if (active) cav->active_edge_mask_lo |= bit;
        else cav->active_edge_mask_lo &= ~bit;
    } else if (idx < PS_MAX_EDGES) {
        uint64_t bit = 1ULL << (idx - 64u);
        if (active) cav->active_edge_mask_hi |= bit;
        else cav->active_edge_mask_hi &= ~bit;
    }
}

void psheaf_init(PsCavity16K *cav, uint32_t n_verts, uint32_t field_mode, uint64_t hwm1_key) {
    ps_zero_bytes(cav, sizeof(*cav));
    if (n_verts > PS_MAX_VERTS) n_verts = PS_MAX_VERTS;
    cav->n_verts = n_verts;
    cav->field_mode = (field_mode == PS_FIELD_F65521) ? PS_FIELD_F65521 : PS_FIELD_F2;
    cav->hwm1_key = (hwm1_key != 0u) ? hwm1_key : 0x5053484541463031ULL;
    cav->epoch = 1u;
    cav->daat_stamp = PS_DAAT_MAGIC;
}

int psheaf_add_edge(PsCavity16K *cav, uint16_t u, uint16_t v,
                    uint16_t rho_u, uint16_t rho_v, uint16_t offset, uint16_t weight) {
    if (!cav || cav->n_edges >= PS_MAX_EDGES) return PS_ERR_BOUNDS;
    if (u >= cav->n_verts || v >= cav->n_verts) return PS_ERR_BOUNDS;
    uint32_t idx = cav->n_edges++;
    PsEdge16 *e = &cav->edges[idx];
    e->u = u;
    e->v = v;
    if (cav->field_mode == PS_FIELD_F2) {
        e->rho_u = (uint16_t)(rho_u & 1u);
        e->rho_v = (uint16_t)(rho_v & 1u);
        e->offset = (uint16_t)(offset & 1u);
    } else {
        e->rho_u = ps_fq_reduce(rho_u);
        e->rho_v = ps_fq_reduce(rho_v);
        e->offset = ps_fq_reduce(offset);
    }
    e->weight = (weight == 0u) ? 1u : weight;
    uint32_t n3a = (e->rho_u == 0u && e->rho_v == 0u && e->offset == 0u)
                   ? PS_N3A_VACUUM : PS_N3A_ACTIVE;
    e->pass_h_tag = ps_edge_pass_h_compute(e, n3a, 0u, cav->hwm1_key);

    /* Update 1-byte HWM1 vertex & edge state tables via closed-world glean law */
    uint8_t cur_vu = cav->hwm1_vert_state[u];
    uint8_t cur_vv = cav->hwm1_vert_state[v];
    uint32_t fu_old = ps_hwm1_state_flux(cur_vu);
    uint32_t fv_old = ps_hwm1_state_flux(cur_vv);
    uint32_t fu = (n3a != PS_N3A_VACUUM && fu_old < 7u) ? (fu_old + 1u) : fu_old;
    uint32_t fv = (n3a != PS_N3A_VACUUM && fv_old < 7u) ? (fv_old + 1u) : fv_old;
    psheaf_repair_hwm1 rw_v;
    rw_v.vert_hwm1_u[0] = (uint32_t)cur_vu;
    rw_v.vert_hwm1_v[0] = (uint32_t)cur_vv;
    psheaf_hwm1_vert_flux_step(&rw_v,
        (int64_t)(ps_hwm1_state_n3a(cur_vu) ^ n3a), (int64_t)(fu_old ^ fu),
        (int64_t)(ps_hwm1_state_n3a(cur_vv) ^ n3a), (int64_t)(fv_old ^ fv));
    cav->hwm1_vert_state[u] = (uint8_t)rw_v.vert_hwm1_u[0];
    cav->hwm1_vert_state[v] = (uint8_t)rw_v.vert_hwm1_v[0];
    uint32_t eflux = (fu + fv) >> 1u;
    cav->hwm1_edge_state[idx] = ps_hwm1_state_pack(n3a, (e->offset != 0u) ? 1u : 0u, eflux);

    ps_set_active_bit(cav, idx, n3a != PS_N3A_VACUUM);
    ps_l1_seal_apply(&cav->l1_seal, 0u, ps_edge_digest(e, cav->hwm1_key));
    cav->last_solved_seal = 0ULL; /* invalidate L1 memo on mutation */
    return (int)idx;
}

static void psheaf_solve_f2(PsCavity16K *cav, uint64_t *evals_out) {
    uint64_t piv_mask[PS_MAX_VERTS];
    uint64_t piv_rhs = 0ULL;
    uint64_t piv_present = 0ULL;
    uint64_t evals = 0u;
    psheaf_cohomology cw;
    ps_zero_bytes(&cw, sizeof(cw));
    cw.dim_h0[0] = cav->n_verts;

    for (uint32_t i = 0u; i < PS_MAX_VERTS; ++i) piv_mask[i] = 0ULL;
    cav->cocycle_mask_lo = 0ULL;
    cav->cocycle_mask_hi = 0ULL;

    for (uint32_t half = 0u; half < 2u; ++half) {
        uint64_t mask = (half == 0u) ? cav->active_edge_mask_lo : cav->active_edge_mask_hi;
        uint32_t base = half * 64u;
        uint32_t limit = 0u;
        if (cav->n_edges > base) limit = cav->n_edges - base;
        if (limit > 64u) limit = 64u;
        uint64_t valid = (limit == 64u) ? ~0ULL : ((1ULL << limit) - 1ULL);
        uint64_t skipped = valid & ~mask;
        while (skipped) {
            cav->vacuum_skips++;
            skipped &= (skipped - 1ULL);
        }
        uint64_t rem = mask & valid;
        while (rem) {
            uint32_t bit = ps_ctz64(rem);
            rem &= (rem - 1ULL);
            uint32_t ei = base + bit;
            /* Check 1-byte HWM1 edge state table before evaluating */
            uint8_t st_b = cav->hwm1_edge_state[ei];
            if (ps_hwm1_state_n3a(st_b) == PS_N3A_VACUUM) {
                cav->vacuum_skips++;
                continue;
            }
            const PsEdge16 *e = &cav->edges[ei];
            cw.f2_row[0] = 0ULL;
            cw.f2_rhs[0] = 0ULL;
            psheaf_f2_coboundary_build(&cw, (int64_t)e->u, (int64_t)e->v,
                                       (int64_t)e->rho_u, (int64_t)e->rho_v, (int64_t)e->offset);
            evals++;

            while (cw.f2_row[0] != 0ULL) {
                uint32_t p = ps_ctz64(cw.f2_row[0]);
                if ((piv_present >> p) & 1ULL) {
                    psheaf_f2_elim_pivot(&cw, (int64_t)piv_mask[p], (int64_t)((piv_rhs >> p) & 1ULL));
                } else {
                    piv_mask[p] = cw.f2_row[0];
                    piv_present |= (1ULL << p);
                    if (cw.f2_rhs[0]) piv_rhs |= (1ULL << p);
                    psheaf_h0_rank_update(&cw, 1);
                    cw.f2_row[0] = 0ULL;
                    cw.f2_rhs[0] = 0ULL;
                    break;
                }
            }
            if (cw.f2_rhs[0] != 0ULL) {
                psheaf_h1_cocycle_accum(&cw, (int64_t)ei, 1);
                /* Bump defect heat in 1-byte HWM1 edge state table via closed-world glean law */
                uint32_t h_old = ps_hwm1_state_heat(st_b);
                uint32_t h_new = (h_old < 7u) ? (h_old + 1u) : h_old;
                psheaf_repair_hwm1 rw_h;
                rw_h.edge_hwm1[0] = (uint32_t)st_b;
                psheaf_hwm1_edge_heat_step(&rw_h,
                    (int64_t)(ps_hwm1_state_n3a(st_b) ^ PS_N3A_PARADOX_QUAR),
                    (int64_t)(h_old ^ h_new));
                cav->hwm1_edge_state[ei] = (uint8_t)rw_h.edge_hwm1[0];
            }
        }
    }

    uint64_t sol_bits = 0ULL;
    for (int p = (int)cav->n_verts - 1; p >= 0; --p) {
        if ((piv_present >> (uint32_t)p) & 1ULL) {
            uint64_t m = piv_mask[p] & ~(1ULL << (uint32_t)p);
            uint64_t parity = __builtin_parityll(m & sol_bits);
            uint64_t bit_val = ((piv_rhs >> (uint32_t)p) & 1ULL) ^ parity;
            if (bit_val) sol_bits |= (1ULL << (uint32_t)p);
        }
    }
    for (uint32_t v = 0u; v < cav->n_verts; ++v) {
        cav->stalk_val[v] = (uint16_t)((sol_bits >> v) & 1ULL);
        cav->fq_sol[v] = cav->stalk_val[v];
    }

    cav->cocycle_mask_lo = cw.cocycle_lo[0];
    cav->cocycle_mask_hi = cw.cocycle_hi[0];
    cav->dim_h0 = cw.dim_h0[0];
    cav->dim_h1 = cw.dim_h1[0];
    if (evals_out) *evals_out = evals;
}

static void psheaf_solve_f65521(PsCavity16K *cav, uint64_t *evals_out) {
    uint64_t piv_present = 0ULL;
    uint64_t evals = 0u;
    uint32_t nv = cav->n_verts;
    uint16_t cur[PS_MAX_VERTS];
    psheaf_cohomology cw;
    ps_zero_bytes(&cw, sizeof(cw));
    cw.dim_h0[0] = nv;

    ps_zero_bytes(cav->scratch.fq_mat, sizeof(cav->scratch.fq_mat));
    ps_zero_bytes(cav->fq_rhs, sizeof(cav->fq_rhs));
    cav->cocycle_mask_lo = 0ULL;
    cav->cocycle_mask_hi = 0ULL;

    for (uint32_t half = 0u; half < 2u; ++half) {
        uint64_t mask = (half == 0u) ? cav->active_edge_mask_lo : cav->active_edge_mask_hi;
        uint32_t base = half * 64u;
        uint32_t limit = 0u;
        if (cav->n_edges > base) limit = cav->n_edges - base;
        if (limit > 64u) limit = 64u;
        uint64_t valid = (limit == 64u) ? ~0ULL : ((1ULL << limit) - 1ULL);
        uint64_t skipped = valid & ~mask;
        while (skipped) {
            cav->vacuum_skips++;
            skipped &= (skipped - 1ULL);
        }
        uint64_t rem = mask & valid;
        while (rem) {
            uint32_t bit = ps_ctz64(rem);
            rem &= (rem - 1ULL);
            uint32_t ei = base + bit;
            uint8_t st_b = cav->hwm1_edge_state[ei];
            if (ps_hwm1_state_n3a(st_b) == PS_N3A_VACUUM) {
                cav->vacuum_skips++;
                continue;
            }
            const PsEdge16 *e = &cav->edges[ei];
            for (uint32_t c = 0u; c < nv; ++c) cur[c] = 0u;
            cur[e->u] = ps_fq_add(cur[e->u], e->rho_u);
            cur[e->v] = ps_fq_sub(cur[e->v], e->rho_v);
            uint16_t rhs = e->offset;
            evals++;

            int inserted = 0;
            for (uint32_t p = 0u; p < nv; ++p) {
                uint16_t coeff = cur[p];
                if (coeff == 0u) continue;
                if ((piv_present >> p) & 1ULL) {
                    const uint16_t *prow = cav->scratch.fq_mat[p];
                    for (uint32_t c = p; c < nv; ++c) {
                        if (prow[c] != 0u) {
                            cur[c] = ps_fq_sub(cur[c], ps_fq_mul(coeff, prow[c]));
                        }
                    }
                    rhs = ps_fq_sub(rhs, ps_fq_mul(coeff, cav->fq_rhs[p]));
                } else {
                    uint16_t inv_c = ps_fq_inv(coeff);
                    for (uint32_t c = p; c < nv; ++c) {
                        cav->scratch.fq_mat[p][c] = ps_fq_mul(cur[c], inv_c);
                    }
                    cav->fq_rhs[p] = ps_fq_mul(rhs, inv_c);
                    piv_present |= (1ULL << p);
                    psheaf_h0_rank_update(&cw, 1);
                    inserted = 1;
                    break;
                }
            }
            if (!inserted && rhs != 0u) {
                psheaf_h1_cocycle_accum(&cw, (int64_t)ei, 1);
                uint32_t h_old = ps_hwm1_state_heat(st_b);
                uint32_t h_new = (h_old < 7u) ? (h_old + 1u) : h_old;
                psheaf_repair_hwm1 rw_h;
                rw_h.edge_hwm1[0] = (uint32_t)st_b;
                psheaf_hwm1_edge_heat_step(&rw_h,
                    (int64_t)(ps_hwm1_state_n3a(st_b) ^ PS_N3A_PARADOX_QUAR),
                    (int64_t)(h_old ^ h_new));
                cav->hwm1_edge_state[ei] = (uint8_t)rw_h.edge_hwm1[0];
            }
        }
    }

    for (uint32_t v = 0u; v < nv; ++v) cav->fq_sol[v] = 0u;
    for (int p = (int)nv - 1; p >= 0; --p) {
        if ((piv_present >> (uint32_t)p) & 1ULL) {
            uint16_t acc = cav->fq_rhs[p];
            for (uint32_t c = (uint32_t)p + 1u; c < nv; ++c) {
                uint16_t a = cav->scratch.fq_mat[p][c];
                if (a != 0u) acc = ps_fq_sub(acc, ps_fq_mul(a, cav->fq_sol[c]));
            }
            cav->fq_sol[p] = acc;
        }
        cav->stalk_val[p] = cav->fq_sol[p];
    }

    cav->cocycle_mask_lo = cw.cocycle_lo[0];
    cav->cocycle_mask_hi = cw.cocycle_hi[0];
    cav->dim_h0 = cw.dim_h0[0];
    cav->dim_h1 = cw.dim_h1[0];
    if (evals_out) *evals_out = evals;
}

static void ps_fill_resp64(PsCavity16K *cav, uint8_t opcode, uint64_t evals, uint16_t rep_cnt, PsHwm1Frame64 *resp) {
    ps_zero_bytes(resp, sizeof(*resp));
    resp->opcode = opcode;
    resp->field_mode = (uint8_t)cav->field_mode;
    resp->n_verts = (uint16_t)cav->n_verts;
    resp->n_edges = (uint16_t)cav->n_edges;
    resp->dim_h0 = (uint16_t)(cav->rcu_blackboard[1] >> 32u);
    resp->dim_h1 = (uint16_t)(cav->rcu_blackboard[1] & 0xFFFFFFFFULL);
    resp->repaired_cnt = rep_cnt;
    resp->cocycle_mask_lo = cav->rcu_blackboard[2];
    resp->cocycle_mask_hi = cav->cocycle_mask_hi;
    resp->eval_count = evals;
    resp->sink_hash = cav->rcu_blackboard[0];
    resp->seal_l1_lo = cav->rcu_blackboard[3];
    ps_hwm1_sign64(resp, cav->hwm1_key);
}

/* Bidirectional fail-closed HWM1 cohomology compute with L1 O(1) seal memoization */
int psheaf_compute_hwm1(PsCavity16K *cav, const PsHwm1Frame32 *req, PsHwm1Frame64 *resp) {
    if (!cav || !req || !resp) return PS_ERR_BOUNDS;
    if (!ps_hwm1_verify32_inbound(req, cav->hwm1_key)) {
        ps_zero_bytes(resp, sizeof(*resp));
        return PS_ERR_HWM1_TAMPER;
    }

    /* R3 + A1: L1 incremental seal O(1) memoization reading rcu_blackboard[0..3]! */
    if (cav->last_solved_seal != 0ULL && cav->l1_seal.xor_acc == cav->last_solved_seal &&
        req->opcode != PS_OP_VERIFY_COMPLEX) {
        cav->memo_hits++;
        ps_fill_resp64(cav, req->opcode, 0ULL, (uint16_t)cav->n2_count, resp);
        return PS_OK;
    }

    for (uint32_t i = 0u; i < cav->n_edges; ++i) {
        if (!ps_edge_pass_h_verify(&cav->edges[i], cav->hwm1_key)) {
            ps_zero_bytes(resp, sizeof(*resp));
            return PS_ERR_PASS_H_TAMPER;
        }
    }

    uint64_t evals = 0u;
    if (cav->field_mode == PS_FIELD_F2) psheaf_solve_f2(cav, &evals);
    else psheaf_solve_f65521(cav, &evals);

    cav->epoch++;
    uint64_t sink = ps_siparx_mix(
        ((uint64_t)cav->dim_h0 << 32u) | (uint64_t)cav->dim_h1,
        cav->cocycle_mask_lo ^ ps_rotl64(cav->cocycle_mask_hi, 17u),
        cav->hwm1_key);
    for (uint32_t v = 0u; v < cav->n_verts; ++v) {
        sink = ps_siparx_mix(sink, (uint64_t)cav->stalk_val[v], cav->hwm1_key);
    }

    cav->rcu_blackboard[0] = sink;
    cav->rcu_blackboard[1] = ((uint64_t)cav->dim_h0 << 32u) | (uint64_t)cav->dim_h1;
    cav->rcu_blackboard[2] = cav->cocycle_mask_lo;
    cav->rcu_blackboard[3] = cav->l1_seal.xor_acc;
    cav->rcu_blackboard[4] = (uint64_t)cav->daat_stamp;
    cav->last_solved_seal = cav->l1_seal.xor_acc;

    ps_fill_resp64(cav, req->opcode, evals, (uint16_t)cav->n2_count, resp);
    return PS_OK;
}

/* Minimal N2 sparse XOR repair collapsing H^1 -> 0 with exact N5 undo recording */
int psheaf_repair_n2_hwm1(PsCavity16K *cav, const PsHwm1Frame32 *req, PsHwm1Frame64 *resp) {
    if (!cav || !req || !resp) return PS_ERR_BOUNDS;
    if (!ps_hwm1_verify32_inbound(req, cav->hwm1_key)) {
        ps_zero_bytes(resp, sizeof(*resp));
        return PS_ERR_HWM1_TAMPER;
    }
    int rc = psheaf_compute_hwm1(cav, req, resp);
    if (rc != PS_OK) return rc;
    if (cav->dim_h1 == 0u) return PS_OK;

    uint32_t repaired_now = 0u;
    for (uint32_t half = 0u; half < 2u; ++half) {
        uint64_t cm = (half == 0u) ? cav->cocycle_mask_lo : cav->cocycle_mask_hi;
        uint32_t base = half * 64u;
        while (cm) {
            uint32_t bit = ps_ctz64(cm);
            cm &= (cm - 1ULL);
            uint32_t ei = base + bit;
            if (ei >= cav->n_edges) continue;
            PsEdge16 *e = &cav->edges[ei];
            uint64_t old_dig = ps_edge_digest(e, cav->hwm1_key);
            uint32_t prev_n3a = (e->pass_h_tag >> 30u) & 3u;
            uint8_t prev_st = cav->hwm1_edge_state[ei];
            uint32_t prev_hwm_n3a = ps_hwm1_state_n3a(prev_st);
            uint32_t prev_heat = ps_hwm1_state_heat(prev_st);
            psheaf_cohomology cw_t;
            cw_t.fq_target[0] = 0u;
            if (cav->field_mode == PS_FIELD_F2) {
                psheaf_f2_target_offset(&cw_t, (int64_t)e->rho_u, (int64_t)cav->stalk_val[e->u],
                                        (int64_t)e->rho_v, (int64_t)cav->stalk_val[e->v]);
            } else {
                psheaf_fq_coboundary_target(&cw_t, (int64_t)e->rho_u, (int64_t)cav->stalk_val[e->u],
                                            (int64_t)e->rho_v, (int64_t)cav->stalk_val[e->v]);
            }
            uint16_t target_off = (uint16_t)cw_t.fq_target[0];
            uint16_t xor_off = (uint16_t)(e->offset ^ target_off);
            if (cav->n5_top < PS_N5_UNDO_SLOTS) {
                PsN5Undo16 *u = &cav->n5_undo[cav->n5_top++];
                u->edge_idx = (uint16_t)ei;
                u->xor_offset = xor_off;
                u->xor_rho_v = 0u;
                /* Pack [10..8: prev_heat | 5..4: prev_hwm_n3a | 1..0: prev_passh_n3a] */
                u->prev_n3a = (uint16_t)((prev_heat << 8u) | (prev_hwm_n3a << 4u) | prev_n3a);
                u->prev_seal_xor = cav->l1_seal.xor_acc;
            } else {
                cav->undo_overflows++;
            }
            if (cav->n2_count < PS_N2_VAULT_SLOTS) {
                PsN2Delta16 *d = &cav->n2_vault[cav->n2_count++];
                d->edge_idx = (uint16_t)ei;
                d->xor_offset = xor_off;
                d->xor_rho_v = 0u;
                d->active = 1u;
                d->delta_mac = ps_siparx_mix((uint64_t)ei, (uint64_t)xor_off, cav->hwm1_key);
            }
            psheaf_repair_hwm1 rw;
            rw.edge_offset[0] = (uint32_t)e->offset;
            rw.edge_rho_v[0] = (uint32_t)e->rho_v;
            rw.edge_hwm1[0] = (uint32_t)prev_st;
            psheaf_n2_edge_repair(&rw, (int64_t)xor_off, 0,
                (int64_t)(prev_hwm_n3a ^ PS_N3A_REPAIRED_N2), (int64_t)prev_heat);
            e->offset = (uint16_t)rw.edge_offset[0];
            e->rho_v = (uint16_t)rw.edge_rho_v[0];
            cav->hwm1_edge_state[ei] = (uint8_t)rw.edge_hwm1[0];
            e->pass_h_tag = ps_edge_pass_h_compute(e, PS_N3A_REPAIRED_N2, 0u, cav->hwm1_key);
            uint64_t new_dig = ps_edge_digest(e, cav->hwm1_key);
            ps_l1_seal_apply(&cav->l1_seal, old_dig, new_dig);
            cav->last_solved_seal = 0ULL;
            repaired_now++;
        }
    }

    rc = psheaf_compute_hwm1(cav, req, resp);
    if (rc != PS_OK) return rc;
    resp->repaired_cnt = (uint16_t)repaired_now;
    ps_hwm1_sign64(resp, cav->hwm1_key);
    return (cav->dim_h1 == 0u) ? PS_OK : PS_ERR_UNREPAIRABLE;
}

/* Bidirectional fail-closed HWM1 N5 involutory XOR rewind (verifies n2_vault delta_mac!) */
int psheaf_rewind_n5_hwm1(PsCavity16K *cav, const PsHwm1Frame32 *req, PsHwm1Frame64 *resp) {
    if (!cav || !req || !resp) return PS_ERR_BOUNDS;
    if (!ps_hwm1_verify32_inbound(req, cav->hwm1_key)) {
        ps_zero_bytes(resp, sizeof(*resp));
        return PS_ERR_HWM1_TAMPER;
    }
    uint32_t steps = (req->aux == 0u) ? 1u : req->aux;
    if (cav->n5_top == 0u) return PS_ERR_UNDO_EMPTY;
    uint32_t done = 0u;
    while (done < steps && cav->n5_top > 0u) {
        /* Peek and verify bounds + n2_vault delta_mac BEFORE mutating n5_top/n2_count (fail-closed) */
        PsN5Undo16 u = cav->n5_undo[cav->n5_top - 1u];
        if (u.edge_idx >= cav->n_edges) {
            ps_zero_bytes(resp, sizeof(*resp));
            return PS_ERR_BOUNDS;
        }
        if (cav->n2_count > 0u) {
            const PsN2Delta16 *vd = &cav->n2_vault[cav->n2_count - 1u];
            uint64_t expect_mac = ps_siparx_mix((uint64_t)vd->edge_idx, (uint64_t)vd->xor_offset, cav->hwm1_key);
            if (!ps_ct_eq64(expect_mac, vd->delta_mac)) {
                ps_zero_bytes(resp, sizeof(*resp));
                return PS_ERR_PASS_H_TAMPER;
            }
            cav->n2_count--;
        }
        cav->n5_top--;
        PsEdge16 *e = &cav->edges[u.edge_idx];
        uint64_t cur_dig = ps_edge_digest(e, cav->hwm1_key);
        uint32_t prev_passh_n3a = (uint32_t)u.prev_n3a & 3u;
        uint32_t prev_hwm_n3a = ((uint32_t)u.prev_n3a >> 4u) & 3u;
        uint32_t prev_heat = ((uint32_t)u.prev_n3a >> 8u) & 7u;
        /* Mechanically synthesized glean 0.8.1 inverse laws (ZERO hand-written inverses!) */
        psheaf_repair_hwm1 rw;
        rw.edge_offset[0] = (uint32_t)e->offset;
        rw.edge_rho_v[0] = (uint32_t)e->rho_v;
        rw.edge_hwm1[0] = (uint32_t)cav->hwm1_edge_state[u.edge_idx];
        psheaf_n2_edge_repair_back(&rw, (int64_t)u.xor_offset, (int64_t)u.xor_rho_v,
            (int64_t)(prev_hwm_n3a ^ PS_N3A_REPAIRED_N2), (int64_t)prev_heat);
        e->offset = (uint16_t)rw.edge_offset[0];
        e->rho_v = (uint16_t)rw.edge_rho_v[0];
        cav->hwm1_edge_state[u.edge_idx] = (uint8_t)rw.edge_hwm1[0];
        e->pass_h_tag = ps_edge_pass_h_compute(e, prev_passh_n3a, 0u, cav->hwm1_key);
        uint64_t restored_dig = ps_edge_digest(e, cav->hwm1_key);
        rw.seal_xor[0] = cav->l1_seal.xor_acc;
        rw.seal_sum[0] = cav->l1_seal.sum_acc;
        rw.seal_cnt[0] = cav->l1_seal.change_count;
        psheaf_l1_seal_delta_back(&rw, (int64_t)restored_dig, (int64_t)cur_dig);
        cav->l1_seal.xor_acc = rw.seal_xor[0];
        cav->l1_seal.sum_acc = rw.seal_sum[0];
        cav->l1_seal.change_count = rw.seal_cnt[0];
        cav->last_solved_seal = 0ULL;
        done++;
    }
    cav->rcu_blackboard[3] = cav->l1_seal.xor_acc;
    ps_fill_resp64(cav, PS_OP_REWIND_N5, done, (uint16_t)cav->n2_count, resp);
    return PS_OK;
}

/* Unified 1-byte HWM1 opcode bus dispatcher (wires all PS_OP_* cleanly) */
int psheaf_dispatch_hwm1(PsCavity16K *cav, const PsHwm1Frame32 *req, PsHwm1Frame64 *resp) {
    if (!cav || !req || !resp) return PS_ERR_BOUNDS;
    if (!ps_hwm1_verify32_inbound(req, cav->hwm1_key)) {
        ps_zero_bytes(resp, sizeof(*resp));
        return PS_ERR_HWM1_TAMPER;
    }
    if (req->opcode == PS_OP_VERIFY_COMPLEX || req->opcode == PS_OP_COMPUTE_H0_H1 ||
        req->opcode == PS_OP_CAUSAL_GLUING || req->opcode == PS_OP_GPU_SWARM_TILE) {
        return psheaf_compute_hwm1(cav, req, resp);
    }
    if (req->opcode == PS_OP_REPAIR_N2) {
        return psheaf_repair_n2_hwm1(cav, req, resp);
    }
    if (req->opcode == PS_OP_REWIND_N5) {
        return psheaf_rewind_n5_hwm1(cav, req, resp);
    }
    if (req->opcode == PS_OP_SELFTEST) {
        PsSelftestReport48 rep;
        int rc = psheaf_selftest(cav, &rep);
        ps_zero_bytes(resp, sizeof(*resp));
        resp->opcode = PS_OP_SELFTEST;
        resp->dim_h0 = (uint16_t)rep.passed;
        resp->dim_h1 = (uint16_t)(rep.f2_errors + rep.f65521_errors);
        resp->eval_count = rep.vacuum_skipped;
        resp->sink_hash = rep.selftest_hash;
        resp->seal_l1_lo = cav->l1_seal.xor_acc;
        ps_hwm1_sign64(resp, cav->hwm1_key);
        return rc;
    }
    return PS_ERR_BOUNDS;
}

uint64_t psheaf_bench_ops(PsCavity16K *cav, uint32_t ops, uint32_t field_mode, uint32_t *vacuum_skips_out) {
    uint64_t sink = 0x9E3779B97F4A7C15ULL;
    PsHwm1Frame32 req;
    PsHwm1Frame64 resp;
    psheaf_init(cav, 16u, field_mode, 0x5053484541463031ULL);
    for (uint16_t i = 0u; i < 15u; ++i) {
        psheaf_add_edge(cav, i, (uint16_t)(i + 1u), 1u, 1u, (uint16_t)(i & 1u), 1u);
    }
    for (uint16_t i = 0u; i < 16u; ++i) {
        psheaf_add_edge(cav, i, i, 0u, 0u, 0u, 1u);
    }
    psheaf_add_edge(cav, 15u, 0u, 1u, 1u, 1u, 1u);

    ps_zero_bytes(&req, sizeof(req));
    req.opcode = PS_OP_COMPUTE_H0_H1;
    req.field_mode = (uint8_t)field_mode;
    req.flags = 1u;

    for (uint32_t t = 0u; t < ops; ++t) {
        PsEdge16 *ce = &cav->edges[31];
        uint64_t old_d = ps_edge_digest(ce, cav->hwm1_key);
        ce->offset ^= (uint16_t)(t & 1u);
        ce->pass_h_tag = ps_edge_pass_h_compute(ce, PS_N3A_ACTIVE, 0u, cav->hwm1_key);
        ps_l1_seal_apply(&cav->l1_seal, old_d, ps_edge_digest(ce, cav->hwm1_key));
        cav->last_solved_seal = 0ULL;
        req.epoch = t + 1u;
        req.payload_hash = cav->l1_seal.xor_acc;
        ps_hwm1_sign32(&req, cav->hwm1_key);
        psheaf_compute_hwm1(cav, &req, &resp);
        sink = ps_siparx_mix(sink, resp.sink_hash ^ resp.mac64, cav->hwm1_key);
    }
    if (vacuum_skips_out) *vacuum_skips_out = cav->vacuum_skips;
    return sink;
}

int psheaf_selftest(PsCavity16K *cav, PsSelftestReport48 *rep) {
    ps_zero_bytes(rep, sizeof(*rep));
    rep->cavity_bytes = (uint32_t)sizeof(PsCavity16K);

    PsHwm1Frame32 req;
    PsHwm1Frame64 resp;
    uint64_t h = 0x123456789ABCDEF0ULL;

    /* 1. F_2 Penrose triangle paradox -> L1 memo hit -> N2 repair -> HWM1 N5 rewind */
    psheaf_init(cav, 3u, PS_FIELD_F2, 0x5053484541463031ULL);
    psheaf_add_edge(cav, 0u, 1u, 1u, 1u, 0u, 1u);
    psheaf_add_edge(cav, 1u, 2u, 1u, 1u, 0u, 1u);
    psheaf_add_edge(cav, 2u, 0u, 1u, 1u, 1u, 1u);
    psheaf_add_edge(cav, 0u, 0u, 0u, 0u, 0u, 1u);

    PsEdge16 snap_edges[4];
    ps_copy_bytes(snap_edges, cav->edges, sizeof(snap_edges));
    uint64_t snap_seal_xor = cav->l1_seal.xor_acc;

    ps_zero_bytes(&req, sizeof(req));
    req.opcode = PS_OP_VERIFY_COMPLEX;
    req.field_mode = PS_FIELD_F2;
    req.flags = 1u;
    req.epoch = 1u;
    ps_hwm1_sign32(&req, cav->hwm1_key);

    if (psheaf_dispatch_hwm1(cav, &req, &resp) != PS_OK || resp.dim_h1 != 1u || resp.dim_h0 != 1u) {
        rep->f2_errors++;
    }
    /* Verify 1-byte HWM1 edge state table marked paradox edge as PARADOX_QUAR */
    if (ps_hwm1_state_n3a(cav->hwm1_edge_state[2]) != PS_N3A_PARADOX_QUAR) rep->f2_errors++;
    h = ps_siparx_mix(h, resp.sink_hash, cav->hwm1_key);

    /* Test L1 O(1) seal memoization hit on unchanged repeat query */
    req.opcode = PS_OP_COMPUTE_H0_H1;
    ps_hwm1_sign32(&req, cav->hwm1_key);
    if (psheaf_compute_hwm1(cav, &req, &resp) != PS_OK || cav->memo_hits != 1u || resp.eval_count != 0u) {
        rep->f2_errors++;
    }

    req.opcode = PS_OP_REPAIR_N2;
    ps_hwm1_sign32(&req, cav->hwm1_key);
    if (psheaf_repair_n2_hwm1(cav, &req, &resp) != PS_OK || resp.dim_h1 != 0u) {
        rep->f2_errors++;
    }
    h = ps_siparx_mix(h, resp.sink_hash, cav->hwm1_key);

    req.opcode = PS_OP_REWIND_N5;
    req.aux = 1u;
    ps_hwm1_sign32(&req, cav->hwm1_key);
    if (psheaf_rewind_n5_hwm1(cav, &req, &resp) != PS_OK) rep->rewind_errors++;
    if (ps_cmp_bytes(snap_edges, cav->edges, sizeof(snap_edges)) != 0 ||
        cav->l1_seal.xor_acc != snap_seal_xor) {
        rep->rewind_errors++;
    }
    uint32_t vac_total = cav->vacuum_skips;

    /* 2. F_65521 weighted holonomy cycle + CT zero-LUT Barrett inverse check */
    for (uint16_t a = 1u; a <= 128u; ++a) {
        if (ps_fq_mul(a, ps_fq_inv(a)) != 1u) rep->f65521_errors++;
    }
    psheaf_init(cav, 3u, PS_FIELD_F65521, 0x5053484541463031ULL);
    psheaf_add_edge(cav, 0u, 1u, 3u, 5u, 7u, 1u);
    psheaf_add_edge(cav, 1u, 2u, 5u, 7u, 11u, 1u);
    psheaf_add_edge(cav, 0u, 2u, 3u, 7u, 19u, 1u);
    psheaf_add_edge(cav, 0u, 0u, 0u, 0u, 0u, 1u);

    ps_zero_bytes(&req, sizeof(req));
    req.opcode = PS_OP_COMPUTE_H0_H1;
    req.field_mode = PS_FIELD_F65521;
    req.flags = 1u;
    req.epoch = 2u;
    ps_hwm1_sign32(&req, cav->hwm1_key);
    if (psheaf_compute_hwm1(cav, &req, &resp) != PS_OK || resp.dim_h1 != 1u) rep->f65521_errors++;
    h = ps_siparx_mix(h, resp.sink_hash, cav->hwm1_key);

    req.opcode = PS_OP_REPAIR_N2;
    ps_hwm1_sign32(&req, cav->hwm1_key);
    if (psheaf_repair_n2_hwm1(cav, &req, &resp) != PS_OK || resp.dim_h1 != 0u) rep->f65521_errors++;
    h = ps_siparx_mix(h, resp.sink_hash, cav->hwm1_key);

    req.opcode = PS_OP_REWIND_N5;
    req.aux = 1u;
    ps_hwm1_sign32(&req, cav->hwm1_key);
    if (psheaf_rewind_n5_hwm1(cav, &req, &resp) != PS_OK) rep->rewind_errors++;

    /* 2b. Verify mechanically synthesized glean 0.8.1 *_back round-trip exactness */
    {
        psheaf_repair_hwm1 rw_rt, rw_snap;
        ps_zero_bytes(&rw_rt, sizeof(rw_rt));
        rw_rt.sip_v0[0] = 0x1122334455667788ULL;
        rw_rt.sip_v1[0] = 0x99AABBCCDDEEFF00ULL;
        rw_rt.edge_hwm1[0] = 0x5Au;
        rw_rt.vert_hwm1_u[0] = 0x41u;
        rw_rt.vert_hwm1_v[0] = 0x42u;
        ps_copy_bytes(&rw_snap, &rw_rt, sizeof(rw_rt));
        psheaf_siparx_rounds(&rw_rt);
        psheaf_siparx_rounds_back(&rw_rt);
        psheaf_hwm1_edge_heat_step(&rw_rt, 2, 3);
        psheaf_hwm1_edge_heat_step_back(&rw_rt, 2, 3);
        psheaf_hwm1_vert_flux_step(&rw_rt, 1, 2, 1, 3);
        psheaf_hwm1_vert_flux_step_back(&rw_rt, 1, 2, 1, 3);
        if (ps_cmp_bytes(&rw_rt, &rw_snap, sizeof(rw_rt)) != 0) rep->rewind_errors++;

        psheaf_cohomology cw_rt, cw_snap;
        ps_zero_bytes(&cw_rt, sizeof(cw_rt));
        cw_rt.dim_h0[0] = 8u;
        ps_copy_bytes(&cw_snap, &cw_rt, sizeof(cw_rt));
        psheaf_f2_coboundary_build(&cw_rt, 1, 2, 1, 1, 1);
        psheaf_f2_elim_pivot(&cw_rt, 6ULL, 1);
        psheaf_f2_target_offset(&cw_rt, 1, 1, 1, 0);
        psheaf_fq_coboundary_target(&cw_rt, 3, 5, 7, 11);
        psheaf_h0_rank_update(&cw_rt, 1);
        psheaf_h1_cocycle_accum(&cw_rt, 5, 1);
        psheaf_wafom_coboundary_step(&cw_rt, 17, 100, 200, 300, 0);
        psheaf_wafom_coboundary_step_back(&cw_rt, 17, 100, 200, 300, 0);
        psheaf_h1_cocycle_accum_back(&cw_rt, 5, 1);
        psheaf_h0_rank_update_back(&cw_rt, 1);
        psheaf_fq_coboundary_target_back(&cw_rt, 3, 5, 7, 11);
        psheaf_f2_target_offset_back(&cw_rt, 1, 1, 1, 0);
        psheaf_f2_elim_pivot_back(&cw_rt, 6ULL, 1);
        psheaf_f2_coboundary_build_back(&cw_rt, 1, 2, 1, 1, 1);
        if (ps_cmp_bytes(&cw_rt, &cw_snap, sizeof(cw_rt)) != 0) rep->rewind_errors++;
    }

    /* 2c. Adversarial F_65521 boundaries (0, 65520), multi-edge paradox (dim_h1 >= 2),
     *     repeated N5 involutory rewind (memcmp == 0), and fail-closed n2_vault tamper */
    if (ps_fq_add(65520u, 1u) != 0u || ps_fq_sub(0u, 1u) != 65520u ||
        ps_fq_mul(65520u, 65520u) != 1u || ps_fq_inv(65520u) != 65520u ||
        ps_fq_inv(0u) != 0u || ps_fq_reduce(0ULL) != 0u ||
        ps_fq_reduce(65520ULL) != 65520u || ps_fq_reduce(65521ULL) != 0u) {
        rep->f65521_errors++;
    }
    {
        psheaf_init(cav, 6u, PS_FIELD_F2, 0x5053484541463031ULL);
        psheaf_add_edge(cav, 0u, 1u, 1u, 1u, 0u, 1u);
        psheaf_add_edge(cav, 1u, 2u, 1u, 1u, 0u, 1u);
        psheaf_add_edge(cav, 2u, 0u, 1u, 1u, 1u, 1u);
        psheaf_add_edge(cav, 3u, 4u, 1u, 1u, 0u, 1u);
        psheaf_add_edge(cav, 4u, 5u, 1u, 1u, 0u, 1u);
        psheaf_add_edge(cav, 5u, 3u, 1u, 1u, 1u, 1u);

        ps_zero_bytes(&req, sizeof(req));
        req.opcode = PS_OP_COMPUTE_H0_H1;
        req.field_mode = PS_FIELD_F2;
        req.flags = 1u;
        req.epoch = 3u;
        ps_hwm1_sign32(&req, cav->hwm1_key);
        if (psheaf_compute_hwm1(cav, &req, &resp) != PS_OK || resp.dim_h1 != 2u) rep->f2_errors++;

        PsEdge16 m_edges[6];
        uint8_t m_states[6];
        ps_copy_bytes(m_edges, cav->edges, sizeof(m_edges));
        ps_copy_bytes(m_states, cav->hwm1_edge_state, sizeof(m_states));
        uint64_t m_seal_xor = cav->l1_seal.xor_acc;

        for (uint32_t cyc = 0u; cyc < 2u; ++cyc) {
            req.opcode = PS_OP_REPAIR_N2;
            req.aux = 0u;
            ps_hwm1_sign32(&req, cav->hwm1_key);
            if (psheaf_repair_n2_hwm1(cav, &req, &resp) != PS_OK || resp.dim_h1 != 0u ||
                cav->n5_top != 2u) rep->f2_errors++;

            /* Tampered n2_vault delta_mac must fail closed WITHOUT decrementing n5_top */
            if (cyc == 0u && cav->n2_count > 0u) {
                uint32_t saved_top = cav->n5_top;
                uint32_t saved_n2 = cav->n2_count;
                cav->n2_vault[cav->n2_count - 1u].delta_mac ^= 1ULL;
                req.opcode = PS_OP_REWIND_N5;
                req.aux = 1u;
                ps_hwm1_sign32(&req, cav->hwm1_key);
                if (psheaf_rewind_n5_hwm1(cav, &req, &resp) != PS_ERR_PASS_H_TAMPER ||
                    cav->n5_top != saved_top || cav->n2_count != saved_n2) {
                    rep->rewind_errors++;
                }
                cav->n2_vault[cav->n2_count - 1u].delta_mac ^= 1ULL;
            }

            req.opcode = PS_OP_REWIND_N5;
            req.aux = 2u;
            ps_hwm1_sign32(&req, cav->hwm1_key);
            if (psheaf_rewind_n5_hwm1(cav, &req, &resp) != PS_OK ||
                ps_cmp_bytes(m_edges, cav->edges, sizeof(m_edges)) != 0 ||
                (cyc == 0u && ps_cmp_bytes(m_states, cav->hwm1_edge_state, sizeof(m_states)) != 0) ||
                ps_hwm1_state_n3a(cav->hwm1_edge_state[2]) != PS_N3A_PARADOX_QUAR ||
                ps_hwm1_state_n3a(cav->hwm1_edge_state[5]) != PS_N3A_PARADOX_QUAR ||
                cav->l1_seal.xor_acc != m_seal_xor) {
                rep->rewind_errors++;
            }
        }
    }

    /* 3. 128/128 Pass-H + 256/256 HWM1 single-bit tamper refusal */
    rep->pass_h_tamper_tested = 128u;
    for (uint32_t bit = 0u; bit < 128u; ++bit) {
        uint8_t raw[16];
        ps_copy_bytes(raw, &cav->edges[0], 16u);
        raw[bit >> 3u] ^= (uint8_t)(1u << (bit & 7u));
        PsEdge16 mutated;
        ps_copy_bytes(&mutated, raw, 16u);
        if (!ps_edge_pass_h_verify(&mutated, cav->hwm1_key)) rep->pass_h_tamper_caught++;
    }
    rep->hwm1_tamper_tested = 256u;
    for (uint32_t bit = 0u; bit < 256u; ++bit) {
        uint8_t raw[32];
        ps_copy_bytes(raw, &req, 32u);
        raw[bit >> 3u] ^= (uint8_t)(1u << (bit & 7u));
        PsHwm1Frame32 mutated;
        ps_copy_bytes(&mutated, raw, 32u);
        if (psheaf_compute_hwm1(cav, &mutated, &resp) == PS_ERR_HWM1_TAMPER) {
            rep->hwm1_tamper_caught++;
        }
    }
    for (uint64_t d = 1u; d <= 64u; ++d) {
        if (!ps_hutter_2x_mdl_accept(0u, d)) rep->mdl_nc_rejected++;
    }

    rep->vacuum_skipped = vac_total + cav->vacuum_skips;
    rep->selftest_hash = (uint32_t)(h ^ (h >> 32u));
    rep->passed = (rep->f2_errors == 0u &&
                   rep->f65521_errors == 0u &&
                   rep->rewind_errors == 0u &&
                   rep->pass_h_tamper_caught == 128u &&
                   rep->hwm1_tamper_caught == 256u &&
                   rep->mdl_nc_rejected == 64u) ? 1u : 0u;
    return rep->passed ? PS_OK : PS_ERR_UNREPAIRABLE;
}

/* ---- Freestanding WASM Exports (0 host imports, bidirectional HWM1 across JS <-> WASM) ---- */
static PsCavity16K g_ps_cav;
static PsSelftestReport48 g_ps_rep;
static PsHwm1Frame32 g_ps_req32;
static PsHwm1Frame64 g_ps_frame64;

#if defined(__wasm__)
#define PS_WASM_EXPORT __attribute__((visibility("default")))
#else
#define PS_WASM_EXPORT
#endif

PS_WASM_EXPORT const PsSelftestReport48 *psheaf_wasm_report_ptr(void) { return &g_ps_rep; }
PS_WASM_EXPORT PsHwm1Frame32 *psheaf_wasm_req32_ptr(void) { return &g_ps_req32; }
PS_WASM_EXPORT const PsHwm1Frame64 *psheaf_wasm_frame64_ptr(void) { return &g_ps_frame64; }

PS_WASM_EXPORT int psheaf_wasm_dispatch_hwm1(void) {
    if (g_ps_cav.hwm1_key == 0ULL) psheaf_init(&g_ps_cav, 3u, PS_FIELD_F2, 0x5053484541463031ULL);
    if (g_ps_req32.opcode == PS_OP_SELFTEST) {
        if (!ps_hwm1_verify32_inbound(&g_ps_req32, g_ps_cav.hwm1_key)) return PS_ERR_HWM1_TAMPER;
        int rc = psheaf_selftest(&g_ps_cav, &g_ps_rep);
        ps_zero_bytes(&g_ps_frame64, sizeof(g_ps_frame64));
        g_ps_frame64.opcode = PS_OP_SELFTEST;
        g_ps_frame64.dim_h0 = (uint16_t)g_ps_rep.passed;
        g_ps_frame64.sink_hash = g_ps_rep.selftest_hash;
        g_ps_frame64.seal_l1_lo = g_ps_cav.l1_seal.xor_acc;
        ps_hwm1_sign64(&g_ps_frame64, g_ps_cav.hwm1_key);
        return rc;
    }
    return psheaf_dispatch_hwm1(&g_ps_cav, &g_ps_req32, &g_ps_frame64);
}

PS_WASM_EXPORT uint64_t psheaf_wasm_bench(uint32_t ops, uint32_t field_mode) {
    uint32_t skips = 0u;
    uint64_t sink = psheaf_bench_ops(&g_ps_cav, ops, field_mode, &skips);
    g_ps_rep.vacuum_skipped = skips;
    return sink;
}

PS_WASM_EXPORT uint32_t psheaf_wasm_demo_triangle(uint32_t fix_mode) {
    PsHwm1Frame32 req;
    psheaf_init(&g_ps_cav, 3u, PS_FIELD_F2, 0x5053484541463031ULL);
    psheaf_add_edge(&g_ps_cav, 0u, 1u, 1u, 1u, 0u, 1u);
    psheaf_add_edge(&g_ps_cav, 1u, 2u, 1u, 1u, 0u, 1u);
    psheaf_add_edge(&g_ps_cav, 2u, 0u, 1u, 1u, 1u, 1u);
    ps_zero_bytes(&req, sizeof(req));
    req.opcode = fix_mode ? PS_OP_REPAIR_N2 : PS_OP_COMPUTE_H0_H1;
    req.field_mode = PS_FIELD_F2;
    req.flags = 1u;
    req.epoch = 1u;
    ps_hwm1_sign32(&req, g_ps_cav.hwm1_key);
    psheaf_dispatch_hwm1(&g_ps_cav, &req, &g_ps_frame64);
    if (!ps_hwm1_verify64_inbound(&g_ps_frame64, g_ps_cav.hwm1_key)) return 0xFFFFFFFFu;
    return g_ps_frame64.dim_h1;
}

#ifdef PSHEAF_NATIVE_MAIN
static long ps_vmhwm_kb(void) {
    char buf[1024];
    int fd = open("/proc/self/status", O_RDONLY);
    if (fd < 0) return 0L;
    ssize_t n = read(fd, buf, sizeof(buf) - 1u);
    close(fd);
    if (n <= 0) return 0L;
    buf[n] = '\0';
    const char *p = strstr(buf, "VmHWM:");
    return p ? strtol(p + 6, NULL, 10) : 0L;
}

static double ps_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static int ps_hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static int ps_cli_verify_hwm1_stdin(void) {
    char buf[256];
    ps_zero_bytes(buf, sizeof(buf));
    if (!fgets(buf, (int)sizeof(buf), stdin)) {
        fprintf(stderr, "psheaf: empty HWM1 stdin\n");
        return 1;
    }
    uint8_t raw[64];
    for (int i = 0; i < 64; ++i) {
        int hi = ps_hex_nibble(buf[2 * i]);
        int lo = ps_hex_nibble(buf[2 * i + 1]);
        if (hi < 0 || lo < 0) {
            fprintf(stderr, "psheaf: malformed hex HWM1 frame\n");
            return 2;
        }
        raw[i] = (uint8_t)((hi << 4) | lo);
    }
    if (buf[128] != '\0' && buf[128] != '\n' && buf[128] != '\r') {
        fprintf(stderr, "psheaf: trailing garbage after HWM1 frame\n");
        return 2;
    }
    PsHwm1Frame64 in_f;
    ps_copy_bytes(&in_f, raw, 64u);
    uint64_t bridge_key = 0x5053484541463031ULL;
    if (!ps_hwm1_verify64_inbound(&in_f, bridge_key)) {
        fprintf(stderr, "psheaf: FAIL-CLOSED HWM1 inbound MAC mismatch!\n");
        return 3;
    }
    if (in_f.n_verts < 3u || in_f.n_verts > PS_MAX_VERTS) {
        fprintf(stderr, "psheaf: invalid vertex count in HWM1 frame\n");
        return 2;
    }
    psheaf_init(&g_ps_cav, in_f.n_verts, in_f.field_mode, bridge_key);
    uint64_t bits = in_f.cocycle_mask_lo;
    psheaf_add_edge(&g_ps_cav, 0u, 1u, 1u, 1u, (uint16_t)(bits & 1ULL), 1u);
    psheaf_add_edge(&g_ps_cav, 1u, 2u, 1u, 1u, (uint16_t)((bits >> 1u) & 1ULL), 1u);
    psheaf_add_edge(&g_ps_cav, 2u, 0u, 1u, 1u, (uint16_t)((bits >> 2u) & 1ULL), 1u);

    PsHwm1Frame32 req;
    PsHwm1Frame64 resp;
    ps_zero_bytes(&req, sizeof(req));
    req.opcode = PS_OP_CAUSAL_GLUING;
    req.field_mode = in_f.field_mode;
    req.flags = 1u;
    req.epoch = 1u;
    req.payload_hash = in_f.sink_hash;
    ps_hwm1_sign32(&req, bridge_key);
    int rc = psheaf_dispatch_hwm1(&g_ps_cav, &req, &resp);
    if (rc != PS_OK) return 4;
    printf("{\"status\":\"VERIFIED_HWM1_PIPE\",\"inbound_mac_ok\":true,\"dim_h0\":%u,\"dim_h1\":%u,"
           "\"gluing_verdict\":\"%s\",\"cocycle_mask\":\"0x%llx\",\"sink_hash\":\"0x%016llx\"}\n",
           resp.dim_h0, resp.dim_h1,
           (resp.dim_h1 == 0u) ? "CONSISTENT_GLOBAL_SCM" : "PARADOX_H1_OBSTRUCTION",
           (unsigned long long)resp.cocycle_mask_lo,
           (unsigned long long)resp.sink_hash);
    return 0;
}

int main(int argc, char **argv) {
    const char *cmd = "verify";
    if (argc > 1) cmd = argv[1];
    if (strcmp(cmd, "verify") == 0) {
        if (argc > 2 && strcmp(argv[2], "--hwm1-stdin") == 0) {
            return ps_cli_verify_hwm1_stdin();
        }
        psheaf_selftest(&g_ps_cav, &g_ps_rep);
        printf("{\"status\":\"%s\",\"cavity_bytes\":%u,\"f2_errors\":%u,\"f65521_errors\":%u,"
               "\"rewind_errors\":%u,\"pass_h_tamper\":\"%u/%u\",\"hwm1_tamper\":\"%u/%u\","
               "\"mdl_nc_rejected\":\"%u/64\",\"vacuum_skipped\":%u,\"selftest_hash\":\"0x%08x\"}\n",
               g_ps_rep.passed ? "PASS" : "FAIL",
               g_ps_rep.cavity_bytes, g_ps_rep.f2_errors, g_ps_rep.f65521_errors,
               g_ps_rep.rewind_errors,
               g_ps_rep.pass_h_tamper_caught, g_ps_rep.pass_h_tamper_tested,
               g_ps_rep.hwm1_tamper_caught, g_ps_rep.hwm1_tamper_tested,
               g_ps_rep.mdl_nc_rejected, g_ps_rep.vacuum_skipped, g_ps_rep.selftest_hash);
        return g_ps_rep.passed ? 0 : 1;
    }
    if (strcmp(cmd, "bench") == 0) {
        uint32_t ops = 100000u;
        uint32_t fmode = PS_FIELD_F2;
        for (int i = 2; i < argc; ++i) {
            if (strcmp(argv[i], "--ops") == 0 && i + 1 < argc) ops = (uint32_t)strtoul(argv[++i], NULL, 10);
            else if (strcmp(argv[i], "--f65521") == 0) fmode = PS_FIELD_F65521;
        }
        uint32_t skips = 0u;
        double t0 = ps_now_ms();
        uint64_t sink = psheaf_bench_ops(&g_ps_cav, ops, fmode, &skips);
        double dt = ps_now_ms() - t0;
        double mops = 0.0;
        if (dt > 0.0) mops = (double)ops / (dt * 1000.0);
        long rss_kb = ps_vmhwm_kb();
        printf("{\"mode\":\"%s\",\"ops\":%u,\"elapsed_ms\":%.3f,\"mops_s\":%.3f,"
               "\"vacuum_skips\":%u,\"cavity_bytes\":%zu,\"peak_rss_kb\":%ld,\"sink\":\"0x%016llx\"}\n",
               (fmode == PS_FIELD_F2) ? "F2_SWAR" : "F65521_BARRETT",
               ops, dt, mops, skips, sizeof(PsCavity16K), rss_kb, (unsigned long long)sink);
        return 0;
    }
    if (strcmp(cmd, "demo-paradox") == 0) {
        uint32_t h1_before = psheaf_wasm_demo_triangle(0u);
        uint64_t cocycle_before = g_ps_frame64.cocycle_mask_lo;
        uint32_t h1_after = psheaf_wasm_demo_triangle(1u);
        printf("{\"demo\":\"penrose_triangle_f2\",\"dim_h1_before\":%u,\"cocycle_mask\":\"0x%llx\","
               "\"dim_h1_after_n2_repair\":%u,\"cavity_bytes\":%zu}\n",
               h1_before, (unsigned long long)cocycle_before, h1_after, sizeof(PsCavity16K));
        return 0;
    }
    fprintf(stderr, "Usage: psheaf [verify [--hwm1-stdin] | bench [--ops N] [--f65521] | demo-paradox]\n");
    return 1;
}
#endif /* PSHEAF_NATIVE_MAIN */
