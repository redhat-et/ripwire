#pragma once
// tanglelang.h — the tangle walk's per-language vocabulary (QD-TANGLE): one row per `Lang`, each a few lists of that grammar's
// node kinds plus the handful of shape facts the shared walk (ingest_metrics.h dispatch_*, steer_*, tangleBlocks_*) reads.
//
// WHY A ROW PER LANGUAGE. The walk used to ask one global list "what is this kind?", so a name meant the same thing in every
// grammar. That is wrong where grammars disagree (`case_statement` is the ARM of a C switch and the whole SWITCH in Bash) and it
// cannot hold a grammar whose kinds are bare words (Ruby's `if`, `case`, `when` are other grammars' keyword tokens). A row holds
// only its own grammar's names, reads beside every other language, and a language's gap is a missing entry in its row instead
// of a branch in the walk. Modelled on the super-linear kind's LoopLang (loopfacts.h).
//
// WHAT A ROW FEEDS (the six inputs of the tangle score; model.h tangleScore10):
//   blocks                       the body and scope containers: the block cap's top-level blocks, a declared local's scope end,
//                                and the body of an else / elif clause (a dispatch arm)
//   ifs, elseIfs, elses          the if / else-if chain: its arms are exempt when the chain is a flat dispatch
//   switches, arms               the switch dispatch exemption
//   armField                     the field that holds an if's own arm
//   stepParents, scopeEnds       the steering clock and a local's scope, where the grammar has no statement or block node
//   steerDecl                    the declaration shape the steering walk reads (code per shape: steer_noteDeclaration)
//
// THE RULES.
//   * A row lists a kind only if its grammar has it (test/tanglelangcheck.sh arm (t) reads the vendored parser.c symbol tables).
//   * No kind holds two roles in one row (static_assert below).
//   * `status` says what the walk reads: On = every input; Partial = some input is not read yet (the 12-15 coverage audit names
//     which); Off = no structured control flow, or not code.
//   * `gate` says whether a gating tangle row gates there (qdkind_tangle.h tangle_kind::tangleGateOf). It may say Gates only for an On row
//     (static_assert below): a language gates once its row is whole AND a real repository shows no real tangle lost. A Minor
//     row states its own reason (`minorWhy`, the tail of the row's why=). THIS TABLE IS THE ONE LIST of the Minor languages:
//     the help text, the docs and the gate's fixtures are checked against it (test/tanglelangcheck.sh arm (d)).
//   * A row's content is what the walk reads for cached files. kTangleLangRowsHash folds every row's kinds and shape facts,
//     and ingest_cache.h pins that hash beside kParserVer: ANY row edit fails the build until the pin moves, in the commit
//     that bumps kParserVer. (gate and minorWhy are not folded: they change a row's severity, not a cached fact.)
//   * `status` and `gate` have no default (Must<>): a row that leaves either out does not compile, so a new language cannot
//     read as "no tangle" by saying nothing.
//
// It includes lang.h, langfacts.h (for Must<>), infra/fieldid.h and infra/hashutil.h, nothing else, so both translation units read it (ingest.cpp
// the kinds, main.cpp the gate).

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "infra/fieldid.h"   // NodeField — armField
#include "infra/hashutil.h"  // kFnv1aOffset64 / kFnv1aPrime64 — kTangleLangRowsHash
#include "lang.h"
#include "langfacts.h"       // Must<T> — a column every row has to state

