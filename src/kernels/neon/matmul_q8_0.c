/*
 * src/kernels/neon/matmul_q8_0.c — ARM NEON matmul against GGUF q8_0
 * weight blocks (32 int8 weights + 1 f16 scale = 34 bytes per block).
 *
 * Provides two kernels matching the q4_k dual-path design:
 *   1. eosi_neon_matmul_q8_0      — exact-f32 widening + factored block
 *      scale + 4-column tiling (tight ~1e-4 parity with scalar).
 *   2. eosi_neon_matmul_q8_0_int8 — stack-tiled activation int8
 *      quantization + 4-column eosi_neon_dot_s8 (hardware SDOT when
 *      __ARM_FEATURE_DOTPROD is available, baseline ARMv8 fallback
 *      otherwise). Delegates n < 4 to eosi_neon_matmul_q8_0.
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

#define Q8_BLOCK_ELEMS   32u
#define Q8_BLOCK_BYTES   34u
#define Q8_TILE_BLOCKS   64u   /* 64 * 32 = 2048 elems -> ~2.3 KB stack */

/* Dot 16 signed int8 weights against 4 f32 activation vectors. */
static inline void dot16_s8_f32(int8x16_t w,
                                float32x4_t a0, float32x4_t a1,
                                float32x4_t a2, float32x4_t a3,
                                float32x4_t *acc0, float32x4_t *acc1) {
    int16x8_t s16_lo = vmovl_s8(vget_low_s8(w));
    int16x8_t s16_hi = vmovl_s8(vget_high_s8(w));
    float32x4_t f0 = vcvtq_f32_s32(vmovl_s16(vget_low_s16(s16_lo)));
    float32x4_t f1 = vcvtq_f32_s32(vmovl_s16(vget_high_s16(s16_lo)));
    float32x4_t f2 = vcvtq_f32_s32(vmovl_s16(vget_low_s16(s16_hi)));
    float32x4_t f3 = vcvtq_f32_s32(vmovl_s16(vget_high_s16(s16_hi)));
    *acc0 = eosi_neon_fma_f32(*acc0, a0, f0);
    *acc1 = eosi_neon_fma_f32(*acc1, a1, f1);
    *acc0 = eosi_neon_fma_f32(*acc0, a2, f2);
    *acc1 = eosi_neon_fma_f32(*acc1, a3, f3);
}

