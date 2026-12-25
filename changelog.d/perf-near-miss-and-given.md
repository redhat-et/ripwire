### Changed — faster near-miss edit-distance matching and `--given` relation scoring

Replaced per-candidate heap-allocated full-matrix DP in `boundedEditDistance` with a stack-allocated banded OSA DP, inline ASCII lowercasing, a 64-bit character-mask lower bound, and dynamic limit tightening across `nearestNameByEditDistance`, `nearestIndexedFile`, and `mcpedit::nearestNames`, and eliminated per-pair allocations and zero-score sorting in `forgiven.h` (`PoolWords`, `SiteScan`, `plainOrder`). All outputs remain byte-identical.
