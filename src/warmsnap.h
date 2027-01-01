#pragma once
// warmsnap.h — the warm snapshot: one file in ripwire's own cache directory, derived from a parse cache blob.
//
// WHAT IT HOLDS. Four sections, each the stored OUTCOME of a deterministic stage a warm run otherwise repeats:
//   TREE        the crawl's answer (files, the oversize drops, the skip taxonomy) and the stat signature of every directory
//               and entry the walk looked at, plus the inputs of git's ignore answer. A run whose every signature still
//               matches REPLAYS the crawl: no directory is read and no git child is started.
//   MODEL       the assembled IngestResult a LEAN ingest builds (the map, the graph verbs): warmsnap_model.h writeModel.
//   MODEL-RICH  what only the rich ingest (--for, --uses, ...: cli.h needsValueUses) adds to it — the value-use references
//               (Reference::valueUse) with their positions, and the lexical statistics CSR (warmsnap_model.h writeRich).
//   GRAPH       the resolved Graph (warmsnap_graph.h): every field buildGraph computes, and the files it read to do so, with
//               its reference indices in the LEAN model's numbering.
// ONE SNAPSHOT FOR BOTH VERB CLASSES (OPENCLAW-SNAP, kVersion 19). Until 18 the class was part of the name (viewKeyOf), so a
// graph verb right after a --for found no snapshot of its class and rebuilt the model and the graph (26 s on a 66k-file
// tree). The lean model is a projection of the rich one (ingest_parsepool.h dropRichOnlyFacts), and the graph built from
// the rich model is the lean graph with its reference indices shifted past the value-use rows (test/snapsharecheck.sh
// arm (C) holds both to --no-cache), so one file serves both: a lean run reads TREE, MODEL and GRAPH and never pages
// MODEL-RICH in; a rich run reads all four and splices MODEL-RICH into the model. A lean run on a tree with no MODEL-RICH
// records none, and the next rich run builds its model from the blob (the blob holds the rich records: ONE-PARSE) and
// adds the section, still serving the GRAPH.
//
// WHERE IT LIVES, AND WHY NOWHERE ELSE (owner ruling 2026-11-15, superseding this lane's two earlier placements).
// The snapshot is `<cacheDir>/ripwire-warmsnap-<rootKey>-<optionsKey>-<blobIdentity>.bin`, in the per-user cache
// directory every other derived cache of this tool already uses (quality::cacheDirLadder) — not beside the blob,
// and not inside it. Both of those were tried and both broke a contract this project gates:
//   * BESIDE IT (`<cache>.snap`) breaks test/cacheidentitycheck.sh arm (D3): `--cache=PATH` writes exactly the file
//     the user named, and nothing whose name starts with it. That artifact is often a committed `--index-out` a CI
//     job consumes by its exact name.
//   * INSIDE IT (a blob section) breaks test/portablecachecheck.sh arm (a): a committed blob is read-shared by many
//     checkouts, and a consuming run must not mutate the artifact another checkout owns. It also reintroduced #334's
//     thrash in a new place — `optionsKey` below folds in the root spelling, its realpath and the cwd, so two
//     checkouts of one committed blob can never agree on one section and would refuse and rewrite each other's on
//     every run.
// The cache directory has neither problem, and it is already swept (quality::evictOldCacheFamily) and already in
// `--doctor`'s cache-dir accounting. What the two rejected placements bought was a STRUCTURAL binding to the records
// the model was assembled from; the name buys the same thing. `blobIdentity` is the blob's own trailer digest
// (ingest_cache.h cacheBlobIdentity), so a blob that is rewritten, replaced or deleted names a different snapshot
// or none, and no stored field has to be right about it. A missing or refused snapshot is exactly today's run.
//
// THE NAME'S THREE FIELDS are ordered the way every other family here orders its own (quality::shaKeyedCachePath),
// and for the same two reasons. `rootKey` (quality::cacheRootKeyHex — the same 16 hex the root's own lean and rich
// blobs carry) is FIRST because the byte-budget sweep pins one root's whole family by reading that field off a
// single filename, so a snapshot is pinned and evicted ALONGSIDE the blob it belongs to and never against it
// (test/evictioncheck.sh arms (k)/(l)). `rootKey`-`optionsKey` is then the eviction GROUP (keep 1): one
// configuration keeps one snapshot, and two configurations never meet at one path, which is what makes the thrash
// above impossible rather than merely unlikely.
//
// WHEN IT IS SERVED — the whole contract. A stale parse cache costs time; a stale snapshot is a wrong answer at exit 0.
// So invalidation is strictly coarser than the blob's:
//   * the header carries this build's SOURCE IDENTITY (quality::producerIdentity: the SHA-256 of src/ and queries/), the
//     format version, the ABI, and a digest of every option, path spelling and environment variable the crawl, the
//     ingest or the resolver reads. Any difference refuses the whole file.
//   * the header carries its own digest and one per section (kVersion 12). A flipped bit in the header refuses the whole
//     file; one in a section refuses that section the first time a run reads it (sectionIntact), and the run builds that
//     stage as it would without a snapshot. A section a run never reads is never paged in.
//   * GRAPH and MODEL are keyed on the TREE KEY: a digest of every crawled file's root-relative path and content hash,
//     in crawl order. One changed, added or removed file moves it and refuses both.
//   * GRAPH also lists every file the resolver read outside the parse cache (infra/depwatch.h); each read is repeated
//     and compared before the graph is served.
//   * TREE is trusted only while every recorded signature — (device, inode, size, mtime, ctime) — still matches, and
//     is never recorded while any of them is younger than two seconds before the recording crawl began (the racy rule:
//     a change inside the timestamp granule of the recording could otherwise hide behind an equal signature).
//
// A refusal changes cost, never content: the run walks, decodes and resolves as it always did, then records again.
//
// WHEN IT IS RECORDED (RECORD-FIRST, kVersion 12). Every run records what it built: a run that parsed too, so the second
// call is served (until 10, only a run that re-extracted nothing stored, and the third call was the first served one);
// after a run inside the racy window, which records no TREE, that call loads the GRAPH and builds the MODEL again.
// The MODEL and the GRAPH are keyed on content (the tree key), so they are recorded inside the racy window; the TREE
// section's signatures are not, and wait for a run outside it. The file is MAPPED read-only (read into memory only when
// the map fails), and WRITTEN as a stream, section by section, as each is produced (SnapWriter): neither a section nor the file is built
// whole in memory (the MODEL's reference and binding row streams still are, before their frame is written).
#include "model.h"
#include "infra/depwatch.h"
#include "infra/os.h"
#include "infra/parallelfor.h"   // rw::parallelFor — parallelFor below sizes it for the stat sweeps
#include "infra/ownedfile.h"   // SnapWriter::out: the streamed write's FILE*, owned from the line that opens it
#include "infra/statclock.h"   // saturatingNanoseconds
#include "infra/Diagnostics.h"
#include "infra/profileScope.h"
#include "pathguard.h"
#include "buildkey.h"  // kBuildKey: which compilation of the sources wrote a snapshot
#include "quality.h"   // producerIdentity, atomicWriteFile, cacheDirLadder / resolveCacheBlobPath / evictOldCacheFamily
#include "infra/jsonesc.h"   // rw::shSingleQuote
#include "infra/sortutil.h"  // svLess: string_view order without libstdc++'s length subtraction
#include "gitcmd.h"    // rw::gitCmd — the hardened git prefix, for the one config listing a recording run asks for

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>    // the streamed write: fwrite through the temp file's FILE*, then one seek for the header
#include <cstring>
#include <filesystem>   // refreshServedMtime: the served snapshot's mtime
#include <memory>    // Session::writer: the temp file a recording run streams its sections to
#include <format>      // the snapshot's name: its options key and the blob identity it is derived from
#include <optional>    // readRegularFileNoFollow's answer: the file's bytes, or "there is none"
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <vector>


