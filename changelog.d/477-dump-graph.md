### Added — `--dump-graph`: the whole file/import graph as one versioned JSON document (#477, `jflowers`)

`ripwire <dir> --dump-graph` (or `--dump-graph --json`, the same bytes) prints the resolved file-to-file import graph that
`--deps` and `--arch` count, for a tool rather than an agent: no ranking, no cap, no paging. Nodes are files in crawl order
(id, root-relative path, lang); edges are distinct directed includer-to-included pairs; `totals` are totals, and a run that
cannot emit the whole document exits 1 with nothing on stdout (a path that is not UTF-8 is refused rather than rewritten,
and a stdout that will not take the write exits 1). `omitted` counts the lazy pairs, the unresolved in-repo imports and
the tsconfig files whose `extends` base is not in the tree, `languages` says per language whether file edges were
resolved or are not a total (Go, Java and Swift are `unmeasured`, not zero), and `at` is the house stamp of the crawl
root, a git-URL root's clone included. `schemaVersion` 1 stands for the key set
`test/dumpgraphcheck.sh` commits. This is slice 1: `--role=call` and `--role=all` parse and refuse until call edges land.
