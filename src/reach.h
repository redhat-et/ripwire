#pragma once

// reach.h — the shared reach module (COSTLY-REACH part 1; design of record tmp/orch-1129/costly-reach/DESIGN.md R1-R6).
//
// What two qd checks need and neither should build twice: the per-function summary record (ReachSummary, 8 B, parallel to
// ing.symbols), the call facts (CallFact, 16 B per in-repo call site), the binder that ties a call fact to one target over
// CERTAIN edges only (narrowed by graph.h provenSiteCountsFor), the strongly connected components of the bound call graph
// (the house iterative Tarjan, infra/fileSetStore.h fileComponents) and the ONE reverse-topological pass over them.
// Each lane is a transfer plugged into that pass. Part 1 carries the COSTLY lane only (primitives reached, the parameters
// their inputs derive from, the via chain); the ORDER lane is a stub that keeps the D9 word slot (`order`, 0 until stage 2).
//
// This file never reads tokens: a language reader (reach_cpp.h for C/C++) hands it per-function local facts and call facts.
// Nothing here writes a snapshot record, a row, a facet or a cache entry; quality.h builds it only when RW_REACH_DUMP is set,
// and the dump is the module's one output. With the variable unset every answer is byte-identical.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "model.h"
#include "graph.h"                // Graph, ProvenSite, provenSiteCountsFor — the house call-site test (D10)
#include "infra/emit.h"           // rw::emitTo — the dump's one writer
#include "infra/fileSetStore.h"   // fileComponents — the house iterative Tarjan, sinks first
#include "infra/dynamic_map.hpp"  // the sparse via side table, capacity-bounded

