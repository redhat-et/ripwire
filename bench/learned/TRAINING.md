# How ripwire's learned tree tables are trained and measured

ripwire compiles two LambdaMART tree tables into the binary on main (`src/ltrmodel_gen.h`, `src/stage2model_gen.h`); a third, the learned `--given` table, is on another branch. This directory holds everything needed to retrain, re-measure and
extend them from the repository alone, except the bulk data, which is referenced by hash. It covers:

- the evaluation harness and its scorer;
- the offline replay;
- the miners and gold rules;
- the question-set references;
- one pipeline driver;
- the method, the dead ends and the traps.

| table | applied where | trained in | compiled into | off switch |
|---|---|---|---|---|
| first-pass LTR rerank | reorders the top 50 rows of a routed `--for` task of 200+ bytes | `bench/ltr` | `src/ltrmodel_gen.h` | `RIPWIRE_LTR=0` |
| learned stage 2 | re-sorts the top 20 rows plus every function of the top 5 files, promote-only, for a routed task of 200+ characters | `bench/stage2` | `src/stage2model_gen.h` | `RIPWIRE_STAGE2=0` |
| learned `--given` | re-sorts C_for's best 80 pool rows after a confirmed site | `bench/given` (being ported on another branch) | `src/givenmodel_gen.h` | `RIPWIRE_GIVEN_LEARNED=0` |

All three are Python-only today: every training issue is a Python repository.

## What is here

| path | what |
|---|---|
| `pipeline.py` | The driver: `verify`, `header`, `ids`, `mine`, `dump`, `train`, `cv`. Each stage prints the hash it produced next to the locked one. |
| `learned_paths.py` | Every data location, from `RIPWIRE_LEARNED_DATA` (default `./learned-data`) plus one override variable per location. |
| `eval/eval.py`, `eval/worker.py` | The parallel evaluator. It runs the frozen `bench/locbench/run_locbench.py` (sha256 `36247da9…`) per repo chunk, records the sidecar, and writes the deep `_ext.json` rows. `EVAL_S2FEAT`, `EVAL_S2DUMP` and `EVAL_S2MODELS` set the per-instance stage-2 variables. |
| `eval/harness/sidecar_run.py`, `eval/harness/analyze.py` | The pass-through recorders the worker wraps the harness with, and the harness-run analyzer. |
| `eval/compare.py` | **The scorer.** LocAgent-exact file@k / module@k / fn@k, paired with a repository-clustered bootstrap. |
| `eval/report.py` | Several runs on one row set. It calls `compare.py`'s own `score()` (taken from its source by `ast`) and adds fn@15 / module@15. |
| `eval/merge_groups.py` | Rebuilds the outputs of a run where some repo groups failed. |
| `replay/s2sim.py` | Offline replay of stage 2's promote-only placement from a feature dump, the stage-2-off run and a table. It has the `file1` / `row1` variants and a `--check` against the binary's own run. |
| `dev/build_rows.py`, `dev/fetch_bases.py`, `dev/score_dev.py` | The dev set: mined pairs become Loc-Bench-shaped rows, the missing base commits are fetched, and the result is scored by list and by named bucket. |
| `mine/mine.py`, `mine/gold.py`, `mine/entities.py` | The miner (stage 1: GitHub GraphQL candidates; stage 2: M1/M2/D1/D2/G1), the gold rules, and LocAgent's `is_test_file`. |
| `mine/build_tune.py`, `mine/freeze_tune.py`, `mine/freeze.py`, `mine/validate_gold2.py` | Build and freeze tune; freeze fresh-253; check the gold rules against Loc-Bench V1's own rows (550/560 exact). |
| `pairs/fetch_pairs.py`, `pairs/ext/*`, `pairs/f1_filter.py` | The first pair fetch (5,344 selected → 2,997 ok), the 4-stage ext miner (40,898 ok), and the training-pair filter (35,420 kept). |
| `given/given_dump_run.py`, `given/given_eval.py`, `given/hist_common.py` | The `--given` dump runner and its research evaluator: replay, CV and frozen looks. |
| `multilang/mine_multiswe.py`, `multilang/run_multiswe_screen.py`, `multilang/score_multiswe_screen.py` | The Multi-SWE-bench miner and the non-Python no-harm screen (C, C++, Go, Java, JS, TS, Rust). |
| `multilang/ml_*.py`, `multilang/spangold.py`, `multilang/ml_run.sh`, `multilang/EXCLUDE.json`, `multilang/locks/` | The multi-language training-pair miner (Java, TS, JS, Go, Rust, C, C++, C#, Ruby): exclusion list, repo search, candidates, diffs, checkout + span gold + the binary's dumps, splits and per-language locks. See "Multi-language training pairs" below. |
| `sets/` | Question-set references (below) and `build_refs.py`, which writes them. |

The copies came from the research tree and changed only as follows:

- a machine path became a `learned_paths.py` call or an environment variable;
- a sibling import became a path relative to the script;
- `run_ext.sh` now keeps its state outside the scripts' directory;
- `f1_filter.py` lists each set's rows once, where the research run also listed alias copies of the same files, so it has the same union of 500 repos.
- `analyze.py` reads its pre-rename split salt from `LEARNED_PRERENAME_SALT`, checked against a pinned sha256. That salt
  contains the project's pre-release name, which stays out of the public tree. With the variable unset, the two pre-rename rows
  are left out and the output says so.

No token is read, printed or stored. GitHub access goes through the user's own `gh` login (`gh api`), and `s1_repos.py` sends a
generic user agent. The scripts are stdlib Python, except where the originals use numpy (`s2sim.py`, the trainers).

### Behaviour is unchanged: the proof

Each copy and its original were run on the same existing run directories (2026-12-16). Their outputs are byte-identical:

| script | input | output sha256 (both) |
|---|---|---|
| `eval/compare.py` | tune 2,070: `tune_s2v1_off` vs `tune_s2v1_on` | `582a031fd4ee1ce7…` |
| `eval/report.py` | the same pair | `d8e310e11c1ce21c…` |
| `dev/score_dev.py` | `dev_s2hand`, lists A / B / all | `cdf6550245af4804…` |
| `replay/s2sim.py` | Loc-Bench 560 full issue: `lb_qfull_off` + `s2feat_lb_old` + `bench/stage2/model.txt` | stdout and JSON identical (`4e312ad9b1cd2a9e…`) |
| `eval/harness/analyze.py` (salt set) | the Loc-Bench 560 `--for` run, its sidecar and rows | `0b7c642cb1e47e55…` |

The replay row also reproduces the stage-2 README's Loc-Bench numbers: fn@1 38.93 → 43.57 (+4.64) and fn@10 52.32 → 53.93
(+1.61). `pipeline.py ids` rebuilds the research id files from `sets/` byte for byte: tune, dev-A, dev-B, and the three
`*_eval_ids_now.txt` lists.

## The objective and the ship bar

**Metric.** LocAgent-exact scoring (`eval/compare.py` `score()`; `bench/ltr/lbscore.py` is the same code taking rows as input):

- Gold is `edit_functions` only, as `path:Class.method` with `.__init__` folded into the class.
- fn@k / module@k come from the top-50 rows. A hit means `min(k, |gold|)` gold items are in the de-duplicated top k, so on a
  multi-gold issue fn@10 is "all gold in the top 10".
- file@k uses the harness's per-gold-file rank of first appearance in the top 200 rows. A unique basename may stand in for the path.

The headline numbers are **fn@10 and fn@5**. fn@1 and file@1 are watched because stage 2 can move row 1. file@10 and module@10
are guards. `--given` uses strict complete@10: every other gold function in the first 10 rows after the site.

**Intervals.** Paired, repository-clustered percentile bootstrap: B = 2,000, seed 20261210. Each draw resamples repositories and
takes the candidate rate minus the baseline rate over the same instances (`compare.py paired_ci`).

**Ship bar.** A table, or a change to one, ships when all of these hold:

1. **Tune CV.** It clears the gate written down before the dev-B look, out of fold, on repo-grouped folds. Examples of gates:
   fn@10 ≥ +1.5 for an external scorer (FINETUNE_CE); a CI lower bound > 0 on the target metric.
2. **dev-A.** It holds there, analysed freely.
3. **dev-B, one look.** The config is frozen to a file before the run, and it shows CI lower bound > 0 on the headline metric
   with no guard significantly worse.

A dev-A gain found by searching a grid is unconfirmed until dev-B agrees. Section "Negative results" shows two grid winners
(+1.28, +1.08) that were noise on dev-B.

Loc-Bench 560 is reported with every claim (fn@1/5/10, file@1/10) for comparison with published tools.

**Loc-Bench is home ground for the pre-pooled first pass.** `bench/ltr/model.json` (the default until 2026-12-18, now an opt-in) was
trained on all 560 Loc-Bench issues plus tune 2,070. Any Loc-Bench comparison against it is in-sample for that table. The pooled
table saw no Loc-Bench issue, but all 123 tune repos are Loc-Bench repos, so it is issue-disjoint, not repo-disjoint.
- bench/ltr/README.md's fold-matched twin prices the old table's in-sample edge at about file@1 +1.25, file@10 +0.11 and fn@10
  +0.54.
- On 2026-12-18 the integration's Loc-Bench file drop against main (harness-strict file@10 −1.25, file@1 −2.50) was traced, arm by
  arm, entirely to swapping that table for the pooled one. It is not a measured Python regression.
- The out-of-sample Python reference is **py2b**, Python round 2's dev-B: 371 issues in 41 repos disjoint from every other Python set.
  There, pooled vs shipped first pass gives file@1 +0.81 [−1.92, +3.63], file@10 +0.54 [−1.04, +1.99] and fn@10 +1.89 [+0.27, +3.71],
  recomputed from the existing end-to-end dev-B run.
- Quote first-pass file-level effects on Python from py2b, not from Loc-Bench.

**The final claim** is one pre-registered run on fresh3. Its decision rule is in its lock:

- improves when the lower bound is > 0;
- non-inferior when the lower bound is > −2 pp;
- headline metrics fn@5 and fn@10; guards file@10 and module@10.

Per the owner's rules, completeness is worth CPU; latency costs are recorded next to every gain.

## The tables

### First-pass LTR rerank (`bench/ltr`, `src/forltrfeatures.h`, `src/forltrrerank.h`)

**Features.** 65 features, schema `ripwire.ltr_features/v2`, in `kLtrFeatureNames` order. The binary writes them itself
(`RIPWIRE_LTR_FEATURES=<dir>/`, one `<fnv1a64(task + NUL + cache basename)>.tsv` per `--for` call), so training and serving read
the same numbers. The source groups them as follows (`forltrfeatures.h` header comment):

- **order and score:** `rank_log score_rel score lex_rel lex tier`;
- **each lift pass's change** (the row-feature recorder's stages): `d_anchor d_mention d_file_subject d_path_upstream d_graph_pull
  d_siblift d_pool d_expand d_cochange d_doc_mention d_file_prior d_post`;
- **query-term evidence:** name / any field / path, with BM25 idf: `name_hits name_idf_frac any_hits any_idf_frac path_hits
  path_idf_frac q_terms q_idf`;
- **graph:** fan-in/out, and hop distance to the top rows and to the rows a mention lifted: `fan_in_log fan_out_log hop_top1
  hop_top5 hop_lift same_file_top1 same_scope_top1 same_dir_top1`;
