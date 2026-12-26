#pragma once

// pipefields.h — the NUL-framed read of a popen'd stream that can keep a deadline.
//
// `git log -z` terminates every --format field and --name-only path with NUL instead of '\n', and an EMPTY field is the record
// boundary, so a field is what gets read. This reads the pipe's descriptor itself, in blocks, because a read through stdio cannot
// keep a deadline against a git that stopped writing. Between blocks, and at least every 100 ms while none arrives, it checks
// `abandon` (the walkers' stop-at-the-next-unit contract, gitmine.h), `deadline` (a TOTAL cap: `timedOut`) and `silence` (no
// byte for that long: `silenced`; every block read restarts that clock, and zero turns it off). Any one drops a partial field and
// reads as end of stream, so a caller that must tell them apart consults the flag, `timedOut` and `silenced`. An end of stream
// inside a field returns that field: a final unterminated field counts. The owner closes the pipe, which is what ends the child.
// `longestSilence` is the longest wait between two blocks (or before the first), which is what a silence limit is tuned from.
// `onPoll`, when set, runs once per block and at least every 100 ms while none arrives, so a caller can watch a long read go by
// (the walk's still-running log line and its terminal progress line, gitwalklog.h) without a thread of its own.
// `separator` is the byte that ends a field: NUL for `git log -z`, '\n' for a stream that has no -z form (a `-U0` patch, whose
// hunk lines are newline-ended whatever -z says: gitmine.h forEachGitLineBy), so a line read keeps the same two clocks.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "os.h"   // rw::os::pipeReadSome

namespace rw
{

class PipeFieldReader
{
public:
    using Clock = std::chrono::steady_clock;

    // The two clocks a read keeps: a total `deadline`, and `silence`, the longest the stream may write nothing (zero: no limit).
    struct Clocks
    {
        Clock::time_point deadline = Clock::time_point::max();
        Clock::duration   silence  = Clock::duration::zero();
    };

    bool            timedOut       = false;   // the total deadline passed
    bool            silenced       = false;   // the stream wrote nothing for `silence`
    bool            byteCapped     = false;   // total bytes delivered exceeded `maxBytes` (when > 0)
    Clock::duration longestSilence = Clock::duration::zero();
    std::function<void()> onPoll;

    char            separator      = '\0';   // the byte that ends a field (above); set before the first next()
    std::size_t     maxBytes       = 0;      // optional hard cap on total bytes read (0 = unbounded)

    PipeFieldReader( std::FILE* pipe, const std::atomic<bool>* abandon, Clocks clocks )
        : pipe_( pipe ), abandon_( abandon ), deadline_( clocks.deadline ), silence_( clocks.silence ), lastBlockAt_( Clock::now() ), block_( 64u * 1024u ) {}

    bool next( std::string& field )
    {
        field.clear();
        bool readAny = false;
        for( ;; )
        {
            if( pos_ == len_ && !refill() )
            {
                return readAny && !stopping();
            }
            readAny        = true;
            const int step = takeChunk( field );
            if( step != 0 )
            {
                return step > 0;
            }
        }
    }

private:
    // Consume up to the next separator in block_; returns 1 if separator found, 0 if more blocks needed, -1 on cap.
    int takeChunk( std::string& field )
    {
        const std::span<const char> buf( block_ );
        const std::size_t           avail = len_ <= buf.size() ? len_ : buf.size(), start = pos_ <= avail ? pos_ : avail;
        std::size_t                 sep   = start;
        while( sep < avail && sep < buf.size() && buf[sep] != separator ) { ++sep; }
        const bool        found = sep < avail;
        const std::size_t span  = sep - start, cost = found ? ( span + 1 ) : span;
        if( maxBytes > 0 && ( cost > maxBytes || bytesRead_ > maxBytes - cost ) ) { byteCapped = true; field.clear(); return -1; }
        bytesRead_ += cost;
        if( start <= buf.size() && span <= buf.size() - start )
        {
            field.reserve( field.size() + span );
            for( const char ch : buf.subspan( start, span ) ) { field.push_back( ch ); }
        }
        pos_ = found ? ( sep + 1 ) : avail;
        return found ? 1 : 0;
    }
    bool stopping() const noexcept { return timedOut || silenced || byteCapped || ( abandon_ != nullptr && abandon_->load( std::memory_order_relaxed ) ); }

    // The next moment a clock decides: the total deadline, or the silence limit counted from the last block.
    Clock::time_point nextStop() const noexcept
    {
        return silence_ == Clock::duration::zero() ? deadline_ : std::min( deadline_, lastBlockAt_ + silence_ );
    }

    bool refill()
    {
        constexpr std::int64_t kPollMs = 100;
        pos_ = len_ = 0;
        while( !stopping() )
        {
            if( onPoll )
            {
                onPoll();
            }
            const auto now = Clock::now();
            longestSilence = std::max( longestSilence, now - lastBlockAt_ );
            if( now >= deadline_ )
            {
                timedOut = true;
                return false;
            }
            // Silence is decided only by a poll that found the pipe EMPTY: a reader that was itself descheduled past the limit reads what
            // git wrote meanwhile first (a wait of at least 1 ms), so a starved reader is never mistaken for a silent git.
            const Clock::duration waitFor = std::clamp( nextStop() - now, Clock::duration::zero(), Clock::duration( std::chrono::milliseconds( kPollMs ) ) );
            const std::int64_t    leftMs  = std::chrono::duration_cast<std::chrono::milliseconds>( waitFor ).count() + 1;
            const long got = os::pipeReadSome( pipe_, block_.data(), block_.size(), static_cast<int>( leftMs ) );
            if( got == os::kPipeNothingYet )
            {
                silenced = silence_ != Clock::duration::zero() && Clock::now() >= lastBlockAt_ + silence_;
                continue;
            }
            const auto arrived = Clock::now();
            longestSilence = std::max( longestSilence, arrived - lastBlockAt_ );
            lastBlockAt_   = arrived;
            if( got <= 0 )
            {
                return false;
            }
            len_ = static_cast<std::size_t>( got );
            return true;
        }
        return false;
    }

    std::FILE*               pipe_;
    const std::atomic<bool>* abandon_;
    Clock::time_point        deadline_;
    Clock::duration          silence_;
    Clock::time_point        lastBlockAt_;   // when the last block (or EOF) arrived; the reader's construction before the first
    std::vector<char>        block_;
    std::size_t              pos_       = 0;
    std::size_t              len_       = 0;
    std::size_t              bytesRead_ = 0;
};

} // namespace rw