eos_status_t eosi_neon_matmul_q8_0(const float *a, const void *b_q8,
                                   float *c,
                                   uint32_t m, uint32_t n, uint32_t k) {
    const uint8_t *b_bytes = (const uint8_t *)b_q8;
    uint32_t blocks_per_row;
    size_t row_stride;
    uint32_t i, j;

    if (a == NULL || b_q8 == NULL || c == NULL) return EOS_E_INVALID_ARG;
    if ((k % Q8_BLOCK_ELEMS) != 0) return EOS_E_INVALID_ARG;

    blocks_per_row = k / Q8_BLOCK_ELEMS;
    row_stride     = (size_t)blocks_per_row * Q8_BLOCK_BYTES;

    for (i = 0; i < m; ++i) {
        const float *ar = a + (size_t)i * k;
        float       *cr = c + (size_t)i * n;

        for (j = 0; j + 3 < n; j += 4) {
            const uint8_t *br0 = b_bytes + (size_t)(j + 0) * row_stride;
            const uint8_t *br1 = b_bytes + (size_t)(j + 1) * row_stride;
            const uint8_t *br2 = b_bytes + (size_t)(j + 2) * row_stride;
            const uint8_t *br3 = b_bytes + (size_t)(j + 3) * row_stride;
            float32x4_t vacc = vdupq_n_f32(0.0f);
            uint32_t b;

            for (b = 0; b < blocks_per_row; ++b) {
                const float *aa = ar + (size_t)b * Q8_BLOCK_ELEMS;
                float32x4_t a0 = vld1q_f32(aa +  0);
                float32x4_t a1 = vld1q_f32(aa +  4);
                float32x4_t a2 = vld1q_f32(aa +  8);
                float32x4_t a3 = vld1q_f32(aa + 12);
                float32x4_t a4 = vld1q_f32(aa + 16);
                float32x4_t a5 = vld1q_f32(aa + 20);
                float32x4_t a6 = vld1q_f32(aa + 24);
                float32x4_t a7 = vld1q_f32(aa + 28);
                eosi_f16_t s0, s1, s2, s3;
                float32x4_t vscales;
                float dots[4];

                memcpy(&s0, br0, 2);
                memcpy(&s1, br1, 2);
                memcpy(&s2, br2, 2);
                memcpy(&s3, br3, 2);
                vscales = eosi_neon_f16x4_to_f32(s0, s1, s2, s3);

                {
                    float32x4_t p0 = vdupq_n_f32(0.0f), p1 = vdupq_n_f32(0.0f);
                    dot16_s8_f32(vld1q_s8((const int8_t *)(br0 +  2)), a0, a1, a2, a3, &p0, &p1);
                    dot16_s8_f32(vld1q_s8((const int8_t *)(br0 + 18)), a4, a5, a6, a7, &p0, &p1);
                    dots[0] = eosi_neon_hsum_f32(vaddq_f32(p0, p1));
                }
                {
                    float32x4_t p0 = vdupq_n_f32(0.0f), p1 = vdupq_n_f32(0.0f);
                    dot16_s8_f32(vld1q_s8((const int8_t *)(br1 +  2)), a0, a1, a2, a3, &p0, &p1);
                    dot16_s8_f32(vld1q_s8((const int8_t *)(br1 + 18)), a4, a5, a6, a7, &p0, &p1);
                    dots[1] = eosi_neon_hsum_f32(vaddq_f32(p0, p1));
                }
                {
                    float32x4_t p0 = vdupq_n_f32(0.0f), p1 = vdupq_n_f32(0.0f);
                    dot16_s8_f32(vld1q_s8((const int8_t *)(br2 +  2)), a0, a1, a2, a3, &p0, &p1);
                    dot16_s8_f32(vld1q_s8((const int8_t *)(br2 + 18)), a4, a5, a6, a7, &p0, &p1);
                    dots[2] = eosi_neon_hsum_f32(vaddq_f32(p0, p1));
                }
                {
                    float32x4_t p0 = vdupq_n_f32(0.0f), p1 = vdupq_n_f32(0.0f);
                    dot16_s8_f32(vld1q_s8((const int8_t *)(br3 +  2)), a0, a1, a2, a3, &p0, &p1);
                    dot16_s8_f32(vld1q_s8((const int8_t *)(br3 + 18)), a4, a5, a6, a7, &p0, &p1);
                    dots[3] = eosi_neon_hsum_f32(vaddq_f32(p0, p1));
                }

                vacc = eosi_neon_fma_f32(vacc, vscales, vld1q_f32(dots));
                br0 += Q8_BLOCK_BYTES; br1 += Q8_BLOCK_BYTES;
                br2 += Q8_BLOCK_BYTES; br3 += Q8_BLOCK_BYTES;
            }
            vst1q_f32(cr + j, vacc);
        }

        for (; j < n; ++j) {
            const uint8_t *br = b_bytes + (size_t)j * row_stride;
            float acc = 0.0f;
            uint32_t b;

            for (b = 0; b < blocks_per_row; ++b) {
                const float *aa = ar + (size_t)b * Q8_BLOCK_ELEMS;
                eosi_f16_t scale_h;
                float scale;
                float32x4_t p0 = vdupq_n_f32(0.0f), p1 = vdupq_n_f32(0.0f);

                memcpy(&scale_h, br, 2);
                scale = eosi_neon_f16_to_f32(scale_h);

                dot16_s8_f32(vld1q_s8((const int8_t *)(br +  2)),
                             vld1q_f32(aa +  0), vld1q_f32(aa +  4),
                             vld1q_f32(aa +  8), vld1q_f32(aa + 12),
                             &p0, &p1);
                dot16_s8_f32(vld1q_s8((const int8_t *)(br + 18)),
                             vld1q_f32(aa + 16), vld1q_f32(aa + 20),
                             vld1q_f32(aa + 24), vld1q_f32(aa + 28),
                             &p0, &p1);
                br += Q8_BLOCK_BYTES;
                acc += scale * eosi_neon_hsum_f32(vaddq_f32(p0, p1));
            }
            cr[j] = acc;
        }
    }
    return EOS_OK;
}

