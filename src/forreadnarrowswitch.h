// forreadnarrowswitch.h — the SWITCH of READ-NARROW-A (lane READ-NARROW-A, 0.7.1): a sigs pointer row <t> keeps the line range of the
// <d> row it replaced (forfilesyms.h tailPointerText), so a reader can Read that range instead of the whole file. Its own small
// header, as fortinyshapeswitch.h is for the tiny shape, because forrowlines.h (the line form and its clause) decides with it too.
//
// WHY (tmp/orch-1129/read-narrow/RESULT.md, shape (a)): the SIBLING-DEMOTE / DECL-TWIN / ONE-SIDE-REACH pointers dropped the l= e= of
// their source row, so a pointer named a symbol and its file but no lines. MEASURED on the T1 R+D sessions (45 answers): +5,282 B of
// page-1 bytes (+0.7 %), 11 follow-up Reads narrowable; PRICED net -110,860 tokens P-cached / -765,868 P-flat at full adoption,
// still net negative (-5.5K / -40K) at the measured 11.5 % lift. Gate: test/readnarrowacheck.sh.
#pragma once

#include "infra/envnumber.h"   // readEnvNumber — the one environment-number reader every knob shares

namespace rw::readnarrow
{

// ON by default (ship-ON rule). RIPWIRE_READ_NARROW_A=0 turns it off: every answer is then byte-identical to the one served before the
// ranges existed (test/readnarrowacheck.sh (O)). Any other value, or unset, leaves it on.
[[nodiscard]] inline bool readNarrowAOn() noexcept { return !readEnvNumber( "RIPWIRE_READ_NARROW_A" ).isZero(); }

}   // namespace rw::readnarrow
