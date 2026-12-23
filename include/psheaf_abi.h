/* psheaf_abi.h — Pure-Softspace / Pure-Softerspace Locked POD ABI for psheaf v1.1.0
 * Zero dependencies, zero hot LUTs, zero libm, <= 16 KiB L1d hot cavity, constant-time MAC/F_q.
 * 1-byte HWM1 state tables ([2b N3a | 3b defect heat | 3b coupling flux]),
 * bidirectional fail-closed HWM1 framing across CPU/GPU/WASM/pipe, L1 seal memoization,
 * Pass-H 26-bit integrity, N2 sparse XOR repair vault, N5 involutory rewind.
 */
#ifndef PSHEAF_ABI_H
#define PSHEAF_ABI_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Locked Constants & Roofline Caps ---- */
#define PS_MAX_VERTS          64u
#define PS_MAX_EDGES         128u
#define PS_N2_VAULT_SLOTS     64u
#define PS_N5_UNDO_SLOTS      64u
#define PS_PRIME_Q         65521u  /* Largest 16-bit prime (2^16 - 15) */
#define PS_HWM1_MAGIC 0x314D5748u  /* "HWM1" little-endian */
#define PS_DAAT_MAGIC 0xDA025348u  /* Da'at-20 Sheaf certification magic */
#define PS_L1D_CAP_BYTES   16384u

/* Field modes */
#define PS_FIELD_F2            0u
#define PS_FIELD_F65521        1u

/* N3a 2-bit orthogonal regime trits (0 = VACUUM skip -> 0 FLOPs) */
#define PS_N3A_VACUUM          0u
#define PS_N3A_ACTIVE          1u
#define PS_N3A_REPAIRED_N2     2u
#define PS_N3A_PARADOX_QUAR    3u

/* 1-byte HWM1 state byte pack/unpack: [bits 7..6: N3a | bits 5..3: defect heat | bits 2..0: coupling flux] */
static inline uint8_t ps_hwm1_state_pack(uint32_t n3a, uint32_t heat, uint32_t flux) {
    return (uint8_t)(((n3a & 3u) << 6u) | ((heat & 7u) << 3u) | (flux & 7u));
}
static inline uint32_t ps_hwm1_state_n3a(uint8_t s)  { return ((uint32_t)s >> 6u) & 3u; }
static inline uint32_t ps_hwm1_state_heat(uint8_t s) { return ((uint32_t)s >> 3u) & 7u; }
static inline uint32_t ps_hwm1_state_flux(uint8_t s) { return (uint32_t)s & 7u; }

/* 1-byte HWM1 opcode bus (all 7 opcodes actively dispatched) */
#define PS_OP_VERIFY_COMPLEX   0x01u
#define PS_OP_COMPUTE_H0_H1    0x02u
#define PS_OP_REPAIR_N2        0x03u
#define PS_OP_REWIND_N5        0x04u
#define PS_OP_GPU_SWARM_TILE   0x05u
#define PS_OP_CAUSAL_GLUING    0x06u
#define PS_OP_SELFTEST         0x07u

/* Status codes */
#define PS_OK                  0
#define PS_ERR_HWM1_TAMPER    -1
#define PS_ERR_BOUNDS         -2
#define PS_ERR_PASS_H_TAMPER  -3
#define PS_ERR_MDL_REJECT     -4
#define PS_ERR_UNREPAIRABLE   -5
#define PS_ERR_UNDO_EMPTY     -6

/* ---- 16-Byte Pass-H Tagged Sheaf Edge Cell (AP-2 Locked) ---- */
typedef struct {
    uint16_t u;
    uint16_t v;
    uint16_t rho_u;
    uint16_t rho_v;
    uint16_t offset;
    uint16_t weight;
    uint32_t pass_h_tag;
} PsEdge16;

