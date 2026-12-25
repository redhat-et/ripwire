#pragma once
// loopfacts.h — the super-linear quality kind's engine: ONE token reader for every language, driven by a per-language
// table (LoopLang, looplang.h), that finds the loops of each function, the costed operations inside them and how each
// operand relates to each enclosing loop, and hands order.h the facts of a site. Intra-function only (stage 1): a call's
// own cost (a helper that scans) is stage 2's, read through a callee summary; a site whose every driver is a parameter is
// computed and HELD (owner 11-28: no stage-1 row for it).
//
// PRECISION BEFORE RECALL, the defect-shape rule. A receiver whose type the function does not show, a loop whose trip
// count the reader cannot name, a file whose braces do not balance: each is "not this shape" — a stated miss, never a row.
//
// Layout (GENERIC-LOOP-FACTS §8.2): the table format, then one fenced region per lexing / block / lambda mode. A table
// lane (L-PY, L-TS, L-RS) fills ONLY its region; the engine below the regions is shared and names no language.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "defectshape.h"   // the C-family lexer (lexCpp), the token type and Span
#include "infra/sortutil.h"   // sortUnique, findSorted
#include "infra/tablelookup.h"   // isOneOf, findByField
#include "model.h"         // Lang, HashMap
#include "order.h"         // the order lattice, tiers, why= text
#include "silentcap.h"     // isConstName: what a named constant looks like (one rule with silent-cap)
#include "infra/strkern.h"   // strkern::asciiLower / lowerAsciiCopy — the house A-Z fold (one place per feature family)

namespace rw::loopfacts
{

using defectshape::Span;
using defectshape::detail::Tok;
using defectshape::detail::TokKind;
using defectshape::detail::tokIs;
using defectshape::detail::tokText;

// ═══ THE TABLE FORMAT (GENERIC-LOOP-FACTS §2) ═════════════════════════════════════════════════════════════════════════

enum class Status : std::uint8_t { Off, ReportOnly, On };
enum class LexMode : std::uint8_t { Cpp, Python, Brace };
enum class Blocks : std::uint8_t { Brace, Indent, End, Paren };
enum class HeadShape : std::uint8_t { CFor, RangeColon, ForIn, ForOf, While, Loop, DoWhile };
enum class CallbackDriver : std::uint8_t { Arg0, Receiver, ChainRoot, LastArg };
enum class LambdaForm : std::uint8_t { CppCapture, Arrow, Pipe, PyLambda };
enum class CompForm : std::uint8_t { None, Bracketed };
enum class DeclForm : std::uint8_t { TypeFirst, NameColonType, AssignOnly };

// Receiver classes, one bit each: a cost row names the classes it applies to.
enum class Cls : std::uint8_t { Unknown = 0, Seq = 1, Str = 2, Hash = 4, Tree = 8, Deque = 16, Range = 32, Shared = 64 };
using ClsMask = std::uint8_t;
inline constexpr ClsMask bit( Cls c ) noexcept { return static_cast<ClsMask>( c ); }
inline constexpr ClsMask kAnyCls = 0xFF;

enum class TypeForm : std::uint8_t { TypeName, Ctor, LiteralOpener, Macro, SuffixBrackets, PrefixAmpBracket, Turbofish, CallResult };
enum class OpForm : std::uint8_t { Free, Method, Operator, Macro, Statement, Spread, Rebuild };
enum class OpOrder : std::uint8_t { One, Log, N, NLogN };
enum class OpCls : std::uint8_t { Search, Count, FrontErase, FrontInsert, MidErase, GrowingCopy, Sort, SelfRebuild, Lookup, Append, WholePass };
enum class Operand : std::uint8_t { Receiver, Arg0, Arg1, IterPairRoot, Rhs, Accumulator };
enum class ArgCond : std::uint8_t { None, Arg0Zero, Arg0Begin, Arg1Zero, StartCarried, OneCharDelim, NoArgs };

struct LexFacts
{
    std::string_view lineComment;          // `//`, `#`, `--`
    bool             nestedBlockComments = false;
    bool             backtickTemplate    = false;   // `...${x}...`
    bool             rawStrings          = false;   // r#"..."#, @"...", `...`
    bool             lifetimes           = false;   // `'a` is a lifetime, not a char
    bool             regexLiterals       = false;   // `/re/` after an operator
};
struct HeadRow
{
    std::string_view keyword;
    HeadShape        shape = HeadShape::CFor;
};
struct CallbackRow
{
    std::string_view name;                 // as written after its qualifier: `std::for_each`, `ranges::any_of`
    CallbackDriver   driver   = CallbackDriver::Arg0;
    std::int8_t      accParam = -1;        // the accumulator parameter (reduce, fold), -1 none
    bool             cap      = false;     // take / slice( 0, k )
};
struct TypeRow
{
    std::string_view spelling;
    TypeForm         form = TypeForm::TypeName;
    Cls              cls  = Cls::Unknown;
};
// One costed operation (§2.2). Lookup is by (spelling, form); several rows may share a spelling and differ in `recv`.
struct CostRow
{
    std::string_view spelling;
    OpForm           form    = OpForm::Free;
    ClsMask          recv    = kAnyCls;
    OpOrder          order   = OpOrder::N;
    OpCls            cls     = OpCls::Search;
    Operand          operand = Operand::Arg0;
    ArgCond          argCond = ArgCond::None;
};
// §2.2 sized the row at 16 bytes with a pooled spelling id; a string_view keeps the table constexpr and readable, so the
// row is 24 (the design's shape, not its byte count: recorded in the lane's RESUME as a deviation).
static_assert( sizeof( CostRow ) == 24, "a cost row is a spelling and six one-byte fields" );
struct CapRow
{
    std::string_view spelling;             // substr, first, take, slice
    std::int8_t      limitArg = 1;         // which argument holds the limit
};
struct Paths
{
    std::span<const std::string_view> separators;   // `.`, `->`, `::`
    std::string_view                  selfWord;     // `this`, `self`
    std::string_view                  memberPrefix; // `m_`
    bool                              memberSuffix = false;   // `x_`
};

struct LoopLang
{
    Lang                               lang        = Lang::Unknown;
    Lang                               alsoLang    = Lang::Unknown;
    Status                             status      = Status::Off;
    LexMode                            lex         = LexMode::Cpp;
    LexFacts                           lexFacts{};
    Blocks                             blocks      = Blocks::Brace;
    std::span<const HeadRow>           heads;
    std::span<const CallbackRow>       callbacks;
    std::span<const std::string_view>  links;
    LambdaForm                         lambda      = LambdaForm::CppCapture;
    CompForm                           comp        = CompForm::None;
    Paths                              paths{};
    DeclForm                           decl        = DeclForm::TypeFirst;
    std::span<const TypeRow>           types;
    std::span<const CostRow>           costs;
    std::span<const std::string_view>  appenders;
    std::span<const std::string_view>  mutators;
    std::span<const CapRow>            caps;
    std::span<const std::string_view>  needles;    // the file prefilter: no needle, no scan
    std::uint32_t                      revision    = 0;   // folded into the qsnap scheme (looplang.h)
};

// ═══ THE SIZE VOCABULARY (SL-RANK) ═════════════════════════════════════════════════════════════════════════════════════
// Shared by every language for now (a per-language list joins its table later). A driver whose last segment is one of these
// nouns, or ends in one capitalised (`lowerWords`), names a small set; a root here names the whole input.
inline constexpr std::array<std::string_view, 36> kSmallSetNouns = {
    "words",  "names",  "labels",  "kinds",     "langs",      "grammars",  "exts",   "args",       "params",  "prefixes",
    "suffixes", "sufs", "levels",  "parts",     "segs",       "flags",     "modes",  "tags",       "cues",    "terms",
    "toks",   "tokens", "patterns", "pats",     "keywords",   "needles",   "separators", "alphabets", "arms",  "rules",
    "thresholds", "weights", "roots", "dirs",   "cwds",       "shown",
};
inline constexpr std::array<std::string_view, 4> kWholeInputRoots = { "ing", "m_ing", "g", "graph" };

// Does a driver label name a small set: its last segment is a small-set noun, or ends in one capitalised?
inline bool namesSmallSet( std::string_view label ) noexcept
{
    const std::size_t      dot  = label.rfind( '.' );
    const std::string_view tail = dot == std::string_view::npos ? label : label.substr( dot + 1 );
    for( const std::string_view noun : kSmallSetNouns )
    {
        if( tail == noun )
        {
            return true;
        }
        if( tail.size() > noun.size() )
        {
            const std::size_t at = tail.size() - noun.size();   // camelCase: `lowerWords` ends in `Words`
            if( tail[at] == strkern::asciiUpper( noun[0] ) && tail.substr( at + 1 ) == noun.substr( 1 ) )
            {
                return true;
            }
        }
    }
    return false;
}

// Does the operation read a byte buffer from its start or move a whole buffer (the line-from-byte-0 class)?
inline constexpr bool isByteOp( OpCls c ) noexcept
{
    return c == OpCls::Count || c == OpCls::FrontErase || c == OpCls::FrontInsert || c == OpCls::SelfRebuild || c == OpCls::GrowingCopy;
}

// ═══ ONE SITE ═════════════════════════════════════════════════════════════════════════════════════════════════════════

struct LoopSite
{
    std::uint32_t    startByte = 0;    // the costed operation (or the inner loop's head)
    order::RankKey   rank;             // its order, tier, size band and byte-op flag (the listing's key; the band omits the file path)
    std::string      text;             // identity: the order token, the operation and the heads that multiply it
    std::string_view call;             // the operation's static spelling (a table row) or "loop"
    std::string      why;
};

// What a file's scan declined, for the dogfood readout (M-U and the skip counts).
struct ScanStats
{
    std::uint32_t untyped   = 0;   // an in-loop table method on a receiver of unknown class
    std::uint32_t held      = 0;   // a T3 (parameter-only) site: computed, not printed
    std::uint32_t notLexed  = 0;   // a file the language's lexer cannot read yet (the mode is a stub)
    std::uint32_t unbalanced = 0;  // a function whose braces did not balance
    std::uint64_t reads     = 0;   // tokens the reader looked at (every accessor call and local-declaration step): the
                                   // kind's work as a count, read by test/loopcheck.sh (E) through the qscan seam (quality.h)
};

// ═══ REGION: lexing — Brace (L-TS fills regex + template; L-RS fills lifetime, raw string, nested comment) ═════════════
// Stage 1 declares the mode and lexes nothing with it: a file whose language selects `Brace` is "not lexed", so it is
// skipped whole (no row) and counted.
inline std::optional<std::vector<Tok>> lexBrace( std::string_view /*src*/, const LexFacts& /*facts*/ )
{
    return std::nullopt;
}
// ═══ END REGION: lexing — Brace ═══════════════════════════════════════════════════════════════════════════════════════

// ═══ REGION: blocks — Indent and Bracketed comprehension (L-PY fills) ═══════════════════════════════════════════════
// Stage 1 stubs: a language whose blocks are `Indent` reads no loop (no row) until its lane fills these.
inline bool indentBlocksReady() noexcept
{
    return false;
}
// ═══ END REGION: blocks — Indent and Bracketed ═══════════════════════════════════════════════════════════════════════

namespace detail
{

// What a named constant looks like: upper case, or a `k` + capital prefix (one rule with silent-cap).
inline bool isConstName( std::string_view w ) noexcept
{
    return defectshape::detail::cap::isConstName( w );
}

// Words that end an expression or open a statement: never a type before a declared name.
inline bool isStatementWord( std::string_view w ) noexcept
{
    return rw::isOneOf( w, { "return", "else", "case", "goto", "throw", "new", "delete", "co_return", "co_yield", "sizeof", "operator", "using",
                             "namespace", "typedef", "do", "if", "for", "while", "switch", "break", "continue", "default" } );
}

// One function's loop, as the reader found it.
struct Loop
{
    std::size_t                    head  = 0;       // `for` / `while` / `do` / the callback's name
    std::size_t                    hOpen = 0, hClose = 0;   // the header's parentheses (callback: its argument list)
    std::size_t                    body0 = 0, body1 = 0;    // the body, both ends inclusive
    std::size_t                    drv0 = 0, drv1 = 0;      // the driver expression [drv0, drv1)
    HeadShape                      shape    = HeadShape::CFor;
    bool                           callback = false;
    std::string_view               callName;        // a callback loop: the table row's spelling (static storage, never the source's)
    int                            parent   = -1;
    bool                           scaling  = false;   // the trip count grows with data and nothing bounds it
    bool                           whileWorklist = false;
    std::string                    driverPath;      // the driver's root path (two segments), empty when unknown
    std::string                    driverLabel;
    order::DriverClass             driverCls = order::DriverClass::Local;
    int                            itemOf    = -1;  // the enclosing loop whose item the driver is derived from
    std::vector<std::string_view>  bound;           // names the head binds (the item, the index, lambda parameters)
    std::vector<std::string_view>  locals;          // names declared inside the body
    std::vector<std::string>       appended;        // paths the body appends to (push_back, insert, +=, …)
    std::vector<std::string>       written;         // paths the body assigns, clears or otherwise rewrites
    std::vector<std::string>       reset;           // paths the body empties or refills whole (clear, assign): a fresh piece each trip
    std::vector<std::string>       drained;         // paths the body pops or erases from
    std::string                    headText;
};

struct Decl
{
    std::size_t      at  = 0;
    std::string_view name;
    Cls              cls = Cls::Unknown;
};

}   // namespace detail

// The reader of one file: tokens, bracket matches, the file's field classes, then one function at a time.
class FileReader
{
public:
    FileReader( const LoopLang& lang, std::string_view src, std::vector<Tok> toks, std::span<const Span> fnSpans )
        : lang_( lang ), src_( src ), toks_( std::move( toks ) ), fnSpans_( fnSpans )
    {
        matchBrackets();
        buildCostIndex();
        collectFields();
    }

