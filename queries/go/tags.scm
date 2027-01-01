; ripwire Go tags — derived from tree-sitter-go v0.23.4 queries/tags.scm.
; Simplified: dropped the (comment)*@doc / #strip! / #set-adjacent! doc-comment machinery
; (we don't consume docs) and the bare (type_identifier)@name @reference.type (fires on every
; type mention — pure edge noise). Kept the definition set + call references.

; ---- definitions ----

(function_declaration
  name: (identifier) @name) @definition.function

(method_declaration
  name: (field_identifier) @name) @definition.method

; interface method requirements — the contract a Go interface declares (parity with Swift protocol
; func requirements and Go impl methods). tree-sitter-go models each requirement inside an
; interface_type as a `method_elem` with a `name: (field_identifier)` field (distinct from
; `method_declaration`, which has a receiver + body). Capture it as a method def so the interface's
; contract is visible, not just the interface TYPE.
(method_elem
  name: (field_identifier) @name) @definition.method

;; honesty-small-068: a named type's KIND comes from its `type:` field — the form the grammar parsed — never a blanket
;; "struct". `type TestName string`, `type L[T any] []T`, `type W Other` are defined types (t="type"); `type F func(...)`
;; is a func type (t="functype"); struct_type / interface_type keep the two type_declaration patterns below (their
;; higher dedup specificity wins over this generic one on the same name byte). `type A = B` parses as `type_alias`, a
;; different node, which the generic pattern never matched — so aliases were not indexed at all before; they are t="alias".
(type_spec
  name: (type_identifier) @name) @definition.definedtype

(type_spec
  name: (type_identifier) @name
  type: (function_type)) @definition.functype

(type_alias
  name: (type_identifier) @name) @definition.alias

(type_declaration (type_spec name: (type_identifier) @name type: (interface_type))) @definition.interface

(type_declaration (type_spec name: (type_identifier) @name type: (struct_type))) @definition.struct

;; go-local-var (train 30): a var/const is a SYMBOL only at package scope. Anchored to source_file, so a
;; function-local `var x T = f()`, `var ( … )` group or `const k = 3` inside a func body or a func literal is not
;; captured (it was indexed as a top-level var, and its initializer's calls were charged to it, not to the
;; enclosing function). `x := f()` (short_var_declaration) was never captured. A grouped `var ( a = 1 )` parses
;; as var_declaration > var_spec_list > var_spec in this grammar, so the package-level group needs its own
;; pattern (before this lane it was not indexed at all; grouped `const ( … )` specs are direct children). Its role
;; node is the var_spec, not the declaration, so each grouped var's extent is its own line(s) and a call in one
;; spec's initializer is charged to that var, not to the group's last name.
;; Same rule as queries/rust/tags.scm const_item/static_item and queries/gdscript/tags.scm const_statement.
(source_file (var_declaration (var_spec name: (identifier) @name)) @definition.var)

(source_file (var_declaration (var_spec_list (var_spec name: (identifier) @name) @definition.var)))

(source_file (const_declaration (const_spec name: (identifier) @name)) @definition.constant)

; ---- references (calls) ----

(call_expression
  function: [
    (identifier) @name
    (parenthesized_expression (identifier) @name)
    (selector_expression field: (field_identifier) @name)
    (parenthesized_expression (selector_expression field: (field_identifier) @name))
  ]) @reference.call

; ---- channel operations on a struct field (#547) ----
; `p.queue <- w` (also a select case) is a @reference.send, `<-p.queue` in any position and `for w := range p.queue` a
; @reference.receive; @name is the FIELD. ingest_binds.h channelFieldRef keeps the ones whose receiver is a plain variable and turns
; them into RefRole::Channel records: no call, no use-site. A send or a receive on a bare identifier (a local or a parameter) is
; not captured: a channel under a local name says nothing about who holds the other end. The grammar gives `range` no operand type,
; so `range p.items` over a slice is captured too; it pairs with nothing, since nothing can send on a slice (src/channelsites.h).
(send_statement
  channel: [
    (selector_expression field: (field_identifier) @name)
    (parenthesized_expression (selector_expression field: (field_identifier) @name))
  ]) @reference.send

(unary_expression
  operator: "<-"
  operand: [
    (selector_expression field: (field_identifier) @name)
    (parenthesized_expression (selector_expression field: (field_identifier) @name))
  ]) @reference.receive

(range_clause
  right: [
    (selector_expression field: (field_identifier) @name)
    (parenthesized_expression (selector_expression field: (field_identifier) @name))
  ]) @reference.receive

; H4 (2026-07-31): explicit generic instantiation `Generic[int](1)` was investigated for widening
; and REJECTED — not shipped. It does NOT parse as call_expression; it parses as
; `type_conversion_expression(type: generic_type(type: (type_identifier), type_arguments:
; (type_arguments (type_identifier))))`. Verified with --match on bench/h4fixtures/go/main.go: this
; is EXACTLY the same shape produced by ordinary index-then-call, `fs[i](3)`
; (bench/h4fixtures/go2/conv.go) — `fs` and `i` parse as `type_identifier` nodes just like `Generic`
; and `int` do; tree-sitter has no type-system information to tell a generic instantiation apart
; from an index expression on a slice/map of funcs. A query binding
; `(type_conversion_expression type: (generic_type type: (type_identifier) @name))` matches BOTH
; `Generic[int](1)` -> "Generic" AND `fs[i](3)` -> "fs" identically (confirmed empirically, not
; inferred) — it would mint a call-ref pointing at a local variable/index target that happens to
; share a name with a defined function, which is a wrong-edge class this tool does not otherwise
; ship. The qualified/selector form (`pkg.Generic[int](x)`) makes this WORSE, not better: it needs a
; THIRD shape (`generic_type type: (qualified_type name: (type_identifier))`) layered on top of the
; already-indiscriminable base case. Idiomatic Go (type-inferred `Generic(1)`) was never affected —
; it parses as a plain call_expression and is captured by the pattern above. This widening was
; REJECTED on the evidence above rather than shipped, per this project's own rule for false-positive
; risk: reject with the evidence instead of shipping it.

; ---- import capture (the shared vocabulary of issue #358) ----
; ONE capture name: `@import.path`. For Go the captured node is the WHOLE `import_declaration`, because
; that is the unit the Include record has always been built from: `import "fmt"`, `import f "fmt"`
; (aliased), `import . "x"` (dot), `import _ "x"` (blank), cgo's `import "C"`, and a parenthesised group of
; any of those are each ONE declaration and ONE Include whose target is the declaration's clause
; (importClauseTarget in src/ingest_relations.h, applied by the DepDialect::Go normaliser in
; src/ingest_importcap.h). Capturing the inner `import_spec` / path string instead would split a group into
; one record per spec, which adds dependency edges — a behaviour change, not this slice. For the same
; reason there is no `@import.alias` / `@import.names` here: the alias, dot and blank spellings are part of
; the clause text, and a Go Include has no separate alias or names field today.
; The shape is read off a real parse (`--match`), not predicted: a declaration is `import` + exactly one
; `import_spec` or `import_spec_list`, and a broken file still yields an `import_declaration` node.
(import_declaration) @import.path
