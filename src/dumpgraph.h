#pragma once
// dumpgraph.h — `--dump-graph [--role=import]` (#477 slice 1): the resolved file/import graph as ONE uncapped, versioned
// JSON document for a TOOL consumer (vibe-check's Ca/Ce/instability/cycles adapters), not for an agent's context window.
//
// WHAT IT IS. A serialisation of the graph --deps and --arch already count: resolveStructuralIncludeAdj, the load-time
// includer->included adjacency with the all-lazy pairs out of it. Nothing is ranked, capped or paged — effectiveRowCap and
// --deps' historic 40-row cap are never on this path — so a consumer can recount it and find nothing missing.
//
// THE CONTRACT (test/dumpgraphcheck.sh pins each clause):
//   • nodes are ing.files in crawl order. That order is sorted before ids are assigned (the determinism contract), so an
//     id is stable for a given tree and two runs are byte-identical by construction. path is relative to the CRAWL root
//     (rootRelPath), which for a git-URL root is the clone, not the URL. A path whose bytes are not UTF-8 refuses the dump:
//     a JSON string cannot hold it, and rewriting it could make two files one path.
//   • edges are DISTINCT directed pairs, (from, to)-sorted. The structural adjacency keeps one entry per directive; a file
//     that includes the same header twice is still one dependency, so the dump folds them.
//   • totals are TOTALS. There is no floor: when the document cannot be emitted whole the verb exits non-zero and prints
//     nothing, so a consumer gets the complete graph or an error, never a quiet prefix.
//   • omitted counts what this graph leaves out, so its absence is never mistaken for a zero: lazyEdges (a use inside a
//     closure, not a load-time dependency), unresolvedImports (in-repo directives no edge resolved: TS/JS imports, and a
//     C/C++ quoted include more than one file could satisfy, which is never guessed) and tsconfigUnread (configs whose
//     extends base or referenced project is not in the tree, so an alias they declare was never seen: --deps'
//     tsconfig_unread=).
//   • a node's lang is the crawl's language for the file (crawlLangOfPath), so a .yml reads yaml; "unknown" is a file
//     the crawl has no language row for.
//   • languages reads LangFacts::fileEdges for every language with a node: "unmeasured" (Go, Java, Swift…) means the
//     language's import graph is not measured, so its edges are not a total and a zero is not "no imports". Go's edges
//     (a package import a go.mod in the tree places: resolve.h appendGoPackageEdges) appear; they are a floor, never the whole.
//   • import edges carry no prov key. Graph::outProv exists on SYMBOL edges only; the call-edge slice adds it there.
//   • at is gitstamp::stampAt of the crawl root, null off git — never a made-up sha.
//   • the exit code says whether the document reached stdout: a failed write exits 1 with a stderr line.
// schemaVersion stands for the key set; adding, removing or renaming a key bumps it, and the gate's committed set with it.
#include "graph.h"       // resolveStructuralIncludeAdj, StructuralIncludeAdj — the graph --deps and --arch count
#include "gitstamp.h"    // stampAt — the house at= stamp
#include "langfacts.h"   // langFacts( l ).fileEdges — per-language availability
#include "ingest.h"      // crawlLangOfPath — the crawl's language for a file, data formats included
#include "model.h"       // IngestResult, langTag, relForHash
#include "serialize.h"   // jsonStr, openChargeStream (RIPWIRE_FAULT_CHARGE_BUFFER reaches this buffer)
#include "infra/Diagnostics.h"
#include "infra/emit.h"
#include "infra/jsonesc.h"   // utf8SeqLen — a path JSON cannot carry is refused, never rewritten

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw::dumpgraph
{

inline constexpr int kSchemaVersion = 1;   // test/dumpgraphcheck.sh arm (4) holds the key set this number stands for

// The gate's mutation control: drop one edge, totals and all, the way a lossy emitter would. Non-NDEBUG only
// (faultSwitchOnOnce), so a Release binary cannot be asked to lie; the gate SKIPs the arm there.
struct DropEdgeFaultTag {};
inline bool isDropEdgeFaultInjected() noexcept
{
    return rw::faultSwitchOnOnce<DropEdgeFaultTag>( "RIPWIRE_FAULT_DUMP_DROP_EDGE" );
}

struct ImportGraph
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> edges;   // distinct (from, to), sorted
    std::uint64_t lazyEdges         = 0;
    std::uint64_t unresolvedImports = 0;
    std::uint64_t tsconfigUnread    = 0;                          // configs with an unread extends/references target
    bool          isWhole           = true;                       // false: an edge named a file outside the node list
};

