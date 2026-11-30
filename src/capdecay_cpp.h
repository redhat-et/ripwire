#pragma once

// capdecay_cpp.h — the C/C++ reader of CAP-DECAY (lane CD-1a; DESIGN.md §1.1, §2.2, §3, §9.1).
//
// Per function, on the tokens defectshape.h's lexCpp produces: the parameters and locals, each local's initializer and
// assignments, every call with its full argument list (the reach module keeps three slots; this reader re-reads the rest),
// every loop with the token range its driver is read from, the membership scans and appends on a collection, the size
// guards, and the cap sites of forms A (a constant handed to a parameter the callee compares a grown size against),
// B (a clamp: min( X.size(), K )) and D (a cut: X.substr( 0, K ), X.first( K ), X.resize( K )). Forms C and E (a stop shape,
// a counted exit) are #758's to report: they arrive at the CD-1b fold. Calls are bound by the reach module's binder
// (reach.h bindCalls over certain edges): this file reads its verdicts and never binds a call itself.
//
// Stated limits (token reading, not an AST): a name is resolved to the latest declaration before it, without scopes; a
// cap under one branch caps every path (precision before recall, DESIGN §3.2); a macro body is not read; a lambda
// handed to a call is read as a loop over that call's other arguments (forEachLexSubtoken( id, [&]{ out.push_back } )).
//
// Output: RW_CAPDECAY_DUMP=<path> appends one text dump per snapshot computed ("-" writes it to stderr). Nothing reaches
// stdout, and nothing is computed when the variable is unset.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "capdecay.h"
#include "reach_cpp.h"          // buildReachCpp (read-only): the binder's verdicts and the costly summaries; lexCpp via defectshape.h
#include "docparse.h"           // docparse::detail::readWholeFile — the canonical whole-file read
#include "lintrules.h"          // langOfPath
#include "langfacts.h"          // langFacts().defectScan: which files the C/C++ reader takes
#include "infra/ownedfile.h"    // openOwnedFile — the dump file's one owner
#include "infra/tablelookup.h"  // isOneOf

namespace rw::capdecay::cpp
{

namespace ds = rw::defectshape::detail;

inline constexpr const CapLang& kCpp = capLang( CapLangId::Cpp );

// One read C/C++ file: its bytes, tokens and line starts, kept for every round of the resolve.
struct FileText
{
    std::string                bytes;
    std::vector<ds::Tok>       toks;
    std::vector<std::uint32_t> lineStarts;
};

using FieldTable = HashMap<std::string_view, FieldInfo>;

// The tokens [a, b] spelled without the spaces between them: "out.uniqueToks", "queryToks.size()".
inline std::string tokSpelling( std::string_view src, const std::vector<ds::Tok>& toks, std::size_t a, std::size_t b )
{
    std::string out;
    for( std::size_t k = a; k <= b && k < toks.size(); ++k )
    {
        out += ds::tokText( src, toks[k] );
    }
    return out;
}

// ══ CD-MINI ════════════════════════════════════════════════════════════════════════════════════════════════════════════
// The fenced C++ loop-head reader (DESIGN §9.0 path A). At the CD-1b fold (§9.4) S1's D2 loop tree and #758's cap findings
// replace the loop, scan, grow and cap records below; the link resolver stays.
class CapFnReader
{
public:
    CapFnReader( std::string_view src, const std::vector<ds::Tok>& toks, FnModel& m, const FieldTable& fields )
        : src_( src ), toks_( toks ), m_( m ), fields_( fields )
    {
    }

    // Phase 1: parameters and body records for the function spanning tokens [t0, t1) whose body opens at `body`.
    void read( std::string_view fnName, std::size_t t0, std::size_t body )
    {
        std::size_t open = body;
        for( std::size_t k = t0; k + 1 < body; ++k )
        {
            if( isId( k ) && text( k ) == fnName && isP( k + 1, "(" ) )
            {
                open = k + 1;
                break;
            }
        }
        for( std::size_t k = t0; open == body && k < body; ++k )
        {
            open = isP( k, "(" ) ? k : open;
        }
        m_.bodyFirst = std::uint32_t( body );
        m_.bodyLast  = std::uint32_t( ds::matchClose( src_, toks_, body ) );
        if( open < body )
        {
            params( open, ds::matchClose( src_, toks_, open ) );
        }
        walk( body + 1, m_.bodyLast );
        nestLoops();
    }

    // T-result: a loop driver, an allocation, an in-repo callee or a return is work; a sink call is display; no use found is "none".
    static bool feedsWork( std::string_view f ) noexcept
    {
        return !f.empty() && f != "sink" && f != "none";
    }

    // T-result of the forms B and D caps, once the calls are bound (an in-repo callee is work, a sink is not).
    void feeds()
    {
        for( CapSite& c : m_.caps )
        {
            c.feeds     = feedsOf( c );
            c.feedsWork = feedsWork( c.feeds );
        }
    }

    // Phase 2: this round's links, from the callees' facts of the previous round.
    void resolve( std::span<const FnModel> all )
    {
        all_ = all;
        m_.links.clear();
        m_.srcs.clear();
        m_.lost.clear();
        for( CallSite& c : m_.calls )
        {
            for( std::uint32_t a = c.argBegin; a < c.argEnd; ++a )
            {
                CallArg& arg = m_.args[a];
                arg.facts = arg.lambda || arg.first > arg.last ? ExprFacts{ std::uint32_t( m_.srcs.size() ), std::uint32_t( m_.srcs.size() ),
                                                                            std::uint32_t( m_.lost.size() ), std::uint32_t( m_.lost.size() ) }
                                                               : expr( arg.first, arg.last );
            }
        }
        for( const Assign& a : m_.assigns )
        {
            const ExprFacts f = expr( a.first, a.last );
            for( const Src& s : srcsOf( m_, f ) )
            {
                m_.links.push_back( { a.dst, s.var, s.kind, s.call } );
            }
        }
        for( CapSite& c : m_.caps )
        {
            ignoreCapped_ = true;
            c.operand     = expr( c.opFirst, c.opLast );
            ignoreCapped_ = false;
        }
        for( Loop& l : m_.loops )
        {
            l.driver = l.visitor ? visitorDriver( l ) : expr( l.drvFirst, l.drvLast );
        }
        outArgLinks();
        fillLinks();
        computeUpMasks( m_ );
    }

private:
    std::string_view            src_;
    const std::vector<ds::Tok>& toks_;
    FnModel&                    m_;
    const FieldTable&           fields_;
    std::span<const FnModel>    all_;
    std::vector<std::uint32_t>  doWhile_;   // the `while` tokens that close a do-loop
    bool                        ignoreCapped_ = false;

    std::string_view text( std::size_t k ) const noexcept { return ds::tokText( src_, toks_[k] ); }
    bool isP( std::size_t k, std::string_view p ) const noexcept { return k < toks_.size() && toks_[k].kind == ds::TokKind::Punct && text( k ) == p; }
    bool isId( std::size_t k ) const noexcept { return k < toks_.size() && toks_[k].kind == ds::TokKind::Ident; }
    bool isW( std::size_t k, std::string_view w ) const noexcept { return isId( k ) && text( k ) == w; }
    bool isAccess( std::size_t k ) const noexcept { return isP( k, "." ) || isP( k, "->" ); }
    bool isConst( std::size_t k ) const noexcept { return isId( k ) && isConstName( text( k ), kCpp.constRule ); }
    bool isNum( std::size_t k ) const noexcept { return k < toks_.size() && toks_[k].kind == ds::TokKind::Number; }
    std::size_t closeOf( std::size_t open ) const noexcept { return ds::matchClose( src_, toks_, open ); }

    // ── names ──
    VarId lookup( std::string_view name, std::size_t tok ) const noexcept
    {
        for( std::size_t i = m_.vars.size(); i-- > 0; )
        {
            const Var& v = m_.vars[i];
            if( v.kind != VarKind::Field && v.name == name && v.declTok <= tok )
            {
                return VarId( i );
            }
        }
        return kNoVar;
    }

    VarId declare( std::string_view name, std::size_t tok, VarKind kind, bool byRef, std::uint8_t param = 0xFF )
    {
        if( m_.vars.size() >= kMaxVars )
        {
            m_.varsCut = true;
            return kNoVar;
        }
        m_.vars.push_back( { name, std::uint32_t( tok ), kNone, kind, param, byRef } );
        return VarId( m_.vars.size() - 1 );
    }

