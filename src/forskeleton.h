#pragma once
// forskeleton.h — ORIENT-SKELETON (card 12-01, owner-approved): the `--for` page 1 of a SUBJECT-LESS WHOLE-REPO ORIENT question
// ("map of codebase: main subsystems, key files, entry points") is the repo's skeleton — one row per directory, its production files
// in fan-in order and the lead files' top symbols — instead of ~15 KB of ranked symbol rows.
//
// WHY. Stage 0 (tmp/orch-1201/orient-skeleton, offline emulation over the L4 orient sessions): on the three subject-less orient
// tasks the ranked page served 89 % of the gold items and 66 % of the gold files in ~15 KB; the directory skeleton (shape E) served
// 97 % and 88 % in ~4.1 KB, and the follow-on calls the agents made to list directories were answered by it. On a TOPIC orient
// question ("add a new built-in widget …") every skeleton lost 20-40 points of items, and on how-it-works questions it lost more:
// hence the three-part trigger below, which never fires on a question that names anything.
//
// TRIGGER (all three): the question names no subject (questionsubject.h binds nothing); it uses breadth wording (fortinyshape.h
// kBreadthWords: map of / overview / architecture / subsystems …); and nothing is left once the orient vocabulary is removed.
//
// THE PAGE (shape E). Production files only: a file with code in it that the shared path classes call source (pathTierOf), that is
// not a tool or vendored copy (isToolOrVendoredPath), and that the map's inventory does not roll up (inventoryRollupDirOf: tests,
// docs, examples, benches, regress, samples). Rows start at the top-level directories; the largest row is split into its
// subdirectories while the rows stay within kSkeletonMaxDirs (a directory with one subdirectory is descended into for free); a
// directory holding more than max(40, 30 %) of the production files is split into its call-graph clusters (Louvain over the
// production file graph, the --communities core) named by their two lead files' stems. Each row lists its files by fan-in (the
// distinct production files calling into it), as many per row as keep the page under kSkeletonPageBytes, and the top symbol of its
// lead files (a stem-named class or function, else --tree's top-ranked symbol).
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>   // std::make_move_iterator — a split row's subdirectory rows move in
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "model.h"
#include "graph.h"             // louvainLocalMoving / contractGraph (the --communities core), rankGraph (--tree's order)
#include "filter.h"            // pathTierOf / isToolOrVendoredPath — the shared source / test / tool path classes
#include "mapinventory.h"      // inventoryRollupDirOf / isInventoryCodeSymbol / collectInventoryEntries — the map's own entry rule
#include "fortinyshape.h"      // tinyshape::detail::kBreadthWords — the breadth wording G13 already reads
#include "questionsubject.h"   // qsubject::bindSubject / readSubject — S1's subject binder
#include "serialize.h"         // escapeXml / appendCdataSafe
#include "infra/namesplit.h"   // namesplit::isIdentChar / afterLast / leadingComponents
#include "mention.h"           // mention_detail::pathStem — a file's stem (cluster names, the stem-named top symbol)
#include "resolve.h"           // includerDir — a path's directory

namespace rw::skeleton
{

inline constexpr std::size_t   kSkeletonPageBytes = 4500;   // the page cap (pass rule: page 1 under 5,000 B), legend and root included
inline constexpr std::uint32_t kSkeletonMaxDirs   = 24;     // the directory split stops at this many rows (stage 0 shape E)
inline constexpr std::size_t   kSkeletonSplitMin  = 12;     // a row smaller than this is never split into subdirectories
inline constexpr std::size_t   kClusterFloorFiles = 40;     // a directory over max(this, kClusterSharePct of production) is clustered
inline constexpr std::size_t   kClusterSharePct   = 30;
inline constexpr std::size_t   kClusterMinFiles   = 3;      // a cluster under this many files joins its directory's ~{rest} row
inline constexpr std::size_t   kEntryCap          = 6;      // program + package entries on the entry: line
inline constexpr std::size_t   kPackageEntryCap   = 4;
inline constexpr std::size_t   kRowSymbols        = 2;      // in= symbols per row
inline constexpr std::uint32_t kNoSplit           = 0xFFFFFFFFu;
// The ranked tail (SKELETON-RANKED-TAIL, owner 12-01: "coarse first, then ranked, in one page"): the symbols the entries and the
// rows' lead files call within kTailHops calls, after the rows, filling the page to kSkeletonTailPageBytes.
inline constexpr std::size_t   kSkeletonTailPageBytes = 7000;
inline constexpr std::uint8_t  kTailHops              = 2;

// ── the trigger ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// The words an orient question is made of besides its topic: request and question words, the whole-repo scope, the orient nouns and
// their qualifiers. A question with any other content word has a topic, and its page is the ranked one. "how", "work", "does" and
// "across" are deliberately absent: a how-it-works question keeps the ranked page (stage 0: every skeleton lost items there).
// Census (the dev question sets, 463 questions): fires on the three subject-less orient rows of the table (textual-01, tmux-01,
// hono-01) and on no other row.
inline constexpr std::string_view kOrientVocabulary[] = {
    "a", "an", "the", "of", "and", "or", "for", "in", "to", "with", "its", "it", "is", "are", "this", "these", "that", "what", "whats",
    "me", "us", "i", "give", "show", "list", "describe", "summarize", "summarise", "provide", "need", "want", "please", "quick", "brief",
    "codebase", "code", "base", "repo", "repository", "project", "source", "tree", "whole", "entire", "overall",
    "map", "orient", "orientation", "overview", "architecture", "structure", "layout", "organization", "organisation",
    "main", "key", "important", "core", "major", "primary", "top", "level", "high", "big", "picture",
    "file", "files", "entry", "entries", "point", "points", "entrypoint", "entrypoints", "subsystem", "subsystems", "module", "modules",
    "component", "components", "package", "packages", "program", "programs", "directory", "directories", "dir", "dirs", "part", "parts",
    "each", "every", "all", "their", "s", "where", "which",   // "the key files of each", "the program's entry points", "where are they"
};

// A kBreadthWords phrase in `lq` (lowered), matched as a whole phrase (G13's \b on both sides).
[[nodiscard]] inline bool namesBreadth( std::string_view lq ) noexcept
{
    for( std::size_t at = 0; at < lq.size(); ++at )
    {
        if( at > 0 && namesplit::isIdentChar( lq[ at - 1 ] ) )
        {
            continue;
        }
        const std::string_view from = lq.substr( at );
        for( const std::string_view w : tinyshape::detail::kBreadthWords )
        {
            if( from.starts_with( w ) && ( from.size() == w.size() || !namesplit::isIdentChar( from[ w.size() ] ) ) )
            {
                return true;
            }
        }
    }
    return false;
}

// Every word of `lq` (lowered; a word is a run of letters and digits) is orient vocabulary: the question has no topic.
[[nodiscard]] inline bool onlyOrientWords( std::string_view lq ) noexcept
{
    const auto alnum = []( char c ) noexcept { return ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ); };
    for( std::size_t at = 0; at < lq.size(); )
    {
        if( !alnum( lq[ at ] ) )
        {
            ++at;
            continue;
        }
        std::size_t end = at;
        while( end < lq.size() && alnum( lq[ end ] ) )
        {
            ++end;
        }
        const std::string_view word = lq.substr( at, end - at );
        if( std::ranges::find( kOrientVocabulary, word ) == std::end( kOrientVocabulary ) )
        {
            return false;
        }
        at = end;
    }
    return true;
}

