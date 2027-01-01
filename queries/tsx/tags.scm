; ripwire TSX tags — written for ripwire. .tsx ONLY.
;
; tree-sitter-typescript ships two grammars: plain "typescript" (queries/typescript/tags.scm — a .ts
; file cannot contain JSX, by the TypeScript language's own rule) and "tsx" (this one — a real
; superset that adds jsx_self_closing_element/jsx_opening_element/jsx_closing_element/
; jsx_namespace_name/…). Until #285 tsx really was a strict superset of typescript for every node
; queries/typescript/tags.scm named, so kLangTable's .tsx row shared that ONE query text (the same
; precedent .cu/.cuh still use: tree-sitter-cuda is a generated superset of tree-sitter-cpp, and both
; share querySub "cpp"). #285 needed patterns naming JSX-only node types, and tree-sitter's
; ts_query_new refuses the WHOLE query when even one pattern names a node type the grammar does not
; have — adding those patterns to the shared file made the plain typescript grammar fail to compile
; ANY pattern (measured: `[ripwire] tags.scm compile error for typescript at byte N (err 2) —
; skipping language`, which silently dropped every .ts symbol and reference, not just JSX ones).
;
; So this file exists to hold what typescript/tags.scm has PLUS the JSX additions, compiled only
; against the tsx grammar (kLangTable's .tsx row points at querySub "tsx", not "typescript"). Every
; non-JSX pattern below is a byte-for-byte copy of queries/typescript/tags.scm and MUST be kept in
; sync with it by hand — the same duplication precedent queries/c/tags.scm vs queries/cpp/tags.scm
; already carries for two related-but-diverging grammars, and for the identical structural reason: no
; include/import mechanism exists for tags.scm, and the two grammars now genuinely diverge (JSX nodes
; exist in one, not the other).

; ---- definitions ----

(function_declaration
  name: (identifier) @name) @definition.function

(generator_function_declaration
  name: (identifier) @name) @definition.function

(class_declaration
  name: (type_identifier) @name) @definition.class

(abstract_class_declaration
  name: (type_identifier) @name) @definition.class

(interface_declaration
  name: (type_identifier) @name) @definition.interface

(enum_declaration
  name: (identifier) @name) @definition.class

(type_alias_declaration
  name: (type_identifier) @name) @definition.type

(method_definition
  name: (property_identifier) @name) @definition.method

; `#render() {..}` — an ES #private method is a distinct node the pattern above never matched
; (same gap jsshapecheck closed for JS: the two tags.scm files are separate). 120 sites in
; openclaw @7a0a4c5f, 2026-08-04, with 326 `this.#x(...)` call sites — a class's whole internal
; call graph went missing.
(method_definition
  name: (private_property_identifier) @name) @definition.method

; `abstract foo(): T;` — the contract half of an abstract base. method_signature above only covers
; .d.ts-style signatures; an abstract member is its own node, so before this pattern an abstract
; class published its name and nothing a caller could bind to. 76 sites in openclaw — and --lego
; reads exactly this shape when it lists an interface's method contract beside its implementors.
(abstract_method_signature
  name: (property_identifier) @name) @definition.method

; `send = async (payload) => {..}` — a class field bound to a callable IS the class's callable
; surface: reachable as `obj.send(...)` exactly like a method_definition, and the whole point of the
; bound-method idiom. 287 sites in openclaw. Scoped to arrow/function VALUES on purpose: a
; public_field_definition with any value at all is >5000 sites there (a --match floor), i.e. mostly
; data members, and taking those would bury the map. Same reason the object-literal `pair` form
; stays out — see test/tsshapefix/objectliteral.ts.
(public_field_definition
  name: [ (property_identifier) (private_property_identifier) ] @name
  value: [ (arrow_function) (function_expression) ]) @definition.method

; const foo = (..) => {..}  /  const foo = function(){..}  -> a named function
(lexical_declaration
  (variable_declarator
    name: (identifier) @name
    value: [ (arrow_function) (function_expression) (generator_function) ])) @definition.function

; the lazy-facade export: `export const f: M["f"] = ((...args) => ..) as M["f"];`. The cast puts an
; as_expression (or satisfies_expression) where the pattern above looks for the arrow itself, so
; every one of these read as an unnamed const and — not being SCREAMING_SNAKE — was dropped by the
; convention gate. 105 sites in openclaw, and they are not marginal: that idiom is how its entire
; public `src/plugin-sdk/` surface is written, so each miss was an exported API entry point --for
; structurally could not surface.
(lexical_declaration
  (variable_declarator
    name: (identifier) @name
    value: [ (as_expression        (parenthesized_expression [ (arrow_function) (function_expression) (generator_function) ]))
             (satisfies_expression (parenthesized_expression [ (arrow_function) (function_expression) (generator_function) ])) ])) @definition.function

; ---- module-level settings constants (r3 q10 — bench/headtohead/r3-headroom-2026-08-03) ----
; `const PASSWORD_HASHERS = [...]` at module scope: a settings/config constant is a real, rankable
; symbol — before these patterns a whole settings module contributed ZERO symbols to the map, so
; --for structurally could not surface it (the r3 head-to-head's only unrecoverable loss).
; Shape verified with --match: the (program …) wrapper keeps function-local consts out; the export
; form nests (program (export_statement (lexical_declaration …))) so it needs its own pattern.
; "const"-keyword-anchored (a top-level `let` is a mutable counter, not config). Scoped to
; SCREAMING_SNAKE names by LangFacts::constNeedsScreamingGate (langfacts.h, applied by
; ingest_names.h::dropConstantCapture — tags predicates did not run before #355),
; so `const retryBudget = 3` stays unindexed and an ALL-CAPS arrow const dedups to its Function def.

(program
  (lexical_declaration
    "const"
    (variable_declarator
      name: (identifier) @name)) @definition.constant)

(export_statement
  (lexical_declaration
    "const"
    (variable_declarator
      name: (identifier) @name)) @definition.constant)

; declaration-file signatures (kept so .d.ts still yields symbols)
(function_signature
  name: (identifier) @name) @definition.function

(method_signature
  name: (property_identifier) @name) @definition.method

; lane lego-transitive (M2): a class FACTORY — `const Sub = Base.extend('Sub', …)` (nunjucks' node classes). The call
; returns a class extending its receiver, so the declarator is a class definition. Captured by shape here, kept only by
; ingest_names.h isJsClassFactory (tags-pass predicates did not run before #355): property `extend`, first argument a string literal
; spelling the declared name — `$.extend({}, a)` and an unnamed Backbone `Base.extend({…})` are object merges by shape and
; drop (a disclosed floor). The receiver becomes the base (ingest_sidecap.h, emitBaseRef).
(lexical_declaration
  (variable_declarator
    name: (identifier) @name
    value: (call_expression
      function: (member_expression)
      arguments: (arguments . (string))))) @definition.classfactory

(variable_declaration
  (variable_declarator
    name: (identifier) @name
    value: (call_expression
      function: (member_expression)
      arguments: (arguments . (string))))) @definition.classfactory

; ---- references ----

(call_expression
  function: (identifier) @name) @reference.call

(call_expression
  function: (member_expression
    property: (property_identifier) @name)) @reference.call

; `this.#retry()` — the ref half of the #private method pattern above (326 openclaw sites;
; property_identifier never matches a private_property_identifier).
(call_expression
  function: (member_expression
    property: (private_property_identifier) @name)) @reference.call

; `obj["save"](x)` (#375): a call that writes its method's name as a string literal. Only the string whose whole content is one
; string_fragment matches: a template with a hole, an escape and a computed key name nothing here. ingest_names.h
; isLiteralKeyNoName drops a key that is no identifier (`"tasks:canDelete"`), and calleeAccessParent steps over the string, so the
; receiver is read as `obj.save(x)`'s is.
(call_expression
  function: (subscript_expression
    index: (string . (string_fragment) @name .))) @reference.call

; `await f<T>(x)` — tree-sitter-typescript parses an await before an explicit type-argument call as
; `(await f)<T>(x)`: a call_expression whose function: is the await_expression, so the three patterns
; above never see the callee and the site was no reference at all (no edge, no declined or unresolved
; count). `await f(x)` without type arguments parses the other way round and is already covered. The
; @name's parent is the await_expression for the bare form (a bare call to receiverOf) and the
; member_expression for the member forms (the same receiver reading as the patterns above).
(call_expression
  function: (await_expression
    (identifier) @name)) @reference.call

(call_expression
  function: (await_expression
    (member_expression
      property: (property_identifier) @name))) @reference.call

(call_expression
  function: (await_expression
    (member_expression
      property: (private_property_identifier) @name))) @reference.call

; The same precedence quirk for the unary operators: `!f<T>(x)`, `typeof f<T>(x)`, `void f<T>(x)` and `-f<T>(x)`
; parse as `(!f)<T>(x)`, a call whose function: is the unary_expression. Same three forms, same receiver
; reading (the bare form's @name parent is the unary_expression, which receiverOf reads as a bare call).
(call_expression
  function: (unary_expression
    argument: (identifier) @name)) @reference.call

(call_expression
  function: (unary_expression
    argument: (member_expression
      property: (property_identifier) @name))) @reference.call

(call_expression
  function: (unary_expression
    argument: (member_expression
      property: (private_property_identifier) @name))) @reference.call

; One level deeper, the two stacked forms real code writes: `!await f<T>(x)` (the call's function: is
; unary(await f)) and `await await f<T>(x)` (await(await f)). Deeper stacks stay unextracted (a disclosed floor).
(call_expression
  function: (unary_expression
    argument: (await_expression
      (identifier) @name))) @reference.call

(call_expression
  function: (unary_expression
    argument: (await_expression
      (member_expression
        property: (property_identifier) @name)))) @reference.call

(call_expression
  function: (await_expression
    (await_expression
      (identifier) @name))) @reference.call

(call_expression
  function: (await_expression
    (await_expression
      (member_expression
        property: (property_identifier) @name)))) @reference.call

(new_expression
  constructor: (identifier) @name) @reference.call

; H4: qualified `new` — `new ns.Inner()` / `new a.b.C()`. member_expression nests LEFT (property: is
; always the final segment at any depth), so this binds the constructed CLASS name regardless of
; namespace depth — same ctor-ref-to-class-def precedent as the bare form above. Verified with
; --match on fixtures/ts at 2 AND 3 segments, empirically, not just assumed from the grammar shape.
(new_expression
  constructor: (member_expression
    property: (property_identifier) @name)) @reference.call

; ---- import capture (the shared vocabulary of issue #358) ----
; ONE capture name for every way this grammar loads a module: the node is the specifier STRING as written,
; quotes included, and the DepDialect::Web normaliser (src/ingest_importcap.h) strips them. Read off a real
; parse with `--match`, never predicted. Three patterns, one name:
;
;   import … from 'x'  /  import 'x'  /  import type … from 'x'      — import_statement `source:`
;   export * from 'x'  /  export { a as b } from 'x'  /  export type { T } from 'x'
;                                                                    — export_statement `source:`; every other
;                                                                      export_statement has none and never matches
;   require('x')  /  import('x')                                     — a call whose FIRST named argument is a string
;
; The call pattern is deliberately broader than a module load: it matches any bare-identifier (or `import`) call
; with a leading string, `foo('x')` included, because a tags-pass predicate (`#eq? @f "require"`) was NOT evaluated before #355
; in this tree (pinned by test/matchgrammarcheck.sh). So the C++ normaliser owns the three guards that keep an
; ordinary call out of the dependency graph: the callee TEXT is `require`/`import`, there is exactly ONE argument,
; and that argument is the string. The leading `.` anchors the capture to the first named child, so a 16 000-argument
; call yields one match, not 16 000.
;
; The patterns are UNANCHORED, so they match at any depth; the walk this replaced entered only an allowlist of
; container nodes (kJsImportContainers), and `require('x').y`, `[require('x')]`, `a ? require('x') : b` were never
; edges. src/ingest_importcap.h restores that reach from the captured node's ancestry. `import x = require('y')`
; (TS) is an import_require_clause with its own `source:` and matches nothing here, as it matched nothing before.
(import_statement
  source: (string) @import.path)

(export_statement
  source: (string) @import.path)

; Lane alias-import: a RE-EXPORT's names, through the binds channel (src/ingest_importcap.h webReexportBindOf → LocalBindKind
; ReExport, read only by the --for re-export hop rows). One match per specifier of `export { a [as b] } from 'm'` (`!alias`
; keeps an aliased specifier to the second pattern alone), the source string of `export * from 'm'`, and the namespace name of
; `export * as ns from 'm'` (namespace_export, its own pattern below); a clause WITHOUT `source:` is a local export and matches nothing.
(export_statement
  (export_clause (export_specifier name: (identifier) @import.names !alias))
  source: (string))
(export_statement
  (export_clause (export_specifier name: (identifier) @import.names alias: (identifier) @import.alias))
  source: (string))
(export_statement
  "*"
  source: (string) @import.names)
; BARREL-SHORT-KEY: `export * as ns from 'm'` publishes m's whole namespace as ns (a namespace hop, ReExport var=ns importedName="*").
(export_statement
  (namespace_export (identifier) @import.names)
  source: (string))

(call_expression
  function: [ (identifier) (import) ]
  arguments: (arguments . (string) @import.path))

; #285: `<Foo />` / `<Foo>…</Foo>` invokes Foo exactly like `Foo()` — bind the OPENING tag's name only
; (self-closing has no separate closing tag; a paired element's jsx_closing_element repeats the same
; name and is deliberately NOT captured, so one JSX invocation mints exactly one edge, not two).
; `<Foo.Bar />` binds through member_expression, the identical shape `Foo.Bar()` already captures two
; rules up, so it carries a receiver the resolver narrows on the same as a member call (ingest_binds.h
; receiverOf reads the parent of @name generically; it does not care whether the grandparent is a
; call_expression or a jsx_*_element). An intrinsic tag (`<div>`, `<h1>`) parses as the SAME
; (identifier) shape as a component tag — the grammar carries no case distinction — so the
; lower-case-first-letter filter lives in C++ at capture time (isJsxIntrinsicTagIdentifier,
; src/ingest_names.h): tags-pass predicates did not run before #355 (`(#match? @name "^[A-Z]")` here would be
; silently ignored — see isCppCastKeyword's note above, measured, not assumed). A namespaced tag
; (`<svg:rect />`) needs no filter at all: verified with --match that its name field is a DIFFERENT
; grammar node, jsx_namespace_name, which no pattern below names, so it is never captured in the
; first place. A `<>…</>` fragment has no `name:` field and is likewise never captured.
(jsx_self_closing_element
  name: (identifier) @name) @reference.call

(jsx_self_closing_element
  name: (member_expression
    property: (property_identifier) @name)) @reference.call

(jsx_opening_element
  name: (identifier) @name) @reference.call

(jsx_opening_element
  name: (member_expression
    property: (property_identifier) @name)) @reference.call

; #448 route registration — `obj.VERB('/path', …, handler)`, captured like every other shape (family 7)
; instead of the old text-gated walk. The C++ arm re-checks the verb table, the leading '/' and a
; function-valued last argument — a Map/cache `.get('/x', fallback)` with a non-function second
; argument must not register a route.
(call_expression
  function: (member_expression
    property: (property_identifier))
  arguments: (arguments
    . (string))) @route.def

; #446 round 4 (TypeScript): class bases as @reference.base captures. LangFacts::basesAsCaptures turns the
; captureBases walk off for TypeScript, so these take what the walk took under a named class: the `extends`
; value when it is an identifier or a member_expression (`ns.Base`, one base named by its last segment), and
; each `implements` type that is a type_identifier, a generic_type (`J<U>`; the type arguments are stripped)
; or a nested_type_identifier (`ns.I`). A call (`extends Mixin(Base)`) names nothing, and an anonymous class
; expression is no definition here, so neither matches. An interface's `extends` is not read (a known gap, as
; it was for the walk). @reference.base sits on class_heritage, so its parent is the class (emitBaseRef's `self`).
(class_declaration
  (class_heritage
    (extends_clause
      value: [ (identifier) (member_expression) ] @name)) @reference.base)

(class_declaration
  (class_heritage
    (implements_clause
      [ (type_identifier) (generic_type) (nested_type_identifier) ] @name)) @reference.base)

(abstract_class_declaration
  (class_heritage
    (extends_clause
      value: [ (identifier) (member_expression) ] @name)) @reference.base)

(abstract_class_declaration
  (class_heritage
    (implements_clause
      [ (type_identifier) (generic_type) (nested_type_identifier) ] @name)) @reference.base)
