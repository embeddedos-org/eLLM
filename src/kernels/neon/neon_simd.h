/*
 * src/kernels/neon/neon_simd.h — shared portable ARM NEON inline helpers.
 *
 * Included only by src/kernels/neon/ translation units when
 * EOSLLM_HAVE_KERNEL_NEON=1. Supports both AArch64 (with optional
 * __ARM_FEATURE_DOTPROD) and 32-bit ARM NEON fallbacks.
 */
#ifndef EOSI_KERNELS_NEON_SIMD_H
#define EOSI_KERNELS_NEON_SIMD_H
#pragma once

#if EOSLLM_HAVE_KERNEL_NEON

#include <arm_neon.h>
#include <float.h>
#include <stdint.h>
#include <string.h>

#include "../../util/f16.h"

#ifndef EOSI_NEON_AARCH64
#if defined(__aarch64__) || defined(__arm64__) || defined(_M_ARM64)
#define EOSI_NEON_AARCH64 1
#else
#define EOSI_NEON_AARCH64 0
#endif
#endif

static inline float32x4_t eosi_neon_fma_f32(float32x4_t acc,
                                            float32x4_t a,
                                            float32x4_t b) {
#if defined(__ARM_FEATURE_FMA)
    return vfmaq_f32(acc, a, b);
#else
    return vmlaq_f32(acc, a, b);
#endif
}

static inline float32x4_t eosi_neon_fms_f32(float32x4_t acc,
                                            float32x4_t a,
                                            float32x4_t b) {
#if defined(__ARM_FEATURE_FMA)
    return vfmsq_f32(acc, a, b);
#else
    return vmlsq_f32(acc, a, b);
#endif
}

static inline float eosi_neon_hsum_f32(float32x4_t v) {
#if EOSI_NEON_AARCH64
    return vaddvq_f32(v);
#else
    float32x2_t s = vadd_f32(vget_low_f32(v), vget_high_f32(v));
    s = vpadd_f32(s, s);
    return vget_lane_f32(s, 0);
#endif
}

static inline float eosi_neon_hmax_f32(float32x4_t v) {
#if EOSI_NEON_AARCH64
    return vmaxvq_f32(v);
#else
    float32x2_t m = vmax_f32(vget_low_f32(v), vget_high_f32(v));
    m = vpmax_f32(m, m);
    return vget_lane_f32(m, 0);
#endif
}

static inline int32_t eosi_neon_hsum_s32(int32x4_t v) {
#if EOSI_NEON_AARCH64
    return vaddvq_s32(v);
#else
    int32x2_t s = vadd_s32(vget_low_s32(v), vget_high_s32(v));
    s = vpadd_s32(s, s);
    return vget_lane_s32(s, 0);
#endif
}

/* Horizontal reduction of 4 independent int32x4_t accumulators into a
 * single 4-lane f32 vector: lane k holds (float)hsum(d_k). */
static inline float32x4_t eosi_neon_hsum4_s32_to_f32(int32x4_t d0,
                                                     int32x4_t d1,
                                                     int32x4_t d2,
                                                     int32x4_t d3) {
#if EOSI_NEON_AARCH64
    int32x4_t p01 = vpaddq_s32(d0, d1);
    int32x4_t p23 = vpaddq_s32(d2, d3);
    return vcvtq_f32_s32(vpaddq_s32(p01, p23));
#else
    int32_t tmp[4];
    tmp[0] = eosi_neon_hsum_s32(d0);
    tmp[1] = eosi_neon_hsum_s32(d1);
    tmp[2] = eosi_neon_hsum_s32(d2);
    tmp[3] = eosi_neon_hsum_s32(d3);
    return vcvtq_f32_s32(vld1q_s32(tmp));
#endif
}

/* Fast binary16 -> binary32 conversion (exact for all finite/inf values,
 * including subnormals; uses mandatory AArch64 fcvtl where available). */
static inline float eosi_neon_f16_to_f32(eosi_f16_t h) {
#if EOSI_NEON_AARCH64
    uint16x4_t u = vdup_n_u16(h);
    return vgetq_lane_f32(vcvt_f32_f16(vreinterpret_f16_u16(u)), 0);
#else
    return eosi_f16_to_f32(h);
#endif
}

