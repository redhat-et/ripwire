#pragma once
// forltrfeatures.h — LTR-FEATURE-DUMP and the learned reranker's FEATURE VECTOR (dev surface; the vector is shared with the reranker).
//
// RIPWIRE_LTR_FEATURES=<dir>/ makes `--for=TASK --format=candidates` write <dir>/<KEY>.tsv, KEY = fnv1a64( TASK + '\0' + the basename
// of the --cache= file, "" without one ) in 16 lowercase hex digits (an evaluator gives each instance its own index blob, so two instances
// with the same issue text at two commits of one repository get two files): one line per candidate
// of a WIDE set — the ranked head (kLtrRankedRows rows of positive final score) plus graph, file and class neighbours of the top rows
// (gen_* columns say which) — with the identity of the row and the feature vector ltrFeatureRows computes. The answer is
// byte-identical with and without the variable (stdout, stderr and rc); armed, the ranking scores exhaustively (the H2 MaxScore pruning
// is exact for the top-k, so the emitted rows cannot move). Unset it costs one getenv per candidates call. One file per task, so many
// evaluator processes can write into one directory; a second call with the same task rewrites the file.
//
// THE FILE: `# ripwire.ltr_features/v2 columns=N features=F`, then the N column names, then one row per candidate (tab-separated).
// FEATURES are language-neutral: the final rank and score, the lexical score and each lift pass's change (the ROW-FEATURE-DUMP
// recorder's stages), query-term evidence (name / any field / path, with BM25 idf), graph (fan-in/out, hop distance to the top rows and
// to the rows a mention lifted), file level (the file's rank, best and pooled score, rank inside the file), structure (size,
// complexity, doc bytes, kind class, test path) and how the row was generated. No history: the evaluator's checkouts are depth 1.
// A path that is not an existing directory ending in '/' is disclosed on stderr and writes nothing; the answer is never touched.
#include "filter.h" // isTestPath
#include "forrowfeatures.h" // RowFeatureRecorder: the lexical score, tier and per-stage scores (captured, never written by this file)
#include "graph.h" // Graph CSR + inEdges
#include "infra/Diagnostics.h"
#include "infra/emit.h"
#include "infra/hashutil.h" // fnv1a64
#include "infra/namesplit.h" // forEachRunOf, isIdentChar, hasIdentifierShape
#include "infra/ownedfile.h"
#include "infra/sortutil.h"
#include "lexical.h" // LexTermEvidence, routeLower
#include "model.h"
#include "resolve.h" // canonicalIdForEmit
#include "sarif.h" // rootPrefixOf / rootRelativeUri: the candidates export's own p= spelling

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace rw
{
inline constexpr std::string_view kLtrFeaturesSchema = "ripwire.ltr_features/v2";
inline constexpr std::size_t kLtrRankedRows = 1000; // the ranked head: rows of positive final score, best first
inline constexpr std::size_t kLtrSeedRows = 20; // graph / class neighbours are generated from this many top rows
inline constexpr std::size_t kLtrSeedFiles = 10; // every definition of this many top files is a candidate
inline constexpr std::size_t kLtrMaxExtraRows = 2000; // generated (non-head) rows, in seed order, at most
inline constexpr std::uint8_t kLtrMaxHops = 4; // hop distances are walked this far; further reads kLtrMaxHops + 1
inline constexpr std::size_t kLtrMaxPath = 4096;

// How a candidate entered the set (bit flags; a row can carry several).
enum LtrGen : std::uint8_t
{
    kLtrGenRanked = 1,
    kLtrGenCallee = 2,
    kLtrGenCaller = 4,
    kLtrGenFile = 8,
    kLtrGenScope = 16,
};

// THE FEATURE VECTOR. Order is the model's input order: append only, and bump kLtrFeaturesSchema when a meaning changes.
inline constexpr std::array<std::string_view, 65> kLtrFeatureNames = {
    "rank_log", "score_rel", "score", "lex_rel", "lex", "tier",
    "d_anchor", "d_mention", "d_file_subject", "d_path_upstream", "d_graph_pull", "d_siblift", "d_pool", "d_expand", "d_cochange",
    "d_doc_mention", "d_file_prior", "d_post",
    "name_hits", "name_idf_frac", "any_hits", "any_idf_frac", "path_hits", "path_idf_frac", "q_terms", "q_idf",
    "fan_in_log", "fan_out_log", "hop_top1", "hop_top5", "hop_lift",
    "same_file_top1", "same_scope_top1", "same_dir_top1",
    "file_rank_log", "file_best_rel", "file_sum_rel", "file_npos_log", "file_nsyms_log", "rank_in_file_log", "file_rank1",
    "loc_log", "cx_log", "body_log", "kind_fn", "kind_class", "kind_data", "is_test", "is_doc", "path_depth", "name_len", "def_count_log",
    "gen_ranked", "gen_callee", "gen_caller", "gen_file", "gen_scope", "route_name_exact",
    "name_exact_in_task", "name_lower_in_task", "name_code_in_task", "scope_in_task", "stem_in_task", "dir_in_task", "file_qcov" };
inline constexpr std::size_t kLtrFeatureCount = kLtrFeatureNames.size();
static_assert( std::size_t( RowStage::Count ) == 11, "the d_* stage block above lists RowStage in order" );
inline constexpr std::array<std::string_view, 9> kLtrIdentityColumns = { "task", "node", "path", "name", "canon", "kind", "line", "rank", "gen" };

// The rows and their features, row-major (ids.size() × kLtrFeatureCount).
struct LtrRows
{
    std::vector<NodeId> ids;
    std::vector<std::uint8_t> gen;
    std::vector<std::uint32_t> rank; // 1-based place in the (score desc, id asc) order of the whole corpus
    std::vector<float> feats;
};

// What the feature vector reads beyond the index and graph, and how wide the candidate set is.
struct LtrInputs
{
    std::string_view task;
    const std::vector<float>& finalRank;
    const RowFeatureRecorder& rec; // lex, tier, after[] (captured by the ranking passes)
    const LexTermEvidence& evidence;
    bool routeNameExact = false;
    std::size_t headRows = kLtrRankedRows; // the ranked head's cap
    // false: list the ranked head only (the reranker). A head row's features, its gen_* bits included, are the same either way: the
    // bits are set on every row a seed reaches, listed or not.
    bool collectExtras = true;
};

namespace ltr_detail
{
inline float log1pf( double v ) noexcept
{
    return float( std::log1p( std::max( 0.0, v ) ) );
}
inline double valueOf( const std::vector<float>& v, NodeId id ) noexcept
{
    return id < v.size() ? double( v[id] ) : 0.0;
}

// Undirected breadth-first hop distances from `seeds`, at most kLtrMaxHops (kLtrMaxHops + 1: not reached). FIFO over unit hops, so a
// node's first distance is its least; O(nodes + edges) at worst.
inline std::vector<std::uint8_t> hopsFrom( const Graph& g, std::size_t n, const std::vector<NodeId>& seeds )
{
    std::vector<std::uint8_t> dist( n, std::uint8_t( kLtrMaxHops + 1 ) );
    std::deque<NodeId> queue;
    for( const NodeId s : seeds )
    {
        if( s < n && dist[s] != 0 )
        {
            dist[s] = 0;
            queue.push_back( s );
        }
    }
    while( !queue.empty() )
    {
        const NodeId u = queue.front();
        queue.pop_front();
        if( dist[u] >= kLtrMaxHops )
        {
            continue;
        }
        const auto reach = [&]( NodeId v )
        {
            if( v < n && dist[v] > dist[u] + 1 )
            {
                dist[v] = std::uint8_t( dist[u] + 1 );
                queue.push_back( v );
            }
        };
        demote_detail::forNeighbours( g, u, /*forward=*/true, /*provenOnly=*/false, reach );
        demote_detail::forNeighbours( g, u, /*forward=*/false, /*provenOnly=*/false, reach );
    }
    return dist;
}

inline std::string_view dirOf( std::string_view path ) noexcept
{
    const std::size_t cut = path.rfind( '/' );
    return cut == std::string_view::npos ? std::string_view() : path.substr( 0, cut );
}

inline bool isFnKind( SymKind k ) noexcept
{
    return k == SymKind::Function || k == SymKind::Method || k == SymKind::FuncType || k == SymKind::Macro;
}
inline bool isClassKind( SymKind k ) noexcept
{
    return k == SymKind::Class || k == SymKind::Struct || k == SymKind::Interface || k == SymKind::NamedType;
}

// The task's identifier tokens: maximal [A-Za-z0-9_] runs of 3+ bytes, as written and lowercased, each sorted and unique; `code` holds
// the code-shaped ones (an underscore, an interior capital, or a '(' right after).
struct TaskTokens
{
    std::vector<std::string> exact, lower, code;
};
inline TaskTokens taskTokens( std::string_view task )
{
    TaskTokens t;
    namesplit::forEachRunOf( task, []( std::string_view s, std::size_t i ) { return namesplit::isIdentChar( s[i] ); },
                             [&]( std::string_view tok, std::size_t from )
                             {
                                 if( tok.size() < 3 )
                                 {
                                     return;
                                 }
                                 t.exact.emplace_back( tok );
                                 t.lower.push_back( routeLower( tok ) );
                                 const std::size_t after = from + tok.size();
                                 if( tok.contains( '_' ) || namesplit::hasIdentifierShape( tok ) || ( after < task.size() && task[after] == '(' ) )
                                 {
                                     t.code.emplace_back( tok );
                                 }
                             } );
    for( std::vector<std::string>* v : { &t.exact, &t.lower, &t.code } )
    {
        sortutil::sortUnique( *v );
    }
    return t;
}
inline bool hasToken( const std::vector<std::string>& v, std::string_view tok )
{
    return std::ranges::binary_search( v, tok, std::less<> {} );
}

// The whole corpus in (score desc, id asc) order, each row's 1-based place in it, and the top score (1 when none is positive).
struct RankOrder
{
    std::vector<NodeId> order;
    std::vector<std::uint32_t> pos;
    double top = 1.0;
};
inline RankOrder rankOrder( const std::vector<float>& rank )
{
    RankOrder o;
    const std::size_t S = rank.size();
    o.order.resize( S );
    for( NodeId i = 0; i < S; ++i )
    {
        o.order[i] = i;
    }
    sortutil::radixSortByScoreDescId( o.order, rank );
    o.pos.assign( S, 0 );
    for( std::size_t k = 0; k < S; ++k )
    {
        o.pos[o.order[k]] = std::uint32_t( k + 1 );
    }
    o.top = S > 0 && rank[o.order[0]] > 0.0f ? double( rank[o.order[0]] ) : 1.0;
    return o;
}

// Per-file aggregates over the positive scores: best and pooled score, positive and total row counts, each row's 1-based place inside
// its file, and the files in order of their best row.
struct FileAgg
{
    std::vector<float> best, sum;
    std::vector<std::uint32_t> npos, nsyms, inFile, order, rank;
};
inline FileAgg fileAggregates( const IngestResult& ing, const std::vector<float>& rank, const RankOrder& ro )
{
    const std::size_t F = ing.files.size();
    FileAgg a { .best = std::vector<float>( F, 0.0f ), .sum = std::vector<float>( F, 0.0f ), .npos = std::vector<std::uint32_t>( F, 0 ),
                .nsyms = std::vector<std::uint32_t>( F, 0 ), .inFile = std::vector<std::uint32_t>( ing.symbols.size(), 0 ), .order = {},
                .rank = std::vector<std::uint32_t>( F, 0 ) };
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId < F )
        {
            ++a.nsyms[s.fileId];
        }
    }
    for( const NodeId id : ro.order )
    {
        const std::uint32_t f = ing.symbols[id].fileId;
        if( rank[id] <= 0.0f || f >= F )
        {
            continue;
        }
        if( a.npos[f] == 0 )
        {
            a.best[f] = rank[id];
            a.order.push_back( f );
        }
        a.sum[f] += rank[id];
        a.inFile[id] = ++a.npos[f];
    }
    for( std::size_t k = 0; k < a.order.size(); ++k )
    {
        a.rank[a.order[k]] = std::uint32_t( k + 1 );
    }
    return a;
}

