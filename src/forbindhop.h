#pragma once
// forbindhop.h — BIND-HOP (lane FFI-FOR-HOP): the other side of a cross-language binding the question names, as <bind> rows
// on a compact-route --for answer.
//
// WHY. The FFI bridge (A4-R5 pybind11 / extern "C" / ctypes, and TORCH-OP-BRIDGE's `torch.ops.<ns>.<op>`) joins a Python
// wrapper to the C/C++ function it reaches with a prov="binding" edge (Graph::outProv == 2), and --impact / --callers walk it.
// --for did not: a question that names a bound function ("where is the rms_norm CUDA kernel and who calls it from Python")
// routes subtoken+body on a large repo (rms_norm has 20 definitions in vllm), where the caller hop never runs (forcallerhop.h:
// name-exact only, or a subject in at most kSubjectMaxDefs definitions that is ONE function) and the <hops> callee rows that
// print prov="binding" are deferred off page 1. Measured on vllm before this code (lane logs/stage0.md): page 1 of that question
// held neither vllm/_custom_ops.py nor csrc/layernorm_kernels.cu, with the 505 bridged edges in the graph.
//
// THE RULE. A definition is a SEED when it has a binding edge (either end) and the question spells its name: the name's
// identifier subtokens (>= kBindHopMinNameWords of them) appear contiguously among the question's subtokens (`rms_norm`,
// `rms norm`, `RmsNorm` all spell rms_norm; "rms … norm" does not). Each row is one FOREIGN-SIDE caller of a seeded binding —
// the seed itself when it is the caller, else every caller of the seed's binding — with the C/C++ definitions that caller binds:
// every one the resolver bound (a CPU and a CUDA build may register the same op, and both are listed: never one picked), or,
// when only the target side is named, just the named targets. A caller in a test path is not listed. The question words are
// the gate (the registrar's <reg> precedent, regindex.h: "the question names the key or a registered name"), so a ranked row
// that merely has a binding edge prints nothing.
//
// WHAT IT NEVER DOES. It is spliced after the ranked rows were chosen (the <reg> splice point, just inside </sigs>): no ranked row
// moves, none is removed, so an ambiguous binding (several targets, the caller's amb=) can never push a real row off the page.
// It is not a new route: the route, the ranking and every other section are untouched. A tree with no binding edge never
// reaches the row builder (Graph::outProv holds no 2), so its answers are byte-identical. The name-exact route already prints
// the binding as a <c prov="binding"> callee row of the body and its <callers>, so it carries none of this.
// RIPWIRE_NO_BIND_HOP (any value) turns it off: the A/B handle.

