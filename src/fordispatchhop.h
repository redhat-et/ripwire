#pragma once
#include "infra/profileScope.h"  // PROFILE_SCOPE self-profiling — gated by PROFILE_ENABLED, ((void)0) in the normal build
// fordispatchhop.h — THE DISPATCH HOP of a name-exact --for answer (lane mf1-nx, wave 4): when the question names a call the
// served function makes through an interface-, trait- or abstract-typed receiver, the implementations that can run there.
//
// WHY. "When `Parser::Load` calls `file_reader_->ReadFile(...)`, which ReadFile runs?" routes name-exact and serves Parser::Load:
// its signature, its callers, its body. The call itself is absent from the body's <calls>: the resolver DECLINED it (the receiver
// is a `FileReader*`, an interface with four implementors; ifacedispatch.h, gate="iface") and stored exactly that candidate list,
// which only `--callees … --legend=full` printed, as file:line. Measured offline before this code (reports/mf1-nx.md Stage 0):
// the two MF1-DEV which-definition-runs rows (mdbook-02 `renderer.render`, ninja-02 `file_reader_->ReadFile`) gained 1 and 3
// required items from the candidate rows plus the sites that construct the candidates' types.
//
// WHAT. <dispatch call= in= p=file:line cands= shown= [test=] capped= next=> after the caller hop and before the bodies:
//   * one <s t= n= p=file:line> row per NON-TEST candidate method (the resolver's own declined list, in its order; a test double
//     is counted in test=, never shown — a test-path definition, or one whose type only test code names), at most kForDispatchHopRows;
//   * <s … ctor="Owner::new"> rows: the callers of each shown candidate owner's constructor (a member of the candidate's scope
//     named as the language spells a constructor — forctorhop.h ctor_detail::isCtorName, plus Rust `new`), non-test, at most kForDispatchCtorRows in all —
//     where a candidate's type is made, which is where the choice is decided;
//   * <s held="member|local" of= n= p=file:line>declaration</s> rows (DISPATCH-HELD-AS) for a shown candidate whose type NO non-test
//     constructor call makes: the by-value declarations holding it (a C++ field, `RealDiskInterface disk_interface_;` in NinjaMain;
//     a function's local), non-test, at most kForDispatchHeldRows per call — a value member is built with its owner, so its declaration
//     is where the choice is decided;
//   * the candidate's body when exactly ONE non-test candidate exists (the implementation production code can run there).
// Hedged by construction: the rows are the declined list, never an edge (which one runs is unproven) — nothing enters a reaches=
// set, and a call the resolver bound or declined for another reason (ladder, builtin, std) carries no element.
//
// WHEN. The name-exact route's auto <bodies> bundle, the DEFAULT regime and the XML dialect (the caller hop's posture, verbs_for.h);
// a body candidate that is a function or method made the declined call; and the TASK names that call: a task token spelling a
// member access (`recv.m`, `recv->m`, `Q::m`) whose last segment is the called name, and that name is not the calling function's
// own (a `render` wrapper calling `inner.render` stays as it was). The shape comes from the task text, never from a row id.
// RIPWIRE_NO_DISPATCH_HOP (any value) turns it off — the A/B handle.

#include "callhierarchy.h"   // oneHopCallerRows — the callers verb's rows
#include "declinedsites.h"   // declinedSitesMadeBy, orderDeclinedSites
#include "filetext.h"        // FileTextCache — a held-as row's declaration line
#include "filter.h"          // isTestSymbol
#include "forcallerhop.h"    // appendCallerHopRow / CallerHopRowCtx — the caller hop's <s> row
#include "forctorhop.h"     // ctor_detail::isCtorName — the language-gated constructor spelling
#include "forfold.h"         // fold_detail::renderOneBody
#include "infra/Diagnostics.h"  // DISCLOSE — the owner index's re-bucket path
#include "infra/emit.h"      // emitTo — the owner index's stats line
#include "infra/idkeyedmap.h"   // IdKeyedCsr — an owner leaf name -> its owners, keyed on the interned id
#include "infra/namesplit.h" // namesplit::isIdentChar — the one identifier-byte test
#include "infra/svector.h"   // rw::svector — the owner buckets
#include "refnames.h"        // rw::InternedText / rw::RefNames — a reference name's pool
#include "langfacts.h"       // langFacts( lang ).structuralTyping
#include "graph.h"
#include "memberowner.h"
#include "model.h"
#include "nextverb.h"
#include "receiverevidence.h"   // ReceiverEvidence::callableKind
#include "redact.h"          // redactInPlace — a held-as row's text is source text
#include "resolve.h"         // trimWs
#include "sarif.h"           // rootRelativeUri
#include "serialize.h"       // escapeXml
#include "infra/sortutil.h"   // lowerBound / binarySearch — the house ordered search

#include <algorithm>
#include <cctype>
#include <optional>
#include <cstddef>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// Runaway guards, not size targets: every row left out is counted (cands=, test=, capped="1") and next= lists them all.
inline constexpr std::size_t kForDispatchHopRows  = 8;   // candidate rows per call
inline constexpr std::size_t kForDispatchCtorRows = 4;   // constructor-caller rows per call
inline constexpr std::size_t kForDispatchSites    = 2;   // calls per answer (a task naming more is a different question)
inline constexpr std::size_t kForDispatchHeldRows = 2;   // held-as declaration rows per call (DISPATCH-HELD-AS)
inline constexpr std::size_t kForDispatchHeldText = 160; // bytes of one declaration line printed (a runaway guard: a cut line ends in "…", capped="1")

inline bool forDispatchHopOn()
{
    PROFILE_SCOPE_DESCRIBE( "for/gate: forDispatchHopOn (is the dispatch hop on?)" );
    return std::getenv( "RIPWIRE_NO_DISPATCH_HOP" ) == nullptr;
}

inline constexpr std::string_view kForDispatchHopLegend =
    "; dispatch call=: the task names a call the served function in= makes at p=file:line through an interface, trait or abstract "
    "receiver, which the resolver declined: s t= n= p=file:line rows are the implementations that can run there (cands= the in-tree "
    "candidates, shown= of them, test= test doubles not shown (test code, or a type only test code names), floor=1 the language types structurally so an unlisted "
    "implementation can run too, which one runs is unproven, never an edge), s ctor= rows call that candidate "
    "type's constructor (where it is made), s held=member|local rows when no constructor call makes a candidate type: the by-value declarations that hold it "
    "(member: a field, n=Owner::field, local: a variable of function n=), of= that type, the declaration line as text, two per call, "
    "one shown candidate carries its body b (never when floor=1), capped=1 if cut, next= lists every definition";
