/*
 * tests/unit/test_runner.c — Phase-0/1/2 host smoke + oracle tests.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eosllm/eosllm.h"
#include "eosllm/backend.h"
#include "eosllm/quant.h"
#include "eosllm/os.h"

/* Internal headers reachable via -Isrc. */
#include "kernels/scalar/scalar.h"
#include "util/f16.h"
#include "util/sha256.h"
#include "core/internal.h"
#include "core/model_internal.h"
#include "format/eosm/eosm_internal.h"
#if EOSLLM_HAVE_KERNEL_AVX2
#include "kernels/avx2/avx2_internal.h"
#endif
#if EOSLLM_HAVE_KERNEL_NEON
#include "kernels/neon/neon_internal.h"
#endif

static int g_failed = 0;
static int g_total  = 0;

#define CHECK(cond, msg) do {                                           \
    g_total++;                                                          \
    if (!(cond)) {                                                      \
        fprintf(stderr, "FAIL  %s:%d  %s — %s\n",                       \
                __FILE__, __LINE__, msg, #cond);                        \
        g_failed++;                                                     \
    } else {                                                            \
        fprintf(stdout, "ok    %s\n", msg);                             \
    }                                                                   \
} while (0)

#define CHECK_OK(call, msg) do {                                        \
    eos_status_t _s = (call);                                           \
    g_total++;                                                          \
    if (_s != EOS_OK) {                                                 \
        fprintf(stderr, "FAIL  %s:%d  %s — %s (%s)\n",                  \
                __FILE__, __LINE__, msg, #call, eos_status_str(_s));    \
        g_failed++;                                                     \
    } else {                                                            \
        fprintf(stdout, "ok    %s\n", msg);                             \
    }                                                                   \
} while (0)

static int approx_eq(float a, float b, float tol) {
    float d = a - b;
    if (d < 0.0f) d = -d;
    return d <= tol;
}

/* ------------------------------------------------------------------ */

static void test_version_and_caps(void) {
    eos_caps_t caps;
    int v = eos_abi_version();
    const char *vs = eos_version_string();
    CHECK(v == EOSLLM_ABI_VERSION,           "abi_version matches header");
    CHECK(vs != NULL && vs[0] != '\0',       "version_string non-empty");
    CHECK_OK(eos_caps(&caps),                "eos_caps returns OK");
#if EOSLLM_HAVE_POSIX
    CHECK(caps.have_posix    == 1,           "posix is compiled in");
#else
    /* Windows / WASM / Zephyr / FreeRTOS / baremetal builds: POSIX
     * shim is intentionally absent. The win32/etc. equivalents take
     * over via init_defaults. */
    CHECK(caps.have_posix    == 0,           "posix is NOT compiled in (alt OS shim active)");
#endif
    CHECK(caps.have_k_scalar == 1,           "scalar kernels are compiled in");
    CHECK(caps.have_threads  == 0,           "threads default to OFF");
    CHECK(caps.have_q_q8_0   == 1,           "q8_0 quant is compiled in");
    CHECK(caps.have_q_q4_k   == 1,           "q4_k quant is compiled in");
    CHECK(caps.have_q_q1_58  == 1,           "q1_58 quant is compiled in");
    CHECK(caps.have_f_gguf   == 1,           "gguf format reader compiled in");
#if EOSLLM_HAVE_FORMAT_EOSM
    CHECK(caps.have_f_eosm       == 1,       "eosm format compiled in");
    CHECK(caps.eosm_max_version  == 1,       "eosm_max_version is 1 when eosm compiled in");
#else
    CHECK(caps.have_f_eosm       == 0,       "eosm format NOT compiled in");
    CHECK(caps.eosm_max_version  == 0,       "eosm_max_version is 0 when eosm excluded");
#endif
    CHECK(caps.have_t_bpe    == 1,           "bpe tokenizer compiled in");
    CHECK(caps.have_m_text   == 1,           "text modality compiled in");
    CHECK(caps.have_s_greedy == 1,           "greedy scheduler compiled in");

    /* AR contract: runtime_bits must agree with eos_backend_available
     * for every covered backend. The compile-time bit is necessary
     * (can't be runtime-on if it's not compiled), and runtime-on
     * implies compile-time-on. */
    {
        int rt_avx2   = (caps.runtime_bits & EOS_CAPS_RT_AVX2)   != 0;
        int rt_avx512 = (caps.runtime_bits & EOS_CAPS_RT_AVX512) != 0;
        int rt_neon   = (caps.runtime_bits & EOS_CAPS_RT_NEON)   != 0;
        CHECK(rt_avx2   == eos_backend_available("x86_avx2"),
              "runtime_bits.AVX2 matches eos_backend_available");
        CHECK(rt_avx512 == eos_backend_available("x86_avx512"),
              "runtime_bits.AVX512 matches eos_backend_available");
        CHECK(rt_neon   == eos_backend_available("arm_neon"),
              "runtime_bits.NEON matches eos_backend_available");
        if (rt_avx2)   CHECK(caps.have_k_avx2   == 1, "rt_avx2   implies have_k_avx2");
        if (rt_avx512) CHECK(caps.have_k_avx512 == 1, "rt_avx512 implies have_k_avx512");
        if (rt_neon)   CHECK(caps.have_k_neon   == 1, "rt_neon   implies have_k_neon");
    }

    /* BE contract: eos_caps and eos_init_defaults each clear the
     * thread-local last_error slot at entry, so EOS_OK leaves it NULL
     * regardless of any earlier failure. */
    eosi_set_error("sentinel: should be cleared by eos_caps");
    CHECK(eos_caps(&caps) == EOS_OK, "eos_caps OK after sentinel");
    CHECK(eos_last_error() == NULL,
          "eos_last_error cleared by successful eos_caps");
    eosi_set_error("sentinel: should be cleared by eos_init_defaults");
    CHECK(eos_init_defaults() == EOS_OK, "eos_init_defaults OK after sentinel");
    CHECK(eos_last_error() == NULL,
          "eos_last_error cleared by successful eos_init_defaults");
}

static void test_init_defaults(void) {
    eosi_registry_t *r = eosi_registry();
    size_t n_b, n_q, n_m, n_t, n_s, n_f;
    CHECK_OK(eos_init_defaults(), "eos_init_defaults registers everything");
    /* Snapshot table sizes after first init. */
    n_b = r->n_backends;
    n_q = r->n_quants;
    n_m = r->n_modalities;
    n_t = r->n_tokenizers;
    n_s = r->n_schedulers;
    n_f = r->n_formats;
    CHECK_OK(eos_init_defaults(), "eos_init_defaults is idempotent");
    /* Second call must not push duplicates. */
    CHECK(r->n_backends   == n_b, "init_defaults idempotent: n_backends unchanged");
    CHECK(r->n_quants     == n_q, "init_defaults idempotent: n_quants unchanged");
    CHECK(r->n_modalities == n_m, "init_defaults idempotent: n_modalities unchanged");
    CHECK(r->n_tokenizers == n_t, "init_defaults idempotent: n_tokenizers unchanged");
    CHECK(r->n_schedulers == n_s, "init_defaults idempotent: n_schedulers unchanged");
    CHECK(r->n_formats    == n_f, "init_defaults idempotent: n_formats unchanged");
}

static void test_status_strings(void) {
    CHECK(strcmp(eos_status_str(EOS_OK), "OK") == 0, "status OK");
    CHECK(eos_status_str(EOS_E_DEADLINE) != NULL,    "status deadline non-null");
    CHECK(eos_status_str((eos_status_t)999) != NULL, "status unknown non-null");
}

static void test_session_lifecycle(void) {
    eos_session_t       *s = NULL;
    eos_session_params_t params;
    memset(&params, 0, sizeof(params));
    params.max_context = 128;
    CHECK_OK(eos_session_open(NULL, &params, &s), "open with no model OK");
    CHECK(s != NULL,                              "session pointer non-null");
    CHECK_OK(eos_session_set_deadline(s, 1000000),"set deadline OK");
    CHECK_OK(eos_session_set_deadline(s, 0),      "clear deadline OK");
    eos_session_close(s);
    eos_session_close(NULL);
    CHECK(1, "close is idempotent on NULL");
}

static void test_matmul_f32(void) {
    static const float a[6] = { 1, 2, 3, 4, 5, 6 };
    static const float b[6] = { 1, 0, 0, 0, 1, 0 };
    float c[4];
    CHECK_OK(eosi_scalar_matmul_f32(a, b, c, 2, 2, 3), "matmul_f32 returns OK");
    CHECK(approx_eq(c[0], 1.0f, 1e-6f), "C[0,0] = 1");
    CHECK(approx_eq(c[1], 2.0f, 1e-6f), "C[0,1] = 2");
    CHECK(approx_eq(c[2], 4.0f, 1e-6f), "C[1,0] = 4");
    CHECK(approx_eq(c[3], 5.0f, 1e-6f), "C[1,1] = 5");
}

static void test_f16_roundtrip(void) {
    /* Selected exact-in-f16 values. */
    static const float vs[] = { 0.0f, 1.0f, -1.0f, 0.5f, 65504.0f, -65504.0f };
    unsigned i;
    for (i = 0; i < sizeof(vs)/sizeof(vs[0]); ++i) {
        float r = eosi_f16_to_f32(eosi_f32_to_f16(vs[i]));
        CHECK(approx_eq(r, vs[i], 1e-3f), "f16 roundtrip exact-representable");
    }
}

static void test_f16_round_half_even(void) {
    /* A float exactly halfway between two binary16 values rounds to the one
     * with an even mantissa (IEEE 754 round-to-nearest-even). Bits given so
     * the inputs are exact. */
    static const struct { uint32_t f; eosi_f16_t h; } cases[] = {
        { 0x3F801000u, 0x3C00u },  /* 1 + 2^-11: tie -> 1.0 (even)        */
        { 0x3F803000u, 0x3C02u },  /* 1 + 3*2^-11: tie -> 1 + 2^-9 (even) */
        { 0x3F801001u, 0x3C01u },  /* just above the tie -> up            */
        { 0x3F800FFFu, 0x3C00u },  /* just below the tie -> down          */
        { 0xBF801000u, 0xBC00u },  /* -(1 + 2^-11) -> -1.0                */
        { 0x477FEFFFu, 0x7BFFu },  /* just below 65520 -> 65504 (max)     */
        { 0x477FF000u, 0x7C00u },  /* 65520: tie, odd 65504 -> infinity   */
        { 0x33000000u, 0x0000u },  /* 2^-25: subnormal tie -> 0 (even)    */
        { 0x33C00000u, 0x0002u },  /* 3*2^-25: tie -> 2*2^-24 (even)      */
        { 0x33A00000u, 0x0001u },  /* 2.5*2^-25: below the tie -> 2^-24   */
        { 0x387FE000u, 0x0400u },  /* 2^-14 - 2^-25: tie, odd -> 2^-14    */
    };
    unsigned i;
    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        float f;
        memcpy(&f, &cases[i].f, sizeof(f));
        CHECK(eosi_f32_to_f16(f) == cases[i].h,
              "f32 -> f16 rounds a tie to the even value");
    }
}

static void test_f16_subnormal(void) {
    /* binary16 subnormals are mant * 2^-24 (largest: 1023 * 2^-24).
     * Real F16 weights and q8_0 / q4_k block scales land here. */
    static const struct { eosi_f16_t h; float v; } cases[] = {
        { 0x0001u,  5.9604644775390625e-08f },   /* 2^-24, smallest   */
        { 0x0200u,  3.0517578125e-05f },          /* 2^-15             */
        { 0x03FFu,  6.0975551605224609e-05f },    /* 1023 * 2^-24      */
        { 0x8001u, -5.9604644775390625e-08f },    /* -2^-24            */
        { 0x0400u,  6.103515625e-05f },           /* 2^-14, min normal */
    };
    unsigned i;
    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        const float r = eosi_f16_to_f32(cases[i].h);
        CHECK(r == cases[i].v, "f16 subnormal decodes to mant * 2^-24");
        CHECK(eosi_f32_to_f16(cases[i].v) == cases[i].h,
              "f16 subnormal encodes back to the same bits");
    }
}

static void test_matmul_q8_oracle_gguf(void) {
    /* GGUF q8_0 layout: f16 scale + 32 int8, 34 bytes. */
    enum { K = 32 };
    typedef struct { eosi_f16_t scale; int8_t w[32]; } block_t;
    block_t b_q;
    float   b_f[K], a[K], cq[1], cf[1];
    int i;
    for (i = 0; i < K; ++i) {
        a[i]     = 0.25f * (float)i - 1.0f;
        b_q.w[i] = (int8_t)(i - 16);
    }
    {
        float scale = 0.0125f;
        b_q.scale = eosi_f32_to_f16(scale);
        scale = eosi_f16_to_f32(b_q.scale);     /* round-trip */
        for (i = 0; i < K; ++i) b_f[i] = (float)b_q.w[i] * scale;
    }
    CHECK_OK(eosi_scalar_matmul_q8_0(a, &b_q, cq, 1, 1, K), "matmul_q8_0 OK");
    CHECK_OK(eosi_scalar_matmul_f32(a, b_f, cf, 1, 1, K),   "matmul_f32 oracle OK");
    CHECK(approx_eq(cq[0], cf[0], 1e-4f), "q8_0 == f32 oracle");
}

static void test_matmul_q4_k_oracle(void) {
    /* Build a q4_k super-block with all sub-block scales = 1, mins = 0,
     * and qs values 0..15 cycled. Compare against an f32 dequantized
     * reference. */
    enum { K = 256 };
    uint8_t  block[144];
    float    a[K], b_f[K], cq[1], cf[1];
    int i;
    eosi_f16_t d_h    = eosi_f32_to_f16(1.0f);
    eosi_f16_t dmin_h = eosi_f32_to_f16(0.0f);

    memset(block, 0, sizeof(block));
    memcpy(block,     &d_h,    2);
    memcpy(block + 2, &dmin_h, 2);
    /* scales[12] all zero ⇒ sc=0 for sub-blocks 0..3 and m=0; sub-blocks
     * 4..7 also have sc=0. Result: all weights are 0 ⇒ cq == 0.
     * That tests the path; for a non-trivial check, set sub-block 0
     * scale to 1: scales[0] |= 1. */
    block[4] = 1;     /* sub-block 0 scale = 1 */
    /* qs: alternate low/high nibbles so sub-block 0 gets low nibbles 0..15 cycled,
     * sub-block 1 gets high nibbles. */
    for (i = 0; i < 32; ++i) block[16 + i] = (uint8_t)((i & 0x0F) | ((i & 0x0F) << 4));

    for (i = 0; i < K; ++i) a[i] = 1.0f;       /* simple input */

    /* Build the f32 reference. d=1, sc_lo=1, m_lo=0 ⇒ y = q&0xF.
     * Sub-block 0 covers indices 0..31, low nibbles. */
    for (i = 0; i < 32; ++i) b_f[i] = (float)(block[16 + i] & 0x0F);
    /* All other sub-blocks have scale=0 ⇒ contribute 0. */
    for (i = 32; i < K; ++i) b_f[i] = 0.0f;

    CHECK_OK(eosi_scalar_matmul_q4_k(a, block, cq, 1, 1, K), "matmul_q4_k OK");
    CHECK_OK(eosi_scalar_matmul_f32 (a, b_f,   cf, 1, 1, K), "matmul_f32 ref OK");
    CHECK(approx_eq(cq[0], cf[0], 1e-3f), "q4_k == f32 reference");
}

static void test_q8_0_dequant_quant_roundtrip(void) {
    static const float src[32] = {
        -1.0f, -0.9f, -0.8f, -0.7f, -0.6f, -0.5f, -0.4f, -0.3f,
        -0.2f, -0.1f, 0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f,
        0.6f, 0.7f, 0.8f, 0.9f, 1.0f, 0.5f, 0.25f, 0.125f,
        -0.125f, -0.25f, -0.5f, -1.0f, 0.0f, 0.5f, -0.5f, 0.0f
    };
    uint8_t blk[34];
    float   out[32];
    int i;
    const eos_quant_vt_t *vt = eos_quant_find("q8_0");
    CHECK(vt != NULL, "q8_0 quant scheme registered");
    if (vt == NULL) return;
    CHECK_OK(vt->quantize(src,   blk, 32), "q8_0 quantize OK");
    CHECK_OK(vt->dequantize(blk, out, 32), "q8_0 dequantize OK");
    for (i = 0; i < 32; ++i) {
        if (!approx_eq(out[i], src[i], 0.02f)) {
            fprintf(stderr, "q8_0 roundtrip[%d]: src=%g out=%g\n",
                    i, src[i], out[i]);
        }
    }
    /* Loose tolerance: 8-bit has ~1/127 quantization error per-value times scale. */
    CHECK(approx_eq(out[0], src[0], 0.02f), "q8_0 roundtrip first elem within tol");
    CHECK(approx_eq(out[31], src[31], 0.02f), "q8_0 roundtrip last elem within tol");
}

static void test_q1_58_roundtrip(void) {
    /* BitNet 1.58 absmean quant: scale = mean(|w|), threshold = 0.5*scale,
     * q = sign(w) if |w| > threshold else 0. Reconstruction is in
     * {-scale, 0, +scale}, so a value already in {-s,0,+s} must come
     * back to itself (within f16 scale-rounding) when |s| clears the
     * threshold. Here src is in {-0.5, 0, +0.5}: mean(|w|) = 1/3, so
     * threshold = 1/6, and the non-zero inputs (0.5 > 1/6) survive. */
    float src[160], out[160];
    uint8_t blk[36];
    int i;
    int n_nonzero = 0, n_recovered = 0;
    const eos_quant_vt_t *vt = eos_quant_find("q1_58");
    CHECK(vt != NULL, "q1_58 quant scheme registered");
    if (vt == NULL) return;
    for (i = 0; i < 160; ++i) {
        int t = (i % 3) - 1;        /* ..., -1, 0, +1, ... */
        src[i] = (float)t * 0.5f;
    }
    CHECK_OK(vt->quantize  (src, blk, 160), "q1_58 quantize OK");
    CHECK_OK(vt->dequantize(blk, out, 160), "q1_58 dequantize OK");

    /* Every reconstructed value is 0 or shares the sign of its input,
     * and |out| is either ~0 or ~scale (ternary). scale ≈ 1/3.
     * Aggregate into flags so the log stays one line per property. */
    {
        int all_ternary = 1, zero_stays_zero = 1;
        for (i = 0; i < 160; ++i) {
            float a = out[i] < 0.0f ? -out[i] : out[i];
            int zero_ish = (a < 1e-2f);
            int scale_ish = approx_eq(a, 1.0f / 3.0f, 0.05f);
            if (!(zero_ish || scale_ish)) all_ternary = 0;
            if (src[i] == 0.0f) {
                if (!zero_ish) zero_stays_zero = 0;
            } else {
                n_nonzero++;
                if (!zero_ish && ((src[i] < 0.0f) == (out[i] < 0.0f))) n_recovered++;
            }
        }
        CHECK(all_ternary, "q1_58 roundtrip: every output is 0 or ±scale (ternary)");
        CHECK(zero_stays_zero, "q1_58 roundtrip: zero inputs stay zero");
        CHECK(n_recovered == n_nonzero, "q1_58 roundtrip: all non-zeros keep their sign");
    }
}

