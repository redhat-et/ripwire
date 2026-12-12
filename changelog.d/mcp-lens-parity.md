### Fixed — MCP `for` and `explore` rank the same way the CLI does

The MCP `for` and `explore` verbs used their own copy of the old ranking pipeline. They skipped the query-template strip,
name-prose fusion, the text-anchor lifts, graph pull, the member ladders, the file-evidence prior, multi-gold and row signal.
`explore` also ran with the routing posture off inside the bundle. So an agent asking over MCP got a different ranking than
`--for` / `--pack-task` gave for the same task. Both surfaces now call one ranking function (`computeLensRankingFor`). For the
same task, the MCP rows, tail and file page now equal the CLI's (test/mcplensparitycheck.sh, on a long task and a short one).
CLI output is byte-identical. The warm MCP `for` call on this repo did not get slower (about 290 ms against 300-350 ms before).
In a ref-posture session, the head readings an `explore` ledger quotes (`files_first=`, `docs_after_code=`) are now sent once,
not on every answer.
