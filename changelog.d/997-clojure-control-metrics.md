### Fixed — Clojure control forms count in cx, ccx and nest (#997, thanks @HelloItsJustin)

A Clojure control form is an ordinary list whose head is a special form or macro, and the grammar has no control nodes,
so every Clojure function scored cx=1 and nest=0. `if`, `if-not`, `when`, `when-not`, `if-let`, `when-let`, `if-some`,
`when-some`, `doseq`, `for`, `dotimes`, `while` and `loop` now add one decision and one nesting level; `cond`, `condp`
and `case` add one nesting level and one decision per test/result clause. A trailing default and a `cond` keyword test
such as `:else` are the fall-through arm and add no decision, as a C-family `default:` adds none; a `condp` `:>>` clause
and a `case` label list are one clause each. Quoted, discarded and commented forms stay out, and so does a head that a
local shadows (a parameter, a `let`-style binding, `:keys` or `:app/keys` destructuring, a multi-arity `letfn`
clause). Clojure cx, ccx and nest move upward. Fixes #874. Gate: test/clojurecheck.sh.