- **file level:** the file's rank, best and pooled score, and the rank inside the file: `file_rank_log file_best_rel file_sum_rel
  file_npos_log file_nsyms_log rank_in_file_log file_rank1`;
- **structure:** size, complexity, doc bytes, kind class, test path: `loc_log cx_log body_log kind_fn kind_class kind_data is_test
  is_doc path_depth name_len def_count_log`;
- **how the row was generated:** `gen_ranked gen_callee gen_caller gen_file gen_scope`;
- **task-name matches:** `route_name_exact name_exact_in_task name_lower_in_task name_code_in_task scope_in_task stem_in_task
  dir_in_task file_qcov`.

The features are language-neutral and use no history, because the evaluator's checkouts are depth 1.

**Labels** are graded: 2 for a gold function, 1 for another row of a gold file, 0 otherwise (`build_dataset.py`).

**Learner.** 300 trees, depth 3, lr 0.03, min leaf 50, l2 1, truncation 30, gains (0, 1, 3). Training is residual from
`rank_log × −2`, over R = 50 rows, on tasks of 200+ characters.

**Training data.** Loc-Bench 560 (all of it) plus tune 2,070. That is 2,550 queries and 127,474 rows.

### Learned stage 2 (`bench/stage2`, `src/forstage2learn.h`)

**Features.** 22 features in `kStage2FeatNames` order. The meanings below are `kStage2FeatMeanings`, verbatim; `--explain-model`
prints them. The dump is `RIPWIRE_STAGE2_FEATURES=<file>`, schema `ripwire.stage2_features/v2`: these 22, then the 8 structure
columns of `bench/stage2/README.md` (the pooled table reads all 30; the shipped table reads the first 22).

| feature | meaning |
|---|---|
| `neglogplace` | -ln(1 + place): the row's place before the pass, log-scaled |
| `place` | the row's 0-based place in the order before the pass |
| `filerank` | the rank of the row's file among the files of the leading rows |
| `infilerank` | the row's rank inside its file among the neighbourhood |
| `sizebucket` | floor(log2(1 + body lines)), capped at 6; 1 when no body was read |
| `hasbody` | 1 when the row's body was read |
| `body` | BM25 of the task's terms in the body |
| `body_rel` | body / the best body score of the neighbourhood |
| `cover` | idf coverage of the task's terms in the body |
| `cover_rel` | cover / the neighbourhood's highest cover |
| `cover_sqrt` | cover / sqrt of the body's distinct terms |
| `cover_sqrt_rel` | cover_sqrt / the neighbourhood's highest |
| `cover_band` | cover's percentile inside the body's length tercile |
| `share` | the in-file share of the covered task terms (files of 4+ bodies) |
| `exclusive` | exclusivity of the covered task terms in the file (terms at most 2 bodies use) |
| `name_in_task` | 1 when the row's name is spelled as a task word |
| `revcover` | the share of the body's 8 most file-specific terms the task names |
| `anchor_same` | rare-term overlap with the first pass's top bodies in the same file |
| `anchor_cross` | rare-term overlap with the first pass's top bodies in other files |
| `family` | a name-family link to the first pass's top bodies |
| `caller_terms` | idf of task terms the body's best-covering callers use and it lacks |
| `error_type` | the task's error-type names the body uses, each 1 / ln(2 + bodies using it) |

**Labels** are binary: 1 when `path:qual(canon)` is a strict gold function. The canon comes from the same run's deep rows, matched
by (path, line).

**Learner.** 100 trees, depth 3, lr 0.1, min leaf 50, gains (0, 1), truncation 30. The table has no start term.

**Training data.** Tune: 1,990 dumped instances (80 fall below the size gate), 523,031 rows, 3,361 positives, 1,704 instances
with a positive. Queries were cut to 1,200 characters. Placement is promote-only.

### Learned `--given` (`bench/given`, `src/forgiven.h`; on another branch)

**Features.** 35 features per (site, pool row). The dump is `RIPWIRE_GIVEN_FEATURES=<file>`, schema
`ripwire.given_features/v1`. They fall into eight groups:

- order: `rank prior rank_all score_rel filerank infilerank site_rank`;
- shape: `is_test nlines_log nested`;
- location: `same_file gap lineprox same_class class_member same_dir`;
- calls: `edge site_calls_k k_calls_site callee_res caller_res shared_caller shared_callee shared_callee_rare twohop`;
- family: `same_name parallel_sib override override_sib`;
- body: `body body_norm body_rank body_tf name_sim`;
- `cfor`: C_for's own score.

**Labels.** 1 for the other strict gold functions of the issue.

**Learner.** 100 trees, depth 3, lr 0.1, min leaf 50, truncation 20, over C_for's best 80 rows, trained on P and L anchors.
This is config C1, frozen before its single dev-B look.

### The shared learner and the table format

All three tables use `bench/ltr/lambdamart.py`. It is a hand-rolled numpy LambdaMART:

- a histogram GBDT with LambdaRank NDCG gradients;
- every threshold is an **observed float32 value**, so `x <= t` is exact on both sides of the C++/Python boundary;
- leaves are fixed point (value × 2^20), summed in int64 in tree order, so no float accumulates at serve time.

`train.py` checks that the C++ walk, run in Python, orders every training query exactly as numpy's float predict does. The
stage-2 and `--given` tables are text (`ripwire.stage2_trees/v1` / `ripwire.given_trees/v1`). The LTR table is `model.json`.
`gen_header.py` copies the integers into a header unchanged and validates the table as the binary's loader would.

## Folds and splits

Read the code, not the prose: "sha256(salt + repo) % 5" means different things in different places.

| name | rule (code) | used for | repo-disjoint? |
|---|---|---|---|
| `fn073-cv` | `int(sha256("fn073-cv\0" + repo).hexdigest(), 16) % 5` (the **whole** 256-bit integer) | stage-2 and `--given` out-of-fold models; every tune and dev-A CV in the research | yes |
| `ltr-cv` / `ltr-cv-s<seed>` | `sha256("ltr-cv\0" + repo).digest()[0] % k`, and the seeded form `% 5` (the **first byte**) | LTR `cv.py`, `cvpair.py`, `lcurve.py` | yes |
| `fn074-dev` | `int(sha256("fn074-dev\0" + instance_id).hexdigest(), 16) % 2`: 0 = dev-A, 1 = dev-B | the dev split | **no** (see below) |
| `fn073-ft-val` | `sha256("fn073-ft-val\0" + repo) % 20 == 0` | the cross-encoder's validation repos | yes |
| `ripwire-a7-v2` | `sha256("ripwire-a7-v2\0" + lowercase(repo))`, byte 0 < 128 → train | `bench/locbench` train/held-out halves | yes |

**dev-A and dev-B are split by instance, not by repository.**

- dev-A and dev-B share 103 of their 112 evaluable repositories.
- dev-B shares 109 of its 112 with tune.

So "held-out dev-B" means held-out issues. The intervals are still repo-clustered.

**Repo-disjoint CV** is the rule inside every training set: a repository's issues never sit on both sides of a fold. Report CV
out of fold. The shipped `all.txt` is trained on every fold, so it is in-sample on tune. Compare a change against the fold
tables, `models.json` through `EVAL_S2MODELS`.

## The question sets

`sets/` holds references, not text. Each row is (instance id, repo, PR, issue number, base commit) plus `row16`: 16 hex digits
of sha256 over the whole source row as canonical JSON. A re-mine can be checked row by row with
`pipeline.py mine --set S --rows FILE`, and `SETS.json` has the sha256 of every source file. No issue text and no patch is
committed.

| set | n | repos | file | status |
|---|---|---|---|---|
| Loc-Bench V1 test | 560 | 165 | public: `czlll/Loc-Bench_V1`, config `default`, split `test`, revision `c44cf3b74e07ca642cec841b471a9939907c12a7`, rows sha256 `5bbcea4b…` | both halves of the a7 split were tuned on (2026-12-11), so no clean held-out half is left. Report it for comparison only. |
| tune (`ripwire-tune-v073`) | 2,070 | 123 | `tune.tsv` | **burned**: tuned on through rounds 1–3 and sprint073. Training data for stage 2 and LTR. |
| dev (`fn074-dev`) | 2,995 | 124 | `dev.tsv` (`half`, `evaluable` columns) | dev-A (1,482) is for analysis and the `--given` training set. dev-B (1,513; 1,509 evaluable) gets one look per idea. |
| fresh-253 (`ripwire-fresh-v1`) | 253 | 128 | `fresh253.tsv`, outside the repo (`RIPWIRE_SETS_DIR`) | **spent** (int2, int3, int8, round 4 and the LTR prototype looked at it) |
| fresh2 (`ripwire-fresh-v2`, repos outside Loc-Bench) | 301 | 166 | `fresh2.tsv`, outside the repo (`RIPWIRE_SETS_DIR`) | **spent** (levers 3–5) |
| fresh3 (`ripwire-fresh-v3`) | 300 | 169 | `SETS.json` `fresh3`: sha256 of the sorted id list, of the sorted lower-case repo list, and of the rows file | **SEALED**. It is reserved for one pre-registered final claim. Its ids and repos are not in this repository. |
| pairs, first fetch | 2,997 ok of 5,344 | 135 | `pairs_first.tsv` | the source of the dev rows |
| pairs, ext miner | 40,898 ok | — | `pairs_ext.tsv` | training pairs. `ft=1` marks the 35,420 `f1_filter.py` kept: 3,293 repos, after dropping the 500 eval-set repos, issues under 100 characters and PRs with more than 20 edited functions. |

Held-out sets' files are not in this repository. No Multi-SWE-bench, fresh2, fresh3 or GA3 ids or text are committed.

- `fresh253.tsv` and `fresh2.tsv` live in `$RIPWIRE_SETS_DIR` (default `$RIPWIRE_LEARNED_DATA/sets`); `build_refs.py --heldout-out`
  writes them there.
- `SETS.json` still pins each file's sha256. `pipeline.py verify` checks them when the files are present. When they are absent it
  prints that each check was SKIPPED and why, and never reports OK. `pipeline.py ids --set fresh2|fresh253` refuses without them.
- Gate: `learnedreprocheck` (h).

dev-B looks already spent:

- STAGE2_WIDER B1 and B2;
- the `--given` C1 look;
- the partner-census rule;
- DIFF_PARTNERS Sim A and Sim B;
- COMMIT_HISTORY arms 1–3;
- COEDIT_LOOKUP.

No note declares dev-B spent as a whole. Each new idea gets one look, frozen first. A brand-new claim needs a new fresh set.

**Contamination exclusion.** The pair miners and the training-pair filter drop every repository of every evaluated set, a union
of 500 lower-case repos. They also drop the same repo name under another owner (forks and renames).

- `exclude_repos_public.txt` lists the 331 repos of Loc-Bench, tune, dev, fresh-253 and fresh2.
- fresh3's other 169 repos enter only as a commitment.
- `SETS.json` `exclude_repos.union_sorted_sha256` is the sha256 of the full union.

No mined pair falls in a fresh3 repository. `build_refs.py` withholds any that would, and counted 0.

**Gold derivation** (`mine/gold.py`): `gold_by_compare(how="nocomment", deco=False, deleted=True)`.

- A function or method (depth ≤ 1, nested defs folded in) is edited when its code, with comment and blank lines dropped and
  decorators excluded, differs between the old and new file.
- A deleted function counts.
- Test files (LocAgent `is_test_file`) are dropped.

This reproduces Loc-Bench V1's own `edit_functions` on 550 of 560 rows and `added_functions` on 556 of 560
(`mine/validate_gold2.py`).

**Mining rules** (`mine/mine.py` stage 2, frozen before mining). Per repo, candidates are taken in salted order,
`sha256(salt + "\0" + repo + "#" + pr)`, and the first K that pass M1–G1 are kept:

- **M1:** exactly one closing issue in the same repo, created on or after the window start and no later than the merge, with a non-empty body;
- **M2:** ≤ 30 changed files;
- **D1:** the non-test diff touches at least one `.py` file;
- **D2:** the code patch applies at the PR's base, or failing that at the merge commit's first parent;
- **G1:** gold parses, with 1–10 edited functions in ≤ 5 files.

The sets differ as follows:

- **tune:** salt `ripwire-tune-v073`, K = 20, minus every PR or issue of fresh-253.
- **fresh sets:** K = 2.
- **dev:** taken from the first pair fetch (salt `fn074-pairs`, ≤ 60 per repo, ≤ 10 changed files, eval PRs excluded). It keeps
  a problem statement of 50+ characters. **No** M2/G1 size filter: 94.9% pass it, and `score_dev.py` reports that subset.
- **ext pairs:** top PyPI packages → canonical GitHub repos with Python share ≥ 0.8, excluding eval and SWE-bench repos. Then
  linked merged PRs with one closing issue and ≤ 10 files, ≤ 40 per repo (salt `fn074-ext-pairs`). Gold is computed from the
  diff plus the old files at base.

## The flow: dump → train → header → gate

`pipeline.py` drives each step and prints the produced hash next to the locked one. Put the data root outside the repository
(`export RIPWIRE_LEARNED_DATA=/path/to/learned-data`). The layout is at the top of `learned_paths.py`.

```bash
python3 bench/learned/pipeline.py verify                    # models -> headers byte for byte, lock and set hashes (the gate)
python3 bench/learned/pipeline.py mine --set tune --plan    # the miner commands; --run runs them (hours of GitHub API, your gh login)
python3 bench/learned/pipeline.py mine --set tune --rows $RIPWIRE_LEARNED_DATA/tune/rows_ripwire_tune_v073_2070.json
python3 bench/learned/pipeline.py ids --set tune --out $RIPWIRE_LEARNED_DATA/tune
# 1. dump: the binary writes its own features over the set (stage 2: one TSV per instance; the deep rows go to <out>_ext.json)
python3 bench/learned/pipeline.py dump --table stage2 --binary build/ripwire --ids tune_ids.txt --frozen $RIPWIRE_LEARNED_DATA/tune/frozen \
    --rows-name rows_czlll__Loc-Bench_V1_test_2070.json --n 2070 --out runs/tune_s2on --featdir runs/s2feat_tune
python3 bench/learned/pipeline.py dump --table ltr ... --featdir runs/ltrdump --npz lb560.npz --rows <rows.json>
# 2. train (locked learner settings by default; flags after `--` go to the trainer unchanged)
python3 bench/learned/pipeline.py train --table stage2 --featdir runs/s2feat_tune --ext runs/tune_s2on_ext.json --rows <tune rows> --out s2models
python3 bench/learned/pipeline.py train --table ltr --data lb560.npz --extra-data tune.npz --rows <lb560 rows> --extra-rows <tune rows> --out ltrmodel
# 3. cv: out-of-fold, offline (stage 2: replay each instance with its fold table; LTR: lcurve's repo-held-out CV)
python3 bench/learned/pipeline.py cv --table stage2 --off runs/tune_s2off --featdir runs/s2feat_tune --models s2models/models.json \
    --rows <tune rows> --ids tune_ids.txt --out s2cv.json
