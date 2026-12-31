// declared by src/main.rs alone: `super::` is the binary's root, so main.rs's twin and not lib.rs's
pub fn binmod_super_caller() { super::twin(); }
