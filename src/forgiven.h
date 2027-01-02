#pragma once

// forgiven.h — GIVEN-SITE RERANK: `--for=TASK --given=SYM[,SYM...]` and the MCP `for` verb's `given` field (gate test/forgivencheck.sh).
//
// The question it answers: an agent has CONFIRMED one site of a change (it found the function, or it just edited it) and asks
// "what else changes with it?". The plain --for order answers a different question — "what is this task about?" — and the study
// below found it leaves a third of the co-edited functions outside the first ten rows.
//
// WHAT IT DOES. The given sites lead the answer, in the order given. Under them, the function rows of the answer's top files
// (kGivenTopFiles distinct files among its first kGivenFileWindow positive rows, plus each given site's own file) are scored by ONE
// fixed linear blend and the best kGivenHeadRows of them follow the sites. Every other row keeps its place relative to the rest.
//
//     score(k) = 2 · forPrior(k) + max over given sites g of [ body(g,k) / max_k' body(g,k')
//                                                            + ¼ · ( edge(g,k) + twoHop(g,k) + sameClass(g,k) + lineProx(g,k) ) ]
//
//   forPrior   1 / log2( 2 + k's place in the plain --for order )          — what the task already knows
//   body       idf-weighted cosine of the two definitions' subtoken sets (name + doc + body, the persisted lexical rows), idf over the pool
//   edge       a call edge either way between g and k; twoHop: no edge, but two hops through one shared neighbour (either direction)
//   sameClass  same file and the same innermost enclosing class
//   lineProx   same file: 1 / ( 1 + |line(g) − line(k)| / 50 ); another file: 0
//
// WHERE THE WEIGHTS COME FROM. sprint073/fn073/coedit (COEDIT_LOOKUP.md): 742 multi-gold LocBench tune issues, 2,504 (issue,
// confirmed site) queries, a coordinate-ascent fit over the grid {0, ¼, ½, 1, 2, 4} in repo-grouped 5-fold CV. Every fold chose
// these weights (the "C_for" arm). Offline, strict complete@10 of the remaining gold: 53.3 against 36.6 for the plain --for order
// (+16.7, repo-clustered 95% CI [+14.4, +19.1]). Shared rare fields, dict keys and parameters were measured too and added nothing
// (−0.2): their names are body subtokens, so `body` already carries them.
//
// What it cannot do, by construction:
//   - add or drop a row: the answer lists the same rows as plain --for, reordered (gate arm B4);
//   - reach outside the pool: a function outside the top files and the sites' own files keeps its place;
//   - invent a score: the rows take the plain answer's own score values, in the new order (see placeGiven), so every reader of the
//     score distribution (weak=, the adaptive cliff, the file page) reads the values it read before, reassigned.
// Inert when absent: no --given, no call — the ranking is byte-identical to what it was before this header existed. A selector that
// resolves to no definition, or to more than kGivenMaxDefsPerSelector of them, is NAMED in the answer's note and not used.


