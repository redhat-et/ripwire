#pragma once
// Q4 NEAR-NAMESAKE — the duplication kind's name-side facet, REPORT-ONLY. The clone kinds (duplication, new-clone-of-reused-helper)
// compare BODIES: a new function that re-implements an existing one in different tokens slips under their similarity floor. Its NAME
// often does not: `parseHeaderLine(a, b)` added beside an untouched `parseHeaderLines(a, b)` is the second copy of a role the tree already
// fills. This pass lists each NEW function whose name-subtoken set is within Jaccard kNamesakeMinSim of an EXISTING function in a file
// the change did not add a function to, at the same parameter count, with the callee-set overlap beside it so the reader can tell a
// re-implementation (callees shared) from a homonym (none).
//
// It never makes a row: regressions= / gating= / the exit code never read it, and no ack applies. A name match is a weak signal whose
// precision differs by language and naming culture; it stays report-only until a per-language ledger of judged matches exists
// (METHODOLOGY §9: honesty lives in attributes). Hence the CHANCE CONTROL: for the language and size band (log2 of loc) of each new
// function, the share of EXISTING functions of that band that find a namesake in another file by the same rule (`chance=`), so a
// match is read against how often one turns up for any function of that size. expected= sums those shares over the new functions:
// n= well above expected= says this change names its functions after existing ones more than the tree does by itself.
//
// The match is exact (no candidate cap): prefix filtering over a token -> postings index. A pair with Jaccard >= t shares at least
// ceil(t * |A|) of A's tokens, so one of A's first |A| - ceil(t * |A|) + 1 tokens (rarest first) is shared; probing only those finds
// every pair. The size-band sample is the one bound: at most kNamesakeChanceSample functions per band, taken in key order, its size
// printed as chance_n=.
#include "graph.h"
#include "lexical.h"   // subtokens — the repo's one identifier splitter
#include "model.h"
#include "infra/jsonesc.h"    // escapeMcp — the JSON twin
#include "infra/sortutil.h"   // sortUnique
#include "qdsection.h"         // reportSectionXml / reportSectionJson — the report-only sections' one shape

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace rw::quality
{

inline constexpr double      kNamesakeMinSim       = 0.5;   // name-subtoken Jaccard floor
inline constexpr std::size_t kNamesakeChanceSample = 256;   // existing functions sampled per (language, size band) for chance=
inline constexpr std::size_t kNamesakeShown        = 20;    // rows listed, the rest counted in more=

struct NamesakeRow
{
    std::string   path;          // the new function, root-relative
    std::uint32_t line = 0;
    std::string   n;             // its name
    std::string   of;            // the existing namesake's name
    std::string   ofP;           // its path:line
    double        sim       = 0; // name-subtoken Jaccard
    double        calleeSim = 0; // callee-set Jaccard (0 when either calls nothing resolved)
    std::uint16_t arity     = 0;
    double        chance    = 0; // the size band's match share
    std::uint32_t chanceN   = 0; // functions that share was measured on (0 = no band sample: chance= unknown)
};

struct NamesakeNotes
{
    std::vector<NamesakeRow> rows;
    std::uint32_t            newFns   = 0;   // new functions judged
    std::uint32_t            pool     = 0;   // existing functions in untouched files they were compared against
    std::uint32_t            banded   = 0;   // new functions whose band had a sample (expected= sums over these)
    double                   expected = 0;   // sum of chance= over the banded new functions
    bool                     ran      = false;
};

namespace namesake_detail
{

// One callable's comparable facts: its distinct name subtokens as ids into the pass's vocabulary, rarest first.
struct Entry
{
    NodeId                     at = 0;
    std::vector<std::uint32_t> toks;
};

inline std::uint32_t sizeBand( std::uint32_t loc ) noexcept
{
    return std::uint32_t( std::bit_width( loc ) );   // log2 bands: 1, 2-3, 4-7, 8-15, ...
}

inline double jaccard( const std::vector<std::uint32_t>& a, const std::vector<std::uint32_t>& b ) noexcept   // both sorted, unique
{
    const std::size_t common = rw::sortutil::sortedIntersectSize( a, b );
    const std::size_t uni    = a.size() + b.size() - common;
    return uni == 0 ? 0.0 : double( common ) / double( uni );
}

// The callee-set Jaccard, over the CSR's deduped, ascending out-targets.
inline double calleeJaccard( const Graph& g, NodeId a, NodeId b ) noexcept
{
    if( std::size_t( a ) + 1 >= g.outOff.size() || std::size_t( b ) + 1 >= g.outOff.size() )
    {
        return 0.0;
    }
    const std::vector<std::uint32_t> ca( g.outTargets.begin() + g.outOff[a], g.outTargets.begin() + g.outOff[a + 1] );
    const std::vector<std::uint32_t> cb( g.outTargets.begin() + g.outOff[b], g.outTargets.begin() + g.outOff[b + 1] );
    return jaccard( ca, cb );
}

// The two sides of the comparison: the new functions, and the existing ones in files this change added no function to (a namesake
// beside the new code in the same file is the author's own sibling, in plain view). Test and fixture files are on neither side.
struct Sides
{
    std::vector<Entry>                    fresh;
    std::vector<Entry>                    pool;
    std::vector<std::vector<std::string>> freshNames;
    std::vector<std::vector<std::string>> poolNames;
};

// Token -> id, sorted by token for lookup. Ids run in ascending global frequency (then spelling), so an entry's sorted ids are its
// rarest tokens first.
inline std::vector<std::pair<std::string_view, std::uint32_t>> tokenIdsRarestFirst( const Sides& sides )
{
    std::vector<std::string_view> vocab;
    for( const auto* names : { &sides.poolNames, &sides.freshNames } )
    {
        for( const std::vector<std::string>& v : *names )
        {
            vocab.insert( vocab.end(), v.begin(), v.end() );
        }
    }
    std::ranges::sort( vocab );
    std::vector<std::pair<std::uint32_t, std::string_view>> byFreq;   // (count, token)
    for( auto run = vocab.begin(); run != vocab.end(); )
    {
        const auto past = rw::sortutil::upperBound( run, vocab.end(), *run );
        byFreq.push_back( { std::uint32_t( past - run ), *run } );
        run = past;
    }
    std::ranges::sort( byFreq );
    std::vector<std::pair<std::string_view, std::uint32_t>> idOf;
    idOf.reserve( byFreq.size() );
    for( std::size_t r = 0; r < byFreq.size(); ++r )
    {
        idOf.push_back( { byFreq[r].second, std::uint32_t( r ) } );
    }
    std::ranges::sort( idOf );
    return idOf;
}

// Whether pool function `cs` may be named a namesake of new function `qs`: another file, the same language and parameter count, and not
// the same method name (in another type that is an override or an interface's implementation, not a near-namesake).
inline bool admissible( const Symbol& qs, const Symbol& cs ) noexcept
{
    if( cs.fileId == qs.fileId || cs.lang != qs.lang || cs.params != qs.params )
    {
        return false;
    }
    return !( cs.name == qs.name && cs.kind == SymKind::Method && qs.kind == SymKind::Method );
}

// The best namesake of one new function: highest name similarity, then callee overlap, then the nearer size, then the canonical id.
struct Pick
{
    std::uint32_t at     = std::uint32_t( -1 );
    double        sim    = 0;
    double        callee = 0;
};

// The pool's postings and the probe. Token ids are assigned in ascending global frequency order, so an entry's sorted ids are its
// rarest tokens first and its probe prefix avoids the common ones whenever the threshold allows.
class Index
{
public:
    Index( const IngestResult& ing, Sides& sides ) : ing_( ing ), pool_( sides.pool )
    {
        const std::vector<std::pair<std::string_view, std::uint32_t>> idOf = tokenIdsRarestFirst( sides );
        const auto encode = [ & ]( std::vector<Entry>& entries, const std::vector<std::vector<std::string>>& names )
        {
            for( std::size_t e = 0; e < entries.size(); ++e )
            {
                for( const std::string& t : names[e] )
                {
                    entries[e].toks.push_back( rw::sortutil::lowerBound( idOf, std::string_view( t ), std::less<>{}, []( const auto& pr ) { return pr.first; } )->second );
                }
                std::ranges::sort( entries[e].toks );
            }
        };
        encode( sides.pool, sides.poolNames );
        encode( sides.fresh, sides.freshNames );
        postings_.assign( idOf.size(), {} );
        for( std::size_t e = 0; e < pool_.size(); ++e )
        {
            for( std::uint32_t t : pool_[e].toks )
            {
                postings_[t].push_back( std::uint32_t( e ) );
            }
        }
        seen_.assign( pool_.size(), std::uint32_t( -1 ) );
    }

    // Visit every pool entry in another file, at the same arity, whose name Jaccard with `q` is at least the floor, once each.
    template<class Visit>
    void probe( const Entry& q, std::uint32_t stamp, Visit&& visit )
    {
        const Symbol&     qs     = ing_.symbols[q.at];
        const std::size_t a      = q.toks.size();
        const std::size_t need   = std::size_t( std::ceil( kNamesakeMinSim * double( a ) - 1e-9 ) );
        const std::size_t prefix = a - need + 1;
        for( std::size_t k = 0; k < prefix && k < a; ++k )
        {
            for( std::uint32_t e : postings_[q.toks[k]] )
            {
                if( seen_[e] == stamp )
                {
                    continue;
                }
                seen_[e] = stamp;
                if( pool_[e].at == q.at || !admissible( qs, ing_.symbols[pool_[e].at] ) )
                {
                    continue;
                }
                const double sim = jaccard( q.toks, pool_[e].toks );
                if( sim + 1e-9 >= kNamesakeMinSim )
                {
                    visit( e, sim );
                }
            }
        }
    }

    // The best namesake of `q` (Pick above).
    Pick best( const Graph& g, const Entry& q, std::uint32_t stamp )
    {
        const std::uint32_t qloc = ing_.symbols[q.at].loc;
        const auto          dloc = [ & ]( std::uint32_t e )
        {
            const std::uint32_t loc = ing_.symbols[pool_[e].at].loc;
            return loc > qloc ? loc - qloc : qloc - loc;
        };
        Pick pick;
        probe( q, stamp, [ & ]( std::uint32_t e, double sim )
        {
            const double callee = calleeJaccard( g, q.at, pool_[e].at );
            bool better = pick.at == std::uint32_t( -1 ) || sim > pick.sim || ( sim == pick.sim && callee > pick.callee );
            if( !better && sim == pick.sim && callee == pick.callee )
            {
                better = dloc( e ) != dloc( pick.at ) ? dloc( e ) < dloc( pick.at ) : g.canonId[pool_[e].at] < g.canonId[pool_[pick.at].at];
            }
            if( better )
            {
                pick = { e, sim, callee };
            }
        } );
        return pick;
    }

private:
    const IngestResult&                     ing_;
    const std::vector<Entry>&               pool_;
    std::vector<std::vector<std::uint32_t>> postings_;
    std::vector<std::uint32_t>              seen_;
};

// A function or method with a body whose extent and scope are trusted: not a function-local def, not a test-scoped one.
inline bool judgeable( const Symbol& s ) noexcept
{
    const bool fnWithBody = ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && isDefinitionNotDeclaration( s );
    return fnWithBody && s.extentSuspect == 0 && s.fnLocal == 0 && s.testScope == 0;
}

// A name's distinct subtokens, or none for a one-word name (run, parse): that matches by coincidence, not by role.
inline std::vector<std::string> judgedNameTokens( std::string_view name )
{
    std::vector<std::string> toks;
    subtokens( name, toks );
    rw::sortutil::sortUnique( toks );
    if( toks.size() < 2 )
    {
        toks.clear();
    }
    return toks;
}

template<class IsNew, class PathIsTest>
inline Sides collectSides( const IngestResult& ing, const std::vector<std::uint64_t>& keyByNode, std::string_view root, IsNew&& isNew, PathIsTest&& pathIsTest )
{
    Sides                     sides;
    Sides                     all;
    std::vector<std::uint8_t> touched( ing.files.size(), 0 );
    std::vector<std::uint8_t> fileIsTest( ing.files.size(), 0 );
    for( std::size_t f = 0; f < ing.files.size(); ++f )
    {
        fileIsTest[f] = pathIsTest( relForHash( ing.files[f], root ) ) ? 1 : 0;
    }
    const std::size_t n = std::min( ing.symbols.size(), keyByNode.size() );
    for( std::size_t i = 0; i < n; ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( !judgeable( s ) || keyByNode[i] == 0 || s.fileId >= ing.files.size() || fileIsTest[s.fileId] != 0 )
        {
            continue;
        }
        const bool fresh = isNew( NodeId( i ), keyByNode[i] );
        touched[s.fileId] |= std::uint8_t( fresh );   // before the name filter: a file that gained even run() is not a pool file
        std::vector<std::string> toks = judgedNameTokens( s.name );
        if( toks.empty() )
        {
            continue;
        }
        if( fresh )
        {
            sides.fresh.push_back( { NodeId( i ), {} } );
            sides.freshNames.push_back( std::move( toks ) );
        }
        else
        {
            all.pool.push_back( { NodeId( i ), {} } );
            all.poolNames.push_back( std::move( toks ) );
        }
    }
    for( std::size_t e = 0; e < all.pool.size(); ++e )
    {
        if( touched[ing.symbols[all.pool[e].at].fileId] == 0 )
        {
            sides.pool.push_back( std::move( all.pool[e] ) );
            sides.poolNames.push_back( std::move( all.poolNames[e] ) );
        }
    }
    return sides;
}

// The chance control, per (language, size band) a new function falls in: the share of a key-ordered sample of the band's pool
// functions that find a namesake in another file. Sorted by key.
struct Band
{
    std::uint32_t key    = 0;
    std::uint32_t hits   = 0;
    std::uint32_t sample = 0;

    double chance() const noexcept { return sample == 0 ? 0.0 : double( hits ) / double( sample ); }
};

inline std::uint32_t bandKey( const Symbol& s ) noexcept
{
    return ( std::uint32_t( s.lang ) << 8 ) | sizeBand( s.loc );
}

inline std::vector<Band> chanceBands( const IngestResult& ing, const std::vector<std::uint64_t>& keyByNode, const Sides& sides, Index& index, std::uint32_t& stamp )
{
    std::vector<Band> bands;
    for( const Entry& q : sides.fresh )
    {
        bands.push_back( { bandKey( ing.symbols[q.at] ), 0, 0 } );
    }
    std::ranges::sort( bands, std::less<>{}, &Band::key );
    bands.erase( std::unique( bands.begin(), bands.end(), []( const Band& x, const Band& y ) { return x.key == y.key; } ), bands.end() );
    std::vector<std::pair<std::uint64_t, std::uint32_t>> order;   // (key, pool index): the sample's deterministic order
    order.reserve( sides.pool.size() );
    for( std::size_t e = 0; e < sides.pool.size(); ++e )
    {
        order.push_back( { keyByNode[sides.pool[e].at], std::uint32_t( e ) } );
    }
    std::ranges::sort( order );
    for( const auto& [ key, e ] : order )
    {
        const auto it = rw::sortutil::lowerBound( bands, bandKey( ing.symbols[sides.pool[e].at] ), std::less<>{}, &Band::key );
        if( it == bands.end() || it->key != bandKey( ing.symbols[sides.pool[e].at] ) || it->sample >= kNamesakeChanceSample )
        {
            continue;
        }
        ++it->sample;
        bool hit = false;
        index.probe( sides.pool[e], ++stamp, [ & ]( std::uint32_t, double ) { hit = true; } );
        it->hits += hit ? 1u : 0u;
    }
    return bands;
}

}   // namespace namesake_detail

// The pass. `isNew(node, key)` is the delta's new-symbol test (the Origin's existed / moved oracle), passed in so this header needs only
// the model; `pathIsTest` is the test/fixture path rule the clone kinds apply.
template<class IsNew, class PathIsTest>
inline NamesakeNotes findNearNamesakes( const IngestResult& ing, const Graph& g, const std::vector<std::uint64_t>& keyByNode, std::string_view root,
                                        IsNew&& isNew, PathIsTest&& pathIsTest )
{
    using namespace namesake_detail;
    NamesakeNotes notes;
    notes.ran   = true;
    Sides sides = collectSides( ing, keyByNode, root, isNew, pathIsTest );
    notes.newFns = std::uint32_t( sides.fresh.size() );
    notes.pool   = std::uint32_t( sides.pool.size() );
    if( sides.fresh.empty() || sides.pool.empty() )
    {
        return notes;
    }
    Index                   index( ing, sides );
    std::uint32_t           stamp = 0;
    const std::vector<Band> bands = chanceBands( ing, keyByNode, sides, index, stamp );
    for( const Entry& q : sides.fresh )
    {
        const Symbol& qs   = ing.symbols[q.at];
        const Band&   band = *rw::sortutil::lowerBound( bands, bandKey( qs ), std::less<>{}, &Band::key );
        if( band.sample != 0 )
        {
            ++notes.banded;
            notes.expected += band.chance();
        }
        const Pick best = index.best( g, q, ++stamp );
        if( best.at == std::uint32_t( -1 ) )
        {
            continue;
        }
        const Symbol& bs = ing.symbols[sides.pool[best.at].at];
        notes.rows.push_back( { std::string( relForHash( ing.files[qs.fileId], root ) ), qs.line, qs.name, bs.name,
                                std::format( "{}:{}", relForHash( ing.files[bs.fileId], root ), bs.line ), best.sim, best.callee, qs.params,
                                band.chance(), band.sample } );
    }
    std::ranges::sort( notes.rows, {}, []( const NamesakeRow& r ) { return std::tie( r.path, r.line, r.n ); } );
    return notes;
}

// Whether the <namesakes> section (and its legend) is in the document: the pass ran and judged a new function.
inline bool sectionShown( const NamesakeNotes& ns ) noexcept
{
    return ns.ran && ns.newFns != 0;
}

// The <namesakes> section as data (qdsection.h renders it): absent when the pass judged no new function. Never a row, never gating.
inline Section sectionOf( const NamesakeNotes& ns )
{
    Section sec{ "namesakes", "nn", { { "new_fns", std::to_string( ns.newFns ) }, { "n", std::to_string( ns.rows.size() ) }, { "expected", std::format( "{:.1f}", ns.expected ) },
                                      { "banded", std::to_string( ns.banded ) }, { "pool", std::to_string( ns.pool ) } }, {}, ns.rows.size() };
    for( std::size_t i = 0; i < ns.rows.size() && i < kNamesakeShown; ++i )
    {
        const NamesakeRow& r = ns.rows[i];
        sec.rows.push_back( { { "p", std::format( "{}:{}", r.path, r.line ), true }, { "n", r.n, true }, { "of", r.of, true }, { "of_p", r.ofP, true },
                              { "sim", std::format( "{:.2f}", r.sim ) }, { "callee_sim", std::format( "{:.2f}", r.calleeSim ) }, { "arity", std::to_string( r.arity ) },
                              { "chance", r.chanceN == 0 ? std::string() : std::format( "{:.2f}", r.chance ), false, true },
                              { "chance_n", std::to_string( r.chanceN ) } } );   // chance_n=0: no band sample, chance= unknown and absent
    }
    return sec;
}

}   // namespace rw::quality
