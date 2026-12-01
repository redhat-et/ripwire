#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include "infra/sortutil.h"   // sortUnique
#include "infra/os.h"   // rw::os::popen / pclose — the diff name-status walk
#include "gitcmd.h"         // rw::gitCmd — every git child starts with --no-optional-locks -c core.fsmonitor=false
#include <string_view>       // %.*s (precision, pointer) collapses to one view


// prcontext.h — Wave-4 feature: --pr-context[=BASEREF]. The no-LLM review-evidence bundle: for the
// current working-tree diff (default) or a diff vs BASEREF, emit ONE deterministic XML section per
// changed file carrying everything a reviewer (human or agent) needs to reason about the change —
//   • the file's defined symbols
//   • their callers (1-hop in-edges)                    ← reuses the in-edge CSR (like --callers)
//   • the blast radius (transitive reverse reachability) ← reuses transitiveCallers (like --impact/--affected)
//   • the affected TEST files among that blast radius    ← reuses isTestPath (like --affected)
//   • co-change partners not in the diff                 ← reuses cochangePartners (gitmine)
//   • the file's owners                                  ← reuses gitFileAuthors (gitmine)
//
// This header COMPOSES existing analysis; it re-implements none of it. Output is the existing terse-
// attribute XML style, everything through escapeXml, deterministic (sorted paths, symbol id order).
// A non-git dir, git-unavailable, or a clean tree degrades to a single explanatory comment node and
// the caller exits 0. A BASEREF that does not resolve to a commit is the one case that does NOT degrade:
// it REFUSES with exit 1 (PrContextMask::badRef) — both because a silent empty bundle is indistinguishable
// from a clean tree in CI (P2.8), and because the raw token must never reach a git argv at all (P0.1).
//
// The changed-file mask (both the working-tree default and the BASEREF form) is built from
// `git diff --numstat`, NOT `--name-only` (A3-F10): numstat's 0-added/0-deleted rows are content-
// identical entries (pure mode flips, e.g. a chmod) and are excluded from the changed set — a raw
// `--name-only` mask can't tell those apart from a real edit, and a mass chmod (a real incident: 272
// files) turned into a 272-file "evidence bundle" of pure noise. The excluded count is still surfaced,
// as the `skipped_mode_only` attribute on <pr-context>, so the information isn't silently lost.
//
// ── ANCHORING: the BASEREF form is MERGE-BASE anchored, never two-dot (r26 merge-base audit) ─────────────
// The two anchors this verb can pick from, and why only one of them answers a reviewer's question:
//   default (no BASEREF)  `git diff HEAD` — the working tree against ITS OWN parent commit. There is no
//                         anchoring question here at all: HEAD is not a diverged line, it is this work's
//                         own base. Kept exactly as it was.
//   BASEREF form          `git diff merge-base(BASEREF, HEAD)`, NOT `git diff BASEREF`. A plain two-dot
//                         `diff BASEREF` answers "how do these two trees differ TODAY", which is not the
//                         review question ("what did this work change") the moment BASEREF has moved since
//                         this branch forked — exactly the failure abicheck.h §AUTHORSHIP documents for
//                         --abi, and crossref.h §"what stray content means" for --stray-content. Same bug,
//                         third verb. It cuts BOTH ways, and the second cut is the worse one:
//                           phantom  a file only BASEREF touched is content-different from our tree, so
//                                    two-dot lists it — and the bundle spends a full evidence section
//                                    (symbols, callers, blast radius, co-change, owners) on a file this
//                                    work never opened. Measured on a live 36-ref C++ tree: 38 such files.
//                           MISSED   a file BOTH sides changed to the SAME content is invisible to two-dot
//                                    (the trees agree) even though this work really did change it — a
//                                    changed file the reviewer never sees. Same tree: 33 such files.
// The excluded class is COUNTED, never silently filtered: `base_moved=` on the <pr-context> header is the
// number of paths BASEREF changed since the fork that this work did not touch — the same row class --abi
// names head-moved (the OTHER line moved; this work did not author the difference). `anchor=` states which
// anchor was actually used, so an unrelated-history degrade (no merge-base ⇒ two-dot fallback) is legible
// rather than silent.

#include "model.h"
#include "nextverb.h"      // P4 (L7): next= on a windowed pr-context root
#include "pageview.h"     // P4 (L7): pageWindow/pageDisclosure over the changed files
#include "graph.h"
#include "filter.h"             // isTestPath
#include "gitmine.h"            // shSingleQuote, cochangePartners, gitFileAuthors, FileOwnership
#include "quality.h"            // gitOneLine — the SAME one-line git primitive crossref/abicheck/mergescout resolve their merge-base with;
                                // gitResolveCommitSha — the shared resolver BASEREF goes through (P0.1)
#include "serialize.h"          // escapeXml
#include "infra/Diagnostics.h"  // DISCLOSE — the unrelated-history (no merge-base) degrade
#include "gitstamp.h"           // gitstamp::atAttr — the at="<sha>[+dirty]" root anchor
#include "graphlegend.h"        // §H4 §3.4 / V4 MED-3: the shared counts_floor= marker + graph-count legend clauses
#include "compactlegend.h"      // L1 fix round: compactDeliveredEstTokens — trim at the price a compact-posture run delivers
#include "testmap.h"            // §A9.5 / §P11.4: TestRunnerIndex / runAttr — the run= hint on a named test row

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <span>          // std::span — splitDocSections takes any contiguous NodeId range
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// The words of the refusal for a diff git could not read. The likeliest cause is a partial clone: the diff needs a blob the clone does
// not hold, and ripwire never downloads one (gitcmd.h NEVER DOWNLOAD). The user's own `git fetch` or `git diff` does, and then this runs.
inline std::string prContextDiffFailedCause( const std::string& root )
{
    return "could not read the diff in " + root + " (git failed: on a partial clone, --filter=blob:none, the diff needs a blob this clone does not hold and "
           "ripwire does not download one) - refusing rather than print files=\"0\". Run `git diff --stat` in that repository yourself to fetch what it needs, then rerun";
}

// result of a --numstat-based diff mask build: the mask itself, whether git ran cleanly, and how many
// entries were dropped for being content-identical (mode-only flips, e.g. chmod 644→755) — see
// PrContextMask::skippedModeOnly below. A3-F10.
struct PrContextMask
{
    std::vector<char> mask;             // parallel to ing.files
    bool              ok = false;       // false ⇒ git failed, non-git root, or an unresolvable ref (see badRef)
    std::uint32_t     skippedModeOnly = 0;   // entries git reported changed but with 0/0 numstat lines (mode-only)

    // ── anchoring (r26 merge-base audit; see the ANCHORING section of this file's header comment) ────────
    std::string       baseSha;               // merge-base(BASEREF, HEAD) — the anchor actually diffed against.
                                             // Empty for the working-tree default AND for the unrelated-history
                                             // degrade, which `baseAnchored` tells apart.
    bool              baseRefGiven = false;  // true ⇒ the BASEREF form (vs the working-tree default) — the two
                                             // cases `baseAnchored == false` would otherwise conflate
    bool              baseAnchored = false;  // true ⇒ a merge-base was resolved and used (the BASEREF form's
                                             // normal path); false ⇒ working-tree default, or the two-dot fallback
    bool              refHasNoWork = false;  // §A9.2: BASEREF's tip IS the merge-base — the ref has no divergent
                                             // commits of its own, so every row below is HEAD's work. Carried so
                                             // the bundle can SAY so instead of leaving the reader to caption an
                                             // empty-looking ref as "the ref changed nothing".
    std::uint32_t     baseMoved    = 0;      // paths BASEREF changed since the fork that this work never touched —
                                             // the rows base-anchoring EXCLUDES. Counted, never silently filtered
                                             // (the class --abi names head-moved: the other line moved, not us).

    // ── refusal (P0.1 security + P2.8 honesty) ───────────────────────────────────────────────────────────
    bool              diffFailed = false;    // git has history and the ref resolved, but no diff could be read (a partial clone's blob
                                             // ripwire will not download, with no tree-level answer either): REFUSE, never print files="0"
    bool              badRef = false;        // a BASEREF was given, the root HAS git history, and the ref does not
                                             // resolve to a commit. `ok` is false, but this is NOT the non-git
                                             // degrade: the caller must REFUSE with exit 1 and name the ref (the
                                             // same loud refusal every sibling ref-taking verb gives). Kept apart
                                             // from plain `ok=false` because a non-git root must still exit 0.
};

// Resolve the path column of a `git diff --numstat` row to the file's CURRENT (new) on-disk path. Two things
// must happen before it can suffix-match an ingested path (A4-F3 + A4-F13):
//   • A rename row renders as `pre{old => new}post` (common prefix/suffix factored out) or, with nothing in
//     common, the bare form `old => new`. Taken verbatim, that column matches no ingested file, so a
//     renamed+edited file — exactly the change a reviewer most needs — silently vanishes from --pr-context.
//     Resolve to the NEW path: brace form ⇒ prefix + new-mid + suffix; bare form ⇒ the text after " => ".
//   • git C-quotes a path containing a quote/backslash/control byte (even with core.quotepath=false), so
//     unquote first (gitUnquotePath, from gitmine.h) — otherwise such files drop too.
// Deterministic, pure. Non-rename rows pass through unchanged (after unquoting).
inline std::string resolveNumstatPath( std::string col )
{
    col = gitUnquotePath( col );
    const std::size_t arrow = col.find( " => " );
    if( arrow == std::string::npos )
    {
        return col; // not a rename row
    }

    const std::size_t lb = col.rfind( '{', arrow );
    const std::size_t rb = col.find( '}', arrow );
    if( lb != std::string::npos && rb != std::string::npos && lb < arrow && rb > arrow )
    {
        return col.substr( 0, lb ) + col.substr( arrow + 4, rb - ( arrow + 4 ) ) + col.substr( rb + 1 );   // pre{old => new}post
    }
    return col.substr( arrow + 4 );                                 // bare "old => new" → new
}

// git-diff (working tree vs HEAD, or vs a named BASEREF) via `--numstat` rather than `--name-only`: numstat
// gives one line per changed path as "added<TAB>deleted<TAB>path", where a PURE mode flip (content
// identical, e.g. a chmod) reports "0\t0\tpath" — no content hunk at all. Binary files report "-\t-\tpath"
// (added/deleted are meaningless for them) and MUST still count as changed. So: skip only the 0/0 rows,
// keep everything else (including "-"/"-"). A3-F10: --name-only alone can't tell a mode flip from a real
// edit, which turned a 272-file chmod into a 272-file "evidence bundle" of pure noise.
// One such pass, reduced to its changed-path list. Split out (r26) so the base-moved probe below reuses
// this parser VERBATIM instead of growing a second copy of the same tab-splitting loop. `revArgs` is the
// already-shell-quoted revision tail handed to `git diff --numstat` ("HEAD", one sha, or "<sha> <ref>");
// `ok=false` means git failed outright (non-zero exit AND nothing parsed).
struct NumstatDiff
{
    std::vector<std::string> paths;              // one per changed path, rename-resolved to the NEW spelling
    bool                     ok = false;
    std::uint32_t            skippedModeOnly = 0;
};

// One parsed "<added>\t<deleted>\t<path>" row. An empty `path` with isModeOnly=false is a row carrying
// nothing (a blank line); an empty `path` with isModeOnly=true is the 0/0 content-identical case the caller
// must COUNT rather than drop.
struct NumstatRow
{
    std::string path;
    bool        isModeOnly = false;
};

