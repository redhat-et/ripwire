; ripwire Python tags — vendored verbatim from tree-sitter-python v0.23.6 queries/tags.scm.

(module (expression_statement (assignment left: (identifier) @name) @definition.constant))

(class_definition
  name: (identifier) @name) @definition.class

(function_definition
  name: (identifier) @name) @definition.function

; ── Python shape round (test/pyshapecheck.sh — derived 2026-08-04, RE-MEASURED 2026-08-10 at
; kParserVer 59 on django@c334c1a8ff and pydantic@8898b8f; every count below is capture SITES from a
; SINGLE-capture --match confirmation, cross-checked against a CPython-ast ground truth). ──

; Annotated class attribute `x: T [= v]` — the typed field surface: pydantic model fields,
; dataclass fields, TypedDict/NamedTuple members, ClassVar (2 django + 5 653 pydantic sites, 0%
; EXCLUSIVE recall before). The `type:` field is the structural line that keeps django's 12 131
; plain un-annotated data attrs (`field = models.CharField()`) OUT of the map.
(class_definition body: (block (expression_statement (assignment left: (identifier) @name type: (type)) @definition.constant)))
; (Member-variable round, card A3: the annotated class attribute STAYS a t="var" map symbol — the pre-round
; contract pyshapecheck pins in the map. It is not re-kinded to a field, because a field never enters the
; symbol universe and the flagless map must stay byte-identical; `Owner.attr` reaches it through the
; symbol scope tier as the name-matched --uses answer, not the member form.)

; Instance attribute bound in a method: `self.x = …` / `self.x: T = …` at ANY depth under the method — the ONE
; Python FIELD shape (IngestResult::fields, never a map symbol)
; (an `if` in __init__ still declares it). tree-sitter has no descendant operator and tags-pass
; predicates did not run before #355, so the pattern is LOOSE — it matches `obj.x = …` too — and the gate lives in
; ingest_names.h fieldCaptureKept: the receiver must be the bare identifier `self` and the assignment
; must sit inside a function inside a class. ONE symbol per (class, name): ingest_sidecap.h keeps the
; lowest-byte assignment per key (the definition), every later one is a role="write" use-site
; (test/fieldusescheck.sh arm F). `cls.x = …` is not captured (disclosed).
(assignment left: (attribute object: (identifier) attribute: (identifier) @name)) @definition.field

; Plain class-body assignment, kept ONLY when the enclosing class's base NAME is an enum family
; (132 sites in django — stdlib enum plus the Choices family — and 108 in pydantic). The semantic
; half lives in dropGatedCapture/isPyEnumMemberTarget — tags-pass predicates did not run before #355, so the name
; test cannot live here.
(class_definition body: (block (expression_statement (assignment left: (identifier) @name !type) @definition.enummember)))

; A lambda bound to a class attribute is callable surface (26 pydantic sites) — the same line the
; JS round drew for field_definition bound to an arrow.
(class_definition body: (block (expression_statement (assignment left: (identifier) @name right: (lambda)) @definition.function)))

; ONE guard level of module bindings: TYPE_CHECKING blocks, platform ifs, import-fallback trys —
; 29+2+8+27+70+8+0 django and 157+0+19+0+16+6+0 pydantic sites lived one guard deep. Case-BLIND like
; the vendored module pattern above (constcheck.sh §5); two guard levels stay out (pyshapecheck §4).
; A tuple-unpack or a chained `a = b = v` INSIDE a guard is not reachable from a direct-child
; `left: (identifier)` capture and stays out — 6 django / 7 pydantic sites, disclosed in the gate.
(module (if_statement (block (expression_statement (assignment left: (identifier) @name) @definition.constant))))
(module (if_statement alternative: (elif_clause (block (expression_statement (assignment left: (identifier) @name) @definition.constant)))))
(module (if_statement alternative: (else_clause (block (expression_statement (assignment left: (identifier) @name) @definition.constant)))))
(module (try_statement (block (expression_statement (assignment left: (identifier) @name) @definition.constant))))
(module (try_statement (except_clause (block (expression_statement (assignment left: (identifier) @name) @definition.constant)))))
(module (try_statement (else_clause (block (expression_statement (assignment left: (identifier) @name) @definition.constant)))))
(module (try_statement (finally_clause (block (expression_statement (assignment left: (identifier) @name) @definition.constant)))))

; Tuple-unpack module binding `A, B = 1, 2` — one def per identifier (2 django sites).
(module (expression_statement (assignment left: (pattern_list (identifier) @name)) @definition.constant))

