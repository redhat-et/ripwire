#pragma once

// notestale.h — D7: has a field note's TARGET changed since the commit the note was written at?
//
// A note that outlived its code is worse than no note: an agent follows a stale instruction file over the code it
// contradicts most of the time (sweep A, D7). A provenance-stamped note (notes.h, 5-field shape) already records the
// HEAD sha it was written at, so the question has an exact answer: compare the target as it is NOW against the target
// as it was AT that sha. The answer is disclosed on the note — `stale="1" changed_since="<sha7>"` — and the note is
// still served in full: staleness is a reading aid, never a filter (a stale note can still be right; only the code
// decides).
//
// WHAT IS COMPARED, per target shape:
//   * a FILE target — the file's current bytes (the working tree, so an uncommitted edit counts) against the blob at
//     `<sha>:<path>`. Equal blob ids ⇒ unchanged.
//   * a SYMBOL target (canonical id `path::scope::name`, or a bare free-function name) — every current definition of
//     it ([sigStartByte, endByte) in the file on disk) must still occur VERBATIM in the file's blob at `<sha>`. A def
//     that merely moved inside its file is unchanged; an edit to the def's bytes, or to the file that leaves the def
//     alone, decides exactly as the reader would want (stale vs unchanged).
//   * a target file ABSENT from the tree at `<sha>` — stale (what the note describes did not exist yet in that form).
// NOT checked (no attribute — absent means "unchanged OR not checkable", which the legend reading says): a legacy
// 3-field note (no sha), a sha that is not a bare object name, a target matching nothing indexed (already reported
// dangling= by --notes), a bare name defined in more than one file, an unreadable current file, a binary/oversized
// old blob, and any run where git could not answer (not a checkout, the batch did not start).
//
// COST. Zero work, zero I/O when no note carries a sha (the inertness contract: byte-identical, no git). Otherwise one
// read of each target's current file and, for verdicts not already cached, ONE `git cat-file --batch` for the whole
// run (crossref::streamBlobs). The verdict is a pure function of (note sha, target, the target file's current blob
// id) — the sha's tree never changes — so it is cached under the per-user cache dir keyed by exactly that triple: a
// warm run whose target files are unchanged since the last run starts NO git child (RIPWIRE_STATS=1 git_spawns=,
// test/notestalecheck.sh). --no-cache reads and writes no record.

#include "notes.h"
#include "crossref.h"          // streamBlobs — the one `git cat-file --batch` of the run; isBlobSha — the object-name gate
#include "cachedir.h"          // cacheDirLadder — the per-user cache dir
#include "quality.h"           // cacheRootKeyHex / atomicWriteFile
#include "mcpindex.h"           // gitHeadMoveToken / statOf — the spawn-free ref-state token for "sha unknown" rows
#include "infra/gitblob.h"     // blobOid — git's blob id of the CURRENT bytes, computed without a git child

