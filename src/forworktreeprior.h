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
#include "infra/namesplit.h"
#include "infra/sortutil.h"
#include "lexical.h"
#include "mention.h"
#include "packtask.h"
#include "situ.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <compare>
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
inline bool isCompoundIdentifier( std::string_view name ) noexcept
{
    for( std::size_t i = 1; i < name.size(); ++i )
    {
        const auto u = static_cast<unsigned char>( name[i] );
        if( name[i] == '_' || std::isdigit( u ) || std::isupper( u ) ) { return true; }
    }
    return false;
}

// Deterministic canonical tie-breaker: file path, 1-based line, byte offset, symbol name (never raw NodeId).
inline bool canonicalSymLess( const IngestResult& ing, NodeId a, NodeId b ) noexcept
{
    if( a >= ing.symbols.size() || b >= ing.symbols.size() ) { return a < b; }
    const Symbol& sa = ing.symbols[a], &sb = ing.symbols[b];
    if( sa.fileId != sb.fileId ) { return ( sa.fileId < ing.files.size() && sb.fileId < ing.files.size() ) ? ing.files[sa.fileId] < ing.files[sb.fileId] : sa.fileId < sb.fileId; }
    if( sa.line != sb.line ) { return sa.line < sb.line; }
    return sa.sigStartByte != sb.sigStartByte ? sa.sigStartByte < sb.sigStartByte : sa.name < sb.name;
}

inline bool scoreRankBefore( const IngestResult& ing, const std::vector<float>& rank, NodeId a, NodeId b ) noexcept
{
    if( a >= rank.size() || b >= rank.size() ) { return a < b; }
    if( rank[a] > rank[b] ) { return true; }
    if( rank[b] > rank[a] ) { return false; }
    return canonicalSymLess( ing, a, b );
}

// Top K positive code rows (score desc, canonical key asc) via bounded insertion without sorting the full corpus.
inline std::vector<NodeId> leadingCodeRows( const IngestResult& ing, const std::vector<float>& rank, std::size_t k, float& topScore )
{
    std::vector<NodeId> pos;
    topScore = 0.0f;
    pos.reserve( std::min( k + 1, rank.size() ) );
    for( std::size_t idx = 0; idx < rank.size() && idx < ing.symbols.size(); ++idx )
    {
        const float sc = rank[idx];
        if( sc > topScore ) { topScore = sc; }
        if( k == 0 || sc <= 0.0f || isDocLang( ing.symbols[idx].lang ) ) { continue; }
        const NodeId id = NodeId( idx );
        if( pos.size() == k && !pos.empty() && !scoreRankBefore( ing, rank, id, pos[pos.size() - 1] ) ) { continue; }
        pos.push_back( id );
        for( std::size_t j = pos.size(); j > 1; --j )
        {
            const std::size_t cur = j - 1, prev = j - 2;
            if( cur >= pos.size() || prev >= pos.size() || !scoreRankBefore( ing, rank, pos[cur], pos[prev] ) ) { break; }
            std::swap( pos[cur], pos[prev] );
        }
        if( pos.size() > k && !pos.empty() ) { pos.pop_back(); }
    }
    return pos;
}

inline bool spellsLeadingRow( const IngestResult& ing, std::span<const NodeId> lead, std::string_view task, const std::vector<NodeId>& named )
{
    const auto isIdent = []( char c ) noexcept { return namesplit::isIdentChar( c ); };
    for( const NodeId i : lead )
    {
        if( i >= ing.symbols.size() ) { continue; }
        const std::string_view name = ing.symbols[i].name;
        if( sortutil::binarySearch( named, i ) || ( isCompoundIdentifier( name ) && namesplit::containsWordBoundedBy( task, name, isIdent ) ) ) { return true; }
    }
    return false;
}

struct RemovedEdges
{
    struct Tail { std::uint32_t line = 0; std::size_t fromChange = 0, common = 0; };
    std::vector<std::uint32_t> prefix, suffix;
    std::vector<Tail>          tails;
    bool                       oversized = false;

    bool keepsComment( std::uint32_t line, std::string_view tail, Lang lang ) const
    {
        const std::span<const Tail> v( tails );
        std::size_t                 lo = 0, hi = v.size();
        while( lo < hi ) { const std::size_t m = lo + ( hi - lo ) / 2; if( m >= v.size() ) { break; } if( v[m].line < line ) { lo = m + 1; } else { hi = m; } }
        return lo < v.size() && v[lo].line == line && v[lo].fromChange > tail.size() && v[lo].common >= tail.size()
            && unusedfile::isCommentLine( tail, 0, langFacts( lang ).hashComment );
    }
};

struct WorktreePatch
{
    HashMap<std::uint32_t, std::vector<NodeId>>   callables;
    HashMap<std::uint32_t, std::vector<DiffHunk>> hunksByFile;
    HashMap<std::uint32_t, RemovedEdges>          removedByFile;
};

enum class PatchReadStatus : std::uint8_t { Ok, NoDiff, CapExceeded };

