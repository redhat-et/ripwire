#pragma once

// mention.h — B8 (query-mention anchoring; see bench/headtohead/REPORT.md).
//
// The measured #1 loss bucket in the 4-arm competitor head-to-head: when the task text LITERALLY NAMES
// the place to look — a path (`sklearn/ensemble/_iforest.py`, even inside a GitHub URL), a dotted module
// (`transformers.optimization`), or a scoped symbol (`DTypeSchema.validate`) — the subtoken+body ranker
// dilutes those few tokens across the whole prose query and the named file can land at rank 40-60, while
// a plain BM25-over-filenames competitor lands it at rank 1-8. 4 of the 5 competitor-only strict wins
// (N=60 held-out) were exactly this shape. The fix is direct and deterministic: extract explicit mentions
// from the task text, match them against the INDEXED corpus (never the filesystem), and lift the matched
// files' best symbols / the matched symbols to just below the current top score.
//
// Contract (each promise pinned in test/mentioncheck.sh):
//   * INERT WITHOUT MENTIONS — a task that names no indexed file/module/symbol leaves lensRank untouched
//     and the output BYTE-IDENTICAL (extraction is pure string work; no I/O, no subprocess).
//   * NEVER DISPLACES #1 — boosted scores are strictly BELOW the current maximum (the top hit the ranker
//     already believes in cannot be dethroned by an anchor). This is a SCORE promise (within
//     kMentionTopGapStep of the top score for the first anchored slot), not a rank promise: on a flat or
//     tied head, several unanchored candidates can sit inside that same 5% band above the anchor, so the
//     anchored hit can still land a few ranks below #1 (§L10, 2026-09-04 — measured r=5 on a flat head).
//     A symbol named directly — Scope.name, or a verbatim identifier (NAMED IDENTIFIERS) — takes that first slot.
//   * BOUNDED — at most kMentionMaxFiles files x kMentionMaxSymbolsPerFile symbols, plus at most
//     kMentionMaxDirectSymbols directly-named symbols, are touched.
//   * DETERMINISTIC — mentions keep task-text appearance order; every match set is reduced with a total
//     order (score desc, id asc / path asc); no hashing, no RNG.

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <format>       // mentionAnchorNote
#include <cstdlib>      // std::getenv — RIPWIRE_STEMTOK (stem-token lift knobs)
#include <functional>   // std::greater
#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "model.h"
#include "filter.h"   // rankTierMultiplierOf / isTestSymbol — the §P4 test/fixture tier a named identifier may not lift (rule b);
                      // queryshape::classify — the shipped trace classifier (rule a)
#include "langfacts.h"   // langFacts().notCode — FOR-FILE-ANCHOR
#include "lintrules.h"   // langOfPath — FOR-FILE-ANCHOR: is a bare basename's extension a code language (isCodeExtension)
#include "infra/namesplit.h"   // isIdentChar — the ONE ASCII identifier-character predicate
#include "infra/strkern.h"     // lowerFoldAscii — foldStemKey's A-Z fold
#include "infra/sortutil.h"    // svLess — string_view order without libstdc++'s length subtraction (portablebuildcheck #6)
#include "docparse.h"   // docparse::detail::readWholeFile — countUnbacktickedDocFiles reads the markdown the index holds
#include "graph.h"   // R5: applyDocMentionBoost reads g.mentions (the doc->code backtick edges the
                      // --mentions=SYM verb already exposes) — same header gitmine.h already pulls in for
                      // an analogous "read one more Graph field" reason.

namespace rw
{

// ── CAP DISCLOSURE, both dialects at once (METHODOLOGY §9 #4, docs/LIMITS.md) ───────────────────────
//
// The caps in this file and in gitmine.h's co-boost family are INDEXING caps: they decide what the ranker
// is allowed to LIFT, upstream of any element. Nothing downstream can tell that a mention was dropped, and
// no flag, budget or paging brings it back — the answer simply does not contain the thing the task named.
// That is non-negotiable #3 ("a zero means none found, never none exists") one level above the emitters
// capdisclosurecheck.sh already closed, which is why the disclosure has to be built HERE and carried out
// rather than reconstructed at each verb.
//
// THE RULE, because it decides which caps get an attribute and which get a comment: DISCLOSE WHEN THE CUT
// CONTENT IS NOT OTHERWISE VISIBLE IN THE ANSWER. A cap that trims symbols out of a file the bundle NAMES
// on the rows it did serve costs zero bytes and carries a measured comment at its declaration instead —
// the caller can see the file and page into it. A cap that drops a file, a symbol, a doc or a whole commit
// that appears NOWHERE carries a conditional attribute.
//
// COST: zero unless a cap actually bit. Nothing is emitted while `fired` is false — the pr_converged shape
// (src/prconverge.h), and the one thing separating a disclosure from a tax. Never `*_capped="0"`, and
// never a `*_total=` equal to the count already shown.
struct CapDisclosure
{
    // The placeholder below is spelled `<x>` rather than a word on purpose: docs/limits_build.py harvests
    // `[a-z_]+_capped` out of this file to decide which caps it discloses, so a lower-case placeholder —
    // even inside a comment — lands in the generated table as an attribute that does not exist. Caught by
    // reading the regenerated table rather than trusting it; a generated doc is only as honest as its input.
    std::string xml;    // ` <x>_capped="1" <x>_total="N"` — spliced onto the answer's own root
    std::string json;   // `,"<x>_capped":true,"<x>_total":N` — the --json twin, same facts, same order

    // `totalAttr` may be nullptr where the true count is not exactly computable without changing what the
    // cap keeps; the honest disclosure is then the FACT of the cut alone, and the declaration says why.
    void note( const char* cappedAttr, const char* totalAttr, bool fired, std::uint64_t total )
    {
        if( !fired )
        {
            return;
        }
        xml  += std::string( " " ) + cappedAttr + "=\"1\"";
        json += std::string( ",\"" ) + cappedAttr + "\":true";
        if( totalAttr )
        {
            const std::string n = std::to_string( total );
            xml  += std::string( " " ) + totalAttr + "=\"" + n + "\"";
            json += std::string( ",\"" ) + totalAttr + "\":" + n;
        }
    }
    bool fired() const noexcept { return !xml.empty(); }
};

// The prose half: the clause a reader meets on the first screen, carrying the attribute VERBATIM so it is
// self-defining (legendcoveragecheck's `defined` predicate is `name=`, the same reason dropped_positive=
// needs no legend clause of its own). No "--" in it: it rides inside an XML comment, where a double hyphen
// is ill-formed (G4). "" when nothing fired, so the notes it is appended to stay exactly as they were.
//
// LENGTH IS NOT COSMETIC HERE, and the first cut of this clause proved it. A --for header composed BEFORE
// the signature ladder runs is charged against kForPayloadBudgetBytes, so bytes spent on a note are bytes
// taken from ranked rows: at 122 B of fixed prose this clause cost a whole <d> row on three of the sixteen
// real invocations measured for this lane, and 204 B of evidence on a fourth. Two things fixed that, and
// both are load-bearing — the clause was trimmed to ~50 B, and on --for it is now spliced in AFTER the
// ladder has run (verbs_for.h, the splice budget_bytes= uses), so the <sigs> block is byte-identical to
// what it was and the disclosure is paid for in bytes rather than in evidence. Re-measured after both:
// twelve of the sixteen are byte-identical and the four that disclose pay +106 B with no row lost.
inline std::string capDisclosureNote( const CapDisclosure& disc )
{
    return disc.fired() ? ( " [cut:" + disc.xml + " — an indexing cap dropped content not shown here]" ) : std::string();
}

// A bundle carries a disclosure in THREE accumulators — prose clause, XML attributes, JSON keys — and each
// of the three lift passes contributes to all three. Appending them in lockstep here is the point: nine
// hand-written call sites (three passes × --for, --pack-task and the MCP twin) is nine chances for one
// surface to learn a fact the other two do not, and mcpattrparitycheck exists because that has happened.
// Every one of the three is "" unless a cap actually bit, so a bundle that lost nothing still pays nothing.
inline void absorbCapDisclosure( const CapDisclosure& disc, std::string& note, std::string& xmlAttrs, std::string& jsonKeys )
{
    ASSUME_NO_ALIAS3( note, xmlAttrs, jsonKeys );
    note     += capDisclosureNote( disc );
    xmlAttrs += disc.xml;
    jsonKeys += disc.json;
}

// Record one cap into a census the caller may not have asked for. Null-tolerant on purpose: `outInfo` is
// optional on every boost entry point in this file, and without this the three census statements would each
// be wrapped in a guard of its own, which buries the facts they record inside control flow that says nothing.
template<class InfoT>
inline void noteCap( InfoT* outInfo, const char* cappedAttr, const char* totalAttr, bool fired, std::uint64_t total )
{
    if( outInfo )
    {
        outInfo->caps.note( cappedAttr, totalAttr, fired, total );
    }
}

// Fixed knobs — deliberately NOT flags (one documented behavior, one ablation switch to kill it whole).
// The three that CUT INVISIBLE CONTENT disclose (see CapDisclosure above); kMentionMaxSymbolsPerFile does
// not, and that is a measurement, not an oversight: it only ever trims symbols out of a file every one of
// whose surviving rows carries p="<that file>", so the caller can see the file and expand it. It also fires
// on essentially every anchored query (any real source file has more than three symbols), so an attribute
// there would be a per-answer tax paid for a fact already on the screen.
//
// HOW OFTEN THE THREE ACTUALLY FIRE, measured over 39 realistic --for tasks against this tool's own tree
// (2026-09-10, the cap-disclosure round): kMentionMaxRawTokens 1/39, kMentionMaxFiles 3/39, and
// kMentionMaxDirectSymbols 0/39. All three firings came from the same shape — a task that pastes SEVERAL
// paths, which is exactly the multi-file localization case B8 exists for. The kMentionMaxFiles 3/39 is an
// UPPER BOUND: it was read off the first cut of the flag, which reported a scan's STOP as a cut on exactly
// that multi-path shape (see mentionUnkeptFiles), and the 39-task list was not kept, so it cannot be re-derived. The zero is a property of this
// corpus, not of the cap: it takes more than eight definitions of one Scope.name for the cap to bite, and
// a C++ tree with unique method names has none. The class is real and gated on a fixture that does
// (test/mentioncapcheck.sh arm C), and the attribute costs nothing on the runs where it stays silent, so
// the zero is recorded here rather than used as an argument to leave the cut unsaid.
inline constexpr std::size_t kMentionMaxRawTokens      = 16;     // extraction cap: first N candidate mention tokens, text order
inline constexpr std::size_t kMentionMaxFiles          = 4;      // strongest evidence only: files named first in the text
inline constexpr std::size_t kMentionMaxSymbolsPerFile = 3;      // per mentioned file: its top symbols by (lens score desc, id asc)
inline constexpr std::size_t kMentionMaxDirectSymbols  = 8;      // directly-named (Scope.name / identifier) symbols, task-text order kept
inline constexpr float       kMentionTopGapStep        = 0.05f;  // slot i lands at top*(1 - step*(i+1)) — below #1, above the pack

struct MentionBoostInfo
{
    std::uint32_t fileCount   = 0;   // rules (a)-(e): files NAMED in the task that received a boost
    std::uint32_t symbolCount = 0;   // rules (a)-(e): symbols lifted (named-file-derived + direct)
    // rule (f), the stem-token lift: files a task WORD spells (never named) and the rows it placed. Kept apart from the named
    // counts because the lift makes a different promise (a bounded file-rank slot, not the 5% ladder) — mentionAnchorNote.
    std::uint32_t stemFileCount   = 0;
    std::uint32_t stemSymbolCount = 0;
    std::uint32_t stemTopFileRank = 0;   // the best 1-based file rank the stem lift may place a file at (StemTokKnobs::topSlot + 1)
    std::uint32_t total() const noexcept { return fileCount + symbolCount + stemFileCount + stemSymbolCount; }   // mention_anchored=
    // The symbols the task NAMES exactly — a written Scope.name whose scope and name both match a definition (rule (b)), id
    // ascending, whether or not the lift had to raise them. Not rule (d)'s resolved identifiers: those resolve a name by its
    // qualifier's nearest match (`AutoModelForCausalLM.from_pretrained` reads a sibling class's method), a guess no later pass
    // should defend — except a BARE one spelled as the index's only symbol of that name (`a_start()`): nothing was chosen, and a
    // filler file of `a_start_variant_N` namesakes must not pool past it (pymodcallsitescheck X8). Later passes that add to
    // scores read it so they never sink a named symbol below a row it led (filepool.h).
    std::vector<NodeId> namedSymbols;
    // What the caps above took away. Filled even when applyMentionBoost returns FALSE — a task whose only
    // named file fell outside the extraction window lifts nothing at all, and that is precisely the run a
    // caller most needs told about, so the caller reads this whether or not the boost moved a score.
    CapDisclosure caps;
};

// The slot-ladder's placement step, factored out because every env-gated lift that uses this vocabulary
// (siblift.h, filepool.h, expand.h) repeats it identically: rank `fileId`'s positive symbols best-first,
// then raise the top kMentionMaxSymbolsPerFile of them to `slot` via max() placement (never LOWERS a
// symbol already scored higher, so #1 is never displaced by construction). Returns how many symbols this
// call actually raised — 0 means the file had nothing to promote (every candidate was already >= slot, or
// had no positive score at all), which is what lets a caller tell "the lift ran" apart from "the lift
// moved something" for its own disclosure.
inline std::uint32_t promoteFileSymbolsToSlot( const IngestResult& ing, std::vector<float>& lensRank, std::uint32_t fileId, float slot )
{
    std::vector<std::pair<float, NodeId>> symbols;
    for( std::size_t k = 0; k < ing.symbols.size(); ++k )
    {
        if( ing.symbols[k].fileId == fileId && lensRank[k] > 0.f )
        {
            symbols.emplace_back( lensRank[k], NodeId( k ) );
        }
    }
    std::sort( symbols.begin(), symbols.end(), []( const auto& a, const auto& b )
               { return a.first != b.first ? a.first > b.first : a.second < b.second; } );
    std::uint32_t promoted = 0;
    for( std::size_t k = 0; k < symbols.size() && k < kMentionMaxSymbolsPerFile; ++k )
    {
        if( slot > lensRank[ symbols[k].second ] )
        {
            lensRank[ symbols[k].second ] = slot;
            ++promoted;
        }
    }
    return promoted;
}

// The "<a>,<b>" env-value grammar every one of these lifts is configured with (RIPWIRE_SIBLIFT,
// RIPWIRE_POOL, RIPWIRE_EXPAND): two decimal integers separated by one comma, each capped. Extracted
// 2026-09-10 (lift-disclosure round) after the three per-file copies — once each was split into its own
// parse function so a malformed value could be told apart from an unset one — were flagged as a
// duplication clone of each other; before that split they were similar enough in spirit but different
// enough in shape (one env-fetch inlined here, an extra overflow guard there) that the clone detector
// had not matched them, but that was never a reason to keep three copies of one grammar.
//
// BEHAVIOR-PRESERVING vs. every pre-extraction copy: for any input string, the accept/reject verdict and
// the (a,b) pair returned are unchanged. The three originals differed only in WHEN the over-cap case was
// caught (immediately per-digit here, once at the end there), never in WHETHER it was caught — digit
// accumulation is monotonically non-decreasing, so an intermediate value that will end up over cap is
// already over cap the moment it first exceeds it, and a return at that instant or at the end reaches the
// identical verdict.
//
// Returns {0,0} for anything malformed OR either field over its cap — no partial credit, no
// clamp-and-guess; each caller decides what {0,0} means for it (every one of them: feature off).
inline std::pair<std::size_t, std::size_t> parseCappedCsvPair( std::string_view s, std::size_t capA, std::size_t capB )
{
    const std::size_t comma = s.find( ',' );
    if( comma == std::string_view::npos || comma == 0 || comma + 1 >= s.size() )
    {
        return { 0, 0 };
    }
    std::size_t a = 0, b = 0;
    for( const char c : s.substr( 0, comma ) )
    {
        if( c < '0' || c > '9' ) { return { 0, 0 }; }
        a = a * 10 + std::size_t( c - '0' );
        if( a > capA ) { return { 0, 0 }; }
    }
    for( const char c : s.substr( comma + 1 ) )
    {
        if( c < '0' || c > '9' ) { return { 0, 0 }; }
        b = b * 10 + std::size_t( c - '0' );
        if( b > capB ) { return { 0, 0 }; }
    }
    return { a, b };
}

// One extracted candidate mention, classified by shape. `segments` are the '/'- or '.'-separated parts
// (lowercased never — corpus paths are case-sensitive).
namespace mention_detail
{

struct RawMention
{
    std::vector<std::string> segments;   // path or dotted segments, in order
    bool                     isPath = false;   // came with '/' → match as path
    std::size_t              pos    = 0;       // byte offset of the token in the task — the text order rule (c) keeps
    // FOR-FILE-ANCHOR (#466 F1): a slash-free dotted token whose last segment is a code-language extension
    // (`DynamicScreen.c`, `sync_ledger.py`, `ls.rs`) is FIRST read as a whole basename (`whole`). It used to be split
    // into the dotted chain [name, ext] only, which no indexed path can suffix-match, so a bare basename never anchored
    // in any language. The dotted reading stays: a token no indexed file has as its basename (`Location.go`, a method)
    // falls through to it unchanged. baseOnly: the token is ONLY a basename candidate — the dotted-chain prose filter
    // below dropped it before (`ls.rs`: both segments under 3 bytes), so with no such file it is skipped exactly as then.
    std::string              whole;
    bool                     baseOnly = false;
};

// FOR-FILE-ANCHOR (#466 F1): is `ext` (no dot) a code language's extension? Prose, config and data extensions are not:
// a `book.toml` / `SUMMARY.md` / `tsconfig.json` named as context keeps the reading it always had.
inline bool isCodeExtension( std::string_view ext ) noexcept
{
    if( ext.empty() || ext.size() > 6 )
    {
        return false;
    }
    std::string probe( "x." );
    probe.append( ext );
    return !langFacts( langOfPath( probe ) ).notCode;
}

// the indexed files whose basename is exactly `base` (fileId order); `out` gets at most `cap` of them, the return is the count
inline std::uint32_t filesWithBaseName( const IngestResult& ing, std::string_view base, std::vector<std::uint32_t>* out = nullptr,
                                        std::size_t cap = SIZE_MAX )
{
    std::uint32_t n = 0;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( rw::namesplit::afterLast( std::string_view( ing.files[f] ), "/" ) == base )
        {
            if( out && out->size() < cap ) { out->push_back( f ); }
            ++n;
        }
    }
    return n;
}

// How a mention's whole-basename reading resolves (RawMention::whole): how many indexed files carry that basename and the
// first of them. files == 0 for a mention with no basename reading.
struct BaseReading
{
    std::uint32_t files = 0;
    std::uint32_t file  = 0;
};
inline BaseReading wholeBaseReading( const IngestResult& ing, const RawMention& m )
{
    BaseReading r;
    if( m.whole.empty() )
    {
        return r;
    }
    std::vector<std::uint32_t> first;
    r.files = filesWithBaseName( ing, m.whole, &first, 1 );
    if( !first.empty() )
    {
        r.file = first.front();
    }
    return r;
}

// Hoisted to infra/namesplit.h (a leaf header) when pattern.h needed the same predicate; the spelling
// stays via a using-declaration so every call site below — and its gates — are byte-identical.
using rw::namesplit::isIdentChar;
using rw::namesplit::isIdentStart;
using rw::namesplit::hasIdentifierShape;

// token characters: identifiers plus the joiners that make a path/module/symbol mention ('.', '/', '-')
inline bool isTokenChar( char c ) noexcept { return isIdentChar( c ) || c == '.' || c == '/' || c == '-'; }

// basename of an indexed path, and the same with its extension stripped ("src/a/b.py" → "b.py", "b")
inline std::string_view baseNameOf( std::string_view path ) noexcept
{
    return rw::namesplit::afterLast( path, "/" );
}
inline std::string_view stripExt( std::string_view name ) noexcept
{
    const std::size_t dot = name.rfind( '.' );
    return ( dot == std::string_view::npos || dot == 0 ) ? name : name.substr( 0, dot );
}

// A path's STEM — its basename with the last extension dropped ("src/a/b_test.py" → "b_test"). Both halves
// already lived here; the PAIR was being re-spelled at four call sites (testmap.h twice, situ.h, binstale.h),
// which is exactly the new-clone-of-a-reused-helper --quality-delta reports. One name, one composition.
inline std::string_view pathStem( std::string_view path ) noexcept { return stripExt( baseNameOf( path ) ); }

// does `path` end with the mention's segments as whole path components (extension-agnostic on the last)?
// e.g. segments [transformers, optimization] matches "src/transformers/optimization.py".
inline bool pathSuffixMatches( std::string_view path, const std::vector<std::string>& segments ) noexcept
{
    if( segments.empty() )
    {
        return false;
    }

    // last segment: whole basename, basename-with-extension, or basename-sans-extension
    const std::string_view base = baseNameOf( path );
    const std::string&     last = segments.back();
    std::string_view       remaining;
    if( base == last )
    {
        remaining = path.substr( 0, path.size() - base.size() );
    }
    else if( stripExt( base ) == last )
    {
        remaining = path.substr( 0, path.size() - base.size() );
    }
    else
    {
        return false;
    }

    // earlier segments must match the preceding whole components right-to-left
    // (decrement INSIDE the body — the `i-- > 0` idiom wraps the unsigned at loop exit, which G1's
    // integer sanitizer deliberately traps on ripwire-owned code)
    for( std::size_t i = segments.size() - 1; i > 0; )
    {
        --i;
        if( remaining.empty() || remaining.back() != '/' )
        {
            return false;
        }
        remaining.remove_suffix( 1 );
        const std::string_view comp = baseNameOf( remaining );
        if( comp != segments[i] )
        {
            return false;
        }
        remaining = remaining.substr( 0, remaining.size() - comp.size() );
    }
    return true;
}

// a package's contract file — the one file whose basename shares no token with the package's name, so
// the suffix match above can never reach it from a directory mention
inline bool isIndexBaseName( std::string_view base ) noexcept
{
    return base == "__init__.py" || base == "index.ts" || base == "index.tsx" || base == "index.js"
        || base == "mod.rs" || base == "lib.rs";
}

// does the DIRECTORY of `path` end with the mention's segments as whole path components?
// e.g. segments [vendor, requests] matches the dir of "vendor/requests/__init__.py".
inline bool dirSuffixMatches( std::string_view path, const std::vector<std::string>& segments ) noexcept
{
    const std::string_view base = baseNameOf( path );
    if( segments.empty() || base.size() >= path.size() )
    {
        return false;
    }
    std::string_view remaining = path.substr( 0, path.size() - base.size() - 1 );   // drop "/<base>"
    for( std::size_t i = segments.size(); i > 0; )
    {
        --i;
        const std::string_view comp = baseNameOf( remaining );
        if( comp != segments[i] )
        {
            return false;
        }
        remaining = remaining.substr( 0, remaining.size() - comp.size() );
        if( i > 0 )
        {
            if( remaining.empty() || remaining.back() != '/' )
            {
                return false;
            }
            remaining.remove_suffix( 1 );
        }
    }
    return true;
}

// package-directory mention lift: a mention that named NO file and NO symbol may name a source
// DIRECTORY — a backticked bare package name (`requests`) or a dotted chain (vendor.requests). Lift
// ONLY the directory's index file (isIndexBaseName): the package contract lives there, and its
// basename shares no token with the mention, so the path-suffix match can never reach it. No index
// file → no lift; precision over recall by design.
// (r2 head-to-head bucket R1: micropython-lib-947, gold requests/__init__.py at rank 35.)
inline void liftPackageDirMention( const IngestResult& ing, const RawMention& m, std::vector<std::uint32_t>& mentionedFiles )
{
    const std::size_t fileCount = ing.files.size();
    for( std::uint32_t f = 0; f < fileCount && mentionedFiles.size() < kMentionMaxFiles; ++f )
    {
        if( !isIndexBaseName( baseNameOf( ing.files[f] ) ) || !dirSuffixMatches( rootRelPath( ing, f ), m.segments ) )
        {
            continue;
        }
        if( std::find( mentionedFiles.begin(), mentionedFiles.end(), f ) == mentionedFiles.end() )
        {
            mentionedFiles.push_back( f );
        }
    }
}

// FOR-FILE-ANCHOR (#466 F1): the hyphenated / snake_case WORDS of a task (`document-remind`, `sync_ledger`) — a token of identifier
// characters and '-' with an interior '-' or '_', at least 3 bytes, not joined to a '.' or '/' (those are extractMentions' paths and
// dotted chains). Text order; a word is a FILE-STEM candidate only, resolved by resolveStemFile.
inline std::vector<std::string_view> extractStemTokens( std::string_view task )
{
    std::vector<std::string_view> out;
    std::size_t                   i = 0;
    while( i < task.size() )
    {
        if( !isIdentChar( task[i] ) )
        {
            ++i;
            continue;
        }
        const std::size_t start = i;
        while( i < task.size() && ( isIdentChar( task[i] ) || task[i] == '-' ) )
        {
            ++i;
        }
        std::size_t end = i;
        while( end > start && task[end - 1] == '-' )
        {
            --end;   // "re-" / "built-in-": a trailing joiner is punctuation
        }
        const bool joined = ( start > 0 && ( task[start - 1] == '.' || task[start - 1] == '/' ) )
                         || ( i < task.size() && ( task[i] == '.' || task[i] == '/' ) && i + 1 < task.size() && isIdentChar( task[i + 1] ) );
        const std::string_view tok = task.substr( start, end - start );
        const std::size_t      joint = tok.size() > 2 ? tok.substr( 1, tok.size() - 2 ).find_first_of( "-_" ) : std::string_view::npos;
        if( !joined && tok.size() >= 3 && tok.size() <= 200 && joint != std::string_view::npos
            && std::find( out.begin(), out.end(), tok ) == out.end() )
        {
            out.push_back( tok );
        }
    }
    return out;
}

// Does the word name exactly ONE indexed code file by its STEM (basename minus extension, case-sensitive)? Never when an
// indexed symbol has exactly that name — the name-exact route and the named-identifier lift keep those — and never a
// prose/config stem (isCodeExtension). `total` gets how many code files have that stem (0, 1 or more).
inline bool resolveStemFile( const IngestResult& ing, std::string_view word, std::uint32_t& outFile, std::uint32_t* total = nullptr )
{
    std::uint32_t n = 0;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string_view base = baseNameOf( ing.files[f] );
        const std::string_view stem = stripExt( base );
        if( stem.size() == base.size() || stem != word || !isCodeExtension( base.substr( stem.size() + 1 ) ) )
        {
            continue;
        }
        if( n == 0 )
        {
            outFile = f;
        }
        ++n;
    }
    if( total )
    {
        *total = n;
    }
    if( n != 1 )
    {
        return false;
    }
    return std::none_of( ing.symbols.begin(), ing.symbols.end(), [ & ]( const Symbol& s ) { return s.name == word && !notLexRanked( s ); } );
}

