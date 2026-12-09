# Mixed ASCII and Han intrinsic widths

## Scope

The existing Core intrinsic source query accepted ASCII text and simple CJK
ideographs separately. It refused a source containing both, leaving Flex and
Grid consumers to use their legacy sizing path. This candidate adds a bounded
mixed-script subset for ASCII letters/digits and CJK Unified Ideographs in
U+3400–U+4DBF and U+4E00–U+9FFF.

Adjacent ASCII letters and digits remain in one unbreakable run. The query adds
min-content opportunities at boundaries adjoining an admitted ideograph and
between adjacent ideographs. Existing whitespace and `overflow-wrap:anywhere`
normalization continue to apply, including when adjacent text comes from
different inline owners. Max-content continues to measure each natural line
without applying soft opportunities.

Mixed runs that include punctuation, compatibility ideographs, fullwidth
characters, other scripts, combining sequences, emoji, or nonbreaking spaces
remain unsupported. Unsupported inputs and exhausted measurement budgets do
not publish partial dimensions. Existing Han-only behavior is retained.

## Regression coverage

The deterministic Core Text fixture verifies `AB中文CD`, mixed text split over
inline owners, `中ABC文12`, a contiguous `A12` run, whitespace, and
`overflow-wrap:anywhere`. It checks that punctuation and out-of-scope Unicode
forms remain atomic refusals. A Flex consumer case verifies that the admitted
mixed min-content contribution reaches automatic minimum sizing.

## Validation

- Standalone Core Release CTest passed 45/45.
- Targeted Debug CTest passed 3/3 for intrinsic source widths, Flex automatic
  minimums, and computed Flex layout.
- The complete Debug build hit an MSVC 19.41 internal compiler error in the
  existing `tests/unit/host_tests.cpp`; the changed files compiled in Debug.
- A loopback browser reference page was prepared, but the browser control tool
  rejected the local URL during its safety check. No browser comparison is
  claimed for this candidate.