inline constexpr std::string_view kForCompactDispatchHopLegend =
    "; dispatch call= in= p=: a task-named call declined at an interface/trait receiver, s rows the implementations that can run "
    "(unproven which), cands= in-tree shown= test= doubles floor=1 unlisted ones can run, s ctor= rows make that type, s held=member|local of=: no ctor call, the "
    "by-value field (n=Owner::field) or local (n= its function) holding that type, line as text, two per call, one candidate: its body b, capped=1 if cut, next= every definition";
static_assert( kForDispatchHopLegend.find( ';', 1 ) == std::string_view::npos && kForCompactDispatchHopLegend.find( ';', 1 ) == std::string_view::npos
                   && kForDispatchHopLegend.find( "--" ) == std::string_view::npos && kForCompactDispatchHopLegend.find( "--" ) == std::string_view::npos,
               "one clause each, and no \"--\": it rides inside an XML comment" );

namespace dispatch_detail
{
// The last segment of a task token that spells a member access or a qualified name (`recv.m`, `recv->m`, `Q::m`, `m(…)` after
// one of those); "" for a bare word — a bare word is prose ("the name"), not a named call.
inline std::string_view callSegment( std::string_view tok )
{
    if( const std::size_t paren = tok.find( '(' ); paren != std::string_view::npos )
    {
        tok = tok.substr( 0, paren );
    }
    while( !tok.empty() && !( std::isalnum( static_cast<unsigned char>( tok.back() ) ) || tok.back() == '_' ) )
    {
        tok.remove_suffix( 1 );
    }
    std::size_t cut = std::string_view::npos;
    for( const std::string_view sep : { std::string_view( "->" ), std::string_view( "::" ), std::string_view( "." ) } )
    {
        if( const std::size_t at = tok.rfind( sep ); at != std::string_view::npos && ( cut == std::string_view::npos || at + sep.size() > cut ) )
        {
            cut = at + sep.size();
        }
    }
    if( cut == std::string_view::npos || cut == 0 || cut >= tok.size() )
    {
        return {};
    }
    return tok.substr( cut );
}
// A named call in the task: the called name and, when the token spells `recv.m` / `recv->m` with an identifier before the
// separator, that receiver ("" for `Q::m`, `f()->m` and the like: no receiver written).
struct TaskCall
{
    std::string_view name;
    std::string_view recv;
};
inline std::string_view lastIdent( std::string_view t )
{
    std::size_t e = t.size();
    while( e > 0 && ( std::isalnum( static_cast<unsigned char>( t[e - 1] ) ) || t[e - 1] == '_' ) )
    {
        --e;
    }
    return t.substr( e );
}
inline TaskCall callOfToken( std::string_view tok )
{
    const std::string_view seg = callSegment( tok );
    if( seg.empty() )
    {
        return {};
    }
    // the prefix before the final segment: `src_->` / `a.b.` / `Q::`; only a `.` or `->` separator carries a receiver
    std::string_view pre = tok.substr( 0, static_cast<std::size_t>( seg.data() - tok.data() ) );
    if( pre.ends_with( "->" ) )
    {
        pre.remove_suffix( 2 );
    }
    else if( pre.ends_with( '.' ) )
    {
        pre.remove_suffix( 1 );
    }
    else
    {
        return { seg, {} };
    }
    return { seg, lastIdent( pre ) };
}
inline std::vector<TaskCall> taskCallNames( std::string_view task )
{
    std::vector<TaskCall> out;
    std::size_t           i = 0;
    while( i < task.size() )
    {
        while( i < task.size() && ( std::isspace( static_cast<unsigned char>( task[i] ) ) || task[i] == '`' ) )
        {
            ++i;
        }
        std::size_t j = i;
        while( j < task.size() && !std::isspace( static_cast<unsigned char>( task[j] ) ) && task[j] != '`' )
        {
            ++j;
        }
        if( const TaskCall c = callOfToken( task.substr( i, j - i ) );
            !c.name.empty() && std::ranges::none_of( out, [ & ]( const TaskCall& o ) { return o.name == c.name && o.recv == c.recv; } ) )
        {
            out.push_back( c );
        }
        i = j;
    }
    return out;
}
inline std::span<const NodeId> siteCandidates( const Graph& g, std::uint32_t site )
{
    const std::uint32_t list = g.declinedSiteList[ site ];
    if( list == kNoDeclinedList || list + 1 >= g.declinedListOff.size() )
    {
        return {};
    }
    return std::span<const NodeId>( g.declinedListCand.data() + g.declinedListOff[ list ], g.declinedListOff[ list + 1 ] - g.declinedListOff[ list ] );
}
}   // namespace dispatch_detail

// An entry point the runtime itself runs, with no caller in the code: `main`, a Go `init`, and the C/C++ entries the OS runs under
// another name (`wmain`, `_tmain`, `WinMain`, `wWinMain`, `DllMain`). A switch, not a `== Lang::` predicate: the language-identity
// ratchet (test/langidentity/ratchet.tsv) counts predicates in shared files and may never rise.
inline bool runtimeRoot( Lang lang, std::string_view name ) noexcept
{
    switch( lang )
    {
        case Lang::Go:  return name == "main" || name == "init";
        case Lang::C:
        case Lang::Cpp: return name == "main" || name == "wmain" || name == "_tmain" || name == "WinMain" || name == "wWinMain" || name == "DllMain";
        default:        return name == "main";
    }
}