/* ---- 32-Byte Bidirectional HWM1 Opcode Bus Frame (INV-003) ---- */
typedef struct {
    uint32_t magic;
    uint8_t  opcode;
    uint8_t  field_mode;
    uint16_t flags;
    uint32_t epoch;
    uint32_t aux;
    uint64_t payload_hash;
    uint64_t mac64;
} PsHwm1Frame32;

/* ---- 64-Byte Extended HWM1 Frame (GPU <-> CPU, WASM <-> JS & pcausal Pipe Interop) ---- */
typedef struct {
    uint32_t magic;
    uint8_t  opcode;
    uint8_t  field_mode;
    uint16_t n_verts;
    uint16_t n_edges;
    uint16_t dim_h0;
    uint16_t dim_h1;
    uint16_t repaired_cnt;
    uint64_t cocycle_mask_lo;
    uint64_t cocycle_mask_hi;
    uint64_t eval_count;
    uint64_t sink_hash;
    uint64_t seal_l1_lo;
    uint64_t mac64;
} PsHwm1Frame64;

/* ---- 20-Byte L1 O(changed) Incremental Seal ---- */
typedef struct {
    uint64_t xor_acc;
    uint64_t sum_acc;
    uint32_t change_count;
} PsIncSeal20;

/* ---- 16-Byte N2 Sparse Repair Delta Entry ---- */
typedef struct {
    uint16_t edge_idx;
    uint16_t xor_offset;
    uint16_t xor_rho_v;
    uint16_t active;
    uint64_t delta_mac;
} PsN2Delta16;

/* ---- 16-Byte N5 Involutory XOR Undo Entry ---- */
typedef struct {
    uint16_t edge_idx;
    uint16_t xor_offset;
    uint16_t xor_rho_v;
    uint16_t prev_n3a;
    uint64_t prev_seal_xor;
} PsN5Undo16;

/* ---- 48-Byte Selftest & Verification Report (WASM/Native ABI) ---- */
typedef struct {
    uint32_t passed;
    uint32_t f2_errors;
    uint32_t f65521_errors;
    uint32_t pass_h_tamper_caught;
    uint32_t pass_h_tamper_tested;
    uint32_t hwm1_tamper_caught;
    uint32_t hwm1_tamper_tested;
    uint32_t rewind_errors;
    uint32_t mdl_nc_rejected;
    uint32_t selftest_hash;
    uint32_t cavity_bytes;
    uint32_t vacuum_skipped;
} PsSelftestReport48;

/* ---- <= 16 KiB L1d Hot Cellular Sheaf Cavity (AP-1 Strict Lock) ---- */
typedef struct {
    uint32_t n_verts;
    uint32_t n_edges;
    uint32_t field_mode;
    uint32_t epoch;
    uint32_t dim_h0;
    uint32_t dim_h1;
    uint32_t n2_count;
    uint32_t n5_top;
    uint32_t undo_overflows;
    uint32_t vacuum_skips;
    uint32_t memo_hits;
    uint32_t daat_stamp;
    uint64_t hwm1_key;
    uint64_t last_solved_seal;                  /* L1 O(1) seal memoization cache */
    uint64_t active_edge_mask_lo;
    uint64_t active_edge_mask_hi;
    uint64_t cocycle_mask_lo;
    uint64_t cocycle_mask_hi;
    uint8_t  hwm1_edge_state[PS_MAX_EDGES];     /* 128 B: 1-byte HWM1 state [2b N3a|3b heat|3b flux] */
    uint8_t  hwm1_vert_state[PS_MAX_VERTS];     /*  64 B: 1-byte HWM1 vertex flux/heat state */
    uint16_t stalk_val[PS_MAX_VERTS];           /* 128 B */
    PsEdge16 edges[PS_MAX_EDGES];               /* 2,048 B */
    PsN2Delta16 n2_vault[PS_N2_VAULT_SLOTS];    /* 1,024 B */
    PsN5Undo16 n5_undo[PS_N5_UNDO_SLOTS];       /* 1,024 B */
    union {
        uint64_t f2_rows[PS_MAX_EDGES];
        uint16_t fq_mat[PS_MAX_VERTS][PS_MAX_VERTS];
    } scratch;                                  /* 8,192 B */
    uint16_t fq_rhs[PS_MAX_VERTS];              /* 128 B */
    uint16_t fq_sol[PS_MAX_VERTS];              /* 128 B */
    PsIncSeal20 l1_seal;                        /* 24 B padded */
    uint64_t rcu_blackboard[8];                 /* 64 B zero-IPC memo/summary */
} PsCavity16K;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(PsEdge16) == 16u, "PsEdge16 must be 16 B (AP-2)");
_Static_assert(sizeof(PsHwm1Frame32) == 32u, "PsHwm1Frame32 must be 32 B");
_Static_assert(sizeof(PsHwm1Frame64) == 64u, "PsHwm1Frame64 must be 64 B");
_Static_assert(sizeof(PsN2Delta16) == 16u, "PsN2Delta16 must be 16 B");
_Static_assert(sizeof(PsN5Undo16) == 16u, "PsN5Undo16 must be 16 B");
_Static_assert(sizeof(PsSelftestReport48) == 48u, "PsSelftestReport48 must be 48 B");
_Static_assert(sizeof(PsCavity16K) <= PS_L1D_CAP_BYTES, "PsCavity16K exceeds 16 KiB L1d roofline (AP-1)");
#endif

