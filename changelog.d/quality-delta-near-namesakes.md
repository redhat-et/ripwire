### Added — `--quality-delta` lists new functions named after an existing one (report-only)

The clone kinds compare bodies, so a new function that re-implements an existing role in different tokens passes
under them. A `<namesakes>` section now lists each NEW function whose name subtokens are within Jaccard 0.5 of an
existing function's, at the same parameter count, in a file the change added no function to. Each `<nn>` row carries
the existing namesake (`of=`, `of_p=`), the name and callee-set similarity (`sim=`, `callee_sim=`) and a size-matched
chance control: `chance=` is the share of existing functions of the same language and size band that have such a
namesake elsewhere, and the section's `expected=` sums it over the new functions, so `n=` reads against what size
alone predicts. The section is never a row, never counted and never gating: name matches stay report-only until a
per-language ledger of judged matches exists. The same section rides `--json` and the MCP answer as `"namesakes"`.
The sorted-intersection count `crossref` and `--partition` each kept a copy of is now one helper in `infra/sortutil.h`.
