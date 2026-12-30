/*
 * src/kernels/neon/ops.c — ARM NEON implementations of rmsnorm, softmax,
 * rope, silu, and gelu.
 *
 * Pure ISO C99 + <arm_neon.h>, zero heap allocations, deterministic.
 * Tested against src/kernels/scalar/ oracles in tests/unit/test_runner.c.
 */
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "eosllm/eosllm.h"
#include "neon_internal.h"

#if EOSLLM_HAVE_KERNEL_NEON

#include "neon_simd.h"

/* ------------------------------------------------------------------ */
/* rmsnorm: y[i,j] = x[i,j] * (1 / sqrt(mean_j(x[i,j]^2) + eps)) * w  */
/* ------------------------------------------------------------------ */

eos_status_t eosi_neon_rmsnorm(const float *x, const float *w, float eps,
                               float *y, uint32_t rows, uint32_t cols) {
    uint32_t i, j;

    if (x == NULL || y == NULL) return EOS_E_INVALID_ARG;
    if (cols == 0) return EOS_E_INVALID_ARG;

    for (i = 0; i < rows; ++i) {
        const float *xr = x + (size_t)i * cols;
        float       *yr = y + (size_t)i * cols;
        float32x4_t s0 = vdupq_n_f32(0.0f);
        float32x4_t s1 = vdupq_n_f32(0.0f);
        float32x4_t s2 = vdupq_n_f32(0.0f);
        float32x4_t s3 = vdupq_n_f32(0.0f);
        uint32_t cols16 = cols & ~15u;
        uint32_t cols4  = cols & ~3u;
        float tail_sq = 0.0f;
        float mean_sq, scale;
        float32x4_t vscale;

        for (j = 0; j < cols16; j += 16) {
            float32x4_t v0 = vld1q_f32(xr + j);
            float32x4_t v1 = vld1q_f32(xr + j +  4);
            float32x4_t v2 = vld1q_f32(xr + j +  8);
            float32x4_t v3 = vld1q_f32(xr + j + 12);
            s0 = eosi_neon_fma_f32(s0, v0, v0);
            s1 = eosi_neon_fma_f32(s1, v1, v1);
            s2 = eosi_neon_fma_f32(s2, v2, v2);
            s3 = eosi_neon_fma_f32(s3, v3, v3);
        }
        for (j = cols16; j < cols4; j += 4) {
            float32x4_t v0 = vld1q_f32(xr + j);
            s0 = eosi_neon_fma_f32(s0, v0, v0);
        }
        for (j = cols4; j < cols; ++j) {
            tail_sq += xr[j] * xr[j];
        }

        mean_sq = (eosi_neon_hsum_f32(
                       vaddq_f32(vaddq_f32(s0, s1), vaddq_f32(s2, s3)))
                   + tail_sq) / (float)cols;
        scale  = 1.0f / sqrtf(mean_sq + eps);
        vscale = vdupq_n_f32(scale);

        if (w != NULL) {
            for (j = 0; j < cols16; j += 16) {
                vst1q_f32(yr + j,      vmulq_f32(vmulq_f32(vld1q_f32(xr + j),      vscale), vld1q_f32(w + j)));
                vst1q_f32(yr + j +  4, vmulq_f32(vmulq_f32(vld1q_f32(xr + j +  4), vscale), vld1q_f32(w + j +  4)));
                vst1q_f32(yr + j +  8, vmulq_f32(vmulq_f32(vld1q_f32(xr + j +  8), vscale), vld1q_f32(w + j +  8)));
                vst1q_f32(yr + j + 12, vmulq_f32(vmulq_f32(vld1q_f32(xr + j + 12), vscale), vld1q_f32(w + j + 12)));
            }
            for (j = cols16; j < cols4; j += 4) {
                vst1q_f32(yr + j, vmulq_f32(vmulq_f32(vld1q_f32(xr + j), vscale), vld1q_f32(w + j)));
            }
            for (j = cols4; j < cols; ++j) {
                yr[j] = xr[j] * scale * w[j];
            }
        } else {
            for (j = 0; j < cols16; j += 16) {
                vst1q_f32(yr + j,      vmulq_f32(vld1q_f32(xr + j),      vscale));
                vst1q_f32(yr + j +  4, vmulq_f32(vld1q_f32(xr + j +  4), vscale));
                vst1q_f32(yr + j +  8, vmulq_f32(vld1q_f32(xr + j +  8), vscale));
                vst1q_f32(yr + j + 12, vmulq_f32(vld1q_f32(xr + j + 12), vscale));
            }
            for (j = cols16; j < cols4; j += 4) {
                vst1q_f32(yr + j, vmulq_f32(vld1q_f32(xr + j), vscale));
            }
            for (j = cols4; j < cols; ++j) {
                yr[j] = xr[j] * scale;
            }
        }
    }
    return EOS_OK;
}