# 4. header: regenerate, then copy the model in and commit model, lock and header together
python3 bench/learned/pipeline.py header --table stage2 --model s2models/all.txt --out src/stage2model_gen.h
# 5. gate: build (dev build, never Release), then the table's gates and the suite
test/forstage2check.sh build/ripwire; test/forltrrerankcheck.sh build/ripwire; test/learnedreprocheck.sh
```

For the binary itself (`CLAUDE.md`):

- dump from a **clean, committed** build;
- never edit or switch branches while it builds;
- after any branch switch, use `--clean-first`.

### Reproduced from the locked data (2026-12-16)

| table | inputs | result |
|---|---|---|
| stage 2 | `s2feat_tune` (1,990 files, digest `b4f3089a…` = the lock's `dump_files_digest`), `tune_s2v3_on_ext.json` (`9f587adf…` = lock), tune rows (`7ac989b0…` = lock) | fold_0..4 and all.txt **byte-identical** to `models_sha256`. all.txt = `model.txt` = `68c6757e…`. The fixed-point and float orders differ in 0 of the top-20 places. |
| LTR | `lb560_v2.npz` (`0fda1d8d…` = lock), `tune_v2.npz` (`905643f2…` = lock) | `model.json` **byte-identical** (`dab4b18d…`). It needs `--note` with the training note (`pipeline.py` passes it; the lock's `train_cmd` omits it) and `COMPARE_ROWS` = the Loc-Bench rows. |
| both headers | the committed models | `src/ltrmodel_gen.h` and `src/stage2model_gen.h` regenerate byte for byte (`pipeline.py verify`). |

Both trainings ran through `pipeline.py train` with its defaults. Stage 2 takes about 2.5 min.

## How to measure

1. **Tune CV.** Train with `train.py` (stage 2 and `--given` write `models.json`, each instance mapped to its out-of-fold
   table). Score each instance with the table that never saw its repository:
   - offline with `replay/s2sim.py`, which matches the binary on 1,990/1,990 tune, 560/560 Loc-Bench and 2,906/2,906 dev;
   - or end to end with `EVAL_S2MODELS=models.json`.

   Pair against the shipped OOF tables, never against `all.txt` (in-sample).
2. **dev-A.** Train one table on all of tune; replay or run on dev-A; analyse freely, failures included (`dev/score_dev.py`
   buckets by how many gold names the issue spells).
3. **dev-B, one look.** Write the config (table hash, flags, metric, success rule) to a file **before** the dump. Run once and
   score once. Re-scoring the saved run for a CI is not a second look. Do not read dev-B's misses.
4. **Loc-Bench 560.** Run the harness unmodified (`eval/eval.py` over `bench/locbench/run_locbench.py`) and score with
   `eval/compare.py` / `eval/report.py`, which is LocAgent-exact. Report the full issue (`EVAL_QUERY_CHARS=1000000`, the owner's
   evaluated query since 2026-12-15) and also the 1,200-character prefix for continuity. Always print the SOTA row next to
   ripwire's own.

Comparing two runs:

```bash
COMPARE_ROWS=<rows.json> COMPARE_TUNE_IDS=<tuning ids> COMPARE_TUNE_LABEL=TUNE python3 bench/learned/eval/compare.py <base> <cand> <ids>
python3 bench/learned/eval/report.py --rows <rows.json> --run off=<p1> --run on=<p2> --pair on:off --ids <ids> [--md out.md]
```

## Inspecting a table

- **`--explain-model[=stage2|ltr]`** prints a compiled table as XML (`ripwire.explain_model/v1`): the source digest, the training
  note, the leaf scale, the neighbourhood, the switches, each feature with its meaning, node count and swing (`unused=1` when no
  node tests it), then every tree as `<if f= le=>` / `<else>`. Use it to check what shipped and which features a retrain dropped.
- **`--explain-rank[=all]`** works with `--for` / `--pack-task` and appends `<stage2_explain>`. For each row the pass scored it
  gives the exact learned score, the place before and after, and the three features that moved it most. The attribution is
  path-based and approximate per feature, and start + base + credits = the score. Bare, it shows the head plus every row that
  entered or left it; `=all` shows every row. On a routed `--for`, `ran="0"` says stage 2 did not run.

## Negative results

These were measured in fn073 (2026-12-15/16) and none was adopted. CIs are paired and repo-clustered as above. Do not repeat
them without a new signal.

**Stage 2: a wider pool (40 head rows, 10 files).**
- Pool coverage of "every gold function in the pool" rose 58.5% → 69.5%.
- Retrained: dev-A fn@10 +1.15 [+0.34, +1.95], multi all-gold@10 +1.89 [+0.71, +3.21].
- **dev-B (look B2): multi all-gold@10 +0.00 [−1.48, +1.52], fn@10 +0.20 [−0.82, +1.22].**
- The pool is necessary, not sufficient. On the 97 issues the wider pool newly completes, all-gold@10 goes 0 → 5.2%. The 22
  features cannot tell a partner in a less-leading file from its neighbours.
- Cost was about +2 ms per query.

**Stage 2: a set-completion objective.** Fifteen objective variants were tried: query weights, complete-pool, partner-pair,
last-gold, top-K boundary.
- None moved multi all-gold@10 with a CI lower bound > 0 on tune.
- The strongest, qa1+pw2, gave +0.85 [−0.32, +1.98] and cost fn@1 −1.55 [−2.53, −0.55].
- Depth 2–5, 50–300 trees and smaller leaves all stay within ±1 point. Do not spend more on objectives or capacity over these
  22 features.

**Wider pool + last-gold weight 3 (look B1, criterion frozen before the dump).**
- Tune: all-gold@20 +2.43 [+0.90, +4.03].
- dev-A: all-gold@10 +1.49 [+0.28, +2.75].
- **dev-B: multi all-gold@10 +0.51 [−0.98, +2.06]** (fails the frozen criterion). fn@5 +0.86 [+0.06, +1.67]; none-named fn@1
  −1.33 [−2.54, −0.23].
- Partners move up, but sets are not completed.

**Call-graph and co-edit features.**
- Nine graph partner features on the wide pool: all-gold@10 −0.74 [−1.86, +0.32].
- Staircase graph terms:
  - `body_anchor_hop`: −1.06 [−1.65, −0.53];
  - as 13 tree features: fn@10 +0.00 [−0.57, +0.60].
- Shared-field / dict-key / threaded-parameter edges as 9 features: +0.19 [−0.35, +0.73].
- Name-based adjacency re-describes what the lexical rank already ranks.

**A learned file stage.**
- It raises coverage: dev-A every-gold-file in the top 10 files +5.27 [+3.25, +7.18].
- But end to end, multi all-gold@10 is −0.42.
- It is not worth building until a function-level partner signal exists to rank what it brings in.

**Fine-tuned MiniLM-L-6 cross-encoder** (35,420 pairs, 1.14 epochs, 3.2 h on mps).
- Validation MRR 0.575 → 0.700, but BM25 on the same candidates scores 0.685: it mostly learned lexical match.
- As 4 stage-2 columns over the top 30: tune fn@10 +1.26 [+0.48, +2.09], below the +1.5 gate fixed beforehand, so **dev-B was
  not run**.
- Cost: 1.5 CPU-s per issue (fp32; int8 qnnpack is about 3× slower on this Mac).
- Inside the first reranker with no stage 2: −1.40 [−2.58, −0.23] against the shipped pair.
- Untested: a CE-aware first reranker followed by learned stage 2. It needs binary support.
- The ModernBERT fine-tune was never run. (The note's header still says INCOMPLETE; its body is the final state.)

**Off-the-shelf embeddings and cross-encoders** (tune CV only, optimistic: about 40 prior looks).

| scorer | as a LambdaMART feature | cost per issue |
|---|---|---|
| CodeRankEmbed | +1.06 [+0.10, +1.99] | 137M params; 1.9 s mps / 7.4 s CPU median |
| SweRankEmbed-Small | +1.21 [+0.34, +2.09] | additive form rejected on file@10; contamination with tune unchecked |
| gte-reranker-modernbert | +1.55 [+0.51, +2.49] | 2.4 s mps fp16, 54 s fp32 CPU; a 128-token cap keeps +1.40 at about 4.7 s |
| gte, int8 | −1.06 [−1.73, −0.41] vs its float twin | int8 rejected |
| static Model2Vec (potion, blink) | weight 0 in every fold | about 14 ms |
| off-the-shelf MiniLM | −0.39 | |

None fits a zero-dependency millisecond CLI, and none was taken to dev-B.

**Diff partners after the first edit.**
- They help the hand C_for blend: dev-B complete@10 +2.8 [+1.5, +4.2].
- They add **+0.0 [−1.4, +1.4]** to the learned `--given` (dev-A CV), whose body similarity already carries that signal. Not
  adopted for the learned table.
- Consensus over the top-k rows with no confirmation: dev-B fn@10 −0.07 [−0.65, +0.54].

**Learned `--given` sub-results (dev-A CV).**
- Task-text group: dropping it gains +0.7 [−0.9, +2.2].
- State features: ≈ +0.1.
- Depth 2–5 and 50–300 trees: within ±1.
- Removing body similarity: −3.8 [−6.5, −1.6]. This is the signal.
- **The row-1 confidence gate** (a GBDT predicting P(row 1 is gold), AUC 0.734) gave −0.34 [−0.82, +0.14] against no gate.
  Nested CV picks no gate in 5 of 5 folds. The partners' gold rate does not depend on P. No dev-B look was spent.

**Anchor-free partner insertion (census).** Two partners of row 1 were inserted at slots 6–7, chosen from 720 dev-A settings.
- dev-A fn@10 +1.28 [+0.58, +2.01].
- **dev-B −0.33 [−0.91, +0.24].** That was selection noise.
- Row 1 is gold about 41% of the time, and when it is not, every relation's lift is about 1.0.
- About three quarters of the "+11 to +14" `--given` claims is **pinning** the confirmed site (+8.64 fn@10), not finding partners.
- File-level co-change is anti-informative (lift 0.6).

**Commit-history BM25** (issue vs. the commit messages that touched each function).
- As a 23rd stage-2 feature: dev-B fn@10 +0.20 [−0.74, +1.10] (fn@5 +1.39 [+0.55, +2.31]).
- As a blend on the final order: dev-B +1.13 [+0.39, +1.87].
- It is not Loc-Bench-legal (the checkouts are depth 1). Fetching cost 11 GiB and the mapping took 3.8 h. Parked.

**Earlier.**
- Class-sibling insertion: −0.7 to −1.4.
- Call-graph hop-1 expansion: file@10 −0.77.
- Lookup tables of 16–32 cells: fn@10 −4 to −9.
- Reranking a deeper head (100/200 rows): no @10 gain.
- Dense embeddings fused by RRF: a loss or a tie.
- An issue-word → code-word association table: equal to the length baseline.
- LTR @10 gains kept growing with labels (+1.1 at 400, +2.1 at 800, +2.5 at 1,600). Stage 2's learning curve is flat: 4× the
  data buys about +0.7.

## Pitfalls

- **`compare.py` needs at least one multi-file issue.** On a sample where no issue has two or more gold files, the
  "multi-file all@10" bootstrap gets an empty list and raises `IndexError`. The copy keeps that behaviour (byte identity with the
  original); score a real set, or include one multi-file issue in a fixture, as `test/learnedreprocheck.sh` does.
- **Label leaks from asymmetric candidates.** The partner census computed relations (`pairs`) for every gold function but for
  non-gold rows only inside ripwire's top 50.
  - A 2-hop flag built from them fires on 20.5% of gold vs 0.0% of non-gold below rank 50. It inflated a baseline from +7.3 to
    +9.8.
  - The same shape: a word-set pickle that stored functions of gold files (a `goldx` term worth +0.92); deep rows past 300 in
    `_ext.json` being gold-file rows.
  - **Rule: compute every feature identically for every candidate, gold or not.** Dumping features from the binary enforces it.
- **The harness dropped `RIPWIRE_STAGE2_MODEL` after the first call.** Before 2026-12-16 `worker.py` popped a global table after
  one `--for` call, so every later call ran the hand blend. The Loc-Bench "learned" runs were in fact hand-blend runs. The worker
  copied here restores it after each call. Still pass tables per instance with **`EVAL_S2MODELS`**, and confirm an arm ran its
  config: the replay's `--check` agrees with the binary.
- **Dumps from a build with uncommitted changes.** The stage-2 and `--given` locks were dumped by `.dirty` builds. Both were later
  re-dumped from the committed binary: byte-identical on 1,990/1,990 for stage 2, 37/37 sampled for `--given`. Re-dump from a
  clean commit before you lock, and record `--version` in the lock.
- **Feature drift caught by re-dumping: the dotted-name `leafName`** (commit `6131c90ed`).
  - The stage-2 table was trained on dumps from a dirty build whose name signals read a symbol's **leaf**. The committed code read
    the full name instead.
  - Re-dumping tune from the committed code matched 1,988 of 1,990 files. The two that differed moved only `family`, for example
    0.4551196 → 0 for a dotted `webpackDevServer.config` anchor.
  - The fix restored the leaf rule: the part after the last `.` or `:`, with quotes kept and `#` not a separator. Arm N of
    `test/forstage2check.sh` pins it.
  - A table trained on one feature definition and served under another is wrong without any error. `gen_header.py` and the
    `static_assert` pin the feature **names and order**, not their meaning. Only a re-dump compared file for file catches drift.
- **`sizeof` drift from building across branch switches** (`CLAUDE.md`). Objects compiled before and after a header change can
  link into one binary. The symptoms are fake ASan reports whose region is a multiple of the old `sizeof`, or `length_error`.
  Dumps from such a binary are garbage. After any branch switch, build with `--clean-first`, and check `--doctor`'s `layout` row.
- **Query length.** Tune dumps used 1,200-character queries; dev and the current evaluation use the full issue. 12.6% of tune
  issues name a gold function only after the cut. Keep train and eval at the same length, or say which you mixed.
- **Prose vs code fold rules** (`fn073-cv` uses the whole integer, `ltr-cv` the first byte); see "Folds and splits".
- **In-sample baselines.** `all.txt` has seen every tune repository.
- **Selection noise.** A grid over dev-A finds +1 point that dev-B does not confirm.
- **Simulation bias.** A sub-pool simulated inside a wider dump costs about −0.5 fn@10 against the real dump. A simulated first
  edit is an upper bound. Python re-implementations of binary features must be re-dumped from the binary before porting.
- **Never `exec` a harness that reassigns globals your script uses.** One clobbered `feats_tune.pkl` for 15 minutes.
- **The LTR lock's `dump_files_digest`** (`0af7427c…`) matches neither surviving dump directory under the stage-2 rule. The
  `.npz` hashes do match, and the table reproduces from them, so treat the npz as the LTR's verifiable root.

## Multi-language: the next use of this package

Every table is trained on Python issues only.

**The non-Python no-harm screen.** The tools are `multilang/mine_multiswe.py` and `run_multiswe_screen.py`, run on Multi-SWE-bench
revision `56ff018c04a38e27ada1e9d0a6d5839a51f88f0d`, 50 per language. The screen asks whether the Python-trained passes hurt
C, C++, Go, Java, JS, TS or Rust. It does not train anything.

**The plan: one pooled table, not one per language.**

1. **Data.** Run the pair miner per language family (the `pairs/ext` stages):
   - swap the PyPI seed for each ecosystem's package index;
   - gold the function spans with **ripwire's own index** (`run_multiswe_screen.py`'s outermost fn/method span rule), not
     Python `ast`;
   - keep `is_test_file` and the eval-repo exclusion.
2. **Features.** Keep the dumps language-neutral, as they already are, and add one **language-family feature** (a small integer
   per family), so the trees can split on it where a language behaves differently. Bump the dump schema when you add it.
3. **Hold-out.** **Multi-SWE-bench repositories are held out of training**, by repo name, the same way the 500 eval repos are.
   They are the non-Python evaluation. Build a sealed non-Python fresh set the way fresh3 was built (new salt, repo walk,
   commitment only) before the final claim.
4. **Folds.** Repo-grouped `fn073-cv`-style folds over the pooled set, stratified so every fold holds every family.
5. **Bar.** No family may get worse (no-harm per family, repo-clustered). The pooled table must beat the Python-only one on the
   pooled dev look and match it on Python's Loc-Bench.

## Multi-language training pairs

Step 1 of the plan above, mined 2026-12-16..17 for Java, TypeScript, JavaScript, Go, Rust, C, C++, C# and Ruby. Nothing is
trained from them yet. The code is `multilang/ml_*.py`, `multilang/spangold.py` and `multilang/ml_run.sh`. The bulk data lives
outside the repository (`LEARNED_MULTILANG`, default `<data root>/multilang`). The committed `multilang/locks/<lang>.json` pin it
by count and sha256. `pipeline.py mine --table ml --lock` re-derives a lock and compares it.

**Held out, by repo name under any owner.** `multilang/EXCLUDE.json` has 587 entries and its own sha256. It covers:
- every Multi-SWE-bench repo (revision `56ff018c…`);
- the sealed 213-task set (by repo name only);
- the Python sets' union in `sets/SETS.json` (Loc-Bench, tune, dev, fresh2, fresh3).

The 3,293 Python mined-pair repos may be reused; each lock records the overlap. SWE-bench Multilingual is **not** in the list.

**Repos.** A GitHub search per language: `stars:>=300`, pushed since 2026-09-01, not archived or a fork, at most 250 MB, and
not a list, docs or tutorial repo by name or description. Repos are taken in a salted sha256 order and capped at 60 per
language.

**Pairs.** These are the `pairs/ext` candidate and diff rules:
- a merged PR that closes a linked issue;
- an issue of at least 100 characters;
- at most 30 files changed;
- 12 pairs per repo, in salted order.

A PR is dropped when it is doc- or config-only, or when it changes no non-test file of the language.

**Gold.** This is `spangold.py`, the same rule for every language. Each changed base line maps to the outermost `fn`/`method`
span in ripwire's own index:
- a removed line counts as changed;
- for a pure insertion, the base lines on either side of it count.

The span runs from the row line in `--format=candidates` to `e=` in `--defs`. An insertion between two functions maps to
nothing, so added functions are never gold, and test files are never gold. An issue is dropped when it has no gold span or
more than 20.

Two details matter when you read the labels:
- **Java ids are bare method names.** Overloads share one id, so match a gold row to a candidate by `(path, line)` from
  `gold_spans`, not by id.
- **`--defs` shows 16 rows per name unless `--limit` widens it.** Dumps written before commit `2bb9f04f9` read it through that
  window. A name binding more than 16 definitions, such as a header prototype tied to every amalgamation copy or 17 or more
  same-file overloads, lost its later rows, sometimes the file's own row. Those dumps lack `gold_defs_window`. The later ones
  carry `gold_defs_window="all"` and `gold_stat.w16_gold_differs`, which records whether the old window would have changed
  their gold. Affected: all of Java, TS, JS, Go and Rust, and the first 425 C pairs. Measured on the 1,863 usable issues dumped
  with `--limit` (152 C, all of C++, C# and Ruby), the window would have changed the gold of 6: 1 in C (a cesanta/mongoose
  header edit), 5 in C++. Each lock's `defs_window`
  carries the counts, and every row carries `gold_defs_window`.

**Splits.** `split_of(repo)` is `sha256("ripwire-ml-v1\0" + lower(repo)) % 10`:
- 0–5 → tune;
- 6–7 → dev-A;
- 8–9 → dev-B.

The splits are repo-disjoint within each language. Multi-SWE-bench stays the external test.

**Dumps, per usable issue.** Each issue is dumped at two queries: `q1200` (title + body, whitespace collapsed, cut to 1,200
chars, the Loc-Bench canon) and `qfull` (no cut). The binary is `stage2_829` (`built_from=829ac8c7b`).
- LTR features: `RIPWIRE_LTR=0 RIPWIRE_STAGE2=0`, gzipped.
- Stage-2 features: the default run.
- A deep `--top-k=1000000000` run for the extended rows.
- `--given` features: `ripwire_dump` from `bench/given`, for issues with two or more gold functions.

Each checkout is shallow-fetched at its base commit and deleted after its dumps.

**File facts.** These cover every repo of TS, JS, Go, Rust, C, C++, C# and Ruby, and 11 of the 59 Java repos (the rest had been
deleted before facts were added). There is one
`facts/<owner__name>.tsv.gz` per repo, written at its first pair that reaches the deep run, with one row per indexed file:
- path, language and size in bytes;
- the number of definitions;
- how many of those names are also defined in another file;
- the top-level directory and the package/directory key.