// DISPATCH-OWNER-CACHE — the two full-corpus scans the production test used to make PER CANDIDATE, made ONCE per answer.
//
// THE SHAPE THAT WAS QUADRATIC. The test below reads its candidate through exactly three fields — `c.scope`, the owner leaf
// name derived from it, and `c.lang` — and yet walked `ing.symbols` AND `ing.references` whole for each one, while
// `splitDispatchCands` calls it once per declined-site candidate. On llvm (1.4 M symbols, 12.5 M references) an
// interface-dispatch site with dozens of candidates therefore paid dozens of whole-corpus passes, and the symbol pass was
// itself O( symbols x |ownFiles| ): its dedup was a `std::ranges::find` over the growing list, INSIDE the loop.
//
// THE FIX IS LOOP INTERCHANGE, not a persistent index. The distinct ( scope, lang ) OWNERS of every candidate the answer can
// ask about — dozens at most — are collected first; then ONE pass over `ing.symbols` buckets each owner's fileIds (dedup by
// one hash insert on a packed ( owner, file ) key, not a linear find), and ONE pass over `ing.references` buckets the rows
// whose `calleeName` or `qualifier` spells an owner's leaf name. Each candidate is then decided from its own bucket, and the
// verdict is memoised on the owner, so a repeated owner across the answer's dispatch sites costs nothing.
//   candidates x ( symbols + references )   ->   ( symbols + references ) + candidates x bucket
//
// It is deliberately NOT a name -> references index: `byName` maps names to DEFINITIONS, not to references, and a name index
// over 12.5 M reference rows is not a free structure. These buckets hold the owners ONE answer asks about and die with it.
//
// The verdict is UNCHANGED, not approximated. The old loop returned true at the first row that proved production evidence and
// otherwise OR-accumulated `testNames`, so its result never depended on the row order; the bucket holds the same rows in the
// same ascending reference order and applies the same tests, so the bool is the one the scan computed.
//
// RIPWIRE_DISPATCH_OWNER_STATS=1 prints the visit counters the hoist is measured by (test/dispatchownercachecheck.sh).
class DispatchOwnerIndex
{
public:
    // Built from the sites whose candidates the answer will ask about. A candidate from any OTHER site still answers
    // correctly — namedByProduction re-buckets for it — so a caller cannot get a wrong verdict by passing too few sites.
    DispatchOwnerIndex( const IngestResult& ing, const Graph& g, std::span<const std::uint32_t> sites ) : m_ing( ing ), m_g( g )
    {
        if( ing.memoryStop.isSet() )
        {
            return;   // a cut index never asks the test: only POSITIVE evidence demotes there (splitDispatchCands says why)
        }
        for( const std::uint32_t site : sites )
        {
            for( const NodeId cand : dispatch_detail::siteCandidates( g, site ) )
            {
                registerOwner( cand );
            }
        }
        build();
    }

    // Does any production code name the candidate's type? A reference (call, type use, member type, base clause, qualifier)
    // spelling the owner's name from a non-test symbol in a non-test file is production evidence when it comes
    //   * from a file holding none of the owner's members (a registry, a main, a composition root), or
    //   * from INSIDE the owner's own files, by a non-member that production runs: a factory (`Store* MakePg() { return new Pg(); }`)
    //     with a non-test caller, a file-level registrar, `main`, a Go `init`, a C/C++ OS entry (`WinMain`, `DllMain`, …) — a type made where it is defined is still made. An
    //     uncalled helper (dead code, a debug dump) is not evidence: it is not known to run.
    // By name only, so a collision keeps a candidate shown (never the other way): a candidate whose type test code names and nothing
    // else does (ninja's VirtualFileSystem, defined in src/test.cc and used by *_test.cc only) is a test double, counted in test=; a
    // type nothing outside its own members names (a Rust unit struct built in place) keeps its row: no evidence, no demotion.
    bool namedByProduction( NodeId cand )
    {
        const std::uint32_t owner = registerOwner( cand );
        if( owner == kNoOwner )
        {
            return true;   // a free function: no type to ask about
        }
        if( m_bucketedOwners < m_owners.size() )
        {
            // a candidate from a site this index was not built from: re-bucket the whole owner set. Only the COST differs —
            // the buckets a rebuild produces are the ones the constructor would have produced for the same owners.
            DISCLOSE( Diagnostics::answerUnchanged, "a dispatch owner the index was not built from re-buckets; the buckets, and so the verdict, are the same either way" );
            build();
        }
        if( m_verdict[ owner ] == kUndecided )
        {
            m_verdict[ owner ] = decide( owner ) ? char( 1 ) : char( 0 );
            ++m_decided;
        }
        return m_verdict[ owner ] != char( 0 );
    }

    // The visit counters the hoist is measured by, on stderr under RIPWIRE_DISPATCH_OWNER_STATS. Called where the answer's
    // owner questions end, so the numbers cover every candidate the answer asked about.
    void reportStats() const
    {
        if( std::getenv( "RIPWIRE_DISPATCH_OWNER_STATS" ) == nullptr )
        {
            return;
        }
        // the corpus sizes ride along, so the reader can see ONE pass rather than infer it: visits == size is the hoist
        emitTo( stderr, "ripwire: dispatch owner facts: owners={} decided={} symbols={} symbol_visits={} references={} reference_visits={} bucket_rows={} caller_rows={}\n",
                m_owners.size(), m_decided, m_ing.symbols.size(), m_symbolVisits, m_ing.references.size(), m_referenceVisits, m_bucketRows, m_callerRowCalls );
    }

private:
    static constexpr std::uint32_t kNoOwner   = 0xFFFFFFFFu;
    static constexpr char          kUndecided = char( 2 );

    // One ( scope, lang ) owner: the candidate fields the test reads, and nothing else. The two views point into
    // `ing.symbols`, which outlives the index.
    struct OwnerKey
    {
        std::string_view scope;   // the candidate's full scope
        std::string_view leaf;    // its last `.`/`:` segment: the type name a reference spells
        Lang             lang = Lang::Unknown;
    };

    // `cand`'s owner, registering it on first sight; kNoOwner when the candidate has no type to ask about.
    std::uint32_t registerOwner( NodeId cand )
    {
        const Symbol& c = m_ing.symbols[ cand ];
        if( c.scope.empty() )
        {
            return kNoOwner;
        }
        const std::string_view scope = c.scope;
        const std::size_t      sep   = scope.find_last_of( ".:" );
        const std::string_view leaf  = sep == std::string_view::npos ? scope : scope.substr( sep + 1 );
        rw::svector<std::uint32_t, 2>& sameScope = m_ownersByScope[ scope ];
        for( const std::uint32_t o : sameScope )
        {
            if( m_owners[o].lang == c.lang )
            {
                return o;   // another candidate of the same type, or of a method of it
            }
        }
        const std::uint32_t fresh = std::uint32_t( m_owners.size() );
        m_owners.push_back( OwnerKey{ scope, leaf, c.lang } );
        sameScope.push_back( fresh );
        m_ownersByLeaf[ leaf ].push_back( fresh );
        return fresh;
    }

