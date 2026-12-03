### Added — an `--impact` answer says what it provably covers (`stop=`, `covered_d=`)

A blast-radius answer reaches hundreds of symbols and its window is cut, so it is never "exact"; what it can prove is a band. The file
rollup lists files nearest first, so when the first file it leaves out is K+1 hops from the symbol, every file within K hops is a
row: `<files covered_d="K">` says so, and the root carries it in words — `stop="covered to d=K: every file within d=K of SYM in the
indexed call graph is listed (F of N files); files_next= lists the deeper ones."`. An uncut answer lists every reaching function:
`stop="covered: every function that reaches SYM in the indexed call graph is listed, with its file. Read a listed file for a body;
nothing further to search."`; a cut answer whose rollup is whole (`files_capped="0"`, a raised `--limit`) lists every reaching file:
`stop="covered: every file with a function that reaches SYM in the indexed call graph is listed (N files). Read a listed file for a
body; nothing further to search."`. A `--for` question routed to `--impact` gets the same page. Never when a caller may be missing from the
reach (declined calls, value uses, interface contracts, slot or pattern dispatch, unproven definitions, a hedged ring), on a file
selector (its importers are one hop of imports), when the cut falls inside the first hop, nor with `--legend=full` or `--json`.
`--exploratory-stop=off` (or `RIPWIRE_EXPLORATORY_STOP=0`) serves every answer as before.
