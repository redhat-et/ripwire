### Fixed — `--doctor` pairs Visual C++ `.aps` resource caches only with `.rc` files (#1216)

`--doctor`'s `tracked-binaries` check paired every tracked binary with every same-directory, same-stem
non-binary file, which caused a Visual C++ resource editor cache (`app.aps`) to be flagged stale whenever
`app.cpp` was edited after it (#1216). `.aps` caches are built from `.rc` resource scripts rather than C++
sources, so `src/binstale.h` now pairs `.aps` files (matched case-insensitively) only with same-stem `.rc`
files: editing `app.cpp` leaves `tracked-binaries` clean (`ok="1"`, exit `0`), while editing `app.rc`
without updating `app.aps` continues to report the stale pair (`p0="app.aps" src0="app.rc"`).
Gate: `test/doctorcheck.sh` (`G-1216`).
