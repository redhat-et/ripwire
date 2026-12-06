// routedclasscap.h — ROUTED-VERB-BUDGET (0.7.2 session-token card): a ROUTED `--for` answer (verbs_forroute.h: the question answered by
// --callers / --uses / --impact) is held to its question's CLASS CAP — every byte it serves — the way the unrouted page 1 is
// (forpagebudgetswitch.h classCapBytes: 7,000 B for a lookup, 10,000 B otherwise), and it carries the act line.
//
// WHY. RL1 holds a routed answer to the PAGE as forpages.h counts one, which leaves the verb's legend (2-6 KB), KB1's key bodies and the
// carried page's legend uncounted. MEASURED on the 0.7.1 tag-gate rerun (r4, q posture = --for=<the question>, n=95): 33 questions route;
// 27 of their page 1s served 10-25 KB, 9 of them with no <act read=>; they held the q p90 at 21,034 B and drove the share of pages that
// grew against 0.7.0 (17 %, CUDA 33 %).
//
// THE RULE, applied to the routed document as it would be written (its carried page, <route/> subject and all), only while the class
// budget applies (classCapBytes > 0: the default posture at the default page size):
//   (1) the act line: <act read="P:L-E,…"/> after <route/> (and W2's fold), the ranges of the functions that hold the verb's top
//       kActRows answer rows (<s>/<u> p=FILE:LINE, the innermost indexed definition covering that line), when the document carries
//       no act line yet (a carried --for page may hold its own); its clause rides before the root. The act line is never cut.
//   (2) still over the cap: the verb's legend leaves page 1 behind kRoutedLegendPointer, as the class budget's degrade step 1 does —
//       first cut to its 1 KiB core (forpages.h coreSchema), then, still over, the pointer alone (pointerLegend).
//   (3) still over the cap: NOT ROUTED — the --for answer, class-capped with its own act line and next= (RL1's not-routed rule; the
//       routed answer's own next= was that call). The CLI only: MCP `for`'s own answer carries no class cap (MCP's limit/offset
//       contract, the full legend), so MCP keeps RL1/MR1's routed answer (verbs_forroute.h routedClassCap) — with step (1)'s act
//       line (MCP-ROUTED-ACT, addMcpRoutedActLine): 0 of 36 routed MCP answers on the r4 rows carried one, as unrouted ones do.
// WHY NOT CUT THE ROUTED ANSWER INSTEAD (stage 0, tmp/orch-1205/routed-verb-budget): cutting the carried page and the verb's rows to the
// cap credited 58 of 70 items on the 33 routed rows and turned 4 rows ✗; serving the class-capped --for page where (1)-(2) do not fit
// credited 69 of 70 (act-on ✓ 1 lost, 1 gained; 0 new wrong picks; WRONG-STOP 0) at −269,794 B of q page 1 (p90 21,034 → 9,998 B).
// Serving the --for page on EVERY routed row instead put a gold-WRONG twin (_ConvertSMVer2CoresDRV) on two answer rows that (2) keeps.
//
// OFF: RIPWIRE_ROUTED_CLASS_CAP=0 — every routed answer is then byte-identical to the one served before this rule (routedclasscapcheck
// (O)). Gate: test/routedclasscapcheck.sh.
#pragma once

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "compactlegend.h"         // findCompactRoot — the routed document's root
#include "foractline.h"            // kActRows — the act line's row count, shared with the --for page
#include "foranswerfirst.h"        // topLevelBlocks — the one CDATA-safe scanner of a document's blocks
#include "forfilesyms.h"           // unescapeXmlAttr — a printed p= back to the indexed path
#include "forpagebudgetswitch.h"   // envNumberOr — the knob reader every class-budget switch shares
#include "forpages.h"              // detail::coreSchema / pointerLegend — the class budget's legend cuts, here with the routed pointer
#include "model.h"                 // IngestResult, rootRelPath
#include "serialize.h"             // attrOf

