# CSS named-counter browser oracle

This frozen capture exercises ordinary block-flow named counters in Microsoft Edge. The page is served from a loopback-only HTTP server. The fixture and the exact Edge launch and DevTools collector commands are recorded in `capture.json`.

Run `python capture.py` from this directory to repeat the capture. A repeat run prints its new JSON to standard output and leaves the frozen `capture.json` untouched. To save a repeat elsewhere, pass a new path such as `python capture.py --output capture-repeat.json`. The script refuses the frozen `capture.json` path and any existing output file. It uses the installed Edge executable and Node.js built-in WebSocket client. The server binds to `127.0.0.1` on an available port and is shut down when collection finishes.

Captured on 2026-12-06 with Microsoft Edge 158.0.4370.45. The browser observed the following generated `::before` text.

- Reset to `3`, increment by `2`, then increment by `3` and set to `20`, then increment once produced `5.`, `20.`, and `21.`. This records the browser's increment-before-set ordering on the second element.
- A nested reset to `7` produced `8.` and `9.` for its children. The enclosing counter resumed at `3.` for the following sibling after its earlier `2.` value.
- Adding the `jump` class changed the first element's increment from one to five. The generated sequence changed from `1.`, `2.`, `3.` to `5.`, `6.`, `7.`.

The capture reads generated text from Edge's DevTools DOM snapshot layout runs. `getComputedStyle(..., "::before").content` reports the unresolved `counter(...)` expression, so that property is retained only as a fixture-side diagnostic. The JSON's `capture` object contains the observed rendered strings.

`SHA256SUMS` covers `fixture.html`, `capture.py`, `capture.cjs`, and `capture.json`. The README and manifest are excluded so the manifest remains reproducible without a self-hash.
