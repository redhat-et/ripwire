// impactptrswitch.h — IMPACT-POINTER-TAIL (VERB-CAP-071): on a CUT --impact symbol window, the first kImpactFullRows rows stay
// full <s> rows and the rest of the window becomes one pointer row per file, <t p=FILE sym=name:L,name:L/>, naming every row it
// replaces. Its own small header (the forpagebudgetswitch.h pattern) so the switch and the rule read in one place.
//
// WHY. On a cut window (40 of reaches= rows) the <s> rows are ~45 % of an impact page's bytes, and the far rows (d=2+, tests) carry
// the same per-row attributes as the direct callers. A plain row cut to 20 is NOT safe: rows 21-40 named a file that neither rows
// 1-20 nor the <files> rollup names on 20 of 70 measured pages (tmp/orch-1204/verb-cap logs/emul-impact.txt), routed gold rows
// among them. A pointer row per file keeps every file AND every function name of the window on page 1 (gate impactptrcheck (N)):
// measured -15 % of impact bytes on 60 dev-repo pages. What the pointer rows do not carry is the per-row d=/tested=/test=/via=/
// of_def=/anchor= of rows 11-40; --limit=N (or all_next=) serves every row full.
//
// WHERE IT APPLIES. The XML answer only (JSON and columnar are machine forms and keep every row), only when the window is cut
// (fewer rows than reaches=), and only when no --limit was spelled (a spelled --limit asks for that many full rows). An uncut
// answer is byte-identical, so the stop page that rests on the whole reach ("covered: every function ...") never moves; the cut
// window's stop= rests on the <files> rollup, which this does not touch (lookupstop.h impactClause). The MCP `impact` twin
// (mcpverbs.h) follows the same rule through the same renderer (impactptrrows.h), so the two surfaces keep one legend and one row set.
#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "infra/flagswitch.h"   // flagOverEnvOn — the env kill switch every default-ON switch shares

namespace rw::impactptr
{

inline constexpr std::size_t kImpactFullRows = 10;   // the direct callers first (graph.h orderImpactRows: depth, production, rank)

// THE PUBLIC TEXT (owner approval: tmp/orch-1204/verb-cap-build/WORDING.md). The compact schema's row (compactlegend.h) and the full
// legend's clause (verbs_navigate.h emitImpactLegend), each exactly when a <t> row rides.
inline constexpr std::string_view kPointerRowReading =
    "<t p= sym=>: the cut window's rows past the first 10, one per file: sym= names each function there as name:L, without its row "
    "attributes (limit= serves them as s rows)";
inline constexpr std::string_view kPointerRowLegend =
    "<t p= sym=>: past the first 10 rows of a cut window, one row per file (files in the order of their first row): sym= names every "
    "such function in that file as name:L; their d=/tested=/test=/via=/of_def= are not printed (limit=N or all_next= serves every row "
    "as an s row). ";

// ON by default; RIPWIRE_IMPACT_PTR=0 serves every row full, byte-identical to before (test/impactptrcheck.sh (O)).
[[nodiscard]] inline bool impactPtrOn() noexcept
{
    return flagOverEnvOn( {}, "on", "RIPWIRE_IMPACT_PTR" );
}

// The end of the FULL rows of the window [begin, end) over `total` rows: `end` (every row full) unless the switch is on, no --limit
// was spelled (`pageLimit` <= 0) and the window is cut; then kImpactFullRows past `begin`.
[[nodiscard]] inline std::size_t fullRowsEnd( std::size_t begin, std::size_t end, std::size_t total, int pageLimit, bool xml ) noexcept
{
    const bool cut = end - begin < total;
    if( !xml || pageLimit > 0 || !cut || !impactPtrOn() )
    {
        return end;
    }
    return std::min( end, begin + kImpactFullRows );
}

}   // namespace rw::impactptr