namespace rw::warmsnap
{

inline constexpr std::uint64_t kMagic   = 0x0150'414e'5357'52ull;   // "RWSNAP\x01"
inline constexpr std::uint32_t kVersion = 27;                       // bump on ANY layout change in the header or the sections
                                                                    // 26: lane uses-external-credit (PLACEHOLDER above main's 24; 25 left to an in-flight lane, the train
                                                                    //     renumbers) — the GRAPH section carries Graph::externalCallSites after keptForwards.
                                                                    // 27: #672 — GRAPH stores Graph::outConf (a split arm's mean confidence, conf=), after
                                                                    //     outAnchorMiss; the 25 left for it above was taken past by 26.
                                                                    // 24: NOISE-TIERS — the files section's FileHealth rows gain copyrightHolder.
                                                                    // 23: train 072b — ONE bump above every lane number (the lanes held 19-22), for:
                                                                    //     PY-SELFHOOK-VETO: GRAPH stores Graph::renamedImportBases (the self hook's renamed-import base edges).
                                                                    //     MINIFIED-LEX: the files section's FileHealth rows gain minifiedLineBytes.
                                                                    //     MINIFIED-NEUTRAL: the MODEL section carries IngestResult::prunedLex (after the construct hits).
                                                                    //     A snapshot of 18-22 is refused and rebuilt.
                                                                    // 19: OPENCLAW-SNAP — one snapshot per (root, options, --ignore-tests): a MODEL-RICH
                                                                    //     section (value-use references + the lexical CSR) between MODEL and GRAPH, MODEL
                                                                    //     the lean projection, GRAPH in lean reference numbering, the class out of the name
                                                                    // 18: L3 include-adj memo (r1204) — sizeof( IngestResult ) 1256 -> 1272 (includeAdjMemo, not stored)
                                                                    // 17: #486 rebase-landed (#452) — the MODEL section carries IngestResult::entryDeclTypes (after
                                                                    //     tangleBlocks); 15 and 16 are held by in-flight lanes (revision-gate, uses-external-credit)
                                                                    // 7: lane tangle-rule — the MODEL section carries IngestResult::tangleBlocks (after fnLocalScopes)
                                                                    // 8-10: reserved (M2 slot table 11-26: #752, #754, M2 C1 stages)
                                                                    // 11: lane deps-reread — each GRAPH dependency row carries its file's settled StatSig
                                                                    // 12: lane c1-record-first (RECORD-FIRST, #729) — a SECTIONED header: a
                                                                    //     table of {offset, length, digest} per section and a digest of the
                                                                    //     header itself, sections on 16 KiB boundaries, each verified the first
                                                                    //     time a run reads it (no whole-file checksum)
                                                                    // 6: lane theta11c — CrawlSkips gains the extensionless rows + count (θ11's grep population)
                                                                    // 5: lane m1b-tracked-dirs — CrawlSkips gains the untracked-build rows + count (TREE and MODEL)
                                                                    // 4: lane qd-tangle — SymRow's two pad bytes carry Symbol::steer and ::dispatchShare (3 is held by in-flight lanes)
                                                                    // 3: the GRAPH section carries Graph::provenSites (PROVEN-SITE-KEEPS-NAMESAKES)
                                                                    // 2: the MODEL section dropped its stored stat signature of the blob — the
                                                                    //    blob's identity is in this file's NAME, so that binding is structural
                                                                    //    and there is no field left to be wrong about it (see the note above).
                                                                    // 1: the `<cache>.snap` sidecar's layout.
// The header: magic u64, version u32, section count u32, producer u64, layout u64, options u64, write stamp u64, tree
// key u64, then per section {offset u64, length u64, digest u64}, then the header's own digest u64 over every byte
// before it. The first section starts at kSectionAlign, and every section on a multiple of it (the arm64 macOS page),
// so a later stage can map a section's rows in place.
inline constexpr std::size_t   kSectionCount = 4;                   // TREE, MODEL, MODEL-RICH, GRAPH, in this order in the file
inline constexpr std::size_t   kHeaderBytes  = 56 + kSectionCount * 24 + 8;
inline constexpr std::uint64_t kSectionAlign = 16384;
inline constexpr long long     kRacySlackNs = 2'000'000'000ll;      // FAT keeps 2 s timestamps; nothing coarser is in use

// Why the best fast path was not taken: one word on the snapshot-stats line.
// Reparsed names only why a stage this run BUILT was not stored (Session::unsavedWhy): the edit rule, recordsWhatItBuilt.
enum class Why : std::uint8_t
{
    Ok, Off, Absent, Version, Producer, Options, Checksum, NoSection, Racy, TreeMoved, GitMoved, Stale, Dep, Reparsed, Count
};
inline constexpr const char* kWhyNames[] = { "ok", "off", "absent", "version", "producer", "options", "checksum", "no-section", "racy",
                                             "tree-moved", "git-moved", "stale", "dep", "reparsed" };
static_assert( std::size( kWhyNames ) == std::size_t( Why::Count ), "every Why needs its name on the snapshot-stats line" );

// ── bytes out / bytes in ────────────────────────────────────────────────────────────────────────────────────────────
// Arrays are written as raw rows behind a u64 count; a row type must be trivially copyable with no padding byte, so the
// file's bytes are a function of the values alone (the determinism contract) and a read is one memcpy.
template <class T>
concept RawRow = std::is_trivially_copyable_v<T> && ( std::has_unique_object_representations_v<T> || std::is_floating_point_v<T> );   // a float row is its computed bit pattern

// ── a section's digest ──────────────────────────────────────────────────────────────────────────────────────────────
// Over fixed windows of kDigestWindow bytes from the section's first byte (the last one shorter), folded in order, then
// the length. A writer that streams a section computes it window by window as the bytes leave, and a reader recomputes
// it over the same windows the first time it reads the section (sectionIntact), so a run that never reads a section
// never pages it in.
inline constexpr std::size_t   kDigestWindow = std::size_t( 1 ) << 20;
inline constexpr std::uint64_t kDigestSeed   = 0x5345'4354'494f'4e31ull;   // "SECTION1"
inline std::uint64_t foldDigestWindow( std::uint64_t d, std::string_view window ) noexcept
{
    return hashutil::multiplyModulo64( d ^ depwatch::digest64( window ), 0x9e37'79b9'7f4a'7c15ull );
}
inline std::uint64_t finishDigest( std::uint64_t d, std::uint64_t length ) noexcept
{
    return hashutil::multiplyModulo64( d ^ length, 0xc2b2'ae3d'27d4'eb4full );
}
inline std::uint64_t sectionDigest( std::string_view section ) noexcept
{
    std::uint64_t d = kDigestSeed;
    for( std::size_t at = 0; at < section.size(); at += kDigestWindow )
    {
        d = foldDigestWindow( d, section.substr( at, kDigestWindow ) );
    }
    return finishDigest( d, section.size() );
}

// The snapshot's temp file while a run writes it: sections go out in file order as each is produced, so no section and
// no whole file is built in memory (STREAMED WRITE). `feed` holds at most one digest window; a feed of a window or more
// starting on a window boundary goes straight to the stream.
// The temp file's descriptor as a stream, owned from the line that opens it; a declined fdopen closes the descriptor
// (the temp holder still removes the name).
inline OwnedFile streamOf( pathguard::ExclTempFile& temp ) noexcept
{
    const int fd = temp.ok() ? temp.releaseFd() : -1;
    if( fd < 0 )
    {
        return OwnedFile();
    }
    OwnedFile stream( os::fdopen( fd, "wb" ) );
    if( !stream )
    {
        os::close( fd );
    }
    return stream;
}

struct SnapWriter
{
    pathguard::ExclTempFile temp;
    OwnedFile               out;                  // the temp file's stream: saveSnapshot closes it before the rename, else its destructor does
    std::uint64_t           at = 0;               // bytes written so far: the file offset of the next byte
    bool                    ok = true;
    // the section being streamed
    std::uint64_t sectionFrom = 0;
    std::uint64_t digest      = kDigestSeed;
    std::string   window;
    // the finished sections' table rows, and how many are finished (sections are written in order)
    std::uint64_t spans[ kSectionCount * 3 ] = {};
    std::size_t   finished = 0;

    explicit SnapWriter( pathguard::ExclTempFile t ) : temp( std::move( t ) ), out( streamOf( temp ) ) { ok = static_cast<bool>( out ); }
    SnapWriter( const SnapWriter& )            = delete;
    SnapWriter& operator=( const SnapWriter& ) = delete;

    void raw( const char* p, std::size_t n ) noexcept
    {
        ok = ok && std::fwrite( p, 1, n, out.file ) == n;
        at += n;
    }
    void zeros( std::uint64_t upTo ) noexcept
    {
        static constexpr char kZero[ 4096 ] = {};
        while( ok && at < upTo )
        {
            raw( kZero, std::size_t( std::min<std::uint64_t>( upTo - at, sizeof( kZero ) ) ) );
        }
    }
    void chunk( const char* p, std::size_t n ) noexcept
    {
        digest = foldDigestWindow( digest, std::string_view( p, n ) );
        raw( p, n );
    }
    void feed( const char* p, std::size_t n )
    {
        while( n != 0 )
        {
            if( window.empty() && n >= kDigestWindow )
            {
                chunk( p, kDigestWindow );
                p += kDigestWindow;
                n -= kDigestWindow;
                continue;
            }
            const std::size_t take = std::min( kDigestWindow - window.size(), n );
            window.append( p, take );
            p += take;
            n -= take;
            if( window.size() == kDigestWindow )
            {
                chunk( window.data(), window.size() );
                window.clear();
            }
        }
    }
    void beginSection() noexcept
    {
        zeros( ( at + kSectionAlign - 1 ) / kSectionAlign * kSectionAlign );
        sectionFrom = at;
        digest      = kDigestSeed;
    }
    void endSection()
    {
        if( !window.empty() )
        {
            chunk( window.data(), window.size() );
            window.clear();
        }
        std::uint64_t* const row = spans + 3 * finished++;
        row[ 0 ] = sectionFrom;
        row[ 1 ] = at - sectionFrom;
        row[ 2 ] = finishDigest( digest, at - sectionFrom );
    }
    // a section whose bytes are already in hand (a carried one, or the small TREE section)
    void section( std::string_view bytes )
    {
        beginSection();
        feed( bytes.data(), bytes.size() );
        endSection();
    }
};

struct Out
{
    std::string bytes;
    SnapWriter* sink = nullptr;   // set: the bytes stream to the snapshot's temp file instead of `bytes`
    // `n` rows as their object bytes: the one append every writer below goes through
    template <RawRow T> void put( const T* p, std::size_t n )
    {
        const char* const at = reinterpret_cast<const char*>( p );
        if( sink != nullptr )
        {
            sink->feed( at, n * sizeof( T ) );
        }
        else
        {
            bytes.append( at, n * sizeof( T ) );
        }
    }
    template <RawRow T> void pod( const T& v ) { put( &v, 1 ); }
    void u64( std::uint64_t v ) { pod( v ); }
    void u32( std::uint32_t v ) { pod( v ); }
    void u8( std::uint8_t v ) { pod( v ); }
    template <class Count, RawRow T> void counted( std::span<const T> all ) { pod( Count( all.size() ) ); put( all.data(), all.size() ); }
    void str( std::string_view s ) { counted<std::uint32_t, char>( s ); }
    template <RawRow T> void rows( const T* p, std::size_t n ) { counted<std::uint64_t, T>( { p, n } ); }
    template <RawRow T> void vec( const std::vector<T>& v ) { rows( v.data(), v.size() ); }
    // a counted family of records with no raw layout: the count, then `one( record )` for each
    template <class Range, class Fn> void each( const Range& records, Fn&& one )
    {
        pod( std::uint64_t( std::ranges::size( records ) ) );
        std::ranges::for_each( records, one );
    }
    void strs( const std::vector<std::string>& v ) { each( v, [ this ]( const std::string& s ) { str( s ); } ); }
};

// Every read is bounds-checked against the section; one failure latches `ok` false and every later read answers empty,
// so a reader checks once, at the end, and a short or misshapen section is refused whole.
struct In
{
    const char* p  = nullptr;
    const char* e  = nullptr;
    bool        ok = true;
    explicit In( std::string_view s ) noexcept : p( s.data() ), e( s.data() + s.size() ) {}
    const char* take( std::size_t n ) noexcept
    {
        if( !ok || !VALIDATE( std::size_t( e - p ) >= n, "warmsnap: a section ends inside a field" ) )
        {
            ok = false;
            return nullptr;
        }
        const char* const at = p;
        p += n;
        return at;
    }
    template <RawRow T> T pod() noexcept
    {
        T v{};
        if( const char* at = take( sizeof( T ) ) ) { std::memcpy( &v, at, sizeof( T ) ); }
        return v;
    }
    std::uint64_t u64() noexcept { return pod<std::uint64_t>(); }
    std::uint32_t u32() noexcept { return pod<std::uint32_t>(); }
    std::uint8_t  u8() noexcept { return pod<std::uint8_t>(); }
    std::string_view view() noexcept
    {
        const std::uint32_t n  = u32();
        const char* const   at = take( n );
        return at != nullptr ? std::string_view( at, n ) : std::string_view{};
    }
    std::string str() { return std::string( view() ); }
    // the row count of an array whose rows are `rowBytes` each: refused when the section cannot hold that many
    std::size_t count( std::size_t rowBytes ) noexcept
    {
        const std::uint64_t n = u64();
        if( !ok || !VALIDATE( n <= std::uint64_t( e - p ) / std::max<std::size_t>( rowBytes, 1 ), "warmsnap: an array claims more rows than its section holds" ) )
        {
            ok = false;
            return 0;
        }
        return std::size_t( n );
    }
    template <RawRow T> void vec( std::vector<T>& v )
    {
        const std::size_t n = count( sizeof( T ) );
        v.resize( n );
        if( const char* at = take( n * sizeof( T ) ); at != nullptr && n != 0 ) { std::memcpy( static_cast<void*>( v.data() ), at, n * sizeof( T ) ); }
    }
    std::size_t left() const noexcept { return std::size_t( e - p ); }   // bytes not yet read: no array holds more rows than that
    void strs( std::vector<std::string>& v )
    {
        const std::size_t n = count( sizeof( std::uint32_t ) );
        v.clear();
        if( n > left() ) { ok = false; return; }   // count() already held n to the bytes left: said again where the allocation is
        v.reserve( n );
        for( std::size_t i = 0; i < n && ok; ++i ) { v.emplace_back( view() ); }
    }
};

// A list of paths in walk or sorted order, front-coded: each is the bytes it shares with the one before it (a count) and
// its own tail. A crawl's paths repeat their directory, so the list stores about a quarter of its characters.
inline void writePaths( Out& o, std::size_t n, const auto& pathAt )
{
    o.u64( n );
    std::string_view prev;
    for( std::size_t i = 0; i < n; ++i )
    {
        const std::string_view path = pathAt( i );
        const std::size_t shared = std::min<std::size_t>( std::size_t( std::ranges::mismatch( prev, path ).in1 - prev.begin() ), 0xFFFFu );
        o.pod( std::uint16_t( shared ) );
        o.str( path.substr( shared ) );
        prev = path;
    }
}
inline void readPaths( In& in, std::vector<std::string>& paths )
{
    const std::size_t n = in.count( 6 );
    paths.clear();
    if( n > in.left() ) { in.ok = false; return; }   // count() already held n to the bytes left: said again where the allocation is
    paths.reserve( n );
    for( std::size_t i = 0; i < n && in.ok; ++i )
    {
        const std::size_t      shared = in.pod<std::uint16_t>();
        const std::string_view tail   = in.view();
        if( !VALIDATE( i == 0 ? shared == 0 : shared <= paths.back().size(), "warmsnap: a front-coded path shares more than the path before it holds" ) )
        {
            in.ok = false;
            return;
        }
        std::string path;
        path.reserve( shared + tail.size() );
        if( i != 0 ) { path.assign( paths.back(), 0, shared ); }
        path.append( tail );
        paths.push_back( std::move( path ) );
    }
}

// ── stat signatures ─────────────────────────────────────────────────────────────────────────────────────────────────
struct StatSig
{
    std::int64_t  size    = -1;   // all -1: the path could not be stat'd (which is itself a signature: it must still fail)
    std::int64_t  mtimeNs = -1;
    std::int64_t  ctimeNs = -1;
    std::uint64_t inode   = 0;
    std::uint64_t device  = 0;
    bool operator==( const StatSig& ) const noexcept = default;
};
static_assert( RawRow<StatSig> && sizeof( StatSig ) == 40, "StatSig is a raw 40 B row of the TREE section" );

inline StatSig statSig( const char* path, bool follow ) noexcept
{
    os::stat_t st;
    StatSig    sig;
    if( ( follow ? os::stat( path, &st ) : os::lstat( path, &st ) ) != 0 )
    {
        return sig;
    }
    sig.size    = std::int64_t( st.st_size );
    sig.mtimeNs = saturatingNanoseconds( os::st_mtim( st ) );
    sig.ctimeNs = saturatingNanoseconds( os::st_ctim( st ) );
    sig.inode   = std::uint64_t( st.st_ino );
    sig.device  = std::uint64_t( st.st_dev );
    return sig;
}

// One path the crawl looked at. `follow` 0: lstat (a directory, or a symlink's own entry); 1: stat (what a file entry
// resolves to — the object the crawl sized and the parse pool read).
struct WatchedPath
{
    std::string  path;
    std::uint8_t follow = 0;
};

// fn( i ) for every i in [0, n), on up to hardware_concurrency threads (one per 2 048 items), 256 items a claim; fn must touch
// only slot i and shared atomics (infra/parallelfor.h, the loop --quality-delta's file walk shares).
template <class Fn>
inline void parallelFor( std::size_t n, Fn&& fn )
{
    const std::size_t workers = std::min<std::size_t>( std::max<unsigned>( std::thread::hardware_concurrency(), 1u ), ( n + 2047 ) / 2048 );
    rw::parallelFor( n, workers, 256, fn );
}

// ── what the crawl hands over while it walks (ingest_crawl.h collectSources) ────────────────────────────────────────
struct TreeCapture
{
    std::vector<WatchedPath> watched;        // every directory (lstat) and every other entry (stat) the walk met, walk order
    std::vector<std::string> ignoredDirs;    // the directories pruned ONLY because git's answer listed them
    bool                     on     = false; // false: nobody is recording, and every call below is one test and a return
    bool                     usable = true;  // false: the walk hit something a replay cannot stand for (a memory stop, an unreadable level)
    bool                     readGitIndex = false;   // M1: the walk asked git what it tracks, so the INDEX is one of its inputs

    void unreplayable() noexcept { usable = false; }
    // M1: the tracked-build-dir probe ran (ingest_crawl.h CrawlNamePrune). Under --no-ignore no ignore probe ran, so without
    // this recordTree would leave the index unwatched and replay a crawl a `git add` had changed.
    void gitIndexRead() noexcept { readGitIndex = true; }
    // the root itself, through any link that names it
    void root( const std::string& path )
    {
        if( on ) { watched.push_back( { path, 1 } ); }
    }
    // One entry of a walked directory, twice when it is a link. A DIRECTORY entry is watched as itself (lstat, `follow` 0) and,
    // through a link — never entered, but probed for its sentinels — as what it names. Any OTHER entry is watched as what it
    // resolves to (stat, `follow` 1: the object the crawl sized and the parse pool read) and, when a link, as the link too.
    // `pathOf` is the walk's lazy full-path builder, called only when recording.
    template <class Entry, class PathOf> void entry( const Entry& dirent, PathOf&& pathOf, std::uint8_t follow )
    {
        if( !on ) { return; }
        std::error_code ec;
        watched.push_back( { pathOf(), follow } );
        if( dirent.is_symlink( ec ) ) { watched.push_back( { pathOf(), std::uint8_t( 1 - follow ) } ); }
    }
    // a directory pruned only by git's verdict: watched in depth, since that verdict depends on what is inside it
    template <class PathOf> void ignoredDir( bool prunedByIgnore, PathOf&& pathOf )
    {
        if( on && prunedByIgnore ) { ignoredDirs.push_back( pathOf() ); }
    }
};

// ── the crawl's answer, as stored ───────────────────────────────────────────────────────────────────────────────────
inline void writeSkipRows( Out& o, const std::vector<SkippedFile>& rows )
{
    o.each( rows, [ & ]( const SkippedFile& r ) { o.str( r.path ); o.u64( r.sizeBytes ); o.str( r.ext ); } );
}
inline void readSkipRows( In& in, std::vector<SkippedFile>& rows )
{
    const std::size_t n = in.count( 16 );
    rows.clear();
    if( n > in.left() ) { in.ok = false; return; }
    rows.reserve( n );
    for( std::size_t i = 0; i < n && in.ok; ++i )
    {
        SkippedFile r;
        r.path      = in.str();
        r.sizeBytes = in.u64();
        r.ext       = in.str();
        rows.push_back( std::move( r ) );
    }
}
inline void writeCrawlSkips( Out& o, const CrawlSkips& s )
{
    writeSkipRows( o, s.excluded );  writeSkipRows( o, s.unsupported );  writeSkipRows( o, s.prunedDirRows );  writeSkipRows( o, s.prunedPackageRows );
    writeSkipRows( o, s.ignored );   writeSkipRows( o, s.ignoredDirRows ); writeSkipRows( o, s.nestRefused );  writeSkipRows( o, s.extractPartial );
    writeSkipRows( o, s.escaped );   writeSkipRows( o, s.untrackedBuild );  writeSkipRows( o, s.extensionless );
    for( const std::uint64_t n : { s.excludedFiles, s.unsupportedFiles, s.excludedDirs, s.prunedDirs, s.prunedPackages, s.ignoredFiles, s.ignoredDirs,
                                   s.nestRefusedFiles, s.extractPartialFiles, s.escapedFiles, s.untrackedBuildFiles, s.extensionlessFiles } )
    {
        o.u64( n );
    }
    o.u8( std::uint8_t( s.ignoreMode ) );
    o.each( s.unindexedExts, [ & ]( const UnindexedExt& u ) { o.str( u.ext ); o.u64( u.files ); } );
}
inline void readCrawlSkips( In& in, CrawlSkips& s )
{
    readSkipRows( in, s.excluded );  readSkipRows( in, s.unsupported );  readSkipRows( in, s.prunedDirRows );  readSkipRows( in, s.prunedPackageRows );
    readSkipRows( in, s.ignored );   readSkipRows( in, s.ignoredDirRows ); readSkipRows( in, s.nestRefused );  readSkipRows( in, s.extractPartial );
    readSkipRows( in, s.escaped );   readSkipRows( in, s.untrackedBuild );  readSkipRows( in, s.extensionless );
    for( std::uint64_t* n : { &s.excludedFiles, &s.unsupportedFiles, &s.excludedDirs, &s.prunedDirs, &s.prunedPackages, &s.ignoredFiles, &s.ignoredDirs,
                              &s.nestRefusedFiles, &s.extractPartialFiles, &s.escapedFiles, &s.untrackedBuildFiles, &s.extensionlessFiles } )
    {
        *n = in.u64();
    }
    const std::uint8_t mode = in.u8();
    if( !VALIDATE( mode <= std::uint8_t( IgnoreMode::RootIgnored ), "warmsnap: an ignore mode this build does not know" ) ) { in.ok = false; }
    s.ignoreMode = IgnoreMode( mode );
    const std::size_t n = in.count( 12 );
    s.unindexedExts.clear();
    if( n > in.left() ) { in.ok = false; return; }
    s.unindexedExts.reserve( n );
    for( std::size_t i = 0; i < n && in.ok; ++i )
    {
        UnindexedExt u;
        u.ext   = in.str();
        u.files = in.u64();
        s.unindexedExts.push_back( std::move( u ) );
    }
}

// ── git's ignore answer: its inputs outside the walked tree ─────────────────────────────────────────────────────────
// `git ls-files --others --ignored --exclude-standard --directory` is a function of (1) the rule files, (2) the index
// (a tracked path is never "other"), (3) which untracked paths exist, and (4) git's configuration. (3) and the in-tree
// rule files are watched paths of the TREE section. This is the rest: every config file git says it read, HEAD (an
// includeIf may key on the branch), info/exclude, the excludes file, the index's signature — and the fact that the
// standard config files which do NOT exist still do not.
struct GitInputs
{
    std::vector<depwatch::Dep> files;       // Seam::WholeFile content digests and Seam::StatExists presence rows
    std::string                indexPath;   // "" when the root is under no git work tree
    StatSig                    indexSig;
    bool                       usable = true;
};

inline std::uint64_t answerOf( const depwatch::Dep& d )
{
    switch( d.seam )
    {
        case depwatch::Seam::WholeFile:
        {
            const std::optional<std::string> bytes = pathguard::readRegularFileNoFollow( d.path );
            return bytes ? depwatch::digest64( *bytes ) : depwatch::kAbsent;
        }
        case depwatch::Seam::StatExists:
        {
            os::stat_t st;
            return os::stat( d.path.c_str(), &st ) == 0 ? depwatch::kPresent : depwatch::kAbsent;
        }
        default:
        {
            return 0;   // no git input uses the other seams: an unknown row never matches
        }
    }
}

inline void watchContent( GitInputs& g, std::string path )
{
    depwatch::Dep d{ std::move( path ), depwatch::Seam::WholeFile, 0 };
    d.answer = answerOf( d );
    g.files.push_back( std::move( d ) );
}
// One shell child, on a recording run only: where the git directory is, and every configuration file git read with the
// excludes file it names. Anything unexpected makes the inputs unusable, and the TREE section is then not written.
inline GitInputs collectGitInputs( const std::string& rootReal )
{
    PROFILE_SCOPE_DESCRIBE( "warmsnap: git ignore inputs (one git child, recording runs only)" );
    GitInputs g;
    // the `.git` that bounds the root, exactly as ingest_crawl.h underGitRoot looks for it: absent at every level below
    std::string dir = rootReal;
    bool        underGit = false;
    for( ;; )
    {
        os::stat_t st;
        const bool here = os::stat( ( dir + "/.git" ).c_str(), &st ) == 0;
        g.files.push_back( { dir + "/.git", depwatch::Seam::StatExists, here ? depwatch::kPresent : depwatch::kAbsent } );
        const std::size_t slash = dir.find_last_of( '/' );
        if( here || slash == std::string::npos || slash == 0 )
        {
            underGit = here;
            break;
        }
        dir.resize( slash );
    }
    if( !underGit )
    {
        return g;   // no git child was started by the crawl either: the presence rows above are the whole input
    }
    const std::string cmd = gitCmd( " -C " ) + shSingleQuote( rootReal ) + " rev-parse --absolute-git-dir --git-common-dir 2>/dev/null && "
                          + gitCmd( " -C " ) + shSingleQuote( rootReal ) + " config --list --show-origin -z 2>/dev/null";
    // GIT-SPAWN-DIET-2: a cold one-shot --for records this twice (the snapshot's TREE section and the STAMP record); the
    // second reads the first's child (gitcallmemo.h — the git dir and the config do not move under a one-shot run).
    const gitcallmemo::Ran inputs = gitcallmemo::remembered( rootReal, cmd, [ &cmd ]
    {
        std::FILE* pipe = os::popen( cmd.c_str(), "r" );
        std::string listing;
        if( pipe != nullptr )
        {
            char chunk[ 8192 ];
            for( std::size_t n = std::fread( chunk, 1, sizeof( chunk ), pipe ); n > 0 && listing.size() < ( 4u << 20 ); n = std::fread( chunk, 1, sizeof( chunk ), pipe ) )
            {
                listing.append( chunk, n );
            }
        }
        return gitcallmemo::Ran { pipe != nullptr ? os::pclose( pipe ) : -1, std::move( listing ), true };
    } );
    const int          rc    = inputs.status;
    const std::string& bytes = inputs.out;
    if( rc != 0 || bytes.size() >= ( 4u << 20 ) )
    {
        g.usable = false;
        return g;
    }
    const std::size_t nl1 = bytes.find( '\n' );
    const std::size_t nl2 = nl1 == std::string::npos ? nl1 : bytes.find( '\n', nl1 + 1 );
    if( nl2 == std::string::npos )
    {
        g.usable = false;
        return g;
    }
    const std::string gitDir = bytes.substr( 0, nl1 );
    std::string       common = bytes.substr( nl1 + 1, nl2 - nl1 - 1 );
    if( common.empty() || common.front() != '/' )
    {
        common = rootReal + "/" + common;   // --git-common-dir answers relative to -C when it is not absolute
    }
    // config --list --show-origin -z: "<origin>\0<key>\n<value>\0" per entry; origin is "file:<path>" for a file
    std::string excludesFile;
    bool        excludesSet = false;
    for( std::size_t at = nl2 + 1; at < bytes.size(); )
    {
        const std::size_t originEnd = bytes.find( '\0', at );
        const std::size_t entryEnd  = originEnd == std::string::npos ? originEnd : bytes.find( '\0', originEnd + 1 );
        if( entryEnd == std::string::npos )
        {
            g.usable = false;
            return g;
        }
        const std::string_view origin( bytes.data() + at, originEnd - at );
        const std::string_view entry( bytes.data() + originEnd + 1, entryEnd - originEnd - 1 );
        if( origin.starts_with( "file:" ) )
        {
            std::string path( origin.substr( 5 ) );
            if( path.empty() || path.front() != '/' )
            {
                path.insert( 0, 1, '/' );   // rootReal + "/" + path, built in place
                path.insert( 0, rootReal );
            }
            if( std::ranges::none_of( g.files, [ & ]( const depwatch::Dep& d ) { return d.seam == depwatch::Seam::WholeFile && d.path == path; } ) )
            {
                watchContent( g, std::move( path ) );
            }
        }
        else if( !origin.starts_with( "command line:" ) )
        {
            g.usable = false;   // a blob: or standard-input origin: configuration this file cannot watch
            return g;
        }
        if( entry.starts_with( "core.excludesfile\n" ) )
        {
            excludesFile = std::string( entry.substr( entry.find( '\n' ) + 1 ) );
            excludesSet  = true;
        }
        at = entryEnd + 1;
    }
    const char* const home = std::getenv( "HOME" );
    const char* const xdg  = std::getenv( "XDG_CONFIG_HOME" );
    const std::string homeDir( home != nullptr ? home : "" );
    const std::string xdgDir = xdg != nullptr && *xdg != '\0' ? std::string( xdg ) : homeDir + "/.config";
    if( excludesSet )
    {
        if( excludesFile.starts_with( "~/" ) )
        {
            excludesFile = homeDir + excludesFile.substr( 1 );
        }
        if( excludesFile.empty() || excludesFile.front() != '/' )
        {
            g.usable = false;   // a relative or ~user excludes file: resolved by rules this file does not reproduce
            return g;
        }
        watchContent( g, std::move( excludesFile ) );
    }
    watchContent( g, xdgDir + "/git/ignore" );      // the default excludes file (read when core.excludesFile is unset; watched either way)
    watchContent( g, xdgDir + "/git/config" );      // the standard config files, present or not: one appearing is a change
    watchContent( g, homeDir + "/.gitconfig" );
    watchContent( g, "/etc/gitconfig" );
    if( const std::string git = os::which( "git" ); !git.empty() )
    {
        char real[ PATH_MAX ];
        if( os::realpath( git.c_str(), real ) != nullptr )
        {
            std::string prefix( real );
            for( int up = 0; up < 2 && prefix.find_last_of( '/' ) != std::string::npos; ++up ) { prefix.resize( prefix.find_last_of( '/' ) ); }
            watchContent( g, prefix + "/etc/gitconfig" );   // <prefix>/bin/git reads <prefix>/etc/gitconfig as its system file
        }
    }
    watchContent( g, gitDir + "/HEAD" );
    watchContent( g, common + "/config" );
    watchContent( g, gitDir + "/config.worktree" );
    watchContent( g, common + "/info/exclude" );
    g.indexPath = gitDir + "/index";
    g.indexSig  = statSig( g.indexPath.c_str(), true );
    return g;
}

// The directories and rule files under each directory git reported ignored as a WHOLE. git collapses a directory to one
// line both when a rule names it and when every file under it is ignored by file rules; the second kind stops being
// ignored when a new file appears deep inside, which moves only that inner directory's mtime. So every directory below
// is watched, and every `.gitignore` among them. `cap` bounds the cost: past it the tree is not recorded at all.
inline bool watchIgnoredSubtrees( const std::vector<std::string>& roots, std::size_t cap, std::vector<WatchedPath>& watched )
{
    PROFILE_SCOPE_DESCRIBE( "warmsnap: walk git-ignored subtrees (directories + .gitignore, recording runs only)" );
    namespace fs = std::filesystem;
    std::size_t added = 0;
    for( const std::string& root : roots )
    {
        std::error_code ec;
        for( fs::recursive_directory_iterator it( fs::path( root ), fs::directory_options::skip_permission_denied, ec ), end; !ec && it != end; it.increment( ec ) )
        {
            std::error_code tec;
            const bool      isDir = it->is_directory( tec ) && !it->is_symlink( tec );
            if( isDir )
            {
                watched.push_back( { os::program_path( it->path() ), 0 } );
            }
            else if( it->path().filename() == ".gitignore" )
            {
                watched.push_back( { os::program_path( it->path() ), 1 } );
            }
            else
            {
                continue;
            }
            if( ++added > cap )
            {
                return false;
            }
        }
        if( ec )
        {
            return false;   // a level that could not be read: what is under it is unknown, so nothing is recorded
        }
    }
    return true;
}
inline constexpr std::size_t kIgnoredSubtreeCap = 50'000;

// What the recording run's parse cache line said, replayed on a load so RIPWIRE_CACHE_STATS still describes the run.
struct BlobFacts
{
    // No stat signature of the blob. The snapshot's FILENAME carries the identity of the blob this model was assembled
    // from (warmsnap.h snapshotPath, ingest_cache.h cacheBlobIdentity), so "is this still the same blob" is not a
    // question a stored field can be wrong about: a rewritten or replaced blob resolves to a different name, or none.
    std::uint64_t cachedRecords = 0;
    std::uint64_t blobEntries   = 0;
    // One path per bridge-format document (pdf, docx, ...) in the tree: where the doc pass would find a cached extraction
    // of it. The model is recorded only when markitdown could not run and none of these existed, so every such document
    // extracted to nothing; it is served only while both are still true (bridgeDocsStillEmpty).
    std::vector<std::string> bridgeBlobs;
};

// ── the session: one per process, owned by main(), armed around the primary ingest ─────────────────────────────────
struct Session
{
    // identity of this run
    std::string   blobPath;             // the parse cache blob this snapshot is derived from; empty: the snapshot is off for this run
    std::string   path;                 // the snapshot itself, named by that blob's identity (snapshotPath); empty while no blob has one
    std::string   rootKey;              // quality::cacheRootKeyHex of this run's root: the field the sweep pins a family by
    std::uint64_t optionsKey = 0;
    long long     startNs    = 0;       // wall clock before the crawl: the racy rule's reference
    bool          ignoreTests = false;  // main() drops the test files' symbols, references and bindings before the graph is
                                        // built (--ignore-tests), so the GRAPH is of another model: it is part of the options key (viewKeyOf)
    bool          richView    = false;  // this run's ingest is the RICH one (captureValueUses): it reads MODEL-RICH and writes it
    // MULTIROOT-WARMSNAP (warmsnap_workspace.h): armed around ONE root's ingest inside a multi-root run. Such a session
    // replays or records that root's crawl and pins its tree key; the workspace session owns the file, the MODEL and the GRAPH.
    bool                     workspacePart = false;
    std::optional<BlobFacts> partFacts;      // that root's blob facts, when its model could be recorded (ingest.cpp recordableBlobFacts)
    std::uint64_t            partFiles = 0;  // the files that root's crawl holds

    // the file as read: mapped read-only (clean file-backed pages, never a heap copy), or read into `fileCopy` where the
    // platform refused the map
    const char*      fileMap   = nullptr;
    std::size_t      fileBytes = 0;
    std::string      fileCopy;
    bool             fileOk = false;
    std::uint64_t    fileTreeKey = 0;
    std::string_view treeSection, modelSection, richSection, graphSection;
    std::uint64_t    sectionDigestOf[ kSectionCount ] = {};   // the digest the header records for each section
    std::uint8_t     sectionState[ kSectionCount ]    = {};   // 0 not yet checked, 1 intact, 2 refused (sectionIntact)

    // the snapshot this run writes, streamed section by section (null until a section is recorded or the run saves)
    std::unique_ptr<SnapWriter> writer;
    bool modelFresh = false;   // this run streamed a MODEL section it built
    bool richFresh  = false;   // ...and a MODEL-RICH section
    bool graphFresh = false;   // ...and a GRAPH section

    // what this run did
    Why  why           = Why::Off;   // the FIRST guard that refused anything this run
    Why  graphWhy      = Why::Off;   // the guard that refused the GRAPH section (Ok: it was served)
    Why  modelWhy      = Why::Off;   // ...and the MODEL section
    Why  richWhy       = Why::Off;   // ...and the MODEL-RICH section (a rich run only: a lean run never reads it)
    Why  unsavedWhy    = Why::Ok;    // the FIRST reason a stage this run built was not stored for the next run (Ok: none)
    bool coldBlob      = false;      // the run opened with no blob to hit: whatever it parsed, it parsed for want of a record
    bool blobUnpublished = false;    // the run parsed and its blob write failed: the name on disk is another blob's, so nothing is recorded under it
    bool treeReplayed  = false;
    bool modelLoaded   = false;
    bool richLoaded    = false;      // a rich run spliced MODEL-RICH into the stored MODEL
    bool graphLoaded   = false;
    bool saved         = false;

    // what this run learned, to store
    TreeCapture   capture;
    bool          treeSectionFresh = false;   // capture was turned into treeOut
    std::string   treeOut;                    // the TREE section is small and known at the crawl; MODEL and GRAPH stream (writer)
    std::uint64_t treeKey      = 0;
    bool          treeKeyValid = false;       // false: some file's content is not pinned by a hash, so nothing keyed on it is stored or served

    bool on() const noexcept { return !blobPath.empty(); }
    // the FIRST reason sticks: `slot` takes `w` only while it still says Ok
    static void keepFirst( Why& slot, Why w ) noexcept
    {
        if( slot == Why::Ok ) { slot = w; }
    }
    void refuse( Why w ) noexcept { keepFirst( why, w ); }
    void unsaved( Why w ) noexcept { keepFirst( unsavedWhy, w ); }
    // Give the file back: the views into it are not read again. Before a rename over the same path (Windows refuses to
    // replace a mapped file) and when the run is done with the snapshot.
    void releaseFile() noexcept
    {
        treeSection = modelSection = richSection = graphSection = {};
        if( fileMap != nullptr )
        {
            os::file_unmap( fileMap, fileBytes );
        }
        fileMap   = nullptr;
        fileBytes = 0;
        std::string().swap( fileCopy );
    }
    Session() = default;
    ~Session() { releaseFile(); }
    Session( const Session& )            = delete;
    Session& operator=( const Session& ) = delete;
};

// RECORD-FIRST (#729 stage 2). Every run that parses also records: MODEL at the end of its ingest, GRAPH when its graph
// is built, so the next call is served, after an edit too (#794 covered only the run that opened with no blob). Each
// streams into the snapshot's temp file as it is produced (STREAMED WRITE), in file order; saveSnapshot then adds what
// is left, writes the header and renames. RIPWIRE_NO_RECORD_FIRST=1 is the kill switch: back to the edit rule below
// (a run that parsed records only when it opened with no blob).
inline bool recordFirst() noexcept { return std::getenv( "RIPWIRE_NO_RECORD_FIRST" ) == nullptr; }

// May a run that re-parsed store the MODEL and the GRAPH it built? The edit rule (ingest.cpp recordWarmModel,
// warmsnap_graph.h buildGraphRecorded): a run that parsed is, as a rule, the run after an edit, and the next edit
// refuses what it would pay to write. A run that opened with NO blob parsed for want of a record, not because a file
// changed, and the next run is on the same tree — so it stores. Without this, MEASURE-M5 (11-26, llvm-project) paid
// calls 2 and 3 as full 24-32 s builds before call 4 was served: call 1 is cold, and call 2 re-reads the few files the
// cold run left without a hash (ingest_parsepool.h: a binary-sniffed file), which counts as a re-parse too.
// RECORD-FIRST lifts the rule (recordFirst above): the run after an edit stores too, so the call after it is served.
inline bool recordsWhatItBuilt( const Session& s, std::size_t reparsedFiles ) noexcept
{
    return reparsedFiles == 0 || s.coldBlob || recordFirst();
}

// The gate both record sites share (ingest.cpp recordWarmModel, warmsnap_graph.h buildGraphRecorded): may what this run
// built be stored? A refusal says why on the stats line (unsavedWhy), except a memory stop, which has its own line.
inline bool mayStoreBuilt( Session& s, std::size_t reparsedFiles, bool memoryStopped ) noexcept
{
    if( memoryStopped )
    {
        return false;
    }
    if( !s.treeKeyValid )
    {
        s.unsaved( Why::Racy );   // keyWarmSnapshot found a file too young to pin
        return false;
    }
    if( !recordsWhatItBuilt( s, reparsedFiles ) )
    {
        s.unsaved( Why::Reparsed );
        return false;
    }
    return true;
}

inline thread_local Session* tlSession = nullptr;

class Armed
{
public:
    explicit Armed( Session* s ) noexcept { tlSession = s; }
    ~Armed() { tlSession = nullptr; }
    Armed( const Armed& )            = delete;
    Armed& operator=( const Armed& ) = delete;
};

// The header's build field: the ABI (six sizes and the byte order) and the BUILD KEY (buildkey.h). The producer identity
// beside it names the sources only, so without the key a dev build and a Release build of one tree served each other's
// stored floats — computed under -ffast-math with different inlining, and so not promised to be the same bits. A
// mismatch is refused as Why::Producer, with its disclose line ("a snapshot another build wrote is not read").
inline std::uint64_t layoutKey() noexcept
{
    const std::uint64_t parts[] = { sizeof( Symbol ), sizeof( IngestResult ), sizeof( std::string ), sizeof( void* ), sizeof( StatSig ),
                                    std::uint64_t( std::endian::native == std::endian::little ), depwatch::digest64( kBuildKey ) };
    return depwatch::digest64( std::string_view( reinterpret_cast<const char*>( parts ), sizeof( parts ) ) );
}

// What PATH decides for the stages, keyed by what it resolves to rather than by its spelling (CACHE-KEY, 2026-12-07: a
// venv `activate` or an agent harness that prepends its own directory missed the snapshot, 27 s instead of 8 s on a
// 66k-file tree, with the same git running). PATH picks two programs a stage starts: the git every crawl probe and the
// TREE's git inputs run (gitcmd.h gitProgram: `git` as the shell finds it, or on macOS the developer git behind the
// /usr/bin/git shim), and markitdown (docparse.h markitdownMayRun / runMarkitdown). Each is keyed as the file it resolves
// to, that file's realpath, and the realpath's stat signature, so a different git — another PATH entry, a `brew upgrade`
// in place — is another key, and a PATH that differs only in entries that resolve neither is the same key. Unset PATH is
// its own key (the shell then searches its own default path). markitdown's OUTPUT is also in the tree key
// (ingest.cpp keyWarmSnapshot keys each document's extracted text); keying its resolution here costs one lookup.
inline void keyPathPrograms( Out& o )
{
    o.u8( std::getenv( "PATH" ) == nullptr ? 1 : 0 );
    const std::string& git = gitProgram();
    o.str( git );
    const std::string gitFile = git == kGitProgramWord ? os::which( kGitProgramWord ) : os::developer_git();
    const std::string markitdown = os::which( "markitdown" );
    for( const std::string& file : { gitFile, markitdown } )
    {
        o.str( file );
        char real[ PATH_MAX ];
        const bool resolved = !file.empty() && os::realpath( file.c_str(), real ) != nullptr;
        o.str( resolved ? std::string_view( real ) : std::string_view{} );
        o.pod( resolved ? statSig( real, true ) : StatSig{} );
    }
}

// Every input of the crawl, the ingest and the resolver that is not a file's content: the options, both spellings of
// the root, and the environment those stages read. Environment: every RIPWIRE_* variable but the pure observers (so a
// test seam or a kill switch never meets a snapshot recorded without it), every GIT_* one but those only a commit, an
// editor, a pager, a prompt or a transport reads, the three that decide which configuration git reads, and the programs
// PATH resolves (keyPathPrograms). RIPWIRE_PARSE_THREADS is an observer: it picks the parse pool's worker count, and the
// model a run builds does not depend on it (test/snapdeterminismcheck.sh). RIPWIRE_DEV (cli.h: admits two experimental
// flags, which are options of their own), RIPWIRE_HOME and RIPWIRE_ROUTE_METER (helpdeadline.h: the hooks' log),
// RIPWIRE_MCP_TOKEN (main.cpp: the HTTP server's token) and RIPWIRE_MCP_TIMINGS (stderr timings) are read by no stage.
// NOT KEYED: the cwd and $PWD (CACHE-KEY). The spelling and its realpath already name the tree, and with an absolute
// spelling every section a run records is byte-identical from any cwd but the TREE's crawlRootPrefixes, which a replay
// recomputes for the process that reads it (ingest.cpp after replayTree; test/cacheidentitycheck.sh arm (K2)). The
// SPELLING stays keyed: the MODEL and the GRAPH carry root-spelled paths (the crawl's skip rows, the resolver's reads),
// and every verb prints root= as typed.
inline std::uint64_t optionsKeyOf( std::string_view rootDir, const std::vector<std::string>& excludes, std::size_t maxFileBytes,
                                   std::string_view excludeLabel, bool respectGitignore, std::uint32_t extractionStamp, bool wantConstructHits,
                                   bool crawlTreeAllTracked )
{
    Out o;
    o.str( rootDir );
    char real[ PATH_MAX ];
    o.str( os::realpath( std::string( rootDir.empty() ? std::string_view( "." ) : rootDir ).c_str(), real ) != nullptr ? real : "?" );
    o.strs( excludes );
    o.u64( maxFileBytes );
    o.str( excludeLabel );
    o.u8( respectGitignore ? 1 : 0 );
    o.u32( extractionStamp );
    o.u8( wantConstructHits ? 1 : 0 );
    o.u8( crawlTreeAllTracked ? 1 : 0 );   // M1: a materialized commit tree crawls build-output names the working tree may prune
    keyPathPrograms( o );
    static constexpr std::string_view kObservers[] = { "RIPWIRE_CACHE_STATS=", "RIPWIRE_SNAPSHOT_STATS=", "RIPWIRE_STATS=", "RIPWIRE_BIN=", "RIPWIRE_PROFILE",
                                                       "RIPWIRE_PARSE_THREADS=", "RIPWIRE_DEV=", "RIPWIRE_HOME=", "RIPWIRE_ROUTE_METER=",
                                                       "RIPWIRE_MCP_TOKEN=", "RIPWIRE_MCP_TIMINGS=", "RIPWIRE_WORKTREE_PRIOR=",
                                                       // git(1) "ENVIRONMENT VARIABLES": commits, editors, pagers, prompts and transports
                                                       "GIT_AUTHOR_", "GIT_COMMITTER_", "GIT_EDITOR=", "GIT_SEQUENCE_EDITOR=", "GIT_PAGER=",
                                                       "GIT_ASKPASS=", "GIT_TERMINAL_PROMPT=", "GIT_SSH=", "GIT_SSH_COMMAND=", "GIT_SSH_VARIANT=",
                                                       "GIT_MERGE_AUTOEDIT=", "GIT_MERGE_VERBOSITY=", "GIT_REFLOG_ACTION=", "GIT_PS1_" };
    static constexpr std::string_view kExact[]     = { "HOME=", "XDG_CONFIG_HOME=" };
    std::vector<std::string_view> read;
    for( char** env = os::environment(); env != nullptr && *env != nullptr; ++env )
    {
        const std::string_view var = *env;
        const bool observer = std::ranges::any_of( kObservers, [ & ]( std::string_view p ) { return var.starts_with( p ); } );
        const bool keyed    = var.starts_with( "RIPWIRE_" ) || var.starts_with( "GIT_" ) || std::ranges::any_of( kExact, [ & ]( std::string_view p ) { return var.starts_with( p ); } );
        if( keyed && !observer )
        {
            read.push_back( var );
        }
    }
    std::ranges::sort( read, rw::sortutil::svLess );   // the block's order is the parent shell's business (zsh and bash differ): the key is of the SET
    for( const std::string_view var : read )
    {
        o.str( var );
    }
    return depwatch::digest64( o.bytes );
}

// The options key of the VIEW the graph is built as, from the one parse the options key names.
//   * --ignore-tests, applied by main() between the model and the graph (filter.h applyIgnoreTests). The GRAPH section's own
//     guard is three counts (symbols, files, references): a test file that contributes bindings only — `let x: Foo;`,
//     `using namespace std;`, `extern int x;` — leaves all three equal, so a graph resolved from one view was served to the
//     other.
//   * NOT the verb class (OPENCLAW-SNAP, kVersion 19): the lean model is a projection of the rich one, stored as MODEL with
//     the rich-only rows in MODEL-RICH, so both classes share one snapshot (the note at the top of this file).
// Each view is its own configuration (its own name, its own eviction group). The flagless key is the options key itself.
inline std::uint64_t viewKeyOf( std::uint64_t optionsKey, bool ignoreTests )
{
    if( !ignoreTests )
    {
        return optionsKey;
    }
    Out o;
    o.u64( optionsKey );
    o.str( "--ignore-tests" );
    return depwatch::digest64( o.bytes );
}

// The eviction group: every snapshot of one root under one configuration. The blob identity is what varies inside it.
inline std::string snapshotFamilyPrefix( std::string_view rootKey, std::uint64_t optionsKey )
{
    return std::format( "ripwire-warmsnap-{}-{:016x}-", rootKey, optionsKey );
}

// Where this run's snapshot lives, resolved through the same shard-aware choke point every other cache family uses.
// The field order is the one every family shares, and the note at the top of this file says why each field is where
// it is.
inline std::string snapshotPath( std::string_view rootKey, std::uint64_t optionsKey, std::uint64_t blobIdentity )
{
    return quality::resolveCacheBlobPath( quality::cacheDirLadder(),
                                          std::format( "{}{:016x}.bin", snapshotFamilyPrefix( rootKey, optionsKey ), blobIdentity ) );
}

// CACHE-KEY: a run this snapshot served refreshes the snapshot file's mtime, so the cache-dir sweep, which dates a root's
// parse blob, snapshots and VERB-FS records by the newest of them (quality.h ServedGroupEviction), evicts the least
// recently USED root first, where it used to evict the least recently written one. Only the mtime: the bytes stay as
// read (test/warmsnapcheck.sh S9). Only the snapshot: the blob's mtime is the stat gate's racy-rule reference
// (ingest_cache.h loadCache), and a later one would let a same-granule edit through. One syscall, best-effort.
inline void refreshServedMtime( const Session& s ) noexcept
{
    if( s.path.empty() )
    {
        return;
    }
    std::error_code ec;
    std::filesystem::last_write_time( std::filesystem::path( s.path ), std::filesystem::file_time_type::clock::now(), ec );
}

// The header's own digest: every header byte before the digest field. The sections carry their own (sectionIntact).
inline std::uint64_t headerDigest( std::string_view file ) noexcept
{
    return depwatch::digest64( file.substr( 0, kHeaderBytes - 8 ) );   // a writer passes exactly those bytes
}

enum class Sec : std::uint8_t { Tree, Model, Rich, Graph };
inline std::string_view& sectionView( Session& s, Sec k ) noexcept
{
    switch( k )
    {
        case Sec::Tree:  return s.treeSection;
        case Sec::Model: return s.modelSection;
        case Sec::Rich:  return s.richSection;
        case Sec::Graph: return s.graphSection;
    }
    return s.graphSection;
}

// Verify section `k` against the digest the header recorded, the first time this run reads it; a section that fails is
// dropped (its view emptied), so the run builds what it would have served and the other sections stay usable.
inline bool sectionIntact( Session& s, Sec k ) noexcept
{
    const std::size_t i = std::size_t( k );
    if( s.sectionState[ i ] == 0 )
    {
        PROFILE_SCOPE_DESCRIBE( "warmsnap: verify a section's digest (first read)" );
        const bool intact = sectionDigest( sectionView( s, k ) ) == s.sectionDigestOf[ i ];
        s.sectionState[ i ] = intact ? 1 : 2;
        if( !VALIDATE( intact, "warmsnap: a section's digest does not match" ) )
        {
            DISCLOSE( Diagnostics::answerUnchanged, "a snapshot section whose digest fails is not read; the run builds that stage as without one" );
            sectionView( s, k ) = {};
        }
    }
    return s.sectionState[ i ] == 1;
}

// The fixed header as read: every field the reader checks, in file order (kHeaderBytes in all).
struct SnapHeader
{
    std::uint64_t magic = 0, producer = 0, layout = 0, options = 0, treeKey = 0, digest = 0;
    std::uint32_t version = 0, sections = 0;
    std::uint64_t span[ kSectionCount * 3 ] = {};   // per section: offset, length, digest
    bool          ok = false;                       // every field was there to read
};

inline SnapHeader readHeader( std::string_view file ) noexcept
{
    In         in{ file };
    SnapHeader h;
    h.magic    = in.u64();
    h.version  = in.u32();
    h.sections = in.u32();
    h.producer = in.u64();
    h.layout   = in.u64();
    h.options  = in.u64();
    in.u64();   // the write stamp: diagnostic
    h.treeKey = in.u64();
    for( std::uint64_t& v : h.span ) { v = in.u64(); }
    h.digest = in.u64();
    h.ok     = in.ok;
    return h;
}

// Why the header refuses the whole file, or Why::Ok: magic, format version, header digest, producer, options, in that
// order (the first failing check names the refusal).
inline Why headerVerdict( const SnapHeader& h, std::string_view file, std::uint64_t optionsKey )
{
    if( !VALIDATE( h.ok && h.magic == kMagic, "warmsnap: not a snapshot file" ) )
    {
        return Why::Checksum;
    }
    if( !VALIDATE( h.version == kVersion, "warmsnap: another format version" ) )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "a snapshot of another format version is not read; the run walks, decodes and resolves as without one" );
        return Why::Version;
    }
    if( !VALIDATE( h.sections == kSectionCount && h.digest == headerDigest( file ), "warmsnap: the header's digest does not match" ) )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "a snapshot whose header digest fails is not read; the run walks, decodes and resolves as without one" );
        return Why::Checksum;
    }
    if( !VALIDATE( h.producer == quality::producerIdentityHash() && h.layout == layoutKey(), "warmsnap: written by another build" ) )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "a snapshot another build wrote is not read; the run walks, decodes and resolves as without one" );
        return Why::Producer;
    }
    if( !VALIDATE( h.options == optionsKey, "warmsnap: recorded under other options" ) )
    {
        return Why::Options;
    }
    return Why::Ok;
}

