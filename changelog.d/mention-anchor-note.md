### Fixed — the `--for` mention-anchor header no longer promises "within 5% of the top score" where the answer does not keep it

The `[mention anchor: …]` header used to say, on every anchored run, that N files and M symbols were "named in the task, score lifted to within 5% of the top score". That was wrong in three ways, and the header now says what is true instead. The ranking does not change: `--format=candidates` output is byte-identical to the previous build, and so is `mention_anchored=`.

- **More than one named file.** Only the first named file lands within 5% of the top score. Each further named file lands another 5% lower. When the task names two or more files, the header now says so.
- **The file-evidence prior.** On the prose route this pass runs after the anchor and adds up to 15% of the top score to the leading rows. A named row could therefore end below 0.95 × top. On those runs the header now says the placement holds *before* the prior, and gives the prior's bound (the bound the run actually used).
- **The stem lift.** A task word that spells a file's name lifts that file even though the task never names it. That lift used to be counted as "named in the task". It now has its own clause, for example `stem lift: 1 file + 2 symbols whose file name a task word spells (not named), placed at file rank 2-10 or below, no 5% promise`. The named counts no longer include it. `mention_anchored=` still totals both kinds of lift, and the header says so.

The compact legend keeps the two counts apart: `[mention anchor: N files + M symbols; stem lift: K files + L symbols; mention_anchored=]`. The MCP `for` and `pack_task` verbs build the header with the same code. Gate: `test/mentionnotecheck.sh`.
