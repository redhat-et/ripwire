# bench/hotspots — does a `--hotspots` ranking name the code that needed touching again?

**Question.** A ranking made at commit T claims some files are riskier to change than others. Over the window after
T, did the files it ranks first turn out to need their code touched again soon, or undone, more often than files a
simpler ranking — churn alone, size alone — puts first? (R14/Q1 and Q2 of the 2026-12-18 research survey.)

**Why a self-history label and not SZZ.** SZZ blame is close to a trivial baseline on controlled histories (161 vs
160 of SZZBench's 279 scenarios, arXiv 2611.17669), and keyword fix-labelling recovers fewer than half of fixes
(2609.21616). The label here asks a narrower question with a checkable answer. SZZBench itself is a dataset
download and has NOT been fetched; adopting it as a fixture for any blame logic ripwire ships needs the owner's OK.

## The label (`outcome_label.py`, a reusable component)

Over the non-merge commits reachable from the tip, not reachable from T, and committed at or before T + horizon:

- **retouch** — a symbol changed by two distinct commits at most 14 days apart (quality.h's `kShortHorizonDays`,
  the window of `--quality-delta`'s short-horizon-churn kind, applied forward in time);
- **revert** — a symbol changed by a commit carrying git's "This reverts commit <sha>" line, or a subject that starts
  with `Revert "`.

A file is positive when any of its symbols is. A symbol is (path, the function-context line git prints on a hunk
header), with git's language drivers switched on per extension and a JS/TS pattern defined in the script. Bot commits
are left out by the predicate ripwire's churn uses (`isBotAuthor` in `src/gitmine.h`: a name or email local part
ending in `[bot]`, or a named automation account such as `renovate` or `dependabot`; the script reuses the churn oracle's
`test/lib/history_oracle.py` copy of it). The label is about the code, never about
who wrote it.

## Protocol

- **Source repositories are only read.** The harness makes a `git clone --shared --no-checkout` in a work
  directory; every checkout and every `git log` runs in that clone with `GIT_NO_LAZY_FETCH=1`. A partial
  (`blob:none`) clone is refused: its history has no blobs to diff.
- **Cutoffs.** Up to `--cutoffs N` distinct commits on the tip's first-parent line: the newest at or before
  `tip − horizon`, then each the newest at or before the previous *selected* commit's time minus `--step-days`, so
  the cutoffs are at least a step apart even across gaps in history. With `step ≥ horizon` the outcome windows do
  not overlap. Fewer than N when history runs out (the result records `cutoffs_requested`).
- **Time order.** `--hotspots` runs on a checkout of T. Its 12-month window is anchored on HEAD, which is T, so it
  reads no commit after T. The label reads only commits after T (`T..tip`). The gate's G arm proves a commit
  before T cannot label anything.
- **Population.** The files `--hotspots` ranked at T (churn and complexity both nonzero). Every arm orders the
  same files: `score` (churn × ccx), `churn`, `fn_loc` (size), `ccx` (complexity sum), `ccx_max` (the file's
  largest single-function cognitive complexity, `top_ccx=`) and `over_bar` (functions at the absolute bar).
- **Metrics.** Expected precision@10/20/50 (ties at the cut broken uniformly at random, so no path order decides a
  number); AUC; **size as a covariate**: AUC within four equal-count `fn_loc` strata (files of equal `fn_loc` always share a stratum, so no other order splits a tie), and the partial Spearman
  correlation with the label controlling for `fn_loc`. The `fn_loc` arm is the size baseline; the base rate is the
  chance precision.
- **Cross-check.** The binary's own `churn_rho=`/`loc_rho=` are recomputed from the rows it printed; the report
  prints the largest disagreement (two-decimal rounding allows 0.005).

## Running it

```bash
python3 bench/hotspots/selfval.py run --repo /path/to/full-clone --tip HEAD --ripwire ./build/ripwire \
    --work /tmp/sv-repo --out repo.json --cutoffs 3 --horizon-days 90 --step-days 90 [--root SUBDIR]
python3 bench/hotspots/selfval.py report repo.json other.json ...
```

`test/hotspotsiblingcheck.sh` (arms G and H) runs the label and the harness on a synthetic history.
