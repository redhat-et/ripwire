// forskeletonswitch.h — THE SWITCH of the `--for` orient skeleton (card ORIENT-SKELETON; forskeleton.h is the page). Its own small
// header because cli.h validates the --skeleton= flag's closed set and must not include the page's weight (it reads the index and
// the call graph through graph.h).
#pragma once

#include <string_view>

#include "infra/flagswitch.h"   // flagOverEnvOn — the flag-over-env rule every default-ON switch shares

namespace rw::skeleton
{

inline constexpr std::string_view kOn  = "on";
inline constexpr std::string_view kOff = "off";

// `spec` is --skeleton= as typed (empty = not typed); RIPWIRE_SKELETON=0 is the kill switch. Default ON (owner rule: a feature ships
// default ON in its own PR).
[[nodiscard]] inline bool skeletonOn( std::string_view spec = {} ) noexcept
{
    return flagOverEnvOn( spec, kOn, "RIPWIRE_SKELETON" );
}

}   // namespace rw::skeleton
