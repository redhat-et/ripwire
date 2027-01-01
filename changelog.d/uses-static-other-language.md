### Fixed — `--uses` no longer counts another language's namesake of a C `static` function

A C, C++ or Objective-C function with internal linkage (`static`, or in an anonymous namespace) defined in a source file
(`.c`, `.cpp`, `.cu`, `.m`, …) has no exported symbol, so a read, write or import of the same name in a Python, Go,
Swift or other non-C file is no use of it. `--uses`, the MCP `uses` verb and `--safe-delete`'s `uses=` no longer count
such a row. Calls, values the resolver binds, and rows for a function defined in a header, in a source another file
`#include`s, or in a file that names its source file (a cgo preamble or cffi `set_source` including it) are all kept:
Swift, cgo and cffi compile those functions into their own unit.