#include "answergrade.h"         // answergrade::detail::enclosingClass — the innermost class whose span holds a definition
#include "graph.h"               // Graph, resolveAllByNameQualified
#include "infra/shellword.h"     // trimView — a selector's blanks
#include "lexindex.h"            // forEachLexSubtokenHashed, lexTokenIdOf
#include "likely.h"              // LIKELY TO CHANGE TOO: the row/info types and the why= bits likelyPartners below fills
#include "model.h"
#include "serialize.h"           // xmlCommentText — a selector is the caller's text, and the note rides an XML comment

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace rw
{

inline constexpr std::size_t kGivenTopFiles           = 10;   // the study's pool: the top 10 files of the answer...
inline constexpr std::size_t kGivenFileWindow         = 50;   // ...as the distinct files of its first 50 positive rows
inline constexpr std::size_t kGivenHeadRows           = 20;   // reranked function rows placed under the sites (the study graded @5/@10)
inline constexpr std::size_t kGivenMaxSites           = 8;    // selectors read from one --given list
inline constexpr std::size_t kGivenMaxDefsPerSelector = 4;    // a selector naming more definitions than this is too ambiguous to use
inline constexpr float       kGivenWeightFor          = 2.0f;
inline constexpr float       kGivenWeightBody         = 1.0f;
inline constexpr float       kGivenWeightRelation     = 0.25f;   // edge, twoHop, sameClass, lineProx — one weight each, as fitted
inline constexpr float       kGivenLineScale          = 50.0f;


struct GivenSites
{
    std::vector<NodeId>      ids;             // resolved definitions, in the order the selectors named them, deduplicated
    std::uint32_t            selectors = 0;   // selectors that resolved (one selector may resolve to several definitions)
    std::vector<std::string> unresolved;      // selectors that resolve to no definition
    std::vector<std::string> ambiguous;       // "selector (N definitions)"
    std::vector<std::string> oneFile;         // "selector: N definitions in one file, the longest (line L) used" — overloads, registrations
    std::uint32_t            dropped = 0;     // selectors past kGivenMaxSites
};

struct GivenInfo
{
    GivenSites    sites;
    std::uint32_t files     = 0;      // files the pool was drawn from
    std::uint32_t pool      = 0;      // function rows scored
    std::uint32_t placed    = 0;      // reranked rows placed under the sites
    bool          bodyWords = true;   // the index carries the persisted lexical rows `body` reads
};

namespace given_detail
{
// One trimmed, non-empty selector: resolved through the --callers/--edit-check resolver (graph.h), or recorded as not used.
// Every definition in ONE file (typing.overload stubs + the implementation, singledispatch registrations, C++ overloads): the
// selector named that function exactly, so it is one site — the longest definition (the implementation; lowest id on a tie). The
// other definitions are rows like any other: same file, same name words, so the rerank places them itself.
inline std::optional<NodeId> longestInOneFile( const IngestResult& ing, const std::vector<NodeId>& found )
{
    const std::uint32_t file = ing.symbols[ found.front() ].fileId;
    if( !std::ranges::all_of( found, [&]( NodeId id ) { return ing.symbols[id].fileId == file; } ) )
    {
        return std::nullopt;
    }
    return *std::ranges::max_element( found, {}, [&]( NodeId id ) { return std::pair{ ing.symbols[id].loc, NodeId( kNoNode - id ) }; } );
}

inline void addSelector( const IngestResult& ing, std::string_view sel, GivenSites& out )
{
    std::vector<NodeId> found = resolveAllByNameQualified( ing, sel );
    std::erase_if( found, [&]( NodeId id ) { return id >= ing.symbols.size(); } );
    if( found.empty() )
    {
        out.unresolved.emplace_back( sel );
        return;
    }
    if( found.size() > kGivenMaxDefsPerSelector )
    {
        // The resolver widens a file-qualified name past the named file (a path-substring sibling such as numpy's
        // _function_base_impl.pyi beside the .py, declarations to definitions); a site is the file the caller NAMED.
        std::string_view file, name;
        splitQualifiedSpec( sel, file, name );
        std::vector<NodeId> named = found;   // root-relative (`numpy/lib/x.py`, the form --for prints) first, then the cwd spelling
        std::erase_if( named, [&]( NodeId id ) { return rootRelPath( ing, ing.symbols[id].fileId ) != file; } );
        if( named.empty() )
        {
            named = file.empty() ? found : preferExactFile( ing, file, found );
        }
        const std::optional<NodeId> one   = longestInOneFile( ing, named );
        if( !one )
        {
            out.ambiguous.push_back( std::string( sel ) + " (" + std::to_string( found.size() ) + " definitions)" );
            return;
        }
        std::string said = "'" + std::string( sel ) + "' has " + std::to_string( named.size() ) + " definitions in one file, the longest (line "
                           + std::to_string( ing.symbols[*one].line ) + ") used";
        if( named.size() < found.size() )
        {
            said += "; " + std::to_string( found.size() - named.size() ) + " more in other files not used";
        }
        out.oneFile.push_back( std::move( said ) );
        found = { *one };
    }
    ++out.selectors;
    for( const NodeId id : found )
    {
        if( std::ranges::find( out.ids, id ) == out.ids.end() )
        {
            out.ids.push_back( id );
        }
    }
}
} // namespace given_detail

// "a,b , c" → each selector, trimmed; empty pieces skipped; at most kGivenMaxSites read, the rest counted.
inline GivenSites resolveGivenSites( const IngestResult& ing, std::string_view spec )
{
    GivenSites out;
    for( std::size_t at = 0; at <= spec.size(); )
    {
        const std::size_t      comma = std::min( spec.find( ',', at ), spec.size() );
        const std::string_view sel   = shellword::trimView( spec.substr( at, comma - at ) );
        at                           = comma + 1;
        if( sel.empty() )
        {
            continue;
        }
        if( out.selectors + out.unresolved.size() + out.ambiguous.size() >= kGivenMaxSites )
        {
            ++out.dropped;
            continue;
        }
        given_detail::addSelector( ing, sel, out );
    }
    return out;
}

// The resolved sites alone, for the surfaces that only need to know WHICH rows are sites (the head round-robin verdicts, the
// --pack-task bundle): empty for "" and for a list that resolves to nothing — the same inert case applyGivenRerank leaves alone.
inline std::vector<NodeId> givenSiteIds( const IngestResult& ing, std::string_view spec )
{
    return spec.empty() ? std::vector<NodeId>() : resolveGivenSites( ing, spec ).ids;
}

namespace given_detail
{
// The plain order — score desc, id asc, every row, as the deep candidates list prints it — and each row's place in it.
struct PlainOrder
{
    std::vector<NodeId>        order;
    std::vector<std::uint32_t> pos;
};
// IEEE magnitude increases with absolute value. Keep subnormals ordered even under fast-math,
// and put NaNs with both signed zeros so unordered comparisons never reach the sort.
inline std::int32_t plainRankKey( float score ) noexcept
{
    const auto bits = std::bit_cast<std::uint32_t>( score );
    const auto mag  = std::int32_t( bits & 0x7fffffffu );
    if( mag > 0x7f800000 ) { return 0; }
    return ( bits >> 31 ) ? -mag : mag;
}
inline PlainOrder plainOrder( const std::vector<float>& rank )
{
    PlainOrder po;
    po.order.resize( rank.size() );
    po.pos.resize( rank.size() );
    std::size_t posEnd = 0, negBegin = rank.size();
    for( std::size_t i = 0; i < rank.size(); ++i )
    {
        const auto key = plainRankKey( rank[i] );
        if( key > 0 ) { po.order[posEnd++] = NodeId( i ); }
        else if( key < 0 ) { po.order[--negBegin] = NodeId( i ); }
    }
    const auto keyOf = [ &rank ]( NodeId id ) { return std::pair{ -plainRankKey( rank[id] ), id }; };
    std::ranges::sort( std::span( po.order ).first( posEnd ), {}, keyOf );
    std::ranges::sort( std::span( po.order ).subspan( negBegin ), {}, keyOf );
    // The large zero bucket is already in id order when read from rank.
    for( std::size_t i = 0; i < rank.size(); ++i )
    {
        if( plainRankKey( rank[i] ) == 0 ) { po.order[posEnd++] = NodeId( i ); }
    }
    for( std::uint32_t j = 0; j < po.order.size(); ++j )
    {
        po.pos[ po.order[j] ] = j;
    }
    return po;
}

// The pool's files, as a mask over file ids: the first kGivenTopFiles distinct files of the first kGivenFileWindow positive rows,
// plus each site's own file. `files` receives how many.
inline std::vector<char> poolFileMask( const IngestResult& ing, const std::vector<float>& rank, const PlainOrder& po, const std::vector<NodeId>& given,
                                       std::uint32_t& files )
{
    std::vector<char> mask( ing.files.size() + 1, 0 );
    files            = 0;
    const auto add   = [ & ]( NodeId i )
    {
        const std::uint32_t f = ing.symbols[i].fileId;
        if( f < mask.size() && !mask[f] )
        {
            mask[f] = 1;
            ++files;
        }
    };
    const std::size_t window = std::min( kGivenFileWindow, po.order.size() );
    for( std::size_t j = 0; j < window && files < kGivenTopFiles && rank[ po.order[j] ] > 0.0f; ++j )
    {
        add( po.order[j] );
    }
    for( const NodeId s : given )
    {
        add( s );
    }
    return mask;
}

// Every function or method row of the masked files, the sites excluded.
inline std::vector<NodeId> functionPool( const IngestResult& ing, const std::vector<char>& mask, const std::vector<NodeId>& given )
{
    std::vector<NodeId> pool;
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( s.fileId < mask.size() && mask[ s.fileId ] && ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && std::ranges::find( given, i ) == given.end() )
        {
            pool.push_back( i );
        }
    }
    return pool;
}

// A definition's subtoken ids: its persisted doc+body row plus its own name's subtokens, ascending and unique. Empty without lex stats.
inline void appendWordsOf( const IngestResult& ing, NodeId i, std::vector<std::uint32_t>& out )
{
    const std::size_t idx = i;
    if( !ing.hasLexStats || idx >= ing.symbols.size() || idx + 1 >= ing.lexTokenRowOffsets.size() ) { return; }
    const std::size_t lo = ing.lexTokenRowOffsets[idx], hi = ing.lexTokenRowOffsets[idx + 1];
    if( lo > hi || hi > ing.lexTokenIds.size() ) { return; }
    const std::size_t base = out.size();
    const auto stored = std::span( ing.lexTokenIds ).subspan( lo, hi - lo );
    out.insert( out.end(), stored.begin(), stored.end() );
    forEachLexSubtokenHashed( ing.symbols[idx].name, [ & ]( std::size_t b, std::size_t e, std::uint64_t h )
    {
        const std::int64_t id = e - b >= 2 ? lexTokenIdOf( ing.lexTokenDict, h ) : -1;
        if( id >= 0 ) { out.push_back( std::uint32_t( id ) ); }
    } );
    // Ingest and snapshot rows are already sorted and unique. Only name hits can add duplicates.
    if( out.size() == base + stored.size() ) { return; }
    auto tail = std::span( out ).subspan( base );
    std::ranges::sort( tail );
    out.resize( out.size() - std::ranges::unique( tail ).size() );
}

// Pool rows, then site rows. Dense IDs index the weights but retain each row's original summation order.
struct PoolWords
{
    std::vector<std::uint32_t> wordIds;
    std::vector<std::size_t>   wordOff = { 0 };
    std::vector<float>         idf2;
    std::vector<double>        norm;

    std::span<const std::uint32_t> row( std::size_t r ) const noexcept
    {
        return std::span( wordIds ).subspan( wordOff[r], wordOff[r + 1] - wordOff[r] );
    }

    double sum( std::size_t r, const std::vector<float>& weights ) const
    {
        const auto words = row( r );
        return std::accumulate( words.begin(), words.end(), 0.0, [ & ]( double s, std::uint32_t w ) { return s + weights[w]; } );
    }

    float scoreBodies( std::size_t siteRow, std::size_t poolSize, std::vector<float>& body, std::vector<float>& siteWeight ) const
    {
        body.assign( poolSize, 0.0f );
        const auto words = row( siteRow );
        if( words.empty() ) { return 0.0f; }
        siteWeight.resize( idf2.size() );
        for( const std::uint32_t w : words ) { siteWeight[w] = idf2[w]; }
        float best = 0.0f;
        for( std::size_t k = 0; k < poolSize; ++k )
        {
            body[k] = float( sum( k, siteWeight ) / ( norm[siteRow] * norm[k] ) );
            best    = std::max( best, body[k] );
        }
        for( const std::uint32_t w : words ) { siteWeight[w] = 0.0f; }
        return best;
    }
};

inline void indexPoolWords( PoolWords& pw )
{
    HashMap<std::uint32_t, std::uint32_t> dense;
    std::vector<std::size_t>              freq;
    for( std::uint32_t& word : pw.wordIds )
    {
        const auto [ it, fresh ] = dense.try_emplace( word, std::uint32_t( freq.size() ) );
        if( fresh ) { freq.push_back( 0 ); }
        word = it->second;
        ++freq[word];
    }
    const double n = double( pw.wordOff.size() - 1 );
    pw.idf2.reserve( freq.size() );
    for( const std::size_t count : freq )
    {
        const double df  = double( count );
        const double idf = std::log( 1.0 + ( n - df + 0.5 ) / ( df + 0.5 ) );
        pw.idf2.push_back( float( idf * idf ) );
    }
}

inline PoolWords poolWords( const IngestResult& ing, const std::vector<NodeId>& pool, const std::vector<NodeId>& given )
{
    PoolWords         pw;
    const std::size_t rows = pool.size() + given.size();
    pw.wordOff.reserve( rows + 1 );
    for( const std::vector<NodeId>* part : { &pool, &given } )
    {
        for( const NodeId i : *part )
        {
            appendWordsOf( ing, i, pw.wordIds );
            pw.wordOff.push_back( pw.wordIds.size() );
        }
    }
    indexPoolWords( pw );
    pw.norm.reserve( rows );
    for( std::size_t r = 0; r < rows; ++r )
    {
        const double s = pw.sum( r, pw.idf2 );
        pw.norm.push_back( s > 0.0 ? std::sqrt( s ) : 1.0 );
    }
    return pw;
}

// The undirected call neighbours of `x` (callees from the out-edge CSR, callers from the in-edge CSR), self excluded.
template<class Fn>
inline void forEachNeighbour( const Graph& g, NodeId x, Fn&& fn )
{
    if( std::size_t( x ) + 1 < g.outOff.size() )
    {
        for( std::uint32_t e = g.outOff[x]; e < g.outOff[x + 1]; ++e )
        {
            fn( g.outTargets[e] );
        }
    }
    const std::uint32_t* ro = g.inEdges.rowOffsets();
    if( ro != nullptr && x < g.inEdges.rows() )
    {
        for( std::uint32_t e = ro[x]; e < ro[x + 1]; ++e )
        {
            fn( NodeId( g.inEdges.colIndices()[e] ) );
        }
    }
}

// The relation part of the blend for ONE site: body similarity normalised by its best value over the pool, plus ¼ for each of
// edge, two-hop, same class and line proximity. rel[k] keeps the best over the sites read so far.
// The kLikely* bits of one (site, row) pair, from the facts the blend just read.
inline std::uint8_t likelyWhyBits( bool edge, bool hop2, bool sameClass, bool near, bool text ) noexcept
{
    return std::uint8_t( unsigned( edge ) * kLikelyCall | unsigned( hop2 ) * kLikelyHop2 | unsigned( sameClass ) * kLikelyClass
                         | unsigned( near ) * kLikelyNear | unsigned( text ) * kLikelyText );
}

struct SiteScan
{
    const IngestResult&  ing;
    const Graph&         g;
    const std::vector<NodeId>& pool;
    const PoolWords&     pw;
    std::vector<std::uint32_t> stamp;      // per symbol: the 1-based site whose neighbour it is
    std::vector<NodeId>        poolClass;  // per pool row: its enclosing class, read lazily (kUnread until then)
    std::vector<std::uint8_t>  why = {};   // per pool row: the kLikely* facts between the LAST scored site and the row (likelyPartners)
    static constexpr NodeId    kUnread = kNoNode - 1;

    std::vector<float> body = {}, siteWeight = {};

    NodeId classOf( std::size_t k )
    {
        if( poolClass[k] == kUnread )
        {
            poolClass[k] = answergrade::detail::enclosingClass( ing, ing.symbols[ pool[k] ] );
        }
        return poolClass[k];
    }
    bool twoHop( NodeId k, std::uint32_t site ) const
    {
        bool hit = false;
        forEachNeighbour( g, k, [ & ]( NodeId x ) { hit = hit || ( x < stamp.size() && stamp[x] == site ); } );
        return hit;
    }
    void scoreSite( std::size_t s, NodeId site, std::vector<float>& rel )
    {
        why.assign( pool.size(), 0 );
        const std::uint32_t mark = std::uint32_t( s + 1 );
        forEachNeighbour( g, site, [ & ]( NodeId x ) { if( x < stamp.size() && x != site ) { stamp[x] = mark; } } );
        const float   bmax   = pw.scoreBodies( pool.size() + s, pool.size(), body, siteWeight );
        const Symbol& sd     = ing.symbols[site];
        const NodeId  sClass = answergrade::detail::enclosingClass( ing, sd );
        for( std::size_t k = 0; k < pool.size(); ++k )
        {
            const Symbol& kd        = ing.symbols[ pool[k] ];
            const bool    edge      = stamp[ pool[k] ] == mark;
            const bool    hop2      = !edge && twoHop( pool[k], mark );
            const bool    sameFile  = kd.fileId == sd.fileId;
            const bool    sameClass = sameFile && sClass != kNoNode && classOf( k ) == sClass;
            const float   dl        = float( kd.line > sd.line ? kd.line - sd.line : sd.line - kd.line );
            const float   lineProx  = sameFile ? 1.0f / ( 1.0f + dl / kGivenLineScale ) : 0.0f;
            const float   bodyShare = bmax > 0.0f ? body[k] / bmax : 0.0f;
            const float   r         = kGivenWeightBody * bodyShare + kGivenWeightRelation * ( float( edge ) + float( hop2 ) + float( sameClass ) + lineProx );
            rel[k] = s == 0 ? r : std::max( rel[k], r );
            why[k] = likelyWhyBits( edge, hop2, sameClass, lineProx >= 0.5f, bodyShare >= kLikelyTextShare );   // lineProx >= ½ ⇔ within 50 lines
        }
    }
};

// The pool's indices, best blend score first: 2 · forPrior + the relation part; ties by the plain order. The head is its first rows.
inline std::vector<std::uint32_t> poolByScore( const PlainOrder& po, const std::vector<NodeId>& pool, const std::vector<float>& rel )
{
    std::vector<float>         score( pool.size() );
    std::vector<std::uint32_t> byScore( pool.size() );
    for( std::uint32_t k = 0; k < pool.size(); ++k )
    {
        score[k]   = kGivenWeightFor / float( std::log2( 2.0 + double( po.pos[ pool[k] ] ) ) ) + rel[k];
        byScore[k] = k;
    }
    std::ranges::sort( byScore, [ & ]( std::uint32_t a, std::uint32_t b ) { return score[a] != score[b] ? score[a] > score[b] : po.pos[ pool[a] ] < po.pos[ pool[b] ]; } );
    return byScore;
}

// The new order: the sites, the reranked head, then every other row in its plain order.
inline std::vector<NodeId> givenOrder( const PlainOrder& po, const std::vector<NodeId>& given, const std::vector<NodeId>& head, std::vector<char>& lead )
{
    std::vector<NodeId> order;
    order.reserve( po.order.size() );
    for( const std::vector<NodeId>* part : { &given, &head } )
    {
        for( const NodeId i : *part )
        {
            order.push_back( i );
            lead[i] = 1;
        }
    }
    for( const NodeId i : po.order )
    {
        if( !lead[i] )
        {
            order.push_back( i );
        }
    }
    return order;
}

// Reassign the answer's own score values to the new order. `sortedVals` is the old scores sorted descending; `live` marks a row that
// must stay positive (it was, or it now leads). A tie that would break the new order (equal value, lower id after a higher one) is
// nudged one float step down; a live row that would land on 0 takes half its predecessor's value.
inline void placeGiven( std::vector<float>& rank, const std::vector<NodeId>& order, const std::vector<float>& sortedVals, const std::vector<char>& live )
{
    float prev = 0.0f;
    for( std::size_t j = 0; j < order.size(); ++j )
    {
        const NodeId id     = order[j];
        const bool   brokeTie = j > 0 && std::min( sortedVals[j], prev ) == prev && id < order[j - 1];
        float        val    = j > 0 ? std::min( sortedVals[j], prev ) : sortedVals[j];
        val                 = brokeTie ? std::nextafter( prev, prev > 0.0f ? 0.0f : -1.0f ) : val;
        val                 = live[id] && !( val > 0.0f ) ? ( prev > 0.0f ? prev * 0.5f : 1.0f ) : val;
        rank[id]            = val;
        prev                = val;
    }
}

} // namespace given_detail

