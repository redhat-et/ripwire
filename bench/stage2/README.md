# bench/stage2 — the learned stage-2 table, reproducible

Stage 2 (`src/forstage2.h`, `src/forstage2learn.h`) re-sorts a neighbourhood of the routed `--for` answer: the top 20 rows plus
every function of the top 5 files, using signals computed from the task's terms in those functions' bodies. It is ON by default
for a routed task of 200+ characters (`RIPWIRE_STAGE2=0` turns it off), and it scores rows with the LambdaMART tree table trained
here, compiled into the binary as `src/stage2model_gen.h`. `RIPWIRE_STAGE2_MODEL=<file>` reads another table at run time instead;
`RIPWIRE_STAGE2_MODEL=hand` scores by the hand blend the table is measured against.

Placement is **promote-only**: a row the table ranks first moves up into the head, and nothing is pushed below where it was.
A model file that is unreadable, malformed or out of range is reported on stderr, and the hand blend runs instead (the answer's
note says so).

No embedder and no third-party learner are involved. The learner is `bench/ltr/lambdamart.py`, imported from there, and gold
comes from `bench/ltr/lbscore.py`.

| file | role |
|---|---|
| `train.py` | Joins per-instance feature dumps with gold and trains 5 repository-grouped out-of-fold models plus one on every fold. Writes `models.json` (instance → its out-of-fold model) and checks that the C++ walk (fixed point) ranks every instance exactly as numpy's float predict does. |
| `lcurve.py` | Learning curve: trains on 25/50/75/100% of each training fold (3 seeds below 100%) and scores the held-out fold. |
| `model_pooled_title.txt` | The shipped table since 2026-12-18: 31 columns, locked by `bench/ltr/pooled/TITLE_LOCK.json` (see Status). |
| `model.txt` | The earlier shipped table, now opt-in: `all.txt` of the locked training run (sha256 in `DATA_LOCK.json`, `models_sha256`). |
| `gen_header.py` | a table → `src/stage2model_gen.h` (validates the table as the binary's loader does; the integers are copied unchanged). `test/forstage2check.sh` arm A regenerates it and compares byte for byte. |
| `DATA_LOCK.json` | Hashes of every input and of the models trained from them. |

## The features

There are 31 numbers per candidate row, in `kStage2FeatNames` order (`src/forstage2learn.h`). The binary writes them itself:
`RIPWIRE_STAGE2_FEATURES=<file>` produces a schema `ripwire.stage2_features/v3` TSV with columns `id path line kind name` and
then the 31 signals (`v2` had the first 30). Training reads that file, so training and serving compute the same numbers.

The first 22 are the signals the shipped table was trained on (`ripwire.stage2_features/v1` had only these). The last 8 are the
structure columns, which read only the neighbourhood's own rows:

- `nested`, `n_inner`: the row lies inside a function or method row of the same file; a function's count of rows inside it.
- `twin_files`, `twin_otherdir`, `twin_bigger`: other files of the neighbourhood hold a row with the same leaf name; one of them is in
  another directory; one of them has a larger size bucket.
- `decl_def_elsewhere`: a small C/C++ header row whose name a non-header C-family file defines with a larger body.
- `file_twin_share`, `file_twin_files`: the share of the file's rows that have a twin; the number of other files they point to.

The 31st, `title_cover`, reads the task's first line (its title) against a row's name and qualifier words (`src/stage2title.h`).

A table declares how many columns it reads (F, 22 to 31), and it reads the first F. `--explain-model` lists the first F names.

## The model file

```text
ripwire.stage2_trees/v1
F S IF IW T N L          feature count (22..31), leaf shift, start feature + fixed-point weight, trees, nodes, leaves
T roots                  a root < 0 is leaf -1-root
N × (feature thrbits left right)   go left when f[feature] <= the float32 whose bit pattern is thrbits; a child < 0 is leaf -1-child
L leaves                 int64 fixed point (value × 2^S)
```

A row's score is the start term plus the sum of one leaf per tree, in int64, in tree order. The loader rejects a wrong
schema, a feature count outside 22..31, a node on a feature past F, an out-of-range count, a child past the node table and a tree deeper than 16
(`test/forstage2check.sh`, arms L1–L6).

## Reproduce

`eval.py` is the LocBench evaluation harness, which is not part of this repository. Its worker sets
`RIPWIRE_STAGE2_FEATURES` per instance when `EVAL_S2FEAT=<dir>` is given.

```bash
# 1. dump: run tune with stage 2 on (the dump does not depend on the scorer), one feature file per instance (and the deep rows, for the canonical names)
RIPWIRE_STAGE2=1 EVAL_S2FEAT=$PWD/s2feat_tune EVAL_N=2070 EVAL_ROWS_NAME=<tune rows> python3 eval.py build/ripwire tune_ids.txt runs/tune_s2on
# 2. train: 100 depth-3 trees, out of fold
COMPARE_ROWS=<tune rows> python3 bench/stage2/train.py s2feat_tune runs/tune_s2on_ext.json <tune rows> s2models --trees=100 --depth=3
# 3. serve: each instance with its own out-of-fold model (EVAL_S2MODELS) — or one model for everything
RIPWIRE_STAGE2=1 EVAL_S2MODELS=$PWD/s2models/models.json python3 eval.py build/ripwire tune_ids.txt runs/tune_s2learn
RIPWIRE_STAGE2=1 RIPWIRE_STAGE2_MODEL=s2models/all.txt build/ripwire <repo> --for="<issue>"
```

Folds are `sha256("fn073-cv\0" + repo) % 5`, the same folds the stage-2 research used.

## Measured (tune, 2,070 issues, end to end, each issue scored by the model trained without its repo)

| vs | fn@10 | fn@5 | file@10 |
|---|---|---|---|
| stage 2 off | **+2.71** [+1.72, +3.71] (93 won / 37 lost) | +1.55 [+0.64, +2.47] | −0.10 (2 lost) |
| stage 2 hand blend | **+1.26** [+0.29, +2.21] (57 / 31) | +0.43 [−0.44, +1.32] | −0.10 |

These are repository-clustered paired bootstrap intervals. Read them with three caveats:

- **Tune is not held out.** It has been used throughout this work.
- **The order stage 2 starts from is in-sample.** The shipped reranker (`bench/ltr`) that produces it was trained on tune.
- **No fresh-set number yet.** One is needed before any claim.

The learning curve is nearly flat: 48.6 / 48.9 / 48.7 / 49.3 top-10 hit at 25 / 50 / 75 / 100% of the training issues. More
rows of these 22 signals buy little; new signals are what move it.

## Measured: full-issue queries, Loc-Bench 560 and the dev set (2026-12-16)

These numbers come from the binary (`bin/stage2_v4`, dirty `0.7.2-dev.1+g2c715bc06`, shipped reranker). Queries are the full issue
(harness `--query-chars 1000000`), and every row is paired against stage 2 off. The table is `all.txt`, trained on tune at
1,200 characters, so none of these instances were in its training set.

| set | n | fn@1 | fn@5 | fn@10 | file@1 | file@10 |
|---|---|---|---|---|---|---|
| Loc-Bench 560 | 560 | +4.64 [+1.64, +7.90] | +0.89 [−1.24, +3.07] | +1.61 [−0.16, +3.48] (19 / 10) | +0.36 [−1.22, +2.07] (11 / 9) | 0.00 |
| dev, all evaluable rows | 2,991 | +6.19 [+4.58, +7.88] | +2.91 [+1.87, +3.98] | +3.31 [+2.40, +4.21] (142 / 43) | +0.80 [+0.00, +1.67] (83 / 59) | 0.00 |
| dev-A | 1,482 | +6.14 [+4.43, +8.03] | +3.10 [+1.76, +4.48] | +3.37 [+1.95, +4.77] | +0.81 [−0.26, +2.02] | 0.00 |
| dev-B (never read) | 1,509 | +6.23 [+4.04, +8.52] | +2.72 [+1.32, +4.21] | +3.25 [+1.85, +4.65] | +0.80 [−0.20, +1.97] | 0.00 |

**A harness pitfall.** Pass the table to the eval harness with `EVAL_S2MODELS`, the per-instance map. Before 2026-12-16 the
harness worker dropped a global `RIPWIRE_STAGE2_MODEL` after the first call, so the later calls ran the hand blend. Two runs were
affected: the earlier "learned" Loc-Bench runs, `lb_q*_learn`, now renamed `lb_q*_hand`, and the first try at the dev run. An
offline replay of the hand blend reproduces those runs on 534 of 534 instances. The figures above use `EVAL_S2MODELS`, and the
Loc-Bench row also agrees with the replay of `all.txt` on 560 of 560.

**Keeping row 1's file fixed ("file1").** Under this rule, slot 0 goes to the best-scored lead row from the pre-stage row 1's file.
It is measured offline. The replay script is `fn073/ltrfull/s2sim.py`. It replays the promote-only placement from the dumps and
the stage-2-off order, and it matches the binary on 1,990 of 1,990 (tune at 1,200 chars, out-of-fold), 560 of 560 (Loc-Bench) and
2,906 of 2,906 (dev).
- **What it changes.** file@1 equals stage 2 off by construction, and fn@5/fn@10 move by at most 0.05 points on every set.
- **What it costs.** Against the unconstrained table it loses fn@1 −0.36 on Loc-Bench and −1.00 on dev, and it gives up the
  learned table's file@1 gain (dev +0.80).
- **The hand blend.** On Loc-Bench, file1 removes the hand blend's file@1 loss of −2.14.

**Retrained on full-issue dumps.** `train.py`, with 100 trees of depth 3, was run on a tune dump made with the full issue and the
same binary. It ran with a null table, so it records the stage-2-off order and the features in one run.
- **Tune.** Out of fold, against the 1,200-trained table: fn@10 +0.48 [−0.43, +1.53], fn@5 −0.53, file@1 +0.39.
- **Dev, all.** Against the 1,200-trained `all.txt`: fn@10 +0.64 [+0.00, +1.25], fn@5 −0.30, file@1 +0.03.
- **Dev-B.** fn@10 +0.73 [−0.27, +1.69].
- **Loc-Bench.** fn@10 +0.89 [−0.47, +2.18], but file@1 −1.07 [−2.61, +0.38]. With file1 the file@1 change is 0.

All of these are within noise and were not adopted. The learning curve on the full-issue tune dumps is still flat. On the proxy
metric "all gold in the table's top 10 of the set", the input order scores 50.30%. Training on 25 / 50 / 75 / 100% of the folds
scores 52.97 / 53.24 / 53.52 / 53.64%, so 4× the data buys about +0.7.

## Pooled multi-language table (`model_pooled.txt`, opt-in, 2026-12-17)

`model_pooled.txt` is trained on every language at once: Python's full-issue tune dump plus the tune splits of the nine mined
languages (`bench/learned/multilang`: C, C++, C#, Go, Java, JS, Ruby, Rust, TS). Each language carries equal weight in the
gradients. It reads all 30 columns. The code is in `pooled/`, and `pooled/DATA_LOCK.json` hashes every file it was fit on and
selected with.

| file | role |
|---|---|
| `pooled/pool_data.py` | one loader for every language's instances: stage-2-off order, feature rows, gold, labels |
| `pooled/pool_spans.py`, `pooled/pool_feats.py` | function spans (the LTR dumps; Python `ast`) and the offline twin of the 8 structure columns |
| `pooled/pool_fit.py`, `pooled/train_pool.py` | the weighted LambdaMART fit; cut at the dev-A curve's best tree count |
| `pooled/pool_eval.py`, `pooled/screen.py`, `pooled/cv_pool.py`, `pooled/baseline.py` | offline replay (promote-only, head 20), LocAgent-exact metrics, paired repository-clustered bootstrap (B=2000) |
| `pooled/parity.py` | the binary's 8 columns against `pool_feats.py` on real repositories |
| `pooled/lock.py` | writes `pooled/DATA_LOCK.json` |

**How it was chosen.** Variants were fit on tune and compared on dev-A only. The objective was the mean over the ten languages of
(fn@5 + fn@10)/2, against the shipped table:

| variant | objective |
|---|---|
| shipped `model.txt` | +2.84 |
| shipped recipe on the pooled data (22 columns) | +3.65 |
| + family one-hot and path columns (vendored, docs/demo, amalgamation) | +3.84 |
| + nesting (`nested`, `n_inner`) | +4.52 |
| + nesting + twins (**chosen**, 175 trees) | +4.74 |
| + every column | +4.76 |
| one table per family | +3.76 |

The family one-hot and the path columns added nothing, so they are not in the binary. Split counts in the chosen table: `n_inner` 71,
`file_twin_share` 50, `nested` 38, `file_twin_files` 19; `twin_bigger` 8, `twin_files` 6, `twin_otherdir` 3 and
`decl_def_elsewhere` 3 barely carry weight.

**Dev-B, one look, against the shipped table** (offline replay of the binary's placement; the structure columns from offline spans):

| set | n | fn@1 | fn@5 | fn@10 |
|---|---|---|---|---|
| nine mined languages | 993 | +1.61 [−0.62, +4.14] | +1.01 [−0.41, +2.36] | −0.81 [−1.85, +0.37] |
| C | 114 | **−6.14 [−10.81, −1.15]** | 0.00 | −0.88 [−3.85, +2.13] |
| C++ | 155 | +1.94 [−2.00, +5.49] | −1.29 [−6.29, +3.87] | −1.29 [−3.70, +1.34] |
| C# | 96 | +1.04 [−2.86, +5.88] | +1.04 [+0.00, +3.12] | +2.08 [+0.00, +6.10] |
| Go | 182 | −1.65 [−5.13, +1.78] | −0.55 [−4.27, +2.99] | **−3.30 [−6.32, −1.04]** |
| Java | 96 | +6.25 [−1.18, +15.00] | +5.21 [+1.94, +9.28] | +1.04 [+0.00, +3.16] |
| JS | 103 | +12.62 [+1.92, +26.55] | +1.94 [−4.17, +8.00] | −2.91 [−6.52, +0.00] |
| Ruby | 60 | −1.67 [−6.25, +4.76] | −1.67 [−4.62, +0.00] | −3.33 [−9.52, +0.00] |
| Rust | 63 | 0.00 | +3.17 [+0.00, +6.35] | 0.00 |
| TS | 124 | +3.23 [−1.61, +8.70] | +3.23 [+0.00, +6.96] | +2.42 [−1.10, +6.35] |
| Python dev-B | 1,509 | +0.93 [−0.49, +2.24] | +0.27 [−1.11, +1.52] | +0.60 [−0.42, +1.55] |
| Python dev-A | 1,481 | +1.15 [−0.15, +2.45] | +0.54 [−0.31, +1.37] | +0.74 [−0.29, +1.83] |

Against stage 2 off, the only significant loss is Go fn@10 (−2.75 [−5.14, −1.00]). Over the nine languages the pooled table gains fn@1
+4.83 [+2.41, +7.43] and fn@10 +1.71 [+0.32, +3.12]; on Python dev-B, fn@1 +7.16 and fn@10 +3.84.

**Five-fold repository cross-validation over tune + dev-A** (3,897 issues of the nine languages, each scored by the table fit without
its repository), against the shipped table: fn@1 +1.92 [+0.98, +2.79], fn@5 +1.49 [+0.90, +2.10], fn@10 +1.44 [+0.84, +2.01]. No
language regresses significantly. The largest gains are JS fn@10 +5.23 and TS +2.44; C fn@10 is −0.74 [−2.49, +0.94].

**Why it was not the default (historical: superseded on 2026-12-18 by `model_pooled_title.txt`, see Status).** C fn@1 and Go fn@10 regress significantly on the one dev-B look, so the compiled table stays
`model.txt`. Cross-validation does not show either regression, but dev-B is the held-out reading and it has now been spent. To
try the pooled table:

```bash
RIPWIRE_STAGE2_MODEL=bench/stage2/model_pooled.txt build/ripwire <repo> --for="<issue>"
```

Making it the default means three steps: `gen_header.py bench/stage2/model_pooled.txt src/stage2model_gen.h`, copying it over
`model.txt`, and moving `DATA_LOCK.json` with it.

**Caveat on spans.** Offline, `nested`/`n_inner` come from spans that cover only part of the rows (34.5% of TS rows up to 98.5% of
Ruby; 93–96% for Python). The binary knows every span. So these columns fire more often at serve time than in training, in the
same direction.

## Status

**The default since 2026-12-18 (step C):** `model_pooled_title.txt`. It is the stage-2 refit on the combined re-dump under the pooled
first pass, with a 31st column, `title_cover`: 325 trees, 31 features, the shipped 20-row + 5-file block. It is locked by
`bench/ltr/pooled/TITLE_LOCK.json`; the recipe, the missing-value rule and the dev-A screen against the 30-column refit are in
`bench/learned/TRAINING.md`, "Column 31". It is compiled into `src/stage2model_gen.h`:

```bash
python3 bench/stage2/gen_header.py bench/stage2/model_pooled_title.txt src/stage2model_gen.h
```

The 30-column refit `model_pooled_refit.txt` was briefly the default. It stays committed and locked (`REDUMP_LOCK.json`) as an
opt-in: `RIPWIRE_STAGE2_MODEL=bench/stage2/model_pooled_refit.txt`.

`bench/learned/pipeline.py verify` and `test/forstage2check.sh` arm A regenerate the header from it. `gen_header.py` keys each table's
training note by its sha256, so the header is a function of the table file alone.

**Before that:** `model.txt` (= `all.txt` above), 22 features, trained on the shipped first pass's order. It stays committed and locked
(`DATA_LOCK.json`) as an opt-in: `RIPWIRE_STAGE2_MODEL=bench/stage2/model.txt`. The rest of this section describes it.

The locked dump came from a dirty build (see `DATA_LOCK.json`); a re-dump with the committed binary and a retrain may replace the
table, and then `model.txt`, the lock and the generated header move together.
