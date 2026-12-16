# eLLM: Error handling

- Status: Proposed
- Last verified against: master at c78e856
- Organisation design: EoS v10.2.1 (`.github/docs/ecosystem/`)

## Error model and codes

Every public library entry point returns `eos_status_t` ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h)). The header documents the contract: the library "never aborts, never calls exit(), and never longjmps"; out-parameters are written only on `EOS_OK`; new codes are appended; hosts treat unknown codes as `EOS_E_INTERNAL`. This document cites that contract; it was not independently verified for every path.

| Code | Value | String from `eos_status_str` ([`src/core/status.c`](../../src/core/status.c)) | Meaning (header comment) |
| --- | --- | --- | --- |
| `EOS_OK` | 0 | OK | |
| `EOS_E_INVALID_ARG` | 1 | invalid argument | Also returned by registration calls once the registry is frozen ([`src/core/registry.c`](../../src/core/registry.c)) |
| `EOS_E_OUT_OF_MEMORY` | 2 | out of memory | Also "buffer too small" for tokenizer encode, with the required size written back |
| `EOS_E_UNSUPPORTED` | 3 | unsupported (not compiled in) | Capability not compiled in; every stub module returns it |
| `EOS_E_FORMAT` | 4 | malformed model file | Includes `.eosm` trailer mismatch and "no format matched" ([`src/core/model.c`](../../src/core/model.c)) |
| `EOS_E_VERSION_MISMATCH` | 5 | version mismatch | |
| `EOS_E_NOT_FOUND` | 6 | not found | |
| `EOS_E_DEADLINE` | 7 | deadline exceeded | Documented for `eos_session_step`; see the gap on deadlines |
| `EOS_E_IO` | 8 | I/O error | For example, the OS shim could not open the model file |
| `EOS_E_INTERNAL` | 9 | internal error | Invariant violation |

Any value outside the enum maps to the string "unknown error" ([`src/core/status.c`](../../src/core/status.c)).

**Where each code comes from (by subsystem).** These are the code paths read for this document; it is not an exhaustive list.

| Subsystem | Condition | Code | Path |
| --- | --- | --- | --- |
| Registry | NULL vtable or name; registry frozen | `EOS_E_INVALID_ARG` | [`src/core/registry.c`](../../src/core/registry.c) |
| Registry | Table full (`EOSI_MAX_*` reached) | `EOS_E_OUT_OF_MEMORY` | [`src/core/registry.c`](../../src/core/registry.c) |
| Session open | No backend supplies `matmul_f32` | `EOS_E_UNSUPPORTED` | [`src/core/session.c`](../../src/core/session.c), `build_dispatch` |
| Session open | Named scheduler not compiled in | `EOS_E_NOT_FOUND` | [`src/core/session.c`](../../src/core/session.c) |
| Session feed | Modality other than text, or no tokenizer or decoder | `EOS_E_UNSUPPORTED` | [`src/core/session.c`](../../src/core/session.c) |
| Model open | OS shim cannot open or seek the file | `EOS_E_IO` | [`src/core/model.c`](../../src/core/model.c) |
| Model open | No format probe accepts the bytes; `.eosm` trailer mismatch; empty or truncated file | `EOS_E_FORMAT` | [`src/core/model.c`](../../src/core/model.c), [`src/format/eosm/eosm.c`](../../src/format/eosm/eosm.c), [`src/format/gguf/gguf.c`](../../src/format/gguf/gguf.c) |
| Text decoder | `general.architecture` or a required hyperparameter missing; head counts of zero | `EOS_E_FORMAT` | [`src/modality/text/text.c`](../../src/modality/text/text.c), `eosi_text_open` |
| Text decoder | Token id outside the vocabulary | `EOS_E_INVALID_ARG` | [`src/modality/text/text.c`](../../src/modality/text/text.c), `eosi_text_step` |
| Text decoder | Position reaches `max_context` | `EOS_E_OUT_OF_MEMORY` | [`src/modality/text/text.c`](../../src/modality/text/text.c), `eosi_text_step` |
| Text decoder | Weight dtype with no `matmul_q` kernel | `EOS_E_UNSUPPORTED` | [`src/modality/text/text.c`](../../src/modality/text/text.c), `matmul_w` |
| Greedy scheduler | State not attached to a decoder | `EOS_E_INTERNAL` | [`src/sched/greedy.c`](../../src/sched/greedy.c) |
| Stub modules | Any call | `EOS_E_UNSUPPORTED` | for example [`src/sched/deadline.c`](../../src/sched/deadline.c), [`src/quant/mixed.c`](../../src/quant/mixed.c), [`src/kernels/npu/npu.c`](../../src/kernels/npu/npu.c) |

