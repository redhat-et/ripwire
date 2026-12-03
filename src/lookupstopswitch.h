// lookupstopswitch.h — THE SWITCH of S4 STOP-PAGE (0.7.1 terminality chain, STAGE0 §5; lookupstop.h is the page). Its own small
// header because cli.h decides with it (the --lookup-stop= flag's closed set) and must stay light, and because the stop clause's
// public text is shared by the verbs' stop page (lookupstop.h) and the tiny page's lookup form (fortinyshape.h).
#pragma once

#include "infra/flagswitch.h"   // flagOverEnvOn — the flag-over-env rule every default-ON switch shares

#include <string_view>

namespace rw::lookupstop
{

inline constexpr std::string_view kOn  = "on";
inline constexpr std::string_view kOff = "off";

// THE PUBLIC TEXT (owner-approved strings; the subject is spliced between prefix and suffix as the answer printed it, escaped).
inline constexpr std::string_view kDefsStopPrefix    = "exact: every definition of ";
inline constexpr std::string_view kDefsStopSuffix    = " in the indexed tree, with its lines. Nothing more to find.";
inline constexpr std::string_view kCallersStopPrefix = "exact: every caller of ";
inline constexpr std::string_view kCallersStopSuffix = " in the indexed tree; call lines listed.";
inline constexpr std::string_view kGrepStop          = "complete: every occurrence in the indexed tree.";
// The legend reading of stop= (compactlegend.h, one row per verb schema; the tiny page carries it in its own clause).
inline constexpr std::string_view kStopReading =
    "stop=: the set is exact; a further search finds nothing more";

// `spec` is --lookup-stop= as typed: "on" or "off" decide, whatever the environment says (FLAG OVER ENV, both ways; a score harness
// strips RIPWIRE_* and keeps argv). Empty — the flag was not typed — leaves it to RIPWIRE_LOOKUP_STOP ("0" = off), else on.
[[nodiscard]] inline bool lookupStopOn( std::string_view spec = {} ) noexcept
{
    return flagOverEnvOn( spec, kOn, "RIPWIRE_LOOKUP_STOP" );
}

}   // namespace rw::lookupstop
