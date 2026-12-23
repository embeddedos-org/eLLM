"""
Backends are picked by priority over the whole int32_t range.
"""
import os
import tempfile
import unittest

from tests.functional.c_harness import run_c
from tests.functional.engine_harness import write_model


SOURCE = r"""
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include "eosllm/eosllm.h"
#include "eosllm/backend.h"
#include "eosllm/model.h"

/* Each backend implements silu only and records that it ran. */
static int used;
#define SILU(id) static eos_status_t silu_##id(const float *x, float *y, size_t n) \
    { (void)x; (void)y; (void)n; used = id; return EOS_OK; }
SILU(1) SILU(2)

int main(int argc, char **argv) {
    static eos_backend_vt_t a, b;
    eos_model_t *m;
    eos_session_t *s;
    uint32_t tok;
    (void)argc;
    a.name = "a"; a.priority = atoi(argv[2]); a.ops.silu = silu_1;
    b.name = "b"; b.priority = atoi(argv[3]); b.ops.silu = silu_2;
    if (eos_init_defaults() || eos_backend_register(&a)
        || eos_backend_register(&b)) return 1;
    if (eos_model_open(argv[1], &m) || eos_session_open(m, NULL, &s)) return 2;
    if (eos_session_feed(s, EOS_MODALITY_TEXT, "a", 1)
        || eos_session_step(s, &tok)) return 3;
    printf("%d", used);
    eos_session_close(s);
    eos_model_close(m);
    return 0;
}
"""


class BackendPriority(unittest.TestCase):
    def test_highest_priority_wins(self):
        top, low = 2**31 - 1, -2**31 + 1
        with tempfile.TemporaryDirectory() as tmp:
            path = write_model(os.path.join(tmp, "m.gguf"))
            for a, b, winner in ((300, 100, 1), (100, 300, 2), (top, 300, 1),
                                 (100, 100, 2), (low, -5, 0), (-5, 1000, 2)):
                with self.subTest(a=a, b=b):
                    r = run_c(SOURCE, path, str(a), str(b))
                    self.assertEqual(r.returncode, 0, r.stderr)
                    # 0: the built-in scalar kernel (priority 0) was used.
                    self.assertEqual(r.stdout, b"%d" % winner)


if __name__ == "__main__":
    unittest.main()