/* ---- Constant-Time Branchless Primitives (Zero CT Branch/Div Leaks) ---- */
static inline int ps_ct_eq32(uint32_t a, uint32_t b) {
    uint32_t d = a ^ b;
    return (int)(1u ^ ((d | (0u - d)) >> 31u));
}

static inline int ps_ct_eq64(uint64_t a, uint64_t b) {
    uint64_t d = a ^ b;
    return (int)(1u ^ (uint32_t)((d | (0ULL - d)) >> 63u));
}

static inline uint64_t ps_rotl64(uint64_t x, uint32_t r) {
    uint32_t s = r & 63u;
    return (x << s) | (x >> ((64u - s) & 63u));
}

static inline uint32_t ps_ctz64(uint64_t x) {
    if (x == 0u) return 64u;
#if defined(__GNUC__) || defined(__clang__)
    return (uint32_t)__builtin_ctzll(x);
#else
    uint32_t n = 0u;
    while ((x & 1u) == 0u) { x >>= 1u; n++; }
    return n;
#endif
}

/* Keyed SipARX-64 word mixer (zero LUT, zero division, strictly constant-time) */
static inline uint64_t ps_siparx_mix(uint64_t acc, uint64_t word, uint64_t key) {
    uint64_t v0 = acc ^ key ^ 0x736f6d6570736575ULL;
    uint64_t v1 = word ^ 0x646f72616e646f6dULL;
    v0 += v1; v1 = ps_rotl64(v1, 13u); v1 ^= v0; v0 = ps_rotl64(v0, 32u);
    v0 += v1; v1 = ps_rotl64(v1, 17u); v1 ^= v0; v0 = ps_rotl64(v0, 21u);
    v0 += v1; v1 = ps_rotl64(v1, 16u); v1 ^= v0;
    return v0 ^ v1;
}

/* Branchless Zero-LUT Barrett reduction mod q = 65521 (0 ternary cmp branches!) */
static inline uint16_t ps_fq_reduce(uint64_t a) {
    uint64_t q_est = (a * 65551ULL) >> 32u;
    uint64_t r = a - q_est * (uint64_t)PS_PRIME_Q;
    uint64_t m1 = 0ULL - (uint64_t)(r >= (uint64_t)PS_PRIME_Q);
    r -= m1 & (uint64_t)PS_PRIME_Q;
    uint64_t m2 = 0ULL - (uint64_t)(r >= (uint64_t)PS_PRIME_Q);
    r -= m2 & (uint64_t)PS_PRIME_Q;
    return (uint16_t)r;
}