    void scan( std::vector<LoopSite>& out, ScanStats& stats )
    {
        std::size_t lastEnd = 0;
        for( const Span& sp : fnSpans_ )   // sorted by begin, outer first: a span inside an earlier one was read with it
        {
            if( sp.begin < lastEnd && sp.end <= lastEnd )
            {
                continue;
            }
            scanFunction( sp, out, stats );
            lastEnd = std::max<std::size_t>( lastEnd, sp.end );
        }
        stats.reads += reads_;   // the constructor's passes (brackets, cost index, fields) included
    }

private:
    using Loop = detail::Loop;
    static bool isConstName( std::string_view w ) noexcept { return detail::isConstName( w ); }

    const LoopLang&       lang_;
    std::string_view      src_;
    std::vector<Tok>      toks_;
    std::span<const Span> fnSpans_;
    std::vector<std::size_t> match_;                 // each bracket's partner, npos when unmatched
    HashMap<std::string_view, std::vector<std::uint16_t>> costByName_;   // spelling -> rows, built once per file
    HashMap<std::string_view, Cls> fieldCls_;        // a name declared outside every function body -> its class (Unknown on conflict)
    // the function in hand
    std::size_t                  f0_ = 0, fOpen_ = 0, fClose_ = 0;
    std::vector<detail::Decl>    decls_;             // locals in token order
    HashMap<std::string_view, std::vector<std::uint32_t>> declsByName_;   // a local's declarations (indices into decls_), in token order
    std::vector<int>             inLoop_;            // per body token (from fOpen_): the innermost loop whose body holds it, -1 none
    std::vector<detail::Decl>    params_;
    std::vector<Loop>            loops_;
    mutable std::uint64_t        reads_ = 0;         // the reader's work so far (ScanStats::reads), bumped by the accessors

    static constexpr std::size_t npos = static_cast<std::size_t>( -1 );
    // The token n places before k, or npos when k < n: the accessors below read npos as "no token", so a look-behind at the
    // file's first token is a plain miss and never an unsigned wrap (the G1 `integer` sanitizer stops on 0 - 1).
    static constexpr std::size_t before( std::size_t k, std::size_t n = 1 ) noexcept { return k >= n ? k - n : npos; }

    // ── tokens ──
    // Every read below bumps reads_: a scaling gate compares counts, which are exact on any host, where CPU time on a shared
    // runner read 6-9x for a 4x step of linear work (LOOPCHECK-E-FLAKE). A plain member, not an atomic: one reader, one thread.
    std::string_view text( std::size_t k ) const noexcept { ++reads_; return k < toks_.size() ? tokText( src_, toks_[k] ) : std::string_view{}; }
    bool is( std::size_t k, std::string_view s ) const noexcept { ++reads_; return defectshape::detail::tokAt( src_, toks_, k, s ); }
    bool isIdent( std::size_t k ) const noexcept { ++reads_; return k < toks_.size() && toks_[k].kind == TokKind::Ident; }
    bool isOpen( std::size_t k ) const noexcept { return defectshape::detail::opensBracket( text( k ) ); }
    bool isClose( std::size_t k ) const noexcept { return defectshape::detail::closesBracket( text( k ) ); }
    std::size_t partner( std::size_t k ) const noexcept { ++reads_; return k < match_.size() ? match_[k] : npos; }

    void matchBrackets()
    {
        match_.assign( toks_.size(), npos );
        std::vector<std::size_t> stack;
        for( std::size_t k = 0; k < toks_.size(); ++k )
        {
            if( isOpen( k ) )
            {
                stack.push_back( k );
            }
            else if( isClose( k ) && !stack.empty() )
            {
                const char want = text( k )[0] == ')' ? '(' : text( k )[0] == ']' ? '[' : '{';
                if( text( stack.back() )[0] == want )
                {
                    match_[ stack.back() ] = k;
                    match_[k]              = stack.back();
                    stack.pop_back();
                }
            }
        }
    }

    void buildCostIndex()
    {
        costByName_.reserve( lang_.costs.size() );
        for( std::size_t i = 0; i < lang_.costs.size(); ++i )
        {
            costByName_[ lang_.costs[i].spelling ].push_back( static_cast<std::uint16_t>( i ) );
        }
    }

    const CostRow* costRow( std::string_view spelling, OpForm form, Cls recv ) const
    {
        const auto it = costByName_.find( spelling );
        if( it == costByName_.end() )
        {
            return nullptr;
        }
        for( const std::uint16_t i : it->second )
        {
            const CostRow& r = lang_.costs[i];
            if( r.form == form && ( r.recv == kAnyCls || ( recv != Cls::Unknown && ( r.recv & bit( recv ) ) != 0 ) ) )
            {
                return &r;
            }
        }
        return nullptr;
    }
    bool hasMethodRow( std::string_view spelling ) const
    {
        const auto it = costByName_.find( spelling );
        return it != costByName_.end()
            && std::any_of( it->second.begin(), it->second.end(), [ & ]( std::uint16_t i ) { return lang_.costs[i].form == OpForm::Method; } );
    }

    // ── types (§3) ──
    Cls clsOfTypeName( std::string_view w ) const noexcept
    {
        for( const TypeRow& t : lang_.types )
        {
            if( t.spelling == w && t.form == TypeForm::TypeName )
            {
                return t.cls;
            }
        }
        return Cls::Unknown;
    }

