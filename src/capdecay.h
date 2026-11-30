#pragma once

// capdecay.h — CAP-DECAY, the language-neutral core (lane CD-1a; design of record tmp/orch-1129/cap-decay/DESIGN.md).
//
// A cap is a claim about ONE call site: `dedupeQueryTerms( qToks, kMaxUniqueQueryTerms )` bounds the work of the path that
// goes through it, and says nothing about a second path that re-derives the same input. This file finds, for every input
// cap a language reader reports, the ROOT of the capped operand (a parameter, a pinned field), every OTHER reader of that
// root (a loop whose driver derives from it over kept links, none of them capped), and how each reader scales:
//
//   P1   super-linear in the root: a membership scan over a collection the same loop grows (D7), or two nested loops whose
//        drivers both derive from the root. These are the rows (row=1 in the dump).
//   ?    order unknown without a callee's order word (stage 2): a callee that scans and grows its argument, a costly callee
//        (reach.h) per element. Listed, never a row.
//   linear / bounded   one pass, or a loop its own constant bounds. Listed and counted, never a row.
//
// The walk is lazy and cap-seeded: up from the cap's operand to the ancestors that name its root (<= kMaxHops calls), then
// down from each ancestor, lowest first, to the readers (<= kMaxHops calls), with at most kWalkBudget functions visited per
// cap, disclosed as walk_capped=. A link outside the closed list (DESIGN §2.2) is LOST: no row is ever printed with a guessed
// root, and every loss is counted by cause on the dump's header. This file never reads tokens: the language reader
// (capdecay_cpp.h for C/C++) fills the FnModel records and resolves each function's links.
//
// CD-1a is dump-only: nothing here writes a snapshot record, a row, a facet or a cache entry. quality.h calls the reader
// only when RW_CAPDECAY_DUMP is set, so with it unset every answer is byte-identical.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "model.h"
#include "caplang.h"
#include "infra/emit.h"   // rw::emitTo — the dump's one writer
#include "reach.h"        // ReachTree (the binder's verdicts, the costly summaries), Bind

