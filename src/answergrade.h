#pragma once
// answergrade.h — T5 ANSWER-GRADE, report-only: does a --for block hold the WHOLE set, or only a floor of it?
//
// WHY. The root's confidence= grades the RANKING, and on DEV it does not predict a Complete answer (45 % "high" vs 38 %
// Complete; 169 of 243 answers say "low", a who-calls answer with an exact caller set among them). "low" on a right answer
// tells an agent to keep searching. What an agent can act on is a grade of the SET a block prints: this block is every
// caller (or every definition) the indexed tree holds, or it is at least these and N sites are unproven.
//
// WHAT. One block attribute, on two blocks only (FABLE-NEXT-SET P0-3 RESULT.md §2, the design of record):
//   <callers … set="exact">                     the callers hop (forcallerhop.h): one function, every token of its name in the
//                                               indexed tree proven to be a definition, an import or a proven call of it
//   <callers … set="floor" why="K:N,…" unproven="S">  the same function, but some family failed: why= names each (fixed
//                                               vocabulary below), unproven= sums their counts (not the map's amb=)
//   <callers by="rank" … set="ranked">          not one function by the callers verb's own resolution, or the ranked seed
//   <reexports set=…> / <sigs set=…>            the definitions block: the re-export chain, or the name-exact route's <sigs> head
// and, when the question reads as where-defined (questionclass.h), the root carries class="where-defined" and, when a
// definitions block was graded, answer="defs" grade= (that block's set). No other block and no other byte changes: report-only.
// The word is "exact" (for the indexed tree), never "complete": a call built at run time with no token of the name, a framework
// outside the tree calling in, a `##` token paste — none leaves a trace the closure can read, and the legend says so.
//
// THE RULES (callers; the first failing family is the reason, every failing cheap family is listed):
//   C1 ranked  forCallerHopTargets on the verb's own resolution of of= is empty, or by="rank"
//              (the callers verb: when one of those functions is in a language with no C8 gap-table row, a floor why=lang instead)
//   C2 defs:K  a non-declaration definition of the leaf name anywhere in the tree is outside the target group
//   C3 zero / cut  total=0 (never exact: that would be a dead-code claim), or shown < total
//   C4 by-name:N  N first-hop rows (hidden ones too) reach the function by name only
//   C7 degraded  a target's file, or a file holding a counted token, parsed with errors
//   C8 lang    an implicit-call kind (constructors, operators, dunders, decorated defs, trait impls, Go interface-shaped
//              names …, gap table §3)
//   hook       a <selfhooks> block rides the answer (a base class reaches an override through self)
//   — only when every family above holds, the closure (they read the whole tree):
//   C5 declined:N value-use:N macro:N name-key:N type:N mention:N  the callers verb's own declined calls, value references,
//              macro see-through rows and name-keyed lookups, then every whole-word code token of the leaf that is not a
//              definition's signature, an import, a call from a proven caller, or (Go, Python) a call bound by an explicit
//              qualifier to a package outside the tree (fzf `uniseg.StringWidth(` beside the in-tree StringWidth)
//   C6 unindexed:N string-name:N  a hit in a non-doc file the graph did not index (or a config/data file), or a string literal
//              that is a bare identifier or dotted path ending in the leaf
//   unscanned:N  the name is in more than kClosureFileCap hit files: none is classified, its N hits are unproven as one kind
//   unread     (no count) a read the grade needed did not finish: a target definition's file, a hit file, or a scan that left a
//              file unread, stopped at its budget or capped its candidates (what went unread holds an unknown number of sites)
// Sites come from resolver state and the literal scan, never from the uses verb (its external-qualifier credit is a known bug).
//
// THE SWITCH. On by default. RIPWIRE_ANSWER_GRADE=0 turns it off; --answer-grade=on|off decides over the variable both ways
// (score harnesses strip RIPWIRE_*). Off, the answer is byte-identical to before.
#include "answergradeswitch.h" // answerGradeOn / kOn / kOff — the switch, shared with cli.h
#include "callhierarchy.h"   // callHierarchyRows / oneHopCallerRows — the callers verb's own rows and residues
#include "defattrib.h"       // defGroupsOf / defMarkOfEdge
#include "docparse.h"        // detail::readWholeFile
#include "filter.h"          // pathTierOf
#include "forliteral.h"      // lit_detail::lineAt — a line from its first byte
#include "forcallerhop.h"    // forCallerHopTargets — rule C1
#include "fortinyshape.h"    // S3 GRADE-REACH: tinyshape::detail::namedSymbols — the tiny page's named symbol
#include "graph.h"           // resolveAllByNameQualified / edgeIndex
#include "infra/namesplit.h" // isIdentChar
#include "infra/sortutil.h"  // equalRange / binarySearch — the house ordered search (searchcallcheck)
#include "infra/tablelookup.h" // inSet — kGapTableLangs membership
#include "nextverb.h"         // nextFlag — G: the zero-floor follow-up
#include "lookupstop.h"       // impactGapVetoed — --impact's unindexed scan runs only where no other gap vetoes the stop page
#include "lintrules.h"        // isUnindexedCodeExt / hyphenIdentPath / langOfPath — R2, which unindexed files the scan reads
#include "ingest.h"          // spanTiersOfFiles / spanTierAt / kDefaultMaxFileBytes
#include "mapinventory.h"    // isInventoryCodeSymbol
#include "model.h"
#include "questionclass.h"   // T4: questionIsWhereDefined
#include "search.h"          // grepCollect / grepCollectAux
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