// The candidate set: the ranked head, then (collectExtras) the generated neighbours of the top rows, each tagged with how it entered.
struct Candidates
{
    std::vector<NodeId> ids;
    std::vector<std::uint8_t> gen;
    std::vector<NodeId> seeds; // the top kLtrSeedRows rows of positive score
    std::size_t extras = 0;
    bool collectExtras = true;

    void add( NodeId v, std::uint8_t why )
    {
        if( v >= gen.size() )
        {
            return;
        }
        if( gen[v] == 0 )
        {
            if( !collectExtras )
            {
                gen[v] |= why; // not listed; the bit is harmless (only listed rows are read)
                return;
            }
            if( extras >= kLtrMaxExtraRows )
            {
                return;
            }
            ++extras;
            ids.push_back( v );
        }
        gen[v] |= why;
    }
};
// class siblings: same file, same non-empty scope as a seed (and the scope's own definition, named by the scope's last segment)
inline void addScopeSiblings( const IngestResult& ing, Candidates& c )
{
    std::vector<std::pair<std::uint32_t, std::string_view>> scopes;
    for( const NodeId s : c.seeds )
    {
        const Symbol& sym = ing.symbols[s];
        if( !sym.scope.empty() )
        {
            scopes.emplace_back( sym.fileId, std::string_view( sym.scope ) );
        }
    }
    sortutil::sortUnique( scopes );
    if( scopes.empty() )
    {
        return;
    }
    for( const Symbol& sym : ing.symbols )
    {
        const std::pair<std::uint32_t, std::string_view> key( sym.fileId, std::string_view( sym.scope ) );
        if( !sym.scope.empty() && std::ranges::binary_search( scopes, key ) )
        {
            c.add( sym.id, kLtrGenScope );
        }
    }
}
// every definition of the top files, in id order
inline void addTopFileDefs( const IngestResult& ing, const FileAgg& fa, Candidates& c )
{
    std::vector<std::uint32_t> topFiles( fa.order.begin(), fa.order.begin() + std::ptrdiff_t( std::min( fa.order.size(), kLtrSeedFiles ) ) );
    std::ranges::sort( topFiles );
    for( const Symbol& sym : ing.symbols )
    {
        if( std::ranges::binary_search( topFiles, sym.fileId ) )
        {
            c.add( sym.id, kLtrGenFile );
        }
    }
}
inline Candidates generateCandidates( const IngestResult& ing, const Graph& g, const LtrInputs& in, const RankOrder& ro, const FileAgg& fa )
{
    const std::vector<float>& rank = in.finalRank;
    const std::size_t S = rank.size();
    Candidates c { .ids = {}, .gen = std::vector<std::uint8_t>( S, 0 ), .seeds = {}, .extras = 0, .collectExtras = in.collectExtras };
    for( std::size_t k = 0; k < S && k < in.headRows && rank[ro.order[k]] > 0.0f; ++k )
    {
        c.gen[ro.order[k]] |= kLtrGenRanked;
        c.ids.push_back( ro.order[k] );
    }
    for( std::size_t k = 0; k < S && c.seeds.size() < kLtrSeedRows && rank[ro.order[k]] > 0.0f; ++k )
    {
        c.seeds.push_back( ro.order[k] );
    }
    for( const NodeId s : c.seeds )
    {
        demote_detail::forNeighbours( g, s, /*forward=*/true, /*provenOnly=*/false, [&]( NodeId v ) { c.add( v, kLtrGenCallee ); } );
        demote_detail::forNeighbours( g, s, /*forward=*/false, /*provenOnly=*/false, [&]( NodeId v ) { c.add( v, kLtrGenCaller ); } );
    }
    addScopeSiblings( ing, c );
    addTopFileDefs( ing, fa, c );
    return c;
}