eos_status_t eosi_neon_matmul_q8_0_int8(const float *a, const void *b_q8,
                                        float *c,
                                        uint32_t m, uint32_t n, uint32_t k) {
    const uint8_t *b_bytes = (const uint8_t *)b_q8;
    const int32x4_t izero  = vdupq_n_s32(0);
    uint32_t blocks_per_row;
    size_t row_stride;
    uint32_t i, j, b0;

    if (a == NULL || b_q8 == NULL || c == NULL) return EOS_E_INVALID_ARG;
    if ((k % Q8_BLOCK_ELEMS) != 0) return EOS_E_INVALID_ARG;

    if (n < 4) {
        return eosi_neon_matmul_q8_0(a, b_q8, c, m, n, k);
    }

    blocks_per_row = k / Q8_BLOCK_ELEMS;
    row_stride     = (size_t)blocks_per_row * Q8_BLOCK_BYTES;

    for (i = 0; i < m; ++i) {
        const float *ar = a + (size_t)i * k;
        float       *cr = c + (size_t)i * n;

        if (blocks_per_row == 0) {
            for (j = 0; j < n; ++j) cr[j] = 0.0f;
            continue;
        }

        for (b0 = 0; b0 < blocks_per_row; b0 += Q8_TILE_BLOCKS) {
            int8x16_t aq0[Q8_TILE_BLOCKS];
            int8x16_t aq1[Q8_TILE_BLOCKS];
            float     a_scales[Q8_TILE_BLOCKS];
            uint32_t  rem = blocks_per_row - b0;
            uint32_t  tb  = (rem < Q8_TILE_BLOCKS) ? rem : Q8_TILE_BLOCKS;
            uint32_t  t;
            int       has_inf = 0;

            for (t = 0; t < tb; ++t) {
                has_inf |= eosi_neon_quantize_sub32(
                               ar + (size_t)(b0 + t) * Q8_BLOCK_ELEMS,
                               &aq0[t], &aq1[t], &a_scales[t], NULL);
            }
            if (has_inf) {
                eos_status_t st = eosi_neon_matmul_q8_0(ar, b_q8, cr, 1, n, k);
                if (st != EOS_OK) return st;
                break;
            }

            /* 4-column sequential weight streaming with SDOT / ARMv8 dot. */
            for (j = 0; j + 3 < n; j += 4) {
                const uint8_t *br0 = b_bytes + (size_t)(j + 0) * row_stride + (size_t)b0 * Q8_BLOCK_BYTES;
                const uint8_t *br1 = b_bytes + (size_t)(j + 1) * row_stride + (size_t)b0 * Q8_BLOCK_BYTES;
                const uint8_t *br2 = b_bytes + (size_t)(j + 2) * row_stride + (size_t)b0 * Q8_BLOCK_BYTES;
                const uint8_t *br3 = b_bytes + (size_t)(j + 3) * row_stride + (size_t)b0 * Q8_BLOCK_BYTES;
                float32x4_t vacc = (b0 == 0) ? vdupq_n_f32(0.0f) : vld1q_f32(cr + j);

                for (t = 0; t < tb; ++t) {
                    int8x16_t a0 = aq0[t], a1 = aq1[t];
                    eosi_f16_t s0, s1, s2, s3;
                    int32x4_t d0, d1, d2, d3;
                    float32x4_t vscales, fdots;

                    memcpy(&s0, br0, 2);
                    memcpy(&s1, br1, 2);
                    memcpy(&s2, br2, 2);
                    memcpy(&s3, br3, 2);

                    d0 = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vld1q_s8((const int8_t *)(br0 + 2)), a0),
                                          vld1q_s8((const int8_t *)(br0 + 18)), a1);
                    d1 = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vld1q_s8((const int8_t *)(br1 + 2)), a0),
                                          vld1q_s8((const int8_t *)(br1 + 18)), a1);
                    d2 = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vld1q_s8((const int8_t *)(br2 + 2)), a0),
                                          vld1q_s8((const int8_t *)(br2 + 18)), a1);
                    d3 = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vld1q_s8((const int8_t *)(br3 + 2)), a0),
                                          vld1q_s8((const int8_t *)(br3 + 18)), a1);

                    br0 += Q8_BLOCK_BYTES; br1 += Q8_BLOCK_BYTES;
                    br2 += Q8_BLOCK_BYTES; br3 += Q8_BLOCK_BYTES;

                    vscales = vmulq_n_f32(eosi_neon_f16x4_to_f32(s0, s1, s2, s3), a_scales[t]);
                    fdots   = eosi_neon_hsum4_s32_to_f32(d0, d1, d2, d3);
                    vacc    = eosi_neon_fma_f32(vacc, vscales, fdots);
                }
                vst1q_f32(cr + j, vacc);
            }

            /* Remainder columns (n % 4). */
            for (; j < n; ++j) {
                const uint8_t *br = b_bytes + (size_t)j * row_stride + (size_t)b0 * Q8_BLOCK_BYTES;
                float acc = (b0 == 0) ? 0.0f : cr[j];

                for (t = 0; t < tb; ++t) {
                    eosi_f16_t s_h;
                    int32x4_t d;
                    memcpy(&s_h, br, 2);
                    d = eosi_neon_dot_s8(eosi_neon_dot_s8(izero, vld1q_s8((const int8_t *)(br + 2)), aq0[t]),
                                         vld1q_s8((const int8_t *)(br + 18)), aq1[t]);
                    br += Q8_BLOCK_BYTES;
                    acc += eosi_neon_f16_to_f32(s_h) * a_scales[t] * (float)eosi_neon_hsum_s32(d);
                }
                cr[j] = acc;
            }
        }
    }
    return EOS_OK;
}

#endif /* EOSLLM_HAVE_KERNEL_NEON */
