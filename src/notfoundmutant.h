#pragma once

// notfoundmutant.h — NOTFOUND-EXTERNAL's test hook, one switch for both halves (test/notfoundexternalcheck.sh [M] arms):
// RIPWIRE_TEST_NOTFOUND_MUTANT names ONE deliberate defect so the gate shows, on the real binary, that each arm can fail. Unset
// (every ordinary run): None. Its own header because both halves need it and they sit on opposite sides of crossref.h.

#include "infra/tablelookup.h"   // envChoice

#include <cstdint>
#include <string_view>

namespace rw
{

enum class NotFoundMutant : std::uint8_t
{
    None,
    NoExternal,   // the external check answers nothing (test/notfoundexternalcheck.sh [M-noexternal])
    ProbeClean,   // the clean-tree record is never served (crossref.h worktreeRenameOf; [M-probeclean])
};
inline constexpr std::string_view kNotFoundMutantNames[] = { "noexternal", "probeclean" };   // the enum's order after None
inline NotFoundMutant notFoundMutant() { return NotFoundMutant( envChoice( "RIPWIRE_TEST_NOTFOUND_MUTANT", kNotFoundMutantNames ) ); }

}   // namespace rw
