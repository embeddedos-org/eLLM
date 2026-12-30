/*
 * src/kernels/neon/matmul_q1_58.c — ARM NEON matmul against BitNet-style
 * q1_58 ternary weight blocks (160 elements in 36 bytes: f16 scale,
 * u16 n_zeros, 32 packed 5-trit bytes).
 *
 * Provides two complementary kernels:
 *   1. eosi_neon_matmul_q1_58      — exact-f32 widening using a 256-entry
 *      compile-time 5-trit LUT (2 KB, L1-resident) assembled in GPRs into
 *      int8x16_t vectors (zero divisions, zero stack forwarding stalls),
 *      tiled across 4 columns. Matches scalar within ~1e-5.
 *   2. eosi_neon_matmul_q1_58_int8 — stack-tiled activation int8
 *      quantization (two 80-element sub-blocks per 160-element block,
 *      stride-5 deinterleaved once per tile and reused across all N cols)
 *      paired with pure-NEON base-3 trit decoding (exact magic-multiply
 *      division by 3 + 32-byte vqtbl2q_s8 lookup for trits 2..4, zero
 *      GPR-to-SIMD moves) and 4-column eosi_neon_dot_s8 (hardware SDOT
 *      when __ARM_FEATURE_DOTPROD is present, baseline ARMv8 fallback
 *      otherwise). Delegates n < 4 to eosi_neon_matmul_q1_58.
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

#define Q158_BLOCK_ELEMS   160u
#define Q158_BLOCK_BYTES    36u
#define Q158_TILE_BLOCKS    12u   /* 12 * 160 = 1920 elems -> ~2.0 KB stack */

/* Pack 5 signed int8 trits {-1, 0, +1} into bits 0..39 of a uint64_t
 * (little-endian byte order, top 24 bits zero). Matches scalar % 3u / 3u
 * identically for all 256 byte values 0..255. */
#define Q158_T(v) ((uint64_t)(uint8_t)((int)((v) % 3u) - 1))
#define Q158_E(v) ( \
    (Q158_T((v)))             | \
    (Q158_T((v) / 3u)  <<  8) | \
    (Q158_T((v) / 9u)  << 16) | \
    (Q158_T((v) / 27u) << 24) | \
    (Q158_T((v) / 81u) << 32) )
#define Q158_E4(b)  Q158_E((b) + 0u), Q158_E((b) + 1u), Q158_E((b) + 2u), Q158_E((b) + 3u)
#define Q158_E16(b) Q158_E4((b) + 0u), Q158_E4((b) + 4u), Q158_E4((b) + 8u), Q158_E4((b) + 12u)
#define Q158_E64(b) Q158_E16((b) + 0u), Q158_E16((b) + 16u), Q158_E16((b) + 32u), Q158_E16((b) + 48u)

static const uint64_t k_q158_lut[256] = {
    Q158_E64(  0u),
    Q158_E64( 64u),
    Q158_E64(128u),
    Q158_E64(192u)
};

#undef Q158_E64
#undef Q158_E16
#undef Q158_E4
#undef Q158_E
#undef Q158_T

