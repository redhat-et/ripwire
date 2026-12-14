# bench/ltr — the learned `--for` reranker (LTR-RERANK), reproducible

A LambdaMART tree ensemble (300 trees, depth 3) reorders the top 50 rows of a routed `--for` ranking for issue-sized tasks
(200+ bytes). It is trained offline here and compiled into `src/ltrmodel_gen.h`; inference is `src/forltrrerank.h`; the feature
vector is `src/forltrfeatures.h` (`ltrFeatureRows`, shared by the training dump and the reranker: no train/serve skew).
No third-party learner, no embedder, nothing at runtime but the table. `RIPWIRE_LTR=0` turns it off.

| file | role |
|---|---|
| `lambdamart.py` | hand-rolled numpy LambdaMART: histogram GBDT + LambdaRank NDCG gradients; thresholds are observed float32 values |
| `build_dataset.py` | join an `RIPWIRE_LTR_FEATURES=<dir>/` dump with Loc-Bench gold → `.npz` (labels 2 gold fn / 1 gold-file row / 0) |
| `cv.py` | 5-fold repository-grouped CV, scored with `lbscore.py` (= the sprint evaluator's compare.py convention) |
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

Gates: `test/forltrfeaturescheck.sh` (the dump), `test/forltrrerankcheck.sh` (the table is this model; C++ order = python's
fixed-point ensemble on the dumped features; head-only movement; short tasks untouched; determinism).
