### Changed — the versions this release moves, stated once

The warm snapshot version 26 → 27: its graph section stores each split arm's mean confidence (`conf=`, #672), so every warm snapshot written by an older binary is refused and rebuilt once. The legend dictionary: `dictv=` 6cb0e3e726b54f32 (1,510 entries) → c2217910f36bd7b4, 1,513 entries, 192,952 B (`ripwire --legend-dict=tiers`, the `full` row): the `conf=` reading, the reading of a split row with no `conf=`, and a `--max-tokens` map's `shed=conf`. The core tier is unchanged.
