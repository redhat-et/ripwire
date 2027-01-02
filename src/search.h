#pragma once

// search.h — literal + regex substring search (--grep / --regex), scanned DIRECTLY and IN PARALLEL.
//
// History, and why the index is gone (P3, 2026-07-27): this file used to build a Google-Code-Search /
// Zoekt style file-level trigram index — a serial `fread` of every file
// plus a `vector<uint32_t>` holding one trigram PER BYTE POSITION (4 B per source byte), sorted and
// uniq'd — and then threw the whole thing away after ONE query. Measured on a 2815-file C++ tree:
// 1860 ms wall / 814 MB peak RSS, of which ~1.6 s was single-threaded, against a 0.3 s read-verb budget
// and a 100 ms default map on the same tree. Building the index is strictly MORE work than the one scan
// it was meant to save: an inverted index only pays off when it is amortized over many queries, and a
// one-shot CLI invocation has exactly one.
//
// So: no index. Every file is read + scanned once, on the ingest-sized thread pool (~12-way here), and
// nothing but the surviving hits is retained. The regex prefilter SURVIVES in a cheaper form — the same
// sound Russ-Cox regex→trigram query is evaluated directly against each file's bytes (triQueryMatchesText)
// instead of against posting lists, so `--regex` still skips the std::regex verifier on files that cannot
// possibly match, and `--no-prefilter` still forces the full-scan oracle the soundness gate compares to.
// The real agent-value over raw grep is unchanged and is not the index: it is CODE-AWARENESS — every hit
// carries its enclosing symbol chain, its matched line, and optional context lines.