// The trigger: breadth wording, no topic word, no subject. The two text tests run first, so a question with a topic never pays for
// the subject binder.
[[nodiscard]] inline bool asksWholeRepoOrient( const IngestResult& ing, std::string_view q )
{
    const std::string lq = routeLower( q );
    return namesBreadth( lq ) && onlyOrientWords( lq ) && qsubject::bindSubject( ing, qsubject::readSubject( q ) ).type == qsubject::SubjectType::None;
}

// ── production files and their call graph ───────────────────────────────────────────────────────────────────────────────────────
// The developer-tool trees no shared path class names (isToolOrVendoredPath reads dot directories and vendoring directories): the
// repo's own helper programs and fuzz harnesses, not what it ships. A whole directory component, as hasDirSegment reads one.
inline constexpr std::string_view kSkeletonToolDirs[] = { "tools/", "tool/", "scripts/", "script/", "fuzz/" };

// A production PATH: source by the shared path classes, not a tool or vendored copy, not under a directory the map's inventory rolls up.
[[nodiscard]] inline bool isProductionPath( std::string_view rel ) noexcept
{
    return pathTierOf( rel ) == PathTier::Source && !isToolOrVendoredPath( rel ) && inventoryRollupDirOf( rel ).empty()
        && std::ranges::none_of( kSkeletonToolDirs, [ & ]( std::string_view seg ) { return hasDirSegment( rel, seg ); } );
}

// The production files (a production path holding at least one code symbol), in file-id order, and each file id's index among them.
struct ProductionFiles
{
    std::vector<std::uint32_t> ids;     // local index → file id
    std::vector<std::uint32_t> local;   // file id → local index, kNoSplit when not production
};
[[nodiscard]] inline ProductionFiles productionFiles( const IngestResult& ing )
{
    const std::size_t F = ing.files.size();
    std::vector<char> code( F, 0 );
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId < F && isInventoryCodeSymbol( s ) )
        {
            code[ s.fileId ] = 1;
        }
    }
    ProductionFiles pf;
    pf.local.assign( F, kNoSplit );
    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( code[ f ] && isProductionPath( rootRelPath( ing, f ) ) )
        {
            pf.local[ f ] = std::uint32_t( pf.ids.size() );
            pf.ids.push_back( f );
        }
    }
    return pf;
}

// The production file graph: undirected weights (one per resolved symbol call between two production files) for the clusters, and
// each file's fan-in (the distinct production files calling into it).
struct FileGraph
{
    std::vector<std::vector<WEdge>> adj;
    std::vector<std::uint32_t>      fanIn;
};
[[nodiscard]] inline FileGraph productionFileGraph( const IngestResult& ing, const Graph& g, const ProductionFiles& pf )
{
    const std::size_t S = std::min( ing.symbols.size(), g.outOff.empty() ? 0 : g.outOff.size() - 1 );
    std::vector<std::uint64_t> calls;   // (callee file << 32 | caller file), local indices, one per resolved call
    for( NodeId u = 0; u < S; ++u )
    {
        const std::uint32_t a = pf.local[ ing.symbols[ u ].fileId ];
        for( std::uint32_t k = g.outOff[ u ]; a != kNoSplit && k < g.outOff[ u + 1 ]; ++k )
        {
            const NodeId        v = g.outTargets[ k ];
            const std::uint32_t b = v < ing.symbols.size() ? pf.local[ ing.symbols[ v ].fileId ] : kNoSplit;
            if( b != kNoSplit && b != a )
            {
                calls.push_back( ( std::uint64_t( b ) << 32 ) | a );
            }
        }
    }
    std::sort( calls.begin(), calls.end() );
    FileGraph fg{ std::vector<std::vector<WEdge>>( pf.ids.size() ), std::vector<std::uint32_t>( pf.ids.size(), 0 ) };
    for( std::size_t i = 0; i < calls.size(); )
    {
        std::size_t j = i;
        while( j < calls.size() && calls[ j ] == calls[ i ] )
        {
            ++j;
        }
        const std::uint32_t callee = std::uint32_t( calls[ i ] >> 32 ), caller = std::uint32_t( calls[ i ] & 0xffffffffu );
        ++fg.fanIn[ callee ];
        fg.adj[ callee ].push_back( { caller, double( j - i ) } );
        fg.adj[ caller ].push_back( { callee, double( j - i ) } );
        i = j;
    }
    for( std::vector<WEdge>& row : fg.adj )   // a pair that calls both ways sums into one neighbour (louvainLocalMoving's contract)
    {
        std::sort( row.begin(), row.end(), []( const WEdge& x, const WEdge& y ) { return x.to < y.to; } );
        std::size_t w = 0;
        for( std::size_t r = 0; r < row.size(); ++r )
        {
            if( w > 0 && row[ w - 1 ].to == row[ r ].to ) { row[ w - 1 ].w += row[ r ].w; } else { row[ w++ ] = row[ r ]; }
        }
        row.resize( w );
    }
    return fg;
}

