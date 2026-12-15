# eLLM: Component design

- Status: Proposed
- Last verified against: master at c78e856
- Organisation design: EoS v10.2.1 (`.github/docs/ecosystem/`)

## Component table

Owner column: the repository has no CODEOWNERS file, so every component is owned by "eLLM maintainers" without a named person. Named owners and backups are open decision OD-7.

| Component | Path | Responsibility | Owner |
| --- | --- | --- | --- |
| Public ABI | [`include/eosllm/`](../../include/eosllm/) | C99 headers: `eosllm.h` (version, status codes, capabilities, session lifecycle, tokenizer vtable), `model.h`, `tensor.h`, `quant.h`, `backend.h`, `modality.h`, `scheduler.h`, `os.h` | eLLM maintainers |
| Core | [`src/core/`](../../src/core/) | Registry of pluggable modules ([`registry.c`](../../src/core/registry.c)), defaults wiring ([`init.c`](../../src/core/init.c)), session lifecycle ([`session.c`](../../src/core/session.c)), model accessors and format dispatch ([`model.c`](../../src/core/model.c)), capability report ([`caps.c`](../../src/core/caps.c)), status strings ([`status.c`](../../src/core/status.c)), thread-local last-error ([`error.c`](../../src/core/error.c)), version ([`version.c`](../../src/core/version.c)) | eLLM maintainers |
| Format readers and writer | [`src/format/gguf/`](../../src/format/gguf/), [`src/format/eosm/`](../../src/format/eosm/), [`src/format/register_all.c`](../../src/format/register_all.c) | Probe by magic bytes; GGUF reader (F32, F16, Q8_0, Q4_K tensors); `.eosm` v1 reader with SHA-256 trailer check, writer and model-to-`.eosm` conversion | eLLM maintainers |
| Kernels | [`src/kernels/`](../../src/kernels/) | Scalar reference kernels (matmul F32/Q8/Q4_K, RMSNorm, RoPE, softmax, SiLU, GELU); AVX2 and NEON Q4_K matmul; stubs for AVX-512, SVE, RVV, HVX, NPU, WASM | eLLM maintainers |
| Quantisation | [`src/quant/`](../../src/quant/) | `q8_0`, `q4_k`, `q1_58` schemes; `q2_k` stub; `mixed` and `calibrated` register a name only ([`README.md`](../../README.md)) | eLLM maintainers |
| Tokenizers | [`src/tokenizer/`](../../src/tokenizer/) | Byte-level BPE ([`bpe.c`](../../src/tokenizer/bpe.c)); SentencePiece stub ([`spm.c`](../../src/tokenizer/spm.c)) | eLLM maintainers |
| Modalities | [`src/modality/`](../../src/modality/) | Llama-class text decoder with KV cache ([`text/text.c`](../../src/modality/text/text.c)); vision, audio and fusion stubs | eLLM maintainers |
| Schedulers | [`src/sched/`](../../src/sched/) | Greedy scheduler ([`greedy.c`](../../src/sched/greedy.c)); deadline, batched, paged KV and speculative stubs | eLLM maintainers |
| OS shims | [`src/os/`](../../src/os/) | POSIX ([`posix.c`](../../src/os/posix.c)) and Win32 ([`win32.c`](../../src/os/win32.c)) shims for allocation, monotonic clock, file I/O and logging; Zephyr, FreeRTOS, bare-metal and WASM stubs | eLLM maintainers |
| Utilities | [`src/util/`](../../src/util/) | SHA-256 ([`sha256.c`](../../src/util/sha256.c)) and FP16 helpers ([`f16.h`](../../src/util/f16.h)) | eLLM maintainers |
| `eosllm-cli` | [`tools/eosllm-cli/main.c`](../../tools/eosllm-cli/main.c) | Generate, `--stream-jsonl`, `--caps`, `--metadata`, `--version`, smoke and last-error self-checks | eLLM maintainers |
| `eosllm-server` | [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c) | Single-threaded HTTP/1.1 and SSE daemon: `/healthz`, `/caps`, `/generate` | eLLM maintainers |
| `eosllm-bench` | [`tools/eosllm-bench/main.c`](../../tools/eosllm-bench/main.c) | Matmul microbenchmark; JSON output compared by [`tools/bench_diff.py`](../../tools/bench_diff.py) | eLLM maintainers |
| `eosllm-convert` (C) | [`tools/eosllm-convert/main.c`](../../tools/eosllm-convert/main.c) | `from-gguf <in.gguf> -o <out.eosm>` | eLLM maintainers |
| `eosllm-convert` (Python) and `eosllm-quant-lab` | [`tools/eosllm-convert/eosllm_convert/`](../../tools/eosllm-convert/eosllm_convert/), [`tools/eosllm-quant-lab/`](../../tools/eosllm-quant-lab/) | Python wrapper around the C converter (other commands are stubs); quantisation lab scaffold | eLLM maintainers |
| VS Code extension | [`vscode-extension/`](../../vscode-extension/) | Chat panel that spawns `eosllm-cli --stream-jsonl` | eLLM maintainers |
| Browser extension | [`browser-extension/`](../../browser-extension/) | Manifest V3 extension that calls a local `eosllm-server` | eLLM maintainers |
| Release scripts | [`tools/release/`](../../tools/release/), [`tools/validate_release_pipeline.sh`](../../tools/validate_release_pipeline.sh) | macOS universal build, macOS and Windows signing helpers, pipeline validation | eLLM maintainers |
| Tests | [`tests/`](../../tests/) | C unit runner, CLI and server shell tests, libFuzzer harnesses and seed builders, Python suites | eLLM maintainers |

