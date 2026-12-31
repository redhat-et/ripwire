// RUST-PATH-KEYWORD fixture, package `four` (review R1): src/lib.rs, src/main.rs, src/bin/tool.rs and each tests/*.rs are
// separate Cargo targets, so separate crates, though they share one directory or one manifest.
pub mod libmod;

pub fn lib_only() {}

pub fn twin() {}

pub fn drop(_: String) {}

pub fn lib_twin_caller() { crate::twin(); }
