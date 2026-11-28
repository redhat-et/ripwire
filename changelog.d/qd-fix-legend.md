### Fixed — `--quality-delta` default legend now defines `fix=` on a row with no `why=`

A complexity row carrying a repeated-decision facet (`fix="name the decision once: …"` or `fix="name the loop once: …"`)
has no `why=`, and the default (compact) legend defined `fix=` only inside the `why=` reading. A range whose printed
rows carried `fix=` without `why=` (for example one minor complexity row) therefore met an undefined attribute, and
`legendcoveragecheck` arm (G) failed with `quality-delta-refs-default | r@fix`. The compact dictionary now has its own
`r fix=` reading, which steps aside wherever an `r` row carries `why=`, so other answers keep their bytes.
The full legend already carried the QD-REPEATED-DECISION sentence. `repeateddecisioncheck` arm (L2) pins the
default legend on a two-commit range.

Main reached the same fix independently while this lane was open, by a different mechanism: its `why=` row no longer mentions `fix=` at all and `fix=` gets its own unconditional dictionary row. This lane defined `fix=` on the `why=` row and had its own row step aside wherever `why=` appeared, which saved bytes but depends on `why=` defining `fix=` — no longer true. The merge takes main's row, so the mechanism here is superseded and what remains is the regression test: `test/repeateddecisioncheck.sh` (L2) asserts the DEFAULT legend defines `fix=` for a range whose one printed row is a minor complexity row carrying `fix=` and no `why=`, the shape that met an undefined attribute on #720/#722. It passes against main's row, which is what makes it a test of the shipped behaviour rather than of this lane's.