    // Is the identifier at `k` a declared name? Then its class from the type written before it (or the initializer of
    // `auto`), Unknown when the reader cannot tell.
    std::optional<Cls> declAt( std::size_t k, std::size_t lo ) const
    {
        if( !isIdent( k ) || k <= lo || detail::isStatementWord( text( k ) ) )
        {
            return std::nullopt;
        }
        const std::string_view nx = text( k + 1 );
        if( !( nx == "=" || nx == ";" || nx == "{" || nx == "(" || nx == "," || nx == ")" || nx == ":" || nx == "[" ) )
        {
            return std::nullopt;
        }
        std::size_t j = k - 1;
        while( j > lo && ( is( j, "&" ) || is( j, "*" ) || is( j, "&&" ) || is( j, "const" ) || is( j, "volatile" ) ) )
        {
            --j;
        }
        if( is( j, ">" ) || is( j, ">>" ) )
        {
            int depth = 0;
            for( std::size_t i = j + 1; i > lo; )
            {
                --i;   // decrement before use: the walk stops at lo without stepping below it
                depth += is( i, ">" ) ? 1 : is( i, ">>" ) ? 2 : is( i, "<" ) ? -1 : 0;
                if( depth <= 0 && is( i, "<" ) )
                {
                    return i > lo && isIdent( before( i ) ) ? clsOfTypeName( text( before( i ) ) ) : Cls::Unknown;
                }
                if( is( i, ";" ) || is( i, "{" ) || is( i, "}" ) )
                {
                    return std::nullopt;
                }
            }
            return std::nullopt;
        }
        if( !isIdent( j ) || detail::isStatementWord( text( j ) ) || is( before( j ), "." ) || is( before( j ), "->" ) )
        {
            return std::nullopt;
        }
        if( nx == "(" && !( is( before( j ), "::" ) || clsOfTypeName( text( j ) ) != Cls::Unknown || is( j, "auto" ) ) )
        {
            return std::nullopt;   // `f( x )` reads as a call, not `T x( … )`, unless the type is one the table knows
        }
        if( nx == "[" )
        {
            return Cls::Seq;   // a C array declarator
        }
        if( is( j, "auto" ) )
        {
            return initCls( k + 1 );
        }
        return clsOfTypeName( text( j ) );
    }
    // `auto x = <init>`: a string literal, or a type the table knows spelled first (`std::vector<…>{}`, `std::string( … )`).
    Cls initCls( std::size_t eq ) const noexcept
    {
        if( !is( eq, "=" ) && !is( eq, "{" ) )
        {
            return Cls::Unknown;
        }
        std::size_t i = eq + 1;
        if( i < toks_.size() && toks_[i].kind == TokKind::String )
        {
            return Cls::Str;
        }
        while( isIdent( i ) && is( i + 1, "::" ) )
        {
            i += 2;
        }
        return isIdent( i ) && ( is( i + 1, "<" ) || is( i + 1, "(" ) || is( i + 1, "{" ) ) ? clsOfTypeName( text( i ) ) : Cls::Unknown;
    }

    // Every name declared outside a function body, keyed to its class; two different classes for one name are Unknown.
    void collectFields()
    {
        std::vector<std::pair<std::uint32_t, std::uint32_t>> bodies;
        for( const Span& sp : fnSpans_ )
        {
            bodies.push_back( { sp.begin, sp.end } );
        }
        std::size_t b = 0;
        for( std::size_t k = 1; k + 1 < toks_.size(); ++k )
        {
            const std::uint32_t at = toks_[k].begin;
            while( b < bodies.size() && bodies[b].second <= at )
            {
                ++b;
            }
            if( b < bodies.size() && bodies[b].first <= at )
            {
                continue;   // inside a function (spans are in id order, which is file order for one file's definitions)
            }
            const std::optional<Cls> c = declAt( k, 0 );
            if( c && !is( k + 1, "(" ) )
            {
                const auto [ it, fresh ] = fieldCls_.try_emplace( text( k ), *c );
                if( !fresh && it->second != *c )
                {
                    it->second = Cls::Unknown;
                }
            }
        }
    }

    // ── one function ──
    void scanFunction( const Span& sp, std::vector<LoopSite>& out, ScanStats& stats )
    {
        const auto lo = rw::sortutil::lowerBound( toks_.begin(), toks_.end(), sp.begin, []( const Tok& t, std::uint32_t b ) { return t.begin < b; } );
        const auto hi = rw::sortutil::lowerBound( lo, toks_.end(), sp.end, []( const Tok& t, std::uint32_t b ) { return t.begin < b; } );
        if( hi - lo < 4 )
        {
            return;
        }
        const std::size_t first = static_cast<std::size_t>( lo - toks_.begin() );
        const std::size_t last  = static_cast<std::size_t>( hi - toks_.begin() ) - 1;
        if( !is( last, "}" ) )
        {
            return;   // a declaration, not a body
        }
        if( partner( last ) == npos || partner( last ) < first )
        {
            ++stats.unbalanced;
            return;
        }
        f0_     = first;
        fOpen_  = partner( last );
        fClose_ = last;
        collectParams();
        collectDecls();
        collectLoops();
        if( loops_.empty() )
        {
            return;
        }
        for( std::size_t i = 0; i < loops_.size(); ++i )
        {
            classifyLoop( loops_[i] );
        }
        for( std::size_t i = 0; i < loops_.size(); ++i )
        {
            loops_[i].itemOf = itemOfLoop( loops_[i], loops_[i].drv0, loops_[i].drv1 );
            loops_[i].driverCls = driverClassOf( loops_[i].driverPath, loops_[i].itemOf );
        }
        collectOps( out, stats );
    }

    void collectParams()
    {
        params_.clear();
        std::size_t open = npos;
        for( std::size_t k = f0_; k < fOpen_; ++k )
        {
            if( is( k, "(" ) && partner( k ) != npos && partner( k ) < fOpen_ )
            {
                open = k;
                break;
            }
        }
        if( open == npos )
        {
            return;
        }
        const std::size_t close = partner( open );
        for( std::size_t k = open + 1; k < close; ++k )
        {
            if( isOpen( k ) && partner( k ) != npos && !is( k, "(" ) )
            {
                k = partner( k );
                continue;
            }
            if( isIdent( k ) && ( is( k + 1, "," ) || is( k + 1, ")" ) || is( k + 1, "=" ) || is( k + 1, "[" ) ) )
            {
                const std::optional<Cls> c = declAt( k, open );
                if( c )
                {
                    params_.push_back( { k, text( k ), *c } );
                }
            }
        }
    }

    void collectDecls()
    {
        decls_.clear();
        declsByName_.clear();
        for( std::size_t k = fOpen_ + 1; k < fClose_; ++k )
        {
            const std::optional<Cls> c = declAt( k, fOpen_ );
            if( c )
            {
                declsByName_[ text( k ) ].push_back( static_cast<std::uint32_t>( decls_.size() ) );
                decls_.push_back( { k, text( k ), *c } );
            }
        }
    }

    const detail::Decl* localDecl( std::string_view name, std::size_t at ) const noexcept
    {
        const auto it = declsByName_.find( name );
        if( it == declsByName_.end() )
        {
            return nullptr;
        }
        const detail::Decl* best = nullptr;
        for( const std::uint32_t i : it->second )
        {
            ++reads_;
            if( decls_[i].at >= at )
            {
                break;
            }
            best = &decls_[i];
        }
        return best;
    }

    bool isMemberName( std::string_view w ) const noexcept
    {
        const Paths& p = lang_.paths;
        return ( !p.memberPrefix.empty() && w.size() > p.memberPrefix.size() && w.starts_with( p.memberPrefix ) )
            || ( p.memberSuffix && w.size() > 1 && w.back() == '_' );
    }

    // The class of `name` at token `at`: the nearest earlier local, then a parameter, then a field of this file.
    Cls classOf( std::string_view name, std::size_t at ) const
    {
        if( const detail::Decl* d = localDecl( name, at ) )
        {
            return d->cls;
        }
        if( const detail::Decl* p = rw::findByField( params_, &detail::Decl::name, name ) )
        {
            return p->cls;
        }
        const auto it = fieldCls_.find( name );
        return it == fieldCls_.end() ? Cls::Unknown : it->second;
    }

    // ── bodies and loops ──
    // The statement after a loop head: a braced block, or one statement up to its `;` (an if/else chain included).
    std::pair<std::size_t, std::size_t> bodyAfter( std::size_t b ) const noexcept
    {
        if( is( b, "{" ) && partner( b ) != npos )
        {
            return { b, partner( b ) };
        }
        for( std::size_t i = b; i < fClose_; ++i )
        {
            if( ( is( i, "(" ) || is( i, "[" ) ) && partner( i ) != npos )
            {
                i = partner( i );
                continue;
            }
            if( is( i, "{" ) && partner( i ) != npos )
            {
                const std::size_t e = partner( i );
                if( is( e + 1, "else" ) )
                {
                    i = e;
                    continue;
                }
                if( !is( e + 1, ";" ) && !is( e + 1, ")" ) && !is( e + 1, "," ) )
                {
                    return { b, e };
                }
                i = e;
                continue;
            }
            if( is( i, ";" ) )
            {
                return { b, i };
            }
        }
        return { b, fClose_ };
    }

    std::string joined( std::size_t a, std::size_t b, std::size_t cap = 160 ) const
    {
        // the last token to keep: the one whose end first passes `cap` characters (single-space joins)
        std::size_t width = 0;
        std::size_t last  = npos;
        for( std::size_t k = a; k < b && k < toks_.size() && width <= cap; ++k )
        {
            width += ( k > a ? 1 : 0 ) + text( k ).size();
            last = k;
        }
        return last == npos ? std::string{} : defectshape::detail::joinTokens( src_, toks_, a, last );
    }

    // The root path of the expression at [a, b): its first identifier and at most one member segment (`ing.symbols`,
    // `rule.readers`), `this->` and a leading `*`, `&`, `std::as_const(` skipped. Empty when it does not start with a name.
    std::string rootPath( std::size_t a, std::size_t b, std::size_t* rootAt = nullptr ) const
    {
        while( a < b && ( is( a, "*" ) || is( a, "&" ) || is( a, "(" ) ) )
        {
            ++a;
        }
        if( is( a, "std" ) && is( a + 1, "::" ) && ( is( a + 2, "as_const" ) || is( a + 2, "span" ) || is( a + 2, "string_view" ) ) && is( a + 3, "(" ) )
        {
            a += 4;
        }
        if( ( is( a, lang_.paths.selfWord ) && !lang_.paths.selfWord.empty() ) && ( is( a + 1, "->" ) || is( a + 1, "." ) ) )
        {
            a += 2;
        }
        if( a >= b || !isIdent( a ) || is( a + 1, "::" ) || is( a + 1, "(" ) )
        {
            return {};   // a call or a qualified name is not a container root (`std::views::filter( v, p )`, `collect( v )`)
        }
        if( rootAt != nullptr )
        {
            *rootAt = a;
        }
        std::string p( text( a ) );
        if( a + 2 < b && ( is( a + 1, "." ) || is( a + 1, "->" ) ) && isIdent( a + 2 ) && !is( a + 3, "(" ) )
        {
            p.push_back( '.' );
            p.append( text( a + 2 ) );
        }
        return p;
    }
    static std::string_view rootOf( std::string_view path ) noexcept { return path.substr( 0, path.find( '.' ) ); }

