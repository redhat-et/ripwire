; ripwire Rust tags — vendored from tree-sitter-rust v0.23.2 queries/tags.scm.
; Kept verbatim except: (1) the @reference.implementation patterns are dropped (impl blocks are
; not calls; they'd inflate edges without modeling call flow — calls drive edges, not declarations);
; (2) H4 W3 adds the `::`-path / turbofish call patterns below (upstream has neither, so
; upstream loses the dominant Rust call form too; RUST-TURBOFISH completes the turbofish set); (3) H4 W3 moves the @definition.method capture
; from the `declaration_list` wrapper onto the `function_item` — see the note at that pattern; (4) slice 4d (#489) reads
; `impl Trait for Type` as a @reference.base capture (the trait implementations pattern below).

; ADT definitions

(struct_item
    name: (type_identifier) @name) @definition.class

(enum_item
    name: (type_identifier) @name) @definition.class

(union_item
    name: (type_identifier) @name) @definition.class

; type aliases

(type_item
    name: (type_identifier) @name) @definition.class

; method definitions
;
; H4 W3 SPAN FIX (divergence from the vendored upstream file — see header). The `@definition.method`
; capture used to sit on the `declaration_list` WRAPPER. That node has no `body:` field, so ingest's
; span-widening walk climbed one more level to the `impl_item`/`mod_item` (which does) and every method
; in a block got THE WHOLE BLOCK as its [startByte,endByte) span. Consequences, all measured before the
; fix: `--expand=bump` printed the entire `impl Widget { ... }`; per-method loc/cx/ccx/params/maxNest
; described the block, not the method; and — the one that breaks the call graph — reference
; enclosing-attribution resolved EVERY call in the block to whichever method the DefSweep's active stack
; happened to leave on top (the last-sorted identical span), so `Self::helper()` inside `bump` was
; attributed to `helper` calling ITSELF. The discriminator this pattern exists for is "the function_item
; sits inside a declaration_list" — that is expressed by the pattern SHAPE, so the capture belongs on the
; function_item, where `body:` is found immediately and no climb happens. Dedup is unaffected: identity is
; (fileId, name-token start byte) and Method still outranks Function on specificity.
(declaration_list
    (function_item
        name: (identifier) @name) @definition.method)

; function definitions

(function_item
    name: (identifier) @name) @definition.function

; trait definitions
(trait_item
    name: (type_identifier) @name) @definition.interface

; trait implementations (family 4, slice 4d, #489) — a ripwire addition, same divergence discipline as the header notes.
; `impl Trait for Type { … }` makes Type an implementor of Trait. The impl is a SIBLING of the type's own definition, not
; a child of it, so the class-def path cannot see it: the base-relations consumer reads it here instead (ingest_sidecap.h
; specialReferenceFate, the @reference.base arm -> ingest_relations.h emitCapturedRustImplBase -> emitBaseRef). @name is
; the trait as written (its final segment is the base name; a qualified path is kept as memberPath), and @implementor is
; the implementing type (its final segment rides the reference's qualifier, because the impl lives outside the type's
; span). The @implementor capture is named outside the reference./definition./import. families on purpose (roleOf would
; otherwise take it for the match's role node); its presence is what selects the sibling-impl reading, so the consumer
; spends no Lang:: test. Both fields are required, so an inherent `impl Type { … }` never matches. UNANCHORED: an impl in
; a `mod`, a function body or a block is read the same; one a macro writes is not (a macro_rules! body is a token tree),
; and one inside a macro invocation's arguments is re-read only for its calls (ingest_rustmacroargs.h isRelationRow).
; Known gap kept from the walk this replaced: `impl Trait for &Type` records `&Type`, which names no type (test/chacheck.sh).
(impl_item
    trait: (_) @name
    type: (_) @implementor) @reference.base

; module definitions
(mod_item
    name: (identifier) @name) @definition.module

; macro definitions

(macro_definition
    name: (identifier) @name) @definition.macro

; module-level settings constants (r3 q10 — bench/headtohead/r3-headroom-2026-08-03; a ripwire
; addition, same divergence discipline as the header notes). `const MAX_CONNECTIONS: usize = …` /
; `static DEFAULT_TIMEOUT_MS: u64 = …` are constants BY CONSTRUCTION — the keyword is the evidence,
; so unlike the convention-based grammars these are NOT SCREAMING_SNAKE-gated in ingest.cpp.
; Shapes verified with --match on the constcheck fixture.

; go-local-var (train 30): only item-scope constants are symbols — the crate root (source_file) and a
; declaration_list (mod / impl / trait / extern block bodies). A `const`/`static` declared inside a fn,
; method or closure body (a `block`) is local to that block, so it is not captured (it was indexed as a
; top-level var). Same rule as the Go var/const and GDScript const patterns.
(source_file
  (const_item
    name: (identifier) @name) @definition.constant)

(declaration_list
  (const_item
    name: (identifier) @name) @definition.constant)

(source_file
  (static_item
    name: (identifier) @name) @definition.constant)

(declaration_list
  (static_item
    name: (identifier) @name) @definition.constant)

; references (calls)

(call_expression
    function: (identifier) @name) @reference.call

(call_expression
    function: (field_expression
        field: (field_identifier) @name)) @reference.call

; Qualified `::`-path calls — the DOMINANT Rust call form
; (`Widget::new()`, `util::deep::deepfn()`, `Self::helper()`, `Widget::bump(&mut w)`), 100% invisible
; before this pattern. tree-sitter-rust nests scoped_identifier LEFT — `util::deep::deepfn` is
; `scoped_identifier(path: scoped_identifier(path: identifier, name: identifier), name: identifier)` —
; so the `name:` field IS the final segment at EVERY depth and ONE pattern covers all of them. The
; turbofish-on-a-TYPE spelling `Vec::<u32>::new()` is also this node kind
; (`scoped_identifier(path: generic_type, name: identifier)`, verified by --match), so it needs no
; second pattern. ingest_sidecap.h mints the ref's `qualifier` from the `path:` sibling (rustQualifierOf, ingest_names.h).
(call_expression
    function: (scoped_identifier
        name: (identifier) @name)) @reference.call

; Turbofish on the CALLEE itself — `generic::<u32>(1)`, `W::assoc::<u8>(2)`, `crate::m::f::<T>(x)`, `w.meth::<u32>(4)` —
; wraps the callee in `generic_function(function: <callee>, type_arguments: …)`. One pattern per callee kind, the
; same three kinds the plain call patterns above take, so the @name node (and its parent: the scoped_identifier
; or field_expression the qualifier/receiver readers climb to) is the SAME node it is for the call written
; without the turbofish. RUST-TURBOFISH: H4 claimed the scoped variant "does NOT occur (0 hits on the fixture)";
; the fixture only spelled `Vec::<u32>::new` (turbofish on the TYPE: scoped_identifier-over-generic_type,
; covered above). Turbofish on a path FUNCTION or a METHOD does occur — `--match` on test/rustturbofishcheck.sh's
; corpus finds `W::tf_assoc` and `w.tf_meth` under generic_function — and both were calls no pattern
; captured (--callers on zed missed half its caller files). No cast trap here — Rust has no
; `static_cast<T>(x)` call-shaped keyword.
(call_expression
    function: (generic_function
        function: (identifier) @name)) @reference.call

(call_expression
    function: (generic_function
        function: (scoped_identifier
            name: (identifier) @name))) @reference.call

(call_expression
    function: (generic_function
        function: (field_expression
            field: (field_identifier) @name))) @reference.call

; EDGE-PRELUDE-VETO: a macro invocation (`assert!`, `json!`, `format!`) is captured as @reference.macro, so the reference carries
; RefRole::Macro: it binds only to an indexed `macro_rules!` of that name (graph.h namespaceCompatible), never to a function, module
; or type that shares the name, and with no indexed macro it is a call outside the tree (external=).
(macro_invocation
    macro: (identifier) @name) @reference.macro

; RUST-MACRO-PATH: a path macro invocation (`crate::__define_thing!(..)`, `axum_core::__define_rejection! { .. }`, `serde_json::json!(..)`)
; is the same Macro site, named by its last segment; ingest keeps the written path (`$crate` read as `crate`), and graph.h binds it only
; to a macro that path proves (receiverevidence.h rustRule3Proves): an outside crate's path never reaches an in-tree namesake.
(macro_invocation
    macro: (scoped_identifier
        name: (identifier) @name)) @reference.macro
