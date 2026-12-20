### Documented — `bench/learned/`: retrain and re-measure the learned tables from the repository

The learned tree tables (the first-pass LTR rerank, learned stage 2 and, where the branch has it, the learned `--given`) can now be
retrained and re-measured from this repository. `bench/learned/` holds the evaluation harness and the LocAgent-exact scorer, the
offline stage-2 replay, the issue miners and gold rules, and one driver, `pipeline.py` (`mine`, `ids`, `dump`, `train`, `cv`,
`header`, `verify`), each stage printing the hash it produced beside the locked one. `TRAINING.md` is the method: objective and ship
bar, features, learner settings, folds, how to measure, the inspection flags, the negative results with their numbers, and the
pitfalls.

The question sets are committed as references, not text: per row the instance id, repository, PR, issue number, base commit and a
digest of the source row, plus the sha256 of every source file (`bench/learned/sets/`). Loc-Bench V1 is referenced by dataset and
revision. The sealed held-out set appears only as a sha256 commitment of its sorted ids and repositories.

Reproduced on 2026-12-16 from the locked data, through `pipeline.py train`: the stage-2 table (five fold tables and `all.txt`,
which is `bench/stage2/model.txt`) and the LTR `model.json`, byte for byte; both generated headers regenerate byte for byte. The
copied scorer, report, dev scorer and replay print byte-identical output to the research originals on existing runs.

Gate: `test/learnedreprocheck.sh` (verify, a tampered model is caught, a scorer fixture with hand-computed answers, and the two
scorer copies agree). No binary behaviour changes.
