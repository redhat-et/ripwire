# bench/ltr — the learned `--for` reranker (LTR-RERANK), reproducible

A LambdaMART tree ensemble (300 trees, depth 3) reorders the top 50 rows of a routed `--for` ranking for issue-sized tasks
(200+ bytes). It is trained offline here and compiled into `src/ltrmodel_gen.h`; inference is `src/forltrrerank.h`; the feature
vector is `src/forltrfeatures.h` (`ltrFeatureRows`, shared by the training dump and the reranker: no train/serve skew).
No third-party learner, no embedder, nothing at runtime but the table. `RIPWIRE_LTR=0` turns it off.

| file | role |
|---|---|
| `lambdamart.py` | hand-rolled numpy LambdaMART: histogram GBDT + LambdaRank NDCG gradients; thresholds are observed float32 values |
| `build_dataset.py` | join an `RIPWIRE_LTR_FEATURES=<dir>/` dump with Loc-Bench gold → `.npz` (labels 2 gold fn / 1 gold-file row / 0); `--query-chars=N` must match the dump run's harness `--query-chars` (default 1200; the full issue is 1000000); reads `.tsv` or `.tsv.gz` |
| `cv.py` | 5-fold repository-grouped CV, scored with `lbscore.py` (= the sprint evaluator's compare.py convention) |
| `cvpair.py` | the shipped recipe's repo-held-out CV on Loc-Bench 560 + tune at once, scoring on the SAME rows: no reranker / a fixed `model.json` / retrained out of fold on these dumps / retrained out of fold on other dumps of the same instances |
| `paired.py` | repository-clustered paired bootstrap of a CV run (B=2000, seed 20261210) |
| `headroom.py` | candidate recall of ALL gold functions / files at depth, with and without generated rows |
| `train_final.py` | train on all rows (`--extra-data` adds a second set) → `model.json` (self-checks the JSON round trip) |
| `gen_header.py` | `model.json` → `src/ltrmodel_gen.h` (float32 threshold bit patterns, int32 fixed-point leaves, int64 sum) |
| `lcurve.py`, `lcurve_agg.py` | learning curve: test metrics vs number of training instances by model size (lookup table / 30 shallow trees / 300-tree ensemble), seeded repo-grouped CV; `--train-data` trains on another set's repos and tests on this one's held-out repos; `--train-both` trains on both sets (the shipped recipe's CV) |
| `model.json`, `DATA_LOCK.json` | the shipped model and the hashes of every input it was trained from |

Reproduce (`eval.py` is the LocBench evaluation harness, which is not part of this repository):

```bash
EVAL_JOBS=5 RIPWIRE_LTR=0 RIPWIRE_LTR_FEATURES=$PWD/dump/ python3 eval.py build/ripwire all_ids.txt runs/lb560 ltr   # dump + base scores
python3 bench/ltr/build_dataset.py dump runs/lb560 all_ids.txt lb560.npz
python3 bench/ltr/build_dataset.py dump_tune runs/tune tune_ids.txt tune.npz        # the same dump on the 2070-row tune set (COMPARE_ROWS=<tune rows>)
python3 bench/ltr/train_final.py lb560.npz bench/ltr/model.json --R 50 --trees 300 --depth 3 --lr 0.03 --init rank_log:-2 --min-chars 200 \
    --extra-data tune.npz --extra-rows rows_ripwire_tune_v073_2070.json
python3 bench/ltr/gen_header.py bench/ltr/model.json src/ltrmodel_gen.h
```

**The default since 2026-12-18** is the pooled first pass, `pooled/model_pooled.json` (650 trees, R = 50, ten languages; frozen in
`pooled/LTR_FROZEN.json`; recipe and screens in `bench/learned/TRAINING.md`), compiled into `src/ltrmodel_gen.h`:

```bash
python3 bench/ltr/gen_header.py bench/ltr/pooled/model_pooled.json src/ltrmodel_gen.h
```

`model.json` above (the Python-only table, the default before) stays committed and locked as an opt-in: export it with
`gen_header.py bench/ltr/model.json model.txt --text` and run with `RIPWIRE_LTR_MODEL=model.txt`.

## Measured: retraining on full-issue queries (2026-12-16, research, not adopted)

The table above was trained on queries cut to 1,200 characters. Both sets were re-dumped with the full issue (harness
`--query-chars 1000000`, `RIPWIRE_LTR=0`, stage 2 off, dirty build `0.7.2-dev.1+g2c715bc06`) and compared on the same rows with
`cvpair.py` (repo-held-out folds `sha256("ltr-cv-s<seed>\0"+repo) % 5` over both sets, seeds 1-3, the shipped recipe). Deltas are
the mean over seeds; CIs are the repository-clustered paired bootstrap of the seed-averaged verdicts.

| set | comparison | fn@5 | fn@10 | file@1 | file@10 |
|---|---|---|---|---|---|
| Loc-Bench 560 | shipped table → retrained on full issue | +0.00 [−1.26, +1.39] | −0.42 [−1.70, +0.79] | −0.48 [−2.24, +1.12] | −0.65 [−1.52, +0.14] |
| Loc-Bench 560 | 1,200-trained, same folds → retrained on full issue | +0.71 [−0.33, +1.83] | +0.12 [−0.77, +1.08] | +0.77 [−0.85, +2.43] | −0.54 [−1.26, +0.06] |
| tune 2,070 | shipped table → retrained on full issue | −0.76 [−1.70, +0.11] | −0.66 [−1.33, +0.02] | −0.14 [−0.97, +0.65] | −0.19 [−0.71, +0.30] |
| tune 2,070 | 1,200-trained, same folds → retrained on full issue | +0.18 [−0.48, +0.82] | +0.43 [−0.18, +1.01] | +1.26 [+0.51, +2.03] | +0.10 [−0.33, +0.52] |

The retrained table does not beat the shipped one on fn@10 on either set, so the shipped table stays. Caveats: the shipped table
was trained on every one of these instances (at 1,200 characters), so its row is in-sample and the retrained rows are out of fold;
the fold-matched row (a table of the shipped recipe trained on the 1,200-character dumps the shipped table came from, binary
g046dfedcf, training folds only) is the fair twin, and against it retraining gains at most noise. The offline replay of the shipped table on the full-issue Loc-Bench dump
matches the binary's own reranked run (fn@5/fn@10/file@10 on all 560, file@1 on 559).

Gates: `test/forltrfeaturescheck.sh` (the dump), `test/forltrrerankcheck.sh` (the table is this model; C++ order = python's
fixed-point ensemble on the dumped features; head-only movement; short tasks untouched; determinism).
