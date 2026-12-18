# Inputs from misses

A study of what a careful reader uses to pick the gold function when ripwire's ranking does not, and whether any of it can be
computed, without a neural model, as a new ranking input. Run 2026-12-17/18 on the `claude/pooled-retrain-034ada` line (pooled
first pass, shipped 20-row stage-2 block). No C++ was built and no default changed. Everything here is tune (design) and dev-A
(screen); dev-B, Multi-SWE-bench, fresh2, fresh3 and the GA3 held-out text were not read.

The code is `bench/learned/inputs_from_misses/`. Section 8 has every command.

**Result.** By the first pre-registered rule no signal passes: 0 of 26 tests on mined dev-A (1,604 issues, 13 sets). The
Loc-Bench Python dev-A replication disagreed (8 of 26 bars), so a second pre-registration (section 9) put two arms to one read of
Loc-Bench dev-B, and **both passed** (section 10): stage 2 with `title_cover` +1.33 fn@10 [+0.57, +2.06], with the six
names-and-paths columns +1.39 [+0.66, +2.13], each against the same refit without them. Against today's shipped table the gain is
about one point and its interval touches 0. `title_cover` alone is the build candidate; the mined languages show nothing.

## 1. The misses that were read

**Source.** The combined re-dump (`bench/ltr/pooled/redump.py`, config `r50h20`), tune split only: the nine mined languages, the
round-2 tune sets (Ruby, Java, Rust, C++) and the mined Python tune set (`py2_tune`). The Loc-Bench Python tune set had not been
re-dumped when the reading was done, so Python is the mined Python pairs.

**A miss.** An issue with a gold function at place 10 to 199 among the distinct functions of the final order (the order after the
shipped stage-2 table, replayed promote-only). *Near* is place 10 to 49, where the learned stages can still move a row; *deep* is
50 to 199, outside the first pass's 50-row window and usually outside the stage-2 block. Of the tune issues, 37% to 43% per
language have such a gold.

**Selection** (`ifm_misses.py`). Per language 12 issues (Python 24), at most one per repository, in
`sha256("ifm-miss\0" + id)` order, alternating near and deep; per issue the best-placed missed gold. 132 misses: 66 near, 66 deep.

**Reading** (`ifm_digest.py`). For each miss: the issue, the gold function's body at the base commit, the ten rows that hold the
first ten places with their stage-2 features, and the bodies of the first four that are not gold. Code came from a blobless
depth-1 fetch that was deleted after the read. Each miss got one line: why a careful reader picks the gold function over the
winners, and the observable property that carries it. The lines are `inputs_from_misses/reasons.tsv`.

## 2. Miss reasons

`python3 bench/learned/inputs_from_misses/ifm_clusters.py`. A miss can carry several tags; its first tag is its primary cluster.

| | cluster | primary | near / deep | any tag | languages |
|---|---|---|---|---|---|
| A | no observable property: undetermined, collateral edit, or more gold than the window holds | 55 | 29 / 26 | 58 | 10 |
| B | the row's qualifier (class, file stem, directory) is spelled in the issue, as words or as a phrase | 18 | 5 / 13 | 20 | 9 |
| C | loose word match: inflection, prefix, joined or split words | 9 | 4 / 5 | 15 | 8 |
| D | twin or sibling of a gold that is placed (stage 2 has the columns: family, twin_*) | 16 | 13 / 3 | 16 | 7 |
| E | graph partner or quoted identifier (tried: call hops, shared fields, d_ident, k_exact) | 18 | 9 / 9 | 19 | 7 |
| F | query noise: template comments, pasted logs and configuration | 3 | 1 / 2 | 8 | 5 |
| G | the issue is not in English | 7 | 2 / 5 | 9 | 4 |
| H | platform or build guard | 2 | 1 / 1 | 7 | 6 |
| I | non-core winners: vendored code, samples, bundles (the first pass has is_vendored_path) | 0 | 0 / 0 | 5 | 4 |
| J | option wiring or entry point | 2 | 1 / 1 | 6 | 4 |
| K | rows that are not functions hold the head | 2 | 1 / 1 | 3 | 3 |
| L | stage-2 body score 0 on a real body | 0 | 0 / 0 | 1 | 1 |

How to read it:

- **A, 42%: nothing to compute.** 29 are undetermined: the issue describes a symptom and the gold function shares neither words
  nor a visible relation with it. 9 are collateral edits beside a gold that is already placed. 13 are issues with 6 to 17 gold
  functions, most of them already in the first ten. 3 have a class row as gold, 1 is a build artifact.
- **D and E, 26%: the property exists and is already an input or was already tried.** The gold is the name-twin, the lifecycle
  partner, a caller, or a field user of a gold that is placed; or it holds an identifier the issue quotes. These are the relations
  that only worked from a confirmed anchor.
- **B, C, F, H, 24% by primary tag (38% by any tag): the untried part.** They became the signals of section 3.
- **G, 5%:** Chinese issues. No deterministic input was attempted: it needs translation, and a word table is on the tried list.
- **I, J, K, L** are small, or covered by an existing first-pass feature. L is a possible defect, listed in section 7.

Typical lines, one per untried cluster:

- B: "Pull Request diff" names `PullRequest.Diff`; the rows above it are other classes' `Diff`. A same-named `subscribe` in
  `fake_processor/` loses to the ones in `stripe/` and `braintree/` although the issue says "fake processor".
- C: `keybinding` against `keybind`, "indexes" against `TreeIndex`, "sending signals" against `sendSignal`, `cutoffid` against
  `CutoffId`. Exact-token flags do not fire on any of these.
- F: an HTML-comment issue template or a pasted log supplies most of the query's words, and the winners match those.
- H: the issue ticks "Android" only and two iOS `.swift` rows hold places 6 and 9; the gold sits under `#ifdef _WIN32` and the
  issue says Windows.

## 3. The signals

Each untried cluster became one or more deterministic signals. All of them are computed from the issue text and the candidate
rows; nothing is learned, and the only statistics are document frequencies over the candidates of the same answer.

**Candidates** of an issue: the first 200 rows of the first-pass order plus the rows of the stage-2 block.

**Words.** Identifiers are split at `_`, at case changes and at digits, and lowercased; one-letter and all-digit pieces are
dropped. Before the issue is split, HTML comments and unticked checkbox lines are removed: both are template text, and an unticked
"- [ ] iOS" says the opposite of what its words say.

