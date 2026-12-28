#pragma once

// poolworkers.h — ONE statement of "how many workers does this pool run?", for every thread pool in the tree.
//
// There are two (the parse pool, src/ingest_parsepool.h, and the resolve pool, src/resolveworker.h) and they want
// the same answer to the same question:
//
//     workers = max( 1, min( request, work, ceiling, the largest k whose cost fits the room ) )
//     room    = min( the memory guard's line for this phase − the footprint now, the memory the OS has available now )
//
// * request: one worker per core, unless an environment knob names a whole number in 1..max. Each pool's knob exists
//   for its own determinism gate — a one-worker run and a many-worker run of the same tree must write the same bytes,
//   and only a run that can pick its worker count can show it — so the number may exceed the cores, and a small CI
//   runner still interleaves several workers.
// * work: the pool's own floor on useful work (files to parse, references per resolve worker).
// * ceiling: the measured point of diminishing returns (each pool's constant, with its sweep beside it).
// * memory: the pool says what k workers cost (costOf(k), monotone in k: resolve's is linear in the symbol count,
//   the parse pool's is a prefix sum over the largest files it will parse first). The room is the guard's own
//   definition of "how much may this process use" (memguard.h: 65% of RAM or the cgroup's memory.max, or
//   --max-memory) at the line this phase answers to — the parse answers to the parse line, half the limit, because
//   crossing that line is what stops or narrows a parse; resolve answers to the hard limit — less what the process
//   already holds, and never more than the OS says it can hand out NOW (os::mem_available: macOS free + inactive +
//   purgeable, Linux MemAvailable or the cgroup's room, Windows ullAvailPhys). The second term is what makes the
//   default right with no flag on a machine that is already busy. An unknown reading (0) leaves the first term alone,
//   which is the behaviour before the reading existed.
//
// Never zero, never a refusal: the floor is one worker whatever the room says, because sizing a pool must never be
// what stops or fails a run (owner, 12-06). Whether the run may go on is memguard's decision, at its own lines.
//
// It lives beside the pools rather than under src/infra/ for two reasons: its one stderr line NAMES the tool,
// and infraportcheck keeps the infra layer host-project-neutral; and it is a fact about this tool's own two
// pools rather than a reusable primitive. It lives here rather than inside either pool because the two copies
// of it were a real clone (--clones / the duplication quality kind named them, at 155 tokens): the value a bad
// knob falls back to, the range it accepts, and the one stderr line that refuses it are decisions neither pool
// owns alone, and a second copy is only ever one edit away from disagreeing about them.

#include "infra/envnumber.h"   // rw::readEnvNumber — the knob read itself, which decides nothing about any one knob
#include "infra/emit.h"        // rw::emitTo — the one emitter
#include "memguard.h"          // rw::memguard::limits / measuredFootprint — the ONE definition of how much this process may use

#include <algorithm>
#include <cstdint>
#include <optional>
#include <thread>

