#pragma once
#include "emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings


// jsonesc.h — A4-F27: the ONE canonical JSON string-escaping core, unifying three near-clone
// escapers (mcp.h's mcpdetail::jsonEscape, ccjson.h's ccJsonEscape, htmlexport.h's jsonEscape;
// --clones found them 0.92-similar). All three agree on the mandatory JSON set (control chars,
// `"`, `\`) — they diverge on exactly two axes, which this core takes as parameters instead of
// re-deriving per surface:
//
//   escapeAngleAmp — also escape `<` `>` `&` as \uXXXX. mcp's output never lands inside HTML/XML
//     markup (it's a JSON-RPC stdio protocol), so it skips this. ccjson's cc.json can be consumed
//     by tooling that re-embeds it in a page, and htmlexport's JSON is emitted literally inside an
//     inline <script> block where a bare `</script` would terminate the element early — both need
//     the hardening. Reason held on inspection; kept as a flag rather than dropped.
//
//   validateUtf8 — scrub invalid UTF-8 (bad lead byte, bad continuation, overlong, surrogate,
//     >U+10FFFF) to U+FFFD instead of passing raw bytes (A4-F20: source files can contain
//     arbitrary/Latin-1 bytes; one such byte in a non-validating escaper corrupts the whole
//     JSON-RPC/JSON-export response into invalid UTF-8 for a strict client parser). mcp.h and
//     ccjson.h already validate; htmlexport.h's escaper now validates too (follow-up fix: it
//     used to pass bytes ≥0x80 through raw, byte-for-byte — the same gap class A4-F20 named for
//     ccjson). Fixed by flipping `validateUtf8=true` for htmlexport's escapeHtml() below; this
//     CHANGES emitted bytes only for invalid-UTF-8 source files (a deliberate correctness fix,
//     not a no-op) — valid-UTF-8 input is byte-identical to before.
//
//   replacementAsTextEscape — how an invalid sequence is represented once validateUtf8 scrubs it.
//     mcp.h emits the raw 3-byte UTF-8 encoding of U+FFFD ("\xEF\xBF\xBD") straight into the JSON
//     string body (legal: U+FFFD is not a control character, needs no escape). ccjson.h instead
//     emits the 6-character JSON unicode-escape SEQUENCE "�" (backslash-u-f-f-f-d as literal
//     text). Both decode to the same character under any JSON parser, but the raw bytes differ —
//     preserved as a flag so unifying the core doesn't change either surface's byte output.
//
// Every existing call site keeps its original name/signature (mcpdetail::jsonEscape,
// rw::jsonEscape, rw::ccJsonEscape) — only their bodies now forward into escapeInto() here, so
// this header is a pure internal refactor: verified byte-identical against the pre-unification
// implementations.

