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
| App font resources and desktop tooling | Current mainline has canonical JFFONT2 catalog, packaging support, and verified offline resource regeneration. | The experiment's sample-font and tooling changes are substantially covered by current mainline. No additional source port is justified by the checked files. | Font tooling and refusal regressions passed in a clean Runtime master worktree. App-font resources reproduced byte-for-byte from their checked-in character sources. Installed-profile and target-resource admission remain separate package gates. |
| ESP32 provider/port updates | Current mainline has production WS147 ABI11 provider and dirty-region presentation changes. | The branch modifies the provider packager, UI/worker integration, sample assets and Core Text target defaults. | Build from a clean E: workspace with the pinned IDF 5.3.1 toolchain. Record source hashes, Core/Runtime versions, sdkconfig, partition map, BIN/ELF identity, static memory and the device acceptance for the exact image. |

## Parallel work packages

The following assignments have disjoint ownership and can proceed in separate clean E: worktrees.

1. **Core anonymous Flex/Grid text.** Map the experiment's source-to-wrapper proof onto the current contextual/shared-inline owner model. Start with one row or Grid topology and add mutation, reordering, removal, style mismatch and refusal cases. Keep Flex and Grid as separate decisions unless the same proof applies.
2. **HTML ratio and Core Text admission.** Review the provenance helper against the current computed-style representation. First add regression fixtures for matching authored CSS ratios and explicit/automatic axis overrides. Implement only if the true source contract can be represented without ambiguous numeric inference.
3. **Layer-budget contract.** Trace current `build_strict` callers, including Runtime strict v10/v12 routes. Identify where ordinary `build()` can still publish a degraded clip/stacking result. Add a current-mainline regression for that exact entry point before changing fallback semantics.
4. **Runtime font/tooling slice.** Re-check only when the experimental snapshot changes. Current mainline already covers the inspected JFFONT2 resource and offline-bootstrap behavior. Keep installed-package and target-resource admission under the package qualification work.
5. **Runtime codec delta.** Compare each dirty v8/v9 wire field with current v9-v13 code. Carry only behavior not already present in mainline and preserve frozen legacy bytes in dedicated compatibility tests.
6. **Product and target gates.** Keep WS169 physical acceptance, Context1 resource/timing admission, worker-rebind retry regression, and distinct-key signer rotation separate from source portability. Record hardware and signer prerequisites with each gate.

## Integration order and evidence gates

For each code slice, start from current master, capture exact changed paths, add focused regression tests, run the matching Core full/cropped/off configuration, run installed Runtime full/cropped/off consumers if a public package contract is involved, and open a PR. Merge only after PR CI and post-merge CI pass. Produce a release/package lock update only after the exact Core source/archive/profile identities are recorded. Target builds and physical acceptance follow the reviewed package and must identify the exact BIN/ELF and configuration.

The historical experiment branch's passing logs establish only their recorded source revisions and profiles. They do not qualify current Core 0.14.0 / Runtime ABI11 source trees. Broad worktree commits, generated artifacts, and historical browser/device evidence must be mapped to a bounded source slice before they can be counted as migration progress.

## Runtime frame codec field audit (2026-12-07)

Compared `experiment/fractional-frame-v5` at `269b721ddc0d87cbfaee5c683eea8c0c0c0fd543`
against Runtime `origin/master` at `fd34ba8744e2adef56891b47b27dba40dd78e2b5`, then
checked the current codec implementation and its tests in the clean ABI11 qualification
worktree. The experiment's codec stops at wire v7. Current mainline retains the v1-v8
legacy codec family and adds independent canonical v9-v13 paths. This makes the old
experimental codec a compatibility/provenance reference, not a candidate implementation
to transplant.

| Experimental wire behavior | Current mainline representation | Audit result |
| --- | --- | --- |
| v5 per-command sampling rectangle, 120-byte command record | Codec source retains conditional v5-v7 support; v8 uses a 128-byte record with sampling and background-paint clip fields. | Core master 0.14.0 does not expose the experiment's `DisplayCommand::sampling_rect` field, so v5-v8 legacy sampling transport is capability-disabled for the production provider. Current typed v9+ routes use distinct wire contracts. |
| v6 44-byte group header, 152-byte paint-group records, ellipse sidecar | Conditional legacy v6-v8 group support remains. Canonical v9-v12 have their own explicit group family, while v13 uses canonical scalar commands and its own 52-byte header. | The legacy layout is not qualified by the selected ABI11 provider. Canonical v9/v10 tests exercise separate records. Do not equate the layouts. |
| v7 group frames carrying canonical JFTPv3 prepared text only | Conditional legacy v7 support remains. Current canonical v9+ carries typed commands, while v11 adds ordered JFSP shaped-text sidecars and v12 selects contextual JFSP2. | Not active with the selected package because its group, sampling and prepared-text prerequisites are absent. No port is justified from this source comparison alone. |
| Old v5-v7 feature gates and no-silent-downgrade checks | Capability checks refuse unsupported fields; v8 background-paint clip requires the optional Core fields and prepared/group prerequisites. | Refusal/gating is present. Positive legacy transport still needs a provider that exposes those fields if that compatibility target is in scope. |

