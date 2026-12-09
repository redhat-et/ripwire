#pragma once
// htmlmap.h — the --html page's MAP payload: EVERY directory, file and symbol of the repository, packed
// so a page over a 565k-symbol checkout stays a few tens of megabytes and opens without building an
// object per symbol.
//
// WHY A SECOND PAYLOAD. writeHtml's NODES/LINKS/MODULES are the top-k map (200 by default, 5000 at
// most). On a 66k-file repository that is 0.04 % of the symbols, so the page was a sampler: a symbol
// outside the top 200 could not be found, opened or searched. The map payload is the whole repository,
// browsed as a hierarchy — directories, their files, a file's symbols, a symbol's call neighbourhood —
// with every level drawn from the full data and only the drawing capped.
//
// THE ENCODING. Every number is a varint written in a 90-character printable alphabet: 45 TERMINAL
// digits and 45 CONTINUATION digits, most significant first, so a value below 45 is one character and
// one below 2025 is two. The alphabet leaves out `"`, `\` and `<`, so a stream sits in a JS string
// literal unescaped and can never close the <script> element. Strings (names, path segments) sit in
// '\n'-joined tables the page indexes lazily; nothing is split into per-entry objects up front.
//
// Determinism: every table is sorted by a total order before it is written (paths bytewise, symbols by
// (file, line, id), names by (count desc, bytes asc)), so the emitted bytes are a function of the input.
//
// THE BUDGET. Layers are added in priority order — directories, files, file-to-file dependency weights,
// every symbol's name/kind/file:line, then symbol call lists by rank — and the call lists stop at the
// first source that does not fit kHtmlPageBudgetBytes. MAP_INFO states what was left out, so the page
// can say it.

#include "model.h"
#include "graph.h"
#include "sarif.h"            // rootRelativeUri / rootPrefixOf — the page's paths, relative like FILES[]
#include "infra/emit.h"
#include "infra/jsonesc.h"
#include "infra/sortutil.h"  // lowerBound — the house ordered search (searchcallcheck)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>   // std::getenv / std::strtoull — the (G3) budget test hook
#include <string>
#include <string_view>
#include <vector>

