### Changed — `--quality-delta` scans C and C++ files for its enum tables and its super-linear loops on the walk's workers (#1139, thanks @thebrownhuman)

Two whole-tree scans still read their files one after another on the main thread: the C-family enum and name tables
(`cFamilyDefectTables`, `src/quality.h`) and the super-linear loop sites (`sitesOf`, `src/qdkind_superlinear.h`). Each file
now fills its own slot on the workers that `Facts::gather` already uses, and the slots are joined in file order, so no
output byte moves. The worker count, the memory limit that brings it down to one, and `RIPWIRE_QD_SERIAL=1` are the walk's.

On the Linux kernel (79,275 indexed files), a warm `--quality-delta=HEAD~1..HEAD` goes from 125 s to 105 s of wall time
with the same stdout hash. CPU time rises from 203 s to 218 s. A tree with almost no C, such as Kubernetes, does not change.
`test/qdfilewalkcheck.sh` compares both scans against the one-thread run, and `RIPWIRE_STATS` prints `pooled_tables=` and
`pooled_loops=`, how often each of them started threads.