**Loose match.** Two words match loosely when they are equal; or one is a prefix of the other, the shorter at least 4 letters and
at least half the longer; or they share a prefix of at least 5 letters that is at least 60% of the longer. A name word also
matches when it is two adjacent issue words joined, or when it and the next name word joined are one issue word.

**A row's parts.** *Name*: the last segment of its qualified name. *Qualifier*: the words of its enclosing scopes, its file stem
and its last two directories, minus the words of its own name. A word's weight is ln(candidates / candidates whose part holds it),
so a word every candidate shares weighs nothing.

**Prose.** The issue's first line, plus every later line that is not inside a code fence, does not look like a log, trace, quote,
table or JSON line, and is at least 60% letters and spaces; URLs removed.

Signals from names and paths (`ifm_signals.py`), defined for every candidate:

| signal | cluster | definition |
|---|---|---|
| `qualcover` | B | weighted share of the row's qualifier words that the issue spells, loosely |
| `seqrun` | B | longest run of consecutive issue words that is also a consecutive run of the row's directory, file-stem, scope and name words (loose match, 2 to 4 words), divided by 4 |
| `loose_gain` | C | weighted share of the row's name and qualifier words that the issue spells loosely but not exactly |
| `platmatch` | H | +1 when the row's path (or a `.swift`/`.m`/`.mm` extension) names a platform the issue names; −1 when both name platforms and share none; else 0. Nine platform groups, 40 words (`PLAT` in the source) |
| `prose_share` | F | of the row's name and qualifier words that the issue contains, the weighted share found in its prose; 0.5 when it contains none |
| `title_cover` | F | weighted share of the row's name and qualifier words spelled, loosely, in the issue's first line |

Signals from bodies (`ifm_body.py`), defined for the stage-2 block's rows, from their source files at the base commit
(`ifm_fetch.py`):

| signal | cluster | definition |
|---|---|---|
| `body_loose` | C | of the issue words the body spells, exactly or loosely, the weighted share it spells only loosely; a word weighs ln(1 + block rows / block rows matching it) |
| `body_prose` | F | of the issue words the body contains, the weighted share that the issue's prose contains; 0.5 when the body contains none |
| `guardmatch` | H | `platmatch` with the row's platforms read from its path and also from the conditional-compilation lines that govern it: the `#if`/`#ifdef`/`#elif` conditions open at its line, a `#[cfg(...)]` or `@available` within three lines above it, a build-constraint line in the file's first 15 lines, and any such line inside the body. A negating line (`#ifndef`, `!defined`, `not(`, `!=`) is skipped and `#else` drops its `#if` |

**A row's body** is found from the text by one rule for every row: from the row's line down to the first later non-blank line that
is indented no deeper, taking that line too when it closes the body (`}` or `end`), 120 lines at most. No other row's position
and no gold span is used. An earlier draft ended a body at the next block row of the same file; that gave rows of the top five
files tight bodies and every other row a 120-line body, and it alone produced a block AUC of 0.625 for `body_prose` on the C tune
sample. With the text-only rule the same cell is 0.516.

## 4. Pre-registration (written before any signal was computed on dev-A)

**Splits.** Definitions were chosen on tune only (section 5). dev-A is read once, with the definitions and bars below.

**Screen population, part 1.** The dev-A rows of the combined re-dump that existed when this section was committed: the nine
mined languages, the round-2 dev-A sets (Ruby, Java, Rust) and the mined Python dev-A set; 1,604 issues. A signal's verdict is
its part-1 result over all of them pooled.

**Part 2, replication.** The Loc-Bench Python dev-A split (`fn074-dev`, 1,482 issues) was still being re-dumped. If its re-dump
is complete by Friday 2026-12-18 12:00 local it is screened with the same code and the same tune-fitted tables and weights, and
reported beside part 1. It cannot turn a part-1 failure into a pass.

**Bars.** A signal passes when it clears any one of these on part 1:

- **(c) Residual AUC inside the stage-2 block.** Pairs of (gold row, competitor): a competitor is a function, method or class
  row of the block that the final order places above the gold row and that is in the gold row's file or in the first ten places.
  AUC = P(signal(gold) > signal(competitor)) + ½ P(tie), pooled over all pairs. **Bar: the lower bound of the 95% CI is above
  0.55.** The AUC over the pairs the signal separates (no tie), and the same two numbers over the first 200 rows instead of the
  block, are reported and are not bars.
- **(d) Stage-2 replay.** A stage-2 table is fitted on tune with the 22 shipped columns plus the signal (LambdaMART, depth 3,
  learning rate 0.1, 100 trees, minimum leaf 50, languages weighted equally: the shipped recipe with a fixed tree count, so dev-A
  selects nothing). Its promote-only replay on dev-A is compared with the replay of a table fitted the same way on the 22 columns
  alone. **Bar: the fn@10 difference has a 95% CI above 0.** One more arm adds all the signals at once.
- **(e) Linear replay over the first 200 rows** (names-and-paths signals only; this bar is this study's addition, because 13 of
  the 18 cluster-B misses are deep and a block feature cannot reach them). The first 200 rows of the final order are re-sorted
  by −ln(1 + place) + w·signal. w is the value in {0.25, 0.5, 1, 2, 4} with the best tune fn@10, or none if no value gains on
  tune; then the signal fails (e) without a dev-A reading. **Bar: the dev-A fn@10 difference has a 95% CI above 0.**

fn@10 is Loc-Agent's: min(10, gold functions) gold functions among the first ten distinct functions. Every CI is a repo-clustered
bootstrap (B = 2,000, seed 20261210); fn@10 differences are paired.

**Body signals** are screened on the dev-A issues whose block files could be fetched, with (c) and (d); their (d) tables, and
the 22-column table they are compared with, are fitted on the tune issues whose files were fetched.

**How many tests.** Nine signals and 26 bar tests on part 1: (c) nine; (d) six names-and-paths signals and all six together
on every issue, then three body signals and all nine together on the fetched issues; (e) six. Per-language and Python /
non-Python cells are printed and are not bars. At a one-sided 2.5% each, 26 tests give about 0.65 chance passes, so one pass
alone is weak evidence; it is reported with that count beside it, and by the brief a pass stops the work for the owner's
decision.

## 5. Tune: how the definitions were chosen, and what tune already says

Tune here is 5,634 issues: the mined tune sets of section 1 (5,627) and the 7 Loc-Bench tune rows the re-dump had produced.
Body signals use a sample of them: per set the first 110 issues in `sha256("ifm-fetch\0" + id)` order whose block files could be
fetched, 1,566 issues (7 fetches failed).

