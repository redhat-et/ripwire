#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include "infra/sortutil.h"   // sortUnique
#include "gitcmd.h"         // rw::gitCmd — every git child starts with --no-optional-locks -c core.fsmonitor=false
#include "gitstampstore.h"  // C1-STAMP: the stored answers to the small git questions a served --for asks
#include "gitcallmemo.h"    // QD-SPAWN-DIET: the HEAD facts a bare --quality-delta asks, once per process
#include <string_view>       // %.*s (precision, pointer) collapses to one view
#include <format>            // gitWalkCutSentence


// gitmine.h — git-history mining shared by the CLI (main.cpp) and the MCP server (mcp.h): shell-quoting,
// per-commit changed-file sets, and the co-change (logical-coupling) core. popen-based; no git library.

#include "model.h"
#include "infra/tablelookup.h"   // findSortedByField — the ownership table is ascending by fileId
#include "graph.h"               // resolveIncludeAdj — for the "surprising" (changes together, no transitive static dep) flag
#include "mention.h"             // mention_detail::baseNameOf — the SAME "basename of a path" primitive binstale.h/docdrift.h reuse
#include "lintrules.h"           // §A9.3: langOfPath / dependencyPairCapable — built on the SAME dependencyDialect set <health dep_files=> uses
#include "workspace.h"          // WorkspaceRoot — mineChurnPerFile's per-root merge (promoted from main.cpp, 2026-08-29 split)
#include "infra/profileScope.h"  // PROFILE_SCOPE self-profiling — gated by PROFILE_ENABLED (off unless -DRIPWIRE_PROFILE=ON)
#include "infra/Diagnostics.h"   // DISCLOSE — graceful-degrade on a bad/unresolvable --since value
#include "infra/platform.h"      // RW_LIFETIMEBOUND — gitPathOfEntry's parameters; owned here, not through profileScope.h
#include "infra/stdinline.h"     // readByteSafeLine — THE line reader (R4); no fixed buffer to split a long path on
#include "infra/jsonesc.h"       // A4-F27 residual: rw::shSingleQuote lives here (lightest shared header) —
                                 // gitmine.h no longer carries its own copy; see jsonesc.h for the dedup rationale

#include <algorithm>
#include <chrono>
#include <system_error>
#include <thread>
#include <cstring>
#include <array>        // popenTrimmed's 64 KB read block
#include <atomic>       // the join's once-per-process disclosure flags
#include <bit>          // std::popcount — the recurrence mask's set-bit count (Clio sub-windows)
#include <cctype>
#include <span>         // GitRawPathReader's per-blob groups
#include <tuple>        // GitRawPathReader's (blob, status, index) order
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>       // gitFileAuthors' per-file author maps, built on first touch
#include <optional>     // CoCouplingCache — the lazily-built StaticIncludeCoupling shared across probes
#include <mutex>        // gitRepoToplevel's per-directory memo — one rev-parse probe per root, not per miner
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <limits.h>    // PATH_MAX (hasEnclosingGitRepo realpath buffer)
#include "infra/pipefields.h"  // PipeFieldReader — the record walk's deadline- and silence-keeping read
#include "gitwalklog.h"         // GitWalkWatch — the slow-walk log and the terminal progress line (WALK-CLOCK-SILENCE)
#include "infra/os.h"  // rw::os::stat — the zero-popen .git walk-up pre-check; popen/pclose/realpath/localtime_r
#include "gitrootfacts.h"  // gitDiscoveryView — the .git walk-up (hasEnclosingGitRepo) and the toplevel memo's freshness key

namespace rw
{

// shSingleQuote (shell-escape a single-quoted arg) now lives in jsonesc.h — the canonical, lightest
// shared home for it (A4-F27 residual dedup with docparse::detail::shellQuote). It is defined directly
// in `namespace rw` there, so every existing `shSingleQuote(...)` call site in this file (and in
// main.cpp / prcontext.h / quality.h, which reach it transitively via this include) keeps working
// unqualified — same namespace, no `using` needed.

// ── time-window scope for the churn/co-change miners (--since=REV|DATE) ──────────────────────────

// The resolved form of a --since value: EITHER a revision boundary (git log <sha>.., the revision resolved to its
// commit — deterministic, used by the det-gate) OR a date passed straight through to `git log --since=DATE` (a git
// approxidate like "2 weeks ago" — NOT deterministic across wall-clock days, by construction; that
// is inherent to a relative-date window, not a bug here). `active=false` means "no scoping" — either
// the caller passed no --since at all, or the value didn't resolve to anything git accepts, in which
// case callers must fall back to their own default (all-history) window, unchanged from pre-flag
// behavior. Never crashes: an unresolvable value degrades to `active=false` + one stderr note.
struct SinceScope
{
    bool        active = false;   // false → caller uses its existing default window (degrade / no --since)
    bool        isRev  = true;    // true → `baselineSha` is the commit the window starts after; false → `sinceDate` is a git approxidate
    std::string sinceDate;        // e.g. "2 weeks ago" — used as `git log --since=<sinceDate>`
    // N4 (capture-audit verify-wave1 2026-09-04): the BASELINE COMMIT this value names — a revision is its own
    // sha, a date is the newest commit at or before it — EMPTY when the history never reaches it (a date before
    // the first commit). A window host walking a DATE never reads it: 1999.. is all of history and an honest
    // window. The baseline host (--slice compares against a commit) needs it, and the decision that it is missing
    // is made ONCE, in main.cpp beside the M8 validation, from this field — so a fifth consumer cannot resolve the
    // same value by a different rule (slicediff.h used to resolve it itself).
    // For a REVISION it is also the only spelling of the boundary git is ever handed (`git log <sha>..`, see
    // sinceLogArgs). A `revBoundary` beside it used to keep the caller's RAW string, and that is what reached git
    // log as a positional argv entry — shell-quoted, but git reads a leading '-' as an option whatever the quoting.
    // Nothing displayed it (window= and <since rev=> print cfg.since), so it is gone rather than left for a future
    // caller to hand git by mistake. Invariant: active && isRev ⇒ isBareCommitSha( baselineSha ).
    std::string baselineSha;
    // The DISCLOSE sink for a baseline git answered with something that is not a commit object name: the value is
    // DROPPED (never handed back to git), so a host that needs a baseline refuses and says why
    // (sinceNoBaselineRefusal names it), and a window host keeps its --since window. Absent ⇒ nothing was refused.
    bool        baselineRefused = false;
    enum class DisclosureWhy : std::uint8_t
    {
        BaselineNotObjectName,
    };
    void disclose( DisclosureWhy ) noexcept
    {
        baselineRefused = true;
        baselineSha.clear();
    }
};

// A --since value "looks like a date" only if EVERY alphabetic run in it is a date word (or an ISO
// designator) and the value carries a digit or at least one real date word. Deliberately a coarse
// allowlist, NOT a full approxidate re-implementation — git's parser is far more lenient than we need to
// replicate; the job is rejecting garbage before it silently becomes a window nobody asked for.
//
// §P0.5c tightened this. The old rule was "contains a digit OR contains a date word ANYWHERE", and its
// comment argued a false positive was safe. It is not: `notaref9z` contains a digit, so it sailed through
// as a date, git's approxidate turned it into some arbitrary timestamp, and --hotspots printed
// window="notaref9z" over a window nobody chose. Per-RUN matching rejects it (`notaref` is not a date
// word) while every real form still passes: "2 weeks ago", "5 days ago", "yesterday", "Jan 5, 2026",
// "2026-01-01", "2026-01-01T00:00:00Z" (t/z are the only single letters accepted, as ISO designators),
// "@1785219969". A value this rejects is one the caller must NOT silently scope by.
// Is a leading ISO-shaped calendar date REAL? `looksLikeDate` below is a SHAPE test — it accepts anything
// whose alphabetic runs are date words and which carries a digit — and a shape test cannot tell 2026-01-15
// from 2026-13-45. git's approxidate silently turns the impossible one into some timestamp, which
// --hotspots then stamped into window="2026-13-45" and reported as a legitimately empty window
// (commits="0", "not an error"). Month 13 and day 45 do not exist, so that is a caller error, not a
// measurement (M8, capture-audit 2026-09-04).
//
// Scope, deliberately narrow: ONLY a value that BEGINS with the numeric YYYY-MM[-DD] shape is range-checked.
// Everything else — "2 weeks ago", "yesterday", "Jan 5, 2026", "@1785219969" — is git's approxidate to
// parse, and re-implementing that grammar here is the mistake this file's header already warns against.
inline bool leadingIsoDateIsReal( std::string_view s )
{
    const auto digitsAt = []( std::string_view v, std::size_t at, std::size_t count ) -> bool
    {
        if( at + count > v.size() ) { return false; }
        for( std::size_t i = 0; i < count; ++i )
        {
            if( v[ at + i ] < '0' || v[ at + i ] > '9' ) { return false; }
        }
        return true;
    };
    const auto numberAt = []( std::string_view v, std::size_t at, std::size_t count ) -> int
    {
        int n = 0;
        for( std::size_t i = 0; i < count; ++i ) { n = n * 10 + ( v[ at + i ] - '0' ); }
        return n;
    };

    if( !digitsAt( s, 0, 4 ) || s.size() < 7 || s[4] != '-' || !digitsAt( s, 5, 2 ) )
    {
        return true;   // not the shape this check owns — leave the verdict to looksLikeDate + approxidate
    }
    const int year  = numberAt( s, 0, 4 );
    const int month = numberAt( s, 5, 2 );
    if( month < 1 || month > 12 )
    {
        return false;
    }
    if( s.size() < 10 || s[7] != '-' || !digitsAt( s, 8, 2 ) )
    {
        return true;   // YYYY-MM with no day half — the month check above is all there is to make
    }
    const bool leap   = ( year % 4 == 0 && year % 100 != 0 ) || year % 400 == 0;
    const int  inMonth[ 13 ] = { 0, 31, leap ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const int  day    = numberAt( s, 8, 2 );
    return day >= 1 && day <= inMonth[ month ];
}

inline bool looksLikeDate( std::string_view s )
{
    static constexpr const char* kWords[] = {
        "ago", "day", "week", "month", "year", "hour", "min", "sec", "fortnight",
        "yesterday", "today", "tomorrow", "now", "midnight", "noon", "last", "next", "am", "pm", "utc", "gmt",
        "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec",
        "mon", "tue", "wed", "thu", "fri", "sat", "sun"
    };

    std::string lower( s );
    for( char& c : lower )
    {
        c = char( std::tolower( static_cast<unsigned char>( c ) ) );
    }

    bool hasDigit = false, hasDateWord = false;
    for( char c : lower )
    {
        if( c >= '0' && c <= '9' )
        {
            hasDigit = true;
        }
    }

    // Every alphabetic RUN must be date-shaped; one non-date word (`notaref`, `not`) disqualifies the value.
    for( std::size_t runBegin = 0; runBegin < lower.size(); )
    {
        if( !std::isalpha( static_cast<unsigned char>( lower[ runBegin ] ) ) ) { ++runBegin; continue; }
        std::size_t runEnd = runBegin;
        while( runEnd < lower.size() && std::isalpha( static_cast<unsigned char>( lower[runEnd] ) ) )
        {
            ++runEnd;
        }
        const std::string_view run( lower.data() + runBegin, runEnd - runBegin );

        bool runIsDateShaped = false;
        if( run.size() == 1 )
        {
            runIsDateShaped = ( run[0] == 't' || run[0] == 'z' ); // ISO 8601 designators only
        }
        else
        {
            for( const char* w : kWords )
            {
                if( run.size() >= std::string_view( w ).size() && run.compare( 0, std::string_view( w ).size(), w ) == 0 )
                { runIsDateShaped = true;  hasDateWord = true;  break; }
            }
        }

        if( !runIsDateShaped )
        {
            return false;
        }
        runBegin = runEnd;
    }
    return ( hasDigit || hasDateWord ) && leadingIsoDateIsReal( s );
}

// N4: THE ONE no-baseline refusal — a --since that is a real window but names no commit at or before it, on a
// host that compares against a commit. Spelled here alone (sincecheck.sh's N4 source arm counts the files);
// main.cpp decides it beside the M8 validation, slicediff.h prints the same sentence on its own degrade path.
// 0.6.7: `shallowHint` is gitstamp::shallowRefHint's sentence (or "" on a full clone, byte-identical): on a depth-limited clone
// the commit at or before the window usually exists upstream and was simply not fetched, which "resolves to no commit" alone
// does not say. The hint is a parameter because gitstamp.h sits above this header; every host passes the one helper's answer.
inline std::string sinceNoBaselineRefusal( std::string_view value, const std::string& root, bool isBaselineRefused = false,
                                           std::string_view shallowHint = {} )
{
    return "ripwire: --since=" + std::string( value ) + ( isBaselineRefused ? " resolved to an answer from git that is not a commit object name in '"
                                                                             : " resolves to no commit in '" ) + root
         + "' — beside --slice it names the revision to compare this variable's def-use slice against "
           "(e.g. --since=HEAD~1, --since=<sha>, --since=\"2 weeks ago\")" + std::string( shallowHint );
}

// THE ONE unresolvable---since refusal, shared by every host (M8). Four verbs consume --since and the
// §P0.5c "a window nobody chose is not a measurement" fix landed on one of them; the other three either
// worded it themselves or did not refuse at all. Hosts print this; nobody re-words it.
// 0.6.7: on a shallow clone `--since=HEAD~3` IS a revision spelling that merely lies past the fetched history, so the host
// appends gitstamp::shallowRefHint's sentence (`shallowHint`; "" on a full clone keeps this refusal byte-identical).
inline std::string sinceUnresolvedRefusal( std::string_view value, std::string_view shallowHint = {} )
{
    std::string out = "ripwire: --since='";
    out += value;
    out += "' is neither a git revision nor a real calendar date — refusing rather than measuring under a window nobody chose "
           "(a revision: HEAD~20, v1.2.0, a sha; a date: 2026-01-01, '2 weeks ago', yesterday)";
    out += shallowHint;
    return out;
}

// popen a shell command and return its trimmed stdout ("" on any failure — never crashes). THE one copy of the
// popen-trim shape in the tool: the quality.h git one-liners, the doctor probes, crossref.h and binstale.h all
// reach it as quality::popenTrimmed (a using-declaration of this). It lives HERE — the lower header, which
// quality.h includes — because resolveSinceScope needed the same reader (N4, 2026-09-04) and a second copy in
// this file was a --quality-delta new-clone-of-reused-helper row. It reads the WHOLE stream in blocks and splits
// nothing: the answer is every byte the command wrote, then the trailing whitespace trim. That is byte-for-byte
// what the line reader it replaces produced (each line re-joined with the '\n' it consumed, an unterminated last
// line given one, which the trim then removes), with no fixed buffer to split a long path on (churnjoincheck's
// G3 arm) and no high byte ever sign-changed — but one fread per 64 KB instead of one locked fgetc per byte. The
// per-byte read was 55% of a --whereis on a 137-branch checkout (one `git ls-tree -r` per branch, cli-floor
// 2026-10-08), and every git one-liner in the tool reads through here.
inline std::string popenTrimmedChild( const std::string& cmd )
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: popenTrimmed (one shell + git child, block read)" );
    std::FILE* pipe = os::popen( cmd.c_str(), "r" );
    if( !pipe )
    {
        return {};
    }
    std::string                  out;
    std::array<char, 64 * 1024> block;
    for( std::size_t got = std::fread( block.data(), 1, block.size(), pipe ); got > 0; got = std::fread( block.data(), 1, block.size(), pipe ) )
    {
        ASSUME( got <= block.size(), "fread returns at most the count it was asked for" );
        out.append( block.data(), got );
    }
    os::pclose( pipe );
    while( !out.empty() && ( out.back() == '\n' || out.back() == '\r' || out.back() == ' ' ) )
    {
        out.pop_back();
    }
    return out;
}

inline bool isBareCommitSha( std::string_view s ) noexcept;   // defined below: THE object-name gate

// QD-SPAWN-DIET: a question the armed one-shot bare --quality-delta already asked is answered from gitcallmemo.h's table
// (unarmed — every other run — this is popenTrimmedChild).
inline std::string popenTrimmed( const std::string& cmd )
{
    if( std::optional<std::string> known = gitcallmemo::answer( cmd, popenTrimmedChild, isBareCommitSha ) )
    {
        return std::move( *known );
    }
    return popenTrimmedChild( cmd );
}

// ─── r27 (Lane C routing) — the OBJECT-NAME gate on every token that reaches a git argv ────────────────
//
// `shSingleQuote` stops SHELL injection, but the token still arrives as its own argv ENTRY, and git reads a
// leading `-` as an OPTION. Lane C's P0.1 defect is the proof this matters: `--pr-context=--output=FILE`
// reached `git diff` as an option and TRUNCATED a file outside the repo, exit 0. The durable defense is not
// quoting — it is refusing anything that is not a bare object name.
//
// A commit sha is 40 (SHA-1) or 64 (SHA-256) lowercase hex and NOTHING else: it cannot begin with `-`, cannot
// contain a path separator, and cannot spell an option. Checking that SHAPE is a complete defense on its own
// and needs no subprocess, so it is applied at both ends — at the trust boundary where an untrusted value is
// READ (quality.h's readBaselineHeadSha, whose input is a COMMITTED, therefore clone-attacker-influenceable
// sidecar) and again at the SINK (quality.h's gitIsAncestor), because a future caller will not remember the
// boundary. crossref::isBlobSha delegates here: an object name is an object name, blob or commit.
//
// This pair lived in quality.h until 2026-09-10 and moved down when resolveSinceScope needed it (the same move
// popenTrimmed made); quality.h's using-declarations keep every quality::isBareCommitSha / gitResolveCommitSha
// call site spelled as it was.
inline bool isBareCommitSha( std::string_view s ) noexcept
{
    if( s.size() != 40 && s.size() != 64 )
    {
        return false;
    }
    for( char c : s )
    {
        if( !std::isxdigit( static_cast<unsigned char>( c ) ) )
        {
            return false;
        }
    }
    return true;
}

// Resolve `ref` to a concrete commit sha, or "" if it does not resolve to one. Belt AND braces: the ref is
// refused outright if it could be read as an option, and the ANSWER must itself be a bare object name — a
// `rev-parse` that echoes something else (a path, an error, a multi-line answer, or the `^<sha>` that
// `rev-parse --verify` prints for `^REF`) is not trusted. Callers that hand a token to git should hand THIS
// result, never the caller's own string.
inline std::string gitResolveCommitSha( const std::string& root, const std::string& ref )
{
    if( ref.empty() || ref[0] == '-' )
    {
        return {};
    }
    const std::string out = popenTrimmed( gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root )
                                          + " rev-parse --verify --quiet " + shSingleQuote( ref + "^{commit}" ) + " 2>/dev/null" );
    return isBareCommitSha( out ) ? out : std::string{};
}

// Resolve a raw --since=VALUE into a SinceScope. A value beginning with '-' is refused before any git call — git
// reads a leading '-' as an OPTION whatever the quoting, and no ref name can begin with one. Otherwise VALUE is
// tried as a revision first, through gitResolveCommitSha (`rev-parse --verify --quiet VALUE^{commit}` — the peel
// rejects anything that isn't a committish, and an answer that is not a bare sha is not trusted); a hit is
// unambiguous and deterministic, so it wins, and its sha — never VALUE — is what git log is handed (sinceLogArgs).
// Otherwise, if VALUE passes the coarse looksLikeDate() gate, pass it through verbatim as a `--since=DATE` (git's
// own approxidate does the real parsing — relative forms are inherently wall-clock-relative, which is expected
// and documented, not a determinism bug). Anything else (no git / not a repo / VALUE is neither a resolvable rev
// nor date-shaped) returns `active=false`, which main.cpp refuses once for every host — so a bad --since can
// never crash or silently scope to zero commits without explanation.
inline SinceScope resolveSinceScope( const std::string& root, std::string_view value )
{
    SinceScope scope;
    if( value.empty() )
    {
        return scope; // no --since given → inactive, caller uses its default
    }

    const std::string val( value );

    // 0) option-shaped → refused before EITHER step below can hand it to git. The revision step alone would not
    //    cover it: `-17 days ago` passes looksLikeDate, and reached `git rev-list --before=` and `git log --since=`
    //    at exit 0 under window="-17 days ago". Inactive is main.cpp's unresolvable-value refusal, exactly as for
    //    any other value that names nothing (sincecheck.sh S3).
    if( val[0] == '-' )
    {
        return scope;   // active=false
    }

    // 1) try as a revision boundary — deterministic, preferred when it resolves. The peeled sha IS the baseline
    //    (N4) and the boundary git log is handed. Resolved by THE shared resolver, so `^HEAD~3` — which
    //    `rev-parse --verify` answers with `^<sha>` at rc 0 — is not a revision here (sincecheck.sh S4).
    {
        const std::string sha = gitResolveCommitSha( root, val );
        if( !sha.empty() )
        {
            scope.active      = true;
            scope.isRev       = true;
            scope.baselineSha = sha;
            return scope;
        }
    }

    // 2) not a resolvable rev — try as a date (git's approxidate), gated by looksLikeDate() to catch
    // obvious garbage before it silently becomes a 0-commit window. N4: the newest commit at or before the
    // date is the baseline a commit-comparing host needs — empty when the history never reaches the date
    // (the same `rev-list -1 --before` slicediff.h used to run itself).
    if( looksLikeDate( val ) )
    {
        scope.active      = true;
        scope.isRev       = false;
        scope.sinceDate   = val;
        scope.baselineSha = popenTrimmed( gitCmd( " -C " ) + shSingleQuote( root ) + " rev-list -1 --before=" + shSingleQuote( val ) + " HEAD 2>/dev/null" );
        // git's OUTPUT is external input, and this sha goes straight back to git (--slice's `git show <sha>:path`).
        // Empty is the honest "history never reaches the date"; anything else must be a bare object name.
        if( !VALIDATE( scope.baselineSha.empty() || isBareCommitSha( scope.baselineSha ) ) )
        {
            DISCLOSE( scope, SinceScope::DisclosureWhy::BaselineNotObjectName,
                      "resolveSinceScope: rev-list answered a date's baseline with something that is not an object name — dropped" );
        }
        return scope;
    }

    // 3) neither. SILENT here, and both the alert and the stderr note that used to live on this line are
    // gone (M8 / lens 6 F7b). An unresolvable --since is refused by the caller now — main.cpp validates the
    // flag once, before any verb runs — so this path printed a "[math degraded] … ignoring it" alert and an
    // "ignoring it; the verb's own default window applies" note immediately ahead of the host's "refusing
    // rather than…". Three lines, and only the third was true. `active=false` remains the return contract
    // (sinceLogArgs then yields the caller's own fallback window verbatim), which is what keeps every
    // no---since call site byte-identical.
    return scope;   // active=false
}

// Build the `git log` window arguments for a SinceScope: either a `<sha>..` revision-range prefix (REV
// form — deterministic) or a `--since=DATE ` flag (date form — wall-clock-relative by construction).
// `inactive` (scope.active==false) returns the caller-supplied fallback window verbatim, so every call
// site's pre-flag behavior is reproduced byte-for-byte when --since is absent or unresolvable.
inline std::string sinceLogArgs( const SinceScope& scope, const char* fallbackSince )
{
    if( !scope.active )
    {
        return "--since=" + shSingleQuote( fallbackSince ) + " ";
    }
    if( scope.isRev )
    {
        // The RESOLVED commit, never the caller's string: this is a positional argv entry, and a bare sha cannot
        // begin with '-', so it can only ever be read as a revision range (sincecheck.sh S2). resolveSinceScope is
        // the one producer of an active REV scope and stores nothing but a bare sha there.
        //
        // CHECKED, not asserted, and this is the one site here where that distinction is load-bearing: the value
        // originates OUTSIDE this process (a --since argument, or git's own output), so an ASSUME would hand the
        // optimizer the promise that external data is well formed — and under NDEBUG that promise is all that
        // would be left of the check. A malformed baseline degrades to the caller's own fallback window, which is
        // exactly what an inactive scope yields, rather than reaching `git log` as a positional argument.
        // FIX ROUND 2: that check moved to the one PRODUCER, where the value crosses from git into this process —
        // resolveSinceScope's revision step stores only gitResolveCommitSha's answer, which returns a bare sha or
        // nothing (VALIDATEd there), and its date step VALIDATEs its own rev-list answer and discloses a refusal into
        // the scope. So an active REV scope reaching here with anything else is a caller that built a SinceScope by
        // hand: a DASSERT catches that in debug (a checked call, not an optimizer promise — selfcheckcheck arm C), and there
        // is no silent fallback window left for window= to misreport.
        DASSERT( isBareCommitSha( scope.baselineSha ), "an active REV scope carries the bare sha resolveSinceScope validated" );
        return shSingleQuote( scope.baselineSha + ".." ) + " ";   // positional rev-range, not a --since flag
    }
    return "--since=" + shSingleQuote( scope.sinceDate ) + " ";
}

// ── how a MERGE commit is diffed, for EVERY `--name-only` history walk in this file ──────────────────────
//
// `git log --name-only` prints NO paths at all for a merge commit: with no --diff-merges mode selected, git
// shows a merge's header and nothing else. So a file whose only history is a merge commit — content the merge
// ITSELF introduced (an "evil merge": a conflict resolved by writing something neither parent had, or a file
// added while resolving) — has zero history lines anywhere in the stream. It read churn=0, it was missing from
// --owners entirely, and NOTHING disclosed it: a measured-looking zero, which is the one shape this file's
// whole disclosure apparatus exists to prevent. Measured on the ripwire repo before this fix: 2 of 1028
// tracked paths had no --owners row at all while
// being ordinary, present, tracked files.
//
// `-c` (combined diff) lists, for a merge, exactly the files that differ from EVERY parent — precisely "what
// this merge itself did", and nothing else. The alternatives were MEASURED, not weighed by taste, on a fixture
// whose per-file truth is known by reading its history (test/mergechurncheck.sh builds it) and on this repo:
//
//   variant                      branchfile.cpp   mergeonly.cpp   shared.cpp   ripwire-repo path-lines
//                                (truth: 3)       (truth: 1)      (truth: 4)   (this file's own history)
//   ------------------------------------------------------------------------------------------------------
//   no flag (the defect)         3  ok            0  MISSING      3  MISSING   3618  — 1026 paths
//   -m                           4  DOUBLE        2  DOUBLE       5  DOUBLE    7026  (+94%)
//   --diff-merges=first-parent   4  DOUBLE        1  ok           4  ok        4811  (+33%)
//   --first-parent               1  LOST          1  ok           3  MISSING   3289  (-9%, 3 paths LOST)
//   -c  (this)                   3  ok            1  ok           4  ok        3817  (+5.5%) — 1028 paths
//
// Bare `-m` diffs the merge against EACH parent in turn, so every merged branch commit's work is counted a
// second time inside the merge; `--diff-merges=first-parent` does the same for the first parent's side;
// `--first-parent` stops walking branch commits altogether and DEFLATES them (and lost 3 paths outright here).
// Only `-c` recovers the merge's own content while leaving ordinary merged work at its true count: on this
// repo 43 of 1028 paths moved, ALL upward, none downward, and 2 appeared for the first time.
//
// Cost: 0.103 s → 0.148 s for the whole-history walk on this repo (1133 commits, 133 merges) — one popen,
// and the expensive walk is memoized (quality::gitRawCommitStreamCached; its cache SCHEME is bumped with
// this change, since a warm blob written by a merge-blind binary would otherwise keep serving the old stream).
//
// `-c` after `log` is git log's combined-diff option; it is NOT the `git -c core.quotepath=false` config
// override that opens every command here. Spelled as this one constant so the five walks cannot drift, and
// deliberately as `-c` rather than `--diff-merges=combined`: the long form arrived in git 2.31, and an
// unknown option would make `git log` fail outright, turning every churn number into a silent zero — exactly
// the failure this change exists to remove. `-c` has been git log's spelling since 1.5.
//
// What is STILL not mined, stated where the reader meets the flag: a merge that resolves a conflict by taking
// one parent's version verbatim adds nothing here (correct — the merge authored nothing for that file), and
// `git log` still walks only what is reachable from HEAD. gitoracle.h's removed-line pickaxe keeps its
// deliberate `--no-merges` — it asks a different question (which commit DELETED a name) and is unaffected.
inline constexpr const char* kMergeDiffArgs = "-c ";

// ── the git-history path → indexed-file join (shared by the churn / co-change / author / mask miners) ──
//
// THE INDEX, and there is only one kind: the git path each ingested file WOULD be spelled as, mapped to its
// fileId. A `git log --name-only` path is always relative to the repo TOPLEVEL; an ingested path is relative
// to the crawl root and wears whatever spelling the user passed. The difference between those two anchors is
// an OFFSET, and an offset is DERIVABLE once per root (GitPathOffset) — so the join is an exact string
// equality on a hash key, not a search.
//
// §H6 / F4 — why there is no fuzzy fallback any more. This used to be a basename index
// (basename → [(indexed path, fileId)]) plus a "which candidate leaves the least prefix unexplained?"
// tie-break, refusing only on an exact byte TIE. A tie is not the failure condition; an ABSENT better
// candidate is. When the file a git path really names is deleted / excluded / never ingested, its basename
// can still have exactly ONE surviving candidate — no tie — so the dead path's commit count was written onto
// that survivor with full confidence and no disclosure (measured: root `zeta.cpp` 5 edits + a delete,
// `a/zeta.cpp` 1 commit dated 2019, `--hotspots` → `ranked="1" ./a/zeta.cpp churn="6"`, empty stderr).
// Deriving the offset deletes the guess, and deleting the guess deletes the whole class: a git path that does
// not spell an indexed file's own repo-relative path binds to NOTHING.
using GitPathIndex = HashMap<std::string, std::uint32_t>;   // repo-relative git path → fileId (UINT32_MAX ⇒ refused, see gitPathIndexOfFiles)

// git C-quotes a path (wraps it in double quotes with backslash escapes) whenever it contains a byte git
// considers "unusual" — a double-quote, backslash, tab, newline, or other control byte — and it does so
// EVEN with core.quotepath=false (that flag only suppresses the octal-escaping of high-bit/UTF-8 bytes, it
// does NOT stop the quoting of control/quote/backslash bytes; verified). A quoted field starts and ends
// with '"'. Undo it: if `raw` is C-quoted, strip the enclosing quotes and decode \" \\ \a \b \f \n \r \t \v
// and \NNN (1–3 octal digits) back to raw bytes; otherwise return `raw` unchanged. Without this, such files
// never suffix-match an ingested path and silently drop from co-change / churn / ownership / diff masks
// (A4-F13). Shared here so every git-output resolver (co-change, churn, ownership, and prcontext's numstat
// mask, which includes this header) unquotes identically.
inline std::string gitUnquotePath( const std::string& raw )
{
    if( raw.size() < 2 || raw.front() != '"' || raw.back() != '"' )
    {
        return raw; // not C-quoted → verbatim
    }

    std::string out;
    out.reserve( raw.size() );
    const std::size_t contentEnd = raw.size() - 1;   // index of the closing quote — content is [1, contentEnd)
    for( std::size_t i = 1; i < contentEnd; ++i )
    {
        const char c = raw[i];
        if( c != '\\' ) { out += c; continue; }
        if( i + 1 >= contentEnd )
        {
            break; // trailing lone backslash (malformed) — drop it
        }
        const char e = raw[ ++i ];

        switch( e )
        {
            case 'a': out += '\a'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'v': out += '\v'; break;
            case '"': out += '"';  break;
            case '\\': out += '\\'; break;
            default:
                if( e >= '0' && e <= '7' )            // \NNN octal escape (1–3 digits)
                {
                    int val = e - '0';
                    for( int k = 0; k < 2 && i + 1 < contentEnd && raw[ i + 1 ] >= '0' && raw[ i + 1 ] <= '7'; ++k )
                    {
                        val = val * 8 + ( raw[ ++i ] - '0' );
                    }
                    out += char( val );
                }
                else
                {
                    out += e; // unknown escape — keep the char literally
                }
                break;
        }
    }
    return out;
}

