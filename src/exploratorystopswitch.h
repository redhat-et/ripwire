// exploratorystopswitch.h — THE SWITCH of EXPLORATORY-STOP (0.7.1 terminality chain; lookupstop.h holds the page, beside S4's
// lookup rows). Its own small header because cli.h decides with it (the --exploratory-stop= flag's closed set) and must stay light,
// and because the coverage clause's public text is shared by the stop page (lookupstop.h) and the impact verb's covered_d= (the
// verb prints the depth only when the switch is on, verbs_navigate.h).
#pragma once

#include "infra/flagswitch.h"   // flagOverEnvOn — the flag-over-env rule every default-ON switch shares

#include <string_view>

namespace rw::exploratorystop
{

inline constexpr std::string_view kOn  = "on";
inline constexpr std::string_view kOff = "off";

// THE PUBLIC TEXT (owner approval: the PR lists every string). The subject (of=) and the counts are spliced in as printed.
//   whole reach:  stop="covered: every function that reaches SYM in the indexed call graph is listed, with its file. Read a listed
//                 file for a body; nothing further to search."
//   every file:   stop="covered: every file with a function that reaches SYM in the indexed call graph is listed (N files). Read a
//                 listed file for a body; nothing further to search."   (the symbol window is cut, the file rollup is not)
//   depth band:   stop="covered to d=K: every file within d=K of SYM in the indexed call graph is listed (F of N files); files_next=
//                 lists the deeper ones."   (d= is the rollup's own fewest-hops attribute, so the clause needs no plural)
inline constexpr std::string_view kWholePrefix = "covered: every function that reaches ";
inline constexpr std::string_view kWholeSuffix = " in the indexed call graph is listed, with its file. Read a listed file for a body; nothing further to search.";
inline constexpr std::string_view kFilesPrefix = "covered: every file with a function that reaches ";   // + SYM
inline constexpr std::string_view kFilesListed = " in the indexed call graph is listed (";                    // + N
inline constexpr std::string_view kFilesSuffix = " files). Read a listed file for a body; nothing further to search.";
inline constexpr std::string_view kBandPrefix  = "covered to d=";      // + K
inline constexpr std::string_view kBandWithin  = ": every file within d=";   // + K
inline constexpr std::string_view kBandOf      = " of ";               // + SYM
inline constexpr std::string_view kBandListed  = " in the indexed call graph is listed (";   // + F " of " N
inline constexpr std::string_view kBandSuffix  = " files); files_next= lists the deeper ones.";
// The legend readings (compactlegend.h, the impact schema's rows).
inline constexpr std::string_view kStopReading =
    "stop=: what this page provably covers (every reaching function, every reaching file, or every file within d=K); search only past it";
inline constexpr std::string_view kCoveredReading =
    "files covered_d=K: every file the reach set holds within K call hops is an rf row here (rows run d= ascending)";
// The full legend's clause (verbs_navigate.h emitImpactLegend), exactly when <files> carries covered_d=.
inline constexpr std::string_view kCoveredLegend =
    "covered_d=K: every file the reach set holds within K call hops is an rf row here (rows run d= ascending). ";

// `spec` is --exploratory-stop= as typed: "on" or "off" decide, whatever the environment says (FLAG OVER ENV, both ways; a score
// harness strips RIPWIRE_* and keeps argv). Empty — the flag was not typed — leaves it to RIPWIRE_EXPLORATORY_STOP ("0" = off), else on.
[[nodiscard]] inline bool exploratoryStopOn( std::string_view spec = {} ) noexcept
{
    return flagOverEnvOn( spec, kOn, "RIPWIRE_EXPLORATORY_STOP" );
}

}   // namespace rw::exploratorystop
