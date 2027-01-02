# Limits

**Generated — do not edit.** `python3 docs/limits_build.py` writes this file and
`test/limitstablecheck.sh` fails if it drifts from `src/`.

Every compile-time cap in `src/`, what it bounds, and whether its file discloses a truncation when
it fires. A cap is a **routing decision**: it decides what an agent can and cannot find. Set one
where the pathological tail is, never near the typical case — and when it fires, say so
(`*_capped="1"` with a `*_total=`), because a silent cut reads to the caller as "none exists". A file that emits
a window (`<x total= shown= capped=>`, or its JSON twin's `"capped":`) discloses `capped`.

A row is pinned by what a cap IS — its file, name, value, class and note — never by the line it sits
on, so a comment rewritten or a helper deleted above a cap changes no row here and cannot stale this
document. To reach a declaration, search its file for the name (`grep -n <name> <file>`, or
`ripwire . --grep=<name>`). A file that declares the same name, value and note more than once shows
it once, marked `×N`.

**Residual — a single pathological match is unbounded on libstdc++, narrowed but NOT closed.** One `std::regex`
call is atomic to its caller, so no caller-side counter can see the work inside one, and libstdc++'s engine
never throws; libc++ returns only because its ENGINE throws `error_complexity`. The screen now REFUSES the two
multi-quantifier shapes it used to admit — `a*a*a*a*a*b` (adjacent unbounded quantifiers whose atoms are not
proven disjoint, flat or grouped as `^(a)*(a)*(a)*(a)*(a)*$`) and `^(ab\w|((.|.){1,3}){1,3}){1,3}$` (an
unprovable alternation repeated within a repeat) — by name and before any engine sees the pattern, which is
`regex-screen-multiquantifier`'s closure (`test/regexmultiquantcheck.sh`). The #484 review then made the
refusal proportional: a cross-set intersecting PAIR is admitted (`\s+.*`, `\w+.*`), while a same-set
pair and any 3-run of intersecting atoms still refuse. That split is a policy, not a cost class: every such
run is polynomial, degree (atoms-1) in the splits, and on a uniform run a cross-set pair costs what a same-set
pair does (libstdc++, 320-byte run: `\w+.*b` 133 ms, `a*a*b` 133 ms, the rewrite `\w.*b` 1.2 ms). A same-set
pair always has a one-atom rewrite; a cross-set pair is common and costs close to its one-quantifier rewrite
on ordinary source lines, and the message names that rewrite. Optionals (`?`, `{0,1}`) do not count as
repeats, under either of clause 2's quantifiers; and an unquantified group is transparent
(`(a*)(a*)(a*)(a*)(a*)b` refuses).
**What remains open is the general
case**, and it is still reachable: any ADMITTED pattern whose cost in the subject is super-linear. The family is
not provable shape-by-shape — `(a|aa){1,100}b$` is admitted (a bounded outer over a branch that repeats itself
only through the outer quantifier, so no clause fires), yet it is exponential on libstdc++: measured 7.8 ms at a
21-byte subject, 517 ms at 29 B, 13.8 s at 37 B, 99.1 s at 41 B (roughly 7x per 4 bytes). Two sibling vehicles
the #484 review measured and named for this paragraph: `(a*){20}b`, a bounded repeat of a group whose body is
one unbounded atom (over 6 s at an 80-byte subject on libstdc++), and `.*x.*x.*x.*x.*y`, four disjoint `.*`
separated by literals the run rule resets on (the same subject-growth class as `(a?)+`'s elders). On libc++ the same
patterns throw `error_complexity` from an 18-byte subject up, which is the engine giving up, not a bound
holding. That is the class this paragraph keeps open; it is named here rather than left to be discovered. (The
guard's former per-file match budget — `kRegexFileMatchBudget`, removed in the PR #397 review — cannot be
revived against this residual: it counted line-match attempts BETWEEN engine calls, so it refused fast linear
answers and still bounded nothing inside one call.)

**Totals are a dated snapshot.** Every total on this page (the table below, the class counts, the
file count) is the counts snapshot taken 2027-01-01 (`docs/counts.tsv`), so two open changes that each add a
cap do not both rewrite the same line; the per-file tables are re-read from `src/` on every run.
`python3 docs/counts_snapshot.py show` prints today's numbers beside these.

| total caps | files | caps whose file discloses | caps whose file discloses NOTHING |
| --- | --- | --- | --- |
| 624 | 215 | 336 | **288** |

Plus 24 ranking and apportionment parameters, in their own table below: they are not caps, they
are not counted as caps, and 624 + 24 is the 648 constants this generator parses out of `src/`.

## INDEXING, OUTPUT or BOUNDARY — which half of the answer a cap bounds

**INDEXING** caps bound what can EVER be found. A silent one is unrecoverable by the caller: no
flag, no budget, no second call gets the answer back, and the output reads as "none exists".
**OUTPUT** caps bound what is SHOWN from what was found; a silent one is still a defect, but a
`--detail`, a page or a follow-up call can recover the answer. The two are not the same severity
and a single table that does not distinguish them invites fixing the cheap one first.

**BOUNDARY** is the third answer and it is not a cap at all — it is the one the census kept
getting wrong. `kUnitSizeLowRiskMax = 15` decides which SIDE of a rule a unit falls on ("15 lines
or fewer is low-risk"); `kMaxNameLen = 96` decides that a 97-character backticked token is a
sentence rather than an identifier; `kMaxPartitions = 16` bounds a hand-written `--partition=N`.
None of them truncates anything, so none can be judged by `shown=`/`total=` and none should carry
a disclosure — labelling them OUTPUT would ask for a `capped="1"` that could never honestly fire.
The distinction was named in review on #108 and the rows below now carry it.

The `class` column below carries that answer where it is known. **153 of 624 caps are classified
(56 INDEXING, 51 OUTPUT, 46 BOUNDARY); the remaining 471 render `—`, which means NOT YET
CLASSIFIED — never "neither".** Classifications live in `docs/limits_classes.tsv`, a sidecar with
a known expiry:
the tag belongs on the declaration itself, and this file exists only because the round that
produced the taxonomy could not touch `src/`. `test/limitstablecheck.sh` fails if a row there
names a cap that no longer exists.

## Refuted by re-derivation — do not re-propose

A cap that shortens an answer is measured by `docs/TUNING.md`. A cap that could make an answer
WRONG needs a different instrument: recompute the value without the bound and compare. Two were
taken through it on 2026-09-10 and both came back inert, recorded here so the next reader does
not spend the afternoon again.

- **`kSliceRdMaxIter` = 64 cannot fire.** 4,528 reaching-definition fixpoints were observed and
  the maximum iteration count reached was **1**. The bound is 63 iterations above anything real.
- **The `src/ingest_metrics.h` parameter-walk depth of 12 fires 97 times and changes nothing.**
  Output is byte-identical at 12, at 64 and at 256: the frames past depth 12 carry no parameter.

The second one is the transferable lesson. "The bound trips 97 times" reads like a finding and is
not one — a fidelity cap is judged by whether re-derivation changes the ANSWER, never by whether
the bound trips. A tripping counter is a hypothesis; the re-derivation is the measurement.

## Not caps — ranking and apportionment parameters

These decide **how** something is weighted or apportioned, not **how many** of it survive, so
they are judged by a different instrument: an eval that sets the value, not a `shown=`/`total=`
pair. A value of `0.90` cannot be a row count. Each needs a `docs/EVALS.md` anchor naming the
measurement that chose it; listing them beside truncation caps invites tuning them by intuition.

The **anchor** column is read from each constant's own trailing comment. **unsourced** means the
comment cites no measurement — the value came from somewhere, but not from anything a reader can
check. All 24 read unsourced today, which is the finding, not an omission: `kSpecificMinLen` has
the widest measured blast radius of any constant in this tree (14 invocations across 9 verbs, per
`docs/TUNING.md`) and its entire stated provenance is the parenthetical `(aider's)`. Sourcing them
means editing `src/`; a cited anchor that `docs/EVALS.md` does not contain makes this generator
refuse to write, so the column cannot be satisfied by pointing at nothing.

| constant | value | site | anchor | note |
| --- | --- | --- | --- | --- |
| `kBudgetHeadroom` | `0.90` | `src/serialize.h` | **unsourced** | — |
| `kCeilingFirstEntryTolerance` | `1.15` | `src/serialize.h` | **unsourced** | — |
| `kClassRowsDefaultMinChars` | `200` | `src/forclassrows.h` | **unsourced** | — |
| `kClassRowsMaxMinChars` | `100000` | `src/forclassrows.h` | **unsourced** | — |
| `kCommonNameDefThreshold` | `5` | `src/graph.h` | **unsourced** | >5 defs of the same name ⇒ common (aider's) |
| `kCoreBudgetShare` | `0.34` | `src/partition.h` | **unsourced** | — |
| `kExemplarCcxCeilFactor` | `4` | `src/exemplar.h` | **unsourced** | — |
| `kFilePriorTopM` | `10` | `src/filepool.h` | **unsourced** | rows pooled per file — caps what sheer file size can earn |
| `kFoldTypoLengthRatio` | `4` | `src/didyoumean.h` | **unsourced** | folded edit budget = min(limit, key.size() / 4) |
| `kForDocTopShareTenths` | `6` | `src/fordocbody.h` | **unsourced** | a file's top-ranked section that does not fit is an excerpt of up to this many tenths of the file's share |
| `kGeneratedMaxProseShare` | `0.15` | `src/docparse.h` | **unsourced** | of the document's bytes that are its own prose |
| `kGitWalkLogThresholdSeconds` | `30` | `src/gitmine.h` | **unsourced** | the slow-walk log's threshold (not a cut) |
| `kNewSymbolCeilingMul` | `4` | `src/quality.h` | **unsourced** | — |
| `kSpecificMinLen` | `8` | `src/graph.h` | **unsourced** | ≥8 chars …  (aider's) |
| `kStage2MaxWeightX10` | `1000` | `src/forstage2.h` | **unsourced** | — |
| `kStage2ShareMinRows` | `4` | `src/forstage2learn.h` | **unsourced** | in-file share needs a file of 4+ bodies |
| `kStemTokMaxShare` | `2` | `src/mention.h` | **unsourced** | code files sharing one folded stem |
| `kWorktreePriorCapPct` | `45.0` | `src/forworktreeprior.h` | **unsourced** | max edited-site bonus as % of top score (bench/learned/worktree_prior/replay.py) |
| `kWorktreePriorFileWindowRows` | `25` | `src/forworktreeprior.h` | **unsourced** | leading code rows checked for dirty-file overlap (bench/learned/worktree_prior/replay.py) |
| `kWorktreePriorMaxPeers` | `24` | `src/forworktreeprior.h` | **unsourced** | cap lifted non-site peers so large dirty files do not crowd page 1 (bench/learned/worktree_prior/replay.py) |
| `kWorktreePriorMinWordLen` | `4` | `src/forworktreeprior.h` | **unsourced** | minimum task subtoken length for dirty-file word gate (bench/learned/worktree_prior/replay.py) |
| `kWorktreePriorNamedRows` | `10` | `src/forworktreeprior.h` | **unsourced** | leading code rows checked for a task-spelled name or call-hop overlap (bench/learned/worktree_prior/replay.py) |
| `kWorktreePriorPeerCapPct` | `30.0` | `src/forworktreeprior.h` | **unsourced** | max 1-hop/same-file peer bonus as % of top score (bench/learned/worktree_prior/replay.py) |
| `kZoneDistanceThreshold` | `0.5` | `src/arch.h` | **unsourced** | \|A+I-1\| past this → classify into pain/useless |

## Caps, by file

One table for each file that declares a cap in today's `src/` (the totals above are the dated snapshot), and no parameter.

### `src/abicheck.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxStructsPerRef` | `12` | OUTPUT | display cap per ref (mirrors crossref::kStrayFilesPerRef); --detail lifts it |

### `src/accessshape.h`

Discloses: `loops_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxLoopsModeled` | `20000` | — | — |
| `kQueryBudget` | `50000` | — | — |

### `src/aliashop.h`

Discloses: `alias_depth_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kAliasHopDepth` | `4` | — | hops past the asked alias (a runaway guard; real chains are 1-3) |

### `src/answergrade.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kClosureFileCap` | `64` | — | hit files the closure classifies; past it the grade is set="floor" why="unscanned:N" |

### `src/argtypepick.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kArgTypeSigCap` | `16384` | — | --edit-check's kEditCheckSigCap: a longer signature is not read |

### `src/atoms.h`

Discloses: `count_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kAtomsQueryBudget` | `100000` | — | — |

### `src/backhops.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kBackHopWidth` | `16` | — | — |
| `kConnectDeclinedJointCap` | `3` | — | — |
| `kImpactRingRowCap` | `16` | — | — |
| `kImpactRingSlotDepth` | `3` | — | a field-only chain's depth; pathgaps.h pins it to kBridgeSlotCrossings |

### `src/binstale.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxTrackedFiles` | `20000` | — | — |

### `src/cachelint.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kCacheQueryBudget` | `100000` | — | — |

### `src/callhierarchy.h`

Discloses: `capped`, `closures_capped`, `via_macro_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kClosureRows` | `8` | — | rows per block; count= is the closure's distinct callees, capped="1" past it |
| `kMacroSeeThroughFiles` | `16` | — | — |

### `src/classheadmacro.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxClassHeadItems` | `8` | — | — |

### `src/cli.h`

Discloses: `capped`, `bridges_capped`, `count_capped`, `files_capped`, `inc_capped`, `mention_idents_capped`, `mention_syms_capped`, `modules_capped`, `rows_capped`, `sibs_capped`, `syms_capped`, `terms_capped`, `tests_capped`, `unflagged_capped`, `untested_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kConnectRadiusMax` | `12` | — | == connectcfg::kMaxRadius (static_assert at the seam in main.cpp) |
| `kExpandCeilingBodiesBytes` | `20000` | — | — |
| `kExpandCeilingBodyBytes` | `16000` | — | — |
| `kExpandCeilingFloorBytes` | `2000` | — | — |
| `kIntFlagMax` | `1000000000` | — | parsePosInt/parseNonNegInt's own overflow ceiling |
| `kPageValueMax` | `1000000000` | — | — |

### `src/cloneblock.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kBlockMaxBucket` | `64` | — | a selected gram in more bodies than this seeds nothing (boilerplate) |

### `src/cloneidiom.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForwarderMaxStatements` | `2` | — | — |
| `kIdiomMaxCondTokens` | `8` | BOUNDARY | `( a.b < Limit::Hi )` is 7; anything longer is not a scalar threshold |
| `kIdiomMaxLabelTokens` | `6` | BOUNDARY | `case Enum::Member :` |
| `kIdiomMaxReturnTokens` | `6` | BOUNDARY | `return Enum::Member ;` is 3; a call or an expression is not a table return |

### `src/clones.h`

Discloses: `type3_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kType3MaxBucket` | `1024` | INDEXING | skip fingerprint buckets larger than this (stop-gram cut) |
| `kType3MaxTokensForLcs` | `4096` | INDEXING | cap the LCS DP dimension per body (cost guard) |
| `kType3MaxWalkWorkers` | `8` | — | — |

### `src/commentcoherence.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kCommentCoherenceRowCap` | `40` | — | same shape as --readability's 40 |

### `src/contextratio.h`

Discloses: `defs_capped`, `files_capped`, `syms_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDefsPerNameCap` | `8` | — | — |
| `kFileRowCap` | `40` | — | — |
| `kSymbolRowCap` | `40` | — | — |

### `src/countdrift.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxListBytes` | `512` | — | — |

### `src/crossref.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxGitWorkers` | `12` | — | matches the ingest pool's measured ~12-way; these are |
| `kMaxRefs` | `512` | INDEXING | ref window — past it the newest refs are read, refs_omitted= counts the rest |
| `kMaxRenameProbeFiles` | `32` | INDEXING | HEAD copies one rename probe reads; past it the probe stops (a hint, never a claim) |
| `kMaxWorktreePaths` | `8192` | INDEXING | — |
| `kWhereisHits` | `60` | OUTPUT | — |
| `kWhereisParseMaxBlobs` | `256` | — | — |
| `kWhereisTextPreviewCapBytes` | `200` | OUTPUT | the printed preview, the ellipsis included |
| `kWhereisTextWholeMaxBytes` | `300` | OUTPUT | a line up to this prints whole, so a cut drops 100+ bytes |

### `src/darkflags.h`

Discloses: `capped`, `reads_capped`, `writes_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxAliasDepth` | `8` | INDEXING | — |
| `kMaxEnvNameLen` | `128` | BOUNDARY | longest plausible environment-variable name |
| `kMaxFlagFileBytes` | `67108864` | INDEXING | 64 MiB read cap; a file past it counts in oversize= (#699) |
| `kMaxReadWholeBytes` | `4194304` | INDEXING | 4 MiB read cap for every verb but --flags; a file past it is disclosed unread |
| `kMaxShellNesting` | `32` | INDEXING | — |
| `kMaxSitesShown` | `8` | OUTPUT | <read> sites per gate; a DEFAULT, raisable by --limit=N (effectiveRowCap), lifted by --detail |

### `src/declinedsites.h`

Discloses: `dc_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDeclinedSiteCandCap` | `8` | — | cand= entries per row on --legend=full; cand_more= counts the rest |
| `kDeclinedSiteCap` | `16` | — | <dc> rows per answer by default; --limit=N raises it (dc_next= does) |

### `src/decoratorrun.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxDecoratorLineBytes` | `512` | — | a longer line ends the run: a minified line is never scanned |
| `kMaxDecoratorLines` | `64` | — | a decorator longer than this is not read past |

### `src/defattrib.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDefTableCap` | `16` | — | — |

### `src/defectshape.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxDepth` | `24` | — | each hop (a word, a variable, a stage, a call) adds one |

### `src/defsdecl.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDeclCapBytes` | `120` | — | decl= is cut here (decl_cut="1"): a head, not a body |
| `kDeclGroupsMax` | `2` | — | a named-location answer: at most 2 definition groups for the name |

### `src/defsigswitch.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDefSigMaxBytes` | `90` | — | — |

### `src/defslookup.h`

Discloses: `alts_capped`, `to_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kAliasTargetCap` | `160` | — | a runaway guard: real alias targets are tens of bytes |
| `kDefsNamesMax` | `16` | — | — |

### `src/degradedscan.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDegradedScanFiles` | `32` | — | — |
| `kLexicalDefScanFiles` | `4096` | — | — |

### `src/didyoumean.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxEditDistance` | `3` | BOUNDARY | bandwidth cutoff: beyond this edit distance a "hint" is noise, not help |
| `kMaxEditDistance` | `3` | BOUNDARY | same bandwidth cutoff as didYouMean |

### `src/dmm.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kUnitComplexityLowRiskMax` | `5` | BOUNDARY | cyclomatic complexity |
| `kUnitInterfacingLowRiskMax` | `2` | BOUNDARY | parameters |
| `kUnitSizeLowRiskMax` | `15` | BOUNDARY | lines |

### `src/docdrift.h`

Discloses: `capped`, `failed_capped`, `weak_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxAnchorsShown` | `12` | OUTPUT | failed anchors per doc; a SECONDARY listing (pageview.h rule 6) — --detail lifts it, --limit does not |
| `kMaxClaimedLine` | `200000` | BOUNDARY | past this a "line number" is a hostile-input example, not a claim |
| `kMaxDecDigits` | `10` | BOUNDARY | overflow guard on a doc/code integer literal |
| `kMaxExtLen` | `6` | BOUNDARY | "cpp", "swift", "metal" — longer is not an extension |
| `kMaxFrontMatter` | `12` | — | — |
| `kMaxHexDigits` | `15` | BOUNDARY | …hex fits 15 nibbles in 64 bits with room to spare |
| `kMaxNameLen` | `96` | BOUNDARY | past this it is a sentence, not an identifier |
| `kMinMentionLen` | `4` | BOUNDARY | a backticked name shorter than this is prose, not code |
| `kMinValueNameLen` | `3` | BOUNDARY | …and the bar for a `= N` / `[N]` subject name |

### `src/editcheck.h`

Discloses: `capped`, `unflagged_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kEditCheckSpellingsShown` | `6` | OUTPUT | — |

### `src/editcheckdecl.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kEditCheckSigCap` | `16384` | — | disclosed as defaults_untied= beside a nonzero incompatible= |

### `src/editpreview.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kPreviewOverwriteBudgetBytes` | `4096` | — | — |

### `src/ensemble.h`

Discloses: `files_capped`, `findings_capped`, `syms_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kEnsembleFileRowCap` | `20` | — | — |
| `kEnsembleSymbolRowCap` | `40` | — | — |
| `kOrdinalWindowCap` | `40` | — | — |

### `src/epmanifest.h`

Discloses: `entries_capped`, `groups_capped`, `used_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForEpEntryRows` | `12` | — | entries shown per group |
| `kForEpGroupRows` | `4` | — | groups per answer |
| `kForEpUsedAtRows` | `3` | — | consumer sites shown per group (used_total= counts all) |

### `src/eval.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxSample` | `80` | INDEXING | — |
| `kMaxScored` | `4000` | INDEXING | — |

### `src/exemplarfamily.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kExemplarBodyScanMaxLoc` | `4000` | — | a registry or instance candidate longer than this is not read (runaway guard) |
| `kExemplarContractRows` | `8` | — | interfaces printed; n= counts all |
| `kExemplarMemberRows` | `4` | — | <m> rows printed (typical first); the rest are counted in n= |
| `kExemplarPhraseWordsMax` | `4` | — | words of X read after the trigger |
| `kExemplarTouchLineMax` | `120` | — | bytes of the mentioning line printed (cut="1" when longer) |
| `kExemplarTouchRows` | `5` | — | <touch> rows printed; <touch_list total=> counts all |

### `src/expand.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kExpandMaxPer` | `8` | OUTPUT | — |
| `kExpandMaxSeeds` | `8` | OUTPUT | out-of-range env means OFF, never a clamp-and-guess |

### `src/expandwindow.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kExpandWindowMaxStructLines` | `80` | — | structural lines kept past the head, at most |

### `src/fieldaffinity.h`

Discloses: `capped`, `aggs_capped`, `as_loops_capped`, `as_query_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxAggsModeled` | `8000` | INDEXING | refusal bound on the whole-repo modelling pass |
| `kMaxFieldsShown` | `32` | OUTPUT | per struct (touched fields only) |
| `kMaxFnsShown` | `8` | OUTPUT | per struct |
| `kMaxPairsShown` | `12` | OUTPUT | per struct |
| `kMaxScopeChars` | `120` | OUTPUT | displayed prefix of a PROFILE_SCOPE description |
| `kMaxStructsShown` | `20` | OUTPUT | whole-repo form: the ranked head, `capped="1"` past it |

### `src/filepool.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kPoolLiftFiles` | `10` | — | FIXED, not a grid axis: the @10 window is what this targets |
| `kPoolMaxTopK` | `32` | — | env values outside range mean OFF, never a clamp-and-guess |

### `src/flipimpact.h`

Discloses: `capped`, `hosts_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxBindings` | `32` | INDEXING | value-style constants tracked — bounds pass B's needle count |
| `kMaxChainDepth` | `8` | INDEXING | alias-chain depth cap (mirrors darkflags::kMaxAliasDepth) |
| `kMaxFamily` | `64` | INDEXING | gates one flip may light — an alias fan-out past this is a table, not a switch |
| `kMaxFlipRows` | `25` | OUTPUT | per emitted list; a DEFAULT --limit=N raises and --detail lifts |
| `kMaxNearMisses` | `5` | OUTPUT | "did you mean" suggestions on an unknown gate name; --limit=N raises it |

### `src/foractline.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kActRows` | `3` | — | see the header: GA1 DEV page 1, the largest N inside a ~120 B median element |

### `src/foraliashop.h`

Discloses: `capped`, `depth_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kAliasHopSigBytes` | `240` | — | a declaration's text is cut here (cut="1"); a runaway guard |

### `src/foranswerfirst.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kCallersPromoteMaxCount` | `8` | — | — |
| `kGuardTailRows` | `24` | — | — |
| `kGuardTailRowsBody` | `12` | — | — |

### `src/forbindhop.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kBindHopRows` | `3` | — | <bind> rows per answer (a spew guard; bind_more= counts the rest) |

### `src/forbudgetfit.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForBudgetRowFloor` | `4` | — | the <sigs> rows never shed: kForSoftBudgetNote's "rank 1..4 rows always ship" |

### `src/forcallerhop.h`

Discloses: `capped`, `d2_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForCallerHopDepth2Rows` | `4` | — | — |
| `kForCallerHopRows` | `16` | — | — |
| `kForRankedHopHeadRows` | `3` | BOUNDARY | r=1..3: the emitted head the seed is read from |
| `kForRankedHopMaxCallers` | `3` | BOUNDARY | the narrow-funnel bar: a wider fan-in is the callers verb's page, not a chain |

### `src/forclassrows.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kClassRowsMaxWindow` | `40` | — | — |
| `kClassRowsScan` | `2000` | — | replacements come from the best 2000 positive rows |

### `src/forctorhop.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForCtorHopCap` | `16` | — | callee names listed on ctor_calls=; the rest counted in ctor_calls_more= |

### `src/fordeclrow.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForDeclRowsCap` | `8` | — | <d> rows in one <decl_rows> (runaway guard; a cut says shown= and next=) |

### `src/fordispatchhop.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForDispatchCtorRows` | `4` | — | constructor-caller rows per call |
| `kForDispatchHeldRows` | `2` | — | held-as declaration rows per call (DISPATCH-HELD-AS) |
| `kForDispatchHopRows` | `8` | — | candidate rows per call |

### `src/fordocbody.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForDocBodyFiles` | `3` | — | doc files whose sections are served (first shown first) |
| `kForDocBodyTriggerRows` | `10` | — | file-tail <t> files the trigger reads (the first ones in rank order) |

### `src/fordottedstring.h`

Discloses: `rows_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForDottedLoaderNamedMax` | `3` | — | more functions than this name the constant: a generic word, no loader= (loaders= counts them) |
| `kForDottedStringRows` | `3` | — | <ds> rows per answer (capped=1 next= beyond it) |

### `src/forfilepage.h`

Discloses: `capped`, `bytes_capped`, `dirs_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForFilePageCallerFiles` | `3` | — | caller files named per def (by_total= counts all) |
| `kForFilePageDefRows` | `40` | — | def rows per file |
| `kForFilePageDirFiles` | `6` | — | files of a named directory given a page each |
| `kForFilePageListFiles` | `8` | — | paths listed when a name matches several files |
| `kForFilePageMaxAnchors` | `2` | — | file tokens of one subject given a page |
| `kForFilePageMaxBytes` | `16384` | — | the whole page: no file or directory starts past it (the first always does) |
| `kForFilePageNextDepth` | `16` | — | calls the next= closure walks from main (said in the legend: a cap, not a fact) |
| `kForFilePageSigBytes` | `160` | — | one def row's signature text |
| `kForFilePageTopBytes` | `2048` | — | top-level bytes served per file |
| `kForFilePageTopLines` | `40` | — | top-level lines served per file |

### `src/forfilesyms.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForFileSymsFiles` | `6` | — | shown files whose symbols are candidates (files_total= when more were shown) |
| `kForFileSymsHeadRows` | `8` | — | head <d> rows whose callees by="callee" reads (head= when fewer) |
| `kForFileSymsInitHeadRows` | `5` | — | head <d> rows (plus the re-export walk's <def> rows) by="init" reads |
| `kForFileSymsRowsPerRule` | `3` | — | rows per rule (name_total= / callee_total= when cut) |

### `src/forfold.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForBodyFoldBudgetBytes` | `4000` | — | — |
| `kForBodyFoldRows` | `3` | — | — |

### `src/forgiven.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kGivenHeadRows` | `20` | — | reranked function rows placed under the sites (the study graded @5/@10) |
| `kGivenMaxDefsPerSelector` | `4` | — | a selector naming more definitions than this is too ambiguous to use |
| `kGivenMaxSites` | `8` | — | selectors read from one --given list |
| `kGivenTopFiles` | `10` | — | the study's pool: the top 10 files of the answer... |

### `src/forgraphpull.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kGraphPullMaxPct` | `1000` | — | — |
| `kGraphPullMaxSeeds` | `10` | — | — |
| `kGraphPullMaxSiblings` | `32` | — | a base with more implementor files than this couples none of them to each other |

### `src/forgraphverb.h`

Discloses: `path_from_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kPathFromReachMaxNodes` | `4096` | — | runaway guard on A's forward walk; past it every caller of A stays where it ranked |
| `kPathGapSideRows` | `10` | — | rows per side of a <path_gap>; the rest is count= and next= |

### `src/forimportspec.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kImportSpecDepth` | `12` | — | statements one walk follows from the entry |
| `kImportSpecMaxStates` | `256` | — | (file, name) states one walk visits; past it the walk says capped="1" |

### `src/forinfile.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kClassMemberMaxMembers` | `8` | — | — |
| `kClassMemberMaxSeeds` | `40` | — | — |
| `kInFileMaxFiles` | `20` | — | env values outside the ranges mean OFF, never a clamp-and-guess |
| `kInFileMaxRows` | `8` | — | — |

### `src/forkeybody.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kKeyBodyMax` | `5` | — | key bodies one answer carries; past it the block says capped="1" and next= the first not shown |

### `src/forliteral.h`

Discloses: `capped`, `lit_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForBareFlagMaxSites` | `8` | — | WHOLE-TOKEN: a bare kebab token with more source sites is prose, not one option |
| `kForFlagDefaultMaxBytes` | `80` | — | def= text |
| `kForFlagOwnerMaxLines` | `8` | — | a constant write outside any function names the owner type within this many lines above it |
| `kForFlagWriteHits` | `4096` | — | the field's sites read for a constant write (past it: floor=1) |
| `kForFlagWriteRows` | `2` | — | constant writes of the default's field listed (ld rows) |
| `kForLiteralBodyCapBytes` | `3000` | — | a short body over this many bytes is still served as an excerpt <x> |
| `kForLiteralContextRows` | `2` | — | string sites outside any function served with the lines after them |
| `kForLiteralFileMaxSegments` | `4` | — | a dotted word of this many segments or more is a key even when its last one is an extension (`envoy.filters.http.lua`) |
| `kForLiteralMinBareCaps` | `10` | — | — |
| `kForLiteralOtherHits` | `6` | — | comment/test/doc locations shown as a set, or left to next= |
| `kForLiteralRankedRows` | `256` | — | source sites ordered for the rows (past it: counted in src=, not ranked) |
| `kForLiteralRegistrationRows` | `2` | — | shape=dotted: row slots kept for quoted sites outside any function (a registration) whatever the reader count |
| `kForLiteralSiteRows` | `8` | — | <ls> rows shown (a runaway guard: shown=/src= count, next= offers a grep follow-up) |
| `kForLiteralTierFiles` | `64` | — | source hit files classified (k=); past it k="?" |
| `kForRegLineHits` | `8` | — | shape=table: later hits on one line kept to try as a registration argument (the first is the site) |
| `kForTableByteCap` | `40000` | — | shape=table: all its <lit> elements together, cut on a row boundary (runaway guard: a 16 KB cap loses ld-nushell-07) |
| `kForTableContextRows` | `4` | — | shape=table: table rows served with the lines after them |
| `kForTableMaxAnchor` | `60` | — | a longer backticked span is no anchor |
| `kForTableRankedRows` | `4096` | — | shape=table: source sites read for a table row and ordered (a registry past the readers in path order must still rank first) |
| `kForTableReaderFiles` | `16` | — | REG-READER: caller files read for them, by path (past it: readers= is a floor) |
| `kForTableReaderRows` | `2` | — | REG-READER: <lr> reads of a subscript row's table listed (readers= counts all) |
| `kForTableRows` | `32` | — | shape=table: <ls> rows per anchor (next= offers a grep follow-up) |
| `kForVerbatimMaxSites` | `3` | — | MSG-VERBATIM: a cue-less whole text with more source sites is no single message |

### `src/forliteralrank.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kLineAnchorMaxAnchors` | `16` | — | `path#L..` / `path:N` marks read from the text |
| `kLineAnchorMaxLifts` | `6` | — | definitions all marks together may lift |
| `kLineAnchorMaxPerAnchor` | `3` | — | definitions one mark may lift (a range can touch several functions) |
| `kLineAnchorMaxSpan` | `400` | — | a longer range is read as its first lines |
| `kLitRankMaxLifts` | `4` | — | definitions all runs together may lift |
| `kLitRankMaxOwners` | `3` | — | definitions one run may lift |
| `kLitRankMaxPatterns` | `6` | — | whole runs scanned, longest first; and as many of their one-word-shorter windows |
| `kLitRankMaxRawHits` | `64` | — | a run with more sites corpus-wide (any tier) is prose |
| `kLitRankMaxSites` | `6` | — | ...and so is one with more SOURCE sites than this |
| `kLitRankMaxSpan` | `400` | — | a quoted span longer than this is a pasted block, read run by run all the same, but its close is not looked for further |
| `kTraceFrameMaxFrames` | `32` | — | frames read from the text |
| `kTraceFrameMaxLifts` | `3` | — | innermost in-corpus frames lifted |

### `src/forltrfeatures.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kLtrMaxExtraRows` | `2000` | — | generated (non-head) rows, in seed order, at most |
| `kLtrMaxHops` | `4` | — | hop distances are walked this far; further reads kLtrMaxHops + 1 |
| `kLtrMaxPath` | `4096` | — | — |
| `kLtrRankedRows` | `1000` | — | the ranked head: rows of positive final score, best first |
| `kLtrSeedFiles` | `10` | — | every definition of this many top files is a candidate |
| `kLtrSeedRows` | `20` | — | graph / class neighbours are generated from this many top rows |

### `src/forltrrerank.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kLtrMaxLeafShift` | `30` | — | — |
| `kLtrMaxRerankRows` | `200` | — | RIPWIRE_LTR_ROWS's range: the rows the feature dump trains on |
| `kLtrMaxTreeDepth` | `16` | — | — |
| `kLtrMaxTrees` | `4096` | — | a RIPWIRE_LTR_MODEL table's bounds (the compiled one is far inside them) |

### `src/formanifest.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kCMakeMaxCallLines` | `16` | — | CMake call lines read for one call; a longer call still names its target (its first argument), but an IMPORTED / ALIAS past this is not seen |
| `kManifestFileRows` | `3` | — | manifests printed (files= counts every manifest holding an anchor) |
| `kManifestLineMax` | `120` | — | bytes of a defining line printed (cut="1" when longer) |
| `kManifestRowsPerFile` | `3` | — | defining lines printed per manifest (rows= counts its matching lines) |

### `src/formembers.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForMemberNameCap` | `8` | — | — |

### `src/formultigold.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMultiGoldMaxRows` | `10` | — | — |
| `kMultiGoldMaxWindow` | `200` | — | — |

### `src/fornoisetier.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kAmalgamMaxKeyFiles` | `8` | — | a key in more files than this is a common name, not a copy |
| `kAmalgamPartMaxPct` | `50` | — | a restated file is a PART only when it holds at most this % of the |
| `kDocsTierMaxCoverPct` | `90` | — | ... except docs: a component library ships one demo per component, often |
| `kNoiseTierMaxCoverPct` | `50` | — | a tier covering this % of code files or more is inert ... |
| `kVendoredMaxDefPct` | `50` | — | a vendored root holds under this % of the tree's bodied definitions: a |
| `kVendoredMaxHostRefPct` | `10` | — | a vendored root's references to names only the HOST defines stay under |
| `kVendoredSpreadMinFiles` | `2` | — | a holder signing this many code files outside its main top-level |

### `src/foronesidereach.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kOneSideMaxEndpointDefs` | `32` | — | (E): definitions one endpoint name may place (more: a namesake flood, the rule is off) |
| `kOneSideReachHops` | `3` | — | (S): calls a side walk follows from an endpoint |
| `kOneSideRootPathMaxHops` | `6` | — | (M): the longest A -> B path read as a root/sink question (two side walks) |

### `src/forowner.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForBodySlotMaxBytes` | `6000` | — | — |

### `src/forpage.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForPageRowsDefault` | `40` | OUTPUT | `--for --limit=N` with no N is never accepted (the flag refuses 0); |
| `kForPageUnionSymbolCap` | `8` | INDEXING | symbols per file whose term masks join that file's union |
| `kForThinMinFiles` | `3` | — | a ranked head over fewer files than this ⇒ thin |

### `src/forpagebudgetswitch.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kExploratoryCapBytes` | `10000` | — | — |
| `kLookupCapBytes` | `7000` | — | — |
| `kPageCapPercent` | `100` | OUTPUT | % of today's page 1; a cut row is on page 2 (root next=), disclosed by budget_bytes= page= withheld_bytes= |

### `src/forqsites.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxSitesPerTok` | `150` | — | a token with more lines than this is not a lead |

### `src/forreadercallers.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kReaderCallerRows` | `12` | — | <lc> rows per <lit> |

### `src/forreexport.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kReexportDefCap` | `2` | — | definitions per word that carry a chain |
| `kReexportNameCap` | `3` | — | task words served |
| `kReexportRowCap` | `8` | — | hop rows per definition (BFS order); the rest counted in total= |
| `kReexportSpellingCap` | `256` | — | spellings one walk visits; past it total= is a floor (capped="1") |
| `kReexportUseCap` | `2` | — | use-site rows per definition, from task-named files |
| `kShortKeyRows` | `6` | — | rows per rung (a runaway guard; total= counts all) |

### `src/forrowfeatures.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kRowFeaturesBeyondRows` | `20` | — | ranked candidates past the cut, listed so a near miss has a line |
| `kRowFeaturesMaxHops` | `4` | — | graph distance is walked this far (undirected); further reads -1 |
| `kRowFeaturesMaxPath` | `4096` | — | — |

### `src/forrowsignal.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kRowSignalMaxChars` | `100000` | — | — |
| `kRowSignalMaxWindow` | `200` | — | — |

### `src/forselfhook.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForSelfHookCandidateRows` | `4` | — | base definitions named when the order picks none provably |
| `kForSelfHookMethodRows` | `4` | — | served methods per answer |
| `kForSelfHookSiteRows` | `3` | — | base-class sites per served method |

### `src/forsiblingdemote.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kOwnerNearRows` | `4` | — | (K3): the <d> rows right above that may name the owner |

### `src/forskeleton.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kClusterFloorFiles` | `40` | — | a directory over max(this, kClusterSharePct of production) is clustered |
| `kClusterMinFiles` | `3` | — | a cluster under this many files joins its directory's ~{rest} row |
| `kEntryCap` | `6` | — | program + package entries on the entry: line |
| `kPackageEntryCap` | `4` | — | — |
| `kSkeletonMaxDirs` | `24` | — | the directory split stops at this many rows (stage 0 shape E) |

### `src/forslots.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForSlotByCap` | `4` | — | — |
| `kForSlotCap` | `16` | — | — |

### `src/forstage2.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kStage2MaxHeadRows` | `200` | — | — |
| `kStage2StatFiles` | `10` | — | idf / avgdl over the functions of this many leading files |

### `src/forstage2learn.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kStage2CallerRows` | `5` | — | caller terms read the 5 best-covering callers |
| `kStage2MaxLeafShift` | `30` | — | — |
| `kStage2MaxTreeDepth` | `16` | — | — |
| `kStage2MaxTrees` | `4096` | — | — |

### `src/forstage2topfile.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kTopFileCountRows` | `20` | — | n20: a file's rows among the first 20 |
| `kTopFileRows` | `5` | — | the candidates come from the first kTopFileRows sorted rows |

### `src/fortailterms.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kTailTermMaxWords` | `64` | — | — |

### `src/fortinyshape.h`

Discloses: `d2_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kEdgeCap` | `4` | — | — |
| `kSpreadEdgeMax` | `6` | — | — |
| `kTinyRows` | `8` | — | ranked rows listed (and searched for the named symbol): ~8 x 45 B of lines |

### `src/fortracepin.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kTracePinMaxK` | `8` | — | — |

### `src/forunused.h`

Discloses: `capped`, `bytes_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForUnusedDirFiles` | `6` | — | files of a named directory given a table |
| `kForUnusedExtraFiles` | `400000` | — | unindexed files visited in one answer |
| `kForUnusedMaxBytes` | `32768` | — | the whole block: no further file starts past it |
| `kForUnusedRowsPerFile` | `150` | — | printed rows of one file (shown= capped=1 and the counts stay whole) |
| `kForUnusedSitesShown` | `2` | — | at= sites on one row |
| `kMaxLinesUp` | `24` | — | — |
| `kMaxLinesUp` | `400` | — | — |

### `src/forworktreeprior.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kWorktreeDiffMaxBytes` | `8388608` | — | cap streamed git diff bytes before degrading to unavailable |
| `kWorktreeDiffMaxHunks` | `4096` | — | cap streamed git diff hunks before degrading to unavailable |
| `kWorktreeMaxSpellingProbes` | `64` | — | bound Git children even when the read deadline is disabled |

### `src/gitmine.h`

Discloses: `coboost_commits_capped`, `coboost_partners_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kChurnMergeBombMaxFiles` | `100` | INDEXING | the churn rankers' merge-bomb rule; skipped commits are disclosed as <recent merge_bombs_skipped=> |
| `kCoBoostMaxFilesPerCommit` | `30` | INDEXING | same bulk-commit cap as the other co-change miners here |
| `kCoBoostMaxPartnerFiles` | `8` | INDEXING | strongest partners only, by (deg desc, path asc) |
| `kCoBoostMaxSymbolsPerFile` | `3` | INDEXING | per partner file: its top-3 symbols by (lens score desc, id asc) |
| `kCoTailSameDirMaxFiles` | `20` | — | — |
| `kGitReadMaxSeconds` | `20` | — | — |
| `kGitWalkMaxSeconds` | `90` | — | — |
| `kGitWalkMaxSilenceSeconds` | `20` | — | — |

### `src/gitoracle.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxNameLen` | `96` | BOUNDARY | past this it is a minified blob, not an identifier |
| `kMaxNamesTracked` | `2000000` | INDEXING | map bound; 44,904 on the deepest repo measured |
| `kMaxProbeCommits` | `40000` | INDEXING | walk bound — past it, misses are "unknown", never "never" |
| `kMinNameLen` | `4` | BOUNDARY | — |

### `src/gitrootfacts.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kGitDiscoveryMaxLevels` | `64` | — | — |

### `src/gitstampcache.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxRows` | `4096` | — | — |

### `src/gitwalklog.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kGitWalkLogMaxBytes` | `1048576` | — | rotate the slow-walk log to .1 past 1 MiB |

### `src/gomethodset.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kGoTypeParamMax` | `64` | — | a list longer than this is unread (the position byte stays printable) |
| `kPromoteDepth` | `4` | — | embedded levels a promotion walk reads |

### `src/graph.h`

Discloses: `files_capped`, `importers_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kChaConeCap` | `4096` | INDEXING | per-walk discovery cap, unchanged from the per-call walk |
| `kImpactFileRollupCap` | `20` | — | — |
| `kImpactTypeRollupBandMax` | `200` | — | — |
| `kImportTierRollupDirDepth` | `2` | — | — |
| `kJsReexportHops` | `4` | — | re-export hops an import pin follows (kPythonReexportHops' bound) |
| `kMaxAliasDepth` | `8` | INDEXING | — |
| `kMaxEdges` | `256` | — | total emitted edge cap |
| `kMaxNodes` | `96` | — | total emitted node cap (§3 size caps) |
| `kMaxRadius` | `12` | — | — |
| `kMaxTerminals` | `16` | — | >16 is the CALLER's usage error; the core CLAMPS (never ASSUMEs on hostile input) |
| `kMemberSpellingsShown` | `6` | OUTPUT | — |
| `kPythonReexportHops` | `4` | — | member-import hops provenBasesOf follows (a package re-exporting a re-export) |
| `kUnresolvedNamesCap` | `8` | OUTPUT | — |

### `src/grepcarrier.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kGrepCarrierShown` | `3` | — | reads_at= sites and vals= entries printed per row (reads=/vals_total= count all) |

### `src/handlershape.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMentionsNameMaxDepth` | `512` | INDEXING | undisclosed: a deeper subtree answers "mentions it", so a log-only handler that deep is never flagged |
| `kTsHelperHops` | `1` | — | the try body's own calls, then one helper hop: "within depth 2" |

### `src/handoff.h`

Discloses: `capped`, `syms_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kHandoffCochangeRows` | `8` | OUTPUT | heuristic co-change rows shown |
| `kHandoffDocRows` | `4` | OUTPUT | heuristic doc pointers shown |
| `kHandoffNoteRows` | `8` | OUTPUT | heuristic note rows shown |
| `kHandoffSymbolsPerCodeFile` | `50` | OUTPUT | — |
| `kHandoffSymbolsPerDocFile` | `12` | OUTPUT | — |

### `src/hopbody.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kHopBodyCapBytes` | `4000` | — | — |
| `kPathHopBodyMaxHops` | `2` | — | — |
| `kWrapperFollowDepth` | `2` | — | — |
| `kWrapperFollowMax` | `3` | — | — |

### `src/hoprecord.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kHopCallMaxBytes` | `120` | — | call= cap (U+2026 marks a cut) |
| `kHopCallMaxLines` | `3` | — | a call whose arguments continue joins up to this many lines |
| `kHopSigMaxBytes` | `160` | — | sig= cap on a hop (cleanSig's own 240 cap applies first) |

### `src/htmldoc.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxNameBytes` | `160` | — | — |

### `src/impactptrswitch.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kImpactFullRows` | `10` | — | the direct callers first (graph.h orderImpactRows: depth, production, rank) |

### `src/infra/blanktext.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kBlankSpellingMaxCodePoints` | `8` | — | — |

### `src/infra/diagnostics.cpp`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kCapacity` | `64` | — | sites a base child's notices adopt; past it a site may print twice (stderr only) |
| `kNoticeByteCap` | `4096` | OUTPUT | a longer notice is cut and says so: " ... [notice truncated: kept K of N bytes]" |

### `src/infra/fieldid.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kFieldIdCapacity` | `64` | — | — |

### `src/infra/os_win32_logic.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kExtendedLengthThresholdUnits` | `248` | BOUNDARY | — |

### `src/infra/profilePmc.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxEvents` | `8` | — | — |

### `src/infra/sortutil.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kRadixThreshold` ×2 | `2048` | BOUNDARY | — |

### `src/infra/strkern.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxBlockBytes` | `32` | — | — |
| `kMultiFingerprintMax` | `3` | — | table pairs: past three bytes the verify is cheaper than another AND |
| `kMultiNeedleMax` | `8` | — | one bucket bit per needle in a byte lane |

### `src/infra/tsparent.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kChainCapacity` | `512` | — | deeper than any real file's nesting but the adversarial ones |

### `src/ingest.h`

Discloses: `ellipsis_capped`, `hits_capped`, `unmatched_member_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kBinarySniffCap` | `4096` | — | NUL-byte sniff window |
| `kMaxAstQueryNesting` | `256` | BOUNDARY | — |
| `kMaxSkipRowsPerClass` | `500` | OUTPUT | — |
| `kUnreachableMaxHits` | `5000` | — | — |

### `src/ingest_astquery.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxEditDistance` | `3` | BOUNDARY | same bandwidth as didYouMean()'s symbol-name cutoff |

### `src/ingest_binds.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxLinks` | `5` | — | torch . ops . ns . op . overload |

### `src/ingest_metrics.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDispatchArmMaxRows` | `40` | — | — |
| `kSteerMinRows` | `51` | — | — |

### `src/ingest_model.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kRadixThreshold` | `64` | BOUNDARY | — |

### `src/ingest_names.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kExtendChainCap` | `16` | INDEXING | factory-of-a-factory links the receiver rule follows (nunjucks: 2); past it, no class |
| `kMaxChainSegments` | `16` | — | — |
| `kMaxQualifierHops` | `32` | INDEXING | `a::b::c::…` past 32 segments is not written C++ |

### `src/ingest_parsepool.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kCapPerThread` | `256` | — | — |
| `kMaxParseWorkers` | `256` | — | — |
| `kMaxPendingParsedFiles` | `4` | — | — |
| `kParseWorkerCeilingFloor` | `8` | — | — |

### `src/ingest_relations.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kBaseScopeScanCap` | `4096` | INDEXING | statements the unindexed scope scans read (not the index) |
| `kMacroTemplateArgsMaxBytes` | `1024` | — | — |
| `kMaxImportContainerDepth` | `256` | INDEXING | — |

### `src/ingest_rest.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxRestDepth` | `64` | — | — |
| `kMaxRestName` | `256` | — | a longer "target" is a sentence, not a name |
| `kMaxRestUnits` | `20000` | — | — |
| `kMaxRoleBytes` | `400` | — | a role's closing backtick must be this near, on one paragraph |

### `src/ingest_rustmacroargs.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMacroArgNestingDepth` | `16` | INDEXING | — |

### `src/ingest_sidecap.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kSideDepthStd` | `256` | INDEXING | FFI / routes / bindings / type aliases — their own guard |
| `kSideDepthUses` | `512` | INDEXING | value-uses — twice the others, as it always was |

### `src/ingest_valuerefs.h`

Discloses: `value_refs_depth_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kScanCap` | `4096` | — | — |
| `kScanCap` | `512` | — | — |
| `kVrDottedFlowMaxBytes` | `400` | — | STRING-IMPORT: a sink's flow-token list over this carries none (it joins no constant) |
| `kVrDottedStringMaxBytes` | `200` | — | STRING-IMPORT: a longer string is no module path (no fact, no disclosure: nothing is cut) |
| `kVrMaxDepth` | `512` | INDEXING | the value-uses pass's own depth guard (ingest_sidecap.h kSideDepthUses); a cut is disclosed as value_refs_depth_capped= (valuerefs.h) |
| `kVrTextCap` | `96` | — | a written slot / callee longer than this is cut with "…" |

### `src/jsrunner.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxTsModulesWalked` | `64` | BOUNDARY | past it the walk is cut and the answer is run_unknown="1", never a guessed command |

### `src/landingplan.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxPlanScout` | `12` | OUTPUT | — |
| `kPlanScoutFileBudget` | `8192` | — | — |

### `src/lanes.h`

Discloses: `capped`, `blast_capped`, `symbols_capped`, `tests_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxBlastFiles` | `40` | — | blast-radius file rows per lane; total + capped always reported |
| `kMaxTestRows` | `40` | — | tests_to_run rows per lane; same "never drop without a number" |

### `src/layout.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxAssertChars` | `220` | OUTPUT | the displayed prefix of a static_assert's text |
| `kMaxDefsShown` | `24` | BOUNDARY | a name defined more often than this is a generic, not a mirror |
| `kMaxExtentParens` | `64` | BOUNDARY | `(` nesting DEPTH an extent expression may reach (IntEval recurses per level) |
| `kMaxMacroDepth` | `4` | INDEXING | object-like macro expansion depth for a type name |
| `kMaxNestDepth` | `8` | INDEXING | nested-aggregate resolution depth (a cycle stops here) |

### `src/lexical.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxAnchorDefs` | `3` | — | — |
| `kMaxIdentifierLookupWords` | `2` | — | — |
| `kMaxLen` | `64` | — | — |
| `kMaxShown` | `4` | OUTPUT | — |
| `kMaxUniqueQueryTerms` | `1024` | INDEXING | — |

### `src/likely.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kLikelyRowsShown` | `8` | — | rows a likely-to-change-too list shows (the rest are counted, likely_total=) |

### `src/limitwarn.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kLimitWarnLines` | `5` | — | — |

### `src/lintcatalog.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxEditDistance` | `3` | BOUNDARY | same bandwidth cutoff as didYouMean() |

### `src/lintrules.h`

Discloses: `count_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kLintMaxPerRule` | `5000` | — | — |

### `src/listedin.h`

Discloses: `capped`, `files_capped`, `manifests_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kListedShownFiles` | `16` | — | distinct shown files whose ancestors are read |

### `src/ltrmodel_gen.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kLtrRerankRows` | `50` | — | the ranked head the model was trained to reorder |

### `src/main.cpp`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxUnservedSelectors` | `16` | — | — |
| `kRecentRows` | `40` | — | F3: ~45 B a row; the file-level answer, not the file list |

### `src/mapinventory.h`

Discloses: `dirs_capped`, `entries_capped`, `names_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kInventoryCountOnlyCap` | `32` | — | — |
| `kInventoryDirCap` | `2048` | — | — |
| `kInventoryEntryCap` | `256` | OUTPUT | — |
| `kInventoryNameCeiling` | `2000` | OUTPUT | — |

### `src/mcp.h`

Discloses: `hits_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMcpStdioLineMaxBytes` | `33554432` | — | 32 MiB |

### `src/mcpedit.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxEditDistance` | `3` | BOUNDARY | the read verbs' bandwidth (didyoumean.h::didYouMean) |
| `kReceiptRegionBudgetBytes` | `2048` | — | — |

### `src/mcpindex.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxWatchedDirs` | `16384` | — | past it the watcher is not armed: stat-sweep freshness, answers unchanged |

### `src/mcpjson.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kFrameEchoCaptureBytes` | `240` | — | > mcprefusal.h's kMcpEchoMaxBytes, so the cap still shows |

### `src/mcprefusal.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxEditDistance` | `3` | BOUNDARY | same bandwidth cutoff nearestName searches within |
| `kMaxEditDistance` | `3` | BOUNDARY | — |
| `kMcpEchoMaxBytes` | `160` | — | — |

### `src/mcpverbs.h`

Discloses: `capped`, `blast_radius_capped`, `calledBy_capped`, `forgotten_capped`, `hits_capped`, `siblings_capped`, `unindexed_candidates_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kBatchCap` | `16` | — | max sub-queries processed per batch; excess is REPORTED, never silently dropped |
| `kMcpPageValueMax` | `1000000000` | — | == cli.h's kPageValueMax |
| `kMcpRecallTopKMax` | `1000` | — | — |
| `kOtherDefCap` | `4` | OUTPUT | disclosure, not a listing — cap the tail |

### `src/mention.h`

Discloses: `doc_mentions_capped`, `mention_files_capped`, `mention_idents_capped`, `mention_syms_capped`, `mention_tokens_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDocMentionMaxAnchors` | `8` | INDEXING | consult only the current top-N anchors |
| `kDocMentionMaxDocsPerAnchor` | `2` | INDEXING | strongest-anchor-first, capped per anchor |
| `kDocMentionMaxDocsTotal` | `6` | INDEXING | global cap — bounds token cost regardless of fan-out |
| `kMentionMaxDirectSymbols` | `8` | INDEXING | directly-named (Scope.name / identifier) symbols, task-text order kept |
| `kMentionMaxFiles` | `4` | INDEXING | strongest evidence only: files named first in the text |
| `kMentionMaxIdentLifts` | `2` | INDEXING | identifier-resolved symbols admitted per task, task-text order |
| `kMentionMaxNameFiles` | `3` | BOUNDARY | the same specificity bound as lexical.h kMaxAnchorDefs |
| `kMentionMaxNamedIdents` | `64` | INDEXING | — |
| `kMentionMaxRawTokens` | `16` | INDEXING | extraction cap: first N candidate mention tokens, text order |
| `kMentionMaxSymbolsPerFile` | `3` | INDEXING | per mentioned file: its top symbols by (lens score desc, id asc) |
| `kNamesakeMaxFiles` | `12` | — | the same flood bound as subjectanchor.h kSubjectMaxDefs |
| `kStemTokMaxBytes` | `64` | — | — |
| `kStemTokMaxFiles` | `3` | — | files lifted per task, heaviest first |
| `kStemTokMaxKeys` | `8` | — | stem-matching words weighed (text order) |
| `kStemTokMaxWords` | `1024` | — | distinct folded task words read (text order) |

### `src/model.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxWorkspaceRoots` | `16` | — | — |

### `src/namingconsistency.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kRowCap` | `40` | — | same shape as --hotspots/--readability's 40 |

### `src/naminglens.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kConfusableGroupMax` | `512` | — | beyond this many co-visible names the O(n²) pair scan |

### `src/nextverb.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kNextAttrMaxBytes` | `120` | — | — |

### `src/nonlocalstate.h`

Discloses: `cells_capped`, `decls_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kCellsPerRowCap` | `12` | — | — |
| `kDeclMatchBudget` | `40000` | — | — |
| `kMaxCells` | `2048` | — | — |
| `kRowCap` | `40` | — | — |

### `src/notestale.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kStaleCacheMaxRows` | `4096` | — | a blow-up guard: past it only this run's rows are kept |

### `src/notfoundtext.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kNotFoundTextFiles` | `512` | — | hit files read for the whole-word test |
| `kNotFoundTextRows` | `20` | — | <text> rows printed (text_files= counts every file) |

### `src/outputceiling.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kInlineCapBytesDefault` | `28000` | — | — |

### `src/packescalate.h`

Discloses: `syms_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kConcHeadRows` | `5` | — | the head the concentration test reads |
| `kConcMinRows` | `3` | — | ... and how many of it must share the key body's file |

### `src/packtask.h`

Discloses: `capped`, `mention_syms_capped`, `ranking_capped`, `syms_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForAnchorBodyBudgetTokens` | `6000` | — | the T3 round's default bundle, which --for's anchor body allowance is priced at |
| `kOverCeilingKeyBytes` | `22` | — | `,"over_ceiling":true` + the closing brace |
| `kPackTaskDefaultBudgetTokens` | `16000` | — | the default budget when no explicit budget is given |
| `kPackTaskFullHeadRows` | `10` | — | — |
| `kPackTaskHeadFloorRows` | `4` | — | == forbudgetfit.h kForBudgetRowFloor (the rank 1..4 floor) |
| `kPackTaskNameMaxWords` | `12` | — | a longer question is served the full bundle (it may ask for more than one location) |
| `kPackTaskPartnersCapPct` | `3` | — | — |
| `kPackTaskRankTopN` | `12` | — | a --partition slice's ranking window (partition.h; lanes.h brief claims) |
| `kPackTaskSigsRowCap` | `12` | — | rows past rank 12 fold to one row per file, so every file stays named (a plain cut lost 1 of 93 DEV items) |

### `src/pageview.h`

Discloses: `capped`, `count_capped`, `findings_capped`, `hits_capped`, `importers_capped`, `modules_capped`, `symbols_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kCallHierarchyRowCap` | `40` | — | — |
| `kCallSitesPerRowCap` | `16` | — | — |
| `kCallersBandMaxBytes` | `16000` | — | callers rows served whole while their estimated bytes fit (tmux 121 rows = 10.8 KB) |
| `kCochangePartnerCap` | `30` | — | — |
| `kExternalSurfaceRowCap` | `100` | — | names, by ref count (≈ 5.2 KB on this repo) |
| `kImportReachRowCap` | `40` | — | — |
| `kPageDisclosureCap` | `224` | — | — |
| `kTreeRowCap` | `80` | — | files, by best symbol's rank: 80 rows ≈ 11.5 KB on this repo (100 = 14.3 KB) |
| `kTreeSymbolsPerFile` | `3` | — | cut-fix E: --tree's <s> rows per <file>, disclosed by the root's shown_symbols=/symbols_capped= |
| `kUseSiteRowCap` | `100` | — | — |
| `kZoomBridgeCap` | `12` | — | cut-fix E: --zoom's <bridge> rows (traffic desc), a secondary listing disclosed by secondaryCutAttrs |
| `kZoomTopModuleCap` | `40` | — | top-level modules, rank-mass desc then size desc then id (massSizeIdLess; their children ride along: shown_levels=2) |

### `src/partialwarn.h`

Discloses: `hits_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kFoldCap` | `16` | — | — |

### `src/partition.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxPartitions` | `16` | BOUNDARY | — |
| `kPartitionAgentDefaultBudgetTokens` | `6000` | — | — |

### `src/pathgaps.h`

Discloses: `gap_syms_capped`, `rows_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kBridgeMaxHops` | `8` | — | a longer chain is no answer a reader would follow: none is printed |
| `kHandlerRuleListMax` | `16` | — | the bridge's own width limit: at most this many defs are listed as <h> |
| `kHandlerRuleShown` | `3` | — | <hm> rows: the widest posted classes first |
| `kNearSinkDepth` | `2` | — | proven caller hops back from to= (1 = a direct caller) |
| `kNearSinkRows` | `4` | — | <ns> rows printed; rows= counts them all, rows_capped="1" says so |
| `kPathGapRows` | `3` | — | <gap> rows printed; gap_syms= counts them all, gap_syms_capped="1" says so |
| `kRouteBodyMax` | `4` | — | spew guard: bodies per answer; past it capped="1" next= the first unshown |
| `kRouteBodyMaxHops` | `2` | — | bridge rows 0..2 (from= and the next two), never the to= row |

### `src/pathpairs.h`

Discloses: `alt_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kPathPairAltRows` | `12` | — | knob: <alt> rows printed; alt= counts them all, alt_capped="1" says rows were cut |
| `kPathPairMaxDstGroups` | `16` | — | knob: reverse walks per answer; more to= groups keep today's answer |

### `src/pathroute.h`

Discloses: `route_cands_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kPathRouteCandsCeiling` | `1000000` | — | route_cands= saturates here (a product of per-hop counts); route_cands_capped="1" says so |
| `kPathRouteHedgeNameHops` | `2` | — | knob (knob-census ADDENDUM): by-name hops that hedge the root |
| `kPathRouteRefuseCandsThreshold` | `64` | BOUNDARY | knob: route_cands at which a chain of >= kPathRouteRefuseNameHops by-name hops is refused, not hedged (wrong chains 144..23712, true chains <= 16) |
| `kPathRouteRefuseNameHops` | `4` | — | knob: by-name hops (with route_cands >= the threshold below) that refuse the chain |

### `src/pattern.h`

Discloses: `ellipsis_capped`, `hits_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxHits` | `5000` | — | same per-verb budget --match spends |
| `kMaxMetavars` | `32` | — | bindings live in a fixed-size env on the stack |
| `kMaxPatternBytes` | `4096` | — | a pattern is a code SHAPE, not a file |

### `src/perfshape.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxPerfRules` | `4` | — | a u32 holds four byte counters |

### `src/prcontext.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kPrDefaultBudgetTokens` | `8000` | — | — |

### `src/qdassertladder.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kAssertShown` | `20` | — | rows listed, the rest counted in more= |

### `src/qdbestsince.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kBestSinceMaxBlobs` | `512` | — | history versions measured per call, newest first; more = cut |

### `src/qddepdelta.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDepShown` | `20` | — | <deps> lists at most this many (path and line order), the rest counted in more= |

### `src/qdfilewalk.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxWorkers` | `8` | — | — |

### `src/qdnamesake.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kNamesakeShown` | `20` | — | rows listed, the rest counted in more= |

### `src/quality.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kClonePairExpandCap` | `512` | — | — |
| `kImprovedShown` | `20` | — | the section lists at most this many (largest fall first), then more=N |
| `kLuaMaxLongLevel` | `8` | — | `--[========[`: deeper levels read as a plain `--` line |
| `kMaxCacheBlobAgeDays` | `30.0` | BOUNDARY | — |
| `kMaxCacheBlobCount` | `4096` | BOUNDARY | bound every future hygiene scan |
| `kMaxEditLockAgeDays` | `1.0` | BOUNDARY | — |
| `kMaxFilesPerCommit` | `30` | — | — |
| `kMaxTmpTreeAgeDays` | `1.0` | — | — |
| `kRenameMaxChain` | `8` | INDEXING | a→b→c… chain depth followed from one current path (disclosed) |
| `kRenameMaxPairs` | `4000` | INDEXING | hard cap on recorded pairs (disclosed when hit) |
| `kShrinkJudgedMaxMembers` | `4` | — | up to 6 LCS pairs per side; a larger group is judged as before |
| `kShrinkMaxCut` | `2` | — | a member cut to under 1/N of its base tokens is a rewrite; the row gates as before |

### `src/qualitypanel.h`

Discloses: `capped`, `findings_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kPanelRowCap` | `40` | — | — |

### `src/query.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxQueryNesting` | `256` | BOUNDARY | — |

### `src/querytemplate.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kLen` | `5` | — | — |
| `kMaxItemWords` | `32` | — | a task-list item is a sentence; past this it has run into the body |
| `kMaxLabelWords` | `16` | — | a heading segment longer than this carries section prose |

### `src/rankfusion.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kFusionMaxPct` | `400` | — | env values past this are OFF, never a clamp-and-guess |
| `kFusionMaxTokens` | `32` | — | distinct code-like tokens read, in task order |

### `src/readability.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kReadabilityRowCap` | `40` | — | — |

### `src/recall.h`

Discloses: `terms_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDefaultRecallMaxTokens` | `8000` | — | — |
| `kDefaultRecallTopK` | `6` | — | — |
| `kRecallDemotedNamedMax` | `5` | — | — |
| `kRecallFenceOpenerMaxBytes` | `64` | — | — |
| `kRecallTitleMaxBytes` | `120` | — | — |

### `src/receiverevidence.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kChainHopCap` | `64` | INDEXING | hops walked below one call; a longer chain is a floor (no class) |
| `kWalkCap` | `64` | INDEXING | classes visited per base walk; deterministic (sorted chaUp) |

### `src/redact.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kGenericMinRunLength` | `32` | — | — |

### `src/regexguard.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kRegexMaxGroupDepth` | `64` | BOUNDARY | deeper group nesting is REFUSED by name — the same stack bound, for nesting |
| `kRegexMaxPatternBytes` | `2048` | BOUNDARY | a longer pattern is REFUSED by name, never truncated — the compile-recursion stack bound |

### `src/regindex.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kRegConsumerCap` | `2` | — | — |
| `kRegReexportDepth` | `3` | — | re-export hops followed; a longer chain is cut and disclosed (cut=1) |
| `kRegRowCap` | `2` | — | keys per answer (a spew guard) |
| `kRegSiteCap` | `4` | — | listed non-test registrations per key; the rest is counted (n=, capped=1 next=) |

### `src/renamemine.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxCandidates` | `200000` | INDEXING | vote-map bound; 560 on the deepest history measured |
| `kMaxHunkSide` | `24` | INDEXING | per-side cap on the O(n²) line pairing; over-wide hunks are dropped + counted |
| `kMaxIdentLen` | `96` | BOUNDARY | past this it is a minified blob, not an identifier |
| `kMaxIdentsPerLine` | `256` | INDEXING | a line with more tokens than this is not hand-written code |
| `kMaxLineLen` | `2000` | BOUNDARY | a line this long is generated/vendored, not a rename site |
| `kMinIdentLen` | `2` | BOUNDARY | — |

### `src/repeateddecision.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kFixConditionMaxBytes` | `60` | — | the condition as quoted in fix=, whitespace collapsed |

### `src/resolve.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kAliasPeelDepth` | `4` | — | — |
| `kConeNameCap` | `64` | — | — |
| `kFieldWalkCap` | `16` | INDEXING | total visited names — bounds depth and width together (methodOnTypeOrBases, memberFieldHides and fieldEntryAt) |
| `kMaxDepth` | `64` | — | — |
| `kMaxRustUseTreeDepth` | `32` | — | — |

### `src/resolveworker.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxResolveWorkers` | `256` | — | — |
| `kNameHistTop` | `15` | — | — |

### `src/search.h`

Discloses: `hits_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kGrepCollectionBudget` | `4000000` | — | — |
| `kGrepLiftRowCap` | `10` | — | a RANKED code+string answer's default window (CLI and MCP alike) |
| `kGrepMatchedLineMaxBytes` | `512` | — | — |
| `kGrepRespellMaxBytes` | `128` | — | grepRespellRegex's bound: longer is a pasted line, not a name |
| `kGrepRespelledShown` | `3` | — | respelled= names at most this many spellings (the literal_hits= clause says so) |
| `kGrepTierFileBudget` | `128` | — | hit files classified per call |
| `kHeldAskedHitsMax` | `65536` | — | 768 KiB of rows |
| `kMaxAffixSet` | `8` | — | cap on prefix/suffix set sizes |
| `kMaxExactLen` | `24` | — | beyond this exact-string length, give up exactness (⊤) |
| `kMaxExactSet` | `8` | — | beyond this many exact strings, give up exactness (⊤) |

### `src/selectorrefuse.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kSelectorFilesShown` | `6` | OUTPUT | — |

### `src/serialize.h`

Discloses: `capped`, `calls_capped`, `dirs_capped`, `entries_capped`, `files_capped`, `implementors_capped`, `importers_capped`, `inc_capped`, `members_capped`, `names_capped`, `sibs_capped`, `transitive_capped`, `type_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kCap` | `65536` | — | — |
| `kCappedBodyLines` | `120` | — | — |
| `kCycleMemberCap` | `12` | — | — |
| `kForAnchorBodyBudgetBytes` | `22800` | — | — |
| `kForAutoBodyBudgetBytes` | `6000` | — | — |
| `kForCapTailSigBytes` | `96` | — | — |
| `kForCompactSurfaceBudgetBytes` | `1000` | — | — |
| `kForFileTailPageRows` | `40` | — | FOLD C: page 0 of the file page (forpage.h kForPageRowsDefault) |
| `kForFileTailShownCap` | `24` | — | the rank rows (deep-tail d2): files outside the shown head |
| `kForFileTailSphinxTxtRows` | `24` | — | code-first tail: Sphinx .txt pages listed beside the window's docs (forpage.h) |
| `kForFileTailSymWideRows` | `120` | — | TAIL-SYM-WIDE: widened rows (past page 0) that carry sym=; the rest p= only |
| `kForLensDefaultTopN` | `40` | — | — |
| `kForPayloadBudgetBytes` | `7500` | — | — |
| `kForTailSigBytes` | `160` | — | — |
| `kHeadRoundRobinRows` | `8` | — | — |
| `kLegoClosureRowCap` | `200` | OUTPUT | — |
| `kMaxExpandIncludes` | `24` | — | inc= cap |
| `kMaxExpandSibs` | `100` | — | sibs= cap — a BLOW-UP GUARD, set above the tail, not a trim of the |
| `kMaxPrunedPackagesShown` | `8` | — | — |
| `kMaxSig` | `240` | OUTPUT | — |
| `kWithGraphNodeCap` | `8` | — | — |

### `src/shstatus.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxShellNest` | `64` | — | a file nested past this depth is cut; its defect-shape scan is discarded whole; --quality-delta says shell_cut=N |
| `kMaxUnguardedSkips` | `2` | — | skipBrace -> skipQuote |

### `src/siblift.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kSibliftMaxSeed` | `4` | OUTPUT | env values outside [1, kSibliftMax*] mean OFF, never a clamp-and-guess |
| `kSibliftMaxSib` | `4` | OUTPUT | — |

### `src/situ.h`

Discloses: `partners_capped`, `tests_capped`, `untested_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxUntestedRows` | `25` | — | — |
| `kSituBlastFilesShown` | `8` | OUTPUT | section [1] — blast-radius file rows; a raisable DEFAULT |
| `kSituChangedCallerFiles` | `3` | OUTPUT | direct-caller files named per seed row |
| `kSituChangedRowsShown` | `8` | OUTPUT | changed: rows; a raisable DEFAULT (--limit=N) |
| `kSituCochangeProbeFiles` | `20` | — | section [3] — changed files probed for co-change (cut-fix E: disclosed) |
| `kSituLastCommitFilesShown` | `3` | OUTPUT | last commit: files named before "+K" |
| `kSituPartnerFileRowsShown` | `4` | OUTPUT | section [1] — decl/def partner rows |
| `kSituPartnerRowsShown` | `8` | OUTPUT | section [3] — co-change partner rows; a raisable DEFAULT |
| `kSituSiblingRowsShown` | `8` | — | section [1] — L-D lexical sibling rows; a raisable DEFAULT |

### `src/skillscan.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kFlowMaxDestinations` | `16` | — | — |
| `kSkillExcerptMaxBytes` | `120` | — | — |
| `kSkillScanFindingCap` | `200` | INDEXING | generous for one file or a small dir; caps a pathological --scan-skills sweep |

### `src/slice.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxSliceDepth` | `2048` | BOUNDARY | — |
| `kSliceFlowDefaultDepth` | `8` | — | the disclosed default bound (depth= always states it) |
| `kSliceFlowDepthMax` | `32` | — | — |
| `kSliceFlowDepthMin` | `1` | — | — |
| `kSliceRdMaxIter` | `64` | OUTPUT | — |

### `src/slicediff.h`

Discloses: `diff_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMaxDiffRows` | `2000` | — | — |
| `kMaxRenameHops` | `8` | — | — |

### `src/stage2model_gen.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kStage2HeadRowsTrained` | `20` | — | the neighbourhood the training dumps were taken with |
| `kStage2TopFilesTrained` | `5` | — | — |

### `src/stage2title.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kTitleCandidateRows` | `200` | — | ifm_screen.compact: the first 200 first-pass rows, plus the block |

### `src/subjectanchor.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kSubjectMaxDefs` | `12` | — | — |
| `kSubjectMaxPlainWords` | `4` | — | — |

### `src/taskroute.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMinWeakSymbolLen` | `5` | — | — |

### `src/testmap.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kClassNewRowCap` | `8` | — | rows shown; the group's total= counts them all, next= is --callers= of the first cut row's class |

### `src/tracelocus.h`

Discloses: `frag_capped`, `name_ladder_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kLogLiteralHitsPerFragment` | `1024` | — | hits scored per searched fragment; frag_capped= counts the cut ones and the |
| `kLogLiteralMaxLines` | `64` | — | message lines read; lines= counts them all, read= the ones read |
| `kLogLiteralRowsShown` | `10` | — | rows listed; sites= is the total |
| `kMeasuredDigitsPricedWidth` | `6` | OUTPUT | — |
| `kNameCandidateCap` | `8` | OUTPUT | — |
| `kTestHopBasenameRowCap` | `3` | OUTPUT | — |
| `kTestHopCalleeRowCap` | `5` | OUTPUT | — |

### `src/typeuse.h`

Discloses: `type_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kTypeMentionMatchBudget` | `50000` | INDEXING | per pattern; no flag raises it — type_capped="1" marks the floor |

### `src/valuerefs.h`

Discloses: `capped`, `value_refs_depth_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kPatternRowCap` | `8` | — | — |
| `kSlotCallerCap` | `8` | — | — |
| `kSlotTargetCap` | `16` | — | — |
| `kValueRefRowCap` | `64` | — | — |

### `src/verbfs.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kTrigramMaxBits` | `16` | — | bitCount = distinct (<= 2^24) * bits + 63 stays below 2^32 |
| `kTrigramMaxProbes` | `8` | — | the most slices one probe carries (four 64-bit mixes) |

### `src/verbfs_qmetrics.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDigestRowsPerBlock` | `256` | — | — |

### `src/verbs_change.h`

Discloses: `capped`, `seed_files_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kRunTraceRelevantLinesCap` | `40` | — | <lines view="relevant"> cap (first/last half split past it) |

### `src/verbs_doctor.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kShown` | `8` | OUTPUT | — |

### `src/verbs_for.h`

Discloses: `capped`, `coboost_commits_capped`, `terms_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kForOwnerHopRows` | `3` | — | — |
| `kJsonEnvelopeDigitsMax` | `10` | — | — |

### `src/verbs_forroute.h`

Discloses: `capped`, `d2_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMcpCarriedFilePageFirstLimit` | `200` | — | — |

### `src/verbs_grep.h`

Discloses: `capped`, `hits_capped`, `importers_capped`, `unindexed_candidates_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kGrepEncCutMinRows` | `3` | — | measured: one cut row beside a kept one grew s1.textual-16 by 53 B |
| `kGrepHitRefsMax` | `4` | — | — |

### `src/verbs_lint.h`

Discloses: `capped`, `count_capped`, `ellipsis_capped`, `findings_capped`, `hits_capped`, `rows_capped`, `unmatched_member_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kMatchMaxHits` | `5000` | INDEXING | astQuery's per-spec budget, named not implied |

### `src/verbs_navigate.h`

Discloses: `capped`, `importers_capped`, `to_capped`, `via_macro_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kByRows` | `3` | — | by= on a name's first 3 printed rows only |
| `kEvidenceCap` | `20` | OUTPUT | — |

### `src/verbs_quality.h`

Discloses: `capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kDeadExportedRowsShown` | `100` | — | exported rows printed (shown= capped=1; total= stays whole) |
| `kQdVerdictContractCap` | `8` | — | a wider change is past the verdict's one-call reach: --edit-check per symbol |

### `src/verbs_report.h`

Discloses: `capped`, `block_capped`, `bridges_capped`, `levels_capped`, `modules_capped`, `rows_capped`, `symbols_capped`, `type3_capped`

| constant | value | class | note |
| --- | --- | --- | --- |
| `kCloneCoChangeAttrMaxBytes` | `19` | — | — |
| `kHotspotSiblingTopK` | `10` | — | the head of each sibling ranking the answer always lists |

### `src/warmsnap_model.h`

Discloses: **none**

| constant | value | class | note |
| --- | --- | --- | --- |
| `kRowsPerChunk` | `4096` | — | — |