// The file's bytes for the run: mapped (os::file_map), or read into `fileCopy` where mapping is refused. Empty with a
// refusal recorded when there is no file, it is shorter than a header, or it cannot be read.
inline std::string_view mapSnapshotFile( Session& s )
{
    std::optional<pathguard::RegularFileStream> opened = s.path.empty() ? std::nullopt : pathguard::openRegularFileNoFollow( s.path );
    if( !opened )
    {
        s.refuse( Why::Absent );
        return {};
    }
    if( !VALIDATE( opened->size >= kHeaderBytes && opened->size <= std::uint64_t( SIZE_MAX ), "warmsnap: shorter than a header" ) )
    {
        s.refuse( Why::Checksum );
        return {};
    }
    s.fileBytes = std::size_t( opened->size );
    s.fileMap   = os::file_map( opened->fd.get(), s.fileBytes );
    if( s.fileMap == nullptr && !pathguard::readAllFromFd( opened->fd.get(), s.fileCopy ) )
    {
        s.fileBytes = 0;
        s.refuse( Why::Absent );
        return {};
    }
    return s.fileMap != nullptr ? std::string_view( s.fileMap, s.fileBytes ) : std::string_view( s.fileCopy );
}

// Point each section's view at its bytes; false (the file refused) when the table names bytes past the end.
inline bool placeSections( Session& s, const SnapHeader& h, std::string_view file )
{
    for( std::size_t i = 0; i < kSectionCount; ++i )
    {
        const std::uint64_t off = h.span[ 3 * i ], len = h.span[ 3 * i + 1 ];
        if( !VALIDATE( off <= file.size() && len <= file.size() - off, "warmsnap: a section lies outside the file" ) )
        {
            return false;   // a truncated file: the header names bytes it no longer has
        }
        sectionView( s, Sec( i ) ) = file.substr( off, len );
        s.sectionDigestOf[ i ]     = h.span[ 3 * i + 2 ];
    }
    return true;
}