    void collectLoops()
    {
        loops_.clear();
        for( std::size_t k = fOpen_ + 1; k < fClose_; ++k )
        {
            if( !isIdent( k ) )
            {
                continue;
            }
            Loop L;
            if( ( is( k, "for" ) || is( k, "while" ) ) && is( k + 1, "(" ) && partner( k + 1 ) != npos )
            {
                if( is( k, "while" ) && k > 0 && is( before( k ), "}" ) && partner( before( k ) ) != npos && is( before( partner( before( k ) ) ), "do" ) )
                {
                    continue;   // the tail of a do-while, read at its `do`
                }
                L.head  = k;
                L.hOpen = k + 1;
                L.hClose = partner( k + 1 );
                std::tie( L.body0, L.body1 ) = bodyAfter( L.hClose + 1 );
                L.shape = is( k, "while" ) ? HeadShape::While : headShapeOf( L.hOpen, L.hClose );
            }
            else if( is( k, "do" ) && is( k + 1, "{" ) && partner( k + 1 ) != npos )
            {
                L.head  = k;
                L.body0 = k + 1;
                L.body1 = partner( k + 1 );
                if( !is( L.body1 + 1, "while" ) || !is( L.body1 + 2, "(" ) || partner( L.body1 + 2 ) == npos )
                {
                    continue;
                }
                L.hOpen  = L.body1 + 2;
                L.hClose = partner( L.hOpen );
                L.shape  = HeadShape::DoWhile;
            }
            else if( !callbackLoop( k, L ) )
            {
                continue;
            }
            if( L.body1 <= L.body0 || L.body1 > fClose_ )
            {
                continue;
            }
            L.headText = L.callback ? joined( L.head, L.drv1 ) : joined( L.head, L.hClose + 1 );
            readHead( L );
            loops_.push_back( std::move( L ) );
        }
        std::sort( loops_.begin(), loops_.end(), []( const Loop& a, const Loop& b ) { return a.head < b.head; } );
        std::vector<std::size_t> open;   // the loops whose body holds the current head, outermost first (heads are sorted)
        for( std::size_t i = 0; i < loops_.size(); ++i )
        {
            while( !open.empty() && !( loops_[open.back()].body0 <= loops_[i].head && loops_[i].head <= loops_[open.back()].body1 ) )
            {
                open.pop_back();
            }
            loops_[i].parent = open.empty() ? -1 : static_cast<int>( open.back() );
            open.push_back( i );
            readBody( loops_[i] );
        }
        inLoop_.assign( fClose_ - fOpen_ + 1, -1 );
        for( std::size_t i = 0; i < loops_.size(); ++i )   // head order: a loop is filled after every loop holding it
        {
            for( std::size_t k = loops_[i].body0 + 1; k < loops_[i].body1; ++k )
            {
                inLoop_[ k - fOpen_ ] = static_cast<int>( i );
            }
        }
    }

    HeadShape headShapeOf( std::size_t open, std::size_t close ) const noexcept
    {
        bool semi = false, colon = false;
        for( std::size_t i = open + 1; i < close; ++i )
        {
            if( isOpen( i ) && partner( i ) != npos && partner( i ) < close )
            {
                i = partner( i );
                continue;
            }
            semi  = semi || is( i, ";" );
            colon = colon || is( i, ":" );
        }
        return colon && !semi ? HeadShape::RangeColon : HeadShape::CFor;
    }

    // A call of a callback row with a lambda argument: the lambda's body is the loop body, its parameters the bound names,
    // the row's driver argument the driver.
    bool callbackLoop( std::size_t k, Loop& L ) const
    {
        if( !is( k + 1, "(" ) || partner( k + 1 ) == npos || lang_.callbacks.empty() )
        {
            return false;
        }
        const std::string spelled = qualifiedAt( k );
        const auto row = std::find_if( lang_.callbacks.begin(), lang_.callbacks.end(), [ & ]( const CallbackRow& r ) { return r.name == spelled; } );
        if( row == lang_.callbacks.end() )
        {
            return false;
        }
        const std::size_t close = partner( k + 1 );
        std::size_t       arg0End = close;
        for( std::size_t i = k + 2; i < close; ++i )
        {
            if( isOpen( i ) && partner( i ) != npos )
            {
                if( is( i, "[" ) && ( is( before( i ), "(" ) || is( before( i ), "," ) ) && lambdaAt( i, L ) )
                {
                    L.head = k;
                    L.hOpen = k + 1;
                    L.hClose = close;
                    L.callback = true;
                    L.callName = row->name;
                    L.drv0 = k + 2;
                    L.drv1 = arg0End;
                    return L.drv1 > L.drv0;
                }
                i = partner( i );
                continue;
            }
            if( is( i, "," ) && arg0End == close )
            {
                arg0End = i;
            }
        }
        return false;
    }
    bool lambdaAt( std::size_t lb, Loop& L ) const
    {
        std::size_t i = partner( lb ) + 1;
        std::size_t pOpen = npos;
        if( is( i, "(" ) && partner( i ) != npos )
        {
            pOpen = i;
            i     = partner( i ) + 1;
        }
        while( i < fClose_ && !is( i, "{" ) && !is( i, ";" ) && !is( i, "," ) && !is( i, ")" ) )
        {
            ++i;   // mutable, noexcept, -> T
        }
        if( !is( i, "{" ) || partner( i ) == npos )
        {
            return false;
        }
        L.body0 = i;
        L.body1 = partner( i );
        if( pOpen != npos )
        {
            for( std::size_t p = pOpen + 1; p < partner( pOpen ); ++p )
            {
                if( isIdent( p ) && ( is( p + 1, "," ) || is( p + 1, ")" ) ) )
                {
                    L.bound.push_back( text( p ) );
                }
            }
        }
        return true;
    }
    // `std::ranges::any_of` -> "ranges::any_of", `std::find` -> "std::find", `strlen` -> "strlen".
    std::string qualifiedAt( std::size_t k ) const
    {
        std::string s( text( k ) );
        if( k >= 2 && is( before( k ), "::" ) && isIdent( before( k, 2 ) ) )
        {
            s.insert( 0, std::string( text( before( k, 2 ) ) ) + "::" );
            if( text( before( k, 2 ) ) == "ranges" && k >= 4 && is( k - 3, "::" ) && is( k - 4, "std" ) )
            {
                return s;   // std::ranges::x is spelled ranges::x
            }
        }
        return s;
    }

    // The head's bound names and driver expression.
    void readHead( Loop& L ) const
    {
        if( L.callback )
        {
            setDriverFromRange( L, L.drv0, L.drv1 );
            return;
        }
        if( L.shape == HeadShape::RangeColon )
        {
            std::size_t colon = L.hOpen + 1;
            while( colon < L.hClose && !is( colon, ":" ) )
            {
                if( isOpen( colon ) && partner( colon ) != npos )
                {
                    for( std::size_t i = colon + 1; i < partner( colon ); ++i )
                    {
                        if( isIdent( i ) )
                        {
                            L.bound.push_back( text( i ) );   // a structured binding
                        }
                    }
                    colon = partner( colon );
                }
                ++colon;
            }
            if( colon > L.hOpen + 1 && isIdent( before( colon ) ) )
            {
                L.bound.push_back( text( before( colon ) ) );
            }
            L.drv0 = colon + 1;
            L.drv1 = L.hClose;
            setDriverFromRange( L, L.drv0, L.drv1 );
            return;
        }
        std::size_t condA = L.hOpen + 1, condB = L.hClose;
        if( L.shape == HeadShape::CFor )
        {
            std::size_t s1 = npos, s2 = npos;
            for( std::size_t i = L.hOpen + 1; i < L.hClose; ++i )
            {
                if( isOpen( i ) && partner( i ) != npos && partner( i ) < L.hClose )
                {
                    i = partner( i );
                    continue;
                }
                if( is( i, ";" ) )
                {
                    ( s1 == npos ? s1 : s2 ) = i;
                }
            }
            if( s1 == npos || s2 == npos )
            {
                return;
            }
            for( std::size_t i = L.hOpen + 1; i < s1; ++i )
            {
                if( isIdent( i ) && ( is( i + 1, "=" ) || is( i + 1, "{" ) ) )
                {
                    L.bound.push_back( text( i ) );
                }
            }
            for( std::size_t i = s2 + 1; i < L.hClose; ++i )
            {
                if( isIdent( i ) && ( is( i + 1, "++" ) || is( before( i ), "++" ) || is( i + 1, "--" ) || is( before( i ), "--" ) || is( i + 1, "+=" ) ) )
                {
                    L.bound.push_back( text( i ) );
                }
            }
            condA = s1 + 1;
            condB = s2;
        }
        L.drv0 = L.drv1 = condA;   // set by driverFromCondition to the driver's own tokens (never the counter)
        driverFromCondition( L, condA, condB );
    }

    void setDriverFromRange( Loop& L, std::size_t a, std::size_t b ) const
    {
        if( a < b && ( is( a, "{" ) || toks_[a].kind == TokKind::String ) )
        {
            return;   // an initializer list or a literal: Constant (D4 case 1)
        }
        std::size_t       at = a;
        const std::string p  = rootPath( a, b, &at );
        if( p.empty() )
        {
            return;
        }
        if( isConstName( rootOf( p ) ) || cappedRange( a, b ) )
        {
            return;   // a named constant, or a range cut to a constant: bounded
        }
        if( is( at + 1, "." ) && is( at + 2, "begin" ) )
        {
            L.driverPath = std::string( text( at ) );
        }
        else
        {
            L.driverPath = p;
        }
        L.driverLabel = L.driverPath;
        L.scaling     = true;
    }
    // `X.substr( 0, k )`, `X.first( k )`, `views::take( k )` with a literal or a named constant k.
    bool cappedRange( std::size_t a, std::size_t b ) const
    {
        for( std::size_t i = a; i + 1 < b; ++i )
        {
            for( const CapRow& c : lang_.caps )
            {
                if( is( i, c.spelling ) && is( i + 1, "(" ) && partner( i + 1 ) != npos )
                {
                    const std::size_t close = partner( i + 1 );
                    std::size_t       arg = i + 2;
                    for( std::int8_t n = 0; n < c.limitArg && arg < close; ++arg )
                    {
                        n += is( arg, "," ) ? 1 : 0;
                    }
                    if( arg < close && isLimitToken( arg ) )
                    {
                        return true;
                    }
                }
            }
        }
        return false;
    }
    bool isLimitToken( std::size_t k ) const noexcept
    {
        if( k < toks_.size() && toks_[k].kind == TokKind::Number )
        {
            return true;
        }
        while( isIdent( k ) && is( k + 1, "::" ) )
        {
            k += 2;
        }
        return isIdent( k ) && isConstName( text( k ) );
    }

