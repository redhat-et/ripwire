#pragma once

// Opt-in working-tree prior (RIPWIRE_WORKTREE_PRIOR=1): uncommitted edits related to the task act as tentative --given sites.
#include "defectshape.h"
#include "diffhunks.h"
#include "docparse.h"
#include "filter.h"
#include "forgiven.h"
#include "forunused.h"
#include "gitmine.h"
#include "ingest.h"   // canonicalCrawlRoot, withinCanonicalRoot
#include "infra/Diagnostics.h"
#include "infra/emit.h"
#include "infra/namesplit.h"
#include "infra/sortutil.h"
#include "infra/workcount.h"
#include "lexical.h"
#include "mention.h"
#include "packtask.h"
#include "situ.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <ranges>
#include <tuple>
#include <filesystem>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <utility>

namespace rw
{

inline constexpr float       kWorktreePriorCapPct         = 45.0;      // max edited-site bonus as % of top score (bench/learned/worktree_prior/replay.py)
inline constexpr float       kWorktreePriorPeerCapPct     = 30.0;      // max 1-hop/same-file peer bonus as % of top score (bench/learned/worktree_prior/replay.py)
inline constexpr std::size_t kWorktreePriorMinWordLen     = 4;         // minimum task subtoken length for dirty-file word gate (bench/learned/worktree_prior/replay.py)
inline constexpr std::size_t kWorktreePriorNamedRows      = 10;        // leading code rows checked for a task-spelled name or call-hop overlap (bench/learned/worktree_prior/replay.py)
inline constexpr std::size_t kWorktreePriorFileWindowRows = 25;        // leading code rows checked for dirty-file overlap (bench/learned/worktree_prior/replay.py)
inline constexpr std::size_t kWorktreePriorMaxPeers       = 24;        // cap lifted non-site peers so large dirty files do not crowd page 1 (bench/learned/worktree_prior/replay.py)
inline constexpr std::size_t kWorktreeDiffMaxBytes        = 8388608;   // cap streamed git diff bytes before degrading to unavailable
inline constexpr std::size_t kWorktreeDiffMaxHunks        = 4096;      // cap streamed git diff hunks before degrading to unavailable

namespace worktree_detail
{
// Both windows keep the first K rows in score order. Equal scores use source coordinates, never raw NodeId.
struct ScoredRow { NodeId id; float score, share = 0; };

inline bool before( const IngestResult& ing, ScoredRow a, ScoredRow b ) noexcept
{
    if( a.score > b.score ) { return true; }
    if( b.score > a.score ) { return false; }
    const auto& x = ing.symbols[a.id];
    const auto& y = ing.symbols[b.id];
    if( x.fileId != y.fileId ) { return x.fileId < ing.files.size() && y.fileId < ing.files.size() ? ing.files[x.fileId] < ing.files[y.fileId] : x.fileId < y.fileId; }
    return std::tie( x.line, x.sigStartByte, x.name ) < std::tie( y.line, y.sigStartByte, y.name );
}

inline void keepBest( const IngestResult& ing, std::vector<ScoredRow>& rows, ScoredRow row, std::size_t limit )
{
    EXPECTS( limit > 0 );
    if( rows.size() == limit && !before( ing, row, rows.back() ) ) { return; }
    const auto at = sortutil::upperBound( rows, row, [ & ]( ScoredRow a, ScoredRow b ) { return before( ing, a, b ); } );
    rows.insert( at, row );
    if( rows.size() > limit ) { rows.pop_back(); }
}

inline bool spellsLeadingRow( std::span<const ScoredRow> lead, const IngestResult& ing, std::string_view task, const std::vector<NodeId>& named )
{
    const auto compound = []( unsigned char c ) { return c == '_' || std::isdigit( c ) || std::isupper( c ); };
    for( const auto& row : lead )
    {
        const std::string_view name = ing.symbols[row.id].name;
        if( sortutil::binarySearch( named, row.id ) || ( name.size() > 1 && std::ranges::any_of( name.substr( 1 ), compound )
            && namesplit::containsWordBoundedBy( task, name, namesplit::isIdentChar ) ) ) { return true; }
    }
    return false;
}

struct FilePatch
{
    std::vector<NodeId>   syms;
    std::vector<DiffHunk> hunks;
    struct Tail { std::uint32_t line = 0; std::size_t fromChange = 0, common = 0; };
    std::vector<std::uint32_t> prefix, suffix;
    std::vector<Tail>          tails;
    bool                       oversized = false;