// Did kMentionMaxFiles CUT a file this mention names, or only STOP a scan? The anchor's scans stop the instant the
// list is full, so files left unexamined prove nothing: at exactly kMentionMaxFiles matches, or when an earlier
// mention already filled the list, the corpus tail may hold no file the mention names at all. Reading the stop as
// the cut said mention_files_capped="1" on answers that lifted everything the task named (mentioncapcheck arm B').
// So the verdict comes from what the mention NAMES, resolved the way an uncapped scan resolves it: (a) the longest
// path suffix that matches ANY file wins and ends resolution; (b) a Scope.name the corpus defines names a symbol,
// not a file; (c) otherwise the package-dir index files. True when that set holds a file `kept` does not.
// Read-only — the kept set, every route and every score are exactly what the capped pass decided. (b) ends
// resolution on the symbol's EXISTENCE, not on whether the symbol cap had room: a file verdict must not move
// with a different cap.
inline bool definesScopeName( const IngestResult& ing, const std::string& scope, const std::string& name ) noexcept
{
    return std::any_of( ing.symbols.begin(), ing.symbols.end(), [ & ]( const Symbol& s ) { return s.name == name && s.scope == scope && !notLexRanked( s ); } );
}

// FOR-FILE-ANCHOR: the (a0) whole-basename reading of mentionUnkeptFiles — true when it ENDS resolution (the token is a basename the
// tree has, or only ever a basename candidate); the one file it names is appended when `kept` lacks it.
inline bool wholeBaseUnkept( const IngestResult& ing, const RawMention& m, const std::vector<std::uint32_t>& kept, std::vector<std::uint32_t>& out )
{
    const BaseReading br = wholeBaseReading( ing, m );
    if( br.files == 1 && std::find( kept.begin(), kept.end(), br.file ) == kept.end() )
    {
        out.push_back( br.file );
    }
    return br.files > 0 || m.baseOnly;
}

// WHICH files this mention names that `kept` does not — appended, never cleared, so a caller can union
// across mentions. This is the old first-hit predicate's body with "return true on the first one" replaced by "collect
// them all": a bare boolean told the caller something was withheld and neither how much nor how to get it,
// which is §9-3 of docs/METHODOLOGY.md unmet, and the sibling caps in this same file already pass a total.
// Verdict-equivalent to the predicate below by construction — same resolution order, same three rules, and
// a level that resolves with only KEPT matches still ends resolution with nothing appended.
inline void mentionUnkeptFiles( const IngestResult& ing, const RawMention& m, const std::vector<std::uint32_t>& kept,
                                std::vector<std::uint32_t>& out )
{
    ASSUME_NO_ALIAS( kept, out );
    if( wholeBaseUnkept( ing, m, kept, out ) )   // FOR-FILE-ANCHOR: applyMentionBoost's (a0) reading ends resolution
    {
        return;
    }
    const std::size_t fileCount = ing.files.size();
    for( std::size_t suffixLen = m.segments.size(); suffixLen >= 1; --suffixLen )
    {
        const std::vector<std::string> suffix( m.segments.end() - suffixLen, m.segments.end() );
        const std::size_t              before = out.size();
        bool                           named  = false;
        for( std::uint32_t f = 0; f < fileCount; ++f )
        {
            if( !pathSuffixMatches( rootRelPath( ing, f ), suffix ) )
            {
                continue;
            }
            if( std::find( kept.begin(), kept.end(), f ) == kept.end() )
            {
                out.push_back( f );
                continue;
            }
            named = true;
        }
        if( out.size() > before || named )
        {
            return;              // the longest matching suffix wins and ends resolution — capped or not
        }
    }
    if( !m.isPath && m.segments.size() == 2 && definesScopeName( ing, m.segments[0], m.segments[1] ) )
    {
        return;
    }
    for( std::uint32_t f = 0; f < fileCount; ++f )
    {
        if( isIndexBaseName( baseNameOf( ing.files[f] ) ) && dirSuffixMatches( rootRelPath( ing, f ), m.segments )
            && std::find( kept.begin(), kept.end(), f ) == kept.end() )
        {
            out.push_back( f );
        }
    }
}

// The DISTINCT files the task's mentions name — the kept ones plus the ones the cap refused, sorted. Its size equals
// kept.size() when nothing was cut, so `size > kept.size()` is exactly the file-cap verdict and the two can never disagree.
// The union is only computed on the runs where the list is full, so the common anchored query pays the same one size
// test it always did. The stem-token lift (f) reads the same set: a file rules (a)-(e) read, kept or refused, is theirs.
inline std::vector<std::uint32_t> mentionFilesNamed( const IngestResult& ing, const std::vector<RawMention>& raw,
                                                     const std::vector<std::uint32_t>& kept, std::span<const std::uint32_t> stemNamed = {} )
{
    std::vector<std::uint32_t> named( kept.begin(), kept.end() );
    if( kept.size() >= kMentionMaxFiles )
    {
        for( const RawMention& m : raw )
        {
            mentionUnkeptFiles( ing, m, kept, named );
        }
        named.insert( named.end(), stemNamed.begin(), stemNamed.end() );   // FOR-FILE-ANCHOR: the stem-named files (resolveStemFile)
    }
    rw::sortutil::sortUnique( named );
    return named;
}

