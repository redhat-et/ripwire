### Added — find where a project rebuilt something an installed package provides (`--clones --mirrors --cross-root`)

`ripwire src node_modules --clones --cross-root` lists only clone pairs that cross from the project into a dependency;
every `node_modules/` file counts as one side, and a `node_modules` root keeps its `dist/`, `build/`, `out/` and nested
`node_modules/`, where packages ship their code. `--mirrors` adds two lexical leads for rewrites whose bodies differ:
`<struct-overlaps>` (matching member sets: struct fields and Rust structs; for JS/TS also interfaces, type literals,
public class fields, destructured props, objects or lists named `...props`, and this.props reads; `.vue`/`.svelte` files
are not indexed) and `<module-mirrors>` (files calling the same external names, each package scored on its own). Without these flags every answer is unchanged. Gate: test/crossrootmirrorcheck.sh.
