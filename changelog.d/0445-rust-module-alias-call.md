### Fixed — a Rust call through a renamed module reaches the function it names (#445, thanks @thebrownhuman)

`use crate::widget as w;` then `w::build()` read `w` as a module's own name. No scope or file is spelled that way, so the call was
dropped and `build` had no caller; where another file declares a `mod w`, the call bound that one. The call now binds the item of
the module the `use` names, as one certain edge: `crate::`, `self::` and `super::` paths, a renamed module in a group, a longer
path (`w::low::sink()`), an alias of an alias, a renamed crate of the workspace, and a `use` inside a function body or an inline
module. An alias of a crate outside the tree (`use other_crate as w;`) no longer binds a module of the tree that is spelled like
it.

Kept as before: a `use` that renames a type (`use crate::Widget as T; T::make()`), two `#[cfg]` uses of one alias that disagree, an
alias that a `mod` of the calling function hides, and an item the module only re-exports with `pub use`, which stays hedged by name.
Gate: `test/rsmodaliascheck.sh`.