// Linear-time KMP substring search: guarantees O(|hay| + |needle|) even on adversarial repeated-character lines.
inline std::size_t findLinear( std::string_view hay, std::string_view needle )
{
    const std::size_t m = needle.size();
    if( m == 0 ) { return 0; }
    if( m > hay.size() ) { return std::string_view::npos; }
    std::vector<std::size_t> lps( m, 0 );
    for( std::size_t i = 1, len = 0; i < m && i < lps.size(); )
    {
        if( len < m && needle[i] == needle[len] ) { ++len; lps[i] = len; ++i; }
        else if( len != 0 && len - 1 < lps.size() ) { len = lps[len - 1]; }
        else { lps[i] = 0; ++i; }
    }
    for( std::size_t i = 0, j = 0; i < hay.size(); )
    {
        if( j < m && hay[i] == needle[j] ) { ++i; ++j; if( j == m ) { return i - m; } }
        else if( j != 0 && j - 1 < lps.size() ) { j = lps[j - 1]; }
        else { ++i; }
    }
    return std::string_view::npos;
}

inline bool deletedCDeclPrefix( std::string_view oldLine, std::string_view newLine )
{
    if( oldLine.find_first_of( ";}" ) == std::string_view::npos ) { return false; }
    const std::size_t at = findLinear( oldLine, newLine );
    if( at == std::string_view::npos ) { return false; }
    const std::string_view pfx = trimWs( oldLine.substr( 0, at ) );
    return pfx.ends_with( ';' ) || pfx.ends_with( '}' );
}

// Detect deleted same-line neighbor declarations or an edit preceding an unchanged trailing comment.
inline void compareReplacement( RemovedEdges& edges, std::uint32_t line, std::string_view oldLine, std::string_view newLine, bool paired )
{
    if( newLine.empty() ) { return; }
    if( oldLine.size() > newLine.size() && oldLine.starts_with( newLine ) ) { edges.suffix.push_back( line ); return; }
    if( oldLine.size() > newLine.size() && deletedCDeclPrefix( oldLine, newLine ) ) { edges.prefix.push_back( line ); return; }
    if( !paired || newLine.find_first_of( "/#" ) == std::string_view::npos ) { return; }
    const std::size_t minLen = std::min( oldLine.size(), newLine.size() );
    std::size_t       p = 0, n = 0;
    while( p < minLen && p < oldLine.size() && p < newLine.size() && oldLine[p] == newLine[p] ) { ++p; }
    while( n < minLen - p )
    {
        const std::size_t oi = oldLine.size() - 1 - n, ni = newLine.size() - 1 - n;
        if( oi >= oldLine.size() || ni >= newLine.size() || oldLine[oi] != newLine[ni] ) { break; }
        ++n;
    }
    if( n > 0 ) { edges.tails.push_back( { line, newLine.size() - p, n } ); }
}

// Each batch has fresh parser state. Its hunks count against the same patch.
struct DiffStreamState
{
    std::uint32_t curFileId = UINT32_MAX;
    std::uint64_t bodyLeft  = 0;
    std::size_t&  hunksSeen;
    std::size_t   offset = 0;
    bool          hunkCapped = false, hasCurHunk = false;
    DiffHunk      curHunk{};
    std::string   oldLines;

    void handleReplacement( WorktreePatch& patch, std::string_view line, std::uint64_t left )
    {
        if( curFileId == UINT32_MAX || !hasCurHunk || !curHunk.oldCount || !curHunk.newCount || line.empty() ) { return; }
        RemovedEdges& edges = patch.removedByFile[curFileId];
        if( edges.oversized ) { return; }
        const std::string_view text = trimWs( line.substr( 1 ) );
        if( line.starts_with( '-' ) )
        {
            if( left == std::uint64_t( curHunk.oldCount ) + curHunk.newCount ) { oldLines.clear(); offset = 0; }
            else if( oldLines.size() == kDefaultMaxFileBytes ) { edges.oversized = true; return; }
            else { oldLines.push_back( '\n' ); }
            if( text.size() > kDefaultMaxFileBytes - oldLines.size() ) { edges.oversized = true; return; }
            oldLines.append( text );
            return;
        }
        const std::uint32_t    row = curHunk.newStart + curHunk.newCount - std::uint32_t( left );
        const std::string_view old = oldLines;
        if( curHunk.oldCount != curHunk.newCount )
        {
            if( left == curHunk.newCount ) { const std::size_t nl = old.find( '\n' ); compareReplacement( edges, row, nl == old.npos ? old : old.substr( 0, nl ), text, false ); }
            if( left == 1 ) { const std::size_t nl = old.rfind( '\n' ); compareReplacement( edges, row, old.substr( nl == old.npos ? 0 : nl + 1 ), text, false ); }
            return;
        }
        const std::size_t end = old.find( '\n', offset );
        compareReplacement( edges, row, old.substr( offset, ( end == old.npos ? old.size() : end ) - offset ), text, true );
        offset = end == old.npos ? old.size() : end + 1;
    }