static void test_q1_58_known_vector(void) {
    /* Fixed input -> known packed bytes -> known dequantized output.
     * All 160 inputs = 1.0  =>  mean(|w|) = 1.0 => scale = 1.0,
     * threshold = 0.5, every weight > threshold => trit = +1 (digit 2).
     * encode_byte of five +1's: base-3 all-2 = 2*(1+3+9+27+81) = 242.
     * So qs[0..31] == 242, n_zeros == 0, scale == f16(1.0),
     * and every dequantized value == +1 * 1.0 == 1.0. */
    float src[160], out[160];
    uint8_t blk[36];
    uint16_t n_zeros;
    eosi_f16_t scale_h;
    int i;
    const eos_quant_vt_t *vt = eos_quant_find("q1_58");
    CHECK(vt != NULL, "q1_58 vt available for known-vector test");
    if (vt == NULL) return;

    for (i = 0; i < 160; ++i) src[i] = 1.0f;
    memset(blk, 0xAB, sizeof(blk));     /* poison to catch short writes */
    CHECK_OK(vt->quantize(src, blk, 160), "q1_58 known-vector quantize OK");

    memcpy(&scale_h, blk, 2);
    memcpy(&n_zeros, blk + 2, 2);
    CHECK(approx_eq(eosi_f16_to_f32(scale_h), 1.0f, 1e-3f),
          "q1_58 known-vector: block scale == 1.0");
    CHECK(n_zeros == 0, "q1_58 known-vector: n_zeros == 0 (no sub-threshold weights)");
    /* Each qs byte packs five +1 trits: base-3 all-2 = 242. Check all 32
     * with one assertion so the log stays short. */
    {
        int all_242 = 1;
        for (i = 0; i < 32; ++i) if (blk[4 + i] != 242) all_242 = 0;
        CHECK(all_242, "q1_58 known-vector: all 32 qs bytes == 242 (five +1 trits)");
    }

    CHECK_OK(vt->dequantize(blk, out, 160), "q1_58 known-vector dequantize OK");
    {
        int all_one = 1;
        for (i = 0; i < 160; ++i) if (!approx_eq(out[i], 1.0f, 1e-3f)) all_one = 0;
        CHECK(all_one, "q1_58 known-vector: every dequantized value == 1.0");
    }
}

static void test_matmul_q1_58_oracle(void) {
    /* Build one q1_58 block (160 elements) directly, then compare the
     * ternary matmul against matmul_f32 over the exact dequantized
     * weights. All weights = +1*scale via qs byte 242; scale = 0.5. */
    enum { K = 160 };
    uint8_t    block[36];
    float      a[K], b_f[K], cq[1], cf[1];
    eosi_f16_t scale_h = eosi_f32_to_f16(0.5f);
    float      scale   = eosi_f16_to_f32(scale_h);
    uint16_t   n_zeros = 0;
    int i;

    memset(block, 0, sizeof(block));
    memcpy(block, &scale_h, 2);
    memcpy(block + 2, &n_zeros, 2);
    for (i = 0; i < 32; ++i) block[4 + i] = 242;   /* five +1 trits each */

    for (i = 0; i < K; ++i) {
        a[i]   = 0.1f * (float)i - 8.0f;           /* varied, deterministic */
        b_f[i] = 1.0f * scale;                     /* every weight = +scale */
    }

    CHECK_OK(eosi_scalar_matmul_q1_58(a, block, cq, 1, 1, K), "matmul_q1_58 OK");
    CHECK_OK(eosi_scalar_matmul_f32  (a, b_f,   cf, 1, 1, K), "matmul_f32 ref OK");
    CHECK(approx_eq(cq[0], cf[0], 1e-3f), "q1_58 matmul == f32 reference");
}

static void test_matmul_q1_58_invalid_args(void) {
    /* TESTING.md requires the failure cases, not only the happy path.
     * The kernel rejects NULL arguments and any K that is not a whole
     * number of 160-element blocks. */
    enum { K = 160 };
    uint8_t block[36];
    float   a[K], c[1];
    int     i;

    memset(block, 0, sizeof(block));
    for (i = 0; i < K; ++i) a[i] = 1.0f;

    CHECK(eosi_scalar_matmul_q1_58(NULL, block, c, 1, 1, K)
              == EOS_E_INVALID_ARG,
          "matmul_q1_58 rejects NULL a");
    CHECK(eosi_scalar_matmul_q1_58(a, NULL, c, 1, 1, K)
              == EOS_E_INVALID_ARG,
          "matmul_q1_58 rejects NULL b_q");
    CHECK(eosi_scalar_matmul_q1_58(a, block, NULL, 1, 1, K)
              == EOS_E_INVALID_ARG,
          "matmul_q1_58 rejects NULL c");
    CHECK(eosi_scalar_matmul_q1_58(a, block, c, 1, 1, K - 1)
              == EOS_E_INVALID_ARG,
          "matmul_q1_58 rejects K not a multiple of 160 (159)");
    CHECK(eosi_scalar_matmul_q1_58(a, block, c, 1, 1, K + 1)
              == EOS_E_INVALID_ARG,
          "matmul_q1_58 rejects K not a multiple of 160 (161)");
    CHECK(eosi_scalar_matmul_q1_58(a, block, c, 1, 1, 0)
              == EOS_OK,
          "matmul_q1_58 accepts K == 0 (zero blocks, no trailing partial)");
}

/* Returns the registered backend named `want`, or NULL. */
static const eos_backend_vt_t *find_backend(const char *want) {
    eosi_registry_t *r = eosi_registry();
    size_t i;
    for (i = 0; i < r->n_backends; ++i) {
        if (r->backends[i] != NULL && r->backends[i]->name != NULL
            && strcmp(r->backends[i]->name, want) == 0) {
            return r->backends[i];
        }
    }
    return NULL;
}

/*
 * The direct-call tests above would still pass if the EOS_DT_Q1_58 arm
 * were deleted from a matmul_q dispatcher, because they never go through
 * one. Drive the dispatch layer itself and compare against the direct
 * kernel. n = 2 with opposite weight rows, so row indexing is checked
 * too: a dispatcher that ignored `n` would return c[0] == c[1].
 */
static void test_matmul_q1_58_dispatch(void) {
    enum { K = 160, N = 2 };
    uint8_t    blocks[N * 36];
    float      a[K], c_disp[N], c_direct[N];
    eosi_f16_t scale_h = eosi_f32_to_f16(0.5f);
    uint16_t   n_zeros = 0;
    int i;
    const char *names[3];
    int n_names = 0;
    int bi;

    memset(blocks, 0, sizeof(blocks));
    /* row 0: qs byte 242 == five +1 trits.  row 1: qs byte 0 == five -1. */
    memcpy(blocks + 0, &scale_h, 2);
    memcpy(blocks + 2, &n_zeros, 2);
    for (i = 0; i < 32; ++i) blocks[4 + i] = 242;
    memcpy(blocks + 36 + 0, &scale_h, 2);
    memcpy(blocks + 36 + 2, &n_zeros, 2);
    for (i = 0; i < 32; ++i) blocks[36 + 4 + i] = 0;

    for (i = 0; i < K; ++i) a[i] = 0.1f * (float)i - 8.0f;

    CHECK_OK(eosi_scalar_matmul_q1_58(a, blocks, c_direct, 1, N, K),
             "q1_58 direct call OK (n=2)");
    CHECK(!approx_eq(c_direct[0], c_direct[1], 1e-6f),
          "q1_58 n=2 rows differ, so row indexing is actually exercised");

    names[n_names++] = "scalar";
#if EOSLLM_HAVE_KERNEL_AVX2
    if (eos_backend_available("x86_avx2")) names[n_names++] = "x86_avx2";
#endif
#if EOSLLM_HAVE_KERNEL_NEON
    if (eos_backend_available("arm_neon")) names[n_names++] = "arm_neon";
#endif

    for (bi = 0; bi < n_names; ++bi) {
        const eos_backend_vt_t *vt = find_backend(names[bi]);
        eos_status_t s_disp;
        char msg[160];

        sprintf(msg, "backend %s is registered", names[bi]);
        CHECK(vt != NULL, msg);
        if (vt == NULL) continue;

        sprintf(msg, "backend %s exposes matmul_q", names[bi]);
        CHECK(vt->ops.matmul_q != NULL, msg);
        if (vt->ops.matmul_q == NULL) continue;

        c_disp[0] = c_disp[1] = 0.0f;
        s_disp = vt->ops.matmul_q(a, blocks, EOS_DT_Q1_58, c_disp, 1, N, K);

        sprintf(msg, "%s matmul_q dispatch accepts EOS_DT_Q1_58", names[bi]);
        CHECK(s_disp == EOS_OK, msg);

        sprintf(msg, "%s matmul_q q1_58 matches the direct kernel (both rows)",
                names[bi]);
        /* SIMD backends accumulate across parallel vector lanes rather than
         * strictly left-to-right, so the -8.0..+7.9 cancelling sum differs
         * from scalar by ~1e-6 (5 ULPs); match the 1e-4 SIMD parity bound. */
        CHECK(approx_eq(c_disp[0], c_direct[0], 1e-4f)
              && approx_eq(c_disp[1], c_direct[1], 1e-4f), msg);

        sprintf(msg, "%s matmul_q q1_58 rejects invalid K like the direct call",
                names[bi]);
        CHECK(vt->ops.matmul_q(a, blocks, EOS_DT_Q1_58, c_disp, 1, N, K - 1)
                  == eosi_scalar_matmul_q1_58(a, blocks, c_disp, 1, N, K - 1),
              msg);
    }
}