The current Runtime codec test executable was run from the existing `runtime-verified`
full, cropped, and off build directories. All three passed, but they are configured with
`E:/Builds/Core-anonymous-flex-owner-20261206/package`, not the locked Core 0.14.0
release archive. Their logs explicitly report `sampling=0 groups=0 prepared-v3=0`, skip
the positive v5/v6/v7 legacy qualifications, and skip positive v8 transport. The v9 and
v10 canonical typed-route tests pass. Thus these runs verify provider-gated behavior and
canonical routes for that package, not positive v5-v8 compatibility or qualification
against the production lock.

The current Runtime source contains v5 sampling round-trip and malformed-rectangle
checks, v6 group topology/truncation checks, per-version frozen legacy command-record
layouts, v8 background-paint clip opt-in/refusal coverage, and v13 scalar namespace/group
transactional tests. Those test cases are conditional on provider capabilities. The
source inspection and test runs did not establish that v13 or positive legacy versions
were exercised with the selected Core package.

## ABI11 locked-package codec qualification (2026-12-07)

Configured Runtime at `fd34ba8744e2adef56891b47b27dba40dd78e2b5` against the locked
Core package version 0.14.0 / ABI11, source hash
`398f427102fdc9c4694025a65c07ee5430a083e72fb563449c10571e9046f480`, from the
current-mainline Core build. Built `jellyframe_script_task_runtime_tests` with MSVC
Release and ran the executable. The codec, renderer, input, service, worker, and frame
runtime test groups all passed. The log reports `sampling=0 groups=0 prepared-v3=0`,
skips positive v5-v8 compatibility cases, and passes the canonical v9/v10 typed-command
and pixel-replay cases. This is direct ABI11 package evidence; it does not establish
fractional-sampling support or exercise the experimental wire versions positively.

The earlier audit row's wording “older v8/v9 codec” was imprecise. The checked-out
experimental snapshot's codec implements v1-v7. Current mainline's v8-v13 additions
are subsequent mainline work. The old Runtime codec implementation itself has no safe
source slice to transplant. However, fractional sampling remains an open cross-repository
migration. Core experiment commits `12dbf3d1` and `ca1bc7ce` add
`fractional_image_sampling`, the sampling packet and geometry, renderer/painter
integration, and related tests, while Core master 0.14.0 has neither
`include/render_core/fractional_sampling.h` nor a `DisplayCommand::sampling_rect` field.
Runtime's experimental v5 transports the field and opaque packet. Current Runtime v9+
typed routes do not, by themselves, prove that the same fractional clipping/sampling
pixels are preserved. The production migration must either port a bounded Core
fractional-sampling contract plus its ABI11 transport representation, or record a
deliberate product-scope exclusion after a current-master behavior check. Do not count
the old v5-v8 codec as migrated just because v9+ typed frames exist.

Next evidence gate: replay the experiment's fractional image and gradient fixtures on
Core master 0.14.0 plus Runtime ABI11, compare exact pixels against browser-frozen cases,
then choose whether the needed value belongs in the canonical typed command, the
image-provider operation, or a bounded sidecar. Preserve existing v1-v13 wire bytes and
keep Core/Runtime changes in separate reviewable slices. The overall experimental
migration remains open for this and the other feature and target work packages.

The experimental evidence itself identifies unresolved parity gates that must not be
lost during porting. The Core report records a Blink mismatch when `round()` has a zero
positioning extent and residual smooth-linear-color differences. The Runtime v5
transport report records a transformed-owner-clip mismatch in the full-Core renderer
path, and its ESP-IDF v4 ordinary firmware build explicitly disabled scripted frame
acceptance. A separate experimental Developer Image run rendered/presented zero of four
frames. These are historical experiments, not failures of the current ABI11 mainline,
but they show why the migration needs fresh current-mainline pixel tests and target
admission evidence before treating the feature as ready.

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

## Anonymous contextual Flex/Grid qualification refresh (2026-12-07)

Re-ran CTest against the existing E: build matrix for Core commit
`55e5b554a5cde7768e64ea8be1496dd13fd03d47`, the clean
`codex/anonymous-flex-text-owner-20261206` worktree. Results were full 47/47,
cropped 46/46, Flex/Grid-disabled 46/46, and contextual-disabled 42/42. The
Flex/Grid-disabled profile confirms the general Core suite still passes when
the optional layout family is absent. The contextual-disabled profile confirms
the package's scalar baseline remains buildable and testable. These are local
CTest runs; upstream PR CI has not yet qualified this slice.

The isolated Core branch contains four feature/audit commits through
`aa72e14d` and four later provenance/tooling commits through `55e5b554`. The
layout feature was submitted independently from the font-resource documentation
work. PR #132, `feat: support anonymous contextual Flex and Grid text`, merged to
Core master as `e4aa74db32561ed1db87dae6d8ead3de0a96516d` after all 7 PR checks
passed. Its merged scope is the bounded one-row fixed-column Grid path and
anonymous multi-source text in nowrap Flex rows. It does not migrate the broader
experimental topologies.