#include <algorithm>
#include <array>
#include <charconv>
#include <system_error>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace rw::answergrade
{

// The closure reads at most this many hit files (each parsed for its comment/string spans): a name in more files than this
// has more mentions than any caller set the hop shows (16 rows), so none of its files is classified and its hits are counted
// unproven as one kind, unscanned (independent of which file ids would have fallen under the cap).
inline constexpr std::size_t kClosureFileCap = 64;   // hit files the closure classifies; past it the grade is set="floor" why="unscanned:N"

enum class SetGrade : unsigned char { Exact, Floor, Ranked };

// The window a callers block printed: shown= rows of total= (the --for hop's attributes; the verb's own page and count=).
struct CallerWindow
{
    std::size_t shown = 0;
    std::size_t total = 0;
};

struct Why
{
    std::string_view kind;
    std::size_t      n = 0;   // 0: a kind with no count (cut, zero, lang, hook)
};

struct Grade
{
    SetGrade         set = SetGrade::Ranked;
    std::vector<Why> why;

    void add( std::string_view kind, std::size_t n = 0 )
    {
        slot( kind ).n += n;
    }
    // two passes that can see the same sites (the callers verb's value rows, the literal scan): the larger count, so the total stays
    // a floor on DISTINCT sites, never a sum that counts one site twice (CodeRabbit #968)
    void atLeast( std::string_view kind, std::size_t n )
    {
        Why& w = slot( kind );
        w.n    = std::max( w.n, n );
    }

private:
    // the kind's entry, appended (count 0) the first time the kind is seen
    Why& slot( std::string_view kind )
    {
        for( Why& w : why )
        {
            if( w.kind == kind )
            {
                return w;
            }
        }
        return why.emplace_back( Why{ kind, 0 } );
    }
};

inline std::string_view setName( SetGrade s ) noexcept
{
    return s == SetGrade::Exact ? "exact" : s == SetGrade::Floor ? "floor" : "ranked";
}

// The why= vocabulary in its printed order: a kind's place never depends on which file or family found it first (CodeRabbit #866 —
// the closure meets kinds in file-id order). A kind not listed prints after these, in the order it was added.
inline constexpr std::array<std::string_view, 18> kWhyOrder{ "defs",     "zero",      "cut",      "by-name", "degraded", "lang",
                                                             "hook",     "declined",  "value-use", "name-key", "macro",   "type",
                                                             "mention",  "string-name", "unindexed", "unscanned", "chain", "unread" };

// A floor's why= value in kWhyOrder: `k:N,k` (a kind with a count carries it)
inline std::string whyValue( const Grade& gr )
{
    std::vector<Why> kinds = gr.why;   // each kind once already (Grade::add sums): only the order is fixed here
    std::ranges::stable_sort( kinds, {}, []( const Why& w ) { return std::ranges::find( kWhyOrder, w.kind ) - kWhyOrder.begin(); } );
    std::string why;
    for( const Why& w : kinds )
    {
        why += why.empty() ? "" : ",";
        why += w.kind;
        why += w.n > 0 ? ":" + std::to_string( w.n ) : std::string();
    }
    return why;
}
// whether the grade names `kind`
inline bool namesKind( const Grade& gr, std::string_view kind ) noexcept
{
    return std::ranges::any_of( gr.why, [ & ]( const Why& w ) { return w.kind == kind; } );
}

// ` set="exact"` | ` set="floor" why="k:N,k" unproven="S"` (unproven= only when some kind counts sites) | ` set="ranked"`
inline std::string gradeAttrs( const Grade& gr )
{
    std::string out = " set=\"" + std::string( setName( gr.set ) ) + "\"";
    if( gr.set != SetGrade::Floor || gr.why.empty() )
    {
        return out;
    }
    const std::size_t unproven = std::accumulate( gr.why.begin(), gr.why.end(), std::size_t( 0 ), []( std::size_t a, const Why& w ) { return a + w.n; } );
    out += " why=\"" + whyValue( gr ) + "\"";
    if( unproven > 0 )
    {
        out += " unproven=\"" + std::to_string( unproven ) + "\"";
    }
    return out;
}

// gradeAttrs's fields as JSON keys, for a JSON root (the MCP callers twin): ` set="floor" why="k:N"` becomes `,"set":"floor","why":"k:N"`,
// the same names and values from the one spelling above. Its values are a closed set of kind names and counts (no space, `=` or escape).
inline std::string gradeKeysJson( std::string_view attrs )
{
    std::string out;
    for( const char c : attrs )
    {
        out += c == ' ' ? std::string_view( ",\"" ) : c == '=' ? std::string_view( "\":" ) : std::string_view( &c, 1 );
    }
    return out;
}

// The legend: one clause for set=/why=/unproven=, one for the root's class=/answer=/grade=, each present-only. No "--" (they ride
// inside an XML comment). Never the word "complete". Each clause holds no inner "; ": the default page 1's core legend cuts the
// schema comment at a "; " boundary (forpages.h coreSchema), so a clause is kept whole or not at all — never half a definition.
inline constexpr std::string_view kSetLegend =
    "; set=exact: in the indexed tree this block is the whole set (one definition, every site of the name proven, calls built by name, "
    "made by a framework or from outside the tree not seen). set=floor why=K:N unproven=: at least these, N sites of kind K unproven, "
    "unproven= their sum. set=ranked or no set=: a ranked search";
inline constexpr std::string_view kCompactSetLegend =
    "; set=exact: the whole set in the indexed tree (one definition, every site of the name proven, by-name, framework and outside calls "
    "unseen). set=floor why=K:N unproven=: at least these, N sites of kind K unproven. set=ranked or none: a ranked search";
inline constexpr std::string_view kClassLegend =
    "; class=where-defined: the question reads as where is X defined (a cue rule over its words). answer=defs grade=: the definitions "
    "block and its set=";
inline constexpr std::string_view kCompactClassLegend = "; class=where-defined: a where-is-X-defined question (cue rule). answer=defs grade= that block's set=";
// S3 GRADE-REACH: class=who-calls (the cue and a bound callers hop) and its answer=/grade=, present-only like the where-defined clause
inline constexpr std::string_view kWhoCallsLegend =
    "; class=who-calls: the question reads as who calls X (a cue rule over its words) and the callers block bound one function. "
    "answer=callers grade=: that block and its set=";
inline constexpr std::string_view kCompactWhoCallsLegend = "; class=who-calls: a who-calls-X question (cue rule) whose callers block bound one function. answer=callers grade= that block's set=";
// The verbs' clauses (S3 GRADE-REACH), each a sentence of the verb's own legend: present only when its set= rides. A callers answer
// that is not one function carries no set= unless a language floor applies (set=floor why=lang, rankedLanguageFloor), and a defs answer
// that binds no definition carries none, so no "ranked" reading is defined here.
inline constexpr std::string_view kCallersSetLegend =
    "set=exact: the whole caller set in the indexed tree (one definition, every site of the name proven; by-name, framework and outside "
    "calls unseen). set=floor why=K:N unproven=: at least these, N sites of kind K unproven. ";
inline constexpr std::string_view kDefsSetLegend =
    "set=exact: every parsed definition the name binds is a row here. set=floor why=: at least these, cut (a window of defs=), defs:K (K "
    "same-named definitions untied, unproven_defs=). ";
inline constexpr std::string_view kGrepSetLegend =
    "set=exact: complete=1 restated, every occurrence in the indexed tree is a row here. set=floor why=: at least these; why= names what "
    "withheld complete=: regex (a regex scan), short (a file unread), cut (a window of the hits), tier:N (N comment or string hits held back, unproven=N). ";

namespace detail
{
using rw::qclass::detail::afterLeadingSpace;   // `^\s*` off — the one left trim, shared with the class rule


// the value of attribute `key` in the open tag `tag` (XML-unescaped), or nullopt
inline std::optional<std::string> tagAttr( std::string_view tag, std::string_view key )
{
    const std::string needle = " " + std::string( key ) + "=\"";
    const std::size_t at     = tag.find( needle );
    if( at == std::string_view::npos )
    {
        return std::nullopt;
    }
    const std::size_t from = at + needle.size();
    const std::size_t to   = tag.find( '"', from );
    if( to == std::string_view::npos )
    {
        return std::nullopt;
    }
    std::string out;
    const std::string_view raw = tag.substr( from, to - from );
    for( std::size_t i = 0; i < raw.size(); ++i )
    {
        if( raw[i] == '&' )
        {
            static constexpr std::pair<std::string_view, char> kEnt[] = { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' } };
            bool done = false;
            for( const auto& [ ent, ch ] : kEnt )
            {
                if( raw.substr( i ).starts_with( ent ) )
                {
                    out += ch;
                    i += ent.size() - 1;
                    done = true;
                    break;
                }
            }
            if( done )
            {
                continue;
            }
        }
        out += raw[i];
    }
    return out;
}
inline std::size_t tagNum( std::string_view tag, std::string_view key, std::size_t fallback )
{
    const std::optional<std::string> v = tagAttr( tag, key );
    if( !v || v->empty() || v->size() > 12 || !std::ranges::all_of( *v, []( char c ) { return strkern::isAsciiDigit( c ); } ) )
    {
        return fallback;
    }
    std::size_t n = 0;
    (void)std::from_chars( v->data(), v->data() + v->size(), n );   // ≤ 12 digits, all checked above: cannot fail or overflow
    return n;
}

// The last segment of a selector: `A::b`, `A.b`, `A#b`, `p->b` → b (the route's segment rule, plus C's arrow)
inline std::string_view leafOf( std::string_view sel ) noexcept
{
    return rw::namesplit::afterLast( rw::forroute::lastSegment( sel ), "->" );
}

// The tree-wide definition groups of a leaf name, any scope or kind (code symbols only: no doc heading, no JSON key)
struct LeafDefs
{
    std::vector<NodeId> matches;
    DefGroups           groups;
    std::size_t         bodied = 0;

    // how many bodied groups' bodies are NOT in `printed`: a bodied group counts as inside only when its bodied member (rep) itself
    // is, never through a printed prototype of it (CodeRabbit #866: a printed declaration does not print the body it declares)
    std::size_t bodiedOutside( std::span<const NodeId> printed ) const
    {
        std::size_t out = 0;
        for( std::size_t k = 0; k < groups.size(); ++k )
        {
            out += ( !groups.bodyless[k] && std::ranges::find( printed, groups.rep[k] ) == printed.end() ) ? 1 : 0;
        }
        return out;
    }
};
inline LeafDefs leafDefs( const IngestResult& ing, std::string_view leaf )
{
    LeafDefs out;
    if( leaf.empty() )
    {
        return out;
    }
    out.matches = resolveAllByNameQualified( ing, leaf );
    std::erase_if( out.matches, [ & ]( NodeId n ) { return !isInventoryCodeSymbol( ing.symbols[n] ); } );
    if( out.matches.empty() )
    {
        return out;
    }
    out.groups = defGroupsOf( ing, out.matches );
    for( std::size_t k = 0; k < out.groups.size(); ++k )
    {
        out.bodied += out.groups.bodyless[k] ? 0 : 1;
    }
    return out;
}
// The definitions a SELECTOR binds as the resolver binds it (CodeRabbit #984, TINY-NS-FULLGRADE): a qualified selector (`A::b`,
// `pkg.b`, `A#b`) its own qualified definitions — `nope::tinyAnswer` binds none when only real::tinyAnswer exists —, a bare one (or
// C's `p->b`) every definition of its leaf. Every grade of a named subject reads it, so no page grades the leaf for a qualified name.
inline LeafDefs selectorDefs( const IngestResult& ing, std::string_view sel )
{
    return leafDefs( ing, rw::forroute::lastSegment( sel ) == sel ? leafOf( sel ) : sel );
}

// The lines of text just above byte `at` (contiguous, nearest first), each trimmed of leading whitespace — decorators and attributes
inline std::vector<std::string_view> linesAbove( std::string_view text, std::size_t at, std::size_t most )
{
    std::vector<std::string_view> out;
    std::size_t lineStart = text.rfind( '\n', at == 0 ? 0 : at - 1 );
    lineStart             = lineStart == std::string_view::npos ? 0 : lineStart + 1;
    while( lineStart > 0 && out.size() < most )
    {
        const std::size_t prevEnd   = lineStart - 1;   // the '\n'
        const std::size_t prevStart0 = prevEnd == 0 ? std::string_view::npos : text.rfind( '\n', prevEnd - 1 );
        const std::size_t prevStart = prevStart0 == std::string_view::npos ? 0 : prevStart0 + 1;
        std::string_view  line      = text.substr( prevStart, prevEnd - prevStart );
        while( !line.empty() && ( line.front() == ' ' || line.front() == '\t' ) )
        {
            line.remove_prefix( 1 );
        }
        out.push_back( line );
        lineStart = prevStart;
    }
    return out;
}
// a decorator / attribute name: `@functools.wraps(f)` → functools.wraps; `#[inline(always)]` → inline
inline std::string_view headName( std::string_view s ) noexcept
{
    std::size_t e = 0;
    while( e < s.size() && ( rw::namesplit::isIdentChar( s[e] ) || s[e] == '.' || s[e] == ':' ) )
    {
        ++e;
    }
    return s.substr( 0, e );
}

// The decorators (Python, TS/JS: `@x`) written on a definition: the lines above it, and any inside its signature span
inline std::vector<std::string_view> decoratorsOf( std::string_view text, const Symbol& s )
{
    std::vector<std::string_view> out;
    for( const std::string_view line : linesAbove( text, s.sigStartByte, 8 ) )
    {
        if( !line.starts_with( '@' ) )
        {
            break;
        }
        out.push_back( headName( line.substr( 1 ) ) );
    }
    if( s.sigStartByte < s.sigEndByte && s.sigEndByte <= text.size() )
    {
        std::string_view sig = text.substr( s.sigStartByte, s.sigEndByte - s.sigStartByte );
        while( true )
        {
            sig = afterLeadingSpace( sig );
            if( !sig.starts_with( '@' ) )
            {
                break;
            }
            out.push_back( headName( sig.substr( 1 ) ) );
            const std::size_t nl = sig.find( '\n' );
            if( nl == std::string_view::npos )
            {
                break;
            }
            sig.remove_prefix( nl + 1 );
        }
    }
    return out;
}

// The class whose span holds `s` in its file (innermost), or kNoNode
inline NodeId enclosingClass( const IngestResult& ing, const Symbol& s )
{
    NodeId best = kNoNode;
    for( const Symbol& c : ing.symbols )
    {
        if( c.fileId != s.fileId || c.id == s.id || !( c.kind == SymKind::Class || c.kind == SymKind::Struct || c.kind == SymKind::Interface ) )
        {
            continue;
        }
        if( c.sigStartByte <= s.sigStartByte && s.sigStartByte < c.endByte
            && ( best == kNoNode || ing.symbols[best].sigStartByte <= c.sigStartByte ) )
        {
            best = c.id;
        }
    }
    return best;
}
// does class `cls` extend a base the index does not define? (an unresolved base can call an override implicitly)
inline bool hasUnresolvedBase( const IngestResult& ing, NodeId cls )
{
    if( cls == kNoNode )
    {
        return false;
    }
    for( const Reference& r : ing.references )
    {
        if( r.fromSymbol != cls || !( r.isInherit || r.role == RefRole::Extends ) )
        {
            continue;
        }
        const std::vector<NodeId> base = resolveAllByNameQualified( ing, r.calleeName.str() );
        const bool isType = std::ranges::any_of( base, [ & ]( NodeId b )
        {
            const SymKind k = ing.symbols[b].kind;
            return b != cls && ( k == SymKind::Class || k == SymKind::Struct || k == SymKind::Interface );
        } );
        if( !isType && r.calleeName.str() != "object" )
        {
            return true;
        }
    }
    return false;
}

// the line holding byte `at`, without its newline: forliteral's lineAt from that line's first byte
inline std::string_view lineAround( std::string_view text, std::size_t at ) noexcept
{
    const std::size_t prevNewline = at == 0 ? std::string_view::npos : text.rfind( '\n', at - 1 );
    const std::size_t start = prevNewline == std::string_view::npos ? 0 : prevNewline + 1;   // no newline before: the first line
    return rw::lit_detail::lineAt( text, start );
}

// C8 per language (the gap table, RESULT.md §2.1 C8 / §3): a caller set the closure cannot see.
// C / C++ / ObjC: main, a constructor, a member of a class with an unresolved base
inline bool implicitCFamily( const IngestResult& ing, const Symbol& s )
{
    const std::string_view scopeLeaf = leafOf( s.scope );
    if( s.name == "main" || ( !scopeLeaf.empty() && scopeLeaf == s.name ) )
    {
        return true;
    }
    return !s.scope.empty() && hasUnresolvedBase( ing, enclosingClass( ing, s ) );
}
// Python: a dunder, any decorator outside the quiet set (property, a framework hook, a registrar), a member of an unresolved base
inline bool implicitPython( const IngestResult& ing, const Symbol& s, std::string_view text )
{
    const std::string_view n = s.name;
    if( n.size() > 4 && n.starts_with( "__" ) && n.ends_with( "__" ) )
    {
        return true;
    }
    static constexpr std::string_view kQuiet[] = { "staticmethod", "classmethod", "functools.wraps", "wraps", "overload", "typing.overload",
                                                   "lru_cache", "functools.lru_cache", "cache", "functools.cache", "contextmanager",
                                                   "contextlib.contextmanager" };
    const std::vector<std::string_view> decorators = decoratorsOf( text, s );
    const bool loud = std::ranges::any_of( decorators, [ & ]( std::string_view d ) { return std::ranges::find( kQuiet, d ) == std::end( kQuiet ); } );
    return loud || hasUnresolvedBase( ing, enclosingClass( ing, s ) );
}
// a TS/JS `get x()` / `set x()` accessor: called by a property read (modifiers skipped)
inline bool tsAccessor( const Symbol& s, std::string_view text )
{
    if( s.sigStartByte >= s.sigEndByte || s.sigEndByte > text.size() )
    {
        return false;
    }
    std::string_view sig = afterLeadingSpace( text.substr( s.sigStartByte, s.sigEndByte - s.sigStartByte ) );
    for( const std::string_view mod : { "public ", "private ", "protected ", "static ", "async ", "override ", "readonly " } )
    {
        sig = sig.starts_with( mod ) ? afterLeadingSpace( sig.substr( mod.size() ) ) : sig;
    }
    return sig.starts_with( "get " ) || sig.starts_with( "set " );
}
// TS / JS: the constructor, a decorated member, an accessor, an object-literal method, a member of an unresolved base
inline bool implicitTs( const IngestResult& ing, const Symbol& s, std::string_view text )
{
    if( s.name == "constructor" || !decoratorsOf( text, s ).empty() || tsAccessor( s, text ) )
    {
        return true;
    }
    if( s.kind != SymKind::Method )
    {
        return false;
    }
    const NodeId cls = enclosingClass( ing, s );
    return cls == kNoNode || hasUnresolvedBase( ing, cls );
}
// the indent (spaces/tabs) a line starts with
inline std::size_t indentOf( std::string_view line ) noexcept
{
    return line.size() - rw::lintdetail::ltrim( line ).size();
}
// Rust: the fn sits inside `impl Trait for X` — the nearest impl header above it at a smaller indent (another outer item first: no)
inline bool rustInTraitImpl( std::string_view text, std::size_t sigStart )
{
    const std::size_t indent = indentOf( lineAround( text, sigStart ) );
    if( indent == 0 )
    {
        return false;
    }
    const std::size_t lineStart0 = sigStart == 0 ? std::string_view::npos : text.rfind( '\n', sigStart - 1 );
    for( std::size_t cur = lineStart0 == std::string_view::npos ? 0 : lineStart0 + 1; cur > 0; )
    {
        const std::string_view line = lineAround( text, cur - 1 );
        cur                         = std::size_t( line.data() - text.data() );
        const std::size_t      ind  = indentOf( line );
        const std::string_view body = line.substr( ind );
        if( ind >= indent )
        {
            continue;
        }
        if( body.starts_with( "impl" ) || body.starts_with( "unsafe impl" ) )
        {
            return body.substr( 0, body.find( '{' ) ).find( " for " ) != std::string_view::npos;
        }
        const bool item = body.find_first_not_of( "}) \t\r" ) != std::string_view::npos && !body.starts_with( "//" ) && !body.starts_with( "#[" )
                       && !body.starts_with( "where" );
        if( item )
        {
            return false;   // another item at the outer indent: not inside an impl
        }
    }
    return false;
}
// Rust: an attribute outside the quiet set (#[test], a proc-macro attribute), or a fn of an `impl Trait for`
inline bool implicitRust( const Symbol& s, std::string_view text )
{
    static constexpr std::string_view kQuietAttr[] = { "inline", "must_use", "allow", "cfg", "doc", "deprecated", "track_caller", "cold" };
    for( const std::string_view line : linesAbove( text, s.sigStartByte, 8 ) )
    {
        if( !line.starts_with( "#[" ) )
        {
            break;
        }
        if( std::ranges::find( kQuietAttr, headName( line.substr( 2 ) ) ) == std::end( kQuietAttr ) )
        {
            return true;
        }
    }
    return rustInTraitImpl( text, s.sigStartByte );
}
// Go: init, main, the test-runner prefixes, and methods named like the std interface set
inline bool implicitGo( const Symbol& s )
{
    const std::string_view n = s.name;
    for( const std::string_view runner : { "Test", "Benchmark", "Example", "Fuzz" } )
    {
        if( n.starts_with( runner ) )
        {
            return true;
        }
    }
    if( n == "init" || n == "main" )
    {
        return true;
    }
    static constexpr std::string_view kIface[] = { "String", "Error", "Read", "Write", "Close", "ServeHTTP", "Len", "Less", "Swap", "Scan",
                                                   "Value", "Format", "Unwrap", "Is", "As" };
    const bool method = s.kind == SymKind::Method || !s.scope.empty();
    return method && ( std::ranges::find( kIface, n ) != std::end( kIface ) || n.starts_with( "Marshal" ) || n.starts_with( "Unmarshal" ) );
}
// The languages the C8 gap table has a row for (implicitCallKind's switch below). In every other language an implicit or uncaptured
// call kind goes unseen, so no caller set there is exact, and the callers verb says so even where C1 leaves it ungraded (rankedLanguageFloor).
inline constexpr std::array<Lang, 8> kGapTableLangs{ Lang::Cpp, Lang::C, Lang::ObjC, Lang::Python, Lang::TypeScript, Lang::JavaScript, Lang::Rust, Lang::Go };

// C8: an implicit-call kind. Operators and destructors in any language; a language the gap table has no row for is never exact.
inline bool implicitCallKind( const IngestResult& ing, const Symbol& s, std::string_view text )
{
    const std::string_view n = s.name;
    if( n.empty() || n.starts_with( "operator" ) || n.starts_with( '~' ) )
    {
        return true;
    }
    if( !inSet( kGapTableLangs, s.lang ) )
    {
        return true;
    }
    switch( s.lang )
    {
        case Lang::Cpp:
        case Lang::C:
        case Lang::ObjC:
            return implicitCFamily( ing, s );
        case Lang::Python:
            return implicitPython( ing, s, text );
        case Lang::TypeScript:
        case Lang::JavaScript:
            return implicitTs( ing, s, text );
        case Lang::Rust:
            return implicitRust( s, text );
        case Lang::Go:
            return implicitGo( s );
        default:
            return true;
    }
}

// the qualifier `q` (a view into `text`) is a bare name, not a member or path segment: `obj.pkg` / `a->pkg` / `a::pkg` is not the
// module an `import … as pkg` bound (CodeRabbit #968), so such a receiver earns no import credit
inline bool bareReceiver( std::string_view text, std::string_view q ) noexcept
{
    const std::size_t b = std::size_t( q.data() - text.data() );
    return !( b >= 1 && text[b - 1] == '.' ) && !( b >= 2 && text[b - 1] == ':' && text[b - 2] == ':' ) && !( b >= 2 && text[b - 1] == '>' && text[b - 2] == '-' );
}
// the identifier written right before `.leaf` / `::leaf` at byte `at` (empty when the token is not qualified)
inline std::string_view qualifierBefore( std::string_view text, std::size_t at ) noexcept
{
    std::size_t e = at;
    if( e >= 1 && text[e - 1] == '.' )
    {
        e -= 1;
    }
    else if( e >= 2 && text[e - 1] == ':' && text[e - 2] == ':' )
    {
        e -= 2;
    }
    else
    {
        return {};
    }
    std::size_t b = e;
    while( b > 0 && rw::namesplit::isIdentChar( text[b - 1] ) )
    {
        --b;
    }
    return text.substr( b, e - b );
}

// does an indexed path name `seg` as a directory or a file stem? (an in-tree module or package of that name)
inline bool treeNames( const IngestResult& ing, std::string_view seg )
{
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string_view p = rootRelPath( ing, f );
        for( std::size_t b = 0; b <= p.size(); )
        {
            std::size_t e = p.find( '/', b );
            e             = e == std::string_view::npos ? p.size() : e;
            std::string_view part = p.substr( b, e - b );
            if( e == p.size() )
            {
                part = part.substr( 0, part.find( '.' ) );
            }
            if( part == seg )
            {
                return true;
            }
            b = e + 1;
        }
    }
    return false;
}

// `kw` followed by a blank, a '(' or a quote (`import"x"` is legal Go)
inline bool goKeywordLead( std::string_view line, std::string_view kw ) noexcept
{
    return line.starts_with( kw ) && line.size() > kw.size()
        && ( line[kw.size()] == ' ' || line[kw.size()] == '\t' || line[kw.size()] == '(' || line[kw.size()] == '"' );
}
// One import spec `[alias] "path"` (a trailing comment ignored): nullopt when it does not bind q, else whether its path is outside
// the module go.mod declares.
inline std::optional<bool> goImportSpecExternal( std::string_view spec, std::string_view q, std::string_view goModule )
{
    const std::size_t open  = spec.find( '"' );
    const std::size_t close = open == std::string_view::npos ? std::string_view::npos : spec.find( '"', open + 1 );
    if( close == std::string_view::npos )
    {
        return std::nullopt;
    }
    std::string_view alias = spec.substr( 0, open );
    while( !alias.empty() && ( alias.back() == ' ' || alias.back() == '\t' ) )
    {
        alias.remove_suffix( 1 );
    }
    const std::string_view path = spec.substr( open + 1, close - open - 1 );
    const std::string_view last = rw::namesplit::afterLast( path, "/" );
    if( path.empty() || path.find_first_of( " \t" ) != std::string_view::npos || ( alias.empty() ? last != q : alias != q ) )
    {
        return std::nullopt;
    }
    return !( path == goModule || ( path.starts_with( goModule ) && path.substr( goModule.size() ).starts_with( '/' ) ) );
}
// One source line of a Go file with its comments blanked into `buf` (every byte of a `/* … */` or `// …` comment becomes a blank;
// a quoted string or rune is kept whole): `inComment` carries an open block comment to the next line. A comment declares no
// import, so text inside one is never read as an import spec (CodeRabbit #866).
inline std::string_view goCodeOfLine( std::string_view raw, bool& inComment, std::string& buf )
{
    buf.assign( raw );
    char quote = 0;
    for( std::size_t i = 0; i < buf.size(); ++i )
    {
        const bool pairNext = i + 1 < buf.size();
        if( inComment )
        {
            inComment = !( buf[i] == '*' && pairNext && buf[i + 1] == '/' );
            buf[i]    = ' ';
            if( !inComment )
            {
                buf[++i] = ' ';
            }
        }
        else if( quote != 0 )
        {
            if( buf[i] == '\\' && quote != '`' )
            {
                ++i;   // the escaped byte never closes the literal
            }
            else if( buf[i] == quote )
            {
                quote = 0;
            }
        }
        else if( buf[i] == '"' || buf[i] == '`' || buf[i] == '\'' )
        {
            quote = buf[i];
        }
        else if( buf[i] == '/' && pairNext && buf[i + 1] == '/' )
        {
            std::fill( buf.begin() + std::ptrdiff_t( i ), buf.end(), ' ' );
            break;
        }
        else if( buf[i] == '/' && pairNext && buf[i + 1] == '*' )
        {
            buf[i]    = ' ';
            buf[++i]  = ' ';
            inComment = true;
        }
    }
    return buf;
}

// One source line of a Go file, two views: as written (a top-level declaration starts in its first column) and as code (its comments
// blanked by goCodeOfLine, so a comment's text is never read as a declaration).
struct GoLine
{
    std::string_view raw;
    std::string_view code;
};
// What one source line of a Go file is to its import declarations: a spec to read (`spec` set), nothing, or past them.
enum class GoImportLine : unsigned char { Spec, Other, Past };
inline GoImportLine goImportLine( const GoLine& src, bool& inGroup, std::string_view& spec ) noexcept
{
    const bool             topLevel = !src.raw.empty() && src.raw.front() != ' ' && src.raw.front() != '\t';
    const std::string_view line     = afterLeadingSpace( src.code );
    if( inGroup )
    {
        inGroup = !line.starts_with( ')' );
        spec    = line;
        return inGroup ? GoImportLine::Spec : GoImportLine::Other;
    }
    if( topLevel && ( goKeywordLead( line, "func" ) || goKeywordLead( line, "type" ) || goKeywordLead( line, "var" ) || goKeywordLead( line, "const" ) ) )
    {
        return GoImportLine::Past;   // the import declarations are behind
    }
    if( !goKeywordLead( line, "import" ) )
    {
        return GoImportLine::Other;
    }
    spec    = afterLeadingSpace( line.substr( 6 ) );
    inGroup = spec.starts_with( '(' );
    spec    = inGroup ? afterLeadingSpace( spec.substr( 1 ) ) : spec;
    return GoImportLine::Spec;
}
// Go: q names an import of this file whose path is outside go.mod's module. Only the file's import declarations count —
// `import "a/b/q"`, `import q "a/b/c"`, or a spec line of an `import ( … )` group — read up to the first top-level declaration
// that may not precede them (func, type, var, const): a quoted line inside a raw string or a later literal is no import, nor is a
// line inside a comment (CodeRabbit #866), so a call on a local receiver named like it stays unproven.
inline bool goImportIsExternal( std::string_view fileText, std::string_view q, std::string_view goModule )
{
    bool        inGroup   = false;
    bool        inComment = false;   // a `/* … */` comment open across lines: its text is no import
    std::string code;
    for( std::size_t at = 0; at < fileText.size(); )
    {
        const std::size_t      e    = std::min( fileText.find( '\n', at ), fileText.size() );
        const std::string_view raw  = fileText.substr( at, e - at );
        std::string_view       spec;
        const GoImportLine     kind = goImportLine( GoLine{ raw, goCodeOfLine( raw, inComment, code ) }, inGroup, spec );
        at                          = e + 1;
        if( kind == GoImportLine::Past )
        {
            break;
        }
        if( const std::optional<bool> ext = kind == GoImportLine::Spec ? goImportSpecExternal( spec, q, goModule ) : std::nullopt )
        {
            return *ext;
        }
    }
    return false;
}

// (iv): a call of the leaf written `Q.leaf(` is bound OUTSIDE the tree when Q is an import of a module the tree does not hold.
// Python: a file-scope import binding of Q whose module's first segment no indexed path names. Go: an import path ending in /Q
// (or aliased Q) that is not under the module go.mod declares. Every other language: not proven here (the site counts).
struct ExternalQualifier
{
    const IngestResult& ing;
    std::string         goModule;   // the root go.mod's module path, "" when none was read

    bool proven( std::uint32_t fileId, std::string_view fileText, std::string_view q ) const
    {
        if( q.empty() )
        {
            return false;
        }
        switch( langOfPath( rootRelPath( ing, fileId ) ) )
        {
            case Lang::Python:
                return pythonImportIsExternal( fileId, q );
            case Lang::Go:
                return !goModule.empty() && goImportIsExternal( fileText, q, goModule );
            default:
                return false;
        }
    }
    // a function around byte `at` binds `q` itself (a parameter, an assignment, a loop variable): there `q` is that local, not the file's
    // import of the name, so the import earns the call no credit (`def f(q): q.run()` beside `import ext as q`; CodeRabbit #954)
    bool shadowedAt( std::uint32_t fileId, std::size_t at, std::string_view q ) const
    {
        return std::ranges::any_of( ing.bindings, [ & ]( const Binding& b )
        {
            if( b.fileId != fileId || b.fromSymbol == kNoNode || b.kind == LocalBindKind::Import || b.var != q )
            {
                return false;
            }
            const Symbol& scope = ing.symbols[b.fromSymbol];
            return scope.sigStartByte <= at && at < scope.endByte;
        } );
    }
    bool pythonImportIsExternal( std::uint32_t fileId, std::string_view q ) const
    {
        for( const Binding& b : ing.bindings )
        {
            if( b.fileId != fileId || b.kind != LocalBindKind::Import || b.fromSymbol != kNoNode || b.var != q )
            {
                continue;
            }
            const std::string_view mod = b.typeName.str();
            if( mod.empty() || mod.starts_with( '.' ) )
            {
                return false;
            }
            return !treeNames( ing, mod.substr( 0, mod.find( '.' ) ) );
        }
        return false;
    }
    static Lang langOfPath( std::string_view p ) noexcept
    {
        if( p.ends_with( ".py" ) || p.ends_with( ".pyi" ) )
        {
            return Lang::Python;
        }
        return p.ends_with( ".go" ) ? Lang::Go : Lang::Unknown;
    }
};

inline std::string readGoModule( std::string_view rootDir )
{
    if( rootDir.empty() )
    {
        return {};
    }
    const std::optional<std::string> mod = docparse::detail::readWholeFile( std::string( rootDir ) + "/go.mod" );
    if( !mod )
    {
        return {};
    }
    for( std::size_t at = 0; at < mod->size(); )
    {
        std::size_t e = mod->find( '\n', at );
        e             = e == std::string::npos ? mod->size() : e;
        std::string_view line = afterLeadingSpace( std::string_view( *mod ).substr( at, e - at ) );
        if( line.starts_with( "module " ) )
        {
            line                = afterLeadingSpace( line.substr( 7 ) );
            const std::size_t w = line.find_first_of( " \t\r" );   // the path ends at the first blank (a trailing comment, a CR)
            return std::string( line.substr( 0, w == std::string_view::npos ? line.size() : w ) );
        }
        at = e + 1;
    }
    return {};
}

// a string literal around byte `at` (same line) that is a bare identifier or a dotted path ending in the leaf at [at, at+len)
inline bool stringNamesLeaf( std::string_view text, std::size_t at, std::size_t len ) noexcept
{
    const std::size_t end = at + len;
    if( end >= text.size() )
    {
        return false;
    }
    const char close = text[end];
    if( close != '"' && close != '\'' && close != '`' )
    {
        return false;
    }
    std::size_t b = at;
    while( b > 0 )
    {
        const char c = text[b - 1];
        if( c == close )
        {
            return true;
        }
        if( !( rw::namesplit::isIdentChar( c ) || c == '.' || c == ':' || c == '/' ) )
        {
            return false;
        }
        --b;
    }
    return false;
}

// a C/C++ preprocessor directive line holds `at` (a #define body names it: the call is built by the macro)
inline bool inDirective( std::string_view text, std::size_t at ) noexcept
{
    std::size_t ls = text.rfind( '\n', at == 0 ? 0 : at - 1 );
    // follow backslash continuations up to the directive's first line
    while( true )
    {
        const std::size_t start = ls == std::string_view::npos ? 0 : ls + 1;
        if( afterLeadingSpace( text.substr( start, at - start ) ).starts_with( '#' ) )
        {
            return true;
        }
        if( start < 2 || text[start - 2] != '\\' )
        {
            return false;
        }
        ls = text.rfind( '\n', start - 2 );
        at = start;
    }
}


// (ii) an import / export statement holds the token at `at`: its own line, or the line opening the `(`/`{` list it sits in, starts
// with an import keyword. Returns 0 (not an import), 1 (an import or export binding of the name), 2 (renamed: `name as other` —
// calls go through the second name, which this scan does not follow)
enum class ImportToken : std::uint8_t { No, Binding, Renamed };
inline bool importKeywordLine( std::string_view line ) noexcept
{
    line = afterLeadingSpace( line );
    for( const std::string_view k : { "import ", "from ", "use ", "pub use ", "pub(crate) use ", "export {", "export *", "export type {" } )
    {
        if( line.starts_with( k ) )
        {
            return true;
        }
    }
    return false;
}
inline ImportToken importTokenAt( std::string_view text, std::size_t at, std::size_t len ) noexcept
{
    // the keyword's own statement only: a token after a `;` on that line (`import os; obj.f()`) is another statement (CodeRabbit #968)
    const std::string_view line   = lineAround( text, at );
    const std::size_t      column = at - std::size_t( line.data() - text.data() );
    bool binding = importKeywordLine( line ) && line.substr( 0, column ).find( ';' ) == std::string_view::npos;
    if( !binding )
    {
        // the unmatched `(` / `{` before the token, within a short window: a multi-line import list
        int         depth = 0;
        std::size_t most  = std::min<std::size_t>( at, 4096 );
        for( std::size_t k = 1; k <= most; ++k )
        {
            const char c = text[at - k];
            if( c == ')' || c == '}' )
            {
                ++depth;
            }
            else if( c == '(' || c == '{' )
            {
                if( depth == 0 )
                {
                    binding = importKeywordLine( lineAround( text, at - k ) );
                    break;
                }
                --depth;
            }
            else if( c == ';' )
            {
                break;
            }
        }
    }
    if( !binding )
    {
        return ImportToken::No;
    }
    std::size_t k = at + len;
    while( k < text.size() && ( text[k] == ' ' || text[k] == '\t' ) )
    {
        ++k;
    }
    if( k > at + len && text.substr( k ).starts_with( "as" ) && k + 2 < text.size() && ( text[k + 2] == ' ' || text[k + 2] == '\t' ) )
    {
        return ImportToken::Renamed;
    }
    return ImportToken::Binding;
}

// The DISCLOSE sink of every read the grade could not finish: a definition's file, a hit file, or a scan that stopped short. Set,
// the grade carries why=unread (count-less: what went unread holds an unknown number of sites) and is never exact.
struct UnreadSink
{
    enum class DisclosureWhy : std::uint8_t
    {
        DefinitionFile,   // a bodied target definition's file could not be read back: its shape (a decorator) is unknown, not clean
        LiteralScan,      // the indexed literal scan left a file unread, stopped at its hit budget, or a worker degraded
        AuxScan,          // the unindexed-file scan degraded, capped its candidates, or left a file unread
        HitFile,          // a file the literal scan found the name in could not be read back for its spans, or changed since the scan
        NameBuildScan,    // a `##` paste or a template-fragment scan stopped short or could not read a hit file back
    };
    bool unread = false;
    void disclose( DisclosureWhy ) noexcept { unread = true; }
};

// the languages whose preprocessor can build a name by `##` token pasting (a case list, not a predicate chain)
constexpr bool pastesNames( Lang lang ) noexcept
{
    switch( lang )
    {
        case Lang::C:
        case Lang::Cpp:
        case Lang::ObjC:
            return true;
        default:
            return false;
    }
}

// What a name-building scan found: the sites that can build the leaf, and whether the scan read everything it needed (a scan that
// stopped short, or a hit file that cannot be read back, is disclosed: why=unread, never a site count — what it holds is not seen,
// and no later scan can find it, since a built name leaves no token of itself). CodeRabbit #866.
struct BuiltSites
{
    std::size_t n = 0;
    UnreadSink  unread;
};
// one literal scan of a name-building scan, its stop disclosed to `unread`
inline GrepCollection nameBuildScan( const IngestResult& ing, const std::string& pat, UnreadSink& unread )
{
    GrepCollection found = grepCollect( ing, pat );
    if( !found.cleanScan() )
    {
        DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building scan did not read every indexed file (why=unread)" );
    }
    return found;
}
// a hit file of a name-building scan, read back; nullopt for a doc file when `skipDocs` (skipped on purpose) or one that cannot be
// read (disclosed)
inline std::optional<std::string> nameBuildHitText( const IngestResult& ing, std::uint32_t fileId, bool skipDocs, UnreadSink& unread )
{
    if( skipDocs && pathTierOf( rootRelPath( ing, fileId ) ) == PathTier::Doc )
    {
        return std::nullopt;
    }
    std::optional<std::string> text = docparse::detail::readWholeFile( diskPath( ing, fileId ) );
    if( !text )
    {
        DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building hit file could not be read back (why=unread)" );
    }
    return text;
}

// a name-building scan's hit, read back: the needle still at the offset the scan saw it at, else the file changed since the scan and
// the hit is disclosed (why=unread), never classified on other bytes (CodeRabbit #954)
inline bool nameBuildHitStill( std::string_view text, std::size_t at, std::string_view needle, UnreadSink& unread )
{
    if( at <= text.size() && text.substr( at ).starts_with( needle ) )
    {
        return true;
    }
    DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building hit file changed after the scan (why=unread)" );
    return false;
}

// One name-building scan for `pat`: each hit read back (a doc file skipped when `skipDocs`), checked still in place, and counted when
// `siteAt( text, hitByte )` says it builds the leaf; every stop and every changed or unreadable hit file is disclosed to the result.
template <class SiteAt>
BuiltSites nameBuildSites( const IngestResult& ing, std::string_view pat, bool skipDocs, SiteAt&& siteAt )
{
    BuiltSites                 out;
    const GrepCollection       found    = nameBuildScan( ing, std::string( pat ), out.unread );
    std::uint32_t              lastFile = UINT32_MAX;
    std::optional<std::string> text;
    for( const GrepRawHit& h : found.raw )
    {
        if( h.fileId != lastFile )
        {
            lastFile = h.fileId;
            text     = nameBuildHitText( ing, h.fileId, skipDocs, out.unread );
        }
        if( text && nameBuildHitStill( *text, h.byteOffset, pat, out.unread ) )
        {
            out.n += siteAt( std::string_view( *text ), std::size_t( h.byteOffset ) ) ? 1 : 0;
        }
    }
    return out;
}

// the `##` at byte `at` of `t` pastes a literal fragment (>= 3 bytes, next to it) that is a prefix or suffix of the leaf. The walks stop
// at a newline (neither a blank nor a word byte), so they stay on the paste's own line.
inline bool pasteBuildsAt( std::string_view t, std::size_t at, std::string_view leaf ) noexcept
{
    constexpr std::size_t kMinFragment = 3;
    std::size_t           b            = at;
    while( b > 0 && t[b - 1] == ' ' )
    {
        --b;
    }
    std::size_t bs = b;
    while( bs > 0 && rw::namesplit::isIdentChar( t[bs - 1] ) )
    {
        --bs;
    }
    std::size_t e = at + 2;
    while( e < t.size() && t[e] == ' ' )
    {
        ++e;
    }
    std::size_t ee = e;
    while( ee < t.size() && rw::namesplit::isIdentChar( t[ee] ) )
    {
        ++ee;
    }
    const std::string_view before = t.substr( bs, b - bs );
    const std::string_view after  = t.substr( e, ee - e );
    return ( before.size() >= kMinFragment && before.size() < leaf.size() && leaf.starts_with( before ) )
        || ( after.size() >= kMinFragment && after.size() < leaf.size() && leaf.ends_with( after ) );
}

// C/C++: `##` token pastes whose literal fragment (>= 3 bytes, next to the paste) is a prefix or suffix of the leaf — a macro that can
// build the name (`do_##n` and `do_paste`). The paste leaves no token of the name, so the literal scan never sees the call. The scan
// yields one hit per `##`, and each hit judges its own paste: a line of two pastes is two sites at most, never one counted twice.
inline BuiltSites pasteBuildsLeaf( const IngestResult& ing, std::string_view leaf )
{
    return nameBuildSites( ing, "##", /*skipDocs=*/false, [ & ]( std::string_view t, std::size_t at ) { return pasteBuildsAt( t, at, leaf ); } );
}


inline bool isQuoteByte( char c ) noexcept
{
    return c == '"' || c == '\'' || c == '`';
}
// the leaf's head segment `seg` at `at` opens a template: `"seg" + …`, `f"seg{…`, `` `seg${… ``
inline bool headTemplateAt( std::string_view t, std::size_t at, std::size_t len ) noexcept
{
    if( at == 0 || !isQuoteByte( t[at - 1] ) )
    {
        return false;
    }
    const char  q = t[at - 1];
    std::size_t e = at + len;
    if( e < t.size() && t[e] == '{' && q != '`' )
    {
        return true;   // f"seg{x}" (the f prefix is not checked: a "seg{" literal is a format either way)
    }
    if( e + 1 < t.size() && t[e] == '$' && t[e + 1] == '{' && q == '`' )
    {
        return true;
    }
    if( e >= t.size() || t[e] != q )
    {
        return false;
    }
    e = t.find_first_not_of( " \t", e + 1 );
    return e != std::string_view::npos && t[e] == '+';
}
// the leaf's tail segment `seg` at `at` closes a template: `… + "seg"`, `{x}seg"`, `${x}seg``
inline bool tailTemplateAt( std::string_view t, std::size_t at, std::size_t len ) noexcept
{
    const std::size_t e = at + len;
    if( e >= t.size() || !isQuoteByte( t[e] ) || at == 0 )
    {
        return false;
    }
    if( t[at - 1] == '}' )
    {
        return true;
    }
    if( t[at - 1] != t[e] || at < 2 )
    {
        return false;
    }
    const std::size_t b = t.find_last_not_of( " \t", at - 2 );
    return b != std::string_view::npos && t[b] == '+';
}
// the leaf's word-boundary cuts (`do_|thing`, `on|Click|Ts`), both sides at least `minSide` bytes
inline std::vector<std::size_t> segmentCuts( std::string_view leaf, std::size_t minSide )
{
    auto isUpper = []( char c ) { return strkern::isAsciiUpper( c ); };
    auto isLower = []( char c ) { return strkern::isAsciiLower( c ) || strkern::isAsciiDigit( c ); };
    std::vector<std::size_t> cuts;
    for( std::size_t k = minSide; k + minSide <= leaf.size(); ++k )
    {
        if( leaf[k - 1] == '_' || leaf[k] == '_' || ( isLower( leaf[k - 1] ) && isUpper( leaf[k] ) ) )
        {
            cuts.push_back( k );
        }
    }
    return cuts;
}
// how many non-doc hits of `seg` build a template, as its head or its tail (one literal scan)
inline BuiltSites templateSites( const IngestResult& ing, std::string_view seg, bool head )
{
    return nameBuildSites( ing, seg, /*skipDocs=*/true, [ & ]( std::string_view t, std::size_t at )
    {
        return head ? headTemplateAt( t, at, seg.size() ) : tailTemplateAt( t, at, seg.size() );
    } );
}
// Python / TS / JS (and any language): a string template that can build the leaf at run time — a quoted name segment joined by `+`
// (`"do_" + cmd`, `x + "_handler"`), or the literal head of an f-string / template literal (`f"do_{x}"`, `` `on${e}` ``). The
// segments are the leaf's own word boundaries, at least 2 bytes. One literal scan per segment.
inline BuiltSites templateBuildsLeaf( const IngestResult& ing, std::string_view leaf )
{
    constexpr std::size_t kMinSegment = 2;
    BuiltSites            out;
    for( const std::size_t k : segmentCuts( leaf, kMinSegment ) )
    {
        for( const BuiltSites& side : { templateSites( ing, leaf.substr( 0, k ), true ), templateSites( ing, leaf.substr( k ), false ) } )
        {
            out.n += side.n;
            out.unread.unread = out.unread.unread || side.unread.unread;   // already DISCLOSEd where the scan stopped
        }
    }
    return out;
}

}   // namespace detail

namespace detail
{

// does some first-hop edge from `from` into the targets bind by more than the name? (FirstHopProof's reading)
inline bool provenEdgeInto( const Graph& g, NodeId from, std::span<const NodeId> targets )
{
    return from != kNoNode && std::ranges::any_of( targets, [ & ]( NodeId t )
    {
        const std::size_t e = edgeIndex( g, from, t );
        return e != SIZE_MAX && defMarkOfEdge( g, e ) != DefMark::Name;
    } );
}

// C4: the first-hop rows (hidden ones too) that reach the function by name only
inline std::size_t byNameFirstHop( const Graph& g, std::span<const NodeId> first, std::span<const NodeId> targets )
{
    return std::size_t( std::ranges::count_if( first, [ & ]( NodeId r ) { return !provenEdgeInto( g, r, targets ); } ) );
}

// C7 and C8 over the definitions: a target's file parsed with errors / a bodied definition of an implicit-call kind
struct DefinitionFacts
{
    bool       degraded = false;
    bool       implicit = false;
    UnreadSink unread;
};
inline DefinitionFacts definitionFacts( const IngestResult& ing, std::span<const NodeId> targets )
{
    DefinitionFacts out;
    for( const NodeId t : targets )
    {
        const Symbol& s = ing.symbols[t];
        out.degraded    = out.degraded || fileParseDegraded( ing, s.fileId );
        if( !out.implicit && s.sigEndByte > s.sigStartByte )   // the bodied definition(s): their shape decides the kind
        {
            const std::optional<std::string> text = docparse::detail::readWholeFile( diskPath( ing, s.fileId ) );
            if( !text )
            {
                DISCLOSE( out.unread, UnreadSink::DisclosureWhy::DefinitionFile, "answergrade: a target definition's file could not be read back (why=unread)" );
                continue;
            }
            out.implicit = implicitCallKind( ing, s, *text );
        }
    }
    return out;
}

// C3 from the served window: a zero is never exact (that would be a dead-code claim), a window short of its total is cut.
inline void windowFamilies( Grade& gr, CallerWindow window )
{
    const auto [ shown, total ] = window;
    if( total == 0 )
    {
        gr.add( "zero" );
    }
    else if( shown < total )
    {
        gr.add( "cut" );
    }
}

// The families that read no source beyond the definitions (C2 C3 C4 C7 C8 hook). The closure runs only when all of them hold.
inline void cheapFamilies( Grade& gr, const IngestResult& ing, const Graph& g, CallerWindow window, std::span<const NodeId> targets,
                           std::span<const NodeId> first, bool selfHook )
{
    const LeafDefs ld = leafDefs( ing, ing.symbols[targets.front()].name );
    if( const std::size_t outside = ld.bodiedOutside( targets ); outside > 0 )
    {
        gr.add( "defs", outside );   // C2: the definitions outside the target group, each an unproven site
    }
    windowFamilies( gr, window );
    if( const std::size_t n = byNameFirstHop( g, first, targets ); n > 0 )
    {
        gr.add( "by-name", n );
    }
    const DefinitionFacts facts = definitionFacts( ing, targets );
    if( facts.degraded )
    {
        gr.add( "degraded" );
    }
    if( facts.implicit )
    {
        gr.add( "lang" );
    }
    if( facts.unread.unread )
    {
        gr.add( "unread" );
    }
    if( selfHook )
    {
        gr.add( "hook" );
    }
}

// C5 from resolver state: the callers verb's own residues over the same selector, then the templates that can build the name
inline void resolverResidues( Grade& gr, const IngestResult& ing, const Graph& g, std::string_view of, std::size_t firstHopRows, std::string_view leaf, Lang lang )
{
    const CallHierarchyRows ch = callHierarchyRows( ing, g, of, /*wantCallers=*/true );
    if( const std::size_t n = ch.declinedCalls + ch.declinedIface; n > 0 )
    {
        gr.add( "declined", n );
    }
    if( const std::size_t n = ch.valueRefs.rows.size(); n > 0 || ch.valueRefs.slotCallers )
    {
        gr.add( "value-use", std::max<std::size_t>( n, 1 ) );
    }
    if( const std::size_t n = ch.valueRefs.patternSites.size() + ch.valueRefs.patternWideSites.size(); n > 0 )
    {
        gr.add( "name-key", n );
    }
    if( ch.rows.size() > firstHopRows )
    {
        gr.add( "macro", ch.rows.size() - firstHopRows );   // macro see-through rows
    }
    const BuiltSites built = pastesNames( lang ) ? pasteBuildsLeaf( ing, leaf ) : templateBuildsLeaf( ing, leaf );
    if( built.n > 0 )
    {
        gr.add( "name-key", built.n );
    }
    if( built.unread.unread )
    {
        gr.add( "unread" );   // a name-building scan that stopped short: never a site count (CodeRabbit #866)
    }
}

}   // namespace detail

// C6's scan, one place for every surface that reads it (the callers grade here; --impact's unindexed_sites=, --safe-delete's and
// --edit-check's callers_why=): the lines in the files the graph did not index that hold `leaf` as a whole word, docs excluded.
// Two file sets (UnindexedScope), chosen by the path that asks:
//   Crawl: every unsupported-ext row the crawl kept and every oversize file, whole-word by the identifier byte only, no byte budget.
//          The callers grade's closure path (a caller set with indexed callers) has read this set since before audit 1227; it keeps
//          it byte for byte, because narrowing it turns a floor base printed into set="exact" + a stop (fix round 2, rev-h1b fxy
//          y_pyx / y_hbs / y_sql: a WRONG-STOP).
//   Code:  R2 (audit 1227 fix round 1), the set every ZERO-caller reading added by audit 1227 uses (a zero's floor, --impact's
//          unindexed_sites=, callers_why=): only files that can hold CODE: an unsupported-ext file of a programming language
//          (lintrules.h kUnindexedCodeExts) or an entry-point config (setup.cfg, .ini: kUnindexedEntryPointExts), from the crawl's own
//          uncapped class (CrawlSkips::unindexedCode), or a file of an indexed code language the crawl dropped over its size ceiling.
//          Lock files, snapshots, .env, minified HTML, templates, oversize JSON and every other text file are never read (0 of 40
//          hand-graded hits there were a caller).
// readWhole is false when the scan stopped short (degraded, a capped candidate list, a file it could not read, the byte budget below):
// then n is a floor.
enum class UnindexedScope : std::uint8_t
{
    Crawl,
    Code,
};
struct UnindexedSites
{
    std::size_t n         = 0;
    bool        readWhole = true;
};
// The bytes one scan may read before it stops and says so (readWhole false: the callers grade's why=unread, --impact's
// unindexed_candidates_capped=). rev-h1 fxbig: 200 x 5 MB unindexed files made every zero answer read 1 GB (26x instructions).
inline constexpr std::uint64_t kUnindexedScanByteBudget = 67108864;   // 64 MiB
namespace detail
{
// R2's candidates: the crawl's own rows of programming-language / entry-point-config files (CrawlSkips::unindexedCode, kept apart
// from the 500-row unsupported class so a .txt-heavy tree cannot push them out: fix round 2, rev-h1b fxtox), with their EXACT count
// from the extension histogram (a count above the rows is a code file the scan cannot see: a floor)
inline CrawlSkips unindexedCodeCandidates( const CrawlSkips& skips )
{
    CrawlSkips out;
    out.unsupported = skips.unindexedCode;
    for( const UnindexedExt& e : skips.unindexedExts )
    {
        out.unsupportedFiles += unindexedCodeCandidateExt( e.ext ) ? e.files : 0;
    }
    out.unsupportedFiles = std::max<std::uint64_t>( out.unsupportedFiles, out.unsupported.size() );
    return out;
}
// ... and the oversize files of an indexed code language (oversize JSON / YAML / data is not read)
inline std::vector<SkippedOversize> oversizeCodeFiles( std::span<const SkippedOversize> rows )
{
    std::vector<SkippedOversize> out;
    std::ranges::copy_if( rows, std::back_inserter( out ), []( const SkippedOversize& r ) { return isCodeLang( langOfPath( r.path ) ); } );
    return out;
}
// `leaf` as a whole word in `line`; `hyphenIdent`: `-` is an identifier byte there (lintrules.h kHyphenIdentExts)
inline bool wholeWordIn( std::string_view line, std::string_view leaf, bool hyphenIdent ) noexcept
{
    const auto ident = [ & ]( char c ) { return rw::namesplit::isIdentChar( c ) || ( hyphenIdent && c == '-' ); };
    for( std::size_t at = line.find( leaf ); at != std::string_view::npos; at = line.find( leaf, at + 1 ) )
    {
        if( ( at == 0 || !ident( line[at - 1] ) ) && ( at + leaf.size() >= line.size() || !ident( line[at + leaf.size()] ) ) )
        {
            return true;
        }
    }
    return false;
}
}   // namespace detail
inline UnindexedSites unindexedSites( const IngestResult& ing, std::string_view leaf, UnindexedScope scope )
{
    const bool              code = scope == UnindexedScope::Code;
    const GrepAuxCollection aux  = code ? grepCollectAux( detail::unindexedCodeCandidates( ing.crawlSkips ), std::string( leaf ), false, kDefaultMaxFileBytes,
                                                          kGrepScanStackBytes, detail::oversizeCodeFiles( ing.skippedOversize ), kUnindexedScanByteBudget )
                                        : grepCollectAux( ing.crawlSkips, std::string( leaf ), false, kDefaultMaxFileBytes, kGrepScanStackBytes, ing.skippedOversize );
    std::size_t             n    = 0;
    for( const GrepAuxHit& h : aux.hits )
    {
        n += ( pathTierOf( h.path ) != PathTier::Doc && detail::wholeWordIn( h.text, leaf, code && hyphenIdentPath( h.path ) ) ) ? 1 : 0;
    }
    return { n, aux.readWhole() };
}

// --impact's unindexed_sites= (audit 1227 F2): the scan above over the seeds' name, one call for the CLI's three dialects and the MCP
// twin (mcpverbs.h impactText), so the two surfaces cannot disagree on it (impactpartitioncheck TWIN, mcpclidiffcheck LENS1).
// capped: the scan did not read every candidate (rev-h1 fxcap: a caller past the crawl's row cap), so the reach may miss a caller
// however small `sites` is; the root says unindexed_candidates_capped="1", --grep's word for the same cut, and the stop page is vetoed.
struct ImpactUnindexed
{
    std::size_t sites  = 0;
    bool        capped = false;
};
// Lazy (audit 1227 fix round 1, rev-h1 fxbig): the scan reads files, and its reading only changes an answer that has no other gap. So it
// runs on a zero reach, or when `gapAttrs` (the root's other caller-may-be-missing attributes, as both surfaces render them) veto no
// stop page; when they already do, the root says a caller may be missing and the scan is skipped (unindexed_sites= absent).
inline ImpactUnindexed impactUnindexedSites( const IngestResult& ing, std::span<const NodeId> seeds, bool reachEmpty, std::string_view gapAttrs )
{
    if( seeds.empty() || ( !reachEmpty && rw::lookupstop::impactGapVetoed( gapAttrs ) ) )
    {
        return {};
    }
    const UnindexedSites u = unindexedSites( ing, ing.symbols[seeds.front()].name, UnindexedScope::Code );
    return { u.n, !u.readWhole };
}

namespace detail
{
// The references that name the leaf, sorted by (file, line, byte), each usable once by the literal scan
struct LeafRefs
{
    struct Ref
    {
        std::uint32_t fileId, line, startByte, index;
    };
    std::vector<Ref>           refs;
    std::vector<char>          used;
    std::vector<std::uint32_t> nextFree;   // for a used k: an index past k, at or before the first unused one (refs.size(): none left)

    LeafRefs( const IngestResult& ing, std::string_view leaf )
    {
        for( std::uint32_t i = 0; i < ing.references.size(); ++i )
        {
            const Reference& r = ing.references[i];
            if( !r.isDocLink && r.calleeName == leaf )
            {
                refs.push_back( Ref{ r.fileId, r.line, r.startByte, i } );
            }
        }
        std::ranges::sort( refs, []( const Ref& a, const Ref& b ) { return std::tie( a.fileId, a.line, a.startByte ) < std::tie( b.fileId, b.line, b.startByte ); } );
        used.assign( refs.size(), 0 );
        nextFree.resize( refs.size() + 1 );
        std::iota( nextFree.begin(), nextFree.end(), std::uint32_t( 0 ) );
    }
    // the first unused index >= k: a consumed prefix is skipped in amortized O(1), so a dense line (40,000 calls from one caller row)
    // never rewalks its consumed references per token (CodeRabbit #968)
    std::size_t firstUnused( std::size_t k )
    {
        std::size_t r = k;
        while( r < refs.size() && used[r] )
        {
            r = nextFree[r];   // a used index points past itself (markUsed), so the walk only moves forward
        }
        for( std::size_t c = k; c < r; )   // path compression: every used index walked now points at r
        {
            const std::size_t n = nextFree[c];
            nextFree[c]         = std::uint32_t( r );
            c                   = n;
        }
        return r;
    }
    void markUsed( std::size_t k )
    {
        used[k]     = 1;
        nextFree[k] = std::uint32_t( k + 1 );
    }
    // the references on line `line` of file `f`: one [begin, end) range of the (file, line, byte) order, found by binary search, so a
    // token never walks every reference of the name (CodeRabbit #866: 40,000 references in one file were 1.6e9 steps)
    std::pair<std::size_t, std::size_t> lineRange( std::uint32_t f, std::uint32_t line ) const
    {
        const auto key = []( const Ref& r ) { return std::pair( r.fileId, r.line ); };
        const auto [ lo, hi ] = rw::sortutil::equalRange( refs, std::pair( f, line ), {}, key );
        return { std::size_t( lo - refs.begin() ), std::size_t( hi - refs.begin() ) };
    }
    // an import statement's token: its reference (if any) is consumed with it
    void consumeAt( std::uint32_t f, std::uint32_t line, std::size_t at )
    {
        const auto [ begin, end ] = lineRange( f, line );
        for( std::size_t k = firstUnused( begin ); k < end; k = firstUnused( k + 1 ) )
        {
            if( refs[k].startByte == at )
            {
                markUsed( k );
            }
        }
    }
    // the unused reference on this line nearest at or before byte `at` (else the first after it), consumed; SIZE_MAX: none. The line's
    // references ascend by byte, so the last unused one at or before `at` is the nearest, and the walk ends at the first unused one past
    // it: a later reference never replaces that first after-token pick (CodeRabbit #954)
    std::size_t take( std::uint32_t f, std::uint32_t line, std::size_t at )
    {
        std::size_t pick = SIZE_MAX;
        const auto [ begin, end ] = lineRange( f, line );
        for( std::size_t k = firstUnused( begin ); k < end; k = firstUnused( k + 1 ) )
        {
            const bool after = refs[k].startByte > at;
            pick             = after && pick != SIZE_MAX ? pick : k;
            if( after )
            {
                break;
            }
        }
        if( pick != SIZE_MAX )
        {
            markUsed( pick );
        }
        return pick == SIZE_MAX ? SIZE_MAX : refs[pick].index;
    }
};

inline bool isDataFile( std::string_view rel )
{
    const std::string e = docparse::lowerExtOf( rel );
    return e == ".json" || e == ".yaml" || e == ".yml" || e == ".toml" || e == ".cfg" || e == ".ini" || e == ".xml";
}

// The literal closure (C5/C6 over every whole-word code token of the leaf in the indexed tree): what each token proves
struct LiteralClosure
{
    const IngestResult&     ing;
    const Graph&            g;
    std::span<const NodeId> targets;
    std::string_view        leaf;
    ExternalQualifier       ext;
    LeafRefs                refs;
    std::vector<NodeId>     named;   // symbols named the leaf: their signature spans are definition tokens
    Grade&                  gr;
    std::size_t             valueUses = 0;   // the scan's value-use tokens: merged with resolverResidues' value rows by atLeast, not summed

    LiteralClosure( Grade& grade, const IngestResult& i, const Graph& gg, std::span<const NodeId> t, std::string_view l, std::string_view rootDir )
        : ing( i ), g( gg ), targets( t ), leaf( l ), ext{ i, readGoModule( rootDir ) }, refs( i, l ), gr( grade )
    {
        std::ranges::copy( ing.symbols | std::views::filter( [ & ]( const Symbol& s ) { return s.name == leaf; } )
                               | std::views::transform( &Symbol::id ), std::back_inserter( named ) );
    }

    bool definitionToken( std::uint32_t f, std::size_t at ) const
    {
        return std::ranges::any_of( named, [ & ]( NodeId id )
        {
            const Symbol& s = ing.symbols[id];
            return s.fileId == f && s.sigStartByte <= at && at < std::max( s.sigEndByte, s.sigStartByte + 1 );
        } );
    }

    // (iii) for ONE call reference: the edge its caller holds into the targets is proven AND this reference is not one the resolver
    // left with no edge and no decline (Graph::unresolvedSites) — a proven call elsewhere in the same function never proves this
    // one (CodeRabbit #866). A declined reference is counted by the callers verb's own declined= (resolverResidues).
    bool provenCall( const Reference& r, std::uint32_t refIndex ) const
    {
        return provenEdgeInto( g, r.fromSymbol, targets )
            && !rw::sortutil::binarySearch( g.unresolvedSites, std::pair<NodeId, std::uint32_t>( r.fromSymbol, refIndex ) );
    }

    // (iv) the call token at `at` is qualified by an import of a module outside the tree, one no enclosing function rebinds
    bool externalCall( std::uint32_t f, std::string_view text, std::size_t at ) const
    {
        const std::string_view q = qualifierBefore( text, at );
        return !q.empty() && bareReceiver( text, q ) && !ext.shadowedAt( f, at, q ) && ext.proven( f, text, q );
    }

    // a code token with a resolver reference (ing.references[refIndex]): its role decides (ii) / (iii) / (iv) or the refusing kind
    void referenceToken( std::uint32_t refIndex, std::uint32_t f, std::string_view text, std::size_t at )
    {
        const Reference& r = ing.references[refIndex];
        switch( r.role )
        {
            case RefRole::Import:
                return;   // (ii) an import / export binding
            case RefRole::Call:
                if( r.fromSymbol != kNoNode && ing.symbols[r.fromSymbol].kind == SymKind::Macro )
                {
                    gr.add( "macro", 1 );   // a macro body calls it: the macro's own callers are the real ones (macro_rules!)
                }
                else if( !provenCall( r, refIndex ) && !externalCall( f, text, at ) )
                {
                    gr.add( "declined", 1 );
                }
                return;
            case RefRole::Macro:
                gr.add( "macro", 1 );
                return;
            case RefRole::Type:
            case RefRole::Extends:
                gr.add( "type", 1 );
                return;
            case RefRole::Inert:
                gr.add( "mention", 1 );
                return;
            default:
                ++valueUses;   // read, write, value, through, subscript, pattern
                return;
        }
    }

    // a code token (not comment, string or signature): an import statement, else the nearest reference on its line, else a mention
    void codeToken( std::uint32_t f, std::uint32_t lineNo, std::string_view text, std::size_t at )
    {
        if( const ImportToken imp = importTokenAt( text, at, leaf.size() ); imp != ImportToken::No )
        {
            refs.consumeAt( f, lineNo, at );
            if( imp == ImportToken::Renamed )
            {
                gr.add( "mention", 1 );
            }
            return;
        }
        const std::size_t ri = refs.take( f, lineNo, at );
        if( ri == SIZE_MAX )
        {
            gr.add( inDirective( text, at ) ? "macro" : "mention", 1 );
            return;
        }
        referenceToken( std::uint32_t( ri ), f, text, at );
    }

    // one whole-word token at `at` of file `f`
    void token( std::uint32_t f, std::uint32_t lineNo, std::string_view text, const SpanTierMap& tiers, std::size_t at )
    {
        if( fileParseDegraded( ing, f ) )
        {
            gr.add( "degraded" );
        }
        if( isDataFile( rootRelPath( ing, f ) ) )
        {
            gr.add( "unindexed", 1 );   // a config/data file names it: a build or a loader may call it
            return;
        }
        const SpanTier tier = spanTierAt( tiers, std::uint32_t( at ) );
        if( tier == SpanTier::String && stringNamesLeaf( text, at, leaf.size() ) )
        {
            gr.add( "string-name", 1 );
        }
        if( tier == SpanTier::Code && !definitionToken( f, at ) )
        {
            codeToken( f, lineNo, text, at );
        }
    }

    // every whole-word occurrence on the line holding byte `hitAt`
    void scanLine( std::uint32_t f, std::uint32_t lineNo, std::string_view text, const SpanTierMap& tiers, std::size_t hitAt )
    {
        const std::string_view l    = lineAround( text, hitAt );
        const std::size_t      base = std::size_t( l.data() - text.data() );
        for( std::size_t k = l.find( leaf ); k != std::string_view::npos; k = l.find( leaf, k + 1 ) )
        {
            const std::size_t at = base + k;
            if( ( at == 0 || !rw::namesplit::isIdentChar( text[at - 1] ) ) && ( at + leaf.size() >= text.size() || !rw::namesplit::isIdentChar( text[at + leaf.size()] ) ) )
            {
                token( f, lineNo, text, tiers, at );
            }
        }
    }

    // One hit file's rows: [begin, end) of the file-grouped hit order.
    struct HitRange
    {
        std::uint32_t fileId;
        std::size_t   begin;
        std::size_t   end;
    };
    // The hits grouped by file once (file id, then scan order within a file), docs dropped: each file's rows are one range, so no
    // pass re-reads every hit per file (a leaf in 10,000 files is one sort, not 10^8 comparisons).
    static std::vector<HitRange> hitRanges( const IngestResult& ing, const GrepCollection& found, std::vector<std::uint32_t>& order )
    {
        order.resize( found.raw.size() );
        for( std::uint32_t i = 0; i < order.size(); ++i )
        {
            order[i] = i;
        }
        std::ranges::stable_sort( order, {}, [ & ]( std::uint32_t i ) { return found.raw[i].fileId; } );
        std::vector<HitRange> out;
        for( std::size_t b = 0; b < order.size(); )
        {
            const std::uint32_t f = found.raw[ order[b] ].fileId;
            std::size_t         e = b;
            while( e < order.size() && found.raw[ order[e] ].fileId == f )
            {
                ++e;
            }
            if( pathTierOf( rootRelPath( ing, f ) ) != PathTier::Doc )
            {
                out.push_back( HitRange{ f, b, e } );
            }
            b = e;
        }
        return out;
    }

    // the scan: the hit files (docs dropped), each hit line once. A name in more than kClosureFileCap files is classified in NONE of
    // them: its hits are one order-free count, why=unscanned:N (never a classified subset beside a count that depends on which file
    // ids fell under the cap). A scan that did not read every indexed file, or a hit file that cannot be read back, is why=unread.
    void run()
    {
        const GrepCollection found = grepCollect( ing, std::string( leaf ) );
        UnreadSink           unread;
        if( !found.cleanScan() )
        {
            DISCLOSE( unread, UnreadSink::DisclosureWhy::LiteralScan, "answergrade: the literal scan did not read every indexed file (why=unread)" );
        }
        std::vector<std::uint32_t> order;
        const std::vector<HitRange> files = hitRanges( ing, found, order );
        if( files.size() > kClosureFileCap )
        {
            std::size_t hits = 0;
            for( const HitRange& r : files )
            {
                hits += r.end - r.begin;
            }
            gr.add( "unscanned", hits );
        }
        else
        {
            scanFiles( found, order, files, unread );
        }
        if( valueUses > 0 )
        {
            gr.atLeast( "value-use", valueUses );
        }
        if( unread.unread )
        {
            gr.add( "unread" );
        }
    }

    void scanFiles( const GrepCollection& found, std::span<const std::uint32_t> order, std::span<const HitRange> files, UnreadSink& unread )
    {
        std::vector<std::string> paths;
        for( const HitRange& r : files )
        {
            paths.push_back( diskPath( ing, r.fileId ) );
        }
        const SpanTierBatch tiers = spanTiersOfFiles( std::span<const std::string>( paths ), true );
        for( std::size_t fi = 0; fi < files.size(); ++fi )
        {
            const HitRange&                  r    = files[fi];
            const std::optional<std::string> text = docparse::detail::readWholeFile( paths[fi] );
            if( !text )
            {
                DISCLOSE( unread, UnreadSink::DisclosureWhy::HitFile, "answergrade: a hit file could not be read back for its spans (why=unread)" );
                continue;
            }
            std::uint32_t doneLine = UINT32_MAX;   // grep yields a row per occurrence: each line is scanned once
            for( std::size_t k = r.begin; k < r.end; ++k )
            {
                const GrepRawHit& h = found.raw[ order[k] ];
                const std::string_view back = std::string_view( *text ).substr( std::min<std::size_t>( h.byteOffset, text->size() ) );
                if( !back.starts_with( leaf ) )
                {
                    // the file changed between the scan and this read-back: the hit is not where the scan saw it (CodeRabbit #866)
                    DISCLOSE( unread, UnreadSink::DisclosureWhy::HitFile, "answergrade: a hit file changed after the literal scan (why=unread)" );
                    continue;
                }
                if( h.line != doneLine )
                {
                    doneLine = h.line;
                    scanLine( r.fileId, h.line, *text, tiers.perFile[fi], h.byteOffset );
                }
            }
        }
    }
};

// C6: hits in the files the graph did not index (unsupported extensions the crawl kept as text), docs excluded, over `scope`'s file set
inline void unindexedHits( Grade& gr, const IngestResult& ing, std::string_view leaf, UnindexedScope scope )
{
    const UnindexedSites sites = unindexedSites( ing, leaf, scope );
    if( sites.n > 0 )
    {
        gr.add( "unindexed", sites.n );   // the sites the scan found, never a site it did not
    }
    // a scan that stopped short (degraded, a capped candidate list, a file it could not read) is a floor with no site count
    UnreadSink unread;
    if( !sites.readWhole )
    {
        DISCLOSE( unread, UnreadSink::DisclosureWhy::AuxScan, "answergrade: the unindexed-file scan did not read every candidate (why=unread)" );
    }
    if( unread.unread )
    {
        gr.add( "unread" );
    }
}

}   // namespace detail

// The grade of one function's caller set (rules C1-C8 above), as named steps. `candidates` is the selector's resolution (C1: one
// function by forCallerHopTargets, else ranked), `of` the selector as the callers verb reads it, `window` what the block printed,
// `selfHook` whether a <selfhooks> block rides the answer, `rootDir` the single-root run's root ("" under multi-root: Go's go.mod
// is not read). The --for hop (gradeCallers) and the callers verb (S3 GRADE-REACH, verbs_navigate.h) both grade through it.
inline Grade gradeCallerSet( const IngestResult& ing, const Graph& g, std::span<const NodeId> candidates, std::string_view of, CallerWindow window,
                             bool selfHook, std::string_view rootDir )
{
    using namespace detail;
    Grade                     gr;
    const std::vector<NodeId> targets = forCallerHopTargets( ing, g, candidates );
    if( targets.empty() )
    {
        return gr;
    }
    gr.set                          = SetGrade::Floor;
    const std::vector<NodeId> first = oneHopCallerRows( ing, g, targets );
    cheapFamilies( gr, ing, g, window, targets, first, selfHook );
    const Symbol& t0 = ing.symbols[targets.front()];
    if( !gr.why.empty() )
    {
        // a cheap family failed: the closure is not read. A zero still reads C6's scan: a caller in a file the graph skipped is the one
        // site a zero hides (audit 1227 F1: the sole caller in an oversize .c or a .hs read count="0" why="zero"). A scan that stopped
        // short (the crawl's row cap hid a code file, rev-h1 fxcap) is an UNREAD remainder: why=unread, as on the closure path below.
        if( window.total == 0 )
        {
            unindexedHits( gr, ing, t0.name, UnindexedScope::Code );
        }
        return gr;
    }
    resolverResidues( gr, ing, g, of, first.size(), t0.name, t0.lang );
    LiteralClosure( gr, ing, g, targets, t0.name, rootDir ).run();
    unindexedHits( gr, ing, t0.name, UnindexedScope::Crawl );   // the pre-1227 set: a floor it gave never turns exact
    gr.set = gr.why.empty() ? SetGrade::Exact : SetGrade::Floor;
    return gr;
}

namespace detail
{
// C1 leaves a selector that names several functions ungraded (no set=). When one of them is in a language the gap table has no row
// for, the answer is a floor whatever C1 says: set="floor" why=lang, with zero / cut from the served window, the words a one-function
// answer in that language carries (a Zig `--callers=getOrPut` over four definitions and 62 qualified call sites said count="0" and
// nothing else, #1058 review). A selector naming a non-callable symbol, or functions in gap-table languages only, stays ungraded:
// those answers are byte-identical to before.
inline Grade rankedLanguageFloor( const IngestResult& ing, std::span<const NodeId> matches, CallerWindow window )
{
    Grade      gr;
    const auto callable  = [ & ]( NodeId id ) { return ReceiverEvidence::callableKind( ing.symbols[id].kind ); };
    const auto uncovered = [ & ]( NodeId id ) { return !inSet( kGapTableLangs, ing.symbols[id].lang ); };
    if( matches.empty() || !std::ranges::all_of( matches, callable ) || !std::ranges::any_of( matches, uncovered ) )
    {
        return gr;
    }
    gr.set = SetGrade::Floor;
    windowFamilies( gr, window );
    gr.add( "lang" );
    return gr;
}
// C1 leaves a selector naming several functions (two definitions of one name, C++ overloads) ungraded, but a ZERO over all of them still
// reads C6's scan (audit 1227 fix round 1, rev-h1 fxr r_multi / r_over: count="0" with no why= while --impact said unindexed_sites=1).
// A hit, or a scan that stopped short, makes the set a floor (zero, unindexed:N / unread); none leaves `gr` as it was, byte for byte.
inline void rankedZeroScan( Grade& gr, const IngestResult& ing, std::span<const NodeId> matches, CallerWindow window )
{
    const auto callable = [ & ]( NodeId id ) { return ReceiverEvidence::callableKind( ing.symbols[id].kind ); };
    if( window.total != 0 || matches.empty() || !std::ranges::all_of( matches, callable ) )
    {
        return;
    }
    Grade z = gr;
    if( z.set == SetGrade::Ranked )
    {
        z.set = SetGrade::Floor;
        windowFamilies( z, window );
    }
    const std::size_t kinds = z.why.size();
    unindexedHits( z, ing, ing.symbols[matches.front()].name, UnindexedScope::Code );
    if( z.why.size() > kinds )
    {
        gr = std::move( z );
    }
}
}   // namespace detail

// The callers verb's root attributes (S3 GRADE-REACH): gradeCallerSet over the verb's own resolution `matches` and served `window`,
// spelled by gradeAttrs; "" when the selector is not one function (C1: ranked, so ungraded) and no language floor applies
// (rankedLanguageFloor). One call for both surfaces: the CLI
// --callers root (verbs_navigate.h chCallerSetGrade) and its MCP twin find_referencing_symbols (mcpverbs.h symbolQueryJson, as gradeKeysJson).
inline Grade callerSetGrade( const IngestResult& ing, const Graph& g, std::span<const NodeId> matches, std::string_view sym, CallerWindow window,
                             std::string_view rootDir )
{
    Grade gr = gradeCallerSet( ing, g, matches, sym, window, /*selfHook=*/false, rootDir );
    if( gr.set == SetGrade::Ranked )
    {
        gr = detail::rankedLanguageFloor( ing, matches, window );
        detail::rankedZeroScan( gr, ing, matches, window );
    }
    return gr;
}
inline std::string callerSetFields( const IngestResult& ing, const Graph& g, std::span<const NodeId> matches, std::string_view sym, CallerWindow window,
                                    std::string_view rootDir )
{
    const Grade gr = callerSetGrade( ing, g, matches, sym, window, rootDir );
    return gr.set == SetGrade::Ranked ? std::string() : gradeAttrs( gr );
}

// G (audit 1227 fix round 1): a ZERO caller set whose grade names unindexed sites continues at the literal grep on the name, the verb that
// lists their file:line (its <unindexed> rows); the uses verb counts indexed files only and answers count="0" there. `grade`: the
// rendered grade (callerSetFields' attributes, or a why= value), whose unindexed:N is the one place the sites are named. Empty: no change.
inline std::string zeroFloorGrepNext( std::size_t total, std::string_view grade, std::string_view leaf )
{
    return total == 0 && grade.find( "unindexed:" ) != std::string_view::npos ? nextFlag( "--grep=", leaf ) : std::string();
}

// A ZERO caller set's grade, as the callers verb's why= value, when it names a reason beyond the zero itself (unindexed:N, lang,
// degraded, hook, unread, ...): "" when the zero is all it says, or the selector is not graded. One call over the callers verb's own
// fields (callerSetFields), so --safe-delete's and --edit-check's callers_why= is the callers root's why= byte for byte (audit 1227
// F1, X4 A: a sole caller in a skipped file, or a call the language makes implicitly, read risk=none-found / a bare callers="0").
// `evidence`: the grade moves --safe-delete's risk= to possible-callers (zeroFloorEvidence). callers_why= rides on every floored zero
// (disclosure); the risk word moves on evidence of a caller only.
struct ZeroCallerFloor
{
    std::string why;
    bool        evidence = false;
};
// H1 (audit 1227 fix round 1, rev-h1 X4 negatives): evidence is a line in an unindexed code file naming the leaf (unindexed:N, after R2)
// or a remainder the scan could not read (unread). lang / degraded / hook / defs describe the DEFINITION (its language, its decorators,
// a same-named body elsewhere), not a call: they are disclosed in callers_why= and leave risk= as it was (13 X4 negative twins, with
// no `with`, operator or constructor call anywhere, read possible-callers on lang alone; a static C function named in a .hs file
// floored while --dead-code listed it dead).
// H2 (droppable: owner decision): a definition the language calls by SYNTAX ripwire does not bind — a Python protocol method or
// constructor (`with` -> __enter__/__exit__, `for` -> __iter__, `a + b` -> __add__, `Cls()` -> __init__) — is evidence too when the
// grade says lang: an unused one can still be reached by that syntax anywhere. Data, one row per (language, name); an ordinary method
// name the grade floors on lang (an unresolved base, a decorator) stays as H1 reads it.
struct ImplicitProtocolDef
{
    Lang             lang;
    std::string_view name;
};
inline constexpr ImplicitProtocolDef kImplicitProtocolDefs[] = {
    { Lang::Python, "__init__" },     { Lang::Python, "__new__" },      { Lang::Python, "__del__" },       { Lang::Python, "__post_init__" },
    { Lang::Python, "__enter__" },    { Lang::Python, "__exit__" },     { Lang::Python, "__aenter__" },    { Lang::Python, "__aexit__" },
    { Lang::Python, "__iter__" },     { Lang::Python, "__next__" },     { Lang::Python, "__aiter__" },     { Lang::Python, "__anext__" },
    { Lang::Python, "__reversed__" }, { Lang::Python, "__await__" },    { Lang::Python, "__call__" },      { Lang::Python, "__len__" },
    { Lang::Python, "__getitem__" },  { Lang::Python, "__setitem__" },  { Lang::Python, "__delitem__" },   { Lang::Python, "__missing__" },
    { Lang::Python, "__contains__" }, { Lang::Python, "__bool__" },     { Lang::Python, "__hash__" },      { Lang::Python, "__eq__" },
    { Lang::Python, "__ne__" },       { Lang::Python, "__lt__" },       { Lang::Python, "__le__" },        { Lang::Python, "__gt__" },
    { Lang::Python, "__ge__" },       { Lang::Python, "__str__" },      { Lang::Python, "__repr__" },      { Lang::Python, "__format__" },
    { Lang::Python, "__add__" },      { Lang::Python, "__sub__" },      { Lang::Python, "__mul__" },       { Lang::Python, "__matmul__" },
    { Lang::Python, "__truediv__" },  { Lang::Python, "__floordiv__" }, { Lang::Python, "__mod__" },       { Lang::Python, "__pow__" },
    { Lang::Python, "__and__" },      { Lang::Python, "__or__" },       { Lang::Python, "__xor__" },       { Lang::Python, "__lshift__" },
    { Lang::Python, "__rshift__" },   { Lang::Python, "__neg__" },      { Lang::Python, "__pos__" },       { Lang::Python, "__abs__" },
    { Lang::Python, "__invert__" },   { Lang::Python, "__radd__" },     { Lang::Python, "__rsub__" },      { Lang::Python, "__rmul__" },
    { Lang::Python, "__iadd__" },     { Lang::Python, "__isub__" },     { Lang::Python, "__imul__" },      { Lang::Python, "__index__" },
    { Lang::Python, "__int__" },      { Lang::Python, "__float__" },    { Lang::Python, "__getattr__" },   { Lang::Python, "__getattribute__" },
    { Lang::Python, "__setattr__" },  { Lang::Python, "__delattr__" },  { Lang::Python, "__get__" },       { Lang::Python, "__set__" },
    { Lang::Python, "__delete__" },   { Lang::Python, "__set_name__" }, { Lang::Python, "__init_subclass__" }, { Lang::Python, "__class_getitem__" },
};
inline bool implicitProtocolDef( const Symbol& s ) noexcept
{
    return std::ranges::any_of( kImplicitProtocolDefs, [ & ]( const ImplicitProtocolDef& r ) { return r.lang == s.lang && r.name == s.name; } );
}
inline bool zeroFloorEvidence( const Grade& gr, std::span<const NodeId> matches, const IngestResult& ing )
{
    return namesKind( gr, "unindexed" ) || namesKind( gr, "unread" )
        || ( namesKind( gr, "lang" ) && std::ranges::any_of( matches, [ & ]( NodeId id ) { return implicitProtocolDef( ing.symbols[id] ); } ) );
}
inline ZeroCallerFloor zeroCallerFloor( const IngestResult& ing, const Graph& g, std::span<const NodeId> matches, std::string_view sym,
                                        std::string_view rootDir )
{
    const Grade gr = callerSetGrade( ing, g, matches, sym, CallerWindow{ 0, 0 }, rootDir );
    if( gr.set != SetGrade::Floor || gr.why.empty() )
    {
        return {};
    }
    std::string why = whyValue( gr );
    if( why == "zero" )
    {
        return {};
    }
    return { std::move( why ), zeroFloorEvidence( gr, matches, ing ) };
}
inline std::string zeroCallerFloorWhy( const IngestResult& ing, const Graph& g, std::span<const NodeId> matches, std::string_view sym,
                                       std::string_view rootDir )
{
    return zeroCallerFloor( ing, g, matches, sym, rootDir ).why;
}

// The --for caller hop's grade: `callersXml` is the rendered <callers> element; `selfHookXml` the answer's <selfhooks> ("" when
// none). C1: one function by the callers verb's own resolution of of= (a by="rank" seed is ranked).
inline Grade gradeCallers( const IngestResult& ing, const Graph& g, std::string_view callersXml, std::string_view selfHookXml, std::string_view rootDir )
{
    using namespace detail;
    const std::size_t tagEnd = callersXml.find( '>' );
    if( !callersXml.starts_with( "<callers " ) || tagEnd == std::string_view::npos )
    {
        return {};
    }
    const std::string_view           tag = callersXml.substr( 0, tagEnd );
    const std::optional<std::string> by  = tagAttr( tag, "by" );
    const std::optional<std::string> of  = tagAttr( tag, "of" );
    if( ( by && *by == "rank" ) || !of || of->empty() )
    {
        return {};
    }
    return gradeCallerSet( ing, g, resolveAllByNameQualified( ing, *of ), *of, CallerWindow{ tagNum( tag, "shown", 0 ), tagNum( tag, "total", 0 ) },
                           !selfHookXml.empty(), rootDir );
}

// The name-exact route's definitions block (<sigs> head): D1 the route bound a source definition (not a file route),
// D3 every non-declaration definition of the leaf is a printed row, D4 <sigs> not capped. nullopt: not bound (no set=).
inline std::optional<Grade> gradeNameExactDefs( const IngestResult& ing, std::string_view routeNote, std::span<const NodeId> printed, std::string_view sigsXml )
{
    using namespace detail;
    constexpr std::string_view kOpen = "name-exact(";
    if( !routeNote.starts_with( kOpen ) || routeNote.find( "no source definition" ) != std::string_view::npos )
    {
        return std::nullopt;
    }
    // the subject: up to the ')' that closes the route tag (a subject may hold "->" but no ')' before the tag closes)
    const std::size_t close = routeNote.find( ')', kOpen.size() );
    if( close == std::string_view::npos )
    {
        return std::nullopt;
    }
    // S3 GRADE-REACH: a subject the question wrote in backticks (`X`, `X()`) is the name X — the route note keeps the spelling as typed
    std::string_view x = routeNote.substr( kOpen.size(), close - kOpen.size() );
    if( x.size() > 2 && x.front() == '`' && x.back() == '`' )
    {
        x = rw::forroute::detail::trimCallSuffix( x.substr( 1, x.size() - 2 ) );
    }
    if( x.find( '/' ) != std::string_view::npos )
    {
        return std::nullopt;   // a file route
    }
    for( const std::string_view e : { ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".py", ".ts", ".tsx", ".js", ".jsx", ".mjs", ".go", ".rs", ".rb", ".java" } )
    {
        if( x.ends_with( e ) )
        {
            return std::nullopt;
        }
    }
    const LeafDefs ld = selectorDefs( ing, x );   // TINY-NS-FULLGRADE: a qualified subject that binds nothing is not graded
    if( ld.bodied == 0 )
    {
        return std::nullopt;
    }
    Grade gr;
    gr.set = SetGrade::Floor;
    if( const std::size_t outside = ld.bodiedOutside( printed ); outside > 0 )
    {
        gr.add( "defs", outside );   // the definitions the head does not print
    }
    const std::size_t tagEnd = sigsXml.find( '>' );
    if( tagEnd != std::string_view::npos && sigsXml.substr( 0, tagEnd ).find( " capped=\"1\"" ) != std::string_view::npos )
    {
        gr.add( "cut" );
    }
    if( gr.why.empty() )
    {
        gr.set = SetGrade::Exact;
    }
    return gr;
}

// The <reexports> block: D1 a chain with a <def> row, D2 no hedged hop (cands=, unresolved=, external=, and — tighter than the
// spec's list, each also a hedge its own legend names — glob=1, q_by=, q_unmatched=1, a capped walk), D3 every non-declaration
// definition of each printed name is printed. nullopt: no chain (a held marker, or only the spelled import's rows).
inline std::optional<Grade> gradeReexports( const IngestResult& ing, std::string_view xml )
{
    using namespace detail;
    if( !xml.starts_with( "<reexports>" ) )
    {
        return std::nullopt;
    }
    std::vector<std::pair<std::string, std::size_t>> names;   // printed def name, rows
    std::size_t                                      hedged = 0;
    for( std::size_t at = xml.find( "<def " ); at != std::string_view::npos; at = xml.find( "<def ", at + 1 ) )
    {
        const std::size_t e = xml.find( "/>", at );
        if( e == std::string_view::npos )
        {
            break;
        }
        const std::optional<std::string> n = tagAttr( xml.substr( at, e - at ), "n" );
        if( !n )
        {
            continue;
        }
        auto it = std::ranges::find( names, *n, &std::pair<std::string, std::size_t>::first );
        if( it == names.end() )
        {
            names.emplace_back( *n, 1 );
        }
        else
        {
            ++it->second;
        }
    }
    if( names.empty() )
    {
        return std::nullopt;
    }
    for( const std::string_view h : { " cands=\"", " unresolved=\"", " external=\"", " glob=\"1\"", " q_by=\"", " q_unmatched=\"1\"", " capped=\"1\"" } )
    {
        for( std::size_t at = xml.find( h ); at != std::string_view::npos; at = xml.find( h, at + 1 ) )
        {
            ++hedged;
        }
    }
    Grade gr;
    gr.set = SetGrade::Floor;
    if( hedged > 0 )
    {
        gr.add( "chain", hedged );
    }
    std::size_t defsK = 0;
    for( const auto& [ n, rows ] : names )
    {
        const LeafDefs ld = leafDefs( ing, n );
        if( ld.bodied > rows )
        {
            defsK += ld.bodied - rows;   // the definitions of the name the chain does not print
        }
    }
    if( defsK > 0 )
    {
        gr.add( "defs", defsK );
    }
    if( gr.why.empty() )
    {
        gr.set = SetGrade::Exact;
    }
    return gr;
}

// S3 GRADE-REACH — the sets the tiny page and the verbs print.

// One row a page lists by its location: the path as the row prints it (root-relative on a single-root run) and the definition's line.
struct ListedRow
{
    std::string path;
    std::size_t line = 0;
};

// The tiny page's definitions (fortinyshape.h): the rows it lists against every definition of the named leaf, any scope (D3 of the
// name-exact head: every non-declaration definition of the leaf is a listed row). A tiny page lists rows, never a cut of one row's
// definitions, so D4 is D3 here. nullopt: no bodied definition of the leaf (nothing to grade).
inline std::optional<Grade> gradeListedDefs( const IngestResult& ing, std::string_view leaf, std::span<const ListedRow> rows )
{
    using namespace detail;
    // a qualified selector is graded as the resolver binds it (CodeRabbit #984): its own definitions, every one listed, or none at all
    // (`Alpha.runIt` with only Beta.runIt indexed binds nothing: no grade, so no lookup form)
    const LeafDefs ld = selectorDefs( ing, leaf );
    if( ld.bodied == 0 )
    {
        return std::nullopt;
    }
    // each listed row prints ONE definition: two definitions on one line (one-line classes) are not both printed by one row there
    // (CodeRabbit #984: twelve same-line definitions graded exact over the one row the tiny page kept). Bodied groups' reps first,
    // so a row is never spent on a prototype while the body it declares stays unprinted.
    std::vector<NodeId> order = ld.matches;
    std::ranges::stable_partition( order, [ & ]( NodeId m ) { return std::ranges::contains( ld.groups.rep, m ); } );
    std::vector<char>   used( rows.size(), 0 );
    std::vector<NodeId> printed;
    for( const NodeId m : order )
    {
        const Symbol&          s   = ing.symbols[m];
        const std::string_view rel = rootRelPath( ing, s.fileId );
        for( std::size_t i = 0; i < rows.size(); ++i )
        {
            if( used[i] == 0 && rows[i].line == s.line && rows[i].path == rel )
            {
                used[i] = 1;
                printed.push_back( m );
                break;
            }
        }
    }
    Grade gr;
    gr.set = SetGrade::Floor;
    if( const std::size_t outside = ld.bodiedOutside( printed ); outside > 0 )
    {
        gr.add( "defs", outside );   // defs:K counts the definitions the page does not list (CodeRabbit #984), as the verbs' defs:K does
    }
    if( gr.why.empty() )
    {
        gr.set = SetGrade::Exact;
    }
    return gr;
}

// The tiny page (fortinyshape.h tinyAnswer): its <sigs> CDATA lines `P:L-E N[ | SIG]` and the question's named symbol (the first
// listed row that defines a named symbol as qualified — fortinyshape.h rowNamesSymbol, the lookup form's own match). nullopt: no tiny <sigs>, or no
// listed row names a named symbol, or the leaf has no bodied definition.
inline std::optional<Grade> gradeTinyPage( const IngestResult& ing, std::string_view task, std::string_view tinyDoc )
{
    constexpr std::string_view kOpen = "<sigs shown=\"";
    const std::size_t          at    = tinyDoc.find( kOpen );
    const std::size_t          cdata = at == std::string_view::npos ? at : tinyDoc.find( "<![CDATA[", at );
    const std::size_t          end   = cdata == std::string_view::npos ? cdata : tinyDoc.find( "]]>", cdata );
    if( end == std::string_view::npos )
    {
        return std::nullopt;
    }
    const std::vector<std::string> syms = rw::tinyshape::detail::namedSymbols( task );
    std::vector<ListedRow>         rows;
    std::string                    named;
    for( std::string_view text = tinyDoc.substr( cdata + 9, end - cdata - 9 ); !text.empty(); )
    {
        const std::size_t      nl   = text.find( '\n' );
        const std::string_view line = text.substr( 0, nl );
        text                        = nl == std::string_view::npos ? std::string_view() : text.substr( nl + 1 );
        const std::size_t      sp   = line.find( ' ' );
        const std::string_view loc  = line.substr( 0, sp );
        const std::size_t      colon = loc.rfind( ':' );
        if( sp == std::string_view::npos || colon == std::string_view::npos )
        {
            continue;
        }
        std::size_t       l    = 0;
        const std::string_view digits = loc.substr( colon + 1, loc.find( '-', colon ) - colon - 1 );
        if( std::from_chars( digits.data(), digits.data() + digits.size(), l ).ec != std::errc() )
        {
            continue;
        }
        rows.push_back( ListedRow{ std::string( loc.substr( 0, colon ) ), l } );
        const std::string_view name = line.substr( sp + 1, line.find( " | ", sp + 1 ) - sp - 1 );
        if( named.empty() )
        {
            // the selector as qualified (CodeRabbit #984): a row `B::run` grades no question about `A::run`
            const auto hit = std::ranges::find_if( syms, [ & ]( const std::string& sym ) { return rw::tinyshape::detail::rowNamesSymbol( name, sym ); } );
            named = hit == syms.end() ? std::string() : *hit;
        }
    }
    if( named.empty() )
    {
        return std::nullopt;
    }
    return gradeListedDefs( ing, named, rows );
}

// The defs verb's <name> block: the definitions the name binds as typed (the shared resolver, lookupDefs). Exact unless the block
// is a window of them (cut) or same-named definitions the resolver found and could not tie (defs:K, unproven_defs=). nullopt: the
// name binds no code definition (defs="0": the refusal's ground, no set to grade).
inline std::optional<Grade> gradeDefsBlock( std::size_t defs, std::size_t shown, std::size_t offset, std::size_t unprovenDefs )
{
    if( defs == 0 )
    {
        return std::nullopt;
    }
    Grade gr;
    gr.set = SetGrade::Floor;
    if( shown < defs || offset > 0 )
    {
        gr.add( "cut" );
    }
    if( unprovenDefs > 0 )
    {
        gr.add( "defs", unprovenDefs );
    }
    if( gr.why.empty() )
    {
        gr.set = SetGrade::Exact;
    }
    return gr;
}

// The grep verb's listing: complete="1" mapped. Exact exactly when the verb claims complete= (its four conditions, verbs_grep.h
// T1); otherwise floor, why= naming each condition that withheld the claim: regex (a regex scan never claims), short (an indexed
// file unread, a degraded worker, a memory stop, an oversize file unread), cut (the page is a window of the hits), tier:N (N comment
// or string hits held back by the span tiers).
struct GrepClaim
{
    bool        regex      = false;
    bool        scanClean  = true;
    bool        windowWhole = true;
    std::size_t heldBack   = 0;
};
inline Grade gradeGrepListing( const GrepClaim& c )
{
    Grade gr;
    gr.set = SetGrade::Floor;
    if( c.regex )
    {
        gr.add( "regex" );
    }
    else if( !c.scanClean )
    {
        gr.add( "short" );
    }
    if( !c.windowWhole )
    {
        gr.add( "cut" );
    }
    if( c.heldBack > 0 )
    {
        gr.add( "tier", c.heldBack );
    }
    if( gr.why.empty() )
    {
        gr.set = SetGrade::Exact;
    }
    return gr;
}

// The first `needle` in `doc` outside a `<![CDATA[ … ]]>` body (npos: none) — where a comment the page itself wrote opens, never the
// same text quoted inside a printed source body.
inline std::size_t findOutsideCdata( std::string_view doc, std::string_view needle ) noexcept
{
    for( std::size_t from = 0;; )
    {
        const std::size_t hit   = doc.find( needle, from );
        const std::size_t cdata = doc.find( "<![CDATA[", from );
        if( hit == std::string_view::npos || cdata == std::string_view::npos || hit < cdata )
        {
            return hit;
        }
        const std::size_t end = doc.find( "]]>", cdata );
        if( end == std::string_view::npos )
        {
            return std::string_view::npos;
        }
        from = end + 3;
    }
}

// Where the section that opens at `at` ends (its last byte) when it is a `<!-- … -->` comment or a `<![CDATA[ … ]]>` body; `at`
// itself when it is neither; npos when it never closes.
inline std::size_t quotedSectionEnd( std::string_view doc, std::size_t at ) noexcept
{
    const std::string_view rest = doc.substr( at );
    if( rest.starts_with( "<!--" ) )
    {
        const std::size_t close = doc.find( "-->", at );
        return close == std::string_view::npos ? close : close + 2;
    }
    if( rest.starts_with( "<![CDATA[" ) )
    {
        const std::size_t close = doc.find( "]]>", at );
        return close == std::string_view::npos ? close : close + 2;
    }
    return at;
}
// The last byte of the markup that opens at `at`: the '>' of a tag (ripwire escapes '>' in every attribute value, serialize.h
// escapeXml, so the first one closes it), the end of a `<!-- … -->` comment or a `<![CDATA[ … ]]>` body; npos when it never closes.
inline std::size_t markupEnd( std::string_view doc, std::size_t at ) noexcept
{
    const std::size_t quoted = quotedSectionEnd( doc, at );
    return quoted != at ? quoted : doc.find( '>', at );
}
// the nesting level after `tag` (one whole markup item): an open tag enters, a close tag leaves, the rest stay
inline std::size_t levelAfter( std::string_view tag, std::size_t level ) noexcept
{
    if( tag.starts_with( "</" ) )
    {
        return level > 0 ? level - 1 : 0;
    }
    const bool inert = tag.starts_with( "<!" ) || tag.starts_with( "<?" ) || tag.ends_with( "/>" );
    return inert ? level : level + 1;
}
// The first `<tagName` open tag that is markup — not inside a comment or a CDATA body, not a longer name — at the root or as one of the
// root's children (nesting 0 or 1), or npos. A same-named element nested deeper is not it (CodeRabbit #866: a graph_verb block's
// own <callers>, served before the hop, took the hop's grade).
inline std::size_t openTagAt( std::string_view doc, std::string_view tagName ) noexcept
{
    std::size_t level = 0;
    for( std::size_t at = doc.find( '<' ); at != std::string_view::npos; at = doc.find( '<', at + 1 ) )
    {
        const std::size_t end = markupEnd( doc, at );
        if( end == std::string_view::npos )
        {
            return end;
        }
        const std::string_view tag = doc.substr( at, end - at + 1 );   // ends in '>', so a name prefix always has a next byte
        if( level <= 1 && tag.substr( 1 ).starts_with( tagName ) && std::string_view( " >/" ).contains( tag[1 + tagName.size()] ) )
        {
            return at;
        }
        level = levelAfter( tag, level );
        at    = end;
    }
    return std::string_view::npos;
}

// Add `attrs` to the first open tag `<tagName …>` of `doc` that is markup at the root or a child of it — a `<!-- … -->` comment or a
// `<![CDATA[ … ]]>` body that merely holds the text `<tagName` is skipped whole (CodeRabbit #866: a body quoting `"<callers "` came
// before the block), and so is a same-named element nested deeper — before its close (`>` or `/>`) so the existing attribute order
// is untouched. Returns the bytes added (0: no such element, or nothing to add — the document is then unchanged).
inline std::size_t addToOpenTag( std::string& doc, std::string_view tagName, std::string_view attrs )
{
    const std::size_t at     = attrs.empty() ? std::string::npos : openTagAt( doc, tagName );
    const std::size_t tagEnd = at == std::string::npos ? std::string::npos : doc.find( '>', at );
    if( tagEnd == std::string::npos )
    {
        return 0;
    }
    doc.insert( doc[tagEnd - 1] == '/' ? tagEnd - 1 : tagEnd, attrs );
    return attrs.size();
}

// The root's attributes: class="where-defined" when the question reads so; answer="defs" grade= the definitions blocks' set
// (the lowest of them: floor if any is floor) when that class rides and a definitions block was graded. S3 GRADE-REACH opens
// class="who-calls" behind the gate CUE AND SUBJECT: the class rule reads who-calls (questionclass.h classifyV2) and the answer's
// callers hop bound one function (its grade is not ranked: `callers`, nullptr when the answer has no hop). The cue alone held
// 11 of 54 on DEV (STAGE0 §1.4), cue and subject 9 of 9; answer="callers" grade= that hop's set.
inline std::string rootAttrs( std::string_view task, std::span<const Grade> defsGrades, const Grade* callers = nullptr )
{
    if( !rw::qclass::questionIsWhereDefined( task ) )
    {
        if( callers != nullptr && callers->set != SetGrade::Ranked && rw::qclass::classifyV2( task ) == rw::qclass::QClass::WhoCalls )
        {
            return " class=\"who-calls\" answer=\"callers\" grade=\"" + std::string( setName( callers->set ) ) + "\"";
        }
        return {};
    }
    std::string out = " class=\"where-defined\"";
    if( defsGrades.empty() )
    {
        return out;
    }
    SetGrade low = SetGrade::Exact;
    for( const Grade& gr : defsGrades )
    {
        low = std::max( low, gr.set );
    }
    return out + " answer=\"defs\" grade=\"" + std::string( setName( low ) ) + "\"";
}

// The legend clauses that define `marks` in the answer's dialect: the set= clause when a block carries set=, then the root's class
// clause (who-calls or where-defined) when the root carries class=.
inline std::string gradeClauses( const AnswerGradeMarks& marks, bool compact )
{
    std::string clauses;
    if( !marks.callers.empty() || !marks.sigs.empty() || !marks.reexports.empty() )
    {
        clauses += compact ? kCompactSetLegend : kSetLegend;
    }
    if( marks.root.starts_with( " class=\"who-calls\"" ) )
    {
        clauses += compact ? kCompactWhoCallsLegend : kWhoCallsLegend;   // S3 GRADE-REACH: cue AND subject
    }
    else if( !marks.root.empty() )
    {
        clauses += compact ? kCompactClassLegend : kClassLegend;
    }
    return clauses;
}

}   // namespace rw::answergrade
