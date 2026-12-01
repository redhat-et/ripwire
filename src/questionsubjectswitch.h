// questionsubjectswitch.h — THE SWITCH of the report-only question subject (questionsubject.h is the binder). Its own small header
// because cli.h validates the --qsubject= flag's closed set and must not include the binder's weight (it reads the index through
// graph.h).
#pragma once

#include <string_view>

#include "infra/flagswitch.h"   // flagOverEnvOn — the flag-over-env rule every default-ON switch shares

namespace rw::qsubject
{

inline constexpr std::string_view kOn  = "on";
inline constexpr std::string_view kOff = "off";

// `spec` is --qsubject= as typed: "on" or "off" decide, whatever the environment says (the flag is the more specific ask, so FLAG
// OVER ENV, both ways; a score harness strips RIPWIRE_* and keeps argv). Empty — the flag was not typed — leaves it to
// RIPWIRE_QSUBJECT ("0" = off), else on.
[[nodiscard]] inline bool questionSubjectOn( std::string_view spec = {} ) noexcept
{
    return flagOverEnvOn( spec, kOn, "RIPWIRE_QSUBJECT" );
}

}   // namespace rw::qsubject
