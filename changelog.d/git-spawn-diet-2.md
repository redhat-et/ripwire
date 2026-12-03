### Changed — one-shot verbs start fewer git processes

A one-shot CLI run over one root now asks each git fact once: one `git rev-parse` answers whether the clone is shallow, the prefix and HEAD, and a repeated HEAD check is not re-run. `--for` starts 11 git processes cold instead of 15 on this repository, and `--merge-scout` 16 instead of 20. Output and exit codes are unchanged. `RIPWIRE_NO_GIT_MEMO=1` turns it off; `RIPWIRE_STATS=1` prints `ripwire: stats <verb> git_spawns=N` on stderr. Measurements: `docs/EVALS.md`. Gate: `test/gitspawncheck.sh`.
