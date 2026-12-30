/*
 * src/kernels/neon/matmul_q4_k_int8.c — ARM NEON fused-int8 matmul
 * against GGUF-compatible Q4_K super-blocks.
 *
 * Structural mirror of src/kernels/avx2/matmul_q4_k_int8.c:
 *   - Stack-tiles up to Q4K_TILE_BLOCKS (8 super-blocks = 2048 elems)
 *     of quantized activations (zero heap allocations) so weight rows
 *     stream sequentially through L1/L2 across all N output columns.
 *   - Uses eosi_neon_dot_s8 (hardware SDOT when __ARM_FEATURE_DOTPROD
 *     is available, baseline ARMv8 vmull_s8 + vpadalq_s16 otherwise).
 *   - Computes exact f32 sub-block activation sums during quantization
 *     so the -dmin*m*sum(a) term carries zero quantization error.
 *   - Processes 4 output columns at once via vpaddq_s32 horizontal
 *     reduction and 4-wide f16 scale conversion.
 *   - Delegates n < 4 to eosi_neon_matmul_q4_k (exact f32) where
 *     activation quantization would not amortize.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "eosllm/eosllm.h"
#include "../scalar/scalar.h"
#include "../../util/f16.h"
#include "neon_internal.h"

#if EOSLLM_HAVE_KERNEL_NEON

#include "neon_simd.h"

#define BLOCK_ELEMS     256u
#define BLOCK_BYTES     144u
#define SUB_PER_BLOCK     8u
#define ELEMS_PER_SUB    32u
#define Q4K_TILE_BLOCKS   8u   /* 8 * 256 = 2048 elems -> ~2.6 KB stack */

static inline void get_scale_min_int8(int j, const uint8_t *q,
                                      uint8_t *out_d, uint8_t *out_m) {
    if (j < 4) {
        *out_d = q[j]     & 0x3Fu;
        *out_m = q[j + 4] & 0x3Fu;
    } else {
        *out_d = (q[j + 4] & 0x0Fu) | (uint8_t)((q[j - 4] >> 6) << 4);
        *out_m = (q[j + 4] >> 4)    | (uint8_t)((q[j    ] >> 6) << 4);
    }
}