    // A loop condition: a comparison against a constant caps it; `!X.empty()` is a worklist over X; `X.size()`, `X.end()`
    // or a bound variable names the driver; anything else leaves the loop unread (not scaling: a stated miss).
    void driverFromCondition( Loop& L, std::size_t a, std::size_t b ) const
    {
        if( conditionCapped( a, b ) || driverFromSize( L, a, b ) )
        {
            return;
        }
        driverFromBound( L, a, b );
    }
    // `i < kMax`, `i < 64`, `kMax > i`, `std::min( x.size(), kCap )`: the condition stops at a constant.
    bool conditionCapped( std::size_t a, std::size_t b ) const
    {
        for( std::size_t i = a; i < b; ++i )
        {
            const bool below = is( i, "<" ) || is( i, "<=" ), above = is( i, ">" ) || is( i, ">=" );
            if( ( below && capAt( i + 1 ) ) || ( above && i > a && capAt( before( i ) ) ) )
            {
                return true;   // capped: `i < kMax`, `i < 64`, `kMax > i`
            }
            if( is( i, "min" ) && is( i + 1, "(" ) && partner( i + 1 ) != npos )
            {
                for( std::size_t j = i + 2; j < partner( i + 1 ); ++j )
                {
                    if( isLimitToken( j ) && ( is( before( j ), "," ) || is( before( j ), "(" ) ) )
                    {
                        return true;   // std::min( x.size(), kCap )
                    }
                }
            }
        }
        return false;
    }
    // `!X.empty()` (a worklist over X), `X.size()`, `X.length()`, `X.end()`: the container the condition reads.
    bool driverFromSize( Loop& L, std::size_t a, std::size_t b ) const
    {
        for( std::size_t i = a; i < b; ++i )
        {
            if( is( i, "!" ) && isIdent( i + 1 ) )
            {
                std::size_t at = i + 1;
                const std::string p = rootPath( i + 1, b, &at );
                std::size_t e = at;
                while( e < b && ( is( e + 1, "." ) || is( e + 1, "->" ) ) && isIdent( e + 2 ) && !is( e + 3, "(" ) )
                {
                    e += 2;
                }
                if( ( is( e + 1, "." ) || is( e + 1, "->" ) ) && is( e + 2, "empty" ) )
                {
                    L.drv0 = i + 1;
                    L.drv1 = e + 1;
                    L.driverPath = p;
                    L.driverLabel = p;
                    L.scaling = true;
                    L.whileWorklist = L.shape == HeadShape::While || L.shape == HeadShape::DoWhile;
                    return true;
                }
            }
            if( ( is( i, "size" ) || is( i, "length" ) || is( i, "end" ) ) && is( i + 1, "(" ) && i >= 2 && ( is( before( i ), "." ) || is( before( i ), "->" ) ) )
            {
                std::size_t s = i - 2;
                while( s > a && ( is( before( s ), "." ) || is( before( s ), "->" ) ) )
                {
                    if( isIdent( before( s, 2 ) ) )
                    {
                        s -= 2;
                    }
                    else if( is( before( s, 2 ), "]" ) && partner( before( s, 2 ) ) != npos && partner( before( s, 2 ) ) > a && isIdent( before( partner( before( s, 2 ) ) ) ) )
                    {
                        s = partner( before( s, 2 ) ) - 1;   // `defs_[d].all.size()`: the subscript stays in the driver, so its item is seen
                    }
                    else
                    {
                        break;
                    }
                }
                const std::string p = rootPath( s, i - 1 );
                if( !p.empty() && !isConstName( rootOf( p ) ) )
                {
                    L.drv0 = s;
                    L.drv1 = i - 1;
                    L.driverPath = p;
                    L.driverLabel = p;
                    L.scaling = true;
                    L.whileWorklist = ( L.shape == HeadShape::While || L.shape == HeadShape::DoWhile ) && is( i, "size" );
                    return true;
                }
            }
        }
        return false;
    }
    // The identifier compared with the loop's own counter.
    void driverFromBound( Loop& L, std::size_t a, std::size_t b ) const
    {
        // a bound: the identifier compared with the loop's counter (`i < n`)
        for( std::size_t i = a; i + 1 < b; ++i )
        {
            if( ( is( i, "<" ) || is( i, "<=" ) ) && isIdent( before( i ) ) && rw::isOneOf( text( before( i ) ), L.bound ) && isIdent( i + 1 ) && !is( i + 2, "(" )
                && !is( i + 2, "." ) && !is( i + 2, "->" ) && !is( i + 2, "[" ) )
            {
                const std::string_view n = text( i + 1 );
                L.drv0 = i + 1;
                L.drv1 = i + 2;
                if( const detail::Decl* d = localDecl( n, L.head ); d != nullptr )
                {
                    if( const std::optional<std::string> from = sizeSourceOf( d->at ) )
                    {
                        L.driverPath = *from;   // `const std::size_t n = xs.size();`
                        L.driverLabel = *from;
                        L.scaling = true;
                        return;
                    }
                }
                L.driverPath = std::string( n );
                L.driverLabel = L.driverPath;
                L.scaling = true;
                return;
            }
        }
    }
    // A limit on the bound side of a comparison: a named constant (not a call), or a number of at least 2 (0 and 1 are
    // emptiness tests, `q.size() > 0`).
    bool capAt( std::size_t k ) const noexcept
    {
        if( k < toks_.size() && toks_[k].kind == TokKind::Number )
        {
            const std::string_view n = text( k );
            return !( n == "0" || n == "1" || n == "0u" || n == "1u" );
        }
        while( isIdent( k ) && is( k + 1, "::" ) )
        {
            k += 2;
        }
        return isIdent( k ) && isConstName( text( k ) ) && !is( k + 1, "(" );
    }
    // A local initialized from `X.size()`: X.
    std::optional<std::string> sizeSourceOf( std::size_t declAt ) const
    {
        if( !is( declAt + 1, "=" ) && !is( declAt + 1, "{" ) )
        {
            return std::nullopt;
        }
        for( std::size_t i = declAt + 2; i < fClose_ && !is( i, ";" ); ++i )
        {
            if( ( is( i, "size" ) || is( i, "length" ) ) && is( i + 1, "(" ) && ( is( before( i ), "." ) || is( before( i ), "->" ) ) )
            {
                const std::string p = rootPath( declAt + 2, i - 1 );
                if( !p.empty() )
                {
                    return p;
                }
            }
            if( is( i, "min" ) )
            {
                return std::nullopt;
            }
        }
        return std::nullopt;
    }

    // One pass over the body: the names it declares, the paths it appends to and the paths it rewrites.
    void readBody( Loop& L ) const
    {
        for( std::size_t k = L.body0 + 1; k < L.body1; ++k )
        {
            if( !isIdent( k ) )
            {
                continue;
            }
            if( declAt( k, L.body0 ).has_value() && !is( before( k ), "." ) && !is( before( k ), "->" ) )
            {
                L.locals.push_back( text( k ) );
            }
            if( is( before( k ), "." ) || is( before( k ), "->" ) )
            {
                if( is( k + 1, "(" ) )
                {
                    std::size_t rs = receiverStart( k - 1 );
                    const std::string p = rootPath( rs, k - 1 );
                    if( !p.empty() )
                    {
                        if( rw::isOneOf( text( k ), lang_.appenders ) )
                        {
                            L.appended.push_back( p );
                        }
                        else if( rw::isOneOf( text( k ), lang_.mutators ) )
                        {
                            L.written.push_back( p );
                            const std::string_view m = text( k );
                            if( m == "clear" || m == "assign" )
                            {
                                L.reset.push_back( p );
                            }
                            else if( m == "pop_back" || m == "pop_front" || m == "erase" )
                            {
                                L.drained.push_back( p );
                            }
                        }
                    }
                }
                continue;
            }
            const std::string_view nx = text( k + 1 );
            if( nx == "+=" )
            {
                L.appended.push_back( rootPath( k, k + 1 ) );
            }
            else if( nx == "=" || nx == "-=" || nx == "++" || nx == "--" || is( before( k ), "++" ) || is( before( k ), "--" ) )
            {
                L.written.push_back( std::string( text( k ) ) );
            }
            else if( ( nx == "." || nx == "->" ) && isIdent( k + 2 ) && is( k + 3, "=" ) )
            {
                L.written.push_back( std::string( text( k ) ) + "." + std::string( text( k + 2 ) ) );
            }
            if( is( k, "swap" ) && is( k + 1, "(" ) && partner( k + 1 ) != npos )
            {
                for( std::size_t i = k + 2; i < partner( k + 1 ); ++i )
                {
                    if( isIdent( i ) && ( is( before( i ), "(" ) || is( before( i ), "," ) ) )
                    {
                        L.written.push_back( std::string( text( i ) ) );
                    }
                }
            }
        }
        rw::sortutil::sortUnique( L.locals, rw::sortutil::svLess );
        rw::sortutil::sortUnique( L.bound, rw::sortutil::svLess );
        rw::sortutil::sortUnique( L.appended, rw::sortutil::svLess );
        rw::sortutil::sortUnique( L.written, rw::sortutil::svLess );
        rw::sortutil::sortUnique( L.reset, rw::sortutil::svLess );
        rw::sortutil::sortUnique( L.drained, rw::sortutil::svLess );
    }
    // a sorted name list (std::string or std::string_view elements, svLess order), searched by lower_bound
    template<class Names>
    static bool holds( const Names& sorted, std::string_view w ) noexcept
    {
        return rw::sortutil::findSorted( sorted, w, rw::sortutil::svLess ) != nullptr;
    }