/* ------------------------------------------------------------------ */
/* softmax: in-place row-wise max-subtracted softmax with optional    */
/* causal mask.                                                        */
/* ------------------------------------------------------------------ */

eos_status_t eosi_neon_softmax(float *x, uint32_t rows, uint32_t cols,
                               const int32_t *mask_to_col) {
    const float32x4_t vzero = vdupq_n_f32(0.0f);
    uint32_t i, j;

    if (x == NULL) return EOS_E_INVALID_ARG;
    if (cols == 0) return EOS_E_INVALID_ARG;

    for (i = 0; i < rows; ++i) {
        float *xr = x + (size_t)i * cols;
        const int32_t mask  = (mask_to_col != NULL) ? mask_to_col[i] : (int32_t)cols;
        const int32_t valid = (mask < (int32_t)cols) ? mask : (int32_t)cols;
        uint32_t uvalid, uvalid16, uvalid8, uvalid4;
        float maxv, sum;

        if (valid <= 0) {
            uint32_t cols4 = cols & ~3u;
            for (j = 0; j < cols4; j += 4) vst1q_f32(xr + j, vzero);
            for (j = cols4; j < cols; ++j) xr[j] = 0.0f;
            continue;
        }

        uvalid   = (uint32_t)valid;
        uvalid16 = uvalid & ~15u;
        uvalid8  = uvalid & ~7u;
        uvalid4  = uvalid & ~3u;

        /* Pass 1: row maximum. */
        {
            float32x4_t m0 = vdupq_n_f32(-FLT_MAX);
            float32x4_t m1 = vdupq_n_f32(-FLT_MAX);
            float32x4_t m2 = vdupq_n_f32(-FLT_MAX);
            float32x4_t m3 = vdupq_n_f32(-FLT_MAX);
            for (j = 0; j < uvalid16; j += 16) {
                m0 = vmaxq_f32(m0, vld1q_f32(xr + j));
                m1 = vmaxq_f32(m1, vld1q_f32(xr + j +  4));
                m2 = vmaxq_f32(m2, vld1q_f32(xr + j +  8));
                m3 = vmaxq_f32(m3, vld1q_f32(xr + j + 12));
            }
            for (j = uvalid16; j < uvalid4; j += 4) {
                m0 = vmaxq_f32(m0, vld1q_f32(xr + j));
            }
            maxv = eosi_neon_hmax_f32(vmaxq_f32(vmaxq_f32(m0, m1),
                                                vmaxq_f32(m2, m3)));
            for (j = uvalid4; j < uvalid; ++j) {
                if (xr[j] > maxv) maxv = xr[j];
            }
        }

        /* Pass 2: exp(x - max) and accumulate sum (2-way unrolled to stay
         * within the 32 NEON registers without spilling exp constants). */
        {
            float32x4_t vmaxv = vdupq_n_f32(maxv);
            float32x4_t sum0  = vzero;
            float32x4_t sum1  = vzero;
            float tail_sum = 0.0f;
            for (j = 0; j < uvalid8; j += 8) {
                float32x4_t e0 = eosi_neon_exp_f32(vsubq_f32(vld1q_f32(xr + j),     vmaxv));
                float32x4_t e1 = eosi_neon_exp_f32(vsubq_f32(vld1q_f32(xr + j + 4), vmaxv));
                vst1q_f32(xr + j,     e0);
                vst1q_f32(xr + j + 4, e1);
                sum0 = vaddq_f32(sum0, e0);
                sum1 = vaddq_f32(sum1, e1);
            }
            for (j = uvalid8; j < uvalid4; j += 4) {
                float32x4_t e0 = eosi_neon_exp_f32(vsubq_f32(vld1q_f32(xr + j), vmaxv));
                vst1q_f32(xr + j, e0);
                sum0 = vaddq_f32(sum0, e0);
            }
            for (j = uvalid4; j < uvalid; ++j) {
                float e = expf(xr[j] - maxv);
                xr[j] = e;
                tail_sum += e;
            }
            sum = eosi_neon_hsum_f32(vaddq_f32(sum0, sum1)) + tail_sum;
        }

        /* Pass 3: normalize. */
        if (sum > 0.0f) {
            const float inv = 1.0f / sum;
            const float32x4_t vinv = vdupq_n_f32(inv);
            for (j = 0; j < uvalid16; j += 16) {
                vst1q_f32(xr + j,      vmulq_f32(vld1q_f32(xr + j),      vinv));
                vst1q_f32(xr + j +  4, vmulq_f32(vld1q_f32(xr + j +  4), vinv));
                vst1q_f32(xr + j +  8, vmulq_f32(vld1q_f32(xr + j +  8), vinv));
                vst1q_f32(xr + j + 12, vmulq_f32(vld1q_f32(xr + j + 12), vinv));
            }
            for (j = uvalid16; j < uvalid4; j += 4) {
                vst1q_f32(xr + j, vmulq_f32(vld1q_f32(xr + j), vinv));
            }
            for (j = uvalid4; j < uvalid; ++j) {
                xr[j] *= inv;
            }
        }

        /* Pass 4: zero masked tail. */
        j = uvalid;
        while (j + 4 <= cols) {
            vst1q_f32(xr + j, vzero);
            j += 4;
        }
        for (; j < cols; ++j) xr[j] = 0.0f;
    }
    return EOS_OK;
}

