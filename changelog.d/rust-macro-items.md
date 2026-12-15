### Fixed — Rust items written inside a `name! { … }` block are indexed

A Rust macro invoked where an item stands, with braces — tokio's `cfg_coop! { fn poll_proceed( … ) { … } }`, any
pass-through `cfg_*!` gate, `cfg_if!` arms — held definitions the index never saw: tree-sitter reads the body as one opaque
token tree. `--defs=poll_proceed` on tokio found nothing, `--callers` had no node to answer for, and every call inside such a
function was booked to the file's module scope. The body is now read as Rust items when it parses whole and clean: its
functions, types, impls' methods and constants are symbols, a `fn` the macro writes into an `impl` body is that type's method,
and the calls inside them have their caller. A `cfg` twin (`cfg_x! { fn f }` beside `cfg_not_x! { fn f }`, or beside a plain
`#[cfg] fn f`) is one definition, so a call to it stays one resolved edge rather than a two-way split. `--whereis` reads the
same items on every other branch, so an unchanged line is a `def` on all refs alike. Measured on tokio (875 files): symbols
12,100 → 12,940, call edges 25,316 → 27,973; `poll_proceed`, `poll_proceed_and_make_progress` and `register_waker` each
resolve with callers (24, 12 and 2). Of the call edges main had pinned to one target that now read differently, nearly all
(575 of 587) are calls whose name gained a real definition; in a hand-checked sample of 15, main's pin was wrong in 10 and
the new answer wrong in none. Default map bytes: tokio +215 B (22,939 → 23,154), rust-analyzer and ripwire's own tree
unchanged. What it does NOT do: a body that is not Rust items (a DSL, `lazy_static!`'s `static ref`, a `=>` arm, a function
body inside a DSL) still defines nothing, a `macro_rules!` transcriber's templates are never read, and whether the macro
actually emits an item (which `cfg` feature is on) is not decided.
