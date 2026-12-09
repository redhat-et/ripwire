#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include "infra/sortutil.h"   // sortUnique
#include <string_view>       // %.*s (precision, pointer) collapses to one view


// mergescout.h — L1: --merge-scout=REF[,REF...], the read-only
// cross-branch overlap oracle. Evidence: a 2026-07-14 round hand-computed a landing order for 5
// concurrent agent branches by eyeballing which touched the same symbols — pure set intersection over
// data ripwire already has.
//
// For each REF, materialize (git-archive, read-only) BOTH its own tree and its merge-base-with-HEAD
// tree — reusing quality.h's materializeCommitTree, and (Y1, P1) ingest()'s own incremental
// content-hash cache via a per-sha cache path (the SAME convention quality.h:1017-1021 uses for its own
// HEAD/ref ingest cache: a resolved commit sha is immutable, so the cache can never go stale — own "qms"
// blob family, see msCachePath below) — then diff per-symbol RAW-BODY hashes between them, keyed exactly
// like quality::bodyHashesBySym (quality::pathQualifiedKey — relForHash(path,root) \0 scope \0 name). That gives "what this
// arm actually changed since it diverged from HEAD" — added, modified, OR deleted symbols. The dirty
// working tree participates as an implicit extra arm (base = HEAD; no merge-base call needed — a working
// tree is never diverged by commits) when `git status --porcelain` is non-empty; it reuses the CALLER's
// own already-ingested working-tree IngestResult (no re-ingest).
//
// Pairwise across arms: a changed SYMBOL present on two arms = a true CONFLICT (same-symbol collision —
// a real merge will fight over it). Two arms changing DIFFERENT symbols in the SAME FILE = textual RISK
// (no content collision, but a plain 3-way text merge can still produce an ugly diff worth a human's
// glance). Landing order: fewest-conflicts-first GREEDY — repeatedly land the not-yet-landed arm with the
// fewest true conflicts against the arms still remaining (so landing it never blocks on a conflict that a
// later landing would have to re-resolve anyway); ties break on ref name ascending — deterministic.
//
// ── FILE-LEVEL FALLBACK, stated rather than assumed (2026-08-21 long-line round) ─────────────────────────
// Everything above is keyed on `quality::bodyHashesBySym`, which is itself keyed on tree-sitter SYMBOL
// spans — a file that contributes zero real-body symbols contributes NOTHING to that map (quality.h's
// bodyHashesBySym skips it outright) and is therefore invisible to every lane above, conflict AND risk
// alike, no matter how much of it changed. `test/regression.sh` is the case this was found by: its absorb
// loop is one 6 751-byte physical line, a top-level bash `for`, never wrapped in a `function_definition` —
// `queries/bash/tags.scm` only captures functions — so the file carries zero symbols and conflicted
// silently on 3 of 5 harvest-exec merges (PLAN_HARVEST_REPORTS_2026-08-20/merge-phase.md §1/§6) without
// ever appearing in a merge-scout row. `buildTreeIndex` below closes exactly that gap: every file with zero
// real-body symbols gets a WHOLE-FILE content hash folded into the SAME bodyHash/identity maps, under its
// own key space (fnv1a64 of the bare relative path, never colliding in practice with a pathQualifiedKey —
// that always embeds two NUL separators the bare path lacks) and tagged `ChangedSym::fileLevel=true`.
// Because every lane below — diffTreeIndex, the arm's `changed=` count, landingOrder's no-work check,
// computeOnePairOverlap's conflict/risk split, the r26 head-conflict lane — all key off `bodyHash`/
// `identity` generically, that one injection is the whole fix: nothing else in this file needed to change
// to make these files counted, landable, and conflict-detectable. Disclosed, never silent: every such row
// carries `anchoring="file-level"` in the XML (writeSymRows) instead of implying symbol-level attribution
// reached it. Two arms editing the SAME zero-symbol file share the SAME file-level key (it depends only on
// the path), so they land in `<pair conflicts=…>` as a same-file CONFLICT — the honest answer, since with
// no symbol boundary inside the file there is no way to tell their edits apart as distinct risks.
//
// Scope, stated so the gap doesn't get re-discovered as a surprise: this closes the ZERO-symbol-file case
// exactly (the reported bug). A file that has SOME real-body symbols but ALSO carries edits outside every
// symbol's span (top-level globals beside real functions, say) is a narrower residual gap this round does
// not close — bodyHashesBySym still only hashes the symbol spans it found, and the fallback below only
// fires when a file contributed NO symbol at all.
//
// ── ANCHORING, stated rather than assumed (r26 merge-base audit) ─────────────────────────────────────────
// Every arm here is BASE-ANCHORED by construction: a named arm is `merge-base(REF,HEAD) → REF`, and the
// working-tree arm is `HEAD → disk` (a working tree has not diverged by commits, so HEAD *is* its base).
// Nothing in this file ever diffs a ref against live HEAD, so it never had the "fires constantly because
// HEAD moved" failure --abi had to be corrected for (abicheck.h §AUTHORSHIP). That is deliberate and it is
// the right anchor for the question this verb asks — "which of MY branches fight EACH OTHER" is a question
// about what each arm authored, and a file an arm never opened cannot make it fight anything.
//
// But base-anchoring HIDES one real thing, and hiding it silently would be the same sin in the other
// direction: work that has ALREADY LANDED on HEAD since an arm forked. Arm A and arm B both changing symbol
// S is reported as a conflict; arm A changing S when the live line ALSO changed S since A forked is exactly
// as much of a merge fight, and no pairwise arm comparison can see it because HEAD is not an arm. So it is
// kept — as its own labelled row class, `head_conflicts=` / <head-conflict>, never folded into the pairwise
// conflict count and never used to re-HEAD-anchor the arm diff itself. Cost: for each DISTINCT merge-base
// that is not HEAD's own sha, one extra tree diff against HEAD's already-memoized index; arms that forked
// off current HEAD (the common case) skip the lane entirely.
//
// Read-only, always: every tree is a `git archive`-extracted TEMP COPY under the hardened cache ladder
// (quality.h's materializeCommitTree) — this module never runs `git checkout`, never touches the real
// working tree or any ref, and never mutates repo state. An unresolvable REF is a loud refusal (the
// caller exits non-zero, naming the ref) decided BEFORE any archive work starts — never a silently-empty
// arm buried in otherwise-good output. A non-git root / repo with no HEAD commit degrades to an empty
// result (DISCLOSE), matching quality.h's own non-git convention.

#include "model.h"
#include "ingest.h"
#include "quality.h"            // materializeCommitTree / TmpTreeGuard / bodyHashesBySym / gitOneLine / gitHeadSha / gitRepoHasHistory
#include "gitstamp.h"           // stampAt — the at="<sha>[+dirty]" anchor (M10)
#include "resolve.h"            // canonicalId
#include "arch.h"               // relForHash, fnv1a64
#include "infra/jsonesc.h"      // shSingleQuote
#include "serialize.h"          // escapeXml
#include "workspace.h"          // wsdetail::segmentsOf — the shared delimiter-split primitive (also splits the CSV ref list)
#include "infra/Diagnostics.h"  // DISCLOSE

#include "btree.hpp"      // gtl::btree_map — sorted iteration, cache-friendly (house rule: never std::map)