// extract candidate mentions from the task text: '/'-joined path tokens, dot-joined identifier chains,
// and `backticked` identifiers. Plain prose words never qualify — precision over recall by design.
// `outQualified` counts EVERY token that would have become a mention, window or no window — the scan runs
// to the end of the task text regardless, and only the KEEPING stops at kMentionMaxRawTokens. Task text is
// one sentence, so the census is free; what it buys is an exact `mention_tokens_total=` instead of a bare
// "something was dropped".
inline std::vector<RawMention> extractMentions( std::string_view task, std::uint32_t* outQualified = nullptr )
{
    std::vector<RawMention> raw;
    std::size_t i = 0;
    while( i < task.size() )
    {
        if( !isTokenChar( task[i] ) ) { ++i; continue; }
        const std::size_t start = i;
        while( i < task.size() && isTokenChar( task[i] ) )
        {
            ++i;
        }
        std::string_view tok = task.substr( start, i - start );
        const bool backticked = start > 0 && task[start - 1] == '`' && i < task.size() && task[i] == '`';

        // trim joiner punctuation that is really sentence punctuation ("see foo.py." / "path/,")
        while( !tok.empty() && ( tok.back() == '.' || tok.back() == '/' || tok.back() == '-' ) )
        {
            tok.remove_suffix( 1 );
        }
        while( !tok.empty() && ( tok.front() == '.' || tok.front() == '/' || tok.front() == '-' ) )
        {
            tok.remove_prefix( 1 );
        }
        if( tok.size() < 3 || tok.size() > 200 )
        {
            continue;
        }

        const bool hasSlash = tok.find( '/' ) != std::string_view::npos;
        const bool hasDot   = tok.find( '.' ) != std::string_view::npos;
        if( !hasSlash && !hasDot && !backticked )
        {
            continue; // plain word — not a mention
        }

        // split on the joiner ('/' wins: a URL/path token's dots live inside its basename segment)
        RawMention m;
        m.pos    = start;
        m.isPath = hasSlash;
        const char joiner = hasSlash ? '/' : '.';
        std::size_t p = 0;
        bool malformed = false;
        std::size_t maxSegmentLen = 0;
        while( p <= tok.size() )
        {
            const std::size_t q = tok.find( joiner, p );
            const std::string_view seg = tok.substr( p, ( q == std::string_view::npos ? tok.size() : q ) - p );
            if( seg.empty() ) { malformed = !hasSlash; if( hasSlash ) { p = ( q == std::string_view::npos ) ? tok.size() + 1 : q + 1; continue; } break; }
            m.segments.emplace_back( seg );
            maxSegmentLen = std::max( maxSegmentLen, seg.size() );
            if( q == std::string_view::npos )
            {
                break;
            }
            p = q + 1;
        }
        if( malformed || m.segments.empty() )
        {
            continue;
        }

        // FOR-FILE-ANCHOR (#466 F1): an extension-bearing basename is read whole first (RawMention::whole)
        if( !hasSlash && m.segments.size() >= 2 && isCodeExtension( m.segments.back() ) )
        {
            m.whole.assign( tok );
        }

        // dotted chains need a real identifier somewhere ("e.g", "i.e", version numbers "3.10" stay prose)
        if( !hasSlash && !backticked )
        {
            if( m.segments.size() < 2 || maxSegmentLen < 3 )
            {
                if( m.whole.empty() )
                {
                    continue;
                }
                m.baseOnly = true;   // `ls.rs`: a basename candidate only — dropped as prose when no file has that basename
            }
            bool allDigits = true;
            for( const std::string& s : m.segments )
            {
                for( const char c : s )
                {
                    if( c < '0' || c > '9' )
                    {
                        allDigits = false;
                        break;
                    }
                }
            }
            if( allDigits )
            {
                continue;
            }
        }

        // path mentions keep only their meaningful tail (a URL prefix like github.com/org/repo/blob/main
        // would otherwise demand components the indexed repo-relative path does not have)
        if( m.isPath && m.segments.size() > 3 )
        {
            m.segments.erase( m.segments.begin(), m.segments.end() - 3 );
        }

        if( outQualified )
        {
            ++*outQualified;
        }
        if( raw.size() < kMentionMaxRawTokens )
        {
            raw.push_back( std::move( m ) );
        }
    }
    return raw;
}

// ── NAMED IDENTIFIERS (dogfood G2, 2026-09-26) ──────────────────────────────────────────────────────
//
// A task that names a symbol VERBATIM — `hybrid_search`, computeLensRanking, `run()`, `mod::fn`, `mod.fn` —
// names the place a reader looks first. extractMentions above reads only paths, dotted chains and backticked
// words, and resolves a dotted chain only as a file or as an exact Scope.name, so "How does hybrid_search rank
// search results" anchored nothing: the identifier was split into the subtokens `hybrid` and `search`, the three
// eval `run()` functions whose bodies CALL hybrid_search matched more of the prose, and the function itself was
// served at r=8 behind them (a public Python repo, 10,606 symbols).
//
// WHAT QUALIFIES (identifier evidence the writer supplied — plain prose never does):
//   * a bare word with identifier SHAPE (namesplit::hasIdentifierShape: snake_case, SCREAMING_CASE, camelCase);
//   * a word written with call syntax, `name(` — so `run()` qualifies and "run the tests" does not — UNLESS the task
//     carries pasted code (taskHasPastedCode), where every call in the paste would qualify: there, a plain word needs
//     identifier shape like any other bare word;
//   * a `::`-qualified spelling (`ns::fn`, `Type::method`, `crate::mod::fn`) — the last segment, qualified by the one before;
//   * a backticked word or a dotted chain that extractMentions kept but that resolved to NO file, NO Scope.name and
//     NO package directory — read here as its last segment, qualified by the one before (`search.hybrid_search`).
// Tokens joined to a '.' or '/' are extractMentions' territory and are never read twice.
//
// WHAT IT MATCHES: a symbol whose name EQUALS the identifier, byte for byte — every indexed language is
// case-sensitive except PHP's function, method and class names, which PHP resolves case-insensitively and so
// are compared case-folded here. Markdown sections and synthetic module scopes are not code symbols and never
// match. A qualifier NARROWS the match to definitions whose scope, file stem or directory is spelled that way;
// a qualifier that narrows to nothing (`df.to_csv`, a local variable) is not evidence, so the bare name is used
// instead — but only when the name carries identifier shape of its own (`std::vector` lifts no user `vector`).
//
// PRECISION OVER RECALL, the rule every lookup in this file follows: a name defined in more than
// kMentionMaxNameFiles files is AMBIGUOUS and lifts nothing (no reordering is better than a wrong head row —
// METHODOLOGY §9.1 #3). Within the files it names, only each file's best-scoring definition is lifted, so
// overloads and a header's decl beside its def never flood the head. A definition in the §P4 test/fixture tier (or
// test-scoped) is not a target unless the task names its file: a named helper in a fixture is the paste's echo, not
// the place to look. At most kMentionMaxIdentLifts identifier symbols per task join the direct-symbol slot (the
// Scope.name slot, below #1); the rest are disclosed with mention_syms_capped= / mention_syms_total=.
//
// Round 2 of lane for-exact-ident-065 (pre-registered): round 1 lifted these ABOVE the top score with no tier
// exclusion, no paste rule and no per-task cap, and on the 92-question LocBench held-out set it lost one gold file
// from the served head (75 -> 74) — names out of pasted code and fixtures displaced lexical rows in 4-6-row heads.
inline constexpr std::size_t kMentionMaxNameFiles  = 3;   // the same specificity bound as lexical.h kMaxAnchorDefs
inline constexpr std::size_t kMentionMaxIdentLifts = 2;   // identifier-resolved symbols admitted per task, task-text order

struct NamedIdent
{
    std::string name;        // the identifier as the task spells it
    std::string qualifier;   // the segment before it in a qualified spelling; "" when bare or a placeholder
    std::size_t pos = 0;     // byte offset of its FIRST spelling in the task — rule (c)'s text order
};

// A qualifier that names no place: Python's `self.`/`cls.`, Rust's `crate::`/`super::`/`self::`/`Self::`,
// JavaScript's `this.`. Treated as bare, so `self.hybrid_search` reads as `hybrid_search`.
inline constexpr std::array<std::string_view, 6> kPlaceholderQualifiers = { "self", "cls", "this", "Self", "crate", "super" };

// BLOW-UP BOUND. A task can be a pasted log or a whole source file with tens of thousands of distinct snake_case
// names; every other mention path is bounded for exactly that input (kMentionMaxRawTokens, lexical.h
// kMaxUniqueQueryTerms). Only the first kMentionMaxNamedIdents DISTINCT identifiers, in text order, are resolved;
// the rest are counted and disclosed as mention_idents_capped="1" mention_idents_total="N". Measured headroom: the
// most any of the 92 LocBench held-out questions names is 19.
inline constexpr std::size_t kMentionMaxNamedIdents = 64;

// One identifier spelling seen in the task, before deduplication: views into the task (or a RawMention's segments,
// which outlive the call that reads them).
struct NamedIdentTok
{
    std::string_view name;
    std::string_view qualifier;
    std::size_t      pos = 0;
};

// append one spelling; the 3-byte floor extractMentions applies, a digit-led token is a number, and a placeholder
// qualifier reads as bare. Duplicates are removed once, by finalizeNamedIdents — never by a scan per insert.
inline void addNamedIdentTok( std::vector<NamedIdentTok>& out, std::string_view name, std::string_view qualifier, std::size_t pos )
{
    if( name.size() < 3 || !isIdentStart( name.front() ) )
    {
        return;
    }
    const bool placeholder = std::ranges::find( kPlaceholderQualifiers, qualifier ) != kPlaceholderQualifiers.end();
    out.push_back( { name, placeholder ? std::string_view() : qualifier, pos } );
}

// Deduplicate by (name, qualifier) keeping each one's FIRST position, order by that position, and keep the first
// kMentionMaxNamedIdents. Sort-based: O(n log n) in the spellings, whatever the task. Returns the distinct count.
inline std::size_t finalizeNamedIdents( std::vector<NamedIdentTok>& toks, std::vector<NamedIdent>& out )
{
    // svLess on the two string_view keys, not operator<: libstdc++'s string_view::_S_compare wraps n1 - n2
    // and aborts the Linux G1 leg (#345 — the search side of this table family already switched in train 21;
    // these two sorts are the side it left). The pos tiebreakers stay numeric; the order is unchanged.
    std::sort( toks.begin(), toks.end(), []( const NamedIdentTok& a, const NamedIdentTok& b )
               { return a.name != b.name ? rw::sortutil::svLess( a.name, b.name ) : a.qualifier != b.qualifier ? rw::sortutil::svLess( a.qualifier, b.qualifier ) : a.pos < b.pos; } );
    toks.erase( std::unique( toks.begin(), toks.end(), []( const NamedIdentTok& a, const NamedIdentTok& b )
                             { return a.name == b.name && a.qualifier == b.qualifier; } ),
                toks.end() );
    std::sort( toks.begin(), toks.end(), []( const NamedIdentTok& a, const NamedIdentTok& b )
               { return a.pos != b.pos ? a.pos < b.pos : a.name != b.name ? rw::sortutil::svLess( a.name, b.name ) : rw::sortutil::svLess( a.qualifier, b.qualifier ); } );   // svLess: #345
    const std::size_t distinct = toks.size();
    const std::size_t keep     = std::min( distinct, kMentionMaxNamedIdents );
    out.reserve( keep );
    for( std::size_t k = 0; k < keep; ++k )
    {
        out.push_back( { std::string( toks[k].name ), std::string( toks[k].qualifier ), toks[k].pos } );
    }
    ENSURES( out.size() <= kMentionMaxNamedIdents && out.size() <= distinct );
    return distinct;
}

// Does the task carry pasted code? A ``` fence, a line indented by 4+ spaces or a tab before its first non-blank
// character, or stack-trace lines (queryshape::classify's trace half — the shipped frame extractor, not a copy).
// TASK-WIDE by registration: any one of the three anywhere in the task turns call-syntax evidence off for the
// whole task, not only inside the pasted part.
inline bool taskHasPastedCode( std::string_view task )
{
    if( task.find( "```" ) != std::string_view::npos )
    {
        return true;
    }
    for( std::size_t nl = task.find( '\n' ); nl != std::string_view::npos; nl = task.find( '\n', nl + 1 ) )
    {
        std::size_t k = nl + 1, spaces = 0;
        const bool tab = k < task.size() && task[k] == '\t';
        while( k < task.size() && ( task[k] == ' ' || task[k] == '\t' ) )
        {
            spaces += task[k] == ' ' ? 1u : 0u;
            ++k;
        }
        if( ( tab || spaces >= 4 ) && k < task.size() && task[k] != '\n' && task[k] != '\r' )
        {
            return true;
        }
    }
    return queryshape::classify( task ).trace;
}

// Is the token starting at `start` and ending at `end` joined to a path, a dotted chain or a member access? Then
// extractMentions reads it (or nothing should): a '/' or '\\' on either side (POSIX and Windows paths), a '.'
// after it that continues an identifier, or a '.' before it that follows an identifier or a closing bracket
// (`mod.fn`, `gather(x).mean()`, `rows[0].name`).
inline bool isJoinedToken( std::string_view task, std::size_t start, std::size_t end ) noexcept
{
    const char before = start > 0 ? task[start - 1] : ' ';
    const char after  = end < task.size() ? task[end] : ' ';
    if( before == '/' || before == '\\' || after == '/' || after == '\\' )
    {
        return true;
    }
    if( after == '.' && end + 1 < task.size() && isIdentChar( task[end + 1] ) )
    {
        return true;
    }
    if( before != '.' || start < 2 )
    {
        return false;
    }
    const char beforeDot = task[start - 2];
    return isIdentChar( beforeDot ) || beforeDot == ')' || beforeDot == ']';
}

// Scan the task for the bare, call-syntax and `::`-qualified identifiers described above, appending spellings to
// `out`. Pure string work over the task text; no index access. `callSyntaxIsEvidence` is false when the task
// carries pasted code (taskHasPastedCode): then `name(` on a plain word does not qualify.
inline void extractNamedIdentifiers( std::string_view task, std::vector<NamedIdentTok>& out, bool callSyntaxIsEvidence )
{
    std::size_t i = 0;
    while( i < task.size() )
    {
        if( !isIdentChar( task[i] ) )
        {
            ++i;
            continue;
        }
        const std::size_t start = i;
        std::string_view  prev, last;
        std::size_t       segCount = 0;
        for( ;; )
        {
            const std::size_t segStart = i;
            while( i < task.size() && isIdentChar( task[i] ) )
            {
                ++i;
            }
            prev = last;
            last = task.substr( segStart, i - segStart );
            ++segCount;
            if( i + 2 < task.size() && task[i] == ':' && task[i + 1] == ':' && isIdentChar( task[i + 2] ) )
            {
                i += 2;
                continue;
            }
            break;
        }
        ASSUME( i > start && segCount >= 1 && !last.empty() );
        if( isJoinedToken( task, start, i ) )
        {
            while( i < task.size() && ( isTokenChar( task[i] ) || task[i] == ':' || task[i] == '\\' ) )
            {
                ++i;   // the rest of the path / dotted chain: extractMentions reads it, its tail is no bare name
            }
            continue;
        }
        const char before = start > 0 ? task[start - 1] : ' ';
        const char after  = i < task.size() ? task[i] : ' ';
        if( segCount == 1 && before == '`' && after == '`' )
        {
            continue;   // a backticked word is a RawMention; applyMentionBoost falls back to it only if nothing else resolved
        }
        if( segCount == 1 && !( callSyntaxIsEvidence && after == '(' ) && !hasIdentifierShape( last ) )
        {
            continue;   // plain prose ("run", "get", "search"), or a plain call inside pasted code — no identifier evidence
        }
        addNamedIdentTok( out, last, segCount > 1 ? prev : std::string_view(), start );
    }
}

// The symbol kinds whose names PHP resolves case-insensitively (functions, methods, classes, interfaces; its constants
// and variables are case-sensitive). Every other indexed language is case-sensitive throughout.
inline constexpr std::array<SymKind, 4> kPhpCaseFoldedKinds = { SymKind::Function, SymKind::Method, SymKind::Class, SymKind::Interface };

inline std::string asciiLower( std::string_view v )
{
    std::string out( v );
    for( char& c : out )
    {
        c = char( std::tolower( static_cast<unsigned char>( c ) ) );
    }
    return out;
}

