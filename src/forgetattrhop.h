#pragma once
// forgetattrhop.h — THE PYTHON `__getattr__` HOP on a pointer row of a compact-route --for answer (lane getattr-hop, card XF #4
// GETATTR-HOP).
//
// WHY. `__getattr__` is Python's dynamic attribute path: an attribute that exists at runtime and appears nowhere as a definition.
// A question whose answer runs through one gets an answer that NAMES the `__getattr__` and stops. Three measured shapes, all at the
// 2026-11 corpus pins:
//   · textual `from textual.widgets import TabPane` — the tail row `src/textual/widgets/__init__.py __getattr__,__all__,
//     _WIDGETS_LAZY_LOADING_CACHE` is on page 1, and the helper that decides the module name (`camel_to_snake`, src/textual/case.py)
//     is one resolved call edge away and was printed nowhere.
//   · pydantic "where a model's effective frozen setting comes from" — the demoted sigs row `pydantic/_internal/_config.py
//     ConfigWrapper.__getattr__` is on page 1; the default table its body falls back to (`config_defaults`, :261, same file) was
//     printed nowhere.
//   · django's `LazySettings.__getattr__` is NOT printed as a row at all on its cell, so this file cannot and does not fire there —
//     the rule below is "a row the answer already prints", never a new search.
// The insight the card rests on: the hop is from something ALREADY ON THE PAGE, so no row is chosen differently and no search is
// added. It rides on an existing row the way mem= (formembers.h) and ctor_calls= (forctorhop.h) do.
//
// WHAT. A POINTER ROW the answer already prints that names a Python `__getattr__` with a body — a tail row (`<t p= sym=…/>`, the
// sym= list of one file) or a demoted sigs row (`<t p= sym="Owner.__getattr__" r=…/>`, fordemoteall.h) — gains
//   ga="a,b,…"     up to kForGetattrHopCap names, and
//   ga_more="N"    N more names it did not list (absent when none was cut).
// The names come from exactly TWO index readings of that one definition, both of them facts about its own text:
//   (A) the callee names the index RESOLVED from it (a call edge; `camel_to_snake` is this leg), and
//   (B) the names the index defines IN THE SAME FILE that its body mentions as a whole word (`config_defaults`, `effective_config`
//       and every `self.x` read of an indexed field are this leg) — the file's module-level defs and its fields.
// Order: (A) in byte order, then (B) by declaration line then name; a name rides once and a name the row ALREADY shows (its own
// sym= list) is left out, counted in ga_more= like every other cut.
//
// A POINTER, NOT A REACH CLAIM. Python's attribute path cannot be resolved statically and this file does not pretend otherwise: ga=
// is a list of NAMES — a resolved call edge, or a same-file definition the body mentions. It is never a claim that the attribute
// the caller asked for resolves to one of them, and it carries no p= and no line for anything, because a name alone is what is
// proven. The legend clause says so in those words (the `<unres>`/`<syms>` posture, and defines='s wording).
//
// CAP AND DISCLOSURE. kForGetattrHopCap = 4 — the card names the hazard by name (django's `_wrapped` forwarding floods a
// `__getattr__`'s neighbourhood). A cut is never silent: the count rides in ga_more= on the same row, the mem_more=/ctor_calls_more=
// form.
//
// NOT ON: a row that is not a pointer row; a `__getattr__` with no body (django's `__getattr__ = new_method_proxy(getattr)` is a
// variable, not a definition); a name the index binds to more than one such definition in that file (which one the row means is not
// provable — no list at all, never a guess); a definition whose text the answer already serves whole; a non-Python `__getattr__`.
// Posture: mem='s — the compact route, XML, the DEFAULT regime (no explicit --token-budget). RIPWIRE_NO_GETATTR_HOP (any value)
// turns it off: the A/B handle. Gate: test/forgetattrhopcheck.sh.

