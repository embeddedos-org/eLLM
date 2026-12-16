# eLLM: System overview

- Status: Proposed
- Last verified against: master at c78e856
- Organisation design: EoS v10.2.1 (`.github/docs/ecosystem/`)

## Purpose and scope

eLLM is an on-device large language model (LLM) inference engine written in ISO C99. It builds one static library, `libeosllm.a`, with a C ABI declared in [`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h) (`extern "C"` for C++ callers), and four host tools built from [`tools/`](../../tools/): `eosllm-cli`, `eosllm-server`, `eosllm-bench` and `eosllm-convert` ([`Makefile`](../../Makefile), target `tools`).

What the code does today, per [`README.md`](../../README.md) section "Status" and checked against the source:

- Loads models in GGUF ([`src/format/gguf/gguf.c`](../../src/format/gguf/gguf.c)) and the native `.eosm` v1 format ([`src/format/eosm/eosm.c`](../../src/format/eosm/eosm.c), [`docs/file_format.md`](../file_format.md)).
- Runs greedy text generation for Llama- and Qwen2-class decoders ([`src/modality/text/text.c`](../../src/modality/text/text.c), [`src/sched/greedy.c`](../../src/sched/greedy.c)) with a byte-level BPE tokenizer ([`src/tokenizer/bpe.c`](../../src/tokenizer/bpe.c)).
- Provides scalar reference kernels plus AVX2 and NEON kernels ([`src/kernels/scalar/`](../../src/kernels/scalar/), [`src/kernels/avx2/`](../../src/kernels/avx2/), [`src/kernels/neon/`](../../src/kernels/neon/)).
- Reports compiled-in and runtime-detected capabilities as JSON (`eosllm-cli --caps`, [`tools/eosllm-cli/main.c`](../../tools/eosllm-cli/main.c)).
- Serves `GET /healthz`, `GET /caps` and `POST /generate` (server-sent events) from a loopback-bound local daemon ([`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c), [`docs/server.md`](../server.md)).
- Ships two clients: a VS Code extension that runs `eosllm-cli --stream-jsonl` ([`vscode-extension/src/extension.ts`](../../vscode-extension/src/extension.ts)) and a browser extension that talks to a local `eosllm-server` ([`browser-extension/src/background.ts`](../../browser-extension/src/background.ts), [`browser-extension/manifest.json`](../../browser-extension/manifest.json)).

In the organisation design, eLLM's scope is "optional local text engine under the eAI contract" at layer L7 (organisation `architecture.md` §1.2 and §2).

## Out of scope

- **Control.** eLLM is not a control scheduler and owns no actuator path (organisation `architecture.md` §2, "Must not own"; ADR-207 decision 2).
- **General model registry authority.** Named in the "Must not own" column of organisation `architecture.md` §2.
- **Model admission and the tensor runtime.** These stay in eAI (EI20; ADR-207 decision 4).
- **Present but not functional.** [`README.md`](../../README.md) lists these as stubs that return `EOS_E_UNSUPPORTED` or as scaffolds: AVX-512, SVE, RVV, HVX, NPU and WASM SIMD kernels; Zephyr, FreeRTOS, bare-metal and WASM OS shims; `q2_k`, and quantise/dequantise for `mixed` and `calibrated`; the SentencePiece tokenizer; top-k/top-p sampling, the deadline scheduler, continuous batching, paged KV cache and speculative decoding; vision and audio encoders and fusion. Spot checks confirm the stub returns, for example [`src/kernels/avx512/avx512.c`](../../src/kernels/avx512/avx512.c), [`src/sched/deadline.c`](../../src/sched/deadline.c), [`src/tokenizer/spm.c`](../../src/tokenizer/spm.c), [`src/os/zephyr.c`](../../src/os/zephyr.c) and [`src/modality/vision/vision.c`](../../src/modality/vision/vision.c).
- **Python tools.** `tools/eosllm-quant-lab` is a CLI scaffold. The `from-hf` and `calibrate` commands of the Python `tools/eosllm-convert` package are stubs ([`README.md`](../../README.md)).
- **Container image.** The root [`Dockerfile`](../../Dockerfile) is a generic Python service template and does not build the engine ([`README.md`](../../README.md), section "Repository layout").