/* ------------------------------------------------------------------ */
/* rope: rotary positional embedding, head-invariant cos/sin table    */
/* chunked on the stack + NEON vld2q/vst2q rotation.                  */
/* ------------------------------------------------------------------ */

#define ROPE_CHUNK_PAIRS 64u
#define ROPE_CHUNK_ELEMS (ROPE_CHUNK_PAIRS * 2u)

eos_status_t eosi_neon_rope(float *x, uint32_t n_heads, uint32_t head_dim,
                            uint32_t pos, float base) {
    uint32_t i0;
    double step_d = 0.0;
    int use_recurrence = (base > 0.0f && isfinite(base));

    if (x == NULL) return EOS_E_INVALID_ARG;
    if ((head_dim & 1u) != 0) return EOS_E_INVALID_ARG;
    if (head_dim == 0) return EOS_E_INVALID_ARG;
    if (n_heads == 0) return EOS_OK;

    if (use_recurrence) {
        step_d = pow((double)base, -2.0 / (double)head_dim);
    }

    /* Process head_dim in chunks of up to 64 pairs (128 floats) using
     * 512 bytes of stack for cos/sin, eliminating (n_heads - 1) redundant
     * trig evaluations while keeping per-head loads/stores contiguous. */
    for (i0 = 0; i0 < head_dim; i0 += ROPE_CHUNK_ELEMS) {
        float cos_buf[ROPE_CHUNK_PAIRS];
        float sin_buf[ROPE_CHUNK_PAIRS];
        uint32_t rem = head_dim - i0;
        uint32_t chunk = (rem < ROPE_CHUNK_ELEMS) ? rem : ROPE_CHUNK_ELEMS;
        uint32_t n_pairs = chunk >> 1;
        uint32_t p, h;

        if (use_recurrence) {
            double inv_freq = (i0 == 0)
                ? 1.0
                : pow((double)base, -(double)i0 / (double)head_dim);
            for (p = 0; p < n_pairs; ++p) {
                float theta = (float)((double)pos * inv_freq);
                cos_buf[p] = cosf(theta);
                sin_buf[p] = sinf(theta);
                inv_freq *= step_d;
            }
        } else {
            for (p = 0; p < n_pairs; ++p) {
                uint32_t idx = i0 + (p << 1);
                float exponent = -((float)idx) / (float)head_dim;
                float theta = (float)pos * powf(base, exponent);
                cos_buf[p] = cosf(theta);
                sin_buf[p] = sinf(theta);
            }
        }

        for (h = 0; h < n_heads; ++h) {
            float *xh = x + (size_t)h * head_dim + i0;
            uint32_t pairs4 = n_pairs & ~3u;
            for (p = 0; p < pairs4; p += 4) {
                float32x4x2_t ab = vld2q_f32(xh + (p << 1));
                float32x4_t   vc = vld1q_f32(cos_buf + p);
                float32x4_t   vs = vld1q_f32(sin_buf + p);
                float32x4x2_t out;
                out.val[0] = eosi_neon_fms_f32(vmulq_f32(ab.val[0], vc), ab.val[1], vs);
                out.val[1] = eosi_neon_fma_f32(vmulq_f32(ab.val[0], vs), ab.val[1], vc);
                vst2q_f32(xh + (p << 1), out);
            }
            for (p = pairs4; p < n_pairs; ++p) {
                const float c = cos_buf[p];
                const float s = sin_buf[p];
                const float a = xh[p << 1];
                const float b = xh[(p << 1) + 1u];
                xh[p << 1]      = a * c - b * s;
                xh[(p << 1) + 1u] = a * s + b * c;
            }
        }
    }
    return EOS_OK;
}

