# Changelog

## 0.15.0 / ABI12

ABI12 changes the public `DisplayCommand` layout. Rebuild Core consumers against
the 0.15.0 package before using the fractional image sampling contract.

- Add rational fractional image sampling with independent sampling anchors,
  checked nearest/bilinear sampling, object-fit/object-position resolution,
  and premultiplied-alpha filtering.
- Add bounded fractional background-image repeat planning for repeat, space,
  and round modes, preserving the sample phase through LayerTree and software
  raster replay.
- Advertise the bounded painter as `paint.fractional-image-sampling`, provided
  by `core.paint` in generated feature profiles.
- Record the cross-engine pixel boundary: native-size pixelated images and
  integral-size repeat controls match the tested Chrome and Firefox captures.
  Fractional space edges, resized round tiles, and filtered sampling remain
  engine-dependent and outside the parity claim.

## 0.14.0 / ABI11

- Shape uniformly styled text across DOM text nodes and neutral inline spans
  in ordinary blocks through the explicit contextual inline layout API.
- Capture glyph bounds and original UTF-8 spans for pointer and wheel
  dispatch. Reject captures whose source document changed or expired.
- Correct contextual line heights and baselines for fonts with positive
  descent, and support all six justify-content values in admitted Flex rows
  with wrapping.
- Add opt-in decimal CSS counters for ordinary block flow, including counter
  text in generated content.

## 0.13.0 / ABI11

- Add opt-in contextual Flex row wrapping for definite-width, definite-height
  rows with fixed-size direct text items. The bounded route handles line
  grouping, row gaps and cross-axis alignment. Unsupported sizing, decoration,
  growth/shrink, ordering, and column-wrap cases continue to refuse.

## 0.12.1 / ABI11

- Preserve intrinsic image dimensions for start-aligned block images with
  auto height in a single fixed Grid column. This covers integer widths and
  unconstrained, undecorated auto widths.
- Publish input state only after DOM destruction observers are registered.
  Roll back new registrations on failure and clean up observers if autofocus
  throws during construction.

## 0.12.0 / ABI11

ABI11 changes the public `Node` layout. Rebuild every Core consumer.

- Add bounded, opt-in tracked computed-style reuse for render-tree builds.
  The feature defaults off and refuses unsupported selectors, oversized
  snapshots, and mismatched DOM, resolver, viewport, or builder state.
- Track local style and structural mutations and invalidate the document
  structure before destroying descendants, including `set_text_content()`.
- Bind snapshot completion to the exact tree returned by the prepared builder.

## 0.11.0 / ABI10

Rebuild all consumers against the new public style and text layout cache
definitions. The installed CMake package accepts the 0.11 version line.

- Apply bounded CSS `word-spacing` to ASCII and nonbreaking spaces in Core
  scalar text, including layout, glyph placement and admitted intrinsic sizes.
- Measure bounded intrinsic height for uniform BMP Han paragraphs with
  ordinary whitespace and hard breaks.

## 0.9.0 / ABI4

ABI4 is a source and binary compatibility break from ABI3. Rebuild every Core
consumer and review the exact package profile and source manifest before
adoption.

### Breaking changes

- Remove host-owned text measurement, line metrics, wrapping and glyph-paint
  callbacks, including `TextMeasureProvider`, `TextPainter`, range/family
  helpers and bitmap-font measurement/paint helpers. Core owns text selection,
  metrics, preparation and rasterization from registered font resources.
- Remove provider-driven layout cache identity and repaint/reuse hooks. Hosts
  use the Core-owned text and layout contracts instead of supplying parallel
  text policy.
- Replace flat display-command paint fields with kind-specific typed payloads.
  Rebuild callers and use the accessor for the selected command kind.

### Added and expanded contracts

- Add Core-prepared text packets for inline text and native form controls,
  including visible select-popup rows, bounded ellipsis and shared paragraphs.
- Add independent horizontal and vertical corner radii, layered backgrounds,
  typed image-resource metadata and the gated natural-image sizing API.
- Preserve the deterministic source archive, source manifest and generated
  feature profile as the package identity evidence.

The supported subset and explicit exclusions remain documented in the Core
reference. ABI4 does not claim full browser CSS or shaping parity.
