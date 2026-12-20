#pragma once

// clonecochange.h — --clones' cochange= column: how often git history changed a clone row's members TOGETHER.
//
// For each shown row, over the last kCloneCoChangeWindow first-parent commits: T = the commits that changed the lines of at least
// one member, C = those that changed two or more. cochange="C/T" is the row's co-change rate, a REPORT and never a gate (research
// plan 2026-12-18, Q10: clones covered 16.3 % of lines in one large study but only 0.17 % of clones were ever co-modified, so a
// clone nobody edits in step is a weaker reuse case than one edited in step every time).
//
// LINE-LEVEL, NOT FILE-LEVEL. Clone members often share a file, where "a commit touched both files" is every commit that touched
// the file. So each member is a line span, tracked BACK from the working tree: first through `git diff -U0 HEAD` (uncommitted edits
// are not a commit and are never counted), then commit by commit, newest first, through `git log --first-parent -m -U0`. A commit
// touches a member when one of its hunks changes a line of the span (or deletes lines inside it); the span is then mapped to the
// commit's parent through the same hunks. ONE git log for the whole page, limited to the members' files.
//
// The commit that added ALL of a member's lines is its birth, not an edit, so a copy pasted in alongside its original is not a co-change.
//
// FLOORS, said in the legend: tracking a member stops where its lines were born (the commit that added them all) and at a rename
// (--no-renames: a moved file is an add there, so the move is its birth); first-parent history counts a merged branch as its one
// merge commit; a span is mapped through a hunk that rewrote it to that hunk's old lines, so a member rewritten wholesale keeps the
// rewritten region's extent. The column is absent when the root is not one git work tree, and cochange_unread="1" on the root says
// git was asked and did not answer.
//
// THE BUDGET: every git read here keeps the history walk's two clocks (gitmine.h THE BUDGET, forEachGitLineBy) — cut when git writes
// nothing for gitWalkSilenceSeconds(), and one total deadline (gitWalkDeadline(), the 90 s backstop) shared by the four reads, since
// the --clones report waits for this before its first byte. A cut read is a prefix, so a cut is GitUnread: the rows are served
// without counts. A partial clone is never asked: `log -U0` reads historical blobs, which such a clone lacks and git fails on only
// after scanning the promisor pack (gitmine.h gitIsPartialClone) — that is GitUnread too, said before anything is spawned.
//
// THE SPELLING: the patch reads pin what a configuration could move — -U0 with --inter-hunk-context=0 (a configured
// diff.interHunkContext fuses nearby hunks, and the unchanged members between them read as edited), --src-prefix=a/ --dst-prefix=b/
// (diff.noprefix drops the prefix the header parse joins on), diff.algorithm=myers — and a header's path is decoded from git's
// quoted or tab-ended spelling (diffhunks.h gitPatchHeaderPath), so no configuration or file name turns a read into a silent 0/0.
//
// DETERMINISM: the window is a commit COUNT from HEAD (never a date), the log is first-parent and newest first, and every count is
// a pure function of (HEAD, working tree, the shown rows). A row's numbers do not depend on which other rows share its page: the
// window is the same 500 first-parent commits for every row, and the path limit only drops commits that touch none of them.

#include "model.h"
#include "infra/sortutil.h"   // lowerBound / binarySearch — the house ordered search (test/searchcallcheck.sh)
#include "diffhunks.h"   // DiffHunk, parseHunkHeaderLine, gitDiffHunksAllVsHead — THE zero-context hunk primitive
#include "gitmine.h"     // forEachGitLineBy, gitWalkDeadline, gitIsPartialClone, kCoBoostCommitWindow, shSingleQuote, gitCmd
#include "infra/Diagnostics.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// The window: the same last-N first-parent commits the co-change boost mines (gitmine.h kCoBoostCommitWindow).
inline constexpr std::uint32_t kCloneCoChangeWindow = kCoBoostCommitWindow;

struct CloneCoChangeCount
{
    std::uint32_t together = 0;   // C: commits that changed two or more of the row's members
    std::uint32_t touched  = 0;   // T: commits that changed at least one
};

