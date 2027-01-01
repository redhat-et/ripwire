### Added — a random-tree check that no call site is lost before the census counts it (#1138, thanks @thebrownhuman)

`test/censusfuzzcheck.sh` replays 120 generated source trees in 17 languages, 6,209 call sites, and compares
`--pin-census`'s `calls=` with the number of calls the generator wrote, not only with the sum of its own buckets.
It also checks `unaccounted=0`, a quiet stderr, and the `declined=`, `external=` and `unresolved=` gauges of the map
header and of `--callers`. The trees come from a committed seed table, so a run never depends on chance;
`python3 -I test/censusfuzz.py sweep BIN FIRST COUNT` tries new seeds by hand. No output changes.