**Last-error string.** `eos_last_error` returns a per-thread message set at each `EOSI_LOG_ERROR` site ([`src/core/internal.h`](../../src/core/internal.h), [`src/core/error.c`](../../src/core/error.c)); public entry points clear it at the start of a call (for example [`src/core/model.c`](../../src/core/model.c), [`src/core/session.c`](../../src/core/session.c)). `make check-errors` runs [`tools/check_error_strings.sh`](../../tools/check_error_strings.sh), which fails if two `EOSI_LOG_ERROR` sites share a message. The ABI rules are in [`docs/abi.md`](../abi.md).

**CLI.** `eosllm-cli` returns 0 on success, 1 on an engine failure and 2 on a usage or argument-parse error ([`tools/eosllm-cli/main.c`](../../tools/eosllm-cli/main.c)). With `--stream-jsonl` the final record carries `reason` (`eos`, `max`, `user`, `error`) and, on error, a `detail` string naming the failing call ([`docs/cli.md`](../cli.md)).

**Server.** Request errors are plain HTTP responses from `respond_400`, `respond_404`, `respond_405` and `respond_413`: 400 for a malformed request line, missing header terminator, malformed `Content-Length`, empty or incomplete body, or a missing or malformed required JSON field, 404 for an unknown path, 405 for a wrong method, and 413 when the request exceeds `HTTP_MAX_REQ_BYTES` (64 KiB) ([`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c)). Once a `POST /generate` stream has started, the response is already `200`: failures are reported inside the stream as `event: done` with `reason: "error"` and a `detail` naming `model_open`, `session_open` or `feed`; a failing step ends the stream with the status string as the reason ([`docs/server.md`](../server.md)). An out-of-range `max_tokens` falls back to 64 rather than failing.

```mermaid
flowchart TD
  CALL["Public eos_* call"] --> CLR["Clear thread-local last-error"]
  CLR --> CHK{"Arguments and state valid?"}
  CHK -->|"no"| E1["Return EOS_E_INVALID_ARG or EOS_E_UNSUPPORTED"]
  CHK -->|"yes"| WORK["Do work"]
  WORK -->|"failure site"| LOG["EOSI_LOG_ERROR: set last-error, call shim log"]
  LOG --> FREE["Free partial allocations"]
  FREE --> E2["Return specific eos_status_t"]
  WORK -->|"ok"| OK["Write out-parameters, return EOS_OK"]
  E1 --> HOST["Host: CLI exit 1 or 2, server done event, or caller handling"]
  E2 --> HOST
```

## Timeouts and retries

- **Library.** No call retries. `eos_session_set_deadline` stores an absolute deadline in the session ([`src/core/session.c`](../../src/core/session.c)); the deadline scheduler is a stub that returns `EOS_E_UNSUPPORTED` ([`src/sched/deadline.c`](../../src/sched/deadline.c)).
- **CLI.** No retries. It maps `EOS_E_DEADLINE` to `reason: "user"` and exit code 0; any other non-OK step status ends with exit code 1 ([`tools/eosllm-cli/main.c`](../../tools/eosllm-cli/main.c)).
- **Server and clients.** No retries in the server. The browser and VS Code clients' retry behaviour is not described here (not verified).
- **CI.** No retry wrappers in [`ci.yml`](../../.github/workflows/ci.yml); `fail-fast: false` lets every matrix leg finish.

## Pass, fail and not run

ADR-208 decision 3: an unexpected timeout, missing tool, skipped, stale, incomplete or inconclusive result is never a pass, and a stub is never a pass.

| Situation | What the code does today | Classification under ADR-208 |
| --- | --- | --- |
| Optional module not compiled in or stubbed | Returns `EOS_E_UNSUPPORTED`; each `register_all` treats that as "absent" and continues ([`src/sched/register_all.c`](../../src/sched/register_all.c)); `--caps` reports `0` for it | Unsupported, not pass. This matches the ADR |
| `eosllm-cli --smoke` with no model | Exercises the lifecycle against an in-memory synthetic GGUF; reports the expected `EOS_E_UNSUPPORTED` step on a NULL model and prints `[smoke] OK` | Host lifecycle evidence only; not generation-quality evidence |
| Windows CI legs | CLI and server shell scripts are skipped with `if: matrix.os != 'windows-2022'` ([`ci.yml`](../../.github/workflows/ci.yml)) | Not run on Windows |
| AVX2 parity checks on non-x86 hosts | Not executed; the check count differs per host ([`README.md`](../../README.md), section "Test") | Not run on that host |
| Performance pytest step | `continue-on-error: true` ([`ci.yml`](../../.github/workflows/ci.yml)) | A failure does not fail the job; advisory at best (see [EXECUTION-FLOW.md](EXECUTION-FLOW.md#gaps)) |
| Benchmark regression | `make bench-diff` exits non-zero on a regression above the threshold when a baseline exists ([`Makefile`](../../Makefile), [`tools/bench_diff.py`](../../tools/bench_diff.py)) | Fail; runs locally, not in CI |
| Server generation that cannot start | The stream ends with `reason: "error"` and the failing status | Error, not pass |
| Release job `build-windows-arm64` | Uploads a placeholder file and reports success without building ([`release.yml`](../../.github/workflows/release.yml)) | Should be not run; today it is counted as a green job (gap in [EXECUTION-FLOW.md](EXECUTION-FLOW.md#gaps)) |
| `book-build.yml` and `video-build.yml` | Exit 0 after detecting that `docs/book/book.md` or `promo/` is missing | Not run; reported as success (same gap) |
| `tests/test_emulation_simulation.c`, `tests/test_performance_benchmarks.c` | Not built by any target; print pass lines if run by hand | Not run; must never be counted (same gap) |
| Linux arm32 release build | Built without a test step ([`release.yml`](../../.github/workflows/release.yml), `build-linux-arm32`) | Not run for tests on that target |

## Recovery and rollback

- **Library.** Failure paths release what they acquired before returning: for example `eos_session_feed` frees its token and logit buffers ([`src/core/session.c`](../../src/core/session.c)) and `eos_model_open` closes the file handle ([`src/core/model.c`](../../src/core/model.c)). `eos_session_close`, `eos_model_close` and `eos_free` accept NULL. After the first session opens, the registry is frozen and cannot be changed ([`src/core/registry.c`](../../src/core/registry.c)).
- **Server.** Each request opens and closes its own model and session, so a failed request leaves no state behind ([`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c)).
- **Release.** [`docs/release.md`](../release.md), section "Rollback / unpublish", deletes the GitHub Release and the tag by hand. No automated rollback exists.