(call
  function: [
      (identifier) @name
      (attribute
        attribute: (identifier) @name)
  ]) @reference.call

; ASSERTED (lane asserted-signal): pytest's assertion is the `assert` STATEMENT, a keyword, not a call. It is recorded as a call named
; `assert` (a keyword: no definition can take the name, so the site is always outside the tree, like `assertEqual` from unittest), and
; graph.h assertingTestSymbols reads it through langfacts.h kPythonAssertionCalls like every other language's assertion call.
(assert_statement "assert" @name) @reference.call

; An element access `obj[ k ]` is a call of the receiver class's subscript operator method — `__getitem__`, or
; `__setitem__` as an assignment's target — WHEN a receiver rule proves that class (`self[ k ]` in a class, a typed
; parameter or local, a constructed receiver). @name is the RECEIVER here, not a callee name: ingest_binds.h
; subscriptOperatorRef names the operator from the language's table (kSubscriptOperatorMethods) and records the site
; as RefRole::Subscript, which graph.h's resolve loop admits only on that proof (test/subscriptopcheck.sh).
(subscript
  value: (_) @name) @reference.subscript

; PY-PROPERTY-READ: reading `obj.p` runs the getter when obj's class defines `@property def p` — the same rule as the
; element access above: @name is the RECEIVER, ingest_binds.h propertyReadRef keeps only a read of the value (not a method
; call's callee, an assignment target or a `del`) as a RefRole::Subscript site named `p`, and graph.h takes it up as the
; call `obj.p()` only where a receiver rule proves the class and the target is a property getter (test/propertyreadcheck.sh).
(attribute
  object: (_) @name) @reference.property

; PY-RAISE-CTOR: a bare `raise X` / `raise m.X` constructs X exactly as `raise X()` does, so it is recorded as that call
; (role Call, like the call pattern above). ingest_binds.h pyRaiseNamesModuleBinding keeps it only where the file binds the
; raised name at module scope (a class or an import; m by an import), never a raised instance (test/raisectorcheck.sh).
(raise_statement . (identifier) @name) @reference.raise
(raise_statement . (attribute object: (identifier) attribute: (identifier) @name)) @reference.raise

; Shared import vocabulary (#358). The dependency target is still ONE per statement: the first
; name of a plain import, or the module_name of a from-import. An aliased first name captures the
; whole aliased_import; normalisePythonImport keeps only its module (#478 gap 2).
; The child anchor captures only the first plain-import name. The C++ side (ingest_importcap.h)
; imposes the old container reach/depth; statement patterns remain unanchored so conditional and
; function imports keep coverage.
(import_statement . name: (_) @import.path)
(import_from_statement module_name: (_) @import.path)

; Every named clause binds, even when it is not the first dependency target. @import.names is
; one member of that clause list per match; @import.alias is its optional local rename. Wildcards
; bind no name here, as before. Keep aliases in the SAME match as their named target.
(import_statement name: (dotted_name) @import.names)
(import_statement name: (aliased_import
  name: (dotted_name) @import.names
  alias: (identifier) @import.alias))
(import_from_statement name: (dotted_name) @import.names)
(import_from_statement name: (aliased_import
  name: (dotted_name) @import.names
  alias: (identifier) @import.alias))

; #448 route registration — `@app.VERB('/path')` / `@app.route('/path', methods=[…])` directly above a
; function definition. The C++ arm reuses the old walk's body: the verb table, the `methods=` keyword
; and the leading-'/' rule.
(decorator
  (call
    function: (attribute
      attribute: (identifier))
    arguments: (argument_list
      . (string)))) @route.def

; #446 round 3 (Python): class bases as @reference.base captures. LangFacts::basesAsCaptures turns the
; captureBases walk off for Python, so these patterns take what the walk took from `superclasses:`: a bare
; identifier, a dotted attribute (one base, named by its last attribute; the qualifier rides on the ref) and
; the value of a subscript (`Generic[T]` names Generic, never the type argument). A keyword argument
; (`metaclass=M`), a call (`namedtuple(...)`) and a splat (`*bases`) name nothing, so no pattern takes them.
; @reference.base sits on the argument list, so its parent is the class (emitBaseRef's `self`).
(class_definition
  superclasses: (argument_list
    [ (identifier) (attribute) ] @name) @reference.base)

(class_definition
  superclasses: (argument_list
    (subscript
      value: [ (identifier) (attribute) ] @name)) @reference.base)