namespace rw::routedcap
{

// The pointer the routed answer's cut legend ends with: the same call with the rule off serves the routed answer whole, legend included.
inline constexpr std::string_view kRoutedLegendPointer = "; FULL LEGEND (every definition): this call with RIPWIRE_ROUTED_CLASS_CAP=0";
inline constexpr std::string_view kRoutedActClause =
    "<!-- act read= P:L-E: the functions holding the top 3 rows; Read ALL in ONE turn (parallel ranged Reads) but a served key body -->";

// ON by default; RIPWIRE_ROUTED_CLASS_CAP=0 is the OFF switch (any other value, or unset, is on).
[[nodiscard]] inline bool routedClassCapOn() noexcept
{
    return pagebudget::envNumberOr( "RIPWIRE_ROUTED_CLASS_CAP", 1 ) != 0;
}

namespace detail
{
// The indexed file a printed p= path names (root-relative as printed, or as crawled); nullopt when none does.
[[nodiscard]] inline std::optional<std::uint32_t> fileNamed( const IngestResult& ing, std::string_view path )
{
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( rootRelPath( ing, f ) == path || ing.files[ f ] == path )
        {
            return f;
        }
    }
    return std::nullopt;
}

// "L-E" of the innermost indexed definition in `file` whose lines cover `line` (the greatest start line among the covers); "" if none.
[[nodiscard]] inline std::string coveringRange( const IngestResult& ing, std::uint32_t file, std::uint32_t line )
{
    const Symbol* best = nullptr;
    for( const Symbol& s : ing.symbols )
    {
        const std::uint32_t end = s.line + ( s.loc > 0 ? s.loc - 1 : 0 );
        if( s.fileId == file && s.line <= line && end >= line && ( best == nullptr || s.line > best->line ) )
        {
            best = &s;
        }
    }
    return best == nullptr ? std::string() : std::to_string( best->line ) + "-" + std::to_string( best->line + ( best->loc > 0 ? best->loc - 1 : 0 ) );
}
}   // namespace detail

// One answer row's act range "P:L-E": its p=FILE:LINE (as printed) and the indexed definition covering that line; "" when the row has
// no line, its path holds ',' (the value could not be split back), or no definition covers it.
[[nodiscard]] inline std::string rowActRange( const IngestResult& ing, std::string_view openTag )
{
    const std::string_view printed = rw::attrOf( openTag, "p" );
    const std::size_t      colon   = printed.rfind( ':' );
    if( colon == std::string_view::npos || printed.substr( 0, colon ).find( ',' ) != std::string_view::npos )
    {
        return {};
    }
    std::uint32_t          line   = 0;
    const std::string_view digits = printed.substr( colon + 1 );
    if( std::from_chars( digits.data(), digits.data() + digits.size(), line ).ec != std::errc() || line == 0 )
    {
        return {};
    }
    const std::optional<std::uint32_t> file  = detail::fileNamed( ing, filesyms_detail::unescapeXmlAttr( printed.substr( 0, colon ) ) );
    const std::string                  range = file ? detail::coveringRange( ing, *file, line ) : std::string();
    return range.empty() ? std::string() : std::string( printed.substr( 0, colon ) ) + ":" + range;
}

// The read= value of a routed document: up to kActRows distinct ranges, one per answer row (<s>/<u> children of the root, in order)
// that rowActRange resolves. nullopt: none does.
[[nodiscard]] inline std::optional<std::string> routedActRead( const IngestResult& ing, std::string_view doc )
{
    const CompactRootInfo root    = findCompactRoot( doc );
    const std::size_t     closeAt = doc.rfind( "</" );
    if( root.tag.empty() || closeAt == std::string_view::npos || closeAt < root.openEnd )
    {
        return std::nullopt;
    }
    std::string value;
    std::size_t listed = 0;
    for( const answerfirst::Block& b : answerfirst::topLevelBlocks( doc, root.openEnd, closeAt ) )
    {
        const bool        row  = !b.comment && ( b.name == "s" || b.name == "u" );
        const std::string item = row ? rowActRange( ing, doc.substr( b.begin, doc.find( '>', b.begin ) - b.begin ) ) : std::string();
        if( item.empty() || ( "," + value + "," ).find( "," + item + "," ) != std::string::npos )
        {
            continue;
        }
        value.append( value.empty() ? "" : "," ).append( item );
        if( ++listed == actline::kActRows )
        {
            break;
        }
    }
    return value.empty() ? std::nullopt : std::optional<std::string>( value );
}

