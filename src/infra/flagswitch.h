// flagswitch.h — the switch of a default-ON feature that has both a closed `--NAME=on|off` flag and an environment kill switch (`<PREFIX>_NAME=0`)
// (ORIENT-SKELETON's forskeletonswitch.h, S6 SIG-ON-DEFS's defsigswitch.h, S4 STOP-PAGE's lookupstopswitch.h,
// EXPLORATORY-STOP's exploratorystopswitch.h; QSUBJECT's three-posture on|report|off switch and ANSWER-GRADE's, which also
// reads "off", decide on their own).
// The rule lives here once: the flag as typed decides,
// whatever the environment says (the flag is the more specific ask, so FLAG OVER ENV, both ways; a score harness strips the tool's environment
// variables and keeps argv); an untyped flag leaves it to the variable, where exactly "0" is off and anything else, or no variable, is on.
#pragma once

#include <cstdlib>   // std::getenv
#include <string_view>

namespace rw
{

[[nodiscard]] inline bool flagOverEnvOn( std::string_view spec, std::string_view on, const char* envName ) noexcept
{
    if( !spec.empty() )
    {
        return spec == on;
    }
    const char* const env = std::getenv( envName );
    return env == nullptr || std::string_view( env ) != "0";
}

}   // namespace rw
