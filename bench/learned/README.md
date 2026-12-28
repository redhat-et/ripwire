# bench/learned — retrain and re-measure ripwire's learned tree tables

The reproducibility package for the two LambdaMART tables compiled into ripwire, the first-pass LTR rerank (`bench/ltr`) and learned
stage 2 (`bench/stage2`), and for the learned `--given` table, which is not on main (`--given` on main is a fixed linear blend,
`src/forgiven.h`; the learned port is on another branch, see TRAINING.md). It holds the evaluation harness and LocAgent-exact scorer, the
offline stage-2 replay, the miners and gold rules, references to every question set (ids, PRs and base commits with row digests; no
issue text), and one driver. **[TRAINING.md](TRAINING.md)** is the method, the measured dead ends and the traps.

```bash
python3 bench/learned/pipeline.py verify          # models -> headers byte for byte, lock and set hashes (test/learnedreprocheck.sh)
python3 bench/learned/pipeline.py --help          # mine, ids, dump, train, cv, header
```

Data lives outside the repository under `RIPWIRE_LEARNED_DATA` (layout: `learned_paths.py`). fresh3 is sealed: only a sha256
commitment of it is here.