// Does `isName` accept the file's stem (base name without extension) or its parent directory's name? The one path rule the
// qualifier ("nftables.syncProxyRules") and the path-word namesake (pathWordPlaces) share; each brings its own comparison.
template <class IsName>
inline bool fileStemOrDirIs( const IngestResult& ing, std::uint32_t fileId, IsName isName )
{
    const std::string_view path = rootRelPath( ing, fileId );
    const std::string_view base = baseNameOf( path );
    if( isName( stripExt( base ) ) )
    {
        return true;
    }
    const std::string_view dir = path.substr( 0, path.size() - base.size() );
    return dir.size() > 1 && isName( baseNameOf( dir.substr( 0, dir.size() - 1 ) ) );
}

// Is `q` the symbol's scope, its file's stem, or its file's directory name?
inline bool qualifierPlaces( const IngestResult& ing, const Symbol& s, std::string_view q ) noexcept
{
    return s.scope == q || fileStemOrDirIs( ing, s.fileId, [ q ]( std::string_view name ) { return name == q; } );
}

// keep, per file, the one definition with the best (lensRank desc, id asc) — a total order, so ties are integer-exact.
inline void keepBestPerFile( std::vector<std::pair<std::uint32_t, NodeId>>& v, const Symbol& s, const std::vector<float>& rank )
{
    const auto at = std::ranges::find( v, s.fileId, &std::pair<std::uint32_t, NodeId>::first );
    if( at == v.end() )
    {
        v.emplace_back( s.fileId, s.id );
        return;
    }
    const NodeId b = at->second;
    if( rank[s.id] > rank[b] || ( rank[s.id] == rank[b] && s.id < b ) )
    {
        at->second = s.id;
    }
}

// Is this definition in the §P4 test/fixture tier (or test-scoped) and in a file the task does not name?
inline bool isUnnamedTestOrFixtureTarget( const IngestResult& ing, NodeId id, const std::vector<std::uint32_t>& namedFiles ) noexcept
{
    ASSUME( id < ing.symbols.size() );
    const std::uint32_t fileId = ing.symbols[id].fileId;
    if( std::find( namedFiles.begin(), namedFiles.end(), fileId ) != namedFiles.end() )
    {
        return false;
    }
    return isRankTierDownPath( rootRelPath( ing, fileId ) ) || isTestSymbol( ing, id );
}

// Which (identifier index, symbol id) pairs match by name? ONE scan over the symbols, whatever the identifier count:
// each symbol's name is looked up in the identifiers sorted by name (and, for a case-folding PHP symbol, in their
// lower-cased spellings). Pairs come out in symbol-id order within each identifier.
inline std::vector<std::pair<std::uint32_t, NodeId>> matchNamedIdents( const IngestResult& ing, const std::vector<NamedIdent>& named )
{
    std::vector<std::pair<std::string_view, std::uint32_t>> exact, lowered;
    std::vector<std::string>                                lowerStore;
    exact.reserve( named.size() );
    lowerStore.reserve( named.size() );
    for( std::uint32_t k = 0; k < named.size(); ++k )
    {
        exact.emplace_back( named[k].name, k );
        lowerStore.push_back( asciiLower( named[k].name ) );
    }
    for( std::uint32_t k = 0; k < named.size(); ++k )
    {
        lowered.emplace_back( lowerStore[k], k );
    }
    // pair<string_view, index> order spelled with svLess: the default operator< compares the views through
    // char_traits, which the Linux sanitizer leg reports as an unsigned overflow on two lengths (sortutil.h).
    const auto pairLess = []( const std::pair<std::string_view, std::uint32_t>& a, const std::pair<std::string_view, std::uint32_t>& b )
    { return rw::sortutil::svLess( a.first, b.first ) || ( a.first == b.first && a.second < b.second ); };
    std::sort( exact.begin(), exact.end(), pairLess );
    std::sort( lowered.begin(), lowered.end(), pairLess );

    std::vector<std::pair<std::uint32_t, NodeId>> matches;
    const auto nameLess = []( const std::pair<std::string_view, std::uint32_t>& e, std::string_view v ) { return rw::sortutil::svLess( e.first, v ); };
    for( const Symbol& s : ing.symbols )
    {
        if( s.kind == SymKind::Section || s.kind == SymKind::ModuleScope )
        {
            continue;
        }
        for( auto it = rw::sortutil::lowerBound( exact.begin(), exact.end(), std::string_view( s.name ), nameLess ); it != exact.end() && it->first == s.name; ++it )
        {
            matches.emplace_back( it->second, s.id );
        }
        if( s.lang != Lang::Php || std::ranges::find( kPhpCaseFoldedKinds, s.kind ) == kPhpCaseFoldedKinds.end() )
        {
            continue;   // only PHP's case-folded kinds are looked up by their lower-cased spelling
        }
        const std::string lower = asciiLower( s.name );
        for( auto it = rw::sortutil::lowerBound( lowered.begin(), lowered.end(), std::string_view( lower ), nameLess ); it != lowered.end() && it->first == lower; ++it )
        {
            if( named[ it->second ].name != s.name )   // an exact spelling was already paired above
            {
                matches.emplace_back( it->second, s.id );
            }
        }
    }
    std::stable_sort( matches.begin(), matches.end(), []( const auto& x, const auto& y ) { return x.first < y.first; } );
    return matches;
}

// PATH-WORD-NAMESAKE. An identifier with several definitions is placed by ANOTHER word of the task that is the file stem or the
// parent directory name of exactly one of them: "kube-proxy nftables syncProxyRules" means pkg/proxy/nftables/proxier.go's
// syncProxyRules among iptables/, ipvs/, nftables/ and winkernel/ — the separate-word twin of the `nftables.syncProxyRules` qualifier
// (qualifierPlaces). Only the namesake choice: a word placing two or more of them says nothing, two words placing two different ones
// choose none, and more than kNamesakeMaxFiles files is a flood no word disambiguates.
inline constexpr std::size_t kNamesakeMaxFiles     = 12;   // the same flood bound as subjectanchor.h kSubjectMaxDefs
inline constexpr std::size_t kNamesakeMinWordBytes = 3;    // "go", "rs", "ui": a shorter word names a directory by accident
inline constexpr std::uint32_t kNoNamesakeFile     = 0xFFFFFFFFu;

// Is `lw` (lower case) the file's stem or its parent directory's name, case-insensitively?
inline bool pathWordPlaces( const IngestResult& ing, std::uint32_t fileId, std::string_view lw )
{
    const auto isWord = [ lw ]( std::string_view name ) { return asciiLower( name ) == lw; };
    return fileStemOrDirIs( ing, fileId, isWord );
}

// Definition over declaration (model.h isDefinitionNotDeclaration, the house test), for callables: drop each C-family prototype or
// abstract method of `perFile` when a real definition of the same name sits in another of its files — it does not spend a lift of
// its own, and it is not a namesake a path word can choose.
inline void dropDeclarationsBesideDefinition( const IngestResult& ing, std::vector<std::pair<std::uint32_t, NodeId>>& perFile )
{
    const auto callableWithVerdict = [ & ]( const std::pair<std::uint32_t, NodeId>& fb, bool wantDefinition )
    {
        const Symbol& c = ing.symbols[fb.second];
        return ( c.kind == SymKind::Function || c.kind == SymKind::Method ) && isDefinitionNotDeclaration( c ) == wantDefinition;
    };
    if( std::ranges::any_of( perFile, [ & ]( const auto& fb ) { return callableWithVerdict( fb, true ); } ) )
    {
        std::erase_if( perFile, [ & ]( const auto& fb ) { return callableWithVerdict( fb, false ); } );
    }
}

// The one file of `perFile` (an identifier's definitions, best per file) that a task word other than the identifier names by path,
// or kNoNamesakeFile.
inline std::uint32_t namesakeFileByPathWord( const IngestResult& ing, std::string_view task, std::string_view name,
                                             const std::vector<std::pair<std::uint32_t, NodeId>>& perFile )
{
    if( perFile.size() < 2 || perFile.size() > kNamesakeMaxFiles )
    {
        return kNoNamesakeFile;
    }
    // the choice is among the definitions: a word placing only a bodyless prototype (`api` naming api/x.h) beside a real definition
    // elsewhere places nothing, and the bare reading's declaration filter lifts the definition (the flood bound above counts all)
    std::vector<std::pair<std::uint32_t, NodeId>> choosable = perFile;
    dropDeclarationsBesideDefinition( ing, choosable );
    const std::string lname  = asciiLower( name );
    std::uint32_t     chosen = kNoNamesakeFile;
    const auto        wordChar = []( char c ) { return isIdentChar( c ) || c == '-'; };
    for( std::size_t i = 0; i < task.size(); )
    {
        if( !wordChar( task[i] ) )
        {
            ++i;
            continue;
        }
        const std::size_t start = i;
        while( i < task.size() && wordChar( task[i] ) )
        {
            ++i;
        }
        const std::string lw = asciiLower( task.substr( start, i - start ) );
        // a qualifier segment (`Utils.` in `Utils.formatDate`, `Wrong::` in `Wrong::Fmt3::x`) is not a separate word: the qualifier
        // proof (qualifierPlaces, case-exact, every segment) already judged it, and a directory or stem it only resembles is no proof.
        // A dot joins a qualifier only when an identifier follows it: `nftables.` ending a sentence (or `nftables.)`) is a word.
        const bool dotJoins         = i + 1 < task.size() && task[i] == '.' && isIdentChar( task[i + 1] );
        const bool qualifierSegment = dotJoins || task.substr( i ).starts_with( "::" );
        if( lw.size() < kNamesakeMinWordBytes || lw == lname || qualifierSegment )
        {
            continue;
        }
        std::size_t   placed = 0;
        std::uint32_t hit    = kNoNamesakeFile;
        for( const auto& fb : choosable )
        {
            if( pathWordPlaces( ing, fb.first, lw ) )
            {
                ++placed;
                hit = fb.first;
            }
        }
        if( placed != 1 )
        {
            continue;   // places none, or several: no evidence either way
        }
        if( chosen != kNoNamesakeFile && chosen != hit )
        {
            return kNoNamesakeFile;   // two words, two different namesakes: no guess
        }
        chosen = hit;
    }
    return chosen;
}

// The files (best definition each) that one named identifier lifts at, from its `matches` rows: the qualifier's files when it
// places any, else the bare reading, narrowed to ONE file when another task word names it by path (namesakeFileByPathWord).
// Empty when nothing matched. Longer than kMentionMaxNameFiles means ambiguous — the caller lifts nothing.
// RD-c: `rows` (one identifier's definitions) without each bodyless one whose file also holds a definition WITH A BODY. A bodyless
// namesake there (Rust's `mod x;` beside `fn x`, a forward declaration above its definition) is not a candidate, whatever its score:
// the one-line item can out-score the function it only announces.
inline std::vector<std::pair<std::uint32_t, NodeId>> bodiedOverBodyless( const IngestResult& ing, std::span<const std::pair<std::uint32_t, NodeId>> rows )
{
    const auto bodied = [ & ]( const auto& row ) { return isDefinitionNotDeclaration( ing.symbols[ row.second ] ); };
    std::vector<std::uint32_t> bodiedFiles;
    for( const auto& row : rows | std::views::filter( bodied ) )
    {
        bodiedFiles.push_back( ing.symbols[ row.second ].fileId );
    }
    std::vector<std::pair<std::uint32_t, NodeId>> kept;
    std::ranges::copy_if( rows, std::back_inserter( kept ),
                          [ & ]( const auto& row ) { return bodied( row ) || !std::ranges::contains( bodiedFiles, ing.symbols[ row.second ].fileId ); } );
    return kept;
}

inline std::vector<std::pair<std::uint32_t, NodeId>> filesForNamedIdent( const IngestResult& ing, const std::vector<float>& lensRank,
                                                                         const NamedIdent& n, std::string_view task,
                                                                         std::span<const std::pair<std::uint32_t, NodeId>> rows )
{
    const bool bareFallback = n.qualifier.empty() || hasIdentifierShape( n.name );
    std::vector<std::pair<std::uint32_t, NodeId>> narrowed, bare, every;   // every: the bare reading uncut, for the namesake choice
    for( const auto& row : bodiedOverBodyless( ing, rows ) )   // RD-c
    {
        const Symbol& s = ing.symbols[ row.second ];
        ASSUME( s.id < lensRank.size() );
        if( !n.qualifier.empty() && qualifierPlaces( ing, s, n.qualifier ) )
        {
            keepBestPerFile( narrowed, s, lensRank );
        }
        if( bareFallback && narrowed.empty() && bare.size() <= kMentionMaxNameFiles )
        {
            keepBestPerFile( bare, s, lensRank );   // stops growing once ambiguous — the verdict is already decided
        }
        if( bareFallback && narrowed.empty() && every.size() <= kNamesakeMaxFiles )
        {
            keepBestPerFile( every, s, lensRank );   // stops one past the flood bound: the choice is already refused
        }
    }
    if( !narrowed.empty() )
    {
        return narrowed;
    }
    if( !bareFallback )
    {
        return {};
    }
    if( const std::uint32_t f = namesakeFileByPathWord( ing, task, n.name, every ); f != kNoNamesakeFile )
    {
        return { *std::ranges::find( every, f, &std::pair<std::uint32_t, NodeId>::first ) };
    }
    return bare;
}

// The one symbol a BARE identifier (no qualifier, or a placeholder one) spells exactly when the index holds no other symbol of that
// name; kNoNode for a qualified spelling, a namesake or a case-folded match. The task names it: nothing was chosen among namesakes.
inline NodeId soleExactSymbol( const IngestResult& ing, const NamedIdent& ident, std::span<const std::pair<std::uint32_t, NodeId>> matches )
{
    if( matches.size() != 1 || !ident.qualifier.empty() )
    {
        return kNoNode;
    }
    const NodeId id = matches.front().second;
    return ing.symbols[id].name == ident.name ? id : kNoNode;
}

// The symbols the task's bare identifiers spell exactly, each the index's only symbol of that name (soleExactSymbol), id ascending:
// no resolution at all, so MentionBoostInfo::namedSymbols takes the ones the lift seats beside rule (b)'s.
inline std::vector<NodeId> soleExactIdents( const IngestResult& ing, const std::vector<NamedIdent>& named )
{
    const std::vector<std::pair<std::uint32_t, NodeId>> matches = matchNamedIdents( ing, named );
    std::vector<NodeId>                                 out;
    for( std::size_t m = 0; m < matches.size(); )
    {
        ASSUME( matches[m].first < named.size() );   // matchNamedIdents pairs an index into `named`
        std::size_t end = m;
        while( end < matches.size() && matches[end].first == matches[m].first )
        {
            ++end;
        }
        if( const NodeId id = soleExactSymbol( ing, named[ matches[m].first ], std::span( matches ).subspan( m, end - m ) ); id != kNoNode )
        {
            out.push_back( id );
        }
        m = end;
    }
    rw::sortutil::sortUnique( out );
    return out;
}

// Resolve each identifier, in `named` order, to at most kMentionMaxNameFiles symbols — each named file's best
// definition by (lensRank desc, id asc) — skipping an ambiguous or unmatched name, then dropping a declaration
// beside a real definition and test/fixture-tier targets in files the task does not name (`namedFiles`:
// B8's resolved file mentions). The ambiguity bound counts EVERY definition first, fixtures and prototypes included.
// Appends to `out`, deduplicated.
inline void resolveNamedIdents( const IngestResult& ing, const std::vector<float>& lensRank, const std::vector<NamedIdent>& named,
                                const std::vector<std::uint32_t>& namedFiles, std::string_view task, std::vector<NodeId>& out )
{
    EXPECTS( lensRank.size() == ing.symbols.size() );
    ASSUME_NO_ALIAS( lensRank, out );
    const std::vector<std::pair<std::uint32_t, NodeId>> matches = matchNamedIdents( ing, named );
    for( std::size_t m = 0; m < matches.size(); )
    {
        const std::uint32_t k = matches[m].first;
        ASSUME( k < named.size() );
        std::size_t end = m;
        while( end < matches.size() && matches[end].first == k )
        {
            ++end;
        }
        std::vector<std::pair<std::uint32_t, NodeId>> perFile =   // (fileId, best symbol in it) for one identifier
            filesForNamedIdent( ing, lensRank, named[k], task, std::span( matches ).subspan( m, end - m ) );
        m = end;
        if( perFile.empty() || perFile.size() > kMentionMaxNameFiles )
        {
            continue;   // unmatched, or ambiguous: precision over recall — no lift, no reordering
        }
        dropDeclarationsBesideDefinition( ing, perFile );
        std::sort( perFile.begin(), perFile.end() );   // file order, a total order on (fileId, id)
        for( const auto& fileBest : perFile )
        {
            if( !isUnnamedTestOrFixtureTarget( ing, fileBest.second, namedFiles ) && std::find( out.begin(), out.end(), fileBest.second ) == out.end() )
            {
                out.push_back( fileBest.second );
            }
        }
    }
}

