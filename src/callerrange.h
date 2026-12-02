#pragma once
// CALLER-RANGE (owner 2026-12-01: "most editing does not happen where the symbol is defined"). An edit usually lands at a USE site
// of X — inside some other function that calls or names X — and Claude Code reads a file before it edits it, so the cheapest
// pre-edit Read is a ranged Read of exactly the enclosing function. A --callers row printed only the caller's START line (p=file:L)
// and a --uses row only the site line and in_id=, so that Read had no end to stop at (READ-NARROW Q-EDIT-b, 2026-11-29: of 130
// edit-serving pre-edit Reads, only 54 hit a symbol the answer gave a range for).
//
// The two attributes, in the house vocabulary (the --for sigs row's e=, the act line's P:L-E):
//   --callers  <s … p="F:L" e="E" …/>         e= the caller's last line, body-inclusive: L..E is one ranged Read
//   --uses     <u … in_id="…" in_at="L-E" …/>  the in_id= symbol's name line to its last line, on ITS FIRST ROW of the page only
//                                              (a function with three sites prints its range once; the later rows name it by in_id=)
// The end is serialize.h's defEndLine — the same value a --for row's e= prints — read off the file's current bytes. It is ABSENT
// whenever the extent is not known (a module-scope owner, a doc or config row, an extent_suspect span, a file that no longer holds
// the span): never 0 and never a guess. The start is the symbol's name line (the l= / p= convention), so a return type or a decorator
// above it is outside the range, as the e= legend already says.
//
// Scope (CLI first, owner 11-27): the --callers and --uses XML rows of the CLI. The --json / --format=columnar dialects, the MCP
// twins, the --for caller-hop block (forcallerhop.h), --pack-task's caller rows and --safe-delete each write their rows through
// their own emitter and are unchanged. The C2 callers byte band (callhierarchy.h callersByteBand) does not charge e=: it is ONE
// estimate shared with the MCP calledBy rows, so both surfaces cut a list at the same row; charging e= would page some CLI answers
// earlier than MCP. The band's own comment already reads it as "at or a little below the bytes printed".
// Kill switch: RIPWIRE_NO_CALLER_RANGE=1 prints both verbs exactly as before. Gate: test/callerrangecheck.sh.

#include "model.h"
#include "serialize.h"    // defEndLine, mayCarryEndLine — the --for e= rule, reused verbatim
#include "sourcelines.h"  // SourceLines, sourceLinesOf — each file read once per answer (shared with forbodyptr.h)

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

[[nodiscard]] inline bool callerRangeOn() noexcept
{
    return std::getenv( "RIPWIRE_NO_CALLER_RANGE" ) == nullptr;
}

// The end lines of the symbols one answer prints, each file read once (a callers or uses page names a handful of files). A symbol
// that cannot carry an end (mayCarryEndLine) costs no read at all.
class DefEndLines
{
public:
    explicit DefEndLines( const IngestResult& ing ) : ing_( ing ) {}

    // The 1-based last line of `id`, or 0 = unknown (kNoNode, not a code definition with a trusted span, an unreadable file).
    [[nodiscard]] std::uint32_t of( NodeId id )
    {
        if( id == kNoNode || id >= ing_.symbols.size() || !mayCarryEndLine( ing_.symbols[ id ] ) )
        {
            return 0;
        }
        const Symbol& s = ing_.symbols[ id ];
        const SourceLines& f = sourceLinesOf( files_, ing_, s.fileId );
        return f.ok ? defEndLine( s, f.breaks, f.bytes.size() ) : 0u;
    }

private:
    const IngestResult&      ing_;
    std::vector<SourceLines> files_;
};

// ` e="E"` for a caller row, "" when the end is unknown (0).
[[nodiscard]] inline std::string callerEndAttrXml( std::uint32_t endLine )
{
    return endLine == 0 ? std::string() : std::format( " e=\"{}\"", endLine );
}

// ` in_at="L-E"` for a use row's enclosing symbol, "" when its end is unknown (0).
[[nodiscard]] inline std::string useEnclosingRangeAttrXml( std::uint32_t line, std::uint32_t endLine )
{
    return endLine == 0 ? std::string() : std::format( " in_at=\"{}-{}\"", line, endLine );
}