#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{
namespace mergescout
{

inline const char* kWorkingTreeRef = "working-tree";   // reserved arm name for the dirty working tree — never a valid --merge-scout REF token

// One changed symbol as reported to the user.
struct ChangedSym
{
    std::uint64_t key = 0;     // quality::pathQualifiedKey(relForHash(path,root), scope, name) — the SAME
                               // keying quality::bodyHashesBySym uses, so a symbol changed on two arms'
                               // independently-materialized temp trees compares key-for-key regardless of
                               // where each tree was archived to (S2 root-spelling independence — exploited
                               // here across genuinely DIFFERENT temp roots, not just different spellings).
                               // For a fileLevel entry, key = fnv1a64(relPath) instead — see the FILE-LEVEL
                               // FALLBACK header comment above.
    std::string   file;        // root-relative path (relForHash)
    std::string   id;          // canonicalId — the human-readable identity (== `file` for a fileLevel entry)
    bool          fileLevel = false;   // true ⇒ this entry did NOT come from symbol-level attribution — the
                                       // whole-file fallback for a file with zero real-body symbols. Written
                                       // as `anchoring="file-level"` on the XML row (writeSymRows) instead of
                                       // silently looking like an ordinary attributed symbol change.
    // The contract lane's index-time facts (mergescoutcontract.h), carried in what was padding: `params` is the MAX
    // parameter count over the key's definitions on the tree this entry was read from (the fold --edit-check's
    // params_now= uses); diffTreeIndex fills the other two on a symbol present on BOTH sides of an arm's diff.
    std::uint16_t params        = 0;
    std::uint16_t paramsWas     = 0;       // the base side's `params` (meaningful only with contractMoved)
    bool          contractMoved = false;   // present on both sides and the parameter count differs
};

// One arm's derived state: what it changed since its base.
struct Arm
{
    std::string             ref;        // display name: the REF as given, or kWorkingTreeRef
    std::string             baseSha;    // merge-base(REF,HEAD) sha, or HEAD's sha for the working-tree arm
    std::string             tipSha;     // the REF's own resolved sha; empty for the working-tree arm (its tree is the disk) and
                                        // for a synthetic arm (lanes.h) — read only by the contract lane, to re-read the tree
    bool                    ok = true;  // false ⇒ degraded (no merge-base / archive failed) — arm still
                                        // reported, with an empty changed set (never silently dropped)
    std::vector<ChangedSym> changed;    // sorted by key

    // r26 anchoring audit — the one thing base-anchoring hides, kept as its own row class (see this file's
    // §ANCHORING): symbols in `changed` that the LIVE LINE also changed between this arm's merge-base and
    // HEAD. A subset of `changed`, key-sorted, and empty by construction for an arm that forked off current
    // HEAD (baseSha == headSha) or for the working-tree arm.
    std::vector<ChangedSym> headConflicts;
    // false ⇒ the head-conflict lane could not diff this arm's base against HEAD (a side's tree unavailable):
    // headConflicts is then UNKNOWN, not empty — the row says head_conflicts_ok="0". `changed` is unaffected.
    bool                    headLaneOk = true;
    enum class DisclosureWhy : std::uint8_t
    {
        NoMergeBase,
        TreeUnavailable,       // a side's tree could not be materialized or ingested: arm ok="0", empty changed set
        HeadTreeUnavailable,   // the head-conflict lane's base-vs-HEAD diff had no tree: head_conflicts_ok="0"
    };
    // The refusal cause, meaningful only when ok==false (set alongside it in the same disclose() call) — the
    // row's `reason=` (writeScoutArm) reads this, never the debug trace text disclose() also emits, so the
    // cause survives a Release build exactly like `ok=` itself already does (the DISCLOSE sink write is
    // unconditional in every build; only the trace string is NDEBUG'd out). Default value is never read: it
    // is overwritten by every call that can set ok=false before anything prints it.
    DisclosureWhy           why = DisclosureWhy::NoMergeBase;
    void disclose( DisclosureWhy w ) noexcept
    {
        switch( w )
        {
            case DisclosureWhy::NoMergeBase:
            case DisclosureWhy::TreeUnavailable:     ok = false; why = w; break;
            case DisclosureWhy::HeadTreeUnavailable: headLaneOk = false; break;
        }
        // ENSURES, not ASSUME: this is the postcondition every caller of disclose() relies on without
        // re-checking — writeScoutArm reads arm.ok and arm.why together, never one without the other, so the
        // two must never be able to drift apart (an ok==false row with a stale/default `why` would print the
        // wrong reason=).
        ENSURES( ( w == DisclosureWhy::HeadTreeUnavailable ) || ( !ok && why == w ) );
    }
};

// key -> body hash, and key -> identity, for one materialized tree. Overloads sharing a canonical id
// fold to ONE key exactly like quality::bodyHashesBySym (sorted-hash join) — identity keeps the FIRST
// symbol seen for that key (display only; never used for the hash comparison itself).
struct SymTreeIndex
{
    gtl::btree_map<std::uint64_t, std::uint64_t> bodyHash;
    gtl::btree_map<std::uint64_t, ChangedSym>     identity;
    // false ⇒ the committish's tree could not be materialized or ingested: this is NOT an empty tree, and an arm diffed
    // against it must not read every symbol as changed (computeNamedArm refuses it through the arm's sink).
    bool                                          isIndexed = false;
};

// The file-level fallback lane (see this file's FILE-LEVEL FALLBACK header comment): fold a whole-file
// content hash into `out` for every file that produced zero real-body symbols, under its own key space
// (fnv1a64 of the bare relative path). Split out of buildTreeIndex so that function stays one clear loop
// per concern instead of growing a second nested loop inline. `realBodySyms` is keyed by fileId, same
// shape `symbolsByFileInIdOrder` returns and the SAME keep predicate quality::bodyHashesBySym uses
// (`s.endByte > s.sigStartByte`), so "has symbol coverage" here agrees byte-for-byte with what
// bodyHashesBySym already skipped — no file is ever double-counted between the two lanes.
inline void injectFileLevelFallback( SymTreeIndex& out, const IngestResult& ing, std::string_view root, const SymbolsByFile& realBodySyms )
{
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( f < realBodySyms.size() && !realBodySyms[f].empty() )
        {
            continue;   // this file already has symbol-level coverage — bodyHashesBySym owns it
        }
        // The SAME canonical whole-file read quality.h's forEachSymbolBody uses (docparse::detail::
        // readWholeFile) — this used to be a hand-rolled copy of it, and the R1 identity lane's own
        // --quality-delta reported the two as a 320-token clone the moment the quality-side copy was
        // extracted. Unreadable or empty degrades the same way in both: contributes nothing, never crashes,
        // and nothing is hidden because there is no content to hide.
        const std::string bytes = docparse::detail::readWholeFile( ing.files[f] ).value_or( std::string() );
        if( bytes.empty() )
        {
            continue;
        }
        const std::string    relFile( relForHash( ing.files[f], root ) );
        const std::uint64_t  key = fnv1a64( relFile );   // file-level key space — see ChangedSym::fileLevel
        out.bodyHash[ key ] = fnv1a64( bytes );
        out.identity.try_emplace( key, ChangedSym{ key, relFile, relFile, /*fileLevel=*/true } );
    }
}

inline SymTreeIndex buildTreeIndex( const IngestResult& ing, std::string_view root )
{
    SymTreeIndex out;
    out.bodyHash = quality::bodyHashesBySym( ing, root );
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( s.fileId >= ing.files.size() || s.endByte <= s.sigStartByte )
        {
            continue; // no real body → not in bodyHash either
        }
        const std::string    relFile( relForHash( ing.files[ s.fileId ], root ) );
        const std::string    canon = canonicalId( relFile, s.scope, s.name );          // DISPLAY id (may be a bare name)
        const std::uint64_t  key   = quality::pathQualifiedKey( relFile, s );   // COMPARISON key — the one body-hash key space (the Symbol overload: one keying rule per language)
        ChangedSym& entry = out.identity.try_emplace( key, ChangedSym{ key, relFile, canon } ).first->second;   // first writer wins — overloads share one id
        entry.params = std::max( entry.params, s.params );   // MAX over the key's overloads, the fold --edit-check compares
    }
    const SymbolsByFile realBodySyms = symbolsByFileInIdOrder( ing, []( const Symbol& s ) { return s.endByte > s.sigStartByte; } );
    injectFileLevelFallback( out, ing, root, realBodySyms );
    return out;
}