#include <algorithm>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace rw::notes
{

enum class StaleVerdict : std::uint8_t
{
    Unchecked,   // not comparable this run — no attribute
    Fresh,       // the target is what it was at the note's sha
    Stale,       // the target changed since the note's sha (or did not exist then)
};

// One note's comparable target, resolved against the current ingest.
struct StaleProbe
{
    std::size_t                                              note = 0;     // index into the caller's notes
    std::string                                              path;         // root-relative file the target lives in
    std::vector<std::pair<std::uint32_t, std::uint32_t>>     spans;        // current def byte spans; empty ⇒ a FILE target
    bool                                                     isSymbol = false;
    std::string                                              curOid;       // blob id of the file's current bytes
    std::string                                              key;          // cache key: sha \t target \t curOid
    StaleVerdict                                             verdict = StaleVerdict::Unchecked;
    bool                                                     open = false; // asked of git this run (the record had no row)
};

inline constexpr std::string_view kStaleCacheHeader = "# ripwire notestale v1: <sha>\\t<target>\\t<current blob id>\\t<0 fresh|1 stale|2 sha unknown here>";
inline constexpr std::size_t      kStaleCacheMaxRows = 4096;   // a blow-up guard: past it only this run's rows are kept

inline std::string staleCachePath( const std::string& root )
{
    return rw::cacheDirLadder() + "/ripwire-notestale-" + quality::cacheRootKeyHex( root ) + ".tsv";
}

// key → verdict rows, sorted by key (the file is written sorted, so a lower_bound finds a row)
using StaleCacheRows = std::vector<std::pair<std::string, StaleVerdict>>;

inline StaleCacheRows readStaleCache( const std::string& path )
{
    StaleCacheRows rows;
    std::ifstream  in( path, std::ios::binary );
    std::string    line;
    while( in && std::getline( in, line ) )
    {
        const std::size_t lastTab = line.rfind( '\t' );
        if( line.empty() || line[ 0 ] == '#' || lastTab == std::string::npos || lastTab + 2 != line.size() )
        {
            continue;   // a torn or foreign row is a miss, never a verdict
        }
        const char v = line[ lastTab + 1 ];
        if( v != '0' && v != '1' && v != '2' )
        {
            continue;
        }
        rows.emplace_back( line.substr( 0, lastTab ), v == '1' ? StaleVerdict::Stale : v == '2' ? StaleVerdict::Unchecked : StaleVerdict::Fresh );
    }
    std::sort( rows.begin(), rows.end() );
    return rows;
}

inline const StaleVerdict* findStaleRow( const StaleCacheRows& rows, const std::string& key )
{
    const auto it = std::lower_bound( rows.begin(), rows.end(), key, []( const auto& row, const std::string& k ) { return row.first < k; } );
    return ( it != rows.end() && it->first == key ) ? &it->second : nullptr;
}

inline void writeStaleCache( const std::string& path, StaleCacheRows rows, const StaleCacheRows& runRows )
{
    if( rows.size() + runRows.size() > kStaleCacheMaxRows )
    {
        rows.clear();
    }
    rows.insert( rows.end(), runRows.begin(), runRows.end() );
    std::sort( rows.begin(), rows.end() );
    rows.erase( std::unique( rows.begin(), rows.end(), []( const auto& a, const auto& b ) { return a.first == b.first; } ), rows.end() );
    std::string blob( kStaleCacheHeader );
    blob += '\n';
    for( const auto& [ key, verdict ] : rows )
    {
        blob += key;
        blob += verdict == StaleVerdict::Stale ? "\t1\n" : verdict == StaleVerdict::Unchecked ? "\t2\n" : "\t0\n";
    }
    if( !quality::atomicWriteFile( path, blob ) )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "notestale: the verdict record could not be written; the next run asks git again and answers the same" );
    }
}

inline bool readCurrentFile( const std::string& root, const std::string& rel, std::string& out )
{
    std::ifstream in( root + "/" + rel, std::ios::binary );
    if( !in )
    {
        return false;
    }
    out.assign( std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() );
    return !in.bad();
}

// The per-run counters RIPWIRE_STATS=1 prints (`ripwire: stats notestale …`): how much of the check ran, so a gate can
// pin that a warm run over unchanged files neither walks the symbols nor asks git.
struct StaleRunStats
{
    std::size_t probes       = 0;   // stamped notes with a comparable target
    std::size_t cacheHits    = 0;   // verdicts served from the record
    std::size_t symbolScans  = 0;   // symbols visited by the span walk (0 when every symbol target was a cache hit)
    std::size_t asked        = 0;   // object names handed to the one `git cat-file --batch`
};

// The stamped notes as probes — no symbol walk: a scoped target's path is its prefix, a path-shaped target is a file,
// a bare word is a free-function name whose file only the symbols can say.
inline std::vector<StaleProbe> stampedProbes( const std::vector<Note>& notes )
{
    std::vector<StaleProbe> probes;
    for( std::size_t i = 0; i < notes.size(); ++i )
    {
        const Note& n = notes[ i ];
        if( !crossref::isBlobSha( n.sha ) )
        {
            continue;   // legacy (unstamped) or a hand-edited sha that is not an object name: never handed to git
        }
        StaleProbe        p;
        const std::size_t sep = n.target.find( "::" );
        p.note     = i;
        p.isSymbol = sep != std::string::npos || !noteTargetIsPathShaped( n.target );
        p.path     = sep != std::string::npos ? n.target.substr( 0, sep ) : ( p.isSymbol ? std::string() : n.target );
        probes.push_back( std::move( p ) );
    }
    return probes;
}