They come from that run's own candidate rows, with no second parser. The lock lists the repos without facts, and counts under
`at_unrecorded` any repo whose facts file exists but whose base commit no dump recorded (a pair wrote the file, then failed).

**Counts** are in `multilang/locks/<lang>.json` under `usable`, `splits` and `given`. They are not copied here, so they cannot go
stale.

## Pooled multi-language retrain (stage 2)

One stage-2 table trained on every language at once. The code is `bench/stage2/pooled/`; the table is
`bench/stage2/model_pooled.txt`, opt-in (`RIPWIRE_STAGE2_MODEL=bench/stage2/model_pooled.txt`), and its lock is
`bench/stage2/pooled/DATA_LOCK.json`. `bench/stage2/README.md` ("Pooled multi-language table") has the decision and the per-language
dev-B table. Every command below ran on 2026-12-17; its numbers sit next to it.

**Data.** No new mining. The scripts read:
- the nine mined languages of "Multi-language training pairs" above (`multilang/locks/<lang>.json`; splits `ripwire-ml-v1`:
  tune / dev-A / dev-B by repository), through each issue's `qfull` dump: `dump/<iid>.json` (the stage-2-off order, run B, and the
  canonical names) and `feat/s2_qfull/<file>` (the binary's own stage-2 features, `stage2_829`);
- Python's full-issue stage-2 dumps from `bench/stage2/README.md` "Measured: full-issue queries": tune (`s2feat_tune_full` with the
  null-table run `ltrfull_tune_full_s2null_ext.json`) and dev (`s2feat_dev_old`, `dev_full_old_off_ext.json`, split into dev-A /
  dev-B by the research id lists), written by `stage2_v4` (`0.7.2-dev.1+g2c715bc06.dirty`, sha256 in the lock).

Training reads **tune only**; dev-A chooses everything (tree count, variant); dev-B was read once, for the screen; Multi-SWE-bench,
fresh2, fresh3 and GA3 are never read. `pooled/DATA_LOCK.json` holds the sha256 of every rows file, id list and spans file, and the
digest (this file's `dump_files_digest` rule) of every dump and feature file the tune and dev-A splits read, per language.

**Where the data is.** `pool_data.py` resolves paths through `learned_paths.py`: `RIPWIRE_LEARNED_DATA` (tune rows, the clone pool),
`LEARNED_MULTILANG` (the mined languages), `LEARNED_FN073` (the Python stage-2 research layout: `ltrfull/`, `runs/`,
`devset/frozen/datasets/`) and `POOL_WORK` (this package's caches and outputs, default `$LEARNED_FN073/pooled`).

```bash
cd bench/stage2/pooled
# 1. instances and spans (caches under POOL_WORK; Python spans read the clone pool with git cat-file only)
python3 pool_data.py c cpp csharp go java js ruby rust ts python:tune python:dev
python3 pool_spans.py c cpp csharp go java js ruby rust ts python:tune python:dev
#    span coverage of the neighbourhood rows: TS 34.5 % (the LTR dump's pool) ... Ruby 98.5 %; Python 92.6 % tune, 95.7 % dev
# 2. the shipped table against stage 2 off (step 1 of the brief), per language
python3 baseline.py ../model.txt devB > baseline_shipped.md
#    dev-B, nine languages: fn@1 +3.22, fn@5 +2.22, fn@10 +2.52; Python dev-A: fn@1 +6.14, fn@10 +3.38
# 3. variants on tune, chosen on dev-A (the objective: the mean over the ten languages of (fn@5 + fn@10) / 2, gain over stage 2 off)
python3 train_pool.py $POOL_WORK/models/nt_d3.txt --trees=350 --depth=3 --minleaf=50 --lr=0.1 \
    --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files
#    -> 175 trees, objective +4.74 = bench/stage2/model_pooled.txt (sha256 40a34b5f...); every other variant: step 7
bash families.sh $POOL_WORK/models                # variant (c), one table per family: dev-A macro +3.76 (fam_*.json)
# 4. the one dev-B look (frozen first: SCREEN_FROZEN.json) and Python dev-A, against the shipped table and stage 2 off
python3 screen.py devB,devA ../model.txt $POOL_WORK/models/nt_d3.txt:nest,twin --json=$POOL_WORK/screen_devB.json > $POOL_WORK/screen_devB.md
# 5. five-fold repository CV over tune + dev-A (no dev-B), each fold scored by tables fit without its repositories
python3 cv_pool.py $POOL_WORK/cv_nt.json nt=nest,twin@175 > $POOL_WORK/cv_nt.md
#    nine languages vs the shipped table: fn@1 +1.92 [+0.98, +2.79], fn@5 +1.49 [+0.90, +2.10], fn@10 +1.44 [+0.84, +2.01]
# 6. the table, the lock, the header check, the port's parity
cp $POOL_WORK/models/nt_d3.txt ../model_pooled.txt
python3 lock.py ../model_pooled.txt $POOL_WORK/models/nt_d3.json DATA_LOCK.json
python3 ../gen_header.py ../model_pooled.txt /tmp/stage2model_pooled_gen.h   # validates; making it the default = writing src/stage2model_gen.h
python3 parity.py ../../../build/ripwire "<an issue of 200+ characters>" <repo>...   # the binary's 8 columns = pool_feats.py's, every row
# 7. every fit with its exact command and dev-A result
python3 variants.py $POOL_WORK/models
```

**Reproduce the table from the locked inputs.** `pipeline.py train --table pooled --out DIR --work EMPTYDIR` rebuilds the instance
caches and spans from the raw files into `EMPTYDIR`, prints every input digest against the lock, refits with the lock's options and
prints the table's sha256 against `table_sha256`. The fit is deterministic (no random draw unless `--ff` or `--frac` is given, and
both are seeded). `test/learnedreprocheck.sh` arm (p) checks the committed table against its lock on every run; arm (r) runs this
rebuild when `RIPWIRE_POOLED_REPRO=1`. Run on 2026-12-17 (`RIPWIRE_POOLED_REPRO=1 test/learnedreprocheck.sh build/ripwire`, an empty work directory): PASS. 129 input digests and
the table (`40a34b5f…`) match the lock.

**Memory.** One `train_pool.py` fit of the table peaks at 5.8 GB RSS and takes 109 s (`/usr/bin/time -l`, 2026-12-17): 3.2 GB of loaded
instances, the dev-A and training matrices, then the trees. `pool_fit.fit` releases the feature caches once the training matrix holds
them, and it collects after each tree. Without that, the garbage the tree builder leaves in reference cycles grew by about 0.2 GB a tree:
an 80-tree depth-4 probe reached 16.7 GB. The fitted trees are the same either way; the refit is byte-identical, `40a34b5f…`. Run fits
one at a time (`SCALING_JOBS=1`) on a machine with less than about 16 GB free.

**Variants (dev-A, gain over stage 2 off; `variants.py`).**

| fit | command (after `train_pool.py OUT.txt`) | trees | dev-A objective | macro fn@1 | macro fn@10 |
|---|---|---|---|---|---|
| a_pool_d3 | `--trees=400 --depth=3 --minleaf=50 --lr=0.1` | 125 | +3.65 | +3.89 | +3.61 |
| b_all2_d3 | `--trees=400 --depth=3 --minleaf=50 --lr=0.1 --extra=fam_py,fam_c,fam_java,fam_cs,fam_go,fam_rust,fam_js,fam_ts,fam_ruby,kind_method,kind_fn,is_test,is_docs,is_vendored_path,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files,nested,n_inner` | 225 | +4.76 | +4.78 | +4.68 |
| b_all_d3 | `--trees=400 --depth=3 --minleaf=50 --lr=0.1 --extra=fam_py,fam_c,fam_java,fam_cs,fam_go,fam_rust,fam_js,fam_ts,fam_ruby,kind_method,kind_fn,is_test,is_docs,is_vendored_path,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files` | 250 | +3.84 | +3.58 | +3.39 |
| b_fkpt_d4 | `--trees=400 --depth=4 --minleaf=50 --lr=0.1 --extra=fam_py,fam_c,fam_java,fam_cs,fam_go,fam_rust,fam_js,fam_ts,fam_ruby,kind_method,kind_fn,is_test,is_docs,is_vendored_path,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files` | 200 | +3.84 | +4.11 | +3.90 |
| b_nofam_d3 | `--trees=400 --depth=3 --minleaf=50 --lr=0.1 --extra=kind_method,kind_fn,is_test,is_docs,is_vendored_path,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files` | 200 | +3.71 | +4.03 | +3.72 |
| fam_c_cpp | `--trees=300 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files --family=c,cpp` | 100 | +2.92 | +7.16 | +3.23 |
| fam_go_rust | `--trees=300 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files --family=go,rust` | 75 | +3.20 | +3.85 | +3.37 |
| fam_java_csharp | `--trees=300 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files --family=java,csharp` | 75 | +3.49 | +7.21 | +2.70 |
| fam_js_ts | `--trees=300 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files --family=js,ts` | 100 | +4.11 | +0.19 | +4.57 |
| fam_python | `--trees=300 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files --family=python` | 200 | +4.32 | +7.77 | +4.66 |
| fam_ruby | `--trees=300 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files --family=ruby` | 25 | +5.84 | +1.30 | +6.49 |
| n_d3 | `--trees=350 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner` | 100 | +4.52 | +4.85 | +4.28 |
| nf_d3 | `--trees=350 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,fam_py,fam_c,fam_java,fam_cs,fam_go,fam_rust,fam_js,fam_ts,fam_ruby` | 75 | +4.37 | +4.96 | +4.13 |
| nt_d3 | `--trees=350 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files` | 175 | +4.74 | +5.22 | +4.79 |
| nt_d3_repro | `--trees=175 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files` | 175 | +4.74 | +5.22 | +4.79 |
| nt_d4 | `--trees=300 --depth=4 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files` | 100 | +4.42 | +5.04 | +4.14 |
| nt_lr05 | `--trees=500 --depth=3 --minleaf=50 --lr=0.05 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files` | 375 | +4.70 | +4.54 | +4.22 |
| nt_pyw05 | `--trees=300 --depth=3 --minleaf=50 --lr=0.1 --pyw=0.5 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files` | 250 | +4.59 | +4.63 | +4.54 |
| nt_pyw2 | `--trees=300 --depth=3 --minleaf=50 --lr=0.1 --pyw=2.0 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files` | 250 | +4.78 | +5.17 | +4.60 |
| ntfk_d3 | `--trees=350 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files,fam_py,fam_c,fam_java,fam_cs,fam_go,fam_rust,fam_js,fam_ts,fam_ruby,kind_method,kind_fn` | 125 | +4.54 | +4.81 | +4.17 |
| nts_d3 | `--trees=350 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files,size_log` | 350 | +4.77 | +4.57 | +4.75 |
| ntsf_d3 | `--trees=350 --depth=3 --minleaf=50 --lr=0.1 --extra=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files,size_log,fam_py,fam_c,fam_java,fam_cs,fam_go,fam_rust,fam_js,fam_ts,fam_ruby` | 250 | +4.86 | +3.97 | +4.58 |

The macro columns are means over the ten languages (a `fam_*` fit: over its own languages only, so its objective is not comparable to the pooled rows). `nt_d3_repro` is the 175-tree refit of `nt_d3`; it is byte-identical to `model_pooled.txt`. `b_all2_d3` (+4.76) is `nt_d3` plus the family, kind and path flags. It ties `nt_d3` on the objective and has more columns, so the smaller table was kept.

**A learned size weight** (asked after the within-file stage found that a fixed w × ln(1 + body lines) prior helps fn@1 in five
languages and hurts Python). The vector already carries size as `sizebucket` = min(6, ⌊log₂(1 + body lines)⌋): a capped log₂, so
every function of 63 lines or more looks the same (2–10 % of rows per language). `size_log` = ln(1 + `Symbol::loc`) where
`pool_spans.py` knows the span, else the bucket's midpoint (span known for 25 % of TS rows, 71–99 % elsewhere):

```bash
NT=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files
python3 train_pool.py $POOL_WORK/models/nts_d3.txt  --trees=350 --depth=3 --minleaf=50 --lr=0.1 --extra=$NT,size_log
python3 train_pool.py $POOL_WORK/models/ntsf_d3.txt --trees=350 --depth=3 --minleaf=50 --lr=0.1 --extra=$NT,size_log,fam_py,fam_c,fam_java,fam_cs,fam_go,fam_rust,fam_js,fam_ts,fam_ruby
python3 cv_pool.py $POOL_WORK/cv_size.json nt=$NT@175 nts=$NT,size_log@350 ntsf=$NT,size_log,fam@250 > $POOL_WORK/cv_size.md
```

| fit | dev-A objective | macro fn@1 | macro fn@10 | 5-fold CV vs `nt`, nine languages: fn@1 / fn@5 / fn@10 (95 % CI) |
|---|---|---|---|---|
| `nt` (the table) | +4.74 | +5.22 | +4.79 | – |
| `nts` = `nt` + `size_log` | +4.77 | +4.57 | +4.75 | −0.08 [−0.76, +0.61] / +0.10 [−0.41, +0.63] / +0.18 [−0.29, +0.65] |
| `ntsf` = `nts` + family one-hot (a per-family size weight) | +4.86 | +3.97 | +4.58 | +0.46 [−0.18, +1.12] / −0.15 [−0.62, +0.30] / +0.31 [−0.08, +0.71] |

The learner uses `size_log` heavily (169 splits in `nts`, against 33 for `sizebucket`), but neither fit beats `nt`. On dev-A, fn@1
falls in C (+6.4 → +4.0), Go (+4.7 → +2.3) and JS (0.0 → −1.7). In CV, every nine-language interval contains zero, and no language
moves significantly on fn@1, fn@5 or fn@10. Five intervals end exactly at zero, in both directions: `nts` Rust fn@5 +1.31 [+0.00, +2.59];
`ntsf` C++ fn@1 +1.87 [+0.00, +3.83], Rust fn@5 +1.53 [+0.00, +3.01], Rust fn@10 −0.88 [−1.94, +0.00] and TS fn@5 −1.22 [−2.66, +0.00]. The pooled ranker already has the size signal it can use: `sizebucket` plus the cover and place columns. A
learned ln(1 + body lines) is not added. A fixed per-language prior outside the table (the within-file stage's rule) is a separate
question.

**How far it can go** (tune → dev-A only):

```bash
bash scaling.sh $POOL_WORK/scaling          # data curve (12.5 / 25 / 50 % of tune repositories x 3 draws, 100 %) and capacity sweep
R=$(git rev-parse --show-toplevel)   # walkbench: the binary's own loader and stage2Predict, timed alone (a dev build supplies build/generated)
c++ -std=gnu++23 -O2 -I$R/src -I$R/src/infra -I$R/third_party -I$R/build/generated -I$R/third_party/deps/tree_sitter/lib/include -o walkbench walkbench.cpp
bash walkdumps.sh ../../../build/ripwire <timing corpora dir> $POOL_WORK/walkdumps   # 36 queries: 12 repositories x 3 fixed tasks
python3 scaling_report.py $POOL_WORK/scaling ./walkbench $POOL_WORK/walkdumps/*.tsv   # scaling.md, scaling.json, data_curve.svg
python3 ceiling.py --split=devA --json=$POOL_WORK/ceiling_devA.json
```

**Data curve (dev-A, gain over stage 2 off; mean of the repo draws, [min, max])**

| tune share | training issues | objective | python fn@1 / fn@10 | mined fn@1 / fn@10 | c fn@1 / fn@10 | cpp fn@1 / fn@10 | csharp fn@1 / fn@10 | go fn@1 / fn@10 | java fn@1 / fn@10 | js fn@1 / fn@10 | ruby fn@1 / fn@10 | rust fn@1 / fn@10 | ts fn@1 / fn@10 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 12.5% (3 draws) | 534 | +3.50 [+2.97, +3.97] | +5.4 / +3.8 | +3.3 / +3.5 | +3.2 / +1.6 | +6.0 / +4.1 | +8.4 / +3.5 | +5.8 / +2.7 | +0.3 / +3.6 | -0.6 / +3.4 | -0.4 / +4.5 | +6.8 / +2.8 | +0.0 / +5.0 |
| 25% (3 draws) | 1008 | +3.81 [+3.58, +4.19] | +6.8 / +3.6 | +2.8 / +3.6 | +2.9 / +1.3 | +5.7 / +5.0 | +10.8 / +4.8 | +0.4 / +3.1 | +3.6 / +4.2 | -2.3 / +4.0 | -1.5 / +3.7 | +5.4 / +2.3 | +0.5 / +4.0 |
| 50% (3 draws) | 1953 | +4.41 [+4.19, +4.57] | +7.1 / +4.0 | +4.0 / +4.6 | +4.3 / +2.1 | +8.2 / +6.3 | +10.1 / +4.4 | +0.4 / +4.3 | +3.6 / +4.8 | -1.1 / +5.2 | -0.4 / +5.0 | +7.2 / +3.3 | +4.2 / +5.8 |
| 100% (1 draw) | 3860 | +4.74 [+4.74, +4.74] | +7.3 / +4.1 | +5.0 / +4.9 | +6.4 / +1.6 | +6.6 / +6.6 | +10.8 / +4.5 | +4.7 / +3.5 | +4.5 / +5.4 | +0.0 / +5.2 | -1.3 / +6.5 | +7.7 / +4.2 | +5.6 / +6.3 |

**Gain per doubling, 50 % → 100 %** (points): objective +0.33; python fn@1 +0.23, fn@10 +0.16; mined fn@1 +0.95, fn@10 +0.30

**Capacity sweep (100 % of tune; dev-A objective, gain over stage 2 off; stopped after 300 trees without a dev-A gain)**

| depth | feature share | fitted | best within 100 / 300 / 1,000 / 3,000 trees | chosen | Python fn@10 | mined fn@10 | mined fn@1 | chosen table: header KB, walk µs/query | largest prefix: trees, header KB, walk µs/query |
|---|---|---|---|---|---|---|---|---|---|
| 3 | 1 | 500 | +4.44 / +4.72 / = +4.72 / = +4.72 | 200 (+4.72) | +4.32 | +4.80 | +5.15 | 54, 69 | 300, 81, 102 |
| 4 | 1 | 400 | +4.42 / +4.42 / = +4.42 / = +4.42 | 100 (+4.42) | +4.12 | +4.14 | +4.91 | 55, 54 | 300, 163, 159 |
| 4 | 0.5 | 550 | +4.32 / +4.62 / = +4.62 / = +4.62 | 250 (+4.62) | +4.59 | +4.54 | +4.28 | 136, 139 | 300, 162, 170 |
| 6 | 1 | 450 | +4.19 / +4.28 / = +4.28 / = +4.28 | 150 (+4.28) | +3.51 | +4.46 | +3.96 | 283, 166 | 300, 583, 357 |

`= x` under a budget: the fit stopped before it (no dev-A gain for 300 trees), so that budget's early stop is the same table. Walk time: walkbench.cpp (the binary's stage2Predict walk), minimum of 200 repeats per query, median over 36 queries of the binary's own v2 dumps (median 156 rows per query).

![dev-A fn@1 and fn@10 against training issues, per language](../stage2/pooled/data_curve.svg) (`bench/stage2/pooled/data_curve.svg`)

**Reading it.**
- **More data still helps, but slowly.** Doubling the tune pool from 50 % to 100 % added +0.33 to the objective: +0.30 fn@10 and
  +0.95 fn@1 on the mined languages, +0.16 / +0.23 on Python. Earlier doublings added +0.31 (12.5 → 25 %) and +0.60 (25 → 50 %).
  With the draws spreading ±0.2–0.5 at 50 % and below, the per-doubling gain is noisy, not clearly shrinking. Extrapolating, a second
  full tune pool (about 3,900 more mined issues) would buy roughly +0.3: a mining job, not a modelling one.
- **No more capacity.** Every deeper or longer fit is below the 175-tree, depth-3 table (+4.74). Depth 3 read every 50 trees peaks
  at 200 (+4.72); the table's 175 comes from reading every 25. Depth 4 peaks at 100 (+4.42), depth 6 at 150 (+4.28), and depth 4 on a half feature share at 250 (+4.62). None
  improves for 300 trees after its peak, so the 1,000- and 3,000-tree budgets are the same tables. The table is data-bound, not
  capacity-bound.
- **The walk costs nothing that matters.** The shipped `model_pooled.txt` (175 trees, 33.7 KB as text, 47 KB as a generated header)
  walks 156 rows in a median of 60 µs; the Python table (100 trees) takes 35 µs. The largest table here (depth 6, 300 trees,
  583 KB) takes 357 µs. A cold `--for` is seconds of parsing.

**Ceiling** (dev-A, % of issues; `ceiling.py`): how many issues can have every gold function in the top 10 after a promote-only
reorder of the stage-2 block, and how many have every gold function within the first K distinct functions of the stage-2-off order.

| language | devA issues | distinct fns in the off order (median) | block (stage 2) | top@10 | top@50 | top@100 | top@200 |
|---|---|---|---|---|---|---|---|
| python | 1481 | 863 | 70.6 | 43.3 | 56.9 | 63.9 | 68.6 |
| c | 125 | 196 | 68.0 | 44.8 | 52.0 | 59.2 | 66.4 |
| cpp | 106 | 190 | 51.9 | 36.8 | 50.0 | 59.4 | 66.0 |
| csharp | 222 | 188 | 47.3 | 28.8 | 42.8 | 50.9 | 55.4 |
| go | 86 | 200 | 68.6 | 50.0 | 65.1 | 75.6 | 80.2 |
| java | 111 | 188 | 40.5 | 31.5 | 45.9 | 50.5 | 56.8 |
| js | 58 | 199 | 67.2 | 48.3 | 58.6 | 69.0 | 75.9 |
| ruby | 154 | 199 | 62.3 | 42.2 | 53.9 | 69.5 | 74.7 |
| rust | 143 | 199 | 43.4 | 29.4 | 39.2 | 46.2 | 50.3 |
| ts | 126 | 198 | 68.3 | 58.7 | 72.2 | 80.2 | 83.3 |

The block bounds what any stage-2 reorder can reach: 40–71 %. Already in the top 10 with stage 2 off: 29–59 %. So a perfect stage 2
could add 9–10 points (Java, TS) to 27 points (Python), against the table's measured +1.6 to +6.6 fn@10. In C and Python, the block already
covers about as many issues as the top 200. In Java, C++, TS and Ruby, the top 200 holds 12–16 points more than the block. That
headroom belongs to the first pass (or a wider block), not to a better stage-2 table. The mined languages' top@200 is also capped by
their dumps: each exports 200 rows, about 200 distinct functions.

## Pooled multi-language retrain (first-pass LTR)

The first-pass rerank (`src/forltrrerank.h`) trained on every language at once. The code is `bench/ltr/pooled/`, and it shares the
learner and the bootstrap with the stage-2 package (`pool_fit.fit` with `FitCfg( gains=(0,1,3), init_feature=rank_log, init_weight=-2 )`;
`pool_eval.paired`). Every command below ran on 2026-12-17.

**What the pass can move.** It re-sorts the first R rows of positive score among themselves (R = `kLtrRerankRows`, 50 in the shipped
table), at tasks of 200+ bytes. Rows past R keep their places, so at R = 50 the sets in the first 50, 100 and 200 rows cannot change.
More gold in those ranges needs a wider R, which is what this section tests.

**Data.** No new dump. The binary's own LTR feature dumps, written with the first pass off (`RIPWIRE_LTR=0`, schema `ripwire.ltr_features/v2`):
- the nine mined languages' `feat/ltr_qfull` (the `q1200` file where both queries are the same), splits `ripwire-ml-v1`;
- Python's research tune set, `ltrfull/dump_tune` (2,070 issues, the full issue as the query; `build_dataset.py`'s file key);
- Python round 2 (`LEARNED_MULTILANG_PY`: `python_tune` 1,052 issues / 119 repos, lock sha256 `adcaa5bd…`; `python_devA` 152 / 19, lock
  `f3ae7fcb…`; repos disjoint from every other Python set). Its dev-B is read only by the one dev-B look.