    bool keepsComment( std::uint32_t line, std::string_view tail, Lang lang ) const
    {
        const auto* t = sortutil::findSorted( tails, line, std::ranges::less{}, &Tail::line );
        return t && t->fromChange > tail.size() && t->common >= tail.size() && unusedfile::isCommentLine( tail, 0, langFacts( lang ).hashComment );
    }
};

struct WorktreePatch
{
    HashMap<std::uint32_t, FilePatch> byFile;
    std::vector<std::uint32_t> files;   // same order for literal batches and site selection
};

enum class PatchReadStatus : std::uint8_t { Ok, NoDiff, CapExceeded };

// Test-only work counter (test/worktreepriorcheck.sh): the KMP search's character steps. A count, never a clock,
// so the linearity arm cannot flake on a loaded host (the house rule, test/defsdeclfoldlinearcheck.sh).
struct WorktreeKmpCounters
{
    std::atomic<std::uint64_t> passes { 0 };
    std::atomic<std::uint64_t> compared { 0 };
};

inline WorktreeKmpCounters g_worktreeKmpCounters;

// Reported at static destruction, after the verb that ran the search has returned; silent without the variable.
struct WorktreeKmpCounterReporter
{
    ~WorktreeKmpCounterReporter()
    {
        if( std::getenv( "RIPWIRE_TEST_WORKTREE_KMP_COUNTERS" ) == nullptr ) { return; }
        rw::emitTo( stderr, "ripwire: worktreekmp passes={} compared={}\n", g_worktreeKmpCounters.passes.load( std::memory_order_relaxed ),
                    g_worktreeKmpCounters.compared.load( std::memory_order_relaxed ) );
    }
};

inline WorktreeKmpCounterReporter g_worktreeKmpCounterReporter;

// Linear-time KMP substring search: guarantees O(|hay| + |needle|) even on adversarial repeated-character lines.
inline bool deletedCDeclPrefix( std::string_view oldLine, std::string_view needle )
{
    if( needle.empty() || oldLine.find_first_of( ";}" ) == oldLine.npos ) { return false; }
    std::uint64_t            compared = 0;
    std::vector<std::size_t> lps( needle.size() );
    const auto advance = [ & ]( std::size_t n, char c ) {
        while( n && needle[n] != c ) { ++compared; n = lps[n - 1]; }
        ++compared;   // the step that decides whether the pattern advances
        return n + std::size_t( needle[n] == c );
    };
    for( std::size_t i = 1; i < needle.size(); ++i ) { lps[i] = advance( lps[i - 1], needle[i] ); }
    bool hit = false;
    for( std::size_t i = 0, n = 0; i < oldLine.size(); ++i )
    {
        n = advance( n, oldLine[i] );
        if( n != needle.size() ) { continue; }
        const auto prefix = trimWs( oldLine.substr( 0, i + 1 - n ) );
        hit = prefix.ends_with( ';' ) || prefix.ends_with( '}' );
        break;
    }
    g_worktreeKmpCounters.passes.fetch_add( 1, std::memory_order_relaxed );
    g_worktreeKmpCounters.compared.fetch_add( compared, std::memory_order_relaxed );
    return hit;
}

// Detect deleted same-line neighbor declarations or an edit preceding an unchanged trailing comment.
inline void compareReplacement( FilePatch& edges, std::uint32_t line, std::string_view oldLine, std::string_view newLine, bool paired )
{
    if( newLine.empty() ) { return; }
    if( oldLine.size() > newLine.size() && oldLine.starts_with( newLine ) ) { edges.suffix.push_back( line ); return; }
    if( oldLine.size() > newLine.size() && deletedCDeclPrefix( oldLine, newLine ) ) { edges.prefix.push_back( line ); return; }
    if( !paired || newLine.find_first_of( "/#" ) == std::string_view::npos ) { return; }
    const auto prefix = std::size_t( std::ranges::mismatch( oldLine, newLine ).in1 - oldLine.begin() );
    oldLine.remove_prefix( prefix );
    newLine.remove_prefix( prefix );
    const auto suffix = std::mismatch( oldLine.rbegin(), oldLine.rend(), newLine.rbegin(), newLine.rend() ).first - oldLine.rbegin();
    if( suffix ) { edges.tails.push_back( { line, newLine.size(), std::size_t( suffix ) } ); }
}

// A batch owns only the current hunk body. File records stay put until all batches have finished.
struct DiffStreamState
{
    std::size_t&  hunksSeen;
    FilePatch*    file = nullptr;
    std::uint64_t bodyLeft = 0;
    bool          hunkCapped = false;
    std::string   oldLines;
    std::size_t   offset = 0;

