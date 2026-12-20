#pragma once
// TRACE PIN (lane 10, 2026-12-18; OPT-IN: RIPWIRE_FOR_TRACE=K, K in 1..8, unset or any other value = off).
//
// A --for task that carries a stack trace, sanitizer report or compiler error has its frames mapped the way --from-trace maps them —
// tracein::extractFrames, the innermost-first sort, partitionTraceFrames, the test-to-source hop, traceServedOrder — and up to K of
// those suspects lead the final order, in served order (innermost first). Every other row keeps its relative order. It runs after
// stage 2 and before --given (a confirmed site still leads), on the task AS TYPED (its newlines intact: a frame is a line).
//
// WHY. An offline replay of agent queries (2026-12-18, dev split): on 61 trace-shaped dev issues the agent's text plus the
// issue's verbatim frame lines gave fn@10 +8.2 [0.0, +16.4]. The literal-anchor lift (forliteralrank.h applyTraceFrameLift) already
// lifts Python/V8 frames on the LENS rank, below the top score, where the learned passes re-sort them; this pass reads every
// --from-trace format and places the suspects on the FINAL order.
//
// INERT unless a trace is there: no parsed frame, or a lone generic `path:line` (one frame of the generic format — a line reference
// in prose, not a trace), or no in-corpus suspect leaves `rank` untouched and returns an empty note. Gate: test/fortracepincheck.sh.
// Disclosed in route= (the mention note): "[trace anchor: k of S in-corpus frame suspects (F parsed, format) pinned first …]".
// The pinned head is the SHOWN head too: every surface's head round-robin by file (serialize.h forHeadRoundRobinOn) stays off when
// the pin moved rows, as it does under --given — two suspects in one file would otherwise be split by other files' rows.

#include "forgiven.h"    // given_detail::plainOrder / givenOrder / placeGiven — the order-and-reassign primitive --given pins with
#include "tracein.h"     // extractFrames / dominantFormat / innermostKey / kFormatTable
#include "tracelocus.h"  // partitionTraceFrames / buildTestHop / traceServedOrder — --from-trace's own mapping

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

inline constexpr std::uint32_t kTracePinMaxK = 8;

// RIPWIRE_FOR_TRACE as K: one digit 1..8, else 0 (off). A research knob, so a malformed value is simply off, as RIPWIRE_STAGE2's is.
inline std::uint32_t tracePinK() noexcept
{
    const char* v = std::getenv( "RIPWIRE_FOR_TRACE" );
    if( v == nullptr || v[0] < '1' || v[0] > char( '0' + kTracePinMaxK ) || v[1] != '\0' )
    {
        return 0;
    }
    return std::uint32_t( v[0] - '0' );
}

struct TracePinInfo
{
    std::uint32_t pinned    = 0;   // suspects moved to the head
    std::uint32_t suspects  = 0;   // served suspects (in-corpus frames bound to a definition, plus the test hop's rows)
    std::uint32_t parsed    = 0;   // frames parsed from the task
    const char*   format    = "";  // the dominant frame format's label
    std::uint32_t k         = 0;   // the RIPWIRE_FOR_TRACE the pass ran with (the note names it)
};

namespace tracepin_detail
{
// a trace, not a line reference: two frames, or one of a format no prose line takes by accident
inline bool isTraceShaped( const std::vector<tracein::ParsedFrame>& frames ) noexcept
{
    return frames.size() >= 2 || std::ranges::any_of( frames, []( const tracein::ParsedFrame& f ) { return f.format != tracein::FrameFormat::Generic; } );
}
} // namespace tracepin_detail

// Pin up to `k` trace suspects at the head of `rank` (the final --for scores, size N). No-op unless the task holds a trace with an
// in-corpus suspect.
inline TracePinInfo applyTracePin( const IngestResult& ing, const Graph& g, std::string_view typedTask, std::uint32_t k, std::vector<float>& rank )
{
    TracePinInfo info;
    info.k = k;
    if( k == 0 || rank.size() != ing.symbols.size() || rank.empty() )
    {
        return info;
    }
    tracein::FrameScan                 scan   = tracein::extractFrames( typedTask );
    std::vector<tracein::ParsedFrame>& frames = scan.frames;
    if( !tracepin_detail::isTraceShaped( frames ) )
    {
        return info;
    }
    const tracein::FrameFormat dominant   = tracein::dominantFormat( frames );
    const std::size_t          frameCount = frames.size();
    std::stable_sort( frames.begin(), frames.end(), [ & ]( const tracein::ParsedFrame& a, const tracein::ParsedFrame& b )
    {
        return tracein::innermostKey( a, dominant, frameCount ) < tracein::innermostKey( b, dominant, frameCount );
    } );
    const TracePartition      part   = partitionTraceFrames( ing, frames );
    const TestHop             hop    = buildTestHop( ing, g, part );
    const std::vector<NodeId> served = traceServedOrder( part, hop );
    info.parsed                      = std::uint32_t( frameCount );
    info.format                      = tracein::kFormatTable[ std::size_t( dominant ) ].label;
    info.suspects                    = std::uint32_t( served.size() );
    if( served.empty() )
    {
        return info;
    }
    const std::vector<NodeId> pins( served.begin(), served.begin() + std::min<std::size_t>( k, served.size() ) );
    const given_detail::PlainOrder po = given_detail::plainOrder( rank );
    std::vector<char>              lead( rank.size(), 0 );
    const std::vector<NodeId>      order = given_detail::givenOrder( po, pins, {}, lead );
    std::vector<float>             sortedVals( rank.size() );
    std::vector<char>              live( rank.size(), 0 );
    for( std::size_t j = 0; j < po.order.size(); ++j )
    {
        sortedVals[j]       = rank[ po.order[j] ];
        live[ po.order[j] ] = rank[ po.order[j] ] > 0.0f || lead[ po.order[j] ];
    }
    given_detail::placeGiven( rank, order, sortedVals, live );
    info.pinned = std::uint32_t( pins.size() );
    return info;
}

// The route= note: "" when nothing was pinned (the pass inert, or a trace with no in-corpus suspect). `rootAttr`: the answer carries
// trace_pin= (the --for XML root, its --json key, MCP for's root) — the clause that points at it rides only then; --pack-task and MCP
// explore carry no such attribute, so their note never names one (LensRankRequest::tracePinRootAttr).
inline std::string tracePinNote( const TracePinInfo& info, bool rootAttr )
{
    return info.pinned == 0 ? std::string{}
                            : std::format( " [trace anchor: {} of {} in-corpus frame suspects ({} parsed, {}) pinned first, innermost first "
                                           "(RIPWIRE_FOR_TRACE={}){}]",
                                           info.pinned, info.suspects, info.parsed, info.format, info.k,
                                           rootAttr ? "; trace_pin= on the root repeats the pinned count" : "" );
}

} // namespace rw