/* Decode 16 packed bytes (80 trits) into 5 contiguous int8x16_t vectors. */
static inline void q158_decode_80_lut(const uint8_t qs[16], int8x16_t out[5]) {
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    int8_t tmp[80];
    int byte;
    for (byte = 0; byte < 16; ++byte) {
        uint64_t u = k_q158_lut[qs[byte]];
        tmp[byte * 5 + 0] = (int8_t)(u & 0xFFu);
        tmp[byte * 5 + 1] = (int8_t)((u >>  8) & 0xFFu);
        tmp[byte * 5 + 2] = (int8_t)((u >> 16) & 0xFFu);
        tmp[byte * 5 + 3] = (int8_t)((u >> 24) & 0xFFu);
        tmp[byte * 5 + 4] = (int8_t)((u >> 32) & 0xFFu);
    }
    out[0] = vld1q_s8(tmp +  0);
    out[1] = vld1q_s8(tmp + 16);
    out[2] = vld1q_s8(tmp + 32);
    out[3] = vld1q_s8(tmp + 48);
    out[4] = vld1q_s8(tmp + 64);
#else
    uint64_t u0  = k_q158_lut[qs[ 0]];
    uint64_t u1  = k_q158_lut[qs[ 1]];
    uint64_t u2  = k_q158_lut[qs[ 2]];
    uint64_t u3  = k_q158_lut[qs[ 3]];
    uint64_t u4  = k_q158_lut[qs[ 4]];
    uint64_t u5  = k_q158_lut[qs[ 5]];
    uint64_t u6  = k_q158_lut[qs[ 6]];
    uint64_t u7  = k_q158_lut[qs[ 7]];
    uint64_t u8  = k_q158_lut[qs[ 8]];
    uint64_t u9  = k_q158_lut[qs[ 9]];
    uint64_t u10 = k_q158_lut[qs[10]];
    uint64_t u11 = k_q158_lut[qs[11]];
    uint64_t u12 = k_q158_lut[qs[12]];
    uint64_t u13 = k_q158_lut[qs[13]];
    uint64_t u14 = k_q158_lut[qs[14]];
    uint64_t u15 = k_q158_lut[qs[15]];

    uint64_t lo0 =  u0         | (u1  << 40);
    uint64_t hi0 = (u1  >> 24) | (u2  << 16) | (u3  << 56);
    uint64_t lo1 = (u3  >>  8) | (u4  << 32);
    uint64_t hi1 = (u4  >> 32) | (u5  <<  8) | (u6  << 48);
    uint64_t lo2 = (u6  >> 16) | (u7  << 24);
    uint64_t hi2 =  u8         | (u9  << 40);
    uint64_t lo3 = (u9  >> 24) | (u10 << 16) | (u11 << 56);
    uint64_t hi3 = (u11 >>  8) | (u12 << 32);
    uint64_t lo4 = (u12 >> 32) | (u13 <<  8) | (u14 << 48);
    uint64_t hi4 = (u14 >> 16) | (u15 << 24);

    out[0] = vreinterpretq_s8_u64(vcombine_u64(vcreate_u64(lo0), vcreate_u64(hi0)));
    out[1] = vreinterpretq_s8_u64(vcombine_u64(vcreate_u64(lo1), vcreate_u64(hi1)));
    out[2] = vreinterpretq_s8_u64(vcombine_u64(vcreate_u64(lo2), vcreate_u64(hi2)));
    out[3] = vreinterpretq_s8_u64(vcombine_u64(vcreate_u64(lo3), vcreate_u64(hi3)));
    out[4] = vreinterpretq_s8_u64(vcombine_u64(vcreate_u64(lo4), vcreate_u64(hi4)));
#endif
}

static inline void q158_dot16_f32(int8x16_t w, const float *aa,
                                  float32x4_t *acc0, float32x4_t *acc1) {
    int16x8_t s16_lo = vmovl_s8(vget_low_s8(w));
    int16x8_t s16_hi = vmovl_s8(vget_high_s8(w));
    float32x4_t f0 = vcvtq_f32_s32(vmovl_s16(vget_low_s16(s16_lo)));
    float32x4_t f1 = vcvtq_f32_s32(vmovl_s16(vget_high_s16(s16_lo)));
    float32x4_t f2 = vcvtq_f32_s32(vmovl_s16(vget_low_s16(s16_hi)));
    float32x4_t f3 = vcvtq_f32_s32(vmovl_s16(vget_high_s16(s16_hi)));
    *acc0 = eosi_neon_fma_f32(*acc0, vld1q_f32(aa +  0), f0);
    *acc1 = eosi_neon_fma_f32(*acc1, vld1q_f32(aa +  4), f1);
    *acc0 = eosi_neon_fma_f32(*acc0, vld1q_f32(aa +  8), f2);
    *acc1 = eosi_neon_fma_f32(*acc1, vld1q_f32(aa + 12), f3);
}

