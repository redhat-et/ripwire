// grepfallbackswitch.h — the SWITCH for the regex reading of a 0-hit regex-shaped literal --grep (verbs_grep.h emitGrepReport;
// GREP-WHY + GREP-ZERO-FALLBACK; the answer carries literal_hits="0").
// Its own small header because two places decide with it and neither may include the other: cli.h (the --grep-fallback= flag's
// closed set) and verbs_grep.h (the literal answer that falls back to its regex reading).
#pragma once

#include <cstdlib>
#include <string_view>

namespace rw::grepfallback
{

// `spec` is --grep-fallback= as typed: "on" or "off" decide, whatever the environment says (the flag is the more specific ask, so
// FLAG OVER ENV, both ways); empty — the flag was not typed — leaves it to RIPWIRE_GREP_FALLBACK (0 = off), else on. cli.h
// validateGrepFallbackModifier refuses any other value, and the flag on any run but a literal --grep, before a run.
inline constexpr std::string_view kFallbackOn  = "on";
inline constexpr std::string_view kFallbackOff = "off";
[[nodiscard]] inline bool fallbackOn( std::string_view spec ) noexcept
{
    if( !spec.empty() )
    {
        return spec == kFallbackOn;
    }
    const char* const env = std::getenv( "RIPWIRE_GREP_FALLBACK" );
    return env == nullptr || std::string_view( env ) != "0";
}

}   // namespace rw::grepfallback