    bool takeLine( const GitPathIndex& byGitPath, WorktreePatch& patch, std::string_view line )
    {
        if( bodyLeft > 0 )
        {
            if( line.starts_with( '-' ) || line.starts_with( '+' ) ) { const std::uint64_t left = bodyLeft; --bodyLeft; handleReplacement( patch, line, left ); return true; }
            return line.starts_with( '\\' );   // Git's missing-newline marker; anything else interrupts a -U0 hunk
        }
        if( line.starts_with( "+++ " ) )
        {
            const auto it = byGitPath.find( gitPatchHeaderPath( line.substr( 4 ) ) );
            curFileId = ( it != byGitPath.end() && patch.callables.contains( it->second ) ) ? it->second : UINT32_MAX;
            hasCurHunk = false;
            return curFileId != UINT32_MAX || line == "+++ /dev/null";
        }
        if( line.starts_with( "@@" ) )
        {
            DiffHunk h{};
            if( !parseHunkHeaderLine( std::string( line ).c_str(), h ) ) { return false; }
            bodyLeft = std::uint64_t( h.oldCount ) + h.newCount;
            ++hunksSeen;
            if( hunksSeen > kWorktreeDiffMaxHunks ) { hunkCapped = true; return false; }
            hasCurHunk = curFileId != UINT32_MAX;
            if( hasCurHunk ) { curHunk = h; patch.hunksByFile[curFileId].push_back( h ); }
        }
        return true;
    }
};

inline std::string gitDirtyTrackedStatusCmd( const std::string& root )
{
    return gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root )
         + " status --porcelain --no-renames --ignore-submodules=dirty --untracked-files=no -- . 2>/dev/null";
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

inline bool usableCallable( const Symbol& s ) noexcept
{
    return ReceiverEvidence::callableKind( s.kind ) && s.line && !s.extentSuspect && !isDocLang( s.lang );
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
        if( !listed.isStarted || listed.timedOut || listed.abandoned || listed.status != 0 || listed.lines.size() > 1 || std::chrono::steady_clock::now() >= deadline )
        {
            return PatchReadStatus::NoDiff;
        }
        if( listed.lines.empty() ) { continue; }
        const auto it = paths.find( gitUnquotePath( listed.lines.front() ) );
        if( it == paths.end() || it->second != UINT32_MAX ) { continue; }
        it->second = f;
        dirty[f] = 1;
    }
    return PatchReadStatus::Ok;
}

