#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include <string_view>       // %.*s (precision, pointer) collapses to one view


// mcp.h — --mcp: expose ripwire as an MCP tool over stdio. Newline-delimited
// JSON-RPC 2.0; three methods (initialize / tools/list / tools/call). Hand-rolled minimal
// JSON (sufficient for these well-formed shapes) — no JSON library dependency.
//
// This file is the SERVER ENTRY: the verb registry (kMcpVerbTable) + runMcp() (the stdio
// dispatch loop + the tools/list JSON stanzas). The rest of the MCP implementation was split
// out (mechanical concern-split) into four one-way-included headers:
//   • mcpjson.h  — the JSON-RPC protocol layer (parse/escape helpers; no index dependency)
//   • mcpindex.h — the warm in-memory McpIndex, staleness/watcher machinery, getIndex(),
//                  the workspace registry, and the stable content-handle system   (includes mcpjson.h)
//   • mcpverbs.h — the per-verb text/JSON builders (for/lego/impact/uses/connect/fetch_body/…)  (includes mcpindex.h)
//   • mcpedit.h  — the symbol-addressed EDIT verbs + runEditVerb()                 (includes mcpindex.h)
// Include direction is strictly one-way: mcpjson → mcpindex → {mcpverbs, mcpedit} → mcp. No cycles.

#include "version.h"        // kRipwireVersionLabel — initialize's serverInfo.version (the --version label)
#include "mcpverbs.h"      // the read/flagship verb builders runMcp dispatches to (pulls mcpindex.h → mcpjson.h)
#include "compactlegend.h"   // P1 (L7): the legend:"compact" rewrite applied in textResult
#include "mcpbodydedup.h"   // R12: a body this session already received rides as a repeat note (textResult)
#include "legenddict.h"      // r2-LO: the session dictionary and the legend="ref" posture (resources/read, textResult)
#include "mcpedit.h"       // the edit verbs + runEditVerb runMcp dispatches to
#include "didyoumean.h"       // g_dymOsaCounters — mcpWorkFields' dym_* keys
#include "cppscopechain.h"    // g_braceLexCounters — mcpWorkFields' bracelex_* keys
#include "valuerefindex.h"    // g_vriBySymbolStats — mcpWorkFields' vri_* keys
#include "forworktreeprior.h" // g_worktreeKmpCounters — mcpWorkFields' kmp_* keys
#include "quality.h"          // qualityScanCounters — mcpWorkFields' qscan_* keys
#include "infra/workcount.h"  // WorkField — mcpWorkFields' rows
#include "gitstampcache.h"   // AT-STAMP-MCP: the STAMP record, armed once per tools/call (the at= stamp's two small git answers)
#include "notfoundtext.h"   // BX2 FIX 9: a not-found answer's plain-text occurrences, as the CLI twin's

#include "infra/stdinline.h"     // R4: readByteSafeLine — the byte-safe stdin line reader the request loop runs on
#include "infra/blanktext.h"     // §S3: hasVisibleContent / blankPayloadSpelling + the derived kBlankRanges table

#include <cstdio>          // stdin / std::fputs — the stdio request loop
#include <iostream>        // no longer used HERE (R4 retired the std::cin getline) — kept because downstream
                           // translation units have long picked <iostream> up through this header
#include <string>
#include <algorithm>       // std::find — the --mcp-tools duplicate check and the batch-served lookup
#include <array>           // mcpWorkFields' fixed row table
#include <bit>             // std::popcount — the --mcp-tools profile check
#include <span>            // mcpWorkFields' view
#include "infra/tablelookup.h"   // findIndexByField — mcpToolIndex, the same row lookup wrap and ingest use
#include <cstdlib>         // ::realpath — the workspace-pin canonicalization (mcpCanonRoot)
#include <climits>         // PATH_MAX
#include "infra/os.h"      // rw::os::getcwd — R2a: the launch-cwd assumed root (resolved once at startup)
#include "rootguard.h"      // #350 layer 1: noProjectRootReason — the launch cwd a server may not assume
#include "memguard.h"       // #350 layer 3: the per-call hard-limit refusal and the _memory_stop sentence
#include "gitmine.h"       // gitWalkCutMark/gitWalkCutSentence — the `_history_cut` envelope note (a history walk this request cut)
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

