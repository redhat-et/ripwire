// type3walk_harness.cpp — the pair cap under the parallel Type-3 candidate walk (src/clones.h Type3PairSearch, #1105):
// what it accepts, what it hands to the bucket walk, and what either leaves in Type3Stats; and the walk's serial retry
// after a thrown range and its worker count. Built several times by test/clonebandcheck.sh (arms W5-W10), which diffs the
// CASE lines between the builds:
//
//   -DCTX_TYPE3_MAX_PAIRS=K       the cap. The cap cases below are built from K.
//   -DCTX_TYPE3_MAX_WALK_WORKERS  the thread count; 1 = one range, the serial candidate walk (the oracle)
//   -DCTX_TYPE3_WALK_ORDER=1|2    the ranges one after another, ascending / descending: two forced schedules
//   -DCTX_TYPE3_BUCKET_WALK       the bucket walk alone (the oracle for every rejected case)
//
// The candidates are synthetic and handed to Type3PairSearch directly, so each case says exactly which pairs exist, which
// reach the LCS ("comparable": equal fingerprint sets) and which die at the Jaccard gate ("plain"), where they sit in
// candidate order, and in which order the buckets — the bucket walk's visit order — list them.
//
// Usage: type3walk_harness cap <runs>     the cap cases; each runs <runs> times and every run must print the same line
//        type3walk_harness throw <runs>   (default cap) accepted walks with pairs in every range, for the range-throw arm
//        type3walk_harness scratch        (default cap) how many ranges' LCS scratch blocks are live at once
//        type3walk_harness workers <n> <default|flag-below|env-below|exact|above>
//                                         (default cap) one walk over n candidates under that memory limit; prints the
//                                         worker count the walk was sized for, the cores and the OS pressure level
// RIPWIRE_FAULT_TYPE3_RANGE_THROW=1 (a non-NDEBUG build): every cap / throw walk must then report the serial retry.
// Exit 0 = every expectation held.

#include "../src/clones.h"

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <utility>
#include <vector>

// ── live large heap blocks: every allocation of kLarge bytes or more is counted while it is held ─────────────────────────
static constexpr std::size_t kLarge  = std::size_t( 1 ) << 20;
// the size header in front of each block: operator new owes this alignment, more than max_align_t's on Apple arm64 (16 vs 8)
static constexpr std::size_t kHeader = __STDCPP_DEFAULT_NEW_ALIGNMENT__;
static std::atomic<int>      g_liveLarge{ 0 };
static std::atomic<int>      g_peakLarge{ 0 };

static void* countedAlloc( std::size_t n ) noexcept
{
    char* p = static_cast<char*>( std::malloc( n + kHeader ) );
    if( p == nullptr )
    {
        return nullptr;
    }
    std::memcpy( p, &n, sizeof n );
    if( n >= kLarge )
    {
        const int live = g_liveLarge.fetch_add( 1 ) + 1;
        int       peak = g_peakLarge.load();
        while( live > peak && !g_peakLarge.compare_exchange_weak( peak, live ) )
        {
        }
    }
    return p + kHeader;
}
static void countedFree( void* q ) noexcept
{
    if( q == nullptr )
    {
        return;
    }
    char*       p = static_cast<char*>( q ) - kHeader;
    std::size_t n = 0;
    std::memcpy( &n, p, sizeof n );
    if( n >= kLarge )
    {
        g_liveLarge.fetch_sub( 1 );
    }
    std::free( p );
}
void* operator new( std::size_t n )
{
    if( void* p = countedAlloc( n ) )
    {
        return p;
    }
    throw std::bad_alloc();
}
void* operator new[]( std::size_t n ) { return ::operator new( n ); }
void* operator new( std::size_t n, const std::nothrow_t& ) noexcept { return countedAlloc( n ); }
void* operator new[]( std::size_t n, const std::nothrow_t& ) noexcept { return countedAlloc( n ); }
void  operator delete( void* p ) noexcept { countedFree( p ); }
void  operator delete[]( void* p ) noexcept { countedFree( p ); }
void  operator delete( void* p, std::size_t ) noexcept { countedFree( p ); }
void  operator delete[]( void* p, std::size_t ) noexcept { countedFree( p ); }
void  operator delete( void* p, const std::nothrow_t& ) noexcept { countedFree( p ); }
void  operator delete[]( void* p, const std::nothrow_t& ) noexcept { countedFree( p ); }

