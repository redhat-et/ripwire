#pragma once

// historyread.h — the ONE spelling of "the git history behind churn= and amp= could not be read in this run" (K51).
//
// The history walk (`git log` over the 18-month window) feeds two numbers every rich verb prints: churn= (--for, the
// commit count of a file) and amp= (a symbol's callers plus the files that share a commit with it). When git cannot
// finish that walk the stream is EMPTY (git never ran: not on PATH, not executable, no popen) or a newest-first PREFIX
// (git ran and stopped part-way: an unreadable object, a bad ref). Undisclosed, both numbers read as "this file never
// changed" / "no co-change partners", or as the whole window when they are only its newest part. This header is the
// disclosure for it, in the dialect of each host document, so the failure is a field of the answer, not a trace.
//
// THE ATTRIBUTE.  history_unread="1" on the root of a document that prints churn= or amp=; absent when the walk was read
// (including a read that found no commit — an unborn branch, git's own exit 128 with no HEAD: that is a measurement, and
// it stays silent). It means: churn= and the co-change half of amp= count only the commits that WERE read, so both are
// FLOORS — none read when git did not run (churn= absent, amp= callers only), the newest part of the window when it
// stopped part-way. A prefix is kept rather than dropped because a floor is still information (a file with churn="3" from
// a prefix changed at least 3 times); the attribute is what stops it reading as the full count. An absent churn= under
// the attribute is not zero churn. It does NOT mean the repository is damaged beyond that walk, that the other numbers
// in the document are affected, or that a retry will fail: the failed walk is never cached, so the next call walks again.
// A THIRD CAUSE, the budget (gitmine.h THE BUDGET): the walk read fine and was ended on purpose — git wrote nothing for the
// silence limit (a stalled git: the walk stops where git stalled), or the total time backstop or the commit cap fired — a prefix
// like the second cause and FLOORS in the same sense, except that the prefix is cached until HEAD moves. Only the backstop's
// prefix moves with machine load, so only a backstop or commit cut says two runs can differ. The comment names which cause
// this run hit. A verb that runs no history walk (a plain map, --callers) never carries it.
//
// NOT COVERED (pre-existing, deferred): the other git walks — --cochange and the MCP cochange tool, --rank-by=churn and
// --owners — do not yet tell a failed walk from an empty one (CHANGELOG, the K51 entry). A BUDGET cut of those walks IS told,
// on the CLI, by main()'s one history_cut comment after the answer (gitWalkCutsToDisclose in gitmine.h). Those walks, and
// gitLogNameOnlyRaw, also discard GitLogWalk::epochUnparsed, so a commit whose epoch field would not parse (read as 0)
// lowers a window count or an ownership row without a tell: carried with this deferral, to be disclosed at one place
// when these walks learn to say history_unread (PR #433 review, CodeRabbit on #469).
//
// ONE RENDERER (the prconverge.h rule): the forms differ only in the syntax of their host, never in what they say, so a
// new host adds a DiscloseAs case here, never a sibling function. XmlAttrs and the comment form (LegendComment) go on every
// XML root that prints the numbers; JsonKeys is the JSON twin. The comment is its own definition, so a first screen that
// carries the attribute defines it (legendcoveragecheck), and it holds no "--" digraph and no "<" (it lives in an XML comment).
// It opens `<!-- history_unread=` with the space, the house spelling of a definition (`<!-- shallow=`, `<!-- notes_degraded=`):
// glued to `<!--`, the name sat behind a '-' that no `name=` reading of a legend counts as a definition, so every cut answer
// read as undefined (HISTORY-UNREAD-LEGEND, a #688 CI flake). It carries data (the commit count, the cause), so the compact
// dialect keeps it whole. WHERE: right behind a <ctx>/<files> root (ctxRootOpen; a caller that splices attributes onto that
// open tag splices before its FIRST '>', never its last), and in the map's leading legend, before the <r> root it marks.
//
// STATE.  One process-wide report, written once by main.cpp's amp=/churn= block on the main thread, after the walks were
// joined and before any emitter runs; emitters only read it. The MCP server never runs that block, so it never sets it.
// Gate: test/qchurncheck.sh (the K51 block).

#include <cstdint>
#include <string>

#include "gitmine.h"     // gitWalkSilenceSeconds — the silence limit a silence cut names
#include "prconverge.h"   // DiscloseAs — the shared "which spelling does the host accept" enum