## Context diagram

The diagram shows current state. Dashed edges are relationships the organisation design names but the code does not implement.

```mermaid
flowchart LR
  subgraph ELLM["eLLM repository"]
    LIB["libeosllm.a (C99 library)"]
    CLI["eosllm-cli"]
    SRV["eosllm-server (127.0.0.1:7777)"]
    CONV["eosllm-convert"]
    BENCH["eosllm-bench"]
    VSX["vscode-extension"]
    BRX["browser-extension"]
  end
  HOST["Host application (C or C++)"] -->|"C ABI: eos_* calls"| LIB
  CLI --> LIB
  SRV --> LIB
  CONV --> LIB
  BENCH --> LIB
  VSX -->|"spawns --stream-jsonl"| CLI
  BRX -->|"HTTP/SSE on localhost"| SRV
  GGUF["GGUF model files (external)"] --> LIB
  EOSM[".eosm files"] --> LIB
  GH["GitHub Actions (ci.yml, release.yml)"] -->|"build, test, sign"| ELLM
  EAI["eAI (L7 model admission)"] -.->|"EC11 adapter, planned (EI20)"| LIB
  EOS["eos runtime"] -.->|"EC11 consumer, planned"| EAI
  EBUILD["ebuild (EP4 adapters)"] -.->|"native build dispatch, not wired"| ELLM
```

## Deployment or build targets