// Does `indexedPath` END with `gitRelPath` on a directory boundary (off==0 or the preceding byte is '/')?
// A plain suffix isn't enough — "bar.cpp" must not match "foobar.cpp". Pure, allocation-free.
inline bool isBoundarySuffix( std::string_view indexedPath, std::string_view gitRelPath ) noexcept
{
    if( indexedPath.size() < gitRelPath.size() )
    {
        return false;
    }
    const std::size_t off = indexedPath.size() - gitRelPath.size();
    return indexedPath.compare( off, gitRelPath.size(), gitRelPath ) == 0 && ( off == 0 || indexedPath[ off - 1 ] == '/' );
}

// ONE normalisation, applied to BOTH sides of the join before any byte comparison, and the only latitude the
// join has. Two rewrites, in ONE pass so there is no second place to keep in step:
//   * every `/./` seam collapses — workspace.h spelled a merged-root file `<label>/./<rel>` this way through
//     §P8.7 (2026-07-28; the `./` made a single-root id an exact suffix of the workspace id). M12
//     (capture-audit-2026-09-04) dropped that seam — workspace.h now spells plain `<label>/<rel>` — so this
//     rewrite is a LEGACY no-op on today's labeled spelling, kept rather than removed because it is still
//     correct (harmless) on any `/./` a path genuinely contains for an unrelated reason (a `..`-normalized
//     symlink target, say) and removing a working normalization on a hunch is not this round's job;
//   * a LEADING `./` is dropped, repeatedly — the INGEST-stored spelling `ripwire .` produces still carries
//     it (`./<rel>`; only the display-time emitters strip it, via rootRelativeUri) and git never does.
// The seam test goes first so `/./x` collapses to `/x` rather than losing its leading slash.
// Deliberately NOT case folding: this filesystem is case-insensitive, so a git path differing from an indexed
// path only in case means the committed spelling has DRIFTED from the on-disk spelling. That is a fact worth
// noticing, never a licence to bind — such a path resolves to nothing, like any other path naming no indexed
// file.
// G2 — the ONE thing normalizeJoinPath cannot equalise, named where the reader meets it: UNICODE
// NORMALIZATION. A filename created with a decomposed accent ("e" + U+0301) stays decomposed (NFD) on this
// filesystem, while git stores and prints the composed form (NFC) — `core.precomposeunicode` is ON by default
// on macOS. Those are DIFFERENT byte strings, and this join is byte-exact, so such a file is indexed, is
// never ranked by --hotspots, is missing from --owners' count, and every number about it reads as a measured
// zero. That is a SILENT TOTAL LOSS of one file's history, and it is not any of the five states the comment
// below rules deliberately silent (deleted / excluded / outside-root / renamed / case-drift).
//
// Composing NFD→NFC needs the Unicode decomposition tables, which this binary deliberately does not carry
// (zero dependencies, no ICU), so the class is DISCLOSED rather than fixed — see noteDecomposedIndexedFiles.
// Detection needs no tables: an NFD name is exactly a name that CONTAINS A COMBINING MARK, and the combining
// blocks are a handful of ranges. Confirmation needs no tables either — git is asked how IT spells the file,
// and the two spellings are compared as bytes (see confirmGitSpellingDiffers).
struct CodepointRange { std::uint32_t lo; std::uint32_t hi; };

// The combining/conjoining blocks a decomposed filename can be built from. Covers Latin/Greek/Cyrillic
// (U+0300..036F and the three supplements), the symbol marks, the half marks, Japanese voiced-sound marks,
// and the Hangul conjoining jamo Korean NFD decomposes into. A table, not a switch (house style).
inline constexpr CodepointRange kCombiningMarkRanges[] = {
    { 0x0300, 0x036F },   // Combining Diacritical Marks — the Latin NFD workhorse
    { 0x0483, 0x0489 },   // Cyrillic combining
    { 0x0591, 0x05BD },   // Hebrew points
    { 0x064B, 0x065F },   // Arabic marks
    { 0x093C, 0x094D },   // Devanagari signs/virama
    { 0x1100, 0x11FF },   // Hangul Jamo (conjoining) — Korean NFD
    { 0x1AB0, 0x1AFF },   // Combining Diacritical Marks Extended
    { 0x1DC0, 0x1DFF },   // Combining Diacritical Marks Supplement
    { 0x20D0, 0x20F0 },   // Combining Marks for Symbols
    { 0x3099, 0x309A },   // Japanese combining voiced/semi-voiced sound marks
    { 0xFE20, 0xFE2F },   // Combining Half Marks
};

// Does this UTF-8 path contain a combining mark, i.e. is it (at least partly) DECOMPOSED? Pure, allocation-
// free, and tolerant of invalid UTF-8 (a malformed byte is skipped, never read past the end) — a filename is
// arbitrary bytes and this must never be the thing that crashes on one.
inline bool hasCombiningMark( std::string_view path ) noexcept
{
    for( std::size_t i = 0; i < path.size(); )
    {
        const unsigned char b0 = static_cast<unsigned char>( path[i] );
        std::uint32_t       cp = 0;
        std::size_t         len = 1;

        if     ( b0 < 0x80 )                        { ++i; continue; }                       // ASCII can never be a mark
        else if( ( b0 & 0xE0 ) == 0xC0 ) { cp = b0 & 0x1Fu; len = 2; }
        else if( ( b0 & 0xF0 ) == 0xE0 ) { cp = b0 & 0x0Fu; len = 3; }
        else if( ( b0 & 0xF8 ) == 0xF0 ) { cp = b0 & 0x07u; len = 4; }
        else                                        { ++i; continue; }                       // stray continuation byte

        if( i + len > path.size() )
        {
            break;
        }
        bool isWellFormed = true;
        for( std::size_t k = 1; k < len; ++k )
        {
            const unsigned char bk = static_cast<unsigned char>( path[ i + k ] );
            if( ( bk & 0xC0 ) != 0x80 ) { isWellFormed = false; break; }
            cp = ( cp << 6 ) | ( bk & 0x3Fu );
        }
        if( !isWellFormed ) { ++i; continue; }

        for( const CodepointRange& r : kCombiningMarkRanges )
        {
            if( cp >= r.lo && cp <= r.hi )
            {
                return true;
            }
        }
        i += len;
    }
    return false;
}

inline std::string normalizeJoinPath( std::string_view path )
{
    std::string out;
    out.reserve( path.size() );
    for( std::size_t i = 0; i < path.size(); )
    {
        if( path.substr( i, 3 ) == "/./" )                      { out.push_back( '/' );      i += 3; continue; }
        if( out.empty() && path.substr( i, 2 ) == "./" )        {                            i += 2; continue; }
        out.push_back( path[i] );  ++i;
    }
    return out;
}

// Run a git command and hand back its stdout LINES with the CR/LF tail stripped and blank lines dropped —
// the read half every `--name-only`-shaped probe here spells identically. `isStarted` false ⇒ popen refused
// (no shell / no git); `status` is pclose's, so a caller can still tell "git ran and said nothing" from "git
// failed", which the two main.cpp probes decide differently. Extracted when the §H6 fix made those two
// probes' tails one shared call each and left this loop as the only thing they still cloned (216 tokens, and
// --quality-delta flagged it: the boilerplate had been duplicated all along, the fix merely exposed it).
struct GitCommandLines
{
    std::vector<std::string> lines;
    bool                     isStarted = false;
    int                      status    = 0;
    bool                     abandoned = false;   // the read stopped early (abandonGitWalks): lines is a prefix, never an answer
    bool                     timedOut  = false;   // gitCommandLinesBy only: the read outlived its deadline; lines is empty, never an answer
};

// A git walk this run no longer needs: --for / --metrics / --exemplar start the 18-month history walk beside the ingest
// (main.cpp startHistoryWalks), and a memory-guard refusal used to join that walk's future before exiting — the refusal
// line was on stderr, the exit code waited for the end of the log (CodeRabbit on #383, main.cpp:3721). Set once,
// process-wide, only on an exit path: the walk's reader (gitLogNameOnlyRaw, the `--name-only` stream that IS the 431 ms
// walk) and the shared line reader (gitCommandLines) stop at their next line and pclose, git gets SIGPIPE on its next
// write, and the join ends there. A block reader (popenTrimmed: the walk's sha-list freshness probe, milliseconds on a
// real repository) runs to its end. A line reader that stopped early says so (`abandoned`), and the stream cache
// (quality.h gitRawCommitStreamCached) never writes a prefix. test/memguardcheck.sh (B21).
inline std::atomic<bool> gGitWalksAbandoned{ false };
inline void abandonGitWalks() noexcept { gGitWalksAbandoned.store( true, std::memory_order_relaxed ); }
inline bool gitWalksAbandoned() noexcept { return gGitWalksAbandoned.load( std::memory_order_relaxed ); }
// the walk readers' line read: false at the end of the stream, or as soon as the walks are abandoned (the lines read so
// far are then a prefix no caller serves or caches — both are guarded by the same flag)
inline bool readWalkLine( std::FILE* pipe, std::string& line ) { return !gitWalksAbandoned() && readByteSafeLine( pipe, line ); }

inline GitCommandLines gitCommandLines( const std::string& cmd )
{
    GitCommandLines out;
    std::FILE* pipe = os::popen( cmd.c_str(), "r" );
    if( !pipe )
    {
        return out;
    }
    out.isStarted = true;

    // R4's readByteSafeLine, not a `char line[4096]` + fgets — the rule for EVERY git-pipe reader in this file.
    // F6 found the claim applied at one of five readers; G3 found three MORE survivors after the fix that
    // recorded F6, in the same file in the same wave, so the claim is now re-derived the only way that works
    // (trap #10): by grepping this file for the OLD pattern's survivors, not the new one's adoptions.
    // As of G3 every hit for `fgets` / `char line[` / `char buf[` in this file is inside a COMMENT — there is
    // no such code left; every reader is this one, or gitCommandLines, which is this one. That is not a claim
    // to be trusted from here: churnjoincheck §9c re-derives it from the source on every run, because a
    // comment asserting a file-wide property is exactly what rotted twice.
    // It grows dynamically, so a path longer than the buffer arrives as
    // ONE line instead of two truncated ones, and it keeps an embedded NUL instead of ending the string there
    // (`std::string s( line )` on an fgets buffer stops at the first NUL). Under a fuzzy join a split tail
    // could bind to a real but WRONG file; under the exact join above it binds to nothing, so the residual cost
    // is a silently DROPPED commit rather than a fabricated one — still a number the reader would trust.
    // It leaves a trailing '\r' in place by contract, which is why the strip below still runs.
    std::string line;
    while( readWalkLine( pipe, line ) )
    {
        while( !line.empty() && ( line.back() == '\n' || line.back() == '\r' ) )
        {
            line.pop_back();
        }
        if( !line.empty() )
        {
            out.lines.push_back( line );
        }
    }
    out.abandoned = gitWalksAbandoned();   // the rest of the stream was never read; pclose ends the child at its next write
    out.status    = os::pclose( pipe );
    return out;
}

// C1-STAMP (gitstampstore.h): the line reader for the few questions a STAMP record may answer. `dir` is the directory the
// question is about, `isRecordable` judges git's answer, and only a well-formed success is ever recorded. Unless
// gitstampcache.h armed the table for this root — a one-shot --for — this is gitCommandLines( cmd ) and nothing else.
template <class IsRecordable>
inline GitCommandLines gitCommandLinesStamped( std::string_view dir, const std::string& cmd, IsRecordable&& isRecordable )
{
    if( std::optional<gitstampstore::Answer> hit = gitstampstore::lookup( dir, cmd ) )
    {
        GitCommandLines served;
        served.isStarted = true;
        served.status    = hit->status;
        served.lines     = std::move( hit->lines );
        return served;
    }
    GitCommandLines res = gitCommandLines( cmd );
    gitstampstore::offer( dir, cmd, res.isStarted && !res.abandoned && !res.timedOut && isRecordable( res ), res.status, res.lines );
    return res;
}

// ── the ONE git-log record frame (audit finding #4): every --name-only consumer reads through here ──
//
// The old frame was a LINE frame: `--format=tformat:__C__…` printed a marker LINE, and the five
// consumers below each re-derived it with their own test (exact match, rfind prefix, 5-byte prefix). A
// line marker is ambiguous three ways at once — a committed file named `__C__` IS the marker line, a
// file named `__C__x|<epoch>` prefix-matches it, and a filename containing '\n' splits into phantom
// records — and the ownership walk's `__C__%ae|%at` header let one forged name attribute every path
// after it to a forged author. `git log -z` closes all three: fields and paths are NUL-terminated and
// RAW (no C-quoting), and the marker is a WHOLE-FIELD sentinel a path can never spell.
//
// The pinned byte layout (specs/git-porcelain-framing/evidence/layout-pin.md; the prototype command
// that produced it is in the spec's Implementation Notes; re-pinned by test/gitframingcheck.sh):
//
//   \0 __C__ \0 <author-email> \0 <author-ts> \0 <committer-ts> [ \0 ] [ \n <path1> | <path1> ] \0 <path2> \0 …
//
// Every record opens with an empty field, then the marker, then its three metadata fields. A commit
// with paths follows the metadata with a '\n'-prefixed first path (git's separator); a path-less
// commit stops after its metadata. A MERGE follows with one MORE empty field — the prefix empty —
// and then BARE paths with no '\n', which is what a combined diff emits; a clean merge stops after
// its prefix empty. The next record's opening empty field is the record boundary. A field that ends
// at end-of-stream without its delimiter still counts; readNulSafeField returns it.
//
// The boundary rule, with ONE field of lookahead: an empty field ends the current record and opens
// the next iff the field after it is the marker (or the stream ends). Any other empty field is a
// merge prefix and is skipped — that is what keeps a merge's combined-diff files, the ones the first
// migration draft dropped, attached to the merge that introduced them. Under --name-only one collision
// was left, the same class the line frame had: a merge whose FIRST combined path was a file literally
// named `__C__` read as a pathless record, its prefix empty followed by the marker-spelled path. Under
// --raw (lane/history-honesty) the field after a merge's prefix empty is always a RAW field ("::<modes> <blobs> MM"),
// which cannot spell the marker, so that collision is closed and test/gitframingcheck.sh arm 3 pins it
// closed. Since that lane the metadata is five fields (%ae, N%an, T%(trailers), %at, %ct) and each change
// is a raw field and its path: `\n:<modes> <blobs> <status> \0 <path>` — see kGitLogRecordFormat.
struct GitLogRecord
{
    std::string              authorEmail;
    std::int64_t             authorTs    = 0;
    std::int64_t             committerTs = 0;
    std::vector<std::string> paths;
    bool                     botAuthor     = false;   // isBotAuthor( %an, %ae ) — see WHOSE HISTORY below
    bool                     agentCoAuthor = false;   // a Co-Authored-By trailer names a coding agent
};

// ── WHOSE HISTORY, AND WHAT A MOVE IS (lane/history-honesty) ────────────────────────────────────────────────
//
// BOTS. MSR'26 (arXiv:2602.13170, 91 repos): automated accounts made 74% of hotspot edits. A dependency bot that
// rewrites a lockfile fifty times is not where maintenance hurts, yet it made that file the top hotspot, the top
// --rank-by=churn prior and the strongest co-change pair. So every SIGNAL walk (churn, decayed churn, short-horizon
// churn, co-change) reads a bot-authored commit as touching nothing, and the answer says how many it left out
// (bots_skipped=). --include-bots restores them. The ownership walk (--owners) is a RAW walk and is not filtered.
// A bot is an author whose name or email local part ends in `[bot]` (every GitHub App), or one of the few
// automation accounts that commit without that suffix (kBotAuthorEmails / kBotAuthorNames). The list is short on
// purpose: a self-hosted bot under a person-shaped identity is counted as a person, so bots_skipped= is a floor.
//
// AGENTS. A commit whose Co-Authored-By trailer names a coding agent (kAgentCoAuthorMarks) is a person's commit
// written with an agent. It is KEPT — the person owns it — and counted (agent_commits=), never silently mixed in.
//
// MOVES. An exact move is a delete and an add of the SAME blob in one commit. The walk reads each change's blob ids (--raw, the
// ids the tree diff already holds, so no blob is ever read and a blobless clone walks it as before) and the reader pairs them
// (GitRawPathReader). In a signal walk an exact move is no churn event and no co-change, and the file's older history is
// FOLLOWED to its new path: walking newest-first, a move old->new maps every older record of `old` onto the file's current
// path (renames=). A rename with an edit is still a delete and an add, as before. A block of lines moved inside one file, or between two, is one edit of each file it
// touches: churn counts commits per file, not lines, so there is no line to double-count (2611.10530's line-life
// question has no line here to answer it with).
enum class GitHistoryUse : std::uint8_t
{
    Signals,   // churn / decayed churn / short-horizon churn / co-change: the bot policy and move following apply
    Raw,       // ownership: every author, and an exact move lists both of its paths (the pre-lane --no-renames shape)
};

// What one signal walk left out or followed. Every count is commits (renames: exact file moves) the walk READ.
struct GitHistoryCensus
{
    std::uint32_t botCommits   = 0;   // bot-authored commits that changed at least one path: skipped, or kept under --include-bots
    std::uint32_t agentCommits = 0;   // kept, non-bot commits with an agent Co-Authored-By trailer that changed at least one path
    std::uint32_t exactMoves   = 0;   // exact file moves (R100), each one path pair
};

// The process's bot policy: false (the default) skips bot commits in every signal walk; --include-bots sets it once,
// from main(), before any walk starts. Read by the reader and by the qchurn cache key (quality.h).
inline std::atomic<bool> gGitIncludeBots{ false };
inline bool gitIncludeBots() noexcept { return gGitIncludeBots.load( std::memory_order_relaxed ); }
// The qchurn key's spelling of the policy (quality.h gitRawCommitStreamCached): one blob per policy.
inline const char* gitBotPolicyKey() noexcept { return gitIncludeBots() ? "bots=kept" : "bots=skipped"; }

// The automation accounts that commit WITHOUT a `[bot]` suffix. Lower-case, compared whole.
inline constexpr std::array<std::string_view, 5> kBotAuthorEmails = {
    "action@github.com",                  // the actions/checkout README identity ("GitHub Action")
    "bot@renovateapp.com",                // Renovate's default gitAuthor
    "github-actions@github.com",
    "renovate@whitesourcesoftware.com",   // Renovate's older default gitAuthor
    "support@dependabot.com",             // Dependabot before it became a GitHub App
};
inline constexpr std::array<std::string_view, 5> kBotAuthorNames = {
    "dependabot", "dependabot-preview", "github-actions", "renovate", "renovate bot",
};
// A coding agent, as its Co-Authored-By trailer spells it: a lower-case substring of the trailer value.
inline constexpr std::array<std::string_view, 6> kAgentCoAuthorMarks = {
    "noreply@anthropic.com",              // Claude Code
    "cursoragent@cursor.com",             // Cursor
    "noreply@aider.chat",                 // Aider
    "+copilot@users.noreply.github.com",  // GitHub Copilot coding agent
    "amp@ampcode.com",                    // Amp
    "openhands@all-hands.dev",            // OpenHands
};

inline bool isBotAuthor( std::string_view name, std::string_view email )
{
    constexpr std::string_view kSuffix = "[bot]";
    const std::string          n       = mention_detail::asciiLower( name );
    const std::string          e       = mention_detail::asciiLower( email );
    const std::string_view     local   = std::string_view( e ).substr( 0, e.find( '@' ) );
    if( n.ends_with( kSuffix ) || local.ends_with( kSuffix ) )
    {
        return true;
    }
    return std::ranges::find( kBotAuthorEmails, std::string_view( e ) ) != kBotAuthorEmails.end()
        || std::ranges::find( kBotAuthorNames, std::string_view( n ) ) != kBotAuthorNames.end();
}

// `coAuthors`: the trailer values, \x01-separated (the walk's %(trailers:…,separator=%x01) field).
inline bool hasAgentCoAuthor( std::string_view coAuthors )
{
    if( coAuthors.empty() )
    {
        return false;
    }
    const std::string v = mention_detail::asciiLower( coAuthors );
    return std::ranges::any_of( kAgentCoAuthorMarks, [ & ]( std::string_view m ) { return v.find( m ) != std::string::npos; } );
}

// The process-wide disclosure sink: what the signal walks behind this answer left out or followed, said once after the
// answer (main.cpp discloseHistoryPolicy). One verb can run several walks over nested windows (--situ: an 18-month
// co-change walk and a 12-month churn walk), so each count is the MOST any one walk saw, never a sum that would count a
// commit once per walk; the sentence says it is that maximum.
struct GitHistoryCensusSink
{
    std::mutex       lock;
    GitHistoryCensus most;   // per count, the largest any one walk reported
};
inline GitHistoryCensusSink& gitHistoryCensusSink() noexcept
{
    static GitHistoryCensusSink sink;
    return sink;
}
inline void noteGitHistoryCensus( const GitHistoryCensus& c )
{
    GitHistoryCensusSink&             sink = gitHistoryCensusSink();
    const std::lock_guard<std::mutex> hold{ sink.lock };
    sink.most.botCommits   = std::max( sink.most.botCommits, c.botCommits );
    sink.most.agentCommits = std::max( sink.most.agentCommits, c.agentCommits );
    sink.most.exactMoves   = std::max( sink.most.exactMoves, c.exactMoves );
}
// A long-lived server answers many requests: each one starts the sink empty (mcp.h, beside the _history_cut mark), so its
// _history_policy says what THAT request's walks read, never a count left over from an earlier call on another root.
// What the sink holds; `andReset` empties it in the same lock (resetGitHistoryCensus).
inline GitHistoryCensus gitHistoryCensusSeen( bool andReset = false )
{
    GitHistoryCensusSink&             sink = gitHistoryCensusSink();
    const std::lock_guard<std::mutex> hold{ sink.lock };
    const GitHistoryCensus            seen = sink.most;
    if( andReset )
    {
        sink.most = GitHistoryCensus{};
    }
    return seen;
}
inline void resetGitHistoryCensus() { gitHistoryCensusSeen( true ); }

// The one sentence the CLI prints after a history-signal verb's answer, and the MCP envelope's _history_policy. "" when the walks
// left nothing out and followed nothing: a zero is "none found", and an answer with nothing to qualify carries no clause. It rides
// inside an XML comment, where `--` is not well-formed, so it names the flag without its dashes ("the include-bots flag"), and
// main.cpp still passes it through xmlCommentText so no later edit can break the document.
inline std::string gitHistoryPolicySentence()
{
    const GitHistoryCensus seen   = gitHistoryCensusSeen();
    const std::uint32_t    bots   = seen.botCommits;
    const std::uint32_t    agents = seen.agentCommits;
    const std::uint32_t    moves  = seen.exactMoves;
    if( bots == 0 && agents == 0 && moves == 0 )
    {
        return {};
    }
    const std::string botPart = gitIncludeBots()
        ? std::format( "bots_included={}: bot-authored commits (a [bot] name or email, or a listed automation account) were KEPT in churn and "
                       "co-change, as the include-bots flag asks", bots )
        : std::format( "bots_skipped={}: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn "
                       "and co-change; the include-bots flag keeps them", bots );
    return std::format( "history_policy {}. agent_commits={}: kept commits whose Co-Authored-By trailer names a coding agent. renames={}: exact "
                        "file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a "
                        "block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one "
                        "history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).",
                        botPart, agents, moves );
}

// The walk's exit status, carried so the K51 contract (a prefix is not an answer) survives the
// migration: `unread` — git would not start, or died part-way, so the records are empty or a prefix, or
// it exited 0 and printed a NON-EMPTY stream that never carried a record marker (a git answering in a
// format other than the one asked for, a PATH shim): no record could be framed, and "no records" would
// read as a clean empty history; `notRun` — git never ran at all (no popen, not on PATH, not
// executable), so there is no prefix either.
// The visitor form streams: there is no records vector to keep, which is the point — one record in
// memory at a time, the whole-history walk costs what it always cost.
//
// THE BUDGET (HISTORY-WALK-HANG, WALK-CLOCK-SILENCE). No walk runs past a commit count, a silence or a wall time; `--since` alone
// bounded nothing on a repo that commits fast. Rates measured on `-c --no-renames` (git 2.50.1, this Mac): kubernetes' WHOLE history,
// 142 K commits, 9.8 s (its 18-month window, 12.8 K, 1.0 s); textual 1.7 K, 0.12 s; risingwave 2.5 K, 0.18 s; ClickHouse 10 K in 26 s,
// 50 K in 112 s, 124 K of the 134 K window still unfinished at 300 s, git itself at 1.9 GB RSS. A walk now reads no blob, so a full
// clone and a blobless one pay the same.
//   SILENCE (kGitWalkMaxSilenceSeconds, RIPWIRE_GIT_WALK_SILENCE_SECONDS): the walk is cut when git has written NO byte for 20 s; every
//   block read restarts that clock. This is the cut for a git that hangs. It replaced a 20 s TOTAL clock (owner 2026-12-02: "stop when
//   git goes quiet"), because a total clock cut a busy machine's walk at a different commit each run: this repo's 10 K-commit window
//   walks in 0.5 s idle and was cut at 1.4-3 K commits under `taskpolicy -b` x8, so two runs of one question differed
//   (tmp/orch-1202/estcharge-nondet, #961). Under load git keeps writing, only slower, so a silence clock lets the walk finish and
//   both runs agree.
//   BACKSTOP (kGitWalkMaxSeconds, RIPWIRE_GIT_WALK_SECONDS): a git that keeps streaming still ends, at 90 s from the walk's start.
//   Nothing runs the walk in the background (the one detached child, --help-task --deadline-ms in helpdeadline.h, runs no walk), so
//   the caller waits for it, and an agent's tool call has a timeout of its own (Claude Code's Bash tool: 120 s by default). A run the
//   tool kills stores nothing, so a backstop past that timeout would make every cold call on a big repo fail the same way; 90 s leaves
//   room for the ingest the walk runs beside and still reads about 4x what the old 20 s clock did on ClickHouse.
//   COMMITS (kGitWalkMaxCommits, RIPWIRE_GIT_WALK_COMMITS): 200 K never trips before the clock on a repo like ClickHouse; it bounds
//   memory on a repo fast enough to beat it, and it cuts at the same commit every run.
// Each variable: 0 = no limit, at most 1e9; a larger or malformed value keeps the default. For a user willing to wait.
// A cut walk is a prefix, newest first, and is DISCLOSED: amp=/churn= by history_unread (historyread.h), every other walk by
// gitWalkCutsToDisclose, which main() prints once after the answer. A walk slower than kGitWalkLogThresholdSeconds leaves a `running` line
// in the slow-walk log the moment it crosses it and an end line when it ends, whichever way (gitwalklog.h); a running line with no end
// line is a process killed mid-walk. A terminal user (stderr a TTY, and only then) sees a progress line every 10 s.
enum class GitWalkCut : std::uint8_t { None, Commits, Time, Silence };   // Time = the backstop; stored in the qchurn blob, so append only
inline constexpr std::uint64_t kGitWalkMaxCommits          = 200'000;
inline constexpr std::uint64_t kGitWalkMaxSeconds          = 90;
inline constexpr std::uint64_t kGitWalkMaxSilenceSeconds   = 20;
inline constexpr std::uint64_t kGitWalkLogThresholdSeconds = 30;   // the slow-walk log's threshold (not a cut)

// Which walk a forEachGitLogRecord call is, by the function that runs it: the slow-walk log's git_cmd_kind column (gitwalklog.h).
enum class GitWalkKind : std::uint8_t
{
    Churn,         // gitLogNameOnlyRaw: the 18-month stream behind amp= and churn= (--for, --metrics), and gitCoChangeAndChurn
    Cochange,      // gitLogFileSets: per-commit file sets (--cochange, co-change partners)
    Owners,        // gitFileAuthors: --owners, --pr-context authors, the maintenance views
    Decay,         // gitLogDecayedFileMining: --rank-by=churn-decay
    ChurnCounts,   // gitChurnCounts: per-file commit counts (--hotspots, --rank-by=churn, plan lanes)
    DayWindow,     // gitFileCommitCountsInDayWindow: --quality-delta's short-horizon churn
};
inline std::string_view gitWalkKindName( GitWalkKind kind ) noexcept
{
    switch( kind )
    {
        case GitWalkKind::Churn: return "churn";
        case GitWalkKind::Cochange: return "cochange";
        case GitWalkKind::Owners: return "owners";
        case GitWalkKind::Decay: return "decay";
        case GitWalkKind::ChurnCounts: return "churn_counts";
        case GitWalkKind::DayWindow: return "day_window";
    }
    return "walk";
}

// THE READ BUDGET (A DIFF READ IS NOT THE WALK). prcontext.h's two `git diff` reads — `--numstat` and the `--name-only` list that
// stands in for it — used to keep the WALK's deadline. So `RIPWIRE_GIT_WALK_SECONDS=0`, which is "no limit" and is the right answer for
// a caller who wants a walk COMPLETE (scripts/ci-xplat-outputs.sh exports exactly that, so two runs of one script cut the history at the
// same commit and their outputs agree), silently left those two reads with no deadline at all: a git that hangs or crawls then holds the
// process inside os::pipeReadSome until the caller's own timeout kills it. Raised by CodeRabbit on #907. They get their own clock here.
// 20 s was the walk's own total clock when this one was split from it (the walk now cuts on silence, THE BUDGET above), so a caller who
// sets neither variable sees what it saw before; still a TOTAL clock (WALK-CLOCK-SILENCE left it out of scope: card READ-CLOCK-SILENCE).
// RIPWIRE_GIT_READ_SECONDS moves it, 0 = no limit as above. A cut list is refused or falls back to the tree-level one (prcontext.h).
// The opt-in worktree prior shares one read budget across config, status, prefix and every patch batch; a cut discards the prior.
inline constexpr std::uint64_t kGitReadMaxSeconds = 20;

inline constexpr std::uint64_t kGitBudgetCeiling = 1'000'000'000;   // far above any real budget; keeps now() + seconds and maxCommits + 1 in range

