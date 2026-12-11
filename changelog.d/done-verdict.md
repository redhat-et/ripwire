### Added — `--quality-delta` on a dirty working tree opens with one `<verdict>` row: is the change done

- `block`: something gates. The row carries `gating=` and `first=`, the first gating row.
- `warn` or `pass`: the row folds in the edit check of each changed public signature (`contract_changes=`, `broken_callers=`, at most 8) and the test gate over the same hunks (`tests=`, `untested=`). `next=` is the one follow-up call: the edit check of the first broken contract, else the first test's run command, else `--test-gate`. A partial answer reads `warn`. A contract change the verdict did not check is never `pass`.

Exit codes are unchanged. There is no verdict row on a clean tree, in the range form, in `--json`, on a multi-root run, or when the only change is untracked. One `git diff --unified=0 HEAD` serves both the changed-file mask and the test gate, so the verdict adds one git process. Gate: `test/qdverdictcheck.sh`.