namespace rw::htmlmap
{

// The page budget the whole document is held to (owner 12-07: "allow ~30 MB").
inline constexpr std::size_t kHtmlPageBudgetBytes = 30'000'000;

inline constexpr std::uint64_t kDigitHalf = 45;
inline constexpr std::array<char, 90> kDigits = []
{
    std::array<char, 90> d{};
    std::size_t          n = 0;
    for( int c = 0x23; c <= 0x7E; ++c )
    {
        if( c != '<' && c != '\\' )
        {
            d[ n++ ] = char( c );
        }
    }
    return d;
}();

inline void put( std::string& s, std::uint64_t v )
{
    char        buf[ 16 ];
    std::size_t n = 0;
    buf[ n++ ] = kDigits[ v % kDigitHalf ];
    v /= kDigitHalf;
    while( v )
    {
        buf[ n++ ] = kDigits[ kDigitHalf + v % kDigitHalf ];
        v /= kDigitHalf;
    }
    while( n )
    {
        s.push_back( buf[ --n ] );
    }
}

inline std::size_t putLen( std::uint64_t v ) noexcept
{
    std::size_t n = 1;
    for( v /= kDigitHalf; v; v /= kDigitHalf )
    {
        ++n;
    }
    return n;
}

inline std::uint64_t zigzag( std::int64_t v ) noexcept
{
    return v < 0 ? ( std::uint64_t( -v ) << 1 ) - 1 : std::uint64_t( v ) << 1;
}

// One '\n'-joined string-table entry: a raw newline inside a name would split it in two, so it is
// written as a space (names are display text; the source position, not the name, locates the symbol).
inline void putName( std::string& table, std::string_view name, bool first )
{
    if( !first )
    {
        table += "\\n";
    }
    std::string flat( name );
    std::replace( flat.begin(), flat.end(), '\n', ' ' );
    table += jsonesc::escapeHtml( flat );
}

// The repository as a tree: directories (parent before child), files grouped by directory, and the
// symbol order every later layer indexes by (sid).
struct MapIndex
{
    std::vector<std::string_view> dirPath;        // [0] = "" (the root); bytewise sorted, so a parent precedes its children
    std::vector<std::uint32_t>    dirParent;      // [0] unused
    std::vector<std::uint32_t>    fileOrder;      // map file → ing.files index
    std::vector<std::uint32_t>    fileDir;        // map file → directory
    std::vector<std::string_view> fileBase;       // map file → last path segment
    std::vector<std::uint32_t>    mapFileOf;      // ing.files index → map file
    std::vector<NodeId>           bySid;          // sid → symbol id
    std::vector<std::uint32_t>    sidOf;          // symbol id → sid (kNoNode when its fileId is out of range)
    std::vector<std::uint32_t>    fileSymBegin;   // map file → first sid; size files+1
};

inline MapIndex buildMapIndex( const IngestResult& ing, std::string_view rootArg )
{
    MapIndex          mi;
    const std::string prefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const std::size_t F      = ing.files.size();
    std::vector<std::string_view> rel( F );
    for( std::size_t i = 0; i < F; ++i )
    {
        rel[ i ] = rootArg.empty() ? std::string_view( ing.files[ i ] ) : rw::sarif::rootRelativeUri( ing.files[ i ], prefix );
    }

    mi.dirPath.push_back( std::string_view() );
    for( const std::string_view p : rel )
    {
        for( std::size_t at = p.find( '/' ); at != std::string_view::npos; at = p.find( '/', at + 1 ) )
        {
            if( at > 0 )
            {
                mi.dirPath.push_back( p.substr( 0, at ) );
            }
        }
    }
    std::sort( mi.dirPath.begin(), mi.dirPath.end() );
    mi.dirPath.erase( std::unique( mi.dirPath.begin(), mi.dirPath.end() ), mi.dirPath.end() );

    const auto dirIndexOf = [ & ]( std::string_view parentPath )
    {
        return std::uint32_t( rw::sortutil::lowerBound( mi.dirPath.begin(), mi.dirPath.end(), parentPath ) - mi.dirPath.begin() );
    };
    const auto parentOf = []( std::string_view p )
    {
        const std::size_t slash = p.rfind( '/' );
        return ( slash == std::string_view::npos || slash == 0 ) ? std::string_view() : p.substr( 0, slash );
    };
    mi.dirParent.assign( mi.dirPath.size(), 0 );
    for( std::size_t d = 1; d < mi.dirPath.size(); ++d )
    {
        mi.dirParent[ d ] = dirIndexOf( parentOf( mi.dirPath[ d ] ) );
    }

    std::vector<std::uint32_t> dirOfFile( F );
    for( std::size_t i = 0; i < F; ++i )
    {
        dirOfFile[ i ] = dirIndexOf( parentOf( rel[ i ] ) );
    }
    const auto baseOf = []( std::string_view p )
    {
        const std::size_t slash = p.rfind( '/' );
        return slash == std::string_view::npos ? p : p.substr( slash + 1 );
    };
    std::vector<std::string_view> base( F );   // each file's last segment, once (not per comparison)
    mi.fileOrder.resize( F );
    for( std::uint32_t i = 0; i < F; ++i )
    {
        mi.fileOrder[ i ] = i;
        base[ i ]         = baseOf( rel[ i ] );
    }
    std::sort( mi.fileOrder.begin(), mi.fileOrder.end(), [ & ]( std::uint32_t a, std::uint32_t b )
    {
        if( dirOfFile[ a ] != dirOfFile[ b ] )
        {
            return dirOfFile[ a ] < dirOfFile[ b ];
        }
        return base[ a ] != base[ b ] ? base[ a ] < base[ b ] : a < b;
    } );
    mi.mapFileOf.assign( F, 0 );
    mi.fileDir.resize( F );
    mi.fileBase.resize( F );
    for( std::uint32_t m = 0; m < F; ++m )
    {
        mi.mapFileOf[ mi.fileOrder[ m ] ] = m;
        mi.fileDir[ m ]  = dirOfFile[ mi.fileOrder[ m ] ];
        mi.fileBase[ m ] = base[ mi.fileOrder[ m ] ];
    }

    const std::size_t S = ing.symbols.size();
    for( NodeId id = 0; id < S; ++id )
    {
        if( ing.symbols[ id ].fileId < F )
        {
            mi.bySid.push_back( id );
        }
    }
    std::sort( mi.bySid.begin(), mi.bySid.end(), [ & ]( NodeId a, NodeId b )
    {
        const Symbol& sa = ing.symbols[ a ];
        const Symbol& sb = ing.symbols[ b ];
        const std::uint32_t fa = mi.mapFileOf[ sa.fileId ], fb = mi.mapFileOf[ sb.fileId ];
        if( fa != fb )
        {
            return fa < fb;
        }
        return sa.line != sb.line ? sa.line < sb.line : a < b;
    } );
    mi.sidOf.assign( S, kNoNode );
    mi.fileSymBegin.assign( F + 1, 0 );
    for( std::uint32_t sid = 0; sid < mi.bySid.size(); ++sid )
    {
        mi.sidOf[ mi.bySid[ sid ] ] = sid;
        ++mi.fileSymBegin[ mi.mapFileOf[ ing.symbols[ mi.bySid[ sid ] ].fileId ] + 1 ];
    }
    for( std::size_t m = 0; m < F; ++m )
    {
        mi.fileSymBegin[ m + 1 ] += mi.fileSymBegin[ m ];
    }
    return mi;
}

// Per-symbol side inputs the stream carries beside name/kind/line.
struct MapSymbolFacts
{
    const std::vector<std::uint32_t>* rankPos   = nullptr;   // symbol id → position in rank order (0 = top)
    const std::vector<std::uint8_t>*  tested    = nullptr;   // may be null
    const std::vector<std::uint32_t>* fileChurn = nullptr;   // ing.files index → commits, may be null
};

// What the payload holds and what it left out — the page's caption and click card read this.
struct MapSizes
{
    std::size_t dirs = 0, files = 0, names = 0, syms = 0, fedges = 0, edges = 0;
    std::size_t symCount = 0, edgeCount = 0, edgeTotal = 0, edgeSources = 0, fedgeCount = 0;
};

// Coarse rank bucket 0..44 (44 = the top): log-spaced over rank POSITION, so it orders a file's symbols
// and a search's hits by importance in one character.
inline std::uint32_t rankBucket( std::uint32_t pos, std::size_t S ) noexcept
{
    const double top = std::log2( double( S ) + 1.0 );
    const double at  = std::log2( double( pos ) + 1.0 );
    const auto   b   = std::uint32_t( std::floor( 44.0 * at / ( top > 0 ? top : 1.0 ) ) );
    return 44u - std::min( 44u, b );
}

// One source's out-list as sids, ascending, with the per-edge split bit. Targets outside the map
// (fileId out of range) are dropped; a self-call stays (the card names recursion).
inline void sourceTargets( const Graph& g, const MapIndex& mi, NodeId id, std::vector<std::uint64_t>& out )
{
    out.clear();
    for( std::uint32_t e = g.outOff[ id ]; e < g.outOff[ id + 1 ]; ++e )
    {
        const NodeId t = g.outTargets[ e ];
        if( t >= mi.sidOf.size() || mi.sidOf[ t ] == kNoNode )
        {
            continue;
        }
        const std::uint64_t amb = ( e < g.outProv.size() && g.outProv[ e ] == 3u ) ? 1u : 0u;
        out.push_back( ( std::uint64_t( mi.sidOf[ t ] ) << 1 ) | amb );
    }
    std::sort( out.begin(), out.end() );
}

// The cost, in characters, of one source's call list (its gap is costed at 2, an upper bound for any
// sid gap under 2025 — the list is chosen by rank before its neighbours in sid order are known).
inline std::size_t listCost( std::uint32_t sid, const std::vector<std::uint64_t>& tg )
{
    std::size_t   c    = 2 + putLen( tg.size() );
    std::uint64_t prev = 0;
    for( std::size_t i = 0; i < tg.size(); ++i )
    {
        const std::uint64_t t = tg[ i ] >> 1;
        c += putLen( i == 0 ? ( zigzag( std::int64_t( t ) - std::int64_t( sid ) ) << 1 ) : ( ( t - prev ) << 1 ) );
        prev = t;
    }
    return c;
}

inline void appendList( std::string& s, std::uint32_t sid, const std::vector<std::uint64_t>& tg )
{
    put( s, tg.size() );
    std::uint64_t prev = 0;
    for( std::size_t i = 0; i < tg.size(); ++i )
    {
        const std::uint64_t t = tg[ i ] >> 1, amb = tg[ i ] & 1u;
        put( s, ( ( i == 0 ? zigzag( std::int64_t( t ) - std::int64_t( sid ) ) : ( t - prev ) ) << 1 ) | amb );
        prev = t;
    }
}

// Writes `const NAME = "...";` streaming `body` in place (no copy of a multi-megabyte layer).
inline void emitStringConst( std::FILE* out, const char* name, const std::string& body )
{
    rw::emitTo( out, "const {} = \"", name );
    std::fwrite( body.data(), 1, body.size(), out );
    rw::emitRaw( out, "\";\n" );
}

// File-to-file dependency weights over EVERY call edge (never budgeted: the directory and file levels
// are drawn from these, so they are the whole repository or they are a sample). Weight = distinct
// symbol-to-symbol edges between the two files; same-file edges are not a dependency.
struct FileEdgeLayer
{
    std::string stream;
    std::size_t pairs = 0, edgeTotal = 0;   // file pairs written; symbol call edges seen (every one, same-file included)
};

inline FileEdgeLayer buildFileEdges( const Graph& g, const IngestResult& ing, const MapIndex& mi )
{
    FileEdgeLayer              layer;
    std::string&               s = layer.stream;
    std::vector<std::uint32_t> dst;
    std::int64_t               prevSrc = -1;
    const std::size_t          F       = mi.fileOrder.size();
    for( std::uint32_t f = 0; f < F; ++f )
    {
        dst.clear();
        for( std::uint32_t sid = mi.fileSymBegin[ f ]; sid < mi.fileSymBegin[ f + 1 ]; ++sid )
        {
            const NodeId id = mi.bySid[ sid ];
            for( std::uint32_t e = g.outOff[ id ]; e < g.outOff[ id + 1 ]; ++e )
            {
                const NodeId t = g.outTargets[ e ];
                if( t >= mi.sidOf.size() || mi.sidOf[ t ] == kNoNode )
                {
                    continue;
                }
                ++layer.edgeTotal;
                const std::uint32_t tf = mi.mapFileOf[ ing.symbols[ t ].fileId ];
                if( tf != f )
                {
                    dst.push_back( tf );
                }
            }
        }
        if( dst.empty() )
        {
            continue;
        }
        std::sort( dst.begin(), dst.end() );
        std::size_t runs = 1;
        for( std::size_t i = 1; i < dst.size(); ++i )
        {
            runs += dst[ i ] != dst[ i - 1 ] ? 1 : 0;
        }
        put( s, std::uint64_t( std::int64_t( f ) - prevSrc - 1 ) );
        put( s, runs );
        prevSrc = f;
        std::uint32_t prevDst = 0;
        for( std::size_t i = 0; i < dst.size(); )
        {
            std::size_t j = i;
            while( j < dst.size() && dst[ j ] == dst[ i ] )
            {
                ++j;
            }
            put( s, i == 0 ? zigzag( std::int64_t( dst[ i ] ) - std::int64_t( f ) ) : std::uint64_t( dst[ i ] - prevDst ) );
            put( s, j - i - 1 );
            prevDst = dst[ i ];
            ++layer.pairs;
            i = j;
        }
    }
    return layer;
}

// The directory and file tables: names ('\n'-joined) and their packed records.
struct TreeLayers
{
    std::string dirNames, dirPar, fileNames, fileMeta;
};

inline TreeLayers buildTreeLayers( const IngestResult& ing, const MapIndex& mi, const MapSymbolFacts& facts )
{
    TreeLayers t;
    for( std::size_t d = 0; d < mi.dirPath.size(); ++d )
    {
        const std::string_view p     = mi.dirPath[ d ];
        const std::size_t      slash = p.rfind( '/' );
        putName( t.dirNames, d == 0 ? std::string_view() : ( slash == std::string_view::npos ? p : p.substr( slash + 1 ) ), d == 0 );
        if( d > 0 )
        {
            put( t.dirPar, d - mi.dirParent[ d ] );
        }
    }
    // Per file: directory delta, language (its first symbol's), symbol count, hottest cx, tested count, commits.
    std::uint32_t prevDir = 0;
    for( std::size_t m = 0; m < mi.fileOrder.size(); ++m )
    {
        putName( t.fileNames, mi.fileBase[ m ], m == 0 );
        const std::uint32_t orig = mi.fileOrder[ m ];
        const std::uint32_t b = mi.fileSymBegin[ m ], e = mi.fileSymBegin[ m + 1 ];
        std::uint32_t       cxMax = 0, testedN = 0;
        for( std::uint32_t sid = b; sid < e; ++sid )
        {
            const NodeId id = mi.bySid[ sid ];
            cxMax = std::max( cxMax, ing.symbols[ id ].cx );
            testedN += ( facts.tested && id < facts.tested->size() && ( *facts.tested )[ id ] ) ? 1u : 0u;
        }
        const Lang          lang  = b < e ? ing.symbols[ mi.bySid[ b ] ].lang : Lang::Unknown;
        const std::uint32_t churn = ( facts.fileChurn && orig < facts.fileChurn->size() ) ? ( *facts.fileChurn )[ orig ] : 0u;
        put( t.fileMeta, mi.fileDir[ m ] - prevDir );
        put( t.fileMeta, std::uint64_t( lang ) );
        put( t.fileMeta, e - b );
        put( t.fileMeta, cxMax );
        put( t.fileMeta, testedN );
        put( t.fileMeta, churn );
        prevDir = mi.fileDir[ m ];
    }
    return t;
}

// The name table: one entry per distinct symbol name, most frequent first (small indices for the common
// ones), and each symbol's index into it.
struct NameLayer
{
    std::string                names;
    std::vector<std::uint32_t> nameOf;   // symbol id → entry
    std::size_t                count = 0;
};

inline NameLayer buildNameLayer( const IngestResult& ing, const MapIndex& mi )
{
    std::vector<NodeId> byName( mi.bySid );
    std::sort( byName.begin(), byName.end(), [ & ]( NodeId a, NodeId b )
    { return ing.symbols[ a ].name != ing.symbols[ b ].name ? ing.symbols[ a ].name < ing.symbols[ b ].name : a < b; } );
    struct NameRun { std::uint32_t first = 0, count = 0; };
    std::vector<NameRun> runs;
    for( std::uint32_t i = 0; i < byName.size(); ++i )
    {
        if( runs.empty() || ing.symbols[ byName[ i ] ].name != ing.symbols[ byName[ runs.back().first ] ].name )
        {
            runs.push_back( { i, 0 } );
        }
        ++runs.back().count;
    }
    std::stable_sort( runs.begin(), runs.end(), []( const NameRun& a, const NameRun& b ) { return a.count > b.count; } );
    NameLayer layer;
    layer.nameOf.assign( ing.symbols.size(), 0 );
    layer.count = runs.size();
    for( std::uint32_t r = 0; r < runs.size(); ++r )
    {
        putName( layer.names, ing.symbols[ byName[ runs[ r ].first ] ].name, r == 0 );
        for( std::uint32_t k = 0; k < runs[ r ].count; ++k )
        {
            layer.nameOf[ byName[ runs[ r ].first + k ] ] = r;
        }
    }
    return layer;
}

// The symbol stream, sid order: name, kind (+ tested, + "call list left out"), line delta, cx, rank bucket.
inline std::string buildSymStream( const IngestResult& ing, const MapIndex& mi, const MapSymbolFacts& facts,
                                   const std::vector<std::uint32_t>& nameOf, const std::vector<std::uint8_t>& keep )
{
    std::string syms;
    syms.reserve( mi.bySid.size() * 6 );
    for( std::uint32_t m = 0; m < mi.fileOrder.size(); ++m )
    {
        std::uint32_t prevLine = 0;
        for( std::uint32_t sid = mi.fileSymBegin[ m ]; sid < mi.fileSymBegin[ m + 1 ]; ++sid )
        {
            const NodeId        id  = mi.bySid[ sid ];
            const Symbol&       sym = ing.symbols[ id ];
            const std::uint32_t ts  = ( facts.tested && id < facts.tested->size() && ( *facts.tested )[ id ] ) ? 1u : 0u;
            put( syms, nameOf[ id ] );
            put( syms, std::uint64_t( sym.kind ) + kSymKindCount * ( ts + 2u * ( keep[ sid ] ? 0u : 1u ) ) );
            put( syms, sym.line >= prevLine ? sym.line - prevLine : 0u );
            put( syms, sym.cx );
            put( syms, rankBucket( ( *facts.rankPos )[ id ], ing.symbols.size() ) );
            prevLine = std::max( prevLine, sym.line );
        }
    }
    return syms;
}

// Which sources keep their call lists (by sid): rank order, whole lists, and the first list that does not
// fit ends the run — so "kept" is always a rank PREFIX, which is what the caption can say in one clause.
inline std::vector<std::uint8_t> chooseCallLists( const Graph& g, const MapIndex& mi, const MapSymbolFacts& facts, std::size_t edgeBudget )
{
    std::vector<std::uint8_t>  keep( mi.bySid.size(), 1 );
    std::vector<std::uint64_t> tg;
    // Every list fits (the usual case at the default budget): one pass over the call lists, no rank sort.
    std::size_t all = 0;
    for( std::uint32_t sid = 0; sid < mi.bySid.size() && all <= edgeBudget; ++sid )
    {
        sourceTargets( g, mi, mi.bySid[ sid ], tg );
        all += tg.empty() ? 0 : listCost( sid, tg );
    }
    if( all <= edgeBudget )
    {
        return keep;
    }
    std::vector<NodeId>       byRank( mi.bySid );
    std::sort( byRank.begin(), byRank.end(), [ & ]( NodeId a, NodeId b ) { return ( *facts.rankPos )[ a ] < ( *facts.rankPos )[ b ]; } );
    bool                       full = false;
    for( const NodeId id : byRank )
    {
        sourceTargets( g, mi, id, tg );
        if( tg.empty() )
        {
            continue;   // nothing to leave out: a leaf keeps its (empty) list, so its card never says the budget dropped it
        }
        const std::size_t c = listCost( mi.sidOf[ id ], tg );
        full = full || c > edgeBudget;
        if( full )
        {
            keep[ mi.sidOf[ id ] ] = 0;
            continue;
        }
        edgeBudget -= c;
    }
    return keep;
}

// The kept call lists as `const MAP_EDGES`, sid order, through one buffer flushed as it fills (the
// largest layer is never held whole).
struct CallListSizes
{
    std::size_t bytes = 0, edges = 0, sources = 0;
};

inline CallListSizes writeCallLists( std::FILE* out, const Graph& g, const MapIndex& mi, const std::vector<std::uint8_t>& keep )
{
    CallListSizes              sz;
    std::string                buf;
    std::vector<std::uint64_t> tg;
    std::int64_t               prevSrc = -1;
    const auto flush = [ & ]()
    {
        std::fwrite( buf.data(), 1, buf.size(), out );
        sz.bytes += buf.size();
        buf.clear();
    };
    rw::emitRaw( out, "const MAP_EDGES = \"" );
    for( std::uint32_t sid = 0; sid < mi.bySid.size(); ++sid )
    {
        if( !keep[ sid ] )
        {
            continue;
        }
        sourceTargets( g, mi, mi.bySid[ sid ], tg );
        if( tg.empty() )
        {
            continue;
        }
        put( buf, std::uint64_t( std::int64_t( sid ) - prevSrc - 1 ) );
        appendList( buf, sid, tg );
        prevSrc = sid;
        ++sz.sources;
        sz.edges += tg.size();
        if( buf.size() > ( 1u << 16 ) )
        {
            flush();
        }
    }
    flush();
    rw::emitRaw( out, "\";\n" );
    return sz;
}

// The whole map payload. `budget` is what the map layers may spend (the caller has already taken the
// rest of the page out of kHtmlPageBudgetBytes). Layers in priority order: the tree, the file-to-file
// weights and every symbol always; call lists by rank in what is left. The symbol stream is measured with
// every list kept; a dropped list's flag can lengthen its record by one character, so the page can land a
// little over the line, and MAP_INFO reports the bytes it actually wrote.
inline MapSizes writeMapPayload( std::FILE* out, const IngestResult& ing, const Graph& g, const MapIndex& mi, const MapSymbolFacts& facts,
                                 std::size_t budget )
{
    const TreeLayers  tree = buildTreeLayers( ing, mi, facts );
    const NameLayer   nameLayer = buildNameLayer( ing, mi );
    const FileEdgeLayer fe = buildFileEdges( g, ing, mi );
    const std::string&  fedges = fe.stream;
    const std::size_t   edgeTotal = fe.edgeTotal, fedgePairs = fe.pairs;

    // The symbol stream with every list kept is both the size the budget is measured against and, when every
    // list fits (the usual case), the stream itself — it is rebuilt only when a list was left out.
    std::string       syms  = buildSymStream( ing, mi, facts, nameLayer.nameOf, std::vector<std::uint8_t>( mi.bySid.size(), 1 ) );
    const std::size_t fixed = tree.dirNames.size() + tree.dirPar.size() + tree.fileNames.size() + tree.fileMeta.size() + fedges.size()
                            + nameLayer.names.size() + syms.size();
    // Test hook (test/htmlmapcheck.sh (G3)): RIPWIRE_TEST_HTML_MAP_EDGE_BUDGET=N spends N characters on the call lists, so the
    // fixture corpus reaches the budget cut a large repository reaches at kHtmlPageBudgetBytes.
    std::size_t edgeBudget = budget > fixed ? budget - fixed : 0;
    if( const char* knob = std::getenv( "RIPWIRE_TEST_HTML_MAP_EDGE_BUDGET" ); knob != nullptr && *knob != '\0' )
    {
        edgeBudget = std::size_t( std::strtoull( knob, nullptr, 10 ) );
    }
    const std::vector<std::uint8_t> keep = chooseCallLists( g, mi, facts, edgeBudget );
    if( std::find( keep.begin(), keep.end(), std::uint8_t( 0 ) ) != keep.end() )
    {
        syms = buildSymStream( ing, mi, facts, nameLayer.nameOf, keep );
    }

    rw::emitTo( out, "const MAP_DIGITS = \"{}\";\n", std::string_view( kDigits.data(), kDigits.size() ) );
    emitStringConst( out, "MAP_DIRS", tree.dirNames );
    emitStringConst( out, "MAP_DPAR", tree.dirPar );
    emitStringConst( out, "MAP_FILES", tree.fileNames );
    emitStringConst( out, "MAP_FMETA", tree.fileMeta );
    emitStringConst( out, "MAP_NAMES", nameLayer.names );
    emitStringConst( out, "MAP_SYMS", syms );
    emitStringConst( out, "MAP_FEDGES", fedges );
    const CallListSizes lists = writeCallLists( out, g, mi, keep );

    MapSizes sz;
    sz.dirs        = tree.dirNames.size() + tree.dirPar.size();
    sz.files       = tree.fileNames.size() + tree.fileMeta.size();
    sz.names       = nameLayer.names.size();
    sz.syms        = syms.size();
    sz.fedges      = fedges.size();
    sz.edges       = lists.bytes;
    sz.symCount    = mi.bySid.size();
    sz.edgeCount   = lists.edges;
    sz.edgeSources = lists.sources;
    sz.edgeTotal   = edgeTotal;
    sz.fedgeCount  = fedgePairs;
    const std::size_t kept = std::size_t( std::count( keep.begin(), keep.end(), std::uint8_t( 1 ) ) );
    rw::emitTo( out,
                "const MAP_INFO = {{\"dirs\":{},\"files\":{},\"syms\":{},\"symAll\":{},\"names\":{},\"kinds\":{},\"edges\":{},\"edgeTotal\":{},"
                "\"edgeSrc\":{},\"keptSrc\":{},\"fedges\":{},\"budget\":{},\"bytes\":{{\"dirs\":{},\"files\":{},\"names\":{},\"syms\":{},"
                "\"fedges\":{},\"edges\":{}}}}};\n",
                mi.dirPath.size(), mi.fileOrder.size(), mi.bySid.size(), ing.symbols.size(), nameLayer.count, kSymKindCount, sz.edgeCount,
                edgeTotal, sz.edgeSources, kept, fedgePairs, kHtmlPageBudgetBytes, sz.dirs, sz.files, sz.names, sz.syms, sz.fedges, sz.edges );
    return sz;
}


// SECTION M1 of the renderer: the MAP data — decoding the packed payload writeMapPayload emits, and
// searching it. Emitted after section 4 and before the router (section 5), so its tables exist by the
// time boot routes. MEMORY IS THE CONSTRAINT here, not code size: on a 565k-symbol repository nothing
// builds an object per symbol. Load decodes only per-directory and per-file typed arrays plus two
// offset tables into the streams; a file's symbols are decoded when that file (or one of its symbols)
// is opened, a search walks the packed name table, and a caller list is one pass over the call stream.
inline constexpr char kScriptMap[] = R"JS(
  // ---- varint streams: 45 terminal + 45 continuation digits, most significant first (htmlmap.h::put).
  var MAP_HALF = 45, MAP_MAX_DRAW = 300, MAP_CARD_LIST = 100;
  var mapLut = new Int16Array(128);
  for (var ml0 = 0; ml0 < 128; ml0++) { mapLut[ml0] = -1; }
  for (var ml1 = 0; ml1 < MAP_DIGITS.length; ml1++) { mapLut[MAP_DIGITS.charCodeAt(ml1)] = ml1; }
  function MapCursor(str, at) { this.s = str; this.p = at || 0; }
  MapCursor.prototype.next = function() {
    var s = this.s, p = this.p, v = 0, d = mapLut[s.charCodeAt(p++)];
    while (d >= MAP_HALF) { v = v*MAP_HALF + (d - MAP_HALF); d = mapLut[s.charCodeAt(p++)]; }
    this.p = p;
    return v*MAP_HALF + d;
  };
  // skip k varints: every varint ends on exactly one terminal digit, so this counts terminals
  MapCursor.prototype.skip = function(k) {
    var s = this.s, p = this.p, n = s.length;
    while (k > 0 && p < n) { if (mapLut[s.charCodeAt(p++)] < MAP_HALF) { k--; } }   // a short stream ends the skip, never the tab
    this.p = p;
  };
  function unzig(z) { return (z % 2) ? -(z + 1)/2 : z/2; }

