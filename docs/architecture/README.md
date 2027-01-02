# eLLM: Architecture document set

- Status: Proposed
- Last verified against: master at c78e856
- Organisation design: EoS v10.2.1 (`.github/docs/ecosystem/`)

This directory holds the eLLM architecture set required by the organisation [architecture template](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/architecture-template.md). The [adoption map](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/adoption-map.md) assigns eLLM the **standard set** variant: all eight files, written from the repository's own code and scaled to its size. The adoption map names no section of the organisation `architecture.md` as a seed for this repository.

Every "Current state" section describes only what `master` contains at commit `c78e856` and cites repository paths. Every "Target state (v10.2.1)" section describes what the organisation design asks and cites the ADR, contract (EC), backlog item (EInn) or open decision (OD-n) it comes from. Nothing in this set is ratified. Where this set cites another organisation repository, it names the commit it read.

The repository was renamed from `eosllm` to `eLLM`. The library, header, symbols and tools keep the `eosllm` name ([`README.md`](../../README.md), section "Naming"). This set uses "eLLM" for the repository and `eosllm` for code artefacts.

## Role in the ecosystem

| Field | Value | Source |
| --- | --- | --- |
| Role (adoption map) | Text generation (L7), planned binding | adoption map, eLLM row |
| Runtime layer | L7 Intelligence: "eAI tensor and model admission, eLLM text generation, delegates, local inference, perception" | organisation `architecture.md` §1.2 |
| Product family | EoS Intelligence (with eAI, eDB, eFlow, eVera; eNI for its domain) | organisation `architecture.md` §1.1 |
| Ownership row | Owns: "Optional local text engine under the eAI contract". Must not own: "Control scheduler, general model registry authority" | organisation `architecture.md` §2 |
| Trust zone of inference | Z3 (model workers, apps, agents and parsers); the runtime diagram shows "eAI or eLLM optional bounded inference Z3" emitting typed observations only | organisation `architecture.md` §5.1, glossary |
| Gate | G5 intelligence (optional per product): eAI, eLLM, eDB, eos; backlog EI09, EI20 | organisation `architecture.md` §12.1 |
| Current role in code | Portable C99 inference library `libeosllm.a` with a C ABI, plus a CLI, a local HTTP/SSE server, a benchmark tool, a format converter and two editor/browser clients | [`README.md`](../../README.md), [`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h), [`Makefile`](../../Makefile) |

eLLM is not on any control path. The organisation design forbids a direct route from an LLM to a HAL or actuator (ADR-207 decision 2). At this commit no source file in `src/`, `include/` or `tools/` includes an eos, HAL or eAI header (checked with `rg '#include\s*[<"](eos/|hal|eai/)' src include tools`, no matches).

## Audited maturity

**Alpha**, from the Phase 1 audit of 2026-12-15 as printed in the adoption map. This set does not raise or lower that rating. The repository labels itself "Experimental, early stage" in [`README.md`](../../README.md) (section "Status"), and the public header reports library version `0.1.0`, ABI `1` ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h)). The difference between the two labels is recorded in the gaps below.

## Document index

| File | What it covers |
| --- | --- |
| [SYSTEM-OVERVIEW.md](SYSTEM-OVERVIEW.md) | Purpose, scope, context diagram, build and release targets |
| [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md) | One subsection per subsystem (25), public headers, registries, tools, extension points |
| [DATA-FLOW.md](DATA-FLOW.md) | Model files, prompts, tokens, wire protocols, release artefacts, provenance, flow-matrix rows |
| [DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md) | Toolchain, libc-only runtime, CI actions, extension and Python tool dependencies, licences |
| [EXECUTION-FLOW.md](EXECUTION-FLOW.md) | Entry points, generation sequences, CI and release jobs, end-to-end stages, diagrams 05, 07 and 08 |
| [ERROR-HANDLING.md](ERROR-HANDLING.md) | `eos_status_t`, last-error string, CLI exit codes, server responses and events, pass and fail semantics |
| [SECURITY-ARCHITECTURE.md](SECURITY-ARCHITECTURE.md) | Assets, trust boundaries and zones, forbidden flows, controls present and required |

```mermaid
flowchart LR
  R["README.md (this file)"] --> SO["SYSTEM-OVERVIEW"]
  SO --> CD["COMPONENT-DESIGN"]
  CD --> DF["DATA-FLOW"]
  CD --> DG["DEPENDENCY-GRAPH"]
  CD --> EF["EXECUTION-FLOW"]
  EF --> EH["ERROR-HANDLING"]
  SO --> SA["SECURITY-ARCHITECTURE"]
  R --> TR["Design-flow traceability (this file)"]
```

### In-repository design documents

The repository has no local ADR directory (`decisions/`, `docs/adr/`) at `c78e856`. These design and reference documents exist, and each is reconciled with this set. "Superseded" means this set is the current architecture source; the document stays as subsystem reference.

| Document | Subject | Reconciliation | Notes |
| --- | --- | --- | --- |
| [`docs/architecture.md`](../architecture.md) | Module map, design principles, build flags, roadmap | Superseded | Module map agrees with [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md). Its "eAI product family" wording, test count, external roadmap links and two design principles do not match the code; tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| [`docs/abi.md`](../abi.md) | ABI versioning, naming, errors, ownership, threads, freeze list | Agrees | The `eos_` prefix it fixes overlaps the eos runtime namespace ([eLLM#66](https://github.com/embeddedos-org/eLLM/issues/66)) |
| [`docs/file_format.md`](../file_format.md) | `.eosm` v1 layout | Agrees (layout) | Its status note understates the reader ([eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68)); relation to EC11 undefined (EI20) |
| [`docs/cli.md`](../cli.md) | CLI options, JSON Lines protocol | Agrees | |
| [`docs/server.md`](../server.md) | Routes, security model, registry entry | Agrees on routes; conflict on the MCP registry entry | `done` reasons drift ([eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68)); MCP role: gap below |
| [`docs/threat_model.md`](../threat_model.md) | Threat model v0.1 | Agrees on library scope; conflict in section "MCP surface" | That section describes an MCP and tool surface; no MCP protocol handler exists under `src/` or `tools/` (`rg -i -w 'mcp\|jsonrpc' src tools include` finds no match). Gap below |
| [`docs/porting.md`](../porting.md) | ISA, OS shim and NPU delegate porting | Agrees for ISA and OS; conflict for NPU delegates | The organisation design gives accelerator delegates to eAI (catalog "Accelerator worker", register V1016). Gap in [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#gaps) |
| [`docs/quant_schemes.md`](../quant_schemes.md) | Quantisation schemes | Agrees | |
| [`docs/release.md`](../release.md) | Release pipeline | Agrees in outline | Documents a `wasm-stub` job that `release.yml` lacks ([eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68)); does not describe `build-windows-arm64` or `build-linux-arm32` |
| [`docs/benchmarks.md`](../benchmarks.md) | Microbenchmark procedure | Agrees | Local only; no CI evidence |
| [`docs/track1/inference-service.md`](../track1/inference-service.md) | eosllm as the eAI inference service | Conflict | It puts envelope verification of an `.eapp` envelope in the eLLM loader and turns backends into eos accelerator modules; ADR-207 decisions 3 and 4, EC11 and register V1016 put admission, signature verification and delegates in eAI. Gap below |
| [`docs/track1/capability-manifest.md`](../track1/capability-manifest.md) | JSON capability manifest per model | Conflict | Parallel schema to EC11 (rights, backends, budgets); recorded in [DATA-FLOW.md](DATA-FLOW.md#gaps) under EI20 |
| [`docs/track1/orchestrator.md`](../track1/orchestrator.md) | Orchestrator LLM, model registry | Conflict | An orchestrator LLM that routes and fuses specialist models, and a registry produced by `ebuild quantize`; the design places agents and MCP in eVera and eFlow (catalog "Agent/MCP"), registry metadata in eAI (register J01) and denies eLLM "general model registry authority" (organisation `architecture.md` §2). Gap below |
| [`docs/track1/quant-format-roster.md`](../track1/quant-format-roster.md) | Organisation-wide quantisation formats | Agrees (informational) | Names ebuild and eAI as producers; eLLM is a consumer |
| [`docs/wiki/`](../wiki/) | Wiki navigation pages | Superseded | Built from commit `a05d29aa49d2` under the old repository name; the pages say the source tree wins |
| [`docs/manifest.json`](../manifest.json) | Organisation build-chain manifest (byte-identical copy of the file in eDB, eAI, eos and embeddedos-org.github.io) | Conflict (licence and project description) | `"license": "Apache-2.0"` against MIT [`LICENSE`](../../LICENSE) ([eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68), EI35). Its `eosllm` entry also describes an "OpenAI-compatible API", "GPS context injection", Mistral, Phi and Gemma support, the tagline "Run LLaMA on a microcontroller", C++ and Python sources, dependencies on eAI and eos and version 1.2.0; the code serves only `/healthz`, `/caps` and `/generate`, decodes Llama- and Qwen2-class models, has no dependency on eAI and reports version 0.1.0. Gap below |
| [`llms.txt`](../../llms.txt), [`llms-full.txt`](../../llms-full.txt) | Machine-readable summaries | Conflict | Repeat the "eAI product family" wording and the MCP registry statement; same root as the two gaps above |
| [`AGENTS.md`](../../AGENTS.md), [`CLAUDE.md`](../../CLAUDE.md), [`.ai/`](../../.ai/) and the scaffold files | Agent working rules | Agrees (process only) | No architectural statements beyond [`README.md`](../../README.md) |

### Subsystem coverage

Subsystems come from `git ls-tree -r --name-only c78e856`; `src/` and `tools/` are split one level deeper because each holds independent parts. No vendored code is committed.

| Subsystem | Path | Where described | Status |
| --- | --- | --- | --- |
| Public ABI | `include/eosllm/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#public-abi-includeeosllm) | Described |
| Core | `src/core/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#core-srccore), [ERROR-HANDLING.md](ERROR-HANDLING.md) | Described, with diagram |
| Format readers and writer | `src/format/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#format-readers-and-writer-srcformat), [DATA-FLOW.md](DATA-FLOW.md) | Described, with diagram |
| Kernels | `src/kernels/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#kernels-srckernels) | Described, with diagram |
| Quantisation | `src/quant/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#quantisation-srcquant) | Described |
| Tokenizers | `src/tokenizer/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#tokenizers-srctokenizer) | Described |
| Modalities | `src/modality/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#modalities-srcmodality) | Described, with diagram |
| Schedulers | `src/sched/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#schedulers-srcsched) | Described |
| OS shims | `src/os/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#os-shims-srcos) | Described |
| Utilities | `src/util/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#utilities-srcutil) | Described |
| `eosllm-cli` | `tools/eosllm-cli/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#eosllm-cli-toolseosllm-cli), [EXECUTION-FLOW.md](EXECUTION-FLOW.md#cli-generation) | Described |
| `eosllm-server` | `tools/eosllm-server/`, `server.json` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#eosllm-server-toolseosllm-server), [EXECUTION-FLOW.md](EXECUTION-FLOW.md#server-generation) | Described, with diagram; no zone in the design (EI30) |
| `eosllm-bench` | `tools/eosllm-bench/`, `tools/bench_diff.py` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#eosllm-bench-toolseosllm-bench-toolsbench_diffpy) | Described |
| `eosllm-convert` (C) | `tools/eosllm-convert/main.c` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#eosllm-convert-c-toolseosllm-convertmainc) | Described; not placed in the catalog (gap) |
| Python tools | `tools/eosllm-convert/eosllm_convert/`, `tools/eosllm-quant-lab/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#python-tools-toolseosllm-converteosllm_convert-toolseosllm-quant-lab) | Described; scaffolds |
| Repository check scripts | `tools/*.sh` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#repository-check-scripts-toolssh) | Described |
| Release scripts | `tools/release/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#release-scripts-toolsrelease), [EXECUTION-FLOW.md](EXECUTION-FLOW.md#release-jobs) | Described |
| VS Code extension | `vscode-extension/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#vs-code-extension-vscode-extension) | Described; no design placement needed (developer tool) |
| Browser extension | `browser-extension/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#browser-extension-browser-extension) | Described; no design placement needed (developer tool) |
| Build system | `Makefile`, `build/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#build-system-makefile-build), [EXECUTION-FLOW.md](EXECUTION-FLOW.md#place-in-the-build-dag-diagram-05) | Described, with diagram |
| Tests | `tests/` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#tests-tests), [ERROR-HANDLING.md](ERROR-HANDLING.md#pass-fail-and-not-run) | Described, with diagram |
| CI and release workflows | `.github/` | [EXECUTION-FLOW.md](EXECUTION-FLOW.md#build-test-and-release-flow) | Described |
| Reference documentation | `docs/` | [In-repository design documents](#in-repository-design-documents) | Reconciled |
| Agent scaffold and governance files | `.ai/`, root `*.md`, `llms*.txt` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#agent-scaffold-and-governance-files) | Described; process only |
| Packaging and metadata | `server.json`, `Dockerfile`, `CITATION.cff`, coverage files, `run_all_tests.py` | [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#packaging-and-metadata), [DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md) | Described |

## Design-flow traceability

This table traces eLLM to the organisation design flows: [component catalog](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/baseline/component-catalog.md) clusters, [capability register](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/baseline/capability-register.md) entries, [flow matrix](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/baseline/flow-matrix.csv) rows (written "flow Fnn"), ecosystem diagrams, [end-to-end flow](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/end-to-end-flow.md) stages and contracts. The register lists eLLM as an owner of exactly one entry (V1014); no catalog cluster names eLLM. The other register and catalog rows below are those whose responsibility eLLM's code overlaps or that the design routes through eLLM.

| Design element | eLLM's part | Status | Evidence or reason |
| --- | --- | --- | --- |
| Catalog cluster "Model management" (eAI/eFirmware) | None assigned; eLLM reads, verifies and writes model files | Not applicable (owner eAI); overlap | [`src/format/`](../../src/format/); gap "catalog places no responsibility on eLLM" in [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md#gaps) |
| Catalog cluster "Accelerator worker" (eAI delegates) | None assigned; eLLM has its own backend registry and an NPU stub | Not applicable (owner eAI); overlap | [`src/kernels/`](../../src/kernels/), [`docs/porting.md`](../porting.md); same gap |
| Catalog cluster "Agent/MCP" (eVera/eFlow) | None assigned | Not applicable; conflicting registry entry | [`server.json`](../../server.json) declares an MCP registry entry; gap "MCP registry entry" below |
| Catalog cluster "OS/runtime/libs" ("no AI in kernel") | eLLM is a user-space library with its own OS shims | Not applicable | [`src/os/`](../../src/os/); no kernel code in the repository |
| Catalog cluster "Context fabric" (eDB/eSec/eFlow) | None; eLLM has no retrieval store | Not applicable | No store under [`src/`](../../src/) ([DATA-FLOW.md](DATA-FLOW.md#persistence)) |
| Catalog cluster "Build/SDK/CI" (ebuild/.github/EoStudio) | Consumer of `.github` reusable workflows; native Makefile not dispatched by ebuild | Partial | [`linked-issue.yml`](../../.github/workflows/linked-issue.yml), [`server-json.yml`](../../.github/workflows/server-json.yml); ebuild adapter gap in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| Catalog row naming eLLM | No cluster names eLLM although ADR-207 decision 3 names it target owner of text generation | Not implemented in the design | Gap "catalog places no responsibility on eLLM" (tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68)) |
| Register V1014 Tensor vs conversational interface (eAI/eLLM) | Owner. Text side: session API is text-only; tensors in the ABI are read-only weight views | Partial | [`src/core/session.c`](../../src/core/session.c), [`include/eosllm/tensor.h`](../../include/eosllm/tensor.h); no test, no backlog item (gap) |
| Register V1015 Model bundle resource admission and real execution (eAI) | None assigned; eLLM stubs return `EOS_E_UNSUPPORTED`, never success | Not applicable (owner eAI) | [`src/kernels/npu/npu.c`](../../src/kernels/npu/npu.c), [`src/sched/deadline.c`](../../src/sched/deadline.c) |
| Register V1016 Accelerator delegate capability ABI (eAI) | None assigned; overlaps `eos_backend_vt_t` | Not applicable (owner eAI); overlap | [`include/eosllm/backend.h`](../../include/eosllm/backend.h); catalog gap |
| Register J03 eModelConvert (eAI engineering tools; ebuild) | None assigned; eLLM ships `eosllm-convert` | Not placed | [`tools/eosllm-convert/main.c`](../../tools/eosllm-convert/main.c); catalog gap |
| Register J04 eModelOpt (eAI engineering tools; backend vendor tools) | None assigned; eLLM ships quantisation schemes and a quant-lab scaffold | Not placed | [`src/quant/`](../../src/quant/), [`tools/eosllm-quant-lab/`](../../tools/eosllm-quant-lab/); catalog gap |
| Register J06 eInference (eAI runtime) | None; eLLM schedules one session's tokens only | Not applicable | [`src/sched/greedy.c`](../../src/sched/greedy.c) |
| Register CP06 Resource accounting | Session memory budget field exists but is unused | Not implemented | `arena_bytes` in [`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h) is not read in `src/` ([eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68)) |
| Register V1020 Model and weight update continuity (eAI/eFirmware) | None | Not applicable | eLLM has no update path |
| Register V1033 Standards applicability, licensing and data rights | Repository licence and model rights | Partial | MIT [`LICENSE`](../../LICENSE); licence conflict in [`docs/manifest.json`](../manifest.json) (EI35); model rights not recorded ([`tests/data/README.md`](../../tests/data/README.md)) |
| flow F04 (Z0 capture to Z3 inference worker) | Would consume sensor buffers | Not implemented | Vision and audio modalities are stubs ([`src/modality/vision/vision.c`](../../src/modality/vision/vision.c)); `feed` is text-only |
| flow F14 (Z2 aid manager to Z3 model worker) | Receiver: admitted model, bounded buffer, deadline | Not implemented | No admission input (EI20); deadline not enforced ([`src/sched/deadline.c`](../../src/sched/deadline.c), [eLLM#61](https://github.com/embeddedos-org/eLLM/issues/61)) |
| flow F15 (Z3 model worker to Z2 aid/eventd) | Producer of a typed observation (model/version, quality, status, no authority) | Not implemented | Output is token ids and text only ([DATA-FLOW.md](DATA-FLOW.md#data-objects-and-formats)); gap "flow F15 typed observation" in [DATA-FLOW.md](DATA-FLOW.md#gaps) |
| flow F12 (context to Z3 agent), flow F13 (Z3 agent/MCP adapter to workflowd) | None; eLLM is not an agent | Not applicable | The MCP registry entry conflicts with this (gap below) |
| flow F24 (Z5 CI to Z5 independent signer) | Producer of a release candidate | Partial | [`release.yml`](../../.github/workflows/release.yml) builds and signs in one workflow; reviewed intake is EI27 and EB:B13 |
| flow F25 (Z5 signer to Z6 artifact service) | Publishes signed artefacts | Partial | `publish-release` job in [`release.yml`](../../.github/workflows/release.yml); independent signer policy owner is OD-11 |
| flow F28 (deny Z3 to Z0 output or driver) | Must deny | Partial | No HAL, eos or eAI include in `src/`, `include/`, `tools/` (search above); no negative test (gap "forbidden-flow test lane" in [SECURITY-ARCHITECTURE.md](SECURITY-ARCHITECTURE.md#gaps-that-are-not-security-findings)) |
| flow F29 (deny Z3 to key export or audit delete) | Must deny | Partial | eLLM holds no keys and writes no audit log; no negative test (same gap) |
| flow F30 (deny Z3 to activation or slot write) | Must deny | Partial | No maintenance or update code; no negative test (same gap) |
| flow F31 (deny CI identity to production signing key) | Must deny | Partial | `ci.yml` has `contents: read`; signing only in `release.yml` on tag or manual dispatch; approval gate absent ([eLLM#63](https://github.com/embeddedos-org/eLLM/issues/63)) |
| flow F33 (deny Z3 model worker to arbitrary network or device node) | Must deny | Partial | The library has no socket code; `eosllm-server` is a listener with no zone (EI30); no negative test (forbidden-flow gap) |
| `diagrams/00-end-to-end-flow.mmd` node S4 "Native build EP4" | Owning repository for optional model build | Partial | [`Makefile`](../../Makefile); no ebuild adapter |
| `diagrams/00-end-to-end-flow.mmd` node S10 "Operate" | Optional inference | Not implemented | No runtime unit; [SYSTEM-OVERVIEW.md](SYSTEM-OVERVIEW.md#gaps) |
| `diagrams/01-ecosystem.mmd` node SW "Build: native SDKs, eos, firmware, AI, RTL" | AI build | Partial | Native build only |
| `diagrams/02-ownership-and-dependencies.mmd` node AI "eAI, eLLM, eDB, eFlow, eVera" | Member; edges SPEC to AI and AI to BUILD | Partial | No contract-index artefact consumed (EC11); no ebuild edge |
| `diagrams/05-build-dag.mmd` node ML "Model build, optional" | `eosllm-convert from-gguf` | Partial | [EXECUTION-FLOW.md](EXECUTION-FLOW.md#place-in-the-build-dag-diagram-05) |
| `diagrams/06-runtime.mmd` node INF "eAI or eLLM optional bounded inference Z3" | Inference worker emitting a typed observation to `EVT` | Not implemented | No typed observation; no zone placement (EI30) |
| `diagrams/07-update-feedback.mmd` node TEST "Build, affected tests and evidence in allowlisted workflows" | Component tests | Partial | [EXECUTION-FLOW.md](EXECUTION-FLOW.md#place-in-the-update-and-feedback-loop-diagram-07) |
| `diagrams/08-qualification-lanes.mmd` node G5 "G5: real AI, AI profile only" | G5 participant | Not implemented | No G5 evidence in the repository |
| `diagrams/03`, `04`, `09` | None | Not applicable | Adoption journeys, hardware authorisation and storage and silicon have no AI node |
| `baseline/diagrams/01-system.mmd` node I "Optional bounded inference Z3" | Inference | Not implemented | Same as diagram 06 |
| `baseline/diagrams/04-daemon-readiness.mmd` node I "Optional eos-aid and worker" | Possible worker behind `eos-aid` (owner eAI) | Not implemented | Organisation `architecture.md` §5.1 unit table; EI20 |
| `baseline/diagrams/07-engineering.mmd` node V "Review and CI tests" | Component CI | Partial | [`ci.yml`](../../.github/workflows/ci.yml) |
| `baseline/diagrams/08-gates.mmd` node G5 "AI G5 if required" | G5 participant | Not implemented | No G5 evidence |
| `baseline/diagrams/02`, `03`, `05`, `06` | None | Not applicable | Hardware, storage, update and control-authority diagrams |
| End-to-end stage 4 Native build | Owning repository (model build, optional) | Partial | [EXECUTION-FLOW.md](EXECUTION-FLOW.md#place-in-the-end-to-end-flow) |
| End-to-end stage 5 Verification | Component owner of its own suites | Partial | Tests exist; no typed receipts ([eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68), EI28) |
| End-to-end stage 7 Release | Producing repository | Partial | [`release.yml`](../../.github/workflows/release.yml); EI27 |
| End-to-end stage 9 Deploy | Optional unit; no profile requires an LLM | Not applicable today | Stage 9 "Do not" row |
| End-to-end stage 10 Operate | Optional inference in Z3 | Not implemented | EI20 |
| End-to-end stage 12 Feedback and change | Affected component repository | Partial | Issues and the linked-issue policy ([`linked-issue.yml`](../../.github/workflows/linked-issue.yml)) |
| End-to-end stages 1, 2, 3, 6, 8, 11 | None | Not applicable | Intent, plan, hardware, composition, factory and device update have no eLLM role |
| EC11 Model bundle and task | Producer with eAI | Not implemented | No adapter or bundle ([SYSTEM-OVERVIEW.md](SYSTEM-OVERVIEW.md#gaps)); EI20 |
| EC17 Status and error | Producer | Partial | Local `eos_status_t` ([ERROR-HANDLING.md](ERROR-HANDLING.md)); [eLLM#66](https://github.com/embeddedos-org/eLLM/issues/66) |
| EC07 Component release | Producer | Not implemented | SBOM and checksums only ([DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md#gaps)); EI27 |
| EC06 Test receipt | Producer for its own suites (stage 5) | Not implemented | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68); EI28 |
| EC10 Observation, request and result | Not listed as producer; flow F15 needs it | Not implemented | Gap "flow F15 typed observation" ([DATA-FLOW.md](DATA-FLOW.md#gaps)) |
| EC14 Agent and context | None today | Not applicable | Target: retrieval context comes from eDB ([DATA-FLOW.md](DATA-FLOW.md#target-state-v1021)) |
| `baseline/hardware-engineering-reference.md`, L7 row | Inference layer | Not applicable | eLLM has no hardware, boot, storage or driver code |
| `baseline/roadmap.md` T17 (one real tiny model, tensor ABI, eAI admission) | Possible text backend | Not implemented | Led by eAI under EI20 |

```mermaid
flowchart LR
  REG["Register V1014 (owner eAI/eLLM)"] --> ELLM["eLLM text engine"]
  CAT["Component catalog: no eLLM row"] -.->|"gap"| ELLM
  EC11["EC11 adapter (EI20)"] -.->|"planned"| ELLM
  ELLM -.->|"flow F15 typed observation: not implemented"| EVT["eos-eventd Z2"]
  AID["eos-aid Z2 (eAI)"] -.->|"flow F14: not implemented"| ELLM
  ELLM -->|"must deny"| DENY["flows F28, F29, F30, F33"]
  ELLM --> S4["Stage 4 native build"]
  ELLM -.-> S10["Stage 10 operate, Z3"]
```

## Organisation ADRs

| ADR | eLLM's role | Ratification status | Record in this repository |
| --- | --- | --- | --- |
| [ADR-207](https://github.com/embeddedos-org/.github/blob/master/decisions/ADR-207-runtime-domains-trust-zones-and-local-control-authority.md) Runtime domains, trust zones and local control authority | ref (reference record; owns local consequences) | ADR-207 is Proposed. eLLM has not merged its reference record | `decisions/RATIFY-ADR-207.md` does not exist at `c78e856` (there is no `decisions/` directory); the adoption issue tracks it |
| [ADR-205](https://github.com/embeddedos-org/.github/blob/master/decisions/ADR-205-separate-draft-evidence-generation-signing-and-field-authority.md) Draft, evidence, generation, signing and field authority | Cited for signing and supply-chain design requirements only (not in eLLM's adoption row) | Proposed | none required |
| [ADR-208](https://github.com/embeddedos-org/.github/blob/master/decisions/ADR-208-typed-evidence-per-target-operation-and-artifact.md) Typed evidence per target, operation and artifact | Cited for evidence and pass/fail semantics only (not in eLLM's adoption row) | Proposed | none required |

The local consequence that ADR-207 records for eLLM is: "EC11 adapter; status 'planned binding'." ADR-207 decision 3 names "text generation in eLLM through an EC11 adapter" as the target owner, and decision 4 moves the "LLM catalogue and runtime" from eAI to eLLM (EI20).

## Contracts produced and consumed

| Contract | eLLM's role | Current state |
| --- | --- | --- |
| EC11 Model bundle and task | Producer with eAI; authority "eAI/eLLM + eSec"; consumers eAI runtime, gateway units, eos | No EC11 artefact or adapter exists in this repository. The contract index names eAI `manifest.h` and `baseline/contracts/model-bundle-draft.json` as the current schema. See [DATA-FLOW.md](DATA-FLOW.md#target-state-v1021) |
| EC17 Status and error | Producer ("all runtime components") | eLLM has its own `eos_status_t` codes ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h)); no EC17 mapping exists. See [ERROR-HANDLING.md](ERROR-HANDLING.md#error-model-and-codes) |
| EC07 Component release | Producer ("each producer repository") | No component manifest in the `components.embeddedos.org/v1` form exists. Release artefacts, SBOMs and checksums come from [`release.yml`](../../.github/workflows/release.yml). See [DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md#target-state-v1021) |
| EC06 Test receipt | Producer of receipts for its own suites (end-to-end stage 5) | None; CI produces logs, `coverage.xml` and `benchmark.json` ([`ci.yml`](../../.github/workflows/ci.yml)) |
| EC10 Observation, request and result | Not listed for eLLM; flow F15 and the runtime diagram have inference output entering `eos-eventd` as a typed observation | No EC10 output exists; see the flow F15 gap in [DATA-FLOW.md](DATA-FLOW.md#gaps) |
| `.eosm` v1 model file (repository-local) | Producer and consumer | [`docs/file_format.md`](../file_format.md), [`src/format/eosm/`](../../src/format/eosm/); no EC row covers it |
| `eosllm-server` HTTP/SSE routes and `--stream-jsonl` (repository-local) | Producer | [`docs/server.md`](../server.md), [`docs/cli.md`](../cli.md); no EC row covers them; both consumers are in this repository |

## Backlog items owned

| Item | Title | eLLM's share | GitHub issue |
| --- | --- | --- | --- |
| EI20 | eAI model admission and decomposition (P0, G3, G5) | Co-owner (owner role "eAI + eLLM maintainers"): implement the EC11 eLLM adapter; receive the LLM catalogue and runtime that move out of eAI; the adapter record states whether the llama.cpp backend in eAI stays as a fallback | [embeddedos-org/eAI#199](https://github.com/embeddedos-org/eAI/issues/199) |
| EI27 | Component release-lane conformance (P1, G4) | Co-owner: one tag-triggered release path in `release.yml`, tag equals the single version source, EC07 manifest | [embeddedos-org/.github#60](https://github.com/embeddedos-org/.github/issues/60) |
| EI28 | Typed results and not-run reporting in component repositories (P1, G0, G1) | Co-owner: no step that succeeds without doing the work; typed results; coverage targets measured or removed | [embeddedos-org/.github#61](https://github.com/embeddedos-org/.github/issues/61) |
| EI30 | Trust-zone and plane placement for unplaced components (P1, G3) | Co-owner: a zone, or "outside every profile", for `eosllm-server` | [embeddedos-org/.github#62](https://github.com/embeddedos-org/.github/issues/62) |
| EI35 | Licence and version metadata consistency (P1, G0) | Co-owner: one licence statement and one version source | [embeddedos-org/eOffice#142](https://github.com/embeddedos-org/eOffice/issues/142) |

Related open issues in this repository: [#63](https://github.com/embeddedos-org/eLLM/issues/63) (move CI onto the allowlisted workflow files and the approval gate), [#66](https://github.com/embeddedos-org/eLLM/issues/66) (namespace overlap with eos), [#67](https://github.com/embeddedos-org/eLLM/issues/67) (single version source) and the phase trackers [#59](https://github.com/embeddedos-org/eLLM/issues/59), [#60](https://github.com/embeddedos-org/eLLM/issues/60), [#61](https://github.com/embeddedos-org/eLLM/issues/61) and [#62](https://github.com/embeddedos-org/eLLM/issues/62).

## Repository-local ADRs

None. The repository has no `docs/adr/` or `decisions/` directory at `c78e856`. Design intent is recorded in the reference documents reconciled [above](#in-repository-design-documents). [`README.md`](../../README.md) states that renaming the library, header, symbols or tools "needs its own decision record".

## Organisation design

- Package: [embeddedos-org/.github docs/ecosystem](https://github.com/embeddedos-org/.github/tree/master/docs/ecosystem)
- End-to-end flow: [end-to-end-flow.md](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/end-to-end-flow.md)
- Adoption issue: [embeddedos-org/eLLM#65](https://github.com/embeddedos-org/eLLM/issues/65)
- Backlog issues: [EI20](https://github.com/embeddedos-org/eAI/issues/199), [EI27](https://github.com/embeddedos-org/.github/issues/60), [EI28](https://github.com/embeddedos-org/.github/issues/61), [EI30](https://github.com/embeddedos-org/.github/issues/62), [EI35](https://github.com/embeddedos-org/eOffice/issues/142)
- Contract index: [contracts/contract-index.csv](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/contracts/contract-index.csv)
- Glossary: [glossary.md](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/glossary.md)

These links resolve once embeddedos-org/.github pull request 44 merges; until then the package is on branch `docs/ecosystem-v10-2-1`.

## How to keep the set current

1. When a pull request changes a public header in `include/eosllm/`, a registry in `src/*/register_all.c`, a tool's command line, a server route or a workflow file, update the matching file here in the same pull request.
2. When a pull request adds a top-level directory or a subsystem, add its subsection to COMPONENT-DESIGN and its row to the coverage table above.
3. Re-check every cited path with `ls` or `rg` and update "Last verified against" to the new commit.
4. Keep current state and target state apart. Do not move an item from target to current without a path that proves it.
5. When a gap is closed, remove its row and cite the closing commit or issue in the pull request.
6. Run `npx -y markdownlint-cli2 "docs/architecture/*.md"` with the organisation `.markdownlint.json` before review.

## Gap tracking

The gaps in this set that no existing backlog item covered are tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) (one checklist; P1 gaps have their own linked issues). Organisation-level gaps found in the same pass became backlog items EI27 to EI35 in the [ecosystem backlog](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/backlog/ecosystem-backlog.yaml). Gaps found in the second pass (2026-12-16, design-flow traceability) are in the "Second pass" section of [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68); those whose fix belongs in the organisation design are tracked there by EI36 to EI40 in the [ecosystem backlog](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/backlog/ecosystem-backlog.yaml) or by open decisions OD-13 to OD-16 ([open decisions](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/open-decisions.md)).

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| No CODEOWNERS file | `ls .github/CODEOWNERS CODEOWNERS docs/CODEOWNERS` finds none at `c78e856`; the adoption map says "add CODEOWNERS (none today)" | adoption map; OD-7 | [eLLM#65](https://github.com/embeddedos-org/eLLM/issues/65) |
| No ADR-207 reference record | No `decisions/` directory at `c78e856` | ADR-207 ratification table | [eLLM#65](https://github.com/embeddedos-org/eLLM/issues/65) |
| Two GitHub releases carry "Production" titles | `gh release list -R embeddedos-org/eLLM` shows "eosllm v1.4.0 — Production Ready" (tag `v1.4.0`) and "v1.0.0 - Production Release" (tag `v1.0.0`); the repository itself says "Experimental, early stage" | EI16 acceptance criterion on release titles; ADR-208 decision 6 | EI16 |
| Self-declared status differs from audited maturity | [`README.md`](../../README.md) says "Experimental"; the adoption map prints "Alpha" | EI16 (org maturity scale, linked evidence) | EI16 |
| `docs/architecture.md` and other reference docs have drifted from the code | It says `make test` runs "currently 91 checks" ([`docs/architecture.md`](../architecture.md)); `make test` on a copy of `c78e856` printed `181/181 checks passed` (aarch64 macOS host). Its roadmap points to files outside the repository, and it calls eosllm "the LLM inference runtime of the eAI product family" while [`README.md`](../../README.md) says "eAI and eLLM do not depend on each other today". The status note in [`docs/file_format.md`](../file_format.md) understates [`src/format/eosm/eosm.c`](../../src/format/eosm/eosm.c). [`docs/release.md`](../release.md) documents a `wasm-stub` job that [`release.yml`](../../.github/workflows/release.yml) does not define. [`server.json`](../../server.json), [`SECURITY.md`](../../SECURITY.md) and [`CITATION.cff`](../../CITATION.cff) still use the `eosllm` repository URL | EI17 (architecture set as the current source); ADR-208 decision 6 | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| `server.json` registers eLLM as an MCP server, but no MCP protocol is implemented and the design gives MCP adapters to eVera and eFlow | [`server.json`](../../server.json) names `io.github.embeddedos-org/eosllm` with an SSE remote; [`docs/server.md`](../server.md) section "MCP Registry" and [`llms.txt`](../../llms.txt) describe it as MCP registry metadata; [`docs/threat_model.md`](../threat_model.md) section "MCP surface" describes an MCP and tool surface. The server speaks only `GET /healthz`, `GET /caps` and `POST /generate` ([`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c)); `rg -i -w 'mcp\|jsonrpc' src tools include` finds no match | Catalog cluster "Agent/MCP" (eVera/eFlow); flow F13; glossary "MCP"; ADR-208 decision 6 | tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| The organisation build-chain manifest describes features eLLM does not have | [`docs/manifest.json`](../manifest.json) `projects[id=eosllm]` ("OpenAI-compatible API", "GPS context injection", "Run LLaMA on a microcontroller", dependencies `eAI` and `eos`, version `1.2.0`); [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c) routes; [`src/modality/text/text.c`](../../src/modality/text/text.c) (`llama.*` and `qwen2.*` keys); [`README.md`](../../README.md) "eAI and eLLM do not depend on each other today"; `rg -i gps src tools include` finds no match. The file is a byte-identical copy across repositories, so the source of the manifest must be corrected | ADR-208 decision 6; EI16 | tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| Track 1 design notes conflict with ADR-207 and EC11 placement | [`docs/track1/inference-service.md`](../track1/inference-service.md) puts `.eapp` envelope verification in the eLLM loader and turns backends into eos accelerator modules; [`docs/track1/orchestrator.md`](../track1/orchestrator.md) defines an orchestrator LLM that routes to and fuses specialist models, with a registry produced by `ebuild quantize`. ADR-207 decisions 3 and 4 and EC11 put admission and signature verification in eAI; the catalog puts agents in eVera and eFlow and delegates in eAI; register J01 puts registry metadata in eAI | ADR-207 decisions 3 and 4; EC11; catalog "Agent/MCP" and "Accelerator worker"; register J01, V1016 | tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
