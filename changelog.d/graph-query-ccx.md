### Added — `--graph-query` `ccx( SET, N )` and metric attributes on its rows

`ccx( SET, N )` keeps the symbols whose cognitive complexity is N or more, next to `cx( SET, N )` for cyclomatic
complexity. It reads the same nesting-weighted, SonarSource-style `ccx=` that `--metrics` prints, so
`ripwire <dir> --graph-query='ccx(kind(all,fn),15)'` lists the functions over Sonar's bar. A non-function has ccx 0.
`and()` pushes it down like the other filters, and the query repair reads `ccx:>14` and `cognitive:==2`.

Every `--graph-query` row now carries its metrics: `in=` (callers, the count `fanin()` tests) and `loc=`, plus `cx=`,
`ccx=`, `nest=` and `params=` on a function or method row. A class row never carries a 0 it cannot have. One package can
now be ranked by ccx with one call: `--graph-query='and(kind(all,fn),file(all,"^internal/wire/"))'`, sorted by `ccx=`.
Part of redhat-et/ripwire#1027. Gates: test/querycheck.sh, test/clierrorreplaycheck.sh.
