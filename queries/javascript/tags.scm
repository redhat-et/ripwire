; ripwire JavaScript tags — written for ripwire (.js/.jsx/.mjs/.cjs).
; tree-sitter-javascript is the PARENT grammar of tree-sitter-typescript, so this mirrors
; queries/typescript/tags.scm almost exactly — the differences are all "JS has no type layer":
;   - a class name is (identifier), NOT (type_identifier)   [JS has no distinct type namespace]
;   - no interface_declaration / abstract_class_declaration / type_alias / *_signature
;   - JS adds class EXPRESSIONS (class), function EXPRESSIONS with a name, object-literal method
;     pairs (pair key: value: arrow), and CommonJS require() (captured as a plain call below).
; Verified against the v0.23.1 grammar with an AST dump (see the langcheck fixture).

; ---- definitions ----

(function_declaration
  name: (identifier) @name) @definition.function

(generator_function_declaration
  name: (identifier) @name) @definition.function

; named function EXPRESSION: `const f = function foo(){..}` — the inner name is a def too
(function_expression
  name: (identifier) @name) @definition.function

(class_declaration
  name: (identifier) @name) @definition.class

; class EXPRESSION: `const C = class Foo {..}`
(class
  name: (identifier) @name) @definition.class

(method_definition
  name: (property_identifier) @name) @definition.method

; const foo = (..) => {..}  /  const foo = function(){..}  -> a named function
(lexical_declaration
  (variable_declarator
    name: (identifier) @name
    value: [ (arrow_function) (function_expression) (generator_function) ])) @definition.function

; var foo = () => {..}  (legacy `var` form)
(variable_declaration
  (variable_declarator
    name: (identifier) @name
    value: [ (arrow_function) (function_expression) (generator_function) ])) @definition.function

; object-literal method:  { run: () => {..} }  /  { run: function(){..} }
(pair
  key: (property_identifier) @name
  value: [ (arrow_function) (function_expression) ]) @definition.function

; ---- JS shape round (test/jsshapecheck.sh — webpack@957bf3a + node@427d2e1 lib/, 2026-08-04) ----

; class field bound to an arrow/function — the bound-method idiom, the JS spelling of the TS shape
; closed in d2854f4 (the two tags.scm are separate; the TS fix did not cover this file). Scoped to
; callable VALUES for the same reason as TS: plain data fields are 98 (webpack) / 542 (node lib)
; sites of pure noise. `static` is an optional anonymous token, so this matches static fields too.
; The property alternation carries #private fields (`#drain = () => {..}`) — same idiom, same map row.
(field_definition
  property: [ (property_identifier) (private_property_identifier) ] @name
  value: [ (arrow_function) (function_expression) ]) @definition.method

; #private method — `#push(x) {..}` is a method_definition whose name is a
; private_property_identifier, which the property_identifier pattern above never matched:
; 232 invisible methods in node lib/ alone. The name keeps its `#`.
(method_definition
  name: (private_property_identifier) @name) @definition.method

; CJS export assignment — `module.exports.NAME = fn` / `exports.NAME = fn` mints a function ON the
; export object (47 webpack/lib sites, 0 extracted before this round). Structurally these patterns
; capture EVERY `a.b = fn` / `a.b.c = fn`; the object-text scoping (exports / module.exports) lives
; in ingest_names.h (isCjsExportTarget) because tags-pass predicates did not run before #355 — see the SCREAMING_SNAKE
; precedent above. `!name`-scoped to ANONYMOUS values: a named function expression already defines
; its inner name, and capturing both would double the row.
(assignment_expression
  left: (member_expression
    object: (identifier)
    property: (property_identifier) @name)
  right: [ (arrow_function) (function_expression !name) ]) @definition.cjsexport

(assignment_expression
  left: (member_expression
    object: (member_expression
      object: (identifier)
      property: (property_identifier))
    property: (property_identifier) @name)
  right: [ (arrow_function) (function_expression !name) ]) @definition.cjsexport

