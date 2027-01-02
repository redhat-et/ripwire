### Fixed — a cut page's `next=` replays the crawl-scope flags, so the next page is a page of the same corpus (#1202)

`--grep`, `--tree`, `--for`, `--lint`, `--clones`, `--external-surface` and `--zoom` build the `next=` on a cut
answer without the crawl-scope flags the run was given (`--exclude`, `--ignore-tests`, `--max-file-size`,
`--no-ignore`), while `--uses` and `--graph-query` already replayed them through `crawlScopeFlags`. Pasting the
printed `next=` therefore re-crawled a different tree: on this repository `--grep=DISCLOSE --exclude=test`
answered `files="168" hits="837"` on page 1 and `files="353" hits="1266"` on page 2, and continuing down the
chain re-served the excluded `test/` rows. `held_next=` (the call that serves a tier-held answer) dropped the
scope the same way, and so did every continuation of the call-hierarchy, impact and other paged families:
`--callers`/`--callees` (`next=`, `uses_next=`, `expand_next=`, `all_next=`, `via_macro_next=`, `dc_next=`),
`--uses` (`via_macro_next=`), `--impact` (`next=`, `importers_next=`, `files_next=`, `dc_next=`, `all_next=`),
`--defs`, `--flags`, `--edit-check`, `--test-gate`, `--doc-drift`, `--whereis`, `--quality-delta` (`stale_next=`
and `kinds_next=`), `--lego`, `--path` (its pair and unreached continuations), `--pack-task`, `--expand`'s truncated/window body
and `--for`'s
`<route>` / body-fold `<skip>` / `--expand=` continuations. Every one of them now appends `crawlScopeFlags( cfg )`,
which is empty at the defaults, so a default run's `next=` is byte-identical to before. Gate:
`test/nextcrawlscopecheck.sh`, which reads every attribute whose name ends in `next` out of each verb's answer
(on any element, not only the root), so a continuation added later is covered without editing the list.

What it does NOT mean: a continuation replays the crawl scope only, never the other flags that shaped the run —
`--token-budget` still does not ride a `next=`, and a verb whose continuation is a shell command (a `--test-gate`
that resolved a runner) is deliberately left alone, since that string is not a ripwire invocation.