**(c) on tune.** Block residual AUC over all pairs, then over the pairs the signal separates; the last column is all pairs over
the first 200 rows.

| signal | block AUC [CI] | pairs separated, %: AUC [CI] | first-200 AUC [CI] |
|---|---|---|---|
| qualcover | 0.514 [0.502, 0.526] | 53: 0.526 [0.505, 0.548] | 0.487 [0.476, 0.497] |
| seqrun | 0.496 [0.488, 0.505] | 30: 0.488 [0.458, 0.517] | 0.478 [0.470, 0.486] |
| loose_gain | 0.518 [0.509, 0.527] | 35: 0.551 [0.527, 0.574] | 0.520 [0.513, 0.528] |
| platmatch | 0.502 [0.500, 0.504] | 1: 0.675 [0.550, 0.786] | 0.502 [0.500, 0.503] |
| prose_share | 0.510 [0.501, 0.519] | 38: 0.526 [0.504, 0.549] | 0.503 [0.494, 0.512] |
| title_cover | 0.511 [0.498, 0.523] | 74: 0.514 [0.498, 0.531] | 0.491 [0.480, 0.501] |
| body_loose (sample) | 0.551 [0.528, 0.576] | 89: 0.557 [0.530, 0.583] | block rows only |
| body_prose (sample) | 0.520 [0.496, 0.543] | 57: 0.535 [0.494, 0.573] | block rows only |
| guardmatch (sample) | 0.506 [0.501, 0.512] | 3: 0.738 [0.562, 0.863] | block rows only |

No signal is near the (c) bar on tune. The two that separate gold well do it on few pairs: a platform match on 1% to 3% of them.

**(e) on tune**, the chosen weight and its tune gain (optimistic: the weight was picked on these issues):

| signal | w | tune fn@10, 43.22 → | delta [CI] | won/lost |
|---|---|---|---|---|
| qualcover | 1 | 43.45 | +0.23 [−0.16, +0.61] | 67/54 |
| seqrun | 1 | 43.45 | +0.23 [−0.12, +0.56] | 55/42 |
| loose_gain | 1 | 43.29 | +0.07 [−0.12, +0.25] | 17/13 |
| platmatch | 0.5 | 43.26 | +0.04 [−0.05, +0.12] | 4/2 |
| prose_share | 0.5 | 43.29 | +0.07 [−0.16, +0.30] | 24/20 |
| title_cover | 1 | 43.57 | +0.35 [+0.05, +0.66] | 48/28 |

**(d) on tune, out of fold** (five repository folds, `fn073-cv`; each arm against the 22-column table fitted the same way):

| arm | all tune, 5,634: fn@10 43.26 → | delta [CI] | won/lost | sample, 1,566: 44.51 → | delta [CI] | won/lost |
|---|---|---|---|---|---|---|
| + qualcover | 43.54 | +0.28 [−0.02, +0.60] | 46/30 | 44.38 | −0.13 [−0.73, +0.46] | 12/14 |
| + seqrun | 43.81 | +0.55 [+0.20, +0.90] | 67/36 | 45.15 | +0.64 [+0.00, +1.35] | 21/11 |
| + loose_gain | 43.26 | +0.00 [−0.21, +0.23] | 20/20 | 44.83 | +0.32 [−0.19, +0.81] | 10/5 |
| + platmatch | 43.33 | +0.07 [−0.12, +0.26] | 16/12 | 44.44 | −0.06 [−0.45, +0.26] | 4/5 |
| + prose_share | 43.29 | +0.04 [−0.23, +0.30] | 30/28 | 44.70 | +0.19 [−0.33, +0.71] | 11/8 |
| + title_cover | 43.81 | +0.55 [+0.16, +0.96] | 82/51 | 45.27 | +0.77 [−0.07, +1.59] | 29/17 |
| + all six | 43.93 | +0.67 [+0.25, +1.11] | 94/56 | | | |
| + body_loose | | | | 44.70 | +0.19 [−0.38, +0.80] | 14/11 |
| + body_prose | | | | 44.83 | +0.32 [−0.25, +0.85] | 12/7 |
| + guardmatch | | | | 44.44 | −0.06 [−0.39, +0.26] | 3/4 |
| + all nine | | | | 45.85 | +1.34 [+0.57, +2.15] | 35/14 |

So tune disagrees with itself: by (c) nothing separates gold from the rows above it, and by (d) `seqrun`, `title_cover` and the
whole set move fn@10 by about half a point out of fold. These tune numbers are not evidence: the definitions were picked while
looking at tune. dev-A decides.

**Choices made on tune** (each is a design step, none a screen):

- `loose_gain` replaced a name-only form (block AUC 0.517, separating 21% of pairs). Loose cover that includes exact matches was
  anti-informative (0.466), like the exact covers of the name in the title (0.492) and in the prose (0.491).
- `qualcover` among same-named rows only (the row's cover minus its name-twins' mean) was no better: 0.514.
- `body_loose` as a mass (the summed weight of loosely spelled words) was 0.498; as a share of the spelled words it is 0.551.
  **Caution:** the exact mass alone, negated, scores 0.592 on the same pairs. Residual AUC rewards anything that falls as the
  ranking score rises, because every competitor was ranked above the gold row. A share with the exact mass in its denominator
  inherits part of that, so `body_loose`'s (c) number is weaker evidence than it looks, and (d) is the test that matters for it.
- The body-extent rule was changed after the artifact described in section 3.
- The (e) grid gained 0.25 and lost 8: every signal lost at w = 4 and above.
- A stage-2 `body` of 0 on a real body, noted while reading (cluster L), is not a defect: 5.6% of gold block rows and 21.7% of the
  others share no exact word with the query. That is the loose-match cluster seen from the other side.

## 6. dev-A results

The pre-registration is commit `7bcb722f8`; the dev-A numbers below were computed after it, once.

### Part 1: mined dev-A, 1,604 issues (body signals: the 1,541 whose block files were fetched; no fetch failed, 63 have no block)

**Verdict: no signal passes any bar. 0 of 26 tests.**

**(c) Residual AUC.** Bar: lower bound above 0.55 in the first column.

