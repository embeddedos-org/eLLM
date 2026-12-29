#!/bin/bash
set -u
cd "$(dirname "$0")/../.." || exit 1
export ASAN_OPTIONS='detect_leaks=1:abort_on_error=1:halt_on_error=1'
export UBSAN_OPTIONS='print_stacktrace=1:abort_on_error=1:halt_on_error=1'
./tools/eosllm-cli/eosllm-cli --smoke
rc=$?
echo "smoke_exit=$rc"
exit "$rc"