    // The two passes, for every owner registered so far.
    void build()
    {
        m_verdict.resize( m_owners.size(), kUndecided );
        if( m_owners.empty() )
        {
            m_bucketedOwners = 0;
            return;
        }
        bucketOwnFiles();
        bucketReferenceRows();
        m_bucketedOwners = m_owners.size();
    }

    // ONE pass over the symbols: each owner's files, which the old loop rebuilt per candidate with a linear dedup.
    void bucketOwnFiles()
    {
        m_ownFiles.assign( m_owners.size(), {} );
        m_ownFileSeen.clear();
        for( const Symbol& s : m_ing.symbols )
        {
            ++m_symbolVisits;
            if( !s.scope.empty() )
            {
                if( const auto it = m_ownersByScope.find( std::string_view( s.scope ) ); it != m_ownersByScope.end() )
                {
                    for( const std::uint32_t o : it->second )
                    {
                        addOwnFile( o, s.fileId );
                    }
                }
            }
            if( !ReceiverEvidence::classLike( s.kind ) )
            {
                continue;
            }
            if( const auto it = m_ownersByLeaf.find( std::string_view( s.name ) ); it != m_ownersByLeaf.end() )
            {
                for( const std::uint32_t o : it->second )
                {
                    if( m_owners[o].lang == s.lang )
                    {
                        addOwnFile( o, s.fileId );
                    }
                }
            }
        }
    }

    // `fileId` into owner `o`'s file list unless it is already there. The dedup is one hash insert on a packed
    // ( owner, file ) key — the linear `find` it replaces ran inside the symbol loop, which is what made that loop quadratic.
    void addOwnFile( std::uint32_t o, std::uint32_t fileId )
    {
        if( m_ownFileSeen.insert( ( std::uint64_t( o ) << 32 ) | std::uint64_t( fileId ) ).second )
        {
            m_ownFiles[o].push_back( fileId );
        }
    }

    // ONE pass over the references: the rows whose `calleeName` or `qualifier` spells an owner's leaf name, per owner, in
    // ascending reference order (the order the old scan read them in).
    void bucketReferenceRows()
    {
        m_rowsByOwner.assign( m_owners.size(), {} );
        rw::IdKeyedCsr<rw::RefNames, std::uint32_t> byName;
        bool                                        anyName = false;
        for( std::uint32_t o = 0; o < std::uint32_t( m_owners.size() ); ++o )
        {
            if( const std::optional<rw::InternedText> name = rw::InternedText::ifInterned( m_owners[o].leaf ) )
            {
                byName.addUnique( 0, *name, o );
                anyName = true;
            }
        }
        byName.seal();
        if( !anyName )
        {
            return;   // no reference can spell a name the pool never interned
        }
        for( std::uint32_t row = 0; row < std::uint32_t( m_ing.references.size() ); ++row )
        {
            ++m_referenceVisits;
            const Reference& r = m_ing.references[ row ];
            if( r.isDocLink || isSlotJoinRecord( r ) )   // a Value-role fact's qualifier is a scope char, not a type
            {
                continue;
            }
            for( const std::uint32_t o : byName.find( 0, r.calleeName ) )
            {
                m_rowsByOwner[o].push_back( row );
            }
            if( r.qualifier == r.calleeName )
            {
                continue;   // the old scan kept such a row ONCE, whichever of the two names the owner
            }
            for( const std::uint32_t o : byName.find( 0, r.qualifier ) )
            {
                m_rowsByOwner[o].push_back( row );
            }
        }
    }

    // The old scan's body, over owner `o`'s bucket instead of over every reference.
    bool decide( std::uint32_t o )
    {
        const OwnerKey&                      key      = m_owners[o];
        const rw::svector<std::uint32_t, 2>& ownFiles = m_ownFiles[o];
        bool                                 testNames = false;
        for( const std::uint32_t row : m_rowsByOwner[o] )
        {
            ++m_bucketRows;
            const Reference& r          = m_ing.references[ row ];
            const bool       inOwnFiles = std::ranges::find( ownFiles, r.fileId ) != ownFiles.end();
            if( isTestPath( rootRelPath( m_ing, r.fileId ) ) || ( r.fromSymbol != kNoNode && isTestSymbol( m_ing, r.fromSymbol ) ) )
            {
                testNames = testNames || !inOwnFiles;
                continue;
            }
            if( !inOwnFiles || r.fromSymbol == kNoNode )
            {
                return true;
            }
            // inside the owner's own files: only a non-member that production runs counts (the type's own members name it constantly)
            const Symbol& from = m_ing.symbols[ r.fromSymbol ];
            if( from.scope == key.scope || from.name == key.leaf )
            {
                continue;
            }
            if( runsInProduction( r.fromSymbol ) )
            {
                return true;
            }
        }
        return !testNames;   // named by nothing production runs: no evidence either way, so it stays a candidate
    }

    // A root the runtime runs (main, a Go init, a C/C++ OS entry; a file-level registrar is decide()'s kNoNode case) has no
    // callers; a factory has a non-test caller. Any OTHER caller-less function is dead code or a debug helper: not evidence
    // production runs the type. Memoised on `from`, because one registrar or factory names several candidates' types and
    // `oneHopCallerRows` zeroes a per-symbol `seen` vector on every call (callhierarchy.h) — 1.4 M bytes of it on llvm.
    bool runsInProduction( NodeId from )
    {
        if( const auto it = m_runsInProduction.find( from ); it != m_runsInProduction.end() )
        {
            return it->second != char( 0 );
        }
        ++m_callerRowCalls;
        const std::vector<NodeId> fromTarget{ from };
        const std::vector<NodeId> who  = oneHopCallerRows( m_ing, m_g, fromTarget );
        const Symbol&             f    = m_ing.symbols[ from ];
        const bool                runs = runtimeRoot( f.lang, f.name ) || std::ranges::any_of( who, [ & ]( NodeId w ) { return !isTestSymbol( m_ing, w ); } );
        m_runsInProduction.emplace( from, runs ? char( 1 ) : char( 0 ) );
        return runs;
    }

    const IngestResult& m_ing;
    const Graph&        m_g;