// (f) STEM-TOKEN ANCHOR (sprint073/stem-anchor). A task word that IS a code file's basename stem once both are folded —
// ASCII case dropped, '_' and '-' removed, so `CloudFlareStream`, `cloud_flare_stream` and `cloud-flare-stream` all read
// `cloudflarestream.py` — is evidence for that file that rule (e) above never sees: (e) wants an interior '-'/'_', the
// exact case, exactly one file, and no symbol of that name. Measured on the LocBench tuning-train half (n=317): 26
// instances name the edited file's stem as a whole word and still miss it at file@10, some with the file in no row at all,
// because a title word like `[GoPlay]` splits into subtokens the corpus finds common.
// A BOUNDED lift, never the pin (a)-(e) give: a rare-stem word is the edited file in roughly a third of the tasks that
// carry one, so the file is placed at a FILE-rank slot that its evidence weight picks — never above the #1 file — and the
// weight is the product of four corpus-or-text facts, no word list:
//   share  — how many code files carry the folded stem (1 strongest, kStemTokMaxShare the most; more names none)
//   early  — where the word first stands in the task (a decay over byte offset; no notion of a "title")
//   length — a longer stem is a likelier name than a likelier word (kStemTokMinBytes the floor)
//   rarity — in how many OTHER files a symbol name contains the folded word: `config`, `main`, `version` live in
//            names all over a tree and weigh next to nothing; `goplay` lives in the one file
// Rows: the file's own best-scored symbols (score desc, id asc — its first definitions when nothing scored), the first at
// the chosen slot and each next one kStemTokRowGap file slots lower, so one named file does not spend the head of the list.
// Language-neutral: paths, extensions (isCodeExtension) and symbol names only. Inert (byte-identical) when no task word
// folds to a rare code-file stem. RIPWIRE_STEMTOK="gain,rows,early,rarity,gram,top" (integers; gain 0 = off) overrides the knobs (StemTokKnobs).
inline constexpr std::size_t kStemTokMinBytes   = 4;     // folded stem/word length floor
inline constexpr std::size_t kStemTokMaxBytes   = 64;
inline constexpr std::size_t kStemTokMaxShare   = 2;     // code files sharing one folded stem
inline constexpr std::size_t kStemTokMaxWords   = 1024;  // distinct folded task words read (text order)
inline constexpr std::size_t kStemTokMaxKeys    = 8;     // stem-matching words weighed (text order)
inline constexpr std::size_t kStemTokMaxFiles   = 3;     // files lifted per task, heaviest first
inline constexpr std::size_t kStemTokFileWindow = 10;    // the file-rank slots the lift can choose among
inline constexpr std::size_t kStemTokRowGap     = 3;     // file slots between one file's successive rows
inline constexpr float       kStemTokMinWeight  = 0.08f; // below this the word is not evidence

struct StemTokKnobs
{
    std::uint32_t gainPct     = 100;   // weight multiplier, percent (0 = the lift is off)
    std::uint32_t rows        = 2;     // rows lifted per file
    std::uint32_t earlyBytes  = 200;   // early = 1 / (1 + pos/earlyBytes)
    std::uint32_t rarityFiles = 6;     // rarity = 1 / (1 + otherFiles/rarityFiles)
    std::uint32_t maxGram     = 3;     // adjacent task words read as one name: 1..3
    std::uint32_t topSlot     = 1;     // the best file-rank slot (0-based) the heaviest evidence can take; never 0
};

inline StemTokKnobs stemTokKnobs()
{
    StemTokKnobs k;
    const char*  env = std::getenv( "RIPWIRE_STEMTOK" );
    if( !env )
    {
        return k;
    }
    std::uint32_t* const fields[6] = { &k.gainPct, &k.rows, &k.earlyBytes, &k.rarityFiles, &k.maxGram, &k.topSlot };
    std::size_t          at        = 0;
    std::uint32_t        v         = 0;
    bool                 any       = false;
    for( const char* p = env; ; ++p )
    {
        if( *p >= '0' && *p <= '9' && v < 100000u )
        {
            v   = v * 10u + std::uint32_t( *p - '0' );
            any = true;
            continue;
        }
        if( ( *p != ',' && *p != '\0' ) || at >= 6 )
        {
            return StemTokKnobs{};   // malformed: the defaults, never a guess
        }
        if( any )
        {
            *fields[at] = v;
        }
        ++at;
        v   = 0;
        any = false;
        if( *p == '\0' )
        {
            break;
        }
    }
    k.rows        = std::min<std::uint32_t>( std::max<std::uint32_t>( k.rows, 1u ), std::uint32_t( kMentionMaxSymbolsPerFile ) );
    k.earlyBytes  = std::max<std::uint32_t>( k.earlyBytes, 1u );
    k.rarityFiles = std::max<std::uint32_t>( k.rarityFiles, 1u );
    k.maxGram     = std::clamp<std::uint32_t>( k.maxGram, 1u, 3u );
    k.topSlot     = std::clamp<std::uint32_t>( k.topSlot, 1u, std::uint32_t( kStemTokFileWindow ) - 1u );
    return k;
}

// `v` without its '_' / '-' / ' ' separators, then A-Z folded (strkern.h lowerFoldAscii, the one ASCII folder)
inline std::string foldStemKey( std::string_view v )
{
    std::string out;
    out.reserve( v.size() );
    std::ranges::copy_if( v, std::back_inserter( out ), []( char c ) noexcept { return c != '_' && c != '-' && c != ' '; } );
    rw::strkern::lowerFoldAscii( out.data(), out.size() );
    return out;
}

struct StemTokKey
{
    std::string                key;          // the folded word
    std::size_t                pos    = 0;   // byte offset of its first spelling in the task
    std::uint32_t              shared = 0;   // code files whose folded stem is `key`
    std::vector<std::uint32_t> files;        // the first kStemTokMaxShare of them, fileId order
    std::uint32_t              others = 0;   // OTHER files with a symbol whose folded name contains `key`
};

// the task's words, folded: every run of identifier characters and '-', each '-'-separated piece of a hyphenated run, and
// every 2 and 3 ADJACENT runs (only spaces between) read as one name — "Benchmark Serving" folds to `benchmarkserving`,
// the stem of benchmark_serving.*; kStemTokMaxGram = 1 reads single runs only
inline std::vector<StemTokKey> extractStemTokKeys( std::string_view task, std::size_t maxGram )
{
    std::vector<StemTokKey> out;
    const auto add = [ & ]( std::string_view piece, std::size_t pos )
    {
        std::string key = foldStemKey( piece );
        if( key.size() < kStemTokMinBytes || key.size() > kStemTokMaxBytes || out.size() >= kStemTokMaxWords
            || std::all_of( key.begin(), key.end(), []( char c ) { return c >= '0' && c <= '9'; } )
            || std::any_of( out.begin(), out.end(), [ & ]( const StemTokKey& k ) { return k.key == key; } ) )
        {
            return;
        }
        StemTokKey k;
        k.key = std::move( key );
        k.pos = pos;
        out.push_back( std::move( k ) );
    };
    std::size_t starts[3] = { 0, 0, 0 };   // the starts of the current chain of adjacent runs, oldest first
    std::size_t chain     = 0;             // how many of them are live
    std::size_t lastEnd   = 0;
    std::size_t i         = 0;
    while( i < task.size() )
    {
        if( !isIdentChar( task[i] ) )
        {
            ++i;
            continue;
        }
        const std::size_t start = i;
        while( i < task.size() && ( isIdentChar( task[i] ) || task[i] == '-' ) )
        {
            ++i;
        }
        const std::string_view run = task.substr( start, i - start );
        add( run, start );
        if( run.find( '-' ) != std::string_view::npos )
        {
            std::size_t p = 0;
            while( p < run.size() )
            {
                const std::size_t q   = run.find( '-', p );
                const std::size_t end = q == std::string_view::npos ? run.size() : q;
                add( run.substr( p, end - p ), start + p );
                p = end + 1;
            }
        }
        const bool adjacent = chain > 0 && start > lastEnd && task.substr( lastEnd, start - lastEnd ).find_first_not_of( ' ' ) == std::string_view::npos;
        if( !adjacent )
        {
            chain = 0;
        }
        if( chain == 3 )
        {
            starts[0] = starts[1];
            starts[1] = starts[2];
            chain     = 2;
        }
        starts[chain++] = start;
        lastEnd         = i;
        for( std::size_t n = 2; n <= chain && n <= maxGram; ++n )
        {
            const std::size_t from = starts[chain - n];
            add( task.substr( from, i - from ), from );
        }
    }
    return out;
}

// Keep the words that fold to a rare code-file stem (1..kStemTokMaxShare files), text order, at most kStemTokMaxKeys,
// and count for each the OTHER files whose symbol names contain it (the corpus's own measure of a common word).
inline std::vector<StemTokKey> resolveStemTokKeys( const IngestResult& ing, std::string_view task, std::size_t maxGram )
{
    std::vector<StemTokKey> words = extractStemTokKeys( task, maxGram );
    if( words.empty() )
    {
        return words;
    }
    std::vector<std::pair<std::string_view, std::uint32_t>> byKey;   // sorted (key, index into words)
    byKey.reserve( words.size() );
    for( std::uint32_t w = 0; w < words.size(); ++w )
    {
        byKey.emplace_back( words[w].key, w );
    }
    std::sort( byKey.begin(), byKey.end(), []( const auto& a, const auto& b ) { return rw::sortutil::svLess( a.first, b.first ); } );   // keys are distinct
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string_view base = baseNameOf( ing.files[f] );
        const std::string_view stem = stripExt( base );
        if( stem.size() == base.size() || stem.size() < kStemTokMinBytes || !isCodeExtension( base.substr( stem.size() + 1 ) ) )
        {
            continue;
        }
        const std::string key = foldStemKey( stem );
        const auto        it  = rw::sortutil::lowerBound( byKey.begin(), byKey.end(), std::string_view( key ),
                                                          []( const auto& a, std::string_view b ) { return rw::sortutil::svLess( a.first, b ); } );
        if( it == byKey.end() || it->first != key )
        {
            continue;
        }
        StemTokKey& k = words[ it->second ];
        ++k.shared;
        if( k.files.size() < kStemTokMaxShare )
        {
            k.files.push_back( f );
        }
    }
    std::vector<StemTokKey> kept;
    for( StemTokKey& k : words )
    {
        if( k.shared >= 1 && k.shared <= kStemTokMaxShare && kept.size() < kStemTokMaxKeys )
        {
            kept.push_back( std::move( k ) );
        }
    }
    if( kept.empty() )
    {
        return kept;
    }
    std::vector<std::uint8_t> seen( kept.size() * ing.files.size(), 0 );
    std::string               folded;
    for( const Symbol& s : ing.symbols )
    {
        if( notLexRanked( s ) || s.name.size() < kStemTokMinBytes )
        {
            continue;
        }
        folded = foldStemKey( s.name );
        for( std::size_t k = 0; k < kept.size(); ++k )
        {
            std::uint8_t& mark = seen[ k * ing.files.size() + s.fileId ];
            if( mark == 0 && folded.find( kept[k].key ) != std::string::npos )
            {
                mark = 1;
                if( std::find( kept[k].files.begin(), kept[k].files.end(), s.fileId ) == kept[k].files.end() )
                {
                    ++kept[k].others;
                }
            }
        }
    }
    return kept;
}

struct StemTokLift
{
    std::uint32_t files   = 0;
    std::uint32_t symbols = 0;
    std::uint32_t topRank = 0;   // the knob's best 1-based file rank (topSlot + 1) — what the note says the lift places at
};

// the lift itself — see (f) above. max() placement: no score is ever lowered, and no slot is above the #1 file's.
// `pinnedFile[f] != 0`: rules (a)-(e) already read file f — lifted a symbol of it, or named it and were refused by the file cap. A word
// whose stem names such a file is SPENT: the named reading stands, so the word lifts neither that file (never moved again, never
// counted twice) nor the other file sharing its stem (`zz/core/widget_io.py` named by path does not also lift `tools/widget_io.py`).
// mentioncapcheck B7/B9/B10 read the anchor's file count against mention_files_total=.
inline StemTokLift applyStemTokenLift( const IngestResult& ing, std::string_view task, std::vector<float>& lensRank, const std::vector<std::uint8_t>& pinnedFile )
{
    StemTokLift        done;
    const StemTokKnobs knobs = stemTokKnobs();
    done.topRank             = knobs.topSlot + 1u;
    if( knobs.gainPct == 0 || task.empty() || ing.files.empty() )
    {
        return done;
    }
    const std::vector<StemTokKey> keys = resolveStemTokKeys( ing, task, knobs.maxGram );
    if( keys.empty() )
    {
        return done;
    }
    // weight per file (a file two words name keeps its heavier reading)
    struct Hit { std::uint32_t file; float weight; std::size_t pos; };
    std::vector<Hit> hits;
    for( const StemTokKey& k : keys )
    {
        const float share  = k.shared == 1 ? 1.0f : 0.7f;
        const float early  = 1.0f / ( 1.0f + float( k.pos ) / float( knobs.earlyBytes ) );
        const float length = std::min( 1.0f, 0.3f + 0.1f * float( k.key.size() ) );
        const float rarity = 1.0f / ( 1.0f + float( k.others ) / float( knobs.rarityFiles ) );
        const float weight = std::min( 1.0f, share * early * length * rarity * float( knobs.gainPct ) / 100.0f );
        if( weight < kStemTokMinWeight )
        {
            continue;
        }
        if( std::any_of( k.files.begin(), k.files.end(), [ & ]( std::uint32_t f ) { return f < pinnedFile.size() && pinnedFile[f] != 0; } ) )
        {
            continue;   // spent: rules (a)-(e) already read a file this word names
        }
        for( const std::uint32_t f : k.files )
        {
            const auto it = std::find_if( hits.begin(), hits.end(), [ & ]( const Hit& h ) { return h.file == f; } );
            if( it == hits.end() )
            {
                hits.push_back( { f, weight, k.pos } );
            }
            else if( weight > it->weight )
            {
                it->weight = weight;
            }
        }
    }
    if( hits.empty() )
    {
        return done;
    }
    std::sort( hits.begin(), hits.end(), []( const Hit& a, const Hit& b )
               { return a.weight != b.weight ? a.weight > b.weight : ( a.pos != b.pos ? a.pos < b.pos : a.file < b.file ); } );
    if( hits.size() > kStemTokMaxFiles )
    {
        hits.resize( kStemTokMaxFiles );
    }

    // the file-rank ladder as it stands: the best score of each of the top kStemTokFileWindow files, descending
    std::vector<float> fileBest( ing.files.size(), 0.0f );
    for( const Symbol& s : ing.symbols )
    {
        fileBest[s.fileId] = std::max( fileBest[s.fileId], lensRank[s.id] );
    }
    std::vector<float> ladder;
    for( const float b : fileBest )
    {
        if( b > 0.0f )
        {
            ladder.push_back( b );
        }
    }
    const std::size_t window = std::min( ladder.size(), kStemTokFileWindow );
    std::partial_sort( ladder.begin(), ladder.begin() + std::ptrdiff_t( window ), ladder.end(), std::greater<float>() );
    ladder.resize( window );
    const auto slotScore = [ & ]( std::size_t slot ) -> float   // the score that lands a file AT file rank `slot` (0-based, >= 1)
    {
        if( ladder.empty() )
        {
            return 0.5f;
        }
        if( slot >= ladder.size() )
        {
            return ladder.back() * 0.9f;
        }
        return 0.5f * ( ladder[slot - 1] + ladder[slot] );
    };

    for( const Hit& h : hits )
    {
        const std::size_t slot = std::size_t( std::clamp( int( 9.5f - 9.0f * h.weight ), int( knobs.topSlot ), int( kStemTokFileWindow ) - 1 ) );
        std::vector<std::pair<float, NodeId>> symbols;
        for( const Symbol& s : ing.symbols )
        {
            if( s.fileId == h.file && !notLexRanked( s ) )
            {
                symbols.emplace_back( lensRank[s.id], s.id );
            }
        }
        std::sort( symbols.begin(), symbols.end(), []( const auto& a, const auto& b )
                   { return a.first != b.first ? a.first > b.first : a.second < b.second; } );
        bool moved = false;
        for( std::size_t r = 0; r < symbols.size() && r < knobs.rows; ++r )
        {
            const float target = slotScore( slot + r * kStemTokRowGap );
            if( lensRank[ symbols[r].second ] < target )
            {
                lensRank[ symbols[r].second ] = target;
                ++done.symbols;
                moved = true;
            }
        }
        done.files += moved ? 1u : 0u;
    }
    return done;
}

} // namespace mention_detail