inline std::uint64_t gitBudgetValue( const char* envName, std::uint64_t fallback ) noexcept
{
    const char* raw = std::getenv( envName );
    if( raw == nullptr || *raw == '\0' )
    {
        return fallback;
    }
    // external input: anything but a plain run of decimal digits up to the ceiling keeps the default. strtoull is NOT the screen — it
    // skips leading whitespace and accepts a sign, so " -0", "+0" and " 0" each parse as 0 with no trailing character and a first
    // character that is not '-'. The budget then became "no limit" on a malformed value, which is the one direction that must never
    // happen by accident (CodeRabbit on #913; measured: " -0" and "+0" reached the old screen as 0, while " -5" wrapped to
    // UINT64_MAX - 4 and the ceiling caught it). So every character is screened BEFORE the conversion.
    for( const char* digit = raw; *digit != '\0'; ++digit )
    {
        if( !VALIDATE( *digit >= '0' && *digit <= '9', "RIPWIRE_GIT_WALK_* / RIPWIRE_GIT_READ_* is a run of decimal digits, no sign and no space (0 = no limit)" ) )
        {
            return fallback;
        }
    }
    char*               end   = nullptr;
    const std::uint64_t value = std::strtoull( raw, &end, 10 );
    // the ceiling still has work to do on an all-digit value: a huge one overflowed the deadline, and UINT64_MAX + 1 wrapped the commit
    // cap to `git log -n 0`, an empty history read as a clean one. `*end` is belt to those braces, since the screen above left no
    // non-digit for strtoull to stop on except an ERANGE overflow, which the ceiling refuses anyway.
    if( !VALIDATE( *end == '\0' && value <= kGitBudgetCeiling, "RIPWIRE_GIT_WALK_* / RIPWIRE_GIT_READ_* is a plain number no larger than 1e9 (0 = no limit)" ) )
    {
        return fallback;
    }
    return value;
}
inline std::uint64_t gitWalkMaxCommits() noexcept { return gitBudgetValue( "RIPWIRE_GIT_WALK_COMMITS", kGitWalkMaxCommits ); }
inline std::uint64_t gitWalkMaxSeconds() noexcept { return gitBudgetValue( "RIPWIRE_GIT_WALK_SECONDS", kGitWalkMaxSeconds ); }
inline std::uint64_t gitWalkSilenceSeconds() noexcept { return gitBudgetValue( "RIPWIRE_GIT_WALK_SILENCE_SECONDS", kGitWalkMaxSilenceSeconds ); }
inline std::uint64_t gitWalkLogSeconds() noexcept { return gitBudgetValue( "RIPWIRE_GIT_WALK_LOG_SECONDS", kGitWalkLogThresholdSeconds ); }
inline std::uint64_t gitReadMaxSeconds() noexcept { return gitBudgetValue( "RIPWIRE_GIT_READ_SECONDS", kGitReadMaxSeconds ); }
inline std::chrono::steady_clock::time_point gitBudgetDeadline( std::uint64_t seconds ) noexcept
{
    return seconds == 0 ? std::chrono::steady_clock::time_point::max() : std::chrono::steady_clock::now() + std::chrono::seconds( seconds );
}
inline std::chrono::steady_clock::time_point gitWalkDeadline() noexcept { return gitBudgetDeadline( gitWalkMaxSeconds() ); }   // the history walk only
inline std::chrono::steady_clock::time_point gitReadDeadline() noexcept { return gitBudgetDeadline( gitReadMaxSeconds() ); }   // read the diff independently of the history walk

// A cut read's pclose. The pipe closes now and git dies at its next write, but a git that is not writing would hold pclose's wait
// for as long as it stays silent, which is what a deadline exists to end. So the wait goes to a thread of its own; git is not killed
// (popen holds no pid), it ends at its next write or when ripwire exits. The one shape for every reader that cuts a stream.
inline void pcloseInBackground( std::FILE* pipe ) noexcept
{
    try
    {
        std::thread( [ pipe ]() noexcept { os::pclose( pipe ); } ).detach();
    }
    catch( const std::system_error& )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "the cut read is disclosed by its caller; only one pipe stays open until the process ends",
                  "gitmine: no thread for a cut read's pclose — the pipe is left to the process's exit" );
    }
}

// A git read that keeps a deadline. gitCommandLines blocks in fread, so a git that stopped writing, or one that is still working out
// what to say, holds the caller for as long as it likes. This reads the descriptor with poll (os::pipeReadSome) and, at the deadline,
// drops what it has: `timedOut`, and `lines` is a PREFIX no caller may serve as an answer. pclose goes to a thread of its own then
// (pcloseInBackground).
inline GitCommandLines gitCommandLinesBy( const std::string& cmd, std::chrono::steady_clock::time_point deadline )
{
    GitCommandLines out;
    std::FILE*      pipe = os::popen( cmd.c_str(), "r" );
    if( !pipe )
    {
        return out;
    }
    out.isStarted = true;
    std::string       tail;
    std::vector<char> block( 64u * 1024u );
    const auto        flush = [ & ]( std::string_view row )
    {
        while( !row.empty() && ( row.back() == '\r' ) )
        {
            row.remove_suffix( 1 );
        }
        if( !row.empty() )
        {
            out.lines.emplace_back( row );
        }
    };
    for( ;; )
    {
        const auto now = std::chrono::steady_clock::now();
        if( now >= deadline )
        {
            out.timedOut = true;
            break;
        }
        const auto leftMs = std::chrono::duration_cast<std::chrono::milliseconds>( std::min( deadline - now, std::chrono::steady_clock::duration( std::chrono::milliseconds( 100 ) ) ) ).count() + 1;
        const long got    = os::pipeReadSome( pipe, block.data(), block.size(), static_cast<int>( leftMs ) );
        if( got == os::kPipeNothingYet )
        {
            if( gitWalksAbandoned() )
            {
                out.abandoned = true;
                break;
            }
            continue;
        }
        if( got <= 0 )
        {
            out.abandoned = got < 0;
            break;
        }
        tail.append( block.data(), static_cast<std::size_t>( got ) );
        std::size_t from = 0;
        for( std::size_t nl = tail.find( '\n', from ); nl != std::string::npos; nl = tail.find( '\n', from ) )
        {
            flush( std::string_view( tail ).substr( from, nl - from ) );
            from = nl + 1;
        }
        tail.erase( 0, from );
    }
    if( out.timedOut || out.abandoned )
    {
        out.lines.clear();
        pcloseInBackground( pipe );
        return out;
    }
    flush( tail );
    out.status = os::pclose( pipe );
    return out;
}

// A git stream read LINE by line under the history walk's two clocks (THE BUDGET above): the record walk's PipeFieldReader with '\n'
// for its separator, so a git that writes nothing for gitWalkSilenceSeconds(), or is still writing at `deadline`, is cut, and so is a
// read the process abandoned (abandonGitWalks). It is for a stream with no -z form (a `-U0` patch, whose hunk lines end in '\n'
// whatever -z says), which readWalkLine cannot bound: it checks the abandon flag only BETWEEN blocking reads and cannot end one, and its
// pclose waits on a git that went quiet. `onLine` sees each line without its '\n' and trailing '\r'. A cut read is a PREFIX: `cut` is
// set, the caller serves none of it, and its pclose goes to a thread (pcloseInBackground).
struct GitLineRead
{
    bool isStarted  = false;
    bool cut        = false;   // silence, the deadline, byte cap, callback stop, or abandon ended the read
    int  status     = 0;
    std::size_t bytesRead = 0;   // bounded reads only: raw bytes, including CR, LF and the overflow probe
    bool answered() const noexcept { return isStarted && !cut && status == 0; }
};
template<typename OnLine>
inline GitLineRead forEachGitLineBy( const std::string& cmd, std::chrono::steady_clock::time_point deadline, OnLine&& onLine, std::size_t maxBytes = SIZE_MAX )
{
    GitLineRead out;
    std::FILE*  pipe = os::popen( cmd.c_str(), "r" );
    if( pipe == nullptr )
    {
        return out;
    }
    out.isStarted = true;
    PipeFieldReader reader( pipe, &gGitWalksAbandoned, { .deadline = deadline, .silence = std::chrono::seconds( gitWalkSilenceSeconds() ) } );
    reader.separator = '\n';
    reader.maxBytes  = maxBytes;
    std::string     line;
    bool            stopped = false;
    while( reader.next( line ) )
    {
        while( !line.empty() && line.back() == '\r' )
        {
            line.pop_back();
        }
        if constexpr( std::is_same_v<std::invoke_result_t<OnLine&, std::string_view>, bool> )
        {
            if( !onLine( std::string_view( line ) ) ) { stopped = true; break; }
        }
        else { onLine( std::string_view( line ) ); }
    }
    out.bytesRead  = reader.bytesRead;
    out.cut        = stopped || reader.readFailed || reader.timedOut || reader.silenced || reader.byteCapped || gitWalksAbandoned();
    if( out.cut )
    {
        pcloseInBackground( pipe );
        return out;
    }
    out.status = os::pclose( pipe );
    return out;
}

// PARTIAL CLONE (HISTORY-WALK-HANG, F1). A clone made with --filter=blob:none holds commits and trees and fetches blobs on demand; ripwire
// never downloads (gitcmd.h NEVER DOWNLOAD), so a read that needs an absent blob fails. It fails LATE: with lazy fetch off, git parses
// every object of the promisor pack before it dies "could not fetch" (is_promisor_object > for_each_packed_object), and on a pack of
// millions of objects that is minutes to hours (ClickHouse, 5.2 M objects: `diff --numstat`, `archive` and `log -p` all still running
// at 90 s, 8 min for the numstat). So a command that would read a blob is never STARTED on a partial clone; the caller takes a
// tree-level read or refuses, and says so. The test reads configuration only, no object: extensions.partialClone names the promisor
// remote, `remote.<name>.promisor` marks it (a clone made with --filter writes both).
inline std::string gitPartialCloneConfigCmd( const std::string& root, bool asBool )
{
    return gitCmd( " -C " ) + shSingleQuote( root ) + ( asBool ? " config --bool" : " config" )
           + " --get-regexp '^(extensions[.]partialclone|remote[.].*[.]promisor)$' 2>/dev/null";
}

inline bool gitConfigMarksPartialClone( const GitCommandLines& cfg )
{
    for( const std::string& row : cfg.lines )
    {
        const std::size_t sp = row.find( ' ' );
        if( sp == std::string::npos || sp + 1 >= row.size() ) { continue; }
        const std::string_view key = std::string_view( row ).substr( 0, sp ), val = std::string_view( row ).substr( sp + 1 );
        if( key == "extensions.partialclone" || val == "true" || val == "yes" || val == "on" || val == "1" ) { return true; }
    }
    return false;
}

inline bool gitIsPartialClone( const std::string& root )
{
    static std::mutex                                   lock;
    static std::vector<std::pair<std::string, bool>>    memo;   // a handful of roots at most (an MCP server's), so a scan
    {
        const std::lock_guard<std::mutex> guard( lock );
        for( const auto& [ known, answer ] : memo )
        {
            if( known == root )
            {
                return answer;
            }
        }
    }
    const bool partial = gitConfigMarksPartialClone( gitCommandLines( gitPartialCloneConfigCmd( root, /*asBool=*/false ) ) );
    const std::lock_guard<std::mutex> guard( lock );
    memo.emplace_back( root, partial );
    return partial;
}

// Which blobs of one commit's tree this clone lacks: the count, or -1 when it could not be told in the budget. `rev-list --objects
// --no-walk --missing=print` names the absent objects and fetches nothing and does not scan the promisor pack (ClickHouse HEAD~3: 86,609
// objects listed, 5 absent, 4 s). A caller that would run `git archive <rev>` asks first on a partial clone.
inline long gitAbsentBlobCount( const std::string& root, const std::string& rev )
{
    const GitCommandLines listed = gitCommandLinesBy( gitCmd( " -C " ) + shSingleQuote( root ) + " rev-list --objects --no-walk --missing=print "
                                                    + shSingleQuote( rev ) + " -- 2>/dev/null", std::chrono::steady_clock::now() + std::chrono::seconds( 60 ) );
    if( !listed.isStarted || listed.timedOut || listed.abandoned || listed.status != 0 )
    {
        return -1;
    }
    long absent = 0;
    for( const std::string& row : listed.lines )
    {
        absent += !row.empty() && row.front() == '?';
    }
    return absent;
}

// The DISCLOSE sink for a walk whose consumer has no history_unread of its own. Worker threads write it; main() reads it last.
struct GitWalkCutReport
{
    std::atomic<std::uint32_t> walks{ 0 };
    std::atomic<std::uint64_t> commitsRead{ 0 };
    std::atomic<std::uint32_t> silencedWalks{ 0 };   // of `walks`: cut because git went silent (GitWalkCut::Silence)
    std::atomic<std::uint32_t> backstopWalks{ 0 };   // of `walks`: cut by the total time backstop (GitWalkCut::Time); the rest hit the commit cap
};
inline GitWalkCutReport& gitWalkCutsToDisclose() noexcept
{
    static GitWalkCutReport report;
    return report;
}

// What the process has cut so far, read before and after one unit of work (an MCP request) to say what THAT work cut.
struct GitWalkCutMark
{
    std::uint32_t walks    = 0;
    std::uint64_t commits  = 0;
    std::uint32_t silenced = 0;
    std::uint32_t backstop = 0;

    // What was cut between `since` and this mark (both read off the one monotone report).
    GitWalkCutMark since( const GitWalkCutMark& earlier ) const noexcept
    {
        return GitWalkCutMark{ walks - earlier.walks, commits - earlier.commits, silenced - earlier.silenced, backstop - earlier.backstop };
    }
};
inline GitWalkCutMark gitWalkCutMark() noexcept
{
    const GitWalkCutReport& report = gitWalkCutsToDisclose();
    return GitWalkCutMark{ report.walks.load( std::memory_order_relaxed ), report.commitsRead.load( std::memory_order_relaxed ),
                           report.silencedWalks.load( std::memory_order_relaxed ), report.backstopWalks.load( std::memory_order_relaxed ) };
}

// The one sentence for "N history walks hit their budget": the CLI's stdout comment, its stderr line and the MCP envelope's
// `_history_cut` all print it, from the cuts of the process (CLI) or of one request (MCP, GitWalkCutMark::since). It names each cause
// that fired: a silence cut stops where git stalled; only a backstop cut reaches a prefix that moves with machine load, so only an
// answer that had one says two runs can differ. "" when nothing was cut.
inline std::string gitWalkCutSentence( const GitWalkCutMark& cut )
{
    if( cut.walks == 0 )
    {
        return {};
    }
    const std::string silencePart = cut.silenced == 0 ? std::string{}
        : std::format( "; {} of them stopped because git wrote nothing for {} s", cut.silenced, gitWalkSilenceSeconds() );
    const std::string backstopPart = cut.backstop == 0 ? std::string{}
        : std::format( "; {} of them ran into the {} s total backstop, and the prefix a backstop reaches moves with machine load, so two runs can differ",
                       cut.backstop, gitWalkMaxSeconds() );
    return std::format( "history_cut={}: that many git history walks hit their budget and read only the newest commits ({} read in all), so co-change, "
                        "owner and churn numbers from history in this answer are floors{}{}. RIPWIRE_GIT_WALK_SILENCE_SECONDS, RIPWIRE_GIT_WALK_SECONDS "
                        "and RIPWIRE_GIT_WALK_COMMITS raise the budget.", cut.walks, cut.commits, silencePart, backstopPart );
}

// A refusal that would say "git unavailable / no history" when the history walk was ended by its budget before it read one commit
// names that instead: git ran, there IS history, the clock or the commit cap stopped the read. "" when no walk was cut.
// `since` scopes it to one unit of work: an MCP server lives for many requests, and a walk an earlier request cut is not the cause of this
// one's empty answer. The default (the whole process) is the CLI's, which answers one verb.
inline std::string gitWalkCutRefusalCause( const GitWalkCutMark& since = {} )
{
    const GitWalkCutMark mark = gitWalkCutMark();
    if( mark.walks <= since.walks )
    {
        return {};
    }
    return "the git history walk hit its budget before it read a commit that answers this (git ran; the history exists but was not read in time) - raise "
           "RIPWIRE_GIT_WALK_SILENCE_SECONDS, RIPWIRE_GIT_WALK_SECONDS or RIPWIRE_GIT_WALK_COMMITS";
}

struct GitLogWalk
{
    bool                      unread   = false;
    bool                      notRun   = false;
    int                       exitCode = 0;
    // The degraded-epoch count — records whose author or committer epoch field was empty or
    // unparsable (parseEpochField nullopt): their epochs read 0, so a window cut on them excluded
    // those commits and its count is a FLOOR. The count is KEPT rather than folded into a zero so a
    // disclosure can read it; NO consumer reads it yet — the visitor consumers discard the walk, so
    // that floor is not stated on any answer (a documented K51 deferral, see historyread.h NOT
    // COVERED; CodeRabbit on #469). git itself never prints a non-numeric %at/%ct: a non-zero count
    // means a malformed stream or the disclosed `__C__` merge collision.
    int                       epochUnparsed = 0;
    GitWalkCut                cut           = GitWalkCut::None;   // the budget ended the walk: the records are the newest part
    std::uint64_t             commitsVisited = 0;
    GitHistoryCensus          census;                              // a Signals walk's bots / agents / exact moves (WHOSE HISTORY)
};

// One field of lookahead over a NUL-framed stream: `next` reads a field (infra/pipefields.h) or hands back the one the boundary
// rule in forEachGitLogRecord parked in `held` while it decided what an empty field means.
struct NulFieldStream
{
    PipeFieldReader reader;
    std::string     held;
    bool            hasHeld = false;

    bool next( std::string& field )
    {
        if( hasHeld ) { field = std::move( held ); hasHeld = false; return true; }
        return reader.next( field );
    }
};

// The marker as a whole field. A path may carry these bytes; only a field that IS this string opens a record.
inline constexpr const char* kGitLogMarker = "__C__";

// An epoch field: git's decimal seconds. nullopt when the field is empty, carries non-digits, or
// leaves bytes unconsumed — a DEGRADED read the walk counts (GitLogWalk::epochUnparsed) instead of
// folding it into a genuine zero, because epoch 0 is 1970 and can be real, while a failed parse
// means a commit whose window position is unknown: it falls below every cutoff, and any count that
// excluded it is a floor until the consumer says so. PR #433 review.
inline std::optional<std::int64_t> parseEpochField( const std::string& field ) noexcept
{
    if( field.empty() ) { return std::nullopt; }
    char*               end = nullptr;
    const std::int64_t  v   = std::strtoll( field.c_str(), &end, 10 );
    return ( end != nullptr && end != field.c_str() && *end == '\0' ) ? std::optional<std::int64_t>{ v } : std::nullopt;
}

// A pclose()/wait status as an exit code: WEXITSTATUS on a normal exit, -1 for a signal or an unreadable status.
inline int decodedExitCode( int status ) noexcept
{
    return WIFEXITED( status ) ? WEXITSTATUS( status ) : -1;
}

// The one command every --name-only consumer shares. `extraArgs` is the per-consumer tail: the window
// args (`--since=…`) and, for the single-file ownership query, the trailing `-- <relpath>` pathspec.
// The diff-program hardening (--no-ext-diff --no-textconv, upstream train 28) and the
// combined-diff flag ride HERE, once, instead of on five command lines that could drift apart.
//
// extraArgs rides at the END, after every option, and that position is LOAD-BEARING: a pathspec is only
// a pathspec when it comes last, and everything after `--` is read as a path or revision. Put the
// pathspec first and git consumes the `-z --name-only --format=…` that follows it as path arguments —
// the flags never apply, git answers in its DEFAULT format, and the reader sees a stream with no marker
// field in it. Measured: `--owners=SYM` answered "git unavailable / no history" on a healthy one-commit
// repo while the all-files form beside it was correct. A `--since=` window is an option and rides
// anywhere; both forms end in a space, which is what keeps the redirect from gluing on.
//
// --no-renames: a walk reads commits and trees and never a blob. Rename detection is what read blobs: the similarity score
// needs each candidate's content, so on a partial clone it was the lazy fetch (risingwave without it: git dies after 73 of
// 2455 commits under GIT_NO_LAZY_FETCH, 1.78 s; with it, every commit in 0.18 s), and on a full clone it was the cost. What it
// changes: a rename now lists BOTH paths where it listed the new one, so a commit only ever GAINS a path, the old one. Whole
// history, base vs this: textual 92 of 13104 commits differ (354 paths added, 5 of them at a path that exists at HEAD), hono
// 50 of 2862 (286, 3), tmux 15 of 12243 (23, 1), none lost. A path gone from HEAD resolves to nothing and drops out at the
// join; one that exists again was in fact touched by that commit, so it counts.
//
// --raw --no-abbrev (lane/history-honesty) replaced --name-only, and --no-renames stays. Each change is now a raw field
// (`:<mode> <mode> <src-blob> <dst-blob> <status>`; a merge's combined form opens with `::`) and then its path. The blob ids are
// what the tree diff already holds, so this reads no blob either, and the reader pairs a delete and an add of the SAME blob in
// one commit as an exact move itself (GitRawPathReader). --no-abbrev: an abbreviated id costs an object-store lookup per entry
// to prove it unique.
//
// NO RENAME DETECTION ON THIS WALK, NOT EVEN EXACT (measured 2026-11-26, git 2.50.1, kubernetes, --since="12 months ago", n=3).
// Asking git for exact renames (-M100%) was the first draft. It reads no blob — exact detection pairs by blob id and, with the
// score at 100%, never starts the inexact phase (a blobless clone under GIT_NO_LAZY_FETCH=1 walks it; plain -M dies there) —
// but it is the MERGE side that pays. In git's combine-diff.c, diff_tree_combined() takes the find_paths_multitree() fast path
// (one simultaneous walk of the merge's and all its parents' trees) only when `need_generic_pathscan` is false, and that flag is
// set by any rename or copy detection (-M100% included), --follow, a break (-B), a pickaxe (-S/-G) or a --diff-filter. Each
// forces the generic per-parent path scan: a full diff against each parent of every merge. Raw git
// on that window went 0.64 s -> 6.13 s (one run each; a second n=3 of the -M100% walk: 6.21 / 4.85 / 6.21 s), and --hotspots end to end ~3 s -> 8-11 s (pre-lane
// binary 2.92 / 3.22 / 3.42 s, the -M100% draft 7.75 / 9.52 / 11.17 s, run alternately).
// This command, which pairs the moves in the reader instead: 0.47 / 0.47 / 0.52 s of git, against 0.94 / 0.44 / 0.47 s for the
// pre-lane --name-only command; --hotspots 2.89 / 2.58 / 2.46 s against 6.16 / 2.55 / 2.55 s. So none of -M, -C, --find-renames,
// --find-copies, --follow, -S, -G, --diff-filter or -B may join these arguments: test/historyhonestycheck.sh arm 12 refuses
// each, on the source and on the argv git actually received, and pins kGitLogRecordFormat beside them.
//
// The format gains the author NAME and the Co-Authored-By trailer values, each behind a one-letter tag so neither can be empty
// or spell the marker: an empty metadata field followed by a marker-spelled one would read as a record boundary.
inline constexpr const char* kGitLogRecordWalkArgs = "--no-renames -z --raw --no-abbrev ";   // the diff-program hardening rides on the log line (gitchildoptscheck (G))
inline constexpr const char* kGitLogRecordFormat =
    "%x00__C__%x00%ae%x00N%an%x00T%(trailers:key=Co-authored-by,valueonly,separator=%x01,unfold)%x00%at%x00%ct";
inline std::string gitLogRecordsCmd( const std::string& root, const std::string& extraArgs )
{
    // One past the budget, so the walk can tell "the budget ended it" from "the history ended exactly there".
    const std::uint64_t maxCommits  = gitWalkMaxCommits();
    const std::string   maxCountArg = maxCommits == 0 ? std::string{} : "-n " + std::to_string( maxCommits + 1 ) + " ";
    return gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root )
         + " log --no-ext-diff --no-textconv " + kGitLogRecordWalkArgs + kMergeDiffArgs
         + maxCountArg + "--format=" + shSingleQuote( kGitLogRecordFormat ) + " " + extraArgs + "2>/dev/null";
}

// Stream every record of one `git log --name-only` walk to `visit`, one record in memory at a time, so
// the whole-history walk costs what it always cost. Returns the walk's exit status; the records arrive
// through the visitor in the stream's order (newest commit first, git's order). The budget (above) ends the walk early with
// `cut` set and a clean exit status; `cutSink` then hears of it, unless this walk's consumer carries the cut itself.
enum class GitWalkCutDisclosure : std::uint8_t { ProcessTail, CarriedByCaller };

// A walk's end: the exit status, or, for a cut walk, the disclosure. `unframed`: bytes arrived and no field ever opened a record.
inline void finishGitLogWalk( std::FILE* pipe, GitLogWalk& walk, GitWalkCutDisclosure cutSink, bool unframed )
{
    if( walk.cut != GitWalkCut::None )
    {
        pcloseInBackground( pipe );   // a git that is not writing would hold pclose's wait for as long as it stays silent
        if( cutSink == GitWalkCutDisclosure::ProcessTail )
        {
            GitWalkCutReport& report = gitWalkCutsToDisclose();
            report.walks.fetch_add( 1, std::memory_order_relaxed );
            report.commitsRead.fetch_add( walk.commitsVisited, std::memory_order_relaxed );
            report.silencedWalks.fetch_add( walk.cut == GitWalkCut::Silence ? 1u : 0u, std::memory_order_relaxed );
            report.backstopWalks.fetch_add( walk.cut == GitWalkCut::Time ? 1u : 0u, std::memory_order_relaxed );
        }
        return;
    }
    walk.exitCode = decodedExitCode( os::pclose( pipe ) );
    if( walk.exitCode != 0 )
    {
        walk.unread = true;
        walk.notRun = ( walk.exitCode == 127 || walk.exitCode == 126 );
    }
    else if( unframed && !gitWalksAbandoned() )
    {
        // Exit 0, bytes on the pipe, yet no field ever opened a record: the stream was not framed
        // (CodeRabbit on #469). It is NOT "read, no history" — an abandoned walk stopped on purpose and
        // is reported by the abandon flag instead.
        walk.unread = true;
    }
}

// The slow-walk log's outcome column (gitwalklog.h): the cut first, then a process that stopped the walk, then a git that failed.
inline std::string_view gitWalkOutcome( const GitLogWalk& walk ) noexcept
{
    switch( walk.cut )
    {
        case GitWalkCut::Silence: return "silence_cut";
        case GitWalkCut::Time: return "total_cap";
        case GitWalkCut::Commits: return "commit_cap";
        case GitWalkCut::None: break;
    }
    if( gitWalksAbandoned() )
    {
        return "abandoned";
    }
    return walk.unread ? "failed" : "complete";
}

// The walk's watch (gitwalklog.h): its slow-walk log lines past RIPWIRE_GIT_WALK_LOG_SECONDS (0: every walk), and a progress line
// only when stderr is a terminal.
inline GitWalkWatch gitWalkWatch( std::string_view root, GitWalkKind kind )
{
    return GitWalkWatch( root, gitWalkKindName( kind ), gitWalkLogSeconds(), os::isatty( os::fileno( stderr ) ) != 0 );
}

// The --raw half of one walk: each change is a raw field and then its path. A Signals walk holds the record's changes until
// the record closes, then pairs every delete with an add of the SAME blob (an exact move: neither path is a change), emits the
// rest through movedTo, and only then records each move as old -> the file's current spelling, so the record's own paths are
// read through the moves of NEWER records only and every OLDER record through this one's (the stream is newest-first).
// Pairing: one delete and one add of a blob pair; when a blob is deleted or added more than once in one commit (empty files,
// a vendored copy) a delete pairs with the add of the same basename when that basename is unique on both sides, and anything
// left over stays a delete and an add, the pre-lane reading. A merge's combined (`::`) entries never pair. A Raw walk emits
// every path in stream order, exactly the pre-lane --no-renames --name-only list.
struct GitRawPathReader
{
    struct Change
    {
        std::string path;
        std::string blob;          // a delete's source blob or an add's destination blob; empty otherwise
        char        status = 0;    // 'D' or 'A' when pairable, 0 for anything else
    };
    GitHistoryUse                     use = GitHistoryUse::Signals;
    HashMap<std::string, std::string> movedTo;          // an older spelling -> where that file lives now
    std::vector<Change>               changes;          // this record's, in stream order
    std::string                       pendingBlob;
    char                              pendingStatus = 0;
    bool                              haveMeta      = false;
    std::uint32_t                     recordMoves   = 0; // exact moves in the record just closed

    void startRecord() noexcept
    {
        changes.clear();
        haveMeta    = false;
        recordMoves = 0;
    }

    std::string current( const std::string& p ) const
    {
        if( !movedTo.empty() )
        {
            if( const auto it = movedTo.find( p ); it != movedTo.end() )
            {
                return it->second;
            }
        }
        return p;
    }

    // `:<srcmode> <dstmode> <srcblob> <dstblob> <status>` — the fields after the third space, split once.
    void takeMeta( std::string_view raw, bool combined )
    {
        pendingStatus = 0;
        pendingBlob.clear();
        if( combined || raw.size() < 2 || raw[ 0 ] != ':' || raw[ 1 ] == ':' )
        {
            return;
        }
        std::array<std::string_view, 5> tok{};
        std::size_t                     n = 0;
        for( std::size_t at = 1; n < tok.size() && at <= raw.size(); )
        {
            const std::size_t sp = std::min( raw.find( ' ', at ), raw.size() );
            tok[ n++ ]           = raw.substr( at, sp - at );
            at                   = sp + 1;
        }
        if( n == tok.size() && !tok[ 4 ].empty() && ( tok[ 4 ][ 0 ] == 'D' || tok[ 4 ][ 0 ] == 'A' ) )
        {
            pendingStatus = tok[ 4 ][ 0 ];
            pendingBlob   = std::string( pendingStatus == 'D' ? tok[ 2 ] : tok[ 3 ] );
        }
    }

    void take( std::string&& field, bool combined )
    {
        if( !haveMeta )
        {
            haveMeta = true;
            takeMeta( field, combined );
            return;
        }
        haveMeta = false;
        changes.push_back( Change{ std::move( field ), std::move( pendingBlob ), pendingStatus } );
        pendingBlob.clear();
    }

    // Exact moves among `changes`: pairOf[d] = a for each paired delete d and add a, UINT32_MAX elsewhere.
    std::vector<std::uint32_t> exactMovePairs() const
    {
        std::vector<std::uint32_t> pairOf( changes.size(), UINT32_MAX );
        std::vector<std::uint32_t> order;
        for( std::uint32_t i = 0; i < changes.size(); ++i )
        {
            if( changes[ i ].status != 0 && !changes[ i ].blob.empty() )
            {
                order.push_back( i );
            }
        }
        if( order.size() < 2 )
        {
            return pairOf;
        }
        std::ranges::sort( order, [ & ]( std::uint32_t x, std::uint32_t y )
        {
            return std::tie( changes[ x ].blob, changes[ x ].status, x ) < std::tie( changes[ y ].blob, changes[ y ].status, y );
        } );
        for( std::size_t g = 0; g < order.size(); )
        {
            std::size_t e = g;
            while( e < order.size() && changes[ order[ e ] ].blob == changes[ order[ g ] ].blob ) { ++e; }
            pairBlobGroup( std::span<const std::uint32_t>( order ).subspan( g, e - g ), pairOf );
            g = e;
        }
        return pairOf;
    }

    // One blob's adds then deletes ('A' sorts before 'D').
    void pairBlobGroup( std::span<const std::uint32_t> group, std::vector<std::uint32_t>& pairOf ) const
    {
        const auto        firstDelete = std::ranges::find_if( group, [ & ]( std::uint32_t i ) { return changes[ i ].status == 'D'; } );
        const std::size_t adds        = std::size_t( firstDelete - group.begin() );
        const auto        addsOf      = group.first( adds );
        const auto        deletesOf   = group.subspan( adds );
        if( addsOf.size() == 1 && deletesOf.size() == 1 )
        {
            pairOf[ deletesOf[ 0 ] ] = addsOf[ 0 ];
            return;
        }
        const auto base   = [ & ]( std::uint32_t i ) { return mention_detail::baseNameOf( changes[ i ].path ); };
        const auto unique = [ & ]( std::span<const std::uint32_t> side, std::string_view b )
        {
            return std::ranges::count_if( side, [ & ]( std::uint32_t i ) { return base( i ) == b; } ) == 1;
        };
        for( const std::uint32_t d : deletesOf )
        {
            if( !unique( deletesOf, base( d ) ) || !unique( addsOf, base( d ) ) )
            {
                continue;
            }
            const auto a = std::ranges::find_if( addsOf, [ & ]( std::uint32_t i ) { return base( i ) == base( d ); } );
            pairOf[ d ] = *a;
        }
    }

