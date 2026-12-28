### Fixed — STAMP cache no longer disables on non-directive `include` text in git config (#1129)

The warm STAMP record (`src/gitstampcache.h`) previously turned itself off whenever any git config file it depended
on contained the lowercased substring `include`, so a branch name (`[branch "include-fix"]`), remote name, URL,
alias value, or comment mentioning `include` forced every `--for` call to re-run git's small stamp queries.
`readAllDeps` now uses a fail-closed git-config scanner (`configRefusesRecord`) that refuses the record only on a
real include directive (`path` under `[include]` with no subsection, or under `[includeIf "<condition>"]` / legacy
`[includeIf.<condition>]`) or when the config contains syntax the scanner cannot parse cleanly. This affects warm
run speed only: answers never change, and real `[include]` / `[includeIf]` directives (as well as malformed or
ambiguous configs) still disable the record. Gate: `test/c1stampcheck.sh` (section F).
