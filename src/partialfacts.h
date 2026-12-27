#pragma once

// partialfacts.h — does a file whose facts are PARTIAL spell a name? (audit 12-27 F8)
//
// A file the ingest rows `--skipped why=extract-partial` (a syntax tree deeper than the query engine's depth range, an
// extraction pass stopped at a nesting bound, a missing tags query) may hold a call the index never captured, so a callers
// count of a name that file spells is no total. F8 measured the silent case: a 70 000-term expression chain answered
// `--callers=foo` count=0 graph_unresolved=0 while the grep verb found the call. Two readers ask this one question:
// countfloor.h callerFloors (callers_floor=) and answergrade.h cheapFamilies (set=floor why=degraded), and the safe-delete
// verb's risk= reading. It lives here, not in degradedscan.h, because both readers sit below serialize.h, which
// degradedscan.h's lexical helpers (darkflags.h) include — this header needs only the model and the whole-file reader.
//
// Conservative in every direction it cannot see: a capped row list (files past the per-class row cap), a row whose path is
// not an indexed file (a relabelled workspace member), an unreadable file or a spent budget all answer YES — so a NO is a
// read of every partial file. A tree with no partial file (every ordinary corpus) reads nothing and answers NO, which keeps
// every answer there byte-identical.

#include "docparse.h"          // docparse::detail::readWholeFile — the whole-file reader answergrade.h already uses
#include "infra/namesplit.h"   // namesplit::isIdentChar — the C-locale identifier byte
#include "model.h"             // IngestResult, CrawlSkips, diskPath

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace rw
{

inline constexpr std::size_t kPartialScanFiles = 32;         // degradedscan.h's budget: kDegradedScanFiles / kDegradedScanBytes
inline constexpr std::size_t kPartialScanBytes = 8u << 20;

inline bool partialFileNamesWord( const IngestResult& ing, std::string_view name )
{
    const CrawlSkips& cs = ing.crawlSkips;
    if( cs.extractPartialFiles == 0 || name.empty() )
    {
        return false;
    }
    if( cs.extractPartial.size() < cs.extractPartialFiles || cs.extractPartial.size() > kPartialScanFiles )
    {
        return true;   // a file without a row, or past the file budget: unread, so it may name it
    }
    std::size_t scannedBytes = 0;
    for( const SkippedFile& row : cs.extractPartial )
    {
        const auto at = std::ranges::find( ing.files, row.path );
        if( at == ing.files.end() )
        {
            return true;
        }
        const std::optional<std::string> bytes = docparse::detail::readWholeFile( diskPath( ing, std::uint32_t( at - ing.files.begin() ) ) );
        if( !bytes || ( scannedBytes += bytes->size() ) > kPartialScanBytes )
        {
            return true;
        }
        const std::string_view hay( *bytes );
        for( std::size_t hit = hay.find( name ); hit != std::string_view::npos; hit = hay.find( name, hit + 1 ) )
        {
            const bool openLeft  = hit == 0 || !namesplit::isIdentChar( hay[hit - 1] );
            const bool openRight = hit + name.size() >= hay.size() || !namesplit::isIdentChar( hay[hit + name.size()] );
            if( openLeft && openRight )
            {
                return true;
            }
        }
    }
    return false;
}

}   // namespace rw
