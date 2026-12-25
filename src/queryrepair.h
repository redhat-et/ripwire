#pragma once

// queryrepair.h — CLI-ERRORS (L4 trace audit, 2026-11-29): the nearest valid --graph-query for an expression the
// parser refused.
//
// MEASURED: one dead-code session (hono-17) spent 6 refused --graph-query attempts — 43 K cached tokens, 33 % of the
// session — on three shapes the closed grammar of query.h does not take: `kind:fn fan-in:0` (KEY:VALUE terms),
// `and(A,B,C)` (and/or/not take exactly two sets) and `file(all,src/utils)` / `file("src/utils")` (an unquoted
// regex; a filter with its set left out). The refusal named the character the parser expected, never an expression
// that would run. This file reads the refused text with a TOLERANT grammar and writes the strict form; the CLI seam
// offers it only after the real parser evaluated it cleanly AND every name() in it resolved, so a suggestion is never
// another refusal (test/clierrorreplaycheck.sh arms D and G).
//
// Tolerated, each rewritten into query.h's grammar:
//   KEY:VALUE terms at the TOP level, whitespace-separated, ANDed (a `::` is a qualified name, never a KEY:)
//                                                      kind:fn fan-in:0       → not(kind(all,fn),fanin(all,1))
//   n-ary and/or                                       and(A,B,C)             → and(and(A,B),C)
//   not() with one set, or more than two               not(X) → not(all,X);  not(A,B,C) → not(A,or(B,C))
//   a filter without its set                           file("x") → file(all,"x");  kind(fn) → kind(all,fn)
//   an unquoted or 'single-quoted' literal             file(all,src/utils)    → file(all,"src/utils")
//   a bare word where a set goes                       callers(foo)           → callers(name("foo"))
//   (a QUOTED "all" is such a name too, never the whole set: callers("all") → callers(name("all")))
//   spelling variants                                  fan-in|fan_in → fanin, complexity → cx, cognitive → ccx, function → fn, …
//   fan-in ZERO — fanin(S,N) keeps fan-in >= N, so N=0 is the one threshold that filters nothing, and nobody writes
//   it meaning that:                                   fanin(S,0)             → not(S,fanin(all,1))
//                                                      and(fanin(all,0),A,B)  → not(and(A,B),fanin(all,1))
//   The refusal line then says it read fanin(S,0) that way.
// No repair (""): an unknown operator, a literal holding a `"`, unbalanced parentheses, anything left unread, and an
// expression deeper or wider than kMaxQueryNesting (refused before any recursion, like the strict parser).