// Y1 (P1) — the per-sha committish INGEST cache family. `committish` is always a fully-resolved
// commit sha by the time it reaches here (resolveAllRefs / merge-base already peeled any symbolic
// ref), so its tree is immutable — the SAME per-sha cache convention quality.h uses for its own
// qheadsnap/qbody families (shaKeyedCachePath + a real cacheFile handed to ingest()), but its OWN "qms"
// family so a multi-arm scout run's ~2*refCount+1 distinct trees don't thrash quality.h's own 2-slot
// keep cap. No extra per-family eviction cap here: the dir-wide 2 GiB / 30-day sweep
// (quality::sweepStaleCacheBlobsOnce) already runs on every ingest() saveCache and matches the
// "ripwire-" prefix generically, so it backstops this family too.
constexpr std::uint32_t kMsCacheScheme = 1;

inline std::string msExclHex( const std::vector<std::string>& excludes )
{
    return quality::exclConfigHex( excludes, "qms" + std::to_string( kMsCacheScheme ) );
}

inline std::string msCachePath( const std::string& repoHex, const std::string& exclHex, const std::string& sha )
{
    return quality::shaKeyedCachePath( "qms", repoHex, exclHex, sha );
}

// Materialize + ingest one committish (git-archive, read-only, TEMP copy) into a SymTreeIndex. Empty
// committish or a failed materialize degrades to an empty, UNINDEXED index (isIndexed stays false — never
// throws, never crashes, mirrors quality.h's own archive/ingest degrade contract).
//
// Previously this handed ingest() an EMPTY cacheFile, forcing a full cold tree-sitter PARSE of every
// arm's tree on EVERY run despite the header comment above claiming cache reuse — the audited 9.15 s /
// 967 MB, 6-cold-ingest finding (mergescout.h:115). `repoHex`/`exclHex` are computed once by the caller
// (TreeIndexMemo) and threaded through so this per-committish call is a single hash-format + lookup, not
// a repeated realpath/hash-config cost per tree.
//
// MATERIALIZE FAILURE vs. A REAL BUT EMPTY INGEST — this distinction used to be made HERE, indirectly, by
// asking git whether committish's tree object equals the empty-tree hash (the removed commitTreeIsEmpty):
// that answered "is the git TREE itself empty", which is a different question from "did this run's excludes
// or unsupported-file filter leave nothing to ingest" — a base whose only file is excluded, or whose only
// file has no supported extension, has a NON-empty git tree, so that check answered "not verified empty" and
// this function refused it exactly like a real archive failure (CodeRabbit review, src/mergescout.h:245-267,
// queued as its own lane 2026-09-18). The fix is upstream, not a second local heuristic:
// quality::materializeCommitTree now checks `git archive`'s own exit status separately from `tar -x`'s (its
// own comment says why the piped form could not tell a masked archive failure from a genuinely empty
// stream), so `tmpRoot.empty()` here is now a TRUSTWORTHY signal of "the tree could not be read" and nothing
// else. Once materialize has verifiably succeeded, an ingest that comes back with zero files/symbols is
// simply what THIS tree, under THESE excludes, contains — a real, indexed, empty SymTreeIndex — for any of
// three legal causes (a fresh root commit, every path excluded, or no file with a supported extension), and
// there is no reason left to tell them apart: diffTreeIndex against it correctly reads every symbol on the
// OTHER side as added, the right answer for a genuinely empty base in all three cases.
inline SymTreeIndex indexCommittish( const std::string& root, const std::string& committish,
                                     const std::vector<std::string>& excludes, std::size_t maxFileBytes,
                                     const std::string& repoHex, const std::string& exclHex )
{
    if( committish.empty() )
    {
        return {};
    }
    const std::string tmpRoot = quality::materializeCommitTree( root, committish, "qms", /*pruneCrawlSkipDirs=*/true );   // index only: skip what the crawl prunes
    if( tmpRoot.empty() )
    {
        return {};   // materialize genuinely failed (git archive / tar extract / temp dir / revision) — isIndexed stays false, the arm refuses (below)
    }
    quality::TmpTreeGuard guard{ tmpRoot };
    const std::string cachePath = msCachePath( repoHex, exclHex, committish );
    IngestResult ing = ingestTrackedTree( tmpRoot.c_str(), excludes, std::string_view( cachePath ), maxFileBytes, /*captureValueUses=*/false );
    // buildTreeIndex on an empty IngestResult already produces an empty-but-valid SymTreeIndex — see the
    // function comment above for why an empty `ing` here is trusted rather than re-checked.
    SymTreeIndex index = buildTreeIndex( ing, tmpRoot );
    index.isIndexed    = true;
    return index;
}

// Diff `ref` against `base`: every key present in either with a DIFFERENT (or one-sided) body hash —
// added, modified, or deleted. Sorted by key (determinism). Identity prefers the ref-side (still-
// existing) symbol; a deletion falls back to the base-side identity (the only side that still names it).
inline std::vector<ChangedSym> diffTreeIndex( const SymTreeIndex& base, const SymTreeIndex& ref )
{
    std::vector<std::uint64_t> keys;
    keys.reserve( base.bodyHash.size() + ref.bodyHash.size() );
    for( const auto& [ k, v ] : base.bodyHash ) { (void)v; keys.push_back( k ); }
    for( const auto& [ k, v ] : ref.bodyHash )  { (void)v; keys.push_back( k ); }
    rw::sortutil::sortUnique( keys );

    std::vector<ChangedSym> out;
    out.reserve( keys.size() );
    for( std::uint64_t k : keys )
    {
        const auto bIt = base.bodyHash.find( k );
        const auto rIt = ref.bodyHash.find( k );
        const bool inBase = bIt != base.bodyHash.end();
        const bool inRef  = rIt != ref.bodyHash.end();
        if( inBase && inRef && bIt->second == rIt->second )
        {
            continue; // unchanged — the common case, skipped
        }

        if( const auto rId = ref.identity.find( k ); rId != ref.identity.end() )
        {
            out.push_back( rId->second );
            // the contract lane's one index-time question: did a symbol that exists on BOTH sides move its parameter count?
            if( const auto bId = base.identity.find( k ); inBase && bId != base.identity.end() && !rId->second.fileLevel )
            {
                out.back().paramsWas     = bId->second.params;
                out.back().contractMoved = bId->second.params != rId->second.params;
            }
        }
        else if( const auto bId = base.identity.find( k ); bId != base.identity.end() )
        {
            out.push_back( bId->second );
        }
        // else: a body-hash key with no identity entry on either side can't happen (buildTreeIndex derives
        // both from the same symbol pass) — degrade by simply not naming it, never crash.
    }
    return out;   // already key-sorted (built from the sorted `keys` vector)
}

// Split "A,B,C" on commas, dropping empty tokens — the same primitive workspace.h's segmentsOf uses for
// path segments, reused here with ',' instead of hand-rolling a second copy of the same loop.
inline std::vector<std::string_view> splitRefs( std::string_view csv )
{
    return wsdetail::segmentsOf( csv, ',' );
}

