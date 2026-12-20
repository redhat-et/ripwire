; ripwire C++ tags — vendored from tree-sitter-cpp v0.23.4 queries/tags.scm,
; AUGMENTED with @reference.call (the upstream C++ tags ship definitions ONLY).

; ---- definitions (upstream) ----

(struct_specifier name: (type_identifier) @name body:(_)) @definition.class

(declaration type: (union_specifier name: (type_identifier) @name)) @definition.class

(function_declarator declarator: (identifier) @name) @definition.function

(function_declarator declarator: (field_identifier) @name) @definition.method

(function_declarator declarator: (qualified_identifier name: (identifier) @name)) @definition.method

; ---- out-of-line definitions at 2+ qualifier segments (ripwire addition — C1, memgraph F1) ----
; The upstream pattern above is the DEFINITION twin of the 2-segment CALL pattern the §H4 round replaced,
; and it fails for the same reason: tree-sitter-cpp nests qualified_identifier RIGHT-recursively, so
; `void nsD::OuterD::InnerD::deep3()` is qualified_identifier(scope: nsD, name: qualified_identifier(
; scope: OuterD, name: qualified_identifier(scope: InnerD, name: deep3))) and `name: (identifier)` binds
; nothing past the second `::`. The def was dropped at EXTRACTION — no `--skipped` row, no floor, no
; `unresolved=` — so every caller of such a method read as a leaf and the symbol was unreachable from every
; verb. Measured on memgraph (whose house style is exactly this shape): 575 of 4526 qualified out-of-line
; defs invisible, 16 of 29 extracted in one 35 KB file. ripwire's own src/ has ZERO instances, which is
; precisely why the definition half survived the round that fixed the reference half.
;
; WHY A SECOND PATTERN RATHER THAN WIDENING THE FIRST TO `name: (_)`. The reference side widened in place
; because its 2-segment pattern would otherwise DOUBLE-MINT (ingest.cpp performs no ref-level dedup). Here
; the two patterns are disjoint by construction: `declarator:` anchors both to the function_declarator, and
; the inner qualified_identifier this pattern binds is the OUTER one's `name:` child, never a declarator —
; so a given definition matches exactly one of them at every depth. Keeping them separate leaves every
; pre-fix capture byte-identical and keeps the depth-1 operator pattern below unambiguous. Widening to
; `(_)` would additionally sweep in `destructor_name` and `template_function` declarators, which are a
; different (still open, still disclosed) gap and not this one.
;
; The captured node is the INNER qualified_identifier — ingest_names.h descends it to the innermost `name:`
; link (innermostQualifiedName), which restores all three properties the depth-1 path already has: the
; bare final name, a `nameByte` on the identifier itself, and a PARENT whose `scope:` field is the
; IMMEDIATE enclosing type — so `deep3` keys as `InnerD::deep3`, not as the outermost `nsD::deep3`.
(function_declarator declarator: (qualified_identifier name: (qualified_identifier) @name)) @definition.method

; ---- operator methods (ripwire addition) ----
; The upstream C++ tags capture methods only via identifier/field_identifier/qualified_identifier
; declarators; an OPERATOR's declarator is a distinct node kind (operator_name for symbolic/subscript/
; call/arrow ops, operator_cast for conversion ops), so operators were invisible. These three patterns
; mirror the method patterns above for each operator declarator kind. The @name span is the whole
; operator token — `operator==`, `operator[]`, `operator<<` (the last emitted XML-escaped as
; `operator&lt;&lt;`). LIMITATION: operator CALL edges are out of scope. Implicit `a == b` parses as a
; binary_expression (not a call_expression); resolving it to operator== needs semantic overload
; resolution, outside the tool's contract. Even EXPLICIT `a.operator==(b)` does not parse as a clean
; `field_expression field:(operator_name)` call in this grammar (its function child resolves to `a`),
; so no @reference.call pattern is added for it. Operators are captured as DEFINITIONS only; their
; fan-in stays low.

; member operator (in-class):  bool operator==( const V& ) const;  V& operator=( ... );  T& operator()( int );
(function_declarator declarator: (operator_name) @name) @definition.method