Python's research tune set has no full-pool dev dump, so Python is measured by repository folds (`ltr_cv.py`) and on round 2's dev-A.

```bash
cd bench/ltr/pooled
# 1. instances: the first 200 rows of each pool in rank order, graded labels (2 gold function, 1 gold-file row), every gold function's
#    pool position (POOL_WORK/ltr/inst_<lang>.pkl, 0.5 GB in all)
python3 ltr_data.py c cpp csharp go java js ruby rust ts python py2
#    every gold function in the pool: c 441/518, cpp 477/583, csharp 504/623, go 564/607, java 462/550, js 404/447, ruby 482/505,
#    rust 417/519, ts 454/532; python 1903/2069; py2 1099/1204
# 2. the shipped table against the pass off (dev-A, nine mined languages)
python3 ltr_screen.py devA off ../model.json > $POOL_WORK/ltr/out/baseline_devA.md
```

**Replay parity.** `ltr_eval.py` reproduces the binary: its fixed-point scores equal a scalar port of `ltrPredict` on 3,600 of 3,600 rows,
and the re-sorted head equals the binary's own run-B order on 358 of 360 mined issues (40 per language). One of the other two has a
task under 200 bytes, so the pass never ran. In the other, a later output pass swapped a docs row at place 50.

**The shipped (Python-trained) table on the mined languages**, dev-A, gain over the pass off:

| set | fn@10 | block | complete@50 / 100 / 200 |
|---|---|---|---|
| nine languages (1,130) | +2.39 [+1.18, +3.65] | +2.30 [+0.88, +3.88] | 0 / 0 / 0 (R = 50 cannot move them) |
| largest block gains | Rust +7.69 [+1.52, +15.06], C++ +4.72, C# +2.70 [+0.43, +5.19] | | |

**Pooled fits** (tune of every language, language-equal weights; chosen on the dev-A objective, the mean over the nine mined languages
of (fn@10 + block) / 2):

```bash
python3 ltr_train.py $POOL_WORK/ltr/models/p_R50.json  --R=50  --trees=800  --patience=200   # 650 trees, +4.11
python3 ltr_train.py $POOL_WORK/ltr/models/p_R50_long.json --R=50 --trees=1600 --patience=300   # stopped at 950: the same 650-tree table
python3 ltr_train.py $POOL_WORK/ltr/models/p_R100.json --R=100 --trees=1600 --patience=300   # 825 trees, +4.21
python3 ltr_train.py $POOL_WORK/ltr/models/p_R200.json --R=200 --trees=800  --patience=200   # 800 (the cap), +3.42
```

The shipped table scores +2.17 on the same objective. A fit peaks at 1.3 GB (R = 50), 2.3 GB (R = 100) or 4.4 GB (R = 200).

**A deeper head does not pay** (the earlier Python-only result, "reranking a deeper head: no @10 gain", holds for every language).
`ltr_moves.py devA A.json B.json` counts, per issue, the gold that enters and leaves the first 10 distinct ids:

| nine languages, dev-A | fn@10 | gold in from ranks ≤ 50 / past 50 | gold out | rows past rank 50 in the top 10 (per issue), non-gold |
|---|---|---|---|---|
| R = 50 → R = 200 | 41.3 → 40.7 | 19 / 55 | 100 | 1.60, 97 % non-gold |
| R = 50 → R = 100 | 41.3 → 41.7 | 17 / 53 | 78 | 1.46, 97 % non-gold |

R = 100 against R = 50 (`ltr_screen.py devA p_R50.json p_R100.json`): fn@10 +0.35 [−0.78, +1.59], fn@1 −0.88 [−2.20, +0.34],
block −0.71 [−1.82, +0.35], complete@50 **+5.22 [+3.51, +7.02]**. The wider head brings gold into the first 50 rows, but not into
the block stage 2 reads, nor into the top 10.

**Can the deep gold be admitted alone?** `ltr_cascade.py devA p_R50.json p_R200.json diag margin=… protect=… relate=…` keeps
R = 50's order and lets the R = 200 table's scores admit rows ranked 51–200 into its top 10:

| rule (nine languages, fn@10 base 41.3) | deep rows admitted | of them gold | gold displaced | fn@10 after |
|---|---|---|---|---|
| margin 0 / 0.5 / 1 / 2 (score units) | 2,069 / 885 / 326 / 39 | 59 / 34 / 13 / 2 | 80 / 40 / 14 / 0 | 40.5 / 41.2 / 41.3 / 41.4 |
| protect the first 7 / 8 / 9 | 1,350 / 1,047 / 608 | 44 / 36 / 26 | 68 / 50 / 27 | 41.6 / 41.5 / 41.5 |
| linked to the pre-rerank top five, margin 0 / 1 / 2 | 914 / 163 / 25 | 25 / 7 / 1 | 37 / 7 / 0 | 40.8 / 41.3 / 41.3 |

At every setting the admitted rows are 3–5 % gold. The diagnosis: of the 282 rows that took the 100 lost gold functions' places, 215
were ranked past 50, 17 are gold and 160 lie in the top row's file. The R = 200 trees add +2.81 to them and −0.85 to the gold they
displace, outweighing the start's −8.26 against −5.07. The features that separate them most are `score_rel` −1.90, `rank_in_file_log`
+1.89, `rank_log` +1.87, `lex_rel` −1.10 and `same_file_top1` / `file_rank1` +0.66 (standardized difference). The deep table promotes
lexically weak siblings in the top file. An asymmetric loss was not tried: it cannot raise the precision of a 3–5 %-gold candidate pool.

**Open item: R = 100 with a 50-row stage-2 block.** The +5.22 complete@50 of R = 100 reaches stage 2 only if stage 2 reads the first
50 rows. The replay was **not run**, for two reasons. First, the mined stage-2 dumps hold only the rows of the binary's own block under
the shipped first-pass order. Second, stage 2's most-used columns (`place`, `neglogplace`, `infilerank`, `cover_band`) encode the
pre-stage order. The test needs a binary with the R = 100 table and `headRows = 50`, re-dumped over the mined tune and dev-A sets. It is
held so that one re-dump can also carry the new-inputs session's columns.

**More Python data (Python round 2 in tune).** The same R = 50 recipe with round 2's 1,052 tune issues added to Python:

```bash
python3 ltr_train.py $POOL_WORK/ltr/models/p_R50_pyr2.json --R=50 --trees=1600 --patience=300 \
    --langs=python,py2,c,cpp,csharp,go,java,js,ruby,rust,ts        # 450 trees, objective +3.72; 1.6 GB, 310 s
python3 ltr_screen.py devA p_R50.json p_R50_pyr2.json ../model.json --langs=c,cpp,csharp,go,java,js,ruby,rust,ts,py2
```

Python keeps a tenth of the weight (language-equal), so the added rows only change what that tenth is made of. Results, dev-A:

| against pooled R = 50 | fn@1 | fn@10 | block |
|---|---|---|---|
| nine mined languages (1,130) | −0.27 [−1.15, +0.54] | −0.18 [−0.70, +0.37] | −0.71 [−1.41, +0.00] |
| Python round 2 dev-A (152) | −1.32 [−3.66, +1.38] | −0.66 [−2.91, +1.31] | +0.66 [+0.00, +2.05] |

