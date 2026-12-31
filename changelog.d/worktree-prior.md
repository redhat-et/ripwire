### Added — Working-tree ranking for `--for` and `--pack-task` (#1099)

`RIPWIRE_WORKTREE_PRIOR=1` (default off) boosts up to eight edited functions and 24 same-file or one-hop neighbours by at most 45% and 30% of the top score. Explicit `--given` wins. Single-root prose queries include staged additions, skip unplaced hunks, and exclude untracked, generated, minified, non-regular and document files, files with over 4 MiB removed in one replacement, and unrequested tests.

Each eligible query may check Git config and status; a query that names a leading row skips Git. Dirty trees add a prefix lookup, one diff per 8 KiB of paths and up to 64 macOS spelling checks. Read failures, timeouts or exceeding 8 MiB or 4,096 hunks cancel the bonus (`worktree_prior="unavailable"`). Keep v2 row dumps separate from default v1 files.