namespace rw::reach
{

// ─── the costly primitive classes (R11): bits 0-4 of ReachSummary::costly, in the answer order of R10's alphabet ──────────
enum class Prim : std::uint8_t
{
    FileRead,
    DirList,
    RegexBuild,
    Parse,
    Spawn,
};
inline constexpr std::size_t                          kPrimCount = 5;
inline constexpr std::array<std::string_view, kPrimCount> kPrimNames = { "file-read", "dir-list", "regex-build", "parse", "spawn" };
inline constexpr std::uint8_t primBit( Prim p ) noexcept
{
    return std::uint8_t( 1u << std::uint8_t( p ) );
}

inline constexpr std::uint8_t kCostlyClasses = 0x1F;   // costly bits 0-4: the classes reached
inline constexpr std::uint8_t kCostlyCapped  = 0x40;   // costly bit 6: a component cut the walk (recursion), or hops saturated
inline constexpr std::uint8_t kCostlyGuarded = 0x80;   // costly bit 7: every reach sits behind a guard (once, static, memo, preloaded)
inline constexpr std::uint8_t kMemberState   = 0x80;   // costIn / passMask / writeMask bit 7 (see ReachSummary)
inline constexpr std::uint8_t kParamBits     = 0x7F;   // parameters 0..6
inline constexpr std::uint8_t kMaxParams     = 7;
inline constexpr std::uint8_t kHopsSaturated = 7;

inline constexpr std::uint8_t kFlagCostKnown     = 0x01;   // a body was scanned by the costly lane
inline constexpr std::uint8_t kFlagRecursive     = 0x02;   // member of a component of size > 1, or a self edge
inline constexpr std::uint8_t kFlagCostInPartial = 0x04;   // spare bit 2 (part 1): an S input sits past the kept argument slots or past parameter 6

// R2: the per-function summary, 8 B, one per symbol (callables carry meaning), qd time only.
struct ReachSummary
{
    std::uint16_t order     = 0;   // the D9 word, bit for bit; 0 until stage 2 writes it (the order lane is a stub in part 1)
    std::uint8_t  costly    = 0;   // bits 0-4 classes reached, bit 6 capped, bit 7 guarded
    std::uint8_t  costIn    = 0;   // S: bits 0-6 parameters the costly inputs derive from, bit 7 member or file-scope state
    std::uint8_t  passMask  = 0;   // bits 0-6 parameter i forwarded unchanged into an in-repo call; bit 7 unknown
    std::uint8_t  writeMask = 0;   // bits 0-6 reference/pointer parameter i written; bit 7 member/file-scope state or undecided
    std::uint8_t  hops      = 0;   // bits 0-2 calls to the nearest costly primitive (0 = own body), saturates at 7
    std::uint8_t  flags     = 0;   // kFlagCostKnown, kFlagRecursive, kFlagCostInPartial
};
static_assert( sizeof( ReachSummary ) == 8 );

// R3: one record per call site whose callee name is an in-repo callable's. 16 B. Before binding `callee` is the interned
// name (ReachTree::names); after binding it is the target NodeId when ReachTree::bind says Certain or Binding, and stays
// the name otherwise (the dump and the honesty counts read the name of an unbound site).
struct CallFact
{
    std::uint32_t callee = 0;
    std::uint32_t byte   = 0;        // the callee name token's byte; the caller is the function whose facts hold this record
    std::uint16_t loop   = 0;        // bits 0-11: innermost enclosing loop (stage 1's tree; kNoLoop in part 1). bits 12-15: kFact*
    std::uint16_t arg[3] = {};       // per argument slot, receiver first for a member call; layout kArg* below
};
static_assert( sizeof( CallFact ) == 16 );

inline constexpr std::uint16_t kNoLoop         = 0x0FFF;
inline constexpr std::uint16_t kLoopIndexMask  = 0x0FFF;
inline constexpr std::uint16_t kFactReceiver   = 0x1000;   // slot 0 holds the receiver (a member call)
inline constexpr std::uint16_t kFactGuarded    = 0x2000;   // the site sits in a guarded region of its caller
inline constexpr std::uint16_t kFactOverflow   = 0x4000;   // the call has more slots than the three kept
inline constexpr std::size_t   kArgSlots       = 3;

inline constexpr std::uint16_t kArgMask        = 0x00FF;   // bits 0-7: derivation mask in the CALLER's terms
inline constexpr std::uint16_t kArgVariesShift = 8;        // bits 8-11: varies in enclosing loop 0..3 (part 2)
inline constexpr std::uint16_t kArgClassShift  = 12;       // bits 12-14: ArgClass
inline constexpr std::uint16_t kArgOther       = 0x8000;   // bit 15: derives from something the reader cannot name
// The part 2 seam (fix="hoist", IDIOM-CATALOGUE rule 1 = CR R9): a call in loop L is hoistable when every slot's varies bits
// for L are 0 and no slot reaches a parameter the callee's writeMask names. Part 1 leaves `loop` = kNoLoop and the varies bits
// 0, and prints no fix; part 2 fills both from stage 1's loop tree and decides the fix in its row builder, not here.

// The D12 class of an argument. Part 1 fills Param and Literal; the loop-relative classes come from stage 1's tree (part 2).
enum class ArgClass : std::uint8_t
{
    Unread,
    Single,
    Capped,
    Item,
    WholeLocal,
    Param,
    Literal,
    NoArgument,   // the slot holds no argument (the call has fewer than three)
};
inline constexpr std::array<std::string_view, 8> kArgClassNames = { "-", "single", "capped", "item", "whole", "param", "literal", "none" };

inline constexpr std::uint16_t argRecord( std::uint8_t mask, ArgClass cls, bool other ) noexcept
{
    return std::uint16_t( mask | ( std::uint16_t( cls ) << kArgClassShift ) | ( other ? kArgOther : 0u ) );
}
inline constexpr std::uint8_t argMaskOf( std::uint16_t a ) noexcept
{
    return std::uint8_t( a & kArgMask );
}
inline constexpr ArgClass argClassOf( std::uint16_t a ) noexcept
{
    return ArgClass( ( a >> kArgClassShift ) & 0x7u );
}

// How the binder placed a call fact (R8). Only Certain contributes; Binding binds to another language's callee (no body
// this lane reads), every other kind is a stated drop the dump counts.
enum class Bind : std::uint8_t
{
    Unbound,      // not yet bound
    Certain,      // one target of the name among the caller's out-edges, a certain edge kind, the house site test passes
    Binding,      // outProv 2 (FFI): binds, contributes nothing
    NoEdge,       // no out-edge of the caller carries the name (external, declined, unresolved)
    Ambiguous,    // two or more out-edges of the caller carry the name (agreement is stage 3)
    NameOnly,     // the one edge is via="name" (outNameOnly 1)
    Split,        // outProv 3
    FinalSegment, // outProv 5: narrowed by a qualified receiver type's last name alone (not in R8's certain list)
    Unmatched,    // no extracted call reference of that name at or before the site's byte in the caller
    NotProven,    // provenSiteCountsFor: a proven site that commits another target
    Self,         // a call to the caller's own name with no out-edge of that name: the Graph keeps no self edge, so a direct
                  // self-recursion binds here (to the caller), with the same extracted-reference test as Certain
};
inline constexpr std::size_t kBindCount = 11;
inline constexpr std::array<std::string_view, kBindCount> kBindNames = { "unbound", "certain", "binding", "noedge", "ambiguous", "name", "split", "final-segment", "unmatched", "notproven", "self" };
inline constexpr bool bindsTarget( Bind b ) noexcept
{
    return b == Bind::Certain || b == Bind::Binding || b == Bind::Self;
}

// The reader's local facts for one scanned function (before the pass). U = reach outside guarded regions, G = inside.
struct LocalFacts
{
    NodeId        fn            = kNoNode;
    std::uint32_t factBegin     = 0;      // [factBegin, factEnd) in ReachTree::facts
    std::uint32_t factEnd       = 0;
    std::uint32_t primByte      = 0;      // the first own unguarded primitive (else the first guarded one)
    std::uint8_t  primRow       = 0xFF;   // its row in the reader's primitive table (0xFF: none)
    std::uint8_t  costlyU       = 0;
    std::uint8_t  costlyG       = 0;
    std::uint8_t  costInU       = 0;
    std::uint8_t  costInG       = 0;
    std::uint8_t  passMask      = 0;
    std::uint8_t  writeMask     = 0;
    std::uint8_t  writableMask  = 0;      // parameters a write can reach the caller through (non-const reference or pointer)
    std::uint8_t  paramCount    = 0;
    bool          costInPartial = false;
};

// The sparse via side table entry (R2): 12 B per function with costly != 0.
struct ReachVia
{
    NodeId        next     = kNoNode;   // the callee on the shortest chain; kNoNode = the primitive is in this body
    std::uint32_t siteByte = 0;         // the call site (or the primitive) in this function
    std::uint32_t prim     = 0xFF;      // the reader's primitive-table row at the chain's end
};
static_assert( sizeof( ReachVia ) == 12 );

// Honesty counts and cost gauges, every one printed on the dump's header (R13 "honesty counts on every run").
struct ReachCounts
{
    std::size_t files = 0, filesUnread = 0, fns = 0, fnsNoBody = 0, facts = 0, overflow = 0, guardedFacts = 0;
    std::array<std::size_t, kBindCount> bind{};
    std::size_t comps = 0, recursiveFns = 0, costlyFns = 0, guardedFns = 0, partialFns = 0;
    double      scanMs = 0, bindMs = 0, passMs = 0;
};

// The whole module for one side of a qd run.
struct ReachTree
{
    std::vector<ReachSummary>       sums;      // parallel to ing.symbols
    std::vector<LocalFacts>         local;     // one per scanned function, in scan order
    std::vector<CallFact>           facts;
    std::vector<Bind>               bind;      // parallel to facts
    std::vector<std::string>        names;     // interned callee names (CallFact::callee before binding)
    std::vector<std::string>        paramText; // flattened parameter names per scanned function (the dump's in=[...] spelling)
    std::vector<std::uint32_t>      paramOff;  // local[i]'s names are paramText[ paramOff[i], paramOff[i + 1] )
    std::vector<std::uint32_t>      localOf;   // NodeId -> index into local, or UINT32_MAX
    std::vector<ReachVia>           viaAll;    // dense staging during the pass; the sparse table below is what is kept
    stree::dyn::dynamic_map<std::uint32_t, ReachVia, 32> via{ 1 };
    std::span<const std::string_view> primSpellings;   // the reader's table, for the dump
    ReachCounts                     counts;
};

// ─── bind (R4 step 2 + R8): one target over certain edges, narrowed by the house site test ─────────────────────────────

// Call references sorted by ( caller, startByte ): the binder's lookup of the extracted reference a site corresponds to.
inline std::vector<std::uint32_t> callRefsByCaller( const IngestResult& ing )
{
    std::vector<std::uint32_t> refs;
    for( std::uint32_t r = 0; r < ing.references.size(); ++r )
    {
        const Reference& ref = ing.references[r];
        if( ref.role == RefRole::Call && ref.fromSymbol != kNoNode && !ref.isInherit && !ref.isDocLink && !ref.isCompose )
        {
            refs.push_back( r );
        }
    }
    std::sort( refs.begin(), refs.end(), [ & ]( std::uint32_t a, std::uint32_t b )
    {
        const Reference& x = ing.references[a];
        const Reference& y = ing.references[b];
        return x.fromSymbol != y.fromSymbol ? x.fromSymbol < y.fromSymbol : x.startByte != y.startByte ? x.startByte < y.startByte : a < b;
    } );
    return refs;
}

// The reference of `caller` named `name` whose span starts last at or before `byte` (a call node starts at or before its
// name token, a member call at its receiver), or UINT32_MAX.
inline std::uint32_t refAtSite( const IngestResult& ing, std::span<const std::uint32_t> refs, NodeId caller, std::string_view name, std::uint32_t byte )
{
    auto lo = std::lower_bound( refs.begin(), refs.end(), caller, [ & ]( std::uint32_t r, NodeId c ) { return ing.references[r].fromSymbol < c; } );
    std::uint32_t best = UINT32_MAX;
    for( ; lo != refs.end() && ing.references[*lo].fromSymbol == caller; ++lo )
    {
        const Reference& ref = ing.references[*lo];
        if( ref.startByte > byte )
        {
            break;
        }
        if( std::string_view( ref.calleeName ) == name )
        {
            best = *lo;
        }
    }
    return best;
}

inline void bindCalls( ReachTree& t, const IngestResult& ing, const Graph& g )
{
    const std::vector<std::uint32_t> refs = callRefsByCaller( ing );
    t.bind.assign( t.facts.size(), Bind::Unbound );
    for( const LocalFacts& lf : t.local )
    {
        const NodeId caller = lf.fn;
        const bool   hasRow = caller + 1 < g.outOff.size();
        for( std::uint32_t i = lf.factBegin; i < lf.factEnd; ++i )
        {
            CallFact&              c    = t.facts[i];
            const std::string_view name = t.names[c.callee];
            std::size_t            edge = SIZE_MAX;
            std::uint32_t          hits = 0;
            for( std::size_t e = hasRow ? g.outOff[caller] : 0; hasRow && e < g.outOff[caller + 1]; ++e )
            {
                const NodeId to = g.outTargets[e];
                if( to < ing.symbols.size() && ing.symbols[to].name == name )
                {
                    edge = e;
                    ++hits;
                }
            }
            Bind b = Bind::Certain;
            if( hits == 0 && caller < ing.symbols.size() && ing.symbols[caller].name == name )
            {
                b = refAtSite( ing, refs, caller, name, c.byte ) == UINT32_MAX ? Bind::Unmatched : Bind::Self;
            }
            else if( hits == 0 )
            {
                b = Bind::NoEdge;
            }
            else if( hits > 1 )
            {
                b = Bind::Ambiguous;
            }
            else
            {
                const std::uint8_t prov     = edge < g.outProv.size() ? g.outProv[edge] : 0u;
                const std::uint8_t nameOnly = edge < g.outNameOnly.size() ? g.outNameOnly[edge] : 0u;
                if( nameOnly == 1u )
                {
                    b = Bind::NameOnly;
                }
                else if( prov == 3u )
                {
                    b = Bind::Split;
                }
                else if( prov == 5u )
                {
                    b = Bind::FinalSegment;
                }
                else if( prov == 2u )
                {
                    b = Bind::Binding;
                }
                else if( nameOnly != 0u )
                {
                    b = Bind::NoEdge;   // a markdown link edge is no call
                }
            }
            if( b == Bind::Certain )
            {
                const NodeId        target = g.outTargets[edge];
                const std::uint32_t ref    = refAtSite( ing, refs, caller, name, c.byte );
                if( ref == UINT32_MAX )
                {
                    b = Bind::Unmatched;
                }
                else if( !provenSiteCountsFor( g.provenSites, ref, std::span<const NodeId>( &target, 1 ) ) )
                {
                    b = Bind::NotProven;
                }
            }
            if( b == Bind::Certain || b == Bind::Binding )
            {
                c.callee = g.outTargets[edge];
            }
            else if( b == Bind::Self )
            {
                c.callee = caller;
            }
            t.bind[i] = b;
            ++t.counts.bind[ std::size_t( b ) ];
        }
    }
}

// ─── the pass (R4 steps 4-5): components over certain edges, one reverse-topological visit, the costly lane's transfer ──

// The bound, certain call graph as an adjacency fileComponents walks: adj[v] is v's certain callees (duplicates allowed).
struct BoundAdj
{
    std::vector<std::uint32_t> off, to;
    std::size_t                size() const noexcept { return off.empty() ? 0 : off.size() - 1; }
    std::span<const std::uint32_t> operator[]( std::size_t v ) const noexcept { return { to.data() + off[v], to.data() + off[v + 1] }; }
};

inline BoundAdj boundAdjacency( const ReachTree& t, std::size_t nodes )
{
    BoundAdj a;
    a.off.assign( nodes + 1, 0 );
    for( const LocalFacts& lf : t.local )
    {
        for( std::uint32_t i = lf.factBegin; i < lf.factEnd; ++i )
        {
            a.off[lf.fn + 1] += t.bind[i] == Bind::Certain || t.bind[i] == Bind::Self ? 1u : 0u;
        }
    }
    for( std::size_t v = 0; v < nodes; ++v )
    {
        a.off[v + 1] += a.off[v];
    }
    a.to.resize( a.off[nodes] );
    std::vector<std::uint32_t> fill( a.off.begin(), a.off.end() - 1 );
    for( const LocalFacts& lf : t.local )
    {
        for( std::uint32_t i = lf.factBegin; i < lf.factEnd; ++i )
        {
            if( t.bind[i] == Bind::Certain || t.bind[i] == Bind::Self )
            {
                a.to[ fill[lf.fn]++ ] = t.facts[i].callee;
            }
        }
    }
    return a;
}

// The working state of one function during the visit: U (unguarded) and G (guarded) halves of the costly lane.
struct CostAcc
{
    std::uint8_t costlyU = 0, costlyG = 0, inU = 0, inG = 0, hopsU = kHopsSaturated, hopsG = kHopsSaturated, write = 0;
    bool         partial = false, cutHops = false;
    ReachVia     viaU{}, viaG{};
};

// S climbs from callee to caller (R4 step 5): the derivation masks of the arguments at the callee's S positions. A callee
// member-state bit maps to the receiver slot of a member call, and to the caller's own state otherwise (an implicit `this`
// or a global). An S position past the kept slots makes the caller's S partial: nothing is claimed through it.
inline std::uint8_t climbMask( const CallFact& c, std::uint8_t calleeMask, bool& partial ) noexcept
{
    const bool   recv = ( c.loop & kFactReceiver ) != 0;
    std::uint8_t out  = 0;
    for( std::uint8_t j = 0; j < kMaxParams; ++j )
    {
        if( ( calleeMask >> j & 1u ) == 0 )
        {
            continue;
        }
        const std::size_t slot = std::size_t( j ) + ( recv ? 1u : 0u );
        if( slot >= kArgSlots )
        {
            partial = true;
            continue;
        }
        out |= argMaskOf( c.arg[slot] );
    }
    if( ( calleeMask & kMemberState ) != 0 )
    {
        out |= recv ? argMaskOf( c.arg[0] ) : kMemberState;
    }
    return out;
}

// writeMask climbs only through an argument that IS a caller parameter (ArgClass::Param) or member state.
inline std::uint8_t climbWrite( const CallFact& c, std::uint8_t calleeWrite, std::uint8_t writable ) noexcept
{
    const bool   recv = ( c.loop & kFactReceiver ) != 0;
    std::uint8_t out  = 0;
    const auto   through = [ & ]( std::uint16_t a ) -> std::uint8_t
    {
        const std::uint8_t m = argMaskOf( a );
        if( argClassOf( a ) == ArgClass::Param )
        {
            return std::uint8_t( m & writable );
        }
        return std::uint8_t( m & kMemberState );
    };
    for( std::uint8_t j = 0; j < kMaxParams; ++j )
    {
        const std::size_t slot = std::size_t( j ) + ( recv ? 1u : 0u );
        if( ( calleeWrite >> j & 1u ) != 0 && slot < kArgSlots )
        {
            out |= through( c.arg[slot] );
        }
    }
    if( ( calleeWrite & kMemberState ) != 0 )
    {
        out |= recv ? through( c.arg[0] ) : kMemberState;
    }
    return out;
}

inline void costlyTransfer( CostAcc& acc, const CallFact& c, NodeId callee, const ReachSummary& g, const LocalFacts& lf )
{
    acc.write |= climbWrite( c, g.writeMask, lf.writableMask );
    if( ( g.flags & kFlagCostKnown ) == 0 || ( g.costly & kCostlyClasses ) == 0 || ( g.costly & kCostlyGuarded ) != 0 )
    {
        return;   // R4: costly |= callee.costly unless callee.guarded; an unread callee contributes nothing
    }
    bool               partial = ( g.flags & kFlagCostInPartial ) != 0;
    const std::uint8_t in      = climbMask( c, g.costIn, partial );
    const bool         guarded = ( c.loop & kFactGuarded ) != 0;
    const std::uint8_t hops    = std::uint8_t( std::min<unsigned>( g.hops + 1u, kHopsSaturated ) );
    acc.cutHops                = acc.cutHops || g.hops + 1u > kHopsSaturated;
    std::uint8_t& cls          = guarded ? acc.costlyG : acc.costlyU;
    std::uint8_t& inAcc        = guarded ? acc.inG : acc.inU;
    std::uint8_t& hopAcc       = guarded ? acc.hopsG : acc.hopsU;
    ReachVia&     v            = guarded ? acc.viaG : acc.viaU;
    const bool    first        = ( cls & kCostlyClasses ) == 0;
    cls |= std::uint8_t( g.costly & kCostlyClasses );
    inAcc |= in;
    acc.partial = acc.partial || ( partial && !guarded );
    if( first || hops < hopAcc )
    {
        hopAcc = hops;
        v      = { callee, c.byte, 0xFF };
    }
}

// A member's accumulator starts from its own local facts (R4 step 1): a local primitive is a hop-0 via with no next node.
inline CostAcc accFromLocal( const LocalFacts& lf ) noexcept
{
    CostAcc a{};
    a.costlyU = lf.costlyU;
    a.costlyG = lf.costlyG;
    a.inU     = lf.costInU;
    a.inG     = lf.costInG;
    a.write   = lf.writeMask;
    a.partial = lf.costInPartial;
    if( lf.costlyU != 0 )
    {
        a.hopsU = 0;
        a.viaU  = { kNoNode, lf.primByte, lf.primRow };
    }
    if( lf.costlyG != 0 )
    {
        a.hopsG = 0;
        a.viaG  = { kNoNode, lf.primByte, lf.primRow };
    }
    return a;
}

// Applies the bound calls that LEAVE component ci (their callees are final: components run sinks first). Returns true when
// a call targets the caller itself, which makes even a one-member component recursive.
inline bool transferOutOfComponent( const ReachTree& t, const FileComponents& comps, std::uint32_t ci, NodeId v, const LocalFacts& lf, CostAcc& a )
{
    bool selfCall = false;
    for( std::uint32_t i = lf.factBegin; i < lf.factEnd; ++i )
    {
        if( t.bind[i] != Bind::Certain && t.bind[i] != Bind::Self )
        {
            continue;
        }
        const NodeId callee = t.facts[i].callee;
        if( callee == v )
        {
            selfCall = true;
        }
        else if( comps.compOf[callee] != ci )   // inside the component: D13, members share the union instead
        {
            costlyTransfer( a, t.facts[i], callee, t.sums[callee], lf );
        }
    }
    return selfCall;
}

// R4 step 4: the summary is the unguarded half when it reached anything, else the guarded half (marked guarded).
inline void finalizeSummary( ReachSummary& s, ReachVia& via, const LocalFacts& lf, const CostAcc& a ) noexcept
{
    const bool useU = ( a.costlyU & kCostlyClasses ) != 0;
    s.flags         = kFlagCostKnown;
    s.passMask      = lf.passMask;
    s.writeMask     = a.write;
    s.costly        = useU ? a.costlyU : a.costlyG;
    s.costIn        = useU ? a.inU : a.inG;
    s.hops          = useU ? a.hopsU : a.hopsG;
    via             = useU ? a.viaU : a.viaG;
    if( !useU && ( a.costlyG & kCostlyClasses ) != 0 )
    {
        s.costly |= kCostlyGuarded;
    }
    if( a.cutHops )
    {
        s.costly |= kCostlyCapped;
    }
    if( useU && a.partial )
    {
        s.flags |= kFlagCostInPartial;
    }
}

// D13: every member of a recursive component carries the union of the members' classes, capped, and is never strict.
inline void markRecursive( ReachSummary& s, std::uint8_t unionCls ) noexcept
{
    s.flags |= kFlagRecursive;
    if( ( unionCls & kCostlyClasses ) != 0 )
    {
        s.costly = std::uint8_t( ( unionCls & kCostlyClasses ) | kCostlyCapped | ( s.costly & kCostlyGuarded ) );
        s.costIn = 0xFF;   // R4: a recursive member can never be a strict finding
    }
}

inline void countSummary( ReachCounts& c, const ReachSummary& s ) noexcept
{
    c.recursiveFns += ( s.flags & kFlagRecursive ) != 0 ? 1u : 0u;
    if( ( s.costly & kCostlyClasses ) != 0 )
    {
        ++c.costlyFns;
        c.guardedFns += ( s.costly & kCostlyGuarded ) != 0 ? 1u : 0u;
        c.partialFns += ( s.flags & kFlagCostInPartial ) != 0 ? 1u : 0u;
    }
}

// One component: seed and transfer every member, then (recursive only) share the union, then finalize each summary.
inline void runComponent( ReachTree& t, const FileComponents& comps, std::uint32_t ci, std::vector<CostAcc>& acc )
{
    const std::span<const std::uint32_t> members( comps.order.data() + comps.start[ci], comps.start[ci + 1] - comps.start[ci] );
    bool         recursive = members.size() > 1;
    std::uint8_t unionCls  = 0;
    for( std::uint32_t v : members )
    {
        const std::uint32_t li = t.localOf[v];
        if( li != UINT32_MAX )
        {
            acc[li]   = accFromLocal( t.local[li] );
            recursive = transferOutOfComponent( t, comps, ci, v, t.local[li], acc[li] ) || recursive;
            unionCls |= std::uint8_t( acc[li].costlyU | acc[li].costlyG );
        }
    }
    for( std::uint32_t v : members )
    {
        const std::uint32_t li = t.localOf[v];
        if( li == UINT32_MAX )
        {
            continue;
        }
        finalizeSummary( t.sums[v], t.viaAll[li], t.local[li], acc[li] );
        if( recursive )
        {
            markRecursive( t.sums[v], unionCls );
        }
        countSummary( t.counts, t.sums[v] );
    }
}

// The kept side table: costly functions only (R2's sparse via, 12 B each), keyed by NodeId; the dense scratch is released.
inline void keepCostlyVia( ReachTree& t )
{
    t.via = stree::dyn::dynamic_map<std::uint32_t, ReachVia, 32>( std::max<std::size_t>( t.counts.costlyFns, 1 ) );
    for( std::uint32_t li = 0; li < t.local.size(); ++li )
    {
        if( ( t.sums[ t.local[li].fn ].costly & kCostlyClasses ) != 0 )
        {
            t.via.insert( t.local[li].fn, t.viaAll[li] );
        }
    }
    std::vector<ReachVia>().swap( t.viaAll );
}

inline void runPass( ReachTree& t, std::size_t nodes )
{
    const BoundAdj       adj   = boundAdjacency( t, nodes );
    const FileComponents comps = fileComponents( adj );
    t.counts.comps             = comps.count();
    std::vector<CostAcc> acc( t.local.size() );
    t.viaAll.assign( t.local.size(), ReachVia{} );
    for( std::uint32_t ci = 0; ci < comps.count(); ++ci )
    {
        runComponent( t, comps, ci, acc );
    }
    keepCostlyVia( t );
}

// ─── the dump (RW_REACH_DUMP): every summary, every call fact with its argument records, the honesty counts ─────────────

inline std::string costlySpelling( std::uint8_t costly )
{
    std::string out;
    for( std::size_t p = 0; p < kPrimCount; ++p )
    {
        if( ( costly >> p & 1u ) != 0 )
        {
            out += out.empty() ? "" : "|";
            out += kPrimNames[p];
        }
    }
    return out.empty() ? std::string( "-" ) : out;
}

inline std::string maskSpelling( std::uint8_t mask, std::span<const std::string> params )
{
    std::string out = std::format( "0x{:02x}[", unsigned( mask ) );
    bool        any = false;
    for( std::size_t j = 0; j < kMaxParams; ++j )
    {
        if( ( mask >> j & 1u ) != 0 )
        {
            out += any ? "," : "";
            out += j < params.size() && !params[j].empty() ? params[j] : std::format( "#{}", j );
            any = true;
        }
    }
    if( ( mask & kMemberState ) != 0 )
    {
        out += any ? ",state" : "state";
    }
    out += "]";
    return out;
}

inline std::string siteSpelling( const IngestResult& ing, std::string_view root, NodeId n )
{
    if( n >= ing.symbols.size() )
    {
        return "-";
    }
    const Symbol& s = ing.symbols[n];
    return std::format( "{}:{}", relForHash( ing.files[s.fileId], root ), s.line );
}

inline std::string qualName( const IngestResult& ing, NodeId n )
{
    const Symbol& s = ing.symbols[n];
    return s.scope.empty() ? s.name : s.scope + "::" + s.name;
}

inline std::span<const std::string> paramsOf( const ReachTree& t, std::uint32_t li )
{
    return { t.paramText.data() + t.paramOff[li], t.paramOff[li + 1] - t.paramOff[li] };
}

inline void dumpHeader( const ReachTree& t, std::string_view root, std::FILE* out )
{
    const ReachCounts& c = t.counts;
    rw::emitTo( out, "reach v1 root={} files={} unread={} fns={} nobody={} costly={} guarded={} recursive={} partial={} comps={} facts={} overflow={} guarded_facts={}",
                root, c.files, c.filesUnread, c.fns, c.fnsNoBody, c.costlyFns, c.guardedFns, c.recursiveFns, c.partialFns, c.comps, c.facts, c.overflow, c.guardedFacts );
    for( std::size_t b = 1; b < kBindCount; ++b )
    {
        rw::emitTo( out, " {}={}", kBindNames[b], c.bind[b] );
    }
    rw::emitTo( out, " summary_bytes={} fact_bytes={} via_bytes={}\n", t.sums.size() * sizeof( ReachSummary ),
                t.facts.size() * ( sizeof( CallFact ) + sizeof( Bind ) ), t.via.size() * sizeof( ReachVia ) );
    rw::emitTo( out, "reach-cost scan_ms={:.1f} bind_ms={:.1f} pass_ms={:.1f}\n", c.scanMs, c.bindMs, c.passMs );
}

// The via chain of a costly function: callee names hop by hop, then the primitive and the function that calls it.
inline std::string viaSpelling( const ReachTree& t, const IngestResult& ing, NodeId fn )
{
    std::string chain;
    NodeId      at = fn;
    ReachVia    v{};
    for( std::size_t step = 0; step <= kHopsSaturated + 1; ++step )
    {
        const auto it = t.via.find( at );
        if( it == t.via.end() || it->second.next == kNoNode )
        {
            v = it == t.via.end() ? v : it->second;
            break;
        }
        v = it->second;
        chain += chain.empty() ? "" : ">";
        chain += ing.symbols[v.next].name;
        at = v.next;
    }
    const std::string_view prim = v.prim < t.primSpellings.size() ? t.primSpellings[v.prim] : std::string_view( "?" );
    return std::format( " via={} prim={}@{}", chain.empty() ? std::string( "-" ) : chain, prim, ing.symbols[at].name );
}

inline void dumpFn( const ReachTree& t, const IngestResult& ing, std::string_view root, std::uint32_t li, std::FILE* out )
{
    const LocalFacts&                  lf = t.local[li];
    const ReachSummary&                s  = t.sums[lf.fn];
    const std::span<const std::string> ps = paramsOf( t, li );
    const bool                         costly = ( s.costly & kCostlyClasses ) != 0;
    std::string                        params;
    for( const std::string& p : ps )
    {
        params += params.empty() ? "" : ",";
        params += p.empty() ? "_" : p;
    }
    rw::emitTo( out, "fn {} {} costly={} guarded={} capped={} hops={} in={} pass={} write={} rec={} partial={} params={}{}\n",
                siteSpelling( ing, root, lf.fn ), qualName( ing, lf.fn ), costlySpelling( s.costly ), ( s.costly & kCostlyGuarded ) != 0 ? 1 : 0,
                ( s.costly & kCostlyCapped ) != 0 ? 1 : 0, costly ? std::to_string( s.hops ) : std::string( "-" ), maskSpelling( s.costIn, ps ),
                maskSpelling( s.passMask, ps ), maskSpelling( s.writeMask, ps ), ( s.flags & kFlagRecursive ) != 0 ? 1 : 0,
                ( s.flags & kFlagCostInPartial ) != 0 ? 1 : 0, params.empty() ? std::string( "-" ) : params, costly ? viaSpelling( t, ing, lf.fn ) : std::string() );
}

inline std::string argsSpelling( const CallFact& f )
{
    std::string args;
    for( std::size_t s = 0; s < kArgSlots && argClassOf( f.arg[s] ) != ArgClass::NoArgument; ++s )
    {
        args += s == 0 ? "" : ",";
        args += std::format( "{:02x}/{}{}", unsigned( argMaskOf( f.arg[s] ) ), kArgClassNames[ std::size_t( argClassOf( f.arg[s] ) ) ], ( f.arg[s] & kArgOther ) != 0 ? "/other" : "" );
    }
    return args.empty() ? std::string( "-" ) : args;
}

inline void dumpCall( const ReachTree& t, const IngestResult& ing, std::string_view root, NodeId caller, std::uint32_t i, std::FILE* out )
{
    const CallFact& f     = t.facts[i];
    const Bind      b     = t.bind[i];
    const bool      bound = bindsTarget( b );
    rw::emitTo( out, "call {} {} > {} bind={} to={} at={} recv={} guarded={} over={} args={}\n", siteSpelling( ing, root, caller ), qualName( ing, caller ),
                bound ? qualName( ing, f.callee ) : t.names[f.callee], kBindNames[ std::size_t( b ) ], bound ? siteSpelling( ing, root, f.callee ) : std::string( "-" ),
                f.byte, ( f.loop & kFactReceiver ) != 0 ? 1 : 0, ( f.loop & kFactGuarded ) != 0 ? 1 : 0, ( f.loop & kFactOverflow ) != 0 ? 1 : 0, argsSpelling( f ) );
}

inline void dumpReach( const ReachTree& t, const IngestResult& ing, std::string_view root, std::FILE* out )
{
    dumpHeader( t, root, out );
    for( std::uint32_t li = 0; li < t.local.size(); ++li )
    {
        dumpFn( t, ing, root, li, out );
    }
    for( const LocalFacts& lf : t.local )
    {
        for( std::uint32_t i = lf.factBegin; i < lf.factEnd; ++i )
        {
            dumpCall( t, ing, root, lf.fn, i, out );
        }
    }
}

}   // namespace rw::reach