// added/deleted are '-' for a binary file, which MUST still count as changed; an unparseable row degrades
// to "changed" (its raw text) rather than vanishing.
//
// §B13.2 — 0/0 is NOT synonymous with "mode-only". A PURE RENAME (100% similarity) is content-identical too,
// so git reports it with the same two zeros: `0\t0\tsrc/{util.h => renamed.h}`. Classed as mode-only, a
// whole pure-refactor / file-move PR reviewed as an EMPTY bundle — measured on a two-file fixture,
// `--pr-context` gave files="0" skipped_mode_only="2" with zero <file> rows at exit 0, while `--test-gate`
// on the identical tree gave changed="2" impacted="1" untested="1" and exit 4. The only signal a reviewer
// got was an attribute named after file MODES, whose legend example ("e.g. chmod") points away from renames.
// The path column is what separates the two: a rename/copy row carries the " => " marker (brace form or
// bare), a mode flip never does. So a 0/0 row WITH the marker is a changed file at its new spelling —
// resolved exactly like the renamed-and-edited row one line below, which was never in doubt — and only a 0/0
// row WITHOUT it is the content-identical flip that skipped_mode_only counts.
// (Residual, pre-existing and shared with resolveNumstatPath: a file whose own NAME contains " => " reads as
// a rename. Nothing in this parser can tell those apart, and the alternative — dropping the file silently —
// is the defect being fixed.)
inline NumstatRow numstatRowPath( std::string row )
{
    while( !row.empty() && ( row.back() == '\n' || row.back() == '\r' ) )
    {
        row.pop_back();
    }
    if( row.empty() )
    {
        return {};
    }

    const std::size_t t1 = row.find( '\t' );
    const std::size_t t2 = ( t1 == std::string::npos ) ? std::string::npos : row.find( '\t', t1 + 1 );
    if( t1 == std::string::npos || t2 == std::string::npos )
    {
        return NumstatRow { std::move( row ), false };
    }

    const std::string_view added( row.data(), t1 );
    const std::string_view deleted( row.data() + t1 + 1, t2 - t1 - 1 );
    std::string            pathCol = row.substr( t2 + 1 );
    if( added == "0" && deleted == "0" && pathCol.find( " => " ) == std::string::npos )
    {
        return NumstatRow{ std::string{}, true };
    }

    return NumstatRow{ resolveNumstatPath( std::move( pathCol ) ), false };
}

inline void warnNameOnlyStalled( bool timedOut )
{
    if( timedOut )
    {
        rw::emitTo( stderr, "ripwire: git diff --name-only did not finish within the {} s git budget (RIPWIRE_GIT_READ_SECONDS); no changed-file list is "
                            "served\n", gitReadMaxSeconds() );
    }
}

inline bool nameOnlyChangedPaths( const std::string& root, const std::string& revArgs, bool againstWorkingTree, std::vector<std::string>& paths )
{
    // The fallback when `git diff --numstat` failed outright. On a partial clone that is numstat wanting a blob ripwire will not download (gitcmd.h NEVER DOWNLOAD),
    // and "no changed files" would be a confident wrong answer. The tree-level list needs no blob, at the one cost of not telling
    // a mode-only row from a content row, so such a row is listed.
    // `diff <rev>` compares the WORKING TREE, and git reads the base blob of every modified file to check it (a blob the partial clone
    // does not hold: it dies). So a dirty tree's list is two tree-level reads: the work already committed (<rev> against HEAD) and the
    // uncommitted edits (HEAD against the tree, whose blobs a checkout has). `againstWorkingTree` is false for a diff of two commits.
    const std::string listHead = gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root )
                               + " diff --no-ext-diff --no-textconv --ignore-submodules=dirty --no-renames --name-only ";
    // Both reads keep ONE deadline (the READ budget, gitmine.h THE READ BUDGET — not the walk's, which a caller may set to "no limit"
    // for a complete history and must not thereby unbound a diff read): a git that stalls here ends the list as a refusal, never as a partial list.
    const auto            deadline = gitReadDeadline();
    const GitCommandLines listed   = gitCommandLinesBy( listHead + revArgs + ( againstWorkingTree ? " HEAD" : "" ) + " -- 2>/dev/null", deadline );
    if( !listed.isStarted || listed.timedOut || listed.status != 0 )
    {
        warnNameOnlyStalled( listed.timedOut );
        return false;
    }
    paths = listed.lines;
    if( againstWorkingTree )
    {
        const GitCommandLines dirty = gitCommandLinesBy( listHead + "HEAD -- 2>/dev/null", deadline );
        if( !dirty.isStarted || dirty.timedOut || dirty.status != 0 )
        {
            warnNameOnlyStalled( dirty.timedOut );
            paths.clear();
            return false;
        }
        paths.insert( paths.end(), dirty.lines.begin(), dirty.lines.end() );
        rw::sortutil::sortUnique( paths );
    }
    return true;
}

enum class NumstatRead : std::uint8_t { NotStarted, Read, Failed };

// `git diff --numstat` under the read budget: its rows into out.paths/skippedModeOnly. Failed = the caller falls back to the tree-level list
// (git exited non-zero, or the budget ended it; in both no row is kept: a prefix of the rows is not a list).
inline NumstatRead readNumstatRows( const std::string& cmd, NumstatDiff& out )
{
    const GitCommandLines run = gitCommandLinesBy( cmd, gitReadDeadline() );
    if( !run.isStarted )
    {
        return NumstatRead::NotStarted;
    }
    if( run.timedOut )
    {
        rw::emitTo( stderr, "ripwire: git diff --numstat did not finish within the {} s git budget (RIPWIRE_GIT_READ_SECONDS); the changed files are listed from "
                            "--name-only instead\n", gitReadMaxSeconds() );
        return NumstatRead::Failed;
    }
    if( run.status != 0 )
    {
        return NumstatRead::Failed;   // git said it failed: the rows before that are a prefix, never a list (the tree-level list stands in)
    }
    for( const std::string& row : run.lines )
    {
        auto [ path, isModeOnly ] = numstatRowPath( row );
        if( isModeOnly )
        {
            ++out.skippedModeOnly;
        }
        else if( !path.empty() )
        {
            out.paths.push_back( std::move( path ) );
        }
    }
    return NumstatRead::Read;
}

inline NumstatDiff numstatChangedPaths( const std::string& root, const std::string& revArgs, bool againstWorkingTree = false )
{
    NumstatDiff out;

    // P0.1: the trailing `--` closes the argument list — every token before it is a REVISION (and every
    // revision this file builds is a rev-parse-resolved sha, see resolveDiffAnchor), so nothing downstream
    // can be re-read as an option or as an ambiguous pathspec. Belt to the resolver's braces; an empty
    // pathspec list after `--` means "all paths", so the diff itself is unchanged.
    const std::string cmd = gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root ) + " diff --no-ext-diff --no-textconv --ignore-submodules=dirty --numstat "
                          + revArgs + " -- 2>/dev/null";

    // F1 (HISTORY-WALK-HANG): `diff --numstat` reads the blobs of both sides, and on a partial clone git parses every object of the
    // promisor pack before it fails on the first absent one (ClickHouse, 5.2 M objects: past 8 minutes). So it is not started there;
    // the tree-level list is the answer, said once on stderr. A clone that is not partial runs it under the read budget instead, for a
    // git that stalls: a read that outlives the budget is dropped whole (a prefix of the rows is not a list) and the tree-level list stands in.
    const bool partial = gitIsPartialClone( root );
    if( !partial )
    {
        switch( readNumstatRows( cmd, out ) )
        {
            case NumstatRead::NotStarted: return out;
            case NumstatRead::Read: out.ok = true; return out;
            case NumstatRead::Failed: break;
        }
    }
    if( !nameOnlyChangedPaths( root, revArgs, againstWorkingTree, out.paths ) )
    {
        return out;
    }
    if( partial )
    {
        static std::atomic<bool> told{ false };
        if( !told.exchange( true ) )
        {
            rw::emitTo( stderr, "ripwire: this is a partial clone (blobs are fetched on demand and ripwire never downloads them), so the changed files are "
                                "listed from git diff --name-only: a mode-only change is not told from a content change\n" );
        }
    }
    DISCLOSE( Diagnostics::answerUnchanged, "the changed files are listed; a mode-only change is not told from a content change",
              "prcontext: the changed paths come from --name-only (a partial clone, or git diff --numstat failed or stalled)" );
    out.ok = true;
    return out;
}

// Pick the revision this diff is ANCHORED at, and record which anchor was used (r26 merge-base audit — see
// this file's header §ANCHORING for the full reasoning and the measured cost of getting it wrong).
//   baseRef empty  ⇒ "HEAD": the working tree against its own parent. No divergence, no anchoring question.
//   baseRef given  ⇒ merge-base(baseRef, HEAD): what THIS work changed since it forked, not how the two
//                    trees happen to differ today.
// No merge-base (unrelated histories) ⇒ degrade to the two-dot diff against the ref's own RESOLVED tip
// rather than refuse; `baseAnchored` stays false so the emitted anchor= says which view the reader got.
//
// ── P0.1: the ref is RESOLVED before it is ever a git argument (arbitrary-file-overwrite) ────────────────
// The unrelated-history fallback used to hand the RAW user ref back as the revision token. shSingleQuote
// stops SHELL injection, but the token still arrives at git as its own argv entry — and `git diff` honors
// `--output=FILE`, which TRUNCATES and rewrites FILE. A ref beginning with `-` fails merge-base first,
// which is *exactly* what routed it into that fallback: `--pr-context=--output=/etc/x` clobbered a file
// outside the repo and exited 0. So: resolve through quality::gitResolveCommitSha FIRST and diff the sha it
// returns. That is the one resolver a user-supplied revision goes through, and it holds both halves of the
// house rule: a ref beginning with `-` is refused before git is asked at all (a private copy of the probe
// used to live here and handed `rev-parse` `--output=…^{commit}` as its own argv entry, stopped only by git's
// own rejection), and `rev-parse --verify ...^{commit}`'s answer counts only as a bare 40/64-hex object name
// (`^REF` answers `^<sha>` at rc 0) — so "the revision token can never begin with `-`" is proven in ripwire,
// not inherited from git's output format. An unresolvable ref is a REFUSAL (`badRef`), never a fallback — the
// caller exits 1 (P2.8). test/prrefsafecheck.sh proves both halves from the git child's argv, through a PATH shim.
struct DiffAnchor
{
    std::string revArgs;               // the already-shell-quoted revision tail for `git diff --numstat`
    std::string baseSha;               // the resolved merge-base, or "" (default form / unrelated history)
    std::string refSha;                // BASEREF resolved to a commit sha — the ONLY spelling of the ref any git
                                       // call after its own resolve probe is handed (see the base-moved probe below)
    bool        baseRefGiven = false;
    bool        baseAnchored = false;
    bool        refHasNoWork = false;  // §A9.2: merge-base == the ref's own tip ⇒ the ref is an ancestor of HEAD
                                       // and has NO divergent work (what --merge-scout reports as changed="0")
    bool        badRef       = false;  // ref given, root has git history, ref does not resolve ⇒ refuse (exit 1)
    bool        gitUnusable  = false;  // no HEAD at all (non-git root / git unavailable) ⇒ the exit-0 degrade

    // The DISCLOSE sink for the unrelated-history degrade: the diff falls back to two-dot against the resolved tip, and
    // baseAnchored=false is what the root prints as the anchor actually used (anchor="ref-tip-two-dot").
    enum class DisclosureWhy : std::uint8_t
    {
        NoMergeBase,
    };
    void disclose( DisclosureWhy ) noexcept
    {
        baseAnchored = false;
    }
};

inline DiffAnchor resolveDiffAnchor( const std::string& root, std::string_view baseRef )
{
    DiffAnchor out;
    if( baseRef.empty() ) { out.revArgs = "HEAD"; return out; }

    out.baseRefGiven = true;

    // no HEAD at all ⇒ not a git root (or git unavailable). NOT a bad ref: there is no ref to blame, and the
    // caller's contract for that case is the exit-0 explanatory degrade, not a refusal.
    const std::string headSha = quality::gitOneLine( root, "rev-parse --verify --quiet HEAD 2>/dev/null" );
    if( headSha.empty() ) { out.gitUnusable = true; return out; }

    // P0.1 + P2.8: an unresolvable ref REFUSES. It is never handed to `git diff` as a token — and one beginning
    // with `-` is refused inside the resolver, before git is asked to resolve it at all.
    out.refSha = quality::gitResolveCommitSha( root, std::string( baseRef ) );
    if( out.refSha.empty() )
    {
        // No DISCLOSE (F20): the caller REFUSES on badRef, so this stamped a "[math degraded] …"
        // line — the marker of a run that CONTINUED in a reduced mode — immediately ahead of a refusal that
        // continued nothing. The sentence it carried is already the caller's user-facing refusal.
        out.badRef = true;
        return out;
    }

    const std::string base = quality::gitOneLine( root, "merge-base " + shSingleQuote( out.refSha )
                                                        + " " + shSingleQuote( headSha ) + " 2>/dev/null" );
    if( base.empty() )
    {
        DISCLOSE( out, DiffAnchor::DisclosureWhy::NoMergeBase, "pr-context: no merge-base with the base ref (unrelated history?) — falling back to a two-dot diff against its tip" );
        out.revArgs = shSingleQuote( out.refSha );   // the RESOLVED sha, never the raw ref
        return out;
    }

    out.revArgs      = shSingleQuote( base );
    out.baseSha      = base;
    out.baseAnchored = true;
    out.refHasNoWork = ( base == out.refSha );   // §A9.2: the ref IS the fork point — no divergent commits of its own
    return out;
}