; prototype method — `Foo.prototype.bar = function (..) {..}`, the pre-class idiom node lib/ still
; carries 332 sites of; the 163 with ANONYMOUS values were invisible (the rest rode a named inner
; function expression, hence the same `!name` scope). The inner `object:` is unconstrained so any
; qualifier depth matches (`net.exports.Socket.prototype.x`); the `.prototype.` text test is the
; ingest_names.h gate (isPrototypeMemberTarget) — instance-slot assignments (`sock.onclose = fn`,
; `this.state.h = fn`) share the shape and must stay out.
(assignment_expression
  left: (member_expression
    object: (member_expression
      property: (property_identifier))
    property: (property_identifier) @name)
  right: [ (arrow_function) (function_expression !name) ]) @definition.protomethod

; ---- module-level settings constants (r3 q10 — bench/headtohead/r3-headroom-2026-08-03) ----
; Mirrors queries/typescript/tags.scm (same rationale, same --match-verified shapes; the JS grammar
; shares the program/lexical_declaration/export_statement nodes). The legacy `var CONFIG = {...}`
; spelling is included — pre-ES6 settings tables are exactly the config-module target — but `let`
; is not (a mutable counter, not config). SCREAMING_SNAKE-gated in ingest.cpp like TS.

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

(program
  (variable_declaration
    (variable_declarator
      name: (identifier) @name)) @definition.constant)

(export_statement
  (variable_declaration
    (variable_declarator
      name: (identifier) @name)) @definition.constant)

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

; ---- references (calls) ----
; A bare `require("x")` / `import()` is itself a call_expression with an (identifier) function,
; so it is captured by the first rule below — no separate import rule needed for the call graph.

(call_expression
  function: (identifier) @name) @reference.call

(call_expression
  function: (member_expression
    property: (property_identifier) @name)) @reference.call

; #private method call — `this.#push(x)` / `Transport.#register(y)`. Without this the #private
; defs above would enter the graph as unreachable islands (the property_identifier pattern one up
; never matches a private_property_identifier).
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

(new_expression
  constructor: (identifier) @name) @reference.call

; H4: qualified `new` — `new ns.Inner()` / `new a.b.C()`. member_expression nests LEFT (property: is
; always the final segment at any depth), so this binds the constructed CLASS name regardless of
; namespace depth — same ctor-ref-to-class-def precedent as the bare form above. Verified with
; --match on fixtures/js at 2 AND 3 segments, empirically, not just assumed from the grammar shape.
(new_expression
  constructor: (member_expression
    property: (property_identifier) @name)) @reference.call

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
; first place. A `<>…</>` fragment has no `name:` field and is likewise never captured. (.jsx routes
; through this same javascript grammar — test/jsshapecheck.sh §6 already pins that route.)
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

; #448 route registration — `obj.VERB('/path', …, handler)`, captured like every other shape (family 7)
; instead of the old text-gated walk. The C++ arm re-checks the verb table, the leading '/' and a
; function-valued last argument — a Map/cache `.get('/x', fallback)` with a non-function second
; argument must not register a route.
(call_expression
  function: (member_expression
    property: (property_identifier))
  arguments: (arguments
    . (string))) @route.def

; #446 round 4 (JavaScript): class bases as @reference.base captures. LangFacts::basesAsCaptures turns the
; captureBases walk off for JavaScript. class_heritage holds the base expression directly: an identifier or a
; member_expression (`ns.Base`, one base named by its last segment) is a base, and so is either one inside
; parentheses (`extends (Base)`). A call (`extends mixin(Base)`) or any other computed expression names
; nothing. A class declaration and a NAMED class expression are definitions; an anonymous one is not, so it
; does not match. @reference.base sits on class_heritage, so its parent is the class (emitBaseRef's `self`).
(class_declaration
  (class_heritage
    [ (identifier) (member_expression) ] @name) @reference.base)

(class_declaration
  (class_heritage
    (parenthesized_expression
      [ (identifier) (member_expression) ] @name)) @reference.base)

(class
  name: (identifier)
  (class_heritage
    [ (identifier) (member_expression) ] @name) @reference.base)

(class
  name: (identifier)
  (class_heritage
    (parenthesized_expression
      [ (identifier) (member_expression) ] @name)) @reference.base)
