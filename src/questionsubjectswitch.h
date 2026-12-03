// questionsubjectswitch.h — THE SWITCH of the question subject (questionsubject.h is the binder). Its own small header because cli.h
// validates the --qsubject= flag's closed set and must not include the binder's weight (it reads the index through graph.h).
//
// THREE POSTURES. on (the default): the subject is reported (subject= on page 1, card S1) AND the route reads it (card S2
// SUBJECT-ROUTE: verbs_forroute.h routeDecisionFor). report: reported only, the route reads the question as rule E did before S2
// (S2's kill switch, and the OFF arm of its gate). off: neither, every byte as before S1.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <string_view>

namespace rw::qsubject
{

inline constexpr std::string_view kOn     = "on";
inline constexpr std::string_view kReport = "report";
inline constexpr std::string_view kOff    = "off";

enum class SubjectMode : std::uint8_t
{
    Off,      // no subject= and no subject route
    Report,   // subject= only (card S1)
    On,       // subject= and the route reads the subject (card S2)
};

// The --qsubject= value typed on the command line (empty: not typed), recorded once by cli.h after it validated the value. A reader
// that sees no Config (forreexport.h relativeSpecNameFirst, under the --for page its caller renders) reads the posture through
// subjectMode() with no spec, and so still takes the flag over the environment.
[[nodiscard]] inline std::string_view& typedSpec() noexcept
{
    static std::string_view spec;
    return spec;
}

// `spec` is --qsubject= as typed: on, report or off decide, whatever the environment says (the flag is the more specific ask, so FLAG
// OVER ENV, every way; a score harness strips RIPWIRE_* and keeps argv). Empty: the flag typed on the command line (typedSpec), else
// RIPWIRE_QSUBJECT: "0" or "off" = off, "report" = report, anything else or unset = on.
[[nodiscard]] inline SubjectMode subjectMode( std::string_view spec = {} ) noexcept
{
    spec = spec.empty() ? typedSpec() : spec;
    if( spec.empty() )
    {
        const char* const env = std::getenv( "RIPWIRE_QSUBJECT" );
        spec = env == nullptr ? kOn : std::string_view( env );
        spec = spec == "0" ? kOff : spec;
    }
    return spec == kOff ? SubjectMode::Off : spec == kReport ? SubjectMode::Report : SubjectMode::On;
}

// The subject is reported (subject= and its clause): on or report.
[[nodiscard]] inline bool questionSubjectOn( std::string_view spec = {} ) noexcept { return subjectMode( spec ) != SubjectMode::Off; }
// The route reads the subject (card S2): on only.
[[nodiscard]] inline bool subjectRouteOn( std::string_view spec = {} ) noexcept { return subjectMode( spec ) == SubjectMode::On; }

}   // namespace rw::qsubject