// The weight each group of `comm` holds inside itself after a contraction: its members' own (`self`) plus every edge between two of
// its members, counted from both ends (the adjacency lists each undirected edge at both).
[[nodiscard]] inline std::vector<double> innerWeights( const std::vector<std::vector<WEdge>>& adj, const std::vector<double>& self,
                                                       const Communities& comm )
{
    std::vector<double> inner( comm.count, 0.0 );
    for( std::uint32_t u = 0; u < adj.size(); ++u )
    {
        inner[ comm.comm[ u ] ] += self[ u ];
        for( const WEdge& e : adj[ u ] )
        {
            inner[ comm.comm[ u ] ] += comm.comm[ e.to ] == comm.comm[ u ] ? e.w : 0.0;
        }
    }
    return inner;
}

// Louvain to convergence over the file graph: the --communities local-moving core, contracted and re-run until no level merges
// (the --zoom loop without its top-size stop), each level's super-nodes carrying their internal weight (the classic algorithm's
// self-loops). Returns local file → cluster id.
[[nodiscard]] inline std::vector<std::uint32_t> fileClusters( const std::vector<std::vector<WEdge>>& fileAdj )
{
    std::vector<std::vector<WEdge>> adj = fileAdj;
    std::vector<double>             self( fileAdj.size(), 0.0 );
    std::vector<std::uint32_t>      of( fileAdj.size() );
    for( std::uint32_t f = 0; f < of.size(); ++f )
    {
        of[ f ] = f;
    }
    for( std::uint32_t count = std::uint32_t( adj.size() ); count > 1; )
    {
        const Communities up = louvainLocalMoving( adj, &self );
        if( up.count >= count )
        {
            break;
        }
        for( std::uint32_t& c : of )
        {
            c = up.comm[ c ];
        }
        self  = innerWeights( adj, self, up );
        adj   = contractGraph( adj, up.comm, up.count );
        count = up.count;
    }
    return of;
}

// ── the rows ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
struct SkeletonRow
{
    std::string                key;            // what the row prints before "/": a directory, "d/{N more dirs}", "d ~{a,b}", "."
    std::string                base;           // the directory its file paths print relative to ("" at the root)
    std::vector<std::uint32_t> files;          // local file indices
    std::uint32_t              depth = 1;      // the key's directory depth; kNoSplit once it may not split further
};

struct SkeletonInputs
{
    const IngestResult&                ing;
    const ProductionFiles&             pf;
    const FileGraph&                   fg;
    const std::vector<std::uint32_t>&  cluster;
    const std::vector<float>&          fileRank;   // local file → summed PageRank of its symbols
};

[[nodiscard]] inline std::string_view relOf( const SkeletonInputs& in, std::uint32_t localFile ) noexcept
{
    return rootRelPath( in.ing, in.pf.ids[ localFile ] );
}

// `row`'s files grouped by their directory one level below the row: (sub key, files), largest first, key breaking ties.
using SubDirs = std::vector<std::pair<std::string, std::vector<std::uint32_t>>>;
[[nodiscard]] inline SubDirs subDirsOf( const SkeletonInputs& in, const SkeletonRow& row )
{
    std::vector<std::pair<std::string, std::uint32_t>> keyed;
    for( const std::uint32_t f : row.files )
    {
        const std::string_view sub = namesplit::leadingComponents( includerDir( relOf( in, f ) ), row.depth + 1 );
        keyed.emplace_back( sub.empty() ? std::string( "." ) : std::string( sub ), f );
    }
    std::sort( keyed.begin(), keyed.end() );
    SubDirs subs;
    for( const auto& [ key, f ] : keyed )
    {
        if( subs.empty() || subs.back().first != key ) { subs.emplace_back( key, std::vector<std::uint32_t>{} ); }
        subs.back().second.push_back( f );
    }
    std::stable_sort( subs.begin(), subs.end(), []( const auto& a, const auto& b ) { return a.second.size() > b.second.size(); } );
    return subs;
}

// One split step on `rows[at]`: descend a lone subdirectory, split into subdirectories that fit the row budget (the rest folded as
// "{N more dirs}"), or mark the row final.
inline void splitRow( const SkeletonInputs& in, std::vector<SkeletonRow>& rows, std::size_t at )
{
    SkeletonRow&  row  = rows[ at ];
    const SubDirs subs = subDirsOf( in, row );
    if( subs.size() == 1 )
    {
        const bool deeper = subs[ 0 ].first != row.key;
        row.key   = subs[ 0 ].first;
        row.base  = row.key == "." ? std::string() : row.key;
        row.depth = deeper ? row.depth + 1 : kNoSplit;
        return;
    }
    const std::size_t room = rows.size() > kSkeletonMaxDirs ? 0 : kSkeletonMaxDirs + 1 - rows.size();
    if( room < 2 )
    {
        row.depth = kNoSplit;
        return;
    }
    const std::size_t        keep = subs.size() <= room ? subs.size() : room - 1;
    std::vector<SkeletonRow> made;
    for( std::size_t k = 0; k < keep; ++k )
    {
        made.push_back( { subs[ k ].first, subs[ k ].first == "." ? std::string() : subs[ k ].first, subs[ k ].second, row.depth + 1 } );
    }
    if( keep < subs.size() )
    {
        SkeletonRow folded{ row.key + "/{" + std::to_string( subs.size() - keep ) + " more dirs}", row.base, {}, kNoSplit };
        for( std::size_t k = keep; k < subs.size(); ++k )
        {
            folded.files.insert( folded.files.end(), subs[ k ].second.begin(), subs[ k ].second.end() );
        }
        made.push_back( std::move( folded ) );
    }
    rows.erase( rows.begin() + std::ptrdiff_t( at ) );
    rows.insert( rows.end(), std::make_move_iterator( made.begin() ), std::make_move_iterator( made.end() ) );
}