#include "clones.h"             // readCloneSourceFile — one indexed file's bytes through the one disk-path seam
#include "forfold.h"            // fold_detail::overlapsServed — the fold's own "the answer already carries this text" reading
#include "formembers.h"         // MemberNamesServed — the one served-text set the late splices share
#include "forrowlines.h"        // rowlines::readOpenTag / unescaped — the one strict open-tag reader of a --for answer
#include "graph.h"
#include "darkflags.h"          // containsWord — the ONE whole-word test over text
#include "infra/sortutil.h"     // svLess / sortUnique
#include "model.h"
#include "receiverevidence.h"   // ReceiverEvidence::callableKind
#include "serialize.h"          // lensRowPath — p= as every --for row prints it

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{

// The DYNAMIC-ATTRIBUTE HOOK of each language, as a per-language TABLE and not a shared-file `== Lang::` predicate: that
// count is a ratchet that may fall and may never rise (test/langidentity/ratchet.tsv), and a table is the shape the house
// folds such an arm into. Only Python's row is armed by this card — every other language's is empty, and an empty row is
// what makes the hop Python-only — so adding a language here is the whole change needed to extend it (Ruby's
// `method_missing`, PHP's `__get`), once that language's hop is measured and gated.
inline constexpr std::array<std::string_view, kLangCount> kDynAttrHookOfLang = []
{
    std::array<std::string_view, kLangCount> table{};   // value-initialised: every language has no hook unless armed below
    table[ static_cast<std::size_t>( Lang::Python ) ] = "__getattr__";
    return table;
}();
// The hook `lang` spells, or "" when it has none.
inline std::string_view dynAttrHookOf( Lang lang ) noexcept
{
    return enumTableAt( kDynAttrHookOfLang, lang, std::string_view{} );
}
// Python's spelling, for the row reader (a row's sym= is matched against the hook of the definition it resolves to).
inline constexpr std::string_view kGetattrHookName = "__getattr__";

// How many names a pointer row lists; the rest is counted in ga_more=. The card's cap: django's `_wrapped` forwarding floods a
// `__getattr__`'s neighbourhood, so a small cap is the feature's own blow-up guard.
inline constexpr std::ptrdiff_t kForGetattrHopCap = 4;
static_assert( kForGetattrHopCap == 4, "kForGetattrHopLegend states the cap: move the sentence with the constant" );

// The A/B switch: the hop rides unless RIPWIRE_NO_GETATTR_HOP is set. The caller adds the posture (compact route, XML, default).
inline bool forGetattrHopOn()
{
    return std::getenv( "RIPWIRE_NO_GETATTR_HOP" ) == nullptr;
}

inline constexpr std::string_view kForCompactGetattrHopLegend =
    "; t ga= a Python __getattr__ row's resolved callees then same-file names its body reads, names only (no resolution claim), ga_more= cut";
inline constexpr std::string_view kForGetattrHopLegend =
    "; ga= on a pointer row naming a Python __getattr__: up to 4 names, its index-resolved callees then the same-file definitions its "
    "body mentions as a whole word, ga_more= the names not listed, names only and never a claim the dynamic attribute resolves to one";
static_assert( kForCompactGetattrHopLegend.find( ';', 1 ) == std::string_view::npos && kForGetattrHopLegend.find( ';', 1 ) == std::string_view::npos,
               "one clause each: a ';' inside would split it (the legend's clause separator)" );

// The names one `__getattr__` definition contributes to its row.
struct GetattrHopNames
{
    std::vector<std::string> names;     // in ga= order, at most kForGetattrHopCap
    std::ptrdiff_t           more = 0;  // names not listed (cut by the count, already on the row, or unspellable)
};

namespace getattr_detail
{
// The bare final segment of a row's symbol name (`ConfigWrapper.__getattr__` -> `__getattr__`), and the owner before it.
inline std::pair<std::string_view, std::string_view> splitOwner( std::string_view sym ) noexcept
{
    const std::size_t dot = sym.rfind( '.' );
    return dot == std::string_view::npos ? std::pair{ std::string_view{}, sym }
                                         : std::pair{ sym.substr( 0, dot ), sym.substr( dot + 1 ) };
}

// Is this symbol its LANGUAGE's dynamic-attribute hook, DEFINED with a body? A language with no hook row answers no for every
// symbol it has, which is what keeps the card Python-only; a `__getattr__ = new_method_proxy(getattr)` is a variable, not a
// definition, and its empty body is what rules it out.
inline bool getattrDef( const Symbol& s ) noexcept
{
    const std::string_view hook = dynAttrHookOf( s.lang );
    return !hook.empty() && s.name == hook && ReceiverEvidence::callableKind( s.kind ) && s.endByte > s.sigEndByte;
}

// The one `__getattr__` definition a row names, or kNoNode when the row names none — or names a name that MORE THAN ONE such
// definition in that file would answer to (which one the row means is not provable, so the row gets no list). `line` is the row's
// own l= when it has one (0: none), which tells two definitions of one file apart.
inline NodeId rowGetattrDef( const IngestResult& ing, std::string_view rowPath, std::string_view owner, std::uint32_t line,
                             std::string_view rootArg )
{
    std::uint32_t file  = UINT32_MAX;   // the file the row's p= names, resolved ONCE (a per-symbol compare would build a path each)
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( lensRowPath( ing, f, rootArg ) == rowPath )
        {
            if( file != UINT32_MAX )
            {
                return kNoNode;   // two indexed files print the same p=: which one the row means is not provable
            }
            file = f;
        }
    }
    if( file == UINT32_MAX )
    {
        return kNoNode;
    }
    NodeId found = kNoNode;
    for( NodeId id = 0; id < ing.symbols.size(); ++id )
    {
        const Symbol& s = ing.symbols[id];
        if( s.fileId != file || !getattrDef( s ) || ( !owner.empty() && s.scope != owner ) || ( line != 0 && s.line != line ) )
        {
            continue;
        }
        if( found != kNoNode )
        {
            return kNoNode;   // two definitions of this name in one file would answer to the row: never a guess
        }
        found = id;
    }
    return found;
}
}   // namespace getattr_detail

