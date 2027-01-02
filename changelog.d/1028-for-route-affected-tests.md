### Added — `--for` routes affected-tests questions to `--affected=FILE` (#1028, thanks @qinghuanandejiangshi)

Questions asking which tests to run when an indexed file changes now route directly to
`--affected=FILE` on both CLI `--for` and MCP `for`, emitting `<route from="for" kind="affected-tests" .../>`
with its compact legend row. Over-page routed answers window cleanly via `--limit`/`--offset` and
`next=` continuation instead of falling back to the ranked file page.