    // The first token of the receiver ending just before the `.`/`->` at `dot`.
    std::size_t receiverStart( std::size_t dot ) const noexcept
    {
        std::size_t s = dot;
        while( s > fOpen_ + 1 )
        {
            const std::size_t p = s - 1;
            if( ( is( p, ")" ) || is( p, "]" ) ) && partner( p ) != npos )
            {
                s = partner( p );
                if( isIdent( before( s ) ) )
                {
                    --s;
                }
            }
            else if( isIdent( p ) )
            {
                s = p;
            }
            else
            {
                break;
            }
            if( s > fOpen_ + 1 && ( is( before( s ), "." ) || is( before( s ), "->" ) || is( before( s ), "::" ) ) )
            {
                --s;
                continue;
            }
            break;
        }
        return s;
    }

    // ── classes of loops and drivers ──
    void classifyLoop( Loop& L )
    {
        if( !L.scaling )
        {
            return;
        }
        if( stopsAtConstant( L ) || equalRun( L ) || carriedCursor( L ) || mergeCursor( L ) || filledOnce( L ) )
        {
            L.scaling = false;
        }
    }
    // A walk that starts at a binary search and stops when the key changes (`for( it = lower_bound( … ); … && it->k == k; ++it )`)
    // visits one key's run, not the container.
    bool equalRun( const Loop& L ) const
    {
        if( L.callback || L.shape != HeadShape::CFor )
        {
            return false;
        }
        bool searched = false, equal = false;
        for( std::size_t i = L.hOpen + 1; i < L.hClose; ++i )
        {
            searched = searched || isBinarySearch( i ) || ( isIdent( i ) && searchedLocal( text( i ), L.head ) );
            equal    = equal || is( i, "==" );
        }
        return searched && equal;
    }
    bool isBinarySearch( std::size_t k ) const noexcept { return is( k, "lower_bound" ) || is( k, "upper_bound" ) || is( k, "equal_range" ); }
    // `const auto lo = std::lower_bound( … );` before the walk: the local the head starts from is a binary search's result.
    bool searchedLocal( std::string_view name, std::size_t at ) const noexcept
    {
        const detail::Decl* const d = localDecl( name, at );
        for( std::size_t k = d != nullptr ? d->at + 1 : at; k < at && !is( k, ";" ); ++k )
        {
            if( isBinarySearch( k ) )
            {
                return true;
            }
        }
        return false;
    }
    // A cursor carried from an enclosing loop: the inner loop's counter starts at an enclosing loop's counter, and that loop's
    // body moves its counter itself (`for( i = 0; i < n; ) { end = i; while( end < n && … ) ++end; i = end; }`). The two walk
    // the container once between them.
    bool carriedCursor( const Loop& L ) const
    {
        if( L.callback || L.parent < 0 || L.shape == HeadShape::RangeColon )
        {
            return false;
        }
        std::size_t initA = npos, initB = npos;
        if( L.shape == HeadShape::CFor )
        {
            initA = L.hOpen + 1;
            initB = initA;
            while( initB < L.hClose && !is( initB, ";" ) )
            {
                ++initB;
            }
        }
        else
        {
            for( std::size_t i = L.hOpen + 1; i + 1 < L.hClose && initA == npos; ++i )
            {
                if( isIdent( i ) && ( is( i + 1, "<" ) || is( i + 1, "<=" ) || is( i + 1, "!=" ) ) )
                {
                    if( const detail::Decl* d = localDecl( text( i ), L.head ); d != nullptr && ( is( d->at + 1, "=" ) || is( d->at + 1, "{" ) ) )
                    {
                        initA = d->at + 2;
                        initB = initA;
                        while( initB < fClose_ && !is( initB, ";" ) )
                        {
                            ++initB;
                        }
                    }
                }
            }
        }
        if( initA == npos )
        {
            return false;
        }
        for( int p = L.parent; p >= 0; p = loops_[ static_cast<std::size_t>( p ) ].parent )
        {
            const Loop& P = loops_[ static_cast<std::size_t>( p ) ];
            for( std::size_t i = initA; i < initB; ++i )
            {
                if( isIdent( i ) && holds( P.bound, text( i ) ) && holds( P.written, text( i ) ) )
                {
                    return true;
                }
            }
        }
        return false;
    }
    // A lazy fill: the loop sits under `if( X.empty() )` and appends to X, so after the first enclosing trip the guard is
    // false (`if( lineStarts.empty() ) { for( b … ) lineStarts.push_back( … ); }` inside a loop over sites). It runs once.
    bool filledOnce( const Loop& L ) const
    {
        if( L.callback || L.parent < 0 )
        {
            return false;
        }
        const std::size_t outer = loops_[ static_cast<std::size_t>( L.parent ) ].body0;
        for( std::size_t k = L.head; k-- > outer + 1; )
        {
            if( !is( k, "if" ) || !is( k + 1, "(" ) || partner( k + 1 ) == npos || !is( partner( k + 1 ) + 1, "{" ) )
            {
                continue;
            }
            const std::size_t close = partner( k + 1 );
            if( partner( close + 1 ) == npos || partner( close + 1 ) < L.body1 )
            {
                continue;   // an earlier if whose block ends before this loop
            }
            // the condition is exactly `X.empty()` (no `!`, nothing else)
            const std::size_t e = close - 3;
            if( close < k + 6 || !is( before( e ), "." ) || !is( e, "empty" ) || !is( e + 1, "(" ) || !is( e + 2, ")" ) )
            {
                return false;
            }
            const std::string x = rootPath( k + 2, e - 1 );
            return !x.empty() && joined( k + 2, e - 1 ) == x && holds( L.appended, x );
        }
        return false;
    }
    // A merge cursor: a `while` whose counter is declared outside every enclosing loop, only moved forward inside them and
    // never reset (`std::size_t b = 0; for( … ) { while( b < spans.size() && spans[b].end <= at ) ++b; … }`). Its trips
    // total at most the container's size over the whole walk: not scaling.
    bool mergeCursor( const Loop& L ) const
    {
        if( L.callback || L.parent < 0 || L.shape != HeadShape::While )
        {
            return false;
        }
        std::size_t c = npos;
        for( std::size_t i = L.hOpen + 1; i + 1 < L.hClose && c == npos; ++i )
        {
            if( isIdent( i ) && ( is( i + 1, "<" ) || is( i + 1, "!=" ) ) )
            {
                c = i;
            }
        }
        if( c == npos )
        {
            return false;
        }
        const std::string_view    name = text( c );
        const detail::Decl* const d    = localDecl( name, L.head );
        if( d == nullptr )
        {
            return false;
        }
        bool moved = false;
        for( std::size_t k = L.body0 + 1; k < L.body1 && !moved; ++k )
        {
            moved = is( k, name ) && ( is( before( k ), "++" ) || is( k + 1, "++" ) || is( k + 1, "+=" ) );
        }
        for( int p = L.parent; p >= 0 && moved; p = loops_[ static_cast<std::size_t>( p ) ].parent )
        {
            const Loop& P = loops_[ static_cast<std::size_t>( p ) ];
            if( d->at > P.head && d->at < P.body1 )
            {
                return false;   // declared inside an enclosing loop: fresh on each of its trips
            }
            for( std::size_t k = P.head; k < P.body1; ++k )
            {
                if( is( k, name ) && ( is( k + 1, "=" ) || is( before( k ), "--" ) || is( k + 1, "--" ) || is( k + 1, "-=" ) ) )
                {
                    return false;   // reset or moved back on an enclosing trip
                }
            }
        }
        return moved;
    }
    // D4 case 2: inside the body, at the loop's own level, `if( … <limit> … ) break / return` against a counter the loop
    // grows or a size it reads.
    bool stopsAtConstant( const Loop& L ) const
    {
        const int self = static_cast<int>( &L - loops_.data() );
        for( std::size_t k = L.body0 + 1; k < L.body1; ++k )
        {
            if( loopAt( k ) != self )
            {
                continue;   // a stop inside a nested loop stops that loop, not this one
            }
            if( !is( k, "if" ) || !is( k + 1, "(" ) || partner( k + 1 ) == npos )
            {
                continue;
            }
            const std::size_t close = partner( k + 1 );
            bool limit = false, counted = false;
            for( std::size_t i = k + 2; i < close; ++i )
            {
                limit   = limit || ( isIdent( i ) && isConstName( text( i ) ) && !is( i + 1, "(" ) )
                       || ( isIdent( i ) && !is( before( i ), "." ) && !is( before( i ), "->" ) && !is( i + 1, "(" ) && !is( i + 1, "." ) && !is( i + 1, "->" )
                            && ( is( before( i ), ">=" ) || is( before( i ), ">" ) || is( before( i ), "==" ) ) && rw::findByField( params_, &detail::Decl::name, text( i ) ) != nullptr )   // `out.size() >= cap`
                       || ( toks_[i].kind == TokKind::Number && ( is( before( i ), ">=" ) || is( before( i ), ">" ) || is( before( i ), "==" ) || is( i + 1, "<=" ) || is( i + 1, "<" ) ) );
                counted = counted || is( i, "size" ) || ( isIdent( i ) && ( is( before( i ), "++" ) || is( i + 1, "++" ) ) )
                       || ( isIdent( i ) && holds( L.written, text( i ) ) );
            }
            std::size_t s = close + 1;
            if( is( s, "{" ) )
            {
                ++s;
            }
            if( limit && counted && ( is( s, "break" ) || is( s, "return" ) ) )
            {
                return true;
            }
        }
        return false;
    }