Runtime full/cropped/contextual-off installed-consumer checks passed 39/39 in
each profile against the candidate package under a temporary lock. No Runtime
source or production dependency lock changed. Post-merge Core CI run
`47681344672` passed all 7 checks. The remaining Core text work is broader
Grid/Flex topology; fractional sampling remains a separate cross-repository
contract.

## Fractional sampling ABI and wire boundary (2026-12-07)

The locked Core 0.14.0 / ABI11 public `DisplayCommand` and `ImagePaintRequest`
do not expose the experimental sampling anchor or callback request. The
experimental implementation adds `DisplayCommand::sampling_rect`, an
`ImagePaintFractionalRequest`, a fractional callback on `ImagePainter`, and
public sampler types. These changes alter exported C++ public-header layouts.
The Core release policy says binary-incompatible public-header changes require
an ABI increment, so treating the experiment as a patch to ABI11 is not valid.
A candidate Core release must declare the next package/ABI identity and Runtime
must consume it through an explicit lock update after installed-package tests.

Runtime's existing v13 record does carry a 16-byte sampling rectangle and the
opaque command packet in its v8 command record. However, its capability gate
also requires the optional sampling, group and prepared-text APIs. Against the
exact ABI11 package, `jellyframe_script_task_runtime_tests` reported all three
capabilities absent. The canonical v9/v10 route passes pixel replay but does not
carry sampling geometry. Consequently the current v13 path is not an enabled
ABI11 transport for this feature.

Implementation work is split into dependent gates:

1. **Core ABI/API slice.** Port the rational sampler, image/gradient integration,
   callback preflight and resource limits to current Core master. Add public API
   and capability-profile declarations under a new ABI, then qualify full,
   cropped and disabled profiles plus installed consumers.
2. **Runtime canonical transport slice.** Design the new Core package contract
   first, then add a versioned canonical typed-frame route for sampling geometry
   and packet bytes. Keep all v1-v13 decoders and frozen-byte tests intact. Test
   rejection atomically when packets, callbacks or image ownership are missing.
3. **Pixel oracle slice.** Freeze current browser results for image fit/position,
   gradients, transparent borders, fractional clipping and transformed owner
   clips. Resolve the recorded zero-positioning-extent `round()` disagreement and
   gradient residual before accepting the sampler.
4. **Target admission slice.** After host equivalence, build the scripted WS147
   route with IDF 5.3.1, record peak memory and per-pixel timing, then perform
   device acceptance against the exact BIN/ELF. Historical experimental firmware
   results do not qualify this package.

## Fractional sampling primitive checkpoint (2026-12-07)

The local Core branch `codex/fractional-sampling-abi12-20261207` now contains
commit `85c5dd3a`, which adds the JFFS packet encoder/decoder and exact
half-open pixel bounds as a focused Core paint primitive. The arithmetic refuses
overflow atomically, and tests cover canonical packet bytes, malformed inputs,
anchor mismatch, signed packet offsets and pixel-center boundaries. Full Core
CTest passed 48/48, cropped 47/47, Flex/Grid-disabled 47/47 and
contextual-disabled 43/43. The new target passed in each profile.

This checkpoint does not yet connect the primitive to `DisplayCommand`, image
or gradient rasterization, LayerTree background repetition, Runtime serialization,
or the ABI12 package identity. The next code slice is the Core paint request and
compositor admission path, followed by integration with the existing background
geometry producer.

## ABI12 image-painter and package qualification refresh (2026-12-07)

The Core ABI12 branch is now based on current master after PR #132
(`e4aa74db`). It declares Core 0.15.0 / ABI12, adds `DisplayCommand::sampling_rect`,
and admits exact rational image sample packets to an explicitly clipped image
painter callback. Fractional gradient packets are still rejected. Missing
callbacks, invalid geometry, and callback refusal do not silently fall back to
integer sampling.

Code review found that translating a display command moved its destination but
left the independent sample anchor stationary. Command equality also omitted the
anchor. Both were corrected, with pixel-equivalence coverage for retained and
flattened clipped layers, translation overflow atomicity, and changed-anchor
equality. The public ABI12 package profile advertises
`paint.fractional-image-sampling`.

Current local evidence after those changes is full Core 48/48, cropped Core
42/42, fractional tests in both profiles, and two installed ABI12 consumer
tests. The Release `jellyframe_script_task_runtime_tests` build and run also
passed against the package source hash
`260bf072618f3b985082f8751110ed58526cb7b68979092df1b00e02fd0aaebe`.
Runtime v13 currently reports sampling transport available while
groups and prepared-text v3 are unavailable, so v13 remains gated off. Runtime
must add a canonical version that carries the packet and independent anchor,
then pass frozen-byte, pixel replay, image-ownership, missing-callback, and
atomic-refusal cases.

