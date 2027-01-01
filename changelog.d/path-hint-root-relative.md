### Fixed — the file near miss prints the path root-relative

A FILE selector that matched nothing (`--affected`, `--exercises`, `--cochange`, `--situ`, and MCP `affected` and `cochange`)
suggested `(did you mean 'fix/src/core.c'? …)` under a root typed `fix`, and the whole absolute path under an absolute root. It
now prints the root-relative path every `p=` uses: `(did you mean 'src/core.c'? a path SUFFIX is enough)`.
Gates: `test/didyoumeancheck.sh` (P1), `test/mcptranchecheck.sh` (M8).