using namespace rw;

static int g_fail = 0;
static void check( bool cond, const std::string& msg )
{
    if( !cond )
    {
        rw::emitTo( stdout, "  FAIL  {}\n", msg );
        g_fail = 1;
    }
}

// ── the synthetic corpus ────────────────────────────────────────────────────────────────────────────────────────────────
struct Fix
{
    std::vector<Type3Cand>     cands;
    std::vector<std::uint32_t> candTokens;
    std::vector<std::uint8_t>  sig;   // all equal: the sketch pre-gate passes every pair
    Type3Buckets               buckets;
    std::uint64_t              nextGram = 1;

    explicit Fix( std::uint32_t n, std::uint32_t firstToken = 1 ) : candTokens( n, 20 ), sig( std::size_t( n ) * kSketchHashes, 0 )
    {
        for( std::uint32_t i = 0; i < n; ++i )
        {
            Type3Cand c{};
            c.id = NodeId( i );
            c.toks.push_back( firstToken );
            for( std::uint32_t t = 2; t <= 20; ++t )
            {
                c.toks.push_back( t );
            }
            cands.push_back( std::move( c ) );
        }
    }
    // one pair (a < b, each candidate in at most one pair) in its own bucket; buckets list the pairs in call order
    void pair( std::uint32_t a, std::uint32_t b, bool comparable )
    {
        const std::uint64_t shared = nextGram++;
        buckets[shared].push_back( a );
        buckets[shared].push_back( b );
        cands[a].fp.push_back( shared );
        cands[b].fp.push_back( shared );
        for( int k = 0; k < 3; ++k )
        {
            const std::uint64_t ga = nextGram++;
            const std::uint64_t gb = comparable ? ga : nextGram++;
            cands[a].fp.push_back( ga );
            cands[b].fp.push_back( gb );
        }
        cands[b].toks.back() = 21;   // one token apart: similarity 0.95, so a compared pair is emitted
    }
};

// one walk, as a line: everything that must not depend on the schedule
static std::string walk( const Fix& f, bool verify, Type3Stats& st )
{
    st = Type3Stats{};
    std::vector<CloneGroup> out = Type3PairSearch( f.cands, f.candTokens, f.sig, f.buckets, st, verify ).run();
    std::sort( out.begin(), out.end(), []( const CloneGroup& x, const CloneGroup& y ) { return x.members < y.members; } );
    char buf[256];
    rw::formatTo( buf, sizeof buf, "verify={} rerun={} cap={} raw={} distinct={} sketch={} jaccard={} lcs={} verified={} exits={} mism={} out=",
                  verify ? 1 : 0, st.bucketRerun ? 1 : 0, st.pairCapHit ? 1 : 0, st.rawPairVisits, st.distinctPairs, st.sketchRejects,
                  st.jaccardMerges, st.lcsRuns, st.lcsVerified, st.lcsVerifyExits, st.lcsVerifyMismatches );
    std::string line = buf;
    for( const CloneGroup& g : out )
    {
        rw::formatTo( buf, sizeof buf, "{}-{}:{:.4f};", unsigned( g.members[0] ), unsigned( g.members[1] ), double( g.similarity ) );
        line += buf;
    }
    return line;
}

#ifdef CTX_TYPE3_BUCKET_WALK
static constexpr bool kBucketBuild = true;
#else
static constexpr bool kBucketBuild = false;
#endif

