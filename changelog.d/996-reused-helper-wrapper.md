### Fixed — `--quality-delta` no longer reports declined reuse for a near-clone wrapper that calls the helper (#996, thanks @shmuelremax870-dot)

`new-clone-of-reused-helper` fired for any new clone group that held an existing helper with fan-in 3 or more. A new
wrapper whose body near-clones the helper's while calling it was therefore reported as declining the reuse it performs,
and the run exited 2 on that row. The kind now needs a member that the change added or rewrote and that has no resolved
direct call to the helper. A wrapper that calls the helper keeps its `duplication` row and gets no declined-reuse row. An
existing function whose body the change turns into an independent copy is still reported, and so is an independent new
copy. A duplicate that sat unchanged beside the helper at the baseline counts as existing debt, not reuse this change
declined. The fan-in floor, the baseline precondition, the grouping and the gating rules are unchanged.
Gate: test/clonededupcheck.sh (b3).

Each clone member is judged by its own body, not by its name, so C++ overloads that share a name are told apart (an edit to one overload no longer makes an unchanged sibling copy read as rewritten, and a new overload beside an existing name counts as new code), while a member whose match is unavailable or ambiguous is still reported.
Gate: test/clonededupcheck.sh (b4).