static void test_rmsnorm_softmax(void) {
    static const float x1[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float y1[4]; float s2[4] = { 0,1,2,3 }; float sum = 0; int i;
    CHECK_OK(eosi_scalar_rmsnorm(x1, NULL, 1e-6f, y1, 1, 4), "rmsnorm OK");
    CHECK(approx_eq(y1[0], 1.0f, 1e-3f), "rmsnorm preserves all-ones");
    CHECK_OK(eosi_scalar_softmax(s2, 1, 4, NULL), "softmax OK");
    for (i = 0; i < 4; ++i) sum += s2[i];
    CHECK(approx_eq(sum, 1.0f, 1e-5f), "softmax row sums to 1");
}

static void test_silu_gelu_rope(void) {
    static const float x[3] = { 0.0f, 1.0f, -1.0f };
    float ys[3], yg[3], r[4] = { 0.6f, 0.8f, -0.3f, 0.4f };
    float before[2] = { r[0]*r[0]+r[1]*r[1], r[2]*r[2]+r[3]*r[3] };
    float after[2];
    CHECK_OK(eosi_scalar_silu(x, ys, 3), "silu OK");
    CHECK_OK(eosi_scalar_gelu(x, yg, 3), "gelu OK");
    CHECK(approx_eq(ys[0], 0.0f, 1e-6f), "silu(0) = 0");
    CHECK(approx_eq(yg[0], 0.0f, 1e-6f), "gelu(0) = 0");
    CHECK_OK(eosi_scalar_rope(r, 1, 4, 5, 10000.0f), "rope OK");
    after[0] = r[0]*r[0] + r[1]*r[1];
    after[1] = r[2]*r[2] + r[3]*r[3];
    CHECK(approx_eq(before[0], after[0], 1e-5f), "rope preserves pair-0 magnitude");
    CHECK(approx_eq(before[1], after[1], 1e-5f), "rope preserves pair-1 magnitude");
}

static void test_model_open_no_file(void) {
    eos_model_t *m = NULL;
    eos_status_t s;
    const char *e;
    /* Clear any prior context. */
    eosi_set_error(NULL);
    s = eos_model_open("does_not_exist.gguf", &m);
    CHECK(s != EOS_OK, "eos_model_open fails on missing path");
    CHECK(m == NULL,   "eos_model_open writes NULL on failure");
    e = eos_last_error();
    CHECK(e != NULL && strstr(e, "os.file_open") != NULL,
          "eos_last_error reports os.file_open failure on missing path");
}

/* ------------------------------------------------------------------ */
/* BPE tokenizer: synthetic in-memory model + roundtrip checks         */
/* ------------------------------------------------------------------ */

/*
 * The mock model exposes only the metadata keys bpe.c queries. Vocab
 * layout:
 *   ids 0..255   = byte tokens "<0xNN>" EXCEPT 'a','b','c' which use
 *                  the single-char form (matching real GGUF byte-level
 *                  BPE conventions where printable bytes carry the
 *                  literal char and merges concatenate those literals).
 *   id  256      = "ab"
 *   id  257      = "abc"
 *   id  258      = "<|EOS|>" (control / eos)
 * Merges:
 *   rank 0       = "a b"     -> "ab"
 *   rank 1       = "ab c"    -> "abc"
 */
#define MOCK_VOCAB_N   259
#define MOCK_MERGE_N     2

static char    g_byte_str[256][8];          /* "<0xNN>\0" each */
static const char *g_vocab[MOCK_VOCAB_N];
static uint32_t    g_token_type[MOCK_VOCAB_N];
static const char *g_merges[MOCK_MERGE_N];
static int         g_mock_inited = 0;

static void mock_init(void) {
    int i;
    if (g_mock_inited) return;
    for (i = 0; i < 256; ++i) {
        const char hex[] = "0123456789ABCDEF";
        g_byte_str[i][0] = '<';
        g_byte_str[i][1] = '0';
        g_byte_str[i][2] = 'x';
        g_byte_str[i][3] = hex[(i >> 4) & 0x0F];
        g_byte_str[i][4] = hex[i & 0x0F];
        g_byte_str[i][5] = '>';
        g_byte_str[i][6] = '\0';
        g_vocab[i] = g_byte_str[i];
        g_token_type[i] = 1;     /* NORMAL */
    }
    /* Override 'a','b','c' with single-char strings so the merge
     * "a b" -> "ab" produces a string that exists in the vocab. */
    g_vocab[0x61] = "a";
    g_vocab[0x62] = "b";
    g_vocab[0x63] = "c";
    g_vocab[256] = "ab";        g_token_type[256] = 1;
    g_vocab[257] = "abc";       g_token_type[257] = 1;
    g_vocab[258] = "<|EOS|>";   g_token_type[258] = 3;  /* CONTROL */
    g_merges[0] = "a b";
    g_merges[1] = "ab c";
    g_mock_inited = 1;
}

static eos_status_t mock_meta_arr_str(const void *impl, const char *key,
                                      const char **out, size_t *io_n) {
    (void)impl;
    if (strcmp(key, "tokenizer.ggml.tokens") == 0) {
        size_t i;
        if (out != NULL) {
            size_t cap = (*io_n < MOCK_VOCAB_N) ? *io_n : MOCK_VOCAB_N;
            for (i = 0; i < cap; ++i) out[i] = g_vocab[i];
        }
        *io_n = MOCK_VOCAB_N;
        return EOS_OK;
    }
    if (strcmp(key, "tokenizer.ggml.merges") == 0) {
        size_t i;
        if (out != NULL) {
            size_t cap = (*io_n < MOCK_MERGE_N) ? *io_n : MOCK_MERGE_N;
            for (i = 0; i < cap; ++i) out[i] = g_merges[i];
        }
        *io_n = MOCK_MERGE_N;
        return EOS_OK;
    }
    return EOS_E_NOT_FOUND;
}

static eos_status_t mock_meta_arr_u32(const void *impl, const char *key,
                                      uint32_t *out, size_t *io_n) {
    (void)impl;
    if (strcmp(key, "tokenizer.ggml.token_type") == 0) {
        size_t i;
        if (out != NULL) {
            size_t cap = (*io_n < MOCK_VOCAB_N) ? *io_n : MOCK_VOCAB_N;
            for (i = 0; i < cap; ++i) out[i] = g_token_type[i];
        }
        *io_n = MOCK_VOCAB_N;
        return EOS_OK;
    }
    return EOS_E_NOT_FOUND;
}

static eos_status_t mock_meta_u64(const void *impl, const char *key,
                                  uint64_t *out) {
    (void)impl;
    if (strcmp(key, "tokenizer.ggml.eos_token_id") == 0) { *out = 258; return EOS_OK; }
    /* No bos provided. */
    return EOS_E_NOT_FOUND;
}

static const char *mock_meta_str(const void *impl, const char *key) {
    (void)impl; (void)key;
    return NULL;       /* tokenizer.ggml.pre absent; expect default behavior */
}

static size_t mock_num_tensors(const void *impl) { (void)impl; return 0; }
static const eos_tensor_t *mock_tensor(const void *impl, size_t i) {
    (void)impl; (void)i; return NULL;
}
static const eos_tensor_t *mock_tensor_by_name(const void *impl, const char *n) {
    (void)impl; (void)n; return NULL;
}
static eos_status_t mock_meta_f32(const void *impl, const char *k, float *o) {
    (void)impl; (void)k; (void)o; return EOS_E_NOT_FOUND;
}
static void mock_close(void *impl) { (void)impl; }

static const eosi_model_ops_t k_mock_ops = {
    mock_close, mock_num_tensors, mock_tensor, mock_tensor_by_name,
    mock_meta_str, mock_meta_u64, mock_meta_f32,
    mock_meta_arr_str, mock_meta_arr_u32
};

static const eos_tokenizer_vt_t *find_bpe_vt(void) {
    eosi_registry_t *r = eosi_registry();
    size_t i;
    for (i = 0; i < r->n_tokenizers; ++i) {
        if (strcmp(r->tokenizers[i]->name, "bpe") == 0) return r->tokenizers[i];
    }
    return NULL;
}

static void test_bpe_synthetic(void) {
    const eos_tokenizer_vt_t *vt;
    eos_model_t  model;
    void        *state = NULL;
    uint32_t     ids[64];
    char         buf[64];
    size_t       n;
    eos_status_t s;
    const uint32_t ID_AB = 256, ID_ABC = 257, ID_EOS = 258;

    mock_init();
    model.ops  = &k_mock_ops;
    model.impl = NULL;

    vt = find_bpe_vt();
    CHECK(vt != NULL, "bpe tokenizer vt registered");
    if (vt == NULL) return;

    s = vt->open(&model, 0, &state);
    CHECK(s == EOS_OK, "bpe open succeeds on mock model");
    if (s != EOS_OK) return;

    /* 1. Single byte 'a' -> [byte_id('a')] = [0x61] */
    n = sizeof(ids) / sizeof(ids[0]);
    s = vt->encode(state, "a", 1, ids, &n);
    CHECK(s == EOS_OK && n == 1 && ids[0] == 0x61, "bpe encode 'a' -> single byte token");

    /* 2. "ab" -> [ID_AB] (one merge applied) */
    n = sizeof(ids) / sizeof(ids[0]);
    s = vt->encode(state, "ab", 2, ids, &n);
    CHECK(s == EOS_OK && n == 1 && ids[0] == ID_AB, "bpe encode 'ab' merges to ID_AB");

    /* 3. "abc" -> [ID_ABC] (two merges applied in priority order) */
    n = sizeof(ids) / sizeof(ids[0]);
    s = vt->encode(state, "abc", 3, ids, &n);
    CHECK(s == EOS_OK && n == 1 && ids[0] == ID_ABC, "bpe encode 'abc' merges to ID_ABC");

    /* 4. "xabcy" -> [byte('x'), ID_ABC, byte('y')] */
    n = sizeof(ids) / sizeof(ids[0]);
    s = vt->encode(state, "xabcy", 5, ids, &n);
    CHECK(s == EOS_OK && n == 3, "bpe encode 'xabcy' produces 3 tokens");
    if (n == 3) {
        CHECK(ids[0] == 0x78 && ids[1] == ID_ABC && ids[2] == 0x79,
              "bpe encode 'xabcy' -> ['x', ID_ABC, 'y']");
    }

    /* 5. Special token alone -> [ID_EOS] (longest-match wins over byte fallback) */
    n = sizeof(ids) / sizeof(ids[0]);
    s = vt->encode(state, "<|EOS|>", 7, ids, &n);
    CHECK(s == EOS_OK && n == 1 && ids[0] == ID_EOS,
          "bpe encode '<|EOS|>' recognizes special token");

    /* 6. Special token mid-string */
    n = sizeof(ids) / sizeof(ids[0]);
    s = vt->encode(state, "hi<|EOS|>!", 10, ids, &n);
    CHECK(s == EOS_OK && n == 4, "bpe encode 'hi<|EOS|>!' produces 4 tokens");
    if (n == 4) {
        CHECK(ids[0] == 0x68 && ids[1] == 0x69 && ids[2] == ID_EOS && ids[3] == 0x21,
              "bpe encode 'hi<|EOS|>!' -> ['h','i', ID_EOS, '!']");
    }

    /* 7. decode([byte('h'), byte('i'), ID_EOS, byte('!')]) -> "hi<|EOS|>!" */
    {
        uint32_t ids2[4] = { 0x68, 0x69, ID_EOS, 0x21 };
        size_t   blen = sizeof(buf);
        s = vt->decode(state, ids2, 4, buf, &blen);
        CHECK(s == EOS_OK && blen == 10 && memcmp(buf, "hi<|EOS|>!", 10) == 0,
              "bpe decode roundtrip 'hi<|EOS|>!'");
    }

    /* 8. decode([byte('a'), byte('b'), byte('c')]) -> "abc" (byte tokens) */
    {
        uint32_t ids3[3] = { 0x61, 0x62, 0x63 };
        size_t   blen = sizeof(buf);
        s = vt->decode(state, ids3, 3, buf, &blen);
        CHECK(s == EOS_OK && blen == 3 && memcmp(buf, "abc", 3) == 0,
              "bpe decode byte tokens -> 'abc'");
    }

    /* 9. decode([ID_ABC]) -> "abc" (literal vocab string) */
    {
        uint32_t ids4[1] = { ID_ABC };
        size_t   blen = sizeof(buf);
        s = vt->decode(state, ids4, 1, buf, &blen);
        CHECK(s == EOS_OK && blen == 3 && memcmp(buf, "abc", 3) == 0,
              "bpe decode literal token -> 'abc'");
    }

    vt->close(state);
    CHECK(1, "bpe close completed");
}

/* ------------------------------------------------------------------ */
/* Registry freeze contract                                            */
/* ------------------------------------------------------------------ */

/*
 * After the first eos_session_open() the registry is frozen and all
 * eos_*_register entry points (and eos_os_provide) must return
 * EOS_E_INVALID_ARG. test_session_lifecycle() runs earlier in main()
 * and opens a no-model session, which triggers the freeze.
 */
static void test_registry_frozen(void) {
    static const eos_tokenizer_vt_t sham_t = { "sham_t", NULL, NULL, NULL, NULL };
    static const eos_quant_vt_t     sham_q = { "sham_q", EOS_DT_F32, NULL, NULL, NULL };
    static const eos_sched_vt_t     sham_s = { "sham_s", NULL, NULL, NULL };
    static const eos_format_vt_t    sham_f = { "sham_f", NULL, NULL, NULL };

    eosi_registry_t *r = eosi_registry();
    size_t n_tok_before = r->n_tokenizers;
    size_t n_q_before   = r->n_quants;
    size_t n_s_before   = r->n_schedulers;
    size_t n_f_before   = r->n_formats;

    CHECK(r->frozen == 1, "registry is frozen after eos_session_open");

    CHECK(eos_tokenizer_register(&sham_t) == EOS_E_INVALID_ARG,
          "post-freeze: tokenizer register rejected");
    CHECK(eos_quant_register(&sham_q)     == EOS_E_INVALID_ARG,
          "post-freeze: quant register rejected");
    CHECK(eos_sched_register(&sham_s)     == EOS_E_INVALID_ARG,
          "post-freeze: scheduler register rejected");
    CHECK(eos_format_register(&sham_f)    == EOS_E_INVALID_ARG,
          "post-freeze: format register rejected");

    CHECK(r->n_tokenizers == n_tok_before, "post-freeze: tokenizer table not mutated");
    CHECK(r->n_quants     == n_q_before,   "post-freeze: quant table not mutated");
    CHECK(r->n_schedulers == n_s_before,   "post-freeze: scheduler table not mutated");
    CHECK(r->n_formats    == n_f_before,   "post-freeze: format table not mutated");
}

/* ------------------------------------------------------------------ */
/* Matmul parity stress: scheme-quant-matmul vs dequant + matmul_f32   */
/* ------------------------------------------------------------------ */

/*
 * Bit-exact-vs-scalar parity is the contract every accelerated SIMD
 * backend (AVX2, NEON, ...) will be tested against in Session 6. Even
 * though only the scalar backend exists today, exercising it across a
 * randomized input distribution catches accumulator-order bugs and is
 * the regression net for any future kernel rewrite.
 *
 * Determinism (`make determinism`) requires that the output of these
 * tests is byte-identical across runs, so the PRNG below MUST be
 * seeded deterministically and MUST NOT depend on any timer or env.
 */

static uint32_t g_xs_state = 0x13371337u;

static uint32_t xs_rand(void) {
    /* xorshift32 — small, fast, deterministic. */
    uint32_t x = g_xs_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_xs_state = x;
    return x;
}

static float xs_rand_unit(void) {
    /* In [-1, +1]. */
    return ((float)(xs_rand() & 0xFFFFFF) / (float)0x800000) - 1.0f;
}

static void test_matmul_q8_0_random_stress(void) {
    const eos_quant_vt_t *vt = eos_quant_find("q8_0");
    /* Stack-allocated, sized for the largest case below. */
    enum { M_MAX = 4, N_MAX = 1, K_MAX = 128 };
    enum { N_TRIALS = 24 };
    static const uint32_t k_grid[] = { 32, 64, 96, 128 };
    static const uint32_t m_grid[] = { 1, 2, 4 };
    int trial;
    int total_cases = 0, passed_cases = 0;

    CHECK(vt != NULL, "q8_0 vt available for parity stress");
    if (vt == NULL) return;

    g_xs_state = 0x13371337u;       /* reset PRNG for determinism */

    for (trial = 0; trial < N_TRIALS; ++trial) {
        uint32_t k = k_grid[trial % (sizeof(k_grid)/sizeof(k_grid[0]))];
        uint32_t m = m_grid[trial % (sizeof(m_grid)/sizeof(m_grid[0]))];
        uint32_t n = 1;
        float    a[M_MAX * K_MAX];
        float    src[N_MAX * K_MAX];      /* f32 weights to quantize */
        uint8_t  b_q[N_MAX * (K_MAX / 32) * 34];
        float    b_f[N_MAX * K_MAX];      /* dequantized reference */
        float    c_q[M_MAX * N_MAX];
        float    c_f[M_MAX * N_MAX];
        size_t   bytes = (size_t)n * (k / 32u) * 34u;
        uint32_t i, j;
        eos_status_t s;

        /* Random A and W. */
        for (i = 0; i < m * k; ++i) a[i]   = xs_rand_unit();
        for (i = 0; i < n * k; ++i) src[i] = xs_rand_unit();

        /* W -> q8_0 -> dequantized reference. The reference is the
         * exact f32 the matmul_q8_0 kernel will see internally. */
        s = vt->quantize(src, b_q, n * k);
        if (s != EOS_OK) { CHECK(0, "q8_0 quantize failed mid-stress"); return; }
        s = vt->dequantize(b_q, b_f, n * k);
        if (s != EOS_OK) { CHECK(0, "q8_0 dequantize failed mid-stress"); return; }
        (void)bytes;

        s = eosi_scalar_matmul_q8_0(a, b_q, c_q, m, n, k);
        if (s != EOS_OK) { CHECK(0, "matmul_q8_0 returned error"); return; }
        s = eosi_scalar_matmul_f32 (a, b_f, c_f, m, n, k);
        if (s != EOS_OK) { CHECK(0, "matmul_f32 returned error"); return; }

        for (i = 0; i < m; ++i) {
            for (j = 0; j < n; ++j) {
                /* Tolerance: 1e-5 absolute. Both kernels accumulate
                 * over the same K in the same order from the same
                 * exact f32 weight values, so the only delta should
                 * be sub-ULP rounding from the f32 multiply. */
                total_cases++;
                if (approx_eq(c_q[i * n + j], c_f[i * n + j], 1e-5f)) {
                    passed_cases++;
                }
            }
        }
    }
    CHECK(passed_cases == total_cases,
          "q8_0 random stress: every output bit-equal to dequant+matmul_f32");
}

static void test_matmul_q1_58_random_stress(void) {
    /* Parity: matmul_q1_58 vs dequant(q1_58) + matmul_f32, over random
     * A and W. The registered dequantize produces the exact f32 weights
     * the kernel decodes internally, so the two must agree to sub-ULP.
     * K is a multiple of 160 (the q1_58 block size). */
    const eos_quant_vt_t *vt = eos_quant_find("q1_58");
    enum { M_MAX = 4, N_MAX = 1, K_MAX = 320 };
    enum { N_TRIALS = 16 };
    static const uint32_t k_grid[] = { 160, 320 };
    static const uint32_t m_grid[] = { 1, 2, 4 };
    int trial;
    int total_cases = 0, passed_cases = 0;

    CHECK(vt != NULL, "q1_58 vt available for parity stress");
    if (vt == NULL) return;

    g_xs_state = 0x1b17e7u;          /* reset PRNG for determinism */

    for (trial = 0; trial < N_TRIALS; ++trial) {
        uint32_t k = k_grid[trial % (sizeof(k_grid)/sizeof(k_grid[0]))];
        uint32_t m = m_grid[trial % (sizeof(m_grid)/sizeof(m_grid[0]))];
        uint32_t n = 1;
        float    a[M_MAX * K_MAX];
        float    src[N_MAX * K_MAX];                 /* f32 weights to quantize */
        uint8_t  b_q[N_MAX * (K_MAX / 160) * 36];    /* packed q1_58 */
        float    b_f[N_MAX * K_MAX];                 /* dequantized reference */
        float    c_q[M_MAX * N_MAX];
        float    c_f[M_MAX * N_MAX];
        uint32_t i, j;
        eos_status_t s;

        for (i = 0; i < m * k; ++i) a[i]   = xs_rand_unit();
        for (i = 0; i < n * k; ++i) src[i] = xs_rand_unit();

        s = vt->quantize(src, b_q, n * k);
        if (s != EOS_OK) { CHECK(0, "q1_58 quantize failed mid-stress"); return; }
        s = vt->dequantize(b_q, b_f, n * k);
        if (s != EOS_OK) { CHECK(0, "q1_58 dequantize failed mid-stress"); return; }

        s = eosi_scalar_matmul_q1_58(a, b_q, c_q, m, n, k);
        if (s != EOS_OK) { CHECK(0, "matmul_q1_58 returned error"); return; }
        s = eosi_scalar_matmul_f32(a, b_f, c_f, m, n, k);
        if (s != EOS_OK) { CHECK(0, "matmul_f32 returned error"); return; }

        for (i = 0; i < m; ++i) {
            for (j = 0; j < n; ++j) {
                total_cases++;
                if (approx_eq(c_q[i * n + j], c_f[i * n + j], 1e-5f)) {
                    passed_cases++;
                }
            }
        }
    }
    CHECK(passed_cases == total_cases,
          "q1_58 random stress: every output bit-equal to dequant+matmul_f32");
}

/*
 * Q4_K layout helper: pack sc[8] and m[8] (each <= 63) into the 12-byte
 * scales field per the GGUF q4_k bit packing. Inverse of
 * get_scale_min() in src/quant/q4_k.c.
 */
static void pack_q4k_scales(const uint8_t sc[8], const uint8_t m[8],
                            uint8_t out[12]) {
    int j;
    for (j = 0; j < 4; ++j) {
        /* low 6 bits = sc[j]; top 2 bits = top 2 bits of sc[j+4]. */
        out[j]     = (uint8_t)((sc[j] & 0x3Fu) | (((sc[j + 4] >> 4) & 0x3u) << 6));
        out[j + 4] = (uint8_t)((m[j]  & 0x3Fu) | (((m[j + 4]  >> 4) & 0x3u) << 6));
        out[j + 8] = (uint8_t)((sc[j + 4] & 0x0Fu) | ((m[j + 4] & 0x0Fu) << 4));
    }
}

static void test_matmul_q4_k_all_subblocks(void) {
    /* One Q4_K super-block (256 elements) with every sub-block
     * carrying distinct sc and m. Tests that matmul_q4_k visits all
     * 8 sub-blocks and applies their scales correctly, not just sub
     * 0 (which is all the original oracle exercised). */
    enum { K = 256 };
    uint8_t  block[144];
    uint8_t  sc[8] = {  3, 12,  7, 21, 15,  9, 30,  4 };
    uint8_t  m [8] = {  1,  2,  3,  4,  5,  6,  7,  8 };
    float    a[K], b_f[K], cq[1], cf[1];
    int      i;
    eosi_f16_t d_h    = eosi_f32_to_f16(0.25f);
    eosi_f16_t dmin_h = eosi_f32_to_f16(0.0625f);
    const eos_quant_vt_t *vt = eos_quant_find("q4_k");

    CHECK(vt != NULL, "q4_k vt available for all-sub-blocks test");
    if (vt == NULL) return;

    memset(block, 0, sizeof(block));
    memcpy(block,     &d_h,    2);
    memcpy(block + 2, &dmin_h, 2);
    {
        uint8_t scales12[12];
        pack_q4k_scales(sc, m, scales12);
        memcpy(block + 4, scales12, 12);
    }
    /* qs: 128 bytes. Each pair of sub-blocks (even=low nibble,
     * odd=high nibble) shares 32 bytes. Pattern: cycle 0..15 in low
     * nibble and 15..0 in high nibble so both nibbles are non-zero. */
    for (i = 0; i < 128; ++i) {
        uint8_t lo = (uint8_t)(i & 0x0Fu);
        uint8_t hi = (uint8_t)(15u - (i & 0x0Fu));
        block[16 + i] = (uint8_t)(lo | (hi << 4));
    }

    /* Use the registered dequantize as the f32 reference (this is
     * the exact f32 the kernel internally produces). */
    {
        eos_status_t s = vt->dequantize(block, b_f, K);
        CHECK(s == EOS_OK, "q4_k dequantize succeeded for all-sub test");
        if (s != EOS_OK) return;
    }
    for (i = 0; i < K; ++i) a[i] = 1.0f;     /* sum-of-weights query */

    {
        eos_status_t s1 = eosi_scalar_matmul_q4_k(a, block, cq, 1, 1, K);
        eos_status_t s2 = eosi_scalar_matmul_f32 (a, b_f,   cf, 1, 1, K);
        CHECK(s1 == EOS_OK && s2 == EOS_OK, "q4_k all-sub matmul invocations OK");
        CHECK(approx_eq(cq[0], cf[0], 1e-4f),
              "q4_k all-sub-blocks: matmul == dequant+matmul_f32 (within 1e-4)");
        /* Sanity: result must be non-trivially affected by every
         * sub-block. We assert against an independently-derived
         * reference value, computed below.
         *
         * qs layout: each 32-byte chunk of qs serves a pair of
         * sub-blocks (even = low nibble, odd = high nibble). Our
         * pattern fills 128 bytes such that within each 32-byte
         * chunk, the low nibbles cycle 0..15 twice (sum = 240) and
         * the high nibbles cycle 15..0 twice (sum = 240).
         *
         * Per-sub-block contribution = (d * sc[i]) * sum_nibbles
         *                              - (dmin * m[i]) * 32
         *                            = 0.25 * sc[i] * 240
         *                              - 0.0625 * m[i] * 32
         *                            = 60 * sc[i] - 2 * m[i]
         *
         * Total = 60 * sum(sc) - 2 * sum(m)
         *       = 60 * (3+12+7+21+15+9+30+4) - 2 * (1+2+3+4+5+6+7+8)
         *       = 60 * 101 - 2 * 36
         *       = 6060 - 72 = 5988
         */
        CHECK(approx_eq(cq[0], 5988.0f, 0.5f),
              "q4_k all-sub-blocks: matches independently derived reference");
    }
}

/* ------------------------------------------------------------------ */
/* SHA-256 known-answer + .eosm v1 writer→reader roundtrip            */
/* ------------------------------------------------------------------ */

static int hex_eq(const uint8_t *got, const char *expected_hex) {
    static const char hex[] = "0123456789abcdef";
    int i;
    for (i = 0; i < 32; ++i) {
        const char *hi = strchr(hex, expected_hex[i*2]);
        const char *lo = strchr(hex, expected_hex[i*2+1]);
        if (hi == NULL || lo == NULL) return 0;
        if ((got[i] >> 4)   != (uint8_t)(hi - hex)) return 0;
        if ((got[i] & 0xF)  != (uint8_t)(lo - hex)) return 0;
    }
    return 1;
}

static void test_sha256_known_answers(void) {
    uint8_t out[32];
    /* FIPS 180-4 example: SHA-256(""). */
    eosi_sha256("", 0, out);
    CHECK(hex_eq(out,
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"),
        "sha256(\"\") matches FIPS 180-4");
    /* FIPS 180-4 example: SHA-256("abc"). */
    eosi_sha256("abc", 3, out);
    CHECK(hex_eq(out,
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"),
        "sha256(\"abc\") matches FIPS 180-4");
}

/* ----- Memory-backed eos_stream_t for the .eosm roundtrip test. ----- */

typedef struct {
    const uint8_t *data;
    size_t         len;
    size_t         pos;
} mem_stream_t;

static int64_t mem_read(void *opaque, void *buf, size_t len) {
    mem_stream_t *s = (mem_stream_t *)opaque;
    size_t avail = (s->pos < s->len) ? s->len - s->pos : 0;
    size_t take  = (len < avail) ? len : avail;
    memcpy(buf, s->data + s->pos, take);
    s->pos += take;
    return (int64_t)take;
}
static int     mem_seek(void *opaque, int64_t off) {
    mem_stream_t *s = (mem_stream_t *)opaque;
    if (off < 0 || (size_t)off > s->len) return -1;
    s->pos = (size_t)off; return 0;
}
static int64_t mem_size(void *opaque) {
    return (int64_t)((mem_stream_t *)opaque)->len;
}
static void    mem_close(void *opaque) { (void)opaque; }

static const eos_format_vt_t *find_format_vt(const char *name) {
    eosi_registry_t *r = eosi_registry();
    size_t i;
    for (i = 0; i < r->n_formats; ++i) {
        if (r->formats[i]->name && strcmp(r->formats[i]->name, name) == 0)
            return r->formats[i];
    }
    return NULL;
}

static void test_eosm_roundtrip(void) {
    static const float weights[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
    static const char  arch_value[]  = "test-arch";
    static const char  group_name[]  = "text";
    static const char  tensor_name[] = "x.weight";

    eosi_eosm_kv_in_t kvs[2];
    eosi_eosm_tensor_in_t tensors[1];
    eosi_eosm_group_in_t  groups[1];
    eosi_eosm_writer_in_t in;
    void  *buf  = NULL;
    size_t bytes = 0;
    eos_status_t s;

    memset(kvs, 0, sizeof(kvs));
    kvs[0].key        = "general.architecture";
    kvs[0].key_len    = (uint64_t)strlen("general.architecture");
    kvs[0].value_type = EOSI_EOSM_KV_STRING;
    kvs[0].bytes      = arch_value;
    kvs[0].bytes_len  = (uint64_t)strlen(arch_value);

    kvs[1].key        = "test.u32";
    kvs[1].key_len    = (uint64_t)strlen("test.u32");
    kvs[1].value_type = EOSI_EOSM_KV_U32;
    kvs[1].u32        = 42u;

    memset(tensors, 0, sizeof(tensors));
    tensors[0].name                  = tensor_name;
    tensors[0].name_len              = (uint64_t)strlen(tensor_name);
    tensors[0].dtype                 = EOS_DT_F32;
    tensors[0].quant_scheme_id       = 0;
    tensors[0].calibration_table_idx = 0xFFFFFFFFu;
    tensors[0].rank                  = 1;
    tensors[0].load_group_id         = 0;
    tensors[0].dims[0]               = 4;
    tensors[0].data                  = weights;
    tensors[0].data_bytes            = sizeof(weights);

    memset(groups, 0, sizeof(groups));
    groups[0].id       = 0;
    groups[0].name     = group_name;
    groups[0].name_len = (uint64_t)strlen(group_name);

    memset(&in, 0, sizeof(in));
    in.capability_bits =
        EOSI_EOSM_CAP_HASH_SHA256_TRAILER |
        EOSI_EOSM_CAP_MODALITY_TEXT;
    in.alignment = 64;
    in.kvs       = kvs;       in.n_kvs       = 2;
    in.tensors   = tensors;   in.n_tensors   = 1;
    in.groups    = groups;    in.n_groups    = 1;
    in.calib     = NULL;      in.n_calib     = 0;

    s = eosi_eosm_write(&in, &buf, &bytes);
    CHECK(s == EOS_OK && buf != NULL && bytes >= 64 + 32,
          "eosm writer produced a buffer");
    if (s != EOS_OK) return;

    /* Tamper test: flipping a byte must invalidate the SHA-256
     * trailer and cause the reader to reject. */
    {
        uint8_t saved = ((uint8_t *)buf)[100];
        ((uint8_t *)buf)[100] ^= 0x55;
        {
            mem_stream_t mst = { (const uint8_t *)buf, bytes, 0 };
            eos_stream_t st  = { &mst, mem_read, mem_seek, mem_size, mem_close };
            const eos_format_vt_t *vt = find_format_vt("eosm");
            eos_model_t *m = NULL;
            eos_status_t s2;
            /* Clear any prior last-error so we know the next call sets it. */
            eosi_set_error(NULL);
            s2 = vt->open(&st, &m);
            CHECK(s2 == EOS_E_FORMAT && m == NULL,
                  "eosm reader rejects tampered file (SHA-256 mismatch)");
            {
                const char *e = eos_last_error();
                CHECK(e != NULL && strstr(e, "SHA-256") != NULL,
                      "eos_last_error set to SHA-256 message after tamper");
            }
        }
        ((uint8_t *)buf)[100] = saved;

        /* AN contract: a subsequent successful lifecycle call must
         * clear the slot, so eos_last_error reflects only the most
         * recent failing call (not stale context). */
        {
            eos_session_t *ss = NULL;
            eos_session_params_t params;
            eos_status_t s3;
            memset(&params, 0, sizeof(params));
            s3 = eos_session_open(NULL, &params, &ss);
            CHECK(s3 == EOS_OK,
                  "eos_session_open(NULL) succeeds (post-tamper)");
            CHECK(eos_last_error() == NULL,
                  "eos_last_error cleared by successful eos_session_open");
            if (s3 == EOS_OK) eos_session_close(ss);
        }
    }

    /* Honest read. */
    {
        mem_stream_t mst = { (const uint8_t *)buf, bytes, 0 };
        eos_stream_t st  = { &mst, mem_read, mem_seek, mem_size, mem_close };
        const eos_format_vt_t *vt = find_format_vt("eosm");
        eos_model_t *m = NULL;
        eos_status_t s2;
        CHECK(vt != NULL, "eosm format vt registered");
        if (vt == NULL) { eosi_free(buf); return; }
        s2 = vt->open(&st, &m);
        CHECK(s2 == EOS_OK && m != NULL, "eosm reader opens written buffer");
        if (s2 != EOS_OK) { eosi_free(buf); return; }

        /* Tensor invariants. */
        CHECK(eos_model_num_tensors(m) == 1, "eosm: 1 tensor");
        {
            const eos_tensor_t *t = eos_model_tensor_by_name(m, tensor_name);
            CHECK(t != NULL, "eosm: tensor by name found");
            if (t != NULL) {
                CHECK(t->dtype == EOS_DT_F32, "eosm: tensor dtype roundtrips");
                CHECK(t->rank == 1 && t->dims[0] == 4,
                      "eosm: tensor shape roundtrips");
                CHECK(t->data_bytes == sizeof(weights),
                      "eosm: tensor data_bytes roundtrips");
                CHECK(memcmp(t->data, weights, sizeof(weights)) == 0,
                      "eosm: tensor body bytes roundtrip");
            }
        }

        /* Metadata invariants. */
        {
            const char *arch = eos_model_meta_str(m, "general.architecture");
            uint64_t v = 0;
            eos_status_t s3 = eos_model_meta_u64(m, "test.u32", &v);
            CHECK(arch != NULL && strcmp(arch, arch_value) == 0,
                  "eosm: STRING kv roundtrips");
            CHECK(s3 == EOS_OK && v == 42u, "eosm: U32 kv roundtrips");
        }

        eos_model_close(m);
    }
    eosi_free(buf);
}

#if EOSLLM_HAVE_KERNEL_AVX2
/* ------------------------------------------------------------------ */
/* AVX2 matmul_q4_k vs scalar parity                                  */
/* ------------------------------------------------------------------ */
static void test_avx2_q4_k_parity(void) {
    /* Reuse the same all-sub-blocks-active super-block construction
     * from test_matmul_q4_k_all_subblocks. */
    enum { K = 256 };
    uint8_t  block[144];
    uint8_t  sc[8] = {  3, 12,  7, 21, 15,  9, 30,  4 };
    uint8_t  m_arr [8] = {  1,  2,  3,  4,  5,  6,  7,  8 };
    float    a[K], cs[1], cv[1];
    int      i;
    eosi_f16_t d_h    = eosi_f32_to_f16(0.25f);
    eosi_f16_t dmin_h = eosi_f32_to_f16(0.0625f);

    memset(block, 0, sizeof(block));
    memcpy(block,     &d_h,    2);
    memcpy(block + 2, &dmin_h, 2);
    {
        uint8_t scales12[12];
        int j;
        /* Same packing as pack_q4k_scales in test_matmul_q4_k_all_subblocks. */
        for (j = 0; j < 4; ++j) {
            scales12[j]     = (uint8_t)((sc[j] & 0x3Fu)
                              | (((sc[j + 4] >> 4) & 0x3u) << 6));
            scales12[j + 4] = (uint8_t)((m_arr[j] & 0x3Fu)
                              | (((m_arr[j + 4] >> 4) & 0x3u) << 6));
            scales12[j + 8] = (uint8_t)((sc[j + 4] & 0x0Fu)
                              | ((m_arr[j + 4] & 0x0Fu) << 4));
        }
        memcpy(block + 4, scales12, 12);
    }
    for (i = 0; i < 128; ++i) {
        uint8_t lo = (uint8_t)(i & 0x0Fu);
        uint8_t hi = (uint8_t)(15u - (i & 0x0Fu));
        block[16 + i] = (uint8_t)(lo | (hi << 4));
    }
    /* Use a varied input so accumulator-order differences actually
     * exercise (uniform 1.0f would let any order produce the same
     * sum). xs_rand is deterministic across runs. */
    g_xs_state = 0x42424242u;
    for (i = 0; i < K; ++i) a[i] = xs_rand_unit();

    {
        eos_status_t s1 = eosi_scalar_matmul_q4_k(a, block, cs, 1, 1, K);
        eos_status_t s2 = eosi_avx2_matmul_q4_k  (a, block, cv, 1, 1, K);
        CHECK(s1 == EOS_OK && s2 == EOS_OK,
              "avx2/scalar matmul_q4_k both return OK");
        CHECK(approx_eq(cv[0], cs[0], 1e-4f),
              "avx2 matmul_q4_k matches scalar within 1e-4 (random input)");
    }
}

/* ------------------------------------------------------------------ */
/* AVX2 matmul_q4_k_int8 vs scalar parity (5e-3 relative tolerance —   */
/* activation block-quantization adds ~1 i8 ULP / 127 ≈ 0.4% per       */
/* sub-block; the bound is documented in docs/quant_schemes.md). Same  */
/* fixture as the f32-dequant parity test above but with N=4 so the    */
/* call exercises the cached-activation hot path (the int8 kernel      */
/* delegates to the f32-dequant path for N<4).                         */
/* ------------------------------------------------------------------ */
static void test_avx2_q4_k_int8_parity(void) {
    enum { K = 256, N = 4 };
    /* Same single super-block for every output column — n=4 columns
     * just stack copies of the same 144-byte super-block into the
     * weight matrix so we can verify all 4 outputs equal the scalar
     * reference within tolerance. */
    uint8_t  block[144];
    uint8_t  weights[N * 144];
    uint8_t  sc[8] = {  3, 12,  7, 21, 15,  9, 30,  4 };
    uint8_t  m_arr [8] = {  1,  2,  3,  4,  5,  6,  7,  8 };
    float    a[K], cs[N], cv[N];
    int      i;
    eosi_f16_t d_h    = eosi_f32_to_f16(0.25f);
    eosi_f16_t dmin_h = eosi_f32_to_f16(0.0625f);

    memset(block, 0, sizeof(block));
    memcpy(block,     &d_h,    2);
    memcpy(block + 2, &dmin_h, 2);
    {
        uint8_t scales12[12];
        int j;
        for (j = 0; j < 4; ++j) {
            scales12[j]     = (uint8_t)((sc[j] & 0x3Fu)
                              | (((sc[j + 4] >> 4) & 0x3u) << 6));
            scales12[j + 4] = (uint8_t)((m_arr[j] & 0x3Fu)
                              | (((m_arr[j + 4] >> 4) & 0x3u) << 6));
            scales12[j + 8] = (uint8_t)((sc[j + 4] & 0x0Fu)
                              | ((m_arr[j + 4] & 0x0Fu) << 4));
        }
        memcpy(block + 4, scales12, 12);
    }
    for (i = 0; i < 128; ++i) {
        uint8_t lo = (uint8_t)(i & 0x0Fu);
        uint8_t hi = (uint8_t)(15u - (i & 0x0Fu));
        block[16 + i] = (uint8_t)(lo | (hi << 4));
    }
    for (i = 0; i < N; ++i) memcpy(weights + i * 144, block, 144);

    g_xs_state = 0x42424242u;     /* same seed as the f32-dequant test */
    for (i = 0; i < K; ++i) a[i] = xs_rand_unit();

    {
        eos_status_t s1 = eosi_scalar_matmul_q4_k    (a, weights, cs, 1, N, K);
        eos_status_t s2 = eosi_avx2_matmul_q4_k_int8 (a, weights, cv, 1, N, K);
        /* Activation block-quantization gives roughly 1 i8 ULP / 127 of
         * relative noise per sub-block; an absolute tolerance doesn't
         * compose because the result magnitude depends on the weight
         * scale × K. Use a relative bound with a small absolute floor
         * for catastrophic-cancellation protection. */
        float ref = cs[0] < 0 ? -cs[0] : cs[0];
        float tol = 5e-3f * ref;
        if (tol < 1e-3f) tol = 1e-3f;
        CHECK(s1 == EOS_OK && s2 == EOS_OK,
              "avx2/scalar matmul_q4_k_int8 both return OK");
        CHECK(approx_eq(cv[0], cs[0], tol),
              "avx2 matmul_q4_k_int8 col 0 matches scalar within 5e-3 relative");
        CHECK(approx_eq(cv[1], cs[1], tol),
              "avx2 matmul_q4_k_int8 col 1 matches scalar within 5e-3 relative");
        CHECK(approx_eq(cv[2], cs[2], tol),
              "avx2 matmul_q4_k_int8 col 2 matches scalar within 5e-3 relative");
        CHECK(approx_eq(cv[3], cs[3], tol),
              "avx2 matmul_q4_k_int8 col 3 matches scalar within 5e-3 relative");
    }

    /* All-zero activation: must produce exactly 0.0f. The block-quant
     * scale collapses to 0 so this also covers the max_abs == 0 branch. */
    for (i = 0; i < K; ++i) a[i] = 0.0f;
    {
        eos_status_t s2 = eosi_avx2_matmul_q4_k_int8(a, weights, cv, 1, N, K);
        CHECK(s2 == EOS_OK,
              "avx2 matmul_q4_k_int8 returns OK on all-zero activation");
        CHECK(cv[0] == 0.0f && cv[1] == 0.0f && cv[2] == 0.0f && cv[3] == 0.0f,
              "avx2 matmul_q4_k_int8 produces 0.0f on all-zero activation (4 cols)");
    }
}
#endif

static void test_scalar_rope_multihead(void) {
    /* Verify hoisted scalar RoPE matches direct pair-by-pair rotation across
     * multiple heads, positions, and bases, plus invalid-arg failure paths. */
    static const uint32_t head_counts[] = { 0, 1, 4, 8 };
    static const uint32_t head_dims[]   = { 2, 4, 6, 16, 64 };
    static const uint32_t positions[]   = { 0, 1, 17, 1024 };
    float buf[8 * 64];
    float ref[8 * 64];
    int all_ok = 1;
    unsigned hi, di, pi;

    CHECK(eosi_scalar_rope(NULL, 1, 4, 0, 10000.0f) == EOS_E_INVALID_ARG,
          "scalar rope rejects NULL x");
    CHECK(eosi_scalar_rope(buf, 1, 0, 0, 10000.0f) == EOS_E_INVALID_ARG,
          "scalar rope rejects head_dim == 0");
    CHECK(eosi_scalar_rope(buf, 1, 3, 0, 10000.0f) == EOS_E_INVALID_ARG,
          "scalar rope rejects odd head_dim");

    g_xs_state = 0x51A1A001u;
    for (hi = 0; hi < sizeof(head_counts)/sizeof(head_counts[0]); ++hi) {
        for (di = 0; di < sizeof(head_dims)/sizeof(head_dims[0]); ++di) {
            for (pi = 0; pi < sizeof(positions)/sizeof(positions[0]); ++pi) {
                uint32_t nh = head_counts[hi];
                uint32_t hd = head_dims[di];
                uint32_t pos = positions[pi];
                float base = (pi & 1u) ? 500000.0f : 10000.0f;
                uint32_t h, i;
                for (i = 0; i < nh * hd; ++i) {
                    buf[i] = xs_rand_unit() * 4.0f;
                    ref[i] = buf[i];
                }
                if (eosi_scalar_rope(buf, nh, hd, pos, base) != EOS_OK) {
                    all_ok = 0;
                }
                for (h = 0; h < nh; ++h) {
                    float *rh = ref + (size_t)h * hd;
                    for (i = 0; i + 1 < hd; i += 2) {
                        float theta = (float)pos * powf(base, -((float)i) / (float)hd);
                        float c = cosf(theta), s = sinf(theta);
                        float a = rh[i], b = rh[i + 1];
                        rh[i]     = a * c - b * s;
                        rh[i + 1] = a * s + b * c;
                    }
                }
                for (i = 0; i < nh * hd; ++i) {
                    if (!approx_eq(buf[i], ref[i], 1e-6f)) all_ok = 0;
                }
            }
        }
    }
    CHECK(all_ok, "scalar rope hoisted multi-head matches reference across edge shapes");
}

#if EOSLLM_HAVE_KERNEL_NEON
/* ------------------------------------------------------------------ */
/* NEON matmul_q4_k vs scalar parity                                  */
/* ------------------------------------------------------------------ */
static void test_neon_q4_k_parity(void) {
    enum { K = 256 };
    uint8_t  block[144];
    uint8_t  sc[8] = {  3, 12,  7, 21, 15,  9, 30,  4 };
    uint8_t  m_arr [8] = {  1,  2,  3,  4,  5,  6,  7,  8 };
    float    a[K], cs[1], cv[1];
    int      i;
    eosi_f16_t d_h    = eosi_f32_to_f16(0.25f);
    eosi_f16_t dmin_h = eosi_f32_to_f16(0.0625f);

    memset(block, 0, sizeof(block));
    memcpy(block,     &d_h,    2);
    memcpy(block + 2, &dmin_h, 2);
    {
        uint8_t scales12[12];
        int j;
        for (j = 0; j < 4; ++j) {
            scales12[j]     = (uint8_t)((sc[j] & 0x3Fu)
                              | (((sc[j + 4] >> 4) & 0x3u) << 6));
            scales12[j + 4] = (uint8_t)((m_arr[j] & 0x3Fu)
                              | (((m_arr[j + 4] >> 4) & 0x3u) << 6));
            scales12[j + 8] = (uint8_t)((sc[j + 4] & 0x0Fu)
                              | ((m_arr[j + 4] & 0x0Fu) << 4));
        }
        memcpy(block + 4, scales12, 12);
    }
    for (i = 0; i < 128; ++i) {
        uint8_t lo = (uint8_t)(i & 0x0Fu);
        uint8_t hi = (uint8_t)(15u - (i & 0x0Fu));
        block[16 + i] = (uint8_t)(lo | (hi << 4));
    }
    g_xs_state = 0x42424242u;     /* same seed as AVX2 test for cross-checking */
    for (i = 0; i < K; ++i) a[i] = xs_rand_unit();

    {
        eos_status_t s1 = eosi_scalar_matmul_q4_k(a, block, cs, 1, 1, K);
        eos_status_t s2 = eosi_neon_matmul_q4_k  (a, block, cv, 1, 1, K);
        CHECK(s1 == EOS_OK && s2 == EOS_OK,
              "neon/scalar matmul_q4_k both return OK");
        CHECK(approx_eq(cv[0], cs[0], 1e-4f),
              "neon matmul_q4_k matches scalar within 1e-4 (random input)");
    }
}

static int approx_rel_eq(float got, float ref, float rel_tol, float abs_floor) {
    float mag = ref < 0.0f ? -ref : ref;
    float tol = rel_tol * mag;
    if (tol < abs_floor) tol = abs_floor;
    return approx_eq(got, ref, tol);
}

static void test_neon_vtable_complete(void) {
    const eos_backend_vt_t *vt = find_backend("arm_neon");
    CHECK(vt != NULL,                  "arm_neon backend registered");
    if (vt == NULL) return;
    CHECK(vt->ops.matmul_f32 != NULL,  "arm_neon vtable exposes matmul_f32");
    CHECK(vt->ops.matmul_q   != NULL,  "arm_neon vtable exposes matmul_q");
    CHECK(vt->ops.rmsnorm    != NULL,  "arm_neon vtable exposes rmsnorm");
    CHECK(vt->ops.softmax    != NULL,  "arm_neon vtable exposes softmax");
    CHECK(vt->ops.rope       != NULL,  "arm_neon vtable exposes rope");
    CHECK(vt->ops.silu       != NULL,  "arm_neon vtable exposes silu");
    CHECK(vt->ops.gelu       != NULL,  "arm_neon vtable exposes gelu");
}

static void test_neon_matmul_f32_parity(void) {
    const eos_backend_vt_t *vt = find_backend("arm_neon");
    static const uint32_t m_vals[] = { 0, 1, 2, 3, 5 };
    static const uint32_t n_vals[] = { 0, 1, 2, 3, 4, 5, 7, 8, 13 };
    static const uint32_t k_vals[] = { 0, 1, 3, 4, 5, 7, 8, 15, 16, 17, 33, 64, 129 };
    float a[5 * 129];
    float b[13 * 129];
    float cs[5 * 13];
    float cn[5 * 13];
    unsigned mi, ni, ki;
    int all_ok = 1;

    if (vt == NULL) return;

    CHECK(vt->ops.matmul_f32(NULL, b, cn, 1, 1, 4) == EOS_E_INVALID_ARG,
          "neon matmul_f32 rejects NULL a");
    CHECK(vt->ops.matmul_f32(a, NULL, cn, 1, 1, 4) == EOS_E_INVALID_ARG,
          "neon matmul_f32 rejects NULL b");
    CHECK(vt->ops.matmul_f32(a, b, NULL, 1, 1, 4) == EOS_E_INVALID_ARG,
          "neon matmul_f32 rejects NULL c");

    g_xs_state = 0xAE0AF321u;
    for (mi = 0; mi < sizeof(m_vals)/sizeof(m_vals[0]); ++mi) {
        for (ni = 0; ni < sizeof(n_vals)/sizeof(n_vals[0]); ++ni) {
            for (ki = 0; ki < sizeof(k_vals)/sizeof(k_vals[0]); ++ki) {
                uint32_t m = m_vals[mi], n = n_vals[ni], k = k_vals[ki];
                uint32_t idx;
                float scale = (ki == 11) ? 100.0f : ((ki == 12) ? 1e-4f : 1.0f);
                for (idx = 0; idx < m * k; ++idx) a[idx] = xs_rand_unit() * scale;
                for (idx = 0; idx < n * k; ++idx) b[idx] = xs_rand_unit() * scale;
                for (idx = 0; idx < m * n; ++idx) { cs[idx] = 123.0f; cn[idx] = -456.0f; }

                if (eosi_scalar_matmul_f32(a, b, cs, m, n, k) != EOS_OK ||
                    vt->ops.matmul_f32(a, b, cn, m, n, k) != EOS_OK) {
                    all_ok = 0;
                    continue;
                }
                for (idx = 0; idx < m * n; ++idx) {
                    if (!approx_rel_eq(cn[idx], cs[idx], 1e-4f, 1e-4f)) all_ok = 0;
                }
            }
        }
    }
    CHECK(all_ok, "neon matmul_f32 matches scalar across edge m/n/k and scales");

    /* Zero-input check. */
    memset(a, 0, sizeof(a));
    for (ki = 0; ki < 13 * 33; ++ki) b[ki] = xs_rand_unit();
    CHECK_OK(vt->ops.matmul_f32(a, b, cn, 3, 13, 33), "neon matmul_f32 OK on zero a");
    {
        int zeros_ok = 1;
        uint32_t idx;
        for (idx = 0; idx < 3 * 13; ++idx) if (cn[idx] != 0.0f) zeros_ok = 0;
        CHECK(zeros_ok, "neon matmul_f32 produces exact 0.0f on all-zero input");
    }
}

static void test_neon_q8_0_parity(void) {
    /* Randomized scalar-oracle parity for both eosi_neon_matmul_q8_0
     * (exact f32, 1e-4) and eosi_neon_matmul_q8_0_int8 / matmul_q
     * dispatch (5e-3 relative for n>=4), including multi-tile K > 2048,
     * subnormal/large scales, zero activations, and invalid args. */
    static const uint32_t m_vals[] = { 1, 2, 3 };
    static const uint32_t n_vals[] = { 1, 2, 3, 4, 5, 7, 9 };
    static const uint32_t k_vals[] = { 0, 32, 64, 96, 256, 2112 };
    const size_t max_k = 2112;
    const size_t max_blocks = max_k / 32;
    float   *a  = (float *)malloc(3 * max_k * sizeof(float));
    uint8_t *bq = (uint8_t *)malloc(9 * max_blocks * 34);
    float    cs[3 * 9], cf[3 * 9], ci[3 * 9], cd[3 * 9];
    unsigned mi, ni, ki;
    int f32_ok = 1, int8_ok = 1, disp_ok = 1;

    CHECK(a != NULL && bq != NULL, "q8_0 parity buffers allocated");
    if (a == NULL || bq == NULL) { free(a); free(bq); return; }

    /* Invalid args. */
    CHECK(eosi_neon_matmul_q8_0(NULL, bq, cf, 1, 1, 32) == EOS_E_INVALID_ARG,
          "neon q8_0 rejects NULL a");
    CHECK(eosi_neon_matmul_q8_0(a, NULL, cf, 1, 1, 32) == EOS_E_INVALID_ARG,
          "neon q8_0 rejects NULL b");
    CHECK(eosi_neon_matmul_q8_0(a, bq, NULL, 1, 1, 32) == EOS_E_INVALID_ARG,
          "neon q8_0 rejects NULL c");
    CHECK(eosi_neon_matmul_q8_0(a, bq, cf, 1, 1, 31) == EOS_E_INVALID_ARG,
          "neon q8_0 rejects non-multiple-of-32 K (31)");
    CHECK(eosi_neon_matmul_q8_0_int8(a, bq, ci, 1, 4, 33) == EOS_E_INVALID_ARG,
          "neon q8_0_int8 rejects non-multiple-of-32 K (33)");

    g_xs_state = 0xAE0A0800u;
    for (mi = 0; mi < sizeof(m_vals)/sizeof(m_vals[0]); ++mi) {
        for (ni = 0; ni < sizeof(n_vals)/sizeof(n_vals[0]); ++ni) {
            for (ki = 0; ki < sizeof(k_vals)/sizeof(k_vals[0]); ++ki) {
                uint32_t m = m_vals[mi], n = n_vals[ni], k = k_vals[ki];
                uint32_t bpr = k / 32u;
                uint32_t idx, j, b;
                /* Test normal, subnormal, and large f16 scales across shapes. */
                eosi_f16_t scale_h = (ki == 2) ? (eosi_f16_t)0x0200u
                                   : ((ki == 3) ? eosi_f32_to_f16(12.5f)
                                                : eosi_f32_to_f16(0.05f));

                for (idx = 0; idx < m * k; ++idx) a[idx] = xs_rand_unit();
                for (j = 0; j < n; ++j) {
                    for (b = 0; b < bpr; ++b) {
                        uint8_t *blk = bq + ((size_t)j * bpr + b) * 34u;
                        eosi_f16_t sh = (b & 1u) ? scale_h
                                      : eosi_f32_to_f16(0.02f + 0.01f * (float)(j + 1));
                        int p;
                        memcpy(blk, &sh, 2);
                        for (p = 0; p < 32; ++p) {
                            /* Include full signed range [-128, +127]. */
                            int8_t w = (int8_t)((int)(xs_rand() & 0xFFu) - 128);
                            blk[2 + p] = (uint8_t)w;
                        }
                    }
                }
                for (idx = 0; idx < m * n; ++idx) {
                    cs[idx] = cf[idx] = ci[idx] = cd[idx] = 999.0f;
                }

                if (eosi_scalar_matmul_q8_0(a, bq, cs, m, n, k) != EOS_OK ||
                    eosi_neon_matmul_q8_0(a, bq, cf, m, n, k) != EOS_OK ||
                    eosi_neon_matmul_q8_0_int8(a, bq, ci, m, n, k) != EOS_OK ||
                    eosi_neon_matmul_q(a, bq, EOS_DT_Q8_0, cd, m, n, k) != EOS_OK) {
                    f32_ok = int8_ok = disp_ok = 0;
                    continue;
                }
                for (idx = 0; idx < m * n; ++idx) {
                    if (k == 0) {
                        if (cf[idx] != 0.0f) f32_ok = 0;
                        if (ci[idx] != 0.0f) int8_ok = 0;
                        if (cd[idx] != 0.0f) disp_ok = 0;
                    } else {
                        /* Cauchy-Schwarz bound for 7-bit activation quant:
                         * |err| <= (1/254) * ||a_row||_inf * ||w_col||_1.
                         * Use exact ||a_row||_2 * ||w_col||_2 * 3e-3f. */
                        uint32_t row = idx / n, col = idx % n;
                        double na2 = 0.0, nw2 = 0.0;
                        uint32_t p2, b2;
                        for (p2 = 0; p2 < k; ++p2) {
                            double v = (double)a[(size_t)row * k + p2];
                            na2 += v * v;
                        }
                        for (b2 = 0; b2 < bpr; ++b2) {
                            const uint8_t *blk = bq + ((size_t)col * bpr + b2) * 34u;
                            eosi_f16_t sh;
                            double sc;
                            int q2;
                            memcpy(&sh, blk, 2);
                            sc = (double)eosi_f16_to_f32(sh);
                            for (q2 = 0; q2 < 32; ++q2) {
                                double wv = (double)(int8_t)blk[2 + q2] * sc;
                                nw2 += wv * wv;
                            }
                        }
                        {
                            float norm_bound = 3e-3f * (float)(sqrt(na2) * sqrt(nw2)) + 1e-4f;
                            if (!approx_rel_eq(cf[idx], cs[idx], 1e-4f, 1e-4f)) f32_ok = 0;
                            if (!approx_eq(ci[idx], cs[idx], norm_bound)) int8_ok = 0;
                            if (!approx_eq(cd[idx], ci[idx], 1e-6f)) disp_ok = 0;
                        }
                    }
                }
            }
        }
    }
    CHECK(f32_ok,  "neon matmul_q8_0 (f32) matches scalar across m/n/k/scales");
    CHECK(int8_ok, "neon matmul_q8_0_int8 matches scalar within rel tol across m/n/k");
    CHECK(disp_ok, "neon matmul_q EOS_DT_Q8_0 dispatch matches q8_0_int8");

    /* All-zero activation check -> exact 0.0f (covers max_abs == 0 branch). */
    memset(a, 0, 2 * 64 * sizeof(float));
    CHECK_OK(eosi_neon_matmul_q8_0_int8(a, bq, ci, 2, 7, 64),
             "neon matmul_q8_0_int8 OK on zero activation");
    {
        int z_ok = 1;
        int idx;
        for (idx = 0; idx < 14; ++idx) if (ci[idx] != 0.0f) z_ok = 0;
        CHECK(z_ok, "neon matmul_q8_0_int8 produces exact 0.0f on zero activation");
    }

    /* NaN activation propagation -> must yield NaN across all cols (4-col + tail). */
    {
        int idx, nan_ok = 1;
        for (idx = 0; idx < 64; ++idx) a[idx] = 1.0f;
        a[17] = nanf("");
        CHECK_OK(eosi_neon_matmul_q8_0_int8(a, bq, ci, 1, 5, 64),
                 "neon matmul_q8_0_int8 OK on NaN activation");
        for (idx = 0; idx < 5; ++idx) if (!isnan(ci[idx])) nan_ok = 0;
        CHECK(nan_ok, "neon matmul_q8_0_int8 propagates NaN activation across all cols");
    }

    /* +/-Inf activation parity across n=3 (exact f32) vs n=4,5 (int8 path)
     * vs scalar oracle, including +Inf/-Inf cancellation, Inf*0, and
     * multi-tile fallback on row 1 of m=2. */
    {
        static const uint32_t inf_ns[3] = { 3, 4, 5 };
        eosi_f16_t one_h = eosi_f32_to_f16(1.0f);
        uint32_t j, b, p, ni_inf;
        int inf_ok = 1;

        for (j = 0; j < 5; ++j) {
            for (b = 0; b < max_blocks; ++b) {
                uint8_t *blk = bq + ((size_t)j * max_blocks + b) * 34u;
                memcpy(blk, &one_h, 2);
                for (p = 0; p < 32; ++p) blk[2 + p] = (uint8_t)(int8_t)1;
            }
        }

        for (ni_inf = 0; ni_inf < 3; ++ni_inf) {
            uint32_t nn = inf_ns[ni_inf];
            /* +Inf */
            for (p = 0; p < 32; ++p) a[p] = 1.0f;
            a[0] = INFINITY;
            if (eosi_scalar_matmul_q8_0(a, bq, cs, 1, nn, 32) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q8_0, cd, 1, nn, 32) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!(isinf(cs[j]) && cs[j] > 0.0f && isinf(cd[j]) && cd[j] > 0.0f)) inf_ok = 0;
                }
            }
            /* -Inf */
            a[0] = -INFINITY;
            if (eosi_scalar_matmul_q8_0(a, bq, cs, 1, nn, 32) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q8_0, cd, 1, nn, 32) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!(isinf(cs[j]) && cs[j] < 0.0f && isinf(cd[j]) && cd[j] < 0.0f)) inf_ok = 0;
                }
            }
            /* +Inf + -Inf -> NaN */
            a[0] = INFINITY;
            a[1] = -INFINITY;
            if (eosi_scalar_matmul_q8_0(a, bq, cs, 1, nn, 32) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q8_0, cd, 1, nn, 32) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!isnan(cs[j]) || !isnan(cd[j])) inf_ok = 0;
                }
            }
            /* +Inf * 0 weight -> NaN */
            a[0] = INFINITY;
            a[1] = 1.0f;
            for (j = 0; j < nn; ++j) bq[(size_t)j * 34u + 2u] = 0u;
            if (eosi_scalar_matmul_q8_0(a, bq, cs, 1, nn, 32) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q8_0, cd, 1, nn, 32) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!isnan(cs[j]) || !isnan(cd[j])) inf_ok = 0;
                }
            }
            for (j = 0; j < nn; ++j) bq[(size_t)j * 34u + 2u] = 1u;
        }

        /* Multi-tile (k=2112 > 2048), m=2: row 0 finite, row 1 has +Inf in tile 1. */
        for (p = 0; p < 2u * 2112u; ++p) a[p] = 0.5f;
        a[2112u + 2080u] = INFINITY;
        if (eosi_scalar_matmul_q8_0(a, bq, cs, 2, 5, 2112) != EOS_OK ||
            eosi_neon_matmul_q(a, bq, EOS_DT_Q8_0, cd, 2, 5, 2112) != EOS_OK) {
            inf_ok = 0;
        } else {
            for (j = 0; j < 5; ++j) {
                if (!approx_rel_eq(cd[j], cs[j], 5e-3f, 1e-3f)) inf_ok = 0;
                if (!(isinf(cd[5 + j]) && cd[5 + j] > 0.0f)) inf_ok = 0;
            }
        }
        CHECK(inf_ok, "neon matmul_q8_0 +/-Inf activation parity at n=3 vs n=4,5 and multi-tile");
    }

    free(a);
    free(bq);
}