The Runtime worktree now has an opt-in canonical v14 slice in draft PR #165,
commits `e4a4125b` and `e938c703`. Its image command
uses the existing 128-byte command record with a new independent sampling
rectangle in previously reserved image bytes; v1-v13 encoders and decoders are
unchanged. Packet/anchor validation is fail-closed. A v14 codec replay test
checks the packet and anchor round trip, provider identity, malformed packet and
anchor rejection, plus a fractional paint through the Runtime image-provider
adapter and grouped Core renderer. The Release script-task runtime suite passes
against ABI12 after this addition. GitHub PR CI is running. The format is still
opt-in and no package or installed-app default selects v14. The browser/device
parity gates remain open.

## Fractional image sampler implementation (2026-12-07)

Core now exports `fractional_image_sampling.h` with a preflighted exact
rational plan, nearest and bilinear sampling, object-fit/object-position
resolution, and premultiplied-alpha filtering. The planner validates source
dimensions, target storage, canonical fractions, enum values and arithmetic
over the complete destination before publishing a plan. Cropping only narrows
the write/sample clip, preserving the source phase.

Validation was expanded to cover all five object-fit values, off-range object
positions, nearest sampling against an independent rational formula, crop phase,
transparent-color filtering and atomic invalid-input refusal. The full Core suite
passed 48/48 and the cropped suite 42/42. The focused sampling test then passed
again in both profiles after checked arithmetic was added to public axis sampling.
Fresh full and cropped installed-package consumers each passed 2/2 against their
respective source manifests. Runtime's Release script-task suite also passed
against Core ABI12 package source hash
`47b4165397fe38b88bf28acaad34d731a25e7011a6f4a6c6e0feb77600529bbc`; its
capability report remains `sampling=1 groups=0 prepared-v3=0`.

At this sampler checkpoint, background tile generation and Runtime transport
were still outstanding. Their subsequent progress is tracked below.

## Fractional LayerTree background-image integration (2026-12-07)

Core ABI12 now includes an opt-in rational background-image repeat planner and
LayerTree bridge. It uses rational repeat/space/round intervals, emits each
tile's integer sampling anchor and owned JFFS packet, and enforces bounded
tile/command output atomically. When the rational result equals the existing
integer tile plan, the existing integer command path remains in use.

The dedicated repeat, image-geometry and LayerTree integration tests passed.
The full Core profile passed 51/51, the cropped profile passed 45/45 and the
contextual-text-disabled profile passed 46/46. Full and cropped installed ABI12
consumers each passed 2/2. Runtime v14 script-task tests passed against the
updated Core package source hash recorded in the local qualification lock.
LayerTree replay now has a pixel-level regression that checks the fractional
repeat phase and confirms a subpixel-only edge tile produces no raster writes.

Fractional gradients remain refused. WS147 target qualification remains open.
Runtime PR #165 CI found a separate visual-editor test assertion that expected
`flex-end`, while Chromium returned equivalent logical `flow-end`. The test now
accepts either computed serialization. The Runtime test-only correction is
commit `9d2b0e27` and its updated CI run passed.

### Chrome pixel comparison (2026-12-07)

An independent 96×64 CSS/PNG fixture was served over loopback HTTP and captured
with Chrome 158 at device scale factor 1. The installed Core oracle used package
source hash `2af04b32158fc0bc87a12e4f2c8fba52d861f92328993a091a8b27e8834e01b0`.
The fixture sets `image-rendering: pixelated` on both sides and uses a native-size
two-color PNG. Core configured the matching `ImageRendering::Pixelated` mode.

`no-repeat` and `repeat-x` at 33% and 12% position matched all 6,144 RGB pixels
in each case. The repeat tests exercised 1, 4, 1 and 5 fractional image commands,
respectively.

The first valid-dimension run exposed a LayerTree issue in `space`: integer-origin
tiles were emitted with the entire background rectangle as their destination,
so the ordinary image painter repeated over the full box. LayerTree now keeps
those integral tiles on their integer destination path and reserves the full
background sampling rectangle for tiles carrying a fractional packet. A new
regression checks an integer / half-pixel / integer sequence. The corrected
`space` comparison differs at 20 pixels, on two tile-edge columns. `round`
differs at 45 pixels across seven tile-boundary columns. Those two modes remain
outside the pixel-parity gate pending more sampling and edge-coverage analysis.
The `space` regression also replays the mixed commands through SoftwareCompositor
and checks every pixel in the 25×8 frame against an independent expected image.
That focused test passes in full, cropped, and contextual-text-disabled builds.
Local Core commit `ef2aa556` adds the pixel replay. Direct Git HTTPS pushes
timed out. The exact blob and tree were published through the GitHub REST Git
database and the branch now points to `96ce42f47c3dc57c4ca625425aa5202d5643575a`.
It has the same parent, source tree and changed file blob as local commit
`ef2aa556`. GitHub normalized the commit timezone fields, so its commit ID
differs from the local ID. PR #133 CI passed all seven jobs on that pushed tree,
and its PR description now records the independent per-pixel replay coverage.
Raw captures, fixture sources and the comparison report are in
`E:/Temp/fractional-sampling-browser-20261207/chrome158-10/`.

After the LayerTree fix, Core full/cropped CTest suites passed 51/51 and 45/45.
Full and cropped installed ABI12 consumers each passed 2/2 against the updated
source manifest. Runtime's Release script-task suite passed 1/1 against the same
installed package and updated qualification lock.