inline ImportGraph collectImportGraph( const IngestResult& ing )
{
    const StructuralIncludeAdj sa = resolveStructuralIncludeAdj( ing );
    ImportGraph g{ .lazyEdges = sa.lazyEdges, .unresolvedImports = sa.importsUnresolved, .tsconfigUnread = sa.tsExtras.extendsUnread };
    g.edges.reserve( sa.adj.edgeCount() );
    for( std::size_t from = 0; from < sa.adj.size(); ++from )
    {
        for( const std::uint32_t to : sa.adj[ from ] )
        {
            if( to >= ing.files.size() || from >= ing.files.size() )
            {
                g.isWhole = false;   // never expected; a dump that cannot name both ends is refused, not trimmed
                continue;
            }
            g.edges.emplace_back( static_cast<std::uint32_t>( from ), to );
        }
    }
    std::ranges::sort( g.edges );
    const auto dupes = std::ranges::unique( g.edges );
    g.edges.erase( dupes.begin(), dupes.end() );
    if( isDropEdgeFaultInjected() && !g.edges.empty() )
    {
        g.edges.pop_back();
    }
    return g;
}

// langTag spells Lang::Unknown "?"; a JSON consumer gets a word. Read off the tag, not a Lang:: predicate (langidentitycheck's
// ratchet), so a language added later needs nothing here.
inline const char* langName( Lang l ) noexcept
{
    const char* const tag = langTag( l );
    return std::string_view( tag ) == "?" ? "unknown" : tag;
}

inline const char* fileEdgesName( FileEdges e ) noexcept
{
    switch( e )
    {
        case FileEdges::Resolved:      return "resolved";
        case FileEdges::NotApplicable: return "not_applicable";
        case FileEdges::Unmeasured:    break;
    }
    return "unmeasured";
}

// One `,"key":[…]` member: the brackets here, the join in rw::emitJoined; each array names only its element.
template <class WriteElement>
inline void writeJsonArray( std::FILE* out, std::string_view key, std::size_t count, WriteElement&& writeElement )
{
    rw::emitTo( out, ",\"{}\":[", key );
    rw::emitJoined( out, count, ',', std::forward<WriteElement>( writeElement ) );
    rw::emitRaw( out, "]" );
}

inline bool isWholeUtf8( std::string_view s ) noexcept
{
    for( std::size_t i = 0; i < s.size(); )
    {
        const int len = rw::jsonesc::utf8SeqLen( s.data(), i, s.size() );
        if( len == 0 )
        {
            return false;
        }
        i += static_cast<std::size_t>( len );
    }
    return true;
}

// How many node paths are not UTF-8. jsonStr would print U+FFFD for the bad bytes, so two such files could serialise to
// one path and the graph would merge them; the dump refuses instead.
inline std::size_t countNonUtf8Paths( const IngestResult& ing ) noexcept
{
    std::size_t bad = 0;
    for( std::uint32_t id = 0; id < ing.files.size(); ++id )
    {
        if( !isWholeUtf8( rootRelPath( ing, id ) ) )
        {
            ++bad;
        }
    }
    return bad;
}

// The language a file was PARSED as: the extension row (crawlLangOfPath), except an Objective-C `.h` — the crawl reroutes a `.h` whose
// bytes look Objective-C to the ObjC grammar (ingest_parsepool.h looksObjC) and its symbols carry Lang::ObjC, while the extension row
// says cpp (CodeRabbit #1009 #19). A file with no symbol keeps the extension row: the reroute leaves no other record.
inline std::vector<Lang> parsedFileLangs( const IngestResult& ing )
{
    std::vector<Lang> langs( ing.files.size() );
    for( std::size_t id = 0; id < ing.files.size(); ++id )
    {
        langs[ id ] = crawlLangOfPath( ing.files[ id ] );
    }
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId < langs.size() && s.lang == Lang::ObjC && langs[ s.fileId ] == Lang::Cpp )
        {
            langs[ s.fileId ] = Lang::ObjC;
        }
    }
    return langs;
}

inline void writeNodes( std::FILE* out, const IngestResult& ing, std::vector<char>& langSeen )
{
    const std::vector<Lang> langs = parsedFileLangs( ing );
    writeJsonArray( out, "nodes", ing.files.size(), [ & ]( std::size_t id ) {
        const Lang l = langs[ id ];
        langSeen[ static_cast<std::size_t>( l ) ] = 1;
        rw::emitTo( out, "{{\"id\":{},\"path\":\"{}\",\"lang\":\"{}\"}}", id, jsonStr( rootRelPath( ing, static_cast<std::uint32_t>( id ) ) ), langName( l ) );
    } );
}