// The span walk, for the symbol probes the record could not answer (`want`): ONE pass over the symbols, compared without
// building a string per symbol. A bare name defined in more than one file is not one comparison, so it gets no spans.
inline void collectStaleSpans( std::vector<StaleProbe*>& want, const std::vector<Note>& notes, const IngestResult& ing, const std::string& root,
                               StaleRunStats& stats )
{
    std::vector<std::uint8_t> multiFile( want.size(), 0 );
    for( const Symbol& s : ing.symbols )
    {
        ++stats.symbolScans;
        if( s.fileId >= ing.files.size() || s.endByte <= s.sigStartByte )
        {
            continue;
        }
        for( std::size_t w = 0; w < want.size(); ++w )
        {
            StaleProbe&        p      = *want[ w ];
            const std::string& t      = notes[ p.note ].target;
            const bool         scoped = t.find( "::" ) != std::string::npos;
            bool               hit    = false;
            if( scoped && t.size() > p.path.size() + 2 )
            {
                const std::string_view tail = std::string_view( t ).substr( p.path.size() + 2 );   // scope::name
                const std::size_t      last = tail.rfind( "::" );
                hit = last != std::string_view::npos && tail.substr( last + 2 ) == s.name && tail.substr( 0, last ) == s.scope
                   && relForHash( ing.files[ s.fileId ], root ) == p.path;
            }
            else if( !scoped && s.scope.empty() && s.name == t )
            {
                const std::string_view rel = relForHash( ing.files[ s.fileId ], root );
                multiFile[ w ] |= static_cast<std::uint8_t>( !p.path.empty() && p.path != rel );
                p.path = std::string( rel );
                hit    = true;
            }
            if( hit )
            {
                p.spans.emplace_back( s.sigStartByte, s.endByte );
            }
        }
    }
    for( std::size_t w = 0; w < want.size(); ++w )
    {
        if( multiFile[ w ] )
        {
            want[ w ]->spans.clear();
        }
    }
}

// A cheap, spawn-free token of the repository's ref state (mcpindex.h gitHeadMoveToken: HEAD, its branch ref, the reflog,
// packed-refs) plus FETCH_HEAD, which every fetch rewrites. It keys ONLY the "sha unknown here" rows: a commit that is
// absent today can arrive with the next fetch or pull, and that verdict must not outlive it. (A fetch in a linked
// worktree, whose FETCH_HEAD this does not read, is seen at that worktree's next HEAD move.)
inline std::string refStateToken( const std::string& root )
{
    std::uint64_t h = gitHeadMoveToken( root );
    const auto    st = mcpdetail::statOf( root + "/.git/FETCH_HEAD" );
    h ^= static_cast<std::uint64_t>( st.mtimeNs );
    h = hashutil::fnv1aMultiply( h );
    h ^= static_cast<std::uint64_t>( st.sizeBytes );
    h = hashutil::fnv1aMultiply( h );
    return std::format( "@{:016x}", h );
}