    // The enclosing loop whose item the expression [a, b) is derived from: it names that loop's bound name or a local the
    // loop's body declares (one alias step: `const auto& row = rows[i]`). -1 when none.
    int itemOfLoop( const Loop& L, std::size_t a, std::size_t b ) const
    {
        for( int p = L.parent; p >= 0; p = loops_[ static_cast<std::size_t>( p ) ].parent )
        {
            if( namesItemOf( loops_[ static_cast<std::size_t>( p ) ], a, b ) )
            {
                return p;
            }
        }
        if( L.callback || L.shape == HeadShape::RangeColon )
        {
            return -1;
        }
        // `for( k = off[list]; k < off[list + 1]; ++k )` with `list` the enclosing item: the bounds are that item's slice
        for( std::size_t i = L.hOpen + 1; i < L.hClose; ++i )
        {
            if( is( i, "[" ) && partner( i ) != npos && partner( i ) < L.hClose )
            {
                for( int p = L.parent; p >= 0; p = loops_[ static_cast<std::size_t>( p ) ].parent )
                {
                    if( namesItemOf( loops_[ static_cast<std::size_t>( p ) ], i + 1, partner( i ) ) )
                    {
                        return p;
                    }
                }
            }
        }
        return -1;
    }
    bool namesItemOf( const Loop& P, std::size_t a, std::size_t b ) const
    {
        for( std::size_t i = a; i < b; ++i )
        {
            if( isIdent( i ) && !is( before( i ), "." ) && !is( before( i ), "->" ) && !is( before( i ), "::" )
                && ( holds( P.bound, text( i ) ) || ( holds( P.locals, text( i ) ) && i > P.body0 && i < P.body1 ) ) )
            {
                return true;
            }
        }
        return false;
    }

    order::DriverClass driverClassOf( std::string_view path, int itemOf ) const
    {
        if( path.empty() || itemOf >= 0 )
        {
            return order::DriverClass::Local;
        }
        const std::string_view root = rootOf( path );
        if( isMemberName( root ) )
        {
            return order::DriverClass::Whole;
        }
        const bool twoSeg = path.find( '.' ) != std::string_view::npos;
        if( rw::findByField( params_, &detail::Decl::name, root ) != nullptr )
        {
            return twoSeg ? order::DriverClass::Whole : order::DriverClass::Param;
        }
        if( declsByName_.contains( root ) )
        {
            return order::DriverClass::Local;
        }
        return fieldCls_.contains( root ) ? order::DriverClass::Whole : order::DriverClass::Local;
    }

    // ── operations (D6) and their order (D5) ──
    enum class Rel : std::uint8_t { Item, Written, Grows, Invariant };

    Rel relationOf( const Loop& L, std::size_t a, std::size_t b, std::string_view path, bool wholePass = false ) const
    {
        if( namesItemOf( L, a, b ) )
        {
            return Rel::Item;
        }
        const auto has = [ & ]( const std::vector<std::string>& v ) { return holds( v, path ) || holds( v, rootOf( path ) ); };
        if( wholePass && L.whileWorklist && !L.driverPath.empty() && path == L.driverPath )
        {
            return Rel::Invariant;   // the list the loop drains, passed over whole on each trip (a sort of the work list); a
                                     // search of it stops at its first hit, so a tokenizer's `rest.find( … )` stays out
        }
        if( has( L.reset ) )
        {
            return Rel::Item;        // emptied or refilled each trip: each trip's piece is its own
        }
        if( has( L.written ) && !has( L.appended ) )
        {
            return Rel::Written;
        }
        if( has( L.appended ) )
        {
            return L.whileWorklist && has( L.written ) ? Rel::Written : Rel::Grows;
        }
        return Rel::Invariant;
    }

    struct Op
    {
        std::size_t      at = 0, a = 0, b = 0;   // the spelling's token; the operand's tokens
        std::string      path;
        std::string_view call;
        OpOrder          order = OpOrder::N;
        OpCls            cls   = OpCls::Search;
        int              ownLoop = -1;           // a loop as an operation: that loop (its enclosing loops multiply it)
        bool             rebuild = false;
    };

    void collectOps( std::vector<LoopSite>& out, ScanStats& stats )
    {
        for( std::size_t i = 0; i < loops_.size(); ++i )
        {
            const Loop& L = loops_[i];
            const bool drains = L.whileWorklist && holds( L.drained, L.driverPath ) && !holds( L.appended, L.driverPath );   // pops <= pushes
            if( L.scaling && L.parent >= 0 && !drains )
            {
                Op op;
                op.at = L.head;
                op.a = L.drv0;
                op.b = L.drv1;
                op.path = L.driverPath;
                op.call = L.callback ? L.callName : std::string_view( "loop" );   // a callback algorithm names itself (its table row)
                op.ownLoop = static_cast<int>( i );
                judge( op, out, stats );
            }
        }
        for( std::size_t k = fOpen_ + 1; k < fClose_; ++k )
        {
            Op op;
            if( readOp( k, op, stats ) )
            {
                judge( op, out, stats );
            }
        }
    }

    // The innermost loop whose body holds token k.
    int loopAt( std::size_t k ) const noexcept
    {
        return k > fOpen_ && k - fOpen_ < inLoop_.size() ? inLoop_[ k - fOpen_ ] : -1;
    }

    bool readOp( std::size_t k, Op& op, ScanStats& stats ) const
    {
        if( !isIdent( k ) || !is( k + 1, "(" ) || partner( k + 1 ) == npos )
        {
            return selfRebuild( k, op );
        }
        if( loopAt( k ) < 0 )
        {
            return false;
        }
        const std::size_t close = partner( k + 1 );
        std::vector<std::pair<std::size_t, std::size_t>> args;
        std::size_t s = k + 2;
        bool lambda = false;
        for( std::size_t i = k + 2; i <= close; ++i )
        {
            if( i < close && isOpen( i ) && partner( i ) != npos )
            {
                lambda = lambda || ( is( i, "[" ) && ( is( before( i ), "(" ) || is( before( i ), "," ) ) );
                i = partner( i );
                continue;
            }
            if( is( i, "," ) || i == close )
            {
                if( i > s )
                {
                    args.push_back( { s, i } );
                }
                s = i + 1;
            }
        }
        const bool method = is( before( k ), "." ) || is( before( k ), "->" );
        if( method )
        {
            return readMethodOp( k, args, op, stats );
        }
        const std::string spelled = qualifiedAt( k );
        const CostRow*    row     = costRow( spelled, OpForm::Free, Cls::Unknown );
        if( row == nullptr || row->order == OpOrder::One || row->order == OpOrder::Log || args.empty() )
        {
            return false;
        }
        if( lambda && std::any_of( lang_.callbacks.begin(), lang_.callbacks.end(), [ & ]( const CallbackRow& r ) { return r.name == spelled; } ) )
        {
            return false;   // read as a loop (loops are operations)
        }
        const auto [ a0, a1 ] = args[0];
        std::size_t at = a0;
        std::string p  = rootPath( a0, a1, &at );
        if( p.empty() )
        {
            return false;
        }
        if( isConstName( rootOf( p ) ) )
        {
            return false;   // a named constant table: its size is fixed (L10)
        }
        if( row->operand == Operand::IterPairRoot && ( is( at + 1, "." ) || is( at + 1, "->" ) ) && ( is( at + 2, "begin" ) || is( at + 2, "cbegin" ) || is( at + 2, "rbegin" ) ) )
        {
            p = std::string( text( at ) );
            if( a1 > at + 5 )
            {
                return false;   // `x.begin() + from`: a window from a position, not a scan from the start
            }
        }
        else if( windowed( a0, a1 ) )
        {
            return false;
        }
        op.at = k;
        op.a = a0;
        op.b = a1;
        op.path = p;
        op.call = row->spelling;
        op.order = row->order;
        op.cls = row->cls;
        return true;
    }
    // `t.substr( from, … )` with a start that is not 0, or a cut to a constant: not a scan of the whole operand.
    bool windowed( std::size_t a, std::size_t b ) const
    {
        for( std::size_t i = a; i + 2 < b; ++i )
        {
            if( ( is( i, "substr" ) || is( i, "subspan" ) ) && is( i + 1, "(" ) && !( is( i + 2, "0" ) && ( is( i + 3, "," ) || is( i + 3, ")" ) ) ) )
            {
                return true;
            }
        }
        return cappedRange( a, b );
    }

    bool readMethodOp( std::size_t k, const std::vector<std::pair<std::size_t, std::size_t>>& args, Op& op, ScanStats& stats ) const
    {
        if( !hasMethodRow( text( k ) ) )
        {
            return false;
        }
        const std::size_t rs   = receiverStart( k - 1 );
        std::size_t       at   = rs;
        const std::string path = rootPath( rs, k - 1, &at );
        if( path.empty() )
        {
            return false;
        }
        Cls cls = Cls::Unknown;
        if( at + 1 == k - 1 )
        {
            cls = classOf( text( at ), k );   // `x.find(`
        }
        else if( at + 3 == k - 1 && ( is( at + 1, "." ) || is( at + 1, "->" ) ) )
        {
            const auto it = fieldCls_.find( text( at + 2 ) );   // `a.b.find(`: the field's class in this file
            cls = it == fieldCls_.end() ? Cls::Unknown : it->second;
        }
        const CostRow* row = costRow( text( k ), OpForm::Method, cls );
        if( row == nullptr )
        {
            if( cls == Cls::Unknown )
            {
                ++stats.untyped;
            }
            return false;
        }
        if( row->order == OpOrder::One || row->order == OpOrder::Log )
        {
            return false;
        }
        const std::string recvText = joined( rs, k - 1 );
        switch( row->argCond )
        {
            case ArgCond::Arg0Begin:
                if( args.empty() || !( joined( args[0].first, args[0].second ) == recvText + " . begin ( )" || ( cls == Cls::Str && is( args[0].first, "0" ) && args[0].second == args[0].first + 1 ) ) )
                {
                    return false;
                }
                break;
            case ArgCond::Arg0Zero:
                if( args.empty() || !( is( args[0].first, "0" ) && args[0].second == args[0].first + 1 ) )
                {
                    return false;
                }
                break;
            case ArgCond::StartCarried:
                if( args.size() >= 2 )
                {
                    return false;   // a start position: carried forward by the loop, or a delimiter search from it (D6)
                }
                break;
            case ArgCond::NoArgs:
                if( !args.empty() )
                {
                    return false;
                }
                break;
            default:
                break;
        }
        op.at = k;
        op.a = rs;
        op.b = k - 1;
        op.path = path;
        op.call = row->spelling;
        op.order = row->order;
        op.cls = row->cls;
        return true;
    }

