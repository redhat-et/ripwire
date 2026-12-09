### Fixed — a branch named `…include…` no longer turns off the clean-tree shortcut and the git hardening pre-scan

Two shortcuts read a checkout's own git config before spawning git: the clean-tree record that lets a repeated not-found
lookup skip git, and the cheap pre-scan that decides whether the `core.fsmonitor` and filter-driver probes must run. Both
treated the bytes `include` anywhere in the config as an include, so a branch such as `lane/include-target`, a remote URL
or any value containing the word turned them off. In every checkout of such a repository each not-found lookup spawned
about 7 git processes, every time. Both now look for an `[include]` or `[includeIf "…"]` section header instead, wherever
git would honour one (after another header on the same line, or after a lone CR), in any case. A real include section
still turns both shortcuts off. In a linked worktree of ripwire's own repository a repeated not-found lookup now spawns no
git process (it was 7).
