#pragma once
// compactlegend.h — the --legend=compact dialect for EVERY XML verb (capture-audit 2026-09-04, lane L7, P1).
//
// WHY ONE LAYER AND NOT SIXTY EDITS. Lens 8 measured the bill: twelve verbs spend >80% of their bytes on the
// legend, the canonical ten-verb edit loop pays 29,824 B of legend per session for ~9 KB of rows, and the
// MCP server re-pays it on every call. --for/--grep/--slice grew a compact dialect by hand (each emitter
// branching on the posture); the other ~60 XML roots are printed by as many emitters. Compact is therefore
// applied HERE, once, to the finished document: the explanatory comments are replaced by ONE legend (schema id +
// the verb's purpose + a reading for every completeness attribute the document actually carries), held to that
// verb's measured byte pin (test/compactlegendcheck.sh pinFor: the pins fit the definitions, docs/METHODOLOGY.md §9),
// the root gains schema="ripwire.<key>/v1", and every payload byte is untouched — rows, root attributes, CDATA
// bodies, and the comments that CARRY DATA (the map header's <!-- files= … -->, pack-task's <!-- body omitted … -->,
// the <!-- +more --> marker, --notes' counted header). The full dialect (--legend=full; the default before L1) never passes
// through this file. Compact is the CLI default since L1 (cli.h kDefaultLegendPosture).
//
// WHAT IS PROSE. A comment is explanatory prose iff it starts with one of kCompactProsePrefixes and none of
// kCompactDataPrefixes — the prefixes are the legend openers the emitters use (`<!-- ripwire <verb>: …`, the
// shared root=/at=/pr_iters=/metrics: blocks). Anything else is data and stays. A comment that already spells
// a `/v1:` schema id is a NATIVE compact legend (for/grep/slice emit their own) and is kept as-is; a root that
// already carries schema= is left alone entirely — the layer never double-compacts.
//
// THE COMPLETENESS VOCABULARY is emitted present-only: a term rides the legend iff the payload carries the
// attribute (or, for a MapHeaderRead term, iff the kept map header carries the field). The counts_floor reading
// keeps floormarkcheck's anchor ("is a FLOOR, never a total") verbatim — one attribute, one reading, in both
// dialects (lane L4's law).
//
// CONSUMERS: main.cpp (CLI — stdout is captured for the run and rewritten once), mcp.h (the textResult
// envelope, under the opt-in `legend:"compact"` argument). Gate: test/compactlegendcheck.sh (U)/(L)/(M)/(D)/(S).

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "infra/Diagnostics.h"   // EXPECTS/ENSURES — the reprice's contract
#include "lookupstopswitch.h"     // S4 STOP-PAGE: kStopReading — the stop= reading, one text for every verb that prints it
#include "exploratorystopswitch.h" // EXPLORATORY-STOP: the impact page's stop= and covered_d= readings
#include "impactptrswitch.h"       // IMPACT-POINTER-TAIL: the impact <t> pointer row reading
#include "langfacts.h"            // LangFacts::aliasTargetDefs — which row-kind comment a row's language reads
#include "lintrules.h"            // langOfPath — THE extension-to-language table; a row's file names its language

namespace rw
{


// One entry per XML root the tool emits. `key` is the schema id stem (ripwire.<key>/v1); `purpose` is the reading
// of the verb and of the root vocabulary EVERY answer of that root carries. Its bytes count against the verb's
// per-verb pin in test/compactlegendcheck.sh, and that pin is measured from the definitions, never the reverse.
// Roots shared by several verbs (`r` = the ranked map family, `ctx` = the bundle family) are disambiguated by a
// HINT: main.cpp compactLegendHint reads it off the answer (the root picks the family, then the mark the answering verb
// writes), and mcpverbs.h mcpCompactLegendHint keys it by verb name.
struct CompactLegendSpec
{
    std::string_view rootTag;
    std::string_view key;
    std::string_view purpose;
};

inline constexpr CompactLegendSpec kCompactLegendSpecs[] =
{
    // ── the ranked-map family (root <r>) — hinted by the map-shaping flag that rode along ──
    { "r",   "map",        "ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data" },
    { "r",   "map-diff",   "the ranked map anchored at at=: what the diff touched, the map's row vocabulary" },
    { "r",   "metrics",    "the ranked map with per-symbol metrics" },
    { "r",   "around",     "call neighbourhood of of=: depth= hops, fanout= kept per hop; absent rows lie outside that boundary" },
    // NOTFOUND-EXTERNAL item 3 (verbs_navigate.h runAround): the not-found answer --around now prints under its own root
    { "around", "around-miss", "--around found no definition of of=: the not-found answer, nothing listed (exit stays 1)" },
    { "r",   "query",      "lexical-rank map for the query term, the map's row vocabulary" },
    // ── the bundle family (root <ctx>) ──
    { "ctx", "pack-signatures", "the ranked map plus <sigs><d l= n= sc= pure=> signature rows" },
    { "ctx", "pack-top-n", "the ranked map plus <src p=> bodies of the top-N symbols" },
    { "ctx", "skipped",    "why the index lacks a file <f p= why= bytes= limit= ext=>; indexed but unvouched <h p= why= err= err_ratio=>; <lang> census" },
    { "ctx", "notes",      "field notes by target: <target id= dangling=> holds <note d= sha= branch=>; the kept count comment: notes= rows, targets= <target> rows, dangling= targets matching nothing indexed (listed, surfaced nowhere)" },
    { "ctx", "lego",       "ONE interface/base type: <iface n= p= defs= implementors=>, its <m> method contract, every implementor" },
    { "ctx", "expand",     "full bodies: <bodies shown= total= capped=> of <b t= l= p= n= sibs= sibs_total= sibs_capped= inc=>; <calls><c n= l= p=> resolved callees (p= when not the b's file)" },
    // PR #215 review item 9: --expand has TWO servings and they share no element. The line above describes the
    // BUNDLE serving; the whole-file serving is <src p= sym=> with <s n= sc= l=/> anchor rows and no <bodies> at
    // all, so that line described a shape the document does not contain — and was LONGER than the full dialect's
    // own clause, which compactlegendcheck's "compact must shrink" arm reads as the contradiction it is.
    // LEGEND-PRESENT-ALL: the <s> anchor rows ride only a file with a SCOPED symbol (serialize.h hasScopeAttr), so their reading is the
    // expand-file-keyed <s> term below, not this line every whole-file answer carries.
    { "ctx", "expand-file", "the file's own text: <src p= sym=>" },
    // pack-task (2026-09-12; PB1 2026-11-19): the bundle's own vocabulary reads here, checked against packtask.h. task= is the task
    // text (a bare --pack-task refuses); <sigs> is the --for head (e= the end line, files_first= its round robin by file);
    // <bodies> holds ONE served <b> and a <bn next=> pointer row per candidate not served (bodyless= those with no body at all);
    // <calls><c> are a body's callee signatures; <callers> rows are the key body's 1-hop callers, of_top=1; <tail> is --for's
    // file tail; run= rides a <test> row only when a runner is derivable (testmap.h runHint).
    // The <d> lens facts and route= ride only some answers and are present-only terms below. compactlegendcheck (D36).
    // ── the budgeted-bundle candidate page (root <sigs>; issue #294 / PR #362) — hinted by the window
    // flag pair that rode along, and reached from the pack-task hint too (the root-attr adjust below):
    // one spec for both verbs and both dialects, because the page is ONE document shape.
    { "sigs", "candidate-page",
      "budgeted-bundle candidate page: a resumable window over the ranked candidate set the bundle cuts, for task= under budget_tokens=, one tier per page, ranks global across pages" },
    { "ctx", "pack-task",  "one-call task bundle for task= under budget_tokens=: <sigs><d n= sc= l= e= p=> ranking (the for head) > <bodies><b t= n= p= l=> the ONE key body, with <calls><c n= l= p=> callees; <bn t= n= p= l= next=> a candidate not served (next= its expand); shown=/total= count SERVED bodies; bodyless= have no body at all > <callers><s rel=caller> its 1-hop callers (of_top=1) > notes > <tests><test p= run=> (run= when derivable) > <tail><t p= sym=> file-grain rows, weaker than ranked: total= positive-score files, next= the file page from the first row unprinted" },
    { "ctx", "from-trace", "trace frames mapped to indexed symbols, innermost first; the innermost in-corpus body included" },
    { "ctx", "exemplar",   "the best-in-class instance of kind= for the task, chosen by role: <exemplar n= p= in= ccx= tested=>, <bodies><b> to imitate" },
    { "ctx-partitions", "pack-task", "N minimally overlapping agent bundles carved along call-graph communities plus one shared core; each <bundle> wraps a <ctx>; bundle role=core|partition i= symbols= modules= bytes= tokens=: one agent's ctx, symbols= ids assigned, bytes= its size; tokens= = est_tokens= = bytes/2.36 (flat, the densest rate, the inner ctx est_tokens= too). Inner ctx task= root= budget_tokens= dropped_positive=: the task, p= base, the slice's token target, ranked candidates its budget cut. of_top=: the key body (callers); s rel=caller: its 1-hop callers; d e=: the definition's end line; sigs files_first=: the head's round robin by file; sigs docs_dropped=: shown rows whose doc comment the ladder shed; bn t= n=: a body candidate not served, next= the expand call that serves it" },
    // ── navigation ──
    // LEGEND-PRESENT-ALL: hop_tested=/hop_untested= are not on every callers root (the stop page drops them, lookupstop.h
    // kCallersDropped), so their mention is a present-only callers-keyed term, not this line.
    { "callers",     "callers",     "1-hop CALLERS of of= (defs= matched, count= distinct symbols): <s t= n= p=>" },
    { "callees",     "callees",     "1-hop CALLEES of of= (defs= matched, count= distinct symbols): <s t= n= p= role= tested=>" },
    { "uses",        "uses",        "resolvable use-sites of of=: <u role=call|macro|read|write|import|extends|type p=file:line in_id=>" },
    // impact (2026-09-12, the fourth sweep): defs=/reaches=/radius_tested=/radius_untested=/importers= ride EVERY answer of this
    // root (the CLI XML and columnar forms and the MCP twin all write them) and were defined only by the full legend, so they read
    // here beside the rows this line already named, present exactly when the root is. Checked against the emitters: reaches= is
    // transitiveCallers( defs ), the defs themselves excluded; radius_tested= counts isTestedByReach, which never counts a test
    // symbol (a seed), and a test in the reach set is counted apart in radius_tests= (IMPACT-TEST-TIER); importers= is impactImportTier's one-hop set of
    // files whose include/import resolves to a def's file. shown_importers= is a present-only term: the columnar form omits it.
    { "impact",      "impact",      "transitive blast radius of of=: <s t= n= p=> reach set, <f p=> importers; defs= matched, reaches= their transitive callers, radius_tested= non-tests an indexed test reaches, radius_untested= the rest; importers= files that #include/import a def's file" },
    { "defs",        "defs",        "per <name q= defs=> the parsed definitions the name binds (defs= groups; a prototype with its definition is one): <d n= t= p= sel= lang= class=source|test in=>, sel= binds that one alone in any SYM verb, in= distinct callers (a floor); source first, then in=, then path" },
    { "path",        "path",        "one DIRECTED call path from= to to=, each <s t= n= p=> a hop; reachable=0 hops=0 when none shown" },
    { "connect",     "connect",     "minimal joining subgraph: <g> groups, <t> terminals, <s connects=> joins, <e f= t=> edges, <unconnected>" },
    { "at",          "at",          "enclosing-definition chain at p=:l=: sym= innermost, chain= outermost-first, <s n= t= l= el=> spans" },
    { "mentions",    "mentions",    "markdown FILES naming of= in backticks (docs=, sections=): <doc p= mentions=>; not a call edge" },
    { "whereis",     "whereis",     "every LOCAL ref whose tree holds sym= (refs_scanned=, blobs=), HEAD first: <hit ref= tip= date= p= l= kind= t=>" },
    { "verify",      "verify",      "ONE structured claim, verdict=confirmed|refuted|unknown, its witness rows <s t= n= p=> inline" },
    { "query",       "graph-query", "graph-query expression over the symbol graph: <s t= n= p=> matching rows" },
    { "match",       "match",       "tree-sitter structural query: <m p= in=> captured nodes with their enclosing symbol; grammars=/eligible_files= the scope" },
    { "grep",        "grep",        "literal/regex scan grouped by file: <f p=><hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index" },
    { "exemplar",    "exemplar",    "the best-in-class instance of kind= for the task, chosen by role: n= p= in= ccx= tested=, <bodies><b> to imitate" },
    { "batch",       "batch",       "n= read sub-queries in one sweep (requested=, cap=): each <q> wraps one sub-answer verbatim in CDATA" },
    { "task-route",  "help-task",   "which verb answers this task: status=recommend|abstain confidence= score= margin=, <facts> the evidence" },
    { "slice",       "slice",       "name-based def-use rows of one variable in one definition: <s l= k=def|use|both|scope t= [b= pp= rd=]> (rd= reaching-def lines per reach=cfg|linear), <v n= l= t=> inventory; steps=/depth= flow" },
    // ── change / quality ──
    { "edit-check",   "edit-check",   "sym='s contract NOW vs HEAD: status=unchanged|new-symbol|contract-change; <c n= p= incompatible=1 sites_l=> callers" },
    // safe-delete (2026-09-12, the fourth sweep): radius_tested=/radius_untested= ride every answer and read here, by the same
    // isTestedByReach lens as --impact's pair (verbs_navigate.h runSafeDelete), over impact_reaches= instead of reaches=. The
    // sweep's last pass read the rest of that root against runSafeDelete: t= and p= are defs[0]'s, the tower-front match
    // resolveAllByNameQualified returns. That is a MATCH, not always a definition (the sweep's design review): on a
    // header-qualified file:name selector the decl→def widening keeps the declarations beside the definitions it adds
    // (graph.h declToDefFollowThrough), and a declaration can hold the front, so the reading names the unit defs= counts.
    // ambiguous_callers= counts callers whose g.ambOut is non-zero; dead_code_candidate=1 needs defs=1, no 1-hop caller,
    // deadCodeEligibleKind (SymKind::Function with a body, not in a .h/.hpp/.hh/.hxx path) and a whole-word `static` inside the
    // signature span (quality.h sourceHasStaticToken).
    { "safe-delete",  "safe-delete",  "can sym= go, a READ never a verdict: callers= impact_reaches= uses= tested_self= risk=; <c n= p= amb=>; radius_tested= non-tests of impact_reaches= an indexed test reaches, radius_untested= the rest; t= p= its tower-front match's kind and file:line; defs= matched; ambiguous_callers= callers with a call split over several defs; dead_code_candidate=1 only at defs=1 with no caller, for a t=fn with a body, outside .h/.hpp/.hh/.hxx, whose signature spells static (0 never means in use)" },
    { "quality-delta","quality-delta","only what the change made WORSE vs baseline=: regressions= minor= gating=; <r kind= sym= p= was= now= gating= bar=>, <sa> acked" },
    { "test-gate",    "test-gate",    "tests <t p= changed= partner= hops= run=> + untested blast radius <u sym= p= l= ccx=>; exit 4 while either exists" },
    { "affected",     "affected",     "test files that transitively reach the changed files/symbols: <test p= partner= hops= run=> in evidence order (order= partners=); seeded_by= the reading taken" },
    { "exercises",    "exercises",    "NON-TEST symbols this test transitively calls (what it covers): <t p= run=>; the inverse of affected" },
    { "pr-context",   "pr-context",   "review bundle per changed file vs base=: symbols, callers, blast radius, tests, owners" },
    { "dmm",          "dmm",          "Delta Maintainability Model base=→target=: dmm= good/(good+bad) units by size_metric=; <p k= dmm= good= bad= d_low= d_high=>" },
    { "handoff",      "handoff",      "continuation packet for the NEXT session: <verified changed= blast_files=>, <tests n=>, <heuristic n= candidates=>, <note>, <doc p=>" },
    { "merge-scout",  "merge-scout",  "cross-branch overlap of arms= refs: <arm ref= base= changed= head_conflicts=>, <pair a= b= conflicts= risks=>, <landing order=>" },
    { "stray-content","stray-content","per local ref, lines/symbols NOT in HEAD: <ref ok= v= base= stray=>; v=unknown = no merge base" },
    // abi (2026-11-17, lane abiarch-retire-register). The old line described a different verb ("added/removed/changed signatures"
    // between two refs): --abi compares struct LAYOUTS, per local branch, against HEAD. This one reads the root every answer
    // carries, shortened from abicheck.h writeAbiCheck's full legend; the rows read present-only below (the abi block).
    { "abi",          "abi",          "cross-branch ABI-break gate: each local branch's structs on paths it authored (its diff from its merge base with HEAD), laid out lexically, compared with HEAD's; a match is omitted; exit 2 on a drift. head_ref= HEAD's branch, refs= branches read, candidates= structs HEAD declares and locates, compared= sites modelled on both sides, blobs= git blobs read; dropped= listed rows past the 12-per-ref cap; head_only= sites on paths only HEAD changed (out of scope); unmodelable= sites skipped: HEAD's copy has no model; unrelated= refs with no merge base, never compared, also in quiet=; broken_refs= refs with a drift; quiet= refs with no row (none differed or none compared); excluded_refs= refs with unlisted kinds only" },
    { "plan-lint",    "plan-lint",    "structural lint of a plan document: each finding names the section and the rule" },
    // ── reports ──
    { "hotspots",     "hotspots",     "change risk = churn x ccx over window=: <f p= churn= ccx= score= top= top_ccx= top_l=>; unranked_*= no churn/complexity" },
    { "clones",       "clones",       "similar normalized-token bodies: <group type=2|3 gid= tokens= n= similarity=> of <f n= p=>; dup_loc=/dup_pct=; a group can span LANGUAGES and prints none, read p=" },
    { "deps",         "deps",         "file-to-file include/import view, heaviest cone first: <f p= afferent= includes= instab= transitive=>, <health>, <godfiles>, <cycles>" },
    { "dead-code",    "dead-code",    "internal-linkage functions with no caller found in the index (not a confidence score): <d n= t= p= l=>; filter= path component" },
    { "lint",         "lint",         "AST-only checks, facts not gates: <rule name= count= shown_rows= rows_capped= count_capped=> of <f rule= p= in=>" },
    { "lintcatalog",  "lint-catalog", "the built-in lint rule registry: <rule name= sev= cat= lang= since=>" },
    { "external-surface", "external-surface", "names used but never defined in the index: <x n= lang= refs= calls=>" },
    { "owners",       "owners",       "recency-weighted author ownership (half-life 6mo): <f p= authors= bf= top= share=>; bf=1 = one person holds it" },
    { "cochange",     "cochange",     "files that change together in git: <pair a= b= together= deg= conf_ab= conf_ba= surprising=>, or for of= <f p= together= conf_rev=>" },
    // communities and community (2026-09-12, the fourth sweep): every attribute read below rides EVERY answer of its root
    // (verbs_report.h emitCommunitiesReport / emitCommunityDrill), so its reading lives in the purpose line, present exactly
    // when the root is: the zoom/tree precedent below. Checked against the emitters: bridges= on <communities> counts community
    // PAIRS joined by a cross-community call edge (its <bridge a= b=> rows), one-symbol communities included, so its reading says
    // community where modules= (2+ symbols only) says module (the sweep's design review); on <community> the PEER communities
    // of this one, which that line's partition= clause already counts as modules, singletons included;
    // isolated= counts symbols with neither an in- nor an out-edge, and isolateStats splits it in that precedence (a markdown
    // section, then a bodyless def, then a header file, else source); dir= is the most common member directory, and
    // communityPresentation takes a top-level file's own path as its directory; label= anchors on the member with the highest
    // fan-in, non-accessors first, and appends up to three known leading verbs of member names when any occur; partition= is
    // the community count (ids 0..partition-1, the range --community refuses outside), modules= nonIsolatedModuleCount.
    // The sweep's last pass read the rest of both roots: shown_bridges= is the <bridge> rows printed (min( pairs, 12 ), with
    // bridges_capped= marking a cut) on both; connected_singletons= counts one-symbol communities whose symbol still has an in-
    // or out-edge (isolateStats); symbols= is ing.symbols.size(). The <bridge> row attributes are present-only terms below.
    { "communities",  "communities",  "call-graph modules (Louvain): <community id= size= dir= label=> of <member t= n= p=>; drill= the verb taking a row's id=; shown_modules=/shown_bridges= <community>/<bridge> rows listed; bridges= community pairs joined by a call edge; isolated= symbols with no call edge: isolated_doc= doc sections, isolated_decl= other bodyless, isolated_header= other header defs, isolated_source= the rest; modules= modules of 2+ symbols; connected_singletons= 1-symbol modules with a call edge; symbols= indexed symbols" },
    { "community",    "community",    "ONE module id=: <member t= n= p=> ranked members, its <bridge> edges; size= the TRUE count; dir= its members' most common directory (a top-level file's own path); label= dir::name@file:line:byte of its top fan-in member (non-accessors first) [up to 3 top name verbs]; bridges= modules a call edge joins to it; partition= module count incl. singletons (ids 0..partition-1); modules= those of 2+ symbols; shown_bridges= <bridge> rows listed" },
    // zoom and tree (2026-09-12): symbols=/isolated=/top_modules=/shown_levels= and files= ride EVERY answer of their root and
    // were defined only by the full legend, so they read here beside the levels=/files_unlisted= this line already named.
    // That line moved the (U) --zoom probe's compact legend from 324 to 394 B.
    { "zoom",         "zoom",         "nested module hierarchy: <module level= id= size= dir= shown= capped=> of <member t= n= p=>; symbols= = isolated= + size= of all top_modules=" },
    { "tree",         "tree",         "each file with its top 3 symbols by rank, files by best symbol: <file p= symbols=> of <s t= n=>; of files= indexed, files_unlisted= have none" },
    { "seams",        "seams",        "cross-directory call edges NO test reaches: <seam from= to= untested= shown= capped=> of <edge caller= p= callee= cp=>" },
    { "doc-drift",    "doc-drift",    "markdown anchors that no longer hold: <doc p=> of <a k= l= c= why= ref= want= got= tgt=>; unchecked/dated rows disclose the rest" },
    { "flags",        "flags",        "BUILT but DARK: <gate name= kind=compile|cmake|env default= dark= regions=/loc=(#if only) reads= p= l=> with <read p= l=> sites" },
    { "skillscan",    "scan-skills",  "injection/exfiltration/path-traversal scan of skill files: files= findings= skipped= verdict=" },
    { "fieldaffinity","field-affinity","fields read together but declared far apart vs 64-byte lines: <s n= p=> structs, <pair a= b= fns= dist=>, <finding k= f= g=>" },
    { "readability",  "readability",  "Posnett/Hindle/Devanbu lens, largest Halstead volume first (a size proxy): <fn p= n= lines= toks= ops= vocab= vol= ent= posnett=>" },
    { "nonlocal_state","nonlocal-state","per function, the non-local MUTABLE state it reaches: <fn p= n= writes= reads=> over <cell n= p= dir= via=> rows" },
    { "ensemble",     "ensemble",     "four orthogonal evidence families joined, ranked by DISTINCT families fired (no composite score): <s p= n= fam= of= fired=>" },
    { "contextratio", "context-ratio","LOCAL-REASONING lens: the share of a unit's context outside its file: <s p= n= sites= ents_out= ent_ratio= read_ratio=>" },
    { "quality_panel","quality-panel","every quality family in ONE report, ranked by distinct families fired: <s p= n= fam= of= fired= join=>; bar_*= thresholds" },
    { "naming-calibration","naming-calibration","naming lint rules scored against this repo's OWN rename history (a noisy proxy): <r n= old= new= fired= proxy=>" },
    { "naming-consistency","naming-consistency","the corpus's case-convention vote per (language, kind): <g lang= kind= style= agree= total=>, <f p= n= propose=> outliers" },
    { "comment_coherence","comment-coherence","two comment/name content measures per documented function, most name-restating first: <fn p= n= c_coeff= cic=>" },
    { "doctor",       "doctor",       "setup health: <c n= ok=> checks; exit 1 when one fails" },
    { "layout",       "layout",       "struct field layout vs cache lines: offsets, padding, hot/cold split candidates" },
    // arch (2026-11-17, lane abiarch-retire-register): the root and the <v> row every answer with a violation carries, checked
    // against verbs_report.h runArchViews. new_violations= is retired; "a row without it is NEW" is its derivation. Elements are
    // named WITHOUT angle brackets in the abi and arch readings: a script that counts `<v ` or takes the first `<ref ` must not
    // count the legend (test/archmetricscheck.sh did, and read 5 violations for 4).
    { "arch",         "arch",         "layering rules fit: v from= fromLayer= to= toLayer=: a file-to-file include/import a rule denies, with each end's layer (fromLayer=path: a regex path-rule, toLayer= that rule); layers= rules= pathRules= declared; violations= the v rows; baselined= those the baseline sidecar accepts, baselined=1 on the row (under baseline-update: every hash it now holds); a row without it is NEW, exit 2 if any; rules match root-relative paths" },
    { "flip",         "flip",         "the blast radius of flipping one build gate: the regions and symbols it toggles" },
    { "landing-plan", "landing-plan", "stranded-work landing order across refs, fewest conflicts first" },
    { "pattern",      "pattern",      "structural pattern hits with their enclosing symbol" },
    { "cands",        "candidates",   "flat top-K export for an external reranker: <cand r= s= n= id= k= p= l=><sig>" },
};

// Comment openers that are explanatory prose — replaced under compact. Everything else is data and stays.
inline constexpr std::string_view kCompactProsePrefixes[] =
{
    "<!-- ripwire ",                   // every verb's own legend opener (`<!-- ripwire callers/callees: …`), incl. the
                                       // native compact legends of grep/slice (`<!-- ripwire slice ripwire.slice/v1: …`),
                                       // which this layer restates as its own compact legend; --for's is never routed
                                       // here (main.cpp)
    "<!-- root= ",                     // the shared root-relative-paths block (graphlegend.h)
    "<!-- graph_unindexed=",           // the #66 third-gauge clause where it rides as its OWN comment
                                       // (graphlegend.h graphUnindexedLegendComment — connect/lego/verify/
                                       // nonlocal-state): prose like every other legend sentence, and the
                                       // completeness table below carries its compact reading. Without this
                                       // row the full ~200 B sentence survived into the compact dialect on
                                       // --connect alone, one verb paying full price for a fact the table
                                       // states in a third of the bytes.

    "<!-- shallow=",                    // 0.6.6 shallow-history honesty: gitstamp.h kShallowLegendComment, the full clause
                                       // beside a history verb's shallow="1" root; the completeness table reads it back.
    "<!-- ruby_bases_unscoped=",       // #325: the same own-comment clause when only the Ruby gauge is on (graphUnindexedLegendComment)
    "<!-- notes_degraded=",             // L3 follow-up (CodeRabbit 4053600616): the map/--expand root's standalone
                                       // clause (serialize.h kNotesDegradedComment) — the graph_unindexed= precedent
                                       // exactly. Every OTHER emitter splices the same reading as plain text inside
                                       // its own "<!-- ripwire "-prefixed comment, already covered by that row above.
    "<!-- r:root=",                    // the map header's terse spelling of the same block
    "<!-- pr_iters=",                  // the PageRank convergence block on map-family roots
    "<!-- data_sections_cut=",         // the map scope's Section-cut clause (serialize.h kDataSectionsCutLegend); the
                                       // completeness table's data_sections_cut row restates it
    "<!-- inv: ",                      // D7: the map scope's inventory clause (mapinventory.h kMapInventoryLegend); the
                                       // completeness table's inv/entry/ls rows restate it
    "<!-- at= is the git commit",      // the churn/quality provenance block
    "<!-- in=DIR: ",                   // C1-b's scoped-block clause (serialize.h kRecentScopeLegendOpen/Close). Without
                                       // this row the ~640 B prose survived BESIDE the compact terms that restate it,
                                       // and was charged into est_tokens — the same defect the graph_unindexed= row
                                       // above was added for, on the newest conditional clause.
    "<!-- metrics: ",                  // --metrics' per-symbol attribute block
    "<!-- of= is the resolved SEED",   // --around's boundary block
    "<!-- anchoring: ",                // --pr-context=REF's merge-base block
    "<!-- routed: ",                   // the router note
    "<!-- doctor: ",                   // --doctor's legend
    "<!-- rank_by=",                   // --rank-by's k= semantics block
    "<!-- max_tokens=",                // --max-tokens' fit_bytes block
    "<!-- with-profile: ",             // --with-profile's heat_* block
    "<!-- lint findings_next=",        // --lint's present-only knob-honesty-068 clause (verbs_lint.h); the lint-keyed
                                       // findings_next completeness row restates it
    "<!-- lint nest_refused=",         // --lint's present-only #157 clause (verbs_lint.h); kCompactAttributeReadings'
                                       // lint-keyed nest_refused row restates it. NOT the bare "<!-- nest_refused=":
                                       // --skipped's own clause of that opener is kept in the default dialect.
    "<!-- slice-",                     // slice's seed/flow/since FULL-dialect tiers (slice-seed:/slice-flow:/slice-since:)
    "<!-- root rows: ",                // the multi-root roots table's reading (serialize.h kMultiRootTableLegend, the one
                                       // emitter of this opener); the completeness table's element-qualified label= row
                                       // restates it
    "<!-- multi-root workspace: ",     // the multi-root churn note
    "<!-- hdr:",                       // the map header's ignored_files definition
    "<!-- format=columnar: ",          // the columnar re-serialization block
    "<!-- a body's sibs=",             // --expand's sibs= block
    "<!-- extent_suspect=",            // the extent-honesty row reading (serialize.h kExtentSuspectRowLegend)
    "<!-- b truncated=",               // a cut --expand/pack-task body's reading (serialize.h kTruncatedBodyLegend)
    "<!-- b over_ceiling=",            // …and a past-the-budget one's (serialize.h kOverCeilingBodyLegend)
    "<!-- b win=",                     // …and a windowed --expand body's (serialize.h kWindowedBodyLegend; EXPAND-WINDOW)
    "<!-- via=\"name\"",               // FE-B: graphlegend.h's via="name" comments (viaNameLegendComment, kMapViaNameLegend); the
                                       // element-qualified via rows (<s>/<c>/<e>, the <via> column) and x= restate them
    "<!-- via=\"link\"",               // a markdown link edge (viaLinkLegendComment, kMapViaLinkLegend); the via=link rows restate it
    "<!-- anchor=\"missing\"",         // a link whose slug names no heading (anchorMissLegendComment, kMapAnchorMissLegend)
    "<!-- t=modscope=",                // LEGEND-PRESENT-ALL: the map's module-scope comment (serialize.h kModScopeMapLegend) rides a
                                       // corpus that HAS one; the compact reading (kCompactModScopeReading) restates it exactly
                                       // when a <file-scope> row is on this page
    "<!-- set=exact: complete=1 ",     // LEGEND-PRESENT-ALL: grep's set= comment (answergrade.h kGrepSetLegend); its per-value
                                       // grep rows restate the reading the page's set= needs
    "<!-- src_cut: ",                  // --pack-top-n's cut reading (serialize.h kPackSourceCutLegend); the two src rows below
    "<!-- shed=conf: ",                // #1101 review: a --max-tokens map's shed= comment (serialize.h kMapShedConfLegend); the
                                       // root-qualified shed row below restates it
};

// Comments that share a prose opener and must stay: --for's trailer (est_tokens=/dropped_positive=/weak= are
// spliced into it — estchargecheck A10) and slice-since's native compact block (slicediffcheck 18c pins its
// comparable=0 clause). --notes' counted header is prose (its row readings go) but its COUNTS are kept as data by
// compactKeptLedger (L1 fix round, rv-r1-L1 MED-2).
inline constexpr std::string_view kCompactDataPrefixes[] =
{
    "<!-- root= is the crawl root; p= below is RELATIVE to it",
    "<!-- slice-since ripwire.slice/v1:",
};

// A comment is stripped iff it opens like prose and is not one of the listed data comments.
inline bool isCompactProseComment( std::string_view comment ) noexcept
{
    for( std::string_view keep : kCompactDataPrefixes )
    {
        if( comment.starts_with( keep ) ) { return false; }
    }
    for( std::string_view p : kCompactProsePrefixes )
    {
        if( comment.starts_with( p ) ) { return true; }
    }
    return false;
}

// Where a term is read BESIDES the head: the map header. serialize.h buildStats writes the map's gauges as unquoted
// `name=N` fields of one comment, `<!-- files=… -->`, which this layer keeps as DATA, while the `<!-- hdr:` clauses (and
// the always-on legend's hdr: half) that define those fields are prose and go.
enum class MapHeaderRead : std::uint8_t
{
    No,     // the head (and, with wholeDoc or onTag, the payload) only
    Also,   // the head OR the header: est_tokens= rides the header alone under order=stable, over_ceiling= under max-tokens
    Only,   // the header alone: extent_suspect_syms=, macro_blanked_files=, max_tokens=, external= are DIFFERENT quoted
            // attributes on other verbs (a hotspots row, the skipped root, the for root, a uses row)
};

// The completeness vocabulary: attribute → terse reading. Emitted present-only, in this order. The counts_floor
// reading carries floormarkcheck's BRIEF_ANCHOR verbatim ("is a FLOOR, never a total").
struct CompactCompletenessTerm
{
    std::string_view attr;
    std::string_view reading;
    bool             wholeDoc  = false;   // a ROW-level term (amb=, parse_degraded=, dangling=): read anywhere in the payload
    std::string_view onTag     = {};      // read ONLY on this element and never on the head: label= on the multi-root <root>
                                          // rows is not the label= --communities carries on its first child
    MapHeaderRead    mapHeader = MapHeaderRead::No;
    std::string_view valueItem = {};      // with onTag: read only where that attribute's quoted value LISTS this comma-separated
                                          // item: <cols fields=> naming tested carries the tested column, not every columnar answer
    std::string_view onKey     = {};      // read ONLY on an answer of this schema key (ripwire.<key>/v1): the same NAME on the same
                                          // element means different things on two verbs (<f files=> on context-ratio vs ensemble)
    std::string_view unlessTag  = {};     // with unlessAttr: NOT read on a payload where this element carries that attribute — the
    std::string_view unlessAttr = {};     // row a richer one replaces there (declined_calls= beside a <dc via=> row says "in no row").
                                          // unlessTag may name alternatives, `a|b`: the row steps aside where EITHER carries it;
                                          // unlessAttr may name one attribute per alternative, `x|y`, or one for all
};

// #60: the escaped spelling of the module-scope owner's name, as it reaches a rendered document, and the
// compact reading it pulls in. One constant each so the scan and the sentence cannot drift apart.
inline constexpr std::string_view kModScopeEscapedName = "&lt;file-scope&gt;";
inline constexpr std::string_view kCompactModScopeReading =
    "<file-scope> (t=modscope): a file's MODULE SCOPE — where a top-level call and an anonymous callback "
    "body's calls live; a CALLER, never a callee, with no body to expand";

inline constexpr CompactCompletenessTerm kCompactCompletenessTerms[] =
{
    { "counts_floor",      "counts_floor=1: every count is a FLOOR, never a total" },
    { "graph_ambiguous",   "graph_ambiguous=/graph_unresolved=: resolver gauge" },
    // Issue #66's third gauge, and it needs its OWN row rather than a widening of the one above: the pair is
    // unconditional on a graph-floored root while this one is OMITTED AT ZERO, so folding it into the gauge
    // sentence would define an attribute most documents do not carry. Present-only, like every term here —
    // which is also what kept it invisible: the compact dialect stripped the full clause and had nothing to
    // put back, on every verb, for the whole of v0.6.0.
    { "graph_unindexed",   "graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge" },
    // #325: absent at zero like graph_unindexed=, so it needs its own present-only row for the same reason.
    { "ruby_bases_unscoped", "ruby_bases_unscoped=N: N Ruby superclass refs with no directive at their class open; base matched by final name segment" },
    // THE COUNT QUALIFIERS the graph_unindexed row above did not bring along (2026-09-12). Each is absent at zero and
    // its full clause rides only a document that carries it (graphlegend.h declinedCallsLegend( bool ),
    // unprovenDefsLegend( bool ), the callees-only clause of callHierarchyLegendOpen( bool )), so the prose strip removed
    // a definition this table never put back: --callers/--callees/--impact, their columnar forms and the MCP impact
    // default all printed these numbers undefined. test/compactlegendcheck.sh (S) reads every conditional attribute the
    // graphlegend.h family emits from source and fails the next one that lands without a row here.
    // Written to the shortest honest form: every byte counts against the verb's pin, and the callees answer can carry the
    // first two at once.
    { "bodyless_defs",     "bodyless_defs=K: K of defs= have no body, so no callees to read" },
    // lane ix2-slice (src/callhierarchy.h closureBlocks): the callees form's closure blocks, present-only
    { "closures",          "closures=K: named functions written inside of='s body (closures_capped=1 more than the <in> blocks)" },
    { "count",             "in n= p= via=closure count=: one closure and its OWN callees (count= distinct; shown= capped=1 next= the cut); containment, in no count above", true, "in" },
    { "unproven_defs",     "unproven_defs=K: K same-named defs not tied to that file, in no count or row (bare name shows them)" },
    { "declined_calls",    "declined_calls=K: K call sites left unbound (no evidence chose one def), in no count or row", false, {}, MapHeaderRead::No, {}, {}, "dc|dcols", "via" },
    { "cross_kind",        "cross_kind=kind:N,...: the defs= definitions differ in kind; rows union all of them (narrow with file:name)" },
    // lane recall: absent at zero, callers and impact only (graphlegend.h kDeclinedIfaceLegend).
    { "declined_iface",    "declined_iface=K: K declined TS calls sharing a name with an interface/abstract signature, by name only (MAY go through it); not a subset of declined_calls=" },
    { "declined_literal_calls", "declined_literal_calls=K: K built-in member calls on JS/TS literals dropped (shares an in-repo name), in no row" },
    // BODILESS-SEED (contractseed.h, graphlegend.h kImplsLegend): present exactly when the selector names a bodiless contract method.
    { "impls",             "impls=K: the selector is an interface/abstract method with no body; its implementors' K same-named bodies (Go: by method names) join defs= as seeds; 0 = none in the tree, a zero beside it is none found" },
    // graph.h StdMemberGate: the callees answer's <stdm> line, absent when the definitions made no such call (graphlegend.h kStdMemberCallsLegend).
    // Keyed on n= (read on <stdm> only): the attribute the full clause opens with, which compactlegendcheck (S) reads.
    { "n",                 "stdm n= calls=: of declined_calls=, calls named like a standard-type member of their language (C++ container/string/optional/smart pointer, Rust collection/string/Option/Result; n=) on a receiver no rule tied to an in-tree class (Rust: one of an in-tree type no rule typed too: a generic bound, dyn or impl Trait, a type alias, a glob of a glob, a tuple-struct field, a non-plain pattern, behind Option / Result / Rc / Arc / RefCell / Cell / Mutex / RwLock); no edge or row (may be the std member)", false, "stdm" },
    // CALLEE-GAP (graph.h unresolvedCallsMadeBy, graphlegend.h kUnresolvedCallsLegend): the callees answer's <unres> line, present-only.
    { "n",                 "unres n= calls= more=: called names defined in-tree, yet no edge, row or dc (every def ruled out: other language, the qualifier, a local/indirect call); calls= sites, more= names not shown; not a reach claim", false, "unres" },
    // Reference-as-value round (graphlegend.h kValueRefs*Legend, src/valuerefs.h): every term absent at zero, present-only.
    // Each says what a value row does NOT mean in the same breath (checklist 3): matched by name, not a proven call.
    { "value_refs",        "value_refs=N: N vr rows, the function used as a VALUE (stored or passed), matched by name; not a proven call, in no count or reach" },
    { "total",             "vrs total=/shown=/capped=/next=: the value-reference window; capped=1 rows cut, next= pages every site", false, "vrs" },
    { "into",              "vr in_id= bind= into=: enclosing symbol, binding site file:line, where the value lands", false, "vr" },
    { "called_by",         "called_by=: functions that may call through that slot (a called parameter, tbl[k]() or tbl.k())", false, "vr" },
    { "to",                "vr to= def=: the function used as a value and its definition; sites=N binding sites one to=/through= pair joins", false, "vr" },
    { "through",           "through=: the written callee this function may call it through", false, "vr" },
    // IX-1 slot-type join (src/valuerefs.h slotJoinLegend): present-only; a struct-field slot and the calls through that field.
    { "called_at",         "vr called_at= via=slot|slot-name: called_by='s calls through that struct field, file:line in the same order; slot = same declared struct type, slot-name = field name only (a type unknown); MAY call, not a proven call, in no count", false, "vr" },
    { "slot_name_also",    "slot_name_also=K: K name-only callers (vr) or functions (vs) hidden behind the same-type ones", true },
    { "cands",             "vr cands=K: the first called_by call's slot holds K distinct functions, this one among them (which runs is decided at run time)", false, "vr" },
    // HOP1 (src/backhops.h kImpactRingLegend): --impact's hedged slot ring, present-only
    { "reaches_hedged",    "reaches_hedged=N: N functions MAY reach of= through a hedged hop: one or two calls through a struct field or container (3 field calls within 16 callers), plus their proven callers past narrow hops; never in reaches= or any count" },
    // STRING-KEYED (src/backhops.h kNameKeyHopLegend): present-only, on the impact root when a counted function joined through a name-key hop (a d=1 hop has no row)
    { "reaches_hedged_via", "reaches_hedged_via=name-key: reaches_hedged= also counts functions that look a method up by a name built from a template (getattr(o, 'do_' + c), o['handle' + e]) that fits of=, or that post a message class whose handler name (the repo's __init_subclass__ rule) is of=; matched, never traced; hasattr and a store are no lookup; a hedge" },
    { "calls",             "ring d=1|2|3 total= shown= next=; rh called_by= called_at= via= calls=: called_by may call calls= through a field or container at called_at=; d=3 the third field hop; slot_fns=|cands=K the functions it may hold; via=queue d=1 a queue hand-off (a ring of only those is d=1); a hedge, in no count", false, "rh" },
    // STRING-KEYED (src/backhops.h kNameKeyHopLegend): present-only, read only on a <rh via="name-key"> row
    { "via",               "rh via=name-key cands=K: called_by looks calls= up the same way (or posts a message class it is the handler of); K the definitions it can name", true, "rh", MapHeaderRead::No, "name-key" },
    // hub-fold (src/backhops.h kImpactHubLegend): the folded ring member, its count and the page cut, present-only
    { "behind",            "hub n= via= d= behind= tested= sample= next=: a ring member with over 16 proven callers, folded: behind= of reaches_hedged= unlisted (tested= a test reaches, sample= first 3: tested, no proven caller, same dir, rank); next= lists them", false, "hub" },
    { "reaches_hedged_hubs", "reaches_hedged_hubs=K: K of them sit behind a hub" },
    { "ring_cut",          "ring_cut=N: the page limit cut N ring rows (hedged first); next= shows them" },
    { "called_more",       "called_more=N: N more callers past the first 8", false, "vr" },
    { "slot_calls",        "slot_calls=N: N calls in this body go through a struct field holding a function; in no count" },
    { "slot",              "vs l= through= slot=Type.field via= targets=K shown= next=: one such call and the functions stored in that field anywhere (t n= p=); slot = same declared type, slot-name = field name only; MAY be called, not a proven call", false, "vs" },
    { "to_value_refs",     "to_value_refs=N: to= is used as a value N times (matched by name); a run through such a slot is not a proven call and no hop here" },
    { "value-ref-excluded", "value-ref-excluded=N: internal functions kept off because a table, field or argument in another function or at file scope holds them (matched by name, not a proven call); a floor" },
    // The value walk's depth cut (ingest_valuerefs.h kVrMaxDepth, graphlegend.h kValueRefsDepthLegend): absent when none.
    { "value_refs_depth_capped", "value_refs_depth_capped=N: N files of this language family (every family on the dead-code list) nest past the value walk's 512-level cap; a value use below it is unseen, so value_refs= and every reading on it are floors" },
    { "value_refs_depth_at", "value_refs_depth_at=: the first such cut, file:line; read the code there" },
    { "role",              "u role=value: the function is used as a VALUE there (stored or passed), matched by name; not a proven call", false, "u", MapHeaderRead::No, "value" },
    // #220 part 1: the FILE graph's gauge (graphlegend.h importsUnresolvedAttrXml), absent at zero, on the --deps/--arch/
    // --impact roots and the MCP impact twin. What it means for the numbers is the reading BESIDE it, never this row:
    // graph_partial= on --deps/--arch (next row), counts_floor= on --impact (its own row above; importers= only rises).
    { "imports_unresolved", "imports_unresolved=N: N TS/JS imports naming this tree (alias, workspace or imports entry; assets never) or C/C++ quote includes two include roots hold drew no edge" },
    // Its reading on --deps/--arch, the same sentence both full legends carry (graphlegend.h kGraphPartialAttrXml): not a
    // floor, because a missing edge can merge two cycles into one and moves a ratio either way.
    { "graph_partial",     "graph_partial=1: measured over resolved edges; unresolved imports could add, merge or remove cycles and change ratios" },
    { "no_file_edges",     "no_file_edges=LANGS: this build resolves almost none of these languages' imports to files (Go: only imports a go.mod in the tree places); counts over them (ca/ce and violations= of the arch verb) are floors over the resolved edges only, and a coupling number absent beside it is unknown, not zero" },
    { "unmeasured_files",  "unmeasured_files=N: files in the no_file_edges= languages; an edge to or from them is in a count only where this build resolved it" },
    { "masked_files",      "masked_files=N: no_file_edges= files, left out of dep_files=/ccd/nccd/shape and propagation_cost (an edgeless one would count as a cone of one; one with an edge has only a floor)", true },
    // DEPS-SHAPE-HONEST / RUST-MOD-DECL (serialize.h packDeps): absent-at-zero counts on <health>, so they read here (arm (S))
    { "cyclic_files", "health cyclic_files=N: dep_files= files inside an include cycle (all cycles, not only the listed ones); absent at 0", true, "health", MapHeaderRead::No, {}, "deps" },
    { "containment_edges", "health containment_edges=N: Rust mod x; pairs whose only directive is the declaration, out of transitive=/cycles/ccd/shape, in Ca/Ce", true, "health", MapHeaderRead::No, {}, "deps" },
    // --cochange-groups root (verbs_report.h countAttrXmlOrEmpty): a countAttrXmlOrEmpty attribute takes its row here, test/compactlegendcheck.sh (S). onTag + onKey: only that root.
    { "unknown_pairs", "unknown_pairs=N: pairs left out of groups= because surprising= is unknown for them, not 0; drop the cochange-groups flag to list them", true, "cochange", MapHeaderRead::No, {}, "cochange" },
    // #220 part 2: the resolver's other two root gauges (graphlegend.h tsImportRootAttrXml), absent at zero, --deps/--arch;
    // tsconfig_unread= makes the root partial exactly as imports_unresolved= does (graph_partial= above is its reading).
    // #478 gap 3: <pruned_packages count=> (serialize.h buildPrunedPackagesBlock), a block rather than a root attribute, so the row is keyed
    // by its count= on that element only; the same sentence stands in the full legends (graphlegend.h kPrunedPackagesLegend).
    { "count",             "pruned_packages count=N: real packages (they hold an __init__.py) the crawl denylist removed by name; not indexed, so edges to and from them are missing; p path= names one, the skipped verb rows them as why=pruned-package, at most 500 (rows_capped=1 there marks a cut; count= stays exact)", true, "pruned_packages" },
    { "imports_dts",       "imports_dts=N: N TS/JS imports resolved only to a .d.ts declaration, not source" },
    { "tsconfig_unread",   "tsconfig_unread=N: N configs not read (not in the tree, unparseable, above the root) could declare aliases; edges may be missing" },
    // #60: <bodies bodyless=N> — requested symbols with no body BY CONSTRUCTION (a module-scope owner), so
    // capped= stays 0. Absent at zero, like every term here.
    // VERB-DEF-ROWS (lane v1-verbdef): element-scoped to <bodies>, the one element that carries this COUNT (serialize.h, packtask.h).
    // Read anywhere it fired on a <def bodyless="1"> row too — a 107 B reading of an attribute that answer does not carry — and
    // a C function's tied declaration row now carries bodyless="1" on every --callers/--uses/--impact answer.
    { "bodyless",          "bodyless=N of total=: requested symbols with NO body by construction (t=modscope), never in shown=, never raising capped=", true, "bodies" },
    // --uses=Owner.field's member form (fielduses.h appends kUsesFieldLegend to that answer alone). owner_candidates= is a
    // row attribute that exists only beside member=, so one head term defines the whole form.
    { "member",            "member=Owner.field: rows use that field; pinned=/amb_sites= rows with one owner/with owner_candidates=K; owners_of_name= fields so named" },
    // M21(b) / E1 (2026-09-12): the tests_to_run family's not-derivable disclosure, and the <g> group row it rides
    // once per group. Row-level (every dialect puts it on the row), present-only; the <g> reading is qualified
    // to that element so a document of single rows never pays for it, and a --flags document's own <g> never
    // triggers it (that element carries no run_unknown=).
    //
    // THE COMPACT TERM SAYS WHAT THE FULL CLAUSE SAYS (review of 6621370f). This row is the compact dialect's
    // ONLY reading of <g>, so a reader holding it and nothing else must be able to act on p=. It promised
    // "every path verbatim (&#44; a comma)" — an escape testmap.h no longer emits, because a path holding ','
    // is not grouped at all now — and it never carried the counts-FILES rule the full clause gained with it.
    // So on a comma-path corpus `--affected --legend=compact` told its reader to undo an entity that is not
    // there, and disagreed with the full legend about what a section's shown=/total= counts.
    // The two facts a <g> consumer cannot act without are now stated here in the FULL CLAUSE'S OWN WORDS: a
    // path holding ',' is never grouped, so p= splits into exactly n=; and a shown=/total= over these rows
    // counts test FILES. The compact dialect re-spells rather than quotes — that is what makes it compact, and
    // kRunHintLegendClause is 350+ B against this table's per-verb charge — so the two cannot be ONE constant.
    // test/compactlegendcheck.sh (R) pins them against each other instead: it reads the required phrases OUT
    // OF kRunHintLegendClause and fails the next release where either wording drops one or promises &#44;
    // again. Cost of saying it: the term goes 99 -> 194 B, charged ONLY on a document that carries a <g> row —
    // measured on a six-runner-less-test fixture, `--affected --legend=compact` 501 -> 596 B, and no pinned
    // legend on this tree or on any gate fixture moves at all, because every harness here has a runner.
    { "run_unknown",       "run_unknown=1: no runner derivable (a guess would be worse)", true },
    { "run_unknown",       "<g n= p=a,b,c>: n runner-less rows with equal attrs as ONE row, paths verbatim; a path holding ',' is never grouped, so p= splits into exactly n=; shown=/total= over these rows counts test FILES", true, "g" },
    // affected-group-unjam (2026-11-17): the tests_to_run <g> row that carries a RUNNER (testmap.h groupRunHead). Present-only
    // and qualified to <g>, like the run_unknown reading above it: a document of single rows never pays, and --flags' own <g>
    // carries no run_each=. This row is the compact dialect's ONLY reading of a run_each group — the run_unknown <g> row above
    // is not charged on a document whose groups all have runners — so it restates the two facts a consumer cannot act
    // without (p= splits into exactly n= paths; counts are FILES) beside the one it adds: the command is the TEMPLATE with {p}
    // replaced by each path. Gate: test/affectedgroupcheck.sh arm 6 (defined where carried, absent where not).
    { "run_each",          "<g n= p=a,b,c run_each=>: n rows with equal attrs as ONE row; each path's command is run_each= with {p} replaced by that path; p= splits on ',' into exactly n= paths; shown=/total= count test FILES", true, "g" },
    // PATH-FOLD (2026-11-18, testmap.h foldPathsInto): a tests_to_run <g> row whose paths are said folded carries pf= in
    // place of p=. Present-only and qualified to <g>: a document that folds nothing never pays, and this row is the
    // compact dialect's ONLY reading of pf=, so it states the whole expansion rule a reader needs to get the n= paths.
    // Gate: test/affectedfoldcheck.sh arm (L) (defined where carried, absent where not) and arm (H) (the rule is bash's).
    { "pf",                "<g pf=>: p= folded; PRE{A,B}SUF = PREASUF,PREBSUF, braces nest (bash brace expansion): d/{a,s/{b,c}}.py = d/a.py,d/s/b.py,d/s/c.py; expand in order for exactly n= paths", true, "g" },
    { "hits_capped",       "hits_capped=1: hits= is a floor" },
    // --regex's long-line disclosure (search.h grepScanText / regexguard.h maxEngineSubjectBytes): the count rides every
    // regex answer, the bound only beside a nonzero count.
    { "regex_lines_skipped", "regex_lines_skipped=N: N lines too long for the regex engine, never matched" },
    // The degrade-disclosure lane's attributes (each set through a DISCLOSE( sink, why ) sink, present only on the degrade,
    // so a clean answer's legend is unchanged). Element-qualified where the name alone is generic.
    { "unread_files",      "unread_files=N: N indexed files unreadable when scanned (hits= is a floor)" },
    { "scan_degraded",     "scan_degraded=1: the scan stopped part-way (hits= is a floor)" },
    { "unreadable",        "unreadable=N: N same-name definitions unreadable when this ran, absent from defs=", false, "layout" },
    { "asserts_unreadable", "asserts_unreadable=N: N C-family files the static_assert scan could not read (asserts= is a floor)", false, "layout" },
    { "lines_skipped",     "lines_skipped=N: N sidecar lines unparsed, absent from notes=", false, "notes" },
    { "refused",           "refused=symlink: the sidecar is a symlink, refused unopened: no note was read", false, "notes" },
    { "baseline",          "baseline=symlink-refused: the sidecar is a symlink, refused unopened: every violation is new", false, "arch",
      MapHeaderRead::No, "symlink-refused" },
    // Lane metric-labels (verbs_report.h readArchUnqualified, arch.h archUnqualified): a rule-bound file whose imports this build
    // never read makes the rule UNKNOWN. Present-only, on the <arch> root; the reading also names the <rule> row it pulls in.
    { "unqualified",       "unqualified=N: files on a rule's FROM side whose imports were never read (no_file_edges= language or an unindexed code extension); rule text= unqualified= verdict=unknown: a rule they sit under, UNKNOWN, never PASS, whatever the exit code", false, "arch" },
    { "unqualified_floor", "unqualified_floor=1: unindexed-file rows were capped, so unqualified= is a floor", false, "arch" },
    { "regex_line_max",    "regex_line_max=: the longest line it could take" },
    { "regex_stack_bytes", "regex_stack_bytes=: the smaller stack every scan thread was held to" },
    // Both also ride the map header: est_tokens= alone there under order=stable (the root drops it), over_ceiling=1 there
    // under max-tokens. Same number, same reading, so one row reads both places.
    { "est_tokens",        "est_tokens=: price as emitted (an upper bound under compact)", false, {}, MapHeaderRead::Also },
    { "over_ceiling",      "over_ceiling=1: budget not met", false, {}, MapHeaderRead::Also },
    // M1 (terminality round A, 2026-09-05): the ranked head's own floor — how many rank>0 candidates the
    // ceiling ladder cut. It rides the root on --for and (since M1) on --pack-task/explore too, so the
    // compact dialect has to define it wherever it appears, or the default answer names a number with no
    // reading. Present-only, like every term here: absent means nothing was dropped.
    { "dropped_positive",  "dropped_positive=N: N ranked candidates cut by the ceiling" },
    // --handoff's withheld= (handoff.h: heuristic rows dropped to fit the budget). Key-qualified since the L1 fix round: the
    // default map's budget gate writes the SAME name on its withheld-map record (<r withheld="1"/>, main.cpp), where it
    // means the whole map was withheld — that record reads kCompactWithheldMapPurpose instead (rv-r1-L1 MED-3).
    { "withheld",          "withheld=: rows the budget cut", false, {}, MapHeaderRead::No, {}, "handoff" },
    { "at",                "at=: commit+dirty+shallow" },
    // --arch prints from=/to=/path=, never p=, so its root= takes the arch reading (the abi/arch block) and not this one.
    { "root",              "root=: p= relative to it", false, {}, MapHeaderRead::No, {}, {}, "arch", "layers" },
    // The multi-root roots table (serialize.h writeMultiRootTable): its `<!-- root rows:` clause is prose-stripped above
    // and nothing put the reading back. ELEMENT-qualified, because --communities carries a different label= on its rows.
    { "label",             "<root label= p=>: a workspace root; label= prefixes every p=/id=", true, "root" },
    // THE MAP FAMILY AND --impact (2026-09-12), the same defect a second time. prconverge.h's clause rides as the map's
    // `<!-- pr_iters=` comment and inside every other ranked verb's legend, prose either way, so pr_iters= reached every
    // compact PageRank root undefined (--impact is an (L) loop verb, which is why its reading is this short).
    // pr_converged="0" rides only a ranking that stopped at the iteration cap.
    { "pr_iters",          "pr_iters=N: PageRank iterations" },
    // The map scope's code-first pick (serialize.h codeFirstKeep): the Sections it swapped out. Present-only.
    { "data_sections_cut", "data_sections_cut=N: N data Sections (headings, data keys) swapped out of this top-K for lower-ranked code rows; next= pages them first" },
    // MAP-STEM (serialize.h addMapStemRows): the map scope's reserved stem-namesake row per shown file. Present-only.
    { "stem",              "s stem=1: the type the file is named for (2+ name words, all in the file name), added after its top-K rows (none dropped; in shown=)" },
    { "stem_cut",          "stem_cut=N: N stem=1 rows left out to fit max_tokens" },
    // D7 (mapinventory.h): the map scope's inventory tier, ELEMENT-qualified (p=/n=/f= mean other things on other rows).
    { "listed",            "<inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below", true, "inv" },
    { "n",                 "<entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read", true, "entry" },
    { "n",                 "<ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted", true, "ls" },
    { "entries_capped",    "inv entries_capped=1 entries_total=N entries_next=: N entries, the first 256 by path shown; entries_next= lists the rest (a superset)", true, "inv" },
    { "names_capped",      "inv names_capped=1 names_total=N names_next=: N unshown code files passed the 2000-name ceiling; later dirs n= only; names_next= lists them (a superset)", true, "inv" },
    { "dirs_capped",       "inv dirs_capped=1 dirs_total=N dirs_next=: N directories exist; the ls rows naming code files are kept and count-only rows cut to the 32 largest; no file leaves listed=/unlisted=; dirs_next= lists every indexed file (a superset)", true, "inv" },
    { "pr_converged",      "pr_converged=0: iteration cap hit before convergence" },
    // Form-conditional map roots whose clauses (kRankByDisclosure, kChurnRankLegend, --around's seed block) are prose.
    // window= and defs= are ELEMENT-qualified: --hotspots carries window= and --callers defs=, each meaning something else.
    { "rank_by",           "rank_by=: the ranker behind k=" },
    { "window",            "window=: the git span mined", true, "r" },
    // defs= names resolveFocus's pick (graph.h), and the body preference there holds only IN THE DECLARATION'S SCOPE: a pure
    // virtual beside another class's override keeps the focus. Unconditional, this reading described that answer wrongly
    // (test/decltodefcheck.sh E3g, which also holds the full --around and --connect readings to the same condition).
    { "defs",              "defs=N: of= names N defs; a STATED language fronts its own definitions, else most-specific kind leads (stated: its family next) with the repo majority breaking same-kind ties; code first, a C/C++ body in the same scope over its declaration", true, "r" },
    // reflang/reflang-origin are NOT defined here: the around first screen renders its verb-scoped dict (below,
    // at the layer= "around" rows), and legendcoveragecheck (A) probes THAT document — MEASURED, not assumed.
    // The map HEADER's absent-at-zero gauges: `<!-- files=` is kept as data while the `<!-- hdr:` clauses that define
    // these fields go (kDeclinedMapLegend, kIgnoredLegend, kExtentSuspectHdrLegend, kMacroBlankedHdrLegend, the absent-if-0
    // half of the always-on legend, kMaxTokensFitLegend). Header-ONLY: several are quoted attributes elsewhere.
    { "declined",          "declined=K: K calls left unbound (no evidence chose one def)", false, {}, MapHeaderRead::Only },
    { "external",          "external=K: K calls proven outside the tree, no edge", false, {}, MapHeaderRead::Only },
    { "locality_pinned",   "locality_pinned=K: K calls pinned by locality alone (a guess)", false, {}, MapHeaderRead::Only },
    { "extent_suspect_syms", "extent_suspect_syms=K: K defs failed containment, corpus-wide", false, {}, MapHeaderRead::Only },
    { "macro_blanked_files", "macro_blanked_files=K: K files indexed from a macro-blanked or Metal-masked re-parse", false, {}, MapHeaderRead::Only },
    // #157: the map header's own nest-refused gauge (kNestRefusedMapLegend, serialize.h) — same absent-at-zero,
    // header-only shape as its siblings just above.
    { "nest_refused",       "nest_refused=K: K indexed files a pre-parse nesting guard refused (json/yaml/markdown/kotlin)", false, {}, MapHeaderRead::Only },
    { "ignored_files",     "ignored_files=K: K files git's ignore rules dropped", false, {}, MapHeaderRead::Only },
    { "ignored_dirs",      "ignored_dirs=K: K subtrees git's ignore rules pruned, contents unknown", false, {}, MapHeaderRead::Only },
    { "max_tokens",        "max_tokens=/fit_bytes=: tokens asked/the byte cap applied", false, {}, MapHeaderRead::Only },
    { "est_measured",      "est_measured=0: est_tokens is the MODELLED estimate (a charge buffer failed), typically below the emitted size", false, {}, MapHeaderRead::Also },
    { "fit_unmeasured",    "fit_unmeasured=1: the fit probe could not measure the map; the cap is unverified", false, {}, MapHeaderRead::Only },
    // THE THIRD SWEEP (2026-09-12), the same defect on conditional fields the first two sweeps never produced. --zoom's
    { "shown_levels", "shown_levels=N: of levels= printed; levels_capped=1 deeper ones unprinted", true, "zoom", MapHeaderRead::No, {}, "zoom" },
    // <module children=> rides only a module AT the shown_levels= cut, and a map's <recent> file rows only a single-root
    // rank_by=churn-decay (kChurnDecayRankLegend's `recent:` clause). Both clauses are prose. Both rows are ELEMENT-qualified:
    // of= on the map root is --around's seed, and n= is a name on every <s> row.
    { "children",          "children=K: K child modules below the shown_levels= cut, unprinted", true, "module" },
    { "of",                "<recent n= of=>: the n= newest-touched of of= touched files; <rc age_d=> days since its last commit, w= decayed weight", true, "recent" },
    // merge_bombs_skipped= (2026-09-12): the cut the churn-decay miner makes, disclosed on the block it shapes (gitmine.h
    // kChurnMergeBombMaxFiles). Always on <recent>, "0" included, so the term rides every churn-decay map.
    { "merge_bombs_skipped", "merge_bombs_skipped=N: N commits touching more than 100 INDEXED files skipped, uncounted; a file only they touched is absent; the window's count, so the global block only", true, "recent" },
    // C1-b (2026-09-12): in=DIR — the scoped block (ELEMENT-qualified: scope= rides only a <recent>) and the map stub
    // (stubbed=/would_show= on <symbols> alone; the paging window clause above already reads shown=/capped=). Both
    // present-only. The stub carries NO total=: test/recentscopecheck.sh arm 5a2 fails if it ever does, so the earlier
    // spelling of this comment described behaviour the gate now forbids (#212's review, corrected here).
    { "scope",             "<recent scope=DIR>: a second block riding when the global one does, DIR's files only (p= root-relative); of= is its total; capped=/has_more=/next_offset=/offset=/limit= page it, next= is that page", true, "recent" },
    { "stubbed",           "<symbols stubbed=1 would_show=N next=>: the symbol map in= did not ask for was not rendered; N is that run's own shown= — definitions counted individually as shown= counts them, so its rows follow from rows+sum(overloads-1)=shown (not the header's symbols= corpus count); next= fetches it", true, "symbols" },
    // The map's ROW fields that are absent at their default, defined only inside the always-on `<!-- ripwire v1` legend (prose):
    // lpin= and overloads= on <s>, prov= on <c>. Row-level, because each has one meaning tool-wide and the map emitter is its one
    // XML writer. test/compactlegendcheck.sh (S) population 4 reads that legend's absence-marked row fields from source.
    { "lpin",              "lpin=K: K calls pinned by locality alone (a guess)", true },
    { "overloads",         "overloads=N: N same-name defs merged in this row; shown= counts each", true },
    { "prov",              "prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only", true },
    // #672: present-only, and only ever beside prov="split" (Graph::outConf)
    { "conf",              "conf=: beside prov=split, the resolver's mean confidence in that edge over its sites (tier x deboosts / arms; x= row: the lowest); compare splits, not a probability; none: listed by name, never weighted", true },
    // #1101 review (joyful): a split <c> row with no conf= must not leave the reader guessing. The conf= row above says so only
    // where some row prints conf=; this one reads a <c prov="split"> on a map where no <c> carries conf= and the root did not
    // shed it (a --max-tokens map's shed="conf" says why there instead).
    { "prov",              "prov=split without conf=: listed by name, never weighted", true, "c", MapHeaderRead::No, "split", {}, "c|r", "conf|shed" },
    // #1101 review: a --max-tokens map sheds conf= first (serialize.h mapShedsConf), and its root names what went
    { "shed",              "shed=conf: the split arms' confidence left off to fit max_tokens", false, "r", MapHeaderRead::No, {}, "map" },
    // THE FOURTH SWEEP (2026-09-12): attributes that ride their documents with no reading here, which the earlier sweeps stopped
    // on at the byte pins. Owner decision: per-verb pins that fit honest definitions (docs/METHODOLOGY.md §9). The unconditional
    // root vocabulary of --impact, --safe-delete, --communities and --community reads in those roots' purpose lines above, and
    // the row here is the PRESENT-ONLY half: shown_importers= is impactImportTier's listed <f> rows, ELEMENT-qualified (only
    // <impact> carries it) and absent from the columnar form, which names the omission in lens=. The sweep also defined the map
    // header's unresolved=, which sums graph.h's unresolvedOut: three sites raise it and none mints an edge (a name defined in
    // the tree whose every def was language-filtered, a shadowed, refused or renamed-unlisted ES import binding, a
    // function-pointer binding with no function target). It had a row of its own until the sweep's design review folded it
    // into the always-on header clause below (the `files` row): buildStats writes it into EVERY map header beside files=, so
    // one clause is present exactly when both fields are, and the header-ONLY read still keeps it off <trace unresolved=>,
    // which counts frames. compactlegendcheck (S) accepts an always-on header field spelled inside that clause.
    { "shown_importers",   "shown_importers=: <f> rows (limit= sizes them)", true, "impact" },
    // cut-fix E (2026-09-24): three cut disclosures that ride only a CUT answer, so each is present-only. importers_next= is
    // graph.h sizeImportTier's call for the whole tier; shown_bridges=/bridges= is --zoom's secondaryCutAttrs on <zoom>
    // (kZoomBridgeCap); shown_symbols= is --tree's on <tree> (kTreeSymbolsPerFile). Their *_capped= siblings read in the
    // shared sub-cap clause.
    { "importers_next",    "importers_next=: the call listing every importer", true, "impact" },
    // IMPACT-ROLLUP (graph.h importTierRollup): present-only, beside importers_capped=1
    { "importers_tests",   "importers_tests=/importers_dirs=: over EVERY importer of a cut tier: test/bench/fixture files / the 3 dirs (2 path segments) holding most, dir:count", true, "impact" },   // also defines importers_dirs=
    // IMPACT-TEST-TIER (graph.h radiusTiers): present-only, when the reach holds a test definition / ignore-tests dropped them
    { "radius_tests",      "radius_tests=: TEST definitions in the reach, listed but counted apart; radius_tested=/radius_untested= are production rows only", true, "impact" },
    { "radius_tests",      "radius_tests=: TEST definitions in impact_reaches=, counted apart; radius_tested=/radius_untested= are production rows only", true, "safe-delete" },
    { "tests_ignored",     "tests_ignored=1: ignore-tests dropped every test before the walk, so radius_tested=0 is not measured", true, "impact" },
    { "tests_ignored",     "tests_ignored=1: ignore-tests dropped every test before the walk, so radius_tested=0 is not measured", true, "safe-delete" },
    // TIER-FOLLOWUP (callhierarchy.h computeHopTestedPartition): present-only, when a row is a test definition
    { "hop_tests",         "hop_tests=: TEST definitions among the rows, listed but counted apart; hop_tested=/hop_untested= are production rows only", true, "callers" },
    { "hop_tests",         "hop_tests=: TEST definitions among the rows, listed but counted apart; hop_tested=/hop_untested= are production rows only", true, "callees" },
    // IMPACT-PATH (verbs_navigate.h emitImpactPathAnswer): present-only, on a path selector's answer
    { "unresolved_naming", "unresolved_naming=: files whose include/import target is a suffix of this path and resolved to no indexed file; each may import it, so importers= may be a floor", true, "impact" },
    { "selector",          "selector=file: of= names an indexed file, not a symbol; the answer is its importers only, no call reach (of=FILE:SYM for a symbol); file= is the file answered for", true, "impact" },
    { "matched",           "matched=suffix: of= is not a whole indexed path; file= is the one indexed file whose path ends with it", true, "impact" },
    // IMPACT-PATH (verbs_navigate.h impactPathOrRefuse): an ambiguous path suffix's refusal, beside near=
    { "matches",           "matches=N: N indexed files end with the path selector; near= is the first by path, one whole path answers", true, "impact" },
    // idea #6 (lane lean-trio): the reach set's per-file rollup element and the umbrella-header count, present-only
    { "importers_umbrella", "importers_umbrella=1: SYM's file is imported by half the files that import anything (and over 40); importers are a count, importers_next= lists them", true, "impact" },
    { "shown_files", "files files=/shown_files=: files the WHOLE reach set touches (rides beside a cut symbol window) / listed; rf syms= reached symbols there, d= fewest hops; files_capped=1 + files_next= when cut", true, "files", MapHeaderRead::No, {}, "impact" },
    // L7 type-use impact (typeuse.h): present only on a TYPE impact (of= a class/struct/named type/interface), whose rollup rides cut or not
    { "type_users",  "files type_users=N: symbols that NAME the type (a parser-read type position) seed the walk at d=1 beside its callers; rf d=0 = the file defining it; with no limit= every d=0 file and every d=1 file a type mention reaches is listed (up to 200)", true, "files", MapHeaderRead::No, {}, "impact" },
    { "type_defs",   "type_defs=K: K indexed type definitions share the spelled name, so a type row may depend on a namesake", true, "files", MapHeaderRead::No, {}, "impact" },
    { "type_capped", "type_capped=1: the type-mention walk stopped at its budget; type rows are a floor", true, "files", MapHeaderRead::No, {}, "impact" },
    { "via",         "rf via=type: every reached symbol in that file is reached only through a type mention (syms=0: the file names the type outside any indexed definition)", true, "rf", MapHeaderRead::No, "type" },
    { "by_type",     "rf by_type=K: K of its syms= are reached only through a type mention", true, "rf" },
    // A19 (lane s1-small; test/legendcoveragecheck.sh row impact-rollup-name-default): a multi-definition --impact rollup's
    // by-name hedge (serialize.h impactRollupHedgeXml) rode the default answer undefined; the full dialect's reading
    // (graphlegend.h, fix27) in the compact form, element-qualified so the <e>/<s>/<c> via=name rows cannot answer for it.
    { "via",         "rf via=name: of= has several definitions and every reached symbol there is reached by name alone (maybe a namesake's dependant)", true, "rf", MapHeaderRead::No, "name" },
    { "by_name",     "rf by_name=K: K of its syms= are reached by name alone", true, "rf" },
    { "shown_bridges",     "shown_bridges=/bridges=: <bridge> rows printed (the 12 heaviest) / all pairs", false, "zoom", MapHeaderRead::No, {}, "zoom" },
    { "shown_symbols",     "shown_symbols=: <s> rows printed", false, "tree", MapHeaderRead::No, {}, "tree" },
    // THE SWEEP'S LAST PASS (2026-09-12) listed every attribute the compact --impact, --safe-delete, --communities,
    // --community=ID and map-header documents emit and found these still without a reading. Each rides only SOME answers of
    // its root, so each is a present-only term rather than a purpose-line clause. Checked against the emitters:
    //   lazy= (serialize.h emitImportRowsXml) is graph.h scanImporterEdges' allLazy over that importer's edges into the def
    //     files; its full clause is graphlegend.h kImpactImportTierLegend. ELEMENT-qualified on <f>, the importer row.
    //   <bridge> (verbs_report.h): --communities prints a= b= (a (min,max) community pair), from_label=/to_label= (their
    //     communityPresentation labels) and edges=; --community prints to= to_label= edges=; --zoom prints a= b= edges= over
    //     top-module pairs. edges= sums the call edges crossing the pair in both directions on all three. Four terms, because
    //     the attribute SET differs by root and a reading must not name what its row does not carry.
    //   the map header (serialize.h buildStats): files= is ing.files.size(), symbols= ing.symbols.size(), edges= the CSR's
    //     outTargets (graph.h dedupes them per caller, so distinct caller-callee pairs), shown= the kept symbol count (a
    //     merged overload row counts each def, the map legend's own arithmetic), ambiguous= the sum of every symbol's ambOut,
    //     unresolved= (above), order= the stable / important-last / important-last(auto:fill) / important-first choice. Absent
    //     unless it applies: roots= (two or more workspace roots), changed= (--map-diff only, and there even at 0: main.cpp
    //     counts the INDEXED files git reports changed, and a tree git cannot read counts 0 and ranks uniform, as a clean tree
    //     does; the sweep's design review), skipped_oversize=,
    //     unindexed= (ext:count, at most kUnindexedHeaderExts entries) with unindexed_exts= once that list was cut,
    //     escaped_root=, precise= (edges a SCIP index pinned, prov value 1 only). serialize.h records that the FULL map
    //     legend cannot define unindexed=/escaped_root= (tokenbudgetcheck arm #3's seven bytes of floor headroom); a compact
    //     legend replaces more prose than it adds, which compactlegendcheck (U) asserts on every probe, so here they fit.
    //     Header-ONLY: files=, symbols=, edges=, shown= and order= are quoted attributes with other meanings on other roots.
    //   the columnar form (columnar.h kColumnarLegend): format="columnar" on the root, <paths> I=path, <cols n= fields=>.
    //     ELEMENT-qualified on <cols>: --from-trace's <trace format=> names a trace dialect. lens= names what one form of an
    //     answer withholds and another serves: the columnar --impact (shown_importers,importers_capped), --order=stable's
    //     <r> (k,est_tokens), the MCP for dialect (churn,amp,tested). Read on the head, with one meaning on all three.
    // IMPORT-ROW-SHORT (2026-11-18): an importer row no longer prints lazy="0", so what a row WITHOUT lazy= claims is read where
    // an <f p=> row is, and only there (an --impact answer with no importer row pays nothing; <f p=> on a map, a hotspots or a
    // deps answer is another element, hence the schema key). The lazy=1 row below then reads only the rows that carry it.
    { "p",                 "<f> with no lazy=: at least one of its edges into a def file is load-time", true, "f", MapHeaderRead::No, {}, "impact" },
    { "lazy",              "<f lazy=1>: every edge from that importer into a def file is deferred (in a function/block body, or an autoload), firing only if reached", true, "f" },
    { "a",                 "<bridge a= b=>: two module ids joined by call edges", true, "bridge" },
    { "from_label",        "from_label=/to_label=: the label= of a=/b=", true, "bridge" },
    { "to",                "<bridge to= to_label=>: a peer module's id and label=", true, "bridge" },
    { "edges",             "<bridge edges=>: call edges between the two, either direction", true, "bridge" },
    { "files",             "files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable)", false, {}, MapHeaderRead::Only },
    { "roots",             "roots=N: N workspace roots", false, {}, MapHeaderRead::Only },
    { "changed",           "changed=K: K indexed git-changed files seed the PageRank teleport (0: uniform, incl. no git)", false, {}, MapHeaderRead::Only },
    { "skipped_oversize",  "skipped_oversize=K: K files over a size ceiling, not indexed", false, {}, MapHeaderRead::Only },
    // #350 layer 3: the memory guard's stop (serialize.h buildMemoryStopAttr). Present only on a run the guard cut, so each
    // is a present-only header term; the readings avoid the flag's spelling because a legend is an XML comment.
    { "memory_stop",       "memory_stop=crawl|parse: the memory guard stopped that phase; files= and every count are floors of the tree", false, {}, MapHeaderRead::Only },
    { "memory_parsed",     "memory_parsed=K: the parse claimed the first K slots of its work order (uncached files, then cached, then grammarless, each largest first; path order when no grammar-bearing file needed a fresh parse, every one an ingest-cache hit); a slot may reuse cached facts or fail to read; later files carry no symbols", false, {}, MapHeaderRead::Only },
    { "memory_limit",      "memory_limit=NM: the guard's limit, spelled as the max-memory value that raises it", false, {}, MapHeaderRead::Only },
    { "memory_pressure",   "memory_pressure=1: OS memory pressure stopped it, not the limit", false, {}, MapHeaderRead::Only },
    { "memory_peak",       "memory_peak=NM: this run's memory peak went over the memory_limit= value between the guard's readings; the run finished and answered, the overshoot itself cut nothing (beside memory_stop= the map is still that stop's floor of the tree), and the limit is a rule of thumb against running out of memory", false, {}, MapHeaderRead::Only },
    { "unindexed",         "unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most)", false, {}, MapHeaderRead::Only },
    { "unindexed_exts",    "unindexed_exts=E: E such extensions in all, the list cut", false, {}, MapHeaderRead::Only },
    { "escaped_root",      "escaped_root=K: K files refused: a symlink led out of the root", false, {}, MapHeaderRead::Only },
    { "untracked_build",   "untracked_build=K: K untracked files left out of a build/ indexed because git tracks files in it", false, {}, MapHeaderRead::Only },
    { "precise",           "precise=K: K call edges a SCIP index pinned", false, {}, MapHeaderRead::Only },
    { "fields",            "format=columnar: parallel arrays, not row attributes: <paths> maps I=path, each <cols> array holds n= comma-separated values in one row order, fields= naming them (the path column indexes <paths>; &#44; is a comma)", true, "cols" },
    // THE TESTED COLUMN (2026-09-12, the follow-up to the <s tested=> row below). --callers/--callees/--impact --format=columnar
    // always pass the test-reach lens (verbs_navigate.h), so fields= names tested and columnar.h emitColumnarTestedColumn writes one
    // DENSE value per row: 1 where graph.h isTestedByReach holds, 0 on every other row, a test symbol's row included. A parallel
    // array cannot omit a false entry, so unlike the <s> attribute this prints 0, and an answer over a tree with no test carries a
    // column of zeros: the term reads the COLUMN (a <cols fields=> that lists tested), never a 1. compactlegendcheck (D34)/(D35).
    { "fields",            "<tested> column: 1 = a non-test row an indexed test transitively reaches over call edges; reached, not asserted; 0 = none found, or a test row", true, "cols", MapHeaderRead::No, "tested" },
    // Lane asserted-signal (columnar.h columnarAssertedPresent): present-only, the last column, 1 where isAssertedByReach holds
    { "fields",            "<asserted> column: 1 = a tested row an ASSERTING test reaches (an assertion call in its body or a test-scoped helper it calls; not counted for an anonymous test callback); 0 = none found, or not tested", true, "cols", MapHeaderRead::No, "asserted" },
    // TIER-FOLLOWUP (columnar.h ColumnarRowExtras::testRow): present-only, when a shown row is a test definition
    { "fields",            "<test> column: 1 = a test or fixture definition row, counted apart from production; 0 = a production row", true, "cols", MapHeaderRead::No, "test" },
    { "lens",              "lens=: attributes another form of this answer serves, withheld here" },
    // THE SWEEP'S DESIGN REVIEW (2026-09-12) checked every reading above against its emitter and found one row reading still
    // missing: tested="1" on <s>. --callers/--callees and --impact (verbs_navigate.h), the MCP impact twin (mcpverbs.h) and the
    // map's own rows (serialize.h, whose tested[] column computeQMetrics fills by the same predicate) print it where graph.h
    // isTestedByReach holds: an indexed test transitively reaches that row's symbol and the symbol is not itself a test. Never
    // a literal 0. ELEMENT-qualified on <s>: flipimpact.h's <h tested=> prints 0 as well as 1 and <exemplar tested=> is another
    // root's attribute; a <d> signature row's tested= is the next row's. No earlier sweep saw it because the gate fixture holds
    // no test (compactlegendcheck (D31) builds the smallest tree that prints one).
    { "tested",            "<s tested=1>: a non-test row an indexed test transitively reaches over call edges; reached, not asserted (absent otherwise, never 0)", true, "s" },
    // Lane asserted-signal (graph.h isAssertedByReach, via radiusTierRowAttrXml): only beside tested=1, on the --callers/--callees/
    // --impact rows. The scope is the test's: its own body or a test-scoped helper it calls (graph.h assertingTestSymbols). An
    // assertion call there does not prove it checks THIS row, and a miss is name-based, so the reading says both. test/assertedcheck.sh.
    { "asserted",          "<s asserted=1>: beside tested=1, an ASSERTING test reaches the row (an assertion call in its body or a test-scoped helper it calls; not counted for an anonymous test callback, whose calls belong to its file; not proof it checks this row); absent = none found, never none exists", true, "s" },
    // IMPACT-TEST-TIER: an impact row that is itself a test definition (radius_tests= counts them); never beside tested=1
    { "test",              "<s test=1>: a test or fixture definition (absent otherwise, never 0)", true, "s" },
    // FE-B (test/receiverevidencecheck.sh): via="name" on a call row — graphlegend.h kViaNameLegend is the full reading. ELEMENT-
    // and VALUE-qualified (<s>/<c>/<e> whose via= lists name), so impact's <f p=> importer rows (which carry no via= at all since IMPORT-ROW-SHORT) never pull it in; the
    // columnar form names it in fields= like the tested column.
    { "via",               "via=name: the target was matched by name alone (receiver unproven); every by-name candidate in reach is listed; NOT a claim the edge is false", true, "s", MapHeaderRead::No, "name" },
    { "via",               "via=impl: the receiver's interface/trait/abstract type has ONE implementor in the tree owning the target (an outside or macro-made one may exist)", true, "s", MapHeaderRead::No, "impl" },
    { "via",               "via=link: this edge is a markdown link, not a call", true, "s", MapHeaderRead::No, "link" },
    // BX1 FIX 2 (callhierarchy.h macroSeeThroughRows; graphlegend.h kViaMacroLegend): a see-through caller row. VALUE-prefix
    // qualified ("macro:" matches via="macro:NAME", quotedValueListsItem's trailing-colon rule).
    { "via",               "via=macro:NAME: calls of= only through the C function-like macro NAME (a t=macro row here; one macro hop); after the direct rows, in count=, with that macro row's of_def", true, "s", MapHeaderRead::No, "macro:" },
    // STRING-KEYED (src/pathgaps.h BridgeVia::NameKey): present-only, read only on a bridge <s via="name-key"> row
    { "via",               "s via=name-key cands=K: the previous row looks this row up by a name built from a template (getattr(o, 'do_' + c), o['handle' + e]) or posts a message class this row handles; K the definitions it can name; matched, never traced; a hedge", true, "s", MapHeaderRead::No, "name-key" },
    { "anchor",            "anchor=missing: the markdown link named a heading this file does not have, so the edge is the file", true, "s", MapHeaderRead::No, "missing" },
    { "via",               "<c via=\"name\">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false", true, "c", MapHeaderRead::No, "name" },
    { "via",               "<c via=\"impl\">: the receiver's interface/trait/abstract type has ONE implementor in the tree owning the callee (an outside or macro-made one may exist)", true, "c", MapHeaderRead::No, "impl" },
    { "via",               "<c via=\"link\">: that callee is a markdown link, not a call", true, "c", MapHeaderRead::No, "link" },
    { "anchor",            "<c anchor=missing>: that markdown link named a heading this file does not have, so the edge is the file", true, "c", MapHeaderRead::No, "missing" },
    // GV-PATH-BIND (src/forgraphverb.h kNarrowedVerbLegend), present-only: the callers selector the M1 rule narrowed
    { "narrowed",          "narrowed=: the spelling as typed fits several definitions (refused as written); the test/fixture-path and bodyless ones dropped, the ONE source definition left answers by its own spelling", false, "callers", MapHeaderRead::No, {}, "callers" },
    // CALLERS-TWO-COPY-BIND (src/forgraphverb.h kSourceCopyLegend), present-only: beside narrowed=, the copies the bind left out
    { "copy_p",            "copy_p=: beside narrowed=, the other definitions the spelling fits are COPIES (CI/tool dot dir, vendoring dir, demo/generated tier, or a generated/copied banner), so the one source definition answers; p:line each, not counted", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "copy_next",         "copy_next=: the callers call on the first copy_p= copy", false, "callers", MapHeaderRead::No, {}, "callers" },
    // S3 GRADE-REACH (answergrade.h gradeCallerSet; verbs_navigate.h chCallerSetGrade): the callers root's set=, present-only
    // LEGEND-PRESENT-ALL: one row per VALUE (valueItem), so a set="floor" page carries the floor reading alone and an exact page the
    // exact one; the full dialect (answergrade.h kCallersSetLegend) keeps both.
    { "hop_tested",        "hop_tested=/hop_untested=", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "set",               "set=exact: the whole caller set in the indexed tree (one definition, every site of the name proven; by-name, framework and outside calls unseen)", false, "callers", MapHeaderRead::No, "exact", "callers" },
    { "set",               "set=floor why=K:N unproven=: at least these, N sites of kind K unproven", false, "callers", MapHeaderRead::No, "floor", "callers" },
    // X2 3b NOTFOUND (src/forgraphverb.h kFileScopeVerbLegend), present-only: a --callers selector that named an indexed FILE
    { "file",              "file=: of= names an indexed FILE, not a symbol: the callers of its definitions another file calls (defs= groups; a same-file caller is a row too)", false, "callers", MapHeaderRead::No, {}, "callers" },
    // CALLSITE-AT (2026-10-09): a callers row's call sites (editcheck.h rowCallSites); keyed to the callers schema, so the
    // map's own <s> rows never read it. The columnar form names the same list as its sites_at column.
    { "sites_at",          "<s sites_at=>: its leaf-name calls not proven elsewhere, as [file:]line (p=: def line, default file); not proof each binds", true, "s", MapHeaderRead::No, {}, "callers" },
    { "sites_total",       "<s sites_total=N>: N sites, sites_at= lists the first 16; next= (the uses verb) lists all", true, "s", MapHeaderRead::No, {}, "callers" },
    // CALLER-RANGE (callerrange.h kCallerEndLegend): a callers row's last line, keyed to the callers schema (the map's <s> has none)
    { "e",                 "<s e=>: its last line, body-inclusive, so p= to e= is one ranged Read; absent=unknown, never 0", true, "s", MapHeaderRead::No, {}, "callers" },
    // STRING-IMPORT (fordottedstring.h): the --callers element keeps no comment in the compact layer, so each attribute it prints is defined
    // here, ELEMENT-qualified (<dotted_strings>/<ds>) and keyed to the callers schema; --for keeps the element's own comment.
    { "hedge",             "<dotted_strings hedge=>: the whole claim: a string in the source names a shown symbol; no edge, in no count or est_tokens; whether an import sink loads it is not traced", true, "dotted_strings", MapHeaderRead::No, {}, "callers" },
    { "sites",             "<dotted_strings sites=N rows=K>: N non-test string sites name a shown symbol, K printed (rows_capped=1 next= beyond)", true, "dotted_strings", MapHeaderRead::No, {}, "callers" },
    { "tests",             "<dotted_strings tests=N>: N more sites are in test paths, counted only", true, "dotted_strings", MapHeaderRead::No, {}, "callers" },
    { "unresolved",        "<dotted_strings unresolved=N>: N strings end in a shown name but resolve to no one definition", true, "dotted_strings", MapHeaderRead::No, {}, "callers" },
    { "external",          "<dotted_strings external=N>: N strings end in a shown name but name no in-tree module", true, "dotted_strings", MapHeaderRead::No, {}, "callers" },
    { "s",                 "<ds s=>: the dotted string as written in the source (tmpl= for a %-template)", true, "ds", MapHeaderRead::No, {}, "callers" },
    { "tmpl",              "<ds tmpl= cand= cands=N>: a %-template handed to a call whose tail name is an import sink's (the callee is not resolved); cand= modules sibling directories of shown files would fill it with, cands=N how many; which one loads is not known", true, "ds", MapHeaderRead::No, {}, "callers" },
    { "tn",                "<ds tn= tp=>: the definition the string names and where it is", true, "ds", MapHeaderRead::No, {}, "callers" },
    { "mod",               "<ds mod=>: the module file the string names, when it names a whole module and no definition", true, "ds", MapHeaderRead::No, {}, "callers" },
    { "p",                 "<ds p= l= in=>: the file, line and enclosing name where the string sits", true, "ds", MapHeaderRead::No, {}, "callers" },
    { "sink",              "<ds sink=>: the string is the argument of a call with that tail name (the callee is not resolved)", true, "ds", MapHeaderRead::No, {}, "callers" },
    { "loader",            "<ds loader= lp=>: a function in which the constant's name reaches the argument of a call whose tail name is an import sink's (the callee is not resolved) through its own assignments; names only, not a proof of the value", true, "ds", MapHeaderRead::No, {}, "callers" },
    { "loaders",           "<ds loaders=N>: N functions spell the constant that way; over 3 none is named (a generic word)", true, "ds", MapHeaderRead::No, {}, "callers" },
    { "loaders_floor",     "<ds loaders_floor=1>: a sink call in a file that can name the constant traced no names (too many assignments, or none), so loaders= may be short", true, "ds", MapHeaderRead::No, {}, "callers" },
    { "s",                 "<dotted_strings s= next=>: no row is printed: s= is the first string found in a test path (counted in tests=), next= a grep command for it", true, "dotted_strings", MapHeaderRead::No, {}, "callers" },
    { "fields",            "<sites_at> column: each row's leaf-name calls not proven elsewhere, as [file:]line (default: its path), space-separated; not proof each binds", true, "cols", MapHeaderRead::No, "sites_at", "callers" },
    { "fields",            "<sites_total> column: a row's uncut site count; its sites_at cell lists the first 16, the uses verb all", true, "cols", MapHeaderRead::No, "sites_total", "callers" },
    // FE-B: a map <c> row merging N byte-identical via=name rows (serialize.h writeMapCalleeRows) carries x=N
    { "x",                 "<c x=N>: N same-named via=name rows merged; callees=FILE:SYM lists all", true, "c" },
    { "via",               "<e via=name>: that edge matched by name alone (receiver unproven); NOT a claim the edge is false", true, "e", MapHeaderRead::No, "name" },
    { "via",               "<e via=link>: that edge is a markdown link, not a call", true, "e", MapHeaderRead::No, "link" },
    { "anchor",            "<e anchor=missing>: that markdown link named a heading this file does not have, so the edge is the file", true, "e", MapHeaderRead::No, "missing" },
    // attrib-multidef (defattrib.h; graphlegend.h kDefTableLegend): the definition table of a multi-group selector, its rows'
    // ties, the cut table's count, and the columnar split column. Present-only, element-scoped. A row's prov="split" (Q1) reads
    // through the shared prov= row above, which already fires on any prov= in the payload.
    // DEF-READING-TRIM (lane s1-small, test/verbdefrowscheck.sh (11)): 133 -> 111 B, same readings (V1 measured the legend at ~2x the rows).
    // LEGEND-PRESENT-ALL: bodyless=1 rides only a tied declaration row, so it reads on its own present-only row below.
    { "ix",                "<def ix= t= sc= p=>: defs= groups: definition, then tied declarations (same ix=)", true, "def" },
    { "bodyless",          "<def bodyless=1>: no body", true, "def" },
    { "defs_listed",       "defs_listed=N: above 16 groups, only the N this page's rows name are listed; K~n not enumerated: a bare ~n = also by name, a by-name-only row has no of_def" },
    { "of_def",            "of_def=K..: the def ix=K groups the row belongs to; K resolved edge, K~s edge labelled split, K~n by name alone, K~t into a primary template whose specialisation is listed; NOT a claim the edge is false", true, "s" },
    { "of_def",            "c of_def=K..: the def ix=K groups that caller belongs to (K~s split label, K~n by name, K~t primary template); NOT a claim the edge is false", true, "c" },
    { "of_def",            "rf of_def=K..: the def ix=K groups its file's reached symbols belong to, strongest tie per group", true, "rf" },
    // lane declined-sites (declinedsites.h): the <dc> rows, read exactly where one rides. The first row also reads
    // declined_calls=, whose plain row above steps aside there (its "in no count or row" is false beside a <dc> row).
    { "via",               "declined_calls=K: K call sites left unbound, in no count; <dc n= l=|in= p= cands=K via=declined>: one such call SITE "
                           "(callees: called name, line; callers: calling def, file:line); NOT an edge or a caller/callee claim; cands=K: "
                           "K in-tree defs it could have meant (K may be 1), the resolver proved none; not a claim this call reaches any of them",
                           true, "dc", MapHeaderRead::No, "declined" },
    { "gate",              "dc gate=: builtin or std, a name gate declined it; side, a Ruby call whose in-reach defs answer on the other side of self", true, "dc" },
    // lane L6 fix round 1 (N2): value-keyed, so the iface reading rides only with a gate="iface" row, never with builtin / std / side
    { "gate",              "dc gate=iface: the receiver's interface/trait/abstract type; cands=K its implementors' methods of the name (which one runs is unproven; "
                           "K is a floor in TS)", true, "dc", MapHeaderRead::No, "iface" },
    { "bound",             "dc bound=G: T: a generic receiver bounded by trait T; the candidates are T's implementors', never by name", true, "dc" },
    { "of_def",            "dc of_def=K: the def ix=K making the call; K~d: its candidates include group K, never a claim it calls K", true, "dc" },
    { "shown_dc",          "shown_dc=N: dc rows printed of declined_calls= (callers: file-first); dc_capped=1 the rest are cut; dc_next= lists every site" },
    // BAND DC (handoffwindow.h directRootAllNext): a windowing --callers / --impact root names the complete call; present-only
    { "all_next",          "all_next=: the ONE call listing every row of total= (same rows, columnar); next_offset= pages" },
    { "cand",              "dc cand=: the candidate defs as file:line (legend full only); cand_more= how many more", true, "dc" },
    // BAND DC (declinedsites.h declinedSitesColumnsXml): the columnar form carries the same sites as ONE <dcols> block, so the dc
    // rows above (element-scoped to <dc>) do not fire there and these read in their place: the block's reading on its via=, each
    // optional column on fields= naming it. The gate column has one row for every gate value (a column cannot be value-keyed).
    { "via",               "declined_calls=K: K call sites left unbound, in no count; <dcols n= via=declined fields=>: those call SITES as parallel "
                           "arrays, one row order (callees: name,line; callers: path,in,line the calling def, path an index into <paths>; empty cell: "
                           "no value); NOT an edge or a caller/callee claim; cands: K in-tree defs it could have meant (K may be 1), the resolver "
                           "proved none; not a claim this call reaches any of them", true, "dcols", MapHeaderRead::No, "declined" },
    { "fields",            "dcols gate: builtin or std, a name gate declined it; side, a Ruby call whose in-reach defs answer on the other side of self; "
                           "iface, the receiver's interface/trait/abstract type, cands its implementors' methods of the name (which one runs is unproven; "
                           "a floor in TS)", true, "dcols", MapHeaderRead::No, "gate" },
    { "fields",            "dcols bound: G: T, a generic receiver bounded by trait T; the candidates are T's implementors', never by name", true, "dcols", MapHeaderRead::No, "bound" },
    { "fields",            "dcols of_def: K the def ix=K making the call; K~d its candidates include group K, never a claim it calls K", true, "dcols", MapHeaderRead::No, "of_def" },
    { "fields",            "dcols cand: the candidate defs as file:line (legend full only); cand_more how many more", true, "dcols", MapHeaderRead::No, "cand" },
    { "fields",            "<of_def> column: each row's def ix=K groups (K~s split label, K~n by name, K~t primary template), space-separated", true, "cols", MapHeaderRead::No, "of_def" },
    { "fields",            "<split> column: 1 where the row's edge to of= carries the resolver's split label (may be another arm's)", true, "cols", MapHeaderRead::No, "split" },
    { "fields",            "<via> column: 1 = via=name, the row's edge matched by name alone (receiver unproven); 2 = via=link, a markdown link; 3 = via=macro:NAME, calls of= through a t=macro row; NOT a claim the edge is false", true, "cols", MapHeaderRead::No, "via" },
    // DEPTH-LABELLED --impact (0.6.5): graph.h transitiveCallersDepth's hop per row. The <s> row prints d= run-length
    // (graph.h depthRunAttrXml: the window's first row and each depth change), the columnar form a dense <depth> column, and
    // the root by_depth= (graphlegend.h byDepthAttrXml) partitions reaches= by depth; all three are absent at reaches="0".
    // onKey impact: the only answer that prints them (full clause: graphlegend.h kImpactDepthLegend).
    { "d",                 "<s d=N>: hops to of= (1 = direct caller), set where it changes", true, "s", MapHeaderRead::No, {}, "impact" },
    { "fields",            "<depth> column: hops to of= (1 = direct caller)", true, "cols", MapHeaderRead::No, "depth", "impact" },
    // L7 (CodeRabbit 4303967681): a type impact's columnar rows reached only through a type mention (graphlegend.h kImpactByTypeColumnarLegend)
    { "fields",            "<by_type> column: 1 = reached only through a type mention (at depth 1 it names of= in a type position, not a call)", true, "cols", MapHeaderRead::No, "by_type", "impact" },
    { "by_depth",          "by_depth=k:n: n of reaches= at depth k, shallowest rows first", false, {}, MapHeaderRead::No, {}, "impact" },
    { "sym",               rw::impactptr::kPointerRowReading, true, "t", MapHeaderRead::No, {}, "impact" },   // IMPACT-POINTER-TAIL
    { "rows_next",         rw::impactptr::kRowsNextReading, true, "impact", MapHeaderRead::No, {}, "impact" },   // ... and the root's call serving those rows
    // The same lens on the signature rows (2026-09-12, the follow-up): serialize.h's two <d> row writers print tested="1" from
    // computeQMetrics' tested[] column, which the same isTestedByReach fills, and never a literal 0. main.cpp computes that column
    // only under --metrics, --for or --exemplar, so the reading rides the answers that computed it (--pack-task --metrics; --for
    // keeps its native legend). ELEMENT-qualified on <d>, like the row above: flipimpact.h's <d sym=> and the dead-code <d n=>
    // rows carry no tested=. compactlegendcheck (D33)/(D35).
    { "tested",            "<d tested=1>: a non-test row an indexed test transitively reaches over call edges; reached, not asserted (absent otherwise, never 0)", true, "d" },
    // THE LENS FACTS ON <d> ROWS (2026-09-12, the lane's end). serialize.h sigRowHead writes r= on a lens row (rank > 0), cx=/ccx=
    // under facts.metrics and in= when a fan-in vector was supplied, and packSignatures' lens appends amp= (main.cpp computes it
    // under --metrics; printed above 0). --pack-task passes metrics and supplies its own fan-in, so every one of its <d> rows
    // carries the first four, and --from-trace's do too; their full legends define them in a "Row keys" clause, which is prose and
    // goes. amp= is graph.h's callerCount (direct callers, the in-edge CSR) plus the co-change degree of the symbol's file (the
    // other files sharing a commit with it in git's 18-month window; 0 without git). ELEMENT-qualified on <d>: the map's <s> rows
    // carry the same names under the metrics schema's purpose line, and <exemplar in= ccx=> is another root's. route= (serialize.h
    // ctxRootOpen) rides a bundle whose task was routed to a ranker: --pack-task always, MCP explore unless no_route; it is
    // ELEMENT-qualified on <ctx>. compactlegendcheck (D36)/(D37).
    { "r",                 "<d r=N>: rank N in this ranking, rows in r= order", true, "d" },
    { "ccx",               "<d cx= ccx=>: cyclomatic/cognitive complexity", true, "d" },
    { "in",                "<d in=N>: N callers in the index (absent: not measured)", true, "d" },
    { "amp",               "<d amp=N>: direct callers + files sharing a commit with its file (absent at 0)", true, "d" },
    { "route",             "route=: the ranker: name-exact(X) = the task names symbol X (anchors: its evidence), subtoken+body = conceptual BM25 (:broad = 1-2 plain words, plain rg may also win; :declined(...) = a name hit refused as a common name)", true, "ctx" },
    // row 6 (2026-09-12): the SHORT id on symbol rows. A map <s> row and a lens <d> row carry sc= (the enclosing
    // scope) instead of the path-repeating id=; the reading spells the composition once for every root that
    // prints the rows, since the shared purposes above only name the attribute.
    { "sc",                "sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it", true },
    { "parse_degraded",    "parse_degraded=1: ERROR nodes in that parse", true },
    { "tier_partial",      "tier_partial=1: tier elected under a partial classification" },
    { "dangling",          "dangling=1: matches nothing indexed", true },
    { "amb",               "amb=K: K calls split over several defs", true },
    // A6 (2026-09-06): --connect's join-quality label. connects= is a plain count the purpose line already
    // names; the LABEL is what needs a reading, because a reader who meets hub="1" with no floor beside it
    // cannot tell what it is a label FOR. ONE term, not two: hub_floor= is unconditional on that root, so it
    // always rides and can define hub="1" in the same clause — two terms did not fit the 400 B ceiling, and
    // the ceiling is the point of this dialect. The full legend carries the derivation.
    { "hub_floor",         "hub_floor=D: connects= >= D is hub=1, vacuous" },
    // --lego's contract caveat (serialize.h, on the <iface> row): the attribute pair rides only a NAMED interface whose
    // language's method contract is not read, and no purpose line names it. ELEMENT-qualified, not a head term: the head
    // span holds the full legend comment between <ctx> and its first child, and kLegoLegend spells caveat="…" in it, so
    // a head read fired on every --lego answer (compactlegendcheck (D7) caught it on --lego=Point).
    { "caveat",            "methods=0 caveat=not-extracted-for-lang: no <m> contract read for this language", true, "iface" },
    { "unread_elems",      "unread_elems=N: N embedded interfaces or type-set terms the <m> contract does not list", true, "iface" },
    // lane lego-unread-for-lang (serialize.h legoImplementorsUnreadAttr, on the <iface> row): the caveat above is about
    // the <m> ROWS; this one is about the COUNT. An honesty term rather than a per-verb reading, so it reads here beside
    // counts_floor= — implementors= is not short here, it was never measured, and a reader who has only "a zero is none
    // found" cannot tell those apart. ELEMENT-qualified for the same reason caveat= is: kLegoLegend spells the attribute
    // in the head span, so a head read would fire on every --lego answer.
    { "implementors_unread_for_lang", "implementors_unread_for_lang=LANG: no extends/implements edge is read for LANG at all, so implementors= is ABSENT — unread-for-lang is unknown, not zero (a count beside it is a floor over what did reach the graph)", true, "iface" },
    { "next",              "next=: the one pasteable follow-up", true },
    // L8 (train 29): a capped callers page's next= is the next page, and the uses verb rides beside it here (present-only)
    { "uses_next",         "uses_next=: the uses verb on this selector (the call sites), beside a capped callers page's next=", true },
    // C2 rider (train 31): likewise a capped callees page's next= is the next page, and expand rides beside it here (present-only)
    { "expand_next",       "expand_next=: expand on this selector (the body), beside a capped callees page's next=", true },
    { "scrubbed",          "scrubbed=1: this CDATA is not the bytes (]]> split or C0 replaced)", true },
    // lane/cutfix-bodies (2026-09-23): a body cut at the byte budget used to say so only INSIDE its CDATA; the cut is now
    // three attributes on the <b> (serialize.h kTruncatedBodyLegend is the full reading). ELEMENT-qualified: pr-context's
    // root truncated= and the doctor/naming-calibration truncated= rows below are other elements' attributes.
    // next= is NOT restated here: the generic next= term above rides every document that carries one (review N1).
    // CodeRabbit #1009 #3: a WINDOWED <b> carries truncated=1 too, but no lines=; its own win= reading (below) gives the cause, so this one
    // steps aside on a payload whose <b> carries win=. Only a one-definition --expand windows (main.cpp expandWindowApplies): that
    // payload holds one <b>, so no byte-cut body shares it.
    { "truncated",         "<b truncated=1 lines=lo-hi/T>: cut at the byte budget, or at cap_lines= when that is present; lines= shown of its T", true, "b",
      MapHeaderRead::No, {}, {}, "b", "win" },
    // review M1: a body whose FIRST line alone exceeds the budget is served whole, never as a fragment
    { "over_ceiling",      "<b over_ceiling=1>: its first line alone exceeds the budget, served whole", true, "b" },
    // CB1: the CAUSE of the cut, not its extent. Without this, truncated= alone would read as "cut at the byte
    // budget" on a row the LINE cap cut -- a registered reading made false by a new code path (non-negotiable 3).
    { "cap_lines",         "<b cap_lines=N truncated=1 lines=1-N/T>: cut at the N-line body cap, not at the byte budget; absent on a byte cut", true, "b" },
    // lane honesty-cuts-066: --pack-top-n's cut, the <b> rule on raw files (serialize.h kPackSourceCutLegend is the full reading)
    { "truncated",         "<src truncated=1 lines=1-K/T>: cut at a line end at the byte budget; K of its T lines", true, "src" },
    { "budget_bytes",      "<src_cut shown= total= capped=1 budget_bytes=>: files served of the top-N asked, the rest over the byte ceiling; unreadable=N not readable", true, "src_cut" },
    { "preview",           "preview=1: an UNWRITTEN payload; <overwrite l= end= bytes=> = the span an apply replaces, CDATA as on disk (shown=/capped=1/elided_lines= when cut)" },
    { "redacted",          "redacted=1: a credential shape rewritten to [REDACTED:kind]; the no-redact flag serves the bytes", true },
    // extent honesty (serialize.h kExtentSuspectRowLegend): a ROW-level term on the map, <d> and <b> rows alike.
    { "extent_suspect",    "extent_suspect=: span/scope/kind failed containment (name|head|scope|error)", true },
    // L1 (2026-09-19): two honesty attributes the compact dialect carried with NO reading, found when compact became the CLI
    // default and legendcoveragecheck's default-posture rows read every first screen in it (METHODOLOGY §9.4: a floor or a
    // cut is defined where it rides). locals_floor="1" rides a --metrics <s> row whose locals= count is a lower bound
    // (C/C++ only); pr-context's root truncated= names what its trim ladder dropped to fit budget_tokens=, and
    // budget-floor-exceeded means the smallest renderable document is still over it. ELEMENT-qualified, present-only.
    { "locals_floor",      "locals_floor=1: locals= is a floor", true, "s" },
    { "params_floor",      "params_floor=1: params= is a floor (65,535+ parameters)", true, "s" },   // CR #586: present only on a saturated count
    { "truncated",         "truncated=: what the trim ladder dropped to fit budget_tokens= (budget-floor-exceeded: still over)", false, "pr-context" },
    // train-7 fix round (CodeRabbit on #295): four present-only degrade disclosures whose full clauses ride only the
    // answer that carries them, so the compact strip must put a reading back. Head terms, except head_conflicts_ok=
    // (on each <arm>) and render_failed= (also on the <sigs>/<bodies> element it marks).
    { "disk_walk_failed",  "disk_walk_failed=1: the root could not be listed, so a missing-file row may name an unindexed file that exists" },
    { "refs_dropped",      "refs_dropped=K: K listed branches could not be read, in no count or row" },
    // CROSSREF-MAXREFS: the git sweeps' ref window (crossref kMaxRefs). Past 512 refs they read the newest and count the rest,
    // where they used to refuse; present only then, so a sweep under the window is byte-identical. Head terms like refs_dropped=.
    { "refs_omitted",      "refs_omitted=K: past the ref window (512 refs; whereis: 2097152 tree entries) the newest refs by committer date were read; K older local branches were not, in no count or row (a ref-name SUBSTR filter picks which; detail=1 reads all)" },
    { "labels_omitted",    "labels_omitted=K: K labelled refs past the sweep's 512-ref window, never scored" },
    { "head_conflicts_ok", "head_conflicts_ok=0: that arm's base or HEAD tree was unavailable, head_conflicts= unknown", true, "arm" },
    { "render_failed",     "render_failed=: sections whose render FAILED (empty, not budget-omitted)", true },
    // notes.h follow-up round (CodeRabbit 4053600616, declined at train-7, landed here): the ONE marker every
    // notes-surfacing emitter carries — the map, --expand, --for, pack-task, edit-check, handoff, lanes and the
    // MCP verbs. Head term like disk_walk_failed=/refs_dropped= above; --notes itself is unaffected (its own
    // lines_skipped=/refused= rows already have readings, further up this table).
    { "notes_degraded",    "notes_degraded=1: the .ripwire_notes sidecar had unreadable lines or was refused this run (the notes verb's own listing names which)" },
    // D7 (notestale.h): a surfaced note whose target changed since the commit it was written at. Present-only on the
    // <note> element (wholeDoc, onTag) — a note on an unchanged target keeps its bytes, and so does this legend.
    { "stale",             "<note stale=1 changed_since=SHA>: the note's target (symbol definition or file) changed since that commit; the note is still served, read the code before following it", true, "note" },
    { "changed_since",     "changed_since=SHA: the commit a stale note's target was compared against (its sha=)", true, "note" },
    // 0.6.6 shallow-history honesty (gitstamp.h shallowAttr): the root of owners / hotspots / cochange on a depth-limited
    // clone. A head term — --doctor's <c shallow=> row (onTag "c", further down) is the same fact on another element.
    { "shallow",           "shallow=1: a depth-limited clone; churn, bf=/share= and co-change count only the commits fetched (deepen or unshallow it)" },
    // --naming-consistency's absent-at-zero count (countAttrXmlOrEmpty, so (S) requires its row HERE): the JSX components
    // kept out of the vote (namingconsistency.h isJsxComponentName). Key-qualified: no other verb spells it.
    { "component_exempt", "component_exempt=N: PascalCase .tsx/.jsx functions (read as JSX components by extension alone), kept out of voting and flagging", false, "naming-consistency", MapHeaderRead::No, {}, "naming-consistency" },
    // grep's per-hit tail, spelled through countAttrXmlOrEmpty (verbs_grep.h grepRowTailAttrs). Arm (S) of test/compactlegendcheck.sh
    // reads every such name from SOURCE and demands a row in THIS table, so these two moved here from kCompactAttributeReadings
    // (moved, not copied: the joint reading space would print a name twice). Still <hit>-qualified and grep-only.
    { "line_bytes", "line_bytes=N: whole line N bytes; text is a cut prefix", true, "hit", MapHeaderRead::No, {}, "grep" },
    { "occ", "occ=N: the pattern occurs N times on this one line; a hit is a line, hits= counts lines; absent = once", true, "hit", MapHeaderRead::No, {}, "grep" },

};

// ── EVERY ATTRIBUTE THE DEFAULT EMITS, DEFINED (L1 fix round, rv-r1-L1 HIGH-1) ─────────────────────────────────────────
// A second table beside the completeness vocabulary above: the same row shape and the same present-only rule, but every
// row KEY-qualified (onKey) — the per-verb descriptive readings, where kCompactCompletenessTerms holds the tool-wide
// honesty terms. compactLegendText reads the vocabulary first, then these.
inline constexpr CompactCompletenessTerm kCompactAttributeReadings[] =
{
    // ── EVERY ATTRIBUTE THE DEFAULT EMITS, DEFINED (L1 fix round, rv-r1-L1 HIGH-1) ─────────────────────────────────────
    // L1 made this dialect the CLI default and seeded legendcoverage_default_baseline.txt with 269 first-screen attributes
    // it left undefined — ~25 of them cut/floor/cap terms (renames_window_truncated=, script_gates_unmodelled=, hcut=/rcut=,
    // more files=, unindexed_hits=, defs_per_name_cap= …), which a reader of the default answer then met with no reading.
    // Owner ruling: compact shortens the DICTIONARY, never a meaning. So every one reads here, present-only as ever, and
    // KEY-qualified (onKey): the same name on the same element means different things on two verbs. Each reading was
    // checked against its emitter (the per-verb comment names it) and against the full legend where it has one; the
    // default-posture floor is gone and test/legendcoveragecheck.sh fails on any undefined attribute a default row emits.
    // abi: src/abicheck.h writeAbiCheck / writeAbiRef / writeAbiStruct. 2026-11-17 (lane abiarch-retire-register): every row
    // below was undefined in the compact dialect (35 names, 43 element@attr pairs on the gate's fixture). Shortened from the
    // verb's own full legend. rows=/excluded= (root and ref), size_differs= and, beside at=, head= are RETIRED, and the
    // readings that replace them are here: the kind counts sum to the row total, size_delta=0 is what size_differs=0 said.
    { "tip", "ref name= tip= date=: a branch with rows, its tip commit and date; the window and kind counts are its own", true, "ref", MapHeaderRead::No, {}, "abi" },
    { "kind", "struct n= p= l= kind= head_size=: a struct, its file and line at HEAD, sizeof there. kind=drift: the byte contract differs (the kind that exits 2); unknown: the ref's copy could not be modelled, never read as same; absent: the ref does not define it at that path. drift= unknown= absent= count them on abi and ref; each row is on one kind count (absent at 0): their sum is every row, total= the listed ones", true, "struct", MapHeaderRead::No, {}, "abi" },
    { "ref_size", "ref_size= size_delta=: sizeof on the ref and its distance from head_size=, only where the ref's copy was sized; size_delta=0 is the same size, not the same layout", true, "struct", MapHeaderRead::No, {}, "abi" },
    { "a", "d n= a= b=: a differing field as type@offset at HEAD (a=) and on the ref (b=), or absent", true, "d", MapHeaderRead::No, {}, "abi" },
    { "k", "ref_caveat k= d=: why the ref's copy is unmodelled: kind, detail", true, "ref_caveat", MapHeaderRead::No, {}, "abi" },
    { "k", "head_caveat k= d=: a limit of HEAD's own model of the struct: kind, detail", true, "head_caveat", MapHeaderRead::No, {}, "abi" },
    { "structs", "more structs=N: N more listed structs on this ref (in dropped=); detail=1 lists all", true, "more", MapHeaderRead::No, {}, "abi" },
    { "rename", "rename=N: same slots and field types, other field names (or a same-type reorder): no byte moved; counted, listed under detail=1", true, {}, MapHeaderRead::No, {}, "abi" },
    { "spelling", "spelling=N: same bytes, other type names; counted, listed under detail=1", true, {}, MapHeaderRead::No, {}, "abi" },
    { "stub", "stub=N: one side is an empty placeholder aggregate; counted, listed under detail=1", true, {}, MapHeaderRead::No, {}, "abi" },
    { "head-moved", "head-moved=N: the ref's copy equals its merge base's, so HEAD changed; counted, listed under detail=1", true, {}, MapHeaderRead::No, {}, "abi" },
    { "head", "head=: HEAD's commit, printed only where at= could not be stamped", false, {}, MapHeaderRead::No, {}, "abi" },
    // arch: src/verbs_report.h runArchViews / emitArchMetrics (+ src/arch.h computeModuleMetrics). The <metrics> readings are the
    // definitions that rode every answer as its note= attribute, now paid once in the legend; propagation_cost= and
    // zone_unknown= ride only beside their attribute, as their note clauses did.
    { "root", "root=: from=/to=/path= relative to it", false, {}, MapHeaderRead::No, {}, "arch" },
    { "modules", "metrics: Martin metrics per directory, estimated from name-based deps; descriptive, never a gate. modules= the m rows, typed_modules= those with types>0; zone_pain= zone_useless= zone_ok= zone_na= partition modules=: the two main-sequence corners (a heuristic with no outcome-based validation: folklore, not proof), typed modules in neither, types=0 modules (no abstractness score)", true, "metrics", MapHeaderRead::No, {}, "arch" },
    { "zone_unknown", "zone_unknown=: modules holding a file in a no_file_edges= language: zone and coupling unknown, not zero; a fifth part of the partition", true, "metrics", MapHeaderRead::No, {}, "arch" },
    { "propagation_cost", "propagation_cost=: density of the file-dep transitive closure (MacCormack): the fraction of files reachable from an average file", true, "metrics", MapHeaderRead::No, {}, "arch" },
    { "path", "m path= ca= ce= types= abstract= I= A= D= zone= reachable=: a directory module: ca= modules depending on it, ce= modules it depends on, types= declared, abstract= abstract ones, I=ce/(ca+ce), A=abstract/types, D=|A+I-1| (distance from the main sequence), zone=pain|useless: D past 0.5 with A+I below|not below 1, else ok; n/a at types=0; reachable=0: no main and no module nothing depends on reaches it; isolated=1: ca=ce=0; leaf=1: ce=0 under ca>0", true, "m", MapHeaderRead::No, {}, "arch" },
    // affected: src/verbs_change.h runAffected (+ src/testmap.h resolveAffectedSeeds/affectedAnswer)
    { "seeds", "seeds=N: symbols the argument matched; only those outside test files seed the caller walk", false, "affected", MapHeaderRead::No, {}, "affected" },
    { "seed_test_files", "seed_test_files=N: matched files that are TESTS; listed to run (seed_kind=test), never walk seeds", false, "affected", MapHeaderRead::No, {}, "affected" },
    // E9 (testmap.h partitionAffectedSeedsByTestPath / kSeedTestHelpersLegend): present only when nonzero
    { "seed_test_helpers", "seed_test_helpers=N: of seed_test_files, test-tree helpers not tests by their language's name rule (Go non-_test.go); listed AND walk seeds", false, "affected", MapHeaderRead::No, {}, "affected" },
    { "tests", "tests=N: test files listed to run (the rows)", false, "affected", MapHeaderRead::No, {}, "affected" },
    { "reached", "reached=N: symbols the transitive caller walk reached from the seeds (seeds excluded)", false, "affected", MapHeaderRead::No, {}, "affected" },
    { "script_gates_unmodelled", "script_gates_unmodelled=N: test/*.sh runners; their subprocess reach is unmodelled, never in tests=/reached=", false, "affected", MapHeaderRead::No, {}, "affected" },
    { "run_first", "run_first=N: the first N test files have the most direct evidence (changed/partner/hops=1, else nearest hops=); not a skip list", false, "affected", MapHeaderRead::No, {}, "affected" },
    // AF5 (testmap.h affectedUnusedRowsXml / kAffectedUnusedLegend): present only when a list item could not be used
    { "unused", "unused=N: list items not used, an <unused item= reason=not_indexed|not_found near=> row each; counts answer for the rest", false, "affected", MapHeaderRead::No, {}, "affected" },
    // lane G6 (testmap.h nameBoundEntrySeeds / kNameBoundLegend): present only when a seed is a caller-less GPU entry point
    { "name_bound", "name_bound=K: K seeds are GPU entry points (CUDA __global__, Metal kernel/vertex/fragment) with no caller edge: bound by name (string, function pointer, macro launch), never walked, so tests= says nothing of them; name_bound_unread=1: K is a floor", false, "affected", MapHeaderRead::No, {}, "affected" },   // also defines name_bound_unread=
    // IX-5 (testmap.h classNewTestRows / kClassNewLegend): present only when the hedged group renders
    { "via", "<g via=class-new total= shown= capped= next=>: tests not listed above that construct a class owning a reached method (or the changed class); <new p= l= class=>: the test file, the construction line if exact, the class. The dispatch is not proven, so never in tests=/reached=; nearest class first; a floor (Go T{}, C++ T x;, Ruby T.new are not read)", true, "g", MapHeaderRead::No, "class-new", "affected" },
    // callees: src/callhierarchy.h computeHopTestedPartition, spliced in src/verbs_navigate.h
    { "hop_tested", "hop_tested=/hop_untested=: count= split by whether an indexed test reaches the row (in-process calls only)", false, "callees", MapHeaderRead::No, {}, "callees" },   // also defines hop_untested=
    // clones: src/verbs_report.h (the <clones> root emit)
    { "groups", "groups=/type3=: Type-2 and Type-3 group totals over all groups; total= is their sum", false, "clones", MapHeaderRead::No, {}, "clones" },   // also defines type3=
    { "exempt_groups", "exempt_groups=N: groups whose members all sit on fixture/shell-runner paths quality-delta duplication ignores", false, "clones", MapHeaderRead::No, {}, "clones" },
    { "idiom_groups", "idiom_groups=/demoted_groups=: groups of one recognized idiom / those quality-delta demotes to minor; floors", false, "clones", MapHeaderRead::No, {}, "clones" },   // also defines demoted_groups=
    { "clone_groups", "clone_groups=N: clusters after merging pairs (rows sharing gid=); a floor under type3_capped=1", false, "clones", MapHeaderRead::No, {}, "clones" },
    { "type3_capped", "type3_capped=1: the Type-3 pair cap fired; later pairs went uncompared, so clone_groups=/dup_loc=/dup_pct= are floors", false, "clones", MapHeaderRead::No, {}, "clones" },
    { "total_loc", "total_loc=N: lines of every function body the detector considered; dup_pct= is dup_loc= over it", false, "clones", MapHeaderRead::No, {}, "clones" },
    // CLONE-COCHANGE (src/clonecochange.h, spliced in verbs_report.h): present only in a git work tree
    { "cochange", "group cochange=C/T: of the cochange_window= commits, T edited a member, C two or more (copies edited in step); floors, never a gate", true, "group", MapHeaderRead::No, {}, "clones" },
    { "cochange_window", "cochange_window=N: first-parent commits cochange= was counted over", false, "clones", MapHeaderRead::No, {}, "clones" },
    { "cochange_unread", "cochange_unread=1: git did not answer, so no row carries cochange=", false, "clones", MapHeaderRead::No, {}, "clones" },
    // NEARCLONE-BLOCK: present only with a type=block row (verbs_report.h cloneBlockRootAttrs)
    { "block", "block=N: type=block rows, two bodies not alike as wholes sharing one contiguous 60+ token run; block_capped=1: the seed list was cut, a floor", false, "clones", MapHeaderRead::No, {}, "clones" },   // also defines block_capped=
    // connect: src/mcpverbs.h packConnect (radius from src/graph.h connectSubgraph, clamped 1..12)
    { "nodes", "nodes=N: symbols printed, terminals plus joins (a floor)", false, "connect", MapHeaderRead::No, {}, "connect" },
    { "radius", "radius=N: undirected hop bound searched (default 6, max 12); raise it with connect-radius=N", false, "connect", MapHeaderRead::No, {}, "connect" },
    { "sig", "s sig=: the join symbol's declaration signature; dropped first when a max_tokens ceiling trims", true, "s", MapHeaderRead::No, {}, "connect" },
    // HOP-CONTEXT-1 (src/hoprecord.h, THE hop record): the hop attributes on a --connect <e> row and a --path hop <s> row, and their
    // root disclosures; every one present-only (hopAttrsXml / hopRootAttrsXml print nothing they would not read)
    { "site", "e site=: a call of t= in f= (arity fit, then owner, first); by name, not proof", true, "e", MapHeaderRead::No, {}, "connect" },
    { "sites", "e sites=N: N such lines", true, "e", MapHeaderRead::No, {}, "connect" },
    { "site_by", "e site_by=: first = a namesake callee's lines tie with t='s, site= the first; nofit = no line's arg count fits t=", true, "e", MapHeaderRead::No, {}, "connect" },
    { "call", "e call=: its text, <=3 lines/120 B, U+2026=cut", true, "e", MapHeaderRead::No, {}, "connect" },
    { "sig", "e sig=: t='s signature, <=160 B, once per callee", true, "e", MapHeaderRead::No, {}, "connect" },
    { "fp", "e fp=: the from definition, when two rows of a group would read alike", true, "e", MapHeaderRead::No, {}, "connect" },
    { "tp", "e tp=: the to definition, when two rows of a group would read alike", true, "e", MapHeaderRead::No, {}, "connect" },
    { "site", "s site=: a call of this row's name in the row above (arity fit, then owner, first); by name, not proof", true, "s", MapHeaderRead::No, {}, "path" },
    { "sites", "s sites=N: N such lines", true, "s", MapHeaderRead::No, {}, "path" },
    { "site_by", "s site_by=: first = a namesake callee's lines tie with this row's, site= the first; nofit = no line's arg count fits this row", true, "s", MapHeaderRead::No, {}, "path" },
    { "call", "s call=: its text, <=3 lines/120 B, U+2026=cut; pair 1 only", true, "s", MapHeaderRead::No, {}, "path" },
    { "sig", "s sig=: this row's signature, <=160 B; pair 1 only", true, "s", MapHeaderRead::No, {}, "path" },
    { "hop_nosite", "hop_nosite=N: N hops whose caller has no call naming the callee (inherit/impl/link, alias, constructor): no site=", false, "path", MapHeaderRead::No, {}, "path" },
    { "hop_nosite", "hop_nosite=N: N hops whose caller has no call naming the callee (inherit/impl/link, alias, constructor): no site=", false, "connect", MapHeaderRead::No, {}, "connect" },
    { "hop_unread", "hop_unread=N: call=/sig= withheld on N hops: file unreadable or its length changed since indexing (then site= too)", false, "path", MapHeaderRead::No, {}, "path" },
    { "hop_unread", "hop_unread=N: call=/sig= withheld on N hops: file unreadable or its length changed since indexing (then site= too)", false, "connect", MapHeaderRead::No, {}, "connect" },
    { "hop_notext", "hop_notext=N: call= withheld on N hops whose site text does not spell the callee (macro-expanded/generated)", false, "path", MapHeaderRead::No, {}, "path" },
    { "hop_notext", "hop_notext=N: call= withheld on N hops whose site text does not spell the callee (macro-expanded/generated)", false, "connect", MapHeaderRead::No, {}, "connect" },
    { "hop_redacted", "hop_redacted=N: call= withheld on N hops whose callee name sits in or against a redacted credential", false, "path", MapHeaderRead::No, {}, "path" },
    { "hop_redacted", "hop_redacted=N: call= withheld on N hops whose callee name sits in or against a redacted credential", false, "connect", MapHeaderRead::No, {}, "connect" },
    { "hop_shed", "hop_shed=: hop attributes max_tokens shed first (sig, call, site)", false, "connect", MapHeaderRead::No, {}, "connect" },
    // dead-code: src/verbs_quality.h (the <dead-code> root emit)
    { "evidence", "evidence=: the rule every row met, internal linkage and no caller in the index; verify before deleting", false, "dead-code", MapHeaderRead::No, {}, "dead-code" },
    { "register-macro-excluded", "register-macro-excluded=N: symbols skipped as self-registering test/bench macros (TEST, BENCHMARK...) or Rust #[test]; a floor", false, "dead-code", MapHeaderRead::No, {}, "dead-code" },
    // 0.6.6 D4: present-only — absent at 0, so a tree with no Python runner root is byte-identical
    { "runner-root-excluded", "runner-root-excluded=N: Python defs skipped as pytest/unittest test-runner roots; a floor", true, "dead-code", MapHeaderRead::No, {}, "dead-code" },
    // 0.6.6 D4 review: counted apart — a decorator MAY register the def; a wrapper (@property, @lru_cache) registers nothing
    { "decorated-excluded", "decorated-excluded=N: decorated Python defs skipped (a decorator may register them; wrappers included); a floor", true, "dead-code", MapHeaderRead::No, {}, "dead-code" },
    // D1 TESTONLY-DEAD: present-only — absent at 0, so an answer with no test-only row is byte-identical
    { "test-only", "test-only=N: <to n= t= p= l=> library functions whose every indexed caller is a test; not dead, not in count=; a candidate, not proof: a use only in an unindexed file (an .inc table), a docs page or a name built at run time is invisible, so verify before deleting", true, "dead-code", MapHeaderRead::No, {}, "dead-code" },
    // DEAD-CODE-SCOPE: present-only — the exported group rides only a filtered answer whose files hold a public free function with
    // no non-test caller, so every other answer is byte-identical. One term per element; each reading defines its element's attributes.
    { "linkage", "exported linkage=exported evidence=no-non-test-caller: PUBLIC free functions of the filtered files with no non-test caller in the graph, <e> rows after d/to; not dead, not in count=, code outside the tree may call them (zero means none found here); total= found, shown= printed (capped=1 rows cut), files= read of files_total= filtered files holding a non-internal free function with no non-test caller (first by path; total=0 can follow), unseen=N a floor on text files unread, unseen_by= the cap or failure behind each, extra=skipped verdicts fixed by indexed files so unindexed ones unread (counts, at= are floors)", false, "exported", MapHeaderRead::No, {}, "dead-code" },
    { "v", "e n= t= p= l= v=unused no mention in any text file under the root outside its def (prose docs not read)|test-only only tests|file-only same-file words only|unknown why= names what may reach it: string (__all__, getattr, a registry key)|value|framework (decorator, hook)|import (re-export)|barrel|api|name|by-name|declined|built-name|dispatch|members|manifest|in-file|unimported|unseen; tests= text= str= imp= same= word counts, defs= overloads, at= sites to read", false, "e", MapHeaderRead::No, {}, "dead-code" },
    // edit-check: src/editcheck.h (the <edit-check> root emit)
    { "defs", "defs=N: overloads at this site (same file, scope, name) folded into one contract; params compared by MAX", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    // idea #11: present-only — rides only the verdict-only (unchanged, nothing flagged) answer, which prints no c rows
    { "rows_next", "rows_next=: the call listing the c rows", true, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    { "shown_unflagged", "shown_unflagged=N: unflagged callers on this page; flagged ones always print, total= counts unflagged only", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    // 2026-10-01: present-only — rides only a C/C++ definition whose declaration's defaults widened its accepted arity
    { "defaults_from", "defaults_from=decl: a C/C++ declaration of this definition (same types) has defaults; calls within them are never flagged", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    { "defaults_untied", "defaults_untied=N: N same-name C/C++ declarations with possible defaults could not be tied (not applied); a flag may be one", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    // EDIT-CHECK-ARITY (2026-11-27): present-only — an unread C/C++/Rust/Go parameter list, a C/C++ declaration left at the old list
    { "arity_unknown", "arity_unknown=N: N definitions whose parameter list could not be read; incompatible= says nothing of their callers (unknown, not compatible)", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    { "decl_pair", "decl_pair=FILE:LINE: a C/C++ declaration of SYM whose parameter list differs, merged into this contract (callers seeing only it compile against the old list)", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    { "decl_params", "decl_params=N: decl_pair='s parameter count", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    { "decl_pairs", "decl_pairs=N: N such declarations (decl_pair= names the first)", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    // CodeRabbit #856: present-only — calls the count would flag whose list could not be re-read (a macro or multi-value argument)
    { "calls_unread", "calls_unread=N: N call sites the count would flag but whose list could not be re-read: flag withheld, incompatible= a floor", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    // exemplar: src/verbs_for.h + src/exemplar.h selectExemplar/pickWinnerOfKind
    { "candidates", "candidates=N: instances of kind= under the ccx ceiling the pick was ranked from", false, "exemplar", MapHeaderRead::No, {}, "exemplar" },
    { "low_confidence", "low_confidence=1: weak task-to-kind match, fell back to fn unless off_task=1; pass a kind (fn|method|class...)", false, "exemplar", MapHeaderRead::No, {}, "exemplar" },
    { "off_task", "off_task=1: not a fallback; the task matched the corpus, but the role pick shares no word with it or the names it matched: a shape to copy, not the code the task is about", false, "exemplar", MapHeaderRead::No, {}, "exemplar" },
    // exercises: src/verbs_change.h runExercises + exercisesHarnessAttr
    { "seed_files", "seed_files=N: test files the pattern matched", false, "exercises", MapHeaderRead::No, {}, "exercises" },
    { "shown_seed_files", "shown_seed_files=N: of those, printed as t rows (at most 20)", false, "exercises", MapHeaderRead::No, {}, "exercises" },
    { "test_symbols", "test_symbols=N: symbols in those test files, the walk's seeds", false, "exercises", MapHeaderRead::No, {}, "exercises" },
    { "reaches", "reaches=N: non-test symbols the tests transitively call (the s rows' total)", false, "exercises", MapHeaderRead::No, {}, "exercises" },
    { "harness", "harness=script|mixed: seeds include shell gates, whose subprocess coverage is unseen; note= says so", false, "exercises", MapHeaderRead::No, {}, "exercises" },   // also defines note=
    // help-task: src/main.cpp runHelpTask
    { "intent", "choice intent= skill= reason=: the route matched, the skill owning it, the evidence in words", true, "choice", MapHeaderRead::No, {}, "help-task" },   // also defines skill= and reason=
    // lint: src/verbs_lint.h (the <lint> root emit)
    { "findings", "findings=N: findings over the printed rules; a floor when findings_capped=1", false, "lint", MapHeaderRead::No, {}, "lint" },
    // map-metrics: src/serialize.h (metrics <s> row, in >= 8)
    { "role", "role=hub: in= is 8 or more", true, "s", MapHeaderRead::No, {}, "metrics" },
    // mentions: src/verbs_navigate.h runMentions
    { "defs", "defs=N: definitions of= resolved to; rows union their doc mentions", false, "mentions", MapHeaderRead::No, {}, "mentions" },
    // naming-consistency: src/namingconsistency.h (the <naming-consistency> root emit)
    { "groups", "groups=N: (language, kind) groups with at least one styled name", false, "naming-consistency", MapHeaderRead::No, {}, "naming-consistency" },
    { "candidates", "candidates=N: multi-token styled names scanned", false, "naming-consistency", MapHeaderRead::No, {}, "naming-consistency" },
    { "decided", "decided=N: groups whose leading style cleared both the sample and agreement floors", false, "naming-consistency", MapHeaderRead::No, {}, "naming-consistency" },
    { "flagged", "flagged=N: off-convention names in decided groups (the f rows)", false, "naming-consistency", MapHeaderRead::No, {}, "naming-consistency" },
    // path: src/verbs_navigate.h (the <path> root emit)
    { "sel_proven", "d sel_proven=0: no spelling tried binds it alone; sel= names its file and owner and may bind more", true, "d", MapHeaderRead::No, {}, "defs" },
    { "decl_only", "d decl_only=1: no body: an interface or trait contract, or a declaration no listed definition ties to", true, "d", MapHeaderRead::No, {}, "defs" },
    { "data_defs", "name data_defs=K: data keys or doc headings of that name (JSON/YAML key, markdown heading), not code, not in defs=", true, "name", MapHeaderRead::No, {}, "defs" },
    { "unproven_defs", "name unproven_defs=K: same-named definitions a file:name spelling could not tie to that file; not in defs=", true, "name", MapHeaderRead::No, {}, "defs" },
    { "shown", "name shown=K offset=M: rows M..M+K of defs=; next= pages the rest", true, "name", MapHeaderRead::No, {}, "defs" },   // also defines offset=
    { "next", "name next=: the next page, or (defs=0) the single-name call whose refusal names near names", true, "name", MapHeaderRead::No, {}, "defs" },
    // A named location (owner 12-01, selective by measurement): the range every printed row carries and the whole other-file callers list.
    { "e", "d e=: last line", true, "d", MapHeaderRead::No, {}, "defs" },
    { "by", "d by=: its callers in other non-test files when 1-6, file:L name", true, "d", MapHeaderRead::No, {}, "defs" },
    // DEFS-DECL-TYPED (RIPWIRE_DEFS_DECL, src/defsdecl.h): the first row of a 1-2 definition answer, typed languages.
    { "decl", "d decl=: its declaration as written, one line", true, "d", MapHeaderRead::No, {}, "defs" },
    { "decl_cut", "d decl_cut=1: decl= cut at 120 bytes", true, "d", MapHeaderRead::No, {}, "defs" },
    { "type", "d type=Name@file:L-E: the first type decl= writes that one in-tree definition binds", true, "d", MapHeaderRead::No, {}, "defs" },
    { "type_defs", "d type_defs=N: that name binds N definitions; type= has no location", true, "d", MapHeaderRead::No, {}, "defs" },
    // S3 GRADE-REACH (answergrade.h gradeDefsBlock) and S6 SIG-ON-DEFS (defslookup.h defSigLine): runDefs, present-only
    { "set", "name set=exact: every parsed definition the name binds is a row here", true, "name", MapHeaderRead::No, "exact", "defs" },   // one row per value
    { "set", "name set=floor why=: at least these, cut (a window of defs=), defs:K (K untied, unproven_defs=)", true, "name", MapHeaderRead::No, "floor", "defs" },
    // LEGEND-PRESENT-ALL: grep's set= reading (answergrade.h kGrepSetLegend, its own comment in the full dialect), one row per value
    { "set", "set=exact: complete=1 restated, every occurrence in the indexed tree is a row here", false, "grep", MapHeaderRead::No, "exact", "grep" },
    { "set", "set=floor why=: at least these; why= names what withheld complete=: regex (a regex scan), short (a file unread), cut (a window of the hits), tier:N (N comment or string hits held back, unproven=N)", false, "grep", MapHeaderRead::No, "floor", "grep" },
    { "sig", "d sig=: the signature up to the body, cut past 90 B with an ellipsis", true, "d", MapHeaderRead::No, {}, "defs" },
    // S4 STOP-PAGE (lookupstop.h applyStopPage): the stop page's root stop=, present-only, on each verb that serves one
    { "stop", rw::lookupstop::kStopReading, false, "defs", MapHeaderRead::No, {}, "defs" },
    { "stop", rw::lookupstop::kStopReading, false, "callers", MapHeaderRead::No, {}, "callers" },
    { "stop", rw::lookupstop::kStopReading, false, "grep", MapHeaderRead::No, {}, "grep" },
    // EXPLORATORY-STOP (lookupstop.h impactClause): the coverage page's root stop= and the rollup's covered_d=, present-only
    { "stop", rw::exploratorystop::kStopReading, false, "impact", MapHeaderRead::No, {}, "impact" },
    { "covered_d", rw::exploratorystop::kCoveredReading, true, "files", MapHeaderRead::No, {}, "impact" },
    // VALUE-REF-STOP (valuerefs.h valueRefCutBack / valueRefCutForward): present-only, the walk's cut at a function value
    { "cut_at_value_ref", rw::exploratorystop::kValueCutImpactReading, false, "impact", MapHeaderRead::No, {}, "impact" },
    { "cut_at_value_ref", rw::exploratorystop::kValueCutExercisesReading, false, "exercises", MapHeaderRead::No, {}, "exercises" },
    { "side", "alts side=from|to of=: further definitions that endpoint's name binds, not printed above (the pick is not provably unique): <d p= sel= class=>, sel= pastes as that endpoint", true, "alts", MapHeaderRead::No, {}, "path" },
    { "decl_only", "alts d decl_only=1: no body (a header declaration or interface contract), not a second definition", true, "d", MapHeaderRead::No, {}, "path" },
    { "sel_proven", "alts d sel_proven=0: no spelling tried binds it alone; its sel= names the file and owner and may bind more than that definition", true, "d", MapHeaderRead::No, {}, "path" },
    { "shown_alts", "alts shown_alts=K defs=N: K of the other rows shown; alts_capped=1 they are cut; next= pages the rest", true, "alts", MapHeaderRead::No, {}, "path" },   // also defines defs= there
    { "from_p", "from_p=/to_p=: the definitions from= and to= were bound to", false, "path", MapHeaderRead::No, {}, "path" },   // also defines to_p=
    { "from_defs", "from_defs=/to_defs=: definitions of each name, all searched; above 1, qualify file:name", false, "path", MapHeaderRead::No, {}, "path" },   // also defines to_defs=
    // TRACE-EP (src/pathpairs.h kPathPairsLegend), present only when several definition pairs reach: <pair> chains and <alt> rows
    { "pairs_reaching", "pairs_reaching=N: N from=/to= definition pairs reach (call chains, then a hedged bridge for each of the first 4 to= definitions no chain reaches); the root's from_p=/to_p=/hops= are the first pair's", false, "path", MapHeaderRead::No, {}, "path" },
    { "alt", "alt=N: N more reaching pairs, each an <alt> row; next= runs the first", false, "path", MapHeaderRead::No, {}, "path" },
    { "alt_capped", "alt_capped=1: only the first 12 alt rows print; qualify from= or to= as file:name to list the rest", false, "path", MapHeaderRead::No, {}, "path" },
    { "bridges_unsearched", "bridges_unsearched=K: K more to= definitions no chain reaches got no bridge search (only the first 4 are searched), so a hedged bridge to them may exist; qualify to= as file:name to search one", false, "path", MapHeaderRead::No, {}, "path" },
    { "pairs_unlisted", "pairs_unlisted=G: to= names G definition groups, more than the 16 walked, so only the one chain found prints and other reaching pairs are NOT listed; next= runs another to= definition", false, "path", MapHeaderRead::No, {}, "path" },
    { "nearest_of", "nearest_of=K: beside pairs_unlisted=, reachable=/hops=/from_p=/to_p= describe ONE of K from=/to= definition pairs, not a chosen one: the nearest a single search over all found, or the route a route_hedged= verdict prints in its place; whether the pair you mean reaches is NOT answered: qualify both ends as file:name", false, "path", MapHeaderRead::No, {}, "path" },
    { "hedged", "pair/alt from_p= to_p= hops= hedged=: one reaching pair, fewest hedged hops first (0 = all proven), then fewest hops; hedged=/hops= count the whole chain (a joins= tail too), its via=/prov=split/anchor=missing rows (a bridge: crossings plus via=name), above 0 NOT proven and to_p= a candidate, not a proven binding", true, {}, MapHeaderRead::No, {}, "path" },
    { "joins", "pair joins=J: from its last row the chain is pair J's, rows not repeated", true, "pair", MapHeaderRead::No, {}, "path" },
    { "bridge", "pair bridge=1: a hedged bridge, NOT a path", true, "pair", MapHeaderRead::No, {}, "path" },
    // P1 PATH-ORDER (src/pathpairs.h kPathPairQwordLegend / kPathTestTwinLegend), present only when they print
    { "qword", "pair/alt qword=WORD: its from= owner (else, when no pair has one, its to= owner) equals a word of the path argument (FROM,TO as typed) (by name, not resolved); printed first within its proof class", true, {}, MapHeaderRead::No, {}, "path" },
    { "from_test", "from_test=1: the bound from= definition is in a test or fixture path while one of that selector outside them exists; not re-picked; next= (only when one reaches the other end) runs the nearest, and alt=/pairs_unlisted= then continue as alt_next=/unlisted_next=", false, "path", MapHeaderRead::No, {}, "path" },   // to_test= is independent of from_test= (a to_test-only answer exists): its own row, not an "also defines"
    { "to_test", "to_test=1: the bound to= definition is in a test or fixture path while one of that selector outside them exists; not re-picked; next= (only when one reaches the other end) runs the nearest, and alt=/pairs_unlisted= then continue as alt_next=/unlisted_next=", false, "path", MapHeaderRead::No, {}, "path" },
    // PATH-GAP (src/pathgaps.h kPathGapsLegend), present only on a reachable=0 answer whose search met a gap. Each says what it does NOT
    // mean in the same breath (checklist 3): not proof of no path, a row is never a hop, and which calls are not counted.
    { "searched", "searched=N: reachable=0, but the search from from= (N symbols over resolved call edges) is INCOMPLETE: not proof of no path", false, "path", MapHeaderRead::No, {}, "path" },
    { "gaps", "gaps=kind:N,...: calls there with no edge (declined: nothing chose a candidate; unresolved), a function handed off as a value, a call through a slot, a via=name call whose name is also defined where it has no edge (name); ambiguous and undefined-name calls not counted", true, {}, MapHeaderRead::No, {}, "path" },
    { "gap_syms", "gap_syms=N: searched symbols carrying gaps; <gap t= n= p= gaps=> rows, nearest from= first, are where the search could not see, never a hop; gap_syms_capped=1 more than shown", false, "path", MapHeaderRead::No, {}, "path" },
    // HEDGED BRIDGE and GLOB ENDPOINT (src/pathgaps.h kPathBridgeLegend / kPathGlobLegend), present-only on a reachable=0 answer
    { "crossings", "bridge proven=0 crossings= hops=: a HEDGED chain, NOT a path; <s via=declined|value|closure|namesake|container|queue cands=K> the crossing into that row, the rest proven edges", true, "bridge", MapHeaderRead::No, {}, "path" },
    // HOP1 (src/backhops.h, kPathBridgeLegend): a slot crossing's row, present-only; up to 3 crossings when every one is a slot
    { "slot_callers", "s via=slot|slot-name slot_callers=N: the previous row calls through a struct field this row is stored in (slot-name: field name only); N calling functions that join names, at most 16 (a crossing wider is not made); a hedge", true, {}, MapHeaderRead::No, {}, "path" },
    { "slot_fns", "s slot_fns=K: K functions that struct field holds (the width the crossing picks from); NOT capped, a wide table is still crossed; a hedge", true, {}, MapHeaderRead::No, {}, "path" },
    { "to_glob", "to_glob=1: to='s * matched every function or method definition fitting it (to_defs= counts them)", false, "path", MapHeaderRead::No, {}, "path" },
    { "from_glob", "from_glob=1: from='s * matched every function or method definition fitting it (from_defs= counts them)", false, "path", MapHeaderRead::No, {}, "path" },
    { "to_impls", "to_impls=K: to= is an interface/abstract method with no body; its implementors' K same-named bodies (Go: by method names) join to_defs=; 0 = none in the tree", false, "path", MapHeaderRead::No, {}, "path" },
    { "from_impls", "from_impls=K: from= is an interface/abstract method with no body; its implementors' K same-named bodies (Go: by method names) join from_defs=; 0 = none in the tree", false, "path", MapHeaderRead::No, {}, "path" },
    // GV-PATH-BIND (src/forgraphverb.h kNarrowedVerbLegend), present-only: an endpoint / terminal / selector the M1 rule narrowed
    { "narrowed", "narrowed=: the spelling as typed fits several definitions (refused as written); the test/fixture-path and bodyless ones dropped, the ONE source definition left answers by its own spelling", false, "path", MapHeaderRead::No, {}, "path" },
    // PATH-ROUTE v2 (src/pathroute.h pathRouteLegend): present-only, on a single-chain reached answer of >= 2 by-name hops
    { "route_hedged", "route_hedged=name-stitched route_by_name=K route_cands=P: K hops of the shown chain are via=name (receiver unproven), D=1 more when the last row is via=declined, K+D>=2; P candidate chains (route_cands multiplies each by-name hop's in-repo same-named definitions and a declined last call's cands=; builtin and external receivers are not counted, so a low count is no proof; route_cands_capped=1: at least P): a hedge, the true route may be another; =unlikely K+D>=4: probably not the real route, read next=; =not-proven route_len=N: the shortest chain found (N hops, K by name, D its declined last call; K+D>=4 and P>=64) is NOT printed, reachable=0 here is a refusal, not none (never no route); next= from='s callees; =proven-preferred: the shortest chain (route_len=, route_by_name= by name) is not shown, a proven-only chain is", false, "path", MapHeaderRead::No, {}, "path" },   // also defines route_by_name= route_cands= route_cands_capped= route_len=
    // PATH-FEWEST-UNPROVEN (src/pathroute.h pathFewestLegend): present-only, on a single-chain reached answer whose chain replaced the plain
    // search's (route_tie=), ends on a declined call (route_declined=) or runs through test-path intermediates (route_tests=)
    { "route_tie", "route_tie=fewer-unproven|fewer-cands|source-first|owner-word route_tie_other=K: another chain of the same length (K unproven hops) was met first; this one has fewer unproven hops, else smaller route_cands, else fewer test-path intermediates, else more intermediates sharing a word with to='s owner name (by name, not proof); the other is not printed and is no more proven", false, "path", MapHeaderRead::No, {}, "path" },   // also defines route_tie_other=
    { "route_equal", "route_equal=N: at least N other chains of the same length are exactly as proven (same unproven hops, route_cands) and not printed; the shown one is a pick among equals", false, "path", MapHeaderRead::No, {}, "path" },
    { "route_declined", "route_declined=1: the last row (s via=declined cands=N) is a DECLINED call, no edge: N in-tree candidates, none chosen, its list holds to='s definition (by id, N<=3); a hedge, counted as unproven in route_hedged=", false, "path", MapHeaderRead::No, {}, "path" },
    { "route_tests", "route_tests=N: N intermediate rows are in test or fixture paths while neither endpoint is; test code is rarely the production route, the true route may be another; kept", false, "path", MapHeaderRead::No, {}, "path" },
    // SINK-SIDE FRONTIER (src/pathgaps.h kNearSinkLegend), present on a reachable=0 answer: the <near_sink> block and its <ns> rows.
    { "rows", "near_sink depth= callers= rows=: to='s proven callers up to depth= back; rows_capped=1 cut; next= the first row's callers", true, "near_sink", MapHeaderRead::No, {}, "path" },
    { "d", "ns d= t= n= p= callers= why=: hops back, symbol, its callers; why= un-edged ways in (declined|value|through|name|closure), external: none found; never a hop", true, "ns", MapHeaderRead::No, {}, "path" },
    { "site", "ns in= site= met=1: one such site; met=1 the forward search reached in=", true, "ns", MapHeaderRead::No, {}, "path" },
    // STRING-KEYED (src/pathgaps.h kNearSinkNameKeyLegend): present-only, read only on an ns row whose site is a name-key lookup
    { "via", "ns via=name-key cands=K: why=declined here is a template lookup by name (getattr(o, 'do_' + c), o['handle' + e]) or a posted message class this row handles in=, naming K definitions incl. this one; matched, never traced, the bridge crosses at most 16; a hedge", true, "ns", MapHeaderRead::No, "name-key", "path" },
    { "withheld", "ns withheld=name:N: N callers whose by-name calls fail a name rule; not counted as a way in, never external", true, "ns", MapHeaderRead::No, {}, "path" },
    // PATH-HOP-BODY (src/hopbody.h): present-only, read only on a reached path's <bodies of="hops"> (value-qualified)
    { "of", "bodies of=hops: the body of the middle hop (never an endpoint) of a shown chain of 2 hops; b t= l= p= n= as expand prints it, no callee rows, whole up to 4000 B", true, "bodies", MapHeaderRead::No, "hops", "path" },
    // BODY-ON-ROUTE (src/pathgaps.h pathRouteBodies): present-only, read only on a reachable=0 path's <bodies of="route">
    { "of", "bodies of=route proven=0: bodies of the route this answer names, never traced (bridge rows <=2 hops from from=, never to= nor the row calling through a slot into it; then hrd readers); <=4 (capped=1 next=), each whole to 4000 B; a hedge, never in reachable=/hops=; b t= l= p= n= as expand prints it", true, "bodies", MapHeaderRead::No, "route", "path" },
    // fix1 F1 + BODY-ON-ROUTE (src/hopbody.h chainHopHedge): present-only, on a path <b> whose hop is no proven call
    { "via", "b via= cands=: the hop into this body is no proven call (name: one of cands= same-named defs; a bridge crossing, slot_fns=K the functions that field holds; name-key: a handler_rule reader); a hedge, never the proven callee; a b with none is a proven call from the row above, inside a route that stays proven=0", true, "b", MapHeaderRead::No, {}, "path" },
    { "prov", "b prov=split: the hop into this body is one arm of an ambiguous pick; a hedge", true, "b", MapHeaderRead::No, {}, "path" },
    // ON-NAME-HANDLERS-V2 (src/pathgaps.h kHandlerRuleLegend): present-only, read only on the <handler_rule> block and its rows
    { "handlers", "handler_rule via=name-key base= attr= name= p= posts= classes= handlers= shown=: a posted message reaches a to= handler BY NAME: base's __init_subclass__ writes attr= (p=) as name= (snake = _ between lower and upper, then lower; Owner = enclosing class), read from this repo; posts= calls of from= constructing a subclass whose name fits to=, classes= those classes, handlers= the to= defs matched; next= lists one name's defs; matched, never traced; a hedge", true, "handler_rule", MapHeaderRead::No, {}, "path" },
    { "passes", "hrd n= p= passes=: a function reading attr= (not tests) and in passes= the method it hands the name to: a call on that line, or a later call passing the local it was read into", true, "hrd", MapHeaderRead::No, {}, "path" },
    { "h", "hm n= h= in= site= posts= cands=K: a posted class (widest first), its handler name, first post site, K defs of h=; <h n= p=> every handler def when handlers= <= 16", true, "hm", MapHeaderRead::No, {}, "path" },
    // quality-delta: src/verbs_quality.h (root emit) + src/quality.h identityDisclosure
    { "stale", "stale=N: ack ledger rows whose target no longer applies (sa rows); never gating", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    // idea #11 (lane lean-trio): present-only, on an answer whose stale sa rows were collapsed to counts (any r rows stay)
    { "stale_by_kind", "stale_by_kind=: stale= split by ack kind (kind:N,...); the sa rows are collapsed", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "stale_next", "stale_next=: the call printing the sa rows and the full header", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    // D4 (src/quality.h ratchetAttrsXml): present when the tangle ratchet read its reference point
    { "ratchet_ref", "ratchet_ref=TAG ratchet_judged=N: N tangle rows' functions compared with their best since TAG; ratchet_unread= / ratchet_cut=1: versions not measured", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    // CR712-SHSTATUS-DEPTH (src/verbs_quality.h QdRootFields::shellCut): present when not 0
    { "shell_cut", "shell_cut=N: shell files whose parse stopped at nesting depth 64; such a file's defect-shape scan is discarded whole", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    // CHECK-DEFAULTS (src/verbs_quality.h QdRootFields::unscannedLangs): present when a changed code file's language has no defect-shape scanner
    { "unscanned_langs", "unscanned_langs=: languages of changed code files defect-shape has no scanner for (it scans C, C++, Python, Bash, Markdown); unknown: git could not list them", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    // API-SURFACE-LANGS (src/verbs_quality.h QdRootFields::apiUnread): present when a changed definition is in such a language
    { "api-unread", "api-unread=: languages of definitions this change added or whose parameter count moved, whose public surface api-surface does not read (no row either way)", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "coupling_unread_for_lang", "coupling_unread_for_lang=: languages of non-test files whose imports are not read; no coupling row for them (unknown, not unchanged)", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "coupling_class_unread_for_lang", "coupling_class_unread_for_lang=: languages whose types have no method mapped to them; at=class is unknown there", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "coupling_class_unproven_edges", "coupling_class_unproven_edges=N: cross-type calls left out of at=class: the target was not proven (by name, split, inferred)", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "coupling_base", "coupling_base=unread: the baseline has no coupling record (a sidecar); no coupling row was judged", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "coupling_deferred_edges", "coupling_deferred_edges=N: cycle-closing imports set aside: Python under if TYPE_CHECKING: or in a function body, TypeScript import type, a .d.ts import", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "coupling_changes", "coupling_changes=N: units (class, file, dir) whose dependencies rose; a count, nothing to fix; the coupling kind alone lists them", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "coupling_cand", "coupling_cand=M: of coupling_changes=, the ones that moved by 3 or more", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "coupling_cycles_folded", "coupling_cycles_folded=K: import cycles made or grown that print no row (inside one area, or across areas already at the baseline); a count", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "preexisting-worse", "preexisting-worse=N: regressions on symbols that existed at baseline; they gate when major", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "new-symbol", "new-symbol=N: NEW code; new-symbol rows never gate, except a gating defect= shape, ceiling=, tangle", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "register-macro-excluded", "register-macro-excluded=N: symbols skipped: self-registering test/bench macros or Rust #[test]; a floor", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "declined-call-excluded", "declined-call-excluded=N: symbols kept out of dead-code only because a declined call may mean them; a floor", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "api-new-surface", "api-new-surface=N: new PUBLIC symbols; a count, never gates, not in regressions=", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "renames", "renames=/rename_window_commits=: git rename pairs read over that many commits, to re-file baseline and acks", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },   // also defines rename_window_commits=
    { "acked_by_rename", "acked_by_rename=/acked_by_content=: acked= suppressions matched via git renames / an equal body hash", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },   // also defines acked_by_content=
    { "renames_window_truncated", "renames_window_truncated=1: history is deeper than the rename window, older renames unread", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    // qd-memory-degrade: present-only on an answer that did not run every kind (verbs_quality.h kindsDisclosure)
    { "kinds_skipped", "kinds_skipped=: kinds NOT run, so none of their rows is here and every count covers the rest; a count only they feed is absent", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "skipped_why", "skipped_why=selector (the caller chose; stale acks judged for those kinds only) | memory (see ingest_scope=) | selector,memory (both)", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "memory_skipped", "memory_skipped=: beside skipped_why=selector,memory, the kinds memory skipped; kinds_next= runs exactly them", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "unread_history", "unread_history=churn-window|churn-tree|churn-blame|renames: git history a gating kind could not read (partial clone, failed blame, cut walk); rows may be missing, exit 6 if none gates", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "ingest_scope", "ingest_scope=changed-files: the full trees did not fit, so both commits' changed files answered the kinds they decide, rows as a full answer's; exit 2 if one gates, else 6", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "memory_need", "memory_need=NM: the full answer's projected need; unmeasured after a stop (memory_stop=)", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "also_skipped", "also_skipped=: whole-answer facts not computed (config-warnings, stale-acks, ack-healing: acks match by recorded key only)", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "kinds_next", "kinds_next=: the call running exactly the skipped kinds on the same commits (after a stop its max-memory is a guess)", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "memory_stop", "memory_stop=crawl|parse|hard: the guard's stop that sent it to the changed files; a soft stop does not show the need exceeds the limit", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "memory_limit", "memory_limit=NM: the guard's limit, spelled as the max-memory value that raises it", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "memory_pressure", "memory_pressure=1: OS memory pressure stopped it, not the limit", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "memory_peak", "memory_peak=NM: the peak went OVER the limit after the guard's last reading; the answer is complete, the exit code unchanged", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    // readability: src/readability.h (the <readability> root emit)
    { "functions", "functions=N: functions and methods measured (bodyless declarations are not)", false, "readability", MapHeaderRead::No, {}, "readability" },
    // scan-skills: src/skillscan.h printSkillScanArtifact
    { "files", "files=N: files scanned (unscannable ones are skipped=)", false, "skillscan", MapHeaderRead::No, {}, "scan-skills" },
    { "findings", "findings=N: pattern hits; rows print up to 200 (shown= capped=1 past that)", false, "skillscan", MapHeaderRead::No, {}, "scan-skills" },
    { "verdict", "verdict=clean|warn|critical: the worst finding's severity, the same as exit 0/1/2", false, "skillscan", MapHeaderRead::No, {}, "scan-skills" },
    { "why", "f why=no-cred-source: net-exfil hit, no credential-shaped source on the line (WARN); why=sensitive-read-upload: a sensitive file read feeds the upload (CRITICAL); why=local-dest: a credential var sent by bare curl over HTTP(S) only to a canonical loopback or private-LAN host, no redirect, no relay/proxy/curl-config/curl-shadowing signal in the file (WARN); why=config-assignment: a standalone key=value config assignment with a plain path value inside a config-language fence (ini/toml/yaml/yml/json/cfg/conf/properties) (WARN)", true, "f", MapHeaderRead::No, {}, "scan-skills" },
    { "dest", "f dest=: the hosts the line's curl URLs name, when all are proved (a literal URL on the curl line; a $VAR destination is never resolved); where the URLs point, not proof of the last hop; absent = unproved", true, "f", MapHeaderRead::No, {}, "scan-skills" },
    { "owner", "f owner=: the service (cloudflare, github, airtable) a credential var names and that owns every dest= host; triage only, the row stays CRITICAL", true, "f", MapHeaderRead::No, {}, "scan-skills" },
    { "rule", "f rule=: the finding's rule, CATEGORY:name (INJECTION, EXFILTRATE, SCOPE-CREEP, FRONTMATTER, SCAN-INCOMPLETE); p= is path:line", true, "f", MapHeaderRead::No, {}, "scan-skills" },
    { "sev", "f sev=critical|warn|info: that finding's severity (verdict= is the worst)", true, "f", MapHeaderRead::No, {}, "scan-skills" },
    { "capped", "capped=1: more rows than 200; the shown rows are the worst severity first (every CRITICAL, then WARN)", false, "skillscan", MapHeaderRead::No, {}, "scan-skills" },
    { "dirs", "dirs=: the directories a bare scan-skills run walked, ;-separated (cwd .agents/skills, the Claude and Codex skill homes); never the positional root", false, "skillscan", MapHeaderRead::No, {}, "scan-skills" },
    { "code_not_flow_scanned", "code_not_flow_scanned=N: scanned code files with no network-flow model (.py .js .mjs .cjs .jsx .ts .mts .cts .tsx .rb .pl .pm .lua .php .ps1 .psm1 .psd1 .bat .cmd, a non-shell #!); clean does not cover them", false, "skillscan", MapHeaderRead::No, {}, "scan-skills" },
    // seams: src/verbs_report.h runStructureText (the seams arm)
    { "modules", "modules=N: directories holding indexed symbols (a module = parent dir)", false, "seams", MapHeaderRead::No, {}, "seams" },
    { "bridges", "bridges=N: cross-directory call edges, tested or not; untested= is those no test reaches", false, "seams", MapHeaderRead::No, {}, "seams" },
    { "test_files", "test_files=N: test files whose calls seed the reach; 0 means every seam reads untested", false, "seams", MapHeaderRead::No, {}, "seams" },
    { "seam_pairs", "seam_pairs=N: directed dir pairs with an untested edge (the seam rows' total)", false, "seams", MapHeaderRead::No, {}, "seams" },
    { "doc_links", "doc_links=N: cross-directory links between two document sections, not in bridges= or untested= (no test exercises a document link); absent at 0", true, "seams", MapHeaderRead::No, {}, "seams" },
    // test-gate: src/situ.h writeTestGateReport + computeTestGateFor, src/testmap.h buildShellGateIndex
    { "impacted", "impacted=N: symbols that transitively call the change (changed symbols excluded)", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    { "shown_tests", "shown_tests=/shown_untested=: t rows and u rows printed, two independent counts", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },   // also defines shown_untested=
    { "script_gates_unmodelled", "script_gates_unmodelled=N: test/*.sh runners in the corpus, a path count; not call-graph modelled", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    { "run_first", "run_first=N: the first N t rows have the most direct evidence (changed/partner/hops=1, else nearest hops=); not a skip list", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    { "script_gates_registered", "script_gates_registered=N: shell gates test/regression.sh registers as suite members", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    // AF5 (situ.h kTestGateUnusedLegend): present only when a --test-gate=FILES item could not be used
    { "unused", "unused=N: list items not used, an <unused item= reason=not_indexed|not_found near=> row each; counts answer for the rest; exit never 0 (4 if gating, else 6)", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    // lane G6 (situ.h TestGateResult::nameBound): present only when a changed symbol is a caller-less GPU entry point
    { "name_bound", "name_bound=K: K changed symbols are GPU entry points (CUDA __global__, Metal kernel/vertex/fragment) with no caller edge: bound by name, never walked, so tests=/untested= say nothing of them; name_bound_unread=1: K is a floor", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },   // also defines name_bound_unread=
    { "script_gates_mapped", "script_gates_mapped=N: registered gates with exact dependency evidence (literal paths or RIPWIRE_TEST_DEPS)", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    { "script_gates_unresolved_dynamic", "script_gates_unresolved_dynamic=N: registered gates with no mappable deps; they may cover the change unlisted", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    { "evidence", "t evidence=script_literal|manifest_declared: why a shell gate joins tests=, its text names the changed path or its RIPWIRE_TEST_DEPS does", true, "t", MapHeaderRead::No, {}, "test-gate" },
    { "ccx_bar", "ccx_bar=N: the cognitive-complexity bar a u row's ccx= is read against", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    // the symbol-granular change set (situ.h computeSymbolChangeSet / testGateGranularityAttrXml) — CONDITIONAL:
    // the attributes ride only when git-hunk evidence shaped the change set (testGateHunkShaped), and the
    // present-only vocabulary emits these readings only when the payload carries them. diff_hunks* NOT hunks=:
    // naming-calibration's root already owns hunks= with a different unit (§P8's collision class — a new
    // attribute gets a new name rather than joining that table).
    { "change_granularity", "change_granularity=: how the change set seeded — symbol = only symbols a git hunk (diff -U0 vs HEAD) locates inside a function/method body; file = whole changed files (an unlocated hunk — module-level, deletion, rename — returns its file to file-granular); mixed = both", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    { "changed_symbols", "changed_symbols=/file_symbols=: the seeds the walk used vs all symbols of the changed files", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },   // also defines file_symbols=
    { "files_narrowed", "files_narrowed=/files_file_granular=: changed files under each treatment", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },   // also defines files_file_granular=
    { "diff_hunks", "diff_hunks=/diff_hunks_located=/diff_hunks_unlocated=: the hunk tally; an unlocated hunk is WHY a file went file-granular", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },   // also defines the two located/unlocated halves
    // rv-test-gate-tsjs F3: untested_modscope=N is ALWAYS present (like the terms above), so the COMPACT
    // (default) legend needs its own reading too — the full-legend clause (situ.h::kUntestedModscopeLegend)
    // is row-gated on N>0 and pays nothing on the compact default otherwise.
    { "untested_modscope", "untested_modscope=N: <file-scope> owners excluded from untested= (#324, uncallable); still in impacted=", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    // --flip's twin (CodeRabbit on #331), present-only there: a <file-scope> HOST no test reaches, counted rather than
    // silently left out of untested= (flipimpact.h computeRadius); the hosts row still lists it with tested="0".
    { "untested_modscope", "untested_modscope=N: untested hosts that are a <file-scope> owner (#324, uncallable), left out of untested=; still in hosts=", false, "flip", MapHeaderRead::No, {}, "flip" },
    // uses: src/verbs_navigate.h (the <uses> root emit)
    { "defs", "defs=N: definitions the selector matched; qualify file:name to narrow the call sites", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "external", "external=1: of= has no definition in the indexed tree under any spelling (stdlib/third-party)", false, "uses", MapHeaderRead::No, {}, "uses" },
    // METAL-NAMEBOUND (gpunamebound.h): a GPU entry point's answers on the three verbs that read it; present only there
    { "name_bound", "name_bound=1: a definition of this name is a GPU entry point (CUDA __global__, Metal kernel/vertex/fragment) a host can bind by a name string the call graph does not walk", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "role", "<u role=string>: a string literal that is exactly the name and a whole call argument, in a non-test C/C++/ObjC/Swift/Python/Rust file; in count=", true, "u", MapHeaderRead::No, "string", "uses" },
    { "name_bound", "name_bound=1: a definition of this name is a GPU entry point (CUDA __global__, Metal kernel/vertex/fragment) a host can bind by a name string the call graph does not walk", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "name_bound", "name_bound=1: a definition of this name is a GPU entry point (CUDA __global__, Metal kernel/vertex/fragment) a host can bind by a name string the call graph does not walk; uses= also counts string literals that are exactly the name and a whole call argument, in non-test C/C++/ObjC/Swift/Python/Rust files", false, "safe-delete", MapHeaderRead::No, {}, "safe-delete" },
    { "name_bound_unread", "name_bound_unread=1: a file the GPU entry-point check needed was unreadable, or its string scan stopped short: name_bound= may be missing, string uses are a floor", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "name_bound_unread", "name_bound_unread=1: a file the GPU entry-point check needed was unreadable, or its string scan stopped short: name_bound= may be missing, string uses are a floor; with nothing else found risk=unmodelled, next= the literal grep", false, "safe-delete", MapHeaderRead::No, {}, "safe-delete" },
    // cochange: src/verbs_report.h emitCochangePairs (repo-wide, <cochange pairs=> + <pair>), coPairAttr in src/gitmine.h
    { "pairs", "pairs=N: file pairs with 3+ shared commits in window= (after min_recur), surprising or not", false, "cochange", MapHeaderRead::No, {}, "cochange" },
    { "sub_windows", "sub_windows=N: equal-commit-count slices of window=; the denominator of recur=", false, "cochange", MapHeaderRead::No, {}, "cochange" },
    { "driver", "driver=a|b: the side whose changes best imply the other's, look there first; absent on a tie", true, "pair", MapHeaderRead::No, {}, "cochange" },
    { "recur", "recur=K: slices of sub_windows= the pair co-changed in; 1 = one burst, not a standing coupling", true, "pair", MapHeaderRead::No, {}, "cochange" },
    // cochange-file: src/verbs_report.h runMaintenanceViews, the cfg.cochangeFile branch (<cochange of=> + <f>); sub_windows= row above covers it
    { "commits", "commits=N: this file's own commits in window=; the denominator of deg=", false, "cochange", MapHeaderRead::No, {}, "cochange" },
    { "partners", "partners=N: partner files with 3+ shared commits (after min_recur); the total, rows paged", false, "cochange", MapHeaderRead::No, {}, "cochange" },
    { "floor", "floor=N: shared commits a partner needed", false, "cochange", MapHeaderRead::No, {}, "cochange" },
    { "floor_tail", "floor_tail=corroborated: filled to 10 with 2-commit partners, each why=", false, "cochange", MapHeaderRead::No, {}, "cochange" },
    { "why", "why=support (floor+)|confidence (half the commits)|link (code edge, test, small dir)", true, "f", MapHeaderRead::No, {}, "cochange" },
    { "recur", "recur=K: slices of sub_windows= the pair co-changed in; 1 = one burst, not a standing coupling", true, "f", MapHeaderRead::No, {}, "cochange" },
    { "dep_capable", "dep_capable=0: a side cannot carry a static dependency (md, json, sh vs C++), so surprising= is undefined", true, "f", MapHeaderRead::No, {}, "cochange" },
    { "no_file_edges", "no_file_edges=LANGS: a side's imports are almost never resolved to files and none links this pair, so surprising= is unknown, not 0", true, "f", MapHeaderRead::No, {}, "cochange" },
    { "no_file_edges", "no_file_edges=LANGS: a side's imports are almost never resolved to files and none links this pair, so surprising= is unknown, not 0", true, "pair", MapHeaderRead::No, {}, "cochange" },
    // --cochange-groups root: pairs of that kind are in no group, so groups= is a floor on the violations (graphlegend.h kCochangeGroupsNoFileEdgesLegend)
    { "no_file_edges", "no_file_edges=LANGS: with unknown_pairs=N, pairs whose side imports are almost never resolved to files and none links them are in no group; groups= may be low", true, "cochange", MapHeaderRead::No, {}, "cochange" },
    // context-ratio: src/contextratio.h writeContextRatioReport (root element is <contextratio>)
    { "units", "units=N: symbols measured (the s row population)", false, "contextratio", MapHeaderRead::No, {}, "context-ratio" },
    { "file_units", "file_units=N: files measured (the f row population)", false, "contextratio", MapHeaderRead::No, {}, "context-ratio" },
    { "defs_per_name_cap", "defs_per_name_cap=N: most defs one name adds (lowest ids); defs_capped=1 = cut, ents=/rtok= floors", false, "contextratio", MapHeaderRead::No, {}, "context-ratio" },
    { "body_bytes_per_token", "body_bytes_per_token=: the bytes-per-token rate rtok= is estimated at", false, "contextratio", MapHeaderRead::No, {}, "context-ratio" },
    { "shown_syms", "shown_syms=N: symbol rows printed; the rest page with offset=next_offset", false, "contextratio", MapHeaderRead::No, {}, "context-ratio" },
    { "shown_files", "shown_files=N: file rows printed (fixed cap 40, not paged); files_capped=1 = rows dropped", false, "contextratio", MapHeaderRead::No, {}, "context-ratio" },
    { "ents", "ents=N: distinct in-corpus defs its reference sites resolve to, by name (a FLOOR)", true, "s", MapHeaderRead::No, {}, "context-ratio" },
    { "files", "files=N: distinct files holding those defs (a FLOOR)", true, "s", MapHeaderRead::No, {}, "context-ratio" },
    { "files_out", "files_out=N: of files=, those other than the unit's own file", true, "s", MapHeaderRead::No, {}, "context-ratio" },
    { "rtok", "rtok=N: est. tokens of every resolved def, what a reader must read", true, "s", MapHeaderRead::No, {}, "context-ratio" },
    { "rtok_out", "rtok_out=N: the part of rtok= defined outside the unit's own file", true, "s", MapHeaderRead::No, {}, "context-ratio" },
    { "ext", "ext=N: referenced names with no in-corpus def; mostly locals/params, NOT external deps; in neither ratio", true, "s", MapHeaderRead::No, {}, "context-ratio" },
    { "amb_names", "amb_names=N: referenced names with 2+ defs, each counted (per name; not the map's per-call amb=)", true, "s", MapHeaderRead::No, {}, "context-ratio" },
    { "ents", "ents=N: distinct in-corpus defs the file's sites resolve to (a FLOOR; a union, not the sum of s rows)", true, "f", MapHeaderRead::No, {}, "context-ratio" },
    { "files", "files=N: distinct files holding those defs (a FLOOR)", true, "f", MapHeaderRead::No, {}, "context-ratio" },
    { "files_out", "files_out=N: of files=, those other than this file", true, "f", MapHeaderRead::No, {}, "context-ratio" },
    { "rtok", "rtok=N: est. tokens of every resolved def, what a reader must read", true, "f", MapHeaderRead::No, {}, "context-ratio" },
    { "rtok_out", "rtok_out=N: the part of rtok= defined outside this file", true, "f", MapHeaderRead::No, {}, "context-ratio" },
    { "ext", "ext=N: referenced names with no in-corpus def; mostly locals/params, NOT external deps; in neither ratio", true, "f", MapHeaderRead::No, {}, "context-ratio" },
    { "amb_names", "amb_names=N: referenced names with 2+ defs, each counted (per name; not the map's per-call amb=)", true, "f", MapHeaderRead::No, {}, "context-ratio" },
    // deps: src/serialize.h packDeps (<deps files=>, <stabledeps violations=><v from= to= gap=>)
    { "files", "files=N: files with at least one include/import directive; this listing's denominator (health files= = corpus)", false, "deps", MapHeaderRead::No, {}, "deps" },
    { "violations", "violations=N: edges into a file more unstable by over 0.05 (Martin I); only the worst 12 are listed", true, "stabledeps", MapHeaderRead::No, {}, "deps" },
    { "from", "from=: the including file of a stable-deps violation; it depends on the more unstable to=", true, "v", MapHeaderRead::No, {}, "deps" },
    { "gap", "gap=: instab of to= minus instab of from=, project includes only; worst first", true, "v", MapHeaderRead::No, {}, "deps" },
    { "layer", "godfiles f layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none. layer=test only for a file under a test directory whose dependents are all test paths, by path", true, "f", MapHeaderRead::No, {}, "deps" },
    // doc-drift: src/docdrift.h (root emitted near kDocDriftLegend, <doc-drift docs= clean= ... corpus=>)
    { "docs", "docs=N: markdown docs scanned for anchors; docs minus clean = the doc rows", false, "doc-drift", MapHeaderRead::No, {}, "doc-drift" },
    { "clean", "clean=N: docs with no failed anchor (drift and dated 0); not proof every anchor was checked", false, "doc-drift", MapHeaderRead::No, {}, "doc-drift" },
    { "checked", "checked=N: anchors verified against the index; checked + unchecked = anchors", false, "doc-drift", MapHeaderRead::No, {}, "doc-drift" },
    { "prose", "prose=N: value anchors dropped as prose (name not in code); subtracted from anchors=, never checked", false, "doc-drift", MapHeaderRead::No, {}, "doc-drift" },
    { "corpus", "corpus=N: files the anchors were checked against (index + config/build exts); 0 = no anchor shape, no scan", false, "doc-drift", MapHeaderRead::No, {}, "doc-drift" },
    // ensemble: src/ensemble.h (root, <s><e f= why=>, <f> file rollup)
    { "eligible", "eligible=N: functions and methods with a body, the denominator; ranked + no_family = eligible", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "no_family", "no_family=N: eligible symbols where no family fired", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "bar_ccx", "bar_ccx=/bar_loc=/bar_nest=/bar_params=: absolute structural bars: cognitive cx, lines, nesting, params", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },   // also defines bar_loc= bar_nest= bar_params= (one emit, always together)
    { "rcut", "rcut=N: ranks the worst readability decile covers (1 to 40); rrank= inside it fires structural", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "rmeasured", "rmeasured=N: functions the readability lens measured", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "hcut", "hcut=N: file ranks the worst churn decile covers (1 to 40); hrank= inside it fires historical", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "hranked", "hranked=N: files with any in-window commit; 0 = historical family unavailable", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "cfiles", "cfiles=N: indexed files the confusion (atom) pack can read: C/C++/ObjC/CUDA", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "cscope", "cscope=N: eligible symbols in those files; 0 = confusion family unavailable", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "lscope", "lscope=N: eligible symbols in a language the naming pack reads; 0 = lexical family unavailable", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "shown_syms", "shown_syms=N: symbol rows printed; the rest page with offset=next_offset", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "shown_files", "shown_files=N: file rows printed (fixed cap 20, not paged); files_capped=1 = rows dropped", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "f", "e f=: the fired family: structural, lexical, confusion or historical", true, "e", MapHeaderRead::No, {}, "ensemble" },
    { "why", "why=: the measurements that crossed, space separated; rule*N = that rule fired N times", true, "e", MapHeaderRead::No, {}, "ensemble" },
    { "top", "top=: the file's most corroborated symbol (most families on one symbol)", true, "f", MapHeaderRead::No, {}, "ensemble" },
    { "top_l", "top_l=: that symbol's line", true, "f", MapHeaderRead::No, {}, "ensemble" },
    { "top_fam", "top_fam=N: families fired on top=, the stronger claim; file rows rank by it", true, "f", MapHeaderRead::No, {}, "ensemble" },
    { "union_fam", "union_fam=N: distinct families firing anywhere in the file (weaker: may be different symbols)", true, "f", MapHeaderRead::No, {}, "ensemble" },
    { "union", "union=: the names of those families", true, "f", MapHeaderRead::No, {}, "ensemble" },
    { "syms", "syms=N: symbols in the file where at least one family fired", true, "f", MapHeaderRead::No, {}, "ensemble" },
    // grep: src/verbs_grep.h (root emit, grepTierAttrs, grepUnindexedAttrs, emitGrepEncRows)
    { "pattern", "pattern=: the search string as given", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "files", "files=N: in-index files holding hits (the whole collected set, same on every page)", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "suppressed_comment", "suppressed_comment=N: comment-tier hits held back, not in hits=; the grep-in=any flag serves them", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "suppressed_string", "suppressed_string=N: string-tier hits held back, not in hits=; the grep-in=any flag serves them", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "tier_parsed", "tier_parsed=N: hit files parsed to classify hits as code/comment/string (budgeted; see tier_budget=)", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "tier_unclassified", "tier_unclassified=N: hits in files never classified; nonzero = tier label unproven for them", false, "grep", MapHeaderRead::No, {}, "grep" },
    // BX2 step 2 (verbs_grep.h grepHeldAttrs): present only when a file's every hit was held back.
    { "held_files", "held_files=N: files whose every hit was held back (no row names them)", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "held", "held=: the first 5 of those paths", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "held_next", "held_next=: the call that serves them (every tier)", false, "grep", MapHeaderRead::No, {}, "grep" },
    // cut-fix lane D: three attributes the grep root and rows emit that the compact dialect never read. tier_parsed='s own
    // reading pointed at tier_budget= ("see tier_budget=") and no row defined it; tier= labelled a comment-only answer
    // undefined; and line_bytes= — the one disclosure that a row's matched text was CUT (search.h kGrepMatchedLineMaxBytes)
    // — reached a compact reader as a bare number. Present-only, like every term here.
    { "tier", "tier=: the span tier served when not code alone: comment, string, comment+string, or code+string (no code hit in source code; source strings lifted)", false, "grep", MapHeaderRead::No, {}, "grep" },
    // idea #5 (lane lean-trio): present-only, on a code+string answer — the served string count and the row order it brings
    { "string_hits", "string_hits=N: of hits=, string-tier; rows: files named like the pattern, source, then the rest", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "ref", "hit ref=: first code site (not a comment/string) naming the hit's callerless enclosing def (where it is registered; one site)", true, "hit", MapHeaderRead::No, {}, "grep" },
    { "tier_budget", "tier_budget=: files|bytes cap hit after tier_parsed= of tier_files= hit files; tier counts floors, every row served", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "pattern_meta", "pattern_meta=: regex-shaped pieces of this LITERAL pattern, matched as text; complete=1 and hits= speak of that literal reading only (a zero may mean a regex was meant); next= is then the regex verb on it", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "hint", "hint=: on a zero-hit literal with pattern_meta=: the zero may only mean a regex was meant (no stop=)", false, "grep", MapHeaderRead::No, {}, "grep" },
    // GREP-WHY + GREP-NEARMISS (verbs_grep.h emitGrepReport): present only on another reading of a literal that matched nothing.
    { "literal_hits", "literal_hits=0: the pattern as a LITERAL matched nothing, so this is another reading of it (never complete=): pattern= ran as a regex, unless respelled= rides", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "respelled", "respelled=: the spellings the rows hold: the pattern's words in another case, or with _ - or a space at a separator or camelCase hump (pattern= as given; empty when no printed row shows one)", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "unindexed_files_scanned", "unindexed_files_scanned=N: off-index text files also scanned; outside complete=", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "unindexed_hits", "unindexed_hits=N: hits in off-index files, NOT in hits=/total=; listed in the trailing unindexed element", false, "grep", MapHeaderRead::No, {}, "grep" },
    // GREP-SLIM (verbs_grep.h grepSlimOn): the plain <enc> rows the answer leaves out, named and counted.
    { "enc_cut", "enc_cut=N: N plain enc rows (an in= name's callers/defs/cx) not printed; the callers verb counts one", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "callers", "callers=N: 1-hop distinct callers of this name, all same-named defs (a FLOOR)", true, "enc", MapHeaderRead::No, {}, "grep" },
    { "cx", "cx=N: cyclomatic complexity, max over same-named defs; absent when 0", true, "enc", MapHeaderRead::No, {}, "grep" },
    // count-floor (src/countfloor.h): the row's own floor marker, emitted only beside evidence of a miss for THAT row.
    { "callers_floor", "callers_floor=1: callers= may be short for this row: a declined or unbound call spelled like it, a value use, or a kind used by reading/naming it (var, class, struct, interface); not proof more callers exist; absent = no such evidence", true, "enc", MapHeaderRead::No, {}, "grep" },
    { "floor_next", "floor_next=: the call that lists what that count could not see (the uses verb; the literal scan where reads are not indexed)", true, "enc", MapHeaderRead::No, {}, "grep" },
    // L4 (src/grepcarrier.h): a carrier row (every def a variable/constant/initialiser) — its read sites and stored function values.
    { "reads", "reads=N: read sites the uses verb lists for this carrier's name (by name; present only when nonzero where reads are indexed; absent = none counted)", true, "enc", MapHeaderRead::No, {}, "grep" },
    { "reads_at", "reads_at=: the first three of those sites, file:line, tier/path/line order; the root next= is then the uses verb", true, "enc", MapHeaderRead::No, {}, "grep" },
    { "vals", "vals=: up to three function values the carrier stores, slot=fn@line of its one resolved def (path:line elsewhere; no @ if several)", true, "enc", MapHeaderRead::No, {}, "grep" },
    { "vals_total", "vals_total=N: every stored function value, when more than vals= shows", true, "enc", MapHeaderRead::No, {}, "grep" },
    { "p", "p= beside vals=: the carrier's one definition, file:line; a path-less vals= @line is in that file", true, "enc", MapHeaderRead::No, {}, "grep" },
    { "reads_skipped", "reads_skipped=memory_stop|hard_limit: the memory guard stopped the index that counts the top carrier's reads; no reads= on any row", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "reads_next", "reads_next=: the uses verb on the top hit's carrier, the call that lists the reads reads_skipped= left out", false, "grep", MapHeaderRead::No, {}, "grep" },
    // count-floor + CALLSITE-LINE on safe-delete (src/verbs_navigate.h runSafeDelete): root markers beside the counts they qualify.
    { "callers_floor", "callers_floor=1: callers= and impact_reaches= may be short (a declined, unbound or value use, or a kind read not called); not proof of more", false, {}, MapHeaderRead::No, {}, "safe-delete" },
    { "uses_floor", "uses_floor=1: this kind's reads and type mentions are not indexed in this run; uses= does not count them", false, {}, MapHeaderRead::No, {}, "safe-delete" },
    { "risk", "risk=unmodelled: nothing found, but the counts cannot see this kind's uses; next= lists them", false, "safe-delete", MapHeaderRead::No, "unmodelled", "safe-delete" },
    // TIER-FOLLOWUP: the value whose meaning a reader cannot guess from untested-radius beside it
    { "risk", "risk=tests-only: every symbol in the transitive radius is a test definition (radius_tests=); no production caller was found in the resolved graph", false, "safe-delete", MapHeaderRead::No, "tests-only", "safe-delete" },
    // CALLSITE-AT (2026-10-09): sites_l= became sites_at= (pasteable file:line tokens); the callers verb's s rows carry the same pair.
    // SITES-SHORT (2026-11-17, sitetokens.h): a site in the row's own p= file is the bare line again; only a foreign one is file:line.
    // The reading is `[file:]line` with p= named as the default file: +10 B, inside the 450 / 840 B targets the file:line reading sat under.
    { "sites_at", "c sites_at=: its leaf-name calls not proven elsewhere, as [file:]line (p=: def line, default file); not proof each binds", true, "c", MapHeaderRead::No, {}, "safe-delete" },
    { "sites_total", "c sites_total=N: N sites, sites_at= lists the first 16; the uses verb lists all", true, "c", MapHeaderRead::No, {}, "safe-delete" },
    // count-floor on the targeted lego verb (serialize.h packLego, countfloor.h implementorFloors): present-only.
    { "shown_implementors", "shown_implementors=K: only K impl rows here of implementors=; implementors_capped=1 they are cut; implementors_next= lists all", true, "iface", MapHeaderRead::No, {}, "lego" },
    { "shown_d2", "shown_d2=K: of d2= second-hop caller rows printed; d2_capped=1 when more were cut, 0 when whole; next= lists the whole radius", true, "callers", MapHeaderRead::No, {}, "for" },
    { "implementors_floor", "implementors_floor=1: an extends clause spelled like this interface bound nowhere; implementors= may be short (not proof of another)", true, "iface", MapHeaderRead::No, {}, "lego" },
    { "floor_next", "floor_next=: lists every extends site of the name, bound or not", true, "iface", MapHeaderRead::No, {}, "lego" },
    // lane lego-transitive: the deeper implementors (serialize.h legoClosurePage / legoClosureAttrs / writeLegoImplRow): present-only.
    // ONE term for the closure and its two row attributes (it rides whenever a via=/depth= row does): the reading costs a fixed
    // ~100 B on every answer with a deeper row, which on a small closure is most of the growth (lane report, K1/K2 bytes).
    { "transitive", "transitive=N: rows below a direct one, each once: impl via= its base, depth= hops; implementors= counts direct", true, "iface", MapHeaderRead::No, {}, "lego" },
    { "shown_transitive", "shown_transitive=N: deeper rows on this page of transitive=; transitive_capped=1 they are cut; has_more=1 with next= pages on", true, "iface", MapHeaderRead::No, {}, "lego" },
    { "transitive_offset", "transitive_offset=N: the first deeper row this page shows", true, "iface", MapHeaderRead::No, {}, "lego" },
    // fix 1: the hedge on a name-only deeper row and the count of name-collision rows left out (present-only, both)
    { "base_by", "base_by=name: that impl's extends clause names via= by spelling alone; not a proven subtype, not walked below", true, "impl", MapHeaderRead::No, {}, "lego" },
    { "transitive_other_base", "transitive_other_base=N: types left out, their extends clause binds another same-named type", true, "iface", MapHeaderRead::No, {}, "lego" },
    // fix 2: the direct rows the walk stops below (their own extends clause unproven) — counted, marked, and one call named
    { "transitive_unwalked", "transitive_unwalked=N: direct rows with subtypes not walked (their base not proven, matched by name); not in transitive=", true, "iface", MapHeaderRead::No, {}, "lego" },
    { "unwalked_next", "unwalked_next=: the first such row's own lego call, listing its subtypes", true, "iface", MapHeaderRead::No, {}, "lego" },
    { "unwalked", "unwalked=1: the walk stopped below that direct impl; its own lego lists its subtypes", true, "impl", MapHeaderRead::No, {}, "lego" },
    // layout: src/layout.h writeLayout / writeLayoutDef
    { "sym", "sym=: the aggregate name asked for", false, "layout", MapHeaderRead::No, {}, "layout" },
    { "found", "found=1: a C-family struct/class/union body was located for sym=", false, "layout", MapHeaderRead::No, {}, "layout" },
    { "defs", "defs=N: same-name aggregate defs found; a more element counts any not shown", false, "layout", MapHeaderRead::No, {}, "layout" },
    { "mirror", "mirror=: single|match|mismatch (byte drift, exits nonzero)|stub|spelling, over same-name defs", false, "layout", MapHeaderRead::No, {}, "layout" },
    { "asserts", "asserts=N: static_assert tripwires in indexed files that mention sym=", false, "layout", MapHeaderRead::No, {}, "layout" },
    { "conflicts", "conflicts=N: asserts contradicting the computed size (agree=0 rows); nonzero exits nonzero", false, "layout", MapHeaderRead::No, {}, "layout" },
    { "scanned", "scanned=N: indexed C-family files read for asserts", false, "layout", MapHeaderRead::No, {}, "layout" },
    { "agg", "agg=: struct, class or union", true, "def", MapHeaderRead::No, {}, "layout" },
    { "fields", "fields=N: member rows listed", true, "def", MapHeaderRead::No, {}, "layout" },
    { "modeled", "modeled=0: size/align/tail pad not computed; off= only up to the first unknown", true, "def", MapHeaderRead::No, {}, "layout" },
    { "ty", "ty=: the field type as written, before macro expansion (as= gives the expansion)", true, "f", MapHeaderRead::No, {}, "layout" },
    { "sz", "sz=N: field bytes incl. array extent (LP64 model); sized=0 instead when unknown", true, "f", MapHeaderRead::No, {}, "layout" },
    { "al", "al=N: field alignment in bytes (LP64 model)", true, "f", MapHeaderRead::No, {}, "layout" },
    { "off", "off=N: computed byte offset; absent after an earlier field of unknown size", true, "f", MapHeaderRead::No, {}, "layout" },
    { "d", "d=: caveat detail: the first site this kind fired on, or a plain description", true, "caveat", MapHeaderRead::No, {}, "layout" },
    { "count", "count=N: member sites this one caveat row stands for (absent = 1)", true, "caveat", MapHeaderRead::No, {}, "layout" },
    // LAYOUT-SIZED (2026-11-11): the four present-only facts a sized std::/base/bitfield answer carries.
    { "why", "why=: why sized=0: unknown-type (no definition found), std-unlisted (std:: type outside the std_abi= table), template-type, template-param, compound-type, nested-unmodelled, nest-depth, recursive-type, nested-mirrors-disagree, macro-type-ambiguous, unknown-extent, attribute-aligned", true, "f", MapHeaderRead::No, {}, "layout" },
    { "bits", "bits=N bit=B: a bitfield N bits wide from bit B of its 1-byte unit at off=", true, "f", MapHeaderRead::No, {}, "layout" },   // also defines bit=
    { "base", "base=: the one base class, its subobject at offset 0; base_sz=N: the bytes it takes (0 = empty base)", true, "def", MapHeaderRead::No, {}, "layout" },   // also defines base_sz=
    { "std_abi", "std_abi=: the C++ standard library (libc++|libstdc++) whose std:: member sizes were used: the one this binary was built against", false, "layout", MapHeaderRead::No, {}, "layout" },
    // merge-scout: src/mergescout.h writeScoutArm / root emit
    { "head", "head=: the HEAD commit, bare 9-hex sha (at= adds +dirty)", false, "merge-scout", MapHeaderRead::No, {}, "merge-scout" },
    // TRAIN 9 (L1 x t9-mergescout): the lane put both ok= postures and reason= in the FULL prose legend, which was
    // the default when it was written. L1 makes compact the default, so the same two facts read here. ok="1" needs
    // saying out loud because the whole point of that lane is that a legally EMPTY comparison is a real ok="1" with
    // changed="0", not a refusal; reason= is present only on a refusal, so its reading is too.
    { "ok", "ok=1 on an arm row means the comparison RAN, so changed=/head_conflicts= are real and may legitimately be 0 (an empty but materialized tree is a real index); ok=0 means it did not run at all", true, "arm", MapHeaderRead::No, {}, "merge-scout" },
    { "reason", "arm reason= (only with ok=0): reason=no_merge_base (no merge base with HEAD) or reason=tree_unavailable (a side's tree could not be materialized or ingested)", true, "arm", MapHeaderRead::No, {}, "merge-scout" },
    { "note", "no-work note=: arm compared and has no divergent work vs its merge base, so no landing slot", true, "no-work", MapHeaderRead::No, {}, "merge-scout" },
    // t14-cleanup #1: <sym anchoring="file-level"> (mergescout.h writeSymRows) had no compact-posture
    // definition at all — invisible until a roster run's own working-tree arm happened to touch a
    // file with zero real-body symbols (a doc/test-only diff), which is common and not an edge case.
    { "anchoring", "anchoring=file-level: a whole-file fallback row for a file with no real-body symbols, counted like any other changed file, just not attributed to one inside it", true, "sym", MapHeaderRead::No, {}, "merge-scout" },
    // The contract lane (mergescoutcontract.h; writeScoutPair / writeScoutLanding): rows a pair prints only when one arm
    // moved a parameter count the other arm's new call still passes the old way, so every reading here is present-only.
    { "contracts", "pair contracts=N: its <contract> rows, a cross-symbol break neither conflicts= nor risks= counts; a floor (calls bind by name)", true, "pair", MapHeaderRead::No, {}, "merge-scout" },
    { "contracts_ok", "pair contracts_ok=0: an arm's tree could not be re-read for the contract check, so contracts= is unknown, not zero", true, "pair", MapHeaderRead::No, {}, "merge-scout" },
    { "by", "contract p= id= by= params_was= params_now= in= site= args=: arm by= moved callee id='s parameter count (params_was= to params_now=); the pair's other arm calls it in in= at site= (file:line) passing args= arguments, valid on its own tree and fitting no definition of the name on by='s or added by its own arm", true, "contract", MapHeaderRead::No, {}, "merge-scout" },
    { "amb_defs", "contract amb_defs=K: the callee's name has K definition sites the merge would hold (by= arm's plus the site arm's own), and the call fits none", true, "contract", MapHeaderRead::No, {}, "merge-scout" },
    { "contract_fix", "landing contract_fix=: the arms that must refit a call site; no order removes a contract break, and on a conflict tie the by= arm lands first", true, "landing", MapHeaderRead::No, {}, "merge-scout" },
    // owners: src/verbs_report.h (CLI owners emitter near the <owners files=> comment); <uniform/> fold
    { "files", "files=N: files analysed", false, "owners", MapHeaderRead::No, {}, "owners" },
    { "files", "files=N: single-author files folded into this one row; detail=1 lists each", true, "uniform", MapHeaderRead::No, {}, "owners" },
    // pack-task: src/serialize.h pureFromSig + the impure lens (pureSig at the <d> row emitters)
    { "pure", "pure=1: const/constexpr signature (Swift: non-mutating) and no transitive side effect found; a hint", true, "d", MapHeaderRead::No, {}, "pack-task" },
    // pack-task <partners>: src/packtask.h packTaskPartnersSection / packTaskPartners (the co-change partners of the ranking's top files)
    // R11 (packescalate.h): the file view, present-only — defines fv's p= lines= conc= whole= shown_syms=, kb/v/gap l= e=, bodies file_view=
    { "conc", "bodies file_view=1: after the key body, <fv p= lines=RANGES/N conc=H/K whole=> is the rest of its FILE (H of the top K body candidates in it), the key body's lines <kb l= e=/>: whole=1 every other line as <v l= e=> runs; whole=0 whole symbols (head first, then relevance per token) as <b lines=FIRST-LAST> runs, each elided run <gap l= e=/>, shown_syms= of syms_total= (syms_capped=1 some neither served nor in a run); never a partial line", true, "fv", MapHeaderRead::No, {}, "pack-task" },
    { "seeds", "<partners>: files sharing 3+ commits (floor=) in window= (commits= read) with one of the ranking's first seeds= files, not those; partners_cut=N rows the budget cut", true, "partners", MapHeaderRead::No, {}, "pack-task" },   // also defines window= commits= partners_cut= floor=
    { "together", "f together=N: commits shared with its best seed", true, "f", MapHeaderRead::No, {}, "pack-task" },
    { "floor_tail", "partners floor_tail=corroborated: one seed, filled to 10 with 2-commit partners, each why=", true, "partners", MapHeaderRead::No, {}, "pack-task" },
    { "why", "f why=support (floor+)|confidence (half the commits)|link (code edge, test, small dir)", true, "f", MapHeaderRead::No, {}, "pack-task" },
    { "shallow", "partners shallow=1: a depth-limited clone, so a floor", true, "partners", MapHeaderRead::No, {}, "pack-task" },
    { "bulk_skipped", "partners bulk_skipped=N: commits over 30 indexed files, left out", true, "partners", MapHeaderRead::No, {}, "pack-task" },
    { "bots_skipped", "partners bots_skipped=N: bot commits left out", true, "partners", MapHeaderRead::No, {}, "pack-task" },
    { "bots_included", "partners bots_included=N: bot commits kept (include-bots)", true, "partners", MapHeaderRead::No, {}, "pack-task" },
    { "agent_commits", "partners agent_commits=N: kept commits an agent co-authored", true, "partners", MapHeaderRead::No, {}, "pack-task" },
    // pack-task <sigs fold=>: src/packtask.h packTaskFoldHead (PACK-TASK-BY-CLASS: the ranking's rows past rank 12, one row per file)
    { "fold", "sigs fold=N: rows past rank 12, printed as one <t p= sym= r=/> per file the first 12 do not name (r= its first rank; class=name rows carry no sym=); next= the for call with every row", true, "sigs", MapHeaderRead::No, {}, "pack-task" },
    // pack-task <tail p_only=>: the name class's tail (src/packtask.h), every row p= only
    { "p_only", "tail p_only=N: rows printed p= only, their sym=/tsym= shed (class=name)", true, "tail", MapHeaderRead::No, {}, "pack-task" },
    { "renames", "partners renames=N: exact moves followed, not co-change", true, "partners", MapHeaderRead::No, {}, "pack-task" },
    // pack-task <bodies given_sites=>: src/packtask.h (GIVEN: --pack-task --given, MCP explore `given`)
    { "given_sites", "bodies given_sites=N: the N given sites lead the ranking and are not served as a body or pointer (already read); the body served is the best other row, and the head keeps the given order", true, "bodies", MapHeaderRead::No, {}, "pack-task" },
    { "partners_none", "partners_none=: why no <partners>: no_git, no_history (no window commit touched an indexed file), shallow, multi_root, no_seed", false, {}, MapHeaderRead::No, {}, "pack-task" },
    // pr-context: src/prcontext.h (prAnchorAttr, prDirectionAttr, root tail format, per-file impact/cochange/owners, no-ref-work)
    { "anchor", "anchor=merge-base: diffed from merge base(base, HEAD); ref-tip-two-dot = no merge base, two-dot view", false, "pr-context", MapHeaderRead::No, {}, "pr-context" },
    { "base_sha", "base_sha=: the merge-base commit (9 hex) the diff is anchored at", false, "pr-context", MapHeaderRead::No, {}, "pr-context" },
    { "base_moved", "base_moved=N: paths the base ref changed since the fork that this work never touched; excluded", false, "pr-context", MapHeaderRead::No, {}, "pr-context" },
    { "direction", "direction=: side reviewed: worktree-since-head, head-since-fork or head-since-ref-tip", false, "pr-context", MapHeaderRead::No, {}, "pr-context" },
    { "skipped_mode_only", "skipped_mode_only=N: mode-only (chmod) diffs left out of the changed files; renames stay in", false, "pr-context", MapHeaderRead::No, {}, "pr-context" },
    { "trim_level", "trim_level=0-4: trim ladder step taken to fit budget_tokens= (0 none, 4 counts only); raise token-budget", false, "pr-context", MapHeaderRead::No, {}, "pr-context" },
    { "budget_default", "budget_default=1: the default 8000-token budget applied (no token-budget or max-tokens given)", false, "pr-context", MapHeaderRead::No, {}, "pr-context" },
    { "commits", "commits=N: this file's commits in window=; 0 = the window could not look, not no partners", true, "cochange", MapHeaderRead::No, {}, "pr-context" },
    { "partners", "partners=N: co-change partners NOT in the diff; rows are its top shown= (the cochange verb lists all)", true, "cochange", MapHeaderRead::No, {}, "pr-context" },
    { "dependents", "dependents=N: distinct symbols transitively calling this file's symbols (reach set, a FLOOR)", true, "impact", MapHeaderRead::No, {}, "pr-context" },
    { "files_other", "files_other=N: non-changed files among those reached; the f rows are its top shown=", true, "impact", MapHeaderRead::No, {}, "pr-context" },
    { "authors", "authors=N: distinct authors of this file (0 = no git data)", true, "owners", MapHeaderRead::No, {}, "pr-context" },
    { "bf", "bf=1: one author holds over 80% of recency-weighted commits (bus-factor risk)", true, "owners", MapHeaderRead::No, {}, "pr-context" },
    { "note", "no-ref-work note=: the base ref's tip is the merge base, so it has no work of its own; rows are HEAD's", true, "no-ref-work", MapHeaderRead::No, {}, "pr-context" },
    // stray-content: src/crossref.h writeStrayContentPage / writeStrayRef / writeStrayFile
    { "head", "head=: the HEAD commit, bare 9-hex sha (at= adds +dirty)", false, "stray-content", MapHeaderRead::No, {}, "stray-content" },
    { "head_ref", "head_ref=: HEAD's branch (HEAD when detached); that branch itself is not scanned", false, "stray-content", MapHeaderRead::No, {}, "stray-content" },
    { "refs", "refs=N: local branches scanned (refs/heads only); unmerged + superseded + merged + unknown = refs", false, "stray-content", MapHeaderRead::No, {}, "stray-content" },
    { "blobs", "blobs=N: distinct git blobs read for the sweep", false, "stray-content", MapHeaderRead::No, {}, "stray-content" },
    { "unmerged", "unmerged=N: refs whose authored work the live line genuinely lacks", false, "stray-content", MapHeaderRead::No, {}, "stray-content" },
    { "superseded", "superseded=N: refs whose work the live line re-implemented (removed the same base code)", false, "stray-content", MapHeaderRead::No, {}, "stray-content" },
    { "merged", "merged=N: refs whose work HEAD already has; omitted from the rows", false, "stray-content", MapHeaderRead::No, {}, "stray-content" },
    { "name", "name=: the local branch", true, "ref", MapHeaderRead::No, {}, "stray-content" },
    { "tip", "tip=: the branch tip commit (9 hex)", true, "ref", MapHeaderRead::No, {}, "stray-content" },
    { "date", "date=: the tip's committer date, YYYY-MM-DD", true, "ref", MapHeaderRead::No, {}, "stray-content" },
    { "files", "files=N: files with stray lines; rows capped at 12, a more element counts the rest (detail=1 lists all)", true, "ref", MapHeaderRead::No, {}, "stray-content" },
    { "superseded", "ref superseded=N>: of this ref's stray= lines, those in files the live line re-implemented", true, "ref", MapHeaderRead::No, {}, "stray-content" },
    { "authored", "authored=N: lines this ref authored in the file vs its merge base", true, "file", MapHeaderRead::No, {}, "stray-content" },
    { "del", "del=N: base lines this ref removed (0 = pure addition)", true, "file", MapHeaderRead::No, {}, "stray-content" },
    { "redone", "redone=N: of del=, the base lines HEAD removed too (the supersession evidence)", true, "file", MapHeaderRead::No, {}, "stray-content" },
    { "sim", "sim=: minhash containment, 0 to 1, of the ref's blob in HEAD's (pure-addition evidence)", true, "file", MapHeaderRead::No, {}, "stray-content" },
    { "head-touched", "head-touched=1: the live line changed this path since the merge base", true, "file", MapHeaderRead::No, {}, "stray-content" },
    { "diffable", "diffable=0: a binary or oversized blob on some side; the path is listed but not line-diffed, so its counts are 0, not measured", true, "file", MapHeaderRead::No, {}, "stray-content" },
    { "files", "more files=N: N more file rows of this ref withheld; shown + N = the ref's files=; detail=1 lists all", true, "more", MapHeaderRead::No, {}, "stray-content" },
    // whereis: src/crossref.h writeWhereisPage (root emit, trailing <more hits=>)
    { "hits", "hits=N: occurrences in HEAD plus every scanned local ref's full tree (the total rows)", false, "whereis", MapHeaderRead::No, {}, "whereis" },
    { "on-head", "on-head=1|0: whether HEAD's tree holds it; 0 beside hits = it lives only on a branch", false, "whereis", MapHeaderRead::No, {}, "whereis" },
    { "head_labels", "head_labels=index: HEAD kind= from the parsed index; lexical: text heuristic", false, "whereis", MapHeaderRead::No, {}, "whereis" },
    { "head_defs", "head_defs=0: lexical labels and the parsed index defines no symbol of this name: every HEAD kind=def is a text guess", false, "whereis", MapHeaderRead::No, {}, "whereis" },
    // fix round 2 of the whereis-defs lane (crossref.h labelBranchRowsByParse): present only when a row of another ref is.
    { "ref_labels", "ref_labels=parsed: another ref's kind= from the index's own tags parse of its blob (one per blob and path; HEAD's own blob takes HEAD's labels); a blob with no line a loose lexical test calls worth parsing is not parsed and its rows read ref; kind=text: such a line no parse read, never a def", false, "whereis", MapHeaderRead::No, {}, "whereis" },
    { "blobs", "unparsed blobs=N: other refs' blobs holding a line worth parsing that no parse read (past the runaway guard, or the parser could not finish); those lines read kind=text; next= lifts the guard", true, "unparsed", MapHeaderRead::No, {}, "whereis" },
    { "rows", "unparsed rows=N: the kind=text rows those blobs gave", true, "unparsed", MapHeaderRead::No, {}, "whereis" },
    // whereis-lean lane (crossref.h kWhereisTextPreviewCapBytes, writeWhereisTextCut): present only on a page that prints a cut t=.
    // The 200 and 300 are kWhereisTextPreviewCapBytes and kWhereisTextWholeMaxBytes (test/crossrefcheck.sh 5h reads the reading and the printed bytes).
    { "t_bytes", "hit t_bytes=N: t= previews an N-byte line (over 300 B): 200 B at most, its first bytes cut on a UTF-8 boundary plus an ellipsis", true, "hit", MapHeaderRead::No, {}, "whereis" },
    { "rows", "t_cut rows=N: rows of this page whose t= is a preview (each carries t_bytes=); next= replays this page (same listing, window, rows) with every line whole", true, "t_cut", MapHeaderRead::No, {}, "whereis" },
    // fix round 2 (review D1): present only on a page the MCP kind ref filter bounded, which next= cannot carry.
    { "uncarried", "t_cut uncarried=K: this page was bounded by the ref filter K (MCP kind); the CLI replay has no kind filter, so next= replays other rows; call MCP whereis with full_text:true to recover this page", true, "t_cut", MapHeaderRead::No, {}, "whereis" },
    // 2026-10-01 (selectorrefuse.h writeNotFoundAnswer): the not-found ANSWER the five answering verbs print beside exit 1.
    { "found", "found=0: no indexed definition matched the selector, nothing listed or counted (zero = none found, not none exists); exit stays 1", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "near", "near=: the indexed name to retry with", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "near_renamed", "near_renamed=1: a definition of the selector left a changed file that now defines near= (a rename, not a mention)", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "refused", "refused=N: N definitions fit the selector and it cannot pick one (a refusal, not an absence; found=0 counts the rows listed)", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "found", "found=0: no indexed definition matched the selector, nothing listed or counted (zero = none found, not none exists); exit stays 1", false, "callees", MapHeaderRead::No, {}, "callees" },
    { "near", "near=: the indexed name to retry with", false, "callees", MapHeaderRead::No, {}, "callees" },
    { "near_renamed", "near_renamed=1: a definition of the selector left a changed file that now defines near= (a rename, not a mention)", false, "callees", MapHeaderRead::No, {}, "callees" },
    { "refused", "refused=N: N definitions fit the selector and it cannot pick one (a refusal, not an absence; found=0 counts the rows listed)", false, "callees", MapHeaderRead::No, {}, "callees" },
    { "found", "found=0: no indexed definition matched the selector, nothing listed or counted (zero = none found, not none exists); exit stays 1", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "near", "near=: the indexed name to retry with", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "near_renamed", "near_renamed=1: a definition of the selector left a changed file that now defines near= (a rename, not a mention)", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "refused", "refused=N: N definitions fit the selector and it cannot pick one (a refusal, not an absence; found=0 counts the rows listed)", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "found", "found=0: no indexed definition matched the selector, nothing listed or counted (zero = none found, not none exists); exit stays 1", false, "impact", MapHeaderRead::No, {}, "impact" },
    { "near", "near=: the indexed name to retry with", false, "impact", MapHeaderRead::No, {}, "impact" },
    { "near_renamed", "near_renamed=1: a definition of the selector left a changed file that now defines near= (a rename, not a mention)", false, "impact", MapHeaderRead::No, {}, "impact" },
    { "refused", "refused=N: N definitions fit the selector and it cannot pick one (a refusal, not an absence; found=0 counts the rows listed)", false, "impact", MapHeaderRead::No, {}, "impact" },
    // BX2 FIX 9 (notfoundtext.h): present only on a not-found answer that found the name as text.
    { "text_hits", "text_hits=N: beside found=0, the name as a whole word on N lines: PLAIN TEXT, never a call or use", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "text_files", "text_files=K: the files holding them (<text> rows, at most 20)", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "n", "<text p=FILE:LINE n=N>: one file of that text, its first such line, n= its lines (text, not a call)", true, "text", MapHeaderRead::No, {}, "callers" },
    { "text_hits", "text_hits=N: beside found=0, the name as a whole word on N lines: PLAIN TEXT, never a call or use", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "text_files", "text_files=K: the files holding them (<text> rows, at most 20)", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "n", "<text p=FILE:LINE n=N>: one file of that text, its first such line, n= its lines (text, not a call)", true, "text", MapHeaderRead::No, {}, "uses" },
    { "text_hits", "text_hits=N: beside found=0, the name as a whole word on N lines: PLAIN TEXT, never a call or use", false, "impact", MapHeaderRead::No, {}, "impact" },
    { "text_files", "text_files=K: the files holding them (<text> rows, at most 20)", false, "impact", MapHeaderRead::No, {}, "impact" },
    { "n", "<text p=FILE:LINE n=N>: one file of that text, its first such line, n= its lines (text, not a call)", true, "text", MapHeaderRead::No, {}, "impact" },
    // NOTFOUND-EXTERNAL (selectorrefuse.h notFoundExternalRootXml): present only on a not-found answer whose selector the tree imports from outside.
    { "external", "external=1: no indexed definition, and the tree imports of= from a module no indexed root holds (a host repo, a third-party package or the standard library)", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "module", "module=M: that outside module (the one most importing files name); next= retries with HOST_ROOT, a checkout that defines it, as a second root", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "imports", "imports=N: the files that import of= from outside", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "modules", "modules=K: K different outside modules bind of=; module= is the one most files import", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "external", "external=1: no indexed definition, and the tree imports of= from a module no indexed root holds (a host repo, a third-party package or the standard library)", false, "callees", MapHeaderRead::No, {}, "callees" },
    { "module", "module=M: that outside module (the one most importing files name); next= retries with HOST_ROOT, a checkout that defines it, as a second root", false, "callees", MapHeaderRead::No, {}, "callees" },
    { "imports", "imports=N: the files that import of= from outside", false, "callees", MapHeaderRead::No, {}, "callees" },
    { "modules", "modules=K: K different outside modules bind of=; module= is the one most files import", false, "callees", MapHeaderRead::No, {}, "callees" },
    { "module", "module=M: that outside module (the one most importing files name); next= retries with HOST_ROOT, a checkout that defines it, as a second root", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "imports", "imports=N: the files that import of= from outside", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "modules", "modules=K: K different outside modules bind of=; module= is the one most files import", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "external", "external=1: no indexed definition, and the tree imports of= from a module no indexed root holds (a host repo, a third-party package or the standard library)", false, "impact", MapHeaderRead::No, {}, "impact" },
    { "module", "module=M: that outside module (the one most importing files name); next= retries with HOST_ROOT, a checkout that defines it, as a second root", false, "impact", MapHeaderRead::No, {}, "impact" },
    { "imports", "imports=N: the files that import of= from outside", false, "impact", MapHeaderRead::No, {}, "impact" },
    { "modules", "modules=K: K different outside modules bind of=; module= is the one most files import", false, "impact", MapHeaderRead::No, {}, "impact" },
    { "external", "external=1: no indexed definition, and the tree imports of= from a module no indexed root holds (a host repo, a third-party package or the standard library)", false, "defs", MapHeaderRead::No, {}, "defs" },
    { "module", "module=M: that outside module (the one most importing files name); next= retries with HOST_ROOT, a checkout that defines it, as a second root", false, "defs", MapHeaderRead::No, {}, "defs" },
    { "imports", "imports=N: the files that import of= from outside", false, "defs", MapHeaderRead::No, {}, "defs" },
    { "modules", "modules=K: K different outside modules bind of=; module= is the one most files import", false, "defs", MapHeaderRead::No, {}, "defs" },
    { "external", "external=1: no indexed definition, and the tree imports the endpoint that matched nothing from a module no indexed root holds (a host repo, a third-party package or the standard library)", false, "path", MapHeaderRead::No, {}, "path" },
    { "module", "module=M: that outside module (the one most importing files name); next= retries with HOST_ROOT, a checkout that defines it, as a second root", false, "path", MapHeaderRead::No, {}, "path" },
    { "imports", "imports=N: the files that import the endpoint that matched nothing from outside", false, "path", MapHeaderRead::No, {}, "path" },
    { "modules", "modules=K: K different outside modules bind the endpoint that matched nothing; module= is the one most files import", false, "path", MapHeaderRead::No, {}, "path" },
    // NOTFOUND-EXTERNAL item 3: the --around not-found answer (root <around>, key around-miss)
    { "found", "found=0: no indexed definition matched the selector, nothing listed or counted (zero = none found, not none exists); exit stays 1", false, "around", MapHeaderRead::No, {}, "around-miss" },
    { "of", "of=: the name asked for", false, "around", MapHeaderRead::No, {}, "around-miss" },
    { "near", "near=: the indexed name to retry with", false, "around", MapHeaderRead::No, {}, "around-miss" },
    { "near_renamed", "near_renamed=1: a definition of the selector left a changed file that now defines near= (a rename, not a mention)", false, "around", MapHeaderRead::No, {}, "around-miss" },
    { "refused", "refused=N: N definitions fit the selector and it cannot pick one (a refusal, not an absence; found=0 counts the rows listed)", false, "around", MapHeaderRead::No, {}, "around-miss" },
    { "external", "external=1: no indexed definition, and the tree imports of= from a module no indexed root holds (a host repo, a third-party package or the standard library)", false, "around", MapHeaderRead::No, {}, "around-miss" },
    { "module", "module=M: that outside module (the one most importing files name); next= retries with HOST_ROOT, a checkout that defines it, as a second root", false, "around", MapHeaderRead::No, {}, "around-miss" },
    { "imports", "imports=N: the files that import of= from outside", false, "around", MapHeaderRead::No, {}, "around-miss" },
    { "modules", "modules=K: K different outside modules bind of=; module= is the one most files import", false, "around", MapHeaderRead::No, {}, "around-miss" },
    { "found", "found=0: no indexed definition matched the selector, nothing listed or counted (zero = none found, not none exists); exit stays 1", false, "defs", MapHeaderRead::No, {}, "defs" },
    { "of", "of=: the name asked for", false, "defs", MapHeaderRead::No, {}, "defs" },
    // GREP-NEARMISS (8, notfoundtext.h attachNotFoundText): --defs carries the same plain-text evidence as the callers family.
    { "text_hits", "text_hits=N: beside found=0, the name as a whole word on N lines: PLAIN TEXT, never a call or use", false, "defs", MapHeaderRead::No, {}, "defs" },
    { "text_files", "text_files=K: the files holding them (<text> rows, at most 20)", false, "defs", MapHeaderRead::No, {}, "defs" },
    { "n", "<text p=FILE:LINE n=N>: one file of that text, its first such line, n= its lines (text, not a call)", true, "text", MapHeaderRead::No, {}, "defs" },
    { "near", "near=: the indexed name to retry with", false, "defs", MapHeaderRead::No, {}, "defs" },
    { "near_renamed", "near_renamed=1: a definition of the selector left a changed file that now defines near= (a rename, not a mention)", false, "defs", MapHeaderRead::No, {}, "defs" },
    { "refused", "refused=N: N definitions fit the selector and it cannot pick one (a refusal, not an absence; found=0 counts the rows listed)", false, "defs", MapHeaderRead::No, {}, "defs" },
    { "found", "found=0: no indexed definition matched the selector, nothing listed or counted (zero = none found, not none exists); exit stays 1", false, "path", MapHeaderRead::No, {}, "path" },
    { "near", "near=: the indexed name to retry with", false, "path", MapHeaderRead::No, {}, "path" },
    { "near_renamed", "near_renamed=1: a definition of the selector left a changed file that now defines near= (a rename, not a mention)", false, "path", MapHeaderRead::No, {}, "path" },
    { "refused", "refused=N: N definitions fit the selector and it cannot pick one (a refusal, not an absence; found=0 counts the rows listed)", false, "path", MapHeaderRead::No, {}, "path" },
    { "missing", "missing=from|to|both: the endpoint(s) that matched nothing; near= retries the first", false, "path", MapHeaderRead::No, {}, "path" },
    // 2026-10-01 (crossref.h demoteTestLocalDefs): present only when an answer holds production AND test-local defs.
    { "test_local", "hit test_local=1: a definition in a test scope or under a test/bench/fixture path, ordered after the production definitions (only when both exist; nothing dropped)", true, "hit", MapHeaderRead::No, {}, "whereis" },
    { "refs", "hit refs=N: N scanned refs hold this same definition (or kind=text) line (path + text); printed once for the first by name, whose ref= tip= date= l= it carries; defs page only, absent = one ref; hits= counts every copy, listing=all prints each", true, "hit", MapHeaderRead::No, {}, "whereis" },
    { "folded", "folded=N: def (or text) rows of other refs a listed row's refs= stands for; shown + more + folded + refs count = hits on the first page", false, "whereis", MapHeaderRead::No, {}, "whereis" },
    // 2026-10-01 freshness fix (crossref.h scanWorktree): present only on a checkout that differs from HEAD.
    { "worktree", "worktree=read|partial|unlisted: the checkout differs from HEAD (at= +dirty); each changed path is read from disk as ref=\"worktree\" rows replacing HEAD's, and on-head=/hits=/head_labels= count them; on-head= then reads the checkout, not HEAD's commit; partial = some changed path unreadable or a directory (nested repo, submodule), its HEAD rows may be stale; unlisted = git could not list the changes; either withholds complete=", false, "whereis", MapHeaderRead::No, {}, "whereis" },
    { "hits", "more hits=N: rows after this page; page on with offset=next_offset", true, "more", MapHeaderRead::No, {}, "whereis" },
    // lean-answers lane (crossref.h WhereisListing / the tip-date hoist): each rides only the answer that carries it.
    { "listing", "listing=defs|refs: only those kind= rows listed (defs: def and text); under defs <refs count=N next=> counts the kind=ref rows and next= lists them; the window counts listed rows; default: defs if it lists more defs than all, else if shorter; a def the parser does not model (define_method, setattr, assignment) is a counted ref", false, "whereis", MapHeaderRead::No, {}, "whereis" },
    { "head_date", "head_date=: a hit without tip= date= has tip= at=, date= this", false, "whereis", MapHeaderRead::No, {}, "whereis" },
    // the GREY ZONE of the same sweep: attributes the compact prose named in passing ("in/out, cx/ccx", "<g> groups") but never
    // DEFINED as name= — legendcoveragecheck's default rows hold the definitional predicate, so each gets its reading here.
    // affected: src/verbs_change.h runAffected
    { "changed", "changed=: the files/symbols argument as given", false, "affected", MapHeaderRead::No, {}, "affected" },
    // connect: src/mcpverbs.h packConnect
    { "terminals", "terminals=/groups=/edges=: task symbols resolved, connected groups (g), e edges printed", false, "connect", MapHeaderRead::No, {}, "connect" },
    // dead-code: src/verbs_quality.h — T13/fix1: confidence="high" removed (a claim the code did not
    // support); count= still needs its own reading now that the confidence row is gone.
    { "count", "count=N: candidates meeting evidence= (a floor)", false, "dead-code", MapHeaderRead::No, {}, "dead-code" },
    // doc-drift: src/docdrift.h
    { "drift", "drift=/dated=: anchors that no longer hold / anchors skipped as dated (unverifiable by date)", false, "doc-drift", MapHeaderRead::No, {}, "doc-drift" },
    // edit-check: src/editcheck.h
    { "callers", "callers=N: callers of sym= (the c rows' total; a floor)", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    // LIKELY TO CHANGE TOO (forgiven.h likelyPartners): rides only an --edit-check --task / MCP edit_check{task} answer
    { "likely", "likely=N: functions the for lens ranks for the task around sym= (likely to change too), one <lk n= p= why=> row each; likely_total= "
                "when more ranked (a floor); why=: call (call edge), hop2 (two hops via one neighbour), class, near (same file, 50 lines), text (body "
                "words), task (rank alone)",
      false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    // ensemble: src/ensemble.h
    { "families", "families=N: evidence families joined; ranked=N: symbols at least one fired on; window=: the git span the historical family read", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    // exercises: src/verbs_change.h runExercises
    { "of", "of=: the test file pattern given", false, "exercises", MapHeaderRead::No, {}, "exercises" },
    // external-surface: src/verbs_navigate.h
    { "names", "names=N: distinct external names (the x rows' total)", false, "external-surface", MapHeaderRead::No, {}, "external-surface" },
    // metrics: src/serialize.h (the metrics <s> row). cbo= is OUT-coupling (graph.h computeQMetrics: distinct resolved callees +
    // composed member types) and in= its in-coupling; they load as separate factors (arXiv 2609.20411), so the reading keeps them
    // apart and test/metriclegendcheck.sh (G) holds that no score sums them (lane metric-labels, 2026-11-26).
    { "cx", "s in= out= cx= ccx= loc= params= nest= cbo= lcom4= amp=: callers, callees, cyclomatic/cognitive complexity, lines, parameters, nesting depth, out-coupling (distinct in-repo targets; never summed with in=), class cohesion, callers + co-changed files", true, "s", MapHeaderRead::No, {}, "metrics" },
    // pr-context: src/prcontext.h
    { "files", "files=N: changed files in the diff (shown= of them listed)", false, "pr-context", MapHeaderRead::No, {}, "pr-context" },
    { "symbols", "file symbols=: indexed symbols in that changed file", true, "file", MapHeaderRead::No, {}, "pr-context" },
    { "count", "changed-symbols count= / tests count=: that section's full count (shown= of it listed)", true, "changed-symbols", MapHeaderRead::No, {}, "pr-context" },
    { "count", "tests count=: test files reaching this file (shown= of them listed)", true, "tests", MapHeaderRead::No, {}, "pr-context" },
    { "files", "impact files=: files holding the transitive callers (dependents=)", true, "impact", MapHeaderRead::No, {}, "pr-context" },
    { "deps", "impactf deps=: transitive callers in that file", true, "f", MapHeaderRead::No, {}, "pr-context" },
    // quality-delta: src/verbs_quality.h
    { "surface", "r surface=: the api-surface tier, new-symbol or contract-change", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    // test-gate: src/situ.h writeTestGateReport
    { "tests", "tests=/untested=: tests to run (t total) / impacted symbols no test reaches (u total)", false, "test-gate", MapHeaderRead::No, {}, "test-gate" },
    // uses: src/verbs_navigate.h
    { "count", "count=N: unhedged use-site rows (a floor)", false, "uses", MapHeaderRead::No, {}, "uses" },
    // B31 USES-UNARMED-DISCLOSE (src/countfloor.h usesRolesUnindexed), present-only
    { "unindexed_roles", "unindexed_roles=read,write,type: such sites go uncaptured for some or all users of this definition (its language, or the C users of a C-family header), so count= is a floor: every call, value, import and extends site, only the captured read, write and type ones; a zero is not a count of its uses (grep lists the text uses)", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "decl_scan", "decl_scan=capped: the scan for a lexical member declaration of this name (a field of a type whose language extracts no fields) stopped at its 16 MiB budget, so external=1 is unchecked past it (grep finds the declaration)", false, "uses", MapHeaderRead::No, {}, "uses" },
    // USES-FILEGROUP (src/usesgroup.h): the file-grouped rows, read exactly where an <f p=> group rides (a <u l=> row)
    { "l", "<f p=file><u role= l=line,.. in=>: one site per l= line, its in_id= is p::in", true, "u", MapHeaderRead::No, {}, "uses" },
    // XF-ALIAS-HOP (src/aliashop.h AliasReach): the sites written through an alias of of=, present-only
    { "via", "<u via=\"alias\" alias=A>: the site is written as the alias A, whose written target reaches of= (the head or a template argument, up to 4 alias hops); never a call edge; listed after the direct rows, counted in count= when that A is the one in scope at the site (its file, or a namespace or class enclosing it)", true, "u", MapHeaderRead::No, "alias", "uses" },
    { "hedge", "<u hedge=\"name\">: the alias site is matched by name only (no reaching alias encloses it, or a namesake does); listed last, in no count=", true, "u", MapHeaderRead::No, {}, "uses" },
    { "alias_hedged", "alias_hedged=N: N alias sites carry hedge=name (not in count= or via_alias=)", true, "uses", MapHeaderRead::No, {}, "uses" },
    { "alias_depth_capped", "alias_depth_capped=1: the alias walk stopped at 4 hops with an alias still to follow (via_alias= a floor)", true, "uses", MapHeaderRead::No, {}, "uses" },
    { "alias", "u alias=: the alias definition's name the site is written as (via=alias)", true, "u", MapHeaderRead::No, {}, "uses" },
    { "via_alias", "via_alias=N: N of the counted rows are written through an alias in scope (via=alias)", true, "uses", MapHeaderRead::No, {}, "uses" },
    // BX1 FIX 2 (verbs_navigate.h appendMacroUseSites; graphlegend.h kUsesViaMacroLegend), present-only
    { "via", "<u via=\"macro:NAME\">: the site invokes the function-like macro NAME, whose text (or a macro it invokes) uses of=; after the direct and alias rows, in count=", true, "u", MapHeaderRead::No, "macro:", "uses" },
    { "via_macro", "via_macro=N: N counted rows reach of= through a function-like macro (via=macro:NAME on each; the columnar form lists them last)", true, "uses", MapHeaderRead::No, {}, "uses" },
    // lane bx2-fix2-ceiling (callhierarchy.h macroCeiling): present only when the per-macro ceiling withheld a row.
    { "via_macro_capped", "via_macro_capped=N: N more rows reach of= via a macro, not listed (one per file per macro, at most 16 files; not in count=)", false, "uses", MapHeaderRead::No, {}, "uses" },
    // CALLER-RANGE (callerrange.h kUseEnclosingRangeLegend): the enclosing symbol's lines, on its first row of the page
    { "in_at", "<u in_at=L-E>: in_id='s name line to last line, on its first row of the page only; absent=unknown, never 0", true, "u", MapHeaderRead::No, {}, "uses" },
    { "via_macro_next", "via_macro_next=: lists the macro with most of them whole", false, "uses", MapHeaderRead::No, {}, "uses" },
    { "via_macro_capped", "via_macro_capped=N: N more rows reach of= via a macro, not listed (one per file per macro, at most 16 files; not in count=)", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "via_macro_next", "via_macro_next=: lists the macro with most of them whole", false, "callers", MapHeaderRead::No, {}, "callers" },
    { "alias_namesakes", "alias_namesakes=K: K definitions share a listed alias's name and reach none of of=; their sites are name-matched in too (a hedge)", true, "uses", MapHeaderRead::No, {}, "uses" },
    { "alias_sites_held", "alias_sites_held=N: N sites written through an alias of of= are not in the columnar rows (the XML form lists them, via=alias)", true, "uses", MapHeaderRead::No, {}, "uses" },
    { "alias_unread", "alias_unread=N: N alias declarations could not be read, so whether they reach of= is unknown (count= a floor)", true, "uses", MapHeaderRead::No, {}, "uses" },
    { "run", "test run=: the command that runs that test file (run_unknown=1: none derivable)", true, "test", MapHeaderRead::No, {}, "pr-context" },
    // …and the fixture states compactlegendcheck (UG) reaches: every XML flag of the universe, every instance.
    // hotspots: src/verbs_report.h (the <hotspots> root emit)
    { "files", "files=/ranked=: files in the window / those with both churn and complexity; ranked + unranked_no_churn + unranked_no_complexity = files", false, "hotspots", MapHeaderRead::No, {}, "hotspots" },   // also defines ranked=
    { "unranked_no_churn", "unranked_no_churn=/unranked_no_complexity=: files left out for no commit in window= / no measured complexity", false, "hotspots", MapHeaderRead::No, {}, "hotspots" },   // also defines unranked_no_complexity=
    // R14/Q1 + Q6 (2026-12-18): the sibling rankings and the absolute-bar count, present-only (test/legend_over_target.tsv).
    { "churn_rho", "churn_rho=/loc_rho=: Spearman rho of score= vs churn= alone / fn_loc= alone; near 1 = score restates it", false, "hotspots", MapHeaderRead::No, {}, "hotspots" },   // also defines loc_rho=
    { "ccx_bar", "ccx_bar=: the fixed bar over_bar= counts against", false, "hotspots", MapHeaderRead::No, {}, "hotspots" },
    { "fn_loc", "fn_loc=: lines of the functions ccx= sums (size)", true, {}, MapHeaderRead::No, {}, "hotspots" },
    { "churn_rk", "churn_rk=/loc_rk=: rank by churn= / fn_loc= alone (1 = most)", true, "f", MapHeaderRead::No, {}, "hotspots" },   // also defines loc_rk=
    { "over_bar", "over_bar=K: K functions at ccx_bar= or over", true, "f", MapHeaderRead::No, {}, "hotspots" },
    { "hr", "s by= r= hr=: a top-10 file of the by= sibling off this page; r= its rank there, hr= by score", true, "s", MapHeaderRead::No, {}, "hotspots" },   // also defines by= and r=
    // naming-consistency: src/namingconsistency.h
    { "why", "g why=insufficient-sample|no-clear-convention: which bar a style=UNAVAILABLE group missed", true, "g", MapHeaderRead::No, {}, "naming-consistency" },
    // quality-delta: src/verbs_quality.h (root)
    { "acked", "acked=N: findings suppressed by the ack ledger, listed as sa rows; never gating", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    // path: src/verbs_navigate.h (the no-path hint)
    { "hint", "hint=: what to try when no directed path exists (connect for a shared caller, uses/impact for non-call references)", false, "path", MapHeaderRead::No, {}, "path" },
    // connect: src/mcpverbs.h packConnect (terminal rows)
    { "defs", "t defs=N: N definitions the terminal's spelling matched (every def of a bare name; only the named owner's/file's for A::m, A.m, ns.fn, file:name; spellings that pick one def share a row and print the widest); all were searched (above 1, qualify to narrow)", true, "t", MapHeaderRead::No, {}, "connect" },
    // 0.6.6 D1: present-only — absent unless a many-definition terminal's pick tied with another equally-joining definition
    { "ambiguous_terminal", "ambiguous_terminal=: terminal names whose pick tied with another equally-joining definition (qualify file:name)", true, "connect", MapHeaderRead::No, {}, "connect" },
    { "narrowed", "narrowed=: the spelling as typed fits several definitions (refused as written); the test/fixture-path and bodyless ones dropped, the ONE source definition left answers by its own spelling", false, "connect", MapHeaderRead::No, {}, "connect" },
    // CONNECT-SOURCE-JOINT (src/mcpverbs.h kConnectTestJointLegend), present-only: only a test joins source terminals
    { "source_joint", "source_joint=none: all terminals are source and no source function joins the unconnected ones (test/fixture code is not walked); test_joint=/test_joint_p=: a test-class function the undirected search joins them through, test-only evidence, not a source caller", false, "connect", MapHeaderRead::No, {}, "connect" },   // also defines test_joint=, test_joint_p=
    // CONNECT-SOURCE-JOINT (b) (src/mcpverbs.h kConnectDeclinedJointLegend), present-only: a declined common caller is printed
    { "declined_joints", "declined_joints=N: no source fn has a call edge to every terminal; N (a floor: a declined call over 16 cands is not followed) reach every terminal by an edge or a DECLINED call; dj n= t= p= is one (first 3 by path), one e t= site= call= per terminal; e via=declined cands=K: that call is declined, K candidates (the terminal one); a hedge, never an edge, node or count", false, "connect", MapHeaderRead::No, {}, "connect" },   // also defines dj, e via=declined, e cands=
    // grep: src/verbs_grep.h (the enc row's def count)
    { "defs", "enc defs=N: the enclosing name has N defs, the row unions them (only above 1)", true, "enc", MapHeaderRead::No, {}, "grep" },
    // owners: src/verbs_report.h (the of= form)
    { "of", "of=/defs=: the symbol asked for and how many defs it resolved to; rows are the files holding them", false, "owners", MapHeaderRead::No, {}, "owners" },   // also defines defs=
    // doc-drift: src/docdrift.h
    { "filter", "filter=: the path filter this run was narrowed to; docs outside it were not checked", false, "doc-drift", MapHeaderRead::No, {}, "doc-drift" },
    // whereis: src/crossref.h (the exhaustiveness claim)
    { "complete", "complete=1: the scan read every ref AND this page lists every hit (of its listing=) (absent: one of the two is a floor)", false, "whereis", MapHeaderRead::No, {}, "whereis" },
    // plan-lint: src/planlint.h
    { "file", "file=/dialect=: the plan read and whether the PLAN dialect was detected (dialect=0: nothing to lint)", false, "plan-lint", MapHeaderRead::No, {}, "plan-lint" },   // also defines dialect=
    { "cards", "cards=/ledger=: card rows found / whether the doc carries a ledger (ledger_line= names its line)", false, "plan-lint", MapHeaderRead::No, {}, "plan-lint" },   // also defines ledger=
    { "git", "git=1: git was available, so the staleness read ran; stale_commits=N: a waiting card N commits behind HEAD is stale", false, "plan-lint", MapHeaderRead::No, {}, "plan-lint" },   // also defines stale_commits=
    { "gating", "gating=N: findings that fail the plan (exit 2); the rest are advisory", false, "plan-lint", MapHeaderRead::No, {}, "plan-lint" },
    // field-affinity: src/fieldaffinity.h (the named-struct form)
    { "sym", "sym=: the struct asked for; only its own fields and pairs are reported", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    // layout: src/layout.h (the modeled definition row)
    { "size", "def size=/align=/tail_pad=: computed bytes, alignment, trailing padding (modeled=1 only)", true, "def", MapHeaderRead::No, {}, "layout" },   // also defines align= tail_pad=

    // ── round 2 of the fix (rv-r1-L1-2): the verbs and states the first roster did not reach — doctor, quality-panel,
    //    naming-calibration, dmm, comment-coherence, help-task facts.
    // doctor: src/verbs_doctor.h runDoctor / doctorIndexCacheRow / doctorGitConfigTrustAttrs / doctorLayoutCheck / doctorAgentRows
    { "n", "n=: the check's name (binary-path, grammars, cache-dir, git, tree-sitter, index-cache, layout ...)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "agent", "agent=: the agent named by the agent flag; its live-integration c rows follow the built-in checks", false, "doctor", MapHeaderRead::No, {}, "doctor" },
    { "copied", "copied=1: the PATH binary is a byte-identical copy of this one, an ok copied install", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "loaded", "loaded=/expected=: grammars whose tags query compiled / grammars compiled in; a shortfall fails the row", true, "c", MapHeaderRead::No, {}, "doctor" },   // also defines expected=
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    // Only an opt-in-grammar build prints optional= (lang.h kOptionalGrammarsDoctorAttr), so only it carries the row: a default
    // build's legend stays byte-identical.
    { "optional", "optional=: opt-in grammars this build compiled in, counted in expected=; a default build has none", true, "c", MapHeaderRead::No, {}, "doctor" },
#endif
    { "dir", "dir=: the per-user cache directory scanned (RIPWIRE_CACHE_DIR, TMPDIR, XDG_CACHE_HOME, then platform temp); unwritable fails the row", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "dir_source", "dir_source=: the cache directory source (override, tmpdir, xdg or fallback)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "cap_bytes", "cap_bytes=N: the cache eviction budget in bytes", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "cap_age_days", "cap_age_days=N: the cache eviction age limit in whole days", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "cap_blobs", "cap_blobs=N: the cache eviction budget in blobs", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "blobs", "blobs=N: ripwire cache blobs in dir=; the scan stops at 4096 (blobs_floor=1 then)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "blobs_floor", "blobs_floor=1: the 4096-blob scan cap fired; blobs= and bytes= are FLOORS, not totals", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "bytes", "bytes=N: total size in bytes of the blobs counted (short when truncated=1)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "many", "many=1: more than 50 blobs; an eviction-sanity flag, informational, never fails the row", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "truncated", "truncated=1: cache-dir, blob scan cut (cap or I/O error); tracked-binaries, scan SKIPPED, stale=0 unmeasured", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "locks", "locks=N: advisory edit-lock files under locks/; unheld ones over a day old are swept on a cache write", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "volatile", "volatile=: this row's attributes that read LIVE machine state; a determinism diff strips them, never the row", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "git", "git=0|1: git runs from PATH; 0 fails the row (churn verbs need it)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "repo", "repo=0|1: the root is inside a git work tree; 0 is a diagnosis, not a failure", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "history", "history=0|1: the repo has at least one commit; head= prints only when it does", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "head", "head=: HEAD's short sha (9 hex, the at= width)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "shallow", "shallow=1: a depth-limited clone; every churn number counts only the commits present", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "core_abi", "core_abi=/cpp_grammar_abi=: tree-sitter core language ABI / the C++ grammar's ABI; informational", true, "c", MapHeaderRead::No, {}, "doctor" },   // also defines cpp_grammar_abi=
    { "languages", "languages=N: distinct compiled-in grammars (the grammars row's expected=)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "tracked", "tracked=N: git ls-files count, printed even when truncated=1 (over 20000 files skips the scan)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "binaries", "binaries=N: tracked paths that sniff as binary content", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "non_git", "non_git=1: no git history to compare; the row passes unscanned", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "stale", "stale=N: tracked binaries committed before a same-dir same-stem source changed; any fails the row", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "p0", "p0=/src0=: one stale binary and its newer source (pairs p0..p7 at most; more= counts the rest)", true, "c", MapHeaderRead::No, {}, "doctor" },   // also defines src0=
    { "more", "more=N: stale pairs past the 8 printed; all still counted in stale=", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "cache_version", "cache_version=/parser_ver_lean=/parser_ver_rich=/artifact_arch=: index identity; reuse needs all four", true, "c", MapHeaderRead::No, {}, "doctor" },   // also defines parser_ver_lean= parser_ver_rich= artifact_arch=
    { "rich_verbs", "rich_verbs=: the verbs that consume the rich artifact (rich=); every other verb reads the lean one", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "source", "source=: auto (per-root blob), cache-flag (named by the cache flag) or disabled (no-cache: nothing read)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "lean_path", "lean_path=/rich_path=: the artifact files checked; one path when the cache flag named it", true, "c", MapHeaderRead::No, {}, "doctor" },   // also defines rich_path=
    { "lean", "lean=/rich=: can THIS binary open that artifact (ok, absent, parser-version ...); format, never freshness", true, "c", MapHeaderRead::No, {}, "doctor" },   // also defines rich=
    { "fsmonitor", "fsmonitor=: the checkout's core.fsmonitor at startup: unset, builtin, off, or hook (a command git runs)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "neutralised", "neutralised=1: a hook fsmonitor was overridden to false for this run; 0 when none was needed", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "filter_drivers", "filter_drivers=N: filter drivers the repository's own config defines; filter_scope= local|all, filter_pinned= 1 (run with an empty command) or refused", true, "c", MapHeaderRead::No, {}, "doctor" },   // also defines filter_scope= filter_pinned=
    { "state", "state=: layout records agree, disagree (mixed binary: rebuild clean-first), not-checked or no-records", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "checked", "checked=1: the cross-unit layout comparison ran; 0 = under two comparable records", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "units", "units=N: translation units that registered a layout record", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "types", "types=N: layout types recorded (only those registered in src/model.h); omitted on state=disagree", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "type", "type=: the first layout type whose two records differ (state=disagree)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "unit0", "unit0=/unit1=/present0=/present1=/size0=/size1=/align0=/align1=: the two disagreeing records' values", true, "c", MapHeaderRead::No, {}, "doctor" },   // also defines unit1= present0= present1= size0= size1= align0= align1=
    // quality-panel: src/qualitypanel.h writePanelReport (+ kPanelLegend)
    { "preset", "preset=: strict (5 stable families, cut 2), default (6, cut 2), lenient (6, cut 1); selects, never weights", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "families", "families=6: evidence families: structural lexical confusion historical colocation state", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "enabled", "enabled=/enabled_n=: the families this preset COUNTS, and how many", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },   // also defines enabled_n=
    { "cut", "cut=N: distinct enabled families that must fire for a row to rank", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "cut_reachable", "cut_reachable=0: cut= exceeds the evaluable families (of=); a corpus fact, never a clean bill of health", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "eligible", "eligible=N: functions/methods with a body; ranked= + below_cut= + no_family= = eligible=, always", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "ranked", "ranked=N: rows that met the cut (total=); only shown= print, page with offset=", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "below_cut", "below_cut=N: fired at least one enabled family, but fewer than cut=", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "no_family", "no_family=N: no enabled family fired; unavailable= families were never measured", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "bar_ccx", "bar_ccx=/bar_loc=/bar_nest=/bar_params=: absolute bars: cognitive complexity, lines, nesting, params", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },   // also defines bar_loc= bar_nest= bar_params=
    { "rcut", "rcut=/rmeasured=: readability decile width (rrank= under it fires) / functions measured", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },   // also defines rmeasured=
    { "hcut", "hcut=/hranked=: file churn decile width / files with an in-window commit (hranked=0 voids historical)", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },   // also defines hranked=
    { "window", "window=: the git churn window hrank= and churn= are counted over (RELATIVE to this corpus)", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "ccut", "ccut=/cranked=: colocation decile width / functions reading any outside definition (0 voids it)", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },   // also defines cranked=
    { "cfiles", "cfiles=/cscope=: files the confusion atom rules read / eligible symbols in them", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },   // also defines cscope=
    { "lscope", "lscope=N: symbols the lexical naming rules read", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "sfiles", "sfiles=/sscope=: files the state lens reads / symbols in them", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },   // also defines sscope=
    { "cells", "cells=N: non-local mutable cells the state lens found", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "tested_scope", "tested_scope=N: symbols an indexed test reaches; at 0 no row can carry join=deep+untested", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "deep_untested", "deep_untested=N: rows carrying join=deep+untested across the WHOLE set, not just this page", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "unavailable", "unavailable=: families NOT evaluated at all; absence from fired= is not evidence of health", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "unavailable_why", "unavailable_why=: one reason per unavailable= family", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "unreadable_files", "unreadable_files=N: files readability could not read; rrank= is a floor", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "state_floor", "state_floor=1: the state lens hit its budget; state evidence is a FLOOR", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },
    { "findings_capped", "findings_capped=1/floor_rules=: rules that spent their per-rule budget; those families are FLOORS", false, "quality_panel", MapHeaderRead::No, {}, "quality-panel" },   // also defines floor_rules=
    { "uncounted", "uncounted=: families that fired on this row but this preset does not count", true, "s", MapHeaderRead::No, {}, "quality-panel" },
    { "unavail", "unavail=: families not measurable here (the root's unavailable=); of= already excludes them", true, "s", MapHeaderRead::No, {}, "quality-panel" },
    { "f", "e f=: the fired family this evidence row belongs to", true, "e", MapHeaderRead::No, {}, "quality-panel" },
    { "counted", "counted=1: this preset counts the family toward fam=; 0 = fired, not counted", true, "e", MapHeaderRead::No, {}, "quality-panel" },
    { "why", "why=: the measurements that crossed (rule*N fired N times; hrank=/churn= are the file's, inherited)", true, "e", MapHeaderRead::No, {}, "quality-panel" },
    // naming-calibration: src/renamemine.h writeNamingCalibrationReport (+ kNamingCalibrationLegend)
    { "probed", "probed=0: no history to mine, nothing scored (r= says why); 1 = the git walk ran", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "r", "r=: why probed=0: not-a-git-repo, partial-clone (blobless clone, no patches) or probe-failed", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "pairs", "pairs=N: labelled rename pairs that survived the join, the SAMPLE SIZE; a small one means nothing", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "candidates", "candidates=N: raw substitutions mined from the patch stream before the join; FLOOR when truncated=1", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "commits", "commits=N: non-merge commits walked (the walk stops at 40000)", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "hunks", "hunks=N: diff hunks with content on both sides", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "wide_hunks", "wide_hunks=N: hunks DROPPED for exceeding the 24-line per-side pairing cap; never mined", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "drop_old_alive", "drop_old_alive=N: candidates dropped: the old spelling is still an indexed name", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "drop_new_absent", "drop_new_absent=N: candidates dropped: the new spelling is no eligible indexed symbol at HEAD", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "drop_ambiguous", "drop_ambiguous=N: candidates dropped: a name on both sides of several (split, rework, revert)", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "drop_old_skipped", "drop_old_skipped=N: candidates dropped: the lens skips the old spelling, no rule could fire", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "truncated", "truncated=1: a git walk bound was hit; candidates= is a FLOOR", false, "naming-calibration", MapHeaderRead::No, {}, "naming-calibration" },
    { "scope", "scope=group-rule: the rule judges co-visible names, which one pair cannot evidence; unscored, not 0/0", true, "r", MapHeaderRead::No, {}, "naming-calibration" },
    { "o", "o=/n=: one labelled pair's old (abandoned) and new (chosen) spelling", true, "p", MapHeaderRead::No, {}, "naming-calibration" },   // also defines n= on p
    { "sup", "sup=N: distinct hunks that showed this substitution", true, "p", MapHeaderRead::No, {}, "naming-calibration" },
    { "at", "p at=: path:line of the symbol the pair joined to, not a commit (the root at= is)", true, "p", MapHeaderRead::No, {}, "naming-calibration" },
    { "old_fires", "old_fires=: rules that fired on the old spelling; absent when none", true, "p", MapHeaderRead::No, {}, "naming-calibration" },
    { "new_fires", "new_fires=: rules that fired on the new spelling; absent when none", true, "p", MapHeaderRead::No, {}, "naming-calibration" },
    // dmm: src/dmm.h writeDmmReport (+ kDmmLegend)
    { "available", "available=0: no score at all (dmm=UNAVAILABLE, reason= says why); never read as 1.000 or 0.000", false, "dmm", MapHeaderRead::No, {}, "dmm" },
    { "combine", "combine=pooled: root dmm= is summed good over summed good+bad of the 3 properties (ripwire's own)", false, "dmm", MapHeaderRead::No, {}, "dmm" },
    { "low_loc", "low_loc=/low_cx=/low_params=: a unit is LOW risk at or under these lines / cyclomatic / params", false, "dmm", MapHeaderRead::No, {}, "dmm" },   // also defines low_cx= low_params=
    { "base_units", "base_units=/base_volume=/target_units=/target_volume=: units with a body and their line span per side", false, "dmm", MapHeaderRead::No, {}, "dmm" },   // also defines base_volume= target_units= target_volume=
    { "reason", "reason=: why no score (no unit's size, complexity or params moved; a tree failed to parse ...)", false, "dmm", MapHeaderRead::No, {}, "dmm" },
    // comment-coherence: src/commentcoherence.h (the comment_coherence root and fn row emit)
    { "documented", "documented=N: functions with a doc comment, measured (the rows); a FLOOR when unreadable_files= shows", false, "comment_coherence", MapHeaderRead::No, {}, "comment-coherence" },
    { "no_comment", "no_comment=N: eligible symbols with no measurable comment; UNAVAILABLE, never scored as zero", false, "comment_coherence", MapHeaderRead::No, {}, "comment-coherence" },
    { "unreadable_files", "unreadable_files=N: indexed files this pass could not read; their functions are absent", false, "comment_coherence", MapHeaderRead::No, {}, "comment-coherence" },
    { "decorator_cut", "decorator_cut=N: functions whose attribute run passed the scan limit; doc not looked for, in no count", false, "comment_coherence", MapHeaderRead::No, {}, "comment-coherence" },
    { "words", "words=/restate=: comment word count (c_coeff= denominator, stopwords kept) / words matching a name word", true, "fn", MapHeaderRead::No, {}, "comment-coherence" },   // also defines restate=
    { "c_terms", "c_terms=/i_terms=/shared=: comment term set / identifiers the body uses / overlap; cic= shared over union", true, "fn", MapHeaderRead::No, {}, "comment-coherence" },   // also defines i_terms= shared=
    // help-task: src/main.cpp runHelpTask (+ src/taskroute.h classifyRoutes)
    { "git", "git=/dirty=: the root is a git repo / its tree differs from HEAD (the stamp's +dirty)", true, "facts", MapHeaderRead::No, {}, "help-task" },   // also defines dirty=
    { "trace", "trace=1: the task text has a stack/sanitizer trace shape; it routes to from-trace", true, "facts", MapHeaderRead::No, {}, "help-task" },
    { "resolved_symbols", "resolved_symbols=N: indexed names the task NAMES; a bare short/common word needs backticks or F()", true, "facts", MapHeaderRead::No, {}, "help-task" },
    { "reason", "task-route reason=system-event: an abstain on a harness report, not a task (any other abstain carries next=)", false, "task-route", MapHeaderRead::No, {}, "help-task" },
    // doctor purpose line (compactlegend.h:179) spells c name= but the emitter writes n= (verbs_doctor.h row lambda, doctorAgentRows); the n row above defines it; consider fixing the purpose to c n= ok=.
    // doctor truncated= means two different things on two c rows (cache-dir: scan cut, bytes/blobs short; tracked-binaries: scan skipped, stale=0 unmeasured); one KEY-qualified row carries both.
    // doctor p0=/src0= are numbered: tracked-binaries emits p0..p7/src0..src7 (kShown=8); only p0/src0 get a reading, so p1..p7/src1..src7 stay undefined if a gate reads every name (needs 14 more rows or a prefix rule).
    // doctor conditional rows not in today's output (present-only): agent (root, agent flag), copied, blobs_floor, shallow, p0, more, type, unit0 group; the agent rows append check-specific attrs from codexdoctor::Check.attrs, not audited here.
    // quality-panel conditional rows not in today's output: unavailable, unavailable_why (split: not provably always co-emitted), unreadable_files, state_floor, findings_capped+floor_rules, s uncounted, s unavail.
    // naming-calibration: p at= is a path:line, NOT the commit stamp; the existing tool-wide at=: commit+dirty+shallow term also fires on these answers, so the p at row disambiguates. Conditional: r (probed=0 root), truncated, new_fires.
    // naming-calibration root r= and r row element share a name; the r row is onTag naming-calibration so it only fires on the probed=0 root.
    // dmm error path (bad/no ref) emits only available=0 dmm=UNAVAILABLE reason= at=; base_units/low_loc groups are Ok-path only, where each is always co-emitted.
    // help-task purpose says status=recommend|abstain but the emitter also writes ambiguous (confidence=low); outside this gap list.
    // comment-coherence: c_coeff= is spelled only in the purpose, which does not say HIGH c_coeff is BAD (restates the name); outside this gap list.
    // quality-delta rows (src/verbs_quality.h): the row facets the purpose line does not spell, present-only.
    { "sev", "r sev=minor: a small numeric delta, counted in minor=, never gating (absent: major)", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "ceiling", "r ceiling=: the new-function ceiling (4x bar=, not test code) a NEW row reached; it gates", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "origin", "r origin=new-symbol: a finding on NEW code; moved: its body left another name or file, never gating (absent: preexisting-worse)", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "churn", "r churn=self|ambient|unknown: the edit modifies lines committed inside the churn window (self) or only adds/touches older ones (ambient); unknown: the blame failed (unread_history=); informational", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "idiom", "r idiom=: the recognized clone-body shape of a duplication row", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "facet", "r facet=failure-default: an error-masking row whose growth includes a read/parse/spawn failure returned as an empty success; it never gates by itself. On a placeholder row: debug-leftover (its growth includes an added debug print). On a coupling row: new-cycle or coupling-change (both report-only)", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    // QD-COUPLING (#845): the coupling row's tail (quality.h Regression::attrs, qcoupling.h CouplingFinding::attrs)
    // CLONE-ROW-AT: one at= name, two row kinds: a clone row's member locations and a coupling row's unit (one reading defines both)
    { "at", "r at=class|file|dir: what a coupling-change row counts over: types (proven calls), files, or directories (the arch verb); on a clone row, each member's file:line in members=/sym= order", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "cbo", "r cbo=/rfc=: at=class: the coupled types as one set (C&K CBO) / its methods plus the methods they call (RFC), baseline..now", true, "r", MapHeaderRead::No, {}, "quality-delta" },   // also defines rfc=
    { "ca", "r ca=/ce=: a coupling row's afferent (what depends on it) / efferent (what it depends on) count, baseline..now", true, "r", MapHeaderRead::No, {}, "quality-delta" },   // also defines ce=
    { "i", "r i=/a=/d=: instability Ce/(Ca+Ce), abstractness, distance |A+I-1|, baseline..now (a= d= at=dir only)", true, "r", MapHeaderRead::No, {}, "quality-delta" },   // also defines a= d=
    { "cand", "r cand=1: Ca or Ce moved by 3 or more", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "cycle", "r cycle=: a new-cycle row's files (4, then +N); joined= the files the change put in an existing cycle; merged=N cycles it joined into one", true, "r", MapHeaderRead::No, {}, "quality-delta" },   // also defines joined= merged=
    { "scope", "r scope=test: a new cycle whose new files are all test code", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "monster", "r monster=1: over 5x the ccx bar and grew by now-was (10+): major at any %; put the new branch in a helper", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "similar", "r similar=N: the params list is new or grew and holds N>=3 adjacent same-typed params (C/C++); a swapped call compiles; pass a named struct; never gates", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "rule", "r rule=: a perf-shape row's shape (a hint, never gates): deprecated-call = the symbol calls more in-repo names marked deprecated than at the baseline (why= lists them; matched by name, a floor)", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "why", "r why=: a perf-shape row's deprecated names called now, a tangle row's risen inputs, a minor clone row's differing operands, shrunk member or thin-forwarder family, an unhandled-arm row's values with no outcome (add the arm or a default), a count-drift row's count against what its list or the tree's name array holds, a silent-cap row's limit", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    // fix= rides on complexity rows WITHOUT why= (repeateddecision.h), so a row of its own: under the why row a complexity-only
    // answer emitted fix= with no definition (legendcoveragecheck G, quality-delta-refs-default | r@fix).
    { "fix", "r fix=: the shape the row calls for, with its lines (name the decision once / name the loop once: one condition or loop body repeated); report-only", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    // DONE-VERDICT (src/verbs_quality.h emitQdDoneVerdictRow): the working-tree answer's first row, present-only.
    { "v", "verdict v=: is the change done. block: gating= rows gate; fix first= (kind p:line) or say why it stays, re-run only after editing a gating symbol, then report what still gates. warn: flagged callers, unchecked contracts or tests reach it, or the answer is partial. pass: done as far as the call graph sees (counts are floors)", true, "verdict", MapHeaderRead::No, {}, "quality-delta" },   // also defines gating= first= on <verdict>
    { "contract_changes", "verdict contract_changes=/broken_callers=: changed public signatures checked / their 1-hop callers flagged incompatible (edit-check's arity test)", true, "verdict", MapHeaderRead::No, {}, "quality-delta" },   // also defines broken_callers=
    { "contract_unchecked", "verdict contract_unchecked=N: changed public signatures the row did not check (past the first 8, or no single definition); never pass", true, "verdict", MapHeaderRead::No, {}, "quality-delta" },
    { "untested", "verdict tests=/untested=: test files (shell gates included) reaching the change / impacted symbols no test reaches (test-gate's t/u rows); untested= never decides v=", true, "verdict", MapHeaderRead::No, {}, "quality-delta" },   // also defines tests=
    { "locals", "r locals=: a tangle row's steering locals (set in one step, read by a branch 10+ statements later)", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "ratchet", "r ratchet=TAG: a tangle row above its best since TAG (an input rose over its minimum); why= adds best since TAG", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "n", "improved n= more=: what this change made better, never a row or gating; i kind= sym= was= now= p=: over the kind's bar at baseline, lower now", true, "improved", MapHeaderRead::No, {}, "quality-delta" },
    { "new_fns", "namesakes new_fns= n= expected= banded= pool= more=: new functions named after one in an untouched file, never a row or gating; expected= sums chance= (size-matched)", true, "namesakes", MapHeaderRead::No, {}, "quality-delta" },
    { "callee_sim", "nn p= n= of= of_p= sim= arity= callee_sim= chance= chance_n=: new fn, its namesake; name and callee Jaccard; chance= its size band's base rate over chance_n=", true, "nn", MapHeaderRead::No, {}, "quality-delta" },
    { "judged", "asserts judged= strong= weak= mock_only= trivial= none= base_below= base_n= more=: new/rewritten tests by strongest assertion, never a row or gating; base_below= untouched tests' share below strong", true, "asserts", MapHeaderRead::No, {}, "quality-delta" },
    { "grade", "ta p= n= grade= via= changed=: a judged test below strong; via= the assertion that set grade=; changed=1 an existing test", true, "ta", MapHeaderRead::No, {}, "quality-delta" },
    // DEP-DELTA (src/qddepdelta.h depsXml): present only when the diff changed a manifest's dependencies
    { "n", "deps n= more= unread=: the diff's manifest dependency changes, never a row or gating (unread=: manifests not read, a floor); dep change=add|remove|downgrade (the range's floor fell)|loosen (floor dropped, or ceiling rose) pkg= was= now= p= table=, in_tree= this tree's package of that name, declared_in= another manifest declaring it; upgrades, tightenings and in-tree deps print nothing", true, "deps", MapHeaderRead::No, {}, "quality-delta" },
    { "defect", "r defect=: a defect-shape row's shape: format-arity (gates, any origin) or npos-wrap / unsigned-wrap (gate in a changed function) or utf8-cut / dedup-first / vacuous-assert / unchecked-status / unhandled-arm / zero-evidence / count-drift / borrowed-verdict / silent-cap / npos-stored / status-unread (always sev=minor)", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "call", "r call=: the call an unchecked-status row drops the status of; its p= is that site's line. Fix: check it (check=True) or (void) it with a reason", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    // --expand's bundle (src/main.cpp runDefaultMap): the ride-along note and the map it carries inside the <ctx>.
    { "note", "note=: the ranked map rides along with the payload; top-k=0 serves the payload alone", false, "ctx", MapHeaderRead::No, {}, "expand" },
    { "pr_iters", "r root= pr_iters=: the ride-along map; root= its p= base, pr_iters= PageRank iterations", true, "r", MapHeaderRead::No, {}, "expand" },   // also defines root= on <r>
    // handoff: src/handoff.h (the packet root, the heuristic block, its rows)
    { "branch", "branch=/subject=: the checked out branch and HEAD commit subject; gitok=0: the git diff probe failed, changed counts are floors", false, "handoff", MapHeaderRead::No, {}, "handoff" },   // also defines subject= gitok=
    { "cochange_window", "cochange_window=/cochange_commits=: the git window the cochange rows were mined in and the commits it held (0: could not look)", true, "heuristic", MapHeaderRead::No, {}, "handoff" },   // also defines cochange_commits=
    { "deg", "cochange deg=: how often that file is edited with the changed ones (co-change degree)", true, "cochange", MapHeaderRead::No, {}, "handoff" },
    { "s", "doc s=: lexical score of that plan/design doc for the branch+subject query", true, "doc", MapHeaderRead::No, {}, "handoff" },
    { "syms_total", "syms_total=: symbols that changed file defines; syms_capped=1: its symbol list was cut to that many", true, "f", MapHeaderRead::No, {}, "handoff" },
    { "run", "t run=: the command that runs that test (run_unknown=1: none derivable)", true, "t", MapHeaderRead::No, {}, "handoff" },
    // graph-query: src/verbs_navigate.h (the <query> root)
    { "expr", "expr=: the expression as given; count=: symbols it matched (rows page by shown=/total=)", false, "query", MapHeaderRead::No, {}, "graph-query" },   // also defines count=
    // #1027: the row metrics (verbs_navigate.h graphQueryRowMetrics), each only when a filter tested it; cx=/ccx= on fn/method rows only
    { "in", "s in=: callers (fanin() queries)", true, "s", MapHeaderRead::No, {}, "graph-query" },
    { "cx", "s cx=: cyclomatic complexity (fn/method)", true, "s", MapHeaderRead::No, {}, "graph-query" },
    { "ccx", "s ccx=: cognitive complexity (fn/method)", true, "s", MapHeaderRead::No, {}, "graph-query" },
    // match: src/verbs_lint.h
    { "auto_captured", "auto_captured=1: the query bound no @capture, so @m was appended to its single top-level pattern", false, "match", MapHeaderRead::No, {}, "match" },
    { "of_files", "of_files=: indexed files in all (eligible_files= of them are in the query's languages)", false, "match", MapHeaderRead::No, {}, "match" },
    // #157 (CodeRabbit on #331): the present-only nest_refused= on the <match>, <pattern> and <lint> roots. The
    // header-only row in kCompactCompletenessTerms reads the MAP header alone, and the verbs' own full-legend
    // clauses are prose the compact dialect strips, so without these a default answer carried the count unread.
    { "nest_refused", "nest_refused=K: K corpus files a pre-parse nesting guard refused; never walked, not in eligible_files= (the skipped verb names them)", false, "match", MapHeaderRead::No, {}, "match" },
    { "nest_refused", "nest_refused=K: K corpus files a pre-parse nesting guard refused; never walked, in neither eligible_files= nor skipped_files=", false, "pattern", MapHeaderRead::No, {}, "pattern" },
    { "nest_refused", "nest_refused=K: K corpus files a pre-parse nesting guard refused, corpus-wide (not narrowed to a language any rule here declares); no rule walked them (the skipped verb names them)", false, "lint", MapHeaderRead::No, {}, "lint" },
    // knob-honesty-068: the present-only findings_next= on a floored <lint> root (its full clause is prose this dialect strips)
    { "findings_next", "findings_next=: the call counting the floored rules' rest (count_capped=1 rules only, 10x per-rule budget)", false, "lint", MapHeaderRead::No, {}, "lint" },
    // verify: src/verbs_navigate.h (the verify root)
    { "claim", "claim=/shape=: the claim as given and its shape; from_defs=/to_defs=: defs each name resolved to", false, "verify", MapHeaderRead::No, {}, "verify" },   // also defines shape= from_defs= to_defs=
    { "hops", "hops=N: call edges on the witness path (a confirmed reach claim only)", false, "verify", MapHeaderRead::No, {}, "verify" },
    // map-diff: the map's <f layer=> (same reading as the signature bundles)
    { "layer", "layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none", true, "f", MapHeaderRead::No, {}, "map-diff" },
    // ── the same, for the verbs outside legendcoveragecheck's original roster (its DEFAULT_ONLY rows): the expand servings,
    // slice, flags, doctor, the partition envelope, from-trace, batch, the signature bundles, the lint catalog, skipped,
    // nonlocal-state, field-affinity. The LATENT rows define cut/cap attributes those verbs emit only past a ceiling.
    // expand (bundle serving): src/main.cpp (chooseExpandServe, the exact-name top-k default insert) + src/serialize.h (inc= emit)
    { "mode", "mode=/reason=: bundle served, not the whole file; reason= gives both byte counts or the cause; explicit top-k opts out", false, "ctx", MapHeaderRead::No, {}, "expand" },   // also defines reason=
    { "topk_default", "topk_default=0: an exact name was expanded, so the ranked map was dropped; pass top-k=N to get it back", false, "ctx", MapHeaderRead::No, {}, "expand" },
    // expand-lean-k64: a multi-definition name whose definitions were ALL served drops the map too (map_next=), and a cut one names what it did not serve
    { "map_next", "map_next=: the shell call printing the map this answer omits", false, "ctx", MapHeaderRead::No, {}, "expand" },
    { "unserved_total", "unserved_total=N: N requested definitions have no body here (budget or unreadable); unserved_next= serves the first unserved_listed= of them (all when absent); a larger pack-budget-bytes serves the rest", false, "ctx", MapHeaderRead::No, {}, "expand" },   // also defines unserved_next= unserved_listed=
    { "inc_total", "inc_total=N: the file's true include/import count; inc= lists the first 24, inc_capped=1 when cut", true, "b", MapHeaderRead::No, {}, "expand" },
    // EXPAND-WINDOW (src/expandwindow.h, serialize.h windowBodyInPlace, main.cpp expandWindowFullNext): a long one-definition body's window
    { "win", "<b win=K/T truncated=1 next=>: a long body windowed, K of its T lines shown (lines 1-40, then branch/loop/return/throw lines and nested definition heads, up to 80, shallowest first, the last always kept); each gap is one '... lines A-B elided' line (A-B within the def); next= prints lines 41-T as a slice, paged like any slice", true, "b", MapHeaderRead::No, {}, "expand" },
    { "full_next", "full_next=: a body here is windowed (b win=); this call prints every body whole", false, "ctx", MapHeaderRead::No, {}, "expand" },
    // expand (whole-file serving): src/main.cpp chooseExpandServe (fileOpen) + the topk_default insert
    { "mode", "mode=/reason=: whole-file won, the file text cost fewer bytes than the bundle; reason= gives both sizes", false, "ctx", MapHeaderRead::No, {}, "expand-file" },   // also defines reason=
    { "topk_default", "topk_default=0: an exact name was expanded, so the ranked map was dropped; pass top-k=N to get it back", false, "ctx", MapHeaderRead::No, {}, "expand-file" },
    { "map_next", "map_next=: the shell call printing the map this answer omits", false, "ctx", MapHeaderRead::No, {}, "expand-file" },
    { "sc", "<s n= sc= l=/> per scoped symbol; full id = p::sc::n", true, "s", MapHeaderRead::No, {}, "expand-file" },   // LEGEND-PRESENT-ALL
    // slice: src/slice.h (the <slice> root emit, kSliceCountsAttrXml)
    { "sym", "sym=/lang=: the sliced definition's name and language; p= is its file:line", false, "slice", MapHeaderRead::No, {}, "slice" },   // also defines lang=
    { "vars", "vars=N: sliceable local bindings in the definition, one v row each; name one to slice it", false, "slice", MapHeaderRead::No, {}, "slice" },
    { "order", "order=defuse: seed s rows (no v=) ranked among these rows by def-use coverage (distinct local names on the line) desc, then line; not source order, not a whole-function ranking (measured at chance — docs/EVALS.md) — flow s rows (v=) keep their (d=,l=,v=) order", false, "slice", MapHeaderRead::No, {}, "slice" },   // slice.h sliceDefUseRowOrder
    { "counts", "counts=as-classified: defs=/uses=/vars=/steps= count what the name classifier rowed; neither floors nor totals", false, "slice", MapHeaderRead::No, {}, "slice" },
    // flags: src/darkflags.h (the <flags> root emit)
    { "gates", "gates=/dark_gates=: gate rows (never cut) / those whose default keeps the guarded code out of the build", false, "flags", MapHeaderRead::No, {}, "flags" },   // also defines dark_gates=
    { "compile", "compile=/cmake=/env=: gates by kind: ifndef/define header gate, CMake option(), getenv read", false, "flags", MapHeaderRead::No, {}, "flags" },   // also defines cmake= env=
    { "files", "files=N: files this verb scanned for gates (source + CMakeLists), wider than the map's corpus", false, "flags", MapHeaderRead::No, {}, "flags" },
    // doctor: src/verbs_doctor.h runDoctor (+ doctorBinaryPathVerdictAttr, doctorNotOnPathHint)
    { "checks", "checks=/passed=: checks run / how many passed; exit 1 when passed= is below checks=", false, "doctor", MapHeaderRead::No, {}, "doctor" },   // also defines passed=
    { "built_from", "built_from=: the commit this binary was built from; at= is the tree HEAD now, a mismatch is normal", false, "doctor", MapHeaderRead::No, {}, "doctor" },
    { "self", "self=/which=: this binary's path and the one which ripwire finds on PATH; which_version= is the version line that one prints when they differ", true, "c", MapHeaderRead::No, {}, "doctor" },   // also defines which= which_version=
    { "on_path", "on_path=0|1: whether a ripwire is on PATH; 0 fails the row and hint= carries the export line", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "same_file", "same_file=1: the PATH copy is this very file (same device and inode)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "same_bytes", "same_bytes=1: a different file with identical content, a copied install (ok); 0 fails the row; unknown: a file was unreadable; the row fails unverified (hint= names it)", true, "c", MapHeaderRead::No, {}, "doctor" },
    { "self_mtime", "self_mtime=/self_size=/which_mtime=/which_size=: epoch mtime and byte size of each binary", true, "c", MapHeaderRead::No, {}, "doctor" },   // also defines self_size= which_mtime= which_size=
    { "hint", "hint=: the row's verdict and fix in plain text (which binary is stale, what to run)", true, "c", MapHeaderRead::No, {}, "doctor" },
    // pack-task partition=N: src/partition.h (partitionSummaryAttrs, the <bundle> header) + src/packtask.h (the inner ctx root)
    { "partitions", "partitions=/requested=: partitions carved / asked for", false, "ctx-partitions", MapHeaderRead::No, {}, "pack-task" },   // also defines requested=
    { "modules", "modules=/split=: call-graph groups found / cuts forced to split one", false, "ctx-partitions", MapHeaderRead::No, {}, "pack-task" },   // also defines split=
    { "core_symbols", "core_symbols=/surface=: ids in the shared core / core plus the assignable remainder", false, "ctx-partitions", MapHeaderRead::No, {}, "pack-task" },   // also defines surface=
    { "budget_per_agent_tokens", "budget_per_agent_tokens=: one agent's budget, core_budget_tokens= plus partition_budget_tokens=", false, "ctx-partitions", MapHeaderRead::No, {}, "pack-task" },   // also defines core_budget_tokens= partition_budget_tokens=
    { "total_bytes", "total_bytes=N: bytes of all bundles together", false, "ctx-partitions", MapHeaderRead::No, {}, "pack-task" },
    { "overlap_mean", "overlap_mean=/overlap_max=: pairwise Jaccard over the ids partitions name, before trimming", false, "ctx-partitions", MapHeaderRead::No, {}, "pack-task" },   // also defines overlap_max=
    // the budgeted-bundle candidate page's own terms (#294/PR #362, root <sigs>, key candidate-page):
    // the paging quintet and limit=/offset= are universal (kCompactPagingAttrs above); these six are
    // the page's own vocabulary, one reading each, the L4 one-attribute-one-reading law.
    { "above_cliff", "above_cliff=N: the head-tier candidate count (the cliff rank — a cut at rank i keeps ranks [1,i]); a continuation with offset= >= N serves below-cliff rows", false, "sigs", MapHeaderRead::No, {}, "candidate-page" },
    { "tier", "tier=head|below-cliff: this page's tier; the window never crosses the cliff, so one tier per page", false, "sigs", MapHeaderRead::No, {}, "candidate-page" },
    { "next_tier", "next_tier=: the tier the continuation page carries (beside next=, which is dropped when has_more=0)", false, "sigs", MapHeaderRead::No, {}, "candidate-page" },
    { "r", "r=N: the row's GLOBAL candidate rank across pages (continuation rows keep theirs; pages merge without duplicate r)", false, "sigs", MapHeaderRead::No, {}, "candidate-page" },
    { "at", "at=: the git index this page answered from; a continuation whose at= differs was served by a different index", false, "sigs", MapHeaderRead::No, {}, "candidate-page" },
    { "reason", "reason=: the render degraded and the sigs block was lost (named), not hidden", false, "sigs", MapHeaderRead::No, {}, "candidate-page" },
    { "attrs_shed", "attrs_shed=1: the row's optional attributes were dropped to fit the budget", false, "sigs", MapHeaderRead::No, {}, "candidate-page" },
    { "shared_symbols", "shared_symbols=/union_symbols=: ids two or more partitions name / ids any partition names", false, "ctx-partitions", MapHeaderRead::No, {}, "pack-task" },   // also defines union_symbols=
    { "core_overlap", "core_overlap=: share of the core surface a partition reaches anyway", false, "ctx-partitions", MapHeaderRead::No, {}, "pack-task" },
    // from-trace: src/tracelocus.h (renderTraceBlock, buildTraceHeader via ctxRootOpen, the budget_tokens attr)
    { "task", "task=: the trace source this bundle maps, verbatim (a file path, stdin, or an MCP label)", false, "ctx", MapHeaderRead::No, {}, "from-trace" },
    { "budget_tokens", "budget_tokens=N: the soft token target passed (absent when none); est_tokens= may exceed it, no over_ceiling for it", false, "ctx", MapHeaderRead::No, {}, "from-trace" },   // forbudget-soft: the caller's budget is a soft target (tracelocus.h)
    { "src", "src=/format=: the trace read and its dominant frame format, python|asan|node|compiler|generic", true, "trace", MapHeaderRead::No, {}, "from-trace" },   // also defines format=
    { "frame_lines", "frame_lines=/parsed=: frame-shaped input lines / those yielding a path:line; the rest matched no format", true, "trace", MapHeaderRead::No, {}, "from-trace" },   // also defines parsed=
    { "in_corpus", "in_corpus=: parsed frames in indexed files; always suspects= + merged= + unresolved=", true, "trace", MapHeaderRead::No, {}, "from-trace" },
    { "suspects", "suspects=/merged=/unresolved=: frame rows / folded into a claimed symbol / unresolved rows (indexed file, no def)", true, "trace", MapHeaderRead::No, {}, "from-trace" },   // also defines merged= unresolved=
    { "skipped", "skipped=N: frames outside every root, listed as skipped rows, never ranked", true, "trace", MapHeaderRead::No, {}, "from-trace" },
    { "rank", "rank=N: frame order, innermost in-corpus first; p= is the trace's own path:line, defs are sigs l=", true, "frame", MapHeaderRead::No, {}, "from-trace" },
    { "resolved_by", "resolved_by=name|line: bound by the frame's own name, else by the def enclosing its line", true, "frame", MapHeaderRead::No, {}, "from-trace" },
    { "innermost", "innermost=1: the innermost in-corpus frame (rank 1); its full body is served", true, "frame", MapHeaderRead::No, {}, "from-trace" },
    // 0.6.6 D2: present-only — the root marker beside a next= that names a def handle instead of a spliced line
    { "line_mismatch", "line_mismatch=1: the innermost frame's name bound to a def in another file; next= names the def, not a line", true, "ctx", MapHeaderRead::No, {}, "from-trace" },
    // E10 (r1204): the no-frame reading — src/tracelocus.h logLiteralBundle (<loglit> + <site> rows); present-only, so a frame answer's legend is unchanged
    { "fragments", "loglit: no frame in the input, so its lines were read as log/exception MESSAGES and matched to string literals (format holes as wildcards); lines=/read=/matched=: non-empty input lines / those read (the first 64) / those with a site; fragments=: literal fragments searched; comments and code are never literals", true, "loglit", MapHeaderRead::No, {}, "from-trace" },   // also defines lines= read= matched=
    { "sites", "loglit sites=/shown=: emitting sites matched / rows listed (the first 10)", true, "loglit", MapHeaderRead::No, {}, "from-trace" },   // also defines shown=
    { "tie", "loglit tie=N: the first N rows share the best evidence; the input cannot tell them apart, so no next= is named", true, "loglit", MapHeaderRead::No, {}, "from-trace" },
    { "frag_capped", "loglit frag_capped=N: N searched fragments hit more than 1024 lines, the rest never scored", true, "loglit", MapHeaderRead::No, {}, "from-trace" },
    { "scan_unclean", "loglit scan_unclean=N: N fragment scans were incomplete (budget or unreadable file)", true, "loglit", MapHeaderRead::No, {}, "from-trace" },
    { "sites_floor", "loglit sites_floor=1: frag_capped= or scan_unclean= fired, so sites= and tie= are floors and rank 1 may be outranked by an unscored site; no next= is named", true, "loglit", MapHeaderRead::No, {}, "from-trace" },
    { "via", "site via=log-literal: a string literal that renders the message, NOT a stack frame", true, "site", MapHeaderRead::No, {}, "from-trace" },
    { "match", "site match=exact|fragment: the literal (holes as wildcards) renders the whole message / shares only fragments of it", true, "site", MapHeaderRead::No, {}, "from-trace" },
    { "ln", "site r=N ln=N: rank N, rows in r= order; the input line this site renders; p=/l= the literal's file and line, n=/t= its enclosing symbol", true, "site", MapHeaderRead::No, {}, "from-trace" },
    // batch: src/mcpverbs.h (the <batch>/<q> emit)
    { "verb", "i=/verb=/ok=: sub-query index, its verb text, 1 answered (payload in CDATA) or 0 failed", true, "q", MapHeaderRead::No, {}, "batch" },   // also defines i= ok=
    { "err", "err=: why an ok=0 sub-query failed; no payload follows", true, "q", MapHeaderRead::No, {}, "batch" },
    // pack-signatures (--outline whose definitions were all served): src/main.cpp (ctxLeanAttr / ctxUnservedAttr)
    { "topk_default", "topk_default=0: the outlines asked for were all served, so the ranked map was dropped; pass top-k=N to get it back", false, "ctx", MapHeaderRead::No, {}, "pack-signatures" },
    { "map_next", "map_next=: the shell call printing the map this answer omits", false, "ctx", MapHeaderRead::No, {}, "pack-signatures" },
    { "unserved_total", "unserved_total=N: N requested definitions have no outline here (budget or unreadable); unserved_next= serves the first unserved_listed= of them (all when absent); a larger pack-budget-bytes serves the rest", false, "ctx", MapHeaderRead::No, {}, "pack-signatures" },   // also defines unserved_next= unserved_listed=
    // pack-signatures: src/serialize.h (<f layer=> from src/arch.h builtinLayer)
    { "layer", "layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none", true, "f", MapHeaderRead::No, {}, "pack-signatures" },
    // pack-top-n: src/serialize.h (<f layer=> from src/arch.h builtinLayer)
    { "layer", "layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none", true, "f", MapHeaderRead::No, {}, "pack-top-n" },
    // lint-catalog: src/verbs_lint.h emitLintCatalog
    { "rules", "rules=N: rules in the built-in registry, one rule row each, never cut", false, "lintcatalog", MapHeaderRead::No, {}, "lint-catalog" },
    // skipped: src/verbs_report.h writeSkippedHeader / writeUnindexedExtRows / writeLangRows (+ kSkippedLegend)
    { "indexed", "indexed=N: the map's files=; indexed= + oversize= + excluded= + ignored= = every file the crawl enumerated", false, "skipped", MapHeaderRead::No, {}, "skipped" },
    { "oversize", "oversize=N: files dropped for exceeding a size ceiling (row limit= names which)", false, "skipped", MapHeaderRead::No, {}, "skipped" },
    { "excluded", "excluded=N: files dropped by an exclude substring you passed", false, "skipped", MapHeaderRead::No, {}, "skipped" },
    { "unsupported_ext", "unsupported_ext=N: source/text files no grammar reads; binary assets and excluded/ignored files not counted", false, "skipped", MapHeaderRead::No, {}, "skipped" },
    { "excluded_dirs", "excluded_dirs=N: subtrees an exclude pruned; their files are UNKNOWN, not zero, and in no count here", false, "skipped", MapHeaderRead::No, {}, "skipped" },
    { "pruned_dirs", "pruned_dirs=N: subtrees pruned by built-in policy (vendor/build, CMakeCache.txt dirs); contents UNKNOWN", false, "skipped", MapHeaderRead::No, {}, "skipped" },
    { "ignored", "ignored=/ignored_dirs=: files / subtrees git ignore rules hid (else indexed); subtree contents UNKNOWN", false, "skipped", MapHeaderRead::No, {}, "skipped" },   // also defines ignored_dirs=
    { "ignore_mode", "ignore_mode=: git (rules applied), off (no-ignore flag), unavailable/root-ignored (not consulted, full walk)", false, "skipped", MapHeaderRead::No, {}, "skipped" },
    { "degraded_parse", "degraded_parse=/minified_suspect=: counts of the h rows of each why=; both stay listed, minified lines keep top-level defs only", false, "skipped", MapHeaderRead::No, {}, "skipped" },   // also defines minified_suspect=
    { "unmeasured", "unmeasured=N: indexed files never parsed (doc pass, binary sniff, nest guard, read error); not health-counted", false, "skipped", MapHeaderRead::No, {}, "skipped" },
    { "max_file_size", "max_file_size=B: the effective per-file size ceiling in bytes (the max-file-size flag raises it)", false, "skipped", MapHeaderRead::No, {}, "skipped" },
    { "json_ceiling", "json_ceiling=/yaml_ceiling=: fixed .json/.yaml byte ceilings the max-file-size flag does NOT raise", false, "skipped", MapHeaderRead::No, {}, "skipped" },   // also defines yaml_ceiling=
    { "ws_freq", "ws_freq=R: whitespace share of the leading 4096 bytes (reference only)", true, "h", MapHeaderRead::No, {}, "skipped" },
    { "min_bytes", "min_bytes=N: bytes on minified lines (1000 B+ of code under 0.070 whitespace, string and regex literals and comments aside); >0 = minified-suspect (never under 256 B)", true, "h", MapHeaderRead::No, {}, "skipped" },
    { "x", "x=/files=: an unindexed extension and its file count (full list; the map's unindexed= is the top 6)", true, "e", MapHeaderRead::No, {}, "skipped" },   // also defines files= on <e>
    { "files", "files=/symbols=: per language, files with its symbols (FLOOR: symbol-less files uncounted) / symbols (exact)", true, "lang", MapHeaderRead::No, {}, "skipped" },   // also defines symbols=
    // nonlocal-state: src/nonlocalstate.h writeNonLocalStateReport (+ kNonLocalStateLegend)
    { "cells", "cells=N: mutable non-local cells found in the corpus (globals, statics, Python module globals; FLOOR)", false, "nonlocal_state", MapHeaderRead::No, {}, "nonlocal-state" },
    { "functions", "functions=N: functions reaching at least one cell, directly or via callees (all rows, before paging)", false, "nonlocal_state", MapHeaderRead::No, {}, "nonlocal-state" },
    { "direct_writes", "direct_writes=/direct_reads=: the writes=/reads= cells this function's OWN body writes/reads", true, "fn", MapHeaderRead::No, {}, "nonlocal-state" },   // also defines direct_reads=
    { "cells_total", "cells_total=N: distinct cells reached (read and written counts once); at most 12 cell rows print", true, "fn", MapHeaderRead::No, {}, "nonlocal-state" },
    { "at_dir", "at=/at_dir=: one own-body use site (may be more) and what own-body sites do (can be narrower than dir=)", true, "cell", MapHeaderRead::No, {}, "nonlocal-state" },   // also defines at= on <cell> (always emitted with at_dir=; via= otherwise)
    // field-affinity: src/fieldaffinity.h writeFieldAffinity / buildStructRow / computeFieldAffinity
    { "block", "block=64: ASSUMED cache-line bytes; all geometry (dist= wt= ln= lines= findings) is against it", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "model", "model=lp64-approx: sizes/offsets are the layout verb's LP64 standard-layout MODEL, not the real ABI", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "weighting", "weighting=fanin-floor: w= sums 1 + fan-in per co-accessing fn; a reachability proxy, not a frequency", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "aggregates", "aggregates=N: C-family structs/classes the layout model located a body for (the scanned universe)", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "files", "files=N: C-family files declaring at least one struct/class the modelling pass visited", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "fns_scanned", "fns_scanned=N: C-family functions/methods with a readable body scanned for dot/arrow member accesses", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "accesses", "accesses=N: member-access sites tied to one aggregate field (FLOOR: bare in-method names uncounted)", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "amb_skipped", "amb_skipped=N: access sites REFUSED, not guessed: 2+ aggregates declare that field name; in no count here", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "structs", "structs=N: aggregates with 1+ attributed access; the top 20 by sepcost= print (shown=/capped=)", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "findings", "findings=N: split-line + straddle findings over ALL structs=, not just the printed rows", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "min_fns", "min_fns=2: a pair fires split-line only when co-accessed by this many distinct functions", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "as_loops", "as_loops=N: for-loops the static advance-shape pass classified corpus-wide; report-only, never ranks", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "as_index", "as_index=/as_chase=/as_mixed=/as_unknown=: as_loops= by advance shape (chase = pointer chase)", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },   // also defines as_chase= as_mixed= as_unknown=
    { "agg", "agg=: the aggregate keyword (struct, class ...)", true, "s", MapHeaderRead::No, {}, "field-affinity" },
    { "modeled", "modeled=1: layout model placed the fields; 0 = affinity only, no geometry, no finding (why= says why)", true, "s", MapHeaderRead::No, {}, "field-affinity" },
    { "fields", "fields=N: fields declared (before the touched-only filter)", true, "s", MapHeaderRead::No, {}, "field-affinity" },
    { "touched", "touched=N: fields with 1+ attributed access; at most 32 f rows print", true, "s", MapHeaderRead::No, {}, "field-affinity" },
    { "pairs", "pairs=N: co-accessed field pairs in all; at most 12 pair rows print (most fns= first)", true, "s", MapHeaderRead::No, {}, "field-affinity" },
    { "sepcost", "sepcost=: sum over measured pairs of fns x (1 - wt); the struct ranking key", true, "s", MapHeaderRead::No, {}, "field-affinity" },
    { "findings", "findings=N: this struct's findings, every one printed", true, "s", MapHeaderRead::No, {}, "field-affinity" },
    { "size", "size=/align=/lines=: modeled sizeof, alignment, cache lines spanned (modeled=1 only)", true, "s", MapHeaderRead::No, {}, "field-affinity" },   // also defines align= lines=
    { "acc", "acc=N: member-access sites attributed to this field (FLOOR)", true, "f", MapHeaderRead::No, {}, "field-affinity" },
    { "sz", "sz=B: the field's modeled size in bytes (absent when the model could not size it)", true, "f", MapHeaderRead::No, {}, "field-affinity" },
    { "off", "off=/ln=: modeled byte offset and its cache line (off/64); placed=0 instead when the model refused", true, "f", MapHeaderRead::No, {}, "field-affinity" },   // also defines ln=
    { "w", "w=: sum of 1 + fan-in over the co-accessing functions; a static reachability proxy, never a frequency", true, "pair", MapHeaderRead::No, {}, "field-affinity" },
    { "wt", "wt=: separation weight (64 - dist)/64, 0.00 = the two can never share a line; measured=0 instead when unplaced", true, "pair", MapHeaderRead::No, {}, "field-affinity" },
    { "wt", "wt=0.00: split-line fires only when the pair can never share a 64-byte line", true, "finding", MapHeaderRead::No, {}, "field-affinity" },
    { "w", "w=: the split-line pair's 1 + fan-in weight sum (proxy); straddle rows carry none", true, "finding", MapHeaderRead::No, {}, "field-affinity" },
    { "crosses", "off=/sz=/crosses=: straddle field offset, size, and the line its last byte lands on (lines start at off/64)", true, "finding", MapHeaderRead::No, {}, "field-affinity" },   // also defines off= sz= on <finding>
    { "fanin", "fanin=N: this function's caller count (the w= proxy input)", true, "fn", MapHeaderRead::No, {}, "field-affinity" },
    { "touched", "touched=N: distinct fields of this struct the function touches (named in f=); at most 8 fn rows of fns= print", true, "fn", MapHeaderRead::No, {}, "field-affinity" },
    { "scope", "scope=: the function's PROFILE_SCOPE description (first 120 chars), a counter to confirm with", true, "fn", MapHeaderRead::No, {}, "field-affinity" },
    { "scopes", "scopes=N: distinct PROFILE_SCOPEs among the co-accessing functions (the scope children)", true, "validate", MapHeaderRead::No, {}, "field-affinity" },
    { "status", "status=: instrumented (a scope exists to measure) or uninstrumented (no witness yet)", true, "validate", MapHeaderRead::No, {}, "field-affinity" },
    { "counter", "counter=: the hardware counter to compare across the two layouts", true, "validate", MapHeaderRead::No, {}, "field-affinity" },
    { "hint", "hint=: how to add the missing instrumentation (uninstrumented only)", true, "validate", MapHeaderRead::No, {}, "field-affinity" },
    // LATENT cut/cap/refusal attributes: conditional, NOT in the src/ answer, readings from the emitter only (keep or drop)
    { "rows_capped", "rows_capped=1: a row list hit its 500-row ceiling; rows are a SAMPLE, every count stays exact", false, "skipped", MapHeaderRead::No, {}, "skipped" },
    { "cells_capped", "cells_capped=1: the cell universe hit its 2048 ceiling; cells beyond it are uncounted", false, "nonlocal_state", MapHeaderRead::No, {}, "nonlocal-state" },
    { "shown_cells", "shown_cells=N: cell rows printed of cells_total= (cap 12); cells_capped=1 on the row is the cut", true, "fn", MapHeaderRead::No, {}, "nonlocal-state" },   // also defines cells_capped= on <fn>
    { "decls_capped", "decls_capped=1: a declaration query hit its match budget; cells may be missing", false, "nonlocal_state", MapHeaderRead::No, {}, "nonlocal-state" },
    { "undecided_decls", "undecided_decls=N: declarations whose mutability could not be decided; dropped, never guessed", false, "nonlocal_state", MapHeaderRead::No, {}, "nonlocal-state" },
    { "unanalyzed_langs", "unanalyzed_langs=/unanalyzed_files=: indexed languages (and their files) this lens skips; NOT zero cells", false, "nonlocal_state", MapHeaderRead::No, {}, "nonlocal-state" },   // also defines unanalyzed_files=
    { "aggs_capped", "aggs_capped=N: aggregates dropped past the 8000 modelling bound; not in aggregates=", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "as_loops_capped", "as_loops_capped=N: loops the shape pass dropped at its cap; every as_ count is a floor", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "as_query_capped", "as_query_capped=1: the shape pass hit its query budget; every as_ count is a floor", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "as_uncompiled", "as_uncompiled=N: shape queries that failed to compile; their loops are unclassified", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },
    { "placed", "placed=0: the model gave no offset for this field; no off=/ln= and no geometry for its pairs", true, "f", MapHeaderRead::No, {}, "field-affinity" },
    { "measured", "measured=0: an endpoint is unplaced, so no dist=/wt= and no finding for this pair", true, "pair", MapHeaderRead::No, {}, "field-affinity" },
    // …and doc-drift, deps (cycles), pr-context author/partner rows, a detached --handoff, --metrics rows, layer= on the
    //    ranked keys, clones groups, quality-delta ref pairs and acks, from-trace stale/skipped frames, stray-content, grep.
    // doc-drift: src/docdrift.h (writeDocDriftPage, writeAnchor, writeWeakDisclosures, writeTally)
    { "unchecked", "unchecked=N: anchors not proved (the unchecked rows give each reason); checked + unchecked = anchors", false, "doc-drift", MapHeaderRead::No, {}, "doc-drift" },
    { "shown_failed", "doc shown_failed=/failed_total=: a rows printed / all failed anchors (drift+dated); cut at 12, detail=1 lifts", true, "doc", MapHeaderRead::No, {}, "doc-drift" },   // also defines failed_total=
    { "kind", "a kind=/rec=: dated-record, an author-dated failed anchor in dated= / its evidence: line|block|title|stamp", true, "a", MapHeaderRead::No, {}, "doc-drift" },   // also defines rec=
    { "sym", "a sym=: the symbol the doc names on that file:line; line-moved = that symbol no longer spans the line", true, "a", MapHeaderRead::No, {}, "doc-drift" },
    { "weak", "more weak=N: w rows of this group withheld; shown_weak + N = its n=; detail=1 lists all", true, "more", MapHeaderRead::No, {}, "doc-drift" },
    { "shown_weak", "shown_weak=N: w rows printed of n= (cut at 12 a doc, weak_capped=1); detail=1 lists all", true, "weak-file-line", MapHeaderRead::No, {}, "doc-drift" },
    { "resolves-to", "w resolves-to=: the indexed symbol spanning that line; not proof it is the one the doc meant", true, "w", MapHeaderRead::No, {}, "doc-drift" },
    { "r", "unchecked r=/note=: why n= anchors were not proved, and what was still checked for them", true, "unchecked", MapHeaderRead::No, {}, "doc-drift" },   // also defines note=
    { "r", "dated r=/note=: the dating mark that moved n= failed anchors into dated= instead of drift=", true, "dated", MapHeaderRead::No, {}, "doc-drift" },   // also defines note=
    // deps: src/serialize.h packDeps (health, cycles, f rows); DepHealth in src/graph.h
    { "dep_files", "health dep_files=N: dependency-capable files (dep_langs=), the ccd/acd/nccd denominator", true, "health", MapHeaderRead::No, {}, "deps" },
    { "dep_langs", "health dep_langs=: the languages dep_files= counts; compare its numbers across builds only when equal", true, "health", MapHeaderRead::No, {}, "deps" },
    { "ccd", "ccd=/acd=/nccd=: Lakos: sum of per-file transitive cones (self incl) / per file / over a balanced tree's", true, "health", MapHeaderRead::No, {}, "deps" },   // also defines acd= nccd=
    { "shape", "health shape=: tangled when cyclic_files= is 1 in 20 of dep_files= or more, else nccd= below 1 horizontal, from 1 vertical (a heuristic)", true, "health", MapHeaderRead::No, {}, "deps" },
    { "lazy_edges", "health lazy_edges=N: in-closure (lazy) include pairs kept OUT of cones, cycles and ccd; absent at 0", true, "health", MapHeaderRead::No, {}, "deps" },
    { "lazy_edges", "f lazy_edges=N: this file's lazy pairs; still in its inc rows, out of afferent=/instab=/transitive=", true, "f", MapHeaderRead::No, {}, "deps" },
    { "size", "cycle size=/cost=: files in that include cycle / size squared, the cycle's share of ccd=", true, "cycle", MapHeaderRead::No, {}, "deps" },   // also defines cost=
    { "cut", "cycle cut=/cutrefs=: SUGGESTED edge to break it (fewest directives) / that edge's directive count; nothing cut", true, "cycle", MapHeaderRead::No, {}, "deps" },   // also defines cutrefs=
    { "members_capped", "cycle members_capped=1: the cycle has more files than the 12 f rows listed (the first in SCC order, not ranked); size= is the whole count", true, "cycle", MapHeaderRead::No, {}, "deps" },
    // pr-context: src/prcontext.h (changed-symbols, cochange partner, owners author); coPairAttr in src/gitmine.h
    { "email", "author email=/share=: a committer of this file / its fraction of the recency-weighted commits", true, "author", MapHeaderRead::No, {}, "pr-context" },   // also defines share=
    { "deg", "partner deg=: of this file's commits in window=, the fraction that partner shares", true, "partner", MapHeaderRead::No, {}, "pr-context" },
    { "surprising", "partner surprising=1: co-changes with no transitive static dependency either way (hidden coupling)", true, "partner", MapHeaderRead::No, {}, "pr-context" },
    { "dep_capable", "partner dep_capable=0: a side cannot carry a static dependency, so surprising= is undefined", true, "partner", MapHeaderRead::No, {}, "pr-context" },
    { "no_file_edges", "partner no_file_edges=LANGS: a side's imports are almost never resolved to files and none links this pair, so surprising= is unknown", true, "partner", MapHeaderRead::No, {}, "pr-context" },
    { "callers", "s callers=N: direct callers of that changed symbol; caller rows are its top shown= (callers verb: all)", true, "s", MapHeaderRead::No, {}, "pr-context" },
    { "sections", "changed-symbols sections=N: doc headings folded into count=, no row each; count minus sections = rows", true, "changed-symbols", MapHeaderRead::No, {}, "pr-context" },
    // handoff: src/handoff.h (root detached=, heuristic note rows)
    { "detached", "detached=1: HEAD is detached, so branch= reads HEAD; the commit is at=; absent on a branch", false, "handoff", MapHeaderRead::No, {}, "handoff" },
    { "target", "note target=/txt=: a committed notes row on this work (symbol id or path) and its text; a suggestion", true, "note", MapHeaderRead::No, {}, "handoff" },   // also defines txt=
    // metrics: src/serialize.h (s row metrics, f layer= via builtinLayer in src/arch.h)
    { "humps", "humps=/deep=: regions reaching the nesting bar / lines inside them; absent when nest= is under the bar", true, "s", MapHeaderRead::No, {}, "metrics" },   // also defines deep=
    { "deep_floor", "deep_floor=1: deep= is a FLOOR; a line two humps share is billed once, so deep below humps is legal", true, "s", MapHeaderRead::No, {}, "metrics" },
    // Q7 (src/density.h, spliced in serialize.h): fn/method rows with a body, --metrics only
    { "dens", "s dens=O/D/L/W: density lens, never a gate: per code line (bracket/separator-only lines aside) O operators, D decisions (cx-1), L literal-bearing share; W longest line, chars", true, "s", MapHeaderRead::No, {}, "metrics" },
    { "dens_unread", "s dens_unread=1: the row's file could not be read again, so it carries no dens=", true, "s", MapHeaderRead::No, {}, "metrics" },
    { "steer", "steer=N: primitive locals rewritten, then read in a branch condition 10+ statements later; absent at 0; read in C, C++, ObjC, Python, TS, JS, Go, Rust, Java, C# and Lua; elsewhere steer= is not measured and the tangle score is nesting and deep share, uncapped", true, "s", MapHeaderRead::No, {}, "metrics" },
    { "tangle", "tangle=S: quality-delta's tangle score, (nest past 3 + deep%/5 + steer/100 lines) x log2(loc/50), capped at its worst top-level block's S + 2 per local crossing blocks; bar 6", true, "s", MapHeaderRead::No, {}, "metrics" },
    { "tangle_raw", "tangle_raw=S: tangle before that cap; only when the cap lowered a score at or over the bar", true, "s", MapHeaderRead::No, {}, "metrics" },
    { "ev", "ev=/ev_why=: essential complexity (2+: jumps block extract-method; absent: 1) / the jumps behind it, tag:count", true, "s", MapHeaderRead::No, {}, "metrics" },   // also defines ev_why=
    { "ev_floor", "ev_floor=1: ev= is a FLOOR; noreturn calls, macro-hidden exits and unresolved gotos are unseen", true, "s", MapHeaderRead::No, {}, "metrics" },
    { "ppalt", "ppalt=N: #else/#elif branches in the body; metrics sum ALL branches, no one build compiles them all", true, "s", MapHeaderRead::No, {}, "metrics" },
    { "layer", "layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none", true, "f", MapHeaderRead::No, {}, "metrics" },
    // l= (P11, 2026-09-27): same-name overloads print one row per BODY, told apart by their start line; present-only.
    { "l", "l=N: start line; only on a same-name overload's row, one row per body (bodyless decls fold into overloads=)", true, "s", MapHeaderRead::No, {}, "metrics" },
    // query: src/serialize.h (f layer= via builtinLayer)
    { "layer", "layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none", true, "f", MapHeaderRead::No, {}, "query" },
    // around: src/serialize.h (f layer= via builtinLayer)
    { "layer", "layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none", true, "f", MapHeaderRead::No, {}, "around" },
    // around: task D4 — the seed answer's LANGUAGE anchor, on the root row whenever an anchor decided the answer.
    // legendcoveragecheck (A) settled where the definition belongs: the DEFAULT (compact) around doc renders the
    // VERB-scoped dict below — not the shared map dict (the 466-area entries for reflang were invisible to the
    // probe), and the full seed stanza is not in the default answer either. First screen, first responsibility.
    { "reflang", "reflang=X: the language the answer ANCHORED to — a STATED one (the query's @lang, the asked-from file, the editor's declared languageId) fronts its own definitions; reflang-origin= beside it says where X came from; absent when language decided nothing", true, "r", MapHeaderRead::No, {}, "around" },
    { "reflang-origin", "reflang-origin=: explicit (the query's @lang suffix), context (the file the query asked from), client (the editor's declared languageId) or corpus (the repo's majority language — it fronts NOTHING, it only breaks ties between same-kind definitions, and appears only when one such tie moved the front); under an explicit anchor that language cannot fill, foreign rows are served anyway and stderr says so", true, "r", MapHeaderRead::No, {}, "around" },
    { "next", "next= beside a corpus tie: the majority broke a same-kind tie for the front; the value carries the defs invocation that lists every definition and the spellings that pick one", true, "r", MapHeaderRead::No, {}, "around" },
    // D4 reflang/reflang-origin: the FULL legend defines them in the seed stanza itself (serialize.h, charged only
    // when the row carries them) — the verb table proved NOT to reach around's first screen, and legendcoveragecheck
    // (A) is what caught that. The COMPACT dialect rides the shared dict entries above.
    // for: src/serialize.h lens rows (d p= layer= via builtinLayer)
    { "layer", "layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none", true, "d", MapHeaderRead::No, {}, "for" },
    // pack-task: src/serialize.h lens rows (d p= layer= via builtinLayer)
    { "layer", "layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none", true, "d", MapHeaderRead::No, {}, "pack-task" },
    // clones: src/verbs_report.h emitClonesReport (groupExemptKind, cloneIdiomAttrs)
    { "exempt", "group exempt=fixture|shell-runner: every member is on such a path; quality-delta duplication ignores it", true, "group", MapHeaderRead::No, {}, "clones" },
    { "idiom", "group idiom=: the recognized shape every member spells: threshold-ladder, switch-name-table, builder-chain, one-statement, call-sequence", true, "group", MapHeaderRead::No, {}, "clones" },
    { "share", "group type=block share=/lines=: the shared run over the smaller body / its line span; each f p= is the line the run starts on in that member", true, "group", MapHeaderRead::No, {}, "clones" },   // also defines lines=
    { "demoted", "group demoted=1: idiom collision (no shared identifier or context, under 80 tokens, where one-statement and call-sequence leave out parameter names, std:: chains and container words and never demote a parameter-renamed copy); quality-delta: minor", true, "group", MapHeaderRead::No, {}, "clones" },
    // quality-delta: src/verbs_quality.h (range attrs, duplication r row); staleAcksXml in src/quality.h
    { "key", "sa key=/why=: the stale ack's ledger hash / target-gone (names nothing now) or finding-gone (no longer fires)", true, "sa", MapHeaderRead::No, {}, "quality-delta" },   // also defines why=
    { "members", "r members=: a duplication row's clone member ids (a merged overlap: the union)", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    // LAND-809: tokens= rides both clone kinds (new-clone-of-reused-helper prints it beside now= = the helper's fan-in)
    { "tokens", "r tokens=: clone group size in normalized tokens (near pair: larger member; merged row: largest), on its duplication row or on the new-clone-of-reused-helper row that replaces it", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "helper", "r helper=: on new-clone-of-reused-helper, the reused helper (now= is its fan-in)", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    { "block_at", "r block_at=: a block duplication row's shared run per member, path:first-last in at= order (tokens= the run); gates only when the run is half the smaller body", true, "r", MapHeaderRead::No, {}, "quality-delta" },
    // sim= and cover= are printed together or not at all (quality.h cloneRowAttrs), so one reading defines both
    { "sim", "r sim=/cover=: clone % alike (exact 100; near 2*LCS/(|a|+|b|), 80-99) / % of a member's body shared (LCS/|body|); floored, least", true, "r", MapHeaderRead::No, {}, "quality-delta" },   // also defines cover=
    // #228: which git-HEAD floor answered. A zero from a self-comparison and a zero from an archived
    // comparison are different claims, so the attribute is present-only and its ABSENCE is the archived tree.
    { "head_basis", "head_basis=identity: the floor is this tree's own snapshot; archived-index-hidden: refused, a tracked path is skip-worktree/assume-unchanged; absent: the archived HEAD tree", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "base_ref", "base_ref=/target_ref=: the two resolved full shas a range compared (committed trees; at= omitted)", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },   // also defines target_ref=
    { "worktree_base", "worktree_base=: the A.. form: the full sha of A, which the working tree (uncommitted edits included) was compared against", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "churn", "churn=unavailable: range form; short-horizon-churn cannot be measured, so its silence is not no churn", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    { "stale_tree", "stale_tree=1: the working tree is not target_ref's tree (uncommitted edits or HEAD elsewhere): this answers for target_ref, not the files on disk; never gating", false, "quality-delta", MapHeaderRead::No, {}, "quality-delta" },
    // from-trace: src/tracelocus.h (frame and skipped rows)
    { "line", "skipped line=: that frame's line; p= is its path, outside every root, so never ranked", true, "skipped", MapHeaderRead::No, {}, "from-trace" },
    { "line_encloses", "frame line_encloses=: the other def today's line sits in; STALE trace, the name binding was kept", true, "frame", MapHeaderRead::No, {}, "from-trace" },
    // stray-content: src/crossref.h (stray-content root)
    { "unknown", "unknown=N: refs that could not be analysed (v=unknown, e.g. no merge base); never counted merged", false, "stray-content", MapHeaderRead::No, {}, "stray-content" },
    // grep: src/verbs_grep.h grepCorpusAttrs / grepUnindexedAttrs (each absent at 0)
    { "corpus_excluded", "corpus_excluded=N: files an exclude filter kept out of the index, never searched; skipped verb lists them", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "corpus_oversize", "corpus_oversize=N: files the crawl did not index over the size ceiling; grep still reads them (unindexed list); skipped verb lists", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "corpus_pruned_dirs", "corpus_pruned_dirs=N: DIRECTORIES the built-in crawl denylist pruned whole (vendor, build etc), unsearched", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "unindexed_files_skipped", "unindexed_files_skipped=N: off-index candidates not read: binary or unreadable (no size ceiling)", false, "grep", MapHeaderRead::No, {}, "grep" },
    { "count", "unindexed count=N: off-index hits, equal to unindexed_hits=; paged by the same window as the f rows", true, "unindexed", MapHeaderRead::No, {}, "grep" },
    { "unindexed_candidates_capped", "unindexed_candidates_capped=1: off-index candidates cut at 500 a class, a floor; skipped verb has all", false, "grep", MapHeaderRead::No, {}, "grep" },
    // doc-drift unchecked= and stray-content unknown= pass the checker only by regex accident (checked + unchecked = anchors,
    // doc-drift shown_failed=/failed_capped=/failed_total= are emitted together only when the a listing was cut (secondaryCutAttrs);
    // deps cycle cut= is a SUGGESTED break edge (min include-directive count), not a truncation. BUT the cycles listing itself is
    // deps: f lazy_edges= (per-row) was also undefined; row added beside health lazy_edges=.
    // pr-context HEAD~1 default posture is trim_level=3 on this tree (per-symbol/cochange/owner rows dropped); author/partner/s callers
    // clones: group demoted=1 added (not seen in this tree's output, same emitter as idiom=; demoted_groups= does not define it).
    // grep: corpus_excluded=, unindexed_candidates_capped= and unindexed count= (repo-root operand) added beyond the listed three;
    // from-trace line_encloses= reproduced with a frame naming escapeXml at serialize.h:141 (inside kXmlEscapeByteset): tmp/r1-L1-fix/stale3.txt.
    // Existing house row (quality-delta r churn=) is longer than 110 chars; untouched.
    // ── TRAIN 9 (rv-r1-L1-3 LOW): the states the gate's own arms do not reach ──────────────────────────────────────
    // The L1 fix round closed every attribute the gate's roster REACHES. A 90-argv all-instances probe then found
    // fourteen more, each on a state no arm sets up: a --handoff that the token budget actually cut, a from-trace or
    // expand map over a LAYERED tree, --field-affinity's per-cause refusals (nonzero only on a big C-family corpus),
    // --external-surface with sh builtins present, and --run-trace's whole <run>/<lines> record, whose prose legend
    // the compact posture replaces with from-trace's (run-trace shares the ripwire.from-trace/v1 key). Present-only
    // as ever, so a run that reaches none of these states gains no bytes. Re-runnable: sim/train9-defaultdefs.py.
    { "budget", "budget=: the token-budget cap this packet was fitted to; est_tokens= prices what it delivers", false, "handoff", MapHeaderRead::No, {}, "handoff" },
    { "withheld_rows", "withheld_rows=N: heuristic rows the budget dropped (withheld=1 says so); verified rows are never dropped", false, "handoff", MapHeaderRead::No, {}, "handoff" },
    { "layer", "layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none", true, "d", MapHeaderRead::No, {}, "from-trace" },
    { "layer", "layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none", true, "f", MapHeaderRead::No, {}, "expand" },
    { "as_stem_ambiguous", "as_stem_ambiguous=/as_stem_unowned=/as_stem_nonptr=: chase names REFUSED - 2+ owners / no owner / owner type has no pointer marker", false, "fieldaffinity", MapHeaderRead::No, {}, "field-affinity" },   // also defines as_stem_unowned= as_stem_nonptr=
    { "builtins_excluded", "builtins_excluded=N: sh BUILTIN rows (echo printf cd exit test ...) dropped from names=; the include-builtins flag keeps them", false, "external-surface", MapHeaderRead::No, {}, "external-surface" },
    // --run-trace's record. exit=/signal=/timed_out= are mutually exclusive postures of one fact (how the command
    // ended), so they read as one row on the attribute that is present in the common case; the rest are per-attribute.
    { "exit", "run exit=: the command's OWN exit code; signal=: the signal that killed it; timed_out=1: the timeout_s= cap did", true, "run", MapHeaderRead::No, {}, "from-trace" },   // also defines signal= timed_out=
    { "duration_ms", "run duration_ms=: wall clock, MEASURED, not deterministic; timeout_s=: the cap it ran under", true, "run", MapHeaderRead::No, {}, "from-trace" },   // also defines timeout_s=
    { "lines", "run lines=: non-empty captured lines; bytes=: the whole capture; dropped_bytes=: middle bytes the cap dropped", true, "run", MapHeaderRead::No, {}, "from-trace" },   // also defines bytes= dropped_bytes=
    { "frames", "run frames=0: the command FAILED but its output carried no mappable frame, so no bundle follows", true, "run", MapHeaderRead::No, {}, "from-trace" },
    { "view", "lines view=tail: the last shown= of total= output lines; view=relevant: shown= of relevant= error/frame-shaped ones", true, "lines", MapHeaderRead::No, {}, "from-trace" },
    { "relevant", "lines relevant=N: captured lines that are error-marked or frame-shaped; the relevant view picks from these", true, "lines", MapHeaderRead::No, {}, "from-trace" },    // ── LEGEND-G-BLIND (2026-11-11): the row keys (p= n= t= l= k= c=) arm (G) no longer exempts. The CORE exemption claimed "every
    // map legend defines them"; the map's own purpose line does, and the answers below printed them under a legend that did not.
    // Most-used verbs first (--for's MCP twin, the map family, grep, callees, from-trace). Present-only and key-qualified, so an
    // answer without the element pays nothing and no other verb reads them.
    { "n", "f p=: a file; s t= n=: kind, name; c n=: a resolved callee", true, "s", MapHeaderRead::No, {}, "metrics" },   // also defines p= t= c n=
    { "k", "s k=: rank", true, "s", MapHeaderRead::No, {}, "metrics" },
    { "n", "f p=: a file; s t= n=: kind, name; c n=: a resolved callee", true, "s", MapHeaderRead::No, {}, "map-diff" },   // also defines p= t= c n=
    { "k", "s k=: rank", true, "s", MapHeaderRead::No, {}, "map-diff" },
    { "n", "f p=: a file; s t= n=: kind, name; c n=: a resolved callee", true, "s", MapHeaderRead::No, {}, "around" },   // also defines p= t= c n=
    { "k", "s k=: rank", true, "s", MapHeaderRead::No, {}, "around" },
    { "n", "f p=: a file; s t= n=: kind, name; c n=: a resolved callee", true, "s", MapHeaderRead::No, {}, "query" },   // also defines p= t= c n=
    { "k", "s k=: rank", true, "s", MapHeaderRead::No, {}, "query" },
    { "n", "f p=: a file; s t= n=: kind, name; c n=: a resolved callee", true, "s", MapHeaderRead::No, {}, "pack-signatures" },   // also defines p= t= c n=
    { "k", "s k=: rank", true, "s", MapHeaderRead::No, {}, "pack-signatures" },
    { "n", "f p=: a file; s t= n=: kind, name; c n=: a resolved callee", true, "s", MapHeaderRead::No, {}, "pack-top-n" },   // also defines p= t= c n=
    { "k", "s k=: rank", true, "s", MapHeaderRead::No, {}, "pack-top-n" },
    { "t", "s t=: the unit's kind (fn|cls|...)", true, "s", MapHeaderRead::No, {}, "context-ratio" },
    { "t", "inc t=: one include/import target as written; one with no edge did not resolve to an indexed file", true, "inc", MapHeaderRead::No, {}, "deps" },
    { "n", "enc n=: an enclosing symbol of this page's hits, first-appearance order", true, "enc", MapHeaderRead::No, {}, "grep" },
    { "n", "hit n=N: N byte-identical sites in this file folded into this row, one sibling per extra site (absent: 1)", true, "hit", MapHeaderRead::No, {}, "grep" },
    { "pattern_dispatch", "pattern_dispatch=N: lookups that build a member NAME from a template; pd l= pattern= cands=K shown=: its line, the template, the K members it can name (first 8 as t rows)", false, "callees", MapHeaderRead::No, {}, "callees" },
    { "t", "b t= l=: the body's kind and first line", true, "b", MapHeaderRead::No, {}, "exemplar" },
    { "n", "t n= / s n=: a terminal's / a join's symbol name", true, "t", MapHeaderRead::No, {}, "connect" },
    { "t", "t=: sym='s kind (fn|cls|...)", false, "edit-check", MapHeaderRead::No, {}, "edit-check" },
    { "n", "lang n=: a language this build extracted symbols from; files=/symbols= its counts", true, "lang", MapHeaderRead::No, {}, "skipped" },
    { "p", "file p=: the stray file, repo-relative", true, "file", MapHeaderRead::No, {}, "stray-content" },
    { "n", "frame n= t=: the bound symbol's name and kind (fn|cls|...); d, b and c n=: a ranked row's, a body's, a callee's name", true, "frame", MapHeaderRead::No, {}, "from-trace" },
    { "n", "unresolved n=: the frame's own symbol name, no def bound", true, "unresolved", MapHeaderRead::No, {}, "from-trace" },
    { "q", "q=: the pattern as given; grammars=/shapes=: grammars it resolved for and the node kind it became in each; unsupported=: families this verb never serves", false, "pattern", MapHeaderRead::No, {}, "pattern" },
    { "eligible_files", "eligible_files=/skipped_files=/of_files=: files scanned / served-language files it did not resolve for, never read / all indexed", false, "pattern", MapHeaderRead::No, {}, "pattern" },
    { "ellipsis", "ellipsis=first-match: one first-match-wins probe, not exhaustive; ellipsis_bound= its sibling cap; ellipsis_skipped= nodes abandoned over it (a floor)", false, "pattern", MapHeaderRead::No, {}, "pattern" },
    { "in", "m p= in=: the hit's file:line and its enclosing symbol; the text is the matched node", true, "m", MapHeaderRead::No, {}, "pattern" },
    // --for's MCP twin: its legend is the full dialect's prose (closeRosterGaps reads these, key "for", after the sigs budget)
    { "task", "task=: the query", false, "ctx", MapHeaderRead::No, {}, "for" },
    { "n", "d n= l=: the symbol's name and def line", true, "d", MapHeaderRead::No, {}, "for" },
    { "t", "b t= n= p= l=: a served body's kind, name, file, first line", true, "b", MapHeaderRead::No, {}, "for" },
    // BAND CF (serialize.h MergedCalleeNameRow): present-only, on a hop callee row whose definition is outside its h row's file
    // BAND BC (serialize.h appendOneCalleeCall): the same attribute on a served body's signature rows; one row per verb key, as the reading is key-qualified
    { "p", "c p=: the file a hop or body callee's l= lines are in, printed when it is not the h/b row's own (no p=: that row's file)", true, "c", MapHeaderRead::No, {}, "for" },
    { "p", "c p=: the file a body callee's l= is in, printed when it is not the b row's own (no p=: the b's file)", true, "c", MapHeaderRead::No, {}, "expand" },
    { "p", "c p=: the file a body callee's l= is in, printed when it is not the b row's own (no p=: the b's file)", true, "c", MapHeaderRead::No, {}, "pack-task" },
    { "p", "c p=: the file a body callee's l= is in, printed when it is not the b row's own (no p=: the b's file)", true, "c", MapHeaderRead::No, {}, "exemplar" },
    { "owner", "field name= type= owner= rel=: a member of owner=, rel=creates held by value, uses by reference/pointer", true, "field", MapHeaderRead::No, {}, "for" },
    { "pure", "d pure=1: const/constexpr signature (Swift: non-mutating) and no transitive side effect found; a hint", true, "d", MapHeaderRead::No, {}, "for" },
    // AF4 T-C (forfilesyms.h TailPointerSpan::kind): a pointer's kind is on its row, so the three pointer notes define by attribute
    // and may join the trailing legend instead of labelling the rows after them by position.
    { "ptr", "t ptr=: a pointer's kind, twin = decl-twin, side = one-side; a sigs <t> with no ptr= is a demote pointer", true, "t", MapHeaderRead::No, {}, "for" },
    { "h", "enc h=: the edit handle, sym#<16hex>@<16hex> (identity, file content hash); stale after any change to that file", true, "enc", MapHeaderRead::No, {}, "grep" },
    { "inert_rules", "inert_rules=N: rules none of whose languages this corpus holds; zero_rules inert= names them (applicable=0: count=0 is structural, never a clean bill)", false, "lint", MapHeaderRead::No, {}, "lint" },   // also defines applicable=
    // LT1 (verbs_lint.h ZeroRuleFold): the rules that found nothing, one row instead of a count="0" row each.
    { "n", "zero_rules n= ran= inert=: the n rules that found nothing; ran= matched none here, inert= no language here", true, "zero_rules", MapHeaderRead::No, {}, "lint" },
    { "ran_unread_for_lang", "zero_rules ran_unread_for_lang=rule:lang,...: a ran= rule that never read that language here; its zero is not measured there", true, "zero_rules", MapHeaderRead::No, {}, "lint" },
    // LT1 (verbs_lint.h rankLintRowsByImportance): the <f> rows' order, read only where a finding row is printed.
    { "rule", "f rows run most important first: authored, then tool/vendored/generated/minified files; error, warn, info; source, then tests; PageRank place; path:line", true, "f", MapHeaderRead::No, {}, "lint" },
    { "unavailable", "unavailable=/unavailable_why=: families that could not be measured here, and why; s unavail=: those for that row (absent from fired= is then no evidence)", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    { "floor_rules", "floor_rules=: rules that spent their per-rule budget (findings_capped=1); those families are FLOORS", false, "ensemble", MapHeaderRead::No, {}, "ensemble" },
    // merge-scout (mergescout.h writeSymRows): the <sym p= id=/> rows an arm's changed symbols print; seen only when an arm
    // changed code (the working-tree arm on a dirty tree), so the floor could not pin it stably.
    { "p", "sym p= id=: a changed symbol's file and identity (id= is the file itself on a file-level row)", true, "sym", MapHeaderRead::No, {}, "merge-scout" },
    // pr-context (prcontext.h): a changed file's <s> rows and their <caller> rows print t= n=; seen only when the diff
    // touches a symbol, so a HEAD~1 roster row whose last commit is test-only cannot pin it either way.
    { "n", "s t= n= / caller t= n=: a changed symbol's / one of its callers' kind and name", true, "s", MapHeaderRead::No, {}, "pr-context" },
    // RT1 (verbs_forroute.h): the <route> element a --for question answered by --callers / --uses / --impact carries as the
    // root's first child. Element-qualified, not key-qualified: one element, one reading, on all three roots. Present-only,
    // so a bare verb call's legend is unchanged (test/forverbroutecheck.sh (2)).
    { "from", "route from=for kind=who-calls|where-used|direct-radius|transitive verb= task= complete=not-proven next=: this ranked-lens question (task=) was answered by verb= alone, kind= read from its wording; a verb lists call edges and definitions only, so registrations, closures, class installs, macro aliases and declined calls are not in it; next= is the ranked lens answer, unrouted", true, "route" },
    { "warn", "route warn=1 why=: evidence this answer misses something a fold cannot list (macro:FILE:LINE a #define naming it; macro-row:NAME a caller that is a macro, whose callers are not listed; twin-defs:N same-stem definitions; value-hop:N:NAME a caller whose own callers are a floor; target-floor the symbol's callers are a floor, it is called through a slot; text-gap-capped:N / grep-capped the text-only list is cut; kind: no check ran); absent = none found, never proof of completeness", true, "route" },
    { "why", "route why=unchecked: the evidence check could not run, so the absent warn= proves nothing", true, "route", MapHeaderRead::No, "unchecked" },
    // S2 SUBJECT-ROUTE (forroute.h decideWithSubject): the two kinds read from the question's subject, value-qualified so
    // a call-graph route's legend is unchanged. No warn= or why= rides them: they read no call-edge evidence.
    { "kind", "route kind=where-defined: the question asks where its subject is defined; verb= is the defs verb on it, every definition the name binds", true, "route", MapHeaderRead::No, "where-defined" },
    { "kind", "route kind=find-literal: the question asks where a quoted text is; verb= is the grep verb on it, the lines that hold it", true, "route", MapHeaderRead::No, "find-literal" },
    // RT2 (verbs_forroute.h foldElementXml): the text gap, folded into the routed answer right after <route>. Present-only.
    { "n", "text_only n= capped=1: N files name the symbol as a whole word and no row above lists them (macro aliases, strings, shell, a call the resolver declined); text evidence, not resolved edges; capped=1: only the first 16 are listed", true, "text_only" },
    { "p", "tx p=FILE:LINE: a text-only file and its first whole-word line", true, "tx" },
    { "page1", "route page1=1: the first page of the ranked lens answer follows as this root's last child <ctx>, its legend inside, its next= the second page", true, "route" },
    // KB1 (src/forkeybody.h): present-only, read only on a routed answer's <bodies of="key"> (value-qualified, any routed verb)
    { "of", "bodies of=key: the definition body of each symbol the question names in backticks (at most 2), b t= l= p= n= as expand prints it, no callee rows, whole up to 4000 B (longer: truncated=1 lines= next=)", true, "bodies", MapHeaderRead::No, "key" },
};

// the paging window: these five mean the same on every element (L4's one-attribute-one-reading law), so they are
// read anywhere in the payload; limit=/offset= are read on the head only (a skipped <f limit=> is a size cap)
inline constexpr std::string_view kCompactPagingAttrs[] =
{
    "shown", "total", "capped", "has_more", "next_offset",
};
inline constexpr std::string_view kCompactPagingHeadAttrs[] =
{
    "offset", "limit",
};

// ── the root finder ───────────────────────────────────────────────────────────────────────────────────────

struct CompactRootInfo
{
    std::size_t      openBegin = std::string::npos;   // offset of the root's '<'
    std::size_t      nameEnd   = std::string::npos;   // offset just past the tag name
    std::size_t      openEnd   = std::string::npos;   // offset just past the root's '>'
    std::string_view tag;
    bool             hasSchema = false;
};

// The first element after optional whitespace/comments/XML declaration. Empty tag ⇒ not an XML document.
inline CompactRootInfo findCompactRoot( std::string_view doc ) noexcept
{
    CompactRootInfo r;
    std::size_t i = 0;
    while( i < doc.size() )
    {
        const char c = doc[ i ];
        if( c == ' ' || c == '\n' || c == '\t' || c == '\r' ) { ++i;  continue; }
        if( doc.substr( i ).starts_with( "<!--" ) )
        {
            const std::size_t j = doc.find( "-->", i );
            if( j == std::string_view::npos ) { return r; }
            i = j + 3;
            continue;
        }
        if( doc.substr( i ).starts_with( "<?" ) )
        {
            const std::size_t j = doc.find( "?>", i );
            if( j == std::string_view::npos ) { return r; }
            i = j + 2;
            continue;
        }
        if( c != '<' || i + 1 >= doc.size() || !std::isalpha( static_cast<unsigned char>( doc[ i + 1 ] ) ) ) { return r; }
        std::size_t k = i + 1;
        while( k < doc.size() && ( std::isalnum( static_cast<unsigned char>( doc[ k ] ) ) || doc[ k ] == '-' || doc[ k ] == '_' || doc[ k ] == ':' || doc[ k ] == '.' ) ) { ++k; }
        const std::size_t close = doc.find( '>', k );
        if( close == std::string_view::npos ) { return r; }
        r.openBegin = i;
        r.nameEnd   = k;
        r.openEnd   = close + 1;
        r.tag       = doc.substr( i + 1, k - i - 1 );
        r.hasSchema = doc.substr( k, close - k ).find( " schema=\"" ) != std::string_view::npos;
        return r;
    }
    return r;
}

// ── --legend=last ON EVERY VERB (r1204 lane legend-last-all-verbs, finding D1 O1) ──────────────────────────────────────
// --for serves its own answer-first page (verbs_for.h); every other XML verb reaches stdout through the compact capture, and
// until this lane a spelled --legend=last there was accepted and changed NO byte — a flag that silently does nothing. This moves
// the answer's ONE legend comment (`<!-- ripwire VERB schema=...: ... -->`) after the rows and nothing else, keeping its parent:
// a legend in the prolog goes to the epilog (straight after the root's close tag — a comment is legal Misc there), a legend
// that opens the root goes straight before the root's close tag. A permutation: same bytes, same est_tokens= price, one legend
// (G4 is about the count). test/legendlastcheck.sh (L3) holds it to "differs from the default by legend placement only".
// No legend where the compact layer puts one, or a root with no close tag ending the answer: NotApplicable, and the caller
// refuses the flag rather than serving the legend-first answer under a name that promised otherwise.
enum class LegendLastOutcome : std::uint8_t
{
    Last,             // the answer now ends with its legend (moved there, or already there)
    NotApplicable,
};

// [begin, end) of a "<!-- ripwire KEY schema=...:" comment that sits in the prolog or is the root's first child; npos otherwise
// (a legend deeper in, or none — the caller does not guess).
[[nodiscard]] inline std::pair<std::size_t, std::size_t> findLeadingLegend( std::string_view doc, const CompactRootInfo& root ) noexcept
{
    constexpr std::string_view kOpen      = "<!-- ripwire ";
    const auto                 legendEnds = [doc, kOpen]( std::size_t at ) noexcept
    {
        if( at == std::string_view::npos || !doc.substr( at ).starts_with( kOpen ) )
        {
            return std::string_view::npos;
        }
        const std::size_t end    = doc.find( "-->", at );
        const std::size_t colon  = doc.find( ':', at );
        const std::size_t schema = doc.find( " schema=", at );
        return ( end != std::string_view::npos && schema < colon && colon < end ) ? end + 3 : std::string_view::npos;
    };
    const std::size_t prologAt = doc.substr( 0, root.openBegin ).find( kOpen );
    if( const std::size_t end = legendEnds( prologAt ); end != std::string_view::npos && end <= root.openBegin )
    {
        return { prologAt, end };
    }
    const std::size_t childAt = doc.find_first_not_of( " \n\r\t", root.openEnd );
    if( const std::size_t end = legendEnds( childAt ); end != std::string_view::npos )
    {
        return { childAt, end };
    }
    return { std::string_view::npos, std::string_view::npos };
}

// Does everything from `from` on consist of whitespace and whole comments (the XML epilog this layer may append a comment to)?
[[nodiscard]] inline bool epilogHoldsOnlyComments( std::string_view view, std::size_t from ) noexcept
{
    for( std::size_t at = view.find_first_not_of( " \n\r\t", from ); at != std::string_view::npos; )
    {
        const std::size_t commentEnd = view.substr( at ).starts_with( "<!--" ) ? view.find( "-->", at ) : std::string_view::npos;
        if( commentEnd == std::string_view::npos )
        {
            return false;
        }
        at = view.find_first_not_of( " \n\r\t", commentEnd + 3 );
    }
    return true;
}

[[nodiscard]] inline LegendLastOutcome moveLegendLast( std::string& doc )
{
    const CompactRootInfo root = findCompactRoot( doc );
    if( root.tag.empty() )
    {
        return LegendLastOutcome::NotApplicable;
    }
    const std::string_view view( doc );
    const auto [begin, end] = findLeadingLegend( view, root );
    // Where the root ends: its close tag, or the open tag itself when the root is self-closed (a rowless --quality-delta). Only
    // whitespace and whole comments may follow it (a data comment such as <!--history_policy ...--> is legal epilog), or there is no
    // one place that is "after the rows".
    const bool        selfClosed = root.openEnd >= 2 && view[ root.openEnd - 2 ] == '/';
    const std::string closeTag   = "</" + std::string( root.tag ) + ">";
    const std::size_t closeAt    = selfClosed ? root.openEnd : view.rfind( closeTag );
    const std::size_t rootEnd    = selfClosed || closeAt == std::string_view::npos ? closeAt : closeAt + closeTag.size();
    const bool        epilogOk   = rootEnd != std::string_view::npos && rootEnd >= root.openEnd && epilogHoldsOnlyComments( view, rootEnd );
    const bool inProlog = begin != std::string_view::npos && end <= root.openBegin;
    if( !epilogOk || begin == std::string_view::npos || ( !inProlog && selfClosed ) )
    {
        // an answer that already ends with its legend (an answer-first page) IS the --legend=last order: nothing to move, nothing refused
        const std::size_t tailLegend = view.rfind( "<!-- ripwire " );
        return tailLegend != std::string_view::npos && tailLegend > root.openEnd ? LegendLastOutcome::Last : LegendLastOutcome::NotApplicable;
    }
    // a prolog legend goes to the very end of the answer (after any epilog comment); a first-child legend to just before </root>
    const std::size_t docEnd = view.find_last_not_of( " \n\r\t" ) + 1;
    const std::string legend( view.substr( begin, end - begin ) );
    const std::size_t target = ( inProlog ? docEnd : closeAt ) - legend.size();   // offset after the erase below
    doc.erase( begin, legend.size() );
    doc.insert( target, legend );
    return LegendLastOutcome::Last;
}

// The HEAD of the document: the root's open tag plus its FIRST CHILD's open tag (the <ctx>-wrapped verbs —
// lego/skipped/notes — put their facts on the child). Completeness terms are read HERE, never from the whole
// payload: `at=` on a nonlocal-state <cell> row or `limit=` on a skipped <f> row are different attributes
// (a line, a size cap) and a legend that read them as provenance or paging would be a lie.
inline std::string_view compactDocHead( std::string_view doc, const CompactRootInfo& root ) noexcept
{
    if( root.openEnd == std::string_view::npos ) { return {}; }
    std::size_t i = root.openEnd;
    // skip comments between the root and its first child
    while( i < doc.size() )
    {
        if( doc.substr( i ).starts_with( "<!--" ) )
        {
            const std::size_t j = doc.find( "-->", i );
            i = j == std::string_view::npos ? doc.size() : j + 3;
        }
        else { break; }
    }
    std::size_t end = root.openEnd;
    if( i < doc.size() && doc[ i ] == '<' && i + 1 < doc.size() && std::isalpha( static_cast<unsigned char>( doc[ i + 1 ] ) ) )
    {
        const std::size_t j = doc.find( '>', i );
        end = j == std::string_view::npos ? doc.size() : j + 1;
    }
    return doc.substr( root.openBegin, end - root.openBegin );
}

// The root's FIRST CHILD open tag alone, or empty when the root has no child element. compactDocHead's span runs from the root to
// that tag and keeps the comments between them (lego/skipped/notes put their legends there), so the child's '<' is the span's LAST
// one: every comment ends before the child begins, and a tag spells '<' inside an attribute value as &lt;.
inline std::string_view compactFirstChildTag( std::string_view doc, const CompactRootInfo& root ) noexcept
{
    const std::string_view head    = compactDocHead( doc, root );
    const std::size_t      childAt = head.rfind( '<' );
    return childAt == std::string_view::npos || childAt == 0 ? std::string_view() : head.substr( childAt );
}

// Does `span` carry ` <attr>=<tail>`? Matched after a leading space, so `capped` never matches `hits_capped` and `bytes`
// never matches `fit_bytes`. The head reads a quoted attribute (tail `"`); the map header an unquoted field (no tail).
inline bool spanHasAttr( std::string_view span, std::string_view attr, std::string_view tail )
{
    std::string needle;
    needle.reserve( attr.size() + tail.size() + 2 );
    needle += ' ';
    needle.append( attr );
    needle += '=';
    needle.append( tail );
    return span.find( needle ) != std::string_view::npos;
}

// Any payload attribute ending in `_capped` (tests_capped=, importers_capped=, …) — their names, joined by '/'.
inline std::string payloadSubCapAttrs( std::string_view doc )
{
    std::string names;
    std::size_t i = 0;
    while( i < doc.size() )
    {
        if( doc.substr( i ).starts_with( "<![CDATA[" ) )
        {
            const std::size_t j = doc.find( "]]>", i );
            i = j == std::string_view::npos ? doc.size() : j + 3;
        }
        else if( doc.substr( i ).starts_with( "<!--" ) )
        {
            const std::size_t j = doc.find( "-->", i );
            i = j == std::string_view::npos ? doc.size() : j + 3;
        }
        else if( doc[ i ] == '<' )
        {
            const std::size_t j   = doc.find( '>', i );
            const std::string_view tag = doc.substr( i, j == std::string_view::npos ? doc.size() - i : j + 1 - i );
            std::size_t k = 0;
            while( ( k = tag.find( "_capped=\"", k ) ) != std::string_view::npos )
            {
                std::size_t b = k;
                while( b > 0 && ( std::isalnum( static_cast<unsigned char>( tag[ b - 1 ] ) ) || tag[ b - 1 ] == '_' ) ) { --b; }
                const std::string_view name = tag.substr( b, k + 7 - b );   // "…_capped"
                if( name != "hits_capped" )
                {
                    const std::string probe = "/" + std::string( name ) + "=";
                    if( ( "/" + names ).find( probe ) == std::string::npos )
                    {
                        if( !names.empty() ) { names += '/'; }
                        names.append( name );
                        names += '=';
                    }
                }
                k += 9;
            }
            i = j == std::string_view::npos ? doc.size() : j + 1;
        }
        else
        {
            const std::size_t j = doc.find( '<', i );
            i = j == std::string_view::npos ? doc.size() : j;
        }
    }
    return names;
}

// Is `tag` (one `<…>` span) an element named `name`? An empty name matches every element.
inline bool isElementNamed( std::string_view tag, std::string_view name ) noexcept
{
    if( name.empty() )
    {
        return true;
    }
    if( tag.size() < name.size() + 2 || tag[ 0 ] != '<' || tag.substr( 1, name.size() ) != name )
    {
        return false;
    }
    const char next = tag[ name.size() + 1 ];
    return next == ' ' || next == '/' || next == '>';
}

// Does the quoted value that opens `value` (up to its closing quote) list `item` as one whole comma-separated entry? An empty
// item accepts any value: only a valueItem term asks what the attribute holds rather than whether it is there.
// An item ending in ':' names a FAMILY of values and matches any entry it prefixes (BX1 FIX 2: "macro:" matches via="macro:NAME").
inline bool quotedValueListsItem( std::string_view value, std::string_view item ) noexcept
{
    if( item.empty() )
    {
        return true;
    }
    const bool             prefix = item.back() == ':';
    const std::string_view list   = value.substr( 0, value.find( '"' ) );
    std::size_t            begin  = 0;
    while( begin <= list.size() )
    {
        std::size_t end = list.find( ',', begin );
        if( end == std::string_view::npos )
        {
            end = list.size();
        }
        if( const std::string_view entry = list.substr( begin, end - begin ); entry == item || ( prefix && entry.starts_with( item ) ) )
        {
            return true;
        }
        begin = end + 1;
    }
    return false;
}

// The payload's tag walk: each `<…>` span outside comments and CDATA, in document order, until `stop(tag)` says true.
template <class Stop>
inline bool anyPayloadTag( std::string_view doc, Stop&& stop )
{
    std::size_t i = 0;
    while( i < doc.size() )
    {
        if( doc.substr( i ).starts_with( "<![CDATA[" ) )
        {
            const std::size_t j = doc.find( "]]>", i );
            i = j == std::string_view::npos ? doc.size() : j + 3;
        }
        else if( doc.substr( i ).starts_with( "<!--" ) )
        {
            const std::size_t j = doc.find( "-->", i );
            i = j == std::string_view::npos ? doc.size() : j + 3;
        }
        else if( doc[ i ] == '<' )
        {
            const std::size_t j = doc.find( '>', i );
            if( stop( doc.substr( i, j == std::string_view::npos ? doc.size() - i : j + 1 - i ) ) ) { return true; }
            i = j == std::string_view::npos ? doc.size() : j + 1;
        }
        else
        {
            const std::size_t j = doc.find( '<', i );
            i = j == std::string_view::npos ? doc.size() : j;
        }
    }
    return false;
}

// The value of attribute `name` in one printed tag or row (its escaped bytes; "" when absent).
inline std::string_view printedAttrOf( std::string_view row, std::string_view name )
{
    const std::string key = " " + std::string( name ) + "=\"";
    const std::size_t at  = row.find( key );
    if( at == std::string_view::npos )
    {
        return {};
    }
    const std::string_view v = row.substr( at + key.size() );
    return v.substr( 0, v.find( '"' ) );
}

// Row-level terms: does ANY tag outside comments/CDATA carry ` <attr>="`? With `onTag`, only a `<onTag …>` element counts; with
// `valueItem`, only a value that lists that item.
inline bool payloadHasAnyAttr( std::string_view doc, std::string_view attr, std::string_view onTag = {}, std::string_view valueItem = {} )
{
    std::string needle;
    needle.reserve( attr.size() + 3 );
    needle += ' ';
    needle.append( attr );
    needle += "=\"";
    return anyPayloadTag( doc, [ & ]( std::string_view tag ) {
        const std::size_t at = tag.find( needle );
        return at != std::string_view::npos && isElementNamed( tag, onTag ) && quotedValueListsItem( tag.substr( at + needle.size() ), valueItem );
    } );
}

// Does a TAG of `head` carry ` <attr>="`? compactDocHead's span keeps the comments between the root and its first child, and when
// this is asked they are the FULL-dialect legend prose, which defines an attribute by spelling it (`scrubbed="1" = a ]]> was
// split`). A substring test over the span read that definition as the attribute: every bundle-mode expand documented scrubbed=
// and redacted= with neither in the answer, and the ref posture, which recomputes the legend from the COMPACTED answer, then
// disagreed with what was written and kept the legend inline. The span is right (its other readers need the child's tag and the
// comments' position); the test was wrong. So it is the payload's own tag walk, run over the head alone.
inline bool headHasAttr( std::string_view head, std::string_view attr )
{
    return payloadHasAnyAttr( head, attr );
}

// The opener of the map header's data comment (serialize.h buildStats, its one emitter).
inline constexpr std::string_view kCompactMapHeaderOpener = "<!-- files=";

// The first comment outside CDATA that opens with `opener` (which itself starts `<!--`), or empty when the document has none. A
// well-formed document spells `<!--` raw only in a comment or a CDATA body, and a comment cannot hold `--`, so the first hit
// outside CDATA IS that comment.
inline std::string_view compactCommentOpenedBy( std::string_view doc, std::string_view opener ) noexcept
{
    for( std::size_t hit = doc.find( opener ); hit != std::string_view::npos; hit = doc.find( opener, hit + 1 ) )
    {
        const std::size_t cdataOpen = doc.rfind( "<![CDATA[", hit );
        const bool        isInCdata = cdataOpen != std::string_view::npos && doc.find( "]]>", cdataOpen ) > hit;
        if( !isInCdata )
        {
            const std::size_t close = doc.find( "-->", hit );
            return doc.substr( hit, close == std::string_view::npos ? doc.size() - hit : close + 3 - hit );
        }
    }
    return {};
}

// The map header comment (before the root, or trailing under order=stable), or empty when the document has none: every
// verb outside the map family and the bundles that embed it.
inline std::string_view compactMapHeader( std::string_view doc ) noexcept
{
    return compactCommentOpenedBy( doc, kCompactMapHeaderOpener );
}

// Does this document carry term `t`? An element-qualified term reads its element alone (the head can carry the same NAME
// as a different attribute); a map-header term reads the kept header's unquoted field too (Also) or instead (Only).
inline bool isCompletenessTermPresent( const CompactCompletenessTerm& t, std::string_view head, std::string_view doc, std::string_view mapHeader )
{
    if( t.mapHeader != MapHeaderRead::No && spanHasAttr( mapHeader, t.attr, {} ) )
    {
        return true;
    }
    if( t.mapHeader == MapHeaderRead::Only )
    {
        return false;
    }
    std::string_view attrs = t.unlessAttr;
    for( std::string_view rest = t.unlessTag; !rest.empty(); )   // each `|`-separated alternative: the row steps aside beside any
    {
        const std::size_t bar     = rest.find( '|' );
        const std::size_t attrBar = attrs.find( '|' );   // unlessAttr may pair an attribute with each alternative: `c|r` with `conf|shed`
        if( payloadHasAnyAttr( doc, attrs.substr( 0, attrBar ), rest.substr( 0, bar ) ) )
        {
            return false;
        }
        rest  = bar == std::string_view::npos ? std::string_view() : rest.substr( bar + 1 );
        attrs = attrBar == std::string_view::npos ? attrs : attrs.substr( attrBar + 1 );   // one attribute serves every alternative
    }
    if( !t.onTag.empty() )
    {
        return payloadHasAnyAttr( doc, t.attr, t.onTag, t.valueItem );
    }
    return headHasAttr( head, t.attr ) || ( t.wholeDoc && payloadHasAnyAttr( doc, t.attr ) );
}

// THE WITHHELD-MAP RECORD (L1 fix round, rv-r1-L1 MED-3). The default map's --token-budget gate replaces an over-budget map
// with ONE empty record, <r withheld_est_tokens= budget= withheld="1"/> (main.cpp finishTokenBudgetGate). It keeps the schema
// of the verb that asked (map, map-diff, metrics — compactlegendcheck D38), but it carries no row, so the map family's purpose
// line (<f>/<s>/<c> rows) described a shape it does not have, and the handoff reading of withheld= ("rows the budget cut")
// read as one row cut. The record's own reading replaces the purpose; withheld_est_tokens= is its unique mark (a map never
// carries it: the priced map says est_tokens=).
inline constexpr std::string_view kCompactWithheldMapPurpose =
    "the ranked map WITHHELD whole, no rows: withheld=1 marks this record, withheld_est_tokens= the map's price, over "
    "budget= (the token budget asked); rerun with a larger token budget, or max-tokens to shape a map that fits";

[[nodiscard]] inline bool isWithheldMapRecord( const CompactLegendSpec& spec, std::string_view head )
{
    return spec.rootTag == "r" && headHasAttr( head, "withheld_est_tokens" );
}

// The paging-window clause of one compact legend — " window: shown= … (capped=1 cut)." — or empty when the payload
// carries none of the window names. Split out of compactLegendText (lane r2-LO) so the ref posture (legenddict.h) can
// name the exact bytes the compact legend spends on it; the composition below is unchanged byte for byte.
inline std::string compactWindowClause( std::string_view head, std::string_view doc )
{
    std::string window;
    for( std::string_view a : kCompactPagingAttrs )
    {
        if( payloadHasAnyAttr( doc, a ) )
        {
            if( !window.empty() ) { window += ' '; }
            window.append( a );
            window += '=';
        }
    }
    for( std::string_view a : kCompactPagingHeadAttrs )
    {
        if( headHasAttr( head, a ) )
        {
            if( !window.empty() ) { window += ' '; }
            window.append( a );
            window += '=';
        }
    }
    if( window.empty() )
    {
        return {};
    }
    return " window: " + window + ( payloadHasAnyAttr( doc, "next_offset" ) ? " (capped=1 cut; next_offset= pastes as offset=)." : " (capped=1 cut)." );
}

// The sub-cap clause — " importers_capped=/…: 1 = cut." — or empty when no payload attribute ends in _capped.
inline std::string compactSubcapClause( std::string_view doc )
{
    std::string clause = payloadSubCapAttrs( doc );
    if( !clause.empty() )
    {
        clause.insert( clause.begin(), ' ' );
        clause += ": 1 = cut.";
    }
    return clause;
}

// THE TWO READING TABLES, ONE INDEX SPACE (merge of L1's second table with lane r2-LO's split-out helpers).
// compactLegendText reads the tool-wide completeness vocabulary first, then L1's key-qualified per-verb readings, so an
// index below kCompactTermCount names kCompactCompletenessTerms and any higher one names kCompactAttributeReadings.
// legenddict.h's entry ids ride this same order, which is why the concatenation lives here rather than in the composer.
inline constexpr std::size_t kCompactTermCount    = std::size( kCompactCompletenessTerms );
inline constexpr std::size_t kCompactReadingCount = kCompactTermCount + std::size( kCompactAttributeReadings );

[[nodiscard]] inline const CompactCompletenessTerm& compactReading( std::size_t i ) noexcept
{
    EXPECTS( i < kCompactReadingCount );
    return i < kCompactTermCount ? kCompactCompletenessTerms[ i ] : kCompactAttributeReadings[ i - kCompactTermCount ];
}

// The readings this document carries, as indices into that joint space, in table order. `key` is the answer's schema key:
// a key-qualified reading (L1's onKey) belongs to that verb alone, so passing the key gives EXACTLY the legend's own set.
// An EMPTY key applies no key filter and so returns a superset — which is all the `for` dialect's substring strip needs.
inline std::vector<std::uint16_t> compactPresentTerms( std::string_view head, std::string_view doc, std::string_view key = {} )
{
    static_assert( kCompactReadingCount < 0xFFFFu, "reading indices are 16-bit" );
    std::vector<std::uint16_t> present;
    const std::string_view mapHeader = compactMapHeader( doc );
    for( std::size_t i = 0; i < kCompactReadingCount; ++i )
    {
        const CompactCompletenessTerm& t = compactReading( i );
        const bool keyMatches = t.onKey.empty() || key.empty() || t.onKey == key;
        if( keyMatches && isCompletenessTermPresent( t, head, doc, mapHeader ) )
        {
            present.push_back( static_cast<std::uint16_t>( i ) );
        }
    }
    return present;
}

// The opener every compact legend starts with: "<!-- ripwire KEY schema=ripwire.KEY/v1: ".
inline std::string compactLegendOpener( const CompactLegendSpec& spec )
{
    std::string out = "<!-- ripwire ";
    out.append( spec.key );
    out += " schema=ripwire.";
    out.append( spec.key );
    out += "/v1: ";
    return out;
}

// The compact legend for one document: schema id, purpose, paging window, sub-caps, and every present reading.
inline std::string compactLegendText( const CompactLegendSpec& spec, std::string_view head, std::string_view doc )
{
    std::string out;
    out.reserve( 400 );
    out += compactLegendOpener( spec );
    out.append( isWithheldMapRecord( spec, head ) ? kCompactWithheldMapPurpose : spec.purpose );
    out += '.';
    // the paging window, one clause, present names only
    out += compactWindowClause( head, doc );
    out += compactSubcapClause( doc );
    for( const std::uint16_t i : compactPresentTerms( head, doc, spec.key ) )
    {
        out += ' ';
        const auto& term = compactReading( i );
        if( term.attr == "declined_calls" && compactCommentOpenedBy( doc, "<!-- ripwire callers/callees:" ).find( "ordinary Elixir call candidates in inert quote AST" ) != std::string_view::npos )
        {
            out += "declined_calls=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry; inert sites have no target candidates or uses rows";
        }
        else if( term.attr == "declined" && !compactCommentOpenedBy( doc, "<!-- hdr:declined=also-counts-ordinary-Elixir-call-sites-inside-inert-quote-AST" ).empty() )
        {
            out += "declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry";
        }
        else
        {
            out.append( term.reading );
        }
        out += '.';
    }
    // #60: the module-scope owner is the one kind that arrives under a dozen different spellings —
    // <s t="modscope">, a columnar <kind> array item, <h n=>, <edge caller=>, <u sym=>, <c n=>, <t t=> —
    // so keying this reading on an element or an attribute would have to enumerate them and would miss the
    // next one. It keys on the NAME instead, which every surface escapes identically and which no source
    // identifier can collide with (angle brackets are not a legal identifier in any indexed language).
    // Present-only like every reading above: a document without such a row pays 0 bytes. It sits outside
    // compactPresentTerms deliberately — that function answers "which TERM-TABLE rows are present", and this
    // reading is not one of them (test/compactlegendcheck.sh arm (S) proves it live instead of by a row).
    // NOT A TERM ROW IS NOT "NOT A DEFINITION": it is a legend-dictionary entry all the same (legenddict.h
    // kNameReadingEntries). For a day it was not, and every answer that took the ref posture dropped this
    // sentence while the dictionary its pointer names had no line for it — test/legendhavecheck.sh arm (M).
    // A reading added here by hand must be added there too, or reduceCompactLegend keeps the answer inline — and
    // that function repeats this very scan, so the two must stay the same expression (its rebuild check catches a
    // drift: the answer stays inline, disclosed).
    if( doc.find( kModScopeEscapedName ) != std::string_view::npos )
    {
        out += ' ';
        out.append( kCompactModScopeReading );
        out += '.';
    }
    out += " -->";
    return out;
}

// ── the roster closure (lane r2-LO) ──────────────────────────────────────────────────────────────────────────
// Does any comment of `doc` outside CDATA spell `attr=` (the definitional form every legend here uses)?
inline bool commentsSpellAttr( std::string_view doc, std::string_view attr )
{
    std::string needle( attr );
    needle += '=';
    std::size_t i = 0;
    while( i < doc.size() )
    {
        const std::size_t cdata   = doc.find( "<![CDATA[", i );
        const std::size_t comment = doc.find( "<!--", i );
        if( comment == std::string_view::npos )
        {
            return false;
        }
        if( cdata != std::string_view::npos && cdata < comment )
        {
            const std::size_t j = doc.find( "]]>", cdata );
            i = j == std::string_view::npos ? doc.size() : j + 3;
            continue;
        }
        const std::size_t close = doc.find( "-->", comment );
        const std::string_view text = doc.substr( comment, close == std::string_view::npos ? doc.size() - comment : close - comment );
        for( std::size_t at = text.find( needle ); at != std::string_view::npos; at = text.find( needle, at + 1 ) )
        {
            const char before = at == 0 ? ' ' : text[ at - 1 ];
            if( !std::isalnum( static_cast<unsigned char>( before ) ) && before != '_' )
            {
                return true;
            }
        }
        i = close == std::string_view::npos ? doc.size() : close + 3;
    }
    return false;
}

// A NATIVE-legend answer (one this layer does not rewrite: the MCP `for` bundle) that carries a completeness attribute
// its own legend never spells gets that attribute's compact reading, in ONE comment after the comments that open the
// root. The class it closes, generally: a completeness attribute riding an answer undefined — found on MCP `for` as
// at= (stamped on the root, defined nowhere), ccx= (cx= alone was read) and next= (on the r=1 row). On a compact answer
// it is a no-op by construction: compactLegendText reads every present term. Returns whether anything was added.
// LEGEND-G-BLIND (2026-11-11), two corrections. The readings are the `for` key's (kRosterClosureKey): a key-qualified reading
// belongs to that verb alone, and with no key the MCP `for` bundle was handed from-trace's "task=: the trace source this bundle
// maps". And "spelled" means spelled in the LEGEND the reader meets first (the comments before the first row), not anywhere in
// the answer: a clause inside a later block (the body slot's via="name" note) does not define a <c via=> row the head legend serves.
inline constexpr std::string_view kRosterClosureKey = "for";   // the one native-legend answer this closes (mcpverbs.h)
inline bool closeRosterGaps( std::string& doc )
{
    const CompactRootInfo root = findCompactRoot( doc );
    if( root.tag.empty() )
    {
        return false;
    }
    const std::string_view view = doc;
    // After the comments that follow the root's open tag (the legend a reader meets first), before the first row.
    std::size_t at = root.openEnd;
    while( view.substr( at ).starts_with( "<!--" ) )
    {
        const std::size_t close = view.find( "-->", at );
        if( close == std::string_view::npos )
        {
            break;
        }
        at = close + 3;
    }
    const std::string_view legend = view.substr( 0, at );
    std::string add;
    for( const std::uint16_t i : compactPresentTerms( compactDocHead( view, root ), view, kRosterClosureKey ) )
    {
        // compactPresentTerms returns a JOINT index over both reading tables, so it is resolved by compactReading and
        // never by subscripting the first table — which is only 92 long and would be read past for every key-qualified
        // reading the second table holds.
        const CompactCompletenessTerm& t = compactReading( i );
        // the same whole-name test for what this pass already added: "in=" must not read as "n=" spelled
        if( !commentsSpellAttr( legend, t.attr ) && !commentsSpellAttr( "<!--" + add + "-->", t.attr ) )
        {
            add += ' ';
            add.append( t.reading );
            add += '.';
        }
    }
    if( add.empty() )
    {
        return false;
    }
    doc.insert( at, "<!--" + add + " -->" );
    return true;
}

// ── the root finder + the rewrite ─────────────────────────────────────────────────────────────────────────

// The spec for (root tag, hint). A hint names the key when the root is shared (`r`, `ctx`); an empty hint
// takes the first entry for the tag. nullptr ⇒ this root has no compact legend.
inline const CompactLegendSpec* findCompactSpec( std::string_view rootTag, std::string_view hint ) noexcept
{
    const CompactLegendSpec* first = nullptr;
    for( const CompactLegendSpec& s : kCompactLegendSpecs )
    {
        if( s.rootTag != rootTag ) { continue; }
        if( !hint.empty() && s.key == hint ) { return &s; }
        if( first == nullptr ) { first = &s; }
    }
    return first;
}

enum class CompactOutcome : std::uint8_t
{
    Rewritten,      // compact legend applied
    AlreadyCompact, // a native compact root (schema= present) this table does not know — left alone
    NotXml,         // no root element — nothing to compact
    UnknownRoot,    // an XML root this table does not know — nothing honest to say, so nothing changes
};

// Rewrite `doc` in place: prose comments out, ONE compact legend in (at the position of the first prose
// comment, or right after the root open tag when the full dialect had none), schema= on the root.
// ── THE PRICE FOLLOWS THE BYTES (L1, 2026-09-19) ─────────────────────────────────────────────────────────
// A document's est_tokens= prices what its emitter WROTE, and this layer then takes the prose legend out of it — so,
// unrepriced, a compacted answer carried the FULL dialect's price: --connect on this repo priced 1,200 tokens for
// 1,037 delivered bytes (attrvocabcheck §4, truth ~414). While compact was opt-in that was waved through as "an
// upper bound under compact"; with compact the CLI default (and the MCP default since M1) the bound was ~3x on the
// small answers compact exists for, and a caller budgeting on it pages or refuses an answer that fits.
//
// The rewrite changes MARKUP only (prose comments out; one legend and schema= in; rows, attributes and CDATA bodies
// untouched), so the price moves by the net markup bytes. REMOVED bytes are priced at the document's OWN average
// rate (bytes / est_tokens): the emitter priced its markup at a per-corpus rate (2.36..2.55 B/token) and any bodies
// at 3.80, so the average is never BELOW the markup rate the legend was charged at — removing at the average takes
// out at most the legend's true tokens, never more, and for a body-free document it is exact. ADDED bytes (a compact
// legend longer than the prose it replaced — rare) are priced at the DENSEST markup rate (kMinBytesPerToken, 2.36;
// main.cpp static_asserts the two agree), the most tokens a byte can cost. Both directions round toward over-reading,
// so the repriced number never under-reads the document and the compact reading "price as emitted (an upper bound
// under compact)" stays true as written — now a tight bound. Two places carry a price: the priced root (M11) and the
// map header's data field (est_tokens= rides there alone under order=stable). Each is moved from its OWN value. A
// document with no price keeps none.
inline constexpr double kCompactRepriceDensestBytesPerToken = 2.36;

// The repriced value of one est_tokens= field whose document went from fullBytes to compactBytes.
[[nodiscard]] inline long long compactRepricedTokens( long long oldTokens, std::size_t fullBytes, std::size_t compactBytes ) noexcept
{
    EXPECTS( oldTokens > 0 && fullBytes > 0, "a priced document has bytes and a positive price" );
    if( compactBytes <= fullBytes )
    {
        // The document's average rate, QUANTISED to the nearest 0.05 B/token: a price must not move with bytes the rewrite
        // did not touch (runtracecheck (G2): duration_ms="9" vs "1064" is 3 bytes of digits, and an exact ratio turned that
        // into a one-token price change). Nearest, not up: a document priced at exactly 2.50 (--pr-context) reprices exactly
        // (prbudgetcheck #9 recounts to +/-1); the rounding moves the rate by at most 0.025, about 1%.
        const double    rate    = std::round( double( fullBytes ) / double( oldTokens ) * 20.0 ) / 20.0;
        const double    removed = double( fullBytes - compactBytes ) / rate;
        const long long next    = oldTokens - static_cast<long long>( removed );   // floor: the fewest tokens removed
        return next > 0 ? next : 1;
    }
    const double    added = double( compactBytes - fullBytes ) / kCompactRepriceDensestBytesPerToken;
    const long long whole = static_cast<long long>( added );
    return oldTokens + ( double( whole ) < added ? whole + 1 : whole );   // ceil: the most tokens added
}

// Reprice the first ` est_tokens=` field (optionally quoted) inside [begin, end) of `doc`. The key must start an
// attribute/field (preceded by a space) so withheld_est_tokens= is never read as the price. Returns false when the
// span carries no such field or its value is not a plain integer (a "~N" spelling is not a price this layer moves).
inline bool repriceEstTokensIn( std::string& doc, std::size_t begin, std::size_t end, std::size_t fullBytes, std::size_t compactBytes )
{
    constexpr std::string_view kKey = "est_tokens=";
    std::size_t k = doc.find( kKey, begin );
    while( k != std::string::npos && k < end && k > 0 && doc[ k - 1 ] != ' ' )
    {
        k = doc.find( kKey, k + 1 );
    }
    if( k == std::string::npos || k >= end )
    {
        return false;
    }
    std::size_t d = k + kKey.size();
    if( d < end && doc[ d ] == '"' ) { ++d; }
    std::size_t e = d;
    while( e < end && std::isdigit( static_cast<unsigned char>( doc[ e ] ) ) ) { ++e; }
    long long oldTokens = 0;
    if( e == d || std::from_chars( doc.data() + d, doc.data() + e, oldTokens ).ec != std::errc() || oldTokens <= 0 )
    {
        return false;
    }
    const long long newTokens = compactRepricedTokens( oldTokens, fullBytes, compactBytes );
    ENSURES( newTokens > 0, "a delivered document is never priced at zero tokens" );
    doc.replace( d, e - d, std::to_string( newTokens ) );
    return true;
}

// ── THE BUDGET LEDGER IS DATA (L1, 2026-09-19) ──────────────────────────────────────────────────────────────────
// --pack-task ends its legend comment with a pipe-separated LEDGER of what the budget did to each section:
// "budget=3186 bytes (1500-token target, ceiling 3540) | ranking: capped | bodies: kept 1 of 6 (capped) | callers:
// omitted (budget) | notes: none | tests: none | far: omitted (budget) | task_echo: dropped (ceiling)". Some of those
// facts ride attributes too (<sigs capped=>, <bodies shown= total=>), but "callers: omitted (budget)" and "far: omitted
// (budget)" are a SECTION the budget cut whole, and no attribute states it — dropping the ledger with the prose would
// have hidden a cut (METHODOLOGY §9.3: never cut silently). So when a prose comment carries the ledger, its ledger
// survives compaction verbatim as its own data comment, `<!-- ledger: budget=… -->`, in the comment's place. The shape
// is --pack-task's (packtask.h builds it: "budget=N bytes (T-token target, ceiling C) | …" to the comment's end);
// a comment without it contributes nothing.
//
// THE SAME RULE, TWO MORE SHAPES (L1 fix round, rv-r1-L1 MED-1/MED-2; owner ruling: compact shortens the DICTIONARY, never
// a disclosure). --from-trace states the ceiling it ACTUALLY applied in one sentence of its prose legend (tracelocus.h:
// "budget=N bytes (allowance M bytes = ceiling + the single-entry overshoot a whole first signature costs).") and no
// attribute carries M; --notes' only statement of its counts is the prose header "ripwire field notes: notes=N targets=N
// dangling=N (…)" (main.cpp), and the <notes> root carries no attribute. Both are kept as data: the trace ledger to its
// closing parenthesis, the notes counts as `<!-- notes=N targets=N dangling=N -->` (their readings ride the notes purpose).
inline std::string compactKeptLedger( std::string_view comment )
{
    constexpr std::string_view kClose = " -->";
    if( !comment.ends_with( kClose ) )
    {
        return {};
    }
    constexpr std::string_view kNotesOpen = "<!-- ripwire field notes: ";
    if( comment.starts_with( kNotesOpen ) )
    {
        const std::string_view rest   = comment.substr( kNotesOpen.size() );
        const std::size_t      counts = rest.find( " (" );
        return counts == std::string_view::npos || !rest.starts_with( "notes=" ) ? std::string()
                                                                                 : "<!-- " + std::string( rest.substr( 0, counts ) ) + " -->";
    }
    constexpr std::string_view kOpen = " budget=";
    for( std::size_t at = comment.find( kOpen ); at != std::string_view::npos; at = comment.find( kOpen, at + 1 ) )
    {
        std::size_t d = at + kOpen.size();
        const std::size_t digits = d;
        while( d < comment.size() && std::isdigit( static_cast<unsigned char>( comment[ d ] ) ) ) { ++d; }
        const std::string_view rest = comment.substr( d );
        if( d == digits || !rest.starts_with( " bytes (" ) )
        {
            continue;
        }
        const std::size_t shape = rest.find( "-token target, ceiling " );
        if( shape != std::string_view::npos && shape <= 40 )
        {
            const std::string_view ledger = comment.substr( at + 1, comment.size() - kClose.size() - ( at + 1 ) );
            return "<!-- ledger: " + std::string( ledger ) + " -->";
        }
        if( rest.starts_with( " bytes (allowance " ) )
        {
            const std::size_t close = rest.find( ')' );
            if( close != std::string_view::npos )
            {
                return "<!-- ledger: " + std::string( comment.substr( at + 1, d - ( at + 1 ) ) ) + std::string( rest.substr( 0, close + 1 ) ) + " -->";
            }
        }
    }
    return {};
}

// LEGEND-PRESENT-ALL (0.7.1): the map's named-type comments (serialize.h kNamedTypeMapLegend, kCppAliasMapLegend) are written
// when the CORPUS has such a symbol, and they stay as data in this dialect because which one applies is a LANGUAGE fact no term row
// can read. Under compact each rides only a page that prints a row of one of its kinds (t="type|alias|functype") IN ITS LANGUAGE:
// a --top-k page whose rows are all functions carries neither, and a page of C++ alias rows does not carry the Go comment (C++ and
// Go share the alias/functype kinds). The language split is the emitter's own (serialize.h typeKindLegend): the C++ comment reads
// rows of a LangFacts::aliasTargetDefs language, the Go one every other. The full dialect keeps them as written.
struct RowKindComment
{
    std::string_view                opener;
    std::array<std::string_view, 3> kinds;             // t= values, empty = unused
    bool                            aliasTargetLang;   // the row's language has LangFacts::aliasTargetDefs (C++), or not (Go)
};
inline constexpr RowKindComment kRowKindComments[] =
{
    { "<!-- t=type|alias|functype=a-Go-named-type", { "type", "alias", "functype" }, false },
    { "<!-- t=alias|functype-in-C++", { "alias", "functype", {} }, true },
};

// Does the page print a row of one of `k`'s kinds in `k`'s language? A row's file is its own p= (less any :line) or else its
// enclosing <f p=>; a kind row whose file is unknown counts for every language (keeping a comment is the safe side).
[[nodiscard]] inline bool pagePrintsKindRow( std::string_view doc, const RowKindComment& k )
{
    std::string_view filePath;
    return anyPayloadTag( doc, [ & ]( std::string_view tag ) {
        if( isElementNamed( tag, "f" ) )
        {
            filePath = printedAttrOf( tag, "p" );
            return false;
        }
        if( tag.starts_with( "</f>" ) )
        {
            filePath = {};
            return false;
        }
        const std::string_view kind = printedAttrOf( tag, "t" );
        if( kind.empty() || std::ranges::find( k.kinds, kind ) == k.kinds.end() )
        {
            return false;
        }
        const std::string_view ownPath = printedAttrOf( tag, "p" );
        std::string_view       path    = ownPath.empty() ? filePath : ownPath;
        const std::size_t slash = path.rfind( '/' );
        path = path.substr( 0, path.find( ':', slash == std::string_view::npos ? 0 : slash + 1 ) );   // a row's p= may carry :line
        return path.empty() || langFacts( langOfPath( path ) ).aliasTargetDefs == k.aliasTargetLang;
    } );
}

[[nodiscard]] inline bool isRowlessKindComment( std::string_view comment, std::string_view doc )
{
    for( const RowKindComment& k : kRowKindComments )
    {
        if( comment.starts_with( k.opener ) )
        {
            return !pagePrintsKindRow( doc, k );
        }
    }
    return false;
}

// `priceBasisBytes`: the size of the document its est_tokens= was PRICED for, when that is not `doc` itself — the
// over_ceiling settle below removes a label from the original after its emitter priced it (0 = doc.size()).
inline CompactOutcome applyCompactDialectOnce( std::string& doc, std::string_view hint, std::size_t priceBasisBytes = 0 )
{
    const CompactRootInfo root = findCompactRoot( doc );
    if( root.tag.empty() ) { return CompactOutcome::NotXml; }
    // …and the ROOT says which serving this is, for the one verb that has two (see the expand rows above).
    //
    // THE ROOT TAG, NOT THE DOCUMENT (CodeRabbit 5216..., PR #215). This searched the WHOLE document, and an
    // --expand BUNDLE carries its bodies as CDATA: any body that merely MENTIONS the literal `mode="whole-file"`
    // — a gate script that greps for it, a doc that quotes it, this repository's own test/scroundtripcheck.sh —
    // selected the expand-file legend for a document made of <bodies>/<b>/<calls>. REPRODUCED on a 400-function
    // Python fixture whose first body holds the string: the root printed mode="bundle" reason="bundle 1957B <=
    // file 11844B" and served <bodies>, under a legend reading `<src p= sym=>; <s n= sc= l=/>`. That is the very
    // defect the expand-file row exists to fix, pointed the other way — a legend describing a shape the document
    // does not contain. The serving mode is a ROOT ATTRIBUTE and is read only there.
    std::string_view       effectiveHint = hint;
    const std::string_view rootOpen      = std::string_view( doc ).substr( root.openBegin, root.openEnd - root.openBegin );
    if( hint == "expand" && rootOpen.find( " mode=\"whole-file\"" ) != std::string_view::npos )
    {
        effectiveHint = "expand-file";
    }
    // the candidate page (#294/PR #362): explore/pack_task answer it under the pack-task hint, but the
    // page is its OWN document shape (root <sigs>, the above_cliff mark) with its own spec row — the
    // same root-attribute adjustment shape as the expand/whole-file row above.
    if( hint == "pack-task" && rootOpen.find( " above_cliff=\"" ) != std::string_view::npos )
    {
        effectiveHint = "candidate-page";
    }
    const CompactLegendSpec* spec = findCompactSpec( root.tag, effectiveHint );
    if( spec == nullptr ) { return root.hasSchema ? CompactOutcome::AlreadyCompact : CompactOutcome::UnknownRoot; }
    const bool rootCarriesRoute = rootOpen.find( " route=\"" ) != std::string_view::npos;

    // pass 1: the legend text is computed from the ORIGINAL document (payload attributes are unchanged by the
    // rewrite, so scanning before or after is the same; before keeps the two passes independent)
    const std::string legend = compactLegendText( *spec, compactDocHead( doc, root ), doc );

    // pass 2: copy, dropping prose comments; remember where the first one stood
    std::string out;
    out.reserve( doc.size() + legend.size() + 40 );
    std::size_t firstProseAt = std::string::npos;
    std::size_t i = 0;
    const std::size_t n = doc.size();
    std::size_t rootOpenBeginInOut = std::string::npos;
    while( i < n )
    {
        if( std::string_view( doc ).substr( i ).starts_with( "<![CDATA[" ) )
        {
            const std::size_t j = doc.find( "]]>", i );
            const std::size_t e = j == std::string::npos ? n : j + 3;
            out.append( doc, i, e - i );
            i = e;
        }
        else if( std::string_view( doc ).substr( i ).starts_with( "<!--" ) )
        {
            const std::size_t j = doc.find( "-->", i );
            const std::size_t e = j == std::string::npos ? n : j + 3;
            const std::string_view comment( doc.data() + i, e - i );
            // L1: the router note is prose only where the root restates it as route= (--for); on a root with no
            // route= (--query's map) it is the ONE carrier of the route decision and its anchors, so it stays.
            const bool soleRouteCarrier = comment.starts_with( "<!-- routed: " ) && !rootCarriesRoute;
            if( isCompactProseComment( comment ) && !soleRouteCarrier )
            {
                if( firstProseAt == std::string::npos ) { firstProseAt = out.size(); }
                out += compactKeptLedger( comment );   // the budget ledger's FACTS survive the prose (empty when none)
            }
            else if( !isRowlessKindComment( comment, doc ) )   // LEGEND-PRESENT-ALL: a kind's comment no row on this page needs is dropped
            {
                out.append( comment );
            }
            i = e;
        }
        else if( i == root.openBegin )
        {
            // the root open tag, with schema= spliced right after the name
            rootOpenBeginInOut = out.size();
            out.append( doc, i, root.nameEnd - i );
            if( !root.hasSchema )   // a native compact root (grep/slice) already carries its id
            {
                out += " schema=\"ripwire.";
                out.append( spec->key );
                out += "/v1\"";
            }
            out.append( doc, root.nameEnd, root.openEnd - root.nameEnd );
            i = root.openEnd;
        }
        else
        {
            std::size_t j = doc.find( '<', i + 1 );
            if( j == std::string::npos ) { j = n; }
            // never skip past the root open tag or a construct we must inspect
            if( root.openBegin > i && root.openBegin < j ) { j = root.openBegin; }
            out.append( doc, i, j - i );
            i = j;
        }
    }
    // A document whose full dialect had NO prose comment (--scan-skills, the withheld-map record <r … withheld="1"/>, which is
    // self-closing and has no inside at all) gets its legend in FRONT of the root, where a reader meets it first — as the
    // leading legend every other verb opens with — instead of inside or after the root (L1 fix round, MED-3/HIGH-1).
    const std::size_t at = firstProseAt != std::string::npos ? firstProseAt
                         : ( rootOpenBeginInOut != std::string::npos ? rootOpenBeginInOut : out.size() );
    out.insert( at, legend );
    // the price follows the bytes (see compactRepricedTokens): the root's est_tokens=, then the map header's field
    const std::size_t compactBytes = out.size();
    const std::size_t pricedBytes  = priceBasisBytes > 0 ? priceBasisBytes : doc.size();
    if( compactBytes != pricedBytes )
    {
        const CompactRootInfo outRoot = findCompactRoot( out );
        if( !outRoot.tag.empty() )
        {
            repriceEstTokensIn( out, outRoot.openBegin, outRoot.openEnd, pricedBytes, compactBytes );
        }
        const std::string_view header = compactMapHeader( out );
        if( !header.empty() )
        {
            const std::size_t hb = static_cast<std::size_t>( header.data() - out.data() );
            repriceEstTokensIn( out, hb, hb + header.size(), pricedBytes, compactBytes );
        }
    }
    doc.swap( out );
    return CompactOutcome::Rewritten;
}

// ── over_ceiling= FOLLOWS THE PRICE (L1, 2026-09-19) ──────────────────────────────────────────────────────
// over_ceiling="1" says est_tokens exceeds a ceiling THE ROOT NAMES (budget_tokens= / max_tokens=; verbs_for.h F2,
// the same predicate on --pack-task). The emitter decided it on the FULL document's price; once the layer reprices
// the compacted answer (compactRepricedTokens) the label can be stale — --pack-task at --token-budget=1200 printed
// est_tokens="1111" over_ceiling="1" (w3fixbudgetcheck's biconditional, red). So the compacted root is read back:
// if the label disagrees with the repriced number against the ceilings the root names, the ORIGINAL document's label
// is corrected and it is compacted again — the legend is built from the document, so its over_ceiling= reading
// appears exactly when the attribute does. Removing the label only shrinks the answer and adding it only grows it,
// so one correction settles it. A root that names no ceiling is never touched.
[[nodiscard]] inline std::size_t rootUnsignedAttr( std::string_view rootOpen, std::string_view name ) noexcept
{
    const std::string key = " " + std::string( name ) + "=\"";
    const std::size_t at  = rootOpen.find( key );
    if( at == std::string_view::npos )
    {
        return 0;
    }
    std::size_t value = 0;
    const char* first = rootOpen.data() + at + key.size();
    const char* last  = rootOpen.data() + rootOpen.size();
    return std::from_chars( first, last, value ).ec == std::errc() ? value : 0;
}

// The kept --pack-task ledger's last rung clause (packtask.h kNotes.overCeiling: " | over_ceiling: … no section left to trim")
// states the same verdict as the label. When the settle removes the label, the clause goes with it, or the default answer
// carries two facts that disagree (rv-r1-L1 MED-4: a settled root with no over_ceiling= beside a ledger saying the floor is
// over). The clause runs to the next " | " field or the comment's end.
inline void eraseLedgerOverCeilingClause( std::string& doc )
{
    constexpr std::string_view kClause = " | over_ceiling: ";
    const std::size_t at = doc.find( kClause );
    if( at == std::string::npos )
    {
        return;
    }
    const std::size_t nextField = doc.find( " | ", at + kClause.size() );
    const std::size_t close     = doc.find( " -->", at + kClause.size() );
    const std::size_t end       = std::min( nextField, close );
    if( end != std::string::npos )
    {
        doc.erase( at, end - at );
    }
}

// Returns true when `original`'s root label was corrected (the caller compacts it again).
// forbudget-soft: `budgetIsSoft` — the caller knows (out of band, never from the document's text, which echoes the task
// verbatim) that this answer's budget_tokens= is a SOFT target the caller passed (the task lenses' explicit budget, owner
// decision 2026-10-14): est_tokens may exceed it by contract, so only max_tokens= is judged here.
inline bool settleOverCeilingLabel( std::string& original, std::string_view compacted, bool budgetIsSoft = false )
{
    constexpr std::string_view kLabel = " over_ceiling=\"1\"";
    const CompactRootInfo outRoot = findCompactRoot( compacted );
    const CompactRootInfo inRoot  = findCompactRoot( original );
    if( outRoot.tag.empty() || inRoot.tag.empty() )
    {
        return false;
    }
    const std::string_view outOpen = compacted.substr( outRoot.openBegin, outRoot.openEnd - outRoot.openBegin );
    const std::size_t budget = budgetIsSoft ? 0u : rootUnsignedAttr( outOpen, "budget_tokens" );
    const std::size_t maxTok = rootUnsignedAttr( outOpen, "max_tokens" );
    const std::size_t est    = rootUnsignedAttr( outOpen, "est_tokens" );
    if( ( budget == 0 && maxTok == 0 ) || est == 0 )
    {
        return false;   // no named ceiling, or no price: nothing this rule can judge
    }
    const bool shouldBeOver = ( budget > 0 && est > budget ) || ( maxTok > 0 && est > maxTok );
    const std::string_view inOpen = std::string_view( original ).substr( inRoot.openBegin, inRoot.openEnd - inRoot.openBegin );
    // --pr-context states the same fact in its own vocabulary: truncated="…;budget-floor-exceeded" (prcontext.h) says
    // even the smallest renderable document is over max_tokens=. Once the compacted answer fits, that claim is false.
    // Two spellings: appended to a trim level (";budget-floor-exceeded"), or the whole value on a clean tree whose
    // floor alone was over (truncated="budget-floor-exceeded") — there the attribute goes, and its reading with it.
    constexpr std::string_view kFloorToken = ";budget-floor-exceeded";
    constexpr std::string_view kFloorAttr  = " truncated=\"budget-floor-exceeded\"";
    if( !shouldBeOver && outOpen.find( "budget-floor-exceeded" ) != std::string_view::npos )
    {
        for( const std::string_view spelling : { kFloorAttr, kFloorToken } )
        {
            const std::size_t at = inOpen.find( spelling );
            if( at != std::string_view::npos )
            {
                original.erase( inRoot.openBegin + at, spelling.size() );
                return true;
            }
        }
    }
    const bool isOver = outOpen.find( kLabel ) != std::string_view::npos;
    if( shouldBeOver == isOver )
    {
        return false;
    }
    if( isOver )
    {
        const std::size_t at = inOpen.find( kLabel );
        if( at == std::string_view::npos )
        {
            return false;   // the label was not the emitter's (never happens: the layer adds no attribute but schema=)
        }
        original.erase( inRoot.openBegin + at, kLabel.size() );
        eraseLedgerOverCeilingClause( original );
        return true;
    }
    const std::size_t estAt = inOpen.find( " est_tokens=\"" );
    if( estAt == std::string_view::npos )
    {
        return false;
    }
    const std::size_t estEnd = inOpen.find( '"', estAt + 13 );
    if( estEnd == std::string_view::npos )
    {
        return false;
    }
    original.insert( inRoot.openBegin + estEnd + 1, kLabel );
    return true;
}

inline CompactOutcome applyCompactDialect( std::string& doc, std::string_view hint, bool budgetIsSoft = false )
{
    std::string       original    = doc;
    const std::size_t pricedBytes = doc.size();   // what the emitter's est_tokens= describes
    CompactOutcome    outcome     = applyCompactDialectOnce( doc, hint );
    if( outcome == CompactOutcome::Rewritten && settleOverCeilingLabel( original, doc, budgetIsSoft ) )
    {
        doc = original;
        outcome = applyCompactDialectOnce( doc, hint, pricedBytes );
        ENSURES( outcome == CompactOutcome::Rewritten, "a label correction never changes whether the root has a compact dialect" );
    }
    // NOT moved here: --expand's reason="file NB < bundle MB". Both numbers are the FULL dialect's prices of the two
    // candidates the M6 choice compared (main.cpp chooseExpandServe), and moving only the served one made the stated
    // comparison false ("file 1292B < bundle 1267B", expandmodecheck (4c)); the choice itself is made on full-dialect
    // prices — recorded in the L1 lane report as a found item, not papered over with one corrected number.
    return outcome;
}

// ── THE DELIVERED PRICE, ASKED BEFORE THE CUT (L1 fix round, rv-r1-L1 MED-4) ────────────────────────────────────────
// Emitters trim to a budget BEFORE this layer runs, so a trim ladder that prices its candidates as written prices the full
// dialect's prose — prose a compact-posture run never delivers. --pr-context=REF --token-budget=4000 delivered 1,977 tokens
// at trim_level=4 while the full answer fit 3,951 of 4,000 with the same rows: the default cut files that fit. An emitter
// running under the compact posture asks THIS for the price the root will print once the layer has compacted the candidate
// (the same rewrite, reprice and over_ceiling settle), and trims against that. Returns 0 when the candidate has no price the
// layer would print (not XML, no compact dialect, no est_tokens=): the caller then keeps its own number.
[[nodiscard]] inline std::size_t compactDeliveredEstTokens( std::string_view candidate, std::string_view hint )
{
    EXPECTS( !candidate.empty(), "a trim ladder prices a rendered candidate, never an empty one" );
    std::string doc( candidate );
    if( applyCompactDialect( doc, hint ) != CompactOutcome::Rewritten )
    {
        return 0;
    }
    const CompactRootInfo root = findCompactRoot( doc );
    return root.tag.empty() ? 0 : rootUnsignedAttr( std::string_view( doc ).substr( root.openBegin, root.openEnd - root.openBegin ), "est_tokens" );
}

// …and the delivered SIZE, for the emitters whose ladders compare bytes against a byte ceiling (--pack-task's header rungs,
// --from-trace's section floor). 0 under the same conditions as above.
[[nodiscard]] inline std::size_t compactDeliveredBytes( std::string_view candidate, std::string_view hint )
{
    std::string doc( candidate );
    return applyCompactDialect( doc, hint ) == CompactOutcome::Rewritten ? doc.size() : 0;
}

// …or, where the dialect has nothing to rewrite (0 above), the candidate's own size: the bytes the compact posture
// delivers either way. --from-trace's section ladder and --whereis's default listing (crossref.h) price with it.
[[nodiscard]] inline std::size_t compactDeliveredBytesOrWritten( std::string_view candidate, std::string_view hint )
{
    const std::size_t delivered = compactDeliveredBytes( candidate, hint );
    return delivered > 0 ? delivered : candidate.size();
}

// A FOLD — an answer that leaves rows out and names the call that prints them (edit-check's verdict line and rows_next=,
// quality-delta's stale_by_kind= and stale_next=) — ships only when it PAYS (lane lean-trio fix round 1, owner ruling 5: a
// fold must never hide a row for no byte gain). It pays when it is shorter than the full document by at least
// kFoldMinSavingPct percent, as written (the full legend posture) AND as the compact layer delivers both (L1: the legend dial
// never moves the payload). Why a margin and not merely "shorter": a reader who needs a folded row pays the full document
// again on the second call, so with a need rate p the fold saves bytes only while folded < (1 - p) x full. p is UNMEASURED
// (reports/knob-census.md, fold-honesty table), so the prior is one in four; fx --edit-check=blend (3 callers) saved 5 B of
// 962 (0.5%) and keeps its rows, this repo's clean --edit-check=escapeXml (66%) and --quality-delta (93%) still fold.
inline constexpr std::size_t kFoldMinSavingPct = 25;

[[nodiscard]] inline bool foldPays( std::string_view folded, std::string_view full, std::string_view hint = {} )
{
    const auto pays = []( std::size_t f, std::size_t u ) noexcept { return f * 100 < u * ( 100 - kFoldMinSavingPct ); };
    return pays( folded.size(), full.size() ) && pays( compactDeliveredBytesOrWritten( folded, hint ), compactDeliveredBytesOrWritten( full, hint ) );
}

} // namespace rw
