/*
 * src/kernels/neon/neon.c — ARM NEON backend registration and f32 matmul.
 *
 * Implements all seven backend vtable ops on ARM NEON:
 *   - matmul_f32 : multi-accumulator, multi-column tiled FMA (2x4 for m>=2,
 *                  1x4 with 2-way K unroll for m==1, 4-way K unroll for tails)
 *   - matmul_q   : Q4_K (exact f32 + int8 DOTPROD), Q8_0 (exact f32 + int8
 *                  DOTPROD), Q1_58 (256-entry 5-trit LUT + f32/int8 DOTPROD)
 *   - rmsnorm, softmax, rope, silu, gelu (in ops.c)
 */
#include <stddef.h>
#include <stdint.h>

#include "eosllm/eosllm.h"
#include "eosllm/backend.h"

#include "../kernels_internal.h"
#include "neon_internal.h"

#if EOSLLM_HAVE_KERNEL_NEON

#include "neon_simd.h"

/* 1x4 tile (1 row of A against 4 rows of B) with 2-way K unrolling:
 * 8 independent FMA chains keep all NEON FP pipes busy and reuse each
 * A load across 4 output columns. */
static inline void neon_dot_1x4(const float *ar,
                                const float *b0, const float *b1,
                                const float *b2, const float *b3,
                                uint32_t k, float *out4) {
    float32x4_t c0a = vdupq_n_f32(0.0f), c0b = vdupq_n_f32(0.0f);
    float32x4_t c1a = vdupq_n_f32(0.0f), c1b = vdupq_n_f32(0.0f);
    float32x4_t c2a = vdupq_n_f32(0.0f), c2b = vdupq_n_f32(0.0f);
    float32x4_t c3a = vdupq_n_f32(0.0f), c3b = vdupq_n_f32(0.0f);
    uint32_t k8 = k & ~7u;
    uint32_t k4 = k & ~3u;
    uint32_t p;
    float t0 = 0.0f, t1 = 0.0f, t2 = 0.0f, t3 = 0.0f;

    for (p = 0; p < k8; p += 8) {
        float32x4_t va0 = vld1q_f32(ar + p);
        float32x4_t va1 = vld1q_f32(ar + p + 4);
        c0a = eosi_neon_fma_f32(c0a, va0, vld1q_f32(b0 + p));
        c0b = eosi_neon_fma_f32(c0b, va1, vld1q_f32(b0 + p + 4));
        c1a = eosi_neon_fma_f32(c1a, va0, vld1q_f32(b1 + p));
        c1b = eosi_neon_fma_f32(c1b, va1, vld1q_f32(b1 + p + 4));
        c2a = eosi_neon_fma_f32(c2a, va0, vld1q_f32(b2 + p));
        c2b = eosi_neon_fma_f32(c2b, va1, vld1q_f32(b2 + p + 4));
        c3a = eosi_neon_fma_f32(c3a, va0, vld1q_f32(b3 + p));
        c3b = eosi_neon_fma_f32(c3b, va1, vld1q_f32(b3 + p + 4));
    }
    if (k8 < k4) {
        float32x4_t va0 = vld1q_f32(ar + k8);
        c0a = eosi_neon_fma_f32(c0a, va0, vld1q_f32(b0 + k8));
        c1a = eosi_neon_fma_f32(c1a, va0, vld1q_f32(b1 + k8));
        c2a = eosi_neon_fma_f32(c2a, va0, vld1q_f32(b2 + k8));
        c3a = eosi_neon_fma_f32(c3a, va0, vld1q_f32(b3 + k8));
    }
    for (p = k4; p < k; ++p) {
        float a = ar[p];
        t0 += a * b0[p];
        t1 += a * b1[p];
        t2 += a * b2[p];
        t3 += a * b3[p];
    }
    out4[0] = eosi_neon_hsum_f32(vaddq_f32(c0a, c0b)) + t0;
    out4[1] = eosi_neon_hsum_f32(vaddq_f32(c1a, c1b)) + t1;
    out4[2] = eosi_neon_hsum_f32(vaddq_f32(c2a, c2b)) + t2;
    out4[3] = eosi_neon_hsum_f32(vaddq_f32(c3a, c3b)) + t3;
}

/* 2x4 tile (2 rows of A against 4 rows of B): halves B memory bandwidth
 * for batched / prefill matmuls (m >= 2). */