    void handleReplacement( std::string_view line )
    {
        if( !file || file->oversized ) { return; }
        const auto& h = file->hunks.back();
        if( !h.oldCount || !h.newCount ) { return; }
        const auto text = trimWs( line.substr( 1 ) );
        if( line.starts_with( '-' ) )
        {
            const bool separator = bodyLeft != std::uint64_t( h.oldCount ) + h.newCount;
            if( text.size() + separator > kDefaultMaxFileBytes - oldLines.size() ) { file->oversized = true; return; }
            if( separator ) { oldLines.push_back( '\n' ); }
            oldLines.append( text );
            return;
        }
        const auto row = h.newStart + h.newCount - std::uint32_t( bodyLeft );
        const std::string_view old = oldLines;
        if( h.oldCount != h.newCount )
        {
            if( bodyLeft == h.newCount ) { compareReplacement( *file, row, old.substr( 0, old.find( '\n' ) ), text, false ); }
            if( bodyLeft == 1 ) { compareReplacement( *file, row, namesplit::afterLast( old, "\n" ), text, false ); }
            return;
        }
        const auto end = std::min( old.find( '\n', offset ), old.size() );
        compareReplacement( *file, row, old.substr( offset, end - offset ), text, true );
        offset = end + ( end < old.size() );
    }

    bool takeLine( const GitPathIndex& paths, WorktreePatch& patch, std::string_view line )
    {
        if( bodyLeft )
        {
            if( line.starts_with( '\\' ) ) { return true; }   // Git's missing-newline marker
            if( !line.starts_with( '-' ) && !line.starts_with( '+' ) ) { return false; }
            handleReplacement( line );
            --bodyLeft;
        }
        else if( line.starts_with( "+++ " ) )
        {
            const auto path = paths.find( gitPatchHeaderPath( line.substr( 4 ) ) );
            const auto it = path == paths.end() ? patch.byFile.end() : patch.byFile.find( path->second );
            file = it == patch.byFile.end() ? nullptr : &it->second;
            return file || line == "+++ /dev/null";
        }
        else if( line.starts_with( "@@" ) )
        {
            DiffHunk h;
            if( !parseHunkHeaderLine( std::string( line ).c_str(), h ) ) { return false; }
            if( ++hunksSeen > kWorktreeDiffMaxHunks ) { hunkCapped = true; return false; }
            if( file ) { file->hunks.push_back( h ); }
            bodyLeft = std::uint64_t( h.oldCount ) + h.newCount;
            oldLines.clear();
            offset = 0;
        }
        return true;
    }
};

inline bool answered( const GitCommandLines& result ) noexcept
{
    return result.isStarted && !result.timedOut && !result.abandoned && result.status == 0;
}

inline bool usableCallable( const Symbol& s ) noexcept
{
    return ReceiverEvidence::callableKind( s.kind ) && s.line && !s.extentSuspect && !isDocLang( s.lang );
}

// Unicode composition also joins letters outside the combining-mark blocks. Git confirms the exact spelling.
inline bool hasNonAsciiByte( std::string_view path ) noexcept
{
    return std::ranges::any_of( path, []( unsigned char c ) { return c >= 0x80; } );
}

// realpath selects candidates, never binds them: a symlink can resolve to a different tracked file.
inline std::optional<std::string> diskSpelling( const std::string& rootReal, const std::string& rel )
{
    char resolved[PATH_MAX];
    if( !os::realpath( ( rootReal + "/" + rel ).c_str(), resolved ) )
    {
        if( errno == ENOENT || errno == ENOTDIR ) { return std::string{}; }   // deleted
        return std::nullopt;
    }
    if( !withinCanonicalRoot( resolved, rootReal ) ) { return std::string{}; }
    return std::string( relForHash( resolved, rootReal ) );
}

inline GitPathIndex unmatchedCallables( const IngestResult& ing, std::span<const char> dirty )
{
    std::vector<char> callable( ing.files.size(), 0 );
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId < callable.size() && usableCallable( s ) ) { callable[s.fileId] = 1; }
    }
    GitPathIndex candidates;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( dirty[f] || !callable[f] || ing.docText.contains( f ) ) { continue; }
        const auto rel = rootRelPath( ing, f );
        if( hasNonAsciiByte( rel ) ) { candidates.emplace( std::string( rel ), f ); }
    }
    return candidates;
}

// Only Git can confirm that a decomposed disk name denotes a different spelling in the index.
// A successful empty listing is an untracked file. Never bind an ambiguous listing or replace an exact match.
inline PatchReadStatus bindTrackedSpellings( const IngestResult& ing, const std::string& root, std::span<const std::uint32_t> files,
                                            GitPathIndex& paths, std::vector<char>& dirty, std::chrono::steady_clock::time_point deadline )
{
    constexpr std::size_t kWorktreeMaxSpellingProbes = 64;   // bound Git children even when the read deadline is disabled
    if( files.size() > kWorktreeMaxSpellingProbes ) { return PatchReadStatus::CapExceeded; }
    const std::string cmd = gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root ) + " --literal-pathspecs ls-files --full-name -- ";
    for( const auto f : files )
    {
        if( std::chrono::steady_clock::now() >= deadline ) { return PatchReadStatus::NoDiff; }
        const auto listed = gitCommandLinesBy( cmd + shSingleQuote( std::string( rootRelPath( ing, f ) ) ) + " 2>/dev/null", deadline );
        if( !answered( listed ) || listed.lines.size() > 1 || std::chrono::steady_clock::now() >= deadline ) { return PatchReadStatus::NoDiff; }
        if( listed.lines.empty() ) { continue; }
        const auto it = paths.find( gitUnquotePath( listed.lines.front() ) );
        if( it == paths.end() || it->second != UINT32_MAX ) { continue; }
        it->second = f;
        dirty[f] = 1;
    }
    return PatchReadStatus::Ok;
}