    void params( std::size_t open, std::size_t close )
    {
        if( close >= toks_.size() )
        {
            return;
        }
        const std::vector<ds::ArgRange> ps = ds::splitArgs( src_, toks_, open, close );
        for( std::size_t j = 0; j < ps.size(); ++j )
        {
            std::size_t end = ps[j].last;
            int         depth = 0;
            for( std::size_t k = ps[j].first; !ps[j].empty() && k <= ps[j].last; ++k )
            {
                depth += isP( k, "<" ) || isP( k, "(" ) || isP( k, "[" ) || isP( k, "{" ) ? 1 : 0;
                depth -= isP( k, ">" ) || isP( k, ")" ) || isP( k, "]" ) || isP( k, "}" ) ? 1 : 0;
                if( depth == 0 && isP( k, "=" ) && k > ps[j].first )
                {
                    end = k - 1;
                    break;
                }
            }
            bool ref = false, constant = false;
            for( std::size_t k = ps[j].first; !ps[j].empty() && k <= end; ++k )
            {
                ref      = ref || isP( k, "&" ) || isP( k, "&&" ) || isP( k, "*" );
                constant = constant || isW( k, "const" );
            }
            if( ps[j].empty() || !isId( end ) || end == ps[j].first || reach::cpp::isKeyword( text( end ) ) )
            {
                continue;   // unnamed: the index is kept (j counts it), no var
            }
            if( j < kMaxParams )
            {
                declare( text( end ), m_.bodyFirst, VarKind::Param, ref, std::uint8_t( j ) );
                m_.writableMask |= ref && !constant ? std::uint8_t( 1u << j ) : std::uint8_t( 0 );
            }
            else
            {
                ++m_.paramsCut;   // past the seventh: no var, so no root and no link through it (counted: params_cut=)
            }
        }
        m_.paramCount = std::uint8_t( std::min<std::size_t>( ps.size(), 255 ) );
    }

    // ── chains: `a.b->c` as one spelling, its first token, the token past a postfix chain ──
    std::size_t chainStart( std::size_t e ) const noexcept
    {
        std::size_t j = e;
        while( j >= 2 && isId( j ) && ( isAccess( j - 1 ) || isP( j - 1, "::" ) ) && isId( j - 2 ) )
        {
            j -= 2;
        }
        return j;
    }

    std::string chainText( std::size_t a, std::size_t b ) const { return tokSpelling( src_, toks_, a, b ); }

    // The receiver chain of a range: `X` in `X`, `X.begin()`, `std::begin( X )`.
    std::pair<std::size_t, std::size_t> collOf( std::size_t a, std::size_t b ) const noexcept
    {
        if( b >= a + 3 && isP( b, ")" ) && isP( b - 1, "(" ) && isAccess( b - 3 ) && ( isW( b - 2, "begin" ) || isW( b - 2, "cbegin" ) ) )
        {
            return { a, b - 4 };
        }
        return { a, b };
    }

    bool isChain( std::size_t a, std::size_t b ) const noexcept
    {
        if( !isId( a ) || !isId( b ) )
        {
            return false;
        }
        for( std::size_t k = a + 1; k <= b; k += 2 )
        {
            if( !( isAccess( k ) || isP( k, "::" ) ) || !isId( k + 1 ) )
            {
                return false;
            }
        }
        return ( b - a ) % 2 == 0;
    }

    // ── statements ──
    std::size_t stmtEnd( std::size_t k ) const noexcept
    {
        int depth = 0;
        for( std::size_t j = k; j < toks_.size(); ++j )
        {
            if( isP( j, "(" ) || isP( j, "[" ) || isP( j, "{" ) )
            {
                ++depth;
            }
            else if( ( isP( j, ")" ) || isP( j, "]" ) || isP( j, "}" ) ) && --depth < 0 )
            {
                return j;
            }
            else if( depth == 0 && isP( j, ";" ) )
            {
                return j;
            }
        }
        return toks_.size();
    }

    bool typeish( std::size_t k ) const noexcept
    {
        return ( isId( k ) && ( !reach::cpp::isKeyword( text( k ) ) || rw::isOneOf( text( k ), reach::cpp::kDeclStarts ) ) ) || isP( k, ">" ) || isP( k, ">>" )
            || isP( k, "&" ) || isP( k, "&&" ) || isP( k, "*" );
    }

    bool assignOp( std::size_t k ) const noexcept
    {
        if( k >= toks_.size() || toks_[k].kind != ds::TokKind::Punct )
        {
            return false;
        }
        const std::string_view p = text( k );
        return p == "=" || p == "+=" || p == "|=" || p == "-=";
    }

    void statement( std::size_t s, std::size_t e )
    {
        if( s >= e || !isId( s ) || ( reach::cpp::isKeyword( text( s ) ) && !rw::isOneOf( text( s ), reach::cpp::kDeclStarts ) ) )
        {
            return;
        }
        int depth = 0;
        for( std::size_t q = s; q < e; ++q )
        {
            depth += isP( q, "(" ) || isP( q, "[" ) || isP( q, "{" ) || isP( q, "<" ) ? 1 : 0;
            depth -= isP( q, ")" ) || isP( q, "]" ) || isP( q, "}" ) || isP( q, ">" ) ? 1 : 0;
            depth -= isP( q, ">>" ) ? 2 : 0;
            if( depth <= 0 && assignOp( q ) && q > s )
            {
                assignment( s, q, e );
                return;
            }
        }
        for( std::size_t p = s + 1; p < e; ++p )
        {
            if( isP( p, "(" ) || isP( p, "=" ) || isAccess( p ) || isP( p, "{" ) )
            {
                return;
            }
            if( isId( p ) && !reach::cpp::isKeyword( text( p ) ) && typeish( p - 1 ) && !isP( p - 1, "::" )
                && ( isP( p + 1, "(" ) || isP( p + 1, "{" ) || isP( p + 1, ";" ) || isP( p + 1, "," ) || p + 1 == e ) )
            {
                const bool  ref = isP( p - 1, "&" ) || isP( p - 1, "&&" ) || isP( p - 1, "*" );
                const VarId v   = declare( text( p ), p, VarKind::Local, ref );
                if( v != kNoVar && ( isP( p + 1, "(" ) || isP( p + 1, "{" ) ) )
                {
                    const std::size_t c = closeOf( p + 1 );
                    if( c < toks_.size() && c > p + 2 )
                    {
                        m_.assigns.push_back( { v, std::uint32_t( p + 2 ), std::uint32_t( c - 1 ) } );
                    }
                }
                return;
            }
        }
    }

    void assignment( std::size_t s, std::size_t q, std::size_t e )
    {
        const std::size_t last = q - 1;
        if( isP( last, "]" ) )   // auto [ a, b ] = ...: each name is an element, no link; x[ i ] = ...: no local
        {
            for( std::size_t k = s; k < last; ++k )
            {
                const bool binding = k > s && ( isW( k - 1, "auto" ) || ( ( isP( k - 1, "&" ) || isP( k - 1, "&&" ) ) && k > s + 1 && isW( k - 2, "auto" ) ) );
                if( isP( k, "[" ) && binding )
                {
                    for( std::size_t j = k + 1; j < last; ++j )
                    {
                        if( isId( j ) )
                        {
                            declare( text( j ), j, VarKind::Local, false );
                        }
                    }
                    break;
                }
            }
            return;
        }
        bool typeOnly = true;
        for( std::size_t k = s; k < last; ++k )
        {
            typeOnly = typeOnly && !isAccess( k ) && !isP( k, "(" ) && !isP( k, "[" );
        }
        VarId dst = kNoVar;
        if( text( q ) == "=" && last > s && isId( last ) && typeish( last - 1 ) && !isP( last - 1, "::" ) && typeOnly )
        {
            const bool ref = isP( last - 1, "&" ) || isP( last - 1, "&&" ) || isP( last - 1, "*" );
            dst = declare( text( last ), last, VarKind::Local, ref );
        }
        else if( last == s && isId( s ) )
        {
            dst = lookup( text( s ), s );
        }
        if( dst != kNoVar && q + 1 < e )
        {
            m_.assigns.push_back( { dst, std::uint32_t( q + 1 ), std::uint32_t( e - 1 ) } );
        }
    }

    // ── loops ──
    std::pair<std::size_t, std::size_t> bodyAfter( std::size_t k ) const noexcept
    {
        if( isP( k, "{" ) )
        {
            return { k, closeOf( k ) };
        }
        return { k, std::min( stmtEnd( k ), toks_.size() - 1 ) };
    }

    // `cond` bounded by a constant: a compare whose whole other operand is a constant name or a literal number.
    bool constBound( std::size_t a, std::size_t b ) const noexcept
    {
        const auto edge = [ & ]( std::size_t k ) { return k < a || k > b || isP( k, "&&" ) || isP( k, "||" ) || isP( k, "(" ) || isP( k, ")" ) || isP( k, ";" ); };
        for( std::size_t p = a; p <= b && p < toks_.size(); ++p )
        {
            if( !( isP( p, "<" ) || isP( p, "<=" ) || isP( p, ">" ) || isP( p, ">=" ) ) )
            {
                continue;
            }
            if( ( isConst( p + 1 ) || isNum( p + 1 ) ) && edge( p + 2 ) )
            {
                return true;
            }
            if( p > a && isConst( p - 1 ) && edge( p - 2 ) )
            {
                return true;
            }
        }
        return false;
    }

    // The driver of a counted loop: the receiver of the first X.size() / X.length() in the condition, else the variable a
    // compare's other side names (`i < n`). An empty range when neither is there.
    std::pair<std::size_t, std::size_t> driverOfCond( std::size_t a, std::size_t b ) const noexcept
    {
        for( std::size_t k = a; k + 2 <= b; ++k )
        {
            if( isAccess( k ) && isId( k + 1 ) && rw::isOneOf( text( k + 1 ), kCpp.sizeCalls ) && isP( k + 2, "(" ) && k > a )
            {
                return { chainStart( k - 1 ), k - 1 };
            }
        }
        for( std::size_t p = a; p < b; ++p )
        {
            if( ( isP( p, "<" ) || isP( p, "<=" ) || isP( p, "!=" ) ) && isId( p + 1 ) && ( p + 1 == b || isP( p + 2, ";" ) || isP( p + 2, "&&" ) ) )
            {
                return { p + 1, p + 1 };
            }
        }
        return { 1, 0 };
    }