// The names ONE `__getattr__` definition lists on its row (the header comment's two legs and its order). `rowShown` are the names
// the row already prints (its sym= list): one of those is not re-listed, and is counted in more=.
inline GetattrHopNames forGetattrHopNames( const IngestResult& ing, const Graph& g, NodeId id,
                                           const std::vector<std::string_view>& rowShown )
{
    EXPECTS( id < ing.symbols.size(), "a pointer row's __getattr__ is an indexed symbol" );
    const Symbol&   s = ing.symbols[id];
    GetattrHopNames out;
    // (A) the callee names the index RESOLVED from this definition, DISTINCT and in byte order before the cap, so the names kept
    // are a function of its own callees and not of which file defines each (target ids follow path order).
    std::vector<std::string_view> calls;
    for( std::uint32_t e = g.outOff[id]; e < g.outOff[id + 1]; ++e )
    {
        const NodeId t = g.outTargets[e];
        if( t < ing.symbols.size() && !ing.symbols[t].name.empty() && ing.symbols[t].name != kGetattrHookName )
        {
            calls.emplace_back( ing.symbols[t].name );
        }
    }
    sortutil::sortUnique( calls, sortutil::svLess );   // the byte order operator< defines; the DEFAULT comparator aborts the Linux sanitizer leg
    // (B) the names this file's index defines that the BODY mentions as a whole word, by declaration line then name. The body is
    // [sigEndByte, endByte) — the signature's own parameter names are not reads of a definition.
    std::string      bytes;
    std::string_view body;
    if( s.endByte <= s.sigEndByte || !readCloneSourceFile( ing, s.fileId, bytes ) || bytes.size() < s.endByte )
    {
        body = {};   // the file moved or could not be read: leg (B) contributes nothing, leg (A) still does
    }
    else
    {
        body = std::string_view{ bytes }.substr( s.sigEndByte, s.endByte - s.sigEndByte );
    }
    std::vector<std::pair<std::uint32_t, std::string_view>> reads;
    if( !body.empty() )
    {
        const auto take = [ & ]( const std::vector<Symbol>& from )
        {
            for( const Symbol& d : from )
            {
                if( d.fileId == s.fileId && !d.name.empty() && d.name != kGetattrHookName && d.name != s.name
                    && darkflags::containsWord( body, d.name ) )
                {
                    reads.emplace_back( d.line, std::string_view{ d.name } );
                }
            }
        };
        take( ing.symbols );
        take( ing.fields );
        // declaration line, then the name by the byte order operator< defines — svLess, never the DEFAULT comparator: a pair of
        // string_view compared through operator< aborts the Linux sanitizer leg (portablebuildcheck #6b)
        std::ranges::sort( reads, []( const auto& a, const auto& b )
        {
            return a.first != b.first ? a.first < b.first : sortutil::svLess( a.second, b.second );
        } );
    }
    // The two legs in order, each name once, never one the row already shows; everything past the cap or unspellable is counted.
    std::vector<std::string_view> seen;
    const auto                    offer = [ & ]( std::string_view name )
    {
        if( std::ranges::find( seen, name ) != seen.end() )
        {
            return;   // this name rode once (an overload, a declaration beside its definition, both legs)
        }
        seen.push_back( name );
        if( std::ranges::find( rowShown, name ) != rowShown.end() )
        {
            ++out.more;   // the row prints it already: not re-listed, and not silent either
            return;
        }
        if( std::ssize( out.names ) < kForGetattrHopCap && name.find( ',' ) == std::string_view::npos )
        {
            out.names.emplace_back( name );
            return;
        }
        ++out.more;   // cut by the count, or a name the list's comma would split: counted, never silent
    };
    for( const std::string_view n : calls )
    {
        offer( n );
    }
    for( const auto& [ _line, n ] : reads )
    {
        offer( n );
    }
    return out;
}