This is a limited Chrome result for the stated native-size pixelated PNG cases.
Auto/bilinear image rendering, gradients, rounded clips, and WS147 remain
unqualified.

### Fractional `space` cross-engine check (2026-12-07)

Replayed the exact `space.html` / `space.css` fixture in Firefox 161.0.1 via a
loopback HTTP server. At device scale factor 1, the browser/Core comparison has
30 differing pixels at x columns 34, 44 and 54. Chrome 158 on the same 73px
fixture has 20 differing pixels at x=28 and x=54. Chrome adds blended boundary
columns, while Firefox places the middle segment's hard boundaries one pixel
later than Core. Captures are in
`E:/Temp/fractional-sampling-browser-20261207/chrome158-10/`.

`image-rendering:auto` increases Chrome's difference to 120 pixels over filter
transition columns. Firefox remains at 30 differences on the same three
boundaries. The Core center row also shows a filtered transition pixel at
x=44. The auto-filter comparison data are in
`E:/Temp/fractional-sampling-browser-20261207/chrome158-10/space-auto-*`.

Added 72px and 74px positioning-area controls around the 73px fixture. With a
20px natural image, the 72px and 74px areas produce integer gaps of 6px and 7px.
Both browsers match Core at every pixel for pixelated and auto rendering at
these integer-gap widths. Only the 73px half-pixel-gap case differs. The exact
per-engine results are in
`E:/Temp/fractional-sampling-browser-20261207/space-edge-tie-controls/comparison.json`.

This control set narrows the incompatibility to fractional placement or pixel
coverage at half-pixel repeat intervals. It shows that integral `space` tiling
is pixel-exact across Chrome and Firefox in this fixture. It does not choose a
normative engine's tie behavior for fractional boundaries, so no sampler change
is accepted from these cases alone. The next browser gate separates fractional
boundary coverage from filtered sampling and exercises both across engines.

### `round` integral-size controls (2026-12-07)

Added 60px and 80px painting widths, which cause `round` to use three or four
20px tiles respectively. With `image-rendering:pixelated`, both widths match
Core exactly in Chrome 158 and Firefox 161. The 73px width instead produces
18.25px tiles and differs at 45 Chrome pixels and 109 Firefox pixels. This
shows the pixelated `round` mismatch is tied to fractionally resized tiles in
this fixture, not the integral-sized `round` command path. Auto-filtering still
differs at integral sizes (60/30 Chrome/Firefox pixels at 60px, 80/40 at 80px),
which is a separate image filter behavior. Captures and per-engine results are
under `E:/Temp/fractional-sampling-browser-20261207/round-integer-tile-controls/`.

### Round resampling and zero-area positioning (2026-12-07)

Additional round controls at 0%, 25%, 33%, 50% and 75% position show that the
remaining pixelated differences shift with the tile phase. On the Core candidate,
Chrome 158 differs by 9, 27, 45, 54 and 96 pixels. Firefox 161 differs by 73, 91,
109, 82 and 91 pixels. Chrome and Firefox also disagree directly at 82, 82, 82,
118 and 151 pixels. The fixture uses the same 20×10 PNG, 73×48 painting area and
18.25×9.125 rounded tile dimensions. Auto-filtered output diverges more, and
Chrome/Firefox differ from each other by 91–217 pixels across the same positions.
This isolates a browser image-resampling and edge-coverage compatibility area
rather than a Core-only geometry error. No sampler change is accepted from these
controls. Raw captures are under
`E:/Temp/fractional-sampling-browser-20261207/chrome158-round-rendering/`,
`.../chrome158-round-phase/`, and `.../firefox161-round-phase/`.

A CSS case with a zero-width content-box positioning area and a visible border-box
painting area reproduces the historical zero-round divergence. LayerTree emits
no image commands and Firefox 161 shows no image. Chrome 158 instead paints a
natural-size repeated image across the painting area. The CSS Backgrounds text
describes fitting round tiles to the positioning area and repeating the pattern
when the painting area is larger, but does not specify the zero-width sizing
result precisely. The current Empty behavior therefore remains explicit and
unqualified against Blink. The direct Core command evidence and browser captures
are under `E:/Temp/fractional-sampling-browser-20261207/chrome158-zero-round/`.

The round oracle feeds a manually constructed Core `LayoutBox` with the CSS
resolved dimensions and style, then compares its LayerTree/compositor output to
browser HTML/CSS. It does not exercise Core's HTML/CSS parser or layout resolver
for this matrix. The positioning and painting dimensions are explicit and equal
across the controls. The remaining comparisons therefore concern layer planning
and image sampling, not parser admission.

In the zero-width case the Core oracle sets a 72px border box, 36px left/right
borders, content-box image origin, and border-box clip. The resulting positioning
width is zero while the painting width remains 72px. Core emits zero image
commands. Firefox 161's screenshot shows only the background color. Chrome 158
shows the natural-size repeated image. This confirms the old browser discrepancy
with current engines, with the current empty plan agreeing with Gecko. The
comparison remains a documented compatibility boundary pending a CSSWG
interpretation, rather than a cross-engine parity pass.