static void test_neon_q4_k_int8_and_tiled_parity(void) {
    /* Randomized parity for tiled exact-f32 eosi_neon_matmul_q4_k and
     * eosi_neon_matmul_q4_k_int8 across m>1, n tails, multi-tile K>2048,
     * subnormal/large scales, zero activations, and invalid args. */
    static const uint32_t m_vals[] = { 1, 2, 3 };
    static const uint32_t n_vals[] = { 1, 2, 3, 4, 5, 7, 9 };
    static const uint32_t k_vals[] = { 0, 256, 512, 2304 };
    const size_t max_k = 2304;
    const size_t max_blocks = max_k / 256;
    float   *a  = (float *)malloc(3 * max_k * sizeof(float));
    uint8_t *bq = (uint8_t *)malloc(9 * max_blocks * 144);
    float    cs[3 * 9], cf[3 * 9], ci[3 * 9], cd[3 * 9];
    unsigned mi, ni, ki;
    int f32_ok = 1, int8_ok = 1, disp_ok = 1;

    CHECK(a != NULL && bq != NULL, "q4_k parity buffers allocated");
    if (a == NULL || bq == NULL) { free(a); free(bq); return; }

    CHECK(eosi_neon_matmul_q4_k(NULL, bq, cf, 1, 1, 256) == EOS_E_INVALID_ARG,
          "neon q4_k rejects NULL a");
    CHECK(eosi_neon_matmul_q4_k(a, bq, cf, 1, 1, 255) == EOS_E_INVALID_ARG,
          "neon q4_k rejects non-multiple-of-256 K (255)");
    CHECK(eosi_neon_matmul_q4_k_int8(a, NULL, ci, 1, 4, 256) == EOS_E_INVALID_ARG,
          "neon q4_k_int8 rejects NULL b");
    CHECK(eosi_neon_matmul_q4_k_int8(a, bq, ci, 1, 4, 257) == EOS_E_INVALID_ARG,
          "neon q4_k_int8 rejects non-multiple-of-256 K (257)");

    g_xs_state = 0xAE0A4444u;
    for (mi = 0; mi < sizeof(m_vals)/sizeof(m_vals[0]); ++mi) {
        for (ni = 0; ni < sizeof(n_vals)/sizeof(n_vals[0]); ++ni) {
            for (ki = 0; ki < sizeof(k_vals)/sizeof(k_vals[0]); ++ki) {
                uint32_t m = m_vals[mi], n = n_vals[ni], k = k_vals[ki];
                uint32_t bpr = k / 256u;
                uint32_t idx, j, b;

                for (idx = 0; idx < m * k; ++idx) a[idx] = xs_rand_unit();
                for (j = 0; j < n; ++j) {
                    for (b = 0; b < bpr; ++b) {
                        uint8_t *blk = bq + ((size_t)j * bpr + b) * 144u;
                        eosi_f16_t dh  = eosi_f32_to_f16(0.08f + 0.02f * (float)(j % 4));
                        eosi_f16_t dmh = eosi_f32_to_f16(0.03f + 0.01f * (float)(b % 3));
                        uint8_t sc[8], mn[8], scales12[12];
                        int q;
                        if (ki == 2 && b == 0) {
                            dh  = (eosi_f16_t)0x0200u; /* subnormal scale */
                            dmh = (eosi_f16_t)0x0100u;
                        }
                        for (q = 0; q < 8; ++q) {
                            sc[q] = (uint8_t)(xs_rand() & 0x3Fu);
                            mn[q] = (uint8_t)(xs_rand() & 0x3Fu);
                        }
                        pack_q4k_scales(sc, mn, scales12);
                        memcpy(blk,      &dh,      2);
                        memcpy(blk +  2, &dmh,     2);
                        memcpy(blk +  4, scales12, 12);
                        for (q = 0; q < 128; ++q) blk[16 + q] = (uint8_t)(xs_rand() & 0xFFu);
                    }
                }
                for (idx = 0; idx < m * n; ++idx) {
                    cs[idx] = cf[idx] = ci[idx] = cd[idx] = 999.0f;
                }

                if (eosi_scalar_matmul_q4_k(a, bq, cs, m, n, k) != EOS_OK ||
                    eosi_neon_matmul_q4_k(a, bq, cf, m, n, k) != EOS_OK ||
                    eosi_neon_matmul_q4_k_int8(a, bq, ci, m, n, k) != EOS_OK ||
                    eosi_neon_matmul_q(a, bq, EOS_DT_Q4_K, cd, m, n, k) != EOS_OK) {
                    f32_ok = int8_ok = disp_ok = 0;
                    continue;
                }
                for (idx = 0; idx < m * n; ++idx) {
                    if (k == 0) {
                        if (cf[idx] != 0.0f) f32_ok = 0;
                        if (ci[idx] != 0.0f) int8_ok = 0;
                        if (cd[idx] != 0.0f) disp_ok = 0;
                    } else {
                        /* Scale-aware norm bound for 7-bit activation quant:
                         * ||a_row||_2 * ||w_col||_2 * 3e-3f (exact L2 norms). */
                        uint32_t row = idx / n, col = idx % n;
                        double na2 = 0.0, nw2 = 0.0;
                        uint32_t p2, b2;
                        for (p2 = 0; p2 < k; ++p2) {
                            double v = (double)a[(size_t)row * k + p2];
                            na2 += v * v;
                        }
                        for (b2 = 0; b2 < bpr; ++b2) {
                            const uint8_t *blk = bq + ((size_t)col * bpr + b2) * 144u;
                            float w_tmp[256];
                            const eos_quant_vt_t *qvt = eos_quant_find("q4_k");
                            int q2;
                            qvt->dequantize(blk, w_tmp, 256);
                            for (q2 = 0; q2 < 256; ++q2) {
                                double wv = (double)w_tmp[q2];
                                nw2 += wv * wv;
                            }
                        }
                        {
                            float norm_bound = 3e-3f * (float)(sqrt(na2) * sqrt(nw2)) + 1e-4f;
                            if (!approx_rel_eq(cf[idx], cs[idx], 1e-4f, 1e-3f)) f32_ok = 0;
                            if (!approx_eq(ci[idx], cs[idx], norm_bound)) int8_ok = 0;
                            if (!approx_eq(cd[idx], ci[idx], 1e-6f)) disp_ok = 0;
                        }
                    }
                }
            }
        }
    }
    CHECK(f32_ok,  "neon matmul_q4_k (factored f32) matches scalar across m/n/k/scales");
    CHECK(int8_ok, "neon matmul_q4_k_int8 matches scalar within tol across m/n/k");
    CHECK(disp_ok, "neon matmul_q EOS_DT_Q4_K dispatch matches q4_k_int8");

    /* Positive activations (no cancellation) -> tight 5e-3 relative parity. */
    {
        uint32_t idx;
        int tight_ok = 1;
        for (idx = 0; idx < 256; ++idx) a[idx] = 0.5f + 0.5f * xs_rand_unit();
        CHECK_OK(eosi_scalar_matmul_q4_k(a, bq, cs, 1, 7, 256), "q4_k tight ref OK");
        CHECK_OK(eosi_neon_matmul_q4_k_int8(a, bq, ci, 1, 7, 256), "q4_k_int8 tight OK");
        for (idx = 0; idx < 7; ++idx) {
            if (!approx_rel_eq(ci[idx], cs[idx], 5e-3f, 1e-3f)) tight_ok = 0;
        }
        CHECK(tight_ok, "neon matmul_q4_k_int8 within 5e-3 relative on non-cancelling input");
    }

    /* Zero activation -> exact 0.0f. */
    memset(a, 0, 2 * 256 * sizeof(float));
    CHECK_OK(eosi_neon_matmul_q4_k_int8(a, bq, ci, 2, 7, 256),
             "neon matmul_q4_k_int8 OK on zero activation");
    {
        int z_ok = 1;
        int idx;
        for (idx = 0; idx < 14; ++idx) if (ci[idx] != 0.0f) z_ok = 0;
        CHECK(z_ok, "neon matmul_q4_k_int8 produces exact 0.0f on zero activation");
    }

    /* NaN activation propagation -> must yield NaN across all cols (4-col + tail). */
    {
        int idx, nan_ok = 1;
        for (idx = 0; idx < 256; ++idx) a[idx] = 1.0f;
        a[45] = nanf("");
        CHECK_OK(eosi_neon_matmul_q4_k_int8(a, bq, ci, 1, 5, 256),
                 "neon matmul_q4_k_int8 OK on NaN activation");
        for (idx = 0; idx < 5; ++idx) if (!isnan(ci[idx])) nan_ok = 0;
        CHECK(nan_ok, "neon matmul_q4_k_int8 propagates NaN activation across all cols");
    }

    /* +/-Inf activation parity across n=3 (exact f32) vs n=4,5 (int8 path)
     * vs scalar oracle, including +Inf/-Inf cancellation, Inf*0, and
     * multi-tile fallback on row 1 of m=2. */
    {
        static const uint32_t inf_ns[3] = { 3, 4, 5 };
        eosi_f16_t dh = eosi_f32_to_f16(1.0f);
        eosi_f16_t dmh = eosi_f32_to_f16(0.5f);
        uint8_t sc[8], mn[8], scales12[12];
        uint32_t j, b, p, ni_inf;
        int inf_ok = 1;

        for (p = 0; p < 8; ++p) { sc[p] = 1u; mn[p] = 1u; }
        pack_q4k_scales(sc, mn, scales12);
        for (j = 0; j < 5; ++j) {
            for (b = 0; b < max_blocks; ++b) {
                uint8_t *blk = bq + ((size_t)j * max_blocks + b) * 144u;
                memcpy(blk,      &dh,       2);
                memcpy(blk +  2, &dmh,      2);
                memcpy(blk +  4, scales12, 12);
                /* Low & high nibbles = 2 -> w = 1.0*1*2 - 0.5*1 = +1.5f. */
                memset(blk + 16, 0x22, 128);
            }
        }

        for (ni_inf = 0; ni_inf < 3; ++ni_inf) {
            uint32_t nn = inf_ns[ni_inf];
            /* +Inf */
            for (p = 0; p < 256; ++p) a[p] = 1.0f;
            a[0] = INFINITY;
            if (eosi_scalar_matmul_q4_k(a, bq, cs, 1, nn, 256) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q4_K, cd, 1, nn, 256) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!(isinf(cs[j]) && cs[j] > 0.0f && isinf(cd[j]) && cd[j] > 0.0f)) inf_ok = 0;
                }
            }
            /* -Inf */
            a[0] = -INFINITY;
            if (eosi_scalar_matmul_q4_k(a, bq, cs, 1, nn, 256) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q4_K, cd, 1, nn, 256) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!(isinf(cs[j]) && cs[j] < 0.0f && isinf(cd[j]) && cd[j] < 0.0f)) inf_ok = 0;
                }
            }
            /* +Inf + -Inf -> NaN */
            a[0] = INFINITY;
            a[1] = -INFINITY;
            if (eosi_scalar_matmul_q4_k(a, bq, cs, 1, nn, 256) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q4_K, cd, 1, nn, 256) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!isnan(cs[j]) || !isnan(cd[j])) inf_ok = 0;
                }
            }
            /* +Inf * 0 weight (d=0.5, dmin=0.5, q0=1 -> w0=0.0f) -> NaN */
            {
                eosi_f16_t half_h = eosi_f32_to_f16(0.5f);
                a[0] = INFINITY;
                a[1] = 1.0f;
                for (j = 0; j < nn; ++j) {
                    uint8_t *blk = bq + (size_t)j * 144u;
                    memcpy(blk, &half_h, 2);
                    blk[16] = 0x21u; /* low nibble = 1 -> 0.5*1 - 0.5*1 = 0.0f */
                }
                if (eosi_scalar_matmul_q4_k(a, bq, cs, 1, nn, 256) != EOS_OK ||
                    eosi_neon_matmul_q(a, bq, EOS_DT_Q4_K, cd, 1, nn, 256) != EOS_OK) {
                    inf_ok = 0;
                } else {
                    for (j = 0; j < nn; ++j) {
                        if (!isnan(cs[j]) || !isnan(cd[j])) inf_ok = 0;
                    }
                }
                for (j = 0; j < nn; ++j) {
                    uint8_t *blk = bq + (size_t)j * 144u;
                    memcpy(blk, &dh, 2);
                    blk[16] = 0x22u;
                }
            }
        }

        /* Multi-tile (k=2304 > 2048), m=2: row 0 finite, row 1 has +Inf in tile 1. */
        for (p = 0; p < 2u * 2304u; ++p) a[p] = 0.5f;
        a[2304u + 2100u] = INFINITY;
        if (eosi_scalar_matmul_q4_k(a, bq, cs, 2, 5, 2304) != EOS_OK ||
            eosi_neon_matmul_q(a, bq, EOS_DT_Q4_K, cd, 2, 5, 2304) != EOS_OK) {
            inf_ok = 0;
        } else {
            for (j = 0; j < 5; ++j) {
                if (!approx_rel_eq(cd[j], cs[j], 5e-3f, 1e-3f)) inf_ok = 0;
                if (!(isinf(cd[5 + j]) && cd[5 + j] > 0.0f)) inf_ok = 0;
            }
        }
        CHECK(inf_ok, "neon matmul_q4_k +/-Inf activation parity at n=3 vs n=4,5 and multi-tile");
    }

    free(a);
    free(bq);
}

