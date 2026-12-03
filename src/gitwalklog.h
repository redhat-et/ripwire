#pragma once

// gitwalklog.h — a git history walk seen from outside while it runs (WALK-CLOCK-SILENCE, owner 2026-12-02: "get timestamp when git
// starts, get timestamp when git done, log time if greater than 30 sec").
//
// Every history walk (gitmine.h forEachGitLogRecord: the one place all six walks pass through) carries a GitWalkWatch. It takes a
// wall-clock timestamp when git starts, is ticked by the read loop once per block and at least every 100 ms while none arrives
// (PipeFieldReader::onPoll), and is told how the walk ended. It does two things, both best-effort, neither on stdout:
//
// THE SLOW-WALK LOG. `gitwalk.log` in the per-user cache dir (cachedir.h cacheDirLadder, mode 0700), tab-separated:
//
//   start_utc  end_utc  seconds  commits  outcome  repo_root  git_cmd_kind  longest_silence
//
//   start_utc / end_utc   ISO-8601 UTC (system_clock), to the second; end_utc is `-` on a `running` line
//   seconds               time since git started, on steady_clock, to 0.1 s
//   commits               commits the walk had visited
//   outcome               running | complete | silence_cut | total_cap | commit_cap | failed (git exited non-zero) | abandoned (the
//                         process stopped it)
//   repo_root             the root the walk ran in, as given (a tab or line break in it is printed as a space)
//   git_cmd_kind          which walk: churn | cochange | owners | decay | churn_counts | day_window (gitmine.h GitWalkKind)
//   longest_silence       the longest wait for git's next bytes so far, to 0.1 s: the number a silence limit is tuned from
//
// The moment a walk has run longer than the threshold (RIPWIRE_GIT_WALK_LOG_SECONDS, gitmine.h kGitWalkLogThresholdSeconds; 0 = at
// once) it appends a `running` line; when it ends it appends its end line. So a slow walk leaves two lines, a fast one none, and a
// `running` line with no end line after it (same start_utc, root and kind) is a process that was killed mid-walk — an agent's tool
// timeout, typically, which used to leave no trace. BOUNDED: past kGitWalkLogMaxBytes the file is renamed to `gitwalk.log.1`
// (replacing an older one) before a line is written, so it never holds much more than twice that. One write of one short line on an
// O_APPEND descriptor, so lines from concurrent walks and processes do not interleave; two processes rotating at once can drop one
// .1 file. A failed open, rename or write is ignored. The name does not start with `ripwire-`, so the cache-blob sweeps
// (quality.h evictOldCacheFamily) never count or evict it.
//
// THE PROGRESS LINE, for a person at a terminal only. When stderr is a TTY, every kGitWalkProgressEverySeconds the walk overwrites
// one stderr line (`\r`) with `ripwire: reading git history… 41,200 commits, 30 s`, and blanks it when the walk ends. When stderr is
// not a TTY (an agent's capture, a pipe, a file, an MCP or LSP host's log) it prints nothing at all, so no answer and no captured
// stderr changes by a byte.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>

#include "cachedir.h"     // rw::cacheDirLadder — the per-user 0700 cache dir
#include "infra/emit.h"   // rw::emitTo — the progress line
#include "infra/os.h"     // rw::os — open/write/close/stat/rename/isatty, rebased on Windows

namespace rw
{

inline constexpr std::uint64_t kGitWalkLogMaxBytes          = 1048576;   // rotate the slow-walk log to .1 past 1 MiB
inline constexpr std::uint64_t kGitWalkProgressEverySeconds = 10;        // the terminal progress line's period (TTY stderr only)

inline std::string isoUtcSeconds( std::chrono::system_clock::time_point at )
{
    const auto                        secs = std::chrono::floor<std::chrono::seconds>( at );
    const auto                        day  = std::chrono::floor<std::chrono::days>( secs );
    const std::chrono::year_month_day ymd{ day };
    const std::chrono::hh_mm_ss       hms{ secs - day };
    return std::format( "{:04}-{:02}-{:02}T{:02}:{:02}:{:02}Z", int( ymd.year() ), unsigned( ymd.month() ), unsigned( ymd.day() ),
                        hms.hours().count(), hms.minutes().count(), hms.seconds().count() );
}

inline double secondsOf( std::chrono::steady_clock::duration span )
{
    return double( std::chrono::duration_cast<std::chrono::milliseconds>( span ).count() ) / 1000.0;
}

// 41200 -> "41,200": the progress line is read by a person.
inline std::string groupedThousands( std::uint64_t value )
{
    std::string digits = std::to_string( value );
    for( std::size_t at = digits.size(); at > 3; at -= 3 )
    {
        digits.insert( at - 3, 1, ',' );
    }
    return digits;
}

inline void appendGitWalkLogLine( const std::string& path, std::string_view line )
{
    os::stat_t st{};
    if( os::stat( path.c_str(), &st ) == 0 && std::uint64_t( st.st_size ) >= kGitWalkLogMaxBytes )
    {
        (void)os::rename( path.c_str(), ( path + ".1" ).c_str() );
    }
    const int fd = os::open( path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600 );
    if( fd < 0 )
    {
        return;
    }
    (void)os::write( fd, line.data(), line.size() );
    (void)os::close( fd );
}

inline std::string gitWalkLogPath() { return cacheDirLadder() + "/gitwalk.log"; }

class GitWalkWatch
{
public:
    using Clock = std::chrono::steady_clock;