static inline void neon_dot_2x4(const float *a0, const float *a1,
                                const float *b0, const float *b1,
                                const float *b2, const float *b3,
                                uint32_t k, float *out0, float *out1) {
    float32x4_t c00 = vdupq_n_f32(0.0f), c01 = vdupq_n_f32(0.0f);
    float32x4_t c02 = vdupq_n_f32(0.0f), c03 = vdupq_n_f32(0.0f);
    float32x4_t c10 = vdupq_n_f32(0.0f), c11 = vdupq_n_f32(0.0f);
    float32x4_t c12 = vdupq_n_f32(0.0f), c13 = vdupq_n_f32(0.0f);
    uint32_t k4 = k & ~3u;
    uint32_t p;
    float t00 = 0.0f, t01 = 0.0f, t02 = 0.0f, t03 = 0.0f;
    float t10 = 0.0f, t11 = 0.0f, t12 = 0.0f, t13 = 0.0f;

    for (p = 0; p < k4; p += 4) {
        float32x4_t va0 = vld1q_f32(a0 + p);
        float32x4_t va1 = vld1q_f32(a1 + p);
        float32x4_t vb0 = vld1q_f32(b0 + p);
        float32x4_t vb1 = vld1q_f32(b1 + p);
        float32x4_t vb2 = vld1q_f32(b2 + p);
        float32x4_t vb3 = vld1q_f32(b3 + p);
        c00 = eosi_neon_fma_f32(c00, va0, vb0);
        c10 = eosi_neon_fma_f32(c10, va1, vb0);
        c01 = eosi_neon_fma_f32(c01, va0, vb1);
        c11 = eosi_neon_fma_f32(c11, va1, vb1);
        c02 = eosi_neon_fma_f32(c02, va0, vb2);
        c12 = eosi_neon_fma_f32(c12, va1, vb2);
        c03 = eosi_neon_fma_f32(c03, va0, vb3);
        c13 = eosi_neon_fma_f32(c13, va1, vb3);
    }
    for (p = k4; p < k; ++p) {
        float x0 = a0[p], x1 = a1[p];
        t00 += x0 * b0[p]; t10 += x1 * b0[p];
        t01 += x0 * b1[p]; t11 += x1 * b1[p];
        t02 += x0 * b2[p]; t12 += x1 * b2[p];
        t03 += x0 * b3[p]; t13 += x1 * b3[p];
    }
    out0[0] = eosi_neon_hsum_f32(c00) + t00;
    out0[1] = eosi_neon_hsum_f32(c01) + t01;
    out0[2] = eosi_neon_hsum_f32(c02) + t02;
    out0[3] = eosi_neon_hsum_f32(c03) + t03;
    out1[0] = eosi_neon_hsum_f32(c10) + t10;
    out1[1] = eosi_neon_hsum_f32(c11) + t11;
    out1[2] = eosi_neon_hsum_f32(c12) + t12;
    out1[3] = eosi_neon_hsum_f32(c13) + t13;
}

/* Single dot product with 4-way accumulator unroll (16 floats/iter) so
 * small-n shapes (including n=1) break the FMA latency dependency chain. */
static inline float neon_dot_1x1(const float *ar, const float *br, uint32_t k) {
    float32x4_t acc0 = vdupq_n_f32(0.0f);
    float32x4_t acc1 = vdupq_n_f32(0.0f);
    float32x4_t acc2 = vdupq_n_f32(0.0f);
    float32x4_t acc3 = vdupq_n_f32(0.0f);
    uint32_t k16 = k & ~15u;
    uint32_t k4  = k & ~3u;
    uint32_t p;
    float tail = 0.0f;

    for (p = 0; p < k16; p += 16) {
        acc0 = eosi_neon_fma_f32(acc0, vld1q_f32(ar + p),      vld1q_f32(br + p));
        acc1 = eosi_neon_fma_f32(acc1, vld1q_f32(ar + p +  4), vld1q_f32(br + p +  4));
        acc2 = eosi_neon_fma_f32(acc2, vld1q_f32(ar + p +  8), vld1q_f32(br + p +  8));
        acc3 = eosi_neon_fma_f32(acc3, vld1q_f32(ar + p + 12), vld1q_f32(br + p + 12));
    }
    for (p = k16; p < k4; p += 4) {
        acc0 = eosi_neon_fma_f32(acc0, vld1q_f32(ar + p), vld1q_f32(br + p));
    }
    for (p = k4; p < k; ++p) {
        tail += ar[p] * br[p];
    }
    return eosi_neon_hsum_f32(
               vaddq_f32(vaddq_f32(acc0, acc1), vaddq_f32(acc2, acc3)))
         + tail;
}

static eos_status_t neon_matmul_f32(const float *a, const float *b, float *c,
                                    uint32_t m, uint32_t n, uint32_t k) {
    uint32_t i = 0, j;
    if (a == NULL || b == NULL || c == NULL) return EOS_E_INVALID_ARG;

    for (; i + 1 < m; i += 2) {
        const float *a0 = a + (size_t)i * k;
        const float *a1 = a + (size_t)(i + 1) * k;
        float       *c0 = c + (size_t)i * n;
        float       *c1 = c + (size_t)(i + 1) * n;
        for (j = 0; j + 3 < n; j += 4) {
            neon_dot_2x4(a0, a1,
                         b + (size_t)(j + 0) * k,
                         b + (size_t)(j + 1) * k,
                         b + (size_t)(j + 2) * k,
                         b + (size_t)(j + 3) * k,
                         k, c0 + j, c1 + j);
        }
        for (; j < n; ++j) {
            const float *br = b + (size_t)j * k;
            c0[j] = neon_dot_1x1(a0, br, k);
            c1[j] = neon_dot_1x1(a1, br, k);
        }
    }

    if (i < m) {
        const float *ar = a + (size_t)i * k;
        float       *cr = c + (size_t)i * n;
        for (j = 0; j + 3 < n; j += 4) {
            neon_dot_1x4(ar,
                         b + (size_t)(j + 0) * k,
                         b + (size_t)(j + 1) * k,
                         b + (size_t)(j + 2) * k,
                         b + (size_t)(j + 3) * k,
                         k, cr + j);
        }
        for (; j < n; ++j) {
            cr[j] = neon_dot_1x1(ar, b + (size_t)j * k, k);
        }
    }
    return EOS_OK;
}

static eos_status_t neon_probe(void) { return EOS_OK; }   /* always present where compiled */

static const eos_backend_vt_t k_neon = {
    "arm_neon", 40, neon_probe,
    {
        neon_matmul_f32,
        eosi_neon_matmul_q,
        eosi_neon_rmsnorm,
        eosi_neon_softmax,
        eosi_neon_rope,
        eosi_neon_silu,
        eosi_neon_gelu
    }
};

eos_status_t eosi_backend_neon_register(void) {
    return eos_backend_register(&k_neon);
}

#else
eos_status_t eosi_backend_neon_register(void) { return EOS_E_UNSUPPORTED; }
#endif
