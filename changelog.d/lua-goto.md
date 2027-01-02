### Fixed — Lua jumps to standalone labels count toward essential complexity

For a loop that uses `goto continue` or exits through `goto done`, `--metrics` now reports
`ev="3"` and `ev_why="goto:1"` on the same examples as C. A backward jump inside an
`if` gives `ev="2"`. Missing labels and names reused in separate loops still contribute
nothing because the jump has no unique target.
