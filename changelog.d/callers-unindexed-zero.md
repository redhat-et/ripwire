### Fixed — a zero-caller answer now discloses a caller in a file the graph did not index

`--callers` on a function whose only caller sits in a skipped file (over the size cap, or an extension no grammar reads) said `why="zero"`; it now says `why="zero,unindexed:N"` (CLI and MCP), `--safe-delete` reads `risk="possible-callers"` instead of `none-found`, and `--impact` carries `unindexed_sites=N` and no longer prints its "nothing further to search" coverage page there.