// every row a mention / file-subject / text-anchor pass lifted, in id order
inline std::vector<NodeId> liftedRows( const RowFeatureRecorder& rec )
{
    std::vector<NodeId> lifted;
    for( const RowStage st : { RowStage::Mention, RowStage::FileSubject, RowStage::PathUpstream } )
    {
        const std::vector<float>& after = rec.after[std::size_t( st )];
        const std::vector<float>& before = rowfeat_detail::before( rec, std::size_t( st ) );
        for( NodeId i = 0; i < after.size() && i < before.size(); ++i )
        {
            if( after[i] > before[i] )
            {
                lifted.push_back( i );
            }
        }
    }
    sortutil::sortUnique( lifted );
    return lifted;
}

// definitions sharing each candidate's name: one pass over the corpus against the sorted candidate name hashes
using NameCount = std::pair<std::uint64_t, std::uint32_t>;
inline std::vector<NameCount> nameCounts( const IngestResult& ing, const std::vector<std::uint64_t>& nameHash )
{
    std::vector<std::uint64_t> keys = nameHash;
    sortutil::sortUnique( keys );
    std::vector<NameCount> counts;
    counts.reserve( keys.size() );
    for( const std::uint64_t k : keys )
    {
        counts.emplace_back( k, 0u );
    }
    for( const Symbol& sym : ing.symbols )
    {
        const std::uint64_t h = hashutil::fnv1a64( sym.name );
        const auto it = std::ranges::lower_bound( counts, h, {}, &NameCount::first );
        if( it != counts.end() && it->first == h )
        {
            ++it->second;
        }
    }
    return counts;
}

