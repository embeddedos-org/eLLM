# eLLM: Data flow

- Status: Proposed
- Last verified against: master at c78e856
- Organisation design: EoS v10.2.1 (`.github/docs/ecosystem/`)

## Data objects and formats

No cross-repository contract (EC) format is produced or consumed by the code at this commit. Every format below is repository-local unless the row says otherwise.

| Object | Format | Producer | Consumer | Defined in |
| --- | --- | --- | --- | --- |
| GGUF model file | GGUF v3 (external format); F32, F16, Q8_0 and Q4_K tensors | External tools; not produced here | `eos_model_open` via [`src/format/gguf/gguf.c`](../../src/format/gguf/gguf.c) | [`README.md`](../../README.md), section "What it does" |
| `.eosm` model file | `.eosm` v1: 64-byte header with magic `EOSM`, capability bits, metadata key-value section, tensor manifest, calibration tables, load-group index, tensor data, 32-byte SHA-256 trailer | `eosllm-convert from-gguf` ([`tools/eosllm-convert/main.c`](../../tools/eosllm-convert/main.c), [`src/format/eosm/writer.c`](../../src/format/eosm/writer.c), [`src/format/eosm/from_model.c`](../../src/format/eosm/from_model.c)) | [`src/format/eosm/eosm.c`](../../src/format/eosm/eosm.c) | [`docs/file_format.md`](../file_format.md) |
| Prompt | UTF-8 bytes | Host, CLI `--prompt`, server `prompt` field | `eos_session_feed` (text modality only) | [`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h) |
| Token ids | `uint32_t` | BPE tokenizer encode; scheduler step | Text decoder; `eos_session_decode` | [`src/tokenizer/bpe.c`](../../src/tokenizer/bpe.c), [`src/sched/greedy.c`](../../src/sched/greedy.c) |
| KV cache and logits | `float` buffers in the text modality state | [`src/modality/text/text.c`](../../src/modality/text/text.c) | Greedy scheduler | Internal only |
| CLI token stream | JSON Lines: `{"t":...,"i":...}` per token, then `{"done":true,"reason":...,"n_tokens":...,"ms":...,"tok_per_s":...}` | `eosllm-cli --stream-jsonl` | VS Code extension ([`vscode-extension/src/extension.ts`](../../vscode-extension/src/extension.ts)) | [`docs/cli.md`](../cli.md), section "JSONL streaming protocol" |
| Server token stream | SSE: `event: token` with `{"t":...,"i":...}`, then one `event: done` | `eosllm-server` `POST /generate` | Browser extension ([`browser-extension/src/background.ts`](../../browser-extension/src/background.ts)) and any local HTTP client | [`docs/server.md`](../server.md) |
| Capability report | JSON with `library_version`, `abi_version`, `compile_time`, `runtime_bits`, `eosm_max_version` | `eosllm-cli --caps`; server `GET /caps` | Humans, clients | [`src/core/caps.c`](../../src/core/caps.c), [`tools/eosllm-cli/main.c`](../../tools/eosllm-cli/main.c) |
| Benchmark snapshot | JSON | `make benchmark` writes `docs/benchmarks/host.json` | `make bench-diff` ([`tools/bench_diff.py`](../../tools/bench_diff.py)) against [`docs/benchmarks/baseline-x86_64.json`](../benchmarks/baseline-x86_64.json) | [`docs/benchmarks.md`](../benchmarks.md) |
| Release artefacts | Platform archives, source tarball, `SHA256SUMS`, `sbom.cdx.json`, `sbom.spdx.json`, per-artefact `.sig.bundle`, optional `SHA256SUMS.minisig` | [`release.yml`](../../.github/workflows/release.yml) `publish-release` job | Users; VS Code extension post-install script | [`docs/release.md`](../release.md) |
| Test model files | GGUF files listed with their SHA-256 values | [`tools/fetch_test_models.sh`](../../tools/fetch_test_models.sh) downloads into `tests/data/` (not committed) | Golden and oracle tests | [`tests/data/README.md`](../../tests/data/README.md) |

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

## Persistence

- The library keeps no persistent state. Its only global state is the in-process module registry ([`src/core/registry.c`](../../src/core/registry.c)) and a thread-local last-error buffer ([`src/core/error.c`](../../src/core/error.c)).
- `eosllm-server` keeps no state between requests; each `POST /generate` opens and closes its own model and session ([`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c), `handle_generate`).
- Files are written only by tools: `eosllm-convert` writes `.eosm`; `make benchmark` writes `docs/benchmarks/host.json`.
- The browser extension asks for the `storage` permission ([`browser-extension/manifest.json`](../../browser-extension/manifest.json)) for its options page ([`browser-extension/src/options.html`](../../browser-extension/src/options.html)).
- The VS Code extension post-install script places an `eosllm-cli` binary from the repository's GitHub Releases in the extension's binary directory ([`vscode-extension/scripts/postinstall.js`](../../vscode-extension/scripts/postinstall.js)).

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

