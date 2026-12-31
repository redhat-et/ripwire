// Graph-invariant oracle for buildGraph (#1136, oracle 1 of #149). The input bytes are decoded into a hand-built
// IngestResult (no parser, no randomness), and five invariants of the resulting graph are checked by direct calls, so
// they hold in a Release build too. Two entry points: LLVMFuzzerTestOneInput (ripwire_fuzz_graph, RIPWIRE_FUZZ) and,
// under RIPWIRE_FUZZ_GRAPH_REPLAY, a main() that replays committed inputs (ripwire_test_graphfuzz, RIPWIRE_TESTS).

#include "graph.h"
#include "infra/csrverify.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <tuple>
#include <vector>

namespace
{

// An exhausted input reads as zeros, so every byte string decodes to a valid IngestResult.
struct ByteReader
{
    const std::uint8_t* data;
    std::size_t         size;
    std::size_t         pos = 0;

    std::uint32_t below( std::size_t bound ) noexcept
    {
        const std::uint32_t byte = pos < size ? data[ pos++ ] : 0u;
        return byte % std::uint32_t( bound );
    }
};

struct FileSpec
{
    const char* path;
    rw::Lang    lang;
};

// Ascending by path, as a crawl orders files. Several directories and language families, so the resolver's
// same-file, same-directory and cross-language tiers are all reachable.
constexpr FileSpec kFiles[] = { { "a/m.kt", rw::Lang::Kotlin }, { "a/x.cpp", rw::Lang::Cpp }, { "a/y.h", rw::Lang::Cpp }, { "b/w.py", rw::Lang::Python },
                                { "b/z.cpp", rw::Lang::Cpp },   { "c/n.java", rw::Lang::Java }, { "d/o.c", rw::Lang::C },  { "doc/r.md", rw::Lang::Markdown },
                                { "e/p.rs", rw::Lang::Rust },   { "f/q.ts", rw::Lang::TypeScript } };

// Few names on purpose: collisions are what make calls ambiguous, recursive and multiply referenced.
constexpr const char* kNames[]  = { "f", "g", "run", "get", "_p", "new", "Foo", "Bar" };
constexpr const char* kScopes[] = { "", "Foo", "Bar", "std" };
constexpr const char* kVars[]   = { "", "x", "y" };

constexpr rw::SymKind kKinds[] = { rw::SymKind::Function, rw::SymKind::Method,    rw::SymKind::Class, rw::SymKind::Struct,
                                   rw::SymKind::Var,      rw::SymKind::Interface, rw::SymKind::Macro };
constexpr rw::RefRole kRoles[] = { rw::RefRole::Call,   rw::RefRole::Call,  rw::RefRole::Call,   rw::RefRole::Call,    rw::RefRole::Call,
                                   rw::RefRole::Macro,  rw::RefRole::Read,  rw::RefRole::Write,  rw::RefRole::Extends, rw::RefRole::Type,
                                   rw::RefRole::Import, rw::RefRole::Subscript };
constexpr rw::LocalBindKind kBindKinds[] = { rw::LocalBindKind::Type,   rw::LocalBindKind::FnDecl,   rw::LocalBindKind::FnAssign,
                                             rw::LocalBindKind::VarDecl, rw::LocalBindKind::ParamType, rw::LocalBindKind::Import };

rw::IngestResult decode( ByteReader in )
{
    rw::IngestResult ing;

    // files
    std::vector<rw::Lang> fileLang;
    const std::uint32_t   fileMask = in.below( 256 ) | ( in.below( 4 ) << 8 );
    for( std::size_t i = 0; i < std::size( kFiles ); ++i )
    {
        if( ( fileMask >> i & 1u ) != 0 || ( fileMask == 0 && i == 1 ) )
        {
            ing.files.emplace_back( kFiles[ i ].path );
            fileLang.push_back( kFiles[ i ].lang );
        }
    }

    // symbols: decoded, then put in ingest's (fileId, line, name, startByte) order and numbered
    const std::uint32_t symbolCount = in.below( 48 );
    ing.symbols.resize( symbolCount );
    for( rw::Symbol& s : ing.symbols )
    {
        s.fileId       = in.below( ing.files.size() );
        s.lang         = fileLang[ s.fileId ];
        s.kind         = s.lang == rw::Lang::Markdown ? rw::SymKind::Section : kKinds[ in.below( std::size( kKinds ) ) ];
        s.name         = kNames[ in.below( std::size( kNames ) ) ];
        s.scope        = kScopes[ in.below( std::size( kScopes ) ) ];
        s.line         = 1u + in.below( 64 );
        s.sigStartByte = s.line * 100u;
        s.sigEndByte   = s.sigStartByte + 10u;
        s.endByte      = s.sigEndByte + ( in.below( 4 ) == 0 ? 0u : 80u );   // one in four is a declaration, no body
    }
    std::ranges::stable_sort( ing.symbols, {}, []( const rw::Symbol& s ) { return std::tie( s.fileId, s.line, s.name, s.sigStartByte ); } );
    for( std::size_t i = 0; i < ing.symbols.size(); ++i )
    {
        ing.symbols[ i ].id = rw::NodeId( i );
    }

    // references: mostly from inside a symbol, sometimes file-scope
    const std::uint32_t referenceCount = in.below( 128 );
    for( std::uint32_t i = 0; i < referenceCount; ++i )
    {
        rw::Reference r;
        const std::uint32_t from = in.below( symbolCount + 1 );
        r.fromSymbol             = from < symbolCount ? rw::NodeId( from ) : rw::kNoNode;
        r.fileId                 = from < symbolCount ? ing.symbols[ from ].fileId : in.below( ing.files.size() );
        r.lang                   = fileLang[ r.fileId ];
        r.role                   = kRoles[ in.below( std::size( kRoles ) ) ];
        r.isInherit              = r.role == rw::RefRole::Extends;
        r.isCompose              = r.role == rw::RefRole::Type;
        r.isDocLink              = r.lang == rw::Lang::Markdown;
        r.calleeName             = kNames[ in.below( std::size( kNames ) ) ];
        r.qualifier              = kScopes[ in.below( std::size( kScopes ) ) ];
        r.recv                   = rw::RecvKind( in.below( rw::kRecvKindCount ) );
        r.recvVar                = kVars[ in.below( std::size( kVars ) ) ];
        r.memberCall             = r.recv != rw::RecvKind::None;
        r.argCountKnown          = in.below( 2 ) != 0;
        r.argCount               = std::uint16_t( in.below( 4 ) );
        r.line                   = 1u + in.below( 64 );
        r.startByte              = r.line * 100u + 20u + in.below( 64 );
        ing.references.push_back( std::move( r ) );
    }
    std::ranges::stable_sort( ing.references, {}, []( const rw::Reference& r ) { return std::tie( r.fileId, r.startByte ); } );

    // local bindings: the receiver-type and function-pointer evidence
    const std::uint32_t bindingCount = symbolCount == 0 ? 0u : in.below( 16 );
    for( std::uint32_t i = 0; i < bindingCount; ++i )
    {
        rw::Binding b;
        b.kind               = kBindKinds[ in.below( std::size( kBindKinds ) ) ];
        const std::uint32_t from = in.below( symbolCount );
        b.fromSymbol         = b.kind == rw::LocalBindKind::Import ? rw::kNoNode : rw::NodeId( from );
        b.fileId             = ing.symbols[ from ].fileId;
        b.startByte          = ing.symbols[ from ].sigStartByte + 15u;
        b.spanStart          = ing.symbols[ from ].sigStartByte;
        b.spanEnd            = ing.symbols[ from ].endByte;
        b.var                = kVars[ 1 + in.below( std::size( kVars ) - 1 ) ];
        b.typeName           = kNames[ in.below( std::size( kNames ) ) ];
        ing.bindings.push_back( std::move( b ) );
    }
    std::ranges::stable_sort( ing.bindings, {}, []( const rw::Binding& b ) { return std::tie( b.fileId, b.startByte ); } );

    // includes: one file naming another by its basename
    const std::uint32_t includeCount = in.below( 8 );
    for( std::uint32_t i = 0; i < includeCount; ++i )
    {
        rw::Include inc;
        inc.fileId                  = in.below( ing.files.size() );
        const std::string& included = ing.files[ in.below( ing.files.size() ) ];
        inc.target                  = std::filesystem::path( included ).filename().string();
        ing.includes.push_back( std::move( inc ) );
    }
    std::ranges::stable_sort( ing.includes, {}, &rw::Include::fileId );

    return ing;
}

struct Verdict
{
    std::size_t edgeCount = 0;
    int         failCount = 0;