namespace rw
{
// `knob`'s whole number in 1..maxWorkers as a pin, or nothing when it names no pin: unset and empty read as no
// pin, and a value that is not a whole number in range is refused with ONE stderr line that names the knob, the
// range and what happens instead (`fallback`) — a refusal, never a silent clamp, because a knob that quietly
// means something else is worse than a knob that says no. A caller whose pin bypasses its ceiling and memory
// gates needs this form: the refusal must land on its sized count, not on one worker per core past both.
inline std::optional<unsigned> poolPinFromEnv( const char* knob, unsigned maxWorkers, const char* fallback )
{
    const EnvNumber asked = readEnvNumber( knob );
    if( !asked.set || asked.text.empty() )
    {
        return std::nullopt;
    }
    if( VALIDATE( asked.parsed && asked.value >= 1 && asked.value <= maxWorkers, "a pool worker count is a whole number in range" ) )
    {
        return unsigned( asked.value );
    }
    rw::emitTo( stderr, "ripwire: ignoring {}=\"{}\" (not a whole number in 1..{}) — {}\n", knob, asked.text, maxWorkers, fallback );
    return std::nullopt;
}

// `knob`'s whole number in 1..maxWorkers, else one worker per core (the request choosePoolWorkers then caps by
// ceiling, work and room, so a refused knob cannot fan a pool out past any of them).
inline unsigned poolWorkersFromEnv( const char* knob, unsigned maxWorkers )
{
    return poolPinFromEnv( knob, maxWorkers, "one worker per core" )
        .value_or( std::max( std::thread::hardware_concurrency(), 1u ) );
}

// What a pool may add ON TOP of the footprint already spent. "capped=false" means no memory cap applies at all, which is
// NOT the same as a room of zero bytes.
struct PoolBudget
{
    bool          capped = false;
    std::uint64_t bytes  = 0;
};

// which memguard line a phase answers to
enum class PoolLine : std::uint8_t
{
    Parse,   // half the limit: crossing it stops (or, under an explicit target, narrows) the parse
    Hard,    // the limit itself, read between phases
};

// The memory the OS can hand out now, or 0 when unknown. RIPWIRE_TEST_MEM_AVAILABLE_MB=<MiB> replaces the reading (=0 reads
// as unknown), so a gate can drive the count down on a machine with memory to spare, with no flag, exactly as
// RIPWIRE_RESOLVE_MEMORY_MB exists for resolveworkercheck (H).
inline std::uint64_t poolMemAvailable()
{
    // a MiB count past UINT64_MAX / kMiB would wrap to a tiny byte count: read the OS instead
    if( const EnvNumber asked = readEnvNumber( "RIPWIRE_TEST_MEM_AVAILABLE_MB" ); asked.set && asked.parsed && asked.value <= UINT64_MAX / memguard::kMiB )
    {
        return std::uint64_t( asked.value ) * memguard::kMiB;
    }
    return os::mem_available();
}

// The room: min( `line` − the footprint, available now ). `memoryKnob` (resolve's RIPWIRE_RESOLVE_MEMORY_MB), when set,
// replaces both for one run: <MiB> is the room exactly and 0 turns the memory cap off.
// a pool's own memory knob as a room: <MiB> exactly, 0 = no cap; a value that is not a whole number is refused with one line
inline PoolBudget poolBudgetFromKnob( const char* memoryKnob, const EnvNumber& asked )
{
    if( !asked.parsed || asked.value > UINT64_MAX / memguard::kMiB )   // past UINT64_MAX / kMiB the bytes would wrap
    {
        rw::emitTo( stderr, "ripwire: ignoring {}=\"{}\" (not a whole number of MiB) - the pool is not memory-capped\n", memoryKnob, asked.text );
        return {};
    }
    return asked.value == 0 ? PoolBudget{} : PoolBudget{ true, std::uint64_t( asked.value ) * memguard::kMiB };
}

inline PoolBudget poolBudget( PoolLine line, const char* memoryKnob = nullptr )
{
    if( memoryKnob != nullptr )
    {
        if( const EnvNumber asked = readEnvNumber( memoryKnob ); asked.set )
        {
            return poolBudgetFromKnob( memoryKnob, asked );
        }
    }
    const std::uint64_t hard      = memguard::limits().hardBytes;
    const std::uint64_t available = poolMemAvailable();
    if( hard == 0 && available == 0 )
    {
        return {};   // neither the machine's memory nor what is free is known: memguard caps nothing either, so neither does this
    }
    PoolBudget room{ true, UINT64_MAX };
    if( hard != 0 )
    {
        const std::uint64_t lineBytes = line == PoolLine::Parse ? hard / 2 : hard;
        const std::uint64_t spent     = memguard::measuredFootprint();
        room.bytes                    = lineBytes > spent ? lineBytes - spent : 0;
    }
    if( available != 0 )
    {
        room.bytes = std::min( room.bytes, available );
    }
    return room;
}

// The worker count, and WHICH term chose it, named on the pool's RIPWIRE_STATS line because a reader who sees n=8 on an
// 18-core machine must be able to tell a ceiling from a memory cut from a small corpus without reading this file —
// honesty in output, CONTRIBUTING non-negotiable 3.
struct PoolChoice
{
    std::size_t workers = 1;
    const char* cap     = "cores";   // cores (the requested count) | work | memory | ceiling
};

// `costOf( k )`: the bytes k workers add, monotone in k. The memory term is the largest k <= the other terms' bound + 1
// whose cost fits (searching one past the bound is what lets a TIE name memory, as resolve always did), and at least one.
template <class CostOf>
inline PoolChoice choosePoolWorkers( std::size_t request, std::size_t work, std::size_t ceiling, const PoolBudget& room, CostOf&& costOf )
{
    const std::size_t byRequest = std::max<std::size_t>( 1, request );
    const std::size_t byWork    = std::max<std::size_t>( 1, work );
    const std::size_t bound     = std::min( { byRequest, byWork, std::max<std::size_t>( 1, ceiling ) } );
    std::size_t       byMemory  = bound + 1;   // not binding
    if( room.capped )
    {
        byMemory = 1;   // never zero: one worker runs whatever the room says
        while( byMemory <= bound && costOf( byMemory + 1 ) <= room.bytes )
        {
            ++byMemory;
        }
    }
    const std::size_t workers = std::min( bound, byMemory );
    const char*       cap     = "cores";
    if( room.capped && workers == byMemory )
    {
        cap = "memory";   // named first: it is the term that keeps a run inside the machine it is on
    }
    else if( workers == byWork )
    {
        cap = "work";
    }
    else if( workers == ceiling )
    {
        cap = "ceiling";
    }
    ENSURES( workers >= 1, "a pool always has at least one worker" );
    return { workers, cap };
}
}   // namespace rw