// Map and validate the snapshot at `s.path` (empty: this run's blob has no identity, so there is none to read).
// After this, `fileOk` says whether ANY section may be considered; each section is still checked on its first read.
inline void openSnapshot( Session& s )
{
    PROFILE_SCOPE_DESCRIBE( "warmsnap: map + validate the snapshot header" );
    s.why                       = Why::Ok;
    s.coldBlob                  = s.path.empty();   // ingest() names the snapshot after the blob's identity; no name: there is no blob to hit
    const std::string_view file = mapSnapshotFile( s );
    if( file.empty() )
    {
        return;
    }
    const SnapHeader h = readHeader( file );
    if( const Why refused = headerVerdict( h, file, s.optionsKey ); refused != Why::Ok )
    {
        s.refuse( refused );
        return;
    }
    if( !placeSections( s, h, file ) )
    {
        s.refuse( Why::Checksum );
        return;
    }
    s.fileTreeKey = h.treeKey;
    s.fileOk      = true;
}

// ── TREE: record ────────────────────────────────────────────────────────────────────────────────────────────────────
// Turn the walk's capture into the TREE section, or leave treeOut empty when the tree cannot be vouched for.
inline void recordTree( Session& s, const IngestResult& crawl, const std::string& rootReal, bool respectGitignore )
{
    PROFILE_SCOPE_DESCRIBE( "warmsnap: record the tree (stat every watched path)" );
    s.treeOut.clear();
    s.treeSectionFresh = false;
    if( !s.capture.usable || crawl.memoryStop.isSet() )
    {
        return;
    }
    std::vector<WatchedPath>& watched = s.capture.watched;
    if( !watchIgnoredSubtrees( s.capture.ignoredDirs, kIgnoredSubtreeCap, watched ) )
    {
        return;
    }
    std::vector<StatSig> sigs( watched.size() );
    std::atomic<bool>    racy{ false };
    const long long      racyFrom = s.startNs - kRacySlackNs;
    parallelFor( watched.size(), [ & ]( std::size_t i ) noexcept
    {
        sigs[ i ] = statSig( watched[ i ].path.c_str(), watched[ i ].follow != 0 );
        if( sigs[ i ].mtimeNs >= racyFrom || sigs[ i ].ctimeNs >= racyFrom )
        {
            racy.store( true, std::memory_order_relaxed );
        }
    } );
    if( racy.load() )
    {
        s.unsaved( Why::Racy );
        return;   // the racy rule: some signature is too young to tell a later same-granule change from no change
    }
    const GitInputs git = respectGitignore || s.capture.readGitIndex ? collectGitInputs( rootReal ) : GitInputs{};   // M1: see gitIndexRead
    if( !git.usable || ( !git.indexPath.empty() && ( git.indexSig.mtimeNs >= racyFrom || git.indexSig.ctimeNs >= racyFrom ) ) )
    {
        if( git.usable ) { s.unsaved( Why::Racy ); }   // an unusable git input is not a wait: no later run records either
        return;
    }
    Out o;
    writePaths( o, crawl.files.size(), [ & ]( std::size_t i ) -> std::string_view { return crawl.files[ i ]; } );
    o.str( crawl.crawlRoot );
    o.strs( crawl.crawlRootPrefixes );
    o.each( crawl.skippedOversize, [ & ]( const SkippedOversize& r ) { o.str( r.path ); o.u64( r.sizeBytes ); o.u64( r.limitBytes ); } );
    writeCrawlSkips( o, crawl.crawlSkips );
    writePaths( o, watched.size(), [ & ]( std::size_t i ) -> std::string_view { return watched[ i ].path; } );
    {
        std::vector<std::uint8_t> follow( watched.size() );
        std::ranges::transform( watched, follow.begin(), []( const WatchedPath& w ) { return w.follow; } );
        o.vec( follow );
    }
    o.vec( sigs );
    o.each( git.files, [ & ]( const depwatch::Dep& d ) { o.str( d.path ); o.u8( std::uint8_t( d.seam ) ); o.u64( d.answer ); } );
    o.str( git.indexPath );
    o.pod( git.indexSig );
    s.treeOut          = std::move( o.bytes );
    s.treeSectionFresh = true;
}

