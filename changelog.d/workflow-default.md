### Changed — a Claude Code install now registers the session-start workflow hook by default

`skills/install.sh` now registers `hooks/ripwire-workflow.sh` for Claude Code without a flag, and so does the one-line
installer when it activates the skills for Claude Code. The hook adds the README's workflow text to each new, cleared or
compacted session. It is advisory only, records nothing, and touches no other client. Before, it needed `--hook-workflow`.

- Skip it at install: `--no-hook-workflow`, or `RIPWIRE_NO_WORKFLOW_HOOK=1` with the one-line installer.
- Turn it off later: `RIPWIRE_WORKFLOW_HOOK=0`. Remove it: INSTALL.md's hook strip.
- `--hook-workflow` still registers this hook alone. The advisory hooks still need `--hook`.
- A plain install now writes this one entry to Claude Code's `settings.json`. Without `jq` it skips the hook and says so.
- An existing install changes only when you run the installer again.

Why: with the text, the agent's first ripwire command fit the question more often (docs/EVALS.md, "Session-start workflow
text"). No token saving is claimed.
