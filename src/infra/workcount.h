#pragma once
// workcount.h — one test-only work counter step: a pass (or an ask) plus what it walked (bytes, index entries).
//
// The counters it feeds are read by gates (never by an answer) to prove a cost is linear by COUNT, not by a clock:
// cppscopechain.h's brace-lex passes (test/defsdeclfoldlinearcheck.sh) and valuerefindex.h's per-function index lookups
// (test/vribysymbolcheck.sh). Relaxed atomics: counts only, no ordering with anything else.
//
// The same counters also ride each MCP request-timing line as one request's share (WorkField / WorkDeltas below).

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

inline void noteWork( std::atomic<std::uint64_t>& passes, std::atomic<std::uint64_t>& walked, std::uint64_t amount ) noexcept
{
    passes.fetch_add( 1, std::memory_order_relaxed );
    walked.fetch_add( amount, std::memory_order_relaxed );
}

// ── one request's share of the counters (the MCP request-timing line) ──────────────────────────────────────────────
// The counters only grow and are process-wide, so a request's work is a difference: read every field before the
// request, read it again after, print the gap. A WorkField is one key summing up to four counters (valuerefindex.h keeps
// an ask counter per lookup kind; the line reports their total). Process-wide means a background worker's adds during
// the request (the qsnap prefetch thread) land in it too: the delta is what the process did while the request ran.
struct WorkField
{
    std::string_view                                  key;
    std::array<const std::atomic<std::uint64_t>*, 4> parts {};
    std::uint64_t total() const noexcept
    {
        std::uint64_t sum = 0;
        for( const auto* part : parts )
        {
            sum += part != nullptr ? part->load( std::memory_order_relaxed ) : 0;
        }
        return sum;
    }
};

class WorkDeltas
{
public:
    WorkDeltas() = default;
    explicit WorkDeltas( std::span<const WorkField> fields ) : m_fields( fields ), m_at0( fields.size() )
    {
        std::ranges::transform( fields, m_at0.begin(), &WorkField::total );
    }
    // " key=delta" per field, in list order. Every key is printed, 0 included, so the field set never depends on the request.
    void appendTo( std::string& line ) const
    {
        for( std::size_t i = 0; i < m_fields.size(); ++i )
        {
            line += ' ';
            line += m_fields[i].key;
            line += '=';
            line += std::to_string( m_fields[i].total() - m_at0[i] );
        }
    }

private:
    std::span<const WorkField> m_fields;
    std::vector<std::uint64_t> m_at0;
};

}   // namespace rw