    void addLoop( std::size_t kw, std::pair<std::size_t, std::size_t> body, std::pair<std::size_t, std::size_t> drv, bool bounded )
    {
        Loop l;
        l.tok          = std::uint32_t( kw );
        l.byte         = toks_[kw].begin;
        l.bodyFirst    = std::uint32_t( body.first );
        l.bodyLast     = std::uint32_t( body.second );
        l.drvFirst     = std::uint32_t( drv.first );
        l.drvLast      = std::uint32_t( drv.second );
        l.boundedConst = bounded;
        m_.loopsNoDriver += drv.first > drv.second ? 1u : 0u;   // no driver: this loop can never be a reader (loops_nodriver=)
        m_.loops.push_back( l );
    }

    void loopHeader( std::size_t kw, std::size_t open, std::size_t close )
    {
        if( std::ranges::find( doWhile_, std::uint32_t( kw ) ) != doWhile_.end() )
        {
            return;   // the condition of a do-loop recorded at its `do`
        }
        int         depth = 0;
        std::size_t colon = close, semi1 = close, semi2 = close;
        for( std::size_t k = open + 1; k < close; ++k )
        {
            depth += isP( k, "(" ) || isP( k, "[" ) || isP( k, "{" ) ? 1 : 0;
            depth -= isP( k, ")" ) || isP( k, "]" ) || isP( k, "}" ) ? 1 : 0;
            if( depth != 0 )
            {
                continue;
            }
            colon = isP( k, ":" ) && colon == close && semi1 == close ? k : colon;
            if( isP( k, ";" ) && semi1 == close )
            {
                semi1 = k;
            }
            else if( isP( k, ";" ) && semi2 == close )
            {
                semi2 = k;
            }
        }
        const auto body = bodyAfter( close + 1 );
        if( isW( kw, "for" ) && colon < close && semi1 == close )   // a range-for has no depth-0 `;` (a ternary's `:` in a for-init does)
        {
            for( std::size_t k = colon - 1; k > open && !isP( k, "(" ); --k )
            {
                if( isId( k ) && !reach::cpp::isKeyword( text( k ) ) && ( isP( k + 1, ":" ) || isP( k + 1, "]" ) || isP( k + 1, "," ) ) )
                {
                    declare( text( k ), k, VarKind::Local, false );   // the element: no link (a scalar of the iterable)
                }
                if( !isP( colon - 1, "]" ) )
                {
                    break;
                }
            }
            addLoop( kw, body, { colon + 1, close - 1 }, false );
            return;
        }
        if( isW( kw, "for" ) && semi1 < close )
        {
            statement( open + 1, semi1 );
            const std::size_t condEnd = semi2 < close ? semi2 - 1 : close - 1;
            addLoop( kw, body, driverOfCond( semi1 + 1, condEnd ), constBound( semi1 + 1, condEnd ) );
            return;
        }
        addLoop( kw, body, driverOfCond( open + 1, close - 1 ), constBound( open + 1, close - 1 ) );
    }

    void doLoop( std::size_t kw )
    {
        if( !isP( kw + 1, "{" ) )
        {
            return;
        }
        const std::size_t bodyClose = closeOf( kw + 1 );
        if( isW( bodyClose + 1, "while" ) && isP( bodyClose + 2, "(" ) )
        {
            const std::size_t close = closeOf( bodyClose + 2 );
            doWhile_.push_back( std::uint32_t( bodyClose + 1 ) );
            addLoop( kw, { kw + 1, bodyClose }, driverOfCond( bodyClose + 3, close - 1 ), constBound( bodyClose + 3, close - 1 ) );
        }
    }

    // Parents and the innermost loop of every record, by token range.
    std::uint32_t innermostLoop( std::uint32_t tok, std::uint32_t self = kNone ) const noexcept
    {
        std::uint32_t best = kNone;
        for( std::uint32_t i = 0; i < m_.loops.size(); ++i )
        {
            const Loop& l = m_.loops[i];
            if( i != self && tokWithin( tok, l ) && ( best == kNone || l.bodyLast - l.bodyFirst < m_.loops[best].bodyLast - m_.loops[best].bodyFirst ) )
            {
                best = i;
            }
        }
        return best;
    }

    void nestLoops()
    {
        for( std::uint32_t i = 0; i < m_.loops.size(); ++i )
        {
            m_.loops[i].parent = innermostLoop( m_.loops[i].tok, i );
        }
        for( CallSite& c : m_.calls )
        {
            c.loop = innermostLoop( c.tok );
        }
        for( CollSite& s : m_.scans )
        {
            s.loop = innermostLoop( s.tok );
        }
        for( CollSite& g : m_.grows )
        {
            g.loop = innermostLoop( g.tok );
        }
    }

    // ── sites ──
    void growSite( std::size_t k, std::uint32_t call )
    {
        const std::size_t s = chainStart( k - 2 );
        if( isId( s ) )
        {
            m_.grows.push_back( { chainText( s, k - 2 ), text( s ), std::uint32_t( k ), kNone, call } );
        }
    }

    // A free membership scan (std::find, std::ranges::find, any_of ...): the scanned collection, when the result is a
    // membership test (compared with == / !=, or a boolean algorithm). A find whose iterator is used is a lookup (M5 shape 1).
    void scanSite( std::size_t k, std::size_t open, std::size_t close )
    {
        const std::string_view w = text( k );
        if( !rw::isOneOf( w, kCpp.scanCalls ) || isAccess( k - 1 ) )
        {
            return;
        }
        const std::size_t head    = chainStart( k );
        const bool        boolean = w == "any_of" || w == "none_of" || w == "all_of";
        const bool        tested  = isP( close + 1, "==" ) || isP( close + 1, "!=" ) || ( head > 0 && ( isP( head - 1, "==" ) || isP( head - 1, "!=" ) ) );
        const std::vector<ds::ArgRange> args = ds::splitArgs( src_, toks_, open, close );
        if( ( !boolean && !tested ) || args.empty() || args[0].empty() )
        {
            return;
        }
        const auto [ a, b ] = collOf( args[0].first, args[0].last );
        if( isChain( a, b ) )
        {
            m_.scans.push_back( { chainText( a, b ), text( a ), std::uint32_t( k ), kNone, kNone } );
        }
    }

    // `X.size() OP limit` or `limit OP X.size()`.
    void sizeGuard( std::size_t k )
    {
        if( !isAccess( k - 1 ) || !isP( k + 1, "(" ) || !isP( k + 2, ")" ) || !rw::isOneOf( text( k ), kCpp.sizeCalls ) )
        {
            return;
        }
        const std::size_t s   = chainStart( k - 2 );
        const auto        cmp = [ & ]( std::size_t p ) { return isP( p, "<" ) || isP( p, "<=" ) || isP( p, ">" ) || isP( p, ">=" ); };
        std::size_t       lim = toks_.size();
        if( cmp( k + 3 ) )
        {
            lim = k + 4;
        }
        else if( s >= 2 && cmp( s - 1 ) )
        {
            lim = s - 2;
        }
        if( lim >= toks_.size() || !isId( s ) )
        {
            return;
        }
        SizeGuard g{ chainText( s, k - 2 ), std::uint32_t( k ), 0xFF, isConst( lim ) || isNum( lim ) };
        if( const VarId v = isId( lim ) ? lookup( text( lim ), lim ) : kNoVar; v != kNoVar && m_.vars[v].kind == VarKind::Param )
        {
            g.limitParam = m_.vars[v].param;
        }
        m_.guards.push_back( std::move( g ) );
    }

    // The constant an argument spells: `kMax`, `Ns::kMax`, `T::kMax`.
    std::string_view constOf( const ds::ArgRange& a ) const noexcept
    {
        if( a.empty() || !isChain( a.first, a.last ) )
        {
            return {};
        }
        for( std::size_t k = a.first + 1; k <= a.last; k += 2 )
        {
            if( !isP( k, "::" ) )
            {
                return {};
            }
        }
        return isConst( a.last ) ? text( a.last ) : std::string_view{};
    }

    bool literalArg( const ds::ArgRange& a ) const noexcept
    {
        if( a.empty() )
        {
            return false;
        }
        for( std::size_t k = a.first; k <= a.last; ++k )
        {
            const ds::TokKind kind = toks_[k].kind;
            if( !( kind == ds::TokKind::Number || kind == ds::TokKind::String || kind == ds::TokKind::Char || isW( k, "true" ) || isW( k, "false" ) || isP( k, "-" ) ) )
            {
                return false;
            }
        }
        return true;
    }

    void addCap( CapForm form, std::string_view k, std::size_t tok, std::size_t opFirst, std::size_t opLast, std::uint32_t call )
    {
        CapSite c;
        c.form      = form;
        c.constName = k;
        c.tok       = std::uint32_t( tok );
        c.byte      = toks_[tok].begin;
        c.opFirst   = std::uint32_t( opFirst );
        c.opLast    = std::uint32_t( opLast );
        c.call      = call;
        m_.caps.push_back( c );
    }