// §H6b — the changed-path → ingested-file join used to live HERE, privately, as an anchored pass plus a
// suffix fallback that marked EVERY match. That is the exact shape §H6 removed from gitmine.h, kept alive in
// a third copy because this file resolved its own paths. Both halves were wrong in opposite directions:
//   • the ANCHORED pass only fires when the crawl root IS the repo toplevel — it rebuilds git's spelling as
//     `<root>/<git path>` and nothing else — so running the verb from a SUBDIR fell through to the fallback;
//   • the FALLBACK marked every boundary-suffix match, so a changed root-level `util.cpp` marked every
//     `*/util.cpp` in the tree and the bundle spent a full evidence section on a file the diff never touched.
// And when the fallback found nothing the verb SAID something false. Measured, `src/util.h` edited, from
// `<repo>/src`: `--pr-context` → files="0" + "no changed files in the index (clean tree, or the diff touched
// only non-indexed files)" — while the same tree's already-fixed seam answered correctly from the same cwd
// (`--for` churn="2", `--owners` files="2"). The file IS indexed, as `./util.h`, and it DID change.
//
// So the join is DELETED rather than patched (wave 1's lesson: deleting the guess deletes the class).
// rw::markChangedFilesFromGitPaths derives the git-root→index-root offset once per root and binds each
// changed path to the ONE file whose own derived git spelling it is, or to nothing — which also makes this
// verb inherit gitmine.h's three honest-failure disclosures instead of failing silently. `root` is no longer
// a parameter of the join at all: the offset comes from the ingest, not from the string the user typed.

// `baseRef` empty ⇒ working-tree diff vs HEAD (the --pr-context default); non-empty ⇒ diff vs
// merge-base(baseRef, HEAD), NOT vs baseRef's tip (§ANCHORING). Returns {mask, ok, skippedModeOnly,
// baseSha, baseAnchored, baseMoved}; ok=false ⇒ git failed / bad ref (non-zero exit + no output).
// ok=true + empty mask = no changes.
inline PrContextMask gitDiffChangedMaskNumstat( const std::string& root, const IngestResult& ing,
                                                 std::string_view baseRef,
                                                 std::uint32_t onlyRoot = UINT32_MAX )   // multi-root §5: mark ONLY files of that root
{
    PrContextMask result;
    result.mask.assign( ing.files.size(), 0 );

    // A root git provably cannot see (gitrootfacts.h): the answer every git child below would have reached — the
    // no-history degrade, ok=false and diffFailed=false, baseRefGiven as resolveDiffAnchor sets it — with no child
    // started. An MCP edit builds this mask up to twice; on a non-git root each build started 3 failing children (4 on the
    // root's first sighting).
    if( gitRootProvablyNoRepo( root ) )
    {
        result.baseRefGiven = !baseRef.empty();
        return result;
    }

    // this work's own changed set, anchored per resolveDiffAnchor
    const DiffAnchor anchor = resolveDiffAnchor( root, baseRef );
    result.baseSha      = anchor.baseSha;
    result.baseRefGiven = anchor.baseRefGiven;
    result.baseAnchored = anchor.baseAnchored;
    result.refHasNoWork = anchor.refHasNoWork;
    result.badRef       = anchor.badRef;

    // P0.1: an unresolvable ref never reaches `git diff` — and a root with no git history has nothing to
    // diff either. Both leave `ok` false; `badRef` is what tells the caller to REFUSE rather than degrade.
    if( anchor.badRef || anchor.gitUnusable )
    {
        return result;
    }

    const NumstatDiff mine = numstatChangedPaths( root, anchor.revArgs, true );
    if( !mine.ok )
    {
        // The callers refuse and name the cause: a list that could not be read is not an empty list. Only for a root that HAS a HEAD - a
        // directory that is no repository (or has no commit yet) keeps the exit-0 degrade, whose message is true of it.
        result.diffFailed = !quality::gitOneLine( root, "rev-parse --verify --quiet HEAD 2>/dev/null" ).empty();
        return result;
    }

    const std::vector<std::string>& changed = mine.paths;
    result.skippedModeOnly = mine.skippedModeOnly;
    result.ok              = true;

    // the excluded class, counted not filtered: paths the BASE REF moved since the fork that we never opened.
    // One extra numstat pass (base..baseRef), negligible next to the ingest this bundle already paid for, and
    // it is the only thing that keeps the narrowing auditable instead of silent.
    if( result.baseAnchored )
    {
        // P0.1: the RESOLVED sha, not the raw ref — this probe builds a git argv exactly like the one above.
        const NumstatDiff moved = numstatChangedPaths( root, shSingleQuote( result.baseSha ) + " "
                                                             + shSingleQuote( anchor.refSha ) );
        for( const std::string& p : moved.paths )
        {
            if( std::find( changed.begin(), changed.end(), p ) == changed.end() )
            {
                ++result.baseMoved;
            }
        }
    }

    markChangedFilesFromGitPaths( changed, ing, result.mask, onlyRoot );   // §H6b — the ONE join (gitmine.h)
    return result;
}

// R4 / lever 4: the per-file DETAIL trim ladder for --pr-context under a token budget.
// The bundle's cost is entirely diff-size-driven and was unbounded (26.3K tokens on a 15-file diff; a 213-file
// diff is far worse). Under a budget the graceful move is NOT to drop changed files — a reviewer needs to know
// EVERY file that changed — but to degrade the DEPTH per file, deepest (most nested/expensive) detail first,
// while keeping the cheap structural facts (blast-radius / test / caller / co-change COUNTS + owner flags) for
// ALL files at every level. Each level is a strictly cheaper superset-of-facts of the one below; the emitter
// picks the LEAST-trimmed level whose est_tokens fits, and names what it dropped in truncated=.
//   • listCap fields at 0  ⇒ the container element is emitted with its count attrs but NO child rows.
//   • emitSymbolRows=false ⇒ <changed-symbols count="K"/> (self-closing) — the per-symbol caller anchor is gone.
// Level 0 reproduces the pre-budget output byte-for-byte (caps 20/40/12/12/5, symbol rows on), so a run with
// no budget is unchanged.
struct PrTrim
{
    int         impactCap;        // <impact> child <f> rows (0 = counts only)
    int         testCap;          // <tests> child <test> rows
    int         callerCap;        // per-symbol <caller> children (0 = the <s> row carries only its callers= count)
    bool        emitSymbolRows;   // false ⇒ <changed-symbols count=K/> with no <s> children at all
    int         cochangeCap;      // <cochange> child <partner> rows
    int         ownerCap;         // <owners> child <author> rows
    const char* dropped;          // honest, cumulative summary of what a consumer is NOT seeing at this level
};

// P4 (capture-audit 2026-09-04, lane L7): the bundle is budgeted BY DEFAULT. Lens 8 measured --pr-context=main~1 at
// 659,824 B (~165K tokens, 217 files, 3,590 <s> + 3,367 <caller> rows) with no ceiling in force. The default is
// kPrDefaultBudgetTokens, disclosed as budget_default="1" on the root; --token-budget=N / --max-tokens=N set it
// explicitly. The trim ladder below runs first (detail, never files); when even the structural FLOOR of every
// changed file exceeds the budget, the files themselves — blast-radius order — are windowed: the plain paging quintet
// (shown=/capped=/total=/has_more=/next_offset=/offset=/limit=) on the root and next= pastes the next page (--offset=N / --limit=N are the
// explicit window; --pr-context joined cli.h's paging-honoring set for it).
inline constexpr std::size_t kPrDefaultBudgetTokens = 8000;

struct PrBudget
{
    std::size_t tokens     = 0;       // the ceiling in force (0 = none — only the multi-root sub-bundles ever pass 0)
    bool        isDefault  = false;   // kPrDefaultBudgetTokens applied because the caller named none
    int         pageLimit  = 0;       // --limit=N over the changed files (0 = none)
    int         pageOffset = 0;       // --offset=M over the changed files
    bool        compactLegend = false; // L1 fix round: the run's legend posture is compact — the trim ladder decides on the
                                       // price the compact layer will DELIVER, not the full dialect's (rv-r1-L1 MED-4)
};

inline constexpr PrTrim kPrTrims[] = {
    { 20, 40, 12, true,  12, 5, "none" },                                                        // L0 = pre-budget output (byte-identical)
    {  8, 12,  4, true,   4, 3, "list-caps-reduced" },                                            // L1
    {  4,  6,  0, true,   2, 2, "caller-lists+list-caps-reduced" },                               // L2
    {  2,  3,  0, false,  0, 0, "per-symbol-rows+cochange-list+owner-list-dropped" },             // L3
    {  0,  0,  0, false,  0, 0, "all-nested-lists-dropped(structural-counts-only)" },             // L4 = floor (counts survive for every file)
};

// The document's closing tag — named because est_tokens prices every byte this emitter writes, this one
// included, and because all four root forms end with it.
inline constexpr std::string_view kPrCloseTag = "</pr-context>";

// The <pr-context> header's anchoring attributes (r26), or "" for the working-tree default — which has no
// anchoring question at all and therefore renders a byte-identical header to the pre-r26 output. Two states
// otherwise: anchor="merge-base" (the normal BASEREF path, with the anchor sha and the excluded base-moved
// count) and anchor="ref-tip-two-dot" (no merge-base at all — unrelated history — so the reader is told
// which view they actually got instead of being left to assume).
template< typename Escaper >
inline std::string prAnchorAttr( const PrContextMask& anchor, const Escaper& ex )
{
    if( anchor.baseAnchored )
    {
        return std::string( " anchor=\"merge-base\" base_sha=\"" ) + ex( std::string_view( anchor.baseSha ).substr( 0, 9 ) )
             + "\" base_moved=\"" + std::to_string( anchor.baseMoved ) + "\"";
    }
    if( anchor.baseRefGiven )
    {
        return std::string( " anchor=\"ref-tip-two-dot\" base_moved=\"0\"" );
    }
    return {};
}

// §A9.2 — WHICH SIDE this bundle reviews, stated on the root, always. The BASEREF form's rows are HEAD's
// work since the fork; when the ref carries no divergent commits of its own (its tip IS the merge base —
// the changed="0" --merge-scout reports for it) that is exactly the moment a reader captions the bundle
// backwards, as "the ref's diff". direction= names the side unconditionally so the caption never has to be
// inferred from the presence of rows, and the three values map 1:1 to the three anchors the verb has:
//   worktree-since-head   the working-tree default (no BASEREF) — uncommitted work vs HEAD
//   head-since-fork       the normal BASEREF form — merge-base anchored (see prAnchorAttr's anchor=)
//   head-since-ref-tip    the unrelated-history degrade — no merge base exists, so the ref's tip is the anchor
// The protected anchor=/base_moved= disclosures are untouched: this answers a different question (which
// SIDE), and anchor= answers WHERE the diff is anchored.
inline std::string prDirectionAttr( const PrContextMask& anchor )
{
    if( !anchor.baseRefGiven )
    {
        return " direction=\"worktree-since-head\""; // uncommitted work vs HEAD
    }
    if( !anchor.baseAnchored )
    {
        return " direction=\"head-since-ref-tip\""; // unrelated history: no merge base exists
    }
    return " direction=\"head-since-fork\"";
}

// §B3: the shown=/capped= pair every capped nested list in <file> emits (impact <f>, per-symbol <caller>,
// cochange <partner>, tests <test>, owners <author>) — S = min(total, cap), capped = S < total. cap<=0 (a
// trim level that drops the list entirely, e.g. L2's callerCap=0) naturally yields shown=0, capped=(total
// > 0) — the SAME formula serves both "list present, maybe truncated" and "list dropped entirely", so one
// function replaces five duplicated ternary pairs at the five call sites below.
struct PrShownCap { std::size_t shown; unsigned capped; };
inline PrShownCap prShownCap( std::size_t total, int cap ) noexcept
{
    const std::size_t shown = cap > 0 ? std::min( total, std::size_t( cap ) ) : 0;
    return { shown, shown < total ? 1u : 0u };
}