namespace rw
{

// ─── MCP verb registry (A4-S2) ───────────────────────────────────────────────────────────────
// The single source of truth for "what verbs does this server expose" outside the hand-written
// tools/list JSON stanzas below (see `method == "tools/list"` further down this file). Consumers
// that need the verb NAMES (e.g. wrap.h's recipe printer) read this table instead of re-deriving
// or hand-copying the list, so a new verb can't ship without showing up everywhere that matters.
//
// *** KEEP IN SYNC WITH tools/list BELOW ***  Adding/removing/renaming a `{"name":"..."}` stanza
// in the tools/list JSON must add/remove/rename the matching row here, in the same relative
// order, and update kMcpVerbCount. test/wrapverbscheck.sh enforces this at test time by diffing
// a live tools/list call against `ripwire wrap claude`'s output — it fails loudly on drift even
// if this comment is ignored.
enum class McpVerbGroup : std::uint8_t { Read, FlagshipReflex, Edit };

struct McpVerbInfo
{
    const char*   name;    // exact "name" field from the tools/list stanza
    const char*   blurb;   // short one-line description for recipe / doc surfaces (NOT the full MCP description)
    McpVerbGroup  group;   // read | flagship-reflex | edit — how wrap.h buckets the recipe listing
};

inline constexpr McpVerbInfo kMcpVerbTable[] = {
    // ── read verbs (no side effects) ──
    { "analyze",                 "architecture map for a directory (PageRank + signatures + call graph)", McpVerbGroup::Read },
    // lane/t10-mcp-coverage: same map, an alternate ranking signal (pagerank/authority/hub/rrf; churn and
    // churn-decay are CLI-only for now — see rankByText's own comment).
    { "rank_by",                 "the same map, ranked by authority/hub/rrf instead of plain PageRank",    McpVerbGroup::Read },
    { "find_symbol",             "one symbol's 1-hop neighborhood (callers + callees)",                    McpVerbGroup::Read },
    { "find_referencing_symbols","direct (1-hop) callers of a symbol",                                     McpVerbGroup::Read },
    { "grep",                    "trigram literal search, hits annotated with enclosing symbol",           McpVerbGroup::Read },
    { "cochange",                "files that historically change together with a file",                   McpVerbGroup::Read },
    { "memory_recall",           "most relevant memory notes / docs for a task, full text",                McpVerbGroup::Read },
    { "situational_awareness",   "blast radius / tests_to_run / forgotten co-change / hotspots for a diff", McpVerbGroup::Read },
    { "mentions",                "docs that name a code symbol in a backtick",                             McpVerbGroup::Read },
    { "for",                     "task-lens ranked, signatures-only inventory of building blocks",         McpVerbGroup::Read },
    { "lego",                    "one interface's contract + every implementor",                           McpVerbGroup::Read },
    { "owners",                  "bus-factor / recency-weighted author ownership per file",                McpVerbGroup::Read },
    { "fetch_body",              "full (or partial-range) source of a symbol, by stable handle",           McpVerbGroup::Read },
    { "batch",                   "N read sub-queries answered in one call — deduped one-turn context sweep", McpVerbGroup::Read },
    // ── flagship-reflex verbs (write-moment / before-you-call-it-done / is-it-safe-to-change) ──
    { "exemplar",                "repo's best-in-class instance of a kind, to imitate before you write",   McpVerbGroup::FlagshipReflex },
    { "quality_delta",           "only what your working tree made WORSE vs baseline, before you call it done", McpVerbGroup::FlagshipReflex },
    { "quality_baseline",        "pin the quality floor (writes .ripwire_quality_baseline sidecar)",       McpVerbGroup::FlagshipReflex },
    { "impact",                  "transitive blast radius of a symbol (is it safe to change?)",            McpVerbGroup::FlagshipReflex },
    { "uses",                    "the resolvable use-sites of a symbol (call/read/write/import/extends)",  McpVerbGroup::FlagshipReflex },
    // lane/t10-mcp-coverage: the tests-to-run reflex — testmap.h::writeAffectedReport, the SAME renderer the
    // CLI --affected= arm calls.
    { "affected",                "tests that transitively reach changed files/symbols (which tests to run?)", McpVerbGroup::FlagshipReflex },
    { "path_between",            "shortest directed call path from A to B (does A reach B, and how?)",     McpVerbGroup::FlagshipReflex },
    { "connect",                 "minimal connecting subgraph over N symbols (how do they relate?)",       McpVerbGroup::FlagshipReflex },
    // L4: the one-call orientation front door + B11 verb parity. `pack_task` is a
    // DISPATCH-only synonym for `explore` (same handler, same tools/list-less discoverability trade — see
    // the tools/list `explore` description) — it gets no separate row here (kMcpVerbCount stays in lockstep
    // with the number of ADVERTISED tools, not every callable alias).
    { "explore",                 "ONE-call task orientation: routed ranking + bodies + callers + notes + tests_to_run under a budget", McpVerbGroup::FlagshipReflex },
    { "from_trace",              "map a pasted stack trace / sanitizer report / compiler error onto indexed symbols", McpVerbGroup::FlagshipReflex },
    { "edit_check",              "did MY edit change a contract callers depend on, vs git HEAD",            McpVerbGroup::FlagshipReflex },
    // The cross-branch + dark-content verbs. `stray_content`/`whereis` answer "where
    // does this content live?" across every branch (the question `git cherry` cannot); `flags` answers
    // "what is built but dark here?". `merge_scout` stays CLI-only (it takes a hand-authored ref LIST).
    { "whereis",                 "which branch's tree defines or mentions SYM (and does the live line have it?)", McpVerbGroup::FlagshipReflex },
    { "stray_content",           "per branch: content it authored that HEAD lacks — unmerged vs superseded",  McpVerbGroup::FlagshipReflex },
    { "flags",                   "what is BUILT but DARK: compile / CMake option / getenv gates + guarded size", McpVerbGroup::Read },
    { "doc_drift",               "which markdown doc claims are now false: dead file:line, gone symbols, stale numbers", McpVerbGroup::Read },
    // lane/tc-sliceat: the ARISE def-use slice (arXiv:2605.03117) as an MCP read — the CLI --slice
    // contract verb-for-verb (inventory / VAR rows / flow / the @FILE:LINE seed), one emitter, two surfaces.
    { "slice",                   "per-line def-use rows of one variable inside one definition (+ transitive flow)", McpVerbGroup::Read },
    // ── edit verbs (side-effecting; safety contract = refusal leaves the file byte-identical) ──
    { "replace_symbol_body",     "replace a symbol's entire definition with new_body",                     McpVerbGroup::Edit },
    { "insert_before_symbol",    "insert text immediately before a symbol's definition",                   McpVerbGroup::Edit },
    { "insert_after_symbol",     "insert text immediately after a symbol's definition",                    McpVerbGroup::Edit },
};

// P1 (L7): mcpCompactLegendHint — the compact-legend KEY for an MCP verb whose XML root is shared
// (`ctx`, `r`). M1 moved it DOWN into mcpverbs.h (unchanged, same signature): applyCompactToBatchSubs
// needs it there, and mcpverbs.h is included BY this file, so the mapping has to live on the lower side.

inline constexpr std::size_t kMcpVerbCount = 33;   // +1 lane/tc-sliceat: the `slice` read verb; +2 lane/t10-mcp-coverage:
                                                   // `rank_by` and `affected` — the two --rank-by/--affected MCP twins
static_assert( sizeof( kMcpVerbTable ) / sizeof( kMcpVerbTable[0] ) == kMcpVerbCount,
               "kMcpVerbTable size drifted from kMcpVerbCount — update both together (A4-S2)" );

// ─── Tool subsets: `--mcp-tools=SPEC` ────────────────────────────────────────────────────────────────────
// The full tools/list is ~46 KB (~11.6K tokens) for 33 tools, and a client that loads schemas eagerly pays it
// at every session start whether a tool is ever called or not. `--mcp-tools=SPEC` lists fewer: SPEC is a comma
// list of tool names and/or profile names (`core`, `full`), unioned. The DEFAULT stays the full catalog, and
// `--mcp-tools=full` is the default spelled out: every byte the server sends is unchanged for either.
//
// A subset is a DISCOVERABILITY and byte decision, never a silent one: a tools/call naming a tool this server
// does not list is REFUSED with the flag that enables it (mcpHiddenToolRefusal), and `initialize` says the
// subset is in force (mcpToolSubsetNote). `batch` keeps answering its own sub-verbs whether or not they are
// listed here — its description names them as ITS sub-verbs, and that stays true.
//
// Bit i of a mask is kMcpVerbTable[ i ].
using McpToolMask = std::uint64_t;
static_assert( kMcpVerbCount < 64, "McpToolMask holds one bit per kMcpVerbTable row" );
inline constexpr McpToolMask kMcpAllToolsMask = ( McpToolMask{ 1 } << kMcpVerbCount ) - 1;

// kMcpVerbTable's row for `name`, or kMcpVerbCount when the name is not an advertised tool.
constexpr std::size_t mcpToolIndex( std::string_view name ) noexcept
{
    // The INDEX-shaped lookup, not findByField's row pointer: g++ 15 rejected the pointer form's
    // row-address arithmetic in constant evaluation under -fsanitize=address (the static_asserts
    // below) — the same GCC class findIndexByField exists for (#347). Same values on every compiler.
    return findIndexByField( kMcpVerbTable, &McpVerbInfo::name, name );
}

// The named profiles. `members` is a comma list of tool names; "" means every tool.
//
// `core` is the loop the server's own `instructions` teach (kMcpServerInstructions names exactly seven tools:
// explore, from_trace, impact, uses, edit_check, quality_delta, batch) plus fetch_body, the step its "Fetch bodies
// only after ranked retrieval" sentence describes. With all seven listed the instructions text is unchanged.
// grep, for, callers/callees and the other batch-served reads stay reachable as batch sub-queries.
struct McpToolProfile
{
    std::string_view name;
    std::string_view members;
};
inline constexpr McpToolProfile kMcpToolProfiles[] = {
    { "core", "explore,batch,from_trace,impact,uses,fetch_body,edit_check,quality_delta" },
    // `no-edit` = everything but the three span-addressed edit twins. What `ripwire wrap claude` registers: Claude Code
    // can refuse a native Edit on a file it has not Read (outside its working directory only: wrap.h readBeforeEdit), and in our own usage
    // they were never called there (their schemas, about 4 KB of tools/list, were paid every session). Listed in full
    // rather than derived, to stay a plain table row like `core`; mcpNoEditProfileIsAllButEditGroup below holds it to
    // the table, so a tool added later cannot silently fall out of it.
    { "no-edit", "analyze,rank_by,find_symbol,find_referencing_symbols,grep,cochange,memory_recall,situational_awareness,mentions,for,lego,owners,fetch_body,batch,exemplar,quality_delta,quality_baseline,impact,uses,affected,path_between,connect,explore,from_trace,edit_check,whereis,stray_content,flags,doc_drift,slice" },
    { "full", "" },
};

// The mask a profile's `members` list names (each name must be a tool: checked below at compile time).
constexpr McpToolMask mcpProfileMask( std::string_view members ) noexcept
{
    if( members.empty() )
    {
        return kMcpAllToolsMask;
    }
    McpToolMask mask = 0;
    while( !members.empty() )
    {
        const std::size_t      comma = members.find( ',' );
        const std::string_view tool  = members.substr( 0, comma );
        const std::size_t      toolIndex = mcpToolIndex( tool );
        if( toolIndex < kMcpVerbCount )
        {
            mask |= McpToolMask{ 1 } << toolIndex;
        }
        members = ( comma == std::string_view::npos ) ? std::string_view{} : members.substr( comma + 1 );
    }
    return mask;
}

consteval bool mcpProfilesNameOnlyTools() noexcept
{
    for( const McpToolProfile& profile : kMcpToolProfiles )
    {
        std::size_t memberCount = profile.members.empty() ? kMcpVerbCount : 1;
        for( const char c : profile.members )
        {
            memberCount += ( c == ',' ) ? 1 : 0;
        }
        if( static_cast<std::size_t>( std::popcount( mcpProfileMask( profile.members ) ) ) != memberCount
            || mcpToolIndex( profile.name ) != kMcpVerbCount )
        {
            return false;
        }
    }
    return true;
}
static_assert( mcpProfilesNameOnlyTools(),
               "a kMcpToolProfiles row names a tool kMcpVerbTable does not have, names one twice, or a profile is named like a tool" );

// `no-edit` is exactly the tools outside McpVerbGroup::Edit: a new read or reflex verb must join it, a new edit verb must not.
consteval bool mcpNoEditProfileIsAllButEditGroup() noexcept
{
    McpToolMask notEdit = 0;
    for( std::size_t toolIndex = 0; toolIndex < kMcpVerbCount; ++toolIndex )
    {
        notEdit |= kMcpVerbTable[ toolIndex ].group == McpVerbGroup::Edit ? McpToolMask{ 0 } : McpToolMask{ 1 } << toolIndex;
    }
    for( const McpToolProfile& profile : kMcpToolProfiles )
    {
        if( profile.name == "no-edit" )
        {
            return mcpProfileMask( profile.members ) == notEdit;
        }
    }
    return false;
}
static_assert( mcpNoEditProfileIsAllButEditGroup(), "the no-edit profile drifted from 'every tool outside McpVerbGroup::Edit' — add the new tool to its members" );

// The @FILE:LINE line-seed sentence, SPLICED into every stanza whose selector resolves it (the
// kExemplarSelectionRule pattern: one constant, zero drift; since P2 2026-11-18 only find_symbol splices it). This is the no-name
// selector for the agent that holds a LOCATION — a diff hunk, a compiler error, a stack frame — and the
// tools/list description is the only place an MCP agent can learn a spelling exists: an unadvertised
// selector does not exist on this surface. The CLI twin of this sentence is the --at help text (cli.h)
// and the contract is test/atcheck.sh; the MCP gate is mcpverbscheck §7.
inline constexpr std::string_view kAtSeedDocClause =
    "@FILE:LINE (a 1-based line-seed, e.g. @src/main.cpp:120) also resolves: the innermost definition "
    "enclosing that line, so a location from a diff/error/stack frame works as a name; a bad seed is refused "
    "with a diagnosis, never guessed.";

// P2 (2026-11-18): the short pointer form ("@FILE:LINE line-seeds resolve here too (see find_symbol).") is
// gone. Every stanza that spliced it declares the @-capable field in its inputSchema, and that field's
// description (kMcpRequiredFields' needs column) already names @FILE:LINE, so the pointer repeated the
// schema. mcpverbscheck (7a) reads the whole stanza, schema included. The full sentence above stays on
// find_symbol, where the pointer used to lead.

// The NAME-matching scan verbs' variant (mentions/owners, 2026-08-30 decision round): these verbs match by
// NAME, so a line-seed cannot narrow the scan — instead it REBINDS to the innermost enclosing definition
// and the answer says so ('sym'), the one-step-smart-defaults posture: the call carries the answer, never
// a pass-the-name-yourself retry.
// E1 / review of #214: the tests_to_run ROW SHAPE, for the three tools that serve those rows as JSON. The
// rows grew a second shape and these descriptions still promised the first — a caller reading `p` as a
// string breaks on the array, and `run_unknown` appeared nowhere in this file at all. ONE wording, spliced,
// never a fourth paraphrase; the manifest ceiling moves with it, measured, in the same commit.
//
// CodeRabbit on #214: the first wording named the key `p`, and only one of the three producers spells it
// that way. situational_awareness emits "test" (mcpverbs.h, TestRowShape{ Json, "test" }); explore
// (packtask.h) and the edit receipt (mcpedit.h) emit "p". So the clause told a situational_awareness caller
// to read a key its answer does not carry — worse than the silence it replaced, because it reads as a
// contract. Both spellings are named, per producer, in the SINGLE quotes kAtSeedRebindClause already uses
// for a key: this string is spliced straight into the tools/list JSON, so a double quote here has to survive
// a C++ literal AND JSON escaping to keep the manifest parseable — the first draft did not, and mcpmanifest-
// check caught it as a JSONDecodeError rather than a byte count. The key is the ONLY thing that differs: the
// string-or-array rule, the `n` beside an array, and the run/run_unknown obligation are one rule for all
// three, and are stated once.
// affected-group-unjam (2026-11-17): an array row may now carry run_each, a template, where its tests HAVE a runner
// (testmap.h groupRunHead), so "runner-less" left the array's description and the obligation names three keys. Reworded
// to 304 B from 305: prose never moves the manifest ceiling (test/mcpmanifestcheck.sh), so the new key was paid for in
// the clause's own words.
// P2 (2026-11-18): 304 -> 271 B, every fact kept (both key spellings per producer, string-or-array, n, and the
// three run keys); only connective prose went.
inline constexpr std::string_view kTestRowJsonShapeClause =
    "tests_to_run rows: path key 'test' on situational_awareness, 'p' on explore and the edit receipts; "
    "value a path STRING or an ARRAY of paths beside n (several tests as ONE row); a row carries run (the "
    "command), run_unknown:true or, for an array, run_each (the command, {p} = each path). ";

// P2 (2026-11-18): the "(see find_symbol for the seed grammar)" pointer went; the stanza is read whole.
inline constexpr std::string_view kAtSeedRebindClause =
    "An @FILE:LINE line-seed rebinds to the innermost definition enclosing that line and answers for it, "
    "disclosing the rebound name as 'sym'.";

// §B6 M14: the batch verb's EXCLUSION count, DERIVED. batch's tools/list stanza named its exclusions in a
// hand-written parenthetical ("NOT the edit or quality_baseline verbs") that covered 4 of the verbs it
// actually refuses — exactly the kind of number that is only ever wrong because someone hand-counted it.
//
// The subtraction is now the WHOLE of it: every ADVERTISED verb, minus the set batch serves (mcpverbs.h's
// kBatchServedVerbs — the registry runBatchSub itself dispatches from). Verifier N1: M14's first version
// subtracted a further `- 1` "for batch itself", which DOUBLE-counted it — `batch` is advertised and is
// absent from kBatchServedVerbs, so the first subtraction has already excluded it, and the count came out
// 15 where 16 verbs actually refuse. That the assert passed is the tell: it pinned the wrong number, so it
// would have fired on a future CORRECT edit. The stanza's own prose lists the exclusions by name and lists
// SEVENTEEN of them (3 edit + quality_baseline + quality_delta + batch + the 10 whole-repo/cross-branch
// verbs + slice, the lane/tc-sliceat per-definition read not yet in the sweep), which is the arithmetic
// below and was never the number printed beside it.
//
// P17 (capture-audit 2026-09-04): slice and edit_check joined kBatchServedVerbs, so the count moves 17 → 15
// by the SAME subtraction — nothing here is hand-recounted, the assert is what pins the prose to it.
//
// The static_assert is the build-time tripwire; test/mcptranchecheck.sh's M14 arm is the runtime one, and
// it derives its expectation by ENUMERATION (it asks the live batch arm which verbs refuse and counts them)
// rather than by re-running this formula — a gate that restates the formula cannot catch the formula.
inline constexpr std::size_t kBatchExcludedCount = kMcpVerbCount - kBatchServedCount;
// lane/t10-mcp-coverage: 15 → 17 — `rank_by` and `affected` joined kMcpVerbTable; neither joined
// kBatchServedVerbs in this lane (a deliberate scope cut, not a structural one — both are read-only,
// single-path verbs and are reasonable batch candidates for a future lane).
static_assert( kBatchExcludedCount == 17,
               "the batch tools/list stanza spells kBatchExcludedCount in prose — a verb joined or left "
               "kMcpVerbTable / kBatchServedVerbs; update the stanza's number and this assert together" );

// V3/F4: how far kBatchExcludedCount moves when the git-backed verbs are omitted from tools/list. The
// subtraction is over the git-only verbs batch does NOT serve, because those are the ones sitting in the
// EXCLUDED half of the count; `owners` is git-only AND batch-served, so dropping it removes one from each
// side of the subtraction and leaves the difference alone. Derived from the two tables rather than written
// as "2" for the same reason M14's own count is derived: a hand-counted intersection is only ever wrong.
constexpr std::size_t mcpGitOnlyNotBatchServed() noexcept
{
    std::size_t notServed = 0;
    for( const mcprefuse::McpGitOnlyVerb& row : mcprefuse::kMcpGitOnlyVerbs )
    {
        bool served = false;
        for( const std::string_view batchVerb : kBatchServedVerbs )
        {
            if( std::string_view( row.verb ) == batchVerb ) { served = true; break; }
        }
        if( !served )
        {
            ++notServed;
        }
    }

    return notServed;
}
static_assert( mcpGitOnlyNotBatchServed() < kBatchExcludedCount,
               "every advertised verb would be batch-excluded once the git verbs are omitted — the two "
               "tables have drifted into overlap and the pruned batch count would be nonsense" );

// The number `batch`'s tools/list prose states, for a catalog that may or may not be pruned. Lives here,
// beside the arithmetic it depends on, so the tools/list assembly reads it rather than deciding it.
constexpr std::size_t mcpBatchExcludedCount( bool gitVerbsOmitted ) noexcept
{
    return gitVerbsOmitted ? kBatchExcludedCount - mcpGitOnlyNotBatchServed() : kBatchExcludedCount;
}

// finding #8: is `verb` one of the git-only omission set (mcprefusal.h's kMcpGitOnlyVerbs)? Shared by the
// served-list builder below, so "which verbs are git-only" has one answer rather than a second inline loop.
constexpr bool mcpIsGitOnlyVerb( std::string_view verb ) noexcept
{
    for( const mcprefuse::McpGitOnlyVerb& row : mcprefuse::kMcpGitOnlyVerbs )
    {
        if( verb == std::string_view( row.verb ) )
        {
            return true;
        }
    }
    return false;
}

// finding #8: the SERVED half of batch's tools/list description — the "each verb is one of for/grep/…/
// owners/cochange/…" slash-list — used to be a hand-copied literal that named `owners` unconditionally, even
// on a non-git pinned root where `owners` is itself OMITTED from tools/list (it is git-only AND
// batch-served — the one row mcpGitOnlyNotBatchServed's comment already calls out). Advertising, inside
// batch's own prose, a verb that tools/list does not otherwise advertise sends a caller looking for a tool
// this server does not offer here — the same class of dishonesty §B6 M14 fixed for the EXCLUDED half of
// this sentence, now applied to the served half. Built from kBatchServedVerbs (mcpverbs.h) rather than
// duplicated as a second literal, so the two cannot drift the way the hand-copied one did.
inline std::string mcpBatchServedVerbsList( bool gitVerbsOmitted )
{
    std::string out;
    bool        first = true;
    for( const std::string_view v : kBatchServedVerbs )
    {
        if( gitVerbsOmitted && mcpIsGitOnlyVerb( v ) )
        {
            continue;
        }
        if( !first )
        {
            out += "/";
        }
        out += v;
        first = false;
    }
    return out;
}

// "core, no-edit, full (profiles); analyze, rank_by, … (tools)" — every name --mcp-tools accepts, in table order, for the
// refusal that has to say what WOULD have been accepted.
inline std::string mcpToolSpecNames()
{
    std::string names;
    for( const McpToolProfile& profile : kMcpToolProfiles )
    {
        names += names.empty() ? "" : ", ";
        names += profile.name;
    }
    names += " (profiles); ";
    for( std::size_t toolIndex = 0; toolIndex < kMcpVerbCount; ++toolIndex )
    {
        names += toolIndex == 0 ? "" : ", ";
        names += kMcpVerbTable[ toolIndex ].name;
    }
    return names + " (tools)";
}

// A parsed `--mcp-tools=SPEC`: the mask it names, or why it was refused ("" = accepted).
struct McpToolSpec
{
    McpToolMask mask = 0;
    std::string refusal;
};

// One name out of SPEC: a profile's mask, one tool's bit, or 0 for a name that is neither.
inline McpToolMask mcpToolSpecTokenMask( std::string_view token ) noexcept
{
    for( const McpToolProfile& profile : kMcpToolProfiles )
    {
        if( token == profile.name )
        {
            return mcpProfileMask( profile.members );
        }
    }
    const std::size_t toolIndex = mcpToolIndex( token );
    return toolIndex < kMcpVerbCount ? McpToolMask{ 1 } << toolIndex : 0;
}

// Parse SPEC (argv — external input, so every rule is a VALIDATE, and a refusal names the fix). Names are unioned
// (`core,slice` is core plus slice); a name typed twice, an empty name and an unknown name are each refused.
inline McpToolSpec mcpParseToolSpec( std::string_view spec )
{
    McpToolSpec                   out;
    std::vector<std::string_view> seen;
    std::string_view              rest = spec;
    for( bool more = true; more; )
    {
        const std::size_t      comma = rest.find( ',' );
        const std::string_view token = rest.substr( 0, comma );
        more = comma != std::string_view::npos;
        rest = more ? rest.substr( comma + 1 ) : std::string_view{};

        const McpToolMask tokenMask = mcpToolSpecTokenMask( token );
        if( !VALIDATE( !token.empty(), "argv: a --mcp-tools list has a name between every pair of commas" ) )
        {
            out.refusal = "--mcp-tools=" + mcprefuse::cappedEcho( spec ) + " has an empty name (a stray comma); name tools or profiles: "
                        + mcpToolSpecNames();
        }
        else if( !VALIDATE( std::find( seen.begin(), seen.end(), token ) == seen.end(), "argv: each --mcp-tools name is given once" ) )
        {
            out.refusal = "--mcp-tools names '" + mcprefuse::cappedEcho( token ) + "' twice; name each tool or profile once";
        }
        else if( !VALIDATE( tokenMask != 0, "argv: every --mcp-tools name is a profile or a tool" ) )
        {
            std::vector<std::string_view> known;
            known.reserve( std::size( kMcpToolProfiles ) + kMcpVerbCount );
            for( const McpToolProfile& profile : kMcpToolProfiles )
            {
                known.push_back( profile.name );
            }
            for( const McpVerbInfo& verb : kMcpVerbTable )
            {
                known.push_back( verb.name );
            }
            const std::string near = mcprefuse::nearestName( known, token );
            out.refusal = "--mcp-tools: unknown tool '" + mcprefuse::cappedEcho( token ) + "'"
                        + ( near.empty() ? std::string{} : " (did you mean '" + near + "'?)" ) + "; valid names: " + mcpToolSpecNames();
        }
        if( !out.refusal.empty() )
        {
            out.mask = 0;
            return out;
        }
        seen.push_back( token );
        out.mask |= tokenMask;
    }
    ENSURES( out.mask != 0 && ( out.mask & ~kMcpAllToolsMask ) == 0, "an accepted spec names at least one tool, and only tools" );
    return out;
}

// ─── Protocol versions ───────────────────────────────────────────────────────────────────────
inline constexpr std::string_view kMcpLatestProtocolVersion = "2025-11-25";
inline constexpr std::string_view kMcpHttpFallbackProtocolVersion = "2025-03-26";
inline constexpr std::string_view kMcpServerInstructions =
    // fn074 two-step (2026-12-17): ranks 2-10 improve only from an anchor the agent confirmed (forgiven.h), and `given`
    // on `for`/`explore` is how it hands that anchor back. The schema names the argument but not WHEN to use it; this
    // clause does, once per session, on the one track a deferring host never withholds (see the H2H-Graft note below).
    "Map before reading files. Start a new task with explore; once you confirm a site, ask again with given set "
    "to it (it leads, its co-edits follow); use from_trace for an error; use impact plus "
    "uses before changing a symbol; run edit_check after an edit and quality_delta before declaring work "
    "done. Use batch for several independent read queries in one turn. Fetch bodies only after ranked "
    "retrieval. Counts marked as floors are not totals; zero means none found, not none exists. "
    // H2H-Graft (2026-09-07, taken from Graft's src/mcp/instructions.ts): a host that DEFERS tool schemas
    // hands the agent bare names and withholds descriptions, but this `instructions` string survives on its
    // own track — so it is the one channel that can tell the agent to load the verbs in ONE lookup instead of
    // paying a round trip per verb (33 verbs here; the deferral tax is the larger cost).
    "If these tools arrive deferred (names shown, schemas withheld), load them all in ONE lookup rather than "
    "one at a time.";
inline constexpr std::string_view kMcpProtocolVersions[] =
{
    kMcpLatestProtocolVersion,
    "2025-06-18",
    kMcpHttpFallbackProtocolVersion,
    "2024-11-05"
};

inline bool isMcpProtocolVersionSupported( std::string_view version ) noexcept
{
    for( const std::string_view supported : kMcpProtocolVersions )
    {
        if( version == supported )
        {
            return true;
        }
    }
    return false;
}

// ─── Transport policy (stdio vs the remote HTTP transport) ────────────────────────────────────────
// The JSON-RPC request handler (dispatchMcpLine) is shared byte-for-byte between the stdio loop and the
// HTTP server (mcpserver.h). The ONLY behavioural difference between the two transports lives in this
// struct — everything else (verb dispatch, output bytes, staleness, redaction) is transport-agnostic.
//   • pinnedRoot — empty over stdio (a request may name ANY path). Non-empty over the remote transport:
//     the listener serves exactly ONE workspace fixed at startup ("one listener =
//     ONE workspace"). A tools/call whose `path`/`paths` names a DIFFERENT tree is refused with a clean
//     error and NO index rebuild; an OMITTED path defaults to the pinned workspace.
//   • defaultRoot (D3/D4, X7) — stdio's own, SOFTER counterpart of pinnedRoot: non-empty only when
//     `ripwire <root> --mcp` was given a startup root (mutually exclusive with pinnedRoot — stdio never
//     sets pinnedRoot). An OMITTED path defaults to it for every verb, mirroring the HTTP default-to-pinned
//     step above; but unlike pinnedRoot, an EXPLICIT path naming a different tree is only refused for the 3
//     EDIT verbs (a read verb reaching across a sibling checkout is a feature stdio has always offered).
//   • editsAllowed — true over stdio (a co-located agent). false over the remote transport by default
//     (a remote agent editing local files is a categorically different trust
//     contract, so an edit verb is refused (file byte-identical) unless the operator opted in with
//     --allow-remote-edits, which also forces the bearer-token requirement.
//   • assumedRoot (R2a, the 2026-08-12 usage mine) — the SOFTEST tier, below defaultRoot: the shipped
//     install (`ripwire wrap …` → bare `--mcp`, no startup root) refused every omitted `path`, and the
//     mine shows a missing `path` is THE dominant MCP failure mode. But that server still has a root:
//     the directory its host launched it in (MCP hosts launch stdio servers in the workspace). Resolved
//     once at startup (getcwd, guarded — never "/" and never $HOME itself: a crawl of either is nobody's
//     workspace, so those keep the explicit-path refusal), consulted ONLY when a request omits `path`
//     AND no defaultRoot/pinnedRoot exists, and always DISCLOSED in the response envelope
//     (`_assumed_root`) — one-step-smart-defaults: the cheapest complete answer, said out loud.
//     Empty ⇒ the pre-R2a "every request names its own path" refusal, unchanged.
//   • pinnedRootHasGit (V3/F4) — meaningful ONLY beside a non-empty pinnedRoot: can the git-backed verbs
//     (mcprefusal.h's kMcpGitOnlyVerbs) answer about that workspace at all? Resolved ONCE at listener
//     startup (mcpserver.h) because the workspace is fixed for the listener's life and the probe forks git.
//     false ⇒ those verbs are OMITTED from tools/list and the omission is announced in `instructions`.
//     Defaults TRUE so every stdio path (which never pins) advertises the full catalog untouched — see
//     the omitGitVerbs comment in the tools/list branch for why omission is pinned-only.
//   - pinnedRootIsGitDir (finding #7) — meaningful ONLY when pinnedRootHasGit is false: does the workspace
//     sit INSIDE a git repo at all (`.git` present, `rev-parse --show-toplevel` succeeds) that simply has
//     no HEAD commit yet, versus not being a git repo in the first place? The two causes were collapsed
//     into one sentence ("this server's workspace is not a git repository") that is FALSE for the first
//     case — a `git init` with no commit IS a git repository, it has no HEAD, exactly the qualifier every
//     git-only verb's OWN refusal already carries ("not a git repository (or no HEAD commit)"). Resolved
//     ONCE at listener startup alongside pinnedRootHasGit (one more `git rev-parse` fork, only when the
//     first probe already failed — never on the common git-with-history path). Meaningless (left false)
//     when pinnedRootHasGit is true, since the disclosure it feeds is never rendered in that case.
struct McpDispatchPolicy
{
    std::string pinnedRoot;         // "" = stdio (no pinning); non-empty = the remote transport's fixed workspace key/root
    bool        editsAllowed = true;   // false = refuse the 3 edit verbs (remote default)
    std::string defaultRoot;        // "" = no stdio startup root given; else the canonicalized `ripwire <root> --mcp` root
    std::string assumedRoot;        // "" = no guessable root; else the canonicalized launch cwd (stdio, no startup root) — see above
    std::string noRootReason;       // #350: why assumedRoot is empty when the launch cwd was a home/system directory, else ""
    bool        pinnedRootHasGit = true;   // see above — only read when pinnedRoot is non-empty
    bool        pinnedRootIsGitDir = false;   // see above — only read when pinnedRootHasGit is false
    // r2-LO: the legend session this transport can hold, or null. The stdio loop owns one (one client, one line at a
    // time); the HTTP transport passes none, so every answer there keeps its legend inline and the resource read that
    // switches a stdio session to legend="ref" only serves text. See legenddict.h.
    legenddict::LegendSession* legendSession = nullptr;
    // lean-answers lane: whether that session OPENS on its first reducible answer (the stdio default) or only on a read of
    // ripwire://legend-dict (--mcp-legend=inline, the pre-lane posture). Read only where legendSession is set.
    bool                       legendOpensOnFirstAnswer = false;
    // --mcp-tools: bit i = kMcpVerbTable[ i ] is listed and callable. The whole catalog unless the flag narrowed it;
    // toolSpec is the flag's value as typed, rendered only under a subset (the refusal and the instructions note).
    McpToolMask toolMask = kMcpAllToolsMask;
    std::string toolSpec;
};

// canonicalize a root path for the workspace-pin comparison: realpath when it resolves, else the string
// as-is (a registered multi-root workspace KEY is not a filesystem path — it compares as its literal key).
inline std::string mcpCanonRoot( const std::string& root )
{
    char buf[ PATH_MAX ];
    if( os::realpath( root.c_str(), buf ) )
    {
        return std::string( buf );
    }
    return root;
}

// R2a: resolve the launch cwd as the bare stdio server's assumed root — see McpDispatchPolicy::
// assumedRoot for the contract. Guarded here, once: "/" and $HOME itself are nobody's workspace (a
// crawl of either is a mistake, not a smart default), and a getcwd failure degrades to "" — the
// pre-R2a missing-path refusal, never a guess.
//
// #350 layer 1 widened the guard from "/" and $HOME to every directory rootguard.h refuses (system trees, drive roots,
// the parent of the home directories), and keeps the REASON: `noRootWhy` receives the one-line "no project root"
// sentence, which the missing-path refusal then carries so a path-less request says why no root was assumed.
inline std::string mcpResolveAssumedRoot( std::string* noRootWhy = nullptr )
{
    std::string launchCwd = rootGuardCwd();   // not const: returned, and a const local cannot be moved out
    if( launchCwd.empty() )
    {
        return {};
    }
    std::string why = noProjectRootReason( launchCwd );
    if( !why.empty() )
    {
        if( noRootWhy != nullptr )
        {
            *noRootWhy = std::move( why );
        }
        return {};
    }
    return launchCwd;
}

// #350 layer 1, the explicit half: "" when `path` may be answered, else the "no project root" sentence. `path` is a
// directory, a file, or a registered `paths` workspace key (every member root is judged). A root equal to the server's
// own startup root (defaultRoot, or the --listen pinnedRoot) is honoured: that one a human chose. Defined after the
// workspace registry (mcpindex.h, via mcpverbs.h) so a key can be expanded to its roots.
inline std::string mcpExplicitNoRootReason( const McpDispatchPolicy& policy, const std::string& path )
{
    if( path.empty() )
    {
        return {};
    }
    const std::string pinnedCanon = policy.pinnedRoot.empty() ? std::string() : mcpCanonRoot( policy.pinnedRoot );
    const auto judge = [ & ]( const std::string& root ) -> std::string
    {
        const std::string canon = rootGuardCanon( root.c_str() );
        if( canon == policy.defaultRoot || ( !pinnedCanon.empty() && canon == pinnedCanon ) )
        {
            return {};
        }
        return noProjectRootReason( canon );
    };
    const auto wsIt = mcpWorkspaceRegistry().find( path );
    if( wsIt == mcpWorkspaceRegistry().end() )
    {
        return judge( path );
    }
    for( const WorkspaceRoot& r : wsIt->second )
    {
        if( std::string why = judge( r.real ); !why.empty() )
        {
            return why;
        }
    }
    return {};
}

// R2a: rebind an OMITTED `path` to the assumed root (the softest tier — a pre-composed refusal, both
// harder root tiers, and an explicit path all take precedence). Returns the disclosure sentence for the
// result envelope's `_assumed_root` sibling, or "" when nothing was assumed — the honesty rule: an
// assumed answer says it assumed.
inline std::string mcpAssumeRootIfOmitted( const McpDispatchPolicy& policy, std::string& path, bool priorRefusal )
{
    if( priorRefusal || !policy.pinnedRoot.empty() || !policy.defaultRoot.empty() || policy.assumedRoot.empty() || !path.empty() )
    {
        return {};
    }
    path = policy.assumedRoot;
    return "[assumed root: " + policy.assumedRoot + " — no path was given, so this answer is about the server's launch directory; pass path= to ask about another tree]";
}

// An envelope-sibling note fragment (the mcpReingestField shape): "" when there is nothing to say, else the JSON field
// `key` ready to splice — keeps the ternary out of the response assembly. Two keys use it: R2a's `_assumed_root` (the
// request omitted path= and the launch directory answered) and #350's `_memory_stop` (the index answering was cut by
// the memory guard — every answer from it carries the sentence, because the payloads other than the map have no header
// of their own to disclose the cut in, and the index is reused until the tree changes).
inline std::string mcpEnvelopeNoteField( std::string_view key, const std::string& note )
{
    if( note.empty() )
    {
        return {};
    }
    return ",\"" + std::string( key ) + "\":\"" + mcpdetail::jsonEscape( note ) + "\"";
}

// is `candidatePath` the workspace root itself, or STRICTLY inside it — a path-COMPONENT prefix, so a
// sibling directory that merely shares a text prefix (root "/repo" vs candidate "/repo-foo") never matches.
// `canonRoot` must already be canonicalized (mcpCanonRoot); `candidatePath` is canonicalized here so callers
// can pass the raw request argument straight through. Used by the stdio edit-verb workspace pin (X7): the
// containment check, not a hand-rolled string comparison, is what makes "outside the root" mean anything.
inline bool mcpPathInsideRoot( const std::string& canonRoot, const std::string& candidatePath )
{
    if( canonRoot.empty() )
    {
        return false; // an unset root contains nothing — never treat "" as "everywhere"
    }
    const std::string canonCandidate = mcpCanonRoot( candidatePath );
    if( canonCandidate == canonRoot )
    {
        return true;
    }
    const std::string prefix = canonRoot.back() == '/' ? canonRoot : canonRoot + "/";
    return canonCandidate.size() > prefix.size() && canonCandidate.compare( 0, prefix.size(), prefix ) == 0;
}

// The bare-stdio tier's OUT-OF-WORKSPACE edit, said out loud.
//
// The bare launch (`ripwire --mcp`, no startup root) serves the assumedRoot tier — the ONE tier the edit pin
// never enters, because the startup-root pin in dispatchMcpLine arms on `!policy.defaultRoot.empty()` and this
// launch leaves defaultRoot empty. Before this, an edit verb naming any tree outside the launch cwd was applied
// with the response carrying NOTHING: no refusal, no disclosure, and a receipt that echoed the out-of-root target
// as `"root"`, dressing the write as routine. Every truncation and degrade in this codebase is disclosed; an
// out-of-workspace write was not. This is that disclosure.
//
// It is deliberately a DISCLOSURE and not a refusal: the bare tier is the soft tier by design (see
// McpDispatchPolicy::assumedRoot — "the softest default"), the multi-root `paths` capability is a documented
// decision (the A11 arm of test/multirootcheck.sh), and a refusal here would remove the cross-tree form of it (a
// workspace with a member outside the launch directory) from the one tier that still allows it: the startup-root
// pin refuses such a workspace per member, naming the member (mcpOutOfWorkspaceMember). What is wrong on this tier
// is the SILENCE, and the silence is what this closes.
//
// The sentence names the directory that was written (mcpCanonRoot of the request's `path`), not the request's
// spelling: `../B`, `A/sub/../../B` and a symlink all read as three different trees to a caller who did not write
// them, and the receipt is the one place that must say which tree changed.
//
// Returns "" when there is nothing to say, else the sentence spliced into the envelope by textResult via
// mcpEnvelopeNoteField (the _assumed_root / _memory_stop sibling shape, so no caller parses a receipt to find it).
inline std::string mcpEditOutOfAssumedRootNote( const McpDispatchPolicy& policy, const std::string& path )
{
    // Only the bare tier HAS an assumed root, and only there can an out-of-root edit reach a receipt: both
    // pinned tiers refuse one outright (the remote workspace pin and the startup-root pin in dispatchMcpLine),
    // so on those tiers this note would be dead code describing something that cannot happen.
    if( policy.assumedRoot.empty() || !policy.pinnedRoot.empty() || !policy.defaultRoot.empty() || path.empty() )
    {
        return {};
    }

    const std::string remedy = " — the write was applied; start the server on the tree you mean to edit to have it pinned";

    // A `paths` workspace is a SYNTHETIC key (`mcpWorkspaceKey`: "root1\x1froot2\x1f"), never a filesystem
    // path, so containment is judged per MEMBER root. Judging the key itself would call every multi-root edit
    // "outside" — the defect the startup-root pin used to have and now avoids by judging per member,
    // mcpOutOfWorkspaceMember. Disclosing "some of this workspace is outside" is true; claiming
    // the edit's target is outside when one member contains it would be the same class of lie as the silence.
    if( const auto wsIt = mcpWorkspaceRegistry().find( path ); wsIt != mcpWorkspaceRegistry().end() )
    {
        for( const WorkspaceRoot& root : wsIt->second )
        {
            if( !mcpPathInsideRoot( policy.assumedRoot, root.real ) )
            {
                return "[out-of-workspace edit: this request names a workspace with a root outside the workspace the "
                       "server assumed at launch (" + policy.assumedRoot + "): " + root.real + remedy + "]";
            }
        }

        return {};   // every member root is inside the assumed workspace — a routine edit, said nothing about
    }

    if( mcpPathInsideRoot( policy.assumedRoot, path ) )
    {
        return {};   // in-root: the common case, and the one the absence half of this lane's gate asserts
    }

    return "[out-of-workspace edit: " + mcpCanonRoot( path ) + " is outside the workspace this server assumed at launch ("
           + policy.assumedRoot + ")" + remedy + "]";
}

// The stdio edit-verb workspace pin's KEY-BLIND blind spot: a `paths` request sets `path` to the synthetic
// workspace KEY (`mcpWorkspaceKey` in mcpindex.h — member real paths joined by '\x1f'), which is NOT a
// path, so `mcpPathInsideRoot` judged it as one and the FIRST-SORTED member decided for every other member.
// A workspace `[R/a, RR/z]` was therefore ADMITTED — and the edit silently rewrote the file in
// RR/z — whenever the member whose LABEL sorted first happened to be inside. Same lookup-then-iterate shape
// as mcpExplicitNoRootReason above (and hardenRequestRoot in mcpindex.h): resolve the key, then judge
// EACH member. Returns the offending member's real path, or "" when every member is inside.
//
// `tierRoot` may ITSELF be a key: `ripwire <R1> <R2> --mcp` sets defaultRoot = mcpCanonRoot( key )
// (mcpStdioPolicy), so comparing members against it as a PATH would refuse everything and turn a working
// multi-root start into an outage. When the tier root is a registered key, a member is inside when it is
// one of the roots this server was started on.
//
// This function answers "is any MEMBER an outsider", and nothing else. It does NOT admit a workspace: a SUBSET of
// the startup roots (`paths:[A,B]` on a server started on A, B and C) has no outsider and returns "" here, and
// mcpStartupRootRefusal then refuses it anyway, because the request's key is not the startup key. That refusal
// is INTENTIONAL and fails closed: a stdio server started on a workspace serves that workspace, and a different
// root set, even a smaller one, is a different workspace. Admitting subsets is a behavior change to take
// deliberately (it needs its own contract), not a fall-through of this member test.
inline std::string mcpOutOfWorkspaceMember( const std::string& tierRoot, const std::string& requestedKey )
{
    const auto tierIt = mcpWorkspaceRegistry().find( tierRoot );
    const auto reqIt  = mcpWorkspaceRegistry().find( requestedKey );
    if( reqIt == mcpWorkspaceRegistry().end() )
    {
        return {}; // not a workspace key — the caller's plain-path test owns this case
    }
    if( tierIt != mcpWorkspaceRegistry().end() )
    {
        for( const WorkspaceRoot& req : reqIt->second )
        {
            bool pinnedMember = false;
            for( const WorkspaceRoot& have : tierIt->second )
            {
                if( req.real == have.real ) { pinnedMember = true; break; }
            }
            if( !pinnedMember )
            {
                return req.real;
            }
        }
        return {};
    }
    for( const WorkspaceRoot& req : reqIt->second )
    {
        if( !mcpPathInsideRoot( tierRoot, req.real ) )
        {
            return req.real;
        }
    }
    return {};
}

// The startup-root tier's edit-verb refusal: "" when `path` may be edited, else the -32602 message. Two steps, in
// this order. (1) A `paths` workspace is judged per MEMBER (mcpOutOfWorkspaceMember) and the refusal NAMES the
// offender. (2) Whatever is left is judged as one whole path against the tier root, so a plain outside path keeps
// the shipped sentence byte for byte (mcprobustcheck pins it), and a `paths` key that is not the startup key (a
// subset of the startup roots, see mcpOutOfWorkspaceMember) is refused with that same sentence: no member is
// outside, so naming one would be false.
inline std::string mcpStartupRootRefusal( const std::string& tierRoot, const std::string& path )
{
    const std::string outMember = mcpOutOfWorkspaceMember( tierRoot, path );
    if( !outMember.empty() )
    {
        return "path outside workspace; start the server on that root or pass an absolute "
               "in-root path — this `paths` request includes a member outside it: " + outMember;
    }
    if( !mcpPathInsideRoot( tierRoot, path ) )
    {
        return "path outside workspace; start the server on that root or pass an absolute in-root path";
    }
    return {};
}

// The HTTP pinned-workspace refusal's sentence for a `path` that does not canonicalize to the pinned root. The
// refusal is correct and stays: a listener serves ONE workspace fixed at startup (mcpserver.h §2b), and the
// catalog's root properties (`pinnedRootHasGit`/`pinnedRootIsGitDir`) are resolved ONCE and fixed for its life, so
// admitting a different workspace per request would let tools/list describe a tree the call is not executing
// against. What the sentence must get right is the CONDITION: a `paths` KEY can never canonicalize (the unit
// separator is not a path), so telling it to "run a second server for the other tree" is wrong when every member
// sits under this one. A key gets the condition that is actually true; a single path keeps the shipped sentence
// byte for byte.
inline std::string mcpPinnedRootRefusal( const std::string& path )
{
    if( mcpWorkspaceRegistry().find( path ) != mcpWorkspaceRegistry().end() )
    {
        return "path is outside this server's workspace (this listener serves one fixed workspace, pinned at "
               "startup) — a `paths` workspace is not that workspace; pass the pinned path itself (or omit "
               "`path`), or use stdio if you need a per-request workspace";
    }
    return "path is outside this server's workspace (this listener serves one "
           "fixed workspace, pinned at startup) — omit `path` to use it, or run a "
           "second server for the other tree";
}

// is `name` one of the 3 side-effecting edit verbs? (the remote transport refuses these unless opted in).
//
// §H2 — this predicate ALSO gates the pre-dispatch required-field check in dispatchMcpLine, for one reason:
// these are the verbs where a missing argument is not a wrong ANSWER but a wrong WRITE. The three edit arms
// guarded `path` + `symbol` and never tested the PAYLOAD field, so an omitted new_body / text reached
// runEditVerb as an empty string and was APPLIED — replace_symbol_body with no new_body answered
// {"applied":…} and DELETED the definition from disk, on both transports. A read verb reaches the same
// missing-field message by FALL-THROUGH (only if no arm matched, i.e. only if every conjunct was
// remembered); for a write verb that is too late and too easy to forget, so the verdict is taken from the
// table (mcprefusal.h's kMcpRequiredFields, rendered by the SAME missingArgMsg the fall-through uses, so
// there is one wording in one place) BEFORE the dispatch chain — no getIndex(), no open, no byte written.
//
// Keyed on this predicate rather than written out as three more arm conjuncts because the conjunct list is
// exactly what drifted from the table, and because a FOURTH edit verb then inherits the check by joining
// the one list that already decides "does this write" — which as of the wave-1 sweep is literally true:
// isMcpEditVerb reads `kMcpVerbTable`'s own `McpVerbGroup::Edit` column, so "joining the list" is joining the
// registry. When this sentence was first written the predicate spelled the three names out and the claim was
// aspirational; see the sweep note at isMcpEditVerb. Deliberately NOT hoisted for the read verbs: the
// enumeration arm of test/mcpeditpresencecheck.sh shows all 27 other required-field cases already refuse
// correctly, and hoisting it for them would reorder refusals other gates pin (connect reports a bad
// `radius` before an absent `symbols`).
//
// So the edit arms below must NOT re-state the payload as a conjunct, and must never read an absent payload
// as "splice nothing". An OMITTED payload and an explicit `new_body:""` are the same refusal, on argPresent's
// emptiness contract — the meaning "present" already has for all 13 schema-typed string fields, and the one
// the table's own wording implies ("the complete, well-formed replacement definition"). An empty new_body is
// NOT read as a delete-the-body request: it is the mistyped/unset argument that used to delete bodies.
//
// ── ITEM A (pre-wave verifier, MED): the equivalence class is WIDER than "" ─────────────────────────────
//
// The ruling above was pinned as "present" == `!newBody.empty()`, so anything of size >= 1 passed it — and a
// WHITESPACE-ONLY payload still deleted the definition and reported {"applied":…}: `new_body:" "`, `"\n"`,
// `"\t"`, `"   \n\t  "` each replaced `int alpha( int x ) { return x + 1; }` with a blank line, on stdio AND
// over HTTP with --allow-remote-edits. The verifier is right that this is the same finding: the class the §H2
// ruling belongs to is "a payload that carries NO DEFINITION", and the table's own words for the field are
// "the complete, well-formed replacement definition". Nothing whose every character is invisible is that.
//
// THE RULING, and its bright line. A payload carries content iff it has at least ONE code point that occupies
// a visible column. NUL is deliberately not its own case: a payload of NULs is no more a definition than a
// payload of spaces, and a client that reached `U+0000` for a definition has the same unset-argument bug.
// (A NUL *inside* real content is untouched — the rule is about payloads that are ENTIRELY invisible, never
// about individual bytes. This comment SPELLS the character rather than containing one; see the F3 note in
// src/infra/blanktext.h for what the literal byte cost.)
//
// An INVALID UTF-8 byte counts as CONTENT, and so does an unassigned (Cn) code point: garbage bytes are a
// different problem with a different fix, and silently widening a write refusal to cover them would blame this
// field. The asymmetry is deliberate and it has a direction — over-refusing costs a rejected write the caller
// sees in a named refusal and can retry; under-refusing DELETES a definition and reports success.
//
// ── WAVE-1 VERIFIER (F2, MED) + (F3, MED) — MOVED to src/infra/blanktext.h ─────────────────────────────────────
//
// The derived blank-code-point TABLE, the two UTF-8 walks over it (hasVisibleContent / blankPayloadSpelling)
// and the two verifier findings that shaped them now live in **src/infra/blanktext.h**, included at the top of this
// file. §S3 (capture-audit-4) found `--note-add` answering the SAME "present but carries nothing" question
// with a THIRD, weaker predicate, so the rule was hoisted out of this MCP server rather than copied again.
// The ruling ABOVE and the SCOPE below are MCP's and stay here; the table is text machinery and is not.
//
// SCOPE — the three PAYLOAD fields only (`new_body`, `text`), never the read verbs' required strings. That is
// not timidity, it is that the widening would be WRONG for them: `pattern:" "` is a legitimate literal search
// for a space, and `symbol:" "` / `task:" "` / `file:" "` / `handle:" "` already refuse truthfully with the
// spelling echoed ("symbol not found: ' '") — a second sentence for a case already refused correctly is noise.
// insert_before/insert_after are ruled the SAME as replace even though inserting whitespace is benign
// (they only insert): a per-verb carve-out at a write seam is how the next one gets forgotten, and "the text
// to insert" is not a description of a blank.
// ── WAVE-1 SWEEP (this lane): the guard that was never wired to the table it already has ─────────────────
//
// This predicate used to spell the three names out as a disjunction, immediately under a comment claiming that
// "a FOURTH edit verb then inherits the check by joining the one list that already decides 'does this write'".
// The claim was false: the list a new verb joins is `kMcpVerbTable`, which has declared `McpVerbGroup::Edit`
// for exactly these three since A4-S2 — the disjunction here was a SECOND list, and the one a fourth verb
// would not be in. That matters more than the usual duplicate-table complaint because this predicate is the
// sole gate on THREE safety decisions: the remote transport's edit refusal (`!policy.editsAllowed`), the
// off-workspace-root refusal for writes, and §H2's pre-dispatch required-field check. A fourth edit verb added
// to the registry would have shipped with none of them, writing to disk over an un-opted-in remote transport
// with an unchecked payload — which is §H2 and the remote-edit contract, both, in one omission.
//
// So the verdict now comes from the registry's own group column. Same answer today (asserted below), and a new
// row tagged Edit inherits all three guards by existing.
inline bool isMcpEditVerb( std::string_view name ) noexcept
{
    for( const McpVerbInfo& verb : kMcpVerbTable )
    {
        if( name == verb.name )
        {
            return verb.group == McpVerbGroup::Edit;
        }
    }

    return false;   // an unadvertised name is not a write — the unknown-tool refusal owns that request
}

// how many registry rows are tagged Edit? The tripwire below is a FLOOR, not a count, and it only fires in
// the dangerous direction: a fourth edit verb raises the number and passes, while DELETING the group tag or
// downgrading a write verb to Read drops it and fails the build — and that drift would silently open all three
// guards named above, with no test failing, because every gate on this surface names the verbs it probes.
consteval std::size_t mcpEditVerbCount() noexcept
{
    std::size_t editVerbCount = 0;
    for( const McpVerbInfo& verb : kMcpVerbTable )
    {
        if( verb.group == McpVerbGroup::Edit )
        {
            ++editVerbCount;
        }
    }

    return editVerbCount;
}

static_assert( mcpEditVerbCount() >= 3,
               "fewer than 3 kMcpVerbTable rows are tagged McpVerbGroup::Edit — isMcpEditVerb reads that tag, "
               "and a write verb that loses it loses the remote-edit refusal, the workspace check AND the §H2 "
               "payload-presence check at once. A FOURTH edit verb raises this floor; nothing lowers it." );

// V3/F4: is this server's catalog PRUNED of the git-backed verbs (mcprefusal.h's kMcpGitOnlyVerbs)? Both
// methods that touch the catalog read this ONE predicate — `initialize` announces the omission and
// `tools/list` performs it — because a catalog that omits without announcing, or announces without
// omitting, is worse than either.
//
// PINNED-ONLY, and the scope is the whole argument. A pinned listener serves ONE workspace and REFUSES a
// `path` naming a different tree, so "this workspace has no git" and "these verbs cannot answer for any
// request this server will accept" are the same statement. Every stdio server — bare, or with a
// `ripwire <root> --mcp` startup root — still answers read verbs about ANY path the caller names, so its
// git verbs CAN succeed and omitting them would advertise LESS than the truth, which is the same class of
// dishonesty as advertising more. Contract gate: test/mcptoolprunecheck.sh, arms (A)/(F)/(G).
inline bool mcpOmitsGitVerbs( const McpDispatchPolicy& policy ) noexcept
{
    return !policy.pinnedRoot.empty() && !policy.pinnedRootHasGit;
}

// ── --mcp-tools: the subset this server lists, and the three places a subset must speak for itself ─────────────
// A subset is in force iff the mask is not the whole catalog: `--mcp-tools=full` and no flag at all are the same
// server, byte for byte.
inline bool mcpToolSubsetActive( const McpDispatchPolicy& policy ) noexcept
{
    return policy.toolMask != kMcpAllToolsMask;
}

// Is `name` (a tool, or a dispatch alias such as pack_task) enabled by --mcp-tools? Independent of the git-only
// omission (mcpOmitsGitVerbs): that one only hides verbs that could not answer, and they still dispatch.
inline bool mcpToolEnabled( const McpDispatchPolicy& policy, std::string_view name ) noexcept
{
    for( const mcprefuse::McpVerbAlias& alias : mcprefuse::kMcpVerbAliases )
    {
        if( name == alias.alias )
        {
            name = alias.target;
        }
    }
    const std::size_t toolIndex = mcpToolIndex( name );
    return toolIndex < kMcpVerbCount && ( ( policy.toolMask >> toolIndex ) & 1u ) != 0;
}

// How many tools tools/list carries: the subset, less any git-only verb a pinned non-git listener omits.
// Without a subset this is kMcpVerbCount, the number every unknown-tool refusal has always printed.
inline std::size_t mcpAdvertisedToolCount( const McpDispatchPolicy& policy ) noexcept
{
    if( !mcpToolSubsetActive( policy ) )
    {
        return kMcpVerbCount;
    }
    std::size_t listedCount = 0;
    for( const McpVerbInfo& verb : kMcpVerbTable )
    {
        const bool gitOmitted = mcpOmitsGitVerbs( policy ) && mcpIsGitOnlyVerb( verb.name );
        listedCount += ( mcpToolEnabled( policy, verb.name ) && !gitOmitted ) ? 1 : 0;
    }
    ENSURES( listedCount <= kMcpVerbCount );
    return listedCount;
}

// ── --mcp-tools: the instructions a subset serves ─────────────────────────────────────────────────────────────
// kMcpServerInstructions tells an agent to call seven tools by name. Under a subset that leaves one out, that text
// would send the agent to a tool this server refuses, so a subset serves the SAME text rebuilt from the sentences
// below, keeping only the ones whose tool is listed. When every tool it names is listed (the `core` profile, and
// `full`), the text is kMcpServerInstructions byte for byte.
struct McpInstructionHint
{
    std::string_view tool;
    std::string_view sentence;
};
inline constexpr McpInstructionHint kMcpInstructionHints[] = {
    { "explore",       "Start a new task with explore; once you confirm a site, ask again with given set to it (it leads, its co-edits follow)." },
    { "from_trace",    "Use from_trace for an error." },
    { "impact",        "Use impact before changing a symbol." },
    { "uses",          "Use uses to see its read/write/import sites." },
    { "edit_check",    "Run edit_check after an edit." },
    { "quality_delta", "Run quality_delta before declaring work done." },
    { "batch",         "Use batch for several independent read queries in one turn." },
};
// The text around the tool-naming middle, cut out of the constant itself so the two can never disagree.
inline constexpr std::size_t      kMcpInstructionsMiddleAt = kMcpServerInstructions.find( " Start a new task with explore;" );
inline constexpr std::size_t      kMcpInstructionsTailAt   = kMcpServerInstructions.find( "Fetch bodies only after ranked retrieval." );
static_assert( kMcpInstructionsMiddleAt != std::string_view::npos && kMcpInstructionsTailAt != std::string_view::npos
                   && kMcpInstructionsMiddleAt < kMcpInstructionsTailAt,
               "kMcpServerInstructions changed shape: re-cut kMcpInstructionsMiddleAt/TailAt and re-check kMcpInstructionHints" );

// Every tool the instructions' middle names has a hint row, and every hint row's tool is a real tool: the subset
// text drops exactly the sentences whose tool is hidden, so a tool named in the middle with no row would survive.
consteval bool mcpInstructionHintsCoverTheMiddle() noexcept
{
    const std::string_view middle = kMcpServerInstructions.substr( kMcpInstructionsMiddleAt, kMcpInstructionsTailAt - kMcpInstructionsMiddleAt );
    for( const McpVerbInfo& verb : kMcpVerbTable )
    {
        const std::string_view name = verb.name;
        if( name == "for" )
        {
            continue;   // the English preposition: the text uses it as a word ("for an error"), never as the tool
        }
        bool named = false;
        for( std::size_t at = middle.find( name ); at != std::string_view::npos; at = middle.find( name, at + 1 ) )
        {
            const char before = at == 0 ? ' ' : middle[ at - 1 ];
            const char after  = at + name.size() < middle.size() ? middle[ at + name.size() ] : ' ';
            const auto isWordChar = []( char c ) { return strkern::isAsciiLower( c ) || c == '_'; };
            named = named || ( !isWordChar( before ) && !isWordChar( after ) );
        }
        bool hinted = false;
        for( const McpInstructionHint& hint : kMcpInstructionHints )
        {
            hinted = hinted || hint.tool == name;
        }
        if( named != hinted )
        {
            return false;
        }
    }
    return true;
}
static_assert( mcpInstructionHintsCoverTheMiddle(),
               "kMcpInstructionHints must have one row for each tool kMcpServerInstructions names, and no other" );

inline std::string mcpInstructionsText( const McpDispatchPolicy& policy )
{
    bool everyHintListed = true;
    for( const McpInstructionHint& hint : kMcpInstructionHints )
    {
        everyHintListed = everyHintListed && mcpToolEnabled( policy, hint.tool );
    }
    if( everyHintListed )
    {
        return std::string( kMcpServerInstructions );
    }
    std::string text( kMcpServerInstructions.substr( 0, kMcpInstructionsMiddleAt ) );
    for( const McpInstructionHint& hint : kMcpInstructionHints )
    {
        if( mcpToolEnabled( policy, hint.tool ) )
        {
            text += " ";
            text += hint.sentence;
        }
    }
    text += " ";
    text += kMcpServerInstructions.substr( kMcpInstructionsTailAt );
    return text;
}

// The subset announces itself in `instructions` ("" without one): how many tools are listed, the flag that chose
// them, and what a description naming an unlisted tool means. Descriptions are written for the full catalog (a
// cross-reference, and batch's "other N advertised verbs" count, read against all of it), and this sentence is
// what keeps them true under a subset.
inline std::string mcpToolSubsetNote( const McpDispatchPolicy& policy )
{
    if( !mcpToolSubsetActive( policy ) )
    {
        return {};
    }
    return " TOOL SUBSET: this server lists " + std::to_string( mcpAdvertisedToolCount( policy ) ) + " of "
         + std::to_string( kMcpVerbCount ) + " tools (--mcp-tools=" + policy.toolSpec
         + "). Descriptions are written for all " + std::to_string( kMcpVerbCount )
         + "; calling a tool not listed here is refused with the flag that enables it"
         + ( mcpToolEnabled( policy, "batch" ) ? ", and batch still serves its own sub-verbs." : "." );
}

// The tools/call refusal for a tool the subset leaves out ("" when the tool is enabled, or is not a tool at all —
// the unknown-tool refusal owns that). Names the restart that enables it, and the batch sub-query that answers it
// now when batch is listed and serves that verb.
inline std::string mcpHiddenToolRefusal( const McpDispatchPolicy& policy, std::string_view name )
{
    if( name.empty() || mcpToolEnabled( policy, name ) )
    {
        return {};
    }
    std::string_view tool = name;
    for( const mcprefuse::McpVerbAlias& alias : mcprefuse::kMcpVerbAliases )
    {
        tool = ( name == alias.alias ) ? std::string_view( alias.target ) : tool;
    }
    if( mcpToolIndex( tool ) == kMcpVerbCount )
    {
        return {};
    }
    const bool batchServesIt = mcpToolEnabled( policy, "batch" )
                            && std::find( std::begin( kBatchServedVerbs ), std::end( kBatchServedVerbs ), tool ) != std::end( kBatchServedVerbs );
    return "tool '" + std::string( name ) + "' is not enabled on this server: it lists " + std::to_string( mcpAdvertisedToolCount( policy ) )
         + " of " + std::to_string( kMcpVerbCount ) + " tools (--mcp-tools=" + policy.toolSpec + "). Restart it with --mcp-tools="
         + policy.toolSpec + "," + std::string( tool ) + " or --mcp-tools=full"
         + ( batchServesIt ? ", or ask for it now as a batch sub-query: queries=[{\"verb\":\"" + std::string( tool ) + "\",…}]" : std::string{} );
}

// tools/list under a subset: the full catalog's JSON with the unlisted stanzas removed. A FILTER over the one
// place tools/list writes its tools (gitOnlyStanza's posture), so a subset never carries a second copy of a
// description that could drift. Returns `resp` untouched without a subset — the default's bytes are the default's.
//
// Every stanza is an object `{"name":"…",…}` written by this file, so the scan needs only brace depth and string
// state, and each object's name is its first field.
inline std::string mcpFilterToolsList( std::string resp, const McpDispatchPolicy& policy )
{
    static constexpr std::string_view kToolsOpen = "\"tools\":[";
    static constexpr std::string_view kNameOpen  = "{\"name\":\"";
    const std::size_t                 open       = resp.find( kToolsOpen );
    if( !mcpToolSubsetActive( policy ) || open == std::string::npos )
    {
        return resp;
    }
    const std::size_t arrayAt = open + kToolsOpen.size();
    std::string       kept;
    std::size_t       objectAt = arrayAt;
    std::size_t       at       = arrayAt;
    int               depth    = 0;
    bool              inString = false;
    for( ; at < resp.size() && !( depth == 0 && !inString && resp[ at ] == ']' ); ++at )
    {
        const char c = resp[ at ];
        if( inString )
        {
            at += ( c == '\\' ) ? 1 : 0;
            inString = c != '"';
            continue;
        }
        inString = c == '"';
        depth += ( c == '{' ) ? 1 : ( c == '}' ) ? -1 : 0;
        if( c == '{' && depth == 1 )
        {
            objectAt = at;
        }
        if( c == '}' && depth == 0 )
        {
            const std::string_view object( resp.data() + objectAt, at + 1 - objectAt );
            const bool opensWithName = object.starts_with( kNameOpen );
            ASSUME( opensWithName, "every tools/list stanza this file writes opens with its name" );
            const std::size_t nameEnd = object.find( '"', kNameOpen.size() );
            ASSUME( nameEnd != std::string_view::npos, "every tools/list stanza this file writes closes its name string" );
            if( mcpToolEnabled( policy, object.substr( kNameOpen.size(), nameEnd - kNameOpen.size() ) ) )
            {
                kept += kept.empty() ? "" : ",";
                kept += object;
            }
        }
    }
    return resp.substr( 0, arrayAt ) + kept + resp.substr( at );
}

// ── r2-LO: the legend session's two MCP surfaces ─────────────────────────────────────────────────────────────
// The two resources: the dictionary's core (reading it switches a stdio session to legend="ref") and the whole thing.
inline constexpr std::string_view kMcpLegendDictUri     = "ripwire://legend-dict";
inline constexpr std::string_view kMcpLegendDictFullUri = "ripwire://legend-dict/full";

// The stdio server's legend session: one per process (one client, one request line at a time — runMcp's loop).
inline legenddict::LegendSession& mcpStdioLegendSession()
{
    ASSUME_SAME_THREAD( "the stdio request loop is the one thread that dispatches, and so the one that reads or writes the session" );
    static legenddict::LegendSession session;
    return session;
}

// The `initialize` pointer, only where a session can exist (stdio). Kept short: hosts may truncate instructions past
// ~1 KB (Graft's measured constraint), and this rides every session start. dictv= names the version a ref answer's
// <about dictv=> repeats, so a reader can tell two server builds apart.
inline std::string mcpLegendPointer( const McpDispatchPolicy& policy )
{
    if( policy.legendSession == nullptr )
    {
        return {};
    }
    if( !policy.legendOpensOnFirstAnswer )   // --mcp-legend=inline: the pre-lane pointer, byte for byte
    {
        return " Legends: each answer defines its own attributes until this session reads the resource ripwire://legend-dict "
               "once (dictv=" + legenddict::dictionaryVersion() + "); after that answers list rows first, carry a definition "
               "only the first time the session meets it, and end with <about legend=\"ref\"/>. legend:\"compact\" on a call "
               "that takes it keeps that answer's legend inline.";
    }
    return " Legends: the session's first answer defines its own attributes inline (dictv=" + legenddict::dictionaryVersion()
           + "); later answers list rows first, carry a definition only the first time the session meets it, and end with "
           "<about legend=\"ref\"/>; ripwire://legend-dict/full holds every definition. legend:\"compact\" on a call "
           "that takes it keeps that answer's legend inline.";
}

// One resources/list row.
inline void appendLegendResource( std::string& out, std::string_view uri, std::string_view name, std::string_view description )
{
    out += "{\"uri\":\"";
    out += uri;
    out += "\",\"name\":\"";
    out += name;
    out += "\",\"mimeType\":\"text/plain\",\"description\":\"";
    out += description;
    out += "\"}";
}

// resources/list: the two dictionary resources. Plain text, one definition per line.
inline std::string mcpLegendResourcesList( const std::string& id )
{
    std::string out = "{\"jsonrpc\":\"2.0\",\"id\":";
    out += id;
    out += ",\"result\":{\"resources\":[";
    appendLegendResource( out, kMcpLegendDictUri, "legend_dict",
                          "The legend dictionary's core. Read it once: this session's answers then list rows first and carry each "
                          "definition only the first time the session meets it." );
    out += ',';
    appendLegendResource( out, kMcpLegendDictFullUri, "legend_dict_full",
                          "Every definition any answer can carry (the whole dictionary). Reading it also switches the session, and "
                          "answers then carry no definitions at all." );
    out += "]}}";
    return out;
}

// resources/read: serve one of the two, and — on a transport that holds a session — record that it was served.
inline std::string mcpLegendResourceRead( const std::string& id, std::string_view uri, legenddict::LegendSession* session )
{
    const bool isCore = uri == kMcpLegendDictUri;
    const bool isFull = uri == kMcpLegendDictFullUri;
    if( !VALIDATE( isCore || isFull, "a client names the resource" ) )
    {
        return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":-32002,\"message\":\""
             + mcpdetail::jsonEscape( "resource not found: '" + std::string( uri ) + "' — this server serves "
                                      + std::string( kMcpLegendDictUri ) + " and " + std::string( kMcpLegendDictFullUri ) )
             + "\"}}";
    }
    const std::string text = isFull ? legenddict::fullDictionaryText() : legenddict::coreDictionaryText();
    if( session != nullptr )
    {
        if( isFull ) { session->serveAll(); }
        else         { session->serveCore(); }
    }
    return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":{\"contents\":[{\"uri\":\"" + std::string( uri )
         + "\",\"mimeType\":\"text/plain\",\"text\":\"" + mcpdetail::jsonEscape( text ) + "\"}]}}";
}

// The closed-set and present-but-blank value refusals of a tools/call, in the order they were checked inline: the first that applies
// is the refusal (mcprefuse::badValueRefusal's sentence), "" when none does. Lifted out of dispatchMcpLine (integration-1218: the
// explain_rank, given and task checks met there and pushed its complexity past main's); each check is the inline one, unchanged.
struct McpValueArgs
{
    std::string_view legend;          bool legendPresent  = false;
    std::string_view explain;         bool explainPresent = false;
    std::string_view given;           bool givenPresent   = false;
    std::string_view task;            bool taskOptional   = false;   // situational_awareness / edit_check with `task` present
    std::string_view rows;            bool rowsPresent    = false;
    std::string_view sections;        bool sectionsPresent = false;
};

inline std::string mcpValueRefusal( const McpValueArgs& v )
{
    // P1 (L7): `legend` is a closed set on every verb that declares it — an unknown value is refused, never read as the default.
    // F9/F11 (V2): ABSENT and PRESENT-BUT-EMPTY are two different requests — `legend:""` is refused with the unknown-value case.
    if( ( v.legendPresent && v.legend.empty() ) || ( !v.legend.empty() && v.legend != "compact" && v.legend != "full" && v.legend != "ref" ) )
    {
        return mcprefuse::badValueRefusal( "legend", v.legend );
    }
    // explain_rank is a CLOSED set (head, all), the CLI --explain-rank[=all] twin; present-but-empty refuses, as `rows` does
    if( v.explainPresent && v.explain != "head" && v.explain != "all" )
    {
        return mcprefuse::badValueRefusal( "explain_rank", v.explain );
    }
    if( v.givenPresent && v.given.find_first_not_of( " \t," ) == std::string_view::npos )
    {
        return mcprefuse::badValueRefusal( "given", v.given );
    }
    // LIKELY TO CHANGE TOO: on situational_awareness / edit_check `task` is optional, so present-but-blank must refuse rather than read as
    // absent (the answer would silently drop the list the caller asked for), as `given` does above.
    if( v.taskOptional && v.task.find_first_not_of( " \t\r\n" ) == std::string_view::npos )
    {
        return mcprefuse::badValueRefusal( "task", v.task );
    }
    // MR1: `rows` is a CLOSED set (lines, elements) — the CLI's cli.h validateRows, the same refusal `legend` speaks above
    if( v.rowsPresent && v.rows != rw::rowlines::kRowsLines && v.rows != rw::rowlines::kRowsElements )
    {
        return mcprefuse::badValueRefusal( "rows", v.rows );
    }
    // L2 (round-1 lever B1): `sections` is the CLI --sections= twin's closed set (cli.h sectionsListBad); `sections:""` refuses (F9/F11)
    if( v.sectionsPresent && sectionsListBad( v.sections ) )
    {
        return mcprefuse::badValueRefusal( "sections", v.sections );
    }
    return {};
}

// the result of handling one JSON-RPC request line — shared by both transports.
struct McpDispatchResult
{
    std::string resp;                 // the JSON-RPC response bytes (no framing) — empty + isNotification for a notification
    bool        isNotification = false;   // true ⇒ a JSON-RPC notification: NO reply is sent (stdio skips; HTTP → 202)
    std::string timingVerb;           // the method, refined to the tool name for tools/call (MEASURE-FIRST timing attribution)
};

// Handle ONE JSON-RPC request line and build its response. This is the SINGLE request-handling path both
// the stdio loop (runMcp) and the HTTP server (runMcpHttp, mcpserver.h) route through, so a given JSON-RPC
// body returns byte-identical bytes regardless of transport ("the
// JSON-RPC layer is byte-identical; only the transport wrapper is new"). `policy` carries the only
// transport-specific behaviour (workspace pinning + edit refusal). Never throws — a bad path / OOM must
// not std::terminate a long-lived server.
inline McpDispatchResult dispatchMcpLine( const std::string& line, int topK, bool stable, bool noRedact,
                                          const McpDispatchPolicy& policy )
{
    McpDispatchResult out;
    {
        // ── §H3: the FRAMING GATE — before a single field is read out of this frame ─────────────────────────
        //
        // A truncated frame used to be DISPATCHED, because the key-position scanner happily reads a complete
        // `params` out of a cut-off envelope: a mid-stream `replace_symbol_body` with no closing brace REWROTE
        // THE FILE, a `tools/list` with no closing brace returned a full successful listing, and the truncated
        // tail at EOF was refused with a cause about a field whose value was sitting in the bytes. See
        // mcpjson.h's checkFrame for the scan and for why it is a completeness gate, not a second parser.
        //
        // Placed in the SHARED handler, so stdio (where the edit verbs live and where `ripwire wrap claude`
        // runs) gets the check the HTTP transport got for free from Content-Length. Answered with id:null on
        // purpose: JSON-RPC 2.0 requires a null id whenever the id could not be reliably detected, and in a
        // frame we have just judged un-whole no field is reliable — including that one.
        if( const mcpdetail::FrameCheck frame = mcpdetail::checkFrame( line );
            frame.shape != mcpdetail::FrameShape::Object )
        {
            const mcprefuse::McpFrameRefusal fr = mcprefuse::frameRefusal( frame.shape, frame.got );
            out.resp = "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":" + std::to_string( fr.code )
                     + ",\"message\":\"" + mcpdetail::jsonEscape( fr.message ) + "\"}}";
            return out;
        }

        const mcpdetail::RawId rid = mcpdetail::findRawId( line );

        // §B6 M6a/M7: `method` is read for its SHAPE first. A present-but-wrong-typed method (`"method":5`) used
        // to read as ABSENT and land on `-32700 "parse error"` — a JSON document that parsed perfectly, told its
        // sender their writer was broken. Absent and wrong-shaped are now two different sentences, both naming
        // the field, both from mcprefusal.h's row for it.
        const mcpdetail::RawValue methodRaw = mcpdetail::findRawValue( line, "method" );
        const std::string         method    = methodRaw.isQuoted ? mcpdetail::findString( line, "method" ) : std::string{};

        std::string timingVerb = method;   // refined to the tool name inside the tools/call branch

        // JSON-RPC 2.0: a message with a method but WITHOUT an "id" key is a NOTIFICATION — replying is
        // forbidden (every MCP client sends notifications/initialized right after initialize; answering it
        // with an error breaks handshakes). A literal id:null still gets a reply (the key was present).
        // An envelope with no usable method is NOT a notification — a notification is defined by its method —
        // so it falls through to the two envelope refusals below and is answered, and the server stays alive.
        if( !rid.hasId && !method.empty() )
        {
            out.isNotification = true;
            out.timingVerb     = timingVerb;
            return out;
        }

        const std::string id = rid.token;
        std::string       resp;

        const bool omitGitVerbs = mcpOmitsGitVerbs( policy );   // V3/F4 — read once; both methods must agree

        // the envelope's own two shape/presence faults, checked once for all three methods.
        const McpObjectArg paramsArg = mcpObjectArg( line, "params" );
        if( methodRaw.isPresent && !methodRaw.isQuoted )
        {
            resp = "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":-32600,\"message\":\""
                 + mcpdetail::jsonEscape( mcprefuse::badValueRefusal( "method", methodRaw.text ) ) + "\"}}";
        }
        else if( !methodRaw.isPresent )
        {
            resp = "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":-32600,\"message\":\""
                 + mcpdetail::jsonEscape( mcprefuse::missingEnvelopeField( "method" ) ) + "\"}}";
        }
        else if( !paramsArg.refusal.empty() )
        {
            resp = "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":-32600,\"message\":\""
                 + mcpdetail::jsonEscape( paramsArg.refusal ) + "\"}}";
        // §B6 M11: `ping` — the one utility method both advertised protocol versions define, and the server
        // answered it with "method not found". A client using it as a liveness probe concludes the server is
        // broken. The spec's contract is exactly this: an empty result object, no params read, no side effect.
        }
        else if( method == "ping" )
        {
            resp = "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":{}}";
        }
        // r2-LO: the legend dictionary, as MCP resources (the `resources` capability `initialize` announces).
        else if( method == "resources/list" )
        {
            resp = mcpLegendResourcesList( id );
        }
        else if( method == "resources/read" )
        {
            const McpStringArg uriArg = mcpStringArg( paramsArg.span, "uri" );
            if( !uriArg.refusal.empty() )
            {
                resp = "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":-32602,\"message\":\""
                     + mcpdetail::jsonEscape( uriArg.refusal ) + "\"}}";
            }
            else
            {
                resp = mcpLegendResourceRead( id, uriArg.value, policy.legendSession );
            }
        }
        else if( method == "initialize" )
        {
            // W3FIX H3: the key lookups are TOP-LEVEL-only now (mcpjson.h's findKeyValuePos), and
            // protocolVersion is the ONE argument that legitimately lives one level down — the spec puts it at
            // `params.protocolVersion`. Spelled as two explicit reads (the spec position first, then a
            // top-level fallback for the clients that flatten it) rather than as an any-depth mode every other
            // caller would then have to reason about.
            const std::string initParams  = paramsArg.span;   // §B6 M7: the SHAPE-checked span (a wrong-typed `params` refused above)

            // §B6 M11: a WRONG-TYPED protocolVersion (`protocolVersion:5`) used to read as ABSENT, because
            // findString returns "" for a non-string value — so the server silently negotiated its latest
            // version for a client that had asked for something it could not even parse. That is the exact
            // absent-vs-wrong-shape collapse M7 fixed one level up the envelope, surviving on the one field
            // the envelope's own handshake reads. Both positions are shape-checked (spec position first, then
            // the top-level fallback for clients that flatten it), and a present-but-not-a-string value is
            // REFUSED with the domain and the value as typed instead of being answered around.
            //
            // An unknown but well-formed STRING version still negotiates the latest supported one — that is
            // the spec's own handshake behaviour ("If the server does not support the requested version, it
            // MUST respond with a version it does support"), and it is not the finding.
            const McpStringArg nestedVerArg = mcpStringArg( initParams, "protocolVersion" );
            const McpStringArg lineVerArg   = nestedVerArg.value.empty() && nestedVerArg.refusal.empty()
                                            ? mcpStringArg( line, "protocolVersion" )
                                            : McpStringArg{};
            if( !nestedVerArg.refusal.empty() || !lineVerArg.refusal.empty() )
            {
                resp = "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":-32602,\"message\":\""
                     + mcpdetail::jsonEscape( !nestedVerArg.refusal.empty() ? nestedVerArg.refusal : lineVerArg.refusal )
                     + "\"}}";
            }
            else
            {
                const std::string requestedVersion = !nestedVerArg.value.empty() ? nestedVerArg.value : lineVerArg.value;
                const std::string_view negotiatedVersion = isMcpProtocolVersionSupported( requestedVersion )
                                                         ? std::string_view( requestedVersion )
                                                         : kMcpLatestProtocolVersion;
                resp = "{\"jsonrpc\":\"2.0\",\"id\":" + id +
                       ",\"result\":{\"protocolVersion\":\"" + std::string( negotiatedVersion ) +
                       "\",\"serverInfo\":{\"name\":\"ripwire\",\"version\":\"" + mcpdetail::jsonEscape( rw::kRipwireVersionLabel )   // the --version label
                       + "\"},\"capabilities\":{\"tools\":{},\"resources\":{}},"
                       "\"instructions\":\"" + mcpdetail::jsonEscape( mcpInstructionsText( policy )   // V3/F4: the; --mcp-tools: only hints for listed tools
                                                    + mcpLegendPointer( policy )   // r2-LO: the session dictionary, where a session exists
                                                    + mcpToolSubsetNote( policy )   // --mcp-tools: a subset announces itself
                                                    + mcprefuse::gitOnlyOmissionNote( [ & ]( std::string_view verb ) { return omitGitVerbs && mcpToolEnabled( policy, verb ); },
                                                                                      policy.pinnedRootIsGitDir ) ) + "\"}}";  // omission announces itself, finding #7: qualified by which cause it is
            }
        }
        else if( method == "tools/list" )
        {
            // §B6 M4: is `path` actually REQUIRED of this caller? Only when this server cannot supply a root
            // itself — no `ripwire <root> --mcp` startup root and no pinned remote workspace. That is the
            // DEFAULT shipped install (`ripwire wrap claude` passes no startup root), which is why every
            // `required` omitting `path` was wrong for almost every real deployment; but it is not a constant,
            // and a schema that declared it unconditionally would be newly wrong for the rooted server. Each
            // server answers for itself.
            //
            // V4: the try is here for the same reason as the one in the tools/call branch, which states the
            // invariant — a bad path or an OOM must not std::terminate a long-lived server. This branch was
            // outside it, and it is the single LARGEST allocation the server ever makes: one ~60 KB string
            // built by concatenating 30 verb stanzas, two of which (`exemplar`'s spliced selection rule and
            // `batch`'s std::to_string count) allocate again mid-expression. Those were the two sites the
            // verifier named as pre-existing; they are covered here, at the statement that owns them.
            //
            // Honest limit, stated rather than implied: the fallback below itself allocates, so this converts
            // "terminate on OOM" into "reply -32603 on OOM unless even a ~90-byte string cannot be built". It
            // is not a total no-allocation guarantee and does not claim to be — it is the same guarantee the
            // tools/call try already provides, now covering the branch that allocates the most.
            try
            {
            // R2a: assumedRoot joins the "can this server supply a root itself?" question — the M4
            // principle ("path is required exactly when this server cannot supply a root") is unchanged;
            // what changed is that the bare-`--mcp` stdio server now usually CAN (its launch cwd), so the
            // shipped install's schema stops demanding a field the dispatch no longer needs. The guarded
            // cases (cwd = "/" or $HOME ⇒ assumedRoot stays empty) keep declaring it required, truthfully.
            const bool pathIsRequired = policy.defaultRoot.empty() && policy.pinnedRoot.empty() && policy.assumedRoot.empty();
            const std::size_t batchExcluded = mcpBatchExcludedCount( omitGitVerbs );   // V3/F4
            // A4-R7: descriptions trimmed to decision-relevant content (when to use / what it answers /
            // the one non-obvious caveat) — cut repeated boilerplate ("Reach for this...", restated XML
            // shape agents don't need to CHOOSE the verb) that every connected agent paid for at session
            // start. Parameter schemas and every verb name are unchanged.
            resp = "{\"jsonrpc\":\"2.0\",\"id\":" + id +
                   ",\"result\":{\"tools\":["
                   // §B6 M10: the ORDER claim is split into its two true halves. \"ranked by PageRank\" was true of
                   // MEMBERSHIP (which symbols make the top-K) and false of the EMITTED order (this server runs the
                   // stable ordering, so rows come out grouped by file in a byte-stable order, not rank-descending).
                   // The header stanza's order= attribute names the emitted order; k= is absent under it, so an
                   // agent that wants the rank must read membership, not row position.
                   "{\"name\":\"analyze\",\"description\":\"Architecture map for a directory: signatures and the call graph for the top symbols. Use when landing cold, before reading files ('for' for a task, find_symbol for one symbol). MEMBERSHIP is the PageRank top-K; rows come in stable file-grouped order (order=), not rank order; files=/symbols=/shown= and ambiguous=/unresolved= gauge completeness.\","
                   + mcprefuse::toolMetadataFor( "analyze", pathIsRequired ) + "},"
                   // lane/t10-mcp-coverage: the MCP twin of --rank-by=pagerank|authority|hub|rrf|churn|churn-decay.
                   // Same map `analyze` serves (same MEMBERSHIP/ORDER split), a different ranking SIGNAL.
                   "{\"name\":\"rank_by\",\"description\":\"The SAME architecture map 'analyze' serves, ranked by a different signal instead of plain PageRank. rank_by = pagerank (default; unbiased, so it can differ from 'analyze' on a tree with uncommitted changes), authority (core APIs), hub (entrypoints) or rrf (all three fused). churn/churn-decay are valid CLI --rank-by= values this tool REFUSES for now: they mine git history through a path this server does not build yet; use the CLI (ripwire <dir> --rank-by=churn). Attributes follow 'analyze'.\","
                   + mcprefuse::toolMetadataFor( "rank_by", pathIsRequired ) + "},"
                   "{\"name\":\"find_symbol\",\"description\":\"A symbol's 1-hop neighborhood: the symbol (with a fetch_body handle) plus direct callers (calledBy) and callees (calls). Transitive reach: 'impact'; read/write/import sites: 'uses'. JSON; both arrays are FLOORS and the payload says why. valueRefs/valueCallees: value uses (tables, args), not a proven call. " + std::string( kAtSeedDocClause ) + "\","
                   + mcprefuse::toolMetadataFor( "find_symbol", pathIsRequired ) + "},"
                   "{\"name\":\"find_referencing_symbols\",\"description\":\"Direct (1-hop) callers of a symbol, each with a fetch_body handle. Transitive blast radius: 'impact'; read/write/import sites: 'uses'. JSON; calledBy is a FLOOR and the payload says why; declined_calls: same-named calls left unbound; valueRefs: value uses (tables, args), not a proven call; neither is in count.\","
                   + mcprefuse::toolMetadataFor( "find_referencing_symbols", pathIsRequired ) + "},"
                   // verifier N8: limit/offset are DECLARED here because they are HONORED (mcpPageArgs →
                   // pageWindow, the same trio the CLI --grep applies). This was the only paged CLI verb whose
                   // MCP twin disclosed capped:true at 100 hits with no knob to raise or walk past it.
                   "{\"name\":\"grep\",\"description\":\"Trigram literal search; each hit annotated with its enclosing symbol (which function/class it is in). Hits carry text; enclosing rows a fetch_body handle. in=any lifts the span tiering (default: the tightest non-empty tier; the rest rides as suppressed_comment/suppressed_string). limit/offset page the hits (first 100). hits_capped means total is a floor.\","
                   + mcprefuse::toolMetadataFor( "grep", pathIsRequired ) + "},"
                   "{\"name\":\"cochange\",\"description\":\"Files that historically change together with this file — the co-edit partners. dep_capable=false (sh/md/json/binary) or no_file_edges (Go, Java) makes surprising undefined, not a finding. The root names the mined window.\","
                   + mcprefuse::toolMetadataFor( "cochange", pathIsRequired ) + "},"
                   // §B6 M15 / verifier N5: top_k is the budget knob this verb's own est_tokens disclosure implies. It
                   // was hardcoded to 8 with no way to ask for less, on the one MCP verb that can return ~180 KB,
                   // while the CLI --recall began honoring --top-k in this round's Wave 1.
                   "{\"name\":\"memory_recall\",\"description\":\"Most relevant memory notes / docs for a task, full text — the few that matter, not the whole corpus. path = the docs/memory dir. top_k = 1..1000 (default 6), refused outside that band; budget_tokens (default 8000) SHAPES the bodies to fit like the CLI --recall's --max-tokens, never refusing; the header discloses max_tokens= and every cut.\","
                   + mcprefuse::toolMetadataFor( "memory_recall", pathIsRequired ) + "},"
                   "{\"name\":\"situational_awareness\",\"description\":\"The 5 things to know about a diff, as JSON: blast_radius, tests_to_run, forgotten (usual co-change partners missing from this diff), hotspot_alert, modules_touched. diff/files default to 'git diff HEAD'; files is a comma-separated STRING (an array is refused rather than read as absent). limit/offset page blast_radius and forgotten only (default: every row). " + std::string( kTestRowJsonShapeClause ) + "\","
                   + mcprefuse::toolMetadataFor( "situational_awareness", pathIsRequired ) + "},"
                   "{\"name\":\"mentions\",\"description\":\"Docs (markdown plans/designs) that name a code symbol in a backtick. " + std::string( kAtSeedRebindClause ) + "\","
                   + mcprefuse::toolMetadataFor( "mentions", pathIsRequired ) + "},"
                   "{\"name\":\"for\",\"description\":\"Task-lens ranked, signatures-only inventory of the building blocks most relevant to a task (cx=complexity, in=reuse-count). budget_tokens = an optional soft row target. The header carries route= (which ranker answered), confidence=/margin_pct= (low means a starting point, not an answer) and lens= (columns this dialect does not measure).\","
                   + mcprefuse::toolMetadataFor( "for", pathIsRequired ) + "},"
                   "{\"name\":\"lego\",\"description\":\"Interface-to-impls view for ONE named interface/base: its method contract plus EVERY implementor (own-language only), each with file path. Use when implementing against a KNOWN interface ('for' sprays top interfaces for a task).\","
                   + mcprefuse::toolMetadataFor( "lego", pathIsRequired ) + "},"
                   + mcprefuse::gitOnlyStanza( omitGitVerbs, "{\"name\":\"owners\",\"description\":\"Bus-factor: recency-weighted (6-month half-life) author ownership per file. at= is the commit computed at (+dirty = the tree differed). " + std::string( kAtSeedRebindClause ) + "\","
                   + mcprefuse::toolMetadataFor( "owners", pathIsRequired ) + "}," ) +
                   // EDIT verbs — symbol-addressed writes. The safety contract IS the feature: any refusal leaves the file byte-identical.
                   "{\"name\":\"replace_symbol_body\",\"description\":\"Replace a symbol's ENTIRE definition (signature through closing brace) with new_body — splices over the full def span, preserving every byte outside it verbatim; new_body must be a complete, well-formed definition. One trailing newline folds (trailing_newline_folded). REFUSES, file byte-unchanged, when: not found (lists nearest names), ambiguous (lists file:line candidates; retry with 'file'), the index is stale (call any read verb first), the target is a SYMLINK, or a concurrent write it detects (the file is re-hashed just before the atomic rename; a write in that last gap is not caught). symbol accepts @FILE:LINE. The receipt's span is the POST-EDIT byte range, not the region overwritten.\","
                   + mcprefuse::toolMetadataFor( "replace_symbol_body", pathIsRequired ) + "},"
                   "{\"name\":\"insert_before_symbol\",\"description\":\"Insert text immediately BEFORE a symbol's definition (its first byte); padded to the file's own blank-line seam (separator_padded=N). Same refusal contract as replace_symbol_body; symbol accepts @FILE:LINE. The receipt's span is the POST-EDIT range of the inserted text; replaced_bytes is always 0.\","
                   + mcprefuse::toolMetadataFor( "insert_before_symbol", pathIsRequired ) + "},"
                   "{\"name\":\"insert_after_symbol\",\"description\":\"Insert text immediately AFTER a symbol's definition (past its final byte, which is preserved exactly); padded to the file's own blank-line seam (separator_padded=N); one trailing newline folds (trailing_newline_folded). Same refusal contract as replace_symbol_body; symbol accepts @FILE:LINE. The receipt's span is the POST-EDIT range of the inserted text; replaced_bytes is always 0.\","
                   + mcprefuse::toolMetadataFor( "insert_after_symbol", pathIsRequired ) + "},"
                   // T4 lazy-body verb — the read verbs return signatures + a stable `handle`; fetch the full body ONLY when needed.
                   "{\"name\":\"fetch_body\",\"description\":\"Full (or partial-range) source of a symbol's definition, addressed by the stable `handle` a read verb attached to it (bodies on request, not by default). start_line/end_line: optional, 1-based, INCLUSIVE, BODY-RELATIVE (line 1 = the def's first line), clamped; the response reports start_line/end_line/total_lines/partial. Refuses a malformed, stale or unresolvable handle; overloads sharing a handle add ambiguous_handle, never the wrong body.\","
                   + mcprefuse::toolMetadataFor( "fetch_body", pathIsRequired ) + "},"
                   // ─── flagship-reflex verbs: the write-moment (exemplar), the before-you-call-it-done (quality_delta/quality_baseline), and the is-it-safe-to-change (impact/uses/path) reflexes an MCP-only agent otherwise cannot reach.
                   // §B6 M13: the selection rule is exemplar.h's kExemplarSelectionRule, SPLICED IN rather than
                   // paraphrased — this stanza used to describe an ordering the selector does not use.
                   "{\"name\":\"exemplar\",\"description\":\"BEFORE writing a function / method / class / struct / interface / variable, get the repo's single best-in-class instance of that kind to imitate — signature AND full body. The pick is chosen by ROLE, NEVER by text similarity to your task (complexity ceiling, then tested, fan-in, simplicity); the answer's legend gives the full order and low_confidence=/over_ccx_bar=.\","
                   + mcprefuse::toolMetadataFor( "exemplar", pathIsRequired ) + "},"
                   "{\"name\":\"quality_delta\",\"description\":\"Your PR self-check, run every time you think a change is DONE — pairs with the CLI-only --test-gate (names the tests to run + the untested blast radius; not MCP-exposed) to form the pre-PR gate. Reports ONLY what your tree made WORSE vs baseline, in 16 kinds (complexity, verbosity, nesting, params, new duplication/dead code/public API, error-masking, short-horizon churn, helper clone, stub/TODO, defect shape, tangle, class/file coupling, super-linear, perf hints). new-symbol rows never gate, except defect-shape format-arity/npos-wrap/unsigned-wrap, a new function at the ceiling and a tangled new function; sev=minor never gates; acked findings hide until worse. Baseline: git HEAD, or a fresh pinned .ripwire_quality_baseline; at= names it (+dirty: tree differed).\","
                   + mcprefuse::toolMetadataFor( "quality_delta", pathIsRequired ) + "},"
                   "{\"name\":\"quality_baseline\",\"description\":\"PIN the quality floor: writes .ripwire_quality_baseline stamped with the current git HEAD sha, snapshotting every kind quality_delta reports except coupling. Call once before non-trivial work; quality_delta then compares against it instead of HEAD. Writes a file: skip it for a quick pre-push check.\","
                   + mcprefuse::toolMetadataFor( "quality_baseline", pathIsRequired ) + "},"
                   // §B6 M4: limit/offset are DECLARED here because they are HONORED (mcpPageArgs → pageWindow),
                   // which is what the legend has always instructed. Before this they were undeclared and
                   // silently ignored, so the two answers were byte-identical with and without them.
                   "{\"name\":\"impact\",\"description\":\"IS IT SAFE TO CHANGE X? — the TRANSITIVE blast radius of a symbol via calls, nearest first (d= hop depth), then PageRank. Use before modifying or deleting a symbol; find_referencing_symbols is direct callers only, 'uses' adds read/write/import sites. Call edges are name-based, so reaches= is a FLOOR: a strong lead, not a proof. limit (default 40) and offset page the listing.\","
                   + mcprefuse::toolMetadataFor( "impact", pathIsRequired ) + "},"
                   "{\"name\":\"uses\",\"description\":\"The STATICALLY RESOLVABLE use-sites of a symbol, not just calls: role (call | read | write | import | extends), file:line, and enclosing symbol. Use before renaming. symbol = the bare name, the union across same-named defs (file:name narrowing is CLI-only); an @FILE:LINE seed serves the enclosing definition's sites. count=0 is a real answer; counts_floor=1 marks count= as a FLOOR.\","
                   + mcprefuse::toolMetadataFor( "uses", pathIsRequired ) + "},"
                   // lane/t10-mcp-coverage: the MCP twin of --affected=F1,F2|SYM — WHICH TESTS TO RUN before a PR.
                   "{\"name\":\"affected\",\"description\":\"WHICH TESTS TO RUN for a change — test files that transitively reach the changed files/symbols, ranked by evidence (edited > partner-named > hop distance). seeded_by= says whether files read as paths or symbols; a test file named in files gets seed_kind=test, not subtracted. script_gates_unmodelled= discloses test/*.sh runners the call-graph walk cannot see, never counted in tests=/reached=.\","
                   + mcprefuse::toolMetadataFor( "affected", pathIsRequired ) + "},"
                   "{\"name\":\"path_between\",\"description\":\"Does A REACH B, and HOW? — the shortest directed CALL path between two symbols, hop-by-hop. reachable=0 is a valid 'not reachable' answer: call edges are name-based, so a missing dynamic/callback edge can hide a real path.\","
                   + mcprefuse::toolMetadataFor( "path_between", pathIsRequired ) + "},"
                   // --connect: the N-symbols-how-do-they-relate reflex (R7-lean description by design: one sentence, when-to-use + what-it-answers).
                   "{\"name\":\"connect\",\"description\":\"When a task touches 2..16 named symbols, returns the minimal subgraph RELATING them - terminals, the fewest joining intermediaries (with signatures), and call edges in true direction - finding the shared-caller joins a directed path_between cannot; unrelated symbols are reported honestly in <unconnected>. radius = undirected hop bound, 1..12 (default 6), refused outside that band.\","
                   + mcprefuse::toolMetadataFor( "connect", pathIsRequired ) + "},"
                   // L4 — the one-call orientation front door + B11 verb parity. `explore` is
                   // the SAME handler as the CLI --pack-task; the older name `pack_task` still dispatches (tools/call
                   // name=="pack_task" works) but is not separately advertised here — see mcp.h's kMcpVerbTable comment.
                   "{\"name\":\"explore\",\"description\":\"ONE-call task orientation: the routed+anchored ranking, full bodies of the top hits, their 1-hop callers, field notes, and tests_to_run — ALL under one deterministic byte budget, in a fixed section order (ranking > bodies > callers > notes > tests) that degrades gracefully and reports every truncation. Replaces the for -> fetch_body -> find_referencing_symbols -> memory_recall dance. ALIAS: tools/call name='pack_task' (not listed). budget_tokens = soft target (default 16000, hard; 6000/agent under partition). partition = 2..16 (refused outside that band) FANS OUT to N agents: a shared core plus N minimally-overlapping slices carved along the call graph's own communities, budget_tokens per agent; check overlap_max/split. " + std::string( kTestRowJsonShapeClause ) + "\","
                   + mcprefuse::toolMetadataFor( "explore", pathIsRequired ) + "},"
                   "{\"name\":\"from_trace\",\"description\":\"Paste a stack trace / sanitizer report / compiler error and get it mapped onto indexed symbols, ranked INNERMOST-first: the parsed <trace> frame map, the ranked suspects' signatures, and the innermost in-corpus symbol's FULL body. Out-of-corpus frames are counted, never ranked (in_corpus = suspects + merged + unresolved). A failing-test trace also gets a test_hop block (labelled heuristic) reaching the source behind the assertion.\","
                   + mcprefuse::toolMetadataFor( "from_trace", pathIsRequired ) + "},"
                   "{\"name\":\"edit_check\",\"description\":\"Just edited a symbol? Did its CONTRACT (param count + publicness) change vs git HEAD, and which 1-hop callers are NOW INCOMPATIBLE with the new arity by fixed-arity evidence (not a guess — every folded definition disagrees)? This is call sites worth OPENING, not a proof: call edges are matched by NAME, so a same-named callee this tool does not index can flag a caller that never touches the edited symbol at all, and a clean tree can carry a nonzero incompatible= with nothing edited. status: unchanged / new-symbol / contract-change; callers= is a FLOOR. WHOLE diff: quality_delta. at= = the commit compared. limit/offset page the unflagged caller rows only. PRE-APPLY PREVIEW: new_body checks an unwritten replacement (in memory, preview=1); one that does not parse or define the symbol is refused.\","
                   + mcprefuse::toolMetadataFor( "edit_check", pathIsRequired ) + "},"
                   // The cross-branch + dark-content verbs. Read-only git plumbing, no index
                   // coupling for the first two (they read OTHER refs' blobs, which the index never ingested).
                   + mcprefuse::gitOnlyStanza( omitGitVerbs, "{\"name\":\"whereis\",\"description\":\"WHERE DOES THIS CONTENT LIVE? Which branch's tree defines or mentions a symbol, HEAD first, with on-head=0 naming the case this verb exists for: content that lives only on a branch (a finished fix stranded on 1 of 30 refs). kind=def rows are parsed (HEAD's from the index, other refs' from their blob); kind=text is a def-like line not parsed. symbol accepts @FILE:LINE; kind = optional ref-name substring filter (filter=); limit/offset page the hits (first 60). at= is HEAD's sha; +dirty = changed paths read from the working tree. Single-root.\","
                   + mcprefuse::toolMetadataFor( "whereis", pathIsRequired ) + "}," ) +
                   mcprefuse::gitOnlyStanza( omitGitVerbs, "{\"name\":\"stray_content\",\"description\":\"Per branch: the lines its own divergent work AUTHORED (vs its merge-base with HEAD) that the live line does NOT have. Verdicts (unmerged+superseded+merged+unknown=refs): v=unmerged is genuinely absent; v=superseded means the live line re-implemented it, the case `git cherry` cannot see; merged branches are omitted and counted; v=unknown could NOT be analysed (no merge-base). Line-granular, not semantic. kind = optional ref-name substring filter (filter=). Single-root.\","
                   + mcprefuse::toolMetadataFor( "stray_content", pathIsRequired ) + "}," ) +
                   "{\"name\":\"flags\",\"description\":\"WHAT IS BUILT BUT DARK here — the answer to 'why don't I see feature X?'. Harvests header ifndef/define gates, CMake option() and getenv reads: kind, DEFAULT, guarded size, read sites. Lexical: the in-repo default, never your build's value. kind = optional gate-name filter (filter=). symbol = a GATE NAME switches to the FLIP lens: what becomes live, who holds it, what it reaches, which tests cover it; an unknown gate is refused with near-misses. limit/offset page read sites (first 8) and flip context rows (first 25), never gate rows.\","
                   + mcprefuse::toolMetadataFor( "flags", pathIsRequired ) + "},"
                   "{\"name\":\"doc_drift\",\"description\":\"WHICH OF THIS REPO'S DOC CLAIMS ARE NOW FALSE. Checks every markdown file's CHECKABLE anchors (file:line refs, backticked symbols, `= N` constants, `[N]` extents) against the live index and returns ONLY those that no longer hold. Use BEFORE trusting a doc you did not just write. Under-reports by design (checked + unchecked = anchors); an AUTHOR-DATED anchor counts in dated=, not drift=. kind = optional doc-path filter (filter=).\","
                   + mcprefuse::toolMetadataFor( "doc_drift", pathIsRequired ) + "},"
                   // lane/tc-sliceat — the ARISE def-use slice (the CLI --slice contract verb-for-verb; sliceBundleText is the ONE emitter both surfaces call).
                   "{\"name\":\"slice\",\"description\":\"WHERE IS THIS VARIABLE DEFINED AND USED inside one function — NAME-BASED intra-procedural def-use rows of one variable inside ONE uniquely-resolved definition (the ARISE slicer, arXiv:2605.03117). symbol alone lists the sliceable locals; add var (or SYM:VAR) for per-line rows. flow=back|fwd|both adds the TRANSITIVE data-flow slice, bounded by depth (1..32, default 8; flow_truncated discloses a cut). @FILE:LINE seeds resolve. reach=cfg (C-family, Python) or reach=linear elsewhere. Served: C/C++/ObjC (+CUDA/Metal), Python, JS/TS, Go, Java, Rust; other languages refuse loudly. Single-root.\","
                   + mcprefuse::toolMetadataFor( "slice", pathIsRequired ) + "},"
                   // A4-R3 batch — one-turn context sweep: N read sub-queries in ONE round-trip, merged + deduped.
                   "{\"name\":\"batch\",\"description\":\"ONE-TURN CONTEXT SWEEP: answer up to 16 heterogeneous READ sub-queries in a single call (the deterministic $0 counterpart of a parallel-search agent). queries = array over the SAME path: {verb, ...args} objects, or the CLI --batch file's \\\"verb:arg\\\" strings (\\\"callers:escapeXml\\\"); each verb is one of " + mcpBatchServedVerbsList( omitGitVerbs ) + " (plus the ALIASES callers=find_referencing_symbols and callees=find_symbol) with its own args. The other " + std::to_string( batchExcluded ) + " advertised verbs are NOT batchable: the 3 edit verbs, quality_baseline, quality_delta, batch, situational_awareness, memory_recall, connect, explore (and its alias pack_task), from_trace, " + mcprefuse::batchGitOnlyExcludedNames( omitGitVerbs ) + "flags, doc_drift, rank_by, affected. Answers come IN ORDER as <q i verb ok>, verbatim in CDATA; a failing sub-query is an inline ok=0 err= entry and never fails the batch; identical payloads dedup; over 16 caps honestly.\","
                   + mcprefuse::toolMetadataFor( "batch", pathIsRequired ) + "}"
                   "]}}";
            resp = mcpFilterToolsList( std::move( resp ), policy );   // --mcp-tools: the subset (unchanged without one)
            }
            catch( ... )
            {
                resp = "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":-32603,\"message\":\"internal error\"}}";
            }
        }
        else if( method == "tools/call" )
        {
            // A3-F6/A4-F26: the tool `name` and EVERY per-verb argument (path/symbol/file/task/…) are scoped to
            // the request's params span so an envelope-level string — most notably a string request-id equal to
            // a key literal (id:"path", or id:"name") — can no longer shadow the real argument. `name` lives at
            // params level (spec: {"params":{"name":..,"arguments":{..}}}), OUTSIDE `arguments`, so it is scoped
            // to `params` directly rather than to `args` (which prefers the narrower `arguments` object) or, as
            // before this fix, to the whole raw `line` (which left it reading the envelope, unscoped). args/params
            // are "" when there is no params object ⇒ every arg reads absent ⇒ the verb's own missing-args error
            // path fires (the pre-F6 whole-line scan is gone for every other arg; this closes the same gap for `name`).
            // §B6 M7: `name` and `arguments` through the SAME guarded readers every other field uses. Both were
            // on the bare findString/findObject path, and both collapsed present-but-wrong-shaped onto absent:
            // `"name":5` was reported as "missing required field: name" (a field the caller DID send), and a
            // wrong-typed `arguments` — a number, or the common host bug of a STRING of JSON — was SILENTLY
            // IGNORED, falling back to the `params` scope so the caller's `path` disappeared and the verb
            // answered about the default startup root. The scope selection (prefer `arguments`, else `params`)
            // is spelled here now instead of inside a helper that could not refuse.
            const std::string  params   = paramsArg.span;
            const McpObjectArg argsArg  = mcpObjectArg( params, "arguments" );
            const std::string  args     = argsArg.isPresent ? argsArg.span : params;
            const McpStringArg nameArg  = mcpStringArg( params, "name" );            // params-level, before arguments — the tool selector
            const std::string  name     = nameArg.value;
            if( !name.empty() )
            {
                timingVerb = name; // MEASURE-FIRST: attribute the wall to the actual verb
            }
            // ── W3FIX H5: every STRING argument through the ONE guarded reader ─────────────────────────────
            //
            // Verifier N11 wired mcpStringArg into `files` and stopped there, so thirteen sibling fields kept
            // the bare findString path and kept ACCEPTING-AND-IGNORING a wrong-shaped value: `diff:["a","b"]`
            // read as absent and situational_awareness answered about the working-tree git diff and reported it
            // clean with total confidence (the N11 finding, one field over), and `kind`/`symbol` on whereis /
            // stray_content / flags / doc_drift / owners silently dropped a non-string filter.
            //
            // `strArg` is the seam: it reads through mcpStringArg and REMEMBERS the first refusal, so adding a
            // string argument inherits the shape check instead of inheriting the bug. Declaration order below
            // IS the reporting order when a request carries two bad shapes — deterministic, and the same on
            // both arms because the order is the table's, not the reader's.
            //
            // §B6 M7: the accumulator is SEEDED with the envelope's own two shape faults, so they are reported
            // ahead of any argument's — `name` decides which verb's fields are even judged, and a wrong-shaped
            // `arguments` means every argument read below is about the wrong scope, so naming an argument first
            // would send the caller to fix the wrong thing.
            std::string shapeRefusal = !nameArg.refusal.empty() ? nameArg.refusal : argsArg.refusal;
            const auto  strArg = [ & ]( const char* field ) -> std::string
            {
                const McpStringArg a = mcpStringArg( args, field );
                if( shapeRefusal.empty() && !a.refusal.empty() )
                {
                    shapeRefusal = a.refusal;
                }
                return a.value;
            };

            std::string       path    = strArg( "path" );     // may be REBOUND to a workspace key by `paths` below (A11)
            os::normalize_path_arg( path.data() );             // intake: the program's path spelling, once
            std::string       assumedRootNote;                // R2a: non-empty ⇒ path was defaulted to the launch cwd; disclosed by textResult (declared here so the lambda captures it)
            std::string       outOfWorkspaceNote;             // non-empty ⇒ a bare-tier edit's target is outside the assumed root; disclosed by textResult
            const std::string symbol  = strArg( "symbol" );
            const std::string pattern = strArg( "pattern" );
            const std::string file    = strArg( "file" );
            const std::string task    = strArg( "task" );
            const std::string type    = strArg( "type" );     // lego verb: the interface/base name
            const std::string rankByArg = strArg( "rank_by" ); // lane/t10-mcp-coverage: rank_by verb's ranking-signal selector
            // F9/F11 (train 10, CodeRabbit 4056211646) — the defect `sections` and `legend` below already carry
            // the fix for, one field over. ABSENT and PRESENT-BUT-EMPTY are two different requests, and
            // `rankByArg.empty()` alone collapses them: `rank_by:""` read as "omitted" and answered pagerank at
            // exit 0, where the CLI's own `--rank-by=` refuses ("--rank-by: unknown value ''"). A schema default
            // applies to an OMITTED field, never to one that is present and outside the closed set. Same raw
            // reader every other MCP argument's shape check uses.
            const bool rankByIsPresent = mcpdetail::findRawValue( args, "rank_by" ).isPresent;
            const std::string sections = strArg( "sections" ); // L2: `for`'s <lego>/<compose> stub opt-back-in (CLI --sections= twin)
            // F9/F11 (V2, mirrored from `legend` below): ABSENT and PRESENT-BUT-EMPTY are two different
            // requests — `sections.empty()` alone collapses them, so `sections:""` was silently read as the
            // default (no restore) instead of refusing the way the CLI's own `--sections=` (empty value)
            // refuses. Caught by independent review before this ever shipped.
            const bool sectionsIsPresent = mcpdetail::findRawValue( args, "sections" ).isPresent;
            // MR1 (owner ruling 168): `for`'s row form, the CLI --rows= twin (forrowsform.h): "lines" or "elements" decide over
            // RIPWIRE_NO_ROWLINES; absent leaves it to the variable. Present-but-empty refuses, as `sections` does (F9/F11).
            const std::string rowsArg       = strArg( "rows" );
            const bool        rowsIsPresent = mcpdetail::findRawValue( args, "rows" ).isPresent;
            // GIVEN (forgiven.h): `for`'s confirmed sites, the CLI --given= twin — a selector or a comma list. Present-but-empty refuses,
            // as the CLI's EmptyValue::Refuse does: an empty list must not read as "no sites".
            const std::string givenArg       = strArg( "given" );
            const bool        givenIsPresent = mcpdetail::findRawValue( args, "given" ).isPresent;
            const std::string files   = strArg( "files" );    // N11: schema-typed STRING (comma-separated paths), never an array
            const std::string diff    = strArg( "diff" );     // H5: same class as `files` — an array here answered about the wrong tree
            const std::string newBody = strArg( "new_body" ); // replace_symbol_body
            // P9: the edit verbs' post-check opt-out. Default TRUE — the receipt carries its own
            // verification unless the caller says otherwise; a wrong-shaped value refuses like every other
            // typed argument rather than reading as absent (mcpBoolArg).
            // ONE guarded reader per TYPE, the rule `intArg` above states for the numeric fields: a second
            // boolean argument (no_route, 2026-09-10) would otherwise be a second five-line hand-rolled
            // accumulate, which is how two spellings of one gate come to disagree.
            const auto boolArg = [ & ]( const char* field ) -> McpBoolArg
            {
                const McpBoolArg a = mcpBoolArg( args, field );
                if( shapeRefusal.empty() && !a.refusal.empty() ) { shapeRefusal = a.refusal; }
                return a;
            };
            const McpBoolArg postCheckArg = boolArg( "post_check" );
            const bool postCheck = !postCheckArg.isPresent || postCheckArg.value;
            // F-R1-07: the CLI --no-route over MCP, on the verbs that ROUTE (for / explore / pack_task).
            const bool noRoute = boolArg( "no_route" ).value;
            // RT2 MCP parity: the CLI --no-verb-route over MCP — the ranked `for` answer even when the task names a symbol and asks
            // who calls it, where it is used or what breaks (the routed answer's next= names the CLI spelling of this opt-out).
            const bool noVerbRoute = boolArg( "no_verb_route" ).value;
            // the CLI --explain-rank over MCP (for / explore / pack_task): the learned stage-2 pass's per-row read-back before </ctx>
            // explain_rank (head | all): its <stage2_explain> block — the handler fills it, textResult splices it last
            std::string            mcpExplainBlock;
            const std::string      explainArg       = strArg( "explain_rank" );
            const bool             explainIsPresent = mcpdetail::findRawValue( args, "explain_rank" ).isPresent;
            const Stage2ExplainAsk explainAsk { explainIsPresent ? &mcpExplainBlock : nullptr, explainArg == "all" };
            const std::string text    = strArg( "text" );     // insert_before/after
            const std::string handle  = strArg( "handle" );   // T4 fetch_body
            const std::string kind    = strArg( "kind" );     // exemplar kind token; whereis/stray_content/flags/doc_drift name filter
            // whereis: defs|refs|all. Read HERE with the other strings, before the shared shape gate below: read inside the
            // whereis arm, a non-string `listing:5` decoded to "" after that gate had run, its shape refusal was dropped, and the
            // closed-set refusal then told the caller it sent '' (CodeRabbit 5468003465; test/crossrefcheck.sh LEAN (L10b)).
            const std::string listingArg = strArg( "listing" );
            // whereis: full_text (the CLI --whereis-full-text twin) prints every t= line whole and lifts nothing else. A BOOLEAN,
            // read here with the other typed arguments so a wrong-shaped value refuses through the shared gate (checklist 26).
            const bool whereisFullText = boolArg( "full_text" ).value;
            // quality_delta: show_stale (the CLI --show-stale twin, lane lean2b) lists the stale-ack "sa" rows the default
            // answer folds to stale_by_kind/stale_next. A BOOLEAN read here, before the shared shape gate (checklist 26).
            const bool qdShowStale = boolArg( "show_stale" ).value;
            // grep: code|any (the CLI --grep-in twin). The `listing` sibling (CodeRabbit 5468003465, checklist 26): read inside the
            // grep arm, a non-string `in:5` decoded to "" after the shape gate had run, its refusal was dropped, and the arm then
            // answered the default tier as if nothing had been sent. test/greptiercheck.sh (9e).
            const std::string grepInArg  = strArg( "in" );
            // #1203: case (the CLI --case= twin), read here for the same reason `in` is.
            const std::string grepCaseArg = strArg( "case" );
            const std::string from    = strArg( "from" );     // path verb: source symbol
            const std::string to      = strArg( "to" );       // path verb: destination symbol
            const std::string trace   = strArg( "trace" );    // L4 from_trace: the raw trace TEXT
            const std::string var     = strArg( "var" );      // slice: the variable to slice (optional — bare = inventory)
            const std::string flow    = strArg( "flow" );     // slice: back|fwd|both (validated in sliceText, the CLI wording)
            // §5a decision 3: the compact legend posture, the MCP twin of the CLI --legend=compact. It swaps
            // the prose for the versioned schema id and leaves every row byte and every data / completeness
            // attribute alone. A value outside the set is refused, never read as the default — the closed-set
            // rule the `in` argument's own history (P6-2) established for this server.
            //
            // M1 (terminality round A, 2026-09-05): COMPACT IS THE DEFAULT HERE, and `legend:"full"` is how
            // you get the historic legend back. This is the registered follow-up #3 of capture-audit §5a
            // decision 3, which landed the dialect OPT-IN — and opt-in made the right posture a feature an
            // agent has to already know about. The bill it was leaving on the table, measured on the ten-verb
            // edit loop (lane-L7.md's table, this repo): 32,684 B of full legend against 3,791 B of compact,
            // ~7.2K tokens of prose re-read on every call of every session. A posture that is right for
            // essentially every caller is a DEFAULT; the argument is how you ask for the other one.
            //
            // SCOPE, and why it is not "compact everywhere". The flip applies to exactly the verbs that
            // DECLARE `legend` (kMcpVerbFields — analyze lego owners batch exemplar impact uses path_between
            // connect explore from_trace edit_check whereis stray_content flags doc_drift slice). The other
            // fourteen never declared it and are untouched: their payloads are JSON or plain text with no
            // legend to compact (grep, cochange, find_*, the edit verbs' receipts…), or — `for` — carry a
            // header that is already its own short legend and whose comments are DATA, not prose (A10). A
            // default that silently rewrote those would be changing answers the argument was never offered
            // for. The per-verb truth is in each tool's own `legend` field description (mcprefusal.h), which
            // is the only place an MCP client can read an argument's semantics.
            const std::string legendArg = strArg( "legend" );
            // F9 (capture-audit verify-wave2 2026-09-05): ABSENT and PRESENT-BUT-EMPTY are two different
            // requests, and `legendArg.empty()` collapsed them — `legend:""` was read as the default and
            // answered 5,090 bytes at exit 0, where the CLI's own `--legend=` refuses ("--legend= is empty —
            // it needs full or compact"). M6's empty-value rule was applied to the 60 CLI flags and missed
            // the field this wave added. The presence bit comes from the same raw reader every other MCP
            // argument's shape check uses.
            const bool legendIsPresent = mcpdetail::findRawValue( args, "legend" ).isPresent;
            // M1: does THIS verb declare `legend`? Read from the same table the unknown-field refusal above
            // dispatches from, never from a second list here — a verb that joins the family must not need an
            // edit in two places to get the default (the kMcpVerbTable/kMcpVerbCount static_assert precedent).
            // An undeclared `legend` has already been refused by mcpUnknownFieldRefusal, so on those verbs
            // legendArg is necessarily empty and this bit is the whole decision.
            const bool legendDeclaredHere = mcpVerbDeclaresLegend( name );
            // ABSENT or "compact" ⇒ compact; only an explicit "full" restores the historic legend. Any other
            // value never reaches here — it is refused below, before a byte is written.
            const bool legendCompactPosture = legendDeclaredHere && legendArg != "full";
            // r2-LO: the REF posture (legenddict.h). Only on a transport that holds a session, only after that session read
            // ripwire://legend-dict in THIS process, never where the caller asked for an inline legend ("compact"/"full"),
            // and only on the verbs whose legend the dictionary holds: the ones that declare `legend` (compacted first,
            // then reduced) and `for` (its native dialect). `legend:"ref"` before the read is the compact posture: an
            // answer is never ref before the dictionary was served.
            // lean-answers lane: the session no longer waits for that read. Its FIRST such answer is served inline, whole,
            // and OPENS the session (legenddict::openSessionWith); every later one takes the ref posture, the first of them
            // carrying the core. legend:"compact"/"full" still keep one answer inline; an HTTP request holds no session.
            legenddict::LegendSession* const legendSession = policy.legendSession;
            const bool legendSessionPosture = legendSession != nullptr
                                            && ( legendDeclaredHere ? ( legendArg.empty() || legendArg == "ref" ) : name == "for" );
            const bool legendRefPosture   = legendSessionPosture && legendSession->refOn;
            const bool legendOpensSession = legendSessionPosture && !legendSession->refOn && policy.legendOpensOnFirstAnswer;

            // ── W3FIX H4/M5: every NUMERIC argument through the ONE guarded reader ─────────────────────────
            //
            // N2/N3 closed limit/offset/radius and stopped there, so five numeric arguments kept findInt's
            // stop-at-the-first-non-digit read and the raw casts on top of it:
            //   partition:4294967299   → `std::uint32_t(…)` WRAPPED modulo 2^32 and ran a 3-way fan-out;
            //                            partition:2^32 wrapped to 0 and served a single bundle; 0/-1/17 were
            //                            silently ignored. This is N3's radius bug, verbatim, one field over.
            //   top_k:"1e3"            → 1 (one document returned where a thousand were asked for);
            //   top_k:2^40             → silently CLAMPED to the undeclared ceiling 1000;
            //   budget_tokens:"1e3"    → 1, i.e. a bundle truncated to nothing under a budget never typed;
            //   start_line:3.9         → 3 (the fetch_body range answered about a different line span).
            // Every one of them is now the same refusal sentence limit/offset speak, from the same table.
            // `intArg` shares the shapeRefusal accumulator with `strArg`: one gate, one reporting order.
            const auto intArg = [ & ]( const char* field, long long least, long long most ) -> McpIntArg
            {
                const McpIntArg a = mcpIntArg( args, field, least, most );
                if( shapeRefusal.empty() && !a.refusal.empty() )
                {
                    shapeRefusal = a.refusal;
                }
                return a;
            };

            const McpIntArg startArg = intArg( "start_line", 1, kMcpPageValueMax );   // Feature 2 partial-range
            const McpIntArg endArg   = intArg( "end_line",   1, kMcpPageValueMax );   //   (both optional, body-relative)
            const long long startLine = startArg.value;
            const long long endLine   = endArg.value;
            const bool      hasStart  = startArg.isPresent;
            const bool      hasEnd    = endArg.isPresent;

            const McpIntArg   budgetArg    = intArg( "budget_tokens", 1, kMcpPageValueMax );   // L4 explore/from_trace
            const std::size_t budgetTokens = budgetArg.isPresent ? std::size_t( budgetArg.value ) : 0;   // absent ⇒ the shared default

            const McpIntArg topKArg    = intArg( "top_k", 1, kMcpRecallTopKMax );      // §B6 M15 memory_recall budget knob
            const int       recallTopK = topKArg.isPresent ? int( topKArg.value ) : rw::kDefaultRecallTopK;  // the CLI's default too

            const McpIntArg     partitionArg   = intArg( "partition", packpartition::kMinPartitions, packpartition::kMaxPartitions );   // --partition=N over MCP
            const std::uint32_t partitionCount = partitionArg.isPresent ? std::uint32_t( partitionArg.value ) : 0u;   // absent ⇒ one un-split bundle

            // slice's flow bound — the CLI --slice-depth's 1..32 band, refused (never clamped) via the shared
            // reader; the flow-pairing half of the contract (depth needs flow) lives in sliceText, which is
            // the only point that sees both fields together.
            static_assert( slicev::kSliceFlowDepthMin == 1 && slicev::kSliceFlowDepthMax == 32,
                           "the depth refusal names the band 1..32 in mcprefusal.h's kMcpValueFields and in the "
                           "tools/list slice stanza — the core's band moved; move all three wordings with it" );
            const McpIntArg sliceDepthArg = intArg( "depth", slicev::kSliceFlowDepthMin, slicev::kSliceFlowDepthMax );

            // Index-staleness stamp (CocoIndex lineage idea): every tool RESULT carries the identity
            // of the index it was answered from, so a caller holding results from two different calls can
            // detect "these came from different index states" without a side channel. ONE line, deterministic
            // for an unchanged tree, IDENTICAL shape across every verb.
            //
            // Placement: this is a SIBLING of "content" inside "result", not appended to the verb's own text.
            // Several verbs (grep/cochange/situational_awareness/mentions) return raw JSON as their text
            // payload and existing gates do json.loads() on that exact string (mcprobustcheck.sh, situ
            // diffcheck.sh) — appending a trailing marker line to the text would corrupt valid JSON into
            // invalid JSON and break those gates for a reason that has nothing to do with staleness. A
            // same-shaped field in the envelope is just as discoverable to an agent (it's still in the same
            // tool-call result), costs the same one line, and can never corrupt a verb's own payload format
            // (JSON, XML, or plain text) — so it's the version of "append a trailing marker" that is actually
            // uniform across every verb, per the requirement.
            std::string memoryStopNote;   // #350: set by indexStamp when the index answering this request is memory-guard partial
            const auto indexStamp = [ & ]( const std::string& root ) -> std::string
            {
                // F-W1: the stamp is built AFTER the verb's answer is complete, so a rebuild that stops here refuses nothing. A write
                // verb (an edit, quality_baseline's sidecar) has already written; a verb that answered without the index answered
                // from its own build. The answer stands, the stamp says the index was not rebuilt, and _memory_stop names the stop.
                // A verb that needed the index built or used it in its own body first, and a stop there still refuses (the catch below).
                const McpIndex* built = nullptr;
                try
                {
                    built = &getIndex( root );
                }
                catch( const FileGraphStopped& stopped )
                {
                    releaseMcpIndexMemory();
                    memguard::answerStops();
                    memoryStopNote = memguard::afterAnswerStopLine( "index rebuild after this answer", "the answer (and any write it reports)", stopped.why() );
                    return "[index: not rebuilt: the include-closure fold stopped; the next call retries]";
                }
                const McpIndex& mix = *built;
                memoryStopNote = mix.ing.memoryStop.isSet() ? memguard::softStopLine( mix.ing ) : std::string();
                char buf[ 96 ];
                rw::formatTo( buf, sizeof( buf ), "[index: files={} symbols={} hash={:08x}]",
                                mix.ing.files.size(), mix.ing.symbols.size(),
                                (unsigned)( mix.contentHash & 0xFFFFFFFFu ) );
                return buf;
            };

            // P1-15 `_reingest` (a second envelope sibling, same reasoning as `_index`): `_index` says which
            // tree STATE answered, `_reingest` what the server had to DO to get there. Contract on
            // McpIndex::incrementalPasses, gate test/mcpincrementalcheck.sh. Read BEFORE the verb runs.
            const std::uint64_t passesAtEntry = mcpIndexSlot().incrementalPasses;
            // #350: ingests INSIDE a tool (a quality snapshot, a baseline, an edit check) and the background prefetch
            // record their memory-guard stops here; a count that grew during this request means the answer may rest on
            // a partial ingest even when the resident index is whole, and the envelope says so (textResult).
            const std::uint32_t stopsAtEntry = memguard::stopCounts().recorded.load( std::memory_order_relaxed );
            const GitWalkCutMark cutsAtEntry = gitWalkCutMark();   // M1: a history walk this request cut is said in its envelope (`_history_cut`)
            resetGitHistoryCensus();   // lane/history-honesty: this request's _history_policy counts only its own walks (gitmine.h WHOSE HISTORY)
            ownIngestCutNote().clear();   // notfound-on-cut: this request's own-ingest note starts empty (mcpindex.h)
            const auto textResult = [ & ]( const std::string& text )
            {
                // stamp FIRST, then the pass count: on a verb that never touched the index, building the
                // stamp is what forces the rebuild, and one `+` chain would not sequence those two reads.
                const std::string stamp = indexStamp( path );
                if( memoryStopNote.empty() && memguard::stopCounts().recorded.load( std::memory_order_relaxed ) > stopsAtEntry )
                {
                    memoryStopNote = "the memory guard stopped an ingest this answer depends on (inside this tool, or the "
                                     "background snapshot), so it may be incomplete — " + std::string( memguard::kOverride );
                }
                const GitWalkCutMark cutsNow  = gitWalkCutMark();
                const std::string    cutNote  = gitWalkCutSentence( cutsNow.since( cutsAtEntry ) );
                // `_history_policy`: what the history-signal tools' walks in THIS request left out (bots) and followed (exact moves)
                const bool        historyTool = name == "cochange" || name == "situational_awareness" || name == "quality_delta" || name == "rank_by";
                const std::string historyNote = historyTool ? gitHistoryPolicySentence() : std::string();
                // R2a: `_assumed_root` — a third envelope sibling (mcpEnvelopeNoteField), emitted ONLY when
                // the request omitted `path` and the launch-cwd default answered.
                // Card A3: `_fresh` — a fourth sibling, on EVERY response, because it is the one of these
                // an agent needs without having asked for it: does this answer still describe the tree I am
                // editing? `_index` and `_reingest` both require a second data point to interpret (a stamp
                // means nothing alone; a cost means nothing without knowing a pass ran). `_fresh` is
                // self-contained by construction, and it is placed after the stamp for the same sequencing
                // reason — it reads the pass count that building the stamp may have moved.
                // P1 (L7), default M1: the compact posture — one rewrite of the finished XML payload
                // (compactlegend.h), the same layer the CLI applies; a JSON/text payload has no root and
                // passes through untouched, a natively compact payload (slice) already carries schema= and is
                // left alone. legendCompactPosture is the decision (declared-by-this-verb AND not "full").
                std::string compacted;
                const std::string* body = &text;
                if( legendCompactPosture )
                {
                    compacted = text;
                    // forbudget-soft: a caller's budget_tokens on a task lens is a SOFT target — never labelled "over" by the settle
                    const bool budgetIsSoft = budgetArg.isPresent
                                           && ( name == "for" || name == "from_trace"
                                                || ( ( name == "explore" || name == "pack_task" ) && partitionCount == 0 ) );
                    rw::applyCompactDialect( compacted, mcpCompactLegendHint( name ), budgetIsSoft );
                    body = &compacted;
                }
                if( legendRefPosture )
                {
                    if( body == &text )
                    {
                        compacted = text;
                        body      = &compacted;
                    }
                    legenddict::applyRefPosture( compacted, *legendSession );
                }
                else if( legendOpensSession )
                {
                    legenddict::openSessionWith( *body, *legendSession );   // served as-is; opens the session when reducible
                }
                // R12 (mcpbodydedup.h): this answer's bodies are recorded; one the session already received may ride as a repeat note
                body = mcpdedup::dedupAnswer( *body, compacted, { legendSession != nullptr, legendRefPosture, name, args } );
                // explain_rank: the ranking's read-back, after the compact settle and the ref posture (packtask.h spliceStage2Explain)
                const std::string explainBlock = explainAsk.out != nullptr ? stage2ExplainFinal( *body, mcpExplainBlock ) : std::string();
                body                           = &withStage2Explain( *body, compacted, explainBlock );
                return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\""
                     + mcpdetail::jsonEscape( *body ) + "\"}],\"_index\":\"" + mcpdetail::jsonEscape( stamp )
                     + "\"" + mcpReingestField( passesAtEntry ) + mcpFreshFields( passesAtEntry )
                     + mcpEnvelopeNoteField( "_assumed_root", assumedRootNote ) + mcpEnvelopeNoteField( "_memory_stop", memoryStopNote )
                     + mcpEnvelopeNoteField( "_out_of_workspace", outOfWorkspaceNote )
                     + mcpEnvelopeNoteField( "_memory_peak", memguard::peakNoteOnIncrease() )
                     + mcpEnvelopeNoteField( "_history_cut", cutNote ) + mcpEnvelopeNoteField( "_history_policy", historyNote ) + "}}";
            };
            // #350: a refusal composed after an ingest the memory guard cut may name a false cause ("no git HEAD" for a
            // HEAD tree that was only partly read) — so every error built after a stop carries the guard's sentence too
            const auto memoryStopSuffix = [ & ]( std::string_view msg ) -> std::string
            {
                // every guard sentence ends with memguard::kOverride; the words "memory guard" can ride in echoed caller text
                // (`symbol not found: 'memory guard'`), which is not a disclosure (CR 4419328423)
                if( msg.find( memguard::kOverride ) != std::string_view::npos )
                {
                    return {};
                }
                // notfound-on-cut: the resident index for this root is cut — the request that BUILT it (an agent's first call), a
                // LATER one served from it, and the edit_check / quality_delta ingests that left it resident all say the same
                // shared sentence (mcpindex.h): the partial-absence clause, the file count and the override
                if( std::string clause = cutIndexErrorClause( path ); !clause.empty() )
                {
                    return clause;
                }
                if( const std::string& own = ownIngestCutNote(); !own.empty() )   // edit_check / quality_delta ingest on their own
                {
                    return own;
                }
                // #350: an ingest this request ran that left no resident index for `path` (a root served without the slot)
                if( memguard::stopCounts().recorded.load( std::memory_order_relaxed ) > stopsAtEntry )
                {
                    return "; the memory guard stopped an ingest this request ran, which may be the real cause — " + std::string( memguard::kOverride );
                }
                return {};
            };
            // the overshoot on an error: a request that built an index and then refused (a not-found after getIndex) may be the
            // last call a client makes, so the error says the peak the success path's `_memory_peak` would have said. Not beside
            // a guard sentence already in the message (a hard-line refusal names the limit and the override itself).
            const auto memoryPeakSuffix = [ & ]( std::string_view msg ) -> std::string
            {
                if( msg.find( memguard::kOverride ) != std::string_view::npos )
                {
                    return {};
                }
                const std::string note = memguard::peakNoteOnIncrease( "this request finished with the error above" );
                return note.empty() ? note : "; " + note;
            };
            const auto errResult = [ & ]( int code, const char* msg )
            {
                const std::string suffix = memoryStopSuffix( msg ) + memoryPeakSuffix( msg );
                return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":" + std::to_string( code ) + ",\"message\":\"" + msg
                     + mcpdetail::jsonEscape( suffix ) + "\"}}";
            };
            // dynamic-message variant (edit verbs build refusal messages that embed symbol names / candidate
            // file:line lists) — JSON-escape so a path with a quote or a control byte can't corrupt the response.
            const auto errResultMsg = [ & ]( int code, const std::string& msg )
            {
                return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":" + std::to_string( code ) + ",\"message\":\""
                     + mcpdetail::jsonEscape( msg + memoryStopSuffix( msg ) + memoryPeakSuffix( msg ) ) + "\"}}";
            };
            // §B6 M8: the shared not-found renderers, bound to THIS request's index. Seven verbs on both
            // arms answered a bare "symbol not found" — no echo of what the caller typed, no near-miss —
            // while the CLI twin has carried both since A3-F16a and the `flags` verb below carries both
            // today. mcprefusal.h owns the wording; these two lambdas only supply the index.
            // Verifier N7: the trailing guidance clause is looked up BY VERB from the same table row that
            // owns the field's wording, instead of being written out at each call site — that is what let
            // the batch arm serve three of these sentences with the guidance half missing.
            const auto notFoundSym  = [ & ]( std::string_view spelling ) -> std::string
            { return mcprefuse::notFound( getIndex( path ).ing, "symbol", spelling, mcprefuse::notFoundHintFor( name, "symbol" ) ); };
            const auto notFoundKind = [ & ]( std::string_view noun, std::string_view spelling ) -> std::string
            { return mcprefuse::notFound( getIndex( path ).ing, noun, spelling ); };
            // Fix list #2 (2026-10-01), the CLI twin's parity: a not-found keeps its -32602 refusal and ALSO carries the
            // answer document the CLI prints on stdout (selectorrefuse.h writeNotFoundAnswer) in error.data.answer, with a
            // working-tree rename offered first in both the message and the document. `msg` is the verb's own refusal
            // sentence; the rename clause goes right after its quoted echo. The document's echo is cappedEcho'd like the
            // message's, so a 400 KB selector cannot mint a 400 KB frame (mcpw3fixcheck NIT [symbol]).
            const auto notFoundAnswered = [ & ]( std::string msg, NotFoundAnswer answer, bool json ) -> std::string
            {
                msg = withRenameClause( std::move( msg ), answer.near, answer.missing );   // the batch arm's rule too
                attachNotFoundText( getIndex( path ).ing, answer );   // BX2 FIX 9: the CLI twin's plain-text occurrences (callers / uses / impact)
                answer.text.mcpKeys = true;                            // ... their JSON rows in MCP's "file" / "line" keys
                std::string doc = captureXml( [ & ]( std::FILE* f ) { writeNotFoundAnswer( f, answer, json ); } );
                while( !doc.empty() && doc.back() == '\n' ) { doc.pop_back(); }
                return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":-32602,\"message\":\""
                     + mcpdetail::jsonEscape( msg + memoryStopSuffix( msg ) ) + "\",\"data\":{\"answer\":\"" + mcpdetail::jsonEscape( doc ) + "\"}}}";
            };
            const auto notFoundNearOf = [ & ]( std::string_view spelling ) -> NotFoundNear
            {
                const IngestResult& nIng = getIndex( path ).ing;
                return notFoundNear( nIng, spelling, nIng.realPaths.empty() ? path : std::string() );
            };

            // success envelope for an edit verb: the JSON payload as text content + the fresh _index stamp
            // (the index was just invalidated, so indexStamp() rebuilds and reports the NEW post-edit state).
            //
            // The out-of-workspace disclosure is decided HERE, gated on `oc.ok`, because its sentence says
            // "the write was applied" — a refused edit (not found / ambiguous / stale / symlink / concurrent
            // write) must never carry it, and those are exactly the oc.ok==false outcomes. Set before
            // textResult because textResult is what splices the note into the envelope.
            const auto editResult = [ & ]( const mcpedit::Outcome& oc )
            {
                if( oc.ok )
                {
                    outOfWorkspaceNote = mcpEditOutOfAssumedRootNote( policy, path );
                }

                return oc.ok ? textResult( oc.resultJson ) : errResultMsg( oc.errCode, oc.message );
            };

            // The envelope EVERY paged verb shares (grep / impact / whereis): read the window once, refuse a
            // bad one once, and otherwise hand the validated window to the verb. Written as one shape rather
            // than as the same three-line if/else copied into three dispatch arms, because those copies ARE
            // the complexity — a --quality-delta pass reads three of them as exactly that, and it is right to.
            const auto pagedResult = [ & ]( auto&& buildWithPage ) -> std::string
            {
                const McpPageParse pg = mcpPageArgs( args );
                if( !pg.refusal.empty() )
                {
                    return errResultMsg( -32602, pg.refusal );
                }
                return buildWithPage( pg.page );
            };

            // A3-F3: per-REQUEST secret-redaction tally, wired into every body/doc-emission verb
            // below (for / exemplar / memory_recall / fetch_body) — the MCP server redacts by default
            // exactly like the CLI (its output lands in a cloud LLM context by construction). Null under
            // `--mcp --no-redact` (every seam then passes source through verbatim). Summarized to stderr
            // after the response — stdout is protocol-only.
            RedactCounts        redactCounts;
            RedactCounts* const redactPtr = noRedact ? nullptr : &redactCounts;

            // A11: the additive `paths` array — 2+ roots resolve to a registered
            // workspace key that REPLACES `path` for this request; a 1-element array degrades to that path.
            // `path` and `paths` together is a usage error. Single `path` requests are untouched (back-compat).
            // --mcp-tools: a tool this server does not list is refused FIRST, naming the flag that enables it — its
            // arguments are not judged for a tool the caller cannot use here. Never dispatched, no getIndex().
            const std::string hiddenToolRefusal = mcpHiddenToolRefusal( policy, name );
            if( !hiddenToolRefusal.empty() )
            {
                DISCLOSE( Diagnostics::answerRefused, "a tools/call of a tool --mcp-tools left out answers an MCP error naming the flag that enables it" );
                resp = errResultMsg( -32602, hiddenToolRefusal );
            }
            bool pathsUsageError = !hiddenToolRefusal.empty();
            // AT-STAMP-MCP: true once `paths` rebound `path` to a workspace KEY. The STAMP record's dependencies are ONE
            // root's, so a merged workspace is never armed (gitstampstore.h: "only the armed root ... is ever looked up").
            bool isWorkspaceRequest = false;
            if( !pathsUsageError )
            {
                // W3FIX M8: through the guarded ARRAY reader. `paths:5` used to read as absent, so the request
                // fell through to `path` and was refused with "missing required field: path" — a field the
                // caller never touched, about a field they did send in the wrong shape.
                const McpArrayArg              pathsArg = mcpArrayArg( args, "paths", false, 1, 16 );
                std::vector<std::string>       rootArgs = pathsArg.strings;
                for( std::string& rootArg : rootArgs )
                {
                    os::normalize_path_arg( rootArg.data() );   // intake: the program's path spelling, once
                }
                if( !pathsArg.refusal.empty() )
                {
                    resp = errResultMsg( -32602, pathsArg.refusal );
                    pathsUsageError = true;
                }
                else if( !rootArgs.empty() && !path.empty() )
                {
                    resp = errResult( -32602, "pass either `path` or `paths`, not both" );
                    pathsUsageError = true;
                }
                else if( !rootArgs.empty() )
                {
                    std::string wsErr;
                    path = mcpWorkspaceKey( rootArgs, wsErr );
                    isWorkspaceRequest = true;
                    if( path.empty() ) { resp = errResultMsg( -32602, wsErr );  pathsUsageError = true; }
                }
            }

            // V3/RN1: did the CALLER name the tree? Read before the pinned / startup-root / assumed-cwd
            // tiers rebind an empty `path` — afterwards nothing tells "you asked" from "we picked one".
            const bool rootFromCaller = !path.empty();

            // ── Remote-transport policy gates — no-op over stdio ────────────────────────────────────────
            // These fire ONLY when policy.pinnedRoot is set (the HTTP transport). Both are checked BEFORE
            // the try{} below, so a refusal never calls getIndex() → the workspace-pinning gate can assert
            // mcpRebuildCounter() is unchanged, and a refused remote edit never touches a byte on disk.
            if( !pathsUsageError && !policy.pinnedRoot.empty() )
            {
                // (a) workspace pinning: one listener serves ONE workspace fixed at startup. An OMITTED path
                //     defaults to it; a path naming a DIFFERENT tree is refused with no rebuild.
                if( path.empty() )
                {
                    path = policy.pinnedRoot;                                  // default to the pinned workspace
                }
                else if( mcpCanonRoot( path ) != policy.pinnedRoot )
                {
                    resp = errResultMsg( -32602, mcpPinnedRootRefusal( path ) );
                    pathsUsageError = true;   // reuse the skip-flag: no try{}, no getIndex(), no rebuild
                }
                // (b) edit verbs refused over the remote transport unless the operator opted in.
                if( !pathsUsageError && !policy.editsAllowed && isMcpEditVerb( name ) )
                {
                    resp = errResultMsg( -32601, "edit verbs are disabled over the remote transport (start the listener "
                                                 "with --allow-remote-edits to enable them; that also forces the bearer token)" );
                    pathsUsageError = true;   // file stays byte-identical — the edit verbs' whole safety contract
                }
            }

            // ── stdio startup-root default + edit-verb workspace pin (D3/D4, X7) ───────────────────────────
            // Fires only when `ripwire <root> --mcp` was actually given a startup root (policy.defaultRoot
            // non-empty) and only over stdio (policy.pinnedRoot empty — the remote gates above already
            // handled the HTTP case and always set pathsUsageError before falling through if they refused).
            // An omitted `path` defaults to that root for EVERY verb (the D3 half of the fix — before this,
            // the positional startup root was silently ignored by the stdio loop). An EXPLICIT `path` that
            // canonicalizes outside the root is refused, but ONLY for the 3 EDIT verbs — read verbs stay
            // unrestricted, matching stdio's existing "a request may name any path" contract (the D4 half:
            // the incident was an edit verb splicing a file into the wrong repo, not a read reaching one).
            //
            // This gate covers the STARTUP-ROOT tier only. The tier BELOW it (bare launch → assumedRoot,
            // mcpStdioPolicy) is deliberately NOT pinned: it is the soft tier by design, and refusing there would
            // remove the cross-tree `paths` workspace (A11) from the one tier that still allows it. What the bare
            // tier owes instead is that an out-of-workspace edit is SAID — see mcpEditOutOfAssumedRootNote and its
            // splice at textResult. So the tier split is: startup root ⇒ refuse (here); bare ⇒ disclose (there);
            // read verbs ⇒ neither, any tier.
            if( !pathsUsageError && policy.pinnedRoot.empty() && !policy.defaultRoot.empty() )
            {
                if( path.empty() )
                {
                    path = policy.defaultRoot;
                }
                else if( isMcpEditVerb( name ) )
                {
                    // Per-member containment for a `paths` key, the whole-path test for anything else (see
                    // mcpStartupRootRefusal). File stays byte-identical — same refusal contract as every other edit refusal.
                    const std::string refusal = mcpStartupRootRefusal( policy.defaultRoot, path );
                    if( !refusal.empty() )
                    {
                        resp = errResultMsg( -32602, refusal );
                        pathsUsageError = true;
                    }
                }
            }

            // ── R2a (the 2026-08-12 usage mine): a bare server's omitted `path` rebinds to the launch cwd,
            // disclosed via textResult's `_assumed_root` sibling — precedence + guards live in
            // mcpAssumeRootIfOmitted / mcpResolveAssumedRoot, the full contract on McpDispatchPolicy.
            assumedRootNote = mcpAssumeRootIfOmitted( policy, path, pathsUsageError );

            // ── #350 layer 1, the explicit half: a request's path= (or any root of a `paths` workspace) that IS $HOME, a
            // filesystem root or a system tree is refused with the implicit case's own sentence — an agent fills path=
            // from its session's cwd, so over MCP that path is no more a human's choice than the launch directory is
            // (the #350 incident was exactly `grep path=$HOME`). The one exception is the root the server was STARTED
            // on (`ripwire <root> --mcp`, or the --listen workspace): a human typed that. The server stays up.
            if( !pathsUsageError )
            {
                if( const std::string noRoot = mcpExplicitNoRootReason( policy, path ); !noRoot.empty() )
                {
                    DISCLOSE( Diagnostics::answerRefused, "mcp: a request path that is a home/system directory is refused with an MCP error naming it" );
                    resp            = errResultMsg( -32602, noRoot );
                    pathsUsageError = true;   // the skip-flag: no dispatch, no getIndex(), no crawl
                }
            }

            // ── §B6 M3: does `path` name a readable DIRECTORY? ONE check, every verb, before dispatch ───────
            //
            // The false-zero class: a nonexistent `path` — and a FILE passed as `path` — produced all-zero
            // SUCCESS reports (files=0, total=0, "0 relevant of 0 documents") with the same `_index` hash on
            // analyze / grep / for / flags / doc_drift / memory_recall, so "this tree is empty", "there is no
            // such tree" and "that is a file" were one answer; the CLI exits 1 on the first of them. The sibling
            // sweep found the blast radius is wider than the zeros: three MORE verbs answer successfully
            // (batch / explore / from_trace) and the remaining ~20 "refuse" with a FALSE CAUSE — "symbol not
            // found: 'x'" when there is no tree to look in, "not a git repository" for a path that does not
            // exist at all. ONE check before the chain makes all of them name the real condition.
            //
            // Placed AFTER the `paths` rebind and both policy gates (so it judges the path the request will
            // actually use, including a defaulted startup root) and BEFORE the dispatch chain, so a bad path
            // never reaches getIndex() — no rebuild, and for an edit verb no byte written. An EMPTY-but-real
            // directory is NOT a fault: "nothing there" and "no such place" are different answers, which is the
            // CLI's own rule.
            if( !pathsUsageError && !path.empty() )
            {
                if( const std::string rootErr = mcpRootRefusal( path ); !rootErr.empty() )
                {
                    resp = errResultMsg( -32602, rootErr );
                    pathsUsageError = true;   // reuse the skip-flag: no dispatch, no getIndex(), no byte written
                }
            }

            // ── W3FIX M4: an argument this verb does not DECLARE refuses, with a near-miss ──────────────────
            // `explore` honored budget_tokens while token_budget / max_tokens were dropped in silence. Checked
            // against the verb's own inputSchema row (mcprefusal.h's kMcpVerbFields, `pack_task` resolving to
            // `explore`'s row); an unadvertised NAME yields no field set and falls through to the unknown-tool
            // refusal below, which is the actionable message for that request.
            if( !pathsUsageError )
            {
                const std::string fieldErr = mcpUnknownFieldRefusal( args, name, mcprefuse::declaredFieldsFor( name ) );
                if( !fieldErr.empty() )
                {
                    resp = errResultMsg( -32602, fieldErr );
                    pathsUsageError = true;   // reuse the skip-flag: no dispatch, no getIndex(), no byte written
                }
            }

            // ── W3FIX H5: a wrong-SHAPED string argument refuses, before any verb serves a default ─────────
            // Placed AFTER the two policy gates on purpose: over the remote transport an off-workspace path is
            // the more specific fix and must keep winning (and must keep refusing before getIndex()), and the
            // stdio default-root rebind must have happened before `path` is judged present.
            if( !pathsUsageError && !shapeRefusal.empty() )
            {
                resp = errResultMsg( -32602, shapeRefusal );
                pathsUsageError = true;   // reuse the skip-flag: no dispatch, no getIndex(), and for an edit verb no byte written
            }
            // The closed-set and present-but-blank value refusals (legend, explain_rank, given, task, rows, sections): mcpValueRefusal,
            // the first that applies, checked in this order.
            if( !pathsUsageError )
            {
                const std::string bad = mcpValueRefusal( McpValueArgs {
                    .legend = legendArg, .legendPresent = legendIsPresent, .explain = explainArg, .explainPresent = explainIsPresent,
                    .given = givenArg, .givenPresent = givenIsPresent, .task = task,
                    .taskOptional = ( name == "situational_awareness" || name == "edit_check" ) && mcpdetail::findRawValue( args, "task" ).isPresent,
                    .rows = rowsArg, .rowsPresent = rowsIsPresent, .sections = sections, .sectionsPresent = sectionsIsPresent } );
                if( !bad.empty() )
                {
                    resp = errResultMsg( -32602, bad );
                    pathsUsageError = true;
                }
            }

            // D3 / §B6 M7: the per-verb "missing required field" message. It used to be a hand-written
            // if-chain here, a SECOND hand-written chain in the batch arm ("missing pattern"), and a third,
            // richer sentence on the CLI (flag + problem + EXAMPLE) — one condition, three wordings, and
            // only the CLI's told the caller what to type. The chain is now mcprefusal.h's verb+field
            // TABLE, rendered by both MCP arms; the only per-arm part is `argPresent`, which reads this
            // arm's already-parsed locals. Evaluated lazily (only if every dispatch arm below declines to
            // match); a name that matches no known verb yields "" and falls through to the unknown-tool
            // refusal below, which is now a DIFFERENT message rather than the same conflated one.
            const auto argPresent = [ & ]( std::string_view field ) -> bool
            {
                if( field == "symbol" )
                {
                    return !symbol.empty();
                }
                if( field == "pattern" )
                {
                    return !pattern.empty();
                }
                if( field == "file" )
                {
                    return !file.empty();
                }
                if( field == "task" )
                {
                    return !task.empty();
                }
                if( field == "type" )
                {
                    return !type.empty();
                }
                if( field == "kind" )
                {
                    return !kind.empty();
                }
                if( field == "from" )
                {
                    return !from.empty();
                }
                if( field == "to" )
                {
                    return !to.empty();
                }
                if( field == "handle" )
                {
                    return !handle.empty();
                }
                if( field == "trace" )
                {
                    return !trace.empty();
                }
                // ITEM A: the two PAYLOAD fields answer presence with hasVisibleContent, not `!empty()` — a
                // whitespace-only payload is the same unset-argument bug as an omitted one and used to DELETE
                // the definition while reporting {"applied":…}. See the ruling at isMcpEditVerb above for the
                // exact class and for why the read verbs' required strings are deliberately NOT widened.
                if( field == "new_body" )
                {
                    return hasVisibleContent( newBody );
                }
                if( field == "text" )
                {
                    return hasVisibleContent( text );
                }
                if( field == "path" )
                {
                    return !path.empty();
                }
                // M8: PRESENCE, not shape — the array readers own the shape verdict, and this predicate must
                // answer "did the request carry this field at all" so a wrong-shaped one is never reported
                // missing (which is the collapse M8 exists to undo).
                if( field == "queries" )
                {
                    return mcpArrayArg( args, "queries", false ).isPresent;
                }
                if( field == "symbols" )
                {
                    return mcpArrayArg( args, "symbols", true ).isPresent;
                }
                // lane/t10-mcp-coverage: affected's Required `files` — reuses situational_awareness's already-
                // parsed `files` local (N11: a schema-typed STRING, never an array), which never needed a case
                // here because situational_awareness's own `files` is Optional (falls back to git diff).
                if( field == "files" )
                {
                    return !files.empty();
                }
                return true;   // a field this arm does not parse cannot be reported missing by it
            };
            const auto missingArgMsg = [ & ]() -> std::string
            {
                if( path.empty() )
                {
                    // #350: from a home/system launch directory the missing path has a cause worth naming
                    return policy.noRootReason.empty() ? mcprefuse::missingPathRefusal()
                                                       : mcprefuse::missingPathRefusal() + "; " + policy.noRootReason;
                }
                return mcprefuse::missingFieldRefusal( name, argPresent );
            };

            try   // a bad path / OOM must not std::terminate the long-lived server
            {
                // §H2: a WRITE verb's required set is judged from the table BEFORE dispatch — see isMcpEditVerb.
                //
                // V4: this gate sits INSIDE the try, and that is the whole point of where it sits. It COMPOSES a
                // refusal sentence — missingArgMsg → missingFieldRefusal builds a std::string, and the F2 clause
                // below appends to it — so it is an allocating step, and every allocating step of this handler
                // owes the invariant the comment on this very `try` states. It used to sit one line ABOVE the
                // try: an allocation excluded from the guard by the guard's own opening line. The
                // `if( !pathsUsageError )` that used to gate the try from outside is now the first arm of the
                // dispatch chain below, which is what makes room for this.
                // #350 layer 3: over the memory guard's hard limit, no tool call starts work — the call is refused by
                // name and the server stays up (a later call, after memory is released, is served). One footprint
                // reading per tool call; nothing is measured on any other method. The reading is the LIVE footprint, never a
                // remembered stop: a fold that stops throws FileGraphStopped, caught at this try's end, so nothing is sticky.
                // Over the line, the resident index is released first (it is usually most of the footprint) and the
                // footprint read once more: under the line again, the call proceeds and rebuilds for its own root; still
                // over, it is refused, and the sentence names what is over: this server (restart it), or the cgroup leaf
                // it runs in when the leaf's charge is the larger reading (memguard::leafChargeDecides).
                if( const bool seamOver = memguard::requestSeamTrips(); !pathsUsageError && ( seamOver || memguard::overHardLimit() ) )
                {
                    releaseMcpIndexMemory();
                    if( seamOver || memguard::overHardLimit() )
                    {
                        DISCLOSE( Diagnostics::answerRefused, "mcp: a tool call over the memory guard's hard limit, even with the index released, is refused with an MCP error naming the limit" );
                        // #387: on a Linux cgroup leaf with a memory.max the reading may be the leaf's charge, which counts
                        // every process in it; restarting this server does not bring that back under the line, so say which
                        resp            = memguard::leafChargeDecides()
                                        ? errResultMsg( -32000, memguard::hardStopLine( "session (the charge of the cgroup this server runs in, every process in it counted)" )
                                                                + "; the resident index was released and the cgroup is still over it — free memory held by the other processes in this server's cgroup, or raise the limit" )
                                        : errResultMsg( -32000, memguard::hardStopLine( "session (this server's footprint)" )
                                                                + "; the resident index was released and the server is still over it — restart the MCP server" );
                        pathsUsageError = true;   // the skip-flag: no dispatch, no getIndex()
                    }
                }
                // The git-config trust boundary for the root(s) this request names (githarden.h, hardenRequestRoot):
                // probed HERE, once per root, after every refusal above and before the dispatch chain, so each verb
                // is covered whether or not it reaches getIndex() — and every member root of a `paths` workspace.
                if( !pathsUsageError && !path.empty() )
                {
                    hardenRequestRoot( path );
                }
                // ── AT-STAMP-MCP: the STAMP record, ONCE PER REQUEST ───────────────────────────────────────────
                // gitstamp::stampAt asks git three questions for the at= every answer carries: `rev-parse --verify
                // HEAD`, `status --porcelain` and `rev-parse --is-shallow-repository`. Two of them are exactly what the
                // record holds, and a served warm CLI --for has asked neither since the record landed — but it was
                // armed only there (gitstampcache.h "WHO ARMS IT"), so this server, the surface an agent calls, paid
                // all three on EVERY request, inline on the request thread (measured on main 03cbe7115: 3 of each over
                // three `for` calls in one server).
                //
                // PER REQUEST, never per process, and that is the correctness argument. at= is provenance that appears
                // in the answer, and HEAD can move between two requests of one session; a stamp held for the server's
                // lifetime would make at= WRONG, which this project weighs far above a slow one. arm() re-reads every
                // file the stored answers depend on, so a commit between two requests invalidates the record and the
                // next at= is git's own. The +dirty bit is not in the record at all and is asked live on every request,
                // as before: the record keys only files in the git directory and the environment, and an unstaged edit
                // or a new untracked file changes none of them, so a stored dirty bit would be served stale.
                //
                // Placed after hardenRequestRoot for the CLI's own reason — a trust decision is not something to replay
                // from a file — and after every refusal above, so a request that serves no answer arms nothing. The
                // server is single-threaded, one request per connection (mcpserver.h §2b serialize), so the one
                // process-wide answer table this holds is never shared by two requests. Destroyed at the end of this
                // try, which is where the record is written. Gate: test/mcpstampcheck.sh.
                rw::gitstampcache::Session gitStampSession;
                gitStampSession.arm( path, !pathsUsageError && !path.empty() && !isWorkspaceRequest );
                if( !pathsUsageError && isMcpEditVerb( name ) )
                {
                    if( std::string missingEditArg = missingArgMsg(); !missingEditArg.empty() )
                    {
                        // F2: name WHICH invisible code points were sent, when any were. G5: the payload FIELD
                        // and the NOUN the sentence calls it by both come from kMcpRequiredFields — the table
                        // that already decides which field each edit verb requires — rather than from a ternary
                        // here. The ternary was a second list of exactly the kind §H2's own fix removed, and it
                        // is why both inserts said "and no definition" about a field contracted as "the text to
                        // insert". Guarded on a non-empty `path` because an ABSENT path short-circuits
                        // missingArgMsg to the universal path sentence, which is about a different field and
                        // must not collect a clause explaining a payload the caller has not been told about yet.
                        if( !path.empty() )
                        {
                            const std::string_view payloadField = mcprefuse::editPayloadField( name );
                            const std::string_view editPayload  = payloadField == "new_body" ? std::string_view( newBody )
                                                                                             : std::string_view( text );
                            const auto [ blankCodePointCount, blankSpelling ] = blankPayloadSpelling( editPayload );
                            missingEditArg += mcprefuse::blankPayloadClause( blankCodePointCount, blankSpelling, payloadField );
                        }

                        resp = errResultMsg( -32602, missingEditArg );
                        pathsUsageError = true;   // reuse the skip-flag: no dispatch, no getIndex(), no byte written
                    }
                }

                // §B6 M1: the MCP twin of the CLI's multi-root refusal enumeration, as ONE gate reading ONE
                // table (mcprefusal.h's kMcpSingleRootVerbs). Wave 1 built singleRootRefusal and wired it to
                // quality_baseline alone; the other single-root verbs went on answering a `paths` workspace
                // with a refusal of their own that named a FALSE cause — "not a git repository" about two real
                // git repos, "symbol not found" about a symbol find_symbol returns on the same paths. Joining
                // by ADDING CALL SITES was the instruction; a table plus one call site is the same join with
                // one fewer place to forget, and the consteval floor beside the table makes a forgotten row a
                // build error. quality_baseline's own inline check is now this gate — one sentence, one origin.
                if( !pathsUsageError && isMcpMultiRootPath( path ) )
                {
                    if( const std::string_view because = mcprefuse::singleRootReason( name ); !because.empty() )
                    {
                        resp            = errResultMsg( -32602, mcprefuse::singleRootRefusal( name, because ) );
                        pathsUsageError = true;
                    }
                }

                // A pre-dispatch refusal — a bad `paths` (checked above), the §H2 write gate, or the M1
                // single-root gate just above — has already composed the entire response, so dispatch nothing.
                // This empty arm is the `if( !pathsUsageError )` that used to wrap the try from outside.
                if( pathsUsageError ) { }
                else if( name == "analyze" && !path.empty() )
                {
                    // A3-F17 mapped an empty analysis to a JSON-RPC error, naming TWO causes: "empty corpus or
                    // unreadable directory". §B6 M3 established that BOTH of those were wrong about this arm:
                    //   • an empty corpus does NOT return "" — analyzeToString always emits the legend, so the
                    //     arm was UNREACHABLE for the case it was written for (which is exactly why the
                    //     false-zero class shipped: the guard that should have caught it never fired);
                    //   • an unreadable/nonexistent/file `path` is refused BEFORE dispatch now, by the one
                    //     shared root check above, which names which of those three it actually is.
                    // What remains is the one cause that genuinely yields "": open_memstream failing to
                    // allocate (captureXml degrades to "" rather than dereferencing NULL). That is an internal
                    // resource failure, so it gets -32603 and says so, instead of blaming the caller's path for
                    // a condition their path cannot cause. Kept rather than deleted: the degrade path is real,
                    // and a verb that silently returned empty text would read as "the repo is empty XML".
                    const std::string t = analyzeToString( path, topK, stable );
                    resp = t.empty() ? errResult( -32603, "could not render the map (out of memory while building the output buffer) — the path itself is fine" )
                                     : textResult( t );
                }
                else if( name == "rank_by" && !path.empty() )
                {
                    // lane/t10-mcp-coverage: the MCP twin of --rank-by=pagerank|authority|hub|rrf|churn|churn-decay.
                    // An absent `rank_by` defaults to "pagerank" — the CLI's own default RankBy when the flag is
                    // omitted, so a bare call answers the same map `analyze` does. The closed-set violation is
                    // refused with the CLI's own wording (cli.h's --rank-by= arm); churn/churn-decay are refused
                    // by NAME rather than silently downgraded — see rankByText's own comment for why they are not
                    // reachable here yet.
                    // F9/F11: the default is for an OMITTED field only. A present `rank_by:""` keeps its empty
                    // value and falls through to the closed-set refusal below, which names it the way the CLI does.
                    const std::string rbMode = ( !rankByIsPresent && rankByArg.empty() ) ? std::string( "pagerank" ) : rankByArg;
                    if( rbMode != "pagerank" && rbMode != "authority" && rbMode != "hub" && rbMode != "rrf"
                        && rbMode != "churn" && rbMode != "churn-decay" )
                    {
                        resp = errResultMsg( -32602, "rank_by: unknown value '" + rbMode + "' (supported: pagerank|authority|hub|rrf|churn|churn-decay)" );
                    }
                    else if( rbMode == "churn" || rbMode == "churn-decay" )
                    {
                        resp = errResultMsg( -32602, "rank_by=" + rbMode + " is not available over MCP yet — it mines git history through the CLI's "
                                              "parsed-argument path (main.cpp), which this server does not build. Use the CLI: ripwire <dir> --rank-by=" + rbMode );
                    }
                    else
                    {
                        const std::string t = rankByText( path, rbMode, topK, stable );
                        resp = t.empty() ? errResult( -32603, "could not render the map (out of memory while building the output buffer) — the path itself is fine" )
                                         : textResult( t );
                    }
                }
                else if( ( name == "find_symbol" || name == "find_referencing_symbols" ) && !path.empty() && !symbol.empty() )
                {
                    // M13: these two page like their CLI twins (--callers/--callees are both in
                    // honorsPaging), through the same mcpPageArgs window grep/impact/uses/whereis use.
                    resp = pagedResult( [ & ]( McpPageArgs pg )
                    {
                        const std::string j = symbolQueryJson( path, symbol, name == "find_referencing_symbols", pg, redactPtr,
                                                               answergrade::answerGradeOn() );
                        // Review M5: both twins answer a miss — find_referencing_symbols is --callers, find_symbol --callees.
                        return j.empty() ? notFoundAnswered( notFoundSym( symbol ),
                                                             NotFoundAnswer{ name == "find_referencing_symbols" ? "callers" : "callees",
                                                                             { { "of", mcprefuse::cappedEcho( symbol ) } }, {}, notFoundNearOf( symbol ) }, true )
                                         : textResult( j );
                    } );
                }
                else if( name == "grep" && !path.empty() && !pattern.empty() )
                {
                    // verifier N8: grep pages through the SAME window both other paged verbs use.
                    // R-H: `in` is the CLI --grep-in twin — code (default) or any. Wave-3 verifier P6-2:
                    // an unknown value used to read as the default and silently return the TIERED answer
                    // (`in:"Any"` measured 3 rows with suppressed_string="38", against 41 for `in:"any"`)
                    // — a closed set that swallows a typo in the direction that hides rows. The old
                    // rationale, "this verb has no refusal channel per-argument", was false: mcprefusal.h
                    // registers the field and the batch surface already refuses loudly. Both dialects now
                    // read the value through grepInModeFromArg, so they cannot disagree about the set.
                    rw::GrepIn        grepInMode = rw::GrepIn::Code;
                    const std::string inRefusal  = rw::grepInModeFromArg( grepInArg, grepInMode );
                    const std::string caseRefusal = rw::grepCaseFromArg( grepCaseArg );   // #1203: closed value set, the CLI --case= spellings
                    if( !inRefusal.empty() )
                    {
                        resp = errResultMsg( -32602, inRefusal );
                    }
                    else if( !caseRefusal.empty() )
                    {
                        resp = errResultMsg( -32602, caseRefusal );
                    }
                    else
                    {
                        resp = pagedResult( [ & ]( McpPageArgs pg ) { return textResult( grepHitsJson( path, pattern, pg, grepInMode, grepCaseArg ) ); } );
                    }
                }
                else if( name == "cochange" && !path.empty() && !file.empty() )
                {
                    // M13: pages like the CLI --cochange twin (a honorsPaging member).
                    resp = pagedResult( [ & ]( McpPageArgs pg )
                    {
                        const std::string j = cochangePartnersJson( path, file, pg );
                        return j.empty() ? errResultMsg( -32602, mcprefuse::fileNotFound( getIndex( path ).ing, file ) )
                                         : textResult( j );
                    } );
                }
                else if( name == "memory_recall" && !path.empty() && !task.empty() )
                {
                    // §B6 M15: `top_k` (default 8, the historic hardcode) — the budget lever the in-band
                    // est_tokens disclosure has always implied, and the CLI's --recall now honors.
                    // Body ceiling parity with the CLI: recall is bounded by default on BOTH front doors
                    // (kDefaultRecallMaxTokens, header-disclosed) — `budget_tokens` raises it explicitly,
                    // the same shaping knob explore/from_trace already declare. 0 (unbounded) is no longer
                    // reachable by omission, only by an explicit large value.
                    // H9: hand recallText the TOKEN count, not a byte budget converted here. The conversion
                    // used to live at this call site and at the CLI's, and both then handed the builder a
                    // byte number the header could no longer name — which is why `budget_tokens=1500` applied
                    // a 1500-token ceiling and disclosed none. recall.h's recallBytesForTokens owns it now.
                    const std::size_t recallTokens = budgetArg.isPresent ? std::size_t( budgetArg.value )
                                                                         : kDefaultRecallMaxTokens;
                    resp = textResult( recallText( path, task, recallTopK, recallTokens, redactPtr ) );
                }
                else if( name == "situational_awareness" && !path.empty() )
                {
                    // diff source: explicit `diff` or `files` list, else default to the working-tree git diff.
                    // N11 (`files`) and W3FIX H5 (`diff`): a non-STRING value for EITHER refuses before this
                    // branch runs (the shared shapeRefusal gate above), rather than falling through to that
                    // default — the default is a correct answer to a question the caller did not ask.
                    const std::string src = !diff.empty() ? diff : files;
                    // H6: a `files`/`diff` list naming nothing indexed REFUSES here, before the report is
                    // built — the pre-fix arm answered it with all-empty arrays and a green _fresh, which a
                    // caller checking only for an `error` key reads as "your edit has no blast radius".
                    const std::string listRefusal = situationFileListRefusal( path, src );
                    resp = pagedResult( [ & ]( McpPageArgs pg )   // C1 F-10: blast_radius + forgotten window
                    {
                        const std::string j = listRefusal.empty() ? situationDiffJson( path, src, pg, task ) : std::string();
                        return !listRefusal.empty() ? errResultMsg( -32602, listRefusal )
                             : j.empty()            ? errResult( -32602, "no changed files given and no git diff" )
                                                    : textResult( j );
                    } );
                }
                else if( name == "mentions" && !path.empty() && !symbol.empty() )
                {
                    // §B11.1: the V2-1 guard, same shared sentence as `uses` — this verb takes the same
                    // `symbol` field through the same bare-name resolver, so a qualified spelling used to come
                    // back as "symbol not found" about a symbol that plainly exists.
                    const std::string refusal = qualifiedSelectorRefusal( getIndex( path ).ing, symbol, "--mentions=" );
                    if( !refusal.empty() )
                    {
                        resp = errResultMsg( -32602, refusal );
                    }
                    else
                    {
                        resp = pagedResult( [ & ]( McpPageArgs pg )   // M13
                        {
                            const std::string j = mentionsJson( path, symbol, pg );
                            return j.empty() ? errResultMsg( -32602, notFoundSym( symbol ) ) : textResult( j );
                        } );
                    }
                }
                else if( name == "for" && !path.empty() && !task.empty() )
                {
                    // M13: `budget_tokens` — the same knob the CLI --for takes, absent here until now.
                    // L-W: limit/offset select the FILE PAGE (the CLI --for --limit=N twin), read by the same
                    // mcpPageArgs every paging twin uses; a budget beside a page is refused, as the CLI refuses
                    // --token-budget beside --limit — the page has no byte ceiling to shape against.
                    // RT2 MCP parity: the CLI's routed answer on the call shapes the CLI routes (mcpRoutedFor)
                    // GIVEN: with sites the reranked list is the answer, as the CLI's forVerbRouteApplies declines the route under --given
                    const std::optional<std::string> routed = !givenArg.empty() ? std::nullopt : mcpRoutedFor( { .path = path, .task = task, .sections = sections, .args = args, .noRoute = noRoute,
                                                                              .noVerbRoute = noVerbRoute, .budgetPresent = budgetArg.isPresent, .rows = rowsArg }, redactPtr );
                    resp = routed ? textResult( *routed ) : pagedResult( [ & ]( McpPageArgs pg )
                    {
                        // PAGING-POC follow-up (issue #294): budget + window no longer refuses —
                        // forTaskText serves the budgeted-bundle CANDIDATE PAGE for it (the CLI twin's
                        // own document); the budgetless FILE PAGE still answers a windowless-budget call.
                        const std::optional<std::string> answer = forTaskText( path, task, redactPtr,
                                                                                budgetArg.isPresent ? std::size_t( budgetArg.value ) : 0,
                                                                                ForTaskForm{ .noRoute  = noRoute,
                                                                                             .page     = pg,
                                                                                             .sections = sections,     // L2: "" (default) = stub; the validated closed set otherwise
                                                                                             .rows     = rowsArg,      // MR1: the row form ("" = RIPWIRE_NO_ROWLINES decides)
                                                                                             .explain  = explainAsk,   // explain_rank
                                                                                             .given    = givenArg } );   // GIVEN: the confirmed sites ("" = none)
                        if( !answer )
                        {
                            return errResult( -32603, "internal error: the for answer buffer lost bytes — no answer served" );
                        }
                        return answer->empty() ? errResult( -32602, "no symbols found" ) : textResult( *answer );
                    } );
                }
                else if( name == "lego" && !path.empty() && !type.empty() )
                {
                    // D8 fix: legoText now only returns "" on genuine not-found — a resolved type with zero
                    // implementors comes back as real content (implementors="0" + contract), so this message
                    // is no longer conflating two different failures.
                    resp = pagedResult( [ & ]( McpPageArgs pg )   // lane lego-transitive: limit/offset window the deeper implementors
                    {
                        const std::string t = legoText( path, type, redactPtr, pg );
                        return t.empty() ? errResultMsg( -32602, notFoundKind( "type", type ) ) : textResult( t );
                    } );
                }
                else if( name == "whereis" && !path.empty() && !symbol.empty() )
                {
                    // §B6 M4: limit/offset are read by the SAME mcpPageArgs the batch arm uses (mcpverbs.h).
                    // L6 (capture-audit 2026-09-04): an UNRESOLVABLE @FILE:LINE seed is now its own refusal
                    // — the shared triple (flag + problem + the per-fault clause selectorrefuse.h speaks for
                    // the CLI), not a hits="0" answer about the literal string. `seedFault` distinguishes it
                    // from the non-git degrade, which is the other way whereisText returns "".
                    crossref::WhereisListing listing = crossref::WhereisListing::ShorterOfDefsAll;
                    const std::string listingRefusal = whereisListingFromArg( listingArg,
                                                                              mcpdetail::findRawValue( args, "listing" ).isPresent, listing );
                    resp = !listingRefusal.empty() ? errResultMsg( -32602, listingRefusal ) : pagedResult( [ & ]( McpPageArgs pg )
                    {
                        bool              seedFault = false;
                        SweepFault        sweepFault = SweepFault::None;
                        const std::string t = whereisText( path, symbol, kind, crossref::kWhereisHits, pg, &seedFault, listing, &sweepFault,
                                                            whereisFullText, redactPtr );
                        if( seedFault )
                        {
                            return errResultMsg( -32602, mcprefuse::notFound( getIndex( path ).ing, "symbol", symbol ) );
                        }
                        if( sweepFault == SweepFault::BlobsUnread )
                        {
                            DISCLOSE( Diagnostics::answerRefused, "whereis (MCP): the blob stream did not serve every blob — a -32603 error names it, no hit count" );
                            return errResultMsg( -32603, crossref::blobsUnreadCause( crossref::UnreadBlobBatch::Trees ) + " — no hit count rather than one nothing measured" );
                        }
                        return t.empty() ? errResult( -32602, "not a git repository (or no HEAD commit) — no refs to search" ) : textResult( t );
                    } );
                }
                else if( name == "stray_content" && !path.empty() )
                {
                    // `kind` doubles as the optional ref-name substring filter (no dedicated arg needed).
                    resp = pagedResult( [ & ]( McpPageArgs pg )   // M13
                    {
                        SweepFault        sweepFault = SweepFault::None;
                        const std::string t = strayContentText( path, kind, crossref::kStrayFilesPerRef, pg, &sweepFault );
                        if( sweepFault == SweepFault::BlobsUnread )
                        {
                            DISCLOSE( Diagnostics::answerRefused, "stray_content (MCP): the blob batch did not serve every blob - a -32603 error names it, no verdicts" );
                            return errResultMsg( -32603, crossref::blobsUnreadCause( crossref::UnreadBlobBatch::Branches ) );
                        }
                        return t.empty() ? errResult( -32602, "not a git repository (or no HEAD commit) — no refs to compare" ) : textResult( t );
                    } );
                }
                else if( name == "flags" && !path.empty() )
                {
                    // `kind` doubles as the optional gate-name substring filter; `symbol` (optional) names ONE
                    // gate and switches the verb to the CLI's --flip lens: that gate's flip blast radius.
                    if( !symbol.empty() )
                    {
                        std::vector<std::string> nearMisses;
                        const McpPageParse       flipPage = mcpPageArgs( args );   // C1 F-07: the flip listings window
                        const std::string        t = flipPage.refusal.empty()
                            ? flipText( path, symbol, flipimpact::kMaxFlipRows, nearMisses, flipPage.page ) : std::string();
                        if( !flipPage.refusal.empty() )
                        {
                            resp = errResultMsg( -32602, flipPage.refusal );
                        }
                        else if( t.empty() )
                        {
                            std::string msg = "no gate named '" + symbol + "' — call flags without `symbol` for the gate table";
                            if( !nearMisses.empty() )
                            {
                                msg += " (did you mean";
                                for( std::size_t i = 0; i < nearMisses.size(); ++i )
                                {
                                    msg += ( i ? ", '" : " '" ) + nearMisses[i] + "'";
                                }
                                msg += "?)";
                            }
                            resp = errResultMsg( -32602, msg );
                        }
                        else { resp = textResult( t ); }
                    }
                    else
                    {
                        resp = pagedResult( [ & ]( McpPageArgs pg )   // C1 F-07: the per-gate <read> listing windows
                        {
                            const std::string t = flagsText( path, kind, darkflags::kMaxSitesShown, pg );
                            return t.empty() ? errResult( -32603, "internal error" ) : textResult( t );
                        } );
                    }
                }
                else if( name == "doc_drift" && !path.empty() )
                {
                    // `kind` doubles as the optional doc-path substring filter.
                    resp = pagedResult( [ & ]( McpPageArgs pg )   // M13
                    {
                        const std::string t = docDriftText( path, kind, docdrift::kMaxAnchorsShown, pg );
                        return t.empty() ? errResult( -32603, "internal error" ) : textResult( t );
                    } );
                }
                else if( name == "owners" && !path.empty() )
                {
                    // `symbol` is optional — empty string means all files.
                    // the two failures were run together under one sentence; with no `symbol` given only one
                    // of them is even possible, so each is now reported as itself.
                    // §B11.1: the V2-1 guard (shared sentence, see qualifiedSelectorRefusal). Empty `symbol`
                    // has no colon, so the all-files form cannot reach it.
                    const std::string refusal = qualifiedSelectorRefusal( getIndex( path ).ing, symbol, "--owners=" );
                    if( !refusal.empty() ) { resp = errResultMsg( -32602, refusal ); }
                    else
                    {
                    resp = pagedResult( [ & ]( McpPageArgs pg )   // M13
                    {
                        const GitWalkCutMark             cutsBefore = gitWalkCutMark();
                        const std::optional<std::string> answer     = ownersText( path, symbol, pg );
                        if( !answer )
                        {
                            return errResult( -32603, "internal error: the owners answer buffer lost bytes — no answer served" );
                        }
                        const std::string& t = *answer;
                        const std::string cut = rw::gitWalkCutRefusalCause( cutsBefore );   // F2: a walk THIS request's budget ended is not "no history"
                        return t.empty() ? errResultMsg( -32602, !cut.empty() ? "owners is mined from git: " + cut
                                                : symbol.empty()
                                                ? std::string( "no git history for this tree (owners is mined from git; not a repo, or no commits)" )
                                                : notFoundSym( symbol ) )
                                         : textResult( t );
                    } );
                    }
                }
                // ─── flagship-reflex verbs ───
                else if( name == "exemplar" && !path.empty() && ( !kind.empty() || !task.empty() ) )
                {
                    // `kind` (a kind token) OR `task` (a task string) — either resolves to a target kind by ROLE.
                    const std::string arg = !kind.empty() ? kind : task;
                    const std::optional<std::string> answer = exemplarText( path, arg, redactPtr );
                    resp = !answer        ? errResult( -32603, "internal error: the exemplar answer buffer lost bytes — no answer served" )
                         : answer->empty() ? errResult( -32602, "no matching exemplar (no symbol of that kind, or the task matched nothing)" )
                                           : textResult( *answer );
                }
                else if( name == "impact" && !path.empty() && !symbol.empty() )
                {
                    // §B6 M4: limit/offset are read by the SAME mcpPageArgs the batch arm uses (mcpverbs.h).
                    resp = pagedResult( [ & ]( McpPageArgs pg )
                    {
                        const std::optional<std::string> answer = impactText( path, symbol, pg );
                        if( !answer )
                        {
                            return errResult( -32603, "internal error: the impact answer buffer lost bytes — no answer served" );
                        }
                        return answer->empty() ? notFoundAnswered( notFoundSym( symbol ), NotFoundAnswer{ "impact", { { "of", mcprefuse::cappedEcho( symbol ) } }, {}, notFoundNearOf( symbol ) }, false )
                                               : textResult( *answer );
                    } );
                }
                else if( name == "uses" && !path.empty() && !symbol.empty() )
                {
                    // V2-1: same shared guard as the batch dispatch — a qualified file:name spelling whose
                    // bare name IS defined refuses instead of answering external="1" (a false claim).
                    const std::string refusal = usesSelectorRefusal( getIndex( path ).ing, symbol );
                    // LB-G: limit/offset are read by the SAME mcpPageArgs impact uses, because this verb now
                    // honors them — it grew a default site cap in that round and needs the hatch to match.
                    resp = refusal.empty() ? pagedResult( [ & ]( McpPageArgs pg )
                                             {
                                                 const std::optional<std::string> answer = usesText( path, symbol, pg );
                                                 return answer ? textResult( *answer )   // count="0" stays a valid answer
                                                               : errResult( -32603, "internal error: the uses answer buffer lost bytes — no answer served" );
                                             } )
                                           : usesRefusalIsNotFound( refusal )
                                               ? notFoundAnswered( refusal, NotFoundAnswer{ "uses", { { "of", mcprefuse::cappedEcho( symbol ) } }, {}, notFoundNearOf( symbol ) }, false )
                                               : errResultMsg( -32602, refusal );   // review M5: a not-found answers like --uses
                }
                else if( name == "affected" && !path.empty() && !files.empty() )
                {
                    // lane/t10-mcp-coverage: the MCP twin of --affected=F1,F2|SYM — testmap.h::writeAffectedReport
                    // is the SAME renderer the CLI arm calls, so the success bytes are answered once, not forked.
                    // `files` is reused rather than a new field — same string shape and shape-refusal as
                    // situational_awareness's `files` (a comma-separated spec, never an array), a different
                    // reading (path pattern OR symbol name, the CLI's own file-first rule).
                    const McpAffectedResult r = affectedText( path, files );
                    if( !r.text )
                    {
                        resp = errResult( -32603, "internal error: the affected answer buffer lost bytes — no answer served" );
                    }
                    else if( r.badSelector )
                    {
                        // Same two-reading refusal the CLI prints to stderr (verbs_change.h::runAffected), minus
                        // the "ripwire: " transport prefix no MCP message carries; the CLI flag spelling stays in
                        // the retry clause, the same convention qualifiedSelectorRefusal already uses for
                        // mentions/owners ("--mentions=" / "--owners=").
                        const IngestResult& afIng     = getIndex( path ).ing;
                        const std::string   afNearPath = nearestIndexedFileClause( afIng, r.badItem );
                        resp = errResultMsg( -32602, "affected: '" + r.badItem + "' matches no indexed file path (as a path pattern) and no indexed "
                                              "symbol (as a symbol name; file:name and path::scope::name also accepted)" + afNearPath
                                              + ( afNearPath.empty() ? selectorFaultClause( afIng, r.badItem, "--affected=" ) : std::string() )
                                              + affectedNoneResolvedClause( r.unusedCount ) );   // AF5: as the CLI
                    }
                    else if( r.noSeeds )
                    {
                        resp = errResultMsg( -32602, "affected: matched no symbols: " + files );
                    }
                    else
                    {
                        resp = textResult( *r.text );
                    }
                }
                else if( name == "path_between" && !path.empty() && !from.empty() && !to.empty() )
                {
                    const std::optional<std::string> answer = pathText( path, from, to, redactPtr );
                    const auto pathNotFound = [ & ]
                    {
                        const IngestResult& pIng    = getIndex( path ).ing;
                        const bool          fromBad = resolveAllByNameQualified( pIng, from ).empty();
                        const bool          toBad   = resolveAllByNameQualified( pIng, to ).empty();
                        return notFoundAnswered( pathEndpointRefusal( pIng, from, to ),
                                                 NotFoundAnswer{ "path", { { "from", mcprefuse::cappedEcho( from ) }, { "to", mcprefuse::cappedEcho( to ) } },
                                                                 fromBad && toBad ? "both" : fromBad ? "from" : "to", notFoundNearOf( fromBad ? from : to ) }, false );
                    };
                    resp = !answer        ? errResult( -32603, "internal error: the path_between answer buffer lost bytes — no answer served" )
                         : answer->empty() ? pathNotFound()
                                           : textResult( *answer );
                }
                // `connect` — symbols as a JSON string array (the schema form) or a comma-string (lenient);
                // optional integer radius (core clamps to 1..12). One global computation, not a batch of paths.
                else if( name == "connect" && !path.empty() )
                {
                    // W3FIX M8: the array/comma-string read AND its 2..16 element-count domain come from the
                    // shared guarded reader. `symbols:5` used to read as absent ("missing required field:
                    // symbols" for a field that WAS sent) and `symbols:["main"]` got a bespoke fourth dialect
                    // ("connect needs 2..16 symbols (got 1)") with neither the domain clause nor an example.
                    const McpArrayArg              symbolsArg = mcpArrayArg( args, "symbols", true, 2, connectcfg::kMaxTerminals );
                    const std::vector<std::string> specs      = symbolsArg.strings;
                    // verifier N3: the radius went through a bare `std::uint32_t( radArg )` cast, so it wrapped
                    // MODULO 2^32 — radius:2^40 became 0, clamped to 1, and the verb answered a 1-hop question
                    // while echoing radius="1" as if that is what was asked. radius:3.7 truncated to 3; 0, -5
                    // and "abc" all silently became the default 6. §B8.1 ruled a value outside a declared band
                    // is REFUSED, not clamped, and that ruling stopped at the CLI's --connect-radius. Same
                    // shared reader as limit/offset, same band, same sentence shape.
                    static_assert( connectcfg::kMaxRadius == 12 && connectcfg::kMinRadius == 1,
                                   "the radius refusal names the band 1..12 in mcprefusal.h's kMcpValueFields and in the "
                                   "tools/list connect stanza — the core's clamp band moved; move both wordings with it" );
                    // N6: the missing-`symbols` refusal is the M7 table's sentence, not this branch's own
                    // pre-M7 wording — the specifics ("2..16 symbol names") live in the table's needs-text.
                    // M8 splits it from its twin: ABSENT is the M7 missing-field sentence, PRESENT-BUT-WRONG
                    // (bad shape or a count outside 2..16) is the M8 bad-value sentence, and they no longer
                    // share one message that was only ever right about one of them.
                    const McpIntArg   radiusArg = mcpIntArg( args, "radius", connectcfg::kMinRadius, connectcfg::kMaxRadius );
                    std::string       connErr   = !radiusArg.refusal.empty()  ? radiusArg.refusal
                                                : !symbolsArg.refusal.empty() ? symbolsArg.refusal
                                                : !symbolsArg.isPresent       ? mcprefuse::missingFieldRefusal( "connect" )
                                                                              : std::string{};
                    const std::uint32_t rad = radiusArg.isPresent ? std::uint32_t( radiusArg.value ) : connectcfg::kDefaultRadius;
                    const std::string   t   = connErr.empty() ? connectText( path, specs, rad, connErr, redactPtr ) : std::string{};
                    resp = t.empty() ? errResultMsg( -32602, connErr ) : textResult( t );
                }
                else if( name == "quality_delta" && !path.empty() )
                {
                    const auto [ j, qerr ] = qualityDeltaJson( path, qdShowStale );
                    resp = j.empty() ? errResultMsg( -32602, qerr.empty() ? std::string( "quality-delta unavailable" ) : qerr ) : textResult( j );
                }
                else if( name == "quality_baseline" && !path.empty() )
                {
                    // §B6 M9: over a multi-root `paths` workspace this verb used to render the raw \x1f-separated
                    // workspace REGISTRY KEY into a client-facing message — "could not write <key>/.ripwire_
                    // quality_baseline (unwritable directory?)" under -32603. Three lies in one sentence: an
                    // internal key shown as a path, an INTERNAL-ERROR code for a caller usage error, and a
                    // filesystem cause for a request-shape problem (the directory was perfectly writable; there
                    // simply is no single directory to write ONE sidecar into for N roots).
                    //
                    // The refusal is mcprefusal.h's singleRootRefusal, and §B6 M1 has now JOINED it: the
                    // multi-root check that used to sit here inline is the shared pre-dispatch gate above,
                    // reading kMcpSingleRootVerbs, so this verb's reason lives in the same table as the other
                    // six instead of being the one hand-written instance. Control only reaches here on a
                    // single-root path. It never renders the workspace key.
                    const auto [ j, qerr ] = qualityBaselineJson( path );
                    resp = j.empty() ? errResultMsg( -32603, qerr.empty() ? std::string( "could not write baseline" ) : qerr ) : textResult( j );
                }
                // L4: `explore` — ONE-call task orientation (routed ranking + bodies + callers + notes + tests_to_run
                // under a budget), the SAME handler --pack-task's CLI path calls (packTaskBundleText, packtask.h). D3:
                // "not-supported reflex" would be wrong for this pack — the emitted bundle is never "" for a resolved
                // task (the header comment always renders), so unlike most read verbs there is no not-found error here.
                // `pack_task` is the dispatch-only alias (same branch, not separately advertised in tools/list above).
                else if( ( name == "explore" || name == "pack_task" ) && !path.empty() && !task.empty() )
                {
                    // PAGING-POC (issue #294, ask (b)): explore's limit/offset — the same bounded pair the
                    // `for` twin takes (mcpPageArgs → pageWindow), refused-together with partition: a
                    // partitioned bundle has N+1 slices and no single page to walk.
                    const McpPageParse explorePage = mcpPageArgs( args );
                    if( !explorePage.refusal.empty() )
                    {
                        resp = errResultMsg( -32602, explorePage.refusal );
                    }
                    else if( ( explorePage.page.limit > 0 || explorePage.page.offset > 0 ) && partitionCount > 0 )
                    {
                        resp = errResult( -32602, "partition and limit/offset are mutually exclusive — a partitioned bundle has N+1 slices and no single page to walk" );
                    }
                    else if( givenIsPresent && partitionCount > 0 )
                    {
                        resp = errResult( -32602, "given and partition are mutually exclusive — a partitioned bundle has N+1 slices and no one ranking to put the site in front of" );
                    }
                    else
                    {
                    // W3FIX H4: `partition` used to be a bare `std::uint32_t( partitionArg )` cast — N3's
                    // radius bug, one field over — so partition:4294967299 ran a 3-way fan-out and
                    // partition:2^32 served a single bundle, both silently. The band is a DECLARED domain now
                    // (mcpIntArg above), and this tripwire holds the three places that spell it together.
                    static_assert( packpartition::kMinPartitions == 2 && packpartition::kMaxPartitions == 16,
                                   "the partition refusal names the band 2..16 in mcprefusal.h's kMcpValueFields and in the "
                                   "tools/list explore stanza — the core's band moved; move both wordings with it" );
                    static_assert( kMcpRecallTopKMax == 1000,
                                   "the top_k refusal names the band 1..1000 in mcprefusal.h's kMcpValueFields and in the "
                                   "tools/list memory_recall stanza — move all three together" );
                    resp = textResult( packTaskText( path, task, budgetTokens, redactPtr,
                                                     PackTaskForm{ partitionCount, noRoute, explorePage.page, explainAsk, givenArg } ) );
                    }
                }
                // L4: `from_trace` — maps a pasted stack-trace/sanitizer/compiler-error TEXT onto indexed symbols
                // (fromTraceBundleText, tracelocus.h) — the SAME assembler --from-trace's CLI path calls.
                else if( name == "from_trace" && !path.empty() && !trace.empty() )
                {
                    const FromTraceResult r = fromTraceText( path, trace, budgetTokens, redactPtr );
                    resp = r.isBufferLost ? errResult( -32603, "internal error: a from_trace buffer lost bytes — the bundle is withheld, not served without its blocks" )
                         : !r.ok          ? errResult( -32602, "no stack-trace / sanitizer / compiler frames found in `trace` — nothing to map" )
                                          : textResult( r.xml );
                }
                // L4: `edit_check` — did SYM's contract (params/publicness) change vs git HEAD (editCheckBundleText,
                // editcheck.h) — the SAME contract-comparison core --edit-check's CLI path calls.
                else if( name == "edit_check" && !path.empty() && !symbol.empty() )
                {
                    // §A6a: the verb now words its own refusal (symbol-not-found, or the ambiguity refusal —
                    // a symbol matching several definition SITES has several contracts, and this verb answers
                    // about one), so this stays the same single payload-or-refusal branch it always was.
                    // 2026-09-10: limit/offset are read by the SAME mcpPageArgs every paging verb uses. They
                    // window the UNFLAGGED context rows only — the flagged callers, their sites_l= and the def
                    // census ride every page in full (editcheck.h, editCheckRowWindow), so paging this verb
                    // cannot page away its own verdict.
                    resp = pagedResult( [ & ]( McpPageArgs pg )
                    {
                        const EditCheckReply r = editCheckText( path, symbol, newBody, pg, task );   // card A1: new_body ⇒ PREVIEW, never a write
                        return r.payload.empty() ? errResultMsg( -32602, r.refusal ) : textResult( r.payload );
                    } );
                }
                // lane/tc-sliceat: the ARISE def-use slice — sliceText owns the whole contract (resolution,
                // the @FILE:LINE seed, flow/depth pairing, every refusal), mirroring the CLI runSlice.
                else if( name == "slice" && !path.empty() && !symbol.empty() )
                {
                    // the legend VALUE was judged pre-dispatch with every other verb's (P1); slice compacts natively
                    // (F9/F11: the present-but-empty `legend:""` is refused there too, with the unknown-value case).
                    // M1: the POSTURE, not the literal spelling. slice is the one verb whose compact form is built
                    // by its own emitter rather than by the textResult rewrite, so passing `legendArg == "compact"`
                    // here while the default flipped produced TWO compact spellings that differ in root attribute
                    // ORDER (`<slice schema= sym= …>` from the rewrite vs `<slice sym= … schema= …>` native) — the
                    // default and the explicit argument answering differently, which compactlegendcheck (N) caught.
                    const SliceReply r = sliceText( path, symbol, var, flow,
                                                    sliceDepthArg.isPresent ? int( sliceDepthArg.value ) : 0, redactPtr,
                                                    legendCompactPosture );
                    resp = r.payload.empty() ? errResultMsg( -32602, r.refusal ) : textResult( r.payload );
                }
                // EDIT verbs — `file` (optional) is the disambiguating file-path substring for a same-named
                // symbol; the PAYLOAD is non-empty by the §H2 write-verb gate above (see isMcpEditVerb).
                else if( name == "replace_symbol_body" && !path.empty() && !symbol.empty() )
                {
                    resp = editResult( runEditVerb( path, mcpedit::Op::ReplaceBody, symbol, file, newBody, postCheck ) );
                }
                else if( name == "insert_before_symbol" && !path.empty() && !symbol.empty() )
                {
                    resp = editResult( runEditVerb( path, mcpedit::Op::InsertBefore, symbol, file, text, postCheck ) );
                }
                else if( name == "insert_after_symbol" && !path.empty() && !symbol.empty() )
                {
                    resp = editResult( runEditVerb( path, mcpedit::Op::InsertAfter, symbol, file, text, postCheck ) );
                // T4 lazy-body verb: return a def's full source by its stable handle (or a staleness/refusal message).
                }
                else if( name == "fetch_body" && !path.empty() && !handle.empty() )
                {
                    // Feature 2: a range is in play if EITHER bound was given. A lone start_line ⇒ start..EOF
                    // (endLine defaults to a huge value → clamps to the last line); a lone end_line ⇒ 1..end.
                    const bool      hasRange = hasStart || hasEnd;
                    const long long s        = hasStart ? startLine : 1;
                    const long long e        = hasEnd   ? endLine   : ( hasStart ? (long long)0x7fffffff : 0 );
                    const FetchOutcome fo = fetchBody( path, handle, s, e, hasRange, redactPtr );
                    // V3/RN1: withHandleRootProvenance owns the omitted-`path`-vs-rename fork.
                    resp = fo.ok ? textResult( fo.resultJson )
                                 : errResultMsg( fo.errCode, mcprefuse::withHandleRootProvenance(
                                       fo.message, fo.unresolvedHandle && !rootFromCaller, path ) );
                }
                // A4-R3 batch verb: N read sub-queries over `path` in one round-trip. A malformed/empty
                // `queries` array is a whole-request error; a bad SUB-query (unknown verb, missing arg, not
                // found) is an inline per-<q> error and never fails the batch. Over-cap batches are honest
                // (capped="1", n<requested) rather than silently truncated.
                else if( name == "batch" && !path.empty() )
                {
                    // N6: an ABSENT `queries` speaks the M7 table's sentence. W3FIX M8 splits its twin back
                    // out: `queries:5` and `queries:[1,"x",null]` are PRESENT-but-wrong-shaped, and answering
                    // those with "missing required field: queries" tells the caller to send a field they did
                    // send — the absent-vs-wrong-shape collapse. Wrong shape now gets the M8 bad-value
                    // sentence with the domain and the value as typed.
                    const McpArrayArg queriesArg = mcpArrayArg( args, "queries", false );
                    const std::string arr        = queriesArg.isPresent ? queriesArg.span : std::string{};
                    if( !queriesArg.refusal.empty() )
                    {
                        resp = errResultMsg( -32602, queriesArg.refusal );
                    }
                    else if( !queriesArg.isPresent )
                    {
                        resp = errResultMsg( -32602, mcprefuse::missingFieldRefusal( "batch" ) );
                    }
                    else
                    {
                        // M5 (capture-audit 2026-09-04): BOTH grammars. `queries` may be the
                        // `{verb, …args}` objects this surface has always taken, OR the `"verb:arg"` lines
                        // the CLI --batch file takes — the capture's own example used the second and got a
                        // refusal captioned as a success. The string form is accepted only when EVERY
                        // element names a verb batch actually serves (isBatchCliSpec), so the hostile
                        // `queries:[1,"x",null]` the M8 bad-value refusal covers keeps getting that
                        // refusal instead of being reinterpreted as a sub-query named "x". Objects win a
                        // mixed array: an array that already parses as objects is answered as one.
                        std::vector<std::string> objs = mcpdetail::arrayObjects( arr );
                        // F8 (capture-audit verify-wave2 2026-09-05): a MIXED array used to fall through to
                        // the object reader, which discards the strings — two sub-queries in, one answered,
                        // and `requested="1"` telling the caller they asked for one:
                        //   queries:["callers:rankGraphTeleport", {"verb":"slice","symbol":"…"}]
                        //   → <batch n="1" requested="1" cap="16">…  exit 0, isError unset
                        // requested= is the CALLER'S array length or it is not a disclosure, and dropping a
                        // member in silence is the HIGH class this round exists to remove. M5 is what makes
                        // mixing a natural mistake — both grammars are now documented as accepted — so the
                        // two are accepted separately and never blended: an array is all objects or all
                        // served-verb strings, and anything else is refused NAMING the count that would have
                        // been dropped. (Objects still win nothing by default: an all-object array parses as
                        // objects, an all-string array as specs, exactly as before.)
                        // the TOP-LEVEL elements — not arrayStrings, which also finds the keys and values
                        // INSIDE each object and would call every object array "mixed" (measured: an
                        // all-object one-element array read as 1 object + 4 strings).
                        const std::vector<std::string> elems = mcpdetail::arrayTopLevelElements( arr );
                        std::size_t nObjElems = 0, nStrElems = 0;
                        for( const std::string& e : elems )
                        {
                            if( !e.empty() && e.front() == '{' ) { ++nObjElems; }
                            else if( !e.empty() && e.front() == '"' ) { ++nStrElems; }
                        }
                        if( nObjElems > 0 && nStrElems > 0 )
                        {
                            resp = errResultMsg( -32602,
                                       "queries mixes the two grammars: " + std::to_string( nObjElems )
                                     + " sub-query object(s) and " + std::to_string( nStrElems )
                                     + " \"verb:arg\" string(s). Send one or the other — a mixed array can only be "
                                       "answered by dropping members, and this verb does not drop members silently "
                                       "(e.g. [{\"verb\":\"callers\",\"symbol\":\"parseArgs\"}] or [\"callers:parseArgs\"])" );
                            objs.clear();
                        }
                        else if( objs.empty() )
                        {
                            const std::vector<std::string> specs = mcpdetail::arrayStrings( args, "queries" );
                            const bool allServed = !specs.empty()
                                                && std::all_of( specs.begin(), specs.end(),
                                                                []( const std::string& q ) { return isBatchCliSpec( q ); } );
                            if( allServed )
                            {
                                for( const std::string& q : specs )
                                {
                                    if( std::string obj = batchObjectFromCliSpec( q ); !obj.empty() )
                                    {
                                        objs.push_back( std::move( obj ) );
                                    }
                                }
                            }
                        }
                        const std::size_t               requested = objs.size();
                        if( !resp.empty() )
                        {
                            // the mixed-array refusal above already answered this request
                        }
                        else if( requested == 0 )
                        {
                            resp = errResultMsg( -32602, mcprefuse::badValueRefusal( "queries", arr ) );
                        }
                        else
                        {
                            const std::size_t     take = std::min<std::size_t>( requested, kBatchCap );
                            std::vector<BatchSub> subs;
                            subs.reserve( take );
                            for( std::size_t i = 0; i < take; ++i )
                            {
                                subs.push_back( runBatchSub( path, objs[i], topK, stable, redactPtr, legendCompactPosture ) );
                            }
                            // notfound-on-cut: a sub-query's not-found is an ok="0" err= inside a RESULT, not a JSON-RPC error, so
                            // errResult never saw it — it takes the same partial-index clause (one helper, memoryStopSuffix)
                            for( BatchSub& sub : subs )
                            {
                                if( !sub.ok )
                                {
                                    sub.err += memoryStopSuffix( sub.err );
                                }
                            }
                            // M1: the posture reaches INSIDE the CDATA — the rule, its measurement and the one
                            // skipped verb live once, on applyCompactToBatchSubs (mcpverbs.h), because the CLI
                            // --batch path needs exactly the same thing.
                            if( legendCompactPosture )
                            {
                                applyCompactToBatchSubs( subs );
                            }
                            // r2-LO: …and the ref posture reaches inside it too, sub-answer by sub-answer, on the verbs
                            // whose legend the dictionary holds — the standalone twins' own rule (legendRefPosture).
                            if( legendRefPosture )
                            {
                                for( BatchSub& sub : subs )
                                {
                                    if( sub.ok && ( mcpVerbDeclaresLegend( sub.verb ) || sub.verb == "for" ) )
                                    {
                                        legenddict::applyRefPosture( sub.payload, *legendSession );
                                    }
                                }
                            }
                            resp = textResult( batchText( subs, requested, kBatchCap ) );
                        }
                    }
                }
                else
                {
                    // §B6 M9: "unknown tool or missing args" ran TWO failures with different fixes into one
                    // sentence and named neither the verb nor a near-miss — with the whole 30-name registry
                    // in-process one call away. Split: a known verb with an incomplete argument set gets the
                    // table's message (above); an unrecognised name gets its own refusal, WITH the near-miss
                    // the `flags` verb has offered since it shipped.
                    const std::string missing = missingArgMsg();
                    if( !missing.empty() )
                    {
                        resp = errResultMsg( -32602, missing );
                    }
                    else
                    {
                        std::vector<std::string_view> knownVerbs;
                        knownVerbs.reserve( kMcpVerbCount + std::size( mcprefuse::kMcpVerbAliases ) );
                        for( const McpVerbInfo& info : kMcpVerbTable )
                        {
                            knownVerbs.push_back( info.name );
                        }
                        // W3FIX M4: the callable ALIASES join the near-miss pool (a `packtask` typo should land
                        // on `pack_task`, which this server answers) — the printed COUNT below stays the
                        // advertised one, which is what "call tools/list for the N available tools" promises.
                        const std::size_t advertisedCount = mcpAdvertisedToolCount( policy );   // --mcp-tools: the listed count
                        for( const mcprefuse::McpVerbAlias& alias : mcprefuse::kMcpVerbAliases )
                        {
                            knownVerbs.push_back( alias.alias );
                        }
                        // code stays -32602 (what this arm has always sent for an unknown tool); the FIX
                        // here is the message, and changing the code too would break callers switching on it
                        // for a reason unrelated to the finding.
                        resp = errResultMsg( -32602, mcprefuse::unknownVerbRefusal( knownVerbs, name, advertisedCount ) );
                    }
                }
            }
            catch( const FileGraphStopped& stopped )
            {
                // A failed build (infra/fileGraphStop.h): the fold stopped at the hard line, or the file graph passed a 32-bit offset, or an
                // allocation failed inside it. No store was returned, so nothing answered, and nothing is remembered: the half-built index is
                // released (valid=false, bulk gone) and the next call rebuilds, under the same limit it is checked against again.
                releaseMcpIndexMemory();
                memguard::answerStops();
                DISCLOSE( Diagnostics::answerRefused, "mcp: a call whose file-graph fold stopped is refused with an MCP error naming the stop; the index is released, the next call rebuilds" );
                resp = errResultMsg( -32000, memguard::hardStopLine( "graph build", {}, stopped.why() ) + "; this call was refused, the index was released and the next call retries the build" );
            }
            catch( ... )
            {
                resp = errResult( -32603, "internal error" );
            }

            // one deterministic per-request summary line when anything was masked (no-op otherwise) —
            // mirrors the CLI's end-of-run reportRedactions, on stderr so the JSON-RPC stream stays clean.
            reportRedactions( stderr, redactCounts );
        }
        // §B6 M6: the `method.empty()` → `-32700 "parse error"` arm that used to sit here is GONE. It was the
        // catch-all four unrelated inputs shared — a truncated frame, a spec-legal batch array, a wrong-typed
        // `method`, and real garbage — each of which now has its own refusal with its own code, upstream of
        // this chain (the framing gate and the two envelope checks above). By the time control reaches here,
        // `method` is a non-empty string, so this arm could only ever have been reached by the four cases that
        // no longer arrive: keeping it would be keeping the sentence that made them indistinguishable.
        else
        {
            resp = "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":-32601,\"message\":\"method not found\"}}";
        }

        out.resp       = std::move( resp );
        out.timingVerb = std::move( timingVerb );
        return out;
    }
}