// under the range-throw switch every candidate walk reports the serial retry, and none does without it
static int  g_retried = 0;   // walks that did
static void checkRetry( const Type3Stats& st, const std::string& tag )
{
    const bool faulted = rw::faultSwitchOn( "RIPWIRE_FAULT_TYPE3_RANGE_THROW" );   // exactly "1", as the product reads it
    check( st.walkRetried == faulted, tag + ( faulted ? ": the fault switch is set and no range threw" : ": the walk retried with no fault" ) );
    g_retried += st.walkRetried ? 1 : 0;
}

// run one case `runs` times, plain and under verify; `rerun` / `cap` are what the candidate walk must answer
static void capCase( const char* name, const Fix& f, int runs, bool rerun, bool cap )
{
    for( const bool verify : { false, true } )
    {
        Type3Stats        st;
        const std::string first = walk( f, verify, st );
        rw::emitTo( stdout, "CASE {} {}\n", name, first );
        const std::string tag = std::string( name ) + ( verify ? " (verify)" : "" );
        if( !kBucketBuild )
        {
            check( st.bucketRerun == rerun, tag + ( rerun ? ": the walk was accepted, the bucket walk had to answer" : ": a complete walk was discarded" ) );
            check( st.pairCapHit == cap, tag + ": wrong cap disclosure" );
            checkRetry( st, tag );
        }
        check( st.lcsVerifyMismatches == 0, tag + ": an LCS mismatch" );
        check( st.lcsVerified == ( verify ? st.lcsRuns : 0 ), tag + ": lcs-verify pairs is not the answering walk's compared pairs" );
        for( int i = 1; i < runs; ++i )
        {
            Type3Stats        again;
            const std::string line = walk( f, verify, again );
            if( line != first )
            {
                check( false, tag + ": run " + std::to_string( i ) + " differs: " + line );
                break;
            }
        }
    }
}

static void capCases( int runs )
{
    constexpr std::uint32_t K = std::uint32_t( kType3MaxPairs );

    // exactly the cap, serial (below the parallel floor), the last candidate partnerless. K = 1 is the two-candidate case.
    {
        Fix f( 2 * K );
        for( std::uint32_t k = 0; k < K; ++k )
        {
            f.pair( 2 * k, 2 * k + 1, true );
        }
        capCase( "exact-serial", f, runs, false, false );
    }
    // exactly the cap above the floor: a plain pair first in candidate order, the K comparable pairs at the far end. Nothing
    // follows the last compared pair in candidate order, so the walk is accepted. The buckets list the plain pair last, so a
    // discarded walk shows as a cap disclosure too.
    for( const std::uint32_t n : { 64u, 65u, 200u } )
    {
        Fix f( n );
        for( std::uint32_t k = 0; k < K; ++k )
        {
            f.pair( n - 2 - 2 * k, n - 1 - 2 * k, true );
        }
        f.pair( 0, 1, false );
        capCase( ( "exact-parallel-" + std::to_string( n ) ).c_str(), f, runs, false, false );
    }
    // over the cap: K + 4 comparable pairs spread over the ranges, listed by the buckets in reverse candidate order, so the
    // bucket walk keeps other pairs than the candidate walk computed first
    {
        Fix f( 128 );
        for( std::uint32_t listed = 0; listed < K + 4; ++listed )
        {
            const std::uint32_t k = K + 3 - listed;
            f.pair( 12 * k, 12 * k + 1, true );
        }
        capCase( "over", f, runs, true, true );
    }
    // exactly the cap, but a distinct pair follows the last compared one in candidate order: the bucket walk's case
    {
        Fix f( 128 );
        for( std::uint32_t k = 0; k < K; ++k )
        {
            f.pair( 2 * k, 2 * k + 1, true );
        }
        f.pair( 126, 127, false );
        capCase( "exact-then-pair", f, runs, true, true );
    }
}

// accepted walks under the default cap, comparable and plain pairs through the whole candidate order, so every range state
// holds counters: a partial state kept beside the serial retry counts that range's work and pairs twice. 40 is below the
// parallel floor (one range), 64 is the floor, 200 takes several ia per range.
static void throwCases( int runs )
{
    for( const std::uint32_t n : { 40u, 64u, 200u } )
    {
        Fix f( n );
        for( std::uint32_t k = 0; k < n / 2; ++k )
        {
            f.pair( 2 * k, 2 * k + 1, k % 5 != 0 );
        }
        capCase( ( "throw-" + std::to_string( n ) ).c_str(), f, runs, false, false );
    }
}