inline PatchReadStatus confirmDirtySpellings( const IngestResult& ing, const std::string& root, std::string_view prefix, GitPathIndex& paths,
                                              std::vector<char>& dirty, std::chrono::steady_clock::time_point deadline )
{
    if constexpr( !os::git_may_precompose_paths() ) { return PatchReadStatus::Ok; }
    const auto missing = [ prefix ]( const auto& entry ) {
        return entry.second == UINT32_MAX && entry.first.starts_with( prefix ) && hasNonAsciiByte( entry.first );
    };
    if( std::ranges::none_of( paths, missing ) ) { return PatchReadStatus::Ok; }
    const auto candidates = unmatchedCallables( ing, dirty );
    if( candidates.empty() ) { return PatchReadStatus::Ok; }
    const std::string rootReal = canonicalCrawlRoot( root );
    std::vector<std::uint32_t> files;
    for( const auto& entry : paths )
    {
        if( !missing( entry ) ) { continue; }
        const auto rel = diskSpelling( rootReal, entry.first.substr( prefix.size() ) );
        if( !rel || std::chrono::steady_clock::now() >= deadline ) { return PatchReadStatus::NoDiff; }
        const auto it = candidates.find( *rel );
        if( it != candidates.end() ) { files.push_back( it->second ); }
    }
    sortutil::sortUnique( files );
    return bindTrackedSpellings( ing, root, files, paths, dirty, deadline );
}

inline PatchReadStatus readBatches( const IngestResult& ing, const std::string& root, const GitPathIndex& paths, WorktreePatch& patch,
                                    std::chrono::steady_clock::time_point deadline )
{
    constexpr std::size_t kPathspecBytes = 8192;   // shell-quoted path arguments per git diff
    const auto& files = patch.files;
    std::size_t bytes = 0, hunks = 0, next = 0;
    while( next < files.size() )
    {
        std::string spec = " --";
        const std::size_t first = next;
        while( next < files.size() )
        {
            const std::string arg = " " + shSingleQuote( std::string( rootRelPath( ing, files[next] ) ) );
            if( arg.size() > kPathspecBytes - spec.size() ) { break; }
            spec += arg;
            ++next;
        }
        if( first == next ) { return PatchReadStatus::CapExceeded; }
        if( std::chrono::steady_clock::now() >= deadline ) { return PatchReadStatus::NoDiff; }
        DiffStreamState stream{ .hunksSeen = hunks };
        const std::string cmd = gitDiffHunksCmd( root, spec, "HEAD", /*literalBatch=*/true );
        const GitLineRead read = forEachGitLineBy( cmd, deadline, [ & ]( std::string_view line ) { return stream.takeLine( paths, patch, line ); }, kWorktreeDiffMaxBytes - bytes );
        bytes += read.bytesRead;
        if( bytes > kWorktreeDiffMaxBytes || stream.hunkCapped ) { return PatchReadStatus::CapExceeded; }
        if( !read.answered() || stream.bodyLeft != 0 || std::chrono::steady_clock::now() >= deadline ) { return PatchReadStatus::NoDiff; }
    }
    return PatchReadStatus::Ok;
}

// Porcelain, ls-files --full-name and --no-relative patch headers all use repository paths. Bind exact spellings first.
inline GitPathIndex indexedDirtyPaths( const IngestResult& ing, const std::string& prefix, const std::vector<std::string>& rows, std::vector<char>& dirty )
{
    GitPathIndex paths;
    for( const std::string& row : rows )
    {
        if( row.size() >= 4 && row[2] == ' ' ) { paths.emplace( gitUnquotePath( row.substr( 3 ) ), UINT32_MAX ); }
    }
    if( paths.empty() ) { return paths; }
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const auto it = paths.find( prefix + std::string( rootRelPath( ing, f ) ) );
        if( it == paths.end() ) { continue; }
        it->second = f;
        dirty[f] = !ing.docText.contains( f );
    }
    return paths;
}

inline void collectDirtyCallables( const IngestResult& ing, std::span<const char> dirty, WorktreePatch& patch )
{
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId >= dirty.size() || !dirty[s.fileId] || !usableCallable( s ) ) { continue; }
        auto& ids = patch.byFile[s.fileId].syms;
        if( ids.empty() ) { patch.files.push_back( s.fileId ); }
        ids.push_back( s.id );
    }
    std::ranges::sort( patch.files );
}