// input blow-up guard: the stdio transport's own bound on a single request LINE, mirroring
// mcpserver.h's kMaxBodyBytes (8 MiB) for the HTTP transport — HTTP was already immune (a
// Content-Length-short/over-limit body never reaches dispatch), stdio was not: readByteSafeLine grows
// without limit by design (the right contract for its OTHER callers, gitmine.h's pipe readers), so a
// runaway or hostile stdio peer could exhaust memory one line at a time on a long-lived server. Sized a
// little above HTTP's bound rather than equal to it: a stdio edit-verb call (replace_symbol_body /
// insert_*_symbol) carries its payload inline in the SAME line as the rest of the request, where an HTTP
// JSON-RPC body is comparably sized — "tens of MB", not the same single figure. A plain decimal literal
// (not `32u * 1024u * 1024u`) on purpose: docs/limits_build.py's DECL regex only captures a bare number,
// and kMaxBodyBytes above being spelled as an expression is why that cap is undocumented today — the
// same gap this constant does not want to repeat.
inline constexpr std::size_t kMcpStdioLineMaxBytes = 33554432;   // 32 MiB

// The over-limit-line refusal runMcp()'s stdio loop sends when readByteSafeLineBounded reports overflow.
// `line` in that case holds only the first kMcpStdioLineMaxBytes bytes, which is not the request, so it
// is never handed to dispatchMcpLine — this is the whole answer, not a dispatch. id:null per JSON-RPC 2.0
// (no field in an over-limit line is reliably the caller's id), the same posture dispatchMcpLine's own
// framing gate takes for a frame it cannot trust (mcpjson.h checkFrame). The caller's loop still owns
// "keep serving" — this function only writes the one response line.
inline void emitMcpStdioLineOverflowRefusal()
{
    rw::emitTo( stdout, "{{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{{\"code\":-32600,"
                         "\"message\":\"request line exceeds the {}-byte limit\"}}}}\n",
                kMcpStdioLineMaxBytes );
    std::fflush( stdout );
}

