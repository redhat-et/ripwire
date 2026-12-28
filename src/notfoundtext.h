#pragma once
// notfoundtext.h — BX2 FIX 9: a found="0" answer still carries the selector's plain-text occurrences (test/notfoundtextcheck.sh).
//
// WHY. fastify keys a reply property with `kReplyHijacked: Symbol( … )` — an object-literal data property, not a definition — so
// --callers, --uses and --impact each answered found="0" and nothing else (lane BS1, fastify-02), while the two files that read
// and write `reply[kReplyHijacked]` were one --grep away. A zero there is honest about the GRAPH, and silent about the text a
// reader needs next. The not-found answer of the three "who uses it" verbs now adds the whole-word lines of a bare-name selector
// (its occurrences), one row per file, labelled PLAIN TEXT (selectorrefuse.h writeNotFoundAnswer words it): found= stays 0, the exit status
// stays 1, and nothing here is counted as a call, a use or an edge.
//
// HOW. The literal scan --grep runs (grepCollect: every indexed file, tier-then-path order), then a whole-word test on each hit
// (wholeNameAt: darkflags::wholeWordAt's boundary, `$` a name byte too), reading each hit file once. Cold path only (the
// command is already failing) and bounded: kNotFoundTextFiles hit files and kNotFoundTextBytes bytes are read at most; a stop,
// an unreadable file or the grep's own collection budget makes both counts floors (counts_floor=1), never a silent short count.
// Only a bare-identifier selector seeks anything (notFoundTextTerm): a qualified one, a path or an @FILE:LINE seed does not.
#include "darkflags.h"        // readWhole / identByte — the shared lexical helpers
#include "model.h"
#include "search.h"           // grepCollect — the literal scan --grep runs
#include "selectorrefuse.h"   // NotFoundText / NotFoundAnswer — the answer this fills
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes
#include "infra/namesplit.h"   // namesplit::isIdentChar / isIdentStart — the one identifier-byte pair
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace rw
{
inline constexpr std::size_t kNotFoundTextRows  = 20;          // <text> rows printed (text_files= counts every file)
inline constexpr std::size_t kNotFoundTextFiles = 512;         // hit files read for the whole-word test
inline constexpr std::size_t kNotFoundTextBytes = 64u << 20;   // bytes read for it

// The name a selector's text evidence is sought for: the selector itself when it is a BARE identifier of 2..256 bytes (letters,
// digits, `_`, `$`, not starting with a digit); "" otherwise. A qualified selector (`Gamma::run`, `pkg.f`, `file:name`, `@F:L`) seeks
// nothing: an unknown qualifier is refused, never read as the bare name (test/qualendpointcheck.sh (h)), and its last name's text
// would be exactly that reading.
inline std::string_view notFoundTextTerm( std::string_view name ) noexcept
{
    if( name.size() < 2 || name.size() > 256 || strkern::isAsciiDigit( name.front() ) )
    {
        return {};
    }
    for( const char c : name )
    {
        if( !( namesplit::isIdentChar( c ) || c == '$' ) )
        {
            return {};
        }
    }
    return name;
}

// `hay[at, at+len)` flanked by no NAME byte — darkflags::wholeWordAt's identifier bytes and `$`, which notFoundTextTerm accepts in
// a name: `gnmScanTool` is not a whole word of `$gnmScanTool`, a different JS/TS name (CodeRabbit #1144).
inline bool wholeNameAt( std::string_view hay, std::size_t at, std::size_t len ) noexcept
{
    const auto nameByte = []( char c ) { return darkflags::identByte( static_cast<unsigned char>( c ) ) || c == '$'; };
    return ( at == 0 || !nameByte( hay[at - 1] ) ) && ( at + len >= hay.size() || !nameByte( hay[at + len] ) );
}

inline NotFoundText notFoundTextEvidence( const IngestResult& ing, std::string_view spec )
{
    NotFoundText out;
    const std::string_view term = notFoundTextTerm( spec );
    if( term.empty() )
    {
        return out;
    }
    out.term = std::string( term );
    const GrepCollection found = grepCollect( ing, out.term );
    out.floor = found.isBudgetReached || found.unreadableFiles > 0 || found.degraded;
    std::size_t readFiles = 0, readBytes = 0;
    for( std::size_t h = 0; h < found.raw.size(); )
    {
        const std::uint32_t f   = found.raw[h].fileId;
        std::size_t         end = h;
        while( end < found.raw.size() && found.raw[end].fileId == f )
        {
            ++end;   // one file's hits are contiguous (the collection's tier-then-path order)
        }
        std::optional<std::string> bytes;
        if( ++readFiles <= kNotFoundTextFiles )
        {
            bytes = darkflags::readWhole( diskPath( ing, f ) );
        }
        if( !bytes || ( readBytes += bytes->size() ) > kNotFoundTextBytes )
        {
            out.floor = true;   // past a budget, or unreadable: its lines are not counted, so the counts are floors
            h = end;
            continue;
        }
        NotFoundText::Row row;
        std::uint32_t     lastLine = 0;
        for( std::size_t k = h; k < end; ++k )
        {
            const GrepRawHit& hit = found.raw[k];
            if( hit.byteOffset < bytes->size() && wholeNameAt( *bytes, hit.byteOffset, term.size() ) && hit.line != lastLine )
            {
                lastLine = hit.line;
                row.line = row.lines == 0 ? hit.line : row.line;
                ++row.lines;
            }
        }
        if( row.lines > 0 )
        {
            out.hits += row.lines;
            ++out.files;
            if( out.rows.size() < kNotFoundTextRows )
            {
                row.path = std::string( rootRelPath( ing, f ) );
                out.rows.push_back( std::move( row ) );
            }
        }
        h = end;
    }
    return out;
}

// The text evidence a not-found answer of --callers / --uses / --impact / --defs (and their MCP twins) carries; every other answer —
// a refusal over several definitions, a path miss, --callees / --path — is left as it was. GREP-NEARMISS (8): --defs joined the
// list on session data (tmp/orch-1227/grepnear R4): a name bound by a data declaration --defs does not list (aislop's
// `export const aislopScanTool = {` at src/mcp/tools.ts:127, transmission's file-scope map `key_to_action` in gtk/Actions.cc)
// answered found="0" alone and the agent spent a grep or a native Grep to find the line; the <text> rows name it.
inline void attachNotFoundText( const IngestResult& ing, NotFoundAnswer& a )
{
    if( ( a.tag != "callers" && a.tag != "uses" && a.tag != "impact" && a.tag != "defs" ) || a.refused != 0 || a.nearMatches != 0 || !a.missing.empty() || a.echo.empty() )
    {
        return;
    }
    a.text = notFoundTextEvidence( ing, a.echo.front().second );
}
}   // namespace rw