#include "query.h"
#include "infra/emit.h"      // rw::emitTo — the refusal lines
#include "infra/shquote.h"   // rw::shSingleQuote — the suggestion prints as a flag the user pastes
#include "infra/strkern.h"   // strkern::asciiLower / lowerAsciiCopy — the house A-Z fold (one place per feature family)

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{
namespace query
{

// One node of the tolerant parse: an operator with its arguments, or (op empty) a literal word / number / string.
struct RepairNode
{
    std::string             op;
    std::string             lit;
    std::vector<RepairNode> args;
    bool                    isQuoted = false;   // lit was written "…" or '…': a name or a value, never the keyword `all`
};

// What a repair pass learned beside its text: whether it has a strict form at all, and whether it re-read a fan-in 0.
struct RepairState
{
    bool ok        = true;
    bool faninZero = false;
};

struct RepairAlias
{
    std::string_view from, to;
};

// `word` lower-cased (and, for an operator, with `-`/`_` dropped), then mapped through `table`; a word the table does not
// hold comes back folded when `keepUnknown`, else "".
inline std::string repairFold( std::string_view word, bool dropDashes, std::span<const RepairAlias> table, bool keepUnknown )
{
    std::string w;
    for( const char ch : word )
    {
        if( !dropDashes || ( ch != '-' && ch != '_' ) )
        {
            w += strkern::asciiLower( ch );
        }
    }
    const auto hit = std::ranges::find( table, std::string_view( w ), &RepairAlias::from );
    return hit != table.end() ? std::string( hit->to ) : keepUnknown ? w : std::string();
}

// an operator spelling → query.h's operator name, or "" for none
inline std::string repairOpName( std::string_view word )
{
    static constexpr RepairAlias kOps[] = {
        { "fanin", "fanin" }, { "indegree", "fanin" }, { "cx", "cx" }, { "complexity", "cx" }, { "cyclomatic", "cx" },
        { "ccx", "ccx" }, { "cognitive", "ccx" },
        { "kind", "kind" }, { "file", "file" }, { "path", "file" }, { "name", "name" }, { "symbol", "name" },
        { "layer", "layer" }, { "callers", "callers" }, { "callees", "callees" }, { "and", "and" }, { "or", "or" },
        { "not", "not" }, { "all", "all" },
    };
    return repairFold( word, /*dropDashes=*/true, kOps, /*keepUnknown=*/false );
}

// a kind word → kindOfWord's vocabulary (the strict parser still judges the result)
inline std::string repairKindWord( std::string_view word )
{
    static constexpr RepairAlias kKinds[] = {
        { "function", "fn" }, { "func", "fn" }, { "functions", "fn" }, { "fns", "fn" }, { "class", "cls" }, { "interface", "iface" },
        { "variable", "var" }, { "section", "sec" }, { "methods", "method" },
    };
    return repairFold( word, /*dropDashes=*/false, kKinds, /*keepUnknown=*/true );
}

// The tolerant recursive-descent reader. `ok` latches false on the first shape it cannot read; `depth` is bounded by
// kMaxQueryNesting, and so is every argument list, so the reader can neither blow the stack nor go quadratic.
struct RepairParser
{
    std::string_view src;
    std::size_t      pos = 0;
    bool             ok  = true;

    void skipWs() { pos = skipQuerySpaces( src, pos ); }
    bool at( char ch ) { skipWs(); return pos < src.size() && src[pos] == ch; }

    // "..." or '...': the text between the quotes (no escapes, like query.h's quoted()).
    std::string quotedLiteral()
    {
        const char        q     = src[pos++];
        const std::size_t start = pos;
        while( pos < src.size() && src[pos] != q )
        {
            ++pos;
        }
        if( pos == src.size() )
        {
            ok = false;
            return {};
        }
        return std::string( src.substr( start, pos++ - start ) );
    }

    // A bare literal: up to a `,` or `)` at its own paren depth 0 (inside a call), or up to whitespace (a KEY:VALUE).
    std::string bareLiteral( bool stopAtSpace )
    {
        const std::size_t start = pos;
        int               depth = 0;
        for( ; pos < src.size(); ++pos )
        {
            const char ch = src[pos];
            if( ( stopAtSpace && std::isspace( static_cast<unsigned char>( ch ) ) ) || ( depth == 0 && ( ch == ',' || ch == ')' ) ) )
            {
                break;
            }
            depth += ch == '(' ? 1 : ch == ')' ? -1 : 0;
        }
        std::string_view v = src.substr( start, pos - start );
        while( !v.empty() && std::isspace( static_cast<unsigned char>( v.back() ) ) )
        {
            v.remove_suffix( 1 );
        }
        ok = ok && !v.empty();
        return std::string( v );
    }

    RepairNode literal( bool stopAtSpace )
    {
        RepairNode n;
        skipWs();
        n.isQuoted = pos < src.size() && ( src[pos] == '"' || src[pos] == '\'' );
        n.lit      = n.isQuoted ? quotedLiteral() : bareLiteral( stopAtSpace );
        return n;
    }

    // OP( ARG, ARG, … ) — `pos` is on the '('.
    RepairNode call( std::string op, std::size_t depth )
    {
        ++pos;
        RepairNode n{ std::move( op ), {}, {} };
        while( ok && !at( ')' ) )
        {
            n.args.push_back( term( false, depth + 1 ) );
            ok = ok && n.args.size() <= kMaxQueryNesting;
            if( !at( ',' ) )
            {
                break;
            }
            ++pos;
        }
        ok = ok && at( ')' );
        ++pos;
        return n;
    }

    // OP(ARG, …) | KEY:VALUE (top level only) | `all` | a literal.
    RepairNode term( bool topLevel, std::size_t depth )
    {
        ok = ok && depth <= kMaxQueryNesting;
        skipWs();
        const std::size_t start = pos;
        while( pos < src.size() && ( std::isalnum( static_cast<unsigned char>( src[pos] ) ) || src[pos] == '_' || src[pos] == '-' ) )
        {
            ++pos;
        }
        const std::size_t tokenEnd = pos;
        const std::string op       = ok ? repairOpName( src.substr( start, tokenEnd - start ) ) : std::string();
        const bool        keyValue = topLevel && pos + 1 < src.size() && src[pos] == ':' && src[pos + 1] != ':';
        if( !op.empty() && keyValue )
        {
            ++pos;
            RepairNode n{ op, {}, {} };
            n.args.push_back( literal( true ) );
            return n;
        }
        if( !op.empty() && at( '(' ) )
        {
            return call( op, depth );
        }
        if( op == "all" && !topLevel )
        {
            pos = tokenEnd;
            return RepairNode{ "all", {}, {} };
        }
        pos = start;
        return literal( topLevel );
    }
};

// How a fanin()/cx()/ccx() threshold was written: a bare `N` (the strict grammar's own reading, >= N), an explicit `>=N` / `>N`
// (at least N, N+1), or `=N` / `==N` (exactly N, which the strict grammar has no filter for).
enum class RepairCmp : std::uint8_t
{
    Bare,
    AtLeast,
    Equal,
};
struct RepairThreshold
{
    long      value = -1;   // -1 when the literal names no threshold
    RepairCmp cmp   = RepairCmp::Bare;
};
inline RepairThreshold readRepairThreshold( std::string_view lit )
{
    RepairThreshold t;
    long            bump = 0;
    if( lit.starts_with( ">=" ) ) { lit.remove_prefix( 2 ); t.cmp = RepairCmp::AtLeast; }
    else if( lit.starts_with( "==" ) ) { lit.remove_prefix( 2 ); t.cmp = RepairCmp::Equal; }
    else if( lit.starts_with( '>' ) ) { lit.remove_prefix( 1 ); t.cmp = RepairCmp::AtLeast; bump = 1; }
    else if( lit.starts_with( '=' ) ) { lit.remove_prefix( 1 ); t.cmp = RepairCmp::Equal; }
    if( lit.empty() || lit.size() > 9 || !std::ranges::all_of( lit, []( char ch ) { return std::isdigit( static_cast<unsigned char>( ch ) ) != 0; } ) )
    {
        return t;
    }
    long value = 0;
    if( std::from_chars( lit.data(), lit.data() + lit.size(), value ).ec != std::errc{} )   // <= 9 digits, checked above
    {
        return t;
    }
    t.value = value + bump;
    return t;
}
// A fan-in threshold read as "no callers": a bare 0 (fanin(all,0) as the traces meant it) or an explicit =0 / ==0. An explicit
// >=0 keeps the strict reading (every symbol).
inline bool isNoCallersThreshold( const RepairThreshold& t ) noexcept
{
    return t.value == 0 && t.cmp != RepairCmp::AtLeast;
}
// `all` in a set position: the bare word, or all with no argument (`all()`); all(x) has no strict form. A QUOTED "all" is a symbol's
// name, never the keyword (CodeRabbit #984: fanin("all",0) was hoisted into the every-symbol not()).
inline bool isRepairAll( const RepairNode& n ) noexcept
{
    return ( n.op == "all" && n.args.empty() ) || ( n.op.empty() && n.lit == "all" && !n.isQuoted );
}

inline bool isRepairFilter( const std::string& op )
{
    return op == "kind" || op == "cx" || op == "ccx" || op == "fanin" || op == "file" || op == "layer";
}

// A fan-in-zero filter over every symbol (fanin(all,0) / fanin(0) / fan-in:0): and() hoists it into one not().
inline bool isFaninZeroOnAll( const RepairNode& n )
{
    if( n.op != "fanin" || n.args.empty() || n.args.size() > 2 || !n.args.back().op.empty() || !isNoCallersThreshold( readRepairThreshold( n.args.back().lit ) ) )
    {
        return false;
    }
    return n.args.size() == 1 || isRepairAll( n.args[0] );
}

inline std::string repairSet( const RepairNode& n, RepairState& st );

// left-nested OP(OP(a,b),c) over already-written sets, built in one pass: every `OP(` up front, then the arms
inline std::string repairChain( std::string_view op, const std::vector<std::string>& sets )
{
    std::string out;
    for( std::size_t i = 1; i < sets.size(); ++i )
    {
        out += op;
        out += '(';
    }
    out += sets.front();
    for( std::size_t i = 1; i < sets.size(); ++i )
    {
        out += ',';
        out += sets[i];
        out += ')';
    }
    return out;
}

// filter( SET , ARG ), with the set defaulting to all when only the argument was written.
inline std::string repairFilter( const RepairNode& n, RepairState& st )
{
    if( n.args.empty() || n.args.size() > 2 || !n.args.back().op.empty() )
    {
        st.ok = false;
        return {};
    }
    const std::string  set = n.args.size() == 2 ? repairSet( n.args[0], st ) : std::string( "all" );
    const std::string& arg = n.args.back().lit;
    if( n.op == "kind" || n.op == "layer" )
    {
        return n.op + "(" + set + "," + ( n.op == "kind" ? repairKindWord( arg ) : arg ) + ")";
    }
    if( n.op == "file" )
    {
        st.ok = st.ok && arg.find( '"' ) == std::string::npos;
        return "file(" + set + ",\"" + arg + "\")";
    }
    const RepairThreshold threshold = readRepairThreshold( arg );
    st.ok = st.ok && threshold.value >= 0;
    if( n.op == "fanin" && isNoCallersThreshold( threshold ) )
    {
        st.faninZero = true;
        return "not(" + set + ",fanin(all,1))";
    }
    const std::string atLeast = n.op + "(" + set + "," + std::to_string( threshold.value ) + ")";
    // exactly N: at least N less at least N+1 (the strict filters keep >= N)
    return threshold.cmp == RepairCmp::Equal ? "not(" + atLeast + "," + n.op + "(all," + std::to_string( threshold.value + 1 ) + "))" : atLeast;
}

// and()/or() of any arity; and() lifts its fan-in-zero arms into a single not( …, fanin(all,1) ).
inline std::string repairJoin( const RepairNode& n, RepairState& st )
{
    std::vector<std::string> sets;
    bool                     faninZero = false;
    for( const RepairNode& a : n.args )
    {
        if( n.op == "and" && isFaninZeroOnAll( a ) )
        {
            faninZero = true;
        }
        else
        {
            sets.push_back( repairSet( a, st ) );
        }
    }
    if( sets.empty() && !faninZero )
    {
        st.ok = false;
        return {};
    }
    st.faninZero = st.faninZero || faninZero;
    const std::string body = sets.empty() ? std::string( "all" ) : repairChain( n.op, sets );
    return faninZero ? "not(" + body + ",fanin(all,1))" : body;
}

// not(X) is everything but X; not(A,B,C) is A minus the union of the rest.
inline std::string repairNot( const RepairNode& n, RepairState& st )
{
    if( n.args.empty() )
    {
        st.ok = false;
        return {};
    }
    if( n.args.size() == 1 )
    {
        return "not(all," + repairSet( n.args[0], st ) + ")";
    }
    std::vector<std::string> rest;
    for( std::size_t i = 1; i < n.args.size(); ++i )
    {
        rest.push_back( repairSet( n.args[i], st ) );
    }
    return "not(" + repairSet( n.args[0], st ) + "," + repairChain( "or", rest ) + ")";
}

// callers|callees( SET [, depth] )
inline std::string repairClosure( const RepairNode& n, RepairState& st )
{
    if( n.args.empty() || n.args.size() > 2 )
    {
        st.ok = false;
        return {};
    }
    std::string out = n.op + "(" + repairSet( n.args[0], st );
    if( n.args.size() == 2 )
    {
        const long depth = n.args[1].op.empty() ? readRepairThreshold( n.args[1].lit ).value : -1;
        st.ok = st.ok && depth >= 0;
        out += "," + std::to_string( depth );
    }
    return out + ")";
}

// Any node in a SET position, written in the strict grammar; `st.ok` latches false when it has no strict form.
inline std::string repairSet( const RepairNode& n, RepairState& st )
{
    if( n.op.empty() )   // a word where a set goes: an unquoted `all`, else the symbol of that name (an unknown `op(…)` is no name)
    {
        const auto nameChar = []( char ch ) { return std::isalnum( static_cast<unsigned char>( ch ) ) || std::strchr( "_.:$", ch ) != nullptr; };
        st.ok = st.ok && std::ranges::all_of( n.lit, nameChar );
        return n.lit == "all" && !n.isQuoted ? n.lit : "name(\"" + n.lit + "\")";   // callers("all") names a symbol all
    }
    if( n.op == "all" )
    {
        st.ok = st.ok && n.args.empty();   // all(x) names no strict set: dropping x would answer another question
        return "all";
    }
    if( n.op == "name" )
    {
        st.ok = st.ok && n.args.size() == 1 && n.args[0].op.empty() && n.args[0].lit.find( '"' ) == std::string::npos;
        return st.ok ? "name(\"" + n.args[0].lit + "\")" : std::string();
    }
    if( isRepairFilter( n.op ) )
    {
        return repairFilter( n, st );
    }
    if( n.op == "and" || n.op == "or" )
    {
        return repairJoin( n, st );
    }
    if( n.op == "not" )
    {
        return repairNot( n, st );
    }
    return repairClosure( n, st );   // callers | callees — repairOpName admits no other operator
}

struct QueryRepair
{
    std::string query;               // "" when the tolerant reader finds no strict form
    bool        faninZero = false;   // a fanin(S,0) was read as "no callers"
};

// The strict --graph-query nearest to `expr`. Not yet checked against the graph: reportGraphQueryRefusal evaluates it
// before offering it.
inline QueryRepair nearestValidQuery( std::string_view expr )
{
    if( queryParenNesting( expr ) > kMaxQueryNesting )
    {
        return {};
    }
    RepairParser p{ expr };
    RepairNode   top{ "and", {}, {} };   // whitespace-separated terms (KEY:VALUE) are ANDed; one term is itself
    while( p.ok )
    {
        p.skipWs();
        if( p.pos >= expr.size() )
        {
            break;
        }
        top.args.push_back( p.term( true, 0 ) );
        p.ok = p.ok && top.args.size() <= kMaxQueryNesting;
    }
    if( !p.ok || top.args.empty() )
    {
        return {};
    }
    RepairState       st;
    const std::string out = repairSet( top.args.size() == 1 ? top.args[0] : top, st );
    return st.ok ? QueryRepair{ out, st.faninZero } : QueryRepair{};
}

// The refusal --graph-query prints. With a repair the real parser accepts and whose every name() resolves: two lines —
// the parse error and the nearest valid form, then the two grammar facts the traces tripped on and one working
// example. Without one: the parser's own message (error, grammar reminder, example) exactly as before.
inline void reportGraphQueryRefusal( const IngestResult& ing, const Graph& g, std::string_view expr, const std::string& err )
{
    const QueryRepair repair = nearestValidQuery( expr );
    if( !repair.query.empty() && repair.query != expr )
    {
        Eval check( ing, g, repair.query );
        check.run();
        if( check.ok && check.unresolvedNames.empty() )
        {
            const std::string_view headline = std::string_view( err ).substr( 0, err.find( '\n' ) );
            rw::emitTo( stderr,
                        "ripwire: --graph-query: {} — nearest valid form: --graph-query={}{}\n"
                        "  and/or/not take two sets; fanin(S,N) keeps fan-in >= N. e.g. --graph-query='not(kind(all,fn),fanin(all,1))' = functions with no callers\n",
                        headline, shSingleQuote( repair.query ), repair.faninZero ? " (fanin(S,0) read as: no callers)" : "" );
            return;
        }
    }
    rw::emitTo( stderr, "ripwire: --graph-query: {}\n", err );
}

}   // namespace query
}   // namespace rw
