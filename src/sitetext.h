#pragma once

// sitetext.h — SITE-TEXT (2026-11-29): a callers row's call-site LINES, printed beside its sites_at= tokens.
//
// A callers row prints p="file:line" (where the CALLER is defined) and sites_at="1241 1245" (where it calls the target), but
// not what those lines say. MEASURED in the 60 L4 arm-B traces (tmp/orch-1129/l4-trace-audit §4.4, grep-why §2): 23 Reads
// of a site named by line and 11 greps for the call line's text followed callers/impact pages — about 4.2 K cached tokens a
// session, nearly all of it the extra turn. This header prints the line itself, render-time: each site's file is read when
// the row is written (packBodies' rule: the index keeps no source text), so no cache format changes.
//
// THE SHAPE (only under RW_SITE_TEXT=1, and only on the bare callers verb — main.cpp's dispatch opens a SiteTextBareScope, so a
// callers document --for builds or captures (verbs_for.h, verbs_forroute.h) is unchanged; OFF the row closes "/>" exactly as
// before, byte for byte):
//   <s ... sites_at="1241 1245" src_more="N"><![CDATA[1241: self._timer.update()
//   1245: other/file.py:88: ...]]></s>
// One line per printed site, `TOKEN: text`, TOKEN being that site's own sites_at= token (a bare line in p='s file, else
// file:line), lines joined by '\n'. The text is the file line with its line end and its leading/trailing blanks removed
// (resolve.h trimWs: space, tab, CR), redacted like every served body unless --no-redact, every other byte as the file
// holds it (inner tabs included). Three changes are disclosed by src_scrubbed="1" on the row: an inner CR becomes a space
// (a raw CR would read as a second line), and appendCdataSafe's XML-illegal C0 byte -> space and invalid UTF-8 -> '?', as in
// bodies (serialize.h xmlScrubIsLossy). A "]]>" in the line is split by the CDATA encoding, which round-trips, so it is not one.
//   * at most kSiteTextPerRow printed lines a row, in sites_at= order, on the first kSiteTextRowsPerPage rows of the page that
//     have sites; the root says how many later rows with sites print none: src_rows_more="N" (absent at 0);
//   * a line longer than kSiteTextLineMaxBytes (file bytes after the trim and redaction, before the CDATA encoding) is cut
//     there and ends in "…" — backed off to the start of a valid codepoint the cap would split, and to the start of a
//     redaction marker it would split — so a decoded line longer than the cap is exactly a cut one;
//   * a site whose line is blank (a whitespace-only line) or whose file cannot be read is not printed;
//   * src_more="N" (absent at 0): N of the row's sites have no printed line, for any of the three reasons above — so the
//     printed lines plus src_more= always equal the row's site count (sites_total= when the 16-token list was cut).
// The C2 byte band (callhierarchy.h) does NOT charge the text: it is one number for every dialect and the text is XML-only,
// so the rows a page holds are the rows OFF holds; the text rides above the band.
//
// K and the width are MEASURED (fire321 jobs off the sealed set, main 9c53d4283): 375 caller rows with sites, 82.1 % hold 1
// site, 96.8 % at most 3 (K=4 adds 1.1 pt); 466 call-site lines, median 50 B trimmed, p99 79 B, 0.2 % over 100 B.
// The page cap is PRICED on the 29 --callers calls of the 60 L4 arm-B traces (tmp/orch-1129/site-text/price): text on every
// row added 38.7 KB (two who-calls pages of 121 rows); the 8 Reads a printed line would have answered all hit a line on the
// first 5 text rows of their page (3 rows keeps 5 of 8), and 5 rows cut the added bytes to 7.8 KB.

#include "editcheck.h"     // CallSiteAt / callSitesOf — the site pass this text is printed for
#include "forfilepage.h"   // filepage::FileText / loadFileText — the one read-a-file-with-its-line-table helper
#include "infra/envnumber.h" // readEnvNumber — the one env-variable reader
#include "infra/jsonesc.h" // jsonesc::utf8SeqLen — the cut backs off only over a valid sequence
#include "model.h"
#include "redact.h"        // redactInPlace — a quoted source line is redacted like any served body
#include "resolve.h"       // trimWs — the one blank-trimmer
#include "serialize.h"     // appendCdataSafe

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

inline constexpr std::size_t kSiteTextPerRow       = 3;
inline constexpr std::size_t kSiteTextRowsPerPage  = 5;
inline constexpr std::size_t kSiteTextLineMaxBytes = 100;