// Explicit and inferred sites use the same relation weights, but each caller chooses its own pool.
struct GivenRelation { std::vector<NodeId> pool; std::vector<float> rel; };
inline GivenRelation givenRelation( const IngestResult& ing, const Graph& g, const std::vector<NodeId>& given, std::vector<NodeId> pool )
{
    using namespace given_detail;
    GivenRelation out;
    out.pool = std::move( pool );
    out.rel.assign( out.pool.size(), 0.0f );
    const PoolWords pw = poolWords( ing, out.pool, given );
    SiteScan        scan{ ing, g, out.pool, pw, std::vector<std::uint32_t>( ing.symbols.size(), 0 ), std::vector<NodeId>( out.pool.size(), SiteScan::kUnread ) };
    for( std::size_t s = 0; s < given.size(); ++s ) { scan.scoreSite( s, given[s], out.rel ); }
    return out;
}

// Rerank `rank` (size N, the final --for scores) around the resolved sites. Runs LAST, on the fully resolved order.
inline GivenInfo applyGivenRerank( const IngestResult& ing, const Graph& g, std::vector<float>& rank, GivenSites sites )
{
    using namespace given_detail;
    GivenInfo info;
    info.bodyWords                    = ing.hasLexStats;
    info.sites                        = std::move( sites );
    const std::vector<NodeId>& given  = info.sites.ids;
    if( given.empty() || rank.size() != ing.symbols.size() || rank.empty() )
    {
        return info;
    }
    const PlainOrder           po       = plainOrder( rank );
    const GivenRelation        relation = givenRelation( ing, g, given, functionPool( ing, poolFileMask( ing, rank, po, given, info.files ), given ) );
    const std::vector<NodeId>& pool     = relation.pool;
    info.pool                           = std::uint32_t( pool.size() );

    // score = 2 · forPrior + the best relation over the sites
    const std::vector<std::uint32_t> byScore = poolByScore( po, pool, relation.rel );
    std::vector<NodeId> head;
    for( std::size_t k = 0; k < std::min( kGivenHeadRows, pool.size() ); ++k )
    {
        head.push_back( pool[ byScore[k] ] );
    }

    std::vector<char>         lead( rank.size(), 0 );
    const std::vector<NodeId> order = givenOrder( po, given, head, lead );
    std::vector<float>        sortedVals( rank.size() );
    std::vector<char>         live( rank.size(), 0 );
    for( std::size_t j = 0; j < po.order.size(); ++j )
    {
        sortedVals[j]          = rank[ po.order[j] ];
        live[ po.order[j] ]    = rank[ po.order[j] ] > 0.0f || lead[ po.order[j] ];
    }
    placeGiven( rank, order, sortedVals, live );
    info.placed = std::uint32_t( head.size() );
    return info;
}

