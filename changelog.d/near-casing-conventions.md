### Fixed — near-miss suggestions across naming conventions (#1099)

Symbol lookups, edit refusals, lint rules and `--match` node kinds now rank exact spellings first, then case and separator variants, one-edit typos, reordered words (`cache_evict` → `evictCache`), two- or three-edit typos and finally reorders with one typo (`remxte_load_user_profile_cache` → `loadRemoteUserProfileCache`). Suggestions do not resolve a missing name or authorize an edit.