Doubling Python's training issues does not move the first pass on Python, nor on the other languages. The first run (round 2
tagged as an eleventh language, so Python weighed twice: `p_R50_py2x2`, 800 trees, +3.86) gives the same Python dev-A fn@10
(+3.95 over off) and a lower mined objective. **For the first pass, mining Python round 2 to the full ~5,000 is not supported by this
measure.** The table is already near its data curve's plateau for Python.

The pooled table generalizes to Python without more Python. On round 2's dev-A, whose repos are new to every table, pooled R = 50
beats the shipped Python-only table: fn@1 +8.55 [+1.99, +15.48], fn@10 +5.26 [+1.27, +9.22], block +1.97 [−0.65, +5.07]. The shipped table
is no better than the pass off there (fn@10 −1.32 [−4.44, +1.95]).

**Python, held-out repositories.** Python's research tune set has no full-pool dev dump, so it is measured by five repository folds
(`sha256("ripwire-ml-cv\0python/"+repo) % 5`). Each fold refits both tables without that fold's repos. The pooled fit keeps every mined
language's tune set:

```bash
python3 ltr_cv.py $POOL_WORK/ltr/out/cv_py.json py=50:python:300 pooled50=50:pooled:650     # 1,171 s, 2.0 GB
```

| Python, 2,069 issues in held-out folds | fn@1 | fn@10 | block |
|---|---|---|---|
| Python-only refit vs the pass off | +10.87 [+9.23, +12.46] | +3.29 [+2.14, +4.51] | +2.17 [+1.10, +3.18] |
| pooled R = 50 vs the pass off | +12.08 [+10.28, +14.03] | +4.35 [+2.93, +5.74] | +2.85 [+1.71, +3.96] |
| **pooled vs Python-only** | +1.21 [+0.00, +2.51] | **+1.06 [+0.14, +2.02]** | **+0.68 [+0.10, +1.28]** |

The pooled table does not cost Python anything; it gains a little. 156 gold functions enter the top 10 and 101 leave it.