/* Convert 4 binary16 scales to one float32x4_t in a single instruction
 * on AArch64. */
static inline float32x4_t eosi_neon_f16x4_to_f32(eosi_f16_t h0,
                                                 eosi_f16_t h1,
                                                 eosi_f16_t h2,
                                                 eosi_f16_t h3) {
#if EOSI_NEON_AARCH64
    uint16_t tmp[4];
    tmp[0] = h0;
    tmp[1] = h1;
    tmp[2] = h2;
    tmp[3] = h3;
    return vcvt_f32_f16(vreinterpret_f16_u16(vld1_u16(tmp)));
#else
    float tmp[4];
    tmp[0] = eosi_f16_to_f32(h0);
    tmp[1] = eosi_f16_to_f32(h1);
    tmp[2] = eosi_f16_to_f32(h2);
    tmp[3] = eosi_f16_to_f32(h3);
    return vld1q_f32(tmp);
#endif
}

/* Signed 8-bit x 8-bit dot product accumulated into int32x4_t.
 * Uses hardware SDOT when __ARM_FEATURE_DOTPROD is enabled and falls
 * back to baseline ARMv8/v7 NEON vmull_s8 + vpadalq_s16 otherwise.
 * Both paths yield identical horizontal sums without int16 overflow. */
static inline int32x4_t eosi_neon_dot_s8(int32x4_t acc,
                                         int8x16_t a,
                                         int8x16_t b) {
#if defined(__ARM_FEATURE_DOTPROD)
    return vdotq_s32(acc, a, b);
#else
    int16x8_t p_lo = vmull_s8(vget_low_s8(a), vget_low_s8(b));
    int16x8_t p_hi = vmull_s8(vget_high_s8(a), vget_high_s8(b));
    acc = vpadalq_s16(acc, p_lo);
    acc = vpadalq_s16(acc, p_hi);
    return acc;
#endif
}

/* Round 4 f32 lanes to nearest integer (ties to even on AArch64). */
static inline int32x4_t eosi_neon_round_s32(float32x4_t v) {
#if EOSI_NEON_AARCH64
    return vcvtnq_s32_f32(v);
#else
    float32x4_t half = vdupq_n_f32(0.5f);
    uint32x4_t  neg  = vcltq_f32(v, vdupq_n_f32(0.0f));
    float32x4_t adj  = vbslq_f32(neg, vdupq_n_f32(-0.5f), half);
    return vcvtq_s32_f32(vaddq_f32(v, adj));
#endif
}

/* Block-quantize 32 f32 activations into two int8x16_t vectors (values in
 * [-127, +127]), returning the f32 block scale and optionally the exact
 * f32 sum of the 32 raw activations (used by Q4_K min-term subtraction).
 * Returns 1 if the block contains +/-Inf (or if out_sum_f32 is requested
 * and non-finite), signaling callers to fall back to an exact-f32 kernel
 * for IEEE-exact Inf * 0 and (+Inf) + (-Inf) semantics; 0 otherwise. */