// The pins of the mention anchor, rules (a)-(e): what the task text NAMES outright. applyMentionBoost (below) runs this, then the
// bounded stem-token lift (f). `outNamedFiles`, when given, receives every file the mentions name, kept or refused by the file cap
// (mentionFilesNamed); it is left empty on the runs that return before the files are resolved.
inline bool applyNamedMentionBoost( const IngestResult& ing, std::string_view task, std::vector<float>& lensRank, MentionBoostInfo* outInfo = nullptr,
                                    std::vector<std::uint32_t>* outNamedFiles = nullptr )
{
    using namespace mention_detail;
    // EXPECTS, not DASSERT (rv-s2 review, 2026-09-19): same shape as gitmine.h's applyCoChangeBoost — every
    // caller's lensRank is sized from ing.symbols by construction (see that function's comment for the
    // callers/producers traced), so this is the function's real precondition, not a defensive fallback for a
    // reachable mismatch. The old `!= ing.symbols.size()` re-test below was dead code and is deleted with it.
    EXPECTS( lensRank.size() == ing.symbols.size() );
    if( task.empty() || lensRank.empty() )
    {
        return false;
    }

    // The census is written into outInfo as each fact is known, BEFORE the early returns below: a task whose
    // only named file fell outside the window lifts nothing, returns false, and still owes the caller this.
    std::uint32_t qualifiedTokens = 0;
    const std::vector<RawMention> raw = extractMentions( task, &qualifiedTokens );
    noteCap( outInfo, "mention_tokens_capped", "mention_tokens_total", qualifiedTokens > kMentionMaxRawTokens, qualifiedTokens );
    std::vector<NamedIdentTok> identToks;   // (d): bare / call-syntax / `::`-qualified identifiers — NAMED IDENTIFIERS above
    extractNamedIdentifiers( task, identToks, /*callSyntaxIsEvidence=*/!taskHasPastedCode( task ) );
    // (e) FOR-FILE-ANCHOR (#466 F1): the words that name exactly one code file by its stem (resolveStemFile), text order
    std::vector<std::uint32_t> stemFiles;
    for( const std::string_view w : extractStemTokens( task ) )
    {
        std::uint32_t f = 0;
        if( resolveStemFile( ing, w, f ) && std::find( stemFiles.begin(), stemFiles.end(), f ) == stemFiles.end() )
        {
            stemFiles.push_back( f );
        }
    }
    if( raw.empty() && identToks.empty() && stemFiles.empty() )
    {
        return false;
    }

    // current top score = the unbreakable ceiling (a rank with no positive score anchors from 1.0)
    float topScore = 0.0f;
    for( const float s : lensRank )
    {
        topScore = std::max( topScore, s );
    }
    if( !( topScore > 0.0f ) )
    {
        topScore = 1.0f;
    }

    // pass 1 — resolve mentions to files (text order, deduped, capped) and to directly-named symbols.
    std::vector<std::uint32_t> mentionedFiles;                       // <= kMentionMaxFiles, text order
    std::vector<NodeId>        directSymbols;                        // deduped, id asc at the end
    std::vector<NodeId>        exactSymbols;                         // rule (b)'s share: scope and name both as written
    const std::size_t          fileCount = ing.files.size();
    std::uint32_t              directSymbolTotal = 0;                // Scope.name matches found, cap or no cap
    for( const RawMention& m : raw )
    {
        // (a) file match: path-suffix / basename / basename-sans-ext against every indexed path, trying
        //     progressively SHORTER suffixes (all segments, then the last 2, then the bare basename) —
        //     a GitHub-URL mention carries branch/repo components the indexed repo-relative path never
        //     has, so the longest suffix that matches anything wins and shorter ones are not consulted.
        //     Deterministic: files are lexicographically sorted at ingest, first match by ascending fileId
        //     is stable; a basename naming MANY files (a `utils.py` everywhere) still yields at most the
        //     first few via the global file cap — bounded noise, and the ablation gate judges the trade.
        // (a0) FOR-FILE-ANCHOR (#466 F1): an extension-bearing basename names the ONE indexed file with that basename; several →
        //      it names none of them (never a silent pick: the --for file page lists them), and the dotted reading is not
        //      consulted either, since the token IS a file name the tree has. No such file → the reading it always had.
        bool matchedFile = false;
        if( const BaseReading br = wholeBaseReading( ing, m ); br.files > 0 || m.baseOnly )
        {
            if( br.files == 1 && mentionedFiles.size() < kMentionMaxFiles
                && std::find( mentionedFiles.begin(), mentionedFiles.end(), br.file ) == mentionedFiles.end() )
            {
                mentionedFiles.push_back( br.file );
            }
            continue;
        }
        for( std::size_t suffixLen = m.segments.size(); suffixLen >= 1 && !matchedFile; --suffixLen )
        {
            const std::vector<std::string> suffix( m.segments.end() - suffixLen, m.segments.end() );
            for( std::uint32_t f = 0; f < fileCount && mentionedFiles.size() < kMentionMaxFiles; ++f )
            {
                if( !pathSuffixMatches( rootRelPath( ing, f ), suffix ) )
                {
                    continue;
                }
                if( std::find( mentionedFiles.begin(), mentionedFiles.end(), f ) == mentionedFiles.end() )
                {
                    mentionedFiles.push_back( f );
                }
                matchedFile = true;
            }
        }

        // (b) scoped-symbol match for 2-segment dotted mentions (Scope.name — `DTypeSchema.validate`):
        //     exact name + exact enclosing scope. Only when no file matched (a module path that resolved
        //     to a file should anchor the file, not every same-named method).
        //     The scan runs to the end now; pushing is still gated on the same room test, so the kept set and
        //     `matchedSymbol` are unmoved. It buys an EXACT mention_syms_total= for nothing measurable — the
        //     common case (no match at all) already scanned every symbol.
        bool matchedSymbol = false;
        if( !matchedFile && !m.isPath && m.segments.size() == 2 )
        {
            const std::string& scopeSeg = m.segments[0];
            const std::string& nameSeg  = m.segments[1];
            std::vector<NodeId> scoped;   // this ONE mention's matches, id order
            for( const Symbol& s : ing.symbols )
            {
                if( s.name == nameSeg && s.scope == scopeSeg && !notLexRanked( s ) )   // a --recall-only unit is no mention target
                {
                    scoped.push_back( s.id );
                }
            }
            directSymbolTotal += std::uint32_t( scoped.size() );
            // RD-b: one mention matching more definitions than the WHOLE room is ambiguous and lifts none (the identifier path's
            // rule, kMentionMaxNameFiles): the first 8 of django's 59 `Command.handle` in id order are path order, eight look-alikes
            // lifted over the right one, and a full room then refuses the task's unique identifier. Still read as a Scope.name
            // (no later rule takes it over) and still counted: mention_syms_capped= / mention_syms_total= disclose it.
            const bool ambiguous = scoped.size() > kMentionMaxDirectSymbols;
            for( std::size_t k = 0; !ambiguous && k < scoped.size() && directSymbols.size() < kMentionMaxDirectSymbols; ++k )
            {
                directSymbols.push_back( scoped[k] );
                exactSymbols.push_back( scoped[k] );
                matchedSymbol = true;
            }
            matchedSymbol = matchedSymbol || ambiguous;
        }

        // (c) package-directory match — see liftPackageDirMention.
        const std::size_t filesBeforeDir = mentionedFiles.size();
        if( !matchedFile && !matchedSymbol )
        {
            liftPackageDirMention( ing, m, mentionedFiles );
        }

        // (d) a backticked word or dotted chain that named no file, no Scope.name and no package directory is read
        //     as the identifier it spells — its last segment, qualified by the one before (NAMED IDENTIFIERS,
        //     above). Only while the file list has room: a full list stopped (a) and (c) early, so "matched
        //     nothing" would not be proven, and an earlier rule's reading must never be taken over by this one.
        if( !matchedFile && !matchedSymbol && !m.isPath && mentionedFiles.size() == filesBeforeDir && mentionedFiles.size() < kMentionMaxFiles )
        {
            addNamedIdentTok( identToks, m.segments.back(), m.segments.size() >= 2 ? std::string_view( m.segments[ m.segments.size() - 2 ] ) : std::string_view(), m.pos );
        }
    }

    // (e) continued: the stem-named files take the room the mentions above left, after them (text order within)
    for( const std::uint32_t f : stemFiles )
    {
        if( mentionedFiles.size() < kMentionMaxFiles && std::find( mentionedFiles.begin(), mentionedFiles.end(), f ) == mentionedFiles.end() )
        {
            mentionedFiles.push_back( f );
        }
    }

    // (d) continued — the bare, call-syntax and `::`-qualified identifiers extractMentions does not read, then one
    //     resolution for all of them. Each lifted symbol is one more direct symbol: same slot, same total, and at most
    //     kMentionMaxIdentLifts of them per task, taken in TASK-TEXT order (each identifier at its first spelling,
    //     whether it came from the raw pass or the bare scan), file order within one identifier.
    std::vector<NamedIdent> named;
    const std::size_t       namedDistinct = finalizeNamedIdents( identToks, named );
    noteCap( outInfo, "mention_idents_capped", "mention_idents_total", namedDistinct > named.size(), namedDistinct );
    std::vector<NodeId> namedSymbols;
    resolveNamedIdents( ing, lensRank, named, mentionedFiles, task, namedSymbols );
    const std::vector<NodeId> soleExact = soleExactIdents( ing, named );   // id ascending
    // A refused identifier symbol is a CUT only when the lift would have moved it: one already scoring at or above the
    // direct slot is served exactly where it is either way, so counting it would announce content the answer shows.
    const float   directSlot  = topScore * ( 1.0f - kMentionTopGapStep );
    std::size_t   identLifts  = 0;
    for( const NodeId id : namedSymbols )
    {
        if( std::find( directSymbols.begin(), directSymbols.end(), id ) != directSymbols.end() )
        {
            continue;   // already a Scope.name match — counted once
        }
        if( directSymbols.size() < kMentionMaxDirectSymbols && identLifts < kMentionMaxIdentLifts )
        {
            directSymbols.push_back( id );
            ++identLifts;
            ++directSymbolTotal;
            if( rw::sortutil::binarySearch( soleExact.begin(), soleExact.end(), id ) )
            {
                exactSymbols.push_back( id );   // no nearest-match guess: the task spells the one symbol of that name (namedSymbols)
            }
        }
        else if( lensRank[id] < directSlot )
        {
            ++directSymbolTotal;   // refused, and the refusal changed what the answer shows
        }
    }
    ENSURES( directSymbols.size() <= kMentionMaxDirectSymbols && directSymbols.size() <= directSymbolTotal && identLifts <= kMentionMaxIdentLifts );
    // a STOP is not a CUT (mentionUnkeptFiles), and a CUT without a total is a fact the caller cannot act on:
    // mention_files_total= is every distinct file the task names, so `total - shown` is what the cap withheld.
    std::vector<std::uint32_t> stemUnkept;   // FOR-FILE-ANCHOR: a stem-named file the room ran out for is a CUT like any other
    for( const std::uint32_t f : stemFiles )
    {
        if( std::find( mentionedFiles.begin(), mentionedFiles.end(), f ) == mentionedFiles.end() )
        {
            stemUnkept.push_back( f );
        }
    }
    std::vector<std::uint32_t> namedFiles      = mentionFilesNamed( ing, raw, mentionedFiles, stemUnkept );
    const std::uint32_t        mentionFilesTotal = std::uint32_t( namedFiles.size() );
    if( outNamedFiles )
    {
        *outNamedFiles = std::move( namedFiles );
    }
    noteCap( outInfo, "mention_files_capped", "mention_files_total",
             mentionFilesTotal > mentionedFiles.size(), mentionFilesTotal );
    // total > kept: the kMentionMaxDirectSymbols cut (the same verdict as `total > cap` on the Scope.name path alone, whose
    // kept count is min(total, cap)) plus the kMentionMaxIdentLifts cut of symbols the lift would have moved.
    noteCap( outInfo, "mention_syms_capped", "mention_syms_total", directSymbolTotal > directSymbols.size(), directSymbolTotal );
    if( mentionedFiles.empty() && directSymbols.empty() )
    {
        return false;
    }

    // pass 2 — lift. Slot ladder: file i's symbols land at top*(1 - step*(i+1)); direct symbols (Scope.name and
    // named identifiers) land at the first slot, below #1. max() keeps anything the ranker already scored higher
    // exactly where it was.
    std::uint32_t liftedSymbolCount = 0;
    const auto lift = [ & ]( NodeId id, std::size_t slotIndex )
    {
        const float target = topScore * ( 1.0f - kMentionTopGapStep * float( slotIndex + 1 ) );
        if( lensRank[id] < target ) { lensRank[id] = target; ++liftedSymbolCount; }
    };

    rw::sortutil::sortUnique( directSymbols );
    if( outInfo )
    {
        rw::sortutil::sortUnique( exactSymbols );
        outInfo->namedSymbols = std::move( exactSymbols );
    }
    for( const NodeId id : directSymbols )
    {
        lift( id, 0 );
    }

    for( std::size_t fi = 0; fi < mentionedFiles.size(); ++fi )
    {
        const std::uint32_t f = mentionedFiles[fi];

        // the file's top symbols by (current score desc, id asc) — a tiny insertion sort into a fixed array
        NodeId        best[ kMentionMaxSymbolsPerFile ];
        std::uint32_t bestCount = 0;
        for( const Symbol& s : ing.symbols )
        {
            if( s.fileId != f || notLexRanked( s ) )   // a --recall-only unit (model.h kRankFlagNotLexRanked) is never lifted
            {
                continue;
            }
            std::uint32_t at = bestCount < kMentionMaxSymbolsPerFile ? bestCount : kMentionMaxSymbolsPerFile;
            while( at > 0 && ( lensRank[s.id] > lensRank[best[at - 1]] || ( lensRank[s.id] == lensRank[best[at - 1]] && s.id < best[at - 1] ) ) )
            {
                --at;
            }
            if( at >= kMentionMaxSymbolsPerFile )
            {
                continue;
            }
            for( std::uint32_t k = ( bestCount < kMentionMaxSymbolsPerFile ? bestCount : kMentionMaxSymbolsPerFile - 1 ); k > at; --k )
            {
                best[k] = best[k - 1];
            }
            best[at] = s.id;
            if( bestCount < kMentionMaxSymbolsPerFile )
            {
                ++bestCount;
            }
        }
        for( std::uint32_t k = 0; k < bestCount; ++k )
        {
            lift( best[k], fi );
        }
    }

    if( liftedSymbolCount == 0 )
    {
        return false;
    }
    if( outInfo )
    {
        outInfo->fileCount   = std::uint32_t( mentionedFiles.size() );
        outInfo->symbolCount = liftedSymbolCount;
    }
    return true;
}

// Apply the mention anchor to `lensRank` (size == ing.symbols.size()). Returns true if anything moved.
// `stemLift` false: rules (a)-(e) only. The caller passes false on the name-exact route: there the task IS a code name, and a
// qualifier segment that spells a file stem (`utils.formatDate`, `Fmt3.formatDate`) is the qualifier proof's to read
// (forreexport.h: q_by=file/path/alias, hedged where an `import * as utils` binds the word to another module), never a word's.
// The lift there served a stem decoy as the answer (set="exact") and suppressed the <shortkey> ladder of an unresolved name
// (barrelshortkeycheck B3/C2/C11/C12). Its own measurement (LocBench prose, rule (f) above) is a subtoken+body route.
inline bool applyMentionBoost( const IngestResult& ing, std::string_view task, std::vector<float>& lensRank, MentionBoostInfo* outInfo = nullptr,
                               bool stemLift = true )
{
    const std::vector<float>   before = lensRank;
    std::vector<std::uint32_t> namedFiles;   // what rules (a)-(e) read, kept or refused by the file cap
    const bool                 named  = applyNamedMentionBoost( ing, task, lensRank, outInfo, &namedFiles );
    std::vector<std::uint8_t>  pinned( ing.files.size(), 0 );
    for( const std::uint32_t f : namedFiles )
    {
        pinned[f] = 1;   // a file the cap refused stays refused: (f) putting it back would make mention_files_capped= a false cut
    }
    for( std::size_t k = 0; named && k < lensRank.size() && k < ing.symbols.size(); ++k )
    {
        if( lensRank[k] != before[k] )
        {
            pinned[ ing.symbols[k].fileId ] = 1;
        }
    }
    const mention_detail::StemTokLift stem = stemLift ? mention_detail::applyStemTokenLift( ing, task, lensRank, pinned )   // (f): after the pins, under them
                                                      : mention_detail::StemTokLift{};
    if( outInfo )
    {
        outInfo->stemFileCount   = stem.files;
        outInfo->stemSymbolCount = stem.symbols;
        outInfo->stemTopFileRank = stem.topRank;
    }
    return named || stem.symbols > 0;
}