// The next row to split: the largest that may still split and is big enough to, or rows.size() when none is.
[[nodiscard]] inline std::size_t nextSplittable( const std::vector<SkeletonRow>& rows ) noexcept
{
    std::size_t best = rows.size();
    for( std::size_t i = 0; i < rows.size(); ++i )
    {
        const bool may = rows[ i ].depth != kNoSplit && rows[ i ].files.size() >= kSkeletonSplitMin;
        if( may && ( best == rows.size() || rows[ i ].files.size() > rows[ best ].files.size() ) )
        {
            best = i;
        }
    }
    return best;
}

// The directory rows: top-level directories, then the largest splittable row split (or descended, or marked final) until none is
// left. Terminates: a split adds rows up to kSkeletonMaxDirs, a descent deepens a key down a finite path, a mark is final.
[[nodiscard]] inline std::vector<SkeletonRow> directoryRows( const SkeletonInputs& in )
{
    SkeletonRow all{ ".", "", std::vector<std::uint32_t>( in.pf.ids.size() ), 0 };
    for( std::uint32_t f = 0; f < all.files.size(); ++f )
    {
        all.files[ f ] = f;
    }
    std::vector<SkeletonRow> rows;
    rows.push_back( std::move( all ) );
    splitRow( in, rows, 0 );   // depth 0 → the top-level directories (the root's own files keep the "." row)
    for( std::size_t at = nextSplittable( rows ); at < rows.size(); at = nextSplittable( rows ) )
    {
        splitRow( in, rows, at );
    }
    return rows;
}

// A cluster's name: the stems of its two most-called files (fan-in from anywhere plus fan-in from inside the cluster; path breaks
// ties). `members` holds kClusterMinFiles or more.
[[nodiscard]] inline std::string clusterName( const SkeletonInputs& in, const std::vector<std::uint32_t>& members )
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> called;   // (calls into it, file)
    for( const std::uint32_t f : members )
    {
        std::uint32_t inside = 0;
        for( const WEdge& e : in.fg.adj[ f ] )
        {
            inside += in.cluster[ e.to ] == in.cluster[ f ] ? 1u : 0u;
        }
        called.emplace_back( in.fg.fanIn[ f ] + inside, f );
    }
    std::sort( called.begin(), called.end(), [ & ]( const auto& a, const auto& b )
    { return a.first != b.first ? a.first > b.first : relOf( in, a.second ) < relOf( in, b.second ); } );
    return std::string( mention_detail::pathStem( relOf( in, called[ 0 ].second ) ) ) + "," + std::string( mention_detail::pathStem( relOf( in, called[ 1 ].second ) ) );
}

// `row`'s files grouped by cluster: the groups in cluster-id order, files in local order.
[[nodiscard]] inline std::vector<std::vector<std::uint32_t>> clustersOf( const SkeletonInputs& in, const SkeletonRow& row )
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> byCluster;   // (cluster, file)
    for( const std::uint32_t f : row.files )
    {
        byCluster.emplace_back( in.cluster[ f ], f );
    }
    std::sort( byCluster.begin(), byCluster.end() );
    std::vector<std::vector<std::uint32_t>> groups;
    for( std::size_t i = 0; i < byCluster.size(); ++i )
    {
        if( i == 0 || byCluster[ i ].first != byCluster[ i - 1 ].first ) { groups.emplace_back(); }
        groups.back().push_back( byCluster[ i ].second );
    }
    return groups;
}

// A row too large for one directory row becomes its clusters: "key ~{lead,lead}" per cluster of kClusterMinFiles or more, and
// "key ~{rest}" for the files of the smaller ones.
inline void splitClusters( const SkeletonInputs& in, std::vector<SkeletonRow>& rows )
{
    const std::size_t        big = std::max( kClusterFloorFiles, in.pf.ids.size() * kClusterSharePct / 100 );
    std::vector<SkeletonRow> out;
    for( SkeletonRow& row : rows )
    {
        if( row.files.size() <= big )
        {
            out.push_back( std::move( row ) );
            continue;
        }
        SkeletonRow rest{ row.key + " ~{rest}", row.base, {}, kNoSplit };
        for( std::vector<std::uint32_t>& members : clustersOf( in, row ) )
        {
            if( members.size() < kClusterMinFiles )
            {
                rest.files.insert( rest.files.end(), members.begin(), members.end() );
                continue;
            }
            std::string name = clusterName( in, members );
            out.push_back( { row.key + " ~{" + name + "}", row.base, std::move( members ), kNoSplit } );
        }
        if( !rest.files.empty() )
        {
            out.push_back( std::move( rest ) );
        }
    }
    rows = std::move( out );
}

// ── the symbols and the entries ─────────────────────────────────────────────────────────────────────────────────────────────────
// The letters and digits of `s`, lowered: "hono-base" and "HonoBase" both read "honobase".
[[nodiscard]] inline std::string foldedWord( std::string_view s )
{
    std::string out;
    for( const char c : s )
    {
        if( ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) ) { out += c; }
        else if( c >= 'A' && c <= 'Z' ) { out += char( c - 'A' + 'a' ); }
    }
    return out;
}