#include "filter.h"         // isTestPath — test callers are not listed
#include "forcallerhop.h"   // forTaskIdentWords — the question's identifier runs
#include "graph.h"          // Graph::outOff / outTargets / outProv
#include "lexical.h"        // subtokens — the one identifier splitter
#include "memberowner.h"    // MemberOwners / qualifiedMemberName — n= as the callers verb prints it
#include "model.h"
#include "serialize.h"      // escapeXml, lensRowPath, mayCarryEndLine

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace rw
{

inline constexpr std::uint8_t kProvBinding         = 2u;   // Graph::outProv's A4-R5 cross-language FFI binding (provLabel "binding")
inline constexpr std::size_t  kBindHopMinNameWords = 2;    // a one-word name (`add`, `copy`) is a word the question uses, not a name it spells
inline constexpr std::size_t  kBindHopRows         = 3;    // <bind> rows per answer (a spew guard; bind_more= counts the rest)
inline constexpr std::size_t  kBindHopTargets      = 4;    // targets listed per row (to_more= counts the rest)

inline bool forBindHopOn()
{
    return std::getenv( "RIPWIRE_NO_BIND_HOP" ) == nullptr;
}

inline constexpr std::string_view kForCompactBindHopLegend =
    "; bind n= p= a Python/JS function whose cross-language binding (torch.ops, pybind11, ctypes) the question names, to= the C/C++"
    " definitions it binds to (all the resolver bound: a CPU and a CUDA build may both register one op, only the named ones when the"
    " question names the C/C++ side), to_n= their names in to= order where they differ from n= (one name when shared),"
    " to_more=/bind_more= targets/rows not shown, test callers not listed, a static binding match, not proof which target runs";
inline constexpr std::string_view kForBindHopLegend =
    "; bind rows: the question spells the name of a function joined by a cross-language binding (a torch.ops registration, pybind11,"
    " ctypes or extern C), so each row is a Python/JS function on the binding's calling side (n= its name, p= its file:first-last"
    " line) with to= the C/C++ definitions that binding reaches (every one the resolver bound, since a CPU and a CUDA build may"
    " register the same op, or, when only the C/C++ side is named, the named definitions), to_n= the C/C++ names in to= order where"
    " they differ from n= (written once when every target shares it), to_more= targets not listed, bind_more= rows not shown, callers"
    " in test paths are not listed, a static binding match at the call site, not proof which target runs on a given build";
static_assert( kForCompactBindHopLegend.find( ';', 1 ) == std::string_view::npos && kForBindHopLegend.find( ';', 1 ) == std::string_view::npos,
               "one clause each: a ';' inside would split it (the legend's clause separator)" );

namespace bindhop_detail
{

struct BindEdge
{
    NodeId from = kNoNode;   // the calling side (Python / JS)
    NodeId to   = kNoNode;   // the bound C/C++ definition
};

// Every binding edge, in (from, to) order: the CSR walk is from-major and its targets ascend within a source. Empty without the
// overlay (Graph::outProv empty) or without a binding value in it.
inline std::vector<BindEdge> bindingEdges( const Graph& g )
{
    std::vector<BindEdge> out;
    if( g.outProv.empty() || g.outOff.empty() )
    {
        return out;
    }
    const std::size_t nodes = g.outOff.size() - 1;
    for( std::size_t u = 0; u < nodes; ++u )
    {
        const std::size_t end = std::min<std::size_t>( g.outOff[ u + 1 ], g.outProv.size() );
        for( std::size_t e = g.outOff[u]; e < end; ++e )
        {
            if( g.outProv[e] == kProvBinding )
            {
                out.push_back( BindEdge{ NodeId( u ), g.outTargets[e] } );
            }
        }
    }
    return out;
}

// Does the question (its subtokens, in order) spell `name`: >= kBindHopMinNameWords subtokens, contiguous?
inline bool questionSpells( const std::vector<std::string>& taskWords, std::string_view name, std::vector<std::string>& scratch )
{
    scratch.clear();
    subtokens( name, scratch );
    return scratch.size() >= kBindHopMinNameWords && !std::ranges::search( taskWords, scratch ).empty();
}

// file:first-last of a definition (the last line only when its span is a trusted code span), root-relative like every --for row
inline std::string defLocation( const IngestResult& ing, NodeId id, std::string_view rootArg )
{
    const Symbol& s = ing.symbols[id];
    std::string   x = lensRowPath( ing, s.fileId, rootArg ) + ":" + std::to_string( s.line );
    if( s.loc > 1 && mayCarryEndLine( s ) )
    {
        x += "-" + std::to_string( s.line + s.loc - 1 );
    }
    return x;
}

struct BindRow
{
    NodeId              caller = kNoNode;
    bool                named  = false;   // the question spells the caller itself (all its targets ride)
    std::vector<NodeId> targets;          // the named targets, when only the target side is named
};

// The rows: each non-test caller of a seeded binding once, the named callers first, then by path and line.
inline std::vector<BindRow> bindRows( const IngestResult& ing, std::span<const BindEdge> edges, const std::vector<std::string>& taskWords )
{
    std::vector<BindRow>     rows;
    std::vector<std::string> scratch;
    const auto spells = [ & ]( NodeId id ) { return questionSpells( taskWords, ing.symbols[id].name, scratch ); };
    for( const BindEdge& e : edges )
    {
        const bool callerNamed = spells( e.from );
        if( !callerNamed && !spells( e.to ) )
        {
            continue;
        }
        if( isTestPath( rootRelPath( ing, ing.symbols[ e.from ].fileId ) ) )
        {
            continue;
        }
        if( rows.empty() || rows.back().caller != e.from )   // edges are from-major: one caller's edges are adjacent
        {
            rows.push_back( BindRow{ e.from, callerNamed, {} } );
        }
        rows.back().targets.push_back( e.to );
    }
    const auto key = [ & ]( const BindRow& r )
    {
        const Symbol& s = ing.symbols[ r.caller ];
        return std::tuple( !r.named, rootRelPath( ing, s.fileId ), s.line, r.caller );
    };
    std::ranges::sort( rows, [ & ]( const BindRow& a, const BindRow& b ) { return key( a ) < key( b ); } );
    return rows;
}

// A named caller's targets are ALL of its binding targets (the edges' to, in order); an unnamed caller keeps the named ones.
inline std::vector<NodeId> rowTargets( const BindRow& r, std::span<const BindEdge> edges )
{
    if( !r.named )
    {
        return r.targets;
    }
    std::vector<NodeId> all;
    for( const BindEdge& e : edges )
    {
        if( e.from == r.caller )
        {
            all.push_back( e.to );
        }
    }
    return all;
}

}   // namespace bindhop_detail

// The <bind> rows of `task` over `g`'s binding edges; "" when the tree has none or the question names none.
inline std::string renderBindRows( const IngestResult& ing, const Graph& g, std::string_view task, std::string_view rootArg )
{
    using namespace bindhop_detail;
    const std::vector<BindEdge> edges = bindingEdges( g );
    if( edges.empty() )
    {
        return {};
    }
    std::vector<std::string> taskWords;
    for( const std::string& w : forTaskIdentWords( task ) )
    {
        subtokens( w, taskWords );
    }
    const std::vector<BindRow> rows = bindRows( ing, edges, taskWords );
    if( rows.empty() )
    {
        return {};
    }
    const MemberOwners owners( ing );
    std::vector<char>  esc;
    std::string        out;
    const std::size_t  shown = std::min( rows.size(), kBindHopRows );
    for( std::size_t k = 0; k < shown; ++k )
    {
        const Symbol&             s       = ing.symbols[ rows[k].caller ];
        const std::vector<NodeId> targets = rowTargets( rows[k], edges );
        const std::size_t         listed  = std::min( targets.size(), kBindHopTargets );
        std::string               to;
        std::string               toNames;
        bool                      renamed = false;
        bool                      shared  = true;   // every listed target has the first one's name: to_n= writes it once
        for( std::size_t t = 0; t < listed; ++t )
        {
            const Symbol& ts = ing.symbols[ targets[t] ];
            to += t == 0 ? "" : ",";
            to += defLocation( ing, targets[t], rootArg );
            toNames += t == 0 ? "" : ",";
            toNames += ts.name;
            renamed = renamed || ts.name != s.name;
            shared  = shared && ts.name == ing.symbols[ targets.front() ].name;
        }
        if( shared )
        {
            toNames = ing.symbols[ targets.front() ].name;
        }
        out += "<bind n=\"";
        out += escapeXml( qualifiedMemberName( owners, s ), esc );
        out += "\" p=\"";
        out += escapeXml( defLocation( ing, rows[k].caller, rootArg ), esc );
        out += "\" to=\"";
        out += escapeXml( to, esc );
        out += "\"";
        if( renamed )
        {
            out += " to_n=\"";
            out += escapeXml( toNames, esc );
            out += "\"";
        }
        if( targets.size() > listed )
        {
            out += " to_more=\"" + std::to_string( targets.size() - listed ) + "\"";
        }
        if( k + 1 == shown && rows.size() > shown )
        {
            out += " bind_more=\"" + std::to_string( rows.size() - shown ) + "\"";
        }
        out += "/>";
    }
    return out;
}

// THE SPLICE: the <bind> rows go just inside the end of <sigs> (after the ranked rows, the <reg> splice point). Returns the bytes added.
inline std::size_t spliceBindRows( std::string& sigs, const IngestResult& ing, const Graph& g, std::string_view task, std::string_view rootArg )
{
    constexpr std::string_view kClose = "</sigs>";
    if( !sigs.ends_with( kClose ) )
    {
        return 0;
    }
    const std::string rows = renderBindRows( ing, g, task, rootArg );
    sigs.insert( sigs.size() - kClose.size(), rows );
    return rows.size();
}

}   // namespace rw
