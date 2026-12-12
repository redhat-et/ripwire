### Fixed — `--quality-delta`: a block the baseline shared no longer hides a whole-function copy made later

When two functions already shared a block at the baseline, and the change made one of them a whole copy of the other,
`--quality-delta` printed no duplication row and exited 0. `--clones` listed the new exact group, and the same head over a
base without the shared block gated. The baseline kept its block pairs in the same set as whole-body clone groups, and a block
pair hashes like a whole-body pair of the same two functions, so the old block pair counted as "this clone was already here".

Block pairs now have their own baseline set. A block pair at the baseline still holds the same block row now (an unrelated edit
stays quiet), but it never holds a whole-body group. Acks of block rows stay live. The qsnap cache scheme goes 52 → 53, so
cached quality snapshots are rebuilt once. A `.ripwire_quality_baseline` pinned before this keeps its block pairs in its
`clone` lines and answers as before until it is re-pinned. `test/cloneblockcheck.sh` arm (i) is red before the fix.