// The measurement arm's switch: RW_SITE_TEXT=1 exactly (any other value, or unset, is OFF). Read once per process.
inline bool siteTextOn() noexcept
{
    static const bool on = readEnvNumber( "RW_SITE_TEXT" ).text == "1";   // exactly "1": unset, "0" or any other text is OFF
    return on;
}

// True while the BARE callers verb runs (main.cpp's dispatch), false for a callers document --for builds or captures.
inline bool& siteTextBareCall() noexcept
{
    thread_local bool bare = false;
    return bare;
}

class SiteTextBareScope
{
public:
    SiteTextBareScope() noexcept : m_prev( siteTextBareCall() ) { siteTextBareCall() = true; }
    ~SiteTextBareScope() { siteTextBareCall() = m_prev; }
    SiteTextBareScope( const SiteTextBareScope& )            = delete;
    SiteTextBareScope& operator=( const SiteTextBareScope& ) = delete;

private:
    bool m_prev;
};

// The switch AND the bare verb: what every SITE-TEXT emission and its redaction report test.
inline bool siteTextActive() noexcept
{
    return siteTextOn() && siteTextBareCall();
}

// Where a line of `text` (longer than `cap`) is cut: at `cap`, backed off to the start of a VALID UTF-8 sequence that spans it
// (at most 3 bytes; stray continuation bytes, e.g. a Latin-1 run, are cut at the cap and the scrub prints them as '?'), then to
// the start of a "[REDACTED:" marker the cut would split.
inline std::size_t siteTextCut( std::string_view text, std::size_t cap )
{
    EXPECTS( cap < text.size(), "only a line longer than the cap is cut" );
    std::size_t cut = cap;
    for( std::size_t k = 1; k <= 3 && k <= cap; ++k )
    {
        const std::size_t   at = cap - k;
        const unsigned char c  = static_cast<unsigned char>( text[at] );
        if( ( c & 0xC0 ) == 0x80 )
        {
            continue;   // a continuation byte: its lead, if any, is further back
        }
        const int len = jsonesc::utf8SeqLen( text.data(), at, text.size() );
        if( c >= 0xC0 && len > 0 && at + std::size_t( len ) > cap )
        {
            cut = at;
        }
        break;
    }
    // a marker that STARTS before the cut and has not closed by it (searched in the whole line: the part before the cut may
    // hold only "[REDA")
    for( std::size_t open = text.find( "[REDACTED:" ); open != std::string_view::npos && open < cut; open = text.find( "[REDACTED:", open + 1 ) )
    {
        const std::size_t close = text.find( ']', open );
        if( close == std::string_view::npos || close >= cut )
        {
            cut = open;
            break;
        }
    }
    return cut;
}

// One site line as the row prints it, and whether printing it changed a byte the reader cannot recover (src_scrubbed=).
struct SiteTextLine
{
    std::string text;
    bool        scrubbed;
};

// One raw file line (without its '\n'): redacted, trimmed, inner CR -> space, capped. nullopt when it is blank.
inline std::optional<SiteTextLine> siteTextLine( std::string_view raw, RedactCounts* redact )
{
    if( trimWs( raw ).empty() )
    {
        return std::nullopt;
    }
    std::string line( raw );
    redactInPlace( line, redact );   // before the trim and the cut: the rules read the whole line, as a body's do
    SiteTextLine out{ std::string( trimWs( line ) ), false };
    for( char& c : out.text )
    {
        if( c == '\r' )
        {
            c            = ' ';    // a raw CR inside the line would read as a line break
            out.scrubbed = true;
        }
    }
    if( out.text.size() > kSiteTextLineMaxBytes )
    {
        out.text.resize( siteTextCut( out.text, kSiteTextLineMaxBytes ) );
        out.text += "\xE2\x80\xA6";   // "…": the cut is marked on the line it cut
    }
    out.scrubbed = out.scrubbed || xmlScrubIsLossy( out.text );
    return out;
}

// The files a page's site lines come from, each read once (a page's rows mostly share none, so the cache is small).
class SiteTextFiles
{
public:
    explicit SiteTextFiles( const IngestResult& ing ) : m_ing( ing ) {}

    // One page row with sites asks for its lines: true for the first kSiteTextRowsPerPage asks, false after.
    bool takeRow() noexcept
    {
        if( m_rows >= kSiteTextRowsPerPage )
        {
            return false;
        }
        ++m_rows;
        return true;
    }

