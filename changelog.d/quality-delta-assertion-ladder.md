### Added — `--quality-delta` grades new and rewritten tests by their strongest assertion (report-only)

An `<asserts>` section grades every new test function, and every existing one the change rewrote, by the strongest
assertion it makes: strong (a value compared), weak (truthiness or presence: `assertTrue`, `is None`, `len(x) > 0`,
`err != nil`), mock-only (only a mock's calls checked), trivial (two literals compared) or none. A per-framework table
covers pytest, unittest and mock, Go `testing` and testify, Rust's `assert*!`, JUnit, AssertJ and Mockito, xUnit,
NUnit, MSTest, FluentAssertions and Moq, minitest, XCTest and gtest/doctest names. Rows name each judged test below
strong, with `via=` the assertion that set its grade (on `none`, an assertion-like helper the table cannot grade);
`base_below=` grades a sample of the tree's untouched tests the same way. The section is never a row, never counted
and never gating, since no link between a grade and a test's power to catch a fault is established. JS/TS `it()`
blocks are anonymous and not graded; Bash test scripts keep `vacuous-assert`. The same section rides `--json` and MCP
as `"asserts"`. `<namesakes>` and `<asserts>` are now described once as data and rendered by one function per
dialect; the bracket-depth step and walk that `cloneblock.h` and `crossref.h` each spelled are one header
(`infra/bracketdepth.h`).