// languages in tag order, so the array does not move when an enum value is added
inline void writeLanguages( std::FILE* out, const std::vector<char>& langSeen )
{
    std::vector<Lang> present;
    for( std::size_t i = 0; i < langSeen.size(); ++i )
    {
        if( langSeen[ i ] != 0 )
        {
            present.push_back( static_cast<Lang>( i ) );
        }
    }
    std::ranges::sort( present, []( Lang a, Lang b ) { return std::string_view( langName( a ) ) < std::string_view( langName( b ) ); } );
    writeJsonArray( out, "languages", present.size(), [ & ]( std::size_t k ) {
        rw::emitTo( out, "{{\"lang\":\"{}\",\"fileEdges\":\"{}\"}}", langName( present[ k ] ), fileEdgesName( langFacts( present[ k ] ).fileEdges ) );
    } );
}

inline void writeDump( std::FILE* out, const IngestResult& ing, const ImportGraph& g, const std::string& at )
{
    rw::emitTo( out, "{{\"schemaVersion\":{},\"schema\":\"ripwire.graph/v1\",\"role\":\"import\",\"at\":", kSchemaVersion );
    if( at.empty() )
    {
        rw::emitRaw( out, "null" );
    }
    else
    {
        rw::emitTo( out, "\"{}\"", jsonStr( at ) );
    }
    std::vector<char> langSeen( kLangCount, 0 );   // one slot per Lang, Lang::Unknown included (kLangCount is the last enumerator + 1)
    writeNodes( out, ing, langSeen );
    writeJsonArray( out, "edges", g.edges.size(), [ & ]( std::size_t k ) {
        rw::emitTo( out, "{{\"from\":{},\"to\":{},\"role\":\"import\"}}", g.edges[ k ].first, g.edges[ k ].second );
    } );
    rw::emitTo( out, ",\"totals\":{{\"nodes\":{},\"edges\":{}}},\"omitted\":{{\"lazyEdges\":{},\"unresolvedImports\":{},\"tsconfigUnread\":{}}}",
                ing.files.size(), g.edges.size(), g.lazyEdges, g.unresolvedImports, g.tsconfigUnread );
    writeLanguages( out, langSeen );
    rw::emitRaw( out, "}\n" );
}

// The verb: buffer the whole document, print it only when the buffer is whole, and exit 1 with one stderr line when it is
// not or when stdout does not take it. The root is the crawl's (ing.crawlRoot): cfg.rootPath is the URL for a git-URL root.
inline int runDumpGraph( const IngestResult& ing )
{
    if( const std::size_t bad = countNonUtf8Paths( ing ); bad != 0 )
    {
        DISCLOSE( Diagnostics::answerRefused, "runDumpGraph: a node path is not UTF-8 — the dump is refused rather than printing a rewritten path" );
        rw::emitTo( stderr, "ripwire: --dump-graph found {} file path{} that are not UTF-8, which a JSON string cannot hold, so nothing was "
                            "printed: a dump is whole or absent\n", bad, bad == 1 ? "" : "s" );
        return 1;
    }
    const ImportGraph g = collectImportGraph( ing );
    if( !g.isWhole )
    {
        DISCLOSE( Diagnostics::answerRefused, "runDumpGraph: an include edge named a file outside the crawl — the dump is refused rather than trimmed" );
        rw::emitRaw( stderr, "ripwire: --dump-graph found an import edge to a file it cannot name, so nothing was printed: a dump is whole or absent\n" );
        return 1;
    }
    rw::MemoryStream   stream;
    std::FILE* const   buf = rw::openChargeStream( stream );
    if( buf == nullptr )
    {
        DISCLOSE( Diagnostics::answerRefused, "runDumpGraph: the document buffer could not be opened — the dump is refused, never printed short" );
        rw::emitRaw( stderr, "ripwire: --dump-graph could not buffer the document, so nothing was printed: a dump is whole or absent\n" );
        return 1;
    }
    writeDump( buf, ing, g, gitstamp::stampAt( ing.crawlRoot ) );
    const MemoryStreamBytes bytes = stream.finish();
    if( !bytes.isWhole )
    {
        DISCLOSE( Diagnostics::answerRefused, "runDumpGraph: the document buffer did not finish whole — the dump is refused, never printed short" );
        rw::emitRaw( stderr, "ripwire: --dump-graph could not finish the document, so nothing was printed: a dump is whole or absent\n" );
        return 1;
    }
    const bool written = std::fwrite( bytes.bytes.data(), 1, bytes.bytes.size(), stdout ) == bytes.bytes.size();
    const bool flushed = std::fflush( stdout ) == 0;
    if( !written || !flushed || std::ferror( stdout ) != 0 )
    {
        DISCLOSE( Diagnostics::answerRefused, "runDumpGraph: stdout did not take the document — the exit code says so rather than reporting success" );
        rw::emitRaw( stderr, "ripwire: --dump-graph could not write the document to stdout, so it may be incomplete or absent\n" );
        return 1;
    }
    return 0;
}

}   // namespace rw::dumpgraph