// LIKELY TO CHANGE TOO: after an edit, the functions --for ranks with the task around the edited ANCHORS. Each anchor gets its own
// --given head (the blend above, that anchor the only site); the heads are merged by best rank — a row's place is its best place under
// any anchor, ties to the earlier anchor, then the plain order. The anchor study (sprint073/fn073/coedit situ_binary.py, 742 tune
// issues, m of n gold already edited) chose this merge: in random edit order it beat the last-edited anchor alone by +4.9 strict
// complete@10 at m >= 2 and tied it at m = 1. The anchors themselves are never rows. `rank` is the task's final --for order.
namespace given_detail
{
// One anchor's --given head, the anchors themselves skipped: ( row, its kLikely* facts with the anchor ), best first.
inline std::vector<std::pair<NodeId, std::uint8_t>> anchorHead( const IngestResult& ing, const Graph& g, const std::vector<float>& rank, const PlainOrder& po,
                                                                NodeId anchor, const std::vector<NodeId>& anchors )
{
    const std::vector<NodeId> site{ anchor };
    std::uint32_t             files = 0;
    const std::vector<NodeId> pool  = functionPool( ing, poolFileMask( ing, rank, po, site, files ), site );
    const PoolWords           pw    = poolWords( ing, pool, site );
    std::vector<float>        rel( pool.size(), 0.0f );
    SiteScan scan{ ing, g, pool, pw, std::vector<std::uint32_t>( rank.size(), 0 ), std::vector<NodeId>( pool.size(), SiteScan::kUnread ) };
    scan.scoreSite( 0, anchor, rel );
    std::vector<std::pair<NodeId, std::uint8_t>> head;
    for( const std::uint32_t k : poolByScore( po, pool, rel ) )
    {
        if( head.size() == kGivenHeadRows )
        {
            break;
        }
        if( std::ranges::find( anchors, pool[k] ) == anchors.end() )
        {
            head.emplace_back( pool[k], scan.why[k] );
        }
    }
    return head;
}
} // namespace given_detail

