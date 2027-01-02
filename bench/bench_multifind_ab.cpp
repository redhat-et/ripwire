// Two-arm race for strkern's multi-needle find (src/infra/strkern.h section 5): k needles found in ONE pass over a text
// (MultiNeedle + forEachMultiMatch) against the k separate passes a caller makes today (a strkern::find walk per needle; in the
// folded mode a ciFindLiteral walk per needle; for a boolean --and/--not filter, one std::string_view::find per term per line).
//
// Build: c++ -O2 -std=c++23 bench/bench_multifind_ab.cpp -Isrc -o /tmp/ripwire_multifind_ab
// Run:   /tmp/ripwire_multifind_ab [FILE_LIST]      (FILE_LIST: one path per line; default: every regular file under ./src and ./docs)
//
// METHOD. The corpus is read once into memory, one string per file, as the grep scan sees it. Each arm runs nine times, the two arms
// ALTERNATING (the one that goes first rotates each round, so a frequency ramp cannot settle on one arm); the figure is the BEST of the
// nine, one thread. The needle sets are prefixes of one list, so k = 8 contains k = 4 contains k = 2 contains k = 1.
//
// CORRECTNESS IS THE GATE. Every timed round returns a checksum of every (needle, start) it found (and, for the line arm, every
// presence mask); the two arms must agree on every round of every row, or the bench exits 1 before printing a speedup.

#include "infra/strkern.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace
{

namespace sk = rw::strkern;
using Clock  = std::chrono::steady_clock;

std::string slurp( const std::string& path )
{
    std::ifstream in( path, std::ios::binary );
    return std::string( std::istreambuf_iterator<char>( in ), {} );
}

std::vector<std::string> loadCorpus( int argc, char** argv )
{
    std::vector<std::string> paths;
    if( argc > 1 )
    {
        std::ifstream in( argv[ 1 ] );
        for( std::string line; std::getline( in, line ); ) { paths.push_back( line ); }
    }
    else
    {
        for( const char* dir : { "src", "docs" } )
        {
            std::error_code ec;
            for( const auto& entry : std::filesystem::recursive_directory_iterator( dir, ec ) )
            {
                if( entry.is_regular_file() ) { paths.push_back( entry.path().string() ); }
            }
        }
        std::sort( paths.begin(), paths.end() );
    }
    std::vector<std::string> texts;
    texts.reserve( paths.size() );
    for( const auto& p : paths ) { texts.push_back( slurp( p ) ); }
    return texts;
}

struct ArmResult
{
    double      bestMs   = 1e300;
    std::size_t checksum = 0;
    bool        agreed   = true;
};

// Nine alternating rounds of two arms; each arm returns its checksum. Best-of-nine per arm; `agreed` is false if any round disagreed.
template<class ArmA, class ArmB>
std::pair<ArmResult, ArmResult> race( ArmA&& a, ArmB&& b )
{
    ArmResult ra, rb;
    for( int round = 0; round < 9; ++round )
    {
        std::size_t sums[ 2 ] = {};
        for( int slot = 0; slot < 2; ++slot )
        {
            const bool  runA = ( ( round + slot ) & 1 ) == 0;
            const auto  t0   = Clock::now();
            const std::size_t sum = runA ? a() : b();
            const double ms  = std::chrono::duration<double, std::milli>( Clock::now() - t0 ).count();
            ArmResult&   r   = runA ? ra : rb;
            r.bestMs         = std::min( r.bestMs, ms );
            sums[ runA ? 0 : 1 ] = sum;
        }
        ra.checksum = sums[ 0 ];
        rb.checksum = sums[ 1 ];
        ra.agreed = rb.agreed = ra.agreed && sums[ 0 ] == sums[ 1 ];
    }
    return { ra, rb };
}

std::string lowered( std::string_view s )
{
    std::string out( s );
    for( char& c : out ) { c = ( c >= 'A' && c <= 'Z' ) ? char( c + 0x20 ) : c; }
    return out;
}

// a positional fold: the order of the starts is part of the contract, so the checksum must see it
std::size_t mix( std::size_t sum, std::size_t j, std::size_t at ) { return sum * 1099511628211ull + ( at << 3 ) + j; }

std::size_t combine( const std::size_t ( &perNeedle )[ sk::kMultiNeedleMax ] )
{
    std::size_t sum = 0;
    for( const std::size_t h : perNeedle ) { sum = mix( sum, 0, h ); }
    return sum;
}

struct Corpus
{
    std::vector<std::string>      texts;
    std::vector<std::string_view> lines;
};

// The k-pass arm: one `findFrom` walk per needle per text. Each needle's starts fold into its OWN running hash in the order found (the
// per-needle order is the contract; the interleaving across needles is not something a k-pass caller sees).
template<class FindFrom>
std::size_t kPass( const Corpus& c, const std::vector<std::string_view>& needles, FindFrom findFrom )
{
    std::size_t perNeedle[ sk::kMultiNeedleMax ] = {};
    for( const auto& t : c.texts )
    {
        for( std::size_t j = 0; j < needles.size(); ++j )
        {
            for( std::size_t at = findFrom( t, needles[ j ], 0 ); at != std::string_view::npos; at = findFrom( t, needles[ j ], at + 1 ) )
            {
                perNeedle[ j ] = mix( perNeedle[ j ], j, at );
            }
        }
    }
    return combine( perNeedle );
}

// The one-pass arm, folded the same way.
std::size_t onePass( const Corpus& c, const sk::MultiNeedle& m )
{
    std::size_t perNeedle[ sk::kMultiNeedleMax ] = {};
    for( const auto& t : c.texts )
    {
        sk::forEachMultiMatch( m, t.data(), t.size(), [ & ]( std::size_t j, std::size_t at ) { perNeedle[ j ] = mix( perNeedle[ j ], j, at ); return true; } );
    }
    return combine( perNeedle );
}

// The boolean-filter shape: every line, which of the needles it holds (k finds, as grepTextSatisfiesTerms does today, or one pass).
std::size_t linesKFind( const Corpus& c, const std::vector<std::string_view>& needles )
{
    std::size_t sum = 0;
    for( const auto ln : c.lines )
    {
        std::uint32_t mask = 0;
        for( std::size_t j = 0; j < needles.size(); ++j ) { mask |= std::uint32_t( ln.find( needles[ j ] ) != std::string_view::npos ) << j; }
        sum = mix( sum, mask, 0 );
    }
    return sum;
}
std::size_t linesPresent( const Corpus& c, const sk::MultiNeedle& m )
{
    std::size_t sum = 0;
    for( const auto ln : c.lines ) { sum = mix( sum, sk::multiNeedlePresent( m, ln ), 0 ); }
    return sum;
}

// One row: the first k needles of `set`, three races. Prints the row; returns whether every round agreed.
bool raceRow( const Corpus& c, const std::vector<std::string_view>& set, std::size_t k )
{
    const std::vector<std::string_view> exact( set.begin(), set.begin() + std::ptrdiff_t( k ) );
    std::vector<std::string>            lowStore;
    for( const auto s : exact ) { lowStore.push_back( lowered( s ) ); }
    const std::vector<std::string_view> low( lowStore.begin(), lowStore.end() );
    const sk::MultiNeedle               mn   = sk::MultiNeedle::make( exact.data(), k );
    const sk::MultiNeedle               mnCi = sk::MultiNeedle::make( low.data(), k, sk::MultiCase::AsciiFold );
    const auto findExact = []( std::string_view h, std::string_view nd, std::size_t from ) { return sk::find( h, nd, from ); };
    const auto findFolded = []( std::string_view h, std::string_view nd, std::size_t from ) { return sk::ciFindLiteral( h, nd, from ); };
    const auto [ fa, fb ] = race( [ & ] { return kPass( c, exact, findExact ); }, [ & ] { return onePass( c, mn ); } );
    const auto [ ca, cb ] = race( [ & ] { return kPass( c, low, findFolded ); }, [ & ] { return onePass( c, mnCi ); } );
    const auto [ la, lb ] = race( [ & ] { return linesKFind( c, exact ); }, [ & ] { return linesPresent( c, mn ); } );
    const bool agreed = fa.agreed && ca.agreed && la.agreed;
    std::printf( "%-10.10s %2zu | %9.2f %9.2f %5.2fx | %9.2f %9.2f %5.2fx | %9.2f %9.2f %5.2fx%s\n", std::string( set[ 0 ] ).c_str(), k, fa.bestMs, fb.bestMs,
                 fa.bestMs / fb.bestMs, ca.bestMs, cb.bestMs, ca.bestMs / cb.bestMs, la.bestMs, lb.bestMs, la.bestMs / lb.bestMs, agreed ? "" : "  DISAGREE" );
    return agreed;
}

}   // namespace

