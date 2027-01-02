#pragma once

// cli.h — hand-rolled zero-dependency argument parser. Linear argv scan into one
// POD Config; flags are additive; first non-flag positional is the root path.

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <system_error>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>   // std::ranges::greater_equal — kSafeFlags' order check
#include <limits>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "ingest.h"   // rw::kDefaultMaxFileBytes — the canonical crawl size ceiling (--max-file-size)
#include "version.h"  // configure-generated kRipwireVersion + short build info (--version)
#include "infra/emit.h" // rw::emitTo + kEmitterName — --version discloses the emitter that compiled in (emit=)
#include "answergradeswitch.h" // rw::answergrade::kOn / kOff — the --answer-grade= closed set
#include "lookupstopswitch.h" // rw::lookupstop::kOn / kOff — the --lookup-stop= closed set
#include "exploratorystopswitch.h" // rw::exploratorystop::kOn / kOff — the --exploratory-stop= closed set
#include "defsigswitch.h"     // rw::defsig::kOn / kOff — the --def-sigs= closed set (S6 SIG-ON-DEFS)
#include "forrowsform.h" // rw::rowlines::kRowsLines / defaultRowsName — --rows= and the rows= of --version
#include "questionsubjectswitch.h" // rw::qsubject::kOn / kOff — the --qsubject= closed set
#include "forskeletonswitch.h" // rw::skeleton::kOn / kOff — the --skeleton= closed set
#include "foractlineswitch.h" // rw::actline::defaultActName — the act= of --version
#include "forqsitesswitch.h" // rw::qsites::defaultQsitesName — the qsites= of --version
#include "fortinyshapeswitch.h" // rw::tinyshape::defaultTinyName — the tiny= of --version
#include "forpagebudgetswitch.h" // rw::pagebudget::defaultPageBudgetName — the pagebudget= of --version
#include "forbodiesform.h" // rw::bodyptr::kBodiesInline / kBodiesPointer — --bodies='s closed set (NB1)
#include "didyoumean.h" // nearestNameByEditDistance — the near miss an unknown flag names (the ONE suggester)
#include "infra/os.h"   // rw::os::normalize_path_arg — path-valued arguments take the program's path spelling at intake
#include "infra/sizeparse.h"
#include "infra/sortutil.h"   // rw::sortutil::binarySearch — kSafeFlags, the near-miss hint's pool
#include "fortaskinput.h" // rw::taskinput::resolve — --for=@FILE / --for=- read the task whole
#include "rootguard.h"  // rw::noProjectRootReason — #350 layer 1: a run with no root, from a home/system directory

namespace rw
{

enum class RankBy : std::uint8_t { PageRank, Authority, Hub, Rrf, Churn, ChurnDecay };   // --rank-by=pagerank|authority|hub|rrf|churn|churn-decay
enum class ColorBy : std::uint8_t { Lang, Community, Cx, Churn, Tested };    // --color-by=lang|community|cx|churn|tested (with --html)

struct Config
{
    std::string_view rootPath;                   // roots[0] — kept as an alias so untouched call sites compile (A1)
    std::vector<std::string_view> roots;         // ALL positional roots (multi-root workspace when size() >= 2)
    int              topK            = 200;      // --top-k=N; 0 = emit NO ranked map (payload verbs only, r27-emitters T2)
    bool             topKExplicit    = false;    // did the user actually pass --top-k=? (gates the "ride-along map" stderr hint)
    int              packTopN        = 0;        // 0 = disabled
    std::size_t      packBudgetBytes = 65536;    // 64 KB ≈ 16K tokens
    bool             packBudgetExplicit = false; // CL1: --pack-budget-bytes= was typed (a bare --expand then keeps its own ceiling budget)
    bool             ignoreTests     = false;
    bool             mapDiff         = false;
    bool             mcp             = false;
    bool             lsp             = false;                    // --lsp: read-only navigation LSP server over stdio (Phase 1 PoC — docs/LSP.md).
    std::string_view listen;                     // --listen=HOST:PORT (or bare PORT ⇒ loopback): serve the MCP
                                                 // server over Streamable HTTP instead of stdio.
                                                 // Implies --mcp. Binds 127.0.0.1 by default; a non-loopback host
                                                 // requires --mcp-token (refuses to start otherwise).
    std::string_view lspLangMap;               // --lsp-langmap=FILE: the --lsp client languageId→tag alias map file
                                                 // (defaults compiled; search order + refusal semantics: lsp_langmap.h)
    std::string_view mcpToken;                   // --mcp-token=T (or RIPWIRE_MCP_TOKEN env): shared bearer for the HTTP
                                                 // transport. Required for a non-loopback bind and for --allow-remote-edits.
    bool             allowRemoteEdits = false;   // --allow-remote-edits: permit the 3 edit verbs over --listen (refused by
                                                 // default); forces the token requirement even on loopback.
    std::string_view mcpLegend;                  // --mcp-legend=session|inline: the stdio server's legend posture (default session)
    bool             legendHaveSeen = false;     // --legend-have= was PRESENT. Absent and present-but-empty both leave
                                                 // legendHave empty, and they must not behave alike: absent is a no-op,
                                                 // an empty value is a refusal (§B5's owner ruling, 2026-07-29).
    bool             legendSeenGiven = false;    // --legend-seen= was PRESENT (an empty value refuses, as --legend-have='s does)
    std::string_view legendSeen;                 // --legend-seen=FILE: the entry hashes of the legend definitions the CALLER holds
                                                 // (legendseen.h). Read in main.cpp; an untrusted FILE serves the whole answer.
    std::string_view legendHave;                 // --legend-have=HAVE[,HAVE]: the CALLER asserts it already holds those legend tiers
                                                 // version, so this answer may take the ref posture. The handshake is what
                                                 // makes a CLI ref answer honest AND deterministic: --legend=ref is refused
                                                 // because a CLI run has no session that was served anything, and output that
                                                 // depended on whether an earlier RUN happened would not be reproducible.
                                                 // Naming the version depends only on argv, and a stale version is refused
                                                 // rather than silently pointing at definitions the reader does not have.
    std::string_view mcpTools;                   // --mcp-tools=SPEC: list (and answer) only these MCP tools — names and/or the
                                                 // core/no-edit/full profiles, validated against the tool table in main.cpp (mcp.h).
    std::vector<std::string> excludes;           // --exclude=SUBSTR (repeatable): drop matching paths
    RankBy           rankBy          = RankBy::PageRank;   // --rank-by=  (default keeps output unchanged)
    bool             columnar        = false;              // --format=columnar|rows (RESEARCH lever 1): re-serialize the FLAT
                                                           // list verbs (--callers/--callees/--uses/--impact + --pr-context rows)
                                                           // as a path-table + parallel arrays; NEVER the nested map. Default
                                                           // --format=xml keeps the minified-XML output byte-identical.
    bool             candidates      = false;              // --format=candidates (A4-R6 / R6): a FLAT top-K export for EXTERNAL
                                                           // rerankers — one <cand r= s= n= id= k= p= l=><sig>…</sig></cand> row
                                                           // per --for/--query result (NO lens extras, NO doc bodies). Composes
                                                           // with --top-k. Still XML (G4). Default (unset) leaves output unchanged.
    bool             formatLines     = false;              // --format=lines (lane FORMAT-LINES, lineform.h): the finished page of a row verb
                                                           // re-encoded as one line per result (LOC SYM ROLE [k=v] [| TEXT]) for scripts.
                                                           // A pass over the page's bytes: the page itself never changes.
    bool             json            = false;              // --json (L2): the SAME content as the XML, machine-parseable, for the
                                                           // CORE verbs ONLY (default map, --for, --pack-task, --callers/--callees/
                                                           // --impact, --quality-delta, --test-gate). Keys mirror the XML attr names
    std::string_view legend;                               // --legend=full|compact|dict|last|first: the legend posture of every XML verb (P1, compactlegend.h);
                                                           // an XML run that names none is RESOLVED to kDefaultLegendPosture (L1)
    std::string_view legendSpelled;                        // the posture AS TYPED, for messages. `legend` is normalised
                                                           // (dict -> compact), so a refusal built from it names a value the
                                                           // caller never wrote: `--legend=dict --json` answered "--legend=compact
                                                           // applies to the XML verbs only". Flag named means named as typed.
    std::string_view pageBytesSpec;                        // AF1 --page-bytes=N[:K] as typed: the page size of an answer-first --for answer
    std::string_view rowsSpec;                             // FMT2 --rows=lines|elements as typed (empty = not typed): the form of a --for answer's <sigs>/<tail> rows (forrowlines.h)
    std::string_view answerGradeSpec;                      // ANSWER-GRADE --answer-grade=on|off as typed (empty = not typed): the set= grade on a --for answer's callers and definitions blocks (answergrade.h), and (S3 GRADE-REACH) on the callers, defs and grep verbs' answers
    std::string_view defSigsSpec;                          // S6 SIG-ON-DEFS --def-sigs=on|off as typed (empty = not typed): the signature line on a --defs row and on the where-defined tiny page (defsigswitch.h)
    std::string_view qsubjectSpec;                         // QSUBJECT --qsubject=on|report|off as typed (empty = not typed): the subject= on a --for answer's root and the route that reads it (questionsubjectswitch.h)
    std::string_view skeletonSpec;                         // ORIENT-SKELETON --skeleton=on|off as typed (empty = not typed): a whole-repo orient question's page 1 is the directory skeleton (forskeleton.h)
    std::string_view lookupStopSpec;                       // S4 STOP-PAGE --lookup-stop=on|off as typed (empty = not typed): the stop page of an exact lookup answer (lookupstop.h)
    std::string_view exploratoryStopSpec;                  // EXPLORATORY-STOP --exploratory-stop=on|off as typed (empty = not typed): an impact answer's proven coverage, covered_d= and stop= (lookupstop.h)
    std::string_view bodiesSpec;                           // NB1 --bodies=inline|pointer as typed (empty = not typed): the form of the bodies on a --for answer's first page (forbodyptr.h)
                                                           // (0 = the whole answer in one call) and, after a colon, which page (forpages.h)
    std::size_t      forPageBytes = 12000;                 // AF1: the page size the default --for answer is served in (forpages.h
                                                           // kForPageBytesDefault, the owner's 12 KB); 0 = unpaged
    std::size_t      forPage      = 1;                     // AF1: the 1-based page asked (`--page-bytes=N:K`); a page's next= spells K+1
    bool             legendAnswerFirst = false;            // item R: the ANSWER is emitted before the document legend (a pure permutation —
                                                           // no byte changes). THE --for DEFAULT since AF1 (owner decision 2026-11-18), set by
                                                           // the compact posture (defaulted or spelled) and by --legend=last; --legend=first,
                                                           // full and dict leave it off. It was opt-in because a TRUNCATED answer-first prefix
                                                           // loses the readings of its cuts (137 of 154 design cells at 12 KB); the default
                                                           // answer is now PAGED (forpages.h) and every page keeps the definitions it needs.
                                                           // Orthogonal in principle to legendProseOff, but not combinable as a posture
                                                           // VALUE; under --legend=dict the legend is a 493 B pointer whose position barely
                                                           // matters, so the combination buys little and is deliberately not offered.
    bool             legendProseOff = false;               // item D: the prose legend is replaced by a POINTER to --legend-dict. Set by the
                                                           // DEFAULT and by the explicit spelling --legend=dict; cleared by an ASKED
                                                           // --legend=compact, the registered opt-out (D3), which must reproduce the
                                                           // pre-item-D default byte for byte. NOTE both spellings leave `legend` reading
                                                           // "compact": 25 call sites across six files read `legend == "compact"` as "the
                                                           // compact dialect is on", and a third VALUE there would turn every one of them
                                                           // FALSE under the new default — a silent behaviour change in --for, --grep,
                                                           // --slice and the reprice guard, none of it about prose. The posture that varies
                                                           // is therefore carried by this bool and the dialect switch keeps its one value.
    bool             legendDefaulted = false;              // L1: legend was not asked for — validateLegendModifier resolved it to the default
                                                           // posture because the run answers XML. main.cpp reads it: a defaulted posture
                                                           // never refuses a run (it passes the output through), an asked one does.
                                                           // 1:1. Every other verb refuses loudly (stderr + exit 1) rather than
                                                           // silently emitting XML — see main.cpp's jsonUnsupportedVerb().
    int              detail          = 0;                  // --detail=N (RESEARCH lever 3): with --for, emit FULL bodies for the
                                                           // top-N ranked symbols + signatures for the rest, in ONE call. 0 = off
                                                           // (byte-identical to no flag). Composes with --max-tokens and --adaptive.
    std::string_view around;                               // --around=SYMBOL (or file:name): focused ego pack
    std::string_view callers;                              // --callers=SYMBOL (or file:name): who calls it (1-hop in-edges)
    std::string_view callees;                              // --callees=SYMBOL (or file:name): what it calls (1-hop out-edges)
    std::string_view usesSym;                              // --uses=SYM (or file:name): the statically resolvable use-sites of SYM (call/read/write/import/extends/type) + external flag (ABS-3); file: narrows defs= + the call-role sites, other roles stay name-wide (§P10.2/§A6b)
    std::string_view graphQuery;                           // --graph-query=EXPR: composable node-set operators over the call graph (ABS-5)
    std::string_view verifyClaim;                          // --verify=CLAIM (G4): one structured claim in, a three-valued verdict + inline evidence out (src/verify.h owns the closed grammar)
    std::string_view helpTask;                             // --help-task=TASK: deterministic task -> one recommended Ripwire command (or honest abstention)
    int              helpTaskDeadlineMs = 0;               // --deadline-ms=N (issue #594): --help-task answers within N ms or abstains, and
                                                           // a detached child finishes the index for the next call (helpdeadline.h);
                                                           // 0 = no deadline. Modifier of --help-task only; refused alone (validateConfig).
    bool             externalSurface = false;              // --external-surface: names referenced but never defined in-corpus (stdlib/3p surface)
    int              aroundDepth     = 1;                  // --around-depth= — P4 (L7): default 1 hop (was 2: 61,891 B / 24,973
                                                           // tokens on --around=rankGraphTeleport vs 5,860 B at depth 1; the root's
                                                           // depth= discloses it, --around-depth=2 restores the old neighbourhood)
    int              aroundFanout    = 32;                 // --around-fanout=
    bool             eval            = false;              // --eval: self-eval (co-change recall vs BM25)
    bool             evalRetrieval   = false;              // --eval-retrieval: KNOWN-ITEM retrieval eval — validates
                                                           // query-TIME ranker choice (name-exact/routing/anchoring)
                                                           // that the seed-based --eval structurally cannot measure
    std::string_view evalMined;                            // --eval-mined=FILE: session-trace-mined retrieval eval —
                                                           // consumes a bench/mine_traces.py minedpair.jsonl artifact.
                                                           // Explicit path required, no silent
                                                           // default lookup into ~/.ripwire/...
    std::string_view evalSkills;                           // --eval-skills=FILE: labelled skill-ROUTING eval — ROOT is a
                                                           // skills directory, FILE is the prompt→permitted-skill(s)
                                                           // corpus
    std::string_view cacheFile;                            // --cache=PATH: incremental index (re-parse only changed)
    std::string_view indexOut;                             // --index-out=BASE: CI generate-and-exit. Cold-parses the tree
                                                           // ONCE and writes the one parse blob (format 56: every verb reads
                                                           // it) as BASE.lean.ripwirecache + BASE.rich.ripwirecache, the two
                                                           // names a committed artifact has always used, then exits 0 WITHOUT
                                                           // emitting a map. Sugar over --cache (force-rebuild).
    bool             noCache = false;                      // --no-cache: disable the warm-by-default per-root TMPDIR cache
    bool             noIgnore = false;                     // --no-ignore (§N6-C): crawl gitignored paths too — the pre-2026-09-03
                                                           // walk. Default OFF: a git root's own ignore rules shape the corpus and
                                                           // the header discloses ignored_files=/ignored_dirs=
    std::size_t      maxFileBytes = kDefaultMaxFileBytes;  // --max-file-size=N[K|M|G]: crawl size ceiling (default 4 MB)
    std::size_t      maxMemoryBytes = 0;                   // --max-memory=N[K|M|G] (#350): the memory guard's limit; 0 = not given (memguard.h)
    std::string_view scipIndex;                            // --scip=index.scip: SCIP precision overlay — precise edges REPLACE name-based guesses; prov="scip" tags them
    std::string_view pinCensus;                            // --pin-census=FILE: eval-only side file naming, per DECIDED call site, the mechanism
                                                           // that resolved it and the canonical id of every surviving target — the identity
                                                           // `<c n="NAME"/>` omits, and the only way an oracle can tell a right locality pin from
                                                           // a wrong one. Under --scip it also carries the index's own covered sites (O rows), so
                                                           // both sides of the join live in one file. stdout is untouched (src/pincensus.h).
    bool             packSignatures  = false;              // --pack-signatures: body-elided decl skeletons (~72-90% fewer bytes at top-10/50/100, ~80% at the default top-50; root-neutralised, since the repeated path prefix is charged in both forms and is not what this elides — see test/showcasecapturecheck.sh arm C)
    std::string_view query;                                // --query=TERMS: pure lexical (BM25) retrieval
    std::string_view grep;                                 // --grep=STR: parallel literal scan + enclosing symbol + the matched line
    bool             grepGiven = false;                    // G1/F1: --grep=/--regex= was already given once this run — a SECOND occurrence
                                                             // used to silently overwrite the first (the pattern a caller reaches for when they
                                                             // MEAN "and"); refused instead, naming the real AND spelling. See kViewFlags' dupGuardFlag.
    bool             grepRegex = false;                    // --regex=PAT: like --grep but the pattern is an ECMAScript regex
    bool             grepHandles = false;                  // --handles: mint freshness-pinned handles on unique editable <enc> rows
    bool             noPrefilter = false;                  // --no-prefilter: (debug) skip the regex→trigram prefilter, full-scan every file — the soundness oracle for --regex
    int              grepBefore = 0;                       // --grep-before=N (ripgrep -B): N source lines emitted before each --grep/--regex hit (0 = off, unchanged output)
    int              grepAfter  = 0;                       // --grep-after=N  (ripgrep -A): N source lines emitted after each hit
                                                             // --grep-context=N (ripgrep -C): shorthand that sets BOTH grepBefore and grepAfter to N
    // G3 (2026-08-15 harvest): boolean AND/NOT over --grep's already-collected hits — a flat term list,
    // no CNF, no parens (OR stays --regex='A|B'). Literal-only: refused together with --regex (validateConfig).
    std::vector<std::string_view> grepAnd;                 // --and=TERM (repeatable): every term must ALSO be present
    std::vector<std::string_view> grepNot;                 // --not=TERM (repeatable): the term must be ABSENT
    std::string_view              grepScope;               // --grep-scope=line|file (default line; validated in validateConfig)
    // R-H (2026-08-15 harvest report-ugrep §F3/§F4, funded by E5): --grep-in=code|any — which SPAN TIER a
    // hit must sit in to print. Empty ⇒ the default, code (the tightest non-empty tier); "any" turns the
    // tier pass off entirely, which is both the escape hatch and the pre-tier answer byte for byte.
    std::string_view              grepIn;                  // --grep-in=code|any (default code; validated in validateConfig)
    std::string_view match;                                // --match=QUERY: tree-sitter structural query (shape search)
    // R2 (2026-08-20): the pattern surface. --match makes you know each grammar's node-kind vocabulary
    // before you can ask anything; --pattern takes the CODE SHAPE and compiles it per grammar (src/pattern.h).
    std::string_view pattern;                              // --pattern=PAT: code-shaped structural search, e.g. 'foo($X, ...)'
    bool             lint = false;                         // --lint: built-in AST checks (rides the same query pass)
    std::string_view lintRulesDir;                         // --lint-rules=DIR: load user YAML lint rules (ast-grep style) — runs alongside/instead of --lint
    bool             sarif = false;                        // --sarif (with --lint / --lint-rules): SAME findings, SARIF 2.1.0 (src/sarif.h)
                                                             // instead of the native XML <lint> block — the shape github/codeql-action/
                                                             // upload-sarif consumes for the code-scanning UI. Pure re-serialization: no
                                                             // new analysis, no re-ranking. Refused (loudly, in validateConfig) alone,
                                                             // with --match (SARIF covers --lint findings only), with --with-profile
                                                             // (the heat_* join has no SARIF field yet) and with paging (SARIF always
                                                             // emits the FULL result set — GitHub's action wants one complete document).
    bool             lintCatalog = false;                  // --lint-catalog: the built-in rule registry (name/sev/category/rationale/
                                                             // languages/since), one row per rule — src/lintcatalog.h. Standalone: needs
                                                             // neither --lint nor --lint-rules, and ignores the corpus entirely.
    std::string_view lintSelect;                            // --lint-select=PREFIX[,...]: run only rules whose name starts with one of
                                                             // these (or "*" for all) — modifies --lint / --lint-rules; refused alone.
    std::string_view lintIgnore;                            // --lint-ignore=PREFIX[,...]: drop rules whose name starts with one of these
                                                             // (or "*" to drop everything) — applied AFTER --lint-select narrows the set.
    int              lintMaxPerRule = 0;                    // --lint-max-per-rule=N: each rule's raw-capture budget (0 = kLintMaxPerRule, the
                                                             // default runaway guard). knob-honesty-068: the floored answer's findings_next= names
                                                             // it, so a count_capped="1" floor is one pasteable call from its total.
    std::vector<std::string> expand;                       // --expand=NAME,...: emit full def bodies for these symbols; NAME:START-END slices to 1-based lines START..END of the def (octocode partial-fetch)
    std::vector<std::string> outline;                      // --outline=NAME,...: control-flow skeletons (L3 scoped snippet)
    std::string_view forTask;                              // --for=TASK: the task lens — ranked signatures inventory + metrics, framed for reuse
    std::string_view givenSpec;                            // --given=SYM[,SYM] (with --for): confirmed sites lead; their co-edit rows follow (forgiven.h)
    bool             anchor = false;                       // --anchor (with --for, EXPERIMENTAL): seed PPR personalization from the lexical anchors and blend graph expansion into the lens rank (LARGER-style; graph.h anchoredLexicalRank)
    bool             noVerbRoute = false;                  // RT1 --no-verb-route (with --for): never answer a --for question with the verb it names (verbs_forroute.h); the routed answer's next= spells it
    bool             noRoute = false;                      // --no-route (with --for/--query): force plain subtoken+body BM25 (the pre-default-routing behavior). Routing is the DEFAULT: a deterministic confidence-gated query-shape classifier picks name-exact vs subtoken+body and prints which/why in the header (lexical.h chooseForRanker). --route is still accepted (now a no-op: routing is already on). Routing also carries the QUERY-SHAPE document demotion: when the task text parses as a stack trace / sanitizer report / compiler diagnostic, or as a pasted issue-template form, the document tier scores down (repo meta-docs — issue templates, CONTRIBUTING, changelogs — twice as hard) and route= says so; --no-route has no route= to disclose it in, so it does not demote either. Routing also orders doc-mention surfacing (filter.h docNoiseSymbolMultipliers): change logs and translated duplicates of a default-language doc are lifted last and to x0.35 of the usual height (BM25 untouched), unless the task asks about changes or translations or names the file.
    bool             adaptive = false;                      // --adaptive (with --for/--query): cut the returned set at the largest relative score gap (Adaptive-k) with a floor (~5) + the existing top-k ceiling, so a sharp query returns few and a flat/broad one hits the ceiling; prints the cut in the header
    bool             noMentionBoost = false;                // --no-mention-boost (with --for): disable the B8 query-mention anchor — by default, files / dotted modules literally NAMED in the task text have their SCORE lifted to within 5% of the top score (the measured #1 competitor-win bucket; bench/headtohead) — a score promise, not a rank one: on a flat/tied head the anchored hit can still land several ranks below #1; a directly named symbol (Scope.symbol, ns::fn, a verbatim identifier — mention.h NAMED IDENTIFIERS) takes the same first slot. Inert when the text names nothing indexed (byte-identical). Env RIPWIRE_NO_MENTION=1 disables everywhere (incl. the MCP `for` verb).
    bool             cochangeBoost = false;                 // --cochange-boost (with --for): OPT-IN, EXPERIMENTAL (the --anchor precedent) — the B3 co-change prior: files that historically change WITH the top-ranked files (git co-change, last 500 commits, support >= 3) get a small bounded score boost into the lower bundle; the top seeds can never be displaced. Honest numbers (B3 held-out record): train multi-file strict@10 +6.4pp but held-out +0.0pp (n=55) at warm p50 +19% — did NOT confirm on the Python LocBench corpus; default stays OFF pending a large-C++-corpus history eval. Env RIPWIRE_COCHANGE=1 enables everywhere (incl. the MCP `for` verb, which has no per-call flags).
    std::string_view explainRankSpec;                       // --explain-rank=all: list every scored row, not the head and the rows that crossed it
    bool             explainRank = false;                   // --explain-rank (with --for/--pack-task): append the learned stage-2 pass's read-back — each row it scored with its exact score, its place before and after, and its top-3 feature credits (forstage2learn.h stage2ExplainXml); without it every answer is byte-identical
    bool             noDocMention = false;                  // --no-doc-mention (with --for): disable the doc-mention surfacing — by default, a doc that names one of the task's top-resolved symbols in a `backtick` (the g.mentions edges `--mentions=SYM` already exposes) is lifted into the bundle, strictly below that symbol's own score. Inert when nothing resolved has a mentioning doc (byte-identical). Route-agnostic (applies under --no-route too). Env RIPWIRE_NO_DOC_MENTION=1 disables everywhere (incl. the MCP `for`/`pack_task` verbs).
    bool             signaturesOnly = false;                // --signatures-only (with --for): opt OUT of the T3 terminal-by-default bundle — no auto <bodies> section, no bundle="auto" disclosure; restores the pre-T3 signatures-only lens byte-identically. Contradicts --detail=N (the explicit body knob), refused together. Pre-registered: docs/EVALS.md §4, T3 round.
    bool             autoBodies = false;                    // --auto-bodies (with --for): opt OUT of COMPACT conceptual serving — restore the rank-first auto <bodies> walk on the subtoken+body route, which by default serves the ranked map plus a <hops> one-hop edge section and no body CDATA. A permanent posture flag, not a transition aid. Inert on the name-exact route (the allowance is already on there). Contradicts --signatures-only (no bodies at all) and --detail=N (the explicit body knob), refused with either. Pre-registered: docs/EVALS.md, the T3 route-narrowing round.
    std::string_view legoType;                             // --lego=TYPE: the interface→impls "Lego" view for ONE named interface/base (signature + method contract + every implementor, own-language only). file:name disambiguates a same-named type across languages.
    std::string_view sections;                             // --sections=lego,compose (modifies --for=TASK only): opt IN to the full <lego>/<compose> render the ranked --for lens collapses to a counted stub by default (L2, round-1 lever B1, §9.3 disclosed cut) — restores BOTH sections byte-identically to the pre-stub render in ONE call. A closed, comma-separated, order-insensitive set; each name at most once.
    std::string_view exemplar;                             // --exemplar=TASK|KIND (Q7): the repo's best-in-class instance of what you're about to write (by ROLE, not text similarity). A plain TASK string infers KIND from the top match; a KIND token selects directly.
    std::string_view recall;                               // --recall=TASK: retrieve the most relevant DOCS (memory/notes) + emit their full bodies
    bool             mostImportantLast = false;            // --order=important-last (was --most-important-last, now a hidden alias): emit highest-rank content last (explicit; always honoured)
    bool             stable            = false;            // --order=stable (was --stable, now a hidden alias): emit in path/id order (stable prefix → provider KV-cache hits on re-runs)
    bool             noStable          = false;            // --no-stable: opt OUT of the stable default that --mcp turns on (P2-C) — NOT an --order alias, unchanged
    bool             noInventory       = false;            // --no-inventory: drop the default map's <inv> tier (D7, serialize.h mapInventoryWanted) — the pre-D7 map shape
    bool             noAutoOrder       = false;            // --order=important-first (was --no-auto-order, now a hidden alias): opt OUT of T3's fill-aware auto important-last (see serialize.h kFillOrderThreshold)
    int              maxTokens         = 0;                // --max-tokens=N: budget the map to ~N tokens (binary-search top-K) — SHAPES the map to fit
    std::size_t      tokenBudget       = 0;                // --token-budget=N[K]: CI gate — 0 = disabled. After the map is built, if its est_tokens
                                                            // (the SAME calibrated header number, never a second counter) exceeds N, exit 3 and name
                                                            // both numbers on stderr; within budget, exit 0 and emit the map unchanged. Composable with
                                                            // --max-tokens: that flag SHAPES the map to fit a target, this one ASSERTS and fails —
                                                            // set neither, either, or both.
    std::size_t      forHoldBudget     = 0;                // TOKEN-BUDGET-MONOTONE (verbs_for.h runForLensFitted): set only on the --for re-render
                                                            // of an answer a budget cannot hold whole: the blocks outside est_tokens (<syms>, <doc_body>,
                                                            // <decl_rows> …, forbudgetfit.h kForHeldBlocks) hold under it, the posture does not read it
    // T2 pagination for high-cardinality verbs (--deps/--callers/--callees/--hotspots/--tree/--lint). Default
    // limit=0 = NO pagination (whole result, byte-identical to pre-T2 callers/gates). --limit=N bounds one
    // response to N items; --offset=M skips the first M. §P8: seven more verbs honor these now (--clones /
    // --cochange / --owners / --communities / --doc-drift / --whereis / --grep) — before that they accepted
    // both flags and ignored them, so a paging loop over --cochange re-served page 0 forever. The shared
    // window + root disclosure live in src/pageview.h; the gate is test/pagingsweepcheck.sh.
    // Seams are deterministic (results already sorted) so
    // page M+N is the exact continuation of page M — no dropped/duplicated item across the seam.
    int              pageLimit         = 0;                // --limit=N: max items in this response (0 = unbounded)
    int              pageOffset        = 0;                // --offset=M: skip the first M items (0 = from the start)
    std::size_t      pageRowBytes      = 0;                // PG1, internal (no flag): the row bytes main.cpp's output-ceiling fit gives a
                                                           //   --clones page (runMaintenanceViewsServed); 0 = the verb's own default page
    bool             metrics           = false;            // --metrics: annotate symbols with fan-in/out + role (descriptive)
    bool             deps              = false;            // --deps: file→file dependency view (#include/import counts)
    bool             dumpGraph         = false;            // --dump-graph: the resolved file/import graph, one uncapped versioned JSON document (#477, dumpgraph.h)
    std::string_view dumpRoleSpec;                         // --role=import|call|all as typed (empty = import): the edge family --dump-graph emits; slice 1 serves import only
    bool             hotspots          = false;            // --hotspots: complexity × recent git churn (maintenance-pain map)
    bool             clones            = false;            // --clones: token-normalized duplicate function bodies
    bool             readability       = false;            // --biggest-first (was --readability, now a hidden alias): the Posnett/Hindle/Devanbu
                                                            // (MSR 2011) lens — per function, Halstead volume + token entropy + line span → P,
                                                            // emitted LARGEST Halstead volume/token-count/length first (a size proxy — the
                                                            // readability-ordering claim is WITHDRAWN, docs/EVALS.md §8). Pages through
                                                            // limit/offset like the other report verbs; a ranking lens, never a grade (readability.h)
    bool             nonlocalState     = false;            // --nonlocal-state: per function, the non-local MUTABLE state it or its transitive
                                                            // callees reach — globals/statics/file-scope data — with READS and WRITES kept apart
                                                            // and the site or callee that explains each one. Unsound by construction (indirect
                                                            // calls, aliasing, shadowing), so every count is a floor (nonlocalstate.h)
    bool             ensemble          = false;            // --ensemble: the FAMILY JOIN — per function, which of the four orthogonal evidence
                                                            // families (structural / lexical / confusion / historical) fire, ranked by the COUNT
                                                            // of distinct families and never by a weighted composite. A family that could not be
                                                            // measured is reported UNAVAILABLE, never silent (ensemble.h)
    bool             qualityPanel      = false;            // --quality-panel[=strict|default|lenient]: THE SINGLE COMMAND — the whole panel of
                                                            // quality checks in ONE ranked report over SIX evidence families (the ensemble's four,
                                                            // plus colocation and state), ranked by the COUNT of distinct families a preset counts
                                                            // and never by a weighted composite. Presets SELECT and CUT, they never weight; a family
                                                            // that could not be measured is UNAVAILABLE, never silent (qualitypanel.h)
    std::string_view qualityPanelPreset;                    // --quality-panel=PRESET: which preset. An unknown value is REFUSED rather than
                                                            // silently replaced — a substituted selection is a silently different report
    bool             contextRatio      = false;            // --context-ratio: the LOCAL-REASONING lens — per symbol (and rolled up per
                                                            // file), the distinct entities and files a reader must resolve, and the share
                                                            // of them living outside the unit's own file, weighted by the TOKENS a reader
                                                            // must read as well as by edge count. A REFINEMENT of Beck & Diehl's per-class
                                                            // congruence (FSE 2011) / Martin's instability, not a new measure (contextratio.h)
    bool             namingCalibration = false;            // --naming-calibration: §9.5 — score the naming-* lint rules against this
                                                            // repo's OWN rename history (old -> new pairs mined from git log -p).
                                                            // A NOISY proxy, disclosed as one; the floor a rule must clear lives in
                                                            // test/namingcalibrationcheck.sh, not here (renamemine.h)
    bool             namingConsistency = false;            // --naming-consistency: §9.2 TIER A — the corpus's own case-CONVENTION
                                                            // vote per (language, kind) group; every off-convention name in a
                                                            // DECIDED group gets propose=, its own subtokens mechanically
                                                            // recombined into the dominant style. A lens, exit 0 always
                                                            // (namingconsistency.h)
    bool             namingLocals      = false;            // --naming-locals: local-variable-indexing plan Phase 2
                                                            // (docs/LOCALS_INDEXING.md) — an OPT-IN --lint extension only, folded into
                                                            // the naming lens's existing naming-short/-wordy/-underscore/-case
                                                            // tags for LOCAL variable names inside large/deep/complex C/C++
                                                            // functions (naminglens.h). DEFAULT-OFF, and NOT wired into a plain
                                                            // --lint run without this flag: the plan's own "Hard blocker on
                                                            // default-enable" is unmet (no calibration harness can score a
                                                            // local-scoped rule yet, and the required real-corpus manual audit
                                                            // for idiomatic-short-name skew — i/j/k/buf/tmp/err — has not run).
                                                            // Deliberately breaks naminglens.h's own stated invariant ("an
                                                            // un-indexed loop local can never be flagged") — see that file's
                                                            // WITHDRAWN note for why shipping a plausible-but-unaudited rule
                                                            // is exactly the failure mode this flag's default-off guards against.
    bool             commentCoherence  = false;            // --comment-coherence: per function/method with a doc comment, TWO published
                                                            // content measures — Steidl/Hummel/Juergens c_coeff (ICPC 2013, HIGH is BAD:
                                                            // the comment mostly restates the name) and Scalabrino CIC (ICPC 2016/JSEP
                                                            // 2018, Jaccard of comment terms vs the method's own identifier terms).
                                                            // UNAVAILABLE (not scored) where no comment exists. Complements --doc-drift
                                                            // (staleness) with content, over a disjoint input (commentcoherence.h)
    bool             cochange          = false;            // --cochange[=FILE]: files that change together in git (hidden coupling)
    std::string_view cochangeFile;                         // --cochange=FILE: lockstep partners of one file
    int              cochangeRecur     = 0;                // --cochange-recur=K (with --cochange): report only pairs whose co-change RECURS in >= K of the mined window's sub-windows (Clio, ICSE 2011 — a discrepancy is not a violation the first time it appears). 0 = unfiltered (every row still carries recur=). Disclosed as min_recur= in the header when set.
    bool             cochangeGroups    = false;            // --cochange-groups (with --cochange): emit Mo/Cai/Kazman's Modularity Violation GROUPS — "X co-changes with {A,B,C}, none of which it depends on" as ONE row naming the file to fix — instead of the pair list. Greedy cover, disclosed as such; the pair form stays the default.
    std::string_view archRules;                            // --arch=FILE: enforce layering rules (exit 2 on violation)
    bool             communities = false;                  // --communities: cluster the call graph into cohesive modules
    bool             communityFlag = false;                // --community was given at all (a bare/empty value still routes to the
                                                            // handler and refuses loudly rather than falling through to the map)
    std::string_view communityId;                          // --community=ID (§P11.6): drill into ONE module printed by
                                                            // --communities/--zoom — its full ranked member list (paged) plus its
                                                            // bridge edges to other modules. The selector chain at module
                                                            // granularity: before this, the ids those two verbs emit were the only
                                                            // identifiers in the tool that no verb accepted.
    bool             zoom        = false;                   // --zoom[=depth]: NESTED module hierarchy (multi-level Louvain) + top-level bridges (S5-D)
    int              zoomDepth   = 0;                       // --zoom=depth: cap the hierarchy at `depth` levels (0 = auto: contract until ≤10 top modules)
    int              zoomLevels  = 0;                       // --zoom-levels=N (P4, L7): how many levels the document PRINTS from the top
                                                            // (0 = every level); the default prints 2 (shown_levels= discloses it)
    bool             zoomLevelsSet = false;                 // did the caller pass --zoom-levels=? (the guard: it modifies --zoom only)
    bool             includeBuiltins = false;               // --include-builtins (P4, L7): --external-surface lists the sh builtins it drops by default
    bool             report      = false;                  // --report: auto architecture summary (markdown)
    bool             tree        = false;                  // --tree: file-level orientation map (top symbols per file)
    bool             seams       = false;                  // --seams: cross-module bridges no test reaches (untested integration seams)
    bool             mermaid     = false;                  // --mermaid: module (directory) dependency graph as a Mermaid diagram (human-viewable)
    std::string_view pathSpec;                             // --path=SRC,DST: shortest directed call-path between two symbols
    std::string_view defsSpec;                             // --defs=NAME[,NAME…]: the definitions each name binds (defslookup.h)
    std::string_view connectSpec;                          // --connect=A,B,C: minimal connecting subgraph over 2..16 symbols
    int              connectRadius = 6;                    // --connect-radius=N: undirected BFS bound (core clamps to 1..12)
    std::string_view impactSym;                            // --impact=SYM (or file:name): transitive blast radius (everything that reaches SYM)
    std::string_view mentionsSym;                          // --mentions=SYM: markdown docs that name SYM in a `backtick` (doc↔code)
    std::string_view affectedFiles;                        // --affected=F1,F2|SYM: test files transitively reaching the changed files — or the changed SYMBOL (§P11.2a, file-first argument rule in testmap.h)
    bool             exercisesFlag = false;                // --exercises was given at all (a bare/empty value still routes to the
                                                            // handler and refuses loudly rather than falling through to the map)
    std::string_view exercisesFile;                         // --exercises=TESTFILE (§P11.2b): the INVERSE of --affected — the
                                                            // non-test symbols this test file transitively calls into (what it
                                                            // covers). Refuses on a non-test path: the verb IS the test/non-test
                                                            // partition, so on a non-test file its subtraction means nothing.
    bool             situ        = false;                  // --situ[=FILES]: situational awareness (blast radius + tests + co-change) for a change
    std::string_view situFiles;                            // --situ=FILES: explicit changed files (else the current git diff)
    bool             handoff     = false;                  // --handoff: the continuation packet for the NEXT session — <verified> disk truth (branch/sha,
                                                            // changed files+symbols, blast radius, tests-to-run) + <heuristic> labeled suggestions
                                                            // (co-change partners, committed notes, plan/design doc pointers). Composes with --token-budget.
    bool             testGate    = false;                  // --test-gate[=FILES]: TDAD-parity regression contract — tests-to-run + untested blast radius (exit 4 if obligations)
    std::string_view testGateFiles;                        // --test-gate=FILES: explicit changed files (else the current git diff)
    bool             scanSkills  = false;                  // --scan-skills[=DIR]: scan skill files for injection/exfiltration patterns
    std::string_view scanSkillsDir;                        // --scan-skills=DIR: explicit dir (else repo-local + Claude + Codex homes)
    std::string_view scanSkillFile;                        // --scan-skill=FILE: scan a single skill file
    std::string_view batchFile;                            // --batch=FILE (or '-' for stdin): A4-R3 CLI form — newline-delimited
                                                           // `verb:arg` sub-queries answered in one deduped <batch> (MCP `batch` verb
                                                           // is the primary surface; this is the shell-pipeline counterpart)
    bool             force       = false;                  // --force: proceed even if scan finds CRITICAL issues (wrap hook only)
    bool             html        = false;                  // --html[=FILE]: emit self-contained HTML force-directed graph (P2-A)
    std::string_view htmlFile;                             // --html=FILE: write to FILE (else stdout)
    ColorBy          colorBy         = ColorBy::Lang;      // --color-by=MODE: initial node-colour mode of the --html page (all five embedded)
    bool             colorByExplicit = false;              // did the user pass --color-by=? (gates the --html-required guard)
    bool             owners      = false;                  // --owners[=SYM]: bus-factor — recency-weighted author ownership per file (S5-C)
    std::string_view ownersSym;                            // --owners=SYM: restrict to the file containing SYM
    bool             compress        = false;              // --compress: strip comments + blank runs from --expand/--outline body output (P2-B)
    bool             baseline        = false;              // --baseline: write .ripwire_arch_baseline sidecar (accept current debt), exit 0
    bool             baselineUpdate  = false;              // --baseline-update: merge current violations into baseline (accept new debt), exit 0
    bool             deadCode        = false;              // --dead-code[=DIR]: internal source functions with zero indexed callers (a name-based graph reading, not a confidence score)
    std::string_view deadCodeDir;                          // --dead-code=DIR: restrict scan to DIR — matched as WHOLE path components (a dir, a nested dir, or a filename); a filter naming nothing indexed REFUSES (§P0.3). Leading ./ anchors DIR at the repo root instead of matching that component anywhere (§A10.6)
    bool             qualityBaseline = false;              // --quality-baseline: snapshot every kind to .ripwire_quality_baseline
    bool             allowDirty      = false;              // --allow-dirty: let --quality-baseline pin on a tree that DIFFERS from HEAD (H11) — the sidecar is
                                                            // then stamped dirty=1/absorbed=N and every later --quality-delta carries baseline_absorbed=
    bool             showStale       = false;              // --show-stale: with --quality-delta, print the stale-ack rows (and the full header) a
                                                            // default answer collapses to counts (idea #11; STALE-ACK-FOLD: with <r> rows too)
    bool             qualityDelta    = false;              // --quality-delta: report only code-quality regressions vs that baseline (exit 2 if any MAJOR unacked one)
    std::string_view qualityDeltaRange;                    // --quality-delta=REV|A..B (R-I): compare two COMMITTED trees instead of the working
                                                            // tree vs a baseline — the WAVE-level measurement. Same grammar --dmm= takes
                                                            // (quality::resolveRefSpec owns it), same 16 kinds/gating/ack contract out
    bool             qualityAck      = false;              // --quality-ack[=REASON]: accept the current findings into .ripwire_quality_acks (per-finding ratchet); shares qualityDelta's baseline resolution
    std::string_view qualityAckReason;                     // the reason recorded next to each acked finding
    std::string_view qualityAckOnly;                       // --ack-only=SUBSTR[,SUBSTR]: ack only findings whose kind, canonical id or facet (e.g. format-arity) contains one of these (default: all)
    std::string_view qualityKinds;                         // qd-memory-degrade --quality-kinds=K[,K]: run only these kinds of either --quality-delta form (the names are validated in the verb)
    std::string_view qualityOff;                           // qd-superlinear --quality-off=K[,K]: the kill switch, super-linear or super-linear:<lang> (also RIPWIRE_QUALITY_OFF)
    std::string_view qualityScope;                         // P1 --scope=GLOB[,GLOB...]: the OWNERSHIP partition for a shared working tree —
                                                            // findings outside it are printed but never gate, and --quality-ack refuses to write them.
                                                            // Grammar + floors: rw::quality's SCOPE block. Only with --quality-delta/--quality-ack (refused elsewhere)
    bool             dmm             = false;              // --dmm[=REV|A..B]: the Delta Maintainability Model scalar (di Biase/Rastogi/
                                                            // Bruntink/van Deursen, TechDebt 2019) — ONE trendable number in [0,1] for a
                                                            // change: the share of moved volume that made the code healthier. The
                                                            // per-kind complement to --quality-delta, which says WHICH debt grew but has
                                                            // no scale. A DELTA, never a level: editing bad code without growing it
                                                            // scores nothing at all (dmm.h)
    std::string_view dmmRange;                             // --dmm=REV (that commit vs its first parent) or --dmm=A..B (B vs A). Bare
                                                            // --dmm compares the WORKING TREE against HEAD, the way --quality-delta does
    std::string_view editCheckSym;                         // --edit-check=SYM (B11/L5): fast per-symbol post-edit contract check — SYM's
                                                            // param count + publicness now vs git HEAD (unchanged/new-symbol/contract-change),
                                                            // plus its 1-hop callers with any call-site provably incompatible with the NEW
                                                            // arity flagged. file:name disambiguates like --around/--lego.
    std::string_view safeDeleteSym;                        // --safe-delete=SYM: "can I delete this?" composed from signals the tool already
                                                            // computes — 1-hop callers, the transitive --impact blast radius, every --uses
                                                            // read/write/import/call/extends site, how much of the radius the tested= lens
                                                            // covers, and --dead-code's own zero-caller/internal-linkage shape at defs=1. FACTS only:
                                                            // risk= names what was found (none-found/possible-callers/uses-exist/untested-radius/tests-only/unmodelled/hedged/contract), never a
                                                            // go/no-go verdict. file:name disambiguates like --around/--lego.
    std::string_view sliceSpec;                            // --slice=SYM[:VAR] (lane/paper-slice): NAME-BASED intra-procedural def-use
                                                            // slice of VAR inside the ONE uniquely-resolved definition SYM (multiple defs
                                                            // refuse, listing spellings — the --edit-check §A6a rule). Bare --slice=SYM
                                                            // lists the sliceable locals. file:name disambiguates like --edit-check.
    std::string_view sliceFlow;                            // --slice-flow=back|fwd|both (lane/or-arise rung 2): transitive cross-statement
                                                            // data-flow slice — bounded BFS over reaching-definition def-use edges from the
                                                            // seed variable, the ARISE paper's own slicer semantics (a direction parameter;
                                                            // stops at the function boundary). Modifies --slice=SYM:VAR only; refused alone
                                                            // and on the bare inventory (a flow needs a seed variable). Value validated in
                                                            // validateConfig.
    int              sliceDepth = 0;                       // --slice-depth=N (1..32): the BFS depth bound for --slice-flow; 0 = unset,
                                                            // which serves the disclosed default 8 (depth= on the root always states the
                                                            // bound in force). Refused without --slice-flow — there is nothing to bound.
    std::string_view atSpec;                               // --at=FILE:LINE (ARISE get_enclosing_scopes parity): the enclosing-definition
                                                            // chain at one location, outermost->innermost. The SAME seed spelled @FILE:LINE
                                                            // in any SYM selector position resolves to the chain's innermost definition
                                                            // (graph.h::resolveAtSeed) — the no-name half of the file:line:name grammar,
                                                            // for the agent holding a compiler error / diff hunk / stack frame. A seed no
                                                            // indexed definition spans is refused with the shared diagnosis, never an
                                                            // empty chain.
    std::string_view replaceSymbolBody;                    // CLI-first write surface: the same transaction-safe engine as MCP
    std::string_view insertBeforeSymbol;
    std::string_view insertAfterSymbol;
    std::string_view editPayload;                          // --edit-payload=FILE|-: exact bytes; required for a CLI edit
    std::string_view editTargetFile;                       // --edit-target-file=SUBSTR: disambiguate same-named definitions
    bool             noPostCheck    = false;               // P9: --no-post-check — skip the receipt's folded edit_check + tests_to_run (MCP: post_check:false)
    std::string_view editPlan;                             // --edit-plan=FILE: versioned multi-edit JSON plan
    bool             editPlanDryRun = false;               // --dry-run: validate/preview without writes
    bool             editPlanApply = false;                // --apply: preflight all, then commit per-file atomically
    bool             prContext       = false;              // --pr-context[=BASEREF]: no-LLM review-evidence bundle for the diff (Wave-4)
    std::string_view prContextBase;                        // --pr-context=BASEREF: diff vs this ref (else the working-tree diff)
    bool             mergeScoutFlag  = false;               // --merge-scout was given at all (tracked separately from the CSV value so a bare
                                                             // `--merge-scout=` still routes to the handler and refuses loudly, rather than
                                                             // silently falling through to the default map)
    std::string_view mergeScout;                            // --merge-scout=REF[,REF...] (L1): read-only cross-branch overlap — per-ref
                                                             // changed symbols vs its merge-base with HEAD, pairwise same-symbol conflicts /
                                                             // same-file textual risks, and a fewest-conflicts-first landing order. The dirty
                                                             // working tree joins as an implicit extra arm. Single-root only (like --pr-context).
    bool             planLanesFlag   = false;               // --plan-lanes[=N]: the PRE-HOC lane plan —
                                                             // split across N worktrees, which lanes would collide and in what order
                                                             // should they land. Tracked apart from the count so a bare --plan-lanes
                                                             // (the --brief form) still routes to the handler. Single-root only.
    int              planLaneCount   = 0;                    // --plan-lanes=N: lanes to carve, 2..16 (auto-carve only)
    std::string_view laneTask;                               // --task="GOAL": what auto-carve partitions the ranked surface of
    std::string_view laneBrief;                              // --brief=FILE: one non-blank line per lane, each ranked on its own
    bool             whereisFlag     = false;               // --whereis was given at all (a bare/empty value still routes to the
                                                             // handler and refuses loudly rather than falling through to the map)
    bool             whereisFullText = false;               // --whereis-full-text: every t= prints whole, nothing else lifted (crossref.h whereisFullTextNext)
    std::string_view whereisListing;                        // --whereis-listing=defs|refs|all (default: defs when it lists more definitions than all, else the strictly shorter; crossref.h whereisServedListing)
    std::string_view whereis;                               // --whereis=SYM: every ref whose TREE contains SYM,
                                                             // HEAD first, with on-head= saying whether the live line has it at all.
                                                             // Scans each ref's FULL tree; each distinct blob is read once (content-
                                                             // addressed), so N refs cost ~one tree. Single-root only.
    bool             strayContent    = false;               // --stray-content[=SUBSTR]: per ref, the lines its own
                                                             // divergent work AUTHORED that HEAD lacks + a merged/superseded/unmerged
                                                             // verdict. SUBSTR filters the ref names. Single-root only.
    std::string_view strayFilter;                           // --stray-content=SUBSTR: only refs whose name contains SUBSTR
    bool             landingPlan     = false;               // --plan (with --stray-content): "which branches still hold
                                                             // real work, and in what order to land them" — selects the
                                                             // unmerged refs (dropping superseded ones) and feeds them to
                                                             // merge-scout's overlap + landing-order machinery. Alone it
                                                             // would silently no-op — refuses without --stray-content
                                                             // (the --detail/--flip companion-flag pattern).
    bool             abiFlag         = false;               // --abi (with --stray-content): the cross-branch ABI-BREAK gate
                                                             // — for every ref that changed a path HEAD declares a C-family
                                                             // struct/class in, model that struct LEXICALLY on the ref's
                                                             // blob (layout.h's own field-offset arithmetic, reused
                                                             // verbatim) and compare against HEAD's --layout-computed
                                                             // fields; report only DIFFERENCES, exit 2 on a real drift.
                                                             // Single-root only (like --stray-content).
    std::string_view evalStray;                             // --eval-stray=FILE: labelled verdict-accuracy
                                                             // eval for --stray-content. FILE is TSV `ref<TAB>verdict`.
                                                             // The verdict verbs classify rather than rank, so their eval is
                                                             // a confusion table, not recall@k like --eval-retrieval.
    bool             darkFlags       = false;               // --flags[=SUBSTR]: the dark-content dashboard — every
                                                             // #ifndef/#define compile gate, CMake option() and getenv() read, with
                                                             // its kind, default, guarded size and read sites.
    std::string_view darkFlagsFilter;                       // --flags=SUBSTR: only gates whose name contains SUBSTR
    bool             flipFlag        = false;               // --flip was given at all (a bare/empty value still routes to the
                                                             // handler and refuses loudly rather than silently doing nothing)
    std::string_view flipGate;                              // --flip=NAME (with --flags): the blast radius of turning ONE gate ON —
                                                             // the #if regions AND the constexpr-bool branches it governs, the
                                                             // symbols holding them, what those transitively reach, and the tests
                                                             // that cover them. Traverses the alias chain in both directions.
    bool             docDrift        = false;               // --doc-drift[=SUBSTR]: verify the markdown docs'
                                                             // CHECKABLE anchors (file:line refs, backticked symbol mentions,
                                                             // `= N` constants, `[N]` array extents) against the live index and
                                                             // report only the ones that no longer hold.
    std::string_view docDriftFilter;                        // --doc-drift=SUBSTR: only docs whose path contains SUBSTR
    std::string_view planLintFile;                          // --plan-lint=FILE (P3.2): the house PLAN format's
                                                             // STRUCTURE check — task cards vs the status ledger, every
                                                             // card's terminal status glyph, a stale hourglass line, an
                                                             // undischarged "owed" mention. Opt-in per file (never a
                                                             // directory sweep); read directly like --from-trace's FILE,
                                                             // not through the crawled index. Exit 2 when the file shows
                                                             // the recognized dialect AND carries a gating row — see
                                                             // src/planlint.h for the full grammar and its stated limits.
    bool             gateabilityFlag = false;               // --doc-drift --gateability (r26-stamp Task B): per-UNDATED-doc
                                                             // "what ONE annotation would make its live rows classifiable" +
                                                             // the projected repo-wide drift= if every listed doc got it.
                                                             // No-op without --doc-drift (cli.h below refuses a bare use).
    bool             withHistory     = false;               // --with-history: turn ON the git-history name oracle
                                                             // (src/gitoracle.h) for --doc-drift and --whereis. OPT-IN
                                                             // because the probe is ONE git log walk over all of HEAD's
                                                             // history — 0.8 s here, 3.0 s on a 2900-file/1863-commit
                                                             // repo, against default paths of 0.15 s / 0.64 s. The
                                                             // result is memoized per (repo, HEAD sha), so the second
                                                             // question on one commit is a cache load, not a walk.
    bool             layoutFlag      = false;               // --layout was given at all (a bare/empty value still routes to the
                                                             // handler and refuses loudly rather than falling through to the map)
    std::string_view layoutStruct;                          // --layout=STRUCT: the CPU/GPU contract view for one
                                                             // struct/class — COMPUTED field offsets/sizes/padding, every
                                                             // static_assert in the index that mentions it, and every same-name
                                                             // definition compared field-by-field (the mirror/stub drift check).
                                                             // file:name disambiguates like --around/--lego. Exit 2 on a mirror
                                                             // mismatch or a sizeof tripwire the computed size contradicts.
    bool             fieldAffinity   = false;               // --field-affinity[=STRUCT]: the CACHE-LOCALITY lens. Which fields are
                                                             // READ TOGETHER (a static field co-access affinity graph, Chilimbi
                                                             // PLDI 1999) but declared far apart, diffed against 64-byte cache-line
                                                             // geometry via the same LP64 offset model --layout uses. Bare = the
                                                             // whole repo, ranked by separation cost. ADVICE ONLY — it never
                                                             // proposes a reordering, because packing advice is non-monotonic
                                                             // (tight packing can induce false sharing).
    std::string_view fieldAffinityStruct;                    // --field-affinity=STRUCT: narrow the report to one aggregate. The
                                                             // AMBIGUITY universe stays the whole corpus either way (a field name
                                                             // declared by two aggregates is refused, never guessed) — see
                                                             // src/fieldaffinity.h::buildFieldOwners.
    std::string_view withProfile;                           // --with-profile=FILE: join --lint findings to the #PROF_TSV
                                                             // block a RIPWIRE_PROFILE build's report emitted — a finding whose
                                                             // enclosing symbol contains a scope site gains measured heat_*
                                                             // attributes (the SYZYGY advice-mode pairing: static shape ×
                                                             // PMU weight). Modifier of --lint only; refused loudly alone.
    std::string_view fromTrace;                             // --from-trace=FILE ('-'=stdin) (B11/L2): map a stack trace /
                                                             // sanitizer report / compiler-error text onto the indexed symbols —
                                                             // table-driven frame extraction (python/asan/node/compiler/generic),
                                                             // innermost-first ranking over IN-CORPUS frames only (out-of-corpus
                                                             // frames listed+counted, never ranked), emits a --for-style bundle.
    std::string_view runTrace;                              // --run-trace="CMD" (VT-1): EXEC-MODE --from-trace. Run CMD under
                                                             // `sh -c` (the make trust model: user privileges, inherited env,
                                                             // stdin=/dev/null, NO sandbox), capture stdout+stderr interleaved,
                                                             // and on a non-zero exit serve the from-trace bundle for the
                                                             // captured text plus a token-frugal <lines> cut of the relevant
                                                             // output lines; exit 0 gets a minimal success record, NO bundle.
                                                             // The command's exit code is ALWAYS disclosed on <run exit=>.
    int              runTimeoutSec   = 0;                   // --run-timeout=SECONDS: cap for --run-trace's command (0 = the
                                                             // default 600 s, disclosed as timeout_s=). At the cap the whole
                                                             // process group is killed and the record says timed_out="1" — an
                                                             // honest TIMEOUT, never an empty success. Modifier of --run-trace
                                                             // only; refused loudly alone (validateConfig).
    bool             noteAddFlag     = false;               // --note-add was given at all (a bare/empty value still routes to the
                                                             // handler and refuses loudly rather than falling through to the map)
    std::string_view noteAdd;                               // --note-add="TARGET: text" (B11/L3): append a field note (target = a
                                                             // canonical id path::scope::name, or a file path) to the committed,
                                                             // sorted .ripwire_notes at the repo root; date = git committer clock,
                                                             // NOT wall time. MUTATES a repo file — single-root only; prints the
                                                             // exact written line and touches nothing else.
    bool             notesList       = false;               // --notes (B11/L3): list all field notes grouped by target, dangling
                                                             // targets (no matching indexed symbol/file — legal) flagged. Read-only.
    bool             packTaskFlag    = false;               // --pack-task was given at all (a bare/empty value still routes to the
                                                             // handler and refuses loudly rather than falling through to the map)
    std::string_view packTask;                              // --pack-task="TASK" (B11/L4): the budget-shared task bundle — ONE call
                                                             // assembling, under ONE deterministic budget (default 16K tokens;
                                                             // --token-budget overrides), the orientation dance in FIXED order:
                                                             // (1) --for's own 40-row ranked head, (2) ONE full body — the key one,
                                                             // (3) its 1-hop caller signatures, (4) field notes, (5) tests_to_run,
                                                             // (6) --for's file-grain tail, filled LAST with everything left, in
                                                             // FIXED order ranking>body>callers>notes>tests>tail. Each section holds
                                                             // a FIXED, up-front proportional quota of the budget (rank45/body20/
                                                             // caller8/note2/test5/tail20, pct); an under-spent section's leftover
                                                             // quota rolls forward, so a small budget still zeroes a section
                                                             // eventually but never past its own fair share. Each section truncates
                                                             // rank-adaptively and the header reports EVERY truncation.
    int              partitionCount  = 0;                   // --partition=N (with --pack-task): fan-out form of the
                                                             // bundle — ONE shared common core plus N minimally-overlapping per-agent
                                                             // slices carved along the call graph's own Louvain communities, each
                                                             // through the SAME assembler. --token-budget then means the budget for
                                                             // ONE AGENT (core + its partition), not the whole document. 0 = off;
                                                             // legal range 2..16; alone (without --pack-task) it refuses loudly.
    bool             withGraph        = false;             // --with-graph (R8, with --for/--pack-task): append a compact MERMAID
                                                             // flowchart of the bundle's top-N (<=8) ranked anchors + their 1-hop
                                                             // call edges among themselves, as <graph fmt="mermaid"><![CDATA[...]]></graph>
                                                             // right before </ctx>. Reuses the --mermaid emitter's syntax, not a new
                                                             // one. Off by default (G5: additive) — omitted, output is byte-identical.
    bool             exportCcJson    = false;              // --export=cc.json[:FILE]: CodeCharta interchange export (Wave-4)
    std::string_view exportFile;                           // --export=cc.json:FILE: write to FILE (else stdout)
    bool             noRedact        = false;              // --no-redact: emit source/doc bodies VERBATIM (skip the credential redaction; local-only workflows)
    bool             refetch         = false;              // S3: --refetch: force a fresh git clone of a git-URL root instead of reusing the cached one
    bool             doctor           = false;              // --doctor: self-diagnosis (binary/PATH staleness, grammar load, cache-dir
                                                             // health, git reachability, tree-sitter version) — a DIAGNOSTIC verb, not
                                                             // the deterministic map; environment-dependent lines are its whole point.
    std::string_view agent;                                 // --agent=codex|claude: extend --doctor over that agent's LIVE binary/skills/hooks surface
    bool             skippedList      = false;              // --skipped (§P0.5d, §L1): WHY the index does not contain a file, and
                                                             // which files it DOES contain but cannot vouch for — one <f p= why=/> row
                                                             // per drop (oversize/excluded/unsupported-ext) plus <h p= why=/> rows for
                                                             // indexed-but-suspect files (degraded-parse/minified-suspect) and <e x=/>
                                                             // per unindexed extension. Read-only; exit 0 always.
    std::string_view inDir;                                 // --in=DIR (C1-b, 2026-09-12): with --rank-by=churn-decay, a root-relative directory —
                                                              // a second <recent scope=DIR> block follows the unchanged global one and the symbol
                                                              // map collapses to a counted stub; refused with any other verb (validateModifierGuards)
    std::string_view since;                                 // --since=REV|DATE: scope churn/co-change mining to commits after this point
    bool             includeBots = false;                   // --include-bots: keep bot-authored commits in churn / co-change (gitmine.h WHOSE HISTORY)
                                                              // (--hotspots/--cochange/--rank-by=churn). REV (e.g. HEAD~20, a tag) is
                                                              // deterministic; a git approxidate ("2 weeks ago") is wall-clock-relative
                                                              // by construction. Absent/unresolvable ⇒ unchanged all-history default —
                                                              // additive flag, degrades clean (never crashes on a bad value).
    bool             ok              = true;      // false ⇒ parse error / usage printed
};

// Both ingestion and ranking must agree on the spelling, or a malformed switch can change the cache view.
inline bool worktreePriorOn( bool reportInvalid ) noexcept
{
    if( const char* v = std::getenv( "RIPWIRE_WORKTREE_PRIOR" ) )
    {
        const std::string val( v );
        if( val.empty() ) { return false; }
        if( VALIDATE( val == "0" || val == "1", "RIPWIRE_WORKTREE_PRIOR takes 0 or 1" ) ) { return val == "1"; }
        if( reportInvalid ) { rw::emitTo( stderr, "ripwire: RIPWIRE_WORKTREE_PRIOR is set but is neither 0 nor 1 — working-tree prior OFF\n" ); }
    }
    return false;
}

// THE lean/rich decision, in ONE place. A rich ingest carries per-symbol persisted subtoken statistics
// (ingest_model.h builds them under this very flag), which is what lets lexicalScoresTiered score from
// lookups instead of re-tokenizing the whole corpus per query. Verbs that score MANY queries against one
// tree need it; single-query verbs are better off lean, because an expensive rich parse to save one scan
// is a loss (measured: --recall's entire lexical cost is ~0.03 s against --for's ~0.23 s).
//
// It is a FUNCTION rather than an expression inlined at the dispatch site because being an unverifiable
// enumeration is precisely how it went wrong: --eval-retrieval/-mined/-skills each score thousands of
// queries and were absent from it, so they re-tokenized the corpus ~6,000 times per run for as long as
// they existed, with nothing in any output naming the regime. Now --doctor derives its rich_verbs= roster
// by ASKING this predicate per verb (verbs_doctor.h), so the published roster cannot drift from the
// behaviour, and test/knownitemcheck.sh asserts that roster is both complete and discriminating.
inline bool needsValueUses( const Config& cfg ) noexcept
{
    // --safe-delete's uses= is --uses' own site scan (verbs_navigate.h collectUseSites): run lean, it read no role="read" site, so
    // `reg( (void*)handler )` was a read on --uses and uses="0" risk="none-found" on --safe-delete (CU-2). The two verbs share an ingest.
    return !cfg.usesSym.empty() || !cfg.safeDeleteSym.empty() || cfg.metrics || !cfg.forTask.empty() || !cfg.exemplar.empty()
           || cfg.contextRatio || cfg.nonlocalState || cfg.qualityPanel
           || !cfg.verifyClaim.empty()          // uses()/unused() claims count read/write use-sites
           || cfg.evalRetrieval || !cfg.evalMined.empty() || !cfg.evalSkills.empty()
           // LIKELY TO CHANGE TOO: --situ/--edit-check --task rank with the --for ranking, body words included (forgiven.h)
           || ( !cfg.laneTask.empty() && ( cfg.situ || !cfg.situFiles.empty() || !cfg.editCheckSym.empty() ) )
           // GIVEN: --pack-task --given reranks with --for's body-word term (a lean index scores it 0), as --for --given does
           || ( cfg.packTaskFlag && ( !cfg.givenSpec.empty() || ( !cfg.noRoute && cfg.roots.size() == 1 && worktreePriorOn( false ) ) ) );
}

inline bool startsWith( std::string_view s, std::string_view p ) noexcept
{
    return s.size() >= p.size() && std::memcmp( s.data(), p.data(), p.size() ) == 0;
}

// parse a NUL-terminated "...=<int>" value tail; reject empty / non-numeric / <1 / overflow
// (so `--top-k=` no longer silently becomes 0 = "emit ALL symbols").
inline bool parsePosInt( const char* s, int& out ) noexcept
{
    char*      end = nullptr;
    const long v   = std::strtol( s, &end, 10 );
    if( end == s || *end != '\0' || v < 1 || v > 1000000000 )
    {
        return false;
    }
    out = int( v );
    return true;
}

// parseNonNegInt (0 is valid, for --offset=0) lives in infra/sizeparse.h beside its u64 twin parsePosU64.

// §A10.2 — WHY a --limit/--offset value was refused, not just THAT it was. Both flags used to answer every
// bad value with the same one-liner, and for an out-of-range value that sentence is simply untrue:
// `--offset=999999999999` was refused with "needs a non-negative integer" when the value IS non-negative
// and merely exceeds the accepted range. The house refusal shape (used by --partition, --plan-lanes,
// --token-budget) names the flag, states the actual problem, and shows what to type instead.
//
// kPageValueMax is parsePosInt's own ceiling, restated here so the two cannot drift: the paging flags stay
// on exactly the range every other integer flag accepts.
inline constexpr long kPageValueMax = 1000000000;

// §B8.2 — the ONE sentence a bad flag VALUE is refused with, so the surface cannot grow a second dialect.
// Ten numeric arms each hand-wrote their own fprintf and every one of them drifted the same way: a single
// fixed sentence for empty AND garbage, with neither the offending value nor an example in it —
// `--zoom=` and `--zoom=zzq` were byte-identical refusals, so a caller whose $DEPTH expanded to nothing
// could not tell an unset variable from a typo without re-reading its own command line. The compliant
// shape was already in this file twice (refusePageValue below, refuseEmptyValue further down): name the
// FLAG, state the DOMAIN, echo what was GOT, show something RUNNABLE.
//
// `got` is a view because the --path arm's value is a slice of argv, not a NUL-terminated tail.
inline void refuseFlagValue( const char* flag, const char* wanted, std::string_view got, const char* example ) noexcept
{
    rw::emitTo( stderr, "ripwire: {} needs {} — got '{}', e.g. {}\n", flag, wanted, std::string_view( got.data(), got.size() ), example );
}

// Parse ONE paging value and, on refusal, print the reason itself. Returns false ⇔ the caller must set
// c.ok = false and bail — the arms stay one line each, which is what keeps 91 parse arms readable.
inline bool refusePageValue( const char* flag, const char* s, bool isZeroAllowed, int& out ) noexcept
{
    const long   least   = isZeroAllowed ? 0 : 1;
    const char*  wanted  = isZeroAllowed ? "a non-negative integer" : "a positive integer";
    char*        end     = nullptr;
    // first char must be a digit: strtol would accept "-1" (and " 12"), and a negative value must read as
    // "not an integer we accept" rather than as an out-of-range one
    const bool   isDigit = s[0] >= '0' && s[0] <= '9';
    const long   v       = isDigit ? std::strtol( s, &end, 10 ) : 0;

    // the paging flags' example is the flag itself at a round value — built here rather than passed in so
    // the two paging arms stay one line each, and printed through the shared refusal above so a change to
    // the sentence reaches every value-taking flag at once.
    char example[64] = {};
    rw::formatTo( example, sizeof( example ), "{}=100", flag );

    if( !isDigit || end == s || *end != '\0' || v < least )
    {
        refuseFlagValue( flag, wanted, s, example );
        return false;
    }
    if( v > kPageValueMax )
    {
        rw::emitTo( stderr, "ripwire: {}={} is out of range (the maximum is {}) — e.g. {}=100\n", flag, s, kPageValueMax, flag );
        return false;
    }
    out = int( v );
    return true;
}

// §A9 V1-4 — an EMPTY value is a MISTYPED VERB, not a request for the default map. `--grep=` (usually a
// shell variable that expanded to nothing) fell through every value-taking arm and printed the whole
// 6302-symbol ranked map at exit 0: the caller asked a question and silently got an atlas. Five verbs
// (--whereis / --pack-task / --community / --zoom / --exercises) already refused, each through its own
// hand-written sentence in its own handler. This is that refusal expressed ONCE, so a value-taking flag
// inherits it by filling in two table columns instead of by remembering to copy a paragraph — and so a NEW
// value-taking flag cannot ship without its author deciding, in the table, whether an empty value means
// anything for it.
//
// §B5 (capture-audit-4) made that last clause TRUE rather than aspirational: "deciding in the table" only
// binds arms that are IN the table, and 40 were not. 23 moved in, and the EmptyValue column beside the
// prefix makes the decision a required, named, consteval-checked field. The counts that used to sit in this
// paragraph are deliberately gone — a rotted count is trap-ledger #12, and kViewFlags/kHandWrittenFlagArms
// are the two places that state them, each with a gate that re-derives them from source.
//
// `flag` is the table's prefix spelling ("--grep="); the trailing '=' is dropped for the sentence so the
// refusal names the FLAG and the example names the spelling to type — the house shape refusePageValue and
// the --partition / --plan-lanes guards already use.
inline void refuseEmptyValue( std::string_view flag, const char* needs, const char* example ) noexcept
{
    const std::string_view bare = flag.substr( 0, flag.size() - 1 );
    rw::emitTo( stderr, "ripwire: {}= is empty — it needs {}, e.g. {}\n", std::string_view( bare.data(), bare.size() ), needs, example );
}

// #350: the memory guard's limit — parseByteSize's grammar, and never below the 64 MiB floor (memguard::kFloorBytes,
// restated here because cli.h does not include the guard): `--max-memory=512` meant 512M, and obeying it would stop
// every run at once. Shared by the flag and by RIPWIRE_MAX_MEMORY (main.cpp), so the two refuse the same values.
inline constexpr std::size_t kMaxMemoryFloorBytes = 64ull * 1024 * 1024;
inline bool parseMemoryLimit( const char* s, std::size_t& out ) noexcept
{
    std::size_t bytes = 0;
    if( !parseByteSize( s, bytes ) || bytes < kMaxMemoryFloorBytes )
    {
        return false;
    }
    out = bytes;
    return true;
}

// The self-documenting surface: a coding agent that finds the binary learns the WHOLE surface here,
// grouped by the question each flag answers. Keep this complete — it is the cold-start contract (README
// mirrors it). --help prints to stdout (exit 0); a parse error prints the same to stderr (exit nonzero).
// The --plan-lanes rows, split out of printUsage's one giant literal rather than appended to it: this verb's
// help carries the whole claim-key argument and the auto-carve caveat (the single most important sentence in
// it), which is a paragraph, not a row — and printUsage is already the longest function in this file.
inline constexpr char kHelpPlanLanes[] =
        "    --plan-lanes=N --task=GOAL   plan lanes BEFORE any code: which of N parallel worktrees would collide, and how to land them\n"
        "                               PRE-HOC lane plan: BEFORE a line is written, if this task is split across N isolated\n"
        "                               worktrees (N=2..16), which lanes would COLLIDE and in what order should they land.\n"
        "                               Where --merge-scout says \"these branches already conflict\", this says \"these lanes\n"
        "                               WOULD conflict if assigned this way\" — no ref to resolve, no archive, no re-ingest.\n"
        "                               JSON on stdout, always (redirect it: > .ripwire_lanes.json); ripwire writes no file.\n"
        "                               Exit 0 whenever a plan was produced, INCLUDING when conflicts are predicted (conflicts\n"
        "                               are data, and the landing order exists to handle them); exit 1 only for refusals.\n"
        "                               A claim keys on path+scope+name, never on id= (id degrades to a bare NAME when no scope\n"
        "                               was captured, so free functions in different files would collide); id= is carried per row\n"
        "                               for addressability, null when it would be bare, with id_addressable saying so. Three\n"
        "                               separate pair classes: conflicts[] (same claim key on both lanes — git will fight),\n"
        "                               same_file_risk[] (different keys, same file, aggregated per file), contract_touch[] (one\n"
        "                               lane's claim sits in another's blast radius — an adaptation, NOT a merge conflict). The\n"
        "                               conflict test runs on CLAIMS, never on blast radii. warnings[] carries every honest limit\n"
        "                               in band with a stable code. Each lane also carries an advisory execution object: the current\n"
        "                               Codex model + reasoning effort, selecting rule, exact structural signals and caveats under\n"
        "                               policy=codex-lane/v1. basis=structural-only: it does NOT understand task semantics, runtime\n"
        "                               behavior or security sensitivity; the orchestrator must override those cases. Single-root only.\n"
        "                               AUTO-CARVE SPLITS THE RANKED SURFACE, NOT\n"
        "                               YOUR SENTENCE: if your task has enumerable parts, use --brief and write one line per part.\n"
        "    --plan-lanes --brief=FILE  the explicit form of the above: one line per lane in FILE, N = the line count\n"
        "                               the explicit form of the above: one non-blank line per lane, N = the line count. Each line\n"
        "                               is ranked on its own — no community carve, no bin packing — so the lane boundaries are the\n"
        "                               ones you wrote. This is the mode whose precision is defensible; prefer it when you can.\n"
        "                               Lane isolation is a QUALITY argument, not a speed one (CAID, arXiv 2603.21489: 63.3% vs\n"
        "                               55.5% shared, largest gains on weaker lane models — and wall clock got WORSE).\n";

/// Print the authoritative CLI usage and flag catalog to the caller-provided output stream.
inline constexpr char kHelpHead[] =
        "ripwire — the \"ripgrep of AI context\": parse a codebase, rank symbols by Personalized PageRank,\n"
        "stream a deterministic minified XML map to stdout. Zero runtime deps. Languages: C++, C, ObjC/ObjC++,\n"
        "Metal (MSL, .metal — C++ grammar), CUDA (.cu/.cuh — tree-sitter-cuda, <<<>>> launches are call edges),\n"
        "Python, TypeScript (.ts/.tsx/.mts/.cts; .astro frontmatter), JavaScript, Java, Ruby, PHP (.php/.phtml), Lua, Elixir (.ex/.exs), Dart (.dart), Kotlin (.kt), Clojure (.clj/.cljs/.cljc/.bb), Smali (.smali), Zig (.zig), "
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
        "SystemVerilog/Verilog (.sv/.svh/.v/.vh — optional grammar, compiled in), "
#endif
        "Bash, Go, Rust, Swift, C#,\n"
        "GDScript (.gd — Godot; .tscn/.tres/.gdshader are NOT indexed);\n"
        "JSON, TOML, YAML (config keys); Protocol Buffers (.proto — message/enum/oneof/service/rpc/enum value definitions, no call edges);\n"
        "Markdown (.md/.markdown — headings are section symbols with spans).\n\n"
        "usage: ripwire <dir> [flags]            # default = the ranked map of <dir> on stdout; flags with no <dir> run on the current directory\n"
        "       ripwire <dir1> <dir2> ... [flags] # multi-root workspace: ONE merged graph over 2..16 checkouts\n"
        "                                        # (service+client, split monorepo). Paths are labeled <root>/<rel>;\n"
        "                                        # cross-root edges only on explicit evidence (path-resolved include/\n"
        "                                        # import, FFI binding) — same-name symbols in unrelated repos stay\n"
        "                                        # unlinked. Root order on the command line is irrelevant (canonical).\n"
        "                                        # Per-root git history; --quality-delta/--test-gate/--eval*/--arch\n"
        "                                        # baselines/--pr-context stay single-root (run them per root).\n"
        "       ripwire <git-url> [flags]        # shallow-clone the repo to a temp cache dir, then map it (https:// or git@)\n"
        "       ripwire wrap <agent>             # print the recipe to wire ripwire into claude|cursor|codex|aider|...\n\n"
        "  understand a codebase cold\n"
        "    <dir>                      ranked symbol map (start here)\n"
        "    --top-k=N                  keep only the N highest-ranked symbols (default 200)\n"
        "                               keep the N highest-ranked symbols (default 200) — applies to the default map,\n"
        "                               plain --query, and --format=candidates (incl. with --for). --for's OWN\n"
        "                               signature/lego/compose bundle self-limits via --pack-top-n instead — --top-k is\n"
        "                               INERT there (documented, not fixed — a real fix is a behavior change); to WIDEN a\n"
        "                               --for answer use --limit=N, the file-grain page (one row per file), not --top-k.\n"
        "                               --pack-task/--from-trace/--run-trace self-budget via --token-budget, not --top-k.\n"
        "                               --top-k=0 emits NO ranked map at all — ONLY the payload you asked for\n"
        "                               (--expand/--outline/--pack-signatures/--pack-top-n). Use it when you want the\n"
        "                               body and not the ~200-symbol map that otherwise rides along with it; the <ctx>\n"
        "                               root then carries est_tokens= (the payload's price, the number --token-budget\n"
        "                               gates on), since no map header is there to carry it.\n"
        "    --no-inventory             drop the default map's <inv> tier, the files and entries its ranked rows leave out.\n"
        "                               The default map appends <inv listed= unlisted=> after its ranked rows whenever they\n"
        "                               left out a file with code: <entry> rows (program entries by each language's own entry\n"
        "                               convention) and <ls> rows naming or counting every unshown file by directory. This\n"
        "                               flag drops it (the rows are unchanged either way). The tier never rides a map fitted\n"
        "                               to a token budget, nor a payload verb's ride-along map.\n"
        "    --max-tokens=N             budget the map to ~N tokens (binary-search top-K) — SHAPES the map to fit.\n"
        "                               THE FIT IS A BYTE CEILING, and it is deliberately CONSERVATIVE: N is converted at\n"
        "                               2.36 B/tok (the densest calibrated language, so N holds for any corpus) times a 0.90\n"
        "                               headroom factor. The map's own est_tokens uses THIS corpus's language-weighted rate\n"
        "                               instead, so a conformant fit REPORTS a number below the N you asked for — expect\n"
        "                               ~10-20% of N unused. The shaped map discloses both: max_tokens=N (asked) and\n"
        "                               fit_bytes=B (honoured). Consequence for composing it with --token-budget=N below:\n"
        "                               the two Ns are different units, so the same N on both is NOT a tautology.\n"
        "                               At a SMALL N the map's fixed floor (envelope + legend) can exceed fit_bytes with\n"
        "                               even one symbol emitted — that map says over_ceiling=1 rather than overshoot in\n"
        "                               silence, and its est_tokens can then exceed N. XML only: the --json map carries\n"
        "                               no max_tokens=/fit_bytes= keys yet, and its fit is measured in XML bytes.\n"
        "                               On --recall it SHAPES the doc bundle, and the ceiling is SPLIT ACROSS the docs\n"
        "                               rather than handed to the top hit: the budget serves the longest rank PREFIX it\n"
        "                               can give each doc a readable slice, then divides the bytes equally — a doc\n"
        "                               needing LESS than its share takes only what it needs and the surplus flows to the\n"
        "                               ones needing more. One long top hit no longer erases the rest of the corpus, and a\n"
        "                               bigger ceiling never returns FEWER docs. Docs past the prefix are dropped from the\n"
        "                               BOTTOM of the ranking; selection ORDER never changes. Every cut is DISCLOSED\n"
        "                               (header total=/shown=/capped=/truncated=/share_bytes=, a per-doc [truncated: X of\n"
        "                               Y bytes] marker, and a closing (capped: …) note); share_bytes= is that per-doc\n"
        "                               ceiling and is ABSENT when it bound no doc.\n"
        "                               On --for --detail=N it is a CEILING applied AFTER the answer's posture: the answer is\n"
        "                               the --detail=N answer asked without it, byte for byte, until its\n"
        "                               est_tokens exceeds N; past N it sheds in the --token-budget order below but never a\n"
        "                               ranked sigs row, and carries over_ceiling=\"1\" when what is left still does not fit.\n"
        "    --token-budget=N[K|M|G]    N tokens: a hard gate on the map, a soft row target on the task lenses\n"
        "                               two personalities depending on the verb:\n"
        "                                 - default map / --query / --recall: a CI GATE — exit 3 if the emitted DOCUMENT's\n"
        "                                   est_tokens exceeds N. That is the map PLUS every block appended after it\n"
        "                                   (<sigs>/<src>/<bodies>/<outline>), each charged from the bytes it actually\n"
        "                                   emits at the calibrated rate for what those bytes are — so\n"
        "                                   --pack-top-n=3 --token-budget=600 gates on the ~67KB it would stream, not on\n"
        "                                   the map alone. (test/tokenbudgetcheck.sh reports the live MAPE vs tiktoken\n"
        "                                   o200k when tiktoken is installed; the estimate is calibrated, never exact —\n"
        "                                   Claude's tokenizer is not public.) Within budget: exit 0, output unchanged.\n"
        "                                   ASSERTS and fails, vs --max-tokens which shapes to fit — composable: set\n"
        "                                   neither, either, or both (e.g. --max-tokens=16000 --token-budget=16K), but see\n"
        "                                   --max-tokens above: the two Ns are measured in different units.\n"
        "                                   Over budget, nothing of the artifact reaches stdout — only a small record\n"
        "                                   naming withheld_est_tokens= vs budget=, the same vocabulary --recall uses,\n"
        "                                   since est_tokens= is normatively about what a run PRINTED. On --recall the\n"
        "                                   check likewise runs BEFORE a byte of the bundle is emitted: stdout gets the\n"
        "                                   header line naming what was withheld, never the artifact just rejected.\n"
        "                                   --json GATES AT A DIFFERENT NUMBER for the same request, and NOT by a fixed\n"
        "                                   factor: the flag measures the DOCUMENT that was emitted, and whether JSON or\n"
        "                                   XML is smaller flips with RESULT SIZE on this corpus. Small: JSON wins\n"
        "                                   (MEASURED on src --top-k=20: est_tokens 1146 XML vs 899 JSON, ~22% smaller).\n"
        "                                   Large: XML wins instead (MEASURED on src --top-k=200: est_tokens 9405 XML vs\n"
        "                                   9724 JSON, ~3% LARGER) — the crossover sits near top-k~100-150 here, so the\n"
        "                                   same N can pass or fail differently under --json depending on dialect AND\n"
        "                                   size — never assume one direction, measure the request you actually gate.\n"
        "                                 - --for / --pack-task / --from-trace / --run-trace: a SOFT TARGET, always exit 0.\n"
        "                                   --for applies it AFTER the answer's posture: the answer is the one asked without\n"
        "                                   it, byte for byte, until its est_tokens (plus the blocks outside it) exceeds N;\n"
        "                                   past N it sheds in one fixed order, shed= naming what went — the blocks outside\n"
        "                                   est_tokens (held=\"budget\" with next=), the <sigs> rows' optional attributes, the\n"
        "                                   last <tail> and <hops> rows, the <fold> bodies, the last <bodies>, the docs of the\n"
        "                                   worst-ranked rows, the worst-ranked <sigs> rows (ranks 1..4 always ship); a cut\n"
        "                                   block's next= is the call without the budget. So a larger N never serves less.\n"
        "                                   --signatures-only, the --json dialect and the\n"
        "                                   --limit page keep a row target (rows stop once it is reached, rank 1..4 always\n"
        "                                   ship, <sigs next=> names the cut). --pack-task keeps its section shares (an explicit 16000\n"
        "                                   serves the default's sections); --from-trace its section pricing. No lens drops a\n"
        "                                   legend clause or the task echo for it, and none labels itself over_ceiling for it:\n"
        "                                   est_tokens= may exceed N (budget_tokens= says it is the target asked). --pack-task\n"
        "                                   without the flag keeps its hard 16K default (over_ceiling when it cannot fit).\n"
        "    --help-task=TASK           describe a task, get ONE recommended command back — or an honest abstention\n"
        "                               deterministic enhanced help: recommend ONE executable Ripwire CLI command for this\n"
        "                               repository and task, or abstain when evidence/applicability is insufficient. Reports\n"
        "                               the intent, integer score/margin and repository facts; never calls a model, executes\n"
        "                               the recommendation, or accesses the network. Structured claims/traces/symbols outrank\n"
        "                               lexical cues. Recommendation only; pipe trace text to stdin for --from-trace=-.\n"
        "                               A symbol NAME resolves as evidence only when it is identifier-shaped (camelCase,\n"
        "                               PascalCase, snake_case, a ::/. scope) or marked as code in the task text -- a\n"
        "                               short bare word (a lone letter, a SCREAMING name, or an ordinary word that\n"
        "                               happens to match an indexed name, e.g. django's F) does not resolve on its own.\n"
        "                               Wrap it in backticks (task text: `F`) or write it in call form (F()) to route on\n"
        "                               it by name.\n"
        "    --deadline-ms=N            with --help-task: answer within N milliseconds, or abstain while the index warms\n"
        "                               A cold index past N prints the abstention (exit 0) while a detached background run\n"
        "                               finishes the index, so the next call is warm; a warm or in-time run prints exactly\n"
        "                               what it prints without the flag. Built for prompt hooks with a hard timeout.\n"
        "                               Native Windows has no fork: there the run is synchronous and N is not enforced.\n"
        "    --for=TASK                 the task lens: say what you are doing, get the signatures and bodies to read first\n"
        // fn074 two-step (2026-12-17): ranks 2-10 improve only from a site the agent confirmed (forgiven.h); the flag
        // table lists --given under "Shaped by", which names it but not WHEN — this sentence is the when.
        "                               the task lens: ranked signatures + metrics framed for reuse. NEXT STEP: once you confirm\n"
        "                               a row is a site of the change, the same call with --given=SYM leads with it and reranks\n"
        "                               the rows after it around it. STOPS WHEN COMPLETE: the\n"
        "                               ranked head (<sigs total=>: the relevance floor within the top 40, or --pack-top-n) is\n"
        "                               the answer and every row of it ships. A ~7.5KB payload TARGET shortens row text toward\n"
        "                               it (tail signatures and doc excerpts first; <sigs shown=S total=T capped=\"1\"> with S=T\n"
        "                               marks a shrink); past_target=\"K\" counts the rows served past it. Only a\n"
        "                               runaway guard (30KB, a bug signal) cuts rows: over_ceiling=\"1\" and <sigs next=> serving\n"
        "                               them all (S printed of the T rows handed to the trim). The r=1 (top-ranked)\n"
        // §B7.5 (CA4): this said <sigs payload="capped"> — the STRING ENUM the §P8 vocabulary migration
        // replaced with the boolean capped="1" every other truncating element spells (serialize.h's own
        // comment records the rename). No output the tool can emit has contained payload= since; --help was
        // the last place the dead spelling survived, and a reader grepping their bundle for it finds nothing.
        "                               <d> row carries next=\"--expand=FILE:NAME\" — the one pasteable follow-up, the body\n"
        "                               that ends the search (defined here, not in the bundle's own header, which the\n"
        "                               token ladder does not charge). An explicit\n"
        "                               --token-budget=N sheds this answer to a soft target after its posture is chosen\n"
        "                               (exit 0; see --token-budget above) and the header reports the delivered est_tokens.\n"
        "                               THE FIRST LINE IS THE TITLE: a task's first newline ends its title. Every ranker reads\n"
        "                               that newline as a space (with stage 2 off, TITLE\\nBODY ranks exactly as \"TITLE BODY\");\n"
        "                               the learned stage 2 also weighs the rows whose name, scope, file and directory words the\n"
        "                               title spells, so with it on the title can move rows. A task with no newline is its own title.\n"
        "                               TASK FROM A FILE: --for=@FILE reads the task from FILE and --for=- from stdin, whole (trailing\n"
        "                               newlines dropped, as \"$(cat FILE)\" drops them), so an issue passes verbatim with no shell\n"
        "                               quoting. A value that begins with @ and holds no whitespace names a file; any other is the task.\n"
        "                               --for=@@TEXT is the literal task @TEXT. A task read from FILE echoes as @FILE on task= and on\n"
        "                               every --for= follow-up; a task that reads as a file name echoes as @@TEXT. An unreadable or\n"
        "                               empty FILE, a failed stdin read, or --for=- beside another stdin reader, exits 1 and says why.\n"
        "                               TERMINAL BY DEFAULT: after the signatures, the top-ranked symbols' FULL bodies ride\n"
        "                               inline (CDATA + callee signatures, the --expand shape) under a fixed extra body allowance —\n"
        "                               whole-body-or-not-at-all, rank-first, capped at the --pack-task candidate cap (6). The <ctx>\n"
        "                               root discloses it: bundle=\"auto\" bodies=\"N\" (bodies=\"0\" reason=\"budget\" when none fit) —\n"
        "                               on EVERY auto-mode run: a target the signatures alone exhaust still carries the attribute\n"
        "                               (with its legend and the empty <bodies shown=\"0\"> shell), and\n"
        "                               --for --json, which serves no bodies by design, says so with \"bundle\":\"sigs\". Only the\n"
        "                               caller-chosen postures (--signatures-only, --detail=N) are attribute-free.\n"
        "                               EDIT TASKS (the task reads as an edit) get the TOP FILE's bodies as act ranges instead:\n"
        "                               lean skip rows (p= n= l= e=) whose l..e join <act read=>, root body_form=\"edit\"; bodies\n"
        "                               in other files stay inline. RIPWIRE_BODIES_EDIT=0 (or RIPWIRE_ROUTING=0) serves them inline.\n"
        "                               ANCHOR-ONLY when the route names one: a query that NAMES a symbol gets THAT symbol's own\n"
        "                               body or NO body — never a same-named doc section, type stub or re-export shim from another\n"
        "                               file standing in for it. If the anchor's own body does not fit, the bundle serves nothing\n"
        "                               and says so, and the per-item over-budget comment names what was dropped.\n"
        "                               COMPACT ON THE CONCEPTUAL ROUTE: a query that anchors nothing (subtoken+body) gets the\n"
        "                               ranked map plus a <hops> section — the same candidate head's ONE-HOP callee signatures,\n"
        "                               the <calls> block a body carries — and NO body CDATA (save the owner body below), disclosed as bundle=\"compact\"\n"
        "                               bodies=\"0\" reason=\"compact-route\". Read the map, then --expand=SYM the one you want.\n"
        "                               A ranked function or method whose whole name is a word of the query (by name, not\n"
        "                               resolved) gets the first <h qword=WORD> rows, past that head: up to 3, each listing its\n"
        "                               callees to 100 names (capped=1 next= past it); more are counted as qword_cut= with next=.\n"
        "                               --auto-bodies restores the body walk there. The default serves every hop row.\n"
        "                               OWNER BODY: an explanatory question (how does, what does, ...) also carries ONE body\n"
        "                               after the hops, root bodies=\"1\" reason=\"owner\": a ranked callable whose whole name is a\n"
        "                               query word (the one calling another such owner first), else a method a ranked class owns\n"
        "                               (parser scope or span) named by a word, else no body - <bodies pick=\"name|member\">,\n"
        "                               by name, not resolved, not the only relevant body.\n"
        "                               Over 6000 B it is cut at a line end with next=. --token-budget never removes it (it is\n"
        "                               not a shed unit). MCP for serves the same body, --json none;\n"
        "                               RIPWIRE_NO_BODY_SLOT=1 turns it off (the A/B handle). That shape\n"
        "                               discloses on every run too: a target the signatures alone exhaust carries bundle=\"compact\" bodies=\"0\"\n"
        "                               reason=\"budget\" — four distinct reasons, never collapsed (compact-route = the route\n"
        "                               chose edges, no_candidates = nothing scored, budget = the ceiling was spent, owner = the\n"
        "                               owner body rides).\n"
        "                               ALIASES: a task name that is a C/C++ alias adds an <aliases> block (its chain to what it\n"
        "                               names); CLI XML only: MCP for, --json and --format=columnar carry none.\n"
        "                               An explicit --token-budget=N is a soft target over this whole answer, shed in the order\n"
        "                               --token-budget names; --pack-top-n sets the head. --compress composes: the served bodies (auto/anchor and\n"
        "                               --detail=N alike) go through the same comment-strip --expand uses, disclosed as\n"
        "                               compress=\"1\" on the <bodies> element (on the compact route, the owner body's).\n"
        "                               RANKING CONFIDENCE, disclosed not scored: the <ctx> root always carries\n"
        "                               confidence=\"high|low\" margin_pct=\"N\" — derived from the SAME relevance-cliff gap\n"
        "                               statistic --adaptive cuts at (no new scorer, no behavior change; the --json dialect\n"
        "                               carries the same two keys). low means the ranking is FLAT (no material score cliff\n"
        "                               and more positive matches than the head shows) — treat the set as a starting point,\n"
        "                               not an answer; high means a material cliff inside the served head (margin_pct= is\n"
        "                               that drop as a whole percent) or every positive match already shown, or — the FILE\n"
        "                               GAP, RIPWIRE_ROUTING=0 turns it off — the best row of any other file trails r=1 by 20\n"
        "                               percent or more: the root then also carries file_gap_pct=\"N\" (present-only, never\n"
        "                               over a homonym decline or an unproven anchor).\n"
        "                               COVERAGE, and the widening page: on a THIN answer only, the root also carries\n"
        "                               coverage=\"N\" — the IDF-weighted share (whole percent) of the task's subtokens found\n"
        "                               in the top-ranked symbol's name, doc or body; an unmatched subtoken weighs as the\n"
        "                               rarest, so a \"(#12147)\" token honestly lowers it. THIN = coverage under 50, or a ranked\n"
        "                               head spread over fewer than 3 files: coverage= and its legend clause ride the root\n"
        "                               (present-only: a confident answer carries neither) and the r=1 row's next= names\n"
        "                               --for=TASK --limit=40 instead of --expand — the FILE-GRAIN WIDENING PAGE:\n"
        "                               <files task= route= root= coverage= shown= total= capped= …><f p= score= n= sym=/>…,\n"
        "                               ONE row per positive-score file (~100 B each), ranked file-first by score= = the\n"
        "                               IDF-weighted share of the task's subtokens the file's top 8 symbols cover between\n"
        "                               them (a term counts once however often it recurs, so one huge file cannot\n"
        "                               monopolise; ties by the best symbol's lens score, then path), n= its positive-score\n"
        "                               symbols, sym= its top symbols. --limit=N sets the rows, --offset=M pages (the house\n"
        "                               quintet + next= on a cut page). The page takes NO bundle-shaping flag (--json,\n"
        "                               --format=candidates, --detail, --signatures-only, --auto-bodies, --adaptive,\n"
        "                               --token-budget, --top-k …): each is refused beside --limit, never ignored. Measured\n"
        "                               on the routing-loop ladder (RocksDB, frozen 30): the follow-up that completes\n"
        "                               answers where a body cannot.\n"
        "                               <lego>/<compose> COLLAPSE TO A COUNTED STUB BY DEFAULT (L2, a disclosed cut, never a\n"
        "                               silent one): when the ranked set names an interface with implementors, or a HAS-A\n"
        "                               field edge into/out of it, the bundle used to spend the full <iface>/<m>/<impl> method\n"
        "                               contract or <field> row list on it — the STUB instead says only how many rows the\n"
        "                               section held: <lego total=\"N\" shown=\"0\" capped=\"1\" next=\"…\"/> (same shape for <compose>).\n"
        "                               No stub for a section that would be EMPTY (an absent section stays absent). total= is\n"
        "                               that section's own pre-cap row count (packLego's post-dedup interface count; every\n"
        "                               matched HAS-A edge for compose, which caps nothing). next= carries the one restoring\n"
        "                               spelling that returns BOTH sections byte-identical to the un-stubbed render, in ONE\n"
        "                               call: --sections=lego,compose.\n"
        "    --sections=lego,compose    (with --for) opt back into the full <lego>/<compose> render the stub above replaces\n"
        "                               (with --for=TASK) restore the <lego>/<compose> sections the ranked bundle collapses to\n"
        "                               a counted stub by default — this IS the stub's own next= spelling, so pasting it back\n"
        "                               unchanged is enough. A comma-separated, order-insensitive, closed set (lego and/or\n"
        "                               compose, each named at most once); every other section of the bundle is unaffected —\n"
        "                               the <sigs> budget is the stubbed answer's, under an explicit --token-budget too\n"
        "                               (a soft target sheds the answer after its posture).\n"
        "    --signatures-only          (with --for) signatures only: no automatic bodies in the bundle\n"
        "                               (with --for) opt out of the terminal-by-default bundle: no auto bodies, no bundle=\"auto\"\n"
        "                               attribute — the signatures-only lens exactly as before. Contradicts --detail=N (refused\n"
        "                               together); --detail=N remains the explicit body knob and supersedes the automatic pick\n"
        "    --auto-bodies              (with --for) restore the automatic body walk on the conceptual route\n"
        "                               (with --for) opt out of COMPACT conceptual serving: restore the rank-first auto <bodies>\n"
        "                               walk on the subtoken+body route (bundle=\"auto\", up to 6 full bodies) instead of the\n"
        "                               <hops> edge section. Inert on the name-exact route, where the allowance already runs.\n"
        "                               Contradicts --signatures-only and --detail=N (refused with either)\n"
        "    --given=SYM[,SYM]          (with --for) you already know a site of the change: it leads the rows, and the function rows of\n"
        "                               the top files that change WITH it follow (body words, call edges, same class, line distance)\n"
        "                               With --pack-task the bundle ranks the same way and serves its one body for the best other row.\n"
        "    --no-route                 (with --for) skip the query-shape router and always rank by subtoken+body BM25\n"
        "                               (with --for/--query) force plain subtoken+body BM25. Routing is now the DEFAULT: a deterministic,\n"
        "                               confidence-gated query-shape router picks name-exact BM25 when the query NAMES a symbol (identifier\n"
        "                               syntax, or every content word is a symbol name) else subtoken+body, and prints which/why in the\n"
        "                               header. It only routes with a query (the plain map is unaffected). --no-route restores the old behavior.\n"
        "                               A name-exact header also names its EVIDENCE: anchors: word(defining/file) per anchoring word, +N when N\n"
        "                               further definitions share that name, or word(syntax) when the word routed on camel/snake SHAPE and names\n"
        "                               nothing. Paths deeper than two segments print top/.../basename. Discount a one-use test helper yourself.\n"
        "                               Routing also carries the QUERY-SHAPE document demotion: when the task text parses as a stack trace,\n"
        "                               sanitizer report or compiler diagnostic, or as a pasted issue-template form, the DOCUMENT tier scores\n"
        "                               down (repo meta-prose - issue templates, CONTRIBUTING, changelogs - twice as hard) and route= names the\n"
        "                               shape, its evidence and both factors. Demotion, never exclusion, and the mention anchor still lifts a\n"
        "                               document the task NAMES. --no-route has no route= to disclose it in, so it does not demote either.\n"
        "                               Routing also puts CHANGE LOGS (CHANGELOG*, CHANGES*, HISTORY*, NEWS*, RELEASES*, release-notes/)\n"
        "                               and TRANSLATIONS of a default-language doc (README.zh-CN.md beside README.md, docs/ja/x.md beside\n"
        "                               docs/en/x.md) LAST in doc-mention surfacing, lifted to x0.35 of the usual height; their own match\n"
        "                               score is untouched. A task about changes (added, changed, removed, release, version...), about\n"
        "                               translation, or naming the file or its language tag keeps the usual lift; --no-route turns it off.\n"
        "                               route= is a CODE: name-exact(X) = the task names symbol X (the anchors: clause after it is the\n"
        "                               evidence); subtoken+body = the conceptual ranker over names and bodies; subtoken+body:broad = a\n"
        "                               one- or two-word query where plain rg may also win; subtoken+body:declined(word;N-carriers,M-defs)\n"
        "                               = a name hit refused because the word is a common name (N names carry it, M definitions);\n"
        "                               a descriptive subject's plain words beside an exact symbol append \"; dropped: word(N-defs) ...\" (they\n"
        "                               are not anchors; ask for a word alone to read it as a name), and so do a question's call/invoke words\n"
        "                               beside an identifier with a source definition (the question words then do not rank either); a\n"
        "                               name-exact anchor no source file defines\n"
        "                               appends \"; anchor has no source definition (...)\" and confidence= reads low (with two or more such\n"
        "                               definitions the words rank instead: subtoken+body, \", not committed: ranked as words; hint anchors: ...\");\n"
        "                               so does one whose ranked\n"
        "                               head is neither the anchor nor in its file, appending \"; anchor is not the ranked head (r=1 is X in P)\".\n"
        "                               A conceptual route whose subject names one function carries <callers by=\"subject\">, and so does a\n"
        "                               sentence that `backticks` one function and asks what calls or depends on it; a sentence that spells\n"
        "                               code and asks for callers or a path but gets no such block ends with <reask next=\"--callers=X\"/>\n"
        "                               (--impact=X when it asks what a CHANGE reaches; or --path=A,B), the bare call that answers it.\n"
        "                               A hand-off to --callers/--impact (that re-ask, the <graph_verb> callers block, the <callers> hop's\n"
        "                               next=) counts the verb's rows first: when its default call would list only a first page, no page is\n"
        "                               appended and the hand-off says windows=\"1\", next_total=N (the verb's own count, a floor) and\n"
        "                               next= the one call that lists every row (the same rows in columnar form, limit N); a verb that does not\n"
        "                               window is handed off as before (RIPWIRE_NO_WINDOW_HANDOFF=1 turns this off). A shape\n"
        "                               demotion appends \"; doc tier demoted (...)\". On the rows, sc= is the enclosing scope and the full id\n"
        "                               is p::sc::n (p= of the row or its <f>) - the spelling --expand/--callers/--impact/--uses accept; a member\n"
        "                               row folds its stored scope into n=Owner.name where the index defines that scope as a type or module (Owner::name C/C++/Rust, Owner#name Ruby): id p::n.\n"
        "    --adaptive                 (with --for/--query) cut the result at the relevance cliff instead of at a fixed K\n"
        "                               (with --for/--query) cut the result at the relevance CLIFF — the largest relative score gap\n"
        "                               (Adaptive-k), floor 5, ceiling = the existing top-k; a sharp query returns few, a flat/broad one\n"
        "                               hits the ceiling. Prints [adaptive: kept K of N ...] in the header. Without it, output is unchanged.\n"
        "    --explain-rank[=all]       (with --for/--pack-task) say why each row the learned stage-2 pass scored sits where it is\n"
        "                               (with --for/--pack-task; MCP for/explore/pack_task take explain_rank=\"head\"|\"all\")\n"
        "                               append a <stage2_explain> block before </ctx>: per row its learned score (exact), its place\n"
        "                               before and after the pass, and the three features that moved it most with their values\n"
        "                               (path-based attribution: approximate per feature; start + base + credits = the score).\n"
        "                               Bare: the head after the pass and every row that entered or left it; rows= counts every\n"
        "                               scored row, listed= those shown, why= names the cut. =all lists every scored row.\n"
        "                               ran=\"0\" why= when no learned pass ran (RIPWIRE_STAGE2=0, a task under 200 characters,\n"
        "                               --no-route, the hand blend, a --for routed to a verb). Outside est_tokens. Without it the\n"
        "                               answer is byte-identical.\n"
        "    --no-mention-boost         (with --for) stop lifting what the task text names: a path, module, Type.method or identifier\n"
        "                               (with --for) disable the query-mention anchor. By DEFAULT, a file or dotted module\n"
        "                               literally NAMED in the task text (a path, `pkg.module` — even inside a URL) has its\n"
        "                               symbols' SCORE lifted to within 5% of the top score; the header says what anchored. That\n"
        "                               is a score promise, not a rank one: on a flat/tied head the anchored hit can still land\n"
        "                               several ranks below #1. Each further named file lands a further 5% lower. On the prose route\n"
        "                               the file-evidence prior runs after the anchor and can add up to 15% of the top score to\n"
        "                               other rows; the header says so when it ran. On the prose route a task WORD that spells a\n"
        "                               file's name (not a named file) gets a separate bounded \"stem lift\" (file rank 2-10, no 5% promise), counted\n"
        "                               apart in the header; mention_anchored= totals both.\n"
        "                               A SYMBOL named directly takes the same first slot: `Type.method`,\n"
        "                               `ns::fn`, `mod.fn`, or a verbatim identifier with identifier shape (snake_case, camelCase),\n"
        "                               call syntax (`name()`; off for the WHOLE task once it carries pasted code: a ``` fence, an\n"
        "                               indented line or a stack trace) or backticks, defined in at most 3 files (each file's best\n"
        "                               definition, a prototype beside its definition counting once; test/fixture files only if the\n"
        "                               task names them). Up to 8 named symbols are lifted per task: `Type.method` matches first,\n"
        "                               which may fill all 8, then identifier-resolved symbols (bare, call syntax, `ns::fn`, or a\n"
        "                               dotted name that matched no `Type.method`), at most 2 of them, in text order. The 2 count\n"
        "                               definitions, not names: a name defined in two files spends both, and a prototype beside its\n"
        "                               definition adds none. A name in more files is lifted at ONE of them when another task word is\n"
        "                               that file's stem or directory name and names no other (\"nftables syncProxyRules\").\n"
        "                               Named symbols past either cap are disclosed by mention_syms_capped=.\n"
        "                               Only the first 64 identifiers are read, and the rest are disclosed\n"
        "                               by mention_idents_capped=. Plain words never qualify (\"run the tests\" lifts no run()).\n"
        "                               Inert (byte-identical) when the text names nothing indexed. RIPWIRE_NO_MENTION=1\n"
        "                               disables it everywhere (incl. MCP `for`).\n"
        "    --no-doc-mention           (with --for) stop surfacing markdown docs that name the task's top symbols\n"
        "                               (with --for) disable doc-mention surfacing. By DEFAULT, a markdown doc that names one of\n"
        "                               the task's top-resolved symbols in a `backtick` (the same doc<->code edges --mentions=SYM\n"
        "                               reads) is lifted into the bundle, strictly below that symbol's own score — closing the\n"
        "                               \"the doc explains it but shares no words with the query\" gap. Inert (byte-identical)\n"
        "                               when no resolved symbol has a mentioning doc. RIPWIRE_NO_DOC_MENTION=1 disables it\n"
        "                               everywhere (incl. MCP `for`/`pack_task`).\n"
        "    --lego=TYPE                show one interface and every class implementing it — the contract, then the existing impls\n"
        "                               the interface->impls view for ONE named interface/base: its signature, method contract,\n"
        "                               and every implementor (own-language only). file:name disambiguates a same-named type.\n"
        "                               No contract for a language this surface cannot read soundly: methods=0 caveat=… says so.\n"
        "                               Implementors BELOW a direct one follow as via= depth= rows (transitive=N), 200 a page,\n"
        "                               walked through PROVEN extends clauses only (base_by=name: bound by spelling); --limit/--offset page them.\n"
        "    --exemplar=TASK|KIND       before you write: the repo's best existing example of this kind of code, to imitate\n"
        "                               before you write: the repo's best-in-class instance to IMITATE. Just pass a plain task —\n"
        "                               --exemplar=\"format byte sizes\" — and the KIND is inferred from the top match; or name a\n"
        "                               KIND directly (fn|method|class|struct|iface|var). Picks by ROLE — lowest cognitive cx\n"
        "                               under a hard ccx ceiling, then tested + highest fan-in; test-fixture paths de-prioritized —\n"
        "                               NOT text similarity (similar-snippet retrieval measurably hurts). A weak task match falls\n"
        "                               back to fn (low_confidence=1); a good task match whose pick shares no word with it adds\n"
        "                               off_task=1 beside low_confidence=1; an all-over-ceiling kind flags over_ccx_bar=1\n"
        "    --recall=TASK              search the DOCS, not the code — the most relevant plans, designs and notes, in full\n"
        "                               recall the most relevant DOCS — memory/plans/designs, full bodies (md, .ipynb/.html/.csv,\n"
        "                               plus Office/PDF via the optional markitdown bridge). This is the tool's LARGEST output:\n"
        "                               its header reports est_tokens + total=/shown=/capped=, where total= is the TRUE relevant\n"
        "                               count (score > 0) and shown= is what this run actually emitted. The header's \"of N document\n"
        "                               files\" denominator counts every file the index carries as a DOCUMENT — .md plus the\n"
        "                               docparse'd .ipynb/.html/.csv — so it is a SUPERSET of --doc-drift's docs=, which is an\n"
        "                               extension test (markdown only). Two populations, two names, deliberately. --top-k=N shapes HOW MANY\n"
        "                               docs are emitted (default 6, not the general --top-k default of 200). Recall defaults to an\n"
        "                               8000-token body ceiling; --max-tokens=N overrides it and shapes to fit (disclosing each cut),\n"
        "                               while --token-budget=N gates the finished artifact (exit 3, nothing streamed).\n"
        "                               A doc WITH HEADINGS is served as whole SECTIONS in relevance order, each section's unit being\n"
        "                               its OWN PROSE — its heading line up to the next heading of any depth — so units tile instead\n"
        "                               of nesting and a parent no longer swallows the subsection that answered. Sections are\n"
        "                               admitted while they fit and the first that does not stops the walk, so WITHIN one document —\n"
        "                               with the served document SET held fixed — a bigger ceiling returns a SUPERSET rather than a\n"
        "                               repacked set. ACROSS documents that guarantee does not hold: raising the ceiling can pull in\n"
        "                               another document, and §C4 water-filling then re-divides the shared budget, which can shrink\n"
        "                               an already-served document's own slice; share_bytes= is exactly that re-division disclosed.\n"
        "                               The sections= note reports how many were served of how many matched, dropped_by_budget= what\n"
        "                               the ceiling cost, and lines= the ranges actually PRESENT in the emitted body rather than the\n"
        "                               ones merely selected. Ranking is per SECTION: each section is scored on its own text against\n"
        "                               the corpus of document sections (code does not count), and a file ranks by its best section;\n"
        "                               text before the first heading is a section when it holds prose. An HTML page is read from its\n"
        "                               content region (<main>, else <article>, else a content <div>), without nav, sidebars, headers,\n"
        "                               footers, search or tables of contents; headings and <section id> are its sections, and lines=\n"
        "                               names the HTML file's own lines. A directory mirroring the level above (>=4 docs, >=3/4 of\n"
        "                               them at the same relative path one up: a version or language copy) is left out of the\n"
        "                               ranking; the header says mirror_skipped=N mirror_dirs=\"a,b\" (first 5; mirror_dirs_named=K\n"
        "                               when it names fewer). A query of more than 1024 distinct terms scores on the first 1024\n"
        "                               and the header says terms_capped=1 terms_total=N.\n"
        "                               GENERATED documents rank LAST by default — a doc that declares itself generated in\n"
        "                               its first lines, or is >=5x the median doc's size AND mostly ```-fenced quoted output\n"
        "                               AND under 15% prose of its own (a capture/API dump quotes every term, so BM25 hands\n"
        "                               it every query; a reference page with prose between its examples is not demoted).\n"
        "                               Never dropped: it still wins when nothing else matches. Each one says\n"
        "                               [generated_demoted: marker|size+fences] on its own line; the header tallies\n"
        "                               generated_demoted=N and names the first 5 best-first in generated_demoted_paths=\"a,b\"\n"
        "                               (% \" , and space percent-encoded; generated_demoted_named=K when it names fewer than N)\n"
        "    --tree                     orient file by file: each file's top symbols, 80 files by default\n"
        "                               file-by-file orientation map (top symbols per file). Default window: the 80 files with the\n"
        "                               best-ranked symbols (shown=/capped=/total=/next_offset= disclose the cut, next= pastes the\n"
        "                               next page); --limit=N/--offset=M window it explicitly (--limit=100000 = every file)\n"
        "    --html[=FILE]              write the map as a self-contained interactive call graph you can open in a browser\n"
        "                               self-contained HTML force-directed call graph of the DEFAULT map (no CDN — redirect or\n"
        "                               write FILE). A navigation or report verb answers instead of the map, so --html beside one\n"
        "                               refuses rather than writing nothing. The page OPENS on the whole selected map, so the run is\n"
        "                               the picture; FILE#node/SYM/2 opens one symbol's neighbourhood and FILE#overview the module\n"
        "                               (community) list\n"
        "    --color-by=MODE            (with --html) colour the nodes by lang, community, complexity, churn or tested\n"
        "                               (with --html) node colour: lang (default) | community | cx | churn | tested — the page embeds all\n"
        "                               five and keeps a live selector; the flag only sets the initial mode\n"
        "    --order=MODE               choose emit order: stable, important-first (the default), or important-last\n"
        "                               emit order: stable (path/id order — provider KV-cache hits across re-runs) |\n"
        "                               important-first (rank order, the default; no auto-flip) | important-last\n"
        "                               (highest-rank content emitted last — recency bias for an LLM). Large default\n"
        "                               maps auto-flip to important-last past ~50% of a nominal 32K window\n"
        "                               (est_tokens>16000) unless MODE is explicitly given.\n"
        "    --no-stable                (--mcp/--listen only) turn off the stable ordering those two enable by default\n"
        "                               opt out of the stable ordering that --mcp/--listen enable by default. Read ONLY there:\n"
        "                               on the CLI it changes nothing and says so on stderr (the map is important-first\n"
        "                               unless you pass --order=stable)\n\n"
        "  navigate / answer a question\n"
        "    --around=SYM               ego graph around SYM   [--around-depth=N, default 1] [--around-fanout=K, default 32]\n"
        "                               (default depth 1 since 2026-09-05: depth 2 was 3x the whole default map on this repo; the\n"
        "                               root's depth= says which; --around-depth=2 restores the 2-hop neighbourhood)\n"
        "                               the root echoes all three (of= depth= fanout=), so the boundary of what could appear is readable\n"
        "                               and, when a bound actually CUT, which one: depth_truncated=\"1\" (a symbol one hop past depth= is\n"
        "                               absent) / fanout_cut=\"N\" (N distinct symbols the fanout cap dropped, absent from the whole answer,\n"
        "                               exact not a floor). Neither is emitted when its bound cut nothing, so absent = the bound did not\n"
        "                               bind and raising it would return nothing new\n"
        "    --callers=SYM              show SYM's direct callers (1-hop in-edges)\n"
        "                               who calls SYM (1-hop in-edges). file:name disambiguates a same-named symbol across files (like --around/--lego);\n"
        "                               Scope::name picks one scope's definition — the sym= spelling edit-check prints resolves everywhere.\n"
        "                               Each caller row's sites_at= lists its call sites as lines in its p= file, else file:line (16 at most: sites_total=)\n"
        "                               A call the resolver DECLINED to bind whose candidates include SYM is a <dc in= p= via=\"declined\"> row:\n"
        "                               a call site, never an edge or a count= row (16 at most, file-first: shown_dc=, dc_next=).\n"
        "                               A windowed answer (has_more=\"1\") names in all_next= the ONE call that lists every caller, in columnar form\n"
        "    --callees=SYM              what SYM calls (1-hop out-edges). file:name disambiguates like --callers; each call it makes that the\n"
        "                               resolver declined to bind is a <dc n= l= via=\"declined\"> row, never an edge or a count= row;\n"
        "                               a call of an in-tree name that kept no edge and no <dc> (every def ruled out: another language, the written\n"
        "                               qualifier) is named once on the <unres n= calls= more=> line\n"
        "    --uses=SYM                 show every place SYM is used, not just called — reads, writes, imports, extends\n"
        "                               the statically resolvable use-sites of SYM (role=call|macro|read|write|import|extends|type, file:line); external=\"1\" if SYM has no in-corpus def.\n"
        "                               file:name or a \"::\" spelling narrows defs= AND the role=\"call\" sites (kept only where the call RESOLVES to a chosen def —\n"
        "                               --callers' own narrowing); read/write/import/extends carry no resolution and stay name-matched.\n"
        "                               narrowed_roles=/defs_of_name=/call_sites_of_name= (qualifier only) disclose what narrowed and\n"
        "                               the un-narrowed totals; a file: qualifier naming a file with no such def REFUSES, like --callers/--impact\n"
        "                               Owner.field (also Owner::field, or the id=) — a MEMBER VARIABLE's own use-sites, RESOLVED per site: this->f/self.f/bare f\n"
        "                               inside the owner pin; v.f pins through v's recorded type, else every owner is a candidate and the row carries amb=K\n"
        "                               (never a silent pin); write = assignment/compound/++ (address-of and by-reference passing are NOT claimed). A bare\n"
        "                               field name shared by several owners REFUSES with the Owner.field spellings; C/C++/Python fields only, others refuse\n"
        "    --graph-query=EXPR         query the call graph directly: pick a node set, filter it, walk it, combine the results\n"
        "                               composable node-set query over the call graph: sources name(\"X\")/all; filters kind|cx|ccx|fanin|file|layer|doc;\n"
        "                               bounded closure callers|callees(SET[,depth]); joins and|or|not.  e.g. and(callers(name(\"foo\"),2),kind(all,fn));\n"
        "                               cx(SET,N) keeps cyclomatic complexity >= N; ccx(SET,N) keeps cognitive complexity >= N (nesting-weighted,\n"
        "                               SonarSource-style; 0 on a non-function), e.g. ccx(kind(all,fn),15) for the functions over Sonar's bar;\n"
        "                               a row carries the metric a filter tested: in= (callers) for fanin(); on a fn/method, cx= and ccx=;\n"
        "                               file() regex example: file(\"src/.*\\\\.cpp\") (or in bash, use single quotes: file('src/.*\\.cpp'))\n"
        "                               doc(SET,\"RE\") keeps nodes whose doc comment (read past #[..] and @decorator lines) or docstring\n"
        "                               matches RE, case ignored, to search a library by purpose: doc(kind(all,cls),\"title bar|navigation\");\n"
        "                               RE is matched against the whole comment and the whole docstring, never a cut prefix\n"
        "                               layer(SET,NAME) keeps the architecture layer NAME (game|infra|render|math|audio|ai|test) — the SAME\n"
        "                               built-in directory-name taxonomy the map prints as layer= on a file node, so the two cannot disagree.\n"
        "                               It does NOT read a --arch=FILE rules file: --arch is a verb and outranks --graph-query, so the two never\n"
        "                               run together. An unknown layer word, or ANY layer() against a tree where no path names a layer, is\n"
        "                               REFUSED (exit 1) rather than answered count=\"0\" — 0 there would read as \"no such code\".\n"
        "                               a name(\"X\") literal matching NO indexed symbol refuses with a did-you-mean (a typo is not a count=0);\n"
        "                               a query whose names all resolve but that selects nothing still reports count=\"0\" — that IS a measurement\n"
        "                               (including a VALID layer with no members in a tree that does have layers).\n"
        "                               file() matches the ROOT-RELATIVE path that p= prints, so ^src/ anchors at the root and the directories\n"
        "                               the tree was cloned into never match. A file() regex that cannot be screened, compiled or finished\n"
        "                               (the engine abandons the match) is REFUSED at exit 1, never answered with a count.\n"
        "                               Ranked result set is capped at --top-k (default 200); --limit overrides that cap (raise or lower it),\n"
        "                               --offset pages past it — see --limit=N --offset=M above\n"
        "    --external-surface         list the names this repo uses but never defines — its stdlib and third-party surface\n"
        "                               names referenced but never defined in-corpus (the stdlib/third-party surface), by ref count;\n"
        "                               each row's lang= is the REFERENCING file's language — a name called from several languages\n"
        "                               (e.g. printf: C stdio call vs Bash builtin) gets one row PER language, not a merged count.\n"
        "                               Default window: 100 rows (shown=/capped=/next_offset=, next= pastes the next page; --limit=N\n"
        "                               raises it) and the sh BUILTINS (echo printf cd exit test …) are dropped — builtins_excluded=\n"
        "                               counts them; --include-builtins keeps them\n"
        "    --path=SRC,DST             shortest directed call-path SRC -> DST\n"
        "    --defs=NAME[,NAME...]      list the definitions each name binds (up to 16 names), with the spelling that picks each alone\n"
        "                               per definition: file:line, kind, class=source|test, callers, and sel= — paste it into any SYM verb.\n"
        "                               RIPWIRE_DEFS_DECL=typed (off by default) adds, on the first row of a 1-2 definition answer in C, C++ (CUDA,\n"
        "                               Metal), Rust, Go, Java or C#, decl= (its head as written, cut at 120 B) and type=Name@file:L-E (one hop)\n"
        "    --connect=A,B,C            show how 2..16 symbols relate: the smallest subgraph that joins them\n"
        "                               minimal connecting subgraph over 2..16 symbols: terminals + fewest joining intermediaries +\n"
        "                               call edges in TRUE direction (finds the shared-caller join a directed --path can't)   [--connect-radius=N (1..12, default 6)]\n"
        "    --impact=SYM               show everything that reaches SYM — the transitive blast radius before a change\n"
        "                               — the indexed symbols that reach SYM (a floor, see counts_floor). file:name disambiguates like --callers\n"
        "                               rows run nearest first: d= is the hop depth (1 = a direct caller; printed where it changes), non-tests\n"
        "                               first within a depth, then PageRank; by_depth=k:n on the root counts reaches= per depth, so a cut drops the deepest first\n"
        "                               A windowed answer (has_more=\"1\") names in all_next= the ONE call that lists every row of total=, in columnar form;\n"
        "                               --limit sizes the declined call sites too: where that call holds more of them than rows it says shown_dc=\n"
        "                               (of declined_calls=), and its dc_next= lists them all\n"
        "                               page 1 of a cut window (XML, no --limit, no --offset) prints rows 11-40 as one <t p= sym=name:L,...> row per file:\n"
        "                               rows_next= serves them as <s> rows, and shown=/next_offset= stop at row 10, so --offset pages serve them unfolded;\n"
        "                               RIPWIRE_IMPACT_PTR=0 prints every row as <s>\n"
        "                               importers= is a SECOND, weaker reach beside it: the files that directly include/import a file defining SYM,\n"
        "                               emitted as <f p=> rows, lazy=\"1\" on a lazy one (format=columnar carries the count only; --limit sizes it). NEVER added to reaches= —\n"
        "                               files and symbols are different units, and an importer may use a different symbol from that file, or none at all.\n"
        "                               no_file_edges=\"go\" on the root: SYM's file is in a language this build almost never resolves imports for, so importers= is a floor.\n"
        "                               lazy=\"1\": every one of that importer's edges is written inside a closure — a TS/JS require()/import()\n"
        "                               inside a function body, a Ruby constant receiver or argument inside a method/lambda/block, a Ruby\n"
        "                               autoload or rescue class — not at load time: still a real dependency, weaker than a top-level one\n"
        "                               a CUT symbol window opens with <files files= shown_files=>: the WHOLE reach set by file (rf syms= d=,\n"
        "                               20 by default, --limit sizes it); an umbrella header's importers are a count (importers_umbrella=\"1\")\n"
        "                               SYM a class/struct/named type/interface: the walk also starts from every symbol that NAMES it in a type\n"
        "                               position (parser-read; C, C++, ObjC, Go, Rust, Java, TS/JS, Python) at d=1; <files> is emitted on every type impact,\n"
        "                               rf d=\"0\" the defining file, via=\"type\" a file reached only that way, type_users= the count;\n"
        "                               with no --limit the listing holds every file a type mention reaches (up to 200), not the 20\n"
        "    counts_floor=\"1\"           every count on the graph verbs is a FLOOR, never a total; a 0 means none found\n"
        "                               on --callers/--callees/--uses/--impact/--edit-check every count is a FLOOR, never a total: the\n"
        "                               call graph is extracted from source text by name, so dynamic dispatch\n"
        "                               and declarations that parse without a call expression (C++ most-vexing-parse) contribute no edge;\n"
        "                               a call through a function pointer/callback is an edge only when ONE function is bound to that\n"
        "                               variable in scope (reassigned/table-indexed/lambda-bound/escaped — address-taken or\n"
        "                               reference-bound — pointers stay edge-less, C-family);\n"
        "                               a function USED AS A VALUE (stored in a table/field, passed as an argument) is a <vr> row and\n"
        "                               value_refs=N beside the counts, never an edge and never in a count (not a proven call);\n"
        "                               a macro-generated call site contributes a role=\"macro\" edge when its name uniquely names an\n"
        "                               indexed function-like #define (t=\"macro\"); a shared name stays a plain call, an unindexed\n"
        "                               macro's site is no edge. Read a 0 as \"none found\", never as \"none exists\". Those five\n"
        "                               verbs also count DISTINCT (caller,callee) pairs, while --uses counts call SITES — see each verb's own legend\n"
        "    pr_iters=\"N\"               how many PageRank iterations produced this ordering\n"
        "                               on every PageRank-ordered document (the map, and the tree, seams, communities, zoom,\n"
        "                               impact, graph-query and exercises verbs, plus their MCP twins): how many power iterations produced that\n"
        "                               ordering. The iteration stops when the L1 residual between successive rank vectors falls below\n"
        "                               tolerance, or at a fixed iteration ceiling, whichever comes first. pr_converged=\"0\" is emitted\n"
        "                               ONLY on that second exit and means the ranking is a rank vector that stopped SHORT of tolerance,\n"
        "                               not the fixed point it approximates. ABSENCE MEANS IT CONVERGED (there is no pr_converged=\"1\":\n"
        "                               the converged path is the normal one and must cost zero bytes), and absence of pr_iters= itself\n"
        "                               means the document was not ordered by a power iteration at all (a lexical query score, or a hub\n"
        "                               or authority HITS vector), never that the count is unknown\n"
        "    data_sections_cut=\"N\"      how many data Sections the default map swapped out for code rows, with next= to page them\n"
        "                               on the default map (XML and --json, --max-tokens, MCP analyze on a clean tree, MCP\n"
        "                               rank_by=pagerank): the map's top-K is picked CODE-FIRST — while it keeps a data Section\n"
        "                               (a markdown heading, a YAML/JSON key, a schema column) and leaves a code row out, the\n"
        "                               lowest-ranked kept Section is swapped for the highest-ranked excluded code row, so a\n"
        "                               Section is shown only when every code row is. N counts the swaps; next= pages the Sections\n"
        "                               past the M still shown (--graph-query='kind(all,sec)' --offset=M --limit=K), the N swapped\n"
        "                               ones first, K rows a page. The rank (k=) is untouched. Absent when nothing was swapped\n"
        "    --verify=\"CLAIM\"           check a claim about the code in one call: confirmed, refuted, or not-established\n"
        "                               VERIFY A CLAIM about the code in ONE call: a CLOSED claim language in, a three-valued verdict out\n"
        "                               (confirmed / refuted / not-established) with the evidence rows inline — the collapse of the manual\n"
        "                               verification grep-chain. Shapes: calls(A,B) does A transitively call B; uses(SYM) / unused(SYM) is\n"
        "                               SYM referenced anywhere / nowhere; contains(FILE, \"LIT\") do FILE's indexed bytes contain the\n"
        "                               literal; defines(FILE, SYM) does FILE define SYM; reaches(SYM, \"FILE\"|LAYER) does code in that\n"
        "                               file/layer transitively call SYM (LAYER unquoted: game|infra|render|math|audio|ai|test).\n"
        "                               refuted appears ONLY with complete evidence: a clean literal-scan absence carries complete=, and an\n"
        "                               unused claim is refuted by printed witness sites. A graph or reference ZERO can never refute — it\n"
        "                               yields not-established with limit= naming the floor (call-graph-floor, reference-floor,\n"
        "                               collection-ceiling, scan-degraded, extraction-floor); see counts_floor above for why. An unknown\n"
        "                               shape refuses loudly with the whole vocabulary; SYM takes the shared selector grammar (name,\n"
        "                               file:name, Scope::name, canonical id), FILE is a path substring\n"
        "    --mentions=SYM             find the markdown docs that name SYM in backticks — the doc-to-code link\n"
        "                               markdown docs (plans/designs) that name SYM in a `backtick` (doc↔code). An @FILE:LINE\n"
        "                               seed rebinds to the innermost enclosing definition and answers, disclosing sym=\n"
        "                               (its name). unbackticked_docs=N (absent at 0): files naming SYM only outside such a span, a ceiling.\n"
        "    the pre-PR family — plumbing (--affected) to mid-task report (--situ) to gate (--test-gate):\n"
        "    --affected=F1,F2|SYM       name the test files that reach these changed files, or this changed symbol\n"
        "                               test files that transitively reach the changed files -- or the changed SYMBOL. Each item may be\n"
        "                               `path`, `./path`, `path:LINE` / `path:N-M` (paste a --hotspots/--clones/--grep/--lint/\n"
        "                               --quality-delta row's locator verbatim; the trailing line locator is stripped, same for\n"
        "                               --situ/--test-gate), or a symbol: `NAME`, `file:NAME`, `path::scope::name`.\n"
        "                               FILE-FIRST: an item matching any indexed path is a PATH pattern (unchanged semantics --\n"
        "                               `--affected=widget` stays the ./src/widget.cpp pattern); only an item matching NO indexed\n"
        "                               path is offered to the symbol resolver, and `file:NAME` reaches the symbol reading\n"
        "                               explicitly. seeded_by=\"file|symbol|mixed\" + seeds=N report which reading fired and how\n"
        "                               many defs it seeded. An item matching NEITHER (a deleted, non-source or typo'd path in a\n"
        "                               git diff list) is named on the answer -- unused=N, one <unused item= reason=not_indexed|\n"
        "                               not_found near=> row each -- and the other items still answer; only a list with NO usable\n"
        "                               item refuses (exit 1), naming both readings.\n"
        "                               seed_test_files=N of the matched files are TEST files: a test cannot reach a change it is part\n"
        "                               of, so its own symbols are not seeds of the caller walk, and its row carries seed_kind=\"test\"\n"
        "                               -- it is listed because the argument matched it (it changed, run it), not because it reaches.\n"
        "                               seed_test_helpers=N (only when nonzero) of those are HELPERS in a test tree, not tests by their\n"
        "                               language's naming rule (a Go file without _test.go, a Python tests/ file not named test*.py):\n"
        "                               each is listed AND seeds the caller walk, so the tests calling it -- its own _test partner -- are named.\n"
        "                               script_gates_unmodelled= counts the script runners under test/, recursively (a path count; not\n"
        "                               every one invokes the binary) that this call's graph walk cannot see either way (script-to-binary is not\n"
        "                               a call edge) — a corpus-wide fact, not scoped to the changed set given\n"
        "    --exercises=TESTFILE       show what a test file actually covers: the non-test symbols it reaches\n"
        "                               the INVERSE of --affected: the non-test symbols this test file transitively calls into --\n"
        "                               what it actually covers. The first question when a test fails and you have its name and\n"
        "                               nothing else. Ranked by PageRank, capped at 40 rows (raise with --limit; --offset pages).\n"
        "                               A NON-TEST path REFUSES rather than answering generically: this verb IS the test/non-test\n"
        "                               partition (it subtracts test code from the answer), which means nothing for a non-test\n"
        "                               file -- for \"what does this call\", use --callees=SYM or --graph-query callees(...)\n"
        "                               A shell harness carries harness=script: subprocess coverage is unmodelled, so reaches=0\n"
        "                               there is a stated limit, not a measurement (the inverse of script_gates_unmodelled).\n"
        "    --situ[=F1,F2]             situational awareness for a change: blast radius + tests + co-change (default = git diff)\n"
        "                               Its co-change section is the check for Fowler's SHOTGUN SURGERY: the files this change\n"
        "                               usually lands in but did not. Backtested on two histories (EVALS.md): a named partner is\n"
        "                               edited within the next 3 commits in 56% / 32% of alarms, against a 1-2% chance baseline\n"
        "                               A FILES item that resolves to no indexed file is named in an `unused:` block (reason=not_indexed|\n"
        "                               not_found, near=) and the report covers the rest, exit 0; only a list with NO usable item refuses (exit 1)\n"
        "                               --task=GOAL adds [4] likely to change too: the functions --for ranks for GOAL around the edited ones.\n"
        "    --handoff                  brief the next session — verified disk truth first, labelled guesses second\n"
        "                               continuation packet for the NEXT session: <verified> disk truth (branch/sha, changed files+symbols,\n"
        "                               blast radius, tests-to-run) + <heuristic> labeled suggestions (co-change partners, committed notes,\n"
        "                               plan/design doc pointers via a branch+commit-subject query). Empty diff is fine — the packet still\n"
        "                               carries branch/sha + heuristics. Composes with --token-budget=N (drops heuristic rows tail-first,\n"
        "                               disclosed as withheld= in the header; verified rows are never dropped). Single-root only.\n"
        "    --test-gate[=F1,F2]        before a PR: name the tests to run and the untested blast radius; exit 4 if either is non-empty\n"
        "                               agent self-check before a PR (pair with --quality-delta): names the tests to run + the UNTESTED blast radius;\n"
        "                               exit 4 if either obligation is non-empty (run the tests, then rely on green). (default = git diff)\n"
        "                               A FILES item that resolves to no indexed file is named (unused=N, <unused item= reason= near=>) and\n"
        "                               the gate answers for the rest, but NEVER exits 0 for it: 4 when an obligation gates, else 6 (partial,\n"
        "                               as --quality-delta); only a list with NO usable item refuses (exit 1)\n"
        "      run= on a test row        --affected/--situ/--test-gate/--exercises/--pr-context/--pack-task name harness FILES, not commands. A row carries\n"
        "                               run=\"<cmd>\" when a runner is DERIVABLE from real evidence: a test-dir .sh/.py whose basename stem\n"
        "                               matches the harness's, or whose TEXT names the harness file; for TS/JS, the nearest package.json\n"
        "                               above the test file naming vitest, jest, or node's own test runner (scripts.test, or a\n"
        "                               vitest/jest dependency -- never guessed from the .ts/.js extension alone). Spelled RELATIVE to\n"
        "                               the root= the document declares, so it pastes into a shell run from there, and the document\n"
        "                               does not change with where the tree is checked out (a MULTI-ROOT run declares no single root,\n"
        "                               so it stays absolute). A TS/JS package below root= runs as '(cd <pkg> && <runner> <path>)': a subshell, cd first, then the path\n"
        "                               relative to that package. NO run= means NOT DERIVABLE -- never a guessed suite command\n"
        "    --grep=STR | --regex=PAT   search for a literal or a regex; every hit comes back with its enclosing symbol\n"
        "                               literal / regex search + enclosing symbol + the matched line. SPAN-TIERED by default (see\n"
        "                               --grep-in below): the scan itself is exhaustive, the ANSWER serves one tier and discloses\n"
        "                               what it held back. --grep-in=any is the exhaustive VIEW -- every hit, no tiering.\n"
        "                               For task-ranked retrieval use --for=TASK (ranks by PageRank + task relevance).\n"
        "                               --regex is LINE-ORIENTED, like grep/rg: each line is its own search range, so ^ and $\n"
        "                               are LINE anchors and no match may span a newline (a trailing CR sits outside the range).\n"
        "    --grep-context=N | --grep-before=N / --grep-after=N     ripgrep-style N lines of source around each hit\n"
        "    --and=STR (repeatable)     modifies --grep=STR: keep only hits where STR is ALSO present (literal-only, no --regex)\n"
        "    --not=STR (repeatable)     modifies --grep=STR: drop hits where STR IS present (literal-only, no --regex)\n"
        "    --grep-scope=line|file     modifies --and=/--not=: must the other term hit the SAME line (default) or anywhere in the file\n"
        "                               modifies --and=/--not=: line (default) requires the SAME matched line; file requires\n"
        "                               anywhere in the same file. Second occurrence of --grep=/--regex= itself REFUSES\n"
        "                               (naming --and= as the AND spelling) rather than silently overwriting the pattern.\n"
        "    --grep-in=code|any         SPAN TIERS: which tree-sitter span a hit must sit in — code (default) or any (exhaustive)\n"
        "                               SPAN TIERS: which tree-sitter span a hit must sit in to print. code (default) serves the\n"
        "                               CODE tier when any hit is code, and otherwise comment AND string TOGETHER (tier=\n"
        "                               \"comment+string\"), disclosing what it held back (suppressed_comment=/suppressed_string=);\n"
        "                               a pattern living only in prose is still answered, never silently emptied. When every\n"
        "                               code hit is a use of the literal (a test/doc file, or a shell/YAML/TOML/JSON file) and\n"
        "                               source code (not one of those) holds it as a string, the string tier is served WITH\n"
        "                               code (tier=\"code+string\"; comments stay held back) — and so it is, while source and test\n"
        "                               files (not docs or scripts) hold under 8 of its code hits (unclassified ones count),\n"
        "                               for a literal no identifier can spell (- / . or a space), a SCREAMING_CASE one, or one with\n"
        "                               under 8 code hits. Under that same count either lift ranks its rows: files named by it, then\n"
        "                               code, then string-only, 10 by default, string_hits= kept. any turns\n"
        "                               tiering off entirely -- the exhaustive view. Hit files are parsed on\n"
        "                               demand under a fixed budget; tier_budget= says so when it stops, and hits it never\n"
        "                               classified are emitted, never suppressed.\n"
        "    --handles                  (with --grep/--regex) add a stable edit handle h= to each enclosing-symbol row\n"
        "                               (with --grep/--regex) add h= to each unique editable enclosing-symbol row: a stable\n"
        "                               identity plus the file-content hash pinned when grep ran. Ambiguous or document-only\n"
        "                               rows get no handle; a later edit must refuse after any file change rather than\n"
        "                               retarget stale coordinates.\n"
        "    --match=QUERY              tree-sitter structural (shape) query\n"
        "    --pattern=PAT              structural search written in CODE, not in node kinds: --pattern='foo($X, ...)'\n"
        "                               structural search written in CODE, not in node kinds: --pattern='foo($X, ...)'. $NAME binds one\n"
        "                               node (repeat it and both sites must match structurally); $_ binds nothing; ... (or $$$) is an\n"
        "                               ellipsis over siblings, matched by ONE first-match-wins probe under a hard cap -- both facts on\n"
        "                               the element. Comments are transparent, everything else is kind- and text-exact ($A + $B does not\n"
        "                               match a - b). Served: c cpp objc java csharp javascript typescript python go rust swift; ruby,\n"
        "                               bash and the data tiers are named in unsupported= instead of answered. A pattern no served\n"
        "                               grammar resolves, or that collapses to a bare token, is REFUSED -- never reported as hits=0.\n"
        "                               A qualified call (ns::foo) is no hit for a bare foo; unmatched_qualified=N counts them.\n"
        "    --query=TERMS              raw BM25 ranking, for debugging the ranker — reach for --for instead\n"
        "                               raw BM25 ranking (debug); use --for\n"
        "\n"
        "  zoom the detail ladder\n"
        "    --detail=N                 (with --for) full bodies for the top N symbols, signatures for the rest\n"
        "                               (with --for) importance-weighted detail: FULL bodies for the top-N ranked symbols +\n"
        "                               signatures for the rest, in ONE call — spend body tokens only on the head the rank\n"
        "                               identifies. Composes with --max-tokens (bounds the BODIES ONLY, never the bundle —\n"
        "                               see --max-tokens: past its ceiling the root says over_ceiling=\"1\" rather than cut\n"
        "                               the rows that answered) and --adaptive. 0 = off.\n"
        "    --pack-signatures          print declaration skeletons with the bodies elided — far cheaper than full bodies\n"
        "                               body-elided decl skeletons — ~73-91% fewer element bytes than the same symbols'\n"
        "                               full --expand bodies (about 82% at the top-50 sigs payload cap — the sigs\n"
        "                               payload is top-50 whatever --top-k is set to, and --top-k's own default is 200),\n"
        "                               measured at top-10/50/100 on this repo with the corpus-root prefix subtracted\n"
        "                               from both sides: that prefix repeats inside every element, is charged in both\n"
        "                               forms, and is not what this elides — count it and the figure becomes a function\n"
        "                               of how deep your checkout sits. test/showcasecapturecheck.sh (C) re-derives\n"
        "                               this range from the SAME repo every run and fails on drift. The share RISES with the result size.\n"
        "                               Like the --format=columnar sibling, a small result can invert it — a signature\n"
        "                               plus its doc comment can be bigger than a short body.\n"
        "    --outline=A,B,...          control-flow skeletons of A,B,...  (same selector grammar as --expand, minus the range)\n"
        "    --expand=A,B,...           print these symbols' full bodies, plus the signatures of what they call\n"
        "                               full bodies of A,B,...  Selector grammar per item (the tail after the LAST ':' decides;\n"
        "                               a tail STARTING WITH A DIGIT is a range, anything else is a name):\n"
        "                                 NAME                every def of that name  |  FILE:NAME           that file's def\n"
        "                                 NAME:START-END      body slice              |  FILE:NAME:START-END selector + slice\n"
        "                                 FILE:LINE:NAME      paste a row's p=\"path:line\" straight from --callers/--lint/--grep\n"
        "                                                     (NOT --hotspots: its p= is a BARE path — build FILE:LINE:NAME from its\n"
        "                                                      own p=/top_l=/top= instead, since top= is just the worst function's name)\n"
        "                                 path::scope::name   the id composed from a row's p= sc= n= (the map, --for, --pack-task)\n"
        "                                 Scope::name         the sym= spelling edit-check and grep's in= rows print — matches the name\n"
        "                                                     under any scope whose ::-boundary SUFFIX is Scope (Box::lid, deep::Box::lid);\n"
        "                                                     a wrong scope refuses, it never falls back to the bare-name union\n"
        "                                 Scope.name|Scope#name  the same match, dotted (Python/JS/Java) or Ruby-style; tried only\n"
        "                                                     when no other spelling matched\n"
        "                               (START-END is 1-based within the def's OWN body — lines=\"lo-hi/total\" marks the slice\n"
        "                               partial; out-of-range clamps. FILE matches any path substring, like --callers/--lego.)\n"
        "                               EXACT-NAME DEFAULT (one token, one unambiguous match, no explicit --top-k): the ranked map\n"
        "                               defaults to top-k=0 — you already named the exact symbol, so the ~200-row orientation map is\n"
        "                               pure overhead in front of the one body it exists to summarize. Disclosed on the root as\n"
        "                               topk_default=\"0\" (self-describing: the change is visible without reading source). The same\n"
        "                               default applies when --expand names SEVERAL definitions (an ambiguous bare name, or several\n"
        "                               tokens) and EVERY one is served: the bodies carry p= l= t= for each, the root adds map_next=\n"
        "                               (the shell call that prints the map you did not get — orient once per session, then look up\n"
        "                               lean). If a byte budget cut some, the root adds unserved_total=N (the true count) and\n"
        "                               unserved_next=\"--expand=FILE:LINE:NAME,…\" (the call serving them, each selector naming the one\n"
        "                               definition that starts on LINE; past 16 the page serves the request's first K and it is the\n"
        "                               same call with --offset=K, so following it serves every definition once) — never the\n"
        "                               generic map. map_next= and unserved_next= are quoted for the shell; map_next= names every root\n"
        "                               plus the crawl-scope flags (--exclude, --max-file-size, --no-ignore, --ignore-tests). --outline\n"
        "                               follows the same rule for its one token (several --outline tokens keep the ordinary map). An\n"
        "                               EXPLICIT --top-k=N (0 included) always overrides this default.\n"
        "                               Each body also carries sibs=\"a,b,...\" sibs_total=\"N\" [sibs_capped=\"1\"] (the file's OTHER\n"
        "                               symbols, names only, capped at 40) and inc=\"x.h,...\" inc_total=\"N\" [inc_capped=\"1\"] (the\n"
        "                               file's own #include/import targets, capped at 24) — both absent when the count is 0 (a\n"
        "                               documented zero, not a degrade), so a body no longer needs a second --outline call just to\n"
        "                               learn what else lives in its file.\n"
        "                               LONG-BODY WINDOW (one definition, no range slice, no explicit --pack-budget-bytes, no\n"
        "                               --page-bytes=0): a body over 80 lines is served as its WINDOW — lines 1-40 (the signature first),\n"
        "                               then only its structure: its branch, loop, return, throw/raise, yield and #if/#else lines and nested\n"
        "                               definition heads (the index's methods and members included) — at most 80, the shallowest-indented\n"
        "                               first, the last one always kept — plus the last line. Each elided run is ONE line \"... lines A-B\n"
        "                               elided\" (A-B counted within the def, as the NAME:START-END slice takes them). The <b> says so:\n"
        "                               win=\"K/T\" (K of its T lines shown) and next=\"--expand=FILE:LINE:NAME:41-T\" (the rest, as a slice,\n"
        "                               paged like any slice); the root carries full_next=\"--expand=NAME --page-bytes=0\" (every body whole).\n"
        "                               A body of at most 80 lines, an ambiguous name's bodies and a range slice are served exactly as\n"
        "                               before.\n"
        "                               CHEAPEST-COMPLETE-ANSWER SERVING (no explicit --top-k, no range slice): the verb ALSO measures\n"
        "                               the (possibly map-less) bundle against the requested symbols' whole FILE(s) and emits the\n"
        "                               SMALLER, disclosed on the root as mode=\"bundle|whole-file\" reason=\"the two byte counts\" — on a\n"
        "                               small file the old bundle was 5.65x the file itself; on a big file the bundle saves ~26x. The\n"
        "                               whole-file form is <src p= sym=\"name:line,...\"> with the file CDATA-wrapped (redacted as usual)\n"
        "                               and every requested symbol's line anchor kept. An EXPLICIT --top-k=N (including 0) opts out of\n"
        "                               BOTH the exact-name default and mode= auto-selection and keeps the classic undecorated shape; a\n"
        "                               SYM:START-END slice opts out of mode= auto-selection only (serving the whole file would invert\n"
        "                               an explicit narrowing) but still gets the exact-name top-k=0 default when it applies.\n"
        "                               When the bundle wins AND no explicit --top-k was given, the requested bodies are served BEFORE\n"
        "                               the ranked map (not buried after it), and the map's escape hatch also rides the root as\n"
        "                               note=\"...--top-k=0 for the payload alone...\" (not stderr-only): a caller reading only stdout sees\n"
        "                               both the answer and how to drop the map on the next call. Absent whenever the bundle carries\n"
        "                               no map at all (top-k=0, exact-name default) or loses to whole-file, and whenever --top-k was\n"
        "                               explicit — the classic shape above carries no note= either.\n"
        "    --compress                 strip comments and collapse blank runs from every body this run serves\n"
        "                               strip comments + collapse blank runs from SERVED BODIES (~20-35% token cut): --expand/\n"
        "                               --outline, --for's auto/anchor and --detail=N bodies, --pack-task, --from-trace and\n"
        "                               --exemplar. Disclosed per bundle as compress=\"1\" on the <bodies> element; without the\n"
        "                               flag, output is byte-identical. String literals survive; the ranked SET never changes.\n"
        "    --pack-top-n=N             pack the N top symbols' bodies  [--pack-budget-bytes=B]\n"
        "                               A budget cut is stated: truncated=1 lines=1-K/T on the cut file, src_cut shown= total= capped=1.\n"
        "    --no-redact                emit source and doc text verbatim, redacting nothing\n"
        "                               emit source/doc text VERBATIM, redacting nothing. Modifies the BODY-serving verbs\n"
        "                               (--expand, --for, --pack-task, --recall, --slice, --connect, --path, --whereis,\n"
        "                               --plan-lint, --from-trace, --batch, --mcp); the default map carries no bodies\n"
        "                               (identifiers and signatures are never redacted), so bare on the map it is refused,\n"
        "                               naming one of them\n"
        "                               REDACTED by default (high-confidence credential SHAPES only, precision over recall):\n"
        "                               emitted symbol BODIES (the --path hop and route bodies too), doc/markdown bodies and\n"
        "                               doc-comment excerpts, the --outline skeleton, SIGNATURES — a default argument carries\n"
        "                               whatever literal was written — and the source, manifest and plan LINES an answer\n"
        "                               quotes (--for <touch>/<listed>, --whereis t=, --plan-lint <owed>).\n"
        "                               NOT redacted, and a deliberate residual: --grep/--regex/--match/--pattern/--verify hit\n"
        "                               lines and their --grep-context neighbours, and --note-add/--notes text. --grep is the\n"
        "                               exception on purpose — auditing a repo FOR secrets needs the hit you searched for\n"
        "                               shown verbatim.\n\n"
        "  assess quality / structure\n"
        "    --metrics                  annotate every symbol with fan-in, fan-out and complexity\n"
        "                               annotate fan-in/out + complexity (descriptive; coupling is the validated signal, complexity is a size-correlated one).\n"
        "                               also surfaces amp= (--metrics/--for/--exemplar): amp = |direct callers| (symbol-level, the\n"
        "                               in-edge CSR) + |co-change partners of the symbol's FILE| (file-level, mined from git history) —\n"
        "                               a deliberate GRANULARITY MIX, not a graph-only count; degrades to callers-only (still valid) when\n"
        "                               git/history is unavailable. NOT the same quantity as --impact's reaches=: reaches= is the\n"
        "                               TRANSITIVE blast radius over the call graph alone (everything that reaches SYM, any hop count);\n"
        "                               amp= is DIRECT callers plus a historical co-edit signal the call graph cannot see at all — the\n"
        "                               two numbers on the same symbol routinely differ several-fold (one seen case: 4.6x apart) because\n"
        "                               they measure different things, not because one is wrong.\n"
        "                               ppalt=N (C-family/C#): the body contains N alternative preprocessor branches (#else/#elif) —\n"
        "                               code that never coexists at compile time. cx/ccx/nest/loc/locals are summed over ALL branches\n"
        "                               (deterministic, but an over-count vs any single build; ~2x seen on a real SSE/scalar pair), so\n"
        "                               discount them accordingly. ripwire never guesses which branch your build compiles — it discloses\n"
        "                               the count instead. A bare #if with no #else adds no alternative and no ppalt=. Absent when 0.\n"
        "                               ev=N essential complexity (McCabe: 1=fully structured, 2+=jumps block extract-method\n"
        "                               cleanly — the jump makes it a rewrite, not a mechanical lift); ev_why=tag:count names\n"
        "                               which jumps raised it (guard-return, loop-escape, ...). A FLOOR (ev_floor=1): noreturn\n"
        "                               calls/macro-hidden exits go unseen; absent on a cx row means exactly 1, and Rust ?/\n"
        "                               yield/await/defer are not counted, so Bash carries no ev at all.\n"
        "                               humps=/deep=/locals= are the nesting PROFILE nest= alone cannot give: nest= is a max,\n"
        "                               so one deep line and a body that is deep throughout report the same number. humps=\n"
        "                               counts regions reaching the nesting bar, deep= the lines inside them (a floor), and\n"
        "                               locals= the local-variable-declaration count (a floor, C/C++ only). Read the three\n"
        "                               together — a tangle (many humps, few deep lines each) and a long blocked-sequential\n"
        "                               body (one hump, many deep lines) have the same nest= but opposite refactors. Absent\n"
        "                               exactly when nest is below the bar (not-deep), never a hidden 0.\n"
        "    --deps                     build the file-to-file dependency graph — god-files and cycles\n"
        "                               file->file dependency graph (god-files, cycles — validated); its nccd (Lakos) is a\n"
        "                               design heuristic, not independently outcome-validated. instab= (Martin's I=Ce/(Ca+Ce))\n"
        "                               counts project includes ONLY -- system/third-party headers are excluded from Ce,\n"
        "                               matching stabledeps' gap= so gap == consumer's instab - provider's instab always.\n"
        "                               <health>'s ccd/acd/nccd/shape are computed over dep_files= (files whose language\n"
        "                               has #include/import syntax) not files= (the raw corpus, incl. md/json/toml/yaml,\n"
        "                               which can't participate in the graph) -- --arch's propagation_cost uses the same N.\n"
        "                               A file in a language this build draws almost no file edges for carries no_file_edges= and, with\n"
        "                               no edge in or out, no afferent=/instab=/transitive=: unknown, not zero. Every such file is left out of\n"
        "                               dep_files= and of <health>'s numbers (masked_files=N says how many); with no edge among the rest, no ccd/nccd/shape.\n"
        "                               <health dep_langs=> names that language set, which is what makes a dep_files=/ccd/\n"
        "                               acd/nccd number comparable across builds: sh, rb, lua and ex joined it at parser\n"
        "                               version 81 and every one of those numbers moved on a corpus holding them.\n"
        "                               <health shape=> is tangled when 1 in 20 dep_files= sit inside an include cycle (cyclic_files=,\n"
        "                               over every cycle), else nccd below 1 horizontal, from 1 vertical: a deep graph is not a tangle.\n"
        "                               STRUCTURE vs USE (parser version 83): a LAZY edge -- every directive of the pair\n"
        "                               written inside a closure (Ruby method/lambda/block, TS/JS function body), a Ruby\n"
        "                               autoload or rescue class -- is a use, not a load-time dependency: it is in --impact's importer tier\n"
        "                               (lazy=1) and in the row's inc t= list, NOT in afferent/instab/transitive/godfiles/\n"
        "                               stabledeps/cycles/ccd/acd/nccd/shape. <health lazy_edges=> counts the pairs left out,\n"
        "                               a row's lazy_edges= its own; both absent when 0. A TS/JS import through a tsconfig paths\n"
        "                               alias or baseUrl, a workspace package or a package.json imports entry draws its edge by\n"
        "                               tsc's and Node's rules from the configs inside the crawl root, and one that names this tree\n"
        "                               yet draws no edge is counted in the root's imports_unresolved=N graph_partial=1, as is a C/C++\n"
        "                               quote include that two include roots (repo root, an include/ dir, root src/) both hold. Configs that\n"
        "                               were not read (above the crawl root up to the git top-level, unparseable, or an extends or\n"
        "                               references target not in the tree) are counted in tsconfig_unread=N: numbers above are then\n"
        "                               over resolved edges only. The nearest tsconfig's aliases apply to every TS/JS file below it,\n"
        "                               whether or not its include lists the file (a references project owns its own)\n"
        "    --dump-graph --role=import dump the whole file/import graph as one uncapped, versioned JSON document\n"
        "                               the resolved file->file import graph for TOOL consumers (#477): JSON always, with or\n"
        "                               without --json. schema=ripwire.graph/v1, schemaVersion= bumps with the key set.\n"
        "                               nodes are files in crawl order (id, root-relative path, lang); edges are distinct\n"
        "                               directed includer->included pairs (from, to, role=import), the graph --deps and --arch\n"
        "                               count, one edge per file pair, and import edges never carry prov. totals= are TOTALS,\n"
        "                               never floors: no cap, no paging, and a run that cannot emit the whole document exits\n"
        "                               non-zero with nothing on stdout (so does a path that is not UTF-8); a stdout that\n"
        "                               refuses the write exits non-zero, and its output may be incomplete or absent.\n"
        "                               omitted= counts what the graph leaves out (lazyEdges; unresolvedImports: in-repo imports\n"
        "                               no edge resolved; tsconfigUnread: configs whose extends base is not in the tree).\n"
        "                               languages= says per language whether file edges were resolved, unmeasured (Go, Java,\n"
        "                               Swift: not a total, not zero) or not_applicable. at= is the house stamp, null off git.\n"
        "                               One root per dump.\n"
        "                               --role=call and --role=all parse and refuse until the call-edge slice lands.\n"
        "    --hotspots                 rank files by complexity times recent git churn — where maintenance hurts\n"
        "                               complexity x recent git churn (maintenance pain); each row's top= is the worst function's\n"
        "                               BARE name, top_ccx= its cognitive complexity, top_l= its source line (build an --expand\n"
        "                               selector from p=/top_l=/top=, not from top= alone — it no longer carries a :line suffix)\n"
        "                               A function whose extent failed a containment check is LEFT OUT of ccx=/score=/top= and\n"
        "                               counted: extent_suspect_syms= on its row, unranked_extent_suspect= for a file with none left\n"
        "                               SIBLINGS: the same ranked files ordered by churn alone and by size alone (fn_loc=, the lines\n"
        "                               of the functions ccx= sums): churn_rk=/loc_rk= per row, <s> rows for a sibling's top 10 off the\n"
        "                               page, and churn_rho=/loc_rho= = Spearman's rho of score= with each (near 1: score= mostly\n"
        "                               restates it). over_bar= counts functions at the fixed ccx_bar= (the quality-delta bar). Read\n"
        "                               complexity as change risk. bench/hotspots/selfval.py scores all of them against later history\n"
        "    --clones                   token-normalized duplicate bodies\n"
        "                               which CAN span LANGUAGES: normalization keeps keywords and punctuation verbatim\n"
        "                               while erasing identifiers, numbers and strings, and the candidate pass filters on\n"
        "                               symbol kind alone with no language term. 3 of 262,737 groups over five polyglot\n"
        "                               corpora (a floor). The row prints no language -- read it from p=. A crossing only\n"
        "                               means something where a link unit, a classpath or a declared FFI/ABI surface\n"
        "                               already BINDS the two sides; otherwise two bodies that rhyme.\n"
        "    --biggest-first            order functions by Halstead volume, token entropy and length, largest first\n"
        "                               per-function lens, LARGEST Halstead volume/token-count/length first (a size proxy, not a\n"
        "                               readability order — see WITHDRAWN below): vol= Halstead volume V (N*log2(eta)),\n"
        "                               ent= Shannon token entropy E, lines= L, posnett= sigmoid(8.87 - 0.033V + 0.40L - 1.5E)\n"
        "                               (Posnett/Hindle/Devanbu, MSR 2011). APPROXIMATION, disclosed: ONE token-class table serves\n"
        "                               every language (keywords + punctuation = operators, identifiers + literals = operands),\n"
        "                               with no per-grammar refinement, so V is cross-language and not a per-grammar Halstead count.\n"
        "                               The formula was fitted on snippets of 20 lines or fewer, so it is a RANKING lens, not a\n"
        "                               grade: read the ORDER of the rows, not the number on any one of them. Pages with limit=N\n"
        "                               (offset=M); default 40 rows. Declarations with no body are not measured.\n"
        "                               MEASURED: on ripwire's own history at the pinned v0.6.2 tag (412 function pairs mined\n"
        "                               from 80 refactor/simplify/cleanup commits), the order between two versions of a\n"
        "                               function tracked the sign of its token-count change in 96.0% of pairs (388/404 whose\n"
        "                               count changed). Read a move as more or fewer tokens, not as more or less readable;\n"
        "                               full derivation and history in docs/EVALS.md §8. Do not read a low posnett= as proof\n"
        "                               a function needs work. WITHDRAWN: the ordering claim (that a lower posnett= predicts a\n"
        "                               later fix) is withdrawn -- stratified into narrow token-count bands, the later-fix\n"
        "                               association disappears in 8 of 10 deciles (CIs include 1), so the order is a size proxy,\n"
        "                               not an independent readability signal; derivation in docs/EVALS.md §8.\n"
        "    --nonlocal-state           per function, the non-local mutable state it can reach, most writes first\n"
        "                               per function, the NON-LOCAL MUTABLE STATE it can reach, MOST WRITES FIRST: writes= reads= are the\n"
        "                               distinct cells this function OR its transitive callees write / read; direct_writes= direct_reads=\n"
        "                               are the subsets in its own body. A cell is a file/namespace-scope variable, a function-local static,\n"
        "                               or a Python module global; a const/constexpr/consteval declaration is not a cell. Each cell child\n"
        "                               names its declaration, its direction (dir=r|w|rw) and either the use site in this body (at=) or the\n"
        "                               callee it came through (via=).\n"
        "                               Lineage: Fowler's Global Data / Mutable Data smells (2018) name the hazard and ship no metric;\n"
        "                               Marinescu's ATFD (ICSM 2004) is the closest number but is one-hop, per-class, Java, and direction-blind;\n"
        "                               QMOOD DAM and MOOD AHF/MHF count DECLARED VISIBILITY and so score a class with private fields and\n"
        "                               leaked mutable internals as perfectly encapsulated; the only published measurement of externally\n"
        "                               reachable state (Potanin/Noble/Biddle 2004) is DYNAMIC, Java-only, and its tool is unmaintained.\n"
        "                               UNSOUND BY CONSTRUCTION -- it cannot see indirect calls, pointer aliasing, macro-named cells or\n"
        "                               reflection-like dispatch, and a local SHADOWING a cell name can be charged to the cell -- so every\n"
        "                               count is a FLOOR (counts_floor=\"1\") and the blind spots are listed in the report's own legend.\n"
        "                               COVERS C++, ObjC and Python -- the languages whose read/write USE SITES the index carries. Every\n"
        "                               other indexed language is named on the root as unanalyzed_langs= and contributes no cells and no\n"
        "                               rows: that absence is NOT a measured zero. Pages with limit=N (offset=M); default 40 rows.\n"
        "    --ensemble                 join four independent evidence families per function, ranked by how many agree\n"
        "                               the FAMILY JOIN: per function, which of FOUR orthogonal evidence families fire, ranked by the COUNT of distinct families\n"
        "    --quality-panel[=PRESET]   the whole quality panel in ONE ranked report: which of six evidence families fire\n"
        "                               THE SINGLE COMMAND: the whole quality panel in ONE ranked report. Per function, which of SIX evidence\n"
        "                               families fire -- structural (shape), lexical (identifier text), confusion (syntactic construct),\n"
        "                               historical (git churn), colocation (what you must read from outside this file), state (this function's\n"
        "                               OWN BODY touching non-local mutable state) -- ranked by the COUNT of distinct families, NEVER by a\n"
        "                               weighted composite, each row carrying its own evidence. PRESET selects and cuts, never weights:\n"
        "                               strict (the four families measured steady enough to gate on, 2 must agree) | default (all six, 2; the\n"
        "                               bare form) | lenient (all six, 1 -- a reading order, not a verdict). historical and colocation are out\n"
        "                               of strict: each is a fixed-size worst-40 cut over a ranking whose population moves, so both re-shuffle\n"
        "                               on code that did not change (docs/EVALS.md section 9.9). A family that could not be measured here is\n"
        "                               UNAVAILABLE, never 'did not fire', and of= drops with it. A lens: exit 0. Pages limit=N (offset=M).\n"
        "                               WHY NO COMPOSITE, in full (the emitted legend is deliberately terse and points here): averaging\n"
        "                               correlated metrics re-weights one signal and calls it six, and a single quotable number is wrong the\n"
        "                               moment it is quoted -- fam= is ORDINAL, and every row carries its own evidence so a reader can see WHY\n"
        "                               without a second command. The families are partitioned by KIND of evidence so that corroboration means\n"
        "                               the lenses failed DIFFERENTLY, not that one weakness echoed six times: the first four are the ensemble\n"
        "                               join, called through its own entry point and unchanged; colocation and state passed the same\n"
        "                               orthogonality test on the same corpora before being enabled. Every threshold is REUSED from the lens it\n"
        "                               came from, none is new: four absolute structural bars (cognitive complexity, lines, nesting, params),\n"
        "                               and three rankings with no defensible absolute cut, each firing for the worst decile of its OWN\n"
        "                               ranking (at least one row, at most that lens's default window of 40) -- an ordinal cut is RELATIVE,\n"
        "                               'worst in THIS corpus', never 'bad in absolute terms'. The state family fires on the presence of a\n"
        "                               direct access site and deliberately uses the OWN-BODY half of the lens, not the callee closure: the\n"
        "                               panel's unit is one function's own comprehensibility, and the closure is a fact about its callees.\n"
        "                               UNAVAILABLE is never silent: an empty unavailable= means every family was measured, an empty ranking\n"
        "                               or empty language coverage counts as NOT measured, and the coverage denominators behind each verdict\n"
        "                               are published so it can be checked instead of trusted. The join=deep+untested annotation puts two\n"
        "                               facts already in the report side by side (sustained depth, no reaching test) because that pair is\n"
        "                               where a refactor is most wanted and least safe; counting it would be one family wearing a second hat.\n"
        "    --context-ratio            per symbol, how much you must know that is NOT in front of you\n"
        "                               the LOCAL-REASONING lens: to understand this symbol, how much must you know that is NOT in front\n"
        "                               of you? Per symbol (and rolled up per file) the distinct in-corpus definitions and files its\n"
        "                               reference sites resolve to, and the share of them defined OUTSIDE its own file — as an edge\n"
        "                               count (ent_ratio=) and, weighted by the tokens a reader must actually read, as read_ratio=.\n"
        "                               ATTRIBUTION: the fraction itself is published — it is Beck and Diehl's per-class congruence\n"
        "                               (FSE 2011) flipped, with Martin's instability Ce/(Ca+Ce) as its crude ancestor. What is\n"
        "                               refined here is the READER WEIGHTING and the use of EVERY reference role (call, read, write,\n"
        "                               import, base class, member type), not calls alone. Resolution is NAME-BASED and language-gated,\n"
        "                               the same heuristic level the uses verb works at; a name with several definitions contributes\n"
        "                               each of them up to defs_per_name_cap= and amb= counts it. Names with no in-corpus definition\n"
        "                               land in ext=, which locals and parameters DOMINATE, so ext= is not a dependency count and is\n"
        "                               excluded from both ratios. ents=/files= are FLOORS. Pages with limit=N (offset=M); default 40\n"
        "                               symbol rows and 40 file rows. An ORDERING, never a grade and never a threshold.\n"
        "    --naming-calibration       score the naming-* lint rules against this repo's OWN rename history\n"
        "                               score the naming-* lint rules against this repo's OWN rename history: one git log pass mines\n"
        "                               old->new identifier substitutions, joins each to the symbol it became at HEAD, and scores\n"
        "                               BOTH spellings with the same predicates --lint runs. old=fires on the abandoned spelling,\n"
        "                               new=fires on the chosen one, proxy=old/(old+new), where 0.50 is exactly chance. A NOISY\n"
        "                               PROXY, stated as one -- rebrands, moves and API changes all look like renames -- so read\n"
        "                               pairs= (the sample size) first; the group rules report scope=group-rule, not a fake 0/0.\n"
        "                               Exit 0 always: the per-rule floor lives in test/namingcalibrationcheck.sh\n"
        "    --naming-consistency       normalize to the corpus's own case convention, voted per language and kind\n"
        "                               TIER A convention normalization (section 9.2): the corpus's OWN case-convention vote per\n"
        "                               (language, kind) group among multi-token eligible names -- a single-token name, or one split\n"
        "                               only on digit boundaries, carries no case signal and is silently excluded. A group DECIDES\n"
        "                               only when its leading style (camel/pascal/snake/screaming) clears a 20-name sample floor AND\n"
        "                               a 90% agreement floor; short of either it reports style=UNAVAILABLE with why= naming which\n"
        "                               bar it missed, never a guessed winner. Every off-convention name in a DECIDED group\n"
        "                               (including mixed -- naming-case's own finding, a separator AND a transition in one name,\n"
        "                               which never wins a vote) gets propose=: its OWN subtokens mechanically recombined into the\n"
        "                               dominant style -- no dictionary, no synonym judgment, which is what keeps this derivable\n"
        "                               from the corpus rather than invented. propose= is a SUGGESTION, never a safe-to-blind-apply\n"
        "                               rename -- an actual rename needs --uses to prove the complete reference set first. Exit 0\n"
        "                               always: a lens, not a gate. Pages limit=N (offset=M); default 40 rows\n"
        "    --naming-locals            (with --lint) run the naming rules over C/C++ local variables too; off by default\n"
        "                               OPT-IN --lint MODIFIER (requires --lint; refused alone), OFF by default:\n"
        "                               local-variable-indexing plan Phase 2 (docs/LOCALS_INDEXING.md). Runs the\n"
        "                               naming-short/naming-wordy/naming-underscore/naming-case predicates (same tags, same rule\n"
        "                               bodies as the existing Symbol-scoped checks) against LOCAL variable names too, C/C++ only,\n"
        "                               but ONLY inside a function that already clears an EXISTING\n"
        "                               size/complexity gate (loc>80 OR nest>4 OR ccx>=15 -- the shipped large-function/deep-nesting\n"
        "                               thresholds) AND has locals>=8 (measured floor: median locals=9 among this repo's own 377\n"
        "                               gated functions) -- never a whole-corpus local-name sweep. naming-short additionally requires\n"
        "                               the local's own declDepth>=2 (nested, not the function's own outermost block). Deliberately\n"
        "                               breaks the lens's stated invariant that an un-indexed local can never be flagged -- read the\n"
        "                               WITHDRAWN note atop src/naminglens.h before relying on this. NOT default-enabled inside a\n"
        "                               plain --lint run and not a candidate for it yet: the plan's own hard blocker (a hand-curated\n"
        "                               fixture corpus AND a manual real-corpus audit for idiomatic-short-name skew -- i/j/k/buf/tmp/\n"
        "                               err) has not run. Exit 0 always; findings ride the same naming-* tallies/floors as --lint\n"
        "    --comment-coherence        rank doc comments most-name-restating first, by two published content measures\n"
        "                               per function/method WITH A DOC COMMENT, two published content measures, MOST NAME-RESTATING\n"
        "                               FIRST: c_coeff (Steidl/Hummel/Juergens, ICPC 2013) is the fraction of the comment's words within\n"
        "                               Levenshtein distance <2 of a word in the symbol's own (split) name — HIGH c_coeff IS BAD, it\n"
        "                               means the comment mostly repeats the name and adds no information (the opposite of the naive\n"
        "                               'high coherence sounds good' reading). cic (Scalabrino, ICPC 2016 / JSEP 2018) is the Jaccard\n"
        "                               overlap of two preprocessed term sets: the comment's vocabulary vs every identifier the\n"
        "                               definition's own span uses (operators/keywords stripped, camelCase/snake_case split, English\n"
        "                               stopwords dropped, deduplicated). The two measure different things and are expected to\n"
        "                               disagree — both are reported, never collapsed to one number. UNAVAILABLE (not scored, never a\n"
        "                               zero) where no doc comment exists, counted in no_comment= on the root. Complements --doc-drift\n"
        "                               (which checks whether a markdown CLAIM is stale) with comment CONTENT, over a disjoint input —\n"
        "                               neither verb duplicates the other. Pages with limit=N (offset=M); default 40 rows.\n"
        "    --cochange[=FILE]          files that change together in git (hidden coupling; the rows' own legend defines surprising=)\n"
        "                               = Fowler's SHOTGUN SURGERY in its measurable, historical form: change coupling (Gall 1998,\n"
        "                               Zimmermann 2005). The static form — callers spread over many files (Lanza & Marinescu\n"
        "                               2006) — was measured on two corpora and does NOT predict it, so it is not a flag (EVALS.md)\n"
        "    --cochange-recur=K         (with --cochange) keep only pairs whose co-change recurs in K or more sub-windows\n"
        "                               (with --cochange) report only pairs whose co-change RECURS in K or more of the mined\n"
        "                               window's sub-windows, so a one-off refactor sprint stops reading like an eighteen-month\n"
        "                               structural defect (Clio, ICSE 2011). Every row carries recur= with or without this flag;\n"
        "                               the header publishes sub_windows= (the denominator) and min_recur= when the filter is on\n"
        "    --cochange-groups          (with --cochange) report co-change GROUPS instead of pairs, naming the file to fix\n"
        "                               (with --cochange, repo-wide only) emit Modularity Violation GROUPS instead of pairs:\n"
        "                               \"X co-changes with {A,B,C}, none of which it depends on\" is ONE row that names the file\n"
        "                               to fix (Mo/Cai/Kazman, IEEE TSE 2019). A greedy cover, disclosed as greedy — set cover is\n"
        "                               NP-hard, so the group count is an upper bound on the minimum, not the minimum\n"
        "    --since=REV|DATE           limit the churn-based verbs to commits after this revision or date\n"
        "                               scope --hotspots/--cochange/--rank-by=churn|churn-decay to commits after this point:\n"
        "                               a revision (HEAD~20, a tag/sha — deterministic) or a git approxidate\n"
        "                               (\"2 weeks ago\" — wall-clock-relative). e.g. --hotspots --since=\"1 week ago\"\n"
        "                               ranks by RECENT churn (the regression lens). Absent ⇒ each verb's OWN\n"
        // §B11.5 (CA4): this clause said "all-history default", which is false on all three verbs — every one
        // of them mines a BOUNDED default window, and two of them stamp it in their own output. Stating a
        // default the tool does not have is worse than stating none: a reader concludes an unstamped run
        // covered the whole history. The 12-vs-18 split itself is a RECORDED residual and is not re-litigated
        // here; what is fixed is that --help now names the real numbers and says which verbs publish them.
        "                               bounded default window, NOT all history: --hotspots 12 months,\n"
        "                               --rank-by=churn 18 months, --cochange 18 months (--rank-by=churn-decay is\n"
        "                               the ONE exception: its default IS all history, because the 90-day half-life\n"
        "                               makes a cut-off unnecessary — it stamps that too). All of them STAMP the\n"
        "                               window they used AND the anchor that produced it: a DEFAULT window is\n"
        "                               measured back from HEAD's OWN committer date, never the wall clock, and says so\n"
        "                               (window=\"12mo@HEAD\"/\"18mo@HEAD\"), so a pinned corpus, an archived release or\n"
        "                               a bisect checkout has its history INSIDE its own window — unanchored, a 2024\n"
        "                               checkout read in 2026 reported no repository at all. A value you pass HERE is\n"
        "                               never re-anchored: it is stamped verbatim, so --since=\"18 months ago\" is the\n"
        "                               wall-clock window on request. An UNRESOLVABLE value is\n"
        "                               refused by --hotspots (exit 1 — its window is part of the measurement)\n"
        "                               and degrades to the verb's own default window elsewhere\n"
        "                               BESIDE --slice=SYM:VAR it is not a window at all: it names the revision whose\n"
        "                               def-use slice of that variable this run is diffed against — see --slice\n"
        "    --include-bots             keep bot-authored commits in churn and co-change (left out by default)\n"
        "                               a commit whose author name or email ends in [bot], or a listed automation account\n"
        "                               (Dependabot, Renovate, GitHub Actions), is left out of --hotspots, --rank-by=churn|\n"
        "                               churn-decay, --cochange, --situ and --quality-delta's short-horizon churn, and the\n"
        "                               answer says bots_skipped=N; this flag keeps them (bots_included=N). Commits with an\n"
        "                               agent Co-Authored-By trailer are always kept and counted (agent_commits=N), and an\n"
        "                               exact file move adds no churn: the file's older history follows it (renames=N)\n"
        "    --arch=FILE                enforce layering rules from a rules file; exit 2 on a violation\n"
        "                               enforce layering rules (exit 2 on violation); the Martin Ca/Ce/I/A/D block it emits is a\n"
        "                               design heuristic, not independently outcome-validated (never gates).\n"
        "                               propagation_cost's N is dependency-capable files only, same denominator as --deps <health>.\n"
        "                               A module holding a file in a language this build draws almost no file edges for (Go, Java, Kotlin,\n"
        "                               C#, PHP, Swift, Dart, GDScript, Clojure) reads zone=\"unknown\" no_file_edges=LANGS, with ca/ce as\n"
        "                               floors (absent when no edge was observed) and no I/D/leaf/reachable, so violations= is a floor too.\n"
        "                               propagation_cost leaves out every such file (masked_files=N says how many) and is absent when no edge is left among the rest.\n"
        "                               Layer substrings and regex path-rules match the ROOT-RELATIVE path (src/core/x.cpp), not the\n"
        "                               spelling you passed, so a rules file means the same thing in every checkout\n"
        "    --arch=FILE --baseline     write .ripwire_arch_baseline (accept current debt as baseline), exit 0\n"
        "    --arch=FILE --baseline-update  merge current violations into baseline (accept new debt), exit 0\n"
        "    --lint                     run the built-in AST checks: c-style-cast, goto, unsafe-c-fn, naming-*, cache-* data-layout\n"
        "                               built-in AST checks (c-style-cast, goto, unsafe-c-fn, naming-*, cache-* data-layout, ...). naming-uninformative\n"
        "                               is ONE-SIDED by design: it fires only when a name's subtokens are ALL corpus-common\n"
        "                               (BM25 idf over the identifier-name corpus) AND its body clears a size floor — a\n"
        "                               high-idf (distinctive) name is never penalised, unlike the withdrawn name<->body rule.\n"
        "                               Each <rule> row's applicability is per-LANGUAGE, not per-file-content: a rule whose\n"
        "                               registered languages (see --lint-catalog) intersect NONE of the corpus' languages carries\n"
        "                               applicable=\"0\" (its count=\"0\" is then structural inertness, not a measurement), and the\n"
        "                               root tallies inert_rules=\"N\"; see --lint-catalog for the full registry\n"
        "    --lint-catalog             list the built-in rule registry, one row per rule — no corpus needed\n"
        "                               the built-in rule registry: one row per rule with sev=/category=/rationale/lang=/since= — no\n"
        "                               corpus needed. Every built-in rule from every pack (base checks, atoms-*, cache-*, naming-*, the\n"
        "                               symbol-level checks) has exactly one row; lang= is the SAME token spelling --lint-rules'\n"
        "                               language: field accepts, so it round-trips into a user rule\n"
        "    --lint-rules=DIR           load user lint rules (YAML, ast-grep style) from DIR — runs with, or instead of, --lint\n"
        "    --lint-select=PREFIX[,...]   (with --lint) run only the rules whose name starts with one of these prefixes\n"
        "                               (with --lint / --lint-rules) run ONLY rules whose name starts with one of these PREFIXes (or\n"
        "                               '*' for all) — comma-separated, e.g. cache- selects the whole cache-* family. The root then\n"
        "                               carries selected=\"K of N\" plus the raw select=/ignore= you passed, so a filtered zero is never\n"
        "                               confusable with an unfiltered one. An unresolvable PREFIX (matches no rule) refuses (exit 1),\n"
        "                               naming the nearest rule/family by edit distance\n"
        "    --lint-ignore=PREFIX[,...]   (with --lint) drop the rules whose name starts with one of these prefixes\n"
        "                               (with --lint / --lint-rules) DROP rules whose name starts with one of these PREFIXes (or '*' to\n"
        "                               drop everything, e.g. paired with --lint-select elsewhere to isolate one family) — applied AFTER\n"
        "                               --lint-select narrows the set; same unresolvable-PREFIX refusal and root disclosure as --lint-select\n"
        "    --lint-max-per-rule=N      (with --lint / --lint-rules) set each rule's match budget, below or above the default 5000.\n"
        "                               The default is a runaway guard, not a target. A rule that spends its budget carries\n"
        "                               count_capped=\"1\" (its count= is a FLOOR) and the root names the call that counts the rest:\n"
        "                               findings_next= (SARIF: run properties findingsNext, --sarif kept) re-runs only the floored\n"
        "                               rules under a 10x budget; a re-run still floored names its own. Raising it costs time and\n"
        "                               memory in proportion to the matches kept\n"
        "    --sarif                    (with --lint / --lint-rules) the SAME findings as SARIF 2.1.0 instead of the native XML\n"
        "                               <lint> block — the shape github/codeql-action/upload-sarif consumes for code scanning.\n"
        "                               Pure re-serialization (zero new analysis); results count == the native run's findings\n"
        "                               count. Levels: user severity error/warn/info -> SARIF error/warning/note; a built-in\n"
        "                               finding (a fact, never a gate) has no severity of its own and also maps to note. Fields\n"
        "                               with no SARIF home (per-rule capped= floor, enclosing symbol, raw sev=) ride in\n"
        "                               properties rather than being dropped; URIs are relative to the scanned root. Always the\n"
        "                               FULL result set — refuses loudly alongside limit=/offset= paging, --match and --with-profile\n"
        "    --with-profile=FILE        (with --lint) join measured runtime heat from a profile report onto the findings\n"
        "                               (with --lint) join MEASURED heat onto findings: FILE is a RIPWIRE_PROFILE build's report\n"
        "                               (its #PROF_TSV block); a finding whose enclosing symbol contains a PROFILE_SCOPE site\n"
        "                               gains heat_* attributes (scope, calls, total_ms, and whichever counter columns the\n"
        "                               profiled run armed — l1d_mpki etc.). Static shape x measured weight; joins nothing\n"
        "                               silently — a missing file or a FILE with no #PROF_TSV block refuses loudly\n"
        "    --communities              cluster the call graph into cohesive modules; each row's id= drills down\n"
        "                               cluster the call graph into cohesive modules (each row's id= drills down below; drill= names the verb)\n"
        "    --community=ID             open one module from the partition: its members, and its bridges to other modules\n"
        "                               ONE module from that partition: its FULL ranked member list (40 rows by default, raise with\n"
        "                               --limit, page with --offset) plus its bridge edges to every other module it touches. ID is an\n"
        "                               id= from --communities/--zoom; ids live in 0..partition-1 (the child's partition= — the full\n"
        "                               label space, isolated singletons included), so a single-member module is a legal drill-down\n"
        "                               and reports size=\"1\". modules= counts the non-isolated communities (same number as the\n"
        "                               parent's modules=). An id outside 0..partition-1 REFUSES, naming the valid range and the\n"
        "                               nearest legal id -- a bad id is a typo, not an empty module\n"
        "    --zoom[=depth]             show the nested module hierarchy plus the bridges between modules\n"
        "                               NESTED module hierarchy (multi-level Louvain) + cross-module bridges; --zoom --mermaid = nested diagram.\n"
        "                               Default window: the top 2 levels (shown_levels=; a module at the cut carries children= for its\n"
        "                               unprinted child modules; --zoom-levels=N prints N, 0 = all) over the 40 largest top modules\n"
        "                               (shown=/capped=/next_offset=, next= pastes the next page; --limit=N/--offset=M window them)\n"
        "    --report                   architecture summary (modules, god-files, cycles) as markdown\n"
        "    --seams                    cross-module call seams no test reaches (untested integration seams)\n"
        "    --mermaid                  module (directory) dependency graph as a Mermaid diagram (paste/render)\n"
        "    --owners[=SYM]             bus factor: recency-weighted author ownership per file\n"
        "                               bus-factor: recency-weighted author ownership per file; bf=1 = one person holds >80%\n"
        "                               of weighted commits. Files with authors=1 (deterministically bf=1 share=1.00) fold into ONE\n"
        "                               <uniform files=\"N\"/> summary row instead of N identical rows; --detail=N restores the full listing.\n"
        "                               An @FILE:LINE seed rebinds to the innermost enclosing definition (sym= names it) and\n"
        "                               analyses exactly that definition's file\n"
        "    --dead-code[=DIR]          list internal functions with no caller anywhere in the indexed tree\n"
        "                               internal source functions with no caller found in the indexed tree — a name-based graph reading, not a confidence score (dynamic dispatch, reflection and macro-generated callers are invisible to it); =DIR scopes to whole path components (dir or filename) and REFUSES a filter that names nothing indexed.\n"
        "                               A symbol whose definition is produced by a SELF-REGISTERING test/benchmark macro is never reported: doctest TEST_CASE/\n"
        "                               TEST_CASE_FIXTURE/SCENARIO, gtest TEST/TEST_F/TEST_P, Catch2, Google Benchmark — a static initializer registers them, so a\n"
        "                               name-based call graph cannot see the caller and every one of them would be a false positive. Extend the list for your own\n"
        "                               framework with `.ripwire_config`'s one key, `register_macros = NAME[, NAME...]` (one directive per line, # comments). The exemption\n"
        "                               is DISCLOSED, never silent: register-macro-excluded=\"N\" rides the report and prints even at 0. Exempt from dead-code only —\n"
        "                               such a symbol still participates in clone detection.\n"
        "                               A function a table, field or argument holds as a VALUE (--callers' <vr> rows) is not reported\n"
        "                               either: value-ref-excluded=\"N\" counts them, absent at 0 (matched by name, not a proven call);\n"
        "                               a function that only stores ITSELF still is. A value walk cut by deep nesting is disclosed on\n"
        "                               the root, with value_refs_depth_at= naming the first cut (the list may over-report there).\n"
        "                               A LEADING ./ anchors DIR at the repo ROOT (=./src matches only the top-level src/ subtree); a bare name (=src) matches that\n"
        "                               component ANYWHERE in the tree, including nested (test/fixture/src/…).\n"
        "                               With =DIR, the PUBLIC free functions of the filtered files that no non-test caller reaches follow\n"
        "                               the internal rows as <exported linkage=\"exported\"><e n= t= p= l= v= why=/></exported>: not dead and\n"
        "                               not in count= (code outside the tree may call them; zero means none found here), each with the\n"
        "                               unused-in-file verdict (v=unused|test-only|file-only|unknown, why= names a string, registry,\n"
        "                               decorator or re-export that may reach it); files= of files_total= and shown= of total= disclose caps\n"
        "    --quality-baseline         snapshot every kind's findings today as the floor to measure against, except coupling\n"
        "                               snapshot every kind but coupling to .ripwire_quality_baseline (run BEFORE a change, on a CLEAN tree): a pinned run says coupling_base=\"unread\" and judges no coupling row. On a tree that\n"
        "                               DIFFERS from HEAD it computes the HEAD delta FIRST and REFUSES (exit 1) rather than pin the debt already in the\n"
        "                               tree as the floor — it names how many gating findings it would absorb and the first of them. Commit, or pass\n"
        "                               --allow-dirty. The pin is stamped with HEAD and with THIS build's identity, and only this build honors it.\n"
        "    --allow-dirty              (with --quality-baseline) pin the baseline even though the tree differs from HEAD\n"
        "                               (with --quality-baseline) pin anyway: the sidecar is stamped with the dirty pin and the absorbed count, and every\n"
        "                               later --quality-delta against it carries baseline_absorbed=\"N\" — so a green exit beside that attribute reads as\n"
        "                               \"clean SINCE THE PIN\", never \"clean\". Refused alone.\n"
        "    --show-stale               (with --quality-delta) print the stale-ack rows and the full header the default answer collapses\n"
        "                               — the default keeps stale= and stale_by_kind= (its <sa> rows always collapsed, every <r> row kept), and on\n"
        "                               a tree that IS its HEAD only the verdict when that saves a quarter of the bytes. Refused alone.\n"
        "    --quality-delta            before a PR: report ONLY what your change made worse, across 16 kinds\n"
        "                               — pair with --test-gate. Each kind is measured against the baseline (complexity/verbosity/nesting/params/dup/dead/api-surface + error-masking/short-horizon-churn/new-clone-of-reused-helper + placeholder + defect-shape + tangle + coupling at class/file/dir + super-linear, report-only + perf-shape, hints);\n"
        "                               every finding is classified by ORIGIN: a symbol that EXISTED at the baseline and got worse (preexisting-worse=\"N\", no attribute on the row) vs one that exists only\n"
        "                               because the code is NEW (new-symbol=\"N\", origin=\"new-symbol\" on the row). A small numeric delta is additionally sev=\"minor\". EXIT 2 ONLY on a major AND unacked row that is\n"
        "                               preexisting-worse, defect-shape format-arity (any origin) or npos-wrap/unsigned-wrap (in a changed function), a new function at the ceiling or a tangled new one — the gating=\"N\" header count. New-symbol rows are still PRINTED (they are the debt you are adding — read them);\n"
        "                               new-symbol rows never gate, except defect-shape format-arity/npos-wrap/unsigned-wrap, a new function at the ceiling (4x the bar: ccx 60 or 240 lines,\n"
        "                               not a moved body, not test code, ceiling= on the row) and a new one at tangle 6 or more (not moved, not test code); exit 0 means\n"
        "                               no unacked, in-scope row gated over the kinds the answer ran, not \"clean\": minor rows and the other new-symbol rows still print. Clone kinds classify by member set (new-symbol only if EVERY member is new); short-horizon-churn is preexisting\n"
        "                               by construction. LIMIT: origin is canonId (path::scope::name) identity; a function RENAMED or MOVED with its body unchanged (whitespace and its own name aside: one body that left its key, matched to one new key) keeps its identity and the move reports nothing (and a file rename git recorded keeps each symbol in it under its own name, twins and changed bodies included), while one whose body also changed reads as new and gates only as a new function does (a defect-shape format-arity, npos-wrap or unsigned-wrap row, the ceiling, or tangle 6 or more);\n"
        "                               a function over the ccx or line bar, or one tangle can rate at 6 or more, whose body moved with a small edit (a clone-sketch match to a body that left its key) reads origin=\"moved\" and never gates.\n"
        "                               error-masking = a NEW empty/pass/comment-only handler, or log-only (a broad handler whose body only logs and never names the error) or rethrow-only (the sole\n"
        "                               handler re-throws it unchanged); those two gate only where their precision was measured (Python) and are sev=\"minor\" in every other language.\n"
        "                               Empty counts Go's `if err != nil {}` on a call's err and Rust's `if let Err(..) = f() {}` / `Err(..) => {}` or `=> ()`, and gates like Python's `except: pass`;\n"
        "                               log-only counts a Rust Err arm of print/log macros and a C++ catch of `std::cerr <<`, `LOG( x ) <<` or `fprintf( stderr, … )` (sev=\"minor\").\n"
        "                               facet=\"failure-default\": a read, parse or spawn failure returned as an empty success (a TypeScript catch or .catch returning []/null/{}/false/0/''\n"
        "                               around JSON.parse/fs reads/exec/spawn/fetch, in a function typed to return an array/boolean/object; a C++ value_or( empty ) on a file read); it never gates by itself.\n"
        "                               The complexity kind's ccx is SonarSource-style cognitive complexity (a control costs 1 + its nesting, an else-if 1);\n"
        "                               cyclomatic cx is not a quality-delta kind (it is the metrics map's per-symbol cx=).\n"
        "                               placeholder = a stub the change ADDED (todo!()/unimplemented!(), Kotlin TODO(), NotImplementedException, a bare raise NotImplementedError as a free function's body,\n"
        "                               a throw/raise/panic/assert saying \"not implemented\") or a comment line opening with TODO/FIXME that names no issue (#12, ABC-12, a URL); it never gates:\n"
        "                               origin= is the symbol's own, and a row in a symbol that existed is sev=\"minor\". Counted per enclosing symbol, like error-masking: a file-level TODO outside every definition is not counted.\n"
        "                               placeholder facet=\"debug-leftover\" = a native debug print the change ADDED as a code line (print(, console.log(/debug(, fmt.Println(, println!/dbg!(,\n"
        "                               System.out.println(, NSLog(, Ruby p/pp/puts, IO.inspect(, var_dump(, debugger; C/C++ printf/cerr only with a debug word in the line), counted in the placeholder row.\n"
        "                               Not counted in tests, vendored code, CLI/script/example/doc/tool directories, an entry-point file (main.*, __main__, manage.py, setup.py), a\n"
        "                               function whose name says it outputs (log/print/dump/report/usage...), or at file scope. Bash is out of scope (a script's output is its product).\n"
        "                               perf-shape = a HINT (it never gates): a shape the change ADDED inside a symbol it wrote, named by rule=. deprecated-call: the symbol calls more in-repo\n"
        "                               names whose definitions are marked deprecated ([[deprecated]], __attribute__((deprecated)), @Deprecated, @deprecated, #[deprecated], [Obsolete],\n"
        "                               @available(*, deprecated), Go's // Deprecated:, a Python DeprecationWarning warn at the body's own indent) than at the baseline; why= lists the names called now.\n"
        "                               Matched by name: a name that also has an unmarked definition is skipped, and a marker on a prototype with no indexed body is not seen (a floor).\n"
        "                               defect-shape = a known defect shape the change ADDED, named by defect=: format-arity (a literal std::format/print/format_to, fmt::, rw::emitTo/formatTo or\n"
        "                               Python \"literal\".format whose fields do not match its arguments — GATES on any origin, a defect not debt), utf8-cut and dedup-first (C++) and\n"
        "                               vacuous-assert (Bash test scripts) and unchecked-status (a dropped pclose/rename/write/system/fflush/close/waitpid status in C/C++; Python\n"
        "                               subprocess.run without check=, subprocess.call, os.system; the row carries call=) and unhandled-arm (a C/C++ switch with no\n"
        "                               default: that leaves an in-tree enum's enumerator out, a shell case with no *) arm whose result is read, a Python if/elif\n"
        "                               or match ending a value-returning function with no else; the row carries why=) and zero-evidence (a Bash test script's arm\n"
        "                               that passes when its runs exit 0 and print nothing - an absence grep, a cmp of two answers - with no twin arm on that\n"
        "                               evidence) and count-drift (a count word whose list of names in Markdown or a C/C++ string disagrees with\n"
        "                               itself or with the tree's string array of those names; the row carries why=), borrowed-verdict (a Bash\n"
        "                               test script reporting a verdict through `cmd && ok \"…\" || no \"…\"` on ONE line, where the `||` fires when\n"
        "                               the PASS reporter itself returns non-zero, so a failed write of the PASS line runs the FAIL reporter for\n"
        "                               an arm that passed; the wrapped spelling is the same construct and deliberately not a row), silent-cap (a\n"
        "                               C++ loop or walk that stops at a constant limit with no flag, count or total beside it and no other function naming\n"
        "                               the limit; the row carries why=; about six of its rows in ten are real), npos-wrap (C++ `x.find( c ) + K` -\n"
        "                               find, rfind or a find_*_of - with no npos test of that value earlier in the function), npos-stored\n"
        "                               (`p = x.find( c ); … p + K` with p never compared earlier) and unsigned-wrap (C++ `n-- > 0` / `n-- == 0` on\n"
        "                               a counter the function declares unsigned); the three rows' p= is the site. EVERY SHAPE BUT format-arity,\n"
        "                               npos-wrap and unsigned-wrap is report-only and always sev=\"minor\"; format-arity gates on any origin, as\n"
        "                               its own clause above says; npos-wrap and unsigned-wrap gate in a changed function (one the change added or\n"
        "                               edited) and are sev=\"minor\" elsewhere: both wraps are defined, but -fsanitize=integer traps them.\n"
        "                               ) and status-unread (a Bash test script's\n"
        "                               capture x=$( cmd ) of a command under test whose exit status nothing reads, then an arm that needs the text - a grep -q,\n"
        "                               a [ \"$x\" = LITERAL ], a case - so a crash after the expected line still passes).\n"
        "                               A site is new only when its text occurs more often than in the baseline: a moved one is not.\n"
        "                               api-surface = the public contract a change can break: a C/C++/Objective-C header (and CUDA .cuh), a Metal kernel/vertex/fragment\n"
        "                               function, a Python name with no leading _ (only __all__'s names when a module has one literal list), a TS/JS export (or CommonJS\n"
        "                               exports.NAME), Rust pub in a library crate (not pub(crate), src/bin/ or main.rs), a Go capitalised name outside package main,\n"
        "                               Java/C# public or protected, Kotlin not private/internal, Swift public/open, Ruby not private/protected (on its line or after\n"
        "                               such a line in its class), PHP not private, Lua not local, Elixir def/defmacro (not defp), Dart/GDScript no leading _, Clojure\n"
        "                               defn (not defn-); a member of a non-public type, a test file and an internal/ directory (Go, Java, Kotlin) are not. A visibility\n"
        "                               flip or a grown arity on one is a row (a Go method's and a Swift function's arity are not read); it gates for C/C++/Objective-C\n"
        "                               (CUDA, Metal), TS/JS and C#, and is sev=\"minor\" in every other language until its precision is measured. api-unread= names\n"
        "                               the language of a changed definition whose surface it does not read (Protobuf, whose contract is its field numbers).\n"
        "                               Test-fixture dirs + doc sections are exempt from dead-code/churn; churn needs COMMITTED thrash evidence (rewritten across recent commits AND again by this diff), never the current edit alone\n"
        // §B7.2 (CA4): the strict-sha staleness rule and — the part that matters — the fact that this verb
        // can DELETE a file in the user's tree were disclosed nowhere a user reads before running it. The
        // only pre-hoc statement of the deletion was a source comment. A side effect on the user's working
        // tree belongs in --help; the baseline= marker is a post-hoc receipt, not a disclosure.
        "                               WHICH FLOOR IT COMPARES AGAINST, and a side effect: the sidecar is honored only when the sha it was pinned at EQUALS the current git HEAD (strict\n"
        "                               equality — an ancestor commit describes a DIFFERENT tree, so everything committed since would read as your regression). A sidecar pinned anywhere\n"
        "                               else is STALE: this verb then DELETES it from your working tree (self-heal, so the next run does not rediscover the dead pin) and auto-compares the\n"
        "                               working tree vs git HEAD instead. Re-pin with --quality-baseline. The read-only MCP quality_delta verb applies the SAME staleness test but never\n"
        "                               deletes. A sidecar at the current HEAD that ANOTHER ripwire build pinned (its producer stamp names other sources — a dead set depends on how calls\n"
        "                               were resolved) is FOREIGN: both arms ignore it, never delete it, and auto-compare vs git HEAD. Which floor was actually used is on every report as\n"
        "                               baseline=: sidecar | git-HEAD | git-HEAD (stale sidecar removed) | git-HEAD (stale sidecar ignored) | git-HEAD (foreign sidecar ignored) — the\n"
        "                               stale two say a stale sidecar existed, and 'removed' means the file is gone. A non-git root has no HEAD to fall back to, so its sidecar is honored\n"
        "                               whenever this build pinned it; without one there, or with another build's, the verb exits 1.\n"
        // R-I: the WAVE-level form. Its own row rather than a bracket on the one above, because the floor it
        // compares against is a different KIND of thing (a commit, not a sidecar or the working tree) and the
        // row above spends eight lines on sidecar staleness that this form never touches.
        "    --quality-delta=REV|A..B   the same 15-kind report between two commits — a whole branch at once (=A..: the working tree vs A)\n"
        "                               the same 15-kind report between two COMMITTED TREES instead of the working tree vs a baseline — the WAVE-level measurement (=A..B = tree B against tree A;\n"
        "                               =REV = that commit against its FIRST PARENT; an empty LEFT side of the range means HEAD). Same grammar --dmm= takes, and A...B is REFUSED rather than read as A..B.\n"
        "                               A range with no right side (=A..) is the WORKING TREE against commit A, uncommitted edits included: check a multi-commit branch before\n"
        "                               its next commit (baseline=\"worktree-range\", worktree_base= the full sha of A, at= present, --scope=diff refused), and --dmm reads that form the same way.\n"
        "                               Use it to measure a whole integration branch at once (--quality-delta=<merge-base>..<head>): per-lane checks each compare against their own baseline and cannot\n"
        "                               see a regression the WAVE introduced. Identical output contract to the bare form — same kinds, gating=\"N\", exit 2, and the same .ripwire_quality_acks ratchet\n"
        "                               (acks are keyed root-relative, so a ledger recorded from working-tree runs applies unchanged). base_ref= and target_ref= disclose the two RESOLVED shas.\n"
        "                               No sidecar is read, written or deleted by this form, and at= is omitted: the two refs ARE the anchor. A==B is a legal, empty, exit-0 comparison.\n"
        "                               ONE KIND CANNOT BE MEASURED HERE and says so as churn=\"unavailable\": short-horizon-churn needs git history at the tree being judged, and both trees are\n"
        "                               materialized OUT of the repo into temp dirs. The other 15 kinds are computed exactly as the bare form computes them.\n"
        "                               UNDER MEMORY PRESSURE IT ANSWERS PART OF THE QUESTION rather than nothing: when the guard stops either commit's full tree, or projects that the\n"
        "                               target phase will not fit the limit, it ingests only both commits' CHANGED files and runs the kinds those decide; the header names the rest\n"
        "                               (kinds_skipped=, ingest_scope=\"changed-files\", memory_need=, also_skipped=) and kinds_next= replays exactly them. Exit 2 when a row gates (the\n"
        "                               skipped kinds only add rows), else 6 — partial, never 0; exit 5 only when even the changed files do not fit or cannot stand in for the trees\n"
        "                               (a symlink, an export attribute). --quality-ack (it needs every kind's rows) skips the projection: only a real memory stop refuses it (exit 5, ledger untouched).\n"
        "    --quality-kinds=K[,K...]   (with --quality-delta) run only the named kinds — the replay a partial answer hands back\n"
        "                               (with --quality-delta or --quality-delta=A..B) run ONLY the named kinds, comma-separated, of the sixteen: api-surface, complexity, coupling, dead-code, defect-shape,\n"
        "                               duplication, error-masking, nesting, new-clone-of-reused-helper, params, perf-shape, placeholder, short-horizon-churn, super-linear, tangle, verbosity. A named kind's rows are\n"
        "                               exactly its rows in a full answer (same code, same bars), except that exact/near clone overlaps merge only when both clone kinds are named; the\n"
        "                               header names the others (kinds_skipped=, skipped_why=\"selector\"), stale acks are judged for the named kinds only, and a pass no named kind needs\n"
        "                               does not run. An unknown name is refused (exit 1) naming the sixteen; refused beside --quality-ack or --quality-baseline (the MCP quality_delta\n"
        "                               tool has no selector yet).\n"
        "                               A selection the changed files cannot answer (whole-tree kinds, with or without defect-shape) is never pre-empted by the memory\n"
        "                               projection: it runs in full, and only a real memory stop refuses it (exit 5) — so the kinds_next= replay is not degraded again.\n"
        "    --quality-off=K[,K...]     (with --quality-delta) the super-linear kind's kill switch: super-linear, or super-linear:<lang>\n"
        "                               for one language's table (lang as the map spells it: cpp, c, py, ts, js, rs). Off, the kind computes no site on either side and\n"
        "                               prints no super-linear row; its acks are not judged stale. Any other name is refused (exit 1). RIPWIRE_QUALITY_OFF\n"
        "                               takes the same list (the MCP quality_delta tool; there an unknown name is ignored).\n"
        "    --dmm[=REV|A..B]           score a change as ONE number in [0,1], so quality trends across commits\n"
        "                               the DELTA MAINTAINABILITY MODEL scalar: ONE comparable number in [0,1] for a change, so quality becomes TRENDABLE across commits instead of a per-kind list (di Biase, Rastogi, Bruntink and van Deursen, TechDebt 2019; thresholds and arithmetic from PyDriller's deltamaintainability reference implementation). Bare = the WORKING TREE vs git HEAD (what --quality-delta compares); =REV = that commit vs its FIRST PARENT (the per-commit scalar); =A..B = tree B vs tree A; the WORKING TREE vs tree A (=A..).\n"
        "                               A UNIT is a function/method definition with a body; its VOLUME is its line span. Per property a unit is LOW risk iff size: loc<=15, complexity: cyclomatic<=5, interfacing: params<=2. good = low-risk volume ADDED plus high-risk volume REMOVED; bad = low-risk REMOVED plus high-risk ADDED; dmm = good/(good+bad). So DELETING a god function scores 1.000 and GROWING one scores 0.000.\n"
        "                               The three sub-scores (size/complexity/interfacing) are emitted alongside the combined one because they are separately actionable; the combined one POOLS them (summed good over summed good+bad) and is labelled combine=\"pooled\", since the paper publishes the three separately and no aggregate.\n"
        "                               IT IS A DELTA, NEVER A LEVEL: a unit you edit without changing its size, complexity or parameter count sits in the same bin with the same volume on both sides and contributes NOTHING. Touching bad code is not punished, deliberately, because a gate that punishes it is a gate people route around.\n"
        "                               dmm=\"UNAVAILABLE\" means good+bad was 0 (a rename, a literal edit, a comment reflow): the change is outside what the model measures. That is NEVER to be read as 1.000 or 0.000, and reason= says which case it was. Same token per property.\n"
        "                               VOLUME IS PHYSICAL LINE SPAN (size_metric=\"physical-loc\"), where the reference implementation uses non-comment non-blank lines, so a heavily commented unit crosses the size threshold here earlier. NO THRESHOLD, NO VERDICT, ALWAYS EXIT 0.\n"
        "    --quality-ack[=REASON]     the ratchet: accept findings at today's size; one that grows gates again (or --ack-only=ID|gating)\n"
        "                               accept the current findings into .ripwire_quality_acks (per-finding ratchet): re-runs suppress them honestly (acked=\"N\") until one WORSENS past its acked size.\n"
        "                               =REASON implies the --quality-delta report it acks; the reason-less spelling needs --quality-delta\n"
        "                               beside it (refused alone). An ack with 0 findings to accept writes nothing and says so.\n"
        "    --ack-only=SUBSTR[,SUBSTR]   (with --quality-ack) ack only SOME findings — those whose KIND, canonical id or FACET matches\n"
        "                               (with --quality-ack) ack only SOME findings — those whose KIND, canonical id, or\n"
        "                               FACET contains one of these; the pseudo-token 'gating' selects exactly what would\n"
        "                               exit 2. Bare --quality-ack accepts the WHOLE report, so accepting one deliberate\n"
        "                               change silently accepts the rest — how a ratchet turns into a rubber stamp. Prefer\n"
        "                               the facet: --ack-only=contract-change acks the deliberate arity changes WITHOUT the\n"
        "                               never-gating api-surface new-symbol rows; a defect-shape facet (format-arity,\n"
        "                               utf8-cut, dedup-first, vacuous-assert, unchecked-status, unhandled-arm, zero-evidence, count-drift, borrowed-verdict, silent-cap, npos-wrap, npos-stored, unsigned-wrap, status-unread) selects that shape alone:\n"
        "                               a token that IS a facet name (one of those, contract-change, new-symbol) matches the facet exactly, never a\n"
        "                               kind or a canonical id that holds it (src/silent-cap.cpp); any other token is a substring. Matching nothing refuses (exit 1) rather\n"
        "                               than falling back to acking everything. Whatever you leave unacked stays visible.\n"
        "                               Matching a merged clone row also accepts its component findings.\n"
        "    --scope=GLOB[,GLOB...]     (with --quality-delta/--quality-ack) file findings by OWNERSHIP when one tree has several writers\n"
        "                               (with --quality-delta/--quality-ack) OWNERSHIP partition for a working tree that has\n"
        "                               MORE THAN ONE WRITER in it — N agent sessions sharing one checkout. The delta compares\n"
        "                               the working tree against HEAD, so every concurrent writer's uncommitted rows land in\n"
        "                               YOUR report; this files each finding by its p= path. Rows in scope gate as usual; rows\n"
        "                               outside it are STILL PRINTED, under an out-of-scope element with a do-not-ack banner,\n"
        "                               and never gate. The header carries scope=, scoped-out= and scoped-out-gating= (how many\n"
        "                               disclosed rows WOULD have gated — do not read a green exit as a clean tree).\n"
        "                               THE POINT IS THE ACK: bare --quality-ack in a dirty shared tree accepts the WHOLE\n"
        "                               report, which silently absorbs a sibling session's debt into a committed ledger under\n"
        "                               your reason string — that is how a ratchet becomes a rubber stamp. Under --scope, an\n"
        "                               out-of-scope row is never written, and an --ack-only that NAMES one refuses (exit 1,\n"
        "                               naming the rows, writing nothing). Each row written under a scope records by=<scope>,\n"
        "                               and a later run flags an ack whose by= does not cover what it suppresses\n"
        "                               (foreign-acks= plus an sa row with why=\"foreign-scope\").\n"
        "                               THE GLOB, EXACTLY (a pattern that silently fails to match is worse than a documented\n"
        "                               prefix): each comma-separated pattern is matched against the ROOT-RELATIVE path p=\n"
        "                               prints, and the list is an OR. NO wildcard = a ROOT-ANCHORED path prefix ending on a /\n"
        "                               boundary (scope=alpha matches alpha/lib.h, never alphabet/lib.h and never a nested\n"
        "                               src/alpha/ — stricter than the dead-code directory filter, on purpose). With * or ? =\n"
        "                               matched against the WHOLE path, * spanning / and ? exactly one character. NOT SUPPORTED:\n"
        "                               ** (it is two stars, and one already spans /), character classes, brace expansion, negation;\n"
        "                               whitespace and XML metacharacters in a pattern are REFUSED, not mangled. FLOORS: a\n"
        "                               clone group is in scope iff ANY member matches; a finding with no locator at all is\n"
        "                               filed OUT of scope (not provably yours); a scope naming nothing indexed REFUSES\n"
        "                               (exit 1) rather than reporting a clean zero.\n"
        "                               ONE RESERVED WORD: --scope=diff is the files the WORKING TREE changes vs the baseline,\n"
        "                               expanded to one path per changed INDEXED file (the count travels with the report as\n"
        "                               scope-diff-files=). It composes by UNION: --scope=diff,src/quality.h is that set plus that file.\n"
        "                               A directory really called diff must be spelled ./diff or diff/. IT IS SUGAR FOR THE\n"
        "                               SINGLE-WRITER CASE and wrong on its own in the shared tree this flag exists for — a\n"
        "                               sibling's edits are \"changed\" too, so name your own paths when the tree has more than\n"
        "                               one writer. Refused, never silently widened, when there is no git, when the range form\n"
        "                               is in play (it compares two COMMITTED trees), or when it expands to nothing. An ack\n"
        "                               written under it records by=diff, which a later run does NOT sweep: an auto-scope\n"
        "                               meant one file set then and another now, so re-checking it would invent findings.\n"
        "    --edit-check=SYM           after an edit: did SYM's contract change, and which callers no longer fit?\n"
        "                               fast per-symbol post-edit contract check: SYM's param count + publicness NOW vs git HEAD\n"
        "                               (unchanged/new-symbol/contract-change with was/now), plus its 1-hop callers with any call-site\n"
        "                               provably incompatible with the NEW arity flagged. A contract is PER DEFINITION, so a SYM\n"
        "                               matching several definition sites REFUSES (exit 1) and lists the file:name spellings that\n"
        "                               pick one — unlike --callers/--uses, this verb may not union overloads and disclose defs=.\n"
        "                               A .ripwire_notes entry targeting SYM (or its file) rides along as a <note> child, the\n"
        "                               same row shape --for/--expand surface. An unchanged contract with nothing flagged, on a tree\n"
        "                               that IS its HEAD (no +dirty), answers with its verdict alone when that saves a quarter of the bytes:\n"
        "                               callers= counts the caller rows, rows_next= (--limit=N) lists them. A dirty tree lists them.\n"
        "                               PRE-APPLY PREVIEW — add --edit-payload=FILE|- --dry-run to ask the SAME question about bytes\n"
        "                               that have NOT been written yet. The payload is spliced over SYM's definition span in memory,\n"
        "                               exactly as --replace-symbol-body would write it; that one file is re-parsed, the call graph\n"
        "                               rebuilt over the re-derived tree, and the same document emitted with preview=\"1\" plus an\n"
        "                               <overwrite l= end= bytes=> child holding the CURRENT span the apply would replace, as on disk\n"
        "                               (over 4 KB: the head, with shown=/capped=\"1\"/elided_lines=) — preview then apply, no Read. Nothing is\n"
        "                               written, and every other file plus the git HEAD baseline stay the real tree's. Refuses, exit 1,\n"
        "                               on a payload that is unreadable, empty, oversize or NUL-bearing, on one whose splice raises\n"
        "                               the file's parse errors, on one that does not define SYM, and on a span the file's current\n"
        "                               bytes no longer fit. Single-root, and it previews a body REPLACEMENT only.\n"
        "                               --task=GOAL adds <lk> rows: the functions --for ranks for GOAL around SYM (likely to change too).\n"
        "    --replace-symbol-body=TARGET   replace one whole definition atomically with the bytes from --edit-payload\n"
        "                               atomically replace one uniquely-resolved definition with the bytes from --edit-payload=FILE|-\n"
        "                               (ONE trailing newline on the payload folds into the newline already after the span — a heredoc\n"
        "                               or echo always appends one the span never had; disclosed as trailing_newline_folded=true; a\n"
        "                               second one, a deliberate blank line, stays)\n"
        "    --insert-before-symbol=TARGET  atomically insert the payload immediately before one uniquely-resolved definition\n"
        "    --insert-after-symbol=TARGET   atomically insert the payload immediately after one uniquely-resolved definition.\n"
        "                               Both inserts PAD the block (newlines only, never removed) so it is separated from the\n"
        "                               anchor by the same blank-line run the file already uses at that seam; separator_padded=N\n"
        "                               on the receipt is the count added (0 when the payload carried its own). A payload carrying MORE\n"
        "                               …[REDACTED:kind] markers than the bytes it would replace already do (a body copied from a\n"
        "                               redacted serve) refuses: re-fetch that body with --no-redact.\n"
        "                               TARGET is a symbol name, an @FILE:LINE line-seed (edits the innermost definition\n"
        "                               enclosing that line — paste the location from a diff hunk or error; the receipt\n"
        "                               discloses resolved_from_seed, a faulted seed refuses with a specific diagnosis, and\n"
        "                               --edit-target-file may not accompany a seed), or a freshness-pinned sym# handle\n"
        "                               emitted by --grep --handles.\n"
        "    --edit-payload=FILE|-      required exact byte payload ('-' reads stdin); empty payloads refuse, never imply deletion\n"
        "    --edit-target-file=PATH    optional file-path substring disambiguating a same-named definition (relative or absolute)\n"
        "                               optional file-path substring disambiguating a same-named definition. RELATIVE (matched against\n"
        "                               the indexed spelling) or ABSOLUTE (matched against the file's resolved on-disk path), so the\n"
        "                               path a receipt or a trace hands you works verbatim. These three CLI verbs\n"
        "                               reuse the MCP edit engine: freshness hash, lock, pre-rename recheck, fsync, mode preservation\n"
        "                               and atomic rename. Every refusal leaves the target byte-identical. Success prints a JSON\n"
        "                               receipt whose span is the POST-EDIT byte range (where the payload now sits in the new\n"
        "                               file), NOT the region overwritten in the old one — for --replace-symbol-body those two\n"
        "                               lengths usually differ; replaced_bytes is the count of old bytes actually overwritten\n"
        "                               (0 for the two insert verbs, which never overwrite), lines={start,end} is that same\n"
        "                               region as FILE:LINE, and trailing_newline_folded / separator_padded say what the seam\n"
        "                               rules did to the payload. region={start,end,context,text} is the post-edit region as it\n"
        "                               is ON DISK (the applied lines plus context=3 each side; over 2 KB it carries head, tail,\n"
        "                               elided_lines and capped=true) and blob_sha is the git blob id of the written bytes (==\n"
        "                               git hash-object FILE) — the Read an agent would make to see what landed is already in\n"
        "                               hand. The receipt also carries the POST-EDIT VERIFICATION the tool would otherwise tell\n"
        "                               you to run: edit_check={status,callers,incompatible,sites} — the same answer\n"
        "                               --edit-check=FILE:SYM gives, sites naming each broken caller's call LINES — and\n"
        "                               tests_to_run, the same rows --affected=FILE gives, run recipe included; and exactly ONE\n"
        "                               next= (a contract-change with broken callers: --uses=FILE:SYM; else the first run= recipe\n"
        "                               in EVIDENCE order (a changed or partner test outranks a deeper graph hop);\n"
        "                               else --test-gate=FILE; under --no-post-check: --edit-check=FILE:SYM). Edit, see what\n"
        "                               landed, verify and find the tests to run is ONE call.\n"
        "    --no-post-check            skip that folded verification — pass it when you are about to edit again immediately\n"
        "                               skip that folded verification (the index refresh it needs is the one the next verb call\n"
        "                               would pay for anyway; pass this when you are about to edit again immediately). The MCP\n"
        "                               spelling is post_check:false. Single-root only.\n"
        "    --edit-plan=FILE           apply several edits as one transaction, described in a versioned JSON file\n"
        "                               versioned JSON multi-edit transaction: {version:1, edits:[{op,target,file?,payload}]};\n"
        "                               op is one of replace_symbol_body, insert_before_symbol, insert_after_symbol\n"
        "                               each target takes the same forms as TARGET above (a name, an @FILE:LINE seed, a handle)\n"
        "    --dry-run | --apply        the plan's mode: --dry-run preflights, --apply commits; exactly one of the two is required\n"
        "                               the plan's explicit mode: --dry-run preflights and prints the receipt without writing,\n"
        "                               --apply commits; exactly one of the two is required. Payload paths are relative to the\n"
        "                               plan file and CONFINED to its directory: a path resolving outside it (an absolute path,\n"
        "                               a '..' escape, or a symlink pointing out) refuses, naming the path it resolved to, and\n"
        "                               the receipt's payload_path shows what each op will READ. Every target/payload/span is\n"
        "                               preflighted before any write; overlaps refuse.\n"
        "                               Apply holds sorted per-file locks and atomically renames each file, re-verifying EACH\n"
        "                               file's bytes immediately before ITS OWN write (recheck_before_each_write in the receipt)\n"
        "                               so a non-cooperating external writer is detected rather than clobbered. Prior files roll\n"
        "                               back on a later write failure or such a detection; the message says which happened and\n"
        "                               how many files it restored, and ends with the ONE call that shows the state — next: a git\n"
        "                               diff (exit-code mode) over the plan's files from <root>; exit 0 IS the claim, checked against git.\n"
        "                               A crash between file renames remains a disclosed limit.\n"
        "    --safe-delete=SYM          \"can I delete this?\" — one call joining callers, blast radius, tests and history\n"
        "                               \"can I delete this?\" — ONE call composing signals the tool already computes for one\n"
        "                               already-resolved SYM: 1-hop callers=, the transitive --impact blast radius (impact_reaches=),\n"
        "                               every --uses read/write/import/call/extends site (uses=), how much of the blast radius the\n"
        "                               tested= lens covers (tested_self=/radius_tested=/radius_untested=), and --dead-code's own\n"
        "                               zero-caller/internal-linkage shape at defs=1 (dead_code_candidate=). ambiguous_callers= names callers\n"
        "                               whose own calls include an ambiguously-resolved one (g.ambOut) — a caveat, not a count of\n"
        "                               proven-wrong edges. FACTS only: risk= names what was found — none-found (zero callers AND\n"
        "                               zero uses), possible-callers (none of either, but a call the resolver declined could have meant\n"
        "                               SYM: its <dc> rows), hedged (none of either, but a name-template lookup, a getattr with an\n"
        "                               f-string or this['compile' + t], could name SYM: its <pd> rows, or <pdw> for a template too\n"
        "                               wide to list candidates for), untested-radius (a radius exists and none of it is test-covered),\n"
        "                               tests-only (every symbol in the radius is a test definition),\n"
        "                               or uses-exist (callers or uses exist, and some of a non-empty radius is tested or the radius is\n"
        "                               empty and claims no coverage) — never a go/no-go verdict; unmodelled\n"
        "                               when nothing was found for a kind used by reading or naming it (a variable, class, struct)\n"
        "                               whose uses those counts cannot see; contract when nothing was found for an interface or abstract\n"
        "                               method with no body, whose implementors' same-named bodies it also reads (impls=K counts them).\n"
        "                               callers_floor=/uses_floor= mark a count the index holds\n"
        "                               evidence of a miss for, and next= is the call that lists the rest. A caller row's sites_at= is its\n"
        "                               call sites as lines in its p= file, else file:line (p= stays the line where the caller is defined).\n"
        "    --slice=SYM[:VAR]          trace one variable's definitions and uses inside one function\n"
        "                               NAME-BASED intra-procedural def-use slice of variable VAR inside the ONE uniquely-resolved\n"
        "                               definition SYM (statement-level def-use edges as a queryable primitive — the ARISE result,\n"
        "                               arXiv:2605.03117). One <s l= k= t=> row per line touching VAR, ranked as the root's order=\"defuse\"\n"
        "                               states: def-use coverage (distinct local names on the line) descending, then line — measured\n"
        "                               (docs/EVALS.md): puts a gold line first more often than a random shuffle, among these rows\n"
        "                               only — a pre-registered attempt to rank lines over the WHOLE function span did not beat\n"
        "                               chance (docs/EVALS.md); order=\"defuse\" is not a whole-function relevance ranking. k=def|use|both|\n"
        "                               scope = a Python global/nonlocal statement, neither read nor write; t=param|decl|\n"
        "                               assign|call-arg|read|global|nonlocal = the strongest role on the line; CDATA = the trimmed source\n"
        "                               line; defs=/uses= count occurrences. JS/TS destructuring binders (`const {a, b} = o`,\n"
        "                               `[x] = arr`, destructured parameters) are locals whose def is the pattern line. A write\n"
        "                               hidden behind a call — receiver mutation, a by-reference/out-parameter, a function-like\n"
        "                               macro — is a use, never a def (stated in the legend). Bare --slice=SYM lists the sliceable locals (<v n= l=\n"
        "                               t=/> rows) so a caller can pick VAR. LIMITS in the legend, not implied: no alias analysis.\n"
        "                               REACHING DEFINITIONS are FLOW-SENSITIVE inside the definition for C-family and Python\n"
        "                               (root reach=\"cfg\": a def is killed by the next unconditional def on every path, defs\n"
        "                               join at if/elif/else, switch, loop back-edge, try/finally, for/while-else, match, #ifdef\n"
        "                               merges) and source-order for JS/TS/Go/Java/Rust (reach=\"linear\", nothing joins); every\n"
        "                               use row carries rd= (the lines of the defs that reach it, \"-\" = none). The unit is the\n"
        "                               STATEMENT (uses read the entering state, defs apply after); a nested lambda/def body,\n"
        "                               ?:, short-circuit fold into their statement, goto is untracked, global/nonlocal is\n"
        "                               tracked like a local — each disclosed in the legend. Block scopes ARE separated: a name declared twice in the definition\n"
        "                               is two variables, each row of a shadowed name carries b= (the declaration line it binds\n"
        "                               to), the root bindings=, the inventory one <v> per binding. SYM matching several\n"
        "                               definition sites REFUSES (exit 1) listing the file:name spellings that pick one, like\n"
        "                               --edit-check. Served: C/C++/ObjC (+CUDA/Metal), Python, JS/TS, Go, Java, Rust — other\n"
        "                               indexed languages refuse loudly (never an empty success). Single-root only.\n"
        "                               PREPROCESSOR (C-family): a `#if 0` body and the `#else` of `#if 1` are DEAD — dropped,\n"
        "                               the line count disclosed as preproc_rows=; every other conditional region (`#ifdef X`,\n"
        "                               `#ifndef X`, `#if defined(X)`, `#if EXPR`) is build-dependent and cannot be decided\n"
        "                               without the build's macro set, so its rows are KEPT and flagged pp=\"1\", and a pp def\n"
        "                               never hides the unconditional def before it in a flow (both are reaching).\n"
        "                               LINE-SEEDED: --at=FILE:LINE beside --slice (or --slice=@FILE:LINE) is the ARISE\n"
        "                               (file, line[, variable]) seed — the definition sliced is the innermost one enclosing\n"
        "                               the line (a seed narrows an otherwise-ambiguous SYM; a seed enclosed by none of SYM's\n"
        "                               definitions refuses naming both). A seed line naming exactly ONE sliceable local\n"
        "                               pre-picks it (disclosed: seed= var_from=\"seed\"); zero or several serve the inventory\n"
        "                               with seed_vars= and the candidate rows marked seed=\"1\", never a guess. A plain\n"
        "                               identifier spec beside --at reads as the seed's VARIABLE (--slice=VAR --at=src/f.cpp:12).\n"
        "                               SINCE: --since=REV|DATE beside --slice=SYM:VAR adds a <since> child carrying the\n"
        "                               DEPENDENCE diff of that variable against the committed tree at REV — one <sd> row per\n"
        "                               added or removed STATEMENT of the variable, one <se> row per added or removed def-use\n"
        "                               edge. The unit is the STATEMENT and the key is the ROLE, never the line and never the\n"
        "                               text, so a re-wrap, a comment edit, an insertion above the definition, and a rename of\n"
        "                               an unrelated local all come back EMPTY. Empty means no def-use edge of that variable\n"
        "                               moved, never that the commit changed nothing — git diff answers the second question.\n"
        "                               status= names each way the symbol can be absent at REV, and comparable=\"0\" says\n"
        "                               outright that no comparison was made and the emptiness is not evidence. Refused on the\n"
        "                               bare inventory: a dependence diff needs a seed variable.\n"
        "    --slice-flow=back|fwd|both   (with --slice) follow the value flow transitively — back, forward, or in both directions\n"
        "                               TRANSITIVE cross-statement data-flow slice (modifies --slice=SYM:VAR; refused alone or on\n"
        "                               the bare inventory — a flow needs a seed variable). Follows VALUE FLOW over\n"
        "                               reaching-definition def-use edges — a use of v reaches the last def of v in source order\n"
        "                               before it — by bounded BFS from the seed variable, the ARISE paper's own slicer semantics\n"
        "                               (arXiv:2605.03117: seed + direction, bounded BFS, stops at the function boundary; the\n"
        "                               inter-procedural half stays with --callers/--impact by the paper's own design). back =\n"
        "                               statements whose values feed the seed; fwd = statements the seed's value reaches; both =\n"
        "                               the union. Flow rows are <s l= k= t= v= d= f=>: v= the variable at that step, d= BFS\n"
        "                               depth (seed rows are depth 0), f= the line the step was reached from. steps= counts flow\n"
        "                               rows; depth= states the bound in force. LIMITS (in the legend too): name-based, no alias\n"
        "                               analysis, line-granular ROWS (a multi-statement line merges) over statement-anchored\n"
        "                               CHAINING (a multi-LINE statement chains as ONE unit), a shadowed name's bindings walk\n"
        "                               separately (never into each other's block), data dependence only — no control\n"
        "                               dependence (the guard deciding whether a def executes is never a row).\n"
        "                               both= is UNSEEDED-REDUNDANT: unioned over a function's whole variable inventory, an\n"
        "                               unseeded both reaches no line the flat rows (bare --slice=SYM lists them) do not —\n"
        "                               disclosed as flow_redundant=\"1\", never gated. Seed it (--at=FILE:LINE) for flow to\n"
        "                               add real reach beyond the flat inventory (measured, docs/research).\n"
        "    --slice-depth=N            (with --slice-flow) bound the walk at N hops; 1..32, default 8\n"
        "                               the --slice-flow BFS depth bound, 1..32 (default 8, always disclosed as depth= on the\n"
        "                               root). A bound that cuts a live frontier is disclosed as flow_truncated=\"1\" — a short\n"
        "                               slice means \"bounded here\", never \"nothing further exists\". Refused without --slice-flow.\n"
        "    --at=FILE:LINE             name the definitions enclosing one line, outermost first — when you hold a location, not a name\n"
        "                               the ENCLOSING-DEFINITION CHAIN at one location (1-based line), outermost->innermost —\n"
        "                               for when you hold a compiler error / diff hunk / stack frame, not a name. <s n= t= l=\n"
        "                               el=/> rows, indexed definitions only; sym= names the innermost. The SAME seed composes\n"
        "                               into any SYM selector as @FILE:LINE (--callers=@src/f.cpp:120, --expand=@...,\n"
        "                               --edit-check=@..., --slice=@FILE:LINE:VAR, --replace-symbol-body=@... and the other\n"
        "                               edit TARGETs, ...) and resolves to that innermost definition — the no-name half of\n"
        "                               the file:line:name grammar. The NAME-scan verbs --mentions/--owners rebind a seed to\n"
        "                               that definition's name and answer, disclosing sym=. Beside --slice, the at flag is\n"
        "                               that verb's LINE SEED instead of a competing verb (see --slice). A malformed seed, an\n"
        "                               ambiguous or unmatched path, a line past EOF, a line inside no indexed definition, or\n"
        "                               two disjoint definitions sharing the line each REFUSE with a specific diagnosis (exit\n"
        "                               1) — never a guess, never an empty chain.\n"
        "    --pr-context[=BASEREF]     build the review evidence for a diff: per file, its callers, blast radius, tests and owners\n"
        "                               no-LLM review-evidence bundle for the diff (working-tree, or vs BASEREF): per changed file,\n"
        "                               its symbols + callers + blast radius + affected tests + co-change partners + owners.\n"
        "                               The bundle is BUDGETED by default (8000 tokens, budget_default=\"1\" on the root; --token-budget=N\n"
        "                               or --max-tokens=N set it explicitly): per-file structural counts survive first, the deep\n"
        "                               detail (caller/co-change lists, per-symbol rows) trims deepest-first, truncated= names what\n"
        "                               was dropped and est_tokens= reports the fit. When even the structural floor of every changed\n"
        "                               file exceeds the budget, the FILES (blast-radius order) are windowed: shown=/capped=/total=/\n"
        "                               next_offset= disclose the cut and next= pastes the next page (--offset=N / --limit=N window\n"
        "                               them explicitly).\n"
        "                               ANCHORING: the BASEREF form diffs against merge-base(BASEREF,HEAD), never BASEREF's tip —\n"
        "                               \"what did THIS work change since it forked\", not \"how do the two trees differ today\".\n"
        "                               base_moved= counts the paths BASEREF moved since the fork that this work never touched\n"
        "                               (excluded, not silently); anchor=\"ref-tip-two-dot\" = no merge-base (unrelated history).\n"
        "                               direction= always names the SIDE you are reading, and a no-ref-work row fires when\n"
        "                               BASEREF's tip IS the merge base -- it carries no divergent work, so every row is HEAD's.\n"
        "    --merge-scout=REF[,REF...]   compare branches before landing: which symbols two refs both touched, and the merge order\n"
        "                               read-only cross-branch overlap: for each REF, the symbols it changed vs its merge-base\n"
        "                               with HEAD (git-archive TEMP copies — never checked out, never mutates a ref); the dirty\n"
        "                               working tree joins as an implicit extra arm. Pairwise: a changed symbol on TWO arms is a\n"
        "                               same-symbol conflict, two arms touching different symbols in the same file is a textual\n"
        "                               risk; <landing order=...> is the fewest-conflicts-first greedy land order (ties: ref name\n"
        "                               asc). An unresolvable REF refuses loudly (exit 1, names the ref) before any archive work.\n"
        "                               ANCHORING: every arm is diffed against its OWN merge-base with HEAD, never against live\n"
        "                               HEAD — a file an arm never opened can never show up because the live line moved.\n"
        "                               head_conflicts= is what that anchor hides, kept as its own row class: symbols this arm\n"
        "                               changed that the LIVE LINE also changed since the arm forked (HEAD is not an arm, so no\n"
        "                               pairwise comparison can see it). Single-root only.\n";

// The third and last block of the catalog, after the --plan-lanes rows.
inline constexpr char kHelpTail[] =
        "    --stray-content[=SUBSTR]   \"where does this content live?\" across every branch — what `git cherry` cannot answer\n"
        "                               \"where does this content live?\" across ALL branches — the question `git cherry` cannot\n"
        "                               answer. Per local ref (SUBSTR filters ref names): the lines its own divergent work\n"
        "                               AUTHORED vs its merge-base with HEAD that the live line does NOT have, and a verdict.\n"
        "                               v=\"unmerged\" = genuinely absent; v=\"superseded\" = the live line removed the SAME base\n"
        "                               code this ref removed, i.e. it re-implemented the work (git cherry still calls that\n"
        "                               commit unmerged, forever); v=\"merged\" refs are omitted. Every row shows its raw\n"
        "                               del=/redone=/sim= evidence, so a verdict is auditable, not a black box.\n"
        "                               v=\"unknown\" (ok=\"0\") = the ref has NO merge-base with HEAD, so it could not be analysed\n"
        "                               at all — a shallow clone (the actions/checkout DEFAULT) puts every ref here. It is NOT a\n"
        "                               claim the work is merged: it is the absence of an answer, counted in its own unknown=\n"
        "                               bucket so unmerged+superseded+merged+unknown always reconciles with refs=, and surfaced\n"
        "                               by --plan as an <undetermined> row rather than silently dropped.\n"
        "                               LIMITS: line-granular, not semantic — a rewrite that shares no deleted base line reads\n"
        "                               as unmerged; binary/oversized blobs are reported diffable=\"0\" with no counts.\n"
        "                               Read-only (cat-file/diff/ls-tree); single-root only.\n"
        "    --plan                     (with --stray-content) which branches still hold real work, and in what order to land them\n"
        "                               (with --stray-content) \"of all my branches, which still hold REAL work, and in what\n"
        "                               order should I land them?\" Selects the refs --stray-content calls v=\"unmerged\", DROPS\n"
        "                               the v=\"superseded\" ones (landing them would re-do work the live line already did —\n"
        "                               the exact waste --stray-content exists to catch), and feeds the survivors to\n"
        "                               --merge-scout's existing pairwise-conflict + fewest-conflicts-first landing-order\n"
        "                               machinery — composition only, neither verb's logic is reimplemented. <ref scouted=\"0\">\n"
        "                               is unmerged work NOT fed to merge-scout THIS run (a cost bound, not a verdict);\n"
        "                               <excluded> names the superseded drops and why. COST: --stray-content is a cheap per-\n"
        "                               blob sweep, but --merge-scout is per-ARM (git-archive + full ingest of each ref's tree)\n"
        "                               — measured 27s for 9 unmerged refs on a 35-branch real C++ repo (~3s/ref). kMaxPlanScout\n"
        "                               (12) bounds it to the top-N unmerged refs BY STRAY SIZE; --detail lifts the bound to\n"
        "                               scout everything. This is an EXPLICIT opt-in \"before you land\" call, not a per-\n"
        "                               question one — the default map's ~0.10s path is untouched. Read-only; single-root only.\n"
        "    --abi                      (with --stray-content) the cross-branch ABI-break gate for a struct that changed shape\n"
        "                               (with --stray-content) the CROSS-BRANCH ABI-BREAK gate `--layout` and `--stray-content`\n"
        "                               each miss alone: a branch that adds one field to a dual-compile uniform struct merges\n"
        "                               textually clean and reads as a harmless \"+1 field\" to a line-granular diff. SCOPE is\n"
        "                               what each ref AUTHORED — the paths `git diff base..tip` reports against its own MERGE\n"
        "                               BASE, never `diff HEAD..tip`. A file the branch never opened cannot be a break the\n"
        "                               branch introduced, and on a long-lived shared tree that one distinction is nearly all\n"
        "                               the noise: measured on a 35-branch C++ repo, 487 drift rows fell to 4 (the rest were\n"
        "                               the live line's own evolution reflected back at the reader). For each\n"
        "                               authored path this runs --layout's OWN field-offset arithmetic lexically on that ref's\n"
        "                               git blob (never indexed) and compares it against HEAD's computed fields.\n"
        "                               LISTED by default: kind=\"drift\" (the byte contract differs — the only kind that exits\n"
        "                               2), kind=\"unknown\" (a ref-side copy this module could not model; its caveats ride along\n"
        "                               in ref_caveat and it is NEVER reported as unchanged), kind=\"absent\" (the ref does not\n"
        "                               define the struct at that path at all).\n"
        "                               EXCLUDED by default, each on its own header counter — add --detail=N to print them:\n"
        "                               kind=\"rename\" (identical slots and field TYPES under different field NAMES: every byte\n"
        "                               stayed where it was, so it is a source change, not a byte-contract one — note a\n"
        "                               same-type field REORDER is lexically indistinguishable from a rename and lands here\n"
        "                               too), kind=\"spelling\"/\"stub\" (--layout's own harmless cases), and kind=\"head-moved\"\n"
        "                               (the ref's copy equals its own merge-base copy, so the LIVE LINE changed, not the\n"
        "                               branch). head_only= counts candidate sites on paths only the live line touched;\n"
        "                               unmodelable= counts sites skipped because HEAD's own copy carries no baseline; rows=/\n"
        "                               shown=/dropped=/excluded= reconcile the body against the sweep (capped=\"0|1\" is the\n"
        "                               tool-wide truncation BIT; dropped= is the count). Nothing is dropped\n"
        "                               without a number. Structs that match are omitted (report only differences); a ref with\n"
        "                               no rows at all counts into quiet=, a ref whose every row is an excluded kind counts into\n"
        "                               excluded_refs= (and prints under --detail=N), and broken_refs= counts REFS (not rows).\n"
        "                               Rows are ranked by SIZE DELTA so the biggest contract break leads, capped at 12 per ref\n"
        "                               with an explicit <more structs=\"N\"/>; --detail=N lifts the cap.\n"
        "                               LIMITS: HEAD's own side is the WORKING TREE's --layout answer, not a re-fetched git blob\n"
        "                               at HEAD's commit (the same scope --layout itself claims); a nested field's OWN type\n"
        "                               resolves through HEAD's copy even when the ref also changed it; the ref-side locator is\n"
        "                               index-free and file-scope (one namespace deep) only, so a struct nested in a class or an\n"
        "                               extern \"C\" block reads absent rather than compared; a HEAD-side struct --layout itself\n"
        "                               cannot model at all (pragma pack, bitfields, ...) has no baseline and is counted in\n"
        "                               unmodelable=, not compared; the authorship anchor is per PATH, so a branch changing\n"
        "                               struct S in one file while the live line changes S's mirror in another is a merge hazard\n"
        "                               only `--layout=S` on the merged result can see. Read-only; single-root only.\n"
        "    --whereis=SYM              find which branch's tree defines or mentions SYM, HEAD first\n"
        "                               which REF's tree defines or mentions SYM — HEAD first, then every local branch, with\n"
        "                               on-head=\"0\" naming the case the verb exists for: content that lives only on a branch.\n"
        "                               Each distinct blob is read ONCE (content-addressed), so N branches cost ~one tree.\n"
        "                               kind=\"def\" on a HEAD row is the PARSED index's answer (head_labels=\"index\"); on another\n"
        "                               ref's row (ref_labels=\"parsed\") it is the same extraction run over that ref's blob, once per\n"
        "                               blob and path, and only for a blob holding a line a loose lexical test calls worth parsing\n"
        "                               (it only CHOOSES blobs): a blob without one reads kind=\"ref\". kind=\"text\" is such a line\n"
        "                               no parse read (<unparsed> counts them; --detail=1 lifts the parse guard), never a def.\n"
        "                               head_labels=\"lexical\" ⇒ HEAD fell back to that lexical test (no indexed def of the name, or\n"
        "                               a working tree that drifted from HEAD). refs_scanned= is the SCAN\n"
        "                               denominator (refs read besides HEAD), not a matched count. Read-only; single-root only.\n"
        "                               A checkout that differs from HEAD is read from disk: each changed path's rows say\n"
        "                               ref=\"worktree\" and replace HEAD's, at= gains +dirty, and worktree= says whether every one was read.\n"
        "                               LIMITS: a TREE scan finds only what some ref STILL carries, so hits=\"0\" alone cannot\n"
        "                               tell a name this repo never had from one it deleted, and content dropped by every tree\n"
        "                               is invisible. Add --with-history: a <fate> row then says v=\"never\" or v=\"removed\"\n"
        "                               with the commit, date and file that removed it. Remote-tracking refs are excluded\n"
        "                               (they mirror local ones); past the refs ~2M tree entries allow (HEAD's tree size; at least 16)\n"
        "                               the newest by committer date are read and refs_omitted= counts the rest (the MCP twin's\n"
        "                               kind=SUBSTR picks which refs are read; --detail=1 reads every one).\n"
        "                               LISTING: by default only the kind=\"def\" (and kind=\"text\") rows are listed and the kind=\"ref\" rows\n"
        "                               counted in one <refs count=N next=...> element, when that page lists MORE definitions\n"
        "                               than the --whereis-listing=all page under the row cap, or the same ones in strictly\n"
        "                               fewer bytes; otherwise every hit is listed. On that page a definition line several refs\n"
        "                               hold (same path, same text) is ONE row with refs=\"N\", and folded= on the root counts\n"
        "                               the rows it stands for (on the first page, shown + more + folded + refs count = hits); listing=all prints each.\n"
        "                               PREVIEW: a line over 300 bytes prints t= as its first bytes (cut on a UTF-8 boundary) plus an\n"
        "                               ellipsis, 200 bytes in all, and the row carries t_bytes= (the whole line's size), when that\n"
        "                               makes the page shorter than the same page whole; <t_cut rows=N next=...> counts them, and\n"
        "                               its next= (--whereis-full-text) replays that page with every line whole.\n"
        "    --whereis-full-text        with --whereis: print every t= line whole (no preview, no t_bytes=).\n"
        "                               The listing, window, rows and labels are the page's own, so the <t_cut next=> of a page\n"
        "                               that printed a preview names it. --detail lifts the preview too, with the row cap and the\n"
        "                               parse guard. Refused without --whereis. MCP: full_text=true.\n"
        "    --whereis-listing=WHICH    with --whereis: which rows to list, defs, refs or all (default: more defs, else shorter).\n"
        "                               The default lists defs when that page lists MORE definitions than all under the same\n"
        "                               row cap (references can fill a capped all page before the branch definitions arrive),\n"
        "                               whatever its bytes; when both list the same definitions, defs only when strictly shorter\n"
        "                               in bytes, else all (a tie lists all). defs lists every kind=\"def\" (and kind=\"text\") row and COUNTS\n"
        "                               the kind=\"ref\" rows in one <refs count=N next=...> element whose next= lists exactly\n"
        "                               them (refs). kind=\"def\" is the parser's label: a definition it does not model\n"
        "                               (define_method, setattr, a name bound by assignment) is a counted ref. With no ref\n"
        "                               row, or no def row (the mentions are then the answer), every hit is listed and the\n"
        "                               root carries no listing=. all lists every row, the whole hit list. shown=/capped= and\n"
        "                               --limit/--offset window the LISTED rows; hits= counts every row. Refused without\n"
        "                               --whereis, and on an unknown value.\n"
        "    --flags[=SUBSTR]           the dark-content dashboard: what is built but switched OFF in this repo\n"
        "                               the dark-content dashboard: what is BUILT but OFF in this repo. Harvests all three gate\n"
        "                               patterns — #ifndef/#define header gates, CMake option(), and getenv() reads — and reports\n"
        "                               gate, kind (compile/cmake/env), default, the size of the code it guards (#if regions and\n"
        "                               their LOC), and its read sites. When a name is BOTH a header gate and a CMake option the\n"
        "                               CMake default WINS (that is what the build actually passes) and both sites are listed.\n"
        "                               A gate whose default IS another gate's name (#define F_WALLS F_ALL) is resolved: it\n"
        "                               inherits the master's default and rolls its guarded size up, so a master switch shows\n"
        "                               <aliases n=..> rather than a misleading loc=\"0\".\n"
        "                               LIMITS: lexical, not preprocessed — a gate computed at configure time or set only in a\n"
        "                               CI script shows its in-repo default, never the value your build used. A gate needs a\n"
        "                               VALUE (#ifndef F / #define F 0) to be a gate: valueless pairs are include guards and\n"
        "                               are excluded, and a gate read as a VALUE (constexpr bool k = F != 0, then if constexpr)\n"
        "                               reports regions=\"0\" honestly — its code is a C++ branch, not an #if region.\n"
        "                               Pair it with --flip=NAME below to size ONE gate instead of listing them all.\n"
        "                               BASH: in .sh/.bash/.zsh every $X / ${X...} expansion is an env read unless the same\n"
        "                               file assigned X before it (X=, export X=, local/declare/readonly, read, for, mapfile,\n"
        "                               getopts, printf -v, ((X=…)); read/select/getopts/mapfile also set REPLY/OPTARG/\n"
        "                               MAPFILE). An assignment takes effect where its command ends; a prefix X=v cmd is not a\n"
        "                               write; a function's local/declare (and any later write of that name in it) hides reads\n"
        "                               only to that function's end (a local run in a child shell, ( local X ), binds nothing\n"
        "                               past that shell, and declare -g writes the global), a write inside $( ) or ( ) only\n"
        "                               to that subshell's end,\n"
        "                               and a write in a pipeline component or a background job (cmd | read X, X=1 &, a piped\n"
        "                               while loop) nothing past its command (after shopt -s lastpipe the pipeline's last\n"
        "                               command runs in the script itself; the scan does not track set -m, under which Bash\n"
        "                               still runs it in a child shell, so its write can hide a later read). Each read row\n"
        "                               carries form= (required\n"
        "                               ${X:?}/${X?}, default ${X:-d}, unset-default ${X-d}, settest ${X:+w}/${X+w} or a -n/-z\n"
        "                               operand of [ / [[ / test, assign ${X:=d}, plain $X),\n"
        "                               colon=1|0 (does an EMPTY value count as unset), default= the literal word, and\n"
        "                               test=n|z; write rows list the name's assignments repo-wide; ambient=\"1\" tags a\n"
        "                               name Bash or the login always sets (PWD, HOME, BASH_SOURCE, RANDOM and the like). A\n"
        "                               shell file whose header is a GENERATED/DO-NOT-EDIT banner is skipped (generated_skipped=N).\n"
        "                               Bash LIMITS: lexical order within one file, no flow — a name set only by eval, by\n"
        "                               printf -v \"$1\", in a function defined below the read, or in a sourced file still reads\n"
        "                               as external (the write rows let a consumer that follows source join them). The call\n"
        "                               rule (#1015, #1082): a read inside a function is hidden when every call of that function\n"
        "                               in the file (at top level, or through callers only called that way) follows one top-level\n"
        "                               write still in effect; a write made inside a function body hides a later top-level read\n"
        "                               only when that function can have run first — its earliest entry, taken over its own\n"
        "                               calls and their callers, against the read. A function never called, or called only after\n"
        "                               the read, stops hiding it; one the scan cannot follow plainly (a redefinition, a nested\n"
        "                               or non-plain name), or one an eval/source may run earlier, keeps today's silence. A name\n"
        "                               mentioned anywhere else (a trap, a string, an assignment) keeps its reads. An\n"
        "                               expansion nested more than 32 deep in another's word is not read past that depth, and\n"
        "                               the root counts such files (nesting_cut=N). A file --flags cannot open or read to its\n"
        "                               end is counted as unreadable=N on the root, and one too big to read (over the crawl's\n"
        "                               --max-file-size, a data lane's own ceiling (YAML 512 KB), or --flags' own 64 MB cap)\n"
        "                               as oversize=N, with oversize_limit= the smallest ceiling that dropped one. JSON over\n"
        "                               its 256 KB ceiling is not counted: no gate is live in a .json file. With either count\n"
        "                               present, gates= is a floor, and dark_gates= and the per-kind counts are incomplete\n"
        "                               in either direction (a declaration in a missing file can reclassify a gate). .zsh\n"
        "                               files are read with Bash's rules (no zsh-only expansion flags), and a script with no\n"
        "                               .sh/.bash/.zsh extension (a bare #!/bin/bash file) is not scanned.\n"
        "                               --flags --json emits the same rows and root counts as JSON, read the same way (raise\n"
        "                               --limit to lift the site cap).\n"
        "    --flip=NAME                (with --flags) the blast radius of turning ONE gate on\n"
        "                               (with --flags) the BLAST RADIUS of turning ONE gate ON: which code becomes live, how\n"
        "                               much, which SYMBOLS hold it, what those transitively reach, and which TESTS cover it —\n"
        "                               the actionable sequel to --flags' list. Reports #if regions AND the C++ branch sites a\n"
        "                               value-style gate governs (constexpr bool k = F != 0, then if constexpr( k )): the\n"
        "                               binding is followed, so the family --flags honestly sizes at regions=\"0\" gets a real\n"
        "                               radius here. Alias chains run BOTH ways — flipping a MASTER rolls up every child that\n"
        "                               #defines to it (<member> rows), flipping a CHILD lights only that child and names the\n"
        "                               <parent> plus the siblings its flip would add. kind=cmake means the switch becomes a\n"
        "                               -DNAME=1 compile definition, so the C++ radius is identical, but it ALSO steers the\n"
        "                               build graph (an if(NAME) target_sources can add whole files) — those CMake sites are\n"
        "                               listed as <c> rows and deliberately NOT followed. kind=env is RUNTIME (runtime=\"1\"):\n"
        "                               there is no delimited region, so the hosts are the symbols that consult the variable\n"
        "                               and every row is conditional at its read. --detail lifts the per-list row caps.\n"
        "                               LIMITS: lexical and single-line, never preprocessed. A binding split across two lines is\n"
        "                               missed, and block comments are only skipped line-by-line. The value lane reads C-family\n"
        "                               source only and treats a file that declares its OWN constant of the same name as\n"
        "                               shadowing the gate's (C++ scoping) — but a third header's same-named constant, included\n"
        "                               rather than redeclared, would still be counted. A lit site inside no indexed def (a\n"
        "                               guarded member field, a file-scope constexpr, a test-macro body) counts into filescope=\n"
        "                               instead of a host. Single-root only (the harvest reads on-disk paths, which a merged\n"
        "                               workspace relabels) — run it per root. Exit 0 always otherwise: a report, not a gate;\n"
        "                               an unknown gate name refuses (exit 1) and names the near-misses.\n"
        "    --layout=STRUCT            show one struct's memory layout — fields in order, with computed offsets, sizes and padding\n"
        "                               the CPU/GPU contract view for ONE struct/class: its fields in declaration order with\n"
        "                               COMPUTED offsets/sizes/padding, every static_assert in the index that mentions it, and\n"
        "                               EVERY same-name definition compared field-by-field (the mirror/stub drift check that a\n"
        "                               dual-compile uniform block needs on every edit). file:name disambiguates a same-named\n"
        "                               struct (like --around/--lego). Exit 2 when the contract is BROKEN: mirror=\"mismatch\"\n"
        "                               (two definitions of the name disagree) or agree=\"0\" (a sizeof tripwire contradicts the\n"
        "                               computed size). Exit 3 when it could not be VERIFIED: a same-name definition's file\n"
        "                               was unreadable when this ran (unreadable=\"N\" on the root), or a C-family file the\n"
        "                               static_assert scan reads was (asserts_unreadable=\"N\"); 2 still wins when a readable\n"
        "                               pair already disagrees. Multi-root aware: the mirror check spans every merged root.\n"
        "                               LIMITS, read them: the offsets are a MODEL, not the ABI — a lexical walk under standard-\n"
        "                               layout assumptions on a 64-bit Apple/LP64 target (natural alignment, interior padding,\n"
        "                               trailing pad to the aggregate's own alignment). It is NOT a compiler: #pragma pack,\n"
        "                               bitfields, virtuals, base classes, nested/anonymous aggregates, #if-conditional members,\n"
        "                               templates, pointer-to-member fields and any field type it cannot size all set\n"
        "                               modeled=\"0\" with a named caveat instead of printing a number, and one unsized field\n"
        "                               un-places every field after it. alignas(N) and attribute packed ARE modelled. Array\n"
        "                               extents and macro type names resolve against the DEFINING FILE's own #define/constexpr\n"
        "                               constants only, and a macro with two definitions is accepted only when both agree on the\n"
        "                               size (the dual-compile half/__fp16 case). Definitions and asserts come from the INDEXED\n"
        "                               C-FAMILY files only (a TypeScript/Swift class has no byte layout) — .metal IS one\n"
        "                               of them (indexed under the C++ grammar, see kLangTable), so a Metal struct's layout is\n"
        "                               modelled like any other C-family aggregate.\n"
        "    --field-affinity[=STRUCT]  find fields that are read together but declared far apart — the cache-locality lens\n"
        "                               the CACHE-LOCALITY lens: which fields are READ TOGETHER but declared FAR APART. Builds a\n"
        "                               static field CO-ACCESS affinity graph (one observation per indexed C-family function\n"
        "                               body) and diffs it against the DECLARED field order and 64-byte cache-line geometry,\n"
        "                               reusing --layout's LP64 offset model. Bare = every aggregate in the repo, ranked by\n"
        "                               separation cost; =STRUCT narrows the report to one. Pairs carry Chilimbi's separation\n"
        "                               weight wt = (64 - dist)/64 (Cache-Conscious Structure Definition, PLDI 1999) — CITED,\n"
        "                               not invented here, along with the affinity graph and the points-to-free access\n"
        "                               enumeration; the advice-not-transform posture is Hundt et al., CGO 2006. Exactly TWO\n"
        "                               findings fire, both with a direction you can defend in one sentence: split-line (two\n"
        "                               fields co-accessed by 2+ functions at wt 0.00, so NO field order puts them on one line)\n"
        "                               and straddle (one co-accessed field crossing a line boundary). ADVICE ONLY: it never\n"
        "                               proposes a reordering and it has no rewrite mode, because pack-tighter/sort-by-size advice is\n"
        "                               NON-MONOTONIC (tight packing can induce false sharing — the reason the Go team keeps its\n"
        "                               own fieldalignment analyzer out of vet and gopls). LIMITS, both in the header: static\n"
        "                               access counts are NOT dynamic frequency, so fns= is a FLOOR of distinct indexed\n"
        "                               functions and w= is a call-graph reachability PROXY (1 + fan-in), never a measured\n"
        "                               count; only dot/arrow member syntax is counted (a bare field name inside its own method\n"
        "                               is indistinguishable from a local); a field name declared by TWO aggregates is REFUSED\n"
        "                               and tallied in amb_skipped= rather than guessed; and all geometry is the LP64 MODEL, so\n"
        "                               a definition --layout marks modeled=\"0\" contributes its affinity graph and NO geometry\n"
        "                               finding. validate= names the instrumented PROFILE_SCOPE whose hardware counters would\n"
        "                               confirm the hypothesis (see docs/FIELDAFFINITY.md for the worked example). C/C++/ObjC\n"
        "                               only. Exit 0 always: a report, not a gate.\n"
        "    --doc-drift[=SUBSTR]       check which of this repo's documented claims are now false\n"
        "                               which of this repo's DOC claims are now false. Verifies the CHECKABLE anchors in every\n"
        "                               markdown file (SUBSTR filters doc paths) against the live index and prints ONLY the ones\n"
        "                               that no longer hold, four kinds: file:line refs (why=\"missing-file\" the path is gone,\n"
        "                               \"past-eof\" the file is shorter than that, \"line-moved\" the line is no longer inside the\n"
        "                               symbol the doc names beside it — got= names the squatter); backticked symbol mentions\n"
        "                               (\"undefined\"); `= N` constants (\"const-value\"); and `[N]` array extents (\"array-extent\").\n"
        "                               LIMITS, stated because a doc-drift verb that cries wolf is worse than none — every lane\n"
        "                               deliberately UNDER-reports. A backticked name is called stale only when it occurs nowhere\n"
        "                               in any non-markdown file as an identifier token, so every library name is silent, and so\n"
        "                               is any repo constant the grammar does not tag as a definition (namespace-scope constexpr\n"
        "                               in C++, for one) — those are counted as unchecked r=\"not-a-definition\", never as drift.\n"
        "                               A number is compared only against a DECLARATION-shaped integer literal (a decl keyword on\n"
        "                               the line, or the name opening it) that the corpus binds UNIQUELY; two values in the tree\n"
        "                               means unchecked, not drift. A `NAME = N` whose NAME appears nowhere in the code is prose,\n"
        "                               counted in prose= and never claimed as an anchor. Symbol mentions inside ``` fences are\n"
        "                               skipped (illustrative code, not claims). checked + unchecked = anchors, always: whatever\n"
        "                               was not proved says so in an <unchecked> row. Read why=\"undefined\" precisely — it says\n"
        "                               the name is defined NOWHERE in this repo, which is not the same as DELETED: in a plan or\n"
        "                               design doc naming work not yet built, that is expected rather than rot. The file:line,\n"
        "                               const and array lanes are the high-precision ones; the mention lane is the weakest —\n"
        "                               --with-history is the fix, splitting it into why=\"deleted\" (history removed the name;\n"
        "                               got= names the commit and date, at= the file) versus unchecked r=\"never-in-history\"\n"
        "                               (this repo never had it, so it is not rot at all).\n"
        "                               DATED RECORDS vs ROT. An audit's finding row and a live map gone stale look identical —\n"
        "                               both are \"the code moved and the doc did not\" — so a failed anchor the AUTHOR DATED is\n"
        "                               split out as kind=\"dated-record\" and counted in dated=, leaving drift= for the LIVE rot.\n"
        "                               drift + dated is every anchor that failed: a record still prints, it is never dropped.\n"
        "                               rec= names the evidence, most specific first: \"line\" (the line itself hedges — an\n"
        "                               at-the-time / as-of-DATE note, or a row opening with an ISO date), \"block\" (the nearest\n"
        "                               heading carries an ISO date), \"title\" (the filename or H1 does), \"stamp\" (a LABELLED\n"
        "                               front-matter self-date: 'Date: …', 'Written …', 'Generated: …').\n"
        "                               WHAT THIS LANE CANNOT DO, because both were measured and rejected: it cannot use git\n"
        "                               history — 90 of this repo's 98 stale file:line anchors were CORRECT at their own doc's\n"
        "                               last commit, audit findings and live design docs alike, because \"was it true when\n"
        "                               written\" is the definition of BOTH a record and rot; and it will not read a bare date in\n"
        "                               the opening prose, which on this repo alone dated three LIVE documents on a day they\n"
        "                               merely mentioned. It reads dating MARKS, so a doc that is obviously an artifact-of-a-date\n"
        "                               to a human but never writes that date machine-readably reports LIVE (this repo has two).\n"
        "                               The bias is one-directional on purpose: a wrong \"record\" hides real rot, a wrong \"live\"\n"
        "                               only over-reports. An inception or freshness date ('opened …', 'Last updated …') is a\n"
        "                               claim the doc is CURRENT and never marks a record.\n"
        "                               NOT CHECKED AT ALL: prose, Status lines, dates, 'N of M done' tallies, and whether a\n"
        "                               code block's body is still correct. Always exits 0 — a report, not a gate.\n"
        "                               Root element carries at=\"<sha>[+dirty][+shallow]\" (omitted on a non-git root) — the commit these\n"
        "                               counts were computed against, so a number quoted from this report stays comparable\n"
        "                               across a HEAD that moves mid-session.\n"
        "    --doc-drift --gateability  turn \"CI stays non-gating\" into a finishable list: which docs still have live failing anchors\n"
        "                               turn \"CI stays non-gating\" into a finishable to-do list: for every doc that STILL has a\n"
        "                               LIVE (undated) failing anchor, prints its path and live=N (how many of its rows a date\n"
        "                               would fix), plus projected_drift= — repo-wide drift= if EVERY listed doc got the fix.\n"
        "                               The fix is always the same one this lane already reads for rec=\"title\"/\"stamp\": an ISO\n"
        "                               date in the doc's H1/filename, or a front-matter self-date line (Date:/Written:/\n"
        "                               Generated:/Recorded:/Reviewed:/Audited:/Authored:). projected_drift= is an UPPER BOUND,\n"
        "                               not a mandate — dating a doc that is genuinely a live/current reference (not a\n"
        "                               snapshot-in-time record) would hide real rot rather than honestly classify it. Requires\n"
        "                               --doc-drift (refused loudly alone).\n"
        "    --with-history             opt in: let --doc-drift and --whereis ask git history whether a name ever existed here\n"
        "                               OPT-IN: let --doc-drift and --whereis ask git HISTORY whether a name was ever in this\n"
        "                               repo, and which commit removed it. ONE `git log -p` walk over everything reachable from\n"
        "                               HEAD, tokenizing removed lines — the pickaxe's semantics without the pickaxe's cost\n"
        "                               (`git log -S` per name is ~126 s at 247 names on a 2900-file repo; this is ~3 s, and\n"
        "                               ~0.8 s on ripwire itself). Off by default because those default paths run in 0.64 s and\n"
        "                               0.15 s. Memoized per (repo, HEAD sha) — a commit is immutable, so the cache cannot go\n"
        "                               stale — and the blob covers the WHOLE repo, so a second question on the same commit\n"
        "                               costs a cache load, and --whereis reuses whatever --doc-drift already built.\n"
        "                               LIMITS: it walks HEAD's own history, so a name that only ever lived on an unmerged\n"
        "                               branch reads as never here (use --whereis's tree scan for that); a deletion performed\n"
        "                               ONLY as a merge resolution is not seen (merge diffs are not walked); and evidence is a\n"
        "                               removed LINE carrying the name, so a name whose last removal was from a doc rather than\n"
        "                               code is reported with that doc as its site. A repo deeper than the walk bound reports\n"
        "                               truncated=\"1\" and answers unknown — never \"never\" — for anything it did not reach.\n"
        "    --plan-lint=FILE           check a PLAN/DESIGN file's structure — never its semantics\n"
        "                               the house PLAN/DESIGN format's STRUCTURE check — never semantics, that stays\n"
        "                               --doc-drift's job. FILE is read directly (like --from-trace's FILE, not through the\n"
        "                               crawled index), so it need not live inside any indexed root. GRAMMAR, narrow and\n"
        "                               opt-in on purpose (real house plans do not converge on one dialect): a card is\n"
        "                               exactly an H3 heading opening with a task id (\"T\" + 1-4 digits + up to 3 letters,\n"
        "                               e.g. T5 / T10 / T7b); a status ledger is exactly one heading (any level) whose text,\n"
        "                               stripped of a leading section mark, reads \"Status\" case-insensitively. A card's\n"
        "                               status is satisfied EITHER by a glyph on the LAST non-blank line of its own body OR\n"
        "                               by a ledger line naming its id (folded by digits — a bare card \"T7\" is also answered\n"
        "                               by a lettered ledger mention \"T7a\"/\"T7b\") that itself carries a glyph; the card's\n"
        "                               own body wins when it has one. A file showing NEITHER an H3 card NOR a ledger heading\n"
        "                               is reported dialect=\"0\" with nothing further checked — not a failing lint, since most\n"
        "                               real plans are exactly that file. Once dialect=\"1\": a card whose status did not\n"
        "                               resolve is status=\"missing\" with why=\"unlaunched\" (a ledger exists and never names\n"
        "                               this id or a lettered sub-task of it — the mid-wave \"this task was never launched\"\n"
        "                               catch), why=\"unresolved\" (the ledger names it with no glyph nearby), or\n"
        "                               why=\"no-glyph\" (no ledger exists in this document at all); an hourglass line whose\n"
        "                               git-blamed commit sits more than stale_commits= commits behind HEAD is stale=\"1\"\n"
        "                               (never claimed outside a git repo — see git=; blames whichever line the status\n"
        "                               resolved to, named by src=\"ledger\" when that is the ledger); a task id named in the\n"
        "                               ledger's own body with no matching card (same digit fold) is a ledger-orphan; a\n"
        "                               literal owed/OWED mention with no check-mark or cross anywhere LATER in the SAME\n"
        "                               document is undischarged (no cross-document tracking — a successor plan's discharge\n"
        "                               is invisible here, a stated limit, and this is substring matching with no semantic\n"
        "                               disambiguation: a doc that merely QUOTES the words reads the same as a real marker).\n"
        "                               Every gating row carries gating=\"1\"; NOT CHECKED AT ALL: whether a card's claims are\n"
        "                               true, any heading level other than three for a card, a ledger heading spelled any\n"
        "                               other way, and a document that uses card headings as plain labels with NO status\n"
        "                               mechanism anywhere (no ledger, no glyph) — every card there reads \"missing\" too, a\n"
        "                               known, disclosed gap. Exit 2 when dialect=\"1\" and gating is non-zero (unlike\n"
        "                               --doc-drift's always-0 report — nothing here has a legitimate \"dated on purpose\"\n"
        "                               reading); exit 0 clean or dialect=\"0\"; exit 1 only when FILE could not be read.\n"
        "    --from-trace=FILE          map a stack trace, sanitizer report or compiler error onto the indexed symbols\n"
        "                               map a stack trace / sanitizer report / compiler-error text ('-'=stdin) onto the indexed\n"
        "                               symbols: table-driven frame extraction (python / asan / node / compiler / generic),\n"
        "                               ranked INNERMOST-first over in-corpus frames only (out-of-corpus frames are listed and\n"
        "                               counted, never ranked). Each frame binds by its own NAME first (resolved_by=\"name\") and\n"
        "                               falls back to the def enclosing its line (resolved_by=\"line\") only when the name is\n"
        "                               absent/unknown/ambiguous — a trace older than the checkout therefore lands on the symbol\n"
        "                               it names, and a name-vs-line disagreement is disclosed as line_encloses=, never silently\n"
        "                               rebound. The counters close: in_corpus = suspects + merged + unresolved, with one\n"
        "                               <unresolved> row per file-matched frame no resolver could place. p= on a frame is the\n"
        "                               TRACE's own path:line; definition sites are the <sigs> l= values. Emits the same bundle\n"
        "                               shape as --for — top suspects' signatures + the innermost in-corpus symbol's FULL body;\n"
        "                               composes with --token-budget, and HONORS --max-tokens=N (it bounds the bodies) — one of\n"
        "                               the six shapes that do, alongside the default map, --recall, --connect, --pr-context and\n"
        "                               --for --detail=N. --top-k is NOT read here (the frame order is the trace's, not a rank).\n"
        "                               TEST-TO-SOURCE HOP: when the innermost in-corpus frame is a TEST symbol — a failing-test\n"
        "                               trace names the assertion, not the subject — a <test_hop> block also serves the source\n"
        "                               symbols reached from it: via=\"callee\" is a real 1-hop call edge into non-test code,\n"
        "                               via=\"basename\" the naming-convention source pair (foo_test.go/foo.go) used only where no\n"
        "                               call edge landed there. Labelled heuristic=\"1\"; the frame map is unchanged and the\n"
        "                               innermost frame keeps rank 1, but the hop rows rank in <sigs> ahead of the remaining\n"
        "                               frames and the top one's body is served beside it. A non-test trace is unaffected.\n"
        "                               Unparseable input refuses loudly (never an empty map).\n"
        "    --run-trace=\"CMD\"          run CMD, then map its failure output onto the code — the whole fix loop in one call\n"
        "                               EXEC-MODE --from-trace — the whole fix-loop entry in ONE call. Runs CMD under `sh -c`\n"
        "                               (the make trust model: your user, your environment, stdin=/dev/null, NO sandbox),\n"
        "                               captures stdout+stderr interleaved, and on a NON-ZERO exit serves the --from-trace\n"
        "                               bundle for the captured text (frames mapped innermost-first, the innermost in-corpus\n"
        "                               symbol's FULL body) plus a token-frugal <lines view=\"relevant\"> cut of the error /\n"
        "                               frame-shaped output lines — shown=/relevant=/total= all disclosed, the cut never\n"
        "                               silent. The command's own exit code is ALWAYS disclosed on <run exit=>; a command\n"
        "                               that exits 0 gets a minimal success record (exit, measured duration_ms, a disclosed\n"
        "                               tail of output) and NO bundle — nothing failed, so there is nothing to map. The <run>\n"
        "                               record and captured lines are MEASURED (not deterministic, not claimed to be); the\n"
        "                               MAPPING of the captured text is byte-deterministic, and the document says which part\n"
        "                               is which. Composes with --token-budget (it bounds the bundle half, like --from-trace);\n"
        "                               --top-k / --max-tokens are not read here. ripwire's exit: 0 = the command succeeded;\n"
        "                               4 = it failed or timed out (the report is on stdout either way); 1 = ripwire itself\n"
        "                               could not spawn it.\n"
        "    --run-timeout=SECONDS      cap --run-trace's command; default 600 s\n"
        "                               cap for --run-trace's command (default 600 s; always disclosed as timeout_s=). A\n"
        "                               command still running at the cap has its whole process group killed and is reported\n"
        "                               timed_out=\"1\" — an honest TIMEOUT, never an empty success. Modifies --run-trace\n"
        "                               only; refused loudly alone.\n"
        "    --note-add=\"TARGET: text\"  pin a note to a symbol or file, committed to .ripwire_notes and resurfaced later\n"
        "                               pin a field note (write-side memory) to TARGET — a SYMBOL in any spelling the read verbs\n"
        "                               resolve (bare name, file:name, Scope::name, the canonical id path::scope::name, or\n"
        "                               @FILE:LINE) or a FILE PATH — in the committed, sorted .ripwire_notes at the repo root.\n"
        "                               A symbol is CANONICALISED to its canonical id on write (the id --for/--expand key notes\n"
        "                               by) and the rewrite is echoed on stderr; a name matching SEVERAL definitions is refused\n"
        "                               naming each, and a name matching NONE is refused with a did-you-mean. A path target is\n"
        "                               written even when nothing indexed matches it (a note on a file you are about to add is\n"
        "                               legal), with a loud stderr warning that it is stored dangling.\n"
        "                               The date is git's committer clock (HEAD), not wall time, so the line is\n"
        "                               deterministic; prints the exact written line. Also STAMPS the writing repo's HEAD sha +\n"
        "                               branch onto the note (a \"done\"/\"fixed\" claim is then anchored to the commit it was\n"
        "                               true at) — a non-git root or an unresolvable HEAD writes the plain unstamped line rather\n"
        "                               than a wrong sha. MUTATES one file; single-root only. text with no causal/decision\n"
        "                               marker (\"because\"/\"chose\"/\"over\"/\"instead\"/etc.) gets a gentle stderr tip toward the\n"
        "                               decision shape — never a refusal, the add always proceeds.\n"
        "    --notes                    list every field note, grouped by target\n"
        "                               list all field notes grouped by target; a target with no matching indexed symbol/file is\n"
        "                               flagged dangling=\"1\" (legal — surfaced nowhere, listed here). Read-only.\n"
        "                               Notes surface automatically as <note d=\"date\" [sha=\"…\" branch=\"…\"]> children on the\n"
        "                               symbols/files that --for and --expand emit (and the MCP for / fetch_body verbs); the\n"
        "                               sha/branch attrs appear only on notes stamped by this version, abbreviated (7 hex) for\n"
        "                               terseness — the full sha lives in .ripwire_notes on disk. An OLDER .ripwire_notes (3\n"
        "                               fields, pre-provenance) reads and surfaces exactly as before, with no sha/branch shown.\n"
        "                               Absent/empty file = zero effect.\n"
        "    --pack-task=\"TASK\"         the whole orientation dance in ONE call, under ONE shared budget\n"
        "                               the budget-shared task bundle: ONE call assembling, under ONE deterministic budget\n"
        "                               (default 16K tokens; --token-budget overrides), the whole orientation dance in FIXED order —\n"
        "                               (1) --for's own 40-row ranked head (its order, its rules; rows past the first ten are\n"
        "                               pointer rows), (2) ONE full body, the key one — the symbol the task names, else the\n"
        "                               top-ranked; every other candidate is a <b next=--expand=...> pointer, (3) that body's\n"
        "                               1-hop caller signatures, (4) field notes, (5) tests_to_run, (6) --for's file-grain tail,\n"
        "                               filled LAST with everything the sections above leave, in FIXED order\n"
        "                               ranking>body>callers>notes>tests>tail. Each section holds a FIXED, up-front proportional\n"
        "                               quota of the budget (rank45/body20/caller8/note2/test5/tail20, percent); an under-spent\n"
        "                               section's leftover quota ROLLS FORWARD to the next section, so a small budget still zeroes\n"
        "                               a section eventually but never past its own fair share. Each section truncates\n"
        "                               rank-adaptively and the header reports EVERY truncation (no silent caps). A tiny budget\n"
        "                               degrades to ranking-only WITH the truncation note. Refuses loudly without a task string.\n"
        "                               FILE VIEW (on by default; RIPWIRE_PACK_FILE_VIEW=0 opts out): when 3 of the top 5 body\n"
        "                               candidates sit in the key body's file, (2) becomes that FILE: verbatim when it fits, else\n"
        "                               whole symbols (key body first, then relevance per token) as whole-line <b lines=> runs,\n"
        "                               each elided stretch a <gap l= e=/>, never a partial line — <bodies file_view=\"1\"><fv conc=>.\n"
        "                               Not with --json/--compress, nor when the key body does not fit or a --given site is in the file.\n"
        "    --partition=N              (with --pack-task, N=2..16) FAN OUT: one shared core plus N per-agent slices, not one bundle\n"
        "                               (with --pack-task, N=2..16) FAN-OUT form: instead of one bundle, emit ONE shared common core\n"
        "                               plus N per-agent slices, so N parallel agents stop re-deriving the same orientation. The\n"
        "                               task's ranked surface is carved along the call graph's own Louvain communities — a partition\n"
        "                               is a union of WHOLE modules (largest-first packing) so it reads coherently; when there are\n"
        "                               fewer modules than agents the widest is cut at its rank median and split=\"K\" says so. The\n"
        "                               core is exactly the anchors a plain --pack-task would have bodied. --token-budget then means\n"
        "                               ONE AGENT's budget (core + its partition; default 6000, not the bundle's 16K), not the\n"
        "                               document's — total_bytes reports the rest.\n"
        "                               Each inner <ctx> is byte-identical to a standalone call with that slice, so an orchestrator\n"
        "                               hands one bundle to one agent verbatim. LIMITS: overlap_mean/overlap_max are pairwise Jaccard\n"
        "                               over the ids each partition NAMES (window + bodies + their 1-hop neighbors) measured BEFORE\n"
        "                               budget trimming — a ceiling, not the trimmed truth; and on a task whose surface sits inside\n"
        "                               one module the split is a rank cut, not a semantic one (read split= and overlap_max before\n"
        "                               trusting the slices). Refuses loudly without --pack-task, or outside 2..16;\n"
        "                               --with-graph does not compose with it (N+1 bundles, no single graph — says so on stderr).\n"
        "    --with-graph               (with --for/--pack-task) append a small Mermaid flowchart of the bundle's top anchors\n"
        "                               (with --for/--pack-task) append a compact MERMAID flowchart of the bundle's top-N (<=8)\n"
        "                               ranked anchors + their 1-hop call edges among themselves — <graph fmt=\"mermaid\"><![CDATA[\n"
        "                               flowchart LR ...]]></graph>, right before </ctx>. Reuses the --mermaid emitter's syntax.\n"
        "                               Costs tokens beyond the sigs it sits next to — worth it only when the reading agent\n"
        "                               renders mermaid natively. Off by default and purely additive: omitted, output is byte-identical.\n"
        "    --export=cc.json[:FILE]    export per-file metrics as CodeCharta cc.json for its 3D city view\n"
        "                               export per-file metrics (loc/symbols/cx/cognitive_cx/fan-in/fan-out/churn) as CodeCharta\n"
        "                               cc.json (apiVersion 1.3) — write FILE or redirect stdout; feeds a CodeCharta 3D city.\n"
        "                               A file in a language this build draws almost no file edges for has fan_in/fan_out only when\n"
        "                               nonzero, and then it is a floor over the resolved edges. An absent one is unknown, not 0.\n"
        "    --batch=FILE               run several lookups in one turn: FILE is newline-delimited `verb:arg` sub-queries\n"
        "                               one-turn context sweep: FILE ('-'=stdin) is newline-delimited `verb:arg` sub-queries\n"
        "                               (for/grep/callers/callees/impact/uses/mentions/analyze/lego/owners/cochange/exemplar,\n"
        "                               path_between:FROM,TO), answered in ONE deduped <batch>; caps at 16 (over-cap = capped=1).\n"
        "                               THE SAME `verb:arg` line is accepted by the MCP `batch` verb's queries array\n"
        "                               (queries=[\"for:parse the config\",\"callers:escapeXml\"]), which also takes the\n"
        "                               {verb, ...args} object form — one grammar to learn, both front doors.\n\n"
        "  self-diagnosis\n"
        "    --doctor                   check the environment: stale binary, grammars, cache health, git, index identity\n"
        "                               environment self-check: binary-vs-PATH staleness, grammar tags.scm compile,\n"
        "                               cache-dir health, git reachability, tree-sitter version, INDEX IDENTITY, and TRACKED-BINARY\n"
        "                               staleness (a committed binary whose last commit is a git-history ANCESTOR of a\n"
        "                               same-directory/same-stem source's last commit — never mtime, which a fresh\n"
        "                               clone stamps at checkout time). \"Dependent source\" is a NAMING heuristic (same\n"
        "                               dir, same filename stem, e.g. tool <-> tool.cpp) — ripwire parses no build\n"
        "                               system, so a binary built from a differently-named or differently-located\n"
        "                               source is silently out of scope, neither flagged nor cleared. Single-root only.\n"
        "                               DIAGNOSTIC, not deterministic (env-dependent by design); exit 0 iff all ok,\n"
        "                               else 1. Root reports <doctor checks=N passed=M ...>; each <c/> child row\n"
        "                               carries the BOOLEAN ok=\"0|1\". passed= is the root's count (it was spelled\n"
        "                               ok= until the vocabulary pass, which collided with the child bool). A FAILING\n"
        "                               row (ok=\"0\") also carries hint=, the derived verdict (which of self=/which=\n"
        "                               is stale and the fix, which grammar(s) failed to compile, why the cache dir\n"
        "                               isn't writable, ...) — a passing row never carries hint=.\n"
        "                               The index-cache row states the INDEX-VERSION CONTRACT — cache_version=,\n"
        "                               parser_ver_lean=, parser_ver_rich=, artifact_arch= — the four numbers that decide\n"
        "                               whether a committed --index-out artifact is reusable at all, and which appear in\n"
        "                               no other output. lean=/rich= then say whether THIS binary can open the artifact\n"
        "                               this root would consume (source=\"auto\" its per-root blob, \"cache-flag\" the file\n"
        "                               you named, \"disabled\" under --no-cache), naming WHICH guard refused it: ok |\n"
        "                               absent | not-regular | unreadable | truncated | not-a-cache | format-version |\n"
        "                               parser-version | artifact-arch | checksum | corrupt-frame. BOTH families are\n"
        "                               reported because a team that commits only the lean artifact gets no warm hit on\n"
        "                               --for/--exemplar/--metrics/--uses. This is a FORMAT verdict about an artifact,\n"
        "                               never a freshness verdict about an index: every invocation re-validates each file,\n"
        "                               so a non-ok lean= costs speed, never correctness — the run cold-parses instead.\n"
        "                               Only an artifact you NAMED with --cache= and this binary cannot read is ok=\"0\"\n"
        "                               (a missing auto blob is the ordinary cold-start miss, not sickness).\n"
        "                               The root carries TWO shas, and they answer different questions: at= is the\n"
        "                               TREE's HEAD (+dirty) right now, built_from= is the commit THIS BINARY was\n"
        "                               compiled from (byte-identical to --version's own built_from=). They differ from\n"
        "                               the moment you commit until the next build — normal, so a mismatch is\n"
        "                               reported, never gated; a stale PATH copy shadowing a fresh build is the\n"
        "                               binary-path row's job and is decided on inode/mtime/size, not on this sha.\n"
        "                               The git-config-trust row reads the checkout's OWN core.fsmonitor as this process\n"
        "                               saw it at startup (fsmonitor=\"hook|builtin|off|unset\"): a HOOK-form value is a\n"
        "                               command git would run on every read-only call ripwire makes, so the process\n"
        "                               appends core.fsmonitor=false to git's GIT_CONFIG_COUNT override for its own git\n"
        "                               children (neutralised=\"1\", and a stderr line carrying git_harden=fsmonitor-hook);\n"
        "                               the boolean forms need no override (neutralised=\"0\"). Independently of this row,\n"
        "                               every git command ripwire runs carries git's no-optional-locks and core.fsmonitor=false\n"
        "                               so no monitor of either form runs for its read-only calls. The same row counts\n"
        "                               the filter drivers the repository's own config defines (filter_drivers=); when\n"
        "                               there are any, filter_scope=\"local|all\" (all: a git older than 2.26 cannot report\n"
        "                               scope, so your own drivers are pinned too) and filter_pinned=\"1\" (every git child\n"
        "                               runs them with an empty command, so files are read as stored; stderr carries\n"
        "                               git_harden=filter-driver) or \"refused\" (a name git's -c cannot spell: git is not\n"
        "                               run at all). Not a verdict on your setup — ok=\"1\" always; the neutralisation\n"
        "                               is the verdict.\n"
        "    --agent=codex|claude       (with --doctor) also inspect that agent's live integration with ripwire\n"
        "                               (with --doctor) also inspect that agent's LIVE CLI-first integration: PATH binary, exact\n"
        "                               installed-skill manifest parity, advisory hook executability, and the secondary\n"
        "                               mcp_servers.ripwire command/--mcp args. Read-only; emits fixed repair commands and\n"
        "                               never prints config contents or shell command lines. Other values refuse.\n"
        "    --skipped                  say WHY a file is missing from the index, and which indexed files it cannot vouch for\n"
        "                               WHY the index does not contain a file, and which files it DOES contain but cannot\n"
        "                               vouch for. <f p= why= bytes=/> per DROPPED file: why=oversize (limit= names the ceiling\n"
        "                               — --max-file-size, or the fixed .json/.yaml config ceilings it does not raise),\n"
        "                               why=excluded (--exclude hit), why=unsupported-ext (ext= has no grammar in this build —\n"
        "                               the class that hides a whole LANGUAGE). <h p= why= err= err_ratio= ws_freq= min_bytes=/>\n"
        "                               per INDEXED-but-suspect file: why=degraded-parse (the parse holds ERROR/MISSING nodes — a\n"
        "                               parser-state fact, never a syntax verdict; nothing dropped) and/or why=minified-suspect\n"
        "                               (min_bytes= bytes sit on minified lines: 1000 B or more of code under 7 % whitespace,\n"
        "                               string and regex literals and comments aside, code files only; on those lines only, nested\n"
        "                               definitions and references are not indexed; the file stays listed and searchable).\n"
        "                               <e x= files=/> per unindexed extension — what the map header rolls up as unindexed=.\n"
        "                               <lang n= files=\n"
        "                               symbols=/> per LANGUAGE this build DID extract from — the mirror of unindexed= (which\n"
        "                               names what it could NOT read at all); sorted files DESC then name ASC, absent means the\n"
        "                               language contributed nothing, never a printed zero; files= is a floor (a file with zero\n"
        "                               extracted symbols is not attributed to any language), symbols= is exact. The root states the\n"
        "                               ACCOUNTING INVARIANT indexed= + oversize= + excluded= = the enumerated candidate\n"
        "                               population, plus unsupported_ext=, excluded_dirs= (SUBTREES --exclude pruned: contents\n"
        "                               UNKNOWN, not zero), pruned_dirs= (SUBTREES this build always prunes by policy — the\n"
        "                               committed noise/vendor/build denylist and any dir holding a CMakeCache.txt — contents\n"
        "                               likewise UNKNOWN; each is rowed bytes=0: why=pruned-package when a build-output name\n"
        "                               (build, dist, out, target, captures) holds its own __init__.py, a real package the denylist\n"
        "                               removed, else why=pruned-dir; --deps and --arch name the packages), degraded_parse=, minified_suspect=, extent_suspect_files= (files holding\n"
        "                               a definition whose extent/scope failed a containment check; the <h> row says\n"
        "                               why=extent-suspect with extent_suspect_syms=), macro_blanked_files= (files whose\n"
        "                               symbols come from a re-parse with semicolon-less member macro invocations blanked,\n"
        "                               or in a Metal source its stage/address-space qualifiers masked;\n"
        "                               the <h> row says why=macro-blanked with macro_blanked=), use_bounds_blanked_files= (Rust\n"
        "                               files re-parsed with precise-capturing use<..> bounds blanked; the <h> row says\n"
        "                               why=use-bounds-blanked with use_bounds_blanked=), unmeasured= (indexed files this run\n"
        "                               never parsed) and the effective ceilings, so a zero-row report still states its\n"
        "                               bounds. rows_capped=\"1\" ⇒ rows are a sample of an exact count. Rows sort by path;\n"
        "                               composes with --max-file-size/--exclude and multi-root (rows carry the\n"
        "                               <label>/<rel> spelling). Read-only; exit 0 always: a report, not a gate.\n\n"
        "  security — scan skill files for injection / exfiltration patterns (exit 2 = CRITICAL, 1 = WARN,\n"
        "                               0 = clean; exit 3 = the path could not be read at all — refused,\n"
        "                               never reported as a clean scan); stdout carries one deterministic\n"
        "                               <skillscan files= findings= verdict=> artifact with an <f p= rule= sev=>\n"
        "                               row per finding (never emitted on the exit-3 refusal path); stderr\n"
        "                               carries the human tally line\n"
        "    --scan-skill=FILE          scan a single skill file before installing (any file, not just .md)\n"
        "                               EXFILTRATE:net-exfil (a network verb plus a $VAR or base64 on one fenced\n"
        "                               line) needs a destination: a verb named but not run, as in command -v curl,\n"
        "                               does not fire. It is CRITICAL only when a credential-shaped source is on that\n"
        "                               line: a credential-named var, an Authorization: header with a var, an env dump\n"
        "                               or a key file. Otherwise it is WARN and the row says why=\"no-cred-source\". A\n"
        "                               sensitive file read fed into an upload (cat /etc/passwd | curl ... @-, curl -d\n"
        "                               @.env ...) is CRITICAL with or without a var: why=\"sensitive-read-upload\".\n"
        "                               A credential var sent by bare curl over HTTP(S) only to localhost, 127/8, ::1\n"
        "                               or a private-LAN host, with no redirect and no relay, proxy, curl-config or\n"
        "                               curl-shadowing (a curl function or alias) signal in the file, is WARN\n"
        "                               why=\"local-dest\". Only a literal URL on the curl line proves a host: a\n"
        "                               $VAR destination is never resolved, so it stays CRITICAL; dest= names the\n"
        "                               hosts proved; owner= names the service a credential var names (still\n"
        "                               CRITICAL). A standalone key=value assignment with a plain path value inside a\n"
        "                               config-language fence (ini, toml, yaml, yml, json, cfg, conf, properties)\n"
        "                               downgrades EXFILTRATE:ssh-aws-creds from CRITICAL to WARN\n"
        "                               why=\"config-assignment\".\n"
        "    --scan-skills[=DIR]        scan a skills directory before installing — every text file, .md and .sh alike\n"
        "                               scan DIR (or .agents/skills/ + ${CLAUDE_CONFIG_DIR:-~/.claude}/skills/ + ${CODEX_HOME:-~/.codex}/skills/).\n"
        "                               EVERY text file, .md and .sh alike — a skill dir's executables are the\n"
        "                               files most worth scanning. skipped= counts what it could not scan\n"
        "                               (binary content, or unreadable); denylisted subtrees (.git, node_modules,\n"
        "                               build, ...) are not descended and the stderr tally says how many.\n"
        "                               The bare form never reads a positional root: one that is not the current\n"
        "                               directory is refused (exit 3, use --scan-skills=DIR), and its answer names\n"
        "                               the directories it walked in dirs=\n"
        "    --force                    (wrap) proceed even if CRITICAL findings are found\n\n"
        "  knobs / modes\n"
        "    --rank-by=pagerank|authority|hub|rrf|churn|churn-decay   choose the ranking signal: structure, authority, hub, fusion or churn\n"
        "                               ranking signal (churn = git change-frequency prior, and\n"
        "                               stamps its own map with rank_by/window/at so it cannot pass for the structural one;\n"
        "                               churn-decay = the same prior with each commit weighted 0.5^(age_days/90) instead of\n"
        "                               counted equally, so recent edits outweigh old ones. Its age clock is HEAD's OWN commit\n"
        "                               timestamp, never the wall clock, so the default (whole-history) run is byte-stable for a\n"
        "                               fixed tree; the half-life is disclosed in window=. default pagerank)\n"
        "    --in=DIR                   (with --rank-by=churn-decay) scope the recent-changes block to one directory\n"
        "                               DIR is root-relative and must be an existing directory under the root (db, src/util;\n"
        "                               a trailing slash is ignored; absolute paths and '..' are refused). The global <recent>\n"
        "                               block stays exactly as without the flag — a change outside DIR is still answered — and a\n"
        "                               SECOND block <recent scope=\"DIR\" n= of=> follows it with DIR's files only, p= spelled\n"
        "                               root-relative exactly as the global block spells them, same order (newest commit first).\n"
        "                               It pages: 40 rows by default, then capped=\"1\" has_more=\"1\" next_offset=N offset=M\n"
        "                               limit=L and a pasteable next= (--offset=N continues, --limit=N sets the page size). The\n"
        "                               block's of= IS its total, so the paging half carries no total=. next= replays THIS run's\n"
        "                               own corpus and window flags (the crawl shapers and the history window), so the page it\n"
        "                               names is a page of the same answer; a presentation flag is not replayed, since it cannot\n"
        "                               move of=. next= is absent when that invocation would exceed 120 bytes, and has_more= still\n"
        "                               says the page exists. The scoped block rides exactly\n"
        "                               when the global one does: absent means no history was mined, n=\"0\" means none of DIR's\n"
        "                               files was touched. merge_bombs_skipped= stays on the GLOBAL block only — it counts the\n"
        "                               window's skipped commits, not DIR's. The symbol map collapses to a disclosed stub\n"
        "                               <symbols stubbed=\"1\" would_show=N next=/> — the map was not asked for and was not ranked\n"
        "                               at all (so the header carries no pr_iters=); would_show= is that same run's own shown= —\n"
        "                               symbol DEFINITIONS, counted individually exactly as shown= counts them, so the rows that\n"
        "                               run prints follow from rows+sum(overloads-1)=shown — and next= fetches them.\n"
        "                               DIR is validated against the CRAWL,\n"
        "                               not only the filesystem: a case-folded name, a symlink alias and a subtree --exclude\n"
        "                               dropped are refused rather than answered with an empty block. REFUSED, exactly: beside any\n"
        "                               flag that answers instead of the scoped map (a report verb, a map-diff run, a body rider,\n"
        "                               a doctor/batch/server run), under multi-root, beside a --top-k of any value (the map it\n"
        "                               sizes is the stub), and beside --json. COMPOSES with --limit/--offset, which page the\n"
        "                               scoped block, and with the byte budgets, which shape the document that is emitted.\n"
        "    --format=xml|columnar|rows|lines   choose the output shape for the flat list verbs\n"
        "                               output shape for the FLAT list verbs (--callers/--callees/--uses/--impact):\n"
        "                               xml (default, byte-identical) or columnar (a <paths> table + parallel arrays: fields=\n"
        "                               path,name,line,kind on --callers/--callees/--impact, path,line,role,in_id on --uses —\n"
        "                               the emitted block's own legend states the zip/n=/&#44;-escape contract;\n"
        "                               ~15-60% fewer tokens on multi-row results, by de-duplicating the repeated per-row markup + paths; results of a few rows\n"
        "                               can be LARGER — the paths/cols scaffold has a fixed cost). rows is an alias\n"
        "                               for columnar. Any OTHER verb refuses (exit 1) — it has no row list to re-encode. Map is\n"
        "                               unaffected. More than 16 declined call sites (<dc>) ride as ONE <dcols> block of the same\n"
        "                               parallel arrays (path indexes <paths>); 16 or fewer stay rows.\n"
        "                               lines — one record per result, for scripts and agents that read with grep/awk/split rather than an XML parser, on\n"
        "                                 the ten row verbs: --for, --callers/--callees, --defs, --impact, --uses, --grep, --exemplar, --quality-delta,\n"
        "                                 --test-gate, --expand.\n"
        "                                 The default page is produced first and re-encoded, so the rows, their order, the paging and the exit code are the\n"
        "                                 page's. Grammar:\n"
        "                                   #VERB k=v …                      the answer's facts (has_more, next_offset, stop, page, pages, totals …)\n"
        "                                   #SECTION k=v …                   a section's own facts, when it has any\n"
        "                                   LOC SYM ROLE [k=v …] [| TEXT]    one per result row; TEXT is the first line of the signature, hit or body\n"
        "                                   <TAB>text                        the rest of that row's text\n"
        "                                   #also NAME ARGV                  a section's own follow-up call\n"
        "                                   #next ARGV                       the page's next=, always last (it keeps --format=lines)\n"
        "                                 LOC is path:L-E, or path:L when neither the page nor the index knows the end, or path for a file row. A token\n"
        "                                 holding a space, tab, quote or newline is double-quoted with \\\" \\\\ \\n \\t escapes. ROLE names what the row is:\n"
        "                                 caller callee def reach file importer use:ROLE hit declined exemplar body reg:KIND imp:KIND stale:KIND untested\n"
        "                                 test skip hop sym. A row with no location of its own (a stale ack the tree no longer names) has LOC -. A row whose\n"
        "                                 name resolves to several definitions keeps them as lines=L1,L2,… and LOC path.\n"
        "                                 --impact's folded rows 11-40 are unfolded, one reach record per name. A median ~0.5x the page's bytes. Refused\n"
        "                                 (exit 1) beside --json, --format=columnar|candidates, an asked --legend=, --rows=elements, a server mode, and on any\n"
        "                                 other verb.\n"
        "    --format=candidates        (with --for/--query) a flat top-K export for an external reranker\n"
        "                               (with --for/--query) a FLAT top-K export for an EXTERNAL reranker: one\n"
        "                               <cand r= s= n= id= k= p= l=><sig>..</sig></cand> row per result — identity + score +\n"
        "                               signature only, no lens/quality extras, no doc bodies. Composes with --top-k.\n"
        "    --legend=full|compact|dict|last|first legend posture for every XML verb — compact is the default; dict drops the\n"
        "                               prose for a pointer; full restores the long form; --for answers ANSWER-FIRST and in\n"
        "                               pages by default (last spells that; on every other XML verb last moves the legend after\n"
        "                               the rows, nothing else); first is the legend-first order, unpaged\n"
        "                               --legend=dict (item D, 2026-11-17) drops the prose legend of ONE TIER — the core plus\n"
        "                               this answer's own verb pack — and names that tier: every root attribute stays exactly\n"
        "                               where it was, and legend=\"dict\" dict=\"ripwire --legend-dict=KEY\" dictv= is added, so one\n"
        "                               bounded read (1.5-3.8 KB, not the 131 KB dictionary) resolves everything it left out and\n"
        "                               its line 1 carries the have= for your next call. A definition outside that tier stays in\n"
        "                               the answer. Until 2026-11-18 it dropped ALL 1,157 definitions and pointed at the whole\n"
        "                               dictionary, which read 577 B SHORTER than the honest answer on cpython\n"
        "                               --impact=PyObject_Str (7,219 B against 7,796 B) — bytes borrowed from the reader at 34x.\n"
        "                               Cannot combine with --legend-have=: that is two postures for one answer. Lossless — 79 of 79 reduced\n"
        "                               answers byte-identical outside the legend, -8.7% to -57.6% by verb. It is OPT-IN\n"
        "                               rather than the default because the default flip reds 89 gates on one contract (every\n"
        "                               attribute defined in ITS OWN answer's legend); the dictionary-backed contract lands\n"
        "                               first. Measured first: the legend is\n"
        "                               531..4,305 B per answer (median 1,796) — a near-FIXED tax, 14.0% of a --for bundle but\n"
        "                               62.6% of a --whereis answer — and 93% of every clause emitted had already been sent to\n"
        "                               the reader. At a 2 KB budget it cost 36 points of symbol-grain completeness and ALL of\n"
        "                               the item grain's. --legend=compact is the OPT-OUT and reproduces the pre-item-D default\n"
        "                               byte for byte; nothing is dropped from an answer, only the prose that repeats itself.\n"
        "                               output legend posture for EVERY XML verb. compact: the legend is a\n"
        "                               FIXED ~3 KB of prose per call in its full form, so its share is a function of ANSWER\n"
        "                               SIZE, not of the verb: at least 40% of a small --callers/--uses/--impact/--affected\n"
        "                               answer (and more on --callees and --edit-check), a little of a large --for bundle —\n"
        "                               and the callers who pay it are agents, scripts and harnesses making repeated calls.\n"
        "                               READING ONE MAP AS A HUMAN, or need a definition's reasoning (a term you do not\n"
        "                               recognise, a floor or cap explained)? pass --legend=full: it restores the full prose\n"
        "                               legend, byte-identical to the default of 0.6.1 and earlier. compact keeps every row\n"
        "                               byte and every data/completeness attribute (counts_floor= capped= shown= total= has_more=\n"
        "                               next_offset= est_tokens= at= root= graph_ambiguous= …), adds a versioned schema id\n"
        "                               on the root (schema=\"ripwire.<verb>/v1\") and replaces the explanatory prose with\n"
        "                               ONE legend defining exactly the attributes the answer carries — the meanings live\n"
        "                               here and in the full legend. An --impact answer carries its coverage page (stop=, covered_d=;\n"
        "                               --exploratory-stop) in both postures. DATA comments stay (the map header, pack-task's\n"
        "                               body-omitted rows, +more). Per call this drops 2.8-5.8 KB on the navigation verbs\n"
        "                               (--edit-check's legend 7.4 KB -> 0.9 KB). --for compacts too (ripwire.for/v1 header);\n"
        "                               under --token-budget it never costs a row --legend=full would keep, unless its\n"
        "                               own header is the larger one and the row pays for <sigs next=> to fit. The MCP twin\n"
        "                               is the argument legend, compact by default there as well, legend:\"full\" restores\n"
        "                               the prose. Runs with nothing to compact ignore the default; an ASKED --legend=compact\n"
        "                               refuses there, naming the verb: prose/markdown/JSON answers (--situ --recall --report\n"
        "                               --mermaid --html --plan-lanes --sarif --eval* --json), where --legend=full is a no-op,\n"
        "                               and the writers and servers (edit verbs, --note-add, --quality-baseline/--quality-ack,\n"
        "                               --index-out, --export, the server transports), which refuse either posture.\n"
        "                               ref is the MCP server's SESSION posture, not a CLI one: once a session reads the\n"
        "                               resource ripwire://legend-dict, answers list rows first, carry each definition once\n"
        "                               per session and end with <about legend=\"ref\" dict= dictv=/>. A CLI run has no\n"
        "                               session to hold a definition, so --legend=ref refuses; --legend-dict prints them all.\n"
        "    --page-bytes=N[:K]         (--for or the bare map; 0 with --lint/--expand/--grep/--clones) the page size of the answer-first\n"
        "                               --for answer: 12000 by default, 0 = the whole answer in one call. The answer is rendered\n"
        "                               whole and cut at row boundaries into pages of about N bytes; the root says page= pages=\n"
        "                               withheld_bytes= and next=,\n"
        "                               which is this flag with :K, the next page. Page 1 of the default keeps the CORE legend\n"
        "                               after its rows (theta5: the schema comment cut to <= 1 KiB, naming --legend=last for the\n"
        "                               full one, plus a short comment defining every paging/act attribute: page= pages=\n"
        "                               withheld_bytes= continued= deferred= next= root= at=, the act line's read=, demote) and\n"
        "                               spends the freed bytes on <tail> rows, never growing past the full-legend page 1;\n"
        "                               --legend=last, MCP and RIPWIRE_NO_CORE_LEGEND=1 keep the whole legend there. A later page\n"
        "                               re-sends none and ends <about legend=\"ref\" have=\"page1\"/>.\n"
        "                               PAGE BUDGET (SIZE-PAGE): a PAGED answer's budget_bytes= caps EVERYTHING its page 1 serves\n"
        "                               (root, rows, legend, the question-sites block). At the default page size a question that\n"
        "                               asks where a name it names is defined, who calls it, where a quoted text is raised or what\n"
        "                               nothing calls is capped at 7000 (CLASS-BUDGET); any other question at the page 1 served\n"
        "                               without that cap. A page over 7000 keeps only the pointer to the full legend\n"
        "                               (--legend=last), then serves its bodies as pointer rows, then moves rows from its end to\n"
        "                               the next page; a page within it is served as without the cap. RIPWIRE_CLASS_BUDGET=0\n"
        "                               makes every cap the page 1 served without it, so no row leaves.\n"
        "                               RIPWIRE_PAGE_BUDGET=0 turns both off (the answer before them, byte for byte); 1-100 = that\n"
        "                               percent of the page 1 served without it, >100 = that many bytes.\n"
        "                               INLINE CAP: when stdout is a pipe or a file, page 1 at the default page size holds at most\n"
        "                               28000 B (an agent harness shows about 30000 inline); a --legend=full answer past it is served\n"
        "                               answer-first in pages (--legend=full --page-bytes=12000:K). RIPWIRE_INLINE_CAP_BYTES=0 off.\n"
        "                               --legend=full grows only the legend: a --for answer over its class cap (7000 or 10000) is\n"
        "                               served the default page, byte for byte, and one within it the full-legend answer.\n"
        "                               Every page's rows, joined, are the whole answer's rows byte for byte. --legend=first\n"
        "                               (legend-first, unpaged) and --token-budget= (a shed, not a page) do not page.\n"
        "                               ROWS AS LINES: the answer-first answer serves the rows of <sigs> and <tail> as text lines in\n"
        "                               one CDATA per section, defined by its own legend: 'P:L-E N k=v.. | SIG' is a <d> row (path,\n"
        "                               first-last line, name, its other attributes, signature), 'P SYMS' a <t> row, and a line\n"
        "                               starting with < is the row verbatim; a sigs row whose rank is the previous row's + 1 spells\n"
        "                               no r= (<sigs rseq=\"1\">). Lossless, applied to each page after it is cut (the page size and\n"
        "                               est_tokens= count the element form, an upper bound). RIPWIRE_NO_ROWLINES=1 serves the\n"
        "                               elements (the A/B handle); --legend=first, --json and MCP for are not in this form.\n"
        "                               --page-bytes=0 on an answer over the 24,000-character OUTPUT CEILING (the agent harness's\n"
        "                               ~30,000-character inline limit less a fifth) prints one stderr line naming its size first.\n"
        "                               THE BARE MAP pages the same way: over the ceiling it is cut between its file groups and\n"
        "                               inventory rows into 24,000 B pages (page= pages= withheld_bytes= has_more= next=|page_next=);\n"
        "                               --page-bytes=N sets that size, :K a page, 0 the whole map. Beside a report verb, refused.\n"
        "                               --page-bytes=0 IS THE WHOLE ANSWER on every verb that pages: --for, the bare map, --lint\n"
        "                               (every finding; with --offset=K, every one from K), --expand (every body uncut), --grep\n"
        "                               (every match) and --clones (every clone group). Those four page by their own unit (next=;\n"
        "                               --expand's unserved_next=, which past 16 definitions is --offset=K, the first K skipped), so\n"
        "                               beside them it takes 0 only, and not with their own size (--limit=N, --pack-budget-bytes=N).\n"
        "                               Over the ceiling: the one stderr line.\n"
        "    --rows=lines|elements      (with --for) the form of the <sigs> and <tail> rows: lines, the default, is ROWS AS LINES\n"
        "                               above; elements is one XML element per row as 0.6.x served them, byte for byte the\n"
        "                               answer lines decodes to. The flag decides over RIPWIRE_NO_ROWLINES in both directions;\n"
        "                               any other value, or the flag without --for, is refused. ripwire --version says which\n"
        "                               form this binary serves by default in this environment (rows=).\n"
        "    --bodies=inline|pointer    (with --for) the form of the bodies on the answer's FIRST page: inline, the default, serves\n"
        "                               each body's text; pointer serves each one (fold, key, slice member, follow) as the skip row\n"
        "                               that names it, <skip p= n= l= e= bytes= next=>, l..e its source lines, next= the --expand\n"
        "                               that serves it, and the page ends at the row it ended at with the bodies (no later row moves\n"
        "                               up). Its root says body_form=\"pointer\". Later pages, routed answers, --token-budget,\n"
        "                               --expand, --pack-task and MCP keep their bodies. The flag decides over RIPWIRE_BODY_POINTERS\n"
        "                               in both directions; any other value, or the flag without --for, is refused.\n"
        "    --answer-grade=on|off      (with --for, --callers, --defs or --grep) the report-only set= grade, on by default: on a\n"
        "                               --for answer's callers and definitions blocks and its tiny page, on the callers verb's root,\n"
        "                               each defs <name>, and the grep root (complete=\"1\" is set=\"exact\"). set=\"exact\": the block\n"
        "                               is the whole set in the indexed tree; set=\"floor\" why= unproven=: at least these;\n"
        "                               set=\"ranked\": a ranked search. The root's class=\"where-defined\" or class=\"who-calls\"\n"
        "                               answer= grade= when the question asks where a name is defined, or who calls a function the\n"
        "                               answer bound. off prints none of them, the rest byte for byte the same. The flag decides\n"
        "                               over RIPWIRE_ANSWER_GRADE=0|off in both directions. An answer a --token-budget shed, and one\n"
        "                               whose grade would pass its page cap or token limit, is served ungraded. --json and\n"
        "                               --format=candidates carry no grade: --json refuses the flag, --format=candidates refuses on.\n"
        "    --def-sigs=on|off          (with --defs or --for) the signature line, on by default: sig= on each --defs row, and\n"
        "                               \" | SIG\" after a named definition's line on a where-defined question's tiny page; the\n"
        "                               signature up to its body, whitespace folded, cut with an ellipsis past 90 bytes. off prints\n"
        "                               neither, the rest byte for byte the same. The flag decides over RIPWIRE_DEF_SIGS=0 in both\n"
        "                               directions.\n"
        "    --qsubject=on|report|off   (with --for) what the question asks about, read from its words, on by default: the\n"
        "                               subject= on the root of page 1, and the route reads it. A symbol the index resolves is\n"
        "                               printed as a selector; subject_type=literal|file|glob marks a quoted text, a file or a\n"
        "                               name pattern instead; subject_multi=\"1\" marks a question that asks for every definition.\n"
        "                               A routed answer carries them on <route>. On, a question that asks where a plain-named\n"
        "                               subject is defined is answered by the defs verb, one that asks where a quoted text is\n"
        "                               produced by the grep verb, and the call-graph routes take the subject, not the last\n"
        "                               backticked name. report prints subject= and routes as before. A page with no room for\n"
        "                               subject= under its budget_bytes= goes without, and a --token-budget answer carries it\n"
        "                               only when the budget fits the whole answer. off prints none of it and routes as before.\n"
        "                               The flag decides over RIPWIRE_QSUBJECT (0 or off, report) in every direction; any other\n"
        "                               value, or the flag without --for, is refused.\n"
        "    --skeleton=on|off          (with --for) answer a subject-less whole-repo orient question with its directory skeleton\n"
        "                               (on by default): a question such as \"map of the codebase: main subsystems, key files,\n"
        "                               entry points\" gets page 1 as one row per directory of production code, its files\n"
        "                               most-called first and its lead files' top symbols, in about 4.5 KB; a directory that\n"
        "                               holds a large share of the code is split into its call-graph clusters. The root's next=\n"
        "                               is the ranked answer instead. off serves the ranked answer, byte for byte. The flag\n"
        "                               decides over RIPWIRE_SKELETON=0 in both directions; any other value, or the flag\n"
        "                               without --for, is refused.\n"
        "    --lookup-stop=on|off       (with --for, --callers, --defs or --grep) the stop page, on by default: an answer whose set\n"
        "                               is set=\"exact\" says so in stop= on its root and drops what reads as \"keep looking\" (on the\n"
        "                               callers verb the repo-wide gauges, counts_floor=, hop_tested=/hop_untested= and next=; on\n"
        "                               the defs verb next=; on the grep verb a next= that continues the scan, never one naming\n"
        "                               another verb; on a where-defined question's tiny page the act line, <more>, confidence=\n"
        "                               and the question-sites block). Never on a floor, a window cut or a row by name\n"
        "                               alone; --legend=full serves the same page. off serves every answer byte for byte as\n"
        "                               before. The flag decides over RIPWIRE_LOOKUP_STOP=0 in both directions.\n"
        "    --exploratory-stop=on|off  (with --impact, or a --for question routed to it) the coverage page, on by default: the\n"
        "                               file rollup says covered_d=K when every file of the reach within K call hops is a row, and\n"
        "                               stop= on the root says what the page covers (every reaching function, every reaching file,\n"
        "                               or every file within K hops). Never when a caller may be missing (declined calls, value\n"
        "                               uses, interface contracts, slot or pattern dispatch, unproven definitions, a hedged ring),\n"
        "                               or on a file selector. off serves every answer byte for byte as\n"
        "                               before. The flag decides over RIPWIRE_EXPLORATORY_STOP=0 in both directions.\n"
        "    --no-verb-route            (with --for) never ROUTE: a bare --for whose text names a symbol in backticks and asks who\n"
        "                               calls it, where it is used, what it reaches or what breaks is answered by --callers /\n"
        "                               --uses / --impact, the route disclosed as the root's first child <route … next=>; files\n"
        "                               naming it only as text follow as <text_only> rows; warn=1 there carries the first --for\n"
        "                               page too. This flag is that next=: the ranked --for answer, unrouted.\n"
        "    --explain-model[=stage2|ltr] print a learned table compiled into this binary: features, then every tree as if/else\n"
        "                               The whole table as one XML document (schema ripwire.explain_model/v1; xmllint --format\n"
        "                               indents it): sha= the digest of the table text it was generated from, the training note,\n"
        "                               the leaf scale, the neighbourhood it scores and the switches that turn it off or swap it;\n"
        "                               each feature with what it measures, how many nodes test it and its swing (how far it\n"
        "                               moves scores; unused=1 when no node tests it); then every tree, a node as <if f= le=>\n"
        "                               then <else>, a leaf as its value and its exact fixed-point integer. Bare: stage2, the\n"
        "                               --for stage-2 table; =ltr the learned rerank before it. Answered wherever it stands;\n"
        "                               nothing else runs.\n"
        "    --legend-dict[=core|KEY]   print the legend dictionary, or one TIER of it to hold with --legend-have=\n"
        "                               Bare: the whole dictionary the MCP server serves as ripwire://legend-dict/full, one\n"
        "                               definition per line, headed by its dictv= (FNV-1a 64 of the lines). =core: the 13\n"
        "                               definitions every ref answer leans on (about 1.5 KB). =KEY, a schema key such as callers\n"
        "                               or impact: the core plus that verb's PACK, the definitions at least a third of its\n"
        "                               measured answers carried (+0.4 to +3.5 KB; census=0 means none was measured and the text\n"
        "                               is the core alone). Line 1 of a tier carries have=, the value --legend-have= takes; it\n"
        "                               hashes exactly the entries= lines after it. =tiers lists every tier (name, have=,\n"
        "                               entries, bytes, census); =roster the completeness attributes the dictionary defines;\n"
        "                               =index every entry by what it defines; =seen reads answers on stdin and prints the\n"
        "                               hashes of the entries they carry, the lines --legend-seen=FILE takes. Answered wherever it\n"
        "                               stands; nothing else runs.\n"
        "    --legend-have=HAVE[,HAVE]  say which legend tiers you HOLD; their definitions are left out of the answer\n"
        "                               you HOLD those legend tiers: every line `ripwire --legend-dict=core` (or =KEY) printed,\n"
        "                               read by you. HAVE is the have= on that text's line 1; several join with commas. The\n"
        "                               answer takes the ref posture: rows first, the root unchanged, a closing <about\n"
        "                               legend=\"ref\" have=\"core\" …/> naming what was assumed. A definition you hold is left\n"
        "                               out; one you do NOT hold stays in THIS answer, in a comment after its rows — nothing is\n"
        "                               ever left to a dictionary you were only pointed at. The flag is an ASSERTION the binary\n"
        "                               cannot check: have= echoes argv, not receipt. Measured on 453 answers of 12 verbs, five\n"
        "                               corpora: the core repays in 11 calls (9 over the 388 that are not --for); a pack within 3\n"
        "                               calls of its verb; core + the verb's pack keeps 86 % of what holding everything saves.\n"
        "                               --for answers are not reduced (0 of 65), and say so on stderr. Under about 10 calls pass\n"
        "                               nothing. REFUSED: an empty value; any value that is no tier of this binary, even beside\n"
        "                               a valid one; --mcp/--listen/--lsp; --legend=full. The whole dictionary's dictv= is a\n"
        "                               valid HAVE too (have=\"full\"), about 180 KB (about 130 calls to repay, measured at 131 KB).\n"
        "    --legend-seen=FILE         leave out the legend definitions FILE says you already hold\n"
        "                               FILE: one entry hash per line (16 hex), the hashes `ripwire --legend-dict=seen` prints for\n"
        "                               answers you RECEIVED (stdin; their comments, CDATA skipped) — append them as you go:\n"
        "                               `ripwire . --for=Q | tee -a seen.log`, then `ripwire --legend-dict=seen <seen.log >seen.txt`.\n"
        "                               An answer loses exactly the definitions FILE holds, from its top-level comments (--for's\n"
        "                               trailing legend included); rows, CDATA and every root attribute but est_tokens= (repriced)\n"
        "                               are byte-identical, and a comment `legend-seen: N definitions you hold were left out`\n"
        "                               marks where, with the dictv= of the dictionary holding them. A hash is of the definition's TEXT, so one from another build only matches\n"
        "                               an unchanged definition. FILE never refuses: missing, unreadable, over 4 MiB or holding a\n"
        "                               line that is no hash, the answer is served whole and stderr says so. Same argv + same\n"
        "                               FILE bytes = same answer. REFUSED: an empty value, --legend-have=, --legend=full|dict,\n"
        "                               --mcp/--listen/--lsp. hooks/ripwire-legend-seen.sh keeps FILE for a Claude Code session.\n"
        "    --json                     emit JSON instead of XML; keys mirror the XML attribute names one to one\n"
        "                               machine-parseable JSON instead of XML, keys mirror the XML attr names 1:1. Every\n"
        "                               ROOT attribute survives; a verb that serves fewer SECTIONS than its XML form NAMES\n"
        "                               them in lens= on the root (--for --json: lens=\"compose,lego,routes,docs\" — their\n"
        "                               *_total counts are there, their rows are not) — supported for the default map,\n"
        "                               --for, --pack-task, --callers/--callees/\n"
        "                               --impact, --quality-delta, --test-gate, --metrics, --flags (the CI/scripting verbs), plus\n"
        "                               --plan-lanes and --dump-graph which are JSON-native. That set is an ALLOW-list: every other verb (and --format=columnar/candidates, --detail,\n"
        "                               --map-diff, --scip composed with it) refuses loudly on stderr + exit 1 rather than\n"
        "                               silently falling back to XML — a verb added tomorrow refuses by default.\n"
        "                               Deterministic: same 2-run byte-diff + stable key order contract as the XML.\n"
        "    --limit=N --offset=M       paginate a high-cardinality verb\n"
        "                               paginate a high-cardinality verb. HONORED by: --deps --callers --callees --tree\n"
        "                               --lint --hotspots --clones --cochange --owners --communities --community --doc-drift\n"
        "                               --whereis --grep/--regex --match --pattern --impact --uses --exercises --seams\n"
        "                               --zoom --external-surface --dead-code --mentions --graph-query --stray-content\n"
        "                               --test-gate --biggest-first --ensemble --quality-panel --context-ratio\n"
        "                               --nonlocal-state --comment-coherence --naming-consistency --safe-delete --pr-context\n"
        "                               --edit-check --flags --situ --for --lego --defs.\n"
        "                               Emit at most N rows, skipping the first M; N overrides the verb's own display cap\n"
        "                               (40 hotspot files, 30 co-change pairs, 60 whereis hits, 100 grep/match hits, 40\n"
        "                               impact rows, 20 seam pairs, 40 readability rows, 40 ensemble symbol rows, 40 context-ratio\n"
        "                               symbol rows, 40 nonlocal-state rows, 200 graph-query rows / --top-k, 40\n"
        "                               unflagged --edit-check caller rows, 8 --flags read sites per gate, 25 --flip\n"
        "                               context rows per listing, 8 --situ changed rows, 8 blast-radius files and 8\n"
        "                               co-change partners).\n"
        "                               A verb NEVER pages the rows that ARE its answer: --edit-check's flagged callers,\n"
        "                               --flip's and --situ's tests-to-run rows and --flags' gate rows ride every page in\n"
        "                               full, and every verdict/count attribute is computed over the full set first.\n"
        "                               With --offset alone (no --limit) the verb's own default page size applies and\n"
        "                               the root discloses limit=\"0\" — on OUTPUT that 0 means 'no explicit --limit',\n"
        "                               never a zero-row page (the flag itself refuses --limit=0). A BARE run whose\n"
        "                               default cap cut rows (capped=\"1\") carries the same limit=\"0\" and the whole\n"
        "                               paging block below, so you can page from the first answer without guessing.\n"
        "                               Deterministic seams (rows are already sorted) so --offset=N is the exact\n"
        "                               continuation of the previous --limit=N page. On --for, --limit=N/--offset=M do not\n"
        "                               window the bundle: they select its FILE-GRAIN WIDENING PAGE instead (one <f p=\n"
        "                               score= n= sym=> row per positive-score file, ranked file-first; see --for), the\n"
        "                               answer to \"the head missed it, show me more files\". The root element then carries\n"
        "                               shown= capped= total= has_more= next_offset= offset= limit= — loop until\n"
        "                               has_more=\"0\". capped= compares the PAGE to the total (1 ⇔ shown < total), so a\n"
        "                               page past the end reads shown=\"0\" capped=\"1\" has_more=\"0\": nothing was cut,\n"
        "                               the offset skipped everything — EXCEPT the verbs with TWO INDEPENDENT listings, which carry the\n"
        "                               noun-prefixed form instead (one shown= could only describe one): --test-gate\n"
        "                               shown_tests=/tests_capped= + shown_untested=/untested_capped=, --communities\n"
        "                               shown_modules=/modules_capped= + shown_bridges=/bridges_capped=, --ensemble and\n"
        "                               --context-ratio shown_syms=/syms_capped= + shown_files=/files_capped=; the window\n"
        "                               takes the PRIMARY listing (--test-gate's <u> rows; its <t> rows repeat on every\n"
        "                               page, complete). --edit-check is the same shape for a different reason: its\n"
        "                               <c> rows split into the ANSWER (callers flagged incompatible=\"1\", with their\n"
        "                               complete sites_l=) and the CONTEXT (unflagged callers). Only the context pages\n"
        "                               — shown_unflagged=/unflagged_capped=, with total= the unflagged count — while\n"
        "                               the flagged rows and the <def> overload census ride every page in full and\n"
        "                               status=/defs=/callers=/incompatible= are computed over the FULL caller set\n"
        "                               before any window, so a page can never make the verdict say less than it knows.\n"
        "                               Any verb NOT in that list REFUSES both flags (exit 1) rather than accepting and\n"
        "                               ignoring them: budget/top-k verbs (--recall/--pack-task/--from-trace/\n"
        "                               --expand/--outline/--pack-signatures/--format=candidates) are shaped by\n"
        "                               --token-budget the same way; --for takes --limit/--offset as its FILE page, where\n"
        "                               the budget flags are refused in turn (bare --pack-task --limit refuses: it has no\n"
        "                               page without a budget), and --for/--pack-task beside --token-budget take the window\n"
        "                               as the BUDGETED-BUNDLE CANDIDATE PAGE — one <sigs> window over the ranked candidates,\n"
        "                               signatures only (bodies come via next= or --expand), their resumable continuation;\n"
        "                               the rest (--path/--connect/\n"
        "                               --around/--exemplar/--report/--mermaid/--map-diff/--metrics and the default map)\n"
        "                               answer with a single fixed-shape result that has no row list to window at all.\n"
        "    --exclude=SUBSTR           drop matching paths (repeatable)   --ignore-tests\n"
        "    --map-diff                 re-rank the whole map toward git-changed files, so recent work floats up\n"
        "                               the FULL map, re-ranked with a PageRank teleport toward git-changed files (working tree\n"
        "                               vs HEAD) — changed files and their neighbours float up, but every file can still appear;\n"
        "                               this is NOT a filter to only-changed symbols. changed=\"N\" in the header names the seed\n"
        "                               file count (0 on a clean tree or no-git — teleport degrades to uniform; ranked CONTENT is\n"
        "                               then identical to the plain default map, but not byte-identical: the map-diff header keeps\n"
        "                               its changed= and at= stamp). Want only-changed instead? --pr-context.\n"
        "    --cache=PATH               incremental cache at PATH (re-parse only changed files)\n"
        "    --index-out=BASE           cold-parse the tree, write the committable index artifact, and exit without a map\n"
        "                               CI generate-and-exit: cold-parse the tree and write the committable index artifact,\n"
        "                               then exit 0 with NO map on stdout. Writes BASE.lean.ripwirecache and BASE.rich.ripwirecache,\n"
        "                               ONE parse blob under both names (it serves every verb: map/nav/--pr-context and the rich\n"
        "                               --for/--exemplar/--metrics/--uses alike). Consume in a PR job with --cache=BASE.lean.ripwirecache\n"
        "                               (or .rich.). --exclude shapes the crawl and therefore the blob content. Same-architecture\n"
        "                               speed cache: consumed on a different arch it self-heals to a full cold parse (correct, slower).\n"
        "                               NOT byte-identical run-to-run (the header stamps the blob write time); the contract is\n"
        "                               RESTORE-EQUIVALENCE (a --cache restore == a cold parse), never blob-byte-identity.\n"
        "    --no-cache                 disable the warm-by-default per-root TMPDIR cache (forces a cold parse)\n"
        "    --no-ignore                crawl the paths the repository's .gitignore covers; by default they are skipped\n"
        "                               crawl paths the repository's own .gitignore covers. DEFAULT: in a git work tree the\n"
        "                               crawl honours git's ignore rules (node_modules/, .venv/, target/, build/, dist/ —\n"
        "                               whatever the repo declared), and the header discloses ignored_files= /\n"
        "                               ignored_dirs= when it dropped anything. A non-git root, a missing git binary, or a\n"
        "                               root that is ITSELF inside an ignored subtree all keep the full walk; --skipped's\n"
        "                               ignore_mode= says which of the four applied, and rows the ignored set.\n"
        "    --max-file-size=N[K|M|G]   skip files larger than N bytes; default 4MB\n"
        "                               skip files larger than N bytes (default 4MB; raise for repos with\n"
        "                               big hand-authored source, e.g. --max-file-size=100M; suffix = 1024^n).\n"
        "                               .json carries a SECOND, fixed 256KB ceiling this flag does not raise\n"
        "                               (that size of .json is data, not config, and explodes the symbol\n"
        "                               table); files it drops are counted in the header's skipped_oversize=\n"
        "    --max-memory=N[K|M|G]      the memory guard's limit (default 65% of this machine's memory, env RIPWIRE_MAX_MEMORY)\n"
        "                               the memory guard is on for every run and silent on normal ones: it measures this\n"
        "                               process's footprint (on Linux, in a cgroup v2 leaf with a memory.max, the leaf's\n"
        "                               unreclaimable charge when that is larger) at most once per 5 s, from 5 s into an\n"
        "                               ingest. Past its lines\n"
        "                               the crawl (growth of limit/8) or the parse (half the limit) stops, and the default\n"
        "                               map answers from what was built, disclosed in its header (memory_stop=, memory_parsed=,\n"
        "                               memory_limit=; a parse stop keeps the first K slots it claimed of its work order —\n"
        "                               uncached files first, largest first within a tier, or path order when every grammar-bearing\n"
        "                               file was an ingest-cache hit — so a partial map repeats for a given memory_parsed=K);\n"
        "                               critical OS pressure stops them too. Every other verb (--html, --mermaid, --expand,\n"
        "                               --outline and, after a crawl stop, --in included) refuses a partial index, and so does any\n"
        "                               verb whose own internal ingest was cut; at the limit itself ripwire exits 5 with one\n"
        "                               line naming it. --quality-delta=A..B alone answers from both commits' changed files instead\n"
        "                               (exit 2 or 6, see its row). Nothing derived from a partial ingest is cached. The\n"
        "                               default is 65% of physical RAM (or of the cgroup's memory.max when lower); this flag,\n"
        "                               or RIPWIRE_MAX_MEMORY when the flag is absent, replaces it; below 64M is refused.\n"
        "                               The limit is also read at operator new (every allocation of 256 KiB or more, and every\n"
        "                               64 MiB of smaller ones): an allocation that would pass it refuses the run, exit 5, one\n"
        "                               stderr line. RIPWIRE_MEM_BUDGET_MB=<MiB> sets that line alone and =0 turns it off;\n"
        "                               servers do not arm it. A peak it cannot see (tree-sitter's own malloc) that went over\n"
        "                               the limit between readings is not stopped: it finishes and says so, with one stderr\n"
        "                               line, memory_peak= in the default map's header, and _memory_peak in the MCP envelope.\n"
        "                               The limit is a rule of thumb that keeps the machine from running out of memory, and the\n"
        "                               65% default is not a measured threshold, so an overshoot is information, not a failure.\n"
        "                               A limit below the default is a target for the parse: past half of it the parse goes on\n"
        "                               with one worker, says so on stderr, and answers in full; the default still stops a runaway.\n"
        "                               The parse pool sizes itself from free memory, so a busy machine needs no flag.\n"
        "    --refetch                  when the root is a git URL, clone it fresh instead of reusing the cached copy\n"
        "                               when the root is a git URL, force a fresh clone instead of reusing the\n"
        "                               cached one (default: reuse forever; stderr notes the cached clone's age)\n"
        "    --scip=index.scip          consume a SCIP index as a precision overlay: exact call edges replace name guesses\n"
        "                               consume a SCIP index as a PRECISION overlay: precise call edges replace\n"
        "                               name-based guesses (tagged prov=\"scip\"), ambiguous= drops. A path that is missing,\n"
        "                               empty or not a regular file refuses (exit 1). A corrupt index warns on stderr and\n"
        "                               degrades to name-based. Zero deps (hand-rolled reader).\n"
        "    --pin-census=FILE          eval only: record which mechanism resolved each call site\n"
        "                               eval-only: write a per-call-site census of WHICH mechanism resolved each call\n"
        "                               (unique/qualified/receiver-rule/cone/arity/locality/split/scip/binding) and the\n"
        "                               canonical id of every surviving target — the identity <c n=\"NAME\"/> omits. Under\n"
        "                               --scip it also writes the index's covered sites, so a precision join needs no\n"
        "                               protobuf reader. stdout is byte-identical with or without it.\n"
        "    --mcp                      persistent index server (parse once, many warm queries) over stdio\n"
        "                               persistent index server over stdio. Roots: a request's path= (or `paths`), else the\n"
        "                               startup root of `ripwire <root> --mcp`, else the directory the server was launched in.\n"
        "                               A root that is $HOME itself (a git repository or not), a filesystem or drive root, or\n"
        "                               a system tree (/usr, /etc, /System, %WINDIR% ...) is refused with \"no project root:\n"
        "                               <dir> is a home/system directory; pass a project path\" and the server stays up —\n"
        "                               an agent fills path= from its session's cwd, so it is judged like the launch\n"
        "                               directory. The one exception is the startup root itself: `ripwire ~ --mcp` was typed\n"
        "                               by a human and is answered. On the CLI a typed root (`ripwire ~`) is always answered,\n"
        "                               and flags with no <dir> run on the current directory (bare `ripwire` prints usage),\n"
        "                               or get that same line from such a directory. Each\n"
        "                               tool call over the --max-memory limit is refused by name; an answer from an index the\n"
        "                               memory guard cut carries _memory_stop in its envelope, and every error from it\n"
        "                               says so in its message (a not-found included).\n"
        "    --mcp-legend=WHEN          the stdio MCP server's legend posture: session (the default) or inline\n"
        "                               session: the first answer of a session carries its legend inline; later answers list\n"
        "                               rows first, carry each definition only the first time the session meets it, and end\n"
        "                               with <about legend=\"ref\" dict= dictv=/> (the first of them also carries the core).\n"
        "                               inline: every answer keeps its legend until the client reads ripwire://legend-dict.\n"
        "                               legend:\"compact\"/\"full\" on a call keeps that answer inline either way. Stdio only.\n"
        "    --mcp-tools=LIST           list only these MCP tools (names and/or the core/no-edit/full profiles, default full).\n"
        "                               A comma list of tool names and/or profiles, unioned. core = explore, batch, from_trace,\n"
        "                               impact, uses, fetch_body, edit_check, quality_delta (the loop the server's own\n"
        "                               instructions teach); no-edit = every tool but the three edit twins (replace_symbol_body,\n"
        "                               insert_before_symbol, insert_after_symbol; `ripwire wrap claude` registers it); full = all\n"
        "                               tools, the default. A client that loads every schema\n"
        "                               at session start pays only for the listed ones. initialize announces the subset;\n"
        "                               calling an unlisted tool is refused with the flag that enables it. The list is not\n"
        "                               access control: batch sub-queries still reach hidden verbs.\n"
        "                               An unknown, repeated or empty name exits 1. `ripwire wrap AGENT --mcp-tools=LIST`\n"
        "                               writes it into the server command (claude, cursor, windsurf, gemini, opencode).\n"
        "    --lsp                      read-only navigation LSP server over stdio (definition/references/symbols/hover)\n"
        "                               off the warm index; saved-state answers, UTF-8 positions, counts are floors.\n"
        "                               Refuses --mcp/--listen (one protocol per stdin).\n"
        "    --lsp-langmap=FILE         with --lsp: languageId->tag alias map file (compiled defaults seeded from Zed)\n"
        "    --listen=HOST:PORT         serve the MCP server over Streamable HTTP instead of stdio (implies --mcp).\n"
        "                               Binds 127.0.0.1 by default (bare PORT = loopback); one listener serves ONE\n"
        "                               workspace fixed at startup. A non-loopback host (e.g. 0.0.0.0:8080) REQUIRES\n"
        "                               --mcp-token and refuses to start without it. No TLS — reverse-proxy it.\n"
        "    --mcp-token=T              shared bearer token gating every HTTP request; a missing/wrong token gets a 401.\n"
        "                               Required for a non-loopback bind. Prefer RIPWIRE_MCP_TOKEN: the argv form is\n"
        "                               visible in the process list to other local users, and ripwire warns at startup.\n"
        "    --allow-remote-edits       permit the edit verbs over --listen; refused by default\n"
        "                               permit the edit verbs over --listen (refused by default: a remote file-writer\n"
        "                               is a different trust contract); forces the token requirement even on loopback\n"
        "    --eval-stray=FILE          labelled verdict-accuracy eval for --stray-content: FILE is TSV `ref<TAB>verdict`\n"
        "                               (merged|superseded|unmerged, '#' comments ok). Emits per-case want=/got= plus an\n"
        "                               accuracy, and exits 3 if any labelled case regressed — MEASURE a supersession-\n"
        "                               threshold change against real labels instead of eyeballing it. A ref absent from\n"
        "                               the report scores as merged (merged refs are omitted by design).\n"
        "    --eval                     self-eval (co-change recall vs BM25)\n"
        "    --eval-retrieval           measure the rankers on known-item retrieval — MRR and recall@1/5/10 per query mode\n"
        "                               known-item retrieval eval: for symbols WITH a doc-comment, query by NAME and\n"
        "                               by a doc-comment PHRASE; reports MRR + recall@1/5/10 per ranker (subtoken+body,\n"
        "                               name-exact, anchored, routed) per query-mode. Validates query-TIME ranker choice.\n"
        "    --eval-mined=FILE          retrieval eval over real (query, gold-files) pairs mined from session traces\n"
        "                               session-trace-mined retrieval eval: consumes a minedpair.jsonl artifact from\n"
        "                               bench/mine_traces.py (real (query, gold-files) pairs mined from local Claude\n"
        "                               Code session transcripts) and reports recall@5/10/20 + Acc@k + MRR per arm\n"
        "                               (for/query/anchor/random), assisted vs unassisted.\n"
        "    --eval-skills=FILE         measure skill routing against a labelled prompt corpus\n"
        "                               labelled skill-ROUTING eval: ROOT is a skills directory (one SKILL.md per\n"
        "                               subdir); FILE is TSV `prompt<TAB>skill[,skill]|none<TAB>provenance`. Scores\n"
        "                               deterministic selectors (keyword overlap = the trivial baseline, BM25 over\n"
        "                               descriptions/full text, name match, the routed --for ranker) on top-1-in-\n"
        "                               permitted-set plus positive/negative separation (AUC) — does the right skill\n"
        "                               fire, does every skill stay quiet on off-topic prompts. Ambiguous moments\n"
        "                               carry a permitted SET; `none` rows are first-class.\n"
        "    -h, --help                 this catalog, one line per flag  (--help=--FLAG, --help=SECTION, or --help=all)\n"
        "    -v, --version              print the version + short build info, exit 0\n\n"
        "every line above is a summary. --help=--FLAG prints that flag's full text — the caveats, the units, what it\n"
        "refuses and why. --help=SECTION does one family; --help=all is the whole catalog (~46K tokens).\n"
        "determinism: output is byte-identical run-to-run, except a disclosed history cut (a git history walk that hit its time budget keeps a prefix that moves with machine load)  (t=$(mktemp -d); ripwire <dir> >\"$t/a\"; ripwire <dir> >\"$t/b\"; diff -q \"$t/a\" \"$t/b\")\n";

// ── the two tiers ───────────────────────────────────────────────────────────────────────────────────
// The catalog above is ONE text and stays one text — nothing here deletes a line of it. What changed is
// that a reader no longer has to buy all of it to read any of it.
//
// The evidence that made this a split rather than a trim: a third-party evaluation (callstack/agent-device
// #2400, 2026-09-08) measured ripwire spending ~10% MORE tokens than grep-and-read and traced it to the
// per-call legend, whose fix — --legend=compact — was ALREADY documented here. It sat four lines into a
// schema description, 92% of the way down a 1597-line document, and an evaluator holding the exact
// question did not find it. The defect that produced was not that the text was long. It was that a fact
// inside it had no address. So:
//
//   tier 1  `--help`             one line per row. What exists, and roughly what it does.
//   tier 2  `--help=<flag>`      that row's every disclosure — now addressable, which is the fix.
//           `--help=<section>`   one family at full detail.
//           `--help=all`         the whole catalog, exactly as before.
//
// Tier 2 is what every MACHINE consumer reads (the gates that harvest the advertised surface,
// docs/docs_commands_build.py). Tier 1 is what a human or an agent reads. Neither can starve the other:
// test/helpbudgetcheck.sh holds tier 1 to a token ceiling AND asserts tier 2 still carries every row.
enum class HelpTier : std::uint8_t
{
    Concise,   // one line per row
    Full,      // the entire catalog
    Pick       // one flag, or one section
};

// A line's role in the catalog, decided by indentation alone — the same contract
// docs/docs_commands_build.py's parse_help() parses this text with.
//
// FOUR SPACES IS THE ONLY INDENT THAT MEANS "THIS ROW EXISTS". Anything deeper is prose, however much
// it looks like a row, and tier 1 drops it. v0.6.0 shipped the counter-example: twelve flag rows were
// written at SIX spaces to read as sub-flags of the entry above them, this function classified all
// twelve as Cont, and fifteen real flags — --and --not --grep-in --grep-scope --grep-context
// --grep-before --grep-after --ack-only --scope --edit-payload --edit-target-file --no-post-check
// --dry-run --apply --partition — were absent from `--help` while working perfectly. parse_help then
// accepted 4..6, so docs/COMMANDS.md listed every one of them and the disagreement had no symptom
// there; the only visible edge was `--help=--and` REFUSING with "`ripwire --help` lists every row",
// which was a false claim about our own output.
// Nest a sub-flag by what its summary SAYS, never by moving it right; test/helpbudgetcheck.sh arm (K)
// fails the moment an accepted flag stops being named on the first screen.
enum class HelpLine : std::uint8_t
{
    Section,   // two spaces then text: a family heading
    Entry,     // four spaces then a flag, or a two-column `label   description` row
    Subhead,   // four spaces of prose that is not a row (a mid-section aside)
    Cont,      // five or more spaces: an entry's continuation — tier 2's whole payload
    Loose      // blank, or column-zero prose (preamble, usage block, closing line)
};

inline HelpLine classifyHelpLine( std::string_view l ) noexcept
{
    const std::size_t text = l.find_first_not_of( ' ' );
    if( text == std::string_view::npos || text == 0 ) { return HelpLine::Loose; }
    if( text == 2 ) { return HelpLine::Section; }
    if( text >= 5 ) { return HelpLine::Cont; }
    // At four: a flag row always starts with '-'; anything else is a row only if it has the
    // two-column shape (`label` + two-or-more spaces + description), which is how the shared
    // legend rows — counts_floor="1", pr_iters="N", <dir> — earn an entry of their own.
    if( l[text] == '-' ) { return HelpLine::Entry; }
    const std::size_t gap = l.find( ' ', text );
    if( gap == std::string_view::npos ) { return HelpLine::Subhead; }
    return gap + 1 < l.size() && l[gap + 1] == ' ' ? HelpLine::Entry : HelpLine::Subhead;
}

// Strip a flag spelling down to its bare name: leading dashes off, value/alternation suffix off.
inline std::string_view helpBareName( std::string_view s ) noexcept
{
    while( !s.empty() && s.front() == '-' ) { s.remove_prefix( 1 ); }
    const std::size_t cut = s.find_first_of( "=[,| \t" );
    return cut == std::string_view::npos ? s : s.substr( 0, cut );
}

// Does this entry line answer to `want`? Leading dashes are optional on both sides, and every flag
// spelled in the row's LABEL counts — `--grep=STR | --regex=PAT` is one row that two names must reach,
// and so is `--limit=N --offset=M`.
//
// Only the label column is searched, and within it only the leading token and tokens that start with a
// dash. Both narrowings are load-bearing. Searching the DESCRIPTION makes `--help=--for` match
// --help-task, whose prose reads "recommend ONE executable command for this repository"; matching bare
// words makes it match any row that happens to say "for". A row answers to the flags it DEFINES, never
// to the flags it mentions.
inline bool helpEntryAnswersTo( std::string_view line, std::string_view want ) noexcept
{
    const std::string_view target = helpBareName( want );
    if( target.empty() ) { return false; }
    const std::size_t first = line.find_first_not_of( ' ' );
    if( first == std::string_view::npos ) { return false; }

    // The label column ends at the first two-space run — the gap before the description. A row with no
    // such gap (the --plan-lanes header line) is all label, and the dash rule below keeps it honest.
    const std::size_t gap   = line.find( "  ", first );
    const std::size_t limit = gap == std::string_view::npos ? line.size() : gap;

    for( std::size_t i = first; i < limit; ++i )
    {
        const bool startsToken = i == first || line[i - 1] == ' ' || line[i - 1] == '|';
        if( !startsToken ) { continue; }
        if( i != first && line[i] != '-' ) { continue; }
        if( helpBareName( line.substr( i, limit - i ) ) == target ) { return true; }
    }
    return false;
}

// A section is picked by any run of its heading — `--help=quality` finds "assess quality / structure".
inline bool helpSectionAnswersTo( std::string_view heading, std::string_view want ) noexcept
{
    if( want.size() < 3 || heading.size() < want.size() ) { return false; }
    const auto lower = []( char c ) noexcept { return c >= 'A' && c <= 'Z' ? char( c + 32 ) : c; };
    for( std::size_t i = 0; i + want.size() <= heading.size(); ++i )
    {
        std::size_t k = 0;
        while( k < want.size() && lower( heading[i + k] ) == lower( want[k] ) ) { ++k; }
        if( k == want.size() ) { return true; }
    }
    return false;
}

// Streaming state, carried across the three text blocks so an entry that straddles a block boundary
// is still one entry.
struct HelpFilter
{
    HelpTier         tier    = HelpTier::Full;
    std::string_view want;                        // Pick only
    bool             wantIsSection = false;       // Pick: `want` named a heading, so serve to the next one
    bool             serving = false;             // Pick: inside the selected entry or section
    bool             hit     = false;             // Pick: anything served at all
};

// The Pick state machine, split out of the emit loop so each stays under the complexity bar and the
// selection rule can be read on its own: a SECTION match serves until the next heading, an ENTRY match
// serves that entry's continuations, and column-zero prose ends a served entry.
inline bool helpPickKeeps( HelpFilter& f, HelpLine kind, std::string_view line ) noexcept
{
    if( kind == HelpLine::Section )
    {
        f.serving = helpSectionAnswersTo( line, f.want );
        if( f.serving ) { f.wantIsSection = true; f.hit = true; }
    }
    else if( kind == HelpLine::Entry && !f.wantIsSection )
    {
        f.serving = helpEntryAnswersTo( line, f.want );
        if( f.serving ) { f.hit = true; }
    }
    else if( kind == HelpLine::Loose && !f.wantIsSection )
    {
        f.serving = false;
    }
    return f.serving;
}

inline void emitHelpBlock( std::FILE* out, HelpFilter& f, std::string_view text ) noexcept
{
    while( !text.empty() )
    {
        const std::size_t nl   = text.find( '\n' );
        const std::size_t take = nl == std::string_view::npos ? text.size() : nl + 1;
        const std::string_view raw  = text.substr( 0, take );
        const std::string_view line = nl == std::string_view::npos ? raw : raw.substr( 0, raw.size() - 1 );
        text.remove_prefix( take );

        const HelpLine kind = classifyHelpLine( line );
        const bool keep = f.tier == HelpTier::Full    ? true
                        : f.tier == HelpTier::Concise ? kind != HelpLine::Cont
                                                      : helpPickKeeps( f, kind, line );
        if( keep ) { std::fwrite( raw.data(), 1, raw.size(), out ); }
    }
}

/// Print the CLI usage and flag catalog to `out` at the requested tier.
/// `want` is read only for HelpTier::Pick. Returns false when a Pick matched nothing.
inline bool printUsageTier( std::FILE* out, HelpTier tier, std::string_view want ) noexcept
{
    HelpFilter f{ tier, want, false, false, false };
    emitHelpBlock( out, f, kHelpHead );
    emitHelpBlock( out, f, kHelpPlanLanes );
    emitHelpBlock( out, f, kHelpTail );
    return tier != HelpTier::Pick || f.hit;
}

/// Print the authoritative CLI usage and flag catalog to the caller-provided output stream.
inline void printUsage( std::FILE* out ) noexcept { printUsageTier( out, HelpTier::Full, {} ); }

// Does this help line name `want` as a whole flag token — `--around-depth` in `[--around-depth=N, default 1]`, but never
// inside `--around-depth-max`? The token is `--` + helpBareName( want ), closed by anything that cannot continue a name.
inline bool helpLineNamesFlag( std::string_view line, std::string_view want ) noexcept
{
    const std::string_view target = helpBareName( want );
    const auto continuesName = []( char c ) noexcept { return strkern::isAsciiAlnum( static_cast<unsigned char>( c ) ) || c == '-' || c == '_'; };
    for( std::size_t at = line.find( "--" ); !target.empty() && at != std::string_view::npos; at = line.find( "--", at + 1 ) )
    {
        const std::size_t end = at + 2 + target.size();
        const bool opens  = at == 0 || !continuesName( line[at - 1] );
        const bool closes = end == line.size() || ( end < line.size() && !continuesName( line[end] ) );
        if( opens && closes && line.substr( at + 2, target.size() ) == target ) { return true; }
    }
    return false;
}

// `--help=--around-depth`: a flag with no row of its own (the Pick pass matched nothing) is documented inside the rows that
// name it — the --around row carries `[--around-depth=N, default 1]`. The entries (a line and its continuations) that name
// the flag as a whole token on their FIRST line are the ones that define it, and only they print; when none does, every
// entry that names it anywhere prints. Catalog order either way; false, printing nothing, when no entry names it. Without
// the first-line rule `--pack-budget-bytes` printed 12.8 KB — the --expand and --page-bytes entries mention it in passing —
// where its defining `--pack-top-n` entry is 215 B. An error path only: the three blocks are joined once, because an entry
// may straddle a block boundary.
inline bool printHelpCarriers( std::FILE* out, std::string_view want )
{
    const std::string text = std::string( kHelpHead ) + kHelpPlanLanes + kHelpTail;
    std::string_view  rest = text;
    std::string       entry, defining, naming;
    bool              firstNames = false, carries = false;
    const auto flush = [&]()
    {
        if( carries ) { naming += entry; }
        if( carries && firstNames ) { defining += entry; }
        entry.clear();
        carries = firstNames = false;
    };
    while( !rest.empty() )
    {
        const std::size_t      nl   = rest.find( '\n' );
        const std::size_t      take = nl == std::string_view::npos ? rest.size() : nl + 1;
        const std::string_view raw  = rest.substr( 0, take );
        rest.remove_prefix( take );
        const HelpLine kind = classifyHelpLine( raw.substr( 0, nl == std::string_view::npos ? raw.size() : raw.size() - 1 ) );
        const bool     continues = !entry.empty() && ( kind == HelpLine::Cont || kind == HelpLine::Subhead );
        if( !continues ) { flush(); }
        if( kind == HelpLine::Entry || continues )
        {
            const bool names = helpLineNamesFlag( raw, want );
            firstNames = firstNames || ( entry.empty() && names );
            carries    = carries || names;
            entry += raw;
        }
    }
    flush();
    const std::string& shown = defining.empty() ? naming : defining;
    std::fwrite( shown.data(), 1, shown.size(), out );
    return !shown.empty();
}

// `--help=X` — tier 2. Its own function rather than an arm inside parseArgs, which is already the
// most complex function in this file and does not need eleven more branches to serve a help selector.
[[noreturn]] inline void serveHelpSelector( std::string_view want ) noexcept
{
    if( want == "all" ) { printUsage( stdout ); std::exit( 0 ); }
    if( want.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --help= needs a flag, a section name, or 'all' (e.g. --help=--for, --help=quality, --help=all)\n" );
        std::exit( 2 );
    }
    if( printUsageTier( stdout, HelpTier::Pick, want ) || printHelpCarriers( stdout, want ) ) { std::exit( 0 ); }
    // An honest miss names the tier that WOULD have the answer rather than printing it unasked.
    rw::emitTo( stderr, "ripwire: --help={} matched no flag or section — `ripwire --help` lists every row, `--help=all` is the whole catalog\n", std::string_view( want.data(), want.size() ) );
    std::exit( 2 );
}

// A parse error is not a request for the catalog. Forgetting the positional <dir> is the most likely
// first-run mistake there is, and it used to answer with all 185 KB of tier 2 on stderr — ~46 000
// tokens for a typo, when an UNKNOWN FLAG had always cost 32 bytes. The tool already knew the right
// shape for a mistake; it just never applied it here.
inline void usage() noexcept
{
    rw::emitRaw( stderr, "ripwire: no <dir> given — name the repository to map; flags with no <dir> run on the current directory.\n  ripwire .                     the ranked map of the current directory\n  ripwire . --for=\"TASK\"        the task lens: what to read first\n  ripwire --help                every flag, one line each\n  ripwire --help=--for          one flag in full  (also --help=<section>, --help=all)\n" );
}

// ── the flag tables — the 91 arms that are exactly "set one member" ─────────────────────────────────
// House style is declarative tables over scattered switch/if (CLAUDE.md), and this is that rule applied
// to the two shapes that make up most of the argv surface: `--x` sets one bool, `--x=V` sets one view.
// Config is 71 bool + 54 string_view, so a pointer-to-member is constexpr and well-defined here — no
// offsetof, which would be UB on a non-standard-layout type.
//
// ORDER. The tables are scanned in DECLARATION ORDER, exacts before prefixes, ahead of the hand-written
// arms — so the chain's original precedence is preserved only because no literal in the surface shadows
// another. That is not asserted, it is re-derived from src/cli.h on every run by test/flagtablecheck.sh:
// no table prefix is a prefix of any other arm's literal, and an exact match cannot swallow a longer
// argv. Add a flag that violates it and that gate goes red before the parser does anything surprising.
//
// The `//` note on an arm travels WITH its row — a table row is already less greppable than an inline
// equality test, and stripping the prose that explains why a bare flag is legal would make it worse.
// (The literal that would have illustrated that is deliberately absent: flagsurfacecheck.sh harvests the
// parsed surface from THIS file's string literals, so a fake --flag in a comment reads as a real one.)
struct BoolFlag { std::string_view lit;    bool             Config::* member; };

// §A9 V1-4: `needs`/`example` are the EMPTY-VALUE contract. Non-null `needs` ⇒ `--flag=` with nothing after
// the '=' is refused (exit 1) through refuseEmptyValue above, naming this flag and showing `example`.
// Left null ⇒ an empty value is meaningful for that flag (a path/label the rest of the parser interprets,
// or a value whose own arm already refuses) and the argv reaches the member unchanged. A new value-taking
// flag therefore has to state which it is, in the row, at the point the flag is declared.
//
// OWNER RULING 2026-07-29 (recorded as reversible): NINE rows were
// carrying that null by omission rather than by decision — `--since=` `--cache=` `--index-out=` `--scip=`
// `--lint-rules=` `--mcp-token=` and the three `--eval-*=` — and downstream every one of them is guarded by
// `!cfg.X.empty()`, so the empty value did not reach a member that means anything: the run emitted the
// whole default map at exit 0 with nothing on stderr. `--hotspots --since=zzqq9` refuses loudly while
// `--hotspots --since=` was silent, one keystroke apart. The ruling is refuse-ALL: every row now states its
// domain and an example, including the five config-passthrough paths, so "an empty value is a no-op here"
// is no longer expressible by forgetting to fill the columns in. There are now no null-`needs` rows —
// leaving one is still legal, but it has to be argued for in the row, which is the whole point of the pair.
// §B5 (capture-audit-4, 2026-07-30) — WHAT AN EMPTY VALUE MEANS, as a required table column.
//
// Last round's refuse-all ruling swept this table's 33 rows and left the 40 hand-written arms in parseArgs
// alone, which is trap-ledger #6 in the flesh ("a ruling that produces a table sweeps the table, not the
// surface"). The sweep found four arms out there silently accepting an empty value — the sharpest being
// `--listen=`, where a `$PORT` that expanded to nothing turned a NETWORK TRANSPORT SELECTOR into a live
// stdio MCP server at exit 0, one keystroke from the `--listen=notaspec` form that refuses loudly.
//
// Adding four more hand-written refusals would have reproduced the bug (36 arms still outside the table), so
// instead the arms MOVED IN — every hand-written arm whose whole body was "assign one string_view member,
// optionally set one or two companion bools" is now a row here (44 → 17 hand-written). What a table cannot
// express honestly stays hand-written: a vector member (--exclude=, --expand=, --outline=), a byte-size or
// enum PARSE (--token-budget=, --rank-by=, --format=, --export=, …), the deprecation-warning aliases.
//
// And the column below is why this class cannot come back. `needs`/`example` alone could only say "refuse";
// they could not tell a row that DELIBERATELY accepts an empty value (`--situ=` means exactly `--situ`) from
// a row nobody had thought about — the two looked identical, which is how nine rows shipped with
// needs=nullptr last round and four arms shipped with no check at all this one. `EmptyValue` makes the
// decision MANDATORY and NAMED, and consteval below enforces that `needs` is present exactly for Refuse.
enum class EmptyValue : std::uint8_t
{
    Refuse,             // a trailing `=` with nothing after it is a MISTYPED VERB: refuse here, via refuseEmptyValue
    Meaningful,         // "" is a real value for this flag — the bare-or-filter forms, where --flag= ≡ --flag
    HandlerRefuses,     // the verb's own handler refuses it with a verb-specific sentence; recorded so that
                        // "accepted silently" can never hide behind "not in the table". Each such row names
                        // the refusing handler in a trailing comment.
};

struct ViewFlag
{
    std::string_view    prefix;                    // "--grep=" — matched by PREFIX, so declaration order matters
    std::string_view Config::* member;             // the value's home
    EmptyValue          onEmpty = EmptyValue::Refuse;
    const char*         needs   = nullptr;         // the DOMAIN in the refusal's voice — Refuse rows only
    const char*         example = nullptr;         // runnable, and inside that domain — Refuse rows only
    bool Config::*      isSetFlag     = nullptr;   // companion bool the =VALUE form also sets (--owners= ⇒ owners)
    bool Config::*      isSetFlagAlso = nullptr;   // a SECOND companion (--quality-ack= ⇒ qualityAck + qualityDelta)
    // G1/F1: a GENERIC "already given" guard, distinct from isSetFlag's verb-selection meaning — two rows
    // (--grep= and --regex=) point at the SAME member (Config::grep) and a second occurrence of EITHER used
    // to silently overwrite the first. When set, a row REFUSES (dupMessage, exit-1-with-example, the house
    // refusal shape) instead of assigning, the moment `c.*dupGuardFlag` is already true; on a clean first
    // assignment it flips the flag true so a genuine second occurrence — of either spelling — is caught.
    bool Config::*      dupGuardFlag  = nullptr;
    const char*         dupMessage    = nullptr;   // printed verbatim (with the "ripwire: " lead-in) when dupGuardFlag fires
};

inline constexpr BoolFlag kBoolFlags[] =
{
    // map shaping
    { "--ignore-tests",       &Config::ignoreTests        },
    { "--map-diff",           &Config::mapDiff            },

    // server + self-eval entry points
    { "--mcp",                &Config::mcp                },
    { "--lsp",                &Config::lsp                },
    { "--allow-remote-edits", &Config::allowRemoteEdits   },
    { "--eval",               &Config::eval               },
    { "--eval-retrieval",     &Config::evalRetrieval      },
    { "--eval=knownitem",     &Config::evalRetrieval      },   // alias
    { "--pack-signatures",    &Config::packSignatures     },

    // ordering (the --order= aliases stay hand-written: they warn)
    { "--no-stable",          &Config::noStable           },
    { "--no-inventory",       &Config::noInventory        },   // D7: the default map without its <inv> tier

    // the analysis lenses
    { "--metrics",            &Config::metrics            },
    { "--deps",               &Config::deps               },
    { "--dump-graph",         &Config::dumpGraph          },
    { "--hotspots",           &Config::hotspots           },
    { "--clones",             &Config::clones             },
    { "--biggest-first",      &Config::readability        },   // was --readability; the alias is hand-written below (deprecatedReadabilityFlag), kept out of this table by house convention (§ "deprecation-warning aliases")
    { "--nonlocal-state",     &Config::nonlocalState      },
    { "--ensemble",           &Config::ensemble           },
    { "--context-ratio",      &Config::contextRatio       },
    { "--quality-panel",      &Config::qualityPanel       },   // bare flag → the `default` preset (the value is an OPTIONAL selection)
    { "--naming-calibration", &Config::namingCalibration  },
    { "--naming-consistency", &Config::namingConsistency  },
    { "--naming-locals",      &Config::namingLocals       },
    { "--comment-coherence",  &Config::commentCoherence   },
    { "--cochange",           &Config::cochange           },
    { "--cochange-groups",    &Config::cochangeGroups     },   // matched by EQUALITY, scanned before the prefix table, so it can
                                                                // never shadow --cochange nor be shadowed by --cochange=FILE
    { "--communities",        &Config::communities        },
    { "--community",          &Config::communityFlag      },   // bare flag → empty ID → handler refuses loudly. Matched by
                                                                // EQUALITY and scanned before the prefix table, so it can never
                                                                // shadow --communities (nor be shadowed by --community=ID).
    { "--zoom",               &Config::zoom               },
    { "--report",             &Config::report             },
    { "--tree",               &Config::tree               },
    { "--seams",              &Config::seams              },
    { "--mermaid",            &Config::mermaid            },

    // change / blast-radius
    { "--situ",               &Config::situ               },
    { "--handoff",            &Config::handoff            },
    { "--test-gate",          &Config::testGate           },
    { "--exercises",          &Config::exercisesFlag      },   // bare flag → empty TESTFILE → handler refuses loudly
    { "--field-affinity",     &Config::fieldAffinity      },   // bare flag → whole-repo ranking (the value is an OPTIONAL narrowing)

    // cache + diagnostics
    { "--no-cache",           &Config::noCache            },
    { "--no-ignore",          &Config::noIgnore           },   // §N6-C: crawl gitignored paths too (the pre-2026-09-03 walk)
    { "--refetch",            &Config::refetch            },
    { "--doctor",             &Config::doctor             },
    { "--skipped",            &Config::skippedList        },

    // output shape
    { "--json",               &Config::json               },   // L2: JSON output for the core/CI verbs (see Config::json)
    { "--dry-run",            &Config::editPlanDryRun     },
    { "--apply",              &Config::editPlanApply      },

    // search
    { "--no-prefilter",       &Config::noPrefilter        },
    { "--handles",            &Config::grepHandles        },
    { "--lint",               &Config::lint               },
    { "--lint-catalog",       &Config::lintCatalog        },   // the built-in rule registry — src/lintcatalog.h
    { "--sarif",              &Config::sarif              },   // (with --lint / --lint-rules) SARIF 2.1.0 instead of native XML

    // the --for lens modifiers (each refused alone by validateConfig)
    { "--anchor",             &Config::anchor             },
    { "--no-route",           &Config::noRoute            },
    { "--no-verb-route",      &Config::noVerbRoute        },   // RT1: the --for answer even when the question names a symbol a verb answers
    { "--adaptive",           &Config::adaptive           },
    { "--no-mention-boost",   &Config::noMentionBoost     },
    { "--cochange-boost",     &Config::cochangeBoost      },
    { "--no-doc-mention",     &Config::noDocMention       },
    { "--explain-rank",       &Config::explainRank        },   // the learned stage-2 pass's per-row read-back (forstage2learn.h)
    { "--signatures-only",    &Config::signaturesOnly     },   // T3 opt-out: the pre-terminal signatures-only --for bundle
    { "--auto-bodies",        &Config::autoBodies         },   // compact-route opt-out: the rank-first body walk, back on the conceptual route

    // graph surface
    { "--external-surface",   &Config::externalSurface    },
    { "--include-builtins",   &Config::includeBuiltins    },   // P4 (L7): --external-surface keeps the sh builtins (echo/printf/cd/…) it drops by default
    { "--include-bots",       &Config::includeBots        },   // lane/history-honesty: the history walks keep bot-authored commits (gitmine.h WHOSE HISTORY)

    // skills, reports, redaction
    { "--scan-skills",        &Config::scanSkills         },
    { "--force",              &Config::force              },
    { "--html",               &Config::html               },
    { "--owners",             &Config::owners             },
    { "--compress",           &Config::compress           },
    { "--no-redact",          &Config::noRedact           },
    { "--no-post-check",      &Config::noPostCheck        },   // P9: the edit receipt's folded verification, opted out

    // quality + dead code
    { "--baseline",           &Config::baseline           },
    { "--baseline-update",    &Config::baselineUpdate     },
    { "--dead-code",          &Config::deadCode           },
    { "--quality-baseline",   &Config::qualityBaseline    },
    { "--allow-dirty",        &Config::allowDirty         },   // H11 modifier: refused alone (validateModifierGuards)
    { "--quality-delta",      &Config::qualityDelta       },
    { "--show-stale",         &Config::showStale          },   // idea #11 modifier: refused without --quality-delta (validateModifierGuards)
    { "--dmm",                &Config::dmm                },   // bare flag → the working tree vs HEAD (the value is an OPTIONAL rev/range)

    // review + the cross-branch verbs
    { "--pr-context",         &Config::prContext          },
    { "--whereis",            &Config::whereisFlag        },   // bare flag → empty SYM → handler refuses loudly
    { "--stray-content",      &Config::strayContent       },
    { "--plan",               &Config::landingPlan        },   // bare flag → refused below without --stray-content
    { "--abi",                &Config::abiFlag            },   // bare flag; requires --stray-content, refused below
    { "--flags",              &Config::darkFlags          },
    { "--flip",               &Config::flipFlag           },   // bare flag → empty NAME → refused below
    { "--layout",             &Config::layoutFlag         },   // bare flag → empty STRUCT → handler refuses loudly
    { "--plan-lanes",         &Config::planLanesFlag      },   // bare flag → the --brief form; refused below without --task/--brief
    { "--doc-drift",          &Config::docDrift           },
    { "--gateability",        &Config::gateabilityFlag    },   // requires --doc-drift, refused below
    { "--with-history",       &Config::withHistory        },
    { "--whereis-full-text",  &Config::whereisFullText    },   // requires --whereis, refused below

    // notes + packs
    { "--notes",              &Config::notesList          },
    { "--pack-task",          &Config::packTaskFlag       },   // bare flag → empty task → handler refuses loudly
    { "--with-graph",         &Config::withGraph          },
};

// G1/F1 — shared by both kViewFlags rows that write Config::grep (--grep= and --regex=): a second
// occurrence of either used to silently overwrite the pattern from the first (measured: `--grep=foo
// --grep=bar` exits 0 with pattern="bar", `foo` discarded, nothing on stderr). The natural spelling an
// agent reaches for when it means "AND" is a second --grep=, so the refusal names that spelling directly
// rather than a generic "flag given twice".
inline constexpr const char* kGrepDupMessage = "--grep given twice; did you mean --grep='A' --and='B'?";

inline constexpr ViewFlag kViewFlags[] =
{
    // server + self-eval inputs
    { "--mcp-token=",   &Config::mcpToken        , EmptyValue::Refuse, "a shared bearer token (prefer the RIPWIRE_MCP_TOKEN env var)", "--mcp-token=SECRET" },
    { "--mcp-tools=",   &Config::mcpTools        , EmptyValue::Refuse, "tool names and/or a profile (core, no-edit, full)", "--mcp-tools=core" },
    { "--agent=",      &Config::agent           , EmptyValue::Refuse, "codex",                                 "--agent=codex" },   // also accepts claude — see validateAgent
    { "--eval-mined=",  &Config::evalMined       , EmptyValue::Refuse, "a minedpair.jsonl file path",            "--eval-mined=bench/minedpair.jsonl" },
    { "--eval-skills=", &Config::evalSkills      , EmptyValue::Refuse, "a labelled TSV file path",               "--eval-skills=bench/skillroute.tsv" },

    // architecture + graph paths
    { "--arch=",        &Config::archRules       , EmptyValue::Refuse, "a layering-rules file path",             "--arch=arch_rules.txt" },
    { "--path=",        &Config::pathSpec        , EmptyValue::Refuse, "two symbol names, FROM,TO",              "--path=main,rankGraph" },
    { "--defs=",        &Config::defsSpec        , EmptyValue::Refuse, "up to 16 symbol names, A[,B…]",          "--defs=parseArgs,rankGraph" },
    { "--page-bytes=",  &Config::pageBytesSpec   , EmptyValue::Refuse, "a page size in bytes, N or N:K (0 = the whole answer)", "--page-bytes=6000" },
    { "--rows=",        &Config::rowsSpec        , EmptyValue::Refuse, "lines or elements",                      "--rows=elements" },
    { "--explain-rank=", &Config::explainRankSpec, EmptyValue::Refuse, "all (bare --explain-rank lists the head)", "--explain-rank=all", &Config::explainRank },
    { "--bodies=",      &Config::bodiesSpec      , EmptyValue::Refuse, "inline or pointer",                      "--bodies=pointer" },
    { "--answer-grade=", &Config::answerGradeSpec, EmptyValue::Refuse, "on or off",                              "--answer-grade=off" },
    { "--qsubject=",    &Config::qsubjectSpec    , EmptyValue::Refuse, "on, report or off",                      "--qsubject=off" },
    { "--skeleton=",    &Config::skeletonSpec    , EmptyValue::Refuse, "on or off",                              "--skeleton=off" },
    { "--lookup-stop=", &Config::lookupStopSpec  , EmptyValue::Refuse, "on or off",                              "--lookup-stop=off" },
    { "--exploratory-stop=", &Config::exploratoryStopSpec, EmptyValue::Refuse, "on or off",                      "--exploratory-stop=off" },
    { "--def-sigs=",     &Config::defSigsSpec,     EmptyValue::Refuse, "on or off",                              "--def-sigs=off" },
    { "--role=",        &Config::dumpRoleSpec    , EmptyValue::Refuse, "an edge family: import (call and all are a later slice)", "--role=import" },
    { "--connect=",     &Config::connectSpec     , EmptyValue::Refuse, "two or more symbol names, A,B[,C]",      "--connect=parseArgs,serialize,rankGraph" },
    { "--impact=",      &Config::impactSym       , EmptyValue::Refuse, "a symbol name",                          "--impact=parseArgs" },
    { "--mentions=",    &Config::mentionsSym     , EmptyValue::Refuse, "a symbol name",                          "--mentions=parseArgs" },
    { "--affected=",    &Config::affectedFiles   , EmptyValue::Refuse, "changed files or a symbol name",         "--affected=src/cli.h" },
    { "--verify=",      &Config::verifyClaim     , EmptyValue::Refuse, "a claim expression",                     "--verify='calls(parseArgs, readFile)'" },
    { "--help-task=",   &Config::helpTask        , EmptyValue::Refuse, "a task in words",                        "--help-task=\"review my changes before push\"" },

    // cache, index, history
    { "--cache=",       &Config::cacheFile       , EmptyValue::Refuse, "a cache file path",                      "--cache=.ripwirecache" },
    { "--index-out=",   &Config::indexOut        , EmptyValue::Refuse, "a base path for the index artifacts",    "--index-out=.ripwire/index" },
    { "--since=",       &Config::since           , EmptyValue::Refuse, "a git revision or date",                 "--since=HEAD~20" },
    { "--in=",          &Config::inDir           , EmptyValue::Refuse, "a root-relative directory under the root", "--in=src" },
    { "--scip=",        &Config::scipIndex       , EmptyValue::Refuse, "a SCIP index file path",                 "--scip=index.scip" },
    { "--pin-census=",  &Config::pinCensus       , EmptyValue::Refuse, "a census output file path",              "--pin-census=census.tsv" },

    // search and the --for lens
    { "--query=",       &Config::query           , EmptyValue::Refuse, "search terms",                           "--query=\"teleport pagerank\"" },
    { "--legend=",      &Config::legend          , EmptyValue::Refuse, "full, compact, dict, last or first",         "--legend=compact" },
    { "--grep=",        &Config::grep            , EmptyValue::Refuse, "a literal string to search for",         "--grep=parseArgs",
      nullptr, nullptr, &Config::grepGiven, kGrepDupMessage },
    { "--match=",       &Config::match           , EmptyValue::Refuse, "a tree-sitter s-expression pattern",     "--match='(call_expression)'" },
    { "--pattern=",     &Config::pattern         , EmptyValue::Refuse, "a code-shaped pattern",                  "--pattern='foo($X, ...)'" },
    { "--lint-rules=",  &Config::lintRulesDir    , EmptyValue::Refuse, "a rules directory path",                 "--lint-rules=lintrules/" },
    { "--lint-select=", &Config::lintSelect      , EmptyValue::Refuse, "a comma-separated PREFIX list, or '*'",  "--lint-select=cache-,goto" },
    { "--lint-ignore=", &Config::lintIgnore      , EmptyValue::Refuse, "a comma-separated PREFIX list, or '*'",  "--lint-ignore=naming-" },
    { "--for=",         &Config::forTask         , EmptyValue::Refuse, "a task in words",                        "--for=\"add retry to the http client\"" },
    { "--sections=",    &Config::sections        , EmptyValue::Refuse, "lego, compose, or lego,compose",         "--sections=lego,compose" },
    { "--lego=",        &Config::legoType        , EmptyValue::Refuse, "an interface or base-type name",         "--lego=Shape" },
    { "--exemplar=",    &Config::exemplar        , EmptyValue::Refuse, "what you are about to write",            "--exemplar=\"a JSON writer\"" },
    { "--recall=",      &Config::recall          , EmptyValue::Refuse, "a task in words",                        "--recall=\"how does the cache key work\"" },

    // neighborhood + call graph
    { "--around=",      &Config::around          , EmptyValue::Refuse, "a symbol name",                          "--around=parseArgs" },
    { "--callers=",     &Config::callers         , EmptyValue::Refuse, "a symbol name",                          "--callers=parseArgs" },
    { "--callees=",     &Config::callees         , EmptyValue::Refuse, "a symbol name",                          "--callees=parseArgs" },
    { "--uses=",        &Config::usesSym         , EmptyValue::Refuse, "a symbol name",                          "--uses=parseArgs" },
    { "--graph-query=", &Config::graphQuery      , EmptyValue::Refuse, "a graph-query expression",               "--graph-query='callers(name(\"parseArgs\"))'" },

    // skills, batch, cross-branch
    { "--scan-skill=",  &Config::scanSkillFile   , EmptyValue::Refuse, "a skill file path (any file, not just .md)", "--scan-skill=skills/ripwire-orient/SKILL.md" },
    { "--batch=",       &Config::batchFile       , EmptyValue::Refuse, "a batch file path, or - for stdin",      "--batch=queries.txt" },
    { "--edit-check=",  &Config::editCheckSym    , EmptyValue::Refuse, "a symbol name (file:name disambiguates)", "--edit-check=parseArgs" },
    { "--given=",       &Config::givenSpec       , EmptyValue::Refuse, "a symbol name, or a comma list (file:name disambiguates)", "--given=parseArgs" },
    { "--safe-delete=", &Config::safeDeleteSym   , EmptyValue::Refuse, "a symbol name (file:name disambiguates)", "--safe-delete=parseArgs" },
    { "--slice=",       &Config::sliceSpec       , EmptyValue::Refuse, "SYM (list its locals) or SYM:VAR (slice VAR; file:name:VAR disambiguates)", "--slice=parseArgs:argIndex" },
    { "--at=",          &Config::atSpec          , EmptyValue::Refuse, "FILE:LINE (a 1-based line) — the enclosing-definition chain there", "--at=src/main.cpp:120" },
    { "--slice-flow=",  &Config::sliceFlow       , EmptyValue::Refuse, "a flow direction: back|fwd|both (modifies --slice=SYM:VAR)", "--slice-flow=back" },
    { "--replace-symbol-body=", &Config::replaceSymbolBody, EmptyValue::Refuse, "a symbol name", "--replace-symbol-body=parseArgs" },
    { "--insert-before-symbol=", &Config::insertBeforeSymbol, EmptyValue::Refuse, "a symbol name", "--insert-before-symbol=parseArgs" },
    { "--insert-after-symbol=",  &Config::insertAfterSymbol,  EmptyValue::Refuse, "a symbol name", "--insert-after-symbol=parseArgs" },
    { "--edit-payload=",         &Config::editPayload,        EmptyValue::Refuse, "a payload file path, or - for stdin", "--edit-payload=replacement.cpp" },
    { "--edit-target-file=",     &Config::editTargetFile,     EmptyValue::Refuse, "a target file-path substring", "--edit-target-file=src/cli.h" },
    { "--edit-plan=",            &Config::editPlan,           EmptyValue::Refuse, "a versioned edit plan JSON file", "--edit-plan=plan.json" },
    { "--eval-stray=",  &Config::evalStray       , EmptyValue::Refuse, "a labelled TSV file path",               "--eval-stray=bench/strayverdicts.tsv" },
    { "--from-trace=",  &Config::fromTrace       , EmptyValue::Refuse, "a trace file path, or - for stdin",      "--from-trace=crash.txt" },
    { "--run-trace=",   &Config::runTrace        , EmptyValue::Refuse, "a shell command line to execute",        "--run-trace=\"make -j\"" },
    { "--with-profile=",&Config::withProfile     , EmptyValue::Refuse, "a profile report holding a #PROF_TSV block", "--with-profile=report.txt" },

    // the lane plan's two inputs (each refused alone by validateConfig)
    { "--task=",        &Config::laneTask        , EmptyValue::Refuse, "a goal in words",                        "--task=\"add a --since filter\"" },
    { "--brief=",       &Config::laneBrief       , EmptyValue::Refuse, "a brief file path",                      "--brief=lanes_brief.txt" },

    // ── §B5: the 23 arms that used to be hand-written in parseArgs ──────────────────────────────────────
    // Each was exactly "assign one member (+ set one or two companion bools)", which this table can express
    // once it has the isSetFlag columns. Grouped and ordered as they stood in the chain so a reviewer can
    // diff the move; the ONLY behaviour that changes is the four §B5 rows marked below.
    //
    // Prefix-collision check, done once so it need not be redone per row: no row's prefix is a prefix of
    // another's (`--scan-skill=` vs `--scan-skills=` differ at the byte after "--scan-skill", so neither
    // matches the other), and the exact-match kBoolFlags scan runs FIRST, so every bare `--owners` /
    // `--whereis` / `--flags` / `--situ` / `--html` / ... still lands on its bool row exactly as before.

    // §B5 FIX - a network TRANSPORT selector. `--listen=` (a $PORT that expanded to nothing) used to become
    // a live stdio MCP server at exit 0, answering a full tools/call on stdout; `--listen=notaspec` refuses
    // loudly one keystroke away. Also sets c.mcp: --listen implies --mcp.
    { "--listen=",         &Config::listen          , EmptyValue::Refuse, "HOST:PORT, or a bare PORT for loopback",           "--listen=127.0.0.1:8765",
      &Config::mcp },
    // task E: the --lsp languageId→tag alias map FILE (defaults compiled; see lsp_langmap.h). An empty
    // value is the same class --ack-only=/--scope= refuse: `$VAR` that expanded to nothing must never
    // silently change which map answers.
    { "--lsp-langmap=",    &Config::lspLangMap      , EmptyValue::Refuse, "a file mapping LSP languageId declarations to ripwire tags", "--lsp-langmap=lsp-langmap.toml" },
    // §B5 FIX - was byte-identical to bare `--owners`, while `--owners=` reads as "restrict to SYM" and SYM
    // is missing. The bare form is the kBoolFlags row and stays the way to ask for the whole report.
    { "--owners=",         &Config::ownersSym       , EmptyValue::Refuse, "a symbol name (restricts the report to its file)", "--owners=parseArgs",
      &Config::owners },
    // §B5 FIX - was byte-identical to the DEFAULT MAP: a caller asked which findings to ack and got an atlas.
    // `--ack-only=gating` alone already exits 1, so the empty form was the only unguarded spelling.
    { "--ack-only=",       &Config::qualityAckOnly  , EmptyValue::Refuse, "one or more kind/id substrings, comma-separated",  "--ack-only=complexity" },
    // P1 — same ruling as --ack-only= one line up, for the same reason: an EMPTY scope is the one spelling
    // that reads as "everything is mine", which is the exact belief this flag exists to stop an agent
    // holding in a shared tree. `--scope=` (an unset shell variable) must never expand to a blanket ack.
    { "--scope=",          &Config::qualityScope    , EmptyValue::Refuse, "one or more path globs, comma-separated",          "--scope=src/quality.h" },
    // qd-memory-degrade: `--quality-kinds=` (an unset variable) must not read as "every kind" — the caller asked for a subset
    { "--quality-kinds=",  &Config::qualityKinds    , EmptyValue::Refuse, "one or more quality kinds, comma-separated",       "--quality-kinds=dead-code,duplication" },
    { "--quality-off=",    &Config::qualityOff      , EmptyValue::Refuse, "super-linear or super-linear:<lang>, comma-separated", "--quality-off=super-linear" },
    // --regex= sets the pattern AND the regex-mode bool; it already called refuseEmptyValue directly and the
    // table prints the SAME sentence, so this row is byte-identical to the arm it replaces.
    { "--regex=",          &Config::grep            , EmptyValue::Refuse, "a regular expression",                             "--regex='parse[A-Z]'",
      &Config::grepRegex, nullptr, &Config::grepGiven, kGrepDupMessage },

    // M6 (capture-audit 2026-09-04): the bare-or-filter forms used to be EmptyValue::Meaningful — "" was read
    // as the bare flag, since the value is an OPTIONAL narrowing. The shell is why that reading was wrong:
    // `--dead-code=$DIR` with an unset $DIR became a repo-wide scan, `--pr-context=$BASE` the working-tree
    // default, `--stray-content=$REF` a sweep of every ref, each at exit 0 with an empty stderr — a different
    // question, answered as if it were the one asked. --test-gate= left the block on 2026-08-24 for exactly
    // this; the rest follow it now. ONLY the bare spelling selects the default. Gate: emptyvaluerefusecheck.sh.
    { "--cochange=",       &Config::cochangeFile    , EmptyValue::Refuse, "a changed file path to seed the pair report (bare --cochange ranks every pair)", "--cochange=src/cli.h", &Config::cochange },
    { "--situ=",           &Config::situFiles       , EmptyValue::Refuse, "changed files, F1,F2 (bare --situ reads git diff)", "--situ=src/cli.h", &Config::situ },
    // `--test-gate=` left the Meaningful block above on 2026-08-24: "" ≡ the bare git-diff form meant an
    // unset shell variable silently gated a DIFFERENT question, on a verb whose exit code gates a merge —
    // the same ruling --dmm=/--quality-delta= below carry for their half-typed ranges. (The unparseable-
    // FILES refusal itself is per-item, in main's --test-gate arm; gate: testgaterefusecheck.sh.)
    { "--test-gate=",      &Config::testGateFiles   , EmptyValue::Refuse, "changed files, F1,F2", "--test-gate=src/cli.h", &Config::testGate },
    { "--scan-skills=",    &Config::scanSkillsDir   , EmptyValue::Refuse, "a skills directory path (bare --scan-skills scans ./.agents/skills and the Claude and Codex skill homes, never the root)", "--scan-skills=skills/", &Config::scanSkills },
    { "--dead-code=",      &Config::deadCodeDir     , EmptyValue::Refuse, "a directory or path substring to scope the candidates (bare --dead-code scans the whole tree)", "--dead-code=src/", &Config::deadCode },
    { "--pr-context=",     &Config::prContextBase   , EmptyValue::Refuse, "a base ref (bare --pr-context reads the working tree)", "--pr-context=main", &Config::prContext },
    { "--stray-content=",  &Config::strayFilter     , EmptyValue::Refuse, "a ref-name substring filter (bare --stray-content sweeps every ref)", "--stray-content=lane/", &Config::strayContent },
    { "--flags=",          &Config::darkFlagsFilter , EmptyValue::Refuse, "a gate-name substring filter (bare --flags lists every gate)", "--flags=RIPWIRE_", &Config::darkFlags },
    { "--doc-drift=",      &Config::docDriftFilter  , EmptyValue::Refuse, "a document-path substring filter (bare --doc-drift scans every document)", "--doc-drift=README", &Config::docDrift },
    // P3.2: unlike --doc-drift's SUBSTR filter, a bare value here is a real usage error — "" cannot name a
    // plan file, so Refuse (not Meaningful) is the right form, same reasoning --from-trace= already carries.
    { "--plan-lint=",      &Config::planLintFile    , EmptyValue::Refuse, "a plan/design markdown file path", "--plan-lint=wave-plan.md" },
    // `--field-affinity=STRUCT` narrows to one struct; the bare form (the whole-repo ranking) is the primary way
    // to ask, and the ONLY spelling that selects it (M6 above).
    { "--field-affinity=", &Config::fieldAffinityStruct, EmptyValue::Refuse, "a struct or class name (bare --field-affinity ranks every struct)", "--field-affinity=Symbol", &Config::fieldAffinity },
    // --dmm= is Refuse, not Meaningful, even though the BARE --dmm is a real form: `--dmm=` is a half-typed
    // range, and silently running the working-tree comparison for it would answer a question nobody asked.
    { "--dmm=",            &Config::dmmRange, EmptyValue::Refuse, "a commit, or a RANGE A..B (bare --dmm compares the working tree against HEAD)",
      "--dmm=HEAD~1..HEAD", &Config::dmm },
    // R-I: `--quality-delta=` is Refuse for the SAME reason `--dmm=` is — the value is a half-typed range,
    // and silently running the working-tree-vs-baseline comparison for it would answer a question nobody
    // asked, on a verb whose exit code gates a merge. Declared AFTER `--quality-panel=` would be harmless
    // (no shared prefix) but it sits beside --dmm= because the two rows carry the identical grammar.
    { "--quality-delta=",  &Config::qualityDeltaRange, EmptyValue::Refuse,
      "a commit, or a RANGE A..B of git refs (bare --quality-delta compares the working tree against the baseline)",
      "--quality-delta=HEAD~1..HEAD", &Config::qualityDelta },
    // `--quality-panel=PRESET` selects a preset; the bare form is the `default` preset and the only spelling
    // that selects it (M6 above). An UNKNOWN value is refused in validateModifierGuards with the supported
    // list — falling back to a preset the caller did not name would be a silently different report.
    { "--quality-panel=",  &Config::qualityPanelPreset , EmptyValue::Refuse, "a preset name (bare --quality-panel is the default preset)", "--quality-panel=default", &Config::qualityPanel },
    // --html=FILE-or-stdout keeps Meaningful on purpose: `--html=` is `--html` (write to stdout) — a VISIBLE,
    // harmless answer, not a different question, which is the M6 distinction. --quality-ack=REASON is the
    // same shape with one more rule (H10): the reason-carrying spelling implies the --quality-delta report it
    // acks (validateConfig sets it, where the bare arm used to), while `--quality-ack=` — a reason-less ack,
    // exactly the bare spelling — is refused there without an explicit --quality-delta: HandlerRefuses.
    { "--html=",           &Config::htmlFile        , EmptyValue::Meaningful, nullptr, nullptr, &Config::html },
    { "--quality-ack=",    &Config::qualityAckReason, EmptyValue::HandlerRefuses, nullptr, nullptr, &Config::qualityAck },   // validateConfig: "pass --quality-delta with it"

    // the handler refuses an empty value with its own verb-specific sentence - byte-identical to before the
    // move, because the row does NOT refuse here. Each names the refusing site so a reader can check it.
    { "--merge-scout=",    &Config::mergeScout      , EmptyValue::HandlerRefuses, nullptr, nullptr, &Config::mergeScoutFlag },   // "--merge-scout needs REF[,REF...]"
    { "--whereis=",        &Config::whereis         , EmptyValue::HandlerRefuses, nullptr, nullptr, &Config::whereisFlag },      // "--whereis needs a symbol"
    { "--exercises=",      &Config::exercisesFile   , EmptyValue::HandlerRefuses, nullptr, nullptr, &Config::exercisesFlag },    // "--exercises needs a test file"
    { "--community=",      &Config::communityId     , EmptyValue::HandlerRefuses, nullptr, nullptr, &Config::communityFlag },    // "--community needs a module ID"
    { "--flip=",           &Config::flipGate        , EmptyValue::HandlerRefuses, nullptr, nullptr, &Config::flipFlag },         // validateConfig + the --flags handler
    { "--layout=",         &Config::layoutStruct    , EmptyValue::HandlerRefuses, nullptr, nullptr, &Config::layoutFlag },       // "--layout needs a struct/class name"
    { "--note-add=",       &Config::noteAdd         , EmptyValue::HandlerRefuses, nullptr, nullptr, &Config::noteAddFlag },      // "--note-add: want \"TARGET: text\""
    { "--pack-task=",      &Config::packTask        , EmptyValue::HandlerRefuses, nullptr, nullptr, &Config::packTaskFlag },     // "--pack-task: a task string is required"
};

// Does THIS build ship the flag spelled `prefix`? Asked by the surfaces that COMPOSE a command for someone
// else to run — the task router is the first — because a recommendation carrying a flag the parser it will
// be handed to has no row for exits non-zero on the first paste. The table is the only honest answer: a
// hand-kept list of "flags we have" is a second source that drifts, which is the disease §B5 above treats.
inline constexpr bool shipsViewFlag( std::string_view prefix ) noexcept
{
    return std::ranges::any_of( kViewFlags, [prefix]( const ViewFlag& vf ) { return vf.prefix == prefix; } );
}

// §B5 - the column above is only a decision if the build enforces it. `needs`/`example` are the Refuse
// sentence's two halves: a Refuse row without them would print "it needs (null)", and a Meaningful or
// HandlerRefuses row that carries them is a row whose author wrote a refusal the scan will never print -
// both are the "declared one thing, does another" shape this table exists to make impossible.
consteval bool viewFlagEmptyPolicyIsWellFormed() noexcept
{
    for( const ViewFlag& vf : kViewFlags )
    {
        const bool hasSentence = vf.needs != nullptr && vf.example != nullptr;
        if( ( vf.onEmpty == EmptyValue::Refuse ) != hasSentence )
        {
            return false;
        }
        if( ( vf.needs == nullptr ) != ( vf.example == nullptr ) )
        {
            return false; // never half a sentence
        }
    }
    return true;
}

static_assert( viewFlagEmptyPolicyIsWellFormed(),
               "a kViewFlags row's EmptyValue does not match its needs=/example= columns - EmptyValue::Refuse "
               "needs both (they ARE the refusal sentence); Meaningful and HandlerRefuses must carry neither, "
               "or the row claims a refusal applyViewFlag will never print" );

// §B8.2 — the NUMERIC arms, as the third table. `--x=N` is the surface's other repeated shape and it was
// still nine hand-written `if` arms, which is exactly how those nine ended up with a refusal DIALECT of
// their own: one fixed sentence per flag, printed for every bad value, with neither the offending value
// nor an example in it. `--zoom=` and `--zoom=zzq` produced BYTE-IDENTICAL stderr, so a caller whose
// $DEPTH expanded to nothing could not tell an unset variable from a typo — while --limit/--offset (one
// function away) and the compliant kViewFlags rows both echo the value and show what to type.
//
// The columns are the whole refusal: `wanted` is the DOMAIN in the refusal's voice, `example` is runnable
// and inside that domain, and `most` is the domain's ceiling. A new numeric flag now inherits the shared
// sentence by filling those in, the same way a new value-taking flag inherits the empty-value refusal.
//
// `most` matters for exactly one row today (§B8.1: --connect-radius' 1..12 band); everything else sits at
// kIntFlagMax, which is parsePosInt's own ceiling restated, so `v > most` is unreachable there and the
// accepted set is bit-for-bit what it was. The parse itself is still parsePosInt/parseNonNegInt — this
// table changed which SENTENCE a rejected value gets, never which values are rejected.
inline constexpr int kIntFlagMax        = 1000000000;    // parsePosInt/parseNonNegInt's own overflow ceiling
inline constexpr int kConnectRadiusMax  = 12;            // == connectcfg::kMaxRadius (static_assert at the seam in main.cpp)
// --lint-max-per-rule's domain ceiling. The budget is multiplied twice downstream — 20x for the atoms/cache packs' engine
// budget (verbs_lint.h lintPackQueryBudget) and 10x more for a floored answer's findings_next= (lintrules.h
// lintNextMaxPerRule) — so the ceiling keeps both products representable in std::size_t: == kIntFlagMax wherever size_t is
// 64 bits, lower where it is 32 (CodeRabbit 5468003465). Refused above it, never saturated (§B8.1), and the continuation
// saturates at this same value so the call it names is always one this table accepts.
inline constexpr int kLintMaxPerRuleMost = int( std::min<std::size_t>( std::size_t( kIntFlagMax ), std::numeric_limits<std::size_t>::max() / 200 ) );

struct IntFlag
{
    std::string_view prefix;
    int Config::*    member;
    bool             isZeroAllowed;                 // 0 is IN the domain (--top-k=0 = payload only, --detail=0 = off)
    int              most;                          // domain ceiling — refused, not clamped (§B8.1)
    const char*      wanted;                        // the domain, worded for the refusal
    const char*      example;                       // runnable, and inside the domain
    const char*      deprecation = nullptr;         // printed on ACCEPT (the flag still works, it is on the way out)
    int  Config::*   memberAlso  = nullptr;         // --grep-context= sets the before AND after windows
    bool Config::*   isSetFlag   = nullptr;         // companion bool: --zoom= selects the verb, --top-k= records explicitness
};

inline constexpr IntFlag kIntFlags[] =
{
    // graph shaping
    { "--zoom=",             &Config::zoomDepth,     false, kIntFlagMax,       "a positive integer depth",   "--zoom=2",
      nullptr, nullptr, &Config::zoom },
    // P4 (L7): how many hierarchy levels --zoom PRINTS from the top (the default is 2, disclosed as shown_levels=);
    // 0 = every level. isSetFlag records explicitness so the bare modifier can be refused (it shapes --zoom only).
    { "--zoom-levels=",      &Config::zoomLevels,    true,  kIntFlagMax,       "a non-negative integer (0 = every level)", "--zoom-levels=0",
      nullptr, nullptr, &Config::zoomLevelsSet },
    { "--connect-radius=",   &Config::connectRadius, false, kConnectRadiusMax, "an integer in 1..12",        "--connect-radius=6" },

    // budgets + the ranked head
    { "--max-tokens=",       &Config::maxTokens,     false, kIntFlagMax,       "a positive integer",         "--max-tokens=16000" },
    // r27-emitters T2: --top-k=0 means "emit NO ranked map, only the explicitly requested payload"
    // (--expand/--outline/--pack-signatures/--pack-top-n). It used to be refused outright, so a caller
    // asking for one 1.4 KB body had no way to drop the 22 KB ride-along map and `--top-k=0 --expand=X`
    // produced ZERO bytes — the requested body vanished with it. isZeroAllowed is that decision; `--top-k=`
    // (empty) is still rejected, so the old "silently becomes 0 = emit ALL symbols" trap stays closed.
    { "--top-k=",            &Config::topK,          true,  kIntFlagMax,       "a non-negative integer (0 = suppress the ranked map, payload only)", "--top-k=200",
      nullptr, nullptr, &Config::topKExplicit },
    { "--pack-top-n=",       &Config::packTopN,      false, kIntFlagMax,       "a positive integer",         "--pack-top-n=10",
      "ripwire: --pack-top-n is deprecated — use --pack-task/--detail instead (unchanged behavior for now)\n" },
    { "--detail=",           &Config::detail,        true,  kIntFlagMax,       "a non-negative integer (0 = off)", "--detail=2" },
    // knob-honesty-068: the per-rule lint budget (kLintMaxPerRule is the default); a modifier of --lint/--lint-rules,
    // refused alone (validateLintSelectionModifierGuards) — the floored answer's findings_next= is the call that spells it.
    { "--lint-max-per-rule=", &Config::lintMaxPerRule, false, kLintMaxPerRuleMost, "a positive integer",       "--lint-max-per-rule=50000" },
    // --cochange-recur=K: K is a count of SUB-WINDOWS, so it is bounded by kCoRecurSubWindows in practice;
    // the parser accepts any positive integer and the verb reports zero pairs above the ceiling rather than
    // refusing — an empty result under a disclosed min_recur= is a truthful answer, not an error.
    { "--cochange-recur=",   &Config::cochangeRecur, false, kIntFlagMax,       "a positive integer",         "--cochange-recur=2" },
    // --slice-depth=N (lane/or-arise rung 2): the --slice-flow BFS depth bound. The 1..32 band is a parse-time
    // domain (`most`), not a cross-flag contract; needing --slice-flow at all IS cross-flag (validateConfig).
    { "--slice-depth=",      &Config::sliceDepth,    false, 32,                "an integer in 1..32",        "--slice-depth=4" },

    // the grep context windows (ripgrep -B/-A/-C)
    { "--grep-before=",      &Config::grepBefore,    true,  kIntFlagMax,       "a non-negative integer",     "--grep-before=3" },
    { "--grep-after=",       &Config::grepAfter,     true,  kIntFlagMax,       "a non-negative integer",     "--grep-after=3" },
    { "--grep-context=",     &Config::grepBefore,    true,  kIntFlagMax,       "a non-negative integer",     "--grep-context=3",
      nullptr, &Config::grepAfter },

    // §B8.2 verifier finding N4 (W2FIX-CLI) — the ego graph and the pack-task fan-out/lane-plan forms.
    // parsePosInt underneath (not parseNonNegInt), same as the rest of this table; `most` stays kIntFlagMax
    // for --partition/--plan-lanes because their real 2..16 band is a CROSS-FLAG contract (needs --pack-task
    // / --task first) enforced in validateConfig with its own message, not a parse-time domain.
    { "--around-depth=",     &Config::aroundDepth,     false, kIntFlagMax,     "a positive integer",         "--around-depth=3" },
    { "--around-fanout=",    &Config::aroundFanout,    false, kIntFlagMax,     "a positive integer",         "--around-fanout=50" },
    // --partition=N: the fan-out form of --pack-task (2..16 agents; range checked in validateConfig)
    { "--partition=",        &Config::partitionCount,  false, kIntFlagMax,     "a positive integer",         "--partition=4" },
    // sets TWO members: the count here AND the companion bool (the bare `--plan-lanes` --brief form is the
    // kBoolFlags row above); 2..16 is enforced in validateConfig alongside the task-xor-brief contract.
    { "--plan-lanes=",       &Config::planLaneCount,   false, kIntFlagMax,     "a positive integer",         "--plan-lanes=3",
      nullptr, nullptr, &Config::planLanesFlag },
    // VT-1: --run-trace's command cap in SECONDS (default 600 when unset; the cross-flag "modifies
    // --run-trace only" contract is validateConfig's, not a parse-time domain — same split as --partition).
    { "--run-timeout=",      &Config::runTimeoutSec,   false, kIntFlagMax,     "a positive integer (seconds)", "--run-timeout=60" },
    // issue #594: --help-task's answer deadline in MILLISECONDS (the cross-flag "modifies --help-task only" contract is
    // validateConfig's). The 600000 ceiling is ten minutes: a deadline longer than that is not a hook budget.
    { "--deadline-ms=",      &Config::helpTaskDeadlineMs, false, 600000,       "an integer in 1..600000 (milliseconds)", "--deadline-ms=6000" },
};

// Tripwire (house style): the `--` surface is 149 arms. Adding or removing one must move exactly one of
// these counters, so a new flag cannot land without a reader deciding — and recording — which shape it
// is. kHandWrittenFlagArms counts the arms still spelled out in parseArgs: value-parsing, multi-member,
// deprecation-warning and nested-value arms, none of which a table can express honestly.
// W2FIX-CLI (§B8.2 finding N4): 44 → 40 — --around-depth=/--around-fanout=/--partition=/--plan-lanes=
// moved from hand-written arms into kIntFlags rows (4 fewer hand, 4 more table; kTotalFlagArms unchanged).
//
// §B5 (capture-audit-4): 40 → 17. The four un-swept arms were the SYMPTOM; the 40-arm surface outside the
// table was the disease, so 23 of them became kViewFlags rows (33 → 56) once that table grew the EmptyValue
// and isSetFlag columns. kTotalFlagArms is unchanged, which is exactly what this tripwire is for: a move is
// a move, and it must not look like an addition. What is LEFT is the honest residue, and each kind is here
// because a table row could not hold it without lying:
//   • a VECTOR member          --exclude= (push_back), --expand= / --outline= (comma-split into vector)
//   • a PARSE, not an assign   --token-budget= / --max-file-size= / --pack-budget-bytes= (byte sizes into a
//                              size_t/u64), --limit= / --offset= (their own out-of-range sentence)
//   • an ENUM value            --order= / --rank-by= / --color-by= / --format= / --export= (a value SET,
//                              and a refusal that must list it)
//   • a WARNING on accept      --most-important-last / --stable / --no-auto-order / --readability (deprecated
//                              aliases that warn once per RUN, not per flag — state a BoolFlag row has
//                              nowhere to keep)
//   • a bare no-op / bare pair --route, --quality-ack (the =REASON form is a kViewFlags row)
inline constexpr std::size_t kHandWrittenFlagArms = 28;   // +1 lane/ls1-legendseen (2026-11-18): --legend-seen=FILE (value arm taking a path, same shape as --legend-have=: read in main.cpp, never against a closed set here); +1 lane/legend-ref-cli (2026-11-16): --legend-have= (value arm taking a dictionary version, same shape as --mcp-legend= but open-valued: the value is checked against legenddict::dictionaryVersion() in main.cpp, not against a closed set here, because cli.h cannot include legenddict.h without shifting declaration order); +2 lane/lean-answers-068 (2026-10-07): --whereis-listing= and --mcp-legend= (closed-value arms, same shape as --grep-in=); +1 #350 (2026-09-28): --max-memory= (byte-size arm, same shape as --max-file-size=); +1: --color-by= (enum-value arm); +3 G3 (2026-08-15 harvest): --and=/--not=/--grep-scope= (repeatable-value arms, same shape as --exclude=); +1 R-H: --grep-in= (closed-value arm, same shape as --grep-scope=); +1 lane/flag-biggest-first (2026-09-23): --readability (deprecation-warning alias, same shape as --stable/--most-important-last/--no-auto-order) — its kBoolFlags row is renamed to --biggest-first (same Config::readability member), so the old spelling moves OUT of the table and becomes a hand-written arm, per the house rule that deprecation-warning aliases stay hand-written
inline constexpr std::size_t kTotalFlagArms = 244;  // +1 fn074/for-given (2026-12-15): --given= (kViewFlags row) — the --for answer reranked around confirmed sites, forgiven.h; +1 explain-rank=all (2026-12-16): --explain-rank=all (kViewFlags row). +1 explain-rank (2026-12-16): --explain-rank (kBoolFlags row) — the learned stage-2 pass's per-row read-back. +1 lane/qd-superlinear-s1 (2026-11-29): --quality-off= (kViewFlags row) — the super-linear kind's kill switch, the kind or one language's table, also RIPWIRE_QUALITY_OFF; +2 #477 slice 1 (2026-11-28): --dump-graph (kBoolFlags row) and --role= (kViewFlags row) — the lossless file/import graph export for tool consumers, dumpgraph.h; +1 lane/exploratory-stop (2026-12-01): --exploratory-stop= (kViewFlags row) — on|off, EXPLORATORY-STOP, an impact answer's proven coverage (covered_d=, stop=), lookupstop.h; +1 lane/stop-page (2026-12-01): --lookup-stop= (kViewFlags row) — on|off, S4 STOP-PAGE, the stop page of an exact lookup answer, lookupstop.h; +1 lane/s3s6 (2026-11-30): --def-sigs= (kViewFlags row) — on|off, S6 SIG-ON-DEFS, the signature line on a --defs row and on the where-defined tiny page, defsigswitch.h; +1 lane/orient-skeleton (2026-12-01): --skeleton= (kViewFlags row) — on|off, a whole-repo orient question's page 1 as the directory skeleton, forskeleton.h; +1 lane/qsubject-core (2026-11-30): --qsubject= (kViewFlags row) — on|off, the report-only subject= on a --for answer's root, questionsubject.h; +1 lane/answer-grade (2026-11-29): --answer-grade= (kViewFlags row) — on|off, the report-only set= grade on a --for answer's callers and definitions blocks, answergrade.h; +1 lane/history-honesty (2026-11-26): --include-bots (kBoolFlags row) — the churn / co-change walks keep bot-authored commits, gitmine.h WHOSE HISTORY; +1 lane/nb1-nobodies-flag (2026-11-21, owner ruling 162): --bodies= (kViewFlags row) — inline|pointer, the form of the bodies on a --for answer's first page, forbodyptr.h; +1 lane/fmt2-rowlines (2026-11-21, owner ruling 153): --rows= (kViewFlags row) — lines|elements, the form of a --for answer's <sigs>/<tail> rows, forrowlines.h; +1 task E (2026-10-25, #440): --lsp-langmap= (kViewFlags row) — the --lsp client languageId→tag alias map file, config not recompile; +1 lane/ls1-legendseen (2026-11-18): --legend-seen= (hand-written value arm, see kHandWrittenFlagArms); +1 lane/rt1-route (2026-11-18): --no-verb-route (kBoolFlags row) — the --for answer, never routed to the verb the question names (verbs_forroute.h); +1 lane/af1-answerfirst (2026-11-18): --page-bytes= (kViewFlags row) — the page size (and page) of the answer-first --for answer, forpages.h; +1 lane/legend-ref-cli (2026-11-16): --legend-have= (hand-written value arm, see kHandWrittenFlagArms); +1 lane/route-hook-cold (2026-11-10, issue #594): --deadline-ms= (kIntFlags row) — --help-task answers in time or abstains while a detached child warms the index; +1 lane/defs-lookup (2026-10-27): --defs= (kViewFlags row) — the definitions each name binds (defslookup.h); +1 lane/qd-memory-degrade (2026-10-14): --quality-kinds= (kViewFlags row) — run only the named quality kinds of the range form (the replay a degraded answer names); +1 lane/whereis-lean (2026-10-10, review C1): --whereis-full-text (kBoolFlags row) — the same --whereis page with every t= line whole, the <t_cut next=> replay; +1 lane/lean-trio (2026-10-10): --show-stale (kBoolFlags row) — prints the stale-ack rows a regression-free --quality-delta collapses; +1 lane/map-inventory-d7 (2026-10-08): --no-inventory (kBoolFlags row) — the default map without its <inv> tier; +1 knob-honesty-068 (2026-10-07): --lint-max-per-rule= (kIntFlags row) — the per-rule lint budget a floored answer's findings_next= names; +2 lane/lean-answers-068 (2026-10-07): --whereis-listing= and --mcp-legend= (hand-written closed-value arms, see kHandWrittenFlagArms); +1 lane/mcp-tool-profile-065 (2026-09-26): --mcp-tools= (kViewFlags row) — list only a subset of the MCP tools (names and/or the core/full profiles); +1 #350 (2026-09-28): --max-memory= (hand-written byte-size arm, see kHandWrittenFlagArms); +1 lane/flag-biggest-first (2026-09-23): --readability renamed to --biggest-first, kept working as a hand-written deprecated alias (see kHandWrittenFlagArms); +1 lane/r1-for-sections-stub (2026-09-19, L2/B1): --sections= (kViewFlags row) — the closed-set opt-in that restores the <lego>/<compose> sections --for collapses to a counted stub by default; +1 --lsp (kBoolFlags row, 2026-09-15): the navigation LSP server stdio entry point — Phase 1 PoC, docs/LSP.md; +1 lane/recent-scope (2026-09-12, C1-b): --in= (kViewFlags row) — the directory-scoped <recent scope=> block of --rank-by=churn-decay; +2 P4 (capture-audit 2026-09-04, lane L7): --zoom-levels= (kIntFlags row, the printed-levels ceiling) and --include-builtins (kBoolFlags row, the external-surface builtin opt-in); +1 P9 (capture-audit 2026-09-04, lane L8): --no-post-check (kBoolFlags row, the edit receipt's folded verification opt-out); +1 lane/ca-L2 (2026-09-04, H11): --allow-dirty (kBoolFlags row) — the explicit consent --quality-baseline needs before it pins a floor on a tree that differs from HEAD; +1 lane/n6-c (2026-09-03): --no-ignore (kBoolFlags row, the .gitignore-by-default escape hatch); +1 lane/af-scope (2026-08-29): --scope= (kViewFlags row, the quality-delta ownership partition); +1 --quality-delta= (kViewFlags, R-I ref-pair form); +1 --help-task= (kViewFlags); +2 VT-1: --run-trace= (kViewFlags) and --run-timeout= (kIntFlags); +1: --handoff (kBoolFlags row); +1 --readability (kBoolFlags row); +2 §CLIO: --cochange-groups (kBoolFlags), --cochange-recur= (kIntFlags); +1 --context-ratio (kBoolFlags row); +1 --nonlocal-state (kBoolFlags row); +2 --field-affinity (kBoolFlags) and --field-affinity= (kViewFlags); +1 --comment-coherence (kBoolFlags row); +2 --dmm (kBoolFlags) and --dmm= (kViewFlags); +2 --quality-panel (kBoolFlags) and --quality-panel= (kViewFlags); +1 --naming-consistency (kBoolFlags row); +1 --naming-locals (kBoolFlags row, local-variable-indexing plan Phase 2); +1 --skipped (kBoolFlags row, §P0.5d itemization); +1 --with-profile= (kViewFlags row, the --lint × #PROF_TSV heat join); +1 --color-by= (hand-written enum-value arm); +1 --sarif (kBoolFlags row, W1-SARIF: SARIF 2.1.0 export for --lint); +1 --signatures-only (kBoolFlags row, T3 terminal-by-default --for opt-out); +3 L7: --lint-catalog (kBoolFlags), --lint-select= and --lint-ignore= (kViewFlags); +3 G3 (2026-08-15 harvest): --and=/--not=/--grep-scope= (hand-written arms); +1 R-H: --grep-in= (hand-written arm); +1 R2: --pattern= (kViewFlags row, the code-shaped structural search); +1 lane/safe-delete (2026-08-21): --safe-delete= (kViewFlags row, the composed "can I delete this?" read); +1 lane/compact-conceptual (2026-08-22): --auto-bodies (kBoolFlags row, the compact-conceptual-serving opt-out); +5 CLI edit bridge (2026-08-27): --replace-symbol-body=/--insert-before-symbol=/--insert-after-symbol=/--edit-payload=/--edit-target-file= (kViewFlags rows); +1 --handles (kBoolFlags row, grep edit handles); +1 --legend= (kViewFlags row, compact schema dialect); +3 edit-plan: --edit-plan= (kViewFlags) and --dry-run/--apply (kBoolFlags rows); +1 --agent= (kViewFlags row, the --doctor Codex surface); +1 lane/paper-slice (2026-08-28): --slice= (kViewFlags row, the ARISE-motivated def-use slice); +1 lane/af-planlint (2026-08-29): --plan-lint= (kViewFlags row, the PLAN-format structure gate, P3.2); +2 lane/or-arise (2026-08-30): --slice-flow= (kViewFlags row) and --slice-depth= (kIntFlags row) — the ARISE rung-2 cross-statement data-flow slice; +1 lane/at-seed (2026-08-30): --at= (kViewFlags row) — the FILE:LINE enclosing-chain report, with the @FILE:LINE selector spelling resolved in graph.h (no flag arm of its own); +1 CARD-1 phase 2 (2026-08-31): --pin-census= (kViewFlags row) — the eval-only S6-C silent-pin census, written beside the map and never into it
static_assert( std::size( kBoolFlags ) + std::size( kViewFlags ) + std::size( kIntFlags ) + kHandWrittenFlagArms == kTotalFlagArms,
               "a --flag arm was added or removed without updating the ledger above — count the arms in parseArgs and fix the counter" );

// ── the kViewFlags scan, as its own function ────────────────────────────────────────────────────────
// Three outcomes, named rather than encoded as a bool-plus-side-effect: the argv element is not a view
// flag at all; it is one and its value was assigned; or it is one whose value is EMPTY and was refused
// (§A9 V1-4). Lifted out of parseArgs because it is a LOOP WITH AN EARLY BAILOUT inside the argv loop
// inside the "--" guard — three nesting levels the caller does not otherwise need — and because "which
// flag matched, and did its value survive" is one question with one answer.
enum class ViewFlagMatch : std::uint8_t { NoMatch, Assigned, Refused };

// The view flags whose value is a PATH (lennix1337's list from PR #44, plus --in=/--doc-drift=/--exclude= added in
// the D3 fix round): the one set whose value takes the program's path spelling at intake (os::normalize_path_arg).
// A --grep pattern, a symbol or a number must never be rewritten. NOT here, deliberately: --scope= (one or more
// comma-separated GLOBS — '\' is the glob escape character, not a separator to rewrite) and --layout= (a struct/class
// name, never a path).
inline constexpr std::string_view kPathValuePrefixes[] =
{
    "--eval-mined=", "--eval-skills=", "--arch=", "--cache=", "--index-out=", "--scip=", "--pin-census=",
    "--lint-rules=", "--exercises=", "--cochange=", "--situ=", "--test-gate=", "--scan-skills=", "--dead-code=",
    "--plan-lint=", "--scan-skill=", "--batch=", "--at=", "--edit-payload=", "--edit-target-file=", "--edit-plan=",
    "--eval-stray=", "--from-trace=", "--with-profile=", "--brief=", "--html=", "--affected=",
    "--in=", "--doc-drift=", "--exclude=", "--lsp-langmap="
};

// intake: a path-valued flag's value takes the program's path spelling here, once (argv storage is mutable, and Config
// borrows it as a view, so the rewrite is in place and never longer). POSIX: nothing — os::normalize_path_arg is empty.
inline void normalizePathValueAtIntake( std::string_view prefix, std::string_view value ) noexcept
{
    if( std::ranges::find( kPathValuePrefixes, prefix ) != std::ranges::end( kPathValuePrefixes ) )
    {
        os::normalize_path_arg( const_cast<char*>( value.data() ) );
    }
}

inline ViewFlagMatch applyViewFlag( std::string_view arg, Config& c )
{
    for( const ViewFlag& vf : kViewFlags )
    {
        if( !startsWith( arg, vf.prefix ) )
        {
            continue;
        }
        const std::string_view value = arg.substr( vf.prefix.size() );
        normalizePathValueAtIntake( vf.prefix, value );
        // §B5: the EMPTY-value decision is the row's, never this loop's. Refuse prints here; Meaningful and
        // HandlerRefuses both fall through to the assignment — the difference between them is which code
        // OWNS the refusal, and the row records it (the consteval floor beside the table pins the columns).
        if( value.empty() && vf.onEmpty == EmptyValue::Refuse )
        { refuseEmptyValue( vf.prefix, vf.needs, vf.example );  return ViewFlagMatch::Refused; }

        // G1/F1: a repeat of a flag that silently overwrote its own prior value — checked BEFORE the
        // assignment so the first value is never clobbered on the way to refusing.
        if( vf.dupGuardFlag != nullptr && c.*vf.dupGuardFlag )
        {
            rw::emitTo( stderr, "ripwire: {}\n", vf.dupMessage );
            return ViewFlagMatch::Refused;
        }

        c.*vf.member = value;
        // §B5: the companion bools the migrated arms used to set by hand — `--owners=SYM` selects the verb
        // AND narrows it, and a table that could only assign the value would have had to leave those 23 arms
        // outside it. Mirrors kIntFlags' isSetFlag column exactly.
        if( vf.isSetFlag != nullptr )
        {
            c.*vf.isSetFlag = true;
        }
        if( vf.isSetFlagAlso != nullptr )
        {
            c.*vf.isSetFlagAlso = true;
        }
        if( vf.dupGuardFlag != nullptr )
        {
            c.*vf.dupGuardFlag = true;
        }
        return ViewFlagMatch::Assigned;
    }
    return ViewFlagMatch::NoMatch;
}

// ── the kIntFlags scan ──────────────────────────────────────────────────────────────────────────────
// Same three outcomes and the same shape as applyViewFlag, for the same reason: one loop, one early
// bailout, one answer. `arg` is an argv element, so the value tail is NUL-terminated and the existing
// parse helpers apply to it unchanged — the domain ceiling is checked on TOP of the parse rather than
// inside it, because a value outside the band is refused (§B8.1), never clamped.
enum class IntFlagMatch : std::uint8_t { NoMatch, Assigned, Refused };

inline IntFlagMatch applyIntFlag( std::string_view arg, Config& c )
{
    for( const IntFlag& f : kIntFlags )
    {
        if( !startsWith( arg, f.prefix ) )
        {
            continue;
        }

        const char* value   = arg.data() + f.prefix.size();
        int         parsed  = 0;
        const bool  isValid = ( f.isZeroAllowed ? parseNonNegInt( value, parsed ) : parsePosInt( value, parsed ) ) && parsed <= f.most;
        if( !isValid )
        {
            // one sentence for empty, garbage and out-of-range alike: they differ only in the echoed value,
            // which is the difference the caller actually needs to see
            const std::string_view bare = f.prefix.substr( 0, f.prefix.size() - 1 );
            char                   flag[ 32 ] = {};
            rw::formatTo( flag, sizeof( flag ), "{}", std::string_view( bare.data(), bare.size() ) );
            refuseFlagValue( flag, f.wanted, value, f.example );
            return IntFlagMatch::Refused;
        }

        c.*f.member = parsed;
        if( f.memberAlso != nullptr )
        {
            c.*f.memberAlso = parsed;
        }
        if( f.isSetFlag != nullptr )
        {
            c.*f.isSetFlag = true;
        }
        if( f.deprecation != nullptr )
        {
            rw::emitTo( stderr, "{}", f.deprecation );
        }
        return IntFlagMatch::Assigned;
    }
    return IntFlagMatch::NoMatch;
}

// ── validateConfig — the cross-flag contract, checked once the argv loop has closed ─────────────────
// 20 combination guards, split out of parseArgs so the FLAG SURFACE (what each literal sets) and the
// CONTRACT (which combinations are meaningful) read separately. Reads only `c`, writes only `c.ok` and
// stderr; it runs after every arm has had its say, so a guard may assume the whole argv has been seen.
//
// What deliberately did NOT move: the DEFAULTS. `--mcp` implying `--stable` sat inside this block and is
// not a validation — it is a value the parser supplies when the user did not. It stays in parseArgs above
// the call. A default carried across this boundary would still compile, still exit 0, and quietly change
// output ordering, which is why the boundary is named rather than assumed (test/guardmsgcheck.sh pins
// both sides: each guard by its own message, and the --mcp/--stable default by the bytes it changes).
// --plan-lanes takes its lanes from EXACTLY ONE of two sources. Six guards, split out
// of validateConfig rather than appended to it — that function is already the 20-guard combination contract
// and one verb owning a third of a seventh of it belongs in its own body. The refusals are the --partition
// class: a companion flag that alone would silently no-op on the default map. `--task`/`--brief` are inputs
// to this verb and to nothing else, so each is refused alone; the two are refused TOGETHER because "which
// source won?" has no defensible default, and a plan carved from the wrong one looks exactly like a plan
// carved from the right one. N is a count of worktrees: 1 is not a fan-out and past 16 an orchestrator is
// doing something else (the same 2..16 --partition and the multi-root workspace use); in --brief mode it is
// the file's non-blank line count instead, so a count on the command line there is the contradiction it says.
// LIKELY TO CHANGE TOO (forgiven.h likelyPartners): --situ and --edit-check=SYM read --task too — the functions the task ranks around
// what was edited. Alone it is still a modifier of nothing; with the PREVIEW (--dry-run) it is refused, because the preview answers
// about a spliced tree and the partners would answer about the disk.
inline void validateTaskReaders( Config& c ) noexcept
{
    if( c.laneTask.empty() )
    {
        return;
    }
    if( !c.planLanesFlag && !c.situ && c.situFiles.empty() && c.editCheckSym.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --task=GOAL is the input to --plan-lanes=N, --situ or --edit-check=SYM — pass one of them "
                             "(e.g. ripwire <dir> --situ --task=\"the goal\")\n" );
        c.ok = false;
    }
    if( !c.editCheckSym.empty() && c.editPlanDryRun )
    {
        rw::emitRaw( stderr, "ripwire: --task=GOAL with --edit-check --dry-run is refused: the preview answers about the spliced bytes, the "
                             "likely-to-change-too list about the tree on disk — run --edit-check=SYM --task=… after the edit lands\n" );
        c.ok = false;
    }
}

inline void validatePlanLanes( Config& c ) noexcept
{
    validateTaskReaders( c );
    if( !c.laneBrief.empty() && !c.planLanesFlag )
    {
        rw::emitRaw( stderr, "ripwire: --brief=FILE is the input to --plan-lanes — pass both (e.g. ripwire <dir> --plan-lanes --brief=tasks.md)\n" );
        c.ok = false;
    }
    if( !c.planLanesFlag )
    {
        return; // nothing below is meaningful without the verb itself
    }

    if( c.laneTask.empty() && c.laneBrief.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --plan-lanes needs a task to split — pass --plan-lanes=N --task=\"the goal\" (auto-carve), or --plan-lanes --brief=FILE with one non-blank line per lane\n" );
        c.ok = false;
    }
    if( !c.laneTask.empty() && !c.laneBrief.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --plan-lanes takes --task=GOAL or --brief=FILE, never both — the lanes would come from two different carves and only one of them is the one you meant\n" );
        c.ok = false;
    }
    if( !c.laneTask.empty() && ( c.planLaneCount < 2 || c.planLaneCount > 16 ) )
    {
        rw::emitTo( stderr, "ripwire: --plan-lanes={} is out of range — N must be 2..16 (1 is not a fan-out)\n", c.planLaneCount );
        c.ok = false;
    }
    if( !c.laneBrief.empty() && c.planLaneCount > 0 )
    {
        rw::emitTo( stderr, "ripwire: --plan-lanes={} with --brief=FILE is a contradiction — in brief mode the lane count IS the file's non-blank line count; drop the =N\n", c.planLaneCount );
        c.ok = false;
    }
}

// §P8 — the eleven "(with X)" modifiers the sweep found accepted-and-
// silently-ignored, split out of validateConfig for the SAME reason validatePlanLanes above is split out:
// one theme owning a chunk of the guard chain belongs in its own body, not appended to the 20-guard
// combination contract function. Also keeps these new guards from inflating validateConfig's own complexity/
// verbosity numbers against its pre-existing baseline (--quality-delta measures per-symbol, and a new
// function is a new-symbol, never a regression of an old one) — the SAME reasoning every future batch of
// guards should follow: land them in a themed helper, not by growing validateConfig line by line forever.
// §P8/G2 — the TWENTY-FIVE verbs that actually window their rows for --limit/--offset, in ONE place, adjacent
// to the guard that reads it and to the message that prints it. Keeping the list, the predicate and the
// refusal text together is the whole point: the previous failure mode was a --help paragraph naming a set
// that the code had already outgrown in both directions, with nothing to make the two disagree loudly.
//
// Membership is a fact about the EMITTER, not a preference: a verb is in this set iff its serializer runs the
// row list through pageview.h's pageWindow(). test/pagingsweepcheck.sh (K) proves the set both ways — every
// name here exits 0 under --limit=3, and a sample of the outside refuses.
//
// §P15/§P16 residual + §P16 follow-up: seven more verbs gained a real deterministic row model and joined —
// --seams (the seam-PAIR listing), --zoom (the top-level module listing; --zoom --mermaid stays a fixed-shape
// diagram, excluded below the same way plain --mermaid is), --external-surface (the referenced-name listing),
// --dead-code (the candidate listing), --mentions (the doc-hit listing), --graph-query (the ranked result
// set — --limit now overrides its --top-k display cap the same way it overrides --pack-top-n elsewhere), and
// --stray-content (the per-ref listing; row order verified byte-stable across repeated runs before migrating
// — a cross-branch git verb pages only once its ordering is proven deterministic, not assumed; its two
// companion sub-verbs, --plan and --abi, route to landingplan::writePlan / abicheck::writeAbiCheck, neither
// of which windows anything, so honorsPaging() excludes both the same way it excludes --zoom --mermaid).
// --metrics stays refusing: it is a DECORATOR on the default map's own top-k/--max-tokens-bounded row set,
// not an independent row list of its own — the same budget/top-k reasoning that keeps --for/--expand refusing.
// §A3a: --test-gate joins here too — its <u> untested-row list was a bare
// 25-row literal cap (situ.h kMaxUntestedRows) with no shown=/capped= and a refusal on --limit that FALSELY
// claimed "no page to walk" (there were 41 more rows). It now windows through pageview.h like every verb
// above, so it belongs in the honoring set, not the refusing one.
// 2026-09-10 (C1 F-07/F-10): --flags (with its --flip mode) and --situ join. Both were listing verbs whose
// row caps no flag could reach: --flags cut the <read> sites under a gate at 8, --flip cut six listings at
// 25, and --situ cut its blast-radius and co-change sections at 8 while REFUSING --limit outright. All of
// those listings run through pageWindow() now, which is what membership in this set means. --situ is the
// first PROSE member — it has no XML root, so it spells the same shown=/total=/capped= facts in its section
// headers (situ.h) and test/pagingsweepcheck.sh (L) reads it as prose rather than parsing a root element.
constexpr const char* kPagingHonoringVerbs =
    "--lint --hotspots --callers --callees --defs --tree --deps --cochange --owners --clones --doc-drift "
    "--communities --community --whereis --grep/--regex --match --pattern --impact --uses --exercises "
    "--seams --zoom --external-surface --dead-code --mentions --graph-query --stray-content --test-gate "
    "--biggest-first --ensemble --quality-panel --context-ratio --nonlocal-state --comment-coherence "
    "--naming-consistency --safe-delete --pr-context --edit-check --flags --situ --for --lego";

inline bool honorsPaging( const Config& c ) noexcept
{
    return c.lint || !c.lintRulesDir.empty() || c.hotspots || !c.callers.empty() || !c.callees.empty()
        || c.tree || c.deps || c.cochange || c.owners || c.clones || c.docDrift || c.communities
        || c.whereisFlag || !c.grep.empty() || !c.match.empty() || !c.pattern.empty() || !c.impactSym.empty() || !c.usesSym.empty()
        || c.exercisesFlag || c.communityFlag
        || c.seams || ( c.zoom && !c.mermaid ) || c.externalSurface || c.deadCode || !c.mentionsSym.empty()
        || !c.graphQuery.empty() || ( c.strayContent && !c.landingPlan && !c.abiFlag ) || c.testGate
        || c.readability || c.ensemble || c.qualityPanel || c.contextRatio || c.nonlocalState || c.commentCoherence
        || c.namingConsistency || !c.safeDeleteSym.empty() || c.prContext   // P4 (L7): the changed-file window
        || !c.editCheckSym.empty()    // 2026-09-10: --edit-check windows its UNFLAGGED caller rows (editcheck.h)
        || !c.defsSpec.empty()        // lane/defs-lookup: --defs pages one name's definition rows (16 by default)
        || c.darkFlags                // 2026-09-10 (C1 F-07): --flags' per-gate <read> sites, and --flip's six listings
        || c.situ || !c.situFiles.empty()    // 2026-09-10 (C1 F-10): --situ sections [1] and [3] (section [2] is the answer)
        // --in=DIR is deliberately NOT a member, and was: it is a MODIFIER of the default map, not a verb, and
        // membership made validateShapingFlagsHonored refuse every --top-k/--max-tokens/--token-budget beside it
        // with a message that hands the caller a list of VERBS and claims the default map honours the budgets it
        // had just refused. The scoped ELEMENT pages (validatePagingHonored's carve-out below); the run does not.
        // L-W (2026-09-12, forpage.h): --for joins ONLY when a window is asked for — --limit/--offset select its
        // FILE-GRAIN widening page. Membership is conditional on purpose: the bare --for bundle keeps honoring
        // --token-budget/--max-tokens/--format=candidates --top-k, which validateShapingFlagsHonored refuses on
        // every paging member — and refuses beside the page too, where no byte ceiling exists to shape against.
        || ( !c.forTask.empty() && ( c.pageLimit > 0 || c.pageOffset > 0 ) )
        // PAGING-POC (issue #294): --pack-task joins ONLY under a budgeted window — its candidate page
        // mirrors --for's (the shared emitForCandidatePage). The bare --pack-task bundle keeps refusing
        // the pair (it has no window to serve), and a windowless budget run is untouched.
        || ( c.packTaskFlag && c.tokenBudget != 0 && ( c.pageLimit > 0 || c.pageOffset > 0 ) )
        // lane lego-transitive: --lego=TYPE joins the same CONDITIONAL way — --limit/--offset window its deeper
        // implementor rows (depth >= 2, serialize.h legoClosurePage); without a window it keeps its kShapingVerbs row,
        // so `--lego --max-tokens` is still the "not read … nothing was dropped" notice, not a paging-family refusal.
        || ( !c.legoType.empty() && ( c.pageLimit > 0 || c.pageOffset > 0 ) );
}

// --limit/--offset on a verb that windows NOTHING. Same accept-then-silently-ignore class as every guard in
// validateModifierGuards below, and by far the largest instance of it: the default map and ~15 report verbs
// took both flags and emitted byte-identical output, so a caller could not tell a no-op from a typo, and a
// paging loop written against one of them spun forever. Paginating all of them was rejected — most emit a
// small FIXED report where a page has no meaning — so the honest move is to refuse.
//
// The message names BOTH remedies because the two wrong calls have different right answers: on the default
// map the row count is bounded by --top-k (the ranked head) and --max-tokens, not by --limit; on a report
// verb there is no remedy at all, only the honoring set to redirect to.
//
// N6 (verifier fold-in, §B2 round): the closing clause used to read "every other verb emits a fixed report
// with no page to walk", which stopped being true the moment --recall started honoring --top-k — the one
// non-honoring verb with a real remedy was being told it had none. It now names that remedy and claims
// only "the rest".
//
// Scoped OFF for --mcp/--listen, matching how that surface WORKS rather than by exception: the server answers
// SUB-QUERIES carrying their own per-request arguments (the MCP verb objects), so a --limit on the outer
// command line modifies no "selected verb" — there isn't one — and refusing it would break a legal
// invocation. Its own function for the reason validateModifierGuards states in its header: a themed guard
// lands in a helper, it does not grow the combination contract line by line forever.
//
// §A5a: --batch used to be exempt on that same "sub-queries own their arguments" reasoning, but the exemption
// did not do what the reasoning implies — a --limit on the outer command line reached NO sub-query, so
// `--batch=F --limit=2` exited 0 with the payload unchanged. That is precisely the accept-and-ignore class
// §P15.3 declared extinct, and the refusal text three lines below already promised it ("Any verb NOT in that
// list REFUSES both flags"). A batch sub-query that wants a page spells it in the batch FILE, on the line
// that selects the verb; the outer flag has no honest meaning, so it refuses like every other non-honoring
// verb. --mcp keeps its exemption because there the per-request arguments are a real, exercised channel.
// §B11.6 (CA4) — the three MODE flags that turn a paging verb into a fixed report. Without this, the refusal
// hands the reader a honoring list with THEIR OWN VERB in it and no way to reconcile that with being refused:
// `--stray-content --abi --limit=3` is told "--limit/--offset are honored only by: … --stray-content …",
// which reads as a contradiction. The cause is never the base verb; it is the mode, and honorsPaging() already
// encodes exactly these three exclusions — this reads the same conditions so the two cannot drift.
// Returns nullptr when the refusal has no mode cause (the ordinary "this verb pages nothing" case).
inline const char* pagingDisablingMode( const Config& c ) noexcept
{
    if( c.strayContent && c.landingPlan )
    {
        return "--plan";
    }
    if( c.strayContent && c.abiFlag )
    {
        return "--abi";
    }
    if( c.zoom && c.mermaid )
    {
        return "--mermaid";
    }
    return nullptr;
}

inline void validatePagingHonored( Config& c ) noexcept
{
    if( ( c.pageLimit <= 0 && c.pageOffset <= 0 ) || c.mcp || honorsPaging( c ) )
    {
        return;
    }
    // C1-b: --in=DIR windows an ELEMENT, not a verb — the map's <recent scope=DIR> block is what --limit/--offset
    // cut, and the run around it is still the default map. That is why --in is not a kPagingHonoringVerbs row (a
    // row would make the shaping guard refuse the budgets the map does honour): the honoring decision lives here,
    // where it is about the flags typed, and the refusal above skips it.
    if( !c.inDir.empty() )
    {
        return;
    }
    // PG1: `--expand=… --offset=K` continues a many-definition --expand (main.cpp's unserved_next=): it skips the first K
    // definitions its selectors resolve to. Not a kPagingHonoringVerbs row for the --in reason above (a row would refuse the
    // budgets the map beside it honours); --limit stays refused, since the body budget is --expand's page size.
    if( c.forTask.empty() && !c.expand.empty() && c.pageLimit <= 0 && !c.lint && c.lintRulesDir.empty() )
    {
        return;
    }
    // CL1 (batchpage.h): `--batch=F --offset=K` continues a batch paged under the output ceiling by whole <q> sub-answers (the
    // root's next=). --batch outranks every other verb in dispatch, so the window is the batch's; --limit stays refused, since
    // the output ceiling is the batch's page size and a sub-query that wants a page spells it on its own line (§A5a above).
    if( !c.batchFile.empty() && c.pageLimit <= 0 )
    {
        return;
    }

    // §B11.6: name the MODE first when one is what disabled paging — the honoring list below is otherwise
    // read as self-contradicting, and the remedy ("drop the mode flag") is not derivable from it.
    if( const char* mode = pagingDisablingMode( c ) )
    {
        rw::emitTo( stderr, "ripwire: {} turns this run into a fixed report, so --limit/--offset have nothing to window — the base verb pages, this mode does not. Drop {} to page it.\n", mode, mode );
    }
    rw::emitTo( stderr, "ripwire: --limit/--offset are honored only by: {}. The default map is bounded by --top-k=N (or --max-tokens=N) and --recall by --top-k=N, not --limit; the rest emit a fixed report with no page to walk\n", kPagingHonoringVerbs );
    c.ok = false;
}

// §A5b — --format=columnar re-serializes a FLAT SYMBOL-ROW listing (a path table + parallel arrays), and only
// four verbs produce one. On any other verb it was accepted and silently ignored: --hotspots/--clones/--lint/
// --tree/--grep --format=columnar all emitted byte-identical XML at exit 0, while its two sibling shape
// modifiers (--json, --format=candidates) both refused with the flag named. Same class, same remedy — name
// the flag, the supported set, and one working example. Its own function for the reason validateModifierGuards
// states in its header: a themed guard lands in a helper, it does not grow validateConfig line by line forever.
//
// §A5c: --pr-context is deliberately NOT in this set. --help and columnar.h both ADVERTISED it and
// prcontext.h contains no columnar code at all (a verified no-op on a dirty tree with 12 changed symbols),
// so the claim was struck from both rather than implemented — this refusal now covers it like any other
// unsupported verb, which is the honest state of the feature.
inline void validateColumnarVerb( Config& c ) noexcept
{
    if( !c.columnar )
    {
        return;
    }
    if( !c.callers.empty() || !c.callees.empty() || !c.usesSym.empty() || !c.impactSym.empty() )
    {
        return;
    }

    rw::emitRaw( stderr, "ripwire: --format=columnar re-serializes the FLAT symbol-row verbs only — supported: --callers/--callees/--uses/--impact (e.g. ripwire <dir> --callers=SYM --format=columnar). Every other verb emits a report with no parallel-array row list to re-encode\n" );
    c.ok = false;
}

// FORMAT-LINES — --format=lines re-encodes the finished page of the ten row verbs (lineform.h). Any other verb, another output
// shape beside it, an asked legend posture (the form serves no legend) or --rows=elements (the form reads rows, not their XML
// spelling) refuses with exit 1 rather than being accepted and ignored — the §A5b rule columnar's guard above keeps.
inline bool formatLinesVerb( const Config& c ) noexcept
{
    const std::string_view named[] = { c.forTask, c.callers, c.callees, c.defsSpec, c.impactSym, c.usesSym, c.grep, c.exemplar };
    return c.qualityDelta || c.testGate || !c.expand.empty() || std::ranges::any_of( named, []( std::string_view v ) { return !v.empty(); } );
}

inline std::string_view formatLinesConflict( const Config& c ) noexcept
{
    if( c.json ) { return "--json"; }
    if( c.columnar ) { return "--format=columnar"; }
    if( c.candidates ) { return "--format=candidates"; }
    if( !c.legendDefaulted && !c.legend.empty() ) { return "--legend="; }
    if( c.rowsSpec == "elements" ) { return "--rows=elements"; }
    if( c.mcp || c.lsp || !c.listen.empty() ) { return "a server mode (--mcp/--lsp/--listen)"; }
    return {};
}

// The one refusal of a run the line form cannot serve: no row verb asked (validateFormatLines), or another flag answers first
// (main.cpp formatLinesAnswererServed — dispatch precedence, which this file cannot see).
inline void refuseFormatLinesVerb() noexcept
{
    rw::emitRaw( stderr, "ripwire: --format=lines re-encodes the row verbs only — supported: --for, --callers/--callees, --defs, --impact, "
                         "--uses, --grep, --exemplar, --quality-delta, --test-gate, --expand (e.g. ripwire <dir> --callers=SYM --format=lines)\n" );
}

inline void validateFormatLines( Config& c ) noexcept
{
    if( !c.formatLines )
    {
        return;
    }
    if( const std::string_view other = formatLinesConflict( c ); !other.empty() )
    {
        rw::emitTo( stderr, "ripwire: --format=lines and {} are two output shapes for one answer — pass one, not both "
                            "(e.g. ripwire <dir> --callers=SYM --format=lines)\n", other );
        c.ok = false;
        return;
    }
    if( !formatLinesVerb( c ) )
    {
        refuseFormatLinesVerb();
        c.ok = false;
    }
}

// §B9 (capture-audit-4, 2026-07-30) — --top-k / --max-tokens on the report/paging family: the exact mirror
// of validatePagingHonored above, same family (honorsPaging IS that family — reused directly rather than
// re-deriving a second list that could drift out of sync with it, the trap-ledger #6 lesson from the ruling
// that produced kPagingHonoringVerbs in the first place), same accept-and-ignore failure, same remedy shape.
//
// Measured from source (every cfg.topK / cfg.maxTokens read site in main.cpp, repo-wide grep confirms no
// other file touches either field): the default map, plain --query, --format=candidates and --recall honor
// --top-k directly; --graph-query is the ONE member of the report/paging family that also shapes its own
// ranked cap with it (kPagingHonoringVerbs' own comment already says so). Nothing else in that family reads
// cfg.topK at all. --max-tokens is honored by the default map, --recall, --connect, --pr-context and
// --from-trace — none of them members of the report/paging family — so no member of that family honors it,
// full stop. --for/--pack-task/--exemplar/--from-trace/--situ are OUTSIDE the report/paging family (they are
// not in honorsPaging, so this guard never fires for them) and --top-k's inertness there is a DIFFERENT,
// already-disclosed residual (--help's own --top-k paragraph; R12) — deliberately not re-litigated here.
inline bool honorsTopK( const Config& c ) noexcept
{
    return !c.graphQuery.empty();
}

// §H4 / V3 M-4 — the THIRD budget flag, and the one the two original guards missed. --token-budget is read in
// exactly six places outside cli.h (runForLens + emitForLensJson, runTargetedViews' --recall arm,
// runFromTrace, runRunTrace, runPackTask, runDefaultMap — re-derivable with `ripwire . --grep=tokenBudget`), none of them
// in the report/paging family. So every member of that family — including four of the five graph-count verbs
// this round disclosed — ACCEPTED it at exit 0 with an empty stderr and emitted the full document, while the
// default map on the same flag refuses with rc=3 and a withheld_est_tokens= body. Accepted-and-ignored is a
// named failure family here, and it was the sharper defect precisely BECAUSE this lane had just claimed the
// byte cost was charged: a caller who set a budget to bound the disclosure got no budget and no word about it.
//
// V4 MED-2 — DEDUPLICATED, not acked. Adding that third guard as its own function made a THREE-body clone
// (two gating duplication findings at 46/50 tokens): the three differed only in which flag selects them, one
// extra exemption, and four spans of message text. The debt was invisible to a bare `--quality-delta` on a
// clean tree, which compares HEAD to itself — it only shows up against an explicit pre-change base, which is
// how it was measured here. Now: ONE table of the four differing spans, ONE emitter, ONE guard.
//
// The message bytes are UNCHANGED by construction — the table splits each sentence at the two points where
// kPagingHonoringVerbs is spliced, so the emitter reassembles exactly what the three fprintf calls printed.
// That is the point of doing it this way rather than "harmonizing" the wording: a refusal string is a
// user-visible contract and argvdiff pins it, so a dedup that also reworded would be two changes wearing one
// commit. The `honoredPre` spans are deliberately long and prose-shaped for the same reason.
struct PagingFamilyFlagGuard
{
    const char* honoredPre;    // the sentence up to and including the "(" that opens the verb list
    const char* honoredPost;   // whatever follows the closing ")" of that list, up to the shared tail
    const char* lacks;         // why THIS flag has nothing to bite on inside the family
    const char* example;       // the runnable --limit=N alternative
};

inline constexpr PagingFamilyFlagGuard kTopKGuard
{
    "--top-k narrows only --graph-query within the --limit/--offset-honoring set (",
    ") — the default map, plain --query, --format=candidates and --recall honor it too, outside that set",
    "nothing ranked to cap",
    "ripwire <dir> --hotspots --limit=3"
};
// H9 (capture-audit 2026-09-04): both sentences must name EVERY kShapingVerbs row that honors the flag.
// They did not: `--html` (which renders the map and inherits its ceiling) was missing from the first and
// `--handoff` (whose writeHandoffPacket has taken the budget since M4) from the second — so a caller who
// hit this refusal was told, in the tool's own words, that a budget it does honor does not exist there.
// test/budgetpolicycheck.sh arm (A) re-derives both lists from the table on every run, so the next verb to
// grow a budget column cannot leave the sentence behind.
inline constexpr PagingFamilyFlagGuard kMaxTokensGuard
{
    "--max-tokens is honored by the default map (and --html, which renders it), --recall, --connect, "
    "--pr-context, --from-trace and --for --detail=N — none of them, --pr-context aside (it pages AND shapes by budget), in the --limit/--offset-honoring set (",
    ")",
    "no byte budget to shape",
    "ripwire <dir> --hotspots --limit=3"
};
inline constexpr PagingFamilyFlagGuard kTokenBudgetGuard
{
    "--token-budget is honored by the default map (the CI gate), --for, --pack-task, --recall, "
    "--handoff, --from-trace, --run-trace and --pr-context — none of them, --pr-context and --for/--pack-task beside an explicit "
    "--limit/--offset window aside (those page AND shape by budget: the budgeted-bundle candidate page, issue #294), "
    "in the --limit/--offset-honoring set (",
    ")",
    "no byte budget to gate",
    "ripwire <dir> --callers=SYM --limit=3"
};

inline void refusePagingFamilyFlag( Config& c, const PagingFamilyFlagGuard& g ) noexcept
{
    rw::emitTo( stderr, "ripwire: {}{}{}. The rest of that set emit a fixed report with {}; narrow it with --limit=N instead (e.g. {})\n", g.honoredPre, kPagingHonoringVerbs, g.honoredPost, g.lacks, g.example );
    c.ok = false;
}

// The ONE guard. Evaluation order is top-k, then --max-tokens, then --token-budget, and it is OBSERVABLE:
// a command line setting two of them gets two messages, in this order (`--max-tokens=500 --token-budget=16K`
// is a live argvdiff vector). It is the order the three separate calls ran in, preserved deliberately.
inline void validateShapingFlagsHonored( Config& c ) noexcept
{
    if( c.mcp || !honorsPaging( c ) )
    {
        return;
    }

    if( c.topKExplicit && !honorsTopK( c ) && !c.prContext )   // P4: pr-context's kShapingVerbs row owns its --top-k notice
    {
        refusePagingFamilyFlag( c, kTopKGuard );
    }
    // P4 (L7): --pr-context is the one member of the paging set that ALSO shapes by budget (its trim ladder has
    // taken --max-tokens since R4, and --token-budget since the default 8K ceiling) — the two budget refusals skip it.
    if( c.maxTokens > 0 && !c.prContext )
    {
        refusePagingFamilyFlag( c, kMaxTokensGuard );
    }
    // PAGING-POC (issue #294): --for/--pack-task under an EXPLICIT --limit/--offset window page their
    // budgeted bundle (the candidate-offset continuation) — they page AND shape by budget, the same
    // class --pr-context holds alone today. The refusal skips that combination only; every other
    // budgeted verb, and the bare bundles, refuse exactly as before.
    const bool budgetWindowPages = ( !c.forTask.empty() || c.packTaskFlag ) && ( c.pageLimit > 0 || c.pageOffset > 0 );
    if( c.tokenBudget != 0 && !c.prContext && !budgetWindowPages )
    {
        refusePagingFamilyFlag( c, kTokenBudgetGuard );
    }
}

// One loud refusal: when `when` holds, say the formatted sentence on stderr and fail the parse (emitTo's format: a literal brace is {{ }}).
// A refusal list then reads as (condition, sentence) pairs rather than as copies of the same if-block (validateLensModifiers, --lsp's).
template<class... A> inline void refuseWhen( Config& c, bool when, std::format_string<A...> msg, A&&... args ) noexcept
{
    if( when )
    {
        rw::emitTo( stderr, msg, std::forward<A>( args )... );
        c.ok = false;
    }
}

// --lsp is a server transport like --mcp/--listen, but unlike those two it is PROBED by
// test/shapingflagcheck.sh arm (F) — so it must land in one of that arm's three buckets. A shaping knob
// never reaches a cfg read inside an LSP session (every request carries its own arguments), and unlike
// the MCP pass-throughs there is no sub-request dialect these could shape, so --lsp REFUSES them outright
// rather than accepting-and-ignoring. The head phrases are the pinned REFUSEPAT contract strings — the
// same sentences the honorsPaging family refuses with, so a caller sees one vocabulary.
inline void refuseLspShapingFlag( Config& c, const char* head ) noexcept
{
    refuseWhen( c, true, "ripwire: {} — --lsp answers LSP requests with per-request arguments; drop it (e.g. ripwire <dir> --callers=SYM --limit=3)\n", head );
}

inline void validateLspShaping( Config& c ) noexcept
{
    if( !c.lsp )
    {
        return;
    }
    if( c.topKExplicit )
    {
        refuseLspShapingFlag( c, "--top-k narrows only --graph-query" );
    }
    if( c.maxTokens > 0 )
    {
        refuseLspShapingFlag( c, "--max-tokens is honored by the default map and its shaping riders" );
    }
    if( c.tokenBudget != 0 )
    {
        refuseLspShapingFlag( c, "--token-budget is honored by the default map and the budgeted verbs" );
    }
}

// §B9.2 (capture-audit-4, wave 3) — the shaping flags on verbs OUTSIDE the report/paging family.
//
// The two guards above are sound WITHIN honorsPaging (22/22 refuse). The wave-2 verifier then found 14 verbs
// OUTSIDE it that take --top-k / --max-tokens at exit 0 with byte-identical output, 11 of them disclosed
// nowhere at all — so the guard family closed the half it could see and the other half stayed silent.
//
// DERIVED FROM THE READ SITES, not from measurement. `cfg.topK` and `cfg.maxTokens` are read in exactly nine
// and seven places repo-wide, and a verb that never reads the field ignores it for EVERY input — which is the
// distinction the verifier's own false start turned on: its first --connect and --pr-context probes looked
// like ignores and were INERT (a 705-byte subgraph has nothing for a 200-token ceiling to trim). Measurement
// cannot separate those two; the read sites can, and they say --connect/--pr-context/--from-trace DO honour
// --max-tokens. test/shapingflagcheck.sh re-derives the read sites from source on every run and fails if this
// table disagrees with them, so the list cannot rot the way kPagingHonoringVerbs' prose once did.
//
// The answer is a NOTICE, not a refusal, and the two differ on purpose. §P15.3's complaint is that a caller
// "could not tell a no-op from a typo"; one line on stderr answers exactly that, at the moment the mistake is
// made, and better than a --help paragraph nobody re-reads. A refusal would additionally BREAK
// `--for=X --max-tokens=5000`, which is a natural thing to type and has exited 0 for the tool's whole life —
// and R12 already recorded DISCLOSE (not refuse) as the decision for --for/--pack-task/--exemplar + --top-k.
// Nothing here changes an output byte or an exit code.
struct ShapingVerb
{
    std::string_view           name;                    // the spelling the notice prints
    bool Config::*             isSelectedFlag  = nullptr;   // selected by a bool member…
    std::string_view Config::* isSelectedValue = nullptr;   // …or by a non-empty value member (exactly one)
    bool                       honorsTopK      = false;
    bool                       honorsMaxTokens = false;
    bool                       honorsTokenBudget = false;   // §H4/V3 M-4 — the third budget flag, same ledger
};

// Every row here is a verb OUTSIDE honorsPaging that reads NEITHER field, except where a column says
// otherwise. --for is the one shape a flat table cannot state: it ignores --max-tokens bare and HONOURS it
// under --detail=N (main.cpp's detailBodyBudget), so its row claims no honouring and the guard below carves
// that case out by hand, named.
//
// THE THREE-WAY SPLIT, measured on src/ + the repo root and cross-checked against the read sites. INERT is a
// property of the INPUT and never of the verb, which is why it is not a column: a verb that does not read the
// field ignores it on every input, and a verb that does read it can still look unchanged on an input too
// small to trim. Recorded here because the wave-2 verifier got exactly this wrong the first time.
//
//   HONOURS --max-tokens  default map (and everything that rides its serialize path: --query, --metrics,
//                         --map-diff, --expand, --outline, --pack-signatures), --recall, --connect,
//                         --pr-context, --from-trace, --for --detail=N                    [6 shapes]
//   HONOURS --top-k       default map (+ the same riders), --query, --format=candidates, --recall,
//                         --graph-query, and the MCP/batch/--listen pass-throughs
//   IGNORES both          --pack-task, --exemplar, --around, --path, --lego, --report,
//                         --scan-skills, --merge-scout, and --for for --top-k (R12's residual)
//                         (--situ and --flags LEFT this class on 2026-09-10 (C1 F-07/F-10), the way
//                         --edit-check did: their row listings became windowable, so they joined
//                         honorsPaging and refuse all three like every other member.)
//                         (--edit-check LEFT this class the same day: it joined honorsPaging when its
//                         unflagged caller rows became windowable, so it refuses all three like every
//                         other paging member instead of accepting them and ignoring them. A verb cannot
//                         hold a row in BOTH tables — the header sentence above is the invariant.)
//   IGNORES --top-k only  --connect, --pr-context, --from-trace — the three the verifier first read as
//                         ignoring --max-tokens too. They were INERT on its probes: --connect answered a
//                         705 B subgraph, so a 200-token ceiling had nothing to trim. On a shape where the
//                         budget binds they all shape (--connect 705->586 B, --pr-context 25413->3697 B,
//                         --from-trace 13606->2590 B), and the read sites agree.
//   REFUSES all three     the honorsPaging members (the set above — counting them here is how this comment went stale once already) — validateShapingFlagsHonored, one guard over the
//                         kTopKGuard / kMaxTokensGuard / kTokenBudgetGuard rows.
//
//   HONOURS --token-budget  the default map (the CI gate, runDefaultMap), --for (runForLens +
//                         emitForLensJson), --pack-task (runPackTask), --recall (runTargetedViews) and
//                         --from-trace (runFromTrace). Derived the same way as the other two columns — from
//                         the five read sites outside cli.h, not from measurement. NOTE that --connect and
//                         --pr-context honour --max-tokens but NOT --token-budget: the two flags are not
//                         interchangeable and the columns differ on exactly those two rows, which is the
//                         reason this is a third column rather than an alias of the second.
inline constexpr ShapingVerb kShapingVerbs[] = {
    { "--for",          nullptr, &Config::forTask,      false, false, true },   // --detail=N carve-out below; --top-k: R12 residual
    { "--pack-task",    &Config::packTaskFlag, nullptr, false, false, true },
    { "--exemplar",     nullptr, &Config::exemplar     },
    { "--around",       nullptr, &Config::around       },
    { "--path",         nullptr, &Config::pathSpec     },
    { "--lego",         nullptr, &Config::legoType     },
    { "--report",       &Config::report,       nullptr },
    { "--slice",        nullptr, &Config::sliceSpec    },
    { "--at",           nullptr, &Config::atSpec       },
    { "--handoff",      &Config::handoff,      nullptr, false, false, true },   // writeHandoffPacket takes the budget
    { "--scan-skills",  &Config::scanSkills,   nullptr },
    { "--merge-scout",  &Config::mergeScoutFlag, nullptr },
    { "--connect",      nullptr, &Config::connectSpec,  false, true },   // packConnect takes the budget
    { "--pr-context",   &Config::prContext,    nullptr, false, true, true },   // writePrContext takes the budget; P4 (L7): --token-budget too (the default 8K ceiling's explicit form)
    { "--from-trace",   nullptr, &Config::fromTrace,    false, true, true },   // FromTraceInputs::bodyBudgetBytes
    { "--run-trace",    nullptr, &Config::runTrace,     false, false, true },  // runRunTrace takes the budget (exec-mode --from-trace)
    // ── capture-audit 2026-09-04 (H3): the verbs that were in NEITHER guard table ──────────────────────
    // Eighteen verbs took all three knobs at exit 0 with byte-identical output and an empty stderr — the
    // table above closed the family it could see, and these were outside both it and honorsPaging. They are
    // rows now, and test/shapingflagcheck.sh arm (F) sweeps the whole flag universe (test/flaguniverse.py)
    // so the next verb outside both tables fails the gate by name instead of shipping silent. Every row here
    // reads none of the three fields (re-derived from the read sites, as the header says) except --html,
    // which rides the default map's serialize path and honours --top-k/--max-tokens like the map does.
    { "--html",              &Config::html,               nullptr, true, true },
    { "--verify",            nullptr, &Config::verifyClaim },
    { "--layout",            &Config::layoutFlag,         nullptr },
    { "--field-affinity",    &Config::fieldAffinity,      nullptr },
    { "--naming-calibration",&Config::namingCalibration,  nullptr },
    { "--lint-catalog",      &Config::lintCatalog,        nullptr },
    { "--dmm",               &Config::dmm,                nullptr },
    { "--quality-delta",     &Config::qualityDelta,       nullptr },   // --quality-ack=REASON implies it and lands here too
    { "--quality-baseline",  &Config::qualityBaseline,    nullptr },
    { "--affected",          nullptr, &Config::affectedFiles },
    { "--plan-lint",         nullptr, &Config::planLintFile },
    { "--plan-lanes",        &Config::planLanesFlag,      nullptr },
    { "--dump-graph",        &Config::dumpGraph,          nullptr },   // #477: uncapped by contract, so a knob has nothing to cut
    { "--help-task",         nullptr, &Config::helpTask },
    { "--arch",              nullptr, &Config::archRules },
    { "--mermaid",           &Config::mermaid,            nullptr },   // plain and `--zoom --mermaid` (the one --zoom shape outside honorsPaging)
    { "--scan-skill",        nullptr, &Config::scanSkillFile },
    { "--eval",              &Config::eval,               nullptr },
    { "--eval-retrieval",    &Config::evalRetrieval,      nullptr },
    { "--eval-mined",        nullptr, &Config::evalMined },
    { "--eval-skills",       nullptr, &Config::evalSkills },
    { "--eval-stray",        nullptr, &Config::evalStray },
    { "--export=cc.json",    &Config::exportCcJson,       nullptr },
    { "--index-out",         nullptr, &Config::indexOut },
    { "--batch",             nullptr, &Config::batchFile },   // sub-queries carry their own arguments; the outer knob reaches none of them
    { "--notes",             &Config::notesList,          nullptr },
    { "--note-add",          &Config::noteAddFlag,        nullptr },
    { "--doctor",            &Config::doctor,             nullptr },
    { "--skipped",           &Config::skippedList,        nullptr },
    { "--edit-plan",         nullptr, &Config::editPlan },
    { "--replace-symbol-body",  nullptr, &Config::replaceSymbolBody },
    { "--insert-before-symbol", nullptr, &Config::insertBeforeSymbol },
    { "--insert-after-symbol",  nullptr, &Config::insertAfterSymbol },
    { "--stray-content --plan", &Config::landingPlan,     nullptr },   // the two --stray-content sub-modes honorsPaging excludes
    { "--stray-content --abi",  &Config::abiFlag,         nullptr },
};

// which row (if any) does this invocation select? First match wins, which mirrors main()'s own dispatch
// order closely enough for a message: on a multi-verb command line an earlier verb takes precedence there
// too, and naming ONE of them is the point (the note is about the flag, not about the verb ordering).
inline const ShapingVerb* selectedShapingVerb( const Config& c ) noexcept
{
    for( const ShapingVerb& v : kShapingVerbs )
    {
        const bool isSelected = v.isSelectedFlag  != nullptr ? c.*v.isSelectedFlag
                              : v.isSelectedValue != nullptr ? !( c.*v.isSelectedValue ).empty()
                                                             : false;
        if( isSelected )
        {
            return &v;
        }
    }
    return nullptr;
}

inline void noticeShapingFlagIgnored( const Config& c ) noexcept
{
    if( c.mcp || ( honorsPaging( c ) && !c.prContext ) )   // P4 (L7): pr-context pages AND shapes — its row below speaks
    {
        return; // that family REFUSES; two messages would be noise
    }
    if( c.topKExplicit == false && c.maxTokens <= 0 && c.tokenBudget == 0 )
    {
        return;
    }

    const ShapingVerb* const verb = selectedShapingVerb( c );
    if( verb == nullptr )
    {
        return; // the default map (and its riders) honour both
    }

    // capture-audit 2026-09-04 (H3, lens 4): two false notices, both on --for.
    //   * `--for --format=candidates --top-k=5` said "--top-k is not read by --for … nothing was dropped" on a
    //     run the candidates export had just CUT to 5 — the export composes with --for and consumes the flag
    //     (--help: "Composes with --top-k"), so when it is present the flag was read and the note is a lie.
    //   * `--for --top-k=0` printed this notice AND the T2 refusal ("--top-k=0 means no ranked map, payload
    //     only") — two sentences about one flag. The T2 guard owns the zero spelling; this note is for a
    //     positive K the verb never looked at.
    const bool isTopKConsumedBeside = c.candidates || c.topK == 0;
    if( c.topKExplicit && !verb->honorsTopK && !isTopKConsumedBeside )
    {
        rw::emitTo( stderr, "ripwire: --top-k is not read by {} — it shapes the default map, --query, --format=candidates, --recall and --graph-query. {} emitted its full result (nothing was dropped); narrow it with the verb's own arguments instead\n", std::string_view( verb->name.data(), verb->name.size() ), std::string_view( verb->name.data(), verb->name.size() ) );
    }

    // the --detail carve-out: `--for --detail=N` DOES bound its bodies with --max-tokens, so a note there
    // would be false. Stated as a condition rather than a table column because it is the one cross-flag case.
    const bool isForDetailBudget = !c.forTask.empty() && c.detail > 0;
    if( c.maxTokens > 0 && !verb->honorsMaxTokens && !isForDetailBudget )
    {
        rw::emitTo( stderr, "ripwire: --max-tokens is not read by {} — it shapes the default map, --recall, --connect, --pr-context, --from-trace and --for --detail=N. {} emitted its full result (nothing was dropped)\n", std::string_view( verb->name.data(), verb->name.size() ), std::string_view( verb->name.data(), verb->name.size() ) );
    }

    // §H4 / V3 M-4: the third budget flag reaches the same rows. --edit-check is the graph-count verb this
    // arm actually covers (the other five are inside honorsPaging and REFUSE), and its warn-and-emit is
    // deliberate, not an oversight: the boundary is honorsPaging membership, not the five-verb set, and
    // §B9.2/R12 settled DISCLOSE-not-refuse out here because refusing would break `--for=X --max-tokens=5000`,
    // a shape that has exited 0 for the tool's whole life. Same treatment, same reason.
    if( c.tokenBudget > 0 && !verb->honorsTokenBudget )
    {
        rw::emitTo( stderr, "ripwire: --token-budget is not read by {} — it gates the default map and bounds --for, --pack-task, --recall, --from-trace and --run-trace. {} emitted its full result (nothing was withheld)\n", std::string_view( verb->name.data(), verb->name.size() ), std::string_view( verb->name.data(), verb->name.size() ) );
    }
}

// --sarif's four companion guards (src/sarif.h serializes --lint's findings as SARIF instead of the
// native XML <lint> block). Split out of validateModifierGuards for the same reason the delegated
// calls at its top are: one flag's own guard cluster stays one small function instead of growing the
// caller's branch count.
inline void validateSarifModifierGuards( Config& c ) noexcept
{
    // Modifies --lint / --lint-rules; alone it would silently no-op exactly like --with-profile above.
    if( c.sarif && !c.lint && c.lintRulesDir.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --sarif modifies --lint or --lint-rules=DIR — pass one (e.g. ripwire <dir> --lint --sarif)\n" );
        c.ok = false;
    }
    // --match takes an entirely different branch of runLint (its own <match> element, no rule/severity
    // shape at all) and returns before the --lint/--lint-rules findings are even assembled — --sarif
    // would silently never take effect there. Refuse rather than let it look honored.
    if( c.sarif && !c.match.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --sarif has no effect with --match — it serializes --lint/--lint-rules findings only\n" );
        c.ok = false;
    }
    // R2: --pattern is --match's sibling in exactly the way that matters here — its own <pattern> element,
    // no rule/severity shape, and an early return from runLint before any finding is assembled. The same
    // silent no-op, so the same loud refusal; a pairing that looks honored and is not is the shape this
    // arm exists to prevent, and adding the verb without adding the arm would have reintroduced it.
    if( c.sarif && !c.pattern.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --sarif has no effect with --pattern — it serializes --lint/--lint-rules findings only\n" );
        c.ok = false;
    }
    // --with-profile's heat_* join has no SARIF field defined yet (the honesty rule: represent it or
    // refuse, never drop it silently) — refuse the pairing rather than silently omit the join.
    if( c.sarif && !c.withProfile.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --sarif does not yet support --with-profile — the heat_* join has no SARIF field; run them separately\n" );
        c.ok = false;
    }
    // SARIF is meant to be ONE complete document per run (that is what upload-sarif consumes) — a
    // paginated slice would silently under-report to a consumer that has no paging concept. Refuse
    // rather than emit a partial document that looks complete.
    if( c.sarif && ( c.pageLimit > 0 || c.pageOffset > 0 ) )
    {
        rw::emitRaw( stderr, "ripwire: --sarif always emits the full result set — drop --limit=N/--offset=M\n" );
        c.ok = false;
    }
}

// --lint-select=/--lint-ignore='s ONE companion guard, split out for the same reason
// validateSarifModifierGuards is: a flag's own guard cluster stays one small function instead of
// growing the caller's branch count. The PREFIX list itself (malformed entries, unresolvable prefixes)
// is validated inside runLint, not here — see resolveLintSelection's own header for why.
inline void validateLintSelectionModifierGuards( Config& c ) noexcept
{
    if( c.lint || !c.lintRulesDir.empty() )
    {
        return;   // every modifier below has its verb
    }
    // one row per lint modifier, refused in this order (knob-honesty-068 folded the third into a table, not a third copy)
    struct LintModifierGuard
    {
        bool        given;
        const char* refusal;
    };
    const LintModifierGuard guards[] = {
        { !c.lintSelect.empty(), "ripwire: --lint-select=PREFIX modifies --lint or --lint-rules=DIR — pass one (e.g. ripwire <dir> --lint --lint-select=cache-)\n" },
        { !c.lintIgnore.empty(), "ripwire: --lint-ignore=PREFIX modifies --lint or --lint-rules=DIR — pass one (e.g. ripwire <dir> --lint --lint-ignore=naming-)\n" },
        { c.lintMaxPerRule > 0,  "ripwire: --lint-max-per-rule=N modifies --lint or --lint-rules=DIR — pass one (e.g. ripwire <dir> --lint --lint-max-per-rule=50000)\n" },
    };
    for( const LintModifierGuard& g : guards )
    {
        if( g.given )
        {
            rw::emitRaw( stderr, g.refusal );
            c.ok = false;
        }
    }
}

// ── THE LEGEND POSTURES (L1, round 1 of the answer-size loop, 2026-09-19) ────────────────────────────────
// One row per posture. The value space is a TABLE, not a two-valued test, because it is meant to grow: round 2's
// legend-once-per-session posture (`ref`, A1-3) is one more row here, and every reader — the refusal below, the
// flag table's hint, --help — reads the table rather than restating "full or compact".
//
// THE DEFAULT IS compact (owner decision 09-19, prereg L1 / A1-1). The MCP server has defaulted to compact since
// M1 (2026-09-05); the CLI was the one surface still paying ~1.4-5 KB of prose per call, and the callers who pay
// it are agents, scripts and harnesses making repeated calls. `--legend=full` restores the full prose legend
// byte-for-byte (compactlegendcheck (A) pins it against the pre-L1 bytes). --for is no longer exempt: its compact
// header is its own dialect (verbs_for.h), and under a --token-budget it never loses a row --legend=full keeps
// (compactlegendcheck (P1) asserts rows(default) ⊇ rows(--legend=full)) — with ONE ruled exemption (knob-honesty-068 round 3,
// option B): a default whose header is larger than full's, that fits its budget and paid the row for its <sigs next=> (P1-B).
// ITEM D (owner decision 2026-11-17, prereg docs/EVALS.md amendment 4 + 4a). The prose goes by DEFAULT, and the
// root keeps every attribute it had. Measured before the change: the legend is 531..4,305 B per answer, median
// 1,796 — a near-FIXED tax, so 14.0 % of a --for bundle but 62.6 % of a --whereis answer, and 93 % of every clause
// emitted had already been sent to the reader. On the budget axis, which is the one a context-limited agent lives
// on, it cost 36 points of symbol-grain completeness at 2 KB and ALL of the item grain's.
//
// `dict` is the prose-free posture and `last` is answer-first ordering (item R); BOTH ARE OPT-IN, and `compact` is
// the default. An earlier iteration shipped `dict` AS the default and this comment still said so after the owner
// reversed it — see validateLegendModifier below, which is the authority. A stale sentence about a DEFAULT is not a
// cosmetic defect: it is read as permission, and it nearly routed a later change the wrong way.
// Every opt-in spelling resolves `legend` to "compact" and carries its difference in a Config flag of its own
// (legendProseOff, legendAnswerFirst) — see the note there for the 25 call sites that would have silently flipped
// had either been a third value of the dialect switch. `full` restores the long form as before.
inline constexpr std::string_view kLegendPostures[]     = { "full", "compact", "dict", "last", "first" };
inline constexpr std::string_view kDefaultLegendPosture = "compact";
static_assert( std::ranges::contains( kLegendPostures, kDefaultLegendPosture ), "the default is a registered posture" );
// A posture's spelling lives in THREE places: this table, the flag-table hint ("full, compact, dict, last or first") and
// validateLegendModifier's refusal. Adding `last` left both prose copies reading "full, compact or dict", so the
// refusal named a value set that no longer existed and a correct --legend=last looked like a typo in the error text.
// This count is the tripwire: raise it only together with both strings.
static_assert( std::ranges::size( kLegendPostures ) == 5,
               "a new --legend posture needs its spelling in the flag-table hint AND in validateLegendModifier's refusal" );

// WHEN EACH OPT-IN COLLAPSES INTO THE DEFAULT. An option with no stated expiry criterion is a permanent flag, and
// this tool's north star is one-step smart defaults: the posture list is a place to EXPLORE, not a place to settle.
// Both current opt-ins are here because a measured default flip was unsafe, and each has a condition under which it
// stops being a flag:
//   dict — when the dictionary-backed coverage contract lands, the 80 gates asserting "defined in THIS answer's
//          legend" move to "obtainable by the reader", and the flip falls out of the contract rather than fighting it.
//   last — when the answer carries its disclosure readings in the prefix (root tag, then cuts and floors, then rows,
//          then the schema dictionary). Measured 2026-11-17: as the DEFAULT this ordering left an active cut or floor
//          outside 2 KB on 9 of 50 --for answers, and no prefix win pays for a reader that cannot tell it was cut.
//          COLLAPSED 2026-11-18 (AF1, owner decision): the default --for answer is answer-first AND paged (forpages.h).
//          A page is not a truncated prefix: its own cut rides the ROOT (page= pages= withheld_bytes= next=) and page 1
//          keeps the whole legend before </ctx>, so a reader holds every reading of every marker it was served.
//          `last` stays as a spelling of the default; `first` is the opt-out (today's legend-first order, unpaged).
// Neither condition is a promise about a date. Each is a gate that must be green first, so the option retires on
// evidence instead of accumulating.

// Does this posture replace the prose legend with a pointer? True for the DEFAULT and for --legend=dict.
[[nodiscard]] inline bool legendPostureDropsProse( std::string_view spelled, bool defaulted ) noexcept
{
    return defaulted || spelled == "dict";
}

// --legend-have= is a VERSION HANDSHAKE. Its VALUE is checked against the dictionary in main.cpp
// (checkLegendHandshake), not here: cli.h is included early and pulling legenddict.h in shifts declaration order enough
// to break unrelated headers (forcallerhop.h / subjectanchor.h lose oneHopCallerRows). The POSTURE conflict needs no
// dictionary, so it stays at intake — in its own function rather than inside validateModifierGuards, which is already
// 5x its complexity bar.
inline void refuseLegendHaveMisuse( Config& c )
{
    // AN EMPTY VALUE REFUSES (§B5, OWNER RULING 2026-07-29: refuse-all). `--legend-have=` is usually a shell
    // variable that expanded to nothing, and the audit's own argument applies here with force: silently
    // ignoring it hands back a FULL-PRICE answer at exit 0 with an empty stderr, while the caller believes it
    // just saved 30 % of the bytes. An earlier version of this flag treated an empty value as "asserts
    // nothing", and test/emptyvaluerefusecheck.sh was right to refuse that: 20 of the 21 hand-written arms
    // refuse, and the odd one out was mine. Flag NAMED, real problem stated, runnable example, stdout empty.
    // THE REMEDY TEACHES A READ, AND THE CHEAPEST ONE (2026-11-17, twice). First it said `--legend-dict` piped into a
    // first-line cut: 78 B read, 130 KB asserted. Then it said the whole dictionary, which is honest and takes about
    // 131 calls to repay. It now names the core TIER (lane dict-core-packs): 13 definitions, read whole, whose line 1
    // carries have= — the value to pass. cli.h cannot include legenddict.h, so the size here is written, not computed;
    // test/legendhavecheck.sh (T3) holds it within 10 % of what `--legend-dict=core` prints.
    if( c.legendHaveSeen && c.legendHave.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --legend-have= needs the version of the legend tier you hold — an empty value names none "
                             "(a shell variable that expanded to nothing?), and ignoring it would serve a full-price answer while "
                             "you believed it was reduced. The flag ASSERTS the definitions are in your context, so read them first: run "
                             "`ripwire --legend-dict=core` and read ALL of its output (13 definitions, about 1.5 KB). Its line 1 carries "
                             "have=, the value to pass, e.g. ripwire . --callers=main --legend-have=<the have= on line 1>. On a session of "
                             "fewer than about 10 ripwire calls pass no --legend-have= at all\n" );
        c.ok = false;
        return;
    }
    if( c.legendHave.empty() )
    {
        return;
    }
    // THE SERVER TRANSPORTS, and this one is a DEADLOCK, not a cosmetic conflict. The ref stage runs on a finished
    // document, so it captures stdout to a tmpfile and replays it once the verb returns. A server never returns while a
    // client is connected: --mcp's responses land in the capture, the client waits for an `initialize` reply that cannot
    // arrive until the process exits, and the server goes on reading stdin. REPRODUCED 2026-11-16 before this refusal was
    // written -- a live client got a response in 0.0 s without the flag and NOTHING in 6 s with it (test/legendhavecheck.sh
    // arm (G1) is that reproducer). --lsp and --listen have the identical shape. The existing server refusal covers only
    // an EXPLICIT --legend, so it does not catch a defaulted posture plus this flag.
    if( c.mcp || c.lsp || !c.listen.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --legend-have= serves one finished answer, so it cannot combine with a server transport "
                             "(--mcp/--listen/--lsp): the server would answer into a capture the client never sees. The servers "
                             "already send each definition once per session — see --mcp-legend=session\n" );
        c.ok = false;
        return;
    }
    // TWO POSTURES IN ONE ANSWER, and it is a DISCLOSURE conflict rather than a missed saving (lane
    // legend-session-default, 2026-11-18). An ASKED --legend=dict normalises to the default dialect and carries its
    // difference in legendProseOff, so it slipped the --legend=full arm below and BOTH stages ran: applyCliRefPosture
    // reduced the legend to the entries the holding does not cover and moved them after the rows, then
    // applyCliDictPosture spliced its own pointer onto the root. MEASURED on this repo before the refusal was written:
    // one 15,592 B answer at rc=0 carrying `legend="dict" dict="ripwire --legend-dict"` on the root AND
    // `<about legend="ref" have="core" …/>` as its last child. A reader that believes the root ("the definitions are in
    // the dictionary, not here") does not look in the trailing comment, which is where the unheld ones actually are, so
    // the contradiction can cost it a reading, not just bytes. main.cpp's ordering comment asserted that "the two never
    // both fire"; this is what makes that true. Keyed on the SPELLING, not on legendProseOff, so a later default flip
    // does not turn this into a refusal of every --legend-have= run. test/legenddefaultcheck.sh arm (D7).
    if( c.legendSpelled == "dict" )
    {
        rw::emitRaw( stderr, "ripwire: --legend-have= and --legend=dict are two legend postures for one answer — it would carry both "
                             "pointers and they disagree about where the definitions are. --legend-have= already drops exactly the "
                             "tiers you named; drop --legend=dict, or drop --legend-have= and read the tier the answer's dict= names\n" );
        c.ok = false;
        return;
    }
    if( c.legend != "full" )
    {
        return;
    }
    rw::emitRaw( stderr, "ripwire: --legend-have= serves the ref posture, which reduces the dialect the legend dictionary holds — it "
                         "cannot combine with --legend=full (drop --legend=full, or drop --legend-have=)\n" );
    c.ok = false;
}

// --legend-seen=FILE (lane LS1, legendseen.h). Its FILE is read in main.cpp and never refuses — an unreadable or corrupt
// one serves the whole answer, said on stderr. What refuses here is ARGV that cannot mean anything: an empty value (the
// §B5 ruling: a shell variable that expanded to nothing must not read as a reduced answer), a server transport (the
// capture deadlock --legend-have= documents), and a second legend posture for the same answer.
inline void refuseLegendSeenMisuse( Config& c )
{
    if( !c.legendSeenGiven || !c.ok )
    {
        return;
    }
    const char* why = nullptr;
    if( c.legendSeen.empty() )
    {
        why = "needs the file that holds the legend-entry hashes you already have — an empty value names none (a shell variable that "
              "expanded to nothing?). Write it from answers you received: ripwire . --callers=main | tee /dev/stderr | ripwire "
              "--legend-dict=seen >>seen.txt, then pass --legend-seen=seen.txt";
    }
    else if( c.mcp || c.lsp || !c.listen.empty() )
    {
        why = "serves one finished answer, so it cannot combine with a server transport (--mcp/--listen/--lsp); the servers already "
              "send each definition once per session — see --mcp-legend=session";
    }
    else if( !c.legendHave.empty() )
    {
        why = "and --legend-have= are two legend postures for one answer — pass one (--legend-seen= is per definition and needs no tier)";
    }
    else if( c.legend == "full" || c.legendSpelled == "dict" )
    {
        why = "leaves out the definitions of the default compact legend you hold — it cannot combine with --legend=full or --legend=dict";
    }
    if( why == nullptr )
    {
        return;
    }
    rw::emitTo( stderr, "ripwire: --legend-seen= {}\n", why );
    c.ok = false;
}

[[nodiscard]] inline bool isLegendPosture( std::string_view v ) noexcept
{
    return std::ranges::contains( kLegendPostures, v );
}

// The runs with no XML legend to shape: text/markdown/JSON-native answers, the runs that WRITE, and the servers.
// An ASKED --legend refuses on these (a posture flag must never be the reason an edit, a note, a baseline or a
// server starts); the DEFAULT posture simply does not apply to them. nullptr = the run answers XML.
// The READ surfaces among them — answers already written in the full dialect's own terms (prose, markdown, JSON, text
// tables). An asked --legend=full is a no-op there, not a refusal (L1 fix round, rv-r1-L1 MED-6): the release notes tell a
// script that parses the full prose to pass --legend=full, and one that appends it to every read call got exit 1 on
// exactly the answers that print nothing BUT the full form. nullptr = none of them.
[[nodiscard]] inline const char* legendNonXmlReadSurface( const Config& c ) noexcept
{
    const char* nonXml = nullptr;
    if( c.situ || !c.situFiles.empty() )      { nonXml = "--situ (prose)"; }
    else if( !c.recall.empty() )              { nonXml = "--recall (markdown bodies)"; }
    else if( c.report )                       { nonXml = "--report (markdown)"; }
    else if( c.mermaid )                      { nonXml = "--mermaid"; }
    else if( c.html || !c.htmlFile.empty() )  { nonXml = "--html"; }
    else if( c.planLanesFlag )                { nonXml = "--plan-lanes (JSON-native)"; }
    else if( c.dumpGraph )                    { nonXml = "--dump-graph (JSON-native)"; }
    else if( c.sarif )                        { nonXml = "--sarif (JSON)"; }
    else if( c.eval || c.evalRetrieval || !c.evalMined.empty() || !c.evalSkills.empty() || !c.evalStray.empty() ) { nonXml = "--eval* (text tables)"; }
    return nonXml;
}

// …and the runs that WRITE or SERVE: any asked posture refuses there — a posture flag must never be the reason an edit, a
// note, a baseline or a server starts. nullptr = none of them.
[[nodiscard]] inline const char* legendWriteOrServeSurface( const Config& c ) noexcept
{
    const char* nonXml = nullptr;
    if( c.exportCcJson || !c.exportFile.empty() ) { nonXml = "--export (writes a file)"; }
    else if( !c.noteAdd.empty() )             { nonXml = "--note-add (writes .ripwire_notes)"; }
    else if( c.qualityBaseline )              { nonXml = "--quality-baseline (writes the sidecar)"; }
    else if( c.qualityAck || !c.qualityAckReason.empty() || !c.qualityAckOnly.empty() ) { nonXml = "--quality-ack (writes the ledger)"; }
    else if( !c.indexOut.empty() )            { nonXml = "--index-out (writes an index)"; }
    // (--pin-census is not here since L1: it writes its census BESIDE the map and the map is this run's answer, so once
    // the default map is compact, refusing an asked --legend=full would leave no way to read that map's full legend.)
    else if( c.baseline || c.baselineUpdate ) { nonXml = "--arch --baseline (writes the baseline)"; }
    else if( !c.replaceSymbolBody.empty() || !c.insertBeforeSymbol.empty() || !c.insertAfterSymbol.empty() || !c.editPlan.empty() ) { nonXml = "the edit verbs (JSON receipts)"; }
    else if( c.mcp || !c.listen.empty() )     { nonXml = "--mcp/--listen (pass legend:\"compact\" per call instead)"; }
    else if( c.lsp )                          { nonXml = "--lsp (an LSP server over stdio)"; }
    return nonXml;
}

[[nodiscard]] inline const char* legendNonXmlSurface( const Config& c ) noexcept
{
    const char* read = legendNonXmlReadSurface( c );
    return read != nullptr ? read : legendWriteOrServeSurface( c );
}

// THE DEFAULT, RESOLVED ONCE (L1). A run that names no posture gets kDefaultLegendPosture here, so every downstream
// reader (--for/--grep/--slice's native dialects, --batch's sub-answers, main.cpp's rewrite layer) asks ONE question —
// cfg.legend == "compact" — and cannot disagree about the default. legendDefaulted records that nobody asked:
// main.cpp then passes an answer the dialect cannot shape through unchanged instead of refusing it — which is why the
// default is NOT withheld from a run carrying a non-XML flag. Dispatch precedence can hand such a run to an XML verb
// (`--exemplar=X --recall=Y` answers --exemplar), and that answer must be the one --exemplar alone prints
// (dispatchordercheck); a prose/JSON/markdown answer simply passes through. Only three things keep no default: the
// servers (--mcp/--listen/--lsp own stdout for their whole life and take the posture per request), and --json, whose
// answers carry no legend to shape.
static inline void validateLegendModifier( Config& c ) noexcept
{
    const char* nonXml = legendNonXmlSurface( c );
    if( c.legend.empty() )
    {
        const bool servesStdout = c.mcp || !c.listen.empty() || c.lsp;
        if( !servesStdout && !c.json )
        {
            c.legend            = kDefaultLegendPosture;
            c.legendDefaulted   = true;
            c.legendAnswerFirst = true;   // AF1: answer-first (and paged) is the --for default; only --for reads it
            // ITEM D IS OPT-IN, NOT THE DEFAULT (owner decision 2026-11-17, after the blast radius was measured).
            // The posture is lossless and measured — see the readout — but making it the DEFAULT reds 89 of 849 gates,
            // 80 of them on ONE contract: they assert that every attribute an answer emits is defined in THAT ANSWER'S
            // legend, which a prose-free answer cannot satisfy by construction. Migrating those 80 to the old contract
            // would be work done twice, because the right contract is the one test/legenddefaultcheck.sh (D5) already
            // checks — defined somewhere the reader can OBTAIN it, i.e. --legend-dict. So the dictionary-backed
            // contract lands first and the default flip falls out of it; until then the default is untouched.
        }
        return;
    }
    // --legend=dict is the prose-free posture, OPT-IN. It resolves to the same dialect value every downstream reader already
    // asks about and carries its difference in legendProseOff, so naming it changes nothing except that
    // legendDefaulted stays false: an ASKED posture refuses an answer the dialect cannot shape, where the default
    // passes it through. That asymmetry is L1's and is deliberately left alone here.
    if( c.legend == "dict" )
    {
        c.legendSpelled  = c.legend;   // before the normalisation below, so every message can name what was typed
        c.legend         = kDefaultLegendPosture;
        c.legendProseOff = true;
    }
    // --legend=last is ITEM R, spelled, and OPT-IN for the same reason item D is: the reordering is lossless by
    // construction (a permutation) and wins rows under a budget, but as the DEFAULT it moved disclosure readings out
    // of the prefix. Normalised to the default dialect exactly as `dict` is, so no downstream reader learns a fourth
    // value; the difference rides Config::legendAnswerFirst alone.
    if( c.legend == "last" )
    {
        c.legendSpelled     = c.legend;   // before the normalisation, so a refusal names what the caller typed
        c.legend            = kDefaultLegendPosture;
        c.legendAnswerFirst = true;
    }
    // AF1: a SPELLED --legend=compact is the default posture, so it answers --for as the default does — answer-first, paged.
    else if( c.legend == "compact" )
    {
        c.legendAnswerFirst = true;
    }
    // AF1: --legend=first is the OPT-OUT — the legend-first order this tool served before the default flip, unpaged, byte for
    // byte. Normalised exactly as `last` is; the difference is that legendAnswerFirst stays false.
    if( c.legend == "first" )
    {
        c.legendSpelled     = c.legend;
        c.legend            = kDefaultLegendPosture;
        c.legendAnswerFirst = false;
    }
    // X2 INLINE-GUARD 3a: --legend=full WITH --page-bytes is the answer-first, paged form of the full-legend answer — the form a --legend=full
    // answer over the inline cap is served in (verbs_for.h runForLensFullCapped), whose next= spells it. Without --page-bytes, --legend=full
    // stays legend-first and whole, byte for byte.
    c.legendAnswerFirst = c.legendAnswerFirst || ( c.legend == "full" && !c.pageBytesSpec.empty() && !c.forTask.empty() );
    // r2-LO: legend=ref is a SESSION posture — definitions sent once per server process, after the session read the
    // dictionary (legenddict.h). A CLI run is one answer with no session to have been served anything, so a ref answer
    // here would point at definitions its reader never received. Refused, naming both places ref and the dictionary live.
    if( c.legend == "ref" )
    {
        rw::emitRaw( stderr, "ripwire: --legend=ref is the MCP server's session posture (a session that read ripwire://legend-dict gets "
                             "each definition once); a CLI run has no session to hold it — use --legend=compact, and ripwire --legend-dict "
                             "prints every definition\n" );
        c.ok = false;
        return;
    }
    if( !isLegendPosture( c.legend ) )
    {
        rw::emitTo( stderr, "ripwire: --legend needs full, compact, dict, last or first — got '{}', e.g. --legend=compact\n", std::string_view( c.legend.data(), c.legend.size() ) );
        c.ok = false;
    }
    // P1 (capture-audit 2026-09-04, L7): every XML verb honors --legend=compact (main.cpp's runWithCompactLegend
    // + compactlegend.h; --for/--grep/--slice compact natively). The refusal belongs to the runs with nothing to
    // compact — legendNonXmlSurface above. test/compactlegendcheck.sh (U) sweeps the whole flag universe: XML at
    // defaults ⇒ compact honored, anything else ⇒ this refusal.
    if( c.legend == "full" && legendNonXmlReadSurface( c ) != nullptr && legendWriteOrServeSurface( c ) == nullptr )
    {
        return;   // the full form is the only form these answers have: accepted, and a no-op (runWithCompactLegend never captures it)
    }
    if( nonXml != nullptr )
    {
        rw::emitTo( stderr, "ripwire: --legend={} applies to the XML verbs only — {} has no XML legend to compact; drop --legend (e.g. ripwire <dir> --callers=SYM --legend=compact)\n", std::string_view( c.legend.data(), c.legend.size() ), nonXml );
        c.ok = false;
    }
}

// L2 (round-1 lever B1, lane/r1-for-sections-stub): --sections=lego,compose restores the <lego>/<compose>
// sections the ranked --for lens collapses to a counted stub by default (src/serialize.h sectionStubXml) —
// the disclosed §9.3 cut named in the stub's own next=. A CLOSED, comma-separated, order-insensitive set
// (each name at most once) so a typo is refused rather than silently read as "nothing restored"; it
// modifies --for=TASK only (the sections exist nowhere else).
// --sections' value, and the MCP `sections` argument's (mcp.h mcpValueRefusal): a CLOSED, comma-separated, order-insensitive set of lego
// and/or compose, each named at most once. EVERY segment is read, the empty one after a trailing comma included (CodeRabbit 4054594298):
// the loop ends on "no comma left", not on "nothing left", so `lego,` and `lego,,compose` are bad, and so is "".
inline bool sectionsListBad( std::string_view sections ) noexcept
{
    bool             sawLego = false, sawCompose = false, bad = false;
    std::string_view rest    = sections;
    for( bool more = true; more; )
    {
        const std::size_t      comma = rest.find( ',' );
        const std::string_view tok   = comma == std::string_view::npos ? rest : rest.substr( 0, comma );
        if( tok == "lego" )         { bad = bad || sawLego;    sawLego = true; }
        else if( tok == "compose" ) { bad = bad || sawCompose; sawCompose = true; }
        else                        { bad = true; }
        more = comma != std::string_view::npos;
        rest = more ? rest.substr( comma + 1 ) : std::string_view();
    }
    return bad || ( !sawLego && !sawCompose );
}

static inline void validateSectionsModifier( Config& c ) noexcept
{
    if( c.sections.empty() )
    {
        return;
    }
    if( c.forTask.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --sections=lego,compose modifies --for=TASK — pass both (e.g. ripwire <dir> --for=\"…\" --sections=lego,compose)\n" );
        c.ok = false;
        return;
    }
    if( sectionsListBad( std::string_view( c.sections.data(), c.sections.size() ) ) )
    {
        rw::emitTo( stderr, "ripwire: --sections needs a comma-separated list of lego and/or compose, each named once — got '{}', e.g. --sections=lego,compose\n",
                    std::string_view( c.sections.data(), c.sections.size() ) );
        c.ok = false;
    }
}

// P4 (capture-audit 2026-09-04, L7): the two default-ceiling modifiers are inert without their verb — refused,
// naming the pairing (M16's rule: a bare modifier never emits the default map at exit 0).
static inline void validateDefaultCeilingModifiers( Config& c ) noexcept
{
    if( c.zoomLevelsSet && !c.zoom )
    {
        rw::emitRaw( stderr, "ripwire: --zoom-levels=N modifies --zoom — pass it too (e.g. ripwire <dir> --zoom --zoom-levels=0 prints every level)\n" );
        c.ok = false;
    }
    if( c.includeBuiltins && !c.externalSurface )
    {
        rw::emitRaw( stderr, "ripwire: --include-builtins modifies --external-surface — pass it too (e.g. ripwire <dir> --external-surface --include-builtins)\n" );
        c.ok = false;
    }
}

static inline void validateGrepHandleModifier( Config& c ) noexcept
{
    if( c.grepHandles && c.grep.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --handles modifies --grep=STR or --regex=PAT — pass one too (e.g. ripwire <dir> --grep=stale --handles)\n" );
        c.ok = false;
    }
}

// ── THE --since HOST TABLE (capture-audit verify-wave2 N4, 2026-09-05) ────────────────────────────────
// --since is a GLOBAL flag with five consumers in TWO CLASSES, and the classes ask different questions:
//   WINDOW   hosts ask "how far back does the churn walk go". A value the repo's history never reaches
//            (--since=1999-01-01) is simply ALL of history, and is answered with the window stamped as given.
//   BASELINE hosts ask "which COMMIT do I compare against". The same value names no commit, so there is
//            nothing to diff against and the run refuses.
// Both answers are honest, and they are deliberately NOT the same answer — wave 1's N4 was closed at the
// SOURCE (one resolver, one sentence) while the behaviours still diverged, and verify-wave2 was right that
// "one policy" had not been shown. What makes it one policy is that the CLASS IS DECLARED HERE, once, and
// every decision about --since reads this table: the "the flag would do nothing" refusal below, and the
// no-baseline refusal in main.cpp — which used to spell its own half as `!cfg.sliceSpec.empty()`, a second
// copy of the host list that a sixth consumer could contradict by omission. Now a new host adds one row and
// inherits both decisions; a host that forgets the row cannot run with --since at all (the refusal below
// fires), so the failure mode is loud rather than a silently wrong class.
// Gate: test/sincecheck.sh re-derives these rows FROM THIS TABLE and asserts each one's behaviour on a
// reachable value, an unreachable-but-real one, and an impossible one.
struct SinceHost
{
    std::string_view flag;
    bool             needsBaseline;   // true = compares against a COMMIT; false = walks a WINDOW
};
inline constexpr SinceHost kSinceHosts[] = {
    { "--hotspots",            false },
    { "--cochange",            false },
    { "--rank-by=churn",       false },
    { "--rank-by=churn-decay", false },
    { "--slice",               true  },
};

// --in=DIR's HOSTS, declared the way kSinceHosts declares --since's and for the same reason: --in scopes a
// recent-changes BLOCK, and only a verb that HAS such a block can be scoped. Written as a table rather than as
// `c.rankBy != RankBy::ChurnDecay` inline so that the planned `--for --in=DIR` is ONE ROW here and inherits
// both decisions that read it — this refusal, and main.cpp's derived "did something answer instead" sweep —
// instead of a second copy of the host list that a later consumer can contradict by omission.
inline constexpr std::string_view kInHosts[] = { "--rank-by=churn-decay" };

// Is this host the one the run selected? One switch, beside the table it switches on, so the two cannot
// drift; a flag this function does not know is never active.
inline bool sinceHostActive( const Config& c, std::string_view flag ) noexcept
{
    if( flag == "--hotspots" )            { return c.hotspots; }
    if( flag == "--cochange" )            { return c.cochange; }
    if( flag == "--rank-by=churn" )       { return c.rankBy == RankBy::Churn; }
    if( flag == "--rank-by=churn-decay" ) { return c.rankBy == RankBy::ChurnDecay; }
    if( flag == "--slice" )               { return !c.sliceSpec.empty(); }
    return false;
}

// Is one of --in's hosts the verb this run selected? It REUSES the switch above rather than writing a second
// one: every kInHosts row is a history-windowed verb, which is the same property kSinceHosts rows have, and
// two switches over the same question is the clone --quality-delta catches (it caught exactly that here).
// A kInHosts row must therefore also be a kSinceHosts row — true of --rank-by=churn-decay, and true of the
// planned --for --in=DIR only once --for takes --since, which is the honest order for both flags anyway.
inline bool inHostActive( const Config& c ) noexcept
{
    // The static_assert, not a loop, is what keeps this honest at one row: a loop over a one-row table is a
    // clone of every other any_of-over-a-table in the tree (--quality-delta paired it with two), and a second
    // row here must also grow the refusal's prose, which the assert forces someone to notice.
    static_assert( std::size( kInHosts ) == 1, "--in=DIR reads its single host here and names it in prose below — extend both together" );
    return sinceHostActive( c, kInHosts[0] );
}

// The two questions asked of this table are the SAME walk over it with one predicate switched, so they are
// one function: "is any host selected" and "is the selected host a baseline host". Written as two loops
// first, and --quality-delta named the second a 37-token clone of the first the same afternoon.
inline bool anySinceHostActive( const Config& c, bool baselineOnly = false ) noexcept
{
    for( const SinceHost& h : kSinceHosts )
    {
        if( ( !baselineOnly || h.needsBaseline ) && sinceHostActive( c, h.flag ) ) { return true; }
    }
    return false;
}

// Does the run's --since host need a COMMIT to compare against? Read by main.cpp beside the M8 shape/range
// validation — the one place the no-baseline refusal is decided, now from the one place the class is stated.
inline bool activeSinceHostNeedsBaseline( const Config& c ) noexcept
{
    return anySinceHostActive( c, /*baselineOnly=*/true );
}

// AF1 --page-bytes=N[:K] (forpages.h): N is the page size in bytes (0 = the whole answer), K the 1-based page. It shapes the
// answer-first --for answer on its default path only, so every other combination REFUSES rather than being accepted and
// ignored: a budget is a shed with its own contract (forbudgetfit.h), the legend-first postures are unpaged by definition,
// and the other dialects and the file page carry no answer-first document to cut.
// The value's grammar, N or N:K: false on anything else (a page from 1; 0:K is not a page).
[[nodiscard]] inline bool parsePageBytesSpec( std::string_view spec, std::size_t& bytes, std::size_t& page ) noexcept
{
    const auto parse = []( std::string_view v, std::size_t& out ) noexcept
    {
        const auto [ end, ec ] = std::from_chars( v.data(), v.data() + v.size(), out );
        return !v.empty() && ec == std::errc() && end == v.data() + v.size() && out <= 100000000u;
    };
    const std::size_t colon = spec.find( ':' );
    page = 1;
    if( !parse( spec.substr( 0, colon ), bytes ) ) { return false; }
    if( colon != std::string_view::npos && !( parse( spec.substr( colon + 1 ), page ) && page >= 1 ) ) { return false; }
    return bytes > 0 || page == 1;
}

// CL1 (mappages.h): the runs whose map main.cpp pages under the output ceiling — the bare default map, one root, every shaping
// knob at its default (an explicit --top-k / --max-tokens / --token-budget is the caller's size), XML at the default legend,
// PageRank order. main.cpp also refuses --page-bytes when a report verb answers instead (§B11.4's winner): this predicate
// reads flags, not the dispatch table, so it cannot see every verb.
inline bool mapPageEligible( const Config& c ) noexcept
{
    return c.forTask.empty() && c.query.empty() && c.expand.empty() && c.outline.empty() && !c.packSignatures && c.packTopN <= 0
        && !c.json && !c.html && !c.mermaid && !c.columnar && !c.candidates && !c.topKExplicit && c.maxTokens <= 0 && c.tokenBudget == 0
        && !c.mapDiff && c.rankBy == RankBy::PageRank && c.inDir.empty() && c.pageLimit == 0 && c.pageOffset == 0 && c.legendDefaulted
        && !c.mcp && !c.lsp && c.listen.empty() && c.batchFile.empty() && c.roots.size() == 1 && !honorsPaging( c );
}

// LT1: the verbs the output ceiling pages by their OWN unit, not by bytes — --lint (findings, continued by --offset=K) and a bare
// --expand (bodies and body lines, continued by unserved_next= / lines= next=). --page-bytes takes only 0 there: one switch, the
// same on every paged verb, for "the whole answer"; a page size in bytes would be a second paging grammar beside the verb's own.
inline bool lintPagedVerbAsked( const Config& c ) noexcept
{
    return c.forTask.empty() && ( c.lint || !c.lintRulesDir.empty() ) && c.match.empty() && c.pattern.empty();
}
inline bool expandPagedVerbAsked( const Config& c ) noexcept
{
    return c.forTask.empty() && !c.expand.empty() && !lintPagedVerbAsked( c );
}
// PG1: --grep/--regex (matches, continued by --offset=K) and --clones (clone groups, continued by --offset=K) join the family: a
// default page is byte-budgeted under the output ceiling, and --page-bytes=0 is the whole answer, as on --lint.
inline bool rowPagedVerbAsked( const Config& c ) noexcept
{
    return c.forTask.empty() && c.expand.empty() && !lintPagedVerbAsked( c ) && ( !c.grep.empty() || c.clones );
}

// CL1 (batchpage.h): --batch pages by whole <q> sub-answers under the output ceiling, continued by --offset=K; --page-bytes=0
// is the whole batch. --batch outranks every other verb in dispatch, so it is asked whatever else is on the command line.
inline bool batchPagedVerbAsked( const Config& c ) noexcept
{
    return !c.batchFile.empty() && !c.mcp && !c.lsp && c.listen.empty();
}

// A whole-only verb's --page-bytes refusal: N > 0 is a second paging grammar beside the verb's own unit (`bytesWhy`), and
// N == 0 beside the verb's own page size or window is two answers to one question (`sizeWhy`); nullptr when neither applies.
[[nodiscard]] constexpr const char* wholeOnlyRefusal( std::size_t bytes, bool sizeGiven, const char* bytesWhy, const char* sizeWhy ) noexcept
{
    return bytes != 0 ? bytesWhy : ( sizeGiven ? sizeWhy : nullptr );
}

// PG1: wholeOnlyConflict's --grep / --clones arm — N == 0 alone, and not beside --limit=N (their own page size).
[[nodiscard]] inline const char* rowPagedWholeConflict( const Config& c, std::size_t bytes ) noexcept
{
    return c.clones ? wholeOnlyRefusal( bytes, c.pageLimit > 0,
                                        "beside --clones: only --page-bytes=0 (the whole answer) is accepted — --clones pages by clone groups; follow the root's next= (--offset=K), or size it with --limit=N",
                                        "=0 (the whole answer) does not combine with --limit=N, --clones' own page size — pass one" )
                    : wholeOnlyRefusal( bytes, c.pageLimit > 0,
                                        "beside --grep: only --page-bytes=0 (the whole answer) is accepted — --grep pages by matches; follow the root's next= (--offset=K), or size it with --limit=N",
                                        "=0 (the whole answer) does not combine with --limit=N, --grep's own page size — pass one" );
}

// Why --page-bytes=N cannot shape a --batch / --lint / --expand run, or nullptr when it can (N == 0 alone, without the verb's own size).
[[nodiscard]] inline const char* wholeOnlyConflict( const Config& c, std::size_t bytes ) noexcept
{
    if( batchPagedVerbAsked( c ) )   // CL1 (batchpage.h): N == 0 alone, and not beside --offset=K, one page of the batch
    {
        return wholeOnlyRefusal( bytes, c.pageOffset > 0,
                                 "beside --batch: only --page-bytes=0 (the whole answer) is accepted — --batch pages by whole <q> sub-answers; follow the root's next= (--offset=K)",
                                 "=0 (the whole answer) does not combine with --offset=K, one page of the batch — pass one" );
    }
    if( lintPagedVerbAsked( c ) )
    {
        if( bytes != 0 )         { return "beside --lint: only --page-bytes=0 (the whole answer) is accepted — --lint pages by findings; follow the root's next= (--offset=K), or size it with --limit=N"; }
        if( c.sarif )            { return "=0 does not combine with --sarif, which is never paged"; }
        if( c.pageLimit > 0 )    { return "=0 (the whole answer) does not combine with --limit=N, --lint's own page size — pass one"; }
        return nullptr;
    }
    if( rowPagedVerbAsked( c ) )
    {
        return rowPagedWholeConflict( c, bytes );
    }
    if( bytes != 0 )             { return "beside --expand: only --page-bytes=0 (the whole answer) is accepted — --expand pages by body lines; follow a body's next= or unserved_next=, or size it with --pack-budget-bytes=N"; }
    if( c.packBudgetExplicit )   { return "=0 (the whole answer) does not combine with --pack-budget-bytes=N, --expand's own size — pass one"; }
    return nullptr;
}

// Why --page-bytes cannot shape this run, or nullptr when it can.
[[nodiscard]] inline const char* pageBytesConflict( const Config& c ) noexcept
{
    if( c.forTask.empty() )                                     { return mapPageEligible( c ) ? nullptr : "pages a --for answer or the bare map only"; }
    if( !c.legendAnswerFirst )                                  { return "pages the answer-first order only (not --legend=first)"; }
    if( c.tokenBudget > 0 || ( c.maxTokens > 0 && c.detail > 0 ) ) { return "does not combine with a token budget, which sheds the answer instead"; }
    if( c.json || c.columnar || c.candidates )                  { return "pages the XML answer only"; }
    if( c.pageLimit > 0 || c.pageOffset > 0 )                   { return "does not combine with --limit/--offset, the file-grain page"; }
    if( !c.legendHave.empty() )                                 { return "does not combine with --legend-have=, a second posture for one answer"; }
    return nullptr;
}

inline void validatePageBytes( Config& c ) noexcept
{
    if( c.pageBytesSpec.empty() || !c.ok )
    {
        return;
    }
    std::size_t bytes = 0, page = 1;
    if( !parsePageBytesSpec( c.pageBytesSpec, bytes, page ) )
    {
        rw::emitTo( stderr, "ripwire: --page-bytes needs a page size in bytes, N or N:K (K a page from 1; 0 = the whole answer) — got '{}', "
                            "e.g. --page-bytes=6000\n", c.pageBytesSpec );
        c.ok = false;
        return;
    }
    const bool  ownUnit = batchPagedVerbAsked( c ) || lintPagedVerbAsked( c ) || expandPagedVerbAsked( c ) || rowPagedVerbAsked( c );
    const char* why     = ownUnit ? wholeOnlyConflict( c, bytes ) : pageBytesConflict( c );
    if( why != nullptr )
    {
        // #1064: a refused VALUE beside a verb that pages by its own unit names the value given, so "beside --expand" never
        // reads as "--expand is missing"
        const std::string_view given = ownUnit && bytes != 0 ? c.pageBytesSpec : std::string_view();
        rw::emitTo( stderr, "ripwire: --page-bytes{}{}{}{}\n", given.empty() ? "" : "=", given, why[0] == '=' ? "" : " ", why );
        c.ok = false;
        return;
    }
    c.forPageBytes = bytes;
    c.forPage      = page;
}

// LT1: --page-bytes=0 was given and accepted — the caller's explicit "whole answer", on any verb that pages (--for, the bare map,
// --lint, --expand). Read after validatePageBytes; every paged verb asks this one predicate.
inline bool wholeAnswerAsked( const Config& c ) noexcept
{
    return !c.pageBytesSpec.empty() && c.forPageBytes == 0;
}

// CL1 (outputceiling.h): the body budget of a bare --expand. The historic 64 KB default let one call print 51,406 characters
// (GA1 DEV gson, --expand=toString: 33 definitions) — past the agent harness's 30,000-character inline limit, so the answer
// reached the agent as a 2 KB preview. The default now leaves room under kOutputCeilingChars for the root, the legend and
// the <calls> rows; packBodies' existing cut vocabulary carries the rest: a cut body says truncated="1" lines="lo-hi/T" and
// next= (the slice that continues it), unserved definitions are named by the root's unserved_next=. An explicit
// --pack-budget-bytes=N is the caller's size and is left alone. --for keeps its own budgets (it is paged by forpages.h).
inline constexpr std::size_t kExpandCeilingBodyBytes = 16000;
// The <bodies> section a bare --expand's render must fit (main.cpp refits the budget when <b> tag attributes push it over), and
// the smallest budget a refit may reach. kOutputCeilingChars less the root (with unserved_next=, up to ~1.5 KB) and the legend.
inline constexpr std::size_t kExpandCeilingBodiesBytes = 20000;
inline constexpr std::size_t kExpandCeilingFloorBytes  = 2000;
inline void applyExpandCeiling( Config& c ) noexcept
{
    if( c.ok && !c.expand.empty() && c.forTask.empty() && !c.packBudgetExplicit && !wholeAnswerAsked( c ) )
    {
        c.packBudgetBytes = std::min( c.packBudgetBytes, kExpandCeilingBodyBytes );
    }
}

// A two-value modifier of --for that only shapes its answer (--rows=, --bodies=): a closed set, and refused on any other verb rather
// than accepted and ignored. `flag` is the name without dashes, `noun` what it shapes, `example` the value the refusal suggests.
struct ForClosedModifier
{
    std::string_view flag, a, b, example, noun;
    bool ( *rides )( const Config& ) = nullptr;   // the verbs it shapes besides --for (nullptr: --for only)
    std::string_view verbs = "a --for answer";     // how the refusal names them
    std::string_view c = {};   // a third value, when the set has one (--qsubject=on|report|off)
};
inline void validateForClosedModifier( Config& c, std::string_view spec, const ForClosedModifier& m ) noexcept
{
    if( spec.empty() || !c.ok )
    {
        return;
    }
    if( spec != m.a && spec != m.b && ( m.c.empty() || spec != m.c ) )
    {
        if( !m.c.empty() )
        {
            rw::emitTo( stderr, "ripwire: --{} needs {}, {} or {} — got '{}', e.g. --{}={}\n", m.flag, m.a, m.c, m.b, spec, m.flag, m.example );
            c.ok = false;
            return;
        }
        rw::emitTo( stderr, "ripwire: --{} needs {} or {} — got '{}', e.g. --{}={}\n", m.flag, m.a, m.b, spec, m.flag, m.example );
        c.ok = false;
        return;
    }
    if( c.forTask.empty() && ( m.rides == nullptr || !m.rides( c ) ) )
    {
        rw::emitTo( stderr, "ripwire: --{} shapes the {} of {} only\n", m.flag, m.noun, m.verbs );
        c.ok = false;
    }
}
// The two: FMT2 --rows=lines|elements (forrowlines.h), the form of a --for answer's <sigs>/<tail> rows; NB1 --bodies=inline|pointer
// (forbodyptr.h), the form of the bodies on its first page.
inline void validateForClosedModifiers( Config& c ) noexcept
{
    validateForClosedModifier( c, c.rowsSpec, { "rows", rw::rowlines::kRowsLines, rw::rowlines::kRowsElements, rw::rowlines::kRowsElements, "rows" } );
    validateForClosedModifier( c, c.bodiesSpec, { "bodies", rw::bodyptr::kBodiesInline, rw::bodyptr::kBodiesPointer, rw::bodyptr::kBodiesPointer, "bodies" } );
    // S3 GRADE-REACH: the set= grade rides the callers (not callees), defs and grep verbs too; S6: the signature line, --defs and --for
    validateForClosedModifier( c, c.answerGradeSpec, { "answer-grade", rw::answergrade::kOn, rw::answergrade::kOff, rw::answergrade::kOff, "set= grades",
                                                       []( const Config& k ) { return !k.callers.empty() || !k.defsSpec.empty() || !k.grep.empty(); },
                                                       "a --for, --callers, --defs or --grep answer" } );
    // ANSWER-GRADE: the candidates export carries no grade, so an explicit on there would be served ungraded (CodeRabbit #866); --json
    // refuses --answer-grade= outright (its own not-yet-supported guard), so only candidates is named here
    if( c.ok && c.answerGradeSpec == rw::answergrade::kOn && c.candidates )
    {
        rw::emitRaw( stderr, "ripwire: --answer-grade=on grades the XML --for answer only; --format=candidates carries no grade — drop one of the two\n" );
        c.ok = false;
    }
    validateForClosedModifier( c, c.defSigsSpec, { "def-sigs", rw::defsig::kOn, rw::defsig::kOff, rw::defsig::kOff, "signature lines",
                                                   []( const Config& k ) { return !k.defsSpec.empty(); }, "a --defs or --for answer" } );
    validateForClosedModifier( c, c.qsubjectSpec, { .flag = "qsubject", .a = rw::qsubject::kOn, .b = rw::qsubject::kOff, .example = rw::qsubject::kOff,
                                                     .noun = "subject=", .c = rw::qsubject::kReport } );
    rw::qsubject::typedSpec() = c.ok ? c.qsubjectSpec : std::string_view();   // S2: the posture for readers that see no Config
    validateForClosedModifier( c, c.skeletonSpec, { "skeleton", rw::skeleton::kOn, rw::skeleton::kOff, rw::skeleton::kOff, "page 1" } );
    // S4 STOP-PAGE: the stop page of the same four answers the set= grade rides
    validateForClosedModifier( c, c.lookupStopSpec, { "lookup-stop", rw::lookupstop::kOn, rw::lookupstop::kOff, rw::lookupstop::kOff, "stop page",
                                                      []( const Config& k ) { return !k.callers.empty() || !k.defsSpec.empty() || !k.grep.empty(); },
                                                      "a --for, --callers, --defs or --grep answer" } );
    // EXPLORATORY-STOP: the coverage page of an impact answer, direct or routed from --for
    validateForClosedModifier( c, c.exploratoryStopSpec, { "exploratory-stop", rw::exploratorystop::kOn, rw::exploratorystop::kOff, rw::exploratorystop::kOff,
                                                           "coverage page", []( const Config& k ) { return !k.impactSym.empty(); },
                                                           "a --for or --impact answer" } );
}

// #477 slice 1: --role= picks the edge family --dump-graph emits. Only import exists in this slice. call and all parse and
// refuse by name, so the flag's spelling is final from v1 and the later slice adds a value rather than a spelling.
inline void validateDumpGraphRole( Config& c ) noexcept
{
    if( c.dumpRoleSpec.empty() )
    {
        return;
    }
    if( !c.dumpGraph )
    {
        rw::emitRaw( stderr, "ripwire: --role= picks the edge family of --dump-graph only — pass both (e.g. ripwire <dir> --dump-graph --role=import)\n" );
        c.ok = false;
        return;
    }
    if( c.dumpRoleSpec == "call" || c.dumpRoleSpec == "all" )
    {
        rw::emitTo( stderr, "ripwire: --dump-graph --role={} is not served yet: slice 1 dumps import edges only (--role=import, the default)\n", c.dumpRoleSpec );
        c.ok = false;
        return;
    }
    if( c.dumpRoleSpec != "import" )
    {
        rw::emitTo( stderr, "ripwire: --role= is import, call or all, not '{}' (e.g. ripwire <dir> --dump-graph --role=import)\n", c.dumpRoleSpec );
        c.ok = false;
    }
}

inline void validateModifierGuards( Config& c ) noexcept
{
    validatePagingHonored( c );      // §P8/G2: --limit/--offset on a verb that windows nothing (see its header)
    validateColumnarVerb( c );       // §A5b:   --format=columnar on a verb with no flat row list (see its header)
    validateShapingFlagsHonored( c ); // §B9 + §H4/M-4: --top-k / --max-tokens / --token-budget on a report/
                                      // paging verb that shapes with none of them (one guard, three rows)
    noticeShapingFlagIgnored( c );   // §B9.2:  the same two flags OUTSIDE that family — a NOTICE, never c.ok
    validateLspShaping( c );         // the server transport refuses the shaping knobs outright — see its header

    validateLegendModifier( c );
    validateFormatLines( c );        // FORMAT-LINES: after the posture, which tells an asked legend from the default one
    validatePageBytes( c );          // AF1: after the posture, which decides whether the answer is answer-first at all
    applyExpandCeiling( c );         // CL1: a bare --expand's body budget keeps the whole answer under the output ceiling
    validateForClosedModifiers( c ); // FMT2 --rows= is lines|elements, NB1 --bodies= is inline|pointer; each with --for only
    validateDumpGraphRole( c );      // #477: --role= rides --dump-graph only; call/all parse and refuse by name in slice 1
    validateSectionsModifier( c );   // L2 (round-1 lever B1): --sections= modifies --for only, closed set
    validateGrepHandleModifier( c );
    validateDefaultCeilingModifiers( c );   // P4 (L7): --zoom-levels / --include-builtins ride their verb only

    // --mcp-token/--allow-remote-edits are read ONLY inside the --listen HTTP branch (main.cpp's
    // McpHttpConfig assembly) — the stdio --mcp path never touches either member, so bare `--mcp --mcp-token=…`
    // (no --listen) is exactly as inert as no `--mcp` at all. Refuse loudly rather than let a caller believe
    // they set a token or granted remote-edit access that never reached the server.
    if( !c.mcpToken.empty() && c.listen.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --mcp-token is read by the --listen HTTP transport only — pass both (e.g. ripwire . --listen=127.0.0.1:8765 --mcp-token=SECRET)\n" );
        c.ok = false;
    }
    // --mcp-legend= shapes the stdio session's legend posture; the HTTP transport holds no session (every answer inline).
    if( !c.mcpLegend.empty() && ( !c.mcp || !c.listen.empty() ) )
    {
        rw::emitRaw( stderr, "ripwire: --mcp-legend is read by the stdio MCP server only (--listen holds no legend session) — e.g. ripwire . --mcp --mcp-legend=inline\n" );
        c.ok = false;
    }
    refuseLegendHaveMisuse( c );
    refuseLegendSeenMisuse( c );
    if( !c.mcpTools.empty() && !c.mcp )   // --listen sets c.mcp, so this covers both transports
    {
        rw::emitRaw( stderr, "ripwire: --mcp-tools is read by the MCP server only — pass --mcp (or --listen) too, e.g. ripwire . --mcp --mcp-tools=core\n" );
        c.ok = false;
    }
    if( c.allowRemoteEdits && c.listen.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --allow-remote-edits is read by the --listen HTTP transport only — pass both (e.g. ripwire . --listen=127.0.0.1:8765 --allow-remote-edits --mcp-token=SECRET)\n" );
        c.ok = false;
    }

    // --lsp and the MCP transports all own stdin, and --lsp has no socket form in Phase 1 (docs/LSP.md
    // Non-Goals), so the combination is REFUSED rather than resolved by precedence — the caller must pick
    // one protocol per stdin rather than discover by silence which one a process actually spoke.
    if( c.lsp && ( c.mcp || !c.listen.empty() ) )
    {
        rw::emitRaw( stderr, "ripwire: --lsp speaks stdio and --mcp/--listen already own it — one protocol per stdin; drop --mcp/--listen to run the LSP server\n" );
        c.ok = false;
    }

    // --force is read ONLY by `ripwire wrap <agent>` (src/wrap.h, its OWN raw-argv scan — main() returns from
    // runWrap before Config/parseArgs even runs). The flag surface still accepts it into Config::force
    // (kBoolFlags), but nothing ever reads that member outside `wrap`, so `ripwire <dir> --force` silently
    // does nothing for any verb. Refuse — this is a different subcommand, not a missing companion flag.
    if( c.force )
    {
        rw::emitRaw( stderr, "ripwire: --force only applies to `ripwire wrap <agent>` (proceed past CRITICAL skill findings) — pass it there instead (e.g. ripwire wrap claude --force)\n" );
        c.ok = false;
    }

    // --run-timeout caps --run-trace's command and reaches nothing anywhere else; alone it would silently
    // no-op exactly like the modifiers around it. Refuse loudly, naming both flags.
    if( c.runTimeoutSec > 0 && c.runTrace.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --run-timeout=SECONDS modifies --run-trace — pass it too (e.g. ripwire <dir> --run-trace=\"make -j\" --run-timeout=60)\n" );
        c.ok = false;
    }
    // issue #594: --deadline-ms bounds --help-task's answer and reaches nothing else — same modifier-alone contract.
    if( c.helpTaskDeadlineMs > 0 && c.helpTask.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --deadline-ms=N modifies --help-task — pass it too (e.g. ripwire <dir> --help-task=\"review my changes\" --deadline-ms=6000)\n" );
        c.ok = false;
    }

    // capture-audit 2026-09-04 (M16): --naming-locals is a --lint MODIFIER (the naming-* rules pointed at local
    // variables; verbs_lint.h's mergeNamingLens is its only reader) and reaches nothing else. --help called it
    // "a no-op alone"; a documented no-op is still the accept-and-ignore class every sibling here refuses.
    if( c.namingLocals && !c.lint )
    {
        rw::emitRaw( stderr, "ripwire: --naming-locals modifies --lint (the naming-* rules over local variables) — pass both (e.g. ripwire <dir> --lint --naming-locals)\n" );
        c.ok = false;
    }

    // M16, the one modifier here that gets a NOTICE and not a refusal, by decision: --no-stable opts out of
    // the stable ordering --mcp/--listen turn on (parseArgs' tail) and is read nowhere else, so on the CLI it
    // changes nothing. test/guardmsgcheck.sh pins bare `--no-stable` and `--order=stable --no-stable` as
    // accepted CLI spellings and ~70 cache-gate invocations pass it bare — a refusal would break a documented
    // composition. One line on stderr is the honest floor: a caller can tell a no-op from a typo, and no
    // output byte moves. (--listen= sets c.mcp, so the server transports are both covered by the one test.)
    if( c.noStable && !c.mcp )
    {
        rw::emitRaw( stderr, "ripwire: --no-stable is read only by --mcp/--listen (it opts out of the stable ordering the server turns on) — it changed nothing here; the CLI map orders important-first unless you pass --order=stable\n" );
    }

    // capture-audit 2026-09-04 (H11): --allow-dirty is the explicit consent --quality-baseline needs before
    // it pins a floor on a tree that differs from HEAD. It is read at exactly one site (verbs_quality.h's
    // baseline arm) and reaches nothing else, so alone it is the accept-and-ignore class every modifier
    // around it refuses. Named with the flag it modifies, because a caller who typed it alone was reaching
    // for that verb.
    // idea #11: --show-stale restores the stale rows --quality-delta collapses, and is read nowhere else.
    if( c.showStale && !c.qualityDelta )
    {
        rw::emitRaw( stderr, "ripwire: --show-stale modifies --quality-delta (it prints the stale-ack rows the default answer collapses) — pass both (e.g. ripwire <dir> --quality-delta --show-stale)\n" );
        c.ok = false;
    }

    if( c.allowDirty && !c.qualityBaseline )
    {
        rw::emitRaw( stderr, "ripwire: --allow-dirty modifies --quality-baseline (it consents to pinning a floor on a tree that differs from HEAD) — pass both (e.g. ripwire <dir> --quality-baseline --allow-dirty)\n" );
        c.ok = false;
    }

    // --with-profile joins measured scope heat onto --lint findings and reaches nothing anywhere else;
    // alone it would silently no-op exactly like the modifiers around it. Refuse loudly.
    if( !c.withProfile.empty() && !c.lint )
    {
        rw::emitRaw( stderr, "ripwire: --with-profile=FILE modifies --lint — pass it too (e.g. ripwire <dir> --lint --with-profile=report.txt)\n" );
        c.ok = false;
    }

    validateSarifModifierGuards( c );          // --sarif's four companion guards, split out for the same reason
                                                // the rows above it are (see its own header)
    validateLintSelectionModifierGuards( c );  // --lint-select=/--lint-ignore='s companion guard, same reason

    // --with-history is the OPT-IN git-history name oracle for --doc-drift and --whereis (src/gitoracle.h) —
    // main.cpp's buildHistoryIndex() is only ever CALLED from those two verbs' dispatch, so the flag alone
    // reaches nothing. Alone it silently no-ops exactly like --anchor/--cochange-boost (validateConfig); refuse loudly.
    if( c.withHistory && !c.docDrift && !c.whereisFlag )
    {
        rw::emitRaw( stderr, "ripwire: --with-history modifies --doc-drift or --whereis=SYM — pass one (e.g. ripwire <dir> --doc-drift --with-history)\n" );
        c.ok = false;
    }

    // --grep-context=N (and its --grep-before=N/--grep-after=N components — all three set the SAME
    // grepBefore/grepAfter members, see parseArgs) only widens a --grep/--regex hit; alone it silently no-ops
    // (grepHits is only ever called inside the `!cfg.grep.empty()` branch, main.cpp). Refuse loudly.
    if( ( c.grepBefore > 0 || c.grepAfter > 0 ) && c.grep.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --grep-context=N (or --grep-before/--grep-after) modifies --grep=STR or --regex=PAT — pass one (e.g. ripwire <dir> --grep=STR --grep-context=3)\n" );
        c.ok = false;
    }

    // --no-prefilter forces a full scan instead of the trigram prefilter — meaningful ONLY inside the same
    // `!cfg.grep.empty()` branch as --grep-context above. Alone it silently no-ops; refuse loudly.
    if( c.noPrefilter && c.grep.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --no-prefilter modifies --grep=STR or --regex=PAT — pass one (e.g. ripwire <dir> --grep=STR --no-prefilter)\n" );
        c.ok = false;
    }

    // G3: --and=/--not=/--grep-scope= modify --grep=STR only — literal, not --regex=PAT (a flat substring
    // term list has no meaning against a regex's own alternation/anchoring, and ugrep's own CNF stays
    // regex-string-only for the same reason). Alone (no --grep) they would silently no-op like the
    // modifiers above; combined with --regex they would silently ignore the extra terms. Both refuse loudly.
    if( ( !c.grepAnd.empty() || !c.grepNot.empty() || !c.grepScope.empty() ) && c.grep.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --and=/--not=/--grep-scope= modify --grep=STR — pass it too (e.g. ripwire <dir> --grep=stale --and=mcp)\n" );
        c.ok = false;
    }
    if( !c.lsp && !c.lspLangMap.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --lsp-langmap is the alias map FOR --lsp — pass --lsp too (e.g. ripwire <dir> --lsp --lsp-langmap=FILE)\n" );
        c.ok = false;
    }
    if( c.whereisFullText && !c.whereisFlag )
    {
        rw::emitRaw( stderr, "ripwire: --whereis-full-text modifies --whereis=SYM — pass it too (e.g. ripwire <dir> --whereis=parseArgs --whereis-full-text)\n" );
        c.ok = false;
    }
    if( !c.whereisListing.empty() && !c.whereisFlag )
    {
        rw::emitRaw( stderr, "ripwire: --whereis-listing=defs|refs|all modifies --whereis=SYM — pass it too (e.g. ripwire <dir> --whereis=parseArgs --whereis-listing=all)\n" );
        c.ok = false;
    }
    // R-H: --grep-in= is the one grep modifier that ALSO applies to --regex (a regex hit lands in a span
    // exactly like a literal one), so its refusal tests both spellings rather than --grep= alone.
    if( !c.grepIn.empty() && c.grep.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --grep-in=code|any modifies --grep=STR / --regex=PAT — pass one too (e.g. ripwire <dir> --grep=stale --grep-in=any)\n" );
        c.ok = false;
    }
    if( ( !c.grepAnd.empty() || !c.grepNot.empty() ) && c.grepRegex )
    {
        rw::emitRaw( stderr, "ripwire: --and=/--not= are literal-only and do not apply to --regex=PAT — use --grep=STR --and=... instead, or fold the term into the regex itself (e.g. --regex='A.*B')\n" );
        c.ok = false;
    }

    // --with-graph splices a mermaid block into ONE bundle's closing </ctx> — only --for and --pack-task ever
    // call packGraphBlock (main.cpp); --partition already warns-and-continues (N+1 bundles, no single graph to
    // splice into) rather than silently dropping it, so it is excluded here on purpose. Alone (no --for/
    // --pack-task/--partition) it silently no-ops; refuse loudly.
    if( c.withGraph && c.forTask.empty() && !c.packTaskFlag && c.partitionCount <= 0 )
    {
        rw::emitRaw( stderr, "ripwire: --with-graph modifies --for=TASK or --pack-task=TASK — pass one (e.g. ripwire <dir> --pack-task=\"task\" --with-graph)\n" );
        c.ok = false;
    }

    // --since scopes --hotspots/--cochange/--rank-by=churn|churn-decay to commits after a point; every other
    // verb ignores it outright (main.cpp only reads cfg.since inside those paths). Alone it silently no-ops;
    // refuse loudly. P0-4: churn-decay joins the list — its DEFAULT walk is the whole history (the decay is
    // the window), and an explicit --since narrows that walk exactly as it narrows churn's.
    // card A4: --slice=SYM:VAR joins the list — there --since is not a churn WINDOW but the revision whose
    // def-use slice this one is diffed against (src/slicediff.h). Same flag, same two spellings, and the
    // same rule as every other pairing: a run where the flag would do nothing refuses instead.
    if( !c.since.empty() && !anySinceHostActive( c ) )
    {
        rw::emitRaw( stderr, "ripwire: --since=REV|DATE scopes --hotspots/--cochange/--rank-by=churn|churn-decay, and beside --slice=SYM:VAR it names the revision to diff that variable's def-use slice against — pass one (e.g. ripwire <dir> --hotspots --since=\"1 week ago\")\n" );
        c.ok = false;
    }

    // --in=DIR (C1-b, 2026-09-12) scopes a recent-changes BLOCK to one directory, and only a HOST that has such a
    // block can be scoped — kInHosts above is that list, so this reads the table instead of spelling one host by
    // hand. Same rule as --since: a run where the flag would do nothing refuses instead, naming the remedy.
    //
    // THE REFUSAL SET, in full, because --help and the CHANGELOG state exactly these and nothing more:
    //   not a host           (--rank-by is anything but churn-decay, or absent)
    //   multi-root           the block --in scopes is single-root only, so there is none to scope
    //   --top-k=N            ANY N, not only 0. Under --in the symbol map is a STUB, and --top-k sizes exactly the
    //                        rows the stub does not print — so the flag shapes nothing, whatever its value. It used
    //                        to be refused only at 0, and at 0 it was refused THREE times over (this arm, plus two
    //                        from validateShapingFlagsHonored, which --in has now left — see honorsPaging).
    //   --json               named by the --json allow-list walk (jsonUnsupportedVerb), not here.
    // NOT refused, and documented as composing: --limit/--offset (they window the scoped block — see
    // validatePagingHonored) and --max-tokens/--token-budget (they shape the document that IS emitted).
    //
    // A chain of `else if`, not three independent guards: one bad combination gets one message. The directory
    // itself is checked twice in main.cpp — against the filesystem (inDirIsUnderRoot, the cheap first reject) and
    // then against the CRAWL's own spellings, which is the only check that can tell DIR from a typo.
    if( !c.inDir.empty() )
    {
        if( !inHostActive( c ) )
        {
            // The sentence names the single host in kInHosts (inHostActive's static_assert pins the count).
            rw::emitTo( stderr, "ripwire: --in=DIR scopes the recent-changes block of {} to one directory — pass it "
                                  "(e.g. ripwire <dir> --rank-by=churn-decay --in=src)\n", kInHosts[0] );
            c.ok = false;
        }
        else if( c.roots.size() >= 2 )
        {
            rw::emitRaw( stderr, "ripwire: --in=DIR scopes a single-root map; the <recent> block it scopes is absent under multi-root — pass one root (e.g. ripwire <dir> --rank-by=churn-decay --in=src)\n" );
            c.ok = false;
        }
        else if( c.topKExplicit )
        {
            rw::emitRaw( stderr, "ripwire: --in=DIR stubs the symbol map, and --top-k=N sizes exactly the rows the stub does not print — drop one of them "
                                  "(e.g. ripwire <dir> --rank-by=churn-decay --in=src, or drop --in to size the map). --limit/--offset page the scoped block; "
                                  "--max-tokens/--token-budget shape the document that is emitted\n" );
            c.ok = false;
        }
    }

    // --cochange-recur=K / --cochange-groups are read ONLY inside the --cochange branch of
    // runMaintenanceViews (main.cpp). Alone they silently no-op; refuse loudly, exactly like --since above.
    if( ( c.cochangeRecur > 0 || c.cochangeGroups ) && !c.cochange )
    {
        rw::emitRaw( stderr, "ripwire: --cochange-recur=K and --cochange-groups modify --cochange — pass it (e.g. ripwire <dir> --cochange --cochange-recur=2)\n" );
        c.ok = false;
    }

    // --cochange-groups covers the repo-wide VIOLATING-PAIR set; with --cochange=FILE there is one core file
    // by construction and the group form has nothing to group. Refusing beats emitting a one-file "group"
    // that looks like a finding — the honest reading is that the question is not defined for this form.
    if( c.cochangeGroups && !c.cochangeFile.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --cochange-groups groups the repo-wide violating pairs — it has nothing to group under --cochange=FILE, whose core file is already the one you named (e.g. ripwire <dir> --cochange --cochange-groups)\n" );
        c.ok = false;
    }

    // --baseline/--baseline-update write/merge the `.ripwire_arch_baseline` sidecar — both are read only
    // inside the `!cfg.archRules.empty()` branch of runArchViews (main.cpp). Alone they silently no-op; refuse
    // loudly (mirrors --gateability/--abi/--plan's "rides on another verb's sweep" shape, validateConfig below).
    if( ( c.baseline || c.baselineUpdate ) && c.archRules.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --baseline/--baseline-update writes the --arch=FILE debt sidecar — pass both (e.g. ripwire <dir> --arch=rules.yaml --baseline)\n" );
        c.ok = false;
    }

    // On the --for companion (the ONLY one where --detail is a genuine COUNT rather than a boolean "restore
    // the full listing" trigger — --owners/--doc-drift/--whereis/--stray-content/--flags all read
    // `cfg.detail != 0` as a bool, see the writeX(…, cfg.detail ? SIZE_MAX : kCap) call sites in main.cpp),
    // main.cpp:1622-1634 clamps the body count to std::min(detail, forTopN, corpusSize) with NO signal that a
    // larger request was truncated — the same "accepted, silently capped" failure --rank-by/--format/--order
    // avoid by refusing an out-of-range VALUE outright. forTopN (--pack-top-n=N, else 40) is knowable from the
    // flags alone, before ingest, so this can refuse here rather than clamp silently at dispatch time.
    if( !c.forTask.empty() )
    {
        const int forTopN = c.packTopN > 0 ? c.packTopN : 40;
        if( c.detail > forTopN )
        {
            rw::emitTo( stderr, "ripwire: --detail={} exceeds the ranked head — N must be 1..{} (raise the head with --pack-top-n=N, or lower --detail)\n", c.detail, forTopN );
            c.ok = false;
        }
    }

    // --compress strips comments from body output — every call site is a body emitter: --expand/--outline
    // (serialize.h packBodies/packOutline), --for's SERVED bodies (the T3 auto/anchor bundle and --detail's
    // top-N, both inside the --for branch), --exemplar, --pack-task, and --from-trace (main.cpp
    // PackTaskInputs/FromTraceInputs). Alone (none of those) it silently no-ops — verified: `ripwire <dir>
    // --compress` is byte-identical to the plain map. Refuse loudly rather than let a caller believe they
    // compressed something. Bare --for is admitted whole, not only --detail>0 (paper-shape lane, arXiv
    // 2607.09691: served bodies are the tokens worth compressing): which route serves bodies is a RUN-time
    // fact, so on the compact (conceptual) route the flag has nothing to strip and no-ops, disclosed by the
    // absent compress= attribute (gate: test/forcompresscheck.sh, the stated residual).
    if( c.compress && c.expand.empty() && c.outline.empty() && !c.packTaskFlag && c.fromTrace.empty()
        && c.exemplar.empty() && c.forTask.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --compress strips comments from served-body output (expand/outline/for/pack-task/from-trace/exemplar) — pass one (e.g. ripwire <dir> --expand=SYM --compress)\n" );
        c.ok = false;
    }

    // --color-by bakes the initial node-colour mode of the --html page — writeHtml is its only reader.
    // Alone it silently no-ops; refuse loudly (same shape as --with-graph/--compress above).
    if( c.colorByExplicit && !c.html )
    {
        rw::emitRaw( stderr, "ripwire: --color-by=MODE colors the --html export — pass both (e.g. ripwire <dir> --html=g.html --color-by=community)\n" );
        c.ok = false;
    }
}

// The three --auto-bodies guards, lifted out of validateConfig, which is already one of the longest
// functions in this file and grows by a stanza on every flag added. Same shape as the --signatures-only
// pair it sits beside: --auto-bodies opts out of COMPACT conceptual serving, so ALONE it modifies
// nothing, and it contradicts BOTH of the other body postures — honoring one of a contradictory pair
// silently drops the other's effect with no tell, so the pair is refused loudly instead, each with the
// distinction spelled out. It is a PERMANENT posture flag beside --signatures-only and --detail=N, not a
// migration aid: a caller who wants inline bodies on conceptual queries stays supported indefinitely.
inline void refuseAutoBodiesMisuse( Config& c )
{
    if( c.autoBodies && c.forTask.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --auto-bodies modifies --for=TASK — pass both (e.g. ripwire <dir> --for=\"task\" --auto-bodies)\n" );
        c.ok = false;
    }
    if( c.autoBodies && c.signaturesOnly )
    {
        rw::emitRaw( stderr, "ripwire: --auto-bodies contradicts --signatures-only — pass one (--auto-bodies asks for the automatic bodies; --signatures-only means no bodies at all)\n" );
        c.ok = false;
    }
    if( c.autoBodies && c.detail > 0 )
    {
        rw::emitRaw( stderr, "ripwire: --auto-bodies contradicts --detail=N — pass one (--detail=N is the explicit body knob and already supersedes the automatic pick)\n" );
        c.ok = false;
    }
}

inline void validateAgent( Config& c ) noexcept
{
    if( !c.agent.empty() && !c.doctor )
    {
        rw::emitRaw( stderr, "ripwire: --agent=codex modifies --doctor — pass both (e.g. ripwire <dir> --doctor --agent=codex)\n" );
        c.ok = false;
    }
    if( !c.agent.empty() && c.agent != "codex" && c.agent != "claude" )
    {
        rw::emitTo( stderr, "ripwire: unsupported --agent value '{}' (supported: codex, claude)\n", std::string_view( c.agent.data(), c.agent.size() ) );
        c.ok = false;
    }
}

// qd-superlinear — --quality-off= is the super-linear kind's kill switch: a closed list (the kind, or one language's table),
// and only beside a verb that computes the kind. A misspelled name would leave the kind on with exit 0, so it is refused.
inline void validateQualityOff( Config& c ) noexcept
{
    if( c.qualityOff.empty() )
    {
        return;
    }
    static constexpr std::array<std::string_view, 7> kOffNames = { "super-linear",    "super-linear:cpp", "super-linear:c", "super-linear:py",
                                                                   "super-linear:ts", "super-linear:js",  "super-linear:rs" };
    for( std::string_view list = c.qualityOff; !list.empty(); )
    {
        const std::size_t      comma = list.find( ',' );
        const std::string_view token = list.substr( 0, comma );
        if( std::find( kOffNames.begin(), kOffNames.end(), token ) == kOffNames.end() )
        {
            rw::emitTo( stderr, "ripwire: --quality-off= names super-linear or super-linear:<lang> (cpp, c, py, ts, js, rs), comma-separated; got '{}'\n", token );
            c.ok = false;
            return;
        }
        list = comma == std::string_view::npos ? std::string_view{} : list.substr( comma + 1 );
    }
    if( c.ok && !c.qualityDelta && !c.qualityBaseline && c.qualityDeltaRange.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --quality-off= turns a --quality-delta kind off — pass it with --quality-delta or --quality-baseline\n" );
        c.ok = false;
    }
}

// --given and --explain-rank modify the ranking of --for / --pack-task; their refusals, lifted out of validateConfig (integration-1218:
// they met there and pushed its complexity past main's). Each check is the one validateConfig ran; the --given pair now runs beside the
// --explain-rank trio, so when several refusals fire at once, the --no-mention-boost / --no-doc-mention ones print before --given's.
inline void validateLensModifiers( Config& c ) noexcept
{
    // --given reranks the --for lens (and the --pack-task bundle built on it) around confirmed sites; alone it would silently do
    // nothing — refuse loudly. A partitioned bundle has N+1 slices and no one ranking to put the site in front of.
    const bool given = !c.givenSpec.empty();
    refuseWhen( c, given && c.forTask.empty() && !c.packTaskFlag,
                "ripwire: --given modifies --for=TASK or --pack-task=TASK — pass one (e.g. ripwire <dir> --for=\"task\" --given=parseArgs)\n" );
    refuseWhen( c, given && c.givenSpec.find_first_not_of( ", \t" ) == std::string_view::npos,
                "ripwire: --given= names no symbol (only commas or blanks) — pass one (e.g. --given=parseArgs)\n" );
    refuseWhen( c, given && c.packTaskFlag && c.partitionCount > 0,
                "ripwire: --given with --pack-task --partition=N is refused: N+1 slices have no one ranking to put the site in front of\n" );

    // --explain-rank reads back the learned pass of a --for / --pack-task ranking; alone it would print nothing — refuse loudly. Its block
    // is XML, so the flat dialects refuse it too (--json names it through the JSON ride-along table).
    refuseWhen( c, c.explainRank && c.forTask.empty() && c.packTask.empty(),
                "ripwire: --explain-rank explains the ranking of --for=TASK or --pack-task=TASK — pass one (e.g. ripwire <dir> --for=\"task\" --explain-rank)\n" );
    refuseWhen( c, !c.explainRankSpec.empty() && c.explainRankSpec != "all",
                "ripwire: --explain-rank= takes all (every scored row); bare --explain-rank lists the head and the rows that crossed it — got '{}'\n",
                c.explainRankSpec );
    refuseWhen( c, c.explainRank && ( c.columnar || c.candidates ), "ripwire: --explain-rank appends an XML block — not with --format=columnar|candidates\n" );
}

inline void validateConfig( Config& c ) noexcept
{
    if( c.rootPath.empty() && !c.mcp && !c.lsp && !c.scanSkills && c.scanSkillFile.empty() )   // scan / --mcp / --lsp may run without a path
    {
        // #350 layer 1: run from a home or system directory, the missing root is the one thing to say — the usage
        // text would invite `ripwire .`, which from there is exactly the crawl nobody meant (rootguard.h).
        const std::string noRoot = noProjectRootReason( rootGuardCwd() );
        if( noRoot.empty() )
        {
            usage();
        }
        else
        {
            rw::emitTo( stderr, "ripwire: {}\n", noRoot );
        }
        c.ok = false;
    }

    // The remote HTTP transport pins ONE workspace fixed at startup, so --listen
    // needs a root on the command line (stdio --mcp does not — its clients name a path per request).
    if( !c.listen.empty() && c.rootPath.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --listen serves ONE workspace fixed at startup — pass the repo root (e.g. ripwire . --listen=127.0.0.1:8765)\n" );
        c.ok = false;
    }

    validateAgent( c );

    // H10 (capture-audit 2026-09-04): --quality-ack=REASON implies the --quality-delta report it acks. The
    // implication must be set BEFORE the modifier guards below: noticeShapingFlagIgnored reads c.qualityDelta
    // to find the verb a stray --top-k/--max-tokens/--token-budget was passed to, and with the implication
    // set only after it ran, `--quality-ack=why --top-k=1` was the one spelling in the universe that swallowed
    // a knob SILENTLY (shapingflagcheck (F), red at the wave-1 merge). The reason-less refusal stays below.
    if( c.qualityAck && !c.qualityAckReason.empty() )
    {
        c.qualityDelta = true;
    }

    validateModifierGuards( c );   // §P8: the eleven new "(with X)" companion guards, split out above (see its header)

    // --anchor is a negative-result experiment (dropped from --help) — gated behind
    // RIPWIRE_DEV=1 so it stays reachable for continued eval work without advertising it as supported.
    if( c.anchor && !std::getenv( "RIPWIRE_DEV" ) )
    {
        rw::emitRaw( stderr, "ripwire: --anchor is experimental, set RIPWIRE_DEV=1\n" );
        c.ok = false;
    }

    // --anchor only modifies the --for lens rank; alone it would silently do nothing — refuse loudly instead.
    if( c.anchor && c.forTask.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --anchor modifies --for=TASK — pass both (e.g. ripwire <dir> --for=\"task\" --anchor)\n" );
        c.ok = false;
    }

    // --no-route forces plain subtoken+body on --for/--query (routing is the default); alone it does nothing — refuse loudly.
    if( c.noRoute && c.forTask.empty() && c.query.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --no-route modifies --for=TASK or --query=TERMS — pass one (e.g. ripwire <dir> --for=\"task\" --no-route)\n" );
        c.ok = false;
    }

    // --no-verb-route shapes only --for; alone it does nothing — refuse loudly, as --no-route does.
    if( c.noVerbRoute && c.forTask.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --no-verb-route modifies --for=TASK — pass both (e.g. ripwire <dir> --for=\"task\" --no-verb-route)\n" );
        c.ok = false;
    }

    // --adaptive cuts the --for/--query result set at the relevance cliff; alone it does nothing — refuse loudly.
    if( c.adaptive && c.forTask.empty() && c.query.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --adaptive modifies --for=TASK or --query=TERMS — pass one (e.g. ripwire <dir> --for=\"task\" --adaptive)\n" );
        c.ok = false;
    }

    // --cochange-boost is a negative-result experiment (dropped from --help) — same
    // RIPWIRE_DEV=1 gate as --anchor. RIPWIRE_COCHANGE=1 (the separate MCP-facing env activation,
    // main.cpp) is untouched — it is not a --help-advertised flag.
    if( c.cochangeBoost && !std::getenv( "RIPWIRE_DEV" ) )
    {
        rw::emitRaw( stderr, "ripwire: --cochange-boost is experimental, set RIPWIRE_DEV=1\n" );
        c.ok = false;
    }

    // --cochange-boost only augments the --for lens; alone it would silently do nothing — refuse loudly.
    if( c.cochangeBoost && c.forTask.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --cochange-boost modifies --for=TASK — pass both (e.g. ripwire <dir> --for=\"task\" --cochange-boost)\n" );
        c.ok = false;
    }

    // --no-mention-boost only disables a --for lens behavior; alone it would silently do nothing — refuse loudly.
    if( c.noMentionBoost && c.forTask.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --no-mention-boost modifies --for=TASK — pass both (e.g. ripwire <dir> --for=\"task\" --no-mention-boost)\n" );
        c.ok = false;
    }

    // --no-doc-mention only disables a --for lens behavior; alone it would silently do nothing — refuse loudly.
    // (Same shape/scope as --no-mention-boost above, incl. the same --pack-task-only gap: computeLensRanking
    // also honors this flag when reached via --pack-task, but the loud-refuse check only reads --for=TASK —
    // consistent with the pre-existing --no-mention-boost/--cochange-boost validation, not a new gap.)
    if( c.noDocMention && c.forTask.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --no-doc-mention modifies --for=TASK — pass both (e.g. ripwire <dir> --for=\"task\" --no-doc-mention)\n" );
        c.ok = false;
    }

    validateLensModifiers( c );   // --given and --explain-rank: they modify a --for / --pack-task ranking

    // --signatures-only opts out of --for's terminal-by-default bundle (T3); alone it does nothing — refuse loudly.
    if( c.signaturesOnly && c.forTask.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --signatures-only modifies --for=TASK — pass both (e.g. ripwire <dir> --for=\"task\" --signatures-only)\n" );
        c.ok = false;
    }

    // --signatures-only ("no bodies") and --detail=N ("these bodies, explicitly") contradict each other —
    // honoring one silently drops the other's effect with no tell, so the pair is refused loudly instead.
    if( c.signaturesOnly && c.detail > 0 )
    {
        rw::emitRaw( stderr, "ripwire: --signatures-only contradicts --detail=N — pass one (--detail=N is the explicit body knob; --signatures-only means no bodies at all)\n" );
        c.ok = false;
    }

    refuseAutoBodiesMisuse( c );   // the three --auto-bodies guards, out of line (see above validateConfig)

    // L-W (forpage.h): `--for --limit/--offset` is the FILE PAGE, a document of its own with no bundle to shape —
    // every bundle-shaping flag beside it would be accepted-and-ignored, the named failure family this file
    // refuses everywhere else (§H4). Named one at a time, so the remedy is the flag to drop. --top-k,
    // --max-tokens and --token-budget are refused by validateShapingFlagsHonored (the page is a paging member).
    // #294 review (verbs_for.h:3824): --pack-task beside a budgeted window serves the CANDIDATE page,
    // and the candidate page (like the file page) is a fixed <sigs>/<files> shape — bundle-shaping flags
    // would be accepted-and-ignored there too. Both pages refuse them; the message names the page that
    // was selected, so the remedy (drop the flag, or the window) reads correctly.
    const bool forFilePageSelected  = !c.forTask.empty() && c.tokenBudget == 0 && ( c.pageLimit > 0 || c.pageOffset > 0 );
    const bool forCandidateSelected = ( ( !c.forTask.empty() || c.packTaskFlag ) && c.tokenBudget != 0
                                        && ( c.pageLimit > 0 || c.pageOffset > 0 ) );
    if( forFilePageSelected || forCandidateSelected )
    {
        const char* const pageName = forFilePageSelected
            ? "--for --limit/--offset is the file-grain widening page (one <f> row per file, its own <files> document)"
            : "--for/--pack-task --token-budget with --limit/--offset is the budgeted-bundle candidate page (one fixed <sigs> window, its own resumable document)";
        struct PageShapeFlag { const char* name; bool set; };
        const PageShapeFlag shapeFlags[] = {
            { "--json",              c.json },            { "--format=candidates", c.candidates },
            { "--detail=N",          c.detail > 0 },      { "--signatures-only",   c.signaturesOnly },
            { "--auto-bodies",       c.autoBodies },      { "--adaptive",          c.adaptive },
            { "--with-graph",        c.withGraph },       { "--compress",          c.compress },
            { "--pack-top-n=N",      c.packTopN > 0 },    { "--anchor",            c.anchor },
            // ANSWER-GRADE: the grade rides the bundle's callers/definitions blocks; an explicit ON here would be served ungraded
            { "--answer-grade=on",   c.answerGradeSpec == rw::answergrade::kOn },
            { "--lookup-stop=on",    c.lookupStopSpec == rw::lookupstop::kOn },   // S4: the stop page reads that grade
            { "--exploratory-stop=on", c.exploratoryStopSpec == rw::exploratorystop::kOn },   // EXPLORATORY-STOP: no routed impact on this page
        };
        for( const PageShapeFlag& f : shapeFlags )
        {
            if( f.set )
            {
                rw::emitTo( stderr, "ripwire: {} — it has no bundle for {} to shape, so the flag is refused rather than ignored: drop {} for the page, or drop the window for the bundle\n", pageName, f.name, f.name );   // 3 placeholders, 3 args (the #362 review caught a 4th)
                c.ok = false;
            }
        }
    }

    // §P6.4: --owners is ALSO a legal --detail=N companion (restores the full per-file listing instead of
    // the <uniform/> collapse) — stacked as its own `if` rather than folded into the && chain below so this
    // is a pure ADDITION: that chain was edited by unrelated work inside quality-delta's short-horizon-churn
    // window, and appending `&& !c.owners` to it would touch that hot line and misclassify this correct,
    // unrelated addition as thrash. `if( A ) if( B )` short-circuits identically to `if( A && B )` (no dangling
    // else below to worry about) — the line it guards is otherwise completely unmodified.
    if( !c.owners )
    {
        // --detail=N (RESEARCH lever 3) folds full bodies onto the --for lens; alone it does nothing — refuse loudly.
        // The cross-branch verbs (--stray-content/--whereis) reuse it for the SAME meaning — "lift the display cap, show the
        // rows the ranked head elided" — so they join --for as a legal companion rather than growing a second
        // spelling of "show me more". --flags/--flip belongs in that list for the same reason and always did:
        // its handler has read cfg.detail since it shipped (the per-gate site cap), but the guard here never
        // admitted it, so that branch was unreachable and `--flags --detail=N` refused instead of widening.
        if( c.detail > 0 && c.forTask.empty() && !c.strayContent && !c.whereisFlag && !c.docDrift && !c.darkFlags )
        {
            rw::emitRaw( stderr, "ripwire: --detail=N modifies --for=TASK — pass both (e.g. ripwire <dir> --for=\"task\" --detail=3)\n" );
            c.ok = false;
        }
    }

    // --partition=N SPLITS a --pack-task bundle; there is nothing else in the tool it could
    // split, so alone it would silently no-op on the default map. Refuse loudly (mirrors --detail/--adaptive),
    // and bound N in the same breath: 1 is just --pack-task, and past kMaxPartitions=16 an orchestrator is
    // doing something other than a fan-out (the same cap --connect and multi-root use).
    if( c.partitionCount > 0 && !c.packTaskFlag )
    {
        rw::emitRaw( stderr, "ripwire: --partition=N splits a --pack-task bundle — pass both (e.g. ripwire <dir> --pack-task=\"task\" --partition=4)\n" );
        c.ok = false;
    }
    if( c.partitionCount > 0 && ( c.partitionCount < 2 || c.partitionCount > 16 ) )
    {
        rw::emitTo( stderr, "ripwire: --partition={} is out of range — N must be 2..16 (1 is just --pack-task)\n", c.partitionCount );
        c.ok = false;
    }

    validatePlanLanes( c );   // the 6 --plan-lanes/--task/--brief guards, split out above (see its header)

    // --flip=NAME reports the blast radius of ONE gate from the --flags gate table; there is no other verb
    // in the tool that produces one, so alone it would silently no-op on the default map. Refuse loudly
    // (mirrors --detail/--partition), and refuse the BARE flag in the same breath — "which gate?" has no
    // sensible default, and an empty-looking success is the failure mode this verb exists to prevent.
    if( c.flipFlag && !c.darkFlags )
    {
        rw::emitRaw( stderr, "ripwire: --flip=NAME reports one gate from the --flags table — pass both (e.g. ripwire <dir> --flags --flip=CANYON_HARMONY_SFX)\n" );
        c.ok = false;
    }
    if( c.flipFlag && c.flipGate.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --flip needs a gate name (e.g. --flip=CANYON_HARMONY_SFX) — run `ripwire <dir> --flags` to list them\n" );
        c.ok = false;
    }

    // --plan composes --stray-content's sweep with --merge-scout's overlap oracle; there is nothing else in
    // the tool it could compose, so alone it would silently no-op on the default map. Refuse loudly (mirrors
    // --flip/--partition).
    if( c.landingPlan && !c.strayContent )
    {
        rw::emitRaw( stderr, "ripwire: --plan composes with --stray-content's sweep — pass both (e.g. ripwire <dir> --stray-content --plan)\n" );
        c.ok = false;
    }

    // --abi is the cross-branch ABI-BREAK gate: modelling a struct off ANOTHER ref's blob only makes sense
    // alongside the ref sweep that finds those blobs, so alone it would silently no-op on the default map.
    // Refuse loudly (mirrors --flip/--partition/--detail above) rather than let it look like a no-op success.
    if( c.abiFlag && !c.strayContent )
    {
        rw::emitRaw( stderr, "ripwire: --abi reports the cross-branch ABI-break gate over the --stray-content ref sweep — pass both (e.g. ripwire <dir> --stray-content --abi)\n" );
        c.ok = false;
    }

    // --gateability (r26-stamp Task B) composes with --doc-drift's own report — alone it would silently no-op
    // on the default map. Refuse loudly (mirrors --plan/--abi immediately above).
    if( c.gateabilityFlag && !c.docDrift )
    {
        rw::emitRaw( stderr, "ripwire: --gateability reports over --doc-drift's own scan — pass both (e.g. ripwire <dir> --doc-drift --gateability)\n" );
        c.ok = false;
    }

    // --slice-flow (lane/or-arise rung 2) modifies --slice=SYM:VAR only — alone it would silently no-op on
    // the plain map. Refuse loudly (mirrors --gateability/--abi immediately above), and refuse an unknown
    // direction with the closed value set (the --grep-scope= shape). The "needs a seed VAR, not the bare
    // inventory" half lives in runSlice, after the spec split that discovers whether a VAR was given.
    if( !c.sliceFlow.empty() && c.sliceFlow != "back" && c.sliceFlow != "fwd" && c.sliceFlow != "both" )
    {
        rw::emitTo( stderr, "ripwire: --slice-flow={} — unknown direction (supported: back|fwd|both), e.g. --slice-flow=back\n", std::string_view( c.sliceFlow.data(), c.sliceFlow.size() ) );
        c.ok = false;
    }
    if( !c.sliceFlow.empty() && c.sliceSpec.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --slice-flow modifies --slice=SYM:VAR — pass both (e.g. ripwire <dir> --slice=parseArgs:argIndex --slice-flow=back)\n" );
        c.ok = false;
    }
    if( c.sliceDepth != 0 && c.sliceFlow.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --slice-depth bounds the --slice-flow BFS — pass both (e.g. ripwire <dir> --slice=parseArgs:argIndex --slice-flow=fwd --slice-depth=4)\n" );
        c.ok = false;
    }

    // H10 (capture-audit 2026-09-04): bare --quality-ack was the ONE modifier that WRITES when alone — it
    // implied --quality-delta, acked "0 finding(s)" at exit 0 and re-serialised .ripwire_quality_acks, while
    // its own --ack-only refuses bare. The reason-carrying spelling keeps implying the report it acks (the
    // documented form: `--quality-ack="why"` names its own accountability); the reason-less spellings
    // (`--quality-ack`, `--quality-ack=`) need an explicit --quality-delta beside them, like --ack-only and
    // --scope below. The implication is set above validateModifierGuards (not in the parser arm), so the
    // knob notice sees the implied verb.
    if( c.qualityAck && !c.qualityDelta )
    {
        rw::emitRaw( stderr, "ripwire: bare --quality-ack accepts EVERY finding of a --quality-delta report with no reason recorded — pass --quality-delta with it, and say why (e.g. ripwire <dir> --quality-delta --quality-ack=\"why this debt is deliberate\")\n" );
        c.ok = false;
    }

    // --ack-only=SUBSTR narrows WHICH findings --quality-ack accepts; without --quality-ack there is nothing
    // to narrow, so alone it would silently no-op on the plain map — exit 0, print the ordinary default map,
    // stderr empty. That is the exact failure --ack-only exists to prevent: a typo'd narrowing (or a bare
    // invocation the operator believes narrowed something) must never look like a quiet success. Refuse
    // loudly (mirrors --gateability/--abi/--plan immediately above), naming both flags.
    if( !c.qualityAckOnly.empty() && !c.qualityAck )
    {
        rw::emitRaw( stderr, "ripwire: --ack-only=SUBSTR narrows --quality-ack — pass both (e.g. ripwire <dir> --quality-delta --ack-only=contract-change --quality-ack=\"reason\")\n" );
        c.ok = false;
    }

    // P1 — --scope=GLOB partitions --quality-delta's findings by ownership, and NOTHING else in the tool
    // reads it. Alone it would silently no-op on the plain map (exit 0, the ordinary atlas, stderr empty),
    // which on THIS flag is the worst available failure: the caller's belief is "my report is scoped to my
    // subtree", and what they got is scoped to nothing at all. Refuse loudly, naming both flags — the same
    // ruling --ack-only carries immediately above, for the same class of mistake. (The scope's own GRAMMAR
    // is validated in the verb handler, not here: cli.h is a leaf that includes only ingest.h, and the
    // vocabulary belongs to quality.h — the same line --quality-panel=PRESET's refusal draws.)
    if( !c.qualityScope.empty() && !c.qualityDelta )
    {
        rw::emitRaw( stderr, "ripwire: --scope=GLOB partitions --quality-delta by ownership — pass both (e.g. ripwire <dir> --quality-delta --scope=src/quality.h)\n" );
        c.ok = false;
    }

    validateQualityOff( c );

    // qd-memory-degrade — --quality-kinds selects kinds of either --quality-delta form (the working tree since CHECK-DEFAULTS).
    // Beside --quality-ack it would accept a partial report as if it were the whole one; beside --quality-baseline it would pin
    // a floor missing every unnamed kind. Refused by name.
    if( !c.qualityKinds.empty() && ( c.qualityAck || c.qualityBaseline ) )
    {
        rw::emitTo( stderr, "ripwire: --quality-kinds runs a subset of the kinds, and {} needs every kind's rows — drop one of the two\n",
                    c.qualityAck ? "--quality-ack" : "--quality-baseline" );
        c.ok = false;
    }
    else if( !c.qualityKinds.empty() && !c.qualityDelta )
    {
        rw::emitRaw( stderr, "ripwire: --quality-kinds selects the kinds of --quality-delta — pass both (e.g. ripwire <dir> --quality-delta --quality-kinds=defect-shape)\n" );
        c.ok = false;
    }

    // --format=candidates is a flat top-K export of a RANKED set — only --for/--query produce one; alone it
    // would silently no-op on the plain map. Refuse loudly (mirrors --adaptive/--detail).
    if( c.candidates && c.forTask.empty() && c.query.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --format=candidates exports a --for=TASK or --query=TERMS result — pass one (e.g. ripwire <dir> --query=\"terms\" --format=candidates)\n" );
        c.ok = false;
    }


    // r27-emitters T2: --top-k=0 = "payload only, no ranked map". It is meaningful ONLY when some other flag
    // supplies the payload; alone it would emit nothing at all, and on a set-returning verb like --graph-query
    // a 0 would fall into that verb's legacy `topK > 0 ? cap : ALL` arm and dump the whole matched set. Confine
    // it to the four payload verbs and refuse everywhere else, naming the fix.
    //
    // §L10b LOW tail: --recall's OWN help text says --top-k=N "shapes HOW MANY docs are emitted" — a doc
    // count, never the ranked-map rows the generic T2 wording below promises. The generic refusal used to
    // fire on `--recall --top-k=0` too and told the reader "no ranked map, payload only", which is a category
    // error for a verb that never had a ranked map to begin with. Same refusal (0 is still meaningless: it
    // asks to recall zero documents), wording matched to what --top-k actually means on this verb.
    if( c.topK == 0 && !c.recall.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --recall --top-k=0 means \"emit zero documents\" — raise it (--top-k=N) or drop it for the default of 8\n" );
        c.ok = false;
    }
    // C1-b: --in=DIR answers the whole --top-k question in ONE message of its own (validateModifierGuards), so
    // this generic arm stays quiet beside it — two refusals for one mistake is the shape the review named.
    else if( c.topK == 0 && c.inDir.empty() && c.expand.empty() && c.outline.empty() && !c.packSignatures && c.packTopN <= 0 )
    {
        rw::emitRaw( stderr, "ripwire: --top-k=0 means \"no ranked map, payload only\" — pass a payload verb (--expand=SYM / --outline=SYM / --pack-signatures / --pack-top-n=N), or use --top-k=1 for the smallest map\n" );
        c.ok = false;
    }
}

// S5 DIR-DEFAULT (owner 2026-11-30): a run that passed flags and no <dir> maps the current directory, exactly as
// `ripwire . FLAGS` would — 6 of 211 agent sessions opened with `ripwire --defs=X` and paid a refusal plus a second
// call for it. `anyFlag` is argc > 1: with no positional root, every argument was a flag. NOT defaulted, so
// validateConfig answers them as before: bare `ripwire` (the short usage), a typed root, even an empty one (the
// roots list is not empty), the root-free modes (--mcp, --lsp, the skill scans), --listen (a network server pins
// ONE workspace, and that one is named on the command line), and a cwd that is a home or system directory
// (#350 layer 1: never an implicit root, rootguard.h). Gate: test/dirdefaultcheck.sh.
inline void defaultRootToCwd( Config& c, bool anyFlag )
{
    if( !anyFlag || !c.roots.empty() || c.mcp || c.lsp || c.scanSkills || !c.scanSkillFile.empty() || !c.listen.empty() )
    {
        return;
    }
    if( !noProjectRootReason( rootGuardCwd() ).empty() )
    {
        return;
    }
    c.rootPath = ".";
    c.roots.push_back( c.rootPath );
}

// The flag that already reads stdin, which --for=- may not share (nullptr: none) — fortaskinput.h's refusal names it.
inline const char* stdinClaimant( const Config& c ) noexcept
{
    if( c.batchFile == "-" )   { return "--batch=-"; }
    if( c.fromTrace == "-" )   { return "--from-trace=-"; }
    if( c.editPayload == "-" ) { return "--edit-payload=-"; }
    if( c.mcp )                { return "--mcp"; }
    if( c.lsp )                { return "--lsp"; }   // the LSP server reads its frames from stdin
    return nullptr;
}

// --for=@FILE / --for=- / --for=@@TEXT resolved in place (fortaskinput.h). false: refused, the reason already on stderr (exit 1).
inline bool resolveForTaskInput( Config& c )
{
    if( rw::taskinput::resolve( c.forTask, stdinClaimant( c ) ) == rw::taskinput::Outcome::Refused )
    {
        return false;
    }
    if( c.mcp || c.lsp || !c.listen.empty() )
    {
        rw::taskinput::forgetSpelling();   // CLI ONLY: no server request inherits the startup --for=@FILE spelling
    }
    return true;
}

// ── a flag the parser did not take: a valued flag typed bare, else the near miss ─────────────────────
// The hand-written arms in parseArgs that take `--X=VALUE` (the three tables carry their own prefixes). Listed here only
// so a BARE `--X` can be read as `--X=`; test/didyoumeancheck.sh (F1) harvests every `startsWith( a, "--X=" )` arm from
// this file and fails when a bare spelling still says "unknown flag", so an arm missing from this list cannot ship.
inline constexpr std::string_view kHandWrittenValuePrefixes[] =
{
    "--and=", "--color-by=", "--exclude=", "--expand=", "--export=", "--format=", "--grep-in=", "--grep-scope=",
    "--legend-have=", "--legend-seen=", "--limit=", "--max-file-size=", "--max-memory=", "--mcp-legend=", "--not=",
    "--offset=", "--order=", "--outline=", "--pack-budget-bytes=", "--rank-by=", "--token-budget=", "--whereis-listing="
};

// The `--X=` spelling a bare `--X` stands for, "" when `bare` carries a value or names no valued flag. The view returned
// is the table's own string literal (static storage, NUL-terminated), because Config keeps views into argv.
inline std::string_view valuedSpellingOf( std::string_view bare ) noexcept
{
    const auto spells = [ bare ]( std::string_view prefix ) noexcept
    { return prefix.size() == bare.size() + 1 && prefix.back() == '=' && prefix.starts_with( bare ); };
    if( bare.find( '=' ) != std::string_view::npos )
    {
        return {};
    }
    for( const ViewFlag& vf : kViewFlags )
    {
        if( spells( vf.prefix ) ) { return vf.prefix; }
    }
    for( const IntFlag& f : kIntFlags )
    {
        if( spells( f.prefix ) ) { return f.prefix; }
    }
    const auto hand = std::ranges::find_if( kHandWrittenValuePrefixes, spells );
    return hand == std::ranges::end( kHandWrittenValuePrefixes ) ? std::string_view() : *hand;
}

// A valued flag typed BARE (`--callers`, no '=') is that flag with an empty value: the argv slot is re-read once as the
// `--callers=` spelling, so the refusal that spelling already owns answers it ("--callers= is empty — it needs a symbol
// name, e.g. --callers=parseArgs") instead of "unknown flag". A flag that is legitimately bare as well (`--html`, `--dmm`,
// `--quality-ack`) never reaches here: its bare arm matched first. False, with argv untouched, when `argv[i]` is no such
// spelling; true after stepping `i` back so the caller's loop reads the slot again.
inline bool retryBareValuedFlag( char** argv, int& i ) noexcept
{
    const std::string_view valued = valuedSpellingOf( argv[i] );
    if( valued.empty() )
    {
        return false;
    }
    argv[i] = const_cast<char*>( valued.data() );
    --i;
    return true;
}

// ── which flags a near-miss hint may name ────────────────────────────────────────────────────────────────────────────
// A hint is one paste away from running, so it may only name a flag that READS: one that parses the tree, asks git or reads a
// named file, and prints. Every accepted spelling (the three tables, the hand-written valued arms, `--help`, `--help=all`,
// `--version`) is in exactly one of the two lists below, and the static_assert under them fails the build otherwise, so a new
// flag cannot ship until its author says which it is. kActingFlags: the flag writes a file or the tree, runs a command, fetches
// from the network, opens a listener, or turns a safety check off. kSafeFlags (sorted, byte order) is the hint's whole pool.
inline constexpr std::string_view kActingFlags[] =
{
    "--apply", "--replace-symbol-body=", "--insert-before-symbol=", "--insert-after-symbol=", "--edit-payload=",   // edit the tree
    "--edit-target-file=", "--edit-plan=",
    "--baseline", "--baseline-update", "--quality-baseline", "--quality-ack=", "--note-add=",                     // write a file in the tree
    "--html", "--html=", "--export=", "--index-out=", "--pin-census=", "--cache=",                                  // write a named file
    "--run-trace=",                                                                                                 // runs a command line
    "--refetch",                                                                                                    // a fresh network clone
    "--listen=", "--mcp-token=",                                                                                    // a network listener
    "--force", "--no-redact", "--no-post-check", "--allow-dirty", "--allow-remote-edits"                            // a safety check off
};
inline constexpr std::string_view kSafeFlags[] =
{
    "--abi", "--ack-only=", "--adaptive", "--affected=", "--agent=", "--anchor", "--and=", "--answer-grade=", "--arch=", "--around-depth=",
    "--around-fanout=", "--around=", "--at=", "--auto-bodies", "--batch=", "--biggest-first", "--bodies=", "--brief=", "--callees=", "--callers=",
    "--clones", "--cochange", "--cochange-boost", "--cochange-groups", "--cochange-recur=", "--cochange=", "--color-by=", "--comment-coherence",
    "--communities", "--community", "--community=", "--compress", "--connect-radius=", "--connect=", "--context-ratio", "--dead-code",
    "--dead-code=", "--deadline-ms=", "--def-sigs=", "--defs=", "--deps", "--detail=", "--dmm", "--dmm=", "--doc-drift", "--doc-drift=", "--doctor",
    "--dry-run", "--dump-graph", "--edit-check=", "--ensemble", "--eval", "--eval-mined=", "--eval-retrieval", "--eval-skills=", "--eval-stray=",
    "--eval=knownitem", "--exclude=", "--exemplar=", "--exercises", "--exercises=", "--expand=", "--explain-rank", "--explain-rank=",
    "--exploratory-stop=", "--external-surface", "--field-affinity", "--field-affinity=", "--flags", "--flags=", "--flip", "--flip=", "--for=",
    "--format=", "--from-trace=", "--gateability", "--given=", "--graph-query=", "--grep-after=", "--grep-before=", "--grep-context=", "--grep-in=",
    "--grep-scope=", "--grep=", "--handles", "--handoff", "--help", "--help-task=", "--help=all", "--hotspots", "--ignore-tests", "--impact=",
    "--in=", "--include-bots", "--include-builtins", "--json", "--layout", "--layout=", "--legend-have=", "--legend-seen=", "--legend=", "--lego=",
    "--limit=", "--lint", "--lint-catalog", "--lint-ignore=", "--lint-max-per-rule=", "--lint-rules=", "--lint-select=", "--lookup-stop=", "--lsp",
    "--lsp-langmap=", "--map-diff", "--match=", "--max-file-size=", "--max-memory=", "--max-tokens=", "--mcp", "--mcp-legend=", "--mcp-tools=",
    "--mentions=", "--merge-scout=", "--mermaid", "--metrics", "--naming-calibration", "--naming-consistency", "--naming-locals", "--no-cache",
    "--no-doc-mention", "--no-ignore", "--no-inventory", "--no-mention-boost", "--no-prefilter", "--no-route", "--no-stable", "--no-verb-route",
    "--nonlocal-state", "--not=", "--notes", "--offset=", "--order=", "--outline=", "--owners", "--owners=", "--pack-budget-bytes=",
    "--pack-signatures", "--pack-task", "--pack-task=", "--pack-top-n=", "--page-bytes=", "--partition=", "--path=", "--pattern=", "--plan",
    "--plan-lanes", "--plan-lanes=", "--plan-lint=", "--pr-context", "--pr-context=", "--qsubject=", "--quality-delta", "--quality-delta=",
    "--quality-kinds=", "--quality-off=", "--quality-panel", "--quality-panel=", "--query=", "--rank-by=", "--recall=", "--regex=", "--report",
    "--role=", "--rows=", "--run-timeout=", "--safe-delete=", "--sarif", "--scan-skill=", "--scan-skills", "--scan-skills=", "--scip=", "--scope=",
    "--seams", "--sections=", "--show-stale", "--signatures-only", "--since=", "--situ", "--situ=", "--skeleton=", "--skipped", "--slice-depth=",
    "--slice-flow=", "--slice=", "--stray-content", "--stray-content=", "--task=", "--test-gate", "--test-gate=", "--token-budget=", "--top-k=",
    "--tree", "--uses=", "--verify=", "--version", "--whereis", "--whereis-full-text", "--whereis-listing=", "--whereis=", "--with-graph",
    "--with-history", "--with-profile=", "--zoom", "--zoom-levels=", "--zoom="
};

namespace flagclass_detail
{
inline constexpr std::string_view kHelpAndVersion[] = { "--help", "--help=all", "--version" };
// How many times `flag` is listed: kSafeFlags by binary search (sortutil's, the house search), kActingFlags by scan.
// constexpr, not consteval: the lambdas below call it with their own parameter, which GCC 13 (no P2564) rejects for a
// consteval callee. It is still evaluated only at compile time, through the static_assert.
constexpr int timesClassified( std::string_view flag )
{
    return int( rw::sortutil::binarySearch( kSafeFlags, flag ) ) + int( std::ranges::count( kActingFlags, flag ) );
}
// Every accepted spelling is classified exactly once; with the two list sizes adding up to the spellings, no list holds an
// entry that is no flag (or one twice). kSafeFlags is strictly increasing, which the binary search needs.
consteval bool everyFlagClassifiedOnce()
{
    std::size_t spellings = 0;
    const auto  once      = [ &spellings ]( std::string_view flag ) { ++spellings; return timesClassified( flag ) == 1; };
    const bool  sorted    = std::ranges::adjacent_find( kSafeFlags, std::ranges::greater_equal{} ) == std::ranges::end( kSafeFlags );
    const bool  all = std::ranges::all_of( kBoolFlags, [ & ]( const BoolFlag& f ) { return once( f.lit ); } )
                   && std::ranges::all_of( kViewFlags, [ & ]( const ViewFlag& f ) { return once( f.prefix ); } )
                   && std::ranges::all_of( kIntFlags, [ & ]( const IntFlag& f ) { return once( f.prefix ); } )
                   && std::ranges::all_of( kHandWrittenValuePrefixes, once ) && std::ranges::all_of( kHelpAndVersion, once );
    return sorted && all && spellings == std::size( kSafeFlags ) + std::size( kActingFlags );
}
}   // namespace flagclass_detail
static_assert( flagclass_detail::everyFlagClassifiedOnce(),
               "every flag spelling is in exactly one of kSafeFlags (sorted) and kActingFlags: a new flag says whether it only reads" );

// The nearest accepted spelling to an unknown flag, "" when none is close. What is compared is the typed flag up to and
// including its '=' (`--calers=x` is `--calers=`) against kSafeFlags, through the one near-miss suggester (didyoumean.h:
// case-insensitive OSA, then a separator fold and a word swap). A flag typed BARE is compared with each valued spelling's
// bare form too, so `--calers` is one edit from `--callers` and the hint names `--callers=`. The bound: one edit for a name
// under 8 characters, two from 8 up (the name is the spelling without its dashes and value), so a short typo cannot reach an
// unrelated short flag.
inline std::string nearestFlagSpelling( std::string_view typed )
{
    const std::size_t      eq   = typed.find( '=' );
    const bool             bare = eq == std::string_view::npos;
    const std::string_view key  = bare ? typed : typed.substr( 0, eq + 1 );
    const auto nameOf = [ bare ]( std::string_view s ) { return bare && s.ends_with( '=' ) ? s.substr( 0, s.size() - 1 ) : s; };
    const int         maxEdits = helpBareName( key ).size() >= 8 ? 2 : 1;
    const std::string near     = nearestNameByEditDistance( std::span<const std::string_view>( kSafeFlags ), key, maxEdits, nameOf );
    const bool        asListed = near.empty() || rw::sortutil::binarySearch( kSafeFlags, std::string_view( near ) );
    return asListed ? near : near + "=";   // a bare match stands for the valued spelling it was projected from
}

// "unknown flag" — with the near miss when one is close. stderr only; the caller sets the exit.
inline void refuseUnknownFlag( std::string_view typed )
{
    const std::string near = nearestFlagSpelling( typed );
    if( near.empty() )
    {
        rw::emitTo( stderr, "ripwire: unknown flag '{}'\n", typed );
        return;
    }
    rw::emitTo( stderr, "ripwire: unknown flag '{}' — did you mean {}?\n", typed, near );
}

inline Config parseArgs( int argc, char** argv ) noexcept
{
    Config c;
    // --stable/--most-important-last/--no-auto-order are hidden aliases of --order= now —
    // still work, dropped from --help, warn ONCE per run (not once per flag) pointing at the replacement.
    bool orderDeprecWarned = false;
    auto deprecatedOrderFlag = [&]( const char* oldFlag, const char* newValue ) noexcept
    {
        if( orderDeprecWarned )
        {
            return;
        }
        orderDeprecWarned = true;
        rw::emitTo( stderr, "ripwire: {} is deprecated — use --order={} instead\n", oldFlag, newValue );
    };
    // --readability is a hidden alias of --biggest-first now — same shape as the --order= aliases just
    // above: still works, dropped from --help, warns ONCE per run pointing at the replacement. Only stderr
    // carries the notice; --biggest-first and --readability must print byte-identical stdout (readabilitycheck.sh).
    bool readabilityDeprecWarned = false;
    auto deprecatedReadabilityFlag = [&]() noexcept
    {
        if( readabilityDeprecWarned )
        {
            return;
        }
        readabilityDeprecWarned = true;
        rw::emitTo( stderr, "ripwire: --readability is deprecated — use --biggest-first instead\n" );
    };
    for( int i = 1; i < argc; ++i )
    {
        const std::string_view a = argv[i];          // argv strings are NUL-terminated

        // self-doc; first instinct must not error. Bare --help is TIER 1 (one line per row); --help=X
        // is tier 2 — the whole entry for one flag, one section, or `all` for the entire catalog.
        if( a == "--help" || a == "-h" ) { printUsageTier( stdout, HelpTier::Concise, {} ); std::exit( 0 ); }
        if( a.starts_with( "--help=" ) ) { serveHelpSelector( a.substr( 7 ) ); }   // never returns

        // --version — one line, exit 0. Version + compiler come from the SAME generated
        // version.h --help's "determinism" line points at (single source: project(ripwire VERSION ...)
        // in CMakeLists.txt), so this can never drift from the CMake version test/versioncheck.sh checks.
        if( a == "--version" || a == "-v" )
        {
            // §L10b LOW tail: this sha is the commit the BINARY was compiled from, the same fact
            // --doctor's own built_from= names (verbs_doctor.h; byte-identical, test/doctorcheck.sh arm
            // H) — labelled the same way here rather than left as a bare "git <sha>" a reader could
            // mistake for the tree's current HEAD (that is --doctor's separate at=, which moves the
            // moment you commit without rebuilding; this one does not, until the next build).
            // emit= names the formatted-output path this binary compiled in (infra/emit.h; test/versioncheck.sh
            // #6, and asserted per CI leg). It precedes built_from= on purpose: test/doctorcheck.sh arm (H)
            // reads built_from= as everything up to the closing paren, so the sha stays the LAST token.
            // The version token is the LABEL (cmake/version_stamp.cmake): a build off the tag says -dev, so a build of main is
            // never mistaken for the release it follows; MCP/LSP serverInfo, --html and --doctor print the same one.
            // rows= (FMT2, owner ruling 153) names the form of a --for answer's <sigs>/<tail> rows this binary serves by default in
            // THIS environment (lines; elements under RIPWIRE_NO_ROWLINES), so an experiment records it without an answer byte.
            // act= (BR1, foractline.h) names whether a --for page carries its act line in THIS environment (off under RIPWIRE_NO_ACTLINE).
            // act= sits BEFORE rows=: test/rowlinescheck.sh (R4) reads ", rows=lines, built_from=" as one run.
            // qsites= (θ11, forqsitesswitch.h) names whether page 1 of a --for answer carries the question-sites block in THIS
            // environment: on by default, off under RIPWIRE_THETA11=0 (test/forqsitescheck.sh (V)).
            // tiny= (THETA6, fortinyshapeswitch.h) names whether a --for answer may take the tiny named-location shape in THIS
            // environment: on by default, off under RIPWIRE_TINY_SHAPE=0.
            // pagebudget= (SIZE-PAGE, forpagebudgetswitch.h) names whether a --for page 1 is cut to its page budget in THIS environment.
            // classbudget= (CLASS-BUDGET, forpagebudgetswitch.h) names whether page 1 is capped by its question's class in THIS environment.
            // grammars+= (lang.h kOptionalGrammarsVersionToken) names the opt-in grammars this binary compiled in, and is absent from
            // a default build's line.
            rw::emitTo( stdout, "ripwire {} ({}, {} {}, emit={}, qsites={}, tiny={}, pagebudget={}, classbudget={}{}, act={}, rows={}, built_from={})\n", kRipwireVersionLabel,
                        kRipwireBuildType, kRipwireCompilerId, kRipwireCompilerVer, rw::kEmitterName, rw::qsites::defaultQsitesName(),
                        rw::tinyshape::defaultTinyName(), rw::pagebudget::defaultPageBudgetName(), rw::pagebudget::defaultClassBudgetName(),
                        rw::kOptionalGrammarsVersionToken, rw::actline::defaultActName(),
                        rw::rowlines::defaultRowsName(), kRipwireGitStamp );
            std::exit( 0 );
        }

        if( startsWith( a, "--" ) )
        {
            // ── the table scan (kBoolFlags / kViewFlags / kIntFlags) ───────────────────────────────
            // 132 of the 149 `--` arms are exactly "set one member" (plus, for kViewFlags/kIntFlags rows, a
            // companion bool or two) and live in the tables above. They are
            // matched here, in declaration order, before the hand-written arms below; a hit `continue`s to
            // the next argv element so the chain underneath is reached only by the arms a table cannot hold.
            bool isTableFlag = false;
            for( const BoolFlag& bf : kBoolFlags )
            {
                if( a == bf.lit )                  { c.*bf.member = true;                        isTableFlag = true;  break; }
            }
            if( !isTableFlag )
            {
                const ViewFlagMatch vm = applyViewFlag( a, c );          // §A9 V1-4: also owns the empty-value refusal
                if( vm == ViewFlagMatch::Refused ) { c.ok = false;  return c; }
                isTableFlag = ( vm == ViewFlagMatch::Assigned );
            }
            if( !isTableFlag )
            {
                const IntFlagMatch im = applyIntFlag( a, c );            // §B8.2: owns the bad-value refusal for `--x=N`
                if( im == IntFlagMatch::Refused )  { c.ok = false;  return c; }
                isTableFlag = ( im == IntFlagMatch::Assigned );
            }
            if( isTableFlag )
            {
                continue;
            }

            if( startsWith( a, "--order=" ) )
            {
                const std::string_view v = a.substr( 8 );
                if( v == "stable" )
                {
                    c.stable = true;
                }
                else if( v == "important-last" )
                {
                    c.mostImportantLast = true;
                }
                else if( v == "important-first" )
                {
                    c.noAutoOrder = true;
                }
                else
                {
                    rw::emitTo( stderr, "ripwire: --order: unknown value '{}' (supported: stable|important-first|important-last)\n", std::string_view( v.data(), v.size() ) );
                    c.ok = false;
                    return c;
                }
            }
            else if( a == "--most-important-last" )       { deprecatedOrderFlag( "--most-important-last", "important-last" );  c.mostImportantLast = true; }
            else if( a == "--stable" )                    { deprecatedOrderFlag( "--stable", "stable" );                       c.stable            = true; }
            else if( a == "--no-auto-order" )             { deprecatedOrderFlag( "--no-auto-order", "important-first" );       c.noAutoOrder       = true; }
            else if( a == "--readability" )               { deprecatedReadabilityFlag();                                       c.readability       = true; }
            // §B8.2 verifier finding N4 (W2FIX-CLI): reuses parseByteSize's N[K|M|G] grammar (K is the
            // practical case; M/G come free) — a std::size_t BYTE COUNT, so this stays hand-written for the
            // same reason as --pack-budget-bytes (an `int Config::*` table row would narrow the accepted
            // range). Only the REFUSAL sentence moves onto the shared dialect; the accept side is untouched.
            else if( startsWith( a, "--token-budget=" ) )
            { if( !parseByteSize( a.data() + 15, c.tokenBudget ) )
              { refuseFlagValue( "--token-budget", "a positive token count, plain or with a K/M/G suffix", a.data() + 15, "--token-budget=16000" );  c.ok = false; return c; } }
            else if( startsWith( a, "--limit=" ) )
            { if( !refusePageValue( "--limit", a.data() + 8, /*isZeroAllowed=*/false, c.pageLimit ) ) { c.ok = false; return c; } }
            else if( startsWith( a, "--offset=" ) )
            { if( !refusePageValue( "--offset", a.data() + 9, /*isZeroAllowed=*/true, c.pageOffset ) ) { c.ok = false; return c; } }
            // §B8.2: --pack-budget-bytes stays hand-written where its nine numeric siblings moved into
            // kIntFlags — its member is a u64 BYTE COUNT, and an `int Config::*` table row could only hold
            // it by narrowing the accepted range (a --pack-budget-bytes=5000000000 that parses today would
            // start refusing). It shares the refusal, which is the half that had drifted.
            else if( startsWith( a, "--pack-budget-bytes=" ) )
            {
                if( !parsePosU64( a.data() + 20, c.packBudgetBytes ) )
                { refuseFlagValue( "--pack-budget-bytes", "a positive integer", a.data() + 20, "--pack-budget-bytes=32768" );  c.ok = false;  return c; }
                c.packBudgetExplicit = true;
                rw::emitRaw( stderr, "ripwire: --pack-budget-bytes is deprecated — use --pack-task/--detail instead (unchanged behavior for now)\n" );
            }
            // §B8.2 verifier finding N4 (W2FIX-CLI): same std::size_t-byte-count reasoning as --token-budget
            // above — stays hand-written, refusal only routed onto the shared sentence.
            else if( startsWith( a, "--max-file-size=" ) )
            { if( !parseByteSize( a.data() + 16, c.maxFileBytes ) )
              { refuseFlagValue( "--max-file-size", "a positive byte size, plain or with a K/M/G suffix", a.data() + 16, "--max-file-size=10MB" );  c.ok = false; return c; } }
            else if( startsWith( a, "--max-memory=" ) )   // #350: same std::size_t byte-count reasoning; the floor is the guard's
            { if( !parseMemoryLimit( a.data() + 13, c.maxMemoryBytes ) )
              { refuseFlagValue( "--max-memory", "a byte size of at least 64M, plain or with a K/M/G suffix", a.data() + 13, "--max-memory=8G" );  c.ok = false; return c; } }
            else if( startsWith( a, "--exclude=" ) )
            {
                // M6: the one hand-written value arm that accepted an empty value silently — `--exclude=$X`
                // with an unset $X excluded nothing and said nothing. Same refusal as its table siblings.
                if( a.size() == 10 )
                { refuseEmptyValue( "--exclude=", "a path substring to drop from the crawl", "--exclude=vendor/" );  c.ok = false; return c; }
                // Windows intake (D3 fix round): hand-written, so it does not ride applyViewFlag's kViewFlags loop —
                // called explicitly, same as every kPathValuePrefixes row. POSIX: normalizePathValueAtIntake is empty.
                normalizePathValueAtIntake( "--exclude=", a.substr( 10 ) );
                c.excludes.push_back( std::string( a.substr( 10 ) ) );
                // r27-emitters T5: a BAD VALUE is not an unknown FLAG. `--rank-by=bogus` used to fall through the
                // exact-match chain to the generic "unknown flag" arm, which told the agent the flag itself does not
                // exist — a fabrication the agent then believes. `--order=`/`--export=` already name the value and
                // list the supported set; these two now do the same.
            }
            // G3: repeatable, so a kViewFlags row (one member per flag) cannot hold it — same shape as
            // --exclude= above. An empty value is refused here rather than silently pushing "" (a term that
            // is a substring of everything would make --and= vacuous and --not= reject every hit).
            else if( startsWith( a, "--and=" ) )
            {
                if( a.size() == 6 )
                { refuseEmptyValue( "--and=", "a literal string that must ALSO be present", "--and='mcp'" );  c.ok = false; return c; }
                c.grepAnd.push_back( a.substr( 6 ) );
            }
            else if( startsWith( a, "--not=" ) )
            {
                if( a.size() == 6 )
                { refuseEmptyValue( "--not=", "a literal string that must be ABSENT", "--not='deprecated'" );  c.ok = false; return c; }
                c.grepNot.push_back( a.substr( 6 ) );
            }
            else if( startsWith( a, "--grep-scope=" ) )
            {
                const std::string_view v = a.substr( 13 );
                if( v != "line" && v != "file" )
                {
                    rw::emitTo( stderr, "ripwire: --grep-scope={} — unknown value (supported: line|file), e.g. --grep-scope=file\n", std::string_view( v.data(), v.size() ) );
                    c.ok = false; return c;
                }
                c.grepScope = v;
            }
            else if( startsWith( a, "--mcp-legend=" ) )
            {
                // A closed value set, refused on an unknown value (the --whereis-listing= rule just below).
                const std::string_view v = a.substr( 13 );
                if( v != "session" && v != "inline" )
                {
                    rw::emitTo( stderr, "ripwire: --mcp-legend={} — unknown value (supported: session|inline), e.g. --mcp-legend=inline\n", std::string_view( v.data(), v.size() ) );
                    c.ok = false; return c;
                }
                c.mcpLegend = v;
            }
            else if( startsWith( a, "--legend-seen=" ) )
            {
                c.legendSeen      = a.substr( 14 );
                c.legendSeenGiven = true;
            }
            else if( startsWith( a, "--legend-have=" ) )
            {
                c.legendHave     = a.substr( 14 );
                c.legendHaveSeen = true;
            }
            else if( startsWith( a, "--whereis-listing=" ) )
            {
                // A closed value set, refused on an unknown value (the --grep-in= rule): a typo must not quietly read
                // as the default listing and hide the rows the caller asked for.
                const std::string_view v = a.substr( 18 );
                if( v != "defs" && v != "refs" && v != "all" )
                {
                    rw::emitTo( stderr, "ripwire: --whereis-listing={} — unknown value (supported: defs|refs|all), e.g. --whereis-listing=all\n", std::string_view( v.data(), v.size() ) );
                    c.ok = false; return c;
                }
                c.whereisListing = v;
            }
            else if( startsWith( a, "--grep-in=" ) )
            {
                // R-H span tiers. Same shape as --grep-scope= above (closed value set, refuse an unknown
                // value rather than silently defaulting) — a typo here would otherwise read as "code" and
                // quietly suppress the very rows the user asked to see.
                const std::string_view v = a.substr( 10 );
                if( v != "code" && v != "any" )
                {
                    rw::emitTo( stderr, "ripwire: --grep-in={} — unknown value (supported: code|any), e.g. --grep-in=any\n", std::string_view( v.data(), v.size() ) );
                    c.ok = false; return c;
                }
                c.grepIn = v;
            }
            else if( startsWith( a, "--rank-by=" ) )
            {
                const std::string_view v = a.substr( 10 );
                if( v == "pagerank" )
                {
                    c.rankBy = RankBy::PageRank;
                }
                else if( v == "authority" )
                {
                    c.rankBy = RankBy::Authority;
                }
                else if( v == "hub" )
                {
                    c.rankBy = RankBy::Hub;
                }
                else if( v == "rrf" )
                {
                    c.rankBy = RankBy::Rrf;
                }
                else if( v == "churn" )
                {
                    c.rankBy = RankBy::Churn;
                }
                else if( v == "churn-decay" )
                {
                    c.rankBy = RankBy::ChurnDecay;   // P0-4: the same prior, with each commit weighted 0.5^(age/90d)
                }
                else
                {
                    rw::emitTo( stderr, "ripwire: --rank-by: unknown value '{}' (supported: pagerank|authority|hub|rrf|churn|churn-decay)\n", std::string_view( v.data(), v.size() ) );
                    c.ok = false;
                    return c;
                }
            }
            else if( startsWith( a, "--color-by=" ) )
            {
                const std::string_view v = a.substr( 11 );
                if( v == "lang" )
                {
                    c.colorBy = ColorBy::Lang;         // explicit lang still requires --html (the modifier guard below)
                }
                else if( v == "community" )
                {
                    c.colorBy = ColorBy::Community;
                }
                else if( v == "cx" )
                {
                    c.colorBy = ColorBy::Cx;
                }
                else if( v == "churn" )
                {
                    c.colorBy = ColorBy::Churn;
                }
                else if( v == "tested" )
                {
                    c.colorBy = ColorBy::Tested;
                }
                else
                {
                    // An empty value lands here too, on purpose: `--color-by=` is a bad VALUE, not an unknown
                    // FLAG, and the refusal must say which (r27-emitters T5).
                    rw::emitTo( stderr, "ripwire: --color-by: unknown value '{}' (supported: lang|community|cx|churn|tested)\n", std::string_view( v.data(), v.size() ) );
                    c.ok = false;
                    return c;
                }
                // Set ONCE, past the refusal's early return: a mode added above cannot forget it, which is
                // exactly the way the --html-required guard would go silently dark.
                c.colorByExplicit = true;
            }
            else if( startsWith( a, "--format=" ) )
            {
                const std::string_view v = a.substr( 9 );
                if( v == "columnar" )
                {
                    c.columnar = true;
                }
                else if( v == "rows" )
                {
                    c.columnar = true; // alias
                }
                else if( v == "xml" )
                {
                    c.columnar = false; // explicit default (byte-identical)
                }
                else if( v == "candidates" )
                {
                    c.candidates = true; // R6: flat top-K export for external rerankers
                }
                else if( v == "lines" )
                {
                    c.formatLines = true; // FORMAT-LINES: one line per result, a pass over the finished page (lineform.h)
                }
                else
                {
                    rw::emitTo( stderr, "ripwire: --format: unknown value '{}' (supported: xml|columnar|rows|candidates|lines)\n", std::string_view( v.data(), v.size() ) );
                    c.ok = false;
                    return c;
                }
            }
            // §A9 V1-4 / §B5: --expand and --outline stay hand-written because they SPLIT A COMMA LIST into a
            // vector<string> — the one shape kViewFlags cannot hold (--regex= moved into it once the table
            // grew an isSetFlag column). Both call the SAME refuseEmptyValue rather than growing a second
            // dialect of it. --outline= was the FOURTH §B5 arm: it had the split and not the refusal, so
            // `--outline=` emitted the whole default map at exit 0 while its identical sibling --expand=
            // refused, eleven lines up.
            else if( a == "--route" )                         { /* routing is now the DEFAULT — accept for back-compat, no-op */ }
            else if( startsWith( a, "--expand=" ) )
            {
                const std::string_view v = a.substr( 9 );
                if( v.empty() ) { refuseEmptyValue( "--expand=", "one or more symbol names, comma-separated", "--expand=parseArgs" );  c.ok = false;  return c; }
                for( std::size_t start = 0; start < v.size(); )
                {
                    std::size_t comma = v.find( ',', start );
                    if( comma == std::string_view::npos )
                    {
                        comma = v.size();
                    }
                    if( comma > start )
                    {
                        c.expand.push_back( std::string( v.substr( start, comma - start ) ) );
                    }
                    start = comma + 1;
                }
            }
            else if( startsWith( a, "--outline=" ) )
            {
                const std::string_view v = a.substr( 10 );
                if( v.empty() ) { refuseEmptyValue( "--outline=", "one or more symbol names, comma-separated", "--outline=parseArgs" );  c.ok = false;  return c; }
                for( std::size_t start = 0; start < v.size(); )
                {
                    std::size_t comma = v.find( ',', start );
                    if( comma == std::string_view::npos )
                    {
                        comma = v.size();
                    }
                    if( comma > start )
                    {
                        c.outline.push_back( std::string( v.substr( start, comma - start ) ) );
                    }
                    start = comma + 1;
                }
            }
            // H10 (capture-audit 2026-09-04): the bare, reason-less spelling no longer IMPLIES --quality-delta —
            // it used to, and so alone it acked "0 finding(s)" at exit 0 and rewrote the ledger. validateConfig
            // refuses it without an explicit --quality-delta; --quality-ack=REASON (the kViewFlags row) still
            // implies the report it acks.
            else if( a == "--quality-ack" )                    { c.qualityAck = true; }
            else if( startsWith( a, "--export=" ) )
            {
                // --export=cc.json  or  --export=cc.json:FILE  (mirror --html's FILE-or-stdout convention).
                std::string_view v = a.substr( 9 );
                std::string_view fmt = v;  std::string_view file;
                if( const std::size_t colon = v.find( ':' ); colon != std::string_view::npos )
                { fmt = v.substr( 0, colon ); file = v.substr( colon + 1 ); }
                if( fmt == "cc.json" || fmt == "ccjson" ) { c.exportCcJson = true; c.exportFile = file; }
                else { rw::emitTo( stderr, "ripwire: --export: unknown format '{}' (supported: cc.json)\n", std::string_view( fmt.data(), fmt.size() ) ); c.ok = false; return c; }
            }
            else if( !retryBareValuedFlag( argv, i ) ) { refuseUnknownFlag( a ); c.ok = false; return c; }   // --callers is --callers=, else the near miss
        }
        else
        {
            // every non-flag positional is a crawl root: one = today's behavior
            // verbatim; 2..kMaxWorkspaceRoots = a multi-root workspace merged into ONE graph.
            if( c.roots.size() >= kMaxWorkspaceRoots )
            {
                rw::emitTo( stderr, "ripwire: too many roots (max {}): '{}'\n", kMaxWorkspaceRoots, std::string_view( a.data(), a.size() ) );
                c.ok = false;  return c;
            }
            os::normalize_path_arg( const_cast<char*>( a.data() ) );   // intake: a root takes the program's path spelling once
            if( c.rootPath.empty() )
            {
                c.rootPath = a; // roots[0] alias (A1)
            }
            c.roots.push_back( a );
        }
    }

    // P2-C: MCP callers benefit most from a stable, KV-cache-friendly prefix and shouldn't have to remember
    // the flag — so --mcp turns --stable ON by default, opt out with --no-stable. This is a DEFAULT, not a
    // validation: it must stay on THIS side of the validateConfig boundary (see that function's header).
    if( c.mcp && !c.noStable )
    {
        c.stable = true;
    }

    // --for=@FILE / --for=- / --for=@@TEXT (fortaskinput.h): the task read whole, once, before any verb borrows it
    if( !resolveForTaskInput( c ) )
    {
        c.ok = false;
        return c;
    }

    defaultRootToCwd( c, argc > 1 );
    validateConfig( c );
    return c;
}

}   // namespace rw