// Step (1): the act line after <route/> (and the fold right behind it), its clause before the root. False: no row resolved, or the
// document already carries an act line, or has no <route/>.
inline bool insertRoutedActLine( std::string& doc, const IngestResult& ing )
{
    if( doc.find( "<act read=\"" ) != std::string::npos )
    {
        return false;
    }
    const std::optional<std::string> value   = routedActRead( ing, doc );
    const CompactRootInfo            root    = findCompactRoot( doc );
    const std::size_t                closeAt = doc.rfind( "</" );
    if( !value || root.tag.empty() || closeAt == std::string::npos )
    {
        return false;
    }
    std::size_t at = std::string::npos;
    for( const answerfirst::Block& b : answerfirst::topLevelBlocks( doc, root.openEnd, closeAt ) )
    {
        if( b.name == "route" )
        {
            at = b.end;
        }
        else if( at != std::string::npos && b.name == "text_only" && b.begin == at )
        {
            at = b.end;
        }
    }
    if( at == std::string::npos )
    {
        return false;
    }
    doc.insert( at, "<act read=\"" + *value + "\"/>" );
    doc.insert( root.openBegin, kRoutedActClause );
    return true;
}

// MCP-ROUTED-ACT: MCP `for`'s routed answer gets step (1) alone — no class cap applies there (the header's (3)) — under the same
// switch, inside RL1/MR1's page (verbs_forroute.h mcpForVerbRoute): mcpActLineBytes is what the act line would add to `doc`, 0 when
// it would add none (switch off, an act line already there, no row resolves); addMcpRoutedActLine adds it.
[[nodiscard]] inline std::size_t mcpActLineBytes( const IngestResult& ing, std::string_view doc )
{
    const bool                       wanted = routedClassCapOn() && doc.find( "<act read=\"" ) == std::string_view::npos;
    const std::optional<std::string> value  = wanted ? routedActRead( ing, doc ) : std::nullopt;
    return value ? std::string_view( "<act read=\"\"/>" ).size() + value->size() : 0;
}
inline void addMcpRoutedActLine( std::string& doc, const IngestResult& ing )
{
    if( routedClassCapOn() )
    {
        (void)insertRoutedActLine( doc, ing );
    }
}

// Step (2): the verb's leading legend comment cut to the class budget's core (`pointerOnly`: to the pointer alone), ending with
// kRoutedLegendPointer. False: no leading comment, or the cut would not shorten it.
inline bool coreRoutedLegend( std::string& doc, bool pointerOnly )
{
    if( !doc.starts_with( "<!--" ) )
    {
        return false;
    }
    const std::size_t end = doc.find( "-->" );
    if( end == std::string::npos )
    {
        return false;
    }
    // the class budget's own cuts, their pointer clause swapped for the routed one (the call that serves THIS answer's full legend)
    const std::string_view legend = std::string_view( doc ).substr( 0, end + 3 );
    std::string            core   = pointerOnly ? forpages::detail::pointerLegend( legend ) : forpages::detail::coreSchema( legend );
    const std::string_view theirs = pointerOnly ? forpages::detail::kFullLegendPointer.substr( 2 ) : forpages::detail::kFullLegendPointer;
    if( const std::size_t at = core.find( theirs ); at != std::string::npos )
    {
        core.replace( at, theirs.size(), pointerOnly ? kRoutedLegendPointer.substr( 2 ) : kRoutedLegendPointer );
    }
    if( core.size() >= end + 3 )
    {
        return false;
    }
    doc.replace( 0, end + 3, core );
    return true;
}

// THE RULE (header): `doc`, the routed answer as it would be written, held to `cap` bytes. False: it cannot be — the caller does not
// route. `cap` 0 (the class budget does not apply, or the switch is off): true, `doc` untouched.
inline bool holdRoutedToClassCap( std::string& doc, const IngestResult& ing, std::size_t cap )
{
    if( cap == 0 || !routedClassCapOn() )
    {
        return true;
    }
    (void)insertRoutedActLine( doc, ing );
    for( const bool pointerOnly : { false, true } )
    {
        if( doc.size() > cap )
        {
            (void)coreRoutedLegend( doc, pointerOnly );
        }
    }
    return doc.size() <= cap;
}

}   // namespace rw::routedcap
