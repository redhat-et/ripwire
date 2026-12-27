// lookupgate.h — THE LOOKUP GATE: does a --for question ask a terminal lookup (where X is defined, who calls X, where a literal
// is raised, what is never called) about a subject its own words name? One function, keyed on the question TEXT only, so every
// page of one answer (page 1 and each next= page) reads the same class from the same words.
//
// WHY ONE PLACE. The per-class page budget (CLASS-BUDGET, forpagebudgetswitch.h: a lookup page 1 is capped shorter than an
// exploratory one) and the stop page's class= (card S4) key on the same reading; two copies of it would drift.
//
// THE RULE (TERMINAL-P1 stage 0, tmp/orch-1130/terminal-p1/gate.py `T:` branches, transcribed; nothing added): the cue rule's class
// (questionclass.h classifyV2, P0-4b rule2) AND a QSUBJECT v1 subject of the right form (questionsubject.h readSubject, stages A + B —
// the text, no index):
//   where-defined  a plain subject (not the import form) chosen after or before the where-defined cue, or the only name; at most one
//                  plain name in the question (two when one owns the other: "the `A` interface's `m` method")
//   who-calls      a plain subject, the who-calls cue, the same name count
//   find-literal   a quoted literal
//   dead-code      a file scope, a name pattern or a plain subject
// Everything else — the import-form where-defined (a re-export chain wants the medium page), a question that names nothing, how /
// path / change questions — is exploratory, unless the WIDENING below reads it as a lookup (W1-W4 under the guards, LOOKUP-WIDEN).
// MEASURED (CLASS-PAGE stage 0, 130 graded DEV rows): 9 fire, every one needs <= 8 KB of page 1 to keep its items (100 %); the cue
// alone fires 14 (93 %), and the one row the subject requirement rejects (an import-form where-defined) needs 14 KB.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "questionclass.h"     // classifyV2 — the cue rule
#include "questionsubject.h"   // readSubject — the question's subject as its text says it
#include "forroute.h"          // multiPartQuestion (the shared guard) and the \b / phrase readers the widening shares
#include "lexical.h"           // routeLower — the ASCII-lowered question
#include "lookupwidenswitch.h" // lookupWidenOn — the widening's switch
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

