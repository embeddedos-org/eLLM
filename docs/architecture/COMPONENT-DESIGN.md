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
| Kernels | [`src/kernels/`](../../src/kernels/) | Scalar reference kernels (matmul F32/Q8/Q4_K, RMSNorm, RoPE, softmax, SiLU, GELU); AVX2 and NEON matmul; stubs for AVX-512, SVE, RVV, HVX, NPU, WASM | eLLM maintainers |
| Quantisation | [`src/quant/`](../../src/quant/) | `q8_0`, `q4_k`, `q1_58` schemes; `q2_k` stub; `mixed` and `calibrated` register a name whose functions return `EOS_E_UNSUPPORTED` | eLLM maintainers |
| Tokenizers | [`src/tokenizer/`](../../src/tokenizer/) | Byte-level BPE ([`bpe.c`](../../src/tokenizer/bpe.c)); SentencePiece stub ([`spm.c`](../../src/tokenizer/spm.c)) | eLLM maintainers |
| Modalities | [`src/modality/`](../../src/modality/) | Llama- and Qwen2-class text decoder with KV cache ([`text/text.c`](../../src/modality/text/text.c)); vision, audio and fusion stubs | eLLM maintainers |
| Schedulers | [`src/sched/`](../../src/sched/) | Greedy scheduler ([`greedy.c`](../../src/sched/greedy.c)); deadline and batched stubs; paged-KV and speculative files that are not registered | eLLM maintainers |
| OS shims | [`src/os/`](../../src/os/) | POSIX ([`posix.c`](../../src/os/posix.c)) and Win32 ([`win32.c`](../../src/os/win32.c)) shims for allocation, monotonic clock, file I/O and logging; Zephyr, FreeRTOS, bare-metal and WASM stubs | eLLM maintainers |
| Utilities | [`src/util/`](../../src/util/) | SHA-256 ([`sha256.c`](../../src/util/sha256.c)) and FP16 helpers ([`f16.h`](../../src/util/f16.h)) | eLLM maintainers |
| `eosllm-cli` | [`tools/eosllm-cli/main.c`](../../tools/eosllm-cli/main.c) | Generate, `--stream-jsonl`, `--caps`, `--metadata`, `--version`, smoke and last-error self-checks | eLLM maintainers |
| `eosllm-server` | [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c) | Single-threaded HTTP/1.1 and SSE daemon: `/healthz`, `/caps`, `/generate` | eLLM maintainers |
| `eosllm-bench` | [`tools/eosllm-bench/main.c`](../../tools/eosllm-bench/main.c), [`tools/bench_diff.py`](../../tools/bench_diff.py) | Matmul microbenchmark with JSON output; regression comparison against a baseline | eLLM maintainers |
| `eosllm-convert` (C) | [`tools/eosllm-convert/main.c`](../../tools/eosllm-convert/main.c) | `from-gguf <in.gguf> -o <out.eosm>` | eLLM maintainers |
| Python tools | [`tools/eosllm-convert/eosllm_convert/`](../../tools/eosllm-convert/eosllm_convert/), [`tools/eosllm-quant-lab/`](../../tools/eosllm-quant-lab/) | Python wrapper around the C converter (other commands are stubs); quantisation lab scaffold | eLLM maintainers |
| Repository check scripts | [`tools/check_error_strings.sh`](../../tools/check_error_strings.sh), [`tools/check_includes.sh`](../../tools/check_includes.sh), [`tools/stat.sh`](../../tools/stat.sh), [`tools/fetch_test_models.sh`](../../tools/fetch_test_models.sh), [`tools/validate_release_pipeline.sh`](../../tools/validate_release_pipeline.sh) | Error-string uniqueness, include firewall, headline counts, test-model download, workflow and manifest parse check | eLLM maintainers |
| Release scripts | [`tools/release/`](../../tools/release/) | macOS universal build, macOS and Windows signing helpers | eLLM maintainers |
| VS Code extension | [`vscode-extension/`](../../vscode-extension/) | Chat panel that spawns `eosllm-cli --stream-jsonl` | eLLM maintainers |
| Browser extension | [`browser-extension/`](../../browser-extension/) | Manifest V3 extension that calls a local `eosllm-server` | eLLM maintainers |
| Build system | [`Makefile`](../../Makefile), [`build/`](../../build/) | Feature flags, host-architecture auto-detection, library, tools, test, sanitiser, fuzz and check targets | eLLM maintainers |
| Tests | [`tests/`](../../tests/) | C unit runner, CLI and server shell tests, libFuzzer harnesses and seed builders, Python suites | eLLM maintainers |
| CI and release workflows | [`.github/workflows/`](../../.github/workflows/) | Eleven workflow files: test matrix, code scanning, scorecard, release, extension releases, book and video builds, repository policy | eLLM maintainers |
| Reference documentation | [`docs/`](../) outside `docs/architecture/` | ABI, CLI, server, file format, threat model, porting, quantisation, release, benchmarks, Track 1 design notes, wiki pages, organisation manifest, media | eLLM maintainers |
| Agent scaffold and governance files | [`.ai/`](../../.ai/), [`AGENTS.md`](../../AGENTS.md), [`CLAUDE.md`](../../CLAUDE.md), [`llms.txt`](../../llms.txt) and related root files | Role prompts and working rules for coding agents; machine-readable repository summaries | eLLM maintainers |
| Packaging and metadata | [`server.json`](../../server.json), [`Dockerfile`](../../Dockerfile), [`CITATION.cff`](../../CITATION.cff), [`codecov.yml`](../../codecov.yml), [`.coveragerc`](../../.coveragerc), [`run_all_tests.py`](../../run_all_tests.py) | Registry entry, container template, citation, coverage configuration, Python test entry point | eLLM maintainers |

## Public interfaces

