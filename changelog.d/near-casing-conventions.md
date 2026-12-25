### Fixed — cross-casing, folded-typo, and subword-swap near-miss suggestions (#1099)

Symbol, lint-rule, edit-refusal, and `--match` node-kind near-miss matching now ranks exact spelling first, then case/separator-folded exact matches, 1-edit typos (raw or proportionally bounded folded edits), exact multi-subword reorders (e.g., `cache_evict` ↔ `evictCache`), 2–3 edit typos, and 1-typo swapped subwords (e.g., `window_samlpe` → `SampleWindow`).