  // ---- '\n'-joined string tables, indexed on first use (an Int32Array of entry starts, no split()).
  function MapTable(str) { this.str = str; this.st = null; this.lc = null; }
  MapTable.prototype.starts = function() {
    if (!this.st) {
      var s = this.str, n = 1, i, k = 1;
      for (i = 0; i < s.length; i++) { if (s.charCodeAt(i) === 10) { n++; } }
      var st = new Int32Array(n + 1);
      for (i = 0; i < s.length; i++) { if (s.charCodeAt(i) === 10) { st[k++] = i + 1; } }
      st[n] = s.length + 1;
      this.st = st;
    }
    return this.st;
  };
  MapTable.prototype.count = function() { return this.starts().length - 1; };
  MapTable.prototype.get = function(i) { var st = this.starts(); return this.str.substring(st[i], st[i + 1] - 1); };
  // the entry holding character offset `off`
  MapTable.prototype.at = function(off) {
    var st = this.starts(), lo = 0, hi = st.length - 2;
    while (lo < hi) { var mid = (lo + hi + 1) >> 1; if (st[mid] <= off) { lo = mid; } else { hi = mid - 1; } }
    return lo;
  };
  // entries containing q (lower-case), exact matches first, then prefix, then substring; at most `cap`
  MapTable.prototype.find = function(q, cap) {
    if (this.lc === null) { this.lc = this.str.toLowerCase(); }
    var lc = this.lc, st = this.starts(), exact = [], pre = [], sub = [], total = 0;
    if (lc.length !== this.str.length) {                 // a case mapping changed a length: compare entry by entry
      for (var e = 0; e < st.length - 1; e++) {
        var nm = this.get(e).toLowerCase(), at = nm.indexOf(q);
        if (at < 0) { continue; }
        total++;
        if (exact.length + pre.length + sub.length < cap) { (nm.length === q.length ? exact : at === 0 ? pre : sub).push(e); }
      }
      return { ids: exact.concat(pre, sub), total: total };
    }
    for (var pos = lc.indexOf(q); pos >= 0; ) {
      var ix = this.at(pos), s0 = st[ix], len = st[ix + 1] - 1 - s0;
      if (pos + q.length <= s0 + len) {
        total++;
        if (exact.length + pre.length + sub.length < cap) { (len === q.length ? exact : pos === s0 ? pre : sub).push(ix); }
      }
      pos = lc.indexOf(q, st[ix + 1]);
    }
    return { ids: exact.concat(pre, sub), total: total };
  };