    // Line `line` (1-based) of file `fileId` without its line end, or nullopt when the file cannot be read or is shorter.
    std::optional<std::string_view> line( std::uint32_t fileId, std::uint32_t line )
    {
        const filepage::FileText& t = textOf( fileId );
        if( !t.read || line < 1 || line > t.lineCount )
        {
            return std::nullopt;
        }
        std::string_view l = t.line( line );
        if( l.ends_with( '\n' ) )
        {
            l.remove_suffix( 1 );
        }
        return l;
    }

private:
    const filepage::FileText& textOf( std::uint32_t fileId )
    {
        for( const auto& [ id, text ] : m_files )
        {
            if( id == fileId )
            {
                return text;
            }
        }
        EXPECTS( fileId < m_ing.files.size(), "a site's file is an indexed file" );
        return m_files.emplace_back( fileId, filepage::loadFileText( m_ing, fileId ) ).second;
    }

    const IngestResult&                                     m_ing;
    std::size_t                                             m_rows = 0;   // page rows with sites that took their lines
    std::vector<std::pair<std::uint32_t, filepage::FileText>> m_files;   // first-use order; a page reads a few dozen at most
};

// How one callers row CLOSES. "/>" when the switch is off or the row has no site (byte-identical to the row before this
// header); otherwise the row's src_more= (when some site has no printed line) and, when any line is printed, its CDATA
// child and "</s>". `mine` is the row's slice of the site pass (callSitesOf), `tokens` its sites_at= tokens (callSiteTokens:
// tokens[i] spells mine[i], the first kCallSitesPerRowCap of them).
inline std::string siteTextRowClose( std::span<const CallSiteAt> mine, std::span<const std::string> tokens, SiteTextFiles& files,
                                     RedactCounts* redact )
{
    if( !siteTextActive() || mine.empty() || !files.takeRow() )
    {
        return "/>";   // OFF, no site, or past the page's kSiteTextRowsPerPage rows (src_rows_more= on the root says so)
    }
    EXPECTS( tokens.size() == std::min( mine.size(), kCallSitesPerRowCap ), "one token per listed site" );
    static_assert( kSiteTextPerRow <= kCallSitesPerRowCap, "a printed line's token is always a listed one" );
    std::string body;
    std::size_t printed  = 0;
    bool        scrubbed = false;
    for( std::size_t i = 0; i < mine.size() && printed < kSiteTextPerRow; ++i )
    {
        const std::optional<std::string_view> raw  = files.line( mine[i].fileId, mine[i].line );
        const std::optional<SiteTextLine>     text = raw ? siteTextLine( *raw, redact ) : std::nullopt;
        if( !text )
        {
            continue;   // blank or unreadable: counted in src_more= below
        }
        if( printed > 0 )
        {
            body += '\n';
        }
        appendCdataSafe( tokens[i], body );
        body += ": ";
        appendCdataSafe( text->text, body );
        scrubbed = scrubbed || text->scrubbed || xmlScrubIsLossy( tokens[i] );
        ++printed;
    }
    const std::size_t more = mine.size() - printed;
    std::string       out  = more > 0 ? " src_more=\"" + std::to_string( more ) + "\"" : std::string();
    if( printed == 0 )
    {
        return out + "/>";
    }
    out += scrubbed ? " src_scrubbed=\"1\"><![CDATA[" : "><![CDATA[";
    out += body;
    out += "]]></s>";
    ENSURES( printed <= kSiteTextPerRow && printed + more == mine.size(), "printed lines plus src_more= are the row's sites" );
    return out;
}

// The root's src_rows_more=" N" for a page whose rows with sites `tokens` lists (RowCallSites::tokens over the page's rows):
// the rows with sites past the first kSiteTextRowsPerPage, which print no line. "" when OFF or none is past the cap.
inline std::string siteTextRootAttrXml( std::span<const std::vector<std::string>> tokens )
{
    if( !siteTextActive() )
    {
        return {};
    }
    const std::size_t withSites = std::size_t( std::count_if( tokens.begin(), tokens.end(), []( const std::vector<std::string>& t ) { return !t.empty(); } ) );
    return withSites > kSiteTextRowsPerPage ? " src_rows_more=\"" + std::to_string( withSites - kSiteTextRowsPerPage ) + "\"" : std::string();
}

}   // namespace rw
