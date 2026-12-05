### Fixed — a cut `--uses` or `--graph-query` page names its next page as one pasteable call

A `--uses` page past its 100-site window (a member `--uses=Owner.field` page too) and a `--graph-query` page past its
`--top-k` window carried `has_more="1"` and `next_offset=`, but no `next=`, unlike `--callers`, `--impact` and `--grep`.
The agent had to build the follow-up call by hand. Such a page now carries `next="--uses=SYM --offset=K"` or
`next="--graph-query=EXPR --offset=K"` on its root. The call keeps a spelled `--limit`, a spelled `--top-k`,
`--format=columnar` on a columnar `--uses` page, and the crawl-scope flags (`--exclude`, `--max-file-size`, `--no-ignore`,
`--ignore-tests`), so it pages the same listing over the same files. The graph-query grammar now also takes a
single-quoted literal (`name('X')`, `file(all,'RE')`), and the `--graph-query` next= spells its literals that way, so it
pastes as printed: a double quote inside the attribute would print as `&quot;`. The MCP `uses` tool (and `--batch`) carries the
same `next=` (the CLI call). A page that is not cut and the last page are byte-identical to
before; both verbs refuse `--json`. Gate: test/usesgqnextcheck.sh.