// Unicode composition also joins letters outside the combining-mark blocks. Git confirms the exact spelling.
inline bool hasNonAsciiByte( std::string_view path ) noexcept
{
    return std::ranges::any_of( path, []( unsigned char c ) { return c >= 0x80; } );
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
    std::vector<std::uint32_t> files;
    for( const auto& [ f, syms ] : patch.callables ) { files.push_back( f ); }
    std::ranges::sort( files );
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

inline void collectDirtyCallables( const IngestResult& ing, std::span<const char> dirty, WorktreePatch& patch )
{
    for( NodeId id = 0; id < ing.symbols.size(); ++id )
    {
        const Symbol& s = ing.symbols[id];
        if( s.fileId < dirty.size() && dirty[s.fileId] && usableCallable( s ) )
        {
            patch.callables[s.fileId].push_back( id );
        }
    }
}

inline PatchReadStatus readPatch( const IngestResult& ing, const std::string& root, WorktreePatch& patch )
{
    if( gitRootProvablyNoRepo( root ) ) { return PatchReadStatus::NoDiff; }
    const auto deadline = gitReadDeadline();
    const GitCommandLines cfg = gitCommandLinesBy( gitPartialCloneConfigCmd( root, true ), deadline );
    if( !cfg.isStarted || cfg.timedOut || cfg.abandoned ) { return PatchReadStatus::NoDiff; }
    const int code = decodedExitCode( cfg.status );
    if( !( code == 1 && cfg.lines.empty() ) && ( code != 0 || cfg.lines.empty() || gitConfigMarksPartialClone( cfg ) ) ) { return PatchReadStatus::NoDiff; }
    const GitCommandLines st = gitCommandLinesBy( gitDirtyTrackedStatusCmd( root ), deadline );
    if( !st.isStarted || st.timedOut || st.abandoned || st.status != 0 ) { return PatchReadStatus::NoDiff; }
    if( st.lines.empty() ) { return PatchReadStatus::Ok; }
    const GitCommandLines prefix = gitCommandLinesBy( gitCmd( " -C " ) + shSingleQuote( root ) + " rev-parse --show-prefix 2>/dev/null", deadline );
    if( !prefix.isStarted || prefix.timedOut || prefix.abandoned || prefix.status != 0 || prefix.lines.size() > 1 ) { return PatchReadStatus::NoDiff; }
    std::vector<char> dirty( ing.files.size(), 0 );
    const std::string base = prefix.lines.empty() ? "" : prefix.lines.front();
    GitPathIndex paths = indexedDirtyPaths( ing, base, st.lines, dirty );
    const auto status = confirmDirtySpellings( ing, root, base, paths, dirty, deadline );
    if( status != PatchReadStatus::Ok ) { return status; }
    collectDirtyCallables( ing, dirty, patch );
    return readBatches( ing, root, paths, patch, deadline );
}

inline std::uint32_t lineOfByte( const std::vector<std::size_t>& starts, std::uint32_t b ) noexcept
{
    std::size_t lo = 0, hi = starts.size();
    while( lo < hi ) { const std::size_t m = lo + ( hi - lo ) / 2; if( m >= starts.size() ) { break; } if( starts[m] <= std::size_t( b ) ) { lo = m + 1; } else { hi = m; } }
    return std::uint32_t( lo );
}

// Map a symbol's half-open byte range to exclusively owned physical lines.
inline std::pair<std::uint32_t, std::uint32_t> ownedLines( const Symbol& s, std::string_view text, const std::vector<std::size_t>& starts,
                                                           bool hasRemoved, const RemovedEdges& removed )
{
    if( s.endByte == 0 || starts.empty() ) { return { 0, 0 }; }
    std::uint32_t first = lineOfByte( starts, s.sigStartByte ), last = lineOfByte( starts, s.endByte - 1 );
    if( first == 0 || last == 0 ) { return { 0, 0 }; }
    const std::size_t lastIdx = last, prevIdx = first - 1;
    const std::size_t end     = ( lastIdx < starts.size() && starts[lastIdx] > 0 ) ? starts[lastIdx] - 1 : text.size();
    std::string_view  out     = ( s.endByte < end && end <= text.size() ) ? text.substr( s.endByte, end - s.endByte ) : std::string_view{};
    const bool        leadCode = prevIdx < starts.size() && starts[prevIdx] < s.sigStartByte && s.sigStartByte <= text.size()
                              && !trimWs( text.substr( starts[prevIdx], s.sigStartByte - starts[prevIdx] ) ).empty();
    if( leadCode || ( hasRemoved && sortutil::binarySearch( removed.prefix, first ) ) ) { ++first; }
    while( !out.empty() && std::isspace( static_cast<unsigned char>( out.back() ) ) ) { out.remove_suffix( 1 ); }
    const bool trailCode = !out.empty() && !( hasRemoved && removed.keepsComment( last, out, s.lang ) );
    if( trailCode || ( hasRemoved && sortutil::binarySearch( removed.suffix, last ) ) ) { --last; }
    return first > last ? std::pair<std::uint32_t, std::uint32_t>{ 0, 0 } : std::pair{ first, last };
}

inline bool isGeneratedWorktreePath( std::string_view p ) noexcept
{
    for( std::string_view seg : { "present/", "docs/captures/", "locale/", "min/", ".yarn/releases/" } ) { if( hasDirSegment( p, seg ) ) { return true; } }
    const std::size_t      slash = p.rfind( '/' );
    const std::string_view base  = slash == std::string_view::npos ? p : p.substr( slash + 1 );
    return isYarnPnpFileName( base ) || ( hasDirSegment( p, "migrations/" ) && isNumberedMigrationFileName( base ) )
        || base.ends_with( ".json" ) || base.starts_with( "zz_generated" ) || base.find( "_generated." ) != std::string_view::npos
        || base.find( ".generated." ) != std::string_view::npos || base.find( ".pb." ) != std::string_view::npos || base.find( ".min." ) != std::string_view::npos;
}

inline bool hunkGapBlankOrComment( std::uint32_t a, std::uint32_t b, HunkSourceText& src, bool hashComment )
{
    for( std::uint32_t ln = a; ln <= b; ++ln )
    {
        const std::string_view t = trimWs( src.line( ln ) );
        if( !t.empty() && !unusedfile::isCommentLine( t, 0, hashComment ) && !t.starts_with( "*" ) && !t.starts_with( "*/" ) ) { return false; }
    }
    return true;
}

inline bool hunkCoveredBySpans( std::vector<std::pair<std::uint32_t, std::uint32_t>>& spans, std::uint32_t hStart, std::uint32_t hEnd, HunkSourceText& src, bool hashComment )
{
    std::ranges::sort( spans );
    if( hunkFullyInBodies( spans, hStart, hEnd, src ) ) { return true; }
    std::uint32_t next = hStart;
    for( std::size_t i = 0; i < spans.size(); ++i )
    {
        if( spans[i].first > next && !hunkGapBlankOrComment( next, spans[i].first - 1, src, hashComment ) ) { return false; }
        next = std::max( next, spans[i].second + 1 );
    }
    return next > hEnd || hunkGapBlankOrComment( next, hEnd, src, hashComment );
}

inline void markInteriorDeletion( std::uint32_t newStart, std::span<const std::pair<std::uint32_t, std::uint32_t>> defs, std::vector<char>& mark )
{
    if( newStart == 0 ) { return; }
    for( std::size_t i = 0; i < defs.size() && i < mark.size(); ++i )
    {
        if( defs[i].first != 0 && defs[i].first <= newStart && newStart + 1 <= defs[i].second ) { mark[i] = 1; }
    }
}

// Per-hunk localization: keep functions hit by located hunks (allowing blank/comment gaps and newly staged files) or strict interior deletions.
inline std::vector<char> locateCallableHunks( const IngestResult& ing, HunkSourceText& src, std::span<const NodeId> syms,
                                              const std::vector<DiffHunk>& hunks, std::span<const std::pair<std::uint32_t, std::uint32_t>> defs )
{
    const bool                                           hashComment = !syms.empty() && syms[0] < ing.symbols.size() && langFacts( ing.symbols[syms[0]].lang ).hashComment;
    std::vector<char>                                    mark( syms.size(), 0 );
    std::vector<std::pair<std::uint32_t, std::uint32_t>> spans;
    std::vector<std::size_t>                             touched;
    for( const DiffHunk& h : hunks )
    {
        if( h.newCount == 0 ) { markInteriorDeletion( h.newStart, defs, mark ); continue; }
        const std::uint32_t hStart = h.newStart, hEnd = h.newStart + h.newCount - 1;
        spans.clear(); touched.clear();
        for( std::size_t i = 0; i < syms.size() && i < defs.size(); ++i )
        {
            const auto [ first, last ] = defs[i];
            if( first == 0 || first > hEnd || hStart > last ) { continue; }
            touched.push_back( i );
            spans.emplace_back( std::max( first, hStart ), std::min( last, hEnd ) );
        }
        if( spans.empty() ) { continue; }
        const bool singleNew = h.oldCount == 0 && h.newStart == 1 && hunks.size() == 1;
        if( !singleNew && !hunkCoveredBySpans( spans, hStart, hEnd, src, hashComment ) ) { continue; }
        for( const std::size_t i : touched ) { if( i < mark.size() ) { mark[i] = 1; } }
    }
    // Class entries contribute coverage, not evidence for an ordinary call. Filter after both insertion and deletion localization.
    for( std::size_t i = 0; i < syms.size(); ++i )
    {
        if( !mark[i] ) { continue; }
        const Symbol& s = ing.symbols[syms[i]];
        if( isClassEntryByName( s ) || isAccessorDeclaration( s, src ) ) { mark[i] = 0; }
    }
    return mark;
}

inline bool pathHoldsWord( std::string_view path, const std::vector<std::string>& words )
{
    if( holdsSubtokenWord( mention_detail::pathStem( path ), words ) ) { return true; }
    static constexpr std::array kSkipDirs = { std::string_view( "src" ), std::string_view( "pkg" ), std::string_view( "lib" ), std::string_view( "app" ),
                                              std::string_view( "cmd" ), std::string_view( "internal" ), std::string_view( "core" ), std::string_view( "crates" ),
                                              std::string_view( "packages" ), std::string_view( "include" ), std::string_view( "common" ), std::string_view( "util" ),
                                              std::string_view( "utils" ) };
    const std::size_t                                 lastSlash = path.rfind( '/' );
    if( lastSlash == std::string_view::npos ) { return false; }
    for( std::string_view dir = path.substr( 0, lastSlash ); !dir.empty(); )
    {
        const std::size_t      s   = dir.rfind( '/' );
        const std::string_view seg = s == std::string_view::npos ? dir : dir.substr( s + 1 );
        if( seg.size() >= kWorktreePriorMinWordLen && std::ranges::find( kSkipDirs, seg ) == kSkipDirs.end() && holdsSubtokenWord( seg, words ) ) { return true; }
        if( s == std::string_view::npos ) { break; }
        dir = dir.substr( 0, s );
    }
    return false;
}

// Verify that a plain-identifier symbol still appears in its own signature span on disk (catches same-length concurrent renames).
inline bool signatureMatchesSymbol( const Symbol& s, std::string_view text, const std::vector<std::size_t>& lineStart ) noexcept
{
    if( s.sigStartByte > s.sigEndByte || s.sigEndByte > s.endByte || s.sigStartByte >= s.endByte || s.endByte > text.size() ) { return false; }
    std::string_view bare = s.name;
    if( const std::size_t sep = bare.rfind( "::" ); sep != std::string_view::npos ) { bare = bare.substr( sep + 2 ); }
    if( const std::size_t sep = bare.find_last_of( ".#" ); sep != std::string_view::npos ) { bare = bare.substr( sep + 1 ); }
    if( bare.empty() || !std::ranges::all_of( bare, namesplit::isIdentChar ) ) { return true; }
    const std::size_t ln   = lineOfByte( lineStart, s.sigStartByte );
    const std::size_t lo   = ( ln > 0 && ln - 1 < lineStart.size() ) ? lineStart[ln - 1] : std::size_t( s.sigStartByte );
    const std::size_t hi   = s.sigEndByte > s.sigStartByte ? std::size_t( s.sigEndByte ) : std::size_t( s.endByte );
    const auto        isId = []( char c ) noexcept { return namesplit::isIdentChar( c ); };
    return lo <= hi && hi <= text.size() && namesplit::containsWordBoundedBy( text.substr( lo, hi - lo ), bare, isId );
}

struct SelectedSites
{
    std::vector<NodeId> sites, wordHits, hopHits, fileHits;

    std::string_view reason() const
    {
        const auto retained = [ & ]( NodeId id ) { return std::ranges::find( sites, id ) != sites.end(); };
        if( std::ranges::any_of( wordHits, retained ) ) { return "shares a word with the task"; }
        if( std::ranges::any_of( hopHits, retained ) ) { return "touches a leading candidate"; }
        if( std::ranges::any_of( fileHits, retained ) ) { return "is in the same file as a leading candidate"; }
        return "shares a file with another relevant edit";
    }
};
struct LeadMasks { std::vector<char> leadFile, leadHop; };
struct FileSelectCtx
{
    const IngestResult&             ing;
    const std::vector<std::string>& words;
    const LeadMasks&                masks;
    bool                            taskMentionsTest = false;
};

inline bool buildOwnedDefs( const IngestResult& ing, std::span<const NodeId> syms, HunkSourceText& src,
                            bool hasRemoved, const RemovedEdges& removed, std::vector<std::pair<std::uint32_t, std::uint32_t>>& defs )
{
    const std::string& text = src.bytes();
    defs.clear();
    defs.reserve( syms.size() );
    for( const NodeId id : syms )
    {
        if( id >= ing.symbols.size() ) { return false; }
        const Symbol& s = ing.symbols[id];
        if( !VALIDATE( signatureMatchesSymbol( s, text, src.lineStart ), "worktree-prior: ingested symbol span or name drifted on disk" ) ) { return false; }
        defs.push_back( ownedLines( s, text, src.lineStart, hasRemoved, removed ) );
    }
    return true;
}

inline bool isSkippableWorktreeFile( const IngestResult& ing, std::uint32_t f, std::string_view path, const std::string& text,
                                     bool hasRemoved, const RemovedEdges& removed )
{
    return ( hasRemoved && removed.oversized ) || defectshape::looksGenerated( path, text )
        || docparse::hasGeneratedMarker( text ) || isGeneratedWorktreePath( path ) || ing.docText.contains( f );
}

// Localize and relevance-filter one dirty file; returns false only when the on-disk source is unreadable or drifted.
inline bool selectFileSites( const FileSelectCtx& ctx, std::uint32_t f, std::span<const NodeId> syms,
                             const std::vector<DiffHunk>& hunks, const RemovedEdges* removed, SelectedSites& out )
{
    if( syms.empty() || ctx.ing.docText.contains( f ) ) { return true; }
    const std::string_view path = rootRelPath( ctx.ing, f );
    if( !ctx.taskMentionsTest && isTestPath( path ) ) { return true; }
    std::error_code ec;
    const auto      st = std::filesystem::symlink_status( diskPath( ctx.ing, f ), ec );
    if( ec ) { return false; }
    if( !std::filesystem::is_regular_file( st ) ) { return true; }
    HunkSourceText     src( ctx.ing, f );
    const std::string& text = src.bytes();
    if( text.empty() ) { return false; }
    const RemovedEdges emptyRemoved{};
    const RemovedEdges& rem = removed != nullptr ? *removed : emptyRemoved;
    if( isSkippableWorktreeFile( ctx.ing, f, path, text, removed != nullptr, rem ) ) { return true; }
    std::vector<std::pair<std::uint32_t, std::uint32_t>> defs;
    if( !buildOwnedDefs( ctx.ing, syms, src, removed != nullptr, rem, defs ) ) { return false; }
    const std::vector<char> mark = locateCallableHunks( ctx.ing, src, syms, hunks, defs );
    const std::size_t start = out.sites.size();
    const bool pathHit = pathHoldsWord( path, ctx.words ), leadFileHit = ctx.masks.leadFile[f] != 0;
    bool relevant = leadFileHit || pathHit;
    for( std::size_t i = 0; i < syms.size(); ++i )
    {
        const NodeId id = syms[i];
        if( !mark[i] || ( !ctx.taskMentionsTest && isTestSymbol( ctx.ing, id ) ) ) { continue; }
        out.sites.push_back( id );
        if( pathHit || holdsSubtokenWord( ctx.ing.symbols[id].name, ctx.words ) ) { out.wordHits.push_back( id ); relevant = true; }
        if( ctx.masks.leadHop[id] ) { out.hopHits.push_back( id ); relevant = true; }
        if( leadFileHit ) { out.fileHits.push_back( id ); }
    }
    if( !relevant ) { out.sites.resize( start ); }
    return true;
}

inline bool taskMentionsTestWords( const std::vector<std::string>& words ) noexcept
{
    return std::ranges::any_of( words, []( const std::string& w ) { return w == "test" || w == "tests" || w == "spec" || w == "testing"; } );
}

inline LeadMasks buildLeadMasks( const IngestResult& ing, const Graph& g, std::span<const NodeId> wideLead )
{
    LeadMasks masks{ std::vector<char>( ing.files.size(), 0 ), std::vector<char>( ing.symbols.size(), 0 ) };
    for( const NodeId id : wideLead )
    {
        if( id < ing.symbols.size() ) { const std::uint32_t f = ing.symbols[id].fileId; if( f < masks.leadFile.size() ) { masks.leadFile[f] = 1; } }
    }
    for( std::size_t i = 0; i < wideLead.size() && i < kWorktreePriorNamedRows; ++i )
    {
        const NodeId id = wideLead[i];
        if( id < masks.leadHop.size() ) { masks.leadHop[id] = 1; }
        given_detail::forEachNeighbour( g, id, [ & ]( NodeId nb ) { if( nb < masks.leadHop.size() ) { masks.leadHop[nb] = 1; } } );
    }
    return masks;
}

inline std::optional<SelectedSites> selectSites( const IngestResult& ing, const Graph& g, const WorktreePatch& patch,
                                                 const std::vector<std::string>& words, std::span<const NodeId> wideLead )
{
    SelectedSites              out;
    std::vector<std::uint32_t> dirtyFiles;
    dirtyFiles.reserve( patch.hunksByFile.size() );
    for( const auto& [ f, spans ] : patch.hunksByFile ) { if( f < ing.files.size() && !spans.empty() ) { dirtyFiles.push_back( f ); } }
    if( dirtyFiles.empty() ) { return out; }
    std::ranges::sort( dirtyFiles );

    const LeadMasks masks = buildLeadMasks( ing, g, wideLead );
    const FileSelectCtx ctx{ ing, words, masks, taskMentionsTestWords( words ) };
    for( const std::uint32_t f : dirtyFiles )
    {
        const auto& fileSyms = patch.callables.at( f );
        const auto          r   = patch.removedByFile.find( f );
        const RemovedEdges* rem = r != patch.removedByFile.end() ? &r->second : nullptr;
        if( !selectFileSites( ctx, f, fileSyms, patch.hunksByFile.at( f ), rem, out ) ) { return std::nullopt; }
    }
    return out;
}

// Score order fixes both the file order and the order within a file. Each round takes one more site per file.
inline void pickRoundRobinSites( const IngestResult& ing, const std::vector<float>& rank, std::vector<NodeId>& sites, std::size_t kept )
{
    std::ranges::sort( sites, [ & ]( NodeId a, NodeId b ) { return scoreRankBefore( ing, rank, a, b ); } );
    if( sites.size() <= kept ) { return; }
    std::vector<NodeId> picked;
    std::vector<std::uint32_t> files;
    for( const NodeId id : sites )
    {
        const auto f = ing.symbols[id].fileId;
        if( std::ranges::find( files, f ) != files.end() ) { continue; }
        files.push_back( f );
        picked.push_back( id );
        if( picked.size() == kept ) { break; }
    }
    while( picked.size() < kept )
    {
        for( const auto f : files )
        {
            const auto next = std::ranges::find_if( sites, [ & ]( NodeId id ) { return ing.symbols[id].fileId == f && std::ranges::find( picked, id ) == picked.end(); } );
            if( next != sites.end() ) { picked.push_back( *next ); }
            if( picked.size() == kept ) { break; }
        }
    }
    sites = std::move( picked );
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
            if( id >= seen.size() || seen[id] ) { return; }
            const SymKind kind = ing.symbols[id].kind;
            if( kind != SymKind::Function && kind != SymKind::Method ) { return; }
            seen[id] = 1;
            pool.push_back( id );
        } );
    }
    if( !allowTests ) { std::erase_if( pool, [ & ]( NodeId id ) { return isTestSymbol( ing, id ); } ); }
    return pool;
}

