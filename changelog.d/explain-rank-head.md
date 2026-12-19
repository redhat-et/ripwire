### Changed — `--explain-rank` lists the head by default; `--explain-rank=all` lists every row; a routed `--for` still says so

By default the `<stage2_explain>` block now lists only the rows that matter to the head:
- the rows in the head (`head_rows`) after the pass;
- every row that entered the head;
- every row that left it.

The root counts the rest: `rows=` is every scored row and `listed=` the rows shown. When rows are cut, `why=` names the cut and the
spelling that lists them all. `--explain-rank=all` (MCP `explain_rank="all"`) lists every scored row as before. On the django
`forms` sample the block goes from 31,368 B (175 rows) to 6,204 B (26 rows), on a 9,988 B answer.

MCP `explain_rank` is now the closed set `head` | `all` instead of a boolean; any other value is refused. `tools/list` grows by
4 B, from 40,350 to 40,354.

A `--for` that routes to a verb (CLI RT1, or MCP `for`) used to drop the block without a word. It now carries
`<stage2_explain ran="0" why="routed to --callers=…: no lens ranking ran …"/>`. Any other answer no lens ranking reached says so too.
