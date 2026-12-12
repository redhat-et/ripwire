### Fixed — Go: imports reach a package's `doc.go`

Go: importing a package now draws a file edge to each of its files that holds only a package clause (a `doc.go`), in `--deps` and `--dump-graph --role=import`.