| signal | block AUC [CI], 12,453 pairs | pairs separated, %: AUC [CI] | first-200 AUC [CI] | (c) |
|---|---|---|---|---|
| qualcover | 0.498 [0.479, 0.516] | 52: 0.495 [0.462, 0.530] | 0.478 [0.459, 0.495] | fail |
| seqrun | 0.488 [0.471, 0.505] | 31: 0.462 [0.410, 0.516] | 0.473 [0.459, 0.486] | fail |
| loose_gain | 0.516 [0.494, 0.535] | 38: 0.541 [0.489, 0.593] | 0.510 [0.494, 0.526] | fail |
| platmatch | 0.500 [0.497, 0.502] | 1: 0.458 [0.160, 0.712] | 0.498 [0.492, 0.503] | fail |
| prose_share | 0.524 [0.511, 0.538] | 35: 0.569 [0.534, 0.604] | 0.505 [0.492, 0.517] | fail |
| title_cover | 0.524 [0.497, 0.548] | 75: 0.531 [0.502, 0.563] | 0.493 [0.472, 0.513] | fail |
| body_loose | 0.563 [0.539, 0.587] | 84: 0.574 [0.547, 0.601] | block rows only | fail |
| body_prose | 0.527 [0.508, 0.543] | 53: 0.550 [0.516, 0.581] | block rows only | fail |
| guardmatch | 0.502 [0.497, 0.508] | 3: 0.570 [0.352, 0.662] | block rows only | fail |

**(d) Stage-2 replay.** Bar: CI above 0. The 22-column refit scores fn@10 42.96 on the 1,604 (tables fitted on all 5,634 tune
issues) and 43.80 on the 1,541 (tables fitted on the 1,566-issue tune sample).

| arm | fn@10 | delta [CI] | won/lost | (d) |
|---|---|---|---|---|
| + qualcover | 43.33 | +0.37 [−0.13, +0.88] | 13/7 | fail |
| + seqrun | 43.33 | +0.37 [−0.19, +0.95] | 15/9 | fail |
| + loose_gain | 42.64 | −0.31 [−0.65, +0.00] | 1/6 | fail |
| + platmatch | 42.89 | −0.06 [−0.32, +0.19] | 2/3 | fail |
| + prose_share | 42.89 | −0.06 [−0.56, +0.43] | 7/8 | fail |
| + title_cover | 43.14 | +0.19 [−0.44, +0.81] | 16/13 | fail |
| + all six | 43.33 | +0.37 [−0.31, +1.06] | 22/16 | fail |
| + body_loose (of 43.80) | 43.67 | −0.13 [−0.76, +0.50] | 10/12 | fail |
| + body_prose (of 43.80) | 43.61 | −0.19 [−0.64, +0.26] | 6/9 | fail |
| + guardmatch (of 43.80) | 43.74 | −0.06 [−0.34, +0.25] | 2/3 | fail |
| + all nine (of 43.80) | 43.22 | −0.58 [−1.49, +0.33] | 20/29 | fail |

**(e) Linear replay over the first 200 rows.** Bar: CI above 0. The final order scores 42.39.

| signal (w) | fn@10 | delta [CI] | won/lost | (e) |
|---|---|---|---|---|
| qualcover (1) | 42.64 | +0.25 [−0.49, +1.00] | 20/16 | fail |
| seqrun (1) | 42.83 | +0.44 [−0.25, +1.07] | 17/10 | fail |
| loose_gain (1) | 42.33 | −0.06 [−0.50, +0.37] | 5/6 | fail |
| platmatch (0.5) | 42.39 | +0.00 [+0.00, +0.00] | 0/0 | fail |
| prose_share (0.5) | 42.46 | +0.06 [−0.19, +0.32] | 3/2 | fail |
| title_cover (1) | 42.58 | +0.19 [−0.31, +0.69] | 10/7 | fail |

How to read part 1:

- **The tune gains did not carry.** Out of fold on tune, `seqrun` and `title_cover` each added +0.55 and the six together
  +0.67 [+0.25, +1.11]; on dev-A the same arms are +0.37, +0.19 and +0.37, every CI across 0. The nine together were +1.34 on
  the tune sample and are −0.58 on dev-A. That is the price of choosing definitions while looking at tune, as section 5 warned.
- **`body_loose` is the closest to (c)**, 0.563 with a lower bound of 0.539, and it repeats its tune value. Its stage-2 arm is
  −0.13. This is the caution of section 5 coming true: its AUC is mostly the exact-match mass seen from below, which stage 2
  already has as `body` and `cover`.
- **The platform signals did not repeat.** On tune a platform match separated gold on 1% to 3% of pairs with an AUC of 0.68 to
  0.74; on dev-A it is 0.46 and 0.57 with CIs from 0.16 to 0.71. Too few pairs carry it to measure, let alone to move fn@10.
- **The qualifier is not new information.** `qualcover` and `seqrun` are at or below 0.5 inside the block and clearly below it
  over the first 200 rows (0.478, 0.473): the rows ranked above a gold function spell the issue's words in their class, file
  and directory names more often than the gold function does. A reader sees the gold's qualifier in the issue; the reader
  does not see that 20 other rows have it too.
- **Group cells** (not bars): non-Python alone has `seqrun` at +0.48 [−0.07, +1.06] and all six at +0.55 [−0.07, +1.20] in (d),
  and the mined Python set (152 issues) has all six at −1.32 [−4.38, +1.81]. No cell's CI excludes 0. The nearest is
  `qualcover` on mined Python in (d), +1.97 [+0.00, +4.08] on 3 wins and no loss; the table fitted on the tune sample reverses
  it (−2.16, no win and 3 losses).

### Part 2: Loc-Bench Python dev-A, 1,481 issues (replication; body signals: 1,436)

The re-dump finished at 22:19 on 2026-12-17 with 1,481 of the 1,482 dev-A issues. Same code, and the tables and weights fitted
on the mined tune sets for part 1; nothing was refitted. One loader line changed after the pre-registration commit: `ifm_data.py`
kept every re-dumped row of a Loc-Bench instance in memory, and now cuts them at 3,000 as it already did for the mined sets
(the candidates are the first 200 rows and the block rows either way; no part-1 number moves). **By the pre-registration this part cannot make a pass, and the verdict
of part 1 stands. But it does not replicate part 1: Loc-Bench responds where the mined languages did not.** Had it been the
verdict population, 8 of the 26 tests would have cleared their bars (marked ✔), against 0.65 expected by chance.

