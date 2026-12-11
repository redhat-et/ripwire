### Added — Go: package imports are file edges

A Go import spec now draws a file edge to every non-test `.go` file of the package it names. ripwire reads the import path from
the nearest `go.mod` (module path plus the directory below it) and from local `replace => ./dir` lines, in every module of the
tree. This covers several modules in one checkout, the layout a report described (thanks @wgordon17, #999). When the importing module's own go.mod
replaces the path, only the replace's directory counts: a replace to a directory outside the checkout draws no edge to an
in-tree namesake. An import path that two directories could supply draws no edge. Blank imports (`_`) and paths outside the
tree draw none. `--deps`, `--arch`, `--dump-graph --role=import`
and the other file-graph views read these edges. The call graph does not change: a Go call is still proven by its import path.
On llm-d-inference-scheduler: 27,180 import edges, up from 12.