    std::vector<OwnerKey>                                        m_owners;          // distinct ( scope, lang ), first-sight order
    rw::HashMap<std::string_view, rw::svector<std::uint32_t, 2>>  m_ownersByScope;   // a scope -> its owners (one per language)
    rw::HashMap<std::string_view, rw::svector<std::uint32_t, 2>>  m_ownersByLeaf;    // a leaf type name -> the owners spelling it
    std::vector<rw::svector<std::uint32_t, 2>>                   m_ownFiles;        // owner -> its files (one or two, typically)
    rw::HashSet<std::uint64_t>                                   m_ownFileSeen;     // ( owner << 32 | file ), the dedup
    std::vector<std::vector<std::uint32_t>>                      m_rowsByOwner;     // owner -> the reference rows naming it
    std::vector<char>                                            m_verdict;         // owner -> kUndecided / 0 / 1
    rw::HashMap<NodeId, char>                                    m_runsInProduction;
    std::size_t                                                  m_bucketedOwners = 0;

    std::uint64_t m_symbolVisits    = 0;   // the counters, u64 and widened before any product (`long` is 32 bits on MSVC)
    std::uint64_t m_referenceVisits = 0;
    std::uint64_t m_bucketRows      = 0;
    std::uint64_t m_callerRowCalls  = 0;
    std::uint64_t m_decided         = 0;
};

// One declined site's candidates split: the production ones (shown) and the count of test doubles (a test-path/test-scope
// definition, or a type only test code names). Used at decision time (a site with no production candidate carries nothing) and
// by the renderer, so the answer's header and its element cannot disagree.
struct DispatchCands
{
    std::vector<NodeId> prod;
    std::size_t         tests = 0;
};
//
// On an index the memory guard CUT (the MCP surface answers over one; the CLI refuses it before --for runs) the second test reads
// an ABSENCE — "no kept file builds this type" — and the cut may have dropped exactly the file that does (the crawl keeps files in
// name order, so a late `main.cc` goes first). An absence on a partial index proves nothing, so only POSITIVE evidence demotes
// there (the candidate's own definition sits on a test path); a type named only by tests stays a shown candidate. The answer's
// `_memory_stop` already says the index is a floor.
inline DispatchCands splitDispatchCands( const IngestResult& ing, const Graph& g, std::uint32_t site, DispatchOwnerIndex& owners )
{
    DispatchCands out;
    const bool    partialIndex = ing.memoryStop.isSet();
    for( const NodeId c : dispatch_detail::siteCandidates( g, site ) )
    {
        if( isTestSymbol( ing, c ) || ( !partialIndex && !owners.namedByProduction( c ) ) )
        {
            ++out.tests;
        }
        else
        {
            out.prod.push_back( c );
        }
    }
    return out;
}

// The calls the element is about: declined gate="iface" sites with a stored list holding at least one production candidate, made
// by a callable body candidate, whose called name the task names as a call and which is not the caller's own name. Per called
// name: a task token that writes a receiver (`cache_->Fetch`) picks the site(s) with that receiver, and when none has it the
// site is answered only if every same-name site carries the SAME candidate list (never another receiver's list), and a site that
// names a different receiver of its own is never the asked call's answer; a token with no
// receiver keeps every same-name site, one per distinct list. At most kForDispatchSites, in the declined rows' served order.
inline std::vector<std::uint32_t> forDispatchSites( const IngestResult& ing, const Graph& g, std::span<const NodeId> bodyCandidates, std::string_view task )
{
    PROFILE_SCOPE_DESCRIBE( "for/section: forDispatchSites (find the dispatch sites)" );
    std::vector<std::uint32_t> out;
    const std::vector<dispatch_detail::TaskCall> names = dispatch_detail::taskCallNames( task );
    if( names.empty() || bodyCandidates.empty() )
    {
        return out;
    }
    std::vector<NodeId> callers;
    for( const NodeId id : bodyCandidates )
    {
        if( id < ing.symbols.size() && ReceiverEvidence::callableKind( ing.symbols[id].kind ) )
        {
            callers.push_back( id );
        }
    }
    std::vector<std::uint32_t> sites = declinedSitesMadeBy( g, callers );
    orderDeclinedSites( ing, g, sites, /*fileFirst=*/false );
    // pass 1: the sites that name a task call and could answer it
    std::vector<std::uint32_t> eligible;
    for( const std::uint32_t site : sites )
    {
        const Reference& r = ing.references[ g.declinedSiteRef[ site ] ];
        if( g.declinedSiteKind[ site ] == DeclinedSiteKind::Iface && !dispatch_detail::siteCandidates( g, site ).empty() && ing.symbols[ g.declinedSiteCaller[ site ] ].name != r.calleeName
            && std::ranges::any_of( names, [ & ]( const dispatch_detail::TaskCall& t ) { return t.name == r.calleeName; } ) )
        {
            eligible.push_back( site );
        }
    }
    // one owner index for the whole pass: the eligible sites' candidates are every candidate this pass asks about, so the two
    // corpus passes happen once however many sites and candidates there are (DISPATCH-OWNER-CACHE)
    DispatchOwnerIndex ownerIndex( ing, g, eligible );
    const auto sameList = [ & ]( std::uint32_t a, std::uint32_t b ) {
        return std::ranges::equal( dispatch_detail::siteCandidates( g, a ), dispatch_detail::siteCandidates( g, b ) );
    };
    // pass 2: per called name, the receiver the task wrote picks the site; one per distinct list
    const auto wroteRecv = [ & ]( std::string_view name ) {
        return std::ranges::any_of( names, [ & ]( const dispatch_detail::TaskCall& t ) { return t.name == name && !t.recv.empty(); } );
    };
    const auto exactRecv = [ & ]( std::uint32_t site ) {
        const Reference& r = ing.references[ g.declinedSiteRef[ site ] ];
        return std::ranges::any_of( names, [ & ]( const dispatch_detail::TaskCall& t ) {
            return t.name == r.calleeName && !t.recv.empty() && t.recv == dispatch_detail::lastIdent( r.recvVar );
        } );
    };
    const auto sameName = [ & ]( std::uint32_t a, std::uint32_t b ) {
        return ing.references[ g.declinedSiteRef[ a ] ].calleeName == ing.references[ g.declinedSiteRef[ b ] ].calleeName;
    };
    std::vector<std::uint32_t> kept;
    for( const std::uint32_t site : eligible )
    {
        const Reference& r = ing.references[ g.declinedSiteRef[ site ] ];
        if( wroteRecv( r.calleeName ) && !exactRecv( site )
            && ( !dispatch_detail::lastIdent( r.recvVar ).empty()
                 || std::ranges::any_of( eligible, [ & ]( std::uint32_t o ) { return sameName( o, site ) && ( exactRecv( o ) || !sameList( o, site ) ); } ) ) )
        {
            // the asked receiver is not this site's: a site that names its own (different) receiver is another call, even when no other
            // site is left (the asked `x_->F` was bound by name, never declined); a site with no receiver recorded (TS parameter, Rust)
            // cannot be told apart from one with another list
            continue;
        }
        if( std::ranges::any_of( kept, [ & ]( std::uint32_t k ) { return sameName( k, site ) && sameList( k, site ); } ) )
        {
            continue;
        }
        if( splitDispatchCands( ing, g, site, ownerIndex ).prod.empty() )
        {
            continue;   // only test doubles: nothing production code runs to name, so no element and no clause
        }
        kept.push_back( site );
        out.push_back( site );
        if( out.size() == kForDispatchSites )
        {
            break;
        }
    }
    ownerIndex.reportStats();
    return out;
}
// The MCP `for` twin's body candidates (it has no auto <bodies> bundle): the r=1 row and every ranked-head row sharing its name and
// scope — the decl/def pair the CLI's anchor-restricted head holds on the same name-exact route.
inline std::vector<NodeId> dispatchHeadCandidates( const IngestResult& ing, std::span<const NodeId> head )
{
    std::vector<NodeId> out;
    if( head.empty() || head.front() >= ing.symbols.size() )
    {
        return out;
    }
    const Symbol& top = ing.symbols[ head.front() ];
    for( const NodeId id : head )
    {
        if( id < ing.symbols.size() && ing.symbols[id].name == top.name && ing.symbols[id].scope == top.scope )
        {
            out.push_back( id );
        }
    }
    return out;
}