static inline uint16_t ps_fq_add(uint16_t a, uint16_t b) {
    uint32_t s = (uint32_t)a + (uint32_t)b;
    uint32_t m = 0u - (uint32_t)(s >= PS_PRIME_Q);
    return (uint16_t)(s - (m & PS_PRIME_Q));
}

static inline uint16_t ps_fq_sub(uint16_t a, uint16_t b) {
    uint32_t d = (uint32_t)a + PS_PRIME_Q - (uint32_t)b;
    uint32_t m = 0u - (uint32_t)(d >= PS_PRIME_Q);
    return (uint16_t)(d - (m & PS_PRIME_Q));
}

static inline uint16_t ps_fq_mul(uint16_t a, uint16_t b) {
    return ps_fq_reduce((uint64_t)a * (uint64_t)b);
}

/* Constant-time Zero-LUT F_65521 inverse via 16-step binary Fermat exponentiation */
static inline uint16_t ps_fq_inv(uint16_t a) {
    uint32_t e = PS_PRIME_Q - 2u;
    uint16_t res = 1u;
    uint16_t base = a;
    for (uint32_t bit = 0u; bit < 16u; ++bit) {
        uint16_t prod = ps_fq_mul(res, base);
        uint16_t take = (uint16_t)(0u - ((e >> bit) & 1u));
        res = (uint16_t)((prod & take) | (res & (uint16_t)(~take)));
        base = ps_fq_mul(base, base);
    }
    uint16_t nz = (uint16_t)(0u - (uint32_t)(1u ^ (uint32_t)ps_ct_eq32(a, 0u)));
    return (uint16_t)(res & nz);
}

/* ---- Pass-H 26-bit Standalone Integrity Tag (128/128 tamper catch, CT branchless) ---- */
static inline uint32_t ps_edge_pass_h_compute(const PsEdge16 *e, uint32_t n3a, uint32_t flags, uint64_t key) {
    uint64_t lo = ((uint64_t)e->u) | ((uint64_t)e->v << 16u) |
                  ((uint64_t)e->rho_u << 32u) | ((uint64_t)e->rho_v << 48u);
    uint64_t hi = ((uint64_t)e->offset) | ((uint64_t)e->weight << 16u) |
                  ((uint64_t)(n3a & 3u) << 32u) | ((uint64_t)(flags & 0xFu) << 34u);
    uint64_t h = ps_siparx_mix(lo, hi, key ^ 0x5041535348534846ULL);
    uint32_t tag26 = (uint32_t)((h ^ (h >> 26u) ^ (h >> 52u)) & 0x03FFFFFFu);
    return ((n3a & 3u) << 30u) | (tag26 << 4u) | (flags & 0xFu);
}

static inline int ps_edge_pass_h_verify(const PsEdge16 *e, uint64_t key) {
    uint32_t n3a = (e->pass_h_tag >> 30u) & 3u;
    uint32_t flags = e->pass_h_tag & 0xFu;
    uint32_t expect = ps_edge_pass_h_compute(e, n3a, flags, key);
    return ps_ct_eq32(expect, e->pass_h_tag);
}

/* ---- Bidirectional Fail-Closed HWM1 Framing (32 B & 64 B, strictly CT) ---- */
static inline uint64_t ps_hwm1_mac32(const PsHwm1Frame32 *f, uint64_t key) {
    uint64_t w0 = ((uint64_t)f->magic) | ((uint64_t)f->opcode << 32u) |
                  ((uint64_t)f->field_mode << 40u) | ((uint64_t)f->flags << 48u);
    uint64_t w1 = ((uint64_t)f->epoch) | ((uint64_t)f->aux << 32u);
    uint64_t h = ps_siparx_mix(w0, w1, key);
    return ps_siparx_mix(h, f->payload_hash, key ^ 0x48574D313332ULL);
}

static inline void ps_hwm1_sign32(PsHwm1Frame32 *f, uint64_t key) {
    f->magic = PS_HWM1_MAGIC;
    f->mac64 = ps_hwm1_mac32(f, key);
}