A temporary consumer-only phase probe also changed Core's rounded background
position to use the pre-round intrinsic tile dimensions. Against Blink, this
reduced differing pixels from 27/45/54/96 to 9/36/18/21 at 25/33/50/75%;
0% stayed at 9. Against Gecko, the same probe changed 91/109/82/91 to
91/118/136/172. No production position change is made from a Blink-only gain.
The evidence shows engine-specific round phase and sampling behavior that needs
spec review before changing the shared CSS geometry rule.

### Fractional gradient scope (2026-12-07)

Core's gradient geometry maps auto, cover, contain and 100% 100% to the
positioning area's dimensions because gradients have no intrinsic size. The CSS
parser currently admits those background-size values and rejects explicit
length/percentage axes. Consequently, supported gradient input has integer
positioning extents and no smaller explicitly sized repeat tile from which to
derive a fractional gradient sample. Packet-bearing gradient commands are
refused by the software rasterizer, but the normal CSS path cannot produce one
in this admission slice. Extend gradient sampling after explicit gradient
background-size support is in scope, with a separate feature profile and
Runtime transport qualification.

### Runtime v14 mixed-tile consumer (2026-12-07)

The Runtime v14 canonical-frame test now round-trips an ordinary integer image
command, a fractional image command with an owned JFFS packet, and another
ordinary integer image command in one frame. The test also renders the decoded
frame through the configured image provider and verifies the packet/anchor
refusal offsets after the added command. The local Release
`jellyframe_script_task_runtime_tests` target passed 1/1 against Core ABI12
package source hash `2af04b32158fc0bc87a12e4f2c8fba52d861f92328993a091a8b27e8834e01b0`.
Runtime PR #165 head `00d9d48def417286e6540c7501b4ad4d58691bc9` has the new test
commit and all CI jobs passed. The PR remains draft pending the dependent Core
and pixel-parity gates.

## Runtime font-tooling migration recheck (2026-12-07)

The current Runtime master worktree was checked against the experimental
font/tooling delta. The three checked-in app JFFONT2 resources each regenerate
byte-for-byte from their adjacent `.source/*.characters.txt` input using the
current Core `prepare_font_resource.py` tool. Their resource sizes are 448,
295 and 1,160 bytes. The generated bytes matched the committed resources. The
current generator reported FontTools 4.68.0 while the earlier report recorded
4.60.1; this version difference did not change these outputs.

The clean Runtime worktree passed `render_core_bootstrap_tests.py` 7/7,
`ws147_device_provider_release_tests.py` 8/8,
`package_preflight_tests.py` with 104 cases and one skip,
`device_image_manifest_tests.py` 6/6, and the provider contract, client and
release CTest group 3/3. This verifies the inspected desktop/bootstrap,
packaging, refusal and device-manifest behavior in current mainline. It does
not qualify a newly built signed target package or physical device image.

The experimental `regenerate_font_policy.py` output path and font specifications
do not match the current resource layout. They are not a safe transplant
candidate. The migration audit therefore closes the identified source-port
delta for this slice, while retaining installed-profile and physical-target
resource limits as independent qualification gates.

## ABI12 fractional-frame layer-budget admission (2026-12-07)

Tracing the Core strict layer-build contract through the current Runtime Worker
found that strict admission was selected only for canonical frame v10. The new
fractional-image v14 Worker path therefore used Core's compatibility build,
which may truncate an over-budget layer tree and still allow publication.
Runtime also omitted v14 from the predicate selecting immutable owned text and
image resources. Both paths were corrected in Runtime PR #165. Scalar v10, v13
and v14 routes now use strict layer admission, and v14 uses the owned resource
snapshot path. The condition names these versions explicitly so later formats
do not inherit the policy through numeric ordering.

A Worker regression runs the complete budget refusal and recovery lifecycle on
v10 and v14. It checks that an over-budget initial layout is rejected, the
first in-budget frame is accepted, a later over-budget mutation publishes no
partial replacement, the previously accepted frame remains replayable, and a
repaired document resumes input only after its replacement frame is accepted.
Temporarily restoring v10-only strict selection makes the v14 regression fail
at the over-budget initial layout. With the fix, both v10 and v14 cases pass.
The test also round-trips frames through the v14-owned image-provider path.

Validation used the current Core ABI12 full package. Runtime `jellyframe_script_tests`
and `jellyframe_script_task_runtime_tests` passed, including the new v10/v14
Worker cases. The four script-related CTest entries passed 4/4. Runtime PR #165
CI passed all jobs on head `55e54f2f`. WS147 physical acceptance remains pending.

## HTML-dimension review findings rechecked (2026-12-07)

Rechecked the four high-priority correctness findings from the November HTML
dimension review against current Core master. C-1 (`SizeKind` initialization)
is already fixed in `intrinsic_source_query.cpp`. C-4 (vertical percentage
insets) is handled by retaining typed inset percentages and resolving `top` /
`bottom` against the containing block's height in `layout.cpp`.

