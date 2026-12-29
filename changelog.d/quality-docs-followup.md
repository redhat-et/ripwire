### Documented — the quality docs count what the arrays hold: sixteen kinds, fourteen defect shapes

`docs/EVALS.md` still counted the `--quality-delta` kinds from before `coupling`, `super-linear` and `perf-shape`
landed; the two skill pages were stale on the defect-shape count and the facet list, not the kind count. Its
kind section now says sixteen and lists the binary's own set — the sixteen names in
`src/quality.h`'s `kQualityKindNames`, whose `static_assert` pins the count — with a one-line provenance for the
three that were missing (`coupling`/QD-COUPLING, `super-linear`, and `perf-shape`, whose one rule today is
`deprecated-call`). The same page's legend-budget record carries the same number. The quality-bar skill now
counts defect shapes from the array instead of prose: `drill-down.md` said "thirteen defect shapes" against
`src/defectshape.h`'s `kFacetNames` (`kFacetCount = 14`), and `quality-metrics.md`'s facet list omitted
`borrowed-verdict`, the shape `src/defectshape.h` defines and `drill-down.md` already words; both read fourteen
now, with the shape in the list.

The two precision sentences say what the gates do. `format-arity` alone gates at any origin; `npos-wrap` and
`unsigned-wrap` gate in a changed function, and their rows outside one are `sev="minor"` too — the arms that pin
both halves are `test/nposwrapcheck.sh` §5 (a changed function's row carries `gating="1"` at either origin) and
§7 (a site in a function whose own body did not change prints `sev="minor"`). The precision ledger's bar is
stated whole: a BLIND row with `labelled` ≥ 20, a Wilson lower bound of (valuable + minor) / labelled ≥ 0.8,
and `wrong` / `labelled` ≤ 1/6 — replay and fixture rows never meet it (`docs/precision_ledger.py`). No
behavior, no attribute and no generated document changes.
