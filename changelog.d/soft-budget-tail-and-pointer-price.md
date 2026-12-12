### Fixed — a `--token-budget` answer's tail no longer spends bytes its rows already took; the whole pointer page stops pricing `<syms>`

Two pricing errors that a ranking change made visible:

- **The soft target's `<tail>`.** The rows past a soft target's cut are refilled from what the trailing sections leave, and never fall below the cut. The tail's share was computed from the cut's *charged* bytes. That charge counts the zero `cx=`/`ccx=`/`in=` attributes the lean rows do not print, so the rows the refill kept could print more than the share assumed. The tail then still filled its full share. On this repository's `src/`, `--for="rank symbols by pagerank" --signatures-only --token-budget=2000` served rows, `<compose>` and tail totalling 4,522 B against a 4,248 B target. The tail now fills only what the rows it is served beside left: 10 rows, as before, with a shorter tail.
- **`--bodies=pointer --page-bytes=0`.** Re-pricing the rewritten whole answer charged its `<syms>` block, which the answer prints outside `est_tokens`. On the same tree the pointer page was 537 B smaller than its inline twin but stated 9,645 tokens against the twin's 9,510. The whole answer now leaves the held blocks out, as its inline form does: 9,450 tokens against the twin's 9,512, measured after this change (the root's `at=` stamp moves the twin by two). Pages the pager cut are priced as before.

Neither change moves a ranked row.
