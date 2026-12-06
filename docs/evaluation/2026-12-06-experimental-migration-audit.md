# Experimental branch migration audit

Audit date: 2026-12-06. This report compares the local experimental snapshots with the verified upstream mainline commits available on this date. It is an inventory and work partition, not a claim that every feature in either branch has been exhaustively reviewed.

## Mainline baseline

- Render Core master: `5d948d2d70c331ccf372c5430d0ddfa66baf867e`, release v0.14.0.
- JellyFrame Runtime master: `fd34ba8744e2adef56891b47b27dba40dd78e2b5`, ABI11 and Core 0.14.0 lock.
- Core PR #116 introduced bounded ordinary block-flow CSS counters. PR #128 added a frozen Edge 158 counter oracle and retained-tree mutation coverage. Both are merged. PR and post-merge CI passed for #128, and a fresh local Release CTest passed 43/43 on the same source.
- Runtime PRs #163 and #164 updated the Core 0.14.0 lock and WS147 dirty-region contextual text presentation. Both merged with 26/26 checks.
- Both repositories had zero open PRs after #128 merged. The experimental branches below are local snapshots and are not remote migration branches.

## Experimental snapshots

| Repository | Experimental branch | Snapshot | Difference from current master | Worktree state |
| --- | --- | --- | --- | --- |
| Render Core | `experiment/web-feature-expansion` | `e3415ca4bcbaf8ee72f783455d902765b9cbab28` | 804 branch-only and 274 master-only commits at the audit baseline | 5,037 changed or untracked paths; 18 tracked dirty files include Core Text, image-dimension, layer-tree, background-repeat and migration documentation changes |
| JellyFrame Runtime | `experiment/fractional-frame-v5` | `269b721ddc0d87cbfaee5c683eea8c0e0c0fd543` | 74 branch-only and 393 master-only commits at the audit baseline | 84 changed or untracked paths across frame codecs, worker, fonts, tools, provider and port configuration |

The Runtime experiment checkout still describes Core 0.6.2 / ABI9. Current Runtime master locks Core 0.14.0 / ABI11. A direct branch merge would restore stale package identities and overwrite substantial mainline evolution.

## Feature partition and readiness

| Workstream | Current mainline coverage | Experimental delta | Required qualification |
| --- | --- | --- | --- |
| CSS counters | Bounded block-flow named counters and `counter(list-num)` paths are integrated. | No pending counter implementation slice identified by this audit. | Counter PR #128 closed the identified parity and retained-tree gates. Broader list-item marker semantics remain a separate work package. |
| Contextual Flex text | A bounded row/nowrap contextual Flex slice and the Runtime worker route are integrated. | The experiment contains broader Core-owned text, anonymous Flex/Grid text, and wider ownership/cluster behavior. | Port only one owner topology at a time. Require source-membership proof, mutation/reorder/removal tests, generated-text ownership, retained paint, full/cropped/off Core profiles, and installed Runtime consumers. |
| Core-owned text and fonts | Mainline has bounded contextual and shared-inline routes. | The branch contains broader paragraph planning for whitespace, atomics, images, controls, tables/Grid/Flex and native resources. | Extract by dependency-ordered capability. Validate owner lifetime, fallback refusal, resource limits and package identity before enabling consumers. |
| HTML image-dimension provenance | Mainline includes HTML width/height ratio sizing through #91/#92. | The branch adds a Core Text admission helper that compares the computed ratio with HTML attributes. | The current equality test cannot prove the ratio originated from HTML. Add an authored `aspect-ratio:auto <same-ratio>` case and explicit/auto width-height combinations before using the helper as a provenance gate. |
| Core Text layer admission | Mainline exposes strict layer-budget results and a non-strict legacy fallback. | The experiment adds Core Text-specific failure on layer/command exhaustion and diagnostics. | The experiment's Core Text builder path is absent from current mainline, so this is not a small direct cherry-pick. First identify current Runtime consumers of `build_strict`, then add a bounded mainline test for the desired admission contract. |
| Background repeat | Mainline has the production repeat implementation. | The experiment adds a transparent-border/gradient tile pixel regression case. | Compare the case with current mainline and freeze its expected pixels before adding it to the matching integration test. |
| Canonical Runtime frame transport | Current mainline provides v9-v13 frame paths, immutable resource ownership and ABI11 package consumers. | The branch carries older v8/v9 codec, worker, provider and canonical-renderer changes plus fractional clips. | Review semantic differences field-by-field. Keep v1-v13 byte compatibility and exact package/profile checks. Do not transplant the experiment lock. |
| App font resources and desktop tooling | Current mainline has canonical JFFONT2 catalog and packaging support. | The branch adds licensed sample fonts, warning/report updates, refusal fixtures and offline Core bootstrap tooling. | Run packaging and refusal suites against the exact Core 0.14.0 ABI11 installed package in full/cropped/off profiles. Verify licenses, resource budgets, clean bootstrap and provider identity. |
| ESP32 provider/port updates | Current mainline has production WS147 ABI11 provider and dirty-region presentation changes. | The branch modifies the provider packager, UI/worker integration, sample assets and Core Text target defaults. | Build from a clean E: workspace with the pinned IDF 5.3.1 toolchain. Record source hashes, Core/Runtime versions, sdkconfig, partition map, BIN/ELF identity, static memory and the device acceptance for the exact image. |