    // The record closed: its paths, then its moves.
    void finishRecord( std::vector<std::string>& paths )
    {
        if( use == GitHistoryUse::Raw )
        {
            for( Change& c : changes ) { paths.push_back( std::move( c.path ) ); }
            return;
        }
        const std::vector<std::uint32_t> pairOf = exactMovePairs();
        std::vector<bool>                moved( changes.size(), false );
        for( std::uint32_t d = 0; d < pairOf.size(); ++d )
        {
            if( pairOf[ d ] != UINT32_MAX ) { moved[ d ] = true; moved[ pairOf[ d ] ] = true; }
        }
        for( std::uint32_t i = 0; i < changes.size(); ++i )
        {
            if( !moved[ i ] ) { paths.push_back( current( changes[ i ].path ) ); }
        }
        for( std::uint32_t d = 0; d < pairOf.size(); ++d )
        {
            if( pairOf[ d ] != UINT32_MAX )
            {
                ++recordMoves;
                movedTo[ changes[ d ].path ] = current( changes[ pairOf[ d ] ].path );
            }
        }
    }
};

// The Signals policy on one visited record (WHOSE HISTORY): a bot commit touches nothing unless --include-bots, and the census
// counts what was skipped or kept. A record with no path is no evidence either way and is not counted.
inline void applyHistoryPolicy( GitLogRecord& rec, GitHistoryCensus& census, std::uint32_t recordMoves )
{
    census.exactMoves += recordMoves;
    if( rec.paths.empty() )
    {
        return;
    }
    if( rec.botAuthor )
    {
        ++census.botCommits;
        if( !gitIncludeBots() )
        {
            rec.paths.clear();
        }
        return;
    }
    census.agentCommits += rec.agentCoAuthor ? 1u : 0u;
}

// One metadata field, by its position (`metaLeft` counts down from 5: %ae, N%an, T%(trailers), %at, %ct).
inline void takeGitLogMetaField( GitLogRecord& cur, GitLogWalk& walk, int metaLeft, const std::string& field )
{
    const auto untagged = [ & ]( char tag ) { return std::string_view( field ).substr( !field.empty() && field.front() == tag ? 1 : 0 ); };
    switch( metaLeft )
    {
        case 5: cur.authorEmail = field; return;
        case 4: cur.botAuthor = isBotAuthor( untagged( 'N' ), cur.authorEmail ); return;
        case 3: cur.agentCoAuthor = hasAgentCoAuthor( untagged( 'T' ) ); return;
        default: break;
    }
    const std::optional<std::int64_t> epoch = parseEpochField( field );
    if( !epoch ) { ++walk.epochUnparsed; }
    if( metaLeft == 2 ) { cur.authorTs    = epoch.value_or( 0 ); }
    else                { cur.committerTs = epoch.value_or( 0 ); }
}

inline constexpr int kGitLogMetaFields = 5;

template<typename Visitor>
inline GitLogWalk forEachGitLogRecord( const std::string& root, const std::string& extraArgs, GitWalkKind kind, Visitor&& visit,
                                       GitWalkCutDisclosure cutSink = GitWalkCutDisclosure::ProcessTail,
                                       GitHistoryUse use = GitHistoryUse::Signals )
{
    GitLogWalk walk;
    const std::uint64_t maxCommits = gitWalkMaxCommits();
    const std::string cmd = gitLogRecordsCmd( root, extraArgs );
    GitWalkWatch watch = gitWalkWatch( root, kind );   // started as git is: the slow-walk log's start_utc and its clock (gitwalklog.h)
    std::FILE* pipe = os::popen( cmd.c_str(), "r" );
    if( !pipe )
    {
        walk.unread   = true;
        walk.notRun   = true;
        walk.exitCode = -1;
        return walk;
    }

    // The walkers' abandon contract rides into the field read: the flag is polled per byte, so a
    // stream whose fields never arrive (the default-format degrade, a test shim's bare lines) stops
    // the read where the old line reader stopped it — at its next unit — instead of blocking to
    // end-of-stream inside one unterminated field.
    NulFieldStream fields{ .reader = PipeFieldReader( pipe, &gGitWalksAbandoned, { .deadline = gitWalkDeadline(), .silence = std::chrono::seconds( gitWalkSilenceSeconds() ) } ) };
    fields.reader.onPoll = [ & ]() { watch.tick( walk.commitsVisited, fields.reader.longestSilence ); };
    std::string    field;
    std::string    lookahead;
    bool           haveLookahead = false;
    bool           atEnd         = false;

    GitLogRecord cur;
    bool         inRecord  = false;   // a record is open (its opening empty field was seen)
    bool         sawMarker = false;   // ...and its marker was read: a record without one is never visited
    bool         wantMarker = false;  // the next field must be the marker
    bool         anyMarker  = false;  // a marker field opened at least one record in this stream
    bool         anyData    = false;  // a non-empty field arrived at all (an empty history is an empty stream)
    int          metaLeft  = 0;       // metadata fields still to read for this record
    int          empties   = 0;       // empty fields since this record's metadata (0 = none, 1 = a merge prefix)
    bool         havePath  = false;   // this record has taken its first change field (its first raw field, under --raw)
    GitRawPathReader statusPaths{ .use = use };

    const auto closeRecord = [ & ]()
    {
        if( inRecord && sawMarker )
        {
            if( maxCommits != 0 && walk.commitsVisited == maxCommits ) { walk.cut = GitWalkCut::Commits; }
            else
            {
                statusPaths.finishRecord( cur.paths );
                if( use == GitHistoryUse::Signals ) { applyHistoryPolicy( cur, walk.census, statusPaths.recordMoves ); }
                visit( cur );
                ++walk.commitsVisited;
            }
        }
        cur        = GitLogRecord{};
        sawMarker  = false;
        statusPaths.startRecord();
    };

    while( !atEnd && walk.cut == GitWalkCut::None )
    {
        if( gitWalksAbandoned() ) { break; }   // the walk readers' abandon contract: stop at the next field; pclose ends the child
        // COPY, not move: the slot is a reusable buffer, and a copy hands the held value over while
        // leaving the slot in a valid state for its next fill. No read ever sees a moved-from slot —
        // the two writers below each assign a FRESH value before they set the flag — but a move here
        // is what bugprone-use-after-move reads as a second use of a moved-from object: the
        // reassignment that makes it safe happens in an earlier iteration than the next move, and no
        // analyzer can prove the correlation between the flag and the writers. (A swap is no better:
        // it reads the slot too, so the checker relocates the finding to the move at the path append
        // below.) The copy runs once per record boundary — and once per a merge's prefix empty —
        // against a walk that spawns a git child per run, so it costs nothing measurable, and it
        // leaves the slot's lifetime readable to man and machine alike.
        if( haveLookahead ) { field = lookahead; haveLookahead = false; }
        else if( !fields.next( field ) ) { atEnd = true; break; }
        if( !field.empty() ) { anyData = true; }

        // An empty field's meaning is decided by ONE field of lookahead, and the pending-metadata
        // state changes only the non-boundary reading: an empty followed by the MARKER (or the end
        // of the stream) is a record boundary no matter what is pending — that is also how a
        // truncated phantom record (the disclosed collision) is closed without swallowing the record
        // after it. An empty followed by anything else is DATA while the record still owes its
        // marker or metadata — git accepts an empty author email (--author="No Email <>"), so %ae
        // can arrive legitimately empty, and eating it as a merge prefix shifted the whole record
        // (email←the %at digits, epochs off by one, the first path's '\n' unstripped) into a
        // pathless phantom. Only a record that owes no metadata reads a non-boundary empty as a
        // merge prefix. PR #433 review.
        if( field.empty() )
        {
            // One field of lookahead decides what this empty IS: the record boundary (the next field is
            // the marker, or the stream ends here) or a merge's prefix empty (anything else follows).
            // The held-lookahead slot is ALWAYS empty here: the top of the loop consumes it (and clears the
            // flag) before any field is examined, and the only writers — the two branches below — each
            // assign a FRESH value before the next iteration. So the field after this empty is always the
            // next one on the stream; there is no held field to prefer. A `haveLookahead ? … : …` here would
            // be dead code, and its move of `lookahead` is also what made the slot's lifetime unreadable to
            // bugprone-use-after-move (a second move in a later iteration that no reader can prove safe).
            std::string next;
            bool        haveNext = fields.next( next );
            if( !haveNext || next == kGitLogMarker )
            {
                closeRecord();
                inRecord    = true;
                wantMarker  = true;
                metaLeft    = kGitLogMetaFields;
                empties     = 0;
                havePath    = false;
                if( haveNext ) { lookahead = std::move( next ); haveLookahead = true; }
                continue;
            }
            if( wantMarker || metaLeft > 0 )
            {
                // DATA: park the lookahead and fall through — the empty field itself is delivered to
                // the state machine below as the pending metadata field it is (the empty-%ae shape).
                lookahead = std::move( next ); haveLookahead = true;
            }
            else
            {
                ++empties;   // a merge prefix (or the record's own close): skipped, but counted
                lookahead = std::move( next ); haveLookahead = true;
                continue;
            }
        }

        if( wantMarker )
        {
            wantMarker = false;
            if( field == kGitLogMarker ) { sawMarker = true; anyMarker = true; }   // anything else: a malformed stream — skip to the next boundary
            continue;
        }
        if( metaLeft > 0 )
        {
            takeGitLogMetaField( cur, walk, metaLeft, field );
            --metaLeft;
            continue;
        }

        // A raw field or a path. The first field of a REGULAR commit's change list arrives with git's '\n'
        // separator (no empty was counted since the metadata); a merge's arrives bare after its prefix empty,
        // and a merge's combined (`::`) entries never pair as a move (GitRawPathReader).
        if( !havePath )
        {
            havePath = true;
            if( empties == 0 && !field.empty() && field.front() == '\n' ) { field.erase( 0, 1 ); }
        }
        statusPaths.take( std::move( field ), empties > 0 );
    }
    if( fields.reader.silenced || fields.reader.timedOut )
    {
        walk.cut = fields.reader.silenced ? GitWalkCut::Silence : GitWalkCut::Time;   // the open record lost its tail: not visited
    }
    else if( walk.cut == GitWalkCut::None )
    {
        closeRecord();
    }
    finishGitLogWalk( pipe, walk, cutSink, anyData && !anyMarker );
    watch.finish( walk.commitsVisited, fields.reader.longestSilence, gitWalkOutcome( walk ) );
    if( use == GitHistoryUse::Signals )
    {
        noteGitHistoryCensus( walk.census );
    }
    return walk;
}

// The repo TOPLEVEL enclosing `absDir` (absolute and already realpath'd), or empty when `absDir` is not inside
// a git repo at all. realpath'd on the way out so it compares byte-for-byte with a realpath'd file path — on
// this platform `/tmp` is a symlink to `/private/tmp`, and an unresolved toplevel would fail every prefix test
// it exists for. MEMOIZED per directory, because up to six miners in this file each build their own index in one run
// — but a directory's toplevel CAN change under a long-lived MCP or LSP server (`git init` in the root or in a
// subdirectory of an outer repo, a `.git` removed, a gitfile rewritten, core.worktree edited), so each answer keeps the
// GitDiscoveryView it was computed under (gitrootfacts.h, a realpath and two stats per level) and git is asked again
// whenever the view no longer matches. A root git provably cannot see answers "" with no git child at all.
struct GitToplevelMemo
{
    std::string      top;
    GitDiscoveryView view;
};

inline std::string gitRepoToplevel( const std::string& absDir )
{
    static std::mutex                            toplevelMutex;
    static HashMap<std::string, GitToplevelMemo> toplevelByProbeDir;

    GitDiscoveryView view = gitDiscoveryView( absDir );
    if( view.provesNoRepo() )
    {
        return {};
    }
    {
        const std::lock_guard<std::mutex> lock{ toplevelMutex };
        const auto                        it = toplevelByProbeDir.find( absDir );
        if( it != toplevelByProbeDir.end() && it->second.view == view )
        {
            return it->second.top;
        }
    }

    std::string top;
    {
        // the ONE git command in this file without `-c core.quotepath=false`, deliberately: that flag governs
        // how git renders PATHSPEC OUTPUT, and `rev-parse --show-toplevel` prints the directory verbatim —
        // measured on a root spelled "répo dïr", which comes back raw and joins correctly.
        const GitCommandLines probe = gitCommandLinesStamped( absDir, gitCmd( " -C " ) + shSingleQuote( absDir ) + " rev-parse --show-toplevel 2>/dev/null",
                                                              []( const GitCommandLines& r ) { return r.status == 0 && !r.lines.empty() && r.lines.front().starts_with( '/' ); } );
        if( probe.isStarted && probe.status == 0 && !probe.lines.empty() )
        {
            char resolved[ PATH_MAX ];
            top = os::realpath( probe.lines.front().c_str(), resolved ) ? std::string{ resolved } : probe.lines.front();
        }
    }

    const std::lock_guard<std::mutex> lock{ toplevelMutex };
    toplevelByProbeDir[ absDir ] = GitToplevelMemo{ top, std::move( view ) };
    return top;
}

// ── THE DEFAULT HISTORY WINDOW'S ANCHOR: HEAD's committer date, never the wall clock ─────────────────────
//
// Every miner in this file that is handed no explicit --since falls back to a RELATIVE window spelled as a
// git approxidate: "12 months ago" (--hotspots, the map's churn lens), "18 months ago" (--cochange, --situ,
// --pr-context, --rank-by=churn), "36 months ago" (the eval oracle). git resolves all of those against the
// WALL CLOCK. That is right for a live checkout and wrong for everything else — a pinned corpus, an archived
// release, a bisect checkout, any eval, and eval corpora are pinned by definition. The whole history then
// falls outside the window, and the verbs do not report an empty window: they report NO REPOSITORY.
//
// MEASURED, which is why this exists (round-C head-to-head, RocksDB @0e2801ac3, HEAD 2024-10-17, 12,938
// commits, run 2026-09-06): `--cochange` exited 1 with "git unavailable / no history (need a git repo)" on
// that tree, while a competitor walking the same history mined 9,854 co-change edges. Both halves of that
// sentence were false — git was present and the history was there. Only the window was empty.
//
// So the DEFAULT window anchors on HEAD's own committer epoch: the same WIDTH, measured back from the commit
// the map describes instead of from the day the map was printed. An EXPLICIT --since is NEVER re-anchored;
// that value is a decision the user made, and re-anchoring it would take it away from them. That is also why
// this needs no opt-out flag — `--since="18 months ago"` reproduces the old window exactly.
//
// THREE PROPERTIES, none of them subtle:
//   * a pinned tree's history is inside its own window, always;
//   * the default window becomes a pure function of (repo, HEAD), so these verbs stop changing overnight on
//     an unchanged tree — which is what the determinism contract wanted from them all along;
//   * `window="18mo@HEAD"` names the anchor that produced it, so a reader can tell the two regimes apart.
//
// DEGRADE: no git, no HEAD, an unparseable stamp (a bare directory, a fresh `git init` with no commit) ⇒ the
// caller's literal relative value passes through UNCHANGED, exactly as before, and the stamp says `18mo`
// with no `@HEAD`. A disclosed fallback, not a silent one.

// HEAD's committer epoch, MEMOIZED per root. `gitHeadCommitEpoch` (below) is one `git log -1` popen; the
// anchor is now read by every history verb and by the window= stamp beside it, so a run would otherwise pay
// that probe a dozen times for a number that cannot change under it — the same argument gitRepoToplevel's
// memo makes, and the same shape.
inline std::int64_t gitHeadCommitEpoch( const std::string& root );
inline bool         hasEnclosingGitRepo( const std::string& root );

inline std::int64_t gitHeadCommitEpochCached( const std::string& root )
{
    static std::mutex                          anchorMutex;
    static HashMap<std::string, std::int64_t>  anchorByRoot;

    // A NON-GIT root must cost ZERO git subprocesses, not one that merely fails — test/nongitqmetricscheck.sh
    // pins that with a fake `git` on PATH that records every invocation, and this anchor read is on the path
    // of every history-windowed verb, so without the stat-based pre-check the whole rich-retrieval lane on a
    // non-repo tree grew a popen. (Found by that gate, in this lane, exactly as it was written to.)
    if( !hasEnclosingGitRepo( root ) )
    {
        return 0;
    }

    {
        const std::lock_guard<std::mutex> lock{ anchorMutex };
        const auto                        it = anchorByRoot.find( root );
        if( it != anchorByRoot.end() )
        {
            return it->second;
        }
    }
    const std::int64_t epoch = gitHeadCommitEpoch( root );

    const std::lock_guard<std::mutex> lock{ anchorMutex };
    anchorByRoot[ root ] = epoch;
    return epoch;
}

// Proleptic-Gregorian civil <-> days-since-1970, spelled out here rather than reached through gmtime_r /
// timegm: those carry a libc's local-timezone posture into a number two machines must agree on byte-for-byte,
// and the wall-clock helper below it (approxMonthsAgoEpoch) already shows what localtime does to a window.
// Howard Hinnant's public-domain algorithms, transcribed with every mixed-sign expression made explicit
// because -fsanitize=integer is on for the G1 build.
inline std::int64_t daysFromCivil( std::int64_t y, unsigned m, unsigned d )
{
    y -= ( m <= 2 ) ? 1 : 0;
    const std::int64_t era = ( y >= 0 ? y : y - 399 ) / 400;
    const unsigned     yoe = unsigned( y - era * 400 );                                       // [0, 399]
    const unsigned     doy = ( 153u * ( m > 2 ? m - 3u : m + 9u ) + 2u ) / 5u + d - 1u;       // [0, 365]
    const unsigned     doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;                        // [0, 146096]
    return era * 146097 + std::int64_t( doe ) - 719468;
}

inline void civilFromDays( std::int64_t z, std::int64_t& y, unsigned& m, unsigned& d )
{
    z += 719468;
    const std::int64_t era = ( z >= 0 ? z : z - 146096 ) / 146097;
    const unsigned     doe = unsigned( z - era * 146097 );                                    // [0, 146096]
    const unsigned     yoe = ( doe - doe / 1460u + doe / 36524u - doe / 146096u ) / 365u;     // [0, 399]
    const unsigned     doy = doe - ( 365u * yoe + yoe / 4u - yoe / 100u );                    // [0, 365]
    const unsigned     mp  = ( 5u * doy + 2u ) / 153u;                                        // [0, 11]
    d = doy - ( 153u * mp + 2u ) / 5u + 1u;                                                   // [1, 31]
    m = ( mp < 10u ) ? mp + 3u : mp - 9u;                                                     // [1, 12]
    y = std::int64_t( yoe ) + era * 400 + ( ( m <= 2 ) ? 1 : 0 );
}

// `months` calendar months before `epoch`, in UTC, normalizing an overflowing day FORWARD exactly as git's
// own approxidate does (`tm_mon -= months` then mktime, so 31 March minus one month is 3 March, not 28
// February). Mirroring that normalization is the point: the window's width must be the one git would have
// produced, with only its anchor changed.
inline std::int64_t monthsBeforeEpoch( std::int64_t epoch, unsigned months )
{
    const std::int64_t days     = ( epoch >= 0 ) ? ( epoch / 86400 ) : -( ( -epoch + 86399 ) / 86400 );   // floor-div: epoch 0 is 1970, but a repo CAN predate it
    const std::int64_t secOfDay = epoch - days * 86400;
    std::int64_t       y        = 0;
    unsigned           m        = 0;
    unsigned           d        = 0;
    civilFromDays( days, y, m, d );

    const std::int64_t monthIndex = y * 12 + std::int64_t( m ) - 1 - std::int64_t( months );
    const std::int64_t ny         = ( monthIndex >= 0 ) ? ( monthIndex / 12 ) : -( ( -monthIndex + 11 ) / 12 );
    const unsigned     nm         = unsigned( monthIndex - ny * 12 ) + 1u;                                // [1, 12]
    return ( daysFromCivil( ny, nm, 1 ) + std::int64_t( d ) - 1 ) * 86400 + secOfDay;
}

// "<N> months ago" -> N; 0 for every other shape. Deliberately NARROW: the only relative default windows in
// this tree are month windows, so a parser that also guessed at weeks/days/years would be a second source of
// truth for shapes nobody emits. An absolute date, an "@<epoch>", or a user's own --since value returns 0 and
// is therefore passed through untouched — which is what makes the resolver below idempotent.
inline unsigned relativeMonthsAgo( std::string_view s )
{
    std::size_t i = 0;
    while( i < s.size() && s[i] == ' ' )
    {
        ++i;
    }
    unsigned n = 0;
    std::size_t digits = 0;
    while( i < s.size() && s[i] >= '0' && s[i] <= '9' && n < 100000u )
    {
        n = n * 10u + unsigned( s[i] - '0' );
        ++i;
        ++digits;
    }
    if( digits == 0 || n == 0 )
    {
        return 0;
    }
    while( i < s.size() && s[i] == ' ' )
    {
        ++i;
    }
    const std::string_view rest = s.substr( i );
    return ( rest == "months ago" || rest == "month ago" ) ? n : 0u;
}

// THE default window's `--since` VALUE: `@<epoch>` anchored on HEAD when both the shape and the anchor
// resolve, else the caller's own literal, byte-for-byte unchanged. Idempotent by construction (an `@<epoch>`
// is not "<N> months ago", so a second pass cannot move an already-resolved window).
inline std::string defaultWindowSince( const std::string& root, std::string_view relativeSince )
{
    const unsigned months = relativeMonthsAgo( relativeSince );
    if( months == 0 )
    {
        return std::string{ relativeSince };
    }
    const std::int64_t headEpoch = gitHeadCommitEpochCached( root );
    if( headEpoch <= 0 )
    {
        return std::string{ relativeSince };   // no anchor to measure from — the wall clock is the honest fallback, and the stamp says so
    }
    return "@" + std::to_string( monthsBeforeEpoch( headEpoch, months ) );
}

// The stamp's half of the SAME decision, so the label and the window it labels cannot disagree: true only
// when defaultWindowSince would actually anchor for this root.
inline bool defaultWindowIsAnchored( const std::string& root )
{
    return gitHeadCommitEpochCached( root ) > 0;
}

// The window= stamp for a DEFAULT (unscoped) window: "18mo" -> "18mo@HEAD" when anchored, "18mo" when the
// anchor was unavailable and the wall clock is what produced it. One spelling, so --cochange, --hotspots,
// --rank-by=churn, --situ and the MCP twins cannot each invent their own.
inline std::string defaultWindowLabel( const std::string& root, std::string_view width )
{
    return std::string{ width } + ( defaultWindowIsAnchored( root ) ? "@HEAD" : "" );
}

// The churn SUB-window's cutoff epoch, from the SAME anchor by the SAME rule: gitCoChangeAndChurn slices a
// shorter churn horizon out of the longer co-change walk, and the two cannot be allowed to disagree about
// what "N months ago" means. 0 months ⇒ 0 ⇒ no churn slice was asked for. The no-HEAD degrade falls back to
// the wall-clock form (approxMonthsAgoEpoch, declared below) — the same value it produced before, which is
// moot in practice because a tree with no HEAD has no commits to bucket.
inline std::int64_t approxMonthsAgoEpoch( unsigned months );

inline std::int64_t defaultWindowCutoffEpoch( const std::string& root, unsigned months )
{
    if( months == 0 )
    {
        return 0;
    }
    const std::int64_t headEpoch = gitHeadCommitEpochCached( root );
    return ( headEpoch > 0 ) ? monthsBeforeEpoch( headEpoch, months ) : approxMonthsAgoEpoch( months );
}

// THE `git log` window clause for a miner that has BOTH a caller-supplied default and an optional --since
// scope: gitCommitFileSets and gitChurnCounts spelled this identically, and F1's anchor would have had to be
// threaded through both spellings. One builder, so the default window and the scoped window are resolved by
// one rule for every miner that has both.
inline std::string historyWindowArgs( const std::string& root, const SinceScope* scope, const char* defaultSince )
{
    const std::string anchored = defaultWindowSince( root, defaultSince );
    return scope ? sinceLogArgs( *scope, anchored.c_str() ) : ( "--since=" + shSingleQuote( anchored ) + " " );
}

// How this ingest spells a path versus how GIT spells the same path, for ONE root. Git's `--name-only` paths
// are relative to the repo TOPLEVEL; `ing.files[f]` is the crawl root's spelling plus the file's path under it.
// So for every file of one root:
//
//     git path( f )  ==  gitPrefix + ing.files[f].substr( indexStripPrefix.size() )
//
// where `indexStripPrefix` is the root-spelling bytes git does not use ("./", "src/", "/abs/repo/",
// "<label>/" post-M12) and `gitPrefix` is the crawl root's own position INSIDE the repo when the root is a
// SUBDIRECTORY of it ("src/"), else empty. Both come from ONE probe file whose absolute path and whose repo
// toplevel are both known facts — the offset is DERIVED, never inferred from a name collision.
//
// Why any directory-aligned split of the probe works. Write the probe as `ing.files[p] == S + r` (root
// spelling + path under the root) and its git path as `P + r`. The longest directory-aligned tail the two
// spellings share is `q + r` for some boundary-aligned suffix `q` of BOTH `S` and `P`, so this derives
// (`S` minus `q`, `P` minus `q`) instead of (`S`, `P`). Those two answers agree on every file of the root,
// because every file of one root wears the same `S`: `(S∖q) + q + r_f == S + r_f`. So the split is free and
// the total transform is exact — which is why this can be one probe rather than a vote.
//
// `isDerived == false` with `isGitRepo == true` is the honest-failure state: a repo whose offset could not be
// worked out (probe outside its own toplevel, a spelling with no directory-aligned overlap). Nothing binds for
// that root and it is disclosed once — an honest "no churn evidence" beats a plausible wrong number.
// `isGitRepo == false` is not a failure: a non-git corpus has no history to attribute, which every miner here
// already degrades on quietly, so it says nothing.
struct GitPathOffset
{
    bool        isGitRepo = false;
    bool        isDerived = false;
    std::string indexStripPrefix;   // leading bytes of ing.files[f] that git does not spell
    std::string gitPrefix;          // "" or "<dir>/" — the crawl root's path inside the repo
    std::string probePath;          // the file the derivation was taken from (for the disclosure)
    std::string repoToplevel;       // G2: the repo this root's paths are spelled against — the -C for the
                                    // one confirmation probe the NFD disclosure runs (empty ⇒ no repo)
};

inline GitPathOffset deriveGitPathOffset( const IngestResult& ing, std::uint32_t onlyRoot )
{
    GitPathOffset offset;

    // Probe order: SHALLOWEST indexed path first, then by fileId. Depth is load-bearing, not tidiness — a
    // NESTED repo (submodule, vendored checkout) sits at least one directory below the crawl root, so a file at
    // the root's own top level cannot be inside one and its `rev-parse --show-toplevel` is the OUTER repo's.
    // Probing crawl order instead would let a single submodule file hand back the submodule's toplevel and take
    // the entire root's churn with it. Files that ARE inside a nested repo then get no history from this root,
    // which is the right answer: `git log` in the outer repo names a submodule by its gitlink, never by the
    // paths inside it. Deterministic: (depth, fileId) is a total order.
    std::vector<std::pair<std::uint32_t, std::uint32_t>> probeOrder;   // (directory depth, fileId)
    probeOrder.reserve( ing.files.size() );
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( onlyRoot != UINT32_MAX && ( f >= ing.fileRoot.size() || ing.fileRoot[f] != onlyRoot ) )
        {
            continue;
        }
        probeOrder.emplace_back( std::uint32_t( std::count( ing.files[f].begin(), ing.files[f].end(), '/' ) ), f );
    }
    std::sort( probeOrder.begin(), probeOrder.end() );

    for( const auto& [ probeDepth, f ] : probeOrder )
    {
        // The probe's ABSOLUTE path, resolved through its DIRECTORY rather than through the file itself: a
        // symlinked file inside a tree resolves to wherever it points (possibly another repo entirely), while
        // its directory is the tree's own. diskPath() is the disk spelling behind a labeled multi-root id.
        const std::string& disk     = diskPath( ing, f );
        const std::size_t  slash    = disk.rfind( '/' );
        const std::string  probeDir = ( slash == std::string::npos ) ? std::string{ "." } : ( slash == 0 ? std::string{ "/" } : disk.substr( 0, slash ) );
        char               resolvedDir[ PATH_MAX ];
        if( !os::realpath( probeDir.c_str(), resolvedDir ) )
        {
            continue; // this probe is unreadable — try the next file
        }

        const std::string top = gitRepoToplevel( resolvedDir );
        if( top.empty() )
        {
            break; // not a git repo at all — no later file changes that
        }
        offset.isGitRepo    = true;
        offset.probePath    = ing.files[f];
        offset.repoToplevel = top;

        std::string topSlash{ top };
        if( topSlash.back() != '/' )
        {
            topSlash += '/';
        }

        std::string absProbe{ resolvedDir };
        if( absProbe.back() != '/' )
        {
            absProbe += '/';
        }
        absProbe += ( slash == std::string::npos ) ? disk : disk.substr( slash + 1 );
        if( absProbe.size() <= topSlash.size() || absProbe.compare( 0, topSlash.size(), topSlash ) != 0 )
        {
            break; // probe outside its own toplevel
        }

        const std::string  gitRelProbe = normalizeJoinPath( absProbe.substr( topSlash.size() ) );
        const std::string& indexProbe  = ing.files[f];

        // the longest DIRECTORY-ALIGNED tail the two spellings share (longest first: every boundary-aligned
        // start offset of the git spelling, in order)
        for( std::size_t tailStart = 0; ; )
        {
            const std::string_view tail( gitRelProbe.data() + tailStart, gitRelProbe.size() - tailStart );
            if( isBoundarySuffix( indexProbe, tail ) )
            {
                offset.isDerived        = true;
                offset.indexStripPrefix = indexProbe.substr( 0, indexProbe.size() - tail.size() );
                offset.gitPrefix        = gitRelProbe.substr( 0, tailStart );
                break;
            }
            const std::size_t nextSlash = gitRelProbe.find( '/', tailStart );
            if( nextSlash == std::string::npos )
            {
                break;
            }
            tailStart = nextSlash + 1;
        }
        break;   // ONE probe decides the root — see the split argument above
    }
    return offset;
}