namespace rw
{

/// What the tangle walk reads in a language. Off: nothing (no structured control flow, or not code). Partial: at least one of the
/// score's inputs is not read yet. On: every input.
enum class TangleStatus : std::uint8_t { Off, Partial, On };

/// QD-TANGLE gating (tangle_kind::judge, qdkind_tangle.h): whether a tangle row that the kind's rules make gating gates in this language.
/// Gates: it does (exit 2). Minor: it prints as sev="minor" with the row's minorWhy in why=, never exit 2 — the walk does not yet
/// tell flat switch / if-chain dispatch and independent top-level loop pockets from real tangle here, so those rate over the bar
/// (audit 12-15, 23 false rows in these languages). NotApplicable: the language has no structured control flow (Smali) or is not
/// code, so no tangle row arises.
enum class TangleGate : std::uint8_t { Gates, Minor, NotApplicable };

/// QD-TANGLE steering locals (model.h Symbol::steer): the declaration grammar the steer walk reads a local from (ingest_metrics.h
/// steer_noteDeclaration). None: the walk reads no declaration there, so steer stays 0 and the tangle score is nesting and deep share.
/// Python's locals live until the function returns (no block closes a slot); every other shape's live until their block closes.
/// Kotlin and Swift use a `statements` list as the block. Its members advance the statement clock (the row's stepParents).
/// Dart wraps each target in an assignable_expression, and a labelled statement is one step, not two.
enum class SteerDecl : std::uint8_t { None, CFamily, Python, JsLexical, Java, CSharp, Go, Rust, Lua, Kotlin, Dart, Swift };

/// The structural role a node kind plays in one language's row. Other: none.
enum class TangleKind : std::uint8_t { Other, Block, If, Switch, CaseArm };

using TangleKinds = std::span<const std::string_view>;

inline constexpr bool tangleKindIn( TangleKinds kinds, std::string_view t ) noexcept
{
    return std::ranges::find( kinds, t ) != kinds.end();
}

struct TangleLang
{
    Lang          lang     = Lang::Unknown;
    Must<TangleStatus> status;   // required: every row says what the walk reads there
    Must<TangleGate>   gate;     // required: every row says whether its rows gate
    std::string_view minorWhy;   // a Minor row's reason, printed after "minor: tangle does not gate for lang=<tag> yet, "
    TangleKinds   blocks;        // body / scope containers
    TangleKinds   ifs;           // the if node
    TangleKinds   elseIfs;       // an else-if CLAUSE that is the if's own child and carries its own condition
    TangleKinds   elses;         // an else clause: the if's own child when it has a `body` field, else the wrapper of the linked if
    TangleKinds   switches;      // the switch / match node
    TangleKinds   arms;          // one arm of a switch
    TangleKinds   wrappers;      // transparent between an if and its else-if (no row lists one yet: the walk's reader lands with the first)
    TangleKinds   stepParents;   // the statement clock: a named child of one of these is a step. Empty: the `_statement` suffix rule
    TangleKinds   scopeEnds;     // beside `blocks`, the kinds whose end closes a local declared inside
    NodeField     armField = NodeField::Consequence;   // the if's field that holds its own arm
    bool          armsAreOwnChildren = false;          // a switch's arms are its own children, no body field holds them (Go, Kotlin, Swift, Ruby, Bash)
    SteerDecl     steerDecl = SteerDecl::None;