// The query's terms (at most maskWords × 64), each term's idf (negative read as 0), their sum, and the lexical score's top.
struct QueryIdf
{
    std::size_t W = 0, T = 0;
    std::vector<double> idf;
    double qIdf = 0.0, qIdfDiv = 1.0, lexDiv = 1.0;
};
inline QueryIdf queryIdf( const LexTermEvidence& ev, const std::vector<float>& lex )
{
    QueryIdf q;
    q.W = ev.maskWords;
    q.T = std::min( ev.terms.size(), q.W * 64 );
    q.idf.assign( q.T, 0.0 );
    for( std::size_t u = 0; u < q.T; ++u )
    {
        q.idf[u] = u < ev.df.size() ? std::max( 0.0, ev.idf( u ) ) : 0.0;
        q.qIdf += q.idf[u];
    }
    q.qIdfDiv = q.qIdf > 0.0 ? q.qIdf : 1.0;
    double lexTop = 0.0;
    for( const float v : lex )
    {
        lexTop = std::max( lexTop, double( v ) );
    }
    q.lexDiv = lexTop > 0.0 ? lexTop : 1.0;
    return q;
}

// per candidate file, the OR of its definitions' any-field term masks (sorted file ids; W words a file)
struct FileMasks
{
    std::vector<std::uint32_t> files;
    std::vector<std::uint64_t> mask;
};
inline FileMasks fileMasks( const IngestResult& ing, const LexTermEvidence& ev, const std::vector<NodeId>& ids, std::size_t W )
{
    FileMasks m;
    for( const NodeId id : ids )
    {
        m.files.push_back( ing.symbols[id].fileId );
    }
    sortutil::sortUnique( m.files );
    m.mask.assign( m.files.size() * std::max<std::size_t>( W, 1 ), 0 );
    if( W == 0 )
    {
        return m;
    }
    for( const Symbol& sym : ing.symbols )
    {
        const auto it = std::ranges::lower_bound( m.files, sym.fileId );
        if( it == m.files.end() || *it != sym.fileId || sym.id >= ev.symbolCount || ev.anyMask.size() < ( std::size_t( sym.id ) + 1 ) * W )
        {
            continue;
        }
        const std::size_t fi = std::size_t( it - m.files.begin() );
        for( std::size_t w = 0; w < W; ++w )
        {
            m.mask[fi * W + w] |= ev.anyMaskOf( sym.id )[w];
        }
    }
    return m;
}