// What `ripwire [root…] --mcp` hands the stdio loop — the stdio twin of mcpserver.h's McpHttpConfig. `root`/`roots` are
// the positional args (roots.size()>=2 = a multi-root workspace); both empty for the pre-X7 "no startup root" mode, in
// which every request must still name its own `path` exactly as before. toolMask/toolSpec are --mcp-tools, already
// validated by main.cpp (the whole catalog by default).
struct McpStdioConfig
{
    int                      topK     = 200;
    bool                     stable   = false;
    bool                     noRedact = false;
    std::string              root;
    std::vector<std::string> roots;
    McpToolMask              toolMask = kMcpAllToolsMask;
    std::string              toolSpec;
    bool                     legendInline = false;   // --mcp-legend=inline: the session opens only on a read of the core
};

// The stdio server's dispatch policy. Same root plumbing as runMcpHttp(), building McpDispatchPolicy::defaultRoot
// instead of ::pinnedRoot (D3/D4).
inline McpDispatchPolicy mcpStdioPolicy( const McpStdioConfig& config )
{
    // X7 (D3/D4): resolve the SOFT stdio default root, same shape as runMcpHttp()'s pinnedRoot resolution
    // (mcpWorkspaceKey for 2+ roots, else a plain mcpCanonRoot) but never refuses to start — a malformed
    // multi-root set just leaves defaultRoot empty (falls back to the pre-X7 "every request names its own
    // path" behavior) rather than exiting, since stdio has no analogous "refuse to bind" moment.
    std::string defaultRoot;
    if( config.roots.size() >= 2 )
    {
        std::string wsErr;
        const std::string key = mcpWorkspaceKey( config.roots, wsErr );
        if( !key.empty() )
        {
            defaultRoot = mcpCanonRoot( key );
        }
    }
    else if( !config.root.empty() )
    {
        defaultRoot = mcpCanonRoot( config.root );
    }

    // stdio: no HARD workspace pinning (pinnedRoot stays ""), edit verbs allowed; r2-LO: this process's one legend session
    McpDispatchPolicy policy{ .legendSession = &mcpStdioLegendSession() };
    policy.defaultRoot = defaultRoot;   // "" unless a startup root was given — see the comment above
    policy.toolMask    = config.toolMask;  // --mcp-tools
    policy.toolSpec    = config.toolSpec;
    policy.legendOpensOnFirstAnswer = !config.legendInline;   // lean-answers lane: the default session posture

    // R2a (the 2026-08-12 usage mine): with NO startup root, resolve the launch cwd ONCE as the softest
    // default — see McpDispatchPolicy::assumedRoot for the full contract and mcpResolveAssumedRoot for
    // the guards ("/" and $HOME are nobody's workspace; getcwd failure degrades to the refusal).
    if( defaultRoot.empty() )
    {
        policy.assumedRoot = mcpResolveAssumedRoot( &policy.noRootReason );
    }
    ENSURES( policy.pinnedRoot.empty(), "stdio never pins a workspace" );
    return policy;
}