inline bool peerBefore( const IngestResult& ing, const GivenRelation& rel, const std::vector<float>& rank, float denom, float top, std::size_t a, std::size_t b ) noexcept
{
    if( a >= rel.pool.size() || b >= rel.pool.size() || a >= rel.rel.size() || b >= rel.rel.size() ) { return a < b; }
    const NodeId ida = rel.pool[a], idb = rel.pool[b];
    if( ida >= rank.size() || idb >= rank.size() ) { return ida < idb; }
    const float sa = rel.rel[a] / denom + rank[ida] / top, sb = rel.rel[b] / denom + rank[idb] / top;
    if( sa > sb ) { return true; }
    if( sb > sa ) { return false; }
    return canonicalSymLess( ing, ida, idb );
}

inline bool liftScore( std::vector<float>& rank, NodeId id, float cap, float share ) noexcept
{
    if( id >= rank.size() || rank[id] <= 0.0f || share <= 0.0f ) { return false; }
    const float after = rank[id] + cap * std::min( 1.0f, share );
    const bool  moved = after > rank[id];
    rank[id]          = after;
    return moved;
}

inline void protectNamedLead( const GivenRelation& rel, const std::vector<NodeId>& sites, const std::vector<std::size_t>& peers,
                              const std::vector<NodeId>& named, float top, std::vector<float>& rank ) noexcept
{
    float maxAfter = 0.0f;
    for( const NodeId id : sites ) { if( id < rank.size() ) { maxAfter = std::max( maxAfter, rank[id] ); } }
    for( const std::size_t k : peers )
    {
        if( k >= rel.pool.size() ) { continue; }
        const NodeId pid = rel.pool[k];
        if( pid < rank.size() ) { maxAfter = std::max( maxAfter, rank[pid] ); }
    }
    for( const NodeId id : named )
    {
        if( id < rank.size() && rank[id] >= top && rank[id] <= maxAfter ) { rank[id] = std::nextafter( maxAfter, std::numeric_limits<float>::max() ); }
    }
}

