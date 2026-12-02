### Changed — `--quality-delta` says which changed languages defect-shape did not read, and takes `--quality-kinds` on the working tree

A clean `--quality-delta` answer on a TypeScript, Go, Rust or Java change used to read as "defect-shape checked it": the kind's "not checked" sentences print only beside one of its rows. The root now carries `unscanned_langs=` (also in `--json` and the MCP `quality_delta` tool), listing the languages of the change's code files that defect-shape has no scanner for; it scans C, C++, Python, Bash and Markdown. The attribute is absent when every changed code file was scanned, so an answer on a C, C++, Python or Bash change is byte-identical to before.

`--quality-kinds=K[,K]` now runs on the bare (working-tree) `--quality-delta` as well as the range form; a call without it is unchanged.

Text fixes: the `--lint` help names `c-style-cast` (it said `c-cast`, which is no rule); the `.ripwire_config` unrecognized-key message and legend name both keys the file reads, `register_macros` and `vendored_paths`; `--quality-baseline` and the MCP `quality_baseline` tool say they snapshot every kind; `--naming-locals` says it reads C/C++ locals; the defect-shape legend names the C printf family among the formats format-arity does not check.
