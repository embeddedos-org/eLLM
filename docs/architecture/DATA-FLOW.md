# eLLM: Data flow

- Status: Proposed
- Last verified against: master at c78e856
- Organisation design: EoS v10.2.1 (`.github/docs/ecosystem/`)

## Data objects and formats

No cross-repository contract (EC) format is produced or consumed by the code at this commit. Every format below is repository-local unless the row says otherwise.

| Object | Format | Producer | Consumer | Defined in |
| --- | --- | --- | --- | --- |
| GGUF model file | GGUF v3 (external format; magic `0x46554747`, default alignment 32); F32, F16, Q8_0 and Q4_K tensors | External tools; not produced here | `eos_model_open` via [`src/format/gguf/gguf.c`](../../src/format/gguf/gguf.c) | [`README.md`](../../README.md), section "What it does" |
| `.eosm` model file | `.eosm` v1: 64-byte header with magic `EOSM`, capability bits, metadata key-value section, tensor manifest, calibration tables, load-group index, tensor data, 32-byte SHA-256 trailer | `eosllm-convert from-gguf` ([`tools/eosllm-convert/main.c`](../../tools/eosllm-convert/main.c), [`src/format/eosm/writer.c`](../../src/format/eosm/writer.c), [`src/format/eosm/from_model.c`](../../src/format/eosm/from_model.c)) | [`src/format/eosm/eosm.c`](../../src/format/eosm/eosm.c) | [`docs/file_format.md`](../file_format.md) |
| Model metadata keys read by the engine | `general.architecture`; `<arch>.embedding_length`, `.block_count`, `.attention.head_count`, `.attention.head_count_kv`, `.feed_forward_length`, `.context_length`, `.rope.freq_base`, `.attention.layer_norm_rms_epsilon`; `tokenizer.ggml.tokens`, `.merges`, `.token_type`, `.bos_token_id`, `.eos_token_id`, `.pre` | Model file | Text decoder and BPE tokenizer | [`src/modality/text/text.c`](../../src/modality/text/text.c), [`src/tokenizer/bpe.c`](../../src/tokenizer/bpe.c) |
| Tensor names read by the engine | `token_embd.weight`, `output_norm.weight`, `output.weight`, `blk.{i}.attn_norm`, `attn_q`, `attn_k`, `attn_v`, `attn_output`, `ffn_norm`, `ffn_gate`, `ffn_up`, `ffn_down` (each `.weight`) | Model file | Text decoder | [`src/modality/text/text.c`](../../src/modality/text/text.c) |
| Prompt | UTF-8 bytes | Host, CLI `--prompt`, server `prompt` field | `eos_session_feed` (text modality only) | [`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h) |
| Token ids | `uint32_t` | BPE tokenizer encode; scheduler step | Text decoder; `eos_session_decode` | [`src/tokenizer/bpe.c`](../../src/tokenizer/bpe.c), [`src/sched/greedy.c`](../../src/sched/greedy.c) |
| KV cache and logits | F32 buffers; K and V laid out `[layer][pos][n_kv_head * head_dim]`; logits `n_vocab` floats | [`src/modality/text/text.c`](../../src/modality/text/text.c) | Greedy scheduler | [`src/modality/text/text.h`](../../src/modality/text/text.h) |
| CLI token stream | JSON Lines: `{"t":...,"i":...}` per token, then `{"done":true,"reason":...,"n_tokens":...,"ms":...,"tok_per_s":...}`; on failure `reason` is `error` with a `detail` naming the call | `eosllm-cli --stream-jsonl` | VS Code extension ([`vscode-extension/src/extension.ts`](../../vscode-extension/src/extension.ts)) | [`docs/cli.md`](../cli.md), section "JSONL streaming protocol" |
| Server generate request | JSON body with `prompt` (required) and `max_tokens` (default 64; values outside 1 to 8192 fall back to 64), plus the other fields listed in `docs/server.md`; at most 64 KiB per request | Local HTTP client | `handle_generate` | [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c), [`docs/server.md`](../server.md) |
| Server token stream | SSE: `event: token` with `{"t":...,"i":...}`, then one `event: done` with `reason` and `n_tokens`, or `reason: "error"` with a `detail` | `eosllm-server` `POST /generate` | Browser extension ([`browser-extension/src/background.ts`](../../browser-extension/src/background.ts)) and any local HTTP client | [`docs/server.md`](../server.md) |
| Capability report | JSON with `library_version`, `abi_version`, `compile_time` (OS flags `posix`, `zephyr`, `freertos`, `baremetal`, `threads`, and groups `kernels`, `quants`, `modalities`, `tokenizers`, `formats`, `schedulers`), `runtime_bits`, `eosm_max_version`; the server adds `server_version` | `eosllm-cli --caps`; server `GET /caps` | Humans, clients | [`src/core/caps.c`](../../src/core/caps.c), [`tools/eosllm-cli/main.c`](../../tools/eosllm-cli/main.c), [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c) |
| Benchmark snapshot | JSON records per backend, op and shape | `make benchmark` writes `docs/benchmarks/host.json` | `make bench-diff` ([`tools/bench_diff.py`](../../tools/bench_diff.py)) against [`docs/benchmarks/baseline-x86_64.json`](../benchmarks/baseline-x86_64.json) | [`docs/benchmarks.md`](../benchmarks.md) |
| Release artefacts | Platform archives, source tarball, `SHA256SUMS`, `sbom.cdx.json`, `sbom.spdx.json`, per-artefact `.sig.bundle`, optional `SHA256SUMS.minisig` | [`release.yml`](../../.github/workflows/release.yml) `publish-release` job | Users; VS Code extension post-install script | [`docs/release.md`](../release.md) |
| Test model files | GGUF files listed with their SHA-256 values | [`tools/fetch_test_models.sh`](../../tools/fetch_test_models.sh) downloads into `tests/data/` (not committed) | Golden and oracle tests | [`tests/data/README.md`](../../tests/data/README.md) |
| Registry entry | JSON (`name`, `description`, `version`, `repository`, `remotes`) | [`server.json`](../../server.json) | `.github` `reusable-server-json.yml` through [`server-json.yml`](../../.github/workflows/server-json.yml) | [`docs/server.md`](../server.md), section "MCP Registry" |

## Flow diagram

Current state.

```mermaid
flowchart LR
  GG["GGUF file"] --> PROBE["eos_model_open: probe formats by magic"]
  EM[".eosm file"] --> PROBE
  GG -->|"eosllm-convert from-gguf"| EM
  PROBE --> MODEL["eos_model_t (tensors, metadata)"]
  MODEL --> OPEN["eos_session_open"]
  P["Prompt (UTF-8)"] --> FEED["eos_session_feed: BPE encode, prefill KV"]
  OPEN --> FEED
  FEED --> STEP["eos_session_step: decoder step, greedy argmax"]
  STEP -->|"token id"| DEC["eos_session_decode"]
  STEP -->|"next step"| STEP
  DEC --> OUT1["Host buffer"]
  DEC --> OUT2["CLI stdout or JSONL"]
  DEC --> OUT3["Server SSE token events"]
  OUT2 --> VSX["VS Code extension"]
  OUT3 --> BRX["Browser extension"]
```

## Flow-matrix rows

The baseline [flow matrix](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/baseline/flow-matrix.csv) defines flows between zones Z0 to Z6. The design places optional inference in Z3 ("eAI or eLLM optional bounded inference Z3", `diagrams/06-runtime.mmd`). These are the rows eLLM takes part in, with the authority and negative acceptance the matrix requires. "Status" is the state at `c78e856`.

| Flow | Source to destination | eLLM's part | Required authority or constraint | Negative acceptance | Status |
| --- | --- | --- | --- | --- | --- |
| flow F04 | Z0 capture to Z3 inference worker | Consumer of capture buffers | Scope, lifetime, no write to controller memory | Deny invalid handles and stale completion | Not implemented: input is text only; vision and audio modalities are stubs ([`src/core/session.c`](../../src/core/session.c), [`src/modality/vision/vision.c`](../../src/modality/vision/vision.c)) |
| flow F14 | Z2 aid manager to Z3 model worker | Receiver of an inference job | Admitted model, bounded buffer and deadline | Unsupported backend, invalid buffer, timeout | Not implemented: no admission input reaches the engine (EI20); `eos_session_set_deadline` stores a deadline that no scheduler enforces ([`src/sched/deadline.c`](../../src/sched/deadline.c); [eLLM#61](https://github.com/embeddedos-org/eLLM/issues/61)); unsupported backends are reported as `EOS_E_UNSUPPORTED` ([`src/kernels/register_all.c`](../../src/kernels/register_all.c)) |
| flow F15 | Z3 model worker to Z2 aid/eventd | Producer of an observation | Model/version, quality, status, no authority | Mock or invalid output rejected | Not implemented: output is token ids and text with no model identity, version, quality or status envelope; gap below |
| flow F24 | Z5 CI to Z5 independent signer | Producer of a release candidate | Source digest, tests, role separation | Unapproved candidate rejected; no key export | Partial: [`release.yml`](../../.github/workflows/release.yml) builds, tests (`make all-checks` in `build-linux-x86_64`) and signs in one workflow; reviewed intake is EI27 and EB:B13 |
| flow F25 | Z5 independent signer to Z6 artifact service | Publisher | Signed manifest and actual artifact digest | Consumer verification failure | Partial: `SHA256SUMS`, cosign bundles and SBOMs are attached to the GitHub Release ([`release.yml`](../../.github/workflows/release.yml)); no EC07 manifest; signing policy owner is OD-11 |
| flow F28 | Z3 any to Z0 output or driver | Must deny | DENY | Direct access negative test | No code path (no HAL, eos or eAI include in `src/`, `include/`, `tools/`); no negative test |
| flow F29 | Z3 any to Z1 key export or audit delete | Must deny | DENY | No raw keys or audit deletion | No key or audit code in the engine; no negative test |
| flow F30 | Z2 ordinary or Z3 any to Z4 activation or slot write | Must deny | DENY | No maintenance access without separate role | No update or slot code; no negative test |
| flow F33 | Z3 model worker to arbitrary network or device node | Must deny | DENY unless an explicit separate provider or accelerator contract exists | Sandbox negative test | The library has no socket code; `eosllm-server` is a separate listener with no zone (EI30); no negative test |

Not applicable: flow F12 and flow F13 (eLLM is not an agent or MCP adapter; see the MCP registry gap in the [README](README.md#gaps)), flow F16 (media worker), flow F31 (CI identity to signing key; covered in [SECURITY-ARCHITECTURE.md](SECURITY-ARCHITECTURE.md#forbidden-flows-to-deny)), and every Z0, Z1, Z4 and Z6 row.

```mermaid
flowchart LR
  subgraph Z2["Z2 local services"]
    AID["eos-aid (eAI)"]
    EVT["eos-eventd"]
  end
  subgraph Z3["Z3 model workers"]
    W["eLLM text engine (target)"]
  end
  subgraph Z0["Z0 device"]
    CAP["Capture"]
    OUT["Output or driver"]
  end
  CAP -.->|"flow F04: not implemented"| W
  AID -.->|"flow F14: admitted model, deadline; not implemented"| W
  W -.->|"flow F15: typed observation; not implemented"| EVT
  W -.-x|"flow F28: deny"| OUT
```

## Persistence

- The library keeps no persistent state. Its only global state is the in-process module registry ([`src/core/registry.c`](../../src/core/registry.c)) and a thread-local last-error buffer ([`src/core/error.c`](../../src/core/error.c)).
- Both format readers load the whole model file into one buffer owned by the model; tensors point into it ([`src/format/gguf/gguf.c`](../../src/format/gguf/gguf.c), [`src/format/eosm/eosm.c`](../../src/format/eosm/eosm.c), [`src/core/model_internal.h`](../../src/core/model_internal.h)).
- `eosllm-server` keeps no state between requests; each `POST /generate` opens and closes its own model and session ([`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c), `handle_generate`).
- Files are written only by tools: `eosllm-convert` writes `.eosm`; `make benchmark` writes `docs/benchmarks/host.json`.
- The browser extension keeps its settings in `chrome.storage.local` ([`browser-extension/src/background.ts`](../../browser-extension/src/background.ts)) under the `storage` permission ([`browser-extension/manifest.json`](../../browser-extension/manifest.json)).
- The VS Code extension runs the `eosllm-cli` binary found in the directory named by its `eosllm.binDir` setting ([`vscode-extension/package.json`](../../vscode-extension/package.json)).