// The one row that fires exactly when the ref's tip == the merge base. Emitted as an element (not another
// root attribute) because it is a REMARK about the whole bundle, and because the reader it is written for
// is the one who stopped reading at the first screen.
// ── the --max-tokens trim ladder, as its own decision ────────────────────────────────────────────────
// "Pick the LEAST-trimmed level whose estimated tokens fit" is one named choice with one answer, and it was
// spelled inline inside a 274-line emitter. Render each candidate level to a memstream, estimate tokens from
// its byte size at the densest-language rate (kMinBytesPerToken, the same conservative constant --max-tokens
// uses, so the estimate is a real ceiling), and stop at the first fit. If even the FLOOR exceeds the budget,
// keep the floor (files are never dropped) and mark it — an honest "this is as small as it gets and it is
// still over". `truncated` is computed here too, because it is a statement ABOUT the chosen level: "none"
// only when nothing was trimmed, else the cumulative drop summary plus the floor-exceeded note.
struct PrTrimRender
{
    std::string body;
    std::size_t estTokens   = 0;
    std::size_t level       = 0;
    std::string truncated   = "none";
    std::size_t testFiles   = 0;      // E1: test FILES this level's body actually rendered — 0 ⇒ no <test>/<g> row
    bool        rendered    = true;   // false ⇒ the measurement buffer failed; `body` is empty and means nothing
};

// ONE estimator for every --pr-context root, never two counters (serialize.h's standing rule, the one
// attrvocabcheck pins for the map's est_tokens). `price` is writePrContext's prPriceDocument — the WHOLE
// document a level would emit (legend + anchoring note + this root's own start tag + body + closing tag),
// converted at kBytesPerTokenDefault. It is passed in rather than computed here because only the emitter
// knows its envelope; the ladder's job is to choose, not to invent a second rate.
//
// The floor-exceeded suffix feeds back into the price (it lengthens truncated=, hence the root tag), so it
// is applied and RE-PRICED: monotone, since adding bytes to a document already over budget cannot bring it
// under, so one re-price is the fixpoint and the printed number is the document's real price either way.
// One level's body, plus the two facts a caller cannot recover from the bytes: how many test FILES it
// rendered (E1 — the run-hint clause is gated on that count, never on a string match over the body) and
// whether the measurement buffer opened at all. Through infra/emit.h's ONE renderToString seam, so a failure
// is ALERTED rather than returned as an indistinguishable empty body.
template< typename EmitFn >
inline PrTrimRender prRenderLevel( const EmitFn& emitFiles, const PrTrim& trim )
{
    PrTrimRender out;
    const rw::Rendered r = rw::renderToString( [ & ]( std::FILE* ms ) { emitFiles( ms, trim, &out.testFiles ); } );
    out.body     = r.text;
    out.rendered = r.ok;
    if( !r.ok )
    {
        out.testFiles = 0;
    }
    return out;
}

// The two prices of one candidate level (L1 fix round, rv-r1-L1 MED-4): `price` is what the root PRINTS — the emitter's price
// of what it writes, which the compact layer then reprices by its own rule — and `delivered( candidate, windowAttrs )` is
// what the ladder DECIDES on: the same number in the full posture, the compact layer's price of the same document in the
// compact one (writePrContext). Kept apart so the printed number is never moved twice.
template< typename PriceFn, typename DeliveredFn >
struct PrLevelPricing
{
    const PriceFn&     price;
    const DeliveredFn& delivered;
};

template< typename EmitFn, typename Pricing >
inline PrTrimRender pickPrTrimLevel( const EmitFn& emitFiles, std::size_t budgetTokens, const Pricing& pricing,
                                     const std::string& windowAttrs )
{
    const auto& price     = pricing.price;
    const auto& delivered = pricing.delivered;
    constexpr std::size_t nLevels = sizeof( kPrTrims ) / sizeof( kPrTrims[0] );
    PrTrimRender out;
    for( std::size_t li = 0; li < nLevels; ++li )
    {
        const PrTrimRender probe = prRenderLevel( emitFiles, kPrTrims[li] );
        out.body      = probe.body;
        out.testFiles = probe.testFiles;
        out.rendered  = probe.rendered;
        out.level     = li;
        out.truncated = li > 0 ? std::string( kPrTrims[li].dropped ) : std::string( "none" );
        out.estTokens = price( out.body, out.testFiles, li, out.truncated, windowAttrs );
        if( !probe.rendered )
        {
            // THIS LEVEL WAS NOT MEASURED, AND THE DOCUMENT MUST SAY SO. A failed render leaves probe.body
            // EMPTY, the price of an empty body fits any budget, and the ladder therefore breaks here with a
            // root that prints est_tokens = the price of nothing while writePrContext streams the COMPLETE
            // floor level. The bytes are the right answer — cutting rows because a measurement buffer failed
            // would make a cap decide the content, which is the one thing a cap may never do — but the
            // NUMBER is modelled, and until now its only signal was DISCLOSE, which Diagnostics.h
            // compiles to `do {} while (0)` under NDEBUG. So the shipped binary printed a wrong est_tokens
            // with no disclosure at all (review of #214). truncated= is the attribute that already carries
            // exactly this class of fact, so the fact goes there and survives the flavour.
            //
            // Re-priced after the label is appended, for the same reason the budget-floor rung below
            // re-prices: the label lengthens the root tag, so a number printed beside it must include it.
            out.truncated += ";est-unmeasured";
            out.estTokens = price( out.body, out.testFiles, li, out.truncated, windowAttrs );
        }
        if( delivered( out, windowAttrs ) <= budgetTokens )
        {
            break;
        }
        if( li + 1 == nLevels )
        {
            out.truncated += ";budget-floor-exceeded";   // even the floor render is over budget
            out.estTokens = price( out.body, out.testFiles, li, out.truncated, windowAttrs );
        }
    }
    return out;
}

// The budgeted root's site-specific attribute tail (the no-budget sub-bundle form builds its own — it has no
// budget to report). F4 gave the EMPTY-DIFF root this same tail; see prEmptyRootTail below.
inline std::string prBudgetTail( std::size_t changedFiles, std::uint32_t skippedModeOnly, std::size_t budgetTokens,
                                 const PrTrimRender& chosen, const std::string& truncatedEscaped )
{
    // 320, not 256: test/fixedbufsweep.sh measured this buffer's worst case at 248 B of 256 — SEVEN bytes of
    // margin — and warned that "one more attribute crosses it". ';est-unmeasured' is 15 more and CAN ride
    // beside ';budget-floor-exceeded' (a small --max-tokens puts even the empty-body envelope over budget),
    // so the worst case is 88 lit + 90 digits + 85 label = 263 B. formatTo is not what was saving it: it
    // truncates SILENTLY and its return is not read here, so an overrun would have dropped the closing quote
    // of truncated=" and shipped a malformed root — a G4 breach with no diagnostic. The sweep's row moves in
    // the same commit with the recomputed number.
    char tail[ 320 ];
    rw::formatTo( tail, sizeof( tail ), " files=\"{}\" skipped_mode_only=\"{}\" budget_tokens=\"{}\" est_tokens=\"{}\" trim_level=\"{}\" truncated=\"{}\"",
                   changedFiles, skippedModeOnly, budgetTokens, chosen.estTokens, chosen.level, truncatedEscaped.c_str() );
    return tail;
}

// F4 (terminality round A 2026-09-05) — the EMPTY-DIFF root's tail, which is the budgeted root's tail.
//
// This root used to be built inline from two attributes, so a clean tree was the ONE --pr-context answer with
// no budget_tokens=, est_tokens=, trim_level= or truncated=: the ledger every other root carries, missing in
// exactly the case a caller cannot tell apart from a crash, and against prRootOpenText's own rule that the
// three forms must not drift on which disclosures they carry. Nothing was cut here, so it reports
// trim_level="0" truncated="none" — and it PRICES the document it actually emits through the ladder's own
// estimator (the caller's prPriceDocument) rather than declaring a number, because a document that ships a legend does not
// cost nothing.
// The bundle's reader-facing legend. R2/N4 (V1, wave-1 verifier, 2026-09-05): BUILT and returned rather
// than streamed, because est_tokens prices the WHOLE document writePrContext writes and on a clean tree
// this comment IS ~91% of that document. Same bytes in the same order; they are simply measured before
// they are written, the way every other priced root measures itself (serialize.h §H7). File scope, beside
// kPrEmptyDiffBody, so the emitter reads as the decisions it makes rather than as the prose it ships.
// E1 (2026-09-12): `withRunClause` splices testmap.h's run=/run_unknown=/<g> clause. The clause is a rule about
// rows, so it rides only a document whose chosen body renders a <test>/<g> row — decided by the COUNT that
// body's own emitter reported (PrTrimRender::testFiles), never by a search of the rendered bytes. The writer
// builds both forms, the pricer charges runClauseBytes per candidate level from that level's own body, and the
// form matching the chosen body is written — after the choice, since the legend precedes the root in the
// stream but not in the decision. A corpus-level predicate ("the corpus holds a test file") over-approximated
// (CodeRabbit on #214): a test elsewhere in the corpus, or a testCap=0 level, bought the clause for a document
// with no row. Measured on test/defaultceilingcheck.sh's 120-file, no-test fixture: unconditional, 7,989 ->
// 8,025 tokens, over the 8,000 default budget; gated, 7,989.
// Review of #214: the est-unmeasured label's definition, and the ONE wording that defines it — the legend
// clause for the disclosure that replaces an alert the release build compiles out.
//
// CHARGED LIKE kRunHintLegendClause, AND FOR THE SAME REASON. This is a rule about a label, so it rides only
// a document whose chosen level actually carries that label — decided by the FACT the ladder recorded
// (PrTrimRender::rendered), never by a search of the rendered bytes. Unconditional, it cost the
// test/defaultceilingcheck.sh fixture its whole remaining headroom: that 120-file tree prices at 7,989 of
// the 8,000 default (11 tokens spare, as E1 measured when it gated the run clause for the same reason) and
// went to 8,037 — over budget, on a document with nothing unmeasured about it. Gated, it is 0 B there and
// the pricer charges it exactly on the level that states it, so the priced and the delivered legend cannot
// disagree. Defined-wherever-emitted is the rule prbudgetcheck (#10) already holds budget-floor-exceeded to;
// test/prcontextcheck.sh (F6) holds this one to it.
inline constexpr std::string_view kPrEstUnmeasuredLegendClause =
    "truncated= carrying est-unmeasured means the chosen level could not be MEASURED (its measurement buffer, or the copy out of it, failed), so est_tokens= is a MODELLED "
    "number and not this document's own price — recounting the delivered bytes will NOT reproduce it. The BYTES are unaffected: the complete untrimmed level is served, "
    "because a failed measurement may not decide what the answer contains. ";

// The two CONDITIONAL clauses of this legend, named instead of passed as a pair of bare bools: the call site
// `prLegendText( escBase, unindexed, true, false )` says nothing about which clause is which, and the two are
// decided by different facts — the chosen body's test-row COUNT, and whether that body could be measured at
// all. Both are gated for the same measured reason (see kPrEstUnmeasuredLegendClause): a clause that states a
// rule about something this document does not contain is bytes every reader pays for and no reader needs.
// MERGE of #214 and #219, and the third field is why this is a union and not a choice. #214 replaced two
// bare bools with this struct; #219 (A3) had made the run clause's ROOT-RELATIVE sentence conditional, so the
// clause is no longer the constant kRunHintLegendClause but whatever testmap.h's runHintClauseIfRows returns
// for this run. Taking either side whole drops the other's fact: main's spelling loses the root sentence,
// ours loses the est-unmeasured clause. `rootRelativeRuns` is not a third GATE — it selects which run clause
// is spliced once runHint has already decided that one is — and it answers to the SAME predicate that spells
// run= itself (testmap.h runsAreRootRelative), so the sentence and the spelling still cannot disagree.
struct PrLegendClauses
{
    bool runHint          = false;   // M21(b)/E1: testmap.h's run=/run_unknown=/<g> rule — rides a rows-bearing body
    bool estUnmeasured    = false;   // review of #214: the est-unmeasured label's definition — rides a document carrying the label
    bool rootRelativeRuns = false;   // A3 / review of #219: the run clause's root-relative SENTENCE — one declared root, or the command stays absolute
};

