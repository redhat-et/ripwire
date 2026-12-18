### Added — `--hotspots` shows its churn-only and size-only sibling rankings, and a harness scores them against later history

Size absorbs many quality signals once it is controlled for, and the evidence is not one-sided (one industrial
study found code structure beat change volume), so `--hotspots` no longer presents churn × complexity as the
only ordering. Every row now carries `fn_loc=` (the lines of the functions `ccx=` sums), `churn_rk=` and `loc_rk=`
(its rank by churn alone and by size alone), and `over_bar=` (functions at the fixed cognitive-complexity bar,
`ccx_bar=` on the root — the absolute bar `--quality-delta` uses; no repo-relative threshold). The root carries
`churn_rho=`/`loc_rho=`, Spearman's rho between `score=` and each sibling: on ripwire itself `score=` correlates
0.78 with churn and 0.86 with size. `<s>` rows complete each sibling's top 10 when the page does not show them.
`top_ccx=` is the file's cognitive maximum. Complexity is presented as change risk.

`bench/hotspots/selfval.py` checks a ranking made at a past commit against a symbol-level outcome label
(`bench/hotspots/outcome_label.py`: code changed again within 14 days, or reverted) over the window after it,
with size as a covariate (AUC within size strata, partial correlation given size). `rw::rankFiles`,
`rankCandidates` and the PageRank test's `topOrder` now share one descending index ranking (`src/rankcorr.h`).
