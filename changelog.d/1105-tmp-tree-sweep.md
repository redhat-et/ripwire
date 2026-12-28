### Fixed — the cache sweep reclaims a killed run's extracted tree once its owner is provably gone (thanks @k0d3r1s, #1105)

A materialized commit tree (`ripwire-<tag>-<pid>` under the cache ladder) is removed by a destructor a
signal-killed run never executes, and the cache sweep only ever listed `.bin`/`.cache` names, so the
directory was never seen again — #1105 found 139 MB of them from dead processes. A run that materializes
a tree now writes a `<tree>.owner` record first (this boot and, on Linux, this PID namespace), and the
once-per-process sweep removes a tree whose directory mtime is at least a day old, whose record names the
sweeper's own scope, and whose pid no process holds there. The `<tree>.tar` that a run killed while
staging a commit's changed files leaves beside its tree goes with it. A tree whose directory mtime is
less than a day old is not yet reclaimed. Symlinks are never followed, and forged names and the running
process's own tree are refused.

What it does not reclaim: a tree with no record (written by an earlier release, including the ones
already on disk), a tree from another PID namespace, host or boot (so the trees left behind by a reboot
or a container restart stay), and any tree on Windows or another platform than Linux and macOS. Still
open: a run that reuses a dead run's pid and re-creates the same-named tree while the sweep is removing
it can lose files. No output byte changes. Gate: `test/evictioncheck.sh` arms (v0a)–(v13c) and (c4).
