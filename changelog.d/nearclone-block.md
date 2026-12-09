### Added — a renamed block copied into a larger function is a clone (`--clones` type="block", `--quality-delta` block_at=)

Clone detection compared whole function bodies, so a 10-15 line block copied (and renamed) into a different, larger function
was invisible: neither the exact nor the near pass matched the two bodies. A per-block pass now finds the longest shared
contiguous run (at least 60 tokens, 8 lines and 3 statements, trimmed to whole lines; assertion tables that differ only in
literals are skipped). `--clones` lists it as `type="block"` with `share=` (run over the smaller body) and `lines=`, the
member `p=` at the run's first line; `--quality-delta` reports it as a duplication row with `block_at=` (both line ranges)
that gates only when the run covers at least half the smaller body, else it is minor. Every existing clone row is unchanged.
Measured on 50 commit ranges of four repos: no clone row lost, 16 new block rows (4 gating), no exit code changed, wall
+1-3 %. Gate: test/cloneblockcheck.sh.