// The " [mention anchor: ...]" header note — ONE producer for the CLI --for/--pack-task and the MCP `for`/`pack_task` surfaces,
// so they cannot word it apart. It states only what the answer satisfies:
//   * the NAMED reading (rules (a)-(e)): the first named file and the direct symbols land within kMentionTopGapStep (5%) of
//     the top score; each further named file's slot is a further 5% lower, and the note says so when there is one;
//   * the STEM lift (rule (f)) in its own clause and counts: a file a task word spells is not "named in the task", and its rows
//     take a bounded file-rank slot (stemTopFileRank..kStemTokFileWindow or below), with no 5% promise;
//   * `filePriorPct` > 0: the file-evidence prior (filepool.h applyFileEvidencePrior) runs AFTER the anchor and adds up to that
//     percentage of the top score to the leading rows, so the placements above hold BEFORE it, and the note says so;
//   * `rootAttr`: the surface also emits mention_anchored= (MentionBoostInfo::total — named + stem), and the note says which.
// The ranking is untouched: this is words only. mentionNamedClause / mentionStemClause are its two halves; mentionAnchorNote
// (below) joins them.
inline std::string mentionNamedClause( const MentionBoostInfo& info )
{
    const int   step   = int( kMentionTopGapStep * 100.0f + 0.5f );
    std::string clause = std::format( " [mention anchor: {} file{} + {} symbols named in the task", info.fileCount, info.fileCount == 1 ? "" : "s",
                                      info.symbolCount );
    if( info.symbolCount > 0 )
    {
        clause += std::format( ", score lifted to within {}% of the top score", step );
    }
    if( info.symbolCount > 0 && info.fileCount > 1 )
    {
        clause += std::format( ", each further named file a further {}% lower", step );
    }
    return clause;
}

inline std::string mentionStemClause( const MentionBoostInfo& info )
{
    if( info.stemSymbolCount == 0 )
    {
        return {};
    }
    return std::format( "; stem lift: {} file{} + {} symbols whose file name a task word spells (not named), placed at file rank {}-{} or below, "
                        "no 5% promise",
                        info.stemFileCount, info.stemFileCount == 1 ? "" : "s", info.stemSymbolCount, info.stemTopFileRank,
                        mention_detail::kStemTokFileWindow );
}

inline std::string mentionAnchorNote( const MentionBoostInfo& info, std::size_t filePriorPct, bool rootAttr )
{
    const bool  both = info.symbolCount > 0 && info.stemSymbolCount > 0;
    std::string note = mentionNamedClause( info ) + mentionStemClause( info );
    if( filePriorPct > 0 && ( info.symbolCount > 0 || info.stemSymbolCount > 0 ) )
    {
        note += std::format( "; {} before the file-evidence prior, which then adds up to {}% of the top score to each leading row",
                             both ? "both hold" : "this holds", filePriorPct );
    }
    if( rootAttr )
    {
        note += both ? "; mention_anchored= on the root repeats the named + stem total" : "; mention_anchored= on the root repeats this total";
    }
    note += ']';
    return note;
}

// R5 — doc-mention surfacing: reuse g.mentions (the SAME doc<->code backtick edges the `--mentions=SYM`
// verb / mentionsJson MCP verb already expose; built OUT of the call graph in buildGraph so a doc naming a
// symbol never inflates that SYMBOL's own PageRank/blast-radius — that isolation is untouched here) as a
// --for ranking signal. Where B8 (applyMentionBoost, above) lifts a target the TASK TEXT literally names, this
// lifts a DOC that the RESOLVED symbol is already discussed by — closing the doc-localization gap: a design
// doc that explains `computeWidgetTotal` in prose sharing no words with the query should still surface once
// the query resolves onto `computeWidgetTotal` itself (recall.h's own lexical score cannot do this; it never
// sees which code symbol a query is "about", only the doc's own text).
//
// Contract (each pinned in test/docmentioncheck.sh):
//   * INERT WITHOUT MENTIONS — no top-ranked symbol has a g.mentions entry ⇒ lensRank untouched, byte-identical.
//   * NEVER OUTRANKS THE CODE IT DISCUSSES — a lifted doc's score is strictly BELOW the anchor symbol's OWN
//     score (kDocMentionDecay < 1); a doc cannot displace the code hit that earned it the lift, and an already
//     higher-scored slot (e.g. the doc's own strong lexical match) is never lowered.
//   * BOUNDED / DOWNWEIGHTED — only the top kDocMentionMaxAnchors current anchors are consulted (positive
//     scores only), at most kDocMentionMaxDocsPerAnchor docs lifted per anchor, at most kDocMentionMaxDocsTotal
//     overall — so a heavily-mentioned symbol cannot flood the bundle with doc rows ("docs must not swamp
//     code": the decay + the caps are the two levers).
//   * DETERMINISTIC — anchors chosen by (score desc, id asc) via partial_sort (the same tie-break every other
//     lens-ranking pass in this file uses); doc ids within an anchor are already sorted+deduped by buildGraph.
//   * ROUTE-AGNOSTIC — unlike B8 (routed path only), this runs identically whether or not --no-route is given:
//     "which doc explains the resolved symbol" does not depend on which BM25 mode picked that symbol.
//   * CHANGE LOGS AND TRANSLATIONS LAST — a doc `docNoiseMul` marks (filter.h docNoiseSymbolMultipliers; routed
//     callers only, and never when the task asks about changes or translations) is consulted only after every
//     other doc of every consulted anchor, and lifts to target × its factor. Rank before cut: the caps spend on
//     the docs that explain the code first, and a marked doc takes only what is left, under the same caps and the
//     same refusal count. An empty `docNoiseMul` is byte-identical to the lift without it.
// The two DOC caps disclose (doc_mentions_capped=, below): a doc they refuse is nowhere in the bundle, so
// its absence reads as "no doc explains this". kDocMentionMaxAnchors does NOT, by the same rule stated at
// CapDisclosure: it is a window over the top of a ranked list this bundle prints in full, so every anchor
// it declines to consult is already on the caller's screen with its own row.
inline constexpr std::size_t kDocMentionMaxAnchors       = 8;      // consult only the current top-N anchors
inline constexpr std::size_t kDocMentionMaxDocsPerAnchor = 2;      // strongest-anchor-first, capped per anchor
inline constexpr std::size_t kDocMentionMaxDocsTotal     = 6;      // global cap — bounds token cost regardless of fan-out
inline constexpr float       kDocMentionDecay            = 0.55f;  // doc lands at anchor_score * decay — below the code hit

struct DocMentionBoostInfo
{
    std::uint32_t anchorCount = 0;
    std::uint32_t docCount    = 0;
    // doc_mentions_capped="1" — a doc that WOULD have been lifted was refused by one of the two doc caps.
    // FACT, no total: "how many docs would have risen" is a function of the rank at the moment each cap
    // fired, not a corpus count, so any number here would be an artifact of iteration order rather than
    // something the caller could check. The recoverable form already exists and is exact: `--mentions=SYM`
    // on any anchor row lists every doc that names it.
    CapDisclosure caps;
};

// WHICH docs the anchors in order[from, to) would have lifted and did not — appended to `out`. A doc that
// WAS lifted now sits at its target, so it cannot appear here; every doc that does is one a cap turned away.
// Non-empty proves kDocMentionMaxDocsTotal ended the consult loop on a liftable doc; empty is a proof of
// the negative, not a shrug. Bounded by kDocMentionMaxAnchors, so it never scans the corpus. Callers pass
// only the CONSULT WINDOW: anchors past it are the kDocMentionMaxAnchors cut, which is on the caller's
// screen and by design carries no attribute.
//
// It collects rather than returning bool because the disclosure needs a COUNT: lifted + refused is exactly
// how many docs the caps had to choose from, which is what doc_mentions_total= reports.
inline void collectRefusedDocLifts( const Graph& g, const std::vector<float>& lensRank, const std::vector<NodeId>& order,
                                    std::size_t from, std::size_t to, std::vector<NodeId>& out,
                                    std::span<const float> docNoiseMul = {} )   // marked docs: the second pass counts them
{
    ASSUME_NO_ALIAS( order, out );
    for( std::size_t k = from; k < to; ++k )
    {
        const NodeId anchor = order[k];
        if( !( lensRank[anchor] > 0.0f ) || anchor >= g.mentions.size() )
        {
            continue;
        }
        const float target = lensRank[anchor] * kDocMentionDecay;
        for( const NodeId doc : g.mentions[anchor] )
        {
            if( doc < lensRank.size() && lensRank[doc] < target && ( docNoiseMul.empty() || !( docNoiseMul[doc] < 1.0f ) ) )
            {
                out.push_back( doc );
            }
        }
    }
}

// The running totals of one applyDocMentionBoost call, shared by its two consult passes.
struct DocLiftTally
{
    std::vector<NodeId>                             refusedDocs;   // docs a cap turned away — the count half of the disclosure
    std::array<std::uint8_t, kDocMentionMaxAnchors> liftsOf{};     // lifts per consulted anchor (the per-anchor cap)
    std::uint32_t                                   liftedDocs  = 0;
    std::uint32_t                                   usedAnchors = 0;
    std::size_t                                     stoppedAt   = 0;   // how far the stopping pass got — the sweep resumes here
};

// ONE consult pass over the anchors order[0, topN): each anchor lifts the docs of ONE class — the unmarked docs
// (`markedPass` false; every doc when `docNoiseMul` is empty) or the docs `docNoiseMul` marks (true) — to
// anchor × kDocMentionDecay × the doc's factor, under the per-anchor and total caps. `stopWhenFull` ends the pass at
// the anchor where the total cap fills (the original loop's contract, and why stoppedAt exists); the marked pass
// walks every anchor instead, so each marked doc a cap turns away is counted.
inline void liftDocMentionPass( const Graph& g, std::vector<float>& lensRank, const std::vector<NodeId>& order, std::size_t topN,
                                std::span<const float> docNoiseMul, bool markedPass, bool stopWhenFull, DocLiftTally& tally )
{
    EXPECTS( topN <= kDocMentionMaxAnchors && topN <= order.size(), "the consult window is the anchor window" );
    for( std::size_t k = 0; k < topN && !( stopWhenFull && tally.liftedDocs >= kDocMentionMaxDocsTotal ); ++k )
    {
        tally.stoppedAt     = stopWhenFull ? k + 1 : tally.stoppedAt;
        const NodeId anchor = order[k];
        if( !( lensRank[anchor] > 0.0f ) )
        {
            break; // rest of `order` only gets worse
        }
        for( const NodeId doc : anchor < g.mentions.size() ? std::span<const NodeId>( g.mentions[anchor] ) : std::span<const NodeId>() )
        {
            const float factor = ( docNoiseMul.empty() || doc >= docNoiseMul.size() ) ? 1.0f : docNoiseMul[doc];
            if( doc >= lensRank.size() || ( factor < 1.0f ) != markedPass )
            {
                continue; // out of range (defensive; buildGraph keeps these in-range), or the other pass's doc
            }
            const float target = lensRank[anchor] * kDocMentionDecay * factor;
            if( !( lensRank[doc] < target ) )
            {
                continue; // already at or above the lift: nothing to lift, nothing refused
            }
            if( tally.liftsOf[k] >= kDocMentionMaxDocsPerAnchor || tally.liftedDocs >= kDocMentionMaxDocsTotal )
            {
                // A cap, not the fan-out, ended this anchor. The whole remaining fan-out is walked rather than broken
                // out of at the first hit: a bare "something was cut" could stop early, a TOTAL cannot.
                tally.refusedDocs.push_back( doc );
                continue;
            }
            lensRank[doc] = target;
            ++tally.liftedDocs;
            tally.usedAnchors += tally.liftsOf[k] == 0 ? 1u : 0u;
            ++tally.liftsOf[k];
        }
    }
    ENSURES( tally.liftedDocs <= kDocMentionMaxDocsTotal, "every pass spends one total cap" );
}

inline bool applyDocMentionBoost( const Graph& g, std::vector<float>& lensRank, DocMentionBoostInfo* outInfo = nullptr,
                                  std::span<const float> docNoiseMul = {} )   // filter.h docNoiseSymbolMultipliers; empty = inert
{
    const std::size_t N = lensRank.size();
    ASSUME( g.mentions.empty() || g.mentions.size() == N );
    if( N == 0 || g.mentions.empty() )
    {
        return false;
    }
    EXPECTS( docNoiseMul.empty() || docNoiseMul.size() == N, "both are per-symbol over the same index" );

    // top-kDocMentionMaxAnchors symbols by (current score desc, id asc) — the symbols THIS query, after every
    // prior boost (route/anchor/query-mention/co-change), actually resolved onto. Positive scores only, same
    // pattern as graph.h's anchoredLexicalRank anchor selection.
    std::vector<NodeId> order( N );
    for( NodeId i = 0; i < N; ++i )
    {
        order[i] = i;
    }
    const std::size_t topN = std::min( kDocMentionMaxAnchors, N );
    std::partial_sort( order.begin(), order.begin() + topN, order.end(), [ & ]( NodeId a, NodeId b ) noexcept
    { return lensRank[a] != lensRank[b] ? lensRank[a] > lensRank[b] : a < b; } );

    // Set ONLY where a refusal is provable — a doc below its anchor's lift target that a cap turned away.
    // "There might be more" is not a fact and never sets it. The unmarked docs spend the caps first; the docs
    // docNoiseMul marks take what is left, after the sweep below has counted the unmarked refusals.
    DocLiftTally tally;
    liftDocMentionPass( g, lensRank, order, topN, docNoiseMul, /*markedPass=*/false, /*stopWhenFull=*/true, tally );

    // The other half of the total cap: it can also end the OUTER loop, leaving consulted-window anchors
    // whose docs were never looked at (see collectRefusedDocLifts).
    collectRefusedDocLifts( g, lensRank, order, tally.stoppedAt, topN, tally.refusedDocs, docNoiseMul );
    if( !docNoiseMul.empty() )
    {
        liftDocMentionPass( g, lensRank, order, topN, docNoiseMul, /*markedPass=*/true, /*stopWhenFull=*/false, tally );
    }
    std::vector<NodeId>& refusedDocs = tally.refusedDocs;
    const std::uint32_t  liftedDocs  = tally.liftedDocs;
    const std::uint32_t  usedAnchors = tally.usedAnchors;
    rw::sortutil::sortUnique( refusedDocs );   // one doc under two anchors is ONE refusal
    // doc_mentions_total= is lifted + refused: how many docs the caps had to choose from. It was nullptr —
    // a bare boolean saying content was withheld and neither how much nor how to get it, which is §9-3 of
    // docs/METHODOLOGY.md unmet by the same file whose mention_tokens_capped/mention_syms_capped both pass
    // a total. `doc_mentions=` on the root already carries the shown half, so total - doc_mentions is the gap.
    noteCap( outInfo, "doc_mentions_capped", "doc_mentions_total", !refusedDocs.empty(),
             std::uint64_t( liftedDocs ) + refusedDocs.size() );

    if( liftedDocs == 0 )
    {
        return false;
    }
    if( outInfo ) { outInfo->anchorCount = usedAnchors; outInfo->docCount = liftedDocs; }
    return true;
}

