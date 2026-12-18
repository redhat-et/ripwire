#pragma once
// mcpbodydedup.h — R12 (PLAN_RESEARCH_AGENT_CODING_2026-12-18): within one MCP session, a body already delivered is replaced by
// a short repeat note, the way legend="ref" (legenddict.h) already stops re-sending legends.
//
// THE EVIDENCE. Agentic-Grep (arXiv 2612.13150) Table 5: replacing code the agent had already seen with a short repeat note
// (location, times shown, current rank) kept fn@10 at 72 while cutting tokens 26% (15.88M -> 11.76M) and model calls 10.9 -> 6.5.
//
// THE CONTRACT.
//   * WHERE. Only a transport that holds a session (stdio: McpDispatchPolicy::legendSession is set; an HTTP request holds none),
//     only on the ranking verbs (kDedupVerbs) — never on fetch_body/expand-style reads, which an agent calls exactly when it
//     wants the text again. The CLI never passes through here: its output is unchanged.
//   * WHAT. A top-level <b …><![CDATA[body]]>…</b> (a served body and its <calls>) or <fv …>…</fv> (pack-task's file view,
//     packescalate.h). Rows inside a CDATA (for's row lines, batch sub-answers) are text, not bodies, and are never touched.
//   * KEY. FNV-1a 64 over the element name, p=, n= and the body's own bytes (for <b>, its CDATA chain; for <fv>, its whole
//     content). An edit to the body, a different truncation, or a different view is a different key, so it is served in full.
//   * NOTE. The element keeps its open-tag attributes (location: p= l= n=), self-closes, and gains rep="K" (the times this
//     session already received it in full), rank="R" (its place among this answer's bodies, 1 = first) and, where the tag had
//     none, next="--expand=p:l:n" (the call that re-serves it). K counts FULL deliveries only (a note is not one), so the
//     result is a pure function of the session's call sequence.
//   * WHEN. A body is recorded in every answer of a dedup verb; it is REPLACED only in an answer that takes the session's ref
//     posture (legendRefPosture): the caller who asks for an inline legend ("compact"/"full") asks for a self-contained answer.
//     And never in an IDENTICAL REPEAT — the same verb with byte-identical arguments as an earlier call of this session: an
//     agent that asks the same question again (after a compaction, say) wants the answer again, and an identical request keeps
//     its identical answer (test/legendrefcheck.sh (D)/(J) compare exactly such repeats with their inline twins). The note is
//     for what the Agentic-Grep result measured: DIFFERENT calls whose answers overlap.
//   * DISCLOSED. The first answer of the session that carries a note carries the reading of rep=/rank= in a comment before the
//     trailing <about> (the ref posture's "every definition is bytes this session was sent"); later notes lean on it.
//   * OFF. RIPWIRE_MCP_BODY_DEDUP=0 in the server's environment serves every body whole.
#include "answergrade.h"     // findOutsideCdata — the one "find past every CDATA body" scan
#include "compactlegend.h"   // printedAttrOf — the one ` name="…"` reader
#include "infra/envnumber.h"
#include "infra/hashutil.h"
#include "infra/sortutil.h"

#include <algorithm>
#include <iterator>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <tuple>
#include <utility>
#include <string>
#include <string_view>
#include <vector>

namespace rw::mcpdedup
{

inline constexpr std::string_view kDedupVerbs[] = { "for", "pack_task", "explore", "from_trace" };

inline constexpr std::string_view kRepeatReading =
    "<!-- rep=K: this body went out in full K times earlier in this MCP session; its text and calls are omitted here (p= l= n= "
    "locate it); rank=R: its place among this answer's bodies; next= re-serves it. A changed body is served in full again. -->";

struct BodySeen
{
    std::uint64_t key   = 0;
    std::uint32_t times = 0;
};

struct BodyDedupSession
{
    std::vector<BodySeen>      seen;            // sorted by key
    std::vector<std::uint64_t> calls;           // sorted: FNV-1a of (verb, raw arguments) of every dedup-verb call so far
    bool                       readingSent = false;