// THE ENTRY POINT: set Note::stale / Note::changedSince on every note whose target changed since its sha. Never
// removes or reorders a note. Order is cost order: the record first (one read of each target file, no symbol walk, no
// git), the span walk only for symbol targets the record could not answer, git only for what is still open.
inline void markStaleNotes( std::vector<Note>& notes, const IngestResult& ing, const std::string& root, bool useCache )
{
    if( root.empty() || std::none_of( notes.begin(), notes.end(), []( const Note& n ) { return crossref::isBlobSha( n.sha ); } ) )
    {
        return;   // the inert case: no stamped note, no I/O, no git
    }
    StaleRunStats           stats;
    std::vector<StaleProbe> probes = stampedProbes( notes );
    stats.probes = probes.size();

    HashMap<std::string, std::string> current;   // the current bytes of each target file, read once per path
    const std::string    cachePath = useCache ? staleCachePath( root ) : std::string();
    const StaleCacheRows cached    = useCache ? readStaleCache( cachePath ) : StaleCacheRows{};
    std::string          refToken;               // computed on the first "sha unknown" lookup only
    const auto refKey = [ & ]( const StaleProbe& p ) -> std::string
    {
        if( refToken.empty() )
        {
            refToken = refStateToken( root );
        }
        return p.key + "\t" + refToken;
    };
    // read the target file, key the probe, and try the record; true = the record answered
    const auto lookUp = [ & ]( StaleProbe& p ) -> bool
    {
        auto it = current.find( p.path );
        if( it == current.end() )
        {
            std::string bytes;
            if( !readCurrentFile( root, p.path, bytes ) )
            {
                return false;   // unreadable now: Unchecked
            }
            it = current.emplace( p.path, std::move( bytes ) ).first;
        }
        p.curOid = gitblob::blobOid( it->second );
        p.key    = notes[ p.note ].sha + "\t" + notes[ p.note ].target + "\t" + p.curOid;
        const StaleVerdict* v = findStaleRow( cached, p.key );
        if( v == nullptr && useCache )
        {
            v = findStaleRow( cached, refKey( p ) );
        }
        if( v != nullptr )
        {
            p.verdict = *v;
            ++stats.cacheHits;
        }
        return v != nullptr;
    };

    // A bare name's file is what the last span walk found, recorded as a "where" row (`W <sha> <target> <path>`): a hit on
    // that file's verdict row needs no walk. A def that left that file changed it, so the verdict row misses and the walk runs.
    const auto whereKey = [ & ]( const StaleProbe& p ) { return "W\t" + notes[ p.note ].sha + "\t" + notes[ p.note ].target + "\t"; };
    StaleCacheRows           whereRows;
    std::vector<StaleProbe*> needSpans;
    for( StaleProbe& p : probes )
    {
        const bool bare = p.isSymbol && p.path.empty();
        if( bare && useCache )
        {
            const std::string prefix = whereKey( p );
            const auto it = std::lower_bound( cached.begin(), cached.end(), prefix, []( const auto& row, const std::string& k ) { return row.first < k; } );
            if( it != cached.end() && it->first.starts_with( prefix ) )
            {
                p.path = it->first.substr( prefix.size() );
            }
        }
        if( ( p.path.empty() || !lookUp( p ) ) && p.isSymbol )
        {
            if( bare )
            {
                p.path.clear();   // the walk decides the file afresh
                p.curOid.clear();
            }
            needSpans.push_back( &p );   // a bare name (file unknown yet) or a symbol the record could not answer
        }
    }
    if( !needSpans.empty() )
    {
        collectStaleSpans( needSpans, notes, ing, root, stats );
        for( StaleProbe* p : needSpans )
        {
            if( p->curOid.empty() && !p->spans.empty() )
            {
                (void)lookUp( *p );   // a bare name's file is known now
                whereRows.emplace_back( whereKey( *p ) + p->path, StaleVerdict::Fresh );
            }
        }
    }

    std::vector<std::string> ask;   // `<sha>:<path>` object names still open
    for( StaleProbe& p : probes )
    {
        const bool answered = findStaleRow( cached, p.key ) != nullptr || ( useCache && !refToken.empty() && findStaleRow( cached, refKey( p ) ) != nullptr );
        p.open = !p.curOid.empty() && !answered && ( !p.isSymbol || !p.spans.empty() );
        if( p.open )
        {
            ask.push_back( notes[ p.note ].sha + ":" + p.path );
        }
    }
    stats.asked = ask.size();

    if( !ask.empty() )
    {
        std::sort( ask.begin(), ask.end() );
        ask.erase( std::unique( ask.begin(), ask.end() ), ask.end() );
        HashMap<std::string, std::string> old;   // object name → the blob's bytes at that sha (text blobs only)
        crossref::StreamBlobStats         st;
        crossref::streamBlobs( root, ask, [ & ]( const std::string& name, std::string_view bytes, bool isText )
        {
            if( isText )
            {
                old[ name ] = std::string( bytes );
            }
        }, &st );
        if( st.startFailed )
        {
            DISCLOSE( Diagnostics::answerUnchanged, "notestale: git could not answer; the notes are served without a stale= reading (absent = not checked)" );
        }
        const auto missing = [ & ]( const std::string& name ) { return std::find( st.missingShas.begin(), st.missingShas.end(), name ) != st.missingShas.end(); };
        // the batch answers in full only when it started and ran to its end; otherwise a name it never reached is no verdict
        const bool answered = !st.startFailed && !st.endedEarly;

        StaleCacheRows runRows;
        for( StaleProbe& p : probes )
        {
            if( !p.open )
            {
                continue;
            }
            const std::string name = notes[ p.note ].sha + ":" + p.path;
            const auto        it   = old.find( name );
            if( it == old.end() )
            {
                // Not a text blob at the sha. "Missing" is a path absent from a commit this clone HAS (stale: what the note
                // describes did not exist there), or a commit this clone does not have (a note from an unfetched branch).
                // Telling the two apart costs one `rev-parse --verify` per distinct sha — asked only here (a rare shape),
                // and recorded either way (2 = sha unknown here), so a warm run asks nothing. Not in the blob batch: a
                // commit object there is a non-blob whose payload streamBlobs does not consume. Binary/oversized: no verdict.
                if( answered && missing( name ) )
                {
                    const std::string& sha  = notes[ p.note ].sha;
                    const bool         have = !quality::gitOneLine( root, "rev-parse -q --verify " + sha + "^{commit}" ).empty();
                    p.verdict = have ? StaleVerdict::Stale : StaleVerdict::Unchecked;
                    runRows.emplace_back( have ? p.key : refKey( p ), p.verdict );   // "unknown here" is keyed by the ref state
                }
                continue;
            }
            const std::string& was = it->second;
            if( gitblob::blobOid( was ) == p.curOid )
            {
                p.verdict = StaleVerdict::Fresh;
            }
            else if( !p.isSymbol )
            {
                p.verdict = StaleVerdict::Stale;
            }
            else
            {
                const std::string& now = current.find( p.path )->second;
                const bool allKept = std::all_of( p.spans.begin(), p.spans.end(), [ & ]( const auto& span )
                {
                    return span.second <= now.size() && was.find( std::string_view( now ).substr( span.first, span.second - span.first ) ) != std::string::npos;
                } );
                p.verdict = allKept ? StaleVerdict::Fresh : StaleVerdict::Stale;
            }
            runRows.emplace_back( p.key, p.verdict );
        }

        whereRows.insert( whereRows.end(), runRows.begin(), runRows.end() );
    }
    if( useCache && !whereRows.empty() )
    {
        writeStaleCache( cachePath, cached, whereRows );   // this run's where rows and verdicts
    }

    if( std::getenv( "RIPWIRE_STATS" ) != nullptr )
    {
        rw::emitTo( stderr, "ripwire: stats notestale probes={} cache_hits={} symbol_scans={} asked={}\n", stats.probes, stats.cacheHits, stats.symbolScans,
                    stats.asked );
    }
    for( const StaleProbe& p : probes )
    {
        if( p.verdict == StaleVerdict::Stale )
        {
            notes[ p.note ].stale        = true;
            notes[ p.note ].changedSince = shortSha( notes[ p.note ].sha );
        }
    }
}

// The NoteIndex form (the retrieval surfaces: the map, --for, --expand): the index's notes are already sorted and
// indexed by target, and marking never moves one, so byTarget stays valid.
inline void markStaleNotes( NoteIndex& idx, const IngestResult& ing, bool useCache )
{
    markStaleNotes( idx.notes, ing, idx.root, useCache );
}

// loadNoteIndex + markStaleNotes in one call — the MCP verbs' spelling (each holds its own ingest).
inline NoteIndex loadMarkedNoteIndex( const std::string& root, const IngestResult& ing, bool useCache = true )
{
    NoteIndex idx = loadNoteIndex( root );
    if( !idx.empty() )
    {
        markStaleNotes( idx, ing, useCache );
    }
    return idx;
}

}   // namespace rw::notes