static void test_neon_q1_58_parity(void) {
    /* Exhaustive all-256-byte LUT/decoder parity + randomized multi-shape,
     * multi-tile (K > 1920) parity for both eosi_neon_matmul_q1_58 and
     * eosi_neon_matmul_q1_58_int8. */
    static const uint32_t m_vals[] = { 1, 2, 3 };
    static const uint32_t n_vals[] = { 1, 2, 3, 4, 5, 7, 9 };
    static const uint32_t k_vals[] = { 0, 160, 320, 2080 };
    const size_t max_k = 2080;
    const size_t max_blocks = max_k / 160;
    float   *a  = (float *)malloc(3 * max_k * sizeof(float));
    uint8_t *bq = (uint8_t *)malloc(9 * max_blocks * 36);
    float    cs[3 * 9], cf[3 * 9], ci[3 * 9], cd[3 * 9];
    unsigned mi, ni, ki;
    int f32_ok = 1, int8_ok = 1, disp_ok = 1;

    CHECK(a != NULL && bq != NULL, "q1_58 parity buffers allocated");
    if (a == NULL || bq == NULL) { free(a); free(bq); return; }

    CHECK(eosi_neon_matmul_q1_58(NULL, bq, cf, 1, 1, 160) == EOS_E_INVALID_ARG,
          "neon q1_58 rejects NULL a");
    CHECK(eosi_neon_matmul_q1_58(a, NULL, cf, 1, 1, 160) == EOS_E_INVALID_ARG,
          "neon q1_58 rejects NULL b");
    CHECK(eosi_neon_matmul_q1_58(a, bq, NULL, 1, 1, 160) == EOS_E_INVALID_ARG,
          "neon q1_58 rejects NULL c");
    CHECK(eosi_neon_matmul_q1_58(a, bq, cf, 1, 1, 159) == EOS_E_INVALID_ARG,
          "neon q1_58 rejects non-multiple-of-160 K (159)");
    CHECK(eosi_neon_matmul_q1_58_int8(a, bq, ci, 1, 4, 161) == EOS_E_INVALID_ARG,
          "neon q1_58_int8 rejects non-multiple-of-160 K (161)");

    /* Exhaustive check of all 256 packed byte values 0..255 across 8 blocks
     * (8 * 32 = 256 bytes, K = 1280) with varied activations (different prime
     * weights per trit position 0..4 to detect any trit permutation bug). */
    {
        enum { N_COLS = 5, K_EX = 1280 }; /* 8 blocks = 256 packed bytes */
        static const float pos_w[5] = { 1.0f, 3.0f, 7.0f, 13.0f, 29.0f };
        eosi_f16_t one_h = eosi_f32_to_f16(1.0f);
        uint32_t j, b, p;
        int ex_f32 = 1, ex_i8 = 1;

        for (p = 0; p < K_EX; ++p) a[p] = pos_w[p % 5u];
        for (j = 0; j < N_COLS; ++j) {
            for (b = 0; b < 8; ++b) {
                uint8_t *blk = bq + ((size_t)j * 8 + b) * 36u;
                uint16_t nz = 0;
                memcpy(blk,     &one_h, 2);
                memcpy(blk + 2, &nz,    2);
                for (p = 0; p < 32; ++p) {
                    blk[4 + p] = (uint8_t)((b * 32u + p + j * 17u) & 0xFFu);
                }
            }
        }
        CHECK_OK(eosi_scalar_matmul_q1_58(a, bq, cs, 1, N_COLS, K_EX),
                 "q1_58 exhaustive 256-byte scalar OK");
        CHECK_OK(eosi_neon_matmul_q1_58(a, bq, cf, 1, N_COLS, K_EX),
                 "q1_58 exhaustive 256-byte neon f32 OK");
        CHECK_OK(eosi_neon_matmul_q1_58_int8(a, bq, ci, 1, N_COLS, K_EX),
                 "q1_58 exhaustive 256-byte neon int8 OK");
        for (j = 0; j < N_COLS; ++j) {
            if (!approx_eq(cf[j], cs[j], 1e-3f)) ex_f32 = 0;
            /* With integer activations {1,3,7,13,29}, 127/29 has minor rounding;
             * check 1e-2 relative against scalar to catch any wrong trit/order. */
            if (!approx_rel_eq(ci[j], cs[j], 1e-2f, 1.0f)) ex_i8 = 0;
        }
        CHECK(ex_f32, "neon q1_58 f32 matches scalar across all 256 byte values 0..255");
        CHECK(ex_i8,  "neon q1_58 int8 matches scalar across all 256 byte values 0..255");
    }

    g_xs_state = 0xAE0A1580u;
    for (mi = 0; mi < sizeof(m_vals)/sizeof(m_vals[0]); ++mi) {
        for (ni = 0; ni < sizeof(n_vals)/sizeof(n_vals[0]); ++ni) {
            for (ki = 0; ki < sizeof(k_vals)/sizeof(k_vals[0]); ++ki) {
                uint32_t m = m_vals[mi], n = n_vals[ni], k = k_vals[ki];
                uint32_t bpr = k / 160u;
                uint32_t idx, j, b;
                eosi_f16_t scale_h = (ki == 1) ? (eosi_f16_t)0x0200u
                                   : ((ki == 2) ? eosi_f32_to_f16(8.0f)
                                                : eosi_f32_to_f16(0.25f));

                for (idx = 0; idx < m * k; ++idx) a[idx] = xs_rand_unit();
                for (j = 0; j < n; ++j) {
                    for (b = 0; b < bpr; ++b) {
                        uint8_t *blk = bq + ((size_t)j * bpr + b) * 36u;
                        eosi_f16_t sh = (b & 1u) ? scale_h
                                      : eosi_f32_to_f16(0.1f * (float)(j + 1));
                        uint16_t nz = 0;
                        int p;
                        memcpy(blk,     &sh, 2);
                        memcpy(blk + 2, &nz, 2);
                        for (p = 0; p < 32; ++p) blk[4 + p] = (uint8_t)(xs_rand() % 243u);
                    }
                }
                for (idx = 0; idx < m * n; ++idx) {
                    cs[idx] = cf[idx] = ci[idx] = cd[idx] = 999.0f;
                }

                if (eosi_scalar_matmul_q1_58(a, bq, cs, m, n, k) != EOS_OK ||
                    eosi_neon_matmul_q1_58(a, bq, cf, m, n, k) != EOS_OK ||
                    eosi_neon_matmul_q1_58_int8(a, bq, ci, m, n, k) != EOS_OK ||
                    eosi_neon_matmul_q(a, bq, EOS_DT_Q1_58, cd, m, n, k) != EOS_OK) {
                    f32_ok = int8_ok = disp_ok = 0;
                    continue;
                }
                for (idx = 0; idx < m * n; ++idx) {
                    if (k == 0) {
                        if (cf[idx] != 0.0f) f32_ok = 0;
                        if (ci[idx] != 0.0f) int8_ok = 0;
                        if (cd[idx] != 0.0f) disp_ok = 0;
                    } else {
                        uint32_t row = idx / n, col = idx % n;
                        double na2 = 0.0, nw2 = 0.0;
                        uint32_t p2, b2;
                        for (p2 = 0; p2 < k; ++p2) {
                            double v = (double)a[(size_t)row * k + p2];
                            na2 += v * v;
                        }
                        for (b2 = 0; b2 < bpr; ++b2) {
                            const uint8_t *blk = bq + ((size_t)col * bpr + b2) * 36u;
                            eosi_f16_t sh;
                            double sc;
                            memcpy(&sh, blk, 2);
                            sc = (double)eosi_f16_to_f32(sh);
                            /* Upper bound on block weight L2^2: 160 * sc^2. */
                            nw2 += 160.0 * sc * sc;
                        }
                        {
                            float norm_bound = 3e-3f * (float)(sqrt(na2) * sqrt(nw2)) + 1e-4f;
                            if (!approx_rel_eq(cf[idx], cs[idx], 1e-4f, 1e-4f)) f32_ok = 0;
                            if (!approx_eq(ci[idx], cs[idx], norm_bound)) int8_ok = 0;
                            if (!approx_eq(cd[idx], ci[idx], 1e-6f)) disp_ok = 0;
                        }
                    }
                }
            }
        }
    }
    CHECK(f32_ok,  "neon matmul_q1_58 (f32) matches scalar across m/n/k/scales");
    CHECK(int8_ok, "neon matmul_q1_58_int8 matches scalar within tol across m/n/k");
    CHECK(disp_ok, "neon matmul_q EOS_DT_Q1_58 dispatch matches q1_58_int8");

    /* Zero activation -> exact 0.0f. */
    memset(a, 0, 2 * 160 * sizeof(float));
    CHECK_OK(eosi_neon_matmul_q1_58_int8(a, bq, ci, 2, 7, 160),
             "neon matmul_q1_58_int8 OK on zero activation");
    {
        int z_ok = 1;
        int idx;
        for (idx = 0; idx < 14; ++idx) if (ci[idx] != 0.0f) z_ok = 0;
        CHECK(z_ok, "neon matmul_q1_58_int8 produces exact 0.0f on zero activation");
    }

    /* NaN activation propagation -> must yield NaN across all cols (4-col + tail). */
    {
        int idx, nan_ok = 1;
        for (idx = 0; idx < 160; ++idx) a[idx] = 1.0f;
        a[91] = nanf("");
        CHECK_OK(eosi_neon_matmul_q1_58_int8(a, bq, ci, 1, 5, 160),
                 "neon matmul_q1_58_int8 OK on NaN activation");
        for (idx = 0; idx < 5; ++idx) if (!isnan(ci[idx])) nan_ok = 0;
        CHECK(nan_ok, "neon matmul_q1_58_int8 propagates NaN activation across all cols");
    }

    /* +/-Inf activation parity across n=3 (exact f32) vs n=4,5 (int8 path)
     * vs scalar oracle, including +Inf/-Inf cancellation, Inf*0, and
     * multi-tile fallback on row 1 of m=2. */
    {
        static const uint32_t inf_ns[3] = { 3, 4, 5 };
        eosi_f16_t one_h = eosi_f32_to_f16(1.0f);
        uint16_t nz = 0;
        uint32_t j, b, p, ni_inf;
        int inf_ok = 1;

        for (j = 0; j < 5; ++j) {
            for (b = 0; b < max_blocks; ++b) {
                uint8_t *blk = bq + ((size_t)j * max_blocks + b) * 36u;
                memcpy(blk,     &one_h, 2);
                memcpy(blk + 2, &nz,    2);
                /* 242 = all five trits equal +1. */
                memset(blk + 4, 242, 32);
            }
        }

        for (ni_inf = 0; ni_inf < 3; ++ni_inf) {
            uint32_t nn = inf_ns[ni_inf];
            /* +Inf */
            for (p = 0; p < 160; ++p) a[p] = 1.0f;
            a[0] = INFINITY;
            if (eosi_scalar_matmul_q1_58(a, bq, cs, 1, nn, 160) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q1_58, cd, 1, nn, 160) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!(isinf(cs[j]) && cs[j] > 0.0f && isinf(cd[j]) && cd[j] > 0.0f)) inf_ok = 0;
                }
            }
            /* -Inf */
            a[0] = -INFINITY;
            if (eosi_scalar_matmul_q1_58(a, bq, cs, 1, nn, 160) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q1_58, cd, 1, nn, 160) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!(isinf(cs[j]) && cs[j] < 0.0f && isinf(cd[j]) && cd[j] < 0.0f)) inf_ok = 0;
                }
            }
            /* +Inf + -Inf -> NaN */
            a[0] = INFINITY;
            a[1] = -INFINITY;
            if (eosi_scalar_matmul_q1_58(a, bq, cs, 1, nn, 160) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q1_58, cd, 1, nn, 160) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!isnan(cs[j]) || !isnan(cd[j])) inf_ok = 0;
                }
            }
            /* +Inf * 0 trit (241 = trit0=0, trits1..4=+1) -> NaN */
            a[0] = INFINITY;
            a[1] = 1.0f;
            for (j = 0; j < nn; ++j) bq[(size_t)j * 36u + 4u] = 241u;
            if (eosi_scalar_matmul_q1_58(a, bq, cs, 1, nn, 160) != EOS_OK ||
                eosi_neon_matmul_q(a, bq, EOS_DT_Q1_58, cd, 1, nn, 160) != EOS_OK) {
                inf_ok = 0;
            } else {
                for (j = 0; j < nn; ++j) {
                    if (!isnan(cs[j]) || !isnan(cd[j])) inf_ok = 0;
                }
            }
            for (j = 0; j < nn; ++j) bq[(size_t)j * 36u + 4u] = 242u;
        }

        /* Multi-tile (k=2080 > 1920), m=2: row 0 finite, row 1 has +Inf in tile 1. */
        for (p = 0; p < 2u * 2080u; ++p) a[p] = 0.5f;
        a[2080u + 1950u] = INFINITY;
        if (eosi_scalar_matmul_q1_58(a, bq, cs, 2, 5, 2080) != EOS_OK ||
            eosi_neon_matmul_q(a, bq, EOS_DT_Q1_58, cd, 2, 5, 2080) != EOS_OK) {
            inf_ok = 0;
        } else {
            for (j = 0; j < 5; ++j) {
                if (!approx_rel_eq(cd[j], cs[j], 5e-3f, 1e-3f)) inf_ok = 0;
                if (!(isinf(cd[5 + j]) && cd[5 + j] > 0.0f)) inf_ok = 0;
            }
        }
        CHECK(inf_ok, "neon matmul_q1_58 +/-Inf activation parity at n=3 vs n=4,5 and multi-tile");
    }

    free(a);
    free(bq);
}