    // X.size() / X.length() / std::size( X ) as a whole argument: X's token range.
    std::optional<std::pair<std::size_t, std::size_t>> sizeOperand( const ds::ArgRange& a ) const noexcept
    {
        if( a.empty() || a.last < a.first + 3 )
        {
            return std::nullopt;
        }
        if( isP( a.last, ")" ) && isP( a.last - 1, "(" ) && rw::isOneOf( text( a.last - 2 ), kCpp.sizeCalls ) && isAccess( a.last - 3 ) && isChain( a.first, a.last - 4 ) )
        {
            return std::pair( a.first, a.last - 4 );
        }
        return std::nullopt;
    }

    // Forms B and D at a call: a clamp naming X.size() and K; a member cut whose last argument is K. A clamp that is the
    // argument of X.resize( .. ) caps X itself, as `X.resize( K )` does.
    void capForms( std::size_t k, std::size_t open, std::size_t close, std::uint32_t call )
    {
        const std::string_view            w    = text( k );
        const std::vector<ds::ArgRange>   args = ds::splitArgs( src_, toks_, open, close );
        if( !isAccess( k - 1 ) && rw::isOneOf( w, kCpp.clampCalls ) && args.size() >= 2 )
        {
            std::optional<std::pair<std::size_t, std::size_t>> op;
            std::string_view                                    K;
            for( const ds::ArgRange& a : args )
            {
                op = op ? op : sizeOperand( a );
            }
            // min( a, b ): K is either argument. clamp( v, lo, hi ): K is the upper bound, never the lower.
            for( std::size_t i = w == "clamp" ? 2 : 0; i < args.size(); ++i )
            {
                K = K.empty() ? constOf( args[i] ) : K;
            }
            if( op && !K.empty() )
            {
                addCap( CapForm::Clamp, K, k, op->first, op->second, call );
                const std::size_t head = chainStart( k );
                if( head >= 4 && isP( head - 1, "(" ) && isW( head - 2, "resize" ) && isAccess( head - 3 ) )
                {
                    capInPlace( chainStart( head - 4 ) );
                }
            }
            return;
        }
        if( !isAccess( k - 1 ) || !rw::isOneOf( w, kCpp.cutCalls ) || args.empty() )
        {
            return;
        }
        const std::string_view K = constOf( args.back() );
        const bool             fromZero = w != "substr" || ( args.size() == 2 && literalArg( args[0] ) && text( args[0].first ) == "0" );
        if( K.empty() || !fromZero || ( w != "substr" && args.size() != 1 ) )
        {
            return;
        }
        const std::size_t s = chainStart( k - 2 );
        addCap( CapForm::Cut, K, k, s, k - 2, call );
        if( w == "resize" )
        {
            capInPlace( s );
        }
    }

    void capInPlace( std::size_t s )
    {
        if( const VarId v = isId( s ) ? lookup( text( s ), s ) : kNoVar; v != kNoVar )
        {
            m_.cappedVars.push_back( v );
        }
    }

    void lambdaParams( std::size_t cap )
    {
        const std::size_t c = closeOf( cap );
        if( c >= toks_.size() || !isP( c + 1, "(" ) )
        {
            return;
        }
        for( const ds::ArgRange& a : ds::splitArgs( src_, toks_, c + 1, closeOf( c + 1 ) ) )
        {
            if( !a.empty() && a.last > a.first && isId( a.last ) )
            {
                declare( text( a.last ), a.last, VarKind::Local, false );
            }
        }
    }

    bool lambdaAt( std::size_t k ) const noexcept
    {
        const bool afterName = k > 0 && isId( k - 1 ) && !reach::cpp::isKeyword( text( k - 1 ) );   // `return [&]( .. )` is a lambda
        return isP( k, "[" ) && !isP( k + 1, "[" ) && !( k > 0 && ( isP( k - 1, "[" ) || afterName || isP( k - 1, ")" ) || isP( k - 1, "]" ) ) );
    }

    // The body braces of the lambda whose capture list opens at `k` (none: a capture-only expression).
    std::optional<std::pair<std::size_t, std::size_t>> lambdaBody( std::size_t k ) const noexcept
    {
        std::size_t j = closeOf( k ) + 1;
        while( j < toks_.size() && !isP( j, "{" ) )
        {
            if( isP( j, "(" ) )
            {
                j = closeOf( j ) + 1;
                continue;
            }
            if( isP( j, ";" ) || isP( j, ")" ) || isP( j, "," ) )
            {
                return std::nullopt;
            }
            ++j;
        }
        return j < toks_.size() ? std::optional( std::pair( j, closeOf( j ) ) ) : std::nullopt;
    }

    void callSite( std::size_t k )
    {
        const std::string_view w = text( k );
        std::size_t            open = k + 1;
        if( isP( open, "<" ) )
        {
            int depth = 0;
            for( std::size_t j = open; j < toks_.size() && j < open + 64; ++j )
            {
                depth += isP( j, "<" ) ? 1 : isP( j, ">" ) ? -1 : isP( j, ">>" ) ? -2 : 0;
                if( isP( j, ";" ) || isP( j, "{" ) )
                {
                    return;
                }
                if( depth <= 0 )
                {
                    open = j + 1;
                    break;
                }
            }
        }
        if( !isP( open, "(" ) || reach::cpp::isKeyword( w ) || ( k > 0 && ( isP( k - 1, "~" ) || isW( k - 1, "operator" ) ) ) )
        {
            return;
        }
        if( k > 0 && isId( k - 1 ) && !reach::cpp::isKeyword( text( k - 1 ) ) )
        {
            return;   // `Type name( args )`: a declaration
        }
        const std::size_t close = closeOf( open );
        if( close >= toks_.size() )
        {
            return;
        }
        CallSite c;
        c.name     = w;
        c.byte     = toks_[k].begin;
        c.tok      = std::uint32_t( k );
        c.close    = std::uint32_t( close );
        c.member   = isAccess( k - 1 );
        c.argBegin = std::uint32_t( m_.args.size() );
        const std::uint32_t ci = std::uint32_t( m_.calls.size() );
        for( const ds::ArgRange& a : ds::splitArgs( src_, toks_, open, close ) )
        {
            CallArg arg;
            arg.first     = std::uint32_t( a.first );
            arg.last      = std::uint32_t( a.last );
            arg.constName = constOf( a );
            arg.literal   = literalArg( a );
            arg.lambda    = !a.empty() && lambdaAt( a.first );
            arg.plainVar  = !a.empty() && a.first == a.last && isId( a.first ) ? lookup( text( a.first ), a.first ) : kNoVar;
            if( arg.lambda )
            {
                if( const auto body = lambdaBody( a.first ) )
                {
                    Loop l;
                    l.tok = std::uint32_t( k );
                    l.byte = toks_[k].begin;
                    l.bodyFirst = std::uint32_t( body->first );
                    l.bodyLast = std::uint32_t( body->second );
                    l.visitor = true;
                    l.visitorCall = ci;
                    m_.loops.push_back( l );
                }
            }
            m_.args.push_back( arg );
        }
        c.argEnd = std::uint32_t( m_.args.size() );
        m_.calls.push_back( c );
        if( c.member && rw::isOneOf( w, kCpp.growCalls ) )
        {
            growSite( k, ci );
        }
        scanSite( k, open, close );
        capForms( k, open, close, ci );
    }

    void returnStmt( std::size_t k )
    {
        std::size_t a = k + 1;
        if( isW( a, "std" ) && isP( a + 1, "::" ) && isW( a + 2, "move" ) && isP( a + 3, "(" ) )
        {
            a += 4;
        }
        if( isId( a ) && ( isP( a + 1, ";" ) || isP( a + 1, ")" ) ) )
        {
            if( const VarId v = lookup( text( a ), a ); v != kNoVar && std::ranges::find( m_.returned, v ) == m_.returned.end() )
            {
                m_.returned.push_back( v );
            }
        }
    }

    // Where the body walk stands between tokens.
    struct WalkCursor
    {
        bool                     atStmt      = true;
        bool                     caseLabel   = false;     // inside `case K` / `default`: its `:` starts a statement
        std::size_t              headerClose = SIZE_MAX;  // the `)` of the loop / condition header being read
        std::size_t              hole        = 0;         // the next nested definition (read on its own)
        std::vector<std::size_t> lambdaEnds;              // the closing braces of the lambda bodies open here (innermost last)
    };

    void walk( std::size_t b0, std::size_t b1 )
    {
        WalkCursor c;
        for( std::size_t k = b0; k < b1; ++k )
        {
            if( skipHole( c, k ) )
            {
                continue;
            }
            const bool stmt = c.atStmt;
            c.atStmt        = false;
            if( k == c.headerClose )
            {
                c.atStmt      = true;
                c.headerClose = SIZE_MAX;
                continue;
            }
            if( toks_[k].kind == ds::TokKind::Punct )
            {
                punct( c, k );
                continue;
            }
            if( !isId( k ) )
            {
                continue;
            }
            if( stmt )
            {
                statementStart( c, k, b1 );
            }
            sizeGuard( k );
            callSite( k );
        }
    }