    // `s = s + x` / `s = x + s` on a string the function declares: the string is rebuilt each trip (SelfRebuild).
    bool selfRebuild( std::size_t k, Op& op ) const
    {
        if( !isIdent( k ) || !is( k + 1, "=" ) || is( before( k ), "." ) || is( before( k ), "->" ) || loopAt( k ) < 0 )
        {
            return false;
        }
        const std::string_view name = text( k );
        if( classOf( name, k ) != Cls::Str )
        {
            return false;
        }
        bool self = false, plus = false;
        for( std::size_t i = k + 2; i < fClose_ && !is( i, ";" ); ++i )
        {
            if( isOpen( i ) && partner( i ) != npos )
            {
                i = partner( i );
                continue;
            }
            self = self || ( is( i, name ) && !is( before( i ), "." ) && !is( before( i ), "->" ) );
            plus = plus || is( i, "+" );
        }
        if( !self || !plus )
        {
            return false;
        }
        op.at = k;
        op.a = k;
        op.b = k + 1;
        op.path = std::string( name );
        op.call = "operator+";
        op.cls = OpCls::SelfRebuild;
        op.rebuild = true;
        return true;
    }

    // D4 case 4: an operation in a `return`, or in an expression statement followed by break / return, runs once per call.
    // An operation inside a condition (`if( find( … ) == end ) { … }`) is not exit-coupled: the test runs every trip.
    bool exitCoupled( std::size_t k ) const noexcept
    {
        std::size_t s = k;
        while( s > fOpen_ + 1 )
        {
            const std::size_t p = s - 1;
            if( ( is( p, ")" ) || is( p, "]" ) ) && partner( p ) != npos )
            {
                s = partner( p );
                continue;
            }
            if( is( p, ";" ) || is( p, "{" ) || is( p, "}" ) )
            {
                break;
            }
            s = p;
        }
        if( is( s, "return" ) )
        {
            // a `return` inside a callback's lambda leaves the lambda, not the function: once per trip of that callback
            const int in = loopAt( s );
            return !( in >= 0 && loops_[ static_cast<std::size_t>( in ) ].callback );
        }
        for( std::size_t e = k; e < fClose_; )
        {
            if( isOpen( e ) && partner( e ) != npos )
            {
                e = partner( e ) + 1;
                continue;
            }
            if( isClose( e ) )
            {
                return false;   // the operation sits inside a bracket that is not its own: a condition, an argument
            }
            if( is( e, ";" ) )
            {
                return is( e + 1, "break" ) || is( e + 1, "return" );
            }
            ++e;
        }
        return false;
    }

    // D5 for one operation: count the enclosing scaling loops in which the operand is invariant or grows; a loop whose
    // driver is the item of its parent pairs with it (a CSR range, a worklist level) and the pair counts once.
    void judge( const Op& op, std::vector<LoopSite>& out, ScanStats& stats )
    {
        if( op.ownLoop < 0 && exitCoupled( op.at ) )
        {
            return;
        }
        if( op.ownLoop >= 0 )   // a loop as an operation runs once when its statement is in a return or is followed by break / return
        {
            const Loop& own = loops_[ static_cast<std::size_t>( op.ownLoop ) ];
            if( own.callback ? exitCoupled( own.head ) : ( is( own.body1 + 1, "break" ) || is( own.body1 + 1, "return" ) ) )
            {
                return;
            }
        }
        int inner = op.ownLoop >= 0 ? loops_[ static_cast<std::size_t>( op.ownLoop ) ].parent : loopAt( op.at );
        if( op.ownLoop >= 0 && loops_[ static_cast<std::size_t>( op.ownLoop ) ].itemOf == inner && inner >= 0 )
        {
            return;   // the inner loop walks its parent's item: the pair is one walk
        }
        std::vector<int>            counted;
        std::vector<order::Driver>  drivers;
        bool                        grows = false;
        int                         lastCounted = -1;
        for( int l = inner; l >= 0; l = loops_[ static_cast<std::size_t>( l ) ].parent )
        {
            const Loop& L = loops_[ static_cast<std::size_t>( l ) ];
            if( !L.scaling )
            {
                continue;
            }
            const Rel rel = op.rebuild ? ( holds( L.locals, op.path ) ? Rel::Item : Rel::Grows ) : relationOf( L, op.a, op.b, op.path, op.cls == OpCls::Sort || op.cls == OpCls::WholePass || op.cls == OpCls::Count );
            if( rel == Rel::Item || rel == Rel::Written )
            {
                continue;
            }
            if( lastCounted >= 0 && loops_[ static_cast<std::size_t>( lastCounted ) ].itemOf == l )
            {
                continue;   // paired with the loop already counted
            }
            grows = grows || rel == Rel::Grows;
            counted.push_back( l );
            lastCounted = l;
        }
        if( counted.empty() )
        {
            return;
        }
        order::Order o;
        o.k   = static_cast<std::uint8_t>( std::min<std::size_t>( counted.size() + 1, 9 ) );
        o.log = op.order == OpOrder::NLogN;
        if( !order::isRow( o ) )
        {
            return;
        }
        for( auto c = counted.rbegin(); c != counted.rend(); ++c )   // outermost first; a reverse iterator never steps below 0
        {
            const Loop& L = loops_[ static_cast<std::size_t>( *c ) ];
            drivers.push_back( { L.driverLabel.empty() ? std::string( "?" ) : L.driverLabel, L.driverCls } );
        }
        const order::DriverClass operandCls = grows ? order::DriverClass::Grows : op.ownLoop >= 0 ? loops_[ static_cast<std::size_t>( op.ownLoop ) ].driverCls : driverClassOf( op.path, -1 );
        drivers.push_back( { op.path, operandCls } );
        const order::Tier tier = order::tierOf( std::span<const order::DriverClass>( [ & ] {
            std::vector<order::DriverClass> v;
            for( const order::Driver& d : drivers )
            {
                v.push_back( d.cls );
            }
            return v;
        }() ) );
        if( tier == order::Tier::T3 )
        {
            ++stats.held;
            return;   // parameter-only: held until stage 2 (owner 11-28 answer 3)
        }
        LoopSite site;
        site.startByte = toks_[ op.at ].begin;
        site.rank      = { isByteOp( op.cls ), tier, bandOf( drivers ), o };
        site.call      = op.call;
        site.text      = std::string( order::orderToken( o ) ) + ' ' + std::string( op.call ) + '(' + op.path + ')';
        for( const int l : counted )
        {
            site.text.append( " @ " ).append( loops_[ static_cast<std::size_t>( l ) ].headText );
        }
        site.why = order::whyText( o, drivers, whatOf( op ) ) + " (" + std::string( order::tierName( tier ) ) + ")";
        out.push_back( std::move( site ) );
    }

    // The size band from the drivers alone (outer to inner): Small when the outer or the inner names a small set; Whole when
    // the inner is the whole input (a member, a whole-input root, or the same container as the loop around it); else Plain.
    // A test/bench file's band is the caller's to lower: the scan does not know the path.
    order::SizeBand bandOf( std::span<const order::Driver> drivers ) const
    {
        const std::string_view inner = drivers.back().label;
        if( namesSmallSet( drivers.front().label ) || namesSmallSet( inner ) )
        {
            return order::SizeBand::Small;
        }
        const std::string_view root     = rootOf( inner );
        const bool             selfPair = drivers.size() >= 2 && drivers[ drivers.size() - 2 ].label == inner;
        if( selfPair || isMemberName( root ) || rw::isOneOf( root, kWholeInputRoots ) )
        {
            return order::SizeBand::Whole;
        }
        return order::SizeBand::Plain;
    }

    static std::string whatOf( const Op& op )
    {
        const std::string c( op.call );
        switch( op.cls )
        {
            case OpCls::FrontErase:  return c + " erases at the front of " + op.path + " (every later element moves)";
            case OpCls::FrontInsert: return c + " inserts at the front of " + op.path + " (every element moves)";
            case OpCls::MidErase:    return c + " erases inside " + op.path + " (the tail moves)";
            case OpCls::SelfRebuild: return op.path + " = " + op.path + " + … copies the whole string each trip";
            case OpCls::Sort:        return c + " sorts " + op.path + " each trip";
            case OpCls::GrowingCopy: return c + " copies " + op.path + " each trip";
            case OpCls::Count:       return c + " counts over " + op.path + " from its start";
            default: break;
        }
        return op.ownLoop >= 0 ? "an inner loop walks " + op.path + " each trip" : c + " scans " + op.path + " each trip";
    }
};

// The language's sites in one file: the needle prefilter, then the language's lexer and the reader. `toks`, when given,
// is the file's C-family token list a scanner already lexed (the one lex pass the file pays).
inline std::vector<LoopSite> scanFile( const LoopLang& lang, std::string_view src, std::span<const Span> fnSpans, ScanStats& stats,
                                       const std::vector<Tok>* toks = nullptr )
{
    std::vector<LoopSite> out;
    if( lang.status == Status::Off || fnSpans.empty() )
    {
        return out;
    }
    if( !lang.needles.empty() && !defectshape::detail::holdsAnyOf( src, lang.needles ) )
    {
        return out;
    }
    std::vector<Tok> lexed;
    if( lang.lex == LexMode::Cpp )
    {
        lexed = toks != nullptr ? *toks : defectshape::detail::lexCpp( src );
    }
    else if( lang.lex == LexMode::Brace )
    {
        std::optional<std::vector<Tok>> b = lexBrace( src, lang.lexFacts );
        if( !b )
        {
            ++stats.notLexed;
            return out;
        }
        lexed = std::move( *b );
    }
    else
    {
        ++stats.notLexed;   // Python: the Indent region is a stub until L-PY fills it
        return out;
    }
    if( lang.blocks == Blocks::Indent && !indentBlocksReady() )
    {
        ++stats.notLexed;
        return out;
    }
    std::vector<Span> spans( fnSpans.begin(), fnSpans.end() );   // the caller's id order is not byte order
    std::sort( spans.begin(), spans.end(), []( const Span& a, const Span& b ) { return a.begin != b.begin ? a.begin < b.begin : a.end > b.end; } );
    FileReader( lang, src, std::move( lexed ), spans ).scan( out, stats );
    std::stable_sort( out.begin(), out.end(), []( const LoopSite& a, const LoopSite& b ) { return a.startByte < b.startByte; } );
    return out;
}

}   // namespace rw::loopfacts
