; ripwire Swift tags — for alex-pinkus/tree-sitter-swift (node types verified vs node-types.json).
; Definitions + @reference.call (the stock tree-sitter-swift tags.scm ships definitions only).

; ---- definitions ----
(function_declaration name: (simple_identifier) @name) @definition.function
(protocol_function_declaration name: (simple_identifier) @name) @definition.method   ; a protocol's contract methods
(class_declaration name: (type_identifier) @name) @definition.class                  ; class / struct / enum / actor (an extension's name is a user_type: see the conformance pattern below)
(protocol_declaration name: (type_identifier) @name) @definition.interface           ; the Lego socket
(property_declaration name: (pattern) @name) @definition.var

; init / subscript / deinit — the members whose "name" is a keyword, not an identifier (mirrors C++
; ctors / operator[] / dtor, which ARE captured). tree-sitter-swift models each as a *_declaration node
; with NO name field; the `init`/`subscript`/`deinit` keyword is an anonymous token. Capture that token
; as @name (exactly like the C++ (operator_cast) @name pattern) so the symbol name is `init`/`subscript`/
; `deinit`. Applies to CONCRETE members AND protocol requirements (a protocol's `init(...)` / `subscript`
; requirement parses to the same node), matching how protocol_function_declaration is captured above.
(init_declaration      "init"      @name) @definition.method
(subscript_declaration "subscript" @name) @definition.method
(deinit_declaration    "deinit"    @name) @definition.method

; ---- shapes the 2026-08-04 real-corpus round measured at ~0% (test/swiftshapecheck.sh) ----
; Ground truth: Alamofire @0455bfb + swift-nio @7297328, blanked-scan cross-checked with
; single-capture --match queries.

; enum cases — 247 (Alamofire) + 1 209 (nio) sites, none extracted. One def per NAME (a comma
; list `case a, b` matches once per name); associated/raw values change nothing. Same
; @definition.constant bucket as C++ enumerators; enum_entry exists only in enum bodies, so no
; gate is needed — a switch ARM is a different node entirely.
(enum_entry name: (simple_identifier) @name) @definition.constant

; typealiases — 39 + 962 sites. A nio ChannelHandler's `typealias InboundIn` IS its wire
; contract. Same @definition.type bucket as C++ type_definition.
(typealias_declaration name: (type_identifier) @name) @definition.type
(associatedtype_declaration name: (type_identifier) @name) @definition.type

; protocol property requirements — 12 + 65 sites (nio's Channel alone declares 30+). The
; method requirements were captured (protocol_function_declaration above); the property half of
; the same contract was not. The name: field is the whole (pattern); the identifier is inside.
(protocol_property_declaration name: (pattern (simple_identifier) @name)) @definition.var

; operator functions — 4 + 62 sites, every one a BUILTIN token (`static func == (...)`);
; (custom_operator) alone measured ZERO on both corpora, so the anonymous-token alternation
; carries the real weight. The name: field also binds the return type on this grammar, which is
; why these are explicit tokens rather than a wildcard.
(function_declaration name: [ "==" "!=" "===" "!==" "<" ">" "<=" ">=" "+" "-" "*" "/" "%"
                              "+=" "-=" "*=" "/=" "%=" "&" "|" "^" "<<" ">>" "&&" "||" "??"
                              (custom_operator) ] @name) @definition.function

; ---- conformance added by an extension (#1126): `extension Type: Protocol { … }` ----
; An extension parses as a class_declaration whose name is a (user_type), so the definition pattern above never matches it and no
; base walk runs. @name is the protocol and @implementor the extended type, the pair queries/rust/tags.scm captures for
; `impl Trait for Type` (ingest_sidecap.h emitCapturedBase -> ingest_relations.h emitCapturedImplBase). One match per
; inheritance_specifier, so `extension E: P, Q` gives two. Not matched: a plain `extension E { }`, a constraint-only
; `extension E where T: P { }` (a type_constraint is no inheritance_specifier), a suppressed `~Copyable`, and an array- or
; optional-sugar type (`extension [Int]: P`), whose name is no user_type. Gate: test/chacheck.sh section 12.
(class_declaration
    name: (user_type) @implementor
    (inheritance_specifier (user_type) @name) @reference.base)

; ---- references (calls): foo()  and  a.b() ----
(call_expression (simple_identifier) @name) @reference.call
(call_expression
  (navigation_expression suffix: (navigation_suffix suffix: (simple_identifier) @name))) @reference.call
