### Fixed — an unknown flag names its near miss

`ripwire . --calers=x` now says `ripwire: unknown flag '--calers=x' — did you mean --callers=?`. A bare typo of a valued flag
gets it too (`--calers` → `--callers=`), and the hyphenated typo of `--help=all` is pointed at it. The hint uses the same near-miss
suggester as the symbol refusals: one edit for a flag name under 8 characters, two from 8 up. It only ever names a flag that
reads. Each flag is listed in the source as reading or acting (it writes a file or the tree, runs a command, fetches from the
network, opens a listener, or turns a safety check off), and the build fails if a flag is in neither list. stderr only; the
exit code is unchanged. Gate: `test/didyoumeancheck.sh` (F2–F6; F5 tries every one-letter deletion of every flag).
