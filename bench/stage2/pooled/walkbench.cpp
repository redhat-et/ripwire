// walkbench.cpp — the per-query cost of a stage-2 table: the binary's own loader (stage2detail::parseTrees, with every bound the binary
// checks) and walk (stage2Predict) from src/forstage2learn.h, timed alone. A cold --for run is seconds of parsing; a table walk is
// microseconds, so an end-to-end timing cannot resolve it. Build against the dev build's generated headers (build/generated):
//   R=<repo root>; c++ -std=gnu++23 -O2 -I$R/src -I$R/src/infra -I$R/third_party -I$R/build/generated \
//       -I$R/third_party/deps/tree_sitter/lib/include -o walkbench walkbench.cpp
//   walkbench TABLE.txt REPS DUMP.tsv...      (DUMP: the binary's own RIPWIRE_STAGE2_FEATURES file, schema v2; one dump = one query)
// Prints: table trees, nodes, leaves, in-memory bytes (the loaded arrays at their natural widths), the median over queries of the
// per-query walk time (each query's time is the minimum over REPS repeats), and the rows per query.
#include "forstage2learn.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// One dump's feature rows (stride = the dump's feature count), skipping the schema line, the header and the five key columns.
static std::vector<float> readDump( const char* path, std::size_t& stride )
{
    std::ifstream      in( path );
    std::string        line;
    std::vector<float> x;
    bool               header = true;
    while( std::getline( in, line ) )
    {
        if( line.empty() || line[0] == '#' )
        {
            continue;
        }
        std::istringstream ss( line );
        std::string        cell;
        std::size_t        col = 0, feats = 0;
        while( std::getline( ss, cell, '\t' ) )
        {
            if( col++ >= 5 )
            {
                ++feats;
                if( !header )
                {
                    x.push_back( std::stof( cell ) );
                }
            }
        }
        if( header )
        {
            stride = feats;
            header = false;
        }
    }
    return x;
}

int main( int argc, char** argv )
{
    if( argc < 4 )
    {
        std::fprintf( stderr, "usage: walkbench TABLE.txt REPS DUMP.tsv...\n" );
        return 2;
    }
    std::ifstream     file( argv[1] );
    std::stringstream text;
    text << file.rdbuf();
    const std::string                        body = text.str();
    const std::optional<rw::Stage2Trees>     table = rw::stage2detail::parseTrees( body );
    const std::size_t                        eol   = body.find( '\n' );
    const std::uint32_t                      F     = eol == std::string::npos ? 0u : std::uint32_t( std::strtoul( body.c_str() + eol + 1, nullptr, 10 ) );
    if( !table )
    {
        std::fprintf( stderr, "walkbench: %s is not a table the binary would load\n", argv[1] );
        return 1;
    }
    const rw::Stage2Trees& t = *table;
    const int                reps = std::max( 1, std::atoi( argv[2] ) );
    std::vector<double>      perQuery;
    std::vector<std::size_t> rows;
    volatile std::int64_t    sink = 0;
    for( int a = 3; a < argc; ++a )
    {
        std::size_t              stride = 0;
        const std::vector<float> x      = readDump( argv[a], stride );
        if( stride < F || x.empty() )
        {
            std::fprintf( stderr, "walkbench: %s has %zu features, the table reads %u\n", argv[a], stride, F );
            return 1;
        }
        const std::size_t n    = x.size() / stride;
        double            best = 1e300;
        for( int r = 0; r < reps; ++r )
        {
            const auto   t0 = std::chrono::steady_clock::now();
            std::int64_t s  = 0;
            for( std::size_t k = 0; k < n; ++k )
            {
                s += rw::stage2Predict( t, x.data() + k * stride );
            }
            sink = sink + s;
            best = std::min( best, std::chrono::duration<double, std::micro>( std::chrono::steady_clock::now() - t0 ).count() );
        }
        perQuery.push_back( best );
        rows.push_back( n );
    }
    std::ranges::sort( perQuery );
    std::ranges::sort( rows );
    const std::size_t bytes = t.root.size() * 4 + t.feature.size() * ( 4 + 4 + 4 + 4 ) + t.leaf.size() * 8;
    std::printf( "trees=%zu nodes=%zu leaves=%zu bytes=%zu median_us_per_query=%.1f max_us_per_query=%.1f median_rows=%zu queries=%zu\n", t.root.size(),
                 t.feature.size(), t.leaf.size(), bytes, perQuery[perQuery.size() / 2], perQuery.back(), rows[rows.size() / 2], perQuery.size() );
    return 0;
}
