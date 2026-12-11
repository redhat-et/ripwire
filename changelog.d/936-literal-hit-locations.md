### Added — Locations for literal hits in docs, tests and comments (#994, thanks @k0d3r1s)

When a literal anchor finds a few doc, test or comment hits, it lists their file paths and line numbers. Larger sets retain the counts and the grep pointer. Add `--grep-in=any` to that command to include all hit tiers. This closes the request in #936.
