; ripwire Ruby tags — written for ripwire (.rb). Derived from the upstream
; tree-sitter-ruby v0.23.1 grammar node-types, verified against an AST dump (see the
; javarubycheck fixture).
;
; Ruby structure the call graph cares about:
;   - class / module definitions → def nodes (containers; module is a namespace/mixin)
;   - `def name` / `def self.name` method definitions → the def nodes calls resolve TO
;   - method calls → the call references (edges). `foo(..)` / `obj.foo` parses as (call), and
;     this query captures the (call) form's method name. A bare `foo` with no receiver, args or
;     parentheses parses as (identifier) — the same node a local-variable read is — and no query
;     can tell the two apart: ingest_binds.h captureRubyBareCalls mints those calls by Ruby's own
;     lexical local rule instead (parser version 130, test/rubybarecallcheck.sh).
;   - require / require_relative → reference edges (they ARE plain (call) nodes, captured
;     by the call rule below — no separate rule needed).
;
; Deliberately NOT captured (noise): instance/local variables, blocks, and CamelCase constant
; aliases (`CamelAlias = Struct.new(:x)` — a class-ish alias, not a settings value). SCREAMING_SNAKE
; constant assignments ARE captured — see the settings-constant pattern below (r3 q10).

; ---- definitions ----

(class
  name: [ (constant) (scope_resolution) ] @name) @definition.class

(module
  name: [ (constant) (scope_resolution) ] @name) @definition.module

; `def greet ... end`  and  `def self.greet ... end` — both are (method name: ..)/(singleton_method).
; A setter `def name=(v)` names itself with a (setter) node whose text is `name=` — that text IS the
; method's name, and the call side spells the same name for `obj.name = v` (ingest reads the
; (assignment left: (call …)) parent — see the call rule below), so the two meet by name like any
; other edge. test/rubysettercheck.sh.
(method
  name: [ (identifier) (operator) (setter) ] @name) @definition.method

(singleton_method
  name: [ (identifier) (operator) (setter) ] @name) @definition.method

; settings constants (r3 q10 — bench/headtohead/r3-headroom-2026-08-03): `PASSWORD_HASHERS = [...]`
; at toplevel or class level. (constant) is Ruby's own syntactic class for uppercase-initial names,
; so a lowercase local `x = 1` (left: (identifier)) can never match; the SCREAMING_SNAKE gate
; (LangFacts::constNeedsScreamingGate in langfacts.h, applied by ingest_names.h::dropConstantCapture)
; then drops CamelCase aliases. Unscoped on purpose:
; a method-local constant assignment is a Ruby SyntaxError (dynamic constant assignment), so this
; pattern structurally cannot capture locals. Shape verified with --match on the constcheck fixture.
(assignment
  left: (constant) @name) @definition.constant

; ---- references (calls) ----
; `foo(..)`, `obj.foo`, and `require "x"` / `require_relative "y"` are all (call) nodes —
; the method field is the callee name. A def named `foo` in the same (or another indexed)
; file becomes a real <c> edge; unresolved names (require, stdlib) drop, as everywhere else.