namespace rw::capdecay
{

inline constexpr std::uint32_t kNone       = UINT32_MAX;
inline constexpr std::uint8_t  kMaxHops    = 6;     // DESIGN §2.2: calls up from the cap, and calls down from the meeting point
inline constexpr std::size_t   kWalkBudget = 512;   // functions one cap's walk may visit; a cut walk keeps its rows and says so
inline constexpr std::size_t   kGrowRounds = 3;     // DESIGN §2.3: `grows` through at most three levels of callees
inline constexpr std::uint8_t  kParamBits  = 0x7F;  // parameters 0..6 (reach.h kMaxParams)
inline constexpr std::uint8_t  kFieldBit   = 0x80;  // upMask bit 7: derives from a field or member state
inline constexpr std::uint8_t  kMaxParams  = 7;

using VarId                     = std::uint16_t;
inline constexpr VarId kNoVar   = 0xFFFF;
inline constexpr std::size_t kMaxVars = 0xFFF0;   // a function with more names than this stops declaring (counted, see FnModel::varsCut)

enum class VarKind : std::uint8_t
{
    Param,
    Local,
    Field,   // a member chain the reader pinned to one field (ing.fields), or member state named alone
};

struct Var
{
    std::string_view name;
    std::uint32_t    declTok = 0;       // the declaring token (parameters: the body's first token)
    std::uint32_t    field   = kNone;   // VarKind::Field: the FieldId
    VarKind          kind    = VarKind::Local;
    std::uint8_t     param   = 0xFF;    // VarKind::Param: its index
    bool             byRef   = false;   // a reference or pointer local / parameter: a member chain on it is a field read
};

// The kept links of DESIGN §2.2. A reducer, an element, an unproven call result and everything else are not links: they are
// LostUse records with a cause.
enum class LinkKind : std::uint8_t
{
    Alias,
    View,
    Copy,
    Move,
    Fill,         // the destination is appended to in a loop whose driver is the source
    OutArg,       // g( x, y ): the callee grows its parameter y from x (T2)
    CallResult,   // y = g( x ): the callee's result grows with x (T2)
};
inline constexpr std::array<std::string_view, 7> kLinkNames = { "alias", "view", "copy", "move", "fill", "out-arg", "call-result" };
inline constexpr bool isT2( LinkKind k ) noexcept
{
    return k == LinkKind::OutArg || k == LinkKind::CallResult;
}

enum class Lost : std::uint8_t
{
    Bind,         // the call is not bound over a certain edge (reach.h Bind), or the bound callee has no body
    Reducer,      // a scalar read of the root: size, empty, find, an element ... (on purpose)
    Unpinned,     // a member chain whose field name more than one owner declares
    CallResult,   // a call result or out-argument whose `grows` is not proven
    Other,        // an expression shape outside the closed list (an operator, a global, a lambda capture)
    Capped,       // the link goes through a cap (not a loss: the path is bounded); counted as through_cap
    Recursion,    // a self call
    Depth,        // past kMaxHops calls
    Budget,       // past kWalkBudget functions
};
inline constexpr std::size_t kLostCount = 9;
inline constexpr std::array<std::string_view, kLostCount> kLostNames = { "bind", "reducer", "unpinned", "callresult", "other", "capped", "recursion", "depth", "budget" };

struct Src
{
    VarId         var  = kNoVar;
    LinkKind      kind = LinkKind::Alias;
    std::uint32_t call = kNone;   // OutArg / CallResult: the call site (FnModel::calls) whose `grows` keeps the link
};

struct LostUse
{
    VarId var   = kNoVar;
    Lost  cause = Lost::Other;
};

// What one expression keeps and loses: [srcBegin, srcEnd) in FnModel::srcs, [lostBegin, lostEnd) in FnModel::lost.
struct ExprFacts
{
    std::uint32_t srcBegin = 0, srcEnd = 0, lostBegin = 0, lostEnd = 0;
};

struct Link
{
    VarId         dst  = kNoVar;
    VarId         src  = kNoVar;
    LinkKind      kind = LinkKind::Alias;
    std::uint32_t call = kNone;
};

struct CallArg
{
    std::uint32_t    first = 0, last = 0;   // token range, inclusive; first > last for an empty argument
    ExprFacts        facts;
    std::string_view constName;             // the constant K when the argument is one (a cap's limit)
    VarId            plainVar = kNoVar;     // the argument is exactly this variable
    bool             literal  = false;      // a number, string, char or bool
    bool             lambda   = false;
};

struct CallSite
{
    std::string_view name;
    std::uint32_t    byte      = 0;
    std::uint32_t    tok       = 0;       // the callee name token
    std::uint32_t    close     = 0;       // the closing parenthesis
    std::uint32_t    argBegin  = 0, argEnd = 0;   // FnModel::args, receiver excluded
    std::uint32_t    loop      = kNone;   // innermost enclosing loop
    std::uint32_t    target    = kNone;   // the bound callee's model (Tree::fns) over a certain edge
    std::uint32_t    cap       = kNone;   // FnModel::caps, when this call is a form-A cap site
    reach::Bind      bind      = reach::Bind::Unbound;
    bool             inRepo    = false;   // the reach module recorded a call fact here (an in-repo callable's name)
    bool             member    = false;
};

struct Loop
{
    std::uint32_t tok       = 0;       // the loop keyword (or the visitor call's name)
    std::uint32_t bodyFirst = 0, bodyLast = 0;
    std::uint32_t byte      = 0;
    std::uint32_t parent    = kNone;
    std::uint32_t drvFirst  = 0, drvLast = 0;   // the token range the driver is read from (iterable, or the size read)
    ExprFacts     driver;
    bool          boundedConst = false;   // the header compares against a constant: D4 Constant / exit-coupled
    bool          visitor      = false;   // a lambda handed to a call beside the collection it visits
    std::uint32_t visitorCall  = kNone;   // visitor: the call whose other arguments are the driver
};

// `dst` is initialized or assigned from the expression [first, last] (resolved into links each round).
struct Assign
{
    VarId         dst   = kNoVar;
    std::uint32_t first = 0, last = 0;
};

// A membership scan (D7's read) or an append (D7's write, or a fill) on a collection, keyed by the collection's spelling.
struct CollSite
{
    std::string      coll;          // the receiver chain without spaces: "out.uniqueToks"
    std::string_view root;          // its first name
    std::uint32_t    tok  = 0;
    std::uint32_t    loop = kNone;
    std::uint32_t    call = kNone;  // a grow through a call whose callee appends to that argument
};

// `coll.size() < limit` (either side, any order operator): the D4 bound on a grown collection.
struct SizeGuard
{
    std::string   coll;
    std::uint32_t tok        = 0;
    std::uint8_t  limitParam = 0xFF;
    bool          limitConst = false;
};

enum class CapForm : std::uint8_t
{
    CallArg,   // A: f( X, K ) where f's parameter is a requested limit on a collection it grows
    Clamp,     // B: min( X.size(), K ), X.resize( min( .. ) )
    Cut,       // D: X.substr( 0, K ), X.first( K ), X.resize( K )
};
inline constexpr std::array<std::string_view, 3> kCapFormNames = { "A", "B", "D" };

enum class CapClass : std::uint8_t
{
    Input,
    Display,
    Unknown,
};
inline constexpr std::array<std::string_view, 3> kCapClassNames = { "input", "display", "unknown" };

struct CapSite
{
    CapForm          form = CapForm::Clamp;
    std::string_view constName;
    std::uint32_t    tok     = 0;
    std::uint32_t    byte    = 0;
    std::uint32_t    opFirst = 0, opLast = 0;   // the capped operand's tokens
    ExprFacts        operand;
    std::uint32_t    call    = kNone;           // form A: the call site
    bool             feedsWork = false;         // T-result: a loop driver, an allocation size or an in-repo callee reads the result
    std::string_view feeds;                     // why: "loop", "call", "alloc", "return", "sink" (a CapLang sink call), "none" (no use found)
};

// Per function: what the callee side of a link needs (DESIGN §2.3, §3.2), one bit per parameter.
struct GrowFacts
{
    std::uint8_t                  ret     = 0;    // the return value grows with parameter i
    std::array<std::uint8_t, 7>   out{};          // out[b]: written parameter b grows with parameter i
    std::uint8_t                  appends = 0;    // the body appends to parameter i
    std::uint8_t                  iter    = 0;    // a loop's driver derives from parameter i
    std::uint8_t                  capsOut = 0;    // a cap in the body bounds a collection derived from parameter i
    std::uint8_t                  limit   = 0;    // parameter i bounds the size of a collection the body grows
    std::uint8_t                  scanGrow = 0;   // the body both scans and grows parameter i (D7 through a callee, stage 2)

