#pragma once

// likely.h — LIKELY TO CHANGE TOO: the types, caps and why= vocabulary of forgiven.h's likelyPartners, apart from its definition, so the
// surfaces that print the list (situ.h's [4] section, editcheck.h's <lk> rows, the MCP situational_awareness / edit_check twins) can be
// compiled before the ranking headers forgiven.h needs. likelyPartners is DEFINED in forgiven.h (gate test/situgivencheck.sh).

#include "fordottedstring.h"   // dotteddetail::displayName — a row's printed name
#include "graph.h"             // Graph
#include "infra/firedlist.h"   // firedList — why= as the fired words
#include "model.h"             // IngestResult, Symbol, NodeId

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{

// LIKELY TO CHANGE TOO (forgiven.h likelyPartners): --situ --task / --edit-check --task, the --given head after an edit
inline constexpr std::size_t kLikelyRowsShown  = 8;      // rows a likely-to-change-too list shows (the rest are counted, likely_total=)
inline constexpr float       kLikelyTextShare  = 0.5f;   // why=text: the row's body-word similarity is at least half the pool's best
enum : std::uint8_t
{
    kLikelyCall  = 1,    // a call edge either way
    kLikelyHop2  = 2,    // no edge, two hops through one shared neighbour (either direction)
    kLikelyClass = 4,    // same file, same enclosing class
    kLikelyNear  = 8,    // same file, within kGivenLineScale lines
    kLikelyText  = 16,   // body words: at least kLikelyTextShare of the best similarity in the pool
};

struct LikelyRow
{
    NodeId       id  = kNoNode;
    NodeId       via = kNoNode;   // the anchor whose head placed it best
    std::uint8_t why = 0;         // kLikely* bits between the row and `via`; 0 = the task's rank alone
};
struct LikelyInfo
{
    std::vector<LikelyRow> rows;                  // the first kLikelyRowsShown
    std::uint32_t          total          = 0;    // rows in the merged heads (a floor of what the task ranks near the anchors)
    std::uint32_t          anchors        = 0;    // anchors used
    std::uint32_t          dropped        = 0;    // anchors past kGivenMaxSites, not used (disclosed: anchors_dropped=)
    bool                   bodyWords      = true; // the index carries the body words `text` reads
};
// Defined in forgiven.h: the functions `rank` (the task's final --for order) places around `anchors`, merged by best rank.
inline LikelyInfo likelyPartners( const IngestResult& ing, const Graph& g, const std::vector<float>& rank, std::vector<NodeId> anchors );

// why= as words, in a fixed order; "task" when no relation holds (the task's rank alone placed it).
inline std::string likelyWhyText( std::uint8_t why )
{
    const std::array<std::pair<bool, std::string_view>, 5> reasons = { { { ( why & kLikelyCall ) != 0, "call" }, { ( why & kLikelyHop2 ) != 0, "hop2" },
                                                                         { ( why & kLikelyClass ) != 0, "class" }, { ( why & kLikelyNear ) != 0, "near" },
                                                                         { ( why & kLikelyText ) != 0, "text" } } };
    const std::string fired = firedList( reasons );
    return fired.empty() ? std::string( "task" ) : fired;
}

// A row's name as the likely surfaces print it: Scope.name for a member, the bare name otherwise (the dotted-name display rule).
inline std::string likelyQualName( const Symbol& s )
{
    return dotteddetail::displayName( s );
}

} // namespace rw
