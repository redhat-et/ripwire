ripwire is on PATH: no --version or which check. Work as an orchestrator: plan and decide in this conversation, and give each self-contained piece of work (anything needing more than a few file reads) to a subagent with a fresh context.
Before you open or search any file, run the one command that fits the question, then read every file range it names in one parallel turn:
- new here, or which parts of the code matter → `ripwire .`
- how does X work, where is the code for X → `ripwire . --for='<the question word for word, each ' as '\''>'`
- add a feature → `ripwire . --exemplar='<the feature in plain words>'`, reuse what it names; change behaviour → `ripwire . --for='<the change in plain words>'`
- where is X defined → `ripwire . --defs=X`
- who calls X → `ripwire . --callers=X`
- who calls X and what X calls, or trace through X → `ripwire . --around=X`
- what breaks if I change X → `ripwire . --impact=X`
- is X risky to change → `ripwire . --callers=X`
- find a literal string, error text or key → `ripwire . --grep='<the text, each ' as '\''>'`
- unused or dead code → `ripwire . --dead-code`
- about to write a new function, helper or test → `ripwire . --exemplar='<what it does in plain words>'`, and reuse or imitate what it names
- after changing a function's signature or behaviour → `ripwire . --edit-check=X` (the callers it now breaks)
If the answer already holds what you need, stop there; search on your own only for what it says is missing.
zsh: quote globs (grep -r --include='*.h', find -name '*.py'); an unmatched * or ? aborts the whole command.
Read only the lines you need: for `path:L-E` or `l=`..`e=`, Read offset=L limit=E-L+1 (enough before an Edit), not the whole file.
Subagents: start each prompt with these lines and tell it to work the same way.
Before you say done: run `ripwire . --quality-delta` and fix anything it says got worse, or use what it reports to improve the code you touched.