; out-of-line operator definition:  bool V::operator==( const V& ) const { ... }
(function_declarator declarator: (qualified_identifier name: (operator_name) @name)) @definition.method

; conversion operator:  operator bool() const;  operator MyType() const;  (declarator kind = operator_cast;
; the whole node spans `operator bool() const`, so ingest.cpp trims it to the `operator <type>` name)
(operator_cast) @name @definition.method

(type_definition declarator: (type_identifier) @name) @definition.type

; INDEX-ALIAS-CONST: the alias forms the typedef pattern above never matched, each a definition whose
; target is the written type (src/aliasdef.h aliasShapeOf reads it; --defs prints it as to=).
;   `using X = Y;` / `template<class T> using V = std::vector<T>;` / a class-scope `using value_type = T;`
;   (alias_declaration; a function-local one drops in dropGatedCapture, like a local const)
;   `namespace L = lib::v2;` (namespace_alias_definition)
;   `typedef void (*Fn)(int);` / `typedef int Fn2(int);` (a function type: t="functype")
;   `typedef struct S *SP;` (a pointer typedef)
; NOT aliases, and not matched here: `using namespace ns;` and `using ns::name;` (using_declaration, below).
(alias_declaration name: (type_identifier) @name) @definition.alias
(namespace_alias_definition name: (namespace_identifier) @name) @definition.alias
(type_definition declarator: (function_declarator declarator: (parenthesized_declarator (pointer_declarator declarator: (type_identifier) @name)))) @definition.functype
(type_definition declarator: (function_declarator declarator: (type_identifier) @name)) @definition.functype
(type_definition declarator: (pointer_declarator declarator: (type_identifier) @name)) @definition.type

(enum_specifier name: (type_identifier) @name) @definition.type

(class_specifier name: (type_identifier) @name) @definition.class