// One CONTRACT break (mergescoutcontract.h, which states the rule): the `byArm` arm moved a callee's parameter count,
// and the `siteArm` arm's own work holds a call that was valid where it was written and fits no definition of the name
// on the changing arm's tree. Arm fields index ScoutResult::arms.
struct ContractBreak
{
    std::size_t   byArm     = 0;
    std::size_t   siteArm   = 0;
    std::string   file;            // the callee's root-relative file on the changing arm
    std::string   id;              // the callee's canonical id there
    std::uint16_t paramsWas = 0;
    std::uint16_t paramsNow = 0;
    std::string   callerId;        // the site arm's symbol holding the call
    std::string   siteFile;        // the call site, on the site arm's tree
    std::uint32_t siteLine  = 0;
    std::uint16_t args      = 0;   // the arguments the call passes
    std::uint32_t ambDefs   = 0;   // definition sites of the name the merged tree would hold (the changing arm's, plus the
                                   // site arm's own) when more than one, else 0
};

struct ScoutResult
{
    bool              ok = true;     // false ⇒ refused — see badRef (a bad REF token) or nonGitRoot (below)
    bool              nonGitRoot = false;   // X9(a): root has no git history at all — a DIFFERENT refusal
                                             // reason than badRef (there is no ref to name); the caller picks
                                             // its message off this flag instead of guessing from badRef=="".
    std::string       badRef;        // set when ok==false && !nonGitRoot: the offending ref token
    std::string       headSha;
    std::string       atStamp;       // M10: gitstamp::stampAt(root) — "" on a non-git root (r26-stamp Task A convention,
                                      // docdrift.h/landingplan.h precedent). head= above stays a bare 9-hex sha (no dirty
                                      // bit) because gitstampcheck.sh's landing-plan arm already pins that spelling
                                      // elsewhere; this is the NEW at= that carries the dirty bit merge-scout already computes.
    std::vector<Arm>  arms;          // one per REF (declaration order), + the working-tree arm last when dirty

    // The contract lane (mergescoutcontract.h attachContractBreaks) — empty unless that lane ran AND found a row, so
    // every surface that does not run it (--stray-content --plan, --plan-lanes) emits exactly what it did before.
    std::vector<ContractBreak>                       contracts;             // sorted: changing arm, callee, site
    std::vector<std::pair<std::size_t, std::size_t>> contractPairsUnread;   // (lower, higher) arm indices whose trees could not be re-read
    bool                                             contractsKnown = true; // false exactly when contractPairsUnread is non-empty
    enum class DisclosureWhy : std::uint8_t
    {
        ContractTreeUnavailable,   // a tree the index pass read could not be re-read: that pair prints contracts_ok="0"
    };
    void disclose( DisclosureWhy ) noexcept { contractsKnown = false; }
};

// The per-sha tree-index memo. The COMMON case is every arm having diverged straight off current HEAD, so
// EVERY merge-base equals headSha — memoizing means that tree is materialized/ingested exactly ONCE for
// the whole call, not once per arm (also dedupes a REF sha reused as another's merge-base). `get` returns
// a COPY, not a reference: gtl::btree_map (unlike std::map/HashMap) does not promise reference stability
// across a later insert into the SAME map (a node split can relocate an existing value), and a caller
// commonly needs two indices from one memo with an insert possibly happening in between. A SymTreeIndex
// is two small per-repo maps; copying it once per lookup is cheap next to the git-archive + ingest it
// amortizes away on a memo hit.
//
// Y1 (P1) — bounded peak memory: a SymTreeIndex shadows the WHOLE tree's symbol set (one entry per
// real-bodied symbol in the repo), so holding every arm's tree alive for the whole call — as the memo did
// before — means peak RSS scales with arm count on a multi-arm scout. The caller now REGISTERS every
// planned `get(sha)` up front via `reserve(sha)` (once per occurrence across all arms) before the diff
// loop starts; `get` then drops a sha's cache_ entry the moment its LAST registered use has been served,
// so a tree's memory is freed right after the diff that consumes it rather than held for the rest of the
// run. A sha `get()` without a matching `reserve()` degrades to "never released" (safe over-caching, not a
// correctness bug) — every call site in this file always reserves first.
class TreeIndexMemo
{
public:
    TreeIndexMemo( const std::string& root, const std::vector<std::string>& excludes, std::size_t maxFileBytes )
        : root_( root ), excludes_( excludes ), maxFileBytes_( maxFileBytes ),
          repoHex_( quality::cacheRootKeyHex( root ) ), exclHex_( msExclHex( excludes ) ) {}

    // Register one future get(sha) BEFORE the diff loop runs — see the class comment above.
    void reserve( const std::string& sha ) { ++pending_[ sha ]; }

    SymTreeIndex get( const std::string& sha )
    {
        const auto it = cache_.find( sha );
        SymTreeIndex result = ( it != cache_.end() )
            ? it->second
            : cache_.try_emplace( sha, indexCommittish( root_, sha, excludes_, maxFileBytes_, repoHex_, exclHex_ ) ).first->second;

        // Release: once every reserved use of `sha` has been served, drop the (potentially large,
        // whole-repo) SymTreeIndex from cache_ so it is freed instead of held for the rest of the run.
        if( const auto p = pending_.find( sha ); p != pending_.end() )
        {
            if( --( p->second ) == 0 ) { pending_.erase( p ); cache_.erase( sha ); }
        }
        return result;
    }

private:
    const std::string&               root_;
    const std::vector<std::string>&  excludes_;
    std::size_t                      maxFileBytes_;
    std::string                      repoHex_;
    std::string                      exclHex_;
    gtl::btree_map<std::string, SymTreeIndex> cache_;
    gtl::btree_map<std::string, std::size_t>  pending_;   // remaining reserved get() calls per sha
};

// Resolve + validate EVERY ref BEFORE any archive work — a bad ref is a loud refusal, never a partial/
// empty arm silently buried in otherwise-good output. Empty `badRef` (2nd of the pair) on success.
//
// Every ref resolves through quality::gitResolveCommitSha, the one resolver a user-supplied revision goes through: a
// ref beginning with '-' never reaches git, and rev-parse's answer counts only when it is a bare object name. The
// second half is not hypothetical here — `rev-parse --verify --quiet '^REF^{commit}'` answers `^<sha>` at rc 0, and
// the raw read this replaced took that as resolved and handed the negation to `git merge-base`, so the verb printed
// an empty ok="0" arm at exit 0 where this refusal belongs (test/mergescoutcheck.sh, the `nonbare` rows).
inline std::pair<std::vector<std::string>, std::string> resolveAllRefs( const std::string& root, const std::vector<std::string_view>& refs )
{
    std::vector<std::string> shas( refs.size() );
    for( std::size_t i = 0; i < refs.size(); ++i )
    {
        if( refs[i] == kWorkingTreeRef )
        {
            return { {}, std::string( refs[i] ) }; // reserved — collides with the implicit arm
        }
        shas[i] = quality::gitResolveCommitSha( root, std::string( refs[i] ) );
        if( shas[i].empty() )
        {
            return { {}, std::string( refs[i] ) };
        }
    }
    return { std::move( shas ), std::string{} };
}

// Merge-base(REF,HEAD) resolution — split out of computeNamedArm (Y1) so computeMergeScout can resolve
// every arm's base sha BEFORE the diff loop starts, letting it register each sha's total memo.get() use
// count with TreeIndexMemo::reserve() up front (see that class's comment).
inline std::string resolveMergeBase( const std::string& root, const std::string& refSha, const std::string& headSha )
{
    return quality::gitOneLine( root, "merge-base " + shSingleQuote( refSha ) + " " + shSingleQuote( headSha ) + " 2>/dev/null" );
}

