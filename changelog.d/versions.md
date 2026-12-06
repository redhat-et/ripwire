### Changed — the versions this release moves, stated once

The extraction key: `kParserVer` 372 → 374 (rich file tag 375), for the Clojure binding-head fix (`clojure.core/`-qualified heads and `when-first`). Every cache written by an older binary is refused and rebuilt once. `kCacheVersion` and the quality snapshot scheme do not move.
