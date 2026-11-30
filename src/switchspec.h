// switchspec.h — the one decision of a default-on report switch typed as --NAME=on|off with a RIPWIRE_* kill variable beside it
// (answergradeswitch.h --answer-grade=, defsigswitch.h --def-sigs=). Its own header because each switch header is included by cli.h
// and must stay this light.
#pragma once

#include <cstdlib>
#include <string_view>

namespace rw
{

// `spec` is the flag as typed: "on" or "off" decide, whatever the environment says (the flag is the more specific ask, so FLAG OVER
// ENV, both ways; a score harness strips RIPWIRE_* and keeps argv). Empty — the flag was not typed — leaves it to `envVar` ("0" =
// off), else on.
[[nodiscard]] inline bool flagOverEnvOn( std::string_view spec, const char* envVar ) noexcept
{
    if( !spec.empty() )
    {
        return spec == "on";
    }
    const char* const env = std::getenv( envVar );
    return env == nullptr || std::string_view( env ) != "0";
}

}   // namespace rw