#include "infra/stackthreads.h" // rw::runOnStackThreads — the scan threads, with a stack the regex line bound is computed for
#include "infra/sortutil.h"   // sortUnique
#include "infra/Diagnostics.h"  // DISCLOSE — graceful-degrade when regex matching throws mid-scan (never terminate)
#include "didyoumean.h"         // R1a: the ONE near-miss suggester — the zero-hit follow-up reuses it, never a second one
#include "docparse.h"           // docparse::detail::readWholeFile — the canonical whole-file byte read (reused, not re-rolled)
#include "infra/sortutil.h"     // sortUnique — the one sorted-unique step
#include "infra/strkern.h"      // strkern::find — the literal scan's string find, == std::string_view::find (grepScanText)
#include "infra/pieceread.h"    // LARGE-PARTIAL-1: a file over the crawl ceiling is grepped in line-aligned pieces, never skipped
#include "pathguard.h"           // openRegularFileNoFollow — a piece-read file is opened no-follow, its size read from the descriptor
#include "filter.h"             // §P11.1: rw::pathTierOf — the shared source/test/doc ORDERING tier
#include "ingest.h"             // §R-J: rw::looksBinary / rw::kBinarySniffCap — the shared NUL-sniff, reused by grepCollectAux
#include "model.h"
#include "lexindex.h"           // forEachLexSubtoken — the one identifier splitter (camelCase humps, acronyms), for grepRespellRegex
#include "darkflags.h"         // wholeWordAt — a word-bounded literal pattern (FOR θ11) keeps its whole-word sites in the read
#include "regexguard.h"         // THE owner of a user's regex: the screens, the compile, and the guarded match
#include "verbfs_seam.h"        // VERB-FS: a served index's per-file trigram filters let the scan skip files no pattern can occur in
#include "infra/namesplit.h"   // namesplit::isIdentChar / isIdentStart — the one identifier-byte pair

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>           // R-H: the span-tier byte budget prices a hit file BEFORE parsing it
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace rw
{

inline std::uint32_t triAt( const std::string& s, std::size_t i ) noexcept
{
    return ( std::uint32_t( (unsigned char)s[i] )     << 16 )
         | ( std::uint32_t( (unsigned char)s[i + 1] ) <<  8 )
         |   std::uint32_t( (unsigned char)s[i + 2] );
}

// One literal-search hit, already enriched with its enclosing symbol — the shared core behind the
// --grep CLI and the MCP `grep` verb (so they never diverge). `text` is the MATCHED LINE itself (raw,
// unescaped, never containing a newline, capped at kGrepMatchedLineMaxBytes) — without it a --grep hit
// told an agent WHERE the pattern is but never WHAT it matched, so every hit cost a follow-up read
// (P5). `before`/`after` are ripgrep-style context lines (--grep-context/-before/-after, CLI-only):
// each is the raw (unescaped, newline-joined) source text of the N lines immediately surrounding the
// hit line, clamped to the file's bounds, and empty when no context was requested.
// enclosingId (R1b, the 2026-08-12 usage mine): the enclosing symbol's NodeId — kNoNode when the hit sits
// outside every indexed symbol. The emitters attach that symbol's 1-hop caller count straight off the
// in-edge CSR, which needs the id, not just the breadcrumb name. Trailing with a default member
// initializer, so the pre-field aggregate initializers keep their meaning unchanged.
// `lineBytes` = the WHOLE matched line's byte length, set ONLY when kGrepMatchedLineMaxBytes cut `text`;
// 0 means "not truncated" and costs the emitters nothing (the pr_converged shape — presence is the fact).
struct GrepHit { std::uint32_t fileId; std::uint32_t line; std::string enclosing; std::string text; std::string before; std::string after; NodeId enclosingId = kNoNode; std::uint32_t lineBytes = 0; std::uint32_t occ = 1; };

// ─── Russ Cox regex→trigram prefilter ─────────────────────────────────────────────────────────────
//
// Make --regex SUB-LINEAR by deriving, from the regex itself, a SOUND boolean-of-trigrams query — then
// answer that query against the SAME posting lists --grep uses, and verify (std::regex) ONLY the
// candidate files. The method is Russ Cox's "Regular Expression Matching with a Trigram Index"
// (swtch.com/~rsc/regexp/regexp4.html / Google Code Search): walk the regex AST and compute bottom-up
//   { canEmpty, exact, prefix, suffix, match }
// where `exact` is the (capped) set of strings the subexpression can match exactly (or ⊤ = unknown),
// `prefix`/`suffix` are capped string sets the subexpression's matches must begin/end with, and `match`
// is an AND/OR-of-trigrams boolean QUERY that is a SOUND OVER-APPROXIMATION: any text the subexpression
// matches must satisfy `match`. SOUNDNESS is the whole point — `match` may keep extra files but must
// NEVER exclude a file that genuinely matches. Whenever a subexpression yields no usable trigram
// constraint (`.`, `a|b` over <3-char alts, anchors-only, an unbounded `.*` …) its `match` collapses to
// ALL (the always-true query) → the evaluator returns every file → we fall back to a full scan. The
// std::regex verifier then guarantees the final result equals a full scan exactly.

// A boolean query over trigrams, in a normalized AND/OR tree. ALL = always-true (no constraint, ⇒ scan
// all files); NONE = always-false (a required trigram occurs nowhere ⇒ no file can match). A Trigram leaf
// is "this 24-bit trigram must be present"; And/Or compose children. Kept tiny + value-typed (DOD-ish).
struct TriQuery
{
    enum class Op : std::uint8_t { All, None, And, Or, Trigram };
    Op                    op  = Op::All;
    std::uint32_t         tri = 0;          // valid when op == Trigram (24-bit packed trigram)
    std::vector<TriQuery> kids;             // valid when op == And / Or

    static TriQuery all()                       { return TriQuery{ Op::All,  0, {} }; }
    static TriQuery none()                      { return TriQuery{ Op::None, 0, {} }; }
    static TriQuery trigram( std::uint32_t t )  { return TriQuery{ Op::Trigram, t, {} }; }
};

// AND two queries with the absorbing/identity simplifications (ALL is AND-identity, NONE is AND-zero).
// Flattens nested Ands so the evaluator sees one level. Sound: result is true iff BOTH inputs are true.
inline TriQuery andOf( TriQuery a, TriQuery b )
{
    if( a.op == TriQuery::Op::None || b.op == TriQuery::Op::None )
    {
        return TriQuery::none();
    }
    if( a.op == TriQuery::Op::All )
    {
        return b;
    }
    if( b.op == TriQuery::Op::All )
    {
        return a;
    }
    TriQuery q; q.op = TriQuery::Op::And;
    auto absorb = [ &q ]( TriQuery& x ) { if( x.op == TriQuery::Op::And ) { for( auto& k : x.kids ) { q.kids.push_back( std::move( k ) ); } } else { q.kids.push_back( std::move( x ) ); } };
    absorb( a ); absorb( b );
    return q;
}

// OR two queries with simplifications (ALL is OR-zero/absorbing, NONE is OR-identity). Flattens nested
// Ors. Sound: result is true iff EITHER input is true — so an ALL child makes the whole OR unconstrained.
inline TriQuery orOf( TriQuery a, TriQuery b )
{
    if( a.op == TriQuery::Op::All || b.op == TriQuery::Op::All )
    {
        return TriQuery::all();
    }
    if( a.op == TriQuery::Op::None )
    {
        return b;
    }
    if( b.op == TriQuery::Op::None )
    {
        return a;
    }
    TriQuery q; q.op = TriQuery::Op::Or;
    auto absorb = [ &q ]( TriQuery& x ) { if( x.op == TriQuery::Op::Or ) { for( auto& k : x.kids ) { q.kids.push_back( std::move( k ) ); } } else { q.kids.push_back( std::move( x ) ); } };
    absorb( a ); absorb( b );
    return q;
}

// The AND of "string s contains this trigram" for every trigram of s (Cox's `trigrams(s)`): the soundest
// constraint a known literal contributes. s shorter than 3 bytes carries no trigram ⇒ ALL (no constraint).
inline TriQuery triQueryOfString( const std::string& s )
{
    if( s.size() < 3 )
    {
        return TriQuery::all();
    }
    TriQuery q = TriQuery::all();
    for( std::size_t i = 0; i + 3 <= s.size(); ++i )
    {
        q = andOf( std::move( q ), TriQuery::trigram( triAt( s, i ) ) );
    }
    return q;
}

// The OR over a set of alternatives of triQueryOfString — the match query for an `exact` string set: text
// must equal one of them, so it must satisfy that one's trigram AND. Any element <3 chars (⇒ ALL) makes
// the whole OR unconstrained (sound: a short alt can match with no trigram evidence). Empty set = NONE.
inline TriQuery triQueryOfStringSet( const std::vector<std::string>& set )
{
    if( set.empty() )
    {
        return TriQuery::none();
    }
    TriQuery q = TriQuery::none();
    for( const std::string& s : set )
    {
        q = orOf( std::move( q ), triQueryOfString( s ) );
    }
    return q;
}

// Cox's RegexInfo lattice element, computed bottom-up. `exactKnown` distinguishes a KNOWN finite exact set
// from ⊤ ("could be anything" — e.g. after a `.` or a `+`). prefix/suffix are always finite capped sets of
// the strings matches must begin / end with; `match` is the sound trigram query. canEmpty = can match "".
struct RegexInfo
{
    bool                     canEmpty = false;
    bool                     exactKnown = false;       // true ⇒ `exact` is the complete set of matchable strings
    std::vector<std::string> exact;                    // valid iff exactKnown
    std::vector<std::string> prefix;                   // strings every match must START with (capped)
    std::vector<std::string> suffix;                   // strings every match must END with (capped)
    TriQuery                 match = TriQuery::all();   // sound over-approx trigram query
};

// Caps that bound the analysis cost + keep the boolean query small. Crossing a cap is ALWAYS handled by
// DEGRADING toward ALL / ⊤ (sound: fewer constraints ⇒ keep more candidates), never by dropping a match.
inline constexpr std::size_t kMaxExactSet = 8;     // beyond this many exact strings, give up exactness (⊤)
inline constexpr std::size_t kMaxExactLen = 24;    // beyond this exact-string length, give up exactness (⊤)
inline constexpr std::size_t kMaxAffixSet = 8;     // cap on prefix/suffix set sizes

// sorted-unique a small string set (determinism + dedup) and report whether it stayed within `cap`.
inline bool normSet( std::vector<std::string>& v, std::size_t cap )
{
    rw::sortutil::sortUnique( v );
    return v.size() <= cap;
}

// Fold an `exact` set into the `match` query and mark it unknown (⊤). Used whenever a set grows past a cap
// or a node (., +, repetition) makes the exact set infinite: we keep the trigram evidence we already have
// (sound) but stop tracking exact strings. prefix/suffix are seeded from the (now-frozen) exact set first.
inline void dropExact( RegexInfo& r )
{
    if( !r.exactKnown )
    {
        return;
    }
    r.match  = andOf( std::move( r.match ), triQueryOfStringSet( r.exact ) );
    r.prefix = r.exact;
    normSet( r.prefix, kMaxAffixSet );
    if( r.prefix.size() > kMaxAffixSet )
    {
        r.prefix.clear();
    }
    r.suffix = r.exact;
    normSet( r.suffix, kMaxAffixSet );
    if( r.suffix.size() > kMaxAffixSet )
    {
        r.suffix.clear();
    }
    r.exact.clear();
    r.exactKnown = false;
}

// ── RegexInfo constructors for the AST leaf/operator nodes (Cox §"Computing the trigram query") ──

// EMPTY (ε): matches only "" — exact = {""}, canEmpty, no trigram constraint.
inline RegexInfo riEmpty()
{
    RegexInfo r; r.canEmpty = true; r.exactKnown = true; r.exact = { std::string() }; return r;
}

// A literal exact string (a run of ordinary chars). exact = {s}; the rest derive in the concat/finish step.
inline RegexInfo riLiteral( const std::string& s )
{
    if( s.empty() )
    {
        return riEmpty();
    }
    RegexInfo r; r.exactKnown = true; r.exact = { s }; r.canEmpty = false; return r;
}

// ANY single char (`.`) or a char class `[...]` we don't enumerate: matches one unknown byte ⇒ exact is ⊤,
// no prefix/suffix/trigram constraint. This is the soundness escape hatch — it contributes ALL.
inline RegexInfo riAnyChar()
{
    RegexInfo r; r.canEmpty = false; r.exactKnown = false; r.match = TriQuery::all(); return r;
}

// A char class enumerated to a small set of single-char alternatives (e.g. `[abc]`). Treated as an exact
// set of 1-char strings — composes through concatenation to build cross-product trigrams at the seams.
inline RegexInfo riCharSet( std::vector<std::string> oneChar )
{
    if( !normSet( oneChar, kMaxExactSet ) || oneChar.size() > kMaxExactSet )
    {
        return riAnyChar();
    }
    RegexInfo r; r.canEmpty = false; r.exactKnown = true; r.exact = std::move( oneChar ); return r;
}

// ANCHOR (^ or $) / other zero-width assertion: matches "" with no trigram evidence (Cox treats anchors as
// empty for indexing). Returns ε so concatenation neither adds nor removes constraints (anchors-only ⇒ ALL).
inline RegexInfo riAnchor() { return riEmpty(); }

// Does this subexpression match ONLY the empty string (a pure ε / anchor)? This is the precise condition
// under which an adjacency seam may cross it. An empty-able-but-not-only-empty node (`.*`, `a?`, `x*`) can
// consume bytes, so a left literal is NOT adjacent to what follows it through such a node — propagating the
// left's suffix as a seam across it would be UNSOUND (it would require `LeftRight` trigrams that need not
// appear). matchesOnlyEmpty distinguishes "ε" (seam crosses) from "can be empty but might not" (seam stops).
inline bool matchesOnlyEmpty( const RegexInfo& r )
{
    return r.exactKnown && r.exact.size() == 1 && r.exact.front().empty();
}

// the cross product of two small string sets (for concat of two exact sets), capped → degrade signalled by
// returning false. Building exact = { x+y : x∈a, y∈b } is how literal seams across an alternation surface
// (e.g. `(ab|cd)(ef|gh)` → abef, abgh, cdef, cdgh, whose trigrams the AND can then require).
inline bool crossProduct( const std::vector<std::string>& a, const std::vector<std::string>& b, std::vector<std::string>& out )
{
    ASSUME_NO_ALIAS( a, out );   // inputs are only read: a self-product crossProduct( v, v, out ) is valid,
    ASSUME_NO_ALIAS( b, out );   // so the contract is each input against the output, never a against b
    if( a.size() * b.size() > kMaxExactSet )
    {
        return false;
    }
    out.clear();
    for( const std::string& x : a )
    {
        for( const std::string& y : b )
        {
            if( x.size() + y.size() > kMaxExactLen )
            {
                return false;
            }
            out.push_back( x + y );
        }
    }
    return normSet( out, kMaxExactSet ) && out.size() <= kMaxExactSet;
}

// the cross product for affixes: { x+y } but only keeping the trailing (suffix) / leading (prefix) bytes
// that could form a NEW seam trigram. We keep it simple+sound by bounding length to kMaxExactLen and
// degrading (clear ⇒ no constraint) on overflow.
inline std::vector<std::string> affixCross( const std::vector<std::string>& a, const std::vector<std::string>& b )
{
    std::vector<std::string> out;
    if( a.empty() || b.empty() || a.size() * b.size() > kMaxAffixSet )
    {
        return out; // empty ⇒ caller keeps no constraint
    }
    for( const std::string& x : a )
    {
        for( const std::string& y : b )
        {
            std::string s = x + y;
            if( s.size() > kMaxExactLen )
            {
                return {};
            }
            out.push_back( std::move( s ) );
        }
    }
    if( !normSet( out, kMaxAffixSet ) || out.size() > kMaxAffixSet )
    {
        return {};
    }
    return out;
}

// CONCATENATION r = a · b (Cox's hardest case). The seam between a's matches and b's matches creates
// trigrams neither side sees alone — so when both sides have known exact sets we take their cross product
// (exactness preserved); otherwise we AND the two match queries AND the seam trigrams formed from a.suffix ×
// b.prefix. Every branch is a sound over-approximation.
inline RegexInfo riConcat( RegexInfo a, RegexInfo b )
{
    RegexInfo r;
    r.canEmpty = a.canEmpty && b.canEmpty;

    // both exact + small ⇒ exact cross product (keeps full precision; trigrams derived later at finish)
    if( a.exactKnown && b.exactKnown )
    {
        std::vector<std::string> prod;
        if( crossProduct( a.exact, b.exact, prod ) )
        {
            r.exactKnown = true;
            r.exact      = std::move( prod );
            return r;
        }
        // overflow → fall through to the inexact path, but first push each side's exact into its match
        dropExact( a );
        dropExact( b );
    }
    else
    {
        dropExact( a );
        dropExact( b );
    }

    // inexact concat: AND both match queries, AND the seam trigrams (a.suffix × b.prefix), and propagate
    // outer prefix/suffix (a's prefix becomes r's prefix unless a can be empty, in which case b's prefix
    // also reaches the front; symmetrically for suffix).
    r.exactKnown = false;
    r.match = andOf( std::move( a.match ), std::move( b.match ) );

    // seam trigrams: every concatenation of a-suffix-tail and b-prefix-head must appear in any match
    {
        const std::vector<std::string> seam = affixCross( a.suffix, b.prefix );
        if( !seam.empty() )
        {
            r.match = andOf( std::move( r.match ), triQueryOfStringSet( seam ) );
        }
    }

    // outer prefix: the front of x·y is x's front; y's front also reaches the front ONLY when x is pure ε
    // (matchesOnlyEmpty) — an inexact empty-able x (`.*`, `a?`) can consume bytes, so its presence does not
    // let y's prefix become the seam prefix (that would be unsound for `.*Bar` etc.).
    if( matchesOnlyEmpty( a ) )
    {
        std::vector<std::string> pre = a.prefix;
        for( const std::string& s : b.prefix )
        {
            pre.push_back( s );
        }
        if( normSet( pre, kMaxAffixSet ) && pre.size() <= kMaxAffixSet )
        {
            r.prefix = std::move( pre );
        }
        else
        {
            r.prefix.clear();
        }
    }
    else
    {
        r.prefix = a.prefix;
    }

    // outer suffix: symmetric — y's suffix is the suffix of x·y; x's suffix also reaches the end ONLY when y
    // is pure ε. Otherwise (e.g. y = `.*`), x's suffix must NOT propagate (the bug `Foo.*Bar` ⇒ false
    // `FooBar` seam was exactly this — `.*` between Foo and Bar breaks adjacency, dropping real matches).
    if( matchesOnlyEmpty( b ) )
    {
        std::vector<std::string> suf = b.suffix;
        for( const std::string& s : a.suffix )
        {
            suf.push_back( s );
        }
        if( normSet( suf, kMaxAffixSet ) && suf.size() <= kMaxAffixSet )
        {
            r.suffix = std::move( suf );
        }
        else
        {
            r.suffix.clear();
        }
    }
    else
    {
        r.suffix = b.suffix;
    }

    return r;
}

// ALTERNATION r = a | b: a match is a match of EITHER side ⇒ union exact/prefix/suffix sets and OR the
// match queries. If either side is inexact (⊤), the union exactness is lost; prefix/suffix unions still
// hold (every match still begins with one of the combined prefixes). OR-ing match keeps soundness: text
// matching r matches a or b, so it satisfies a.match or b.match.
inline RegexInfo riAlternate( RegexInfo a, RegexInfo b )
{
    RegexInfo r;
    r.canEmpty = a.canEmpty || b.canEmpty;

    if( a.exactKnown && b.exactKnown )
    {
        std::vector<std::string> ex = a.exact;
        for( const std::string& s : b.exact )
        {
            ex.push_back( s );
        }
        if( normSet( ex, kMaxExactSet ) && ex.size() <= kMaxExactSet )
        {
            r.exactKnown = true;
            r.exact      = std::move( ex );
            return r;
        }
        dropExact( a );
        dropExact( b );
    }
    else
    {
        dropExact( a );
        dropExact( b );
    }

    r.exactKnown = false;
    r.match = orOf( std::move( a.match ), std::move( b.match ) );

    // prefix union (drop to "no constraint" on overflow — sound)
    {
        std::vector<std::string> pre = a.prefix;
        for( const std::string& s : b.prefix )
        {
            pre.push_back( s );
        }
        if( a.prefix.empty() || b.prefix.empty() || !normSet( pre, kMaxAffixSet ) || pre.size() > kMaxAffixSet )
        {
            r.prefix.clear();
        }
        else
        {
            r.prefix = std::move( pre );
        }
    }
    // suffix union
    {
        std::vector<std::string> suf = a.suffix;
        for( const std::string& s : b.suffix )
        {
            suf.push_back( s );
        }
        if( a.suffix.empty() || b.suffix.empty() || !normSet( suf, kMaxAffixSet ) || suf.size() > kMaxAffixSet )
        {
            r.suffix.clear();
        }
        else
        {
            r.suffix = std::move( suf );
        }
    }
    return r;
}

// STAR r = a* : zero-or-more — can match "" (so canEmpty) and imposes NO required trigram (zero copies
// means no byte need appear). Sound result: ALL, empty prefix/suffix, exact unknown. (Cox: star ⇒ match
// of the child but as a *requirement* it's empty; we conservatively use ALL.) PLUS r = a+ delegates to the
// child's match (≥1 copy ⇒ the child's required trigrams must appear) but loses exact/affix precision.
inline RegexInfo riStar( RegexInfo /*child*/ )
{
    RegexInfo r; r.canEmpty = true; r.exactKnown = false; r.match = TriQuery::all(); return r;
}
inline RegexInfo riPlus( RegexInfo child )
{
    dropExact( child );
    RegexInfo r; r.canEmpty = child.canEmpty; r.exactKnown = false; r.match = std::move( child.match ); return r;   // ≥1 copy ⇒ child trigrams required
}
inline RegexInfo riQuest( RegexInfo /*child*/ )   // a? : zero-or-one ⇒ optional ⇒ no required trigram (ALL)
{
    RegexInfo r; r.canEmpty = true; r.exactKnown = false; r.match = TriQuery::all(); return r;
}

// finish a top-level RegexInfo: if it is still an exact set, fold its strings' trigram AND/OR into `match`
// (a fully-literal regex like `Foo` or `(ab|cd)` becomes a precise trigram query here). Returns the final
// query. Always sound: an exact set with a <3-char member yields ALL for that alternative.
inline TriQuery finishQuery( RegexInfo r )
{
    if( r.exactKnown )
    {
        return andOf( std::move( r.match ), triQueryOfStringSet( r.exact ) );
    }
    return std::move( r.match );
}

// ── numbered escapes: `\xHH`, `\uHHHH`, `\cX`, a backreference `\N…` — the escapes whose TAIL the engine reads ──
// (2026-09-23) The analyser took `\x66` for the letters x, 6, 6 and required THAT trigram of every file, so a pattern
// spelling one byte by number dropped every file that matched it, at capped="0" (`\x66s::exists`: 0 files where the
// full scan and ripgrep answer 10). A reader must step over exactly the characters the engine reads as the escape,
// and may name the byte only when it is certain; otherwise it is one byte the reader does not vouch for (ALL).
inline bool isNumberedRegexEscape( char e ) noexcept
{
    return e == 'x' || e == 'u' || e == 'c' || ( e >= '1' && e <= '9' );
}

// Up to `want` hex digits at s[pos…], consumed; their value when every digit was present and the byte is ASCII, else
// -1. A value at or past 0x80 is left unknown on purpose: the engine compares `char`s, and that byte's signedness is
// not this reader's call.
inline int regexHexByteAt( const std::string& s, std::size_t& pos, std::size_t want ) noexcept
{
    std::size_t got   = 0;
    unsigned    value = 0;
    while( got < want && pos < s.size() && strkern::isAsciiXDigit( s[ pos ] ) )
    {
        const char d = s[ pos++ ];
        const unsigned char u = static_cast<unsigned char>( d );
        value = value * 16 + unsigned( strkern::isAsciiDigit( u ) ? d - '0' : strkern::asciiLower( u ) - 'a' + 10 );
        ++got;
    }
    ENSURES( got <= want, "no more digits are consumed than the escape has" );
    return ( got == want && value < 0x80 ) ? int( value ) : -1;
}

// The tail of the numbered escape whose letter `e` was just consumed, stepped over as the engine steps over it: the
// byte `\xHH` / `\u00HH` spells when certain, else -1 (`\cX` and a backreference are never one known byte).
inline int regexNumberedEscapeByte( const std::string& s, std::size_t& pos, char e ) noexcept
{
    EXPECTS( e == 'x' || e == 'u' || e == 'c' || ( e >= '1' && e <= '9' ), "the callers route only the escapes whose tail the engine reads" );
    if( e == 'x' || e == 'u' )
    {
        return regexHexByteAt( s, pos, e == 'x' ? 2 : 4 );
    }
    if( e == 'c' )
    {
        if( pos < s.size() && strkern::isAsciiAlpha( s[ pos ] ) )
        {
            ++pos;                                       // the control letter
        }
        return -1;
    }
    while( pos < s.size() && strkern::isAsciiDigit( s[ pos ] ) )
    {
        ++pos;                                           // the rest of a backreference's number
    }
    return -1;
}

// ── A small recursive-descent parser for the ECMAScript-subset we analyze ──────────────────────────
//
// Grammar (precedence low→high):  alt := concat ('|' concat)*   concat := repeat*   repeat := atom quant?
//   atom := '(' alt ')' | '[' class ']' | '.' | '^' | '$' | '\' escaped | literalChar
//   quant := '*' | '+' | '?' | '{' n (',' m?)? '}'
// Anything we don't model precisely (backrefs, lookarounds, unicode props, complex classes) degrades to
// riAnyChar()/ALL — SOUND. The parser builds RegexInfo directly (no separate AST node type needed). It is
// PREFILTER-ONLY: precision of this parse never affects correctness, because std::regex re-verifies.
class RegexAnalyzer
{
public:
    explicit RegexAnalyzer( const std::string& pat ) : s_( pat ) {}

    // Parse the whole pattern → the sound trigram query. On any parse shortfall we are conservative (ALL).
    TriQuery analyze()
    {
        pos_           = 0;
        skippedClass_  = false;
        RegexInfo r = parseAlt();
        // trailing unparsed input (shouldn't happen for valid regex) ⇒ be safe
        // skippedClass_: a lookaround's skip-to-matching-')' loop passed an unescaped '[' — a class may
        // hold '(' or ')', so the depth count past it is not trustworthy (see the skip loop below).
        if( pos_ != s_.size() || skippedClass_ )
        {
            return TriQuery::all();
        }
        return finishQuery( std::move( r ) );
    }

private:
    const std::string& s_;
    std::size_t        pos_ = 0;
    bool                skippedClass_ = false;   // set by the lookaround skipper; see analyze()

    bool   eof()  const { return pos_ >= s_.size(); }
    char   peek() const { return s_[ pos_ ]; }
    char   next()       { return s_[ pos_++ ]; }

    RegexInfo parseAlt()
    {
        RegexInfo left = parseConcat();
        while( !eof() && peek() == '|' )
        {
            next();                              // consume '|'
            RegexInfo right = parseConcat();
            left = riAlternate( std::move( left ), std::move( right ) );
        }
        return left;
    }

    RegexInfo parseConcat()
    {
        RegexInfo acc = riEmpty();
        bool      any = false;
        while( !eof() && peek() != '|' && peek() != ')' )
        {
            const std::size_t before = pos_;
            RegexInfo piece = parseRepeat();
            acc = any ? riConcat( std::move( acc ), std::move( piece ) ) : std::move( piece );
            any = true;
            if( pos_ == before )
            {
                break; // no progress on malformed input (e.g. unterminated `a{2,`): stop —
            }
                                          // analyze() then sees pos_ != size and returns ALL (sound full-scan).
        }
        return any ? acc : riEmpty();
    }

    RegexInfo parseRepeat()
    {
        RegexInfo atom = parseAtom();
        if( eof() )
        {
            return atom;
        }
        const char c = peek();
        if( c == '*' ) { next(); return riStar(  std::move( atom ) ); }
        if( c == '+' ) { next(); return riPlus(  std::move( atom ) ); }
        if( c == '?' ) { next(); return riQuest( std::move( atom ) ); }
        if( c == '{' )                                   // bounded/unbounded repetition {n}, {n,}, {n,m}
        {
            // We don't model the exact count for the prefilter — treat {0,*}/{1,*} soundly:
            //   {0,...} or {n,...} with n==0 ⇒ optional ⇒ ALL; {n,...} with n>=1 ⇒ child trigrams required.
            const std::size_t save = pos_;
            next();                                      // consume '{'
            long lo = 0; bool sawLo = false;
            while( !eof() && strkern::isAsciiDigit( peek() ) ) { lo = lo * 10 + ( next() - '0' ); sawLo = true; }
            // skip to closing '}' (we only need lo's zero-ness)
            while( !eof() && peek() != '}' )
            {
                next();
            }
            if( !eof() && peek() == '}' )
            {
                next();
            }
            else
            {
                pos_ = save;
                return atom;
            } // malformed → treat '{' as a literal atom already parsed
            if( sawLo && lo >= 1 )
            {
                return riPlus( std::move( atom ) ); // ≥1 mandatory copy
            }
            return riQuest( std::move( atom ) );                         // 0 mandatory copies ⇒ optional
        }
        return atom;
    }

    RegexInfo parseAtom()
    {
        EXPECTS( pos_ < s_.size(), "parseConcat hands an atom only while pattern bytes remain" );
        const char c = peek();
        if( c == '(' )
        {
            next();                                      // consume '('
            // "(?:...)" is an ORDINARY group: it CONSUMES its content when matching, unlike a lookaround.
            // Reading it as ε (the old code below did, for every "(?..." prefix) let a seam trigram span
            // across it — `std::(?:string)&` required the seam "::&" of every file, because "string" was
            // never in the query, and every real `std::string&` occurrence dropped at capped="0".
            if( pos_ + 1 < s_.size() && peek() == '?' && s_[ pos_ + 1 ] == ':' )
            {
                pos_ += 2;                                // consume '?:'
                RegexInfo inner = parseAlt();
                if( !eof() && peek() == ')' )
                {
                    next();                                // consume ')'
                }
                return inner;
            }
            // skip a lookaround prefix "(?...":   (?=  (?!  (?<=  (?<!
            if( !eof() && peek() == '?' )
            {
                // lookarounds are zero-width assertions for matching; for INDEXING treat the whole group as
                // ε (anchor-like) — sound, since we can't rely on its content appearing literally.
                // Consume to the matching ')'. A class inside the lookaround may hold '(' or ')' of its
                // own (`(?=[(])`), which this depth count can't tell from real parens — set skippedClass_
                // so analyze() falls back to ALL instead of trusting a depth that may have closed early
                // or late.
                int depth = 1; next();                   // consume '?'
                while( !eof() && depth > 0 )
                {
                    char d = next();
                    if( d == '[' ) { skippedClass_ = true; }
                    if( d == '(' ) { ++depth; }
                    else if( d == ')' ) { --depth; }
                    else if( d == '\\' && !eof() )
                    {
                        next();
                    }
                }
                return riAnchor();
            }
            RegexInfo inner = parseAlt();
            if( !eof() && peek() == ')' )
            {
                next(); // consume ')'
            }
            return inner;
        }
        if( c == '[' )
        {
            return parseClass();
        }
        if( c == '.' ) { next(); return riAnyChar(); }
        if( c == '^' || c == '$' ) { next(); return riAnchor(); }
        if( c == '\\' )
        {
            next();                                      // consume '\'
            return parseEscape();
        }
        if( c == ')' || c == '|' )
        {
            return riEmpty(); // shouldn't reach here (caller guards), be safe
        }
        // ordinary literal char — but greedily absorb a RUN of ordinary chars NOT followed by a quantifier
        // that would bind only the last char. We must stop the run before a char that has a quantifier,
        // because `abc*` means `ab` then `c*` (the * binds only `c`). So peek the NEXT char's quantifier.
        std::string run;
        while( !eof() )
        {
            const char ch = peek();
            if( std::strchr( ".[](){}|^$\\*+?", ch ) != nullptr )
            {
                break; // a metachar ends the literal run
            }
            // if the char AFTER ch is a quantifier, ch must be its own atom — stop the run before ch
            // (unless run is empty, in which case ch IS this atom and we let the run hold just ch).
            const bool nextIsQuant = ( pos_ + 1 < s_.size() ) && std::strchr( "*+?{", s_[ pos_ + 1 ] ) != nullptr;
            if( nextIsQuant && !run.empty() )
            {
                break;
            }
            run += ch; next();
            if( nextIsQuant )
            {
                break; // ch is a single-char atom that a quantifier will bind
            }
        }
        return riLiteral( run );
    }

    // [...] character class. We ENUMERATE only simple positive classes of literal chars / short ranges into
    // a small exact set; negated `[^...]`, large ranges, or class-escapes degrade to riAnyChar() (ALL).
    RegexInfo parseClass()
    {
        next();                                          // consume '['
        if( !eof() && peek() == '^' )                    // negated class — unknown byte, sound
        {
            // consume to closing ']'
            while( !eof() && peek() != ']' )
            {
                if( peek() == '\\' )
                {
                    next();
                    if( !eof() )
                    {
                        next();
                    }
                }
                else
                {
                    next();
                }
            }
            if( !eof() )
            {
                next();
            }
            return riAnyChar();
        }
        std::vector<std::string> chars;
        bool degrade = false;
        while( !eof() && peek() != ']' )
        {
            const char lo = classByte( degrade );
            if( !eof() && peek() == '-' && pos_ + 1 < s_.size() && s_[ pos_ + 1 ] != ']' )   // a range lo-hi
            {
                next();                                  // consume '-'
                const char hi = classByte( degrade );
                if( hi < lo || ( hi - lo ) > 6 )
                {
                    degrade = true; // wide range ⇒ don't enumerate (ALL)
                }
                else
                {
                    // int, not char: `char` is signed on every ABI this builds for (arm64 and x86_64
                    // alike), so CHAR_MAX == 0x7f. When hi == 0x7f (a portable, accepted `\x7f`/`\u007f`
                    // escape), a `char` loop counter can never exceed it and `ch <= hi` never goes false —
                    // an infinite loop, unbounded memory growth. An int counter keeps today's signed-char
                    // range ordering (a raw byte >= 0x80 in `hi` is still negative as char, so `hi < lo`
                    // above still degrades that case to ALL) while actually terminating at hi.
                    for( int ch = lo; ch <= hi; ++ch )
                    {
                        chars.push_back( std::string( 1, char( ch ) ) );
                    }
                }
            }
            else if( !degrade )
            {
                chars.push_back( std::string( 1, lo ) );
            }
            if( chars.size() > kMaxExactSet )
            {
                degrade = true;
            }
        }
        if( !eof() )
        {
            next(); // consume ']'
        }
        if( degrade || chars.empty() || chars.size() > kMaxExactSet )
        {
            return riAnyChar();
        }
        return riCharSet( std::move( chars ) );
    }

    // Everything after a `\` (already consumed): a boundary/anchor is ε; a numbered escape is its byte or one unknown
    // byte; a named byte (`\n` …) or an escaped metacharacter is that byte; any other letter (`\w` `\d` `\s` and their
    // negations — the screen refuses the rest upstream) is one unknown byte (ALL). Every branch is sound.
    RegexInfo parseEscape()
    {
        if( eof() )
        {
            return riAnchor();
        }
        const char e = next();
        if( e == 'b' || e == 'B' || e == 'A' || e == 'Z' || e == 'z' )
        {
            return riAnchor();
        }
        if( isNumberedRegexEscape( e ) )
        {
            const int byte = regexNumberedEscapeByte( s_, pos_, e );
            return byte >= 0 ? riLiteral( std::string( 1, char( byte ) ) ) : riAnyChar();
        }
        const char byte = unescape( e );
        return ( byte != e || !strkern::isAsciiAlpha( e ) ) ? riLiteral( std::string( 1, byte ) ) : riAnyChar();
    }

    // One member of a `[...]` class: a plain byte, or the byte an escape spells. An escape that is not ONE known byte
    // (`\w`, `\b` = backspace here, `\uHHHH` past ASCII, `\cX`, a backreference) degrades the class to ALL, its tail
    // stepped over as the engine steps over it (`[\x66]s::exists` used to enumerate {x,6,6} and drop every file).
    char classByte( bool& degrade )
    {
        EXPECTS( pos_ < s_.size(), "the class loop reads a member only while a byte is left before ']'" );
        if( peek() != '\\' )
        {
            return next();
        }
        next();                                          // consume '\'
        if( eof() )
        {
            degrade = true;
            return '\\';
        }
        const char e = next();
        if( isNumberedRegexEscape( e ) )
        {
            const int byte = regexNumberedEscapeByte( s_, pos_, e );
            degrade = degrade || byte < 0;
            return byte < 0 ? e : char( byte );
        }
        const char byte = unescape( e );
        degrade = degrade || ( byte == e && strkern::isAsciiAlpha( e ) );
        return byte;
    }

    // map an escaped char to its literal byte (the common ones); default = the char itself.
    static char unescape( char e )
    {
        switch( e ) { case 'n': return '\n'; case 't': return '\t'; case 'r': return '\r'; case 'f': return '\f'; case 'v': return '\v'; case '0': return '\0'; default: return e; }
    }
};

// Evaluate a TriQuery against ONE file's bytes → "could this file match?". This replaces the posting-list
// evaluator: with no index, the question "is trigram T in file F" is answered by searching F's bytes for
// the 3-byte string directly (a memchr-driven substring find — a fraction of the cost of having built a
// posting list for every trigram in the corpus). Semantics are IDENTICAL to the old evalTriQuery restricted
// to one file: ALL ⇒ true (full-scan fallback), NONE ⇒ false, And ⇒ every child (empty And ⇒ true, the
// AND-identity), Or ⇒ any child (empty Or ⇒ false, the OR-identity), Trigram ⇒ the file contains it. And
// short-circuits, so the common case is one rejected trigram and one pass over the file.
inline bool triQueryMatchesText( const TriQuery& q, std::string_view text ) noexcept
{
    switch( q.op )
    {
        case TriQuery::Op::All:  return true;
        case TriQuery::Op::None: return false;
        case TriQuery::Op::Trigram:
        {
            const char probe[3] = { char( ( q.tri >> 16 ) & 0xFF ), char( ( q.tri >> 8 ) & 0xFF ), char( q.tri & 0xFF ) };
            return text.find( std::string_view( probe, 3 ) ) != std::string_view::npos;
        }
        case TriQuery::Op::And:
            for( const TriQuery& k : q.kids )
            {
                if( !triQueryMatchesText( k, text ) )
                {
                    return false;
                }
            }
            return true;
        case TriQuery::Op::Or:
            for( const TriQuery& k : q.kids )
            {
                if( triQueryMatchesText( k, text ) )
                {
                    return true;
                }
            }
            return false;
    }
    return true;   // unreachable; ALL (keep the file) is the SOUND default
}

// ripgrep-style context lines (--grep-context/-before/-after). `lineStarts` is the ascending byte-offset
// of the start of every line in `s` (line 1 at lineStarts[0], etc — the same one-pass split grepHits
// already needs for line numbering, computed once per file and reused per hit rather than rescanned).
// Returns the raw text of the `count` lines strictly before/after `line` (1-based), newline-joined, no
// trailing newline, CLAMPED to [1,lineCount] (a hit on line 1 with before-context ⇒ empty string, never
// OOB). UTF-8-safe: back off any continuation byte at the cut edges — same rule as serialize.h's
// sliceBodyLines (line splits are on '\n', always a codepoint boundary, so this is normally a no-op; kept
// as the same defensive back-off in case of a corrupt/binary file slipping past ingest).
// lineStarts[i] is the byte offset AFTER the i-th '\n' (plus a leading 0), so a file ending in '\n' yields
// one phantom trailing entry equal to s.size() — an empty "line" nothing ever matches on (the hit-line
// numbering in grepHits' lineAt never reports it). Drop it so the count reflects REAL lines only; otherwise
// --grep-after on the true last content line would emit that phantom empty line instead of correctly
// clamping to "no after-context".
inline std::uint32_t grepRealLineCount( const std::string& s, const std::vector<std::size_t>& lineStarts ) noexcept
{
    std::uint32_t lineCount = std::uint32_t( lineStarts.size() );
    if( lineCount > 0 && lineStarts[lineCount - 1] == s.size() && !s.empty() && s.back() == '\n' )
    {
        --lineCount;
    }
    return lineCount;
}

// Raw text of the INCLUSIVE 1-based line range [loLine,hiLine], newline-joined, no trailing newline. The
// one slicing core shared by the context blocks and by the matched line itself, so the two can never drift
// apart on the EOF / UTF-8 edges. Caller has already clamped loLine/hiLine into [1,lineCount].
inline std::string grepLineRangeText( const std::string& s, const std::vector<std::size_t>& lineStarts,
                                      std::uint32_t lineCount, std::uint32_t loLine, std::uint32_t hiLine )
{
    // byteEnd for the LAST real line must exclude a trailing '\n' too (that's the phantom-line's newline,
    // trimmed out of lineCount but still physically present in `s` — without this, --grep-after=N that
    // reaches the true last line would emit one extra blank line at the end).
    const std::size_t byteStart = lineStarts[ loLine - 1 ];
    const std::size_t byteEnd   = ( hiLine < lineCount ) ? ( lineStarts[ hiLine ] - 1 )                 // exclude hiLine's trailing '\n'
                                 : ( !s.empty() && s.back() == '\n' ) ? s.size() - 1 : s.size();        // last real line: to end of file, minus its own trailing '\n' if any
    // UTF-8 boundary back-off, same rule as serialize.h's truncateUtf8WithEllipsis: a cut is mid-sequence
    // exactly when the byte AT the cut is a continuation byte, so back off WHILE that holds and stop on the
    // first lead/ASCII byte. The old form tested s[be-1] instead and therefore walked off the END of a
    // COMPLETE sequence — a context line ending in "—" (0xE2 0x80 0x94) lost both continuation bytes and
    // was emitted as a lone 0xE2, which is not valid UTF-8 and killed `xmllint --noout` (G4) from inside
    // CDATA. `be == s.size()` is a boundary by definition, hence the `be < s.size()` guard.
    std::size_t bs = byteStart, be = byteEnd;
    if( be > s.size() )
    {
        be = s.size(); // defensive (shouldn't happen: lineStarts derived from s)
    }
    while( bs < be && ( static_cast<unsigned char>( s[bs] ) & 0xC0 ) == 0x80 )
    {
        ++bs; // skip into the first whole codepoint
    }
    while( be > bs && be < s.size() && ( static_cast<unsigned char>( s[be] ) & 0xC0 ) == 0x80 )
    {
        --be; // cut only ON a boundary
    }
    return s.substr( bs, be - bs );
}

inline std::string grepContextSlice( const std::string& s, const std::vector<std::size_t>& lineStarts, std::uint32_t line, int count, bool before )
{
    if( count <= 0 )
    {
        return {};
    }
    const std::uint32_t lineCount = grepRealLineCount( s, lineStarts );
    if( line < 1 || line > lineCount )
    {
        return {}; // degrade: out-of-range hit line ⇒ no context, never OOB
    }

    std::uint32_t lo, hi;   // inclusive 1-based line range to emit
    if( before )
    {
        if( line == 1 )
        {
            return {}; // clamp at file start: 0 before-lines
        }
        hi = line - 1;
        lo = ( hi > std::uint32_t( count ) ) ? hi - std::uint32_t( count ) + 1 : 1;
    }
    else
    {
        if( line >= lineCount )
        {
            return {}; // clamp at file end: 0 after-lines
        }
        lo = line + 1;
        const std::uint32_t want = lo + std::uint32_t( count ) - 1;
        hi = ( want < lineCount ) ? want : lineCount;
    }
    return grepLineRangeText( s, lineStarts, lineCount, lo, hi );
}

// A single minified/generated line can be megabytes; the matched line is emitted for EVERY hit, so it is
// capped (ripgrep does the same). The cut backs off any UTF-8 continuation byte so the emitted text is
// always valid UTF-8 — G4 depends on it. Chosen wide enough that a normal source line is never touched.
inline constexpr std::size_t kGrepMatchedLineMaxBytes = 512;

// The MATCHED line itself (P5): the text the agent actually searched for, which neither the bare hit nor
// the before/after blocks ever showed. Empty when the hit line is out of range (degrade, never OOB).
//
// THE CUT IS DISCLOSED, not silent. `fullBytesOut` (optional) is set to the WHOLE line's byte length when
// — and only when — the cap fired, and left alone otherwise, so a caller's 0 means "not truncated". This
// is the ONE piece of content a grep answer carries, and a 512-byte source line and a truncated 50 KB
// minified line used to print byte-identical payloads with nothing on the row telling them apart
// (METHODOLOGY §9 #3/#4: never cut silently, and the honesty lives in an attribute). The number is the
// TRUE size rather than a bare capped="1" because it is what decides the reader's next move — the row
// already carries the deterministic follow-up (p=/l= and the root's next=), and how much was dropped is
// what says whether following it is worth a read.
//
// No ellipsis here, deliberately, and this is where this cut differs from cleanSig's: a grep payload is
// RAW FILE BYTES by contract — the boolean --and/--not filter reads the same line (grepWholeLine below),
// and the --at= follow-up on the row is expected to reproduce it — so a character that is not in the file
// must not be spliced into it. The attribute carries the fact instead.
inline std::string grepMatchedLine( const std::string& s, const std::vector<std::size_t>& lineStarts, std::uint32_t line,
                                    std::uint32_t* fullBytesOut = nullptr )
{
    const std::uint32_t lineCount = grepRealLineCount( s, lineStarts );
    if( line < 1 || line > lineCount )
    {
        return {};
    }
    std::string text = grepLineRangeText( s, lineStarts, lineCount, line, line );
    if( text.size() > kGrepMatchedLineMaxBytes )
    {
        if( fullBytesOut != nullptr )
        {
            *fullBytesOut = std::uint32_t( text.size() );
        }
        std::size_t cut = kGrepMatchedLineMaxBytes;
        while( cut > 0 && ( static_cast<unsigned char>( text[cut] ) & 0xC0 ) == 0x80 )
        {
            --cut; // never split a codepoint
        }
        text.resize( cut );
    }
    return text;
}

// The WHOLE matched line, uncapped, as a zero-copy view into `s` — the ANSWER-BEARING twin of
// grepMatchedLine above, which is a DISPLAY helper and truncates at kGrepMatchedLineMaxBytes. The two must
// never be confused: the boolean --and=/--not= filter (G3) evaluated its terms against the display string
// and so read only the first 512 bytes of every line, which broke it in both directions — a required term
// past byte 512 dropped a hit that a pure identity (--grep=X --and=X) must keep, and a forbidden term past
// byte 512 went unseen so --not RETAINED the row it was asked to exclude. No UTF-8 back-off here on
// purpose: term matching is a BYTE substring search (grepTextSatisfiesTerms), and trimming a trailing
// partial codepoint could only ever cut a byte a term might need. Empty view when the line is out of range
// (degrade, never OOB) — an empty line satisfies no required term, which is the safe verdict.
inline std::string_view grepWholeLine( const std::string& s, const std::vector<std::size_t>& lineStarts, std::uint32_t line ) noexcept
{
    const std::uint32_t lineCount = grepRealLineCount( s, lineStarts );
    if( line < 1 || line > lineCount )
    {
        return {};
    }
    // Same slicing rule as grepLineRangeText: exclude the line's own trailing '\n', and on the last real
    // line stop before the file's trailing '\n' if it has one.
    const std::size_t byteStart = lineStarts[ line - 1 ];
    std::size_t       byteEnd   = ( line < lineCount ) ? ( lineStarts[ line ] - 1 )
                                : ( !s.empty() && s.back() == '\n' ) ? s.size() - 1 : s.size();
    if( byteEnd > s.size() )
    {
        byteEnd = s.size();   // defensive (shouldn't happen: lineStarts derived from s)
    }
    if( byteEnd < byteStart )
    {
        return {};            // defensive: an inverted range yields nothing, never a negative length
    }
    return std::string_view( s ).substr( byteStart, byteEnd - byteStart );
}

// One un-enriched match WITHIN a file: 1-based line + the byte offset the match starts at. This is all a
// scanning worker produces (8 B, POD) — the owning file is the slot index, and the strings (enclosing
// chain, matched line, context) are built later, only for the matches that survive the budget, so a common
// pattern over a big tree never materializes megabytes of text it is about to throw away.
struct GrepMatchSite { std::uint32_t line; std::uint32_t byteOffset; };
static_assert( sizeof( GrepMatchSite ) == 8, "GrepMatchSite must stay an 8-byte POD" );

// The same match once its file is known — what the budget-truncated, path-sorted list holds.
struct GrepRawHit { std::uint32_t fileId; std::uint32_t line; std::uint32_t byteOffset; };
static_assert( sizeof( GrepRawHit ) == 12, "GrepRawHit must stay a 12-byte POD" );

// Scan ONE file's bytes for `pat` (literal, re == nullptr) or `re` (regex), appending at most `hitCapCount`
// sites to `out`. Pure function of (text, pattern) — no shared state — which is what makes the caller's
// parallel fan-out deterministic. Matches arrive in ascending position, so newlines are counted only over
// the gap since the previous match (rescanning from byte 0 per hit made hit-dense large files O(hits×size)).
//
// §A0 — hitCapCount is a std::size_t, and every budget/window quantity on this path is 64-bit for the same
// reason: the cap used to be an `int` derived from `cap * 4`, so `--limit=536870912` overflowed the product
// NEGATIVE, collected nothing, and the release binary reported hits="0" hits_capped="0" at exit 0 — a
// confident false zero. There is no int arithmetic left between the CLI value and this comparison.
//
// `isAbandoned` says the regex engine ABANDONED a match in this text (RegexVerdict::Exhausted): the sites
// appended before it are real, but the file's answer is unknown past that line, so the caller must not
// present the collection as a measurement (a literal scan never sets it). `regexLinesSkipped` counts the lines
// `linePolicy` kept from the engine because they were longer than its stack can take (src/regexguard.h,
// maxEngineSubjectBytes): a match on one of them is neither found nor ruled out, so the hits are a floor.
struct GrepScanVerdict
{
    bool          isAbandoned       = false;
    std::uint32_t regexLinesSkipped = 0;
};

// The 1-based line number of `pos` in the literal path, counting only the newlines between `scanned` and `pos` and
// advancing `scanned` to `pos`. Kept out of grepScanText so that function reads as its two scan strategies and not
// as a scan loop with a cursor inlined into it.
inline std::uint32_t lineAtOffset( const std::string& text, std::size_t pos, std::size_t& scanned, std::uint32_t& line ) noexcept
{
    for( std::size_t i = scanned; i < pos; ++i )
    {
        if( text[i] == '\n' )
        {
            ++line;
        }
    }
    scanned = pos;
    return line;
}

// `wordBounded` (literal only): a site an identifier byte flanks is not a site — tested before it is counted, so the cap is spent
// on whole-word sites alone (a long run of a longer word cannot use the cap up and hide a real site after it).
// `patFolded` (#1203): the pattern ASCII-lowered, non-empty only when this scan compares case-insensitively (strkern::ciFindLiteral).
[[nodiscard]] inline GrepScanVerdict grepScanText( const std::string& text, const std::string& pat, const GuardedRegex* re,
                                                   std::size_t hitCapCount, std::vector<GrepMatchSite>& out, RegexLinePolicy linePolicy = {},
                                                   bool wordBounded = false, std::string_view patFolded = {} )
{
    std::uint32_t line    = 1;
    std::size_t   scanned = 0;

    if( re != nullptr )
    {
        // LINE-ORIENTED MATCHING (2026-09-09) — each line is its own search range, which is what makes
        // `^` and `$` LINE anchors without asking the standard library for `std::regex::multiline`.
        //
        // Two things forced this shape, and both are load-bearing:
        //
        //  1. THE SEMANTICS. Handing the whole file to one iterator made ECMAScript's `^` match only at
        //     offset 0 and `$` only at end-of-file, in a verb whose every answer is a LINE (`l=`, one line
        //     of CDATA). `--regex='^#include'` reported 1 hit on src/ where rg reported 1648. grep, rg,
        //     tgrep and every editor's find box read those anchors per line; so does this now.
        //  2. WHY NOT std::regex::multiline. It is the obvious fix and it is not usable. Apple libc++'s
        //     `__l_anchor_multiline<char>::__exec` reads `*std::prev(__s.__current_)` before testing
        //     whether the match position IS the first character, so at offset 0 it reads one byte BEFORE
        //     the buffer. Measured 2026-09-09 on this tree: a 40-line standalone with no ripwire code —
        //     default-constructed regex, assigned, `sregex_iterator` per file — faults on 74 of ~130 of
        //     this repository's own headers, single-threaded, and `--regex='^'` over src/ crashed 8 of 10
        //     runs (EXC_BAD_ACCESS in that frame, address one byte low; SIGBUS when the string's buffer
        //     starts a page). Content-dependent, because a byte before a heap buffer is usually readable.
        //     A gate cannot defend against a standard-library out-of-bounds read; not using the node can.
        //
        // Consequence, stated because it is a real narrowing: a match may no longer SPAN lines. `.` never
        // could (ECMAScript's dot excludes line terminators), but `[\s\S]*` could and now cannot — the
        // same line-oriented contract grep and rg have, where crossing lines is an opt-in mode neither
        // this verb nor rg's default offers. A trailing `\r` is outside every line's range, so `$` behaves
        // on CRLF input the way rg's `--crlf` does rather than never matching.
        //
        // The engine can give up DURING a match (libc++'s error_complexity/error_stack) on a pattern the
        // structural screen ADMITS — an admitted pattern whose cost in the subject is super-linear, such as
        // `(a|aa){1,100}b$`, over a pathological line; the multi-quantifier family (a*a*a*a*a*b) this note used
        // to name is refused at admission since #484, and the overlapping-alternation shape ((a|a)+z) since
        // M2-c, both before a byte reaches an engine. Only
        // construction was guarded before A4-F10, and an uncaught throw here reached std::terminate; A4-F10
        // then skipped the rest of the file, which kept the run alive but left a silent floor. GuardedRegex
        // now owns the catch and says Exhausted: this file's sites so far are kept, scanning it stops (as the
        // skip did), and the caller is told, so the answer is refused by name instead of printed as a count.
        //
        // A trailing newline TERMINATES the last line, it does not begin an empty one, and an empty
        // file has no lines at all: grep reports one match of `^` per real line and none in an empty
        // file. Without both guards a zero-width pattern gains one phantom hit per file, on a line
        // number no reader could open. GuardedRegex::forEachLineMatch owns the line loop and both rules,
        // together with the literal paths (a literal pattern never reaches the engine; a line holding none
        // of the pattern's required literals is never handed to it) and the long-line skip — one owner, so
        // the fast paths and the engine read lines the same way (test/regexguardcheck.sh arm (j) diffs them).
        const RegexLineScan scan = re->forEachLineMatch( text, linePolicy, [ & ]( std::uint32_t line, std::size_t byteOffset )
        {
            out.push_back( { line, std::uint32_t( byteOffset ) } );
            return out.size() < hitCapCount;
        } );
        if( scan.verdict == RegexVerdict::Exhausted )
        {
            DISCLOSE( Diagnostics::answerRefused, "the verdict makes --regex refuse by name (the file and the cause on stderr, exit 1); no hit is reported",
                      "grep: the regex engine abandoned a match (catastrophic backtracking?) — the verb refuses the answer" );
        }
        scanned = text.size();   // the literal branch's cursor is not shared with this one; keep it honest
        return { scan.verdict == RegexVerdict::Exhausted, scan.skippedLineCount };
    }
    const auto next = [ & ]( std::size_t from ) { return patFolded.empty() ? strkern::find( text, pat, from ) : strkern::ciFindLiteral( text, patFolded, from ); };
    for( std::size_t pos = next( 0 ); pos != std::string::npos; pos = next( pos + 1 ) )
    {
        if( wordBounded && !darkflags::wholeWordAt( text, pos, pat.size() ) )
        {
            continue;
        }
        out.push_back( { lineAtOffset( text, pos, scanned, line ), std::uint32_t( pos ) } );
        if( out.size() >= hitCapCount )
        {
            break;
        }
    }
    return {};
}

// ── THE syntax option set every --regex construction uses ─────────────────────────────────────────────
//
// One constant, three construction sites (the compile probe below, the indexed-file worker, and the
// unindexed-aux scan). A pattern that COMPILES under one flag set and MATCHES under another is a defect
// with no symptom, and this file spelled the literal out three times.
//
// NOTE WHAT IS **NOT** HERE: `std::regex::multiline`. Line anchors are what this verb owes its reader,
// but that flag is how you do NOT get them on this platform — Apple libc++'s `__l_anchor_multiline`
// reads one byte before the buffer at offset 0 and faults on real source text (the measurement is in
// grepScanText's header, where the replacement lives). `^` and `$` are line anchors because
// grepScanText searches ONE LINE AT A TIME, not because of a syntax option. Leave this set alone: the
// prefilter's compile probe and both scanners must agree about what compiles, and adding `multiline`
// here would reintroduce a standard-library out-of-bounds read that no gate in this tree can catch.
// The trigram prefilter is unaffected either way — Cox treats an anchor as ε (riAnchor above), which is
// sound under both readings, so no candidate set narrows on one.
// Gated by test/grepanchorcheck.sh.
constexpr auto kGrepRegexSyntax = kRegexEcmaScript | kRegexOptimize;

// #1203: a folded --regex compiles with icase (the trigram prefilter is skipped for it).
constexpr auto grepRegexSyntaxFor( bool caseFold ) noexcept
{
    return caseFold ? ( kGrepRegexSyntax | kRegexIcase ) : kGrepRegexSyntax;
}

// #1203: does the pattern's letter case matter? Smart (the --grep default) is sensitive when the pattern
// holds an upper-case letter (the rg/fff rule). `isRegex`: a folded --regex loses the literal plan, so
// --regex keeps main's case-sensitive default.
inline bool grepCaseInsensitive( std::string_view mode, std::string_view pat, bool isRegex = false ) noexcept
{
    if( mode == "insensitive" ) { return true; }
    if( mode == "sensitive" )   { return false; }
    if( isRegex ) { return false; }   // --regex keeps main's case-sensitive default; smart is the --grep rule
    bool hasLetter = false;
    for( const char c : pat )
    {
        if( c >= 'A' && c <= 'Z' ) { return false; }
        hasLetter = hasLetter || ( c >= 'a' && c <= 'z' );
    }
    return hasLetter;   // a letter-free pattern folds to itself, so the byte-exact path answers the same and keeps its sieve
}

// The boolean AND/NOT terms read the smart RULE itself, not the letter-free shortcut above: smart is "sensitive
// when the pattern holds an upper-case letter, insensitive otherwise", so `--grep=123 --and=foo` folds `foo` (the
// help text says so). Only the base scan takes the byte-exact shortcut, where folding cannot change an answer.
inline bool grepTermsCaseInsensitive( std::string_view mode, std::string_view pat, bool isRegex ) noexcept
{
    if( mode == "insensitive" ) { return true; }
    if( mode == "sensitive" )   { return false; }
    if( isRegex ) { return false; }
    for( const char c : pat )
    {
        if( c >= 'A' && c <= 'Z' ) { return false; }
    }
    return true;
}

// §P0.4 — does the user's --regex pattern COMPILE? An invalid pattern is a user error, not a measurement:
// `--regex='(fnv1a'` used to return hits="0" at exit 0 with an empty stderr, byte-identical to a true
// negative on every channel. Returns the engine's diagnostic when the pattern is invalid, nullopt when it
// compiles, so the CLI seam can refuse before any scanning happens.
//
// This is deliberately the VERIFIER's compile — the one whose failure means "your pattern is invalid". The
// trigram PREFILTER's parse (RegexAnalyzer, see the note at the top of that section) is allowed to fail and
// degrade: it only ever widens the candidate set, so its imprecision cannot change a result. Refusing here,
// ahead of both paths, is also why --no-prefilter refuses identically.
//
// The screens and the compile live in src/regexguard.h (compileGuardedRegex), shared with every other entry
// point a user's pattern reaches; this wrapper pins --regex's own syntax set to them, so the probe compiles
// under exactly the flags the scanners below match with.
// `caseFold` (#1203): the SAME flag set the scanners compile with.
inline std::optional<std::string> regexCompileError( const std::string& pat, bool caseFold = false )
{
    return compileGuardedRegex( pat, grepRegexSyntaxFor( caseFold ) ).refusal;
}

// regex=false → literal substring; regex=true → ECMAScript regex. Every ingested file is read and scanned
// once, in parallel; for regex, a file is handed to the std::regex verifier only if the sound Russ-Cox
// trigram query derived from the pattern is satisfied by its bytes, and noPrefilter forces the full-scan
// oracle (every file) so the gate can prove prefiltered == full-scan. The prefilter only changes WHICH
// files the verifier opens, never which lines are kept.
// grepEnrich()'s ctxBefore/ctxAfter (default 0) request N ripgrep-style context lines around each hit
// (--grep-context/-before/-after); default 0 ⇒ GrepHit::before/after stay empty. GrepHit::text (the
// matched line) is always filled — it is the point of a search result.
//
// DETERMINISM (a hard law, and this is a parallel path): the workers write into per-file slots they alone
// own, and NOTHING downstream depends on the order in which files finished. The budget is applied AFTER
// the fan-out, in the canonical tier-then-path order below (it used to be ascending fileId, which let the
// ceiling keep an early doc file's hits and drop a later source file's) — so which hits survive a
// truncation is a pure function of the corpus, never of thread scheduling, and always the order's tail.
//
// §P11.1 — the returned ORDER is TIER-then-path, not path alone. Plain path-alphabetical order plus the
// caller's fixed row cap is a systematic bias against code on any doc-bearing repo: on ripwire's own tree
// `--grep=DISCLOSE` filled 66 of its 100 shown rows with markdown and left no `test/` row at all,
// because `AGENTS.md` and other long-named docs sort above `src/` and the cap always cuts the tail. Ordering HERE
// rather than in the emitter keeps the CLI verb and the MCP `grep` verb on ONE order — they already share
// this collection precisely so they cannot diverge. Path-alphabetical survives untouched INSIDE a tier, so
// a file's hits stay contiguous, which pass 4's one-read-per-file caching depends on.
//
// §A1 — the collection budget is a FIXED CEILING and no longer scales with the caller's page window. It
// used to be `cap * 4` with `cap = max(100, offset + limit)`: collection stopped mid-tree in ascending
// fileId order, the tier-then-path sort ran over whatever that happened to admit, and so EVERY page was a
// window into a differently-ranked list. Walking `--limit=100` pages over a 1173-hit pattern never served 59
// rows and served 59 others twice, and `total=` GREW as the offset advanced. Nothing the caller passes may
// influence WHAT is collected — that is the whole invariant, and it is why the row cap is not a parameter of
// grepCollect() at all. This ceiling is the one the pre-fix `--limit=1000000` run already reached, so a
// run that asked for everything is unchanged; hits_capped="1" keeps its meaning (ceiling reached ⇒ the
// reported hits= is a FLOOR).
inline constexpr std::size_t kGrepCollectionBudget = 4000000;

// The whole tier-then-path-ordered raw hit list plus the bits the emitter must disclose. Split from the
// enrichment (below) because a common pattern collects ~10^6 raw hits over a repo this size: at 12 B each
// that is cheap, while materializing every hit's matched line, context and enclosing chain is not — and the
// caller only ever PRINTS a window of them.
//
// T1 (completeness claims): `unreadableFiles` and `degraded` are the scan's own honesty bits. The emitters
// may claim complete= (every occurrence in the index is listed) ONLY when the scan provably read every
// indexed file end to end — a file the worker could not read, or a worker that died mid-scan, makes the
// hit set a floor, and a floor must never wear the claim. Both are deterministic facts of the corpus/disk
// state, not of thread timing (the read either succeeds or fails per file, whichever worker draws it).
// The DISCLOSE sink a grepCollect worker writes from its own thread: the flag GrepCollection::degraded is built from
// after the join. Atomic because any worker may be the one that throws; relaxed because the join orders it.
struct ScanWorkerDegrade
{
    enum class DisclosureWhy : std::uint8_t
    {
        WorkerThrew,   // an exception escaped the per-file loop: the files that worker had not reached are unscanned
    };
    std::atomic<bool>& degraded;
    void disclose( DisclosureWhy ) noexcept   // every reason records the same fact
    {
        degraded.store( true, std::memory_order_relaxed );
    }
};

struct GrepCollection
{
    std::vector<GrepRawHit> raw;
    bool                    isBudgetReached = false;
    std::uint32_t           unreadableFiles = 0;
    bool                    degraded        = false;
    // A --regex scan whose engine ABANDONED a match (RegexVerdict::Exhausted) in this many indexed files — every
    // stopped file, one cause. Nonzero ⇒ the hit set is a floor, so `degraded` is set too, and the CLI refuses it
    // by name rather than print a count the engine never finished (literal scans: 0). firstRegexAbandonedFile is
    // the lowest such fileId — what the refusal sentence names.
    // (The per-file match budget was a second cause here until the PR #397 review removed it: it refused fast
    // linear answers and bounded nothing the engine's own spin-up does not, so a stopped scan has ONE cause again.)
    std::uint32_t           regexAbandonedFiles     = 0;
    std::uint32_t           firstRegexAbandonedFile = 0;
    // A --regex scan's lines the engine was never handed because they were longer than a scan thread's stack can take
    // (GrepScanVerdict). A match there is neither found nor ruled out, so nonzero makes hits= a floor; it does NOT set
    // `degraded` — every other line was read, and the answer is printed with the count beside it rather than refused.
    // `regexStackBytes` is the ONE stack size every scan thread was told (runOnStackThreads settles it before any file is
    // read, so no file's outcome depends on which thread took it; below kGrepScanStackBytes means the system refused the
    // full size), and `regexLineBytesMax` the engine line bound that size gives this pattern — the same on every thread
    // (SIZE_MAX where the engine does not recurse per byte). Both 0 for a literal scan.
    std::uint64_t           regexLinesSkipped       = 0;
    std::size_t             regexLineBytesMax       = 0;
    std::size_t             regexStackBytes         = 0;
    // honest-lex: one row per LINE. occ[i] = how many occurrences row i stands for (grepFoldLines); EMPTY when every row
    // stands for one, so an answer with no line holding the pattern twice carries nothing.
    std::vector<std::uint32_t> occ;
    // EARLY-STOP: the caller gave this pattern a line cap (grepCollectEach `lineCaps`) and the scan found MORE lines than it, so it
    // stopped reading for this pattern; `raw` is then EMPTY — the hits it had were whichever files the workers reached first, never
    // an answer — and the only fact the collection states is "more than the cap", which is a pure function of the corpus.
    bool saturated = false;

    // The scan-side completeness conditions, stated ONCE for both emitters (the CLI XML root and the MCP
    // JSON payload) so the condition cannot fork between them — each emitter ANDs in only its own arms
    // (the CLI's regex exclusion, and each dialect's page-covers-everything test).
    bool cleanScan() const noexcept { return !isBudgetReached && unreadableFiles == 0 && !degraded; }
};

// How many files a per-file bit vector marks, and the lowest fileId among them — one cause's share of a stopped scan.
struct AbandonedFileCount { std::uint32_t count; std::uint32_t firstFileId; };

// How many files the per-file bit vector marks, and the lowest fileId among them — what a stopped --regex scan's
// refusal counts and names. One pass, in ascending fileId order, so the file the sentence names is a pure function
// of the corpus, never of which worker finished first.
// (A stopped scan had TWO causes until the PR #397 review removed the guard's per-file match budget: this read two
// bit vectors and split the set so the engine's sentence could not claim the budget's files. One cause, one vector.)
inline AbandonedFileCount countStoppedFiles( const std::vector<char>& perFileAbandoned ) noexcept
{
    AbandonedFileCount out{ 0, 0 };
    for( std::uint32_t f = 0; f < std::uint32_t( perFileAbandoned.size() ); ++f )
    {
        if( perFileAbandoned[f] != 0 && out.count == 0 )
        {
            out.firstFileId = f;
        }
        out.count += perFileAbandoned[f] != 0 ? 1u : 0u;
    }
    return out;
}

// THE SCAN THREADS' STACK — explicit, because libstdc++'s regex matcher recurses once per state it visits and a
// long matching line is a deep recursion: on the 8 MiB glibc default `--regex='a*b'` died with SIGSEGV on a line of
// about 26 KB. A bigger stack moves that line bound up in proportion (maxEngineSubjectBytes) and costs only address
// space until a match actually recurses. 256 MiB × 16 workers is 4 GiB reserved, committed only as deep as the
// deepest line goes, and at most half of each stack by construction. MEASURED in the lane that set it (thread
// start-up and a warm scan of this tree, 8 MiB vs 256 MiB, interleaved: no difference past run-to-run noise); the
// line bounds it buys are in the CHANGELOG entry. Literal scans use the same threads and never recurse.
inline constexpr std::size_t kGrepScanStackBytes = 256 * 1024 * 1024;

// FAULT INJECTION (non-NDEBUG; faultSwitchOn is constexpr false under NDEBUG): RIPWIRE_FAULT_SCAN_STACK_MIXED=1 refuses every
// ODD scan thread any stack above half of what was asked, so one scan obtains two sizes — the degrade a strict overcommit
// policy or an address-space ulimit produces, made deterministic and reachable on every platform (regexguardcheck arm (n)).
inline bool isScanStackRefusedByFault( std::size_t threadIndex, std::size_t tryBytes, std::size_t askedBytes ) noexcept
{
    static const bool isMixed = rw::faultSwitchOn( "RIPWIRE_FAULT_SCAN_STACK_MIXED" );
    return isMixed && threadIndex % 2 == 1 && tryBytes > askedBytes / 2;
}

// Pass 2 of a scan, for ONE pattern's per-file sites: RANK the hit files, THEN spend the budget in that order (thread-order-independent).
// `perFileSites` is consumed (its sites move into the collection's rows); the file-level facts are the pass-1 read's.
struct GrepPassOneFacts
{
    std::uint32_t unreadableFiles    = 0;
    bool          workerDegraded     = false;
    std::size_t   engineLineBytesMax = 0;
    std::size_t   regexStackBytes    = 0;   // 0 for a literal scan
};
inline GrepCollection rankGrepSites( const IngestResult& ing, std::vector<std::vector<GrepMatchSite>>& perFileSites, const std::vector<char>& perFileAbandoned,
                                     const std::vector<std::uint32_t>& perFileSkipped, const GrepPassOneFacts& facts )
{
    const std::uint32_t fileCount   = std::uint32_t( perFileSites.size() );
    const std::size_t   budgetCount = kGrepCollectionBudget;
    // §P11.1: the canonical order is TIER-then-path (see grepCollect's header comment), keyed once per FILE
    // through filter.h's shared pathTierIndexOver/compareTierThenPath (the LB-G key every tier-sorted verb
    // uses), never inside a per-hit comparator: pathTierOf() lowercases an extension into a fresh std::string.
    // RANK BEFORE CUT: the budget used to run in ascending fileId order BEFORE this sort, so when it fired the
    // survivors were whatever files the crawl listed first. On a fixture of two hit-dense docs/*.md files and
    // one src/ file the answer read files="2" hits="4000000" hits_capped="1" and held no source hit at all —
    // the head of the tier order lost to its tail. Ranked first, the ceiling only ever drops the TAIL of the
    // canonical order (the least relevant tier's last files), so the collected list is a PREFIX of the uncapped
    // one. The fileId tiebreak makes the order total (two roots may spell one path).
    std::vector<std::uint32_t> hitFileIds;
    hitFileIds.reserve( fileCount );
    for( std::uint32_t f = 0; f < fileCount; ++f )
    {
        if( !perFileSites[f].empty() )
        {
            hitFileIds.push_back( f );
        }
    }
    {
        const std::vector<std::uint8_t> tierOfFile = pathTierIndexOver( ing, hitFileIds, []( std::uint32_t f ) { return f; } );
        std::sort( hitFileIds.begin(), hitFileIds.end(), [ & ]( std::uint32_t a, std::uint32_t b )
                   {
                       const int c = compareTierThenPath( ing, tierOfFile, a, b );
                       return c != 0 ? c < 0 : a < b;
                   } );
    }
    std::vector<GrepRawHit> raw;
    for( std::size_t rankIndex = 0; rankIndex < hitFileIds.size() && raw.size() < budgetCount; ++rankIndex )
    {
        const std::uint32_t f = hitFileIds[rankIndex];
        for( const GrepMatchSite& site : perFileSites[f] )
        {
            raw.push_back( { f, site.line, site.byteOffset } );
            if( raw.size() >= budgetCount )
            {
                break;   // a file the ceiling cuts part-way keeps its FIRST sites; every later-ranked file is dropped whole
            }
        }
    }
    ASSUME( raw.size() <= budgetCount, "pass 2 stops at the ceiling" );
    std::vector<std::vector<GrepMatchSite>>().swap( perFileSites );   // the rows hold the sites now: the per-file lists go before the sort

    // fileRank is a dense position in the tier-then-path order, so the comparator below is pure integer work and
    // a file's hits stay contiguous (pass 4's one-read-per-file caching depends on that).
    std::vector<std::uint32_t> fileRank( fileCount, UINT32_MAX );
    for( std::uint32_t rankIndex = 0; rankIndex < std::uint32_t( hitFileIds.size() ); ++rankIndex )
    {
        fileRank[hitFileIds[rankIndex]] = rankIndex;
    }

    std::sort( raw.begin(), raw.end(), [ & ]( const GrepRawHit& a, const GrepRawHit& b )
               {
                   if( fileRank[a.fileId] != fileRank[b.fileId] )
                   {
                       return fileRank[a.fileId] < fileRank[b.fileId];
                   }
                   if( a.line != b.line )
                   {
                       return a.line < b.line;
                   }
                   return a.byteOffset < b.byteOffset;                // total order: two hits on ONE line stay in scan order
               } );

    // read the bit BEFORE the move — a braced-init-list is evaluated left to right, so `raw.size()` after
    // `std::move( raw )` would read a moved-from vector and always report "not capped"
    const bool isBudgetReached = raw.size() >= budgetCount;
    const AbandonedFileCount stopped = countStoppedFiles( perFileAbandoned );   // one pass: `degraded` reads the set, the refusal its first file
    std::uint64_t regexLinesSkipped = 0;
    for( const std::uint32_t skipped : perFileSkipped )
    {
        regexLinesSkipped += skipped;
    }
    return { std::move( raw ), isBudgetReached, facts.unreadableFiles, facts.workerDegraded || stopped.count != 0, stopped.count, stopped.firstFileId,
             regexLinesSkipped, facts.engineLineBytesMax, facts.regexStackBytes };
}

// One site of grepCollectEach's pass 1, tagged with the pattern (its index in `pats`) that found it.
struct PatternSite
{
    std::uint32_t pattern;
    GrepMatchSite site;
};

// grepCollectEach's pass 2: rank each pattern's sites, building ONE pattern's per-file table at a time from the pattern-tagged per-file
// runs (each run is in pattern order, so a cursor per file walks it once). Pattern k's table holds what a [k][f] slot would have held,
// in the same order, so every collection is byte-identical to the one-table-per-pattern layout. rankGrepSites frees the table it is
// handed (its rows hold the sites by then), so each pattern gets a fresh one: one table is alive at a time, never patterns x files.
// `perFileSites` is consumed: a file's run is freed once its last pattern's sites are copied out, so a one-pattern scan never holds
// the tagged runs and the table whole at once (CR #1030: 64 files of 1 MiB of "x\n" held 256 MiB of runs beside the table).
inline std::vector<GrepCollection> rankEachPattern( const IngestResult& ing, std::size_t patternCount, std::vector<std::vector<PatternSite>>& perFileSites,
                                                    const std::vector<char>& perFileAbandoned, const std::vector<std::uint32_t>& perFileSkipped,
                                                    const GrepPassOneFacts& facts )
{
    std::vector<std::uint32_t> hitFiles;   // only a file with a site can hold one for any pattern
    for( std::uint32_t f = 0; f < perFileSites.size(); ++f )
    {
        if( !perFileSites[f].empty() )
        {
            hitFiles.push_back( f );
        }
    }
    std::vector<std::size_t>                cursor( perFileSites.size(), 0 );
    std::vector<std::vector<GrepMatchSite>> table;
    std::vector<GrepCollection>             out;
    out.reserve( patternCount );
    for( std::uint32_t k = 0; k < patternCount; ++k )
    {
        table.assign( perFileSites.size(), {} );
        for( std::uint32_t f : hitFiles )
        {
            std::vector<PatternSite>& run = perFileSites[f];
            for( ; cursor[f] < run.size() && run[cursor[f]].pattern == k; ++cursor[f] )
            {
                table[f].push_back( run[cursor[f]].site );
            }
            if( cursor[f] == run.size() && !run.empty() )
            {
                std::vector<PatternSite>().swap( run );   // every pattern's sites of this file are out: the run is done
                cursor[f] = 0;
            }
        }
        out.push_back( rankGrepSites( ing, table, perFileAbandoned, perFileSkipped, facts ) );
    }
    return out;
}

// EARLY-STOP's shared state for one grepCollectEach scan: the distinct lines found so far per capped pattern (every worker adds its
// file's), and which patterns are still live — a pattern is live until its count passes its cap. Workers read it once per file.
// FAULT INJECTION (non-NDEBUG): RIPWIRE_FAULT_SCAN_UNCAPPED=1 ignores every cap, so each pattern is read in every file, as before
// EARLY-STOP — the twin test/qsitescapcheck.sh compares the answer against.
class GrepLineCaps
{
public:
    explicit GrepLineCaps( std::span<const std::uint32_t> caps )
        : caps_( caps ), on_( !uncappedByFault() && std::ranges::any_of( caps, []( std::uint32_t c ) { return c != 0; } ) ),
          lines_( on_ ? caps.size() : 0 )
    {
    }

    bool on() const noexcept { return on_; }

    // a worker's per-file view: `live` (sized one per pattern when on(), else empty) gets each pattern's flag; false when none is live
    bool refresh( std::vector<char>& live ) const noexcept
    {
        bool any = !on_;
        for( std::size_t k = 0; on_ && k < caps_.size(); ++k )
        {
            live[ k ] = char( isLive( k ) );
            any       = any || live[ k ] != 0;
        }
        return any;
    }

    // one pattern's sites in one file (line-ascending): their distinct lines count toward its cap
    void count( std::size_t k, std::span<const GrepMatchSite> sites ) noexcept
    {
        if( !on_ || caps_[ k ] == 0 || sites.empty() )
        {
            return;
        }
        std::uint32_t lines = 0, lastLine = UINT32_MAX;
        for( const GrepMatchSite& site : sites )
        {
            lines += site.line != lastLine ? 1 : 0;
            lastLine = site.line;
        }
        lines_[ k ].fetch_add( lines, std::memory_order_relaxed );
    }

    // after the workers joined: a pattern past its cap gives up its hits (whichever files came first) and says only `saturated`
    void settle( std::vector<GrepCollection>& out ) const
    {
        for( std::size_t k = 0; on_ && k < out.size(); ++k )
        {
            if( !isLive( k ) )
            {
                out[ k ]           = GrepCollection{};
                out[ k ].saturated = true;
            }
        }
    }

private:
    static bool uncappedByFault() noexcept
    {
        struct UncappedTag;
        return rw::faultSwitchOnOnce<UncappedTag>( "RIPWIRE_FAULT_SCAN_UNCAPPED" );
    }
    bool isLive( std::size_t k ) const noexcept { return caps_[ k ] == 0 || lines_[ k ].load( std::memory_order_relaxed ) <= caps_[ k ]; }

    std::span<const std::uint32_t>          caps_;
    bool                                    on_;
    std::vector<std::atomic<std::uint32_t>> lines_;
};

// FOR-SCAN-ONCE: the scan of one or more patterns over the indexed files. Every file is READ ONCE and searched for each pattern in
// turn, so K literal patterns cost one read of the corpus instead of K (reports/ml-stage0-1113 § FOR-SCAN-ONCE: the read is about 0.6
// of a scan). result[k] is byte for byte what a scan of pats[k] alone collects: each pattern has its own sites, its own budget and its
// own ranking (rankGrepSites). The file-level facts — a file the read could not open, a worker that died — are facts of the one read,
// so every result carries them, as each pattern's own scan of the same disk state would have. A --regex scan is one pattern.
// `stackBytes` is the size the scan threads ask for; only a gate's fault switch or a caller testing the degrade passes less.
// `wordBounded` (empty = none): wordBounded[k] != 0 makes literal pattern k WORD-BOUNDED — of its sites the scan keeps those no identifier
// byte flanks (darkflags::wholeWordAt), tested on the bytes already read, so a whole-word scan costs no second read of a file.
// EARLY-STOP (`lineCaps`, one per pattern, 0 = none): a caller that only needs to know whether a pattern occurs on MORE than N lines
// (θ11's question words: a word past 150 lines is dropped, forqsites.h rule 3) gives N. The scan counts the distinct lines it found for
// that pattern; past N the pattern stops being scanned, stops keeping a file the sieve would otherwise skip, and comes back
// `saturated` with no hits. When every pattern is capped and past its cap, no further file is read. Sound: a file holding a live
// pattern is never skipped (the sieve's filters have no false negatives), so a pattern saturates exactly when its true line count
// passes its cap, whatever order the workers take the files in; every pattern that does not saturate gets its full collection.
// #1203: the lowered needle of every literal pattern for a folded scan (empty ⇒ byte-exact).
inline std::vector<std::string> foldedLiteralNeedles( std::span<const std::string> pats, bool folded )
{
    if( !folded || pats.empty() )
    {
        return {};
    }
    std::vector<std::string> out( pats.size() );
    for( std::size_t i = 0; i < pats.size(); ++i )
    {
        out[ i ] = strkern::lowerAsciiCopy( pats[ i ] );
    }
    return out;
}

inline std::vector<GrepCollection> grepCollectEach( const IngestResult& ing, std::span<const std::string> pats, bool regex, bool noPrefilter,
                                                    std::size_t stackBytes = kGrepScanStackBytes, std::span<const char> wordBounded = {},
                                                    std::span<const std::uint32_t> lineCaps = {}, bool caseFold = false )
{
    EXPECTS( !regex || pats.size() == 1, "a --regex scan is one pattern" );
    EXPECTS( wordBounded.empty() || ( !regex && wordBounded.size() == pats.size() ), "a word-bounded flag per literal pattern" );
    EXPECTS( lineCaps.empty() || ( !regex && lineCaps.size() == pats.size() ), "a line cap per literal pattern" );
    const std::uint32_t fileCount   = std::uint32_t( ing.files.size() );
    const std::size_t   budgetCount = kGrepCollectionBudget;
    if( fileCount == 0 || pats.empty() )
    {
        return std::vector<GrepCollection>( pats.size() );
    }

    // a pattern that doesn't compile is a user error, not a degrade — the CLI seam refuses it before we are
    // called (regexCompileError above). Kept as a belt-and-braces early REJECT for library/MCP callers that
    // did not ask; each worker compiles its own copy so no std::regex object is shared.
    if( regex && regexCompileError( pats[0], caseFold ) )
    {
        // L5: the SAME verdict the CLI seam uses, incl. the platform-divergent escapes. degraded=true
        // (T1): NOTHING was scanned, so no caller may read this empty set as a complete zero.
        return { GrepCollection{ {}, false, 0, true } };
    }

    // #1203: under folding both prefilters are unsound (a trigram is byte-exact), hence TriQuery::all() and no sieve.
    const TriQuery prefilterQuery = ( regex && !noPrefilter && !caseFold ) ? RegexAnalyzer( pats[0] ).analyze() : TriQuery::all();

    // VERB-FS (src/verbfs.h): on the primary index of a cached run, a file whose stored trigram filter PROVES no pattern occurs in it,
    // and whose stat signature still matches, is not read; every other file is, as before. Null everywhere else.
    const std::unique_ptr<verbfs::GrepSieve> sieve = ( !caseFold && verbfs::seams().grepSieve != nullptr ) ? verbfs::seams().grepSieve( ing, pats, regex, noPrefilter ) : nullptr;

    GrepLineCaps caps( lineCaps );   // EARLY-STOP: off (every pattern live) unless a caller capped one

    // #1203: the lowered needles (empty when the scan is byte-exact).
    const std::vector<std::string> foldedPats = foldedLiteralNeedles( pats, caseFold && !regex );

    // ── pass 1: parallel scan, one worker per hardware thread, one file at a time, every pattern per file ────
    // [f]: file f's sites for every pattern, each tagged with its pattern, in pattern order (written by exactly one worker). One slot per
    // FILE, not per (pattern, file): a frameless --from-trace paste searches up to ~960 patterns, and a patterns x files table of empty
    // vectors was 1.1 GiB on llvm-project before any site was found (M2 kit 1209 item 35). Pass 2 builds one pattern's table at a time.
    std::vector<std::vector<PatternSite>>   perFileSites( fileCount );
    std::vector<char>                       perFileAbandoned( regex ? fileCount : 0, 0 );   // slot f: the engine abandoned a match in f
    std::vector<std::uint32_t>              perFileSkipped( regex ? fileCount : 0, 0 );     // slot f: lines too long for the engine in f
    std::atomic<std::size_t>                engineLineBytesMax { 0 };    // every worker stores the SAME value: one settled stack, one pattern
    std::atomic<std::uint32_t>              nextFileId { 0 };
    std::atomic<std::uint32_t>              unreadableCount { 0 };       // T1: files the scan could not read
    std::atomic<bool>                       workerDegraded { false };    // T1: a worker died mid-scan
    ScanWorkerDegrade                       workerDegradeSink{ workerDegraded };   // the DISCLOSE sink a worker writes it through
    const auto                              fileWorker = [ & ]( std::size_t stackBytes )
    {
        const RegexCompile reLocal = regex ? compileGuardedRegex( pats[0], grepRegexSyntaxFor( caseFold ) ) : RegexCompile{};
        const RegexLinePolicy linePolicy{ regex ? reLocal.regex.maxEngineSubjectBytes( stackBytes ) : SIZE_MAX, !noPrefilter };
        engineLineBytesMax.store( regex ? linePolicy.engineLineBytesMax : 0, std::memory_order_relaxed );
        if( reLocal.refusal )
        {
            workerDegraded.store( true, std::memory_order_relaxed );
            return;
        }
        std::vector<GrepMatchSite> scratch;   // this worker's per-(pattern, file) buffer, reused
        std::vector<char>          live( caps.on() ? pats.size() : 0, 1 );   // EARLY-STOP: the patterns still scanned (empty: all)
        try
        {
            for( std::uint32_t f = nextFileId.fetch_add( 1 ); f < fileCount; f = nextFileId.fetch_add( 1 ) )
            {
                if( !caps.refresh( live ) )
                {
                    break;   // every pattern is past its cap: no file left can change an answer
                }
                // unreadable file ⇒ degrade to empty bytes and keep going (what the index build did too:
                // it left an empty `contents` entry rather than dropping the file from the corpus) — but
                // COUNT it (T1): a scan that skipped a file's bytes may not claim completeness.
                if( sieve != nullptr && sieve->skip( f, live ) )
                {
                    continue;   // no live pattern can occur in it: the full scan would collect no site here that is kept
                }
                std::optional<std::string> fileBytes = docparse::detail::readWholeFile( diskPath( ing, f ) );
                if( !fileBytes )
                {
                    unreadableCount.fetch_add( 1, std::memory_order_relaxed );
                }
                if( sieve != nullptr )
                {
                    sieve->noteRead( f, fileBytes );
                }
                const std::string text = std::move( fileBytes ).value_or( std::string() );
                if( regex && !noPrefilter && !triQueryMatchesText( prefilterQuery, text ) )
                {
                    continue;
                }
                for( std::size_t k = 0; k < pats.size(); ++k )
                {
                    if( !live.empty() && live[ k ] == 0 )
                    {
                        continue;   // past its cap: its answer is settled, its sites here would be dropped
                    }
                    scratch.clear();   // one pattern's sites in this file, as its own [k][f] slot would hold them
                    const auto [ isAbandoned, linesSkipped ] = grepScanText( text, pats[k], regex ? &reLocal.regex : nullptr, budgetCount, scratch, linePolicy,
                                                                             !wordBounded.empty() && wordBounded[k] != 0,
                                                                             caseFold && !regex ? std::string_view( foldedPats[ k ] ) : std::string_view() );
                    for( const GrepMatchSite& site : scratch )
                    {
                        perFileSites[f].push_back( { std::uint32_t( k ), site } );
                    }
                    caps.count( k, scratch );
                    if( isAbandoned )
                    {
                        perFileAbandoned[f] = 1;
                    }
                    if( linesSkipped != 0 )
                    {
                        perFileSkipped[f] = linesSkipped;
                    }
                }
            }
        }
        catch( ... )   // a throw escaping a worker thread is std::terminate — degrade to partial hits instead
        {
            // T1: the hit set is partial now — the CLI prints scan_degraded="1" and counts_floor="1" from it
            DISCLOSE( workerDegradeSink, ScanWorkerDegrade::DisclosureWhy::WorkerThrew, "grep: scan worker degraded (exception swallowed) — partial hit set" );
        }
    };
    // symmetric bare scope: the workers live exactly as long as the scan. A regex scan runs on the scan threads
    // even when one worker is enough — the line bound is a promise about the stack the match runs on.
    std::size_t scanStackBytes = 0;
    {
        const unsigned    hwThreadCount = std::thread::hardware_concurrency();
        const std::size_t workerCount   = std::min<std::size_t>( { hwThreadCount ? hwThreadCount : 1u, fileCount, 16 } );
        if( workerCount <= 1 && !regex )
        {
            fileWorker( kCallerStackBytesFloor );
        }
        else
        {
            scanStackBytes = runOnStackThreads( workerCount, stackBytes, fileWorker, &isScanStackRefusedByFault );
        }
    }

    if( sieve != nullptr )
    {
        sieve->finish();
    }

    // ── pass 2, per pattern ───────────────────────────────────────────────────────────────────────────
    const GrepPassOneFacts facts{ unreadableCount.load( std::memory_order_relaxed ), workerDegraded.load( std::memory_order_relaxed ),
                                  engineLineBytesMax.load( std::memory_order_relaxed ), regex ? scanStackBytes : 0 };
    std::vector<GrepCollection> out = rankEachPattern( ing, pats.size(), perFileSites, perFileAbandoned, perFileSkipped, facts );
    caps.settle( out );
    return out;
}

// FOR-SCAN-ONCE: the literal patterns one block of an answer may scan, read in ONE pass over the corpus. 50 % of --for calls made two
// or more literal scans, each a full read of every indexed file (envoy's message task: 8 reads of 11,036 files). A block that knows its
// candidates up front opens a batch with them; while it is open, every literal grepCollect() on the same index is served from it: the
// first scan reads the corpus once for the asked pattern AND every expected one still pending, and a later ask for an expected pattern
// takes its collection with no read. An ask nobody expected reads the corpus too, and carries whatever is still pending along.
// Each collection is the one its own scan would give (grepCollectEach), so an answer is byte-identical with or without the batch: an
// expectation that never gets asked costs its in-memory search, never a byte of output. The batch holds collections (12 B a hit), never
// file bytes (the per-call file memo would hold the corpus: the memory column). The open batch is the thread's innermost one (thread_local).
class GrepScanBatch
{
public:
    GrepScanBatch( const IngestResult& ing, std::vector<std::string> expected ) : ing_( ing ), outer_( tlOpen )
    {
        expect( std::move( expected ) );
        tlOpen = this;
    }
    ~GrepScanBatch()
    {
        ASSUME( tlOpen == this, "batches close in the order they opened (scoped objects)" );
        tlOpen = outer_;
    }
    GrepScanBatch( const GrepScanBatch& )            = delete;
    GrepScanBatch& operator=( const GrepScanBatch& ) = delete;

    // word-bounded scans (grepCollectEach `wordBounded`) expected too: FOR θ11's question tokens share the batch's one read. `lineCap`
    // (grepCollectEach EARLY-STOP, 0 = none): the asker needs only "more than lineCap lines", and must ask with the same cap.
    void expectWords( std::vector<std::string> expected, std::uint32_t lineCap = 0 ) { expectKeys( std::move( expected ), true, lineCap ); }

    // the RIPWIRE_STATS counts: literal scans asked, corpus reads made, expectations read but never asked (their search was the cost)
    std::size_t asks() const noexcept { return asks_; }
    std::size_t reads() const noexcept { return reads_; }
    std::size_t unasked() const noexcept { return unasked_; }
    std::size_t saturated() const noexcept { return saturated_; }   // collections read here that stopped past their line cap (EARLY-STOP)

    // the batch open on this thread for `ing`, or null. FAULT INJECTION (non-NDEBUG): RIPWIRE_FAULT_SCAN_UNBATCHED=1 serves no scan from a
    // batch, so every ask reads the corpus alone, as before the batch — the twin test/scanoncecheck.sh compares the answer against
    static GrepScanBatch* openFor( const IngestResult& ing ) noexcept
    {
        struct UnbatchedTag;
        if( rw::faultSwitchOnOnce<UnbatchedTag>( "RIPWIRE_FAULT_SCAN_UNBATCHED" ) )
        {
            return nullptr;
        }
        return tlOpen != nullptr && &tlOpen->ing_ == &ing ? tlOpen : nullptr;
    }

    // the literal scan of `pat` (`word`: word-bounded): a held collection (no read), or one read for it and every pending expectation
    GrepCollection collect( const std::string& pat, std::size_t stackBytes, bool word = false, std::uint32_t lineCap = 0 )
    {
        ++asks_;
        const ScanKey key{ pat, word, lineCap };
        const auto held = std::find_if( held_.begin(), held_.end(), [ & ]( const HeldScan& e ) { return e.key == key; } );
        if( held != held_.end() )
        {
            unasked_ -= held->asked ? 0 : 1;
            held->asked = true;
            return keepOrHandOver( held );
        }
        std::vector<std::string>   todo{ pat };
        std::vector<char>          todoWord{ char( word ) };
        std::vector<std::uint32_t> todoCap{ lineCap };
        for( ScanKey& p : pending_ )
        {
            if( !( p == key ) )
            {
                todo.push_back( std::move( p.pattern ) );
                todoWord.push_back( char( p.word ) );
                todoCap.push_back( p.lineCap );
            }
        }
        pending_.clear();
        if( std::find( known_.begin(), known_.end(), key ) == known_.end() )
        {
            known_.push_back( key );
        }
        const bool anyWord = std::find( todoWord.begin(), todoWord.end(), char( 1 ) ) != todoWord.end();   // none: the scan it always was
        const bool anyCap  = std::ranges::any_of( todoCap, []( std::uint32_t c ) { return c != 0; } );
        std::vector<GrepCollection> got = grepCollectEach( ing_, todo, /*regex=*/false, /*noPrefilter=*/false, stackBytes,
                                                           anyWord ? std::span<const char>( todoWord ) : std::span<const char>(),
                                                           anyCap ? std::span<const std::uint32_t>( todoCap ) : std::span<const std::uint32_t>() );
        ++reads_;
        unasked_ += todo.size() - 1;
        saturated_ += std::size_t( std::ranges::count_if( got, []( const GrepCollection& c ) { return c.saturated; } ) );
        for( std::size_t k = 1; k < todo.size(); ++k )
        {
            held_.push_back( HeldScan{ ScanKey{ std::move( todo[k] ), todoWord[k] != 0, todoCap[k] }, std::move( got[k] ), false } );
        }
        held_.push_back( HeldScan{ key, std::move( got[0] ), true } );
        return keepOrHandOver( held_.end() - 1 );
    }

private:
    // A collection read here. One the block asked for may be asked again (a candidate and then a table anchor of the same text), so a
    // small one stays held: a copy goes out. A large one is handed over (moved): holding it would cost the memory column more than a
    // second read of the corpus costs time.
    struct ScanKey
    {
        std::string   pattern;
        bool          word    = false;   // word-bounded (grepCollectEach `wordBounded`)
        std::uint32_t lineCap = 0;       // EARLY-STOP: a capped collection answers only an asker with the same cap
        bool operator==( const ScanKey& ) const = default;
    };
    struct HeldScan
    {
        ScanKey        key;
        GrepCollection collection;
        bool           asked = false;
    };
    static constexpr std::size_t kHeldAskedHitsMax = 65536;   // 768 KiB of rows

    GrepCollection keepOrHandOver( std::vector<HeldScan>::iterator held )
    {
        if( held->collection.raw.size() <= kHeldAskedHitsMax )
        {
            return held->collection;
        }
        GrepCollection got = std::move( held->collection );
        held_.erase( held );
        return got;
    }

    // an expectation already scanned, held or pending is not added twice (an empty one is never scanned: no caller asks for it)
    void expect( std::vector<std::string> expected ) { expectKeys( std::move( expected ), false, 0 ); }
    void expectKeys( std::vector<std::string> expected, bool word, std::uint32_t lineCap )
    {
        for( std::string& p : expected )
        {
            ScanKey key{ std::move( p ), word, lineCap };
            if( !key.pattern.empty() && std::find( known_.begin(), known_.end(), key ) == known_.end() )
            {
                known_.push_back( key );
                pending_.push_back( std::move( key ) );
            }
        }
    }

    inline static thread_local GrepScanBatch* tlOpen = nullptr;
    const IngestResult&                                 ing_;
    GrepScanBatch*                                      outer_;
    std::vector<ScanKey>                                known_;     // every pattern expected or asked so far
    std::vector<ScanKey>                                pending_;   // expected, not read yet
    std::vector<HeldScan>                               held_;      // read: expected and not asked yet, or asked and small
    std::size_t                                         asks_ = 0, reads_ = 0, unasked_ = 0, saturated_ = 0;
};

// The literal or --regex scan of `pat` over every indexed file, in TIER-then-path order (grepCollectEach, one pattern). A literal scan
// inside an open GrepScanBatch on the same index is served by it (FOR-SCAN-ONCE): the same collection, read with the batch's other patterns.
// `caseFold` (#1203): compare ASCII letters folded. A folded scan never joins an open GrepScanBatch.
inline GrepCollection grepCollect( const IngestResult& ing, const std::string& pat, bool regex = false, bool noPrefilter = false,
                                   std::size_t stackBytes = kGrepScanStackBytes, bool caseFold = false )
{
    if( GrepScanBatch* const batch = ( regex || caseFold ) ? nullptr : GrepScanBatch::openFor( ing ) )
    {
        return batch->collect( pat, stackBytes );
    }
    return std::move( grepCollectEach( ing, std::span<const std::string>( &pat, 1 ), regex, noPrefilter, stackBytes, {}, {}, caseFold )[0] );
}

// ─── §R-J (Wave-2 harvest item R-J) — query-file / unsupported-ext TEXT visibility ─────────────────────
//
// The 2026-08-15 harvest's root cause for an H-severity extraction bug was queries/cpp/tags.scm line 14 —
// and ripwire itself could not locate it: grepCollect() above iterates ONLY `ing.files` (the crawl's
// indexed population), so a file whose extension carries no grammar (`why="unsupported-ext"` on the
// `--skipped` report) is invisible to every `--grep` call, no matter how literal or specific the pattern.
//
// This is a SEPARATE hit type over a SEPARATE population, not a widened GrepRawHit::fileId domain. The
// alternative — giving these files real fileIds inside `ing.files` — was rejected (see the lane report):
// eight call sites across search.h/main.cpp/mcpverbs.h treat `fileId` as an index into `ing.files` with an
// implicit `< ing.files.size()` bound (grepEnrich's symbol filter, grepApplyBooleanTerms, the `--verify`
// `contains()` check, both emitters' path lookups), and none of them has any USE for a query file — it has
// no symbols, so `grepEnrich`'s enclosing-symbol lookup would only ever return nullptr for it anyway. Kept
// separate, this list requires zero changes to any of those eight sites.
//
// One consequence taken deliberately: a GrepAuxHit carries NO enclosing-symbol field at all — not an empty
// one. `in=` on an indexed hit can be legitimately absent (top-level code with no enclosing def); adding an
// always-empty field here would let a reader mistake "this file has no symbol table" for "this hit sits at
// file scope", which the grep legend already promises are NOT the same claim. No field means no such misread
// is possible.

// One match inside a file the crawl never indexed — no fileId (none was ever assigned), and by construction
// no enclosing-symbol field (see above). `path` is copied verbatim from CrawlSkips::unsupported, which is
// already the on-disk-readable, root-relative spelling `recordCrawlDrop` captured at crawl time.
struct GrepAuxHit
{
    std::string   path;
    std::uint32_t line;
    std::string   text;   // matched line, same kGrepMatchedLineMaxBytes cap as an indexed hit
    std::uint32_t lineBytes = 0;   // ... and the same disclosure: the WHOLE line's size when that cap cut it, else 0
    std::uint32_t occ       = 1;   // honest-lex: occurrences of the pattern on this line (one row per line, as indexed hits)
};

// What grepCollectAux scanned, and exactly why any candidate was excluded — every one of these is a COUNT
// disclosed on the emitted root element, never a silent drop. `candidatesCapped` is a distinct claim from
// any per-file skip: it says the CANDIDATE SET itself (CrawlSkips::unsupported, capped at
// kMaxSkipRowsPerClass by the crawl, independent of grep) is a floor, so a repo with >500 unsupported-ext
// text files will not see all of them considered here — the same honesty the `--skipped` report already
// gives that list, inherited rather than re-decided.
struct GrepAuxCollection
{
    std::vector<GrepAuxHit> hits;                    // path-then-line order (CrawlSkips::unsupported is already path-sorted)
    std::uint32_t           filesScanned         = 0;   // opened, read, pattern-tested
    std::uint32_t           filesSkippedBinary   = 0;   // opened, NUL-sniffed, excluded from scanning
    std::uint32_t           filesSkippedOversize = 0;   // retired (LARGE-PARTIAL-1): a file over maxAuxFileBytes is now read in pieces; stays 0
    std::uint32_t           oversizeScanned      = 0;   // files the crawl dropped over its size ceiling (corpus_oversize=), read here in pieces
    std::uint32_t           oversizeUnread       = 0;   // …of those, files that could not be read whole (unreadable, or cut short)
    std::uint32_t           filesUnreadable      = 0;   // open/read failed after the crawl saw it (deleted/permission mid-run)
    bool                    candidatesCapped     = false;
    bool                    degraded             = false;   // regex failed to COMPILE — nothing was scanned, mirrors GrepCollection's construction-failure case
    std::uint32_t           regexAbandonedFiles  = 0;       // the engine abandoned a match in this many unindexed files — every stopped file (see GrepCollection)
    std::string             firstRegexAbandonedPath;        // the first of them, in the candidate list's own path order (what the refusal names)
    std::uint64_t           regexLinesSkipped    = 0;       // lines too long for the engine in unindexed files (see GrepCollection)
    std::size_t             regexLineBytesMax    = 0;       // the engine line bound of this scan's one thread (see GrepCollection)
    std::size_t             regexStackBytes      = 0;       // that thread's stack (see GrepCollection); 0 for a literal scan

    // The DISCLOSE sink for the unindexed scan's own degrade: the scan threw part-way, so `degraded` (which the CLI
    // prints as scan_degraded="1" with counts_floor="1") is set and the hits so far are kept.
    std::size_t             hitBudgetLeft        = kGrepCollectionBudget;   // match sites the scan may still keep, across every file and piece

    enum class DisclosureWhy : std::uint8_t
    {
        ScanThrew,
        HitBudget,   // the shared collection budget ran out: the files and pieces after it were not scanned, counts are floors
    };
    void disclose( DisclosureWhy ) noexcept   // every reason records the same fact
    {
        degraded = true;
    }

    // Charge one scan's kept sites to the shared budget. `capped`: the scan stopped at the budget it was handed, so the rest
    // of the stream (and every file after it) goes unread — disclosed, as the indexed scan's hits_capped is (CodeRabbit #665:
    // the budget was per piece, so one 100 MiB file of `x` lines kept 52 M rows).
    void chargeHits( std::size_t kept, bool capped ) noexcept
    {
        hitBudgetLeft -= std::min( hitBudgetLeft, kept );
        if( capped )
        {
            hitBudgetLeft = 0;
            DISCLOSE( *this, DisclosureWhy::HitBudget, "grep: the unindexed scan reached its collection budget — the rest is unscanned, counts are floors" );
        }
    }
    bool hitBudgetSpent() const noexcept { return hitBudgetLeft == 0; }

    // AG-EDGES-984: every candidate this scan owed was read whole — none past the crawl's row cap, none unreadable, no oversize
    // file left part-read, no budget stop. A short off-index scan may have missed the only hit, so no answer that ran it may say
    // set=exact / complete= / stop= (an unreadable notes.txt, or the 501st unsupported file, holding the literal served stop=).
    // every file this scan listed was read whole, though the unsupported-ext population past kMaxSkipRowsPerClass may never
    // have been listed (a repo with more than 500 data/asset files: transmission, zulip) — GREP-NEARMISS's zero-hit test
    bool readEveryListed() const noexcept { return !degraded && filesUnreadable == 0 && oversizeUnread == 0; }
    bool readWhole() const noexcept { return readEveryListed() && !candidatesCapped; }

    // One stopped --regex candidate: the stopped count, plus the first stopped file's path (what the refusal names).
    // The whole per-file decision lives here, so the scan loop that calls it keeps no branch of its own.
    void noteRegexScanOutcome( bool isAbandoned, const std::string& path )
    {
        if( !isAbandoned )
        {
            return;
        }
        if( regexAbandonedFiles == 0 )
        {
            firstRegexAbandonedPath = path;
        }
        ++regexAbandonedFiles;
    }
};

// One unindexed file's matched sites -> GrepAuxHit rows: one row per LINE (a second site on the same line only bumps that
// row's occ=, honest-lex — the indexed list's rule, grepFoldLines), each carrying its matched line's text. `lineStarts` is
// the caller's scratch, refilled here for `text`. Split out of scanUnsupportedFiles (train 34) so the scan loop keeps only
// the per-file skip / scan decisions.
// `lineBase`: the lines before `text` in its file (a piece of a file read in pieces; 0 for a whole file).
inline void appendAuxFileHits( const std::string& text, const std::string& path, const std::vector<GrepMatchSite>& sites,
                               std::vector<std::size_t>& lineStarts, GrepAuxCollection& out, std::uint32_t lineBase = 0 )
{
    lineStarts.clear();
    lineStarts.push_back( 0 );
    for( std::size_t i = 0; i < text.size(); ++i )
    {
        if( text[i] == '\n' ) { lineStarts.push_back( i + 1 ); }
    }
    for( const GrepMatchSite& s : sites )
    {
        if( !out.hits.empty() && out.hits.back().line == s.line + lineBase && out.hits.back().path == path )
        {
            ++out.hits.back().occ;   // honest-lex: one row per line, the indexed list's rule (grepFoldLines)
            continue;
        }
        std::uint32_t auxLineBytes = 0;
        std::string   auxText        = grepMatchedLine( text, lineStarts, s.line, &auxLineBytes );
        out.hits.push_back( GrepAuxHit{ path, s.line + lineBase, std::move( auxText ), auxLineBytes } );
    }
}

// LARGE-PARTIAL-1: one file over the whole-read ceiling, grepped in line-aligned pieces (readInPieces) in bounded memory.
// A match lying wholly inside a piece's carried prefix (a cut inside one long line re-serves its tail) was found in the
// previous piece and is skipped. False when the file could not be read whole (what was found stands).
// The file is opened no-follow and regular-only, its size read from the descriptor rather than the crawl's record, and a file
// that grew while it was read is not read whole (CodeRabbit #665). The sites kept are charged to the shared budget; a piece
// that reaches it stops the read, and the file counts as not read whole.
inline bool scanAuxFileInPieces( const std::string& path, const std::string& pat, const GuardedRegex* re, RegexLinePolicy linePolicy, GrepAuxCollection& out,
                                 std::string_view patFolded = {} )
{
    const std::optional<pathguard::RegularFileStream> file = pathguard::openRegularFileNoFollow( path );
    if( !file )
    {
        ++out.filesUnreadable;
        return false;
    }
    std::string                window;
    std::string                text;
    std::vector<GrepMatchSite> sites;
    std::vector<std::size_t>   lineStarts;
    const PieceRead            read = readInPieces( std::size_t( file->size ), [ & ]( char* dst, std::size_t n ) { return out.hitBudgetSpent() ? 0 : file->read( dst, n ); }, window,
                                                    [ & ]( const BlobPiece& piece )
    {
        text.assign( piece.bytes );
        sites.clear();
        const std::size_t budget = out.hitBudgetLeft;
        const auto [ isAbandoned, linesSkipped ] = grepScanText( text, pat, re, budget, sites, linePolicy, false, patFolded );
        out.noteRegexScanOutcome( isAbandoned, path );
        out.regexLinesSkipped += linesSkipped;
        const bool        capped     = sites.size() >= budget;
        const std::size_t matchBytes = re == nullptr ? pat.size() : 1;
        std::erase_if( sites, [ & ]( const GrepMatchSite& site ) { return std::size_t( site.byteOffset ) + matchBytes <= piece.carried; } );
        out.chargeHits( sites.size(), capped );
        if( !sites.empty() )
        {
            appendAuxFileHits( text, path, sites, lineStarts, out, piece.firstLine - 1 );
        }
    } );
    if( read == PieceRead::Binary )
    {
        ++out.filesSkippedBinary;
        return true;
    }
    if( read == PieceRead::Short || ( read == PieceRead::Text && file->grewPastSize() ) )
    {
        ++out.filesUnreadable;
        return false;
    }
    ++out.filesScanned;
    return true;
}

// The per-file loop grepCollectAux runs, on whichever thread it chose (below). `re` is null for a literal scan.
inline void scanUnsupportedFiles( const CrawlSkips& skips, const std::string& pat, const GuardedRegex* re, std::size_t maxAuxFileBytes,
                                  RegexLinePolicy linePolicy, GrepAuxCollection& out, std::string_view patFolded = {} )
{
    std::vector<GrepMatchSite> sites;
    std::vector<std::size_t>  lineStarts;
    for( const SkippedFile& row : skips.unsupported )
    {
        if( out.hitBudgetSpent() )
        {
            return;   // the shared budget ran out (disclosed where it did): the rest stay unscanned
        }
        if( row.sizeBytes > maxAuxFileBytes )
        {
            (void)scanAuxFileInPieces( row.path, pat, re, linePolicy, out, patFolded );   // LARGE-PARTIAL-1: read, never skipped
            continue;
        }
        const std::optional<std::string> fileBytes = docparse::detail::readWholeFile( row.path );
        if( !fileBytes )
        {
            ++out.filesUnreadable;
            continue;
        }
        const std::string& text = *fileBytes;
        if( looksBinary( text ) )
        {
            ++out.filesSkippedBinary;
            continue;
        }
        ++out.filesScanned;

        sites.clear();
        const std::size_t budget = out.hitBudgetLeft;
        const auto [ isAbandoned, linesSkipped ] = grepScanText( text, pat, re, budget, sites, linePolicy, false, patFolded );
        out.noteRegexScanOutcome( isAbandoned, row.path );
        out.regexLinesSkipped += linesSkipped;
        out.chargeHits( sites.size(), sites.size() >= budget );
        if( sites.empty() )
        {
            continue;
        }

        appendAuxFileHits( text, row.path, sites, lineStarts, out );
    }
}

// Scans the crawl's own "unsupported-ext, text-looking" population — CrawlSkips::unsupported, already
// computed once at ingest time by recordPreSizeDrop/recordCrawlDrop, no second crawl — for `pat`,
// additively to grepCollect()'s indexed-file scan. `maxAuxFileBytes` reuses the SAME per-file ceiling the
// crawl applies to indexed files (cfg.maxFileBytes / kDefaultMaxFileBytes): a query file this large would
// already have been an --max-file-size casualty had it carried a supported extension, so scanning past that
// ceiling here would silently reintroduce the hazard the crawl exists to cap. Sequential by design — the
// candidate population is capped at kMaxSkipRowsPerClass (500), far below where grepCollect's worker-pool
// fan-out would pay for itself.
// `stackBytes`: what the scan thread asks for — collectGrepScanPhases passes the size grepCollect's threads settled on, so
// the unindexed scan never runs on MORE stack than the indexed one did.
// `oversize` (LARGE-PARTIAL-1): the files the crawl dropped over its size ceiling (IngestResult::skippedOversize, the root's
// corpus_oversize=). grep is a text search, so the parse ceiling does not apply to it: each is read in pieces after the
// unsupported-ext population, its hits joining the same unindexed list, never skipped.
inline void scanOversizeFiles( std::span<const SkippedOversize> oversize, const std::string& pat, const GuardedRegex* re, RegexLinePolicy linePolicy,
                               GrepAuxCollection& out, std::string_view patFolded = {} )
{
    for( const SkippedOversize& row : oversize )
    {
        if( out.hitBudgetSpent() )
        {
            out.oversizeUnread += 1;   // the shared budget ran out (disclosed where it did): not read
            continue;
        }
        if( scanAuxFileInPieces( row.path, pat, re, linePolicy, out, patFolded ) )
        {
            ++out.oversizeScanned;
        }
        else
        {
            ++out.oversizeUnread;
        }
    }
}

// Both unindexed populations, in order: the unsupported-ext files, then the files the crawl dropped over its size ceiling.
inline void scanUnindexedFiles( const CrawlSkips& skips, std::span<const SkippedOversize> oversize, const std::string& pat, const GuardedRegex* re,
                                std::size_t maxAuxFileBytes, RegexLinePolicy linePolicy, GrepAuxCollection& out, std::string_view patFolded = {} )
{
    scanUnsupportedFiles( skips, pat, re, maxAuxFileBytes, linePolicy, out, patFolded );
    scanOversizeFiles( oversize, pat, re, linePolicy, out, patFolded );
}

inline GrepAuxCollection grepCollectAux( const CrawlSkips& skips, const std::string& pat, bool regex, std::size_t maxAuxFileBytes,
                                         std::size_t stackBytes = kGrepScanStackBytes, std::span<const SkippedOversize> oversize = {},
                                         bool caseFold = false )
{
    GrepAuxCollection out;
    // #1203: the lowered needle of a folded literal scan (empty ⇒ byte-exact, as before).
    const std::string patFolded = ( caseFold && !regex ) ? strkern::lowerAsciiCopy( pat ) : std::string();
    out.candidatesCapped = skips.unsupported.size() < skips.unsupportedFiles;

    const RegexCompile re = regex ? compileGuardedRegex( pat, grepRegexSyntaxFor( caseFold ) ) : RegexCompile{};
    if( re.refusal )
    {
        out.degraded = true;   // T1: nothing scanned — a caller may not read this empty set as a complete zero
        return out;
    }

    // A regex scan runs on one scan thread for the same reason grepCollect's workers do: the line bound is a promise
    // about the stack the match runs on. The body is the whole scan; a throw out of a thread is std::terminate, so
    // it degrades the collection the way a grepCollect worker does.
    const auto scanAll = [ & ]( std::size_t settledBytes )
    {
        try
        {
            out.regexLineBytesMax = regex ? re.regex.maxEngineSubjectBytes( settledBytes ) : 0;
            scanUnindexedFiles( skips, oversize, pat, regex ? &re.regex : nullptr, maxAuxFileBytes, RegexLinePolicy{ regex ? out.regexLineBytesMax : SIZE_MAX, true }, out,
                                patFolded );
        }
        catch( ... )
        {
            DISCLOSE( out, GrepAuxCollection::DisclosureWhy::ScanThrew, "grep: the unindexed scan degraded (exception swallowed) — partial hit set" );
        }
    };
    if( regex )
    {
        out.regexStackBytes = runOnStackThreads( 1, stackBytes, scanAll, &isScanStackRefusedByFault );
    }
    else
    {
        scanUnindexedFiles( skips, oversize, pat, nullptr, maxAuxFileBytes, RegexLinePolicy{}, out, patFolded );
    }
    return out;
}

// Turn a WINDOW of already-collected, already-ordered raw hits into printable rows: enclosing-symbol chain,
// the matched line, and the optional ripgrep-style context lines. `window` is a view into a
// grepCollect() result the caller still owns (views at seams); it must be a contiguous slice of that
// ordered list, which is what keeps one file's hits adjacent and the per-file text read amortized.
inline std::vector<GrepHit> grepEnrich( const IngestResult& ing, std::span<const GrepRawHit> window, int ctxBefore = 0, int ctxAfter = 0 )
{
    const std::uint32_t fileCount = std::uint32_t( ing.files.size() );
    if( fileCount == 0 || window.empty() )
    {
        return {};
    }
    const std::span<const GrepRawHit> raw = window;

    // ── pass 3: enclosing-symbol index, built ONLY for the windowed files that actually have hits ──────
    std::vector<char> fileHasHits( fileCount, 0 );
    for( const GrepRawHit& h : raw )
    {
        fileHasHits[h.fileId] = 1;
    }
    // model.h::symbolsByFile — same filter, same comparator. It sorts every bucket rather than only the
    // hit files' buckets; the others are empty, so that is a no-op with the same result.
    const SymbolsByFile fileSyms = symbolsByFile(                             // per file, sorted by sigStartByte
        ing,
        [ & ]( const Symbol& s ) { return s.fileId < fileCount && fileHasHits[s.fileId]; },
        [ & ]( NodeId a, NodeId b ) { return ing.symbols[a].sigStartByte < ing.symbols[b].sigStartByte; } );
    const auto enclosing = [ & ]( std::uint32_t f, std::uint32_t off ) -> const Symbol*
    {
        const Symbol* best = nullptr;
        for( NodeId id : fileSyms[f] )
        {
            const Symbol& s = ing.symbols[id];
            if( s.sigStartByte > off )
            {
                break;
            }
            if( off < s.endByte && ( !best || s.sigStartByte > best->sigStartByte ) )
            {
                best = &s;
            }
        }
        return best;
    };

    // grep-ast breadcrumb (Wave 4 #4): report the FULL enclosing-scope chain, not just the innermost
    // symbol's bare name — `ns::Class::method` reads like a stack frame instead of a lone leaf. The data
    // already exists on the ingested Symbol (Symbol::scope, model.h): the enclosing class/namespace name,
    // captured at ingest for canonical scope::name resolution (see resolve.h's canonicalId — same
    // scope+"::"+name join, minus the file-path prefix that canonicalId adds for cross-file identity;
    // a grep breadcrumb only needs to disambiguate WITHIN the hit's own file/enclosing symbol). No AST
    // walk here — enclosing() already found the innermost def; scope is just richer when it's a method.
    // ── pass 4: enrich the survivors (matched line, context lines, breadcrumb) ─────────────────────────
    // Text comes from a RE-READ of the hit's file rather than from a retained whole-corpus buffer: `raw` is
    // the caller's WINDOW (one page), so this touches at most that many distinct files (a handful in
    // practice) instead of the 863 MB the old GrepIndex::contents pinned for the entire corpus. The window
    // is a contiguous slice of the tier-then-path order, so a file's hits are contiguous — one read + one
    // lineStarts build per file, cached hit-to-hit exactly as before.
    std::uint32_t            loadedFileId = UINT32_MAX;
    std::string              fileText;
    std::vector<std::size_t> lineStarts;
    const auto ensureFileLoaded = [ & ]( std::uint32_t f )
    {
        if( f == loadedFileId )
        {
            return;
        }
        loadedFileId = f;
        fileText     = docparse::detail::readWholeFile( diskPath( ing, f ) ).value_or( std::string() ); // degrade: no text, never a crash
        lineStarts.clear();
        lineStarts.push_back( 0 );
        for( std::size_t i = 0; i < fileText.size(); ++i )
        {
            if( fileText[i] == '\n' )
            {
                lineStarts.push_back( i + 1 );
            }
        }
    };

    std::vector<GrepHit> hits;
    hits.reserve( raw.size() );
    for( const GrepRawHit& r : raw )
    {
        const Symbol* e = enclosing( r.fileId, r.byteOffset );
        std::string   chain;
        if( e )
        {
            chain = e->scope.empty() ? e->name : ( e->scope + "::" + e->name );
        }
        GrepHit h{ r.fileId, r.line, std::move( chain ), {}, {}, {}, e ? e->id : kNoNode, 0 };
        ensureFileLoaded( r.fileId );
        h.text = grepMatchedLine( fileText, lineStarts, r.line, &h.lineBytes );
        if( ctxBefore > 0 )
        {
            h.before = grepContextSlice( fileText, lineStarts, r.line, ctxBefore, /*before=*/true );
        }
        if( ctxAfter > 0 )
        {
            h.after = grepContextSlice( fileText, lineStarts, r.line, ctxAfter, /*before=*/false );
        }
        hits.push_back( std::move( h ) );
    }
    return hits;
}

// collect + enrich in one call, for the callers that only ever want the FIRST `cap` rows of the ordered
// list and need no total (the MCP `grep` verb). `cap` is a ROW cap and nothing else — it cannot reach the
// collection budget, which is exactly the §A1 invariant. The CLI verb calls the two halves separately
// because it must disclose a total and a window that the row cap does not describe.
inline std::vector<GrepHit> grepHits( const IngestResult& ing, const std::string& pat, int cap, bool regex = false, bool noPrefilter = false, int ctxBefore = 0, int ctxAfter = 0 )
{
    const GrepCollection collected = grepCollect( ing, pat, regex, noPrefilter );
    const std::size_t    rowCount  = std::min<std::size_t>( collected.raw.size(), cap > 0 ? std::size_t( cap ) : 100 );
    return grepEnrich( ing, std::span<const GrepRawHit>( collected.raw ).first( rowCount ), ctxBefore, ctxAfter );
}

// ─── G1 (2026-08-15 harvest — report-memgraph §F6 / report-octocode §F1 / report-graphrag Finding 2) ──
//
// Two of the three measured `--grep` emission facts (report-ugrep's headline): every hit re-printing its
// full path (42.5% of payload on a repeated-path corpus), and byte-identical match lines never folded
// (18.7%-38% depending on corpus). Both are pure SERIALIZATION facts derivable from an already-enriched,
// already-windowed hit list — no new analysis, and (the grepseamcheck rule) shared here so the CLI <f>
// emitter and the MCP `grep` verb's file grouping cannot diverge.
//
// A site folded into an existing row by identical text — same file, byte-identical GrepHit::text — but a
// DIFFERENT (line, enclosing symbol). Text lives on the PRIMARY hit only; a site never repeats it.
struct GrepHitSite
{
    std::uint32_t line;
    std::string   enclosing;
    NodeId        enclosingId = kNoNode;
};

// One printed row: the primary occurrence (its `text`/`before`/`after` are what prints) plus zero or more
// additional SITES sharing byte-identical text within the same file. `more` is empty on the common case
// (no fold), so a row with one occurrence costs nothing extra to represent.
struct GrepCollapsedHit
{
    GrepHit                   hit;
    std::vector<GrepHitSite>  more;
};

struct GrepFileGroup
{
    std::uint32_t                  fileId;
    std::vector<GrepCollapsedHit>  hits;
};

// Groups an already-windowed, already-ordered hit list (grepEnrich's output — tier-then-path, so hits of
// one file are CONTIGUOUS) into one GrepFileGroup per file. `collapseIdentical` folds every hit whose
// `text` byte-matches an EARLIER hit already collapsed into this file's group (not adjacency-only: two
// occurrences of one guard line 40 rows apart in the same file still fold together) into that row's
// `more` list, in encounter order.
//
// CALLER'S OBLIGATION (this is a serialization convenience, not a policy — the policy lives at the call
// site): collapsing folds rows COUNT-VISIBLE to the caller, so it must never run under a page window the
// caller cannot also disclose honestly. main.cpp's emitGrepReport only passes collapseIdentical=true on
// the UNPAGINATED default view (cfg.pageLimit==0 && cfg.pageOffset==0) — paging math (grepCollect/pageWindow,
// the §A0/§A1 seam contract test/grepseamcheck.sh pins) runs entirely in RAW-hit space upstream of this
// call, so a paged window's row COUNT must stay the window size the caller already promised via shown=;
// folding it after the fact would make shown= a lie. The emitter's own `n=` on a folded row (1+more.size())
// is what lets a reader recover the un-collapsed count without re-deriving it.
inline std::vector<GrepFileGroup> grepGroupByFile( std::span<const GrepHit> hits, bool collapseIdentical )
{
    std::vector<GrepFileGroup> groups;
    for( const GrepHit& h : hits )
    {
        if( groups.empty() || groups.back().fileId != h.fileId )
        {
            groups.push_back( GrepFileGroup{ h.fileId, {} } );
        }
        GrepFileGroup& group = groups.back();
        if( collapseIdentical )
        {
            bool folded = false;
            for( GrepCollapsedHit& c : group.hits )
            {
                // lineBytes joins the fold key: two >512 B lines can share a byte-identical 512 B PREFIX
                // and differ in true length, and folding those under one row would print one line_bytes=
                // for sites it does not describe. Untruncated rows all carry 0, so this is byte-identical
                // to the old key everywhere the cap did not fire.
                if( c.hit.text == h.text && c.hit.lineBytes == h.lineBytes )
                {
                    c.more.push_back( GrepHitSite{ h.line, h.enclosing, h.enclosingId } );
                    folded = true;
                    break;
                }
            }
            if( folded )
            {
                continue;
            }
        }
        group.hits.push_back( GrepCollapsedHit{ h, {} } );
    }
    return groups;
}

// ─── G3 (2026-08-15 harvest — report-ugrep §F2): boolean AND/NOT over an already-collected hit set ────
//
// --and=B (repeatable) / --not=C (repeatable): a FLAT term list, no CNF, no parens — OR stays spelled
// --regex='A|B' (the CNF normalizer ugrep needs to feed one regex string does not apply here). Applied as
// a POST-FILTER over grepCollect()'s output, never inside the scan hot loop: --grep=PATTERN's primary
// pattern IS the first required (non-negated) term by construction, so a line/file satisfying the WHOLE
// conjunction necessarily contains a primary-pattern occurrence, which the unfiltered scan already
// visited. Scanning on the primary term and rejecting sites that fail the EXTRA terms is therefore
// complete — which is what makes "AND result == post-filter of the un-AND-ed scan" an identity by
// construction (test/grepscancheck.sh's oracle re-derives it independently rather than trusting this
// comment).
struct GrepTerm
{
    std::string term;
    bool        negated = false;
    std::string termLowered;   // #1203: the ASCII-lowered term, for the folded read (ciFindLiteral's needle)
};

enum class GrepScope : std::uint8_t { Line, File };

// A line/file SATISFIES the term list iff every non-negated term is present and every negated term is
// absent — substring search, literal only (regex AND/NOT is out of scope, same as the CLI refusal).
// `caseFold` (#1203): the terms read the SAME case mode the pattern does (`--grep=pageoffset --and=pageOffset`).
inline bool grepTextSatisfiesTerms( std::string_view text, std::span<const GrepTerm> terms, bool caseFold = false )
{
    for( const GrepTerm& t : terms )
    {
        const bool present = ( caseFold && !t.termLowered.empty() ) ? strkern::ciFindLiteral( text, t.termLowered ) != std::string_view::npos
                                                                    : text.find( t.term ) != std::string_view::npos;
        if( present == t.negated )   // required-but-absent, or forbidden-but-present
        {
            return false;
        }
    }
    return true;
}

// #1203: how many collected rows match ONLY through the fold. `unreadOut` counts the rows whose FILE could not
// be read back: those rows are UNKNOWN (never classified), and the caller owes the reader that disclosure — a
// reread failure silently read as "no byte-exact match here" would inflate the count.
inline std::uint32_t grepCountCaseOnlyRows( const IngestResult& ing, const GrepCollection& collected, std::string_view pat,
                                            std::uint32_t* unreadOut = nullptr )
{
    if( pat.empty() || collected.raw.empty() )
    {
        return 0;
    }
    std::uint32_t            count        = 0;
    std::uint32_t            loadedFileId = UINT32_MAX;
    bool                     fileReadable = false;
    std::string              fileText;
    std::vector<std::size_t> lineStarts;
    std::size_t              cursor        = std::string_view::npos;   // the next byte-exact occurrence
    bool                     cursorPending = true;                     // npos until the first lookup for this file
    for( const GrepRawHit& r : collected.raw )
    {
        if( r.fileId != loadedFileId )
        {
            loadedFileId = r.fileId;
            if( const std::optional<std::string> text = docparse::detail::readWholeFile( diskPath( ing, r.fileId ) ); text.has_value() )
            {
                fileText     = *text;
                fileReadable = true;
            }
            else
            {
                fileText.clear();     // unreadable now: its rows are UNKNOWN, never counted case-only
                fileReadable = false;
            }
            lineStarts.clear();
            lineStarts.push_back( 0 );
            for( std::size_t i = 0; i < fileText.size(); ++i )
            {
                if( fileText[ i ] == '\n' )
                {
                    lineStarts.push_back( i + 1 );
                }
            }
            cursor        = std::string_view::npos;   // a fresh file: look the first occurrence up on its first row
            cursorPending = true;
        }
        if( !fileReadable )
        {
            if( unreadOut != nullptr ) { ++*unreadOut; }
            continue;   // a file that went unreadable cannot say whether its row matched byte-exact
        }
        // The scan searches the WHOLE file, so a pattern may span lines (`foo\nbar`): asking only the matched
        // row's own text would call an exact multiline match case-only. Ask instead whether a byte-exact
        // occurrence STARTS on that row's line — which is the same question for a single-line pattern.
        if( r.line == 0 || r.line > lineStarts.size() )
        {
            if( unreadOut != nullptr ) { ++*unreadOut; }   // the file changed under us: UNKNOWN, not case-only
            continue;
        }
        // The scan searches the whole file, so a pattern may span lines (`foo\nbar`): ask whether a byte-exact
        // occurrence STARTS on that row's line. `cursor` is monotone: it only ever moves forward, so the whole
        // loop is one pass over the file. A fresh text.find( pat, lineStart ) per row is O(rows x file) —
        // measured 6.45 s on a 400k-row file, on the default smart-case path.
        const std::size_t lineStart = lineStarts[ r.line - 1 ];
        const std::size_t lineEnd   = ( r.line < lineStarts.size() ) ? lineStarts[ r.line ] : fileText.size();
        const std::string_view text( fileText );
        if( cursor == std::string_view::npos && cursorPending )
        {
            cursor        = text.find( pat );   // npos means "not looked up yet", never "no occurrence"
            cursorPending = false;
        }
        while( cursor != std::string_view::npos && cursor < lineStart )
        {
            cursor = text.find( pat, cursor + 1 );
        }
        if( cursor == std::string_view::npos || cursor >= lineEnd )
        {
            ++count;
        }
    }
    return count;
}

// Filters `collected.raw` order-preserving (already tier-then-path sorted — filtering never reorders).
// LINE scope re-reads each candidate hit's own WHOLE line (grepWholeLine — NOT grepMatchedLine, which is
// the 512-byte-capped display helper: see its comment for the two-directional bug that caused); FILE scope
// reads each candidate file ONCE and keeps/drops its whole hit run against the WHOLE file text. Both scopes
// therefore evaluate terms against uncapped text, which is what makes `--grep=X --and=X` the identity the
// G3 header claims it is. `suppressedOut` receives the count of raw hits the filter removed — disclosed as suppressed= on
// the root, a DIFFERENT honesty axis from hits_capped= (a budget ceiling, not a term rejection).
// The per-file read both boolean filters share: the text, its line index and the FILE-scope verdict. One owner
// so the two filters cannot drift (a clone of it is what the duplication gate flagged), and so a row whose file
// cannot be read back is UNKNOWN rather than a term rejection in both.
struct GrepTermFileRead
{
    std::string              text;
    std::vector<std::size_t> lineStarts;
    std::string              key;
    bool                     readable = false;
    bool                     fileOk   = true;

    void load( const std::string& nextKey, std::span<const GrepTerm> terms, GrepScope scope, bool caseFold )
    {
        if( nextKey == key )
        {
            return;
        }
        key = nextKey;
        std::optional<std::string> bytes = docparse::detail::readWholeFile( key );
        readable = bytes.has_value();
        text     = readable ? std::move( *bytes ) : std::string();
        lineStarts.clear();
        lineStarts.push_back( 0 );
        for( std::size_t i = 0; i < text.size(); ++i )
        {
            if( text[ i ] == '\n' )
            {
                lineStarts.push_back( i + 1 );
            }
        }
        if( scope == GrepScope::File )
        {
            fileOk = readable && grepTextSatisfiesTerms( text, terms, caseFold );
        }
    }

    // the row's own verdict: FILE scope reads the whole file, LINE scope the row's WHOLE line (never the
    // 512-byte display cap); a row past the file's line count is UNKNOWN, reported as false with *unknown set
    bool rowKept( std::uint32_t line, std::span<const GrepTerm> terms, GrepScope scope, bool caseFold, bool* unknown ) const
    {
        if( !readable || line == 0 || line > lineStarts.size() )
        {
            *unknown = true;
            return false;
        }
        return ( scope == GrepScope::File ) ? fileOk : grepTextSatisfiesTerms( grepWholeLine( text, lineStarts, line ), terms, caseFold );
    }
};

// The ONE loop both boolean filters run. Each row carries a file key, a line and a hit weight; the caller says
// how to read those three off its own row type, so the indexed filter and the unindexed one share every rule
// (FILE vs LINE scope, the UNKNOWN-row rule, the raw-hit unit of the suppression counter) by construction.
template <typename Row, typename KeyOf, typename LineOf, typename HitsOf>
inline void grepApplyTermsToRows( std::vector<Row>& rows, std::span<const GrepTerm> terms, GrepScope scope, bool caseFold,
                                  KeyOf keyOf, LineOf lineOf, HitsOf hitsOf, std::uint32_t& suppressedOut, std::uint32_t* unreadOut )
{
    suppressedOut = 0;
    if( terms.empty() || rows.empty() )
    {
        return;
    }
    std::vector<Row> kept;
    kept.reserve( rows.size() );
    GrepTermFileRead file;
    std::string      lastUnknownKey;
    for( const Row& row : rows )
    {
        file.load( keyOf( row ), terms, scope, caseFold );
        bool       unknown = false;
        const bool ok      = file.rowKept( lineOf( row ), terms, scope, caseFold, &unknown );
        if( unknown )
        {
            // UNKNOWN: neither kept nor counted as a rejection. The counter is FILES (unreadableFiles), and the
            // rows of one file arrive together, so the last key is enough to count a file once.
            if( unreadOut != nullptr && keyOf( row ) != lastUnknownKey )
            {
                ++*unreadOut;
                lastUnknownKey = keyOf( row );
            }
            continue;
        }
        if( ok ) { kept.push_back( row ); }
        else     { suppressedOut += hitsOf( row ); }   // the counter's unit is raw HITS, not rows
    }
    rows = std::move( kept );
}

inline GrepCollection grepApplyBooleanTerms( const IngestResult& ing, GrepCollection collected,
                                             std::span<const GrepTerm> terms, GrepScope scope,
                                             std::uint32_t& suppressedOut, bool caseFold = false )
{
    std::uint32_t unreadFiles = 0;
    grepApplyTermsToRows( collected.raw, terms, scope, caseFold,
                          [ & ]( const GrepRawHit& r ) { return diskPath( ing, r.fileId ); },
                          []( const GrepRawHit& r ) { return r.line; }, []( const GrepRawHit& ) { return std::uint32_t( 1 ); },
                          suppressedOut, &unreadFiles );
    collected.unreadableFiles += unreadFiles;   // a file that went unreadable is UNKNOWN: disclose, never a rejection
    return collected;
}

// #1203: the aux twin of grepApplyBooleanTerms. The unindexed scan never ran the boolean terms at all — on main
// the omission only showed for a pattern whose byte-exact spelling the file happened to hold; the folded default
// makes it visible (`--grep=foo --not=BAR` on an off-index file holding `FOO BAR` returned the row). Both scopes
// read the file back, exactly as the indexed filter does, because `h.text` is the 512-byte DISPLAY cap and a term
// past it would be missed (or a forbidden one go unseen). `unreadOut` counts the rows whose file could not be
// read: those rows are UNKNOWN, never a term rejection.
inline GrepAuxCollection grepApplyBooleanTermsAux( GrepAuxCollection aux, std::span<const GrepTerm> terms, GrepScope scope,
                                                   std::uint32_t& suppressedOut, bool caseFold = false,
                                                   std::uint32_t* unreadOut = nullptr )
{
    grepApplyTermsToRows( aux.hits, terms, scope, caseFold,
                          []( const GrepAuxHit& h ) { return h.path; }, []( const GrepAuxHit& h ) { return h.line; },
                          []( const GrepAuxHit& h ) { return h.occ; }, suppressedOut, unreadOut );
    return aux;
}

// ─── R-H SPAN TIERS (2026-08-15 harvest report-ugrep §F3+§F4, funded by wave-2 experiment E5) ─────
//
// THE MEASURED PROBLEM: 22-42% of a --grep answer's rows were the pattern's name appearing in a comment,
// an #include, or prose — rows the verb could not enrich and an agent had to read anyway.
// `--regex=mcp[A-Za-z]*Stale` paid 19 comment rows for the ONE definition it was looking for.
//
// THE POLICY (§F3 + §F4, and it is a policy, not a mechanism — tree-sitter already knows exactly where the
// comments and the strings are): classify each hit by the SPAN it lands in, then emit only the TIGHTEST
// NON-EMPTY tier and say what was held back. Code beats comment beats string. §F4's "globally self-
// tightening" is the non-empty part: a pattern that exists ONLY in comments still gets its comment rows —
// suppressing them would turn a real answer into an honest-looking zero, which is the failure this
// codebase's whole floor/disclosure vocabulary exists to prevent.
//
// WHAT IS DELIBERATELY *NOT* A TIER: the harvest sketch also listed "code-nosym" (a code hit with no
// enclosing symbol) between code and comment. It is not implemented as a tier here, on purpose. Enclosing-
// symbol presence is a SYMBOL-TABLE axis, already carried per row by in=, and the rows it would demote are
// #includes, macro definitions and file-scope statements — real code, in the files where the answer usually
// lives. Folding two axes into one ordinal would suppress those for a reason the tier name does not state.
//
// THE COST MODEL (E5, PLAN_WAVE2_REPORTS_2026-08-17/exp-e5.md): tiering needs the hit files PARSED, and
// astQuery/astQueryGrouped always parse the whole corpus — the wrong cost model for a verb that has already
// narrowed to a handful of files. E5 measured the alternative (~42 ns/byte; 0.217 ms median per file on a
// 2400-file tree) and funded ingest.h's narrow spanTiersOfFiles() entry, which this and grepFirstRefSite (ref=, at most
// kGrepRefSitesScanned candidate sites) are the callers of.
//
// THE BAIL-OUT (E5 design condition 3) IS A BYTE BUDGET, NOT A TIME BUDGET, and that substitution is the
// one place this diverges from E5's wording. E5 asked for "a per-call parse-time budget"; a wall-clock
// budget makes WHICH rows are suppressed depend on machine load, i.e. the same corpus and the same query
// would answer differently on two runs. Determinism is a contract here, so the budget is expressed in the
// quantity E5 itself proved parse cost is linear in — bytes — which is a pure function of the corpus. The
// file count is capped alongside it so a pathological "10,000 tiny hit files" shape cannot pay 10,000
// stat+read+parse setups under a byte budget it never reaches.
inline constexpr std::uint32_t kGrepTierFileBudget = 128;              // hit files classified per call
inline constexpr std::uint64_t kGrepTierByteBudget = 8u << 20;         // 8 MB ⇒ ~0.34 s serial at E5's 42 ns/B,
                                                                       // ~0.05 s across this pool's workers

// --grep-in=code (default) | any. `Any` skips the tier pass ENTIRELY — not "computes it and emits
// everything": an answer that holds nothing back should pay nothing for the machinery, so --grep-in=any is
// byte-identical to (and as fast as) the pre-tier verb, which also makes it the control arm for timing.
enum class GrepIn : std::uint8_t { Code = 0, Any = 1 };

// Everything the emitters must DISCLOSE about a tier pass, and nothing they can infer. Counts are per-run
// facts of the corpus, not of thread timing.
inline constexpr std::size_t kGrepHeldFilesListed = 5;   // held= paths listed; held_files= counts every one

struct GrepTierReport
{
    std::uint32_t suppressedComment = 0;   // classified hits held back because a tighter tier was non-empty
    std::uint32_t suppressedString  = 0;
    std::uint32_t tieredFileCount   = 0;   // hit files actually parsed (≤ the budgets)
    std::uint32_t hitFileCount      = 0;   // hit files the classification had to cover: tier_files=, the TOTAL beside
                                           // tier_parsed= once a budget stops it (the cut says how much it left)
    std::uint32_t unclassifiedHits  = 0;   // hits in files past the budget, or with no grammar — NEVER suppressed
    const char*   emittedTier       = "code";        // "code" | "comment" | "string" | "comment+string" | "code+string" — §F4's served tier
    std::uint32_t servedString      = 0;             // a RANKED code+string answer only (GrepStringLift::Ranked): how many of the
                                                   // served hits are string-tier (string_hits=); 0 on main's plain literal lift
    const char*   budgetHit         = nullptr;       // nullptr | "files" | "bytes" — E5's disclosed bail-out
    bool          didRun            = false;         // false under --grep-in=any: no tier vocabulary may be emitted
    // BX2 step 2 (test/grepdegradedcheck.sh P3-P7): the files whose EVERY hit was held back — no row of the answer names them, so
    // the answer does (held_files= the count, held= the first kGrepHeldFilesListed in collection order, held_next= serves them).
    std::uint32_t              heldFiles = 0;
    std::vector<std::uint32_t> heldFileIds;

    // Is there anything a reader MUST be told? The emitters gate both the attributes and the legend prose on
    // this one predicate, so a run that held nothing back stays byte-identical to an untiered answer (and
    // legendcoveragecheck's "define what you emit" rule can never fire on prose for absent attributes).
    bool hasDisclosure() const noexcept
    {
        return didRun && ( suppressedComment > 0 || suppressedString > 0 || budgetHit != nullptr
                           || std::strcmp( emittedTier, "code" ) != 0 );
    }
};

// A file where a bare word parses as CODE although it is a command word, a key or a value: a shell script,
// YAML, TOML, JSON. A literal's code-tier hit there is a use of it (`set -g escape-time 0`), the same reading a
// doc-file hit gets from its path tier. Extension-keyed, like filter.h's pathTierOf.
inline bool isBareWordCodePath( std::string_view p )
{
    const std::string ext = docparse::lowerExtOf( p );
    for( const std::string_view e : { std::string_view( ".sh" ), std::string_view( ".bash" ), std::string_view( ".zsh" ), std::string_view( ".yaml" ),
                                      std::string_view( ".yml" ), std::string_view( ".toml" ), std::string_view( ".json" ) } )
    {
        if( ext == e )
        {
            return true;
        }
    }
    return false;
}

// idea #5 (round-2 tmux-05, `--grep=split-window`): a literal NO identifier can spell — it holds '-', '/', '.' or a
// space — or a SCREAMING_CASE one (a macro, an env var, a protocol constant) is asked for as TEXT, and the place
// that text lives in source is a string: the command table's `.name = "split-window"`, not the 59 shell lines that
// type the command. Such a literal, or any literal whose code tier is thin (fewer than kGrepLiftCodeFloor hits),
// serves its string tier WITH the code tier. Identifier-shaped literals with a full code tier keep today's answer.
// Fix round 1 (rv-lean-trio item 2): the SHAPE is a text heuristic, so it never outvotes the parser — the lift fires only
// while the literal's CODE hits in program code (grepSourceTierHits: source AND test files; not a doc, not a
// shell/YAML/TOML/JSON file, where a bare word parses as code although it is a command word typed) number under
// kGrepLiftCodeFloor. Test files count because a call there is parsed code, a USE a "list every use" question needs:
// textual `self.app` / `DEFAULT_CSS` (source) and hono `c.json` (~490 code hits, nearly all in tests) keep their code rows;
// tmux `split-window` has 2 in .c files (its other code hits are .sh lines that type it) and still lifts.
// Fix round 2 (rv-lean-trio2 item 1): that ONE count decides the shape lift AND the ranked posture (the order, the
// kGrepLiftRowCap window, string_hits=, ref=) of either lift, and a hit there that no parse classified (past the tier
// budget, or no grammar) counts as code — a stopped classification can never make a code tier read thin. Main's
// literal-question lift on a full count (textual `app.query`: its code hits are test-file uses) is served as main serves
// it: collection order, the 100-row default (GrepStringLift::Served).
inline constexpr std::uint32_t kGrepLiftCodeFloor = 8;
inline constexpr int           kGrepLiftRowCap    = 10;   // a RANKED code+string answer's default window (CLI and MCP alike)

// grepApplySpanTiers' per-hit tier byte for a hit no parse classified: the first value past the last SpanTier (see there).
inline constexpr std::uint8_t kGrepUnclassifiedTier = std::uint8_t( kSpanTierCount );

inline bool grepLiteralWantsStrings( std::string_view p )
{
    if( p.empty() )
    {
        return false;
    }
    std::size_t letters = 0;
    bool        lower   = false;
    for( const char c : p )
    {
        if( c == '-' || c == '/' || c == '.' || c == ' ' )
        {
            return true;
        }
        const bool isUpper = strkern::isAsciiUpper( c );
        const bool isLower = strkern::isAsciiLower( c );
        letters += ( isUpper || isLower ) ? 1 : 0;
        lower = lower || isLower;
    }
    return letters >= 2 && !lower;   // SCREAMING_CASE: two or more letters, none lower-case
}

// The span-tier LIFT (grepApplySpanTiers): does no CLASSIFIED code-tier hit sit in source code, while a
// classified string-tier hit sits in source code? "Source code" = filter.h's PathTier::Source and not a bare-word
// file above, for BOTH halves. Unclassified hits never vote, the same rule the tier election itself follows.
inline bool grepLiteralLiftsStrings( const IngestResult& ing, const std::vector<GrepRawHit>& raw, const std::vector<std::uint8_t>& hitTier )
{
    EXPECTS( hitTier.size() == raw.size(), "one tier byte per raw hit" );
    const std::vector<std::uint8_t> tierOfFile = pathTierIndexOver( ing, raw, []( const GrepRawHit& r ) { return r.fileId; } );
    bool                            sourceString = false;
    std::uint32_t                   lastCodeFile = UINT32_MAX;
    for( std::size_t h = 0; h < raw.size(); ++h )
    {
        const std::uint32_t f        = raw[h].fileId;
        const bool          isSource = f < tierOfFile.size() && tierOfFile[f] == std::uint8_t( PathTier::Source );
        if( hitTier[h] == std::uint8_t( SpanTier::String ) )
        {
            // the SAME "source code" both halves mean: a string in a shell/YAML/TOML/JSON file under a source path is not
            // "a source file holds it as a string", any more than a bare word there is a code hit (review item 3)
            sourceString = sourceString || ( isSource && !isBareWordCodePath( rootRelPath( ing, f ) ) );
        }
        else if( hitTier[h] == std::uint8_t( SpanTier::Code ) && isSource && f != lastCodeFile )
        {
            lastCodeFile = f;
            if( !isBareWordCodePath( rootRelPath( ing, f ) ) )
            {
                return false;   // a code hit in source code: the code tier answers, today's rule stands
            }
        }
    }
    return sourceString;
}

// The order a code+string answer is served in (idea #5): source files whose BASENAME holds the literal first (the
// command's own file), then the rest of source code — files with a code-tier hit before files that hold the literal
// only as a string — then everything else in the collection's order: shell/YAML/TOML/JSON files, tests and docs, which
// are where a literal is TYPED rather than defined. `fileHasCode` (by file id) marks the code-tier holders. A stable partition by
// file, so one file's hits stay contiguous and in line order, and a pure function of the collected set (§A1: it
// runs before the page window, so every page walks the same list). `literal` is empty for a regex.
inline void grepRankLiftedStrings( const IngestResult& ing, std::vector<GrepRawHit>& raw, std::string_view literal,
                                   const std::vector<char>& fileHasCode )
{
    const std::vector<std::uint8_t> tierOfFile = pathTierIndexOver( ing, raw, []( const GrepRawHit& r ) { return r.fileId; } );
    const auto groupOf = [ & ]( std::uint32_t f ) -> int
    {
        const bool isSource = f < tierOfFile.size() && tierOfFile[f] == std::uint8_t( PathTier::Source );
        const std::string_view rel = rootRelPath( ing, f );
        if( !isSource || isBareWordCodePath( rel ) )
        {
            return 3;
        }
        const std::size_t      slash = rel.rfind( '/' );
        const std::string_view base  = slash == std::string_view::npos ? rel : rel.substr( slash + 1 );
        if( !literal.empty() && base.find( literal ) != std::string_view::npos )
        {
            return 0;
        }
        return ( f < fileHasCode.size() && fileHasCode[f] != 0 ) ? 1 : 2;
    };
    std::vector<std::uint8_t> groupOfFile( ing.files.size(), 0 );   // one decision per hit FILE, not per comparison
    std::uint32_t             lastFile = UINT32_MAX;
    for( const GrepRawHit& r : raw )
    {
        if( r.fileId != lastFile && r.fileId < groupOfFile.size() )
        {
            lastFile               = r.fileId;
            groupOfFile[r.fileId] = std::uint8_t( groupOf( r.fileId ) );
        }
    }
    const auto groupAt = [ & ]( std::uint32_t f ) { return f < groupOfFile.size() ? groupOfFile[f] : std::uint8_t( 3 ); };
    std::stable_sort( raw.begin(), raw.end(), [ & ]( const GrepRawHit& a, const GrepRawHit& b ) { return groupAt( a.fileId ) < groupAt( b.fileId ); } );
}

// idea #5's two votes. `string`: CLASSIFIED string-tier hits in the SAME "source code" grepLiteralLiftsStrings means (review
// item 3 of that lane) — a PathTier::Source file that is not a shell/YAML/TOML/JSON file; a lift needs one (strings only in
// other files, or unclassified hits, never lift). `code` (fix round 1): code-tier hits in program code — source or test
// files, neither a doc nor a shell/YAML/TOML/JSON file; a ranked lift needs fewer than kGrepLiftCodeFloor of them. Fix
// round 2 (rv-lean-trio2 item 1b): an UNCLASSIFIED hit in program code counts here too — past the tier budget it is as
// likely a code hit as any other, and counting it as zero let a stopped classification hide 30 code callers (fxL).
struct GrepSourceTierHits
{
    std::uint32_t code   = 0;
    std::uint32_t string = 0;
};

inline GrepSourceTierHits grepSourceTierHits( const IngestResult& ing, const std::vector<GrepRawHit>& raw, const std::vector<std::uint8_t>& hitTier )
{
    EXPECTS( hitTier.size() == raw.size(), "one tier byte per raw hit" );
    const std::vector<std::uint8_t> tierOfFile = pathTierIndexOver( ing, raw, []( const GrepRawHit& r ) { return r.fileId; } );
    GrepSourceTierHits counts;
    std::uint32_t      lastFile    = UINT32_MAX;
    bool               lastProgram = false;   // source or test, not a doc nor a bare-word file
    bool               lastSource  = false;   // ...and not a test either
    for( std::size_t h = 0; h < raw.size(); ++h )   // one path decision per hit FILE (a file's hits are contiguous)
    {
        const std::uint32_t f = raw[h].fileId;
        if( f != lastFile )
        {
            lastFile    = f;
            lastProgram = f < tierOfFile.size() && tierOfFile[f] != std::uint8_t( PathTier::Doc ) && !isBareWordCodePath( rootRelPath( ing, f ) );
            lastSource  = lastProgram && tierOfFile[f] == std::uint8_t( PathTier::Source );
        }
        const bool codeOrUnclassified = hitTier[h] == std::uint8_t( SpanTier::Code ) || hitTier[h] == kGrepUnclassifiedTier;
        counts.code   += lastProgram && codeOrUnclassified ? 1u : 0u;
        counts.string += lastSource && hitTier[h] == std::uint8_t( SpanTier::String ) ? 1u : 0u;
    }
    ENSURES( counts.code + counts.string <= raw.size(), "a source-tier count never exceeds the hits it counts" );
    return counts;
}

// The span-tier election's code+string arm, and the posture it is served in (fix round 2, rv-lean-trio2 item 1: ONE count
// — grepSourceTierHits().code, unclassified hits included — decides the shape lift AND the ranked window).
enum class GrepStringLift : std::uint8_t
{
    None,     // the code tier answers alone (today's rule)
    Served,   // main's literal-question lift on a FULL count: strings beside code, collection order, the default window
    Ranked,   // either lift on a THIN count: grepRankLiftedStrings' order, kGrepLiftRowCap, string_hits=, ref=
};

// The lifts: idea #5's (the literal's SHAPE, or a thin code tier, with a source string to serve) and the literal-question
// lift (grepLiteralLiftsStrings: no classified code hit in source code). Both need a classified code hit; `literal` is
// empty for a regex, which only the second lift can serve. The shape lift needs the thin count; the literal lift fires
// either way (main's tier choice) and is RANKED only on the thin count.
inline GrepStringLift grepStringLiftOf( const IngestResult& ing, const std::vector<GrepRawHit>& raw, const std::vector<std::uint8_t>& hitTier,
                                        std::uint32_t codeHits, std::uint32_t stringHits, std::string_view literal )
{
    if( codeHits == 0 )
    {
        return GrepStringLift::None;
    }
    const bool literalLift = grepLiteralLiftsStrings( ing, raw, hitTier );
    const bool shapeAsks   = !literal.empty() && stringHits > 0 && ( grepLiteralWantsStrings( literal ) || codeHits < kGrepLiftCodeFloor );
    if( !literalLift && !shapeAsks )
    {
        return GrepStringLift::None;   // no lift can fire: the program-code count is never computed
    }
    const GrepSourceTierHits src  = grepSourceTierHits( ing, raw, hitTier );
    const bool               thin = src.code < kGrepLiftCodeFloor;
    if( thin && ( literalLift || src.string > 0 ) )   // grepLiteralLiftsStrings is true only beside a source string
    {
        return GrepStringLift::Ranked;
    }
    return literalLift ? GrepStringLift::Served : GrepStringLift::None;
}

// idea #5's rank key: by file id, 1 when the file holds a classified code-tier hit.
inline std::vector<char> grepFilesHoldingCode( const IngestResult& ing, const std::vector<GrepRawHit>& raw, const std::vector<std::uint8_t>& hitTier )
{
    EXPECTS( hitTier.size() == raw.size(), "one tier byte per raw hit" );
    std::vector<char> fileHasCode( ing.files.size(), 0 );
    for( std::size_t h = 0; h < raw.size(); ++h )
    {
        if( hitTier[h] == std::uint8_t( SpanTier::Code ) && raw[h].fileId < fileHasCode.size() )
        {
            fileHasCode[raw[h].fileId] = 1;
        }
    }
    return fileHasCode;
}

// BX2 step 2: one hit file closed by the tier filter — counted (and listed, up to kGrepHeldFilesListed) when none of its hits was kept.
inline void grepNoteHeldFile( GrepTierReport& report, std::uint32_t fileId, bool nothingKept )
{
    if( !nothingKept )
    {
        return;
    }
    ++report.heldFiles;
    if( report.heldFileIds.size() < kGrepHeldFilesListed )
    {
        report.heldFileIds.push_back( fileId );
    }
}

// Filters `collected.raw` order-preserving (already tier-then-path sorted — filtering never reorders), the
// same post-filter shape as grepApplyBooleanTerms above, and runs AFTER it: tiering the survivors of a
// boolean query is both cheaper and the only reading that matches what the answer will print.
//
// §A1 COMPLIANCE (the invariant that nothing a caller passes may change WHAT is collected): the budgets are
// FIXED CONSTANTS, never derived from the row cap, the page offset or the limit. A "stop once the page is
// full" budget would be cheaper and would reintroduce exactly the bug §A1 was written for — every page a
// window into a differently-filtered list.
inline GrepCollection grepApplySpanTiers( const IngestResult& ing, GrepCollection collected, GrepIn mode, GrepTierReport& report,
                                          bool useMemo = true, std::string_view literal = {} )
{
    report = GrepTierReport{};
    if( mode == GrepIn::Any || collected.raw.empty() )
    {
        return collected;
    }
    report.didRun = true;

    // ── the hit files, in the collection's own (tier-then-path) order — one file's hits are contiguous ──
    std::vector<std::uint32_t> hitFileIds;
    std::vector<std::string>   tierPaths;
    for( const GrepRawHit& r : collected.raw )
    {
        if( hitFileIds.empty() || hitFileIds.back() != r.fileId )
        {
            hitFileIds.push_back( r.fileId );
        }
    }
    report.hitFileCount = std::uint32_t( hitFileIds.size() );
    // ── the bounded prefix: files are admitted in order until either budget would be exceeded ──────────
    // The order is the collection's tier-then-path rank, so the budget classifies source files first and leaves
    // the least relevant tier's tail unclassified (never suppressed: an unclassified hit is always served).
    std::uint64_t plannedBytes = 0;
    std::size_t   plannedFiles = 0;
    for( const std::uint32_t fileId : hitFileIds )
    {
        if( plannedFiles >= kGrepTierFileBudget )
        {
            report.budgetHit = "files";
            break;
        }
        std::error_code      ec;
        const std::uintmax_t size = std::filesystem::file_size( diskPath( ing, fileId ), ec );
        const std::uint64_t  bytes = ec ? std::uint64_t( 0 ) : std::uint64_t( size );
        if( plannedBytes + bytes > kGrepTierByteBudget )
        {
            report.budgetHit = "bytes";
            break;
        }
        plannedBytes += bytes;
        ++plannedFiles;
        tierPaths.push_back( diskPath( ing, fileId ) );
    }

    const SpanTierBatch batch = spanTiersOfFiles( std::span<const std::string>( tierPaths ), useMemo );
    report.tieredFileCount    = std::uint32_t( tierPaths.size() );
    ASSUME( report.tieredFileCount <= report.hitFileCount, "the budget admits a prefix of the hit files" );
    ASSUME( ( report.budgetHit == nullptr ) == ( report.tieredFileCount == report.hitFileCount ), "a budget fires exactly when it leaves a hit file unclassified" );

    // fileId → index into the parsed batch; UINT32_MAX ⇒ past the budget, i.e. UNCLASSIFIED
    std::vector<std::uint32_t> batchIndexOf( ing.files.size(), UINT32_MAX );
    for( std::size_t i = 0; i < tierPaths.size(); ++i )
    {
        batchIndexOf[hitFileIds[i]] = std::uint32_t( i );
    }

    // ── classify every hit once, then choose the tier to serve ────────────────────────────────────────
    // One byte per hit, with UNCLASSIFIED as a fourth value rather than a second parallel array: the
    // collection ceiling is 4M raw hits, so a second array is 4 MB spent to say what one spare value says.
    // Both spelled off ingest.h's kSpanTierCount (proven exact at compile time): UNCLASSIFIED is the first value past
    // the last SpanTier, so an appended tier moves it instead of colliding with it, and the counter grows with the
    // enum instead of being indexed past its end. serveMask below is a u8 bit per tier, hence the bound.
    static_assert( kSpanTierCount < 8, "serveMask holds one bit per SpanTier in a std::uint8_t" );
    constexpr std::uint8_t    kUnclassifiedTier = kGrepUnclassifiedTier;
    std::vector<std::uint8_t> hitTier( collected.raw.size(), kUnclassifiedTier );
    std::uint32_t             tierHitCount[kSpanTierCount] = {};
    for( std::size_t h = 0; h < collected.raw.size(); ++h )
    {
        const GrepRawHit&   r     = collected.raw[h];
        const std::uint32_t index = batchIndexOf[r.fileId];
        // BX2 FIX 6 (test/grepdegradedcheck.sh): a hit in a file whose indexed parse DEGRADED (fileParseDegraded, the row's
        // parse_degraded="1") is unclassified too. Its span tier comes from the same grammar that failed there — fzf's
        // completion.zsh, parsed as bash, held real code back as "string" (lane BS1, fzf-02) — so the tier is no evidence.
        if( index == UINT32_MAX || !batch.perFile[index].isParsed || fileParseDegraded( ing, r.fileId ) )
        {
            ++report.unclassifiedHits;
            continue;   // stays unclassified — and unclassified is never suppressible
        }
        const SpanTier t = spanTierAt( batch.perFile[index], r.byteOffset );
        hitTier[h]       = std::uint8_t( t );
        ++tierHitCount[std::size_t( t )];
    }

    // §F4, corrected by the wave-3 verifier (P4-B): CODE still wins whenever it holds anything, but BELOW
    // code the ladder COLLAPSES — comment and string are served TOGETHER, as one "everything else" tier.
    // A ranked comment > string ordinal inverted the flagship answer: a single `#` mention of an error
    // message in a gate script outranked the string literal that EMITS it (`--grep="malformed rules line"`
    // served test/archcheck.sh and suppressed src/arch.h). "Tightest span type" and "most likely to be the
    // answer" come apart exactly there, and no reading makes a test-script comment the tighter answer. The
    // collapse costs nothing on the queries that already worked: a comment-only or string-only corpus still
    // serves the one tier it has. The choice is made over the CLASSIFIED hits only — an unclassified hit
    // cannot vote for a tier nobody proved it belongs to, and it is emitted either way.
    std::uint8_t         serveMask = 0;
    const GrepStringLift lift      = grepStringLiftOf( ing, collected.raw, hitTier, tierHitCount[std::size_t( SpanTier::Code )],
                                                       tierHitCount[std::size_t( SpanTier::String )], literal );
    if( lift != GrepStringLift::None )
    {
        // The literal question (comparison table tmux-16 / textual-16, 2026-09-30): every code hit is a USAGE of
        // the literal — a test/doc file, or a shell/YAML/TOML/JSON file where a bare word parses as code — while
        // source code holds it as a string. That string is the answer ("which code reads escape-time"), so it
        // is served beside the code tier instead of riding as suppressed_string=; comments stay held back.
        serveMask          = std::uint8_t( ( 1u << std::size_t( SpanTier::Code ) ) | ( 1u << std::size_t( SpanTier::String ) ) );
        report.emittedTier = "code+string";
    }
    else if( tierHitCount[std::size_t( SpanTier::Code )] > 0 )
    {
        serveMask          = std::uint8_t( 1u << std::size_t( SpanTier::Code ) );
        report.emittedTier = "code";
    }
    else if( tierHitCount[std::size_t( SpanTier::Comment )] > 0 || tierHitCount[std::size_t( SpanTier::String )] > 0 )
    {
        serveMask = std::uint8_t( ( 1u << std::size_t( SpanTier::Comment ) ) | ( 1u << std::size_t( SpanTier::String ) ) );
        // Name what was actually SERVED, not what the mask permits: a corpus holding only one of the two
        // still reads as that single tier, so the disclosure never advertises a half nobody had.
        report.emittedTier = ( tierHitCount[std::size_t( SpanTier::Comment )] == 0 )  ? "string"
                             : ( tierHitCount[std::size_t( SpanTier::String )] == 0 ) ? "comment"
                                                                                      : "comment+string";
    }
    else
    {
        return collected;   // nothing was classified at all — nothing to hold back, and nothing to disclose
    }

    const bool              ranked      = lift == GrepStringLift::Ranked;
    const std::vector<char> fileHasCode = ranked ? grepFilesHoldingCode( ing, collected.raw, hitTier ) : std::vector<char>();   // idea #5's rank key
    std::vector<GrepRawHit> kept;
    kept.reserve( collected.raw.size() );
    std::size_t keptAtFileStart = 0;   // BX2 step 2: kept.size() when the current file's hits began (a file's hits are contiguous)
    for( std::size_t h = 0; h < collected.raw.size(); ++h )
    {
        if( h > 0 && collected.raw[h].fileId != collected.raw[h - 1].fileId )
        {
            grepNoteHeldFile( report, collected.raw[h - 1].fileId, kept.size() == keptAtFileStart );
            keptAtFileStart = kept.size();
        }
        if( hitTier[h] == kUnclassifiedTier || ( serveMask & std::uint8_t( 1u << hitTier[h] ) ) != 0 )
        {
            kept.push_back( collected.raw[h] );
            continue;
        }
        if( hitTier[h] == std::uint8_t( SpanTier::Comment ) )
        {
            ++report.suppressedComment;
        }
        else if( hitTier[h] == std::uint8_t( SpanTier::String ) )
        {
            ++report.suppressedString;
        }
    }
    grepNoteHeldFile( report, collected.raw.back().fileId, kept.size() == keptAtFileStart );   // raw is non-empty (checked on entry)
    collected.raw = std::move( kept );
    if( ranked )   // a Served lift keeps main's bytes: no order, no window, no string_hits=, no ref= (all key on servedString)
    {
        report.servedString = tierHitCount[std::size_t( SpanTier::String )];
        ASSUME( report.servedString > 0, "a ranked lift serves a source string (both lifts need one)" );
        grepRankLiftedStrings( ing, collected.raw, literal, fileHasCode );
    }
    return collected;
}

// honest-lex: ONE row per LINE. The scan records every occurrence, so a line holding the pattern twice printed twice
// and counted twice in hits= (src/compactlegend.h:821 for stale_next). Fold the occurrences of one (file, line) into
// the first; occ[i] is how many the row stands for, left EMPTY when every row stands for one. Runs after the boolean
// and tier filters, so occ counts the occurrences that survived them (raw is sorted file, line, offset: one line's
// occurrences are adjacent). hits_capped= still speaks of the collection budget, which counts occurrences.
inline GrepCollection grepFoldLines( GrepCollection collected )
{
    std::vector<GrepRawHit>&   raw = collected.raw;
    std::vector<std::uint32_t> occ;
    occ.reserve( raw.size() );
    std::size_t kept      = 0;
    bool        anyRepeat = false;
    for( const GrepRawHit& hit : raw )
    {
        if( kept > 0 && raw[ kept - 1 ].fileId == hit.fileId && raw[ kept - 1 ].line == hit.line )
        {
            ++occ.back();
            anyRepeat = true;
            continue;
        }
        raw[ kept++ ] = hit;
        occ.push_back( 1 );
    }
    raw.resize( kept );
    collected.occ = anyRepeat ? std::move( occ ) : std::vector<std::uint32_t>{};
    return collected;
}

// The printable rows of one page (grepEnrich) with each row's occ= stamped from the fold — both surfaces call this,
// so the CLI <hit occ=> and the MCP "occ" cannot disagree.
inline std::vector<GrepHit> grepEnrichPage( const IngestResult& ing, const GrepCollection& found, std::size_t begin, std::size_t count,
                                            int ctxBefore = 0, int ctxAfter = 0 )
{
    std::vector<GrepHit> hits = grepEnrich( ing, std::span<const GrepRawHit>( found.raw ).subspan( begin, count ), ctxBefore, ctxAfter );
    for( std::size_t i = 0; i < hits.size() && begin + i < found.occ.size(); ++i )
    {
        hits[ i ].occ = found.occ[ begin + i ];
    }
    return hits;
}

// A word byte: ASCII alphanumeric, `_`, or any byte of a UTF-8 sequence (a non-ASCII letter is part of an identifier in Python, JS, Go,
// Rust, ...; read as punctuation, `café|tea` was no alternation and `né[i-1]` a bracket class).
inline bool grepMetaWord( std::string_view pat, std::size_t i ) noexcept
{
    return i < pat.size() && ( strkern::isAsciiAlnum( pat[ i ] ) || pat[ i ] == '_' || static_cast<unsigned char>( pat[ i ] ) >= 0x80 );
}

// GREP-NEARMISS: the case-class idiom `[Tt]imer` — a bracket holding one letter in both cases. No literal spells it (session
// data: `--grep='[Tt]imer'` answered a confident zero and the agent re-ran it as a native Grep).
inline bool grepMetaCaseClassAt( std::string_view pat, std::size_t i ) noexcept
{
    if( i + 3 >= pat.size() || pat[ i + 3 ] != ']' || !strkern::isAsciiAlpha( pat[ i + 1 ] ) || !strkern::isAsciiAlpha( pat[ i + 2 ] ) )
    {
        return false;
    }
    return pat[ i + 1 ] != pat[ i + 2 ] && ( pat[ i + 1 ] | 0x20 ) == ( pat[ i + 2 ] | 0x20 );
}

// Is the `[` at `i` the opening of a bracket CLASS (grepPatternMeta's "[]")? Not a subscript (`[` right after a word byte or
// `]`), and not a footnote label (`[^` + digits + `]`); `[^…`, a `a-z` range or a case pair `[Tt]` inside a closed bracket is.
inline bool grepMetaClassAt( std::string_view pat, std::size_t i ) noexcept
{
    if( pat[ i ] != '[' || i + 2 >= pat.size() || pat.find( ']', i + 2 ) == std::string_view::npos )
    {
        return false;
    }
    if( i > 0 && ( grepMetaWord( pat, i - 1 ) || pat[ i - 1 ] == ']' ) )
    {
        return false;
    }
    if( grepMetaCaseClassAt( pat, i ) )
    {
        return true;
    }
    if( pat[ i + 1 ] != '^' )
    {
        return grepMetaWord( pat, i + 1 ) && pat[ i + 2 ] == '-' && grepMetaWord( pat, i + 3 );
    }
    std::size_t end = i + 2;
    while( end < pat.size() && strkern::isAsciiDigit( pat[ end ] ) )
    {
        ++end;
    }
    return !( end > i + 2 && end < pat.size() && pat[ end ] == ']' );
}

// A leading ^ before a letter, `_` or # (never a digit: `^1.2.3` is a semver), or a trailing $ after a word byte when the
// pattern also opens with ^ (`^foo$`; a bare `user$` is an RxJS name).
inline bool grepMetaAnchored( std::string_view pat ) noexcept
{
    if( pat.size() < 2 || pat[ 0 ] != '^' )
    {
        return false;
    }
    const bool lead = ( grepMetaWord( pat, 1 ) && !strkern::isAsciiDigit( pat[ 1 ] ) ) || pat[ 1 ] == '#';
    return lead || ( pat.back() == '$' && grepMetaWord( pat, pat.size() - 2 ) );
}

// honest-lex GREP-META: the pieces of a LITERAL pattern that read as regex syntax, space-separated in a fixed order, or
// "" when none. A literal scan matches them as text, so `compose|HTTPException` answered a confident zero (hono: 31
// files hold either name) and `CHANGELOG\.md` matched only the one line spelling the backslash. The rule, each piece
// chosen so a common literal stays quiet:
//   |      between two word bytes (`a|b`, `x)|y`), never `||` or ` | `;  \X   a backslash before . | ( ) [ ] { } * + ? ^ $
//          or b B w W d D s S;   .*  .+  followed by more pattern (`detail.*Budget`; a trailing `java.util.*` is a literal);
//   ^ $    a leading ^ before a letter, `_` or #, and a trailing $ after a word byte ONLY when the pattern also opens with ^
//          (`^foo$`);   []  a bracket class opening `[^` or holding a range `a-z`.   A lone '.' (`CHANGELOG.md`) is NOT a
//          piece: it is the commonest literal dot.
// The rule is INVERTED toward "unambiguous regex": a meta that would replace next='s --at hop with a regex of a different
// answer is worse than silence, so these ordinary literals stay quiet: a subscript (`[` right after a word byte or `]`:
// `arr[i-1]`, `a[0][1]`), a semver (`^1.2.3`: ^ before a digit), an RxJS suffix (`user$`: a bare trailing $) and a
// markdown footnote (`[^1]`: `[^` + digits + `]`).
inline std::string grepPatternMeta( std::string_view pat )
{
    const auto word = [ & ]( std::size_t i ) { return grepMetaWord( pat, i ); };
    bool alt = false, esc = false, star = false, cls = false;
    for( std::size_t i = 0; i < pat.size(); ++i )
    {
        const char c = pat[ i ];
        if( c == '\\' && i + 1 < pat.size() && std::string_view( ".|()[]{}*+?^$bBwWdDsS" ).find( pat[ i + 1 ] ) != std::string_view::npos )
        {
            esc = true;
            ++i;
        }
        else if( c == '|' && i > 0 && ( word( i - 1 ) || pat[ i - 1 ] == ')' ) && word( i + 1 ) )
        {
            alt = true;
        }
        else if( c == '.' && i + 2 < pat.size() && ( pat[ i + 1 ] == '*' || pat[ i + 1 ] == '+' ) )
        {
            star = true;
        }
        else
        {
            cls = cls || grepMetaClassAt( pat, i );
        }
    }
    const bool anchor = grepMetaAnchored( pat );
    std::string out;
    for( const auto& [ on, piece ] : { std::pair{ alt, "|" }, std::pair{ esc, "\\" }, std::pair{ star, ".*" }, std::pair{ anchor, "^$" }, std::pair{ cls, "[]" } } )
    {
        if( on )
        {
            out += out.empty() ? "" : " ";
            out += piece;
        }
    }
    return out;
}

// #1064: the one-line hint a ZERO-hit literal answer carries when its pattern reads as regex syntax (grepPatternMeta non-empty),
// on the CLI root (hint=) and the MCP twin ("hint"). Such a zero is not a finding: the stop page's "a further search finds
// nothing more" is withheld beside it (lookupstop.h grepClause).
inline constexpr std::string_view kGrepMetaZeroHint = "0 hits as a literal; did you mean --regex?";

// The regex a regex-shaped literal most plausibly meant, for next=: the pattern itself, except that GNU grep's basic
// alternation `a\|b` (and no bare `|`) becomes `a|b`. "" when the regex verb would refuse it, so next= never names a
// call the parser rejects.
inline std::string grepMetaRegex( std::string_view pat )
{
    std::string re( pat );
    bool        bareBar = false;
    for( std::size_t i = 0; i < pat.size(); ++i )
    {
        bareBar = bareBar || ( pat[ i ] == '|' && ( i == 0 || pat[ i - 1 ] != '\\' ) );
    }
    if( pat.find( "\\|" ) != std::string_view::npos && !bareBar )
    {
        std::string bre;
        for( std::size_t i = 0; i < re.size(); ++i )
        {
            const bool basicAlt = re[ i ] == '\\' && i + 1 < re.size() && re[ i + 1 ] == '|';
            bre += basicAlt ? '|' : re[ i ];
            i += basicAlt ? 1 : 0;
        }
        re = std::move( bre );
    }
    return regexCompileError( re ) ? std::string() : re;
}

// GREP-NEARMISS (3): the regexes a zero-hit literal that is NOT regex-shaped is retried as — the same words with `_`, `-`, a
// space or nothing where the pattern has a separator or a camelCase hump, and `_`/`-` allowed beside other punctuation.
// Session data (tmp/orch-1227/grepnear): `escape_time` was a tmux option spelled escape-time, `self.degraded =` was
// `self._degraded = False`, and #1099's 161 respellings (isToolOrVendoredPath typed as is_tool_or_vendored_path) each cost a
// retry. Words come from forEachLexSubtoken (the index's own splitter), so acronyms split the way the ranker splits them.
//   Words: each word's first letter in either case, the rest lower case (snake_case, camelCase, PascalCase, kebab-case);
//   Upper: every letter upper case (SCREAMING_CASE).
// Two shapes, not one case-blind class per letter: the regex prefilter (RegexInfo trigrams) needs literal runs, and a [xX] on
// every letter left none: zulip's true zeros took 8-14 s instead of 0.5 s (both shapes together: +0.3 s). So a respelling
// needs a word of kGrepRespellMinWord letters (its lower-case tail is the trigram run). "" when no word is that long, the
// pattern is longer than kGrepRespellMaxBytes, reads as regex syntax (that zero gets its regex reading instead), or the regex
// would not compile — the caller keeps the literal zero.
enum class GrepRespellCase : std::uint8_t { Words, Upper };
inline constexpr std::size_t kGrepRespellMinWord  = 4;     // `id`, `ok`, `x_y`: no trigram run, and a 3-letter respelling is noise
inline constexpr std::size_t kGrepRespellMaxBytes = 128;   // grepRespellRegex's bound: longer is a pasted line, not a name

// `text` as regex literal bytes, onto `re`.
inline void appendRespellLiteral( std::string& re, std::string_view text )
{
    for( const char c : text )
    {
        re += std::string_view( "\\^$.|?*+()[]{}/" ).find( c ) != std::string_view::npos ? "\\" : "";
        re += c;
    }
}

// One word of the pattern in `spelling`: Words = first letter in either case, the rest lower case; Upper = all capitals.
inline void appendRespellWord( std::string& re, std::string_view word, GrepRespellCase spelling )
{
    for( std::size_t k = 0; k < word.size(); ++k )
    {
        const char c = word[ k ];
        if( !strkern::isAsciiAlpha( c ) || spelling == GrepRespellCase::Upper )
        {
            re += strkern::isAsciiAlpha( c ) ? static_cast<char>( c & ~0x20 ) : c;
            continue;
        }
        const char lower = static_cast<char>( c | 0x20 );
        re += k == 0 ? std::string{ '[', lower, static_cast<char>( c & ~0x20 ), ']' } : std::string( 1, lower );
    }
}

// The bytes between two words (`first`: before the first word). Separator-only (or a bare camelCase hump) → any one separator or
// none; other punctuation stays literal with an optional `_`/`-` on each side (`self.degraded` finds `self._degraded`).
inline void appendRespellGap( std::string& re, std::string_view gap, bool first )
{
    constexpr std::string_view kSep     = "[-_ ]?";
    constexpr std::string_view kSepNear = "[-_]?";
    if( first )
    {
        appendRespellLiteral( re, gap );
        re += gap.empty() ? std::string_view() : kSepNear;
        return;
    }
    if( std::ranges::all_of( gap, []( char c ) { return c == '_' || c == '-' || c == ' '; } ) )
    {
        re += kSep;
        return;
    }
    re += kSepNear;
    appendRespellLiteral( re, gap );
    re += kSepNear;
}

inline std::string grepRespellRegex( std::string_view pat, GrepRespellCase spelling )
{
    if( pat.size() > kGrepRespellMaxBytes || !grepPatternMeta( pat ).empty() )
    {
        return {};
    }
    std::string re;
    std::size_t prevEnd     = std::string_view::npos;   // end of the previous word; npos before the first
    std::size_t longestWord = 0;
    forEachLexSubtoken( pat, [ & ]( std::size_t begin, std::size_t end )
    {
        const std::size_t gapBegin = prevEnd == std::string_view::npos ? 0 : prevEnd;
        appendRespellGap( re, pat.substr( gapBegin, begin - gapBegin ), prevEnd == std::string_view::npos );
        const std::string_view word = pat.substr( begin, end - begin );
        longestWord = std::max( longestWord, static_cast<std::size_t>( std::ranges::count_if( word, []( char c ) { return strkern::isAsciiAlpha( c ); } ) ) );
        appendRespellWord( re, word, spelling );
        prevEnd = end;
    } );
    if( longestWord < kGrepRespellMinWord )
    {
        return {};
    }
    if( prevEnd < pat.size() )
    {
        re += "[-_]?";
        appendRespellLiteral( re, pat.substr( prevEnd ) );
    }
    return regexCompileError( re ) ? std::string() : re;
}

// GREP-NEARMISS (3): the respelled= value — the distinct spellings the respelled reading matched on the rows it prints, most
// frequent first (ties: by the spelling's bytes, so a rename that reorders the rows moves nothing), at most kGrepRespelledShown,
// comma-separated. A spelling holding a comma or a quote is
// still one entry (the value is escaped where it is printed).
inline constexpr std::size_t kGrepRespelledShown = 3;   // respelled= names at most this many spellings (the literal_hits= clause says so)
inline std::string grepRespelledSpellings( const std::string& respellRegex, std::span<const std::string_view> lines )
{
    const RegexCompile compiled = compileGuardedRegex( respellRegex, kGrepRegexSyntax );
    if( compiled.refusal )
    {
        return {};
    }
    std::vector<std::pair<std::string, std::size_t>> seen;     // spelling, count — first-seen order
    std::unordered_map<std::string, std::size_t>     slotOf;   // spelling → its index in seen
    for( const std::string_view line : lines )
    {
        RegexCaptures captures;
        if( compiled.regex.search( line, captures ) != RegexVerdict::Hit || captures.empty() )
        {
            continue;
        }
        std::string spelling( captures[ 0 ].first, captures[ 0 ].second );
        const auto [ at, isNew ] = slotOf.try_emplace( spelling, seen.size() );
        if( isNew )
        {
            seen.emplace_back( std::move( spelling ), 0 );
        }
        ++seen[ at->second ].second;
    }
    std::ranges::sort( seen, []( const auto& a, const auto& b ) { return a.second != b.second ? a.second > b.second : a.first < b.first; } );
    std::string out;
    for( std::size_t k = 0; k < seen.size() && k < kGrepRespelledShown; ++k )
    {
        out += k == 0 ? "" : ",";
        out += seen[ k ].first;
    }
    return out;
}

// ─── R1b: the enclosing-symbol context rows (the 2026-08-12 usage mine) ───────────────────────────
//
// ONE row per DISTINCT enclosing symbol NAME on the served page, first-appearance order — shared by the
// CLI <enc> emitter and the MCP `grep` verb's `enclosing` array so the two cannot diverge (the
// grepCollect rule). callerCount is the DISTINCT-caller union across the name's defs on the page — the
// same counting unit the callers verb reports (its defs=N rows UNION every def's neighbours), so a
// grep answer and a follow-up `--callers` speak one number. Everything here reads data the index/graph
// already holds (in-edge CSR, Symbol::cx); no new analysis, bounded by the page's own row cap.
// Templated on the graph type only to keep this header free of a graph.h include.
struct GrepEncRow
{
    std::string         chain;         // the in= spelling (scope::name) the rows join on
    std::vector<NodeId> ids;           // every def of that name enclosing a hit on this page (ascending discovery order)
    std::uint32_t       callerCount = 0; // distinct 1-hop callers, unioned across ids (a FLOOR)
    std::uint32_t       defCount    = 0; // ids.size() — disclosed as defs= when > 1
    std::uint32_t       cx          = 0; // max cx across ids (the decl carries 0; the def carries the number)
};

// The ONE rule for which enclosing row may carry a freshness-pinned handle (the CLI's h= under --handles, the MCP grep
// twin's `handle`): exactly one editable definition. Returns that def's id, or kNoNode with `omitted` naming the reason in
// the vocabulary the CLI legend defines — "ambiguous" (the name grouped several definitions), "non-code" (a document/data
// section has no safe definition span). Minting itself stays with each surface (the CLI hashes the file it reads, the MCP
// index holds its own byte hash), so a handle that cannot be proven is that surface's "unreadable".
inline NodeId grepEncHandleCandidate( const IngestResult& ing, const GrepEncRow& row, const char*& omitted )
{
    omitted = nullptr;
    if( row.defCount != 1 || row.ids.size() != 1 )
    {
        omitted = "ambiguous";
        return kNoNode;
    }
    const NodeId id = row.ids.front();
    if( id >= ing.symbols.size() )
    {
        omitted = "ambiguous";   // not an indexed definition at all — nothing a handle could pin
        return kNoNode;
    }
    if( ing.symbols[id].kind == SymKind::Section )
    {
        omitted = "non-code";
        return kNoNode;
    }
    return id;
}

template<class GraphT>
inline std::vector<GrepEncRow> grepEnclosingRows( const IngestResult& ing, const GraphT& g, std::span<const GrepHit> hits )
{
    std::vector<GrepEncRow> rows;
    for( const GrepHit& h : hits )
    {
        if( h.enclosingId == kNoNode || h.enclosingId >= ing.symbols.size() || h.enclosing.empty() )
        {
            continue;
        }
        GrepEncRow* row = nullptr;
        for( GrepEncRow& r : rows )
        {
            if( r.chain == h.enclosing )
            {
                row = &r;
                break;
            }
        }
        if( row == nullptr )
        {
            rows.push_back( GrepEncRow{ h.enclosing, {}, 0, 0, 0 } );
            row = &rows.back();
        }
        if( std::find( row->ids.begin(), row->ids.end(), h.enclosingId ) == row->ids.end() )
        {
            row->ids.push_back( h.enclosingId );
        }
    }

    const auto*       inRowOffset = g.inEdges.rowOffsets();
    const auto*       inColIndex  = g.inEdges.colIndices();
    const std::size_t nodeCount   = g.wOutDeg.size();
    for( GrepEncRow& row : rows )
    {
        std::vector<NodeId> callerIds;
        for( const NodeId id : row.ids )
        {
            row.cx = std::max( row.cx, ing.symbols[id].cx );
            if( std::size_t( id ) >= nodeCount )
            {
                continue;
            }
            for( std::uint32_t k = inRowOffset[id]; k < inRowOffset[id + 1]; ++k )
            {
                callerIds.push_back( inColIndex[k] );
            }
        }
        rw::sortutil::sortUnique( callerIds );
        row.callerCount = std::uint32_t( callerIds.size() );
        row.defCount    = std::uint32_t( row.ids.size() );
    }
    return rows;
}

// ─── idea #5: ref= — where a callerless enclosing definition is registered ─────────────────────────
//
// A literal served from the string tier often sits in a TABLE ENTRY (`.name = "split-window"` inside
// `cmd_split_window_entry`), and a table entry has no caller edge: what makes it live is the one place that
// names it (`&cmd_split_window_entry` in `cmd_table[]`). The enc row already hands that grep over as
// floor_next=; this runs it for the answer: the first indexed site that names `name` as a whole word inside an
// enclosing symbol that is neither the definition itself nor another of the same name (an extern declaration), on a
// line after the one that declares that enclosing symbol (inside its body or initializer), in CODE (not a comment or string).
// Bounded: at most kGrepRefSitesScanned candidate sites are enriched. Returns {fileId, line}, or line 0 when none.
inline constexpr std::size_t kGrepRefSitesScanned = 64;

struct GrepRefSite
{
    std::uint32_t fileId = 0;
    std::uint32_t line   = 0;
};

inline bool grepIsWordAt( std::string_view text, std::size_t at, std::size_t len ) noexcept
{
    return ( at == 0 || !namesplit::isIdentChar( text[at - 1] ) ) && ( at + len >= text.size() || !namesplit::isIdentChar( text[at + len] ) );
}

inline GrepRefSite grepFirstRefSite( const IngestResult& ing, const std::string& name, NodeId defId, bool useMemo = true )
{
    EXPECTS( !name.empty(), "a ref is looked up for a named definition" );
    const GrepCollection              found = grepCollect( ing, name );
    const std::span<const GrepRawHit> cand  = std::span<const GrepRawHit>( found.raw ).first( std::min( found.raw.size(), kGrepRefSitesScanned ) );
    // Fix round 1 (rv-lean-trio item 3): only a CODE-tier occurrence is a registration. A comment (`/* unlike do_thing_entry,
    // this one is not registered */`) or a string naming the entry is prose, so the candidates are classified by the same span
    // parse the tier election uses (spanTiersOfFiles / spanTierAt), and an unclassified site — no grammar, unparsed — is
    // never claimed either: ref= absent is a floor, ref= present is a claim.
    std::vector<std::uint32_t> batchIndexOf( ing.files.size(), UINT32_MAX );
    std::vector<std::string>   tierPaths;
    for( const GrepRawHit& r : cand )
    {
        if( r.fileId < batchIndexOf.size() && batchIndexOf[r.fileId] == UINT32_MAX )
        {
            batchIndexOf[r.fileId] = std::uint32_t( tierPaths.size() );
            tierPaths.push_back( diskPath( ing, r.fileId ) );
        }
    }
    const SpanTierBatch batch  = spanTiersOfFiles( std::span<const std::string>( tierPaths ), useMemo );   // <= kGrepRefSitesScanned files: the bound
    const auto          isCode = [ & ]( const GrepRawHit& r ) -> bool
    {
        const std::uint32_t index = r.fileId < batchIndexOf.size() ? batchIndexOf[r.fileId] : UINT32_MAX;
        return index < batch.perFile.size() && batch.perFile[index].isParsed && spanTierAt( batch.perFile[index], r.byteOffset ) == SpanTier::Code;
    };
    const std::vector<GrepHit> sites = grepEnrich( ing, cand );
    ASSUME( sites.size() == cand.size(), "grepEnrich returns one row per raw hit, in order" );
    std::size_t occurrence = 0;   // which occurrence of `name` on its line raw hit i is (the scanner steps pos+1, as find does below)
    for( std::size_t i = 0; i < sites.size(); ++i )
    {
        const GrepHit& h = sites[i];
        occurrence = ( i > 0 && cand[i - 1].fileId == cand[i].fileId && cand[i - 1].line == cand[i].line ) ? occurrence + 1 : 0;
        if( h.enclosingId == kNoNode || h.enclosingId == defId || h.enclosingId >= ing.symbols.size()
            || ing.symbols[h.enclosingId].name == name || h.line <= ing.symbols[h.enclosingId].line || !isCode( cand[i] ) )
        {
            // the definition itself, file scope, a same-named declaration, a site on the line that DECLARES its enclosing
            // symbol (a prototype parsed as `enum cmd_retval`), or a comment/string/unclassified occurrence: none of them
            // is a body that registers it
            continue;
        }
        std::size_t at = h.text.find( name );
        for( std::size_t k = 0; k < occurrence && at != std::string::npos; ++k )
        {
            at = h.text.find( name, at + 1 );
        }
        if( at != std::string::npos && grepIsWordAt( h.text, at, name.size() ) )
        {
            return GrepRefSite{ h.fileId, h.line };   // a whole-word, code-tier occurrence (a cut line that lost it is skipped)
        }
    }
    return {};
}

// ─── R1a: the zero-hit follow-up (the 2026-08-12 usage mine) ──────────────────────────────────────
//
// A zero-hit --grep is the measured dead-end: the agent retries with another literal and never switches
// verb family. The answer stays an honest "none found" (hits="0" is a measurement, never softened), and
// BOTH emitters (the CLI --grep and the MCP `grep` verb — shared here so they cannot diverge, same rule
// as grepCollect) append two labeled SUGGESTIONS:
//   near — the nearest indexed symbol name, from didyoumean.h's ONE suggester (the same machinery every
//          SYM-taking verb's "not found" already uses; wiring a second, differently-tuned one is exactly
//          what that header warns against). Empty when nothing plausible is within its edit cutoff.
//   the --for fallback — offered only for WORD-LIKE patterns (identifier- or phrase-shaped), because that
//          is the grep→for conversion the mine shows never happens unprompted. A regex or a
//          punctuation-heavy pattern is neither a near-miss identifier nor a --for task, so it gets no
//          suggestion at all and the zero-hit answer stays byte-identical to the pre-R1a bytes.
struct GrepZeroHitSuggestions
{
    std::string near;            // nearest indexed symbol name; "" = no plausible near-miss
    bool        offerFor = false; // true = suggest re-asking the pattern as a --for/`for` task
};

// word-like: letters/digits/_/./:/-/space only, at least one letter, and short enough that pasting it
// into --for="…" reads as a task rather than a dumped blob. Deliberately conservative — a false negative
// costs one suggestion, a false positive suggests --for of line noise.
inline bool isGrepPatternWordLike( std::string_view pat )
{
    if( pat.empty() || pat.size() > 128 )
    {
        return false;
    }
    bool hasAlpha = false;
    for( const char c : pat )
    {
        const unsigned char u = static_cast<unsigned char>( c );
        if( strkern::isAsciiAlpha( u ) )
        {
            hasAlpha = true;
        }
        else if( !strkern::isAsciiDigit( u ) && c != '_' && c != ' ' && c != '.' && c != ':' && c != '-' )
        {
            return false;
        }
    }
    return hasAlpha;
}

inline GrepZeroHitSuggestions grepZeroHitSuggestions( const IngestResult& ing, const std::string& pat, bool regex )
{
    GrepZeroHitSuggestions out;
    if( regex || !isGrepPatternWordLike( pat ) )
    {
        return out; // out of scope by design — see the block comment above
    }
    out.near = didYouMean( ing, pat );
    if( out.near == pat )
    {
        out.near.clear(); // withDidYouMean's own guard: echoing the exact spelling back is not a suggestion
    }
    out.offerFor = true;
    return out;
}

}   // namespace rw