static inline int eosi_neon_quantize_sub32(const float *aa,
                                           int8x16_t *out_q0,
                                           int8x16_t *out_q1,
                                           float *out_scale,
                                           float *out_sum_f32) {
    float32x4_t va0 = vld1q_f32(aa +  0);
    float32x4_t va1 = vld1q_f32(aa +  4);
    float32x4_t va2 = vld1q_f32(aa +  8);
    float32x4_t va3 = vld1q_f32(aa + 12);
    float32x4_t va4 = vld1q_f32(aa + 16);
    float32x4_t va5 = vld1q_f32(aa + 20);
    float32x4_t va6 = vld1q_f32(aa + 24);
    float32x4_t va7 = vld1q_f32(aa + 28);

    float32x4_t m01 = vmaxq_f32(vabsq_f32(va0), vabsq_f32(va1));
    float32x4_t m23 = vmaxq_f32(vabsq_f32(va2), vabsq_f32(va3));
    float32x4_t m45 = vmaxq_f32(vabsq_f32(va4), vabsq_f32(va5));
    float32x4_t m67 = vmaxq_f32(vabsq_f32(va6), vabsq_f32(va7));
    float max_abs = eosi_neon_hmax_f32(
        vmaxq_f32(vmaxq_f32(m01, m23), vmaxq_f32(m45, m67)));

    float scale, inv_scale;
    int non_finite_sum = 0;

    if (out_sum_f32 != NULL) {
        float32x4_t s01 = vaddq_f32(va0, va1);
        float32x4_t s23 = vaddq_f32(va2, va3);
        float32x4_t s45 = vaddq_f32(va4, va5);
        float32x4_t s67 = vaddq_f32(va6, va7);
        float sum = eosi_neon_hsum_f32(
            vaddq_f32(vaddq_f32(s01, s23), vaddq_f32(s45, s67)));
        *out_sum_f32 = sum;
        if (!(sum >= -FLT_MAX && sum <= FLT_MAX)) {
            non_finite_sum = 1;
        }
    }

    /* Guard against subnormal max_abs whose reciprocal would overflow f32,
     * route +/-Inf to a cold path, and propagate NaN into scale instead of
     * silently zeroing the block. */
    if (max_abs > 1e-35f && max_abs <= FLT_MAX) {
        scale     = max_abs / 127.0f;
        inv_scale = 127.0f / max_abs;
    } else if (max_abs > FLT_MAX) {
        int8_t qbuf[32];
        int p;
        for (p = 0; p < 32; ++p) {
            qbuf[p] = (int8_t)((aa[p] > FLT_MAX) ? 127
                             : ((aa[p] < -FLT_MAX) ? -127 : 0));
        }
        *out_q0    = vld1q_s8(qbuf);
        *out_q1    = vld1q_s8(qbuf + 16);
        *out_scale = max_abs;
        return 1;
    } else {
        scale     = (max_abs == max_abs) ? 0.0f : max_abs;
        inv_scale = 0.0f;
    }

    {
        float32x4_t vinv = vdupq_n_f32(inv_scale);
        int32x4_t q0 = eosi_neon_round_s32(vmulq_f32(va0, vinv));
        int32x4_t q1 = eosi_neon_round_s32(vmulq_f32(va1, vinv));
        int32x4_t q2 = eosi_neon_round_s32(vmulq_f32(va2, vinv));
        int32x4_t q3 = eosi_neon_round_s32(vmulq_f32(va3, vinv));
        int32x4_t q4 = eosi_neon_round_s32(vmulq_f32(va4, vinv));
        int32x4_t q5 = eosi_neon_round_s32(vmulq_f32(va5, vinv));
        int32x4_t q6 = eosi_neon_round_s32(vmulq_f32(va6, vinv));
        int32x4_t q7 = eosi_neon_round_s32(vmulq_f32(va7, vinv));

        int16x8_t p16_0 = vcombine_s16(vqmovn_s32(q0), vqmovn_s32(q1));
        int16x8_t p16_1 = vcombine_s16(vqmovn_s32(q2), vqmovn_s32(q3));
        int16x8_t p16_2 = vcombine_s16(vqmovn_s32(q4), vqmovn_s32(q5));
        int16x8_t p16_3 = vcombine_s16(vqmovn_s32(q6), vqmovn_s32(q7));

        *out_q0    = vcombine_s8(vqmovn_s16(p16_0), vqmovn_s16(p16_1));
        *out_q1    = vcombine_s8(vqmovn_s16(p16_2), vqmovn_s16(p16_3));
        *out_scale = scale;
    }
    return non_finite_sum;
}

/* Vectorized expf(x) using Cody-Waite range reduction, a degree-6 Taylor
 * polynomial on [-ln(2)/2, +ln(2)/2], and split-exponent 2^k1 * 2^k2
 * scaling so subnormals down to -104 and values up to +88.7228f (and +Inf
 * overflow above) are handled without signed integer overflow or UB.
 * Max relative error is ~1-2 ULP across finite float32 inputs. */