// ── TREE: replay ────────────────────────────────────────────────────────────────────────────────────────────────────
// True when every recorded signature and git input still matches; `out` then holds the crawl's answer.
inline bool replayTree( Session& s, IngestResult& out )
{
    PROFILE_SCOPE_DESCRIBE( "warmsnap: replay the crawl (stat every watched path, no directory read, no git child)" );
    if( s.fileOk && !sectionIntact( s, Sec::Tree ) )
    {
        s.refuse( Why::Checksum );
        return false;
    }
    if( !s.fileOk || s.treeSection.empty() )
    {
        s.refuse( s.fileOk ? Why::NoSection : s.why );
        return false;
    }
    In in{ s.treeSection };
    IngestResult got;
    readPaths( in, got.files );
    got.crawlRoot = in.str();
    in.strs( got.crawlRootPrefixes );   // read past, never served: they say where the RECORDING process stood (the caller recomputes them)
    const std::size_t oversize = in.count( 20 );
    if( oversize > in.left() )
    {
        s.refuse( Why::Checksum );
        return false;
    }
    got.skippedOversize.reserve( oversize );
    for( std::size_t i = 0; i < oversize && in.ok; ++i )
    {
        SkippedOversize r;
        r.path       = in.str();
        r.sizeBytes  = in.u64();
        r.limitBytes = in.u64();
        got.skippedOversize.push_back( std::move( r ) );
    }
    readCrawlSkips( in, got.crawlSkips );
    std::vector<std::string>  paths;
    std::vector<std::uint8_t> follow;
    std::vector<StatSig>      sigs;
    readPaths( in, paths );
    in.vec( follow );
    in.vec( sigs );
    const std::size_t watchedCount = paths.size();
    const std::size_t gitCount = in.count( 13 );
    std::vector<depwatch::Dep> gitFiles;
    if( gitCount > in.left() )
    {
        s.refuse( Why::Checksum );
        return false;
    }
    gitFiles.reserve( gitCount );
    for( std::size_t i = 0; i < gitCount && in.ok; ++i )
    {
        depwatch::Dep d;
        d.path   = in.str();
        d.seam   = depwatch::Seam( in.u8() );
        d.answer = in.u64();
        gitFiles.push_back( std::move( d ) );
    }
    const std::string indexPath = in.str();
    const StatSig     indexSig  = in.pod<StatSig>();
    if( !VALIDATE( in.ok && sigs.size() == watchedCount && follow.size() == watchedCount, "warmsnap: the TREE section does not parse" ) )
    {
        s.refuse( Why::Checksum );
        return false;
    }
    for( const depwatch::Dep& d : gitFiles )
    {
        if( answerOf( d ) != d.answer )
        {
            s.refuse( Why::GitMoved );
            return false;
        }
    }
    if( !indexPath.empty() && !( statSig( indexPath.c_str(), true ) == indexSig ) )
    {
        s.refuse( Why::GitMoved );
        return false;
    }
    std::atomic<bool> moved{ false };
    parallelFor( watchedCount, [ & ]( std::size_t i ) noexcept
    {
        if( !( statSig( paths[ i ].c_str(), follow[ i ] != 0 ) == sigs[ i ] ) )
        {
            moved.store( true, std::memory_order_relaxed );
        }
    } );
    if( moved.load() )
    {
        s.refuse( Why::TreeMoved );
        return false;
    }
    out.files             = std::move( got.files );
    out.crawlRoot         = std::move( got.crawlRoot );
    out.skippedOversize   = std::move( got.skippedOversize );
    out.crawlSkips        = std::move( got.crawlSkips );
    s.treeReplayed        = true;
    return true;
}

