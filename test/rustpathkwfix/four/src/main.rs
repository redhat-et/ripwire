// the binary target: `crate::` here is this file's crate, never the library's (which it would spell `four::`)
mod binmod;
use std::mem::drop;

fn twin() {}

fn main_twin_caller() { crate::twin(); }
// std's drop through the `use` above: the library's `drop` is another crate's
fn main_drop_caller() { crate::drop(String::new()); }
// the library's lib_only is no item of this crate
fn main_lib_only_caller() { crate::lib_only(); }
