pub mod util;

pub fn external(s: &str) -> usize { serde_json::from_str::<usize>(s).unwrap_or(0) } // the dependency's from_str: no use of util::from_str

pub fn internal(s: &str) -> usize { crate::util::from_str(s) } // the in-tree module: a use