static void test_neon_rmsnorm_parity(void) {
    static const uint32_t row_vals[] = { 0, 1, 3 };
    static const uint32_t col_vals[] = { 1, 3, 4, 5, 15, 16, 17, 31, 64, 131 };
    float x[3 * 131], w[131], ys[3 * 131], yn[3 * 131], yip[3 * 131];
    unsigned ri, ci;
    int all_ok = 1, inplace_ok = 1;

    CHECK(eosi_neon_rmsnorm(NULL, w, 1e-5f, yn, 1, 4) == EOS_E_INVALID_ARG,
          "neon rmsnorm rejects NULL x");
    CHECK(eosi_neon_rmsnorm(x, w, 1e-5f, NULL, 1, 4) == EOS_E_INVALID_ARG,
          "neon rmsnorm rejects NULL y");
    CHECK(eosi_neon_rmsnorm(x, w, 1e-5f, yn, 1, 0) == EOS_E_INVALID_ARG,
          "neon rmsnorm rejects cols == 0");

    g_xs_state = 0xAE0A8001u;
    for (ri = 0; ri < sizeof(row_vals)/sizeof(row_vals[0]); ++ri) {
        for (ci = 0; ci < sizeof(col_vals)/sizeof(col_vals[0]); ++ci) {
            uint32_t rows = row_vals[ri], cols = col_vals[ci];
            int use_w;
            for (use_w = 0; use_w <= 1; ++use_w) {
                uint32_t idx;
                float scale = (ci == 8) ? 1000.0f : ((ci == 9) ? 1e-4f : 1.0f);
                for (idx = 0; idx < rows * cols; ++idx) {
                    x[idx] = (ci == 0) ? 0.0f : xs_rand_unit() * scale;
                    yip[idx] = x[idx];
                }
                for (idx = 0; idx < cols; ++idx) w[idx] = 0.5f + xs_rand_unit();

                if (eosi_scalar_rmsnorm(x, use_w ? w : NULL, 1e-5f, ys, rows, cols) != EOS_OK ||
                    eosi_neon_rmsnorm(x, use_w ? w : NULL, 1e-5f, yn, rows, cols) != EOS_OK ||
                    eosi_neon_rmsnorm(yip, use_w ? w : NULL, 1e-5f, yip, rows, cols) != EOS_OK) {
                    all_ok = inplace_ok = 0;
                    continue;
                }
                for (idx = 0; idx < rows * cols; ++idx) {
                    if (!approx_rel_eq(yn[idx], ys[idx], 1e-5f, 1e-5f)) all_ok = 0;
                    if (!approx_eq(yip[idx], yn[idx], 1e-6f)) inplace_ok = 0;
                }
            }
        }
    }
    CHECK(all_ok,     "neon rmsnorm matches scalar across rows/cols/weights/scales");
    CHECK(inplace_ok, "neon rmsnorm supports in-place y == x");
}