| Interface | Declared in | Notes |
| --- | --- | --- |
| Version and ABI | `eos_abi_version`, `eos_version_string`, `EOSLLM_VERSION_*`, `EOSLLM_ABI_VERSION` in [`eosllm.h`](../../include/eosllm/eosllm.h) | Version `0.1.0`, ABI `1`; any release before `1.0.0` may break the ABI ([`docs/abi.md`](../abi.md)) |
| Initialisation | `eos_init_defaults` ([`eosllm.h`](../../include/eosllm/eosllm.h)), `eos_os_provide`, `eos_os_use_posix` ([`os.h`](../../include/eosllm/os.h)) | `eos_init_defaults` installs an OS shim and registers every compiled-in module; idempotent ([`src/core/init.c`](../../src/core/init.c)) |
| Model | `eos_model_open`, `eos_model_close`, `eos_model_num_tensors`, `eos_model_tensor`, `eos_model_tensor_by_name`, `eos_model_meta_str`, `eos_model_meta_u64`, `eos_model_meta_f32`, `eos_model_meta_arr_str_count` and `_load`, `eos_model_meta_arr_u32_count` and `_load` ([`model.h`](../../include/eosllm/model.h)) | `eos_model_open` probes each registered format in order and opens with the first match ([`src/core/model.c`](../../src/core/model.c)) |
| Tensor | `eos_tensor_shape`, `eos_tensor_dtype`, `eos_tensor_name`, `eos_dtype_elem_size`, `EOS_MAX_RANK` (6), `eos_dtype_t` ([`tensor.h`](../../include/eosllm/tensor.h)) | Read-only views of model weights; the ABI has no host-supplied input tensor |
| Session | `eos_session_open`, `eos_session_feed`, `eos_session_step`, `eos_session_decode`, `eos_session_set_deadline`, `eos_session_close`, `eos_session_params_t` ([`eosllm.h`](../../include/eosllm/eosllm.h)) | `feed` accepts `EOS_MODALITY_TEXT` only today ([`src/core/session.c`](../../src/core/session.c)) |
| Capabilities | `eos_caps`, `eos_caps_t`, `EOS_CAPS_RT_*`, `eos_backend_available` ([`eosllm.h`](../../include/eosllm/eosllm.h)) | Compile-time bits plus runtime CPU probe bits |
| Errors | `eos_status_t`, `eos_status_str`, `eos_last_error` | See [ERROR-HANDLING.md](ERROR-HANDLING.md#error-model-and-codes) |
| Module registration | `eos_backend_register`, `eos_quant_register`, `eos_quant_find`, `eos_modality_register`, `eos_tokenizer_register`, `eos_sched_register`, `eos_format_register` | Fixed-size tables in [`src/core/internal.h`](../../src/core/internal.h) (`EOSI_MAX_*`); registration is refused once the registry is frozen ([`src/core/registry.c`](../../src/core/registry.c)) |
| Memory release | `eos_free` | Frees engine-allocated buffers through the OS shim |
| CLI | `eosllm-cli` options | [`docs/cli.md`](../cli.md) |
| HTTP/SSE | `GET /healthz`, `GET /caps`, `POST /generate` | [`docs/server.md`](../server.md) |
| Registry entry | [`server.json`](../../server.json) | Declares name `io.github.embeddedos-org/eosllm`, an SSE remote at `http://127.0.0.1:7777/`, version `0.1.0` |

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

## Subsystems

Each subsection gives path, responsibility, public interface, internal structure, dependencies and the tests that exist for it. The subsystem list comes from `git ls-tree -r c78e856`; the [coverage table](README.md#subsystem-coverage) in the README maps each subsystem to this file. No vendored or third-party source is committed (see [DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md#vendored-components)).

### Public ABI (`include/eosllm/`)

- **Responsibility.** The only installed headers: status codes, capabilities, opaque handles, session lifecycle, model and tensor accessors, and the six vtable types for pluggable modules.
- **Public interface.** `eosllm.h` (version, `eos_status_t`, `eos_caps_t`, session API, `eos_tokenizer_vt_t`); `model.h` (`eos_model_*`, `eos_stream_t`, `eos_format_vt_t`); `tensor.h` (`eos_dtype_t`, including quantised dtypes `EOS_DT_Q8_0` = 32 to `EOS_DT_CALIBRTD` = 37); `backend.h` (`eos_backend_ops_t` with seven kernel slots, `eos_backend_vt_t` with name, priority and probe); `quant.h` (`eos_quant_layout_t`, `eos_quant_vt_t`); `modality.h`; `scheduler.h`; `os.h` (`eos_os_shim_t`).
- **Internal structure.** Plain C99 headers with `extern "C"` guards. Structs passed by value carry `_reserved` bytes and the rule "zero means default", so fields can be appended ([`eosllm.h`](../../include/eosllm/eosllm.h), `eos_session_params_t` and `eos_caps_t`).
- **Dependencies.** `<stddef.h>` and `<stdint.h>` only.
- **Tests.** `test_version_and_caps`, `test_status_strings` and `test_backend_available` in [`tests/unit/test_runner.c`](../../tests/unit/test_runner.c). The ABI freeze list is in [`docs/abi.md`](../abi.md), section "v1.0.0 freeze candidate".

### Core (`src/core/`)

- **Responsibility.** Owns the single process-wide registry, wires default modules, builds the per-session kernel dispatch table, owns session and model lifecycles, and implements the error and capability calls.
- **Public interface.** Every non-module entry point in the ABI: `eos_init_defaults`, `eos_*_register`, `eos_os_provide`, `eos_model_*`, `eos_session_*`, `eos_caps`, `eos_backend_available`, `eos_status_str`, `eos_last_error`, `eos_free`, `eos_tensor_*`.
- **Internal structure.**
  - [`internal.h`](../../src/core/internal.h): `eosi_registry_t` with fixed tables (16 backends, 16 quantisation schemes, 8 modalities, 4 tokenizers, 8 schedulers, 4 formats), one OS shim, and `defaults_initialized` and `frozen` flags; wrappers `eosi_alloc`, `eosi_free`, `eosi_now_ns`, `eosi_log`; macro `EOSI_LOG_ERROR`, which logs and also sets the last-error slot.
  - [`model_internal.h`](../../src/core/model_internal.h): `struct eos_model` is an ops table (`eosi_model_ops_t`: tensor and metadata accessors) plus an opaque format implementation; `struct eos_tensor` points into the model's owned buffer.
  - [`init.c`](../../src/core/init.c): chooses the Win32 shim on Windows and POSIX elsewhere, then calls six `*_register_all` functions in a fixed order (backends, quantisation, modalities, tokenizers, formats, schedulers).
  - [`session.c`](../../src/core/session.c): `eos_session_open` freezes the registry, builds the dispatch table (`build_dispatch`: priority-0 backends first, then priorities 1 to 255 override one slot at a time when their probe returns `EOS_OK`), opens the text decoder, the `bpe` tokenizer and the named scheduler (default `greedy`). `eos_session_feed` tokenises the prompt and prefills all tokens except the last, which it keeps as the seed for the next step.
  - [`model.c`](../../src/core/model.c): adapts the OS shim's file calls into an `eos_stream_t` and tries each registered format's `probe`, then `open`.
  - [`error.c`](../../src/core/error.c) holds the thread-local last-error buffer; [`caps.c`](../../src/core/caps.c) fills `eos_caps_t` from `EOSLLM_HAVE_*` macros and runtime probes.
- **Dependencies.** Every module's `register_all` entry point, the OS shim, `src/modality/text/text.h` and `src/sched/sched_internal.h`.
- **Tests.** `test_init_defaults`, `test_session_lifecycle`, `test_registry_frozen`, `test_model_open_no_file` and `test_eos_free` in [`tests/unit/test_runner.c`](../../tests/unit/test_runner.c); `make smoke-all` checks last-error text for four failure shapes ([`Makefile`](../../Makefile)).

```mermaid
sequenceDiagram
  participant H as Host
  participant S as session.c
  participant R as registry.c
  participant T as modality/text
  participant K as tokenizer bpe
  participant G as sched greedy
  H->>S: eos_session_open(model, params)
  S->>R: set frozen = 1
  S->>R: build_dispatch: priority 0, then 1 to 255 if probe OK
  S->>T: eosi_text_open(model, ops, max_context)
  S->>K: open(model)
  S->>G: open, then eosi_greedy_attach(text, logits)
  S-->>H: EOS_OK and session handle
  H->>S: eos_session_feed(TEXT, prompt)
  S->>K: encode
  S->>T: eosi_text_step for every token but the last
  S->>G: eosi_greedy_seed(last token)
```

### Format readers and writer (`src/format/`)

- **Responsibility.** Turn model bytes into an `eos_model_t`; write `.eosm` files.
- **Public interface.** Two `eos_format_vt_t` entries, registered by [`register_all.c`](../../src/format/register_all.c) in the order GGUF, then `.eosm`. The writer and converter are internal: `eosi_eosm_write` and `eosi_eosm_from_model` in [`eosm_internal.h`](../../src/format/eosm/eosm_internal.h).
- **Internal structure.**
  - [`gguf/gguf.c`](../../src/format/gguf/gguf.c): magic `0x46554747`, version 3, default alignment 32. It reads the whole file into one buffer; a two-pass parse sizes a string pool before interning keys, values and tensor names. `map_ggml_dtype` accepts F32, F16, Q8_0 and Q4_K and rejects other GGML types.
  - [`eosm/eosm.c`](../../src/format/eosm/eosm.c): reads the whole file, verifies the 32-byte SHA-256 trailer before parsing any section, then reads the header, capability bits, metadata, tensor manifest, calibration tables and load-group index (layout in [`docs/file_format.md`](../file_format.md)).
  - [`eosm/writer.c`](../../src/format/eosm/writer.c) and [`eosm/from_model.c`](../../src/format/eosm/from_model.c): serialise a filtered metadata set and byte-for-byte tensor data from any opened model, then append the trailer.
- **Dependencies.** Core model ops, `src/util/sha256.c`, `src/util/f16.h`.
- **Tests.** `test_gguf_synthetic_roundtrip`, `test_eosm_roundtrip` and `test_eosm_from_model_roundtrip` in [`tests/unit/test_runner.c`](../../tests/unit/test_runner.c); libFuzzer harnesses [`tests/fuzz/fuzz_gguf.c`](../../tests/fuzz/fuzz_gguf.c) and [`tests/fuzz/fuzz_eosm.c`](../../tests/fuzz/fuzz_eosm.c) with seed builders and committed seeds under [`tests/fuzz/`](../../tests/fuzz/); `--smoke-bad-magic` and `--smoke-empty-stream` in `make smoke-all`.

```mermaid
flowchart LR
  P["eos_model_open(path)"] --> ST["eos_stream_t over OS shim file calls"]
  ST --> PG{"gguf_probe: magic GGUF?"}
  PG -->|"yes"| OG["gguf_open: whole-file buffer, two-pass parse"]
  PG -->|"no"| PE{"eosm_probe: magic EOSM?"}
  PE -->|"yes"| OE["eosm_open: SHA-256 trailer first, then sections"]
  PE -->|"no"| NF["EOS_E_FORMAT: no format matched"]
  OG --> M["eos_model_t: ops table plus implementation"]
  OE --> M
  M -->|"eosi_eosm_from_model"| W["writer.c: .eosm bytes plus trailer"]
```

### Kernels (`src/kernels/`)

- **Responsibility.** Numeric kernels behind `eos_backend_ops_t`: `matmul_f32`, `matmul_q`, `rmsnorm`, `softmax`, `rope`, `silu`, `gelu`.
- **Public interface.** One `eos_backend_vt_t` per ISA, registered by [`register_all.c`](../../src/kernels/register_all.c): `scalar` (priority 0, no probe), `wasm_simd128` (35), `arm_neon` (40), `hexagon_hvx` (40), `riscv_v` (45), `x86_avx2` (50), `arm_sve` (55), `x86_avx512` (60), `npu` (80).
- **Internal structure.** [`scalar/`](../../src/kernels/scalar/) implements all seven ops; its `matmul_q` handles Q8_0 and Q4_K and returns `EOS_E_UNSUPPORTED` for other dtypes ([`scalar/register.c`](../../src/kernels/scalar/register.c)). [`avx2/`](../../src/kernels/avx2/) supplies `matmul_f32` and a Q4_K `matmul_q` (float and int8 variants in [`matmul_q4_k.c`](../../src/kernels/avx2/matmul_q4_k.c) and [`matmul_q4_k_int8.c`](../../src/kernels/avx2/matmul_q4_k_int8.c)) behind a CPUID probe ([`avx2.c`](../../src/kernels/avx2/avx2.c)). [`neon/`](../../src/kernels/neon/) supplies `matmul_f32` and a fused Q4_K `matmul_q`. Every other ISA directory registers a vtable whose probe returns `EOS_E_UNSUPPORTED`, so it never enters a dispatch table.
- **Dependencies.** ISA intrinsics headers; `src/util/f16.h`.
- **Tests.** `test_matmul_f32`, `test_matmul_q8_oracle_gguf`, `test_matmul_q4_k_oracle`, `test_matmul_q8_0_random_stress`, `test_matmul_q4_k_all_subblocks`, `test_rmsnorm_softmax`, `test_silu_gelu_rope`, `test_avx2_q4_k_parity`, `test_avx2_q4_k_int8_parity` and `test_neon_q4_k_parity` in [`tests/unit/test_runner.c`](../../tests/unit/test_runner.c). Parity tests run only on a host where that ISA is compiled in. `eosllm-bench` measures the matmuls.

```mermaid
flowchart TB
  REGK["kernels/register_all.c"] --> SC["scalar, priority 0: all seven ops"]
  REGK --> AV["x86_avx2, priority 50: matmul_f32, matmul_q Q4_K"]
  REGK --> NE["arm_neon, priority 40: matmul_f32, matmul_q Q4_K"]
  REGK --> STB["avx512, sve, rvv, hvx, npu, wasm: probe returns EOS_E_UNSUPPORTED"]
  SC --> BD["build_dispatch in session.c"]
  AV -->|"probe OK"| BD
  NE -->|"probe OK"| BD
  STB -.->|"never merged"| BD
  BD --> OPS["eos_backend_ops_t per session"]
```

### Quantisation (`src/quant/`)

- **Responsibility.** Block layouts and quantise/dequantise for quantised dtypes.
- **Public interface.** `eos_quant_vt_t` entries found by name with `eos_quant_find` ([`quant.h`](../../include/eosllm/quant.h)). `q8_0`, `q4_k` and `q1_58` are implemented ([`q8_0.c`](../../src/quant/q8_0.c), [`q4_k.c`](../../src/quant/q4_k.c), [`q1_58.c`](../../src/quant/q1_58.c)). `q2_k` is off by default and returns `EOS_E_UNSUPPORTED` ([`q2_k.c`](../../src/quant/q2_k.c)). `mixed` and `calibrated` register a name whose `quantize` and `dequantize` return `EOS_E_UNSUPPORTED` ([`mixed.c`](../../src/quant/mixed.c), [`calibrated.c`](../../src/quant/calibrated.c)).
- **Internal structure.** One translation unit per scheme behind `EOSLLM_HAVE_QUANT_*`; registration order in [`register_all.c`](../../src/quant/register_all.c). Defaults in [`build/config.mk.in`](../../build/config.mk.in) enable Q8_0, Q4_K, Q1_58, MIXED and CALIBRATED and disable Q2_K.
- **Dependencies.** `src/util/f16.h`; core registry.
- **Tests.** `test_q8_0_dequant_quant_roundtrip`, `test_q1_58_roundtrip` and the `test_f16_*` cases in [`tests/unit/test_runner.c`](../../tests/unit/test_runner.c). Scheme notes are in [`docs/quant_schemes.md`](../quant_schemes.md).

### Tokenizers (`src/tokenizer/`)

- **Responsibility.** Text to token ids and back.
- **Public interface.** `eos_tokenizer_vt_t` named `bpe` ([`bpe.c`](../../src/tokenizer/bpe.c)) and `spm` (stub, [`spm.c`](../../src/tokenizer/spm.c)). The session always looks up `bpe` ([`src/core/session.c`](../../src/core/session.c)).
- **Internal structure.** `bpe_open_from_model` loads `tokenizer.ggml.tokens`, `tokenizer.ggml.merges`, `tokenizer.ggml.token_type`, the BOS and EOS ids and `tokenizer.ggml.pre` from model metadata; it builds a token hash and a merge-pair hash and resolves special tokens, longest first. `bpe_encode` splits on special tokens and applies ranked merges per segment; `bpe_decode` maps byte tokens back to bytes and reports the required size when the caller's buffer is too small.
- **Dependencies.** Model metadata accessors.
- **Tests.** `test_bpe_synthetic` in [`tests/unit/test_runner.c`](../../tests/unit/test_runner.c); [`tests/cli/test_prompt_context.sh`](../../tests/cli/test_prompt_context.sh) and [`tests/cli/test_stop_at_eos.sh`](../../tests/cli/test_stop_at_eos.sh) exercise it end to end.

### Modalities (`src/modality/`)

- **Responsibility.** Model-family forward passes. Only text is implemented.
- **Public interface.** `eos_modality_vt_t` named `text` ([`text/text.c`](../../src/modality/text/text.c)); vision and audio register stubs ([`vision/vision.c`](../../src/modality/vision/vision.c), [`audio/audio.c`](../../src/modality/audio/audio.c)); [`fusion.c`](../../src/modality/fusion.c) is not called by [`register_all.c`](../../src/modality/register_all.c). The session calls the internal `eosi_text_open`, `eosi_text_step` and `eosi_text_close` directly ([`text/text.h`](../../src/modality/text/text.h)).
- **Internal structure.** `eosi_text_open` reads `general.architecture`, then `<arch>.embedding_length`, `block_count`, `attention.head_count`, optional `attention.head_count_kv`, `feed_forward_length`, `context_length`, `rope.freq_base` and `attention.layer_norm_rms_epsilon`. It looks up `token_embd.weight`, `output_norm.weight`, `output.weight` and per-layer `blk.{i}.attn_*` and `blk.{i}.ffn_*` tensors, then allocates one F32 K cache and one V cache laid out `[layer][pos][n_kv_head * head_dim]` and a scratch buffer. `eosi_text_step` appends one token and writes `n_vocab` logits; it refuses a token id outside the vocabulary and a position past `max_context`.
- **Dependencies.** The session's `eos_backend_ops_t`, model accessors, `src/util/f16.h`.
- **Tests.** No unit test opens a real decoder. [`tests/cli/test_stop_at_eos.sh`](../../tests/cli/test_stop_at_eos.sh) and [`tests/cli/test_prompt_context.sh`](../../tests/cli/test_prompt_context.sh) generate from a tiny Llama GGUF that the scripts build. Golden tests against real models need files that [`tools/fetch_test_models.sh`](../../tools/fetch_test_models.sh) downloads; none runs in CI.

```mermaid
flowchart LR
  ARCH["general.architecture: llama or qwen2"] --> HP["Hyperparameters from arch.* keys"]
  HP --> TEN["Tensor lookup: token_embd, output_norm, output, blk.i.*"]
  TEN --> KV["K and V cache: layer x pos x kv_dim, F32"]
  KV --> STEP["eosi_text_step: embed, per layer rmsnorm, QKV, RoPE, attention, FFN"]
  STEP --> LOG["n_vocab logits to greedy argmax"]
```

### Schedulers (`src/sched/`)

- **Responsibility.** Choose the next token from logits.
- **Public interface.** `eos_sched_vt_t` named `greedy` ([`greedy.c`](../../src/sched/greedy.c)). The `deadline` and `batched` stubs return `EOS_E_UNSUPPORTED` from `open` and `step` and are off by default ([`deadline.c`](../../src/sched/deadline.c), [`batched.c`](../../src/sched/batched.c)). [`paged_kv.c`](../../src/sched/paged_kv.c) and [`speculative.c`](../../src/sched/speculative.c) are not called by [`register_all.c`](../../src/sched/register_all.c).
- **Internal structure.** Greedy state holds the text decoder, a logits buffer allocated at session open and the seed token; `greedy_step` runs one decoder step and returns the argmax. The helpers `eosi_greedy_attach` and `eosi_greedy_seed` are internal ([`sched_internal.h`](../../src/sched/sched_internal.h)).
- **Dependencies.** Text modality.
- **Tests.** Covered by the session and CLI tests above; there is no scheduler-specific unit test.

### OS shims (`src/os/`)

- **Responsibility.** The only code that touches the host OS: aligned allocation, monotonic clock, file open, read, seek, size and close, and logging.
- **Public interface.** `eos_os_use_posix` ([`posix.c`](../../src/os/posix.c)) and the internal `eosi_os_use_win32` ([`win32.c`](../../src/os/win32.c)); [`zephyr.c`](../../src/os/zephyr.c), [`freertos.c`](../../src/os/freertos.c), [`baremetal.c`](../../src/os/baremetal.c) and [`wasm.c`](../../src/os/wasm.c) are stubs.
- **Internal structure.** Each shim fills an `eos_os_shim_t` and passes it to `eos_os_provide`. The POSIX shim logs to stderr with a level prefix.
- **Dependencies.** libc (POSIX) or the Win32 API.
- **Tests.** Every unit test runs through `eos_init_defaults`; the Win32 shim builds and runs `make test` on the `windows-2022` CI leg ([`ci.yml`](../../.github/workflows/ci.yml)).

### Utilities (`src/util/`)

- **Responsibility.** Dependency-free helpers.
- **Interface (internal).** `eosi_sha256_init`, `eosi_sha256_update`, `eosi_sha256_final` and `eosi_sha256` ([`sha256.h`](../../src/util/sha256.h)); FP16 conversion inlines in [`f16.h`](../../src/util/f16.h).
- **Dependencies.** None.
- **Tests.** `test_sha256_known_answers`, `test_f16_roundtrip`, `test_f16_round_half_even` and `test_f16_subnormal` in [`tests/unit/test_runner.c`](../../tests/unit/test_runner.c).

### `eosllm-cli` (`tools/eosllm-cli/`)

- **Responsibility.** Command-line generation and diagnostics.
- **Public interface.** `--model`, `--prompt`, `--n` or `--max-tokens`, `--ctx`, `--scheduler`, `--stream-jsonl`, `--smoke`, `--smoke-bad-magic`, `--smoke-empty-stream`, `--last-error`, `--caps`, `--metadata`, `--version`, `--help` ([`main.c`](../../tools/eosllm-cli/main.c), [`docs/cli.md`](../cli.md)).
- **Internal structure.** `run_smoke` builds a synthetic GGUF in memory (`gg_put`, `gg_u32`, `gg_lstr`) and opens it through the GGUF vtable it finds in the registry; `parse_count` validates numeric options; `jsonl_error_done` writes the terminating JSON Lines record on failure.
- **Dependencies.** `libeosllm.a` public headers and the engine-internal header `src/core/internal.h` (registry access).
- **Tests.** `make smoke-all`; scripts in [`tests/cli/`](../../tests/cli/): `test_stop_at_eos.sh`, `test_prompt_context.sh` and `test_metadata_file_type.sh` run in CI, `test_count_args.sh` runs only in `make smoke-all`; the `test_jsonl_*` cases in the unit runner.

### `eosllm-server` (`tools/eosllm-server/`)

- **Responsibility.** Local HTTP/1.1 and SSE front end for clients that cannot link the library.
- **Public interface.** Options `--port`, `--bind`, `--allow-origin`, `--help`, `--version`; routes `GET /healthz`, `GET /caps` and `POST /generate` (request format in [`docs/server.md`](../server.md); code in [`main.c`](../../tools/eosllm-server/main.c)). Registry metadata is in [`server.json`](../../server.json).
- **Internal structure.** `main` opens one listening socket and runs a blocking accept loop. `serve_one` reads a request up to `HTTP_MAX_REQ_BYTES` (64 KiB), routes it, and answers with `respond_text`, `respond_400`, `respond_404`, `respond_405`, `respond_413` or an SSE stream (`begin_sse`, `sse_event`). `handle_generate` runs one generation per request, streams `token` events and one `done` event, then releases its resources. `render_caps_json` mirrors `--caps`. Sockets are POSIX or Winsock behind the `SOCKET` and `close_socket` macros.
- **Dependencies.** Public headers only; `ws2_32` on Windows ([`Makefile`](../../Makefile), `SERVER_LDLIBS`).
- **Tests.** [`tests/server/test_content_length.sh`](../../tests/server/test_content_length.sh) runs in CI; `make server-smoke` checks `/healthz` and `/caps` locally.

```mermaid
sequenceDiagram
  participant C as Local client
  participant M as main accept loop
  participant O as serve_one
  participant G as handle_generate
  participant L as libeosllm
  C->>M: TCP connect on the bind address
  M->>O: one connection at a time
  O->>O: read headers and body, at most 64 KiB
  alt GET healthz or caps
    O-->>C: 200 with text or caps JSON
  else POST generate
    O->>G: request body
    G->>L: open model and session, feed prompt
    G-->>C: SSE token events
    G-->>C: SSE done event
    G->>L: close session and model
  else anything else
    O-->>C: 400, 404, 405 or 413
  end
```

### `eosllm-bench` (`tools/eosllm-bench/`, `tools/bench_diff.py`)

- **Responsibility.** Microbenchmarks of `matmul_f32` and `matmul_q` per registered backend, and regression comparison.
- **Public interface.** `eosllm-bench [--shapes-only]`; `make benchmark` writes `docs/benchmarks/host.json`; `make bench-diff` runs [`tools/bench_diff.py`](../../tools/bench_diff.py) against `docs/benchmarks/baseline-<arch>.json` (only [`baseline-x86_64.json`](../benchmarks/baseline-x86_64.json) is committed).
- **Internal structure.** `find_backend` reads the registry directly; `n_iters_for` scales iterations by shape; `emit` prints one JSON record per backend, op and shape.
- **Dependencies.** Engine-internal header `src/core/internal.h`; Python 3 for `bench_diff.py`.
- **Tests.** [`tests/unit/test_bench_diff.py`](../../tests/unit/test_bench_diff.py); `make sanitize-bench`.

### `eosllm-convert`, C (`tools/eosllm-convert/main.c`)

- **Responsibility.** Lossless GGUF to `.eosm` conversion.
- **Public interface.** `eosllm-convert from-gguf <input.gguf> -o <output.eosm>`.
- **Internal structure.** Opens the GGUF through the registered reader, keeps the metadata keys listed in a fixed Llama-style table (`key_present`), calls `eosi_eosm_from_model` and writes the buffer to disk.
- **Dependencies.** Engine-internal header `src/format/eosm/eosm_internal.h`. The writer is not in the public ABI, so the tool must be built from the same tree as the library.
- **Tests.** `test_eosm_from_model_roundtrip` covers the same code path in the unit runner; no CI step runs the binary.

### Python tools (`tools/eosllm-convert/eosllm_convert/`, `tools/eosllm-quant-lab/`)

- **Responsibility.** Python command `eosllm-convert` with sub-commands `from-hf`, `from-gguf` and `calibrate`; quantisation lab scaffold `eosllm-quant-lab`.
- **Internal structure.** `cmd_from_gguf` finds the C binary (`_find_convert_binary`) and runs it; `cmd_from_hf` and `cmd_calibrate` are stubs ([`cli.py`](../../tools/eosllm-convert/eosllm_convert/cli.py)). The quant lab `main` is a scaffold ([`eosllm_quant_lab/cli.py`](../../tools/eosllm-quant-lab/eosllm_quant_lab/cli.py)).
- **Dependencies.** Declared in the two `pyproject.toml` files (see [DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md#python-tools-and-tests)).
- **Tests.** None.

### Repository check scripts (`tools/*.sh`)

- **Responsibility and interface.** `make check-errors` runs [`check_error_strings.sh`](../../tools/check_error_strings.sh): every `EOSI_LOG_ERROR` string in `src/` is unique. `make check-includes` runs [`check_includes.sh`](../../tools/check_includes.sh): no file under `src/` includes from `tests/`, `tools/` or `build/`. `make stat` runs [`stat.sh`](../../tools/stat.sh) (file, site and line counts). [`fetch_test_models.sh`](../../tools/fetch_test_models.sh) downloads test GGUF files and checks recorded SHA-256 values. [`validate_release_pipeline.sh`](../../tools/validate_release_pipeline.sh) parses every workflow YAML file and the extension JSON manifests.
- **Dependencies.** bash, grep, sed, find, curl.
- **Tests.** `make all-checks` runs `check-errors` and `check-includes`; the release job `build-linux-x86_64` runs `make all-checks` ([`release.yml`](../../.github/workflows/release.yml)).

### Release scripts (`tools/release/`)

- **Responsibility and interface.** [`build_macos_universal.sh`](../../tools/release/build_macos_universal.sh) builds arm64 and x86_64 and joins them with `lipo`; [`sign_and_notarize_macos.sh`](../../tools/release/sign_and_notarize_macos.sh) and [`sign_windows.ps1`](../../tools/release/sign_windows.ps1) sign when the platform secrets exist.
- **Dependencies.** Xcode command-line tools; Windows SDK `signtool`.
- **Tests.** Run only inside [`release.yml`](../../.github/workflows/release.yml).

### VS Code extension (`vscode-extension/`)

- **Responsibility.** Editor chat over the CLI.
- **Public interface.** Commands `eosllm.runPrompt` and `eosllm.openChat`, view `eosllm.chatView`, settings `eosllm.modelPath`, `eosllm.maxTokens` and `eosllm.binDir` ([`package.json`](../../vscode-extension/package.json)).
- **Internal structure.** `EosllmSession` in [`src/extension.ts`](../../vscode-extension/src/extension.ts) spawns `eosllm-cli --stream-jsonl` per prompt and feeds each JSON line to the webview ([`src/webview/chat.html`](../../vscode-extension/src/webview/chat.html)). The CLI binary is located through the `eosllm.binDir` setting.
- **Dependencies.** Node.js, `@types/vscode`, and the `eosllm-cli` JSON Lines protocol ([`docs/cli.md`](../cli.md)).
- **Tests.** The protocol shape is checked by the `test_jsonl_*` cases in the C unit runner; the extension has no test suite.

### Browser extension (`browser-extension/`)

- **Responsibility.** Browser chat over the local server.
- **Public interface.** Manifest V3 with the `storage` permission and host permissions for `localhost:7777` and `127.0.0.1:7777` ([`manifest.json`](../../browser-extension/manifest.json)); popup and options pages.
- **Internal structure.** [`src/background.ts`](../../browser-extension/src/background.ts) reads settings from `chrome.storage.local`, posts to `<serverUrl>/generate`, parses the SSE stream and relays tokens to [`src/popup.ts`](../../browser-extension/src/popup.ts) with `chrome.runtime` messages.
- **Dependencies.** Vite, `@crxjs/vite-plugin`, `web-ext` ([`package.json`](../../browser-extension/package.json)).
- **Tests.** None.

### Build system (`Makefile`, `build/`)

- **Responsibility.** One native build for library, tools, tests, sanitisers, fuzzers and checks.
- **Public interface.** Targets listed in [EXECUTION-FLOW.md](EXECUTION-FLOW.md#entry-points); variables `CC`, `BUILD`, `SAN`, `CFLAGS_EXTRA`, `LDFLAGS_EXTRA` and every `EOSLLM_HAVE_*` flag.
- **Internal structure.** [`build/config.mk.in`](../../build/config.mk.in) holds flag defaults (`make config` copies it to `build/config.mk`). The [`Makefile`](../../Makefile) turns each flag into a `-D` define, enables AVX2 on an x86_64 host whose `/proc/cpuinfo` lists it and NEON on `aarch64` or `arm64` hosts, and skips auto-detection when `CC` names a cross compiler. [`build/toolchains/win32-x86_64.mk`](../../build/toolchains/win32-x86_64.mk) sets the MinGW tools, `EOSLLM_HAVE_WIN32=1` and `EOSLLM_HAVE_POSIX=0`. Compiler flags start with `-std=c99 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes`.
- **Dependencies.** GNU make, a C99 compiler, `ar`, `ranlib`.
- **Tests.** Every CI job starts with `make` ([`ci.yml`](../../.github/workflows/ci.yml)).

```mermaid
flowchart LR
  CFG["build/config.mk.in defaults"] --> MK["Makefile: FLAGS to -D defines"]
  HOSTA["uname -m and /proc/cpuinfo"] -->|"native builds only"| MK
  TC["build/toolchains/win32-x86_64.mk"] -->|"cross build"| MK
  MK --> LIB["libeosllm.a"]
  LIB --> TOOLS["eosllm-cli, -bench, -convert, -server"]
  LIB --> TR["tests/unit/test_runner"]
  LIB --> FZ["fuzz-eosm, fuzz-gguf with clang"]
  TR --> CHK["test, sanitize, determinism"]
  TOOLS --> SM["smoke-all, server-smoke, sanitize-cli, benchmark"]
```

### Tests (`tests/`)

- **Responsibility.** Evidence for the engine and tools.
- **Structure.**
  - [`tests/unit/test_runner.c`](../../tests/unit/test_runner.c): one C binary with 31 test functions (named in the subsections above); `make test` builds and runs it.
  - [`tests/cli/`](../../tests/cli/) and [`tests/server/`](../../tests/server/): shell regression tests for the CLI and the server.
  - [`tests/fuzz/`](../../tests/fuzz/): libFuzzer harnesses, seed-corpus builders, committed seeds and [`run_smoke_san.sh`](../../tests/fuzz/run_smoke_san.sh); `make smoke-all` uses [`test_metadata.sh`](../../tests/fuzz/test_metadata.sh).
  - [`tests/data/`](../../tests/data/): a README listing the model files, the tests that use them and their sources; the files are not committed and their SHA-256 values live in `tools/fetch_test_models.sh`.
  - Python suites [`tests/unit/test_unit_core.py`](../../tests/unit/test_unit_core.py), [`tests/functional/`](../../tests/functional/), [`tests/simulation/`](../../tests/simulation/) and [`tests/performance/`](../../tests/performance/): the repository README says they "do not call `libeosllm`". [`run_all_tests.py`](../../run_all_tests.py) runs them with pytest.
  - [`tests/test_emulation_simulation.c`](../../tests/test_emulation_simulation.c) and [`tests/test_performance_benchmarks.c`](../../tests/test_performance_benchmarks.c): standalone programs that do not call the engine. No Makefile target, workflow or `run_all_tests.py` entry builds them (`rg` finds no reference).
- **Dependencies.** C toolchain; clang for fuzzing; bash and Python 3 for the scripts; pytest for the Python suites.

```mermaid
flowchart TB
  UT["tests/unit/test_runner.c: 31 C tests"] -->|"make test"| CI["ci.yml test job"]
  CLIT["tests/cli: 3 of 4 scripts"] --> CI
  SRVT["tests/server/test_content_length.sh"] --> CI
  PY["Python suites: no libeosllm calls"] --> CI
  FZ["tests/fuzz harnesses"] -->|"make fuzz-eosm, fuzz-gguf"| LOC["Local only"]
  CNT["tests/cli/test_count_args.sh"] -->|"make smoke-all"| LOC
  ORPH["tests/test_*.c programs"] -.->|"no target"| NONE["Not built"]
```

### CI and release workflows (`.github/workflows/`)

- **Responsibility.** Build, test, scan and release. The eleven files, their jobs, triggers and allowlist status are in [EXECUTION-FLOW.md](EXECUTION-FLOW.md#build-test-and-release-flow).
- **Interface to the organisation.** [`linked-issue.yml`](../../.github/workflows/linked-issue.yml) calls `.github` `linked-issue-policy.yml` at a full commit; [`server-json.yml`](../../.github/workflows/server-json.yml) calls `.github` `reusable-server-json.yml` at `@master` with `expected_version: "0.1.0"`. [`.github/PULL_REQUEST_TEMPLATE.md`](../../.github/PULL_REQUEST_TEMPLATE.md) is the pull-request template.

### Reference documentation (`docs/`)

- **Responsibility.** Human reference for every surface. Each file is reconciled with this set in the README ([In-repository design documents](README.md#in-repository-design-documents)).
- **Contents.** [`abi.md`](../abi.md), [`cli.md`](../cli.md), [`server.md`](../server.md), [`file_format.md`](../file_format.md), [`threat_model.md`](../threat_model.md), [`porting.md`](../porting.md), [`quant_schemes.md`](../quant_schemes.md), [`release.md`](../release.md), [`benchmarks.md`](../benchmarks.md) with [`benchmarks/`](../benchmarks/), [`architecture.md`](../architecture.md), the Track 1 notes in [`track1/`](../track1/), wiki pages in [`wiki/`](../wiki/), the organisation build-chain manifest [`manifest.json`](../manifest.json), and media in [`screenshots/`](../screenshots/) and [`videos/`](../videos/).

### Agent scaffold and governance files

- **Responsibility.** Working rules for coding agents and contributors. [`AGENTS.md`](../../AGENTS.md) and [`CLAUDE.md`](../../CLAUDE.md) describe the repository; [`.ai/`](../../.ai/) holds ten role prompts (architect, backend, docs, frontend, performance, planner, release, reviewer, security, testing). [`HANDOFF.md`](../../HANDOFF.md), [`MEMORY.md`](../../MEMORY.md), [`MODES.md`](../../MODES.md), [`ORCHESTRATION.md`](../../ORCHESTRATION.md), [`QUALITY.md`](../../QUALITY.md), [`SECURITY-STANDARDS.md`](../../SECURITY-STANDARDS.md), [`TASKS.md`](../../TASKS.md), [`TESTING.md`](../../TESTING.md) and [`VERIFY.md`](../../VERIFY.md) carry the marker `generated: eos-ai-scaffold`. [`llms.txt`](../../llms.txt) and [`llms-full.txt`](../../llms-full.txt) are machine-readable summaries.
- **Design home.** The organisation design has no component for these files. They are repository process, not runtime or build components, so no design placement is needed.

### Packaging and metadata

- [`server.json`](../../server.json): registry entry checked by `server-json.yml`.
- [`Dockerfile`](../../Dockerfile): a generic Python service template that does not build the engine (gap tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68)).
- [`CITATION.cff`](../../CITATION.cff), [`LICENSE`](../../LICENSE), [`NOTICE`](../../NOTICE), [`CHANGELOG.md`](../../CHANGELOG.md), [`SECURITY.md`](../../SECURITY.md) and [`CONTRIBUTING.md`](../../CONTRIBUTING.md).
- [`codecov.yml`](../../codecov.yml) and [`.coveragerc`](../../.coveragerc): coverage configuration for the Python unit tests.

## Extension points

- **New kernel backend, quantisation scheme, modality, tokenizer, scheduler or format.** Implement the vtable in the matching public header and add the module to its `register_all.c` (for example [`src/kernels/register_all.c`](../../src/kernels/register_all.c)). Each `register_all` treats `EOS_E_UNSUPPORTED` from a module as "not compiled in" and continues ([`src/sched/register_all.c`](../../src/sched/register_all.c)). The porting guide is [`docs/porting.md`](../porting.md).
- **New OS shim.** Fill an `eos_os_shim_t` (allocation, monotonic clock, file I/O, logging) and pass it to `eos_os_provide` ([`include/eosllm/os.h`](../../include/eosllm/os.h)). The header says file I/O "may be NULL on MCU targets"; no public entry point opens a model from a host-supplied stream at this commit (`eos_stream_t` is used only by the format vtable in [`include/eosllm/model.h`](../../include/eosllm/model.h)).
- **Compile-time selection.** `EOSLLM_HAVE_*` flags in [`build/config.mk.in`](../../build/config.mk.in).
- **Registry limits.** Up to 16 backends, 16 quantisation schemes, 8 modalities, 4 tokenizers, 8 schedulers and 4 formats ([`src/core/internal.h`](../../src/core/internal.h)).
- **NPU delegate.** [`docs/porting.md`](../porting.md), section "Port a new NPU delegate", plans a sub-graph delegate behind the `npu` backend; today [`src/kernels/npu/npu.c`](../../src/kernels/npu/npu.c) is a stub. The organisation design gives accelerator delegates to eAI (see the gaps below).

## Current state

- The engine is a single static library with a vtable registry; the core reaches modules only through registration ([`docs/architecture.md`](../architecture.md), section "Module registration"; [`src/core/registry.c`](../../src/core/registry.c)).
- The working path is GGUF or `.eosm` model, BPE tokenizer, text modality, greedy scheduler, scalar plus AVX2 or NEON kernels, and the POSIX or Win32 shim ([`README.md`](../../README.md), section "Status").
- Sampling parameters `temperature`, `top_k`, `top_p` and the `arena_bytes` field exist in `eos_session_params_t` ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h)) but are not referenced in `src/` (`rg 'arena_bytes|top_k|top_p|temperature' src` matches only a comment in [`src/sched/greedy.c`](../../src/sched/greedy.c)). The README lists top-k and top-p sampling as planned.
- The session allocates through the OS shim at open and in `eos_session_feed` ([`src/core/session.c`](../../src/core/session.c)).
- Three of the four C tools include engine-internal headers: `eosllm-cli` and `eosllm-bench` include `src/core/internal.h`, and `eosllm-convert` includes `src/format/eosm/eosm_internal.h`. Only `eosllm-server` uses public headers alone ([`tools/`](../../tools/)).
- The public prefix is `eos_` for functions and types and `EOS_` or `EOSLLM_` for constants ([`README.md`](../../README.md), section "Naming").

## Target state (v10.2.1)

- **EC11 adapter component.** A component that maps eLLM sessions onto the eAI model/task contract (EC11), so that eAI admission (digest, signature, rights, budgets) precedes any eLLM load (EI20; ADR-207 decisions 3 and 4). Where it lives (eLLM, eAI, or a shim in both) is for the EI20 adapter record.
- **Tensor and conversational interfaces kept apart.** Register entry V1014 (owner eAI/eLLM) asks for binary caller-owned typed tensors separate from the text and tool API, with shape, size and lifetime checks. eLLM's ABI is the text side.
- **LLM catalogue and runtime from eAI.** EI20 moves eAI's LLM catalogue and runtime into eLLM. The landing component and its relation to the "general model registry authority" that eLLM must not own (organisation `architecture.md` §2) need a decision.
- **Status codes.** Public status codes become stable and namespaced under EC17, with unknown-code handling and retryability.
- **Owners.** CODEOWNERS names an owner per component path (adoption map; OD-7).

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| No landing place or authority rule for the LLM catalogue that EI20 moves into eLLM | No catalogue or registry component exists under [`src/`](../../src/) or [`tools/`](../../tools/). This repository's own design note puts the model registry in ebuild (`.ebuild/models.json`, produced by `ebuild quantize`) ([`docs/track1/orchestrator.md`](../track1/orchestrator.md)). Organisation `architecture.md` §2 says eLLM must not own "general model registry authority" | EI20; ADR-207 decision 4; organisation `architecture.md` §2 | EI20 ([eAI#199](https://github.com/embeddedos-org/eAI/issues/199)) |
| eLLM's public symbol and status namespace overlaps the eos runtime | eLLM declares `eos_free`, `eos_backend_register` and `EOS_OK` ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h), [`include/eosllm/backend.h`](../../include/eosllm/backend.h)). eos at `72237db` declares `eos_free` in `kernel/include/eos/mem.h`, `eos_backend_register` in `include/eos/backend.h` and `EOS_OK` in `core/include/eos/error.h`. One image that links both would have conflicting definitions. [`README.md`](../../README.md) says a rename "needs its own decision record" | EC17 (stable namespaced codes); end-to-end flow stages 4 and 10 | [eLLM#66](https://github.com/embeddedos-org/eLLM/issues/66) |
| Design principles in `docs/architecture.md` are not met by the code | [`docs/architecture.md`](../architecture.md) says "Zero allocations in the hot path"; `arena_bytes` is never read in `src/`, and `eos_session_feed` allocates ([`src/core/session.c`](../../src/core/session.c)). It also says output is "bit-identical ... across every supported ISA"; `make determinism` repeats the unit suite on one host only ([`Makefile`](../../Makefile), target `determinism`). Status: not verified | ADR-208 decision 6 (claims follow evidence); EC11 resource budget | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| The component catalog and capability register place no responsibility on eLLM except V1014, while eLLM subsystems overlap clusters assigned to eAI | No row of the component catalog names eLLM. The kernels and the NPU delegate plan ([`src/kernels/`](../../src/kernels/), [`docs/porting.md`](../porting.md)) overlap the "Accelerator worker" cluster (eAI delegates) and register V1016 (owner eAI). The format readers, converter and quantisation schemes ([`src/format/`](../../src/format/), [`tools/eosllm-convert/`](../../tools/eosllm-convert/), [`src/quant/`](../../src/quant/), [`tools/eosllm-quant-lab/`](../../tools/eosllm-quant-lab/)) overlap "Model management" (eAI/eFirmware) and register J03 eModelConvert (owner "eAI engineering tools; ebuild") and J04 eModelOpt (owner "eAI engineering tools; backend vendor tools") | Component catalog; capability register V1016, J03, J04; ADR-207 decision 3 | tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| Register entry V1014 has no acceptance test and no backlog item | eLLM implements only the text side: `eos_session_feed` accepts `EOS_MODALITY_TEXT` only ([`src/core/session.c`](../../src/core/session.c)), and tensors in the ABI are read-only weight views ([`include/eosllm/tensor.h`](../../include/eosllm/tensor.h)). No test checks the separation, and no backlog item (EI20 included) cites V1014 | Capability register V1014; EC11; EI20 | tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
