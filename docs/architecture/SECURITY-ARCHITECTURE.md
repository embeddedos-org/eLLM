# eLLM: Security architecture

- Status: Proposed
- Last verified against: master at c78e856
- Organisation design: EoS v10.2.1 (`.github/docs/ecosystem/`)

Open security findings are tracked through private security advisories (backlog item EI15); this document does not describe them.

This document describes assets, trust boundaries, controls that exist with their paths, and controls the organisation design requires. The repository's own threat model is [`docs/threat_model.md`](../threat_model.md), and its reporting policy is [`SECURITY.md`](../../SECURITY.md).

## Assets

| Asset | Where it lives | Why it matters |
| --- | --- | --- |
| Model files (weights and metadata) | Supplied by the host or user; not stored in the repository ([`tests/data/README.md`](../../tests/data/README.md)) | Integrity of inference; rights and licences of weights (EC11 "rights") |
| Prompts and generated text | Host process memory; CLI stdout; server SSE stream | May contain user data |
| Host process integrity | The library runs inside the host's process with the host's privileges ([`docs/threat_model.md`](../threat_model.md), section 1) | The library shares the host's trust zone |
| Release artefacts and their signatures | GitHub Releases, produced by [`release.yml`](../../.github/workflows/release.yml) | Users install these binaries |
| Release signing identities | Sigstore keyless identity through GitHub OIDC; optional minisign, Apple and Windows signing material held as repository secrets ([`docs/release.md`](../release.md), section "Required GitHub repo secrets") | Authenticity of releases |
| Source and CI configuration | This repository and `.github/workflows/` | Supply chain of every artefact |

## Trust boundaries and zones

Zones are those of ADR-207 (glossary: Z0 device controller and protection; Z1 identity, policy, keys and audit; Z2 local services; Z3 model workers, apps, agents and parsers; Z4 maintenance updater and factory provisioning; Z5 engineering, CI, simulation and offline signing; Z6 site, fleet and cloud). `diagrams/06-runtime.mmd` places "eAI or eLLM optional bounded inference Z3" on the gateway, separate from Z1, Z2 and Z4 identities. `diagrams/04-hardware-authorization.mmd` has no node for eLLM: eLLM does no hardware generation.

| Part of eLLM | Zone today | Zone in the design | Evidence |
| --- | --- | --- | --- |
| `libeosllm.a` in a gateway inference worker | Not deployed in any profile | Z3 (target, behind eAI admission) | Organisation `architecture.md` §5.1; `diagrams/06-runtime.mmd` node INF |
| `libeosllm.a` linked into another host process | The host's zone | Same as the host; no privilege change | [`docs/threat_model.md`](../threat_model.md) |
| `eosllm-server` | Developer workstation | Not placed; EI30 asks for a zone or "outside every profile" | [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c) |
| `eosllm-cli`, `eosllm-bench`, `eosllm-convert`, VS Code and browser extensions | Developer workstation | Outside the runtime zones (developer tools) | [`tools/`](../../tools/), [`vscode-extension/`](../../vscode-extension/), [`browser-extension/`](../../browser-extension/) |
| CI and release workflows | GitHub Actions | Z5 (engineering, CI and signing) | [`.github/workflows/`](../../.github/workflows/) |

| Boundary | Current state | Organisation zone |
| --- | --- | --- |
| Model file into the library | The library parses model bytes from the path or stream it is given ([`src/core/model.c`](../../src/core/model.c)); [`SECURITY.md`](../../SECURITY.md) states that the engine treats every input byte as untrusted | Target: model admission in eAI precedes load (EI20) |
| Host to library (C ABI) | In-process call boundary; no privilege change ([`docs/threat_model.md`](../threat_model.md)) | Same zone as the host; target Z3 for gateway inference |
| Local client to `eosllm-server` | Loopback-bound HTTP/SSE by default ([`docs/server.md`](../server.md), section "Security model") | Developer workstation today; no profile placement yet (EI30) |
| VS Code extension to `eosllm-cli` | Child process with stdio pipes ([`vscode-extension/src/extension.ts`](../../vscode-extension/src/extension.ts)) | Developer workstation |
| Browser extension to server | Manifest V3 host permissions limited to `http://localhost:7777/*` and `http://127.0.0.1:7777/*` ([`browser-extension/manifest.json`](../../browser-extension/manifest.json)) | Developer workstation |
| Source to release | GitHub Actions; signing only in [`release.yml`](../../.github/workflows/release.yml) on tag push or manual dispatch | Z5 |
| Inference output to control | No code path: no HAL, eos or eAI include exists in `src/`, `include/` or `tools/` | ADR-207 decision 2: proposals and typed observations only |

