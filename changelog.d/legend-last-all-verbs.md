### Fixed — `--legend=last` moves the legend after the rows on every XML verb, not only `--for`

`--legend=last` was accepted on every XML verb but changed no byte outside `--for`: `--pack-task`, `--callers`, `--impact`,
`--uses`, `--expand`, `--grep`, `--edit-check`, `--quality-delta`, `--affected` and the bare map answered it byte-identical to
the default. Those answers now carry their one legend comment after the rows (in the epilog when it led the document, before
the root's close tag when it opened the root), and nothing else moves; an answer with no leading legend to move refuses the
flag and names `--legend=compact` instead of ignoring it. Default answers are byte-identical. The MCP `legend` argument already
refused `"last"` (closed set compact|full|ref) and is unchanged. Gate: `test/legendlastcheck.sh`.
