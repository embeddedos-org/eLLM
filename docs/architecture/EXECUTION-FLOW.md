# eLLM: Execution flow

- Status: Proposed
- Last verified against: master at c78e856
- Organisation design: EoS v10.2.1 (`.github/docs/ecosystem/`)

## Entry points

| Entry point | Path | How it starts |
| --- | --- | --- |
| Library | [`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h) | Host calls `eos_init_defaults` (or `eos_os_provide` plus individual registrations), then `eos_model_open`, `eos_session_open`, `eos_session_feed`, repeated `eos_session_step` and `eos_session_decode`, then `eos_session_close` and `eos_model_close` |
| `eosllm-cli` | [`tools/eosllm-cli/main.c`](../../tools/eosllm-cli/main.c) | `--model <path> --prompt <text> [--n N] [--ctx N] [--scheduler NAME] [--stream-jsonl]`; diagnostics `--smoke`, `--smoke-bad-magic`, `--smoke-empty-stream`, `--last-error`, `--caps`, `--metadata`, `--version` ([`docs/cli.md`](../cli.md)) |
| `eosllm-server` | [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c) | `[--port N] [--bind ADDR] [--allow-origin ORIGIN]`; defaults `127.0.0.1:7777`; one listening socket and a blocking accept loop that serves one connection at a time ([`docs/server.md`](../server.md)) |
| `eosllm-bench` | [`tools/eosllm-bench/main.c`](../../tools/eosllm-bench/main.c) | `make benchmark` ([`Makefile`](../../Makefile)); `--shapes-only` |
| `eosllm-convert` | [`tools/eosllm-convert/main.c`](../../tools/eosllm-convert/main.c) | `from-gguf <in.gguf> -o <out.eosm>` |
| Python `eosllm-convert` | [`tools/eosllm-convert/eosllm_convert/cli.py`](../../tools/eosllm-convert/eosllm_convert/cli.py) | `from-gguf` runs the C binary; `from-hf` and `calibrate` are stubs |
| VS Code extension | [`vscode-extension/src/extension.ts`](../../vscode-extension/src/extension.ts) | Commands `eosllm.runPrompt` and `eosllm.openChat` spawn `eosllm-cli --stream-jsonl` once per prompt |
| Browser extension | [`browser-extension/src/background.ts`](../../browser-extension/src/background.ts) | `fetch` to the configured local server |
| Make targets | [`Makefile`](../../Makefile) | `lib`, `tools`, `test`, `smoke`, `smoke-all`, `server-smoke`, `sanitize`, `sanitize-cli`, `sanitize-bench`, `determinism`, `benchmark`, `bench-diff`, `fuzz-eosm`, `fuzz-gguf`, `fuzz-corpus`, `fuzz-corpus-gguf`, `check-errors`, `check-includes`, `stat`, `all-checks`, `config`, `clean`, `help` |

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
  B->>S: "POST /generate {prompt, max_tokens}"
  S->>S: parse body (64 KiB cap, required prompt)
  S-->>B: "200 text/event-stream"
  S->>L: open model and session, eos_session_feed
  loop "up to max_tokens or first non-OK step"
    S->>L: eos_session_step, eos_session_decode
    S-->>B: "event: token"
  end
  S-->>B: "event: done {reason, n_tokens}"
  S->>L: close session and model
```

## Build, test and release flow

| Workflow | Trigger | Jobs | On the organisation allowlist |
| --- | --- | --- | --- |
| [`ci.yml`](../../.github/workflows/ci.yml) | push to `master`, `v*` tags, pull requests to `master` | `test` matrix (Ubuntu 22.04, macOS, Windows 2022 × Python 3.11 to 3.13): `make`, `make test`, three CLI scripts and the server Content-Length script (not on Windows), pytest over `tests/unit`, `tests/functional`, `tests/simulation`, `tests/performance`, Codecov upload | Yes (file name). It does not call the `.github` workflow guard or approval gate |
| [`codeql.yml`](../../.github/workflows/codeql.yml) | push, pull request, weekly | `analyze` | Yes |
| [`scorecard.yml`](../../.github/workflows/scorecard.yml) | weekly, push, manual | `analysis` | Yes |
| [`release.yml`](../../.github/workflows/release.yml) | tag `v[0-9]*`, manual | `resolve-version`, six platform builds, `build-source-tarball`, `publish-release` (see [Release jobs](#release-jobs)) | Yes |
| [`linked-issue.yml`](../../.github/workflows/linked-issue.yml) | pull request | `policy` (calls the `.github` linked-issue policy) | No (the allowlist name for this is `pr-policy.yml`) |
| [`server-json.yml`](../../.github/workflows/server-json.yml) | push and pull request touching `server.json`, `include/eosllm/eosllm.h` or itself | `server-json` (calls `.github` `reusable-server-json.yml` with `expected_version: "0.1.0"`) | No |
| [`sync-release-branch.yml`](../../.github/workflows/sync-release-branch.yml) | tags `vX.Y.Z` and `vX.Y.Z-rc.N` | `sync`: moves `refs/heads/release` to the tag commit | No |
| [`release-vscode-extension.yml`](../../.github/workflows/release-vscode-extension.yml), [`release-browser-extension.yml`](../../.github/workflows/release-browser-extension.yml) | tags `vscode-v*` and `browser-v*`, manual | `build-and-publish`: npm build, package, publish to the marketplaces when tokens exist, GitHub Release | No |
| [`book-build.yml`](../../.github/workflows/book-build.yml) | push or pull request touching `docs/book/**`, `v*` tags, release, manual | `validate`, `build-pdf`, `attach-to-release`; `validate` exits 0 with a warning when `docs/book/book.md` is absent, and later jobs are skipped | No |
| [`video-build.yml`](../../.github/workflows/video-build.yml) | push touching `promo/**`, release, manual | `render-video`; steps are skipped when `promo/promo_scene.py` is absent | No |

Neither `docs/book/` nor `promo/` exists at `c78e856` (`ls docs/book promo`: no such file or directory), so the book and video workflows complete without building anything. The allowlist is `governance/workflows.json` in embeddedos-org/.github: `ci.yml`, `pr-policy.yml`, `codeql.yml`, `scorecard.yml`, `scheduled.yml`, `release.yml`, `docs.yml`.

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
  TV["Tag vscode-v* or browser-v*"] --> XR["extension release workflows (not allowlisted)"]
```

### Release jobs

| Job | Runner | What it runs | Test evidence in the job |
| --- | --- | --- | --- |
| `resolve-version` | `ubuntu-latest` | Version from the tag name, or `git describe` for manual runs | None |
| `build-linux-x86_64` | `ubuntu-latest` | `make all-checks` (unit tests, smoke, determinism, error and include checks, sanitisers; bench-diff when a baseline exists), then release tools and tarball | Yes, `make all-checks` |
| `build-linux-aarch64` | `ubuntu-latest` | Cross build with `aarch64-linux-gnu-gcc`, static, NEON; `make test` under `qemu-user-static` | Unit tests under QEMU user mode |
| `build-linux-arm32` | `ubuntu-latest` | Cross build with `arm-linux-gnueabihf-gcc`, static, `lib tools` | None (QEMU is installed but no test step runs) |
| `build-macos-universal` | `macos-14` | [`tools/release/build_macos_universal.sh`](../../tools/release/build_macos_universal.sh); codesign and notarise when Apple secrets exist | None |
| `build-windows-x86_64` | `windows-latest` | MSYS2 `mingw32-make BUILD=release` with the Win32 shim and AVX2; `eosllm-cli --version` and `--caps`; Authenticode when the certificate exists | Smoke only |
| `build-windows-arm64` | `windows-latest` | Runs CMake if `CMakeLists.txt` exists; otherwise writes a warning and uploads an empty workflow artefact named `eosllm-<version>-windows-arm64-PLACEHOLDER.txt`. There is no `CMakeLists.txt` at `c78e856` | None; no binary is built and the job still succeeds (gap below) |
| `build-source-tarball` | `ubuntu-latest` | `git archive` | None |
| `publish-release` | `ubuntu-latest` | Copy only `*.tar.gz` and `*.zip` artefacts into `dist/`, `SHA256SUMS`, CycloneDX and SPDX SBOMs, cosign keyless per artefact, optional minisign, GitHub Release on `refs/tags/v*` only | None |

## Place in the build DAG (diagram 05)

[`diagrams/05-build-dag.mmd`](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/diagrams/05-build-dag.mmd) has a node ML "Model build, optional" fed by ENV "Pinned host, tools and SDK" and feeding VERIFY "Declared test suites + artifact manifests". eLLM sits in two places of that DAG:

- **ML.** `eosllm-convert from-gguf` turns a GGUF model into an `.eosm` file ([`tools/eosllm-convert/main.c`](../../tools/eosllm-convert/main.c)). Its output is not an EC11 bundle, and its inputs are not pinned by a lock: the C toolchain is the runner default ([DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md#engine-and-c-tools)).
- **Host-tool and library build under ENV.** `make lib tools` builds `libeosllm.a` and the tools as native outputs; the Makefile is the native project file that an ebuild adapter would dispatch (end-to-end flow stage 4). No ebuild adapter exists ([eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68)).
- **VERIFY.** `make test`, the CLI and server scripts and `make all-checks` are the declared suites; no artefact manifest is produced (EC07 gap in [DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md#gaps)).

```mermaid
flowchart LR
  ENV["ENV: pinned host and tools (not pinned today)"] --> MAKE["make lib tools: libeosllm.a, eosllm-*"]
  ENV --> ML["ML: eosllm-convert from-gguf to .eosm"]
  MAKE --> VERIFY["VERIFY: make test, tests/cli, tests/server, make all-checks"]
  ML -.->|"no EC11 bundle"| VERIFY
  VERIFY -.->|"no EC07 manifest"| RELC["Release candidate, SBOM, provenance"]
  RELC --> APPROVE["Independent review and signature (EB:B13, OD-11)"]
```

## Place in the update and feedback loop (diagram 07)

[`diagrams/07-update-feedback.mmd`](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/diagrams/07-update-feedback.mmd): an incident or new requirement becomes an issue and, where needed, an org ADR; a new plan; then TEST "Build, affected tests and evidence in allowlisted workflows"; then approving review and release signature. eLLM takes part in the issue and TEST steps:

- **Issue.** Issues and phase trackers live in this repository ([#59](https://github.com/embeddedos-org/eLLM/issues/59) to [#68](https://github.com/embeddedos-org/eLLM/issues/68)); `linked-issue.yml` enforces a linked issue on pull requests.
- **TEST.** `ci.yml` runs the test matrix, but on pull requests before any approving review, and seven workflow files are outside the allowlist ([eLLM#63](https://github.com/embeddedos-org/eLLM/issues/63)).
- **Staging, trial and recovery.** Not applicable: eLLM has no device-side install path. A model or engine update on a device would go through eAI admission (EI20) and the device updater (eFirmware and eBoot).

## Place in the qualification lanes (diagram 08)

[`diagrams/08-qualification-lanes.mmd`](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/diagrams/08-qualification-lanes.mmd) and [`baseline/diagrams/08-gates.mmd`](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/baseline/diagrams/08-gates.mmd):

| Lane | eLLM's part | Status |
| --- | --- | --- |
| G0 truth gate (inventory, contracts, ownership, EI15, EI16) | Inventory, claims and owners for this repository | Partial: this set; CODEOWNERS missing; release titles and maturity label (EI16) |
| G1 to G4 | None (no device, boot, storage, identity or lifecycle code) | Not applicable |
| G5 "real AI, AI profile only" | eLLM is a G5 participant with eAI, eDB and eos (organisation `architecture.md` §12.1) | Not implemented: no admission (EI20), no task-quality, budget or interference evidence, no real-model test in CI |
| G6 to G9 | Only through G5 when an AI profile is selected | Not applicable |
| EB lanes (EB:B01 to EB:B10) | None | Not applicable |

## Place in the end-to-end flow

| Stage | What the flow says about eLLM | Current state in this repository |
| --- | --- | --- |
| Stage 4: Native build (EP4) | eLLM is an actor and an owning repository for "model build, optional"; outputs include optional model bundles (EC11) and a component manifest skeleton (EC07); embedded targets go through ebuild adapters | Native Makefile build ([`Makefile`](../../Makefile)); no ebuild adapter, EC11 bundle or EC07 manifest |
| Stage 5: Verification (EP5) | Component owners run their own suites and produce typed receipts | `ci.yml` and `release.yml` run suites; no typed receipt |
| Stage 7: Release (EP6) | Each producing repository has one tag-triggered `release.yml` with a tag-equals-version check, checksums, SBOM and provenance; signing never in a pull-request run | `release.yml` exists with checksums, SBOMs and cosign; extension and book workflows also publish releases; no tag-equals-version check ([eLLM#67](https://github.com/embeddedos-org/eLLM/issues/67), EI27) |
| Stage 9: Deploy | No profile requires an LLM on the device ("Do not" row) | eLLM is optional; RTOS shims are stubs |
| Stage 10: Operate | "eAI and eLLM (optional inference)" own inference in Z3; "eLLM: its binding to the eAI contract is planned (EI20)"; G5: EI20 including the EC11 eLLM adapter; no LLM path to HAL or actuators; owning repositories' `ci.yml` carries negative tests for forbidden flows F28 to F34 (jobs TBD) | No eAI binding; no HAL or eos dependency in code; no forbidden-flow negative test |
| Stage 12: Feedback and change | The affected component repository holds issues and fixes | Issues and the linked-issue policy exist |

## Current state

Every execution path is a host process: a C host linking the library, the CLI, the server, or a client wrapping one of them. Generation is single stream and greedy. CI builds and tests on three host operating systems; the release workflow builds five platform binaries and a source tarball; its Windows arm64 job succeeds without building a binary, so no Windows arm64 artefact reaches the release. The only non-native execution in CI is the aarch64 unit suite under QEMU user mode in `release.yml`. The local check on a copy of `c78e856` (aarch64 macOS) ran `make lib`, `make test`, `make tools` and `eosllm-cli --smoke`, all exit 0 ([SYSTEM-OVERVIEW.md](SYSTEM-OVERVIEW.md#current-state)).

## Target state (v10.2.1)

- **Allowlisted workflows only.** Jobs move into `ci.yml`, `pr-policy.yml`, `codeql.yml`, `scorecard.yml`, `scheduled.yml`, `release.yml` and `docs.yml`; `ci.yml` calls the `.github` workflow guard and approval gate; pull-request CI/CD runs after an approving review (`governance/workflows.json`; ADR-205 decision 8; EI18).
- **Required jobs are real.** No `continue-on-error` and no `|| true` in a required job (ADR-208 decision 5; EI18); no job that reports success without doing the work (EI28).
- **One release path.** One tag-triggered path in `release.yml` that fails when the tag differs from the single version source (EI27).
- **Stage 4.** The Makefile build is dispatched by an ebuild adapter and emits an EC07 component manifest skeleton (end-to-end flow stage 4).
- **Stage 10 and G5.** eLLM runs as optional Z3 inference behind the EC11 adapter, with negative tests for the EC11 cases (missing, corrupt, incompatible model; stub result; out of memory; latency budget) (EI20; contract index EC11).

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| Workflow files outside the organisation allowlist; no workflow guard or approval gate | Seven files are not on the allowlist: [`book-build.yml`](../../.github/workflows/book-build.yml), [`linked-issue.yml`](../../.github/workflows/linked-issue.yml), [`release-browser-extension.yml`](../../.github/workflows/release-browser-extension.yml), [`release-vscode-extension.yml`](../../.github/workflows/release-vscode-extension.yml), [`server-json.yml`](../../.github/workflows/server-json.yml), [`sync-release-branch.yml`](../../.github/workflows/sync-release-branch.yml), [`video-build.yml`](../../.github/workflows/video-build.yml). [`ci.yml`](../../.github/workflows/ci.yml) has no call to `reusable-workflow-guard.yml` or `reusable-approval-gate.yml` | `governance/workflows.json`; ADR-205 decision 8; ADR-208 decision 5; EI18 | [eLLM#63](https://github.com/embeddedos-org/eLLM/issues/63) |
| A step in the required `test` job is non-blocking | Step "Run performance benchmarks" has `continue-on-error: true` ([`ci.yml`](../../.github/workflows/ci.yml)) | ADR-208 decision 5; EI18 acceptance criterion on required jobs | EI18 |
| Python CI suites are not evidence about the engine | [`README.md`](../../README.md) says the functional, simulation and performance suites "test self-contained Python models and do not call `libeosllm`"; [`tests/unit/test_unit_core.py`](../../tests/unit/test_unit_core.py) defines its own Python tokenizer and KV cache classes. Coverage is measured on `tests/unit` itself ([`ci.yml`](../../.github/workflows/ci.yml)) with a 100% target ([`.coveragerc`](../../.coveragerc), [`codecov.yml`](../../codecov.yml)) | ADR-208 decisions 1 and 8 (no borrowed evidence) | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| Large media committed to Git | [`docs/videos/eosllm_marketing.mp4`](../videos/eosllm_marketing.mp4) is about 17 MB; [`docs/screenshots/`](../screenshots/) about 1.2 MB (`du -sh`) | ADR-208 decision 7; EI18 names other repositories, not eLLM | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| Release and publishing jobs that succeed without building anything | `build-windows-arm64` uploads an empty `...-windows-arm64-PLACEHOLDER.txt` workflow artefact because the repository has no `CMakeLists.txt`, and reports success; `publish-release` depends on it and copies only `*.tar.gz` and `*.zip`, so the release silently lacks the Windows arm64 build ([`release.yml`](../../.github/workflows/release.yml)). [`book-build.yml`](../../.github/workflows/book-build.yml) and [`video-build.yml`](../../.github/workflows/video-build.yml) watch `docs/book/**` and `promo/**`, which do not exist, and finish without output. [`tests/test_emulation_simulation.c`](../../tests/test_emulation_simulation.c) and [`tests/test_performance_benchmarks.c`](../../tests/test_performance_benchmarks.c) print pass lines without calling the engine and are not built by any target | ADR-208 decision 3 (a stub is never a pass); EI27 (one release path); EI28 ("deploy or release jobs that only echo are removed or reported as not run") | tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
