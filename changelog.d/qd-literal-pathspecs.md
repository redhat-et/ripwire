### Fixed — `--quality-delta=A..B` and the tracked `build/` probe work when `GIT_LITERAL_PATHSPECS=1` is exported

Some agent harnesses and CI scripts export `GIT_LITERAL_PATHSPECS=1`, which makes git read every pathspec as a
plain file name. Three git calls depended on pathspec syntax and quietly broke under it. When memory forced the
range form onto the changed files only, archiving those files matched nothing, so the answer was refused (exit 1)
instead of given. The export-attribute check that decides whether the changed files can stand in for the trees
found no attribute at all. And the probe that lets a `build/` directory git tracks be indexed found no such
directory, so its files dropped out of every answer. Each call now tells git on its own command line whether to read
its paths literally or as patterns, so it means the same thing in any environment. A fourth call, the pruned whole-commit
archive, used to fall back to the full tree under the variable; now it stays pruned. With the variable unset,
output is byte-identical to before. Gates: `test/qddegradecheck.sh` (X) and `test/trackedbuilddircheck.sh` (1b),
each comparing a run with the variable set against one without it.
