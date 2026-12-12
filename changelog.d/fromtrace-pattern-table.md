### Fixed — `--from-trace` on a frameless log paste no longer allocates a pattern × file table

A log or exception paste with no stack frames is searched for up to ~960 literal fragments in one read of the corpus. The scan
kept a separate per-file site list for every pattern, all allocated before the first file was read: about 1.1 GiB of empty
lists on llvm-project before a single match. Sites are now kept per file, tagged with their pattern, and ranking builds one
pattern's table at a time. Answers are byte-identical (checked on llvm-project and envoy across `--for`, `--grep` and
`--from-trace`, including pastes that match). Peak memory for a 64-line paste on a warm index: llvm-project 2.98 → 1.87 GiB,
envoy 0.44 → 0.26 GiB.