    // A nested definition's tokens: jump past them (true when `k` moved).
    bool skipHole( WalkCursor& c, std::size_t& k ) const noexcept
    {
        while( c.hole < m_.holes.size() && m_.holes[c.hole].second < k )
        {
            ++c.hole;
        }
        if( c.hole < m_.holes.size() && k >= m_.holes[c.hole].first )
        {
            k        = m_.holes[c.hole].second;
            c.atStmt = true;
            return true;
        }
        return false;
    }

    void punct( WalkCursor& c, std::size_t k )
    {
        const bool labelEnd = c.caseLabel && isP( k, ":" );
        c.caseLabel         = c.caseLabel && !labelEnd;
        c.atStmt            = isP( k, ";" ) || isP( k, "{" ) || isP( k, "}" ) || labelEnd;
        if( lambdaAt( k ) )
        {
            lambdaParams( k );
            if( const auto lb = lambdaBody( k ) )
            {
                c.lambdaEnds.push_back( lb->second );
            }
        }
    }

    // The identifier `k` opens a statement: a loop or condition header, a label, a return, or a declaration / assignment.
    void statementStart( WalkCursor& c, std::size_t k, std::size_t b1 )
    {
        const std::string_view w = text( k );
        if( ( w == "for" || w == "while" || w == "if" || w == "switch" ) && isP( k + 1, "(" ) )
        {
            const std::size_t close = closeOf( k + 1 );
            if( close < b1 )
            {
                if( w == "for" || w == "while" )
                {
                    loopHeader( k, k + 1, close );
                }
                else
                {
                    conditionInit( k + 1, close );
                }
                c.headerClose = close;
            }
        }
        else if( w == "do" )
        {
            doLoop( k );
            c.atStmt = true;
        }
        else if( w == "else" || w == "try" )
        {
            c.atStmt = true;
        }
        else if( w == "case" || w == "default" )
        {
            c.caseLabel = true;
        }
        else if( w == "return" || w == "co_return" )
        {
            if( !inLambda( c, k ) )
            {
                returnStmt( k );   // a lambda's `return` is the lambda's result, not this function's
            }
        }
        else
        {
            statement( k, std::min( stmtEnd( k ), b1 ) );
        }
    }

    static bool inLambda( WalkCursor& c, std::size_t k ) noexcept
    {
        while( !c.lambdaEnds.empty() && c.lambdaEnds.back() < k )
        {
            c.lambdaEnds.pop_back();
        }
        return !c.lambdaEnds.empty();
    }

    // if( init; cond ) / switch( init; cond ): the init's declaration.
    void conditionInit( std::size_t open, std::size_t close )
    {
        int depth = 0;
        for( std::size_t k = open + 1; k < close; ++k )
        {
            depth += isP( k, "(" ) || isP( k, "[" ) || isP( k, "{" ) ? 1 : 0;
            depth -= isP( k, ")" ) || isP( k, "]" ) || isP( k, "}" ) ? 1 : 0;
            if( depth == 0 && isP( k, ";" ) )
            {
                statement( open + 1, k );
                return;
            }
        }
        statement( open + 1, close );   // if( auto x = f() )
    }

    // ── T-result: what a cap's result feeds (DESIGN §1.2) ──
    std::uint32_t callAround( std::uint32_t tok, std::uint32_t self ) const noexcept
    {
        std::uint32_t best = kNone;
        for( std::uint32_t i = 0; i < m_.calls.size(); ++i )
        {
            const CallSite& c = m_.calls[i];
            if( i != self && c.tok < tok && tok < c.close && ( best == kNone || c.tok > m_.calls[best].tok ) )
            {
                best = i;
            }
        }
        return best;
    }

    std::string_view feedsOfCall( std::uint32_t ci ) const noexcept
    {
        const CallSite& c = m_.calls[ci];
        if( c.name == "resize" || c.name == "reserve" )
        {
            return "alloc";
        }
        if( rw::isOneOf( c.name, kCpp.sinks ) )
        {
            return "sink";
        }
        return c.inRepo ? "call" : std::string_view{};
    }

    std::string_view feedsAt( std::uint32_t tok, std::uint32_t self ) const noexcept
    {
        for( const Loop& l : m_.loops )
        {
            if( !l.visitor && tok > l.tok && tok < l.bodyFirst )
            {
                return "loop";
            }
        }
        for( std::uint32_t ci = callAround( tok, self ); ci != kNone; ci = callAround( m_.calls[ci].tok, ci ) )
        {
            if( const std::string_view f = feedsOfCall( ci ); !f.empty() )
            {
                return f;
            }
        }
        return {};
    }

    // Uses of `v` after `after`: a loop header, an in-repo call's argument, an allocation, a return.
    std::string_view feedsOfVar( VarId v, std::uint32_t after ) const noexcept
    {
        for( std::uint32_t k = after + 1; k < m_.bodyLast; ++k )
        {
            if( !isId( k ) || text( k ) != m_.vars[v].name || isAccess( k - 1 ) || lookup( text( k ), k ) != v )
            {
                continue;
            }
            if( const std::string_view f = feedsAt( k, kNone ); !f.empty() )
            {
                return f;
            }
            if( isW( k - 1, "return" ) )
            {
                return "return";
            }
        }
        return "none";
    }

    std::string_view feedsOf( const CapSite& c ) const noexcept
    {
        const std::uint32_t self = c.call;
        if( const std::string_view f = feedsAt( c.tok, self ); !f.empty() )
        {
            return f;
        }
        for( const Assign& a : m_.assigns )
        {
            if( c.tok >= a.first && c.tok <= a.last )
            {
                return feedsOfVar( a.dst, a.last );
            }
        }
        if( !m_.cappedVars.empty() && c.form != CapForm::CallArg )
        {
            for( const VarId v : m_.cappedVars )
            {
                if( m_.vars[v].declTok <= c.tok )
                {
                    return feedsOfVar( v, c.tok );
                }
            }
        }
        const std::size_t s = stmtStartOf( c.tok );
        return isW( s, "return" ) ? "return" : "none";
    }

    std::size_t stmtStartOf( std::size_t k ) const noexcept
    {
        while( k > m_.bodyFirst && !isP( k - 1, ";" ) && !isP( k - 1, "{" ) && !isP( k - 1, "}" ) )
        {
            --k;
        }
        return k;
    }

public:
    // Form A, once the callees' limit facts exist: a constant handed to a parameter the callee compares a grown size against.
    void formA( std::span<const FnModel> all )
    {
        for( std::uint32_t ci = 0; ci < m_.calls.size(); ++ci )
        {
            CallSite& c = m_.calls[ci];
            if( c.target == kNone || c.cap != kNone )
            {
                continue;
            }
            const GrowFacts&               g    = all[c.target].grow;
            const std::span<const CallArg> args = argsOf( m_, c );
            for( std::size_t j = 0; j < args.size() && j < kMaxParams; ++j )
            {
                if( args[j].constName.empty() || ( g.limit >> j & 1u ) == 0 )
                {
                    continue;
                }
                std::size_t op = args.size();
                for( std::size_t i = 0; i < args.size() && i < kMaxParams; ++i )
                {
                    op = op == args.size() && i != j && ( g.iter >> i & 1u ) != 0 ? i : op;
                }
                if( op == args.size() )
                {
                    continue;
                }
                c.cap = std::uint32_t( m_.caps.size() );
                addCap( CapForm::CallArg, args[j].constName, c.tok, args[op].first, args[op].last, ci );
                CapSite& cap  = m_.caps.back();
                cap.feeds     = feedsOf( cap );
                cap.feedsWork = feedsWork( cap.feeds );
                break;
            }
        }
    }

private:
    // ── phase 2: expressions ──
    ExprFacts expr( std::size_t a, std::size_t b )
    {
        ExprFacts f{ std::uint32_t( m_.srcs.size() ), 0, std::uint32_t( m_.lost.size() ), 0 };
        exprInto( a, b, LinkKind::Alias, kNone );
        f.srcEnd  = std::uint32_t( m_.srcs.size() );
        f.lostEnd = std::uint32_t( m_.lost.size() );
        return f;
    }

    void keep( VarId v, LinkKind kind, std::uint32_t call )
    {
        if( v == kNoVar )
        {
            return;
        }
        if( !ignoreCapped_ && std::ranges::find( m_.cappedVars, v ) != m_.cappedVars.end() )
        {
            m_.lost.push_back( { v, Lost::Capped } );
            return;
        }
        m_.srcs.push_back( { v, kind, call } );
    }

    // Every variable an expression names, each recorded as lost for `cause`.
    void loseAll( std::size_t a, std::size_t b, Lost cause )
    {
        for( std::size_t k = a; k <= b && k < toks_.size(); ++k )
        {
            if( lambdaAt( k ) )
            {
                if( const auto body = lambdaBody( k ) )
                {
                    k = body->second;
                }
                continue;
            }
            if( !isId( k ) || ( k > a && ( isAccess( k - 1 ) || isP( k - 1, "::" ) ) ) )
            {
                continue;
            }
            if( const VarId v = lookup( text( k ), k ); v != kNoVar )
            {
                m_.lost.push_back( { v, cause } );
            }
        }
    }