struct CloneCoChange
{
    std::vector<CloneCoChangeCount> rows;            // one per requested row, in request order
    std::uint32_t                   windowCommits = 0;   // first-parent commits in the window (< kCloneCoChangeWindow on a shorter history)
    bool                            read   = false;  // history was read: rows are answers
    bool                            unread = false;  // git was asked and failed: no row is an answer (cochange_unread="1")

    enum class DisclosureWhy : std::uint8_t { GitUnread };
    void disclose( DisclosureWhy ) noexcept { unread = true; }   // the one reason: `read` is set only once the walk ends cleanly
};

namespace clonecochange_detail
{

// One tracked member: its file (an index into the page's path list) and its live line span, 1-based and inclusive.
struct Span
{
    std::uint32_t path  = 0;
    std::uint32_t first = 0;
    std::uint32_t last  = 0;
    std::uint32_t row   = 0;
    bool          alive = true;
};

// Does one zero-context hunk change a line of [first, last] (post-image coordinates)? A hunk with new lines changes those lines;
// a pure deletion (newCount 0, "after line newStart") changes the span only when the deleted lines sat strictly inside it.
inline bool hunkTouches( const DiffHunk& h, std::uint32_t first, std::uint32_t last ) noexcept
{
    if( h.newCount == 0 )
    {
        return first <= h.newStart && h.newStart < last;
    }
    return h.newStart <= last && first < h.newStart + h.newCount;
}

// Map one post-image line back to the pre-image through a file's hunks (sorted by newStart). A line inside a hunk lands on the
// hunk's old lines: its first (`atStart`) or its last. A line added by a pure insertion has no old line: it lands just after the
// insertion point when `atStart`, on it otherwise, so a span made only of added lines comes back empty (first > last).
inline std::uint32_t mapBack( std::span<const DiffHunk> hunks, std::uint32_t line, bool atStart ) noexcept
{
    std::int64_t shift = 0;
    for( const DiffHunk& h : hunks )
    {
        const std::uint32_t newEnd = h.newStart + h.newCount;   // one past the hunk's new lines
        if( h.newCount != 0 && line >= h.newStart && line < newEnd )
        {
            if( h.oldCount == 0 )
            {
                return atStart ? h.oldStart + 1 : h.oldStart;
            }
            return atStart ? h.oldStart : h.oldStart + h.oldCount - 1;
        }
        if( ( h.newCount == 0 ? h.newStart : newEnd - 1 ) >= line )
        {
            break;   // this hunk and every later one lie after the line
        }
        shift += std::int64_t( h.oldCount ) - std::int64_t( h.newCount );
    }
    const std::int64_t mapped = std::int64_t( line ) + shift;
    return mapped < 0 ? 0u : std::uint32_t( mapped );
}

// Step every live span of `path` back through that file's hunks of one commit (or of the working-tree diff). Returns which rows
// had a member touched, as (row, count) increments in `touches` (indexed by row).
inline void stepBack( std::vector<Span>& spans, std::uint32_t path, std::span<const DiffHunk> hunks, bool fileBorn, std::vector<std::uint32_t>* touches )
{
    for( Span& s : spans )
    {
        if( !s.alive || s.path != path )
        {
            continue;
        }
        const bool          touched = std::ranges::any_of( hunks, [ & ]( const DiffHunk& h ) { return hunkTouches( h, s.first, s.last ); } );
        const std::uint32_t first   = mapBack( hunks, s.first, true );
        const std::uint32_t last    = mapBack( hunks, s.last, false );
        s.first = first;
        s.last  = last;
        s.alive = !fileBorn && first != 0 && first <= last;   // born here: every line of the span was added by this commit
        if( touched && s.alive && touches != nullptr )
        {
            ++( *touches )[ s.row ];   // an edit; the commit that wrote the member's lines is its birth, not an edit of it
        }
    }
}

// One short git read under the walk's clocks: its non-empty lines, and `answered` false when git failed or was cut (the lines are then no answer).
struct GitLines
{
    std::vector<std::string> lines;
    bool                     answered = false;
};
inline GitLines gitLinesBy( const std::string& cmd, std::chrono::steady_clock::time_point deadline )
{
    GitLines          out;
    const GitLineRead read = forEachGitLineBy( cmd, deadline, [ & ]( std::string_view line )
    {
        if( !line.empty() )
        {
            out.lines.emplace_back( line );
        }
    } );
    out.answered = read.answered();
    return out;
}

// The window's lower bound: the first first-parent commit OUTSIDE the last kCloneCoChangeWindow (empty when the history is no longer), and
// how many first-parent commits the window holds. One rev-list.
struct WindowBound
{
    std::string   excluded;
    std::string   prefix;   // `rev-parse --show-prefix`: "" at the top level, else "dir/" — the working-tree diff spells paths from the top