## Public interfaces

| Interface | Declared in | Notes |
| --- | --- | --- |
| Version and ABI | `eos_abi_version`, `eos_version_string`, `EOSLLM_VERSION_*`, `EOSLLM_ABI_VERSION` in [`eosllm.h`](../../include/eosllm/eosllm.h) | Version `0.1.0`, ABI `1`; any release before `1.0.0` may break the ABI ([`docs/abi.md`](../abi.md)) |
| Initialisation | `eos_init_defaults` ([`eosllm.h`](../../include/eosllm/eosllm.h)), `eos_os_provide`, `eos_os_use_posix` ([`os.h`](../../include/eosllm/os.h)) | `eos_init_defaults` installs an OS shim and registers every compiled-in module; idempotent ([`src/core/init.c`](../../src/core/init.c)) |
| Model | `eos_model_open`, `eos_model_close`, tensor and metadata accessors ([`model.h`](../../include/eosllm/model.h)); tensor queries ([`tensor.h`](../../include/eosllm/tensor.h)) | `eos_model_open` probes each registered format in order and opens with the first match ([`src/core/model.c`](../../src/core/model.c)) |
| Session | `eos_session_open`, `eos_session_feed`, `eos_session_step`, `eos_session_decode`, `eos_session_set_deadline`, `eos_session_close` ([`eosllm.h`](../../include/eosllm/eosllm.h)) | `feed` accepts `EOS_MODALITY_TEXT` only today ([`src/core/session.c`](../../src/core/session.c)) |
| Capabilities | `eos_caps`, `eos_backend_available` ([`eosllm.h`](../../include/eosllm/eosllm.h)) | Compile-time bits plus runtime CPU probe bits |
| Errors | `eos_status_t`, `eos_status_str`, `eos_last_error` | See [ERROR-HANDLING.md](ERROR-HANDLING.md#error-model-and-codes) |
| Module registration | `eos_backend_register`, `eos_quant_register`, `eos_modality_register`, `eos_tokenizer_register`, `eos_sched_register`, `eos_format_register` | Fixed-size tables in [`src/core/internal.h`](../../src/core/internal.h) (`EOSI_MAX_*`); registration is refused once the registry is frozen ([`src/core/registry.c`](../../src/core/registry.c)) |
| Memory release | `eos_free` | Frees engine-allocated buffers through the OS shim |
| CLI | `eosllm-cli` options | [`docs/cli.md`](../cli.md) |
| HTTP/SSE | `GET /healthz`, `GET /caps`, `POST /generate` | [`docs/server.md`](../server.md) |
| MCP registry entry | [`server.json`](../../server.json) | Declares an SSE remote at `http://127.0.0.1:7777/`, version `0.1.0` |

## Component diagram

```mermaid
flowchart TB
  subgraph API["include/eosllm (C ABI)"]
    H["eosllm.h, model.h, tensor.h"]
    VT["backend.h, quant.h, modality.h, scheduler.h, os.h"]
  end
  subgraph CORE["src/core"]
    INIT["init.c: eos_init_defaults"]
    REG["registry.c: fixed tables, freeze"]
    SES["session.c: open, feed, step, decode"]
    MOD["model.c: probe and open"]
    ERR["error.c and status.c"]
  end
  FMT["src/format: gguf, eosm"]
  TOK["src/tokenizer: bpe (spm stub)"]
  TXT["src/modality/text"]
  SCH["src/sched: greedy (others stub)"]
  KER["src/kernels: scalar, avx2, neon"]
  QNT["src/quant: q8_0, q4_k, q1_58"]
  OS["src/os: posix, win32 (others stub)"]
  H --> SES
  H --> MOD
  INIT --> REG
  FMT -->|"eos_format_register"| REG
  TOK -->|"eos_tokenizer_register"| REG
  KER -->|"eos_backend_register"| REG
  QNT -->|"eos_quant_register"| REG
  SCH -->|"eos_sched_register"| REG
  TXT -->|"eos_modality_register"| REG
  OS -->|"eos_os_provide"| REG
  SES --> TXT
  SES --> SCH
  SES --> TOK
  MOD --> FMT
  TXT --> KER
  SES --> ERR
  subgraph TOOLS["tools"]
    CLI["eosllm-cli"]
    SRV["eosllm-server"]
    BEN["eosllm-bench"]
    CNV["eosllm-convert"]
  end
  TOOLS --> H
```

## Extension points

- **New kernel backend, quantisation scheme, modality, tokenizer, scheduler or format.** Implement the vtable in the matching public header and add the module to its `register_all.c` (for example [`src/kernels/register_all.c`](../../src/kernels/register_all.c)). Each `register_all` treats `EOS_E_UNSUPPORTED` from a module as "not compiled in" and continues ([`src/sched/register_all.c`](../../src/sched/register_all.c)). The porting guide is [`docs/porting.md`](../porting.md).
- **New OS shim.** Fill an `eos_os_shim_t` (allocation, monotonic clock, file I/O, logging) and pass it to `eos_os_provide` ([`include/eosllm/os.h`](../../include/eosllm/os.h)). The header says file I/O "may be NULL on MCU targets"; no public entry point opens a model from a host-supplied stream at this commit (`eos_stream_t` is used only by the format vtable in [`include/eosllm/model.h`](../../include/eosllm/model.h)).
- **Compile-time selection.** `EOSLLM_HAVE_*` flags in [`build/config.mk.in`](../../build/config.mk.in).
- **Registry limits.** Up to 16 backends, 16 quantisation schemes, 8 modalities, 4 tokenizers, 8 schedulers and 4 formats ([`src/core/internal.h`](../../src/core/internal.h)).

## Current state

- The engine is a single static library with a vtable registry; the core reaches modules only through registration ([`docs/architecture.md`](../architecture.md), section "Module registration"; [`src/core/registry.c`](../../src/core/registry.c)).
- The working path is GGUF or `.eosm` model, BPE tokenizer, text modality, greedy scheduler, scalar plus AVX2 or NEON kernels, POSIX or Win32 shim ([`README.md`](../../README.md), section "Status").
- Sampling parameters `temperature`, `top_k`, `top_p` and the `arena_bytes` field exist in `eos_session_params_t` ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h)) but are not referenced anywhere in `src/` (`rg 'arena_bytes|top_k|top_p|temperature' src` matches only a comment in [`src/sched/greedy.c`](../../src/sched/greedy.c)). The README lists top-k/top-p sampling as planned.
- The session allocates through the OS shim at open and in `eos_session_feed` ([`src/core/session.c`](../../src/core/session.c)).
- The public prefix is `eos_` for functions and types and `EOS_` / `EOSLLM_` for constants ([`README.md`](../../README.md), section "Naming").

