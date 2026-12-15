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
| [SYSTEM-OVERVIEW.md](SYSTEM-OVERVIEW.md) | Purpose, scope, context diagram, build targets |
| [COMPONENT-DESIGN.md](COMPONENT-DESIGN.md) | Modules under `src/`, public headers, registries, tools, extension points |
| [DATA-FLOW.md](DATA-FLOW.md) | Model files, prompts, tokens, capability JSON, release artefacts, provenance |
| [DEPENDENCY-GRAPH.md](DEPENDENCY-GRAPH.md) | Toolchain, libc-only runtime, CI actions, extension and Python tool dependencies, licences |
| [EXECUTION-FLOW.md](EXECUTION-FLOW.md) | Entry points, generation sequences, CI and release flow, end-to-end stages 4 and 10 |
| [ERROR-HANDLING.md](ERROR-HANDLING.md) | `eos_status_t`, last-error string, CLI exit codes, server events, pass and fail semantics |
| [SECURITY-ARCHITECTURE.md](SECURITY-ARCHITECTURE.md) | Assets, trust boundaries, controls present and required |

```mermaid
flowchart LR
  R["README.md (this file)"] --> SO["SYSTEM-OVERVIEW"]
  SO --> CD["COMPONENT-DESIGN"]
  CD --> DF["DATA-FLOW"]
  CD --> DG["DEPENDENCY-GRAPH"]
  CD --> EF["EXECUTION-FLOW"]
  EF --> EH["ERROR-HANDLING"]
  SO --> SA["SECURITY-ARCHITECTURE"]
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
| EC10 Observation, request and result | Not listed for eLLM; the organisation runtime diagram shows inference output entering `eos-eventd` as a typed observation | No EC10 output exists |
| `.eosm` v1 model file (repository-local) | Producer and consumer | [`docs/file_format.md`](../file_format.md), [`src/format/eosm/`](../../src/format/eosm/); no EC row covers it |
| `eosllm-server` HTTP/SSE routes and `--stream-jsonl` (repository-local) | Producer | [`docs/server.md`](../server.md), [`docs/cli.md`](../cli.md); no EC row covers them |

## Backlog items owned

| Item | Title | eLLM's share | GitHub issue |
| --- | --- | --- | --- |
| EI20 | eAI model admission and decomposition (P0, G3, G5) | Co-owner (owner role "eAI + eLLM maintainers"): implement the EC11 eLLM adapter; receive the LLM catalogue and runtime that move out of eAI; the adapter record states whether the llama.cpp backend in eAI stays as a fallback | [embeddedos-org/eAI#199](https://github.com/embeddedos-org/eAI/issues/199) |

Related open issues in this repository: [#63](https://github.com/embeddedos-org/eLLM/issues/63) (move CI onto the allowlisted workflow files and the approval gate) and the phase trackers [#59](https://github.com/embeddedos-org/eLLM/issues/59), [#60](https://github.com/embeddedos-org/eLLM/issues/60), [#61](https://github.com/embeddedos-org/eLLM/issues/61) and [#62](https://github.com/embeddedos-org/eLLM/issues/62).

## Repository-local ADRs

None. The repository has no `docs/adr/` or `decisions/` directory at `c78e856`. Design intent is recorded in reference documents: [`docs/architecture.md`](../architecture.md) (module map, build flags, phase roadmap), [`docs/abi.md`](../abi.md), [`docs/file_format.md`](../file_format.md), [`docs/threat_model.md`](../threat_model.md) and the design notes in [`docs/track1/`](../track1/), which the README labels "design and spec status, not implemented features". [`README.md`](../../README.md) states that renaming the library, header, symbols or tools "needs its own decision record".

## Organisation design

- Package: [embeddedos-org/.github docs/ecosystem](https://github.com/embeddedos-org/.github/tree/master/docs/ecosystem)
- End-to-end flow: [end-to-end-flow.md](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/end-to-end-flow.md)
- Adoption issue: [embeddedos-org/eLLM#65](https://github.com/embeddedos-org/eLLM/issues/65)
- Backlog issues: [EI20, embeddedos-org/eAI#199](https://github.com/embeddedos-org/eAI/issues/199)
- Contract index: [contracts/contract-index.csv](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/contracts/contract-index.csv)
- Glossary: [glossary.md](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/glossary.md)

These links resolve once embeddedos-org/.github pull request 44 merges; until then the package is on branch `docs/ecosystem-v10-2-1`.

## How to keep the set current

1. When a pull request changes a public header in `include/eosllm/`, a registry in `src/*/register_all.c`, a tool's command line, a server route or a workflow file, update the matching file here in the same pull request.
2. Re-check every cited path with `ls` or `rg` and update "Last verified against" to the new commit.
3. Keep current state and target state apart. Do not move an item from target to current without a path that proves it.
4. When a gap is closed, remove its row and cite the closing commit or issue in the pull request.
5. Run `npx -y markdownlint-cli2 "docs/architecture/*.md"` with the organisation `.markdownlint.json` before review.

## Gap tracking

The gaps in this set that no existing backlog item covered are tracked in [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) (one checklist; P1 gaps have their own linked issues). Organisation-level gaps found in the same pass became backlog items EI27 to EI35 in the [ecosystem backlog](https://github.com/embeddedos-org/.github/blob/master/docs/ecosystem/backlog/ecosystem-backlog.yaml).

## Gaps

| Gap | Evidence | Design reference | Tracked by |
| --- | --- | --- | --- |
| No CODEOWNERS file | `ls .github/CODEOWNERS CODEOWNERS docs/CODEOWNERS` finds none at `c78e856`; the adoption map says "add CODEOWNERS (none today)" | adoption map; OD-7 | [eLLM#65](https://github.com/embeddedos-org/eLLM/issues/65) |
| No ADR-207 reference record | No `decisions/` directory at `c78e856` | ADR-207 ratification table | [eLLM#65](https://github.com/embeddedos-org/eLLM/issues/65) |
| Two GitHub releases carry "Production" titles | `gh release list -R embeddedos-org/eLLM` shows "eosllm v1.4.0 — Production Ready" (tag `v1.4.0`) and "v1.0.0 - Production Release" (tag `v1.0.0`); the repository itself says "Experimental, early stage" | EI16 acceptance criterion on release titles; ADR-208 decision 6 | EI16 |
| Self-declared status differs from audited maturity | [`README.md`](../../README.md) says "Experimental"; the adoption map prints "Alpha" | EI16 (org maturity scale, linked evidence) | EI16 |
| `docs/architecture.md` has drifted from the code | It says `make test` runs "currently 91 checks" ([`docs/architecture.md`](../architecture.md)); `make test` on a copy of `c78e856` printed `181/181 checks passed` (aarch64 macOS host). Its roadmap points to `~/.llms/plans/...` files outside the repository. It calls eosllm "the LLM inference runtime of the eAI product family", while [`README.md`](../../README.md) says "eAI and eLLM do not depend on each other today". The status note in [`docs/file_format.md`](../file_format.md) says the reader "currently implements only the magic-byte probe", while [`src/format/eosm/eosm.c`](../../src/format/eosm/eosm.c) implements the full reader and trailer check. [`docs/release.md`](../release.md) documents a `wasm-stub` job that [`release.yml`](../../.github/workflows/release.yml) does not define. [`server.json`](../../server.json), [`SECURITY.md`](../../SECURITY.md) and [`CITATION.cff`](../../CITATION.cff) still use the `eosllm` repository URL | EI17 (architecture set as the current source); ADR-208 decision 6 | [eLLM#68](https://github.com/embeddedos-org/eLLM/issues/68) |
