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
// THE FILE: `# ripwire.ltr_features/v1 columns=N features=F`, then the N column names, then one row per candidate (tab-separated).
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
inline constexpr std::string_view kLtrFeaturesSchema = "ripwire.ltr_features/v1";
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
inline constexpr std::array<std::string_view, 58> kLtrFeatureNames = {
    "rank_log", "score_rel", "score", "lex_rel", "lex", "tier",
    "d_anchor", "d_mention", "d_file_subject", "d_path_upstream", "d_graph_pull", "d_siblift", "d_pool", "d_expand", "d_cochange",
    "d_doc_mention", "d_file_prior", "d_post",
    "name_hits", "name_idf_frac", "any_hits", "any_idf_frac", "path_hits", "path_idf_frac", "q_terms", "q_idf",
    "fan_in_log", "fan_out_log", "hop_top1", "hop_top5", "hop_lift",
    "same_file_top1", "same_scope_top1", "same_dir_top1",
    "file_rank_log", "file_best_rel", "file_sum_rel", "file_npos_log", "file_nsyms_log", "rank_in_file_log", "file_rank1",
    "loc_log", "cx_log", "body_log", "kind_fn", "kind_class", "kind_data", "is_test", "is_doc", "path_depth", "name_len", "def_count_log",
    "gen_ranked", "gen_callee", "gen_caller", "gen_file", "gen_scope", "route_name_exact" };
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

// What the feature vector reads beyond the index and graph.
struct LtrInputs
{
    const std::vector<float>& finalRank;
    const RowFeatureRecorder& rec; // lex, tier, after[] (captured by the ranking passes)
    const LexTermEvidence& evidence;
    bool routeNameExact = false;
};

