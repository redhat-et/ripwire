### Changed — In-file test scopes are rows of one table (#356, thanks @thebrownhuman)

`inFileTestScope`, which marks the symbols inside a `#[cfg(test)] mod`, a `class Test*`, a `describe(` block, a `[Fact]` method or a
Zig `test`, reads `kTestScopes` now: a row is the language, the node kind, its reach and the predicate that reads the marker. The four
per-language functions are gone. Answers are unchanged: 1,102 of 1,102 `langidentitycheck` answers byte-identical, jj, Dapper, pandas and
TypeORM included. Gate: `test/testscopecheck.sh`, which now also pins a `test_*` method of a production class, a def nested in a
module-level `test_*`, and a plain `.js` file.