inline bool addBonus( const IngestResult& ing, const GivenRelation& rel, const std::vector<NodeId>& sites, float top, const std::vector<NodeId>& named, std::vector<float>& rank )
{
    float closest = 0.0f;
    for( const float r : rel.rel ) { closest = std::max( closest, r ); }
    const float              denom = std::max( closest, 0.75f ), siteCap = kWorktreePriorCapPct / 100.0f * top, peerCap = kWorktreePriorPeerCapPct / 100.0f * top;
    bool                     moved = false;
    std::vector<std::size_t> peers;
    peers.reserve( std::min( kWorktreePriorMaxPeers + 1, rel.pool.size() ) );
    for( std::size_t k = 0; k < rel.pool.size() && k < rel.rel.size(); ++k )
    {
        const NodeId id = rel.pool[k];
        if( id >= rank.size() || rank[id] <= 0.0f || rel.rel[k] <= 0.0f ) { continue; }
        if( peers.size() == kWorktreePriorMaxPeers && !peers.empty() && !peerBefore( ing, rel, rank, denom, top, k, peers[peers.size() - 1] ) ) { continue; }
        peers.push_back( k );
        for( std::size_t j = peers.size(); j > 1; --j )
        {
            const std::size_t cur = j - 1, prev = j - 2;
            if( cur >= peers.size() || prev >= peers.size() || !peerBefore( ing, rel, rank, denom, top, peers[cur], peers[prev] ) ) { break; }
            std::swap( peers[cur], peers[prev] );
        }
        if( peers.size() > kWorktreePriorMaxPeers && !peers.empty() ) { peers.pop_back(); }
    }
    for( const std::size_t k : peers ) { if( k < rel.pool.size() && k < rel.rel.size() && liftScore( rank, rel.pool[k], peerCap, rel.rel[k] / denom ) ) { moved = true; } }
    for( const NodeId id : sites ) { if( liftScore( rank, id, siteCap, 1.0f ) ) { moved = true; } }
    if( moved && !named.empty() ) { protectNamedLead( rel, sites, peers, named, top, rank ); }
    return moved;
}
}   // namespace worktree_detail