    void require( bool holds, const char* invariant ) noexcept
    {
        if( !holds )
        {
            std::fprintf( stderr, "graphfuzz: INVARIANT FAILED: %s\n", invariant );
            ++failCount;
        }
    }
};

Verdict checkGraph( const rw::IngestResult& ing )
{
    const rw::Graph   g         = rw::buildGraph( ing );
    const std::size_t nodeCount = ing.symbols.size();
    Verdict           verdict;

    // 1. the in-edge CSR is structurally sound
    const bool inSound = rw::verifyCsr( g.inEdges, nodeCount );
    verdict.require( inSound, "verifyCsr(inEdges)" );

    // the out-edge arrays must have a walkable shape before the checks below index them
    const bool outSound = rw::verifyOffsetCsr( g.outOff, g.outTargets, nodeCount, std::numeric_limits<std::size_t>::max() )
                          && g.outVals.size() == g.outTargets.size() && g.wOutDeg.size() == nodeCount;
    verdict.require( outSound, "out-edge array shape" );
    if( !outSound )
    {
        return verdict;
    }
    verdict.edgeCount = g.outTargets.size();

    // 2. every out-edge target is a node
    verdict.require( std::ranges::all_of( g.outTargets, [ & ]( rw::NodeId to ) { return to < nodeCount; } ), "out-edge target < N" );

    // 3, 5. no self-loops; wOutDeg is the sum of the source's out-edge weights
    using Edge = std::tuple<rw::NodeId, rw::NodeId, float>;
    std::vector<Edge> outEdges;
    bool              noSelfLoop = true, degreeAgrees = true;
    for( std::size_t from = 0; from < nodeCount; ++from )
    {
        double weightSum = 0.0;
        for( std::uint32_t k = g.outOff[ from ]; k < g.outOff[ from + 1 ]; ++k )
        {
            noSelfLoop = noSelfLoop && g.outTargets[ k ] != from;
            weightSum += double( g.outVals[ k ] );
            outEdges.emplace_back( rw::NodeId( from ), g.outTargets[ k ], g.outVals[ k ] );
        }
        degreeAgrees = degreeAgrees && g.wOutDeg[ from ] == weightSum;
    }
    verdict.require( noSelfLoop, "no self-loop" );
    verdict.require( degreeAgrees, "wOutDeg == sum of out-edge weights" );

    // 4. the in-edge CSR holds the same (from, to, weight) multiset (walked only when check 1 says it is safe to)
    if( inSound )
    {
        std::vector<Edge> inEdges;
        for( std::size_t to = 0; to < nodeCount; ++to )
        {
            for( std::uint32_t k = g.inEdges.rowOffsets()[ to ]; k < g.inEdges.rowOffsets()[ to + 1 ]; ++k )
            {
                inEdges.emplace_back( g.inEdges.colIndices()[ k ], rw::NodeId( to ), g.inEdges.values()[ k ] );
            }
        }
        std::ranges::sort( inEdges );
        std::ranges::sort( outEdges );
        verdict.require( inEdges == outEdges, "in-edges == out-edges" );
    }
    return verdict;
}

}   // namespace

