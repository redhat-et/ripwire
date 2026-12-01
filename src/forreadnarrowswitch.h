// forreadnarrowswitch.h — the SWITCH of READ-NARROW-A (lane READ-NARROW-A, 0.7.1): a sigs pointer row <t> keeps the line range of the
// <d> row it replaced, so a reader can Read that range instead of the whole file. Its own small header, as fortinyshapeswitch.h is for
// the tiny shape, because forfilesyms.h (which LOGS the ranges) and forreadnarrow.h (which WRITES them) both read it.
//
// WHY (tmp/orch-1129/read-narrow/RESULT.md, shape (a)): the SIBLING-DEMOTE / DECL-TWIN / ONE-SIDE-REACH pointers dropped the l= e= of
// their source row, so a pointer named a symbol and its file but no lines. MEASURED on the T1 R+D sessions (45 answers): +5,282 B of
// page-1 bytes (+0.7 %), 11 follow-up Reads narrowable; PRICED net -110,860 tokens P-cached / -765,868 P-flat at full adoption,
// still net negative (-5.5K / -40K) at the measured 11.5 % lift. Gate: test/readnarrowacheck.sh.
//
// DECORATIONS NEVER DISPLACE CONTENT (orch 11-30, after the first build lost 2 graded items): written into the pointer rows as they
// were made, the ranges were bytes every later stage (the page plan, the page budget, the token fit) counted, so a page-1 budget cut
// 23 KB of other rows over the dev sets to fit 21 KB of ranges. So the pointer row is made exactly as with the switch off and its
// range only LOGGED here; the answer is planned, cut and priced as the switched-off one, and forreadnarrow.h adds the logged ranges to
// the finished page while it stays within its stated ceiling.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "infra/envnumber.h"   // readEnvNumber — the one environment-number reader every knob shares

namespace rw::readnarrow
{

// ON by default (ship-ON rule). RIPWIRE_READ_NARROW_A=0 turns it off: every answer is then byte-identical to the one served before the
// ranges existed (test/readnarrowacheck.sh (O)). Any other value, or unset, leaves it on.
[[nodiscard]] inline bool readNarrowAOn() noexcept { return !readEnvNumber( "RIPWIRE_READ_NARROW_A" ).isZero(); }

// One pointer row's range as tailPointerText made the row: p= and sym= as the row spells them (escaped attribute values).
struct LoggedRange
{
    std::string p, sym, line, endLine;
};
// The ranges of the pointer rows made since the last reset, on this thread (the render and the page that serves it run on one
// thread; an MCP call resets it first, so a range never outlives the answer that made it).
[[nodiscard]] inline std::vector<LoggedRange>& rangeLog() noexcept
{
    thread_local std::vector<LoggedRange> log;
    return log;
}
inline void logRange( std::string_view p, std::string_view sym, std::string_view line, std::string_view endLine )
{
    rangeLog().push_back( { std::string( p ), std::string( sym ), std::string( line ), std::string( endLine ) } );
}
inline void resetRangeLog() noexcept { rangeLog().clear(); }

}   // namespace rw::readnarrow