static inline float q158_block_dot_f32(const uint8_t *qs, const float *aa) {
    int8x16_t w[5];
    float32x4_t p0 = vdupq_n_f32(0.0f);
    float32x4_t p1 = vdupq_n_f32(0.0f);

    q158_decode_80_lut(qs, w);
    q158_dot16_f32(w[0], aa +  0, &p0, &p1);
    q158_dot16_f32(w[1], aa + 16, &p0, &p1);
    q158_dot16_f32(w[2], aa + 32, &p0, &p1);
    q158_dot16_f32(w[3], aa + 48, &p0, &p1);
    q158_dot16_f32(w[4], aa + 64, &p0, &p1);

    q158_decode_80_lut(qs + 16, w);
    q158_dot16_f32(w[0], aa +  80, &p0, &p1);
    q158_dot16_f32(w[1], aa +  96, &p0, &p1);
    q158_dot16_f32(w[2], aa + 112, &p0, &p1);
    q158_dot16_f32(w[3], aa + 128, &p0, &p1);
    q158_dot16_f32(w[4], aa + 144, &p0, &p1);

    return eosi_neon_hsum_f32(vaddq_f32(p0, p1));
}

eos_status_t eosi_neon_matmul_q1_58(const float *a, const void *b_q,
                                    float *c,
                                    uint32_t m, uint32_t n, uint32_t k) {
    const uint8_t *b_bytes = (const uint8_t *)b_q;
    uint32_t blocks_per_row;
    size_t row_stride;
    uint32_t i, j;

    if (a == NULL || b_q == NULL || c == NULL) return EOS_E_INVALID_ARG;
    if ((k % Q158_BLOCK_ELEMS) != 0) return EOS_E_INVALID_ARG;

    blocks_per_row = k / Q158_BLOCK_ELEMS;
    row_stride     = (size_t)blocks_per_row * Q158_BLOCK_BYTES;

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
                const float *aa = ar + (size_t)b * Q158_BLOCK_ELEMS;
                eosi_f16_t s0, s1, s2, s3;
                float dots[4];
                float32x4_t vscales;

                memcpy(&s0, br0, 2);
                memcpy(&s1, br1, 2);
                memcpy(&s2, br2, 2);
                memcpy(&s3, br3, 2);
                vscales = eosi_neon_f16x4_to_f32(s0, s1, s2, s3);

                dots[0] = q158_block_dot_f32(br0 + 4, aa);
                dots[1] = q158_block_dot_f32(br1 + 4, aa);
                dots[2] = q158_block_dot_f32(br2 + 4, aa);
                dots[3] = q158_block_dot_f32(br3 + 4, aa);

                vacc = eosi_neon_fma_f32(vacc, vscales, vld1q_f32(dots));
                br0 += Q158_BLOCK_BYTES; br1 += Q158_BLOCK_BYTES;
                br2 += Q158_BLOCK_BYTES; br3 += Q158_BLOCK_BYTES;
            }
            vst1q_f32(cr + j, vacc);
        }

        for (; j < n; ++j) {
            const uint8_t *br = b_bytes + (size_t)j * row_stride;
            float acc = 0.0f;
            uint32_t b;

            for (b = 0; b < blocks_per_row; ++b) {
                const float *aa = ar + (size_t)b * Q158_BLOCK_ELEMS;
                eosi_f16_t scale_h;
                float scale;
                memcpy(&scale_h, br, 2);
                scale = eosi_neon_f16_to_f32(scale_h);
                acc  += scale * q158_block_dot_f32(br + 4, aa);
                br   += Q158_BLOCK_BYTES;
            }
            cr[j] = acc;
        }
    }
    return EOS_OK;
}

/* ------------------------------------------------------------------ */
/* Pure-NEON int8 DOTPROD path for n >= 4                             */
/*                                                                    */
/* Quantizes each 80-element half-block (corresponding to 16 packed   */
/* qs bytes) into 5 stride-5 deinterleaved int8x16_t vectors ONCE per */
/* tile. Then each column decodes 16 packed bytes directly into 5     */
/* int8x16_t trit vectors purely in NEON registers (no GPR-to-SIMD    */
/* moves, no transpose) and runs 5 SDOTs into one int32x4_t.          */
/* ------------------------------------------------------------------ */