| signal | (c) block AUC [CI] | (d) fn@10 delta [CI], won/lost | (e) fn@10 delta [CI], won/lost |
|---|---|---|---|
| qualcover | 0.540 [0.513, 0.566] | +0.81 [+0.13, +1.48] 18/6 ✔ | +0.81 [−0.07, +1.60] 29/17 |
| seqrun | 0.516 [0.495, 0.539] | +1.28 [+0.61, +2.02] 25/6 ✔ | +1.15 [+0.42, +1.91] 23/6 ✔ |
| loose_gain | 0.521 [0.503, 0.538] | +0.14 [−0.12, +0.43] 3/1 | +0.14 [−0.27, +0.55] 6/4 |
| platmatch | 0.500 [0.500, 0.500] | +0.00 [−0.33, +0.33] 3/3 | +0.00, 0/0 |
| prose_share | 0.554 [0.536, 0.572] | +0.41 [+0.00, +0.84] 9/3 | +0.20 [−0.41, +0.88] 10/7 |
| title_cover | 0.596 [0.569, 0.625] ✔ | +1.49 [+0.57, +2.38] 33/11 ✔ | +1.15 [+0.53, +1.79] 22/5 ✔ |
| all six | | +1.82 [+0.92, +2.71] 36/9 ✔ | |
| body_loose | 0.560 [0.527, 0.589] | +0.00 [−0.69, +0.60] 10/10 | |
| body_prose | 0.522 [0.494, 0.552] | +0.07 [−0.61, +0.77] 12/11 | |
| guardmatch | 0.500 [0.499, 0.501] | −0.28 [−0.63, +0.07] 1/5 | |
| all nine | | +1.53 [+0.60, +2.42] 35/13 ✔ | |

(d) is against the 22-column refit, 46.73 on the 1,481 (47.91 on the 1,436 for the body rows); (e) is against the final order,
47.33. The first three body rows and "all nine" use the tables fitted on the 1,566-issue tune sample.

How to read part 2:

- **No leak explains it.** The definitions were chosen on the mined tune sets, the tables and the weights were fitted there
  (7 Loc-Bench tune rows among 5,634), and no Loc-Bench dev-A row was read before this run. For these signals Loc-Bench dev-A is
  a cleaner held-out set than mined dev-A.
- **(e) is the plainest reading.** It adds one term to the order the pipeline already produces: `title_cover` and `seqrun` each
  move Loc-Bench fn@10 by +1.15 with about four wins per loss.
- **The body signals add nothing here either**, and platforms do not occur in Loc-Bench.
- **The first line is a title on every set** (median 57 to 66 characters, 8 to 10 words), so `title_cover` measures the same
  thing on Loc-Bench as on the mined sets.

### Two post-hoc checks on Loc-Bench (not pre-registered; run because part 1 and part 2 disagree)

**The Loc-Bench tune split as a second Loc-Bench set** (`ifm_lbtune.py`; 2,063 issues, the 7 fitted-on rows left out; mined-tune
tables and weights). The pipeline itself was trained on this split, so its base order is in-sample; the signals, tables and
weights are not.

| signal | (c) block AUC [CI] | (d) fn@10 delta [CI], won/lost | (e) fn@10 delta [CI], won/lost |
|---|---|---|---|
| qualcover | 0.537 [0.518, 0.556] | +0.39 [−0.14, +0.91] 17/9 | −0.05 [−0.82, +0.72] 30/31 |
| seqrun | 0.509 [0.490, 0.527] | +0.10 [−0.54, +0.78] 24/22 | +0.48 [−0.14, +1.11] 25/15 |
| loose_gain | 0.510 [0.495, 0.525] | +0.10 [−0.19, +0.38] 6/4 | +0.00 [−0.44, +0.46] 9/9 |
| platmatch | 0.500 [0.500, 0.501] | +0.34 [+0.09, +0.65] 8/1 | +0.00, 0/0 |
| prose_share | 0.556 [0.539, 0.573] | +0.39 [−0.10, +0.90] 17/9 | +0.10 [−0.34, +0.54] 10/8 |
| title_cover | 0.558 [0.532, 0.583] | +1.07 [+0.43, +1.71] 42/20 | +0.53 [−0.05, +1.13] 25/14 |
| all six | | +1.36 [+0.72, +2.05] 46/18 | |

`title_cover` and the six together repeat in (d). `seqrun` does not (+0.10), and `qualcover` is positive without clearing 0.

**The (d) tables refitted on all tune** (`ifm_posthoc.py`; 7,386 issues: the mined tune sets and the whole Loc-Bench tune split,
which is how the shipped table was trained), read on dev-A a second time. "vs shipped" compares with the final order.

| arm | Loc-Bench dev-A, 1,481: vs the same refit | vs shipped | mined dev-A, 1,604: vs the same refit | vs shipped |
|---|---|---|---|---|
| 22 columns, refitted | | −0.20 [−1.23, +0.88] | | +0.87 [+0.06, +1.72] |
| + title_cover | +1.49 [+0.72, +2.24] 32/10 | +1.28 [+0.29, +2.32] | −0.12 [−0.82, +0.55] 13/15 | +0.75 [−0.19, +1.73] |
| + seqrun | +0.88 [+0.28, +1.49] 21/8 | +0.68 [−0.44, +1.83] | +0.00 [−0.65, +0.62] 12/12 | +0.87 [+0.06, +1.73] |
| + qualcover | +0.41 [−0.28, +1.08] 14/8 | +0.20 [−0.92, +1.32] | +0.44 [+0.06, +0.87] 9/2 | +1.31 [+0.54, +2.11] |
| + prose_share | −0.07 [−0.54, +0.41] 7/8 | −0.27 [−1.22, +0.70] | +0.06 [−0.33, +0.49] 6/5 | +0.94 [+0.12, +1.77] |
| + all six | **+2.30 [+1.41, +3.16] 42/8** | **+2.09 [+0.96, +3.28] 47/16** | +0.06 [−0.70, +0.82] 20/19 | +0.94 [+0.00, +1.87] |

- **Loc-Bench: the six columns together are worth about two points of fn@10** over the shipped table (47.33 → 49.43), and
  `title_cover` alone about 1.3. Three Loc-Bench readings agree on the six together: +1.82, +1.36 and +2.30. These are all the
  Loc-Bench readings that were run; none was dropped.
- **Mined languages: nothing from the signals.** The six add +0.06 over the same refit. The "vs shipped" column there is the
  refit, not the signals: 22 columns refitted on 7,386 issues are already +0.87 over the shipped table on mined dev-A.
- **Why Loc-Bench and not the mined sets is not known.** It is not the title's form. The mined Python set (152 issues) leans the
  mined way, so it is not simply the language. Candidates that were not tested: issue quality in large, long-lived projects;
  repository size (more same-named rows for a title word to separate); the mined pairs' selection.

