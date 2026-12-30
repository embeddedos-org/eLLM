/*
 * src/kernels/neon/neon_internal.h — internal entry points for the
 * NEON-accelerated kernels. Mirrors src/kernels/avx2/avx2_internal.h.
 */
#ifndef EOSI_KERNELS_NEON_INTERNAL_H
#define EOSI_KERNELS_NEON_INTERNAL_H
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "eosllm/eosllm.h"
#include "eosllm/tensor.h"

#if EOSLLM_HAVE_KERNEL_NEON

eos_status_t eosi_neon_matmul_q4_k(const float *a, const void *b_q4,
                                   float *c,
                                   uint32_t m, uint32_t n, uint32_t k);

eos_status_t eosi_neon_matmul_q4_k_int8(const float *a, const void *b_q4,
                                        float *c,
                                        uint32_t m, uint32_t n, uint32_t k);

eos_status_t eosi_neon_matmul_q8_0(const float *a, const void *b_q8,
                                   float *c,
                                   uint32_t m, uint32_t n, uint32_t k);

eos_status_t eosi_neon_matmul_q8_0_int8(const float *a, const void *b_q8,
                                        float *c,
                                        uint32_t m, uint32_t n, uint32_t k);

eos_status_t eosi_neon_matmul_q1_58(const float *a, const void *b_q,
                                    float *c,
                                    uint32_t m, uint32_t n, uint32_t k);

eos_status_t eosi_neon_matmul_q1_58_int8(const float *a, const void *b_q,
                                         float *c,
                                         uint32_t m, uint32_t n, uint32_t k);

eos_status_t eosi_neon_matmul_q(const float *a, const void *b_q,
                                eos_dtype_t b_dtype,
                                float *c,
                                uint32_t m, uint32_t n, uint32_t k);

eos_status_t eosi_neon_rmsnorm(const float *x, const float *w, float eps,
                               float *y, uint32_t rows, uint32_t cols);

eos_status_t eosi_neon_softmax(float *x, uint32_t rows, uint32_t cols,
                               const int32_t *mask_to_col);

eos_status_t eosi_neon_rope(float *x, uint32_t n_heads, uint32_t head_dim,
                            uint32_t pos, float base);

eos_status_t eosi_neon_silu(const float *x, float *y, size_t n);

eos_status_t eosi_neon_gelu(const float *x, float *y, size_t n);

#endif /* EOSLLM_HAVE_KERNEL_NEON */

#endif /* EOSI_KERNELS_NEON_INTERNAL_H */