  var mapDirs = new MapTable(MAP_DIRS), mapFiles = new MapTable(MAP_FILES), mapNames = new MapTable(MAP_NAMES);
  var MD = MAP_INFO.dirs, MF = MAP_INFO.files, MS = MAP_INFO.syms, MK = MAP_INFO.kinds;
  var LANG_TAGS = Object.keys(LANG_COLORS), KIND_TAGS = Object.keys(SYM_SHAPES), NLANG = LANG_TAGS.length;

  // ---- directories: parent, subtree totals, children (dirs are sorted, so a parent precedes its children)
  var dirPar = new Int32Array(Math.max(1, MD));
  dirPar[0] = -1;
  (function() { var c = new MapCursor(MAP_DPAR); for (var d = 1; d < MD; d++) { dirPar[d] = d - c.next(); } })();

  // ---- files: directory, language, symbol range, hottest symbol, tested count, churn — and the stream offset
  // of each file's symbols, found by skipping (not decoding) the records before it
  var fileDir = new Int32Array(MF), fileLang = new Uint8Array(MF), fileSym0 = new Int32Array(MF + 1);
  var fileCx = new Int32Array(MF), fileTested = new Int32Array(MF), fileChurn = new Int32Array(MF), fileSymOff = new Int32Array(MF);
  (function() {
    var c = new MapCursor(MAP_FMETA), sc = new MapCursor(MAP_SYMS), dir = 0;
    for (var f = 0; f < MF; f++) {
      dir += c.next(); fileDir[f] = dir; fileLang[f] = c.next();
      var n = c.next();
      fileSym0[f + 1] = fileSym0[f] + n;
      fileCx[f] = c.next(); fileTested[f] = c.next(); fileChurn[f] = c.next();
      fileSymOff[f] = sc.p;
      sc.skip(5*n);
    }
  })();

