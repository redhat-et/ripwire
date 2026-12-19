### Changed — agents are told WHEN to use `--given`: after `--for`, once they confirm a site

`--given` was listed under `--for`'s "Shaped by" and named in the MCP schema, but no surface said when to reach for it. Four now do:

- `--help=--for` has a NEXT STEP sentence: once you confirm a row is a site of the change, the same call with `--given=SYM` leads
  with it and reranks the rows after it. `docs/COMMANDS.md` carries it, and its `--given` entry now links back to `--for`.
- The MCP `initialize` instructions say: "Start a new task with explore; once you confirm a site, ask again with given set to it
  (it leads, its co-edits follow)". The string is 948 B, under the 1,000 B budget.
- The `given` argument on MCP `for` and `explore` reads "a symbol you confirmed, or a comma list". `tools/list` grows from 40,566 B
  to 40,586 B, inside the existing 40,596 B ceiling, which does not move.
- The skills `ripwire-orient`, `ripwire-navigate` and `ripwire-router` name the two-step; `ripwire-find-bug` already did.

The `--for` answer itself is unchanged. A pointer on page 1 would change the owner-pinned core legend, so it is proposed separately.
`forgivencheck` arm (R) holds all four surfaces. It is red on a binary built before this change.

Why "once you confirm", measured on LocBench 560 (full issue text, the binary's defaults; LocAgent-exact strict, repo-clustered
95% CIs, paired against single-call `--for`). The two-step is `--for`, then `--given` on one anchor. The final list is the anchor at
rank 1, followed by `--given`'s rows.

| policy | step 2 runs | fn@1 | fn@5 | fn@10 |
| --- | --- | --- | --- | --- |
| single-call `--for` | — | 24.5 | 44.1 | 52.3 |
| blind: confirm row 1 | 100% | +0.2 [+0.0, +0.7] | −1.8 [−4.3, +0.8] | −1.6 [−4.2, +1.0] |
| oracle reads the top 5 | 62.5% | +14.1 [+11.1, +17.1] | +3.2 [+1.6, +4.9] | +3.2 [+1.3, +5.3] |
| oracle reads the top 10 | 69.5% | +18.9 [+15.2, +23.2] | +8.2 [+5.7, +10.7] | +3.4 [+1.4, +5.5] |

- Passing an unconfirmed row 1 gains nothing; with the learned reranker off it loses fn@10 −3.0 [−5.6, −0.4].
- The oracle rows stand in for an agent's judgement.
- The fn@1 gain is entirely the oracle's own pick. `--given`'s share is fn@5 and fn@10 beyond that pick: +3.2 [+1.3, +5.3] fn@10
  over the same anchor simply moved to rank 1.
- LocBench is not held out. The `--for` reranker was trained on all 560 issues, and both halves were tuned on. `--given`'s weights
  were fitted on the instance-disjoint 2,070-issue tune set.