// git config reports 1 for no matching keys. Other failures and a partial clone rule out a local diff.
inline bool permitsLocalDiff( const GitCommandLines& cfg )
{
    if( !cfg.isStarted || cfg.timedOut || cfg.abandoned ) { return false; }
    const int code = decodedExitCode( cfg.status );
    return cfg.lines.empty() ? code == 1 : code == 0 && !gitConfigMarksPartialClone( cfg );
}

inline PatchReadStatus readPatch( const IngestResult& ing, const std::string& root, WorktreePatch& patch )
{
    if( gitRootProvablyNoRepo( root ) ) { return PatchReadStatus::NoDiff; }
    const auto deadline = gitReadDeadline();
    const auto cfg = gitCommandLinesBy( gitPartialCloneConfigCmd( root, true ), deadline );
    if( !permitsLocalDiff( cfg ) ) { return PatchReadStatus::NoDiff; }
    const GitCommandLines st = gitCommandLinesBy( gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root )
        + " status --porcelain --no-renames --ignore-submodules=dirty --untracked-files=no -- . 2>/dev/null", deadline );
    if( !answered( st ) ) { return PatchReadStatus::NoDiff; }
    if( st.lines.empty() ) { return PatchReadStatus::Ok; }
    const GitCommandLines prefix = gitCommandLinesBy( gitCmd( " -C " ) + shSingleQuote( root ) + " rev-parse --show-prefix 2>/dev/null", deadline );
    if( !answered( prefix ) || prefix.lines.size() > 1 ) { return PatchReadStatus::NoDiff; }
    std::vector<char> dirty( ing.files.size(), 0 );
    const std::string base = prefix.lines.empty() ? "" : prefix.lines.front();
    GitPathIndex paths = indexedDirtyPaths( ing, base, st.lines, dirty );
    const auto status = confirmDirtySpellings( ing, root, base, paths, dirty, deadline );
    if( status != PatchReadStatus::Ok ) { return status; }
    collectDirtyCallables( ing, dirty, patch );
    return readBatches( ing, root, paths, patch, deadline );
}

inline std::uint32_t lineOfByte( const HunkSourceText& src, std::uint32_t byte ) noexcept
{
    return std::uint32_t( sortutil::upperBound( src.lineStart, byte ) - src.lineStart.begin() );
}

// Verify the half-open span before slicing it. A same-length rename still invalidates a plain identifier.
inline bool signatureMatchesSymbol( const Symbol& s, HunkSourceText& src )
{
    const std::string_view text = src.bytes();
    if( s.sigStartByte > s.sigEndByte || s.sigEndByte > s.endByte || s.sigStartByte >= s.endByte || s.endByte > text.size() ) { return false; }
    auto bare = namesplit::afterLast( s.name, "::" );
    bare = namesplit::afterLast( namesplit::afterLast( bare, "." ), "#" );
    if( bare.empty() || !std::ranges::all_of( bare, namesplit::isIdentChar ) ) { return true; }
    const auto lo = src.lineStart[lineOfByte( src, s.sigStartByte ) - 1];
    const auto hi = s.sigEndByte > s.sigStartByte ? s.sigEndByte : s.endByte;
    return namesplit::containsWordBoundedBy( text.substr( lo, hi - lo ), bare, namesplit::isIdentChar );
}

struct Body { std::uint32_t first, last; bool hit = false; };

// Exclude boundary lines shared with other code, including neighbours deleted by this patch.
inline Body ownedLines( const Symbol& s, HunkSourceText& src, const FilePatch& file )
{
    auto first = lineOfByte( src, s.sigStartByte ), last = lineOfByte( src, s.endByte - 1 );
    const auto lead = src.line( first ).substr( 0, s.sigStartByte - src.lineStart[first - 1] );
    auto tail = src.line( last );
    tail.remove_prefix( std::min( tail.size(), s.endByte - src.lineStart[last - 1] ) );
    while( !tail.empty() && std::isspace( static_cast<unsigned char>( tail.back() ) ) ) { tail.remove_suffix( 1 ); }
    if( !trimWs( lead ).empty() || sortutil::binarySearch( file.prefix, first ) ) { ++first; }
    if( ( !tail.empty() && !file.keepsComment( last, tail, s.lang ) ) || sortutil::binarySearch( file.suffix, last ) ) { --last; }
    return { first, last };
}

inline bool isGeneratedWorktreePath( std::string_view p ) noexcept
{
    for( std::string_view seg : { "present/", "docs/captures/", "locale/", "min/", ".yarn/releases/" } ) { if( hasDirSegment( p, seg ) ) { return true; } }
    const auto base = namesplit::afterLast( p, "/" );
    return isYarnPnpFileName( base ) || ( hasDirSegment( p, "migrations/" ) && isNumberedMigrationFileName( base ) )
        || base.ends_with( ".json" ) || base.starts_with( "zz_generated" ) || base.find( "_generated." ) != std::string_view::npos
        || base.find( ".generated." ) != std::string_view::npos || base.find( ".pb." ) != std::string_view::npos || base.find( ".min." ) != std::string_view::npos;
}

