# Anonymous Flex and Grid text in contextual layout

Review date 2026-12-06

## Baseline

The reviewed source is Core `1684c1e2b959ee80cc05c3c071eeb191b9aa0981`,
release 0.14.0, ABI11. A fresh E-drive Release build completed and CTest passed
42/42. The build tree is `E:/Builds/Core-anonymous-flex-owner-20261206/full`.

The ordinary shared-inline path already handles anonymous Flex and Grid text.
`RenderTreeBuilder` groups adjacent text sources into an anonymous block render
object. The shared-inline snapshot records each source node, keeps hit and trace
ownership, and validates retained text against document mutation. The focused
regression is `anonymous_flex_grid_text` in `tests/unit/shared_inline_tests.cpp`.

The contextual JFSP2 path has a narrower admission. Its Flex container accepts
block element items with one direct text child. The existing contextual test
explicitly checks that an anonymous Flex item is refused and preserves the
previous result in `tests/unit/contextual_text_layout_tests.cpp`.

## Layout boundary

Anonymous Flex items need their shaped intrinsic width before the Flex line
allocator can choose the item width. The current contextual entry cannot supply
that value. The ordinary anonymous-item sizing helper obtains widths from the
Core `TextSystem`, while `layout_contextual_impl` rejects a `LayoutEngine` that
has a `TextSystem` selected. The JFSP2 binding is held by the contextual frame
and is not available to the Flex intrinsic query.

Grid can avoid that intrinsic-width dependency when every column has a fixed
track width. The current contextual path still does not route Grid through its
precise layout context. `layout_box` selects the precise path for Block and Flex
containers, and the ordinary Grid allocator lays out children without passing
the contextual frame. Admission also rejects Grid containers.

The experiment's old `CoreTextFrame` patch therefore cannot be carried over as
a source-only change. It relies on a different layout and paint ownership path.

## Bounded implementation checkpoint

The candidate now carries the contextual layout frame through a single-row
Grid with positive fixed column tracks. Each track must have exactly one Grid
item. An item can be an anonymous Flex/Grid text wrapper containing adjacent
DOM text sources, or a direct block element with one direct text child. Every
text source is checked against its real DOM parent and text style. Owner records
are retained for each source, and the anonymous wrapper's sources must appear
in strictly increasing DOM order. Explicit block items are shaped at the
allocated track width before the row height and item positions are published.

Admission refuses implicit/auto tracks, multiple Grid rows, spanning and
explicitly positioned items, generated or `display:contents` source paths,
replaced content, styled anonymous wrappers, and unsupported item topology.
The Flex checkpoint supports direct text children and anonymous multi-source
text wrappers in nowrap rows. Anonymous sources must be direct DOM children of
the Flex container, match the wrapper text style, and remain in DOM order. The
retained paragraph maps each source back to its original text node. `flex-basis:auto`
takes the shaped max-content advance. The content-based automatic minimum uses
max-content for nowrap, the widest space/hyphen-delimited segment for normal
wrapping, and the widest validated shaping cluster for `overflow-wrap:anywhere`.
These measurements use the selected contextual binding and the layout's
shaping-call/work limits. Anonymous items in wrapped rows remain outside this
checkpoint.

The Core tests cover Grid source ownership and geometry, plus Flex direct and
anonymous text items. Flex regressions check shaped max/min-content sizing,
multi-source paint and hit capture, source mutation, stale-order refusal,
rebuilt ordering, source removal, and prior-result preservation. The selection
does not change public headers, command formats, or the ABI.

## Candidate qualification

Source is based on Core v0.14.0 / ABI11 at mainline `1684c1e2` with candidate
Git tree recorded by the worktree. The installed package source hash is
`e842eb9cd59ae5864fd9e7de76b772c281be268300fd902b6df8a0b2f09d9422` in all
three profile manifests. Full contextual Flex/Grid Core CTest passed 47/47.
The Flex/Grid-disabled contextual Core configuration passed 46/46. The
contextual-layout-off Core configuration passed 42/42.

Clean Runtime mainline `fd34ba87` consumed these exact installed Core 0.14.0 /
ABI11 packages under a separate temporary qualification lock. Full, cropped,
and contextual-off Runtime consumer configurations each passed 39/39 product
and installed-consumer checks, plus the separate documentation-freshness
check. All C++ consumers linked the installed package, the candidate package
identity matched the temporary lock, and the production Runtime dependency
lock remained unchanged. The qualification intentionally does not alter the
dirty experimental Runtime worktree.

No browser capture or hardware display acceptance was performed. The change
is a Core layout-source integration slice and has no Runtime wire-format
change. The full/cropped/off installed-consumer matrix is the relevant Runtime
boundary for this candidate. The old experiment source `e3415ca4` remains
historical evidence only.

## Historical evidence and status

The old experiment source `e3415ca4` passed its local Release full and
Flex/Grid-disabled configurations at 11/11 each. Those results qualify that
source snapshot only. The current Core 0.14.0 / ABI11 candidate has separate
Core and installed-Runtime qualification recorded above.

The implementation and tests are isolated on branch
`codex/abi11-anonymous-contextual-text-20261207`, based on current Core master.
The Runtime qualification used clean mainline `fd34ba87` and a temporary lock
under the build directory. The production Runtime dependency lock and the
separate experimental Runtime worktree were not changed. No browser comparison,
hardware acceptance, merge or release was performed. This PR is awaiting its
GitHub CI review.