// The join's DISCLOSURES (§H6 / F4). Each names a state where a number the reader is about to trust is
// SHRUNK rather than wrong, so each is stated instead of absorbed, on the two surfaces this codebase has for a
// degrade: one stderr line (which survives -DNDEBUG — the map's own `ambiguous=`/`unresolved=` gauges are
// reference-resolution counters and a churn fix must not move them) plus a DISCLOSE for the plain
// build that gates degrade paths. ONCE per process each, not once per occurrence.
//
// What is deliberately NOT disclosed: a git path that names no indexed file. That is the ordinary state of
// thousands of paths in any real history (deleted, excluded language, outside the crawl root, renamed away,
// or a case-only drift), and it is now the only thing the join does with a path it cannot spell — saying so
// per path would bury the states below in noise. Wave 1's per-path "ambiguous tie" line went with the
// tie-break that produced it: an EXACT join has no ties to break, so the tie state no longer exists to report.
//
// A SIXTH state used to hide behind that paragraph without belonging to it, and naming it is the point of this
// note: a file whose only history is a MERGE commit. Nothing about the join lost it — the join was never handed
// its path, because `git log --name-only` says nothing about a merge commit at all. So the reader of the list
// above could not have found it there: it is not a path that names no indexed file, it is an indexed file that
// no path ever named. That is a COMMAND-level loss, and it is fixed at the command (kMergeDiffArgs, top of this
// file) rather than disclosed here, because a fix beats a disclosure whenever one is available. What remains
// genuinely unmined by the walk — a merge that resolves a conflict by taking one parent's version verbatim
// (the merge authored nothing for that file), and anything unreachable from HEAD — is stated at that constant.
//
// G2 carved ONE state back out of that silence, and the carve is deliberate: a NORMALIZATION mismatch (an NFD
// filename against git's NFC) is none of those five. Every one of them is a file whose history genuinely does
// not belong to this index; a normalization mismatch is a file whose history DOES, lost entirely to a byte
// comparison, with a measured-looking zero left in its place. It is disclosed from the INDEX side (the
// decomposed name is the evidence) and confirmed against git once, so it cannot fire on a platform where the
// two spellings agree — which is what keeps it out of the noise class the paragraph above is about.
// ONE emitter, three sentences: the only thing the three states differ in is the wording, and three copies of
// "exchange the flag, print, alert" is exactly how a fourth state ends up disclosed differently from the first
// three (the clone-seam pattern this round keeps finding). `hasReported` is per-state, so each sentence is said
// once; DISCLOSE carries its OWN once-flag, and since that flag lives here it fires for the FIRST of
// these states in a process — the per-state surface is the stderr line, which is also the one that survives
// -DNDEBUG and is therefore what the gates read.
inline void noteGitJoinDegradeOnce( std::atomic<bool>& hasReported, const std::string& humanSentence )
{
    if( hasReported.exchange( true, std::memory_order_relaxed ) )
    {
        return;
    }
    rw::emitTo( stderr, "ripwire: {}\n", humanSentence.c_str() );
    DISCLOSE( "gitmine: a git-history path join was left unmade — see the stderr line naming the state and the path" );
}

inline void noteUnderivableGitJoin( const std::string& probePath )
{
    static std::atomic<bool> hasReportedUnderivableJoin{ false };
    noteGitJoinDegradeOnce( hasReportedUnderivableJoin,
                            "cannot derive how git spells the paths of the tree holding '" + probePath + "' (its repo toplevel and its indexed spelling do not line up) — "
                            "NO git history is attributed to any file of that root, so churn / co-change / ownership read as EMPTY rather than guessed" );
}

inline void noteAmbiguousGitJoin( const std::string& gitRelPath, std::uint32_t candidateCount )
{
    static std::atomic<bool> hasReportedAmbiguousJoin{ false };
    noteGitJoinDegradeOnce( hasReportedAmbiguousJoin,
                            "git-history path '" + gitRelPath + "' is the derived spelling of " + std::to_string( candidateCount )
                            + " different indexed files (two crawl roots spell one repo-relative path) — leaving it AMBIGUOUS and unresolved "
                              "(its churn / co-change / ownership is omitted, not attributed to an arbitrary same-name file)" );
}

inline void noteUnspelledIndexedFiles( const std::string& firstPath, std::uint32_t fileCount )
{
    static std::atomic<bool> hasReportedUnspelledFiles{ false };
    noteGitJoinDegradeOnce( hasReportedUnspelledFiles,
                            std::to_string( fileCount ) + " indexed file(s) do not wear their own root's path spelling (first: '" + firstPath + "') — "
                            "no git history is attributed to them, so their churn / co-change / ownership read as EMPTY rather than guessed" );
}

// G2 — the FOURTH state: a decomposed (NFD) filename whose composed (NFC) spelling is what git records.
// Names BOTH spellings, because "these two look identical and one of them is invisible to git" is precisely
// the confusion this line exists to prevent; a reader who cannot see the difference cannot act on it.
inline void noteDecomposedIndexedFiles( const std::string& indexSpelling, const std::string& gitSpelling, std::uint32_t fileCount )
{
    static std::atomic<bool> hasReportedDecomposedFiles{ false };
    noteGitJoinDegradeOnce( hasReportedDecomposedFiles,
                            std::to_string( fileCount ) + " indexed file(s) carry a DECOMPOSED (NFD) filename that git records in its COMPOSED (NFC) form "
                            "(first: indexed as '" + indexSpelling + "', git spells it '" + gitSpelling + "' — the same name, different bytes) — "
                            "this join is byte-exact, so NO git history binds to them and their churn / co-change / ownership read as EMPTY rather than guessed" );
}

// The confirmation half of G2, and the reason the disclosure above states a FACT rather than a suspicion:
// a combining mark in an indexed name only MATTERS if git spells that same file differently. So git is asked.
// `git ls-files` prints the tracked spelling; on macOS `core.precomposeunicode` also composes the pathspec we
// hand it, so an NFD argument still finds its NFC-tracked file and prints the NFC form — a different byte
// string, which is the confirmation. On a platform that records NFD, the same probe prints back exactly what
// we passed and this returns "" — correctly silent. An untracked file also returns "" (no history to lose).
// Runs at most ONCE per index build, and only when a decomposed name actually exists, so the ordinary
// pure-ASCII repo pays nothing at all.
inline std::string gitSpellingOfPath( const std::string& repoToplevel, const std::string& gitRelPath )
{
    if( repoToplevel.empty() || gitRelPath.empty() )
    {
        return {};
    }

    const GitCommandLines out = gitCommandLines( gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( repoToplevel )
                                               + " ls-files --full-name -- " + shSingleQuote( gitRelPath ) + " 2>/dev/null" );
    if( !out.isStarted || out.lines.empty() )
    {
        return {};
    }
    return gitUnquotePath( out.lines.front() );
}

// Build THE index the join reads: the git path each ingested file WOULD be spelled as → its fileId. One
// offset per root, because a workspace merges N checkouts and each has its own repo toplevel.
// `onlyRoot` != UINT32_MAX ⇒ index ONLY that root's files — one repo's history must
// never bind to a same-named file in another root. UINT32_MAX over a MERGED ingest covers every root, and the
// one thing that can then go wrong — two roots deriving the identical repo-relative path — is refused rather
// than arbitrated (UINT32_MAX stored in the map ⇒ bindGitPathToFile reports it ambiguous).
//
// Deterministic: files are visited in fileId order, so the refusal and both disclosures name the same file on
// every run regardless of hash order.
// What ONE root's pass found worth disclosing. Accumulated across roots and reported once at the end, so a
// workspace does not say the same sentence per checkout.
struct GitPathIndexNotes
{
    std::string   unspelledFirstPath;        // first indexed file that did not wear its root's spelling
    std::uint32_t unspelledFileCount     = 0;
    std::string   collidedFirstPath;         // first git path two indexed files both derive
    std::uint32_t collidedCandidateCount = 0;
    std::string   decomposedFirstKey;        // G2: first derived key carrying a combining mark (an NFD name)
    std::string   decomposedFirstToplevel;   //     the repo it belongs to — the -C for the confirmation probe
    std::uint32_t decomposedFileCount   = 0;
};

// Add ONE root's files to the index under that root's own derived offset. `rootId` == UINT32_MAX ⇒ every file
// (the single-root ingest, which carries no fileRoot at all).
inline void addRootFilesToGitPathIndex( const IngestResult& ing, std::uint32_t rootId, GitPathIndex& byGitPath, GitPathIndexNotes& notes )
{
    const GitPathOffset offset = deriveGitPathOffset( ing, rootId );
    if( !offset.isDerived )
    {
        if( offset.isGitRepo )
        {
            noteUnderivableGitJoin( offset.probePath ); // a repo we cannot spell ⇒ loud; a non-repo ⇒ nothing to say
        }
        return;
    }

    const std::size_t stripByteCount = offset.indexStripPrefix.size();
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( rootId != UINT32_MAX && ( f >= ing.fileRoot.size() || ing.fileRoot[f] != rootId ) )
        {
            continue;
        }

        const std::string& fp = ing.files[f];
        if( fp.size() <= stripByteCount || fp.compare( 0, stripByteCount, offset.indexStripPrefix ) != 0 )
        {
            if( notes.unspelledFileCount++ == 0 )
            {
                notes.unspelledFirstPath = fp;
            }
            continue;
        }

        const std::string key    = normalizeJoinPath( offset.gitPrefix + fp.substr( stripByteCount ) );

        // G2: an NFD name is a name containing a combining mark. Counted here, CONFIRMED against git once at
        // the end — the count is what makes "some of your files have no history" a number rather than a hunch.
        if( hasCombiningMark( key ) )
        {
            if( notes.decomposedFileCount++ == 0 ) { notes.decomposedFirstKey = key;  notes.decomposedFirstToplevel = offset.repoToplevel; }
        }

        const auto [ it, isNew ] = byGitPath.try_emplace( key, f );
        if( isNew || it->second == f )
        {
            continue;
        }

        it->second = UINT32_MAX;                                            // two indexed files, one git path ⇒ neither may claim it
        if( notes.collidedCandidateCount == 0 )     { notes.collidedFirstPath = key;  notes.collidedCandidateCount = 2; }
        else if( notes.collidedFirstPath == key )
        {
            ++notes.collidedCandidateCount;
        }
    }
}

inline GitPathIndex gitPathIndexOfFiles( const IngestResult& ing, std::uint32_t onlyRoot = UINT32_MAX )
{
    GitPathIndex      byGitPath;
    GitPathIndexNotes notes;
    byGitPath.reserve( ing.files.size() );

    if( onlyRoot != UINT32_MAX )
    {
        addRootFilesToGitPathIndex( ing, onlyRoot, byGitPath, notes );
    }
    else if( ing.rootLabels.empty() )
    {
        addRootFilesToGitPathIndex( ing, UINT32_MAX, byGitPath, notes ); // unmerged ingest: no fileRoot to filter on
    }
    else
    {
        for( std::uint32_t r = 0; r < std::uint32_t( ing.rootLabels.size() ); ++r )
        {
            addRootFilesToGitPathIndex( ing, r, byGitPath, notes );
        }
    }

    if( notes.unspelledFileCount )
    {
        noteUnspelledIndexedFiles( notes.unspelledFirstPath, notes.unspelledFileCount );
    }
    if( notes.collidedCandidateCount )
    {
        noteAmbiguousGitJoin( notes.collidedFirstPath, notes.collidedCandidateCount );
    }

    // G2: the ONE confirmation probe, and only when a decomposed name exists — a pure-ASCII repo never runs it.
    // Silence when git spells the file the way we do (a platform that records NFD) or when it does not track
    // the file at all (nothing to lose): a disclosure that fires on a state with no consequence is noise, and
    // noise is what made the other five states deliberately silent in the first place.
    if( notes.decomposedFileCount )
    {
        const std::string gitSpelling = gitSpellingOfPath( notes.decomposedFirstToplevel, notes.decomposedFirstKey );
        if( !gitSpelling.empty() && gitSpelling != notes.decomposedFirstKey )
        {
            noteDecomposedIndexedFiles( notes.decomposedFirstKey, gitSpelling, notes.decomposedFileCount );
        }
    }
    return byGitPath;
}

// What ONE git-history path binds to. EXACT: the path is C-unquoted, put through the one shared
// normalisation, and looked up. `fileId == UINT32_MAX` ⇒ nothing bound — either no indexed file spells this
// path (the ordinary case: deleted, excluded, outside the crawl root, renamed away, or a case-only drift) or
// two roots spell it identically, which `isAmbiguous()` distinguishes. There is no third answer and no fuzzy
// answer; that absence IS §H6's fix (see GitPathIndex).
//
// C-unquoting happens HERE rather than per caller. The churn tally and the changed mask used to skip it "for
// byte-identity", which under a fuzzy join merely meant such paths dropped silently; under an exact join it is
// the difference between a quoted path resolving and not, so the seam owns it and every caller gets it.
struct GitPathBinding
{
    std::uint32_t fileId             = UINT32_MAX;
    bool          isRefusedAmbiguous = false;   // the path is derived by 2+ indexed files ⇒ refused, and disclosed at index build

    bool isResolved()  const noexcept { return fileId != UINT32_MAX; }
    bool isAmbiguous() const noexcept { return isRefusedAmbiguous; }
};

inline GitPathBinding bindGitPathToFile( const GitPathIndex& byGitPath, const std::string& rawGitPath )
{
    GitPathBinding binding;
    const auto     it = byGitPath.find( normalizeJoinPath( gitUnquotePath( rawGitPath ) ) );
    if( it == byGitPath.end() )
    {
        return binding;
    }
    if( it->second == UINT32_MAX ) { binding.isRefusedAmbiguous = true;  return binding; }
    binding.fileId = it->second;
    return binding;
}

// Resolve `rawGp` (a git repo-relative path, possibly C-quoted) to one ingested fileId, or UINT32_MAX. A pure
// function of (byGitPath, rawGp) with no side effects: the three states worth disclosing are all properties of
// the INDEX and are disclosed once when it is built, not once per lookup — so this is the thin sugar the five
// stream miners share.
inline std::uint32_t resolveGitPath( const GitPathIndex& byGitPath, const std::string& rawGp )
{
    return bindGitPathToFile( byGitPath, rawGp ).fileId;
}

// Mark the ingested files a git CHANGED-PATH list names (§H6). A mask, not a tally, so the consequence of a
// wrong join differs and was just as wrong: the bare boundary-suffix test let a root-level `util.cpp` mark
// every `*/util.cpp` in the tree, and --map-diff reported changed="2" where git changed exactly ONE file —
// seeding its diff teleport from a file nobody touched. Each changed path now marks the ONE file whose own
// derived git spelling it is, or nothing.
//
// F4: the earlier fix kept a fuzzy fallback and marked ALL candidates of a TIE, arguing a mask should not drop
// a real change. That argument only holds for candidates the evidence actually implicates — and a bare
// basename implicates every deeper path, which is how the over-mark was born. With the offset derived there is
// nothing to arbitrate: an unresolvable changed path is a path outside the crawl root or absent from the index,
// and marking a same-named stranger for it is the defect, not the recall.
// `outMask` must already be sized to ing.files.size(); `onlyRoot` != UINT32_MAX ⇒ mark only that root's files.
// The walk both the mask and the tally are: build the index once, resolve every entry, hand the caller the ONE
// file each entry binds to. Spelled once because the two used to be the same twelve lines twice — which is how
// they came to carry the same "first match in the bucket wins" defect twice (§H6) — and because an empty input
// must skip the offset probe in BOTH, not just whichever one remembered to.
// `entries` is any range whose element is a git path (a changed-path list) or a (git path, value) pair (a churn
// tally); `apply( fileId, entry )` does the caller's one distinct thing with it.
inline const std::string& gitPathOfEntry( const std::string& gitRelPath RW_LIFETIMEBOUND ) noexcept { return gitRelPath; }
template<typename Key, typename Value>   // Key covers both pair<string,V> (unordered_dense) and pair<const string,V>
inline const std::string& gitPathOfEntry( const std::pair<Key, Value>& tallyEntry RW_LIFETIMEBOUND ) noexcept { return tallyEntry.first; }

template<typename Entries, typename Apply>
inline void forEachBoundGitPath( const Entries& entries, const IngestResult& ing, std::uint32_t onlyRoot, Apply&& apply )
{
    if( entries.empty() )
    {
        return; // nothing to join ⇒ do not even probe for the offset
    }

    const GitPathIndex byGitPath = gitPathIndexOfFiles( ing, onlyRoot );
    for( const auto& entry : entries )
    {
        const std::uint32_t fileId = resolveGitPath( byGitPath, gitPathOfEntry( entry ) );
        if( fileId != UINT32_MAX )
        {
            apply( fileId, entry );
        }
    }
}

inline void markChangedFilesFromGitPaths( const std::vector<std::string>& changedPaths, const IngestResult& ing,
                                          std::vector<char>& outMask, std::uint32_t onlyRoot = UINT32_MAX )
{
    ASSUME( outMask.size() == ing.files.size() );
    forEachBoundGitPath( changedPaths, ing, onlyRoot,
                         [ & ]( std::uint32_t fileId, const std::string& ) { outMask[ fileId ] = 1; } );
}

// Map a per-git-path churn tally onto ingested fileIds (§H6). THE ONE mapper: this file's
// resolveCommitStream (the --for / --metrics churn= lens) and main.cpp's gitChurnCounts (--hotspots) carried
// the same loop twice, and therefore the same "first match in the bucket wins" defect twice.
//
// Driven by the counted PATHS, not by the files. Each path's count goes to the ONE file whose own derived git
// spelling it is, so a path can never be counted twice AND a file can never receive a count that is not its
// own history: with the offset derived, "the file this path names" and "a file with the same basename" have
// stopped being the same question. The phantom that outlived the first fix — a DELETED root `zeta.cpp`'s 6
// commits landing on `a/zeta.cpp`, which had none in the window, because a deleted file leaves no TIE to
// refuse — cannot be spelled here any more: `zeta.cpp` is not `a/zeta.cpp`, and no candidate list exists to
// pick a runner-up from.
//
// `outChurn` must already be sized to ing.files.size(); a file with no in-window commit keeps its 0, and that 0
// is now a MEASURED zero rather than an absence of evidence — unless the whole root's join could not be made,
// which is the one state the index discloses and which surfaces as `window="… (no churn evidence)"`.
// `onlyRoot` != UINT32_MAX ⇒ write only files of that root (multi-root §5 per-root isolation).
// Deterministic despite the unordered tally: at most one KEY per file exists, and the max() guard makes the one
// pathological case (two raw spellings normalising to one key) order-independent instead of last-write-wins.
inline void mapChurnCountsOntoFiles( const HashMap<std::string, std::uint32_t>& churnCounts, const IngestResult& ing,
                                     std::vector<std::uint32_t>& outChurn, std::uint32_t onlyRoot = UINT32_MAX )
{
    ASSUME( outChurn.size() == ing.files.size() );
    forEachBoundGitPath( churnCounts, ing, onlyRoot,
                         [ & ]( std::uint32_t fileId, const auto& tallyEntry )
                         { outChurn[ fileId ] = std::max( outChurn[ fileId ], tallyEntry.second ); } );   // never a sum: two distinct git paths would invent commits
}

// Per-commit sets of changed files (resolved to ingested file ids), for co-change mining. Commits larger
// than maxFiles are dropped — bulk renames / reformats / license sweeps destroy the coupling signal.
// onlyRoot (multi-root): != UINT32_MAX ⇒ resolve this repo's paths ONLY against
// files of that root (ing.fileRoot) — one repo's history must never suffix-match a same-named file in
// another root. Default = all files (single-root behavior, byte-identical).
//
// Shared stream core for the per-commit changed-file-set miners: run `git log <windowArgs> --name-only`
// and resolve each commit's paths to ingested fileIds (the ONE exact git-path join), keeping sets of
// 1..maxFiles files. `windowArgs` is the caller-built window clause — "--since='DATE' ", "'<sha>..' ", or
// "-N " (trailing space required, exactly as sinceLogArgs emits). Extracted (B3) so gitCommitFileSets
// (date/rev windows) and gitRecentCommitFileSets (last-N-commits window) share ONE parser instead of
// cloning it; gitCommitFileSets' behavior is byte-identical to its pre-extraction form.
// What the window held and what this parser threw away for exceeding `maxFiles`. A dropped bulk commit is
// invisible downstream — the co-change boost simply never sees that evidence — so the caller that discloses
// the cut (kCoBoostMaxFilesPerCommit) needs the numbers from here. One struct, so the miners keep an arity.
struct CommitWindowCensus
{
    std::uint32_t commits     = 0;   // commits in the window with at least one INDEXED file
    std::uint32_t bulkDropped = 0;   // of those, the ones dropped for touching more than maxFiles of them
};

// The per-commit keep/drop decision, lifted out of gitLogFileSets so the census lives beside the rule it
// counts and the parser stays a parser. `cur` is consumed (sorted, deduped, then cleared).
inline void recordCommitFileSet( std::vector<std::uint32_t>& cur, std::size_t maxFiles,
                                 std::vector<std::vector<std::uint32_t>>& sets, CommitWindowCensus* census )
{
    rw::sortutil::sortUnique( cur );
    if( cur.empty() )
    {
        cur.clear();
        return;
    }
    if( census )
    {
        ++census->commits;
    }
    if( cur.size() <= maxFiles )
    {
        sets.push_back( cur ); // keep 1..max (freq needs size-1 too)
    }
    else if( census )
    {
        ++census->bulkDropped;
    }
    cur.clear();
}

// `outCensus` is optional and left alone when null; every caller that passes nothing is byte-identical. `outHistory` (optional) receives
// THIS walk's own WHOSE HISTORY census — the process sink keeps only the maximum over every walk, which a long-lived server never resets.
inline std::vector<std::vector<std::uint32_t>> gitLogFileSets( const std::string& root, const IngestResult& ing, const std::string& windowArgs, std::size_t maxFiles,
                                                               std::uint32_t onlyRoot = UINT32_MAX, CommitWindowCensus* outCensus = nullptr,
                                                               GitHistoryCensus* outHistory = nullptr )
{
    std::vector<std::vector<std::uint32_t>> sets;

    // the index is built BEFORE the log pipe opens: it runs a git probe of its own, and nesting that inside an
    // open --name-only pipe would leave a filled pipe buffer waiting on us while we wait on the probe.
    const GitPathIndex byGitPath = gitPathIndexOfFiles( ing, onlyRoot );

    std::vector<std::uint32_t> cur;
    const auto flush = [ & ]() { recordCommitFileSet( cur, maxFiles, sets, outCensus ); };
    const GitLogWalk walk = forEachGitLogRecord( root, windowArgs, GitWalkKind::Cochange, [ & ]( const GitLogRecord& rec )
    {
        for( const std::string& p : rec.paths )
        {
            const std::uint32_t f = resolveGitPath( byGitPath, p );
            if( f != UINT32_MAX )
            {
                cur.push_back( f );
            }
        }
        flush();
    } );
    if( outHistory )
    {
        *outHistory = walk.census;
    }
    return sets;
}

// Per-commit sets of changed files over a --since window (see gitLogFileSets for the parsing contract).
// `scope`: nullptr (default) reproduces the pre-flag behavior byte-for-byte — `--since=<since>` (a fixed
// default date) is used exactly as before; a non-null *inactive* scope ALSO falls back to `<since>`; a
// non-null *active* scope overrides `since` with the resolved --since=REV|DATE window (sinceLogArgs).
// `outCensus` (optional) receives what the window held and what the maxFiles cut dropped, for a caller that discloses it.
inline std::vector<std::vector<std::uint32_t>> gitCommitFileSets( const std::string& root, const IngestResult& ing, const char* since, std::size_t maxFiles, const SinceScope* scope = nullptr,
                                                                  std::uint32_t onlyRoot = UINT32_MAX, CommitWindowCensus* outCensus = nullptr )
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: gitCommitFileSets (git log --name-only popen)" );
    return gitLogFileSets( root, ing, historyWindowArgs( root, scope, since ), maxFiles, onlyRoot, outCensus );
}

// B3 (co-change prior boost): per-commit changed-file sets over the LAST `commitCount` commits reachable
// from HEAD — a commit-COUNT window, deliberately NOT a date window: (1) it is a pure function of the
// checked-out tree state (same repo@HEAD ⇒ same sets on any machine on any day — the det-gate posture;
// a "18 months ago" approxidate drifts with the wall clock), and (2) it stays meaningful on HISTORICAL
// checkouts (a repo pinned to a 2024 base commit has nothing inside a wall-clock window measured in 2026,
// which is exactly the LocBench-eval shape). Degrades to empty on no-git / no-history, like every miner here.
inline std::vector<std::vector<std::uint32_t>> gitRecentCommitFileSets( const std::string& root, const IngestResult& ing, std::uint32_t commitCount, std::size_t maxFiles,
                                                                        std::uint32_t onlyRoot = UINT32_MAX, CommitWindowCensus* outCensus = nullptr,
                                                                        GitHistoryCensus* outHistory = nullptr )
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: gitRecentCommitFileSets (co-change boost window)" );
    return gitLogFileSets( root, ing, "-" + std::to_string( commitCount ) + " ", maxFiles, onlyRoot, outCensus, outHistory );
}

// git's approxidate for "<months> months ago" is calendar-month subtraction from the current local time
// (date.c: tm_mon -= months, normalize); mirror it with localtime/mktime so a self-computed churn cutoff
// tracks what `git log --since="<months> months ago"` would use, to within the (sub-second) gap between the
// two clock reads — far tighter than the minutes-to-hours spacing of real commits, so no commit is ever
// bucketed differently. Used by gitCoChangeAndChurn to slice the shorter churn window out of the longer
// co-change walk in ONE popen (A4-P6). NOT for the det-gate paths (those anchor on HEAD's committer epoch).
inline std::int64_t approxMonthsAgoEpoch( unsigned months )
{
    const std::time_t now = std::time( nullptr );
    std::tm           tmv{};
    os::localtime_r( &now, &tmv );
    tmv.tm_mon -= int( months );                   // calendar-month subtraction (git approxidate semantics)
    return std::int64_t( std::mktime( &tmv ) );    // mktime normalizes the month/year underflow, like git
}

// The RAW, per-commit (epoch, changed-paths) stream from ONE `git log --name-only` walk
// over `coSince`: the parsed-but-UNRESOLVED form gitCoChangeAndChurn needs. Split out of that function so
// it can be MEMOIZED (quality::gitRawCommitStreamCached) independent of any particular ingest's fileId
// space — paths stay raw repo-relative strings here; resolveCommitStream (below) resolves them against a
// CALLER-supplied `ing` fresh on every call. Committed-history-only by construction (git log never sees
// working-tree state), which is exactly what makes this cacheable: two calls with the SAME (repo, coSince)
// against a DIFFERENT current `ing` (a dirty file added/removed since the cache was written) still resolve
// correctly, because resolution — not this raw walk — is where `ing` enters.
struct RawCommitStream
{
    struct Commit { std::int64_t epoch = 0; std::vector<std::string> paths; };
    std::vector<Commit> commits;
    // K51: the walk COULD NOT BE READ (git would not start, or exited non-zero part-way) — as against "read, and the
    // window holds no commit". `commits` is then empty or a prefix, never a measurement, and the memoizing caller
    // must not store it: an empty stream cached under the (repo, HEAD, window) key silenced churn=/amp= until HEAD moved.
    bool unread = false;
    // Why, when `unread`: git never ran (no popen, or the shell could not find/execute it: exit 127/126) — `commits` is
    // empty — as against git ran and stopped part-way, `commits` the newest-first prefix it printed before it died.
    bool notRun = false;
    // git's decoded exit code (WEXITSTATUS), -1 when it did not exit normally or never started; 0 on a clean read.
    int exitCode = 0;
    // The budget ended the walk (GitWalkCut above): `commits` is the newest part of the window, disclosed, and cached with this set.
    GitWalkCut cut = GitWalkCut::None;
    // What the walk's history policy left out or followed (WHOSE HISTORY): the stream already reflects it, so a cached
    // stream carries it too, and the qchurn key carries the bot policy it was read under (quality.h).
    GitHistoryCensus census;
};

inline RawCommitStream gitLogNameOnlyRaw( const std::string& root, const std::string& coSince )
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: gitLogNameOnlyRaw (git log --name-only popen)" );
    RawCommitStream out;
    // F1: HEAD-anchored when `coSince` is a default month window (defaultWindowSince resolves it)
    const std::string extraArgs = "--since=" + shSingleQuote( defaultWindowSince( root, coSince ) ) + " ";
    const GitLogWalk walk      = forEachGitLogRecord( root, extraArgs, GitWalkKind::Churn, [ & ]( const GitLogRecord& rec )
    {
        out.commits.push_back( RawCommitStream::Commit{ rec.committerTs, rec.paths } );
    }, GitWalkCutDisclosure::CarriedByCaller );   // main.cpp's amp=/churn= block turns it into history_unread
    // K51: git died (a missing or corrupt object, a bad ref) — the records above are a prefix, not the
    // window — or the shell never ran it (127: not on PATH, 126: not executable), and there are none.
    out.unread   = walk.unread;
    out.notRun   = walk.notRun;
    out.exitCode = walk.exitCode;
    out.cut      = walk.cut;
    out.census   = walk.census;
    return out;
}

// Y2 — the cheap freshness PROBE for a wall-clock-relative `coSince` window (e.g. "18 months ago"): the sha
// of the OLDEST commit git currently considers inside that window. Unlike gitLogNameOnlyRaw this skips
// --name-only entirely (no per-commit diff/path listing — just commit shas), so it is a small fraction of
// the 431 ms walk it guards. `coSince` is resolved against WALL-CLOCK now() by git's own approxidate parser,
// so the window's boundary — and therefore this sha — silently drifts by one day at a time even with HEAD
// unchanged; probing it fresh on every call (cheaply) and folding it into the qchurn cache key is what lets
// that key be (repo, HEAD sha, coSince, boundarySha) instead of (repo, HEAD sha, coSince) alone, which would
// serve a yesterday-computed answer past the day it silently expired. Empty on no-git/empty window (that
// degrade is fine — an empty window has nothing to drift, and gitLogNameOnlyRaw degrades identically).
inline std::string gitWindowBoundarySha( const std::string& root, const std::string& coSince )
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: gitWindowBoundarySha (cheap window-drift probe)" );
    // G3: the shared reader, not a private `char buf[128]` + fgets accumulate. `| tail -1` already reduces
    // the output to one line, so `.back()` is that line; gitCommandLines has already stripped its CR/LF tail.
    const std::string since = defaultWindowSince( root, coSince );   // F1: the probe must resolve the window it guards, by the same rule
    const std::string cmd   = gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root )
                            + " log --no-ext-diff --no-textconv --since=" + shSingleQuote( since )
                            + ( gitWalkMaxCommits() == 0 ? std::string{} : " -n " + std::to_string( gitWalkMaxCommits() + 1 ) )   // the walk it guards never reads past this
                            + " --format=%H 2>/dev/null | tail -1";
    // C1-STAMP: recorded only for a HEAD-anchored window ("@<epoch>": a pure function of the history the record keys), and
    // only when it names a commit — `| tail -1` exits 0 whatever git did, so an empty answer is never trusted to be one.
    const bool            isAnchored = since.starts_with( '@' );
    const GitCommandLines res        = gitCommandLinesStamped( root, cmd, [ isAnchored ]( const GitCommandLines& r )
    {
        return isAnchored && !r.lines.empty() && isBareCommitSha( r.lines.back() );
    } );
    if( !res.isStarted || res.lines.empty() )
    {
        return {};
    }
    return res.lines.back();
}

