### Fixed — a Go method's `params=` no longer counts its receiver (GO-RECEIVER-PARAMS)

`--metrics` read every Go method as `params="1"`, whatever it took: the count took the method's first parameter list, and in Go that is the receiver `(b *Box)`. `func (b *Box) Put(k string, v int)` now reads 2 and `func (Celsius) Zero()` reads 0. The same count feeds the quality-delta params kind, the ensemble params bar, the unit-interfacing share and `--edit-check`'s `params=`, so Go methods move there too. A plain Go func, an interface method, a Kotlin extension function, and every other language read exactly as before. Gate: `test/goreceiverparamscheck.sh` (value, pointer, generic, unnamed, unnamed pointer `(*Box)` and two-type-parameter `(l *List[K, V])` receivers and a func literal in the body; red on the previous binary).

Known limit, unchanged: a grouped Go parameter `a, b int` still counts as one (the count reads `parameter_declaration` nodes, not names).