/* ------------------------------------------------------------------ */
/* silu: y = x / (1 + exp(-x))                                        */
/* ------------------------------------------------------------------ */

eos_status_t eosi_neon_silu(const float *x, float *y, size_t n) {
    const float32x4_t vone = vdupq_n_f32(1.0f);
    size_t i = 0;

    if (x == NULL || y == NULL) return EOS_E_INVALID_ARG;

    for (; i + 8 <= n; i += 8) {
        float32x4_t x0 = vld1q_f32(x + i);
        float32x4_t x1 = vld1q_f32(x + i + 4);
        float32x4_t d0 = vaddq_f32(vone, eosi_neon_exp_f32(vnegq_f32(x0)));
        float32x4_t d1 = vaddq_f32(vone, eosi_neon_exp_f32(vnegq_f32(x1)));
        vst1q_f32(y + i,     eosi_neon_div_f32(x0, d0));
        vst1q_f32(y + i + 4, eosi_neon_div_f32(x1, d1));
    }
    for (; i + 4 <= n; i += 4) {
        float32x4_t x0 = vld1q_f32(x + i);
        float32x4_t d0 = vaddq_f32(vone, eosi_neon_exp_f32(vnegq_f32(x0)));
        vst1q_f32(y + i, eosi_neon_div_f32(x0, d0));
    }
    for (; i < n; ++i) {
        const float xi = x[i];
        y[i] = xi / (1.0f + expf(-xi));
    }
    return EOS_OK;
}

/* ------------------------------------------------------------------ */
/* gelu: 0.5 * x * (1 + tanh(k_a * (x + k_b * x^3)))                  */
/*     = x / (1 + exp(-2 * k_a * (x + k_b * x^3)))                    */
/* ------------------------------------------------------------------ */

eos_status_t eosi_neon_gelu(const float *x, float *y, size_t n) {
    /* -2 * sqrt(2 / pi) and 0.044715 */
    const float32x4_t v_neg2a = vdupq_n_f32(-1.5957691216057308f);
    const float32x4_t v_b     = vdupq_n_f32(0.044715f);
    const float32x4_t v_one   = vdupq_n_f32(1.0f);
    static const float k_a    = 0.7978845608028654f;
    static const float k_b    = 0.044715f;
    size_t i = 0;

    if (x == NULL || y == NULL) return EOS_E_INVALID_ARG;

    for (; i + 8 <= n; i += 8) {
        float32x4_t x0 = vld1q_f32(x + i);
        float32x4_t x1 = vld1q_f32(x + i + 4);
        float32x4_t p0 = eosi_neon_fma_f32(v_one, v_b, vmulq_f32(x0, x0));
        float32x4_t p1 = eosi_neon_fma_f32(v_one, v_b, vmulq_f32(x1, x1));
        float32x4_t d0 = vaddq_f32(v_one, eosi_neon_exp_f32(vmulq_f32(v_neg2a, vmulq_f32(x0, p0))));
        float32x4_t d1 = vaddq_f32(v_one, eosi_neon_exp_f32(vmulq_f32(v_neg2a, vmulq_f32(x1, p1))));
        vst1q_f32(y + i,     eosi_neon_div_f32(x0, d0));
        vst1q_f32(y + i + 4, eosi_neon_div_f32(x1, d1));
    }
    for (; i + 4 <= n; i += 4) {
        float32x4_t x0   = vld1q_f32(x + i);
        float32x4_t x0_2 = vmulq_f32(x0, x0);
        float32x4_t p0   = eosi_neon_fma_f32(v_one, v_b, x0_2);
        float32x4_t u0   = vmulq_f32(v_neg2a, vmulq_f32(x0, p0));
        float32x4_t d0   = vaddq_f32(v_one, eosi_neon_exp_f32(u0));
        vst1q_f32(y + i, eosi_neon_div_f32(x0, d0));
    }
    for (; i < n; ++i) {
        const float xi = x[i];
        const float t  = k_a * (xi + k_b * xi * xi * xi);
        y[i] = 0.5f * xi * (1.0f + tanhf(t));
    }
    return EOS_OK;
}

#endif /* EOSLLM_HAVE_KERNEL_NEON */
