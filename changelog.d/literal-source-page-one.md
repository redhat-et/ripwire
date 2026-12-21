### Fixed — `--for` keeps literal source matches on page 1

When space is tight, `--for` omits optional comment, test, and doc locations to fit more source matches on page 1.
The answer header shows `lo_omitted="1"` when this occurs. Use the literal's grep follow-up with `--grep-in=any` to find omitted locations.