#if EOSI_NEON_AARCH64
/* Lookup tables for trits 2, 3, 4 indexed by q2 = packed / 9 in [0, 28]. */
static const int8_t k_q2_t2[32] = {
    -1,  0,  1, -1,  0,  1, -1,  0,  1, -1,  0,  1, -1,  0,  1, -1,
     0,  1, -1,  0,  1, -1,  0,  1, -1,  0,  1, -1,  0,  0,  0,  0
};
static const int8_t k_q2_t3[32] = {
    -1, -1, -1,  0,  0,  0,  1,  1,  1, -1, -1, -1,  0,  0,  0,  1,
     1,  1, -1, -1, -1,  0,  0,  0,  1,  1,  1, -1, -1,  0,  0,  0
};
static const int8_t k_q2_t4[32] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1,  0,  0,  0,  0,  0,  0,  0,
     0,  0,  1,  1,  1,  1,  1,  1,  1,  1,  1, -1, -1,  0,  0,  0
};
#endif

/* Quantize 80 floats into 5 stride-5 deinterleaved int8x16_t vectors:
 * aq[t][byte] = round(aa[byte * 5 + t] / scale), for byte in 0..15, t in 0..4.
 * Returns 1 if the block contains +/-Inf (caller should fall back to
 * eosi_neon_matmul_q1_58 for IEEE-exact Inf * 0 / (+Inf)+(-Inf) semantics),
 * 0 otherwise. */
static inline int q158_quantize_80_deinterleaved(const float *aa,
                                                 int8x16_t aq[5],
                                                 float *out_scale) {
    float32x4_t m0 = vdupq_n_f32(0.0f);
    float32x4_t m1 = vdupq_n_f32(0.0f);
    float32x4_t m2 = vdupq_n_f32(0.0f);
    float32x4_t m3 = vdupq_n_f32(0.0f);
    int8_t tmp[80];
    int8_t d0[16], d1[16], d2[16], d3[16], d4[16];
    float max_abs, scale, inv_scale = 0.0f;
    int idx, b;
    int has_inf = 0;

    for (idx = 0; idx < 80; idx += 16) {
        m0 = vmaxq_f32(m0, vabsq_f32(vld1q_f32(aa + idx +  0)));
        m1 = vmaxq_f32(m1, vabsq_f32(vld1q_f32(aa + idx +  4)));
        m2 = vmaxq_f32(m2, vabsq_f32(vld1q_f32(aa + idx +  8)));
        m3 = vmaxq_f32(m3, vabsq_f32(vld1q_f32(aa + idx + 12)));
    }
    max_abs = eosi_neon_hmax_f32(vmaxq_f32(vmaxq_f32(m0, m1),
                                           vmaxq_f32(m2, m3)));
    if (max_abs > 1e-35f && max_abs <= FLT_MAX) {
        scale     = max_abs / 127.0f;
        inv_scale = 127.0f / max_abs;
    } else if (max_abs > FLT_MAX) {
        for (idx = 0; idx < 80; ++idx) {
            tmp[idx] = (int8_t)((aa[idx] > FLT_MAX) ? 127
                              : ((aa[idx] < -FLT_MAX) ? -127 : 0));
        }
        scale   = max_abs;
        has_inf = 1;
    } else {
        scale     = (max_abs == max_abs) ? 0.0f : max_abs;
        inv_scale = 0.0f;
    }

    if (!has_inf) {
        float32x4_t vinv = vdupq_n_f32(inv_scale);
        for (idx = 0; idx < 80; idx += 16) {
            int32x4_t q0 = eosi_neon_round_s32(vmulq_f32(vld1q_f32(aa + idx +  0), vinv));
            int32x4_t q1 = eosi_neon_round_s32(vmulq_f32(vld1q_f32(aa + idx +  4), vinv));
            int32x4_t q2 = eosi_neon_round_s32(vmulq_f32(vld1q_f32(aa + idx +  8), vinv));
            int32x4_t q3 = eosi_neon_round_s32(vmulq_f32(vld1q_f32(aa + idx + 12), vinv));
            int16x8_t p0 = vcombine_s16(vqmovn_s32(q0), vqmovn_s32(q1));
            int16x8_t p1 = vcombine_s16(vqmovn_s32(q2), vqmovn_s32(q3));
            vst1q_s8(tmp + idx, vcombine_s8(vqmovn_s16(p0), vqmovn_s16(p1)));
        }
    }

    for (b = 0; b < 16; ++b) {
        d0[b] = tmp[b * 5 + 0];
        d1[b] = tmp[b * 5 + 1];
        d2[b] = tmp[b * 5 + 2];
        d3[b] = tmp[b * 5 + 3];
        d4[b] = tmp[b * 5 + 4];
    }
    aq[0] = vld1q_s8(d0);
    aq[1] = vld1q_s8(d1);
    aq[2] = vld1q_s8(d2);
    aq[3] = vld1q_s8(d3);
    aq[4] = vld1q_s8(d4);
    *out_scale = scale;
    return has_inf;
}

