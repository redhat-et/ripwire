### Fixed — a cut `--uses` or `--graph-query` page names its next page as one pasteable call

A `--uses` page past its 100-site window and a `--graph-query` page past its `--top-k` window carried `has_more="1"`
and `next_offset=`, but no `next=`, unlike `--callers`, `--impact` and `--grep`. The agent had to build the follow-up
call by hand. Such a page now carries `next="--uses=SYM --offset=K"` or `next="--graph-query=EXPR --offset=K"` on its
root. The call keeps a spelled `--limit`, a non-default `--top-k`, `--format=columnar` on a columnar `--uses` page, and
the crawl-scope flags (`--exclude`, `--max-file-size`, `--no-ignore`, `--ignore-tests`), so it pages the same listing
over the same files. A page that is not cut, the last page, `--json` and the MCP tools are byte-identical to before.
Gate: test/usesgqnextcheck.sh.
