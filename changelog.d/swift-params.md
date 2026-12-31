### Fixed — a Swift function's `params=` counts its parameters

Every Swift function, method, initializer and subscript used to read `params="0"` because the Swift grammar has no parameter-list node; the count now reads the declaration's own parameters, so `--metrics`, `--edit-check` and the quality-delta params kind see Swift parameter counts.