namespace getattr_detail
{
// One ROW read as this file needs it: the `__getattr__` definition it names (kNoNode: none it can mean) and the bare names it
// already prints. `nameAttr` is the attribute the row spells its symbols in — sym= on a `<t>` pointer (a comma list of one file's
// names), n= on a `<d>` signature row (one name, owner-qualified).
struct RowHook
{
    NodeId                        hook = kNoNode;
    std::vector<std::string_view> shownBare;   // views into `names`, which owns the bytes
    std::string                   names;
};
inline RowHook readRowHook( const rowlines::OpenTag& tag, std::string_view nameAttr, const IngestResult& ing, std::string_view rootArg )
{
    std::string_view pathAttr;
    std::string_view symAttr;
    std::string_view lineAttr;
    for( const rowlines::Attr& a : tag.attrs )
    {
        pathAttr = a.name == "p" ? a.value : pathAttr;
        symAttr  = a.name == nameAttr ? a.value : symAttr;
        lineAttr = a.name == "l" ? a.value : lineAttr;
    }
    RowHook out;
    if( pathAttr.empty() || symAttr.empty() )
    {
        return out;
    }
    std::uint32_t rowLine = 0;   // the row's own l=, which tells two definitions of one file apart; 0 when it has none
    if( !lineAttr.empty() )
    {
        const auto [ _ptr, ec ] = std::from_chars( lineAttr.data(), lineAttr.data() + lineAttr.size(), rowLine );
        rowLine = ec == std::errc{} ? rowLine : 0;   // not a number this reader can use: the name and the path decide alone
    }
    const std::string rowPath = rowlines::unescaped( pathAttr );
    out.names                 = rowlines::unescaped( symAttr );
    bool asked                = false;   // the first __getattr__ the row names is the one it can mean; a second is not guessed at
    for( std::string_view rest = out.names; !rest.empty(); )
    {
        const std::size_t      comma = rest.find( ',' );
        const auto [ ow, bare ]      = splitOwner( rest.substr( 0, comma ) );
        out.shownBare.push_back( bare );
        if( bare == kGetattrHookName && !asked )
        {
            asked    = true;
            out.hook = rowGetattrDef( ing, rowPath, ow, rowLine, rootArg );
        }
        rest = comma == std::string_view::npos ? std::string_view{} : rest.substr( comma + 1 );
    }
    return out;
}

// THE SPLICE over ONE rendered section, for ONE row kind: every row that names a Python `__getattr__` the header comment admits
// gains ` ga="…"[ ga_more="N"]`. Returns the bytes added (0: `section` untouched).
inline std::size_t spliceRows( std::string& section, std::string_view kOpen, std::string_view nameAttr, const IngestResult& ing,
                               const Graph& g, std::string_view rootArg, const MemberNamesServed& served )
{
    std::vector<std::pair<std::size_t, std::string>> inserts;   // (offset the attribute run goes at, the run)
    std::vector<char>                                esc;
    for( std::size_t at = section.find( kOpen ); at != std::string::npos; at = section.find( kOpen, at + kOpen.size() ) )
    {
        const std::optional<rowlines::OpenTag> tag = rowlines::readOpenTag( std::string_view{ section }.substr( at ) );
        if( !tag )
        {
            continue;   // not a row this reader can give back exactly: left as it stands
        }
        const RowHook row = readRowHook( *tag, nameAttr, ing, rootArg );
        if( row.hook == kNoNode || fold_detail::overlapsServed( ing, row.hook, served.bodies, /*orHolds=*/false ) )
        {
            continue;   // the row names no such definition, or the answer already carries its text
        }
        const GetattrHopNames hop = forGetattrHopNames( ing, g, row.hook, row.shownBare );
        if( hop.names.empty() )
        {
            continue;   // nothing to name (more= alone would claim names it cannot show)
        }
        std::string run = " ga=\"";
        for( std::size_t k = 0; k < hop.names.size(); ++k )
        {
            run += k == 0 ? "" : ",";
            run += escapeXml( hop.names[k], esc );
        }
        run += "\"";
        if( hop.more > 0 )
        {
            run += " ga_more=\"" + std::to_string( hop.more ) + "\"";
        }
        inserts.emplace_back( at + tag->size - ( tag->selfClosing ? 2 : 1 ), std::move( run ) );
    }
    std::size_t added = 0;
    for( auto it = inserts.rbegin(); it != inserts.rend(); ++it )   // back to front: earlier offsets stay valid
    {
        section.insert( it->first, it->second );
        added += it->second.size();
    }
    return added;
}
}   // namespace getattr_detail

// THE SPLICE: the rows of the answer's <sigs> — its ranked `<d>` rows and fordemoteall.h's demoted `<t>` pointers — and its <tail>
// pointer rows gain the hop. Returns the bytes added over both strings (0: neither touched, and the answer is the one it was
// without the hop).
inline std::size_t spliceGetattrHop( std::string& sigs, std::string& tail, const IngestResult& ing, const Graph& g,
                                     std::string_view rootArg, const MemberNamesServed& served )
{
    return getattr_detail::spliceRows( sigs, "<t ", "sym", ing, g, rootArg, served )
         + getattr_detail::spliceRows( sigs, "<d ", "n", ing, g, rootArg, served )
         + getattr_detail::spliceRows( tail, "<t ", "sym", ing, g, rootArg, served );
}

}   // namespace rw