inline std::string prLegendText( const std::string& baseEscaped, rw::GaugeClauses hasUnindexed, const PrLegendClauses& clauses )
{
    return std::string(
                 "<!-- ripwire pr-context: no-LLM review-evidence bundle per changed file — defined symbols, their callers, blast radius (transitive dependents), affected tests, co-change partners not in the diff, and owners. "
                 "base=" ) + baseEscaped + ". skipped_mode_only=diffs that changed a file's MODE and nothing else (e.g. chmod) excluded from the changed set; a pure RENAME is content-identical too but is NOT excluded — it is a changed file, listed at its new path. files= means two different things by DEPTH here and is deliberately not renamed (15 consumers read the root one): "
                 "on the ROOT it is the CHANGED file count; on each <impact/> child it is the distinct files dependents= reaches (changed + non-changed), so dependents=\"0\" implies files=\"0\" and vice versa — never an "
                 "impossible-looking dependents>0/files=0. files_other= on the same <impact/> is the non-changed subset (a changed file's dependents inside OTHER changed files have no <f> row of their own — they are already shown "
                 "as their own <file> section); it is NOT the <f> row count — see the row-cap sentence below. Files are ordered by BLAST RADIUS (transitive dependents descending, path breaking ties), not alphabetically. "
                 "sections= on changed-symbols counts a doc file's headings, collapsed into that number instead of one callers-zero row each; count= still counts every INDEXED symbol, sections included, so count minus sections is the number of rows that follow. "
                 "Every nested list below is a TOP-N subset of its element's own total, fixed per element (impact <f> at 20, per-symbol <caller> at 12, cochange <partner> at 12, tests <test> at 40, owners <author> at 5 — the L0 defaults; "
                 "&lt;cochange window= commits=&gt;: the git window the partners were mined in (a DEFAULT window is measured back from HEAD's own committer date and says so: 18mo@HEAD) and how many commits it contained — commits=0 means the window could not look, which is not the same fact as no partners. "
                 "max-tokens only lowers these further via the trim ladder, nothing raises them past L0): each capped element carries its own shown=/capped= pair so the cut is never silent — for the untrimmed list use impact=SYM/callers=SYM "
                 "(blast radius/callers), affected=FILE or situ (tests), cochange (partners), or owners (authors) instead. direction= names which SIDE this bundle reviews (worktree-since-head, head-since-fork, head-since-ref-tip); "
                 "a no-ref-work row says the base ref's tip IS the merge base, i.e. it carries no divergent work of its own. deterministic. "
                 // P4 (L7): the default budget and the file window, defined where the reader meets them
                 "BUDGET: the bundle is budgeted by default — budget_tokens= is the ceiling in force (8000 unless token-budget/max-tokens set it; "
                 "budget_default=1 says the default applied); est_tokens= prices the WHOLE document this bundle emits, this legend included, at the map's markup rate of 2.50 bytes per token, "
                 "and IS the number the ladder fits, so recounting the delivered bytes reproduces it; trim_level=/truncated= what the ladder dropped. When even the "
                 "structural floor of every changed file exceeds it, the FILES are windowed in blast-radius order: shown= of files=, "
                 "capped=1 with total=/has_more=/next_offset=/offset=/limit= (limit=0 = the default window), and next= is the one pasteable "
                 "follow-up (the next page). truncated= carrying budget-floor-exceeded means the smallest document this bundle can render is "
                 "STILL over budget_tokens= — including on a clean tree, whose whole document is this legend and has no ladder to descend; "
                 "est_tokens= is then the honest ceiling, never a silent overshoot. "
                 // §H4 §3.4 / V4 MED-3: the SEVENTH graph-count surface. Every per-symbol callers= here is read
                 // from the in-edge CSR --callers reads, and <impact dependents=> is the same transitive reach
                 // --impact reports, so the same floor applies to hundreds of attributes in this one document.
                 // The shared constants, never a pr-context wording — that is the §B4 echo-site rule.
                 + rw::graphCountDisclosure( hasUnindexed )
                 // Rows-gated through testmap.h's OWN seam rather than its bare constant: runHintClauseIfRows is
                 // what appends the root-relative sentence, so #219's A3 fix survives #214's struct.
                 + rw::runHintClauseIfRows( clauses.runHint ? 1 : 0, clauses.rootRelativeRuns )
                 + std::string( clauses.estUnmeasured ? kPrEstUnmeasuredLegendClause : std::string_view() )   // review of #214: the est-unmeasured label's definition — label-gated, same reason
                 + "-->";
}

inline constexpr std::string_view kPrEmptyDiffBody =
    "<!-- no changed files in the index (clean tree, or the diff touched only non-indexed files) -->";

inline std::string prEmptyRootTail( std::uint32_t skippedModeOnly, std::size_t budgetTokens, bool isDefaultBudget,
                                    std::size_t estTokens, const std::string& truncated )
{
    PrTrimRender empty;                                        // level 0: this root has no ladder, so nothing was cut
    empty.estTokens = estTokens;                               // R2: the caller's prPriceDocument, never a second formula
    empty.truncated = truncated;                               // R2 (V3): "none", or the floor label when the price is over
    return prBudgetTail( 0, skippedModeOnly, budgetTokens, empty, empty.truncated )
           + ( isDefaultBudget ? " budget_default=\"1\"" : "" );
}

// R2 (V3, wave-2 verifier, 2026-09-05) — the empty-diff root's PRICE and its truncated=, decided together
// because the second changes the first.
//
// V1 made est_tokens price this document exactly, and that is what made the gap legible: the number is now
// true, it is visibly LARGER than the ceiling a caller stated, and the root said truncated="none".
// `--pr-context --max-tokens=500` on a clean tree answered est_tokens="2002" trim_level="0"
// truncated="none" — a silent 4x overshoot, on the one root that has no ladder to descend, because its
// whole document is the legend. The NON-empty root labels the identical condition at pickPrTrimLevel's last
// rung, so the vocabulary already existed; this root simply never reached it. Same rule V2 closed on --for.
//
// Level 0 IS the floor here, so the label is applied and the document RE-PRICED once — pickPrTrimLevel's own
// reason: the suffix lengthens truncated=, hence the root tag, and a document already over budget cannot
// come back under by growing, so one pass is the fixpoint and the printed est_tokens is the delivered
// document's real price either way. budgetTokens == 0 is UNLIMITED (see writePrContext), and no ceiling can
// be exceeded against it. `price` is the caller's prPriceDocument closure — never a second formula.
template< typename PriceFn >
inline std::pair<std::size_t, std::string> prEmptyRootPrice( const PriceFn& price, std::size_t budgetTokens )
{
    const std::size_t plain = price( kPrEmptyDiffBody, 0, 0, std::string( "none" ), std::string() );
    if( budgetTokens == 0 || plain <= budgetTokens )
    {
        return { plain, std::string( "none" ) };
    }
    const std::string labelled( "budget-floor-exceeded" );
    return { price( kPrEmptyDiffBody, 0, 0, labelled, std::string() ), labelled };
}

// Open the <pr-context> root: the attributes EVERY form shares, this site's own tail, and the one remark row
// that may follow the opening tag. Three call sites (empty diff / plain / budgeted) which must not drift on
// which disclosures they carry — direction= and the no-ref-work row are exactly the kind of attribute that
// otherwise lands on two of three. G4: attribute text may not contain a double hyphen, so the note names
// the sibling verbs without their leading dashes.
// R2/N4: returns the bytes instead of writing them — the caller writes them unchanged, and prices them.
inline std::string prRootOpenText( const Graph& g, const std::string& sharedAttrs, const std::string& tailAttrs,
                                   const PrContextMask& anchor, const std::string& baseLabelEscaped )
{
    // §H4 §3.4 / V4 MED-3: the marker rides here, on the ONE root emitter all three forms (empty diff /
    // plain / budgeted) share — which is exactly the drift this helper exists to prevent, and the reason it
    // is appended LAST, past every caller-supplied tail attribute (same placement rule as gitstamp::atAttr).
    std::string text = "<pr-context" + sharedAttrs + tailAttrs + rw::graphCountFloorAttrXml( g ) + ">";   // M15: gauge + marker
    if( !anchor.refHasNoWork )
    {
        return text;
    }
    text += "<no-ref-work note=\"" + baseLabelEscaped
            + " tip == merge-base, so that ref has no divergent work of its own; this "
              "bundle is HEAD's work since the fork. For the ref's OWN diff see merge-scout or stray-content\"/>";
    return text;
}

// R2/N4 (V1, wave-1 verifier, 2026-09-05) — everything the PRICE of a --pr-context document depends on
// except the two things that vary per candidate: the body and the trim level. Held as one value so the
// price is a named file-scope decision beside prBudgetTail/prEmptyRootTail rather than 30 lines of closure
// inside a 400-line emitter. The pointers are non-owning views of writePrContext's own locals; the value
// never outlives the call that builds it.
struct PrPriceCtx
{
    const Graph*         g               = nullptr;
    const std::string*   sharedAttrs     = nullptr;
    const PrContextMask* anchor          = nullptr;
    const std::string*   baseEscaped     = nullptr;
    const std::string*   atAttrs         = nullptr;   // gitstamp::atAttr, appended past every tail attribute
    std::size_t          envelopeBytes   = 0;         // legend (WITHOUT the run clause) + anchoring note + closing tag (never the root tag)
    std::size_t          runClauseBytes  = 0;         // E1: testmap.h's run=/run_unknown=/<g> clause, charged only for a body that renders a test row
    std::size_t          estUnmeasuredClauseBytes = 0;   // review of #214: the est-unmeasured clause, charged only for a level that could not be measured
    std::size_t          changedFiles    = 0;
    std::uint32_t        skippedModeOnly = 0;
    std::size_t          budgetTokens    = 0;
    bool                 isDefaultBudget = false;
};

// THE price of a --pr-context document, and the ONE number its budget decision reads.
//
// The pre-V1 estimator modelled the BODY plus a fixed 560-byte kPrHeaderOverheadBytes at kMinBytesPerToken,
// which left the ~4.6 KB legend — the whole document on a clean tree — outside both terms: the empty-diff
// root priced 4,808 delivered bytes at est_tokens="278", 7.3x under, printed beside a budget_tokens="8000"
// a caller reads it against; the budgeted root was 1.30x under from the same constant. This MEASURES the
// bytes that are actually written (envelope + this root's own start tag + body) and converts them at the
// tool's ONE markup rate through tokensForEmittedBytes — the same conversion pricedRootAttr applies for
// --for, --pack-task, --handoff and MCP for — so recounting the delivered bytes reproduces the number, and
// the legend's definition of est_tokens is true of every root that carries it.
//
// The attribute is part of the document it prices, so its own digits are converged in ≤4 passes exactly as
// pricedRootAttr converges them.
// E1 (review of #214): the run clause is charged for a level exactly when that level's body RENDERED a test
// row, and the count comes from the emitter that wrote it (PrTrimRender::testFiles), never from a string
// match over the rendered bytes — a body can carry the literal text of a tag inside CDATA or an attribute,
// and a predicate that greps for one is answering a different question than the emitter did. The pricer and
// the writer read the SAME count, so the priced legend and the delivered legend cannot disagree.
inline std::size_t prPriceDocument( const PrPriceCtx& c, std::string_view body, std::size_t testFiles, std::size_t level,
                                    const std::string& truncatedEscaped, const std::string& windowAttrs )
{
    // Review of #214: the est-unmeasured clause is charged off the LABEL this document will print, read from
    // the truncated= value the caller already hands in — not off a parallel boolean beside it. The label is
    // the fact (pickPrTrimLevel appends it from PrTrimRender::rendered before it prices, wherever it prices),
    // so charging on its presence makes the priced legend and the delivered legend impossible to disagree:
    // one condition decides both. This is NOT the E1 objection to grepping rendered bytes — truncated= is the
    // ladder's own decision string, never emitter output, and the vocabulary that may appear in it is a
    // closed const table plus these two labels.
    const bool        unmeasured = truncatedEscaped.find( "est-unmeasured" ) != std::string::npos;
    const std::size_t bodyBytes  = body.size() + ( testFiles > 0 ? c.runClauseBytes : 0 )                     // E1: the clause rides only a rows-bearing document
                                   + ( unmeasured ? c.estUnmeasuredClauseBytes : 0 );                          // review of #214: and this one only a level that was not measured
    std::size_t       est       = 0;
    for( int pass = 0; pass < 4; ++pass )
    {
        PrTrimRender probe;
        probe.estTokens        = est;
        probe.level            = level;
        const std::string tail = prBudgetTail( c.changedFiles, c.skippedModeOnly, c.budgetTokens, probe, truncatedEscaped )
                                 + ( c.isDefaultBudget ? " budget_default=\"1\"" : "" ) + windowAttrs + *c.atAttrs;
        const std::size_t next = rw::tokensForEmittedBytes(
            c.envelopeBytes + prRootOpenText( *c.g, *c.sharedAttrs, tail, *c.anchor, *c.baseEscaped ).size() + bodyBytes,
            rw::kBytesPerTokenDefault );
        if( next == est )
        {
            break;
        }
        est = next;
    }
    return est;
}