## Target state (v10.2.1)

- **EC11 adapter component.** A component that maps eLLM sessions onto the eAI model/task contract (EC11), so that eAI admission (digest, signature, rights, budgets) precedes any eLLM load (EI20; ADR-207 decisions 3 and 4). Where it lives (eLLM, eAI, or a shim in both) is for the EI20 adapter record.
- **LLM catalogue and runtime from eAI.** EI20 moves eAI's LLM catalogue and runtime into eLLM. The landing component and its relation to the "general model registry authority" that eLLM must not own (organisation `architecture.md` §2) need a decision.
- **Status codes.** Public status codes become stable and namespaced under EC17, with unknown-code handling and retryability.
- **Owners.** CODEOWNERS names an owner per component path (adoption map; OD-7).

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| No landing place or authority rule for the LLM catalogue that EI20 moves into eLLM | No catalogue or registry component exists under [`src/`](../../src/) or [`tools/`](../../tools/). This repository's own design note puts the model registry in ebuild (`.ebuild/models.json`, produced by `ebuild quantize`) ([`docs/track1/orchestrator.md`](../track1/orchestrator.md)). Organisation `architecture.md` §2 says eLLM must not own "general model registry authority" | EI20; ADR-207 decision 4; organisation `architecture.md` §2 | EI20 ([eAI#199](https://github.com/embeddedos-org/eAI/issues/199)) |
| eLLM's public symbol and status namespace overlaps the eos runtime | eLLM declares `eos_free`, `eos_backend_register` and `EOS_OK` ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h), [`include/eosllm/backend.h`](../../include/eosllm/backend.h)). eos at `72237db` declares `eos_free` in `kernel/include/eos/mem.h`, `eos_backend_register` in `include/eos/backend.h` and `EOS_OK` in `core/include/eos/error.h`. `eos_backend_register` takes a different argument type, `EOS_OK` belongs to a different enum (`EosResult`), and `eos_free` has the same prototype but a separate implementation (eos `kernel/src/mem/heap.c`). One image that links both, as stages 4 and 10 allow for optional on-device inference, would have conflicting definitions. [`README.md`](../../README.md) says a rename "needs its own decision record" | EC17 (stable namespaced codes); end-to-end flow stages 4 and 10 | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| Design principles in `docs/architecture.md` are not met by the code | [`docs/architecture.md`](../architecture.md) says "Zero allocations in the hot path. All inference memory is taken from a preallocated arena sized at `eos_session_open`". `arena_bytes` is never read in `src/`, and `eos_session_feed` allocates ([`src/core/session.c`](../../src/core/session.c)). It also says output is "bit-identical ... across every supported ISA"; `make determinism` repeats the unit suite on one host only ([`Makefile`](../../Makefile), target `determinism`). Status: not verified | ADR-208 decision 6 (claims follow evidence); EC11 resource budget | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
