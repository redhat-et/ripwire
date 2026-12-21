### Fixed — Go grouped parameters count names, not declarations (#937)

`func Grouped(a, b int)` takes two parameters written as one declaration, and ripwire counted the
declaration: `params=` read 1, and a mixed list like `func Mixed(a, b int, c string)` read 2 for 3.
The parameter count is now the declaration's name identifiers, at least one per declaration, so an
unnamed list (`func(int, string)`) still counts 2 and a variadic (`xs ...int`) still counts 1; every
other language's own parameter lists count as before. A generic constraint's list is not the function's own either:
`func F[T interface{ M(a int, b int) }](x int)` read `params="2"` for 1, because the search reached the
constraint's method list first; the lookup now skips type-parameter lists, so a TypeScript `<T extends (a, b) => …>`
or Rust `<T: Fn(i32, i32)>` bound no longer counts as the function's parameters either.
`--edit-check` follows: adding a parameter to a grouped Go list now reads `params_was="2"`
`params_now="3"`, and its Go arity cross-check counts names to match.
A Go method's receiver is not one of its parameters, so `func (s S) M(a, b int)` reads `params="2"` (the receiver change rides the same release). `kParserVer` moves `438` → `448`
(rich file tag `449`; `kIngestParserVerMirror` in `src/quality.h` moves to `448`), so an older cache
rebuilds once; `kCacheVersion` stays `65`.
