### Fixed — calls below syntax-tree depth 65,535 are captured

A file nesting past 65,535 levels, such as a generated 70,000-term `foo(1) + 1 + …` expression, lost the calls below that depth with nothing disclosed (`--callers=foo` count=0) and aborted the sanitizer build; the vendored tree-sitter query engine now keeps a 32-bit match start depth (third_party/patches/tree_sitter/002-query-start-depth-u32.patch).
