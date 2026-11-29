// answergradeswitch.h — THE SWITCH of the report-only answer grade (answergrade.h is the grade). Its own small header because two
// places decide with it and neither may include the other's weight: cli.h (the --answer-grade= flag's closed set) and verbs_for.h
// through answergrade.h (the grader, which reads the index).
#pragma once

#include <cstdlib>
#include <string>
#include <string_view>

namespace rw::answergrade
{

inline constexpr std::string_view kOn  = "on";
inline constexpr std::string_view kOff = "off";

// `spec` is --answer-grade= as typed: "on" or "off" decide, whatever the environment says (the flag is the more specific ask, so
// FLAG OVER ENV, both ways; a score harness strips RIPWIRE_* and keeps argv). Empty — the flag was not typed — leaves it to
// RIPWIRE_ANSWER_GRADE ("0" = off), else on.
[[nodiscard]] inline bool answerGradeOn( std::string_view spec = {} ) noexcept
{
    if( !spec.empty() )
    {
        return spec == kOn;
    }
    const char* const env = std::getenv( "RIPWIRE_ANSWER_GRADE" );
    return env == nullptr || std::string_view( env ) != "0";
}

// What the grade decided for one answer, computed where its blocks render and applied to the page as SERVED (verbs_for.h
// applyAnswerGrade, after paging): the page plan, the core legend and every row are then the answer's without the grade, so the
// grade cannot move a row or shed a clause. Carried in ForAnswerLedger (forbudgetfit.h) beside θ11's question sites, the same
// after-paging channel. Empty strings: nothing to add.
struct AnswerGradeMarks
{
    std::string callers;     // ` set=… why=… unproven=…` for the <callers> hop's open tag
    std::string sigs;        // the name-exact route's <sigs> head
    std::string reexports;   // the <reexports> chain
    std::string root;        // ` class="where-defined"` [answer="defs" grade=…] for the <ctx> root
    std::string clauses;     // the legend clauses that define the above, in the answer's dialect
};

}   // namespace rw::answergrade
