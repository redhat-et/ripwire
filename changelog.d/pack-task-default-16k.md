### Changed — `--pack-task` and MCP `explore`/`pack_task` default to a 16,000-token budget (was 6,000)

Orienting a new thread now gets a 16K-token bundle by default: at 6K the key body used most of the
budget, so the whole-file view rarely fired and few gold functions arrived complete. On dev-A (121 mined
tasks, a selection split, not held out), strict one-call completeness, meaning every gold function's whole
definition served verbatim, rose from 8.3% to 18.2% (+9.9 pts, bootstrap 95% CI [+5.0, +15.7]; 12 tasks
won, 0 lost). The cost is about 12.7K est_tokens per call instead of 4.5K. An explicit `--token-budget`
still wins, and an explicit `--token-budget=16000` now serves the default's sections (an explicit 6000 is
an ordinary explicit budget). The root still discloses the default as `budget_tokens="16000"`. Two things
do not change. `--for`'s anchor-body allowance stays at its 6K-bundle price, so `--for` output is
byte-identical. `--partition`'s per-agent default stays at 6,000.