// Everything the per-row features read, computed once per call.
struct RowContext
{
    const IngestResult& ing;
    const LtrInputs& in;
    const RankOrder& ro;
    const FileAgg& fa;
    const Candidates& cand;
    std::vector<std::uint8_t> h1, h5, hl; // hop distances: to the top row, the top five, the lifted rows
    std::vector<std::uint64_t> nameHash; // per listed row
    std::vector<NameCount> nameCount;
    QueryIdf q;
    TaskTokens tt;
    FileMasks fm;
    NodeId t1 = kNoNode;
    std::string_view t1Dir;
    const std::uint32_t* inRows = nullptr; // inEdges row offsets
    std::size_t inRowCount = 0;
    const std::vector<std::uint32_t>& outOff;
};

// One listed row: its symbol, its root-relative path (as written and lowercased), and its row index.
struct RowView
{
    NodeId id;
    std::size_t r;
    const Symbol& s;
    std::string_view relPath;
    std::string path; // lowercased
};

// Writes one row's features left to right; `ASSUME( c == kLtrFeatureCount )` at the end proves the count.
struct FeatureCursor
{
    float* f;
    std::size_t c = 0;
    void put( float v ) noexcept { f[c++] = v; }
    void flag( bool b ) noexcept { f[c++] = b ? 1.0f : 0.0f; }
};

// rank_log … tier, the d_* stage block, d_post
inline void scoreFeatures( const RowContext& x, const RowView& v, FeatureCursor& o )
{
    const RowFeatureRecorder& rec = x.in.rec;
    const double score = x.in.finalRank[v.id];
    const double lex = valueOf( rec.lex, v.id );
    o.put( log1pf( x.ro.pos[v.id] ) );
    o.put( float( score / x.ro.top ) );
    o.put( float( score ) );
    o.put( float( lex / x.q.lexDiv ) );
    o.put( float( lex ) );
    o.put( v.id < rec.tier.size() ? rec.tier[v.id] : 1.0f );
    double prev = lex;
    for( std::size_t st = 0; st < std::size_t( RowStage::Count ); ++st )
    {
        double d = 0.0;
        if( !rec.after[st].empty() )
        {
            d = valueOf( rec.after[st], v.id ) - prev;
            prev = valueOf( rec.after[st], v.id );
        }
        o.put( float( d / x.ro.top ) );
    }
    o.put( float( ( score - prev ) / x.ro.top ) ); // d_post: MULTI-GOLD, CLASS ROWS, ROW-SIGNAL and the passes no stage records
}

// name_hits … q_idf
inline void evidenceFeatures( const RowContext& x, const RowView& v, FeatureCursor& o )
{
    const LexTermEvidence& ev = x.in.evidence;
    const std::size_t W = x.q.W;
    long long nameHits = 0, anyHits = 0, pathHits = 0;
    double nameIdf = 0.0, anyIdf = 0.0, pathIdf = 0.0;
    const bool hasName = W > 0 && v.id < ev.symbolCount && ev.nameMask.size() >= ( std::size_t( v.id ) + 1 ) * W;
    const bool hasAny = W > 0 && v.id < ev.symbolCount && ev.anyMask.size() >= ( std::size_t( v.id ) + 1 ) * W;
    for( std::size_t u = 0; u < x.q.T; ++u )
    {
        const bool inName = hasName && LexTermEvidence::hasBit( ev.nameMask.data() + std::size_t( v.id ) * W, u );
        const bool inAny = hasAny && LexTermEvidence::hasBit( ev.anyMaskOf( v.id ), u );
        const bool inPath = !ev.terms[u].empty() && v.path.contains( ev.terms[u] );
        nameHits += inName ? 1 : 0;
        anyHits += inAny ? 1 : 0;
        pathHits += inPath ? 1 : 0;
        nameIdf += inName ? x.q.idf[u] : 0.0;
        anyIdf += inAny ? x.q.idf[u] : 0.0;
        pathIdf += inPath ? x.q.idf[u] : 0.0;
    }
    o.put( float( nameHits ) );
    o.put( float( nameIdf / x.q.qIdfDiv ) );
    o.put( float( anyHits ) );
    o.put( float( anyIdf / x.q.qIdfDiv ) );
    o.put( float( pathHits ) );
    o.put( float( pathIdf / x.q.qIdfDiv ) );
    o.put( float( x.q.T ) );
    o.put( float( x.q.qIdf ) );
}