// One named-REF arm: diff its tree against its (already-resolved) merge-base with HEAD. `ok=false`
// (empty `changed`) when the merge-base was unresolvable (unrelated histories) — a degrade, never a crash.
inline Arm computeNamedArm( std::string_view ref, const std::string& refSha, const std::string& baseSha, TreeIndexMemo& memo )
{
    Arm arm; arm.ref = std::string( ref ); arm.baseSha = baseSha; arm.tipSha = refSha;
    if( arm.baseSha.empty() )
    {
        // unrelated histories / merge-base failed — degrade, never crash: the arm reports ok="0" with an empty changed set
        DISCLOSE( arm, Arm::DisclosureWhy::NoMergeBase, "merge-scout: no merge-base for ref (unrelated history?) — reporting an empty arm" );
        return arm;
    }
    const SymTreeIndex base = memo.get( arm.baseSha );
    const SymTreeIndex tip  = memo.get( refSha );
    if( !base.isIndexed || !tip.isIndexed )
    {
        // an unavailable tree is not an empty one: diffing against it would report every symbol as this arm's work
        DISCLOSE( arm, Arm::DisclosureWhy::TreeUnavailable, "merge-scout: a side's tree could not be materialized or ingested — reporting an empty arm" );
        return arm;
    }
    arm.changed = diffTreeIndex( base, tip );
    return arm;
}

// ── the head-conflict lane (r26): what the LIVE LINE already changed since an arm forked ────────────────

// Keys the live line changed between `baseSha` and HEAD — i.e. work that has already LANDED while this arm
// sat unmerged. Key-sorted (diffTreeIndex's own contract), so the intersection below can binary-search it.
// Empty — and, crucially, costing NO tree at all — when the arm forked off current HEAD (baseSha == headSha,
// the common case) or when its merge-base never resolved.
// `isAvailable` false ⇒ one of the two trees could not be materialized or ingested (SymTreeIndex::isIndexed): the
// keys are then UNKNOWN, and diffing the unavailable side as an empty tree would report every symbol of the other
// as landed work — the same contract computeNamedArm refuses on.
struct HeadChanged
{
    std::vector<std::uint64_t> keys;
    bool                       isAvailable = true;
};

inline HeadChanged headChangedKeysSince( const std::string& baseSha, const std::string& headSha, TreeIndexMemo& memo )
{
    HeadChanged out;
    if( baseSha.empty() || baseSha == headSha )
    {
        return out;
    }

    const SymTreeIndex base = memo.get( baseSha );
    const SymTreeIndex head = memo.get( headSha );
    if( !base.isIndexed || !head.isIndexed )
    {
        out.isAvailable = false;
        return out;
    }
    const std::vector<ChangedSym> headChanged = diffTreeIndex( base, head );
    out.keys.reserve( headChanged.size() );
    for( const ChangedSym& s : headChanged )
    {
        out.keys.push_back( s.key );
    }
    ENSURES( std::is_sorted( out.keys.begin(), out.keys.end() ) );   // diffTreeIndex emits in key order; intersect binary-searches it
    return out;
}

// The arm's own changed symbols that the live line ALSO changed since the arm forked. A subset of
// `changed`, so it stays key-sorted and keeps the arm-side identity spelling.
inline std::vector<ChangedSym> intersectHeadChanged( const std::vector<ChangedSym>& changed, const std::vector<std::uint64_t>& headKeys )
{
    std::vector<ChangedSym> out;
    if( headKeys.empty() )
    {
        return out;
    }

    for( const ChangedSym& s : changed )
    {
        if( rw::sortutil::binarySearch( headKeys.begin(), headKeys.end(), s.key ) )
        {
            out.push_back( s );
        }
    }
    return out;
}

// The lane's plan: merge-base sha -> the live line's changed keys since it, one entry per DISTINCT base that
// is not HEAD's own sha (an arm forked off current HEAD cannot collide with landed work — there is none).
using HeadChangedByBase = gtl::btree_map<std::string, HeadChanged>;

// Which bases the lane will actually diff. Empty on the common "everything forked off current HEAD" shape,
// so that shape pays nothing: no extra tree, no extra diff, no extra memo reservation.
inline HeadChangedByBase planHeadConflictLane( const std::vector<std::string>& baseShas, const std::string& headSha )
{
    HeadChangedByBase plan;
    for( const std::string& baseSha : baseShas )
    {
        if( !baseSha.empty() && baseSha != headSha )
        {
            plan.try_emplace( baseSha );
        }
    }
    return plan;
}

// The arm's head conflicts from the lane's plan: none when its base is HEAD (not in the plan), the intersection when the
// lane ran, and UNKNOWN — disclosed on the arm as head_conflicts_ok="0" — when the lane had no tree to diff.
inline void attachHeadConflicts( Arm& arm, const HeadChangedByBase& plan )
{
    const auto it = plan.find( arm.baseSha );
    if( it == plan.end() )
    {
        return;
    }
    if( !it->second.isAvailable )
    {
        DISCLOSE( arm, Arm::DisclosureWhy::HeadTreeUnavailable, "merge-scout: the base or HEAD tree could not be materialized or ingested — head conflicts unknown for this arm" );
        return;
    }
    arm.headConflicts = intersectHeadChanged( arm.changed, it->second.keys );
}

// Register the lane's future memo.get() calls — one extra use of each side per distinct base — BEFORE any
// tree is materialized, so TreeIndexMemo still frees a tree right after its true LAST consumer (Y1).
inline void reserveHeadConflictLane( const HeadChangedByBase& plan, const std::string& headSha, TreeIndexMemo& memo )
{
    for( const auto& [ baseSha, lane ] : plan )
    {
        (void)lane;
        memo.reserve( baseSha );
        memo.reserve( headSha );
    }
}

// The dirty working tree as an implicit extra arm — base = HEAD directly (a working tree is never
// diverged by commits, so no merge-base call is needed); `workingIng` is the real on-disk tree, the
// CALLER's own crawl (no re-ingest here).
inline Arm computeWorkingTreeArm( const std::string& root, const std::string& headSha, const IngestResult& workingIng, TreeIndexMemo& memo )
{
    Arm arm;
    arm.ref     = kWorkingTreeRef;
    arm.baseSha = headSha;
    const SymTreeIndex head = memo.get( headSha );
    if( !head.isIndexed )
    {
        // an unavailable HEAD tree is not an empty one: diffing against it would report every working-tree symbol as new work
        DISCLOSE( arm, Arm::DisclosureWhy::TreeUnavailable, "merge-scout: HEAD's tree could not be materialized or ingested — reporting an empty working-tree arm" );
        return arm;
    }
    arm.changed = diffTreeIndex( head, buildTreeIndex( workingIng, root ) );
    return arm;
}

