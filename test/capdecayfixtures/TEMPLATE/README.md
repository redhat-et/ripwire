# Adding a cap-decay fixture

Fixture sources are stored as `NAME.EXT.in` so the tree's own index never reads them (a frozen copy of a `src/` file would
otherwise be a clone group of every function in it). `test/capdecaycheck.sh` copies each directory into a temporary git repo
under the real names (`.in` dropped), runs `--quality-delta` with `RW_CAPDECAY_DUMP` set, and reads the first dump.

- A C++ shape goes in `cpp/shapes/` beside `common.h.in`, and gets a line in `cpp/shapes/expect.tsv`:
  `ID<TAB>KIND<TAB>FUNCTION<TAB>WANT`, where KIND is `row` (a reader line with row=1 carrying every key=value in WANT),
  `reader` (a reader line carrying WANT), `norow` (no row=1 reader in that function, and the walk must show it reached it:
  a reader or a `through` line names it), `cap` (a cap line in that function carrying WANT), `nocap` (no cap line), or
  `limit` (a limit line carrying WANT).
- A row with no driver proof (DESIGN §8.4: a command, a counter, a minimum) is `P?` and counts toward no bar.
- Python, TypeScript and Rust shapes are SYNTHETIC and labelled so; their CapLang rows are status Off, and the gate asserts
  they yield no cap and no reader until the generic reader turns them on.