// The reader-facing explanation of the anchoring attributes, emitted only when there ARE any (so the
// working-tree default's document is unchanged). G4: an XML comment may not contain a double hyphen, so
// this text names flags and attribute values WITHOUT their leading dashes — the same constraint crossref.h's
// own comments call out. Keep it that way when editing.
// R2/N4: returns the bytes instead of writing them, for the same reason prRootOpenText does — this note is
// part of the document est_tokens prices, and "" (no base ref) is the working-tree default's byte-identical
// no-op.
inline std::string prAnchorNoteText( const std::string& anchorAttr )
{
    if( anchorAttr.empty() )
    {
        return {};
    }

    return "<!-- anchoring: a base ref was given, so this diff is anchored at merge base(BASEREF, HEAD), "
                       "NOT at the ref's tip — the bundle is what THIS work changed since it forked, not how the two "
                       "trees differ today. base_moved= counts paths the BASE REF moved since the fork that this work "
                       "never touched (excluded here, and the same row class the abi verb names head moved: the other "
                       // §L10b: the real attribute value is \"ref-tip-two-dot\" (a hyphenated word, spelled that way
                       // at every OTHER site: cli.h, prcontext.h's own anchorAttr builder below). This comment used
                       // spaces instead, on the mistaken belief that a hyphen was unsafe inside an XML comment (G4
                       // bans the literal TWO-DASH run "--", never a lone "-" — "ref-tip-two-dot" has none), so the
                       // legend named a string the document never emits. Spelled to match.
                       "line moved, we did not author it). anchor=\"ref-tip-two-dot\" instead means there was no merge "
                       "base at all (unrelated history) and the two dot view is what you are reading. -->";
}

// §P11.7 — the FLAGSHIP review bundle led with its least reviewable file. Sections were emitted in path
// order, so on ripwire's own tree `CHANGELOG.md` came first and spent the reader's whole first screen on 31
// markdown headings rendered as callers="0" symbol rows, with the files something actually depends on below
// the fold. Re-key on the blast radius: transitive-dependent count DESC, path ASC to break ties, so the
// order is still a total, deterministic function of the corpus. Nothing is added or dropped — the same
// <file> sections in a different sequence, which is what a reviewer's scan order is for.
//
// The ordering is decided HERE, once, and not inside the per-file emitter: the budget path re-runs that
// emitter at several trim levels to measure, so deciding there would let a --max-tokens value reorder the
// bundle. The extra transitiveCallers pass is the deliberate price of that.
inline void orderChangedFilesByImpact( std::vector<std::uint32_t>& changed, const IngestResult& ing, const Graph& g,
                                       const SymbolsByFile& symsByFile )
{
    std::vector<std::size_t> dependentsByFile( ing.files.size(), 0 );
    for( std::uint32_t f : changed )
    {
        dependentsByFile[f] = transitiveCallers( g, symsByFile[f] ).size();
    }
    orderIdsByKeyDescPathAsc( changed, dependentsByFile, ing.files );
}

// §P11.7 — a doc file's HEADINGS are not review evidence. A changed markdown file emitted one
// <s t="sec" callers="0"/> row per heading (31 of them for CHANGELOG.md), which is a table of contents
// wearing a symbol row's clothes: a section has no callers by construction, so every one of those rows
// carried the same zero. They collapse into a single sections= count on the enclosing element — the fact a
// reviewer can use ("this doc changed, N sections in it") without the rows that cannot say anything more.
//
// Returns { the rendered ATTRIBUTE, the symbols that still get a ROW }. The attribute is empty when the file
// has no section symbols at all, which is what keeps every code file's output byte-identical to before, and
// the row list is then the caller's whole list unchanged. count= on the element is untouched and still counts
// EVERY symbol, so count minus sections is exactly the number of rows that follow.
//
// Returning the filtered list rather than leaving the caller to skip sections mid-loop is deliberate: that
// skip would be an `if` four levels deep inside the per-file emitter lambda, and the split reads as what it
// is — this file's symbols are two different kinds of thing.
inline std::pair<std::string, std::vector<NodeId>> splitDocSections( const IngestResult& ing, std::span<const NodeId> fileSyms )
{
    std::size_t         sectionCount = 0;
    std::vector<NodeId> rowSyms;
    rowSyms.reserve( fileSyms.size() );
    for( NodeId s : fileSyms )
    {
        if( ing.symbols[s].kind == SymKind::Section )
        {
            ++sectionCount;
        }
        else
        {
            rowSyms.push_back( s );
        }
    }
    if( sectionCount == 0 )
    {
        return { std::string(), std::move( rowSyms ) };
    }
    return { std::string( " sections=\"" ) + std::to_string( sectionCount ) + "\"", std::move( rowSyms ) };
}