#ifdef RIPWIRE_FUZZ_GRAPH_REPLAY
// ripwire_test_graphfuzz FILE|DIR... — every input once. Replaying no input, or checking no edge, is a failure.
int main( int argc, char** argv )
{
    std::vector<std::filesystem::path> inputs;
    for( int i = 1; i < argc; ++i )
    {
        std::error_code ec;
        if( std::filesystem::is_directory( argv[ i ], ec ) )
        {
            for( const auto& entry : std::filesystem::directory_iterator( argv[ i ], ec ) )
            {
                inputs.push_back( entry.path() );
            }
        }
        else
        {
            inputs.emplace_back( argv[ i ] );
        }
    }
    std::ranges::sort( inputs );

    std::size_t inputCount = 0, edgeCount = 0, failedCount = 0;
    for( const std::filesystem::path& path : inputs )
    {
        std::FILE* file = std::fopen( path.string().c_str(), "rb" );
        if( file == nullptr )
        {
            std::fprintf( stderr, "graphfuzz: cannot read %s\n", path.string().c_str() );
            ++failedCount;
            continue;
        }
        std::vector<std::uint8_t> bytes( 4096 );   // the decoder's largest input is far below this
        bytes.resize( std::fread( bytes.data(), 1, bytes.size(), file ) );
        std::fclose( file );

        const Verdict verdict = checkGraph( decode( { bytes.data(), bytes.size() } ) );
        ++inputCount;
        edgeCount += verdict.edgeCount;
        if( verdict.failCount != 0 )
        {
            std::fprintf( stderr, "graphfuzz: FAILED input %s\n", path.string().c_str() );
            ++failedCount;
        }
    }

    std::printf( "graphfuzz: inputs=%zu edges=%zu failed=%zu\n", inputCount, edgeCount, failedCount );
    return ( failedCount == 0 && inputCount != 0 && edgeCount != 0 ) ? 0 : 1;
}
#else
extern "C" int LLVMFuzzerTestOneInput( const std::uint8_t* data, std::size_t size )
{
    if( checkGraph( decode( { data, size } ) ).failCount != 0 )
    {
        std::abort();
    }
    return 0;
}
#endif
