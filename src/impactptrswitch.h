// impactptrswitch.h — IMPACT-POINTER-TAIL (VERB-CAP-071): on a CUT --impact symbol window, the first kImpactFullRows rows stay
// full <s> rows and the rest of the window becomes one pointer row per file, <t p=FILE sym=name:L,name:L/>, naming every row it
// replaces. Its own small header (the forpagebudgetswitch.h pattern) so the switch and the rule read in one place.
//
// WHY. On a cut window (40 of reaches= rows) the <s> rows are ~45 % of an impact page's bytes, and the far rows (d=2+, tests) carry
// the same per-row attributes as the direct callers. A plain row cut to 20 is NOT safe: rows 21-40 named a file that neither rows
// 1-20 nor the <files> rollup names on 20 of 70 measured pages (tmp/orch-1204/verb-cap logs/emul-impact.txt), routed gold rows
// among them. A pointer row per file keeps every file AND every function name of the window on page 1 (gate impactptrcheck (N)):
// measured -10.8 % of impact bytes on 60 dev-repo pages (the lane RESULT; -15 % was the stage-0 estimate). What the pointer rows
// do not carry is the per-row d=/tested=/test=/via=/of_def=/anchor= of rows 11-40; the root's rows_next= serves exactly those rows
// as full <s> rows (impactptrrows.h rowsNext). all_next= is NOT that call: it lists the whole reach columnar, without via=/of_def=.
//
// WHERE IT APPLIES. The XML answer only (JSON and columnar are machine forms and keep every row), only when the window is cut
// (fewer rows than reaches=), only when no --limit was spelled (a spelled --limit asks for that many full rows), and only on PAGE 1
// (no --offset). A folded page 1 says shown= and next_offset= of its full rows (kImpactFullRows), so an --offset walk from it — the
// routed --for page's next=, a paging loop — serves rows 11.. as <s> rows: every --offset page is unfolded, exactly as before this
// card, and the walk rebuilds every row (gate impactptrcheck (W); fix round 1 of REV-071, the int-071 suite's offset walks). An uncut
// answer is byte-identical, so the stop page that rests on the whole reach ("covered: every function ...") never moves; the cut
// window's stop= rests on the <files> rollup, which this does not touch (lookupstop.h impactClause). The MCP `impact` twin
// (mcpverbs.h) follows the same rule through the same renderer (impactptrrows.h), so the two surfaces keep one legend and one row set.
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

#include "infra/flagswitch.h"   // flagOverEnvOn — the env kill switch every default-ON switch shares

namespace rw::impactptr
{

inline constexpr std::size_t kImpactFullRows = 10;   // the direct callers first (graph.h orderImpactRows: depth, production, rank)

// THE PUBLIC TEXT (owner approval: tmp/orch-1204/verb-cap-build/WORDING.md). The compact schema's row (compactlegend.h) and the full
// legend's clause (verbs_navigate.h emitImpactLegend, pointerRowLegend below), each exactly when a <t> row rides. The "10" in the
// text is kImpactFullRows: the static_assert keeps the two from drifting apart.
static_assert( kImpactFullRows == 10, "kPointerRowReading / kPointerRowLegend spell kImpactFullRows as \"10\": reword them with it" );
inline constexpr std::string_view kPointerRowReading =
    "<t p= sym=>: the cut window's rows past the first 10, one per file: sym= names each function there as name:L, without its row "
    "attributes";
inline constexpr std::string_view kRowsNextReading = "rows_next=: the call serving the t rows as s rows";
inline constexpr std::string_view kPointerRowLegendHead =
    "<t p= sym=>: past the first 10 rows of a cut window, one row per file (files in the order of their first row): sym= names every "
    "such function in that file as name:L; their d=/tested=/test=/via=/of_def= are not printed (rows_next= serves these rows as s rows";
inline constexpr std::string_view kPointerRowLegendAllNext = "; all_next= lists the whole reach in columnar form, without via=/of_def=";

// The full legend's clause: "" when no <t> row rides (`pointerRows` false); the all_next= half exactly when the root carries it.
[[nodiscard]] inline std::string pointerRowLegend( bool pointerRows, bool allNext )
{
    if( !pointerRows )
    {
        return {};
    }
    std::string out( kPointerRowLegendHead );
    if( allNext )
    {
        out += kPointerRowLegendAllNext;
    }
    out += "). ";
    return out;
}

// ON by default; RIPWIRE_IMPACT_PTR=0 serves every row full, byte-identical to before (test/impactptrcheck.sh (O)).
[[nodiscard]] inline bool impactPtrOn() noexcept
{
    return flagOverEnvOn( {}, "on", "RIPWIRE_IMPACT_PTR" );
}

// The end of the FULL rows of the window [begin, end) over `total` rows: `end` (every row full) unless the switch is on, no --limit
// was spelled (`pageLimit` <= 0), no --offset was spelled (`pageOffset` <= 0: page 1 only) and the window is cut; then
// kImpactFullRows past `begin`. The root's shown= and next_offset= are this end (the full rows), so the next page starts at row 11.
[[nodiscard]] inline std::size_t fullRowsEnd( std::size_t begin, std::size_t end, std::size_t total, int pageLimit, int pageOffset,
                                              bool xml ) noexcept
{
    const bool cut = end - begin < total;
    if( !xml || pageLimit > 0 || pageOffset > 0 || !cut || !impactPtrOn() )
    {
        return end;
    }
    return std::min( end, begin + kImpactFullRows );
}

}   // namespace rw::impactptr
