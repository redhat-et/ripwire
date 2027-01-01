### Fixed — `--help=` on a flag documented inside another entry prints that entry

`ripwire --help=--around-depth` answered "matched no flag or section" although the `--around` entry documents
`[--around-depth=N, default 1]`. A flag with no entry of its own now prints the entries that name it on their first line
(`--around-depth` and `--around-fanout` → `--around`, `--connect-radius` → `--connect`, `--pack-budget-bytes` → `--pack-top-n`),
or, when no first line names it, every entry that does, in catalog order; exit 0. A flag no entry names still misses with
exit 2. Gate: `test/didyoumeancheck.sh` (H1, H2).