// §A8.4: one row per FILE, not one per markdown SECTION — the mentions verbs' docs= used to count
// g.mentions' section NodeIds while the row itself printed only the enclosing FILE's path, so a doc split
// into several `## Section`s each mentioning SYM inflated docs= up to 3x over the number of distinct files
// a reader actually sees, with the same p= repeated across rows. Lives HERE (not in main.cpp) because the
// CLI --mentions and the MCP `mentions` verb share it — two collapses would be the §A4c clone class.
// V2-2: NO line field — g.mentions stores the doc FILE node (graph.h builds mentions[codeDef] += docFileNode),
// whose line is always 1, so an l= derived from it read as a locator while carrying zero information. Real
// mention lines live on the isDocLink references; plumbing them through is a recorded follow-up, not a fake attr.
struct MentionFileRow { std::uint32_t fileId; std::size_t mentions; };
inline std::vector<MentionFileRow> collapseMentionsToFileRows( const IngestResult& ing, const std::vector<NodeId>& docs )
{
    HashMap<std::uint32_t, std::size_t> rowOfFile;   // fileId -> index into fileRows
    std::vector<MentionFileRow>         fileRows;
    for( NodeId dn : docs )
    {
        const Symbol&    ds           = ing.symbols[dn];
        const auto [ it, wasInserted ] = rowOfFile.try_emplace( ds.fileId, fileRows.size() );
        if( wasInserted )
        {
            fileRows.push_back( { ds.fileId, 1 } );
        }
        else
        {
            ++fileRows[ it->second ].mentions;
        }
    }
    std::sort( fileRows.begin(), fileRows.end(), [ & ]( const MentionFileRow& a, const MentionFileRow& b )
               { return ing.files[ a.fileId ] < ing.files[ b.fileId ]; } );
    return fileRows;
}

// ── THE BACKTICK RULE'S RESIDUE (lane honesty-cuts-066) ─────────────────────────────────────────────────────────────
// docs= counts markdown files whose `backtick` span IS the name (ingest_docs.h: one line, a clean identifier of 3+
// characters). Prose that names the symbol bare, a fenced block, `callers:escapeXml`, or a span opened on one line and
// closed on the next are not doc links by that rule, and the answer never said so: --mentions=escapeXml answered
// docs="2" on this repository while a help-wanted prompt named it four times in prose and COMMANDS.md and CHANGELOG.md
// named it too. This counts the markdown files the index holds that name one of the definitions' names as a whole
// identifier and are NOT among the rows — the files the rule left out — so the answer can say unbackticked_docs=N
// beside a docs= that is exact for what it measures. A whole-word text match, so it is a CEILING on real mentions
// of THIS symbol (a namesake elsewhere counts); files that cannot be read are skipped. Single root only (a doc edge
// never crosses roots); the caller does not ask on a multi-root run.
// Does `text` hold one of `names` as a whole identifier token? One pass over the identifier runs of the text (a run is
// a maximal stretch of namesplit::isIdentChar bytes), each compared with the few names a selector resolved to. A name
// that is not itself an identifier (an operator overload) never matches, so the residue below says nothing about it.
inline bool holdsIdentifierToken( std::string_view text, const std::vector<std::string_view>& names ) noexcept
{
    std::size_t runStart = 0;
    for( std::size_t at = 0; at <= text.size(); ++at )
    {
        if( at < text.size() && namesplit::isIdentChar( text[ at ] ) )
        {
            continue;
        }
        const std::string_view run = text.substr( runStart, at - runStart );
        if( !run.empty() && std::find( names.begin(), names.end(), run ) != names.end() )
        {
            return true;
        }
        runStart = at + 1;
    }
    return false;
}

// The residue count, and how many candidate files could not be read back at answer time (deleted, unreadable) — those
// are not in `residue`, so a non-zero `unread` makes it a floor over the files that were read.
struct UnbacktickedCount
{
    std::size_t residue = 0;
    std::size_t unread  = 0;
};

inline UnbacktickedCount countUnbacktickedDocFiles( const IngestResult& ing, const std::vector<NodeId>& defs, const std::vector<MentionFileRow>& counted )
{
    std::vector<std::string_view> names;
    for( const NodeId d : defs )
    {
        if( std::find( names.begin(), names.end(), ing.symbols[ d ].name ) == names.end() )
        {
            names.push_back( ing.symbols[ d ].name );
        }
    }
    // a file is a candidate when it holds a Markdown symbol (every indexed markdown file has its file section) and is
    // not already a row; walked in file-id order, which is the crawl's sorted order, so the count is deterministic
    std::vector<char> candidate( ing.files.size(), 0 );
    for( const Symbol& s : ing.symbols )
    {
        candidate[ s.fileId ] = static_cast<char>( candidate[ s.fileId ] | ( s.lang == Lang::Markdown ? 1 : 0 ) );
    }
    for( const MentionFileRow& row : counted )
    {
        candidate[ row.fileId ] = 0;
    }
    UnbacktickedCount out;
    for( std::uint32_t fileId = 0; fileId < candidate.size(); ++fileId )
    {
        if( candidate[ fileId ] == 0 )
        {
            continue;
        }
        const std::optional<std::string> bytes = docparse::detail::readWholeFile( diskPath( ing, fileId ) );
        out.unread  += bytes ? 0u : 1u;
        out.residue += ( bytes && holdsIdentifierToken( *bytes, names ) ) ? 1u : 0u;
    }
    return out;
}

// unbackticked_docs= (present only when non-zero): its reading, beside the root that carries it.
inline constexpr const char* kUnbacktickedDocsLegend =
    "<!-- unbackticked_docs=N: N more markdown files, over readable indexed markdown, name of= as a whole word but not as "
    "a clean one-line backtick span (prose, a code block, a span broken across lines) - not in docs=; a text match, so a ceiling -->";
// unbackticked_unread= (present only when non-zero): the indexed markdown files that scan could not read back.
inline constexpr const char* kUnbacktickedUnreadLegend =
    "<!-- unbackticked_unread=N: N indexed markdown files could not be read back for the unbackticked_docs scan (deleted "
    "or unreadable since indexing) - not scanned, so unbackticked_docs= (or its absence) says nothing about them -->";

// The CLI root's share of it: the counts, the attributes and the readings, all empty at zero and on a multi-root run.
struct UnbacktickedDocs
{
    std::size_t count  = 0;
    std::size_t unread = 0;
    std::string attr;
    std::string legend;
};
inline UnbacktickedDocs unbacktickedDocsFor( const IngestResult& ing, const std::vector<NodeId>& defs, const std::vector<MentionFileRow>& counted,
                                             bool singleRoot )
{
    UnbacktickedDocs        out;
    const UnbacktickedCount n = singleRoot ? countUnbacktickedDocFiles( ing, defs, counted ) : UnbacktickedCount{};
    out.count                 = n.residue;
    out.unread                = n.unread;
    if( out.count > 0 )
    {
        out.attr   = " unbackticked_docs=\"" + std::to_string( out.count ) + "\"";
        out.legend = kUnbacktickedDocsLegend;
    }
    if( out.unread > 0 )
    {
        out.attr   += " unbackticked_unread=\"" + std::to_string( out.unread ) + "\"";
        out.legend += kUnbacktickedUnreadLegend;
    }
    return out;
}

// ── R2-AF (round 2, answer-first ordering) — the S4 "named file's decl/impl partner" lookup ────────────
//
// --for's ranked rows answer "what is relevant"; they can never answer "what else has to change with the
// file the task already names", because a header does not transitively depend on its own implementation
// and a ranker has no evidence to promote it on. This is the --for-side analogue of --situ's decl/def
// partner block (situ.h declDefPartners) for a CHANGED file's symbol overlap — here there is no diff to
// read symbols from, so the test is purely LEXICAL: same directory, same stem, a fixed decl/impl
// extension. Two files that happen to share a directory and a stem almost always ARE the pair; nothing
// downstream reads this as a graph or ranking fact (§R7: "a lookup, not a ranked or graph-derived row").
//
// RESOLUTION (round-2 amendment §R7, verbatim). A row is emitted only when the named path resolves to
// EXACTLY ONE indexed file, through the SAME normalisation mention_anchored= uses (mention_detail::
// pathSuffixMatches — the longest matching suffix wins and ends resolution; a `./` prefix or a repo-name
// prefix falls out of extractMentions' own trimming and the suffix match, not a second rule here). The
// partner must resolve to exactly one indexed same-directory, same-stem file with a DIFFERENT extension,
// tried in a fixed order (a source's header: .h, .hpp, .hh; a header's source: .cc, .cpp, .c) — anything
// else names no partner: precision over recall, the same rule every other mention lookup in this file
// follows. A partner that is ITSELF named elsewhere in the task is dropped (the reader already asked for
// it by name); multiple named files are handled in the task's own text order.
//
// Shared by the CLI --for (verbs_for.h) and the MCP `for` twin (mcpverbs.h forTaskText) — ONE resolver, so
// the two surfaces cannot answer this lookup differently. Rendering (root-relative paths, XML escaping)
// stays at each call site: this file does not depend on sarif.h/serialize.h, and siblift.h already
// depends on THIS header for its slot-ladder constants, so a dependency the other way would be circular.
struct ForNamedHeaderRow
{
    std::uint32_t namedFile   = 0;   // the file the task names
    std::uint32_t partnerFile = 0;   // its one same-directory, same-stem decl/impl partner
};

namespace mention_detail
{

// the file extension (no dot), or "" when the basename carries none — DERIVED from stripExt() rather than
// a second rfind('.'): quality-delta flagged the first cut as a new clone of that reused helper (both were
// "find the last dot, slice around it"), so this composes stripExt's own answer instead of re-deriving it,
// the same way pathStem above is stripExt(baseNameOf(path)) rather than its own scan.
inline std::string_view fileExtOf( std::string_view path ) noexcept
{
    const std::string_view base = baseNameOf( path );
    const std::string_view stem = stripExt( base );
    return stem.size() == base.size() ? std::string_view() : base.substr( stem.size() + 1 );
}

// path minus its basename (no trailing '/'), or "" at the root — composed from baseNameOf rather than a
// second rfind('/'), and DELIBERATELY not siblift_detail::dirOf: siblift.h includes this header for its
// slot-ladder constants, so this header including siblift.h back would be circular.
inline std::string_view forHdrDirOf( std::string_view path ) noexcept
{
    const std::string_view base = baseNameOf( path );
    return base.size() == path.size() ? std::string_view() : path.substr( 0, path.size() - base.size() - 1 );
}

// -1 = no decl/impl convention this lookup knows; 0 = a SOURCE (look for a header partner); 1 = a HEADER
// (look for a source partner). Deliberately the §R7 fixed list, not a language table: guessing a
// convention this lookup cannot verify is worse than naming no partner at all.
inline int forHeaderPartnerKind( std::string_view ext ) noexcept
{
    if( ext == "cc" || ext == "cpp" || ext == "c" )  { return 0; }
    if( ext == "h" || ext == "hpp" || ext == "hh" )  { return 1; }
    return -1;
}

// Resolve ONE mention to a unique indexed file: try the longest suffix of its segments first (the same
// order applyMentionBoost's file pass uses), stopping at the first suffix length with any match at all —
// a shorter suffix is consulted only when a longer one matched NOTHING. Unlike applyMentionBoost, this
// requires the match to be UNIQUE at that length: 0 or >1 files name nothing this lookup can act on, and
// a shorter suffix is never tried once a longer one has matched anything (ambiguous or not) — the same
// "longest suffix ends resolution" rule mentionUnkeptFiles states above.
inline bool resolveUniqueMentionFile( const IngestResult& ing, const RawMention& m, std::uint32_t& outFile )
{
    if( const BaseReading br = wholeBaseReading( ing, m ); br.files > 0 || m.baseOnly )   // FOR-FILE-ANCHOR: a bare basename, unique or not
    {
        outFile = br.file;
        return br.files == 1;
    }
    if( !m.isPath || m.segments.empty() )
    {
        return false;
    }
    const std::uint32_t fileCount = std::uint32_t( ing.files.size() );
    for( std::size_t suffixLen = m.segments.size(); suffixLen >= 1; --suffixLen )
    {
        const std::vector<std::string> suffix( m.segments.end() - suffixLen, m.segments.end() );
        std::uint32_t                  count = 0, match = 0;
        for( std::uint32_t f = 0; f < fileCount; ++f )
        {
            if( pathSuffixMatches( rootRelPath( ing, f ), suffix ) )
            {
                ++count;
                match = f;
            }
        }
        if( count == 1 )
        {
            outFile = match;
            return true;
        }
        if( count > 1 )
        {
            return false;   // ambiguous at the longest matching length — not a unique answer
        }
    }
    return false;
}

// The partner: same directory, same stem, a DIFFERENT extension tried in the §R7 fixed order. Exactly one
// candidate at an extension wins; zero moves to the next extension in the list; more than one (a same-stem
// collision across indexed roots) is not a unique answer either, and the lookup moves on rather than guess.
inline bool resolveUniquePartnerFile( const IngestResult& ing, std::uint32_t namedFile, std::uint32_t& outPartner ) noexcept
{
    ASSUME( namedFile < ing.files.size() );
    const std::string_view path = ing.files[ namedFile ];
    const int              kind = forHeaderPartnerKind( fileExtOf( path ) );
    if( kind < 0 )
    {
        return false;
    }
    static constexpr std::array<std::string_view, 3> kHeaderExts = { "h", "hpp", "hh" };
    static constexpr std::array<std::string_view, 3> kSourceExts = { "cc", "cpp", "c" };
    const auto&            tryExts   = kind == 0 ? kHeaderExts : kSourceExts;
    const std::string_view dir       = forHdrDirOf( path );
    const std::string_view stem      = stripExt( baseNameOf( path ) );
    const std::uint32_t    fileCount = std::uint32_t( ing.files.size() );
    for( const std::string_view partnerExt : tryExts )
    {
        std::uint32_t count = 0, match = 0;
        for( std::uint32_t f = 0; f < fileCount; ++f )
        {
            if( f == namedFile || forHdrDirOf( ing.files[f] ) != dir )
            {
                continue;
            }
            const std::string_view fbase = baseNameOf( ing.files[f] );
            if( stripExt( fbase ) != stem || fileExtOf( ing.files[f] ) != partnerExt )
            {
                continue;
            }
            ++count;
            match = f;
        }
        if( count == 1 )
        {
            outPartner = match;
            return true;
        }
    }
    return false;
}

} // namespace mention_detail

// The task's S4 header rows, in text order, deduplicated by named file, each with exactly one partner
// that is not itself named anywhere in the task. Empty when the task names no file with a unique partner
// — the common case, and the feature is byte-identical to before it on every such task (AF's self-reject
// band: 0 gold lost, 0 rows on a task that names nothing the index agrees is unique).
// Does the task name an indexed file (a path mention resolving to exactly one file — forNamedHeaderRows' pass 1)? The head
// round-robin (serialize.h forHeadRoundRobinOn) leaves such a question's rows in score order: it asked about that file.
inline bool taskNamesIndexedFile( const IngestResult& ing, std::string_view task )
{
    using namespace mention_detail;
    if( task.empty() )
    {
        return false;
    }
    std::uint32_t f;
    return std::ranges::any_of( extractMentions( task ), [ & ]( const RawMention& m ) { return resolveUniqueMentionFile( ing, m, f ); } );
}

inline std::vector<ForNamedHeaderRow> forNamedHeaderRows( const IngestResult& ing, std::string_view task )
{
    using namespace mention_detail;
    std::vector<ForNamedHeaderRow> out;
    if( task.empty() )
    {
        return out;
    }
    const std::vector<RawMention> raw = extractMentions( task );

    // pass 1: every path mention this task names, resolved to a unique file, text order, deduplicated —
    // needed whole before pass 2, because a LATER mention can name THIS mention's partner (§R7's rule).
    std::vector<std::uint32_t> allNamed;
    for( const RawMention& m : raw )
    {
        std::uint32_t f;
        if( resolveUniqueMentionFile( ing, m, f ) && std::find( allNamed.begin(), allNamed.end(), f ) == allNamed.end() )
        {
            allNamed.push_back( f );
        }
    }

    for( const std::uint32_t namedFile : allNamed )
    {
        std::uint32_t partner;
        if( !resolveUniquePartnerFile( ing, namedFile, partner ) )
        {
            continue;
        }
        if( std::find( allNamed.begin(), allNamed.end(), partner ) != allNamed.end() )
        {
            continue;   // the partner is itself named in the task — no lookup row for it
        }
        out.push_back( { namedFile, partner } );
    }
    ENSURES( out.size() <= allNamed.size() );
    return out;
}

} // namespace rw