// The legend clauses, present-only (exactly when a row on the answer carries the attribute), one wording for the default and the
// compact legend. Each says what absence means; the gate (R5) matches their opening words.
inline constexpr std::string_view kCallerEndLegend =
    "e= on a caller row: its last line, body-inclusive, so p= to e= is one ranged Read; absent=unknown, never 0. ";
inline constexpr std::string_view kUseEnclosingRangeLegend =
    "in_at=L-E on a use row: in_id='s name line to last line, on its first row of the page only; absent=unknown, never 0. ";

// --callers: the last line of each caller row on the page (rows[i] → [i]; 0 = unknown), or nothing when the attribute is off (the
// kill switch, or a dialect that does not print it). Computed before the legend, which defines e= only when a row carries it.
[[nodiscard]] inline std::vector<std::uint32_t> callerEndLines( const IngestResult& ing, std::span<const NodeId> rows, bool on )
{
    std::vector<std::uint32_t> ends;
    if( !on )
    {
        return ends;
    }
    DefEndLines lines( ing );
    ends.reserve( rows.size() );
    for( const NodeId id : rows )
    {
        ends.push_back( lines.of( id ) );
    }
    return ends;
}
// Row `i`'s ` e="E"`: "" when the attribute is off or the end is unknown.
[[nodiscard]] inline std::string callerEndAttrXmlAt( const std::vector<std::uint32_t>& ends, std::size_t i )
{
    return i < ends.size() ? callerEndAttrXml( ends[ i ] ) : std::string();
}
[[nodiscard]] inline std::string_view callerEndLegend( const std::vector<std::uint32_t>& ends ) noexcept
{
    return std::ranges::any_of( ends, []( std::uint32_t e ) { return e != 0; } ) ? kCallerEndLegend : std::string_view();
}

// --uses: each page row's ` in_at="L-E"` (sites[begin..end) → [0..end-begin)), set on the FIRST row of each enclosing symbol on the
// page and "" on its later rows, on a site outside any symbol (from = kNoNode) and on one whose enclosing extent is unknown. A page
// is self-contained: a symbol whose first site was on an earlier page carries its range again here. Nothing when off.
template<class Sites>
[[nodiscard]] std::vector<std::string> useEnclosingRangeAttrs( const IngestResult& ing, const Sites& sites, std::size_t begin, std::size_t end, bool on )
{
    std::vector<std::string> attrs;
    if( !on || begin >= end )
    {
        return attrs;
    }
    DefEndLines          lines( ing );
    std::vector<NodeId>  seen;   // the enclosing symbols already given their range on this page
    attrs.resize( end - begin );
    for( std::size_t i = begin; i < end; ++i )
    {
        const NodeId from = sites[ i ].from;
        if( from == kNoNode || sites[ i ].in.empty() || std::ranges::find( seen, from ) != seen.end() )
        {
            continue;
        }
        seen.push_back( from );
        attrs[ i - begin ] = useEnclosingRangeAttrXml( ing.symbols[ from ].line, lines.of( from ) );
    }
    return attrs;
}
[[nodiscard]] inline std::string_view useEnclosingRangeLegend( const std::vector<std::string>& attrs ) noexcept
{
    return std::ranges::any_of( attrs, []( const std::string& a ) { return !a.empty(); } ) ? kUseEnclosingRangeLegend : std::string_view();
}
// MCP find_symbol / find_referencing_symbols: a calledBy row's ,"e":E key — the CLI callers row's e= (mcpattrparitycheck) — "" when
// `ends` is null (off, or a calls row) or the end is unknown; `any` records that one rode, for the e_note key.
[[nodiscard]] inline std::string callerEndKeyJson( DefEndLines* ends, NodeId id, bool& any )
{
    const std::uint32_t e = ends != nullptr ? ends->of( id ) : 0u;
    any                   = any || e != 0;
    return e == 0 ? std::string() : std::format( ",\"e\":{}", e );
}

// Row `i`'s attribute (page-relative), "" when there is none.
[[nodiscard]] inline std::string_view useEnclosingRangeAttrAt( const std::vector<std::string>& attrs, std::size_t i ) noexcept
{
    return i < attrs.size() ? std::string_view( attrs[ i ] ) : std::string_view();
}

}   // namespace rw
