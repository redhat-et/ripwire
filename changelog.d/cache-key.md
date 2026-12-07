### Changed — the warm snapshot survives a different PATH or working directory

A run whose PATH differs (a virtualenv `activate`, an agent harness that prepends its own directory) now reuses the
warm snapshot when the same git runs, and so does the same absolute root run from another directory. Before, each
variant rebuilt the model and the graph and kept its own copy of the snapshot: on a 66k-file repository a `--callers`
in such a variant took 33-93 s and left another 308 MB file in the cache directory; it now takes 6-15 s and shares the
one file. Changing which git runs (another PATH entry, an upgrade in place) still rebuilds, as does a different
spelling of the root (`.` against `repo` against `/abs/repo`), because ripwire prints paths as you typed the root.