// Emit the full --pr-context bundle. `changedFile` is the diff mask (parallel to ing.files). `baseLabel`
// is a human label for the diff base ("working-tree" or the ref name), for the header attribute only.
// `skippedModeOnly` is the count of content-identical entries (mode-only flips) the mask builder dropped
// (A3-F10) — surfaced as an attribute so that information isn't silently lost even though those files
// never reach the per-file loop below. `budgetTokens` (0 = UNLIMITED, the default → byte-identical to the
// pre-budget output) caps the emitted est_tokens: the bundle degrades DEPTH-first per the trim ladder above,
// keeping every changed file present structurally. Deterministic: files emitted in path order; per-file
// symbols in id order; every list independently sorted; the chosen trim level is a pure function of the
// rendered byte size. Returns 0 always (a review evidence bundle never fails the pipeline).
// Multi-root: `onlyRoot` (!= UINT32_MAX) isolates the git signals (co-change, owners)
// to that one repo's files — the changed-file mask is already per-root (built with the same onlyRoot), and the
// blast radius/tests/callers deliberately run on the WHOLE merged graph so cross-root evidence edges appear.
// `rootLabel` (non-empty) adds a `root="..."` attribute to the <pr-context> header so a per-root section in a
// <pr-context-workspace> wrapper self-identifies. Both default to the single-root sentinels, so a single-root
// call is BYTE-IDENTICAL to before (rootLabel empty ⇒ no attribute; onlyRoot=UINT32_MAX ⇒ mine all files).
// `anchor` (r26): the mask builder's PrContextMask, forwarded so the header can state which anchor the diff
// actually used and how many base-moved paths that excluded. A default-constructed value (baseAnchored
// false, baseMoved 0) means the working-tree default and emits NO extra attribute — so an unchanged caller
// still renders byte-identically.
inline int writePrContext( std::FILE* out, const std::string& root, const IngestResult& ing, const Graph& g,
                           const std::vector<char>& changedFile, std::string_view baseLabel,
                           std::uint32_t skippedModeOnly = 0, const PrBudget& budget = PrBudget{},
                           std::uint32_t onlyRoot = UINT32_MAX, std::string_view rootLabel = std::string_view(),
                           const PrContextMask& anchor = PrContextMask{} )
{
    const std::size_t budgetTokens = budget.tokens;
    const std::uint32_t F = std::uint32_t( ing.files.size() );
    const std::uint32_t N = std::uint32_t( ing.symbols.size() );

    std::vector<char> esc;
    const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };

    // multi-root §7: ` root="<label>"` on the header, or "" for a single-root run (⇒ byte-identical header).
    // R-E (2026-08-17 harvest): a single-root run now carries its OWN root= — the crawl root every <file p=…>/
    // <f p=…>/<caller p=…>/<partner p=…> below is RELATIVE to, same attribute name/shape --grep uses — instead
    // of the ` root="<label>"` multi-root spells, which is a DIFFERENT fact (a workspace label, not a path).
    const bool         prSingleRoot = ing.realPaths.empty();
    const std::string  prRootPrefix = prSingleRoot ? rw::sarif::rootPrefixOf( root ) : std::string();
    const std::string  rootAttr     = !rootLabel.empty() ? ( std::string( " root=\"" ) + ex( rootLabel ) + "\"" )
                                     : prSingleRoot        ? ( std::string( " root=\"" ) + ex( root ) + "\"" )
                                                            : std::string();
    const auto         prPathRel    = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return prSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ fileId ], prRootPrefix ) : std::string_view( ing.files[ fileId ] );
    };
    // r26-stamp Task A: anchor these callers/blast-radius/tests numbers to the commit (+dirty state) they were
    // computed against — "" (omitted) on a non-git root, never a placeholder.
    // 0.6.7 shallow-history tail: the embedded <cochange window= commits=> and <owners bf= share=> rows are mined from THIS
    // root's history, so on a depth-limited clone the root carries the same shallow="1" the owners/cochange verbs carry (one
    // probe; the attribute rides the same splice as at=, which stays the last attribute, and prices the same way). "" on a
    // full clone, so every full-history bundle keeps its bytes. A multi-root run calls this once per root with ITS root.
    const bool        prShallow = gitstamp::isShallow( root );
    const std::string atAttrStr = std::string( gitstamp::shallowAttr( prShallow ) ) + gitstamp::atAttr( root );

    // r26 anchoring attributes — emitted ONLY for the BASEREF form (the working-tree default has no anchoring
    // question, and stays byte-identical). anchor="merge-base" is the normal path; anchor="ref-tip-two-dot" is
    // the unrelated-history degrade, named so a reader is never left guessing which view they got.
    // §A9.2: direction= says which SIDE the bundle reviews; every root form carries the same shared prefix.
    const std::string escBase     = ex( baseLabel );
    const std::string anchorAttr  = prAnchorAttr( anchor, ex );
    const std::string sharedAttrs = " base=\"" + escBase + "\"" + rootAttr + anchorAttr + prDirectionAttr( anchor );

    // changed files, in path order (deterministic). Only files with ≥1 indexed symbol carry analysis;
    // a changed file with no indexed symbols still gets a section (so the reviewer sees it changed).
    std::vector<std::uint32_t> changed;
    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( changedFile[f] )
        {
            changed.push_back( f );
        }
    }
    std::sort( changed.begin(), changed.end(), [ & ]( std::uint32_t a, std::uint32_t b ) { return ing.files[a] < ing.files[b]; } );

    // E1: both legend forms are built now and ONE is written later, once the body is known — writeHead takes
    // that body's own PrTrimRender::testFiles count. The envelope is priced without the clause and the pricer
    // adds runClauseBytes for a rows-bearing body. A3 / review of #219: the run clause's ROOT-RELATIVE
    // sentence is conditional too, so every form is built with the one predicate that also decides the run=
    // spelling — carried in the clause struct rather than as a second bare bool.
    const bool        prRootRelRuns  = rw::runsAreRootRelative( ing, root );
    const std::string legendText     = prLegendText( escBase, rw::graphGaugeClauses( g ), PrLegendClauses{ .rootRelativeRuns = prRootRelRuns } );
    // 0.6.7: the shallow clause rides the anchoring-note slot — written and priced by every form (empty diff / plain / budgeted)
    // exactly as the note is, and defined exactly when the root carries the attribute ("" otherwise).
    const std::string anchorNoteText = prAnchorNoteText( anchorAttr ) + gitstamp::shallowLegend( prShallow );
    // The clause-bearing form is built ONCE, and only if it is the form that gets written — the difference
    // between the two is exactly what testmap.h's runHintClauseIfRows returns for this run (prLegendText
    // splices that and the est-unmeasured clause, nothing else), so the pricer below asks that same seam for
    // its size rather than measuring a second rendering.
    // Review of #214: `unmeasured` is the SECOND rows-style gate — the est-unmeasured clause rides only the
    // document whose chosen level could not be measured, and the pricer charged it on exactly that fact
    // (PrTrimRender::rendered), so the written legend and the priced legend are the same bytes.
    const auto        writeHead      = [ & ]( std::size_t testFiles, bool unmeasured )
    {
        const std::string legend = ( testFiles > 0 || unmeasured )
                                       ? prLegendText( escBase, rw::graphGaugeClauses( g ),
                                                       PrLegendClauses{ .runHint = testFiles > 0, .estUnmeasured = unmeasured, .rootRelativeRuns = prRootRelRuns } )
                                       : legendText;
        std::fwrite( legend.data(), 1, legend.size(), out );
        std::fwrite( anchorNoteText.data(), 1, anchorNoteText.size(), out );
    };

    // R2/N4: the fixed, non-body envelope of every root this emitter writes — the legend, the anchoring
    // note, and the closing tag. The root's OWN start tag varies with the tail it carries, so it is
    // measured inside prPriceDocument below rather than folded in here.
    const std::size_t envelopeBytes = legendText.size() + anchorNoteText.size() + kPrCloseTag.size();

    // R2/N4: the price context (see prPriceDocument) — the envelope and every root attribute that does not
    // vary per candidate trim level, gathered once.
    const PrPriceCtx priceCtx{ .g = &g, .sharedAttrs = &sharedAttrs, .anchor = &anchor, .baseEscaped = &escBase, .atAttrs = &atAttrStr,
                               // #219: the run clause is priced through the SAME seam that writes it, so the root
                               // sentence is charged exactly when it is emitted — never the bare constant's size.
                               .envelopeBytes = envelopeBytes, .runClauseBytes = rw::runHintClauseIfRows( 1, prRootRelRuns ).size(),
                               .estUnmeasuredClauseBytes = kPrEstUnmeasuredLegendClause.size(),
                               .changedFiles = changed.size(), .skippedModeOnly = skippedModeOnly,
                               .budgetTokens = budgetTokens, .isDefaultBudget = budget.isDefault };
    const auto priceOf = [ & ]( std::string_view body, std::size_t testFiles, std::size_t level, const std::string& truncatedRaw, const std::string& windowAttrs )
    { return prPriceDocument( priceCtx, body, testFiles, level, ex( truncatedRaw ), windowAttrs ); };

    if( changed.empty() )
    {
        const auto [ emptyEst, emptyTruncated ] = prEmptyRootPrice( priceOf, budgetTokens );
        const std::string rootOpen = prRootOpenText( g, sharedAttrs,
                                                     prEmptyRootTail( skippedModeOnly, budgetTokens, budget.isDefault, emptyEst, ex( emptyTruncated ) ) + atAttrStr,
                                                     anchor, escBase );
        writeHead( 0, false );   // the empty-diff body is a fixed comment: no changed file, so no test row and nothing to measure
        std::fwrite( rootOpen.data(), 1, rootOpen.size(), out );
        std::fwrite( kPrEmptyDiffBody.data(), 1, kPrEmptyDiffBody.size(), out );
        std::fwrite( kPrCloseTag.data(), 1, kPrCloseTag.size(), out );
        return 0;
    }

    // in-edge CSR row offsets/columns = 1-hop callers (same source --callers reads).
    const auto* inRo = g.inEdges.rowOffsets();
    const auto* inCi = g.inEdges.colIndices();

    // A4-P10: mine the co-change file-sets ONCE for the whole bundle (was one `git log` popen PER changed
    // file — unbounded storm). Deterministic for a fixed HEAD, so every per-file probe below is identical.
    // Mined ONCE here even when the budget forces several render passes below (each pass is pure re-emission).
    const auto        coSets   = gitCommitFileSets( root, ing, "18 months ago", 30, nullptr, onlyRoot );
    CoCouplingCache   coCoupling( ing );   // prcontext-hoist: ONE include-coupling build for every file and every render pass
    const std::string coWindow = defaultWindowLabel( root, "18mo" );   // F2: <cochange commits=> had no window to read it against

    // A4-P?: mine file OWNERSHIP ONCE too (was gitFileAuthors(root, ing, f) — one `git log` popen PER changed
    // file, the residual author-storm: a 213-file diff spawned 213 subprocesses). The whole-repo pass mines
    // every file's owners in ONE `git log --name-only`; each per-file lookup below (ownershipForFile) is a
    // pure binary search into it, byte-identical to the old single-file query per file.
    const auto allOwners = gitFileAuthors( root, ing, UINT32_MAX, 182.5, onlyRoot );

    // §A9.5 / §P11.4: run= on the named test rows, from the SAME index --affected/--situ/--test-gate read.
    const TestRunnerIndex prRunners( ing, root );   // built once, like coSets/allOwners — the bundle re-renders

    // One-time file→defined-symbols index (in id order == file/line order), so each changed file reads its
    // symbols in O(1) instead of re-scanning all N symbols (A4-P10). Buckets fill in ascending id order.
    const SymbolsByFile symsByFile = symbolsByFileInIdOrder( ing, []( const Symbol& ) { return true; } );

    // §P11.7: files lead by BLAST RADIUS, not by path — see orderChangedFilesByImpact above.
    orderChangedFilesByImpact( changed, ing, g, symsByFile );

    // The per-file body emitter, parameterized by a trim level so the budget path can render it at several
    // depths into a memstream to measure, then re-render the chosen one to `out`. At the deepest trim it is
    // still one <file> element PER changed file (counts intact) — files are never dropped, only detail is.
    // `testFilesOut` (optional): the number of test FILES the rows below actually rendered, accumulated over
    // the range — E1's ONE gate for the run-hint clause, reported BY the emitter instead of grepped back out
    // of its bytes. nullptr on the streaming degrade path, which has no legend left to decide.
    const auto emitFilesRange = [ & ]( std::FILE* o, const PrTrim& trim, std::size_t begin, std::size_t end, std::size_t* testFilesOut )
    {
        for( std::size_t ci = begin; ci < end; ++ci )
        {
            const std::uint32_t f = changed[ ci ];
            // this file's defined symbols, in id order (== file/line order by the ingest sort).
            const FileSymbols& fileSyms = symsByFile[f];

            rw::emitTo( o, "<file p=\"{}\" symbols=\"{}\">", ex( prPathRel( f ) ).c_str(), std::size_t( fileSyms.size() ) );

            // (1) blast radius: transitive dependents of ALL this file's symbols. Reuse transitiveCallers.
            const std::vector<NodeId>  reach = transitiveCallers( g, fileSyms );

            // (2) affected test files among the blast radius (the --affected logic), path-sorted.
            std::vector<char>          fseen( F, 0 );
            std::vector<std::uint32_t> testFiles;
            for( NodeId n : reach ) { const std::uint32_t tf = ing.symbols[n].fileId; if( !fseen[tf] && isTestPath( rootRelPath( ing, tf ) ) ) { fseen[tf] = 1; testFiles.push_back( tf ); } }
            std::sort( testFiles.begin(), testFiles.end(), [ & ]( std::uint32_t a, std::uint32_t b ) { return ing.files[a] < ing.files[b]; } );

            // (3) blast-radius files (non-changed), ranked by # dependent symbols then path — the "what this
            //     change reaches" summary a reviewer scans first. Count kept for ALL levels; rows capped by trim.
            //
            // §P10.4: `dependents=` (reach.size()) counts every dependent SYMBOL regardless of which file it
            // lives in, but the old `files=` here counted only non-changed files — a changed file whose sole
            // dependents are OTHER changed files (common: two files in the same diff calling each other)
            // rendered the impossible-looking `dependents="1" files="0"`. `files=` is now the TOTAL distinct
            // files reached (changed + non-changed, i.e. every file `reach` touches); `files_other=` is the
            // non-changed subset — so dependents > 0 now implies files > 0. §B3: `files_other=` is NOT the
            // <f> row count (the <f> rows below are capped at trim.impactCap, 20 at L0); the ACTUAL row count
            // is disclosed exactly via the <impact>'s own shown=/capped= pair, which this claimed for free
            // and did not emit until §B3 added it — do not let this comment drift back to claiming
            // files_other= itself is the row count.
            std::vector<char>          reachFileSeen( F, 0 );
            std::vector<std::uint32_t> fileReachers( F, 0 );
            for( NodeId n : reach )
            {
                const std::uint32_t rf = ing.symbols[n].fileId;
                reachFileSeen[rf] = 1;
                if( !changedFile[rf] )
                {
                    ++fileReachers[rf];
                }
            }
            std::size_t                totalReachFiles = 0;
            for( std::uint32_t rf = 0; rf < F; ++rf )
            {
                if( reachFileSeen[rf] )
                {
                    ++totalReachFiles;
                }
            }
            std::vector<std::uint32_t> radiusFiles;
            for( std::uint32_t rf = 0; rf < F; ++rf )
            {
                if( fileReachers[rf] )
                {
                    radiusFiles.push_back( rf );
                }
            }
            std::sort( radiusFiles.begin(), radiusFiles.end(), [ & ]( std::uint32_t a, std::uint32_t b )
                       { return fileReachers[a] != fileReachers[b] ? fileReachers[a] > fileReachers[b] : ing.files[a] < ing.files[b]; } );

            // §B3: <f> is a TOP-N subset of files_other= (see prShownCap above) — no longer a silent cap.
            const PrShownCap fSc = prShownCap( radiusFiles.size(), trim.impactCap );
            if( trim.impactCap > 0 )
            {
                rw::emitTo( o, "<impact dependents=\"{}\" files=\"{}\" files_other=\"{}\" shown=\"{}\" capped=\"{}\">",
                             reach.size(), totalReachFiles, radiusFiles.size(), fSc.shown, fSc.capped );
                for( std::size_t i = 0; i < fSc.shown; ++i )
                {
                    rw::emitTo( o, "<f p=\"{}\" deps=\"{}\"/>", ex( prPathRel( radiusFiles[i] ) ).c_str(), fileReachers[ radiusFiles[i] ] );
                }
                rw::emitRaw( o, "</impact>" );
            }
            else
            {
                rw::emitTo( o, "<impact dependents=\"{}\" files=\"{}\" files_other=\"{}\" shown=\"{}\" capped=\"{}\"/>",
                             reach.size(), totalReachFiles, radiusFiles.size(), fSc.shown, fSc.capped );
            }

            // (4) affected tests to run. §B3: same shown=/capped= disclosure on <tests>' count=.
            const PrShownCap tSc = prShownCap( testFiles.size(), trim.testCap );
            if( trim.testCap > 0 )
            {
                rw::emitTo( o, "<tests count=\"{}\" shown=\"{}\" capped=\"{}\">", testFiles.size(), tSc.shown, tSc.capped );
                // §A9.5 / E1: the shown window, grouped where no runner is derivable (testmap.h's seam), which
                // returns the FILE count with the rows — the number the legend's clause is gated on.
                const JoinedTestRows tRows = testRowsList( prRunners, testRowsOutOf( std::span( testFiles ).first( tSc.shown ), prPathRel ), TestRowShape{ RowDialect::Xml, "test" }, ex );
                rw::emitRaw( o, tRows.text.c_str() );
                rw::emitRaw( o, "</tests>" );
                if( testFilesOut ) { *testFilesOut += tRows.files; }
            }
            else
            {
                rw::emitTo( o, "<tests count=\"{}\" shown=\"{}\" capped=\"{}\"/>", testFiles.size(), tSc.shown, tSc.capped );
            }

            // (5) per-symbol callers (1-hop in-edges) — the review anchor "who breaks if this symbol changes".
            //     Emit each changed symbol with its direct callers, in id order; cap callers per symbol. At the
            //     deepest trims the per-symbol rows themselves are dropped (the count on <changed-symbols> stays).
            // §P11.7: a doc file's headings become one sections= count — see splitDocSections above.
            const auto [ sectionsAttr, rowSyms ] = splitDocSections( ing, fileSyms );

            if( trim.emitSymbolRows )
            {
                rw::emitTo( o, "<changed-symbols count=\"{}\"{}>", std::size_t( fileSyms.size() ), sectionsAttr.c_str() );
                for( NodeId s : rowSyms )
                {
                    const Symbol& sy = ing.symbols[s];
                    std::vector<NodeId> callers;
                    for( std::uint32_t k = inRo[s]; k < inRo[s + 1]; ++k )
                    {
                        const NodeId c = inCi[k];
                        if( c < N )
                        {
                            callers.push_back( c );
                        }
                    }
                    rw::sortutil::sortUnique( callers );
                    std::sort( callers.begin(), callers.end(), [ & ]( NodeId a, NodeId b )
                               { const Symbol& sa = ing.symbols[a]; const Symbol& sb = ing.symbols[b];
                        if( sa.fileId != sb.fileId )
                        {
                            return ing.files[sa.fileId] < ing.files[sb.fileId];
                        }
                                 return sa.line != sb.line ? sa.line < sb.line : sa.name < sb.name; } );
                    // §B3: <caller> is a TOP-N subset of callers= — same shown=/capped= disclosure.
                    const PrShownCap cSc = prShownCap( callers.size(), trim.callerCap );
                    if( trim.callerCap > 0 )
                    {
                        rw::emitTo( o, "<s t=\"{}\" n=\"{}\" p=\"{}:{}\" callers=\"{}\" shown=\"{}\" capped=\"{}\">",
                                     symTag( sy.kind ), ex( sy.name ).c_str(), ex( prPathRel( sy.fileId ) ).c_str(), sy.line, callers.size(), cSc.shown, cSc.capped );
                        for( std::size_t i = 0; i < cSc.shown; ++i )
                        {
                            const Symbol& cs = ing.symbols[ callers[i] ];
                            rw::emitTo( o, "<caller t=\"{}\" n=\"{}\" p=\"{}:{}\"/>", symTag( cs.kind ), ex( cs.name ).c_str(), ex( prPathRel( cs.fileId ) ).c_str(), cs.line );
                        }
                        rw::emitRaw( o, "</s>" );
                    }
                    else
                    { // keep the row + its callers COUNT (the cheap structural fact), drop the caller list
                        rw::emitTo( o, "<s t=\"{}\" n=\"{}\" p=\"{}:{}\" callers=\"{}\" shown=\"{}\" capped=\"{}\"/>",
                                     symTag( sy.kind ), ex( sy.name ).c_str(), ex( prPathRel( sy.fileId ) ).c_str(), sy.line, callers.size(), cSc.shown, cSc.capped );
                    }
                }
                rw::emitRaw( o, "</changed-symbols>" );
            }
            else
            {
                rw::emitTo( o, "<changed-symbols count=\"{}\"{}/>", std::size_t( fileSyms.size() ), sectionsAttr.c_str() );
            }

            // (6) co-change partners NOT in the diff (gitmine). Degrades to an empty list without git. A4-P10:
            // answered from the once-mined `coSets` (no per-file `git log` popen).
            std::uint32_t                commits = 0;
            const std::vector<CoPartner> partners = cochangePartners( ing, ing.files[f], commits, coSets, nullptr, &coCoupling );
            std::vector<const CoPartner*> outside;
            for( const CoPartner& p : partners )
            {
                if( !changedFile[p.fileId] )
                {
                    outside.push_back( &p );
                }
            }
            // cochangePartners already returns deg-desc, path-asc order → keep it.
            // §B3: <partner> is a TOP-N subset of partners= — same shown=/capped= disclosure.
            const PrShownCap pSc = prShownCap( outside.size(), trim.cochangeCap );
            if( trim.cochangeCap > 0 )
            {
                rw::emitTo( o, "<cochange window=\"{}\" commits=\"{}\" partners=\"{}\" shown=\"{}\" capped=\"{}\">", coWindow.c_str(), commits, outside.size(), pSc.shown, pSc.capped );
                for( std::size_t i = 0; i < pSc.shown; ++i )
                {
                    rw::emitTo( o, "<partner p=\"{}\" deg=\"{:.2f}\"{}/>", ex( prPathRel( outside[i]->fileId ) ).c_str(),
                                 outside[i]->deg, coPairAttr( *outside[i] )  );   // §A9.3: surprising= or dep_capable="0"
                }
                rw::emitRaw( o, "</cochange>" );
            }
            else
            {
                rw::emitTo( o, "<cochange window=\"{}\" commits=\"{}\" partners=\"{}\" shown=\"{}\" capped=\"{}\"/>", coWindow.c_str(), commits, outside.size(), pSc.shown, pSc.capped );
            }

            // (7) owners of this file (gitmine, recency-weighted). A4-P?: answered from the once-mined
            //     `allOwners` (no per-file `git log` popen) — ownershipForFile is a pure binary search,
            //     byte-identical to the old single-file gitFileAuthors(root, ing, f). Empty without git.
            const FileOwnership* ow = ownershipForFile( allOwners, f );
            // §B3: <author> is a TOP-N subset of authors= — same shown=/capped= disclosure.
            if( ow && trim.ownerCap > 0 )
            {
                const PrShownCap aSc = prShownCap( ow->authors.size(), trim.ownerCap );
                rw::emitTo( o, "<owners authors=\"{}\" bf=\"{}\" shown=\"{}\" capped=\"{}\">", ow->uniqueAuthors, ow->busFactor ? 1 : 0, aSc.shown, aSc.capped );
                for( std::size_t i = 0; i < aSc.shown; ++i )
                {
                    rw::emitTo( o, "<author email=\"{}\" share=\"{:.2f}\"/>", ex( ow->authors[i].email ).c_str(), ow->authors[i].share );
                }
                rw::emitRaw( o, "</owners>" );
            }
            else if( ow )
            { // trimmed: keep the author COUNT + bus-factor flag (cheap structural facts), drop the list
                rw::emitTo( o, "<owners authors=\"{}\" bf=\"{}\" shown=\"0\" capped=\"{}\"/>", ow->uniqueAuthors, ow->busFactor ? 1 : 0, ow->authors.empty() ? 0u : 1u );
            }
            else
            {
                rw::emitRaw( o, "<owners authors=\"0\" bf=\"0\"/>" );   // no git ownership data at all — not a capped listing, nothing to disclose
            }

            rw::emitRaw( o, "</file>" );
        }
    };

    // P4 (L7): the changed-file WINDOW — --limit/--offset when given, else every file (the budget may still cut it below)
    const PageWindow  filePw    = pageWindow( changed.size(), budget.pageLimit, budget.pageOffset );
    std::size_t       fileEnd   = filePw.end;
    const auto        emitFiles = [ & ]( std::FILE* o, const PrTrim& trim, std::size_t* testFilesOut ) { emitFilesRange( o, trim, filePw.begin, fileEnd, testFilesOut ); };

    // NO budget at all (only a multi-root sub-bundle handed 0): level 0, no budget attributes.
    if( budgetTokens == 0 )
    {
        const std::string rootOpen = prRootOpenText( g, sharedAttrs, " files=\"" + std::to_string( changed.size() ) + "\" skipped_mode_only=\"" + std::to_string( skippedModeOnly ) + "\"" + atAttrStr, anchor, escBase );
        // E1: the head carries a rule about rows, so it follows the body's DECISION even though it precedes
        // the body in the stream — the level is rendered into a measurement buffer first and its row count
        // decides the legend form. DEGRADE (infra/emit.h renderToString, which alerts): if that buffer cannot
        // be opened there is no count, so the clause-less legend is written and the body is STREAMED straight
        // to `out` exactly as it was before E1. Complete, correct bytes either way — never an empty body.
        const PrTrimRender flat = prRenderLevel( emitFiles, kPrTrims[0] );
        writeHead( flat.testFiles, false );   // this root carries no est_tokens/truncated= at all, so it has no unmeasured price to disclose
        std::fwrite( rootOpen.data(), 1, rootOpen.size(), out );
        if( flat.rendered )
        {
            std::fwrite( flat.body.data(), 1, flat.body.size(), out );
        }
        else
        {
            emitFiles( out, kPrTrims[0], nullptr );
        }
        std::fwrite( kPrCloseTag.data(), 1, kPrCloseTag.size(), out );
        return 0;
    }

    // BUDGETED (the default 8K, or --token-budget/--max-tokens) — see pickPrTrimLevel: render each candidate level,
    // keep the least-trimmed fit. P4: when even the FLOOR of the whole window is over, shrink the window to the
    // largest file prefix whose floor fits (binary search on the floor render; at least one file), then pick the
    // level for that prefix — the cut is disclosed below and next= pastes the page that starts where this one stopped.
    // L1 fix round (rv-r1-L1 MED-4): the candidate as the run will print it — the same head, root and body the writes below
    // produce — so the compact posture can price what it delivers. The full posture never builds it.
    const auto candidateDoc = [ & ]( const PrTrimRender& cand, const std::string& windowAttrs ) -> std::string
    {
        const std::string legend = ( cand.testFiles > 0 || !cand.rendered )
                                       ? prLegendText( escBase, rw::graphGaugeClauses( g ),
                                                       PrLegendClauses{ .runHint = cand.testFiles > 0, .estUnmeasured = !cand.rendered, .rootRelativeRuns = prRootRelRuns } )
                                       : legendText;
        return legend + anchorNoteText
             + prRootOpenText( g, sharedAttrs,
                               prBudgetTail( changed.size(), skippedModeOnly, budgetTokens, cand, ex( cand.truncated ) )
                                   + ( budget.isDefault ? " budget_default=\"1\"" : "" ) + windowAttrs + atAttrStr,
                               anchor, escBase )
             + cand.body + std::string( kPrCloseTag );
    };
    const auto deliveredOf = [ & ]( const PrTrimRender& cand, const std::string& windowAttrs ) -> std::size_t
    {
        if( !budget.compactLegend )
        {
            return cand.estTokens;
        }
        const std::size_t compactEst = rw::compactDeliveredEstTokens( candidateDoc( cand, windowAttrs ), "pr-context" );
        return compactEst > 0 ? compactEst : cand.estTokens;
    };
    // the changed files are this root's PRIMARY listing, so a cut speaks the plain quintet (shown=/capped=/total=/
    // has_more=/next_offset=/offset=/limit=, pageview.h) — never a noun-prefixed twin beside it (one fact, one name)
    const auto windowAttrsFor = [ & ]( std::size_t end ) -> std::string
    {
        std::string attrs;
        const std::size_t shown = end - filePw.begin;
        if( shown < changed.size() )
        {
            char pab[ kPageDisclosureCap ];
            attrs += pageDisclosure( pab, sizeof( pab ), shown, changed.size(), end, budget.pageLimit, budget.pageOffset, true );
            attrs += nextAttrXml( std::string( "--pr-context" ) + ( baseLabel == "working-tree" ? std::string() : "=" + std::string( baseLabel ) )
                                  + " --offset=" + std::to_string( end ) );
        }
        return attrs;
    };
    const PrLevelPricing pricing{ priceOf, deliveredOf };
    const std::string noWindow;
    PrTrimRender      chosen = pickPrTrimLevel( emitFiles, budgetTokens, pricing, noWindow );
    if( chosen.truncated.find( "budget-floor-exceeded" ) != std::string::npos && fileEnd - filePw.begin > 1 )
    {
        std::size_t lo = 1, hi = fileEnd - filePw.begin;   // prefix lengths: lo fits (assumed for 1), hi does not
        while( hi - lo > 1 )
        {
            const std::size_t mid = lo + ( hi - lo ) / 2;
            fileEnd = filePw.begin + mid;
            // L1 fix round: the compact posture prices each probe prefix WITH the window disclosure it will carry (~100 B
            // of shown=/has_more=/next=), so the prefix it keeps is one the final pick below can still fit. The full posture
            // keeps its pre-existing probe unchanged (compactlegendcheck A-PIN).
            const std::string probeWindow = budget.compactLegend ? windowAttrsFor( fileEnd ) : noWindow;
            const PrTrimRender probe = pickPrTrimLevel( emitFiles, budgetTokens, pricing, probeWindow );
            if( probe.truncated.find( "budget-floor-exceeded" ) == std::string::npos ) { lo = mid; } else { hi = mid; }
        }
        fileEnd = filePw.begin + lo;
    }
    const std::string windowAttrs = windowAttrsFor( fileEnd );
    // R2/N4: the window disclosure is itself ~100 bytes of the document est_tokens prices, so once it is
    // known the level is chosen AGAIN with it in the price — otherwise the printed number would under-read
    // its own root tag by exactly the disclosure that says the files were cut.
    chosen = pickPrTrimLevel( emitFiles, budgetTokens, pricing, windowAttrs );
    const std::string rootOpen = prRootOpenText( g, sharedAttrs,
                                                 prBudgetTail( changed.size(), skippedModeOnly, budgetTokens, chosen, ex( chosen.truncated ) )
                                                     + ( budget.isDefault ? " budget_default=\"1\"" : "" ) + windowAttrs + atAttrStr,
                                                 anchor, escBase );
    writeHead( chosen.testFiles, !chosen.rendered );   // E1 / review of #214: the legend form the chosen body was priced with, from the same count and the same rendered fact
    std::fwrite( rootOpen.data(), 1, rootOpen.size(), out );
    if( chosen.rendered )
    {
        std::fwrite( chosen.body.data(), 1, chosen.body.size(), out );
    }
    else
    {
        // DEGRADE (renderToString alerted): no level could be measured, so est_tokens= is the modelled number
        // for an empty body — but the document still owes its bytes. Stream the floor level straight out, the
        // same contract serialize.h's ChargedSection degrade keeps: complete, correct bytes, a wrong estimate,
        // and an alert saying which. Never an empty <pr-context>.
        emitFiles( out, kPrTrims[0], nullptr );
    }
    std::fwrite( kPrCloseTag.data(), 1, kPrCloseTag.size(), out );
    return 0;
}

}   // namespace rw