; ---- out-of-line NESTED CLASS/STRUCT definitions (ripwire addition — N08/N11/N12 candidate-head-bound
; and ugrep-extraction-gap lane, 2026-08-25) ----
; The two patterns above bind `name: (type_identifier)`, which matches only a BARE (unqualified) class
; name. A nested class DEFINED OUT OF LINE — the class-level twin of the out-of-line METHOD idiom the
; qualified_identifier method pattern above already handles — writes its own name as a qualified_identifier
; instead (`class Outer::Inner : Base { … };`), so neither upstream pattern matches and the class itself is
; silently dropped at EXTRACTION: no symbol, no --skipped row, no floor, invisible to `--for`/ranking/the
; call graph. Measured on ugrep's reflex/input.h: `class BufferedInput::dos_streambuf : public
; std::streambuf { … }` (and its sibling `class Input::dos_streambuf : … { … }`) never became a `cls`
; symbol, so a bare `--for="dos_streambuf"` could rank the CONSTRUCTOR (a real `fn` def, since a
; constructor's own name is the class name too) and the unrelated IN-CLASS forward declaration
; (`class dos_streambuf;`, captured by the plain pattern above with no qualifier at all — and, being
; unqualified, colliding across every enclosing class that forward-declares the same nested name) but never
; the gold definition itself.
;
; Members already scope correctly to "Outer::Inner" without this pattern — ingest_names.h's `enclosingScopeOf`
; walk is structural (it reads the class_specifier's own `name:` field AS WRITTEN, whether or not the tags
; query captured that node as a symbol), so a constructor inside the class body was never the problem. Only
; the CLASS's own bare name resolved to nothing, because nothing ever minted it as a symbol.
;
; Same fix, same shape as the out-of-line method pattern above: capture the qualified_identifier itself as
; @name. ingest_names.h's `cppDefNameReseat` (language-generic over every C++ definition capture, not method-
; specific) descends it to the innermost identifier for the symbol's bare NAME ("dos_streambuf"), and the
; canonical-scope rule two calls later (`qualifierOf` first, `enclosingScopeOf` only when that is empty)
; reads the immediate qualifier off the untouched parent for the SCOPE ("BufferedInput") — the same
; "out-of-line `A::b` -> 'A'" convention already in force for methods, so the class's own scope names its
; ENCLOSING container while its members' scope (unchanged) names the class itself, exactly as a normal
; (non-qualified) class/member pair already does. `body:(_)` on both patterns mirrors the upstream
; struct_specifier requirement above: only a real out-of-line DEFINITION carries a body — ISO C++ has no
; syntax for a qualified out-of-line FORWARD declaration of a nested class (`class Outer::Inner;` outside
; the class body is unqualified-only), so the bodyless case is not a live shape this drops on purpose.
(class_specifier name: (qualified_identifier) @name body:(_)) @definition.class

(struct_specifier name: (qualified_identifier) @name body:(_)) @definition.class

; ---- class SPECIALIZATION headers (ripwire addition — C++ template scopes, test/cpptmplscopecheck.sh) ----
; `template <> struct Info<char> : CharBase {};` and `template <class T> struct Slot<T*> : Base { … };` name their
; class with a template_type, which none of the class patterns above bind, so a specialization's BASE CLAUSE was
; never read: a specialization that only inherits its members was invisible, and the resolver's template-family
; fallback could pin a call to a sibling that does not apply. Captured as @definition.specialization, which ingest
; never turns into a symbol (the members already carry the specialization's canonical scope): it emits only the
; header's inherit refs, with the specialization's canonical template-id as the derived name
; (ingest_names.h captureSpecializationHeader).
(class_specifier name: (template_type) @name body:(_)) @definition.specialization

(struct_specifier name: (template_type) @name body:(_)) @definition.specialization

; ---- module-level settings constants (ripwire addition — r3 q10) ----
; Same rationale and --match-verified declarator shapes as queries/c/tags.scm (the C++ grammar
; extends tree-sitter-c): file-scope `static const char* DEFAULT_HOSTS[] = { … }` tables and
; namespace-scope `inline constexpr int MAX_DEPTH = 12;`. Two scope wrappers because namespace
; (and extern "C") bodies are declaration_list, not translation_unit; class members are
; field_declaration_list, so member fields never match either pattern (they get their own capture
; below, 2026-08-12). Gated in ingest_names.h (dropConstantCapture): SCREAMING_SNAKE keeps (the r3 q10
; convention), and since the 2026-08-12 module-constant round a const/constexpr/constinit
; type_qualifier on the declaration ALSO keeps, case-blind — the qualifier keyword is the evidence
; (the Rust const_item rationale), which is what makes `constexpr std::uint32_t kParserVer = 61;`
; findable by name. Mutable non-SCREAMING globals still drop.

(translation_unit
  (declaration
    declarator: (init_declarator
      declarator: [
        (identifier) @name
        (pointer_declarator declarator: (identifier) @name)
        (array_declarator declarator: (identifier) @name)
        (pointer_declarator declarator: (array_declarator declarator: (identifier) @name))
      ])) @definition.constant)

(declaration_list
  (declaration
    declarator: (init_declarator
      declarator: [
        (identifier) @name
        (pointer_declarator declarator: (identifier) @name)
        (array_declarator declarator: (identifier) @name)
        (pointer_declarator declarator: (array_declarator declarator: (identifier) @name))
      ])) @definition.constant)

; ---- class-static constants (ripwire addition — the module-constant round, 2026-08-12) ----
; `static constexpr int kMaxDepth = 3;` inside a class/struct/union body is a field_declaration
; (NOT a declaration/init_declarator — in-class member initializers bind through the default_value
; field), so the module-scope patterns above never see it: pre-fix NO class-static constant was
; indexed, not even a SCREAMING one (probed 2026-08-12). This pattern is deliberately LOOSE — it
; also matches every plain default-member-initializer (`int retries = 3;`) — because tags-pass
; predicates did not run before #355 (see the cast-keyword note below) and child ORDER between `static` and
; `constexpr` is not fixed in source. The whole keep decision lives in ingest_names.h
; (fieldConstantCaptureKept): keep iff the field carries BOTH a `static` storage_class_specifier
; AND a const/constexpr/constinit type_qualifier — per-instance fields (default-initialized or
; const non-static) drop. Bitfields bind through bitfield_clause, never default_value, and cannot
; match. Class-scope variable templates sit under template_declaration, not directly in the
; field_declaration_list, and are out of scope (disclosed, not captured).
(field_declaration_list
  (field_declaration
    declarator: [
      (field_identifier) @name
      (pointer_declarator declarator: (field_identifier) @name)
      (array_declarator declarator: (field_identifier) @name)
    ]
    default_value: (_)) @definition.constant)

; ---- instance FIELDS (ripwire addition — the member-variable round, card A3, 2026-09-02) ----
; Every per-object data member of a class/struct/union body: `int count = 0;`, `char* label;`,
; `int& ref;`, `int buf[8];`, a bitfield `unsigned x : 3;` — declared or default-initialized alike.
; Deliberately LOOSE like the class-static-constant pattern above (tags-pass predicates did not run before #355):
; it also matches `static int live;` and `static constexpr int kMax = 3;`. The keep decision is
; ingest_names.h fieldCaptureKept: a `static` storage_class_specifier DROPS the capture — a class-static
; constant keeps its @definition.constant row above (t="var"), and a mutable static member is not a
; per-object field (disclosed in the --uses member legend). Method declarations bind through
; function_declarator and never match this alternation. Fields of an ANONYMOUS struct/union have no
; owner name and are dropped at extraction (Symbol::scope empty — disclosed). t="field",
; id=path::Owner::field; use-sites via --uses=Owner.field (test/fieldusescheck.sh).
(field_declaration_list
  (field_declaration
    declarator: [
      (field_identifier) @name
      (pointer_declarator declarator: (field_identifier) @name)
      (pointer_declarator declarator: (pointer_declarator declarator: (field_identifier) @name))
      (reference_declarator (field_identifier) @name)
      (array_declarator declarator: (field_identifier) @name)
      (pointer_declarator declarator: (array_declarator declarator: (field_identifier) @name))
    ]) @definition.field)

; ---- CUDA memory-space module bindings (ripwire addition — the cudacheck §7b close-out) ----
; `__constant__ float rk_scaleTable[ 64 ];` carries NO initializer (host fills it via
; cudaMemcpyToSymbol), so the init_declarator patterns above can never match it — that, not the
; qualifier, was the measured 2026-08-04 gap. These two patterns take the UNINITIALIZED shape: a
; module-scope declaration with a plain (non-init, non-function) declarator. They carry NO qualifier
; constraint at all, for two stacked reasons measured on the vendored grammars: (1) the query cannot
; name the `__constant__` token — this file also compiles against tree-sitter-cpp (.cpp/.h/.metal),
; which lacks it, and ts_query_new would reject the whole query there; (2) a `(type_qualifier)` child
; constraint sees only `__constant__`/`__managed__` — tree-sitter-cuda parses `__device__` as an
; ANONYMOUS token child of the declaration (its only named children are the type and the declarator),
; invisible to any named-node constraint. The whole qualifier test therefore lives in ingest_names.h
; (cudaMemorySpaceQualifierOf), the same capture-time home as isCppCastKeyword, because tags-pass
; predicates did not run before #355 (see the cast-keyword note below). Policy enforced there: `__constant__`
; extracts case-blind (the keyword is the evidence — the Rust const_item rationale);
; `__device__`/`__managed__` are mutable device globals and stay behind the SCREAMING gate; no
; memory-space token drops. The BLAST RADIUS of these unconstrained patterns is all of Lang::Cpp
; (.cpp/.cc/.cxx/.h/.hpp/.hh/.metal, not just .cu/.cuh), so it was measured, not argued (2026-08-10,
; port round): on ripwire's own src/ and on four real C++/CUDA trees the maps are BYTE-IDENTICAL to
; the pre-port binary's everywhere the qualifier is absent — every raw non-CUDA match is dropped by
; the ingest test, and the only added rows anywhere carry a memory-space qualifier in a .cu/.cuh.
; Function prototypes never match (their declarator is a function_declarator); function-local
; `__shared__` tiles never match (their scope is a compound_statement, not
; translation_unit/declaration_list).

(translation_unit
  (declaration
    declarator: [
      (identifier) @name
      (pointer_declarator declarator: (identifier) @name)
      (array_declarator declarator: (identifier) @name)
      (array_declarator declarator: (array_declarator declarator: (identifier) @name))
      (pointer_declarator declarator: (array_declarator declarator: (identifier) @name))
    ]) @definition.constant)

(declaration_list
  (declaration
    declarator: [
      (identifier) @name
      (pointer_declarator declarator: (identifier) @name)
      (array_declarator declarator: (identifier) @name)
      (array_declarator declarator: (array_declarator declarator: (identifier) @name))
      (pointer_declarator declarator: (array_declarator declarator: (identifier) @name))
    ]) @definition.constant)

; The same uninitialized shape under a PREPROCESSOR CONDITIONAL — measured against NVIDIA/cuda-samples
; (2026-08-04): the header-guard idiom (`#ifndef X_CUH` around the whole file) and the dual-compile
; `#ifdef __CUDACC__` region both make the declaration a child of preproc_ifdef/preproc_if (else/elif
; branches are their own node kinds), so the translation_unit/declaration_list anchors above never see
; it — volumeRender's `__constant__ float3x4 c_invViewMatrix;` and particles' `__constant__ SimParams
; cudaParams;` were measured misses. These four wrappers are deliberately UNANCHORED (guards nest:
; `#ifndef` guard + `#if` region is two levels), so they also fire on function-local declarations under
; a conditional — safe because legal CUDA allows the three memory-space qualifiers ONLY at namespace
; scope, so every function-local match lacks the qualifier and drops in ingest. 2-D tables
; (quasirandomGenerator's `c_Table[A][B]`) get the nested array_declarator alternative. The INITIALIZED
; patterns above deliberately do NOT gain preproc wrappers: that would newly extract #if-gated
; SCREAMING constants in plain C++ — a real behavior change for non-CUDA code that needs its own
; r3-q10-style measurement round, not a rider on this one.

(preproc_ifdef
  (declaration
    declarator: [
      (identifier) @name
      (pointer_declarator declarator: (identifier) @name)
      (array_declarator declarator: (identifier) @name)
      (array_declarator declarator: (array_declarator declarator: (identifier) @name))
      (pointer_declarator declarator: (array_declarator declarator: (identifier) @name))
    ]) @definition.constant)

(preproc_if
  (declaration
    declarator: [
      (identifier) @name
      (pointer_declarator declarator: (identifier) @name)
      (array_declarator declarator: (identifier) @name)
      (array_declarator declarator: (array_declarator declarator: (identifier) @name))
      (pointer_declarator declarator: (array_declarator declarator: (identifier) @name))
    ]) @definition.constant)

(preproc_else
  (declaration
    declarator: [
      (identifier) @name
      (pointer_declarator declarator: (identifier) @name)
      (array_declarator declarator: (identifier) @name)
      (array_declarator declarator: (array_declarator declarator: (identifier) @name))
      (pointer_declarator declarator: (array_declarator declarator: (identifier) @name))
    ]) @definition.constant)

(preproc_elif
  (declaration
    declarator: [
      (identifier) @name
      (pointer_declarator declarator: (identifier) @name)
      (array_declarator declarator: (identifier) @name)
      (array_declarator declarator: (array_declarator declarator: (identifier) @name))
      (pointer_declarator declarator: (array_declarator declarator: (identifier) @name))
    ]) @definition.constant)

; ---- function-like macros (macro-edges round) ----
; A FUNCTION-LIKE `#define NAME(args) body` becomes an indexed symbol (ingest_crawl.h defKind maps "macro" ->
; SymKind::Macro, t="macro" — a disclosed-degraded kind: the replacement text is an unparsed token in this
; grammar, so edges out of the body come from ingest_relations.h's captureMacroBodyCalls lexical scan, and a
; call-shaped invocation of the name is re-tagged role="macro", never role="call"). This closes the
; macro-only-header hole (a header holding nothing but macros contributed ZERO symbols; ensemble.h's
; coverage precondition names exactly that shape). Deliberately NOT captured on the C++ path: OBJECT-LIKE
; `#define MAXN 42` (preproc_def) — a value alias, not a call-edge participant (the C tags.scm keeps its
; historical preproc_def capture, now honestly kinded t="macro"). Empty-body function-like macros are
; dropped in ingest_relations.h (preprocFunctionDefHasBody): an empty replacement defines nothing callable.
(preproc_function_def
  name: (identifier) @name) @definition.macro

; ---- references (ripwire addition — calls drive the PageRank edges) ----

(call_expression
  function: (identifier) @name) @reference.call

(call_expression
  function: (field_expression
    field: (field_identifier) @name)) @reference.call

; QUALIFIED CALLS AT ANY DEPTH. tree-sitter-cpp nests
; qualified_identifier RIGHT-recursively — `rw::inner::targetFn` is
; qualified_identifier(scope: ctx, name: qualified_identifier(scope: inner, name: targetFn)) — so the
; 2-segment pattern this REPLACES (`name: (identifier)`) bound nothing past the second `::`: 31 in-repo
; call sites on the CLI↔MCP seams produced NO reference at all, invisible to --uses/--callers/--edit-check
; AND to `ambiguous=`/`unresolved=` (the drop is at EXTRACTION, before resolution can account for it).
; `name: (_)` is depth-unbounded and also covers the `name: (template_function)` case (`ns::tmplFn<int>()`),
; which needs no pattern of its own.
;
; WHY THE 2-SEGMENT PATTERN IS REPLACED, NOT KEPT ALONGSIDE. ingest.cpp mints ONE RawRef per query match and
; performs no ref-level dedup, so a 2-segment call matching both patterns is minted TWICE (measured on the
; W1 throwaway tree: `--uses=fnv1aMultiply` 27 → 56), and the duplicates double-count into `ambiguous=` AND
; `unresolved=`. One pattern, one match, one reference.
;
; The captured @name is now the inner node, whose TEXT still carries the remaining scope
; (`inner::targetFn`); ingest.cpp re-splits it at the last TOP-LEVEL `::` into name + immediate qualifier so
; the canonical `qualifier::name` tier keeps resolving these precisely at every depth. finalSegment() alone
; is NOT safe here — it truncates at the first `<`, which would name
; `numeric_limits<std::size_t>::max()` as `numeric_limits`.
(call_expression
  function: (qualified_identifier
    name: (_) @name)) @reference.call

; USING-DECLARATION RE-EXPORTS (r9 loss bucket 1): `using lib::doWork;` — at namespace scope, inside a
; namespace body, or at class scope (`using Base::method;` — same node kind, matched wherever it appears) —
; is a single-symbol re-export, and pre-lever it minted NO reference at all: the site was invisible to
; --uses even though call RESOLUTION through the re-exported name already worked. The site is now a
; role="import" use-site of the target (ingest.cpp maps @reference.import → RefRole::Import; import refs
; never enter the call graph — graph.h admits Call+Macro only, so a never-called re-export gains the row
; and no edge). The name field binds the INNER node, so a 3+-segment `using a::b::c;` captures `b::c` and
; the existing H4 re-split recovers name `c` / immediate qualifier `b`, exactly as for qualified calls.
;
; EXCLUDED AT CAPTURE TIME, not here (ingest_names.h usingDeclarationIsDirective — passesPredicates is not
; wired into the tags pass, same story as the cast keywords): `using namespace ns;` (no single-symbol
; target; its qualified form `using namespace lib::nested;` matches this pattern and must be dropped) and
; `using enum E;` (re-exports the ENUMERATORS, not the named type). `using alias = type;` is a different
; node kind (alias_declaration) and never matches. A bare `using namespace x;` (unqualified) binds no
; qualified_identifier and never matches either.
(using_declaration
  (qualified_identifier
    name: (_) @name)) @reference.import

; EXPLICIT-TEMPLATE-ARGUMENT CALLS: `tmplFn<int>( a )` parses as
; call_expression function: (template_function name: (identifier) arguments: (template_argument_list)) —
; a distinct node kind none of the patterns above match, so these were dropped by the same silent mechanism
; (measured: `--callers=writeTally` returned 0 with a def and two call sites).
;
; WHY THE CAST KEYWORDS ARE NOT EXCLUDED HERE. tree-sitter-cpp parses `static_cast<T>(x)` as this exact
; shape, so this pattern also matches all four C++ cast keywords (171 sites in src/ alone). The natural fix
; — a `(#not-eq? @name "static_cast")` predicate — did NOT work before #355: the tags pass ran no predicates
; (measured: the predicate left --uses=static_cast at 165). #355 runs the string ones, so this filter can move here.
; The exclusion therefore lives at capture time in ingest_names.h (isCppCastKeyword), where it is enforceable.
(call_expression
  function: (template_function
    (identifier) @name)) @reference.call

; MEMBER CALLS WITH EXPLICIT TEMPLATE ARGUMENTS: `r.f<T>( x )` / `p->f<T>( x )` parse as
; call_expression function: (field_expression field: (template_method name: (field_identifier) arguments: …)),
; and the disambiguated `x.template f<T>()` / `this->template f<T>()` wrap that template_method in a
; dependent_name. The member pattern above binds `field: (field_identifier)` and the pattern just above binds
; a template_function, so neither shape minted a reference (measured 2026-09-16: `--callers=get` count="0"
; for `r.get<K>( 1 )` beside count="1" for `r.plain( 1 )`, and --quality-delta read a method reached only
; this way as dead code). test/cppqualcheck.sh §12.
;
; @name is the field_identifier, as in the plain member pattern, so the NAME needs no text surgery. What the
; wrapper does change is every parent walk that starts at @name: receiverOf (ingest_binds.h) climbs through
; template_method/dependent_name to the field_expression — otherwise `other.f<T>()` reads as a BARE call and
; the enclosing-class rule pins it to the caller's own same-named method — and callArity's bounded parent
; walk still reaches the call node (3 hops, 4 behind `template`).
;
; One alternation, one pattern: a node matches exactly one branch, so each call is minted once.
(call_expression
  function: (field_expression
    field: [
      (template_method name: (field_identifier) @name)
      (dependent_name (template_method name: (field_identifier) @name))
    ])) @reference.call

; MACRO-DEFINED TEST BODIES (LB-E, r10 gitnexus harvest 2026-08-20): `TEST_CASE( "title" ) { … }` —
; doctest/Catch2's block-forming test macros — cannot be expanded by tree-sitter, so the source parses
; as TWO SIBLING nodes: an (expression_statement (call_expression …) (MISSING ";")) and a bare
; (compound_statement …). Neither is a definition, so pre-70 the body's calls attributed to NOTHING
; (measured on this repo: five pageRankDouble call sites invisible to --callers while --grep found all
; five — and --test-gate/--affected/tested= all rest on exactly those test→subject edges).
;
; This pattern captures the SHAPE ONLY: any identifier-call statement whose immediate next named
; sibling is a compound_statement. It deliberately over-matches — a real `logCall( "x" );` followed by
; an unrelated block inside a function body is this exact shape — because tags-pass predicates did not
; run before #355 (same story as the cast keywords above). The three real gates live at capture time in
; ingest_names.h's testMacroBlockPartsOf: the callee must be a KNOWN test macro (kTestBlockMacroNames),
; the statement must carry the error-recovery MISSING ";" (a real semicolon disqualifies), and a title
; string literal must be present in the argument list (it becomes the symbol's name; the identifier
; captured as @name here is only the name-list key). TEST_CASE_TEMPLATE/SCENARIO_TEMPLATE are a
; documented gap: error recovery swallows their block INTO the argument list, so no sibling
; compound_statement exists and this pattern cannot see them.
((expression_statement
  (call_expression
    function: (identifier) @name)) @definition.testmacroblock
 .
 (compound_statement))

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

; #446 base clause as a capture (family 7): the base type under a C++ base_class_clause, the same
; direct kinds the captureBases chain accepted. The class-def path reads this capture now (the
; @reference.base reader in ingest_sidecap.h); template specializations keep their own walk
; (captureSpecializationHeader), so the C++ chain itself stays for that caller.
(class_specifier
  name: [(type_identifier) (qualified_identifier)]
  (base_class_clause
    [ (type_identifier) @name
      (qualified_identifier) @name
      (template_type name: (type_identifier) @name) ]) @reference.base)
(struct_specifier
  name: [(type_identifier) (qualified_identifier)]
  (base_class_clause
    [ (type_identifier) @name
      (qualified_identifier) @name
      (template_type name: (type_identifier) @name) ]) @reference.base)
; Pack expansions (`class Foo : Bases...`) and dependent bases (`class Foo : T`)
; parse as template_parameter_pack / type_parameter nodes, which the capture
; does not match — the same shapes the old chain's kind list did not match either.
