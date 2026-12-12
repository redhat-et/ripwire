### Changed — in C/C++, `--for` ranks a function's definition beside its header declaration

A task's words often match a C++ function's header declaration (`Widget.hpp`) much better than its definition (`Widget.cpp`). The header has the doc comment and the parameter names; the source has the code you have to change. On a prose task, a bodied function or method in a source file is now raised to just above the same-name declaration in its twin header. It never rises above any row that already outscored that declaration, and the header row keeps its own score.

**Which source is the twin:** it has the same stem as the header (`.h .hpp .hh .hxx .cuh` with `.c .cc .cpp .cxx .c++ .cu .m .mm`) and shares the longest trailing directory run with it. Ties go to no twin, and test files never take part.

When anything rises, the header says so: `[definition-declaration lift: raised N symbols in M source files …]`. `RIPWIRE_DEFDECL=0` turns it off; with the switch set, output is byte-identical to the previous build on 30 of 30 SFML queries.

**Measured on SFML** (120 mined fix commits), against the build before this change:

| Metric | Before | After | Won / lost |
|---|---|---|---|
| file@1 | 16 | 22 | +6 / −0 |
| file@10 | 41 | 48 | +7 / −0 |

On Loc-Bench (Python, 560 issues) no file metric changes. Gate: `test/fordefdeclcheck.sh`.
