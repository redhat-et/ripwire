#!/usr/bin/env bash
# treewrite.sh — the SEQUENTIAL runner's tree tripwire: test/regression.sh's absorb loop snapshots the checkout before and after
# every gate, and a gate that leaves a NEW `git status --porcelain` line behind fails there, named. The sibling of
# test/pargates.py's sampler (its "shared-tree tripwire" comment says why a write into the checkout is a defect: every stamped verb
# reads that same command for the `+dirty` half of its at= anchor, so a writer reds an innocent determinism arm elsewhere).
#
# WHY A SECOND ONE (2026-12-18). docs/limits_build.py rewrote README.md's cap-inventory sentence on every run that was not --check
# and not --root — including limitstablecheck (A) and (G), which only asked it to render into their own mktemp. It wrote only when
# README lagged the counts snapshot, so a suite on a synced tree saw nothing, and the write surfaced as a stray ` M README.md` after
# a lone gate run. A sequential run attributes a write exactly (one gate in flight), where the parallel sampler can only name the
# gates running at the time.
#
# A FLOOR. Lines are compared, not contents: a gate that rewrites a file the developer has ALREADY modified keeps the same ` M` line
# and is not seen, nor is one that writes and restores inside its own run. "Nothing new" means none found, never none written.
#
# treeSnap ROOT OUT — the sorted porcelain lines of ROOT's checkout into OUT; non-zero when git cannot answer (no git, not a
#                     repository): the caller then says the tripwire is disarmed rather than reporting a clean tree.
treeSnap()
{
    local rc
    git --no-optional-locks -C "$1" status --porcelain --untracked-files=all >"$2.raw" 2>/dev/null
    rc=$?
    LC_ALL=C sort "$2.raw" >"$2" || rc=1   # an unwritten snapshot is no snapshot: disarmed, never "clean"
    rm -f "$2.raw"
    return $rc
}
# treeNew BEFORE AFTER — the lines AFTER has that BEFORE lacks (a write the gate left behind); empty when none was found
treeNew()
{
    LC_ALL=C comm -13 "$1" "$2"
}