// ── the tree key ────────────────────────────────────────────────────────────────────────────────────────────────────
// `hashes[f]` is file f's content hash as the parse pool pinned it (0: not pinned). `extra` carries what the ingest read
// beside the parse cache: each document file's bytes digest and extracted text digest, in file order.
inline void setTreeKey( Session& s, const std::vector<std::string>& files, std::string_view rootDir, const std::vector<std::uint64_t>& hashes,
                        const std::vector<std::uint64_t>& extra, bool everyFilePinned )
{
    Out o;
    o.u64( files.size() );
    for( std::size_t f = 0; f < files.size(); ++f )
    {
        o.str( relForHash( files[ f ], rootDir ) );
        o.u64( hashes[ f ] );
    }
    o.vec( extra );
    s.treeKey      = depwatch::digest64( o.bytes );
    s.treeKeyValid = everyFilePinned;
}

// ── write ───────────────────────────────────────────────────────────────────────────────────────────────────────────
// Sections this run did not produce are carried over from the file it read, when that file is still the same tree's and
// the carried section passes its digest (a section carried unverified would be re-stamped with a fresh digest).
//
// `s.path` is named after the blob AS IT STANDS AT THE END OF THE INGEST (ingest() re-reads its identity once the parse
// pool has published it), so a run that re-parsed stores under the blob it left behind, not the one it opened — and
// the next run finds it. Empty means this run's blob has no identity to name a snapshot with: nothing is written.
//

