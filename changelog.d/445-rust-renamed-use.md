### Fixed — a Rust call through a renamed `use` reaches the function it names (#445, thanks @thebrownhuman)

`use crate::real::build as make;` then `make()` used to keep only its local spelling, so the call bound any `make` in the crate, or
nothing, and `build` had no caller. The call now binds the function the written path names, as one certain edge: `crate::`, `self::`
and `super::` paths, a renamed name in a group, a path through a plain `pub use`, and a `use` inside a function body, one of its
blocks or an inline module. A `use` written in a nested block, renamed or not, is now in force in that block only.

Kept as before: a path outside the tree, an item the module does not have, an alias the function or its module declares again (also
behind a `#[cfg]`), a local or parameter of that name in scope at the call, two `#[cfg]` uses of one alias that disagree, and a
module that re-exports the name twice under `#[cfg]`, once from outside the tree. Not read yet, renamed or not: a function of an
inline `mod`, and the crate's own Cargo name from `tests/`. A renamed module (`use crate::real as r; r::build()`) is not part of
this change. Gate: `test/rsaliascallcheck.sh`.