namespace ltr_detail
{
inline float log1pf( double v ) noexcept
{
    return float( std::log1p( std::max( 0.0, v ) ) );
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
} // namespace ltr_detail

// The wide candidate set and its feature vectors. Deterministic: every order below is (score desc, id asc) or id order.
inline LtrRows ltrFeatureRows( const IngestResult& ing, const Graph& g, const LtrInputs& in )
{
    using namespace ltr_detail;
    LtrRows out;
    const std::size_t S = ing.symbols.size();
    const std::vector<float>& rank = in.finalRank;
    if( S == 0 || rank.size() != S )
    {
        return out;
    }
    std::vector<NodeId> order( S );
    for( NodeId i = 0; i < S; ++i )
    {
        order[i] = i;
    }
    sortutil::radixSortByScoreDescId( order, rank );
    std::vector<std::uint32_t> pos( S, 0 );
    for( std::size_t k = 0; k < S; ++k )
    {
        pos[order[k]] = std::uint32_t( k + 1 );
    }
    const double top = rank[order[0]] > 0.0f ? double( rank[order[0]] ) : 1.0;

    // per-file aggregates over the positive scores
    const std::size_t F = ing.files.size();
    std::vector<float> fileBest( F, 0.0f ), fileSum( F, 0.0f );
    std::vector<std::uint32_t> fileNpos( F, 0 ), fileNsyms( F, 0 ), inFile( S, 0 );
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId < F )
        {
            ++fileNsyms[s.fileId];
        }
    }
    std::vector<std::uint32_t> fileOrder;
    for( const NodeId id : order )
    {
        const std::uint32_t f = ing.symbols[id].fileId;
        if( rank[id] <= 0.0f || f >= F )
        {
            continue;
        }
        if( fileNpos[f] == 0 )
        {
            fileBest[f] = rank[id];
            fileOrder.push_back( f );
        }
        fileSum[f] += rank[id];
        inFile[id] = ++fileNpos[f];
    }
    std::vector<std::uint32_t> fileRank( F, 0 );
    for( std::size_t k = 0; k < fileOrder.size(); ++k )
    {
        fileRank[fileOrder[k]] = std::uint32_t( k + 1 );
    }

    // the candidate set: the ranked head, then the generated neighbours of the top rows
    std::vector<std::uint8_t> gen( S, 0 );
    for( std::size_t k = 0; k < S && k < kLtrRankedRows && rank[order[k]] > 0.0f; ++k )
    {
        gen[order[k]] |= kLtrGenRanked;
        out.ids.push_back( order[k] );
    }
    std::size_t extras = 0;
    const auto add = [&]( NodeId v, std::uint8_t why )
    {
        if( v >= S )
        {
            return;
        }
        if( gen[v] == 0 )
        {
            if( extras >= kLtrMaxExtraRows )
            {
                return;
            }
            ++extras;
            out.ids.push_back( v );
        }
        gen[v] |= why;
    };
    std::vector<NodeId> seeds;
    for( std::size_t k = 0; k < S && seeds.size() < kLtrSeedRows && rank[order[k]] > 0.0f; ++k )
    {
        seeds.push_back( order[k] );
    }
    for( const NodeId s : seeds )
    {
        demote_detail::forNeighbours( g, s, /*forward=*/true, /*provenOnly=*/false, [&]( NodeId v ) { add( v, kLtrGenCallee ); } );
        demote_detail::forNeighbours( g, s, /*forward=*/false, /*provenOnly=*/false, [&]( NodeId v ) { add( v, kLtrGenCaller ); } );
    }
    {
        // class siblings: same file, same non-empty scope as a seed (and the scope's own definition, named by the scope's last segment)
        std::vector<std::pair<std::uint32_t, std::string_view>> scopes;
        for( const NodeId s : seeds )
        {
            const Symbol& sym = ing.symbols[s];
            if( !sym.scope.empty() )
            {
                scopes.emplace_back( sym.fileId, std::string_view( sym.scope ) );
            }
        }
        std::ranges::sort( scopes );
        scopes.erase( std::unique( scopes.begin(), scopes.end() ), scopes.end() );
        if( !scopes.empty() )
        {
            for( const Symbol& sym : ing.symbols )
            {
                const std::pair<std::uint32_t, std::string_view> key( sym.fileId, std::string_view( sym.scope ) );
                if( !sym.scope.empty() && std::ranges::binary_search( scopes, key ) )
                {
                    add( sym.id, kLtrGenScope );
                }
            }
        }
    }
    {
        // every definition of the top files, in id order
        std::vector<std::uint32_t> topFiles( fileOrder.begin(), fileOrder.begin() + std::ptrdiff_t( std::min( fileOrder.size(), kLtrSeedFiles ) ) );
        std::ranges::sort( topFiles );
        for( const Symbol& sym : ing.symbols )
        {
            if( std::ranges::binary_search( topFiles, sym.fileId ) )
            {
                add( sym.id, kLtrGenFile );
            }
        }
    }

    // graph distances: to the top row, to the top five, to every row a mention / file-subject / text-anchor pass lifted
    const std::vector<NodeId> top1( seeds.begin(), seeds.begin() + std::ptrdiff_t( std::min<std::size_t>( 1, seeds.size() ) ) );
    const std::vector<NodeId> top5( seeds.begin(), seeds.begin() + std::ptrdiff_t( std::min<std::size_t>( 5, seeds.size() ) ) );
    std::vector<NodeId> lifted;
    {
        const RowFeatureRecorder& rec = in.rec;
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
    }
    const std::vector<std::uint8_t> h1 = hopsFrom( g, S, top1 ), h5 = hopsFrom( g, S, top5 ), hl = hopsFrom( g, S, lifted );

    // fan-in / fan-out
    const std::uint32_t* ro = g.inEdges.rowOffsets();
    const auto fanIn = [&]( NodeId id ) -> std::uint32_t { return ro != nullptr && id < g.inEdges.rows() ? ro[id + 1] - ro[id] : 0u; };
    const auto fanOut = [&]( NodeId id ) -> std::uint32_t { return std::size_t( id ) + 1 < g.outOff.size() ? g.outOff[id + 1] - g.outOff[id] : 0u; };

    // definitions sharing each candidate's name: one pass over the corpus against the sorted candidate name hashes
    std::vector<std::uint64_t> nameHash;
    nameHash.reserve( out.ids.size() );
    for( const NodeId id : out.ids )
    {
        nameHash.push_back( hashutil::fnv1a64( ing.symbols[id].name ) );
    }
    std::vector<std::pair<std::uint64_t, std::uint32_t>> nameCount;
    {
        std::vector<std::uint64_t> keys = nameHash;
        sortutil::sortUnique( keys );
        for( const std::uint64_t k : keys )
        {
            nameCount.emplace_back( k, 0u );
        }
        for( const Symbol& sym : ing.symbols )
        {
            const std::uint64_t h = hashutil::fnv1a64( sym.name );
            const auto it = std::ranges::lower_bound( nameCount, h, {}, &std::pair<std::uint64_t, std::uint32_t>::first );
            if( it != nameCount.end() && it->first == h )
            {
                ++it->second;
            }
        }
    }

    // query-term evidence
    const LexTermEvidence& ev = in.evidence;
    const std::size_t W = ev.maskWords;
    const std::size_t T = std::min( ev.terms.size(), W * 64 );
    std::vector<double> idf( T, 0.0 );
    double qIdf = 0.0;
    for( std::size_t u = 0; u < T; ++u )
    {
        idf[u] = u < ev.df.size() ? std::max( 0.0, ev.idf( u ) ) : 0.0;
        qIdf += idf[u];
    }
    const double qIdfDiv = qIdf > 0.0 ? qIdf : 1.0;
    double lexTop = 0.0;
    for( const float v : in.rec.lex )
    {
        lexTop = std::max( lexTop, double( v ) );
    }
    const double lexDiv = lexTop > 0.0 ? lexTop : 1.0;

    const NodeId t1 = seeds.empty() ? kNoNode : seeds[0];
    const std::string_view t1Dir = t1 == kNoNode ? std::string_view() : dirOf( rootRelPath( ing, ing.symbols[t1].fileId ) );
    const auto valueOf = []( const std::vector<float>& v, NodeId id ) { return id < v.size() ? double( v[id] ) : 0.0; };

    out.gen.reserve( out.ids.size() );
    out.rank.reserve( out.ids.size() );
    out.feats.assign( out.ids.size() * kLtrFeatureCount, 0.0f );
    for( std::size_t r = 0; r < out.ids.size(); ++r )
    {
        const NodeId id = out.ids[r];
        const Symbol& s = ing.symbols[id];
        out.gen.push_back( gen[id] );
        out.rank.push_back( pos[id] );
        float* f = out.feats.data() + r * kLtrFeatureCount;
        std::size_t c = 0;
        const double score = rank[id];
        const double lex = valueOf( in.rec.lex, id );
        f[c++] = log1pf( pos[id] );
        f[c++] = float( score / top );
        f[c++] = float( score );
        f[c++] = float( lex / lexDiv );
        f[c++] = float( lex );
        f[c++] = id < in.rec.tier.size() ? in.rec.tier[id] : 1.0f;
        double prev = lex;
        for( std::size_t st = 0; st < std::size_t( RowStage::Count ); ++st )
        {
            double d = 0.0;
            if( !in.rec.after[st].empty() )
            {
                d = valueOf( in.rec.after[st], id ) - prev;
                prev = valueOf( in.rec.after[st], id );
            }
            f[c++] = float( d / top );
        }
        f[c++] = float( ( score - prev ) / top ); // d_post: MULTI-GOLD, CLASS ROWS, ROW-SIGNAL and the passes no stage records

        // evidence
        long long nameHits = 0, anyHits = 0, pathHits = 0;
        double nameIdf = 0.0, anyIdf = 0.0, pathIdf = 0.0;
        const std::string path = routeLower( rootRelPath( ing, s.fileId ) );
        const bool hasName = W > 0 && id < ev.symbolCount && ev.nameMask.size() >= ( std::size_t( id ) + 1 ) * W;
        const bool hasAny = W > 0 && id < ev.symbolCount && ev.anyMask.size() >= ( std::size_t( id ) + 1 ) * W;
        for( std::size_t u = 0; u < T; ++u )
        {
            const bool inName = hasName && LexTermEvidence::hasBit( ev.nameMask.data() + std::size_t( id ) * W, u );
            const bool inAny = hasAny && LexTermEvidence::hasBit( ev.anyMaskOf( id ), u );
            const bool inPath = !ev.terms[u].empty() && path.contains( ev.terms[u] );
            nameHits += inName ? 1 : 0;
            anyHits += inAny ? 1 : 0;
            pathHits += inPath ? 1 : 0;
            nameIdf += inName ? idf[u] : 0.0;
            anyIdf += inAny ? idf[u] : 0.0;
            pathIdf += inPath ? idf[u] : 0.0;
        }
        f[c++] = float( nameHits );
        f[c++] = float( nameIdf / qIdfDiv );
        f[c++] = float( anyHits );
        f[c++] = float( anyIdf / qIdfDiv );
        f[c++] = float( pathHits );
        f[c++] = float( pathIdf / qIdfDiv );
        f[c++] = float( T );
        f[c++] = float( qIdf );

        // graph
        f[c++] = log1pf( fanIn( id ) );
        f[c++] = log1pf( fanOut( id ) );
        f[c++] = float( h1[id] );
        f[c++] = float( h5[id] );
        f[c++] = float( hl[id] );
        const bool sameFile = t1 != kNoNode && ing.symbols[t1].fileId == s.fileId;
        f[c++] = sameFile ? 1.0f : 0.0f;
        f[c++] = sameFile && !s.scope.empty() && s.scope == ing.symbols[t1].scope ? 1.0f : 0.0f;
        f[c++] = t1 != kNoNode && dirOf( rootRelPath( ing, s.fileId ) ) == t1Dir ? 1.0f : 0.0f;

        // file level
        const std::uint32_t fr = s.fileId < F ? fileRank[s.fileId] : 0u;
        f[c++] = fr > 0 ? log1pf( fr ) : log1pf( double( fileOrder.size() ) + 1.0 );
        f[c++] = s.fileId < F ? float( fileBest[s.fileId] / top ) : 0.0f;
        f[c++] = s.fileId < F ? float( fileSum[s.fileId] / top ) : 0.0f;
        f[c++] = s.fileId < F ? log1pf( fileNpos[s.fileId] ) : 0.0f;
        f[c++] = s.fileId < F ? log1pf( fileNsyms[s.fileId] ) : 0.0f;
        f[c++] = inFile[id] > 0 ? log1pf( inFile[id] ) : log1pf( double( s.fileId < F ? fileNpos[s.fileId] : 0u ) + 1.0 );
        f[c++] = fr == 1 ? 1.0f : 0.0f;

        // structure
        f[c++] = log1pf( s.loc );
        f[c++] = log1pf( s.cx );
        f[c++] = log1pf( s.endByte > s.sigEndByte ? double( s.endByte - s.sigEndByte ) : 0.0 );
        f[c++] = isFnKind( s.kind ) ? 1.0f : 0.0f;
        f[c++] = isClassKind( s.kind ) ? 1.0f : 0.0f;
        f[c++] = !isFnKind( s.kind ) && !isClassKind( s.kind ) ? 1.0f : 0.0f;
        f[c++] = isTestPath( rootRelPath( ing, s.fileId ) ) ? 1.0f : 0.0f;
        f[c++] = isDocLang( s.lang ) ? 1.0f : 0.0f;
        f[c++] = float( std::ranges::count( rootRelPath( ing, s.fileId ), '/' ) );
        f[c++] = float( s.name.size() );
        const auto nc = std::ranges::lower_bound( nameCount, nameHash[r], {}, &std::pair<std::uint64_t, std::uint32_t>::first );
        f[c++] = log1pf( nc != nameCount.end() && nc->first == nameHash[r] ? nc->second : 1u );

        // generation, query
        f[c++] = ( gen[id] & kLtrGenRanked ) ? 1.0f : 0.0f;
        f[c++] = ( gen[id] & kLtrGenCallee ) ? 1.0f : 0.0f;
        f[c++] = ( gen[id] & kLtrGenCaller ) ? 1.0f : 0.0f;
        f[c++] = ( gen[id] & kLtrGenFile ) ? 1.0f : 0.0f;
        f[c++] = ( gen[id] & kLtrGenScope ) ? 1.0f : 0.0f;
        f[c++] = in.routeNameExact ? 1.0f : 0.0f;
        ASSUME( c == kLtrFeatureCount );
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