    // `logThresholdSeconds`: the running/end lines' threshold (0 = every walk). `progressToTerminal`: stderr is a TTY.
    GitWalkWatch( std::string_view root, std::string_view kind, std::uint64_t logThresholdSeconds, bool progressToTerminal )
        : root_( root ), kind_( kind ), threshold_( std::chrono::seconds( logThresholdSeconds ) ), progress_( progressToTerminal ),
          startedWall_( std::chrono::system_clock::now() ), startedAt_( Clock::now() ),
          nextProgressAt_( startedAt_ + std::chrono::seconds( kGitWalkProgressEverySeconds ) )
    {
        for( char& c : root_ )
        {
            if( c == '\t' || c == '\n' || c == '\r' )
            {
                c = ' ';   // one field, one line
            }
        }
    }

    // From the read loop: the `running` line once the threshold is crossed, and the progress line on its period.
    void tick( std::uint64_t commits, Clock::duration longestSilence )
    {
        const Clock::time_point now     = Clock::now();
        const Clock::duration   elapsed = now - startedAt_;
        if( !runningLogged_ && elapsed > threshold_ )
        {
            runningLogged_ = true;
            appendGitWalkLogLine( gitWalkLogPath(), line( "-", elapsed, commits, "running", longestSilence ) );
        }
        if( progress_ && now >= nextProgressAt_ )
        {
            const std::string text = std::format( "ripwire: reading git history… {} commits, {} s", groupedThousands( commits ),
                                                  std::chrono::duration_cast<std::chrono::seconds>( elapsed ).count() );
            rw::emitTo( stderr, "\r{}", text );
            std::fflush( stderr );
            shownBytes_     = std::max( shownBytes_, text.size() );
            nextProgressAt_ = now + std::chrono::seconds( kGitWalkProgressEverySeconds );
        }
    }

    // The walk ended (end of stream or a cut): blank the progress line, then the end line if the walk was slow.
    void finish( std::uint64_t commits, Clock::duration longestSilence, std::string_view outcome )
    {
        const Clock::duration elapsed = Clock::now() - startedAt_;
        if( shownBytes_ != 0 )
        {
            rw::emitTo( stderr, "\r{}\r", std::string( shownBytes_, ' ' ) );
            std::fflush( stderr );
        }
        if( runningLogged_ || elapsed > threshold_ )
        {
            appendGitWalkLogLine( gitWalkLogPath(), line( isoUtcSeconds( std::chrono::system_clock::now() ), elapsed, commits, outcome, longestSilence ) );
        }
    }

private:
    std::string line( std::string_view endedUtc, Clock::duration elapsed, std::uint64_t commits, std::string_view outcome,
                      Clock::duration longestSilence ) const
    {
        return std::format( "{}\t{}\t{:.1f}\t{}\t{}\t{}\t{}\t{:.1f}\n", isoUtcSeconds( startedWall_ ), endedUtc, secondsOf( elapsed ), commits, outcome,
                            root_, kind_, secondsOf( longestSilence ) );
    }

    std::string                           root_;
    std::string_view                      kind_;
    Clock::duration                       threshold_;
    bool                                  progress_;
    std::chrono::system_clock::time_point startedWall_;
    Clock::time_point                     startedAt_;
    Clock::time_point                     nextProgressAt_;
    bool                                  runningLogged_ = false;
    std::size_t                           shownBytes_    = 0;   // the widest progress line shown, blanked at the end
};

} // namespace rw