// Resolve a RawCommitStream against the CURRENT `ing` (+ `onlyRoot`) into the same (sets, churn) shape
// gitCoChangeAndChurn has always returned — pure in-memory work (basename/suffix matching + a churn tally),
// no subprocess. Split out (Y2) so the cached path (quality::resolveHistoryWalk) and the uncached
// path (gitCoChangeAndChurn, below) share ONE resolver instead of two copies that could drift.
inline std::vector<std::vector<std::uint32_t>> resolveCommitStream(
    const RawCommitStream& raw, const IngestResult& ing, std::size_t maxFiles,
    std::int64_t churnCutoff, std::vector<std::uint32_t>* outChurn, std::uint32_t onlyRoot = UINT32_MAX )
{
    std::vector<std::vector<std::uint32_t>> sets;
    if( outChurn )
    {
        outChurn->assign( ing.files.size(), 0u ); // always sized (even on an empty stream)
    }
    if( raw.commits.empty() )
    {
        return sets; // nothing to resolve ⇒ do not even probe for the offset
    }

    // the git-path index over ingested files → fileId — THE shared builder, so this miner and gitCommitFileSets
    // cannot drift on which files are indexable or on how a git path is spelled.
    const GitPathIndex byGitPath = gitPathIndexOfFiles( ing, onlyRoot );
    const auto         resolve   = [ & ]( const std::string& gp ) { return resolveGitPath( byGitPath, gp ); };

    // churn: raw repo-relative path → #in-window commits touching it (identical to gitChurnCounts' `counts`).
    HashMap<std::string, std::uint32_t> churnCounts;

    for( const RawCommitStream::Commit& c : raw.commits )
    {
        const bool inChurnWindow = ( outChurn && churnCutoff != 0 && c.epoch >= churnCutoff );   // slice the churn sub-window off the same stream
        std::vector<std::uint32_t> cur;
        for( const std::string& p : c.paths )
        {
            if( inChurnWindow )
            {
                ++churnCounts[p]; // churn tally: raw path (gitChurnCounts parity)
            }
            const std::uint32_t f = resolve( p );               // co-change: resolve to fileId
            if( f != UINT32_MAX )
            {
                cur.push_back( f );
            }
        }
        rw::sortutil::sortUnique( cur );
        if( cur.size() >= 1 && cur.size() <= maxFiles )
        {
            sets.push_back( std::move( cur ) ); // keep 1..max (freq needs size-1 too)
        }
    }

    // Map churn raw-path counts onto ingested fileIds — the SHARED specificity-ordered mapper (§H6), the same
    // one main.cpp's gitChurnCounts uses. Still no C-unquote on this side (gitChurnCounts does not either;
    // preserved for byte-identity — A4-F13 covers the co-change/ownership resolvers, not this tally).
    if( outChurn )
    {
        mapChurnCountsOntoFiles( churnCounts, ing, *outChurn, onlyRoot );
    }
    return sets;
}

// A4-P6: ONE `git log --name-only` popen yielding BOTH the per-commit co-change file-sets (over `coSince`,
// commits capped at `maxFiles` — BYTE-IDENTICAL to gitCommitFileSets(coSince, maxFiles) with no scope) AND,
// when `outChurn`!=null, per-file commit counts over the SHORTER `churnMonths`-month sub-window
// (BYTE-IDENTICAL to gitChurnCounts("<churnMonths> months ago")). The commit-file-sets walk already streams
// every path occurrence, so a per-file count over the same stream IS the churn — this folds the two
// subprocesses the --for path used to spawn (18-month sets + 12-month churn) into ONE 18-month walk, bucketed
// by each commit's committer epoch so each number keeps its OWN horizon. The stream carries `%ct` on the
// marker line ("__C__ <epoch>"); adding the epoch changes no file line, so the co-change sets are identical to
// gitCommitFileSets'. Churn counts raw repo-relative path occurrences of in-window commits and suffix-maps
// them to fileIds exactly as gitChurnCounts does (no C-unquote there either — same A4-F13 behavior, preserved
// for identity). Degrades cleanly: no git → empty sets + all-zero churn. Determinism note (F1): `churnMonths`
// now resolves through defaultWindowCutoffEpoch — HEAD's committer epoch, the same anchor the co-change
// window itself uses — so the two horizons sliced out of ONE walk cannot disagree, and neither drifts
// overnight. It falls back to approxMonthsAgoEpoch (wall-clock) only when there is no HEAD to anchor on.
//
// This UNCACHED form is now a thin raw-walk + resolve composition (below) — kept as-is for
// any caller that doesn't want the memoized path. The two rich-verb call sites (main.cpp's --metrics/--for
// amp=/churn= computation) go through quality::gitRawCommitStreamCached + resolveHistoryWalk instead, which memoize exactly
// the expensive part (gitLogNameOnlyRaw) this function also calls.
inline std::vector<std::vector<std::uint32_t>> gitCoChangeAndChurn(
    const std::string& root, const IngestResult& ing, const char* coSince, std::size_t maxFiles,
    unsigned churnMonths = 0, std::vector<std::uint32_t>* outChurn = nullptr,
    std::uint32_t onlyRoot = UINT32_MAX )   // multi-root §5: resolve ONLY against files of that root
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: gitCoChangeAndChurn (single git log --name-only popen)" );
    const RawCommitStream raw = gitLogNameOnlyRaw( root, coSince );
    return resolveCommitStream( raw, ing, maxFiles, defaultWindowCutoffEpoch( root, churnMonths ), outChurn, onlyRoot );
}

// ── short-horizon churn (code rewritten again within two weeks of landing, whoever wrote it; prevalence: docs/LINEAGE.md) ──
//
// Per-file commit count within a `days`-wide window measured DETERMINISTICALLY from git commit timestamps —
// specifically `HEAD_commit_epoch − commit_epoch ≤ days·86400`, NOT the system wall clock. Anchoring the
// window at HEAD's own commit time (git's committer epoch, %ct) keeps the result byte-stable for a fixed tree
// state (the det-gate requirement): the same repo at the same HEAD yields the same counts on every run and
// machine, unlike a `--since="2 weeks ago"` approxidate which drifts with today's date. Returns a per-fileId
// count vector sized to ing.files (0 for files with no in-window commit / unresolvable path).
//
// Deterministic + degrade-don't-throw: no git / no HEAD / popen failure → an all-zero vector (caller treats
// it as "no short-horizon signal", never a crash). `git log` file paths are resolved to fileIds by the same
// basename-suffix matcher gitCommitFileSets uses, so a moved-into-tree path resolves identically.
// HEAD's committer epoch — THE deterministic "now" every age-measuring miner here anchors on, in ONE place
// so two of them cannot disagree about what "today" means. 0 ⇒ no git / no HEAD / an unparseable stamp;
// every caller treats that as "no history signal" and degrades, never as epoch zero.
//
// Extracted (P0-4) from gitFileCommitCountsInDayWindow, whose behavior is unchanged — it was the only
// anchor reader until the decayed-churn prior needed the same number, and a second copy of this is exactly
// how one surface ends up measuring age from HEAD while its sibling measures it from the wall clock.
inline std::int64_t gitHeadCommitEpoch( const std::string& root )
{
    // G3: the shared reader. `log -1 --format=%ct` prints exactly one line, so the first is the whole
    // answer; gitCommandLines strips the CR/LF tail, and the trailing-space strip is kept for the value.
    // GIT-SPAWN-DIET-2: a one-shot CLI run reads it once (gitcallmemo.h; --quality-delta asked it three times). The first line
    // is what is remembered — every reading below uses that line and nothing else — and a read the exit path cut is not.
    const std::string        cmd = gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root ) + " log --no-ext-diff --no-textconv -1 --format=%ct HEAD 2>/dev/null";
    const gitcallmemo::Ran   res = gitcallmemo::remembered( root, cmd, [ &root, &cmd ]
    {
        const GitCommandLines lines = gitCommandLinesStamped( root, cmd, []( const GitCommandLines& r )
        {
            return r.status == 0 && r.lines.size() == 1 && std::strtoll( r.lines.front().c_str(), nullptr, 10 ) > 0;
        } );
        return gitcallmemo::Ran { lines.status, lines.isStarted && !lines.lines.empty() ? lines.lines.front() : std::string(), !lines.abandoned };
    } );
    if( res.out.empty() )
    {
        return 0;
    }
    std::string out = res.out;
    while( !out.empty() && out.back() == ' ' )
    {
        out.pop_back();
    }
    if( out.empty() )
    {
        return 0;
    }
    const std::int64_t epoch = std::strtoll( out.c_str(), nullptr, 10 );
    return epoch > 0 ? epoch : 0;
}

// `windowUnreadOut` (hwh-fix4, N1): set when the walk ended (budget, failed or not started git) before it passed the
// window floor, so a count can be short of the truth and a file under the threshold is not known to be cold. A walk
// that ends past the floor read every window commit and does not set it; no history at all (no HEAD epoch) does not.
// A walk that stopped (cut, failed, not started) before it read a record older than the window floor.
inline bool gitWalkStoppedAboveFloor( const GitLogWalk& walk, bool passedFloor ) noexcept
{
    return ( walk.unread || walk.cut != GitWalkCut::None ) && !passedFloor;
}

inline std::vector<std::uint32_t> gitFileCommitCountsInDayWindow( const std::string& root, const IngestResult& ing, std::uint32_t days,
                                                                  bool* windowUnreadOut = nullptr )
{
    bool  unreadSink = false;
    bool& unread     = windowUnreadOut ? *windowUnreadOut : unreadSink;
    unread           = false;
    PROFILE_SCOPE_DESCRIBE( "gitmine: gitFileCommitCountsInDayWindow (short-horizon churn)" );
    std::vector<std::uint32_t> counts( ing.files.size(), 0 );
    if( ing.files.empty() )
    {
        return counts;
    }

    // HEAD's committer epoch — the window anchor (deterministic; system now() is never consulted).
    const std::int64_t headEpoch = gitHeadCommitEpoch( root );
    if( headEpoch <= 0 )
    {
        return counts;
    }
    const std::int64_t cutoff = headEpoch - std::int64_t( days ) * 86400;   // window floor (inclusive)

    // the exact git-path resolver — the shared builder + the shared binding, same as every miner here.
    const GitPathIndex byGitPath = gitPathIndexOfFiles( ing );
    const auto         resolve   = [ & ]( const std::string& gp ) { return resolveGitPath( byGitPath, gp ); };

    // Stream `git log --name-only` through the shared NUL-framed reader: one record per commit, its
    // committer epoch in hand. A commit counts once per file it touches, iff its epoch is within
    // [cutoff, headEpoch].
    std::vector<std::uint32_t> cur;   // this commit's resolved fileIds (dedup before tally)
    bool passedFloor = false;         // a record older than the window was read: every window commit came before it
    const GitLogWalk walk = forEachGitLogRecord( root, "", GitWalkKind::DayWindow, [ & ]( const GitLogRecord& rec )
    {
        passedFloor |= ( rec.committerTs > 0 ) & ( rec.committerTs < cutoff );   // branch-free: a parsed epoch below the floor
        if( rec.committerTs < cutoff || rec.committerTs > headEpoch )
        {
            return;   // out of window: this commit's files do not count
        }
        for( const std::string& gp : rec.paths )
        {
            const std::uint32_t f = resolve( gp );
            if( f != UINT32_MAX )
            {
                cur.push_back( f );
            }
        }
        rw::sortutil::sortUnique( cur );
        for( std::uint32_t f : cur )
        {
            ++counts[f];
        }
        cur.clear();
    } );
    unread = gitWalkStoppedAboveFloor( walk, passedFloor );
    return counts;
}

// --rank-by=churn teleport: weight each symbol by its file's git change-frequency (commits touching it in
// the window), Laplace-smoothed (+1) so every symbol keeps positive mass. Frequently-edited code is a
// proven "what matters here" prior. No git / no history → uniform (degrades cleanly). Deterministic (for
// the default window, or an active REV `scope`; a date `scope` is wall-clock-relative by construction).
// shared Laplace-smoothed churn→teleport core: per-file commit frequency → a Σ=1-able symbol prior
// (+1 smoothing keeps every symbol positive). !anyHistory ⇒ uniform (the no-git degrade both callers share).
//
// §B2.2: "uniform" means the caller is handed the STRUCTURAL ranking under a churn label — the ranks come out
// byte-identical to --rank-by=pagerank. That is a legitimate degrade and a misleading answer at the same time,
// so it is disclosed at the seam that produces it (both callers inherit the alert) AND reported up through
// `outHasChurnEvidence`, so the emitting verb can put it in the stamp a reader actually sees — the alert alone
// is compiled out under -DNDEBUG.
inline std::vector<float> churnPriorFromFreq( const IngestResult& ing, const std::vector<std::uint32_t>& freq, bool anyHistory )
{
    const std::size_t N = ing.symbols.size();
    std::vector<float> p( N, N ? 1.0f / float( N ) : 0.f );
    if( N == 0 || !anyHistory )
    {
        if( !anyHistory )
        {
            DISCLOSE( "gitmine: the churn window mined no commits — the churn prior is UNIFORM, so the ranking is the structural one" );
        }
        return p;
    }
    double tot = 0.0;
    for( const Symbol& s : ing.symbols )
    {
        tot += double( freq[s.fileId] ) + 1.0;
    }
    if( tot <= 0.0 )
    {
        return p;
    }
    for( const Symbol& s : ing.symbols )
    {
        p[s.id] = float( ( double( freq[s.fileId] ) + 1.0 ) / tot );
    }
    return p;
}

// The merge-bomb rule's threshold for the churn rankers: a commit touching more than this many INDEXED files is skipped
// (bulk renames / reformats / license sweeps / wide merges destroy the signal). kChurnDecayRankLegend and the compact
// `merge_bombs_skipped=` reading spell the number in prose, so a change here moves both (the static_assert beside
// the legend pins that). It sits ABOVE churnTeleport's own comment because its first consumer is churnTeleport's
// body: moving it here split that comment in two, which left "the emitting verb needs that fact to stamp it"
// dangling and orphaned the sentence that finishes it.
inline constexpr std::size_t kChurnMergeBombMaxFiles = 100;   // the churn rankers' merge-bomb rule; skipped commits are disclosed as <recent merge_bombs_skipped=>

// `outHasChurnEvidence` (§B2.2, optional): false ⇒ the window mined NOTHING and the returned prior is uniform,
// i.e. the caller's "churn-ranked" map is the structural one. The emitting verb needs that fact to stamp it
// (see churnWindowStamp); nullptr keeps every pre-existing call byte-identical.
inline std::vector<float> churnTeleport( const std::string& root, const IngestResult& ing, const char* since = "18 months ago", const SinceScope* scope = nullptr,
                                         bool* outHasChurnEvidence = nullptr )
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: churnTeleport (rank-by=churn)" );
    std::vector<std::uint32_t> freq( ing.files.size(), 0 );
    // The SAME merge-bomb threshold the decayed walk names (main.cpp's churn-decay call passes it by name and claims
    // parity in a comment): a literal here is that claim written twice, and the second copy is the one that rots.
    const auto sets = gitCommitFileSets( root, ing, since, kChurnMergeBombMaxFiles, scope );   // keep refactors, drop merge-bombs
    for( const auto& set : sets )
    {
        for( const std::uint32_t f : set )
        {
            ++freq[f];
        }
    }
    if( outHasChurnEvidence )
    {
        *outHasChurnEvidence = !sets.empty();
    }
    return churnPriorFromFreq( ing, freq, !sets.empty() );
}

// Multi-root --rank-by=churn: mine each root's history AGAINST ITS OWN files
// (per-root isolation), accumulate ONE per-file frequency table, then apply the same Laplace-smoothed
// symbol weighting once — a joint prior over the merged graph without ever mixing repo histories.
// Caveat (documented at the emit site): commit-count scales are per-repo; the joint prior treats a
// commit in either repo as equal weight. No git anywhere → uniform (same degrade as churnTeleport).
inline std::vector<float> churnTeleportWorkspace( const std::vector<std::string>& rootDirs, const IngestResult& ing, const char* since = "18 months ago",
                                                  bool* outHasChurnEvidence = nullptr )   // §B2.2 — see churnTeleport
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: churnTeleportWorkspace (multi-root rank-by=churn)" );
    std::vector<std::uint32_t> freq( ing.files.size(), 0 );
    bool anyHistory = false;
    for( std::uint32_t r = 0; r < rootDirs.size(); ++r )
    {
        const auto sets = gitCommitFileSets( rootDirs[r], ing, since, kChurnMergeBombMaxFiles, nullptr, r );   // the named threshold, not a second literal
        if( !sets.empty() )
        {
            anyHistory = true;
        }
        for( const auto& set : sets )
        {
            for( const std::uint32_t f : set )
            {
                ++freq[f];
            }
        }
    }
    if( outHasChurnEvidence )
    {
        *outHasChurnEvidence = anyHistory;
    }
    return churnPriorFromFreq( ing, freq, anyHistory );
}

// ── P0-4: TIME-DECAYED churn ─────────────────────────────────────────────────────────────────────────
//
// Raw churn counts every commit in its window EQUALLY, so a file rewritten fifteen times two years ago
// outranks one rewritten twice last week. That is the opposite of the prior an agent wants, and widening or
// narrowing the window only moves the cliff — a hard window is a step function over a quantity that decays
// smoothly. Exponential decay prices recency instead of thresholding it: a commit `age` days before HEAD
// contributes 0.5^(age / halfLife).
//
// HALF-LIFE = 90 days, the conventional default in the software-evolution literature's exponential-decay
// weightings; it is a CHOICE, not a measurement, which is why it is disclosed in the map's window= stamp and
// in the legend rather than buried here. At 90 days a commit from last week counts ~0.95, one from a year
// ago ~0.06, one from three years ago ~0.001 — recent history dominates without any commit ever being
// discarded, which is what lets the default mine the WHOLE history instead of a wall-clock window.
//
// DETERMINISM — the reason this is not just churnTeleport with weights. "Now" is HEAD's own committer epoch
// (gitHeadCommitEpoch), never std::time(). A wall-clock anchor would make this the one verb whose output
// changes overnight on an unchanged tree, which the determinism contract forbids; and because the decay
// makes an explicit window unnecessary, the DEFAULT path passes no --since at all and is therefore a pure
// function of (repo, HEAD). An explicit --since=DATE still scopes it, and that arm is wall-clock-relative by
// the user's own choice, exactly as it already is for --rank-by=churn.
//
// A commit dated AFTER HEAD (possible on a merged branch, or with a skewed committer clock) would decay to a
// weight above 1; the age is clamped at 0 so no commit can ever count for more than a commit made at HEAD.
inline constexpr double kChurnDecayHalfLifeDays = 90.0;

// Per-fileId decayed commit weight over `windowArgs` (the caller-built window clause, exactly as
// gitLogFileSets takes it — pass "" for the whole history). Mirrors gitLogFileSets' parse, plus the epoch on
// the marker line; a commit touching more than `maxFiles` files is skipped by the same merge-bomb rule.
// Degrades to an all-zero vector on no git / no HEAD / popen failure, and reports that through `outAnyHistory`.
// H2H-Graft F3 (2026-09-07): the walk keeps, per fileId, the committer epoch of the NEWEST commit that touched
// it (0 = never seen) beside the decayed weight — the file-level "what changed recently" answer the map's
// <recent> rows are built from. Same walk, same merge-bomb rule, no second git call.
struct DecayedChurnMined
{
    std::vector<double>       weights;
    std::vector<std::int64_t> lastEpoch;
    bool                      anyHistory = false;
    // merge_bombs_skipped= (2026-09-12): commits in the mined window the `maxFiles` rule SKIPPED — they touched more than
    // kChurnMergeBombMaxFiles INDEXED files (the resolved fileIds in `cur`, never the commit's raw --name-only count)
    // and contributed nothing to weights[] or lastEpoch[]. Counted so the <recent> block can say so, because such a
    // commit is invisible to the rows AND to the prior and nothing else in the output says one was dropped: this
    // repository's own history has five (the widest is a 349-indexed-file sweep). Always emitted, "0" included, so
    // absence is never ambiguous. The distinction is load-bearing and used to be told wrong here: a commit of 121
    // files of which 71 are indexed is NOT skipped — 71 is under the threshold — so the rule never hides it.
    std::uint32_t             mergeBombsSkipped = 0;
};

inline DecayedChurnMined gitLogDecayedFileMining( const std::string& root, const IngestResult& ing, const std::string& windowArgs,
                                                  std::size_t maxFiles, std::uint32_t onlyRoot = UINT32_MAX )
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: gitLogDecayedFileWeights (rank-by=churn-decay)" );
    DecayedChurnMined m;
    m.weights.assign( ing.files.size(), 0.0 );
    m.lastEpoch.assign( ing.files.size(), 0 );
    std::vector<double>& weights = m.weights;
    if( ing.files.empty() )
    {
        return m;
    }

    // The anchor first: without it there is no age to measure, so there is no answer to degrade FROM.
    const std::int64_t headEpoch = gitHeadCommitEpoch( root );
    if( headEpoch <= 0 )
    {
        DISCLOSE( "gitmine: no HEAD committer epoch — the decayed-churn prior is UNIFORM" );
        return m;
    }

    // built BEFORE the log pipe opens, for the reason gitLogFileSets states: it runs a git probe of its own.
    const GitPathIndex byGitPath = gitPathIndexOfFiles( ing, onlyRoot );

    // Stream `git log --name-only` through the shared NUL-framed reader: one record per commit, its
    // committer epoch in hand, its paths resolved against the index built above.
    bool anyCommit = false;
    forEachGitLogRecord( root, windowArgs, GitWalkKind::Decay, [ & ]( const GitLogRecord& rec )
    {
        anyCommit                 = true;
        const std::int64_t epoch  = rec.committerTs;
        const std::int64_t ageSec = ( epoch > 0 && headEpoch > epoch ) ? ( headEpoch - epoch ) : 0;   // clamped: never > 1
        const double       curWeight = std::pow( 0.5, ( double( ageSec ) / 86400.0 ) / kChurnDecayHalfLifeDays );

        std::vector<std::uint32_t> cur;   // this commit's resolved fileIds (dedup before tally)
        for( const std::string& gp : rec.paths )
        {
            const std::uint32_t f = resolveGitPath( byGitPath, gp );
            if( f != UINT32_MAX )
            {
                cur.push_back( f );
            }
        }
        rw::sortutil::sortUnique( cur );
        if( cur.size() >= 1 && cur.size() <= maxFiles )
        {
            for( std::uint32_t f : cur )
            {
                weights[f] += curWeight;
                if( epoch > m.lastEpoch[f] ) { m.lastEpoch[f] = epoch; }   // F3: the newest epoch per file is kept
            }
        }
        else if( cur.size() > maxFiles )
        {
            ++m.mergeBombsSkipped;   // the rule fired: disclosed on <recent>, never silently absorbed
        }
    } );
    m.anyHistory = anyCommit;
    return m;
}

// The pre-F3 contract, unchanged for its callers: the weights alone, plus the history flag.
inline std::vector<double> gitLogDecayedFileWeights( const std::string& root, const IngestResult& ing, const std::string& windowArgs,
                                                     std::size_t maxFiles, bool* outAnyHistory, std::uint32_t onlyRoot = UINT32_MAX )
{
    DecayedChurnMined m = gitLogDecayedFileMining( root, ing, windowArgs, maxFiles, onlyRoot );
    if( outAnyHistory )
    {
        *outAnyHistory = m.anyHistory;
    }
    return std::move( m.weights );
}

// The decayed sibling of churnPriorFromFreq: same Laplace-smoothed (+1) shape, so every symbol keeps
// positive mass and the "no history ⇒ uniform" degrade is spelled once per family, not once per caller.
inline std::vector<float> churnPriorFromDecayed( const IngestResult& ing, const std::vector<double>& weights, bool anyHistory )
{
    const std::size_t  N = ing.symbols.size();
    std::vector<float> p( N, N ? 1.0f / float( N ) : 0.f );
    if( N == 0 || !anyHistory )
    {
        if( !anyHistory )
        {
            DISCLOSE( "gitmine: the decayed-churn walk mined no commits — the prior is UNIFORM, so the ranking is the structural one" );
        }
        return p;
    }
    double tot = 0.0;
    for( const Symbol& s : ing.symbols )
    {
        tot += weights[s.fileId] + 1.0;
    }
    if( tot <= 0.0 )
    {
        return p;
    }
    for( const Symbol& s : ing.symbols )
    {
        p[s.id] = float( ( weights[s.fileId] + 1.0 ) / tot );
    }
    return p;
}

// --rank-by=churn-decay's teleport. `scope`: nullptr or inactive ⇒ the WHOLE history (no --since clause at
// all — the decay is the window, and that keeps the default a pure function of the tree at HEAD); an ACTIVE
// scope narrows the walk exactly as it does for --rank-by=churn.
inline std::vector<float> churnDecayTeleport( const std::string& root, const IngestResult& ing, const SinceScope* scope = nullptr,
                                              bool* outHasChurnEvidence = nullptr )
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: churnDecayTeleport (rank-by=churn-decay)" );
    const std::string windowArgs = ( scope && scope->active ) ? sinceLogArgs( *scope, "" ) : std::string{};
    bool              anyHistory = false;
    const std::vector<double> weights = gitLogDecayedFileWeights( root, ing, windowArgs, kChurnMergeBombMaxFiles, &anyHistory );   // same merge-bomb cap as churnTeleport
    if( outHasChurnEvidence )
    {
        *outHasChurnEvidence = anyHistory;
    }
    return churnPriorFromDecayed( ing, weights, anyHistory );
}

// F3 (H2H-Graft, 2026-09-07): one <recent> row of the map — the file-level "what changed recently" answer.
struct RecentFile
{
    std::uint32_t fileId  = 0;
    std::uint32_t ageDays = 0;     // HEAD's committer epoch minus the file's newest commit epoch, in whole days
    double        weight  = 0.0;   // the decayed churn weight the ranker used
};

// F3: the single-root map's file-level <recent> rows from ONE mining pass — the SAME weights the churn-decay
// teleport is built from (churnPriorFromDecayed on m.weights), cut to `keep` rows by NEWEST commit first (age
// ascending), then weight desc, then path. Age first, not weight: "what changed recently" asks for the files
// the newest commits touched, and a weight-first cut lists the files churned MOST over the half-life instead —
// measured on rocksdb: a question whose gold was touched 9 days before the pin was missed by the weight-first
// top 40 (its 40th row was 21 days old) and is named by the age-first one. Age is measured on HEAD's clock, the
// anchor the decay itself uses. `outOf` receives the number of files any mined commit touched. Empty when the
// walk found no history.
// C1-b (2026-09-12): the same rows over the files `keepFile( fileId )` admits, as ONE page — rows [skip, skip+keep) of the
// sorted list, pageWindow's semantics (a skip past the end is an empty page, never out of range). `outOf` receives the
// admitted-file count BEFORE the window, so a caller can say capped= and spell the next page. The global block is this
// with an admit-all predicate and skip 0 (recentRowsFromDecayed below), byte-identical to its pre-C1 form; --in=DIR
// passes the root-relative directory-prefix predicate (main.cpp churnRankedGraph).
// BUILD AND SORT ONCE. Split out of recentRowsFromDecayedIf so a run that wants TWO pages of the same mining
// pass (--in=DIR: the global block and DIR's) pays for one build and one sort, not two — the scoped page is a
// FILTER over this list, and filtering preserves order, so both pages come out of the same comparison work.
// The HEAD anchor comes from the CACHED reader: this used to call gitHeadCommitEpoch directly, so the second
// page opened a second `git log -1` popen for a number the process already had.
inline std::vector<RecentFile> decayedRecentRowsSorted( const std::string& root, const IngestResult& ing, const DecayedChurnMined& m )
{
    std::vector<RecentFile> rows;
    const std::int64_t      headEpoch = m.anyHistory ? gitHeadCommitEpochCached( root ) : 0;
    for( std::uint32_t f = 0; f < std::uint32_t( m.weights.size() ); ++f )
    {
        if( m.weights[f] > 0.0 )
        {
            const std::int64_t age = ( headEpoch > m.lastEpoch[f] ) ? ( headEpoch - m.lastEpoch[f] ) : 0;
            rows.push_back( RecentFile{ f, std::uint32_t( age / 86400 ), m.weights[f] } );
        }
    }
    std::sort( rows.begin(), rows.end(), [ & ]( const RecentFile& a, const RecentFile& b )
               {
                   if( a.ageDays != b.ageDays ) { return a.ageDays < b.ageDays; }
                   if( a.weight != b.weight )   { return a.weight > b.weight; }
                   return ing.files[a.fileId] < ing.files[b.fileId];
               } );
    return rows;
}

// ONE page out of that sorted list: rows [skip, skip+keep) of the files `keepFile` admits, pageWindow's
// semantics (a skip past the end is an empty page, never out of range). `outOf` receives the admitted count
// BEFORE the window, so the caller can say capped= and spell the next page.
template <typename KeepFile>
inline std::vector<RecentFile> recentPageFromSorted( const std::vector<RecentFile>& sorted, KeepFile&& keepFile,
                                                     std::size_t keep, std::size_t skip, std::size_t* outOf )
{
    std::vector<RecentFile> rows;
    std::size_t             admitted = 0;
    for( const RecentFile& r : sorted )
    {
        if( !keepFile( r.fileId ) )
        {
            continue;
        }
        if( admitted >= skip && rows.size() < keep )
        {
            rows.push_back( r );
        }
        ++admitted;
    }
    if( outOf )
    {
        *outOf = admitted;
    }
    return rows;
}

// (recentRowsFromDecayed/recentRowsFromDecayedIf stood here as one-line wrappers over the pair above. Both
// lost their last caller when the map started taking BOTH its pages out of one sorted list, and a wrapper
// nothing calls is the dead-code kind --quality-delta names — so they are gone rather than kept "for
// symmetry": the two functions above are the whole surface, and the admit-all page is spelled at its one
// call site, where the predicate is visible.)

// Multi-root --rank-by=churn-decay: mine each root's history AGAINST ITS OWN files, accumulate ONE weight
// table, apply the smoothing once — the churnTeleportWorkspace rule, with the same per-repo-scale caveat
// (a commit in either repo decays on ITS OWN HEAD's clock, so the two histories are never mixed).
inline std::vector<float> churnDecayTeleportWorkspace( const std::vector<std::string>& rootDirs, const IngestResult& ing,
                                                       bool* outHasChurnEvidence = nullptr )
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: churnDecayTeleportWorkspace (multi-root rank-by=churn-decay)" );
    std::vector<double> weights( ing.files.size(), 0.0 );
    bool                anyHistory = false;
    for( std::uint32_t r = 0; r < rootDirs.size(); ++r )
    {
        bool                      rootHistory = false;
        const std::vector<double> w           = gitLogDecayedFileWeights( rootDirs[r], ing, std::string{}, kChurnMergeBombMaxFiles, &rootHistory, r );
        if( rootHistory )
        {
            anyHistory = true;
        }
        // weights is allocated once outside the root loop; w is a fresh return-by-value local each
        // iteration — never the same storage.
        ASSUME_NO_ALIAS_BUF( weights, w );
        for( std::size_t f = 0; f < weights.size(); ++f )
        {
            weights[f] += w[f];
        }
    }
    if( outHasChurnEvidence )
    {
        *outHasChurnEvidence = anyHistory;
    }
    return churnPriorFromDecayed( ing, weights, anyHistory );
}

// The window STAMP for a churn-ranked map (§B2.2): the window that was mined, plus — when it mined NOTHING —
// the fact that makes the rest of the header interpretable. Spelled ONCE here so the single-root and
// multi-root arms (and any later consumer of the prior) cannot disclose it two ways, in the house form for a
// qualified stamp value: `baseline="git-HEAD (stale sidecar removed)"`, one attribute over.
// Without it, `rank_by="churn" window="18mo"` sits over ranks byte-identical to pagerank — and --help sells
// that stamp as the thing that stops churn "passing for the structural one" (cli.h:1070-1071), which it cannot
// do while both cases are spelled the same.
// 0.6.6 command sweep: `shallow` is the third fact of the same kind. On a depth-limited clone the mined span is
// the FETCHED history, not the window the label names, so the stamp says so in the same qualified-value form
// (`18mo@HEAD (shallow clone)`); false keeps every full-history stamp byte-identical.
inline std::string churnWindowStamp( std::string_view minedWindow, bool hasChurnEvidence, bool shallow = false )
{
    std::string stamp{ minedWindow };   // brace-init: stamp( minedWindow ) parses as a function declarator (the vexing-parse lookalike hasEnclosingGitRepo warns about) and pollutes the symbol map
    if( !hasChurnEvidence )
    {
        stamp += " (no churn evidence)";
    }
    if( shallow )
    {
        stamp += " (shallow clone)";
    }
    return stamp;
}