| Target | How it is built | Evidence |
| --- | --- | --- |
| POSIX host library and tools (Linux, macOS) | `make`, `make tools` | [`Makefile`](../../Makefile); [`.github/workflows/ci.yml`](../../.github/workflows/ci.yml) builds and runs `make test` on `ubuntu-22.04` and `macos-latest` |
| Windows x86_64 (MinGW-w64) | `make CC=gcc` under MSYS2 | [`ci.yml`](../../.github/workflows/ci.yml) `windows-2022` leg; Win32 shim [`src/os/win32.c`](../../src/os/win32.c); toolchain file [`build/toolchains/win32-x86_64.mk`](../../build/toolchains/win32-x86_64.mk) |
| Release binaries: Linux x86_64, aarch64 and arm32; macOS universal; Windows x86_64; source tarball | Tag push `v[0-9]*` | [`.github/workflows/release.yml`](../../.github/workflows/release.yml) jobs `build-linux-x86_64`, `build-linux-aarch64`, `build-linux-arm32`, `build-macos-universal`, `build-windows-x86_64`, `build-source-tarball`. The `build-windows-arm64` job builds nothing at this commit (no `CMakeLists.txt`) and uploads a placeholder; see [EXECUTION-FLOW.md](EXECUTION-FLOW.md#release-jobs) |
| Embedded RTOS or bare-metal | Not buildable to a working engine today; shims are stubs | [`src/os/zephyr.c`](../../src/os/zephyr.c), [`src/os/freertos.c`](../../src/os/freertos.c), [`src/os/baremetal.c`](../../src/os/baremetal.c) |
| VS Code extension and browser extension | npm build, own tag prefixes (`vscode-v*`, `browser-v*`) | [`release-vscode-extension.yml`](../../.github/workflows/release-vscode-extension.yml), [`release-browser-extension.yml`](../../.github/workflows/release-browser-extension.yml) |

Feature selection is compile time only: every optional module has an `EOSLLM_HAVE_*` flag with defaults in [`build/config.mk.in`](../../build/config.mk.in). On native `x86_64` hosts the Makefile turns on AVX2, and on `aarch64`/`arm64` hosts it turns on NEON ([`Makefile`](../../Makefile), `HOST_ARCH` logic).

## Current state

- A host build works. On a copy of `c78e856` extracted with `git archive` (Apple Silicon macOS, Apple clang 21), `make lib`, `make test` and `make tools` exited 0; `make test` printed `181/181 checks passed`; `eosllm-cli --smoke` printed `[smoke] OK`; `eosllm-cli --caps` reported `library_version` `0.1.0`, ABI `1`, kernels `scalar` and `neon`, formats `eosm` and `gguf`, scheduler `greedy`. These results are for that host only.
- The repository README records an earlier local run on aarch64 macOS at commit `d15f411` ([`README.md`](../../README.md), section "Test").
- No hardware target has evidence in this repository. The only emulation is QEMU user mode, which runs the unit suite for the aarch64 cross build in the `build-linux-aarch64` job of [`release.yml`](../../.github/workflows/release.yml); no Renode, system-emulation or device job exists in [`.github/workflows/`](../../.github/workflows/).
- eLLM does not link or include eAI today ([`README.md`](../../README.md): "eAI and eLLM do not depend on each other today"; `rg 'eai_' src include tools Makefile` finds no match).

## Target state (v10.2.1)

- **EC11 adapter.** eLLM implements the eAI model/task contract and becomes the text backend behind eAI; the adapter record states whether the llama.cpp backend in eAI (`EAI_LLAMA_CPP`, off by default in eAI `CMakeLists.txt` at `f90c374`) stays as a fallback (EI20; open-decisions "Already decided, not open": "eLLM backend for eAI text").
- **Status "planned binding".** Until the adapter exists, the binding is described as planned in every public statement (ADR-207 ratification table, eLLM row).
- **Placement.** Inference runs in Z3, can only propose, and emits typed observations, never actuator commands (ADR-207 decisions 2 and 3; organisation `architecture.md` §5.1 runtime diagram).
- **Receives code.** The LLM catalogue and runtime that EI20 moves out of eAI land in eLLM; eAI keeps model admission and the tensor runtime (EI20; ADR-207 decision 4).
- **Optional everywhere.** No device profile requires an LLM ("Do not require ... an LLM on the device", end-to-end flow stage 9 "Do not" row; organisation `architecture.md` §5.1 Device D). A constrained MCU uses small task-specific inference, not an LLM by default (organisation `architecture.md` §5.4, "Memory budget").
- **Gate.** eLLM participates in G5 only, for AI profiles (organisation `architecture.md` §12.1).
- **Design placement.** The capability register lists eLLM as co-owner of one entry (V1014, tensor versus conversational interface); no component-catalog cluster names eLLM. The full trace to catalog clusters, register entries, flow-matrix rows, diagrams, stages and contracts is in the [README](README.md#design-flow-traceability).

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| The EC11 adapter does not exist | No `eai_*` symbol or eAI header in `src/`, `include/`, `tools/` or [`Makefile`](../../Makefile); [`README.md`](../../README.md) says the two do not depend on each other; [`docs/track1/inference-service.md`](../track1/inference-service.md) lists the `eai_load_model` / `eai_infer` mapping as design only | EC11; EI20; ADR-207 decision 3 | EI20 ([eAI#199](https://github.com/embeddedos-org/eAI/issues/199)) |
| The design does not place `eosllm-server` | [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c) is a standalone HTTP/SSE daemon. Organisation `architecture.md` §5.1 lists `eos-aid` and isolated inference workers (owner eAI, Z2/Z3, EI20) but no eLLM unit, and does not say whether this daemon becomes an inference worker, stays a developer tool, or is excluded from profiles | ADR-207 decision 5; organisation `architecture.md` §5.1; EI30 | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68); EI30 ([.github#62](https://github.com/embeddedos-org/.github/issues/62)) |
| The root `Dockerfile` is not an engine build | [`Dockerfile`](../../Dockerfile) installs Python requirements and starts a Python web module that is not in this repository; [`README.md`](../../README.md) says it "does not build the engine" | EC07 (artefacts come from one build source); ADR-208 decision 6 | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