// The work keys of the RIPWIRE_MCP_TIMINGS line (McpRequestTiming, mcpindex.h): the test-only work counters a request
// can move, one key each, in this fixed order. Keys are stable names for readers; a family with several counters of one
// unit sums them (vri_asks, vri_steps). qscan_* reuse the RIPWIRE_TEST_QUALITY_SCAN_COUNTERS names (quality.h).
inline std::span<const WorkField> mcpWorkFields()
{
    const quality::QualityScanCounters& q = quality::qualityScanCounters();
    const VriBySymbolStats&             v = g_vriBySymbolStats;
    static const std::array<WorkField, 17> fields { {
        { "dym_passes", { &dym_detail::g_dymOsaCounters.passes } },                                   // didyoumean.h: boundedOsa DP passes
        { "dym_cells", { &dym_detail::g_dymOsaCounters.cells } },                                     // ... and the cells they filled
        { "bracelex_passes", { &g_braceLexCounters.passes } },                                        // cppscopechain.h: whole-file brace-lex passes
        { "bracelex_bytes", { &g_braceLexCounters.bytes } },                                          // ... and the bytes they walked
        { "vri_asks", { &v.madeInAsks, &v.sitesInAsks, &v.postSitesInAsks, &v.targetsAsks } },        // valuerefindex.h lookups
        { "vri_steps", { &v.madeInSteps, &v.sitesInSteps, &v.postSitesInSteps, &v.targetsSteps } },   // ... entries they examined
        { "kmp_passes", { &worktree_detail::g_worktreeKmpCounters.passes } },                         // forworktreeprior.h: KMP searches
        { "kmp_steps", { &worktree_detail::g_worktreeKmpCounters.compared } },                        // ... and their character steps
        { "qscan_defect_line_bytes", { &q.defectLineBytes } },
        { "qscan_defect_owner_defs", { &q.defectOwnerDefs } },
        { "qscan_rust_drop_defs", { &q.rustDropDefs } },
        { "qscan_defect_credit_cmp", { &q.defectCreditCmp } },
        { "qscan_similar_row_cmp", { &q.similarRowCmp } },
        { "qscan_heal_filled_cmp", { &q.healFilledCmp } },
        { "qscan_near_move_cmp", { &q.nearMoveCmp } },
        { "qscan_shrink_lcs_cells", { &q.shrinkLcsCells } },
        { "qscan_loop_reads", { &q.loopReads } },
    } };
    return fields;
}