## Parallel work packages

The following assignments have disjoint ownership and can proceed in separate clean E: worktrees.

1. **Core anonymous Flex/Grid text.** Map the experiment's source-to-wrapper proof onto the current contextual/shared-inline owner model. Start with one row or Grid topology and add mutation, reordering, removal, style mismatch and refusal cases. Keep Flex and Grid as separate decisions unless the same proof applies.
2. **HTML ratio and Core Text admission.** Review the provenance helper against the current computed-style representation. First add regression fixtures for matching authored CSS ratios and explicit/automatic axis overrides. Implement only if the true source contract can be represented without ambiguous numeric inference.
3. **Layer-budget contract.** Trace current `build_strict` callers, including Runtime strict v10/v12 routes. Identify where ordinary `build()` can still publish a degraded clip/stacking result. Add a current-mainline regression for that exact entry point before changing fallback semantics.
4. **Runtime font/tooling slice.** Compare the JFFONT2 sample and offline-bootstrap changes with Runtime master. Port packaging/docs/tests as a separate PR from protocol work, then qualify against installed Core 0.14.0 ABI11 full/cropped/off packages.
5. **Runtime codec delta.** Compare each dirty v8/v9 wire field with current v9-v13 code. Carry only behavior not already present in mainline and preserve frozen legacy bytes in dedicated compatibility tests.
6. **Product and target gates.** Keep WS169 physical acceptance, Context1 resource/timing admission, worker-rebind retry regression, and distinct-key signer rotation separate from source portability. Record hardware and signer prerequisites with each gate.

## Integration order and evidence gates

For each code slice, start from current master, capture exact changed paths, add focused regression tests, run the matching Core full/cropped/off configuration, run installed Runtime full/cropped/off consumers if a public package contract is involved, and open a PR. Merge only after PR CI and post-merge CI pass. Produce a release/package lock update only after the exact Core source/archive/profile identities are recorded. Target builds and physical acceptance follow the reviewed package and must identify the exact BIN/ELF and configuration.

The historical experiment branch's passing logs establish only their recorded source revisions and profiles. They do not qualify current Core 0.14.0 / Runtime ABI11 source trees. Broad worktree commits, generated artifacts, and historical browser/device evidence must be mapped to a bounded source slice before they can be counted as migration progress.

## Integration follow-up (2026-12-06)

Since the initial audit, Core PR #129 merged this inventory as
`ad271ad385042e5af0b1bc13ed83dafa087946bc`, and PR #130 merged the
transparent-border repeated-gradient pixel/geometry regression as
`1684c1e2b959ee80cc05c3c071eeb191b9aa0981`. Both PRs passed 7/7 checks and
their post-merge Core CI runs passed. The repeated-gradient test is test-only.
It verifies the nine default-size tiles anchored at the padding-box origin,
and checks non-white horizontal and vertical phase samples through transparent
borders.

The next code migration remains the bounded Core-owned text path, starting
from the current shared-inline/contextual owner model. The experiment's
CoreText layer-tree implementation is not a patch that can be copied directly
to v0.14.0. Its layer-limit failure rules rely on an older prepared-text
snapshot and ordinary builder path. A read-only review also found that its
CoreText child-layer limit is fail-closed while the root scroll-content
boundary can still warn and return a degraded tree. If this architecture is
revisited, first establish a current-mainline contract and a root-boundary
regression. Do not migrate the old implementation to resolve that old-path
inconsistency.

The dirty HTML-ratio matcher is also not ready to port as a provenance check.
It infers an HTML source from a numeric ratio match plus `aspect_ratio_auto`.
An authored CSS `aspect-ratio: auto` with the same numeric ratio is
indistinguishable. Add or design an explicit provenance representation before
claiming source-specific admission.

