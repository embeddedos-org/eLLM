# eLLM: Dependency graph

- Status: Proposed
- Last verified against: master at c78e856
- Organisation design: EoS v10.2.1 (`.github/docs/ecosystem/`)

## Build and runtime dependencies

### Engine and C tools

| Dependency | Version | Where pinned | Notes |
| --- | --- | --- | --- |
| C99 compiler (`cc`, `gcc` or `clang`) | Not pinned | [`Makefile`](../../Makefile) (`CC ?= cc`, `-std=c99`) | CI uses the runner's default compiler; Windows uses MinGW-w64 from MSYS2 ([`ci.yml`](../../.github/workflows/ci.yml)) |
| `make`, `ar`, `ranlib` | Not pinned | [`Makefile`](../../Makefile) | |
| C standard library and `libm` | Host libc | [`Makefile`](../../Makefile) links tools and tests with `-lm` | The core includes only standard headers plus ISA intrinsics headers (`immintrin.h`, `arm_neon.h`, `cpuid.h`) |
| Winsock (`ws2_32`) | Host | [`Makefile`](../../Makefile) (`SERVER_LDLIBS`) | Windows server build only |
| clang with libFuzzer | Not pinned | [`Makefile`](../../Makefile) targets `fuzz-eosm`, `fuzz-gguf` | Optional |
| Third-party runtime libraries | None | [`README.md`](../../README.md): "no third-party runtime dependencies" | Checked: no non-standard `#include <...>` under `src/` or `include/` |
| MinGW-w64 GCC and make (Windows) | MSYS2 rolling packages `mingw-w64-x86_64-gcc`, `make` | [`ci.yml`](../../.github/workflows/ci.yml) (`msystem: mingw64`), [`release.yml`](../../.github/workflows/release.yml) (`msystem: MINGW64`) | Not version-pinned |
| Win32 cross toolchain | `x86_64-w64-mingw32-gcc`, `-ar`, `-ranlib` | [`build/toolchains/win32-x86_64.mk`](../../build/toolchains/win32-x86_64.mk) | Not version-pinned |

### Python tools and tests

| Dependency | Version | Where declared | Notes |
| --- | --- | --- | --- |
| Python | `>=3.10` (tools); 3.11, 3.12, 3.13 (CI matrix) | [`tools/eosllm-convert/pyproject.toml`](../../tools/eosllm-convert/pyproject.toml), [`tools/eosllm-quant-lab/pyproject.toml`](../../tools/eosllm-quant-lab/pyproject.toml), [`ci.yml`](../../.github/workflows/ci.yml) | |
| `safetensors>=0.4.0`, `gguf>=0.9.0`, `numpy>=1.26.0`, `torch>=2.1.0` | Lower bounds only | [`tools/eosllm-convert/pyproject.toml`](../../tools/eosllm-convert/pyproject.toml) | No lock file |
| `torch>=2.1.0`, `numpy>=1.26.0`, `datasets>=2.0.0`, `tqdm` | Lower bounds or none | [`tools/eosllm-quant-lab/pyproject.toml`](../../tools/eosllm-quant-lab/pyproject.toml) | No lock file |
| `pytest`, `pytest-cov`, `pytest-benchmark` | Not pinned | [`ci.yml`](../../.github/workflows/ci.yml), step "Install Python test dependencies" | |

### Editor and browser clients

| Dependency | Version range | Where declared |
| --- | --- | --- |
| `typescript ^5.3.0`, `vite ^5.0.0`, `@crxjs/vite-plugin ^2.0.0-beta.21`, `@types/chrome ^0.0.260`, `web-ext ^7.11.0` | Caret ranges; no lock file | [`browser-extension/package.json`](../../browser-extension/package.json) |
| `typescript ^5.3.0`, `@types/node ^20.0.0`, `@types/vscode ^1.85.0`, `@vscode/vsce ^2.22.0` | Caret ranges; no lock file | [`vscode-extension/package.json`](../../vscode-extension/package.json) |
| `eosllm-cli` binary | Located through the `eosllm.binDir` setting | [`vscode-extension/package.json`](../../vscode-extension/package.json) |
| VS Code engine | `^1.85.0` | [`vscode-extension/package.json`](../../vscode-extension/package.json) (`engines.vscode`) |
| Firefox minimum | `115.0` | [`browser-extension/manifest.json`](../../browser-extension/manifest.json) (`strict_min_version`) |
| Node.js for extension builds | `20` | [`release-vscode-extension.yml`](../../.github/workflows/release-vscode-extension.yml), [`release-browser-extension.yml`](../../.github/workflows/release-browser-extension.yml) (`node-version`) |

### CI and release actions

