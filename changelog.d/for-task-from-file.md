### Added — `--for=@FILE` and `--for=-` read the task whole from a file or stdin

A hook or an agent that holds an issue in a file can now pass it verbatim instead of shell-quoting a document full of
quotes, `$`, backticks and newlines: `--for=@FILE` reads FILE, `--for=-` reads stdin, and both drop trailing newlines the
way `"$(cat FILE)"` does, so the task ranks byte-for-byte as the literal would (`test/fortaskinputcheck.sh`, arms A and B).
A value that begins with `@` and holds no whitespace names a file; anything else is still the task text, so
`--for="@Override is ignored"` stays literal.

A task read from FILE is echoed as `@FILE` on the root's `task=` and on every `--for=` follow-up, instead of being
repeated in full. Measured on one 3.5 KB issue with a 12-frame Python trace (2026-12-18), the literal task gave a
20.4 KB page 1 carrying **one** row, because the echoes spent the page budget. The same task as `@FILE` gave a 7.0 KB
page 1 with 40 rows, and an identical candidate ranking. An unreadable or empty FILE, or `--for=-` beside another stdin
reader (`--batch=-`, `--from-trace=-`, `--mcp`), exits 1 and says why. Ordinary `--for` answers are byte-identical.
Twenty-eight default, compact, full, JSON, candidates, budgeted, title+body and long-task cases were compared against
the previous build on two roots.

What it does NOT do: it does not change ranking. Over 577 agent queries replayed offline, ranking the whole issue
instead of the agent's condensed query moved fn@10 by 0.00 pp [−2.64, +2.64]. The MCP `for` verb still takes its task
as a string and never reads a file named in it.
