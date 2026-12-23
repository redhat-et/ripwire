### Changed — the versions this release moves, stated once

The warm snapshot version 24 → 25: its graph section stores each split arm's mean confidence (`conf=`, #672), so every warm snapshot written by an older binary is refused and rebuilt once. The legend dictionary: `dictv=` d202c8a8616441f9 (1,499 entries) → 963abb7673d8050f, 1,500 entries, 190,982 B (`ripwire --legend-dict=tiers`, the `full` row): the `conf=` reading. The core tier is unchanged.