inline bool hunkGapBlankOrComment( std::uint32_t a, std::uint32_t b, HunkSourceText& src, bool hashComment )
{
    for( std::uint32_t ln = a; ln <= b; ++ln )
    {
        const std::string_view t = trimWs( src.line( ln ) );
        if( !t.empty() && !unusedfile::isCommentLine( t, 0, hashComment ) && !t.starts_with( "*" ) ) { return false; }
    }
    return true;
}

// Each clipped span names its own body, so sorting coverage cannot reorder the ingested symbols.
struct Overlap { std::uint32_t first, last; std::size_t index; };

inline bool covered( std::vector<Overlap>& spans, std::uint32_t start, std::uint32_t end, HunkSourceText& src, bool hashComment )
{
    std::ranges::sort( spans, {}, &Overlap::first );
    for( const auto& span : spans )
    {
        if( span.first > start && !hunkGapBlankOrComment( start, span.first - 1, src, hashComment ) ) { return false; }
        start = std::max( start, span.last + 1 );
    }
    return start > end || hunkGapBlankOrComment( start, end, src, hashComment );
}

// Deletions must be strictly interior. A single insertion at line one can introduce a whole file.
inline void locateCallableHunks( const FilePatch& file, HunkSourceText& src, bool hashComment, std::vector<Body>& defs )
{
    std::vector<Overlap> spans;
    for( const auto& h : file.hunks )
    {
        const auto start = h.newStart;
        if( !h.newCount )
        {
            for( auto& d : defs ) { if( d.first <= start && start < d.last ) { d.hit = true; } }
            continue;
        }
        const auto end = start + h.newCount - 1;
        spans.clear();
        for( std::size_t i = 0; i < defs.size(); ++i )
        {
            const auto a = std::max( start, defs[i].first ), b = std::min( end, defs[i].last );
            if( a <= b ) { spans.push_back( { a, b, i } ); }
        }
        const bool singleNew = !h.oldCount && start == 1 && file.hunks.size() == 1;
        if( spans.empty() || ( !singleNew && !covered( spans, start, end, src, hashComment ) ) ) { continue; }
        for( const auto& span : spans ) { defs[span.index].hit = true; }
    }
}

inline bool pathHoldsWord( std::string_view path, const std::vector<std::string>& words )
{
    if( holdsSubtokenWord( mention_detail::pathStem( path ), words ) ) { return true; }
    const auto slash = path.rfind( '/' );
    return slash != path.npos && namesplit::anyField( path.substr( 0, slash ), "/", false, [ & ]( std::string_view dir ) {
        constexpr std::string_view skip[] = { "src", "pkg", "lib", "app", "cmd", "internal", "core", "crates", "packages", "include", "common", "util", "utils" };
        return dir.size() >= kWorktreePriorMinWordLen && std::ranges::find( skip, dir ) == std::end( skip ) && holdsSubtokenWord( dir, words );
    } );
}

// A matching edit admits the whole file. Only retained sites explain the bonus, in this priority order.
enum class Match : std::uint8_t { None, File, Hop, Word };
struct Selection
{
    std::vector<std::string> words;
    std::vector<Match>       evidence;
    std::vector<NodeId>      sites;
    bool                     allowTests = false;

    std::string_view reason() const
    {
        Match best = Match::None;
        for( const auto id : sites ) { best = std::max( best, evidence[id] ); }
        if( best == Match::Word ) { return "shares a word with the task"; }
        if( best == Match::Hop ) { return "touches a leading candidate"; }
        if( best == Match::File ) { return "is in the same file as a leading candidate"; }
        return "shares a file with another relevant edit";
    }
};

// Class entries contribute coverage but not call evidence. Filter only after locating insertions and deletions.
inline bool selectFileSites( HunkSourceText& src, const FilePatch& file, bool leading, Selection& out )
{
    const auto& ing = src.ing;
    const auto path = rootRelPath( ing, src.fileId );
    if( file.hunks.empty() || ( !out.allowTests && isTestPath( path ) ) ) { return true; }
    std::error_code ec;
    const auto st = std::filesystem::symlink_status( diskPath( ing, src.fileId ), ec );
    if( ec ) { return false; }
    if( !std::filesystem::is_regular_file( st ) ) { return true; }
    const auto& text = src.bytes();
    if( text.empty() ) { return false; }
    if( file.oversized || defectshape::looksGenerated( path, text ) || docparse::hasGeneratedMarker( text ) || isGeneratedWorktreePath( path ) ) { return true; }

    std::vector<Body> defs;
    defs.reserve( file.syms.size() );
    for( const auto id : file.syms )
    {
        const Symbol& s = ing.symbols[id];
        if( !VALIDATE( signatureMatchesSymbol( s, src ), "worktree-prior: ingested symbol span or name drifted on disk" ) ) { return false; }
        defs.push_back( ownedLines( s, src, file ) );
    }
    locateCallableHunks( file, src, langFacts( ing.symbols[file.syms.front()].lang ).hashComment, defs );
    const bool pathHit = pathHoldsWord( path, out.words );
    const auto start = out.sites.size();
    bool relevant = false;
    for( std::size_t i = 0; i < defs.size(); ++i )
    {
        const auto id = file.syms[i];
        const auto& s = ing.symbols[id];
        if( !defs[i].hit || isClassEntryByName( s ) || isAccessorDeclaration( s, src ) || ( !out.allowTests && isTestSymbol( ing, id ) ) ) { continue; }
        auto& match = out.evidence[id];
        if( pathHit || holdsSubtokenWord( s.name, out.words ) ) { match = Match::Word; }
        else if( leading && match == Match::None ) { match = Match::File; }
        relevant |= match != Match::None;
        out.sites.push_back( id );
    }
    if( !relevant ) { out.sites.resize( start ); }
    return true;
}