## 7. What this says, and the recommendation

**Verdict by the pre-registered rule: no signal passes.** On mined dev-A, the verdict population, 0 of 26 tests clear a bar.

**What the owner should weigh against that verdict:** on Loc-Bench Python, the benchmark of record, the same signals with
nothing refitted clear 8 of 26 bars, and the two post-hoc checks agree. Stage 2 with the six names-and-paths columns scores
+2.1 fn@10 [+0.96, +3.28] over the shipped table on Loc-Bench dev-A; `title_cover` carries most of it. The pre-registration said
part 2 could not make a pass, so this is reported as a finding, not as a pass. It is an offline replay of a Python
implementation, on dev-A, which has now been read twice.

Recommendation:

1. **Do not build from this document alone, and do not drop it either.** The clean test is one pre-registered read of dev-B,
   which this study was not allowed to touch: stage 2 fitted on all tune with the six columns against the same fit without
   them (`ifm_posthoc.py`'s "all six" arm), bar fn@10 CI above 0 on Loc-Bench dev-B, with `title_cover` alone as the second arm.
   It needs the dev-B re-dump and no C++.
2. **If dev-B confirms, build `title_cover` first.** It is the one signal that holds in every Loc-Bench reading, in (c), (d)
   and (e): the share of a row's name and qualifier words that the issue's first line spells, loosely, weighted by rarity among
   the candidates. `seqrun` and `qualcover` are second: each cleared a bar on Loc-Bench dev-A and neither repeated on Loc-Bench
   tune.
3. **Expect nothing for the mined languages from it.** Every mined-language reading of the signals is within noise of 0, so
   this would be a Loc-Bench gain, not an every-language gain. Finding out why is worth one cheap look before a build: the
   same (d) arm per repository size and per issue length, on tune.
4. **Drop the rest.** `loose_gain`, `platmatch`, `prose_share` and the three body signals did nothing on any set. `body_loose`
   has the best-looking AUC of the nine (0.56 on both dev sets) and a stage-2 delta of 0: its AUC is the exact-match mass seen
   from below, as section 5 warned. The source fetch that the body signals need bought nothing.

What the reading itself says:

- Of 132 misses, 42% offer a reader nothing to go on and 26% rest on a relation to a gold function that is already placed.
  Those two groups are not reachable by any input of this kind.
- The qualifier cluster (B) looked like the largest untried input, and measured over thousands of issues it mostly is not:
  the rows ranked above a gold function carry the issue's words in their names as often as the gold does. A miss shows the
  reader the gold's evidence and hides the base rate. What survives is narrower than the cluster: the words of the *title*.
- Two things a reader could use that no signal here covers:
  - *Non-English issues* are 5% to 7% of the mined-language misses (Chinese). They are unanswerable by lexical ranking and
    they sit in the tune and dev sets of every mined language. Whether the mined sets should keep them is a data question.
  - *Large gold sets.* 13 of the 132 misses (12 near, 1 deep) are issues with 6 to 17 gold functions, most already in the
    first ten. fn@10 cannot count those as hits while one gold is at place 11; they are a property of the metric.

## 8. Reproduction

```bash
export LEARNED_FN073=<the fn073 work root>  LEARNED_TUNE_ROWS=<the Loc-Bench tune rows file>
cd bench/learned/inputs_from_misses && source ./ifm_env.sh      # IFM_REDUMP (read only), IFM_WORK (this study's files)
W=$IFM_WORK

# 1-2. the misses, the reading digests, the cluster table
python3 ifm_misses.py 12 $W/misses_ml.json c cpp csharp go java js ruby rust ts ruby_r2_tune java_r2_tune rust_r2_tune cpp_r2_tune
python3 ifm_misses.py 24 $W/misses_py.json py2_tune
python3 ifm_digest.py $W/misses_ml.json $W/digest_ml;  python3 ifm_digest.py $W/misses_py.json $W/digest_py
python3 ifm_clusters.py                                          # reads reasons.tsv

# 5. tune (design): sources for the body signals, AUC, the (e) weights, the out-of-fold (d) replays
python3 ifm_fetch.py tune $W/src_tune --cap=110 --w=0/2 &  python3 ifm_fetch.py tune $W/src_tune --cap=110 --w=1/2 & wait
python3 ifm_screen.py auc tune $W/tune_auc.json;        python3 ifm_screen.py auc tune $W/tune_auc_body.json --body=$W/src_tune
python3 ifm_screen.py linfit $W/tune_w.json
python3 ifm_screen.py s2oof $W/tune_s2oof.json;         python3 ifm_screen.py s2oof $W/tune_s2oof_body.json --body=$W/src_tune

# 6. dev-A, part 1 (after the pre-registration commit)
P1=c,cpp,csharp,go,java,js,ruby,rust,ts,ruby_r2_devA,java_r2_devA,rust_r2_devA,py2_devA
python3 ifm_screen.py s2fit $W/s2_names;                python3 ifm_screen.py s2fit $W/s2_body --body=$W/src_tune
python3 ifm_screen.py auc devA $W/devA_auc.json --sets=$P1
python3 ifm_screen.py lin $W/tune_w.json $W/devA_lin.json --sets=$P1
python3 ifm_screen.py s2 $W/s2_names $W/devA_s2.json --sets=$P1
python3 ifm_fetch.py devA $W/src_devA --w=0/2 --sets=$P1 &  python3 ifm_fetch.py devA $W/src_devA --w=1/2 --sets=$P1 & wait
python3 ifm_screen.py auc devA $W/devA_auc_body.json --sets=$P1 --body=$W/src_devA
python3 ifm_screen.py s2 $W/s2_body $W/devA_s2_body.json --sets=$P1 --body=$W/src_devA

# 6. dev-A, part 2: the same six lines with --sets=lb_devA and IFM_LB_REPOS=<the frozen Loc-Bench clone pool> (read with git show)
# 6. post hoc: the Loc-Bench tune split with the mined-tune tables, then the tables refitted on all tune
python3 ifm_lbtune.py $W $W/tune_w.json $W/s2_names $W/lbtune_res
python3 ifm_posthoc.py $W/posthoc.json
```

Notes for a re-run:

- `ifm_screen.py` caches each set's candidates and signals under `$IFM_WORK/cache`; a set is cached as the re-dump held it at
  that moment, so cache a set only once its re-dump is complete. The tune cache of this run holds 7 Loc-Bench tune rows for that
  reason.
- `ifm_data.rows_of` reads tune and dev-A rows only and asserts it; no dev-B id reaches any script here.
- Footprint of the run: 1.2 GB under `$IFM_WORK`, two processes at most, no checkout kept.

## 9. Loc-Bench dev-B: the pre-registration (written 2026-12-17, before any dev-B instance was dumped)

Section 7's recommendation 1, approved by the sprint session on 2026-12-17: one read of the Loc-Bench Python dev-B split
(`fn074-dev` hash = 1; the 1,509 ids of `ltrfull/devB_eval_ids_now.txt` whose base commits are in the frozen pool; every one is).

**First, the check the sprint session asked for: is the first line the issue title on every set?** Yes. On 20 tune issues per set
(seed 20261217), and by a rule over every tune issue (a first line over 200 characters, or one opening with a Markdown or HTML
template mark), the first line after `ifm_signals.Issue`'s cleaning is the issue title in all 20 of every set, and in 99.4% to 100%
of every set. The exceptions are titles that start with `#`, `<` or a code fence (`#1613 breaks EqualToJsonPattern…`, `<button>
shrink-to-fit…`) and 3 titles over 200 characters; no set has a template header, a body line, or a "title body" join without a
newline in first place. Loc-Bench and the mined sets are built the same way: `title + "\n" + body`.

| set | tune n | 20-sample: title | median / max title chars | non-title, whole set |
|---|---|---|---|---|
| c, cpp, csharp, go, java, js, ruby, rust, ts | 279–345 each | 20 each | 48–76 / 74–146 | 0–2 (≤ 0.6%) |
| cpp, java, ruby, rust round 2 | 169–364 | 20 each | 50–67 / 92–149 | 0–1 |
| Python round 2 (`py2_tune`) | 1,681 | 20 | 46 / 89 | 0 |
| Loc-Bench tune | 2,070 | 20 | 81 / 142 | 3 (0.1%) |

So `title_cover` reads the same thing on every set, and the Loc-Bench/mined difference is not a format artefact. (Dev-A titles:
median 57 to 66 characters on the same sets, section 6.) The definition is unchanged.

**The frozen tables.** Stage 2 fitted on all tune (the 5,627 mined tune issues and the 2,063 Loc-Bench tune issues, 7,386 with a
block), recipe of section 4 (pool_fit defaults, 100 trees, equal language weights), `ifm_devb.py freeze`:

| table | columns | sha256 (`$IFM_WORK/s2_devB/MANIFEST.json`) |
|---|---|---|
| base22 | the 22 shipped columns | `0544bb814cb321b4…` |
| title_cover | + `title_cover` | `d76955137a3f15d8…` |
| six | + the six names-and-paths signals | `4dd1b0b6b136d074…` |

Replayed on Loc-Bench dev-A they reproduce section 6's post-hoc rows to the hundredth (six +2.30 [+1.41, +3.16], title_cover
+1.49 [+0.72, +2.24]; `ifm_devb.py check`). Nothing is refitted after this commit; `ifm_devb.py read` refuses a table whose
sha256 differs.

