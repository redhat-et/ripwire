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
//   edge       a call edge either way between g and k; twoHop: no edge, but a shared caller or callee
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
#include "model.h"
#include "serialize.h"           // xmlCommentText — a selector is the caller's text, and the note rides an XML comment

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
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

namespace given_detail
{
// The plain order — score desc, id asc, every row, as the deep candidates list prints it — and each row's place in it.
struct PlainOrder
{
    std::vector<NodeId>        order;
    std::vector<std::uint32_t> pos;
};
inline PlainOrder plainOrder( const std::vector<float>& rank )
{
    PlainOrder po;
    po.order.resize( rank.size() );
    po.pos.resize( rank.size() );
    for( NodeId i = 0; i < rank.size(); ++i )
    {
        po.order[i] = i;
    }
    std::ranges::sort( po.order, [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; } );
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
inline std::vector<std::uint32_t> wordsOf( const IngestResult& ing, NodeId i )
{
    std::vector<std::uint32_t> w;
    if( !ing.hasLexStats || std::size_t( i ) + 1 >= ing.lexTokenRowOffsets.size() )
    {
        return w;
    }
    w.assign( ing.lexTokenIds.begin() + std::ptrdiff_t( ing.lexTokenRowOffsets[i] ), ing.lexTokenIds.begin() + std::ptrdiff_t( ing.lexTokenRowOffsets[i + 1] ) );
    forEachLexSubtokenHashed( ing.symbols[i].name, [ & ]( std::size_t b, std::size_t e, std::uint64_t h )
    {
        const std::int64_t id = e - b >= 2 ? lexTokenIdOf( ing.lexTokenDict, h ) : -1;
        if( id >= 0 )
        {
            w.push_back( std::uint32_t( id ) );
        }
    } );
    std::ranges::sort( w );
    w.erase( std::unique( w.begin(), w.end() ), w.end() );
    return w;
}

// The pool's word sets and their idf (n = pool + sites: the study's universe held the site too), each set's norm precomputed.
struct PoolWords
{
    std::vector<std::uint32_t>              vocab;   // distinct subtoken ids, ascending
    std::vector<float>                      idf2;    // parallel: idf squared
    std::vector<std::vector<std::uint32_t>> words;   // pool rows first, then the sites
    std::vector<double>                     norm;    // parallel to words

    float weight( std::uint32_t w ) const
    {
        return idf2[ std::size_t( std::ranges::lower_bound( vocab, w ) - vocab.begin() ) ];
    }
    // the idf-weighted cosine numerator of two ascending id sets
    double shared( const std::vector<std::uint32_t>& a, const std::vector<std::uint32_t>& b ) const
    {
        std::vector<std::uint32_t> common;
        common.reserve( std::min( a.size(), b.size() ) );
        std::ranges::set_intersection( a, b, std::back_inserter( common ) );
        double s = 0.0;
        for( const std::uint32_t w : common )
        {
            s += weight( w );
        }
        return s;
    }
};
inline PoolWords poolWords( const IngestResult& ing, const std::vector<NodeId>& pool, const std::vector<NodeId>& given )
{
    PoolWords                  pw;
    std::vector<std::uint32_t> all;
    for( const std::vector<NodeId>* part : { &pool, &given } )
    {
        for( const NodeId i : *part )
        {
            pw.words.push_back( wordsOf( ing, i ) );
            all.insert( all.end(), pw.words.back().begin(), pw.words.back().end() );
        }
    }
    std::ranges::sort( all );
    const double n = double( pw.words.size() );
    for( std::size_t a = 0; a < all.size(); )
    {
        const std::size_t b   = std::size_t( std::upper_bound( all.begin() + std::ptrdiff_t( a ), all.end(), all[a] ) - all.begin() );
        const double      df  = double( b - a );
        const double      idf = std::log( 1.0 + ( n - df + 0.5 ) / ( df + 0.5 ) );
        pw.vocab.push_back( all[a] );
        pw.idf2.push_back( float( idf * idf ) );
        a = b;
    }
    for( const std::vector<std::uint32_t>& ws : pw.words )
    {
        double s = 0.0;
        for( const std::uint32_t w : ws )
        {
            s += pw.weight( w );
        }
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
struct SiteScan
{
    const IngestResult&  ing;
    const Graph&         g;
    const std::vector<NodeId>& pool;
    const PoolWords&     pw;
    std::vector<std::uint32_t> stamp;      // per symbol: the 1-based site whose neighbour it is
    std::vector<NodeId>        poolClass;  // per pool row: its enclosing class, read lazily (kUnread until then)
    static constexpr NodeId    kUnread = kNoNode - 1;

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
        const std::uint32_t mark = std::uint32_t( s + 1 );
        forEachNeighbour( g, site, [ & ]( NodeId x ) { if( x < stamp.size() && x != site ) { stamp[x] = mark; } } );
        const std::vector<std::uint32_t>& sw = pw.words[ pool.size() + s ];
        std::vector<float> body( pool.size(), 0.0f );
        float              bmax = 0.0f;
        for( std::size_t k = 0; k < pool.size(); ++k )
        {
            body[k] = float( pw.shared( sw, pw.words[k] ) / ( pw.norm[ pool.size() + s ] * pw.norm[k] ) );
            bmax    = std::max( bmax, body[k] );
        }
        const Symbol& sd     = ing.symbols[site];
        const NodeId  sClass = answergrade::detail::enclosingClass( ing, sd );
        for( std::size_t k = 0; k < pool.size(); ++k )
        {
            const Symbol& kd        = ing.symbols[ pool[k] ];
            const bool    edge      = stamp[ pool[k] ] == mark;
            const bool    sameFile  = kd.fileId == sd.fileId;
            const bool    sameClass = sameFile && sClass != kNoNode && classOf( k ) == sClass;
            const float   dl        = float( kd.line > sd.line ? kd.line - sd.line : sd.line - kd.line );
            const float   lineProx  = sameFile ? 1.0f / ( 1.0f + dl / kGivenLineScale ) : 0.0f;
            const float   r         = kGivenWeightBody * ( bmax > 0.0f ? body[k] / bmax : 0.0f )
                                      + kGivenWeightRelation * ( float( edge ) + float( !edge && twoHop( pool[k], mark ) ) + float( sameClass ) + lineProx );
            rel[k] = s == 0 ? r : std::max( rel[k], r );
        }
    }
};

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
    const PlainOrder          po   = plainOrder( rank );
    const std::vector<NodeId> pool = functionPool( ing, poolFileMask( ing, rank, po, given, info.files ), given );
    info.pool                      = std::uint32_t( pool.size() );

    // score = 2 · forPrior + the best relation over the sites
    const PoolWords    pw   = poolWords( ing, pool, given );
    std::vector<float> rel( pool.size(), 0.0f );
    SiteScan           scan{ ing, g, pool, pw, std::vector<std::uint32_t>( rank.size(), 0 ), std::vector<NodeId>( pool.size(), SiteScan::kUnread ) };
    for( std::size_t s = 0; s < given.size(); ++s )
    {
        scan.scoreSite( s, given[s], rel );
    }
    std::vector<float>         score( pool.size() );
    std::vector<std::uint32_t> byScore( pool.size() );
    for( std::uint32_t k = 0; k < pool.size(); ++k )
    {
        score[k]   = kGivenWeightFor / float( std::log2( 2.0 + double( po.pos[ pool[k] ] ) ) ) + rel[k];
        byScore[k] = k;
    }
    std::ranges::sort( byScore, [ & ]( std::uint32_t a, std::uint32_t b ) { return score[a] != score[b] ? score[a] > score[b] : po.pos[ pool[a] ] < po.pos[ pool[b] ]; } );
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
                + std::to_string( info.files ) + " top files, reranked around them by body words, call edges, same class, line distance and the --for order";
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