// stdio MCP loop: one JSON object per line. Returns the process exit code.
inline int runMcp( const McpStdioConfig& config )
{
    // MEASURE-FIRST instrumentation (RIPWIRE_MCP_TIMINGS, off by default → byte-identical + silent server, same
    // discipline as ingest.cpp's RIPWIRE_CACHE_STATS). When set, emit ONE stderr TSV line per handled request:
    //   ripwire-timing verb=<v> wall_ms=<f> rebuilt=<0|1> vri=<0|1> hmint=<N> <work key>=<N> ...
    // (McpRequestTiming, mcpindex.h, writes it; vri=1: this request built the value-reference index; the work keys are
    // this request's share of the work counters, mcpWorkFields above.)
    // stderr only, so the JSON-RPC stdout stream is untouched and every determinism/protocol gate is unaffected.
    // NOTE: the design specified a `--mcp-timings` CLI flag; cli.h/main.cpp are owned by a concurrent agent this
    // round, so we use the env var instead (recorded in bench/PROFILE.md's appendix) — same zero-cost-off contract.
    const bool timingsOn = std::getenv( "RIPWIRE_MCP_TIMINGS" ) != nullptr;

    const McpDispatchPolicy policy = mcpStdioPolicy( config );

    // R4: readByteSafeLineBounded, NOT std::getline( std::cin, ... ) — libc++'s getline narrows
    // int_type→char on every std::cin byte, so a single 0x80..0xFF request byte aborted the sanitizer
    // build and left this whole server surface dark for non-ASCII input. Same byte-safety and delimiter
    // contract as readByteSafeLine (stdinline.h) — delimiter consumed, trailing '\r' kept — bounded at
    // kMcpStdioLineMaxBytes (see its own comment) rather than growing without limit: a stdio peer is
    // untrusted the same way an HTTP one is, and HTTP has had a body cap since mcpserver.h existed.
    std::string line;
    bool        lineOverflowed = false;
    while( readByteSafeLineBounded( stdin, line, kMcpStdioLineMaxBytes, lineOverflowed ) )
    {
        if( lineOverflowed )
        {
            // The server keeps serving: this refusal costs one line, not the connection.
            emitMcpStdioLineOverflowRefusal();
            continue;
        }
        if( line.find_first_not_of( " \t\r\n" ) == std::string::npos )
        {
            continue;
        }

        // per-request timing capture (only when the env observable is on — zero clock/atomic work otherwise).
        const McpRequestTiming timing( timingsOn, mcpWorkFields() );

        const McpDispatchResult r = dispatchMcpLine( line, config.topK, config.stable, config.noRedact, policy );
        if( r.isNotification )
        {
            continue;
        }

        std::fputs( r.resp.c_str(), stdout );
        std::fputc( '\n', stdout );
        std::fflush( stdout );

        // MEASURE-FIRST per-request timing line (stderr only, env-gated). Emitted AFTER the protocol response is
        // flushed so it can never interleave into the JSON-RPC stdout stream (McpRequestTiming, mcpindex.h).
        timing.emit( r.timingVerb );
    }
    return 0;
}

}   // namespace rw
