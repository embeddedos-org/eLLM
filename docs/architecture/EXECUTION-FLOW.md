# eLLM: Execution flow

- Status: Proposed
- Last verified against: master at c78e856
- Organisation design: EoS v10.2.1 (`.github/docs/ecosystem/`)

## Entry points

| Entry point | Path | How it starts |
| --- | --- | --- |
| Library | [`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h) | Host calls `eos_init_defaults` (or `eos_os_provide` plus individual registrations), then `eos_model_open`, `eos_session_open`, `eos_session_feed`, repeated `eos_session_step` and `eos_session_decode`, then `eos_session_close` and `eos_model_close` |
| `eosllm-cli` | [`tools/eosllm-cli/main.c`](../../tools/eosllm-cli/main.c) | `--model <path> --prompt <text> [--n N] [--ctx N] [--stream-jsonl]`; diagnostics `--smoke`, `--smoke-bad-magic`, `--smoke-empty-stream`, `--last-error`, `--caps`, `--metadata`, `--version` ([`docs/cli.md`](../cli.md)) |
| `eosllm-server` | [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c) | `[--port N] [--bind ADDR] [--allow-origin ORIGIN]`; defaults `127.0.0.1:7777`; single-threaded `select()` loop serving one connection at a time ([`docs/server.md`](../server.md)) |
| `eosllm-bench` | [`tools/eosllm-bench/main.c`](../../tools/eosllm-bench/main.c) | `make benchmark` ([`Makefile`](../../Makefile)) |
| `eosllm-convert` | [`tools/eosllm-convert/main.c`](../../tools/eosllm-convert/main.c) | `from-gguf <in.gguf> -o <out.eosm>` |
| VS Code extension | [`vscode-extension/src/extension.ts`](../../vscode-extension/src/extension.ts) | Spawns `eosllm-cli --stream-jsonl` once per prompt |
| Browser extension | [`browser-extension/src/background.ts`](../../browser-extension/src/background.ts) | `fetch` to the configured local server |
| Make targets | [`Makefile`](../../Makefile) | `lib`, `tools`, `test`, `smoke`, `smoke-all`, `server-smoke`, `sanitize`, `sanitize-cli`, `sanitize-bench`, `determinism`, `benchmark`, `bench-diff`, `fuzz-eosm`, `fuzz-gguf`, `check-errors`, `check-includes`, `all-checks`, `config`, `help` |

## Main sequence diagrams

### CLI generation

```mermaid
sequenceDiagram
  participant U as User or VS Code extension
  participant C as eosllm-cli
  participant L as libeosllm
  participant F as Format reader (gguf or eosm)
  U->>C: "--model path --prompt text --n N"
  C->>L: eos_init_defaults()
  L-->>C: EOS_OK (shim and modules registered)
  C->>L: eos_model_open(path)
  L->>F: probe, then open
  F-->>L: eos_model_t or EOS_E_FORMAT / EOS_E_IO
  C->>L: eos_session_open(model, params)
  C->>L: eos_session_feed(TEXT, prompt)
  Note over L: BPE encode, prefill KV with all but last token
  loop "until N tokens, end-of-sequence token or error"
    C->>L: eos_session_step()
    L-->>C: token id or status
    C->>L: eos_session_decode(token)
    C-->>U: text, or one JSONL record
  end
  C-->>U: final JSONL "done" record (with --stream-jsonl)
  C->>L: eos_session_close(), eos_model_close()
```

The CLI reads `tokenizer.ggml.eos_token_id` from model metadata and stops when the model emits it ([`tools/eosllm-cli/main.c`](../../tools/eosllm-cli/main.c); test [`tests/cli/test_stop_at_eos.sh`](../../tests/cli/test_stop_at_eos.sh)).

### Server generation

```mermaid
sequenceDiagram
  participant B as Local client (browser extension, curl)
  participant S as eosllm-server
  participant L as libeosllm
  B->>S: "POST /generate {prompt, max_tokens, ...}"
  S->>S: parse body (size cap, required prompt)
  S-->>B: "200 text/event-stream"
  S->>L: eos_model_open, eos_session_open, eos_session_feed
  loop "up to max_tokens or first non-OK step"
    S->>L: eos_session_step, eos_session_decode
    S-->>B: "event: token"
  end
  S-->>B: "event: done {reason, n_tokens}"
  S->>L: eos_session_close, eos_model_close
```

## Build, test and release flow

| Workflow | Trigger | Jobs | On the organisation allowlist |
| --- | --- | --- | --- |
| [`ci.yml`](../../.github/workflows/ci.yml) | push to `master`, `v*` tags, pull requests to `master` | `test` matrix (Ubuntu 22.04, macOS, Windows 2022 × Python 3.11 to 3.13): `make`, `make test`, three CLI scripts, the server Content-Length script, pytest over `tests/unit`, `tests/functional`, `tests/simulation`, `tests/performance`, Codecov upload | Yes (file name). It does not call the `.github` workflow guard or approval gate |
| [`codeql.yml`](../../.github/workflows/codeql.yml) | push, pull request, weekly | `analyze` | Yes |
| [`scorecard.yml`](../../.github/workflows/scorecard.yml) | weekly, push, manual | `analysis` | Yes |
| [`release.yml`](../../.github/workflows/release.yml) | tag `v[0-9]*`, manual | `resolve-version`, six platform builds, `build-source-tarball`, `publish-release` (checksums, SBOMs, cosign, optional minisign, GitHub Release) | Yes |
| [`linked-issue.yml`](../../.github/workflows/linked-issue.yml) | pull request | `policy` (calls the `.github` linked-issue policy) | No (the allowlist name for this is `pr-policy.yml`) |
| [`server-json.yml`](../../.github/workflows/server-json.yml) | push, pull request | `server-json` (calls `.github` `reusable-server-json.yml`) | No |
| [`sync-release-branch.yml`](../../.github/workflows/sync-release-branch.yml) | version tags | `sync` | No |
| [`release-vscode-extension.yml`](../../.github/workflows/release-vscode-extension.yml), [`release-browser-extension.yml`](../../.github/workflows/release-browser-extension.yml) | extension tags, manual | `build-and-publish` | No |
| [`book-build.yml`](../../.github/workflows/book-build.yml), [`video-build.yml`](../../.github/workflows/video-build.yml) | push, release, manual | `validate`, `build-pdf`, `attach-to-release`; `render-video` | No |

The allowlist is `governance/workflows.json` in embeddedos-org/.github: `ci.yml`, `pr-policy.yml`, `codeql.yml`, `scorecard.yml`, `scheduled.yml`, `release.yml`, `docs.yml`.

```mermaid
flowchart LR
  PR["Pull request"] --> CI["ci.yml: test matrix"]
  PR --> CQ["codeql.yml"]
  PR --> LI["linked-issue.yml (not allowlisted)"]
  PR --> SJ["server-json.yml (not allowlisted)"]
  M["Push to master"] --> CI
  T["Tag v*"] --> REL["release.yml: build, SBOM, sign, publish"]
  T --> SYNC["sync-release-branch.yml (not allowlisted)"]
  REL --> GHR["GitHub Release"]
  GHR --> VSX["VS Code extension post-install"]
```

## Place in the end-to-end flow

| Stage | What the flow says about eLLM | Current state in this repository |
| --- | --- | --- |
| Stage 4: Native build (EP4) | eLLM is an actor and an owning repository for "model build, optional"; outputs include optional model bundles (EC11) and a component manifest skeleton (EC07); embedded targets go through ebuild adapters | Native Makefile build ([`Makefile`](../../Makefile)); no ebuild adapter, EC11 bundle or EC07 manifest |
| Stage 10: Operate | "eAI and eLLM (optional inference)" own inference in Z3; "eLLM: its binding to the eAI contract is planned (EI20)"; G5: EI20 including the EC11 eLLM adapter; no LLM path to HAL or actuators | No eAI binding; no HAL or eos dependency in code |
| Stage 9: Deploy | No profile requires an LLM on the device ("Do not" row) | eLLM is optional; RTOS shims are stubs |

## Current state

Every execution path is a host process: a C host linking the library, the CLI, the server, or a client wrapping one of them. Generation is single stream and greedy. CI builds and tests on three host operating systems; release builds six platform binaries and signs them. No path runs on a device or simulator in CI. The local check on a copy of `c78e856` (aarch64 macOS) ran `make lib`, `make test`, `make tools` and `eosllm-cli --smoke`, all exit 0 ([SYSTEM-OVERVIEW.md](SYSTEM-OVERVIEW.md#current-state)).

## Target state (v10.2.1)

- **Allowlisted workflows only.** Jobs move into `ci.yml`, `pr-policy.yml`, `codeql.yml`, `scorecard.yml`, `scheduled.yml`, `release.yml` and `docs.yml`; `ci.yml` calls the `.github` workflow guard and approval gate; pull-request CI/CD runs after an approving review (`governance/workflows.json`; ADR-205 decision 8; EI18).
- **Required jobs are real.** No `continue-on-error` and no `|| true` in a required job (ADR-208 decision 5; EI18).
- **Stage 4.** The Makefile build is dispatched by an ebuild adapter and emits an EC07 component manifest skeleton (end-to-end flow stage 4).
- **Stage 10 and G5.** eLLM runs as optional Z3 inference behind the EC11 adapter, with negative tests for the EC11 cases (missing, corrupt, incompatible model; stub result; out of memory; latency budget) (EI20; contract index EC11).

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| Workflow files outside the organisation allowlist; no workflow guard or approval gate | Seven files are not on the allowlist: [`book-build.yml`](../../.github/workflows/book-build.yml), [`linked-issue.yml`](../../.github/workflows/linked-issue.yml), [`release-browser-extension.yml`](../../.github/workflows/release-browser-extension.yml), [`release-vscode-extension.yml`](../../.github/workflows/release-vscode-extension.yml), [`server-json.yml`](../../.github/workflows/server-json.yml), [`sync-release-branch.yml`](../../.github/workflows/sync-release-branch.yml), [`video-build.yml`](../../.github/workflows/video-build.yml). [`ci.yml`](../../.github/workflows/ci.yml) has no call to `reusable-workflow-guard.yml` or `reusable-approval-gate.yml` | `governance/workflows.json`; ADR-205 decision 8; ADR-208 decision 5; EI18 | [eLLM#63](https://github.com/embeddedos-org/eLLM/issues/63) |
| A step in the required `test` job is non-blocking | Step "Run performance benchmarks" has `continue-on-error: true` ([`ci.yml`](../../.github/workflows/ci.yml)) | ADR-208 decision 5; EI18 acceptance criterion on required jobs | EI18 |
| Python CI suites are not evidence about the engine | [`README.md`](../../README.md) says the functional, simulation and performance suites "test self-contained Python models and do not call `libeosllm`"; [`tests/unit/test_unit_core.py`](../../tests/unit/test_unit_core.py) defines its own Python tokenizer and KV cache classes. Coverage is measured on `tests/unit` itself ([`ci.yml`](../../.github/workflows/ci.yml)) with a 100% target ([`.coveragerc`](../../.coveragerc), [`codecov.yml`](../../codecov.yml)) | ADR-208 decisions 1 and 8 (no borrowed evidence) | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| Large media committed to Git | [`docs/videos/eosllm_marketing.mp4`](../videos/eosllm_marketing.mp4) is about 17 MB; [`docs/screenshots/`](../screenshots/) about 1.2 MB (`du -sh`) | ADR-208 decision 7; EI18 names other repositories, not eLLM | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
