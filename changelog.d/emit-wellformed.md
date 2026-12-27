### Fixed — `--pack-task`/MCP `explore`, `--grep-context`, `--match`, `--lint` and `--report` output stays well-formed on long history tags and invalid UTF-8

A `<partners>` tag over 159 bytes no longer loses its closing `>`, and invalid UTF-8 or control bytes in grep context lines, `--match`/`--lint` text and `--report` names now print as `?` or a space, as in every other emitter.