**The dump.** The pooled-retrain session's `bench/ltr/pooled/redump.py` (branch `claude/pooled-retrain-034ada`, run from its
worktree at 3c5e297b8; `--allow-devb=lb_devB` since dd25bc153), with `--configs=r50h20` only, its binary and tables
(`$POOL_WORK/ltr/redump/bin`, built_from=14b029e73, read only), 2 workers, APFS clones of the frozen pool (no download), into
`$IFM_WORK/redump_devB`. That session does not open the output. (An env-var switch of my own in this branch's copy of
redump.py was dropped before the run, so there is one copy of the code.)

**The arms and the bar.** fn@10 (LocAgent's), paired per issue, repo-clustered bootstrap (B = 2000, seed 20261210), issues with a
gold function, the same code path as section 6 (`ifm_screen.s2_fn10`):

| test | comparison | passes if |
|---|---|---|
| P1 (primary) | six vs base22 | 95% CI lower bound > 0 |
| P2 | title_cover vs base22 | 95% CI lower bound > 0 |

Two tests, each one-sided at 2.5%: about 0.05 chance passes expected. Reported beside them, not bars: each table against the
shipped table (the final order), and the won/lost counts.

**n.** 1,509 issues are dumped; issues without a gold function and failed dumps drop out (dev-A: 1,481 of 1,482 dumped).
The read runs if at least 1,400 dump; below that, it is reported as not run.

**Decision rule (what the write-up will say; the build decision is the owner's):**
- P1 and P2 pass: `title_cover` alone is the build candidate (one column, one C++ signal); the six as a second step only if their
  difference to `title_cover` is itself positive.
- P1 passes, P2 fails: the six together are the candidate, not `title_cover` alone.
- P1 fails, P2 passes: `title_cover` alone is the candidate, flagged as the weaker result.
- Both fail: no build; the Loc-Bench dev-A gain is recorded as not replicated.
- Any pass whose point estimate is under +0.5 fn@10 is reported as small.

**Prior looks at these instances.** The pooled-retrain session's stage-2 screen read these 1,509 issues once, on 2026-12-17
around 11:36 (`screen_devB.md`, frozen in `bench/stage2/pooled/SCREEN_FROZEN.json`): an offline replay on the older `stage2_v4`
dumps comparing its pooled table with the shipped table and with stage 2 off. None of the signals here was in it, and its
per-issue results were not seen here. This study read dev-B's ids, repositories and base commits (to check that the frozen pool
holds every commit) and no issue text or metric before this section was committed.

## 10. Loc-Bench dev-B: the result (read once, 2026-12-17 23:24)

**Both pre-registered tests pass.** 1,509 of 1,509 issues dumped (2 workers, 38 minutes, 0 bytes downloaded; 1,470 carry a stage-2
block, the other 39 keep the first-pass order in every arm), and all 1,509 have a gold function.

| test | comparison | fn@10 | delta [95% CI] | won/lost | bar |
|---|---|---|---|---|---|
| P1 | six vs base22 | 49.64 → 51.03 | **+1.39 [+0.66, +2.13]** | 31/10 | passes |
| P2 | title_cover vs base22 | 49.64 → 50.96 | **+1.33 [+0.57, +2.06]** | 29/9 | passes |
| descriptive | six vs the shipped table | 50.03 → 51.03 | +0.99 [+0.00, +2.03] | 39/24 | not a bar |
| descriptive | title_cover vs the shipped table | 50.03 → 50.96 | +0.93 [−0.14, +1.96] | 39/25 | not a bar |
| descriptive | base22 vs the shipped table | 50.03 → 49.64 | −0.40 [−1.25, +0.46] | 19/25 | not a bar |

`ifm_devb.py read $IFM_WORK/s2_devB $IFM_WORK/devb_read.json` with `IFM_DEVB_READ=1 IFM_REDUMP_DEVB=$IFM_WORK/redump_devB`; the
tables' sha256 matched their manifest.

**By the decision rule:** `title_cover` alone is the build candidate. The six add +0.07 over it (51.03 against 50.96 on the same
issues), which is not a positive difference, so the other five stay out. Neither gain is small by the rule's +0.5 line.

What the result does and does not say:

- **It replicates the size of the dev-A effect.** Against the same refit, `title_cover` was +1.49 on Loc-Bench dev-A and is +1.33 on
  dev-B; the six were +2.30 and are +1.39. The six shrink more, as a set chosen with more freedom should.
- **The gain over today's default is about one point, not 1.3, and its interval touches 0.** The refit of the 22 columns on all tune
  is itself −0.40 against the shipped table on dev-B (−0.20 on dev-A). A build that adds `title_cover` to the shipped recipe and
  refits would be judged against the shipped table: +0.93 [−0.14, +1.96] here. Adding the column to a table fitted the shipped way,
  rather than to this study's refit, is untested.
- **It is a Loc-Bench-shaped Python result.** Dev-B here is the mined `fn074` set in Loc-Bench's shape (1,509 issues in 112 Python repositories),
  not the Loc-Bench 560 headline set, which was tuned on in sprint 073 and has no clean held-out half. On the mined languages every
  dev-A reading of `title_cover` was within noise of 0 (section 6); a build must show it does no harm there.
- **Prior look.** These 1,509 issues were read once before, by the pooled-retrain screen (section 9); no signal here was part of it.

### What a build would be (the owner's decision; nothing was built)

1. **The signal, in C++.** `title_cover` needs only the issue text and the candidates' names and paths: the first line of the
   issue after removing HTML comments and unticked checkbox lines; its content words (`ifm_signals.subtoks` + `good`); for each
   candidate, the share of its name-and-qualifier words that the title spells, loosely (`loose_eq`), weighted by rarity among the
   candidates (`idf` over the stage-2 block — **corrected below**). It is a column of the stage-2 block, so it costs one pass over ≤ 25
   rows (also corrected below).
2. **Parity first.** A gate that the C++ column equals `ifm_signals.signals(…)["title_cover"]` on the block rows of a few hundred
   tune issues, as the pooled-retrain session did for its structure columns.
3. **The table.** Refit stage 2 with 23 columns by the shipped recipe; judge it against the shipped table, not against this
   study's refit, on a held-out set that is not this dev-B (it has now been read twice). Check the mined languages for harm.

### Corrections to section 10 (2026-12-18, found while porting the signal to C++)

1. **Rarity is over the candidates, not the block.** Section 10 said `title_cover` weighs a word by its rarity "over the stage-2
   block". The registered computation (`ifm_screen.compact`, which calls `ifm_signals.signals` on every kept row) takes the idf over
   the first 200 rows of the first-pass order plus every block row. The C++ does the same. The block itself is not "≤ 25 rows": it is
   the 20 head rows plus every row of the 5 leading files, 170 rows on average on tune.
2. **Block rows past a 3,000-row load cut had the value 0 in every measured arm.** `ifm_screen.load` keeps the first 3,000 dumped
   rows of an answer (a memory guard); a block row past that point was not matched to a candidate, so `s2_rows` gave it 0 and the
   rarity statistics left it out. That is 5.2% of tune block rows (74,078 of 1,427,976, in 204 answers with very large leading files)
   and 8.6% of dev-A block rows (in 105 answers). Sections 6-10 were measured that way, dev-B included. The binary computes these rows;
   the step-C side file (`ifm_title.py side`) recomputes those answers from the full dump, so the refit trains on what the binary sees.
   668 tune and 16 dev-A block rows appear nowhere in the dump's row list (its ext rule); they are `nan` in the side file.
3. **One word-bag rule differs from `ifm_signals.parts`.** A row's qualified name is its scope and name in the binary. The Python
   reference read it back from the printed canonical id, and when that id names another file (a duplicate definition; 0.04% of mined
   tune rows) it used the bare name on Loc-Bench and the whole id elsewhere. `ifm_title.py` is the reference with the binary's rule;
   on 235,187 candidate rows of 715 tune answers it equals the C++ in float32 on every row, and it equals the registered values on
   every row of an answer with no such id (323,041 of 323,316 block rows in a 1,920-answer sample; the 275 others are in the 10
   answers that hold one).

## 11. The one-line `--for` case (dev-A, offline; 2026-12-18)

The binary will read the task's first line as the title. A harness sends `title\nbody`. An agent's one-line task has no newline, so
the whole task becomes the title. `ifm_agent.py` fits one stage-2 table on tune with the 30 re-dump columns plus `title_cover` from
the issue's first line, using `ifm_screen.fit_arm` (100 trees, depth 3, equal language weights). It then feeds that table three ways
on dev-A and compares each with the 30-column refit (same recipe, no `title_cover`). fn@10 is LocAgent's, n = 2,977 answers with a
block and a gold function, repo-clustered bootstrap, B = 2000.

| fed on dev-A | all | Python (Loc-Bench + round 2, n=1,575) | nine mined languages (n=1,402) |
|---|---|---|---|
| T: the first line (the harness) | +0.67 [+0.10, +1.24] | +1.52 [+0.64, +2.39] | −0.29 [−0.96, +0.37] |
| W: the whole collapsed task (one-line agent) | +0.54 [+0.03, +1.06] | +1.27 [+0.48, +2.03] | −0.29 [−0.95, +0.35] |
| Z: 0 on every row | −0.03 [−0.39, +0.36] | +0.13 [−0.45, +0.78] | −0.21 [−0.63, +0.21] |

The one-line case keeps most of the gain: W is positive overall and in Python, and neutral on the mined languages. No language is worse
under W than under T apart from noise. Go is the one language whose interval sits below zero (W −3.57 [−6.90, −1.12], 0 won / 3 lost
of 84), and T loses there too (−4.76), so that loss comes from the column, not from the one-line form. Since W is not worse than T,
the binary computes the column from the whole task when there is no newline. No fallback value is needed, and Z (a zero fallback)
would give up the gain. Per-language rows are in `$IFM_WORK/agent_case.log`.
