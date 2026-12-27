### Fixed — a long run of comment lines inside an indented Python block no longer costs time quadratic in its length

The vendored tree-sitter-python scanner re-read the rest of the run at every comment line; it now stops at the run's first comment when nothing after it can change the result (third_party/patches/python/001), with parse trees unchanged: 16 000 comments in a function body went from about 9 s to under 0.1 s of parse CPU, while a run indented shallower than its block (column-0 comments inside a function) is still quadratic.
