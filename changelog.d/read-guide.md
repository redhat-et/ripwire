### Changed — the session-start workflow text asks for ranged Reads of the lines ripwire names

The workflow text (`hooks/ripwire-workflow.md`, the README's "start each coding session" block, and the opt-in SessionStart
hook) gains one line: "Read only the lines you need: for `path:L-E` or `l=`..`e=`, Read offset=L limit=E-L+1 (enough before an
Edit), not the whole file." The same instruction is added to the `ripwire-orient` and `ripwire-navigate` skill bodies, and the
opt-in subagent primer's first step now says to read the lines it names, not the files it ranks. Why: in 45 recorded Claude Code
edit sessions, 37 Reads (in 28 sessions) went well past a symbol whose line range the answer had already printed, 17 of them
whole-file Reads, and most were the Read Claude Code makes before an Edit; a Read of that line range is enough for the Edit.
Cost: 131 bytes in the workflow text (1,324 B to 1,455 B) and 44 bytes in the primer; the skill listing and the
`ripwire wrap claude` block are unchanged. Not measured yet: whether agents read narrower with the line, and what it saves.
No saving is claimed.
