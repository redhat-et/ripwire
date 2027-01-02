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
// A BARE NAME'S FILE (CodeRabbit #1018 [15]). Only the symbols can say which file defines a bare name, and whether only
// one does, so its file is recorded as a "where" row keyed on a TREE WITNESS: the warm snapshot's tree key (every
// crawled file's path and content hash) with its options key (main.cpp notesTreeWitness). The same witness means the
// same symbol table, so the recorded file, or the recorded "no single file", still holds, and the run walks no symbol.
// A changed tree misses and walks once. A run with no witness and a record to keep (no warm snapshot: the MCP verbs,
// RIPWIRE_NO_WARMSNAP, --max-memory, a racy file) leaves a bare name UNCHECKED rather than walk on every call; --no-cache
// keeps no record and checks from scratch, as it always did.
//
// COST. Zero work, zero I/O when no note carries a sha (the inertness contract: byte-identical, no git). Otherwise one
// read of each target's current file and, for verdicts not already cached, ONE `git cat-file --batch` for the whole
// run (crossref::streamBlobs). The verdict is a pure function of (note sha, target, the target file's current blob
// id) — the sha's tree never changes — so it is cached under the per-user cache dir keyed by exactly that triple: a
// warm run whose target files are unchanged since the last run starts NO git child (RIPWIRE_STATS=1 git_spawns=,
// test/notestalecheck.sh). --no-cache reads and writes no record.
//
// PARTIAL CLONE. The old blob of a changed file is the one a `--filter=blob:none` clone lacks, and the batch must not be asked
// for it: before git 2.45 git parses every object of the promisor pack and dies (gitmine.h PARTIAL CLONE), so no verdict was
// recorded and every run paid the scan again; from 2.45 git answers "missing", which reads as "the path did not exist at the
// sha", a wrong stale=. There each open note first asks for the blob's NAME (askOldBlobName: trees only, no scan, no fetch).
// The name settles a file target. A symbol target in a changed file needs the bytes, so it stays Unchecked.

#include "notes.h"
#include "crossref.h"          // streamBlobs — the one `git cat-file --batch` of the run; isBlobSha — the object-name gate
#include "cachedir.h"          // cacheDirLadder — the per-user cache dir
#include "quality.h"           // cacheRootKeyHex / atomicWriteFile
#include "gitmine.h"           // gitIsPartialClone / gitCommandLines
#include "mcpindex.h"           // gitHeadMoveToken / statOf — the spawn-free ref-state token for "sha unknown" rows
#include "infra/gitblob.h"     // blobOid — git's blob id of the CURRENT bytes, computed without a git child
#include "infra/sortutil.h"    // lowerBound — the house ordered search (searchcallcheck)
#include "pathguard.h"         // readWholeBeneathNoFollow — the no-follow, non-blocking, capped read of a noted path

#include <algorithm>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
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
    std::string                                              key;          // cache key: sha \t target \t path \t curOid
    StaleVerdict                                             verdict = StaleVerdict::Unchecked;
    bool                                                     open = false; // asked of git this run (the record had no row)
};

inline constexpr std::string_view kStaleCacheHeader = "# ripwire notestale v4: <sha>\\t<target>\\t<path>\\t<current blob id>\\t<0 fresh|1 stale|2 sha unknown here>";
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
    if( !std::getline( in, line ) || line != kStaleCacheHeader )
    {
        // another version's record: unknown, every note is checked afresh (v2 where rows carry no tree witness; a v3 row can say
        // stale of a blob a partial clone only lacked)
        return rows;
    }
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
    const auto it = sortutil::lowerBound( rows.begin(), rows.end(), key, []( const auto& row, const std::string& k ) { return row.first < k; } );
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