inline bool selectSites( const IngestResult& ing, const Graph& g, const WorktreePatch& patch, std::string_view task, std::span<const ScoredRow> lead, Selection& out )
{
    subtokens( task, out.words );
    std::erase_if( out.words, []( const auto& w ) { return w.size() < kWorktreePriorMinWordLen; } );
    sortutil::sortUnique( out.words );
    out.allowTests = std::ranges::any_of( out.words, []( const auto& w ) { return w == "test" || w == "tests" || w == "spec" || w == "testing"; } );
    out.evidence.resize( ing.symbols.size() );
    const auto mark = [ & ]( NodeId id ) { if( id < out.evidence.size() ) { out.evidence[id] = Match::Hop; } };
    for( const auto& row : lead.first( std::min( lead.size(), kWorktreePriorNamedRows ) ) )
    {
        mark( row.id );
        given_detail::forEachNeighbour( g, row.id, mark );
    }
    for( const auto f : patch.files )
    {
        HunkSourceText src( ing, f );
        const bool leading = std::ranges::any_of( lead, [ & ]( const auto& row ) { return ing.symbols[row.id].fileId == f; } );
        const auto it = patch.byFile.find( f );
        if( it == patch.byFile.end() || !selectFileSites( src, it->second, leading, out ) ) { return false; }
    }
    return true;
}

// Score order fixes both the file order and the order within a file. Without a cut, preserve global score order.
inline std::size_t pickRoundRobinSites( const IngestResult& ing, const std::vector<float>& rank, std::vector<NodeId>& sites, std::size_t kept )
{
    std::ranges::sort( sites, [ & ]( NodeId a, NodeId b ) { return before( ing, { a, rank[a] }, { b, rank[b] } ); } );
    const auto fileOf = [ & ]( NodeId id ) { return ing.symbols[id].fileId; };
    struct Cursor { std::uint32_t file; std::vector<NodeId>::const_iterator next; };
    std::vector<Cursor> files;
    for( auto it = sites.cbegin(); it != sites.cend() && files.size() < kept; ++it )
    {
        const auto f = fileOf( *it );
        if( std::ranges::find( files, f, &Cursor::file ) == files.end() ) { files.push_back( { f, it } ); }
    }
    if( sites.size() == kept ) { return files.size(); }
    std::vector<NodeId> picked;
    while( picked.size() < kept )
    {
        for( auto& [ f, next ] : files )
        {
            next = std::ranges::find( next, sites.cend(), f, fileOf );
            if( next != sites.cend() ) { picked.push_back( *next++ ); }
            if( picked.size() == kept ) { break; }
        }
    }
    sites = std::move( picked );
    return files.size();
}

// selectFileSites already excludes test sites unless the task requests tests. Apply the same rule to both peer sources.
inline std::vector<NodeId> siteLocalPool( const IngestResult& ing, const Graph& g, const std::vector<NodeId>& sites, bool allowTests )
{
    std::vector<char> mask( ing.files.size(), 0 ), seen( ing.symbols.size(), 0 );
    for( const NodeId id : sites )
    {
        mask[ing.symbols[id].fileId] = 1;
        seen[id] = 1;
    }
    auto pool = given_detail::functionPool( ing, mask, sites );
    for( const NodeId id : pool ) { seen[id] = 1; }
    for( const NodeId site : sites )
    {
        given_detail::forEachNeighbour( g, site, [ & ]( NodeId id )
        {
            if( id >= seen.size() || seen[id] || !ReceiverEvidence::callableKind( ing.symbols[id].kind ) ) { return; }
            seen[id] = 1;
            pool.push_back( id );
        } );
    }
    if( !allowTests ) { std::erase_if( pool, [ & ]( NodeId id ) { return isTestSymbol( ing, id ); } ); }
    return pool;
}