// A file's top symbol: the class or function its stem names (an exact fold first, then one whose name holds the stem), else the
// file's top-ranked code symbol — --tree's per-file choice. Ties go to rank, then symbol id. kNoSplit when the file has no code symbol.
[[nodiscard]] inline NodeId topSymbolOf( const std::vector<NodeId>& syms, const IngestResult& ing, const std::vector<float>& rank, std::string_view stem )
{
    const std::string folded = foldedWord( stem );
    NodeId            best   = kNoSplit;
    int               bestTier = -1;
    for( const NodeId id : syms )
    {
        const std::string name = foldedWord( ing.symbols[ id ].name );
        const int         tier = name == folded ? 2 : folded.size() >= 3 && name.find( folded ) != std::string::npos ? 1 : 0;
        if( tier > bestTier || ( tier == bestTier && ( rank[ id ] > rank[ best ] || ( rank[ id ] == rank[ best ] && id < best ) ) ) )
        {
            best     = id;
            bestTier = tier;
        }
    }
    return best;
}

// The program entries (the map inventory's own rule: a caller-less main by each language's convention, a __main__.py) and the package
// entry files at the shallowest depth, at most kEntryCap, as `path:main` / `path`.
inline constexpr std::string_view kPackageEntryNames[] = { "__init__.py", "__main__.py", "index.ts", "index.js", "lib.rs", "main.rs",
                                                           "main.go", "main.c", "main.cc", "main.cpp" };
struct EntryList
{
    std::vector<std::string> text;    // the entry: line's items
    std::vector<NodeId>      seeds;   // the ranked tail's seeds: each program entry, and each package entry file's code symbols
};
[[nodiscard]] inline EntryList entryList( const IngestResult& ing, const Graph& g, const ProductionFiles& pf,
                                          const std::vector<std::vector<NodeId>>& codeSyms )
{
    MapInventory inv;
    collectInventoryEntries( inv, ing, g.outOff, g.outTargets, [ & ]( std::uint32_t f ) { return rootRelPath( ing, f ); } );
    EntryList out;
    for( const NodeId id : inv.entries )
    {
        const Symbol& s   = ing.symbols[ id ];
        const std::string_view rel = rootRelPath( ing, s.fileId );
        if( out.text.size() < kEntryCap && isProductionPath( rel ) )
        {
            out.text.push_back( s.kind == SymKind::ModuleScope ? std::string( rel ) : std::string( rel ) + ":" + s.name );
            out.seeds.push_back( id );
        }
    }
    std::vector<std::uint32_t> pkg;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string_view rel = rootRelPath( ing, f );
        if( std::ranges::find( kPackageEntryNames, namesplit::afterLast( rel, "/" ) ) != std::end( kPackageEntryNames ) && isProductionPath( rel ) )
        {
            pkg.push_back( f );
        }
    }
    const auto depthOf = [ & ]( std::uint32_t f ) { return std::ranges::count( rootRelPath( ing, f ), '/' ); };
    std::sort( pkg.begin(), pkg.end(), [ & ]( std::uint32_t a, std::uint32_t b )
    { return depthOf( a ) != depthOf( b ) ? depthOf( a ) < depthOf( b ) : rootRelPath( ing, a ) < rootRelPath( ing, b ); } );
    for( std::size_t k = 0, added = 0; k < pkg.size() && added < kPackageEntryCap && out.text.size() < kEntryCap; ++k )
    {
        const std::string_view rel = rootRelPath( ing, pkg[ k ] );
        if( std::ranges::none_of( out.text, [ & ]( const std::string& o ) { return o.starts_with( rel ); } ) )
        {
            out.text.emplace_back( rel );
            ++added;
            if( pf.local[ pkg[ k ] ] != kNoSplit )
            {
                const std::vector<NodeId>& syms = codeSyms[ pf.local[ pkg[ k ] ] ];
                out.seeds.insert( out.seeds.end(), syms.begin(), syms.end() );
            }
        }
    }
    return out;
}

// ── the page ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
inline constexpr std::string_view kSkeletonLegend =
    "<!-- skeleton: this whole-repo orient question is answered with the repo as directories, production code only (no tests, docs, "
    "examples, benches, tools or vendored code). entry: program and package entries. Each row: dir/ (N files) its files, most-called "
    "first, path(F) with F = the production files that call into it, +K files not printed; dir ~{a,b}/ = a call-graph cluster of a "
    "large dir named by its two lead files, ~{rest} = its files in small clusters; dir/{N more dirs}/ folds smaller subdirs; in= the "
    "lead files' top symbols, name@file:line. ranked: after the rows, the production symbols the entries and the lead files call "
    "within two calls, the entries' first, each set most-called first, name@path:line, none already named on the page. Root: "
    "repo_files= indexed files, prod_files= production files, dirs= rows, shown= rows printed, ranked_shown= of ranked_total= ranked "
    "symbols printed, est_tokens= this page, next= the ranked symbol rows instead. Deeper: ask for= about a dir, file or symbol of a "
    "row; expand= file:sym for a body. -->";

struct SkeletonModel
{
    std::vector<SkeletonRow>   rows;       // display order: rank mass, key breaking ties
    std::vector<std::string>   entries;
    std::vector<std::string>   rowSyms;    // per row: its " | in= …" text
    std::vector<std::vector<std::uint32_t>> rowLeads;   // per row: the lead files its in= names a symbol of (local indices)
    std::vector<std::string>   named;      // the symbol names the entry: line and the in= lists print (sorted, unique)
    std::vector<std::string>   ranked;     // the ranked tail's candidate rows, "name@path:line", in print order
    std::size_t                repoFiles = 0, prodFiles = 0;
};

struct SkeletonPageAsk
{
    std::string_view task;
    std::string_view root;    // the crawl root as typed (root=)
    std::string_view next;    // the call that serves the ranked rows instead (next=), unescaped
};

// One file of a row as it prints: " path(F)", the path relative to the row's directory, F its fan-in.
[[nodiscard]] inline std::string fileItem( const SkeletonInputs& in, const SkeletonRow& row, std::uint32_t f )
{
    std::string_view rel = relOf( in, f );
    if( !row.base.empty() && rel.starts_with( row.base ) && rel.size() > row.base.size() && rel[ row.base.size() ] == '/' )
    {
        rel.remove_prefix( row.base.size() + 1 );
    }
    return " " + std::string( rel ) + "(" + std::to_string( in.fg.fanIn[ f ] ) + ")";
}