struct DispatchHopRender
{
    std::string xml;              // <dispatch …>…</dispatch> per site; empty when nothing rides
    std::size_t bodyBytes = 0;    // the body elements' bytes inside xml (the body rate); the rest is markup
};

// A constructor spelling for the element: forctorhop.h's per-language rule, plus Rust `new` (an associated function, not a
// keyword). A switch, not a language-equality predicate: the language-identity ratchet counts those in shared files.
inline bool dispatchCtorName( Lang lang, std::string_view name, std::string_view owner ) noexcept
{
    switch( lang )
    {
        case Lang::Rust: return name == "new";
        default:         return ctor_detail::isCtorName( lang, name, owner );
    }
}

// The constructors of `cand`'s owner: callables of the same scope whose name the language spells a constructor (forctorhop.h
// isCtorName: a C++ `init()` is an ordinary method), and a Rust `new` (an associated function, not a keyword).
inline std::vector<NodeId> dispatchOwnerCtors( const IngestResult& ing, NodeId cand )
{
    std::vector<NodeId> out;
    const Symbol&       c = ing.symbols[ cand ];
    if( c.scope.empty() )
    {
        return out;
    }
    const std::size_t      sep   = c.scope.find_last_of( ".:" );
    const std::string_view owner = sep == std::string::npos ? std::string_view( c.scope ) : std::string_view( c.scope ).substr( sep + 1 );
    for( NodeId id = 0; id < ing.symbols.size(); ++id )
    {
        const Symbol& s = ing.symbols[id];
        if( id != cand && s.lang == c.lang && s.scope == c.scope && ReceiverEvidence::callableKind( s.kind )
            && dispatchCtorName( s.lang, s.name, owner ) )
        {
            out.push_back( id );
        }
    }
    return out;
}

// DISPATCH-HELD-AS (residual pass 11-12, card 4): a candidate type no constructor CALL makes is often held BY VALUE — ninja's
// `RealDiskInterface disk_interface_;`, a member of NinjaMain, built with its owner; a `Foo local;` in a function — and that
// declaration is where the choice is decided. These rows name it with its line as text; a pointer or reference (an injected
// dependency, made elsewhere), a parameter, a test file or test symbol is no row. The member reading comes from the C++ HAS-A
// capture (isCompose, composeRel "creates": by value); the local one from a role=Type use whose line is a by-value declaration.
struct HeldAsRow
{
    NodeId        cand;   // the candidate whose owner type the row holds
    NodeId        from;   // the class (member) or the function (local)
    std::uint32_t ref;    // ing.references index: its file
    bool          member;
    std::uint32_t line = 0;   // its 1-based line (dispatchHeldAs fills it)
};
namespace dispatch_detail
{
// A by-value declaration of `type` STARTING the (trimmed) line: optional `const`/`static`/`mutable` words and a `ns::` qualifier,
// the type word, an identifier, then `;` `(` `{` `=` or `[`. `Foo* p;`, `Foo& r = x;`, `Foo<T> v;` and `int f(Foo x)` are not.
inline bool byValueDecl( std::string_view line, std::string_view type ) noexcept
{
    line = trimWs( line );
    for( const std::string_view w : { std::string_view( "const " ), std::string_view( "static " ), std::string_view( "mutable " ) } )
    {
        if( line.starts_with( w ) )
        {
            line = trimWs( line.substr( w.size() ) );
        }
    }
    const std::size_t at = line.find( type );
    if( at == std::string_view::npos || ( at > 0 && !line.substr( 0, at ).ends_with( "::" ) ) )
    {
        return false;
    }
    if( at > 0 && !std::ranges::all_of( line.substr( 0, at ), []( char c ) { return namesplit::isIdentChar( c ) || c == ':'; } ) )
    {
        return false;
    }
    std::size_t i = at + type.size();
    if( i < line.size() && namesplit::isIdentChar( line[i] ) )
    {
        return false;   // a longer name (`FooBar`)
    }
    while( i < line.size() && line[i] == ' ' )
    {
        ++i;
    }
    const std::size_t nameAt = i;
    while( i < line.size() && namesplit::isIdentChar( line[i] ) )
    {
        ++i;
    }
    if( i == nameAt || std::isdigit( static_cast<unsigned char>( line[nameAt] ) ) )
    {
        return false;
    }
    while( i < line.size() && line[i] == ' ' )
    {
        ++i;
    }
    return i < line.size() && std::string_view( ";({=[" ).find( line[i] ) != std::string_view::npos;
}
// One source line, or "" when the file is unreadable, changed since indexing or shorter than `line`.
inline std::string_view sourceLine( FileTextCache& text, std::uint32_t fid, std::uint32_t line )
{
    const std::string* t = text.text( fid );
    if( t == nullptr || text.stale( fid ) || line == 0 )
    {
        return {};
    }
    const std::span<const std::uint32_t> starts = text.lineStarts( fid );
    if( line > starts.size() )
    {
        return {};
    }
    const std::size_t b = starts[ line - 1 ];
    std::size_t       e = line < starts.size() ? starts[ line ] : t->size();
    while( e > b && ( ( *t )[ e - 1 ] == '\n' || ( *t )[ e - 1 ] == '\r' ) )
    {
        --e;   // the line without its end: trimWs keeps a newline
    }
    return std::string_view( *t ).substr( b, e - b );
}
// A reference's 1-based line: its own, or (a HAS-A member record stores none) the line holding its start byte; 0 when unreadable.
inline std::uint32_t refLine( FileTextCache& text, const Reference& r )
{
    if( r.line != 0 )
    {
        return r.line;
    }
    if( text.text( r.fileId ) == nullptr || text.stale( r.fileId ) )
    {
        return 0;
    }
    const std::span<const std::uint32_t> starts = text.lineStarts( r.fileId );
    return std::uint32_t( rw::sortutil::upperBound( starts, r.startByte ) - starts.begin() );
}
inline bool productionSite( const IngestResult& ing, const Reference& r )
{
    return r.fromSymbol != kNoNode && r.fromSymbol < ing.symbols.size() && !isTestPath( rootRelPath( ing, r.fileId ) ) && !isTestSymbol( ing, r.fromSymbol );
}
}   // namespace dispatch_detail