    VarId fieldVar( std::string_view name )
    {
        const auto it = fields_.find( name );
        if( it == fields_.end() || !it->second.pinned )
        {
            return kNoVar;
        }
        for( const auto& [ fid, v ] : m_.fieldVars )
        {
            if( fid == it->second.id )
            {
                return v;
            }
        }
        const VarId v = declare( name, 0, VarKind::Field, false );
        if( v != kNoVar )
        {
            m_.vars[v].field = it->second.id;
            m_.fieldVars.push_back( { it->second.id, v } );
            m_.upMask.resize( m_.vars.size(), 0 );
        }
        return v;
    }

    // A member chain: on a by-value local it is part of that local; on a parameter, a reference local or member state it is
    // a field read, kept only when one field carries the name (pinned).
    void chainInto( std::size_t a, std::size_t b, LinkKind kind, std::uint32_t call )
    {
        if( isP( a + 1, "::" ) )
        {
            return;   // Ns::name: a global or a constant
        }
        const VarId root = isW( a, "this" ) ? kNoVar : lookup( text( a ), a );
        if( root != kNoVar && m_.vars[root].kind == VarKind::Local && !m_.vars[root].byRef )
        {
            keep( root, kind, call );
            return;
        }
        if( root == kNoVar && !isW( a, "this" ) && !reach::cpp::isMemberSpelling( text( a ) ) )
        {
            return;
        }
        const VarId f = fieldVar( text( b ) );
        if( f == kNoVar )
        {
            if( root != kNoVar )
            {
                m_.lost.push_back( { root, Lost::Unpinned } );
            }
            return;
        }
        keep( f, kind, call );
    }

    // The wrapper call `[std::]W[<..>]( x )` around the whole range, when W keeps a link: its argument's range.
    std::optional<std::pair<std::size_t, std::size_t>> wrapped( std::size_t a, std::size_t b, LinkKind& kind ) const noexcept
    {
        std::size_t w = a;
        if( isW( a, "std" ) && isP( a + 1, "::" ) )
        {
            w = a + 2;
        }
        if( !isId( w ) || !isP( b, ")" ) )
        {
            return std::nullopt;
        }
        std::size_t open = w + 1;
        if( isP( open, "<" ) )
        {
            for( int depth = 0; open <= b; ++open )
            {
                depth += isP( open, "<" ) ? 1 : isP( open, ">" ) ? -1 : isP( open, ">>" ) ? -2 : 0;
                if( depth <= 0 )
                {
                    ++open;
                    break;
                }
            }
        }
        if( !isP( open, "(" ) || closeOf( open ) != b || b == open + 1 )
        {
            return std::nullopt;
        }
        const std::string_view name = text( w );
        if( rw::isOneOf( name, kCpp.viewCalls ) )
        {
            kind = LinkKind::View;
        }
        else if( rw::isOneOf( name, kCpp.copyCalls ) )
        {
            kind = name == "string" ? LinkKind::Copy : LinkKind::Move;
        }
        else
        {
            return std::nullopt;
        }
        return std::pair( open + 1, b - 1 );
    }

    void exprInto( std::size_t a, std::size_t b, LinkKind kind, std::uint32_t call )
    {
        while( a < b && isP( a, "(" ) && closeOf( a ) == b )
        {
            ++a;
            --b;
        }
        while( a < b && ( isP( a, "&" ) || isP( a, "*" ) ) )
        {
            ++a;
        }
        if( a > b || b >= toks_.size() )
        {
            return;
        }
        LinkKind wk = kind;
        if( const auto inner = wrapped( a, b, wk ) )
        {
            exprInto( inner->first, inner->second, kind == LinkKind::Alias ? wk : kind, call );
            return;
        }
        if( a == b && isId( a ) )
        {
            if( const VarId v = lookup( text( a ), a ); v != kNoVar )
            {
                keep( v, kind, call );
            }
            else if( reach::cpp::isMemberSpelling( text( a ) ) )
            {
                keep( fieldVar( text( a ) ), kind, call );
            }
            return;
        }
        if( isChain( a, b ) )
        {
            chainInto( a, b, kind, call );
            return;
        }
        if( isP( b, "]" ) )
        {
            loseAll( a, b, Lost::Reducer );   // an element
            return;
        }
        if( isP( b, ")" ) )
        {
            callInto( a, b );
            return;
        }
        if( b >= a + 3 && isId( b ) && isAccess( b - 1 ) && isP( b - 2, ")" ) )
        {
            // `f( .. ).member`: a member of a call's result carries the result's link (`rawTokens( q ).toks`); a reducer
            // member (`.size`, `.front`) would be a call and is read above.
            exprInto( a, b - 2, kind, call );
            return;
        }
        loseAll( a, b, Lost::Other );
    }

    // A call expression spanning [a, b] (b its closing parenthesis).
    void callInto( std::size_t a, std::size_t b )
    {
        std::size_t open = b;
        for( int depth = 0; open > a; --open )
        {
            depth += isP( open, ")" ) ? 1 : isP( open, "(" ) ? -1 : 0;
            if( depth == 0 )
            {
                break;
            }
        }
        std::size_t name = open - 1;
        if( isP( name, ">" ) || isP( name, ">>" ) )
        {
            for( int depth = 0; name > a; --name )
            {
                depth += isP( name, ">" ) ? 1 : isP( name, ">>" ) ? 2 : isP( name, "<" ) ? -1 : 0;
                if( depth <= 0 )
                {
                    --name;
                    break;
                }
            }
        }
        if( !isId( name ) || name < a )
        {
            loseAll( a, b, Lost::Other );
            return;
        }
        const std::string_view w = text( name );
        if( name > a && isAccess( name - 1 ) )
        {
            const std::size_t rs = chainStart( name - 2 );
            if( rw::isOneOf( w, kCpp.reducerCalls ) )
            {
                loseAll( rs, name - 2, Lost::Reducer );
            }
            else if( rw::isOneOf( w, kCpp.cutCalls ) )
            {
                loseAll( rs, name - 2, Lost::Capped );
            }
            else if( w == "begin" || w == "end" || w == "cbegin" || w == "cend" )
            {
                exprInto( rs, name - 2, LinkKind::View, kNone );
            }
            else
            {
                loseAll( a, b, Lost::CallResult );
            }
            return;
        }
        const auto site = std::ranges::lower_bound( m_.calls, std::uint32_t( name ), {}, &CallSite::tok );
        if( site == m_.calls.end() || site->tok != name )
        {
            loseAll( a, b, Lost::Other );
            return;
        }
        if( site->cap != kNone || ( !site->member && rw::isOneOf( w, kCpp.clampCalls ) ) )
        {
            loseAll( open, b, Lost::Capped );
            return;
        }
        if( site->target == kNone )
        {
            loseAll( open, b, site->inRepo ? Lost::Bind : Lost::CallResult );
            return;
        }
        const GrowFacts&               g    = all_[site->target].grow;
        const std::span<const CallArg> args = argsOf( m_, *site );
        const std::uint32_t            ci   = std::uint32_t( site - m_.calls.begin() );
        for( std::size_t i = 0; i < args.size(); ++i )
        {
            if( args[i].first > args[i].last || args[i].lambda )
            {
                continue;
            }
            if( i < kMaxParams && ( g.capsOut >> i & 1u ) != 0 )
            {
                loseAll( args[i].first, args[i].last, Lost::Capped );
            }
            else if( i < kMaxParams && ( g.ret >> i & 1u ) != 0 )
            {
                exprInto( args[i].first, args[i].last, LinkKind::CallResult, ci );
            }
            else
            {
                loseAll( args[i].first, args[i].last, Lost::CallResult );
            }
        }
    }

    ExprFacts visitorDriver( const Loop& l )
    {
        ExprFacts f{ std::uint32_t( m_.srcs.size() ), 0, std::uint32_t( m_.lost.size() ), 0 };
        const CallSite& c = m_.calls[l.visitorCall];
        for( const CallArg& a : argsOf( m_, c ) )
        {
            if( !a.lambda && a.first <= a.last )
            {
                exprInto( a.first, a.last, LinkKind::Alias, kNone );
            }
        }
        if( c.member )
        {
            exprInto( chainStart( c.tok - 2 ), c.tok - 2, LinkKind::Alias, kNone );
        }
        f.srcEnd  = std::uint32_t( m_.srcs.size() );
        f.lostEnd = std::uint32_t( m_.lost.size() );
        return f;
    }

    // g( x, y ) where g grows its parameter y from x: y links to x.
    void outArgLinks()
    {
        for( std::uint32_t ci = 0; ci < m_.calls.size(); ++ci )
        {
            const CallSite& c = m_.calls[ci];
            if( c.target == kNone || c.cap != kNone )
            {
                continue;
            }
            const GrowFacts&               g    = all_[c.target].grow;
            const std::span<const CallArg> args = argsOf( m_, c );
            for( std::size_t bi = 0; bi < args.size() && bi < kMaxParams; ++bi )
            {
                if( g.out[bi] == 0 || args[bi].plainVar == kNoVar )
                {
                    continue;
                }
                for( std::size_t ai = 0; ai < args.size() && ai < kMaxParams; ++ai )
                {
                    if( ( g.out[bi] >> ai & 1u ) == 0 || ( g.capsOut >> ai & 1u ) != 0 )
                    {
                        continue;
                    }
                    for( const Src& s : srcsOf( m_, args[ai].facts ) )
                    {
                        m_.links.push_back( { args[bi].plainVar, s.var, LinkKind::OutArg, ci } );
                    }
                }
            }
        }
    }

