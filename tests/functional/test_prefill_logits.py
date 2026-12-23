"""
Feeding a prompt does not run the output projection.
"""
import os
import tempfile
import unittest

from tests.functional.c_harness import run_c
from tests.functional.engine_harness import write_model


SOURCE = r"""
#include <stdio.h>
#include <string.h>
#include "eosllm/eosllm.h"
#include "eosllm/backend.h"
#include "eosllm/model.h"

static unsigned n_vocab, projections;

static eos_status_t matmul(const float *a, const float *b, float *c,
                           uint32_t m, uint32_t n, uint32_t k) {
    uint32_t i, j, p;
    if (n == n_vocab) projections++;
    for (i = 0; i < m; ++i)
        for (j = 0; j < n; ++j) {
            float s = 0.0f;
            for (p = 0; p < k; ++p) s += a[i * k + p] * b[j * k + p];
            c[i * n + j] = s;
        }
    return EOS_OK;
}

int main(int argc, char **argv) {
    static eos_backend_vt_t vt;
    eos_model_t *m;
    eos_session_t *s;
    size_t vocab;
    uint32_t tok;
    (void)argc;
    vt.name = "counting";
    vt.priority = 200;
    vt.ops.matmul_f32 = matmul;
    if (eos_init_defaults() || eos_backend_register(&vt)) return 1;
    if (eos_model_open(argv[1], &m)) return 2;
    if (eos_model_meta_arr_str_count(m, "tokenizer.ggml.tokens", &vocab)) return 3;
    n_vocab = (unsigned)vocab;
    if (eos_session_open(m, NULL, &s)) return 4;
    if (eos_session_feed(s, EOS_MODALITY_TEXT, "abababababa", 11)) return 5;
    printf("feed %u\n", projections);
    if (eos_session_step(s, &tok)) return 6;
    printf("step %u token %u\n", projections, (unsigned)tok);
    eos_session_close(s);
    eos_model_close(m);
    return 0;
}
"""


class PrefillLogits(unittest.TestCase):
    def test_projection_count(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = write_model(os.path.join(tmp, "m.gguf"))
            r = run_c(SOURCE, path)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout, b"feed 0\nstep 1 token 3\n")


if __name__ == "__main__":
    unittest.main()
