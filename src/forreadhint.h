// forreadhint.h — READ-HINT H1 (owner 11-29/12-01: "agents should be able to read just the range/parts of the file they actually care
// about"): the act line's ranges once more, in the exact shape of Claude Code's Read parameters, so the agent's next step is a paste,
// not a computation: <act read="P:L-E,…" Read="P offset=O limit=N|…"/>.
//
// ONE SOURCE. Read= is a pure function of the act line's own read= value (foractline.h readValue, plus the edit form's appended ranges,
// forbodyptr.h appendActRanges): each `P:L-E` item becomes `P offset=O limit=N` with O = max(1, L-3) and N = (E+3) - O + 1, i.e. the
// range with kReadHintMargin lines of context each side. Never computed from anything else, so the two can never disagree; a value
// with an item that does not parse back gets no Read= at all (the act line is then served as it is today).
//
// WHERE AND WHAT IT COSTS. Inside the act element, so it rides exactly as the line does: no page counts the act line (forpages.h
// markActLine, foranswerfirst.h layoutBlocks), so it never costs a page a row and moves no cut; est_tokens= is re-priced by the act
// line's own path (insertActLine's ledger / repriceAdded; the edit form's pricePage). One present-only legend clause (kReadHintClause)
// joins kActClause whenever the attribute is written (a tiny answer copies both).
//
// STAGE 0 (tmp/orch-1201/read-hint/EMUL.md, 357 L4 sessions, PRICED P-llmd): 20 Reads in 19 sessions read wide although an act range
// covered them (70.6K at 100 % adoption); the attribute costs +251 B median per act page (21.0K carried). Break-even adoption 29.7 %,
// net negative at the 11.5 % measured anchor — so it ships OFF, an L4 arm: RIPWIRE_READ_HINT=1 turns it on. Off, every answer is
// byte-identical to one served before this header existed.
// Gate: test/readhintcheck.sh.
#pragma once

#include <charconv>
#include <string>
#include <string_view>
#include <system_error>

#include "infra/envnumber.h"   // readEnvNumber — the one environment-number reader every knob shares

namespace rw::readhint
{

// RIPWIRE_READ_HINT=1 turns Read= on; any other value ("01" too), or unset, leaves every answer as it was: the raw text must be "1".
[[nodiscard]] inline bool readHintOn() noexcept
{
    return readEnvNumber( "RIPWIRE_READ_HINT" ).text == "1";
}

inline constexpr unsigned kReadHintMargin = 3;

inline constexpr std::string_view kReadHintClause =
    "<!-- Read= the act ranges as Claude Code Read parameters, 3 lines of margin each side: one Read per item, not a whole file -->";

// The default --for page 1's core legend (forpages.h pagingActLegend) keeps every act attribute defined: this short form rides
// there exactly when the full legend carries kReadHintClause (found by kReadHintClauseHead).
inline constexpr std::string_view kReadHintClauseHead = "<!-- Read= the act ranges";
inline constexpr std::string_view kCoreReadHintClause = "Read= the act ranges as Read offset= limit= (3 lines margin); ";
static_assert( kReadHintClause.starts_with( kReadHintClauseHead ), "the core form finds the full clause by its head" );

namespace detail
{
[[nodiscard]] inline bool parseLine( std::string_view v, unsigned& out ) noexcept
{
    return !v.empty() && std::from_chars( v.data(), v.data() + v.size(), out ).ec == std::errc() && out > 0;
}
}   // namespace detail

// "P:L-E,P:L-E" (the act line's read= value) -> "P offset=O limit=N|P offset=O limit=N"; "" when any item does not parse back, or
// when a path holds '|' (the item separator: Read= would not split back into its paths; the act line excludes ',' the same way).
[[nodiscard]] inline std::string readParams( std::string_view actValue )
{
    if( actValue.find( '|' ) != std::string_view::npos ) { return {}; }
    std::string out;
    for( std::size_t at = 0; at <= actValue.size(); )
    {
        const std::size_t      next  = std::min( actValue.find( ',', at ), actValue.size() );
        const std::string_view item  = actValue.substr( at, next - at );
        const std::size_t      colon = item.rfind( ':' );
        const std::size_t      dash  = colon == std::string_view::npos ? std::string_view::npos : item.find( '-', colon );
        unsigned               l = 0, e = 0;
        if( dash == std::string_view::npos || colon == 0 || !detail::parseLine( item.substr( colon + 1, dash - colon - 1 ), l )
            || !detail::parseLine( item.substr( dash + 1 ), e ) || e < l )
        {
            return {};
        }
        const unsigned offset = l > kReadHintMargin ? l - kReadHintMargin : 1;
        const unsigned limit  = e + kReadHintMargin - offset + 1;
        out.append( out.empty() ? "" : "|" ).append( item.substr( 0, colon ) );
        out.append( " offset=" ).append( std::to_string( offset ) ).append( " limit=" ).append( std::to_string( limit ) );
        at = next + 1;
    }
    return out;
}

// ` Read="…"` for `actValue` when the switch is on and every item parses; "" otherwise (the act element is then written as before).
[[nodiscard]] inline std::string readAttr( std::string_view actValue )
{
    if( !readHintOn() ) { return {}; }
    const std::string params = readParams( actValue );
    return params.empty() ? std::string() : " Read=\"" + params + "\"";
}

}   // namespace rw::readhint
