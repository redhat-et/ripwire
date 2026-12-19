### Added — `--graph-query` `ccx( SET, N )`, and the tested metric on its rows (#1035, thanks @muayyad-alsadi)

`ccx( SET, N )` keeps the symbols whose cognitive complexity is N or more, next to `cx( SET, N )` for cyclomatic
complexity. It reads the same nesting-weighted, SonarSource-style `ccx=` that `--metrics` prints, so
`ripwire <dir> --graph-query='ccx(kind(all,fn),15)'` lists the functions over Sonar's bar. A non-function has ccx 0.
`and()` pushes it down like the other filters, and the query repair reads `ccx:>14` and `cognitive:==2`.

A row now carries the metric a filter tested: `in=` (callers) for `fanin()`, and on a function or method row `cx=` for
`cx()` and `ccx=` for `ccx()`, on every such row the query returns. A query with none of these filters prints the same rows
and the same default (compact) legend as before; `--legend=full` and the grammar reminder of a refused query name `ccx` among
the filters (+4 B). `--metrics` stays the place for the full set. Rows are ordered by importance, not by the metric: to
rank a package by ccx, cut on the bar (`ccx(file(all,"^internal/wire/"),15)`) or page with `--limit`/`--offset` before
you sort.
A threshold past the metric's 32 bits (`ccx(all,4294967296)`) now keeps nothing instead of wrapping to 0.
Part of redhat-et/ripwire#1027. Gates: test/querycheck.sh, test/clierrorreplaycheck.sh.
