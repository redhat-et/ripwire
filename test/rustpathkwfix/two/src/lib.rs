// crate `two` has its own root `rootfn`: crate `one`'s `crate::rootfn()` must never reach it
pub fn rootfn() {}

// defined only here: crate one's `crate::only_in_two()` names crate one's root, so this never answers it
pub fn only_in_two() {}