// A noted path comes from a committed notes file, so it is untrusted: read it root-anchored, never through a symlink, never
// blocking (a FIFO or device is refused at the open), and never past kMaxBlobBytes (an old blob that large gets no verdict
// either). False = not checked.
inline bool readCurrentFile( const std::string& root, const std::string& rel, std::string& out )
{
    const std::string abs = root.ends_with( '/' ) ? root + rel : root + "/" + rel;
    return rw::pathguard::readWholeBeneathNoFollow( root, abs, out, crossref::kMaxBlobBytes );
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
// worktree, whose FETCH_HEAD and packs this does not read, is seen at that worktree's next HEAD move.) The pack directory is
// folded in for a partial clone: reading an old version (`git show <sha>:<path>`) downloads its blob as a new pack and moves no ref.
inline std::string refStateToken( const std::string& root )
{
    std::string top = root;   // the analysis root may be a directory below the checkout's
    for( int up = 0; up < 64 && mcpdetail::statOf( top + "/.git" ).mtimeNs == -1; ++up )
    {
        top += "/..";
    }
    std::uint64_t h = gitHeadMoveToken( top );
    for( const char* const file : { "/.git/FETCH_HEAD", "/.git/objects/pack" } )
    {
        const auto st = mcpdetail::statOf( top + file );
        h ^= static_cast<std::uint64_t>( st.mtimeNs );
        h = hashutil::fnv1aMultiply( h );
        h ^= static_cast<std::uint64_t>( st.sizeBytes );
        h = hashutil::fnv1aMultiply( h );
    }
    return std::format( "@{:016x}", h );
}

// The verdict for a probe whose blob at the sha was read: equal blob ids ⇒ fresh; a changed file target ⇒ stale; a
// changed file holding a symbol target ⇒ fresh iff every current def still occurs verbatim in the old blob.
inline StaleVerdict compareWithOld( const StaleProbe& p, std::string_view was, std::string_view now )
{
    if( gitblob::blobOid( was ) == p.curOid )
    {
        return StaleVerdict::Fresh;
    }
    if( !p.isSymbol )
    {
        return StaleVerdict::Stale;
    }
    const bool allKept = std::all_of( p.spans.begin(), p.spans.end(), [ & ]( const auto& span )
    {
        return span.second <= now.size() && was.find( now.substr( span.first, span.second - span.first ) ) != std::string_view::npos;
    } );
    return allKept ? StaleVerdict::Fresh : StaleVerdict::Stale;
}

// How one markStaleNotes run may use the record: `on` false = --no-cache (no record read or written, a bare name walked
// as before); `treeWitness` = what proves a bare name's file (the header's A BARE NAME'S FILE), empty when nothing does.
struct StaleRecordUse
{
    bool        on;
    std::string treeWitness;
};

// One markStaleNotes run: the record, the current file bytes, and the counters, shared by its three phases. Order is cost
// order — the record first (one read of each target file, no symbol walk, no git), the span walk only for symbol targets
// the record could not answer, git only for what is still open.
class StaleRun
{
public:
    StaleRun( std::vector<Note>& notes, const std::string& root, StaleRecordUse use )
        : notes( notes ), root( root ), useCache( use.on ), treeWitness( std::move( use.treeWitness ) ),
          cachePath( useCache ? staleCachePath( root ) : std::string() ),
          cached( useCache ? readStaleCache( cachePath ) : StaleCacheRows{} )
    {
    }

    void run( const IngestResult& ing )
    {
        probes       = stampedProbes( notes );
        stats.probes = probes.size();
        std::vector<StaleProbe*> needSpans;
        for( StaleProbe& p : probes )
        {
            if( !answerFromRecord( p ) && p.isSymbol )
            {
                needSpans.push_back( &p );   // a bare name (file unknown yet) or a symbol the record could not answer
            }
        }
        locateBySpans( needSpans, ing );
        askGit();
        if( useCache && !newRows.empty() )
        {
            writeStaleCache( cachePath, withoutSupersededWhere(), newRows );
        }
        if( std::getenv( "RIPWIRE_STATS" ) != nullptr )
        {
            rw::emitTo( stderr, "ripwire: stats notestale probes={} cache_hits={} symbol_scans={} asked={}\n", stats.probes, stats.cacheHits,
                        stats.symbolScans, stats.asked );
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

private:
    std::vector<Note>&                notes;
    const std::string&                root;
    const bool                        useCache;
    const std::string                 treeWitness;   // empty: this run cannot prove a bare name's file (notesTreeWitness)
    const std::string                 cachePath;
    const StaleCacheRows              cached;
    std::vector<StaleProbe>           probes;
    HashMap<std::string, std::string> current;    // the current bytes of each target file, read once per path
    std::string                       refToken;   // computed on the first "sha unknown" lookup only
    StaleCacheRows                    newRows;    // this run's verdict and where rows, for the record
    StaleRunStats                     stats;

    // "sha unknown here" rows carry the ref-state token: a fetch or pull that brings the commit re-asks
    std::string refKey( const StaleProbe& p )
    {
        if( refToken.empty() )
        {
            refToken = refStateToken( root );
        }
        return p.key + "\t" + refToken;
    }

    // A bare name's file is what the last span walk found under this tree witness, recorded as a "where" row
    // (`W <sha> <target> <witness> <path>`); an empty path records that no single file defines it (none, or more than
    // one). A row of another witness never matches, and writing this run's drops the older ones for the same note.
    std::string whereKey( const StaleProbe& p ) const
    {
        return "W\t" + notes[ p.note ].sha + "\t" + notes[ p.note ].target + "\t" + treeWitness + "\t";
    }

    bool isBareName( const StaleProbe& p ) const { return p.isSymbol && notes[ p.note ].target.find( "::" ) == std::string::npos; }

    // the recorded file; "" = recorded as no single file; nullopt = nothing recorded under this witness
    std::optional<std::string> recordedWhere( const StaleProbe& p ) const
    {
        const std::string prefix = whereKey( p );
        const auto it = sortutil::lowerBound( cached.begin(), cached.end(), prefix, []( const auto& row, const std::string& k ) { return row.first < k; } );
        if( it == cached.end() || !it->first.starts_with( prefix ) )
        {
            return std::nullopt;
        }
        return it->first.substr( prefix.size() );
    }

    // `W <sha> <target>\t` of a where row: the note it answers, whatever the witness. A row cut short of its target's tab (a
    // damaged record) keys as itself, which no well-formed row's key equals.
    static std::string whereNoteKey( const std::string& whereRow )
    {
        const std::size_t shaEnd = whereRow.find( '\t', 2 );
        if( shaEnd == std::string::npos )
        {
            return whereRow;
        }
        const std::size_t targetEnd = whereRow.find( '\t', shaEnd + 1 );
        return targetEnd == std::string::npos ? whereRow : whereRow.substr( 0, targetEnd + 1 );
    }

    // The record minus the where rows this run replaces: a note's file under an older witness is never read again.
    StaleCacheRows withoutSupersededWhere() const
    {
        HashSet<std::string> replaced;
        for( const auto& row : newRows )
        {
            if( row.first.starts_with( "W\t" ) )
            {
                replaced.insert( whereNoteKey( row.first ) );
            }
        }
        StaleCacheRows kept;
        for( const auto& row : cached )
        {
            const bool superseded = row.first.starts_with( "W\t" ) && replaced.contains( whereNoteKey( row.first ) );
            if( !superseded )
            {
                kept.push_back( row );
            }
        }
        return kept;
    }

    // read the target file and key the probe; false = unreadable now (Unchecked)
    bool keyProbe( StaleProbe& p )
    {
        auto it = current.find( p.path );
        if( it == current.end() )
        {
            std::string bytes;
            if( !readCurrentFile( root, p.path, bytes ) )
            {
                return false;
            }
            it = current.emplace( p.path, std::move( bytes ) ).first;
        }
        p.curOid = gitblob::blobOid( it->second );
        p.key    = notes[ p.note ].sha + "\t" + notes[ p.note ].target + "\t" + p.path + "\t" + p.curOid;
        return true;
    }

    const StaleVerdict* recordedVerdict( StaleProbe& p )
    {
        const StaleVerdict* v = findStaleRow( cached, p.key );
        return ( v == nullptr && useCache ) ? findStaleRow( cached, refKey( p ) ) : v;
    }

    // A bare name with a record to keep: the witness's where row, or Unchecked when there is no witness. True = answered.
    bool answerBareFromRecord( StaleProbe& p )
    {
        if( treeWitness.empty() )
        {
            return true;   // no witness: Unchecked, never a walk on every call
        }
        const std::optional<std::string> where = recordedWhere( p );
        if( where && where->empty() )
        {
            ++stats.cacheHits;
            return true;   // recorded under this witness: no single file defines it (Unchecked)
        }
        p.path = where.value_or( std::string() );
        return false;
    }

    // true = the record answered this probe
    bool answerFromRecord( StaleProbe& p )
    {
        const bool bare = p.isSymbol && p.path.empty();
        if( bare && useCache && answerBareFromRecord( p ) )
        {
            return true;
        }
        const StaleVerdict* v = ( !p.path.empty() && keyProbe( p ) ) ? recordedVerdict( p ) : nullptr;
        if( v != nullptr )
        {
            p.verdict = *v;
            ++stats.cacheHits;
            p.curOid.clear();   // answered: never open (a recorded "sha unknown" is Unchecked, and must not be re-asked)
            return true;
        }
        if( bare )
        {
            p.path.clear();   // the walk decides the file afresh
            p.curOid.clear();
        }
        return false;
    }

    void locateBySpans( std::vector<StaleProbe*>& needSpans, const IngestResult& ing )
    {
        if( needSpans.empty() )
        {
            return;
        }
        collectStaleSpans( needSpans, notes, ing, root, stats );
        for( StaleProbe* p : needSpans )
        {
            if( p->spans.empty() && isBareName( *p ) && !treeWitness.empty() )
            {
                newRows.emplace_back( whereKey( *p ), StaleVerdict::Unchecked );   // no single file under this witness
            }
            if( p->curOid.empty() && !p->spans.empty() && keyProbe( *p ) )   // a bare name's file is known now
            {
                newRows.emplace_back( whereKey( *p ) + p->path, StaleVerdict::Fresh );
                if( const StaleVerdict* v = recordedVerdict( *p ) )
                {
                    p->verdict = *v;
                    ++stats.cacheHits;
                    p->curOid.clear();   // answered: not open
                }
            }
        }
    }

    // A text blob was not served for this name. "Missing" is a path absent from a commit this clone HAS (stale: what the
    // note describes did not exist there), or a commit this clone does not have (a note from an unfetched branch): one
    // `rev-parse --verify` tells them apart, asked only here (a rare shape) and recorded either way. Not in the blob batch:
    // a commit object there would be a non-blob reply, which answers nothing. Binary/oversized: no verdict.
    void decideMissing( StaleProbe& p )
    {
        const std::string& sha  = notes[ p.note ].sha;
        const bool         have = !quality::gitOneLine( root, "rev-parse -q --verify " + sha + "^{commit}" ).empty();
        p.verdict = have ? StaleVerdict::Stale : StaleVerdict::Unchecked;
        newRows.emplace_back( have ? p.key : refKey( p ), p.verdict );
    }

    // What `git rev-list` says of one path at the note's sha on a partial clone.
    enum class OldBlobName : std::uint8_t
    {
        Unasked,      // git did not run to its end: no verdict, nothing to record
        CommitAbsent, // the commit, or its root tree, is not in this clone
        Here,         // nothing on the way to the path is absent: the blob batch can answer without a scan
        Absent,       // the blob is named by its tree and not in this clone (`oid`)
        Unreadable,   // something other than that one blob is absent (a tree, or files under a path that was a directory)
    };

    // `--missing=print` names an absent object as `?<oid>`, fetches nothing and does not scan the promisor pack. The tree is the
    // tip, not the commit: a path limit prunes a commit that did not touch the path, and then nothing is listed.
    OldBlobName askOldBlobName( const StaleProbe& p, std::string& oid )
    {
        const GitCommandLines listed = gitCommandLines( gitCmd( " --literal-pathspecs -C " ) + shSingleQuote( root ) + " rev-list --objects --no-walk --missing=print "
                                                      + notes[ p.note ].sha + "^{tree} -- " + shSingleQuote( "./" + p.path ) + " 2>/dev/null" );
        if( !listed.isStarted || listed.abandoned )
        {
            DISCLOSE( Diagnostics::answerUnchanged, "notestale: git did not finish naming the old version of a file; the note is served without a stale= reading (absent = not checked)" );
            return OldBlobName::Unasked;
        }
        if( listed.status != 0 )
        {
            return OldBlobName::CommitAbsent;
        }
        const auto isAbsentRow = []( const std::string& row ) { return row.starts_with( '?' ); };
        const auto absent      = std::find_if( listed.lines.begin(), listed.lines.end(), isAbsentRow );
        if( absent == listed.lines.end() )
        {
            return OldBlobName::Here;
        }
        // The absent object is the path's own blob only when every tree above it was listed: the root, then one per '/'.
        const std::string    prefix = quality::gitOneLine( root, "rev-parse --show-prefix 2>/dev/null" );
        const std::ptrdiff_t trees  = 1 + std::count( prefix.begin(), prefix.end(), '/' ) + std::count( p.path.begin(), p.path.end(), '/' );
        if( std::ssize( listed.lines ) != trees + 1 || std::count_if( listed.lines.begin(), listed.lines.end(), isAbsentRow ) != 1 )
        {
            return OldBlobName::Unreadable;
        }
        oid = absent->substr( 1 );
        return VALIDATE( crossref::isBlobSha( oid ), "an absent object is listed as ?<object id>" ) ? OldBlobName::Absent : OldBlobName::Unreadable;
    }

    // Partial clone only (the header's PARTIAL CLONE): true = this note is settled, or cannot be, without the old bytes.
    bool settleWithoutBlob( StaleProbe& p )
    {
        std::string       oid;
        const OldBlobName name = askOldBlobName( p, oid );
        if( name == OldBlobName::Here )
        {
            return false;
        }
        const bool isNamed = name == OldBlobName::Absent && ( oid == p.curOid || !p.isSymbol );
        if( isNamed )
        {
            p.verdict = oid == p.curOid ? StaleVerdict::Fresh : StaleVerdict::Stale;
        }
        if( name != OldBlobName::Unasked )
        {
            newRows.emplace_back( isNamed ? p.key : refKey( p ), p.verdict );   // not checkable here: re-asked once the refs or the packs move (refStateToken)
        }
        return true;
    }

    // `<sha>:./<path>`: git resolves a `./` path from the -C directory (the analysis root), where a bare `<sha>:<path>`
    // resolves from the repository top and misses every note under a subdirectory root. A missing reply echoes this spelling.
    std::string gitObjectName( const StaleProbe& p ) const { return notes[ p.note ].sha + ":./" + p.path; }

    void askGit()
    {
        std::vector<std::string> ask;   // `<sha>:<path>` object names still open
        for( StaleProbe& p : probes )
        {
            p.open = !p.curOid.empty() && p.verdict == StaleVerdict::Unchecked && ( !p.isSymbol || !p.spans.empty() ) && findStaleRow( cached, p.key ) == nullptr;
            if( p.open && gitIsPartialClone( root ) && settleWithoutBlob( p ) )
            {
                p.open = false;
            }
            if( p.open )
            {
                ask.push_back( gitObjectName( p ) );
            }
        }
        std::sort( ask.begin(), ask.end() );
        ask.erase( std::unique( ask.begin(), ask.end() ), ask.end() );
        stats.asked = ask.size();
        if( ask.empty() )
        {
            return;
        }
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
        // the batch answers in full only when it started and ran to its end; otherwise a name it never reached is no verdict
        const bool answered = !st.startFailed && !st.endedEarly;
        for( StaleProbe& p : probes )
        {
            const std::string name = gitObjectName( p );
            const auto        it   = p.open ? old.find( name ) : old.end();
            if( it != old.end() )
            {
                p.verdict = compareWithOld( p, it->second, current.find( p.path )->second );
                newRows.emplace_back( p.key, p.verdict );
            }
            else if( p.open && answered && std::find( st.missingShas.begin(), st.missingShas.end(), name ) != st.missingShas.end() )
            {
                decideMissing( p );
            }
        }
    }
};

// THE ENTRY POINT: set Note::stale / Note::changedSince on every note whose target changed since its sha. Never removes
// or reorders a note.
// `use`: whether the record is read and written, and what proves a bare name's file this run (StaleRecordUse).
inline void markStaleNotes( std::vector<Note>& notes, const IngestResult& ing, const std::string& root, StaleRecordUse use )
{
    if( root.empty() || std::none_of( notes.begin(), notes.end(), []( const Note& n ) { return crossref::isBlobSha( n.sha ); } ) )
    {
        return;   // the inert case: no stamped note, no I/O, no git
    }
    StaleRun( notes, root, std::move( use ) ).run( ing );
}

// The NoteIndex form (the retrieval surfaces: the map, --for, --expand): the index's notes are already sorted and
// indexed by target, and marking never moves one, so byTarget stays valid.
inline void markStaleNotes( NoteIndex& idx, const IngestResult& ing, StaleRecordUse use )
{
    markStaleNotes( idx.notes, ing, idx.root, std::move( use ) );
}

// The MCP verbs' spelling (each holds its own ingest): the loaded index, marked. Inert on an empty index. No tree
// witness: a bare name is left unchecked there (with the record kept), never walked on every call.
inline NoteIndex loadMarkedNoteIndex( const std::string& root, const IngestResult& ing, bool useCache = true )
{
    NoteIndex marked = loadNoteIndex( root );
    markStaleNotes( marked.notes, ing, marked.root, StaleRecordUse{ useCache, std::string() } );
    return marked;
}

}   // namespace rw::notes