inline bool sameTreeAsFile( const Session& s ) noexcept
{
    return s.fileOk && s.treeKeyValid && s.fileTreeKey == s.treeKey;
}

// The section `k` this run carries from the file it read: a replayed TREE, a MODEL, MODEL-RICH or GRAPH of the same tree.
// Empty: none.
inline std::string_view carriedSection( Session& s, Sec k ) noexcept
{
    if( k == Sec::Tree )
    {
        return s.treeSectionFresh ? std::string_view( s.treeOut ) : s.treeReplayed ? s.treeSection : std::string_view{};
    }
    return s.treeKeyValid && sameTreeAsFile( s ) && sectionIntact( s, k ) ? sectionView( s, k ) : std::string_view{};
}

// Open the temp file (once per run) and write every section before `k` in file order: carried, recorded, or empty.
inline bool writeSectionsBefore( Session& s, Sec k )
{
    if( !s.on() || s.path.empty() )
    {
        return false;
    }
    if( s.writer == nullptr )
    {
        s.writer = std::make_unique<SnapWriter>( pathguard::createExclTempFile( s.path + ".tmp.", "", 0666 ) );
        s.writer->zeros( kHeaderBytes );   // the header is written last, over these bytes
    }
    SnapWriter& w = *s.writer;
    while( w.ok && w.finished < std::size_t( k ) )
    {
        w.section( carriedSection( s, Sec( w.finished ) ) );
    }
    return w.ok && w.finished == std::size_t( k );
}

