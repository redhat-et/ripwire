// defsigswitch.h — THE SWITCH of S6 SIG-ON-DEFS (0.7.1 terminality chain, STAGE0 §5): a signature line on the defs verb's rows and
// on the where-defined tiny page's named definitions. Its own small header because two places decide with it: cli.h (the
// --def-sigs= flag's closed set) and the two emitters (verbs_navigate.h runDefs, fortinyshape.h tinyAnswer).
//
// WHY. On the L4 waves the where-defined follow-on was the signature: 7 of 18 sessions Read the printed row to see it (STAGE0 §3
// finding 3). The row named where the definition is and not what it takes; one line of signature (≈ 60-100 B) answers that.
//
// THE CAP. A signature line is cleanSig's whitespace-folded text up to its body, cut at kDefSigMaxBytes with an ellipsis, so the
// band is at most ≈ +100 B a row (the card's band).
#pragma once

#include "infra/flagswitch.h"   // flagOverEnvOn — the flag-over-env rule every default-ON switch shares

#include <cstddef>
#include <string_view>

namespace rw::defsig
{

inline constexpr std::string_view kOn  = "on";
inline constexpr std::string_view kOff = "off";

// A signature line longer than this is cut, codepoint-safe, with a trailing ellipsis (truncateUtf8WithEllipsis).
inline constexpr std::size_t kDefSigMaxBytes = 90;

// `spec` is --def-sigs= as typed: "on" or "off" decide, whatever the environment says (FLAG OVER ENV, both ways; a score harness
// strips RIPWIRE_* and keeps argv). Empty — the flag was not typed — leaves it to RIPWIRE_DEF_SIGS ("0" = off), else on.
[[nodiscard]] inline bool defSigsOn( std::string_view spec = {} ) noexcept
{
    return flagOverEnvOn( spec, kOn, "RIPWIRE_DEF_SIGS" );
}

}   // namespace rw::defsig
