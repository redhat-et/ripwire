; ripwire Zig tags — written for ripwire (.zig).
; tree-sitter-zig (tree-sitter-grammars, 6479aa13f32f701c383083d8b28360ebd682fb7d, ABI 15).
;
; Captures use only the shared vocabulary:
;   - Functions: top-level `fn` (including pub, export, extern, inline, noinline) and type constructors.
;   - Methods: `fn` inside a struct, enum, union or opaque container (dedup lets Method outrank Function;
;     scope comes from DefScopeWalker::Zig in src/ingest_names.h).
;   - Named containers and error sets: `const Name = struct|enum|union|opaque|error { ... };` (anchored
;     after `const` and `=` so a container in a type annotation before `=` is not misread as a type def).
;   - Tests: all three Zig forms (`test "..."`, `test ident`, anonymous `test`); indexed under the `test `
;     prefix with quotes stripped in ingest_sidecap.h (LangFacts::prefixedTestDecl), and testScope is set
;     by inFileTestScope in src/ingest_names.h.
;   - Calls: bare `f()` only in STEP 1. Qualified calls (`fs.openFile()`, `Type.f()`, `value.method()`)
;     are intentionally uncaptured until slice 6a lands, so they stay at zero instead of guessing a bare name.
;     `@`-builtins parse as `builtin_function`, never `call_expression`, so they cannot bind user symbols.
;
; Deferred / disclosed floors: `@import` file edges, qualified calls, `.zon`, Zig-to-C FFI edges,
; comptime-generated names, `anytype` / function-pointer calls, `usingnamespace`, empty containers
; (`struct {}`), and Zig 0.15 inline-asm clobber syntax.

(struct_declaration
  (function_declaration
    name: (identifier) @name) @definition.method)

(enum_declaration
  (function_declaration
    name: (identifier) @name) @definition.method)

(union_declaration
  (function_declaration
    name: (identifier) @name) @definition.method)

(opaque_declaration
  (function_declaration
    name: (identifier) @name) @definition.method)

(function_declaration
  name: (identifier) @name) @definition.function

(variable_declaration
  "const"
  .
  (comment)*
  .
  (identifier) @name
  "="
  .
  (comment)*
  .
  [
    (struct_declaration)
    (enum_declaration)
    (union_declaration)
    (opaque_declaration)
    (error_set_declaration)
  ]) @definition.struct

(test_declaration
  (string) @name
  (block)) @definition.function

(test_declaration
  (identifier) @name
  (block)) @definition.function

(test_declaration
  "test" @name
  .
  (comment)*
  .
  (block)) @definition.function

(call_expression
  function: (identifier) @name) @reference.call