#include "shquote.h"        // rw::shSingleQuote — the one POSIX shell-literal quoter (standard library only)
#include "strkern.h"        // S5: appendCleanRun — the run-copy skip that replaces escapeInto's per-byte switch.
                        // Still zero includes ABOVE src/infra (strkern.h itself pulls only <cstddef>/<cstdint>/
                        // <cstring>/<string_view> plus the ISA intrinsic header), so the no-cycle property this
                        // header was factored out for is intact.

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace rw
{
namespace jsonesc
{

// 3 when s[i] starts U+FFFE or U+FFFF (EF BF BE / EF BF BF), else 0. Both are WELL-FORMED UTF-8 (utf8SeqLen accepts them, and
// JSON carries them faithfully) but neither is an XML 1.0 Char, not even as a character reference: every XML scrub
// (serialize.h escapeXml / appendCdataSafe / xmlScrubIsLossy, nextverb.h) replaces the whole sequence with one '?', the same
// substitution invalid UTF-8 gets (test/xmlnoncharcheck.sh). Checked BEFORE utf8SeqLen at each of those sites.
inline std::size_t xmlNoncharLen( const char* s, std::size_t i, std::size_t n ) noexcept
{
    return ( i + 2 < n && static_cast<unsigned char>( s[i] ) == 0xEF && static_cast<unsigned char>( s[i + 1] ) == 0xBF
             && ( static_cast<unsigned char>( s[i + 2] ) & 0xFEu ) == 0xBEu ) ? 3u : 0u;
}

// Length (1-4) of the well-formed UTF-8 sequence starting at s[i], or 0 when the bytes are NOT
// valid UTF-8 (bad continuation, overlong encoding, surrogate half, or truncated at end-of-buffer).
// Pure, allocation-free, locale-independent — the single source of truth both validating escapers
// (mcp/ccjson) now share; previously duplicated as mcp.h's inline check and ccjson.h's ccUtf8SeqLen.
inline int utf8SeqLen( const char* s, std::size_t i, std::size_t n ) noexcept
{
    const unsigned char c = static_cast<unsigned char>( s[i] );
    if( c < 0x80 )
    {
        return 1;
    }
    const auto cont = [ & ]( std::size_t k ) noexcept
    { return k < n && ( static_cast<unsigned char>( s[k] ) & 0xC0 ) == 0x80; };
    if( ( c & 0xE0 ) == 0xC0 )
    {
        return ( c >= 0xC2 && cont( i + 1 ) ) ? 2 : 0;
    }
    if( ( c & 0xF0 ) == 0xE0 )
    {
        if( !cont( i + 1 ) || !cont( i + 2 ) )
        {
            return 0;
        }
        const unsigned char c1 = static_cast<unsigned char>( s[i + 1] );
        if( c == 0xE0 && c1 < 0xA0 )
        {
            return 0;
        }
        if( c == 0xED && c1 >= 0xA0 )
        {
            return 0;
        }
        return 3;
    }
    if( ( c & 0xF8 ) == 0xF0 && c <= 0xF4 )
    {
        if( !cont( i + 1 ) || !cont( i + 2 ) || !cont( i + 3 ) )
        {
            return 0;
        }
        const unsigned char c1 = static_cast<unsigned char>( s[i + 1] );
        if( c == 0xF0 && c1 < 0x90 )
        {
            return 0;
        }
        if( c == 0xF4 && c1 >= 0x90 )
        {
            return 0;
        }
        return 4;
    }
    return 0;
}

// The inverse: a code point's UTF-8 bytes appended to `out`. `cp` must be a valid scalar value (callers map bad
// input to U+FFFD, or to whatever their format wants, first). Shared by the MCP JSON reader's \uXXXX decode and
// the HTML reader's numeric character references (htmldoc.h).
inline void appendUtf8( std::string& out, std::uint32_t cp )
{
    if( cp < 0x80 )
    {
        out += char( cp );
    }
    else if( cp < 0x800 )
    { out += char( 0xC0 | ( cp >> 6 ) );  out += char( 0x80 | ( cp & 0x3F ) ); }
    else if( cp < 0x10000 )
    { out += char( 0xE0 | ( cp >> 12 ) ); out += char( 0x80 | ( ( cp >> 6 ) & 0x3F ) );  out += char( 0x80 | ( cp & 0x3F ) ); }
    else
    { out += char( 0xF0 | ( cp >> 18 ) ); out += char( 0x80 | ( ( cp >> 12 ) & 0x3F ) ); out += char( 0x80 | ( ( cp >> 6 ) & 0x3F ) ); out += char( 0x80 | ( cp & 0x3F ) ); }
}

// Canonical escape core. Appends the escaped form of `s` to `out` (never returns by value — every
// call site controls its own allocation/reuse, matching ccjson's reused-scratch-buffer posture).
// Escapes `"` `\` and the C0 controls (\n \r \t as short forms, everything else as \u00XX) always;
// `<` `>` `&` and invalid-UTF-8 handling are parameterized per the divergence rationale above.
//
// ─── §B12.7: the C0 DIALECT DIVERGENCE, and why this side is deliberately NOT changed ──────────────────
//
// The two dialects do not agree about C0 controls, and cannot. XML 1.0 forbids the C0 set even ESCAPED
// (only \t \n \r are legal Chars), so serialize.h's xmlSafeByte MUST substitute a space; JSON has \uXXXX
// for every one of them, so this escaper round-trips them all. Measured on `--for=$'a\x0bb\x0cc\td\x01e'`:
//
//     XML  (CLI and MCP)  <ctx task="a b c&#9;d e">      VT, FF and 0x01 -> space; TAB survives as &#9;
//     JSON (CLI --json)   "task":"abc\tde"   every byte preserved
//
// So `<ctx task=…>`, whose entire §B1.7 point is being the VERBATIM copy of the user's task, is silently
// not verbatim — while the JSON twin of the same field is. `\t \n \r` round-trip correctly on both, so the
// divergence is exactly the other C0s.
//
// This escaper is the FAITHFUL side, and it stays faithful. Normalizing here to match XML would make the
// two dialects agree by making both lossy — deleting real bytes out of the machine-readable dialect to
// match a restriction the other dialect is under, on the one surface a consumer can actually recover the
// original from. The honest fix is a TELL on the XML side (the lossy side discloses that it substituted),
// which lives in serialize.h and belongs to the lane that owns it; recorded here so the next reader of THIS
// file knows the asymmetry is a decision rather than an oversight, and does not "fix" it by degrading JSON.
// S5 — THE BYTE SET IS THE CONTRACT, and here it depends on the two dialect flags. A byte NOT in the
// set reaches `out += char( c )` unchanged, so the run loop may memcpy it in bulk; a byte that IS in the
// set still goes through the SAME switch below, one at a time. Derived from that switch and re-derived
// with it: `"` and `\` always (JSON's mandatory pair), the whole C0 range always (short forms plus
// \u00XX), `<` `>` `&` only when escapeAngleAmp hardens them, and every byte >= 0x80 only when
// validateUtf8 makes utf8SeqLen decide. With validateUtf8 off, a byte >= 0x80 is a raw passthrough —
// exactly a clean-run byte — which is why the set must not contain it in that posture.
inline constexpr strkern::Byteset256 jsonEscapeByteset( bool escapeAngleAmp, bool validateUtf8 ) noexcept
{
    strkern::Byteset256 set;
    set.addRange( 0x00, 0x1F );
    set.add( '"' );
    set.add( '\\' );
    if( escapeAngleAmp )
    {
        set.add( '<' );  set.add( '>' );  set.add( '&' );
    }
    if( validateUtf8 )
    {
        set.addRange( 0x80, 0xFF );
    }
    return set;
}

// The four postures, resolved at compile time and indexed by the two flags — no per-call set building.
inline constexpr strkern::Byteset256 kJsonEscapeBytesets[ 4 ] = {
    jsonEscapeByteset( false, false ),
    jsonEscapeByteset( true,  false ),
    jsonEscapeByteset( false, true  ),
    jsonEscapeByteset( true,  true  ),
};

inline void escapeInto( std::string_view s, std::string& out,
                         bool escapeAngleAmp, bool validateUtf8, bool replacementAsTextEscape )
{
    const char*       d = s.data();
    const std::size_t n = s.size();
    const strkern::Byteset256& set = kJsonEscapeBytesets[ ( escapeAngleAmp ? 1u : 0u ) | ( validateUtf8 ? 2u : 0u ) ];
    // Init and increment skip to the next byte this posture has an opinion about, appending the clean
    // run in one go. The increment also runs on `continue`, which is what lets every arm below keep its
    // own `continue` unchanged.
    for( std::size_t i = strkern::appendCleanRun( d, 0, n, set, out ); i < n;
         i = strkern::appendCleanRun( d, i, n, set, out ) )
    {
        const unsigned char c = static_cast<unsigned char>( d[i] );

        if( c < 0x80 )
        {
            switch( c )
            {
                case '"':  out += "\\\""; ++i; continue;
                case '\\': out += "\\\\"; ++i; continue;
                case '\n': out += "\\n";  ++i; continue;
                case '\r': out += "\\r";  ++i; continue;
                case '\t': out += "\\t";  ++i; continue;
                case '<':  if( escapeAngleAmp ) { out += "\\u003c"; ++i; continue; } break;
                case '>':  if( escapeAngleAmp ) { out += "\\u003e"; ++i; continue; } break;
                case '&':  if( escapeAngleAmp ) { out += "\\u0026"; ++i; continue; } break;
                default: break;
            }
            if( c < 0x20 )
            { char b[ 8 ]; rw::formatTo( b, sizeof( b ), "\\u{:04x}", unsigned( c ) ); out += b; }
            else
            {
                out += char( c );
            }
            ++i;
            continue;
        }

        // c >= 0x80: a UTF-8 continuation/lead byte.
        if( !validateUtf8 ) { out += char( c ); ++i; continue; }   // raw passthrough (htmlexport posture)

        const int len = utf8SeqLen( d, i, n );
        if( len == 0 )
        {
            if( replacementAsTextEscape )
            {
                out += "\\ufffd"; // ccjson posture: literal escape text
            }
            else
            {
                out += "\xEF\xBF\xBD"; // mcp posture: raw U+FFFD bytes
            }
            ++i;
        }
        else { out.append( d + i, std::size_t( len ) ); i += std::size_t( len ); }
    }
}

// ── per-surface wrappers, one per existing call-site signature ──────────────────────────────

// mcp.h's mcpdetail::jsonEscape posture: no <>& hardening (stdio JSON-RPC, never re-embedded in
// markup), UTF-8-validated with raw U+FFFD bytes on scrub. std::string_view (not `const std::string&`)
// so every call site — a std::string, a std::string_view, or a `const char*` — binds without a temporary;
// L2's --json output (serialize.h rw::jsonStr) reuses this exact posture for its CLI-stdout stream (never
// re-embedded in HTML/markup, same as MCP's stdio JSON-RPC) instead of hand-rolling a near-clone.
inline std::string escapeMcp( std::string_view in )
{
    std::string out;
    out.reserve( in.size() + 16 );
    escapeInto( in, out, /*escapeAngleAmp=*/false, /*validateUtf8=*/true, /*replacementAsTextEscape=*/false );
    return out;
}

// htmlexport.h's jsonEscape posture: <>& hardened (JSON literal inside an inline <script> block —
// a bare "</script" must never appear), UTF-8-validated (invalid sequences scrub to raw U+FFFD
// bytes — same replacement posture as escapeMcp above, matching the "JSON literal, not re-escaped
// text" surface: htmlexport's page is a single self-contained HTML file, not JSON-RPC, so there is
// no downstream JSON-text-escape convention to match the way ccjson's does).
inline std::string escapeHtml( std::string_view s )
{
    std::string out;
    out.reserve( s.size() + 8 );
    escapeInto( s, out, /*escapeAngleAmp=*/true, /*validateUtf8=*/true, /*replacementAsTextEscape=*/false );
    return out;
}

// ccjson.h's ccJsonEscape posture: <>& hardened (defensive against the metrics blob landing in an
// HTML <script>), UTF-8-validated with the textual "�" escape sequence on scrub. Appends to
// `out` (ccjson.h reuses one scratch string across the whole emit).
inline void escapeCc( std::string_view s, std::string& out )
{
    escapeInto( s, out, /*escapeAngleAmp=*/true, /*validateUtf8=*/true, /*replacementAsTextEscape=*/true );
}

}   // namespace jsonesc

// XML 1.0 forbids the C0 control set even ESCAPED (0x00-0x08, 0x0B, 0x0C, 0x0E-0x1F — only \t \n \r
// are legal Chars): a stray form-feed in an otherwise-legal source file would break the G4 xmllint
// gate. Substitute a space — deterministic, applied identically in escapeXml and the CDATA copies.
inline char xmlSafeByte( char c ) noexcept
{
    return ( static_cast<unsigned char>( c ) < 0x20 && c != '\t' && c != '\n' && c != '\r' ) ? ' ' : c;
}

// THE ONE RULE FOR A BYTE THE MARKUP ESCAPING DOES NOT OWN (H2 EMIT-WELLFORMED, 2026-12-27). Every XML emitter
// routes the bytes outside its own markup set through here, so an invalid byte reads the same in an attribute
// (serialize.h escapeXml, nextverb.h next= values, skillscan.h paths), a CDATA body (appendCdataSafe) and element text
// (appendXmlText): a C0 other than \t \n \r becomes a space (xmlSafeByte), U+FFFE/U+FFFF become '?', each byte of an
// invalid UTF-8 sequence becomes one '?', and a valid sequence is copied. Appends to `out` (std::string or std::vector<char>); returns the input bytes consumed.
// Before this, --grep-context and --match/--lint text kept their own loops and copied invalid bytes raw; nextverb.h's next=
// value escaper wrote C0 and DEL as '?' and skillscan.h's attribute escaper scrubbed nothing (FIX1 F1). DEL (0x7F) is a legal
// XML Char and is copied, as escapeXml always did.
template<class Out> inline std::size_t appendXmlSafeChar( const char* d, std::size_t i, std::size_t n, Out& out )
{
    if( static_cast<unsigned char>( d[i] ) < 0x80 )
    {
        out.push_back( xmlSafeByte( d[i] ) );
        return 1;
    }
    if( const std::size_t nc = jsonesc::xmlNoncharLen( d, i, n ); nc > 0 )
    {
        out.push_back( '?' );   // U+FFFE/U+FFFF: not an XML Char
        return nc;
    }
    const int len = jsonesc::utf8SeqLen( d, i, n );
    if( len == 0 )
    {
        out.push_back( '?' );   // scrub invalid UTF-8, one '?' per byte
        return 1;
    }
    out.insert( out.end(), d + i, d + i + len );
    return std::size_t( len );
}

// The single decision behind serialize.h's six scrub markers (`scrubbed="1"` and its JSON twins) and nextFlag's
// quoting of a value whose bytes the scrub would replace with '?': true iff
// escapeXml/appendCdataSafe would CHANGE bytes (a C0 other than \t\n\r, or an invalid UTF-8 sequence).
// Entity-escaping (& < > " ') is NOT lossy — it round-trips exactly — and must not set the flag, or every
// document on earth would wear it.
inline bool xmlScrubIsLossy( std::string_view s ) noexcept
{
    const char*       d = s.data();
    const std::size_t n = s.size();
    for( std::size_t i = 0; i < n; )
    {
        const unsigned char c = static_cast<unsigned char>( d[i] );
        if( c < 0x20 && c != '\t' && c != '\n' && c != '\r' )
        {
            return true; // xmlSafeByte -> ' '
        }
        if( c < 0x80 ) { ++i; continue; }
        if( jsonesc::xmlNoncharLen( d, i, n ) > 0 )
        {
            return true; // U+FFFE / U+FFFF -> '?' (not an XML Char)
        }
        const int len = jsonesc::utf8SeqLen( d, i, n );
        if( len == 0 )
        {
            return true; // escapeXml -> '?', appendCdataSafe -> '?'
        }
        i += std::size_t( len );
    }
    return false;
}

// ── jsonStringEnd / isJsonWs — the canonical JSON SCAN primitives ───────────────────────────────
//
// W2-M0: the escape-aware "where does this JSON string end" walk had two homes with two different
// return conventions — mcpdetail::stringEnd (mcpjson.h, which W1 had already collapsed from four
// inline copies) and minedjson::skipString (eval.h). --quality-delta's duplication kind flagged the
// pair, and the honest fix is here rather than in either caller: this header's own charter is to be
// the shared home for exactly this — the lightest header any surface can pull in (zero project
// includes), already the home of the escape core and shSingleQuote. Net repo count goes 4 inline
// copies (pre-W1) → 2 named clones (post-W1) → 1 core with two thin wrappers.
//
// The two return conventions are PRESERVED at their call sites, not unified: mcpdetail::stringEnd
// must distinguish "unterminated" (npos) because it IS §H3's truncation detector for the framing
// gate, while minedjson::skipString clamps to size() because its caller resumes scanning a
// deliberately narrow fixture line. Collapsing them into one convention would have made one of the
// two callers wrong; the WALK is what was duplicated, so the walk is what is shared.
//
// Returns the index of the CLOSING quote, or npos when the string is UNTERMINATED. `quotePos` is the
// index of the OPENING quote (not validated here — each wrapper states its own precondition). A `\"`
// never ends the string; a trailing backslash with nothing after it steps ONE byte, so the scan can
// never read past the end.
inline std::size_t jsonStringEnd( std::string_view s, std::size_t quotePos ) noexcept
{
    std::size_t q = quotePos + 1;
    while( q < s.size() && s[q] != '"' )
    {
        q += ( s[q] == '\\' && q + 1 < s.size() ) ? 2 : 1;
    }
    return q < s.size() ? q : std::string_view::npos;
}

// The JSON whitespace set, RFC 8259 §2 exactly (space, tab, LF, CR — and nothing else: JSON does not
// treat VT/FF/NBSP as whitespace, which is why this cannot be std::isspace). Was spelled out three
// times in mcpjson.h — twice as an `isWs` lambda and once negated inline in the bare-token terminator
// scan; all three agreed, so this is a clone family folded, not a bug fixed.
inline bool isJsonWs( char c ) noexcept
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

// ── shSingleQuote — A4-F27 residual: canonical shell single-quoting ─────────────────────────────
//
// Was duplicated as rw::shSingleQuote (gitmine.h) and docparse::detail::shellQuote (docparse.h) —
// byte-identical bodies (0.87-similar per --clones), security-relevant duplication: a quoting-bug
// fix in one wouldn't reach the other. gitmine.h's rw::shSingleQuote is the more widely used name
// (main.cpp, prcontext.h, quality.h, mcp server) — kept as the canonical spelling; docparse.h's
// detail::shellQuote forwards to it instead of carrying its own copy. Every caller reaches it through
// this header, as before; the ONE definition lives in shquote.h (included at the top), which is
// standard-library only so that os.h — which emit.h, and so this header, already includes — can use
// it too without an include cycle or a declaration that outruns its definition.

}   // namespace rw