    std::uint32_t commits = 0;
    bool          ok      = false;
};
inline WindowBound windowBound( const std::string& root, std::chrono::steady_clock::time_point deadline )
{
    constexpr std::uint32_t window = kCloneCoChangeWindow;
    const GitLines          out    = gitLinesBy( gitCmd( " -C " ) + shSingleQuote( root ) + " rev-list --first-parent --max-count=" + std::to_string( window + 1 )
                                                 + " HEAD 2>/dev/null", deadline );
    WindowBound b;
    b.ok = out.answered;
    if( !b.ok )
    {
        return b;
    }
    b.commits = std::uint32_t( std::min<std::size_t>( out.lines.size(), window ) );
    if( out.lines.size() > window )
    {
        b.excluded = out.lines.back();
    }
    const GitLines pre = gitLinesBy( gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root ) + " rev-parse --show-prefix 2>/dev/null", deadline );
    b.ok     = pre.answered;
    b.prefix = pre.lines.empty() ? std::string() : pre.lines.front();
    return b;
}

// The page's distinct member files, and each member as a span over them.
struct PageSpans
{
    std::vector<std::string> paths;   // root-relative, sorted, unique
    std::vector<Span>        spans;
};
inline PageSpans pageSpans( const IngestResult& ing, std::span<const std::vector<NodeId>> rowMembers )
{
    PageSpans page;
    for( const std::vector<NodeId>& members : rowMembers )
    {
        for( const NodeId id : members )
        {
            page.paths.emplace_back( rootRelPath( ing, ing.symbols[id].fileId ) );
        }
    }
    std::ranges::sort( page.paths );
    page.paths.erase( std::ranges::unique( page.paths ).begin(), page.paths.end() );
    for( std::uint32_t row = 0; row < rowMembers.size(); ++row )
    {
        for( const NodeId id : rowMembers[row] )
        {
            const Symbol&          s    = ing.symbols[id];
            const std::string_view rel  = rootRelPath( ing, s.fileId );
            const auto             at   = rw::sortutil::lowerBound( page.paths.begin(), page.paths.end(), rel );
            const std::uint32_t    last = s.line + ( s.loc > 0 ? s.loc - 1 : 0 );
            page.spans.push_back( Span{ std::uint32_t( at - page.paths.begin() ), s.line, last, row, true } );
        }
    }
    return page;
}

}   // namespace clonecochange_detail

