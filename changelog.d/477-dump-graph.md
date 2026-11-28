### Added — `--dump-graph`: the whole file/import graph as one versioned JSON document (#477, `jflowers`)

`ripwire <dir> --dump-graph` (or `--dump-graph --json`, the same bytes) prints the resolved file-to-file import graph that
`--deps` and `--arch` count, for a tool rather than an agent: no ranking, no cap, no paging. Nodes are files in crawl order
(id, root-relative path, lang); edges are distinct directed includer-to-included pairs; `totals` are totals, and a run that
cannot emit the whole document exits 1 with nothing on stdout. `omitted` counts the lazy pairs and unresolved in-repo
imports the graph leaves out by design, `languages` says per language whether file edges were resolved or never read
(Go, Java and Swift are `unmeasured`, not zero), and `at` is the house stamp. `schemaVersion` 1 stands for the key set
`test/dumpgraphcheck.sh` commits. This is slice 1: `--role=call` and `--role=all` parse and refuse until call edges land.