    // An append inside a loop (directly, or through a callee that appends to that argument) fills the collection from the
    // drivers of every enclosing loop it outlives. A collection declared inside a loop's body is rebuilt per element
    // (`std::vector parts{ r.text }` in `for( r : raw )`): that loop does not fill it.
    void fillFrom( VarId dst, std::uint32_t loop )
    {
        for( std::uint32_t l = loop; l != kNone && dst != kNoVar; l = m_.loops[l].parent )
        {
            if( m_.vars[dst].declTok > m_.loops[l].tok )
            {
                continue;
            }
            for( const Src& s : srcsOf( m_, m_.loops[l].driver ) )
            {
                if( s.var != dst )
                {
                    m_.links.push_back( { dst, s.var, LinkKind::Fill, kNone } );
                }
            }
        }
    }

    void fillLinks()
    {
        for( const CollSite& g : m_.grows )
        {
            if( g.loop != kNone )
            {
                fillFrom( lookup( g.root, g.tok ), g.loop );
            }
        }
        for( const CallSite& c : m_.calls )
        {
            if( c.target == kNone || c.loop == kNone )
            {
                continue;
            }
            const std::span<const CallArg> args = argsOf( m_, c );
            for( std::size_t j = 0; j < args.size() && j < kMaxParams; ++j )
            {
                if( ( all_[c.target].grow.appends >> j & 1u ) != 0 && args[j].plainVar != kNoVar )
                {
                    fillFrom( args[j].plainVar, c.loop );
                }
            }
        }
    }
};
// ══ end CD-MINI ═════════════════════════════════════════════════════════════════════════════════════════════════════════

// ─── the tree driver ───────────────────────────────────────────────────────────────────────────────────────────────────

inline std::vector<std::uint32_t> lineStartsOf( std::string_view s )
{
    std::vector<std::uint32_t> out{ 0 };
    for( std::uint32_t i = 0; i < s.size(); ++i )
    {
        if( s[i] == '\n' )
        {
            out.push_back( i + 1 );
        }
    }
    return out;
}

// Field names to their one field (pinned) or to "more than one" (unpinned).
inline FieldTable fieldTableOf( const IngestResult& ing )
{
    FieldTable t;
    t.reserve( ing.fields.size() );
    for( std::uint32_t i = 0; i < ing.fields.size(); ++i )
    {
        const Symbol& f = ing.fields[i];
        if( f.name.empty() || f.scope.empty() )
        {
            continue;
        }
        auto [ it, fresh ] = t.try_emplace( std::string_view( f.name ), FieldInfo{ i, true } );
        it->second.pinned = fresh;
    }
    return t;
}

// The reach module's verdict for the call fact at `byte` in `fn`: bind and target NodeId.
inline std::pair<reach::Bind, NodeId> reachVerdict( const reach::ReachTree& rt, NodeId fn, std::uint32_t byte )
{
    if( fn >= rt.localOf.size() || rt.localOf[fn] == UINT32_MAX )
    {
        return { reach::Bind::Unbound, kNoNode };
    }
    const reach::LocalFacts& lf    = rt.local[ rt.localOf[fn] ];
    const auto               first = rt.facts.begin() + lf.factBegin;
    const auto               last  = rt.facts.begin() + lf.factEnd;
    const auto               it    = std::lower_bound( first, last, byte, []( const reach::CallFact& f, std::uint32_t b ) { return f.byte < b; } );
    if( it == last || it->byte != byte )
    {
        return { reach::Bind::Unbound, kNoNode };
    }
    const reach::Bind b = rt.bind[ std::size_t( it - rt.facts.begin() ) ];
    return { b, b == reach::Bind::Certain ? NodeId( it->callee ) : kNoNode };
}

struct CapTreeBuild
{
    Tree                  tree;
    reach::ReachTree      reach;
    std::vector<FileText> files;   // parallel to ing.files (empty for a file not read)
    std::vector<std::vector<std::uint32_t>> lineStarts;
    std::vector<std::string> limitLines;
};

template <class Keep, class Read>
inline void readModels( CapTreeBuild& b, const IngestResult& ing, const FieldTable& fields, Keep keepFile, Read readFile )
{
    Tree& t = b.tree;
    t.modelOf.assign( ing.symbols.size(), kNone );
    std::vector<std::vector<NodeId>> byFile( ing.files.size() );
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && s.endByte > s.sigStartByte && s.fileId < byFile.size() )
        {
            byFile[s.fileId].push_back( i );
        }
    }
    b.files.resize( ing.files.size() );
    b.lineStarts.resize( ing.files.size() );
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( byFile[f].empty() || !keepFile( f ) )
        {
            continue;
        }
        ++t.counts.files;
        std::optional<std::string> bytes = readFile( f );
        if( !bytes )
        {
            ++t.counts.filesUnread;
            continue;
        }
        FileText& ft = b.files[f];
        ft.bytes     = std::move( *bytes );
        ft.toks      = ds::lexCpp( ft.bytes );
        b.lineStarts[f] = lineStartsOf( ft.bytes );
        std::vector<NodeId> byStart = byFile[f];
        const auto          startOf = [ & ]( NodeId o ) { return ing.symbols[o].sigStartByte; };
        std::ranges::sort( byStart, {}, startOf );
        const auto tokAt = [ & ]( std::uint32_t byte )
        {
            return std::size_t( std::lower_bound( ft.toks.begin(), ft.toks.end(), byte, []( const ds::Tok& tk, std::uint32_t x ) { return tk.begin < x; } ) - ft.toks.begin() );
        };
        for( const NodeId n : byFile[f] )
        {
            const Symbol&     s    = ing.symbols[n];
            const std::size_t body = tokAt( s.sigEndByte );
            if( s.endByte > ft.bytes.size() || body >= ft.toks.size() || ds::tokText( ft.bytes, ft.toks[body] ) != "{" || ft.toks[body].begin >= s.endByte )
            {
                ++t.counts.fnsNoBody;
                continue;
            }
            FnModel m;
            m.fn   = n;
            m.file = f;
            // Nested definitions are read on their own: the ones starting inside this body are a run of byStart.
            for( auto it = std::ranges::upper_bound( byStart, s.sigStartByte, {}, startOf ); it != byStart.end() && ing.symbols[*it].sigStartByte < s.endByte; ++it )
            {
                const Symbol& x = ing.symbols[*it];
                if( x.endByte <= s.endByte )
                {
                    m.holes.push_back( { std::uint32_t( tokAt( x.sigStartByte ) ), std::uint32_t( tokAt( x.endByte ) ) - 1 } );
                }
            }
            std::sort( m.holes.begin(), m.holes.end() );
            CapFnReader( ft.bytes, ft.toks, m, fields ).read( s.name, tokAt( s.sigStartByte ), body );
            t.counts.varsCut += m.varsCut ? 1u : 0u;
            t.counts.paramsCut += m.paramsCut;
            t.counts.loopsNoDriver += m.loopsNoDriver;
            t.modelOf[n] = std::uint32_t( t.fns.size() );
            t.fns.push_back( std::move( m ) );
        }
    }
    t.counts.fns = t.fns.size();
}

// Bind every call to the reach module's verdict, and index the certain call sites by their target.
inline void bindModels( CapTreeBuild& b )
{
    Tree&                      t = b.tree;
    std::vector<std::uint32_t> perTarget( t.fns.size() + 1, 0 );
    for( const reach::LocalFacts& lf : b.reach.local )   // reachVerdict's binary search: each function's facts in byte order
    {
        DASSERT( std::is_sorted( b.reach.facts.begin() + lf.factBegin, b.reach.facts.begin() + lf.factEnd,
                                 []( const reach::CallFact& x, const reach::CallFact& y ) { return x.byte < y.byte; } ) );
    }
    for( FnModel& m : t.fns )
    {
        DASSERT( std::ranges::is_sorted( m.calls, {}, &CallSite::tok ) );   // the reader's lower_bound over its own call sites
        for( CallSite& c : m.calls )
        {
            const auto [ bind, to ] = reachVerdict( b.reach, m.fn, c.byte );
            c.bind   = bind;
            c.inRepo = bind != reach::Bind::Unbound;
            c.target = to != kNoNode && to < t.modelOf.size() ? t.modelOf[to] : kNone;
            if( c.target != kNone )
            {
                ++perTarget[c.target + 1];
            }
        }
    }
    for( std::size_t i = 0; i < t.fns.size(); ++i )
    {
        perTarget[i + 1] += perTarget[i];
    }
    t.callerOff = perTarget;
    t.callerFn.assign( perTarget.back(), 0 );
    t.callerCall.assign( perTarget.back(), 0 );
    std::vector<std::uint32_t> fill( perTarget.begin(), perTarget.end() - 1 );
    for( std::uint32_t fi = 0; fi < t.fns.size(); ++fi )
    {
        for( std::uint32_t ci = 0; ci < t.fns[fi].calls.size(); ++ci )
        {
            const std::uint32_t to = t.fns[fi].calls[ci].target;
            if( to != kNone )
            {
                t.callerFn[ fill[to] ]   = fi;
                t.callerCall[ fill[to] ] = ci;
                ++fill[to];
            }
        }
    }
}

