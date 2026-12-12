### Fixed — TS/JS: import pins follow relative re-export chains

TS/JS: an import now pins through a relative re-export chain (`export { a as b } from`, `export … from`, and a
single matching `export *` target) for up to 4 hops, and a `const` export whose value is a call result or member
read no longer name-matches an unrelated function as its callee.