## Current state

Data enters as a model file and a UTF-8 prompt and leaves as token ids and decoded text. The engine takes the model file path from its caller and opens it through the OS shim ([`src/core/model.c`](../../src/core/model.c)). The `.eosm` format carries its own metadata and a whole-file SHA-256 trailer ([`docs/file_format.md`](../file_format.md)). Signed manifests are listed under "Open questions for v2" in that document. Generation output goes to the host buffer, CLI stdout (plain text or JSON Lines) or SSE. Nothing in the code emits an organisation contract format.

## Target state (v10.2.1)

- **EC11 model bundle and task.** eLLM is a producer of EC11 with eAI; the authority is "eAI/eLLM + eSec". EC11's minimum semantics are "digest, format, preprocessing, runtime, backend/driver, operators, resource and eval budgets, rights; signature verified on load; eLLM adapter (EI20)". Its negative tests are "missing/corrupt/incompatible model, stub result, OOM, latency budget" (contract index row EC11). eLLM model files reach the engine only through eAI admission once the adapter exists (EI20; ADR-207 decision 4).
- **Typed observations.** Inference output leaves the gateway inference zone as a typed observation into `eos-eventd`, never as a device command (organisation `architecture.md` §5.1 runtime diagram; ADR-207 decision 2).
- **Evidence.** Build and test results are recorded as EC06-style typed receipts per target, operation and artefact; a pass in one dimension is never borrowed for another (ADR-208 decisions 1 to 3).
- **Release provenance.** Release artefacts carry digests and signatures produced only in the allowlisted `release.yml` under the approval gate, never from pull-request CI (ADR-205 decision 8).
- **Context.** Any retrieval context passed into a prompt comes from eDB governed context under EC14, not from an eLLM-local store (organisation `architecture.md` §5.1 and §5.4; EC14).

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| No mapping from eLLM model formats to EC11, and a parallel local manifest spec | `.eosm` v1 defines its own header, capability bits and metadata ([`docs/file_format.md`](../file_format.md)); GGUF metadata is read as-is ([`src/format/gguf/gguf.c`](../../src/format/gguf/gguf.c)). No document records how either maps to EC11 minimum semantics. [`docs/track1/capability-manifest.md`](../track1/capability-manifest.md) defines a separate JSON capability manifest (`model`, `capabilities`, `backends`, `max_arena_kb`) that is not in the contract index. The design does not say whether `.eosm` is an EC11 payload format or is wrapped by one | EC11; EI20; OD-4 (contract and schema home) | EI20 ([eAI#199](https://github.com/embeddedos-org/eAI/issues/199)) |
| No typed evidence receipts | [`ci.yml`](../../.github/workflows/ci.yml) uploads `coverage.xml` and writes `benchmark.json`; no receipt with target, operation, result class (pass, fail, not run, unsupported) and artefact digests exists | ADR-208 decisions 1 and 2; EC06 | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