## Logging

- The library logs through the OS shim's `log(level, msg)` callback, levels 0 to 3 (debug, info, warn, error). A NULL callback drops log lines ([`include/eosllm/os.h`](../../include/eosllm/os.h), [`src/core/registry.c`](../../src/core/registry.c)).
- The POSIX shim writes `[debug]`, `[info]`, `[warn]` or `[error]` prefixed lines to stderr ([`src/os/posix.c`](../../src/os/posix.c)).
- The CLI writes diagnostics to stderr and results to stdout; the VS Code extension forwards CLI stderr to its console ([`vscode-extension/src/extension.ts`](../../vscode-extension/src/extension.ts)).

## Current state

The library has a closed, append-only status enum, a per-thread error string and uniqueness checking of error messages. Stubs return `EOS_E_UNSUPPORTED` rather than success, which is the behaviour ADR-208 and EI20 require of eAI. No status maps to an organisation code namespace, and CI results are untyped job outcomes.

## Target state (v10.2.1)

- **EC17 status and error.** Stable namespaced codes, unknown-code handling, retryability and side effects stated per code, and a negative test that no failure path returns a success code (contract index row EC17).
- **EC11 negative cases.** Missing, corrupt or incompatible model, stub result, out of memory and latency budget each produce a non-pass result through the adapter (contract index row EC11; EI20).
- **ADR-208 receipts.** Test outcomes are recorded as pass, fail, blocked, not run, unsupported or cancelled, with required versus advisory marked (ADR-208 decision 2; EC06).
- **Request results.** Where inference output becomes an observation or a request, application statuses follow organisation `architecture.md` §5.2 ("received, authorized, accepted, executing, completed, rejected, expired, outcome_unknown"); transport exit is distinct from result (EC17).

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| The deadline contract is documented but not enforced, so the EC11 latency-budget case cannot be met | The header says `eos_session_step` returns `EOS_E_DEADLINE` when a set deadline elapses ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h)). The deadline scheduler is a stub ([`src/sched/deadline.c`](../../src/sched/deadline.c)), and `rg EOS_E_DEADLINE src` finds only the status string in [`src/core/status.c`](../../src/core/status.c) | EC11 negative test "latency budget"; EC17 | [eLLM#61](https://github.com/embeddedos-org/eLLM/issues/61) (Phase 4: deadline scheduler) |
| Server `done` reasons differ from the documented set | [`docs/server.md`](../server.md) lists `max`, `eos` and `error`. The handler emits `error` for open and feed failures, and on a step failure emits the raw `eos_status_str` text as the reason; no code path emits `eos`, and the loop runs to `max_tokens` unless a step fails ([`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c), `handle_generate`) | EC17 (stable codes, no success code on failure path); ADR-208 decision 6 | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| Status codes are not mapped to EC17 | `eos_status_t` is repository-local ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h)); no EC17 mapping document exists. The namespace overlap with eos is recorded in [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#gaps) | EC17 | [eLLM#66](https://github.com/embeddedos-org/eLLM/issues/66) (same root as the namespace gap) |
