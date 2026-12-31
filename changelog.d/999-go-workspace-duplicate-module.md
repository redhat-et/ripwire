### Fixed — a Go module that sits in the tree twice is decided by `go.work` (#999, thanks @thebrownhuman)

With two copies of one module in the tree (`mod-b/` and a stray `mod-b-old/`), an import of its packages names two
directories, so the import edge was missing and the calls through it were counted as declined. When the importing file's own
module is in a `go.work` `use` list and exactly one of the copies is in that list too, that copy now answers for the import
edge and for the call, as `go build` does it, also over a `replace` in the importer's `go.mod`, one into a sibling workspace
root included. The nearest `go.work` at or above the module counts, so a monorepo cloned next to other clones is read by its
own. No `go.work`, a list that names neither copy or both, a file Go refuses (a directory in `'` or a backquote), or an
importer outside the list: as before. A `replace` line inside `go.work` is not read.
Gate: `test/goidentitycheck.sh` (W1 to W9).