static inline int ps_hwm1_verify32_inbound(const PsHwm1Frame32 *f, uint64_t key) {
    if (!f) return 0;
    return ps_ct_eq32(f->magic, PS_HWM1_MAGIC) & ps_ct_eq64(ps_hwm1_mac32(f, key), f->mac64);
}

static inline uint64_t ps_hwm1_mac64(const PsHwm1Frame64 *f, uint64_t key) {
    uint64_t w0 = ((uint64_t)f->magic) | ((uint64_t)f->opcode << 32u) |
                  ((uint64_t)f->field_mode << 40u) | ((uint64_t)f->n_verts << 48u);
    uint64_t w1 = ((uint64_t)f->n_edges) | ((uint64_t)f->dim_h0 << 16u) |
                  ((uint64_t)f->dim_h1 << 32u) | ((uint64_t)f->repaired_cnt << 48u);
    uint64_t h = ps_siparx_mix(w0, w1, key);
    h = ps_siparx_mix(h, f->cocycle_mask_lo, key ^ 0x1111111111111111ULL);
    h = ps_siparx_mix(h, f->cocycle_mask_hi, key ^ 0x2222222222222222ULL);
    h = ps_siparx_mix(h, f->eval_count,      key ^ 0x3333333333333333ULL);
    h = ps_siparx_mix(h, f->sink_hash,       key ^ 0x4444444444444444ULL);
    return ps_siparx_mix(h, f->seal_l1_lo,   key ^ 0x48574D313634ULL);
}

static inline void ps_hwm1_sign64(PsHwm1Frame64 *f, uint64_t key) {
    f->magic = PS_HWM1_MAGIC;
    f->mac64 = ps_hwm1_mac64(f, key);
}

static inline int ps_hwm1_verify64_inbound(const PsHwm1Frame64 *f, uint64_t key) {
    if (!f) return 0;
    return ps_ct_eq32(f->magic, PS_HWM1_MAGIC) & ps_ct_eq64(ps_hwm1_mac64(f, key), f->mac64);
}

/* ---- Branchless Hutter 2x MDL Cutoff Gate (Lean Thm O3) ---- */
static inline int ps_hutter_2x_mdl_accept(uint64_t bits_saved, uint64_t delta_bits) {
    int zero_d = ps_ct_eq64(delta_bits, 0ULL);
    int gt0 = (int)(bits_saved > 0ULL);
    int gt2d = (int)(bits_saved > (delta_bits << 1u));
    return (zero_d & gt0) | ((zero_d ^ 1) & gt2d);
}

/* ---- Core C11 API (Zero Heap Allocation, 100% Bidirectional HWM1) ---- */
void psheaf_init(PsCavity16K *cav, uint32_t n_verts, uint32_t field_mode, uint64_t hwm1_key);
int  psheaf_add_edge(PsCavity16K *cav, uint16_t u, uint16_t v,
                     uint16_t rho_u, uint16_t rho_v, uint16_t offset, uint16_t weight);
int  psheaf_compute_hwm1(PsCavity16K *cav, const PsHwm1Frame32 *req, PsHwm1Frame64 *resp);
int  psheaf_repair_n2_hwm1(PsCavity16K *cav, const PsHwm1Frame32 *req, PsHwm1Frame64 *resp);
int  psheaf_rewind_n5_hwm1(PsCavity16K *cav, const PsHwm1Frame32 *req, PsHwm1Frame64 *resp);
int  psheaf_dispatch_hwm1(PsCavity16K *cav, const PsHwm1Frame32 *req, PsHwm1Frame64 *resp);
int  psheaf_selftest(PsCavity16K *cav, PsSelftestReport48 *rep);
uint64_t psheaf_bench_ops(PsCavity16K *cav, uint32_t ops, uint32_t field_mode, uint32_t *vacuum_skips_out);

#ifdef __cplusplus
}
#endif
#endif /* PSHEAF_ABI_H */
