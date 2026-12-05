### Changed — the tree-sitter core runtime moves from v0.26.9 to v0.27.2

The vendored parser runtime every grammar links against is now tree-sitter v0.27.2 (`third_party/deps/tree_sitter`,
commit `3fb7be49`). The grammar ABI band is unchanged ([13, 15]) and all 27 vendored parsers load. No ripwire call site
changed: the breaking items upstream lists for 0.27 (the `LookaheadIterator` rework) are in API ripwire does not call.

What moves in answers. Files that parse without ERROR nodes extract exactly as before: the full-population map
(`--top-k=100000000`) is byte-identical on restic (557 files) and django (4,126 files). Upstream changed error recovery,
so a file that already parsed with ERROR nodes can recover differently: in envoy 4 of 1,627 such files extract different
symbols (in `test/test_common/environment.h` the class `TestEnvironment` and its methods are now found under the class
instead of under the namespace), and three clean files change row order only, because ranks are global. In vscode 3 of
146 such files move, and one clean file's candidate count on an ambiguous `render` callee goes from 61 to 62 because one
of those three now yields a `render` method. Caches written by the previous parser version are rebuilt once.

A structural query of the shape `[...]* . X` (a quantified step, then an anchor) reads differently under v0.27: when the
step matches zero times and is not itself anchored, the anchor no longer holds, and the pattern matches every `X` child
instead of the first. ripwire's own Clojure call query had that shape and is now written `. [...]* . X`, which both
cores read the same way; a `--match` or `--lint-rules` query of your own with that shape needs the same leading anchor.

`--match` with a node kind that is a prefix of `ERROR` (`(E)`, `(ERRO)`) used to compile as the ERROR node and answer
with every ERROR node at exit 0. It is now refused as a query that compiles for no grammar. Gate:
test/tscorebumpcheck.sh, which also checks that the three records of the pin agree and that every vendored grammar's
ABI is inside the core's band.

Not measured here: speed. Upstream publishes no numbers for its 0.27 runtime work (ASCII fast paths in the lexer,
capture lists taken from a free stack, the query dedup short-circuit), and this entry claims none.