    /// The role of kind `t` in this language.
    constexpr TangleKind kindOf( std::string_view t ) const noexcept
    {
        return tangleKindIn( blocks, t ) ? TangleKind::Block : tangleKindIn( ifs, t ) ? TangleKind::If
             : tangleKindIn( switches, t ) ? TangleKind::Switch : tangleKindIn( arms, t ) ? TangleKind::CaseArm : TangleKind::Other;
    }
    /// Is `t` one of the kinds whose end closes a local's scope (a block, or a scopeEnds kind)?
    constexpr bool closesScope( std::string_view t ) const noexcept
    {
        return tangleKindIn( blocks, t ) || tangleKindIn( scopeEnds, t );
    }
};

// ═══ THE KIND LISTS (shared by the rows that spell them the same) ═══════════════════════════════════════════════════════════════
namespace tanglekinds
{
inline constexpr std::string_view kCompound[]       = { "compound_statement" };
inline constexpr std::string_view kBlock[]          = { "block" };
inline constexpr std::string_view kStatementBlock[] = { "statement_block" };
inline constexpr std::string_view kIfStatement[]    = { "if_statement" };
inline constexpr std::string_view kIfExpression[]   = { "if_expression" };
inline constexpr std::string_view kElifClause[]     = { "elif_clause" };
inline constexpr std::string_view kElseClause[]     = { "else_clause" };
inline constexpr std::string_view kSwitchStatement[] = { "switch_statement" };
inline constexpr std::string_view kCaseStatement[]  = { "case_statement" };   // the ARM of a C-family or PHP switch; Bash's whole switch
inline constexpr std::string_view kJsArms[]         = { "switch_case", "switch_default" };
inline constexpr std::string_view kRustSwitches[]   = { "match_expression" };
inline constexpr std::string_view kRustArms[]       = { "match_arm" };
inline constexpr std::string_view kJavaSwitches[]   = { "switch_expression" };   // Java's switch statement and expression share the node
inline constexpr std::string_view kJavaArms[]       = { "switch_block_statement_group", "switch_rule" };
inline constexpr std::string_view kCSharpSwitches[] = { "switch_statement", "switch_expression" };
inline constexpr std::string_view kCSharpArms[]     = { "switch_section" };
inline constexpr std::string_view kPhpSwitches[]    = { "switch_statement", "match_expression" };
inline constexpr std::string_view kDartSwitches[]   = { "switch_statement", "switch_expression" };
inline constexpr std::string_view kKotlinSteps[]    = { "statements", "control_structure_body" };
inline constexpr std::string_view kStatementScopes[] = { "statements", "class_body" };
inline constexpr std::string_view kGoSwitches[]     = { "expression_switch_statement", "type_switch_statement", "select_statement" };
inline constexpr std::string_view kGoArms[]         = { "expression_case", "type_case", "default_case", "communication_case" };
inline constexpr std::string_view kKotlinWhens[]    = { "when_expression" };
inline constexpr std::string_view kKotlinArms[]     = { "when_entry" };
inline constexpr std::string_view kSwiftSteps[]     = { "statements" };
inline constexpr std::string_view kSwiftArms[]      = { "switch_entry" };
inline constexpr std::string_view kRubySwitches[]   = { "case", "case_match" };   // bare words: the dispatch walk reads named nodes only
inline constexpr std::string_view kRubyArms[]       = { "when", "in_clause" };
inline constexpr std::string_view kBashArms[]       = { "case_item" };
inline constexpr std::string_view kDartArms[]       = { "switch_statement_case", "switch_statement_default", "switch_expression_case" };
inline constexpr std::string_view kGdMatches[]      = { "match_statement" };   // its `body` (match_body) holds the arms
inline constexpr std::string_view kGdArms[]         = { "pattern_section" };
inline constexpr std::string_view kPhpArms[]        = { "case_statement", "match_conditional_expression", "match_default_expression" };
inline constexpr std::string_view kPyMatches[]      = { "match_statement" };   // its `body` block holds the arms
inline constexpr std::string_view kPyCases[]        = { "case_clause" };
inline constexpr std::string_view kZigIfs[]         = { "if_statement", "if_expression" };
inline constexpr std::string_view kZigSwitches[]    = { "switch_expression" };
inline constexpr std::string_view kZigArms[]        = { "switch_case" };
}   // namespace tanglekinds

/// Why a Minor language does not gate yet: its flat switch or else-if dispatch is not read (kTangleMinorDispatch), or it is, and
/// what is left is the block cap and the steering locals, so independent top-level loops still rate as one tangle (kTangleMinorPockets).
inline constexpr std::string_view kTangleMinorDispatch = "flat dispatch is not told apart there";
inline constexpr std::string_view kTangleMinorPockets  = "independent top-level loops are not told apart there";

// ═══ THE ROWS (one per Lang, in enum order) ═════════════════════════════════════════════════════════════════════════════════
// Every kind below is the one the walk read in that language before the rows existed (the old global list, cut to each grammar's
// own symbols), with one move: Bash's `case_statement` sits in `switches`, where its grammar puts it. Its arms (`case_item`) are
// not listed yet, so a Bash case still opens no dispatch, exactly as before.
inline constexpr std::array<TangleLang, kLangCount> kTangleLangs = { {
    { .lang = Lang::Cpp, .status = TangleStatus::On, .gate = TangleGate::Gates, .blocks = tanglekinds::kCompound, .ifs = tanglekinds::kIfStatement, .elses = tanglekinds::kElseClause,
      .switches = tanglekinds::kSwitchStatement, .arms = tanglekinds::kCaseStatement, .steerDecl = SteerDecl::CFamily },
    { .lang = Lang::Python, .status = TangleStatus::On, .gate = TangleGate::Gates, .blocks = tanglekinds::kBlock, .ifs = tanglekinds::kIfStatement, .elseIfs = tanglekinds::kElifClause,
      .elses = tanglekinds::kElseClause, .switches = tanglekinds::kPyMatches, .arms = tanglekinds::kPyCases, .steerDecl = SteerDecl::Python },
    { .lang = Lang::TypeScript, .status = TangleStatus::On, .gate = TangleGate::Gates, .blocks = tanglekinds::kStatementBlock, .ifs = tanglekinds::kIfStatement, .elses = tanglekinds::kElseClause,
      .switches = tanglekinds::kSwitchStatement, .arms = tanglekinds::kJsArms, .steerDecl = SteerDecl::JsLexical },
    { .lang = Lang::Go, .status = TangleStatus::On, .gate = TangleGate::Gates, .blocks = tanglekinds::kBlock, .ifs = tanglekinds::kIfStatement,
      .switches = tanglekinds::kGoSwitches, .arms = tanglekinds::kGoArms, .armsAreOwnChildren = true, .steerDecl = SteerDecl::Go },
    { .lang = Lang::Rust, .status = TangleStatus::On, .gate = TangleGate::Gates, .blocks = tanglekinds::kBlock, .ifs = tanglekinds::kIfExpression, .elses = tanglekinds::kElseClause,
      .switches = tanglekinds::kRustSwitches, .arms = tanglekinds::kRustArms, .steerDecl = SteerDecl::Rust },
    { .lang = Lang::Swift, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch, .ifs = tanglekinds::kIfStatement, .switches = tanglekinds::kSwitchStatement,
      .arms = tanglekinds::kSwiftArms, .stepParents = tanglekinds::kSwiftSteps,
      .scopeEnds = tanglekinds::kStatementScopes, .armsAreOwnChildren = true, .steerDecl = SteerDecl::Swift },
    { .lang = Lang::ObjC, .status = TangleStatus::On, .gate = TangleGate::Gates, .blocks = tanglekinds::kCompound, .ifs = tanglekinds::kIfStatement, .elses = tanglekinds::kElseClause,
      .switches = tanglekinds::kSwitchStatement, .arms = tanglekinds::kCaseStatement, .steerDecl = SteerDecl::CFamily },
    { .lang = Lang::Markdown, .status = TangleStatus::Off, .gate = TangleGate::NotApplicable },
    { .lang = Lang::JavaScript, .status = TangleStatus::On, .gate = TangleGate::Gates, .blocks = tanglekinds::kStatementBlock, .ifs = tanglekinds::kIfStatement, .elses = tanglekinds::kElseClause,
      .switches = tanglekinds::kSwitchStatement, .arms = tanglekinds::kJsArms, .steerDecl = SteerDecl::JsLexical },
    { .lang = Lang::Bash, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch, .blocks = tanglekinds::kCompound, .ifs = tanglekinds::kIfStatement, .elseIfs = tanglekinds::kElifClause,
      .elses = tanglekinds::kElseClause, .switches = tanglekinds::kCaseStatement, .arms = tanglekinds::kBashArms, .armsAreOwnChildren = true },
    { .lang = Lang::Java, .status = TangleStatus::On, .gate = TangleGate::Gates, .blocks = tanglekinds::kBlock, .ifs = tanglekinds::kIfStatement,
      .switches = tanglekinds::kJavaSwitches, .arms = tanglekinds::kJavaArms, .steerDecl = SteerDecl::Java },
    { .lang = Lang::Ruby, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch, .blocks = tanglekinds::kBlock, .switches = tanglekinds::kRubySwitches,
      .arms = tanglekinds::kRubyArms, .armsAreOwnChildren = true },
    { .lang = Lang::Unknown, .status = TangleStatus::Off, .gate = TangleGate::NotApplicable },
    { .lang = Lang::Json, .status = TangleStatus::Off, .gate = TangleGate::NotApplicable },
    { .lang = Lang::CSharp, .status = TangleStatus::On, .gate = TangleGate::Gates, .blocks = tanglekinds::kBlock, .ifs = tanglekinds::kIfStatement,
      .switches = tanglekinds::kCSharpSwitches, .arms = tanglekinds::kCSharpArms, .steerDecl = SteerDecl::CSharp },
    { .lang = Lang::C, .status = TangleStatus::On, .gate = TangleGate::Gates, .blocks = tanglekinds::kCompound, .ifs = tanglekinds::kIfStatement, .elses = tanglekinds::kElseClause,
      .switches = tanglekinds::kSwitchStatement, .arms = tanglekinds::kCaseStatement, .steerDecl = SteerDecl::CFamily },
    { .lang = Lang::Toml, .status = TangleStatus::Off, .gate = TangleGate::NotApplicable },
    { .lang = Lang::Yaml, .status = TangleStatus::Off, .gate = TangleGate::NotApplicable },
    { .lang = Lang::Php, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch, .blocks = tanglekinds::kCompound, .ifs = tanglekinds::kIfStatement, .elses = tanglekinds::kElseClause,
      .switches = tanglekinds::kPhpSwitches, .arms = tanglekinds::kPhpArms },
    { .lang = Lang::Lua, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch, .blocks = tanglekinds::kBlock, .ifs = tanglekinds::kIfStatement,
      .stepParents = tanglekinds::kBlock, .steerDecl = SteerDecl::Lua },
    { .lang = Lang::Elixir, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch, .blocks = tanglekinds::kBlock },
    { .lang = Lang::Dart, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorPockets, .blocks = tanglekinds::kBlock, .ifs = tanglekinds::kIfStatement, .switches = tanglekinds::kDartSwitches,
      .arms = tanglekinds::kDartArms, .steerDecl = SteerDecl::Dart },
    { .lang = Lang::Kotlin, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch, .ifs = tanglekinds::kIfExpression, .switches = tanglekinds::kKotlinWhens,
      .arms = tanglekinds::kKotlinArms, .stepParents = tanglekinds::kKotlinSteps,
      .scopeEnds = tanglekinds::kStatementScopes, .armsAreOwnChildren = true, .steerDecl = SteerDecl::Kotlin },
    { .lang = Lang::GDScript, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch, .ifs = tanglekinds::kIfStatement, .elseIfs = tanglekinds::kElifClause, .elses = tanglekinds::kElseClause,
      .switches = tanglekinds::kGdMatches, .arms = tanglekinds::kGdArms },
    { .lang = Lang::Clojure, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch },
    { .lang = Lang::Proto, .status = TangleStatus::Off, .gate = TangleGate::NotApplicable },
    { .lang = Lang::Smali, .status = TangleStatus::Off, .gate = TangleGate::NotApplicable },
    { .lang = Lang::Zig, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch, .blocks = tanglekinds::kBlock, .ifs = tanglekinds::kZigIfs,
      .elses = tanglekinds::kElseClause, .switches = tanglekinds::kZigSwitches, .arms = tanglekinds::kZigArms },
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    { .lang = Lang::SystemVerilog, .status = TangleStatus::Partial, .gate = TangleGate::Minor, .minorWhy = kTangleMinorDispatch },   // optional grammar: no kind read yet (Clojure's terms)
#endif
} };

/// The row of `l`; a value past the enum (a corrupt cache byte) reads the Unknown row (Off, no kinds).
inline constexpr const TangleLang& tangleLang( Lang l ) noexcept
{
    const auto i = static_cast<std::size_t>( l );
    return kTangleLangs[ i < kLangCount ? i : static_cast<std::size_t>( Lang::Unknown ) ];
}

/// FNV-1a over every row's kinds and shape facts, in row order: what the walk reads. ingest_cache.h pins it beside kParserVer.
inline constexpr std::uint64_t kTangleLangRowsHash = []() constexpr
{
    std::uint64_t h = hashutil::kFnv1aOffset64;
    const auto byte = [ &h ]( std::uint8_t b ) constexpr { h = ( h ^ b ) * hashutil::kFnv1aPrime64; };
    for( const TangleLang& row : kTangleLangs )
    {
        for( const TangleKinds role : { row.blocks, row.ifs, row.elseIfs, row.elses, row.switches, row.arms, row.wrappers, row.stepParents, row.scopeEnds } )
        {
            for( const std::string_view kind : role )
            {
                for( const char c : kind )
                {
                    byte( static_cast<std::uint8_t>( c ) );
                }
                byte( ',' );
            }
            byte( ';' );
        }
        byte( static_cast<std::uint8_t>( row.armField ) );
        byte( row.armsAreOwnChildren ? 1 : 0 );
        byte( static_cast<std::uint8_t>( row.steerDecl ) );
        byte( static_cast<std::uint8_t>( static_cast<TangleStatus>( row.status ) ) );
    }
    return h;
}();

/// The index of the first row that breaks a table rule, or kLangCount when none does: a row sits at its own Lang index, no kind
/// holds two of the four structural roles, a Gates row is On, a NotApplicable row is Off, and a row has a minorWhy exactly when
/// it is Minor.
inline constexpr std::size_t kTangleLangFirstBadRow = []() constexpr
{
    for( std::size_t i = 0; i < kLangCount; ++i )
    {
        const TangleLang& row  = kTangleLangs[ i ];
        const TangleGate   gate   = row.gate;
        const TangleStatus status = row.status;
        bool              twoRoles = false;
        for( const TangleKinds role : { row.ifs, row.switches, row.arms } )
        {
            for( const std::string_view kind : role )
            {
                const int roles = int( tangleKindIn( row.blocks, kind ) ) + int( tangleKindIn( row.ifs, kind ) ) + int( tangleKindIn( row.switches, kind ) )
                                + int( tangleKindIn( row.arms, kind ) );
                twoRoles = twoRoles || roles != 1;
            }
        }
        if( static_cast<std::size_t>( row.lang ) != i || twoRoles || ( gate == TangleGate::Gates && status != TangleStatus::On )
            || ( ( gate == TangleGate::NotApplicable ) != ( status == TangleStatus::Off ) ) || ( ( gate == TangleGate::Minor ) == row.minorWhy.empty() ) )
        {
            return i;
        }
    }
    return kLangCount;
}();
static_assert( kTangleLangFirstBadRow == kLangCount,
               "kTangleLangs: one row per Lang in enum order, no kind in two roles, Gates needs status On, NotApplicable is status Off, Minor states its minorWhy — "
               "the compiler's note 'evaluates to A == B' gives the first bad row as A" );

// ═══ THE VALUE KINDS (shared: no grammar disagrees on them) ═════════════════════════════════════════════════════════════════
// A primitive literal (the initializer that makes an untyped declaration — Python, an untyped `let`, Go's `:=` — a primitive
// local) and a subscript (whose index is a position, not a read that steers).
inline constexpr std::string_view kTanglePrimLiterals[] = {
    "number_literal", "number", "integer", "float", "true", "false", "string", "string_literal", "char_literal",
    "decimal_integer_literal", "hex_integer_literal", "decimal_floating_point_literal", "integer_literal", "real_literal",
    "boolean_literal", "int_literal", "float_literal", "interpreted_string_literal", "raw_string_literal", "character_literal",
};
inline constexpr std::string_view kTangleSubscripts[] = {
    "subscript_expression", "subscript", "index_expression", "element_access_expression", "array_access",
    "bracket_index_expression", "indexing_expression",
};
inline bool tangle_isPrimLiteral( const char* t ) noexcept
{
    return tangleKindIn( kTanglePrimLiterals, std::string_view( t ) );
}
inline bool tangle_isSubscript( const char* t ) noexcept
{
    return tangleKindIn( kTangleSubscripts, std::string_view( t ) );
}

}   // namespace rw