inline LensRanking::WorktreeNote applyWorktreePrior( const IngestResult& ing, const Graph& g, const std::string& root, std::string_view task,
                                                     std::vector<float>& rank, const std::vector<NodeId>& named )
{
    LensRanking::WorktreeNote out;
    std::vector<std::string>  words;
    subtokens( task, words );
    std::erase_if( words, []( const std::string& w ) { return w.size() < kWorktreePriorMinWordLen; } );
    if( rank.empty() || rank.size() != ing.symbols.size() ) { return out; }
    float                         topScore = 0.0f;
    const std::vector<NodeId>     wideLead = worktree_detail::leadingCodeRows( ing, rank, kWorktreePriorFileWindowRows, topScore );
    const std::span<const NodeId> wideSpan( wideLead );
    const std::size_t             leadLen  = wideSpan.size() < kWorktreePriorNamedRows ? wideSpan.size() : kWorktreePriorNamedRows;
    const std::span<const NodeId> lead     = leadLen <= wideSpan.size() ? wideSpan.first( leadLen ) : wideSpan;
    if( topScore <= 0.0f || worktree_detail::spellsLeadingRow( ing, lead, task, named ) ) { return out; }
    worktree_detail::WorktreePatch patch;
    const auto                     status = worktree_detail::readPatch( ing, root, patch );
    if( status == worktree_detail::PatchReadStatus::CapExceeded )
    {
        DISCLOSE( out, LensRanking::WorktreeNote::DisclosureWhy::CapExceeded, "worktree-prior: diff exceeded read cap" );
        out.text = " [working-tree prior: diff exceeds read cap, not applied]";
        return out;
    }
    if( status != worktree_detail::PatchReadStatus::Ok )
    {
        DISCLOSE( out, LensRanking::WorktreeNote::DisclosureWhy::NoDiff, "worktree-prior: no git diff to read" );
        out.text = " [working-tree prior: no git diff to read, not applied]";
        return out;
    }
    if( patch.hunksByFile.empty() ) { return out; }
    sortutil::sortUnique( words );
    auto selected = worktree_detail::selectSites( ing, g, patch, words, wideLead );
    if( !selected )
    {
        DISCLOSE( out, LensRanking::WorktreeNote::DisclosureWhy::SourceDrifted, "worktree-prior: source unreadable or drifted on disk" );
        out.text = " [working-tree prior: source unavailable, not applied]";
        return out;
    }
    auto& sites = selected->sites;
    if( sites.empty() ) { return out; }
    const std::size_t kept = std::min( sites.size(), kGivenMaxSites ), dropped = sites.size() - kept;
    worktree_detail::pickRoundRobinSites( ing, rank, sites, kept );
    const bool allowTestPeers = worktree_detail::taskMentionsTestWords( words );
    const GivenRelation relation = givenRelation( ing, g, sites, worktree_detail::siteLocalPool( ing, g, sites, allowTestPeers ) );
    if( !worktree_detail::addBonus( ing, relation, sites, topScore, named, rank ) ) { return out; }
    std::vector<std::uint32_t> files;
    for( const NodeId id : sites ) { if( id < ing.symbols.size() ) { files.push_back( ing.symbols[id].fileId ); } }
    sortutil::sortUnique( files );
    const std::string_view reason = selected->reason();
    out.status                    = LensRanking::WorktreePriorStatus::Applied;
    out.text                      = std::format( " [working-tree prior: the uncommitted change {}; {} changed function{} in {} file{}{}; bonus up to {}%]",
                                                 reason, kept, kept == 1 ? "" : "s", files.size(), files.size() == 1 ? "" : "s",
                                                 dropped ? std::format( ", {} more site{} omitted", dropped, dropped == 1 ? "" : "s" ) : std::string(), int( kWorktreePriorCapPct ) );
    return out;
}

}   // namespace rw