```mermaid
flowchart LR
  subgraph WS["User workstation or host"]
    HOST["Host process"]
    LIB["libeosllm (in host process)"]
    CLI["eosllm-cli"]
    SRV["eosllm-server (loopback)"]
    VSX["VS Code extension"]
    BRX["Browser extension (localhost only)"]
  end
  MF["Model file (untrusted input)"] -->|"boundary: parse"| LIB
  HOST --> LIB
  VSX -->|"stdio"| CLI
  BRX -->|"HTTP on 127.0.0.1"| SRV
  CLI --> LIB
  SRV --> LIB
  subgraph Z5["Z5: GitHub Actions"]
    CI["ci.yml (contents: read)"]
    REL["release.yml (tags, manual)"]
  end
  REL -->|"SHA256SUMS, SBOM, cosign bundles"| GHR["GitHub Release"]
  subgraph TGT["Target (v10.2.1)"]
    EAI["eAI admission (EC11)"] --> Z3["eLLM inference in Z3"]
    Z3 -->|"typed observation only"| EVT["eos-eventd Z2"]
    Z3 -.-x|"denied: flows F28, F29, F30, F33"| Z0["Z0, Z1, Z4, network"]
  end
```

## Forbidden flows to deny

The flow matrix marks flows F28 to F34 as forbidden. Stage 10 of the end-to-end flow asks owning repositories for negative tests of every forbidden flow (jobs TBD). These are required controls for eLLM; the "today" column states only what the repository contains.

| Flow | Forbidden path | Applies to eLLM because | Required control | Today |
| --- | --- | --- | --- | --- |
| flow F28 | Z3 any to Z0 output or driver | Inference runs in Z3 | No HAL, driver or actuator access from the inference worker; direct-access negative test | No HAL, eos or eAI include in `src/`, `include/`, `tools/`; no negative test |
| flow F29 | Z3 any to Z1 key export or audit delete | Inference runs in Z3 | No raw key access and no audit deletion from the worker | The engine has no key store and writes no audit records ([`src/`](../../src/)); no negative test |
| flow F30 | Z2 ordinary or Z3 any to Z4 activation or slot write | Inference runs in Z3 | No maintenance or slot access without the separate maintenance role | No update or slot code; no negative test |
| flow F31 | Z5 coding agent or CI identity to Z5 production signing key | eLLM's CI runs in Z5 | Self-sign and self-approve attempts rejected; signing identities absent from pull-request CI (ADR-205 decisions 1 and 8) | `ci.yml` has `permissions: contents: read`; `release.yml` has no pull-request trigger; approval gate absent ([eLLM#63](https://github.com/embeddedos-org/eLLM/issues/63)); independent signer policy is OD-11 |
| flow F33 | Z3 model worker to arbitrary network or device node | Inference runs in Z3 | No network or device access unless a separate provider or accelerator contract allows it; sandbox negative test | The library has no socket code ([`src/`](../../src/)); `eosllm-server` is a separate listener whose zone EI30 must decide |
| flow F32, flow F34 | Z6 cloud to Z0 actuator; MQTT to Z0 raw actuation | Not applicable | None for eLLM | eLLM has no fleet or MQTT code |

## Identities, keys and signing

- **Release signing.** [`release.yml`](../../.github/workflows/release.yml) requests `id-token: write` for cosign keyless signing and signs each artefact with `cosign sign-blob --bundle`. It computes `SHA256SUMS` and signs it with minisign when that key secret exists. macOS and Windows signing helpers are [`tools/release/sign_and_notarize_macos.sh`](../../tools/release/sign_and_notarize_macos.sh) and [`tools/release/sign_windows.ps1`](../../tools/release/sign_windows.ps1). Verification steps for users are in [`docs/release.md`](../release.md), section "Verification".
- **Pull-request CI.** [`ci.yml`](../../.github/workflows/ci.yml) sets `permissions: contents: read`; [`release.yml`](../../.github/workflows/release.yml) has no pull-request trigger.
- **Device or runtime identity.** None. eLLM has no device identity, no key store and no runtime authentication of its own. Organisation design puts identity in eSec (ADR-207 decision 8).
- **Model signatures.** `.eosm` v1 has an integrity trailer; signed manifests are listed as a v2 open question ([`docs/file_format.md`](../file_format.md), section 13). EC11 assigns signature verification on load to the admission path (EI20).