// One row's text with its first `lead` files listed and " +K" for the rest.
[[nodiscard]] inline std::string rowText( const SkeletonInputs& in, const SkeletonRow& row, std::string_view syms, std::size_t lead )
{
    std::string out = row.key + "/ (" + std::to_string( row.files.size() ) + ")";
    for( std::size_t k = 0; k < row.files.size() && k < lead; ++k )
    {
        out += fileItem( in, row, row.files[ k ] );
    }
    if( row.files.size() > lead )
    {
        out += " +" + std::to_string( row.files.size() - lead );
    }
    return out.append( syms ).append( "\n" );
}

[[nodiscard]] inline std::string pageHead( const SkeletonModel& m, const SkeletonPageAsk& ask, std::size_t shown, std::size_t rankedShown )
{
    std::vector<char> buf;   // escapeXml's scratch: each escaped value is appended before the next one reuses it
    std::string       head = "<ctx task=\"";
    head.append( escapeXml( ask.task, buf ) ).append( "\"" );
    if( !ask.root.empty() )
    {
        head.append( " root=\"" ).append( escapeXml( ask.root, buf ) ).append( "\"" );
    }
    head += " shape=\"skeleton\" repo_files=\"" + std::to_string( m.repoFiles ) + "\" prod_files=\"" + std::to_string( m.prodFiles ) + "\" dirs=\""
          + std::to_string( m.rows.size() ) + "\" shown=\"" + std::to_string( shown ) + "\"";
    if( !m.ranked.empty() )
    {
        head += " ranked_shown=\"" + std::to_string( rankedShown ) + "\" ranked_total=\"" + std::to_string( m.ranked.size() ) + "\"";
    }
    head += " est_tokens=\"0\" next=\"";
    head.append( escapeXml( ask.next, buf ) ).append( "\">" );
    head.append( kSkeletonLegend ).append( "<skeleton><![CDATA[\nentry:" );
    for( const std::string& e : m.entries )
    {
        head.append( " " ).append( e );
    }
    return head.append( m.entries.empty() ? " -\n" : "\n" );
}

inline constexpr std::string_view kSkeletonTail = "]]></skeleton></ctx>";
inline constexpr std::string_view kRankedOpen   = "]]></skeleton><ranked><![CDATA[\n";
inline constexpr std::string_view kRankedClose  = "]]></ranked></ctx>";

// How many files each row lists: every row first with none (" +N"; rows past the cap are not shown, and shown= says so), then one
// more file per row, row by row in display order, while the page stays under `room` — so each row gets its share before any row
// gets a second turn, and a small row's unused share goes to the larger ones. Returns the per-row counts (shown rows only).
[[nodiscard]] inline std::vector<std::size_t> fileShares( const SkeletonInputs& in, const SkeletonModel& m, std::size_t room )
{
    std::vector<std::size_t> share;
    std::size_t              used = 0;
    for( std::size_t r = 0; r < m.rows.size(); ++r )
    {
        const std::size_t bare = rowText( in, m.rows[ r ], m.rowSyms[ r ], 0 ).size();
        if( used + bare > room )
        {
            break;
        }
        used += bare;
        share.push_back( 0 );
    }
    for( bool grew = true; grew; )
    {
        grew = false;
        for( std::size_t r = 0; r < share.size(); ++r )
        {
            const SkeletonRow& row = m.rows[ r ];
            if( share[ r ] == row.files.size() )
            {
                continue;
            }
            // the next file's bytes, less the " +K" it shrinks (or drops, on the row's last file)
            const std::size_t add  = fileItem( in, row, row.files[ share[ r ] ] ).size();
            const std::size_t left = row.files.size() - share[ r ] - 1;
            const std::size_t was  = 2 + std::to_string( left + 1 ).size();
            const std::size_t now  = left == 0 ? 0 : 2 + std::to_string( left ).size();
            if( used + add + now > room + was )
            {
                return share;
            }
            used = used + add + now - was;
            ++share[ r ];
            grew = true;
        }
    }
    return share;
}

// The page with its first `rankedShown` ranked rows: every skeleton row that fits under kSkeletonPageBytes, its files listed as
// fileShares allots them, then the ranked block (absent when it prints no row; ranked_shown= / ranked_total= still say so).
[[nodiscard]] inline std::string renderPage( const SkeletonInputs& in, const SkeletonModel& m, const SkeletonPageAsk& ask,
                                             const std::vector<std::size_t>& share, std::size_t rankedShown )
{
    std::string body;
    for( std::size_t r = 0; r < share.size(); ++r )
    {
        body += rowText( in, m.rows[ r ], m.rowSyms[ r ], share[ r ] );
    }
    std::string page = pageHead( m, ask, share.size(), rankedShown );
    appendCdataSafe( body, page );
    if( rankedShown == 0 )
    {
        return page.append( kSkeletonTail );
    }
    std::string ranked;
    for( std::size_t k = 0; k < rankedShown; ++k )
    {
        ranked.append( m.ranked[ k ] ).append( "\n" );
    }
    page.append( kRankedOpen );
    appendCdataSafe( ranked, page );
    return page.append( kRankedClose );
}

// The skeleton rows' file shares under kSkeletonPageBytes, computed before the ranked tail exists (m.ranked empty): the rows keep
// exactly the bytes they had without it, and the ranked block fills the room above them, up to kSkeletonTailPageBytes.
[[nodiscard]] inline std::vector<std::size_t> rowShares( const SkeletonInputs& in, const SkeletonModel& m, const SkeletonPageAsk& ask )
{
    // est_tokens="0" grows to its priced value (a page under kSkeletonTailPageBytes prices under 10000 tokens: 3 more digits)
    constexpr std::size_t kEstTokensGrowth = 3;
    const std::size_t     fixed = pageHead( m, ask, m.rows.size(), 0 ).size() + kSkeletonTail.size() + kEstTokensGrowth;
    const std::size_t     room  = kSkeletonPageBytes - std::min( kSkeletonPageBytes, fixed );
    return fileShares( in, m, room );
}