; A setter CALL `obj.name = v` parses as (assignment left: (call method: (identifier))) — the same
; (call) shape as a read, so this rule captures it too. ingest renames that capture `name=` (the
; assignment's `left:` field is the (call)), so it resolves to `def name=` and never to the getter.
; Stated floors, all pinned by test/rubysettercheck.sh: an operator_assignment (`obj.count += 1`,
; `obj.count ||= 1`) reads AND writes and one capture carries one name, so it keeps the getter edge
; only; a left_assignment_list (`a.x, b.y = 1, 2`) wraps its targets one level below `left:` and is
; not read either. This rule still captures only the CALL shape — but note the parser-version-121
; REVERSAL: the class-level attribute DSL (attr_reader/attr_writer/attr_accessor/attribute/attributes
; — EXACTLY these five; ActiveSupport's cattr_accessor/mattr_accessor/thread_mattr_accessor/
; class_attribute/attr_internal are deliberately not in the family) is no longer "an honest nothing".
; A class-level DSL call — receiver-less, so `obj.attr_reader :x` is still somebody's own method —
; mints Var defs (one per simple_symbol argument, plus the `<x>=` setter for the writer-side macros
; attr_writer/attr_accessor/attribute; attr_reader and the plural `attributes` — third-party DSLs
; measured READERS-ONLY, e.g. AMS/jsonapi-serializer/dry-struct — spell no setter) via the C++ side-
; capture in ingest_names.h, so a write against a defined attribute binds to the `<name>=` def instead
; of dropping. An INLINE-VISIBILITY wrapper (`private attr_reader :x`, Ruby 3 / RuboCop inline) is
; class-DSL position too: the macro evaluates first and the method IS defined, then visibility applies.
; The DSL call itself stays a reference like this one; test/rubyattrscheck.sh pins both sides.
; Disclosed floors of the DSL capture, each pinned by an arm: a `begin`- or modifier-`if`-guarded call
; and the do-block BODY of an `included`/`class_methods` (ActiveSupport::Concern), of
; `Struct.new`/`Class.new`/`Module.new`, or a non-modifier `if … then … end` block are NOT unwrapped to
; class position; and only `simple_symbol` arguments define — a quoted (`:"x"`/`:'x'`), string, or
; splat/`%i[]` argument stays an honest nothing. All of these define real methods at runtime; the
; silence is stated, never silent. Also a floor: accessors inside `class << Registry` (another object's
; singleton class) define nothing, since a def on the enclosing class would be wrong; `class << self`
; accessors define on the class. `module_function attr_accessor :x` is not a visibility wrapper (it
; raises in a class and in a module) and defines nothing.
(call
  method: (identifier) @name) @reference.call
; An element access `recv[ k ]` is a call of the receiver class's `[]` — `[]=` as an assignment's target — WHEN a
; receiver rule proves that class (`self[ k ]` in a def, through the class's include/extend ancestry; a receiver the
; code builds; a class constant's own `def self.[]`). @name is the RECEIVER here, not a callee name: ingest_binds.h
; subscriptOperatorRef names the operator from the language's table (kSubscriptOperatorMethods) and records the site
; as RefRole::Subscript, which graph.h's resolve loop admits only on that proof (test/subscriptopcheck.sh).
(element_reference
  object: (_) @name) @reference.subscript
; The Rails schema capture (test/rubyschemacheck.sh): a file whose tree holds a
; `create_table "x", … do |t| … end` call is a rendered db/schema.rb (content-gated — path plays no
; part), and each `t.<type> "name"` / `t.<type> :name` in the table block mints ONE data-kind def
; (SymKind::Section at Lang::Ruby, see model.h) via the C++ side-capture in ingest_ruby.h, span = the
; name token — Rails-generated attribute uses (`product.price`) resolve to the column as a def.
; DEFINITIONS ONLY by maintainer decision: the defs answer --uses/--grep/--whereis, but buildGraph's
; byName skips Section-Ruby, so columns admit NO call edges, only the restart share every def gets (untyped-receiver
; binding and map takeover were measured; edges may return behind an evidence rule). The four id
; spellings and `t.timestamps` also name columns (implicit `id` / `id: false` / `id: :uuid` /
; `primary_key: "x"` / created_at+updated_at); an ARRAY or symbol primary_key (composite key) mints no
; implicit id. The DSL CALLS stay references like this one (`string`, `datetime`, `create_table` remain
; external). Stated floors: `t.index`/`references`/`belongs_to`/`polymorphic`/`check_constraint`/
; `exclusion_constraint`/`unique_constraint` name no column; duplicate columns across tables stay
; SEPARATE defs (`id` on N tables -> defs="N"); `where("price > ?")` fragments stay opaque. A MIGRATION
; never contributes: a class-wrapped create_table (string- or symbol-named) is refused by the
; class/module-nest gate — the schema is the ONE source of column names; add_column/remove_column/
; change_column are argument data and read nowhere (a column added then dropped never registers).

; A superclass names its whole constant path, including the leading :: in `class B < ::Base`.
; Only match a direct child of the clause. In `class C < Factory.make` the receiver is a constant
; inside a call and says nothing about the resulting base (test/rubyinheritcheck.sh, #1125).
(class
  name: [(constant) (scope_resolution)]
  superclass: (superclass [(constant) (scope_resolution)] @name) @reference.base)

; ---- mixin directives (family 4, slice 4a) ----
; `include M` / `extend M` / `prepend M` make M an ANCESTOR of the enclosing class or module: the class's own
; method lookup reaches M's methods, which is the edge `class C < B` mints. Each constant argument is captured
; here as @name and read by the shared base-relations emitter (src/ingest_sidecap.h captureTagsFacts ->
; src/ingest_ruby.h emitCapturedRubyMixinBase -> emitBaseRef, the same emitter every language's base clause goes
; through), so no Ruby-only C++ function walks these directives any more (slice 4a retired captureRubyMixinBases).
;
; UNANCHORED on purpose, exactly like the import patterns above: the tags pass evaluates NO predicates
; (#eq?/#match? are silently ignored — test/matchgrammarcheck.sh), so this pattern states the call SHAPE and the
; C++ reader owns the two guards a query cannot state — the directive's own TEXT (without it `Logger.new( Config )`
; and `raise Error` at class-body level match the same shape) and the POSITION (class/module body, `class << self`,
; or a concern's `included do … end`; a method body, another block and the file top level emit nothing). Both guards
; already existed for this lane and stayed where they were. The capture NAME is language-neutral, so the consumer
; spends no Lang:: branch to reach it — but RUBY is its only emitter today, and the reader is Ruby's own
; (emitCapturedRubyMixinBase EXPECTS Ruby). A second language adopts the mixin concept by adding its own reader and a
; per-language dispatch at the consumer arm, never by reusing Ruby's guards. The shape/guard division is the one the
; shared import vocabulary uses for `require` (issue #358, src/ingest_importcap.h).
(call
  method: (identifier)
  arguments: (argument_list [(constant) (scope_resolution)] @name)) @reference.mixin
