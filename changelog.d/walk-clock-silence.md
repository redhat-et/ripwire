### Changed — the git history walk stops when git goes quiet, not when a 20 s clock runs out, and slow walks are logged

The history walk behind `churn=`/`amp=` (and `--cochange`, `--owners`, `--hotspots`, `--rank-by=churn*`, `--situ`,
`--quality-delta`'s short-horizon churn) used to be cut by a 20 s TOTAL wall clock. On a busy machine that clock landed on a
different commit each run, so two runs of one question could differ (this repository's 10 K-commit window walks in 0.5 s idle
and was cut at 1.4-3 K commits under eight background-priority copies; #961). The walk is now cut only when git writes nothing
for 20 s (`RIPWIRE_GIT_WALK_SILENCE_SECONDS`); a git that keeps writing, however slowly, is read to the end, so both runs agree.
A git that keeps streaming still ends at a total backstop, now 90 s (`RIPWIRE_GIT_WALK_SECONDS`, was the 20 s clock), and the
200 K commit cap is unchanged. 90 s rather than longer because nothing runs the walk in the background: the caller waits for it,
and an agent's tool call has its own timeout (Claude Code's Bash tool: 120 s), past which a killed run stores nothing.

Each cut says which limit fired: a silence cut says git wrote nothing for 20 s; only a backstop cut still says its prefix moves
with machine load, so two runs can differ. A walk that runs longer than 30 s (`RIPWIRE_GIT_WALK_LOG_SECONDS`, 0 = every walk)
appends a `running` line to `gitwalk.log` in the per-user cache directory the moment it crosses that, and an end line when it ends —
start and end (UTC), seconds, commits, outcome, root, which walk, longest silence — so a `running` line with no end line is a run
that was killed mid-walk (an agent's tool timeout used to leave no trace). The log rotates to `.1` past 1 MiB. When stderr is a
terminal, and only then, a person also sees `ripwire: reading git history… 41,200 commits, 30 s` every 10 s, overwritten in place and
blanked at the end; agents, pipes and MCP hosts see nothing. Neither changes stdout or the exit code. Gate: `test/walksilencecheck.sh`.
