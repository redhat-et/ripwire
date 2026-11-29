### Changed — a smaller per-session prefix: shorter skill descriptions and a shorter CLAUDE.md block

Every Claude Code session holds ripwire's prefix before its first tool call, whether or not it ever calls ripwire: one
"name: description" line per installed skill (a skill's body loads only when it is invoked) and the block `ripwire wrap claude`
asks you to paste into CLAUDE.md. A 60-pair live run (Claude Code, Sonnet-class, mostly small repos) measured that prefix at
+3,648 tokens on the first request of every session, the same order as the whole per-session saving. It also found that
agents act on the CLAUDE.md block's commands (the Skill tool was invoked in 1 of 60 sessions).

- **The skill descriptions** keep their routing words, their boundaries and their one-sentence stop rules, and drop the
  rest: the 16 lines go from 5,442 B to 4,357 B. The lexical routing eval (`--eval-skills`, frozen test split) moves from
  63.8 % to 60.0 % hit@1 (floor 52.0 %) and sep-auc from 0.889 to 0.887 (floor 0.83).
- **The CLAUDE.md block** goes from 3,934 B to 2,467 B. It keeps every line that routes the classes where ripwire was
  measured to pay (`--for` to orient; `--impact`, `--callers`, `--uses` for "is it safe to change X"; `--edit-check`,
  `--quality-delta`, `--test-gate`), the subagent brief and the locator route. It drops what the skills already carry (the
  legend-dictionary paragraph, the `--from-trace` line, timings, a citation) and the "rank with `--for`/`--grep` before you
  open a file" rule, which sent single-name definition lookups to a 3-5 KB `--for` where one grep wins. Three short lines are
  new: `--impact` alone answers "what breaks", `--defs=NAME` for a single-name definition, and one turn of parallel calls for
  the Reads an answer names.
- **Kill switch and OFF arm:** `RIPWIRE_PREFIX_FULL=1 ripwire wrap claude` prints the previous block byte for byte, and
  `skills/install.sh --prefix-full` (or `RIPWIRE_PREFIX_FULL=1`) installs the previous descriptions from
  `skills/PREFIX_FULL_DESCRIPTIONS.tsv`; a plain re-run returns to the short ones. `test/prefixbudgetcheck.sh` pins both
  budgets, the trigger words for the paying classes, and both OFF arms.

Ripwire's answers are unchanged: only the skill front matter and the wrap text move.
