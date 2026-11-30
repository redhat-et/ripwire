# Delivered-vs-used: changing what the substitution meter measures

**Status: the offline instrument is implemented, behind `--delivery`. The live-hook instrument was
declined.** Research finding 5 of the 2026-11-29 agent-papers scan (a local research note, outside
this repo), from *Delivered, Not Used: Evaluating Agent Memory at Its Point of Use*,
Changran Xu / Zeju Li / Qiang Xu (CUHK), arXiv:2611.01718v1, 1 Nov 2026, marked "Work in Progress".

The verdict was split, and the owner settled it (2026-11-30): **offline only.** The live-hook
instrument is not happening, which makes its three open decisions moot rather than deferred — no
`Edit` `old_string` is logged anywhere, and there is no v4 → v5 schema bump, so no row counts straddle
a boundary mid-window. §9 records the verdict as it was put; §§7–7b record the measurement that made
it easy to make.

---

## 1. What the ledger records today, and where that code is

| Role | File | Symbol |
| --- | --- | --- |
| **Writer** | `hooks/ripwire-nudge.sh` | `meter_log` (destination `meter_dest`, session counter `meter_init`, classifiers `meter_classify_head` / `meter_classify_bash` / `meter_classify_walk`) |
| Schema of record | `docs/SUBSTITUTION_METER.md` | "The row schema (v4)" |
| **Reader, FIND band** | `bench/substitution_report.py` | `terminality()` + `window_verdict()`, §5 |
| **Reader, EDIT band** | `bench/substitution_report.py` | `edit_terminality()` + `edit_verdict()`, §5b |
| Registration | `docs/EVALS.md` | "Terminality round A (2026-09-05)", the FIND-band baseline ledger |
| Objective it serves | `docs/METHODOLOGY.md` | §9 principle 1 |

**The unit today is one tool call**, and the verdict is an absence. `window_verdict()` walks the
calls after a ripwire call up to whichever comes first — the next ripwire call, the session end, or
`TERMINALITY_WINDOW = 5` calls — and returns TERMINAL when no member of

```python
SWEEP_CLASSES = frozenset(("grep", "read", "glob", "find", "git-diff", "git-log", "git-show-stat"))
```

appeared in it. §9 principle 1 states the objective in those same terms: "maximise the probability
that the agent needs no further native read after the call".

**The structural reason it can only ever be a proxy.** `hooks/ripwire-nudge.sh` is a **PreToolUse**
hook. PreToolUse is handed the tool *input*. It never sees ripwire's stdout. So no row in
`~/.ripwire/substitution.jsonl` — 239,938 of them as of today — records a single byte that ripwire
ever delivered. Every verdict in §5 is about what did not happen next, because what *was handed over*
is not in the instrument's field of view at all. That is the gap the paper names, and it is a property
of the hook event, not of the schema.

**The paper's result is that this class of metric can be blind.** Resolve rates stayed within 0.4
percentage points of a no-memory baseline across 8,000 recorded episodes (all 500 tasks of SWE-bench
Verified × four configurations of three memory systems) while **51–80% of the *relevant* delivered
entries went unused** in each system, and 23.2% of episodes with beneficial memory use still failed
while 31.3% of those with harmful use still succeeded. A follow-up rate cannot tell a useful answer
from an ignored one.

**And the finding's own [inference] risk (d) reads back onto us, which is the part worth keeping.**
If resolve rate could not separate four memory systems at 8,000 episodes, §5's verdicts over a
non-randomised single-operator log deserve wider intervals than they currently carry.

---

## 2. The delivered side is already observable — there is a shipped precedent

This is the finding that makes the design tractable rather than speculative.

`hooks/ripwire-legend-seen.sh` is a **PostToolUse** hook, on by default with a hook install since
owner ruling 111 (2026-11-20), gated by `test/legendseenhookcheck.sh`. On PostToolUse after a ripwire
call it:

1. takes `.tool_response.stdout` — **the exact bytes the agent received**;
2. refuses unless the receipt was complete: `interrupted == false`, `isImage == false`, and
   `0 < bytes <= min(BASH_MAX_OUTPUT_LENGTH, 30000)`, because past the Bash display limit the agent
   may have seen only part of it;
3. pipes those bytes into `ripwire --legend-dict=seen`, which **parses ripwire's own answer** and
   prints the content hashes of the definitions it carried;
4. unions them into per-session state, `sort -u`.

Verified on this binary (`0.7.0-dev.59+g4deb855da`): `--legend-dict=seen` fed a real `--grep` answer
on stdin printed 12 definition hashes. The binary already reads its own output back.

So every mechanical capability a delivered-vs-used meter needs — a PostToolUse event, the received
bytes, a receipt-completeness test, and a binary mode that parses a ripwire answer — **exists and
ships today**. What does not exist is a row inventory and a join.

Row inventories are deterministically extractable from the answer text: a `--for` row is
`path:L-E name`, a fold body is `<b t= l= p= n=>`, a `--grep` hit is `<hit l= in=>` under `<f p=>`,
and `<act read="path:L-E,...">` lists the top ranges verbatim. Measured on a real
`--for="substitution meter ledger"` answer (14,447 B): 24 `path:L-E` rows recovered by one regex.

---

## 3. The proposed unit of analysis

**Today:** one tool call → was it followed by a native retrieval call?

**Proposed:** one **delivered row** → was that row subsequently cited?

A *delivered row* is `(path, L, E, name)` as the answer printed it, deduplicated per session by
`(path, L, E, content-hash)` (§4, injection span). A row is **cited** when, inside the credit window,
a later call carries one of:

| Signal | Source | Strength |
| --- | --- | --- |
| `Read` whose `file_path` matches and whose `[offset, offset+limit)` overlaps `[L, E]` | PreToolUse `tool_input` | strong |
| a ripwire call naming that symbol (`--expand=`, `--callers=`, `--edit-target-file=`) | the `detail` / `target` fields the ledger already has | strong |
| a `sym#<16hex>@<16hex>` edit handle whose identity hash is that row's | `src/mcpindex.h` mints and parses these | strongest — it is placement proof |
| `Edit` whose `old_string` is a substring of the delivered body text | PreToolUse `tool_input` | strong, **and blocked** — see §9 |
| `Read` of a named file with **no** `offset`/`limit` | PreToolUse | **undecidable** |

**The whole-file read is reported in its own column and folded neither way.** A bare `Read` of a
delivered file overlaps every range in it, so counting it as a citation re-creates the exact defect
the repo already recorded — a metric that read 92.1% until someone noticed its ±30-line windows
covered 98% of the body, and then read 31.7%. `bench/substitution_report.py` §5b already sets the
house precedent for this posture with its `unattrib` column: *"(b) cannot be told apart, so the row
is EXCLUDED from terminal%, never folded either way"*. `cited=whole-file` follows it exactly.

### Schema change

The live ledger would go **v4 → v5** with four fields appended (field order is stable and new fields
go at the end, per `docs/SUBSTITUTION_METER.md`):

| Field | Type | Meaning |
| --- | --- | --- |
| `delivered` | int | Rows this answer delivered, after span dedupe. `0` for a verb that delivers no rows. **A floor** when the receipt was incomplete (step 2 above). |
| `delivered_bytes` | int | Bytes of those rows — row text plus any body served for them. Not the whole answer: legend and header bytes are not rows and are priced by `--legend-seen`, not here. |
| `recv` | string | `whole` · `truncated` · `interrupted` · `unseen`. Only `whole` rows enter a fraction. |
| `rows` | string | The inventory itself: `path:L-E` joined by `,`, capped at 200 chars like every other string field, with `rows_capped=1` when cut. |

Citation is **not** a field on the delivered row — it is not known yet when that row is written. It is
computed by the reader from the rows that follow, exactly as `terminality()` already computes its
verdict from the window rather than from a logged flag.

