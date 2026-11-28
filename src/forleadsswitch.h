// forleadsswitch.h — the SWITCH of PAGE1-LEADS (forleads.h is the move). Its own small header, as foractlineswitch.h is for the
// act line and forrowsform.h is for ROWLINES, because cli.h (--version's leads=) decides with it and must not include the
// encoder's dependencies.
#pragma once

#include <cstdlib>
#include <string_view>

namespace rw::leads
{

// RIPWIRE_NO_LEADS (any value) turns the lead lift off: the A/B handle (the RIPWIRE_NO_SIGX / RIPWIRE_NO_ACTLINE precedent).
// Default ON, with the kill switch, per the owner's 2026-11-25 rule for a measured default.
[[nodiscard]] inline bool leadsOn() noexcept { return std::getenv( "RIPWIRE_NO_LEADS" ) == nullptr; }
// The posture this process serves, as --version discloses it (leads=).
[[nodiscard]] inline std::string_view defaultLeadsName() noexcept { return leadsOn() ? "on" : "off"; }

}   // namespace rw::leads
