/*
 * src/kernels/neon/matmul_q4_k.c — ARM NEON exact-f32 factored dequant +
 * dot for GGUF-compatible Q4_K super-blocks, plus the NEON matmul_q
 * dispatcher.
 *
 * Per-sub-block factoring identity (32 elements):
 *   sum_l a[l] * (d * sc * q[l] - dmin * m)
 *     = (d * sc) * sum_l (a[l] * q[l]) - (dmin * m) * sum_l a[l]
 *
 * Factoring d and m out of the 32-element inner loop eliminates 16 vector
 * mul/sub ops per sub-block, processes 16 nibble bytes per load, and
 * tiles 4 output columns at once to reuse activation loads and sub-block
 * activation sums while maintaining exact f32 parity (~1e-4) with scalar.
 */
#include <float.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "eosllm/eosllm.h"
#include "../scalar/scalar.h"
#include "../../util/f16.h"
#include "neon_internal.h"

#if EOSLLM_HAVE_KERNEL_NEON

#include "neon_simd.h"

#define BLOCK_ELEMS 256u
#define BLOCK_BYTES 144u

static inline void get_scale_min(int j, const uint8_t *q,
                                 uint8_t *out_d, uint8_t *out_m) {
    if (j < 4) {
        *out_d = q[j]     & 0x3Fu;
        *out_m = q[j + 4] & 0x3Fu;
    } else {
        *out_d = (q[j + 4] & 0x0Fu) | (uint8_t)((q[j - 4] >> 6) << 4);
        *out_m = (q[j + 4] >> 4)    | (uint8_t)((q[j    ] >> 6) << 4);
    }
}

/* Dot 16 unsigned nibbles (in uint8x16_t) against 4 f32 activation
 * vectors using two independent accumulators. */
static inline void dot16_u8_f32(uint8x16_t nibbles,
                                float32x4_t a0, float32x4_t a1,
                                float32x4_t a2, float32x4_t a3,
                                float32x4_t *acc0, float32x4_t *acc1) {
    uint16x8_t u16_lo = vmovl_u8(vget_low_u8(nibbles));
    uint16x8_t u16_hi = vmovl_u8(vget_high_u8(nibbles));
    float32x4_t f0 = vcvtq_f32_u32(vmovl_u16(vget_low_u16(u16_lo)));
    float32x4_t f1 = vcvtq_f32_u32(vmovl_u16(vget_high_u16(u16_lo)));
    float32x4_t f2 = vcvtq_f32_u32(vmovl_u16(vget_low_u16(u16_hi)));
    float32x4_t f3 = vcvtq_f32_u32(vmovl_u16(vget_high_u16(u16_hi)));
    *acc0 = eosi_neon_fma_f32(*acc0, a0, f0);
    *acc1 = eosi_neon_fma_f32(*acc1, a1, f1);
    *acc0 = eosi_neon_fma_f32(*acc0, a2, f2);
    *acc1 = eosi_neon_fma_f32(*acc1, a3, f3);
}