    bool operator==( const GrowFacts& ) const = default;
};

struct FnModel
{
    NodeId                    fn   = kNoNode;
    std::uint32_t             file = 0;
    std::uint8_t              paramCount   = 0;
    std::uint8_t              writableMask = 0;
    bool                      varsCut      = false;
    std::uint16_t             paramsCut     = 0;   // parameters past kMaxParams (no var)
    std::uint16_t             loopsNoDriver = 0;   // loops whose driver the reader could not name (never a reader)
    std::vector<Var>          vars;
    std::vector<CallSite>     calls;
    std::vector<CallArg>      args;
    std::vector<Loop>         loops;
    std::vector<CollSite>     scans, grows;
    std::vector<SizeGuard>    guards;
    std::vector<CapSite>      caps;
    std::vector<VarId>        returned;     // locals or parameters a `return name;` hands back
    std::vector<Assign>       assigns;
    std::vector<VarId>        cappedVars;   // resized in place to a constant (forms B / D): every later use is through the cap
    std::vector<std::pair<std::uint32_t, VarId>> fieldVars;   // FieldId -> its var, made on first use
    std::uint32_t             bodyFirst = 0, bodyLast = 0;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> holes;   // token ranges of definitions nested in the body (read on their own)
    // resolved each round by the language reader
    std::vector<Link>         links;
    std::vector<Src>          srcs;
    std::vector<LostUse>      lost;
    std::vector<std::uint8_t> upMask;       // per var: the parameters (bits 0-6) and field state (bit 7) it derives from
    GrowFacts                 grow;
};

// Honesty counts, every one on the dump's header.
struct CapCounts
{
    std::size_t files = 0, filesUnread = 0, fns = 0, fnsNoBody = 0, varsCut = 0, paramsCut = 0, loopsNoDriver = 0, offFiles = 0;
    std::size_t growUnconverged = 0, feedsNone = 0;   // functions whose grow facts still moved in the last round (deeper links lost)
    std::size_t caps = 0, inputCaps = 0, displayCaps = 0, unknownCaps = 0, limitOpen = 0;
    std::size_t roots = 0, readers = 0, rows = 0, bounded = 0, linear = 0, orderUnknown = 0, throughCap = 0, walkCapped = 0;
    std::array<std::size_t, kLostCount> lost{};
    double      modelMs = 0, walkMs = 0;
};

// The root a reader meets the cap at.
struct Root
{
    std::uint32_t fn    = kNone;   // the meeting function (Tree::fns)
    VarId         var   = kNoVar;  // a parameter or a field var of it
    std::uint8_t  hops  = 0;       // calls up from the cap's function
};

enum class ReaderClass : std::uint8_t
{
    QuadraticD7,     // P1: a scan over a collection this loop grows
    QuadraticNest,   // P1: two nested loops over the root
    ScanRoot,        // P1: a scan over the root per element of the root
    CalleeScanGrow,  // ?: a callee scans and grows an argument per element (stage 2)
    CostlyCallee,    // ?: a costly callee (reach.h) per element (stage 2)
    Bounded,         // the loop or the grown collection is bounded by a constant (D4)
    Linear,
};
inline constexpr std::array<std::string_view, 7> kReaderClassNames = { "d7", "nest", "scan-root", "callee-scan-grow", "costly-callee", "bounded", "linear" };

struct Reader
{
    std::uint32_t fn   = kNone;
    std::uint32_t loop = kNone;
    std::size_t   root = 0;      // index into the cap's roots
    ReaderClass   cls  = ReaderClass::Linear;
    std::uint8_t  hopsDown = 0;
    bool          t2   = false;
    std::string   via;
    std::string   why;
};

struct CapResult
{
    std::uint32_t      fn  = kNone;
    std::uint32_t      cap = kNone;   // FnModel::caps
    CapClass           cls = CapClass::Unknown;
    std::vector<Root>  roots;
    std::vector<Reader> readers;
    std::vector<std::uint32_t> through;   // functions where this cap's walk met a cap (a cap call, a capped var): sorted, unique
    bool               walkCapped = false;
    std::size_t        fnsVisited = 0;
};

struct FieldInfo
{
    std::uint32_t id     = kNone;   // FieldId when one field of the name exists
    bool          pinned = false;
};

// The whole module for one side of a qd run.
struct Tree
{
    std::vector<FnModel>       fns;
    std::vector<std::uint32_t> modelOf;                       // NodeId -> Tree::fns index, or kNone
    std::vector<std::uint32_t> callerOff, callerFn, callerCall;   // CSR: the certain call sites that target each model
    std::vector<std::string>   fieldOwner;                    // FieldId -> "Owner.field" (filled for the fields the walk names)
    std::vector<CapResult>     results;
    CapCounts                  counts;
};

// ─── per-function analysis (language-neutral, over a resolved model) ────────────────────────────────────────────────

inline std::span<const Src> srcsOf( const FnModel& m, const ExprFacts& e ) noexcept
{
    return { m.srcs.data() + e.srcBegin, e.srcEnd - e.srcBegin };
}

inline std::span<const LostUse> lostOf( const FnModel& m, const ExprFacts& e ) noexcept
{
    return { m.lost.data() + e.lostBegin, e.lostEnd - e.lostBegin };
}

inline std::span<const CallArg> argsOf( const FnModel& m, const CallSite& c ) noexcept
{
    return { m.args.data() + c.argBegin, c.argEnd - c.argBegin };
}

// upMask: what every var derives from, closed over the kept links (a fixpoint; link counts are small per function).
inline void computeUpMasks( FnModel& m )
{
    m.upMask.assign( m.vars.size(), 0 );
    for( std::size_t v = 0; v < m.vars.size(); ++v )
    {
        const Var& var = m.vars[v];
        if( var.kind == VarKind::Param && var.param < kMaxParams )
        {
            m.upMask[v] = std::uint8_t( 1u << var.param );
        }
        else if( var.kind == VarKind::Field )
        {
            m.upMask[v] = kFieldBit;
        }
    }
    for( std::size_t round = 0; round <= m.links.size(); ++round )
    {
        bool changed = false;
        for( const Link& l : m.links )
        {
            const std::uint8_t next = std::uint8_t( m.upMask[l.dst] | m.upMask[l.src] );
            changed = changed || next != m.upMask[l.dst];
            m.upMask[l.dst] = next;
        }
        if( !changed )
        {
            break;
        }
    }
}

inline std::uint8_t maskOfExpr( const FnModel& m, const ExprFacts& e ) noexcept
{
    std::uint8_t mask = 0;
    for( const Src& s : srcsOf( m, e ) )
    {
        mask |= m.upMask[s.var];
    }
    return mask;
}

inline bool tokWithin( std::uint32_t tok, const Loop& l ) noexcept
{
    return tok >= l.bodyFirst && tok <= l.bodyLast;
}

inline std::uint8_t paramBitOfRoot( const FnModel& m, std::string_view root ) noexcept
{
    for( const Var& v : m.vars )
    {
        if( v.kind == VarKind::Param && v.name == root && v.param < kMaxParams )
        {
            return std::uint8_t( 1u << v.param );
        }
    }
    return 0;
}

// The callee-side facts of one function from its resolved links (DESIGN §2.3 `grows`, §3.2 `capsOut`, form A's limit).
inline GrowFacts growFactsOf( const FnModel& m, std::span<const FnModel> all )
{
    GrowFacts f;
    for( const VarId r : m.returned )
    {
        f.ret |= std::uint8_t( m.upMask[r] & kParamBits );
    }
    for( const Var& v : m.vars )
    {
        if( v.kind == VarKind::Param && v.param < kMaxParams && ( m.writableMask >> v.param & 1u ) != 0 )
        {
            const VarId id = VarId( &v - m.vars.data() );
            f.out[v.param] = std::uint8_t( m.upMask[id] & kParamBits & ~( 1u << v.param ) );
        }
    }
    for( const CollSite& g : m.grows )
    {
        f.appends |= paramBitOfRoot( m, g.root );
    }
    for( const CallSite& c : m.calls )
    {
        if( c.target == kNone )
        {
            continue;
        }
        const std::span<const CallArg> args = argsOf( m, c );
        for( std::size_t j = 0; j < args.size() && j < kMaxParams; ++j )
        {
            if( ( all[c.target].grow.appends >> j & 1u ) != 0 && args[j].plainVar != kNoVar && m.vars[args[j].plainVar].kind == VarKind::Param )
            {
                f.appends |= std::uint8_t( 1u << m.vars[args[j].plainVar].param );
            }
        }
    }
    for( const Loop& l : m.loops )
    {
        f.iter |= std::uint8_t( maskOfExpr( m, l.driver ) & kParamBits );
    }
    for( const CapSite& c : m.caps )
    {
        f.capsOut |= std::uint8_t( maskOfExpr( m, c.operand ) & kParamBits );
    }
    for( const SizeGuard& g : m.guards )
    {
        if( g.limitParam < kMaxParams && std::ranges::any_of( m.grows, [ & ]( const CollSite& s ) { return s.coll == g.coll; } ) )
        {
            f.limit |= std::uint8_t( 1u << g.limitParam );
        }
    }
    for( const CollSite& s : m.scans )
    {
        if( std::ranges::any_of( m.grows, [ & ]( const CollSite& g ) { return g.coll == s.coll; } ) )
        {
            f.scanGrow |= paramBitOfRoot( m, s.root );
        }
    }
    return f;
}

// ─── the walk ──────────────────────────────────────────────────────────────────────────────────────────────────────────

// The closure of one var inside one function over the kept links, with the link each var was reached by (for via=).
struct Closure
{
    std::vector<VarId>         order;    // reached vars, start first
    std::vector<std::uint32_t> byLink;   // per var: the link that reached it (kNone: the start, or not reached)
    std::vector<char>          in;       // per var: reached
};

inline Closure closureDown( const FnModel& m, VarId start )
{
    Closure c;
    c.in.assign( m.vars.size(), 0 );
    c.byLink.assign( m.vars.size(), kNone );
    c.order.push_back( start );
    c.in[start] = 1;
    for( std::size_t i = 0; i < c.order.size(); ++i )
    {
        const VarId v = c.order[i];
        for( std::uint32_t li = 0; li < m.links.size(); ++li )
        {
            const Link& l = m.links[li];
            if( l.src == v && c.in[l.dst] == 0 )
            {
                c.in[l.dst]     = 1;
                c.byLink[l.dst] = li;
                c.order.push_back( l.dst );
            }
        }
    }
    return c;
}

// The vars an up-walk names inside one function: start, then each link's source when its destination is reached.
inline std::vector<VarId> closureUp( const FnModel& m, std::span<const VarId> start )
{
    std::vector<char>  in( m.vars.size(), 0 );
    std::vector<VarId> order;
    for( const VarId v : start )
    {
        if( in[v] == 0 )
        {
            in[v] = 1;
            order.push_back( v );
        }
    }
    for( std::size_t i = 0; i < order.size(); ++i )
    {
        for( const Link& l : m.links )
        {
            if( l.dst == order[i] && in[l.src] == 0 )
            {
                in[l.src] = 1;
                order.push_back( l.src );
            }
        }
    }
    return order;
}

// The path from the closure's start to `v`, spelled for via=: "> words > lowerWords", a T2 link as "> g() > name".
inline std::string pathSpelling( const FnModel& m, const Closure& c, VarId v, bool& t2 )
{
    std::vector<std::string> steps;
    for( VarId at = v; c.byLink[at] != kNone; )
    {
        const Link& l = m.links[ c.byLink[at] ];
        steps.push_back( std::string( m.vars[at].name ) );
        if( isT2( l.kind ) && l.call != kNone )
        {
            steps.push_back( std::string( m.calls[l.call].name ) + "()" );
            t2 = true;
        }
        at = l.src;
    }
    std::string out;
    for( auto it = steps.rbegin(); it != steps.rend(); ++it )
    {
        out += " > ";
        out += *it;
    }
    return out;
}

// One node of a cap's down-walk: a var of one function reached from the meeting point.
struct WalkNode
{
    std::uint32_t fn     = kNone;
    VarId         var    = kNoVar;
    std::size_t   root   = 0;
    std::uint32_t entry  = kNone;   // the caller's call site that passed it (kNone at the meeting point)
    std::uint32_t caller = kNone;   // the caller's model
    std::uint8_t  hops   = 0;
    bool          t2     = false;
    std::string   via;
};

struct CapWalk
{
    const Tree&             tree;
    const reach::ReachTree& reach;
    const IngestResult&     ing;
    CapCounts&              counts;
    CapResult&              out;
    std::vector<std::uint64_t> fnSeen;   // models visited by this cap's walk, sorted (at most kWalkBudget: the budget counts these)
    std::vector<std::uint64_t> nodeSeen; // (model << 16 | var), sorted on insert: one visit per var
    std::vector<std::uint64_t> readerSeen;

