### Fixed — a Rust path reaches a crate by its library's name, not by its folder's (#1214, thanks @thebrownhuman)

`use acme_core::Gear; Gear::build()` was dropped as `external` when the package `acme-core` sat in a folder of another name
(`crates/core`), and a folder named `core` answered for the standard library's `core::`. The crate's name now comes from its
`Cargo.toml`: `[lib] name`, else `[package] name`, with `-` read as `_`. The folder's name is used only for a crate that no
`Cargo.toml` names, and a name that two packages share gives both as a split. The package at the tree's root has a name now too,
so its `main.rs` reaches its library (`test/rustcratenamecheck.sh`). A dependency renamed in `Cargo.toml` (`foo = { package =
"bar" }`) is still not followed.