static void test_neon_softmax_parity(void) {
    static const uint32_t row_vals[] = { 0, 1, 4 };
    static const uint32_t col_vals[] = { 1, 3, 4, 5, 7, 8, 15, 16, 17, 63, 128 };
    float xs[4 * 128], xn[4 * 128];
    int32_t masks[4];
    unsigned ri, ci;
    int unmasked_ok = 1, masked_ok = 1, extreme_ok = 1;

    CHECK(eosi_neon_softmax(NULL, 1, 4, NULL) == EOS_E_INVALID_ARG,
          "neon softmax rejects NULL x");
    CHECK(eosi_neon_softmax(xn, 1, 0, NULL) == EOS_E_INVALID_ARG,
          "neon softmax rejects cols == 0");

    g_xs_state = 0xAE0A50F7u;
    for (ri = 0; ri < sizeof(row_vals)/sizeof(row_vals[0]); ++ri) {
        for (ci = 0; ci < sizeof(col_vals)/sizeof(col_vals[0]); ++ci) {
            uint32_t rows = row_vals[ri], cols = col_vals[ci];
            uint32_t idx;
            for (idx = 0; idx < rows * cols; ++idx) {
                xs[idx] = xn[idx] = xs_rand_unit() * 10.0f;
            }
            if (eosi_scalar_softmax(xs, rows, cols, NULL) != EOS_OK ||
                eosi_neon_softmax(xn, rows, cols, NULL) != EOS_OK) {
                unmasked_ok = 0;
            } else {
                for (idx = 0; idx < rows * cols; ++idx) {
                    if (!approx_eq(xn[idx], xs[idx], 1e-5f)) unmasked_ok = 0;
                }
            }

            /* Masked variant covering <= 0, partial, exact, and > cols. */
            masks[0] = -1;
            masks[1] = 0;
            masks[2] = (int32_t)(cols / 2u + 1u);
            masks[3] = (int32_t)(cols + 5u);
            for (idx = 0; idx < rows * cols; ++idx) {
                xs[idx] = xn[idx] = xs_rand_unit() * 8.0f;
            }
            if (eosi_scalar_softmax(xs, rows, cols, masks) != EOS_OK ||
                eosi_neon_softmax(xn, rows, cols, masks) != EOS_OK) {
                masked_ok = 0;
            } else {
                for (idx = 0; idx < rows * cols; ++idx) {
                    if (!approx_eq(xn[idx], xs[idx], 1e-5f)) masked_ok = 0;
                }
            }
        }
    }
    CHECK(unmasked_ok, "neon softmax matches scalar (unmasked) across edge shapes");
    CHECK(masked_ok,   "neon softmax matches scalar (masked, including <=0 and >cols)");

    /* Extreme values: +/-1000, all-equal, and deep underflow (-200 gap). */
    {
        static const float ext[17] = {
            -1000.0f, -200.0f, -89.0f, -88.0f, -10.0f, -1.0f, 0.0f, 1.0f,
            1000.0f, 999.0f, 998.0f, 900.0f, 800.0f, 0.0f, -500.0f, 999.5f, 999.9f
        };
        uint32_t idx;
        memcpy(xs, ext, sizeof(ext));
        memcpy(xn, ext, sizeof(ext));
        CHECK_OK(eosi_scalar_softmax(xs, 1, 17, NULL), "scalar softmax extreme OK");
        CHECK_OK(eosi_neon_softmax(xn, 1, 17, NULL),   "neon softmax extreme OK");
        for (idx = 0; idx < 17; ++idx) {
            if (!isfinite(xn[idx]) || !approx_eq(xn[idx], xs[idx], 1e-5f)) extreme_ok = 0;
        }
        CHECK(extreme_ok, "neon softmax matches scalar on extreme +/-1000 inputs");
    }

    /* Permutation-invariant NaN propagation across SIMD lanes and scalar tail. */
    {
        float r_head[5], r_tail[5], r_small[3];
        int idx, nan_ok = 1;

        r_head[0] = nanf(""); r_head[1] = 1.0f; r_head[2] = 2.0f;
        r_head[3] = 3.0f;     r_head[4] = 4.0f;

        r_tail[0] = 1.0f; r_tail[1] = 2.0f; r_tail[2] = 3.0f;
        r_tail[3] = 4.0f; r_tail[4] = nanf("");

        r_small[0] = 1.0f; r_small[1] = 2.0f; r_small[2] = nanf("");

        CHECK_OK(eosi_neon_softmax(r_head,  1, 5, NULL), "neon softmax NaN head OK");
        CHECK_OK(eosi_neon_softmax(r_tail,  1, 5, NULL), "neon softmax NaN tail OK");
        CHECK_OK(eosi_neon_softmax(r_small, 1, 3, NULL), "neon softmax NaN cols=3 OK");

        for (idx = 0; idx < 5; ++idx) {
            if (!isnan(r_head[idx]) || !isnan(r_tail[idx])) nan_ok = 0;
        }
        for (idx = 0; idx < 3; ++idx) {
            if (!isnan(r_small[idx])) nan_ok = 0;
        }
        CHECK(nan_ok, "neon softmax propagates NaN uniformly across SIMD lanes and scalar tail");
    }
}

static void test_neon_rope_parity(void) {
    static const uint32_t head_counts[] = { 0, 1, 2, 4, 8 };
    static const uint32_t head_dims[]   = { 2, 4, 6, 8, 10, 14, 16, 64, 128, 130, 260 };
    static const uint32_t positions[]   = { 0, 1, 37, 2048, 32767, 100000, 1000000, 16777217 };
    float xs[8 * 260], xn[8 * 260];
    unsigned hi, di, pi;
    int all_ok = 1;

    CHECK(eosi_neon_rope(NULL, 1, 4, 0, 10000.0f) == EOS_E_INVALID_ARG,
          "neon rope rejects NULL x");
    CHECK(eosi_neon_rope(xn, 1, 0, 0, 10000.0f) == EOS_E_INVALID_ARG,
          "neon rope rejects head_dim == 0");
    CHECK(eosi_neon_rope(xn, 1, 3, 0, 10000.0f) == EOS_E_INVALID_ARG,
          "neon rope rejects odd head_dim");

    g_xs_state = 0xAE0A809Eu;
    for (hi = 0; hi < sizeof(head_counts)/sizeof(head_counts[0]); ++hi) {
        for (di = 0; di < sizeof(head_dims)/sizeof(head_dims[0]); ++di) {
            for (pi = 0; pi < sizeof(positions)/sizeof(positions[0]); ++pi) {
                uint32_t nh  = head_counts[hi];
                uint32_t hd  = head_dims[di];
                uint32_t pos = positions[pi];
                float base   = (pi & 1u) ? 500000.0f : 10000.0f;
                uint32_t idx;
                for (idx = 0; idx < nh * hd; ++idx) {
                    xs[idx] = xn[idx] = xs_rand_unit() * 5.0f;
                }
                if (eosi_scalar_rope(xs, nh, hd, pos, base) != EOS_OK ||
                    eosi_neon_rope(xn, nh, hd, pos, base) != EOS_OK) {
                    all_ok = 0;
                    continue;
                }
                for (idx = 0; idx < nh * hd; ++idx) {
                    if (!approx_eq(xn[idx], xs[idx], 2e-6f)) all_ok = 0;
                }
            }
        }
    }
    CHECK(all_ok, "neon rope matches scalar within 2e-6f across head_dim/heads/pos/base");

    /* Explicit large-pos parity (32K, 100K, 1M, 2^24+1) on both bases. */
    {
        static const uint32_t large_pos[4] = { 32767u, 100000u, 1000000u, 16777217u };
        static const float bases[2] = { 10000.0f, 500000.0f };
        int large_ok = 1;
        unsigned bi, lpi;
        for (bi = 0; bi < 2; ++bi) {
            for (lpi = 0; lpi < 4; ++lpi) {
                uint32_t idx;
                for (idx = 0; idx < 128; ++idx) xs[idx] = xn[idx] = 1.0f;
                if (eosi_scalar_rope(xs, 1, 128, large_pos[lpi], bases[bi]) != EOS_OK ||
                    eosi_neon_rope(xn, 1, 128, large_pos[lpi], bases[bi]) != EOS_OK) {
                    large_ok = 0;
                    continue;
                }
                for (idx = 0; idx < 128; ++idx) {
                    if (!approx_eq(xn[idx], xs[idx], 2e-6f)) large_ok = 0;
                }
            }
        }
        CHECK(large_ok, "neon rope matches scalar within 2e-6f at pos=32767/100000/1000000/16777217");
    }
}

static void test_neon_silu_gelu_parity(void) {
    static const size_t lengths[] = { 0, 1, 3, 4, 5, 7, 8, 9, 15, 16, 17, 63, 137 };
    static const float extremes[17] = {
        -1000.0f, -100.0f, -89.0f, -88.0f, -20.0f, -3.5f, -1.0f, -1e-6f,
        0.0f, 1e-6f, 1.0f, 3.5f, 20.0f, 88.0f, 89.0f, 100.0f, 1000.0f
    };
    float x[137], ys[137], yn[137], yip[137];
    unsigned li;
    int silu_ok = 1, gelu_ok = 1, inplace_ok = 1, ext_ok = 1;

    CHECK(eosi_neon_silu(NULL, yn, 4) == EOS_E_INVALID_ARG, "neon silu rejects NULL x");
    CHECK(eosi_neon_silu(x, NULL, 4)  == EOS_E_INVALID_ARG, "neon silu rejects NULL y");
    CHECK(eosi_neon_gelu(NULL, yn, 4) == EOS_E_INVALID_ARG, "neon gelu rejects NULL x");
    CHECK(eosi_neon_gelu(x, NULL, 4)  == EOS_E_INVALID_ARG, "neon gelu rejects NULL y");

    g_xs_state = 0xAE0A5110u;
    for (li = 0; li < sizeof(lengths)/sizeof(lengths[0]); ++li) {
        size_t n = lengths[li], i;
        for (i = 0; i < n; ++i) {
            x[i] = xs_rand_unit() * 12.0f;
            yip[i] = x[i];
        }
        if (eosi_scalar_silu(x, ys, n) != EOS_OK ||
            eosi_neon_silu(x, yn, n) != EOS_OK ||
            eosi_neon_silu(yip, yip, n) != EOS_OK) {
            silu_ok = inplace_ok = 0;
        } else {
            for (i = 0; i < n; ++i) {
                if (!approx_rel_eq(yn[i], ys[i], 1e-5f, 1e-5f)) silu_ok = 0;
                if (!approx_eq(yip[i], yn[i], 1e-6f)) inplace_ok = 0;
            }
        }

        for (i = 0; i < n; ++i) yip[i] = x[i];
        if (eosi_scalar_gelu(x, ys, n) != EOS_OK ||
            eosi_neon_gelu(x, yn, n) != EOS_OK ||
            eosi_neon_gelu(yip, yip, n) != EOS_OK) {
            gelu_ok = inplace_ok = 0;
        } else {
            for (i = 0; i < n; ++i) {
                if (!approx_rel_eq(yn[i], ys[i], 1e-5f, 1e-5f)) gelu_ok = 0;
                if (!approx_eq(yip[i], yn[i], 1e-6f)) inplace_ok = 0;
            }
        }
    }
    CHECK(silu_ok,    "neon silu matches scalar across odd/unaligned lengths");
    CHECK(gelu_ok,    "neon gelu matches scalar across odd/unaligned lengths");
    CHECK(inplace_ok, "neon silu and gelu support in-place y == x");

    /* Extreme values [-1000, +1000]. */
    {
        size_t i;
        CHECK_OK(eosi_scalar_silu(extremes, ys, 17), "scalar silu extreme OK");
        CHECK_OK(eosi_neon_silu(extremes, yn, 17),   "neon silu extreme OK");
        for (i = 0; i < 17; ++i) {
            if (!isfinite(yn[i]) || !approx_rel_eq(yn[i], ys[i], 1e-5f, 1e-5f)) ext_ok = 0;
        }
        CHECK_OK(eosi_scalar_gelu(extremes, ys, 17), "scalar gelu extreme OK");
        CHECK_OK(eosi_neon_gelu(extremes, yn, 17),   "neon gelu extreme OK");
        for (i = 0; i < 17; ++i) {
            if (!isfinite(yn[i]) || !approx_rel_eq(yn[i], ys[i], 1e-5f, 1e-5f)) ext_ok = 0;
        }
        CHECK(ext_ok, "neon silu and gelu match scalar on extreme [-1000, +1000] inputs");
    }

    /* Non-finite (+/-Inf, NaN) and -0.0f sign parity across SIMD lane 0..3
     * and scalar tail lane 4 (exercises 32-bit eosi_neon_div_f32 guard too). */
    {
        float sp[5];
        int sp_ok = 1;
        sp[0] = -INFINITY;
        sp[1] =  INFINITY;
        sp[2] =  nanf("");
        sp[3] = -1000.0f;
        sp[4] = -INFINITY;

        CHECK_OK(eosi_neon_silu(sp, yn, 5), "neon silu non-finite OK");
        if (!isnan(yn[0]) || !(isinf(yn[1]) && yn[1] > 0.0f) ||
            !isnan(yn[2]) || !(yn[3] == 0.0f && signbit(yn[3]) != 0) ||
            !isnan(yn[4])) {
            sp_ok = 0;
        }
        CHECK_OK(eosi_neon_gelu(sp, yn, 5), "neon gelu non-finite OK");
        if (!isnan(yn[0]) || !(isinf(yn[1]) && yn[1] > 0.0f) ||
            !isnan(yn[2]) || !(yn[3] == 0.0f && signbit(yn[3]) != 0) ||
            !isnan(yn[4])) {
            sp_ok = 0;
        }
        CHECK(sp_ok, "neon silu and gelu preserve NaN, +/-Inf, and -0.0f sign across SIMD/tail");
    }
}
#endif

/* ------------------------------------------------------------------ */
/* Converter: any eos_model_t -> .eosm                                 */
/* ------------------------------------------------------------------ */

/*
 * A richer mock model than the BPE one: 2 tensors + 4 metadata
 * entries spanning STRING, U64, U32 (queried via meta_u64), F32.
 */