/* Exact unsigned division by 3 for 16 bytes in [0, 255]: (x * 171) >> 9. */
static inline uint8x16_t neon_div3_255(uint8x16_t x) {
    const uint8x8_t c171 = vdup_n_u8(171u);
    uint16x8_t lo = vmull_u8(vget_low_u8(x),  c171);
    uint16x8_t hi = vmull_u8(vget_high_u8(x), c171);
    return vshrq_n_u8(vcombine_u8(vshrn_n_u16(lo, 8), vshrn_n_u16(hi, 8)), 1);
}

/* Exact unsigned division by 3 for 16 bytes in [0, 85]: (x * 86) >> 8. */
static inline uint8x16_t neon_div3_85(uint8x16_t x) {
    const uint8x8_t c86 = vdup_n_u8(86u);
    uint16x8_t lo = vmull_u8(vget_low_u8(x),  c86);
    uint16x8_t hi = vmull_u8(vget_high_u8(x), c86);
    return vcombine_u8(vshrn_n_u16(lo, 8), vshrn_n_u16(hi, 8));
}

/* Decode 16 packed bytes purely in NEON and dot against 5 deinterleaved
 * activation vectors -> int32x4_t. */
static inline int32x4_t q158_dot80_pure_neon(const uint8_t *qs,
                                             const int8x16_t aq[5]
#if EOSI_NEON_AARCH64
                                             , int8x16x2_t tbl2,
                                             int8x16x2_t tbl3,
                                             int8x16x2_t tbl4
#endif
                                             ) {
    const uint8x16_t v3   = vdupq_n_u8(3u);
    const int8x16_t  vone = vdupq_n_s8(1);
    uint8x16_t q0 = vld1q_u8(qs);
    uint8x16_t q1 = neon_div3_255(q0);
    int8x16_t  t0 = vsubq_s8(vreinterpretq_s8_u8(vmlsq_u8(q0, q1, v3)), vone);
    uint8x16_t q2 = neon_div3_85(q1);
    int8x16_t  t1 = vsubq_s8(vreinterpretq_s8_u8(vmlsq_u8(q1, q2, v3)), vone);
    int8x16_t  t2, t3, t4;
    int32x4_t  dot;

#if EOSI_NEON_AARCH64
    t2 = vqtbl2q_s8(tbl2, q2);
    t3 = vqtbl2q_s8(tbl3, q2);
    t4 = vqtbl2q_s8(tbl4, q2);
#else
    {
        uint8x16_t q3 = neon_div3_85(q2);
        uint8x16_t q4 = neon_div3_85(q3);
        uint8x16_t q5 = neon_div3_85(q4);
        t2 = vsubq_s8(vreinterpretq_s8_u8(vmlsq_u8(q2, q3, v3)), vone);
        t3 = vsubq_s8(vreinterpretq_s8_u8(vmlsq_u8(q3, q4, v3)), vone);
        t4 = vsubq_s8(vreinterpretq_s8_u8(vmlsq_u8(q4, q5, v3)), vone);
    }
#endif

    dot = eosi_neon_dot_s8(vdupq_n_s32(0), t0, aq[0]);
    dot = eosi_neon_dot_s8(dot,            t1, aq[1]);
    dot = eosi_neon_dot_s8(dot,            t2, aq[2]);
    dot = eosi_neon_dot_s8(dot,            t3, aq[3]);
    dot = eosi_neon_dot_s8(dot,            t4, aq[4]);
    return dot;
}

