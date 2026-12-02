### Added — a session-start workflow text, in the README and as an opt-in Claude Code SessionStart hook

The README now asks people to start each coding session by giving their agent a short workflow text (which `ripwire`
command answers which kind of question, run before opening any file). `skills/install.sh --hook-workflow` registers
`hooks/ripwire-workflow.sh`, a SessionStart hook that adds the same text to each new, cleared or compacted Claude Code
session. It is its own opt-in: a plain install and `--hook` register nothing new; `RIPWIRE_WORKFLOW_HOOK=0` turns it off.
The text lives once, in `hooks/ripwire-workflow.md`; `test/workflowhookcheck.sh` keeps the README block and the hook's output
byte-identical to it. Measured (docs/EVALS.md, "Session-start workflow text"): the agent's first ripwire command fit the
question more often with the text (95 % against 58 %, 19 tasks, one model); the token effect is not resolved, and none is claimed.

The text also carries two more lines: before writing a new function, helper or test, run `ripwire . --exemplar="<what it does>"`
and reuse or imitate what it names; after changing a function's signature or behaviour, run `ripwire . --edit-check=X` to see
the callers it now breaks (it compares the symbol with git HEAD, so before the edit it reports `unchanged`).
`test/workflowhookcheck.sh` asserts both lines in every copy. Not yet measured; no token effect is claimed.