// One round: every function's links from its callees' current facts, then (with `facts`) every function's new facts.
// Returns how many functions' facts changed.
inline std::size_t resolvePass( CapTreeBuild& b, const FieldTable& fields, bool facts )
{
    Tree& t = b.tree;
    for( FnModel& m : t.fns )
    {
        const FileText& ft = b.files[m.file];
        CapFnReader( ft.bytes, ft.toks, m, fields ).resolve( t.fns );
    }
    if( !facts )
    {
        return 0;
    }
    std::vector<GrowFacts> next( t.fns.size() );
    for( std::size_t i = 0; i < t.fns.size(); ++i )
    {
        next[i] = growFactsOf( t.fns[i], t.fns );
    }
    std::size_t changed = 0;
    for( std::size_t i = 0; i < t.fns.size(); ++i )
    {
        changed += next[i] == t.fns[i].grow ? 0u : 1u;
        t.fns[i].grow = next[i];
    }
    return changed;
}

// The rounds of DESIGN §2.3: resolve every function's links from its callees' facts, recompute the facts; form A after the
// first round (its limit fact is textual), then kGrowRounds more, then the final resolve the walk reads.
inline void resolveModels( CapTreeBuild& b, const FieldTable& fields )
{
    Tree& t = b.tree;
    resolvePass( b, fields, true );
    for( FnModel& m : t.fns )
    {
        const FileText& ft = b.files[m.file];
        CapFnReader( ft.bytes, ft.toks, m, fields ).formA( t.fns );
    }
    for( std::size_t r = 0; r < kGrowRounds; ++r )
    {
        // Facts that still moved in the last round were not at their fixpoint: links one call deeper are lost (counted).
        t.counts.growUnconverged = resolvePass( b, fields, true );
    }
    resolvePass( b, fields, false );
}

// A call to a function with a limit parameter that is handed neither a constant nor a literal (DESIGN §5 case 2: the cap
// removed on a path). self_size=1 when it is the operand's own size: the limit then bounds nothing.
inline void limitOpenLines( CapTreeBuild& b, const IngestResult& ing, std::string_view root )
{
    for( const FnModel& m : b.tree.fns )
    {
        const FileText& ft = b.files[m.file];
        for( const CallSite& c : m.calls )
        {
            if( c.target == kNone || c.cap != kNone )
            {
                continue;
            }
            const GrowFacts&               g    = b.tree.fns[c.target].grow;
            const std::span<const CallArg> args = argsOf( m, c );
            for( std::size_t j = 0; j < args.size() && j < kMaxParams; ++j )
            {
                if( ( g.limit >> j & 1u ) == 0 || !args[j].constName.empty() || args[j].literal || args[j].first > args[j].last )
                {
                    continue;
                }
                const std::string limit = tokSpelling( ft.bytes, ft.toks, args[j].first, args[j].last );
                std::string       operand;
                for( std::size_t i = 0; i < args.size() && i < kMaxParams && operand.empty(); ++i )
                {
                    if( i != j && ( g.iter >> i & 1u ) != 0 && args[i].first <= args[i].last )
                    {
                        operand = tokSpelling( ft.bytes, ft.toks, args[i].first, args[i].last );
                    }
                }
                const bool                        selfSize = !operand.empty() && ( limit == operand + ".size()" || limit == operand + ".length()" );
                const std::vector<std::uint32_t>& ls       = b.lineStarts[m.file];
                const std::size_t                 line     = std::size_t( std::upper_bound( ls.begin(), ls.end(), c.byte ) - ls.begin() );
                const Symbol& fs = ing.symbols[m.fn];
                b.limitLines.push_back( std::format( "limit {}:{} in={} callee={} param={} limit={} operand={} self_size={}", relForHash( ing.files[m.file], root ), line,
                                                     fs.scope.empty() ? fs.name : fs.scope + "::" + fs.name, c.name, j, dumpSafe( limit ),
                                                     operand.empty() ? std::string( "-" ) : dumpSafe( operand ), selfSize ? 1 : 0 ) );
            }
        }
    }
    std::sort( b.limitLines.begin(), b.limitLines.end() );
    b.tree.counts.limitOpen = b.limitLines.size();
}

template <class Keep, class Read>
inline CapTreeBuild buildCapTreeCpp( const IngestResult& ing, const Graph& g, std::string_view root, Keep keepFile, Read readFile )
{
    CapTreeBuild b;
    const auto   t0 = std::chrono::steady_clock::now();
    b.reach         = reach::cpp::buildReachCpp( ing, g, keepFile, readFile );
    const FieldTable fields = fieldTableOf( ing );
    readModels( b, ing, fields, keepFile, readFile );
    bindModels( b );
    for( FnModel& m : b.tree.fns )
    {
        const FileText& ft = b.files[m.file];
        CapFnReader( ft.bytes, ft.toks, m, fields ).feeds();
    }
    resolveModels( b, fields );
    const auto t1 = std::chrono::steady_clock::now();
    walkCaps( b.tree, b.reach, ing );
    limitOpenLines( b, ing, root );
    const auto t2 = std::chrono::steady_clock::now();
    b.tree.counts.modelMs = std::chrono::duration<double, std::milli>( t1 - t0 ).count();
    b.tree.counts.walkMs  = std::chrono::duration<double, std::milli>( t2 - t1 ).count();
    b.tree.fieldOwner.assign( ing.fields.size(), std::string() );
    for( const FnModel& m : b.tree.fns )
    {
        for( const auto& [ fid, v ] : m.fieldVars )
        {
            if( fid < ing.fields.size() && b.tree.fieldOwner[fid].empty() )
            {
                b.tree.fieldOwner[fid] = ing.fields[fid].scope + "." + ing.fields[fid].name;
            }
        }
    }
    return b;
}

inline void dumpCapTree( const CapTreeBuild& b, const IngestResult& ing, std::string_view root, std::FILE* out )
{
    const DumpCtx d{ b.tree, ing, root, b.lineStarts };
    dumpHeader( d, out );
    std::vector<std::size_t> order( b.tree.results.size() );
    for( std::size_t i = 0; i < order.size(); ++i )
    {
        order[i] = i;
    }
    const auto capKey = [ & ]( std::size_t i )
    {
        const CapResult& r = b.tree.results[i];
        const FnModel&   m = b.tree.fns[r.fn];
        return std::tuple( relForHash( ing.files[m.file], root ), m.caps[r.cap].byte );
    };
    std::stable_sort( order.begin(), order.end(), [ & ]( std::size_t x, std::size_t y ) { return capKey( x ) < capKey( y ); } );
    for( const std::size_t i : order )
    {
        const CapResult& r   = b.tree.results[i];
        const FnModel&   m   = b.tree.fns[r.fn];
        const FileText&  ft  = b.files[m.file];
        const CapSite&   cap = m.caps[r.cap];
        dumpCap( d, r, tokSpelling( ft.bytes, ft.toks, cap.opFirst, cap.opLast ), out );
    }
    for( const std::string& l : b.limitLines )
    {
        rw::emitTo( out, "{}\n", l );
    }
}

// RW_CAPDECAY_DUMP=<path> builds the C/C++ cap-decay tree over this side's files and appends its dump ("-": stderr). It runs
// inside computeSnapshot, so a side answered from the qsnap cache writes no dump: run with --no-cache (as the gate does).
inline void dumpOnRequest( const IngestResult& ing, const Graph& g, std::string_view root, const std::vector<char>* fileInBaseline )
{
    const char* path = std::getenv( "RW_CAPDECAY_DUMP" );
    if( path == nullptr || *path == '\0' )
    {
        return;
    }
    const auto inBase = [ & ]( std::uint32_t f ) { return fileInBaseline == nullptr || f >= fileInBaseline->size() || ( *fileInBaseline )[f] != 0; };
    const auto keep   = [ & ]( std::uint32_t f )
    {
        const DefectScan scan = langFacts( langOfPath( relForHash( ing.files[f], root ) ) ).defectScan;
        return inBase( f ) && ( scan == DefectScan::Cpp || scan == DefectScan::C );
    };
    const auto read = [ & ]( std::uint32_t f ) { return docparse::detail::readWholeFile( diskPath( ing, f ) ); };
    CapTreeBuild b  = buildCapTreeCpp( ing, g, root, keep, read );
    // The files of a language whose CapLang row is Off (Python, TypeScript / JavaScript, Rust): seen, not read (off_files=).
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const Lang l = langOfPath( relForHash( ing.files[f], root ) );
        b.tree.counts.offFiles += inBase( f ) && ( l == Lang::Python || l == Lang::TypeScript || l == Lang::JavaScript || l == Lang::Rust ) ? 1u : 0u;
    }
    if( std::string_view( path ) == "-" )
    {
        dumpCapTree( b, ing, root, stderr );
        return;
    }
    OwnedFile out = openOwnedFile( path, "ab" );
    if( !out )
    {
        rw::emitTo( stderr, "ripwire: RW_CAPDECAY_DUMP: cannot open {} for append; no cap-decay dump written\n", path );
        return;
    }
    dumpCapTree( b, ing, root, out.file );
    if( !out.close() )
    {
        rw::emitTo( stderr, "ripwire: RW_CAPDECAY_DUMP: closing {} failed; the cap-decay dump may be incomplete\n", path );
    }
}

}   // namespace rw::capdecay::cpp