    static std::uint64_t key( std::uint32_t fn, std::uint32_t var ) noexcept { return ( std::uint64_t( fn ) << 16 ) | var; }

    static bool insertSorted( std::vector<std::uint64_t>& v, std::uint64_t k )
    {
        const auto it = std::lower_bound( v.begin(), v.end(), k );
        if( it != v.end() && *it == k )
        {
            return false;
        }
        v.insert( it, k );
        return true;
    }

    bool visitFn( std::uint32_t fn )
    {
        if( std::ranges::binary_search( fnSeen, std::uint64_t( fn ) ) )
        {
            return true;
        }
        if( out.fnsVisited >= kWalkBudget )
        {
            ++counts.lost[ std::size_t( Lost::Budget ) ];
            out.walkCapped = true;
            return false;
        }
        insertSorted( fnSeen, fn );
        ++out.fnsVisited;
        return true;
    }

    std::string nameOf( std::uint32_t fn, VarId v ) const
    {
        const FnModel& m = tree.fns[fn];
        const Var&     var = m.vars[v];
        if( var.kind == VarKind::Field && var.field < tree.fieldOwner.size() && !tree.fieldOwner[var.field].empty() )
        {
            return tree.fieldOwner[var.field];
        }
        return ing.symbols[m.fn].name + "." + std::string( var.name );
    }

