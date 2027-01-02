### Fixed — a routed where-defined or find-literal answer no longer says `complete="not-proven"` on its route

`complete="not-proven"` on `<route>` is a call-edge statement (a verb's bytes cannot prove a caller list whole). It also rode
the where-defined (`--defs`) and find-literal (`--grep`) routes, whose root can say `stop="complete: every occurrence in the
indexed tree."` — two attributes of one answer that read as a contradiction. Those two kinds now carry no `complete=`; the
call-graph kinds (who-calls, where-used, direct-radius, transitive) are byte-identical. CLI and MCP `for` alike. Gates:
`test/subjectroutecheck.sh` (C), `test/mcpforroutecheck.sh` (r6).
