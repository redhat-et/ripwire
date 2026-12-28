### Added — an opt-in working-tree prior for `--for` and `--pack-task` (#1099)

Set `RIPWIRE_WORKTREE_PRIOR=1` to give existing single-root prose results a bonus for relevant, uncommitted edits. Up to eight edited functions or methods get up to 45% of the top score. Up to 24 same-file or one-hop neighbours get up to 30%. Explicit `--given` takes precedence.

The prior reads tracked changes, including staged additions. It skips hunks it cannot place inside functions without discarding other edits in the file. It skips whole files for untracked paths, documents, generated or minified code, non-regular files, and replacements whose removed lines exceed the 4 MiB buffer for one hunk. It also skips test files and individual test functions unless the task mentions tests.

The switch is off by default. When enabled, each eligible query in a regular repository runs `git config` and `git status` again, even with a warm snapshot. Tracked changes under the query root add `git rev-parse --show-prefix` and one `git diff` per 8 KiB batch of quoted paths with indexed functions. On macOS, unmatched paths may need one `git ls-files` per decomposed filename to confirm Git’s spelling. If more than 64 files need confirmation, the query gets no bonus.

All Git reads for the prior share one deadline. Diff batches share 8 MiB and 4,096 hunks. If a read fails or exceeds a limit, the prior adds no bonus. Candidate exports report `worktree_prior="applied"` or `"unavailable"`. With the switch on, `RIPWIRE_ROW_FEATURES` writes v2 with `d_worktree_prior`; use a separate file from the default v1 dump.