    // Records the call; true when this session already made the identical one.
    bool repeatOf( std::uint64_t callKey )
    {
        const auto it = rw::sortutil::lowerBound( calls.begin(), calls.end(), callKey );
        if( it != calls.end() && *it == callKey )
        {
            return true;
        }
        calls.insert( it, callKey );
        return false;
    }
};

inline bool dedupOn() noexcept
{
    return !readEnvNumber( "RIPWIRE_MCP_BODY_DEDUP" ).isZero();
}

inline bool isDedupVerb( std::string_view verb ) noexcept
{
    return std::ranges::find( kDedupVerbs, verb ) != std::end( kDedupVerbs );
}

// The stdio server's one dedup session (one client, one request line at a time — runMcp's loop), beside mcpStdioLegendSession.
inline BodyDedupSession& stdioBodyDedupSession()
{
    static BodyDedupSession session;
    return session;
}

namespace detail
{

inline constexpr std::string_view kCdataOpen  = "<![CDATA[";
inline constexpr std::string_view kCdataClose = "]]>";

// The first `needle` at or after `from` (never inside a CDATA: every caller resumes past an element's close) outside a CDATA body.
inline std::size_t findOutsideCdata( std::string_view doc, std::string_view needle, std::size_t from ) noexcept
{
    const std::size_t hit = rw::answergrade::findOutsideCdata( doc.substr( from ), needle );
    return hit == std::string_view::npos ? hit : from + hit;
}

// The leading chain of CDATA sections of `inner` (appendCdataSafe splits a body's own "]]>" across two sections).
inline std::size_t cdataChainEnd( std::string_view inner ) noexcept
{
    std::size_t at = 0;
    while( inner.substr( at ).starts_with( kCdataOpen ) )
    {
        const std::size_t e = inner.find( kCdataClose, at + kCdataOpen.size() );
        if( e == std::string_view::npos )
        {
            return at;
        }
        at = e + kCdataClose.size();
    }
    return at;
}

// A key over several fields: FNV-1a 64 (infra/hashutil.h, the sanitizer-clean multiply) of each, chained, with a separator byte
// after each, so ("ab","c") and ("a","bc") differ.
inline std::uint64_t fieldsKey( std::initializer_list<std::string_view> fields ) noexcept
{
    std::uint64_t h = rw::hashutil::kFnv1aOffset64;
    for( const std::string_view f : fields )
    {
        h = rw::hashutil::fnv1aAbsorb( rw::hashutil::fnv1a64( f, h ), '\xff' );
    }
    return h;
}

struct BodyElem
{
    std::size_t      begin = 0, openEnd = 0, end = 0;   // [begin, end) the element; openEnd at its open tag's '>'
    std::string_view tag;
    std::uint64_t    key   = 0;
};

// The next top-level <b or <fv open tag at or after `from` (npos when none) and its element name.
inline std::pair<std::size_t, std::string_view> nextOpenTag( std::string_view doc, std::size_t from ) noexcept
{
    const std::size_t b  = findOutsideCdata( doc, "<b ", from );
    const std::size_t fv = findOutsideCdata( doc, "<fv ", from );
    return b < fv ? std::pair{ b, std::string_view( "b" ) } : std::pair{ fv, std::string_view( "fv" ) };
}

// The delivery whose open tag starts at `p`, or nullopt when it is none: a self-closing row (a pointer, or an earlier note), a
// <b> with no body text, or an element that never closes.
inline std::optional<BodyElem> bodyAt( std::string_view doc, std::size_t p, std::string_view tag )
{
    const std::size_t openEnd = doc.find( '>', p );
    if( openEnd == std::string_view::npos || doc[ openEnd - 1 ] == '/' )
    {
        return std::nullopt;
    }
    const std::string close = "</" + std::string( tag ) + ">";
    const std::size_t c     = findOutsideCdata( doc, close, openEnd + 1 );
    const std::string_view inner = c == std::string_view::npos ? std::string_view() : doc.substr( openEnd + 1, c - openEnd - 1 );
    const std::size_t      chain = tag == "b" ? cdataChainEnd( inner ) : inner.size();
    if( chain == 0 )
    {
        return std::nullopt;
    }
    // the delivery's identity: the element name, p=, n= and the body's own bytes
    const std::string_view open = doc.substr( p, openEnd - p );
    return BodyElem{ p, openEnd, c + close.size(), tag,
                     fieldsKey( { tag, rw::printedAttrOf( open, "p" ), rw::printedAttrOf( open, "n" ), inner.substr( 0, chain ) } ) };
}

// The next top-level body element at or after `from`: a <b> whose content opens with its CDATA, or an <fv>.
inline bool nextBody( std::string_view doc, std::size_t from, BodyElem& out )
{
    for( auto [ p, tag ] = nextOpenTag( doc, from ); p != std::string_view::npos; std::tie( p, tag ) = nextOpenTag( doc, p + 1 ) )
    {
        if( const std::optional<BodyElem> e = bodyAt( doc, p, tag ) )
        {
            out = *e;
            return true;
        }
    }
    return false;
}

// The note an element becomes: its open tag's attributes, rep= rank= and (unless it had one) next=, self-closed.
inline std::string repeatNote( std::string_view doc, const BodyElem& e, std::uint32_t times, std::uint32_t rank )
{
    const std::string_view open = doc.substr( e.begin, e.openEnd - e.begin );
    std::string            note( open );
    note += " rep=\"" + std::to_string( times ) + "\" rank=\"" + std::to_string( rank ) + "\"";
    if( rw::printedAttrOf( open, "next" ).empty() )
    {
        const std::string_view n = rw::printedAttrOf( open, "n" );
        const std::string_view l = rw::printedAttrOf( open, "l" );
        note += " next=\"--expand=" + std::string( rw::printedAttrOf( open, "p" ) );
        note += l.empty() ? std::string() : ":" + std::string( l );
        note += n.empty() ? std::string() : ":" + std::string( n );
        note += "\"";
    }
    note += "/>";
    return note;
}

// Where the session-once reading goes: before the ref posture's trailing <about>, else before the root's close.
inline std::size_t readingAt( std::string_view doc ) noexcept
{
    const std::size_t about = doc.rfind( "<about " );
    if( about != std::string_view::npos )
    {
        return about;
    }
    const std::size_t close = doc.rfind( "</" );
    return close == std::string_view::npos ? doc.size() : close;
}

}   // namespace detail

// The identity of one request: the verb and its raw arguments, byte for byte.
inline std::uint64_t callKeyOf( std::string_view verb, std::string_view rawArgs ) noexcept
{
    return detail::fieldsKey( { verb, rawArgs } );
}

// Record every body `doc` delivers in `session`; when `refPosture` and the call is not an identical repeat, a body the session
// already received becomes its repeat note. Returns the number of notes written (0 leaves `doc` byte-identical).
inline std::size_t dedupBodies( std::string& doc, bool refPosture, std::uint64_t callKey, BodyDedupSession& session )
{
    const bool replace = !session.repeatOf( callKey ) && refPosture;
    std::string   out;
    std::size_t   copied = 0;
    std::size_t   notes  = 0;
    std::uint32_t rank   = 0;
    detail::BodyElem e;
    for( std::size_t at = 0; detail::nextBody( doc, at, e ); at = e.end )
    {
        ++rank;
        const auto it = rw::sortutil::lowerBound( session.seen.begin(), session.seen.end(), e.key, {}, &BodySeen::key );
        const bool seenBefore = it != session.seen.end() && it->key == e.key;
        if( !seenBefore )
        {
            session.seen.insert( it, BodySeen{ e.key, 1 } );
            continue;
        }
        if( !replace )
        {
            ++it->times;   // served in full again: one more full delivery
            continue;
        }
        out.append( doc, copied, e.begin - copied );
        out += detail::repeatNote( doc, e, it->times, rank );
        copied = e.end;
        ++notes;
    }
    if( notes == 0 )
    {
        return 0;
    }
    out.append( doc, copied, std::string::npos );
    if( !session.readingSent )
    {
        out.insert( detail::readingAt( out ), kRepeatReading );
        session.readingSent = true;
    }
    doc.swap( out );
    return notes;
}

// What textResult knows about the answer it is finishing.
struct AnswerCall
{
    bool             sessionTransport = false;   // McpDispatchPolicy::legendSession is set (stdio)
    bool             refPosture       = false;   // legendRefPosture
    std::string_view verb;
    std::string_view rawArgs;
};

// The answer to serve: `body` itself, or `scratch` holding its de-duplicated form. The one call textResult makes.
inline const std::string* dedupAnswer( const std::string& body, std::string& scratch, const AnswerCall& c )
{
    if( !c.sessionTransport || !isDedupVerb( c.verb ) || !dedupOn() )
    {
        return &body;
    }
    std::string doc = body;
    if( dedupBodies( doc, c.refPosture, callKeyOf( c.verb, c.rawArgs ), stdioBodyDedupSession() ) == 0 )
    {
        return &body;
    }
    scratch.swap( doc );
    return &scratch;
}

}   // namespace rw::mcpdedup