  var dirSyms = new Float64Array(MD), dirFileN = new Int32Array(MD), dirCx = new Int32Array(MD), dirTested = new Float64Array(MD);
  var dirChurn = new Int32Array(MD), dirLangN = new Int32Array(MD*NLANG), dirKid0 = new Int32Array(MD + 1), dirFile0 = new Int32Array(MD + 1);
  var dirKids = new Int32Array(Math.max(0, MD - 1));
  (function() {
    var d, f;
    for (f = 0; f < MF; f++) {
      d = fileDir[f]; var n = fileSym0[f + 1] - fileSym0[f];
      dirSyms[d] += n; dirFileN[d]++; dirTested[d] += fileTested[f]; dirLangN[d*NLANG + fileLang[f]] += n;
      if (fileCx[f] > dirCx[d]) { dirCx[d] = fileCx[f]; }
      if (fileChurn[f] > dirChurn[d]) { dirChurn[d] = fileChurn[f]; }
      dirFile0[d + 1]++;
    }
    for (d = MD - 1; d > 0; d--) {
      var p = dirPar[d];
      dirSyms[p] += dirSyms[d]; dirFileN[p] += dirFileN[d]; dirTested[p] += dirTested[d];
      if (dirCx[d] > dirCx[p]) { dirCx[p] = dirCx[d]; }
      if (dirChurn[d] > dirChurn[p]) { dirChurn[p] = dirChurn[d]; }
      for (var l = 0; l < NLANG; l++) { dirLangN[p*NLANG + l] += dirLangN[d*NLANG + l]; }
      dirKid0[p + 1]++;
    }
    for (d = 0; d < MD; d++) { dirKid0[d + 1] += dirKid0[d]; dirFile0[d + 1] += dirFile0[d]; }
    var fill = dirKid0.slice(0, MD);
    for (d = 1; d < MD; d++) { dirKids[fill[dirPar[d]]++] = d; }
  })();
  function dirLang(d) {
    var best = 0, bn = -1;
    for (var l = 0; l < NLANG; l++) { if (dirLangN[d*NLANG + l] > bn) { bn = dirLangN[d*NLANG + l]; best = l; } }
    return LANG_TAGS[best] || '?';
  }

  // ---- call lists: the stream offset of each kept source's list (-1: none on the page)
  var edgeOff = new Int32Array(MS);
  edgeOff.fill(-1);
  (function() {
    var c = new MapCursor(MAP_EDGES), src = -1;
    while (c.p < MAP_EDGES.length) { src += c.next() + 1; edgeOff[src] = c.p; c.skip(c.next()); }
  })();

  // ---- file-to-file dependency weights (every call edge in the repository, aggregated)
  var FE = MAP_INFO.fedges, feSrc = new Int32Array(FE), feDst = new Int32Array(FE), feW = new Int32Array(FE);
  (function() {
    var c = new MapCursor(MAP_FEDGES), src = -1, k = 0;
    while (c.p < MAP_FEDGES.length) {
      src += c.next() + 1;
      var runs = c.next(), dst = 0;
      for (var r = 0; r < runs; r++) {
        dst = r === 0 ? src + unzig(c.next()) : dst + c.next();
        feSrc[k] = src; feDst[k] = dst; feW[k] = c.next() + 1; k++;
      }
    }
  })();

  // ---- paths
  var dirPathMemo = [];
  function dirPath(d) {
    if (d <= 0) { return ''; }
    if (dirPathMemo[d] === undefined) { var pp = dirPath(dirPar[d]); dirPathMemo[d] = (pp ? pp + '/' : '') + mapDirs.get(d); }
    return dirPathMemo[d];
  }
  function filePath(f) { var dp = dirPath(fileDir[f]); return (dp ? dp + '/' : '') + mapFiles.get(f); }
  function pathHash(kind, p) { return '#' + kind + '/' + p.split('/').map(encodeURIComponent).join('/'); }
  function dirHash(d) { return pathHash('dir', dirPath(d)); }
  function fileHash(f) { return pathHash('file', filePath(f)); }
  function symHash(sid) { return '#sym/' + sid; }
  // a path back to its directory / file, walked from the root one segment at a time (-1: not in the map)
  function dirByPath(segs) {
    var d = 0;
    for (var i = 0; i < segs.length; i++) {
      if (!segs[i]) { continue; }
      var hit = -1;
      for (var k = dirKid0[d]; k < dirKid0[d + 1]; k++) { if (mapDirs.get(dirKids[k]) === segs[i]) { hit = dirKids[k]; break; } }
      if (hit < 0) { return -1; }
      d = hit;
    }
    return d;
  }
  function fileByPath(segs) {
    var d = dirByPath(segs.slice(0, -1)), base = segs[segs.length - 1];
    if (d < 0) { return -1; }
    for (var f = dirFile0[d]; f < dirFile0[d + 1]; f++) { if (mapFiles.get(f) === base) { return f; } }
    return -1;
  }

  // ---- one file's symbols, decoded when the file is opened (a small cache of the last 64)
  var mapSliceCache = new Map();
  function mapSlice(f) {
    var hit = mapSliceCache.get(f);
    if (hit) { return hit; }
    var n = fileSym0[f + 1] - fileSym0[f], c = new MapCursor(MAP_SYMS, fileSymOff[f]), line = 0;
    var sl = { f: f, sid0: fileSym0[f], n: n, name: new Int32Array(n), kind: new Uint8Array(n), ts: new Uint8Array(n),
               off: new Uint8Array(n), line: new Int32Array(n), cx: new Int32Array(n), rq: new Uint8Array(n) };
    for (var i = 0; i < n; i++) {
      sl.name[i] = c.next();
      var kt = c.next();
      sl.kind[i] = kt % MK; sl.ts[i] = Math.floor(kt/MK) % 2; sl.off[i] = kt >= 2*MK ? 1 : 0;
      line += c.next(); sl.line[i] = line;
      sl.cx[i] = c.next(); sl.rq[i] = c.next();
    }
    if (mapSliceCache.size >= 64) { mapSliceCache.delete(mapSliceCache.keys().next().value); }
    mapSliceCache.set(f, sl);
    return sl;
  }
  function fileOfSid(sid) {
    var lo = 0, hi = MF - 1;
    while (lo < hi) { var mid = (lo + hi + 1) >> 1; if (fileSym0[mid] <= sid) { lo = mid; } else { hi = mid - 1; } }
    while (lo < MF - 1 && fileSym0[lo + 1] <= sid) { lo++; }
    return lo;
  }
  function mapSym(sid) {
    var f = fileOfSid(sid), sl = mapSlice(f), i = sid - sl.sid0;
    return { sid: sid, f: f, name: mapNames.get(sl.name[i]), kind: KIND_TAGS[sl.kind[i]] || '?', ts: sl.ts[i], off: sl.off[i],
             line: sl.line[i], cx: sl.cx[i], rq: sl.rq[i], lang: LANG_TAGS[fileLang[f]] || '?', path: filePath(f) };
  }

  // ---- calls. callees: decode the source's own list. callers: one pass over the whole call stream
  // (no reverse index is kept — it would cost a typed array the size of the stream).
  function mapCallees(sid) {
    var out = [];
    if (edgeOff[sid] < 0) { return out; }
    var c = new MapCursor(MAP_EDGES, edgeOff[sid]), n = c.next(), t = 0;
    for (var i = 0; i < n; i++) {
      var v = c.next(), a = v % 2, q = (v - a)/2;
      t = i === 0 ? sid + unzig(q) : t + q;
      out.push({ s: sid, t: t, a: a });
    }
    return out;
  }
  function mapCallersOf(want) {                        // want(t) -> bool; returns [{s,t,a}]
    var out = [], c = new MapCursor(MAP_EDGES), src = -1, L = MAP_EDGES.length;
    while (c.p < L) {
      src += c.next() + 1;
      var n = c.next(), t = 0;
      for (var i = 0; i < n; i++) {
        var v = c.next(), a = v % 2, q = (v - a)/2;
        t = i === 0 ? src + unzig(q) : t + q;
        if (want(t)) { out.push({ s: src, t: t, a: a }); }
      }
    }
    return out;
  }
  var MAP_EDGES_ALL = MAP_INFO.keptSrc >= MS;