inline LikelyInfo likelyPartners( const IngestResult& ing, const Graph& g, const std::vector<float>& rank, std::vector<NodeId> anchors )
{
    using namespace given_detail;
    LikelyInfo info;
    info.bodyWords = ing.hasLexStats;
    std::erase_if( anchors, [ & ]( NodeId a ) { return a >= ing.symbols.size(); } );
    const std::vector<NodeId> edited = anchors;   // every edited function stays out of the list, not only the ones that score
    if( anchors.size() > kGivenMaxSites )
    {
        info.dropped = std::uint32_t( anchors.size() - kGivenMaxSites );   // disclosed: anchors_dropped=
        anchors.resize( kGivenMaxSites );
    }
    info.anchors = std::uint32_t( anchors.size() );
    if( anchors.empty() || rank.size() != ing.symbols.size() )
    {
        return info;
    }
    struct Best
    {
        std::uint32_t place  = UINT32_MAX;
        std::uint32_t anchor = UINT32_MAX;
        std::uint8_t  why    = 0;
    };
    const PlainOrder    po = plainOrder( rank );
    std::vector<Best>   best( rank.size() );
    std::vector<NodeId> seen;
    for( std::uint32_t j = 0; j < anchors.size(); ++j )
    {
        const std::vector<std::pair<NodeId, std::uint8_t>> head = anchorHead( ing, g, rank, po, anchors[j], edited );
        for( std::uint32_t place = 0; place < head.size(); ++place )
        {
            const auto [ id, why ] = head[place];
            seen.insert( seen.end(), best[id].place == UINT32_MAX, id );   // once: the first time any head holds this row
            best[id] = place < best[id].place ? Best{ place, j, why } : best[id];
        }
    }
    std::ranges::sort( seen, [ & ]( NodeId a, NodeId b )
    {
        return std::tie( best[a].place, best[a].anchor, po.pos[a] ) < std::tie( best[b].place, best[b].anchor, po.pos[b] );
    } );
    info.total = std::uint32_t( seen.size() );
    for( std::size_t k = 0; k < std::min( kLikelyRowsShown, seen.size() ); ++k )
    {
        info.rows.push_back( LikelyRow{ seen[k], anchors[ best[ seen[k] ].anchor ], best[ seen[k] ].why } );
    }
    return info;
}

