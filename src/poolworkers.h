#pragma once

// poolworkers.h — ONE statement of "how many workers does this pool run?", for every thread pool in the tree.
//
// There are two (the parse pool, src/ingest_parsepool.h, and the resolve pool, src/resolveworker.h) and they want
// the same answer to the same question: one worker per core, unless an environment knob names a whole number in
// 1..max. Each pool's knob exists for its own determinism gate — a one-worker run and a many-worker run of the
// same tree must write the same bytes, and only a run that can pick its worker count can show it — so the number
// may exceed the cores, and a small CI runner still interleaves several workers.
//
// It lives beside the pools rather than under src/infra/ for two reasons: its one stderr line NAMES the tool,
// and infraportcheck keeps the infra layer host-project-neutral; and it is a fact about this tool's own two
// pools rather than a reusable primitive. It lives here rather than inside either pool because the two copies
// of it were a real clone (--clones / the duplication quality kind named them, at 155 tokens): the value a bad
// knob falls back to, the range it accepts, and the one stderr line that refuses it are decisions neither pool
// owns alone, and a second copy is only ever one edit away from disagreeing about them.

#include "infra/envnumber.h"   // rw::readEnvNumber — the knob read itself, which decides nothing about any one knob
#include "infra/emit.h"        // rw::emitTo — the one emitter

#include <algorithm>
#include <thread>

namespace rw
{
// `knob`'s whole number in 1..maxWorkers, else one worker per core. A value that is not a whole number in range
// is refused with ONE stderr line that names the knob and the range, and the pool keeps one per core — a refusal,
// never a silent clamp, because a knob that quietly means something else is worse than a knob that says no.
inline unsigned poolWorkersFromEnv( const char* knob, unsigned maxWorkers )
{
    const unsigned perCore = std::max( std::thread::hardware_concurrency(), 1u );
    const EnvNumber asked  = readEnvNumber( knob );
    if( !asked.set || asked.text.empty() )
    {
        return perCore;
    }
    if( VALIDATE( asked.parsed && asked.value >= 1 && asked.value <= maxWorkers, "a pool worker count is a whole number in range" ) )
    {
        return unsigned( asked.value );
    }
    rw::emitTo( stderr, "ripwire: ignoring {}=\"{}\" (not a whole number in 1..{}) — one worker per core\n", knob, asked.text, maxWorkers );
    return perCore;
}
}   // namespace rw