int main( int argc, char** argv )
{
    Corpus      c{ loadCorpus( argc, argv ), {} };
    std::size_t totalBytes = 0;
    for( const auto& t : c.texts )
    {
        totalBytes += t.size();
        std::size_t begin = 0;
        for( std::size_t end = t.find( '\n' ); end != std::string::npos; begin = end + 1, end = t.find( '\n', begin ) )
        {
            c.lines.push_back( std::string_view( t ).substr( begin, end - begin ) );
        }
    }
    std::printf( "multifind_ab: files=%zu bytes=%zu lines=%zu path=%s best of 9, one thread\n", c.texts.size(), totalBytes, c.lines.size(), sk::kPathName );

    const std::vector<std::vector<std::string_view>> sets = {
        { "PyErr_SetString", "TypeError", "ValueError", "NULL", "return", "Py_DECREF", "self", "static" },
        { "connect", "socket", "bind", "listen", "accept", "timeout", "send", "recv" },
        { "thread", "lock", "acquire", "release", "mutex", "Condition", "wait", "notify" },
        { "def ", "import ", "class ", "if ", "for ", "in ", "is ", "or " },
    };
    std::printf( "%-10s %2s | %9s %9s %6s | %9s %9s %6s | %9s %9s %6s\n", "set", "k", "kfind", "multi", "x", "kciFind", "multiCI", "x", "lineK", "lineM", "x" );
    bool allAgreed = true;
    for( const auto& set : sets )
    {
        for( const std::size_t k : { 1u, 2u, 3u, 4u, 8u } )
        {
            allAgreed = raceRow( c, set, k ) && allAgreed;
        }
    }
    std::printf( "%s\n", allAgreed ? "multifind_ab: every round of every row agreed" : "multifind_ab: FAIL — the arms disagreed" );
    return allAgreed ? 0 : 1;
}
