### Fixed — cx, ccx and nest count the same logic the same way in every language (CX-PARITY)

The same three-case switch plus `if (a && b)` used to score anywhere from cx 2 (Swift) to cx 7 (Rust). One convention now
holds for every language, stated beside `isDecisionType` in `src/ingest_metrics.h`: cx adds one per if/else-if, loop,
non-default case arm, catch, ternary, short-circuit operator (`&&`, `||`, `and`, `or`, `??`, Kotlin `?:`) and Python
comprehension `for`/`if` clause; a wildcard-only `_`, `default` or `else` arm adds none, nor does a match guard. ccx adds one
per switch as a whole and per run of like boolean operators. A switch is one nesting level. `?.` is not a decision.

Now counted:
- Python: each `match` `case` (cx), the `match` itself (ccx +1, one nesting level), comprehension `for`/`if` clauses (cx).
- TypeScript/JavaScript: each `switch` `case` (cx); `??` (cx +1, ccx +1).
- Java: each `case` group and `case ->` rule, classic and switch-expression form (cx); `case null, default ->` is the default arm (no decision).
- Swift: each `switch` `case` (cx); `&&`/`||` (cx); `??` (cx, ccx); each `catch` (cx, ccx, nest) instead of the `do`, so a bare
  `do { }` scope no longer counts as a decision.
- Kotlin: `&&`/`||` and `?:` (cx, ccx); a `when` `else ->` arm no longer counts.
- Ruby: `&&`/`||`/`and`/`or` (cx; ccx already counted them).
- Go: `switch`, type switch and `select` (ccx +1, one nesting level; their cases were already cx).
- Rust `_ =>` and C# `_ =>` switch-expression arms no longer count (cx −1).
- Elixir: `_ ->` (case/receive and `with … else`) and cond `true ->` arms no longer count; each `rescue`/`catch` clause scores and nests like a catch, `try` itself no longer does. An anonymous `fn x -> … end` is a lambda and adds nothing, as in every other language; a multi-clause `fn` adds one per clause after the first.
- Clojure (on top of #997's control forms): `(and …)`/`(or …)` count like `&&`/`||` (cx one per extra operand, ccx one per
  run); `catch` counts like every other catch (cx, ccx, nest); a `true` cond test is the default like `:else`; `for` is a
  comprehension like Python's (cx one per binding and per `:when`/`:while`, no ccx, no nesting); `cond->`/`cond->>` clauses
  are arms and `when-first` is a `when-let`; `clojure.core/`-qualified heads count like bare ones. `some->` stays
  uncounted (nil propagation, like `?.`). A `cond` scores as one switch (ccx +1), not as an else-if chain.
- C#, PHP: `??` (cx, ccx).
- TS/JS `case` arms also enter essential complexity (ev) like every other language's arms, and Java/Swift/Python/Go type-switch
  arms now carry their decision weight there; Swift's `do` no longer does, its `catch` does.

Not changed: Dart and GDScript. Complexity numbers rise for switch-heavy Python, TypeScript/JavaScript, Java and Swift code, and
for code that leans on `??`. `--quality-delta` compares both trees with the same binary, so an untouched function never gains
a row, but a function a diff touches may show a new complexity row whose rise is partly the new counting. `--dmm`'s
cyclomatic ≤ 5 threshold sees the same shift. Gate: test/cxparitycheck.sh.