Two PreToolUse fields would also have to start being recorded, because `detail` carries only the path:
`read_offset` and `read_limit`. These are integers off `tool_input` and raise no disclosure question.

---

## 4. The paper's four mechanisms: two kept by reuse, one reduced, one dropped

| Mechanism | Verdict | Reason |
| --- | --- | --- |
| **Injection span** (repeated identical deliveries grouped into one judged unit) | **KEEP, reduced** | Real for us and nearly free. A row delivered by `--for` and again by `--expand` is one delivered unit, not two; without the dedupe, re-delivering a row the agent ignored would *lower* the uncited fraction. Implementation is `sort -u` on `(path, L, E, hash)` — literally what `ripwire-legend-seen.sh` already does for definitions. The paper's full span machinery (grouping across many turns of a memory system) is not needed: a ripwire answer is one-shot. |
| **Credit window** | **KEEP, by reusing ours** | Do **not** mint a second window. §5's existing rule — the calls after the call up to the next ripwire call, the session end, or `TERMINALITY_WINDOW = 5` — is reused unchanged, so the new columns and `terminal%` are read off one window and remain joinable. A second window would make the two instruments incomparable with the ledger they are meant to extend, for no gain at one-shot grain. |
| **Prior context** (consuming input minus the delivery, so novelty is separable) | **DROP the paper's version; keep a one-bit substitute** | The paper's version needs the consuming prompt and a token-level diff against it. The hook cannot do that: it is subordinate to the call it observes and fails silently by contract, and the transcript route costs a file read on every tool call. At one-shot grain the novelty question collapses to *"had the agent already been handed this row?"*, which the span dedupe answers for free: `redelivery=1`. That is over-machinery honestly identified and removed, which the brief asked for. |
| **Programmatic checks that the judge read its cited evidence** | **N/A (no judge) — keep its structural cousin, which is load-bearing** | There is no judge, so there is nothing to constrain. But the same discipline — *prove the reader actually held the bytes* — is what `recv` is. A truncated stdout would inflate uncited bytes with bytes the agent never saw. `ripwire-legend-seen.sh` already implements this exact test and it is reused verbatim rather than rewritten. |
| **The agentic LLM judge** (not one of the four, but what makes the paper's headline possible) | **DROP** | Its honest risk (a) is that rule-based checks constrain the evidence it read, not whether its verdicts are right. A judge cannot go in the live hook at all (silence contract, latency, determinism), and as an offline instrument it is the kind of measurement the owner's rulings distrust. **Dropping it is what costs us the relevance label — §5.** |

---

## 5. How the two columns are computed — and which of them is honest

### Column B: fraction of an answer's bytes never cited — **computable, no label needed**

```
uncited_bytes    = sum(delivered_bytes of rows not cited in the window)      # absolute, the headline
used_rows        = count(rows cited in the window)                           # absolute, the headline
uncited_fraction = uncited_bytes / delivered_bytes                           # third, never alone
```

over rows with `recv = whole` and `cited != whole-file`. No relevance judgement enters: a row either
was or was not named again. This is the column the old instrument cannot produce at all.

### Column A: unused-but-relevant rate — **not honestly computable live**

It needs a relevance label per delivered row. We have neither:

- **No live label.** The paper's label is an agentic LLM judge. §4 drops it.
- **`--eval-retrieval`'s gold set does not supply one.** It is built in-tree from this repo's own
  doc-commented symbols — 150 of them, and `docs/EVALS.md` records that until 2026-09-05 the sampler
  was really *"whichever 150 doc-commented symbols sort earliest by path"*, so a contributor adding a
  docstring to a benchmark harness moved a published retrieval number. More decisively, it is a
  **known-item** set (`docs/EVALS.md` §21 calls it that): one gold symbol per query. It says which
  single row is the target, not which of 39 delivered rows were relevant. It cannot produce a 51–80%
  figure.

**So column A ships only in a narrow, honest form, offline, and never as the paper's number:**

> **gold-row-delivered-and-never-cited.** On the `--eval-retrieval` known-item set run through
> `bench/agentloop`: the gold row *was* in the answer and the agent never cited it. One bit per query.

Narrow as it is, that bit is the single case the old instrument scores as a **win**: the right row was
delivered, the agent ignored it, nothing native followed, `window_verdict()` returns TERMINAL. It must
be printed as a count out of the queries that delivered the gold row, never as a rate against the
paper's, and never called "unused-but-relevant" without the word *known-item* beside it.

**Shipped as `--gold` (2026-11-30).** `loop_ledger.py --gold FILE` takes a JSONL known-item set
(`{"query": ..., "gold": "path:L-E"}`) and reports `gold_delivered`, `gold_delivered_cited`,
`gold_delivered_uncited` and `gold_delivered_undecidable`, with `gold_uncited_rate` n/a at a zero
denominator. Three properties are gated rather than asserted in prose: the column is **absent**
without a gold set, so an unlabelled run can never read as a measurement over an empty one (arm G4);
every printed line carries the words *known-item*, so it cannot be mistaken for the paper's figure
(arm G5); and a gold row covered only by a whole-file read is `undecidable`, not uncited (the same
posture as `wholefile_rows`). Arm G2 is the one worth reading: it builds the case where the gold row
was delivered, never cited, and the next call was another ripwire call — so the **old instrument
scores it TERMINAL, a win** — and asserts both halves of that, which is the clearest single
demonstration that the old unit is measuring the wrong thing.

### The "lower is better rewards not answering" trap, head-on

The recorded trap: a minimum-is-best metric once crowned a peer that was 63–90× behind, on 716–2,615 B
answers. A bare `uncited_fraction` has the identical defect — the cheapest way to score 0% uncited is
to deliver one row. Three guards, all stated as part of the metric's definition rather than as advice:

1. **The headline is a pair, absolute.** `used_rows` and `uncited_bytes`, both counts, with the
   fraction reported third. This is the house rule the owner already set for the completeness
   headline ("N of M complete in one call at median B bytes", never a lone median) and the byte-bar
   ruling (absolute or net survival-equivalent, never a bare percentage).
2. **`delivered == 0` makes the fraction `n/a`** — never 0%, never 100%, and `n/a` can never win a
   comparison. An answer that delivers nothing has zero used rows, so it loses the column that counts.
3. **No comparison may be read across unequal completeness.** An arm with fewer complete answers
   cannot win on uncited bytes; the completeness pair is reported with the columns, so the trade is
   visible rather than inferred.

### Noise floor — stated, and the brief's attribution corrected

`docs/EVALS.md` carries noise-floor language for wall-clock paths ("a delta inside the noise floor is
reported as such and not as a win", §11426; "does not resolve against the noise floor", §11509; "an
unchanged path: the noise floor", §13872) and a per-symbol flag-flip rate ("Per-symbol flag-flip rate
per sampled step: structural 0.06–0.66%, lexical 0.00%", §7469), but **registers no step-level flip
floor for the agent loop.** Any delta on these columns is unpublishable until one is measured.

The 9% figure is **not** from *Delivered, Not Used* — the brief misattributes it. It is from the
scan's finding 2, *What Context Does a Coding Agent Actually Need to Act?* (arXiv:2607.09691v1):
re-running `oracle_keep_drop` byte-identically at T=0 gave 23/70 instead of 25/70, from which the
authors estimate "about 9% of per-instance outcomes flip between byte-identical T=0 runs". It bounds
**resolve-style** A/Bs and should be cited as that. It may **not** simply be borrowed as ours: 9% is a
per-*instance outcome* flip, and the unit here is a *call*. Borrowing it would be a bound measured on
one population quoted over another.

---

## 6. How we would know the new meter is better

Two pairs. In each, both cases are the same verb, in the same window, and the **old instrument returns
the identical verdict**.

### Pair 1 — the old meter scores both NON-TERMINAL, and is wrong about the good one

| | Case 1 (answer used) | Case 2 (answer ignored) |
| --- | --- | --- |
| Call | `ripwire . --for="meter ledger"` → 12 rows, one of them `src/helpdeadline.h:207-243 appendMeterRow` | the same call, the same 12 rows |
| Next call | `Read src/helpdeadline.h offset=207 limit=37` | `Read src/zzz.cpp offset=1 limit=400` — a file the answer never named |
| **Old verdict** | `class=read` ∈ `SWEEP_CLASSES` → **NON-TERMINAL**, follow-up `read` | `class=read` ∈ `SWEEP_CLASSES` → **NON-TERMINAL**, follow-up `read` |
| **New verdict** | 1 row cited by range overlap; uncited bytes = the other 11 rows | 0 of 12 rows cited; **100% of delivered row bytes uncited** |

Case 1 is the workflow this tool *documents*: a ranged Read of the `l`..`e` a row gave is the
prescribed way to edit a symbol ripwire located. Today's meter books it as a substitution failure, and
§9 principle 1's wording — "no further native read" — is what licenses that. The new unit does not
just separate the pair; it reverses the sign on case 1.

### Pair 2 — the old meter scores both TERMINAL, including the empty one

| | Case 3 (answer used) | Case 4 (answer ignored) |
| --- | --- | --- |
| Next call | `Edit src/helpdeadline.h` whose `old_string` is the body text of row `207-243` | `ripwire . --callers=unrelatedSymbol` |
| **Old verdict** | `family=edit` ∉ `SWEEP_CLASSES` → **TERMINAL** | window empty (next call is a ripwire call) → **TERMINAL** |
| **New verdict** | row cited; placement proven | 12 delivered, 0 cited, 100% uncited |

Case 4 is `terminality()`'s own documented softest spot — *"a run of consecutive ripwire calls
manufactures terminal windows"*. §5 already counts and prints those windows so a reader can discount
them. The new unit does better than disclose them: it decides them.

**The acceptance bar, pre-registered before any code.** On a row-bearing-verb corpus, the two columns
must put case 1 and case 2 in different buckets at least 95% of the time on fixtures built to this
shape; and the distribution of `uncited_fraction` must **not** be saturated — if more than 90% of
answers fall in one decile, the definition is near-tautological and is reported as such rather than as
a finding. That second clause is the 92.1%→31.7% lesson written as a gate condition.

---

## 7. The measurement taken before designing further — and it moved the recommendation

Probe: 251 Claude Code transcripts across every `~/.claude/projects/*ripwire*` directory. For each
ripwire call, the next ≤3 tool calls (the meter's own lookahead) were checked for native Reads, and
each Read classified against the answer that had just been delivered. Aggregates only, no paths, no
session ids — the posture `bench/tokenaudit/loop_ledger.py` already sets. Parser validated against a
real `--for` answer first (24 of 24 rows recovered).

| | count |
| --- | --- |
| transcripts | 251 |
| ripwire calls | 9,660 |
| …whose answer carried any `path:L-E` row | **174** |
| native Reads inside the window | 270 |
| …ranged (`offset`/`limit` present) | 155 |
| …path named in the delivered answer | 74 |
| …named **and** ranged — the decidable population | **31** |
| ……a range for that path was delivered, no overlap | **1** |
| ……**no range for that path was delivered at all** | **30** |

Two things, both the opposite of what I was guarding against.

**The risk here is under-decidability, not tautology.** I expected file-granularity "cited" to be
satisfied by almost everything. It is satisfied 74/270. And of the 31 decidable reads, **30 read a
file whose path ripwire named without delivering any range for it** — the agent took the pointer and
chose its own window. Row-granularity citation is not over-satisfied in this corpus; it is barely
decidable.

**This corpus cannot measure the column, and the reason is verb mix.** Only 174 of 9,660 ripwire
answers carried rows at all. This operator's ripwire calls are dominated by `--quality-delta`,
`--test-gate` and `--doctor`, which deliver no rows and for which delivered-vs-used is not a
meaningful question. The live log is large and almost entirely outside the metric's domain.

The decidable population is 31, and the sub-population where the question could actually be *answered*
— a range was delivered for the path the agent read — is **1**, far under `SMALL_N = 10`, the floor
`bench/substitution_report.py` already prints a NOTE beneath. So every figure above is a **count, not
a rate**; the 0-of-31 overlap result is a statement about the corpus's verb mix, not an estimate of a
citation rate; and none of these numbers is a published number.

**Consequence for the design.** A live-hook instrument would be built, bumped and gated to produce a
column that this operator's own sessions can barely populate. The measurement that matters has to come
from a corpus of row-bearing-verb sessions — `bench/agentloop` — not from `~/.ripwire/substitution.jsonl`.

---

## 7b. The shipped instrument's first reading — and it confirms §7

The offline instrument is built (§8, `--delivery`) and gated (`test/deliverymetercheck.sh`, 49 arms,
all green, written before the code). Run against the primary project's transcripts:

```
delivered-vs-used (unit: delivered row; credit window 3 calls)
  answers                     6150   (with rows 45, scored 6150, decidable 8)
  delivered rows               273
  used rows                      0
  whole-file (excluded)          0
  redelivered rows              35
  uncited bytes              84108   of 84108 delivered
  uncited fraction          100.0%
  receipts                 whole=6150 truncated=0 interrupted=0 unseen=0
  saturation               max decile share 1.0   RED: >90% of answers in one decile
  old instrument              2705 non-terminal ripwire calls
```

**The instrument refuses to let that 100% be read as a result, which is the point.** Two of its own
guards fire at once: `saturation_red=1` says >90% of answers sit in one decile, so the definition is
near-tautological on this population; and `decidable_answers=8` says only eight answers had a window
that even *named* a delivered file. A used-rate over eight answers is below `SMALL_N = 10`, the floor
`bench/substitution_report.py` already prints a NOTE beneath. **`used_rows 0` here is an absence of
evidence, not a finding that the rows were ignored**, and the readout says so in those words.

`decidable_answers` was added *because* of an earlier run of this instrument. The first version
printed `used_rows 0` and `100.0%` with nothing distinguishing "the agent looked at the file and
ignored the rows" from "nothing in the window went near the file". That is the same defect class as
the 92.1%→31.7% metric — a number that reads as a finding when it is an artifact of its population —
and it was in my own output. Gate arms S1d/S1e/S1f pin the distinction.

### The numbers above are the SECOND reading. The first was wrong, and review caught it

The figures published here before PR #897's review were `201` delivered rows and `16,511` uncited
bytes. Both were understatements, from two defects in the instrument rather than anything about the
corpus:

| defect | effect on the headline |
| --- | --- |
| An XML row was priced by its matched **attribute text**, not by the element plus its CDATA payload. A fold body's attributes are a few dozen bytes while the body the agent received is thousands. | uncited bytes **16,511 → 84,108**, a 5× correction, concentrated on exactly the rows carrying the most content |
| `--grep` answers contributed **no rows at all**: the path sits on the enclosing `<f p=>` and the line on each child `<hit l=>`, and the row pattern required both in one tag. | row-bearing answers 41 → 45, delivered rows +; grep answers were silently outside the metric |
| The injection span was deduped **per answer**, not per session, so a row delivered twice counted twice — against this document's own stated definition. | redelivered rows **13 → 35** |

Two further defects did not move these numbers but could have produced false citations: rows and
citations were keyed on **basename**, so `src/a/config.h` and `src/b/config.h` collapsed into one row
and a Read of either credited the other; and the credit window admitted calls from the **same
assistant message** as the ripwire call, which are issued before that message's results return and so
cannot have seen the receipt. Each defect now has its own regression arm (X1–X8).

**The conclusion is unchanged, which is the useful part.** Fixing all five did not rescue the corpus:
45 of 6,150 answers carry rows, 8 are decidable, 0 used, saturation still RED. The instrument was
wrong about *magnitude* and right about *fitness* — this corpus cannot measure delivered-vs-used, and
a row-bearing-verb suite in `bench/agentloop` is still required.

**Two independent implementations agree.** §7's standalone probe and this instrument were written
separately, parse the answer text differently (the probe read the whole JSON-dumped tool result; the
instrument reads `toolUseResult.stdout` only, which is why it counts 41 row-bearing answers where the
probe counted 78 across a wider set of directories), and both find zero citations. That agreement is
weak evidence for "no citations happened here" and strong evidence for "this corpus cannot answer the
question".

---

## 8. Where the small honest instrument belongs: `bench/tokenaudit/loop_ledger.py`

`bench/tokenaudit/loop_ledger.py` (290 lines) already:

- reads Claude Code transcripts, so it holds **both** the tool inputs and the tool *results* — the
  delivered bytes — via `result_text(entry)`;
- walks the following calls with `SWEEP_LOOKAHEAD = 3`;
- ports `hooks/ripwire-nudge.sh`'s classifier **deliberately**, so a disagreement between the two
  instruments is a finding rather than a definition mismatch;
- prints aggregates only — no prompt, no path, no session id.

`docs/EVALS.md` §13737 already registers the division of labour this design needs, and names the
*reporting* surface rather than this file: "the surface is `bench/substitution_report.py` — a
per-session roll-up carrying the token columns this ledger computes beside the call counts it already
prints, so terminality and size are read together." So: `loop_ledger.py` is where the delivered-side
**computation** belongs, because it is the only instrument that holds the delivered bytes;
`substitution_report.py` is where the columns are **reported**, beside `terminal%`, as that entry
registers. The two new columns follow the same split, and the second half of it is a reporting change
that adds no byte to any answer.

Adding columns B and the known-item form of A there needs **no hook change, no schema bump, no new
log content, and no re-run**. That is the same shape `bench/agentloop/followup_calls.py` already
has, and it says so in its own header: *"No new instrumentation, no re-run — this reads the SAME field
`analyze.py`'s `substitution_rate()` reads, from a different angle."* There is a precedent for exactly
this move, by the same reasoning, in this repo.

One known hazard, already recorded in `docs/EVALS.md` and inherited by anything that joins these two
instruments: on the 38 session ids present in both, the meter logged **4.71×** the tool-call rows the
transcripts contain, because a subagent's PreToolUse hook reports the **parent's** `session_id` while
its transcript is a different session. `session` in `~/.ripwire/substitution.jsonl` is not the unit it
is read as. A delivered-vs-used column computed from transcripts alone does not touch this; a column
that *joins* the two does, and must exclude or re-attribute subagent rows first.

---

## 9. Verdict, and the three decisions that are the owner's

### Stop: the live-hook instrument

It is not small, and two of the reasons are not engineering reasons.

1. **`Edit`'s `old_string` is the strongest citation signal and cannot be recorded without an owner
   ruling.** `docs/SUBSTITUTION_METER.md` discloses that `detail` keeps cleartext and that there is
   **no retention limit**, and records that a `RIPWIRE_METER_REDACT=1` mode is *"a real idea but an
   **owner decision**, not implemented here"*. Logging delivered source text back into a log that
   already has no retention policy is a material widening of what it holds. **Owner decision 1.**
2. **A v4 → v5 bump lands on a live instrument mid-window.** The same document states that an active
   measurement window is running against the current schema, and that row counts are not comparable
   across a schema boundary. **Owner decision 2:** bump now, or wait for the window to close.
3. **The column would be near-unpopulated where it would be collected** (§7: 174 of 9,660 answers
   carry rows). **Owner decision 3:** is a live column worth a hook event, a binary mode, a schema
   bump and two gate files for that density — or does the measurement belong offline only?

Beyond those: it needs a new PostToolUse path in `ripwire-nudge.sh`, a new binary mode to turn an
answer into a row inventory, `read_offset`/`read_limit` on PreToolUse, reader changes in
`bench/substitution_report.py`, and arms in both `test/hookcheck.sh` and `test/meterdisclosurecheck.sh`.
That is a round, not a lane, and non-negotiable 1 applies with force: a row inventory and a citation
matcher **look plausible whether or not they are correct**.

### Ship, if the owner wants it: the offline instrument

Columns B (uncited bytes, absolute, plus `used_rows`) and A-as-known-item, in
`bench/tokenaudit/loop_ledger.py`, gated by a `test/*check.sh` written **before** the code and listed
in `test/regression.sh` in the same commit. Gate arms, in the order they must be written:

1. a fixture answer with known rows → the inventory is exactly those rows (parser correctness);
2. pair 1 and pair 2 of §6 as fixtures → the old verdict identical, the new verdict different
   (the instrument's whole claim, as a gate);
3. `delivered == 0` → fraction `n/a`, not 0% and not 100% (the lower-is-better guard);
4. a whole-file Read → `cited=whole-file`, counted in its own column and in neither of the others;
5. a truncated receipt → `recv != whole`, excluded from the fraction, and `delivered` reported as a
   floor (non-negotiable 3);
6. saturation: >90% of fixture answers in one `uncited_fraction` decile is **RED** (§6's bar).

### What this design does not claim

It does not reproduce the paper's 51–80%, and nothing built from it will: that number needs a
relevance judge we are dropping on purpose. It does not measure whether a used row *helped* — the
paper's own 23.2%/31.3% result says citation and outcome come apart, and this instrument measures
citation only. And it replaces no published number: §5's `terminal%` stays exactly as it is, with its
`empty`-window disclosure, until a delivered-vs-used column has been measured on a corpus that can
populate it.

---

## Provenance of every number in this document

**Where this work lives.** Branch `worktree-delivery-in-context-meter`, in its own git worktree, based
on `a83ce6783` (origin/main, "Merge pull request #886"). The design was drafted in the *shared primary
checkout* while that checkout sat on another session's lane (`lane/macro-defines`, PR #860); nothing
was ever committed there and no branch was switched there.

**The `docs/EVALS.md` line citations are pinned to `a83ce6783`, and they are base-dependent.** This
mattered three times in one day and is worth stating rather than discovering again:

- Drafted against `4deb855da`.
- Re-verified against `7d72692e9` (the tip of `lane/macro-defines`), where `docs/EVALS.md` is **6
  lines shorter** — the removal is at line 5575, so every cite past it sits 6 lower on that lane.
- Re-verified again here against `a83ce6783` (origin/main, 19,613 lines), where the cites are back to
  their original numbers, because that −6 edit lives on the lane and not on main.

So: **the numbers below are correct on main. On `lane/macro-defines`, subtract 6 from any cite past
line 5575** (§13737→13731, §11426→11420, §11509→11503, §13872→13866, §7469→7463; §21 is unmoved).
Every cite is also quoted by its anchor text, which is the part that survives a merge — a bare line
number into a 19,613-line living document is a stale pin waiting to happen.

**The two binary-derived facts come from a binary that matches neither tree, and are labelled rather
than carried forward silently:** `--legend-dict=seen` returning 12 definition hashes for a `--grep`
answer, and 24 `path:L-E` rows recovered from a 14,447 B `--for` answer, both observed on
`0.7.0-dev.59+g4deb855da`. They are existence proofs about *output shape*, not measurements, and
neither is load-bearing for a number. They were deliberately **not** re-run: a perf session was
mid-measurement on 10 cores in its own pinned worktree, and its own hand-over note records a morning
of wall-clock numbers invalidated by hidden core competition. If either fact is ever used to justify a
default, re-run it first on a binary whose `built_from` matches the tree being changed.

**§7's probe is unaffected by all of this.** It reads Claude Code transcripts off disk — not the
binary, not the working tree, and not any branch.

*`--plan-lint` on this document was recommended by the route hook and deliberately not run, for the
same core-contention reason.*