    // ── up: the ancestors that name the cap operand's root ──
    void climb()
    {
        const FnModel& cm = tree.fns[out.fn];
        const CapSite& cap = cm.caps[out.cap];
        for( const LostUse& l : lostOf( cm, cap.operand ) )
        {
            ++counts.lost[ std::size_t( l.cause ) ];
        }
        std::vector<VarId> start;
        for( const Src& s : srcsOf( cm, cap.operand ) )
        {
            start.push_back( s.var );
        }
        struct Up
        {
            std::uint32_t      fn;
            std::vector<VarId> vars;
            std::uint8_t       hops;
        };
        std::vector<Up> queue;
        queue.push_back( { out.fn, start, 0 } );
        visitFn( out.fn );
        std::vector<std::uint64_t> rootSeen;
        for( std::size_t qi = 0; qi < queue.size(); ++qi )
        {
            const Up        up = queue[qi];
            const FnModel&  m  = tree.fns[up.fn];
            for( const VarId v : closureUp( m, up.vars ) )
            {
                const Var& var = m.vars[v];
                if( ( var.kind != VarKind::Param && var.kind != VarKind::Field ) || !insertSorted( rootSeen, key( up.fn, v ) ) )
                {
                    continue;
                }
                out.roots.push_back( { up.fn, v, up.hops } );
                if( var.kind == VarKind::Field || up.hops >= kMaxHops )
                {
                    counts.lost[ std::size_t( Lost::Depth ) ] += var.kind == VarKind::Param ? 1u : 0u;
                    continue;
                }
                for( std::uint32_t ci = tree.callerOff[up.fn]; ci < tree.callerOff[up.fn + 1]; ++ci )
                {
                    const std::uint32_t caller = tree.callerFn[ci];
                    const FnModel&      pm     = tree.fns[caller];
                    const CallSite&     site   = pm.calls[ tree.callerCall[ci] ];
                    const std::span<const CallArg> args = argsOf( pm, site );
                    if( var.param >= args.size() || caller == up.fn || !visitFn( caller ) )
                    {
                        continue;
                    }
                    Up next{ caller, {}, std::uint8_t( up.hops + 1 ) };
                    for( const Src& s : srcsOf( pm, args[var.param].facts ) )
                    {
                        next.vars.push_back( s.var );
                    }
                    for( const LostUse& l : lostOf( pm, args[var.param].facts ) )
                    {
                        ++counts.lost[ std::size_t( l.cause ) ];
                    }
                    if( !next.vars.empty() )
                    {
                        queue.push_back( std::move( next ) );
                    }
                }
            }
        }
        std::stable_sort( out.roots.begin(), out.roots.end(), []( const Root& a, const Root& b ) { return a.hops < b.hops; } );
    }

    // The functions reachable from `from` over certain calls, at most kMaxHops calls away (a Field root's readers), each with
    // its call depth, sorted by function. Breadth-first, so a function's depth is its shortest call distance. A function
    // past the hop bound is not entered (counted: lost depth=).
    std::vector<std::pair<std::uint32_t, std::uint8_t>> reachableFrom( std::uint32_t from )
    {
        std::vector<std::pair<std::uint32_t, std::uint8_t>> order{ { from, 0 } };
        std::vector<std::uint64_t>                          seen{ from };
        for( std::size_t i = 0; i < order.size(); ++i )
        {
            const auto [ fn, depth ] = order[i];
            for( const CallSite& c : tree.fns[fn].calls )
            {
                if( c.target == kNone || std::ranges::binary_search( seen, std::uint64_t( c.target ) ) )
                {
                    continue;
                }
                if( depth >= kMaxHops )
                {
                    ++counts.lost[ std::size_t( Lost::Depth ) ];
                    continue;
                }
                insertSorted( seen, c.target );
                order.push_back( { c.target, std::uint8_t( depth + 1 ) } );
            }
        }
        std::ranges::sort( order );
        return order;
    }

    // ── down: from every root, lowest first, to the readers ──
    void descend()
    {
        std::vector<WalkNode> nodes;
        for( std::size_t ri = 0; ri < out.roots.size(); ++ri )
        {
            const Root&    r = out.roots[ri];
            const FnModel& m = tree.fns[r.fn];
            if( m.vars[r.var].kind == VarKind::Param )
            {
                nodes.push_back( { r.fn, r.var, ri, kNone, kNone, 0, false, nameOf( r.fn, r.var ) } );
                continue;
            }
            for( const auto& [ fn, depth ] : reachableFrom( r.fn ) )
            {
                const FnModel& fm = tree.fns[fn];
                for( VarId v = 0; v < fm.vars.size(); ++v )
                {
                    if( fm.vars[v].kind == VarKind::Field && fm.vars[v].field == m.vars[r.var].field )
                    {
                        // hops starts at the call depth: a field reader's down hops share the one kMaxHops bound.
                        nodes.push_back( { fn, v, ri, kNone, kNone, depth, false, nameOf( r.fn, r.var ) + " @" + ing.symbols[fm.fn].name } );
                    }
                }
            }
        }
        for( std::size_t ni = 0; ni < nodes.size(); ++ni )
        {
            if( !insertSorted( nodeSeen, key( nodes[ni].fn, nodes[ni].var ) ) || !visitFn( nodes[ni].fn ) )
            {
                continue;
            }
            visitNode( nodes, ni );
        }
    }