eos_status_t eosi_neon_matmul_q4_k(const float *a, const void *b_q4,
                                   float *c,
                                   uint32_t m, uint32_t n, uint32_t k) {
    const uint8_t *b_bytes = (const uint8_t *)b_q4;
    const uint8x16_t mask_low = vdupq_n_u8(0x0Fu);
    uint32_t blocks_per_row;
    size_t row_stride;
    uint32_t i, j;

    if (a == NULL || b_q4 == NULL || c == NULL) return EOS_E_INVALID_ARG;
    if ((k % BLOCK_ELEMS) != 0) return EOS_E_INVALID_ARG;
    blocks_per_row = k / BLOCK_ELEMS;
    row_stride = (size_t)blocks_per_row * BLOCK_BYTES;

    for (i = 0; i < m; ++i) {
        const float *ar = a + (size_t)i * k;
        float       *cr = c + (size_t)i * n;
        int row_fallback = 0;

        /* 4-column tiled path: reuse activation loads and sums across 4 columns. */
        for (j = 0; j + 3 < n; j += 4) {
            const uint8_t *br0 = b_bytes + (size_t)(j + 0) * row_stride;
            const uint8_t *br1 = b_bytes + (size_t)(j + 1) * row_stride;
            const uint8_t *br2 = b_bytes + (size_t)(j + 2) * row_stride;
            const uint8_t *br3 = b_bytes + (size_t)(j + 3) * row_stride;
            float acc[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            uint32_t b;

            for (b = 0; b < blocks_per_row; ++b) {
                const uint8_t *brs[4];
                eosi_f16_t dh[4], dmh[4];
                float dv[4], dmv[4];
                const uint8_t *qs[4];
                const uint8_t *sc_ptr[4];
                const float *aa = ar + (size_t)b * BLOCK_ELEMS;
                int sub;

                brs[0] = br0; brs[1] = br1; brs[2] = br2; brs[3] = br3;
                br0 += BLOCK_BYTES; br1 += BLOCK_BYTES;
                br2 += BLOCK_BYTES; br3 += BLOCK_BYTES;

                {
                    int col;
                    for (col = 0; col < 4; ++col) {
                        memcpy(&dh[col],  brs[col],     2);
                        memcpy(&dmh[col], brs[col] + 2, 2);
                        sc_ptr[col] = brs[col] + 4;
                        qs[col]     = brs[col] + 16;
                    }
                    vst1q_f32(dv,  eosi_neon_f16x4_to_f32(dh[0],  dh[1],  dh[2],  dh[3]));
                    vst1q_f32(dmv, eosi_neon_f16x4_to_f32(dmh[0], dmh[1], dmh[2], dmh[3]));
                }

                for (sub = 0; sub < 8; sub += 2) {
                    const float *a_lo = aa + (size_t)sub * 32u;
                    const float *a_hi = aa + (size_t)(sub + 1) * 32u;
                    float32x4_t al0 = vld1q_f32(a_lo +  0);
                    float32x4_t al1 = vld1q_f32(a_lo +  4);
                    float32x4_t al2 = vld1q_f32(a_lo +  8);
                    float32x4_t al3 = vld1q_f32(a_lo + 12);
                    float32x4_t al4 = vld1q_f32(a_lo + 16);
                    float32x4_t al5 = vld1q_f32(a_lo + 20);
                    float32x4_t al6 = vld1q_f32(a_lo + 24);
                    float32x4_t al7 = vld1q_f32(a_lo + 28);
                    float32x4_t ah0 = vld1q_f32(a_hi +  0);
                    float32x4_t ah1 = vld1q_f32(a_hi +  4);
                    float32x4_t ah2 = vld1q_f32(a_hi +  8);
                    float32x4_t ah3 = vld1q_f32(a_hi + 12);
                    float32x4_t ah4 = vld1q_f32(a_hi + 16);
                    float32x4_t ah5 = vld1q_f32(a_hi + 20);
                    float32x4_t ah6 = vld1q_f32(a_hi + 24);
                    float32x4_t ah7 = vld1q_f32(a_hi + 28);
                    float sum_a_lo = eosi_neon_hsum_f32(
                        vaddq_f32(vaddq_f32(vaddq_f32(al0, al1), vaddq_f32(al2, al3)),
                                  vaddq_f32(vaddq_f32(al4, al5), vaddq_f32(al6, al7))));
                    float sum_a_hi = eosi_neon_hsum_f32(
                        vaddq_f32(vaddq_f32(vaddq_f32(ah0, ah1), vaddq_f32(ah2, ah3)),
                                  vaddq_f32(vaddq_f32(ah4, ah5), vaddq_f32(ah6, ah7))));
                    int col;

                    /* Factored d*sc*sum(a*q) - dmin*m*sum(a) turns +/-Inf into
                     * Inf - Inf or 0 * Inf = NaN; fall back to scalar per row. */
                    if (!(sum_a_lo >= -FLT_MAX && sum_a_lo <= FLT_MAX &&
                          sum_a_hi >= -FLT_MAX && sum_a_hi <= FLT_MAX)) {
                        row_fallback = 1;
                        break;
                    }

                    for (col = 0; col < 4; ++col) {
                        uint8_t sc_lo, m_lo, sc_hi, m_hi;
                        uint8x16_t q0 = vld1q_u8(qs[col]);
                        uint8x16_t q1 = vld1q_u8(qs[col] + 16);
                        float32x4_t ql0 = vdupq_n_f32(0.0f), ql1 = vdupq_n_f32(0.0f);
                        float32x4_t qh0 = vdupq_n_f32(0.0f), qh1 = vdupq_n_f32(0.0f);

                        get_scale_min(sub,     sc_ptr[col], &sc_lo, &m_lo);
                        get_scale_min(sub + 1, sc_ptr[col], &sc_hi, &m_hi);

                        dot16_u8_f32(vandq_u8(q0, mask_low), al0, al1, al2, al3, &ql0, &ql1);
                        dot16_u8_f32(vandq_u8(q1, mask_low), al4, al5, al6, al7, &ql0, &ql1);
                        dot16_u8_f32(vshrq_n_u8(q0, 4),      ah0, ah1, ah2, ah3, &qh0, &qh1);
                        dot16_u8_f32(vshrq_n_u8(q1, 4),      ah4, ah5, ah6, ah7, &qh0, &qh1);
                        qs[col] += 32;

                        acc[col] += (dv[col]  * (float)sc_lo) * eosi_neon_hsum_f32(vaddq_f32(ql0, ql1))
                                  - (dmv[col] * (float)m_lo)  * sum_a_lo
                                  + (dv[col]  * (float)sc_hi) * eosi_neon_hsum_f32(vaddq_f32(qh0, qh1))
                                  - (dmv[col] * (float)m_hi)  * sum_a_hi;
                    }
                }
                if (row_fallback) break;
            }

            if (row_fallback) {
                eos_status_t st = eosi_scalar_matmul_q4_k(ar, b_q4, cr, 1, n, k);
                if (st != EOS_OK) return st;
                break;
            }

            cr[j + 0] = acc[0];
            cr[j + 1] = acc[1];
            cr[j + 2] = acc[2];
            cr[j + 3] = acc[3];
        }

        /* Remainder columns (n % 4). */
        if (!row_fallback) {
            for (; j < n; ++j) {
                const uint8_t *br = b_bytes + (size_t)j * row_stride;
                float acc = 0.0f;
                uint32_t b;

                for (b = 0; b < blocks_per_row; ++b) {
                    eosi_f16_t d_h, dmin_h;
                    const uint8_t *scales;
                    const uint8_t *qs;
                    float d, dmin;
                    const float *aa = ar + (size_t)b * BLOCK_ELEMS;
                    int sub;

                    memcpy(&d_h,    br,     2);
                    memcpy(&dmin_h, br + 2, 2);
                    scales = br + 4;
                    qs     = br + 16;
                    br    += BLOCK_BYTES;
                    d    = eosi_neon_f16_to_f32(d_h);
                    dmin = eosi_neon_f16_to_f32(dmin_h);

                    for (sub = 0; sub < 8; sub += 2) {
                        const float *a_lo = aa + (size_t)sub * 32u;
                        const float *a_hi = aa + (size_t)(sub + 1) * 32u;
                        uint8_t sc_lo, m_lo, sc_hi, m_hi;
                        uint8x16_t q0 = vld1q_u8(qs);
                        uint8x16_t q1 = vld1q_u8(qs + 16);
                        float32x4_t al0 = vld1q_f32(a_lo +  0);
                        float32x4_t al1 = vld1q_f32(a_lo +  4);
                        float32x4_t al2 = vld1q_f32(a_lo +  8);
                        float32x4_t al3 = vld1q_f32(a_lo + 12);
                        float32x4_t al4 = vld1q_f32(a_lo + 16);
                        float32x4_t al5 = vld1q_f32(a_lo + 20);
                        float32x4_t al6 = vld1q_f32(a_lo + 24);
                        float32x4_t al7 = vld1q_f32(a_lo + 28);
                        float32x4_t ah0 = vld1q_f32(a_hi +  0);
                        float32x4_t ah1 = vld1q_f32(a_hi +  4);
                        float32x4_t ah2 = vld1q_f32(a_hi +  8);
                        float32x4_t ah3 = vld1q_f32(a_hi + 12);
                        float32x4_t ah4 = vld1q_f32(a_hi + 16);
                        float32x4_t ah5 = vld1q_f32(a_hi + 20);
                        float32x4_t ah6 = vld1q_f32(a_hi + 24);
                        float32x4_t ah7 = vld1q_f32(a_hi + 28);
                        float32x4_t ql0 = vdupq_n_f32(0.0f), ql1 = vdupq_n_f32(0.0f);
                        float32x4_t qh0 = vdupq_n_f32(0.0f), qh1 = vdupq_n_f32(0.0f);
                        float sum_a_lo, sum_a_hi;

                        sum_a_lo = eosi_neon_hsum_f32(
                            vaddq_f32(vaddq_f32(vaddq_f32(al0, al1), vaddq_f32(al2, al3)),
                                      vaddq_f32(vaddq_f32(al4, al5), vaddq_f32(al6, al7))));
                        sum_a_hi = eosi_neon_hsum_f32(
                            vaddq_f32(vaddq_f32(vaddq_f32(ah0, ah1), vaddq_f32(ah2, ah3)),
                                      vaddq_f32(vaddq_f32(ah4, ah5), vaddq_f32(ah6, ah7))));

                        if (!(sum_a_lo >= -FLT_MAX && sum_a_lo <= FLT_MAX &&
                              sum_a_hi >= -FLT_MAX && sum_a_hi <= FLT_MAX)) {
                            row_fallback = 1;
                            break;
                        }

                        get_scale_min(sub,     scales, &sc_lo, &m_lo);
                        get_scale_min(sub + 1, scales, &sc_hi, &m_hi);

                        dot16_u8_f32(vandq_u8(q0, mask_low), al0, al1, al2, al3, &ql0, &ql1);
                        dot16_u8_f32(vandq_u8(q1, mask_low), al4, al5, al6, al7, &ql0, &ql1);
                        dot16_u8_f32(vshrq_n_u8(q0, 4),      ah0, ah1, ah2, ah3, &qh0, &qh1);
                        dot16_u8_f32(vshrq_n_u8(q1, 4),      ah4, ah5, ah6, ah7, &qh0, &qh1);
                        qs += 32;

                        acc += (d * (float)sc_lo) * eosi_neon_hsum_f32(vaddq_f32(ql0, ql1))
                             - (dmin * (float)m_lo) * sum_a_lo
                             + (d * (float)sc_hi) * eosi_neon_hsum_f32(vaddq_f32(qh0, qh1))
                             - (dmin * (float)m_hi) * sum_a_hi;
                    }
                    if (row_fallback) break;
                }
                if (row_fallback) {
                    eos_status_t st = eosi_scalar_matmul_q4_k(ar, b_q4, cr, 1, n, k);
                    if (st != EOS_OK) return st;
                    break;
                }
                cr[j] = acc;
            }
        }
    }
    return EOS_OK;
}

eos_status_t eosi_neon_matmul_q(const float *a, const void *b_q,
                                eos_dtype_t b_dtype,
                                float *c,
                                uint32_t m, uint32_t n, uint32_t k) {
    switch (b_dtype) {
        case EOS_DT_Q4_K:
            return eosi_neon_matmul_q4_k_int8(a, b_q, c, m, n, k);
        case EOS_DT_Q8_0:
            return eosi_neon_matmul_q8_0_int8(a, b_q, c, m, n, k);
        case EOS_DT_Q1_58:
            return eosi_neon_matmul_q1_58_int8(a, b_q, c, m, n, k);
        default:
            return EOS_E_UNSUPPORTED;
    }
}

#endif /* EOSLLM_HAVE_KERNEL_NEON */