// The whole computation. `workingIng` is the CALLER's own already-ingested real working tree (root =
// `root` itself, not a temp copy) — reused directly for the implicit working-tree arm, no re-ingest.
inline ScoutResult computeMergeScout( const std::string& root, std::string_view refsCsv,
                                      const IngestResult& workingIng,
                                      const std::vector<std::string>& excludes, std::size_t maxFileBytes )
{
    ScoutResult result;

    // X9(a) fix: this used to be a soft degrade (ok=true, arms empty → the caller printed an empty
    // <merge-scout arms="0"/> and exited 0) — indistinguishable from "ran clean, no conflicts", and a
    // silent contradiction of the help text's "single-root only" / refusal contract for anything
    // unscoutable. A non-git root (or no HEAD commit) has NOTHING to diff against by construction, same
    // shape as an unresolvable REF — refuse loudly (exit 1) instead of a misleadingly-clean empty answer.
    if( !quality::gitRepoHasHistory( root ) )
    {
        result.ok         = false;
        result.nonGitRoot = true;
        return result;
    }

    const std::vector<std::string_view> refs = splitRefs( refsCsv );
    if( refs.empty() ) { result.ok = false; result.badRef = std::string( refsCsv ); return result; }

    result.headSha = quality::gitHeadSha( root );
    result.atStamp = gitstamp::stampAt( root );   // M10: same anchor as every other repo-reading root, dirty bit included

    auto [ refShas, badRef ] = resolveAllRefs( root, refs );
    if( !badRef.empty() ) { result.ok = false; result.badRef = std::move( badRef ); return result; }

    // Resolve every arm's merge-base FIRST (Y1) — lets us register total planned memo.get() uses per sha
    // (below) before any tree is materialized, so TreeIndexMemo can free a tree right after its LAST
    // consumer instead of holding every arm alive for the whole call.
    std::vector<std::string> baseShas( refs.size() );
    for( std::size_t i = 0; i < refs.size(); ++i )
    {
        baseShas[i] = resolveMergeBase( root, refShas[i], result.headSha );
    }

    const bool dirty = !quality::gitOneLine( root, "status --porcelain --ignore-submodules=dirty 2>/dev/null" ).empty();   // dirty ⇒ the implicit extra arm

    HeadChangedByBase headChangedByBase = planHeadConflictLane( baseShas, result.headSha );

    TreeIndexMemo memo( root, excludes, maxFileBytes );
    for( std::size_t i = 0; i < refs.size(); ++i )
    {
        if( baseShas[i].empty() )
        {
            continue; // unresolvable merge-base — computeNamedArm degrades below without touching the memo
        }
        memo.reserve( baseShas[i] );
        memo.reserve( refShas[i] );
    }
    if( dirty )
    {
        memo.reserve( result.headSha );
    }
    reserveHeadConflictLane( headChangedByBase, result.headSha, memo );

    // The head-conflict diffs run FIRST: their reserves are already counted above, so a base tree they touch
    // stays memoized for the arm loop below instead of being materialized twice.
    for( auto& [ baseSha, lane ] : headChangedByBase )
    {
        lane = headChangedKeysSince( baseSha, result.headSha, memo );
    }

    for( std::size_t i = 0; i < refs.size(); ++i )
    {
        Arm arm = computeNamedArm( refs[i], refShas[i], baseShas[i], memo );
        attachHeadConflicts( arm, headChangedByBase );
        result.arms.push_back( std::move( arm ) );
    }

    if( dirty )
    {
        result.arms.push_back( computeWorkingTreeArm( root, result.headSha, workingIng, memo ) );
    }

    return result;
}

// ── pairwise overlap + landing order ─────────────────────────────────────────────────────────────────

struct RiskPair { ChangedSym a; ChangedSym b; };

struct PairOverlap
{
    std::size_t              a = 0, b = 0;   // indices into ScoutResult::arms
    std::vector<ChangedSym>  conflicts;      // same key changed by both arms
    std::vector<RiskPair>    risks;          // different keys, same file
    std::vector<ContractBreak> contracts;    // the contract lane's rows for this pair, either direction (attachPairContracts)
    bool                     contractsOk = true;   // false ⇒ the lane could not re-read a tree of this pair: contracts unknown
};

// One pair's overlap: every same-key hit (conflict) and every same-file/different-key hit (risk)
// between two arms' changed-symbol lists. Split out of computeOverlaps so the O(arms²) nesting there
// stays two levels deep — this is the (only) O(changed²) level.
inline PairOverlap computeOnePairOverlap( std::size_t a, std::size_t b, const Arm& armA, const Arm& armB )
{
    PairOverlap p; p.a = a; p.b = b;
    for( const ChangedSym& x : armA.changed )
    {
        for( const ChangedSym& y : armB.changed )
        {
            if( x.key == y.key )
            {
                p.conflicts.push_back( x );
            }
            else if( x.file == y.file )
            {
                p.risks.push_back( RiskPair { x, y } );
            }
        }
    }
    return p;
}

inline std::vector<PairOverlap> computeOverlaps( const std::vector<Arm>& arms )
{
    std::vector<PairOverlap> pairs;
    for( std::size_t a = 0; a < arms.size(); ++a )
    {
        for( std::size_t b = a + 1; b < arms.size(); ++b )
        {
            pairs.push_back( computeOnePairOverlap( a, b, arms[a], arms[b] ) );
        }
    }
    return pairs;
}

// Hand the contract lane's rows (ScoutResult::contracts, mergescoutcontract.h) to the pair each belongs to — a row is
// filed under its unordered pair whichever arm moved the contract. A result the lane never ran on has none, and every
// pair then prints and lands exactly as it did before the lane existed.
inline void attachPairContracts( std::vector<PairOverlap>& pairs, const ScoutResult& result )
{
    for( PairOverlap& p : pairs )
    {
        for( const ContractBreak& c : result.contracts )
        {
            if( std::min( c.byArm, c.siteArm ) == p.a && std::max( c.byArm, c.siteArm ) == p.b )
            {
                p.contracts.push_back( c );
            }
        }
        p.contractsOk = std::find( result.contractPairsUnread.begin(), result.contractPairsUnread.end(), std::pair<std::size_t, std::size_t>{ p.a, p.b } )
                     == result.contractPairsUnread.end();
    }
}

// How many not-yet-landed arms moved a contract that arm `i` still calls the old way — pickNextToLand's tie-break
// between equal conflict scores. Landing order cannot remove a contract break (the merged tree is broken until the
// site is refit), but it decides who meets it: with the changing arm landed first, the site arm sees the new contract
// the moment it rebases, in its own build, instead of the changing arm inheriting a caller it never saw.
inline std::size_t contractWaitsOnRemaining( std::size_t i, const std::vector<PairOverlap>& pairs, const std::vector<char>& landed )
{
    std::size_t waits = 0;
    for( const PairOverlap& p : pairs )
    {
        for( const ContractBreak& c : p.contracts )
        {
            waits += ( c.siteArm == i && !landed[ c.byArm ] ) ? 1u : 0u;
        }
    }
    return waits;
}

// True-conflict count between arm `i` and every OTHER not-yet-landed arm — landingOrder's per-candidate
// score. Split out so landingOrder's own greedy loop stays two levels deep.
inline std::size_t conflictScoreAgainstRemaining( std::size_t i, const std::vector<PairOverlap>& pairs, const std::vector<char>& landed )
{
    std::size_t score = 0;
    for( const PairOverlap& p : pairs )
    {
        if( p.conflicts.empty() )
        {
            continue;
        }
        if( p.a == i && !landed[p.b] )
        {
            ++score;
        }
        else if( p.b == i && !landed[p.a] )
        {
            ++score;
        }
    }
    return score;
}

// The not-yet-landed arm with the lowest conflictScoreAgainstRemaining; ties break on the fewest unlanded contracts
// the arm still calls the old way (contractWaitsOnRemaining — zero for every arm when no pair carries a contract row,
// so the order is then exactly what it always was), then on ref name ascending.
inline std::size_t pickNextToLand( const std::vector<Arm>& arms, const std::vector<PairOverlap>& pairs, const std::vector<char>& landed )
{
    std::size_t best = 0, bestScore = std::size_t( -1 ), bestWaits = 0;
    bool haveBest = false;
    for( std::size_t i = 0; i < arms.size(); ++i )
    {
        if( landed[i] )
        {
            continue;
        }
        const std::size_t score = conflictScoreAgainstRemaining( i, pairs, landed );
        const std::size_t waits = contractWaitsOnRemaining( i, pairs, landed );
        if( !haveBest || score < bestScore || ( score == bestScore && ( waits < bestWaits || ( waits == bestWaits && arms[i].ref < arms[best].ref ) ) ) )
        { best = i; bestScore = score; bestWaits = waits; haveBest = true; }
    }
    return best;
}