    void visitNode( std::vector<WalkNode>& nodes, std::size_t ni )
    {
        const WalkNode node = nodes[ni];
        const FnModel& m    = tree.fns[node.fn];
        const Closure  c    = closureDown( m, node.var );
        for( const LostUse& l : m.lost )
        {
            if( l.var < c.in.size() && c.in[l.var] != 0 )
            {
                ++( l.cause == Lost::Capped ? counts.throughCap : counts.lost[ std::size_t( l.cause ) ] );
                noteThrough( node.fn, l.cause == Lost::Capped );
            }
        }
        for( std::uint32_t li = 0; li < m.loops.size(); ++li )
        {
            for( const Src& s : srcsOf( m, m.loops[li].driver ) )
            {
                if( c.in[s.var] != 0 )
                {
                    noteReader( node, c, li, s.var );
                    break;
                }
            }
        }
        for( std::uint32_t ci = 0; ci < m.calls.size(); ++ci )
        {
            const CallSite&                site = m.calls[ci];
            const std::span<const CallArg> args = argsOf( m, site );
            for( std::size_t j = 0; j < args.size(); ++j )
            {
                const auto hit = std::ranges::find_if( srcsOf( m, args[j].facts ), [ & ]( const Src& s ) { return c.in[s.var] != 0; } );
                if( hit == srcsOf( m, args[j].facts ).end() )
                {
                    continue;
                }
                if( site.cap != kNone )
                {
                    ++counts.throughCap;   // the path goes through a cap: bounded, never walked
                    noteThrough( node.fn, true );
                    break;
                }
                if( site.target == kNone )
                {
                    counts.lost[ std::size_t( Lost::Bind ) ] += site.inRepo ? 1u : 0u;
                    break;
                }
                if( site.target == node.fn )
                {
                    ++counts.lost[ std::size_t( Lost::Recursion ) ];
                    break;
                }
                const FnModel& callee = tree.fns[site.target];
                const VarId    pv     = paramVar( callee, j );
                if( pv == kNoVar )
                {
                    ++counts.lost[ std::size_t( Lost::Other ) ];
                    continue;
                }
                if( node.hops >= kMaxHops )
                {
                    ++counts.lost[ std::size_t( Lost::Depth ) ];
                    continue;
                }
                bool        t2   = node.t2 || isT2( hit->kind );
                std::string path = pathSpelling( m, c, hit->var, t2 );
                if( isT2( hit->kind ) && hit->call != kNone )
                {
                    path += " > " + std::string( m.calls[hit->call].name ) + "()";
                }
                nodes.push_back( { site.target, pv, node.root, ci, node.fn, std::uint8_t( node.hops + 1 ), t2,
                                   node.via + path + " > " + nameOf( site.target, pv ) } );
            }
        }
    }

    void noteThrough( std::uint32_t fn, bool capped )
    {
        const auto it = std::lower_bound( out.through.begin(), out.through.end(), fn );
        if( capped && ( it == out.through.end() || *it != fn ) )
        {
            out.through.insert( it, fn );
        }
    }

    static VarId paramVar( const FnModel& m, std::size_t j ) noexcept
    {
        for( VarId v = 0; v < m.vars.size(); ++v )
        {
            if( m.vars[v].kind == VarKind::Param && m.vars[v].param == j )
            {
                return v;
            }
        }
        return kNoVar;
    }

    // The limit argument the entry call passed for a guarded collection: bounded when it is a constant or a literal.
    bool entryBounds( const WalkNode& node, std::uint8_t limitParam, std::string& note ) const
    {
        if( node.entry == kNone || node.caller == kNone )
        {
            note = "limit=param";
            return false;
        }
        const FnModel&                 pm   = tree.fns[node.caller];
        const std::span<const CallArg> args = argsOf( pm, pm.calls[node.entry] );
        if( limitParam >= args.size() )
        {
            return false;
        }
        const CallArg& a = args[limitParam];
        if( !a.constName.empty() || a.literal )
        {
            return true;
        }
        note = "limit=open";
        return false;
    }

    // DESIGN §4: how one reader loop scales in the root.
    void classify( const WalkNode& node, const Closure& c, std::uint32_t li, Reader& r ) const
    {
        const FnModel& m = tree.fns[node.fn];
        const Loop&    L = m.loops[li];
        if( L.boundedConst )
        {
            r.cls = ReaderClass::Bounded;
            r.why = "the loop compares against a constant";
            return;
        }
        for( const CollSite& s : m.scans )
        {
            if( !tokWithin( s.tok, L ) )
            {
                continue;
            }
            for( const CollSite& g : m.grows )
            {
                if( g.coll != s.coll || !tokWithin( g.tok, L ) )
                {
                    continue;
                }
                std::string note;
                bool        bounded = false;
                for( const SizeGuard& sg : m.guards )
                {
                    if( sg.coll == g.coll )
                    {
                        bounded = bounded || sg.limitConst || ( sg.limitParam < kMaxParams && entryBounds( node, sg.limitParam, note ) );
                    }
                }
                if( bounded )
                {
                    r.cls = ReaderClass::Bounded;
                    r.why = "the grown " + g.coll + " is bounded by a constant limit";
                    return;
                }
                r.cls = ReaderClass::QuadraticD7;
                r.why = "quadratic in the capped input: a scan over " + s.coll + ", which this loop grows" + ( note.empty() ? "" : " (" + note + ")" );
                return;
            }
        }
        // No scan in the loop grows what it scans: a scan of a collection the root reaches (the root itself, or a fill of it)
        // per element of the root.
        for( const CollSite& s : m.scans )
        {
            const bool scansRoot = tokWithin( s.tok, L )
                                   && std::ranges::any_of( m.vars, [ & ]( const Var& v ) { return v.name == s.root && c.in[ VarId( &v - m.vars.data() ) ] != 0; } );
            if( scansRoot )
            {
                r.cls = ReaderClass::ScanRoot;
                r.why = "quadratic in the capped input: a scan over " + s.coll + " per element";
                return;
            }
        }
        for( std::uint32_t lj = 0; lj < m.loops.size(); ++lj )
        {
            if( lj == li || !tokWithin( m.loops[lj].tok, L ) || m.loops[lj].boundedConst )
            {
                continue;
            }
            if( std::ranges::any_of( srcsOf( m, m.loops[lj].driver ), [ & ]( const Src& s ) { return c.in[s.var] != 0; } ) )
            {
                r.cls = ReaderClass::QuadraticNest;
                r.why = "quadratic in the capped input: a nested loop over the same root";
                return;
            }
        }
        for( const CallSite& site : m.calls )
        {
            if( !tokWithin( site.tok, L ) || site.target == kNone )
            {
                continue;
            }
            const FnModel& callee = tree.fns[site.target];
            const std::span<const CallArg> args = argsOf( m, site );
            for( std::size_t j = 0; j < args.size() && j < kMaxParams; ++j )
            {
                if( ( callee.grow.scanGrow >> j & 1u ) != 0 && args[j].plainVar != kNoVar )
                {
                    r.cls = ReaderClass::CalleeScanGrow;
                    r.why = std::string( site.name ) + " scans and grows " + std::string( m.vars[ args[j].plainVar ].name ) + " per element (order needs stage 2)";
                    return;
                }
            }
            const reach::ReachSummary& s = reach.sums[callee.fn];
            if( ( s.costly & reach::kCostlyClasses ) != 0 && ( s.costly & reach::kCostlyGuarded ) == 0 )
            {
                r.cls = ReaderClass::CostlyCallee;
                r.why = std::string( site.name ) + " reaches " + reach::costlySpelling( s.costly ) + " per element (order needs stage 2)";
                return;
            }
        }
        r.cls = ReaderClass::Linear;
    }