## Provenance and evidence records produced

| Record | Exists today | Path |
| --- | --- | --- |
| Integrity trailer inside `.eosm` | Yes: SHA-256 over the file contents before the trailer, recomputed on open | [`src/format/eosm/eosm.c`](../../src/format/eosm/eosm.c), [`docs/file_format.md`](../file_format.md) section 10 |
| Release checksums | Yes: `SHA256SUMS` over every release artefact | [`release.yml`](../../.github/workflows/release.yml), step "Compute SHA256SUMS" |
| SBOM | Yes: CycloneDX and SPDX files from `anchore/sbom-action` | [`release.yml`](../../.github/workflows/release.yml) |
| Artefact signatures | Yes: cosign keyless `sign-blob` per artefact; minisign over `SHA256SUMS` when the key secret is present | [`release.yml`](../../.github/workflows/release.yml), [`docs/release.md`](../release.md) |
| Typed test receipt (EC06, ADR-208) | No. CI produces job logs, a coverage XML for `tests/unit` and a benchmark JSON | [`ci.yml`](../../.github/workflows/ci.yml) |
| Component manifest (EC07) | No | See [DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md#target-state-v1021) |
| Model bundle record (EC11) | No | See the target state below |
| Observation record for inference output (EC10, flow F15) | No | See the gaps below |

## Current state

Data enters as a model file and a UTF-8 prompt and leaves as token ids and decoded text. The engine takes the model file path from its caller and opens it through the OS shim ([`src/core/model.c`](../../src/core/model.c)). The `.eosm` format carries its own metadata and a whole-file SHA-256 trailer ([`docs/file_format.md`](../file_format.md)). Signed manifests are listed under "Open questions for v2" in that document. Generation output goes to the host buffer, CLI stdout (plain text or JSON Lines) or SSE. Nothing in the code emits an organisation contract format.

## Target state (v10.2.1)

- **EC11 model bundle and task.** eLLM is a producer of EC11 with eAI; the authority is "eAI/eLLM + eSec". EC11's minimum semantics are "digest, format, preprocessing, runtime, backend/driver, operators, resource and eval budgets, rights; signature verified on load; eLLM adapter (EI20)". Its negative tests are "missing/corrupt/incompatible model, stub result, OOM, latency budget" (contract index row EC11). eLLM model files reach the engine only through eAI admission once the adapter exists (EI20; ADR-207 decision 4).
- **flow F14 and flow F15.** An inference job arrives from the aid manager with an admitted model, a bounded buffer and a deadline, and the result leaves as a typed observation that carries model and version, quality and status and has no authority (flow matrix; organisation `architecture.md` §5.1 runtime diagram; ADR-207 decision 2).
- **Evidence.** Build and test results are recorded as EC06-style typed receipts per target, operation and artefact; a pass in one dimension is never borrowed for another (ADR-208 decisions 1 to 3).
- **Release provenance.** Release artefacts carry digests and signatures produced only in the allowlisted `release.yml` under the approval gate, never from pull-request CI (ADR-205 decision 8).
- **Context.** Any retrieval context passed into a prompt comes from eDB governed context under EC14, not from an eLLM-local store (organisation `architecture.md` §5.1 and §5.4; EC14).

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| No mapping from eLLM model formats to EC11, and a parallel local manifest spec | `.eosm` v1 defines its own header, capability bits and metadata ([`docs/file_format.md`](../file_format.md)); GGUF metadata is read as-is ([`src/format/gguf/gguf.c`](../../src/format/gguf/gguf.c)). No document records how either maps to EC11 minimum semantics. [`docs/track1/capability-manifest.md`](../track1/capability-manifest.md) defines a separate JSON capability manifest (`model`, `capabilities`, `backends`, `max_arena_kb`) that is not in the contract index. The design does not say whether `.eosm` is an EC11 payload format or is wrapped by one | EC11; EI20; OD-4 (contract and schema home) | EI20 ([eAI#199](https://github.com/embeddedos-org/eAI/issues/199)) |
| No typed evidence receipts | [`ci.yml`](../../.github/workflows/ci.yml) uploads `coverage.xml` and writes `benchmark.json`; no receipt with target, operation, result class (pass, fail, not run, unsupported) and artefact digests exists | ADR-208 decisions 1 and 2; EC06 | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| flow F15 typed observation has no producer in eLLM and no contract producer entry | Generation output is token ids and text only ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h), [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c)); no record carries model identity, version, quality or status. The contract index lists EC10 producers as "eos (device); gateway units", not eAI or eLLM, although `diagrams/06-runtime.mmd` and flow F15 have inference emitting a typed observation. EI20's acceptance criteria do not mention the output record | flow F15; EC10; `diagrams/06-runtime.mmd` node INF; ADR-207 decision 2 | tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