| Action or tool | Reference used | Workflow |
| --- | --- | --- |
| `actions/checkout` | `@v4` | all workflows |
| `actions/setup-python` | `@v5` | [`ci.yml`](../../.github/workflows/ci.yml), [`video-build.yml`](../../.github/workflows/video-build.yml) |
| `msys2/setup-msys2` | `@v2` | [`ci.yml`](../../.github/workflows/ci.yml), [`release.yml`](../../.github/workflows/release.yml) |
| `codecov/codecov-action` | `@v4` | [`ci.yml`](../../.github/workflows/ci.yml) |
| `actions/upload-artifact`, `actions/download-artifact` | `@v4` | [`release.yml`](../../.github/workflows/release.yml) and others |
| `anchore/sbom-action` | `@v0` | [`release.yml`](../../.github/workflows/release.yml) |
| `sigstore/cosign-installer` | `@v3` | [`release.yml`](../../.github/workflows/release.yml) |
| `softprops/action-gh-release` | `@v2` | [`release.yml`](../../.github/workflows/release.yml) and the extension, book and video workflows |
| `github/codeql-action` | `@v3` | [`codeql.yml`](../../.github/workflows/codeql.yml), [`scorecard.yml`](../../.github/workflows/scorecard.yml) |
| `ossf/scorecard-action` | `@v2.4.3` | [`scorecard.yml`](../../.github/workflows/scorecard.yml) |
| `actions/setup-node` | `@v4` | extension release workflows |
| Cross compilers `gcc-aarch64-linux-gnu`, `gcc-arm-linux-gnueabihf`, `qemu-user-static`, `minisign` | Ubuntu apt, not pinned | [`release.yml`](../../.github/workflows/release.yml) |
| Runners | `ubuntu-22.04`, `macos-latest`, `windows-2022` (CI); `ubuntu-latest`, `macos-14`, `windows-latest` (release) | [`ci.yml`](../../.github/workflows/ci.yml), [`release.yml`](../../.github/workflows/release.yml) |

### Test data

| Dependency | Version | Where pinned |
| --- | --- | --- |
| Test GGUF models | One SHA-256 per entry in the script's `NAME\|URL\|SHA256\|DEST_FILENAME` table | [`tools/fetch_test_models.sh`](../../tools/fetch_test_models.sh); sources listed in [`tests/data/README.md`](../../tests/data/README.md) |
| Fuzz seeds | Committed bytes | [`tests/fuzz/corpus/`](../../tests/fuzz/corpus/), [`tests/fuzz/corpus_gguf/`](../../tests/fuzz/corpus_gguf/) |
| Benchmark baseline | Committed JSON for x86_64 only | [`docs/benchmarks/baseline-x86_64.json`](../benchmarks/baseline-x86_64.json) |

### Vendored components

None. `git ls-tree -r --name-only c78e856` shows no `third_party/`, `vendor/`, `external/` or submodule entry, no lock file and no `node_modules/`. The engine's SHA-256 and FP16 code is the repository's own ([`src/util/`](../../src/util/)).

## Organisation repositories consumed and consuming

