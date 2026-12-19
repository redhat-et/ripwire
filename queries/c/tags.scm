; ripwire C tags — written for ripwire (.c). Derived from the upstream tree-sitter/tree-sitter-c
; v0.24.1 queries/tags.scm (definitions only: struct/union/enum/typedef/function) plus the SAME
; @reference.call augmentation the C++ tags.scm already carries (upstream C tags ship definitions
; ONLY, matching upstream C++). tree-sitter-c is the grammar tree-sitter-cpp itself EXTENDS, so the
; lower node shapes below (function_declarator, field_expression, call_expression) are byte-for-byte
; the same as the C++ patterns in queries/cpp/tags.scm — this file mirrors them, C-only surface.
;
; C structure the call graph cares about:
;   - struct/union/enum/typedef -> def nodes (the containers + the type-alias bucket)
;   - function DEFINITIONS (function_declarator inside a function_definition, or a bare prototype
;     declaration) -> the def nodes calls resolve TO
;   - object-like (#define X 1) and function-like (#define F(x) ...) macros -> def nodes, same
;     @definition.macro bucket Rust's macro_definition already uses (macro-edges round: ingest_crawl.h's
;     defKind maps "macro" -> SymKind::Macro, t="macro" — the kind now says what the thing is; a
;     call-shaped invocation of a function-like macro's name is a role="macro" edge, never role="call",
;     and its replacement text is body-scanned for outgoing calls. Empty-body FUNCTION-LIKE macros are
;     dropped in ingest_relations.h (preprocFunctionDefHasBody): an empty replacement defines nothing callable; object-like stay indexed)
;   - calls (bare `f()` and `recv->f()` / `recv.f()` via a struct field) -> the call references (edges)
;   - `#include` / `#import` -> Includes, via the @import.path captures at the foot of this file:
;     `preproc_include`'s `path:` carries the ordinary spelling and `preproc_call`'s `argument:` carries
;     `#import` (this grammar has no #import rule of its own). The CFamily normaliser
;     (ingest_importcap.h::normaliseCFamilyImport) strips the delimiters, reads the quote-vs-angle bit, and
;     drops every other preproc_call spelling — `#pragma`, `#error`, `#warning` and `#include_next` among them
;     (`#include_next` is a disclosed floor, not an oversight). captureIncludes (ingest_relations.h) no longer
;     walks C-family files at all.
;
; Deliberately NOT captured (noise, matching the C++/Java/Ruby convention): plain variables, struct
; fields, enumerators. NOT modeled: function POINTERS assigned dynamically (`ops->init = my_init;`
; then `ops->init()`) — the field_expression call pattern below fires on the CALL site syntax, not
; on data-flow, so it captures `s.fn()`/`s->fn()` call shapes the same way C++ member calls are
; captured; resolving WHICH function a pointer field holds is out of this tool's static-syntax scope
; (same limitation the C++ tags.scm documents for operator-overload calls).

; ---- definitions ----

(struct_specifier
  name: (type_identifier) @name
  body: (_)) @definition.class

(declaration
  type: (union_specifier
    name: (type_identifier) @name)) @definition.class

(enum_specifier
  name: (type_identifier) @name) @definition.type

(type_definition
  declarator: (type_identifier) @name) @definition.type

(function_declarator
  declarator: (identifier) @name) @definition.function

; #define NAME ...            (object-like macro)
(preproc_def
  name: (identifier) @name) @definition.macro

; #define NAME(params) ...    (function-like macro)
(preproc_function_def
  name: (identifier) @name) @definition.macro

; settings constants (r3 q10 — bench/headtohead/r3-headroom-2026-08-03): file-scope
; `static const int C_MAX_BUFFER_BYTES = 4096;` and the pointer/array table forms
; (`static const char* DEFAULT_HOSTS[] = { … };`) — feature-flag/settings tables at
; translation-unit scope. The (translation_unit …) wrapper keeps function-local declarations out;
; the declarator alternation covers the three --match-verified nestings (identifier /
; pointer→identifier / array→identifier) plus array-of-pointers (pointer→array→identifier).
; SCREAMING_SNAKE-gated in ingest.cpp, so `int c_mutable_global = 3;` stays unindexed — the
; "plain variables" noise exclusion above still holds for everything convention marks mutable.
(translation_unit
  (declaration
    declarator: (init_declarator
      declarator: [
        (identifier) @name
        (pointer_declarator declarator: (identifier) @name)
        (array_declarator declarator: (identifier) @name)
        (pointer_declarator declarator: (array_declarator declarator: (identifier) @name))
      ])) @definition.constant)

; ---- references (calls) ----

(call_expression
  function: (identifier) @name) @reference.call

(call_expression
  function: (field_expression
    field: (field_identifier) @name)) @reference.call

; ---- struct/union FIELDS (ripwire addition — the member-variable round, card A3, 2026-09-02) ----
; The C twin of queries/cpp/tags.scm's @definition.field: every data member of a struct/union body.
; Same loose shape, same ingest_names.h fieldCaptureKept gate (a `static` specifier is impossible on
; a C struct member, so nothing drops here). NOTE the coverage boundary, disclosed in the member
; legend: `.h` is C++-owned, so most C headers' fields extract under the C++ grammar; a field declared
; in a `.c` body extracts here as t="field" but its USE-SITES are not indexed — the read/write
; value-use pass is armed for C++/ObjC/Python only.
(field_declaration_list
  (field_declaration
    declarator: [
      (field_identifier) @name
      (pointer_declarator declarator: (field_identifier) @name)
      (pointer_declarator declarator: (pointer_declarator declarator: (field_identifier) @name))
      (array_declarator declarator: (field_identifier) @name)
      (pointer_declarator declarator: (array_declarator declarator: (field_identifier) @name))
    ]) @definition.field)

; ---- import capture (the shared vocabulary of issue #358) ----
; ONE capture name for every include spelling this grammar has. The node is the path TOKEN as written,
; delimiters included — `"dep.h"`, `<dep.h>`, or a bare macro name — and the CFamily normaliser turns it
; into a bare path plus the quote-vs-angle bit. Read off a real parse with `--match`, never predicted
; (13 hits over the test/importcapcheck.sh fixture: every #include in all three grammars plus the two
; ObjC #import). The UNANCHORED shape is what reaches an include written inside an #if/#else/#elif guard,
; which is the union-over-arms posture ingest_relations.h already documents — a spurious edge, never a
; missing one.
(preproc_include
  path: (_) @import.path)

; `#import "x.h"` is `#include` + include-once, so it MUST yield the same Include edge — this is the edge
; that connects a .metal shader to the FX headers it pulls in (10 of the 45 shaders in the measured
; reference tree use it). THIS GRAMMAR HAS NO #import RULE, so it lands as the generic preproc_call
; (`directive:` the spelling, `argument:` the token). Probed, not assumed: under both the C and the C++
; grammar the `#import` lines match here and NOT the preproc_include pattern above, while under the ObjC
; grammar the very same lines match preproc_include — which is why queries/objc/tags.scm carries only the
; pattern above.
;
; THE PATTERN IS DELIBERATELY OVER-BROAD, and the C++ gate is what narrows it. Every OTHER preproc_call
; matches here too — measured on the same fixture, `#pragma once` and `#error "stop"` both land — and none
; of them is a physical dependency. A tree-sitter query predicate (`#eq? @_d "#import"`) would say so,
; but the tags pass never evaluates predicates (the same fact that keeps `using namespace ns;` gated in
; C++, in ingest.cpp). So the CFamily normaliser reads the directive text and drops every spelling that
; is not `#import`: a dropped row is a floor, and a captured `#pragma` would have been a WRONG edge.
(preproc_call
  argument: (preproc_arg) @import.path)