// The answer's disclosure: which sites lead, how the rows under them were chosen, and every selector that was NOT used, by name.
inline std::string givenNote( const GivenInfo& info, const IngestResult& ing )
{
    const GivenSites& s = info.sites;
    std::string       note;
    if( !s.ids.empty() )
    {
        note += " [given: " + std::to_string( s.ids.size() ) + ( s.ids.size() == 1 ? " site leads" : " sites lead" ) + " the rows (";
        for( std::size_t i = 0; i < s.ids.size(); ++i )
        {
            note += ( i ? ", " : "" ) + xmlCommentText( ing.symbols[ s.ids[i] ].name );   // `operator--` is a name
        }
        note += "); the next " + std::to_string( info.placed ) + " are the best of " + std::to_string( info.pool ) + " function rows of "
                + std::to_string( info.files ) + " top files, reranked around them by body words, call edges, same class, line distance and the task order";   // no "--" here: the note rides XML comments
        note += info.bodyWords ? "]" : " (this index carries no body words: that term scored 0)]";
    }
    for( const std::string& o : s.oneFile )
    {
        note += " [given: " + xmlCommentText( o ) + "]";
    }
    for( const std::string& u : s.unresolved )
    {
        note += " [given: '" + xmlCommentText( u ) + "' resolves to no definition - not used]";
    }
    for( const std::string& a : s.ambiguous )
    {
        note += " [given: '" + xmlCommentText( a ) + "' is too ambiguous to use - spell it path::Name or file:name]";
    }
    if( s.dropped > 0 )
    {
        note += " [given: " + std::to_string( s.dropped ) + " selector(s) past the first " + std::to_string( kGivenMaxSites ) + " not read]";
    }
    return note;
}

} // namespace rw