| Repository | Direction | What | Evidence |
| --- | --- | --- | --- |
| embeddedos-org/.github | Consumed (CI) | Reusable `linked-issue-policy.yml` pinned to commit `9c70a2440f2cfca5551523fc0a18d7e77bf31ab3`; reusable `reusable-server-json.yml` referenced at `@master` | [`linked-issue.yml`](../../.github/workflows/linked-issue.yml), [`server-json.yml`](../../.github/workflows/server-json.yml) |
| eAI | None in code today; planned EC11 provider of the model/task contract | eAI's design note names eosllm as the first inference-service implementation (eAI `docs/track1/runtime-api.md` at `f90c374`) | [`README.md`](../../README.md): no dependency either way today |
| eos | None in code | Planned EC11 consumer (contract index) | A search for eos, HAL or eAI includes under `src/`, `include/` and `tools/` finds none (see [README.md](README.md#role-in-the-ecosystem)) |
| ebuild | None in code | Stage 4 says native builds are dispatched through ebuild adapters; this repository's design note names `ebuild quantize` as the producer of the model registry ([`docs/track1/orchestrator.md`](../track1/orchestrator.md)) | No ebuild file or reference in [`Makefile`](../../Makefile) or the workflows |
| embeddedos-stack | None | EC07 consumer of component manifests | No component manifest here |

## Dependency diagram

Current state; dashed edges are planned by the organisation design.

```mermaid
graph LR
  LIB["libeosllm.a"] --> LIBC["libc and libm"]
  LIB --> INTR["ISA intrinsics headers"]
  TOOLS["eosllm-cli, -server, -bench, -convert"] --> LIB
  SRV["eosllm-server"] -->|"Windows only"| WS["ws2_32"]
  PYC["eosllm-convert (Python)"] --> TORCH["torch, numpy, gguf, safetensors"]
  PYQ["eosllm-quant-lab"] --> TORCH
  VSX["vscode-extension"] -->|"spawns"| CLIB["eosllm-cli binary"]
  BRX["browser-extension"] --> VITE["vite, crxjs, web-ext"]
  CI["ci.yml"] --> GHA["actions/checkout, setup-python, msys2, codecov"]
  RELW["release.yml"] --> SIGN["cosign, minisign, sbom-action"]
  PR["linked-issue.yml"] --> ORG[".github reusable workflows"]
  EAI["eAI (EC11)"] -.->|"planned adapter, EI20"| LIB
  EB["ebuild (EP4 adapter)"] -.->|"planned dispatch"| TOOLS
  STACK["embeddedos-stack (EC07)"] -.->|"planned component manifest"| RELW
```

## Licence notes

- The repository is MIT licensed: [`LICENSE`](../../LICENSE) ("Copyright (c) 2024-2026 EmbeddedOS (EoS) Research Foundation") and [`NOTICE`](../../NOTICE). [`CITATION.cff`](../../CITATION.cff) says `license: MIT`. The VS Code extension carries its own MIT [`LICENSE`](../../vscode-extension/LICENSE).
- [`docs/manifest.json`](../manifest.json) declares `"license": "Apache-2.0"` for an organisation-wide build-chain manifest; this conflicts with the repository licence (gap below).
- Model weights are not in the repository. [`tests/data/README.md`](../../tests/data/README.md) calls them "license-encumbered" and marks one source as gated. Rights for any model used in a product are an EC11 field ("rights") and are not recorded here.
- Licences of the Python and npm development dependencies are not recorded in this repository. The release workflow produces SBOM files; their content was not inspected for this document (not verified).

## Current state

The engine depends only on a C99 toolchain, libc and libm. Version ranges and unpinned tool versions are used for the Python tools, the npm clients, CI test packages and apt packages; no lock file exists for any of them. Several version sources disagree (gap below). No organisation repository is a build or link dependency; the only organisation dependency is the `.github` reusable workflows.

## Target state (v10.2.1)

- **EC07 component release.** eLLM publishes a component manifest with artefact bytes, API/ABI range, dependency and licence data, supported operations and evidence, from a single version source (contract index row EC07).
- **Pinned by default.** Build inputs are pinned and reproducible; a binary built from an unpinned or vendored copy is not a release input (end-to-end flow stage 4 "Do not" row; ADR-205).
- **Native build through ebuild.** eLLM keeps its Makefile as the native project file, and ebuild dispatches it through a versioned adapter; native users can reproduce every step outside ebuild (end-to-end flow stage 4 purpose; ADR-201; EB:B05 adapter SDK).
- **EC11 dependency direction.** eLLM depends on the eAI model/task contract, not the reverse; whether eAI's llama.cpp backend stays as a fallback is recorded in the EI20 adapter record.

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| No single version source | Header `0.1.0` ([`include/eosllm/eosllm.h`](../../include/eosllm/eosllm.h)); [`server.json`](../../server.json) `0.1.0`; [`CITATION.cff`](../../CITATION.cff) `3.0.0`; [`vscode-extension/package.json`](../../vscode-extension/package.json), [`browser-extension/package.json`](../../browser-extension/package.json) and both `pyproject.toml` files `3.0.1`; tags `v0.2.0` to `v3.0.1` (`git tag`); latest GitHub release `v1.9.0`. [`release.yml`](../../.github/workflows/release.yml) takes the version from the tag name | EC07 ("single version source"); ADR-208 decision 6 | [eLLM#67](https://github.com/embeddedos-org/eLLM/issues/67); EI35 |
| No EC07 component manifest | No `components.embeddedos.org/v1` manifest in the repository; release output is archives, checksums, SBOMs and signatures only ([`release.yml`](../../.github/workflows/release.yml)) | EC07; end-to-end flow stage 4 outputs ("a component manifest skeleton (EC07)") | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| Tool and client dependencies are not locked | Version ranges with no lock file in [`browser-extension/package.json`](../../browser-extension/package.json), [`vscode-extension/package.json`](../../vscode-extension/package.json), [`tools/eosllm-convert/pyproject.toml`](../../tools/eosllm-convert/pyproject.toml), [`tools/eosllm-quant-lab/pyproject.toml`](../../tools/eosllm-quant-lab/pyproject.toml); unpinned `pip install` in [`ci.yml`](../../.github/workflows/ci.yml) | ADR-205; end-to-end flow stage 4 "Do not" row | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
| Licence statement in `docs/manifest.json` conflicts with `LICENSE` | [`docs/manifest.json`](../manifest.json) `"license": "Apache-2.0"`; [`LICENSE`](../../LICENSE) is MIT | ADR-208 decision 6 (claims follow evidence); EC07 licence field | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