// fan_in_log … same_dir_top1
inline void graphFeatures( const RowContext& x, const RowView& v, FeatureCursor& o )
{
    const NodeId id = v.id;
    const std::uint32_t fanIn = x.inRows != nullptr && id < x.inRowCount ? x.inRows[id + 1] - x.inRows[id] : 0u;
    const std::uint32_t fanOut = std::size_t( id ) + 1 < x.outOff.size() ? x.outOff[id + 1] - x.outOff[id] : 0u;
    o.put( log1pf( fanIn ) );
    o.put( log1pf( fanOut ) );
    o.put( float( x.h1[id] ) );
    o.put( float( x.h5[id] ) );
    o.put( float( x.hl[id] ) );
    const Symbol* top = x.t1 == kNoNode ? nullptr : &x.ing.symbols[x.t1];
    const bool sameFile = top != nullptr && top->fileId == v.s.fileId;
    o.flag( sameFile );
    o.flag( sameFile && !v.s.scope.empty() && v.s.scope == top->scope );
    o.flag( top != nullptr && dirOf( v.relPath ) == x.t1Dir );
}

// file_rank_log … file_rank1
inline void fileFeatures( const RowContext& x, const RowView& v, FeatureCursor& o )
{
    const FileAgg& fa = x.fa;
    const std::uint32_t f = v.s.fileId;
    const bool known = f < fa.rank.size();
    const std::uint32_t fr = known ? fa.rank[f] : 0u;
    o.put( fr > 0 ? log1pf( fr ) : log1pf( double( fa.order.size() ) + 1.0 ) );
    o.put( known ? float( fa.best[f] / x.ro.top ) : 0.0f );
    o.put( known ? float( fa.sum[f] / x.ro.top ) : 0.0f );
    o.put( known ? log1pf( fa.npos[f] ) : 0.0f );
    o.put( known ? log1pf( fa.nsyms[f] ) : 0.0f );
    o.put( fa.inFile[v.id] > 0 ? log1pf( fa.inFile[v.id] ) : log1pf( double( known ? fa.npos[f] : 0u ) + 1.0 ) );
    o.flag( fr == 1 );
}

// loc_log … def_count_log
inline void structureFeatures( const RowContext& x, const RowView& v, FeatureCursor& o )
{
    const Symbol& s = v.s;
    o.put( log1pf( s.loc ) );
    o.put( log1pf( s.cx ) );
    o.put( log1pf( s.endByte > s.sigEndByte ? double( s.endByte - s.sigEndByte ) : 0.0 ) );
    o.flag( isFnKind( s.kind ) );
    o.flag( isClassKind( s.kind ) );
    o.flag( !isFnKind( s.kind ) && !isClassKind( s.kind ) );
    o.flag( isTestPath( v.relPath ) );
    o.flag( isDocLang( s.lang ) );
    o.put( float( std::ranges::count( v.relPath, '/' ) ) );
    o.put( float( s.name.size() ) );
    const std::uint64_t h = x.nameHash[v.r];
    const auto nc = std::ranges::lower_bound( x.nameCount, h, {}, &NameCount::first );
    o.put( log1pf( nc != x.nameCount.end() && nc->first == h ? nc->second : 1u ) );
}

// gen_ranked … route_name_exact
inline void generationFeatures( const RowContext& x, const RowView& v, FeatureCursor& o )
{
    const std::uint8_t gen = x.cand.gen[v.id];
    for( const std::uint8_t bit : { kLtrGenRanked, kLtrGenCallee, kLtrGenCaller, kLtrGenFile, kLtrGenScope } )
    {
        o.flag( ( gen & bit ) != 0 );
    }
    o.flag( x.in.routeNameExact );
}