// The held-as rows of the candidates `bare` (their owners have no non-test constructor caller): members first, then locals, each in
// reference order, one row per (file, line). ONE scan of the reference table for every owner asked about.
inline std::vector<HeldAsRow> dispatchHeldAs( const IngestResult& ing, std::span<const NodeId> bare, FileTextCache& text )
{
    std::vector<HeldAsRow> members, locals;
    if( bare.empty() )
    {
        return members;
    }
    std::vector<std::string_view> typeOf;   // each bare candidate's owner type: its scope's last segment
    for( const NodeId c : bare )
    {
        const std::string_view scope = ing.symbols[c].scope;
        typeOf.push_back( scope.substr( scope.find_last_of( ".:" ) == std::string_view::npos ? 0 : scope.find_last_of( ".:" ) + 1 ) );
    }
    // A short type name two class-like definitions carry (a::Reader beside b::Reader; a symbol's scope keeps no namespace) is
    // ambiguous: a declaration of it cannot say which type it holds, so such a candidate takes no held row (floors, not guesses).
    std::vector<const Symbol*> ownerDef( bare.size(), nullptr );
    std::vector<char>          ambiguous( bare.size(), 0 );
    for( const Symbol& s : ing.symbols )
    {
        if( !ReceiverEvidence::classLike( s.kind ) )
        {
            continue;
        }
        for( std::size_t k = 0; k < bare.size(); ++k )
        {
            if( s.name != typeOf[k] || s.lang != ing.symbols[ bare[k] ].lang )
            {
                continue;
            }
            const Symbol*& first = ownerDef[k];
            if( first != nullptr && ( first->fileId != s.fileId || first->line != s.line ) )
            {
                ambiguous[k] = 1;
            }
            first = first == nullptr ? &s : first;
        }
    }
    for( std::uint32_t i = 0; i < ing.references.size(); ++i )
    {
        const Reference& r = ing.references[i];
        const bool       asMember = r.isCompose && r.composeRel() == "creates" && !r.fieldName().empty();
        const bool       asLocal  = !r.isCompose && r.role == RefRole::Type;
        if( ( !asMember && !asLocal ) || r.isDocLink || !dispatch_detail::productionSite( ing, r ) )
        {
            continue;
        }
        for( std::size_t k = 0; k < bare.size(); ++k )
        {
            const NodeId  c  = bare[k];
            const Symbol& cs = ing.symbols[c];
            if( r.calleeName != typeOf[k] || r.lang != cs.lang )
            {
                continue;
            }
            if( ambiguous[k] != 0 )
            {
                break;   // two types carry this short name: the declaration names neither for sure
            }
            const Symbol& from = ing.symbols[ r.fromSymbol ];
            if( asMember && ReceiverEvidence::classLike( from.kind ) )
            {
                members.push_back( { c, r.fromSymbol, i, true } );
            }
            else if( asLocal && ReceiverEvidence::callableKind( from.kind ) && from.scope != cs.scope
                     && dispatch_detail::byValueDecl( dispatch_detail::sourceLine( text, r.fileId, r.line ), r.calleeName ) )
            {
                locals.push_back( { c, r.fromSymbol, i, false } );
            }
            break;
        }
    }
    members.insert( members.end(), locals.begin(), locals.end() );
    std::vector<HeldAsRow> out;
    for( HeldAsRow h : members )
    {
        const Reference& r = ing.references[ h.ref ];
        h.line             = dispatch_detail::refLine( text, r );
        if( h.line != 0 && std::ranges::none_of( out, [ & ]( const HeldAsRow& o ) { return ing.references[ o.ref ].fileId == r.fileId && o.line == h.line; } ) )
        {
            out.push_back( h );
        }
    }
    return out;
}

// One <s held= of= n= p=file:line>declaration line</s> row (the line redacted like any served source, then cut at kForDispatchHeldText
// on a UTF-8 boundary, ending in "…"). True when the line was cut: the element then says capped="1".
inline bool appendHeldAsRow( std::string& x, const IngestResult& ing, const MemberOwners& owners, const HeldAsRow& h, FileTextCache& text,
                             std::string_view rootArg, RedactCounts* redact, std::vector<char>& esc )
{
    const Reference& r    = ing.references[ h.ref ];
    const Symbol&    from = ing.symbols[ h.from ];
    std::string      line( trimWs( dispatch_detail::sourceLine( text, r.fileId, h.line ) ) );
    redactInPlace( line, redact );   // BEFORE the cut: a secret crossing byte kForDispatchHeldText must reach the redactor whole
    const bool cut = line.size() > kForDispatchHeldText;
    if( cut )
    {
        std::size_t at = kForDispatchHeldText;
        while( at > 0 && ( static_cast<unsigned char>( line[at] ) & 0xC0 ) == 0x80 )
        {
            --at;   // never split a UTF-8 sequence
        }
        line.resize( at );
        line += "\xE2\x80\xA6";   // "…": the reader sees where the text stops
    }
    const std::string_view rp = rootArg.empty() ? std::string_view( ing.files[ r.fileId ] ) : sarif::rootRelativeUri( ing.files[ r.fileId ], rootArg );
    x += h.member ? "<s held=\"member\" of=\"" : "<s held=\"local\" of=\"";
    x += escapeXml( r.calleeName, esc );
    x += "\" n=\"";
    x += escapeXml( h.member ? qualifiedMemberName( owners, from ) + "::" + r.fieldName() : qualifiedMemberName( owners, from ), esc );
    x += "\" p=\"";
    x += escapeXml( rp, esc );
    x += ':' + std::to_string( h.line ) + "\">";
    x += escapeXml( line, esc );
    x += "</s>";
    return cut;
}

