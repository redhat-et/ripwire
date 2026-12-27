### Fixed — calls in a file whose syntax tree nests past 65,535 levels are captured

A file such as a generated 70,000-term `foo(1) + 1 + …` expression answered `--callers=foo` count=0 with nothing
disclosed (and aborted the sanitizer build); the vendored tree-sitter query engine now keeps a 32-bit match start depth
(third_party/patches/tree_sitter/002), and a tree past the engine's range is rowed `--skipped why=extract-partial`.