C-2's proposed bitmap-glyph clamp is not applied. `TextSystem::paint` computes
its raster loop bounds from the glyph rectangle's half-pixel coverage bounds,
so each visited pixel center lies within the glyph geometry. The source
coordinate is `floor(distance_from_glyph_origin * raw_dimension / geometry_dimension)`.
For an in-geometry center, that value is strictly less than `raw_dimension`.
No violating font fixture was identified, and a speculative clamp would
conceal a broken geometry invariant if one is introduced later.

C-3 was confirmed. `AnimationTimingFunction::Ease` used the same quadratic
formula as `EaseInOut`. Core PR #135 now uses the CSS
`cubic-bezier(0.25, 0.1, 0.25, 1)` curve through the existing bounded solver,
with transition-level regression checks. PR #135 merged as `9576b24b`, and the
post-merge master CI passed. The implementation is isolated from ABI12 sampling
PR #133.

The review's D-1 duplicate-helper finding was also confirmed in current master.
The width and height intrinsic queries repeated five identical helpers while
their `same_text_metrics` checks intentionally differ. Core PR #136 extracts the
five common helpers to a private header and leaves the line-height-aware metric
checks separate. PR #136 merged as `4a0c7027`. The clean full Core Release suite
passed 42/42 after the extraction, including both intrinsic source query suites.

The review's E-1 `ComputedSizeStorage` allocation finding also remains
reproducible. A unique precision owner previously copied its approximately
192-byte payload and allocated on each set or partial clear. Core PR #137 now
updates unique payloads in place while retaining replacement-based copy-on-
write for shared styles. A regression disables allocation and covers pixel,
percentage, mixed-unit writes, and partial clear. The full Core Release CTest
suite passed 42/42 locally. PR #137 merged as `8a128640`, and its post-merge
master CI passed. Core PR #139 then removed the internal `const_cast` from the
unique-owner path by making the private payload pointer mutable. It merged as
`3415089c`, and the master CI passed.

## ABI12 fractional-sampling provider profile consistency (2026-12-07)

Core PR #133 (`6efdf535`) and Runtime PR #165 (`789c5c73`) have both merged.
Core now owns the bounded fractional image sampler and rational LayerTree
background-image planning, while Runtime canonical frame v14 transports the
owned sampling packet and independent sampling anchor. Runtime uses strict
layer-budget admission and immutable image-resource snapshots on the v14 path.

The merged Core profile emitted `paint.fractional-image-sampling` from a
hard-coded CMake append, while Runtime's cross-repository link-map check
validates profile IDs against the provider's `render_core_feature_registry.csv`.
That left the Core-generated capability absent from its declarative registry
and meant provider-registry validation could reject an otherwise valid profile.
Core follow-up PR #144 registers the capability as provided by mandatory
`core.paint`, removes the hard-coded append, and checks registry/profile
agreement in full and cropped source-archive consumers. The standalone archive
regression passes 3/3. Fresh ABI12 Core Release builds pass CTest 46/46 full and
45/45 cropped. A Runtime-mainline source-override configure passes the new
registry/profile test and its cross-repository link-map regression 2/2. PR #144
merged as `a416b987` after all seven CI checks passed. The post-merge Core
source hash remains `d2ed5ae353050f968dfddb8b0d579a6dceeea9e72177799e9827a3a140500ba8`.

Runtime master still locks the published Core 0.14.0 / ABI11 archive. Core
0.15.0 / ABI12 has not yet been released, so the exact package lock and Runtime
CI artifact pins remain at 0.14.0 until the 0.15.0 source archive, checksum,
signed tag and release asset are prepared and verified. The current branch adds
the missing 0.15.0 / ABI12 changelog entry before packaging.

This metadata correction does not change the Core ABI or Runtime frame wire
format. It changes Core's deterministic source identity, so Runtime's exact
Core source lock must be refreshed against the final merged Core tree. PR #165
is already merged and does not need to be reopened. Fractional sampling still
has unresolved Chrome/Firefox pixel differences for fractional `space` and
resized `round` image tiles. Integral-size controls match both engines. The
current parity evidence remains scoped to native-size pixelated PNG fixtures,
and gradients plus WS147 target admission remain unqualified.

## Current migration checkpoint (2026-12-08)

The December 6 baseline above has been superseded by the verified mainline
state. Render Core master is `4ab96fb1` and the signed v0.15.0 / ABI12 release
is published. Runtime master is `1a9f644d` and locks Core 0.15.0 / ABI12 at
source identity `d2ed5ae353050f968dfddb0b8d579a6dceeea9e72177799e9827a3a140500ba8`.
The ABI12 sampler and LayerTree repeat planner, Runtime v14 transport, BMP
fractional painter, 5 MiB WS147 install profile and Core feature registry are
integrated through Runtime #166–#170 and Core #132–#133, #143–#145. Their
required PR and post-merge CI checks passed.