namespace rw::lookupgate
{

enum class Lookup : std::uint8_t
{
    None,           // exploratory: not a terminal lookup, or no subject of the right form
    WhereDefined,
    WhoCalls,
    FindLiteral,
    DeadCode,
    Blast,          // LOOKUP-WIDEN W4: what breaks if / what depends on ONE named symbol (a lookup page; no route or stop of its own)
};

namespace detail
{
// A plain subject: a name was chosen and not through the import form.
[[nodiscard]] inline bool plainSubject( const qsubject::TextSubject& t ) noexcept
{
    return !t.primary.empty() && t.why.find( "import" ) == std::string_view::npos;
}
// One plain name in the question, or two when one owns the other.
[[nodiscard]] inline bool oneName( const qsubject::TextSubject& t ) noexcept
{
    return t.plainCount <= ( t.owner.empty() ? 1u : 2u );
}
// The subject was chosen beside the where-defined cue, or is the question's only name.
[[nodiscard]] inline bool whereDefinedPick( const qsubject::TextSubject& t ) noexcept
{
    const bool besideCue = ( t.why == "first-after-cue" || t.why == "last-before-cue" ) && t.cue == "where-defined";
    return besideCue || t.why == "sole";
}
}   // namespace detail

namespace detail
{
// ── WIDEN (owner 12-04; EXPLORE-CAP stage 0 Q3, tmp/orch-1204/explore-cap/scripts/q3_widen.py transcribed) ───────────────────────────
// A question the cue rule leaves exploratory is a lookup on ONE of (and under none of the guards: forroute.h multiPartQuestion G1 G2
// G5, and G3 the import form, G4 an add / write request):
//   W1 where-defined noun   definition | defined | declaration | declared | defines, and exactly one code-shaped name
//   W2 callers / launchers  callers | call sites | who|what calls|launches|invokes|uses|runs, and exactly one code-shaped name
//   W3 bare name            the whole question is one code-shaped name, optionally after struct|class|function|def|enum|type|fn|method|interface
//   W4 blast, one subject   what breaks if | what depends on | impact of chang… | change impact | affected by a change to | which test(s)
//                           (files) (should|to) run if i change, and exactly one code-shaped name that is not a file
// A file path beside the name is a scope, not a second name; W4 > W1 > W2 when two cues are present.
// MEASURED (stage 0, q3/widen.json): 10 dev rows move to the lookup cap with 0 Complete lost (145,836 -> 69,353 page-1 B); 9 of 106
// real exploratory agent calls move ("cmd_find_target definition", "impact of changing Region.intersection in geometry.py").
// Code-shaped name: a backtick span, or a token [A-Za-z_@#][\w.:/<>()-#@]* (trailing .,:;?) stripped) holding one of _ . : / < > ( )
// and a letter, a lower-to-upper step, or a letter and a digit.
[[nodiscard]] inline bool tokenHead( char c ) noexcept { return forroute::detail::isAsciiAlpha( c ) || c == '_' || c == '@' || c == '#'; }
[[nodiscard]] inline bool tokenTail( std::string_view s, std::size_t at ) noexcept
{
    return forroute::detail::isWordAt( s, at ) || std::string_view( ".:/<>()-#@" ).find( s[ at ] ) != std::string_view::npos;
}
[[nodiscard]] inline bool codeShaped( std::string_view t ) noexcept
{
    bool letter = false, digit = false, mark = false, hump = false;
    for( std::size_t i = 0; i < t.size(); ++i )
    {
        letter = letter || forroute::detail::isAsciiAlpha( t[ i ] );
        digit  = digit || forroute::detail::isAsciiDigit( t[ i ] );
        mark   = mark || std::string_view( "_.:/<>()" ).find( t[ i ] ) != std::string_view::npos;
        hump   = hump || ( i + 1 < t.size() && strkern::isAsciiLower( t[ i ] ) && strkern::isAsciiUpper( t[ i + 1 ] ) );
    }
    return ( mark && letter ) || hump || ( letter && digit );
}
[[nodiscard]] inline bool fileShaped( std::string_view n ) { return forroute::detail::pathShaped( n ); }
// The question's code-shaped names (q as typed: a camel hump is case-sensitive): every backtick span, then the code-shaped tokens of the
// text outside them; and how many of them are not files.
struct Names
{
    std::size_t all     = 0;
    std::size_t symbols = 0;
};
[[nodiscard]] inline Names codeNames( std::string_view q )
{
    Names       n;
    std::string rest( q );
    const auto  count = [ & ]( std::string_view name )
    {
        ++n.all;
        n.symbols += fileShaped( name ) ? 0 : 1;
    };
    for( std::size_t open = rest.find( '`' ); open != std::string::npos; open = rest.find( '`', open ) )
    {
        const std::size_t close = rest.find( '`', open + 1 );
        if( close == std::string::npos )
        {
            break;
        }
        if( close > open + 1 )   // q3_widen.py's `([^`]+)`: an empty pair is no span
        {
            count( std::string_view( rest ).substr( open + 1, close - open - 1 ) );
            rest.replace( open, close - open + 1, " " );
            ++open;
        }
        else
        {
            open = close;
        }
    }
    const std::string_view r( rest );
    for( std::size_t at = 0; at < r.size(); )
    {
        if( !tokenHead( r[ at ] ) )
        {
            ++at;
            continue;
        }
        const std::size_t from = at++;
        while( at < r.size() && tokenTail( r, at ) )
        {
            ++at;
        }
        std::string_view t = r.substr( from, at - from );
        while( !t.empty() && std::string_view( ".,:;?)" ).find( t.back() ) != std::string_view::npos )
        {
            t.remove_suffix( 1 );
        }
        // prose, not a name (REV-071 F3): a plural "definition(s)" (its ")" stripped above) and the abbreviations e.g / i.e / etc
        if( t.ends_with( "(s" ) )
        {
            t.remove_suffix( 2 );
        }
        static constexpr std::string_view kAbbrev[] = { "e.g", "i.e", "etc", "vs", "cf" };
        if( codeShaped( t ) && std::ranges::find( kAbbrev, rw::routeLower( t ) ) == std::ranges::end( kAbbrev ) )
        {
            count( t );
        }
    }
    return n;
}
// `phrase` at a \b on its left, and on its right too when `right` (lq ASCII-lowered).
[[nodiscard]] inline bool hasPhrase( std::string_view lq, std::string_view phrase, bool right = true )
{
    return forroute::detail::occursWhere( lq, phrase, [ & ]( std::size_t at )
    {
        return forroute::detail::isBoundary( lq, at ) && ( !right || forroute::detail::isBoundary( lq, at + phrase.size() ) );
    } );
}
[[nodiscard]] inline bool anyPhrase( std::string_view lq, std::span<const std::string_view> phrases, bool right = true )
{
    return std::ranges::any_of( phrases, [ & ]( std::string_view p ) { return hasPhrase( lq, p, right ); } );
}
// G3 the import form: import | imported | imports | re-export… | reexport… | "from @" | "from a.b"
[[nodiscard]] inline bool importForm( std::string_view lq )
{
    static constexpr std::string_view kWords[]    = { "import", "imported", "imports" };
    static constexpr std::string_view kPrefixes[] = { "re-export", "reexport", "from @" };
    if( anyPhrase( lq, kWords ) || anyPhrase( lq, kPrefixes, /*right=*/false ) )
    {
        return true;
    }
    // \bfrom [a-z_]+\.[a-z_.]+
    const auto lowerName = []( char c ) { return strkern::isAsciiLower( c ) || c == '_'; };
    return forroute::detail::occursWhere( lq, "from ", [ & ]( std::size_t at )
    {
        std::size_t i = at + 5;
        const std::size_t head = i;
        while( i < lq.size() && lowerName( lq[ i ] ) )
        {
            ++i;
        }
        return forroute::detail::isBoundary( lq, at ) && i > head && i + 1 < lq.size() && lq[ i ] == '.' && ( lowerName( lq[ i + 1 ] ) || lq[ i + 1 ] == '.' );
    } );
}
// G4 an add / write / edit request: the question starts with add | write | implement | create | make, or an edit verb (REV-071 F3: "fix
// the bug in `X` where the declared cap …", "rename `X` and update its callers" are change requests, not lookups; "change" only when
// not "change impact"), or says "add a new"
[[nodiscard]] inline bool addRequest( std::string_view lq )
{
    static constexpr std::string_view kVerbs[] = { "add", "write", "implement", "create", "make", "fix", "rename", "refactor", "update",
                                                   "remove", "delete", "edit", "modify", "rewrite", "replace", "move", "extend",
                                                   "support", "debug", "migrate", "convert", "change" };
    const std::size_t start = lq.find_first_not_of( " \t\n\r\f\v" );
    const std::string_view head = start == std::string_view::npos ? std::string_view() : lq.substr( start );
    const bool leads = std::ranges::any_of( kVerbs, [ & ]( std::string_view v )
    {
        return head.starts_with( v ) && forroute::detail::isBoundary( head, v.size() ) && !( v == "change" && hasPhrase( head, "change impact" ) );
    } );
    return leads || hasPhrase( lq, "add a new" );
}
inline constexpr std::string_view kW1Words[] = { "definition", "defined", "declaration", "declared", "defines" };
// "who uses" / "what uses" are not W2 (REV-071 F3): "who uses GitHub tokens" asks about a concept; no measured row spelled them
inline constexpr std::string_view kW2Words[] = { "callers", "call sites", "call-sites", "who calls", "who launches", "who invokes",
                                                 "who runs", "what calls", "what launches", "what invokes", "what runs" };
inline constexpr std::string_view kW4Words[] = {
    "what breaks if", "what depends on", "change impact", "affected by a change to",
    "which test run if i change", "which tests run if i change", "which test files run if i change", "which tests files run if i change",
    "which test should run if i change", "which tests should run if i change", "which test files should run if i change",
    "which tests files should run if i change", "which test to run if i change", "which tests to run if i change",
    "which test files to run if i change", "which tests files to run if i change" };
inline constexpr std::string_view kW3Kinds[] = { "struct", "class", "function", "def", "enum", "type", "fn", "method", "interface" };
// How many whitespace-separated words `q` has (Python str.split()); `first` is the first one.
[[nodiscard]] inline std::size_t splitWords( std::string_view q, std::string_view& first )
{
    std::size_t n = 0;
    for( std::size_t at = q.find_first_not_of( " \t\n\r\f\v" ); at != std::string_view::npos; )
    {
        const std::size_t end = std::min( q.find_first_of( " \t\n\r\f\v", at ), q.size() );
        if( n++ == 0 )
        {
            first = q.substr( at, end - at );
        }
        at = q.find_first_not_of( " \t\n\r\f\v", end );
    }
    return n;
}
// The widened class of `q`, or None.
[[nodiscard]] inline Lookup widenedClass( std::string_view q )
{
    const std::string lq = rw::routeLower( q );
    if( forroute::multiPartQuestion( lq ) || importForm( lq ) || addRequest( lq ) )
    {
        return Lookup::None;
    }
    // G3 also reads the import form QSUBJECT reads (a Rust `use crate::a::B`, an ES `import { B } from`): the cue rule's own exclusion,
    // which q3_widen.py's word list does not spell (classbudgetcheck (K): a re-export chain wants the medium page)
    if( qsubject::readSubject( q ).why.find( "import" ) != std::string_view::npos )
    {
        return Lookup::None;
    }
    const Names      names = codeNames( q );
    std::string_view first;
    const std::size_t words = splitWords( q, first );
    if( words <= 2 && names.all == 1 && ( words == 1 || std::ranges::find( kW3Kinds, rw::routeLower( first ) ) != std::ranges::end( kW3Kinds ) ) )
    {
        return Lookup::WhereDefined;   // W3
    }
    if( names.symbols != 1 )
    {
        return Lookup::None;
    }
    if( anyPhrase( lq, kW4Words ) || hasPhrase( lq, "impact of chang", /*right=*/false ) )
    {
        return Lookup::Blast;   // W4
    }
    if( anyPhrase( lq, kW1Words ) )
    {
        return Lookup::WhereDefined;   // W1
    }
    return anyPhrase( lq, kW2Words ) ? Lookup::WhoCalls : Lookup::None;   // W2
}
}   // namespace detail

// The cue rule's class (the TERMINAL-P1 reading above), or None.
[[nodiscard]] inline Lookup cueClass( std::string_view q )
{
    using qclass::QClass;
    const QClass cls = qclass::classifyV2( q );
    if( cls != QClass::WhereDefined && cls != QClass::WhoCalls && cls != QClass::FindLiteral && cls != QClass::DeadCode )
    {
        return Lookup::None;   // the cue rule alone decides these: skip the subject read
    }
    const qsubject::TextSubject t     = qsubject::readSubject( q );
    const bool                  plain = detail::plainSubject( t );
    switch( cls )
    {
    case QClass::WhereDefined:
        return plain && detail::whereDefinedPick( t ) && detail::oneName( t ) ? Lookup::WhereDefined : Lookup::None;
    case QClass::WhoCalls:
        return plain && t.cue == "who-calls" && detail::oneName( t ) ? Lookup::WhoCalls : Lookup::None;
    case QClass::FindLiteral:
        return !t.literal.empty() ? Lookup::FindLiteral : Lookup::None;
    case QClass::DeadCode:
        return !t.file.empty() || !t.glob.empty() || plain ? Lookup::DeadCode : Lookup::None;
    default:
        return Lookup::None;
    }
}

// THE ONE CLASS FUNCTION: the lookup a question asks, or None (exploratory) — the cue rule's class, else the widened one. The shared
// guard (forroute.h multiPartQuestion) reads the cue class too (REV-071 F4): a multi-part where-defined or who-calls question ("Where is
// `X` defined and why does it …") left the --defs route, so it is not served the lookup cap either.
[[nodiscard]] inline Lookup lookupClass( std::string_view q )
{
    const Lookup cue = cueClass( q );
    if( !lookupwiden::lookupWidenOn() )
    {
        return cue;
    }
    if( cue == Lookup::None )
    {
        return detail::widenedClass( q );
    }
    const bool guarded = ( cue == Lookup::WhereDefined || cue == Lookup::WhoCalls ) && forroute::multiPartQuestion( rw::routeLower( q ) );
    return guarded ? Lookup::None : cue;
}

[[nodiscard]] inline bool isLookup( std::string_view q ) { return lookupClass( q ) != Lookup::None; }

}   // namespace rw::lookupgate