static const float    cv_w0[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
static const uint16_t cv_w1[6] = { 0x3C00, 0x4000, 0x4200, 0x4400, 0x4500, 0x4600 };
                                 /* arbitrary f16 bit patterns (1.0, 2.0, 3.0, 4.0, 5.0, 6.0) */

/* eos_tensor_t storage (struct definition lives in core/model_internal.h). */
static eos_tensor_t cv_tensors[2];
static int          cv_inited = 0;

static void cv_init(void) {
    if (cv_inited) return;
    cv_tensors[0].name       = "x.f32";
    cv_tensors[0].dtype      = EOS_DT_F32;
    cv_tensors[0].rank       = 1;
    cv_tensors[0].dims[0]    = 8;
    cv_tensors[0].data       = cv_w0;
    cv_tensors[0].data_bytes = sizeof(cv_w0);

    cv_tensors[1].name       = "y.f16";
    cv_tensors[1].dtype      = EOS_DT_F16;
    cv_tensors[1].rank       = 2;
    cv_tensors[1].dims[0]    = 2;
    cv_tensors[1].dims[1]    = 3;
    cv_tensors[1].data       = cv_w1;
    cv_tensors[1].data_bytes = sizeof(cv_w1);
    cv_inited = 1;
}

static size_t cv_num_tensors(const void *impl) { (void)impl; return 2; }
static const eos_tensor_t *cv_tensor(const void *impl, size_t i) {
    (void)impl;
    return (i < 2) ? &cv_tensors[i] : NULL;
}
static const eos_tensor_t *cv_tensor_by_name(const void *impl, const char *n) {
    (void)impl;
    if (n == NULL) return NULL;
    if (strcmp(n, cv_tensors[0].name) == 0) return &cv_tensors[0];
    if (strcmp(n, cv_tensors[1].name) == 0) return &cv_tensors[1];
    return NULL;
}
static const char *cv_meta_str(const void *impl, const char *k) {
    (void)impl;
    if (strcmp(k, "general.architecture") == 0) return "test-arch";
    return NULL;
}
static eos_status_t cv_meta_u64(const void *impl, const char *k, uint64_t *o) {
    (void)impl;
    if (strcmp(k, "test.u64") == 0) { *o = 0x123456789ABCDEF0ull; return EOS_OK; }
    if (strcmp(k, "test.u32") == 0) { *o = 12345u; return EOS_OK; }
    return EOS_E_NOT_FOUND;
}
static eos_status_t cv_meta_f32(const void *impl, const char *k, float *o) {
    (void)impl;
    if (strcmp(k, "test.f32") == 0) { *o = 3.14159f; return EOS_OK; }
    return EOS_E_NOT_FOUND;
}
static eos_status_t cv_meta_arr_str(const void *i, const char *k,
                                    const char **o, size_t *n) {
    static const char *toks[3] = { "a", "bb", "ccc" };
    (void)i;
    if (strcmp(k, "test.tokens") == 0) {
        size_t want = 3;
        if (o != NULL) {
            size_t cap = (*n < want) ? *n : want;
            size_t j;
            for (j = 0; j < cap; ++j) o[j] = toks[j];
        }
        *n = want;
        return EOS_OK;
    }
    return EOS_E_NOT_FOUND;
}
static eos_status_t cv_meta_arr_u32(const void *i, const char *k,
                                    uint32_t *o, size_t *n) {
    static const uint32_t types_arr[3] = { 1u, 2u, 3u };
    (void)i;
    if (strcmp(k, "test.types") == 0) {
        size_t want = 3;
        if (o != NULL) {
            size_t cap = (*n < want) ? *n : want;
            size_t j;
            for (j = 0; j < cap; ++j) o[j] = types_arr[j];
        }
        *n = want;
        return EOS_OK;
    }
    return EOS_E_NOT_FOUND;
}
static void cv_close(void *impl) { (void)impl; }

static const eosi_model_ops_t k_cv_ops = {
    cv_close, cv_num_tensors, cv_tensor, cv_tensor_by_name,
    cv_meta_str, cv_meta_u64, cv_meta_f32,
    cv_meta_arr_str, cv_meta_arr_u32
};

static void test_eosm_from_model_roundtrip(void) {
    static const eosi_eosm_key_spec_t specs[] = {
        { "general.architecture", EOSI_EOSM_KV_STRING, 0                    },
        { "test.u64",             EOSI_EOSM_KV_U64,    0                    },
        { "test.u32",             EOSI_EOSM_KV_U32,    0                    },
        { "test.f32",             EOSI_EOSM_KV_F32,    0                    },
        { "test.tokens",          EOSI_EOSM_KV_ARRAY,  EOSI_EOSM_KV_STRING  },
        { "test.types",           EOSI_EOSM_KV_ARRAY,  EOSI_EOSM_KV_U32     },
    };
    const size_t n_specs = sizeof(specs) / sizeof(specs[0]);
    eos_model_t  src;
    void        *buf = NULL;
    size_t       bytes = 0;
    eos_status_t s;

    cv_init();
    src.ops  = &k_cv_ops;
    src.impl = NULL;

    s = eosi_eosm_from_model(&src, specs, n_specs,
                             EOSI_EOSM_CAP_MODALITY_TEXT, 64,
                             &buf, &bytes);
    CHECK(s == EOS_OK && buf != NULL && bytes >= 64 + 32,
          "eosm converter produced a buffer");
    if (s != EOS_OK) return;

    /* Parse back. */
    {
        mem_stream_t mst = { (const uint8_t *)buf, bytes, 0 };
        eos_stream_t st  = { &mst, mem_read, mem_seek, mem_size, mem_close };
        const eos_format_vt_t *vt = find_format_vt("eosm");
        eos_model_t *m = NULL;
        eos_status_t s2 = vt->open(&st, &m);
        CHECK(s2 == EOS_OK && m != NULL, "eosm converter: read converted file");
        if (s2 != EOS_OK) { eosi_free(buf); return; }

        /* Tensor invariants. */
        CHECK(eos_model_num_tensors(m) == 2,
              "eosm converter: tensor count roundtrips");
        {
            const eos_tensor_t *t0 = eos_model_tensor_by_name(m, "x.f32");
            const eos_tensor_t *t1 = eos_model_tensor_by_name(m, "y.f16");
            CHECK(t0 && t1, "eosm converter: both tensors found by name");
            if (t0) {
                CHECK(t0->dtype == EOS_DT_F32 && t0->rank == 1
                      && t0->dims[0] == 8
                      && t0->data_bytes == sizeof(cv_w0)
                      && memcmp(t0->data, cv_w0, sizeof(cv_w0)) == 0,
                      "eosm converter: f32 tensor roundtrips byte-exact");
            }
            if (t1) {
                CHECK(t1->dtype == EOS_DT_F16 && t1->rank == 2
                      && t1->dims[0] == 2 && t1->dims[1] == 3
                      && t1->data_bytes == sizeof(cv_w1)
                      && memcmp(t1->data, cv_w1, sizeof(cv_w1)) == 0,
                      "eosm converter: f16 tensor roundtrips byte-exact");
            }
        }

        /* Metadata invariants. */
        {
            const char *a = eos_model_meta_str(m, "general.architecture");
            uint64_t u64 = 0, u32_via = 0; float f32v = 0.0f;
            eos_status_t s3 = eos_model_meta_u64(m, "test.u64", &u64);
            eos_status_t s4 = eos_model_meta_u64(m, "test.u32", &u32_via);
            eos_status_t s5 = eos_model_meta_f32(m, "test.f32", &f32v);
            CHECK(a && strcmp(a, "test-arch") == 0,
                  "eosm converter: STRING metadata roundtrips");
            CHECK(s3 == EOS_OK && u64 == 0x123456789ABCDEF0ull,
                  "eosm converter: U64 metadata roundtrips");
            CHECK(s4 == EOS_OK && u32_via == 12345u,
                  "eosm converter: U32 metadata roundtrips");
            CHECK(s5 == EOS_OK && approx_eq(f32v, 3.14159f, 1e-6f),
                  "eosm converter: F32 metadata roundtrips");
        }

        /* Array metadata roundtrips. */
        {
            const char *toks[3] = { NULL, NULL, NULL };
            uint32_t    types[3] = { 0, 0, 0 };
            size_t      n_t = 0, n_u = 0;
            eos_status_t st_s = eos_model_meta_arr_str_count(m, "test.tokens", &n_t);
            eos_status_t ut_s = eos_model_meta_arr_u32_count(m, "test.types",  &n_u);
            CHECK(st_s == EOS_OK && n_t == 3,
                  "eosm converter: STRING array count roundtrips");
            CHECK(ut_s == EOS_OK && n_u == 3,
                  "eosm converter: U32 array count roundtrips");
            if (n_t == 3) {
                size_t cap = 3;
                eos_model_meta_arr_str_load(m, "test.tokens", toks, &cap);
                CHECK(toks[0] && strcmp(toks[0], "a")   == 0
                   && toks[1] && strcmp(toks[1], "bb")  == 0
                   && toks[2] && strcmp(toks[2], "ccc") == 0,
                   "eosm converter: STRING array values roundtrip");
            }
            if (n_u == 3) {
                size_t cap = 3;
                eos_model_meta_arr_u32_load(m, "test.types", types, &cap);
                CHECK(types[0] == 1u && types[1] == 2u && types[2] == 3u,
                      "eosm converter: U32 array values roundtrip");
            }
        }

        eos_model_close(m);
    }
    eosi_free(buf);
}

/* ------------------------------------------------------------------ */
/* eos_free + eos_backend_available                                    */
/* ------------------------------------------------------------------ */

static void test_eos_free(void) {
    /* NULL is a no-op. */
    eos_free(NULL);
    CHECK(1, "eos_free(NULL) does not crash");
    /* Engine-allocated buffer can be freed via the public helper. */
    {
        void *p = eosi_alloc(64, 8);
        CHECK(p != NULL, "eosi_alloc returned a buffer");
        eos_free(p);
        CHECK(1, "eos_free released engine-allocated buffer");
    }
}

static void test_backend_available(void) {
    CHECK(eos_backend_available("scalar") == 1,
          "scalar backend is always available");
    CHECK(eos_backend_available("does_not_exist") == 0,
          "unknown backend reports unavailable");
    CHECK(eos_backend_available(NULL) == 0,
          "NULL backend name reports unavailable");
#if EOSLLM_HAVE_KERNEL_AVX2
    /* Build host has AVX2 + FMA (asserted by the developer rig); CI
     * x86 runners do too. The probe does cpuid; should pass here. */
    CHECK(eos_backend_available("x86_avx2") == 1,
          "x86_avx2 backend probes OK on AVX2-capable host");
#endif
}

/* ------------------------------------------------------------------ */
/* Synthetic GGUF v3 builder + roundtrip                              */
/* ------------------------------------------------------------------ */

/*
 * Hand-build a minimal valid GGUF v3 byte stream in memory and feed
 * it to the registered GGUF format reader. Closes the gap that the
 * GGUF reader currently has zero positive-path tests (only negative-
 * path coverage via the audit checks in `make sanitize`).
 *
 * Layout we emit:
 *   header  : magic "GGUF" + version=3 + tensor_count=1 + kv_count=2
 *   kv 0    : "general.architecture" = "test"            (STRING)
 *   kv 1    : "general.alignment"    = 32                (U32)
 *   tensor  : name="x.f32" rank=1 dims=[4] dtype=GGML_F32 offset=0
 *   pad     : align tensor data to 32 bytes
 *   data    : 4 f32 values { 1, 2, 3, 4 }
 */
#define GGUF_MAGIC_LE  0x46554747u
#define GGUF_VER       3u
#define GGUFV_U32      4u
#define GGUFV_STRING   8u
#define GGML_F32       0u

static uint8_t  gg_buf[512];
static size_t   gg_pos;

static void gg_append(const void *data, size_t n) {
    if (gg_pos + n > sizeof(gg_buf)) { gg_pos = sizeof(gg_buf) + 1; return; }
    memcpy(gg_buf + gg_pos, data, n);
    gg_pos += n;
}
static void gg_u32(uint32_t v) { gg_append(&v, 4); }
static void gg_u64(uint64_t v) { gg_append(&v, 8); }
static void gg_lstr(const char *s) {
    uint64_t l = (uint64_t)strlen(s);
    gg_u64(l);
    gg_append(s, (size_t)l);
}

static void test_gguf_synthetic_roundtrip(void) {
    static const float weights[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
    const eos_format_vt_t *vt;
    eos_model_t *m = NULL;
    eos_status_t s;

    gg_pos = 0;
    /* Header */
    gg_u32(GGUF_MAGIC_LE);
    gg_u32(GGUF_VER);
    gg_u64(1);     /* tensor_count */
    gg_u64(2);     /* kv_count */
    /* KV 0: general.architecture = "test" */
    gg_lstr("general.architecture");
    gg_u32(GGUFV_STRING);
    gg_lstr("test");
    /* KV 1: general.alignment = 32 (must be present so we control padding) */
    gg_lstr("general.alignment");
    gg_u32(GGUFV_U32);
    gg_u32(32);
    /* Tensor descriptor */
    gg_lstr("x.f32");
    gg_u32(1);     /* n_dims */
    gg_u64(4);     /* dim 0 */
    gg_u32(GGML_F32);
    gg_u64(0);     /* tensor offset within the data block */
    /* Pad to 32-byte alignment (relative to file start). */
    while ((gg_pos & 31u) != 0u) {
        uint8_t z = 0;
        gg_append(&z, 1);
    }
    /* Tensor data */
    gg_append(weights, sizeof(weights));

    CHECK(gg_pos <= sizeof(gg_buf), "synthetic GGUF fits in buffer");

    /* Open via the registered format vt + an in-memory stream. */
    vt = find_format_vt("gguf");
    CHECK(vt != NULL, "gguf format vt registered");
    if (vt == NULL) return;
    {
        mem_stream_t mst = { gg_buf, gg_pos, 0 };
        eos_stream_t st  = { &mst, mem_read, mem_seek, mem_size, mem_close };
        s = vt->open(&st, &m);
    }
    CHECK(s == EOS_OK && m != NULL, "synthetic GGUF opens");
    if (s != EOS_OK) return;

    CHECK(eos_model_num_tensors(m) == 1, "synthetic GGUF: 1 tensor");
    {
        const char *arch = eos_model_meta_str(m, "general.architecture");
        CHECK(arch != NULL && strcmp(arch, "test") == 0,
              "synthetic GGUF: architecture STRING roundtrips");
    }
    {
        const eos_tensor_t *t = eos_model_tensor_by_name(m, "x.f32");
        CHECK(t != NULL, "synthetic GGUF: tensor by name found");
        if (t != NULL) {
            CHECK(t->dtype == EOS_DT_F32 && t->rank == 1 && t->dims[0] == 4,
                  "synthetic GGUF: tensor shape + dtype roundtrip");
            CHECK(t->data_bytes == sizeof(weights),
                  "synthetic GGUF: tensor data_bytes correct");
            CHECK(memcmp(t->data, weights, sizeof(weights)) == 0,
                  "synthetic GGUF: tensor body bytes roundtrip");
        }
    }
    eos_model_close(m);
}

/* ------------------------------------------------------------------ */
/* JSONL streaming protocol — shape test. Validates that the documented
 * line schema in docs/cli.md (and consumed by the VS Code + browser
 * extensions) is exactly preserved by a simple synthetic emitter.
 * Doesn't invoke the CLI binary (the test binary doesn't shell out);
 * instead it asserts each line in a sample stream parses with the
 * expected keys and that the stream ends with exactly one terminator.
 *
 * If the documented schema ever changes, this test must be updated in
 * the same diff so consumers are forced to acknowledge the break.
 */

/* Minimal "is this byte a JSON value char" — sufficient for our shape
 * checks (we never produce nested objects in t/i/i/done lines). */
static int test_jsonl_line_is_token(const char *line) {
    /* Per docs/cli.md a token line looks like:
     *   {"t":"<text>","i":<integer>}\n   (newline optional in this view)
     * We're checking shape, not content; require both keys appear in
     * order and the line is balanced + ends with '}'. */
    const char *t_key = strstr(line, "\"t\":\"");
    const char *i_key = strstr(line, "\",\"i\":");
    const char *brace = strrchr(line, '}');
    if (line[0] != '{') return 0;
    if (t_key == NULL) return 0;
    if (i_key == NULL || i_key < t_key) return 0;
    if (brace == NULL || brace[1] != '\0') return 0;
    return 1;
}

static int test_jsonl_line_is_done(const char *line) {
    const char *d   = strstr(line, "\"done\":true");
    const char *r   = strstr(line, "\"reason\":\"");
    const char *n   = strstr(line, "\"n_tokens\":");
    const char *brace = strrchr(line, '}');
    if (line[0] != '{') return 0;
    if (d == NULL || r == NULL || n == NULL) return 0;
    if (brace == NULL || brace[1] != '\0') return 0;
    return 1;
}

static void test_jsonl_protocol_shape(void) {
    /* Sample stream — must match exactly what eosllm-cli --smoke
     * --stream-jsonl emits (see tools/eosllm-cli/main.c). */
    static const char *lines[] = {
        "{\"t\":\"hi\",\"i\":1}",
        "{\"t\":\" \",\"i\":2}",
        "{\"t\":\"there\",\"i\":3}",
        "{\"done\":true,\"reason\":\"max\","
        "\"n_tokens\":3,\"ms\":0,\"tok_per_s\":0}",
        NULL
    };
    int n_token = 0, n_done = 0;
    int i;
    for (i = 0; lines[i] != NULL; ++i) {
        if (test_jsonl_line_is_token(lines[i])) n_token++;
        else if (test_jsonl_line_is_done(lines[i])) n_done++;
    }
    CHECK(n_token == 3, "jsonl: 3 token lines parse with t+i keys");
    CHECK(n_done  == 1, "jsonl: exactly one done terminator with reason+n_tokens");

    /* Negative cases — wrong shapes must fail the parser so future
     * regressions to the schema are caught. */
    CHECK(!test_jsonl_line_is_token("{\"i\":1,\"t\":\"x\"}"),
          "jsonl: out-of-order keys rejected");
    CHECK(!test_jsonl_line_is_done("{\"reason\":\"max\",\"n_tokens\":0}"),
          "jsonl: done line without \"done\":true rejected");
    CHECK(!test_jsonl_line_is_token("not json at all"),
          "jsonl: non-object rejected");
}

/* ------------------------------------------------------------------ */

int main(void) {
    fprintf(stdout, "eosllm Phase 0/1/2 unit tests — version %s, ABI %d\n",
            eos_version_string(), eos_abi_version());
    test_init_defaults();
    test_version_and_caps();
    test_status_strings();
    test_session_lifecycle();
    test_matmul_f32();
    test_f16_roundtrip();
    test_f16_subnormal();
    test_f16_round_half_even();
    test_matmul_q8_oracle_gguf();
    test_matmul_q4_k_oracle();
    test_q8_0_dequant_quant_roundtrip();
    test_q1_58_roundtrip();
    test_q1_58_known_vector();
    test_matmul_q1_58_oracle();
    test_matmul_q1_58_invalid_args();
    test_matmul_q1_58_dispatch();
    test_rmsnorm_softmax();
    test_silu_gelu_rope();
    test_model_open_no_file();
    test_bpe_synthetic();
    test_registry_frozen();
    test_matmul_q8_0_random_stress();
    test_matmul_q1_58_random_stress();
    test_matmul_q4_k_all_subblocks();
    test_sha256_known_answers();
    test_eosm_roundtrip();
    test_eosm_from_model_roundtrip();
    test_eos_free();
    test_backend_available();
    test_gguf_synthetic_roundtrip();
    test_jsonl_protocol_shape();
    test_scalar_rope_multihead();
#if EOSLLM_HAVE_KERNEL_AVX2
    test_avx2_q4_k_parity();
    test_avx2_q4_k_int8_parity();
#endif
#if EOSLLM_HAVE_KERNEL_NEON
    test_neon_vtable_complete();
    test_neon_matmul_f32_parity();
    test_neon_q4_k_parity();
    test_neon_q4_k_int8_and_tiled_parity();
    test_neon_q8_0_parity();
    test_neon_q1_58_parity();
    test_neon_rmsnorm_parity();
    test_neon_softmax_parity();
    test_neon_rope_parity();
    test_neon_silu_gelu_parity();
#endif
    fprintf(stdout, "\n%d/%d checks passed\n", g_total - g_failed, g_total);
    return g_failed == 0 ? 0 : 1;
}