// `withBody` false: the MCP `for` twin, which serves no inline body (its bodies ride by fetch_body handle) — rows only.
inline DispatchHopRender renderForDispatchHop( const IngestResult& ing, const Graph& g, std::span<const std::uint32_t> sites, const BodyFoldInputs& bodyIn,
                                               bool withBody = true )
{
    PROFILE_SCOPE_DESCRIBE( "for/section: renderForDispatchHop (the dispatch-hop block)" );
    DispatchHopRender     out;
    std::vector<char>     esc;
    const MemberOwners    owners( ing );
    const CallerHopRowCtx rc{ ing, owners, bodyIn.rootArg, esc };
    FileTextCache         text( ing );
    DispatchOwnerIndex    ownerIndex( ing, g, sites );   // DISPATCH-OWNER-CACHE: one pair of corpus passes for every site here
    for( const std::uint32_t site : sites )
    {
        const Reference&              r     = ing.references[ g.declinedSiteRef[ site ] ];
        const std::span<const NodeId> cands = dispatch_detail::siteCandidates( g, site );
        const DispatchCands    split = splitDispatchCands( ing, g, site, ownerIndex );
        const auto&            prod  = split.prod;
        const std::size_t      tests = split.tests;
        if( prod.empty() )
        {
            continue;   // only test doubles: forDispatchSites never hands such a site over; defensive
        }
        const std::size_t shown = std::min( prod.size(), kForDispatchHopRows );
        // where each shown candidate's type is made: the callers of its constructors, non-test, deduped, capped over the call
        std::vector<std::pair<NodeId, NodeId>> made;   // (caller, ctor)
        std::size_t                            madeTotal = 0;
        std::vector<NodeId>                    bare;      // shown candidates no non-test constructor call makes (DISPATCH-HELD-AS)
        for( std::size_t i = 0; i < shown; ++i )
        {
            bool madeByProduction = false;
            for( const NodeId ctor : dispatchOwnerCtors( ing, prod[i] ) )
            {
                const std::vector<NodeId> ctorTargets{ ctor };
                for( const NodeId caller : oneHopCallerRows( ing, g, ctorTargets ) )
                {
                    if( isTestSymbol( ing, caller ) )
                    {
                        continue;
                    }
                    madeByProduction = true;
                    if( std::ranges::any_of( made, [ & ]( const auto& m ) { return m.first == caller; } ) )
                    {
                        continue;
                    }
                    ++madeTotal;
                    if( made.size() < kForDispatchCtorRows )
                    {
                        made.emplace_back( caller, ctor );
                    }
                }
            }
            if( !madeByProduction && !ing.symbols[ prod[i] ].scope.empty() )
            {
                bare.push_back( prod[i] );
            }
        }
        const std::vector<HeldAsRow> held      = dispatchHeldAs( ing, bare, text );
        const std::size_t            heldShown = std::min( held.size(), kForDispatchHeldRows );
        std::string                  heldXml;   // rendered before the head: a cut declaration line sets capped="1"
        bool                         heldCut = false;
        for( std::size_t i = 0; i < heldShown; ++i )
        {
            heldCut |= appendHeldAsRow( heldXml, ing, owners, held[i], text, bodyIn.rootArg, bodyIn.redact, esc );
        }
        const Symbol&          caller = ing.symbols[ g.declinedSiteCaller[ site ] ];
        // a structurally typed language (TS/JS/Go): the candidate list is a floor, an unlisted object literal / type can run too
        const bool isFloor = langFacts( caller.lang ).structuralTyping;
        const std::string_view rp     = bodyIn.rootArg.empty() ? std::string_view( ing.files[ r.fileId ] ) : sarif::rootRelativeUri( ing.files[ r.fileId ], bodyIn.rootArg );
        std::string            x;
        x += "<dispatch call=\"";
        x += escapeXml( r.recvVar.empty() ? std::string( r.calleeName ) : r.recvVar + ( r.viaArrow ? "->" : "." ) + r.calleeName, esc );
        x += "\" in=\"";
        x += escapeXml( qualifiedMemberName( owners, caller ), esc );
        x += "\" p=\"";
        x += escapeXml( rp, esc );
        x += ':' + std::to_string( r.line ) + "\" cands=\"" + std::to_string( cands.size() ) + "\" shown=\"" + std::to_string( shown ) + '"';
        if( tests > 0 )
        {
            x += " test=\"" + std::to_string( tests ) + '"';
        }
        if( isFloor )
        {
            x += " floor=\"1\"";
        }
        x += " capped=\"";
        x += ( shown < prod.size() || made.size() < madeTotal || heldShown < held.size() || heldCut ) ? "1" : "0";
        x += '"';
        x += nextAttrXml( nextFlag( "--whereis=", r.calleeName ) );
        x += '>';
        for( std::size_t i = 0; i < shown; ++i )
        {
            appendCallerHopRow( x, rc, prod[i], {} );
        }
        for( const auto& [ who, ctor ] : made )
        {
            appendCallerHopRow( x, rc, who, std::string( " ctor=\"" ) + std::string( escapeXml( qualifiedMemberName( owners, ing.symbols[ ctor ] ), esc ) ) + '"' );
        }
        x += heldXml;
        if( withBody && prod.size() == 1 && !isFloor )   // a floor list names no single implementation
        {
            if( const std::optional<std::string> body = fold_detail::renderOneBody( bodyIn, prod.front() ) )
            {
                x += *body;
                out.bodyBytes += body->size();
            }
        }
        x += "</dispatch>";
        out.xml += x;
    }
    ownerIndex.reportStats();
    return out;
}

// The MCP twin's own comment: the element carries its definition beside it (the MCP for header's clauses are fixed at render time).
inline std::string dispatchHopMcpXml( const DispatchHopRender& r )
{
    return r.xml.empty() ? std::string() : "<!-- ripwire for" + std::string( kForDispatchHopLegend ) + " -->" + r.xml;
}

}   // namespace rw