namespace rw
{

// The DISCLOSE sink (CONTRIBUTING §3): the roots whose walk could not be read, by cause.
struct HistoryReadReport
{
    enum class DisclosureWhy : std::uint8_t
    {
        WalkNotRun,    // git did not run (not on PATH, not executable, no popen): the root's stream is empty
        WalkStopped,   // git ran and exited non-zero part-way: the root's stream is a newest-first prefix (possibly empty)
        WalkCut,       // the budget ended the walk (gitmine.h THE BUDGET): the root's stream is a newest-first prefix
    };
    std::uint32_t unreadRoots  = 0;
    std::uint32_t notRunRoots  = 0;
    std::uint32_t stoppedRoots = 0;
    std::uint32_t cutRoots     = 0;
    std::uint32_t silencedRoots = 0;   // of cutRoots: cut because git went silent (the rest: the backstop or the commit cap)
    std::uint64_t cutCommits   = 0;   // commits the cut roots did read
    void          disclose( DisclosureWhy why ) noexcept
    {
        ++unreadRoots;
        ++( why == DisclosureWhy::WalkNotRun ? notRunRoots : why == DisclosureWhy::WalkStopped ? stoppedRoots : cutRoots );
    }
    // What one cut root read, and whether its cut was git's silence; its WalkCut disclosure follows.
    void noteCut( std::uint64_t commitsRead, bool silenced ) noexcept
    {
        cutCommits += commitsRead;
        silencedRoots += silenced ? 1u : 0u;
    }
};

inline HistoryReadReport& historyRead() noexcept
{
    static HistoryReadReport report;
    return report;
}

// The comment form when every unread root was CUT by the budget: it names each limit that fired. A silence cut stops where git stalled;
// only the backstop (or the commit cap, which shares the sentence) reaches a prefix that moves with machine load.
inline std::string renderHistoryCutComment( const HistoryReadReport& report )
{
    std::string cut = "<!-- history_unread=1: the git history walk behind churn= and amp= hit its budget after the newest "
                    + std::to_string( report.cutCommits ) + " commits, so churn= and amp= count only those: both are floors, and an absent "
                      "churn= here is not zero churn.";
    if( report.silencedRoots != 0 )
    {
        cut += " Git wrote nothing for " + std::to_string( gitWalkSilenceSeconds() ) + " s, so the walk stopped where git stalled.";
    }
    if( report.silencedRoots != report.cutRoots )
    {
        cut += " Where the total time backstop or the commit cap cut it, the prefix reached moves with machine load, so two runs can differ.";
    }
    return cut + " RIPWIRE_GIT_WALK_SILENCE_SECONDS, RIPWIRE_GIT_WALK_SECONDS and RIPWIRE_GIT_WALK_COMMITS raise the budget; a stored cut "
                 "stands until HEAD moves, and a no-cache run walks again. -->";
}

// "" when every walk was read, so a caller that appends unconditionally keeps its exact bytes on the ordinary path.
inline std::string renderHistoryUnread( DiscloseAs as )
{
    if( historyRead().unreadRoots == 0 )
    {
        return {};
    }
    if( as == DiscloseAs::XmlAttrs )
    {
        return " history_unread=\"1\"";
    }
    if( as == DiscloseAs::JsonKeys )
    {
        return ",\"history_unread\":true";
    }
    if( historyRead().cutRoots == historyRead().unreadRoots )
    {
        return renderHistoryCutComment( historyRead() );
    }
    std::string comment = "<!-- history_unread=1: the git history walk behind churn= and amp= could not be read in full in this run (";
    if( historyRead().stoppedRoots + historyRead().cutRoots == 0 )
    {
        comment += "the walk did not run), so churn= is absent and amp= counts callers only (a floor)";
    }
    else
    {
        const char* const stopped = historyRead().cutRoots == 0 ? "stopped part-way" : historyRead().stoppedRoots == 0 ? "hit its budget" : "stopped part-way or hit its budget";
        comment += historyRead().notRunRoots == 0 ? std::string( "the walk " ) + stopped : std::string( "the walk did not run for one root and " ) + stopped + " for another";
        comment += "), so churn= and amp= count only the commits that were read: both are floors";
    }
    comment += "; an absent churn= here is not zero churn. The failed walk is not cached, so the next call walks again. -->";
    return comment;
}

} // namespace rw
