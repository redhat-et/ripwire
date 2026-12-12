### Fixed — `--help-task --deadline-ms`: a cold root starts its index build before the git facts are read

`--help-task --deadline-ms`: on a cold root the indexing child is now forked before the abstention's git facts are read. Before, a hook timeout during a slow `git status` (large trees) killed the call before any index build started, and the next prompt was cold again.