**The one dev-B look** (frozen first: `bench/ltr/pooled/LTR_FROZEN.json`, the candidate's sha256 `87ae5642…`). The nine mined
languages' dev-B and Python round 2's dev-B (371 issues, lock sha256 `3a7c7e99…`; read for this run only):

```bash
python3 ltr_data.py py2b
python3 ltr_screen.py devB ../model.json $POOL_WORK/ltr/models/p_R50.json --langs=c,cpp,csharp,go,java,js,ruby,rust,ts,py2b
```

| dev-B, pooled R = 50 against the shipped table | fn@1 | fn@10 | file@10 | block |
|---|---|---|---|---|
| nine languages (992) | **+4.13 [+2.47, +5.91]** | **+2.42 [+1.02, +3.94]** | +1.41 [+0.39, +2.53] | +1.41 [+0.20, +2.72] |
| Python round 2 (371) | +2.70 [−0.83, +6.36] | **+2.96 [+0.27, +5.66]** | +0.54 | +1.08 [+0.00, +2.45] |
| C 114 / C++ 155 / C# 96 | −0.88 / +5.81 / +2.08 | +0.88 / +3.23 / +1.04 | | −1.75 / +2.58 / +0.00 |
| Go 181 / Java 96 / JS 103 | +7.18 / +7.29 / +5.83 | +2.76 / +6.25 / +0.97 | | +1.66 / +1.04 / +1.94 |
| Ruby 60 / Rust 63 / TS 124 | +3.33 / +7.94 / −1.61 | +1.67 / +3.17 / +1.61 | | +0.00 / +7.94 / +0.81 |

Against the pass off, nine languages: fn@10 +6.05 [+4.10, +8.11], block +3.43 [+2.00, +4.97]. Python round 2: fn@10 +5.12 [+2.67, +7.81].
dev-B agrees with dev-A, and its gain over the shipped table is about the same size as dev-A's (+1.86 fn@10, +2.30 block). No language's fn@10 falls. This is
**the first pass alone**: replayed rows before stage 2, which reorders the block afterwards. The end-to-end effect with stage 2 is not
measured here. The shipped default is unchanged: `src/ltrmodel_gen.h` is still the Python-only table.



**End to end, dev-B (2026-12-17).** The dev-B look above replays the first pass alone. Here one binary (`built_from=6758249b9`) runs
the whole `--for` pipeline on a fresh shallow checkout of every dev-B pair, at the dump's base commit and on its full-issue query. It
runs four arms: the first pass {shipped, pooled} × stage 2 {shipped, pooled `nt` = `bench/stage2/model_pooled.txt`}. This is a second read
of the mined dev-B sets, at the sprint lead's direction. Nothing was chosen on it.

```bash
E=$POOL_WORK/ltr/e2e     # bin/: the binary and both table files, copied so the run cannot see a rebuild
for w in 0 1; do python3 ltr_e2e.py $w 2 --split=devB --langs=c,cpp,csharp,go,java,js,ruby,rust,ts,py2b --bin=$E/bin/ripwire \
    --ltr=$E/bin/ltr_pooled.txt --s2=$E/bin/s2_pooled.txt --out=$E/devB --stop-gib=14 --max-dl-gb=30 & done; wait   # 37 min, 1,364 pairs ok
python3 ltr_e2e_score.py $E/devB --json=$E/devB_score.json
```

Arm check: each pooled arm's top 20 differs from the defaults' on 1,319 of 1,364 pairs (the rest are mostly issues under 200
characters). The defaults' top 20 equals the dump's own run C (the mining binary) on 1,364 of 1,364.

| dev-B, against the defaults (ss) | fn@1 | fn@10 | file@10 |
|---|---|---|---|
| nine languages (993): pooled first pass, shipped stage 2 (ps) | +0.20 [−1.54, +1.98] | **+1.31 [+0.10, +2.57]** | +1.41 [+0.39, +2.53] |
| nine languages: pooled first pass, pooled stage 2 (pp) | **+2.72 [+0.19, +5.70]** | +1.11 [−0.32, +2.62] | +1.51 [+0.49, +2.67] |
| nine languages: shipped first pass, pooled stage 2 (sp) | +1.71 [−0.58, +4.25] | −0.60 [−1.69, +0.60] | +0.20 |
| Python round 2 (371): ps | +1.62 [−1.37, +4.59] | **+1.89 [+0.27, +3.71]** | +0.54 |
| Python round 2: pp | +1.35 [−2.20, +4.96] | +0.81 [−1.33, +3.09] | +0.54 |

| per language (n), fn@10 | ps | pp |
|---|---|---|
| C 114 / C++ 155 / C# 96 | +0.88 / +1.94 / +1.04 | +1.75 / +1.94 / +0.00 |
| Go 182 / Java 96 / JS 103 | +0.55 / +4.17 / +2.91 | −1.65 / +2.08 / +2.91 |
| Ruby 60 / Rust 63 / TS 124 | −1.67 / +3.17 / −0.81 | −1.67 / +3.17 / +2.42 |

The first pass's gain survives stage 2 at about half its replayed size: fn@10 +1.31 against +2.42 replayed, and file@10 is unchanged
at +1.41. Its fn@1 gain does not survive the shipped stage 2 (+0.20 against +4.13 replayed). Stage 2 re-sorts the head it is handed, and
the shipped table was fitted on the shipped first pass's order. With the pooled stage 2 on top (pp), fn@1 is +2.72 but fn@10 gives back
0.2. Per language the replayed picture mostly holds, with C fn@1 −5.26 [−11.7, +0.9] (ps) and Ruby fn@10 −1.67 the soft spots.
**Stage 2 was not refitted.** Its features for rows the new first pass brings into its block exist only in a re-dump under that order
(as with the R = 100 open item), so the refit belongs in the same re-dump: tune only, chosen on dev-A.

**The run-time table (RIPWIRE_LTR_MODEL).** `bench/ltr/pooled/model_pooled.json` is the frozen candidate (sha256 `87ae5642…`, 650 trees).
`model_pooled.txt` is its `ripwire.ltr_trees/v1` export (`gen_header.py model_pooled.json model_pooled.txt --text`). A binary reads it
with `RIPWIRE_LTR_MODEL=bench/ltr/pooled/model_pooled.txt` and reorders the same 50-row head. Unset, nothing changes: the compiled
Python-only table is still the default. `test/forltrrerankcheck.sh` arms f1–f4 pin it:
- the compiled table read as a file ranks byte-identically;
- the pooled file matches python's fixed-point recomputation, head for head;
- an unusable file is reported and the pass is off, with the note saying so;
- `RIPWIRE_LTR=0` wins.

`RIPWIRE_LTR_ROWS=N` (1–200) sets the head a run-time table reorders, for a table trained on R = N. The file does not carry R, so
`gen_header.py --text` prints it. `model_pooled_R100.json` (= `p_R100.json`, 825 trees) and its export `model_pooled_R100.txt` run with
`RIPWIRE_LTR_ROWS=100`, for the R = 100 + 50-row stage-2 re-dump. Arm f5 pins its parity against python's R = 100 ensemble with a
70-row head. Arm f6 pins that 0, 201 and `x` are reported and the pass is turned off.

**Memory note.** The stage-2 refit inside `RIPWIRE_POOLED_REPRO=1 test/learnedreprocheck.sh` (arm r) peaked at 7.4 GB
(`/usr/bin/time -l` over the gate, 2026-12-17), above the 5.8 GB of `train_pool.py` alone. The pipeline's data load stays resident beside
the fit, so run that arm alone.

**Per-language specialization (stage 2).** This compares the per-family tables (`families.sh`: `fam_c_cpp`, `fam_go_rust`,
`fam_java_csharp`, `fam_js_ts`, `fam_python`, `fam_ruby`) with the pooled `nt` table (`= model_pooled.txt`, `40a34b5f…`). Each row is
the family table minus pooled, dev-A, paired (`famvspool.sh $POOL_WORK/models OUT`, one `screen.py` run per family):

| language (n) | fn@1 family − pooled | fn@10 family − pooled | fn@10 pooled vs off |
|---|---|---|---|
| C (125) | +3.20 [−1.47, +7.35] | −0.80 [−2.63, +0.00] | +1.60 |
| C++ (106) | −1.89 [−7.77, +2.78] | −0.94 [−2.91, +0.00] | +6.60 |
| Go (86) | −4.65 [−10.81, +1.11] | +1.16 [−2.50, +5.00] | +3.49 |
| Rust (143) | +0.00 [−3.40, +3.23] | −2.10 [−4.17, +0.00] | +4.20 |
| Java (111) | −0.90 [−4.72, +2.80] | −1.80 [−4.24, +0.00] | +5.41 |
| C# (222) | +0.00 [−3.18, +3.49] | **−2.70 [−5.05, −0.87]** | +4.50 |
| JS (58) | −5.17 [−18.52, +6.12] | +0.00 [−5.56, +4.17] | +5.17 |
| TS (126) | +0.00 [−4.07, +3.51] | −2.38 [−4.92, +0.00] | +6.35 |
| Python (1,481) | +0.47 [−0.95, +1.85] | +0.54 [−0.36, +1.45] | +4.12 |
| Ruby (154) | +2.60 [−2.72, +8.19] | +0.00 [−3.29, +3.77] | +6.49 |

Picking per language between the two tables, with hindsight on this same dev-A, would take the family table for Go and Python on
fn@10 (+0.17 macro fn@10 over pooled everywhere), or for C, Ruby and Python on fn@1 (+0.63 macro fn@1). Neither is significant, and
both are chosen on the set they are scored on. The one significant per-language difference favours pooled (C# fn@10). **Separate models
per language are not supported.** A per-language bias term was not fitted: both passes rank the rows of one issue against each other, and
every row of an issue has the same language, so a per-language constant moves every score of a query equally and changes no order. The
specialization that can matter, per-family indicator columns the trees split on, is round 2's `ntsf` variant: repository-CV fn@1 +0.46
[−0.18, +1.12] over `nt`, not adopted.

## Combined re-dump under the pooled first pass (stage-2 refit, R = 100)

Stage 2 was fitted on the shipped first pass's order. On dev-B it kept half of the pooled first pass's fn@10 gain and absorbed its fn@1
gain (above). This re-dump re-runs every tune and dev-A pair under the pooled first pass, so stage 2 can be refit on the order it will
see. The same dumps carry the deferred R = 100 test. Dev-B is not in it: `redump.py` refuses a dev-B set.

**Configs.** One binary, one deep `--for` per config and pair (`bench/ltr/pooled/redump.py`):

| config | first pass | stage-2 block |
|---|---|---|
| `r50h20` | `RIPWIRE_LTR_MODEL=model_pooled.txt` | shipped: 20 rows + 5 files |
| `r50h50` | `model_pooled.txt` | `RIPWIRE_STAGE2=30,50,5` |
| `r100h50` | `RIPWIRE_LTR_MODEL=model_pooled_R100.txt RIPWIRE_LTR_ROWS=100` | `RIPWIRE_STAGE2=30,50,5` |

Each run uses the null stage-2 table (`bench/stage2/pooled/null.txt`): every row scores 0, so the answer is the stage-2-off order a
replay starts from. It also writes the block's features (`RIPWIRE_STAGE2_FEATURES`). Some features are relative to the block
(`body_rel`, `cover_rel`, `share`, `exclusive`), so a 50-row dump cannot stand in for the 20-row block; each block size gets its own dump.

**Sets.**
- The nine mined languages' tune + dev-A.
- Round 2's tune and dev-A (`<lang>_r2_tune`, `<lang>_r2_devA`, `LEARNED_MULTILANG_R2`) for the languages whose round 2 locked:
  Ruby (284 tune / 112 dev-A), Java (363 / 99), Rust (364 / 110) and C++ (169 / 0: its dev-A locked empty). **TypeScript had no round
  2**: mining spent its download cap on C++ first. Python round 2 is the next item.
- Python round 2 (`py2_tune`, `py2_devA`).
- Python Loc-Bench tune (the 2,070 of `pool_data.PY` tune) and dev-A (its 1,481).

Mined pairs are fetched depth 1 from GitHub at the dump's base commit, and the query must equal the dump's. Loc-Bench pairs check out
in an APFS clone of the frozen repo, as `eval/worker.py` does: nothing is downloaded and the frozen repo is only read.

**Checks, before the run** (`--check=1`, 30 pairs across Ruby, Ruby r2, Python r2, Loc-Bench tune and dev-A, C++, C#, Go):
- the null-table answer equals `RIPWIRE_STAGE2=0`;
- a deep run writes the same feature file as a top-200 run;
- the shipped first pass with stage 2 off reproduces each source's own stage-2-off rows (200 of 200 on every pair: the mined dumps'
  run B, and the Loc-Bench null-table ext rows of the older `stage2_v4` binary);
- each pooled config's top 50 differs from the shipped first pass's (short tasks excepted: under 200 bytes the first pass does not run);
- `redump_parity.py`: the shipped stage-2 table replayed offline (`pool_eval.place` with the config's head) equals the binary's own stage
  2 on that block, row for row over the first 200, on 30 of 30 pairs in each config.

**One malformed feature row.** A scan of every re-dumped feature file found exactly one row with more columns than its header:
`java_r2_devA` spring-ai-7082, `r50h50`, an AsciiDoc section whose name is a code block holding tabs. The run binary wrote names raw.
`pool_data.read_feat` folds the extra fields back into the name, joined by a space. The binary now writes a tab, newline or carriage
return in a dumped path or name as a space (`rw::appendTsvField`, shared with the LTR dump; gate `forstage2check` L7). Both give the
same name, so the row reads alike from either binary.

**A replay defect, fixed for this data.** Before the fix, 10 of the 90 pair-configs differed, all Ruby. `pool_eval.place` matched block
rows to base rows by (path, line). Ruby's `attr_accessor x` defines `x` and `x=` on one line, and a Markdown file has several line-1
rows. The replay put one of them twice and dropped the others; the binary keys by symbol. `place` now matches by (path, line, name)
when the instance carries `base_names`. `redump_data.py` sets it; the older loaders do not, and they replay byte-identically, so every
earlier number stands as published. **It moved none of them** (2026-12-17). On the older loaders' own dev-A (nine mined languages,
n=1,131; Loc-Bench Python, n=1,481), the shipped table and the pooled `nt` table were replayed with and without `base_names`.
`base_names` was the short name: a mined row's id after its last `::`. The top 50 rows differ in 50 of 2,529 instances, but every
metric is unchanged in every language for both tables: fn@1/5/10, file@10, complete@10, delta +0.00, 0 won / 0 lost.

**Loading.** `redump_data.py` loads each language as `pool_data` instances. Python is Loc-Bench plus round 2; a mined language is its
own sets plus its round 2. Base rows, labels and gold mirror each source's own loader. Spans for `nested` / `n_inner` come from the
source pair's LTR dump (the LTR candidate pool is the same rows under any first-pass table) or, for Loc-Bench, from Python's ast at the
base commit over the block's files. `train_pool.py` and `screen.py` read it with `--redump=OUT:CFG`.

```bash
. learned_env.sh    # RIPWIRE_LEARNED_DATA, LEARNED_FN073, LEARNED_MULTILANG, LEARNED_MULTILANG_PY, LEARNED_MULTILANG_R2, POOL_WORK
B=$POOL_WORK/ltr/redump/bin    # ripwire (built_from=14b029e73), r50.txt / r100.txt (the two model_pooled exports), null.txt
SETS=c,cpp,csharp,go,java,js,ruby,rust,ts,ruby_r2_tune,ruby_r2_devA,java_r2_tune,java_r2_devA,rust_r2_tune,rust_r2_devA,cpp_r2_tune,cpp_r2_devA,py2_tune,py2_devA,lb_tune,lb_devA
for w in 0 1; do python3 bench/ltr/pooled/redump.py $w 2 --sets=$SETS --bin=$B/ripwire --r50=$B/r50.txt --r100=$B/r100.txt \
    --null=$B/null.txt --out=$POOL_WORK/ltr/redump/out --max-dl-gb=67 & done; wait   # started 2026-12-17 17:01; 70 GB approved, 3 held back
    # for the pairs in flight (the cap is checked before each pair). At 3,536 pairs each finished mined set had downloaded
    # within 5% of its original mining (26.6 vs 26.4 GB), projecting ~61 GB in all; Loc-Bench sets clone the frozen repos
    # restarted 18:36: ml_dump.run_for parses the candidates XML streamed (cand_rows; rows identical to the ElementTree parse
    # on a 21,948-row answer) after worker 0's python peaked at 6.0 GB on a deep TypeScript answer
    # restarted 18:51: the deep rows are filtered as parsed (ml_dump.ext_keep, worker.py's _ext rule): onetimesecret's answer is
    # 406,505 rows a config and took worker 0 to 9.5 GB held whole; the filtered parse wrote the same ext, n_deep, notes and
    # checks as the stored pair, in all three configs
python3 bench/ltr/pooled/redump_data.py $POOL_WORK/ltr/redump/out r50h20 python c cpp csharp go java js ruby rust ts   # counts, span cover
```

**Disk: the older caches were deleted (2026-12-17, 2.1 GB).** The re-dump left about 27 GiB free, so the caches of the older data were
removed: `POOL_WORK/inst_*.pkl` and `spans_*.pkl` (stage 2) and `POOL_WORK/ltr/inst_*.pkl` (the first pass). Each is rebuilt from the raw
dumps by its loader on first use, or ahead of time:

```bash
python3 bench/stage2/pooled/pool_data.py c cpp csharp go java js ruby rust ts python:tune python:dev
python3 bench/stage2/pooled/pool_spans.py c cpp csharp go java js ruby rust ts python:tune python:dev
python3 bench/ltr/pooled/ltr_data.py c cpp csharp go java js ruby rust ts python py2 py2b
```

**Loc-Bench dev-B, dumped once for another read.** `redump.py --allow-devb=lb_devB` adds the set `lb_devB`: Loc-Bench dev-B's 1,509
pairs (112 repos, all in the frozen clone pool; nothing downloaded). `--configs=` picks which configs each pair runs. It is for the
title_cover session's one pre-registered read, run by that session into its own `--out`. This refit never reads it: its dev-B
screen is `ltr_e2e.py` on the mined dev-B sets and Python round 2's dev-B. Without the flag a dev-B set still exits.

**Memory of a refit.** The first r50h20 refit peaked at 7.97 GB (`/usr/bin/time -l`), against 5.8 GB for the older data: Python is now
Loc-Bench plus round 2 (3,144 training queries), and the loaded Python cache alone is 3.1 GB. `train_pool.py` now drops each training
query's answer rows (`base`, `base_names`, gold) as its language loads, and each dev-A instance's spans and task once its matrix is built.
None of these is read by the fit. The table is byte-identical (`6abbb00c…`) and the dev-A curve equal; the peak fell to 7.44 GB.
`redump_data.trim_base` then cut each instance's base rows to those a score can reach: the first 300, plus every row that a block row
matches by (path, line, name). `place` answers with the lead and then the unused base rows in order, and the metrics read its first 200,
so the scores cannot change. On each config's Python cache, the metrics of stage 2 off, the shipped table and `nt`, and the first 200
placed rows, were compared before and after the trim. All 5,384 instances were equal in every config (r50h20 4.57M → 2.13M base rows,
r50h50 4.57M → 2.13M, r100h50 3.73M → 2.08M). The caches were rewritten in place: about 0.56 GB each, down from 0.85 GB.

Rebuild the spans **before** any screen on the older loaders. When `spans_<lang>.pkl` is missing, `pool_feats.spans_of` reads no spans:
`nested` and `n_inner` come out 0 and the `nt` table scores without them. The re-dump's instances carry their own spans and do not read
these files.

**Decision rule, written before the run (2026-12-17).**
1. **Refit.** Per config, `train_pool.py` refits on that config's tune sets only, with `model_pooled.txt`'s recipe: 350 trees, depth
   3, minleaf 50, lr 0.1, the same eight extra columns, equal language weights. It is cut at that config's dev-A macro objective
   (`train_pool.py`'s: the mean over languages of (fn@5 + fn@10) / 2 against stage 2 off).
2. **Compare on dev-A**, per language and pooled, with the paired repo-clustered bootstrap. Each config's refit is set against stage 2
   off, the shipped table and the pooled `nt` table on that config's own dumps. Across configs, `r100h50`'s refit is set against
   `r50h20`'s on absolute metrics, since the configs' base orders differ.
3. **Choose.** The config whose refit has the higher absolute dev-A macro objective. A difference whose interval contains zero keeps the
   simpler config: `r50h20` (the shipped block, R = 50).
4. **One end-to-end dev-B screen** (`ltr_e2e.py`, the third read of the mined dev-B sets) of the chosen config with its refit table,
   against today's defaults (ss) and against ps (pooled first pass + shipped stage 2). Nothing is chosen on it.

**The extra columns come from the binary.** The run binary (14b029e73) dumps all 30 columns of the pooled table: the shipped 22 and the
eight the rule names (`nested` … `file_twin_files`), computed in the binary. The first three refits also passed `--extra=` with those
eight, so `pool_feats.py` appended them a second time: 38 columns, eight duplicated, and a table the binary cannot load. They are void
(kept outside the repository under `models/redump/void38/`). The refits below read the eight from the dump and pass no `--extra`.
`train_pool.py` now exits when an `--extra` column is already a column of the dump. `screen.py` lets a table read a prefix of a wider
dump (the shipped table's 22 of the 30); with extras the widths must match.

**Refit and selection (2026-12-17, dev-A only).** One fit per config on that config's tune sets (6,336 queries: Python 3,144, the nine
mined languages 3,192), each cut at its own dev-A macro objective. Every fit stayed under 6 GB; the largest peak was 4.99 GB.

| config | trees | dev-A objective vs off | 9 langs fn@10 vs shipped | 9 langs fn@5 vs shipped | Python fn@10 vs shipped | macro vs `nt` (same dumps) |
|---|---|---|---|---|---|---|
| `r50h20` | 300 | +3.06 | +1.31 [+0.42, +2.26] | +1.24 [+0.42, +2.07] | +0.49 [−0.50, +1.45] | +0.62 [+0.15, +1.11] |
| `r50h50` | 300 | +3.34 | +1.17 [+0.07, +2.34] | +1.52 [+0.55, +2.53] | −0.12 [−1.05, +0.84] | +0.66 [+0.12, +1.24] |
| `r100h50` | 200 | +3.09 | +1.38 [+0.42, +2.43] | +0.83 [−0.13, +1.79] | −0.37 [−1.35, +0.56] | +0.01 [−0.61, +0.59] |

n = 1,452 mined dev-A issues and 1,633 Python (Loc-Bench 1,481 + round 2's 152). "Shipped" is `bench/stage2/model.txt` on the same
config's dumps. Every number here is on the split the tree count was chosen on, so it reads high.

Across configs, on absolute metrics (`xconfig.py`, each refit on its own config's dumps, paired by instance):

| refit vs `r50h20`'s | macro objective | 9 langs fn@10 | 9 langs fn@1 | Python fn@10 |
|---|---|---|---|---|
| `r50h50` | +0.28 [−0.08, +0.66] | +0.00 [−0.65, +0.62] | +0.00 [−0.85, +0.82] | −0.80 [−1.55, −0.06] |
| `r100h50` | −0.07 [−0.71, +0.54] | +0.69 [−0.34, +1.72] | −1.10 [−2.35, +0.00] | −0.24 [−1.10, +0.53] |

**Chosen: `r50h20`**, by rule 3. Neither wider config's macro interval excludes zero, so the simpler config stays: the pooled first
pass at R = 50, the shipped stage-2 block, and its refit table `bench/stage2/model_pooled_refit.txt` (300 trees, F = 30, sha256
`c58d8821…`). The deferred R = 100 test is negative on this data: R = 100 with a 50-row block does not beat R = 50.

For comparison, the title_cover session refit the 22 shipped columns on all tune issues, on the old order. On mined dev-A it beat the
shipped table by fn@10 +0.87 [+0.06, +1.72], and on Loc-Bench dev-A by −0.20. The refit here beats the shipped table on its own order
by +1.31 [+0.42, +2.26] on mined dev-A and +0.49 [−0.50, +1.45] on Python dev-A. The base orders differ, so this is not a paired
comparison.

```bash
O=$POOL_WORK/ltr/redump/out; M=$POOL_WORK/models/redump
python3 bench/ltr/pooled/redump_data.py $O r50h20 python      # and r50h50, r100h50 (the mined languages as above)
for c in r50h20 r50h50 r100h50; do
  python3 bench/stage2/pooled/train_pool.py $M/rf_$c.txt --trees=350 --depth=3 --minleaf=50 --lr=0.1 "--redump=$O:$c"
  (cd bench/stage2/pooled && python3 screen.py devA ../model.txt ../model_pooled.txt $M/rf_$c.txt "--redump=$O:$c" \
      --inst=$M/inst_$c.json --json=$M/screen_$c.json --refoff=1 > $M/screen_$c.md)
done
(cd bench/stage2/pooled && python3 xconfig.py $M/inst_r50h20.json:$M/rf_r50h20.txt $M/inst_r50h50.json:$M/rf_r50h50.txt)    # and r100h50
(cd bench/stage2/pooled && python3 xconfig.py $M/inst_r50h20.json:../model_pooled.txt $M/inst_r50h20.json:$M/rf_r50h20.txt) # refit vs nt
cp $M/rf_r50h20.txt bench/stage2/model_pooled_refit.txt
python3 bench/ltr/pooled/redump_lock.py lock $O $POOL_WORK/ltr/redump/bin bench/stage2/model_pooled_refit.txt $M/rf_r50h20.json \
    bench/ltr/pooled/REDUMP_LOCK.json r50h20 "--decision=..."
```

**Lock and rebuild.** `bench/ltr/pooled/REDUMP_LOCK.json` records the sha256 of the run binary and its three tables, and, per re-dump
set (20 sets), the digests of the pair records, of each config's feature files and of the source rows. It also holds the fit's options,
the tree count, the objective and the table's sha256. `pipeline.py refit` checks the committed table against it (also run by `verify`).
`pipeline.py train --table refit --work EMPTYDIR --redump-out $O --redump-bin $POOL_WORK/ltr/redump/bin` recomputes every input digest,
rebuilds the caches in `EMPTYDIR` and refits. `test/learnedreprocheck.sh` arms (q1, q2) check the lock on every run; (q3) runs the
rebuild when `RIPWIRE_REDUMP_REPRO=1` (with `RIPWIRE_REDUMP_OUT`, `RIPWIRE_REDUMP_BIN`).

**The frozen final config** for the dev-B screen: `RIPWIRE_LTR_MODEL=bench/ltr/pooled/model_pooled.txt` (R = 50, its default row count),
`RIPWIRE_STAGE2` unset (the shipped block: 20 rows + 5 files), `RIPWIRE_STAGE2_MODEL=bench/stage2/model_pooled_refit.txt`.

**The dev-B screen: dev-B's third read** (written before the run, 2026-12-17 23:30). These are the mined dev-B sets of the nine languages
plus Python round 2's dev-B (`py2b`), the same 1,364 pairs as the earlier e2e screen. The earlier reads were the pooled stage-2 table's
replayed screen and that e2e screen. Nothing is chosen on it: the config above is frozen and committed (c2e7eb180). One binary (the
run's, built_from=14b029e73) runs three arms per pair, paired: `ss` (today's defaults), `ps` (the pooled first pass and the shipped stage
2) and `cf` (the frozen config). Earlier rows are not reused; every arm runs fresh on the same checkout. The owner approved a 73 GB
download ceiling over the re-dump and this screen together. `--max-total-dl-gb=72.7` keeps 0.3 GB for the pairs in flight: two
workers, and the largest dev-B pair in the earlier screen was 0.11 GB. The re-dump's ledgers (60.83 GB) count toward it. The earlier
screen downloaded 11.33 GB for these pairs.

```bash
E=$POOL_WORK/ltr/e2e/devB_final; B=$POOL_WORK/ltr/redump/bin
for w in 0 1; do python3 bench/ltr/pooled/ltr_e2e.py $w 2 --split=devB --langs=c,cpp,csharp,go,java,js,ruby,rust,ts,py2b --bin=$B/ripwire \
    --ltr=bench/ltr/pooled/model_pooled.txt --arms=ss,ps,cf \
    "--cf=RIPWIRE_LTR_MODEL=bench/ltr/pooled/model_pooled.txt;RIPWIRE_STAGE2_MODEL=bench/stage2/model_pooled_refit.txt" \
    --out=$E --max-total-dl-gb=72.7 "--prior-dl=$POOL_WORK/ltr/redump/out/work/download_w*.json" & done; wait
python3 bench/ltr/pooled/ltr_e2e_score.py $E --arms=ss,ps,cf --vs=ps --json=$E/score.json > $E/score.md
```

**Result (2026-12-18 00:00).** All 1,364 pairs ran: none skipped, none failed. The run stopped once at the 12 GiB disk floor
(23:28, after 68 pairs) while another session's gate suite filled the disk. It resumed at 23:36 once free space had held at 14 GiB.
It downloaded 11.27 GB, 72.11 GB in all with the re-dump, under the 72.7 GB cap. Its `ss` and `ps` rows equal the earlier e2e
screen's on all 1,364 pairs (all 200 rows), so the three arms are comparable with that screen. `cf`'s top 20 differs from `ps`'s on
1,319 of 1,364 pairs. The candidates format carries no rerank note, so the differing top 20 is the evidence the refit table ran.

| language | n | cf vs ss fn@1 | cf vs ss fn@10 | cf vs ps fn@1 | cf vs ps fn@10 | ps vs ss fn@10 |
|---|---|---|---|---|---|---|
| c | 114 | −4.39 [−11.28, +2.54] | +2.63 [+0.00, +5.43] | +0.88 [−3.85, +6.36] | +1.75 [+0.00, +4.27] | +0.88 [+0.00, +2.83] |
| cpp | 155 | +5.16 [+1.20, +10.37] | +3.23 [−0.63, +7.19] | +2.58 [+0.61, +4.91] | +1.29 [−1.97, +4.86] | +1.94 [−2.33, +6.43] |
| csharp | 96 | +1.04 [−4.90, +6.80] | +1.04 [−3.26, +5.81] | −2.08 [−5.00, +0.00] | +0.00 [−3.92, +4.23] | +1.04 [+0.00, +3.12] |
| go | 182 | −1.10 [−5.41, +3.63] | −1.10 [−5.41, +2.55] | −1.10 [−5.03, +2.99] | −1.65 [−6.11, +2.60] | +0.55 [−1.16, +2.34] |
| java | 96 | +9.38 [+3.23, +15.84] | +5.21 [+0.00, +15.79] | +5.21 [+1.11, +9.47] | +1.04 [−4.12, +6.25] | +4.17 [−1.08, +11.11] |
| js | 103 | +11.65 [+0.00, +26.55] | +1.94 [−2.94, +6.93] | +10.68 [+1.96, +22.55] | −0.97 [−7.08, +4.63] | +2.91 [−2.06, +8.11] |
| ruby | 60 | +3.33 [+0.00, +8.89] | −3.33 [−8.16, +0.00] | +1.67 [+0.00, +6.67] | −1.67 [−7.69, +3.57] | −1.67 [−5.36, +0.00] |
| rust | 63 | +3.17 [−3.28, +10.67] | +3.17 [+0.00, +7.55] | +3.17 [+0.00, +7.55] | +0.00 [+0.00, +0.00] | +3.17 [+0.00, +7.55] |
| ts | 124 | +0.81 [−5.19, +7.89] | +2.42 [−2.65, +7.33] | +4.84 [+0.00, +10.48] | +3.23 [+0.00, +6.99] | −0.81 [−4.12, +1.65] |
| py2b | 371 | +1.08 [−2.59, +4.50] | +2.70 [+0.78, +4.82] | −0.54 [−2.51, +1.40] | +0.81 [−1.35, +2.86] | +1.89 [+0.27, +3.71] |
| **9 langs** | 993 | **+2.82 [+0.30, +5.62]** | **+1.71 [+0.10, +3.49]** | **+2.62 [+0.82, +4.73]** | +0.40 [−1.01, +1.97] | +1.31 [+0.10, +2.57] |

Pooled over the nine mined languages, the frozen config beats today's defaults on fn@1, fn@5 (+1.81 [+0.19, +3.50]) and fn@10. Against
the pooled first pass with the shipped stage 2 (`ps`), it adds fn@1 +2.62 [+0.82, +4.73], and its fn@10 is level. Refit on the order
it sees, stage 2 keeps the first pass's fn@10 gain and adds its fn@1 gain, where the shipped table absorbed it. Per language, no
interval excludes a loss against the defaults: C fn@1 (−4.39) and Go (−1.10 on both) lean negative but contain zero. These two
languages are the ones whose losses kept the pooled `nt` table opt-in, and Ruby fn@10 (−3.33) is the third to watch. This is dev-B's
third read, so it cannot select anything; making the config a default is a separate decision.

**Rebuild check, run 2026-12-17:** `RIPWIRE_REDUMP_REPRO=1 test/learnedreprocheck.sh build/ripwire` (q3) rebuilt the refit from an empty
work directory. PASS: 105 input digests and the table (`c58d8821…`) match the lock, in 476 s with a peak of 5.93 GB.

## The compiled defaults since 2026-12-18 (integration-1218)

The frozen config of the section above is now what a plain binary runs. `src/ltrmodel_gen.h` is generated from
`bench/ltr/pooled/model_pooled.json` (`LTR_FROZEN.json`'s candidate, 650 trees) and `src/stage2model_gen.h` from
`bench/stage2/model_pooled_refit.txt` (`REDUMP_LOCK.json`'s table, 300 trees, 30 features); the stage-2 block is unchanged (20 rows +
5 files), so `RIPWIRE_STAGE2` needs no new value. The owner approved the flip after dev-B's third read; that read is the evidence, and
it was not used to choose anything.

```bash
python3 bench/ltr/gen_header.py bench/ltr/pooled/model_pooled.json src/ltrmodel_gen.h
python3 bench/stage2/gen_header.py bench/stage2/model_pooled_refit.txt src/stage2model_gen.h
python3 bench/learned/pipeline.py verify     # each header regenerated from its compiled table, and that table against its own lock
```

`pipeline.py`'s `TABLES` names each table's `compiled` source and lock. `model.json` and `model.txt` stay committed and locked as opt-ins
(`RIPWIRE_LTR_MODEL` takes `gen_header.py bench/ltr/model.json <file> --text`; `RIPWIRE_STAGE2_MODEL=bench/stage2/model.txt`). Gates:
`forltrrerankcheck` (g)(p)(f1) read the pooled table and (f2) the previous one as an opt-in; `forstage2check` A and M the refit;
`explainmodelcheck` M2–M4 and R3 the compiled tables (R10's fixture pin moved 70/26/20 → 70/22/17, its rule unchanged);
`learnedreprocheck` (v) names both compiled sources and (t) tampers with the refit. (Step C then replaced the compiled stage-2 table
with the 31-column `model_pooled_title.txt`; see the next section.)

## Column 31, title_cover: the compiled stage-2 table since step C (2026-12-18)

The refit above was fitted again with one more column, `title_cover` (src/stage2title.h; bench/learned/INPUTS_FROM_MISSES.md
§9–§10), and that table replaced it as the compiled default. Same recipe, same re-dump, same config: tune only, r50h20, 350 depth-3
trees, lr 0.1, min leaf 50, languages weighted equally, Python weight 1.0, cut on dev-A (325 chosen, objective +3.271). The 30 dump
columns come first, then `title_cover`, read from `ifm_title.py`'s side files `$IFM_WORK/title_cover_side_{tune,devA}.tsv.gz` by
`pool_feats.py`'s `title_cover` column. The join is on (set, iid, path, line, name); a key repeated within one answer takes the side
file's values in block order. Every block row has a side row (0 misses). `nan` marks a row the dump's ext never listed: 668 of
1,427,976 tune rows and 16 of 730,395 dev-A rows.

**Missing values.** `nan` is a missing value, handled as the walk handles it. `lambdamart.make_bins` leaves it out of the cuts
(quantiles over the finite values), and `apply_bins` puts it past the last cut, so every split sends it right. `predict` and the
binary's walk agree, because `nan <= t` is false. Without a `nan` the cuts are unchanged, so the earlier tables refit to the same
bytes.

```bash
export IFM_WORK=$LEARNED_FN073/inputs_misses     # the side files
python3 bench/stage2/pooled/train_pool.py $M/rf31_r50h20.txt --trees=350 --depth=3 --minleaf=50 --lr=0.1 "--redump=${O}:r50h20" --extra=title_cover
python3 bench/stage2/pooled/screen.py devA $M/rf_r50h20.txt $M/rf31_r50h20.txt:title_cover "--redump=${O}:r50h20"
cp $M/rf31_r50h20.txt bench/stage2/model_pooled_title.txt
python3 bench/ltr/pooled/redump_lock.py lock $O $POOL_WORK/ltr/redump/bin bench/stage2/model_pooled_title.txt $M/rf31_r50h20.json \
    bench/ltr/pooled/TITLE_LOCK.json r50h20 --side=$IFM_WORK --decision="…"
python3 bench/stage2/gen_header.py bench/stage2/model_pooled_title.txt src/stage2model_gen.h
```

Peak RSS was 4.7 GB for the fit and 2.7 GB for the screen.

**The rule, written before the screen:** on dev-A, against the 30-column refit, no language may fall significantly, meaning no
paired repo-clustered 95% interval may lie wholly below 0. Dev-B was not read. Dev-A also cut both tables' tree counts, so this
comparison is not held out. The paired dev-A deltas, 31 columns minus 30:

| language | n | fn@1 | fn@5 | fn@10 |
|---|---|---|---|---|
| c | 125 | +3.20 [−2.42, +8.39] | +0.00 [−3.60, +3.97] | +0.00 [−3.12, +3.08] |
| cpp | 106 | −1.89 [−4.95, +1.87] | +0.00 [+0.00, +0.00] | −1.89 [−4.55, +0.00] (0 won / 2 lost) |
| csharp | 222 | +1.35 [+0.00, +2.83] | −0.45 [−2.52, +1.39] | −0.45 [−2.34, +1.39] |
| go | 86 | +3.49 [+1.11, +6.67] | −2.33 [−5.56, +0.00] (2 / 4) | +0.00 [−3.33, +3.57] |
| java | 210 | −1.90 [−5.48, +1.40] | −2.86 [−6.34, +0.47] | +0.00 [+0.00, +0.00] |
| js | 58 | +0.00 [+0.00, +0.00] | +5.17 [+1.56, +8.62] | +1.72 [+0.00, +6.25] |
| ruby | 266 | +0.75 [−2.04, +3.73] | −0.38 [−3.32, +2.52] | +0.75 [−1.07, +2.72] |
| rust | 253 | +0.40 [−2.67, +3.60] | +0.40 [−1.61, +2.44] | +0.79 [+0.00, +1.95] |
| ts | 126 | +1.59 [−2.31, +5.45] | +1.59 [−1.59, +4.41] | +0.00 [−2.36, +2.40] |
| **python** | 1,633 | **+1.96 [+0.83, +3.05]** | **+1.16 [+0.32, +2.08]** | **+0.92 [+0.06, +1.85]** |
| 9 mined languages | 1,452 | +0.62 [−0.59, +1.79] | −0.28 [−1.32, +0.71] | +0.14 [−0.54, +0.76] |

It passes. No language's interval lies wholly below 0. Two reach exactly 0.00 at the top: cpp fn@10 (two issues lost, none won) and
go fn@5 (2 won, 4 lost). The gain is Python's, significant on all three metrics. The nine mined languages are flat. In the fitted
table `title_cover` is the third most-split column (162 nodes); `decl_def_elsewhere` is still unused.

The previous tables stay locked opt-ins. The 30-column refit is `RIPWIRE_STAGE2_MODEL=bench/stage2/model_pooled_refit.txt` (still
`REDUMP_LOCK.json`'s table). `TITLE_LOCK.json` holds the same re-dump digests as `REDUMP_LOCK.json`, plus the sha256 of the two side
files.

Gates:
- `forstage2check` A and M read the title table, with 31 features.
- `learnedreprocheck` (v) names it, (t) tampers with it, and the new (u1)/(u2) lock and tamper it. (u3) is the opt-in rebuild:
  `RIPWIRE_TITLE_REPRO=1`, q3's variables, and `IFM_WORK`.
- `explainmodelcheck` reads it. R10's fixture pin moved 70/22/17 → 70/23/17; the rule is unchanged.
- `stage2titlecheck` Q now pins byte-identity with stage 2 off and under the 30-column refit. Q2 shows that the compiled table reads
  the title: `title\nbody` and the one-line task order the candidates differently. With the column live, a task's first line can move
  stage 2's rows, so `--help`'s `--for` paragraph says "with stage 2 off" where it used to say every ranker.

## Opt-in: the top-slot file chooser (lane 8, 2026-12-18; NOT a default)

`RIPWIRE_STAGE2_TOPFILE=bench/stage2/topfile_rows.txt` turns on a pass after stage 2's re-sort (`src/forstage2topfile.h`; Python
reference `bench/stage2/pooled/topfile.py`; gate `test/stage2topfilecheck.sh`). Each distinct file among stage 2's first 5 rows is a
candidate, represented by its first row there. A second tree table (29 columns: the representative's position and stage-2 score gap,
its file's second-best gap, the file's best `body_rel` / `cover_rel` / `title_cover` / `name_in_task` over the neighbourhood, its row
count and two ranks, and 14 of the representative's own stage-2 columns) picks one, and its representative moves to slot 0. The first five
rows stay the same set, so fn@5, fn@10 and file@10 cannot move, given stage 2's head holds those five rows (`headRows >= 5`; the default
is 20). Promotion keeps only the first `headRows` rows' order, so with a smaller head (`RIPWIRE_STAGE2=<w>,<headRows below 5>,<f>`) the
chooser is off, on stderr and in the note (the gate's K arm). Unset, nothing changes (the gate's O arm).

**Why.** Lane 1 found the integration branch's fn@1 losses ride on the gold FILE losing the first slot. On dev-A (re-dump `r50h20`,
HEAD's title table) 43% of HEAD's fn@1 misses have a gold function in the block but a non-gold file on top; 95% of those top rows are
plain source (not tests, `__init__`, docs or vendored), and they win on their pre-stage place (`neglogplace`, `filerank`). A perfect
choice among the first five rows' files would add +5.7 to +17.2 fn@1 per language.

**Training.** Tune only. The candidates need stage-2 scores the chooser will meet at run time, and HEAD's table is in-sample on tune, so
each tune instance is scored by a title-recipe table (31 columns, 325 trees) fit without its repository's fold (`fn073-cv` rule, 5 folds).
LambdaMART over the candidates (label: the moved answer's fn@1), start `neglogpos` x 1, depth 3, lr 0.05, min leaf 100, queries weighted
by rows (`langw=rows`); 1,200 trees. The weighting, the start and the tree count were chosen on dev-A, so dev-A is not held out.

**dev-A, against HEAD (paired, repo-clustered, B = 2000):**

| | fn@1 | file@1 |
|---|---|---|
| macro (10 languages) | +0.53 [−0.98, +2.11] | +0.36 [−1.27, +1.91] |
| Python (1,633) | **+1.16 [+0.44, +1.92]** (41 won / 22 lost) | **+1.22 [+0.23, +2.22]** |
| nine mined languages | none significant either way; Rust −1.6, Java +2.4 | |

The pre-registered bar (macro fn@1 CI above 0) is **not met**, so it is not a default. Two stage-2 COLUMN variants of the same file
aggregates (all 7, or the two ranks; `pool_feats.py` `fagg`) refit with the title recipe gave macro fn@1 −0.26 and +0.11, with file@10
−0.17 / −0.35 (CIs wholly below 0): a row-wise table does not use them for the top slot. Details: lane 8's note (outside the repo).

## Not in this package

- **Bulk data.** No dumps, `.npz`, run outputs, rows files, pair records, issue text, patches or clones are included. They are
  referenced by sha256 in the locks and in `sets/SETS.json`.
- **fresh3's ids and repositories.** Only their commitment is committed.
- **The fresh2 and fresh3 population and repo-walk scripts**, and the fresh3 miner variant. Their rules are in their locks; the
  miner and gold code are the same files.
- **The research scripts behind the negative results**: the stage-2 wide-pool tools, the staircase, the cross-encoder fine-tune,
  the embedding scorers, the census and the history fetch. The numbers above are from their notes, which are outside this
  repository.
- **The learned `--given` table itself** (`bench/given`): it is being ported on another branch. `pipeline.py verify` checks it
  when present.