// How many ranked rows the page prints: the most that keep it within kSkeletonTailPageBytes and that `accept` takes (the spelled
// --page-bytes / --token-budget / --max-tokens ceiling, priced as delivered), largest first; false when not even the rows alone
// are accepted. `accept` may rewrite the page (it prices est_tokens=); the accepted page is returned through `page`.
template<class Accept>
[[nodiscard]] inline bool fitRanked( const SkeletonInputs& in, const SkeletonModel& m, const SkeletonPageAsk& ask,
                                     const std::vector<std::size_t>& share, Accept&& accept, std::string& page )
{
    constexpr std::size_t kEstTokensGrowth = 3;
    std::size_t           k    = 0;
    // the rows-only page, plus the ranked block's own tags and ranked_shown='s digits beyond its "0"
    const std::size_t     base = renderPage( in, m, ask, share, 0 ).size() + kEstTokensGrowth + kRankedOpen.size() + kRankedClose.size()
                           - kSkeletonTail.size() + std::to_string( m.ranked.size() ).size() - 1;
    for( std::size_t used = base; k < m.ranked.size() && used + m.ranked[ k ].size() + 1 <= kSkeletonTailPageBytes; ++k )
    {
        used += m.ranked[ k ].size() + 1;
    }
    page = renderPage( in, m, ask, share, k );
    if( accept( page ) )
    {
        return true;
    }
    std::size_t lo = 0, hi = k;   // accept(hi) failed; find the largest accepted count below it
    while( lo < hi )
    {
        const std::size_t mid = lo + ( hi - lo ) / 2;
        std::string       trial = renderPage( in, m, ask, share, mid );
        if( accept( trial ) ) { lo = mid + 1; page = std::move( trial ); } else { hi = mid; }
    }
    return lo > 0;
}

// The " | in= name@file:line …" text of a row: the top symbols of its lead files, kRowSymbols of them. `leads` gets those files,
// `named` their symbols' names.
[[nodiscard]] inline std::string rowSymbols( const SkeletonInputs& in, const SkeletonRow& row, const std::vector<std::vector<NodeId>>& codeSyms,
                                             const std::vector<float>& rank, std::vector<std::uint32_t>& leads, std::vector<std::string>& named )
{
    std::string out = " | in=";
    std::size_t n   = 0;
    for( std::size_t k = 0; k < row.files.size() && n < kRowSymbols; ++k )
    {
        const std::string_view rel = relOf( in, row.files[ k ] );
        const NodeId           top = topSymbolOf( codeSyms[ row.files[ k ] ], in.ing, rank, mention_detail::pathStem( rel ) );
        if( top != kNoSplit )
        {
            const Symbol& s = in.ing.symbols[ top ];
            out.append( " " ).append( s.name ).append( "@" ).append( namesplit::afterLast( rel, "/" ) ).append( ":" ).append( std::to_string( s.line ) );
            leads.push_back( row.files[ k ] );
            named.push_back( s.name );
            ++n;
        }
    }
    return n == 0 ? out + " -" : out;
}

// ── the ranked tail ─────────────────────────────────────────────────────────────────────────────────────────────────────────────
// The symbols `seeds` call within kTailHops calls (a seed another seed calls counts too), each with its call distance; 0 = not reached.
[[nodiscard]] inline std::vector<std::uint8_t> calleeHops( const Graph& g, std::size_t S, const std::vector<NodeId>& seeds )
{
    std::vector<std::uint8_t> hop( S, 0 );
    std::vector<NodeId>       frontier = seeds, next;
    for( std::uint8_t h = 1; h <= kTailHops && !frontier.empty(); ++h )
    {
        next.clear();
        for( const NodeId u : frontier )
        {
            for( std::uint32_t k = u < S ? g.outOff[ u ] : 0; u < S && k < g.outOff[ u + 1 ]; ++k )
            {
                const NodeId v = g.outTargets[ k ];
                if( v < S && hop[ v ] == 0 )
                {
                    hop[ v ] = h;
                    next.push_back( v );
                }
            }
        }
        frontier.swap( next );
    }
    return hop;
}

// Per symbol: its callers (in-degree over resolved calls, each caller once — outTargets is deduped per source).
[[nodiscard]] inline std::vector<std::uint32_t> callerCounts( const Graph& g, std::size_t S )
{
    std::vector<std::uint32_t> callers( S, 0 );
    for( NodeId u = 0; u < S; ++u )
    {
        for( std::uint32_t k = g.outOff[ u ]; k < g.outOff[ u + 1 ]; ++k )
        {
            if( const NodeId v = g.outTargets[ k ]; v < S ) { ++callers[ v ]; }
        }
    }
    return callers;
}

