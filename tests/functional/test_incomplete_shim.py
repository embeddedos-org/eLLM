"""
An OS shim without all file functions is an error, not a crash.
"""
import unittest

from tests.functional.c_harness import run_c


SOURCE = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "eosllm/eosllm.h"
#include "eosllm/model.h"
#include "eosllm/os.h"

static void *al(size_t n, size_t a) { (void)a; return malloc(n); }
static int op(const char *p, void **h) { (void)p; *h = (void *)&op; return 0; }
static int64_t rd(void *h, void *b, size_t n) { (void)h; (void)b; (void)n; return 0; }
static int sk(void *h, int64_t o) { (void)h; (void)o; return 0; }
static int64_t sz(void *h) { (void)h; return 0; }

int main(int argc, char **argv) {
    eos_os_shim_t shim;
    eos_model_t *m;
    const char *without = argv[1];
    (void)argc;
    memset(&shim, 0, sizeof(shim));
    shim.alloc = al;
    shim.free = free;
    shim.file_open = strcmp(without, "open") ? op : NULL;
    shim.file_read = strcmp(without, "read") ? rd : NULL;
    shim.file_seek = strcmp(without, "seek") ? sk : NULL;
    shim.file_size = strcmp(without, "size") ? sz : NULL;
    if (eos_init_defaults() || eos_os_provide(&shim)) return 1;
    printf("%d %d", eos_model_open("x", &m) == EOS_E_UNSUPPORTED,
           eos_last_error() != NULL);
    return 0;
}
"""


class IncompleteShim(unittest.TestCase):
    def test_missing_function(self):
        for name in ("open", "read", "seek", "size"):
            with self.subTest(without=name):
                r = run_c(SOURCE, name)
                self.assertEqual((r.returncode, r.stdout), (0, b"1 1"))

    def test_without_close(self):
        r = run_c(SOURCE, "close")
        self.assertEqual((r.returncode, r.stdout[:1]), (0, b"0"))


if __name__ == "__main__":
    unittest.main()
