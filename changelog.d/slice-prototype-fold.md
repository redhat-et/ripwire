### Fixed — `--slice` reads the body when the other matches declare that same function

`--slice=target` with `int target(int x);` in `core.h` and the body in `core.c` refused: "matches 2 definitions". When the
other matches are declarations of the one bodied function — a prototype, an in-class declaration of an out-of-class body,
TypeScript overload signatures, an `extern "C"` declaration — the slice now reads that body (its `p=` names the file). It uses
the rule `--defs` and `--callers` use to pair a declaration with its definition. An interface, abstract or pure-virtual method
beside an implementation, or two overloads, are different functions and still refuse as before. CLI and MCP `slice` alike.
Gate: `test/singledefcheck.sh`.
