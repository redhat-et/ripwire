// lookupwidenswitch.h — THE SWITCH of LOOKUP-WIDEN + HOW-NOT-DEFS-ROUTE + DEFS-ROUTE-NOSTOP (owner 12-04; EXPLORE-CAP stage 0 Q3,
// tmp/orch-1204/explore-cap): lookupgate.h's widened lookup class, forroute.h rule 2's multi-part guard and the routed where-defined
// stop's one-part condition (verbs_forroute.h). One change, one switch: the three read the same question guard (forroute.h
// multiPartQuestion), so they ship and switch off together. Its own small header because forroute.h decides with it and lookupgate.h
// includes forroute.h.
#pragma once

#include "infra/envnumber.h"   // readEnvNumber — the one environment-number reader every knob shares

namespace rw::lookupwiden
{

// ON by default (ship-ON rule). RIPWIRE_LOOKUP_WIDEN=0 turns all three off: every answer is then byte-identical to the one served
// before this switch existed (test/lookupwidencheck.sh (O)). Any other value, or unset, leaves them on.
[[nodiscard]] inline bool lookupWidenOn() noexcept
{
    return !readEnvNumber( "RIPWIRE_LOOKUP_WIDEN" ).isZero();
}

}   // namespace rw::lookupwiden