inline bool addBonus( const IngestResult& ing, const GivenRelation& relation, const std::vector<NodeId>& sites, float top, const std::vector<NodeId>& named, std::vector<float>& rank )
{
    const auto& [ pool, rel ] = relation;
    float denom = 0.75f;
    for( const auto r : rel ) { denom = std::max( denom, r ); }
    std::vector<ScoredRow> peers;
    peers.reserve( kWorktreePriorMaxPeers + 1 );
    for( std::size_t k = 0; k < pool.size(); ++k )
    {
        const auto id = pool[k];
        if( rank[id] <= 0 || rel[k] <= 0 ) { continue; }
        const float share = rel[k] / denom;
        keepBest( ing, peers, { id, share + rank[id] / top, share }, kWorktreePriorMaxPeers );
    }
    float maxAfter = 0;
    bool moved = false;
    const auto lift = [ & ]( NodeId id, float percent, float share ) {
        if( rank[id] <= 0 ) { return; }
        const float after = rank[id] + ( percent / 100.0f * top ) * std::min( 1.0f, share );
        moved |= after > rank[id];
        maxAfter = std::max( maxAfter, after );
        rank[id] = after;
    };
    for( const auto& peer : peers ) { lift( peer.id, kWorktreePriorPeerCapPct, peer.share ); }
    for( const auto id : sites ) { lift( id, kWorktreePriorCapPct, 1.0f ); }
    if( !moved ) { return false; }
    for( const auto id : named )
    {
        if( id < rank.size() && rank[id] >= top && rank[id] <= maxAfter ) { rank[id] = std::nextafter( maxAfter, std::numeric_limits<float>::max() ); }
    }
    return true;
}
}   // namespace worktree_detail

inline LensRanking::WorktreeNote applyWorktreePrior( const IngestResult& ing, const Graph& g, const std::string& root, std::string_view task,
                                                     std::vector<float>& rank, const std::vector<NodeId>& named )
{
    LensRanking::WorktreeNote out;
    using namespace worktree_detail;
    if( rank.empty() || rank.size() != ing.symbols.size() ) { return out; }
    float topScore = 0;
    std::vector<ScoredRow> lead;
    lead.reserve( kWorktreePriorFileWindowRows + 1 );
    for( NodeId id = 0; id < rank.size(); ++id )
    {
        topScore = std::max( topScore, rank[id] );   // includes docs, unlike the two overlap windows
        if( rank[id] > 0 && !isDocLang( ing.symbols[id].lang ) ) { keepBest( ing, lead, { id, rank[id] }, kWorktreePriorFileWindowRows ); }
    }
    const auto narrow = std::span( lead ).first( std::min( lead.size(), kWorktreePriorNamedRows ) );
    if( topScore <= 0 || spellsLeadingRow( narrow, ing, task, named ) ) { return out; }
    WorktreePatch patch;
    const auto status = readPatch( ing, root, patch );
    if( status == PatchReadStatus::CapExceeded )
    {
        DISCLOSE( out, LensRanking::WorktreeNote::DisclosureWhy::CapExceeded, "worktree-prior: diff exceeded read cap" );
        out.text = " [working-tree prior: diff exceeds read cap, not applied]";
        return out;
    }
    if( status != PatchReadStatus::Ok )
    {
        DISCLOSE( out, LensRanking::WorktreeNote::DisclosureWhy::NoDiff, "worktree-prior: no git diff to read" );
        out.text = " [working-tree prior: no git diff to read, not applied]";
        return out;
    }
    if( std::ranges::none_of( patch.byFile, []( const auto& entry ) { return !entry.second.hunks.empty(); } ) ) { return out; }
    Selection selected;
    if( !selectSites( ing, g, patch, task, lead, selected ) )
    {
        DISCLOSE( out, LensRanking::WorktreeNote::DisclosureWhy::SourceDrifted, "worktree-prior: source unreadable or drifted on disk" );
        out.text = " [working-tree prior: source unavailable, not applied]";
        return out;
    }
    auto& sites = selected.sites;
    if( sites.empty() ) { return out; }
    const auto kept = std::min( sites.size(), kGivenMaxSites ), dropped = sites.size() - kept;
    const auto files = pickRoundRobinSites( ing, rank, sites, kept );
    const auto relation = givenRelation( ing, g, sites, siteLocalPool( ing, g, sites, selected.allowTests ) );
    if( !addBonus( ing, relation, sites, topScore, named, rank ) ) { return out; }
    out.status = LensRanking::WorktreePriorStatus::Applied;
    out.text   = std::format( " [working-tree prior: the uncommitted change {}; {} changed function{} in {} file{}{}; bonus up to {}%]",
                               selected.reason(), kept, kept == 1 ? "" : "s", files, files == 1 ? "" : "s",
                               dropped ? std::format( ", {} more site{} omitted", dropped, dropped == 1 ? "" : "s" ) : std::string(), int( kWorktreePriorCapPct ) );
    return out;
}

}   // namespace rw