## Supply-chain controls

| Control | Path |
| --- | --- |
| No third-party runtime libraries in the engine | [`README.md`](../../README.md); include check in [DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md#engine-and-c-tools) |
| Include firewall: `src/` may not include from `tests/`, `tools/` or `build/` | [`tools/check_includes.sh`](../../tools/check_includes.sh), `make check-includes` |
| CodeQL code scanning | [`codeql.yml`](../../.github/workflows/codeql.yml) |
| OpenSSF Scorecard | [`scorecard.yml`](../../.github/workflows/scorecard.yml) |
| SBOM (CycloneDX and SPDX) per release | [`release.yml`](../../.github/workflows/release.yml) |
| Checksums and signatures per release | [`release.yml`](../../.github/workflows/release.yml) |
| Organisation reusable PR policy pinned to a full commit | [`linked-issue.yml`](../../.github/workflows/linked-issue.yml) |
| Test-model downloads checked against recorded SHA-256 values | [`tools/fetch_test_models.sh`](../../tools/fetch_test_models.sh) |

## Controls present today

| Control | What it does | Path |
| --- | --- | --- |
| `.eosm` integrity trailer | SHA-256 over the file contents before the trailer is recomputed on open; a mismatch returns `EOS_E_FORMAT` before sections are parsed | [`src/format/eosm/eosm.c`](../../src/format/eosm/eosm.c), [`src/util/sha256.c`](../../src/util/sha256.c) |
| `.eosm` required capability bits | Unsupported required bits are rejected at open | [`src/format/eosm/eosm.c`](../../src/format/eosm/eosm.c), [`docs/file_format.md`](../file_format.md) section 4 |
| Format probing | A file is opened only by a format whose probe accepts it; otherwise `EOS_E_FORMAT` | [`src/core/model.c`](../../src/core/model.c) |
| GGUF dtype allow-list | Only F32, F16, Q8_0 and Q4_K tensors are accepted | [`src/format/gguf/gguf.c`](../../src/format/gguf/gguf.c), `map_ggml_dtype` |
| Decoder input bounds | A token id outside the vocabulary or a position past `max_context` is refused with a status code | [`src/modality/text/text.c`](../../src/modality/text/text.c), `eosi_text_step` |
| Registry freeze | Module registration is refused once a session is open | [`src/core/registry.c`](../../src/core/registry.c) |
| No-abort error contract | Errors are returned as `eos_status_t`; documented in the public header | [`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h) |
| Explicit unsupported | Stub modules return `EOS_E_UNSUPPORTED`, never success | [`src/kernels/npu/npu.c`](../../src/kernels/npu/npu.c), [`src/sched/deadline.c`](../../src/sched/deadline.c), [`src/quant/mixed.c`](../../src/quant/mixed.c) |
| Server defaults | Binds `127.0.0.1` by default; caps request bodies at 64 KiB with a 413 response | [`tools/eosllm-server/main.c`](../../tools/eosllm-server/main.c), [`docs/server.md`](../server.md) |
| Browser extension scope | Host permissions limited to the local server | [`browser-extension/manifest.json`](../../browser-extension/manifest.json) |
| Fuzzing and sanitiser targets | libFuzzer harnesses for both readers; ASan and UBSan builds of the unit suite, CLI and benchmark | [`tests/fuzz/fuzz_eosm.c`](../../tests/fuzz/fuzz_eosm.c), [`tests/fuzz/fuzz_gguf.c`](../../tests/fuzz/fuzz_gguf.c), [`Makefile`](../../Makefile) targets `fuzz-eosm`, `fuzz-gguf`, `sanitize`, `sanitize-cli`, `sanitize-bench` |
| Regression tests run in CI | Unit suite, CLI regression scripts and the server request-header test | [`ci.yml`](../../.github/workflows/ci.yml), [`tests/unit/test_runner.c`](../../tests/unit/test_runner.c), [`tests/cli/`](../../tests/cli/), [`tests/server/test_content_length.sh`](../../tests/server/test_content_length.sh) |
| Private vulnerability reporting | Reporting through GitHub private advisories | [`SECURITY.md`](../../SECURITY.md) |

## Controls the design requires

These are design requirements from the organisation package, stated generically:

1. **Model admission before load.** A model reaches eLLM only after eAI admission verifies digest and signature and rejects missing, corrupt or unsigned bundles (EI20; EC11; ADR-207 decision 4). Unauthenticated, replayed or invalid models are rejected (EI09).
2. **No control authority.** No route from eLLM output to a HAL, actuator, device request or workflow decision; output is a proposal or typed observation (ADR-207 decision 2; flow F15).
3. **Forbidden flows denied with tests.** flows F28, F29, F30 and F33 are denied for the inference worker, and flow F31 for the CI identity, each with a negative test (flow matrix; end-to-end flow stage 10).
4. **Enforced isolation.** Gateway inference runs in Z3 with its own identity, separate from Z1, Z2 and Z4 (organisation `architecture.md` §5.1). Isolation claims need MPU, MMU, IOMMU, ACL or equivalent enforcement plus tests; process names or containers alone are not evidence (ADR-207 decision 10).
5. **Profile admission.** eLLM enters a profile only with a security-clearance attestation recorded by a maintainer with advisory access (ADR-207 decision 9 and its verification table; EI15).
6. **Release authority.** Signing and evidence lanes run only in the allowlisted `release.yml`, `scheduled.yml` or `ci.yml`, under the workflow guard and approval gate; signing identities are not available to pull-request CI (ADR-205 decision 8). Release signing follows the independent release policy (ADR-205 decision 1; owner OD-11; flows F24 and F25).
7. **Provenance.** Each release carries an EC07 component manifest with SBOM and provenance, built from pinned inputs (EC07; end-to-end flow stage 4).
8. **Review ownership.** A CODEOWNERS file names reviewers for security-relevant paths (adoption map; OD-7).
9. **Current threat model.** The repository threat model covers every shipped surface (library, CLI, server, clients and release path) and is reviewed when a surface is added (ADR-208 decision 6, claims state scope and limitation).

## Current state

eLLM is a host-side library and tool set. Its security controls are input integrity checks for its own format, input bounds in the decoder, defensive defaults in the local server, client permissions scoped to localhost, code scanning, and a signed, checksummed release with SBOMs. It holds no device identity and no runtime keys. It has no binding to eAI admission, and no trust-zone placement exists in code.

## Target state (v10.2.1)

eLLM becomes an optional Z3 text engine behind eAI admission (EC11, EI20). It emits typed observations only (ADR-207 decisions 2 and 3), denies the forbidden flows with tests, runs under enforced isolation (ADR-207 decision 10), enters profiles only through EI15 clearance, and releases through the allowlisted, approval-gated workflows with EC07 provenance (ADR-205 decision 8).

## Gaps that are not security findings

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| No CODEOWNERS file | No CODEOWNERS at the root, in `.github/` or in `docs/` at `c78e856` | Adoption map; OD-7 | [eLLM#65](https://github.com/embeddedos-org/eLLM/issues/65) |
| Workflow guard and approval gate not called; workflow files outside the allowlist | See [EXECUTION-FLOW.md](EXECUTION-FLOW.md#gaps) | ADR-205 decision 8; `governance/workflows.json` | [eLLM#63](https://github.com/embeddedos-org/eLLM/issues/63) |
| No EC11 adapter, so no admission path in front of eLLM | See [SYSTEM-OVERVIEW.md](SYSTEM-OVERVIEW.md#gaps) | EC11; EI20 | EI20 ([eAI#199](https://github.com/embeddedos-org/eAI/issues/199)) |
| No ADR-207 reference record | See [README.md](README.md#gaps) | ADR-207 | [eLLM#65](https://github.com/embeddedos-org/eLLM/issues/65) |
| `eosllm-server` has no zone | See [SYSTEM-OVERVIEW.md](SYSTEM-OVERVIEW.md#gaps) | ADR-207; EI30 | EI30 ([.github#62](https://github.com/embeddedos-org/.github/issues/62)) |
| The forbidden-flow negative-test lane is not assigned for eLLM | Stage 10 of the end-to-end flow names "owning repositories' `ci.yml`: negative tests for every forbidden flow F28 to F34 (jobs TBD)" and lists eAI and eLLM as owning repositories for optional inference. No backlog item gives eLLM such a job or exempts it until a runtime unit exists; [`ci.yml`](../../.github/workflows/ci.yml) has none | flow matrix: flows F28, F29, F30 and F33; end-to-end flow stage 10; ADR-207 decision 2 | tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