static inline float32x4_t eosi_neon_exp_f32(float32x4_t x) {
    const float32x4_t v_lo     = vdupq_n_f32(-104.0f);
    const float32x4_t v_hi     = vdupq_n_f32(89.0f);
    const float32x4_t v_log2e  = vdupq_n_f32(1.4426950408889634f);
    const float32x4_t v_ln2_hi = vdupq_n_f32(0.693145751953125f);
    const float32x4_t v_ln2_lo = vdupq_n_f32(1.428606765330187045e-6f);
    const float32x4_t c1       = vdupq_n_f32(1.0f);
    const float32x4_t c2       = vdupq_n_f32(0.5f);
    const float32x4_t c3       = vdupq_n_f32(0.1666666716337204f);
    const float32x4_t c4       = vdupq_n_f32(0.0416666679084301f);
    const float32x4_t c5       = vdupq_n_f32(0.008333333767950535f);
    const float32x4_t c6       = vdupq_n_f32(0.0013888889225199819f);

    /* Clamp to [-104, 89]: keeps k in [-150, 128] so both k1 and k2 stay
     * strictly inside normal float exponent range [52, 191]. */
    float32x4_t xc = vmaxq_f32(vminq_f32(x, v_hi), v_lo);
    float32x4_t z  = vmulq_f32(xc, v_log2e);
    int32x4_t   ki = eosi_neon_round_s32(z);
    float32x4_t kf = vcvtq_f32_s32(ki);

    /* Cody-Waite reduction: r = (xc - kf*ln2_hi) - kf*ln2_lo. */
    float32x4_t r  = eosi_neon_fms_f32(xc, kf, v_ln2_hi);
    r = eosi_neon_fms_f32(r, kf, v_ln2_lo);

    /* Horner evaluation of 1 + r + r^2/2! + ... + r^6/6!. */
    float32x4_t p  = eosi_neon_fma_f32(c5, c6, r);
    p = eosi_neon_fma_f32(c4, p, r);
    p = eosi_neon_fma_f32(c3, p, r);
    p = eosi_neon_fma_f32(c2, p, r);
    p = eosi_neon_fma_f32(c1, p, r);
    p = eosi_neon_fma_f32(c1, p, r);

    /* Reconstruct 2^k = 2^k1 * 2^k2. */
    {
        int32x4_t   k1   = vshrq_n_s32(ki, 1);
        int32x4_t   k2   = vsubq_s32(ki, k1);
        int32x4_t   bias = vdupq_n_s32(127);
        float32x4_t s1   = vreinterpretq_f32_s32(
                               vshlq_n_s32(vaddq_s32(k1, bias), 23));
        float32x4_t s2   = vreinterpretq_f32_s32(
                               vshlq_n_s32(vaddq_s32(k2, bias), 23));
        float32x4_t res  = vmulq_f32(vmulq_f32(p, s1), s2);
        /* Preserve NaN inputs (NaN fails x == x). */
        return vbslq_f32(vceqq_f32(x, x), res, x);
    }
}

/* Vectorized f32 division (exact hardware vdivq_f32 on AArch64; two
 * Newton-Raphson reciprocal steps on 32-bit NEON with +Inf guard). */
static inline float32x4_t eosi_neon_div_f32(float32x4_t num,
                                            float32x4_t den) {
#if EOSI_NEON_AARCH64
    return vdivq_f32(num, den);
#else
    uint32x4_t huge = vcgeq_f32(den, vdupq_n_f32(1e38f));
    float32x4_t safe_den = vbslq_f32(huge, vdupq_n_f32(1.0f), den);
    float32x4_t r = vrecpeq_f32(safe_den);
    r = vmulq_f32(vrecpsq_f32(safe_den, r), r);
    r = vmulq_f32(vrecpsq_f32(safe_den, r), r);
    r = vbslq_f32(huge, vdupq_n_f32(0.0f), r);
    return vmulq_f32(num, r);
#endif
}

#endif /* EOSLLM_HAVE_KERNEL_NEON */

#endif /* EOSI_KERNELS_NEON_SIMD_H */