    void noteReader( const WalkNode& node, const Closure& c, std::uint32_t li, VarId driver )
    {
        if( !insertSorted( readerSeen, key( node.fn, li ) ) )
        {
            return;
        }
        Reader r;
        r.fn       = node.fn;
        r.loop     = li;
        r.root     = node.root;
        r.hopsDown = node.hops;
        r.t2       = node.t2;
        r.via      = node.via + pathSpelling( tree.fns[node.fn], c, driver, r.t2 );
        classify( node, c, li, r );
        out.readers.push_back( std::move( r ) );
    }
};

// T-operand: the operand reaches a parameter or a field (input), only fresh locals (display), or a lost link (unknown).
inline CapClass classOfCap( const CapResult& res, const FnModel& m, const CapSite& cap )
{
    if( !cap.feedsWork )
    {
        // Display only on evidence: a CapLang sink call consumes the result. No use found ("none") is unknown, never display.
        return cap.feeds == "none" ? CapClass::Unknown : CapClass::Display;
    }
    if( !res.roots.empty() )
    {
        return CapClass::Input;
    }
    const bool lostAny = cap.operand.lostEnd > cap.operand.lostBegin;
    return lostAny || cap.operand.srcEnd == cap.operand.srcBegin || maskOfExpr( m, cap.operand ) != 0 ? CapClass::Unknown : CapClass::Display;
}

inline bool readerIsRow( const Reader& r ) noexcept
{
    return r.cls == ReaderClass::QuadraticD7 || r.cls == ReaderClass::QuadraticNest || r.cls == ReaderClass::ScanRoot;
}

// Every cap site: classify, walk the input ones, keep the readers in a fixed order.
inline void walkCaps( Tree& t, const reach::ReachTree& reach, const IngestResult& ing )
{
    for( std::uint32_t fi = 0; fi < t.fns.size(); ++fi )
    {
        for( std::uint32_t ci = 0; ci < t.fns[fi].caps.size(); ++ci )
        {
            CapResult res;
            res.fn  = fi;
            res.cap = ci;
            ++t.counts.caps;
            const CapSite& cap = t.fns[fi].caps[ci];
            if( cap.feedsWork )
            {
                CapWalk w{ t, reach, ing, t.counts, res, {}, {}, {} };
                w.climb();
                res.cls = classOfCap( res, t.fns[fi], cap );
                if( res.cls == CapClass::Input )
                {
                    w.descend();
                }
            }
            res.cls = classOfCap( res, t.fns[fi], cap );
            t.counts.feedsNone   += cap.feeds == "none" ? 1u : 0u;
            t.counts.inputCaps   += res.cls == CapClass::Input ? 1u : 0u;
            t.counts.displayCaps += res.cls == CapClass::Display ? 1u : 0u;
            t.counts.unknownCaps += res.cls == CapClass::Unknown ? 1u : 0u;
            t.counts.walkCapped  += res.walkCapped ? 1u : 0u;
            t.counts.roots       += res.roots.size();
            for( const Reader& r : res.readers )
            {
                ++t.counts.readers;
                t.counts.rows         += readerIsRow( r ) ? 1u : 0u;
                t.counts.bounded      += r.cls == ReaderClass::Bounded ? 1u : 0u;
                t.counts.linear       += r.cls == ReaderClass::Linear ? 1u : 0u;
                t.counts.orderUnknown += r.cls == ReaderClass::CalleeScanGrow || r.cls == ReaderClass::CostlyCallee ? 1u : 0u;
            }
            t.results.push_back( std::move( res ) );
        }
    }
}

// ─── the dump (RW_CAPDECAY_DUMP): the header with every honesty count, then each cap with its roots and readers ─────────

struct DumpCtx
{
    const Tree&                         tree;
    const IngestResult&                 ing;
    std::string_view                    root;
    std::span<const std::vector<std::uint32_t>> lineStarts;   // per file (empty for a file the reader did not read)
};

inline std::uint32_t lineOfByte( const DumpCtx& d, std::uint32_t file, std::uint32_t byte )
{
    if( file >= d.lineStarts.size() || d.lineStarts[file].empty() )
    {
        return 0;
    }
    const std::vector<std::uint32_t>& ls = d.lineStarts[file];
    return std::uint32_t( std::upper_bound( ls.begin(), ls.end(), byte ) - ls.begin() );
}

inline std::string placeOf( const DumpCtx& d, std::uint32_t fn, std::uint32_t byte )
{
    const FnModel& m = d.tree.fns[fn];
    return std::format( "{}:{}", relForHash( d.ing.files[m.file], d.root ), lineOfByte( d, m.file, byte ) );
}

// One dump value: source text (an operand, a limit argument, a collection chain) may hold a string literal with spaces, quotes
// or newlines (a raw string), which would split a line-oriented key=value record. Each such byte prints as `_`; a quoted
// value (via=, why=) keeps its spaces.
inline std::string dumpSafe( std::string_view v, bool quoted = false )
{
    std::string out( v );
    std::ranges::replace_if( out, [ quoted ]( char ch ) { return ( ch == ' ' && !quoted ) || ch == '\t' || ch == '\r' || ch == '\n' || ch == '"'; }, '_' );
    return out;
}

inline std::string fnName( const DumpCtx& d, std::uint32_t fn )
{
    const Symbol& s = d.ing.symbols[ d.tree.fns[fn].fn ];
    return s.scope.empty() ? s.name : s.scope + "::" + s.name;
}

inline std::string rootSpelling( const DumpCtx& d, const Root& r )
{
    const FnModel& m   = d.tree.fns[r.fn];
    const Var&     var = m.vars[r.var];
    if( var.kind == VarKind::Field )
    {
        const std::string& owner = var.field < d.tree.fieldOwner.size() ? d.tree.fieldOwner[var.field] : std::string();
        return std::format( "Field({})", owner.empty() ? std::string( var.name ) : owner );
    }
    return std::format( "Param({},{})", d.ing.symbols[m.fn].name, var.name );
}

inline void dumpHeader( const DumpCtx& d, std::FILE* out )
{
    const CapCounts& c = d.tree.counts;
    rw::emitTo( out, "capdecay v1 root={} kind={} signal={}", d.root, kKindName, kSignalName );
    for( const CapLang& l : kCapLangs )
    {
        rw::emitTo( out, " {}={}", l.name, kCapLangStatusNames[ std::size_t( l.status ) ] );
    }
    rw::emitTo( out, " off_files={} files={} unread={} fns={} nobody={} vars_cut={} params_cut={} loops_nodriver={}\n", c.offFiles, c.files, c.filesUnread, c.fns,
                c.fnsNoBody, c.varsCut, c.paramsCut, c.loopsNoDriver );
    // lost_events: one count per (cap, function visit, lost use) — a use met by two caps or two walk nodes counts twice.
    rw::emitTo( out, "capdecay-counts caps={} input={} display={} unknown={} feeds_none={} limit_open={} roots={} readers={} rows={} bounded={} linear={} order_unknown={} "
                     "through_cap_events={} walk_capped={} lost_events:",
                c.caps, c.inputCaps, c.displayCaps, c.unknownCaps, c.feedsNone, c.limitOpen, c.roots, c.readers, c.rows, c.bounded, c.linear, c.orderUnknown,
                c.throughCap, c.walkCapped );
    for( std::size_t k = 0; k < kLostCount; ++k )
    {
        if( Lost( k ) != Lost::Capped )
        {
            rw::emitTo( out, " {}={}", kLostNames[k], c.lost[k] );
        }
    }
    rw::emitTo( out, "\ncapdecay-cost model_ms={:.1f} walk_ms={:.1f} hops_max={} walk_budget={} grow_rounds={} grow_unconverged={}\n", c.modelMs, c.walkMs, kMaxHops,
                kWalkBudget, kGrowRounds, c.growUnconverged );
}

inline std::string_view orderToken( ReaderClass c ) noexcept
{
    switch( c )
    {
    case ReaderClass::QuadraticD7:
    case ReaderClass::QuadraticNest:
    case ReaderClass::ScanRoot:
        return "N^2";
    case ReaderClass::CalleeScanGrow:
    case ReaderClass::CostlyCallee:
        return "?";
    case ReaderClass::Bounded:
        return "K";
    case ReaderClass::Linear:
        return "N";
    }
    return "?";
}

inline std::string_view tierOf( const Reader& r ) noexcept
{
    if( r.cls == ReaderClass::CalleeScanGrow || r.cls == ReaderClass::CostlyCallee )
    {
        return "T3";
    }
    return r.t2 ? "T2" : "T1";
}

inline void dumpCap( const DumpCtx& d, const CapResult& res, std::string_view operandText, std::FILE* out )
{
    const FnModel& m   = d.tree.fns[res.fn];
    const CapSite& cap = m.caps[res.cap];
    const std::string at = placeOf( d, res.fn, cap.byte );
    rw::emitTo( out, "cap {} in={} form={} const={} operand={} class={} feeds={} roots={} readers={} through={} fns_visited={} walk_capped={}\n", at, fnName( d, res.fn ),
                kCapFormNames[ std::size_t( cap.form ) ], cap.constName, dumpSafe( operandText ), kCapClassNames[ std::size_t( res.cls ) ], cap.feeds.empty() ? "-" : cap.feeds,
                res.roots.size(), res.readers.size(), res.through.size(), res.fnsVisited, res.walkCapped ? 1 : 0 );
    for( const Root& r : res.roots )
    {
        rw::emitTo( out, "  root {} hops={} at={}\n", rootSpelling( d, r ), r.hops, fnName( d, r.fn ) );
    }
    for( const std::uint32_t fn : res.through )
    {
        rw::emitTo( out, "  through {} in={}\n", placeOf( d, fn, d.ing.symbols[ d.tree.fns[fn].fn ].sigStartByte ), fnName( d, fn ) );
    }
    std::vector<std::size_t> order( res.readers.size() );
    for( std::size_t i = 0; i < order.size(); ++i )
    {
        order[i] = i;
    }
    const auto placeKey = [ & ]( const Reader& r )
    {
        const FnModel& rm = d.tree.fns[r.fn];
        return std::tuple( relForHash( d.ing.files[rm.file], d.root ), rm.loops[r.loop].byte );
    };
    std::stable_sort( order.begin(), order.end(), [ & ]( std::size_t a, std::size_t b ) { return placeKey( res.readers[a] ) < placeKey( res.readers[b] ); } );
    for( const std::size_t i : order )
    {
        const Reader&  r  = res.readers[i];
        const FnModel& rm = d.tree.fns[r.fn];
        rw::emitTo( out, "  reader {} in={} cap={} cap_at={} root={} order={} row={} tier={} class={} hops={}+{} via=\"{}\"{}{}{}\n", placeOf( d, r.fn, rm.loops[r.loop].byte ),
                    fnName( d, r.fn ), cap.constName, at, rootSpelling( d, res.roots[r.root] ), orderToken( r.cls ), readerIsRow( r ) ? 1 : 0, tierOf( r ),
                    kReaderClassNames[ std::size_t( r.cls ) ], res.roots[r.root].hops, r.hopsDown, dumpSafe( r.via, true ), r.why.empty() ? "" : " why=\"", dumpSafe( r.why, true ),
                    r.why.empty() ? "" : "\"" );
    }
}

}   // namespace rw::capdecay
