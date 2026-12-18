#pragma once
// workcount.h — one test-only work counter step: a pass (or an ask) plus what it walked (bytes, index entries).
//
// The counters it feeds are read by gates (never by an answer) to prove a cost is linear by COUNT, not by a clock:
// cppscopechain.h's brace-lex passes (test/defsdeclfoldlinearcheck.sh) and valuerefindex.h's per-function index lookups
// (test/vribysymbolcheck.sh). Relaxed atomics: counts only, no ordering with anything else.

#include <atomic>
#include <cstdint>

namespace rw
{

inline void noteWork( std::atomic<std::uint64_t>& passes, std::atomic<std::uint64_t>& walked, std::uint64_t amount ) noexcept
{
    passes.fetch_add( 1, std::memory_order_relaxed );
    walked.fetch_add( amount, std::memory_order_relaxed );
}

}   // namespace rw
