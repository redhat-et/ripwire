### Documented — docs/EVALS.md names all fourteen `defect-shape` facets, and the three wrap facets get their evidence section (#1036)

The section that introduces `--quality-delta`'s kinds said `defect-shape` "carries eleven facets" and that "only
`format-arity` gates". The binary ships fourteen (`src/defectshape.h`, `kFacetNames`) and three gate: `format-arity`
on any origin, `npos-wrap` and `unsigned-wrap` in a changed function (one the change added or edited);
`npos-stored` is report-only. The sentence now names all fourteen and states that gate set.

The three wrap facets also gain the section they lacked: the rule, a table of their acted-on replay rows from
`docs/precision_ledger.tsv` (`npos-wrap` 14 rows, 2 acted on; `npos-stored` 2, 1; `unsigned-wrap` 1, 0), an
explicit statement that no row of the three is a blind label pass and that both gating facets carry
`status=gate-unproven`, and the `test/nposwrapcheck.sh` arms that pin the rule.

Two pages carried the same stale gate set and are corrected with it: the quality-bar skill's `quality-metrics.md`
(its defect-shape list names the three wraps; "all but the three gating facets are `sev="minor"`" replaces "the last
nine") and `loop.md`'s "What exits 2" list. Documentation only: no emitted output moves.
