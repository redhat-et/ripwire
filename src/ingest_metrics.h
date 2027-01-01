#pragma once
#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_metrics.h is a SECTION of src/ingest.cpp's translation unit - include it only from ingest.cpp (see the ingest-family split note there)"
#endif

// ingest_metrics.h — the per-definition structural metrics, moved VERBATIM from ingest.cpp in the
// 2026-08-29 split: cyclomatic complexity (Myers' &&/|| extension), cognitive complexity with its
// nesting/hump accounting (the O(children) child collection it used to hold, ChildCursor/collectChildren,
// now lives in src/infra/tschildren.h so walks outside this TU can obey the same rule), the
// essential-complexity ev(G) single-exit reduction (CtrlNode arena, EvCtx, the why-tag taxonomy),
// the local-variable-indexing walk (ln_*), the fused complexityOf DFS, and parameter/arity counting
// (countParams, cc_paramShape, callArity). Pure metric machinery: reads an AST, fills RawDef
// numbers, emits nothing. Same contract as every ingest_*.h: reopens `namespace rw` and the unnamed
// namespace inside it — one TU, one unnamed namespace, internal linkage unchanged, zero new API
// surface — under the RIPWIRE_INGEST_TU guard.

namespace rw
{

namespace
{

// ---- cyclomatic complexity: 1 + decision points in a def's subtree (Myers' &&/|| extension). ----
// Decision-point node types across our grammars (C++/Python/TS/Go/Rust/Swift + Ruby). Reported as a raw
// number (--metrics), never a gate — the map's distribution is the local baseline the agent reads against.
//
// THE CONVENTION (CX-PARITY, 2026-12-04; gate test/cxparitycheck.sh asserts it once per shape for every language):
//   cx   +1 per if / elif / else-if, loop, NON-DEFAULT case / arm / when-entry (a wildcard-only `_`, `default` or
//        `else` arm adds none: cc_isDefaultArm), catch / except / rescue (the try itself adds none), ternary, each
//        short-circuit operator (&& || and or ??, Kotlin ?:; cc_isBooleanJoin), and each comprehension for / if clause.
//   ccx  +1 per switch / match / when as a whole (not per arm), +1+nesting per if / loop / catch / ternary, +1 per
//        SEQUENCE of like boolean operators (cc_boolOp). Comprehension clauses add none.
//   nest a switch / match / when is one nesting level; so is each if / loop / catch / ternary.
//   `?.` optional chaining is NOT a decision: it propagates a null, it does not fork the path a reader follows.
// One decision per arm NODE: C/C++/JS/Java give `case 1: case 2:` one node per label, a C# switch_section holds both
// labels in one node and a Java `case 1, 2 ->` rule is one node — a grammar's arm, not its label count, is the unit.
// A match GUARD (`case p if g:`, `p if g =>`, `p when g =>`) is part of its arm and adds no decision of its own.
// Elixir's `_ ->` arm (`with … else` too) and a `cond`'s `true ->` are its default arms; each `rescue` clause is a handler;
// an anonymous `fn` is a lambda, so only its clauses after the first count (cc_elixirControlFacts).
// Grammars with no control nodes (Elixir, Clojure) reach the same convention through cc_keywordFacts: Clojure `case` /
// `cond` / `condp` / `cond->` clauses are arms, the trailing unpaired form and a `:else` / `true` cond test are the
// default, `(and …)` / `(or …)` are joins (one per extra operand; one cognitive run per list, cc_operatorText), `catch`
// is a handler, `for` is a comprehension (one per binding and :when/:while), `some->` is nil propagation like `?.`.
// A Clojure `cond` scores as one switch (ccx +1 as a whole), not as an else-if chain: a named choice for 0.7.1.
//
// `lang` exists for exactly ONE reason and the PHP/Lua port round added it: `do_statement` is a LOOP in
// the C family and a TRY in Swift (both decisions), but in Lua `do … end` is a bare SCOPE BLOCK — no
// condition, no branch. Counting it would not be a floor, it would be a wrong number, which is the one
// direction the honesty rule forbids. Every other language's answer is byte-identical to before the
// parameter existed (the Lua carve-out is the only place `lang` is read).
inline bool isDecisionType( const char* t, Lang lang ) noexcept
{
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    if( langFacts( lang ).controlViaKeywordFacts )
    {
        return false;   // its whole vocabulary is the keyword channel (cc_svControlFacts): `case_statement` is the WHOLE case there
    }
#endif
    return    kindIs( t, "if_statement" )       || kindIs( t, "if_expression" )
           || kindIs( t, "for_statement" )      || kindIs( t, "enhanced_for_statement" )      || kindIs( t, "for_range_loop" )
           || kindIs( t, "for_in_statement" )   || kindIs( t, "for_expression" )
           || kindIs( t, "while_statement" )    || kindIs( t, "while_expression" )
           || ( kindIs( t, "do_statement" ) && lang != Lang::Lua && lang != Lang::Swift ) || kindIs( t, "loop_expression" )
           || ( lang == Lang::Kotlin && kindIs( t, "do_while_statement" ) )   // Kotlin's own do/while spelling —
                                                                             // lang test first so every other
                                                                             // language short-circuits on one
                                                                             // byte compare (this chain runs per
                                                                             // named node of every def body)
           // CX-PARITY: the per-arm nodes four grammars spell their own way (C-family case_statement is below).
           // TS/JS switch_case, Java switch_block_statement_group (`case 1:`) and switch_rule (`case 1 ->`),
           // Python match `case_clause`, Swift `switch_entry`, Go type-switch `type_case`. Their default
           // spellings either are their own node (switch_default, default_case) or are caught by cc_isDefaultArm.
           || kindIs( t, "switch_case" )        || kindIs( t, "switch_block_statement_group" )
           || kindIs( t, "switch_rule" )        || kindIs( t, "case_clause" )
           || kindIs( t, "switch_entry" )       || kindIs( t, "type_case" )
           // Python comprehension clauses: `[y for y in xs if y > a]` loops once and filters once — the same
           // two decisions as the for/if statement pair it abbreviates (cx only; ccx scores neither). No `lang`
           // test: of the vendored grammars only tree-sitter-python has either node kind (checked in every
           // third_party/deps/*/src/parser.c, 2026-12-04), and the shared-file Lang:: ratchet may not rise.
           || kindIs( t, "for_in_clause" )      || kindIs( t, "if_clause" )
           // Lua: `repeat … until c` is a real post-test loop, and `elseif c then` is the flat +1 arm of
           // an if-chain (a SIBLING statement in this grammar, not a child clause, so cc_walk's else-if
           // flattening below never sees it and it must be counted here).
           || kindIs( t, "repeat_statement" )   || kindIs( t, "elseif_statement" )
           // PHP 8: each `match` arm is a decision, exactly like C#'s switch_expression_arm and Ruby's
           // `when`. `match_default_expression` is the fall-through arm and is deliberately NOT counted,
           // matching how a C-family `default:` label is not a decision (cc_isDefaultArm, applied in cc_walk).
           || kindIs( t, "match_conditional_expression" )
           || kindIs( t, "case_statement" )     || kindIs( t, "match_arm" )
           || kindIs( t, "expression_case" )    || kindIs( t, "communication_case" )
           || kindIs( t, "catch_clause" )       || kindIs( t, "except_clause" )
           || kindIs( t, "conditional_expression" ) || kindIs( t, "ternary_expression" )
           || kindIs( t, "boolean_operator" )    // Python `and`/`or`
           // Kotlin: each `when { }` arm is a `when_entry`, the per-arm decision — matching how C#'s
           // switch_expression_arm and Ruby's `when` are counted, NOT the `when_expression` head (that is
           // a nesting container, see cc_isNestingControl, the same split as Ruby's case/case_match vs
           // when/in_clause). `catch_block` is this grammar's OWN spelling of a catch handler (not
           // `catch_clause`) — but `catch_block` is ALSO a real node-type spelling in the vendored Swift
           // and Elixir grammars, where it is a PRE-EXISTING, disclosed gap (neither language's catch is
           // counted today, matching how Elixir's try/rescue routes entirely through the separate
           // keyword channel below (cc_keywordFacts), not through this predicate). Un-guarded, this string
           // would silently start counting Swift's and Elixir's catch too — an undisclosed behavior change
           // to two already-shipped languages, out of scope for the Kotlin port. `lang` scopes it to Kotlin
           // only, same carve-out shape as the Lua `do_statement` guard above.
           // CX-PARITY closed the Swift half: Swift's `do { } catch { }` used to count the `do` (one decision
           // whatever the number of catches, and one for a bare `do { }` scope block, which has none); it now
           // counts each catch_block, as every other language counts its catch. Elixir's catch arms are
           // stab_clauses counted through cc_keywordFacts, so the Elixir spelling stays out. (The Swift grammar has no
           // when_entry, so one Kotlin-or-Swift test covers both.)
           || ( ( lang == Lang::Kotlin || lang == Lang::Swift ) && ( kindIs( t, "when_entry" ) || kindIs( t, "catch_block" ) ) )
           // GDScript: `pattern_section` is one `match` ARM — the decision, exactly as Kotlin's
           // when_entry and the C-family case_statement are. The `match_statement` CONTAINER scores
           // flat +1 in cc_isNestingControl instead, so the two never double-count the same arm.
           || ( lang == Lang::GDScript && kindIs( t, "pattern_section" ) )
           // Ruby (tree-sitter-ruby node kinds): block `if`/`elsif`/`unless`/`while`/`until`/`for`, the
           // trailing modifier forms (`x if a`), each `when`/`in_clause` arm, `rescue`, and the `? :`
           // `conditional`. Ruby's `case`/`case_match` head is a nesting container (see cc_isNestingControl),
           // NOT a decision — each `when`/`in_clause` arm is the decision, matching C-family case_statement.
           || kindIs( t, "if" )                 || kindIs( t, "elsif" )
           || kindIs( t, "unless" )             || kindIs( t, "while" )
           || kindIs( t, "until" )              || kindIs( t, "for" )
           || kindIs( t, "if_modifier" )        || kindIs( t, "unless_modifier" )
           || kindIs( t, "while_modifier" )     || kindIs( t, "until_modifier" )
           || kindIs( t, "when" )               || kindIs( t, "in_clause" )
           || kindIs( t, "rescue" )             || kindIs( t, "conditional" )
           // C# (tree-sitter-c-sharp): `foreach` is a distinct loop node (not `for_statement`); each
           // classic-switch `case`/`default` arm is a `switch_section`, each modern switch-expression
           // arm is a `switch_expression_arm` — both are the per-arm decision, matching Ruby's `when`.
           || kindIs( t, "foreach_statement" )   || kindIs( t, "switch_section" )
           || kindIs( t, "switch_expression_arm" )
           // Swift `guard cond else { exit }` — a decision point every cyclomatic tool counts, previously
           // missed (kParserVer 44). Also load-bearing for essential complexity: ev's per-construct weights
           // mirror this predicate exactly (ev_ctrl machinery below), so counting the guard-else exit in ev
           // without counting the guard here would break the structural ev <= cx containment.
           || kindIs( t, "guard_statement" );
}

// (cyclomatic is now counted inside the fused cc_walk / complexityOf below — one DFS computes cx AND ccx.)

// ---- cognitive complexity (SonarSource-style, AST-approximate across our 7 grammars) ----
// Differs from cyclomatic in the two ways that matter: (1) NESTING is
// penalised — a control structure costs 1 + current-nesting, so deep code scores higher; (2) a flat
// switch costs 1 (not 1-per-case), rewarding dispatch tables over deep if/else (the house style).
// else-if chains are flattened (a C-family else-if = +1, not +1+nesting). Boolean runs collapse:
// `a && b && c` = +1, `a && b || c` = +2. Reported as `ccx` (raw fact, never a gate).
// `else` (and Python's `else:`, Ruby's `elsif`) is the whitepaper's hybrid increment: +1 with no nesting
// increment, scored on the else_clause / elif_clause below. Java, C# and Go have no else-clause node, so a plain
// `else {}` there is not scored (an else-if is: its `if` is the alternative). Known approximation: recursion isn't added.
// `lang` is read for the SAME single carve-out isDecisionType documents: Lua's `do … end` is a bare scope
// block, not a loop or a try, so it neither scores nor deepens nesting. Every other language is unchanged.
inline bool cc_isNestingControl( const char* t, Lang lang ) noexcept
{
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    if( langFacts( lang ).controlViaKeywordFacts )
    {
        return false;   // cc_svControlFacts (the keyword channel) says which SystemVerilog nodes open a level
    }
#endif
    return   kindIs( t, "if_statement" )      || kindIs( t, "if_expression" )
           || kindIs( t, "for_statement" )     || kindIs( t, "enhanced_for_statement" )     || kindIs( t, "for_range_loop" )
           || kindIs( t, "for_in_statement" )  || kindIs( t, "for_expression" )
           || kindIs( t, "while_statement" )   || kindIs( t, "while_expression" )
           || ( kindIs( t, "do_statement" ) && lang != Lang::Lua && lang != Lang::Swift ) || kindIs( t, "loop_expression" )
           || ( lang == Lang::Kotlin && kindIs( t, "do_while_statement" ) )   // Kotlin's own do/while spelling (lang test first, see isDecisionType)
           // CX-PARITY: Go's three switch heads and Python's `match` are switch containers like every other
           // language's (flat +1, one nesting level); Swift scores its catch_block, not the `do` (isDecisionType).
           || kindIs( t, "expression_switch_statement" ) || kindIs( t, "type_switch_statement" )
           || kindIs( t, "select_statement" )
           // `match_statement` exists only in the Python and GDScript grammars, so it needs no `lang` test.
           || kindIs( t, "match_statement" )
           // Lua `repeat … until c` opens a nested body and scores, exactly like `while`. Lua's
           // `elseif_statement` is deliberately absent for the C-family else-if reason: flat +1, no deeper
           // nesting — and because it is a SIBLING here, cc_walk's else-if detector cannot flatten it, so
           // admitting it would charge 1+nesting for what is one arm of one chain.
           || kindIs( t, "repeat_statement" )
           || kindIs( t, "switch_statement" )  || kindIs( t, "switch_expression" )
           || kindIs( t, "match_expression" )
           || kindIs( t, "catch_clause" )      || kindIs( t, "except_clause" )
           || kindIs( t, "conditional_expression" ) || kindIs( t, "ternary_expression" )
           // Kotlin: `when_expression` is the switch-equivalent CONTAINER (flat +1, arms score via
           // isDecisionType's when_entry) — mirrors switch_statement/case_match above. `catch_block` is
           // this grammar's own spelling of a catch handler (own nested body, scores like catch_clause) —
           // but it is ALSO a real node-type spelling in the vendored Swift/Elixir grammars (a PRE-EXISTING,
           // disclosed gap there, out of scope for the Kotlin port — see isDecisionType's matching comment),
           // so `lang` scopes it to Kotlin and (since CX-PARITY) Swift; the Swift grammar has no when_expression.
           || ( ( lang == Lang::Kotlin || lang == Lang::Swift ) && ( kindIs( t, "when_expression" ) || kindIs( t, "catch_block" ) ) )
           // GDScript: `match_statement` is the switch-equivalent CONTAINER (flat +1; the arms score
           // through isDecisionType's pattern_section) — mirrors switch_statement/when_expression. It is
           // matched with Python's by the un-guarded `match_statement` test above (only those two grammars have it).
           // Ruby (tree-sitter-ruby): the block control forms each open a nested body, so they raise nesting
           // AND score. `case`/`case_match` is the switch-equivalent container (flat +1, arms score via
           // isDecisionType — mirrors switch_statement). The trailing MODIFIER forms (`x if a`) have no nested
           // body and are deliberately absent here — they count as decisions only, matching the C-family model.
           || kindIs( t, "if" )                || kindIs( t, "unless" )
           || kindIs( t, "while" )             || kindIs( t, "until" )
           || kindIs( t, "for" )               || kindIs( t, "case" )
           || kindIs( t, "case_match" )        || kindIs( t, "rescue" )
           || kindIs( t, "conditional" )
           || kindIs( t, "foreach_statement" );   // C# `foreach (var x in xs)` — a distinct loop node
           // NOTE: Ruby `elsif` is intentionally NOT here — like a C-family else-if / Python elif_clause it is a
           // flat +1 that does not deepen nesting; it is handled in the elif_clause/else_clause branch of cc_walk.
}
inline bool cc_isNestingOnly( const char* t ) noexcept   // raises nesting, scores nothing (lambdas/closures)
{
    return    kindIs( t, "lambda_expression" ) || kindIs( t, "lambda" )
           || kindIs( t, "closure_expression" );
}
// #965 (@rdxrahul12): a Ruby block / do_block raises nesting and scores nothing, as a lambda does, except the body block of an
// arrow lambda `->(x) { }`: the lambda already counted that level, and counting both double-counts it. ts_node_parent re-walks
// from the root, so the parent is read only for a Ruby block.
inline bool cc_isRubyBlockScope( TSNode n, const char* t, Lang lang ) noexcept
{
    if( lang != Lang::Ruby || !( kindIs( t, "block" ) || kindIs( t, "do_block" ) ) )
    {
        return false;
    }
    const TSNode parent = ts_node_parent( n );
    return ts_node_is_null( parent ) || !kindIs( ts_node_type( parent ), "lambda" );
}

// A node's source text, or "" when the node is null or its byte range does not lie inside `src`. The
// null+range guard is the same three lines every extraction helper in this file would otherwise repeat (it
// is what --quality-delta flagged as a clone when the Rust helpers open-coded it, and again when the
// preprocessor include readers did), so it lives once, here — hoisted above the first consumer rather
// than sitting halfway down the file where three helpers ahead of it could not reach it.
//
// A FIELD read is the common case: nodeFieldText( n, NodeField::Operator, src ) is the whole of what most
// callers want, and infra/fieldid.h is what keeps the field's id out of the per-node path (see it for why).
inline std::string_view nodeTextOf( TSNode node, std::string_view src ) noexcept
{
    if( ts_node_is_null( node ) )
    {
        return {};
    }
    const std::uint32_t a = ts_node_start_byte( node ), b = ts_node_end_byte( node );
    return ( a <= b && b <= src.size() ) ? src.substr( a, b - a ) : std::string_view{};
}

inline std::string_view nodeFieldText( TSNode node, NodeField field, std::string_view src ) noexcept
{
    return nodeTextOf( fieldChild( node, field ), src );
}

// First DIRECT child of `n` whose node type is `type`, or a null node when none exists — the one
// child-scan shape every ingest_*.h section reuses (the using-declaration keyword guard and the
// phantom-`::` probe in ingest_names.h, the Kotlin scope walker, the Kotlin import_header reader in
// ingest_relations.h), so they cannot drift into near-clones of each other. Lives here, beside
// nodeTextOf, because this header is included before every section that needs it. O(children): lane W3
// kept this indexed because "the width comes from the grammar", and `using /*…*/ namespace ns::inner;`
// refuted that at 12.9x its control (test/childwalkscalecheck.sh, arm B22) — the comments are the
// using_declaration's own children, like every extra (src/infra/tschildren.h).
inline TSNode firstChildOfType( TSNode n, const char* type ) noexcept
{
    return firstChildOfKind( n, /*namedOnly=*/false, { type } );
}

// The written spelling of a node's `operator:` field, or "" when it has none / the span is out of range.
// ONE derivation, shared by the two consumers below — cc_boolOp (cognitive: does this operator CONTINUE
// a boolean run?) and cc_isBooleanJoin (cyclomatic: does it count as a decision at all?). They ask
// different questions of the same string, and before the PHP/Lua port they answered them from two
// hand-copied spans — a duplication --quality-delta scored the moment the second one grew a case.
std::string_view clojureJoinHead( TSNode list, std::string_view src ) noexcept;   // ingest_clojure.h (later in this TU)

inline std::string_view cc_operatorText( TSNode n, std::string_view src ) noexcept
{
    const std::string_view viaOperator = nodeFieldText( n, NodeField::Operator, src );
    if( !viaOperator.empty() )
    {
        return viaOperator;
    }
    // tree-sitter-gdscript names the field `op`, not `operator` — its binary_operator carries
    // left/op/right. Every language that resolves through `operator` above is untouched by this
    // fallback (it only runs when that field is absent), so the widening cannot move an existing
    // score; without it GDScript's `and`/`or`/`&&`/`||` joins read as empty and never count.
    const std::string_view viaOp = nodeFieldText( n, NodeField::Op, src );
    if( !viaOp.empty() || ts_node_is_null( n ) )
    {
        return viaOp;
    }
    // CX-PARITY: three join nodes carry their operator as a bare anonymous token with no field at all — Kotlin's
    // conjunction/disjunction (Swift's carry `op`, read above) and elvis, Swift's nil-coalescing. The node kind IS
    // the operator there, so it is spelled from the kind; every kind here exists in no other vendored grammar.
    const char* const t = ts_node_type( n );
    if( kindIs( t, "conjunction_expression" ) )    { return "&&"; }
    if( kindIs( t, "disjunction_expression" ) )    { return "||"; }
    if( kindIs( t, "elvis_expression" ) )          { return "?:"; }
    if( kindIs( t, "nil_coalescing_expression" ) ) { return "??"; }
    if( kindIs( t, "list_lit" ) )                  { return clojureJoinHead( n, src ); }   // Clojure (and …)/(or …)
    return {};
}

// the short-circuit spelling of a node, or "" if it isn't one: &&/|| for C-family, and/or for Python/Ruby/Lua/…,
// and the null-coalescing ?? (Kotlin ?:) — a short-circuit join exactly like ||, so it scores the same way.
inline std::string_view cc_boolOp( TSNode n, std::string_view src ) noexcept
{
    const std::string_view o = cc_operatorText( n, src );
    return ( o == "&&" || o == "||" || o == "and" || o == "or" || o == "??" || o == "?:" ) ? o : std::string_view{};
}

// Myers' &&/|| extension for CYCLOMATIC counting: does this binary operator join two conditions?
// Extracted from cc_walk rather than written inline — the PHP/Lua port needed a second spelling family
// (the WORD operators), and the inline form scored a measured +12 cx / +13 LOC on cc_walk, which is a
// --quality-delta regression on a function already at the top of this file's complexity distribution.
//
// Two spelling families, and the Lang gate is what keeps the second from touching any other grammar:
//   * `&&` / `||` — symbolic joins in the binary-expression nodes visited by cc_walk.
//   * `and`/`or` — Lua, PHP, Elixir, GDScript, Ruby and Zig (#1058: tree-sitter-zig's binary_expression
//     carries them as its operator); `xor` — PHP only. `or` is also two bytes, so the Lang test,
//     not the length test, keeps a grammar's non-boolean spelling from accidentally scoring.
// Python is deliberately absent from both: its `and`/`or` parse to a `boolean_operator` NODE, which
// isDecisionType already names, so counting it here too would double it.
// CX-PARITY added Ruby (`a and b` parses to the same `binary` node as `a && b`) and the null-coalescing joins
// ?? (TS/JS/C#/PHP/Swift) and ?: (Kotlin elvis): each short-circuits exactly as || does.
/// Recognize short-circuit boolean joins, including word operators supported by the given language.
inline bool cc_isBooleanJoin( TSNode n, std::string_view src, Lang lang ) noexcept
{
    const std::string_view o        = cc_operatorText( n, src );
    const bool             wordLang = ( lang == Lang::Lua || lang == Lang::Php || lang == Lang::Elixir
                                       || lang == Lang::GDScript || lang == Lang::Ruby || lang == Lang::Zig );
    return    o == "&&" || o == "||" || o == "??" || o == "?:"
           || ( wordLang && ( o == "and" || o == "or" ) )
           || ( lang == Lang::Php && o == "xor" );
}

// The node kinds a short-circuit join can be in each grammar (cc_isBooleanJoin then reads the operator): the C-family
// binary_expression, Elixir/GDScript binary_operator, Ruby binary, Kotlin/Swift conjunction/disjunction, Kotlin elvis,
// Swift nil-coalescing. Python's boolean_operator is a decision NODE (isDecisionType) and is deliberately absent.
// Only binary_operator needs a `lang` test (Python and Dart spell it too); every other kind here exists in exactly one
// vendored grammar (third_party/deps/*/src/parser.c, 2026-12-04), so it carries none and the shared-file ratchet holds.
inline bool cc_isJoinKind( const char* t, Lang lang ) noexcept
{
    return    kindIs( t, "binary_expression" )
           || ( ( lang == Lang::Elixir || lang == Lang::GDScript ) && kindIs( t, "binary_operator" ) )
           || kindIs( t, "binary" )                 || kindIs( t, "elvis_expression" )
           || kindIs( t, "conjunction_expression" ) || kindIs( t, "disjunction_expression" )
           || kindIs( t, "nil_coalescing_expression" );
}

// ── O(children) child collection for whole-subtree walks ─────────────────────────────────────────────
// ChildCursor / collectChildren MOVED to src/infra/tschildren.h (audit P1-0, 2026-09-10). They were
// defined here, inside this TU's unnamed namespace, which put them out of reach of the whole-subtree
// walks compiled outside ingest.cpp — src/preprocdead.h kept the indexed O(C²) form for exactly that
// reason and cost 56.67% of a cold llvm run. Unqualified lookup from this unnamed namespace still
// finds rw::collectChildren, so every call site below is unchanged; the rule they enforce, and why a
// bounded-shape scan keeps the indexed form, are stated in full on the new header.

// bounded-depth search for a structured_binding_declarator anywhere under `n` — the vendored tree-sitter-cpp
// grammar nests it TWO levels below the `declaration` node (declaration -> init_declarator ->
// structured_binding_declarator for `auto [a,b] = …`; verified against the vendored grammar via a parse-tree
// dump, not assumed), so a same-level-only child scan misses it. The DEPTH is grammar-bounded and still
// capped here; the WIDTH is not, and an earlier revision of this comment claimed it was. A `declaration`'s
// child list carries every comment between its type and its declarator as a direct child — extras are
// spliced into the array, not balanced by a repeat node (src/infra/tschildren.h) — so the indexed scan this
// used to be was O(C²) and measured 797 of the 2 956 child-iterator samples on a 16 000-comment declaration
// (test/childwalkscalecheck.sh, arm B7). Each frame owns its cursor: the loop body recurses.
inline bool cc_declHasStructuredBinding( TSNode n, int depth )
{
    return anyChildBelow( n, depth, false, []( TSNode child ) { return kindIs( ts_node_type( child ), "structured_binding_declarator" ); } );
}

// Phase 1 (local-variable-indexing, docs/LOCALS_INDEXING.md): is `n` a LOCAL-VARIABLE declaration
// statement that cc_walk's own fused DFS should count? `declaration` node whose PARENT is the enclosing
// `compound_statement` (a direct block-statement local) — one rule that, WITHOUT any per-shape special
// case, naturally excludes an if-init (`if(int x=f())`)/switch-condition/for-init declarator (parent is
// the control-structure node, not compound_statement) and a catch-clause exception declarator (parent is
// catch_clause; also a different node KIND — parameter_declaration, not declaration — in the vendored
// grammar). A structured-binding declarator (`auto [a,b] = …`) is excluded explicitly: it IS a direct
// compound_statement child but introduces an unknown-count of names from one node, so counting it as "1"
// would silently mis-state what the count means — the floor semantics (locals_floor=, model.h) already
// cover honest undercounting elsewhere; this is a DIFFERENT axis (miscounting), kept out on purpose.
// C/C++ ONLY (LangFacts::localsCounted) — the caller gates on lang before ever reaching here.
inline bool cc_isCountableLocalDecl( TSNode n, const char* t ) noexcept
{
    if( !kindIs( t, "declaration" ) )
    {
        return false;
    }
    const TSNode parent = parentOf( n );
    if( ts_node_is_null( parent ) || !kindIs( ts_node_type( parent ), "compound_statement" ) )
    {
        return false;
    }
    return !cc_declHasStructuredBinding( n, 4 );
}

// shared by cc_countLocalDeclarators (below) and ln_declaratorIdentifiers (Phase 2, further down): is child
// `ci` of `declNode` one comma-separated declarator SLOT? The vendored grammar gives every comma-separated
// declarator its own `declarator`-FIELDED direct child of the `declaration` node (`int a=1,b=2;` has TWO) —
// pulled out to ONE predicate so the two counting/walking loops that need it never drift on the field name.
// Takes the child's FIELD NAME, not its index: `ts_node_field_name_for_child( declNode, ci )` restarts
// tree-sitter's child iterator at the first child on every call, so both loops below were O(C²) in a
// declaration's child count — a width a comment run sets, not the grammar (arm B7). Off a cursor,
// `ts_tree_cursor_current_field_name` answers the identical question in O(1): NULL for an extra, else the
// non-inherited field at the child's structural index, else the name inherited through the invisible nodes
// above it (third_party/deps/tree_sitter/lib/src/tree_cursor.c:657 vs node.c:689).
inline bool cc_isDeclaratorFieldName( const char* fieldName ) noexcept
{
    return fieldName != nullptr && kindIs( fieldName, "declarator" );
}

// …and the ONE walk over those slots, for the same reason the predicate is shared: cc_countLocalDeclarators
// and ln_declaratorIdentifiers ask the identical question of the identical child list and must never drift.
template< class Fn >
inline void forEachDeclaratorSlot( TSNode declNode, const Fn& fn )
{
    ChildCursor cursor( declNode );
    forEachChild( declNode, cursor.cur, [ & ]( TSNode c ) { if( cc_isDeclaratorFieldName( ts_tree_cursor_current_field_name( &cursor.cur ) ) ) { fn( c ); } return true; } );
}

// L3 fix (2026-08-08 audit): a `declaration` node already proven countable by cc_isCountableLocalDecl can
// still introduce MORE THAN ONE local — `int a=1,b=2,…,j=10;` is ONE `declaration` node holding TEN
// comma-separated declarators, and counting the STATEMENT ("1") instead of each DECLARATOR undercounts on
// exactly the axis cc_isCountableLocalDecl's own structured-binding exclusion exists to avoid (a `locals=`
// that doesn't mean "how many names were declared"). Counts cc_isDeclaratorField direct children — no
// recursion: a declarator's own nested pointer/reference/array wrapper is still one name, one
// comma-separated slot, one `declarator` field. A declaration with ZERO declarator-fielded children (a
// type-only statement, e.g. a local `struct Foo;` forward declaration) now correctly counts as zero rather
// than the previous "1" — a declaration that names no local was never meant to be a local, and the old
// per-statement count silently over-counted that shape too.
inline std::uint32_t cc_countLocalDeclarators( TSNode n )
{
    std::uint32_t count = 0;
    forEachDeclaratorSlot( n, [ &count ]( TSNode ) { ++count; } );
    return count;
}

// QD-TANGLE BLOCK FACTS (tangleBlocks_* below): the index of no top-level block — before the first one, or a slot no top-level
// statement declared.
inline constexpr std::uint32_t kNoTangleBlock = 0xFFFFFFFFu;

// Every accumulator the fused walk fills, in ONE bundle. It used to be six by-reference out-parameters
// threaded through cc_walk's signature; the ppalt disclosure and the nesting-depth profile together
// would have made that ten, which is the
// parameter-count smell --metrics itself reports. One struct, passed by reference, is the same code with a
// name — and the walk's own hot loop touches it exactly as before.
struct CcAccum
{
    std::uint32_t cog     = 0;   // cognitive complexity (nesting-weighted)
    std::uint32_t cyclo   = 0;   // cyclomatic decision count (cx = 1 + this)
    std::uint32_t maxNest = 0;   // deepest control nesting reached  → Symbol::maxNest
    std::uint32_t locals  = 0;   // Phase 1 local-declaration floor  → Symbol::locals
    std::uint32_t ppAlt   = 0;   // preproc alternative branches      → Symbol::ppAlt   (see model.h)
    std::uint32_t humps   = 0;   // regions reaching quality::kNestBar → Symbol::humps   (see model.h)
    std::uint32_t deepLoc = 0;   // lines inside those regions        → Symbol::deepLoc  (a FLOOR)
    std::uint32_t deepEnd = 0;   // 1-based end row of the last counted hump — the anti-double-count clamp
    // QD-TANGLE steering locals (model.h Symbol::steer) — the walk's one new fact, filled only when `steerOn` (a function over 50
    // lines in a language with a tanglelang.h steerDecl). `stmt` is the statement ordinal in document order (the DFS pops left to right), the clock the
    // 10-statement distance is measured on; `slots` are the candidate locals seen so far, searched newest first (a shadowing
    // redeclaration wins). `detail` is null in ingest; tangleDetailOf (--quality-delta time, one function) points it at the names.
    bool                   tangleOn     = false;   // a body over 50 lines: the flat-dispatch tagging below runs, on the kinds the language's tanglelang.h row lists
    bool                   steerOn      = false;   // ... and in a language whose row has a steerDecl: the steering locals too
    SteerDecl              steerDecl    = SteerDecl::None;   // that row's shape, for the condition read
    bool                   steerDart    = false;   // ... and that row is Dart's: its target and condition shapes are read for no other language (#873)
    bool                   anyRewritten = false;   // some slot was written after its declaration: until then no condition can steer
    std::uint32_t          stmt         = 0;
    std::uint32_t          steered      = 0;       // distinct slots that steered a branch → Symbol::steer (saturated by the caller)
    struct SteerSlot
    {
        std::string_view name;
        std::uint32_t    lastWrite    = 0;   // statement ordinal of the latest write so far (the declaration counts as one)
        std::uint32_t    lastWriteRow = 0;   // 1-based line of that write (detail only)
        std::uint32_t    scopeEnd     = UINT32_MAX;   // end byte of the block that declares it (steer_scopeEndOf): no read or write past it
        std::uint32_t    scopeStart   = 0;            // first byte it is visible from: a Swift guard's name, after its else body
        bool             prim         = false;
        bool             rewritten    = false;
        bool             steered      = false;
        // QD-TANGLE BLOCK FACTS: the top-level block that declared it (kNoTangleBlock: no top-level statement did), the first block
        // that writes it after its declaration, and 1 + the last block that reads it (0: none) — a CROSS LOCAL when that read is
        // later than that write
        std::uint32_t    topBlock      = kNoTangleBlock;
        std::uint32_t    firstWrite    = kNoTangleBlock;
        std::uint32_t    lastReadPlus1 = 0;
    };
    std::vector<SteerSlot> slots;
    TangleDetailFacts*     detail       = nullptr;
    std::uint32_t          deepDispatch = 0;       // the part of deepLoc inside short arms of a flat dispatch (dispatch_* below)
    std::uint32_t          nestOutArm   = 0;       // deepest control nesting reached OUTSIDE those arms (the tangle's nest; census 11-19: parseArgs)
    // QD-TANGLE BLOCK FACTS (tangleBlocks_* below): the body's top-level blocks in document order, each with the nesting it reaches
    // (all of it, and outside short dispatch arms), its deep lines and their dispatch-arm share — the body's own facts, per block.
    // Empty unless the walk counts steering locals (steerOn) and the def has a block body: then the cap is not measured.
    struct TangleBlock
    {
        std::uint32_t startByte = 0, startRow = 0, endRow = 0;   // rows 1-based
        std::uint32_t nest = 0, nestOut = 0, deep = 0, deepDispatch = 0;
        std::uint32_t deepEnd = 0;   // the last row this block's deep counted (its own clamp: a row two blocks share counts in both)
    };
    std::vector<TangleBlock> blocks;
    std::uint32_t            blockAt   = kNoTangleBlock;   // the block the walk is in (the last one whose start it has passed)
    std::uint32_t            blockNext = 0;
    bool                     declTop   = false;            // the node being noted starts a top-level block: a declaration there is top-level
    std::uint64_t            topNames  = 0;                // a 64-bit filter over the top-level slots' names (crossName_bit): a read whose bit is clear is no top-level local
    // Clojure `case` test forms as sorted (start, end) byte spans, recorded once when the walk reaches the case list (cc_keywordFacts):
    // each test is then one binary search, not a rescan of the case's children per child. Empty in every other language.
    std::vector<std::pair<std::uint32_t, std::uint32_t>> inertSpans;
};

// QD-TANGLE FLAT DISPATCH (the false-positive class STAGE0 2.4 named: parseArgs, an `if( a == "--flag" )` chain; envoy's 40-case
// switch). A switch with kDispatchMinArms or more case arms, or an if / else-if chain with that many arms, whose arm is at most
// kDispatchArmMaxRows lines: each arm reads alone, like a row of a table, so the depth it reaches is the arm's own business. The
// walk tags every frame with where it sits in such a construct; a deep region that first crosses the bar inside a short arm is
// billed to deepLoc as always (the published metric is unchanged) AND to deepDispatch, which the tangle score leaves out.
enum class ChainState : std::uint8_t
{
    None,         // not inside a dispatch construct
    Structure,    // the construct's own frame: a condition, an else clause, the link between arms
    Arm,          // inside one short arm — a deep region here is exempt from the tangle score
    SwitchBody,   // a switch's body: its children are the case arms
};
inline constexpr std::uint32_t kDispatchMinArms    = 4;
inline constexpr std::uint32_t kDispatchArmMaxRows = 40;

inline std::uint32_t dispatch_rows( TSNode n ) noexcept
{
    return ts_node_end_point( n ).row - ts_node_start_point( n ).row + 1u;
}
inline ChainState dispatch_armState( TSNode arm ) noexcept
{
    return dispatch_rows( arm ) <= kDispatchArmMaxRows ? ChainState::Arm : ChainState::None;
}
// Is `c`, a child of an if, an arm the if holds as its own clause: an else-if clause, or an else clause with a `body` field (Python)?
// A C-family else clause has no such field: it wraps the linked if, or the final else.
inline bool dispatch_isOwnClause( const TangleLang& tl, TSNode c ) noexcept
{
    const std::string_view t( ts_node_type( c ) );
    return tangleKindIn( tl.elseIfs, t ) || ( tangleKindIn( tl.elses, t ) && !ts_node_is_null( fieldChild( c, NodeField::Body ) ) );
}
// The if an `alternative` holds: the if itself (Java, C#, Go), or the last named child of the else clause that wraps it (C, C++,
// JS/TS, Rust) — which is the final else's body when the chain ends there.
inline TSNode dispatch_linkedIf( const TangleLang& tl, TSNode alt ) noexcept
{
    const bool wrapped = tangleKindIn( tl.elses, std::string_view( ts_node_type( alt ) ) ) && ts_node_named_child_count( alt ) > 0;
    return wrapped ? ts_node_named_child( alt, ts_node_named_child_count( alt ) - 1u ) : alt;
}

// The arms of the if / else-if chain that starts at `n`: a grammar with clause children (Python) counts them, every other grammar
// follows the alternative links (an else clause wrapper in C, C++, JS/TS and Rust; the bare statement in Java, C# and Go).
inline std::uint32_t dispatch_ifChainArms( const TangleLang& tl, TSNode n )
{
    std::uint32_t arms = 1;
    bool          clauses = false;   // Python: the elif / else clauses are the if's own children, not a chain of ifs
    {
        ChildCursor cursor( n );
        forEachChild( n, cursor.cur, [ & ]( TSNode c )
        {
            if( dispatch_isOwnClause( tl, c ) )
            {
                ++arms;
                clauses = true;
            }
            return true;
        } );
    }
    for( TSNode cur = n; !clauses && arms < 1000u; )
    {
        const TSNode alt = fieldChild( cur, NodeField::Alternative );
        if( ts_node_is_null( alt ) )
        {
            break;
        }
        const TSNode next = dispatch_linkedIf( tl, alt );
        ++arms;
        if( tl.kindOf( ts_node_type( next ) ) != TangleKind::If )
        {
            break;   // the final else
        }
        cur = next;
    }
    return arms;
}

// Is `c` a case arm of its switch? Named nodes only: Ruby's kinds are bare words, and inside a `case` node the keyword token is
// also typed `case`, inside a `when` node `when` — an anonymous token is never an arm or a construct.
inline bool dispatch_isArm( const TangleLang& tl, TSNode c ) noexcept
{
    return ts_node_is_named( c ) && tl.kindOf( ts_node_type( c ) ) == TangleKind::CaseArm;
}
inline std::uint32_t dispatch_switchArms( const TangleLang& tl, TSNode n )
{
    const TSNode  body = fieldChild( n, NodeField::Body );
    const TSNode  box  = ts_node_is_null( body ) ? n : body;
    std::uint32_t arms = 0;
    ChildCursor   cursor( box );
    forEachChild( box, cursor.cur, [ & ]( TSNode c ) { arms += dispatch_isArm( tl, c ) ? 1u : 0u; return true; } );
    return arms;
}

// True when the control `n`, popped in state `st`, opens a dispatch (state None, enough arms) or continues one (an else-if link a
// grammar walks as its own frame, state Structure). `on`: the walk scores tangle (tangleOn); every other walk opens nothing.
inline bool dispatch_opensOrLinks( const TangleLang& tl, bool on, TSNode n, const char* t, ChainState st, bool elseIf )
{
    if( !on || st == ChainState::Arm || st == ChainState::SwitchBody )
    {
        return false;
    }
    const TangleKind kind = tl.kindOf( t );
    if( st == ChainState::Structure )
    {
        return kind == TangleKind::If;
    }
    if( kind == TangleKind::If )
    {
        return !elseIf && dispatch_ifChainArms( tl, n ) >= kDispatchMinArms;
    }
    return kind == TangleKind::Switch && dispatch_switchArms( tl, n ) >= kDispatchMinArms;
}

// The state a child of `parent` is pushed with when `parent` opened or continues a dispatch (dispatch_opensOrLinks): its
// consequence and its final else block are arms; a switch's arms are its own children (a row with armsAreOwnChildren) or sit in
// its body (the child that is the body is SwitchBody); the rest (a condition, the subject, a keyword) is the construct's structure.
inline ChainState dispatch_linkState( const TangleLang& tl, TSNode parent, TangleKind kind, TSNode child )
{
    if( ts_node_eq( child, fieldChild( parent, tl.armField ) )
        || ( kind == TangleKind::Block && ts_node_eq( child, fieldChild( parent, NodeField::Alternative ) ) ) )
    {
        return dispatch_armState( child );
    }
    if( tl.kindOf( ts_node_type( parent ) ) != TangleKind::Switch )
    {
        return ChainState::Structure;
    }
    if( tl.armsAreOwnChildren )
    {
        return kind == TangleKind::CaseArm ? dispatch_armState( child ) : ChainState::Structure;   // the subject, the keyword, an else arm
    }
    return ts_node_eq( child, fieldChild( parent, NodeField::Body ) ) ? ChainState::SwitchBody : ChainState::Structure;
}

// The state a child of `parent` is pushed with. `link`: `parent` opened or continues a dispatch (dispatch_linkState above).
// Inside one, a switch body's arms and an else / elif clause's body are arms, and an arm's children stay in it. Outside a
// dispatch (every walk that does not score tangle) it is None.
inline ChainState dispatch_childState( const TangleLang& tl, TSNode parent, ChainState parentState, bool link, TSNode child )
{
    if( !link && parentState == ChainState::None )
    {
        return ChainState::None;
    }
    const TangleKind kind = ts_node_is_named( child ) ? tl.kindOf( ts_node_type( child ) ) : TangleKind::Other;   // a keyword token is no kind
    if( link )
    {
        return dispatch_linkState( tl, parent, kind, child );
    }
    switch( parentState )
    {
        case ChainState::SwitchBody: return kind == TangleKind::CaseArm ? dispatch_armState( child ) : ChainState::Structure;
        case ChainState::Structure:  return kind == TangleKind::Block ? dispatch_armState( child ) : ChainState::Structure;   // an else / elif clause's body
        case ChainState::Arm:        return ChainState::Arm;
        case ChainState::None:       return ChainState::None;
    }
    return ChainState::None;
}


// An ALTERNATIVE-introducing preprocessor node: `#else` / `#elif` / `#elifdef` inside the def mean the
// body carries code that never coexists at compile time, so every summed structural metric (cx/ccx/nest/
// loc/locals) over-counts vs any single build (bullet's btMatrix3x3.h::getRotation: both arms of a
// BT_USE_SSE guard, ~2x). ripwire never guesses which arm a build takes — it COUNTS the alternatives and
// the row discloses them (ppalt=, serialize.h). A bare `#if…#endif` with no `#else` introduces no
// mutually-exclusive alternative and deliberately does not count. Prefix match so grammar-internal
// variants (the `_in_field_declaration_list` family) ride along; both prefixes are 12 bytes. C, C++ and
// C# spell these node types identically (verified by real parses — test/ppaltcheck.sh's own fixtures);
// ObjC/CUDA/Metal share the C/C++ preproc node family (kPreprocConditionalNodes below). Grammars without
// a preprocessor simply never match — no per-language gate needed.
inline bool cc_isPreprocAlternative( const char* t ) noexcept
{
    return std::strncmp( t, "preproc_else", 12 ) == 0 || std::strncmp( t, "preproc_elif", 12 ) == 0;
}


// QD-TANGLE BLOCK FACTS: a deep region's rows, billed to the block it starts in and clamped against that block's own last counted
// row (not the function-wide deepEnd: a row two top-level statements share is in both blocks' loc, so both bill it).
inline void tangleBlocks_billDeep( CcAccum& acc, std::uint32_t startRow, std::uint32_t endRow, bool inDispatchArm ) noexcept
{
    if( acc.blockAt == kNoTangleBlock )
    {
        return;
    }
    CcAccum::TangleBlock& b    = acc.blocks[ acc.blockAt ];
    const std::uint32_t   from = startRow > b.deepEnd ? startRow : b.deepEnd + 1u;
    if( endRow >= from )
    {
        b.deep += endRow - from + 1u;
        b.deepDispatch += inDispatchArm ? endRow - from + 1u : 0u;
    }
    b.deepEnd = std::max( b.deepEnd, endRow );
}

// A hump is a control-nesting region whose depth FIRST reaches quality::kNestBar. Counting it at the
// crossing is what makes the count exact: a deeper region inside an already-deep one has an ancestor chain
// that is already at or over the bar, so it cannot cross again and cannot be counted twice.
//
// `deepLoc` bills the crossing node's whole line span, control header included — the `if(` line is part of
// what a reader must hold in their head. Sibling humps are reached in document order (the DFS pushes
// children in reverse, so pops run left to right), so a hump starting on the line the previous one ended is
// clamped to start after it. The clamp can only ever SUBTRACT: if the order assumption is ever violated the
// result is an under-count, never an over-count, which is exactly why deepLoc is published as a floor.
inline void cc_noteHump( TSNode n, std::uint32_t fromNesting, std::uint32_t toNesting, CcAccum& acc, bool inDispatchArm = false ) noexcept
{
    if( fromNesting >= quality::kNestBar || toNesting < quality::kNestBar )
    {
        return;   // already deep (counted at an ancestor), or still shallow
    }
    ++acc.humps;
    const std::uint32_t startRow = ts_node_start_point( n ).row + 1u;   // tree-sitter rows are 0-based
    const std::uint32_t endRow   = ts_node_end_point( n ).row + 1u;
    const std::uint32_t from     = ( startRow > acc.deepEnd ) ? startRow : acc.deepEnd + 1u;
    if( endRow >= from )
    {
        acc.deepLoc += endRow - from + 1u;
        acc.deepDispatch += inDispatchArm ? endRow - from + 1u : 0u;   // QD-TANGLE: a short dispatch arm's own depth (ChainState)
    }
    tangleBlocks_billDeep( acc, startRow, endRow, inDispatchArm );   // QD-TANGLE BLOCK FACTS: the same lines, billed to the block the region starts in
    if( endRow > acc.deepEnd )
    {
        acc.deepEnd = endRow;
    }
    if( acc.detail != nullptr && endRow >= from && !inDispatchArm )
    {
        acc.detail->humps.push_back( { from, endRow } );   // the span deepLoc billed — the region a tangle row's fix= names
    }
}

// A construct that deepens nesting from `nesting` to `childNest`: the deepest nesting (Q4), the deepest outside a short dispatch arm
// (QD-TANGLE: an arm's own nesting is the arm's business, like its deep lines), and the hump profile (did THIS construct cross the bar?).
inline void cc_noteDepth( TSNode n, std::uint32_t nesting, std::uint32_t childNest, CcAccum& acc, ChainState chain ) noexcept
{
    const bool inArm = chain == ChainState::Arm;
    acc.maxNest      = std::max( acc.maxNest, childNest );
    acc.nestOutArm   = inArm ? acc.nestOutArm : std::max( acc.nestOutArm, childNest );
    if( acc.blockAt != kNoTangleBlock )   // QD-TANGLE BLOCK FACTS: the block's own nesting, by the same two readings
    {
        CcAccum::TangleBlock& b = acc.blocks[ acc.blockAt ];
        b.nest    = std::max( b.nest, childNest );
        b.nestOut = inArm ? b.nestOut : std::max( b.nestOut, childNest );
    }
    cc_noteHump( n, nesting, childNest, acc, inArm );
}

// ═══ QD-TANGLE steering locals (STAGE0 2.1; model.h Symbol::steer) ═══════════════════════════════════════════════════
//
// A STEERING LOCAL is a local of a primitive written type that is written again after its declaration and read in a branch
// condition 10 or more statements after its last preceding write: the flag or counter set in one step that steers a branch in
// another. A flag set and tested in the same step does not count, and neither does a loop's own induction variable (a
// declaration in a for head, like a const one, is no candidate: only a name that hides an outer one while in scope). Three
// facts per node, read in the fused walk's document order: is it a STATEMENT (the distance clock), a DECLARATION of a local
// (a new slot, live until its block closes), or a WRITE to a slot; and at every branch, the identifiers its condition reads.
// Per-language shapes, verified against the vendored grammars by test/tanglecheck.sh's fixtures; a shape this table does not
// know is no slot (fewer steering locals, never a wrong one).
inline constexpr std::uint32_t kSteerStmts = 10;   // the distance, in statements, that makes a read "far" from its write

inline bool steer_isStatementKind( const char* t ) noexcept   // a `_statement` kind that is no C-family block
{
    return std::string_view( t ).ends_with( "_statement" ) && std::string_view( t ) != "_statement" && !kindIs( t, "compound_statement" );
}

inline bool steer_isStatement( const char* t ) noexcept
{
    if( std::string_view( t ).ends_with( "_statement" ) )
    {
        return steer_isStatementKind( t );   // a C-family block is a container, not a step
    }
    return kindIs( t, "declaration" ) || kindIs( t, "lexical_declaration" ) || kindIs( t, "variable_declaration" )
        || kindIs( t, "local_variable_declaration" ) || kindIs( t, "short_var_declaration" ) || kindIs( t, "let_declaration" );
}

// A written type that names a primitive: the grammar's own primitive node, or a typedef spelling of one (size_t, uint32_t, u32 …
// arrive as type_identifier in some grammars and as std::size_t qualified in C++).
inline bool steer_isPrimitiveType( TSNode type, std::string_view src ) noexcept
{
    if( ts_node_is_null( type ) )
    {
        return false;
    }
    const char* t = ts_node_type( type );
    if( kindIs( t, "primitive_type" ) || kindIs( t, "sized_type_specifier" ) || kindIs( t, "integral_type" ) || kindIs( t, "floating_point_type" )
        || kindIs( t, "boolean_type" ) )
    {
        return true;
    }
    std::string_view text = nodeTextOf( type, src );
    if( kindIs( t, "type_annotation" ) )   // TS `: number` — the annotation wraps the type
    {
        const TSNode inner = ts_node_named_child( type, 0 );
        text = nodeTextOf( inner, src );
    }
    if( text.starts_with( "std::" ) )
    {
        text.remove_prefix( 5 );
    }
    static constexpr std::string_view kNames[] = {
        "size_t", "ssize_t", "ptrdiff_t", "intptr_t", "uintptr_t", "int8_t", "int16_t", "int32_t", "int64_t", "uint8_t", "uint16_t",
        "uint32_t", "uint64_t", "u8", "u16", "u32", "u64", "i8", "i16", "i32", "i64", "u_int", "u_char", "u_short", "u_long",
        "int", "uint", "bool", "char", "long", "short", "float", "double", "number", "boolean", "string", "usize", "isize", "byte",
        "rune", "int8", "int16", "int32", "int64", "uint8", "uint16", "uint32", "uint64", "float32", "float64", "sbyte", "ushort",
        "ulong", "decimal", "str",
    };
    return std::find( std::begin( kNames ), std::end( kNames ), text ) != std::end( kNames );
}

// QD-TANGLE BLOCK FACTS — a top-level local's filter bit (CcAccum::topNames): a read whose name maps to a clear bit names no
// top-level local, and skips the slot search. Two bytes and the length are enough to spread the few names a body declares.
inline std::uint64_t crossName_bit( std::string_view name ) noexcept
{
    if( name.empty() )
    {
        return 0;
    }
    const std::uint32_t h = std::uint32_t( std::uint8_t( name.front() ) ) * 31u + std::uint32_t( std::uint8_t( name.back() ) ) * 7u + std::uint32_t( name.size() );
    return std::uint64_t( 1 ) << ( h & 63u );
}
// A write to a slot in the block the walk is in: the first such block is the one a later read crosses from.
inline void crossSlot_written( CcAccum& acc, CcAccum::SteerSlot& slot ) noexcept
{
    if( slot.topBlock != kNoTangleBlock && acc.blockAt != kNoTangleBlock )
    {
        slot.firstWrite = std::min( slot.firstWrite, acc.blockAt );
    }
}

// The newest slot named `name` that is visible at byte `at`, its block still open there (census 11-19: genPathOf's `b == a` read the
// `a` of a block that had closed 30 lines earlier, the for-head `a` in scope being no slot).
inline CcAccum::SteerSlot* steer_find( CcAccum& acc, std::string_view name, std::uint32_t at ) noexcept
{
    CcAccum::SteerSlot* newest = nullptr;   // slots are declared in document order: the last match is the innermost
    for( CcAccum::SteerSlot& slot : acc.slots )
    {
        newest = slot.name == name && at < slot.scopeEnd && at >= slot.scopeStart ? &slot : newest;
    }
    return newest;
}

// The end byte of the block a declaration lives in: the nearest enclosing block or for-loop (a for-head name lives in the loop).
// Python scopes by function, so its slots never close. Swift and Kotlin braces hold a `statements` list and no block node: the list is
// the block (a `run { … }` lambda's local closes with it), and a local class or object's member closes with its class_body
// (its row's scopeEnds).
inline std::uint32_t steer_scopeEndOf( TSNode n, Lang lang ) noexcept
{
    const TangleLang& tl = tangleLang( lang );
    if( tl.steerDecl == SteerDecl::Python )
    {
        return UINT32_MAX;
    }
    for( TSNode p = parentOf( n ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const char* pt = ts_node_type( p );
        const bool  isDartForHead = tl.steerDecl == SteerDecl::Dart && kindIs( pt, "for_loop_parts" );   // a child of its for_statement, not a scope (#873)
        if( ( tl.closesScope( pt ) || std::strncmp( pt, "for", 3 ) == 0 ) && !isDartForHead )
        {
            return ts_node_end_byte( p );
        }
    }
    return UINT32_MAX;
}

// A bare name's kinds: `identifier`, or `simple_identifier` in Kotlin and Swift (#873).
inline constexpr std::string_view kSteerNameKinds[] = { "identifier", "simple_identifier" };

inline void steer_declare( CcAccum& acc, TSNode nameNode, bool prim, std::string_view src, std::uint32_t scopeEnd = UINT32_MAX,
                           std::uint32_t scopeStart = 0 )
{
    if( ts_node_is_null( nameNode ) || !std::ranges::contains( kSteerNameKinds, std::string_view( ts_node_type( nameNode ) ) ) )
    {
        return;   // a pattern or a destructuring declarator: no single name, no slot (C/C++ pointer/reference/array wrappers are
                  // unwrapped by steer_cDeclaration)
    }
    CcAccum::SteerSlot slot;
    slot.name         = nodeTextOf( nameNode, src );
    slot.lastWrite    = acc.stmt;
    slot.lastWriteRow = ts_node_start_point( nameNode ).row + 1u;
    slot.prim         = prim;
    slot.scopeEnd     = scopeEnd;
    slot.scopeStart   = scopeStart;
    slot.topBlock     = acc.declTop ? acc.blockAt : kNoTangleBlock;   // QD-TANGLE BLOCK FACTS: declared by a top-level statement
    acc.topNames     |= acc.declTop ? crossName_bit( slot.name ) : 0u;
    acc.slots.push_back( slot );
}

inline void steer_write( CcAccum& acc, TSNode target, std::string_view src )
{
    if( acc.steerDart && !ts_node_is_null( target ) && kindIs( ts_node_type( target ), "assignable_expression" ) && ts_node_named_child_count( target ) == 1u
        && kindIs( ts_node_type( ts_node_named_child( target, 0 ) ), "identifier" ) )
    {
        target = ts_node_named_child( target, 0 );   // Dart wraps every target: `a = …`, `a++` (a member or an index adds a selector)
    }
    if( ts_node_is_null( target ) || !std::ranges::contains( kSteerNameKinds, std::string_view( ts_node_type( target ) ) ) )
    {
        return;   // a member, an element or a dereference: not a local's own write
    }
    if( CcAccum::SteerSlot* slot = steer_find( acc, nodeTextOf( target, src ), ts_node_start_byte( target ) ) )
    {
        slot->rewritten    = true;
        slot->lastWrite    = acc.stmt;
        slot->lastWriteRow = ts_node_start_point( target ).row + 1u;
        acc.anyRewritten   = acc.anyRewritten || slot->prim;
        crossSlot_written( acc, *slot );   // QD-TANGLE BLOCK FACTS
    }
}

// True when `n` is in a for-loop head (an induction variable, never a slot).
inline bool steer_inForHead( TSNode n ) noexcept
{
    const TSNode p = parentOf( n );   // for_statement, for_range_loop, for_in_statement, for_clause
    return !ts_node_is_null( p ) && std::string_view( ts_node_type( p ) ).starts_with( "for" );
}

// TANGLE-RULE: the identifier a C/C++ declarator slot declares — `T& header = raw;`, `int* p = q;`, `int a[ 4 ];` name the one inside
// the wrapper (before, the wrapper reached steer_declare and made no slot: envoy parseHeader's `header` crossed four blocks unseen).
// `wrapped`: a pointer, reference or array local, which is no primitive flag, so steer= is what it was; its slot counts for
// crossLocals and hides an outer local of its name.
struct CDeclaratorName
{
    TSNode name;
    bool   wrapped = false;
};
inline CDeclaratorName steer_cDeclaratorName( TSNode d ) noexcept
{
    CDeclaratorName out{ kindIs( ts_node_type( d ), "init_declarator" ) ? fieldChild( d, NodeField::Declarator ) : d };
    for( int depth = 0; depth < 8 && !ts_node_is_null( out.name ); ++depth )
    {
        const char* t = ts_node_type( out.name );
        if( kindIs( t, "pointer_declarator" ) || kindIs( t, "array_declarator" ) )
        {
            out.name = fieldChild( out.name, NodeField::Declarator );
        }
        else if( kindIs( t, "reference_declarator" ) )
        {
            out.name = ts_node_named_child( out.name, 0 );   // the grammar gives its identifier no field name (ln_extractDeclaratorIdentifiers)
        }
        else
        {
            break;
        }
        out.wrapped = true;
    }
    return out;
}

// The C-family declaration: `[const] TYPE a = 1, b;` — every declarator slot, primitive by the written type. A const one, or one in
// a for head (`shadow`), is no candidate but still a slot: it hides an outer local of the same name for as long as it is in scope.
inline void steer_cDeclaration( CcAccum& acc, TSNode n, Lang lang, std::string_view src, bool shadow )
{
    bool isConst = false;
    {
        ChildCursor cursor( n );
        forEachChild( n, cursor.cur, [ & ]( TSNode c )
        {
            if( kindIs( ts_node_type( c ), "type_qualifier" ) && nodeTextOf( c, src ).starts_with( "const" ) ) { isConst = true; }
            return !isConst;
        } );
    }
    const bool          prim     = !shadow && !isConst && steer_isPrimitiveType( fieldChild( n, NodeField::Type ), src );
    const std::uint32_t scopeEnd = steer_scopeEndOf( n, lang );
    forEachDeclaratorSlot( n, [ & ]( TSNode d )
    {
        const auto [ name, wrapped ] = steer_cDeclaratorName( d );
        steer_declare( acc, name, prim && !wrapped, src, scopeEnd );   // a wrapped local is no primitive flag: it never steers
    } );
}

// One declarator list (JS/TS variable_declarator, Java/C# variable_declarator): the name, and primitive by the declaration's
// written type or, untyped, by its initializer; a `shadow` list (const / final, a for head) only hides outer names (steer_cDeclaration).
inline void steer_declaratorList( CcAccum& acc, TSNode n, Lang lang, bool typePrim, std::string_view src, bool shadow )
{
    const std::uint32_t scopeEnd = steer_scopeEndOf( n, lang );
    ChildCursor cursor( n );
    forEachChild( n, cursor.cur, [ & ]( TSNode c )
    {
        if( !kindIs( ts_node_type( c ), "variable_declarator" ) )
        {
            return true;
        }
        TSNode name = fieldChild( c, NodeField::Name );
        if( ts_node_is_null( name ) )
        {
            name = ts_node_named_child( c, 0 );   // C#: the identifier is the declarator's first named child
        }
        const TSNode value = fieldChild( c, NodeField::Value );
        const bool   prim  = !shadow && ( typePrim || steer_isPrimitiveType( fieldChild( c, NodeField::Type ), src )
                                          || ( !ts_node_is_null( value ) && tangle_isPrimLiteral( ts_node_type( value ) ) ) );
        steer_declare( acc, name, prim, src, scopeEnd );
        return true;
    } );
}

// Python has no declaration: the FIRST binding of a bare name is its declaration (primitive by a literal, a len()/int()/str()/
// float()/bool() call, or an int/str/bool/float annotation); every later one is a write.
inline void steer_pythonAssignment( CcAccum& acc, TSNode n, std::string_view src )
{
    const TSNode left = fieldChild( n, NodeField::Left );
    if( ts_node_is_null( left ) || !kindIs( ts_node_type( left ), "identifier" ) )
    {
        return;
    }
    const std::string_view name = nodeTextOf( left, src );
    if( name == "self" || name == "cls" )
    {
        return;
    }
    if( steer_find( acc, name, ts_node_start_byte( left ) ) != nullptr || kindIs( ts_node_type( n ), "augmented_assignment" ) )
    {
        steer_write( acc, left, src );
        return;
    }
    const TSNode right = fieldChild( n, NodeField::Right );
    bool prim = steer_isPrimitiveType( fieldChild( n, NodeField::Type ), src );
    if( !prim && !ts_node_is_null( right ) )
    {
        const char* rt = ts_node_type( right );
        if( tangle_isPrimLiteral( rt ) )
        {
            prim = true;
        }
        else if( kindIs( rt, "call" ) )
        {
            const std::string_view fn = nodeFieldText( right, NodeField::Function, src );
            prim = fn == "len" || fn == "int" || fn == "str" || fn == "float" || fn == "bool";
        }
    }
    steer_declare( acc, left, prim, src );
}

// Lua: `local a, b = 1, {}` (#873). The names and the values sit in the declaration's own assignment_statement, a variable_list and an
// expression_list; a bare `local a` holds the variable_list directly. Primitive by the matching initializer; a `<const>` or `<close>`
// name (its attribute follows it in the list) only shadows.
inline void steer_luaDeclaration( CcAccum& acc, TSNode n, Lang lang, std::string_view src )
{
    const TSNode assign = firstChildOfType( n, "assignment_statement" );
    const TSNode names  = firstChildOfType( ts_node_is_null( assign ) ? n : assign, "variable_list" );
    const TSNode values = ts_node_is_null( assign ) ? TSNode{} : firstChildOfType( assign, "expression_list" );
    if( ts_node_is_null( names ) )
    {
        return;
    }
    const std::uint32_t scopeEnd = steer_scopeEndOf( n, lang );
    const std::uint32_t kids     = ts_node_named_child_count( names );
    std::uint32_t       valueAt  = 0;
    for( std::uint32_t i = 0; i < kids; ++i )
    {
        const TSNode name = ts_node_named_child( names, i );
        if( !kindIs( ts_node_type( name ), "identifier" ) )
        {
            continue;   // the attribute of the name before it
        }
        const TSNode next   = i + 1u < kids ? ts_node_named_child( names, i + 1u ) : TSNode{};
        const bool   shadow = !ts_node_is_null( next ) && kindIs( ts_node_type( next ), "attribute" );
        const TSNode value  = ts_node_is_null( values ) ? TSNode{} : ts_node_named_child( values, valueAt );
        ++valueAt;
        steer_declare( acc, name, !shadow && !ts_node_is_null( value ) && tangle_isPrimLiteral( ts_node_type( value ) ), src, scopeEnd );
    }
}

// Swift wraps the name in a pattern. Each binding of `var n = 0, seen = false` has its own annotation and value.
// A let or a non-scalar var still hides an outer flag until the end of the enclosing statements list.
inline constexpr std::string_view kSteerSwiftTypes[] = { "Bool", "Int", "Int8", "Int16", "Int32", "Int64", "UInt", "UInt8", "UInt16", "UInt32", "UInt64",
                                                        "Float", "Double", "Character", "String" };
// `next`: the named child after a binding's pattern (its annotation or its value; null when it has neither).
inline bool steer_swiftPrimitive( TSNode next, std::string_view src )
{
    if( ts_node_is_null( next ) )
    {
        return false;
    }
    const char* t = ts_node_type( next );
    if( kindIs( t, "type_annotation" ) )
    {
        const TSNode type = firstChildOfType( next, "user_type" );
        return !ts_node_is_null( type ) && std::ranges::contains( kSteerSwiftTypes, nodeTextOf( type, src ) );
    }
    return tangle_isPrimLiteral( t ) || kindIs( t, "line_string_literal" );
}

// Each name a Swift pattern binds, at any nesting, handed to `fn`: a `bound_identifier` (`let seen`, `case let seen?`), or a tuple
// element's lone name once the pattern binds (`bound`: a declaration's or a loop's pattern, or one after a `let` / `var`):
// `let (seen, n) = …`, `for (seen, n) in …`, `catch let (a, b)`. A case name (`MyErr.bad(let seen)`'s `bad`) is not a lone child and
// binds nothing.
template< class Fn >
inline void steer_swiftPatternNames( TSNode pattern, bool bound, const Fn& fn )
{
    struct Frame
    {
        TSNode node;
        bool   bound;
    };
    if( ts_node_is_null( pattern ) )
    {
        return;   // `catch { … }`: no pattern, no name
    }
    rw::SmallVec<Frame, 16> stack;
    stack.push_back( { pattern, bound } );
    while( !stack.empty() )
    {
        const Frame at = stack.back();
        stack.pop_back();
        bool          binds = at.bound;
        std::uint32_t named = 0;
        TSNode        lone  = TSNode{};
        ChildCursor   cursor( at.node );
        forEachNamedChild( at.node, cursor.cur, [ & ]( TSNode c ) {
            if( ts_node_is_extra( c ) )
            {
                return true;
            }
            ++named;
            const char* ct    = ts_node_type( c );
            const char* field = ts_tree_cursor_current_field_name( &cursor.cur );
            if( kindIs( ct, "value_binding_pattern" ) )
            {
                binds = true;
            }
            else if( field != nullptr && kindIs( field, "bound_identifier" ) )
            {
                fn( c );
            }
            else if( kindIs( ct, "pattern" ) )
            {
                stack.push_back( { c, binds } );
            }
            else if( kindIs( ct, "simple_identifier" ) )
            {
                lone = c;
            }
            return true;
        } );
        if( at.bound && named == 1 && !ts_node_is_null( lone ) )
        {
            fn( lone );
        }
    }
}

// The names a condition's `let` binds, handed to `fn`: the bound_identifier after it, or the run of patterns after it
// (`case let (a, b) = …`). One cursor pass over the statement's children.
template< class Fn >
inline void steer_swiftNamesAfterLet( TSNode branch, TSNode let, const Fn& fn )
{
    bool        after = false;
    ChildCursor cursor( branch );
    forEachChild( branch, cursor.cur, [ & ]( TSNode c ) {
        if( !after || ts_node_is_extra( c ) )
        {
            after = after || ts_node_eq( c, let );
            return true;
        }
        const char* field = ts_tree_cursor_current_field_name( &cursor.cur );
        if( field != nullptr && kindIs( field, "bound_identifier" ) )
        {
            fn( c );
            return false;
        }
        const bool pattern = kindIs( ts_node_type( c ), "pattern" );
        if( pattern )
        {
            steer_swiftPatternNames( c, true, fn );
        }
        return pattern;
    } );
}

// `if let a = …`, `while let a = …`, `guard let a = …`, `if case let (a, b) = …`: the names follow their `let` as plain children of the
// statement, a bound_identifier or a run of patterns. An if or while name lives until the else (or the end). A guard name lives from
// the guard's end, past its else body (which still reads the outer local), until the end of the enclosing statements list. It only
// hides an outer local. Noted at the `let`, after the branch's condition read: in `if seen, let seen = …` the first `seen` is the outer one.
inline void steer_swiftConditionalBinding( CcAccum& acc, TSNode let, Lang lang, std::string_view src )
{
    const TSNode branch = parentOf( let );
    const char*  bt     = ts_node_is_null( branch ) ? "" : ts_node_type( branch );
    const bool   guard  = kindIs( bt, "guard_statement" );
    if( !guard && !kindIs( bt, "if_statement" ) && !kindIs( bt, "while_statement" ) )
    {
        return;
    }
    const TSNode        otherwise = guard ? TSNode{} : firstChildOfType( branch, "else" );
    const std::uint32_t from      = guard ? ts_node_end_byte( branch ) : 0u;
    const std::uint32_t to        = guard                       ? steer_scopeEndOf( branch, lang )
                                  : ts_node_is_null( otherwise ) ? ts_node_end_byte( branch )
                                                                 : ts_node_start_byte( otherwise );
    steer_swiftNamesAfterLet( branch, let, [ & ]( TSNode name ) { steer_declare( acc, name, false, src, to, from ); } );
}

// A closure's parameters and captures live in its signature, outside the body's statements list: each hides an outer local in the closure.
inline void steer_swiftClosureName( CcAccum& acc, TSNode n, std::string_view src )
{
    for( TSNode p = parentOf( n ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        if( kindIs( ts_node_type( p ), "lambda_literal" ) )
        {
            steer_declare( acc, firstChildOfType( n, "simple_identifier" ), false, src, ts_node_end_byte( p ) );
            return;
        }
    }
}

// A property declaration's or a for loop's patterns, one pass over its children (comments can make the list arbitrarily wide). A
// single name is a slot, primitive when a `var` gives it a scalar type or literal; each name of a tuple pattern only hides an outer local.
inline void steer_swiftBindingList( CcAccum& acc, TSNode n, bool isVar, std::uint32_t scopeEnd, std::string_view src )
{
    TSNode      pending = TSNode{};   // a single-name pattern, settled by the named child after it
    const auto  settle  = [ & ]( TSNode next ) {
        steer_declare( acc, firstChildOfType( pending, "simple_identifier" ), isVar && steer_swiftPrimitive( next, src ), src, scopeEnd );
        pending = TSNode{};
    };
    ChildCursor cursor( n );
    forEachNamedChild( n, cursor.cur, [ & ]( TSNode c ) {
        if( ts_node_is_extra( c ) )
        {
            return true;
        }
        if( !ts_node_is_null( pending ) )
        {
            settle( c );
        }
        if( kindIs( ts_node_type( c ), "pattern" ) )
        {
            if( ts_node_is_null( firstChildOfType( c, "simple_identifier" ) ) )
            {
                steer_swiftPatternNames( c, true, [ & ]( TSNode name ) { steer_declare( acc, name, false, src, scopeEnd ); } );
            }
            else
            {
                pending = c;
            }
        }
        return true;
    } );
    if( !ts_node_is_null( pending ) )
    {
        settle( TSNode{} );
    }
}

inline bool steer_swiftDeclaration( CcAccum& acc, TSNode n, const char* t, Lang lang, std::string_view src )
{
    if( kindIs( t, "value_binding_pattern" ) )
    {
        steer_swiftConditionalBinding( acc, n, lang, src );
        return true;
    }
    if( kindIs( t, "lambda_parameter" ) || kindIs( t, "capture_list_item" ) )
    {
        steer_swiftClosureName( acc, n, src );
        return true;
    }
    if( kindIs( t, "catch_block" ) )   // `catch let e`, `catch let e as E`, `catch E.bad(let e)`: each name hides an outer local in the handler
    {
        const std::uint32_t end = ts_node_end_byte( n );
        steer_swiftPatternNames( firstChildOfType( n, "pattern" ), false, [ & ]( TSNode name ) { steer_declare( acc, name, false, src, end ); } );
        return true;
    }
    if( kindIs( t, "parameter" ) )   // a nested function's parameter (`func inner(_ seen: Bool)`): its own name, not the label, hides an outer local
    {
        const TSNode callable = parentOf( n );
        steer_declare( acc, fieldChild( n, NodeField::Name ), false, src, ts_node_is_null( callable ) ? UINT32_MAX : ts_node_end_byte( callable ) );
        return true;
    }
    if( kindIs( t, "switch_entry" ) )   // `case let .some(seen):`, `case .some(let seen):`, `case let (seen, n):`: each name hides an outer local in its arm
    {
        const std::uint32_t end = ts_node_end_byte( n );
        ChildCursor         cursor( n );
        forEachNamedChild( n, cursor.cur, [ & ]( TSNode c ) {
            if( kindIs( ts_node_type( c ), "switch_pattern" ) )
            {
                steer_swiftPatternNames( firstChildOfType( c, "pattern" ), false, [ & ]( TSNode name ) { steer_declare( acc, name, false, src, end ); } );
            }
            return true;
        } );
        return true;
    }
    const bool loop = kindIs( t, "for_statement" );
    if( !loop && !kindIs( t, "property_declaration" ) )
    {
        return false;
    }
    const TSNode binding = firstChildOfType( n, "value_binding_pattern" );
    const bool   isVar   = !loop && !ts_node_is_null( binding ) && nodeTextOf( binding, src ) == "var";
    steer_swiftBindingList( acc, n, isVar, loop ? ts_node_end_byte( n ) : steer_scopeEndOf( n, lang ), src );
    return true;
}

// Kotlin: `var seen = false`, `var n: Int = 0` (#873). The name is the variable_declaration's simple_identifier, its written type
// the user_type beside it, and the initializer the next named child of the property_declaration. Only a `var` can be rewritten,
// so a `val` only shadows; a destructuring `val (a, b) = …` holds its names in a multi_variable_declaration (steer_kotlinShadow).
inline constexpr std::string_view kSteerKotlinPrimitiveTypes[] = { "Int",   "Long",    "Short", "Byte",  "UInt",   "ULong", "UShort",
                                                                   "UByte", "Boolean", "Char",  "Float", "Double", "String" };
inline bool steer_isKotlinPrimitiveType( TSNode type, std::string_view src ) noexcept
{
    return !ts_node_is_null( type ) && kindIs( ts_node_type( type ), "user_type" )
        && std::ranges::contains( kSteerKotlinPrimitiveTypes, nodeTextOf( type, src ) );
}
inline void steer_kotlinDeclaration( CcAccum& acc, TSNode n, Lang lang, std::string_view src )
{
    const TSNode decl = firstChildOfType( n, "variable_declaration" );
    if( ts_node_is_null( decl ) )
    {
        return;
    }
    const TSNode kind  = firstChildOfType( n, "binding_pattern_kind" );
    const bool   isVar = !ts_node_is_null( kind ) && nodeTextOf( kind, src ) == "var";
    const TSNode value = ts_node_next_named_sibling( decl );
    const bool   prim  = isVar && ( steer_isKotlinPrimitiveType( firstChildOfType( decl, "user_type" ), src )
                                    || ( !ts_node_is_null( value ) && tangle_isPrimLiteral( ts_node_type( value ) ) ) );
    steer_declare( acc, ts_node_named_child( decl, 0 ), prim, src, steer_scopeEndOf( n, lang ) );
}
// Kotlin names that only hide an outer local, never a slot: a `for (a in …)` head's, each name of a destructuring
// `val (a, b) = …` or `for ((a, b) in …)` (a multi_variable_declaration), a lambda's parameter (`{ a -> … }`, `{ (a, b) -> … }`),
// which lives in the lambda, and a `when (val a = …)` subject's binding, which lives in the when. A property's own single name
// is steer_kotlinDeclaration's; a catch parameter is steer_noteDeclaration's.
inline void steer_kotlinShadow( CcAccum& acc, TSNode n, Lang lang, std::string_view src )
{
    const TSNode p     = parentOf( n );
    const bool   multi = !ts_node_is_null( p ) && kindIs( ts_node_type( p ), "multi_variable_declaration" );
    const TSNode owner = multi ? parentOf( p ) : p;
    if( ts_node_is_null( owner ) )
    {
        return;
    }
    const char* ot = ts_node_type( owner );
    if( kindIs( ot, "for_statement" ) || ( multi && kindIs( ot, "property_declaration" ) ) )
    {
        steer_declare( acc, ts_node_named_child( n, 0 ), false, src, steer_scopeEndOf( n, lang ) );
    }
    else if( const TSNode scope = parentOf( owner ); ( kindIs( ot, "lambda_parameters" ) || kindIs( ot, "when_subject" ) ) && !ts_node_is_null( scope ) )
    {
        steer_declare( acc, ts_node_named_child( n, 0 ), false, src, ts_node_end_byte( scope ) );   // the lambda_literal / when_expression
    }
}

// Dart (#873). A local is an initialized_variable_definition: its type or keyword (`var`, `final`, `const`, `int`, `int?` …), then
// `name:` / `value:` and one initialized_identifier per further name (`int a = 0, b = 1;`). `final` and `const` are never rewritten;
// a written `int` / `double` / `num` / `bool` / `String` (not nullable), or a `var` given a literal, is primitive.
inline constexpr std::string_view kSteerDartPrimitiveTypes[] = { "int", "double", "num", "bool", "String" };
// The next sibling that is no comment: Dart keeps a value's selectors, a callee's arguments and a catch's block side by side.
inline TSNode steer_dartNext( TSNode n ) noexcept
{
    TSNode next = ts_node_next_named_sibling( n );
    while( !ts_node_is_null( next ) && ts_node_is_extra( next ) )
    {
        next = ts_node_next_named_sibling( next );
    }
    return next;
}
// Is the value after `name` a lone literal? `''.codeUnits` is a literal and then a selector: a List, not a String.
inline bool steer_dartLiteralAfter( TSNode name ) noexcept
{
    std::string_view parts[ 2 ] = {};   // the kinds of the two siblings after the name, "" where there is none
    for( std::string_view& part : parts )
    {
        name = ts_node_is_null( name ) ? name : steer_dartNext( name );
        part = ts_node_is_null( name ) ? std::string_view{} : std::string_view( ts_node_type( name ) );
    }
    return tangleKindIn( kTanglePrimLiterals, parts[ 0 ] ) && parts[ 1 ] != "selector";
}
inline void steer_dartDeclaration( CcAccum& acc, TSNode n, Lang lang, std::string_view src )
{
    const TSNode statement = parentOf( n );
    bool   shadow = !ts_node_is_null( statement ) && steer_inForHead( statement );   // `for (var i = 0; …)`: an induction variable
    bool   nullable = false;
    TSNode type  = TSNode{};
    {
        ChildCursor cursor( n );
        forEachChild( n, cursor.cur, [ & ]( TSNode c ) {
            const char* ct = ts_node_type( c );
            shadow   = shadow || kindIs( ct, "final_builtin" ) || kindIs( ct, "const_builtin" );
            nullable = nullable || kindIs( ct, "nullable_type" );
            type     = ts_node_is_null( type ) && kindIs( ct, "type_identifier" ) ? c : type;
            return true;
        } );
    }
    const bool          untyped  = !nullable && ts_node_is_null( type );
    const bool          typed    = !nullable && !untyped && std::ranges::contains( kSteerDartPrimitiveTypes, nodeTextOf( type, src ) );
    const std::uint32_t scopeEnd = steer_scopeEndOf( n, lang );
    const auto declare = [ & ]( TSNode name ) {
        const bool prim = !shadow && ( typed || ( untyped && !ts_node_is_null( name ) && steer_dartLiteralAfter( name ) ) );
        steer_declare( acc, name, prim, src, scopeEnd );
    };
    declare( fieldChild( n, NodeField::Name ) );
    ChildCursor cursor( n );
    forEachChild( n, cursor.cur, [ & ]( TSNode c ) {
        if( kindIs( ts_node_type( c ), "initialized_identifier" ) )
        {
            declare( firstChildOfType( c, "identifier" ) );
        }
        return true;
    } );
}
// The names a Dart pattern binds (`var (seen, n) = …`, `final [a, b] = xs`), for each pattern child of `holder`: a variable_pattern's
// name, a constant_pattern's lone identifier (this grammar reads a declaration's bare names as constant patterns). Each hides an
// outer local until `scopeEnd`, at any nesting: a name left out would let a read of it reach the outer local.
inline void steer_dartPatternNames( CcAccum& acc, TSNode holder, std::string_view src, std::uint32_t scopeEnd )
{
    rw::SmallVec<TSNode, 64> stack;
    stack.push_back( holder );
    while( !stack.empty() )
    {
        const TSNode at = stack.back();
        stack.pop_back();
        ChildCursor cursor( at );
        forEachChild( at, cursor.cur, [ & ]( TSNode c ) {
            const std::string_view ct = ts_node_type( c );
            if( ct == "constant_pattern" || ct == "variable_pattern" )
            {
                steer_declare( acc, firstChildOfType( c, "identifier" ), false, src, scopeEnd );
            }
            else if( ct.ends_with( "_pattern" ) )
            {
                stack.push_back( c );
            }
            return true;
        } );
    }
}
// `for (final x in xs)`, `for (var (a, b) in records)`: the loop's names live in the loop (a C-style head declares through init:).
inline void steer_dartForIn( CcAccum& acc, TSNode n, std::string_view src )
{
    const TSNode loop = parentOf( n );
    if( !ts_node_is_null( loop ) )
    {
        steer_declare( acc, fieldChild( n, NodeField::Name ), false, src, ts_node_end_byte( loop ) );
        steer_dartPatternNames( acc, n, src, ts_node_end_byte( loop ) );
    }
}
// A Dart parameter that lives in a closure or a local function (`(seen) { … }`, `void inner([bool seen = false]) { … }`): it hides
// an outer local until that function ends. The enclosing function's own parameters are no locals, and a function-typed
// parameter's own parameters (`int f(int seen)`) name nothing in the body.
inline constexpr std::string_view kSteerDartParameterOwners[] = { "function_expression", "lambda_expression", "formal_parameter", "block" };
inline void steer_dartParameter( CcAccum& acc, TSNode n, std::string_view src )
{
    TSNode owner = parentOf( n );
    while( !ts_node_is_null( owner ) && !std::ranges::contains( kSteerDartParameterOwners, std::string_view( ts_node_type( owner ) ) ) )
    {
        owner = parentOf( owner );
    }
    if( !ts_node_is_null( owner ) && std::string_view( ts_node_type( owner ) ).ends_with( "_expression" ) )
    {
        steer_declare( acc, firstChildOfType( n, "identifier" ), false, src, ts_node_end_byte( owner ) );
    }
}
// `catch (e, st)`: the catch_clause's names live in the block that follows it (a sibling in the try_statement, not a child).
inline void steer_dartCatch( CcAccum& acc, TSNode n, std::string_view src )
{
    const TSNode params = firstChildOfType( n, "catch_parameters" );
    const TSNode body   = steer_dartNext( n );
    if( ts_node_is_null( params ) || ts_node_is_null( body ) )
    {
        return;
    }
    ChildCursor cursor( params );
    forEachChild( params, cursor.cur, [ & ]( TSNode c ) {
        steer_declare( acc, c, false, src, ts_node_end_byte( body ) );
        return true;
    } );
}
// Dart's declaration shapes, for steer_noteDeclaration. A for head is no declaration of its own: its init: is walked as one.
inline bool steer_dartNote( CcAccum& acc, TSNode n, const char* t, Lang lang, std::string_view src )
{
    if( kindIs( t, "initialized_variable_definition" ) )
    {
        steer_dartDeclaration( acc, n, lang, src );
        return true;
    }
    if( kindIs( t, "pattern_variable_declaration" ) )
    {
        steer_dartPatternNames( acc, n, src, steer_scopeEndOf( n, lang ) );
        return true;
    }
    if( kindIs( t, "formal_parameter" ) )
    {
        steer_dartParameter( acc, n, src );
        return true;
    }
    if( kindIs( t, "catch_clause" ) )
    {
        steer_dartCatch( acc, n, src );
        return true;
    }
    if( kindIs( t, "for_loop_parts" ) )
    {
        steer_dartForIn( acc, n, src );
    }
    return false;
}
// `++a` / `--a`: Dart's prefix step is a unary_expression led by an increment_operator (that kind spells both).
inline bool steer_isDartPrefixStep( TSNode n, const char* t ) noexcept
{
    return kindIs( t, "unary_expression" ) && ts_node_named_child_count( n ) > 1u && kindIs( ts_node_type( ts_node_named_child( n, 0 ) ), "increment_operator" );
}

// The declaration shapes, per grammar. True when `n` was a declaration (its children are still walked: an initializer can write).
// A Go `var` spec whose declaration (through a grouped `var ( … )` list) starts a top-level block: the spec itself starts after `var`.
inline bool steer_goVarTop( const CcAccum& acc, TSNode spec ) noexcept
{
    if( acc.blockAt == kNoTangleBlock )
    {
        return false;
    }
    TSNode p = parentOf( spec );
    if( !ts_node_is_null( p ) && kindIs( ts_node_type( p ), "var_spec_list" ) )
    {
        p = parentOf( p );
    }
    return !ts_node_is_null( p ) && kindIs( ts_node_type( p ), "var_declaration" ) && ts_node_start_byte( p ) == acc.blocks[ acc.blockAt ].startByte;
}
inline bool steer_noteDeclaration( CcAccum& acc, TSNode n, const char* t, Lang lang, std::string_view src )
{
    const SteerDecl shape = tangleLang( lang ).steerDecl;
    if( shape == SteerDecl::Python )
    {
        if( kindIs( t, "assignment" ) || kindIs( t, "augmented_assignment" ) )
        {
            steer_pythonAssignment( acc, n, src );
            return true;
        }
        return false;
    }
    if( shape == SteerDecl::CFamily && kindIs( t, "declaration" ) )
    {
        steer_cDeclaration( acc, n, lang, src, steer_inForHead( n ) );
        return true;
    }
    if( shape == SteerDecl::JsLexical && ( kindIs( t, "lexical_declaration" ) || kindIs( t, "variable_declaration" ) ) )
    {
        steer_declaratorList( acc, n, lang, false, src, steer_inForHead( n ) || nodeTextOf( n, src ).starts_with( "const" ) );
        return true;
    }
    if( shape == SteerDecl::Java && kindIs( t, "local_variable_declaration" ) )
    {
        steer_declaratorList( acc, n, lang, steer_isPrimitiveType( fieldChild( n, NodeField::Type ), src ), src,
                              steer_inForHead( n ) || nodeTextOf( n, src ).starts_with( "final" ) );
        return true;
    }
    if( shape == SteerDecl::CSharp && kindIs( t, "variable_declaration" ) )
    {
        const TSNode p = parentOf( n );
        const bool local = !ts_node_is_null( p ) && kindIs( ts_node_type( p ), "local_declaration_statement" );
        steer_declaratorList( acc, n, lang, steer_isPrimitiveType( fieldChild( n, NodeField::Type ), src ), src, !local || nodeTextOf( p, src ).starts_with( "const" ) );
        return true;
    }
    if( shape == SteerDecl::Go && kindIs( t, "short_var_declaration" ) )
    {
        const bool          shadow   = steer_inForHead( n );
        const std::uint32_t scopeEnd = steer_scopeEndOf( n, lang );
        const TSNode        left     = fieldChild( n, NodeField::Left );
        const TSNode        right    = fieldChild( n, NodeField::Right );
        const std::uint32_t names    = ts_node_is_null( left ) ? 0u : ts_node_named_child_count( left );
        for( std::uint32_t i = 0; i < names; ++i )
        {
            const TSNode value = ts_node_is_null( right ) ? TSNode{} : ts_node_named_child( right, i );
            steer_declare( acc, ts_node_named_child( left, i ), !shadow && !ts_node_is_null( value ) && tangle_isPrimLiteral( ts_node_type( value ) ), src, scopeEnd );
        }
        return true;
    }
    if( shape == SteerDecl::Go && kindIs( t, "var_spec" ) )
    {
        const TSNode value = fieldChild( n, NodeField::Value );
        const bool   prim  = steer_isPrimitiveType( fieldChild( n, NodeField::Type ), src )
                          || ( !ts_node_is_null( value ) && ts_node_named_child_count( value ) > 0 && tangle_isPrimLiteral( ts_node_type( ts_node_named_child( value, 0 ) ) ) );
        acc.declTop = acc.declTop || steer_goVarTop( acc, n );   // QD-TANGLE BLOCK FACTS: the spec starts after `var`, its declaration at the block
        steer_declare( acc, fieldChild( n, NodeField::Name ), prim, src, steer_scopeEndOf( n, lang ) );
        return true;
    }
    if( shape == SteerDecl::Rust && kindIs( t, "let_declaration" ) )
    {
        const bool   mut   = !ts_node_is_null( firstChildOfType( n, "mutable_specifier" ) );   // an immutable `let` only shadows
        const TSNode value = fieldChild( n, NodeField::Value );
        const bool   prim  = mut && ( steer_isPrimitiveType( fieldChild( n, NodeField::Type ), src )
                                      || ( !ts_node_is_null( value ) && tangle_isPrimLiteral( ts_node_type( value ) ) ) );
        steer_declare( acc, fieldChild( n, NodeField::Pattern ), prim, src, steer_scopeEndOf( n, lang ) );
        return true;
    }
    if( shape == SteerDecl::Lua && kindIs( t, "variable_declaration" ) )
    {
        steer_luaDeclaration( acc, n, lang, src );
        return true;
    }
    if( shape == SteerDecl::Swift )
    {
        return steer_swiftDeclaration( acc, n, t, lang, src );
    }
    if( shape == SteerDecl::Kotlin && kindIs( t, "property_declaration" ) )
    {
        steer_kotlinDeclaration( acc, n, lang, src );
        return true;
    }
    if( shape == SteerDecl::Kotlin && kindIs( t, "variable_declaration" ) )
    {
        steer_kotlinShadow( acc, n, lang, src );
        return true;
    }
    if( shape == SteerDecl::Kotlin && kindIs( t, "catch_block" ) )   // `catch (e: E) { … }`: the parameter hides an outer local in the block
    {
        steer_declare( acc, firstChildOfType( n, "simple_identifier" ), false, src, ts_node_end_byte( n ) );
        return true;
    }
    return shape == SteerDecl::Dart && steer_dartNote( acc, n, t, lang, src );
}

// The target list of an `a, b = …` assignment_statement: Go's `left` field, else Lua's variable_list (the grammar names no field).
inline TSNode steer_assignTargets( TSNode n ) noexcept
{
    const TSNode left = fieldChild( n, NodeField::Left );
    if( !ts_node_is_null( left ) )
    {
        return left;
    }
    return firstChildOfType( n, "variable_list" );
}
// Lua's `local a = 1` wraps an assignment_statement that is the declaration's own: no write (the slot was just declared) and no
// second statement on the clock.
inline bool steer_isDeclarationsAssignment( TSNode n, const char* t ) noexcept
{
    const TSNode decl = kindIs( t, "assignment_statement" ) ? parentOf( n ) : TSNode{};   // Go's own assignment_statement has `left`
    return !ts_node_is_null( decl ) && ts_node_is_null( fieldChild( n, NodeField::Left ) ) && kindIs( ts_node_type( decl ), "variable_declaration" );
}

// A write to a bare name, in any steered grammar: assignment (plain and compound) and increment/decrement.
// C#'s `x++` / `--x` (postfix_unary_expression / prefix_unary_expression) and Kotlin's `a++` / `--a` (postfix_expression /
// prefix_expression, #873): the grammar's postfix or prefix kind writes only when its operator is a step (`-x`, `!x`, `a!!` read).
inline constexpr std::string_view kSteerCSharpSteps[] = { "postfix_unary_expression", "prefix_unary_expression" };
inline constexpr std::string_view kSteerKotlinSteps[] = { "postfix_expression", "prefix_expression" };
inline bool steer_isStepOf( std::span<const std::string_view> kinds, TSNode n, const char* t, std::string_view src ) noexcept
{
    if( !std::ranges::contains( kinds, std::string_view( t ) ) )
    {
        return false;
    }
    const std::string_view text = nodeTextOf( n, src );
    return text.starts_with( "++" ) || text.starts_with( "--" ) || text.ends_with( "++" ) || text.ends_with( "--" );
}
// The bare name a Kotlin or Swift `assignment` writes: its directly_assignable_expression holds the name alone (`this.n = …`, `xs[i] = …`
// hold a suffix too, and write no local).
inline TSNode steer_directAssignTarget( TSNode n ) noexcept
{
    const TSNode target = firstChildOfType( n, "directly_assignable_expression" );
    return !ts_node_is_null( target ) && ts_node_named_child_count( target ) == 1u ? ts_node_named_child( target, 0 ) : TSNode{};
}
// The operand a step writes: the `argument` field (C, C++, JS, TS), else the first named child (Go inc/dec, C# unary).
inline TSNode steer_stepOperand( TSNode n ) noexcept
{
    const TSNode arg = fieldChild( n, NodeField::Argument );
    return ts_node_is_null( arg ) ? ts_node_named_child( n, 0 ) : arg;
}
inline void steer_noteWrite( CcAccum& acc, TSNode n, const char* t, std::string_view src )
{
    if( kindIs( t, "assignment_expression" ) || kindIs( t, "augmented_assignment_expression" ) || kindIs( t, "compound_assignment_expr" ) )
    {
        steer_write( acc, fieldChild( n, NodeField::Left ), src );
    }
    else if( kindIs( t, "assignment_statement" ) && !steer_isDeclarationsAssignment( n, t ) )   // Go: `a, b = …` / `a += …`; Lua: `a, b = …`
    {
        const TSNode left = steer_assignTargets( n );
        const std::uint32_t names = ts_node_is_null( left ) ? 0u : ts_node_named_child_count( left );
        for( std::uint32_t i = 0; i < names; ++i )
        {
            steer_write( acc, ts_node_named_child( left, i ), src );
        }
    }
    else if( kindIs( t, "update_expression" ) || kindIs( t, "inc_statement" ) || kindIs( t, "dec_statement" ) )
    {
        steer_write( acc, steer_stepOperand( n ), src );
    }
    else if( steer_isStepOf( kSteerCSharpSteps, n, t, src ) || steer_isStepOf( kSteerKotlinSteps, n, t, src ) )
    {
        steer_write( acc, ts_node_named_child( n, 0 ), src );
    }
    else if( steer_isDartPrefixStep( n, t ) )
    {
        steer_write( acc, ts_node_named_child( n, 1 ), src );   // Dart `++a` / `--a`
    }
    else if( kindIs( t, "assignment" ) )   // Kotlin and Swift: `a = …` / `a += …` (Python's assignment is its declaration shape, above)
    {
        steer_write( acc, steer_directAssignTarget( n ), src );
    }
}

// ═══ QD-TANGLE BLOCK FACTS — the writes and reads a cross local is counted from (TANGLE-RULE R-D) ══════════════════════════
//
// steer_write already sees a bare name assigned or stepped. A local is also WRITTEN through a member or an element (`x.f = …`,
// `x[i] += …`, `x.n++`), by a mutator call on it (`x.push_back( … )`, `x.add( … )`; the name list the labelled census used), and by
// `&x` (C, C++) or `&mut x` (Rust) passed as an argument. It is READ by any other mention, except a plain `=` target and a name that
// only spells a member, a qualified name's segment or a keyword argument (crossQuietChild).
inline constexpr std::array<std::string_view, 7> kCrossAccessKinds = { "field_expression", "member_expression", "selector_expression", "attribute",
                                                                         "field_access", "member_access_expression", "dot_index_expression" };
inline bool cross_isAccess( const char* t ) noexcept
{
    return std::ranges::contains( kCrossAccessKinds, std::string_view( t ) ) || tangle_isSubscript( t );
}
// The local a member or element access lands on: `x` of `x.f`, `x->f`, `x[i]`, `x.f[i].g` (every grammar puts the object first).
// No hop cap: each step goes to the first named child, so the walk ends at a leaf of a finite tree, and a chain of any length
// reaches its root (CodeRabbit #743: a 16-hop cap dropped the root of a 16-access target, a cross local lost without a word).
inline TSNode cross_rootName( TSNode n ) noexcept
{
    while( !ts_node_is_null( n ) )
    {
        const char* t = ts_node_type( n );
        if( kindIs( t, "identifier" ) )
        {
            return n;
        }
        if( !cross_isAccess( t ) || ts_node_named_child_count( n ) == 0 )
        {
            return TSNode{};
        }
        n = ts_node_named_child( n, 0 );
    }
    return TSNode{};
}
// `m` is the verb `p`, or `p` and then a word boundary (`_`, a capital, a digit): `addEdge` and `add_item`, never `address`.
inline bool cross_startsWithVerb( std::string_view m, std::string_view p ) noexcept
{
    if( !m.starts_with( p ) )
    {
        return false;
    }
    if( m.size() == p.size() || p.back() == '_' )
    {
        return true;
    }
    const char c = m[ p.size() ];
    return c == '_' || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' );
}
inline bool cross_isMutatorName( std::string_view m ) noexcept
{
    static constexpr std::string_view kExact[]  = { "reserve", "swap", "sort", "splice", "release", "try_emplace", "entry", "discard", "increment",
                                                    "decrement", "appendleft", "extendleft", "popleft", "popitem", "setdefault" };
    static constexpr std::string_view kPrefix[] = { "push", "emplace", "insert", "erase", "clear", "append", "add", "set", "remove", "pop", "resize",
                                                    "reset", "assign", "merge", "extend", "update", "fill", "truncate", "drain", "retain", "store",
                                                    "fetch_", "inc", "dec", "write", "put", "mutable", "Add", "Set", "Clear", "Mutable", "Merge", "Copy" };
    return std::ranges::find( kExact, m ) != std::end( kExact )
        || std::ranges::any_of( kPrefix, [ m ]( std::string_view p ) { return cross_startsWithVerb( m, p ); } );
}
inline void cross_markWrite( CcAccum& acc, TSNode name, std::string_view src )
{
    if( ts_node_is_null( name ) || acc.blockAt == kNoTangleBlock )
    {
        return;
    }
    if( CcAccum::SteerSlot* slot = steer_find( acc, nodeTextOf( name, src ), ts_node_start_byte( name ) ) )
    {
        crossSlot_written( acc, *slot );
    }
}
// The object and the member name of a call's callee when the callee is a member access (`x.push_back`, `x->insert`, `x.append`).
inline void cross_noteMutatorCall( CcAccum& acc, TSNode n, const char* t, std::string_view src )
{
    TSNode object, member;
    if( kindIs( t, "method_invocation" ) )   // Java: object and name are the call's own fields
    {
        object = fieldChild( n, NodeField::Object );
        member = fieldChild( n, NodeField::Name );
    }
    else
    {
        const TSNode callee = fieldChild( n, NodeField::Function );
        if( ts_node_is_null( callee ) || tangle_isSubscript( ts_node_type( callee ) ) || !cross_isAccess( ts_node_type( callee ) )
            || ts_node_named_child_count( callee ) < 2 )
        {
            return;
        }
        object = ts_node_named_child( callee, 0 );
        member = ts_node_named_child( callee, ts_node_named_child_count( callee ) - 1u );
    }
    if( !ts_node_is_null( object ) && !ts_node_is_null( member ) && cross_isMutatorName( nodeTextOf( member, src ) ) )
    {
        cross_markWrite( acc, cross_rootName( object ), src );
    }
}
inline void cross_noteWrite( CcAccum& acc, TSNode n, const char* t, std::string_view src )
{
    if( kindIs( t, "assignment_expression" ) || kindIs( t, "augmented_assignment_expression" ) || kindIs( t, "compound_assignment_expr" )
        || kindIs( t, "assignment" ) || kindIs( t, "augmented_assignment" ) )
    {
        const TSNode left = fieldChild( n, NodeField::Left );
        if( !ts_node_is_null( left ) && !kindIs( ts_node_type( left ), "identifier" ) )   // a bare name is steer_write's (or a declaration's)
        {
            cross_markWrite( acc, cross_rootName( left ), src );
        }
        return;
    }
    if( kindIs( t, "assignment_statement" ) )   // Go and Lua: `x.f, y[i] = …`
    {
        const TSNode        left  = steer_isDeclarationsAssignment( n, t ) ? TSNode{} : steer_assignTargets( n );
        const std::uint32_t names = ts_node_is_null( left ) ? 0u : ts_node_named_child_count( left );
        for( std::uint32_t i = 0; i < names; ++i )
        {
            const TSNode target = ts_node_named_child( left, i );
            if( !kindIs( ts_node_type( target ), "identifier" ) )
            {
                cross_markWrite( acc, cross_rootName( target ), src );
            }
        }
        return;
    }
    // `x.n++`, `x[i]--`, Go's `x.n++` statement and C#'s `x.Value++` (a bare name is steer_write's; CodeRabbit #743: the Go and C#
    // forms were steer's only)
    if( kindIs( t, "update_expression" ) || kindIs( t, "inc_statement" ) || kindIs( t, "dec_statement" ) || steer_isStepOf( kSteerCSharpSteps, n, t, src ) )
    {
        const TSNode arg = steer_stepOperand( n );
        if( !ts_node_is_null( arg ) && !kindIs( ts_node_type( arg ), "identifier" ) )
        {
            cross_markWrite( acc, cross_rootName( arg ), src );
        }
        return;
    }
    if( kindIs( t, "call_expression" ) || kindIs( t, "call" ) || kindIs( t, "method_invocation" ) || kindIs( t, "invocation_expression" ) )
    {
        cross_noteMutatorCall( acc, n, t, src );
        return;
    }
    if( kindIs( t, "argument_list" ) || kindIs( t, "arguments" ) )   // `f( &x )`, `f( &mut x )`
    {
        ChildCursor cursor( n );
        forEachChild( n, cursor.cur, [ & ]( TSNode c )
        {
            const char*            ct   = ts_node_type( c );
            const std::string_view text = nodeTextOf( c, src );
            if( ( kindIs( ct, "pointer_expression" ) && text.starts_with( "&" ) ) || ( kindIs( ct, "reference_expression" ) && text.starts_with( "&mut" ) ) )
            {
                const TSNode named = ts_node_named_child_count( c ) > 0 ? ts_node_named_child( c, ts_node_named_child_count( c ) - 1u ) : TSNode{};
                if( !ts_node_is_null( named ) && kindIs( ts_node_type( named ), "identifier" ) )
                {
                    cross_markWrite( acc, named, src );
                }
            }
            return true;
        } );
    }
}
// A mention of a name that is a read: the last block that reads a top-level slot.
inline void cross_noteRead( CcAccum& acc, TSNode n, std::string_view src ) noexcept
{
    if( acc.blockAt == kNoTangleBlock )
    {
        return;
    }
    const std::string_view name = nodeTextOf( n, src );
    if( ( acc.topNames & crossName_bit( name ) ) == 0 )
    {
        return;   // no top-level local spells this name's filter bit
    }
    CcAccum::SteerSlot* slot = steer_find( acc, name, ts_node_start_byte( n ) );
    if( slot != nullptr && slot->topBlock != kNoTangleBlock )
    {
        slot->lastReadPlus1 = std::max( slot->lastReadPlus1, acc.blockAt + 1u );
    }
}
// The child of `n` that names no read (pushed with CcFrame::quiet): a plain `=` target (written, not read), the name in a member
// access whose grammar spells it as an identifier (Python attribute, Java field_access / method_invocation, C# member access), a
// qualified name's last segment (C++ `ns::x`, Rust `a::x`) and a Python keyword argument's name. Null otherwise.
inline TSNode cross_quietChild( TSNode n, const char* t, std::string_view src )
{
    switch( t[0] )
    {
        case 'a':
            if( kindIs( t, "assignment_expression" ) || kindIs( t, "assignment" ) || kindIs( t, "assignment_statement" ) )
            {
                const std::string_view op = nodeFieldText( n, NodeField::Operator, src );
                return op.empty() || op == "=" ? steer_assignTargets( n ) : TSNode{};
            }
            return kindIs( t, "attribute" ) ? fieldChild( n, NodeField::Attribute ) : TSNode{};
        case 'f': return kindIs( t, "field_access" ) ? fieldChild( n, NodeField::Field ) : TSNode{};
        case 'k': return kindIs( t, "keyword_argument" ) ? fieldChild( n, NodeField::Name ) : TSNode{};
        case 'm': return kindIs( t, "method_invocation" ) || kindIs( t, "member_access_expression" ) ? fieldChild( n, NodeField::Name ) : TSNode{};
        case 'q': return kindIs( t, "qualified_identifier" ) ? fieldChild( n, NodeField::Name ) : TSNode{};
        case 's': return kindIs( t, "scoped_identifier" ) ? fieldChild( n, NodeField::Name ) : TSNode{};
        default:  return TSNode{};
    }
}
// Lua's `t.f` and `t:m`: the field or method name is no read either (#873).
inline TSNode cross_luaQuietChild( TSNode n, const char* t ) noexcept
{
    if( kindIs( t, "dot_index_expression" ) )
    {
        return fieldChild( n, NodeField::Field );
    }
    return kindIs( t, "method_index_expression" ) ? fieldChild( n, NodeField::Method ) : TSNode{};
}
// A quiet list (`a, b = …`) quiets its names too.
inline constexpr std::array<std::string_view, 4> kCrossQuietListKinds = { "expression_list", "pattern_list", "tuple_pattern", "variable_list" };
// Which children of a node the walk pushes quiet: the one cross_quietChild names, or all of a quiet list's.
struct CrossQuiet
{
    TSNode child;
    bool   all = false;
    bool   of( TSNode kid ) const noexcept { return all || ( !ts_node_is_null( child ) && ts_node_eq( kid, child ) ); }
};
inline CrossQuiet cross_quietOf( bool blocksOn, bool frameQuiet, TSNode n, const char* t, std::string_view src )
{
    if( !blocksOn )
    {
        return {};
    }
    TSNode quiet = cross_quietChild( n, t, src );
    if( ts_node_is_null( quiet ) )
    {
        quiet = cross_luaQuietChild( n, t );
    }
    return { quiet, frameQuiet && std::ranges::contains( kCrossQuietListKinds, std::string_view( t ) ) };
}

inline void steer_noteCondition( CcAccum& acc, TSNode branch, std::string_view src );   // a branch's condition reads, below
inline void steer_readCondition( CcAccum& acc, TSNode cond, std::string_view src, std::span<const std::string_view> hidden = {} );   // the reads of one condition, below
// The statement clock of a grammar that wraps no statement in a `_statement` node (Kotlin: an assignment or a call stands bare in
// its list, and its declaration's own variable_declaration is no second step): a statement is a named child of one of the row's
// stepParents — a member of a `statements` list, or the one statement of a braceless body (`if (a) n = 3`) (#873) — that is
// not itself such a container. A comment (an extra) and a jump label (`outer@`) stand in that list too, and are no step: the
// caller passes a null parent for an extra. A `_statement` outside every step parent is a step too: Lua's elseif_statement and
// else_statement are children of their if_statement, not of a block, and each link of an elseif chain is one step, as C's
// `else if` is; a declaration's own assignment_statement is not.
inline bool steer_isStepChild( const TangleLang& tl, TSNode n, TSNode p, const char* t ) noexcept
{
    if( ts_node_is_null( p ) || kindIs( t, "label" ) )
    {
        return false;
    }
    if( tangleKindIn( tl.stepParents, std::string_view( ts_node_type( p ) ) ) )
    {
        return !tangleKindIn( tl.stepParents, std::string_view( t ) );
    }
    return steer_isStatementKind( t ) && !steer_isDeclarationsAssignment( n, t );
}
// The two Swift conditions cc_walk does not hand over. A `guard` is no nesting control (it adds no cognitive complexity), so its
// condition is read where it stands. `repeat { … } while c` reads `c` after its body: `n` is then a child of the repeat other than
// its statements, reached after the body's writes, as in Kotlin's do-while (#873).
inline void steer_swiftUnnestedCondition( CcAccum& acc, TSNode n, TSNode p, const char* t, std::string_view src )
{
    if( acc.steerDecl != SteerDecl::Swift )
    {
        return;
    }
    if( kindIs( t, "guard_statement" ) )
    {
        steer_noteCondition( acc, n, src );
    }
    else if( acc.anyRewritten && !ts_node_is_null( p ) && kindIs( ts_node_type( p ), "repeat_while_statement" ) && !kindIs( t, "statements" ) )
    {
        steer_readCondition( acc, n, src );
    }
}
// Per named node, before the walk dispatches on it: the statement clock, then a declaration or a write (steering walks only).
inline void steer_noteNode( CcAccum& acc, TSNode n, const char* t, Lang lang, std::string_view src )
{
    if( !acc.steerOn || !ts_node_is_named( n ) )
    {
        return;
    }
    // ts_node_parent descends from the root, scanning each ancestor's children: only a row with stepParents asks, and
    // never for an extra, so a node 16000 comments wide stays linear (childwalkscalecheck B35)
    const TangleLang& tl      = tangleLang( lang );
    const bool        byChild = !tl.stepParents.empty();
    const TSNode      p       = byChild && !ts_node_is_extra( n ) ? parentOf( n ) : TSNode{};
    if( byChild ? steer_isStepChild( tl, n, p, t ) : steer_isStatement( t ) && !steer_isDeclarationsAssignment( n, t )
                      && !( kindIs( t, "labeled_statement" ) && tl.steerDecl == SteerDecl::Dart ) )   // the label and its statement are one step
    {
        ++acc.stmt;
    }
    acc.declTop = acc.blockAt != kNoTangleBlock && ts_node_start_byte( n ) == acc.blocks[ acc.blockAt ].startByte;   // QD-TANGLE BLOCK FACTS
    if( !steer_noteDeclaration( acc, n, t, lang, src ) )
    {
        steer_noteWrite( acc, n, t, src );
    }
    if( !acc.blocks.empty() )
    {
        cross_noteWrite( acc, n, t, src );   // QD-TANGLE BLOCK FACTS: a member or element write, a mutator call, `&x` passed on
    }
    acc.declTop = false;
    if( kindIs( t, "elseif_statement" ) )
    {
        steer_noteCondition( acc, n, src );   // Lua's elseif is a sibling arm, not a nested if, and carries its own condition (#873)
    }
    steer_swiftUnnestedCondition( acc, n, p, t, src );
    // Kotlin's `do { … } while (c)` reads `c` after its body: the walk reaches the condition after the body's writes
    // (steer_kotlinCondition leaves the do-while out of the pre-body read)
    if( acc.anyRewritten && !ts_node_is_null( p ) && kindIs( ts_node_type( p ), "do_while_statement" ) && !kindIs( t, "control_structure_body" ) )
    {
        steer_readCondition( acc, n, src );
    }
}

// A branch's condition: every identifier it reads (a member's own name and a callee's name are not reads of a local). The
// walk is an explicit stack that keeps every pending node (steer_readCondition); a slot that steers is counted once.
// A read that is a POSITION, not a decision (census 11-19, the cursor class: lexCpp's `j < s.size()`, buildGraph's `mdLinkPin[ siteIndex ]`):
// an operand of an order comparison (< <= > >=) bounds a scan, and an index picks an element. Neither makes a local steer.
inline bool steer_isOrderComparison( TSNode c, const char* t, std::string_view src )
{
    const auto isOrder = []( std::string_view op ) { return op == "<" || op == "<=" || op == ">" || op == ">="; };
    if( kindIs( t, "binary_expression" ) || kindIs( t, "binary_operator" ) )
    {
        return isOrder( nodeFieldText( c, NodeField::Operator, src ) );
    }
    if( kindIs( t, "relational_expression" ) )   // Dart: the operator is a named relational_operator child
    {
        return isOrder( nodeTextOf( firstChildOfType( c, "relational_operator" ), src ) );
    }
    if( kindIs( t, "comparison_operator" ) || kindIs( t, "comparison_expression" ) )   // Python, Kotlin: the operators are anonymous children
    {
        const std::uint32_t kids = ts_node_child_count( c );
        for( std::uint32_t i = 0; i < kids; ++i )
        {
            const TSNode k = ts_node_child( c, i );
            if( !ts_node_is_named( k ) && isOrder( ts_node_type( k ) ) )
            {
                return true;
            }
        }
    }
    return false;
}
// Kotlin's `while (c)` holds the condition as a plain child beside the control_structure_body, and `when (s)` its subject in a
// when_subject: the first named child that is neither (only Kotlin has control_structure_body and when_subject). A
// `do { } while (c)` reads its condition after the body, from steer_noteNode.
inline TSNode steer_kotlinCondition( TSNode branch ) noexcept
{
    const char* t = ts_node_type( branch );
    if( kindIs( t, "when_expression" ) )
    {
        return firstChildOfType( branch, "when_subject" );
    }
    if( !kindIs( t, "while_statement" ) )
    {
        return TSNode{};
    }
    const std::uint32_t kids = ts_node_named_child_count( branch );
    for( std::uint32_t i = 0; i < kids; ++i )
    {
        const TSNode c = ts_node_named_child( branch, i );
        if( !kindIs( ts_node_type( c ), "control_structure_body" ) )
        {
            return c;
        }
    }
    return TSNode{};
}
// Dart's if holds its condition as the children before `consequence:`, under no field and side by side (`accept`, then the selector
// holding its arguments) (#873).
inline void steer_dartIfCondition( CcAccum& acc, TSNode branch, std::string_view src )
{
    const TSNode consequence = fieldChild( branch, NodeField::Consequence );
    if( ts_node_is_null( consequence ) || !kindIs( ts_node_type( branch ), "if_statement" ) )
    {
        return;
    }
    for( TSNode c = ts_node_named_child( branch, 0 ); !ts_node_is_null( c ) && !ts_node_eq( c, consequence ); c = ts_node_next_named_sibling( c ) )
    {
        steer_readCondition( acc, c, src );
    }
}
// Swift: each comma-separated clause of an if / while condition is its own `condition` child, and a switch holds its subject in `expr`.
// The clauses are read in source order. A name an earlier clause binds (`if let seen = maybe, seen`, `if case let (seen, n) = p, seen`)
// is that binding, not the outer local, and the binding's own patterns are no reads. The name hides the outer local from the comma that
// ends its clause: in `if let seen = Optional(seen), seen` the value reads the outer one. That comma has no field; a tuple pattern's has.
inline void steer_swiftCondition( CcAccum& acc, TSNode branch, std::string_view src )
{
    std::vector<std::string_view> bound;   // allocates only when a clause binds a name
    std::vector<std::string_view> fresh;   // the names of the clause being read, not hiding anything yet
    bool                          binds = false;   // a `let` / `var` came first: the patterns after it bind
    ChildCursor                   cursor( branch );
    forEachChild( branch, cursor.cur, [ & ]( TSNode c ) {
        const char* field = ts_tree_cursor_current_field_name( &cursor.cur );
        const char* ct    = ts_node_type( c );
        if( !ts_node_is_named( c ) )
        {
            if( field == nullptr && kindIs( ct, "," ) )
            {
                bound.insert( bound.end(), fresh.begin(), fresh.end() );
                fresh.clear();
            }
            return true;
        }
        if( field != nullptr && kindIs( field, "bound_identifier" ) )
        {
            fresh.push_back( nodeTextOf( c, src ) );
        }
        else if( field == nullptr || ( !kindIs( field, "condition" ) && !kindIs( field, "expr" ) ) )
        {
            return true;
        }
        else if( kindIs( ct, "value_binding_pattern" ) )
        {
            binds = true;
        }
        else if( kindIs( ct, "pattern" ) )
        {
            steer_swiftPatternNames( c, binds, [ & ]( TSNode name ) { fresh.push_back( nodeTextOf( name, src ) ); } );
        }
        else
        {
            steer_readCondition( acc, c, src, bound );
            binds = false;
        }
        return true;
    } );
}
inline void steer_noteCondition( CcAccum& acc, TSNode branch, std::string_view src )
{
    if( !acc.steerOn || !acc.anyRewritten )
    {
        return;   // not a steering walk, or nothing written since its declaration yet: no read can be far from a rewrite
    }
    if( acc.steerDecl == SteerDecl::Swift )
    {
        steer_swiftCondition( acc, branch, src );
        return;
    }
    TSNode cond = fieldChild( branch, NodeField::Condition );
    if( ts_node_is_null( cond ) )
    {
        cond = fieldChild( branch, NodeField::Value );   // JS/TS switch, Go expression switch
    }
    if( ts_node_is_null( cond ) )
    {
        cond = steer_kotlinCondition( branch );   // Kotlin while / when: no field (#873)
    }
    if( acc.steerDart && ts_node_is_null( cond ) )
    {
        steer_dartIfCondition( acc, branch, src );   // Dart's if: no field (#873)
    }
    if( !ts_node_is_null( cond ) )
    {
        steer_readCondition( acc, cond, src );
    }
}
// Dart's shapes in a condition, whose parts sit side by side: `accept(seen)` is a name and then a selector holding its arguments.
// True when `c` was one of them; the parts of it that are read are pushed. A callee is no local, a member name (`.isEmpty`), an
// index (`[i]`) and an argument's label are no reads, and a closure's body is not this condition's.
inline bool steer_dartRead( TSNode c, const char* t, rw::SmallVec<TSNode, 64>& stack )
{
    if( kindIs( t, "identifier" ) )
    {
        const TSNode next = steer_dartNext( c );
        return !ts_node_is_null( next ) && kindIs( ts_node_type( next ), "selector" ) && !ts_node_is_null( firstChildOfType( next, "argument_part" ) );
    }
    if( kindIs( t, "selector" ) )
    {
        if( const TSNode arguments = firstChildOfType( c, "argument_part" ); !ts_node_is_null( arguments ) )
        {
            stack.push_back( arguments );
        }
        return true;
    }
    if( kindIs( t, "named_argument" ) )   // `accept(value: hits.isEven)`: a label, `hits`, `.isEven`
    {
        for( std::uint32_t i = ts_node_named_child_count( c ); i > 0; --i )
        {
            if( const TSNode part = ts_node_named_child( c, i - 1 ); !kindIs( ts_node_type( part ), "label" ) )
            {
                stack.push_back( part );
            }
        }
        return true;
    }
    return kindIs( t, "function_expression" ) && !ts_node_is_null( firstChildOfType( c, "function_expression_body" ) );
}

// Every pending node is kept: 64 inline slots, the heap past them. A fixed array of 64 dropped the first arguments of a
// 70-argument call, so a flag passed first was not read and the same flag passed last was (CodeRabbit on #1052).
// `hidden`: names an earlier Swift clause binds, which are no reads of an outer local (steer_swiftCondition).
inline void steer_readCondition( CcAccum& acc, TSNode cond, std::string_view src, std::span<const std::string_view> hidden )
{
    rw::SmallVec<TSNode, 64> stack;
    stack.push_back( cond );
    while( !stack.empty() )
    {
        const TSNode c = stack.back();
        stack.pop_back();
        const char*  t = ts_node_type( c );
        if( acc.steerDart && steer_dartRead( c, t, stack ) )
        {
            continue;
        }
        if( std::ranges::contains( kSteerNameKinds, std::string_view( t ) ) )
        {
            const std::string_view name = nodeTextOf( c, src );
            CcAccum::SteerSlot*    slot = std::ranges::contains( hidden, name ) ? nullptr : steer_find( acc, name, ts_node_start_byte( c ) );
            if( slot != nullptr && slot->prim && slot->rewritten && !slot->steered && acc.stmt - slot->lastWrite >= kSteerStmts )
            {
                slot->steered = true;
                ++acc.steered;
                if( acc.detail != nullptr )
                {
                    acc.detail->steer.push_back( { std::string( slot->name ), slot->lastWriteRow, ts_node_start_point( c ).row + 1u } );
                }
            }
            continue;
        }
        // Swift parses xs[i] as a call with bracketed arguments. Its index and a call's argument label are not decisions.
        if( acc.steerDecl == SteerDecl::Swift
            && ( kindIs( t, "value_argument_label" ) || ( kindIs( t, "value_arguments" ) && nodeTextOf( c, src ).starts_with( "[" ) ) ) )
        {
            continue;
        }
        if( steer_isOrderComparison( c, t, src ) )
        {
            continue;   // a bound, not a decision (steer_isOrderComparison)
        }
        if( kindIs( t, "variable_declaration" ) && kindIs( ts_node_type( parentOf( c ) ), "when_subject" ) )
        {
            continue;   // Kotlin `when (val a = …)`: the binding's name is no read (its value is the when_subject's next child)
        }
        // a member access reads its OBJECT only (Python `self.done`, Java `this.done`, C# `x.Done`); a call's callee is no local; a
        // subscript reads its container only (the index is a position)
        TSNode only = TSNode{};
        if( tangle_isSubscript( t ) )
        {
            only = ts_node_named_child_count( c ) > 0 ? ts_node_named_child( c, 0 ) : TSNode{};
        }
        else if( kindIs( t, "attribute" ) || kindIs( t, "field_access" ) )
        {
            only = fieldChild( c, NodeField::Object );
        }
        else if( kindIs( t, "member_access_expression" ) )
        {
            only = fieldChild( c, NodeField::Expression );
        }
        else if( kindIs( t, "dot_index_expression" ) || kindIs( t, "method_index_expression" ) || kindIs( t, "navigation_expression" ) )
        {
            only = ts_node_named_child_count( c ) > 0 ? ts_node_named_child( c, 0 ) : TSNode{};   // Lua `t.f`, `t:m`, Kotlin `x.f`: the object
        }
        else if( kindIs( t, "call_expression" ) || kindIs( t, "call" ) || kindIs( t, "method_invocation" ) || kindIs( t, "invocation_expression" )
                 || kindIs( t, "function_call" ) )
        {
            only = fieldChild( c, NodeField::Arguments );
            if( ts_node_is_null( only ) )
            {
                only = firstChildOfType( c, "call_suffix" );   // Kotlin names no field: the suffix holds the arguments
            }
        }
        else if( kindIs( t, "lambda_expression" ) || kindIs( t, "lambda" ) || kindIs( t, "arrow_function" ) || kindIs( t, "closure_expression" )
                 || kindIs( t, "lambda_literal" ) )
        {
            continue;
        }
        else if( kindIs( t, "value_argument" ) && !ts_node_is_null( firstChildOfType( c, "=" ) ) )
        {
            only = ts_node_named_child( c, ts_node_named_child_count( c ) - 1u );   // Kotlin `f(a = v)`: the label is no read, `v` is
        }
        if( !ts_node_is_null( only ) )
        {
            stack.push_back( only );
            continue;
        }
        const std::uint32_t kids = ts_node_named_child_count( c );
        for( std::uint32_t i = kids; i > 0; --i )
        {
            stack.push_back( ts_node_named_child( c, i - 1 ) );
        }
    }
}

// ═══ essential complexity ev(G) — the syntactic single-exit reduction (the essential-complexity design note) ═══
//
// THE RULE (§2.2, reference-verified — see test/essentialcxcheck.sh's reconciliation header): a jump marks
// irreducible every control construct STRICTLY BETWEEN it and its target construct; irreducibility then
// propagates OUTWARD to the function root (stopping at closure/nested-fn boundaries); a marked switch head
// contributes every arm. ev = 1 + Σ (own cx decision weight of every marked construct). Weights are
// EXACTLY `isNamed && isDecisionType(t) && !cc_isDefaultArm` — one weight-1 arena node per cyclo-counted decision node and
// never more — which is what makes ev <= cx structural rather than hoped for (boolean operators add to
// cyclo but never enter the arena, widening the gap only in the safe direction).
//
// THE FLOOR RULE (§6, load-bearing): an unrecognised jump node type, or an unresolvable target, marks
// NOTHING. Never mark speculatively. Every failure mode — a noreturn call, a macro-hidden return, a label
// this scan cannot find, a grammar shape not in the tables below — therefore lands in the UNDER-counting
// direction, so emitted ev <= true ev(G) always, which is what lets serialize.h stamp ev_floor="1".
//
// DATA STRUCTURE (§2.3, G2): a parent-index arena, not a CFG — POD nodes, 32-bit handles, no edges, no
// graph library. Pre-order guarantees parent index < child index, which the propagation pass exploits.
enum class CtrlKind : std::uint8_t { Loop, Switch, Case, Branch, Try, Catch, Fn, Block, Labelled };
struct CtrlNode
{
    std::uint32_t parent;   // arena index of the innermost enclosing construct; kNoCtrl at function root
    std::uint16_t weight;   // this construct's OWN cx decision weight (isDecisionType), see above
    std::uint8_t  kind;     // CtrlKind
    std::uint8_t  marked;   // 0/1 — in the irreducible residue
};
static_assert( sizeof( CtrlNode ) == 8, "CtrlNode is the ev arena's hot element — keep it POD and tight" );
inline constexpr std::uint32_t kNoCtrl = 0xFFFFFFFFu;

// EvWhyTag indices MUST track model.h's kEvWhyTagTable declaration order — the table is the single
// source of the public spellings; these are the write-side indices.
enum class EvWhyTag : std::uint8_t { GuardReturn = 0, LoopEscape, SwitchEscape, Goto, LabelledJump, BackEdge, Fallthrough, MultiEntry };
// kEvWhyTagCount (model.h) is spelled 8 by hand and sizes EvCtx::why below, which is indexed by an EvWhyTag: a tag
// appended here without raising it would be a write past the array's end. Proven exact at compile time.
static_assert( enumCountIsExact<EvWhyTag, kEvWhyTagCount>(), "kEvWhyTagCount must equal the EvWhyTag count — raise it with the append" );

// Everything the walk accumulates for one def's ev. Vectors are constructed per complexityOf call and
// reserve small — the same per-def allocation posture as cc_walk's own frame stack/kids (A4-F25: NOT
// noexcept; bad_alloc propagates to the per-file degrade catch).
struct EvCtx
{
    std::vector<CtrlNode> arena;
    struct LabelDef     { std::uint32_t ctrl; std::string name; };            // label -> its construct's arena index
    struct PendingJump  { std::uint32_t ctrl; std::uint8_t tag; std::string label; };   // gotos + labelled jumps, resolved post-walk
    std::vector<LabelDef>    labels;
    std::vector<PendingJump> pending;
    std::uint32_t            why[ kEvWhyTagCount ] = {};
};

// jump-target kind masks for ev_findTarget
enum : std::uint8_t { kEvTgtLoop = 1, kEvTgtSwitch = 2, kEvTgtBlock = 4, kEvTgtTry = 8, kEvTgtFn = 16 };

// source text of the first child with one of the given node types ("" when absent). Jump statements are
// grammar-bounded shapes (a keyword + at most a label/expression), so the indexed child form is right here
// (see the O(children) note above collectChildren — this is a bounded-shape scan, not an unbounded walk).
inline std::string_view ev_childText( TSNode n, std::string_view src, std::initializer_list<const char*> types ) noexcept
{
    const std::uint32_t childCount = ts_node_child_count( n );
    for( std::uint32_t ci = 0; ci < childCount; ++ci )
    {
        const TSNode child = ts_node_child( n, ci );
        const char*  ct    = ts_node_type( child );
        for( const char* want : types )
        {
            if( std::strcmp( ct, want ) == 0 )
            {
                const std::uint32_t a = ts_node_start_byte( child ), b = ts_node_end_byte( child );
                if( b <= src.size() && b > a )
                {
                    return src.substr( a, b - a );
                }
            }
        }
    }
    return {};
}

// does the node carry a direct child with this exact spelling? ChildScope::AnonOnly: only an ANONYMOUS (keyword) child counts.
enum class ChildScope : std::uint8_t { AnonOnly, Any };
inline bool ev_hasChildSpelled( TSNode n, std::string_view src, std::string_view keyword, ChildScope scope ) noexcept
{
    const std::uint32_t childCount = ts_node_child_count( n );
    for( std::uint32_t ci = 0; ci < childCount; ++ci )
    {
        const TSNode child = ts_node_child( n, ci );
        if( scope == ChildScope::AnonOnly && ts_node_is_named( child ) )
        {
            continue;
        }
        const std::uint32_t a = ts_node_start_byte( child ), b = ts_node_end_byte( child );
        if( b <= src.size() && b - a == keyword.size() && src.substr( a, b - a ) == keyword )
        {
            return true;
        }
    }
    return false;
}
// does the node carry an ANONYMOUS keyword child with this exact spelling? (C# `goto case 1;` /
// `yield break;` — the discriminating token is unnamed, so type-based lookup cannot see it.)
inline bool ev_hasAnonKeyword( TSNode n, std::string_view src, std::string_view keyword ) noexcept
{
    return ev_hasChildSpelled( n, src, keyword, ChildScope::AnonOnly );
}

// McCabe counts DECISIONS: a switch over N case labels and a `default:` has N+1 paths and N decisions, so the default
// arm adds none. A C-family `case_statement` and a C# `switch_section` are one node for both spellings; the default
// one carries the anonymous `default` token among its direct children (its statements are named children, so a
// `default` inside them is never seen here). A section that holds `case 1:` and `default:` together IS the default
// path. Other grammars spell the default arm as its own node (`default_case`, `switch_default`, PHP's
// `default_statement`), which isDecisionType never names.
//
// CX-PARITY widened it to every grammar whose default arm is an ordinary arm node (the rule lives beside isDecisionType):
//   * Java: a switch_block_statement_group / switch_rule whose switch_label holds `default` (`case null, default ->` too);
//   * Swift: a switch_entry carrying `default_keyword`; Kotlin: a when_entry opened by `else`;
//   * Rust match_arm, Python case_clause, C# switch_expression_arm: a WILDCARD-ONLY arm — the leading pattern is exactly
//     `_` and no guard follows (`_ if a =>` / `case _ if a:` / `_ when a =>` can fail and fall through, so they count).
// And one non-arm: a Python match GUARD's `if_clause` (`case p if g:`) shares its node kind with the comprehension filter
// isDecisionType counts, but a guard is part of its arm (Rust/C#/Swift guards are not separate nodes and never counted).
inline bool cc_isWildcardOnlyArm( TSNode n, std::string_view src ) noexcept
{
    // Bounded-shape read (an arm's first two named children; the indexed form is O(1)-ish at index 0/1): `_` then no guard.
    if( nodeTextOf( ts_node_named_child( n, 0 ), src ) != "_" )
    {
        return false;
    }
    const TSNode next = ts_node_named_child( n, 1 );
    return ts_node_is_null( next ) || !( kindIs( ts_node_type( next ), "if_clause" ) || kindIs( ts_node_type( next ), "when_clause" ) );
}
inline bool cc_javaArmHasDefaultLabel( TSNode n, std::string_view src ) noexcept
{
    // The labels lead the group; stop at the first statement so a long arm body is never scanned.
    const std::uint32_t named = ts_node_named_child_count( n );
    for( std::uint32_t i = 0; i < named; ++i )
    {
        const TSNode child = ts_node_named_child( n, i );
        if( !kindIs( ts_node_type( child ), "switch_label" ) )
        {
            return false;
        }
        // ChildScope::Any: a `case null, default ->` label spells its `default` as a child the grammar does not give as the
        // anonymous keyword, so the label is read by its text.
        if( ev_hasChildSpelled( child, src, "default", ChildScope::Any ) )
        {
            return true;
        }
    }
    return false;
}
inline bool cc_isDefaultArm( TSNode n, const char* t, std::string_view src ) noexcept
{
    if( kindIs( t, "case_statement" ) || kindIs( t, "switch_section" ) )
    {
        return ev_hasAnonKeyword( n, src, "default" );
    }
    if( kindIs( t, "switch_block_statement_group" ) || kindIs( t, "switch_rule" ) )
    {
        return cc_javaArmHasDefaultLabel( n, src );
    }
    if( kindIs( t, "switch_entry" ) )
    {
        return !ts_node_is_null( firstChildOfType( n, "default_keyword" ) );
    }
    if( kindIs( t, "when_entry" ) )
    {
        return ev_hasAnonKeyword( n, src, "else" );
    }
    if( kindIs( t, "match_arm" ) || kindIs( t, "case_clause" ) || kindIs( t, "switch_expression_arm" ) )
    {
        return cc_isWildcardOnlyArm( n, src );
    }
    if( kindIs( t, "if_clause" ) )   // Python only (no other vendored grammar has an if_clause node)
    {
        const TSNode prev = ts_node_prev_named_sibling( n );
        return !ts_node_is_null( prev ) && kindIs( ts_node_type( prev ), "case_pattern" );
    }
    return false;
}

// one label spelling across the grammars: Rust labels carry a leading tick (`'outer`), Swift statement
// labels a trailing colon (`outer:`); the jump side and the definition side must agree byte-for-byte.
inline std::string_view ev_normalizeLabel( std::string_view label ) noexcept
{
    if( !label.empty() && label.front() == '\'' ) { label.remove_prefix( 1 ); }
    if( !label.empty() && label.back() == ':' )   { label.remove_suffix( 1 ); }
    return label;
}

// nearest enclosing construct of an allowed kind, walking parent links. A Fn node is a hard boundary:
// return-family jumps may TARGET it (kEvTgtFn), everything else fails there — a break can never leave a
// closure, so resolving past one would mark constructs the jump provably does not cross (floor rule).
// Returns kNoCtrl for "function root" when the mask includes kEvTgtFn, and for FAILURE otherwise — the
// callers' masks make the two cases unambiguous per jump family.
inline std::uint32_t ev_findTarget( const EvCtx& ctx, std::uint32_t from, std::uint8_t mask ) noexcept
{
    for( std::uint32_t i = from; i != kNoCtrl; i = ctx.arena[i].parent )
    {
        const CtrlKind k = CtrlKind( ctx.arena[i].kind );
        if( k == CtrlKind::Fn )
        {
            return ( mask & kEvTgtFn ) ? i : kNoCtrl;
        }
        if( ( ( mask & kEvTgtLoop ) && k == CtrlKind::Loop ) || ( ( mask & kEvTgtSwitch ) && k == CtrlKind::Switch )
            || ( ( mask & kEvTgtBlock ) && k == CtrlKind::Block ) || ( ( mask & kEvTgtTry ) && k == CtrlKind::Try ) )
        {
            return i;
        }
    }
    return kNoCtrl;   // reached the function root
}

// a throw's target: the nearest enclosing try — but a try whose chain we enter THROUGH its own catch
// clause is not a landing site (a rethrow propagates outward), so a Catch on the chain skips the next Try.
inline std::uint32_t ev_findThrowTarget( const EvCtx& ctx, std::uint32_t from ) noexcept
{
    bool skipOwnTry = false;
    for( std::uint32_t i = from; i != kNoCtrl; i = ctx.arena[i].parent )
    {
        const CtrlKind k = CtrlKind( ctx.arena[i].kind );
        if( k == CtrlKind::Fn )
        {
            return i;
        }
        if( k == CtrlKind::Catch )
        {
            skipOwnTry = true;
        }
        else if( k == CtrlKind::Try )
        {
            if( skipOwnTry ) { skipOwnTry = false; }
            else             { return i; }
        }
    }
    return kNoCtrl;   // function root — an uncaught throw is a guard-shaped exit
}

// mark every construct STRICTLY BETWEEN `from` and `target` (exclusive). A Case arm that is the target's
// own DIRECT arm is the jump's normal exit (design §2.2 row 1 — `case 1: … break;` is structured) and is
// skipped when excludeDirectArm. Returns whether this jump CONTRIBUTES to ev_why: it must have crossed a
// construct that actually raises ev — one carrying decision weight, or a switch head (whose arms then
// complete). A weight-0 transparent wrapper alone (a goto label around the tail return, a bare Try) does
// not make a jump a contributor — the tag counts must explain a RAISED ev, not narrate the walk.
// Already-marked nodes still count — two breaks under one if are two contributing jumps, not one.
// A Case arm counts whatever its weight: a marked arm keeps its switch in the residue, and a default arm carries weight 0
// (cc_isDefaultArm) — `default: goto case 1;` raised ev with no tag before this rule.
inline bool ev_raisesWhenMarked( const CtrlNode& c ) noexcept
{
    return c.weight > 0 || CtrlKind( c.kind ) == CtrlKind::Switch || CtrlKind( c.kind ) == CtrlKind::Case;
}
inline bool ev_markBetween( EvCtx& ctx, std::uint32_t from, std::uint32_t target, bool excludeDirectArm ) noexcept
{
    bool contributed = false;
    for( std::uint32_t i = from; i != target && i != kNoCtrl; i = ctx.arena[i].parent )
    {
        if( excludeDirectArm && CtrlKind( ctx.arena[i].kind ) == CtrlKind::Case && ctx.arena[i].parent == target )
        {
            continue;
        }
        ctx.arena[i].marked = 1;
        if( ev_raisesWhenMarked( ctx.arena[i] ) )
        {
            contributed = true;
        }
    }
    return contributed;
}

inline void ev_countWhy( EvCtx& ctx, EvWhyTag tag ) noexcept
{
    ++ctx.why[ std::size_t( tag ) ];
}

// Is `t` a FUNCTION node — named or anonymous, in any grammar — whose body is a scope of its own? The ev arena's jump
// barrier and the function-local def scope (ingest_names.h enclosingFunctionScope) read the SAME list, so the two can
// never disagree about where a function starts. A miss here is the ONE table error that would OVER-count ev (a
// return inside an unrecognised closure shape would mark the outer function's constructs), which is why this list
// errs wide and every entry was probe-verified. Only ever handed NAMED node kinds by its callers where a spelling
// doubles as an anonymous keyword token (`lambda`, `method`): an ancestor is never a leaf token.
inline bool isFunctionBoundaryKind( const char* t ) noexcept
{
    return kindIs( t, "lambda_expression" )   || kindIs( t, "lambda" )
        || kindIs( t, "closure_expression" )  || kindIs( t, "function_definition" )
        || kindIs( t, "function_declaration" ) || kindIs( t, "function_expression" )
        || kindIs( t, "arrow_function" )      || kindIs( t, "generator_function" )
        || kindIs( t, "generator_function_declaration" ) || kindIs( t, "method_definition" )
        || kindIs( t, "method_declaration" )  || kindIs( t, "func_literal" )
        || kindIs( t, "function_item" )       || kindIs( t, "lambda_literal" )
        || kindIs( t, "local_function_statement" ) || kindIs( t, "anonymous_method_expression" )
        || kindIs( t, "method" )              || kindIs( t, "singleton_method" );
}

// is `t` a control construct the arena tracks, and of what kind? Lang-gated where node-type spellings
// collide across grammars (Swift's `do_statement` is a try, the C family's a loop; Ruby's bare-word kinds
// double as anonymous keyword tokens elsewhere — the caller's isNamed gate recovers them, exactly as
// cc_isNestingControl's note explains). Node-type spellings verified against the VENDORED grammars via
// real parses (--match probes per language), not assumed — the ln_extractDeclaratorIdentifiers discipline.
inline bool ev_ctrlKindFor( const char* t, Lang lang, CtrlKind& kindOut ) noexcept
{
    // branches
    if(    kindIs( t, "if_statement" )        || kindIs( t, "if_expression" )
        || kindIs( t, "conditional_expression" ) || kindIs( t, "ternary_expression" )
        || kindIs( t, "guard_statement" )     || kindIs( t, "conditional" )
        || kindIs( t, "elif_clause" )         || kindIs( t, "else_clause" )
        || kindIs( t, "elsif" )               || kindIs( t, "if" )
        || kindIs( t, "unless" )              || kindIs( t, "if_modifier" )
        || kindIs( t, "unless_modifier" ) )
    {
        kindOut = CtrlKind::Branch;
        return true;
    }
    // loops (Swift's do_statement is a TRY handled below; Lua's is a plain scope block)
    if(    kindIs( t, "for_statement" )       || kindIs( t, "enhanced_for_statement" )       || kindIs( t, "for_range_loop" )
        || kindIs( t, "for_in_statement" )    || kindIs( t, "for_expression" )
        || kindIs( t, "while_statement" )     || kindIs( t, "while_expression" )
        || kindIs( t, "loop_expression" )     || kindIs( t, "foreach_statement" )
        || kindIs( t, "repeat_while_statement" ) || kindIs( t, "repeat_statement" )
        || ( kindIs( t, "do_statement" ) && lang != Lang::Swift && lang != Lang::Lua )
        || kindIs( t, "while" )               || kindIs( t, "until" )
        || kindIs( t, "for" )                 || kindIs( t, "while_modifier" )
        || kindIs( t, "until_modifier" ) )
    {
        kindOut = CtrlKind::Loop;
        return true;
    }
    // switch/match heads (weight 0 — the arms carry the decisions, as in cx)
    if(    kindIs( t, "switch_statement" )    || kindIs( t, "switch_expression" )
        || kindIs( t, "match_expression" )    || kindIs( t, "match_statement" )
        || kindIs( t, "expression_switch_statement" ) || kindIs( t, "type_switch_statement" )
        || kindIs( t, "select_statement" )    || kindIs( t, "case" )
        || kindIs( t, "case_match" ) )
    {
        kindOut = CtrlKind::Switch;
        return true;
    }
    // arms
    if(    kindIs( t, "case_statement" )      || kindIs( t, "switch_section" )
        || kindIs( t, "switch_expression_arm" ) || kindIs( t, "match_arm" )
        || kindIs( t, "expression_case" )     || kindIs( t, "communication_case" )
        || kindIs( t, "default_case" )        || kindIs( t, "type_case" )
        || kindIs( t, "case_clause" )         || kindIs( t, "switch_entry" )
        || kindIs( t, "switch_rule" )         || kindIs( t, "switch_block_statement_group" )
        || kindIs( t, "when" )                || kindIs( t, "in_clause" )
        || kindIs( t, "switch_case" )         || kindIs( t, "switch_default" ) )   // TS/JS arms (CX-PARITY: weighted like every arm)
    {
        kindOut = CtrlKind::Case;
        return true;
    }
    // try / catch (Swift spells try as do_statement + catch_block)
    if(    kindIs( t, "try_statement" )       || kindIs( t, "try_with_resources_statement" )
        || kindIs( t, "begin" )               || ( kindIs( t, "do_statement" ) && lang == Lang::Swift ) )
    {
        kindOut = CtrlKind::Try;
        return true;
    }
    if(    kindIs( t, "catch_clause" )        || kindIs( t, "except_clause" )
        || kindIs( t, "catch_block" )         || kindIs( t, "rescue" ) )
    {
        kindOut = CtrlKind::Catch;
        return true;
    }
    // function boundaries — the jump barrier (isFunctionBoundaryKind, above).
    if( isFunctionBoundaryKind( t ) )
    {
        kindOut = CtrlKind::Fn;
        return true;
    }
    // Ruby blocks — a jump scope of their own (`each do … next end`: next is the block's normal exit);
    // lang-gated because Go/Java/C# spell their PLAIN braces "block", which must stay out of the arena.
    if( lang == Lang::Ruby && ( kindIs( t, "block" ) || kindIs( t, "do_block" ) ) )
    {
        kindOut = CtrlKind::Block;
        return true;
    }
    if( kindIs( t, "labeled_statement" ) )
    {
        kindOut = CtrlKind::Labelled;
        return true;
    }
    return false;
}

// append one arena node; registers labels (labeled_statement wrappers; Rust/Swift loops carrying their
// own label child) and fires the §2.6 multi-entry detection for displaced arms. Returns the new index.
inline std::uint32_t ev_appendCtrl( EvCtx& ctx, TSNode n, CtrlKind kind, std::uint16_t weight, std::uint32_t parentIdx, Lang lang, std::string_view src )
{
    const std::uint32_t newIdx = std::uint32_t( ctx.arena.size() );
    ctx.arena.push_back( CtrlNode{ parentIdx, weight, std::uint8_t( kind ), 0 } );
    if( kind == CtrlKind::Labelled )
    {
        const std::string_view label = ev_normalizeLabel( ev_childText( n, src, { "statement_identifier", "label_name", "identifier" } ) );
        if( !label.empty() )
        {
            ctx.labels.push_back( { newIdx, std::string( label ) } );
        }
    }
    else if( ( kind == CtrlKind::Loop || kind == CtrlKind::Switch ) && ( lang == Lang::Rust || lang == Lang::Swift ) )
    {
        // Rust: `'outer: loop { … }` — the label is a child of the loop expression itself.
        // Swift: `outer: for … { … }` — a statement_label child, colon included.
        const std::string_view label = ev_normalizeLabel( ev_childText( n, src, { "label", "statement_label" } ) );
        if( !label.empty() )
        {
            ctx.labels.push_back( { newIdx, std::string( label ) } );
        }
    }
    if( kind == CtrlKind::Case && parentIdx != kNoCtrl )
    {
        const CtrlKind parentKind = CtrlKind( ctx.arena[ parentIdx ].kind );
        if( parentKind != CtrlKind::Switch && parentKind != CtrlKind::Case )
        {
            // §2.6 — a case label displaced under a loop/branch between it and its switch (Duff's device):
            // a REAL multi-entry region the single-entry theorem excludes everywhere else. Mark the arm;
            // outward propagation then keeps the displacing construct, the switch, and every sibling arm.
            ctx.arena[ newIdx ].marked = 1;
            ev_countWhy( ctx, EvWhyTag::MultiEntry );
        }
    }
    return newIdx;
}

// note one visited node for ev: either it opens a control construct (-> new arena node, returned as the
// children's ctrl) or it is a jump (-> resolve or defer). Anything else returns parentIdx unchanged.
// Caller guarantees isNamed (anonymous keyword tokens must never look like Ruby's bare-word nodes).
inline std::uint32_t ev_noteNode( EvCtx& ctx, TSNode n, const char* t, std::uint32_t parentIdx, Lang lang, std::string_view src )
{
    CtrlKind kind;
    if( ev_ctrlKindFor( t, lang, kind ) )
    {
        return ev_appendCtrl( ctx, n, kind, std::uint16_t( isDecisionType( t, lang ) && !cc_isDefaultArm( n, t, src ) ? 1 : 0 ), parentIdx, lang, src );
    }

    // ── jumps. Every rule below: resolve the target (ancestors only — the arena already holds them in a
    //    pre-order walk), mark strictly between, count the tag iff the chain was non-empty. Unresolvable
    //    (or unrecognised) ⇒ mark nothing — the floor rule.
    const bool isRuby = ( lang == Lang::Ruby );

    // return-family: target = nearest closure boundary, else the function root. Ruby `return` passes
    // THROUGH blocks (a non-local method return), which kEvTgtFn-only masks give for free.
    const auto noteReturn = [ & ]()
    {
        if( ev_markBetween( ctx, parentIdx, ev_findTarget( ctx, parentIdx, kEvTgtFn ), false ) )
        {
            ev_countWhy( ctx, EvWhyTag::GuardReturn );
        }
    };
    const auto noteThrow = [ & ]()
    {
        if( ev_markBetween( ctx, parentIdx, ev_findThrowTarget( ctx, parentIdx ), false ) )
        {
            ev_countWhy( ctx, EvWhyTag::GuardReturn );
        }
    };
    // break/continue-family: `armExit` = an arm-tail break is the target's normal exit (row 1).
    const auto noteEscape = [ & ]( std::uint8_t mask, bool armExit )
    {
        const std::uint32_t target = ev_findTarget( ctx, parentIdx, mask );
        if( target == kNoCtrl )
        {
            return;   // no such construct below the closure boundary — never mark speculatively
        }
        if( ev_markBetween( ctx, parentIdx, target, armExit ) )
        {
            ev_countWhy( ctx, CtrlKind( ctx.arena[ target ].kind ) == CtrlKind::Switch ? EvWhyTag::SwitchEscape : EvWhyTag::LoopEscape );
        }
    };

    if( kindIs( t, "return_statement" ) || kindIs( t, "return_expression" )
        || kindIs( t, "co_return_statement" ) || ( isRuby && kindIs( t, "return" ) ) )
    {
        noteReturn();
    }
    else if( kindIs( t, "throw_statement" ) || kindIs( t, "raise_statement" ) )
    {
        noteThrow();
    }
    else if( kindIs( t, "break_statement" ) || kindIs( t, "continue_statement" ) )
    {
        const bool             isBreak = ( t[0] == 'b' );
        const std::string_view label   = ev_normalizeLabel( ev_childText( n, src, { "statement_identifier", "label_name", "identifier" } ) );
        if( !label.empty() )
        {
            ctx.pending.push_back( { parentIdx, std::uint8_t( EvWhyTag::LabelledJump ), std::string( label ) } );
        }
        else
        {
            // Python's match does not capture break (§3.1's easily-missed case) — its head is in the arena
            // as a Switch for structure, but a Python break resolves past it to the loop.
            const std::uint8_t mask = isBreak ? std::uint8_t( lang == Lang::Python ? kEvTgtLoop : ( kEvTgtLoop | kEvTgtSwitch ) )
                                              : std::uint8_t( kEvTgtLoop );
            noteEscape( mask, isBreak );
        }
    }
    else if( kindIs( t, "break_expression" ) || kindIs( t, "continue_expression" ) )
    {
        // Rust: `break 'label` / `continue 'label` carry a label child; a bare break targets the loop only.
        const std::string_view label = ev_normalizeLabel( ev_childText( n, src, { "label", "loop_label" } ) );
        if( !label.empty() )
        {
            ctx.pending.push_back( { parentIdx, std::uint8_t( EvWhyTag::LabelledJump ), std::string( label ) } );
        }
        else
        {
            noteEscape( kEvTgtLoop, t[0] == 'b' );
        }
    }
    else if( isRuby && ( kindIs( t, "break" ) || kindIs( t, "next" ) ) )
    {
        noteEscape( kEvTgtLoop | kEvTgtBlock, false );
    }
    else if( isRuby && ( kindIs( t, "redo" ) || kindIs( t, "retry" ) ) )
    {
        // genuine back edges outside every prime (§3.1): mark the chain AND the target construct itself —
        // even a redo sitting directly in the loop body makes that loop a hand-rolled goto shape.
        const std::uint32_t target = ev_findTarget( ctx, parentIdx, std::uint8_t( t[2] == 'd' ? ( kEvTgtLoop | kEvTgtBlock ) : kEvTgtTry ) );
        if( target != kNoCtrl )
        {
            ev_markBetween( ctx, parentIdx, target, false );
            ctx.arena[ target ].marked = 1;
            ev_countWhy( ctx, EvWhyTag::BackEdge );
        }
    }
    else if( kindIs( t, "goto_statement" ) )
    {
        if( lang == Lang::CSharp && ( ev_hasAnonKeyword( n, src, "case" ) || ev_hasAnonKeyword( n, src, "default" ) ) )
        {
            // C# `goto case L;` / `goto default;` — an explicit intra-switch goto: target the enclosing
            // switch WITHOUT the arm-exit grace (jumping INTO another arm is never a normal exit).
            const std::uint32_t target = ev_findTarget( ctx, parentIdx, kEvTgtSwitch );
            if( target != kNoCtrl && ev_markBetween( ctx, parentIdx, target, false ) )
            {
                ev_countWhy( ctx, EvWhyTag::Goto );
            }
        }
        else
        {
            const std::string_view label = ev_normalizeLabel( ev_childText( n, src, { "statement_identifier", "label_name", "identifier" } ) );
            if( !label.empty() )
            {
                ctx.pending.push_back( { parentIdx, std::uint8_t( EvWhyTag::Goto ), std::string( label ) } );
            }
        }
    }
    else if( kindIs( t, "fallthrough_statement" ) )
    {
        // Go — an explicit intra-switch goto; counts (§3.1). The arm itself is marked (no arm-exit grace),
        // and propagation then keeps the switch and every sibling arm. (Swift's fallthrough is an
        // undetectable hidden token in its grammar — probe-verified — so Swift under-counts here: floor.)
        const std::uint32_t target = ev_findTarget( ctx, parentIdx, kEvTgtSwitch );
        if( target != kNoCtrl && ev_markBetween( ctx, parentIdx, target, false ) )
        {
            ev_countWhy( ctx, EvWhyTag::Fallthrough );
        }
    }
    else if( kindIs( t, "yield_statement" ) )
    {
        if( lang == Lang::Java )
        {
            // a switch-expression's value production — the arm's normal exit when at arm tail; an escape
            // when it crosses an intervening construct (same geometry as break-to-switch).
            const std::uint32_t target = ev_findTarget( ctx, parentIdx, kEvTgtSwitch );
            if( target != kNoCtrl && ev_markBetween( ctx, parentIdx, target, true ) )
            {
                ev_countWhy( ctx, EvWhyTag::SwitchEscape );
            }
        }
        else if( lang == Lang::CSharp && ev_hasAnonKeyword( n, src, "break" ) )
        {
            noteReturn();   // `yield break` ends the iterator — a return; `yield return` is a suspension, not a jump
        }
    }
    else if( kindIs( t, "control_transfer_statement" ) )
    {
        // Swift wraps break/continue/return/throw in one node kind; the keyword is its first token.
        const std::uint32_t a = ts_node_start_byte( n );
        const std::string_view rest = ( a < src.size() ) ? src.substr( a ) : std::string_view{};
        const std::string_view label = ev_normalizeLabel( ev_childText( n, src, { "simple_identifier" } ) );
        if( rest.starts_with( "break" ) || rest.starts_with( "continue" ) )
        {
            if( !label.empty() )
            {
                ctx.pending.push_back( { parentIdx, std::uint8_t( EvWhyTag::LabelledJump ), std::string( label ) } );
            }
            else
            {
                noteEscape( rest.starts_with( "break" ) ? std::uint8_t( kEvTgtLoop | kEvTgtSwitch ) : std::uint8_t( kEvTgtLoop ), rest.starts_with( "break" ) );
            }
        }
        else if( rest.starts_with( "return" ) )
        {
            noteReturn();
        }
        else if( rest.starts_with( "throw" ) )
        {
            noteThrow();
        }
    }
    return parentIdx;
}

// post-walk finalization: resolve the label-addressed jumps (a label can sit AFTER its goto), run the
// outward propagation, complete marked switches' arms, and sum. Returns ev (>= 1) and the tag counters.
inline void ev_finalize( EvCtx& ctx, std::uint32_t& evOut, std::array<std::uint8_t, kEvWhyTagCount>& whyOut )
{
    // 1. label-addressed jumps — goto via lowest common ancestor (§2.5), labelled break/continue via the
    //    ancestor check. A label that is missing, duplicated, or across a closure boundary marks NOTHING.
    for( const EvCtx::PendingJump& jump : ctx.pending )
    {
        std::uint32_t labelCtrl = kNoCtrl;
        bool          found = false, duplicated = false;
        for( const EvCtx::LabelDef& def : ctx.labels )
        {
            if( def.name == jump.label )
            {
                duplicated = found;
                labelCtrl  = def.ctrl;
                found      = true;
            }
        }
        if( !found || duplicated )
        {
            continue;
        }
        if( EvWhyTag( jump.tag ) == EvWhyTag::LabelledJump )
        {
            // the labelled construct must be an ANCESTOR reached without crossing a closure boundary
            bool reachable = false;
            for( std::uint32_t i = jump.ctrl; i != kNoCtrl; i = ctx.arena[i].parent )
            {
                if( CtrlKind( ctx.arena[i].kind ) == CtrlKind::Fn ) { break; }
                if( i == labelCtrl ) { reachable = true; break; }
            }
            if( reachable && ev_markBetween( ctx, jump.ctrl, labelCtrl, false ) )
            {
                ev_countWhy( ctx, EvWhyTag::LabelledJump );
            }
        }
        else   // goto
        {
            // both chains, each ending at the first closure boundary (inclusive, so two nodes under the
            // SAME closure still meet); no common node + any boundary ⇒ different scopes ⇒ mark nothing.
            const auto chainOf = [ & ]( std::uint32_t from, std::vector<std::uint32_t>& out, bool& hitFn )
            {
                out.clear();
                hitFn = false;
                for( std::uint32_t i = from; i != kNoCtrl; i = ctx.arena[i].parent )
                {
                    out.push_back( i );
                    if( CtrlKind( ctx.arena[i].kind ) == CtrlKind::Fn ) { hitFn = true; break; }
                }
            };
            std::vector<std::uint32_t> jumpChain, labelChain;
            bool jumpHitFn = false, labelHitFn = false;
            chainOf( jump.ctrl, jumpChain, jumpHitFn );
            chainOf( labelCtrl, labelChain, labelHitFn );
            std::uint32_t lca      = kNoCtrl;
            std::size_t   lcaJump  = jumpChain.size(), lcaLabel = labelChain.size();
            for( std::size_t j = 0; j < jumpChain.size() && lca == kNoCtrl; ++j )
            {
                for( std::size_t l = 0; l < labelChain.size(); ++l )
                {
                    if( labelChain[l] == jumpChain[j] )
                    {
                        lca = jumpChain[j]; lcaJump = j; lcaLabel = l;
                        break;
                    }
                }
            }
            if( lca == kNoCtrl && ( jumpHitFn || labelHitFn ) )
            {
                continue;   // different closure scopes (a label name reused inside a lambda) — floor rule
            }
            bool contributed = false;
            const auto markChainNode = [ & ]( std::uint32_t idx )
            {
                ctx.arena[ idx ].marked = 1;
                if( ev_raisesWhenMarked( ctx.arena[ idx ] ) )
                {
                    contributed = true;   // same contributor rule as ev_markBetween: a crossed construct that raises ev
                }
            };
            for( std::size_t j = 0; j < lcaJump; ++j )   { markChainNode( jumpChain[j] ); }
            for( std::size_t l = 0; l < lcaLabel; ++l )  { markChainNode( labelChain[l] ); }
            if( contributed )
            {
                ev_countWhy( ctx, EvWhyTag::Goto );
            }
        }
    }

    // 2. outward propagation (§2.2): an uncollapsed child keeps its ancestors in the residue. Ascending
    //    index order + early stop is correct because parents precede children in a pre-order arena, and a
    //    walk that marks a node always finishes that node's whole chain in the same sweep. Closure
    //    boundaries (Fn) and Ruby blocks (Block) contain their tangles — the outer function's constructs
    //    stay reducible around them.
    for( std::uint32_t i = 0; i < std::uint32_t( ctx.arena.size() ); ++i )
    {
        if( !ctx.arena[i].marked )
        {
            continue;
        }
        for( std::uint32_t p = ctx.arena[i].parent; p != kNoCtrl; p = ctx.arena[p].parent )
        {
            const CtrlKind k = CtrlKind( ctx.arena[p].kind );
            if( k == CtrlKind::Fn || k == CtrlKind::Block || ctx.arena[p].marked )
            {
                break;
            }
            ctx.arena[p].marked = 1;
        }
    }

    // 3. a marked switch head contributes EVERY arm (§2.2 last row). Ascending order cascades through
    //    nested consecutive labels (an arm whose parent is itself an arm).
    for( std::uint32_t i = 0; i < std::uint32_t( ctx.arena.size() ); ++i )
    {
        if( CtrlKind( ctx.arena[i].kind ) != CtrlKind::Case || ctx.arena[i].parent == kNoCtrl )
        {
            continue;
        }
        const CtrlNode& parent = ctx.arena[ ctx.arena[i].parent ];
        if( parent.marked && ( CtrlKind( parent.kind ) == CtrlKind::Switch || CtrlKind( parent.kind ) == CtrlKind::Case ) )
        {
            ctx.arena[i].marked = 1;
        }
    }

    // 4. ev = 1 + Σ marked weights (saturating, humps' rule), and the tag counters (saturating at u8).
    std::uint32_t sum = 1;
    for( const CtrlNode& node : ctx.arena )
    {
        if( node.marked )
        {
            sum += node.weight;
        }
    }
    evOut = ( sum > 65535u ) ? 65535u : sum;
    for( std::size_t tagIndex = 0; tagIndex < kEvWhyTagCount; ++tagIndex )
    {
        whyOut[ tagIndex ] = std::uint8_t( ctx.why[ tagIndex ] > 255u ? 255u : ctx.why[ tagIndex ] );
    }
}

// ═══ QD-TANGLE BLOCK FACTS — the body's top-level blocks (TANGLE-RULE R-D; model.h TangleInputs::maxBlock10) ════════════════
//
// A block is a byte range the walk enters in document order. The body's statements are blocks, except: a bare scope `{ }` is
// transparent (its statements are top-level blocks: the house style scopes a step's locals that way), an if / else-if chain is one
// block per arm (the first arm starts at the `if` and holds its condition; each later one starts at its `else` / `elif`), and so
// is a switch or match (the first arm holds the head). An expression statement around an if or a match (Rust) is that construct.
inline void tangleBlocks_push( CcAccum& acc, TSNode from, TSNode to )
{
    acc.blocks.push_back( { ts_node_start_byte( from ), ts_node_start_point( from ).row + 1u, ts_node_end_point( to ).row + 1u } );
}
// The arms of the chain that starts at `n`: Python's elif / else clauses are the if's own children; every other grammar links the
// next arm through `alternative` (an else_clause wrapper in C, C++, JS/TS and Rust; the bare if or block in Java, C# and Go).
inline void tangleBlocks_ifArms( CcAccum& acc, const TangleLang& tl, TSNode n )
{
    TSNode armStart = n;
    for( std::uint32_t arm = 0; !ts_node_is_null( n ) && arm < 4096u; ++arm )
    {
        const TSNode cons = fieldChild( n, tl.armField );
        tangleBlocks_push( acc, armStart, ts_node_is_null( cons ) ? n : cons );
        bool clauses = false;
        {
            ChildCursor cursor( n );
            forEachChild( n, cursor.cur, [ & ]( TSNode c )
            {
                if( dispatch_isOwnClause( tl, c ) )
                {
                    tangleBlocks_push( acc, c, c );
                    clauses = true;
                }
                return true;
            } );
        }
        const TSNode alt = fieldChild( n, NodeField::Alternative );
        if( clauses || ts_node_is_null( alt ) )
        {
            return;
        }
        armStart          = alt;
        const TSNode next = dispatch_linkedIf( tl, alt );
        if( ts_node_is_null( next ) || tl.kindOf( ts_node_type( next ) ) != TangleKind::If )
        {
            tangleBlocks_push( acc, alt, alt );   // the final else
            return;
        }
        n = next;
    }
}
inline void tangleBlocks_switchArms( CcAccum& acc, const TangleLang& tl, TSNode n )
{
    const TSNode body  = fieldChild( n, NodeField::Body );
    const TSNode box   = ts_node_is_null( body ) ? n : body;
    bool         first = true;
    ChildCursor  cursor( box );
    forEachChild( box, cursor.cur, [ & ]( TSNode c )
    {
        if( dispatch_isArm( tl, c ) )
        {
            tangleBlocks_push( acc, first ? n : c, c );
            first = false;
        }
        return true;
    } );
    if( first )
    {
        tangleBlocks_push( acc, n, n );   // no arm the table knows: the construct is one block
    }
}
inline void tangleBlocks_collect( CcAccum& acc, const TangleLang& tl, TSNode box, std::uint32_t depth )
{
    ChildCursor cursor( box );
    forEachChild( box, cursor.cur, [ & ]( TSNode c )
    {
        const char* t = ts_node_type( c );
        if( !ts_node_is_named( c ) || std::strstr( t, "comment" ) != nullptr )
        {
            return true;
        }
        const TSNode     inner = kindIs( t, "expression_statement" ) && ts_node_named_child_count( c ) == 1 ? ts_node_named_child( c, 0 ) : c;
        const TangleKind kind  = tl.kindOf( ts_node_type( inner ) );
        if( kind == TangleKind::Block && depth < 64u )
        {
            tangleBlocks_collect( acc, tl, inner, depth + 1u );   // a bare scope: its statements are top-level blocks
        }
        else if( kind == TangleKind::If )
        {
            tangleBlocks_ifArms( acc, tl, inner );
        }
        else if( kind == TangleKind::Switch )
        {
            tangleBlocks_switchArms( acc, tl, inner );
        }
        else
        {
            tangleBlocks_push( acc, c, c );
        }
        return true;
    } );
}
// The def's block body (its `body` field, or the def itself when it is a block: a body-sibling def), else null — no blocks then.
inline TSNode tangleBlocks_bodyOf( const TangleLang& tl, TSNode root ) noexcept
{
    TSNode body = fieldChild( root, NodeField::Body );
    if( ts_node_is_null( body ) )
    {
        body = root;
    }
    return tl.kindOf( ts_node_type( body ) ) == TangleKind::Block ? body : TSNode{};
}
// The walk passes a block's start: it is in that block now, at the frame's nesting at least (an arm sits inside its construct).
inline void tangleBlocks_enter( CcAccum& acc, TSNode n, std::uint32_t nesting ) noexcept
{
    const std::uint32_t at = ts_node_start_byte( n );
    if( acc.blockNext >= acc.blocks.size() || at < acc.blocks[ acc.blockNext ].startByte )
    {
        return;
    }
    do
    {
        acc.blockAt = acc.blockNext++;
    } while( acc.blockNext < acc.blocks.size() && at >= acc.blocks[ acc.blockNext ].startByte );
    CcAccum::TangleBlock& b = acc.blocks[ acc.blockAt ];
    b.nest    = std::max( b.nest, nesting );
    b.nestOut = std::max( b.nestOut, nesting );
}
// Per node of a walk that collected blocks (`on`), before the steering note bills its declarations and writes: the block the node is
// in, and a read of a top-level local when the node is a named identifier its parent did not quiet (`mayRead`).
inline void cross_noteNode( CcAccum& acc, bool on, TSNode n, const char* t, std::uint32_t nesting, bool mayRead, std::string_view src ) noexcept
{
    if( !on )
    {
        return;
    }
    tangleBlocks_enter( acc, n, nesting );
    if( mayRead && kindIs( t, "identifier" ) )
    {
        cross_noteRead( acc, n, src );
    }
}
// The two facts, once the walk is done: the highest one-block score (tenths, tangleScore10 over the block alone, no steering locals:
// the body's own steer stays in its S) and the cross locals. kTangleNoCap when no block was collected.
struct TangleBlockScore
{
    std::uint32_t maxBlock10 = kTangleNoCap;
    std::uint32_t cross      = 0;
};
inline TangleBlockScore tangleBlocks_score( const CcAccum& acc ) noexcept
{
    TangleBlockScore out;
    if( acc.blocks.empty() )
    {
        return out;
    }
    out.maxBlock10 = 0;
    for( const CcAccum::TangleBlock& b : acc.blocks )
    {
        const std::uint32_t loc  = b.endRow >= b.startRow ? b.endRow - b.startRow + 1u : 1u;
        const std::uint32_t deep = std::min( b.deep, loc );
        const std::uint32_t arms = std::min( b.deepDispatch, deep );
        out.maxBlock10 = std::max( out.maxBlock10, tangleScore10( tangleInputsFrom( loc, b.nest, deep, 0, tangleDispatchShare( deep, arms, b.nest - std::min( b.nest, b.nestOut ) ) ) ) );
    }
    for( const CcAccum::SteerSlot& slot : acc.slots )
    {
        out.cross += slot.topBlock != kNoTangleBlock && slot.firstWrite != kNoTangleBlock && slot.lastReadPlus1 > slot.firstWrite + 1u ? 1u : 0u;
    }
    return out;
}

// Is the if/if_expression `n` (whose parent is `p`) an else-if link, i.e. the parent if's `alternative`? In the
// grammars that link the next arm with no else_clause wrapper (Java, C#, Go: `alternative` is the bare if) only the
// ALTERNATIVE is; an if that is the parent's CONSEQUENCE is a braceless nested body (`if (a) if (b) x;`) and nests,
// exactly as its braced form does. A grammar with no `alternative` field at all (Swift: no field names, and bodies
// always take braces) keeps the old reading: an if directly under an if there can only be the else arm.
inline bool cc_isElseIfLink( TSNode n, TSNode p )
{
    if( ts_node_is_null( p ) || !( kindIs( ts_node_type( p ), "if_statement" ) || kindIs( ts_node_type( p ), "if_expression" ) ) )
    {
        return false;
    }
    constexpr std::string_view kAlternative = "alternative";
    const bool grammarHasAlternative = ts_language_field_id_for_name( ts_node_language( p ), kAlternative.data(), std::uint32_t( kAlternative.size() ) ) != 0;
    return !grammarHasAlternative || ts_node_eq( n, fieldChild( p, NodeField::Alternative ) );
}

// Keyword controls: languages whose grammar has no control nodes spell if/case/loop as an ordinary call or list, and
// the head text supplies the keyword. `decisions` adds to cx, `control` opens a nesting level, `inert` (quoted data)
// skips the subtree. The Clojure reader is defined later in this TU's Clojure section; the forward declaration keeps
// ingest.cpp's section order unchanged.
// `flatCog` and `elseIfLink` serve a grammar whose if node holds its else-if arms (SystemVerilog, cc_svControlFacts):
// `flatCog` is the cognitive +1 each `else` / `else if` arm costs inside the node, and `elseIfLink` marks an if that IS
// the else arm of an enclosing if (flat +1, no deeper nesting — cc_walk's C-family else-if rule).
struct CcKeywordFacts
{
    std::uint32_t decisions = 0;
    bool control    = false;
    bool inert      = false;
    std::uint32_t flatCog   = 0;   // after the three positional fields the Elixir / Clojure readers initialize
    bool elseIfLink = false;
};
// Not noexcept: a `case` list records its test spans into `inertSpans` (allocates; see A4-F25 on cc_walk).
CcKeywordFacts clojureControlFacts( TSNode n, std::string_view src, std::vector<std::pair<std::uint32_t, std::uint32_t>>& inertSpans );

// CX-PARITY: the default arm of an Elixir `case` / `receive` / `cond` (a `do_block` stab_clause) or of a `with … else`
// (an `else_block` one): a wildcard-only `_ ->`, or `true ->` in a `cond` (the `:else` of Elixir). Like `default:` it adds
// no decision.
inline bool cc_elixirDefaultArm( TSNode clause, TSNode parent, std::string_view src ) noexcept
{
    const TSNode args = fieldChild( clause, NodeField::Left );
    const bool   arms = kindIs( ts_node_type( parent ), "do_block" ) || kindIs( ts_node_type( parent ), "else_block" );
    if( !arms || ts_node_is_null( args ) || ts_node_named_child_count( args ) != 1 )
    {
        return false;
    }
    const std::string_view pattern = nodeTextOf( ts_node_named_child( args, 0 ), src );
    return pattern == "_" || ( pattern == "true" && nodeFieldText( parentOf( parent ), NodeField::Target, src ) == "cond" );
}

// Elixir controls are ordinary calls whose target text supplies the keyword. CX-PARITY: each `->` clause is one arm
// (a decision unless it is the default, cc_elixirDefaultArm); a `rescue` / `catch` clause is a handler, so it also
// scores +1+nesting and opens one nesting level, and `try` itself is neither, as in the C family. An anonymous `fn`
// is a lambda, which no language counts: its first clause adds none, and each clause after it is one arm (N-1 for N).
inline CcKeywordFacts cc_elixirControlFacts( TSNode n, std::string_view src ) noexcept
{
    if( kindIs( ts_node_type( n ), "stab_clause" ) )
    {
        const TSNode parent  = parentOf( n );
        const bool   handler = kindIs( ts_node_type( parent ), "rescue_block" ) || kindIs( ts_node_type( parent ), "catch_block" );
        if( kindIs( ts_node_type( parent ), "anonymous_function" ) )
        {
            const TSNode prev = ts_node_prev_named_sibling( n );
            return { !ts_node_is_null( prev ) && kindIs( ts_node_type( prev ), "stab_clause" ) ? 1u : 0u, false, false };
        }
        return { cc_elixirDefaultArm( n, parent, src ) ? 0u : 1u, handler, false };
    }
    const auto keyword = nodeFieldText( n, NodeField::Target, src );
    const bool decision = keyword == "if" || keyword == "unless" || keyword == "for" || keyword == "with";
    const bool control  = decision || keyword == "case" || keyword == "cond" || keyword == "receive";
    return { decision ? 1u : 0u, control, keyword == "quote" };
}

#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
// The grammar's two comment kinds (`/* … */`, `// …`): an extra that may sit between `else` and the `if` it opens.
inline bool svIsComment( const char* t ) noexcept
{
    return std::string_view( t ).ends_with( "_comment" );   // the grammar names no other kind `…_comment`
}

// The one named child of `n` that is no attribute_instance and no comment (`else (* mark *) if`, IEEE 1800 §5.12), or null
// when there is none or more than one (a label beside the statement item, a block).
inline TSNode svOnlyItem( TSNode n )   // A4-F25: NOT noexcept — the cursor allocates
{
    TSNode      item {};
    int         items = 0;
    ChildCursor cursor( n );
    forEachNamedChild( n, cursor.cur, [ & ]( TSNode c )
    {
        const char* const t = ts_node_type( c );
        if( kindIs( t, "attribute_instance" ) || svIsComment( t ) )
        {
            return true;
        }
        item = c;
        return ++items < 2;
    } );
    return items == 1 ? item : TSNode {};
}

// SystemVerilog (gmlarumbe tree-sitter-systemverilog v0.5.0): the if node holds its else-if arms. `if (a) … else if (b) …
// else …` is ONE conditional_statement with one cond_predicate per `if` — or, where the GLR parse took the other reading,
// an else arm whose statement_or_null wraps the next conditional_statement (both shapes occur in one chain). Each
// cond_predicate is a decision; each `else` costs a flat +1 (cognitive), once: an else that wraps a linked if leaves its
// +1 to that if (elseIfLink).
// Is `stmt` (a statement_or_null) exactly one unlabelled statement holding an if (attributes and comments aside)?
inline TSNode svWrappedIf( TSNode stmt )   // not noexcept: svOnlyItem
{
    const TSNode statement = svOnlyItem( stmt );
    if( ts_node_is_null( statement ) || !kindIs( ts_node_type( statement ), "statement" ) )
    {
        return TSNode {};
    }
    const TSNode item = svOnlyItem( statement );
    if( ts_node_is_null( item ) || !kindIs( ts_node_type( item ), "statement_item" ) )
    {
        return TSNode {};
    }
    const TSNode cond = svOnlyItem( item );
    return !ts_node_is_null( cond ) && kindIs( ts_node_type( cond ), "conditional_statement" ) ? cond : TSNode {};
}

// Is case item `n` no arm: every named child a compiler directive (`ifdef / `else / `endif written between the arms, which the
// grammar parses as an item of their own) or a comment? The arms between the directives still count, as a C++ `case` inside an
// `#ifdef` does.
inline bool svDirectiveOnly( TSNode n )   // A4-F25: NOT noexcept — the cursor allocates
{
    bool        arm = false;
    ChildCursor cursor( n );
    forEachNamedChild( n, cursor.cur, [ & ]( TSNode c )
    {
        const std::string_view t = ts_node_type( c );
        arm = !t.ends_with( "_directive" ) && !t.ends_with( "_comment" );
        return !arm;
    } );
    return !arm;
}

// Is conditional_statement `n` the else arm of an enclosing one (its statement_or_null follows an `else` token, comments between
// them skipped: `else /* arm */ if` and `else` / `// arm` / `if` are links too)?
inline bool svIsElseIfLink( TSNode n )   // not noexcept: svWrappedIf
{
    TSNode stmt = n;
    for( int up = 0; up < 3; ++up )
    {
        stmt = parentOf( stmt );
        if( ts_node_is_null( stmt ) )
        {
            return false;
        }
    }
    TSNode prev = ts_node_prev_sibling( stmt );
    while( !ts_node_is_null( prev ) && svIsComment( ts_node_type( prev ) ) )
    {
        prev = ts_node_prev_sibling( prev );
    }
    return kindIs( ts_node_type( stmt ), "statement_or_null" ) && kindIs( ts_node_type( parentOf( stmt ) ), "conditional_statement" )
        && !ts_node_is_null( prev ) && !ts_node_is_named( prev ) && kindIs( ts_node_type( prev ), "else" )
        && ts_node_eq( svWrappedIf( stmt ), n );
}

// The SystemVerilog control vocabulary, the language's row of the keyword channel (isDecisionType and cc_isNestingControl
// leave SystemVerilog to it):
//   conditional_statement   +1 per cond_predicate (if / else if), a nesting level, flat +1 per `else` (svIsElseIfLink)
//   case_statement / randcase_statement   the container: no decision, one nesting level (a switch: flat +1 cognitive)
//   case_item / case_inside_item / case_pattern_item / randcase_item   +1 per arm, none for the `default:` arm, none for an item
//                           that holds only a compiler directive (`ifdef / `else / `endif between the arms: svDirectiveOnly)
//   loop_statement          +1 and a nesting level: for, foreach, while, do…while, repeat, forever (Rust's `loop` counts too)
//   conditional_expression  the ternary: +1 and a nesting level, as everywhere
//   expression              +1 when its operator is && or || (Myers' extension, cc_isBooleanJoin)
// Generate constructs (if / case / for generate) sit in module bodies, which are not measured, so they are not listed.
inline CcKeywordFacts cc_svControlFacts( TSNode n, Lang lang, std::string_view src ) noexcept
{
    const char* const t = ts_node_type( n );
    if( kindIs( t, "conditional_statement" ) )
    {
        CcKeywordFacts facts { .control = true, .elseIfLink = svIsElseIfLink( n ) };
        bool           afterElse = false;
        ChildCursor    cursor( n );
        forEachChild( n, cursor.cur, [ & ]( TSNode c )
        {
            const char* const ct = ts_node_type( c );
            if( kindIs( ct, "cond_predicate" ) )
            {
                ++facts.decisions;
            }
            else if( !ts_node_is_named( c ) && kindIs( ct, "else" ) )
            {
                ++facts.flatCog;
                afterElse = true;
                return true;
            }
            else if( svIsComment( ct ) )
            {
                return true;   // an extra between `else` and its statement keeps the pairing
            }
            else if( afterElse && kindIs( ct, "statement_or_null" ) && !ts_node_is_null( svWrappedIf( c ) ) )
            {
                --facts.flatCog;   // the linked if scores this else (elseIfLink)
            }
            afterElse = false;
            return true;
        } );
        return facts;
    }
    if( kindIs( t, "case_item" ) || kindIs( t, "case_inside_item" ) || kindIs( t, "case_pattern_item" ) || kindIs( t, "randcase_item" ) )
    {
        return { .decisions = ev_hasAnonKeyword( n, src, "default" ) || svDirectiveOnly( n ) ? 0u : 1u };
    }
    if( kindIs( t, "loop_statement" ) || kindIs( t, "conditional_expression" ) )
    {
        return { .decisions = 1, .control = true };
    }
    if( kindIs( t, "case_statement" ) || kindIs( t, "randcase_statement" ) )
    {
        return { .control = true };
    }
    if( kindIs( t, "expression" ) && cc_isBooleanJoin( n, src, lang ) )
    {
        return { .decisions = 1 };
    }
    return {};
}
#endif

inline CcKeywordFacts cc_keywordFacts( TSNode n, Lang lang, std::string_view src, CcAccum& acc )
{
    switch( lang )
    {
        case Lang::Elixir:  return cc_elixirControlFacts( n, src );
        case Lang::Clojure: return clojureControlFacts( n, src, acc.inertSpans );
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
        case Lang::SystemVerilog: return cc_svControlFacts( n, lang, src );
#endif
        default:            return {};
    }
}

// A4-F25: NOT noexcept — the frame-stack vector allocates, so under memory pressure bad_alloc must be
// allowed to propagate to the per-file degrade catch, not turn into terminate().
/// Accumulate syntactic complexity and nesting in one iterative walk from start.
/// Update acc in place using the supplied initial depth/nesting; quoted data is excluded.
inline void cc_walk( TSNode start, std::uint32_t startNesting, std::string_view src, CcAccum& acc, int startDepth,
                      bool countLocals,   // Phase 1: countLocals gates on lang (LangFacts::localsCounted), C/C++ only
                      Lang lang, EvCtx* evCtx )   // essential complexity: nullptr outside LangFacts::evCounted — zero work then
{
    // iterative pre-order DFS — an EXPLICIT frame stack, not recursion: worker threads get 512 KB stacks on
    // macOS, so a deep AST overflows the call stack well inside the depth guard. Children are pushed in
    // reverse so pops preserve the original left-to-right visit order; the guard bounds the heap stack.
    // ctrl: innermost enclosing ev arena index (kNoCtrl at root); chain: where the frame sits in a flat dispatch (tangle walks only); quiet: no read
    struct CcFrame { TSNode node; std::uint32_t nesting; std::uint32_t ctrl; std::uint16_t depth; ChainState chain; bool quiet = false; };
    const TangleLang&    tl = tangleLang( lang );   // QD-TANGLE: the language's dispatch vocabulary
    std::vector<CcFrame> stack;
    stack.reserve( 64 );
    stack.push_back( { start, startNesting, kNoCtrl, static_cast<std::uint16_t>( startDepth ), ChainState::None } );
    ChildCursor         cursor( start );
    std::vector<TSNode> kids;       kids.reserve( 64 );
    std::vector<TSNode> elifKids;   elifKids.reserve( 64 );   // the else-if grandchild descent below nests inside a kids iteration

    while( !stack.empty() )
    {
        const CcFrame frame = stack.back();
        stack.pop_back();
        if( frame.depth > 512 )
        {
            // pathological-AST guard, independent of file size: the old justification "file size is already capped at 1 MB" went
            // stale when kDefaultMaxFileBytes became 4 MB (2026-07) and --max-file-size can raise it further. Measured 2026-09-10
            // on this tree (15,926 symbols): deepest real frame 103 against a bound of 512 — 5x headroom, inert.
            continue;
        }
        const TSNode        n          = frame.node;
        const std::uint32_t nesting    = frame.nesting;
        const std::uint16_t childDepth = static_cast<std::uint16_t>( frame.depth + 1 );
        const char*         t          = ts_node_type( n );
        // NAMED-only gate for the control/decision predicates: Ruby's tree-sitter node kinds are bare words
        // (`if`, `for`, `while`, `case`, `when`, ...) that ALSO collide with the ANONYMOUS keyword TOKENS
        // several grammars (JS/TS) emit under those exact type strings. Anonymous keyword tokens are never a
        // real control subtree root in ANY of our grammars — only their named parents are — so requiring
        // ts_node_is_named here recovers the correct Ruby nodes while keeping C-family/JS byte-identical.
        // (The boolean-operator / binary_expression paths below are deliberately NOT gated — unchanged.)
        const bool isNamed = ts_node_is_named( n );

        // essential complexity: one arena/jump note per named node, and the ctrl index the children
        // inherit. All jump nodes are named in every supported grammar, and the isNamed gate is what
        // keeps Ruby's bare-word kinds from colliding with anonymous keyword tokens (see the note above).
        const std::uint32_t ctrl = ( evCtx != nullptr && isNamed ) ? ev_noteNode( *evCtx, n, t, frame.ctrl, lang, src ) : frame.ctrl;

        // cyclomatic (flat decision count) accumulated in the SAME DFS as cognitive — one walk, both metrics.
        const CcKeywordFacts keyword = isNamed ? cc_keywordFacts( n, lang, src, acc ) : CcKeywordFacts{};
        if( keyword.inert )
        {
            continue; // quoted AST is not executed control flow
        }
        cross_noteNode( acc, !acc.blocks.empty(), n, t, nesting, !frame.quiet && isNamed, src );   // QD-TANGLE BLOCK FACTS, before the steering note
        // QD-TANGLE: the statement clock, a declaration or a write — before the dispatch below, so every named node is seen once.
        steer_noteNode( acc, n, t, lang, src );
        acc.cyclo += keyword.decisions;
        acc.cog   += keyword.flatCog;   // SystemVerilog: the else / else-if arms its if node holds (cc_svControlFacts)
        if( isNamed && isDecisionType( t, lang ) && !cc_isDefaultArm( n, t, src ) )   // Elixir's `->` arms: cc_keywordFacts
        {
            ++acc.cyclo;
        }
        // ppalt disclosure: an alternative-introducing preproc node is neither control nor decision, so it
        // falls through to the generic descent below (its children ARE walked and summed — that summing is
        // exactly what this counter discloses).
        if( isNamed && cc_isPreprocAlternative( t ) )
        {
            ++acc.ppAlt;
        }
        // Phase 1 (local-variable-indexing): same fused DFS, third accumulator — zero extra tree-sitter
        // queries. countLocals is false for every non-C/C++ def (LangFacts::localsCounted), so this whole
        // check compiles to a single branch-not-taken for every other language's walk. L3 fix (2026-08-08):
        // counts DECLARATORS (cc_countLocalDeclarators), not declaration statements — `int a,b,c;` is one
        // countable `declaration` node but three locals; see cc_countLocalDeclarators' own comment.
        if( countLocals && isNamed && cc_isCountableLocalDecl( n, t ) )
        {
            acc.locals += cc_countLocalDeclarators( n );
        }
        else if( cc_isJoinKind( t, lang ) && cc_isBooleanJoin( n, src, lang ) )
        {
            ++acc.cyclo;   // Myers' &&/|| extension — see cc_isBooleanJoin for the two spelling families
        }

        if( isNamed && ( cc_isNestingControl( t, lang ) || keyword.control ) )
        {
            const bool   isIf = ( kindIs( t, "if_statement" ) || kindIs( t, "if_expression" ) );
            const TSNode p    = parentOf( n );
            const bool   elseIf = ( isIf && cc_isElseIfLink( n, p ) ) || keyword.elseIfLink;
            const std::uint32_t childNest = elseIf ? nesting : nesting + 1;   // else-if doesn't deepen
            acc.cog += elseIf ? 1u : ( 1u + nesting );                           // flat +1 for else-if, else +1+nesting
            cc_noteDepth( n, nesting, childNest, acc, frame.chain );
            const bool link = dispatch_opensOrLinks( tl, acc.tangleOn, n, t, frame.chain, elseIf );
            steer_noteCondition( acc, n, src );   // QD-TANGLE: the locals this branch's condition reads
            collectChildren( n, cursor.cur, kids );
            for( std::size_t i = kids.size(); i > 0; --i )
            {
                stack.push_back( { kids[i - 1], childNest, ctrl, childDepth, dispatch_childState( tl, n, frame.chain, link, kids[i - 1] ) } );
            }
            continue;
        }
        if( isNamed && ( kindIs( t, "elif_clause" ) || kindIs( t, "else_clause" )
                         || kindIs( t, "elsif" ) ) )   // else / elif / else-if (+ Ruby `elsif`): flat +1 (cognitive)
        {
            acc.cog += 1u;
            steer_noteCondition( acc, n, src );   // QD-TANGLE: Python's elif_clause carries its own condition (an else carries none)
            collectChildren( n, cursor.cur, kids );
            for( std::size_t i = kids.size(); i > 0; --i )
            {
                const TSNode c  = kids[ i - 1 ];
                const char*  ct = ts_node_type( c );
                if( kindIs( ct, "if_statement" ) || kindIs( ct, "if_expression" ) )
                {
                    steer_noteNode( acc, c, ct, lang, src );   // QD-TANGLE: the C-family else-if never becomes a frame — clock and condition here
                    steer_noteCondition( acc, c, src );
                    // C-family `else if`: descend into the if's CHILDREN so cognitive doesn't re-score it as a
                    // fresh control — but cyclomatic still counts that `if` as a decision (parity with the old walk).
                    // ev: that if never becomes a frame, so it gets its arena node HERE (Branch, weight 1 — 1:1
                    // with the cyclo increment above, preserving the structural ev <= cx containment).
                    ++acc.cyclo;
                    const std::uint32_t elifCtrl = ( evCtx != nullptr ) ? ev_appendCtrl( *evCtx, c, CtrlKind::Branch, 1, ctrl, lang, src ) : ctrl;
                    collectChildren( c, cursor.cur, elifKids );   // NOT kids — that iteration is still live
                    const bool link = frame.chain == ChainState::Structure;   // an else-if link of a dispatch chain
                    for( std::size_t j = elifKids.size(); j > 0; --j )
                    {
                        stack.push_back( { elifKids[j - 1], nesting, elifCtrl, childDepth, dispatch_childState( tl, c, frame.chain, link, elifKids[j - 1] ) } );
                    }
                }
                else
                {
                    // An else/elif body sits at the construct's PRIMARY-body level: `nesting` here is the
                    // clause's inherited frame nesting, which already carries the parent construct's +1 (the
                    // if pushed ALL its children at childNest). Deepening again — as this branch did before
                    // the nestcal r1 round — double-counted every clause body AND raised maxNest/minted one
                    // hump per clause CHILD (the anonymous keyword token, the condition, `:`), which is how a
                    // 20-line elif ladder reported humps=16. No maxNest bump and no cc_noteHump belong here:
                    // the parent construct recorded this depth when IT crossed, and a clause opens no new
                    // depth (matches Java/Go/C#, whose grammars have no clause node and were always flat).
                    // (ev rides along untouched: `ctrl` is the clause's own arena index from ev_noteNode.)
                    stack.push_back( { c, nesting, ctrl, childDepth, dispatch_childState( tl, n, frame.chain, false, c ) } );
                }
            }
            continue;
        }
        if( cc_isNestingOnly( t ) || cc_isRubyBlockScope( n, t, lang ) )
        {
            cc_noteDepth( n, nesting, nesting + 1, acc, frame.chain );   // a lambda/closure body deepens nesting
            collectChildren( n, cursor.cur, kids );
            for( std::size_t i = kids.size(); i > 0; --i )
            {
                stack.push_back( { kids[i - 1], nesting + 1, ctrl, childDepth, dispatch_childState( tl, n, frame.chain, false, kids[i - 1] ) } );
            }
            continue;
        }
        const std::string_view bop = cc_boolOp( n, src );
        if( !bop.empty() && cc_boolOp( parentOf( n ), src ) != bop )
        {
            ++acc.cog; // new boolean run (cognitive)
        }

        collectChildren( n, cursor.cur, kids );
        const CrossQuiet quiet = cross_quietOf( !acc.blocks.empty(), frame.quiet, n, t, src );
        for( std::size_t i = kids.size(); i > 0; --i )
        {
            stack.push_back( { kids[i - 1], nesting, ctrl, childDepth, dispatch_childState( tl, n, frame.chain, false, kids[i - 1] ), quiet.of( kids[i - 1] ) } );
        }
    }
}
struct Complexity { std::uint32_t cx; std::uint32_t ccx; std::uint32_t maxNest; std::uint32_t locals; std::uint32_t ppAlt; std::uint32_t humps; std::uint32_t deepLoc; std::uint32_t ev; std::array<std::uint8_t, kEvWhyTagCount> evWhy; std::uint32_t steer; std::uint32_t deepDispatch; std::uint32_t nestArmCut; std::uint32_t maxBlock10; std::uint32_t cross; };
// `lang`: Phase 1 (local-variable-indexing) gates the locals accumulator to LangFacts::localsCounted
// (C/C++ only, MVP scope) INSIDE the same fused walk — every other language pays one branch-not-taken
// per node and gets locals=0, which the caller (this file, RawDef→Symbol) leaves at 0 and serialize.h
// never emits (absent, not a bare "0" — see LangFacts::localsCounted's own comment).
// QD-TANGLE: the steering-locals fact is walked only where the tangle score can be non-zero — a body over kTangleAmpLoc lines
// (S = T × log2(loc/50), so 0 at 50 or fewer) — in a language with a tanglelang.h steerDecl. `detail` (tangleDetailOf only) collects the names and spans.
inline constexpr std::uint32_t kSteerMinRows = 51;
inline Complexity complexityOf( TSNode root, std::string_view src, Lang lang, TangleDetailFacts* detail = nullptr )   // one fused DFS → cx, ccx, maxNest, locals, ppAlt, the nesting profile, ev AND steer
{
    PROFILE_SCOPE_DESCRIBE( "ingest/metrics: complexityOf one function (fused DFS)" );                                                                     // A4-F25: NOT noexcept — cc_walk (and kids here) allocate
    CcAccum acc;
    acc.tangleOn = ts_node_end_point( root ).row - ts_node_start_point( root ).row + 1u >= kSteerMinRows;
    const TangleLang& tl = tangleLang( lang );
    acc.steerOn   = acc.tangleOn && tl.steerDecl != SteerDecl::None;
    acc.steerDecl = tl.steerDecl;
    acc.steerDart = acc.steerOn && tl.steerDecl == SteerDecl::Dart;
    acc.detail  = detail;
    const bool countLocals = langFacts( lang ).localsCounted;
    // essential complexity rides the SAME walk (zero new tree-sitter queries). ONE arena/label/pending set
    // across all top-level children — a goto and its label can sit in sibling statements — finalized once
    // the whole def has been walked. nullptr outside LangFacts::evCounted: every other language pays one
    // branch-not-taken per node and gets ev=0, which serialize.h never emits (LangFacts::evCounted).
    EvCtx        evCtx;
    EvCtx* const evPtr = langFacts( lang ).evCounted ? &evCtx : nullptr;
    ChildCursor         cursor( root );
    std::vector<TSNode> kids;
    kids.reserve( 64 );
    collectChildren( root, cursor.cur, kids );              // start INSIDE the def (the def node is neither control nor decision)
    // QD-TANGLE BLOCK FACTS: walked with the steering locals, whose slot table the cross locals are counted on
    if( acc.steerOn )
    {
        if( const TSNode body = tangleBlocks_bodyOf( tl, root ); !ts_node_is_null( body ) )
        {
            tangleBlocks_collect( acc, tl, body, 0 );
        }
    }
    // ONE accumulator across all top-level children: the deepEnd clamp has to see the whole def in document
    // order, and humps in sibling statements are humps of the same function.
    for( const TSNode c : kids )
    {
        cc_walk( c, 0, src, acc, 0, countLocals, lang, evPtr );
    }
    // cx = 1 + decisions ; ccx = nesting-weighted cognitive ; maxNest = deepest control nesting ;
    // locals = Phase 1 floor count ; ppAlt = preproc alternative branches (model.h Symbol::ppAlt) ;
    // humps/deepLoc = the nesting profile ; ev/evWhy = essential complexity (model.h Symbol) —
    // 0 outside LangFacts::evCounted, >= 1 inside it.
    const TangleBlockScore blocks = tangleBlocks_score( acc );
    Complexity out{ 1u + acc.cyclo, acc.cog, acc.maxNest, acc.locals, acc.ppAlt, acc.humps, acc.deepLoc, 0u, {}, acc.steered, acc.deepDispatch, acc.maxNest - std::min( acc.maxNest, acc.nestOutArm ),
                    blocks.maxBlock10, blocks.cross };
    if( evPtr != nullptr )
    {
        ev_finalize( evCtx, out.ev, out.evWhy );
    }
    return out;
}

// ── local-variable-indexing plan, Phase 2 (docs/LOCALS_INDEXING.md) ─────────────────────────────────
//
// bounded-depth: the identifier(s) a DECLARATOR subtree ultimately names, following ONLY the grammar's
// "declarator:" field at each wrapper level (never "value:"/"size:"/"type:" — those hold an initializer
// expression / array-size expression / type qualifier, whose own identifiers are USE sites, not the local's
// own name; `int arr[n]` would otherwise wrongly harvest the USE of `n` as if it were a declared name).
// EXPLICIT allowlist of wrapper shapes, verified against the vendored grammar via a real parse-tree dump
// (not assumed — the exact same discipline Phase 1's structured-binding fix needed): init_declarator,
// pointer_declarator, array_declarator all expose a "declarator:" field; reference_declarator's inner
// identifier is an ANONYMOUS single child (no field name at all in this grammar — verified the same way).
// A node type NOT in this allowlist (e.g. a local function-pointer declarator, or anything the dump did not
// cover) is left UN-descended — silently fewer names captured is the safe floor outcome; a wrong or
// misattributed name is the failure mode this walk exists to avoid, per the WITHDRAWN naming-body-mismatch
// lesson (src/naminglens.h's own note): reasoning-only "this shape probably parses like X" is exactly what
// shipped wrong there.
inline void ln_extractDeclaratorIdentifiers( TSNode node, std::vector<TSNode>& outIdents, int depth ) noexcept
{
    if( depth <= 0 )
    {
        return;   // pathological-AST guard — real declarator nesting never legitimately needs this deep
    }
    const char* t = ts_node_type( node );
    if( kindIs( t, "identifier" ) || kindIs( t, "field_identifier" ) )
    {
        outIdents.push_back( node );
        return;
    }
    // Both walks below are O(children) on a cursor this frame owns (the body recurses): a declarator's own
    // child list takes a comment between any two of its parts, so the width is input-set (arm B7).
    if( kindIs( t, "reference_declarator" ) )
    {
        ChildCursor cursor( node );
        forEachChild( node, cursor.cur, [ & ]( TSNode c ) { ln_extractDeclaratorIdentifiers( c, outIdents, depth - 1 ); return true; } );
        return;
    }
    if( kindIs( t, "init_declarator" ) || kindIs( t, "pointer_declarator" ) || kindIs( t, "array_declarator" ) )
    {
        forEachDeclaratorSlot( node, [ & ]( TSNode c ) { ln_extractDeclaratorIdentifiers( c, outIdents, depth - 1 ); } );
        return;
    }
    // unrecognized wrapper (incl. structured_binding_declarator, which should never reach here — Phase 1's
    // cc_isCountableLocalDecl already excludes any `declaration` containing one before this ever runs):
    // do not descend.
}

// one `declaration` node (already proven countable by cc_isCountableLocalDecl) → every declarator name it
// introduces (plural: `int a, b;` is ONE declaration with TWO "declarator:"-fielded children — since the L3
// fix, Phase 1's COUNT (cc_countLocalDeclarators, above) agrees with Phase 2 here at the SLOT level: both
// count 2. They still differ one level deeper — this walk recurses INTO each slot to find the actual name
// node(s) Phase 2 judges, where Phase 1 only needs the slot count — reusing cc_isDeclaratorField for the
// shared "which children are declarator slots" scan, not re-typing the field-name check.
inline void ln_declaratorIdentifiers( TSNode declNode, std::vector<TSNode>& outIdents )
{
    forEachDeclaratorSlot( declNode, [ &outIdents ]( TSNode c ) { ln_extractDeclaratorIdentifiers( c, outIdents, 6 ); } );
}

// declDepth: count of `compound_statement` ancestors from `declNode` up to and including the function's
// OWN outermost body block (stops at `funcRoot`, the re-parsed def's root node) — so a direct top-level
// local gets declDepth=1, and a local one control-structure block deeper gets declDepth=2+, matching
// checkLocalNameShape's own declDepth>=2 gate (naminglens.h) exactly.
inline std::uint8_t ln_declDepth( TSNode declNode, TSNode funcRoot ) noexcept
{
    std::uint8_t depth = 0;
    TSNode       cur   = parentOf( declNode );
    while( !ts_node_is_null( cur ) )
    {
        if( kindIs( ts_node_type( cur ), "compound_statement" ) )
        {
            ++depth;
            if( depth == 255 )
            {
                break;   // pathological-AST guard — matches the declDepth field's own uint8_t width
            }
        }
        if( ts_node_eq( cur, funcRoot ) )
        {
            break;
        }
        cur = parentOf( cur );
    }
    return depth;
}

// bounded-width recursive descent over the WHOLE re-parsed def subtree, collecting every countable local
// declaration's name(s) — reuses cc_isCountableLocalDecl/cc_declHasStructuredBinding UNCHANGED, so the SET
// of declarations this walk visits is provably the same set Phase 1's `locals=` count already covers (no
// second, silently divergent detection rule). NOT the cursor/stack machinery cc_walk uses for a whole-
// function hot-path walk — this only ever runs on an ALREADY-GATED (rare) function, so a plain recursive
// walk (bounded by the same depth guard) is the right tool, not premature machinery.
inline void ln_collectLocalDecls( TSNode node, TSNode funcRoot, int depth, std::vector<LocalNameFact>& out,
                                   std::uint32_t defStartLine, std::string_view defBytes )
{
    if( depth <= 0 )
    {
        return;   // pathological-AST guard (mirrors cc_walk's own 512-frame guard, scaled to plain recursion)
    }
    const char* t = ts_node_type( node );
    if( ts_node_is_named( node ) && cc_isCountableLocalDecl( node, t ) )
    {
        std::vector<TSNode> idents;
        ln_declaratorIdentifiers( node, idents );
        const std::uint8_t declDepth = ln_declDepth( node, funcRoot );
        for( const TSNode& id : idents )
        {
            const std::uint32_t startByte = ts_node_start_byte( id );
            const std::uint32_t endByte   = std::min( ts_node_end_byte( id ), std::uint32_t( defBytes.size() ) );
            if( endByte <= startByte )
            {
                continue;
            }
            // row is relative to the RE-PARSED SUBSTRING (starts at row 0 = defStartLine); absolute file
            // line = defStartLine + row, so a caller never has to know this function re-parses in isolation.
            const std::uint32_t row = ts_node_start_point( id ).row;
            LocalNameFact        fact;
            fact.line      = defStartLine + row;
            fact.declDepth = declDepth;
            fact.name.assign( defBytes.substr( startByte, endByte - startByte ) );
            out.push_back( std::move( fact ) );
        }
        return;   // do not descend INTO a countable declaration's own subtree again (nothing further to find)
    }
    // O(children), not O(children²): the re-parsed subtree is a whole DEFINITION, whose body node holds
    // one child per statement AND one per comment between them (extras are spliced into the child array —
    // src/infra/tschildren.h). A 16 000-comment body measured 15× --lint without --naming-locals before
    // this became a cursor (test/childwalkscalecheck.sh, arm B6). The cursor is this frame's own: the
    // loop body recurses.
    ChildCursor cursor( node );
    forEachChild( node, cursor.cur, [ & ]( TSNode child )
    { ln_collectLocalDecls( child, funcRoot, depth - 1, out, defStartLine, defBytes ); return true; } );
}

// collectGatedLocalNames itself (the ingest.h-declared, EXTERNAL-linkage entry point) is defined further
// down, OUTSIDE this anonymous namespace — same split as ingest()/astQueryGrouped() in this same file:
// an anonymous-namespace definition would give it INTERNAL linkage, which cannot satisfy ingest.h's
// declaration. The ln_* helpers above stay in here (internal-only, next to cc_walk/complexityOf which they
// mirror) and remain visible to that later definition, exactly like ingest()/astQueryGrouped() already
// call plenty of anonymous-namespace-scoped helpers from outside the namespace block in this same TU.

// Q4 PARAMETER COUNT: find the def's parameter-list node and count its formal parameters. Parameter-list
// node types across our 7 grammars: C++/ObjC `parameter_list`, Python/TS `parameters`/`formal_parameters`,
// Go `parameter_list`, Rust `parameters`. Swift has NO list node (its parameters are the def's own children: countDefChildParams,
// LangFacts::defChildParams; its `parameter_clause` entry below matches no node of the vendored grammar). The list is not always a
// direct child of the def node (C++ wraps it in a function_declarator), so we do a bounded pre-order search
// for the FIRST such list within the def subtree OUTSIDE any type-parameter list (cc_paramSearchSkips: a
// generic constraint's own method/function-type list precedes the callable's, #937), then count its named
// parameter children (commas/parens are anonymous nodes and are skipped by ts_node_is_named). Deterministic + allocation-free. Reported as a raw
// NUMBER on --metrics (never a 7±2 threshold — that myth is debunked, §1d kill-list).
inline bool cc_isParamList( const char* t ) noexcept
{
    return    kindIs( t, "parameter_list" )          // C++/ObjC/Go
           || kindIs( t, "parameters" )              // Python / Rust / Swift
           || kindIs( t, "formal_parameters" )       // TypeScript / JS
           || kindIs( t, "parameter_clause" )        // Swift
           || kindIs( t, "method_parameters" )       // Ruby `def f(a, b)`
           || kindIs( t, "block_parameters" )        // Ruby `{ |x, y| ... }`
           || kindIs( t, "lambda_parameters" )       // Ruby `->(n) { ... }`
           || kindIs( t, "formal_parameter_list" )   // Dart (NOT TS/JS's formal_parameters)
           || kindIs( t, "function_value_parameters" );   // Kotlin `fun f(a: Int, b: String)` — counted by `parameter` kind, see countParams
}
// SystemVerilog has no single list node for a function's or task's ports. An ANSI header `f(input int a, b)` holds a
// tf_port_list of tf_port_item nodes, one per port; a Verilog-2005 body declares them as items, `input [7:0] p, q;`, each
// tf_port_declaration naming its ports in a list_of_tf_variable_identifiers. Counted from the function_body_declaration /
// task_body_declaration's own children, so `integer tmp;` (a block item) is not a port. CodeRabbit 4990586374: the
// generic search found no list and published params="0" for `add1(int x)`. Gate: test/svcheck.sh (6).
template< std::size_t N >
inline std::uint32_t svNamedChildrenOfKind( TSNode n, const char ( &kind )[N] ) noexcept
{
    std::uint32_t count = 0;
    const std::uint32_t named = ts_node_named_child_count( n );
    for( std::uint32_t i = 0; i < named; ++i )
    {
        count += kindIs( ts_node_type( ts_node_named_child( n, i ) ), kind ) ? 1u : 0u;
    }
    return count;
}
// A Verilog-2005 body item's port count: `input [7:0] p, q;` is 2, `integer tmp;` (no tf_port_declaration) is 0.
inline std::uint32_t svBodyItemPortCount( TSNode item ) noexcept
{
    const TSNode decl = ts_node_named_child( item, 0 );
    if( ts_node_is_null( decl ) || !kindIs( ts_node_type( decl ), "tf_port_declaration" ) )
    {
        return 0;
    }
    std::uint32_t count = 0;
    const std::uint32_t parts = ts_node_named_child_count( decl );
    for( std::uint32_t j = 0; j < parts; ++j )
    {
        const TSNode ids = ts_node_named_child( decl, j );
        count += kindIs( ts_node_type( ids ), "list_of_tf_variable_identifiers" ) ? svNamedChildrenOfKind( ids, "simple_identifier" ) : 0u;
    }
    return count;
}
inline std::uint32_t svTfPortCount( TSNode bodyDecl ) noexcept
{
    std::uint32_t count = 0;
    const std::uint32_t named = ts_node_named_child_count( bodyDecl );
    for( std::uint32_t i = 0; i < named; ++i )
    {
        const TSNode child = ts_node_named_child( bodyDecl, i );
        const char*  t     = ts_node_type( child );
        if( kindIs( t, "tf_port_list" ) )
        {
            count += svNamedChildrenOfKind( child, "tf_port_item" );
        }
        else if( kindIs( t, "tf_item_declaration" ) )
        {
            count += svBodyItemPortCount( child );
        }
    }
    return count;
}

// A generic type-parameter container: the parameter lists inside it belong to the CONSTRAINT, not the
// callable — Go `func F[T interface{ M(a, b int) }](x int)` read params=2 for 1, and the TS
// `function f<T extends (a, b) => void>(x)` / Rust `fn f<T: Fn(i32, i32)>(x)` twins read the same (#937
// review). No Lang:: test: the two spellings are the grammars' own (Go/C# type_parameter_list; TS/Rust/Java/
// Kotlin/Swift type_parameters) and no callable's own list nests inside either. A Go method's receiver list
// is outside both; countParams skips it as no parameter (GO-RECEIVER-PARAMS).
// The ONE skip rule of the first-parameter-list search (countParams, cc_paramShape): past the depth bound (params live
// near the signature), or inside a type-parameter list (never the def node itself), whose constraint can hold a
// signature with a list of its own.
inline bool cc_paramSearchSkips( TSNode n, TSNode defNode, std::uint16_t depth ) noexcept
{
    if( depth > 12 || n.id == defNode.id )
    {
        return depth > 12;
    }
    const char* t = ts_node_type( n );
    return kindIs( t, "type_parameter_list" ) || kindIs( t, "type_parameters" );
}
// How many parameters one parameter node declares: max( direct name identifiers, 1 ) for a parameter_declaration /
// variadic_parameter_declaration, else 1. Go groups neighbouring parameters under one type: `a, b int` is ONE
// declaration holding two name identifiers, and counting declarations read it as one parameter beside its split
// twin's two (#937). Blank `_` counts as a name; an unnamed Go parameter (`func(int, string)`) has none and is still
// one; a C-family declaration holds at most one direct identifier (its declarator), so those counts do not move.
inline std::uint32_t declarationNames( TSNode decl, TSTreeCursor& cur )
{
    const char* dt = ts_node_type( decl );
    if( !kindIs( dt, "parameter_declaration" ) && !kindIs( dt, "variadic_parameter_declaration" ) )
    {
        return 1u;
    }
    std::uint32_t names = 0;
    forEachChild( decl, cur, [ & ]( TSNode kid )
    {   const char* kt = ts_node_type( kid );
        names += ( kindIs( kt, "identifier" ) || kindIs( kt, "blank_identifier" ) ) ? 1u : 0u;
        return true; } );
    return std::max<std::uint32_t>( names, 1u );
}
// The formal parameters among one parameter list's direct children `kids` (of list kind `listKind`): every named child
// but a comment. Kotlin's function_value_parameters counts `parameter` children ONLY: a parameter's own modifiers
// (`vararg`) and its default-value expression are SIBLINGS of the `parameter` node in this grammar, not nested inside it,
// so the generic "every named child" rule reads 3 real params as 5 (verified on a real parse before this rule was written).
// Saturates at the uint16 maximum: a generated list may hold more children, and the count must never wrap.
// A Go grouped declaration (`a, b int`) counts its names (declarationNames, #937); `cur` walks its children.
inline std::uint16_t countListParams( const std::vector<TSNode>& kids, const char* listKind, TSTreeCursor& cur )   // A4-F25: NOT noexcept (forEachChild)
{
    const bool    kotlinList = kindIs( listKind, "function_value_parameters" );
    std::uint32_t count      = 0;
    for( const TSNode c : kids )
    {
        const char* ct = ts_node_type( c );
        const bool  counted = ts_node_is_named( c ) && ( kotlinList ? kindIs( ct, "parameter" ) : !kindIs( ct, "comment" ) );
        count += counted ? declarationNames( c, cur ) : 0u;   // '(', ')', ',' are unnamed; a comment inside the list is no parameter
    }
    return std::uint16_t( std::min<std::uint32_t>( count, std::numeric_limits<std::uint16_t>::max() ) );
}
// a named parameter node (skip `self`/`this`-only? no — count as written, deterministic). Anonymous separators
// (',', '(', ')') are unnamed → excluded by ts_node_is_named.
// GO-RECEIVER-PARAMS: a Go method_declaration holds TWO parameter_lists, the `receiver` field `(b *Box)` first and the
// `parameters` field second; the receiver is not an argument a call passes, so the def's own `receiver` field is skipped
// and the search goes on to the real list. The grammar's own field decides, no language branch: of the vendored grammars
// only Go's method_declaration and Kotlin's extension function_declaration carry a `receiver` field on a def, and Kotlin's
// holds a type, no list, so its count is unchanged. A def with no receiver field gets a null node, which no visited node
// equals (ts_node_eq compares tree and id). Gate: test/goreceiverparamscheck.sh.
inline std::uint16_t countParams( TSNode defNode )   // A4-F25: NOT noexcept — allocates (see cc_walk)
{
    const TSNode receiver = fieldChild( defNode, NodeField::Receiver );   // null for every def but a Go method / Kotlin extension
    // bounded pre-order search for the FIRST parameter list inside the def; then count its named children.
    struct PF { TSNode n; std::uint16_t depth; };
    std::vector<PF> stack;
    stack.reserve( 32 );
    stack.push_back( { defNode, 0 } );
    ChildCursor         cursor( defNode );
    std::vector<TSNode> kids;
    kids.reserve( 32 );
    while( !stack.empty() )
    {
        const PF f = stack.back();
        stack.pop_back();
        // re-derivation bound (2026-09-10): tripped 97 times over 15,926 symbols but deepest found param list was depth 6;
        // raising to 64/256 yielded identical 12,785 params, proving bound is inert (measured C++/mixed, not at scale)
        if( cc_paramSearchSkips( f.n, defNode, f.depth ) || ts_node_eq( f.n, receiver ) )
        {
            continue; // params live near the signature; bound the search; a constraint's list is not the callable's own (#937); a method receiver is no parameter (skip its subtree)
        }
        const char* t = ts_node_type( f.n );
        if( kindIs( t, "function_body_declaration" ) || kindIs( t, "task_body_declaration" ) )   // SystemVerilog only
        {
            return std::uint16_t( std::min<std::uint32_t>( svTfPortCount( f.n ), std::numeric_limits<std::uint16_t>::max() ) );
        }
        collectChildren( f.n, cursor.cur, kids );           // one collection serves both arms below
        if( f.n.id != defNode.id && cc_isParamList( t ) )   // don't treat the def node itself as a param list
        {
            return countListParams( kids, t, cursor.cur );
        }
        for( std::size_t i = kids.size(); i > 0; --i )
        {
            stack.push_back( { kids[i - 1], std::uint16_t( f.depth + 1 ) } );
        }
    }
    return 0;
}

// SWIFT-PARAMS: the parameter count of a def whose grammar has no list node (LangFacts::defChildParams names the kind): its
// own direct children of `paramKind`. Only direct children, so a closure's parameters in the body and a function type's in a
// parameter's annotation are never counted. Saturates at the uint16 maximum like countParams. Gate: test/swiftparamscheck.sh.
inline std::uint16_t countDefChildParams( TSNode defNode, std::string_view paramKind )   // NOT noexcept — the cursor allocates
{
    std::uint32_t count = 0;
    ChildCursor   cursor( defNode );
    forEachChild( defNode, cursor.cur, [ & ]( TSNode c )
    {
        count += ( ts_node_is_named( c ) && paramKind == ts_node_type( c ) ) ? 1u : 0u;
        return true;
    } );
    return std::uint16_t( std::min<std::uint32_t>( count, std::numeric_limits<std::uint16_t>::max() ) );
}

// B2.2 MINIMUM ARITY — the per-language DATA, one sparse family-owned row per language that takes part (the
// lang-specific-layer tier-3 shape: a MISSING row means the language has no lower bound). A row names the
// parameter-list children that are NOT a required argument:
//   * `defaulted`          — a child of this kind carries a default value (C++ `int b = 1`, Python `y=1`, TS `b?`);
//   * `defaultedWithValue` — a child of this kind carries one when it has a `value` field (TS `b = 2`);
//   * `notParam`           — a child of this kind is no parameter at all (Python's bare `*` and `/` separators);
//   * `soleVoid`           — a list whose ONLY parameter reads exactly this text has no parameter (C++ `f(void)`);
//   * `receiverChild`      — a child holding a node of this kind is never passed (TS `this: T`) → NO minimum;
//   * `decoratedParent`    — a def whose PARENT is this kind is decorated; a decorator may supply arguments → NO minimum;
//   * `selfOwner`          — a def whose nearest enclosing class-or-function scope is this kind is a method whose first
//                            parameter (`self`/`cls`) the call omits → NO minimum. Python tags every `def`
//                            @definition.function, so SymKind::Method never marks a Python method and the kind gate
//                            below cannot see one; the parse tree can.
//   * `fnValue`            — a parameter list owned by a function VALUE of this kind (TS arrow / function expression,
//                            Python lambda) bound to the def's name gets a minimum only when the arrow's own list IS
//                            the call's contract: the value is the binding's `value` directly (no `as`/`satisfies` cast,
//                            no wrapper), the binding carries no `type` annotation, and every parameter carries its own
//                            `type`. Otherwise the signature lives elsewhere — hono `header: SetHeaders = (name, value,
//                            options) => …` takes `value?`/`options?` from SetHeaders, and an untyped parameter is
//                            contextually typed — so the arrow's parameter count says nothing about optionality → NO minimum.
// Every kind name is the vendored grammar's own (third_party/deps/<lang>/src/parser.c symbol table). Languages
// WITHOUT a row, each for a stated reason: JavaScript (a call may legally pass fewer arguments than declared);
// Swift (a trailing closure is an argument outside the list callArity counts); Kotlin, C#, PHP, Ruby, Dart and the
// rest (no call-comparable arity at all: cc_paramShape's language gate below). Their paramsMin is 0, so the
// resolver never drops one of their candidates for too FEW arguments — exactly the behaviour before this table.
struct ParamMinLang
{
    Lang             lang;
    std::string_view defaulted[2];
    std::string_view defaultedWithValue;
    std::string_view notParam[2];
    std::string_view soleVoid;
    std::string_view receiverChild;
    std::string_view decoratedParent;
    std::string_view selfOwner;
    std::string_view fnValue[2];
};
inline constexpr ParamMinLang kParamMinLangs[] = {
    { Lang::Cpp,        { "optional_parameter_declaration", {} },        {},                   { {}, {} },                                     "void", {},     {},                     {},                 { {}, {} } },
    { Lang::Java,       { {}, {} },                                      {},                   { {}, {} },                                     {},     {},     {},                     {},                 { {}, {} } },   // no default parameters
    { Lang::Python,     { "default_parameter", "typed_default_parameter" }, {},                { "keyword_separator", "positional_separator" }, {},     {},     "decorated_definition", "class_definition", { "lambda", {} } },
    { Lang::TypeScript, { "optional_parameter", {} },                    "required_parameter", { {}, {} },                                     {},     "this", {},                     {},                 { "arrow_function", "function_expression" } },
};
// Is `def` a member of an `owner`-kind node: the nearest enclosing `owner` or function is `owner`. The walk has no
// depth cap — a class body may hold a def under any number of `if`/`try`/`with`/`else` blocks and a decorator wrapper
// (a fixed hop count missed `class A:\n  if X:\n    def m(self, a)`, counted `self` and dropped the real method); it
// stops at the first function, since a def nested in a method's body is a closure, not a member.
inline bool ownedBy( TSNode def, std::string_view owner ) noexcept
{
    for( TSNode p = parentOf( def ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const std::string_view t = ts_node_type( p );
        if( t == owner )
        {
            return true;
        }
        if( t.find( "function" ) != std::string_view::npos )
        {
            return false;
        }
    }
    return false;
}
inline bool paramKindIn( std::string_view t, const std::string_view ( &kinds )[2] ) noexcept
{
    return ( !kinds[0].empty() && t == kinds[0] ) || ( !kinds[1].empty() && t == kinds[1] );
}

// B2.2 CALL-COMPARABLE ARITY + MINIMUM. `exact`: is `params` a FIXED arity that can be compared 1:1 against a call
// site's positional-argument count? True ONLY when EVERY qualifying condition holds, so the safe default (any
// uncertainty) is FALSE → the resolver never drops that candidate for too MANY arguments. Conditions:
//   * the language is one whose method params do NOT include an implicit receiver AND whose default/variadic
//     forms we can positively detect (C++/Java/Swift/TS/JS). Python is filterable for FREE FUNCTIONS only —
//     a Python/Ruby METHOD lists `self`/`cls`, which the call site omits, so a naive count is off by one.
//   * the def actually HAS a parameter-list node (an empty `()` counts — a real 0-arity), and
//   * that list contains NO variadic (`...`, `*args`/`**kwargs`, Java `...`, rest `...x`) and NO defaulted /
//     optional parameter (`= v`, TS `x?`) — any of which makes the accepted arity a RANGE, not a point.
// `minimum`: the fewest arguments a call can pass — the list's parameters minus its defaulted ones and minus what is
// no parameter (kParamMinLangs). 0 = no lower bound known: no row, a variadic or implicit-self list, a receiver
// parameter, a decorated def, a Python method, a function value typed elsewhere, or no list. The resolver takes the minimum over this def AND every declaration of
// it (graph.h paramsMinAcrossDeclarations), because C++ may put the default on a separate prototype only.
// A bounded pre-order scan of the FIRST parameter list mirrors countParams; deterministic.
struct ParamShape
{
    bool          exact   = false;
    std::uint16_t minimum = 0;
};
inline ParamShape cc_paramShape( TSNode defNode, Lang lang, SymKind kind, std::string_view src )   // NOT noexcept — allocates
{
    // language / kind gate — see the header. Only these emit a filterable arity.
    const bool langOk =    lang == Lang::Cpp || lang == Lang::Java || lang == Lang::Swift
                        || lang == Lang::TypeScript || lang == Lang::JavaScript || lang == Lang::Python;
    if( !langOk )
    {
        return {};
    }
    if( ( lang == Lang::Python || lang == Lang::Ruby ) && kind == SymKind::Method )
    {
        return {}; // implicit self/cls
    }
    const ParamMinLang* row = findByField( kParamMinLangs, &ParamMinLang::lang, lang );   // nullptr = no row: no lower bound

    // an "elastic" (variadic / default / optional) node kind or token makes the arity a RANGE → not filterable.
    const auto isElastic = []( const char* t ) noexcept
    {
        return    std::strstr( t, "variadic" ) != nullptr || std::strstr( t, "splat" )   != nullptr
               || std::strstr( t, "spread" )   != nullptr || std::strstr( t, "optional" )!= nullptr
               || std::strstr( t, "default" )  != nullptr || kindIs( t, "rest_pattern" )
               || kindIs( t, "..." ) || kindIs( t, "=" );
    };
    // a direct child of the list that its row says carries a default; its subtree is not scanned for elastic forms
    // (its own `=` / kind name is what the scan would find), it only makes the arity a range.
    const auto isDefaulted = [ row ]( TSNode c ) noexcept
    {
        if( row == nullptr )
        {
            return false;
        }
        const std::string_view t = ts_node_type( c );
        return paramKindIn( t, row->defaulted )
            || ( !row->defaultedWithValue.empty() && t == row->defaultedWithValue && !ts_node_is_null( fieldChild( c, NodeField::Value ) ) );
    };

    struct PF { TSNode n; std::uint16_t depth; };
    std::vector<PF> stack;
    stack.reserve( 32 );
    stack.push_back( { defNode, 0 } );
    ChildCursor         cursor( defNode );
    std::vector<TSNode> kids;
    kids.reserve( 32 );
    while( !stack.empty() )
    {
        const PF f = stack.back();
        stack.pop_back();
        // re-derivation bound (2026-09-10): see countParams
        if( cc_paramSearchSkips( f.n, defNode, f.depth ) )
        {
            continue;
        }
        const char* t = ts_node_type( f.n );
        if( f.n.id != defNode.id && cc_isParamList( t ) )       // the FIRST parameter list — classify and scan it
        {
            collectChildren( f.n, cursor.cur, kids );           // the list's direct children — read before the scan below reuses kids
            // uint32: a generated list can hold 65,536+ children, and a wrapped `named` broke the ASSUME below.
            std::uint32_t named = 0, defaulted = 0, notParam = 0;
            bool          elastic = false, receiver = false, untyped = false;
            TSNode        lone{};
            struct QF { TSNode n; std::uint16_t depth; };
            std::vector<QF> q;
            q.reserve( 32 );
            for( const TSNode c : kids )
            {
                const char* ct = ts_node_type( c );
                if( ts_node_is_named( c ) && !kindIs( ct, "comment" ) )
                {
                    ++named;
                    lone    = c;
                    untyped = untyped || ts_node_is_null( fieldChild( c, NodeField::Type ) );
                    if( isDefaulted( c ) )
                    {
                        ++defaulted;
                        continue;                              // its `=` / kind is the default, not a variadic form
                    }
                    notParam += ( row != nullptr && paramKindIn( ct, row->notParam ) ) ? 1u : 0u;
                }
                q.push_back( { c, 1 } );
            }
            while( !q.empty() && !elastic )
            {
                const QF g = q.back();
                q.pop_back();
                if( g.depth > 6 )
                {
                    continue; // param forms live shallow inside the list
                }
                const char* gt = ts_node_type( g.n );
                elastic  = isElastic( gt );
                receiver = receiver || ( g.depth == 2 && row != nullptr && !row->receiverChild.empty() && std::string_view( gt ) == row->receiverChild );
                collectChildren( g.n, cursor.cur, kids );
                for( const TSNode c : kids )
                {
                    q.push_back( { c, std::uint16_t( g.depth + 1 ) } );
                }
            }
            ParamShape shape;
            shape.exact = !elastic && defaulted == 0;
            const TSNode decoParent = parentOf( defNode );
            const bool   decorated  = row != nullptr && !row->decoratedParent.empty() && !ts_node_is_null( decoParent )
                                   && std::string_view( ts_node_type( decoParent ) ) == row->decoratedParent;
            const bool   method     = row != nullptr && !row->selfOwner.empty() && ownedBy( defNode, row->selfOwner );
            const bool   soleVoid   = row != nullptr && !row->soleVoid.empty() && named == 1 && nodeTextOf( lone, src ) == row->soleVoid;
            // a function VALUE whose signature lives elsewhere (row comment `fnValue`): annotated or cast binding, or a
            // contextually typed (untyped) parameter.
            const TSNode fnNode     = parentOf( f.n );
            const TSNode binding    = ts_node_is_null( fnNode ) ? TSNode{} : parentOf( fnNode );
            const bool   fnValue    = row != nullptr && !ts_node_is_null( fnNode ) && paramKindIn( ts_node_type( fnNode ), row->fnValue );
            const bool   typedElsewhere = fnValue
                                   && ( untyped || ts_node_is_null( binding ) || !ts_node_eq( fieldChild( binding, NodeField::Value ), fnNode )
                                        || !ts_node_is_null( fieldChild( binding, NodeField::Type ) ) );
            if( row != nullptr && !elastic && !receiver && !decorated && !method && !soleVoid && !typedElsewhere )
            {
                ASSUME( defaulted + notParam <= named );   // each counted child is one of the named ones
                shape.minimum = std::uint16_t( std::min<std::uint32_t>( named - defaulted - notParam, std::numeric_limits<std::uint16_t>::max() ) );
            }
            ENSURES( shape.minimum <= named );
            return shape;
        }
        collectChildren( f.n, cursor.cur, kids );
        for( std::size_t i = kids.size(); i > 0; --i )
        {
            stack.push_back( { kids[i - 1], std::uint16_t( f.depth + 1 ) } );
        }
    }
    return {};   // no parameter-list node found at all → can't be sure → not filterable (safe)
}

// #155 KOTLIN TRAILING LAMBDA: true when a Kotlin call_expression writes its lambda AFTER the argument list — the grammar's
// annotated_lambda directly under its call_suffix: `s.run { }`, `with( sb ) { }`, `s?.let { }`, `xs.also { }`. The lambda of
// `s.let( { } )` sits inside value_arguments, so it is NOT a trailing lambda (a disclosed floor, FalseEdgeRules' Kotlin arm).
// Not noexcept: firstChildOfKind's cursor allocates (infra/tschildren.h A4-F25).
inline bool kotlinTrailingLambda( TSNode call )
{
    const TSNode suffix = kindIs( ts_node_type( call ), "call_expression" ) ? firstChildOfKind( call, /*namedOnly=*/true, { "call_suffix" } ) : TSNode{};   // one call_suffix per call_expression
    return !ts_node_is_null( suffix ) && !ts_node_is_null( firstChildOfKind( suffix, /*namedOnly=*/true, { "annotated_lambda" } ) );
}

// The argument-list node of the call whose callee identifier is `nameNode`: walks up a bounded number of parents to the enclosing
// CALL node (the callee sits 1-2 levels below it), then takes its `arguments` field, else the first child of a known list type.
// A null node when no call or no list is found.
inline TSNode callArgumentList( TSNode nameNode ) noexcept
{
    TSNode call{};
    bool   found = false;
    TSNode n = nameNode;
    for( int hop = 0; hop < 4 && !ts_node_is_null( n ); ++hop )
    {
        const TSNode p = parentOf( n );   // the climb reads the file's cached ancestor path (infra/tsparent.h)
        if( ts_node_is_null( p ) )
        {
            break;
        }
        const char* pt = ts_node_type( p );
        if(    kindIs( pt, "call_expression" )     // C++/TS/JS/Swift
            || kindIs( pt, "call" )                // Python
            || kindIs( pt, "method_invocation" )   // Java
            || kindIs( pt, "invocation_expression" ) )   // C#
        { call = p; found = true; break; }
        n = p;
    }
    if( !found )
    {
        return TSNode{};
    }
    TSNode args = fieldChild( call, NodeField::Arguments );
    if( ts_node_is_null( args ) )
    {
        ChildCursor callCursor( call );
        forEachChild( call, callCursor.cur, [ & ]( TSNode c )
        {   const char* ct = ts_node_type( c );
            if( !kindIs( ct, "argument_list" ) && !kindIs( ct, "arguments" ) && !kindIs( ct, "value_arguments" ) ) { return true; }   // Swift
            args = c;
            return false; } );
    }
    return args;
}

// B2.2 CALL-SITE ARITY: count the positional arguments of the call whose callee identifier is `nameNode`.
// Returns { argCount, known }. `known` is true ONLY when a recognized call node + argument container is
// found for a supported language AND no spread/splat/apply/pack-expansion argument is present (which would make the count
// unreliable). Any uncertainty → { 0, false } so the resolver never arity-filters that call (zero false
// negatives). Pure-syntactic, deterministic, allocation-free. Languages: C++/Python/TS/JS/Java/Swift/C#.
inline std::pair<std::uint16_t, bool> callArity( TSNode nameNode, Lang lang, std::string_view /*src*/ ) noexcept
{
    const TSNode args = callArgumentList( nameNode );
    if( ts_node_is_null( args ) )
    {
        return { 0, false };
    }

    // count NAMED argument children; a spread / splat / apply argument makes the count unreliable → not known.
    // O(children): the `comment` skip below is itself the proof that this list's width is INPUT-set, and this
    // counter runs once per CALL SITE, so the indexed form was O(calls x C²) — arm B11, 56x its control.
    std::uint32_t count      = 0;   // wider than the uint16 result: an overflowing count is unknown below, never a wrapped known one
    bool          unreliable = false;
    ChildCursor   argsCursor( args );
    forEachChild( args, argsCursor.cur, [ & ]( TSNode c )
    {   if( !ts_node_is_named( c ) ) { return true; }                                          // '(' ')' ',' separators
        const char* ct = ts_node_type( c );
        if( kindIs( ct, "comment" ) ) { return true; }
        if(    std::strstr( ct, "splat" ) != nullptr || std::strstr( ct, "spread" ) != nullptr || kindIs( ct, "..." )
            || kindIs( ct, "parameter_pack_expansion" ) )
        {
            unreliable = true;                                    // `f(*args)` / `f(...xs)` / C++ `f(t...)` (a pack of any size) → unreliable
            return false;
        }
        ++count;
        return true; } );
    (void)lang;
    if( unreliable || count > std::numeric_limits<std::uint16_t>::max() )
    {
        return { 0, false };   // CR #586: 65,536+ arguments wrapped to a KNOWN 0 and arity-dropped the right def
    }
    return { std::uint16_t( count ), true };
}

// The KEYWORD arguments of the Python call whose callee identifier is `nameNode`, as the byte pyKwTag writes (model.h): the count
// (low 7 bits, saturating) and kCallKwOther when any keyword is spelled other than `timeout` / `block`, the two the queue
// signatures (queue.Queue.put/get, asyncio.Queue) take. Read only for the queue operations (isQueueCallName); the resolver's
// arity filter keeps counting them in argCount. 0 when there is none.
inline std::uint8_t callKeywords( TSNode nameNode, std::string_view src ) noexcept
{
    const TSNode args = callArgumentList( nameNode );
    if( ts_node_is_null( args ) )
    {
        return 0;
    }
    std::uint8_t kw = 0;
    ChildCursor  argsCursor( args );
    forEachNamedChild( args, argsCursor.cur, [ & ]( TSNode c )
    {   if( !kindIs( ts_node_type( c ), "keyword_argument" ) ) { return true; }
        const TSNode           nameN   = fieldChild( c, NodeField::Name );
        const std::uint32_t    a       = ts_node_is_null( nameN ) ? 0 : ts_node_start_byte( nameN );
        const std::uint32_t    b       = ts_node_is_null( nameN ) ? 0 : ts_node_end_byte( nameN );
        const std::string_view spelled = a < b && b <= src.size() ? src.substr( a, b - a ) : std::string_view();
        const bool             queueKw = spelled == "timeout" || spelled == "block";
        kw = std::uint8_t( std::min<unsigned>( ( kw & kCallKwCount ) + 1u, kCallKwCount ) | ( kw & kCallKwOther ) | ( queueKw ? 0u : kCallKwOther ) );
        return true; } );
    return kw;
}
}   // namespace — ingest_metrics.h section of ingest.cpp

}   // namespace rw
