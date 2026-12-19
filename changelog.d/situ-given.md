### Added — `--situ --task=GOAL` and `--edit-check=SYM --task=GOAL`: after an edit, the functions likely to change too (MCP `task` on `situational_awareness` / `edit_check`)

Mid-task, an agent has edited one or more functions of a fix and asks what else changes with them. `--for --given` answers that on
`--for`; this puts the same ranking where the agent already is after an edit:

- `--situ --task=GOAL` adds a `[4] likely to change too` section. The anchors are the changed functions the diff's hunks located; a
  file kept whole (no hunk evidence, or a `--situ=FILES` list) names no function edit, and the section says so instead of guessing.
- `--edit-check=SYM --task=GOAL` adds `<lk n= p= why=>` rows after the contract and the callers, with `likely=` on the root.
- The MCP twins take the same text as an optional `task`: `situational_awareness` answers a `likely` array, `edit_check` the same
  `<lk>` rows as the CLI.

Each row names the anchor that placed it (`via=`) and why: `call` (a call edge), `hop2` (a shared caller or callee), `class`, `near`
(same file, within 50 lines), `text` (similar body words), or `task` (the task's rank alone). At most 8 rows show; more are counted.
Several anchors are merged by best rank: each anchor's own `--given` head, a row placed at its best place under any anchor.

Without `--task` every answer is byte-identical: 16 CLI and 3 MCP answers were compared against the previous build. `--task` with
`--edit-check --dry-run` (and MCP `task` with `new_body`) is refused: the preview answers about spliced bytes, the list about the disk.

Measured from the binary's own `--given` lists: m of n gold functions already edited, the remaining ones ranked; strict complete@10
means every remaining gold function is in the top 10. Edits in random order, CIs clustered by repo.

| | tune, 740 issues | held-out dev-B, 590 issues | dev-B, m >= 2 edited |
| --- | --- | --- | --- |
| `--for` alone | 42.8 | 48.0 | 41.8 |
| last edited anchor only | 58.4 | 60.4 | 56.0 |
| every anchor, merged by best rank (shipped) | 60.4 | 63.2 | 62.7 |
| the same, without the task text | 46.8 | 49.4 | 49.8 |

The merge beats the last-edited anchor by +6.8 [+4.3, +9.3] on dev-B once two or more functions are edited, and ties it at one.
The task text carries the gain again: without it the list is 12.9 points lower, which is why a task-less call adds nothing.

What it does NOT mean: the anchors are what the diff touched, not what the issue needs; a wrong edit anchors a wrong list. The
co-change section ([3]) is file-level history and was not comparable here (the evaluation clones are shallow).
