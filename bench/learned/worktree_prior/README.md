# Replay the working-tree prior

Requires Python 3.11+, Git, a full local clone (`REPO`), commit (`REF`), ripwire binary (`BIN`) with `RIPWIRE_WORKTREE_PRIOR`, and a fresh JSONL path (`OUT`).

```sh
python3 -B test_replay.py "$BIN"
python3 replay.py run --repo "$REPO" --ref "$REF" --bin "$BIN" --scan 30 --episodes 2 --out "$OUT"
python3 replay.py report "$OUT"
```

`run` skips a query without `<sigs>` only when every measured arm returns `early="proven"`. A missing block on any other page or a disagreement between arms stops the run. Completed episodes remain in `OUT.partial`; use a fresh path for the next run.

`run` pairs adjacent same-author non-merge commits (0–24 h) in a disposable hookless clone, rejects failed prior reads, and writes `OUT` atomically, comparing **Natural** (parent change vs grandparent), **Control** (disjoint donor blobs), and **Named** (rank-1 retention for an unchanged unique symbol); pass `--arm NAME:RIPWIRE_WORKTREE_PRIOR=0|1` to override the default `on` vs unset `off`. `report` scores `--for --rows=elements` page-1 signatures + tail pointers, groups histories by root commits, rejects incompatible runs, and prints paired natural-minus-control recall with 95% hierarchical (repository + episode) bootstrap intervals plus paired latency changes over both all natural queries and moved answers.
