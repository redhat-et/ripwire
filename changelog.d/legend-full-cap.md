### Changed — `--for … --legend=full` no longer lifts the page-1 class cap

`--legend=full` grows only the legend. A `--for` answer whose full-legend form is over its question class's page-1 cap (7,000 B
for a lookup, 10,000 B for any other question) is now served the default page, byte for byte: the same rows and bodies, the act
line, and a `next=` that continues the default answer. An answer whose full-legend form fits the cap is served as before, with
the whole prose legend. With `RIPWIRE_CLASS_BUDGET=0` nothing changes.

Why: in full agent sessions on 0.7.1 (24 tasks, 48 sessions), 22 of 41 `--for` calls added `--legend=full`, because the
installed wrap block and route hooks said to add it when a definition is unclear. Those page-1 answers ran at a median of
19,579 B against 9,986 B for capped ones. Re-run on the same trees, the 22 calls now serve 9,943-9,999 B (median 9,981 B), each
byte-identical to the call without the flag. On 184 development questions with `--legend=full` added, page 1 falls from a
median of 18,906 B to 9,982 B (-50.8 % in total); 468 of 474 graded items stay on page 1 and 492 of 494 with the pages that
`next=` names. The wrap block, the router skill and the route hooks now say to add `--legend=full` only after an answer
leaves a definition unclear.

This is a per-answer number, not a session saving. The MCP `for` tool takes no `legend` argument, so it is unchanged.