  // ---- search: the packed name table, then name -> symbols through an index built on the first search
  // (one Int32Array of sids grouped by name, and a rank byte per sid to order the hits)
  var nameSym0 = null, nameSyms = null, symRq = null;
  function nameIndex() {
    if (nameSym0) { return; }
    var NN = MAP_INFO.names, c = new MapCursor(MAP_SYMS), s, nm;
    nameSym0 = new Int32Array(NN + 1); nameSyms = new Int32Array(MS); symRq = new Uint8Array(MS);
    var names = new Int32Array(MS);
    for (s = 0; s < MS; s++) { nm = c.next(); names[s] = nm; nameSym0[nm + 1]++; c.skip(3); symRq[s] = c.next(); }
    for (nm = 0; nm < NN; nm++) { nameSym0[nm + 1] += nameSym0[nm]; }
    var fill = nameSym0.slice(0, NN);
    for (s = 0; s < MS; s++) { nameSyms[fill[names[s]]++] = s; }
  }
  function mapFind(q, cap) {
    nameIndex();
    var nm = mapNames.find(q, 4000), syms = [], total = 0;
    for (var i = 0; i < nm.ids.length; i++) {
      var a = nameSym0[nm.ids[i]], b = nameSym0[nm.ids[i] + 1], group = [];
      total += b - a;
      if (syms.length >= cap) { continue; }
      for (var k = a; k < b; k++) { group.push(nameSyms[k]); }
      group.sort(function(x, y) { return symRq[y] - symRq[x] || x - y; });
      for (var g = 0; g < group.length && syms.length < cap; g++) { syms.push(group[g]); }
    }
    return { syms: syms, total: total, more: nm.total > nm.ids.length, files: mapFiles.find(q, 12), dirs: mapDirs.find(q, 6) };
  }
)JS";