Runtime #173 adds an installed-package CI consumer for the production BMP
adapter and v14 fractional `background-repeat: round` Worker path. The exact
Core 0.15.0 package was installed locally, the consumer built, and its focused
CTest passed 1/1 before the CI addition. PR CI passed and #173 merged as
`1a9f644d`; the post-merge master CI passed. Core #146 refreshed this audit and
merged as `4ab96fb1` after all seven PR checks passed.

The prepared 5 MiB WS147 image and signed fractional-BMP app have verified
identities, capacity and trust metadata. Physical acceptance remains open.
The configured COM19 provider query returned `transport-unavailable`, so the
candidate has not been installed or observed on the board. When the endpoint
is available, verify the image and app identities, ABI12/v14 selection, tile
phase, clipping and navigation. Do not treat a successful install or lifecycle
launch as visual acceptance.

The browser parity report remains scoped to pixelated native-size PNG fixtures.
Fractional `space` and fractionally resized `round` differ from Chrome and
Firefox at tile boundaries, and the browsers differ from each other in some
cases. Integral-size controls match. No sampler change has been accepted from
the cross-engine comparisons. Fractional gradients remain an explicitly
deferred scope because the current parser does not admit explicit gradient
tile dimensions and packet-bearing gradient commands are refused.

The remaining source-migration inventory is narrower than the historical
branch diff:

- Broader Core-owned text and Flex/Grid owner topologies remain candidates
  beyond the merged bounded nowrap Flex-row, fixed-track Grid and anonymous
  text slices. The experiment's explicit-item Core Text Grid path depends on a
  wider Core Text frame, intrinsic-source sequence adapter and shared-owner
  publication architecture that are absent from current master. It is not a
  safe isolated cherry-pick. Any port needs a fresh dependency design and
  topology-specific mutation, ownership, refusal and retained-paint proofs.
- The HTML-dimension matcher cannot distinguish an HTML-derived ratio from an
  equal authored CSS `aspect-ratio` value. Do not use numeric equality as
  provenance. A future implementation requires explicit source provenance.
- The experimental Core Text layer-admission path belongs to an older prepared
  text architecture. Audit current `build_strict` callers and define current
  root-boundary budget behavior before considering an implementation.
- Generated `::before` and `::after` list-item marker semantics remain a
  separate feature package. The existing bounded block-flow counters are
  integrated and are not an open counter-migration item.

Font-resource regeneration/tooling and transparent-border background-repeat
regression work are covered by current mainline. Historical experiment logs do
not provide current package or board evidence unless their exact source,
profile and image identities match the current consumer under review.

## Next source-migration work package

The highest-value remaining source candidate in the inspected experiment is
Core-owned explicit-item Grid intrinsic text compatibility. Treat it as a new
current-mainline implementation, not as a file transplant. The historical
Grid checkpoint depends on a wider Core Text frame, source-sequence intrinsic
queries, shared query/work/capacity budgets, paragraph ownership proofs and
transactional snapshot publication. Current master has ordinary intrinsic
source queries and the contextual anonymous Grid/Flex path, but not this
compatibility sequence adapter or its CoreTextFrame publication contract.

Keep the first product slice limited to explicit element Grid items whose
computed display is Block. Leave anonymous Grid items, nested/inline Grid,
Flex/table admission, controls, multi-owner preserved production and fractional
outer constraints to separate decisions. The old candidate admitted some
nested Grid/Flex display values despite documenting a narrower block-only
scope, so new admission code must reject those topologies explicitly.

Parallel preparation can proceed without conflicting source ownership:

1. **Contract and dependency map.** Trace current Grid sizing call sites,
   `IntrinsicSourceQueryFrame`, Core TextSystem readiness and catalog revision,
   existing compatibility fallback, and the exact nested-block case that
   requires a source-sequence query. Deliver a current-mainline data-flow map
   before changing admission behavior.
2. **Frozen Grid fixtures.** Build a fresh browser/reference and independent
   glyph-resource oracle for explicit block Grid items, nested-block fallback,
   positive/negative tracking and next-column placement. Include inline/atomic
   and fractional outer-constraint refusal controls.
3. **Ownership and budget review.** Map Grid item membership to source owners,
   layout-root/document generation and retained-paint snapshots. Define atomic
   behavior for stale topology, catalog changes, query/byte/work/capacity
   exhaustion and allocation failure.
4. **Implementation and tests.** After the first three artifacts agree, add a
   bounded Core-side compatibility query and integrate it only at current Grid
   sizing call sites. Test source mutation, item reorder/removal, style mismatch,
   fallback, refusal-preserves-prior-result and retained-pixel repair in full,
   cropped and Flex/Grid-off profiles. Then install the exact candidate Core
   package and run Runtime full/cropped/off package consumers without changing
   worker wire formats unless a public packet change is proven necessary.

The HTML-dimension matcher remains a separate correctness prerequisite for any
CoreText admission depending on the origin of `aspect-ratio`. Computed ratio
equality cannot distinguish an HTML hint from authored
`aspect-ratio: auto <same-ratio>`. If that admission is needed in the Grid
slice, add explicit computed-style provenance, clear it when CSS wins or
inheritance resolves, include it in style comparison, and test inline and
stylesheet author overrides before relying on it.

