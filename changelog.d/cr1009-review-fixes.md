### Fixed — continuation and window fixes from the 0.7.1 review (#1009)

- An exploratory `--for` page 1 no longer says `deferred="qs"` without a page 2. When the question-sites block was the only thing over the page cap, page 1 dropped the block and named a page no `next=` served. The block now stays on page 1 and the rows page instead.
- `--expand --compress` no longer windows a long body. A block comment that opened before an elided gap and closed inside it made the compressor delete the gap marker and the kept lines after it. The compressed body is served whole, as it was before windowing.
- A windowed `--expand` body's compact legend no longer also carries the byte-budget `truncated=` reading. The `win=` reading gives the cause.
- `full_next=` on an `--expand … --offset=K` page keeps `--offset=K`, so it serves only the definitions that page skipped past.
- `--impact`'s `rows_next=` keeps the crawl-scope flags (`--exclude`, `--ignore-tests`, `--no-ignore`, `--max-file-size`), so a pasted call indexes the same files.
- `--dump-graph` reports `lang: "objc"` for a `.h` parsed as Objective-C.
- Clojure metrics: a `clojure.core/let`-style qualified binding form and `when-first` bind their names, so a control macro they shadow is no longer counted as a decision.
- The MCP `replace_symbol_body` description says it refuses a concurrent write it DETECTS, and names the gap it cannot see.