// Stream section `k` through `fill( Out& )`: the one way a MODEL or GRAPH section this run built reaches the file.
template <class Fn>
inline void recordSection( Session& s, Sec k, Fn&& fill )
{
    if( !writeSectionsBefore( s, k ) )
    {
        return;
    }
    Out o;
    o.sink = s.writer.get();
    s.writer->beginSection();
    fill( o );
    s.writer->endSection();
    ( k == Sec::Model ? s.modelFresh : k == Sec::Rich ? s.richFresh : s.graphFresh ) = true;
}

inline void saveSnapshot( Session& s )
{
    PROFILE_SCOPE_DESCRIBE( "warmsnap: finish the snapshot file (last sections, header, rename)" );
    if( !s.on() || s.path.empty() )
    {
        return;
    }
    // no section was recorded: write only when the TREE is news, and there is something to write at all
    if( s.writer == nullptr && ( ( sameTreeAsFile( s ) && !s.treeSectionFresh && carriedSection( s, Sec::Tree ).size() == s.treeSection.size() ) ||
                                 ( carriedSection( s, Sec::Tree ).empty() && carriedSection( s, Sec::Model ).empty() && carriedSection( s, Sec::Graph ).empty() ) ) )
    {
        return;   // the file on disk already says everything this run knows, or this run knows nothing worth a file
    }
    if( !writeSectionsBefore( s, Sec( kSectionCount ) ) )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "this run's answer is already computed; no replacement snapshot was published, so the next run reads the one already on disk, if any, as before" );
        s.writer.reset();   // the holder removes the temp
        return;
    }
    SnapWriter& w = *s.writer;
    Out h;
    h.u64( kMagic );
    h.u32( kVersion );
    h.u32( std::uint32_t( kSectionCount ) );
    h.u64( quality::producerIdentityHash() );
    h.u64( layoutKey() );
    h.u64( s.optionsKey );
    h.u64( std::uint64_t( s.startNs ) );
    h.u64( s.treeKeyValid ? s.treeKey : 0 );
    h.put( w.spans, std::size( w.spans ) );
    h.u64( headerDigest( h.bytes ) );   // over every byte so far: the digest field is the last
    ENSURES( h.bytes.size() == kHeaderBytes, "the header is the fixed size the reader parses" );
    const bool written = w.ok && std::fseek( w.out.file, 0, SEEK_SET ) == 0 && std::fwrite( h.bytes.data(), 1, h.bytes.size(), w.out.file ) == h.bytes.size();
    const bool closed  = w.out.close();
    s.releaseFile();   // every carried byte is in the temp now; Windows will not rename over a mapped file
    if( !written || !closed || !w.temp.commit( s.path ) )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "this run's answer is already computed; no replacement snapshot was published, so the next run reads the one already on disk, if any, as before" );
        s.writer.reset();
        return;
    }
    s.writer.reset();
    s.saved = true;
    // One snapshot per (root, configuration): the blob identity in the name moves on every rewrite of the blob, so an
    // edit loop would otherwise leave one orphan per edit, each the size of a stored model and graph. The file just
    // written is the one kept — another checkout's (another options key, see optionsKeyOf) is a different group and is
    // never touched, which is what keeps #334's thrash impossible here rather than merely unlikely.
    quality::evictOldCacheFamily( quality::cacheDirLadder(), snapshotFamilyPrefix( s.rootKey, s.optionsKey ), s.path, 1 );
}

}   // namespace rw::warmsnap