// Fewest-conflicts-first GREEDY landing order: repeatedly land the not-yet-landed arm with the fewest
// true conflicts against arms still remaining; tie-break by ref name ascending. Deterministic.
//
// §P11.13: an arm with NO divergent work vs its merge-base (changed="0" — already merged, or a ref that
// never forked any real work) has nothing TO land. Pre-marking it "landed" excludes it from every step's
// candidate pool (pickNextToLand skips landed[i]) without perturbing the greedy choice among the arms that
// DO have work — the loop below still runs exactly once per REMAINING arm, same algorithm, smaller input.
inline std::vector<std::size_t> landingOrder( const std::vector<Arm>& arms, const std::vector<PairOverlap>& pairs )
{
    std::vector<char> landed( arms.size(), 0 );
    std::size_t       toLand = 0;
    for( std::size_t i = 0; i < arms.size(); ++i )
    {
        if( arms[i].changed.empty() ) { landed[i] = 1; continue; }   // nothing to land — see writeScoutArm's note=
        ++toLand;
    }
    std::vector<std::size_t> order;
    order.reserve( toLand );
    for( std::size_t step = 0; step < toLand; ++step )
    {
        const std::size_t next = pickNextToLand( arms, pairs, landed );
        landed[next] = 1;
        order.push_back( next );
    }
    return order;
}

// ── XML emission (G4: minified, xmllint-clean; no `\n` outside CDATA) ──────────────────────────────────

// The shared escapeXml-backed closure type these three helpers take, so each stays a small free function
// instead of a nested lambda (which is what pushed writeMergeScout itself over the complexity/LOC bar).
using XmlEscaper = std::function<std::string( std::string_view )>;

// The ONE `<TAG p= id=/>` symbol-row loop every list in this file emits (<sym>, <head-conflict>,
// <conflict>) — three callers, one spelling, so the escape/format contract can never drift between them.
inline void writeSymRows( std::FILE* out, const char* tag, const std::vector<ChangedSym>& syms, const XmlEscaper& ex )
{
    for( const ChangedSym& s : syms )
    {
        // fileLevel rows carry an extra anchoring= attribute (never omitted, never silent — see the
        // FILE-LEVEL FALLBACK header comment): the file had zero real-body symbols, so this row is a
        // whole-file content diff, not a symbol attribution. Ordinary rows are byte-identical to before.
        if( s.fileLevel )
        {
            rw::emitTo( out, "<{} p=\"{}\" id=\"{}\" anchoring=\"file-level\"/>", tag, ex( s.file ).c_str(), ex( s.id ).c_str() );
        }
        else
        {
            rw::emitTo( out, "<{} p=\"{}\" id=\"{}\"/>", tag, ex( s.file ).c_str(), ex( s.id ).c_str() );
        }
    }
}

inline void writeScoutArm( std::FILE* out, const Arm& arm, const XmlEscaper& ex )
{
    // §A10.4: base= is display-only here — 9-hex-char width, matching the at=/head= convention
    // (gitstamp.h) every other sha-bearing attribute in the tool uses. arm.baseSha itself stays full-length
    // (it is still used as a TreeIndexMemo key elsewhere); only the printed attribute is truncated.
    //
    // reason= — present only when ok="0" (absent otherwise, the same convention head_conflicts_ok= and
    // landingplan.h/crossref.h's refs_dropped= already use): the arm's own DisclosureWhy, set on `arm.why` by
    // Arm::disclose() in EVERY build (never only the debug trace disclose() also emits, which NDEBUG strips) —
    // so a Release binary's reader is told WHY, not just THAT, an arm was refused.
    const std::string reasonAttr = arm.ok ? std::string()
        : ( std::string( " reason=\"" ) + ( arm.why == Arm::DisclosureWhy::NoMergeBase ? "no_merge_base" : "tree_unavailable" ) + "\"" );
    rw::emitTo( out, "<arm ref=\"{}\" base=\"{}\" ok=\"{}\"{} changed=\"{}\" head_conflicts=\"{}\"{}>",
                  ex( arm.ref ).c_str(), ex( arm.baseSha.substr( 0, 9 ) ).c_str(), arm.ok ? 1 : 0, reasonAttr.c_str(), arm.changed.size(), arm.headConflicts.size(),
                  arm.headLaneOk ? "" : " head_conflicts_ok=\"0\"" );
    // §P11.13: a changed="0" arm has no divergent work to LAND — it used to get a landing slot anyway
    // (landingOrder() below drops it now, see there), with nothing on this row saying why it's absent from
    // the list an agent would otherwise expect it in. A meaningfully-named child element carrying a `note=`
    // attribute (docdrift.h/gitoracle.h's own convention: note= as an attribute on a named element, not a
    // wrapper tag), listed alongside the other advisory facts (<sym>/<head-conflict>) rather than crowding
    // the fixed header run above. --stray-content is the verb that answers "is this ref stale / already
    // superseded" — this row just points there instead of re-deriving that itself.
    // §L10: <no-work> is a claim about a COMPARISON that ran and found nothing — it must not fire when
    // ok="0", where changed="0" means the comparison never happened at all (no merge-base, unrelated
    // histories). Printing it there read as "compared, nothing divergent" on an arm this verb never
    // compared; DISCLOSE already says so on stderr, but nothing said so in-band before this.
    if( arm.changed.empty() && arm.ok )
    {
        rw::emitRaw( out, "<no-work note=\"no divergent work vs merge-base — see --stray-content\"/>" );
    }
    writeSymRows( out, "sym", arm.changed, ex );

    // r26: the live line changed these too, while this arm sat unmerged — a merge fight no pairwise ARM
    // comparison can see (HEAD is not an arm). Listed after the <sym> rows, never mixed into them.
    writeSymRows( out, "head-conflict", arm.headConflicts, ex );
    rw::emitRaw( out, "</arm>" );
}

inline void writeScoutPair( std::FILE* out, const std::vector<Arm>& arms, const PairOverlap& p, const XmlEscaper& ex )
{
    rw::emitTo( out, "<pair a=\"{}\" b=\"{}\" conflicts=\"{}\" risks=\"{}\"",
                  ex( arms[ p.a ].ref ).c_str(), ex( arms[ p.b ].ref ).c_str(), p.conflicts.size(), p.risks.size() );
    // the contract lane's two attributes are present-only: a pair with no contract row and a readable lane is spelled
    // exactly as before
    if( !p.contracts.empty() )
    {
        rw::emitTo( out, " contracts=\"{}\"", p.contracts.size() );
    }
    if( !p.contractsOk )
    {
        rw::emitRaw( out, " contracts_ok=\"0\"" );
    }
    if( p.conflicts.empty() && p.risks.empty() && p.contracts.empty() ) { rw::emitRaw( out, "/>" ); return; }
    rw::emitRaw( out, ">" );
    writeSymRows( out, "conflict", p.conflicts, ex );
    for( const RiskPair& r : p.risks )
    {
        rw::emitTo( out, "<risk p=\"{}\" a=\"{}\" b=\"{}\"/>", ex( r.a.file ).c_str(), ex( r.a.id ).c_str(), ex( r.b.id ).c_str() );
    }
    for( const ContractBreak& c : p.contracts )
    {
        const std::string ambAttr = c.ambDefs ? ( " amb_defs=\"" + std::to_string( c.ambDefs ) + "\"" ) : std::string();
        rw::emitTo( out, "<contract p=\"{}\" id=\"{}\" by=\"{}\" params_was=\"{}\" params_now=\"{}\" in=\"{}\" site=\"{}:{}\" args=\"{}\"{}/>",
                      ex( c.file ).c_str(), ex( c.id ).c_str(), ex( arms[ c.byArm ].ref ).c_str(), c.paramsWas, c.paramsNow,
                      ex( c.callerId ).c_str(), ex( c.siteFile ).c_str(), c.siteLine, c.args, ambAttr.c_str() );
    }
    rw::emitRaw( out, "</pair>" );
}