// resolve a path substring (e.g. "canyon/foo.cpp" or "foo.cpp") to one ingested file id, or UINT32_MAX.
inline std::uint32_t resolveFileSuffix( const IngestResult& ing, std::string_view sub )
{
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string& fp = ing.files[f];
        if( fp.size() >= sub.size() )
        {
            const std::size_t off = fp.size() - sub.size();
            if( fp.compare( off, sub.size(), sub ) == 0 && ( off == 0 || fp[off - 1] == '/' ) )
            {
                return f;
            }
        }
    }
    return UINT32_MAX;
}

// ── S5-C: recency-weighted author ownership ───────────────────────────────────────────────────────

// Per-author ownership entry for one file.
struct AuthorScore
{
    std::string email;     // normalized author email (lowercase)
    double      score;     // Σ exp(-λ·age) over that author's commits
    double      share;     // score / totalScore (fraction of weighted commits)
};

// Ownership summary for one file.
struct FileOwnership
{
    std::uint32_t            fileId;
    std::vector<AuthorScore> authors;   // sorted: score desc, email asc (deterministic)
    std::uint32_t            uniqueAuthors;
    bool                     busFactor;  // top author holds > 80% of weighted commits
};

// Mine author ownership for every file in `ing` (or a single file if `onlyFileId != UINT32_MAX`).
// ONE subprocess for the whole repo: git log --name-only --format=tformat:__C__%ae|%at, mirroring
// gitCommitFileSets' single-pass-stream pattern (see top of file) instead of one popen per file — that
// was the entire cost (5.3s → ~0.1s on a 150-file repo). Weight each commit by exp(-λ·age) where
// λ = ln(2) / halfLifeSeconds (default half-life = 6 months).
// SEMANTIC DELTA vs the old per-file `git log --follow`: --follow tracks a file across renames; a single
// whole-repo `git log --name-only` cannot cheaply do that (per-file --follow *was* the O(files) cost we're
// removing). So a renamed file's mined history now starts at the rename — pre-rename commits are dropped.
// Given the 6-month half-life, pre-rename history is already decayed to near-zero for any rename older
// than a year or so, so this is a minor accuracy trade for a ~50x speedup, not a correctness regression.
// MERGE COMMITS: the walk carries kMergeDiffArgs, so a file introduced by a merge ITSELF gets an ownership
// row attributed to the merge's author. It previously got NO ROW AT ALL — the whole-repo walk named no paths
// for a merge, so such a file was simply absent from --owners while every other tracked file was listed, with
// no disclosure to tell the absence from "this file has no history". Measured on this repo: 2 of 1028 paths.
// The single-file query form below is fixed by the same flag: `git log -- <path>` already SELECTED the merge
// (history simplification keeps it — the merge is not TREESAME to any parent for that path), it just printed
// no path line for it, so the resolve() below never matched and the pathspec pass mirrored the whole-repo one.
// Determinism: parsed strictly in the single stream's order; output rows sorted by (fileId asc); within
// a file, authors by (score desc, email asc). Degrades cleanly when git is unavailable (empty result).
inline std::vector<FileOwnership> gitFileAuthors(
    const std::string& root,
    const IngestResult& ing,
    std::uint32_t onlyFileId = UINT32_MAX,
    double halfLifeDays = 182.5,   // 6 months ≈ 182.5 days
    std::uint32_t onlyRoot = UINT32_MAX   // multi-root §5: mine this repo ONLY against its own files
)
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: gitFileAuthors (single-pass git log --name-only popen)" );
    // λ = ln(2) / half_life_seconds
    const double halfLifeSecs = halfLifeDays * 86400.0;
    const double lambda       = 0.6931471805599453 / halfLifeSecs;   // ln(2) / T½

    const std::size_t fileCount  = ing.files.size();
    const bool        singleFile = ( onlyFileId != UINT32_MAX );

    // Per-file accumulator: email → list of raw commit timestamps that touched that file. Filled in
    // one pass over the whole-repo log stream, then reduced to decay scores below.
    // N=2 on the inner timestamp list. An int64 is 8 bytes, so <int64,1> is 16 B and <int64,2> is 24 B —
    // exactly what the std::vector header already cost, which makes N=2 the free-relative-to-baseline step
    // rather than a growth. Coverage 84.9%/77.2% across the two census corpora against 73.0%/59.9% at N=1;
    // marginal coverage per byte then falls 2.16 → 0.70 going 2→4, so 2 is the knee. Most (file, author)
    // pairs are one commit — 1 613/3 002 inner lists on the two corpora, nearly all of them singletons.
    // fileId is dense (0..fileCount-1), so the whole-repo accumulator is a flat table indexed by it, with
    // each file's author map built on first touch (files without mined history allocate nothing). A
    // single-file query uses one map. Reducing in ascending fileId order leaves the result sorted.
    using AuthorTimestamps = HashMap<std::string, rw::SmallVec<std::int64_t, 2>>;
    AuthorTimestamps                               singleAuthorTs;
    std::int64_t                                   singleNewestTs = 0;
    std::vector<std::unique_ptr<AuthorTimestamps>> perFile;
    std::vector<std::int64_t>                      newestTsByFile;
    if( !singleFile )
    {
        perFile.resize( fileCount );
        newestTsByFile.resize( fileCount, 0 );
    }

    // F6 companion: this used to be a SIXTH hand-rolled index, and a DIVERGENT one — it keyed on the
    // root-stripped `relPath` where the shared builder keyed on the full ingested path, so the fit measure the
    // shared refusal machinery used was on a different scale here. Worse, root-stripped is the WRONG anchor for
    // this stream: `git log --name-only` prints paths relative to the repo TOPLEVEL, not to `-C <root>`, so a
    // crawl root inside a larger repo was matching on a spelling git never emits. The shared builder derives
    // that offset instead of assuming it away.
    const GitPathIndex byGitPath = gitPathIndexOfFiles( ing, onlyRoot );
    const auto         resolve   = [ & ]( const std::string& gp ) -> std::uint32_t
    {
        const std::uint32_t f = resolveGitPath( byGitPath, gp );
        return ( singleFile && f != onlyFileId ) ? UINT32_MAX : f;   // single-file query: the pathspec narrows git, this narrows us
    };
    const std::string rootSlash = root + "/";

    // git log -c --no-renames -z --raw --no-abbrev --format=<kGitLogRecordFormat> 2>/dev/null  (optionally
    // scoped to one path with `-- <relpath>`): one record per commit through the shared NUL-framed
    // reader, author email and author timestamp as their own fields. NO trailing %x00 — the last
    // field runs to the stream's end, and the boundary rule reads the empty that FOLLOWS it.
    // Mirrors every other consumer's single-pass invocation style.
    std::string extraArgs;
    if( singleFile )
    {
        const std::string& fp = ing.files[ onlyFileId ];
        std::string        relPath = fp;
        if( fp.size() > rootSlash.size() && fp.compare( 0, rootSlash.size(), rootSlash ) == 0 )
        {
            relPath = fp.substr( rootSlash.size() );
        }
        // extraArgs rides at the END of the command (see gitLogRecordsCmd): a pathspec is only a pathspec
        // when it comes last, and anything after `--` is read as a path or revision. The trailing space
        // keeps the `2>/dev/null` redirect from gluing onto the quoted path. Both properties are
        // load-bearing — without the first, git reads the following -z --name-only --format=… as path
        // arguments and answers in its DEFAULT format, which the reader sees as a stream with no marker
        // in it (measured as "git unavailable / no history" while the all-files form was correct).
        extraArgs = " -- " + shSingleQuote( relPath ) + " ";
    }

    forEachGitLogRecord( root, extraArgs, GitWalkKind::Owners, [ & ]( const GitLogRecord& rec )
    {
        // The old line frame parsed `email|ts` out of one field and skipped the commit's files when
        // either half was missing or the epoch did not parse. Under the NUL frame the epoch half of
        // that guard stands alone: git never stamps a real commit at or before the epoch, and a
        // header that forged one is exactly what this frame exists to make impossible. The EMAIL half
        // had to go — git accepts an empty author email (--author="No Email <>", PR #433 review), and
        // the frame now delivers such a record intact, so skipping on an empty email would discard
        // real history; the ownership key for it is honestly empty.
        if( rec.authorTs <= 0 )
        {
            return;
        }
        std::string curEmail = rec.authorEmail;
        for( char& c : curEmail )
        {
            c = char( std::tolower( static_cast<unsigned char>( c ) ) );
        }
        const std::int64_t curTs = rec.authorTs;
        for( const std::string& gp : rec.paths )
        {
            const std::uint32_t f = resolve( gp );
            if( f == UINT32_MAX )
            {
                continue;
            }
            if( singleFile )
            {
                singleAuthorTs[ curEmail ].push_back( curTs );
                singleNewestTs = std::max( singleNewestTs, curTs );
                continue;
            }
            std::unique_ptr<AuthorTimestamps>& slot = perFile[ f ];
            if( !slot )
            {
                slot = std::make_unique<AuthorTimestamps>();
            }
            ( *slot )[ curEmail ].push_back( curTs );
            newestTsByFile[ f ] = std::max( newestTsByFile[ f ], curTs );
        }
    }, GitWalkCutDisclosure::ProcessTail, GitHistoryUse::Raw );   // ownership reads every author, and a move as both of its paths

    std::vector<FileOwnership> result;
    const auto reduceFile = [ & ]( std::uint32_t fid, const AuthorTimestamps& authorTs, std::int64_t newestTs )
    {
        if( authorTs.empty() )
        {
            return;
        }

        // Compute decay scores
        double totalScore = 0.0;
        std::vector<AuthorScore> authors;
        authors.reserve( authorTs.size() );
        for( const auto& [ em, timestamps ] : authorTs )
        {
            double score = 0.0;
            for( const std::int64_t ts : timestamps )
            {
                const double ageSecs = double( newestTs - ts );
                score += std::exp( -lambda * ageSecs );
            }
            totalScore += score;
            authors.push_back( { em, score, 0.0 } );
        }

        // Fill shares + detect bus factor
        const bool topOver80 = [ & ]() -> bool
        {
            if( totalScore <= 0.0 )
            {
                return false;
            }
            double best = 0.0;
            for( auto& a : authors )
            {
                a.share = a.score / totalScore;
                if( a.score > best )
                {
                    best = a.score;
                }
            }
            return ( best / totalScore ) > 0.80;
        }();

        // Sort: score descending, then email ascending for ties (deterministic)
        std::sort( authors.begin(), authors.end(), []( const AuthorScore& x, const AuthorScore& y )
                   { return x.score != y.score ? x.score > y.score : x.email < y.email; } );

        result.push_back( { fid, std::move( authors ), std::uint32_t( authorTs.size() ), topOver80 } );
    };

    if( singleFile )
    {
        reduceFile( onlyFileId, singleAuthorTs, singleNewestTs );
    }
    else
    {
        for( std::uint32_t fid = 0; fid < fileCount; ++fid )
        {
            if( perFile[ fid ] )
            {
                reduceFile( fid, *perFile[ fid ], newestTsByFile[ fid ] );
            }
        }
    }

    return result;
}

// Precomputed-ownership lookup (A4-P?): find `fileId`'s entry in an ALREADY-MINED whole-repo ownership
// vector, or nullptr if that file has no mined history. gitFileAuthors(root, ing) already mines EVERY
// file's ownership in ONE whole-repo `git log --name-only` pass; a multi-probe caller (--pr-context over a
// 213-file diff) that instead called gitFileAuthors(root, ing, f) once PER file spawned one `git log` popen
// per file — the residual O(files) subprocess storm this kills (mirroring the co-change dedup: mine once,
// share across every probe). This is BYTE-IDENTICAL to the single-file query per file: the whole-repo pass
// resolves the same repo-relative paths through the same byGitPath/resolveGitPath, accumulates the same
// per-file per-author timestamps, and reduces them with the same 6-month-half-life decay — verified equal
// on a large private C++ corpus across every multi-author file (authors/bf/share all match). The result is sorted by
// fileId (see the tail of gitFileAuthors), so this binary-searches. Pure: no git, no I/O.
inline const FileOwnership* ownershipForFile( const std::vector<FileOwnership>& all, std::uint32_t fileId )
{
    return findSortedByField( all, &FileOwnership::fileId, fileId );
}

// ─── static #include coupling (shared by BOTH cochange paths) ─────────────────────────────────────

// A4-F22 / P9.1: "surprising" must mean "no static #include coupling *either way, transitively*", not
// just a direct 1-hop include. A one-hop-indirect include (ingest.cpp→ingest.h→model.h on this very
// repo) is a real static dependency and must NOT read as hidden coupling. Built ONCE from
// resolveIncludeAdj(ing); isStaticallyCoupled(a,b) answers "is there a chain of #includes from a to b,
// or from b to a" by lazily memoizing each queried file's own forward transitive-include closure
// (visited-set BFS — complete and cycle-safe, no depth cap needed since the visited set already bounds
// it). Two forward closures cover BOTH directions: "b reachable from a" is a hit in closure(a); "a
// reachable from b" is a hit in closure(b) — no separate reverse graph needed. THE ONE PREDICATE shared
// by the per-file partner scan below (cochangePartners) and --cochange's repo-wide pair scan in
// main.cpp, so "surprising" cannot mean two different things depending on which path answered it (P9.1:
// it did — the repo-wide path used a 1-hop-only check and both src↔src rows in its top-30 were false
// positives as a result: ingest.cpp↔model.h and main.cpp↔notes.h, both genuinely transitively coupled).
//
// §P9.1 RESIDUE (2026-07-28) — the BARE-NAME FALLBACK (namesBaseNameOf). The closure is only ever as
// complete as resolveIncludeAdj, which cannot resolve a cross-directory `-I` include: the path-precise
// resolver walks includer-relative and root-relative candidates only, and a `-I` needs the build system's
// flags, which we deliberately do not read. So one false positive survived — and a repo-wide sweep found
// it was the ONLY one: `bench/bench_convergence.cpp:26` is literally `#include "infra/svector.h"`, resolved
// through `-Isrc`, and the pair shipped as `surprising="1"` on a plain `#include`.
//
// The rule: if either file's raw #include list names the OTHER's BASENAME, call the pair statically
// coupled. This can only ever SUPPRESS surprising="1", never produce one, so it cannot create a false
// positive of the flag — its only possible cost is hiding a genuinely-hidden coupling between two files
// whose basenames collide with something the includer already names, and for a flag whose entire value is
// precision that is the right trade. Deliberately NOT wired into resolveIncludeAdj or the include graph:
// ranking depends on those staying path-precise. It is also the CHEAPEST of the three tests (one hash
// probe over a short list, no BFS), so it runs first.
class StaticIncludeCoupling
{
public:
    // The FULL graph, lazy pairs included (buildPreciseIncludeAdj, not resolveIncludeAdj): the question here is
    // "does a static reference explain this co-change?", and a `User.find` inside a method is such a reference.
    // resolveIncludeAdj is the load-time STRUCTURE and leaves those out (graph.h::resolveStructuralIncludeAdj).
    explicit StaticIncludeCoupling( const IngestResult& ing ) : files_( ing.files ), adj_( buildPreciseIncludeAdj( ing, /*dedup=*/false ) )
    {
        for( const Include& inc : ing.includes )
        { // §P9.1 fallback index
            if( inc.fileId < ing.files.size() && !inc.target.empty() )
            {
                includedBaseNames_[ inc.fileId ].emplace_back( mention_detail::baseNameOf( inc.target ) );
            }
        }
    }

    bool isStaticallyCoupled( std::uint32_t a, std::uint32_t b ) const
    {
        if( namesBaseNameOf( a, b ) || namesBaseNameOf( b, a ) )
        {
            return true; // §P9.1 bare-name fallback (cheapest test)
        }
        const std::vector<char>& fa = forwardClosure( a );
        if( b < fa.size() && fa[b] )
        {
            return true;
        }
        const std::vector<char>& fb = forwardClosure( b );
        return a < fb.size() && fb[a];
    }

    // a DIRECT edge either way (no closure, no bare-name fallback): the corroborated tail's include/import link
    bool hasDirectEdge( std::uint32_t a, std::uint32_t b ) const
    {
        const auto has = [ & ]( std::uint32_t from, std::uint32_t to )
        {
            if( from >= adj_.size() )
            {
                return false;
            }
            const auto row = adj_[from];
            return std::find( row.begin(), row.end(), to ) != row.end();
        };
        return has( a, b ) || has( b, a );
    }

private:
    // §P9.1 residue — the cross-directory-`-I` fallback the class header explains. SUPPRESS-only.
    bool namesBaseNameOf( std::uint32_t includer, std::uint32_t other ) const
    {
        const auto it = includedBaseNames_.find( includer );
        if( it == includedBaseNames_.end() || other >= files_.size() )
        {
            return false;
        }
        const std::string_view otherBase = mention_detail::baseNameOf( files_[ other ] );
        for( const std::string& target : it->second )
        {
            if( target == otherBase )
            {
                return true;
            }
        }
        return false;
    }

    const std::vector<char>& forwardClosure( std::uint32_t src ) const
    {
        const auto it = memo_.find( src );
        if( it != memo_.end() )
        {
            return it->second;
        }
        std::vector<char> seen( adj_.size(), 0 );
        if( src < adj_.size() )
        {
            std::vector<std::uint32_t> stack{ src };
            seen[src] = 1;                                      // self (harmless: callers never query a==b)
            while( !stack.empty() )
            {
                const std::uint32_t v = stack.back(); stack.pop_back();
                for( std::uint32_t w : adj_[v] )
                {
                    if( w < seen.size() && !seen[w] )
                    {
                        seen[w] = 1;
                        stack.push_back( w );
                    }
                }
            }
        }
        return memo_.emplace( src, std::move( seen ) ).first->second;
    }

    const std::vector<std::string>&                    files_;               // §P9.1 fallback: the OTHER file's basename
    rw::FileAdjacency                                 adj_;
    HashMap<std::uint32_t, std::vector<std::string>>  includedBaseNames_;    // §P9.1 fallback: fileId → its raw #include basenames
    mutable HashMap<std::uint32_t, std::vector<char>>  memo_;
};

// One StaticIncludeCoupling per INGEST, built on first need and shared by every cochangePartners probe of
// that ingest (prcontext-hoist, CHECKLIST 30(a)). The coupling is a pure function of `ing` alone (its
// include list + buildPreciseIncludeAdj), so a multi-probe caller (--pr-context, --situ) rebuilt the SAME
// whole-ingest include graph once per changed file — ~87% of a --pr-context=HEAD~30 run. The key is the
// ingest itself, held by reference: the cache cannot answer for another one (EXPECTS in get), and it dies
// with the caller's scope, before `ing` does. Lazy, so a probe that never clears kSupport (no git, a clean
// tree) still builds nothing — exactly the per-call cost it had before.
class CoCouplingCache
{
public:
    explicit CoCouplingCache( const IngestResult& ing ) : ing_( ing ) {}
    const StaticIncludeCoupling& get( const IngestResult& ing )
    {
        EXPECTS( &ing == &ing_, "a CoCouplingCache answers only for the ingest it was built for" );
        if( !coupling_ )
        {
            coupling_.emplace( ing_ );
        }
        return *coupling_;
    }

private:
    const IngestResult&                  ing_;
    std::optional<StaticIncludeCoupling> coupling_;
};

// ─── recurrence across sub-windows (Clio, ICSE 2011) ──────────────────────────────────────────────
//
// THE DEFECT THIS CLOSES. `--cochange` mined ONE window (18 months by default) and reported any pair
// that cleared `together>=3` inside it. In that view a one-off refactor sprint — two files touched
// together four times in one week, never again — is INDISTINGUISHABLE from a structural defect that
// has bled for eighteen months. Both score together=4, both score deg=1.00, and the row says nothing
// that separates them.
//
// Wong/Cai/Kim/Dalton's Clio (docs/LINEAGE.md §2) does not have that problem, because it does not
// report a discrepancy the first time it appears: it mines frequent patterns over the LAST FIVE
// RELEASES and reports only the ones that RECUR. Releases are not a concept this tool has — it reads
// `git log`, not a tag taxonomy, and inferring releases from tags would be a per-project convention
// dressed up as a measurement. The equivalent that IS derivable from the history alone is to cut the
// mined window into equal-commit-count sub-windows and ask in how many of them the pair actually
// co-changed. That is `recur=`.
//
// EQUAL COUNT, NOT EQUAL TIME, and the choice is load-bearing. A calendar third of an 18-month window
// can contain 400 commits or 4 (holidays, a release freeze, a job change), so a time cut makes
// recur= a function of when the team took time off. An equal-commit-count cut asks the question that
// was meant: "did this pair keep coming back as the project moved", where "moved" is measured in
// commits. It is also the deterministic choice — the chunk boundaries are a pure function of the
// commit list the miner already holds, with no second clock read.
//
// THREE, and why the number is disclosed rather than tuned. Three is the smallest cut that can tell
// "all in one place" from "spread out" at the support floor of 3 — with two sub-windows a genuinely
// clustered pair still has an even chance of straddling the boundary. It is NOT swept, calibrated or
// claimed optimal, which is exactly why every emitter publishes `sub_windows=` next to `recur=`: a
// recurrence of 1 is uninterpretable until the reader knows the denominator, and the honesty rule
// here is that a number mined over a partition names its partition.
inline constexpr std::uint32_t kCoRecurSubWindows = 3;

// The number of sub-windows actually used: fewer commits than sub-windows means the extra ones would
// be empty, and an empty sub-window a pair could never appear in is a denominator that lies. Emitters
// publish THIS, not the constant.
inline std::uint32_t coEffectiveSubWindows( std::size_t commitCount ) noexcept
{
    return std::uint32_t( std::min<std::size_t>( kCoRecurSubWindows, commitCount ) );
}

// Sub-window index of commit `commitIndex` of `commitCount`, in the miner's own commit order. The
// multiply-then-divide form spreads the remainder instead of piling it onto the last chunk, so with
// 25 commits the cut is 9/8/8 rather than 8/8/9 — and it never indexes past `windows-1`, which is
// what the mask below relies on. Order is git-log order (newest first); recur= counts DISTINCT
// sub-windows, so which end is which cannot change the number and is not part of the contract.
inline std::uint32_t coSubWindowOf( std::size_t commitIndex, std::size_t commitCount, std::uint32_t windows ) noexcept
{
    if( commitCount == 0 || windows == 0 )
    {
        return 0;
    }
    return std::uint32_t( ( commitIndex * windows ) / commitCount );
}

// recur= from the accumulated sub-window bitmask. A pair over the support floor has at least one
// joint commit, so a zero mask is unreachable from a real pair — but ASSUME would be wrong here (a
// caller may legitimately ask about a pair with no joint commit), so the clamp is silent and the
// callers below only ever build masks from commits they actually saw.
inline std::uint32_t coRecurrenceOf( std::uint32_t subWindowMask ) noexcept
{
    return std::uint32_t( std::popcount( subWindowMask ) );
}

// ─── directional (asymmetric) confidence — Clio's conf = frq(x1 U x2)/frq(x1) ──────────────────────
//
// `deg=` has always been support over the QUIETER of the two files, which is Code-Maat-shaped and is
// exactly max(conf(a=>b), conf(b=>a)) — the right magnitude with the direction thrown away. A reader
// met `deg="1.00"` and could not tell whether it meant "a never changes without b" or the reverse,
// which is the difference between "fix a" and "fix b".
//
// conf(a=>b) = together / commits(a): of the commits that touched a, the fraction that also touched
// b. The DRIVER is the antecedent of the stronger rule — the file whose changes most reliably imply
// the other's, i.e. the one that cannot move alone. A tie is reported as a tie: `driver=` is omitted
// rather than broken by an arbitrary rule a reader would take for a finding.
inline double coConfidence( std::uint32_t together, std::uint32_t antecedentCommits ) noexcept
{
    return antecedentCommits ? double( together ) / double( antecedentCommits ) : 0.0;
}

// ─── Modularity Violation Groups (Mo/Cai/Kazman, IEEE TSE 2019) ───────────────────────────────────
//
// A pair list answers "which pairs are violating"; an MVG answers "which FILE do I fix", which is the
// question the reader arrived with. Mo defines it as the MINIMAL SET OF GROUPS covering all violating
// pairs (f_core, f_j) — so "X co-changes with {A,B,C}, none of which it depends on" is one actionable
// row where three pair rows leave the actionable part implicit.
//
// Minimal cover is set cover, and set cover is NP-hard, so what ships is the textbook greedy
// approximation: repeatedly take the file incident to the most still-uncovered violating pairs, emit
// it as a core with exactly those partners, mark them covered. Every violating pair therefore lands
// in exactly ONE group and the membership total reconciles with the violation count — the arithmetic
// the emitter's legend promises. `groups.size()` is an UPPER BOUND on the minimum, never the minimum,
// and the emitter says `cover="greedy"` for that reason: honesty rule #3 forbids spelling a number
// that cannot be a minimum the way a minimum is spelled.
//
// DETERMINISM. Greedy has ties and a tie broken by hash order is a byte-unstable document. Degrees
// are counted into a dense per-fileId vector and the winner is the LOWEST fileId among the maxima;
// fileIds are assigned in sorted crawl order, so that is the lexicographically smallest path. The
// input is sorted on (a, b) first, which is a total order because a pair's two fileIds are distinct.
// The whole cover is thus a pure function of the violation set.
struct CoViolation { std::uint32_t a, b, together, recur; double confA, confB; };
struct CoGroup     { std::uint32_t core; std::vector<std::size_t> members; };   // members index into the input vector

inline std::vector<CoGroup> cochangeViolationGroups( std::vector<CoViolation>& viol, std::size_t fileCount )
{
    std::sort( viol.begin(), viol.end(), []( const CoViolation& x, const CoViolation& y )
               { return x.a != y.a ? x.a < y.a : x.b < y.b; } );

    std::vector<CoGroup>       groups;
    std::vector<char>          covered( viol.size(), 0 );
    std::vector<std::uint32_t> degree( fileCount, 0 );
    std::size_t                remaining = viol.size();
    while( remaining > 0 )
    {
        std::fill( degree.begin(), degree.end(), 0u );
        for( std::size_t vi = 0; vi < viol.size(); ++vi )
        {
            if( !covered[vi] )
            {
                ++degree[ viol[vi].a ];
                ++degree[ viol[vi].b ];
            }
        }
        std::uint32_t core = UINT32_MAX, best = 0;
        for( std::uint32_t f = 0; f < degree.size(); ++f )
        {   // strict > keeps the LOWEST fileId (= smallest path) among equal maxima
            if( degree[f] > best )
            {
                best = degree[f];
                core = f;
            }
        }
        // remaining > 0 means some violation is uncovered, and the degree pass just counted both of its endpoints, so
        // best >= 1 and a core was chosen: `remaining` and `degree` are built from the same `covered` set, by this function.
        ASSUME( core != UINT32_MAX, "an uncovered violation gives its endpoints a nonzero degree" );
        CoGroup g{ core, {} };
        for( std::size_t vi = 0; vi < viol.size(); ++vi )
        {
            if( !covered[vi] && ( viol[vi].a == core || viol[vi].b == core ) )
            {
                covered[vi] = 1;
                g.members.push_back( vi );
                --remaining;
            }
        }
        groups.push_back( std::move( g ) );
    }
    return groups;
}

// ─── co-change partner ────────────────────────────────────────────────────────────────────────────

// §A9.3 — surprising= means "changes together, yet NO static dependency explains it". For a pair where at
// least one side CANNOT carry a static dependency in the first place — a .sh gate, a .md doc, a .pdf, a
// .pptx — that sentence is vacuously true: no include edge could ever exist, so its absence is not
// evidence of hidden coupling. ~22 of the first 30 repo-wide rows were such pairs (a PDF↔PPTX build
// artifact pair rendered as "hidden architectural debt"; every gate↔subject pair rendered as surprising).
//
// The predicate is §P9.4's — lintrules::dependencyPairCapable, which is both sides' dependencyDialect != None
// PLUS a shared dependency dialect, so "dependency-capable" cannot mean two things in one binary. A pair
// with a dep-incapable side KEEPS its row (co-change is a real, mined fact about it) and carries
// dep_capable="0" in place of surprising=, which is the honest reading: the question surprising= answers
// is not defined for this pair.
//
// WHY THE PAIR FORM, AND NOT dependencyDialect != None ON EACH SIDE (kParserVer 81). Until Bash/Ruby/Lua/Elixir
// joined the capable set, per-file capability and pair capability agreed on every row this repo produces,
// because the only dep-INcapable files here were .sh/.md/.json — so a `.sh` side alone decided it. The
// moment a .sh became capable, the per-file form would have declared `test/foo.sh <-> src/bar.h` a pair
// whose missing static dependency is EVIDENCE, and a `source` statement cannot name a .h: that is §A9.3's
// vacuous truth back again, at scale (75 such rows in this repo's own top 400 — the measurement is in
// lintrules.h beside the dialect table). The pair form keeps the gate that already guards this —
// test/cochangesurprisecheck.sh's `tools/deploy.sh <-> src/alpha.cpp` negative control — green for the
// right reason instead of by accident, and it also FIXES 22 pre-existing over-claims of the same shape
// that the per-file form always allowed through (.js<->.h, .py<->.h, .py<->.cpp: cross-dialect pairs that
// were carrying surprising="1" before this change).
inline bool coPairDependencyCapable( const IngestResult& ing, std::uint32_t a, std::uint32_t b )
{
    return dependencyPairCapable( langOfPath( ing.files[a] ), langOfPath( ing.files[b] ) );
}

// one co-change partner of a file (changes together in git history). `surprising` can only ever be true
// when `depCapable` is — see coPairDependencyCapable above.
//   deg     = conf(probed => partner): of the PROBED file's commits, the fraction the partner shares.
//   degRev  = conf(partner => probed): the other direction, over the PARTNER's own commit count.
//             The pair form's symmetric deg= is max(deg, degRev) — see coConfidence above.
//   recur   = how many of `subWindows` sub-windows contain a joint commit (Clio recurrence).
// Why a partner is listed (why=): support = kCoSupportFloor or more shared commits; confidence / link = a 2-commit partner of a
// ONE-seed question that the corroborated tail admitted (situ.h coCorroboratedTail), and on which evidence.
enum class CoWhy : std::uint8_t { Support, Confidence, Link };
inline constexpr std::string_view coWhyName( CoWhy w ) noexcept
{
    return w == CoWhy::Confidence ? "confidence" : w == CoWhy::Link ? "link" : "support";
}
struct CoPartner { std::uint32_t fileId; std::uint32_t together; double deg; double degRev; std::uint32_t recur; bool surprising; bool depCapable;
                   std::uint32_t noEdgeLangs = 0; CoWhy why = CoWhy::Support; };   // arch-honest: non-zero = a side's language draws no file edge, so surprising= is unknown (coPairVerdict)