// name_exact_in_task … dir_in_task
inline void mentionFeatures( const RowContext& x, const RowView& v, FeatureCursor& o )
{
    const TaskTokens& tt = x.tt;
    const Symbol& s = v.s;
    const std::size_t slash = v.relPath.find_last_of( '/' );
    const std::string_view base = v.relPath.substr( slash == std::string_view::npos ? 0 : slash + 1 );
    const std::string stem = routeLower( base.substr( 0, base.find( '.' ) ) );
    const std::string_view scopeLast = scopeLastSegment( s.scope );
    o.flag( s.name.size() >= 3 && hasToken( tt.exact, s.name ) );
    o.flag( s.name.size() >= 3 && hasToken( tt.lower, routeLower( s.name ) ) );
    o.flag( s.name.size() >= 3 && hasToken( tt.code, s.name ) );
    o.flag( scopeLast.size() >= 3 && hasToken( tt.exact, scopeLast ) );
    o.flag( stem.size() >= 3 && hasToken( tt.lower, stem ) );
    bool dirHit = false;
    for( std::string_view rest = dirOf( v.relPath ); !rest.empty(); )
    {
        const std::size_t cut = rest.find( '/' );
        const std::string_view seg = rest.substr( 0, cut );
        dirHit = dirHit || ( seg.size() >= 4 && hasToken( tt.lower, routeLower( seg ) ) );
        rest = cut == std::string_view::npos ? std::string_view() : rest.substr( cut + 1 );
    }
    o.flag( dirHit );
}

// file_qcov: the share of the query's idf the row's file covers (its definitions' any field, or its path)
inline void fileCoverageFeature( const RowContext& x, const RowView& v, FeatureCursor& o )
{
    const LexTermEvidence& ev = x.in.evidence;
    const std::size_t W = x.q.W;
    double cov = 0.0;
    if( W > 0 )
    {
        const std::size_t fi = std::size_t( std::ranges::lower_bound( x.fm.files, v.s.fileId ) - x.fm.files.begin() );
        for( std::size_t u = 0; u < x.q.T; ++u )
        {
            const bool inPath = !ev.terms[u].empty() && v.path.contains( ev.terms[u] );
            cov += ( LexTermEvidence::hasBit( x.fm.mask.data() + fi * W, u ) || inPath ) ? x.q.idf[u] : 0.0;
        }
    }
    o.put( float( cov / x.q.qIdfDiv ) );
}
} // namespace ltr_detail

// The wide candidate set and its feature vectors. Deterministic: every order below is (score desc, id asc) or id order.
inline LtrRows ltrFeatureRows( const IngestResult& ing, const Graph& g, const LtrInputs& in )
{
    using namespace ltr_detail;
    LtrRows out;
    const std::size_t S = ing.symbols.size();
    if( S == 0 || in.finalRank.size() != S )
    {
        return out;
    }
    const RankOrder ro = rankOrder( in.finalRank );
    const FileAgg fa = fileAggregates( ing, in.finalRank, ro );
    Candidates cand = generateCandidates( ing, g, in, ro, fa );
    out.ids = std::move( cand.ids );

    const std::vector<NodeId>& seeds = cand.seeds;
    const std::vector<NodeId> top1( seeds.begin(), seeds.begin() + std::ptrdiff_t( std::min<std::size_t>( 1, seeds.size() ) ) );
    const std::vector<NodeId> top5( seeds.begin(), seeds.begin() + std::ptrdiff_t( std::min<std::size_t>( 5, seeds.size() ) ) );
    RowContext x { .ing = ing, .in = in, .ro = ro, .fa = fa, .cand = cand, .h1 = hopsFrom( g, S, top1 ), .h5 = hopsFrom( g, S, top5 ),
                   .hl = hopsFrom( g, S, liftedRows( in.rec ) ), .nameHash = {}, .nameCount = {}, .q = queryIdf( in.evidence, in.rec.lex ),
                   .tt = taskTokens( in.task ), .fm = fileMasks( ing, in.evidence, out.ids, in.evidence.maskWords ),
                   .t1 = seeds.empty() ? kNoNode : seeds[0], .t1Dir = {}, .inRows = g.inEdges.rowOffsets(), .inRowCount = g.inEdges.rows(),
                   .outOff = g.outOff };
    x.nameHash.reserve( out.ids.size() );
    for( const NodeId id : out.ids )
    {
        x.nameHash.push_back( hashutil::fnv1a64( ing.symbols[id].name ) );
    }
    x.nameCount = nameCounts( ing, x.nameHash );
    x.t1Dir = x.t1 == kNoNode ? std::string_view() : dirOf( rootRelPath( ing, ing.symbols[x.t1].fileId ) );

    out.gen.reserve( out.ids.size() );
    out.rank.reserve( out.ids.size() );
    out.feats.assign( out.ids.size() * kLtrFeatureCount, 0.0f );
    for( std::size_t r = 0; r < out.ids.size(); ++r )
    {
        const NodeId id = out.ids[r];
        const Symbol& s = ing.symbols[id];
        out.gen.push_back( cand.gen[id] );
        out.rank.push_back( ro.pos[id] );
        const std::string_view relPath = rootRelPath( ing, s.fileId );
        const RowView v { .id = id, .r = r, .s = s, .relPath = relPath, .path = routeLower( relPath ) };
        FeatureCursor o { .f = out.feats.data() + r * kLtrFeatureCount };
        scoreFeatures( x, v, o );
        evidenceFeatures( x, v, o );
        graphFeatures( x, v, o );
        fileFeatures( x, v, o );
        structureFeatures( x, v, o );
        generationFeatures( x, v, o );
        mentionFeatures( x, v, o );
        fileCoverageFeature( x, v, o );
        ASSUME( o.c == kLtrFeatureCount );
    }
    return out;
}

