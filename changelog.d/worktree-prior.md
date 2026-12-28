### Added — an opt-in working-tree prior for `--for` and `--pack-task` (#1099)

Set `RIPWIRE_WORKTREE_PRIOR=1` to give existing single-root prose results a bonus for relevant, uncommitted edits. Up to eight edited functions or methods get up to 45% of the top score. Up to 24 same-file or one-hop neighbours get up to 30%. Explicit `--given` takes precedence. Tests qualify only when the task mentions tests.

The prior reads tracked changes, including staged additions. All diff batches share one read deadline, 8 MiB and 4,096 hunks. If a read fails or exceeds a limit, the prior adds no bonus. Candidate exports report `worktree_prior="applied"` or `"unavailable"`. With the switch on, `RIPWIRE_ROW_FEATURES` writes v2 with `d_worktree_prior`; use a separate file from the default v1 dump.
