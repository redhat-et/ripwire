### Fixed — a killed run's extracted tree is reclaimed from the cache dir instead of leaking forever (thanks @k0d3r1s, #1105)

A materialized commit tree (`ripwire-<tag>-<pid>` under the cache ladder) is removed by a destructor a
signal-killed run never executes, and the cache sweep only ever listed `.bin`/`.cache` names, so the
directory was never seen again — #1105 found 139 MB of them from dead processes. The once-per-process
sweep now also reclaims such a directory when it is at least a day old and, on POSIX, its pid is gone
(on Windows the age bound alone carries it, because the pid probe there knows only this process's own
children). Symlinks are never followed, forged names and the running process's own tree are refused, and
a live peer's tree survives however old its mtime is. A tree killed less than a day ago is not yet
reclaimed; that bounded deferral is the price of never deleting a peer's working tree. No output byte
changes. Gate: `test/evictioncheck.sh` arms (v1)–(v7).