// ── the dump ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
namespace ltr_detail
{
inline void notice( std::string_view what )
{
    rw::emitTo( stderr, "ripwire: RIPWIRE_LTR_FEATURES: {} (the answer is unchanged)\n", what );
}
inline void field( std::string& out, std::string_view v )
{
    for( const char ch : v )
    {
        out += ( ch == '\t' || ch == '\n' || ch == '\r' ) ? ' ' : ch;
    }
}
} // namespace ltr_detail

// The dump directory, or "" when the variable is unset or unusable (disclosed on stderr). One getenv when unset.
inline std::string ltrFeaturesDir()
{
    const char* const env = std::getenv( "RIPWIRE_LTR_FEATURES" );
    if( env == nullptr )
    {
        return {};
    }
    const std::string_view dir( env );
    std::error_code ec;
    if( !VALIDATE( !dir.empty() && dir.size() <= kLtrMaxPath && dir.ends_with( '/' ) && !dir.contains( '\n' ), "RIPWIRE_LTR_FEATURES is a directory path ending in '/'" )
        || !std::filesystem::is_directory( std::filesystem::path( dir ), ec ) )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "the dump is a side file; the answer never reads it", "RIPWIRE_LTR_FEATURES: not a directory" );
        ltr_detail::notice( "the value is not an existing directory path ending in '/': nothing written" );
        return {};
    }
    return std::string( dir );
}

// Write <dir>/<fnv1a64(task)>.tsv for this call.
inline void writeLtrFeatures( const std::string& dir, std::string_view task, std::string_view cacheFile, const IngestResult& ing, const LtrRows& rows,
                              std::string_view rootArg )
{
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    std::string text = std::format( "# {} columns={} features={}\n", kLtrFeaturesSchema, kLtrIdentityColumns.size() + kLtrFeatureCount, kLtrFeatureCount );
    for( std::size_t k = 0; k < kLtrIdentityColumns.size(); ++k )
    {
        text += k == 0 ? "" : "\t";
        text += kLtrIdentityColumns[k];
    }
    for( const std::string_view n : kLtrFeatureNames )
    {
        text += '\t';
        text += n;
    }
    text += '\n';
    for( std::size_t r = 0; r < rows.ids.size(); ++r )
    {
        const Symbol& s = ing.symbols[rows.ids[r]];
        ltr_detail::field( text, task );
        text += std::format( "\t{}\t", rows.ids[r] );
        ltr_detail::field( text, rootArg.empty() ? std::string_view( ing.files[s.fileId] ) : rw::sarif::rootRelativeUri( ing.files[s.fileId], rootPrefix ) );
        text += '\t';
        ltr_detail::field( text, s.name );
        text += '\t';
        ltr_detail::field( text, canonicalIdForEmit( ing, s, rootArg ) );
        text += std::format( "\t{}\t{}\t{}\t{}", symTag( s.kind ), s.line, rows.rank[r], unsigned( rows.gen[r] ) );
        const float* f = rows.feats.data() + r * kLtrFeatureCount;
        for( std::size_t k = 0; k < kLtrFeatureCount; ++k )
        {
            text += std::format( "\t{}", f[k] ); // shortest round-trip: the trainer reads the exact float the model will see
        }
        text += '\n';
    }
    const std::size_t cut = cacheFile.find_last_of( '/' );
    std::string key( task );
    key += '\0';
    key += cut == std::string_view::npos ? cacheFile : cacheFile.substr( cut + 1 );
    const std::string path = dir + std::format( "{:016x}.tsv", hashutil::fnv1a64( key ) );
    OwnedFile fh( std::fopen( path.c_str(), "wb" ) );
    if( !fh || std::fwrite( text.data(), 1, text.size(), fh.file ) != text.size() )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "the dump is a side file; the answer never reads it", "RIPWIRE_LTR_FEATURES: write failed" );
        ltr_detail::notice( "the dump file could not be written" );
    }
}
} // namespace rw
