### Added — `--help-task` routes a question about a named function to `--impact` or `--callers`

"Is it safe to change `X`", "what breaks if I change `X`", "blast radius of `X`", "safe to rename `X`" and "who calls `X`"
all abstained with score 0 when `X` was a function: the only change-impact route needed a file. One indexed symbol plus
change-impact wording now recommends `--impact=X` (the transitive blast radius), and who-calls wording recommends
`--callers=X`. A `Type.method` spelling in the question (`lockRec.conflicts`) is passed through as written, and a
lowercase name in backticks now counts as a symbol mention. A question that names an indexed file still gets `--situ`.
Reported in #1027.