// the worker count one walk over n candidates was sized for, under the memory limit `limit` names (installed as main() does)
static bool workersCase( std::uint32_t n, const std::string& limit )
{
    const std::uint64_t def = memguard::defaultLimitBytes();
    if( limit == "flag-below" || limit == "env-below" )
    {
        memguard::install( def - 1, limit == "env-below" ? memguard::Source::Env : memguard::Source::Flag );
    }
    else if( limit == "exact" || limit == "above" )
    {
        memguard::install( limit == "exact" ? def : def + memguard::kMiB, memguard::Source::Flag );
    }
    else if( limit != "default" )
    {
        return false;
    }
    Fix f( n );
    f.pair( 0, 1, true );
    Type3Stats st;
    walk( f, false, st );
    rw::emitTo( stdout, "WORKERS {} CORES {} PRESSURE {}\n", st.walkWorkers, std::max( std::thread::hardware_concurrency(), 1u ), os::mem_pressure() );
    check( def > memguard::kFloorBytes, "workers: the machine's default limit is unknown or tiny, so the limit cases measure nothing" );
    return true;
}

// one comparable pair in each of 64 ranges, and a token id that makes every loaded LCS table a large block
static void scratchCase()
{
    constexpr std::uint32_t n = 128;
    Fix                     f( n, std::uint32_t( kLarge / 4 ) );
    for( std::uint32_t r = 0; r < n / 2; ++r )
    {
        f.pair( 2 * r, 2 * r + 1, true );
    }
    Type3Stats        st;
    g_peakLarge.store( g_liveLarge.load() );
    const int         base = g_liveLarge.load();
    const std::string line = walk( f, true, st );
    const int         peak = g_peakLarge.load() - base;
    const int         most = kType3WalkOrder != 0 ? 1 : int( kType3MaxWalkWorkers );
    rw::emitTo( stdout, "SCRATCH peak={} most={} lcs={} verified={} rerun={}\n", peak, most, st.lcsRuns, st.lcsVerified, st.bucketRerun ? 1 : 0 );
    check( st.lcsRuns == n / 2 && st.lcsVerified == n / 2 && !st.bucketRerun && !st.pairCapHit, "scratch: the premise (64 compared pairs, accepted)" );
    check( peak >= 1, "scratch: no large block seen, the count measures nothing" );
    check( peak <= most, "scratch: " + std::to_string( peak ) + " LCS tables live at once (finished ranges keep theirs)" );
    check( g_liveLarge.load() == base, "scratch: a large block outlived the walk" );
}

int main( int argc, char** argv )
{
    if( argc >= 3 && std::strcmp( argv[1], "cap" ) == 0 )
    {
        capCases( std::atoi( argv[2] ) );
        rw::emitTo( stdout, "RETRIED {}\n", g_retried );
    }
    else if( argc >= 3 && std::strcmp( argv[1], "throw" ) == 0 )
    {
        throwCases( std::atoi( argv[2] ) );
        rw::emitTo( stdout, "RETRIED {}\n", g_retried );
    }
    else if( argc >= 4 && std::strcmp( argv[1], "workers" ) == 0 && workersCase( std::uint32_t( std::atoi( argv[2] ) ), argv[3] ) )
    {
    }
    else if( argc >= 2 && std::strcmp( argv[1], "scratch" ) == 0 )
    {
        scratchCase();
    }
    else
    {
        rw::emitTo( stderr, "usage: {} cap <runs> | throw <runs> | scratch | workers <n> <limit>\n", argv[0] );
        return 2;
    }
    rw::emitRaw( stdout, g_fail ? "TYPE3WALK: FAIL\n" : "TYPE3WALK: OK\n" );
    return g_fail;
}
