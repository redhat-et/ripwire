### Fixed — a killed static-scan shard can no longer change the modes of the tree it scans

`hazardpatterncheck` and `crashsweepcheck` shard a `--match` scan that reaches the engine's hit budget, copying each half of
the sorted file list into its own root (`test/lib/shardmatch.py`). The copy was a hardlink, so a gate's teardown
`chmod -R u+rwx "$TMP"` followed the inodes into the scanned tree: a run killed mid-shard, which is what the 300 s per-gate
budget does, left 230 files of `src/` at mode 0744 — content and timestamps untouched, so the worktree showed only
mode-only changes. Seen on 2026-12-28. A shard is now a copy (`shutil.copy2`, +111 ms per 230-file materialization,
measured, against the gate's 300 s budget), `hazardpatterncheck`'s EXIT trap chmods `u+w`, which cannot add the exec bit,
and `shardmatch.py`'s self-test, which both gates run, asserts that a sampled shard file has its own inode.

It does not change what a scan returns: the same rows, file by file, and the copy carries the same bytes, mode and mtime —
the self-test's (Z2) arm still holds that against the untouched scan on `src/`.
