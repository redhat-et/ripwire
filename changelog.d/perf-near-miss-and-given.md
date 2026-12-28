### Changed — faster typo suggestions and `--given` ranking

Typo suggestions now search only within the edit limit and keep equal-distance candidates eligible for tie-breaking. `--given` skips sorting zero scores and reuses word weights instead of allocating an intersection for every pair of definitions.
