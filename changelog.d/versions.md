### Changed — the versions this release moves, stated once

The warm snapshot version 26 → 27: its graph section stores each split arm's mean confidence (`conf=`, #672), so every warm snapshot written by an older binary is refused and rebuilt once. The legend dictionary: `dictv=` c714ae4b185e45a0 (1,504 entries) → 0a3ab8e5386c5ff0, 1,505 entries, 191,646 B (`ripwire --legend-dict=tiers`, the `full` row): the `conf=` reading. The core tier is unchanged.