inline void writeScoutLanding( std::FILE* out, const std::vector<Arm>& arms, const std::vector<PairOverlap>& pairs, const XmlEscaper& ex )
{
    if( arms.empty() )
    {
        return;
    }
    const std::vector<std::size_t> order = landingOrder( arms, pairs );
    std::string joined;
    for( std::size_t idx = 0; idx < order.size(); ++idx )
    {
        if( idx )
        {
            joined += ',';
        }
        joined += arms[order[idx]].ref;
    }
    // contract_fix= — the arms holding a call site another arm's contract change breaks, in landing order. Present
    // only when a pair carries a contract row: no order removes the break, so the row names who has to refit.
    std::string fixers;
    for( const std::size_t armIndex : order )
    {
        const bool holdsSite = std::any_of( pairs.begin(), pairs.end(), [ & ]( const PairOverlap& p )
                                            { return std::any_of( p.contracts.begin(), p.contracts.end(), [ & ]( const ContractBreak& c ) { return c.siteArm == armIndex; } ); } );
        if( holdsSite )
        {
            fixers += ( fixers.empty() ? "" : "," ) + arms[armIndex].ref;
        }
    }
    const std::string fixAttr = fixers.empty() ? std::string() : ( " contract_fix=\"" + std::string( ex( fixers ) ) + "\"" );
    rw::emitTo( out, "<landing order=\"{}\"{}/>", ex( joined ).c_str(), fixAttr.c_str() );
}

// The full legend's contract clause — appended only to an answer that carries a contract row or a pair the lane could
// not read (present-only: every other answer keeps the bytes it had). No double hyphen (it sits inside an XML comment).
inline constexpr const char* kContractLegendClause =
    " CONTRACT rows (present only when a pair carries one): contracts=N on a <pair> counts its <contract> rows — a break "
    "no same-symbol or same-file check sees, counted by neither conflicts= nor risks=. by= names the arm that moved a "
    "callee's parameter count against its own merge base (p= id= the callee on that arm, params_was= to params_now=); "
    "in= is the symbol the pair's OTHER arm changed whose call at site= (file:line on that arm's tree) passes args= "
    "arguments. A row is a call that is valid on the tree it was written on and that the edit-check arity test proves "
    "incompatible with EVERY definition of the name on the by= arm's tree (a variadic, defaulted or unreadable list "
    "withholds the row). The binding is by NAME, so contracts= is a floor and a row is evidence to open, not proof; "
    "amb_defs=K (absent at 1) says the name has K definition sites the merge would hold (the by= arm's, plus any the "
    "site arm added), none admitting the call. contracts_ok=\"0\" on a pair "
    "means an arm's tree could not be re-read for this check, so its contracts= is unknown, not zero. No landing order "
    "removes a contract break: the merged tree is broken until the site is refit. landing= puts the by= arm ahead of the "
    "arm holding the site when their conflict counts tie (the site arm then meets the new contract when it rebases), and "
    "contract_fix= lists the arms that must refit a call site before or as they land.";

inline void writeMergeScout( std::FILE* out, const ScoutResult& result )
{
    std::vector<char> esc;
    const XmlEscaper ex = [ & ]( std::string_view s ) { return std::string( escapeXml( s, esc ) ); };

    // G4: an XML comment may not contain a double hyphen, so this text names flags and attributes WITHOUT
    // their leading dashes (the same constraint crossref.h's own comments call out). Keep it that way.
    rw::emitTo( out, "<!-- ripwire merge-scout: read-only cross-branch overlap for {} arm(s) — same-symbol change "
                       "on two arms = conflict, same-file/different-symbol = textual risk. landing = "
                       "fewest-conflicts-first greedy (ties: ref name asc). ok=\"1\" on an arm row means the "
                       "comparison actually ran, so changed=/head_conflicts= are real counts and may legitimately "
                       "be zero (a materialized tree holding no supported files, or whose paths were all "
                       "excluded, is still a real empty index, not a refusal); ok=\"0\" means it did not run at "
                       "all, and reason= (present only then) says why: reason=\"no_merge_base\" (no merge base "
                       "with HEAD, e.g. unrelated histories) or reason=\"tree_unavailable\" (a side's tree could "
                       "not be materialized or ingested, a real git-archive/tar failure). Every tree is a git-archive TEMP COPY "
                       "(read-only); the real working tree/refs are never touched. ANCHORING: every arm is diffed "
                       "against its OWN merge base with HEAD (the working tree arm against HEAD itself), never "
                       "against live HEAD — so a file an arm never opened can never appear here just because the "
                       "live line moved. head_conflicts= is the one thing that anchor hides, kept as its own row "
                       "class: symbols this arm changed that the LIVE LINE also changed since the arm forked, a "
                       "merge fight no pairwise ARM comparison can see because HEAD is not an arm; head_conflicts_ok=\"0\" "
                       "(absent otherwise) means that lane could not run for the arm (its base or HEAD tree was unavailable), "
                       "so head_conflicts= there is unknown, not zero. A row carrying "
                       "anchoring=file-level is a whole-file fallback for a file with zero real-body symbols (no "
                       "tree-sitter symbol spans it) — counted and conflict-checked like any other row, just not "
                       "attributed to a symbol inside it. at= is the git commit these numbers were computed at; a "
                       "trailing +shallow means the clone's history is truncated (a depth-limited clone: churn counts only the commits present), and a trailing +dirty means the working tree differed from that commit (head= is the same commit, "
                       "bare sha, kept for compatibility). Below the arms, a <pair a= b=> compares two of them "
                       "pairwise (one row per pair with any overlap at all): conflicts= is the same-symbol-on-both "
                       "count landing= would have to resolve, risks= is the weaker same-file/different-symbol count "
                       "— the two kinds this legend's opening sentence names.{} -->", result.arms.size(),
                       ( result.contracts.empty() && result.contractsKnown ) ? "" : kContractLegendClause );
    // §P8: head= was a FULL 40 here vs 9 hex in <abi>/<stray-content>/<landing-plan>/<history> — one name,
    // two widths. Aligned to the majority; nothing reads this one. (`base=` on the <arm> rows is still full
    // against <stray-content>'s 9-char base= — a second split, documented, not widened into this change.)
    // M10: head= stays exactly as it was (gitstampcheck.sh's existing arms pin the bare-sha spelling
    // elsewhere in this family) — at= is the NEW attribute, carrying the +dirty bit this verb already
    // computes (the `dirty` local above) but never disclosed.
    const std::string atAttrStr = result.atStamp.empty() ? std::string() : ( " at=\"" + result.atStamp + "\"" );
    rw::emitTo( out, "<merge-scout arms=\"{}\" head=\"{:.9}\"{}>", result.arms.size(), ex( result.headSha ).c_str(), atAttrStr.c_str() );

    for( const Arm& arm : result.arms )
    {
        writeScoutArm( out, arm, ex );
    }

    std::vector<PairOverlap> pairs = computeOverlaps( result.arms );
    attachPairContracts( pairs, result );
    for( const PairOverlap& p : pairs )
    {
        writeScoutPair( out, result.arms, p, ex );
    }

    writeScoutLanding( out, result.arms, pairs, ex );

    rw::emitRaw( out, "</merge-scout>" );
}

}}   // namespace rw::mergescout