// cochange for each row of `rowMembers` (a row's members, by NodeId). `root` is the single root the rows' paths are relative to.
inline CloneCoChange mineCloneCoChange( const std::string& root, const IngestResult& ing, std::span<const std::vector<NodeId>> rowMembers )
{
    using namespace clonecochange_detail;
    CloneCoChange out;
    out.rows.assign( rowMembers.size(), CloneCoChangeCount{} );
    if( rowMembers.empty() || !hasEnclosingGitRepo( root ) )
    {
        return out;   // not a git work tree: no column, and nothing was asked of git
    }
    if( gitIsPartialClone( root ) )
    {
        DISCLOSE( out, CloneCoChange::DisclosureWhy::GitUnread, "clones: cochange= not read on a partial clone (git log -U0 would need absent blobs)" );
        return out;
    }
    const auto        deadline = gitWalkDeadline();   // one total clock for the four reads below; each also keeps the silence clock
    const WindowBound bound    = windowBound( root, deadline );
    if( !bound.ok )
    {
        DISCLOSE( out, CloneCoChange::DisclosureWhy::GitUnread, "clones: cochange= window could not be read (git rev-list failed or was cut)" );
        return out;
    }
    out.windowCommits = bound.commits;
    PageSpans page = pageSpans( ing, rowMembers );

    // 1. the working tree back to HEAD: uncommitted edits move lines but are not a commit. One spawn for the
    //    whole tree; its paths are spelled from the git top level, so each page path is looked up under the prefix.
    HunkDiffAll       work;
    HunkDiffAllParser parseWork{ work };
    if( !forEachGitLineBy( gitDiffHunksCmd( root, {} ), deadline, [ & ]( std::string_view line ) { parseWork.take( line ); } ).answered() )
    {
        DISCLOSE( out, CloneCoChange::DisclosureWhy::GitUnread, "clones: cochange= working-tree diff could not be read (failed or cut)" );
        return out;
    }
    parseWork.finish();
    for( std::uint32_t p = 0; p < page.paths.size(); ++p )
    {
        if( const auto it = work.byPath.find( bound.prefix + page.paths[p] ); it != work.byPath.end() )
        {
            stepBack( page.spans, p, it->second, false, nullptr );
        }
    }

    // 2. HEAD back through the window, one first-parent commit at a time
    std::string pathspec;
    for( const std::string& p : page.paths )
    {
        pathspec += ' ' + shSingleQuote( p );
    }
    const std::string range = bound.excluded.empty() ? std::string( "HEAD" ) : "HEAD ^" + bound.excluded;
    const std::string cmd   = gitCmd( " -c core.quotepath=false -c diff.algorithm=myers -C " ) + shSingleQuote( root )
                            + " log --first-parent -m --no-renames --no-ext-diff --no-textconv --relative -U0 --inter-hunk-context=0"
                              " --src-prefix=a/ --dst-prefix=b/ --no-color --format=%x01%H "
                            + range + " --" + pathspec + " 2>/dev/null";
    std::vector<std::uint32_t> touches( rowMembers.size(), 0 );
    std::vector<DiffHunk>      hunks;
    std::uint32_t              filePath = UINT32_MAX;
    bool                       fileBorn = false;
    const auto flushFile = [ & ]
    {
        if( filePath != UINT32_MAX )
        {
            stepBack( page.spans, filePath, hunks, fileBorn, &touches );
        }
        hunks.clear();
        filePath = UINT32_MAX;
        fileBorn = false;
    };
    const auto flushCommit = [ & ]
    {
        flushFile();
        for( std::size_t r = 0; r < touches.size(); ++r )
        {
            out.rows[r].touched  += touches[r] >= 1 ? 1u : 0u;
            out.rows[r].together += touches[r] >= 2 ? 1u : 0u;
            touches[r] = 0;
        }
    };
    // A file's header lines (`--- a/…`, `+++ b/…`) are read only between its `diff --git` line and its first hunk: inside a hunk a
    // removed line `-- x` prints as `--- x`, which is content, not a header.
    bool              inHeader      = false;
    bool              oldWasDevNull = false;
    const GitLineRead history       = forEachGitLineBy( cmd, deadline, [ & ]( std::string_view line )
    {
        if( !line.empty() && line[0] == '\x01' )
        {
            flushCommit();
            inHeader = false;
        }
        else if( line.starts_with( "diff --git " ) )
        {
            flushFile();
            inHeader      = true;
            oldWasDevNull = false;
        }
        else if( inHeader && line.starts_with( "--- " ) )
        {
            oldWasDevNull = line == "--- /dev/null";
        }
        else if( inHeader && line.starts_with( "+++ " ) )
        {
            const std::string p  = gitPatchHeaderPath( line.substr( 4 ) );
            const auto        at = rw::sortutil::lowerBound( page.paths.begin(), page.paths.end(), p );
            filePath = at != page.paths.end() && *at == p ? std::uint32_t( at - page.paths.begin() ) : UINT32_MAX;
            fileBorn = oldWasDevNull;
            inHeader = false;
        }
        else if( DiffHunk h; filePath != UINT32_MAX && line.starts_with( "@@" ) && parseHunkHeaderLine( std::string( line ).c_str(), h ) )
        {
            hunks.push_back( h );
        }
    } );
    if( !history.answered() )
    {
        // not spawned, failed part-way, or cut by a clock: the counts so far are a prefix, and no row carries one
        DISCLOSE( out, CloneCoChange::DisclosureWhy::GitUnread, "clones: cochange= history read failed or was cut part-way" );
        return out;
    }
    flushCommit();
    out.read = true;
    return out;
}

}   // namespace rw