// The ranked tail's rows: the entries' reach first, then the lead files' reach, each most-called first (callers, then rank, then id),
// production code symbols only, none a name the page already prints, each symbol once.
[[nodiscard]] inline std::vector<std::string> rankedTail( const IngestResult& ing, const Graph& g, const ProductionFiles& pf, const std::vector<float>& rank,
                                                          const std::vector<std::vector<NodeId>>& codeSyms, const std::vector<NodeId>& entrySeeds,
                                                          const std::vector<std::uint32_t>& leadFiles, const std::vector<std::string>& named )
{
    const std::size_t S = std::min( { ing.symbols.size(), rank.size(), g.outOff.empty() ? std::size_t( 0 ) : g.outOff.size() - 1 } );
    const std::vector<std::uint32_t> callers = callerCounts( g, S );
    std::vector<NodeId> leadSeeds;
    for( const std::uint32_t f : leadFiles )
    {
        leadSeeds.insert( leadSeeds.end(), codeSyms[ f ].begin(), codeSyms[ f ].end() );
    }
    std::vector<char>        taken( S, 0 );
    std::vector<std::string> out;
    const std::array<const std::vector<NodeId>*, 2> parts{ &entrySeeds, &leadSeeds };
    for( const std::vector<NodeId>* seeds : parts )
    {
        const std::vector<std::uint8_t> hop = calleeHops( g, S, *seeds );
        std::vector<NodeId>             reach;
        for( NodeId v = 0; v < S; ++v )
        {
            const Symbol& s = ing.symbols[ v ];
            if( hop[ v ] != 0 && !taken[ v ] && s.fileId < pf.local.size() && pf.local[ s.fileId ] != kNoSplit && isInventoryCodeSymbol( s )
                && !std::ranges::binary_search( named, s.name ) )
            {
                reach.push_back( v );
            }
        }
        std::sort( reach.begin(), reach.end(), [ & ]( NodeId a, NodeId b )
        {
            if( callers[ a ] != callers[ b ] ) { return callers[ a ] > callers[ b ]; }
            if( rank[ a ] != rank[ b ] ) { return rank[ a ] > rank[ b ]; }
            return a < b;
        } );
        for( const NodeId v : reach )
        {
            taken[ v ] = 1;
            const Symbol& s = ing.symbols[ v ];
            out.push_back( s.name + "@" + std::string( rootRelPath( ing, s.fileId ) ) + ":" + std::to_string( s.line ) );
        }
    }
    return out;
}

// Each row's files in fan-in order (rank, then path, breaking ties), and the rows in rank-mass order (key breaking ties).
inline void orderRows( const SkeletonInputs& in, std::vector<SkeletonRow>& rows )
{
    for( SkeletonRow& row : rows )
    {
        std::sort( row.files.begin(), row.files.end(), [ & ]( std::uint32_t a, std::uint32_t b )
        {
            if( in.fg.fanIn[ a ] != in.fg.fanIn[ b ] ) { return in.fg.fanIn[ a ] > in.fg.fanIn[ b ]; }
            if( in.fileRank[ a ] != in.fileRank[ b ] ) { return in.fileRank[ a ] > in.fileRank[ b ]; }
            return relOf( in, a ) < relOf( in, b );
        } );
    }
    std::vector<std::pair<double, std::size_t>> mass;
    for( std::size_t r = 0; r < rows.size(); ++r )
    {
        double sum = 0.0;
        for( const std::uint32_t f : rows[ r ].files )
        {
            sum += in.fileRank[ f ];
        }
        mass.emplace_back( sum, r );
    }
    std::sort( mass.begin(), mass.end(), [ & ]( const auto& a, const auto& b ) { return a.first != b.first ? a.first > b.first : rows[ a.second ].key < rows[ b.second ].key; } );
    std::vector<SkeletonRow> ordered;
    for( const auto& [ sum, r ] : mass )
    {
        ordered.push_back( std::move( rows[ r ] ) );
    }
    rows = std::move( ordered );
}

// The skeleton page for `ask` over the index and its call graph, the largest that `accept` takes (see fitRanked); "" when not even
// the rows alone are accepted. Deterministic: every order above has a total tie-break, and Louvain's own is node-id order.
template<class Accept>
[[nodiscard]] inline std::string skeletonPage( const IngestResult& ing, const Graph& g, const SkeletonPageAsk& ask, Accept&& accept )
{
    const ProductionFiles            pf      = productionFiles( ing );
    const FileGraph                  fg      = productionFileGraph( ing, g, pf );
    const std::vector<std::uint32_t> cluster = fileClusters( fg.adj );
    const std::vector<float>         rank    = rankGraph( g ).rank;
    std::vector<float>               fileRank( pf.ids.size(), 0.0f );
    std::vector<std::vector<NodeId>> codeSyms( pf.ids.size() );
    for( NodeId id = 0; id < ing.symbols.size() && id < rank.size(); ++id )
    {
        const std::uint32_t f = pf.local[ ing.symbols[ id ].fileId ];
        if( f != kNoSplit )
        {
            fileRank[ f ] += rank[ id ];
            if( isInventoryCodeSymbol( ing.symbols[ id ] ) ) { codeSyms[ f ].push_back( id ); }
        }
    }
    const SkeletonInputs in{ ing, pf, fg, cluster, fileRank };
    SkeletonModel        m;
    m.rows = directoryRows( in );
    splitClusters( in, m.rows );
    orderRows( in, m.rows );
    for( const SkeletonRow& row : m.rows )
    {
        m.rowLeads.emplace_back();
        m.rowSyms.push_back( rowSymbols( in, row, codeSyms, rank, m.rowLeads.back(), m.named ) );
    }
    EntryList entries = entryList( ing, g, pf, codeSyms );
    m.entries   = std::move( entries.text );
    m.repoFiles = ing.files.size();
    m.prodFiles = pf.ids.size();
    for( const std::string& e : m.entries )   // the entry: line names `path:main` symbols
    {
        if( const std::size_t colon = e.rfind( ':' ); colon != std::string::npos ) { m.named.push_back( e.substr( colon + 1 ) ); }
    }
    std::sort( m.named.begin(), m.named.end() );
    m.named.erase( std::unique( m.named.begin(), m.named.end() ), m.named.end() );
    const std::vector<std::size_t> share = rowShares( in, m, ask );
    std::vector<std::uint32_t>     leadFiles;   // the shown rows' lead files, row by row
    for( std::size_t r = 0; r < share.size(); ++r )
    {
        leadFiles.insert( leadFiles.end(), m.rowLeads[ r ].begin(), m.rowLeads[ r ].end() );
    }
    m.ranked = rankedTail( ing, g, pf, rank, codeSyms, entries.seeds, leadFiles, m.named );
    std::string page;
    return fitRanked( in, m, ask, share, accept, page ) ? page : std::string();
}

}   // namespace rw::skeleton