eos_status_t eosi_neon_matmul_q4_k_int8(const float *a, const void *b_q4,
                                        float *c,
                                        uint32_t m, uint32_t n, uint32_t k) {
    const uint8_t *b_bytes = (const uint8_t *)b_q4;
    const uint8x16_t mask4 = vdupq_n_u8(0x0Fu);
    const int32x4_t  izero = vdupq_n_s32(0);
    uint32_t blocks_per_row;
    size_t row_stride;
    uint32_t i, j, b0;

    if (a == NULL || b_q4 == NULL || c == NULL) return EOS_E_INVALID_ARG;
    if ((k % BLOCK_ELEMS) != 0) return EOS_E_INVALID_ARG;

    if (n < 4) {
        return eosi_neon_matmul_q4_k(a, b_q4, c, m, n, k);
    }

    blocks_per_row = k / BLOCK_ELEMS;
    row_stride     = (size_t)blocks_per_row * BLOCK_BYTES;

    for (i = 0; i < m; ++i) {
        const float *ar = a + (size_t)i * k;
        float       *cr = c + (size_t)i * n;

        if (blocks_per_row == 0) {
            for (j = 0; j < n; ++j) cr[j] = 0.0f;
            continue;
        }

        for (b0 = 0; b0 < blocks_per_row; b0 += Q4K_TILE_BLOCKS) {
            int8x16_t aq0[Q4K_TILE_BLOCKS * SUB_PER_BLOCK];
            int8x16_t aq1[Q4K_TILE_BLOCKS * SUB_PER_BLOCK];
            float     a_scales[Q4K_TILE_BLOCKS * SUB_PER_BLOCK];
            float     a_sums  [Q4K_TILE_BLOCKS * SUB_PER_BLOCK];
            uint32_t  rem = blocks_per_row - b0;
            uint32_t  tb  = (rem < Q4K_TILE_BLOCKS) ? rem : Q4K_TILE_BLOCKS;
            uint32_t  t;
            int       has_non_finite = 0;

            /* Quantize this tile of activations once; reuse across all N cols. */
            for (t = 0; t < tb; ++t) {
                const float *aa = ar + (size_t)(b0 + t) * BLOCK_ELEMS;
                uint32_t sub;
                for (sub = 0; sub < SUB_PER_BLOCK; ++sub) {
                    uint32_t idx = t * SUB_PER_BLOCK + sub;
                    has_non_finite |= eosi_neon_quantize_sub32(
                                          aa + (size_t)sub * ELEMS_PER_SUB,
                                          &aq0[idx], &aq1[idx],
                                          &a_scales[idx], &a_sums[idx]);
                }
            }
            if (has_non_finite) {
                eos_status_t st = eosi_scalar_matmul_q4_k(ar, b_q4, cr, 1, n, k);
                if (st != EOS_OK) return st;
                break;
            }

            /* Stream 4 weight columns sequentially across the tile. */
            for (j = 0; j + 3 < n; j += 4) {
                const uint8_t *br0 = b_bytes + (size_t)(j + 0) * row_stride + (size_t)b0 * BLOCK_BYTES;
                const uint8_t *br1 = b_bytes + (size_t)(j + 1) * row_stride + (size_t)b0 * BLOCK_BYTES;
                const uint8_t *br2 = b_bytes + (size_t)(j + 2) * row_stride + (size_t)b0 * BLOCK_BYTES;
                const uint8_t *br3 = b_bytes + (size_t)(j + 3) * row_stride + (size_t)b0 * BLOCK_BYTES;
                float32x4_t vacc = (b0 == 0) ? vdupq_n_f32(0.0f) : vld1q_f32(cr + j);

                for (t = 0; t < tb; ++t) {
                    eosi_f16_t dh0, dh1, dh2, dh3;
                    eosi_f16_t dmh0, dmh1, dmh2, dmh3;
                    float32x4_t vd, vdmin;
                    const uint8_t *sc0 = br0 + 4,  *qs0 = br0 + 16;
                    const uint8_t *sc1 = br1 + 4,  *qs1 = br1 + 16;
                    const uint8_t *sc2 = br2 + 4,  *qs2 = br2 + 16;
                    const uint8_t *sc3 = br3 + 4,  *qs3 = br3 + 16;
                    int sub;

                    memcpy(&dh0,  br0, 2); memcpy(&dmh0, br0 + 2, 2);
                    memcpy(&dh1,  br1, 2); memcpy(&dmh1, br1 + 2, 2);
                    memcpy(&dh2,  br2, 2); memcpy(&dmh2, br2 + 2, 2);
                    memcpy(&dh3,  br3, 2); memcpy(&dmh3, br3 + 2, 2);
                    br0 += BLOCK_BYTES; br1 += BLOCK_BYTES;
                    br2 += BLOCK_BYTES; br3 += BLOCK_BYTES;

                    vd    = eosi_neon_f16x4_to_f32(dh0,  dh1,  dh2,  dh3);
                    vdmin = eosi_neon_f16x4_to_f32(dmh0, dmh1, dmh2, dmh3);

                    for (sub = 0; sub < (int)SUB_PER_BLOCK; sub += 2) {
                        uint32_t idx_lo = t * SUB_PER_BLOCK + (uint32_t)sub;
                        uint32_t idx_hi = idx_lo + 1u;
                        int8x16_t a_lo0 = aq0[idx_lo], a_lo1 = aq1[idx_lo];
                        int8x16_t a_hi0 = aq0[idx_hi], a_hi1 = aq1[idx_hi];
                        uint8_t s0l, m0l, s0h, m0h, s1l, m1l, s1h, m1h;
                        uint8_t s2l, m2l, s2h, m2h, s3l, m3l, s3h, m3h;
                        float sc_lo_arr[4], m_lo_arr[4], sc_hi_arr[4], m_hi_arr[4];
                        uint8x16_t q0a, q0b, q1a, q1b, q2a, q2b, q3a, q3b;
                        int32x4_t dl0, dl1, dl2, dl3;
                        int32x4_t dh_0, dh_1, dh_2, dh_3;
                        float32x4_t fdot_lo, fdot_hi;

                        get_scale_min_int8(sub,     sc0, &s0l, &m0l);
                        get_scale_min_int8(sub + 1, sc0, &s0h, &m0h);
                        get_scale_min_int8(sub,     sc1, &s1l, &m1l);
                        get_scale_min_int8(sub + 1, sc1, &s1h, &m1h);
                        get_scale_min_int8(sub,     sc2, &s2l, &m2l);
                        get_scale_min_int8(sub + 1, sc2, &s2h, &m2h);
                        get_scale_min_int8(sub,     sc3, &s3l, &m3l);
                        get_scale_min_int8(sub + 1, sc3, &s3h, &m3h);

                        sc_lo_arr[0] = (float)s0l; sc_lo_arr[1] = (float)s1l;
                        sc_lo_arr[2] = (float)s2l; sc_lo_arr[3] = (float)s3l;
                        m_lo_arr[0]  = (float)m0l; m_lo_arr[1]  = (float)m1l;
                        m_lo_arr[2]  = (float)m2l; m_lo_arr[3]  = (float)m3l;
                        sc_hi_arr[0] = (float)s0h; sc_hi_arr[1] = (float)s1h;
                        sc_hi_arr[2] = (float)s2h; sc_hi_arr[3] = (float)s3h;
                        m_hi_arr[0]  = (float)m0h; m_hi_arr[1]  = (float)m1h;
                        m_hi_arr[2]  = (float)m2h; m_hi_arr[3]  = (float)m3h;

                        q0a = vld1q_u8(qs0);      q0b = vld1q_u8(qs0 + 16); qs0 += 32;
                        q1a = vld1q_u8(qs1);      q1b = vld1q_u8(qs1 + 16); qs1 += 32;
                        q2a = vld1q_u8(qs2);      q2b = vld1q_u8(qs2 + 16); qs2 += 32;
                        q3a = vld1q_u8(qs3);      q3b = vld1q_u8(qs3 + 16); qs3 += 32;

                        dl0  = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vreinterpretq_s8_u8(vandq_u8(q0a, mask4)), a_lo0),
                                                vreinterpretq_s8_u8(vandq_u8(q0b, mask4)), a_lo1);
                        dh_0 = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vreinterpretq_s8_u8(vshrq_n_u8(q0a, 4)), a_hi0),
                                                vreinterpretq_s8_u8(vshrq_n_u8(q0b, 4)), a_hi1);

                        dl1  = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vreinterpretq_s8_u8(vandq_u8(q1a, mask4)), a_lo0),
                                                vreinterpretq_s8_u8(vandq_u8(q1b, mask4)), a_lo1);
                        dh_1 = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vreinterpretq_s8_u8(vshrq_n_u8(q1a, 4)), a_hi0),
                                                vreinterpretq_s8_u8(vshrq_n_u8(q1b, 4)), a_hi1);

                        dl2  = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vreinterpretq_s8_u8(vandq_u8(q2a, mask4)), a_lo0),
                                                vreinterpretq_s8_u8(vandq_u8(q2b, mask4)), a_lo1);
                        dh_2 = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vreinterpretq_s8_u8(vshrq_n_u8(q2a, 4)), a_hi0),
                                                vreinterpretq_s8_u8(vshrq_n_u8(q2b, 4)), a_hi1);

                        dl3  = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vreinterpretq_s8_u8(vandq_u8(q3a, mask4)), a_lo0),
                                                vreinterpretq_s8_u8(vandq_u8(q3b, mask4)), a_lo1);
                        dh_3 = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vreinterpretq_s8_u8(vshrq_n_u8(q3a, 4)), a_hi0),
                                                vreinterpretq_s8_u8(vshrq_n_u8(q3b, 4)), a_hi1);

                        fdot_lo = eosi_neon_hsum4_s32_to_f32(dl0, dl1, dl2, dl3);
                        fdot_hi = eosi_neon_hsum4_s32_to_f32(dh_0, dh_1, dh_2, dh_3);

                        vacc = eosi_neon_fma_f32(
                                   vacc,
                                   vmulq_f32(vmulq_n_f32(vd, a_scales[idx_lo]), vld1q_f32(sc_lo_arr)),
                                   fdot_lo);
                        vacc = eosi_neon_fms_f32(
                                   vacc,
                                   vmulq_n_f32(vdmin, a_sums[idx_lo]),
                                   vld1q_f32(m_lo_arr));
                        vacc = eosi_neon_fma_f32(
                                   vacc,
                                   vmulq_f32(vmulq_n_f32(vd, a_scales[idx_hi]), vld1q_f32(sc_hi_arr)),
                                   fdot_hi);
                        vacc = eosi_neon_fms_f32(
                                   vacc,
                                   vmulq_n_f32(vdmin, a_sums[idx_hi]),
                                   vld1q_f32(m_hi_arr));
                    }
                }
                vst1q_f32(cr + j, vacc);
            }

            /* Remainder columns (n % 4). */
            for (; j < n; ++j) {
                const uint8_t *br = b_bytes + (size_t)j * row_stride + (size_t)b0 * BLOCK_BYTES;
                float acc = (b0 == 0) ? 0.0f : cr[j];

                for (t = 0; t < tb; ++t) {
                    eosi_f16_t d_h, dmin_h;
                    const uint8_t *scales = br + 4;
                    const uint8_t *qs     = br + 16;
                    float d, dmin;
                    int sub;

                    memcpy(&d_h,    br,     2);
                    memcpy(&dmin_h, br + 2, 2);
                    br += BLOCK_BYTES;
                    d    = eosi_neon_f16_to_f32(d_h);
                    dmin = eosi_neon_f16_to_f32(dmin_h);

                    for (sub = 0; sub < (int)SUB_PER_BLOCK; sub += 2) {
                        uint32_t idx_lo = t * SUB_PER_BLOCK + (uint32_t)sub;
                        uint32_t idx_hi = idx_lo + 1u;
                        uint8_t sc_lo, m_lo, sc_hi, m_hi;
                        uint8x16_t q0 = vld1q_u8(qs);
                        uint8x16_t q1 = vld1q_u8(qs + 16);
                        int32x4_t dl, dh;
                        qs += 32;

                        get_scale_min_int8(sub,     scales, &sc_lo, &m_lo);
                        get_scale_min_int8(sub + 1, scales, &sc_hi, &m_hi);

                        dl = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vreinterpretq_s8_u8(vandq_u8(q0, mask4)), aq0[idx_lo]),
                                              vreinterpretq_s8_u8(vandq_u8(q1, mask4)), aq1[idx_lo]);
                        dh = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vreinterpretq_s8_u8(vshrq_n_u8(q0, 4)), aq0[idx_hi]),
                                              vreinterpretq_s8_u8(vshrq_n_u8(q1, 4)), aq1[idx_hi]);

                        acc += d * (float)sc_lo * a_scales[idx_lo] * (float)eosi_neon_hsum_s32(dl)
                             - dmin * (float)m_lo * a_sums[idx_lo]
                             + d * (float)sc_hi * a_scales[idx_hi] * (float)eosi_neon_hsum_s32(dh)
                             - dmin * (float)m_hi * a_sums[idx_hi];
                    }
                }
                cr[j] = acc;
            }
        }
    }
    return EOS_OK;
}

#endif /* EOSLLM_HAVE_KERNEL_NEON */