eos_status_t eosi_neon_matmul_q1_58_int8(const float *a, const void *b_q,
                                         float *c,
                                         uint32_t m, uint32_t n, uint32_t k) {
    const uint8_t *b_bytes = (const uint8_t *)b_q;
#if EOSI_NEON_AARCH64
    int8x16x2_t tbl2, tbl3, tbl4;
#endif
    uint32_t blocks_per_row;
    size_t row_stride;
    uint32_t i, j, b0;

    if (a == NULL || b_q == NULL || c == NULL) return EOS_E_INVALID_ARG;
    if ((k % Q158_BLOCK_ELEMS) != 0) return EOS_E_INVALID_ARG;

    if (n < 4) {
        return eosi_neon_matmul_q1_58(a, b_q, c, m, n, k);
    }

#if EOSI_NEON_AARCH64
    tbl2.val[0] = vld1q_s8(k_q2_t2);      tbl2.val[1] = vld1q_s8(k_q2_t2 + 16);
    tbl3.val[0] = vld1q_s8(k_q2_t3);      tbl3.val[1] = vld1q_s8(k_q2_t3 + 16);
    tbl4.val[0] = vld1q_s8(k_q2_t4);      tbl4.val[1] = vld1q_s8(k_q2_t4 + 16);
#endif

    blocks_per_row = k / Q158_BLOCK_ELEMS;
    row_stride     = (size_t)blocks_per_row * Q158_BLOCK_BYTES;

    for (i = 0; i < m; ++i) {
        const float *ar = a + (size_t)i * k;
        float       *cr = c + (size_t)i * n;

        if (blocks_per_row == 0) {
            for (j = 0; j < n; ++j) cr[j] = 0.0f;
            continue;
        }

        for (b0 = 0; b0 < blocks_per_row; b0 += Q158_TILE_BLOCKS) {
            int8x16_t aq_lo[Q158_TILE_BLOCKS][5];
            int8x16_t aq_hi[Q158_TILE_BLOCKS][5];
            float     sc_lo[Q158_TILE_BLOCKS];
            float     sc_hi[Q158_TILE_BLOCKS];
            uint32_t  rem = blocks_per_row - b0;
            uint32_t  tb  = (rem < Q158_TILE_BLOCKS) ? rem : Q158_TILE_BLOCKS;
            uint32_t  t;
            int       has_inf = 0;

            for (t = 0; t < tb; ++t) {
                const float *aa = ar + (size_t)(b0 + t) * Q158_BLOCK_ELEMS;
                has_inf |= q158_quantize_80_deinterleaved(aa,      aq_lo[t], &sc_lo[t]);
                has_inf |= q158_quantize_80_deinterleaved(aa + 80, aq_hi[t], &sc_hi[t]);
            }
            if (has_inf) {
                eos_status_t st = eosi_neon_matmul_q1_58(ar, b_q, cr, 1, n, k);
                if (st != EOS_OK) return st;
                break;
            }

            /* 4-column sequential weight streaming with pure-NEON trit decode. */
            for (j = 0; j + 3 < n; j += 4) {
                const uint8_t *br0 = b_bytes + (size_t)(j + 0) * row_stride + (size_t)b0 * Q158_BLOCK_BYTES;
                const uint8_t *br1 = b_bytes + (size_t)(j + 1) * row_stride + (size_t)b0 * Q158_BLOCK_BYTES;
                const uint8_t *br2 = b_bytes + (size_t)(j + 2) * row_stride + (size_t)b0 * Q158_BLOCK_BYTES;
                const uint8_t *br3 = b_bytes + (size_t)(j + 3) * row_stride + (size_t)b0 * Q158_BLOCK_BYTES;
                float32x4_t vacc = (b0 == 0) ? vdupq_n_f32(0.0f) : vld1q_f32(cr + j);

                for (t = 0; t < tb; ++t) {
                    eosi_f16_t s0, s1, s2, s3;
                    int32x4_t dl0, dl1, dl2, dl3;
                    int32x4_t dh0, dh1, dh2, dh3;
                    float32x4_t vw, flo, fhi;

                    memcpy(&s0, br0, 2);
                    memcpy(&s1, br1, 2);
                    memcpy(&s2, br2, 2);
                    memcpy(&s3, br3, 2);
                    vw = eosi_neon_f16x4_to_f32(s0, s1, s2, s3);

#if EOSI_NEON_AARCH64
                    dl0 = q158_dot80_pure_neon(br0 +  4, aq_lo[t], tbl2, tbl3, tbl4);
                    dl1 = q158_dot80_pure_neon(br1 +  4, aq_lo[t], tbl2, tbl3, tbl4);
                    dl2 = q158_dot80_pure_neon(br2 +  4, aq_lo[t], tbl2, tbl3, tbl4);
                    dl3 = q158_dot80_pure_neon(br3 +  4, aq_lo[t], tbl2, tbl3, tbl4);
                    dh0 = q158_dot80_pure_neon(br0 + 20, aq_hi[t], tbl2, tbl3, tbl4);
                    dh1 = q158_dot80_pure_neon(br1 + 20, aq_hi[t], tbl2, tbl3, tbl4);
                    dh2 = q158_dot80_pure_neon(br2 + 20, aq_hi[t], tbl2, tbl3, tbl4);
                    dh3 = q158_dot80_pure_neon(br3 + 20, aq_hi[t], tbl2, tbl3, tbl4);
#else
                    dl0 = q158_dot80_pure_neon(br0 +  4, aq_lo[t]);
                    dl1 = q158_dot80_pure_neon(br1 +  4, aq_lo[t]);
                    dl2 = q158_dot80_pure_neon(br2 +  4, aq_lo[t]);
                    dl3 = q158_dot80_pure_neon(br3 +  4, aq_lo[t]);
                    dh0 = q158_dot80_pure_neon(br0 + 20, aq_hi[t]);
                    dh1 = q158_dot80_pure_neon(br1 + 20, aq_hi[t]);
                    dh2 = q158_dot80_pure_neon(br2 + 20, aq_hi[t]);
                    dh3 = q158_dot80_pure_neon(br3 + 20, aq_hi[t]);
#endif
                    br0 += Q158_BLOCK_BYTES; br1 += Q158_BLOCK_BYTES;
                    br2 += Q158_BLOCK_BYTES; br3 += Q158_BLOCK_BYTES;

                    flo = eosi_neon_hsum4_s32_to_f32(dl0, dl1, dl2, dl3);
                    fhi = eosi_neon_hsum4_s32_to_f32(dh0, dh1, dh2, dh3);
                    vacc = eosi_neon_fma_f32(
                               vacc, vw,
                               eosi_neon_fma_f32(vmulq_n_f32(flo, sc_lo[t]),
                                                 fhi, vdupq_n_f32(sc_hi[t])));
                }
                vst1q_f32(cr + j, vacc);
            }

            for (; j < n; ++j) {
                const uint8_t *br = b_bytes + (size_t)j * row_stride + (size_t)b0 * Q158_BLOCK_BYTES;
                float acc = (b0 == 0) ? 0.0f : cr[j];

                for (t = 0; t < tb; ++t) {
                    eosi_f16_t s_h;
                    int32x4_t dl, dh;
                    memcpy(&s_h, br, 2);
#if EOSI_NEON_AARCH64
                    dl = q158_dot80_pure_neon(br +  4, aq_lo[t], tbl2, tbl3, tbl4);
                    dh = q158_dot80_pure_neon(br + 20, aq_hi[t], tbl2, tbl3, tbl4);
#else
                    dl = q158_dot80_pure_neon(br +  4, aq_lo[t]);
                    dh = q158_dot80_pure_neon(br + 20, aq_hi[t]);
#endif
                    br += Q158_BLOCK_BYTES;
                    acc += eosi_neon_f16_to_f32(s_h)
                         * (sc_lo[t] * (float)eosi_neon_hsum_s32(dl)
                          + sc_hi[t] * (float)eosi_neon_hsum_s32(dh));
                }
                cr[j] = acc;
            }
        }
    }
    return EOS_OK;
}

#endif /* EOSLLM_HAVE_KERNEL_NEON */
