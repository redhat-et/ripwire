// forpagebudgetswitch.h — the SWITCH of the `--for` page budget (SIZE-PAGE; forpages.h is the cut). Its own
// small header, as forqsitesswitch.h is for the question-sites block, because cli.h (--version's pagebudget=) decides with it and must
// not include the page emitter's dependencies.
#pragma once

#include <cstddef>
#include <string_view>

#include "infra/Diagnostics.h"  // VALIDATE — the environment is external input
#include "infra/envnumber.h"    // readEnvNumber — the one environment-number reader every knob shares

namespace rw::pagebudget
{

// THE DEFAULT CAP on everything page 1 of a PAGED default `--for` answer serves (root, rows, legend, question-sites block): TODAY'S
// page 1 — the page 1 the answer is served without the budget (full legend, the default row page) — so budget_bytes= is true of the
// page and no row main serves on page 1 leaves it; the page grows only by the cap's own digits (7500 -> 14468: +1 B). An answer
// served whole is served as main serves it (forpages.h pageAnswer, verbs_for.h serveForPage).
// MEASURED (tmp/orch-1125/size-page, DEV S1/MF1/LD/NL1/GA1, G2 grader; owner bar 11-25 = 0 items lost against main): any share below
// today drops rows main's θ5 refill serves — 95 % lost 4 items on S1+MF1 alone, 80 % 24 over DEV, a fixed 7,500 B 80 on S1.
inline constexpr std::size_t kPageCapPercent = 100;   // % of today's page 1; a cut row is on page 2 (root next=), disclosed by budget_bytes= page= withheld_bytes=

// ON by default (owner 11-25, "ON in one PR"). RIPWIRE_PAGE_BUDGET=0 turns it off: every answer is then byte-identical to the one served
// before the switch existed (test/pagebudgetcheck.sh (O)). Measurement arms: 1-100 = that percent of today's page 1; above 100 = a
// fixed cap in bytes. Any other value, or unset, is the default.
struct PageBudgetKnob
{
    bool        on      = true;
    std::size_t percent = kPageCapPercent;   // of today's page 1; 0 when off or when `bytes` is the cap
    std::size_t bytes   = 0;                    // a fixed cap (arm), 0 = none
};
[[nodiscard]] inline PageBudgetKnob pageBudgetKnob() noexcept
{
    const EnvNumber knob = readEnvNumber( "RIPWIRE_PAGE_BUDGET" );
    if( !knob.set || !VALIDATE( knob.parsed ) )   // external input: a value that is not one number is the default
    {
        return {};
    }
    if( knob.value == 0 )
    {
        return { .on = false, .percent = 0, .bytes = 0 };
    }
    if( knob.value <= 100 )
    {
        return { .on = true, .percent = static_cast<std::size_t>( knob.value ), .bytes = 0 };
    }
    return { .on = true, .percent = 0, .bytes = static_cast<std::size_t>( knob.value ) };
}
[[nodiscard]] inline bool pageBudgetOn() noexcept { return pageBudgetKnob().on; }
// The posture this process serves, as --version discloses it (pagebudget=).
[[nodiscard]] inline std::string_view defaultPageBudgetName() noexcept { return pageBudgetOn() ? "on" : "off"; }

// CLASS-BUDGET (0.7.1 terminality chain; design tmp/orch-1130/class-page/REPORT.txt §1-§2): at the knob's DEFAULT, page 1 of a paged
// default `--for` answer is capped by its QUESTION'S CLASS instead of by today's page 1 — every byte it serves (root, rows, legend, the
// question-sites block) within a lookup cap or an exploratory cap. The class is lookupgate.h lookupClass (a terminal lookup about a
// subject the question names; everything else is exploratory), read from the question's words, so every next= page re-derives it.
// A page over its cap DEGRADES in a fixed order, each step only while it is still over (forpages.h budgetedPlan): (1) the core legend
// leaves page 1 behind kFullLegendPointer, (2) bodies become pointer rows (forbodyptr.h), (3) rows are cut from the end at a row
// boundary onto page 2 (the root's next=). Page 1 never holds a row today's page 1 does not.
// MEASURED (EMULATED on 130 graded DEV rows, the pre-registered pass rule's optimum): lookup 7 KB keeps every item at -56.5 % page-1
// bytes; exploratory 10 KB loses 2 Complete (-35 % bytes); 6-8 KB exploratory loses 7-13 Complete.
inline constexpr std::size_t kLookupCapBytes      = 7000;
inline constexpr std::size_t kExploratoryCapBytes = 10000;

// ON by default (ship-ON rule: the sealed verdict runs on the lane branch). RIPWIRE_CLASS_BUDGET=0 turns it off: every answer is then
// byte-identical to the one served before the class budget existed (test/classbudgetcheck.sh (O)). Any other value, or unset, is on.
// It applies only where the page budget is at its default (an arm or RIPWIRE_PAGE_BUDGET=0 keeps its own meaning).
[[nodiscard]] inline bool classBudgetOn() noexcept
{
    const EnvNumber knob = readEnvNumber( "RIPWIRE_CLASS_BUDGET" );
    return !knob.isZero();
}
// The cap page 1 of `lookup`'s class is held to; 0 when the class budget does not apply (off, or the page budget is not at its default).
[[nodiscard]] inline std::size_t classCapBytes( bool lookup ) noexcept
{
    const PageBudgetKnob knob = pageBudgetKnob();
    const bool atDefault = knob.on && knob.bytes == 0 && knob.percent == kPageCapPercent;
    if( !atDefault || !classBudgetOn() )
    {
        return 0;
    }
    return lookup ? kLookupCapBytes : kExploratoryCapBytes;
}
// The posture this process serves, as --version discloses it (classbudget=): on only where it applies.
[[nodiscard]] inline std::string_view defaultClassBudgetName() noexcept { return classCapBytes( false ) > 0 ? "on" : "off"; }

}   // namespace rw::pagebudget