// The row's verdict attribute, rendered ONCE for all four emitters (--cochange repo-wide `<pair>`, its
// per-file `<f>`, --pr-context's `<partner>`, and — via the JSON pair below — the MCP verb). Three states,
// two spellings: hidden coupling ⇒ surprising="1"; coupled and explained ⇒ nothing (the quiet default);
// the question undefined for this pair ⇒ dep_capable="0". Spelled here so a later edit cannot teach one
// emitter a vocabulary the others do not speak — the §P9.1 defect, one attribute over.
//
// arch-honest: a fourth state. A pair with a side in a language this build draws no file edge for (Go, Java, ...) and no observed
// edge between the files proves nothing: the missing edge is the missing resolver, not an absent dependency. It carries
// no_file_edges="go" where surprising="1" would be, never the hidden-coupling claim (nfpm: 20 of 64 Go pairs read it).
struct CoPairVerdict { bool surprising = false; std::uint32_t noEdgeLangs = 0; };
inline CoPairVerdict coPairVerdict( const IngestResult& ing, std::uint32_t a, std::uint32_t b, bool isDepCapable, bool isStaticallyCoupled ) noexcept
{
    if( !isDepCapable || isStaticallyCoupled )
    {
        return {};
    }
    const std::uint32_t langs = noFileEdgeLangBit( langOfPath( ing.files[a] ) ) | noFileEdgeLangBit( langOfPath( ing.files[b] ) );
    return langs != 0 ? CoPairVerdict{ false, langs } : CoPairVerdict{ true, 0 };
}
inline const char* coPairAttr( bool isDepCapable, bool isSurprising ) noexcept
{
    if( !isDepCapable )
    {
        return " dep_capable=\"0\"";
    }
    return isSurprising ? " surprising=\"1\"" : "";
}
// The fourth state rides beside it: noEdgeLangs != 0 only on a dependency-capable pair whose surprising is false (coPairVerdict).
inline std::string coPairAttr( const CoPartner& p )
{
    std::string attr( coPairAttr( p.depCapable, p.surprising ) );
    attr += noFileEdgesAttrXml( p.noEdgeLangs );
    return attr;
}
// The MCP twin's JSON key for the same fourth state: present only where the XML row carries no_file_edges=.
inline std::string coPairNoEdgeKeyJson( const CoPartner& p )
{
    return p.depCapable && p.noEdgeLangs != 0 ? ",\"no_file_edges\":\"" + noFileEdgeLangTags( p.noEdgeLangs ) + "\"" : std::string();
}

// THE SUPPORT FLOOR — the shared commits a partner needs before it is reported. Every partner list says it (floor="3":
// --cochange=FILE's root, --situ's [3] header, <partners>, and their JSON twins), beside each row's own count (together=):
// a row's percentage alone cannot tell 2 of 3 commits from 200 of 300 (bench/cochange; owner ruling 2026-11-26).
inline constexpr std::uint32_t kCoSupportFloor = 3;

// Partners of `fileSubstr`: files that historically change in the same commit. deg = fraction of the
// file's commits the partner also appears in; surprising = no transitive static #include either way (A4-F22:
// a one-hop-indirect include like A.cpp→A.h→B.h counts as a dependency, so is NOT surprising). Shared by the
// --cochange=FILE CLI mode and the MCP `cochange` verb. `scope`: nullptr (default, and the MCP verb's
// call) reproduces the pre-flag "18 months ago" window byte-for-byte; a non-null active scope (CLI
// --since=REV|DATE) overrides it — see gitCommitFileSets.
// Precomputed-sets overload (A4-P10): identical result to the git-driven form below, but answers from an
// ALREADY-MINED `sets` (gitCommitFileSets(root, ing, "18 months ago", 30) — or a scoped variant) instead of
// spawning its own `git log` popen. A --situ / --pr-context call probes MANY files; mining once and sharing
// `sets` across every probe kills the O(probes) subprocess storm (the same fix gitFileAuthors got). Pure: no
// git, no I/O. Callers that probe one file (the CLI --cochange / MCP verb) use the git-driven wrapper below.
// `outSubWindows` (optional): the recurrence denominator this call actually used, for the emitter's
// `sub_windows=` disclosure. Nobody may publish recur= without it — see kCoRecurSubWindows above.
// `minSupport`: kCoSupportFloor, or kCoTailSupport when a one-seed caller collects the tail's candidates (situ.h).
inline std::vector<CoPartner> cochangePartners( const IngestResult& ing, std::string_view fileSubstr, std::uint32_t& outCommits,
                                                const std::vector<std::vector<std::uint32_t>>& sets, std::uint32_t* outSubWindows = nullptr,
                                                CoCouplingCache* couplingCache = nullptr,   // multi-probe callers share one (see CoCouplingCache)
                                                std::uint32_t minSupport = kCoSupportFloor )
{
    outCommits = 0;
    if( outSubWindows )
    {
        *outSubWindows = coEffectiveSubWindows( sets.size() );
    }
    std::vector<CoPartner> res;
    const std::uint32_t fid = resolveFileSuffix( ing, fileSubstr );
    if( fid == UINT32_MAX )
    {
        return res;
    }
    if( sets.empty() )
    {
        return res;
    }

    // Clio recurrence: the SAME partition the repo-wide scan uses, from the shared helpers above, so
    // the two paths cannot report different recur= for one pair (§P9.1's lesson, one attribute over).
    const std::uint32_t subWindows = coEffectiveSubWindows( sets.size() );

    std::vector<std::uint32_t>            freq( ing.files.size(), 0 );
    HashMap<std::uint32_t, std::uint32_t> together;                          // other file id → shared commits
    HashMap<std::uint32_t, std::uint32_t> recurMask;                         // other file id → sub-windows containing a joint commit
    for( std::size_t commitIndex = 0; commitIndex < sets.size(); ++commitIndex )
    {
        const std::vector<std::uint32_t>& cs = sets[ commitIndex ];
        const bool has = rw::sortutil::binarySearch( cs.begin(), cs.end(), fid );    // cs is sorted+unique
        for( std::uint32_t f : cs )
        {
            ++freq[f];
        }
        if( !has )
        {
            continue;
        }
        const std::uint32_t bit = std::uint32_t( 1u ) << coSubWindowOf( commitIndex, sets.size(), subWindows );
        for( std::uint32_t f : cs )
        {
            if( f != fid )
            {
                ++together[f];
                recurMask[f] |= bit;
            }
        }
    }
    outCommits = freq[fid];

    // A4-F22 / P9.1: "surprising" must mean "no static #include coupling *either way, transitively*" —
    // see StaticIncludeCoupling above, the ONE predicate shared with --cochange's repo-wide pair scan
    // in main.cpp (P9.1 was the two paths disagreeing).
    // Built at most once per ingest when the caller passes `couplingCache`; a one-off local cache otherwise.
    std::optional<CoCouplingCache> localCache;
    CoCouplingCache&               cache = couplingCache ? *couplingCache : localCache.emplace( ing );
    for( const auto& [other, n] : together )
    {
        if( n >= minSupport )
        {
            // §A9.3: surprising= is gated on BOTH sides being dependency-capable — see coPairDependencyCapable.
            const bool isDepCapable = coPairDependencyCapable( ing, fid, other );
            const auto maskIt       = recurMask.find( other );
            const CoPairVerdict verdict = coPairVerdict( ing, fid, other, isDepCapable, isDepCapable && cache.get( ing ).isStaticallyCoupled( fid, other ) );
            res.push_back( { other, n, coConfidence( n, freq[fid] ), coConfidence( n, freq[other] ),
                             coRecurrenceOf( maskIt == recurMask.end() ? 0u : maskIt->second ),
                             verdict.surprising, isDepCapable, verdict.noEdgeLangs } );
        }
    }
    std::sort( res.begin(), res.end(), [ & ]( const CoPartner& x, const CoPartner& y )
               { return x.deg != y.deg ? x.deg > y.deg : ing.files[x.fileId] < ing.files[y.fileId]; } );
    return res;
}

// ── THE CORROBORATED TAIL — a ONE-seed question's list, filled to kCoTailFillTo with 2-commit partners something corroborates ──
// MEASURED (bench/cochange; decision_rule_4repo, 2026-11-26): lowering the floor to 2 for one seed raised Hit@10 on ripwire,
// kubernetes, django and fastify, and cut the share of listed partners that were real on three of them — a bare 2-commit
// partner is mostly noise. So the floor stays kCoSupportFloor and a 2-commit partner joins only when (C) it moved in at least
// kCoTailMinConfidence of the seed's commits, or (S) the code links the files (CoSeedLinks). The tail ranks below every
// support row (confidence desc, path asc) and only FILLS: it never displaces a support row, and adds nothing once the list
// holds kCoTailFillTo rows. Several seeds get no tail: their merge already supplies the corroboration. Each row says why=.
// The tail itself (CoSeedLinks, coCorroboratedTail) is in situ.h: its test-of rule is testmap.h's, and testmap.h includes this file.
inline constexpr std::uint32_t kCoTailSupport         = 2;
inline constexpr double        kCoTailMinConfidence   = 0.5;
inline constexpr std::size_t   kCoTailFillTo          = 10;
inline constexpr std::size_t   kCoTailSameDirMaxFiles = 20;

// git-driven form: mine the co-change file-sets for THIS one probe, then delegate to the precomputed overload.
// The single-probe callers (CLI --cochange, MCP `cochange`) keep this signature. Multi-probe callers
// (--situ / --pr-context) must hoist gitCommitFileSets("18 months ago", 30, scope) out of their loop and use
// the overload above instead — see A4-P10.
// `minSupport`: --cochange=FILE and the MCP verb pass kCoTailSupport and hand the result to situ.h coCorroboratedTail.
inline std::vector<CoPartner> cochangePartners( const std::string& root, const IngestResult& ing, std::string_view fileSubstr, std::uint32_t& outCommits, const SinceScope* scope = nullptr,
                                                std::uint32_t onlyRoot = UINT32_MAX,   // multi-root §5: mine ONLY within that root
                                                std::uint32_t* outSubWindows = nullptr, std::uint32_t minSupport = kCoSupportFloor )
{
    PROFILE_SCOPE_DESCRIBE( "gitmine: cochangePartners (--cochange)" );
    outCommits = 0;
    if( outSubWindows )
    {
        *outSubWindows = 0;   // unknown file / no history ⇒ no partition was made, and the emitter must say 0, not 3
    }
    if( resolveFileSuffix( ing, fileSubstr ) == UINT32_MAX )
    {
        return {}; // unknown file → no git call, as before
    }
    const auto sets = gitCommitFileSets( root, ing, "18 months ago", 30, scope, onlyRoot );
    return cochangePartners( ing, fileSubstr, outCommits, sets, outSubWindows, nullptr, minSupport );
}

// B3: cheap "could there be ANY git history above this root?" pre-check — a stat() walk up the directory
// tree looking for a `.git` entry (dir OR file: worktrees and submodules use a gitfile). Lets the co-change
// boost skip its popen entirely on non-git corpora (bare fixture copies, generated perf corpora), so those
// paths pay literally zero added cost. A hit does NOT guarantee usable history (a fresh or depth-1 clone
// has none) — the support>=3 threshold in applyCoChangeBoost is the real inertness gate; this is only the
// no-subprocess fast path. Pure filesystem reads; never spawns anything.
// The directory whose `.git` bounds `root`, by the filesystem alone (realpath'd, walking up), or "" when there is none.
inline std::string enclosingGitWorkTree( const std::string& root )
{
    char resolved[ PATH_MAX ];
    if( !os::realpath( root.c_str(), resolved ) )
    {
        return {}; // unresolvable root → treat as no repo (degrade)
    }
    std::string dir{ resolved };   // brace-init: dir( resolved ) parses as a function declarator (vexing-parse lookalike) and would pollute the symbol map

    // walk up at most 64 levels (any real path is far shallower; the bound is a hostile-symlink guard)
    for( int levelIndex = 0; levelIndex < 64 && !dir.empty(); ++levelIndex )
    {
        os::stat_t st;
        if( os::stat( ( dir + "/.git" ).c_str(), &st ) == 0 )
        {
            return dir;
        }
        if( dir == "/" )
        {
            break;
        }
        const std::size_t slash = dir.rfind( '/' );
        if( slash == std::string::npos )
        {
            break;
        }
        dir.resize( slash == 0 ? 1 : slash );   // parent dir; "/" is its own parent → loop exit above
    }
    return {};
}

inline bool hasEnclosingGitRepo( const std::string& root )
{
    const GitDiscoveryView view = gitDiscoveryView( root );   // the ONE walk-up (gitrootfacts.h); an unresolvable root has no marks → no repo (degrade)
    return view.hasDotGit();
}

// ── co-change prior boost on the --for lens rank (B3) ───────────────────────────────────────────────
//
// Multi-file localization is the weakest eval stratum, and the literature's fix is history priors: files
// that historically change WITH the files the ranker already believes in are likely part of the same
// change surface even when they share no words with the query. This is the bounded, deterministic wiring
// of that signal: mine the last kCoBoostCommitWindow commits (commit-count window — see
// gitRecentCommitFileSets for why not a date window), take the top kCoBoostSeedCount ranked symbols'
// files as SEEDS, and give a small score boost to the strongest co-change partner files' best symbols.
//
// The hard promises (each one gated in test/cochangeboostcheck.sh):
//   * seeds are UNCHANGEABLE — every boosted score is clamped strictly below the lowest seed score
//     (std::nextafterf), so ranks 1..seedCount are identical boost-on vs boost-off;
//   * inert without history — a depth-1 / no-git tree can never reach the >=3-shared-commits support
//     threshold, so lensRank is untouched and output is BYTE-IDENTICAL to boost-off;
//   * bounded — at most kCoBoostMaxPartnerFiles files × kCoBoostMaxSymbolsPerFile symbols are touched;
//   * deterministic — sets come in git-log order, every reduction is over fileId-indexed arrays, and
//     both selection sorts use total orders ((deg desc, path asc) / (score desc, id asc)).

// Fixed knobs — deliberately NOT flags (one documented behavior, one ablation switch to kill it whole).
// Two of the three CUT INVISIBLE EVIDENCE and therefore disclose (mention.h CapDisclosure states the rule):
// kCoBoostMaxPartnerFiles drops whole partner files that then appear nowhere, and kCoBoostMaxFilesPerCommit
// throws away whole COMMITS before the boost ever reads them, so a partner that only ever moves inside big
// refactor commits is silently unreachable. kCoBoostMaxSymbolsPerFile does NOT: it trims symbols out of a
// partner file whose promoted rows already carry p="<that file>", so the caller can see the file and page
// into it, and it fires on nearly every promotion (any real file has more than three symbols).
inline constexpr std::uint32_t kCoBoostCommitWindow      = 500;    // last-N-commits mining window (matches the eval's --history-depth=500 deepening)
inline constexpr std::size_t   kCoBoostMaxFilesPerCommit = 30;     // same bulk-commit cap as the other co-change miners here
inline constexpr std::uint32_t kCoBoostSeedCount         = 3;      // seeds = the top-3 positively-scored symbols' files
inline constexpr std::uint32_t kCoBoostSupport           = kCoSupportFloor;   // a partner must share >= 3 commits with a seed file (cochangePartners' floor)
inline constexpr std::size_t   kCoBoostMaxPartnerFiles   = 8;      // strongest partners only, by (deg desc, path asc)
inline constexpr std::size_t   kCoBoostMaxSymbolsPerFile = 3;      // per partner file: its top-3 symbols by (lens score desc, id asc)
inline constexpr float         kCoBoostFrac              = 0.25f;  // boost = frac · deg · seedFloor — scale-free (relative to the rank's own scores)

// what the boost did, for the --for header note (all zero ⇒ nothing was touched)
struct CoBoostInfo
{
    std::uint32_t partnerFileCount   = 0;   // partner files that passed support (before the kCoBoostMaxPartnerFiles cap)
    std::uint32_t boostedFileCount   = 0;   // partner files in which at least one symbol's score actually rose
    std::uint32_t boostedSymbolCount = 0;   // symbols whose score actually rose
    CapDisclosure caps;                     // coboost_partners_capped= / coboost_commits_capped= (mention.h)
};

// Apply the co-change prior to `lensRank` in place. `sets` = per-commit changed-file sets from
// gitRecentCommitFileSets (or empty ⇒ no-op). Returns true iff at least one score changed. Pure function
// of (ing, sets, lensRank): no git, no I/O — callers own the mining (CLI --for / MCP `for` verb).
// `census` is the caller's own gitRecentCommitFileSets census (nullptr ⇒ the caller did not ask for it, and
// nothing about commits is disclosed) — the mining happens outside this pure function, so the numbers have
// to arrive with the sets they describe.
inline bool applyCoChangeBoost( const IngestResult& ing, const std::vector<std::vector<std::uint32_t>>& sets, std::vector<float>& lensRank, CoBoostInfo* outInfo = nullptr,
                                const CommitWindowCensus* census = nullptr )
{
    // EXPECTS, not DASSERT (rv-s2 review, 2026-09-19): every caller's lensRank is sized from ing.symbols by
    // construction — lexicalScoresNameExactRanked/lexicalScoresTiered return an S = ing.symbols.size() vector
    // on every path (including their own early return), optionally through anchoredLexicalRank/blendMaxNorm,
    // which preserve that size — and all 3 callers (verbs_for.h::computeLensRanking, mcpverbs.h forTaskText /
    // packTaskText) pass the SAME `ing` the vector was built from. No caller can present a mismatched size, so
    // this is the function's real precondition, not a defensive fallback for a reachable mismatch; the old
    // `!= ing.symbols.size()` re-test below was dead code and is deleted with it.
    EXPECTS( lensRank.size() == ing.symbols.size() );
    if( outInfo && census )
    {
        outInfo->caps.note( "coboost_commits_capped", "coboost_commits_total", census->bulkDropped > 0, census->commits );
    }
    if( sets.empty() || lensRank.empty() )
    {
        return false;
    }

    // seeds: the top kCoBoostSeedCount symbols under the serializer's own total order (score desc, id asc),
    // positive scores only — a query that matched nothing has no seeds and therefore no boost.
    NodeId seedIds[ kCoBoostSeedCount ];
    std::uint32_t seedSymbolCount = 0;
    {
        for( NodeId id = 0; id < NodeId( lensRank.size() ); ++id )
        {
            if( !( lensRank[id] > 0.0f ) )
            {
                continue;
            }
            // insertion sort into the tiny fixed seed array (score desc, id asc)
            std::uint32_t at = seedSymbolCount < kCoBoostSeedCount ? seedSymbolCount : kCoBoostSeedCount;
            while( at > 0 && ( lensRank[id] > lensRank[seedIds[at - 1]] || ( lensRank[id] == lensRank[seedIds[at - 1]] && id < seedIds[at - 1] ) ) )
            {
                --at;
            }
            if( at >= kCoBoostSeedCount )
            {
                continue;
            }
            for( std::uint32_t k = ( seedSymbolCount < kCoBoostSeedCount ? seedSymbolCount : kCoBoostSeedCount - 1 ); k > at; --k )
            {
                seedIds[k] = seedIds[k - 1];
            }
            seedIds[at] = id;
            if( seedSymbolCount < kCoBoostSeedCount )
            {
                ++seedSymbolCount;
            }
        }
    }
    if( seedSymbolCount == 0 )
    {
        return false;
    }
    const float seedFloor = lensRank[ seedIds[ seedSymbolCount - 1 ] ];   // lowest seed score — the unbreakable ceiling
    ASSUME( seedFloor > 0.0f );

    // seed FILES (deduped, seed-rank order; <= kCoBoostSeedCount of them)
    std::uint32_t seedFiles[ kCoBoostSeedCount ];
    std::uint32_t seedFileCount = 0;
    for( std::uint32_t s = 0; s < seedSymbolCount; ++s )
    {
        const std::uint32_t f = ing.symbols[ seedIds[s] ].fileId;
        bool isKnown = false;
        for( std::uint32_t k = 0; k < seedFileCount; ++k )
        {
            if( seedFiles[k] == f )
            {
                isKnown = true;
                break;
            }
        }
        if( !isKnown )
        {
            seedFiles[seedFileCount++] = f;
        }
    }

    // one pass over the commit sets: per-file commit frequency + per-seed-file shared-commit counts
    const std::size_t fileCount = ing.files.size();
    std::vector<std::uint32_t> freq( fileCount, 0u );
    std::vector<std::uint32_t> together[ kCoBoostSeedCount ];
    for( std::uint32_t k = 0; k < seedFileCount; ++k )
    {
        together[k].assign( fileCount, 0u );
    }
    for( const std::vector<std::uint32_t>& cs : sets )
    {
        for( const std::uint32_t f : cs )
        {
            if( f < fileCount )
            {
                ++freq[f];
            }
        }
        for( std::uint32_t k = 0; k < seedFileCount; ++k )
        {
            if( !rw::sortutil::binarySearch( cs.begin(), cs.end(), seedFiles[k] ) )
            {
                continue; // cs is sorted+unique (gitLogFileSets flush)
            }
            for( const std::uint32_t f : cs )
            {
                if( f != seedFiles[k] && f < fileCount )
                {
                    ++together[k][f];
                }
            }
        }
    }

    // partner degree per file: max over seed files of together/freq(seed), gated on the support threshold.
    // Seed files themselves are never partners (their symbols must stay exactly where the ranker put them).
    struct Partner { std::uint32_t fileId; double deg; };
    std::vector<Partner> partners;
    for( std::uint32_t f = 0; f < fileCount; ++f )
    {
        bool isSeedFile = false;
        for( std::uint32_t k = 0; k < seedFileCount; ++k )
        {
            if( seedFiles[k] == f )
            {
                isSeedFile = true;
                break;
            }
        }
        if( isSeedFile )
        {
            continue;
        }
        double deg = 0.0;
        for( std::uint32_t k = 0; k < seedFileCount; ++k )
        {
            if( together[k][f] >= kCoBoostSupport && freq[ seedFiles[k] ] > 0 )
            {
                deg = std::max( deg, double( together[k][f] ) / double( freq[ seedFiles[k] ] ) );
            }
        }
        if( deg > 0.0 )
        {
            partners.push_back( { f, deg } );
        }
    }
    if( partners.empty() )
    {
        return false;
    }
    if( outInfo )
    {
        outInfo->partnerFileCount = std::uint32_t( partners.size() );
        // Read BEFORE the resize below: partners.size() here is the true number of files that passed the
        // support threshold, so coboost_partners_total= is exact at no cost.
        outInfo->caps.note( "coboost_partners_capped", "coboost_partners_total",
                            partners.size() > kCoBoostMaxPartnerFiles, std::uint64_t( partners.size() ) );
    }

    // strongest partners only: (deg desc, path asc) is a total order (paths are unique) → deterministic cap
    std::sort( partners.begin(), partners.end(), [ &ing ]( const Partner& x, const Partner& y )
               { return x.deg != y.deg ? x.deg > y.deg : ing.files[x.fileId] < ing.files[y.fileId]; } );
    if( partners.size() > kCoBoostMaxPartnerFiles )
    {
        partners.resize( kCoBoostMaxPartnerFiles );
    }

    // collect each kept partner file's symbols (id-asc by construction of the single pass)
    HashMap<std::uint32_t, std::uint32_t> partnerIndexByFile;
    partnerIndexByFile.reserve( partners.size() );
    for( std::uint32_t p = 0; p < partners.size(); ++p )
    {
        partnerIndexByFile[partners[p].fileId] = p;
    }
    std::vector<std::vector<NodeId>> partnerSymbols( partners.size() );
    for( const Symbol& sym : ing.symbols )
    {
        const auto it = partnerIndexByFile.find( sym.fileId );
        if( it != partnerIndexByFile.end() )
        {
            partnerSymbols[it->second].push_back( sym.id );
        }
    }

    // boost: each partner file's top kCoBoostMaxSymbolsPerFile symbols (score desc, id asc) gain
    // frac·deg·seedFloor, clamped STRICTLY below the lowest seed score — so a partner symbol can enter the
    // lower bundle (even from score 0, the multi-file miss case) but can never displace a seed, and a
    // symbol already at/above the seed floor is left untouched (the boost never lowers a score).
    const float clampCeil = std::nextafterf( seedFloor, 0.0f );
    std::uint32_t boostedSymbolCount = 0, boostedFileCount = 0;
    for( std::uint32_t p = 0; p < partners.size(); ++p )
    {
        std::vector<NodeId>& ids = partnerSymbols[p];
        if( ids.empty() )
        {
            continue;
        }
        std::sort( ids.begin(), ids.end(), [ &lensRank ]( NodeId a, NodeId b )
                   { return lensRank[a] != lensRank[b] ? lensRank[a] > lensRank[b] : a < b; } );
        const float boostAdd = kCoBoostFrac * float( partners[p].deg ) * seedFloor;
        bool fileRose = false;
        for( std::size_t i = 0; i < ids.size() && i < kCoBoostMaxSymbolsPerFile; ++i )
        {
            const NodeId id = ids[i];
            float boosted = lensRank[id] + boostAdd;
            if( boosted > clampCeil )
            {
                boosted = clampCeil;
            }
            if( boosted > lensRank[id] )
            {
                lensRank[id] = boosted;
                ++boostedSymbolCount;
                fileRose = true;
            }
        }
        if( fileRose )
        {
            ++boostedFileCount;
        }
    }
    if( outInfo )
    {
        outInfo->boostedSymbolCount = boostedSymbolCount;
        outInfo->boostedFileCount   = boostedFileCount;
    }
    return boostedSymbolCount > 0;
}


// Promoted from main.cpp (2026-08-29 main.cpp split): the per-file churn miners are consumed by four verb
// families (--hotspots/--ensemble, --quality-panel, --cochange's change views, --plan-lanes, --html) — the
// cross-family class, so they live here with the git mining they drive rather than in any one family file.
// Per-file commit count over a recent window (`git log -c --since=... --name-only`; the `-c` is
// gitmine.h::kMergeDiffArgs — a merge commit's own content is mined, and merged-branch work is not
// double-counted. Without it this walk was silent about every merge, and a file whose only history is a
// merge commit read churn=0 with nothing disclosing it). Churn is the
// orthogonal-to-complexity axis: hotspot = complexity × churn (CodeScene's key insight — complex code
// that never changes costs nothing; complex code that changes constantly is where bugs live).
// `scope`: nullptr (default) reproduces the pre-flag `--since=<since>` window byte-for-byte; a non-null
// active scope (CLI --since=REV|DATE, see gitmine.h resolveSinceScope) overrides it with the resolved
// window — REV form as the resolved commit's deterministic `<sha>..` range, date form as `--since=DATE`
// (wall-clock-relative).
// Its git half (gitChurnTally) reads no ingest: GIT-WAIT (--html) runs it on a worker before the ingest and hands the tally
// to gitChurnCounts afterwards (main.cpp startHtmlChurnTally) — the same child, the same counts.
struct ChurnTally
{
    rw::HashMap<std::string, std::uint32_t> counts;   // repo-relative path → # commits touching it
    bool                                    notRun = false;
};

// The git half: one walk over the window, tallied per repo-relative path. Reads no ingest.
inline ChurnTally gitChurnTally( const std::string& root, const char* since, const rw::SinceScope* scope = nullptr )
{
    const std::string windowArgs = rw::historyWindowArgs( root, scope, since );
    // Through THE record walk (forEachGitLogRecord): the same paths, with its --no-renames, its budget and its cut disclosure.
    ChurnTally           tally;
    const rw::GitLogWalk walk = rw::forEachGitLogRecord( root, windowArgs, rw::GitWalkKind::ChurnCounts, [ & ]( const rw::GitLogRecord& rec )
    {
        for( const std::string& p : rec.paths )
        {
            ++tally.counts[p];
        }
    } );
    tally.notRun = walk.notRun;
    return tally;
}

// The ingest half rides gitChurnCounts itself: `prefetched` is a tally the caller already walked (main.cpp's --html worker);
// null walks it here. False when git could not be mined or no in-window commit touched anything.
inline bool gitChurnCounts( const std::string& root, const rw::IngestResult& ing, std::vector<std::uint32_t>& out, const char* since, const rw::SinceScope* scope = nullptr,
                     std::uint32_t onlyRoot = UINT32_MAX,   // multi-root §5: count ONLY files of that root
                     const ChurnTally* prefetched = nullptr )
{
    const ChurnTally  walked = prefetched != nullptr ? ChurnTally{} : gitChurnTally( root, since, scope );
    const ChurnTally& tally  = prefetched != nullptr ? *prefetched : walked;
    if( tally.notRun )
    {
        return false;
    }
    if( tally.counts.empty() )
    {
        return false;   // no in-window commit touched anything — the caller's "empty churn" case, NOT an error (see --hotspots' two causes)
    }

    // Map the per-path tally onto ingested fileIds through THE ONE specificity-ordered mapper (§H6,
    // gitmine.h::mapChurnCountsOntoFiles). This loop used to be spelled here AND in gitmine.h's
    // resolveCommitStream, both ending in "first match in the bucket wins" — so a root-level file's count
    // silently overwrote a subdirectory file's with the same basename, on --hotspots and on --for's churn=
    // lens alike. The shared mapper prefers an EXACT repo-relative match, otherwise the least-unexplained
    // prefix, and refuses (disclosing it) on a tie.
    rw::mapChurnCountsOntoFiles( tally.counts, ing, out, onlyRoot );
    return true;
}
// THE per-file churn mining every churn-consuming verb shares: one window, one multi-root merge rule, one
// definition of "git could not be mined at all" (false ⇒ every caller must report UNAVAILABLE rather than
// treat an all-zero vector as "nothing changed"). Extracted from the --hotspots block when --ensemble became
// its second caller — a second copy of a 20-line per-root merge loop is exactly the clone --quality-delta
// flags, and it is also how the two verbs' windows would silently diverge one round from now.
// `since`/`rootScope`: the single-root path uses the caller's ALREADY-RESOLVED scope (so --hotspots does not
// resolve it twice); the multi-root path resolves per root, because a revision is only meaningful inside the
// repository that contains it. An empty `since` means "the default window", exactly as before.
inline bool mineChurnPerFile( const rw::IngestResult& ing, const std::string& root, bool multiRoot,
                       const std::vector<rw::WorkspaceRoot>& ws, std::string_view since,
                       const rw::SinceScope& rootScope, const char* defaultWindow, std::vector<std::uint32_t>& churn )
{
    if( !multiRoot )
    {
        return gitChurnCounts( root, ing, churn, defaultWindow, since.empty() ? nullptr : &rootScope );
    }
    // §5: churn mined per root against that root's files only; merged into one labeled list below.
    bool churnOk = false;
    for( std::uint32_t r = 0; r < ws.size(); ++r )
    {
        const rw::SinceScope       perRootScope = rw::resolveSinceScope( ws[r].arg, since );
        std::vector<std::uint32_t> rootChurn( ing.files.size(), 0 );
        if( !gitChurnCounts( ws[r].arg, ing, rootChurn, defaultWindow, since.empty() ? nullptr : &perRootScope, r ) )
        {
            continue;
        }
        churnOk = true;
        // churn is the caller's out-param; rootChurn is a fresh per-iteration local (line above) — never
        // the same storage. The "nothing to do" case (this root's gitChurnCounts failing) already
        // `continue`d above.
        ASSUME_NO_ALIAS_BUF( churn, rootChurn );
        for( std::size_t f = 0; f < churn.size(); ++f )
        {
            churn[f] += rootChurn[f];
        }
    }
    return churnOk;
}
}   // namespace rw
