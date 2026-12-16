### Fixed — `--help-task` routes symbol-grain change-impact and callers questions (#1027, thanks @muayyad-alsadi)

`--help-task` abstained (score 0) on "is it safe to change X", "what breaks if I change X", "blast radius of
X", "safe to rename X" and "who calls X" even when X resolved to exactly one indexed symbol, because the
change-impact card fired only for a named file. With exactly one resolved symbol and no indexed file, the
change-impact wording now recommends `--impact=X` (the transitive blast radius) and the callers wording
recommends `--callers=X`. "is it safe to change F" about one indexed file now recommends `--situ=F`. A task
naming two or more symbols, or none, routes as before. Measured on the 254-row routing corpus: every row's
route is unchanged (118 recommend / 136 abstain in the gate fixture; held-out precision 1.000, harmful 0.000).
