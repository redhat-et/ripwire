### Fixed — Rust `crate::f()`, `self::f()` and `super::f()` calls bind their target

A Rust call written from a module keyword in one segment (`crate::f()`, `self::f()`, `super::f()`, `super::super::f()`) was dropped as qualified-external and drew no call edge, and it now binds a free function of exactly the module the path names in the caller's own crate, a type's method never (`test/rustpathkwcheck.sh`; measured with `--pin-census` on tokio, typst and vllm's `rust/` tree: 5, 10 and 62 call sites gained an edge, none lost; a `pub use` re-export is still not followed).
