### Fixed — the MCP server reads its files on a tree with more than 16,384 directories (macOS/BSD)

The MCP server's directory watcher opened one descriptor per directory. On a tree with ~45K directories (an
untracked folder of corpora) it armed cleanly under a high `ulimit -n`, and every later open got a descriptor above
32767, which macOS `fopen()` refuses: `fetch_body` said "cannot read file", `grep` found nothing, `quality_delta`
saw "no git HEAD" and `edit_check` "symbol not found", while the CLI read the same tree fine. Past 16,384
directories (`kMaxWatchedDirs`, listed in `docs/LIMITS.md`) the watcher is no longer armed and every call checks
freshness with the full stat sweep it already fell back to under fd pressure: answers are unchanged, only slower
to start. Linux has no watcher and is unaffected. Gate: `test/mcpwatchercheck.sh` scenario C (33,000 directories).