// SECTION M2 of the renderer: the MAP VIEWS — a directory, a file, a symbol's call neighbourhood — the
// side card a click opens, the breadcrumb, and the search panel. Each view draws at most MAP_MAX_DRAW
// nodes through the same loadSubset/settle/draw as the top-k views, from records built for that view only.
inline constexpr char kScriptMapViews[] = R"JS(
  var cardEl = document.getElementById('card');
  var mapAt = null;                 // { kind: 'dir'|'file'|'sym', id } — what the current map view is of
  var mapDrawNote = '';             // the view's own drawn-of-total clause, stated in the caption
  function isMapView() { return currentView === 'dir' || currentView === 'file' || currentView === 'sym'; }
  function mapBootHash() { return FOCUS >= 0 ? '#sym/' + FOCUS : '#dir/'; }
  function plural(n, one) { return n + ' ' + one + (n === 1 ? '' : 's'); }
  function linkTo(href, text) { return '<a href="' + escHtml(href) + '">' + escHtml(text) + '</a>'; }

  // a record for loadSubset: gid is a negative local id, so no top-k NODES index is ever confused with it
  function mapRec(i, label, type, lang, rank, cx, ts, churn, href, path) {
    return { gid: -2 - i, label: label, type: type, lang: lang, rank: rank, comm: -1, cx: cx, ts: ts, file: -1,
             churn: churn, href: href, path: path };
  }
  function symRec(i, sm, maxRq) {
    return mapRec(i, sm.name, sm.kind, sm.lang, maxRq > 0 ? sm.rq/maxRq : 0, sm.cx, sm.ts, fileChurn[sm.f], symHash(sm.sid),
                  sm.path + ':' + sm.line);
  }

  // ---- #dir/PATH: the directory's subdirectories and files. A chain of directories holding nothing but
  // one subdirectory is drawn as one node ('a/b/c/'). Edges are every call between two of the drawn
  // entries, summed from the file-to-file weights.
  function renderMapDir(d) {
    currentView = 'dir'; centreGid = -1; mapAt = { kind: 'dir', id: d };
    setChrome(false, true);
    var kids = [], k, f, i;
    for (k = dirKid0[d]; k < dirKid0[d + 1]; k++) {
      var top = dirKids[k], deep = top, label = mapDirs.get(top);
      while (dirFile0[deep + 1] === dirFile0[deep] && dirKid0[deep + 1] - dirKid0[deep] === 1) { deep = dirKids[dirKid0[deep]]; label += '/' + mapDirs.get(deep); }
      kids.push({ dir: true, top: top, id: deep, label: label + '/', w: dirSyms[top], ord: kids.length });
    }
    for (f = dirFile0[d]; f < dirFile0[d + 1]; f++) { kids.push({ dir: false, id: f, label: mapFiles.get(f), w: fileSym0[f + 1] - fileSym0[f], ord: kids.length }); }
    var drawn = kids.slice().sort(function(a, b) { return b.w - a.w || a.ord - b.ord; });
    var left = drawn.slice(MAP_MAX_DRAW);
    drawn = drawn.slice(0, MAP_MAX_DRAW);
    var topLocal = new Map(), fileLocal = new Map(), maxW = 1, recs = [];
    for (i = 0; i < drawn.length; i++) {
      var kd = drawn[i];
      if (kd.w > maxW) { maxW = kd.w; }
      if (kd.dir) { topLocal.set(kd.top, i); } else { fileLocal.set(kd.id, i); }
    }
    for (i = 0; i < drawn.length; i++) {
      var q = drawn[i];
      if (q.dir) {
        recs.push(mapRec(i, q.label, 'dir', dirLang(q.top), q.w/maxW, dirCx[q.top], dirTested[q.top]*2 >= dirSyms[q.top] ? 1 : 0,
                         dirChurn[q.top], dirHash(q.id), dirPath(q.id) + '/'));
      } else {
        var n = fileSym0[q.id + 1] - fileSym0[q.id];
        recs.push(mapRec(i, q.label, 'file', LANG_TAGS[fileLang[q.id]] || '?', q.w/maxW, fileCx[q.id], fileTested[q.id]*2 >= n ? 1 : 0,
                         fileChurn[q.id], fileHash(q.id), filePath(q.id)));
      }
    }
    // which drawn entry a file falls under: >= 0 local index, -2 under d but not drawn, -1 outside d
    var memo = new Int32Array(MD);
    memo.fill(-9);
    function underDir(x) {
      if (memo[x] !== -9) { return memo[x]; }
      var y = x;
      while (y > 0 && dirPar[y] !== d) { y = dirPar[y]; }
      var r = (y > 0 && dirPar[y] === d) ? (topLocal.has(y) ? topLocal.get(y) : -2) : -1;
      memo[x] = r;
      return r;
    }
    function under(ff) { var fd = fileDir[ff]; if (fd === d) { return fileLocal.has(ff) ? fileLocal.get(ff) : -2; } return underDir(fd); }
    var agg = new Map(), inW = 0, outW = 0;
    for (var e = 0; e < FE; e++) {
      var ls = under(feSrc[e]), lt = under(feDst[e]);
      if (ls === -1 && lt === -1) { continue; }
      if (ls === -1) { inW += feW[e]; continue; }
      if (lt === -1) { outW += feW[e]; continue; }
      if (ls < 0 || lt < 0 || ls === lt) { continue; }
      var key = ls*MAP_MAX_DRAW + lt;
      agg.set(key, (agg.get(key) || 0) + feW[e]);
    }
    var edges = [];
    agg.forEach(function(w, key) { edges.push({ s: -2 - Math.floor(key/MAP_MAX_DRAW), t: -2 - key % MAP_MAX_DRAW, w: w }); });
    edges.sort(function(a, b) { return b.s - a.s || b.t - a.t; });
    mapDrawNote = left.length ? drawn.length + ' of ' + kids.length + ' entries drawn (the largest by symbol count; the rest are listed in the card)' : '';
    mapDirCard(d, left, inW, outW);   // first, so the canvas is already its final width while the layout settles
    loadSubset(null, edges, recs);
    renderMapCrumb(d, -1, -1);
    info.textContent = (d ? dirPath(d) : (ROOT_NAME || '.')) + ' · ' + (dirKid0[d + 1] - dirKid0[d] === 1 ? '1 directory' : (dirKid0[d + 1] - dirKid0[d]) + ' directories') +
                       ' · ' + plural(dirFile0[d + 1] - dirFile0[d], 'file') + ' here · ' + dirSyms[d] + ' symbols below · click a node to open it';
    renderProv();
  }

  // ---- #file/PATH: the file's symbols (at most MAP_MAX_DRAW, by rank), the calls among them, and the
  // dozen files it calls into or is called from most, each drawn as one node.
  function renderMapFile(f) {
    currentView = 'file'; centreGid = -1; mapAt = { kind: 'file', id: f };
    setChrome(false, true);
    var sl = mapSlice(f), idx = [], i;
    for (i = 0; i < sl.n; i++) { idx.push(i); }
    idx.sort(function(a, b) { return sl.rq[b] - sl.rq[a] || sl.line[a] - sl.line[b]; });
    idx = idx.slice(0, MAP_MAX_DRAW);
    var local = new Map(), recs = [], edges = [], nb = new Map();
    for (i = 0; i < idx.length; i++) { local.set(sl.sid0 + idx[i], i); recs.push(symRec(i, mapSym(sl.sid0 + idx[i]), 44)); }
    function nbAdd(of, li, out) {
      var e = nb.get(of);
      if (!e) { e = { w: 0, out: new Map(), inn: new Map() }; nb.set(of, e); }
      e.w++;
      var m = out ? e.out : e.inn;
      m.set(li, (m.get(li) || 0) + 1);
    }
    for (i = 0; i < idx.length; i++) {
      var sid = sl.sid0 + idx[i], cs = mapCallees(sid);
      for (var j = 0; j < cs.length; j++) {
        var t = cs[j].t;
        if (local.has(t)) { edges.push({ s: -2 - i, t: -2 - local.get(t), a: cs[j].a }); }
        else if (t < sl.sid0 || t >= sl.sid0 + sl.n) { nbAdd(fileOfSid(t), i, true); }
      }
    }
    var lo = sl.sid0, hi = sl.sid0 + sl.n;
    var callers = mapCallersOf(function(t) { return t >= lo && t < hi; });
    for (i = 0; i < callers.length; i++) {
      if ((callers[i].s < lo || callers[i].s >= hi) && local.has(callers[i].t)) { nbAdd(fileOfSid(callers[i].s), local.get(callers[i].t), false); }
    }
    var nbs = Array.from(nb.keys()).sort(function(a, b) { return nb.get(b).w - nb.get(a).w || a - b; }).slice(0, 12);
    for (i = 0; i < nbs.length; i++) {
      var li = recs.length, nf = nbs[i], nfn = fileSym0[nf + 1] - fileSym0[nf];
      recs.push(mapRec(li, mapFiles.get(nf), 'file', LANG_TAGS[fileLang[nf]] || '?', 0, fileCx[nf], fileTested[nf]*2 >= nfn ? 1 : 0,
                       fileChurn[nf], fileHash(nf), filePath(nf)));
      nb.get(nf).out.forEach(function(w, si) { edges.push({ s: -2 - si, t: -2 - li, w: w }); });
      nb.get(nf).inn.forEach(function(w, si) { edges.push({ s: -2 - li, t: -2 - si, w: w }); });
    }
    mapDrawNote = (idx.length < sl.n ? idx.length + ' of ' + sl.n + ' symbols drawn (by rank)' : '') +
                  (nb.size > nbs.length ? (idx.length < sl.n ? '; ' : '') + nbs.length + ' of ' + nb.size + ' neighbouring files drawn' : '');
    mapFileCard(f);
    loadSubset(null, edges, recs);
    renderMapCrumb(fileDir[f], f, -1);
    info.textContent = filePath(f) + ' · ' + plural(sl.n, 'symbol') + ' · click a symbol to open its calls';
    renderProv();
  }

  // ---- #sym/ID: the symbol's call neighbourhood to the depth slider's radius — callees from its own
  // list, callers from one pass over the call stream per ring — at most MAP_MAX_DRAW nodes, nearest first.
  var mapSymCallers = null;         // the centre's caller edges, kept for its card
  var symDepth = 1;                 // a symbol opens on its direct callers and callees; the depth slider widens it
  function renderMapSym(sid) {
    currentView = 'sym'; mapAt = { kind: 'sym', id: sid };
    setChrome(false, true);
    depthSlider.value = String(symDepth); depthVal.textContent = String(symDepth);
    var chosen = [sid], seen = new Set([sid]), frontier = [sid], reached = 0;
    for (var depth = 0; depth < symDepth && frontier.length; depth++) {
      var next = [], i, j, add = function(v) { if (!seen.has(v)) { seen.add(v); reached++; if (chosen.length < MAP_MAX_DRAW) { chosen.push(v); next.push(v); } } };
      for (i = 0; i < frontier.length; i++) { var cs = mapCallees(frontier[i]); for (j = 0; j < cs.length; j++) { add(cs[j].t); } }
      var fs = new Set(frontier), cl = mapCallersOf(function(t) { return fs.has(t); });
      if (depth === 0) { mapSymCallers = cl; }
      for (i = 0; i < cl.length; i++) { add(cl[i].s); }
      frontier = next;
    }
    var local = new Map(), recs = [], edges = [], maxRq = 1, sms = [];
    for (var a = 0; a < chosen.length; a++) { sms.push(mapSym(chosen[a])); if (sms[a].rq > maxRq) { maxRq = sms[a].rq; } local.set(chosen[a], a); }
    for (var b = 0; b < chosen.length; b++) {
      recs.push(symRec(b, sms[b], maxRq));
      var out = mapCallees(chosen[b]);
      for (var c = 0; c < out.length; c++) { if (local.has(out[c].t)) { edges.push({ s: -2 - b, t: -2 - local.get(out[c].t), a: out[c].a }); } }
    }
    centreGid = -2;
    mapDrawNote = reached + 1 > chosen.length ? chosen.length + ' of ' + (reached + 1) + ' symbols within depth ' + symDepth + ' drawn (nearest first)' : '';
    mapSymCard(sid, mapSymCallers);
    loadSubset(null, edges, recs);
    renderMapCrumb(fileDir[sms[0].f], sms[0].f, sid);
    info.textContent = sms[0].name + ' · ' + sms[0].kind + ' · ' + sms[0].path + ':' + sms[0].line + ' · depth=' + symDepth + ' · ' + plural(chosen.length, 'node') + ' in view';
    renderProv();
  }

  // ---- the breadcrumb: back / forward through the browser's own history (every map step is a hash), then
  // the path from the root to what is open, each segment a link
  function renderMapCrumb(d, f, sid) {
    var chain = [];
    for (var x = d; x > 0; x = dirPar[x]) { chain.unshift(x); }
    var html = '<a href="#" data-act="mback">← back</a><a href="#" data-act="mfwd">→ forward</a><span class="sep">|</span>' +
               linkTo('#dir/', ROOT_NAME || '.');
    for (var i = 0; i < chain.length; i++) { html += '<span class="sep">/</span>' + linkTo(dirHash(chain[i]), mapDirs.get(chain[i])); }
    if (f >= 0) { html += '<span class="sep">/</span>' + linkTo(fileHash(f), mapFiles.get(f)); }
    if (sid >= 0) { html += '<span class="sep">/</span><b>' + escHtml(mapSym(sid).name) + '</b>'; }
    crumbEl.innerHTML = html;
    crumbEl.style.display = 'block';
    crumbEl.querySelector('[data-act="mback"]').addEventListener('click', function(e) { e.preventDefault(); history.back(); });
    crumbEl.querySelector('[data-act="mfwd"]').addEventListener('click', function(e) { e.preventDefault(); history.forward(); });
  }

  // ---- the CARD: what a click opened, with its neighbours as links
  function showCard(html) {
    cardEl.innerHTML = '<a href="#" class="x" data-act="close">×</a>' + html;
    cardEl.style.display = 'block';
    relayoutCard();
    cardEl.querySelector('[data-act="close"]').addEventListener('click', function(e) { e.preventDefault(); cardEl.style.display = 'none'; relayoutCard(); });
  }
  function symLine(sid, a) {
    var sm = mapSym(sid), at = sm.path + ':' + sm.line;
    return '<li>' + linkTo(symHash(sid), sm.name) + (a ? ' <span class="k">(split)</span>' : '') + ' <span class="k">' + escHtml(at) + '</span></li>';
  }
  function symList(title, rows, pick) {
    var html = '<div class="sec">' + title + ' (' + rows.length + ')</div><ul>';
    for (var i = 0; i < rows.length && i < MAP_CARD_LIST; i++) { html += symLine(pick(rows[i]), rows[i].a); }
    if (rows.length > MAP_CARD_LIST) { html += '<li class="k">+' + (rows.length - MAP_CARD_LIST) + ' more — the neighbourhood view draws them</li>'; }
    return html + '</ul>';
  }
  function mapSymCard(sid, callers) {
    var sm = mapSym(sid);
    if (!callers) { callers = mapCallersOf(function(t) { return t === sid; }); }
    var html = '<h3>' + escHtml(sm.name) + '</h3><div class="k">' + escHtml(sm.kind) + ' · ' + escHtml(sm.lang) + ' · cx ' + sm.cx + ' · ' +
               (sm.ts ? 'tested' : 'no test reaches it') + '</div><div>' + linkTo(fileHash(sm.f), sm.path + ':' + sm.line) + '</div>';
    html += '<div>' + linkTo(symHash(sid), 'open its call neighbourhood') + '</div>';
    html += symList('callers', callers, function(r) { return r.s; });
    if (!MAP_EDGES_ALL) {
      html += '<div class="k">Callers are read from the call lists on this page; ' + (MS - MAP_INFO.keptSrc) +
              ' lower-ranked symbols\' call lists were left out by the page budget, so a caller among them is not shown.</div>';
    }
    if (sm.off) {
      html += '<div class="sec">callees</div><div class="k">This symbol\'s call list was left out by the page budget (lists are kept by rank); ' +
              'run ripwire --callees=' + escHtml(sm.name) + ' for it.</div>';
    } else {
      html += symList('callees', mapCallees(sid), function(r) { return r.t; });
    }
    showCard(html);
  }
  function fileLink(f, w) { return '<li>' + linkTo(fileHash(f), filePath(f)) + (w ? ' <span class="k">' + plural(w, 'call') + '</span>' : '') + '</li>'; }
  function mapFileCard(f) {
    var n = fileSym0[f + 1] - fileSym0[f], outs = [], ins = [], e;
    for (e = 0; e < FE; e++) { if (feSrc[e] === f) { outs.push(e); } else if (feDst[e] === f) { ins.push(e); } }
    var byW = function(a, b) { return feW[b] - feW[a] || a - b; };
    outs.sort(byW); ins.sort(byW);
    var html = '<h3>' + escHtml(mapFiles.get(f)) + '</h3><div class="k">' + escHtml(filePath(f)) + '</div><div class="k">' +
               escHtml(LANG_TAGS[fileLang[f]] || '?') + ' · ' + plural(n, 'symbol') + ' · max cx ' + fileCx[f] + ' · ' + fileTested[f] + ' of ' + n +
               ' tested' + (CHURN_OK ? ' · ' + plural(fileChurn[f], 'commit') + ' (' + (CHURN_WINDOW || 'window not recorded') + ')' : '') + '</div>';
    html += '<div class="sec">calls into (' + outs.length + ' files)</div><ul>';
    for (e = 0; e < outs.length && e < 12; e++) { html += fileLink(feDst[outs[e]], feW[outs[e]]); }
    html += '</ul><div class="sec">called from (' + ins.length + ' files)</div><ul>';
    for (e = 0; e < ins.length && e < 12; e++) { html += fileLink(feSrc[ins[e]], feW[ins[e]]); }
    html += '</ul><div class="sec">symbols (' + n + ')</div><ul>';
    var sl = mapSlice(f);
    for (var i = 0; i < sl.n && i < MAP_MAX_DRAW; i++) {
      html += '<li>' + linkTo(symHash(sl.sid0 + i), mapNames.get(sl.name[i])) + ' <span class="k">' + escHtml(KIND_TAGS[sl.kind[i]] || '?') + ' :' + sl.line[i] + '</span></li>';
    }
    if (sl.n > MAP_MAX_DRAW) { html += '<li class="k">+' + (sl.n - MAP_MAX_DRAW) + ' more — search finds every one</li>'; }
    showCard(html + '</ul>');
  }
  function mapDirCard(d, left, inW, outW) {
    var html = '<h3>' + escHtml(d ? mapDirs.get(d) + '/' : (ROOT_NAME || '.')) + '</h3>' + (d ? '<div class="k">' + escHtml(dirPath(d)) + '/</div>' : '') +
               '<div class="k">' + dirFileN[d] + ' files · ' + dirSyms[d] + ' symbols below · mostly ' + escHtml(dirLang(d)) + '</div>';
    if (d) { html += '<div class="k">' + plural(inW, 'call') + ' in from outside · ' + plural(outW, 'call') + ' out</div>'; }
    if (left.length) {
      html += '<div class="sec">not drawn (' + left.length + ')</div><ul>';
      for (var i = 0; i < left.length; i++) {
        html += '<li>' + linkTo(left[i].dir ? dirHash(left[i].id) : fileHash(left[i].id), left[i].label) + ' <span class="k">' + plural(left[i].w, 'symbol') + '</span></li>';
      }
      html += '</ul>';
    }
    showCard(html);
  }

  // ---- search over the WHOLE map: the packed name table, then files and directories by name
  var mapSearchTimer = 0;
  function mapSearchSoon(q) { clearTimeout(mapSearchTimer); mapSearchTimer = setTimeout(function() { mapSearchPanel(q); }, 150); }
  function mapSearchPanel(q) {
    var el = document.getElementById('hits');
    if (!q) { el.style.display = 'none'; el.innerHTML = ''; return; }
    var r = mapFind(q, 40), html = '<span class="n">' + r.total + (r.more ? '+' : '') + ' symbol' + (r.total === 1 ? '' : 's') + ' match "' + escHtml(q) + '"' +
            (r.total > r.syms.length ? ' (first ' + r.syms.length + ')' : '') + '</span>';
    for (var i = 0; i < r.syms.length; i++) {
      var sm = mapSym(r.syms[i]);
      html += linkTo(symHash(sm.sid), sm.name) + '<span class="n">' + escHtml(sm.kind + ' · ' + sm.path + ':' + sm.line) + '</span>';
    }
    if (r.files.ids.length) { html += '<br><span class="n">files (' + r.files.total + '):</span>'; for (var f = 0; f < r.files.ids.length; f++) { html += linkTo(fileHash(r.files.ids[f]), filePath(r.files.ids[f])); } }
    if (r.dirs.ids.length) { html += '<br><span class="n">directories (' + r.dirs.total + '):</span>'; for (var d = 0; d < r.dirs.ids.length; d++) { if (r.dirs.ids[d] > 0) { html += linkTo(dirHash(r.dirs.ids[d]), dirPath(r.dirs.ids[d]) + '/'); } } }
    if (!r.total && !r.files.total && !r.dirs.total) {
      html += '<span class="n">nothing matches among the ' + MS + ' symbols, ' + MF + ' files and ' + (MD - 1) + ' directories on this page</span>';
    }
    el.innerHTML = html;
    el.style.display = 'block';
  }

  // ---- routing for the map views: '#dir/a/b', '#file/a/b/c.ts', '#sym/123' or '#sym/NAME'
  function routeMap(kind, rest) {
    var segs = rest.split('/').filter(function(x) { return x.length; }).map(function(x) { try { return decodeURIComponent(x); } catch (e) { return x; } });
    if (kind === 'dir') { var d = dirByPath(segs); if (d >= 0) { renderMapDir(d); return; } }
    else if (kind === 'file') { var f = segs.length ? fileByPath(segs) : -1; if (f >= 0) { renderMapFile(f); return; } }
    else {
      var want = segs.join('/'), sid = -1;
      var dm = /^(.*)\/([1-3])$/.exec(want);
      if (dm && /^[0-9]+$/.test(dm[1])) { want = dm[1]; symDepth = parseInt(dm[2], 10); }
      if (/^[0-9]+$/.test(want)) { sid = parseInt(want, 10) < MS ? parseInt(want, 10) : -1; }
      else if (want) { var hit = mapFind(want.toLowerCase(), 1); if (hit.syms.length && mapSym(hit.syms[0]).name.toLowerCase() === want.toLowerCase()) { sid = hit.syms[0]; } }
      if (sid >= 0) { renderMapSym(sid); return; }
    }
    renderMapDir(0);
    info.textContent = 'no ' + (kind === 'sym' ? 'symbol' : kind === 'dir' ? 'directory' : 'file') + ' "' + segs.join('/') + '" on this page';
  }

  // ---- the caption's map facts: what the page holds of the repository, and what the budget left out
  function mapViewName() {
    var what = currentView === 'dir' ? 'directory ' + (mapAt.id ? dirPath(mapAt.id) + '/' : (ROOT_NAME || '.'))
             : currentView === 'file' ? 'file ' + filePath(mapAt.id)
             : 'depth-' + symDepth + ' calls of ' + mapSym(mapAt.id).name;
    return escHtml(what) + (mapDrawNote ? ' (' + mapDrawNote + ')' : '');
  }
  function mapFactLine(k) {
    var lists = MAP_EDGES_ALL ? '<b>every</b> symbol (' + MAP_INFO.edges + ' call edges)'
              : '<b>' + MAP_INFO.keptSrc + '</b> of ' + MS + ' symbols by rank (' + MAP_INFO.edges + ' of ' + MAP_INFO.edgeTotal +
                ' call edges; the rest left out by the ' + Math.round(MAP_INFO.budget/1e6) + ' MB page budget)';
    return k('page') + '<b>' + (MD - 1) + '</b> directories / <b>' + MF + '</b> files / <b>' + MS + '</b> symbols, every one with file:line  ' +
           k('call lists') + lists;
  }
  function mapMethodClauses() {
    var out = [];
    if (currentView === 'dir' || currentView === 'file') {
      out.push('line width = calls between the two (thin 1-2, medium 3-19, thick 20+)');
      out.push('a directory or file takes its main language, its most complex symbol, its most-changed file, or tested when at least half its symbols are');
    }
    out.push('more labels appear as you zoom in');
    return out;
  }
  function mapSlug() {
    return currentView === 'sym' ? mapSym(mapAt.id).name : currentView === 'file' ? mapFiles.get(mapAt.id) : (mapAt && mapAt.id ? mapDirs.get(mapAt.id) : 'root');
  }
  // the top-k node views' card: the same symbol in the map
  function mapCardForNode(gid) { if (gid >= 0 && gid < NODE_SID.length && NODE_SID[gid] >= 0) { mapSymCard(NODE_SID[gid], null); } }
)JS";

}   // namespace rw::htmlmap
