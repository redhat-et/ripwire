// questionsubjectswitch.h — THE SWITCH of the report-only question subject (questionsubject.h is the binder). Its own small header
// because cli.h validates the --qsubject= flag's closed set and must not include the binder's weight (it reads the index through
// graph.h).
#pragma once

#include <cstdlib>
#include <string_view>

namespace rw::qsubject
{

inline constexpr std::string_view kOn  = "on";
inline constexpr std::string_view kOff = "off";

// `spec` is --qsubject= as typed: "on" or "off" decide, whatever the environment says (the flag is the more specific ask, so FLAG
// OVER ENV, both ways; a score harness strips RIPWIRE_* and keeps argv). Empty — the flag was not typed — leaves it to
// RIPWIRE_QSUBJECT ("0" = off), else on.
[[nodiscard]] inline bool questionSubjectOn( std::string_view spec = {} ) noexcept
{
    if( !spec.empty() )
    {
        return spec == kOn;
    }
    const char* const env = std::getenv( "RIPWIRE_QSUBJECT" );
    return env == nullptr || std::string_view( env ) != "0";
}

}   // namespace rw::qsubject
