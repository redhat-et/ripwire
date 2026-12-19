# ripwire — every verb, run for real

- **Date:** 2026-12-08 (regenerated capture; supersedes any older `docs/captures/COMMANDS_showcase_*.md`)
- **Lives in `docs/captures/`** — a directory the crawl/retrieval lenses SKIP (`kCrawlSkipDirs`, src/ingest.h): a generated doc that quotes every verb's output out-scores the source for any query about the tool and was measured at 77% of `--recall` on this repo when it sat at the root. `test/argvdiffcheck.sh` harvests its `## `-heading command lines as differential vectors — keep that format.
- **Version:** `ripwire 0.7.1-dev.117+g2d6423b14 (dev, AppleClang 21.0.0.21000101, emit=std::print, qsites=on, tiny=on, pagebudget=on, classbudget=on, act=on, rows=lines, built_from=2d6423b14)`
- **Repo:** the ripwire repo @ `2d6423b14` — **CLEAN — `git status --porcelain` is empty**. The diff-aware verbs (`--situ`/`--test-gate`/`--quality-delta`/`--pr-context`/`--map-diff`/`--edit-check`) answer a question about the WORKING TREE, so that condition is part of their answer and every one of their captions below states which tree it recorded against. A clean tree is the honest default for a showcase, so they appear TWICE: once here on the clean tree (their empty/exit-0 shape) and once in the final section against a throwaway `git clone --local` sandbox carrying one deliberate regression, so their real gating shapes are visible without writing a byte into the read-only repo.
- **Corpus:** the ripwire repo itself (dogfood), via `./build/ripwire`
- **Sandbox diff** (the last section only): `.ripwire_notes        |  2 ++
 .ripwire_quality_acks |  1 +
 src/infra/sortutil.h  | 31 ++++++++++++++++++++++++++++---
 3 files changed, 31 insertions(+), 3 deletions(-)` — one preexisting function made deeply nested, one function's arity changed 1 -> 2, one copy-paste duplicate helper, one new 8-parameter public function.

**How to read the blocks:** ripwire's real XML output is minified — often ONE long line. For scanability, long minified lines are displayed re-wrapped with a line break at every tag seam (`><`). Header COMMENT lines (the legends) always appear in full — they are exempt from the per-line cut; any OTHER display line over 300 bytes is cut with a `… [line truncated: N more bytes]` marker, which can hit a long root element or row. `--plan-lanes` emits JSON and is re-wrapped at object seams the same way. Long outputs are cut to their first ~30 display lines with a `… [N more display lines; full output is M bytes]` marker giving the true size; an answer that ENDS in its legend (the answer-first `--for` document) keeps those trailing comment lines after the marker, and N counts only the lines between. One block (`--in=DIR`) keeps a trailing ELEMENT the same way — its caption's whole subject, the scoped `<recent scope=>` page, is the last thing the tool prints — so there the elided lines are the MIDDLE of the preceding global block and the marker counts exactly those; its caption says so when it happens. Exit codes are recorded when non-zero; wall time when >1s.

**Not run (and why):** `ripwire <git-url>` (network clone), `--legend-have` (a per-CALLER handshake — the caller names the legend dictionary version it already holds — so a one-shot capture has nothing to hold and nothing to show; gated by `test/legendhavecheck.sh`), `--listen` / `--mcp-token` / `--allow-remote-edits` (the HTTP-server posture; `--mcp` itself IS captured in its own section as a one-shot stdio JSON-RPC exchange, and `wrap claude` shows the wiring), `--arch --baseline[-update]` (state writer against the read-only repo — `--note-add` / `--quality-baseline` / `--quality-ack` / the three edit verbs / `--edit-plan` ARE shown, inside the throwaway sandbox clone; `--index-out` / `--pin-census` write to scratch), `--eval-mined` (needs a `minedpair.jsonl` artifact from `bench/mine_traces.py`; none present in the tree), `--refetch` (git-url only), `--lsp` / `--lsp-langmap` (the editor transport and its language-map config — their one-shot dialogues, including every map and hint arm, are gated by `test/lspcheck.sh`, not by showcase blocks), `--max-memory` (the memory guard is silent on this repo by construction; its stops are gated by `test/memguardcheck.sh`), `--qsubject` (the report-only `subject=` switch on `--for`, on by default; its ON/OFF, kill-switch and refusal arms are gated by `test/questionsubjectcheck.sh`, not by showcase blocks), `--skeleton` (the whole-repo orient page of `--for`, on by default; its ON/OFF, kill-switch, ceiling and refusal arms are gated by `test/orientskeletoncheck.sh`, not by showcase blocks), `--quality-off` (the super-linear kind's kill switch, `--quality-off=super-linear[:<lang>]` or `RIPWIRE_QUALITY_OFF`; its OFF arms are gated by `test/loopcheck.sh`, not by showcase blocks), `--force` (wrap-only modifier), `--deadline-ms` (a timing modifier on `--help-task`: a warm index prints exactly the `--help-task` blocks shown only when it finishes within the deadline (a warm run past it abstains as well), and the cold abstention depends on wall-clock timing; gated by `test/helptaskdeadlinecheck.sh`), `--scan-skills` bare form (would sweep `~/.claude/skills`; the explicit-DIR form is shown instead), `--help` (231 lines — read it from the binary).


---

# understand a codebase cold

## `./build/ripwire .`

*The default ranked symbol map — start here when landing cold in a repo.*

**wall time: 8.94s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. window: has_more= (capped=1 cut). est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. overloads=N: N same-name defs merged in this row; shown= counts each. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. <c x=N>: N same-named via=name rows merged; callees=FILE:SYM lists all. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. next=: the one pasteable follow-up. -->
<!-- t=alias|functype-in-C++-and-.h:alias=using-X=Y(also-templated-or-class-scope)or-namespace-L=lib(defs=X-prints-its-written-target-as-to=),functype=a-typedef-of-a-function-or-function-pointer-type(typedef-void(*F)(int));other-typedefs-read-t=struct -->
<!-- stem="1": the class/struct/interface a file is named for (2+ name words, all in the file name), added after the file's top-K rows because the rank cut left it out (no kept row dropped; counted in shown=) -->
<!-- files=5324 symbols=53440 edges=55370 shown=202 est_tokens=10322 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<!-- map page= pages=: this map is served in pages, cut between its rows (file groups; inside the inventory, its ls rows); has_more="1": next= (page_next= when the root already carries a next=) serves the next page of the same map; withheld_bytes=: the whole map's bytes this page does not carry -->
<r schema="ripwire.map/v1" root="." est_tokens="7821" pr_iters="38" page="1" pages="2" withheld_bytes="7520" has_more="1" next="--page-bytes=24000:2">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
<s t="fn" n="afterLast" sc="namesplit" k="0.0007">
<c n="EXPECTS"/>
</s>
<s t="fn" n="anyField" sc="namesplit" k="0.0002">
<c n="EXPECTS"/>
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
<s t="macro" n="RW_ASSUME_" overloads="2" k="0.0017">
<c n="RW_CHECK_"/>
</s>
<s t="macro" n="RW_CHECK_" k="0.0016">
<c n="handleAssert" via="name"/>
… [662 more display lines; full output is 19404 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --top-k=5`

*Same map, capped to the 5 highest-ranked symbols.*

**wall time: 4.26s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=5324 symbols=53440 edges=55370 shown=5 est_tokens=4678 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="4678" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw" k="0.0019">
</s>
</f>
<f p="src/infra/sortutil.h" layer="infra">
<s t="fn" n="runPartition" sc="search_detail" k="0.0019">
<c n="partitionPointBranchless"/>
<c n="partitionPointBisect"/>
</s>
</f>
<inv listed="5" unlisted="5319">
<entry p="scripts/changelog_assemble.py" n="main">
<c n="repoRoot"/>
… [98 more display lines; full output is 11620 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --top-k=5 --no-inventory`

*The same capped map without its inventory tier: --top-k=5 leaves files out, so the default map appends <inv listed= unlisted=> (program entries, and the files the ranked rows left out) after its rows; --no-inventory drops that tier, and the ranked rows are the same.*

**wall time: 5.56s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=5324 symbols=53440 edges=55370 shown=5 est_tokens=1048 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="1048" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw" k="0.0019">
</s>
</f>
<f p="src/infra/sortutil.h" layer="infra">
<s t="fn" n="runPartition" sc="search_detail" k="0.0019">
<c n="partitionPointBranchless"/>
<c n="partitionPointBisect"/>
</s>
</f>
</r>
`````

## `./build/ripwire . --top-k=0 --expand=rankGraphTeleport`

*NEW since the last capture: --top-k=0 means PAYLOAD-ONLY — no ranked map rides along with the body you asked for.*

**wall time: 4.04s**

`````
<ctx schema="ripwire.expand/v1" root="." est_tokens="1223">
<!-- ripwire expand schema=ripwire.expand/v1: full bodies: <bodies shown= total= capped=> of <b t= l= p= n= sibs= sibs_total= sibs_capped= inc=>; <calls>
<c n= l= p=> resolved callees (p= when not the b's file). window: shown= total= capped= (capped=1 cut). sibs_capped=/inc_capped=: 1 = cut. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. inc_total=N: the file's true include/import count; inc= lists the first 2 … [line truncated: 303 more bytes on this line]
<bodies shown="1" total="1" capped="0">
<b t="fn" l="12538" p="src/graph.h" n="rankGraphTeleport" sibs="&lt;file-scope&gt;,DeclinedSiteKind,kNoDeclinedList,ProvenSite,operator&lt;=&gt;,provenSiteCountsFor,Graph,localityKeyAt,ImplementorRow,implementorClosure,LegoClosure,LegoClosureWalk,LegoClosureWalk,take,boundOf,add,expand,legoImplement … [line truncated: 1643 more bytes on this line]
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )
{
    PROFILE_SCOPE_DESCRIBE( "rankGraph: PageRank (power iteration)" );
    const std::vector<float> pw = biasPrior( g, p );
    const std::size_t N = pw.size();
    std::vector<double> teleport( pw.begin(), pw.end() );
    std::vector<double> rankDouble( N, 0.0 );
    PageRankRun         run{};   // an N == 0 graph never enters the kernel: { 0, converged } — see PageRankRun
    if( N )
    {
        double teleportMass = 0.0;
        for( const double value : teleport )
        {
            teleportMass += value;
        }
        if( teleportMass > 0.0 )
        {
            const double inverseMass = 1.0 / teleportMass;
            for( double& value : teleport )
            {
                value *= inverseMass;
            }
        }
        run = pageRankDouble( g.inEdges, g.wOutDeg, teleport, rankDouble, PageRankConfig{ .alpha = double( alpha ) } );
    }
… [13 more display lines; full output is 4684 bytes on 29 raw line(s)]
`````

## `./build/ripwire . --top-k=0`

*--top-k=0 with NO payload verb asked for — REFUSES (exit 1) naming the payload verbs, never an empty map.*

**exit code: 1** — **wall time: 1.03s**

`````
(empty)
`````

stderr:

`````
ripwire: --top-k=0 means "no ranked map, payload only" — pass a payload verb (--expand=SYM / --outline=SYM / --pack-signatures / --pack-top-n=N), or use --top-k=1 for the smallest map
`````

## `./build/ripwire . --max-tokens=1500`

*SHAPE the map to fit ~1500 tokens (binary-search top-K).*

**wall time: 4.48s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). over_ceiling=1: budget not met. root=: p= relative to it. pr_iters=N: PageRank iterations. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. max_tokens=/fit_bytes=: tokens asked/the byte cap applied. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. -->
<!-- files=5324 symbols=53440 edges=55370 shown=1 est_tokens=809 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 max_tokens=1500 fit_bytes=3186 over_ceiling=1 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="809" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
</r>
`````

## `./build/ripwire . --token-budget=100`

*GATE form: exit 3 if the map's own est_tokens exceeds the budget (over-budget failure shape).*

**exit code: 3** — **wall time: 5.06s**

`````
<!-- ripwire map schema=ripwire.map/v1: the ranked map WITHHELD whole, no rows: withheld=1 marks this record, withheld_est_tokens= the map's price, over budget= (the token budget asked); rerun with a larger token budget, or max-tokens to shape a map that fits. -->
<r schema="ripwire.map/v1" withheld_est_tokens="10961" budget="100" withheld="1"/>
`````

stderr:

`````
ripwire: --token-budget exceeded: withheld_est_tokens=10961 > budget=100
`````

## `./build/ripwire . --for="incremental cache invalidation when a file content hash changes"`

*The task lens: ranked signatures + quality metrics framed for the task.*

**wall time: 14.31s**

`````
<ctx task="incremental cache invalidation when a file content hash changes" route="subtoken+body" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="4" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="10000" doc_mentions_capped="1" doc_menti … [line truncated: 245 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="13" docs_dropped="32" files_first="15" next="--for='incremental cache invalidation when a file content hash changes' --signatures-only --token-budget=6500" rseq="1">
<![CDATA[<d l="158" e="158" n="kCacheMagic" p="src/ingest_cache.h" churn="434" amp="670" pure="1" r="1" next="--expand=src/ingest_cache.h:kCacheMagic">
<doc>incremental cache (--cache): per-file content hash + raw facts so a re-run re-parses ONLY      c…</doc>constexpr std::uint32_t kCacheMagic = 0x4b505443</d>
<d l="3887" e="3887" n="kHeadSnapCacheScheme" sc="quality" p="src/quality.h" churn="823" amp="988" pure="1"><doc>and every file whose content hash differs is re-parsed — so a stale or foreign blob self-heals…</doc>constexpr std::uint32_t kHeadSnapCacheScheme = 1</d>
src/mcpindex.h:836-843 mcpRebuildBaseline sc=rw cx=2 ccx=1 in=1 churn=62 amp=154 | inline McpRebuildBaseline mcpRebuildBaseline( const McpIndex& ix, bool isIncrementalPass )
src/ingest_parsepool.h:365-382 noteFactlessMiss cx=3 ccx=2 in=1 churn=86 amp=221 tested=1 | inline void noteFactlessMiss( ParsePoolShared& sh, std::size_t fileId, bool nestRefused ) noexcept
src/ingest_prewarm.h:401-450 probeCachedRecord cx=15 ccx=11 in=1 churn=26 amp=83 tested=1 | inline CachedRecordVerdict probeCachedRecord( const PrewarmMissPass& pass, std::size_t fi, const CachedRecordHead& record, std::string& bytes )
src/warmsnap.h:1314-1327 setTreeKey sc=rw::warmsnap cx=2 ccx=1 in=1 churn=29 amp=111 tested=1 | inline void setTreeKey( Session& s, const std::vector<std::string>& files, std::string_view rootDir, const std::vector<std::uint64_t>& hashes, const std::vector…
src/ingest_declwrap.h:73-105 ParsedMemo sc=ParsedMemo churn=3 amp=10 r=7 mem=operator= | struct ParsedMemo
src/infra/hashutil.h:25-25 kFnv1aLegacySeed64 sc=rw::hashutil layer=infra churn=10 amp=52 pure=1 | inline constexpr std::uint64_t kFnv1aLegacySeed64 = 1469598103934665603ull
<d l="1287" e="1462" n="getIndex" sc="rw" p="src/mcpindex.h" cx="23" ccx="40" in="37" churn="62" amp="190"><doc>the cached index for `root`, rebuilt only when stale (otherwise returned as-is, no parse, no gra…</doc>inline const McpIndex&amp; getIndex( const std::string&amp; root )</d>
src/mcpindex.h:541-634 McpIndex sc=McpIndex churn=62 amp=153 | struct McpIndex
src/ingest_cache.h contentHash64
src/ingest_cache.h CacheEntry
src/ingest_cache.h blobChecksum
src/ingest_cache.h buildCachePathKeys
src/quality.h contentIdsBySym
src/mcpindex.h makeHandle
src/mcpindex.h:488-508 indexContentHash
src/ingest_cache.h buildCacheWritePlan
src/dmm.h:277-306 ingestCommitTree
src/ingest_prewarm.h:28-54 IngestFileScan
src/ingest_prewarm.h PrewarmMissPass
src/mcpindex.h:381-384 byteHash
src/ingest_declwrap.h ParsedMemo::treeOf
src/ingest_prewarm.h forgetNestRefusalsForCache
src/verbs_grep.h:132-143 emitGrepHandleLegend
src/ingest_prewarm.h captureHashAndStat
src/ingest_prewarm.h runPrewarmHashPool
… [93 more display lines; full output is 10000 bytes on 111 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 4 docs, 2 symbols; doc_mentions=] -->
<!-- body_form=pointer: no body text on this page; each body is a skip row in its place: l..e its source lines (no e=: unknown), bytes= its size, next= serves it; the page ends where it did -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="rankGraphTeleport"`

*Name-shaped query: the router picks name-exact BM25 (header says which/why).*

**wall time: 12.11s**

`````
<ctx task="rankGraphTeleport" route="name-exact(rankGraphTeleport); anchors: rankGraphTeleport(src/graph.h)" root="." confidence="high" margin_pct="45" at="2d6423b14" doc_mentions="2" schema="ripwire.for/v1" bundle="auto" bodies="1" doc_mentions_capped="1" doc_mentions_total="14" est_tokens="2128" s … [line truncated: 27 more bytes on this line]
<sigs rseq="1" set="exact">
<![CDATA[<d l="12538" e="12566" n="rankGraphTeleport" sc="rw" p="src/graph.h" cx="5" ccx="8" in="7" churn="784" amp="1026" r="1" next="--expand=src/graph.h:rankGraphTeleport">
<doc>PageRank with an explicit teleport / personalization vector p (Σp = 1). The prior is name-quality-biased through biasPrior() so all rank modes share one weighting seam; the transition matrix (edges</doc>inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&am … [line truncated: 31 more bytes on this line]
<d l="501" n="The convergence disclosure contract" sc="rank — Personalized PageRank" p="docs/ARCHITECTURE.md" churn="83" amp="227">#### The convergence disclosure contract</d>
<d l="6809" n="Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`" sc="6. Correctness and quality instruments" p="docs/EVALS.md" churn="1263" amp="1429">### Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`</d>]]>
</sigs>
<tail total="3" shown="3" capped="0">
<![CDATA[src/graph.h
docs/ARCHITECTURE.md
docs/EVALS.md]]>
</tail>
<callers of="rw::rankGraphTeleport" shown="7" total="7" capped="1" d2="55" shown_d2="4" d2_capped="1" windows="1" next_total="104" next="--impact=rw::rankGraphTeleport --format=columnar --limit=104" set="floor" why="degraded">
<s t="fn" n="getIndex" sc="rw" p="src/mcpindex.h:1287" sites_at="1403"/>
<s t="fn" n="rankGraph" sc="rw" p="src/graph.h:12581" sites_at="12585"/>
<s t="fn" n="anchoredLexicalRank" sc="rw" p="src/graph.h:13250" sites_at="13301"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948" sites_at="2068"/>
<s t="fn" n="runEval" sc="rw" p="src/eval.h:171" sites_at="328"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473" sites_at="1487"/>
<s t="fn" n="churnRankedGraph" p="src/main.cpp:1512" sites_at="1526 1527 1541"/>
<s t="fn" n="symbolQueryJson" sc="rw" p="src/mcpverbs.h:800" d="2"/>
<s t="fn" n="forTaskText" sc="rw" p="src/mcpverbs.h:2740" d="2"/>
<s t="fn" n="pathText" sc="rw" p="src/mcpverbs.h:4238" d="2"/>
<s t="fn" n="fetchBody" sc="rw" p="src/mcpverbs.h:6120" d="2"/>
</callers>
<bodies shown="1" total="1" capped="0">
<b t="fn" l="12538" p="src/graph.h" n="rankGraphTeleport">
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )
{
    PROFILE_SCOPE_DESCRIBE( "rankGraph: PageRank (power iteration)" );
… [39 more display lines; full output is 6390 bytes on 33 raw line(s)]
</syms>
<!-- ripwire for schema=ripwire.for/v1: bundle=/bodies=/reason= the body posture; d: cx= ccx= complexity, in= callers (absent cx/ccx/in = 0), churn= amp= change, clone= tested= 1, sc= scope, id=p::sc::n; total= shown= capped=1 if cut; task= the query; d pure=1 const/constexpr sig, next= the follow-up to paste; route= name-exact(X)|subtoken+body[:broad|:declined]; confidence=/margin_pct= head score drop (low=flat); b t= n= p= l= full bodies, c n= l= p= callee signatures (p= if not b's); callers of=: the one function's 1-hop callers, s t= n= sc= p=file:line (n=Owner.name folds sc= on a member; sites_at= its calls as [file:]line, sites_total= if cut; via=name by name only), shown= of total=; d=2 rows: their callers (via=name if every path has a by-name hop), shown_d2= of d2= (d2_capped=1 if cut, else 0); capped=1 if cut; floors; next= the radius; FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 2 docs, 1 symbol; doc_mentions=] [floor: kept 3 of 40] -->
<!-- root= the crawl root, p= relative to it; at= this commit -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="rankGraphTeleport" --no-route`

*Same query with routing forced OFF (plain subtoken+body BM25) — contrast with the routed run.*

**wall time: 11.83s**

`````
<ctx task="rankGraphTeleport" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="6" schema="ripwire.for/v1" bundle="auto" bodies="4" budget_bytes="7000" doc_mentions_capped="1" doc_mentions_total="22" est_tokens="3142" page="1" pages="3" withheld_bytes="21689" continued="tail" def … [line truncated: 116 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="14" docs_dropped="25" next="--for=rankGraphTeleport --signatures-only --no-route --token-budget=6700" rseq="1">
<![CDATA[<d l="12538" e="12566" n="rankGraphTeleport" sc="rw" p="src/graph.h" cx="5" ccx="8" in="7" churn="784" amp="1026" r="1" next="--expand=src/graph.h:rankGraphTeleport">
<doc>PageRank with an explicit teleport / personalization vector p (Σp = 1). The prior is name-quali…</doc>inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )</d>
<d l="12581" e="12586" n="rankGraph" sc="rw" p="src/graph.h" cx="2" ccx="1" in="14" churn="784" amp="1033"><doc>uniform-teleport PageRank (the default). A kRankFlagNotNamed unit (model.h) has no edge and a 0 …</doc>inline RankedGraph rankGraph( const Graph&amp; g, float alpha = 0.85f )</d>
<d l="108" e="112" n="storedDefaultRank" sc="rw::warmsnap" p="src/warmsnap_graph.h" cx="1" in="4" churn="9" amp="48">
<doc>The default map&apos;s PageRank — uniform teleport, the one rank that is a function of the Graph al…</doc>inline std::optional&lt;RankedGraph&gt;&amp; storedDefaultRank() noexcept</d>
src/main.cpp:1512-1551 churnRankedGraph cx=10 ccx=12 in=1 churn=582 amp=774 | inline ChurnRanking churnRankedGraph( const MainDispatch& d )
<d l="2597" e="2601" n="kChurnRankLegend" sc="rw" p="src/serialize.h" churn="557" amp="667" pure="1">inline constexpr const char* kChurnRankLegend = &quot;&lt;!-- rank_by=churn: k= is PageRank re-run with the teleport BIASED by git CHANGE-FREQUENCY over window= &quot; &quot;(a c…</d>
src/graph.h:12529-12534 RankedGraph sc=RankedGraph churn=784 amp=1019 | struct RankedGraph
src/graph.h:12572-12576 takeRank sc=rw cx=1 in=2 churn=784 amp=1021 | inline std::vector<float> takeRank( RankedGraph ranked, RankDisclosure& disclosureOut )
src/graph.h:12497-12521 biasPrior sc=rw cx=5 ccx=4 in=1 churn=784 amp=1020 | inline std::vector<float> biasPrior( const Graph& g, const std::vector<float>& p )
<d l="3061" e="3087" n="churnTeleportWorkspace" sc="rw" p="src/gitmine.h" cx="6" ccx="9" in="1" churn="130" amp="191">inline std::vector&lt;float&gt; churnTeleportWorkspace( const std::vector&lt;std::string&gt;&amp; rootDirs, const IngestResult&amp; ing, const char* since = &quot;18 months ago&quot; … [line truncated: 15 more bytes on this line]
src/pagerank.h:48-49 pageRankDouble sc=rw cx=1 churn=8 amp=40 | PageRankRun pageRankDouble( const sparseCsr<float>& inEdges, std::span<const double> weightedOutDegree, std::span<const double> teleport, std::span<double> rank…
src/mcpverbs.h:511-551 rankByText
src/main.cpp:1473-1510 churnDecayRanking
src/gitmine.h churnDecayTeleport
src/pagerank.cpp:99-206 pageRankDouble
src/didyoumean.h:240-244 didYouMean
src/gitmine.h churnDecayTeleportWorkspace
src/graph.h diffTeleport
src/mcpindex.h:1287-1462 getIndex
src/serialize.h DataSectionsCut
src/rankcache.h:72-93 plainGraphRank
src/warmsnap_graph.h:113-123 defaultRank
<d l="501" n="The convergence disclosure contract" p="docs/ARCHITECTURE.md"/>
<d l="6809" n="Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`" p="docs/EVALS.md"/>
src/gitmine.h kChurnMergeBombMaxFiles
<d l="10321" n="Fixed — `rank_by` over MCP no longer answers a different ranking than `--rank-by` on a tree with uncommitted changes" p="CHANGELOG.md"/>
docs/EVALS.md 2. Gates for A
… [48 more display lines; full output is 6964 bytes on 66 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 6 docs, 3 symbols; doc_mentions=] -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="rankGraphTeleport" --signatures-only`

*T3 opt-out: the signatures-only lens (no auto bodies, no bundle="auto" attribute) — contrast with the terminal default above.*

**wall time: 10.60s**

`````
<ctx task="rankGraphTeleport" route="name-exact(rankGraphTeleport); anchors: rankGraphTeleport(src/graph.h)" root="." confidence="high" margin_pct="45" at="2d6423b14" doc_mentions="2" schema="ripwire.for/v1" doc_mentions_capped="1" doc_mentions_total="14" est_tokens="1116" subject="rankGraphTeleport … [line truncated: 2 more bytes on this line]
<sigs rseq="1" set="exact">
<![CDATA[<d l="12538" e="12566" n="rankGraphTeleport" sc="rw" p="src/graph.h" cx="5" ccx="8" in="7" churn="784" amp="1026" r="1" next="--expand=src/graph.h:rankGraphTeleport">
<doc>PageRank with an explicit teleport / personalization vector p (Σp = 1). The prior is name-quality-biased through biasPrior() so all rank modes share one weighting seam; the transition matrix (edges</doc>inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&am … [line truncated: 31 more bytes on this line]
<d l="501" n="The convergence disclosure contract" sc="rank — Personalized PageRank" p="docs/ARCHITECTURE.md" churn="83" amp="227">#### The convergence disclosure contract</d>
<d l="6809" n="Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`" sc="6. Correctness and quality instruments" p="docs/EVALS.md" churn="1263" amp="1429">### Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`</d>]]>
</sigs>
<tail total="3" shown="3" capped="0">
<![CDATA[src/graph.h
docs/ARCHITECTURE.md
docs/EVALS.md]]>
</tail>
<!-- syms: leads, not the answer: first 6 shown files' symbols it lacks, p=file:line n=Owner.name; by=name task word, by=callee a head <d> row calls it (via=name name-only, prov=split one arm); name_total= callee_total= files_total= cut by the 3-row, 6-file cap; files= head= if under 6, 8 -->
<syms files="3" head="3" name_total="17">
<y p="src/graph.h:12581" n="rankGraph" by="name"/>
<y p="src/graph.h:18945" n="graphCountFloorAttrXml" by="name"/>
<y p="src/graph.h:18954" n="graphGaugeClauses" by="name"/>
</syms>
<!-- ripwire for schema=ripwire.for/v1: bundle=/bodies=/reason= the body posture; d: cx= ccx= complexity, in= callers (absent cx/ccx/in = 0), churn= amp= change, clone= tested= 1, sc= scope, id=p::sc::n; total= shown= capped=1 if cut; task= the query; d pure=1 const/constexpr sig, next= the follow-up to paste; route= name-exact(X)|subtoken+body[:broad|:declined]; confidence=/margin_pct= head score drop (low=flat); t p= file outside sigs (weaker), t sym= its top symbols not in sigs/syms (a pointer, not the answer), r= rank (gap = trimmed); t order: code files first, then doc files (a code question); d e= its last line (absent=unknown, never 0; l= the name's line); FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 2 docs, 1 symbol; doc_mentions=] [floor: kept 3 of 40] -->
<!-- root= the crawl root, p= relative to it; at= this commit -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="rankGraphTeleport" --legend-seen=<scratch>/aux/legend_seen.txt`

*The same --for answer for a caller that already RECEIVED the first one: the file (that answer piped into `--legend-dict=seen`, shown above) names the legend definitions it holds, and they are left out — each place says so ([legend-seen: N held]) and the trailer names the dictv= that holds them all. Rows unchanged.*

**wall time: 8.42s**

Input file:

`````
06ee915ffc5148b4
0f0553dac27f2ffa
0fa1ce5f0d34c101
1103c3ccae83816a
4ed0235f2b0fa845
730468995df9dfd3
77fd7124f0989c5a
8e12aa121d3c2b28
8e17ad1f61594f1b
c24004fd690fba6b
d1a66349ea9826e4
e792ed00c922c06c
`````

`````
<ctx task="rankGraphTeleport" route="name-exact(rankGraphTeleport); anchors: rankGraphTeleport(src/graph.h)" root="." confidence="high" margin_pct="45" at="2d6423b14" doc_mentions="2" schema="ripwire.for/v1" bundle="auto" bodies="1" doc_mentions_capped="1" doc_mentions_total="14" est_tokens="1706" s … [line truncated: 27 more bytes on this line]
<sigs rseq="1" set="exact">
<![CDATA[<d l="12538" e="12566" n="rankGraphTeleport" sc="rw" p="src/graph.h" cx="5" ccx="8" in="7" churn="784" amp="1026" r="1" next="--expand=src/graph.h:rankGraphTeleport">
<doc>PageRank with an explicit teleport / personalization vector p (Σp = 1). The prior is name-quality-biased through biasPrior() so all rank modes share one weighting seam; the transition matrix (edges</doc>inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&am … [line truncated: 31 more bytes on this line]
<d l="501" n="The convergence disclosure contract" sc="rank — Personalized PageRank" p="docs/ARCHITECTURE.md" churn="83" amp="227">#### The convergence disclosure contract</d>
<d l="6809" n="Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`" sc="6. Correctness and quality instruments" p="docs/EVALS.md" churn="1263" amp="1429">### Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`</d>]]>
</sigs>
<tail total="3" shown="3" capped="0">
<![CDATA[src/graph.h
docs/ARCHITECTURE.md
docs/EVALS.md]]>
</tail>
<callers of="rw::rankGraphTeleport" shown="7" total="7" capped="1" d2="55" shown_d2="4" d2_capped="1" windows="1" next_total="104" next="--impact=rw::rankGraphTeleport --format=columnar --limit=104" set="floor" why="degraded">
<s t="fn" n="getIndex" sc="rw" p="src/mcpindex.h:1287" sites_at="1403"/>
<s t="fn" n="rankGraph" sc="rw" p="src/graph.h:12581" sites_at="12585"/>
<s t="fn" n="anchoredLexicalRank" sc="rw" p="src/graph.h:13250" sites_at="13301"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948" sites_at="2068"/>
<s t="fn" n="runEval" sc="rw" p="src/eval.h:171" sites_at="328"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473" sites_at="1487"/>
<s t="fn" n="churnRankedGraph" p="src/main.cpp:1512" sites_at="1526 1527 1541"/>
<s t="fn" n="symbolQueryJson" sc="rw" p="src/mcpverbs.h:800" d="2"/>
<s t="fn" n="forTaskText" sc="rw" p="src/mcpverbs.h:2740" d="2"/>
<s t="fn" n="pathText" sc="rw" p="src/mcpverbs.h:4238" d="2"/>
<s t="fn" n="fetchBody" sc="rw" p="src/mcpverbs.h:6120" d="2"/>
</callers>
<bodies shown="1" total="1" capped="0">
<b t="fn" l="12538" p="src/graph.h" n="rankGraphTeleport">
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )
{
    PROFILE_SCOPE_DESCRIBE( "rankGraph: PageRank (power iteration)" );
… [40 more display lines; full output is 5124 bytes on 33 raw line(s)]
</syms>
<!-- ripwire for schema=ripwire.for/v1: FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 2 docs, 1 symbol; doc_mentions=] [floor: kept 3 of 40] [legend-seen: 7 held] -->
<!-- root= the crawl root, p= relative to it; at= this commit -->
<!-- legend-seen: 1 held -->
<!-- legend-seen: 1 held -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="rerank the answer around a site the agent already confirmed" --given=src/forgiven.h:applyGivenRerank`

*A site the agent has confirmed (read or changed) leads the answer at r=1, and the next 20 rows are reranked around it: the function rows of the top 10 files plus the site's file, by body words, call edges, same class, line distance and the task order. The file order is unchanged; the head keeps the reranked order (no files-first round-robin). A selector that resolves to nothing is named in the note and changes nothing.*

**wall time: 0.50s**

`````
<ctx task="rerank the answer around a site the agent already confirmed" route="subtoken+body" root="." confidence="high" margin_pct="0" file_gap_pct="23" at="9b558f5ca+dirty" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="10000" est_tokens="4622" page="1" pages="3" withheld_bytes="18717" continued="tail" deferred="hops fold syms sigx" next="--for='rerank the answer around a site the agent already confirmed' --page-bytes=12000:2"><sigs shown="40" total="40" capped="1" past_target="16" docs_dropped="28" next="--for='rerank the answer around a site the agent already confirmed' --signatures-only --token-budget=6300" rseq="1"><![CDATA[<d l="479" e="521" n="applyGivenRerank" sc="rw" p="src/forgiven.h" cx="8" ccx="6" in="1" churn="5" amp="29" r="1" next="--expand=src/forgiven.h:applyGivenRerank"><doc>Rerank `rank` (size N, the final --for scores) around the resolved sites. Runs LAST, on the full…</doc>inline GivenInfo applyGivenRerank( const IngestResult&amp; ing, const Graph&amp; g, std::vector&lt;float&gt;&amp; rank, GivenSites sites )</d>
<d l="179" e="182" n="givenSiteIds" sc="rw" p="src/forgiven.h" cx="2" ccx="1" in="4" churn="5" amp="32"><doc>The resolved sites alone, for the surfaces that only need to know WHICH rows are sites (the head…</doc>inline std::vector&lt;NodeId&gt; givenSiteIds( const IngestResult&amp; ing, std::string_view spec )</d>
<d l="531" e="554" n="anchorHead" sc="given_detail" p="src/forgiven.h" cx="4" ccx="5" in="1" churn="5" amp="29"><doc>One anchor&apos;s --given head, the anchors themselves skipped: ( row, its kLikely* facts with the an…</doc>inline std::vector&lt;std::pair&lt;NodeId, std::uint8_t&gt;&gt; anchorHead( const IngestResult&amp; ing, const Graph&amp; g, const std::vector&lt;float&gt;&amp; rank, const PlainOrder&amp; po, N…</d>
<d l="51" e="54" n="ltrRerankApplies" sc="rw" p="src/forltrrerank.h" cx="3" ccx="1" in="1" churn="2" amp="23"><doc>Does this call rerank? (the routed path, an issue-sized task, the switch on</doc>inline bool ltrRerankApplies( bool routeOn, std::string_view task )</d>
src/forgiven.h:557-602 likelyPartners sc=rw cx=8 ccx=10 in=4 churn=5 amp=32 | inline LikelyInfo likelyPartners( const IngestResult& ing, const Graph& g, const std::vector<float>& rank, std::vector<NodeId> anchors )
src/forgiven.h:423-434 poolByScore sc=given_detail cx=3 ccx=3 in=2 churn=5 amp=30 | inline std::vector<std::uint32_t> poolByScore( const PlainOrder& po, const std::vector<NodeId>& pool, const std::vector<float>& rel )
src/forgiven.h:605-637 givenNote sc=rw cx=10 ccx=14 in=1 churn=5 amp=29 | inline std::string givenNote( const GivenInfo& info, const IngestResult& ing )
src/forgiven.h:211-235 poolFileMask sc=given_detail cx=7 ccx=6 in=2 churn=5 amp=30 | inline std::vector<char> poolFileMask( const IngestResult& ing, const std::vector<float>& rank, const PlainOrder& po, const std::vector<NodeId>& given, std::uin…
src/forltrrerank.h:133-169 applyLtrRerank sc=rw cx=8 ccx=9 in=1 churn=2 amp=23 | inline std::uint32_t applyLtrRerank( const IngestResult& ing, const Graph& g, std::string_view task, const LexTermEvidence& evidence, bool routeNameExact, std::…
src/forgiven.h:437-457 givenOrder sc=given_detail cx=5 ccx=6 in=1 churn=5 amp=29 | inline std::vector<NodeId> givenOrder( const PlainOrder& po, const std::vector<NodeId>& given, const std::vector<NodeId>& head, std::vector<char>& lead )
src/forltrrerank.h 171-176 ltrRerankNote
src/forgiven.h:462-475 placeGiven
src/forgiven.h:390-419 SiteScan::scoreSite
src/forgiven.h:238-250 functionPool
src/forgiven.h:192-207 plainOrder
src/forgiven.h:376-383 SiteScan::classOf
src/graph.h:6543-6551 RubyClassObjects::lexicalConstant
src/forgiven.h longestInOneFile
src/silentcap.h:1387-1414 FnScan::loopEndAround
src/forgiven.h:359-363 likelyWhyBits
src/forgiven.h:300-333 poolWords
src/graph.h EgoGraph
src/serialize.h:1563-1563 kCtxWrapBytes
src/packtask.h:112-128 LensRankRequest
src/hoprecord.h:264-268 CallText
src/editcheck.h:1523-1526 kEditCheckLikelyLegend
src/forltrrerank.h:40-49 ltrRerankOn
src/declinedsites.h:602-629 impactEvidenceFiles
src/verbs_report.h:267-271 communityRankMass
src/graph.h RubyClassObjects::fqnOfWritten
src/verbs_for.h:3552-3556 literalAnchorBlockOn
src/main.cpp:4750-4773 emitCapturedDoc
src/hoprecord.h hopAttrsXml
src/forliteral.h:190-199 kForLiteralLegend
src/verbs_navigate.h:4440-4543 runAround
src/declinedsites.h declinedSiteViews
src/mcpverbs.h:1737-1737 mcpLensRequest
src/forliteral.h ForLiteral
src/defectshape.h:1863-1867 ShLine
src/defslookup.h:530-546 pathPrintedEnds]]></sigs><act read="src/forgiven.h:479-521,src/forgiven.h:179-182,src/forgiven.h:531-554"/><compose><field name="focus" type="NodeId" owner="EgoGraph" rel="creates"/><field name="gap" type="HopGap" owner="CallText" rel="creates"/></compose><tail total="2510" shown="170" capped="1" next="--for='rerank the answer around a site the agent already confirmed' --limit=40 --offset=43" folded="doc=46,script=2" cut_first="named-files,question-sites"><![CDATA[src/packtask.h PackTaskInputs,sortNeighborsByCorroboration,packTaskBodyCandidates
src/graph.h keepRustQualifiedCandidates,internDeclinedList,splitQualifiedSpec
src/main.cpp CompactKeyMark,editRefusalExit,NoteTargetResolution
src/forliteral.h LitAnchors,armHeadAbove,Prox
src/verbs_report.h orderFilesByBestSymbolRank,kClonesBlockLegend,cloneRowsWindow
src/forgiven.h SiteScan,PoolWords,addSelector
src/serialize.h SeedDisclosure,jsonStr,appendJsonStrField
src/editcheck.h EditCheckGroup,CallSiteAt,callSiteCounts
src/verbs_for.h noteWholeAnswerOverCeiling,runForLens,liftedSymbolsNote
src/verbs_navigate.h UsesSelector,refuseUsesFileQualifier,aroundAnchorDisclosure
src/mcpverbs.h insertFileSyms,kBatchVerbAliases,mcpBaselineMarker
src/valuerefindex.h slotSiteRows,reaches,PatternIndex
src/fordemoteall.h BlockInAnswer,demoteAndPointBlock,pointerRanks
src/graphlegend.h kTestedRowLegend,kUsesFileGroupLegend,kNeighbourCapLegend
src/fordottedstring.h siteIsModuleLevel,templateParts,untracedLoaderCouldReach
src/darkflags.h siteCapWindow,Region,DisclosureWhy
src/fordispatchhop.h splitDispatchCands,DispatchCands,DispatchOwnerIndex
src/situ.h computeTestGate,TestGateResult,kSituChangedRowsShown
src/quality.h headSnapshotIngestMutex,FileLineTable,stamp
src/verbs_quality.h QdDoneVerdict,runEditCheck,QdStaleFold
src/ltrmodel_gen.h kLtrRerankRows,kLtrInitFeature
src/mcpedit.h postCheckJson,normalizeToCrlf,redactionMarkerRefusal
src/resolve.h rustUseAnchor,RustSite,recvVarTypeName
src/epmanifest.h consumerLineIndex,EpConsumer,epTaskCuesBinary
src/memguard.h partialAbsenceLine,StopCounts,afterAnswerStopLine
src/search.h GrepZeroHitSuggestions,GrepHitSite,kGrepRefSitesScanned
src/gitmine.h GitHistoryUse,gitHistoryPolicySentence,popenTrimmed
src/resolveworker.h torchOpKeyOf,keepsPropertyGetter,resolveRange
src/wrap.h kBlurbEditSlot,wrapPrintHookNotes,prefixFullOn
src/forgraphverb.h MetBridgePlan,metBridgeOpenXml,bindDeclinedSite
src/fordocbody.h applySubjectFloor,excerptAroundTerms,kForDocBodyLegend
src/mergescoutcontract.h contractCallerIsSiteArmsOwn,attachContractBreaks,contractOwnNodes
src/crossref.h labelJobRows,writeWhereisFate,kWhereisSharedDefsLegend
src/receiverevidence.h rustItemOfPath,seenLocal,importedTypeClass
src/ingest_binds.h emitShadowVarDecls,rubyDescribedClassIsLocal,kRubyCallbackMacros
src/mcp.h kMcpInstructionsMiddleAt,McpInstructionHint,kAtSeedDocClause
src/compactlegend.h kCompactLegendSpecs,LegendLastOutcome,kCompactAttributeReadings
src/ingest_relations.h kKotlinImportContainers,phpUseTarget,captureIncludes
src/ingest_cache.h fitsBelow,decode,loadCache
src/cli.h kLegendPostures,kExpandCeilingBodyBytes,HelpTier
src/verbs_grep.h kGrepHitRefsMax,emitGrepReport,grepTierLegend
src/pageview.h kCallerRowMinBytes,kCallHierarchyRowCap,kCallHierarchyBandMax
src/ingest.h kCrawlSkipDirs,kNonTextExts,SpanTier
src/forreexport.h publishingHops,relativeSpecNameFirst,shortKeyAliasRowOwners
src/model.h lessUnindexedExt,ComposeEdge,RubyMainMixinRow
src/backhops.h ForwardHops,NameKeyHops,targets
src/verify.h kVerifyLegend,kShapeTags,parseClaim
src/foranswerfirst.h CapOrderAsk,kSameDirHeadRank,kAnswerPageBytesDefault
src/fieldaffinity.h ChaseFieldInfo,modelAllAggregates,writeFieldAffinity
src/pathguard.h writeAllAndClose,openNoFollowTruncate,OpenedFile
src/verbs_change.h runCrossRef,printBlobsUnreadRefusal,runAbiCheck
src/warmsnap.h saveSnapshot,section,Session
src/editpreview.h ErrBaseline,ingestOneFile,Outcome
src/callhierarchy.h CallersByteBand,stdMemberCallsSpelling,seeThroughMacro
src/mention.h fileExtOf,ForNamedHeaderRow,CapDisclosure
src/docdrift.h foldValueFact,mergeNameFact,Unchecked
src/ingest_declwrap.h wrapsOneDeclaration,StartMemo,Answer
src/recall.h recallFenceOpenerAround,truncateRecallBodyWindow,recallOrderLess
src/loopfacts.h scanFile,judge,LoopSite
src/htmlexport.h kLangColors,kColorByNames,HtmlColorExtras
src/ingest_ruby.h rubyNoteHelperMethods,rubyPairKeyText,emitCapturedRubyMixinBase]]></tail><!-- FULL LEGEND (every definition): this call with the legend=last flag [definition-declaration lift: raised 2 symbols in 1 source file to just above the same-name declaration in the twin header (RIPWIRE_DEFDECL=0 turns it off)] [graph pull: 3 symbols in 1 file raised for call edges to the top-ranked files, none above those files] [given: 1 site leads the rows (applyGivenRerank); the next 20 are the best of 1364 function rows of 10 top files, reranked around them by body words, call edges, same class, line distance and the task order] --><!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 --><!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound --><!-- 'P L-E SYMS' is <t p=P sym=SYMS l=L e=E/> --></ctx>
`````

## `./build/ripwire . --for="The learned stage-2 pass re-sorts the head of the --for answer by a compiled tree table: say why each scored row sits where it does, with its exact score, its place before and after the pass, and the three features that moved it most" --explain-rank`

*Why each row the learned stage-2 pass scored sits where it does: the <stage2_explain> block before </ctx> gives each row its exact learned score, its place before and after the pass and the three features that moved it most. Bare, it lists the head and the rows that crossed it; =all lists every scored row. Without the flag the answer is byte-identical.*

**wall time: 1.33s**

`````
<ctx task="The learned stage-2 pass re-sorts the head of the --for answer by a compiled tree table: say why each scored row sits where it does, with its exact score, its place before and after the pass, and the three features that moved it most" route="subtoken+body; noise tiers x0.35: docs/demos 4  … [line truncated: 545 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="23" docs_dropped="33" files_first="23" sigs_next="--for='The learned stage-2 pass re-sorts the head of the --for answer by a compiled tree table: say why each scored row sits where it does, with its exact score, its place before and after the pass, … [line truncated: 153 more bytes on this line]
<![CDATA[<d l="1184" e="1213" n="stage2ExplainRootXml" sc="rw" p="src/forstage2learn.h" cx="4" ccx="3" in="1" churn="11" amp="43" r="1" next="--expand=src/forstage2learn.h:stage2ExplainRootXml">
<doc>The block&apos;s root element and legend: `rows` scored, `listed` of them shown, `base` the trees&apos; pa…</doc>inline std::string stage2ExplainRootXml( const Stage2ExplainIn&amp; in, const Stage2Trees&amp; trees, std::size_t rows, std::size_t listed, std::int64_t base )</d>
<d l="425" e="486" n="renderLearnedTreesXml" sc="rw" p="src/learnedtrees.h" cx="10" ccx="12" in="1" churn="3" amp="24">
<doc>explain-model: the whole table as one minified XML document (schema ripwire.explain_model/v1), s…</doc>inline std::string renderLearnedTreesXml( const LearnedTreesInfo&amp; info, const LearnedTrees&amp; m )</d>
src/verbs_for.h:240-283 applyLearnedPassesNoted cx=9 ccx=12 in=1 churn=592 amp=665 | inline void applyLearnedPassesNoted( const rw::IngestResult& ing, const rw::Graph& g, const rw::LensRankRequest& req, const LearnedPassInputs& in, rw::LensRanki…
src/forrowfeatures.h:170-181 rowFeaturesStage sc=rw cx=3 ccx=2 in=2 churn=14 amp=38 | inline void rowFeaturesStage( RowStage s, const std::vector<float>& rank )
src/quality.h:7179-7231 loadRefTree sc=quality cx=10 ccx=9 in=1 churn=861 amp=1038 | inline RefTreeLoad loadRefTree( const std::string& repoRoot, const std::string& sha, const std::vector<std::string>& excludes, std::size_t maxFileBytes, const char* tag, TmpTreeGuard& guard, RefTree& out )
src/foranswerfirst.h:565-642 promoteGuarded sc=rw::answerfirst cx=14 ccx=15 in=1 churn=31 amp=57 | [[nodiscard]] inline std::vector<std::size_t> promoteGuarded( std::string_view view, const std::vector<Block>& blocks, std::vector<std::size_t> order, const Layout& layout )
src/crossref.h:4377-4461 computeWhereis sc=crossref cx=14 ccx=11 in=2 churn=119 amp=200 | inline WhereResult computeWhereis( const std::string& root, std::string_view sym, std::string_view filter, WhereisEvidence evidence =
src/lexical.h:700-727 buildLexMatchTable sc=rw cx=8 ccx=10 in=1 churn=109 amp=189 | inline std::vector<LexMatchTok> buildLexMatchTable( const std::vector<std::string>& uniqueToks )
<d l="1046" e="1063" n="stage2Table" sc="rw" p="src/forstage2learn.h" cx="5" ccx="4" in="1" churn="11" amp="43"><doc>RIPWIRE_STAGE2_MODEL: unset (or empty) = the compiled table; `hand` = the hand blend; &lt;file&gt; = t…</doc>inline Stage2Table stage2Table()</d>
src/forstage2learn.h:1271-1308 applyStage2 sc=rw cx=11 ccx=11 in=1 churn=11 amp=43 | inline Stage2Outcome applyStage2( const IngestResult& ing, const Graph& g, std::string_view task, std::string_view titleText, const Stage2Params& p, std::vector…
src/verbs_for.h runForLensPass
src/verbs_for.h:300-655 computeLensRankingFor
src/forstage2learn.h:1216-1242 stage2ExplainXml
src/forstage2learn.h:1120-1138 stage2Promote
src/forstage2learn.h:1310-1324 stage2ScorerPhrase
src/learnedtrees.h parseLearnedTrees
src/forstage2learn.h stage2ExplainRowXml
src/forstage2learn.h:1014-1019 stage2CompiledTrees
src/forstage2learn.h:1255-1268 stage2ExplainAfter
src/forstage2learn.h stage2Lead
src/learnedtrees.h learnedTreesAttribute
src/learnedtrees.h:280-285 stage2ExplainSkippedXml
src/learnedtrees.h fillTreeNodes
src/learnedtrees.h:221-235 learnedTreesPredict
src/quality.h codeLocOfBody
src/quality.h ServedGroupEviction::goesBefore
… [71 more display lines; full output is 17864 bytes on 71 raw line(s)]
<stage2_explain schema="ripwire.explain_rank/v1" ran="1" table="compiled" sha="e2499daa8168376f" rows="888" listed="33" why="rows in the head neither before nor after the pass are counted, not listed; --explain-rank=all lists every row" moved="31" head_rows="20" top_files="5" base="+1.0952" leaf_shift="20">
<!-- stage2_explain: why each row the learned stage-2 pass scored sits where it does, in its order after the pass. Root: schema= this block's format; ran=1 the pass ran; table= compiled (the table in this binary, sha= its digest; ripwire explain-model prints it) or file (RIPWIRE_STAGE2_MODEL); rows= rows scored; listed= rows listed below (by default the head after the pass and every row that entered or left it; why= names the cut and how to list every row); moved= rows whose place changed; head_rows= and top_files= the neighbourhood scored (the leading rows, and every function of the leading files); base= the part of every score the trees give before any split (the sum of each tree's mean leaf); leaf_shift= q is the score times 2^leaf_shift. r: one row: n= p= l= the symbol, file and line; s= its learned score, EXACT (4 decimals); q= the same score as the exact integer the pass sorted by (higher first, ties by from); from= its 1-based place before the pass, to= after it (the pass promotes only into the head: a row it did not lift keeps its order); start= the start term when it is not 0; top= the three features that moved it most, as name=value:credit, where value is the row's feature value and credit what the splits on that feature added along the row's paths; rest= the credit of every other feature. s = start + base + the credits in top + rest, up to rounding. The split among features is APPROXIMATE (a split's effect lands on the feature it tests); the score is exact. Not priced in est_tokens. -->
<r n="stage2ExplainRootXml" p="src/forstage2learn.h" l="1184" s="+3.6608" q="3838589" from="1" to="1" top="nested=0:+1.4179 neglogplace=0:+0.7854 cover_sqrt_rel=1:-0.7448" rest="+1.1072"/>
<r n="renderLearnedTreesXml" p="src/learnedtrees.h" l="425" s="+3.0599" q="3208503" from="2" to="2" top="cover_sqrt_rel=0.5588:-0.9186 nested=0:+0.8098 hasbody=1:+0.6113" rest="+1.4622"/>
<r n="stage2Table" p="src/forstage2learn.h" l="1046" s="+1.6672" q="1748169" from="5" to="3" top="nested=0:+0.8678 cover_sqrt_rel=0.5494:-0.8138 family=0:-0.5863" rest="+1.1044"/>
<r n="applyLearnedPassesNoted" p="src/verbs_for.h" l="240" s="+1.5305" q="1604795" from="7" to="4" top="cover_sqrt_rel=0.3904:-0.9273 nested=0:+0.8098 cover_band=0.9888:+0.5125" rest="+0.0403"/>
<r n="rowFeaturesStage" p="src/forrowfeatures.h" l="170" s="+1.4409" q="1510852" from="3" to="5" top="nested=0:+0.8098 cover_sqrt_rel=0.5856:-0.7821 family=0:-0.6473" rest="+0.9653"/>
<r n="applyStage2" p="src/forstage2learn.h" l="1271" s="+0.9963" q="1044651" from="293" to="6" top="cover_sqrt_rel=0.473:-0.9033 nested=0:+0.8678 neglogplace=-5.68:-0.7081" rest="+0.6447"/>
<r n="runForLensPass" p="src/verbs_for.h" l="4237" s="+0.7235" q="758596" from="326" to="7" top="cover_sqrt_rel=0.2085:-1.0930 nested=0:+0.7283 anchor_same=0.2718:+0.6227" rest="-0.6298"/>
<r n="computeLensRankingFor" p="src/verbs_for.h" l="300" s="+0.6792" q="712185" from="4" to="8" top="cover_sqrt_rel=0.2867:-0.9317 nested=0:+0.8415 n_inner=0:-0.6762" rest="+0.3505"/>
<r n="stage2ExplainXml" p="src/forstage2learn.h" l="1216" s="+0.6693" q="701764" from="671" to="9" top="nested=0:+0.9068 cover_sqrt_rel=0.6173:-0.7965 family=0.4551:-0.7511" rest="+0.2149"/>
<r n="stage2Promote" p="src/forstage2learn.h" l="1120" s="+0.6354" q="666235" from="269" to="10" top="nested=0:+0.8678 family=0:-0.8532 cover_sqrt_rel=0.5367:-0.7835" rest="+0.3091"/>
<r n="stage2ScorerPhrase" p="src/forstage2learn.h" l="1310" s="+0.5736" q="601456" from="2654" to="11" top="family=0:-0.8985 nested=0:+0.8678 neglogplace=-7.884:-0.7667" rest="+0.2758"/>
<r n="parseLearnedTrees" p="src/learnedtrees.h" l="177" s="+0.4911" q="514967" from="3637" to="12" top="cover_sqrt_rel=0.3881:-0.9615 neglogplace=-8.199:-0.8457 nested=0:+0.8098" rest="+0.3933"/>
<r n="stage2ExplainRowXml" p="src/forstage2learn.h" l="1165" s="+0.3719" q="389965" from="3261" to="13" top="nested=0:+0.8678 cover_sqrt_rel=0.5038:-0.8047 neglogplace=-8.09:-0.7746" rest="-0.0118"/>
<r n="stage2CompiledTrees" p="src/forstage2learn.h" l="1014" s="+0.2902" q="304273" from="3342" to="14" top="family=0:-1.0138 cover_sqrt_rel=0.4502:-0.9056 nested=0:+0.7863" rest="+0.3281"/>
<r n="loadRefTree" p="src/quality.h" l="7179" s="+0.2020" q="211843" from="6" to="15" top="cover_sqrt_rel=0.1885:-0.9856 nested=0:+0.7774 family=0:-0.5532" rest="-0.1317"/>
<r n="stage2ExplainAfter" p="src/forstage2learn.h" l="1255" s="+0.1339" q="140447" from="1025" to="16" top="family=0:-0.9121 cover_sqrt_rel=0.4252:-0.8848 nested=0:+0.7863" rest="+0.0493"/>
<r n="stage2Lead" p="src/forstage2learn.h" l="1069" s="+0.1317" q="138083" from="60" to="17" top="cover_sqrt_rel=0.3152:-0.9867 family=0:-0.8050 nested=0:+0.7863" rest="+0.0419"/>
<r n="learnedTreesAttribute" p="src/learnedtrees.h" l="348" s="+0.0316" q="33119" from="8410" to="18" top="cover_sqrt_rel=0.2325:-0.9367 family=0:-0.8302 nested=0:+0.7283" rest="-0.0250"/>
<r n="stage2ExplainSkippedXml" p="src/learnedtrees.h" l="280" s="+0.0098" q="10318" from="23" to="19" top="cover_sqrt_rel=0.6132:-0.9030 nested=0:+0.8487 neglogplace=-3.135:-0.8475" rest="-0.1835"/>
<r n="fillTreeNodes" p="src/learnedtrees.h" l="149" s="-0.0125" q="-13103" from="4981" to="20" top="cover_sqrt_rel=0.2652:-0.9367 family=0:-0.8717 nested=0:+0.6693" rest="+0.0315"/>
<r n="promoteGuarded" p="src/foranswerfirst.h" l="565" s="-0.3123" q="-327468" from="14" to="21" top="cover_sqrt_rel=0.2031:-1.0829 nested=0:+0.7774 n_inner=0:-0.4018" rest="-0.7002"/>
<r n="learnedTreesPredict" p="src/learnedtrees.h" l="221" s="-0.4896" q="-513373" from="16" to="22" top="cover_sqrt_rel=0.1601:-0.7628 n_inner=0:-0.5716 family=0:-0.5376" rest="+0.2871"/>
<r n="computeWhereis" p="src/crossref.h" l="4377" s="-0.8134" q="-852928" from="19" to="23" top="cover_sqrt_rel=0.1899:-1.0977 nested=0:+0.7283 neglogplace=-2.944:-0.4078" rest="-1.1315"/>
<r n="codeLocOfBody" p="src/quality.h" l="2555" s="-1.1037" q="-1157318" from="8" to="24" top="n_inner=0:-0.6586 nested=0:+0.6474 cover_sqrt_rel=0.1826:-0.6044" rest="-1.5833"/>
<r n="buildLexMatchTable" p="src/lexical.h" l="700" s="-1.3140" q="-1377804" from="17" to="25" top="nested=0:+0.6474 n_inner=0:-0.5250 family=0:-0.5227" rest="-2.0088"/>
<r n="goesBefore" p="src/quality.h" l="4906" s="-1.4628" q="-1533819" from="9" to="26" top="n_inner=0:-0.7620 family=0:-0.6931 filerank=4:-0.6454" rest="-0.4574"/>
<r n="rangeTreeIsStale" p="src/verbs_quality.h" l="976" s="-1.4678" q="-1539081" from="20" to="27" top="nested=0:+0.7774 n_inner=0:-0.5871 family=0:-0.5668" rest="-2.1865"/>
<r n="acceptFinding" p="src/verbs_quality.h" l="3123" s="-1.6815" q="-1763228" from="11" to="28" top="n_inner=0:-0.9387 nested=0:+0.7600 family=0:-0.5517" rest="-2.0463"/>
<r n="Stage2ExplainIn" p="src/forstage2learn.h" l="1150" s="-2.5439" q="-2667486" from="12" to="29" top="family=0:-1.1795 filerank=0:-0.7493 n_inner=0:-0.6467" rest="-1.0636"/>
<r n="Stage2ExplainList" p="src/forstage2learn.h" l="1142" s="-2.6084" q="-2735133" from="13" to="30" top="family=0:-1.1795 filerank=0:-0.8005 n_inner=0:-0.6467" rest="-1.0769"/>
<r n="appendSuperLinearRows" p="src/quality.h" l="14902" s="-2.6525" q="-2781355" from="10" to="31" top="n_inner=0:-0.9703 filerank=4:-0.6665 nested=0:+0.6300" rest="-2.7409"/>
<r n="kStage2FeatMeanings" p="src/forstage2learn.h" l="107" s="-2.7179" q="-2849936" from="15" to="32" top="family=0:-1.1584 filerank=0:-0.7493 n_inner=0:-0.6011" rest="-1.3043"/>
<r n="tangleBodyUnchanged" p="src/quality.h" l="15834" s="-2.9709" q="-3115251" from="18" to="33" top="n_inner=0:-1.0581 filerank=4:-0.7640 family=0:-0.6344" rest="-1.6096"/>
</stage2_explain>
</ctx>
`````

stderr:

`````
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:590, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --explain-model`

*The learned stage-2 table compiled into this binary, as one XML document: its digest, training note and switches, every feature with how many nodes test it and how far it moves scores (unused=1 when none does), then every tree as nested if/else. =ltr prints the learned rerank before it. Answered wherever it stands; nothing else runs.*

`````
<model schema="ripwire.explain_model/v1" table="stage2" trees_schema="ripwire.stage2_trees/v1" sha="e2499daa8168376f" trees="325" nodes="2238" leaves="2563" features="31" leaf_shift="20" init_feature="neglogplace" init_weight="+0.0000" head_rows="20" top_files="5" off="RIPWIRE_STAGE2=0" swap="RIPWIR … [line truncated: 16 more bytes on this line]
<!-- model: the learned tree table compiled into this binary, read back. Root: schema= this answer's format; table= which table; trees_schema= the format of the table text it was generated from; sha= the first 16 hex digits of that text's sha256; trees= nodes= leaves= its counts; features= the feature vector's length; leaf_shift= leaves are integers q standing for q / 2^leaf_shift; init_feature= and init_weight= every row's score starts at that feature's value times that weight; head_rows= and top_files= the neighbourhood the pass scores (the leading rows, and every function of the leading files); off= the setting that turns the pass off; swap= the variable that loads another table at run time (a file, or hand for the hand blend). train: how the table was trained. feats: the features, by index. f: one feature: i= its index, n= its name, m= what it measures, splits= how many nodes test it, swing= the sum over those nodes of the gap between the mean leaf value of the two subtrees (score units: how far the feature moves scores), unused=1 no node tests it. trees: the trees, in summing order. t: one tree, i= its place in summing order, base= the mean of its leaves. if: one node; f= the feature it tests, le= the threshold (float32, shortest round-trip digits); the first child is taken when the value is at most le, else the else child. leaf: v= the value it adds to the score (4 decimals), q= the exact integer. A row's score is the start plus the leaf each tree reaches, summed as integers. -->
<train>bench/learned/pipeline.py train --table title, 325 depth-3 trees (LambdaMART, lr 0.1, min leaf 50; 350 fitted, cut on dev-A) on the same re-dump as the refit with a 31st column, title_cover, read from ifm_title.py&apos;s side files (a missing value goes right at every split); bench/ltr/pooled … [line truncated: 38 more bytes on this line]
<feats>
<f i="0" n="neglogplace" m="-ln(1 + place): the row&apos;s place before the pass, log-scaled" splits="184" swing="10.0189"/>
<f i="1" n="place" m="the row&apos;s 0-based place in the order before the pass" splits="108" swing="6.8782"/>
<f i="2" n="filerank" m="the rank of the row&apos;s file among the files of the leading rows" splits="126" swing="8.9474"/>
<f i="3" n="infilerank" m="the row&apos;s rank inside its file among the neighbourhood" splits="193" swing="13.2189"/>
<f i="4" n="sizebucket" m="floor(log2(1 + body lines)), capped at 6; 1 when no body was read" splits="78" swing="2.8166"/>
<f i="5" n="hasbody" m="1 when the row&apos;s body was read" splits="23" swing="1.7201"/>
<f i="6" n="body" m="BM25 of the task&apos;s terms in the body" splits="64" swing="4.5553"/>
<f i="7" n="body_rel" m="body / the best body score of the neighbourhood" splits="107" swing="6.2013"/>
<f i="8" n="cover" m="idf coverage of the task&apos;s terms in the body" splits="49" swing="3.9910"/>
<f i="9" n="cover_rel" m="cover / the neighbourhood&apos;s highest cover" splits="57" swing="5.5887"/>
<f i="10" n="cover_sqrt" m="cover / sqrt of the body&apos;s distinct terms" splits="73" swing="4.7240"/>
<f i="11" n="cover_sqrt_rel" m="cover_sqrt / the neighbourhood&apos;s highest" splits="83" swing="6.6959"/>
<f i="12" n="cover_band" m="cover&apos;s percentile inside the body&apos;s length tercile" splits="103" swing="7.8282"/>
<f i="13" n="share" m="the in-file share of the covered task terms (files of 4+ bodies)" splits="102" swing="5.1003"/>
<f i="14" n="exclusive" m="exclusivity of the covered task terms in the file (terms at most 2 bodies use)" splits="17" swing="1.2685"/>
<f i="15" n="name_in_task" m="1 when the row&apos;s name is spelled as a task word" splits="39" swing="1.4836"/>
<f i="16" n="revcover" m="the share of the body&apos;s 8 most file-specific terms the task names" splits="30" swing="1.4503"/>
<f i="17" n="anchor_same" m="rare-term overlap with the first pass&apos;s top bodies in the same file" splits="72" swing="3.8075"/>
<f i="18" n="anchor_cross" m="rare-term overlap with the first pass&apos;s top bodies in other files" splits="60" swing="3.0677"/>
<f i="19" n="family" m="a name-family link to the first pass&apos;s top bodies" splits="84" swing="8.4057"/>
<f i="20" n="caller_terms" m="idf of task terms the body&apos;s best-covering callers use and it lacks" splits="74" swing="6.7704"/>
<f i="21" n="error_type" m="the task&apos;s error-type names the body uses, each 1 / ln(2 + bodies using it)" splits="40" swing="4.9961"/>
<f i="22" n="nested" m="1 when the row starts inside another function or method row of the neighbourhood (same file, after its first line, by its last)" splits="50" swing="4.8416"/>
<f i="23" n="n_inner" m="ln(1 + neighbourhood rows of the same file inside this function or method row)" splits="87" swing="4.4509"/>
<f i="24" n="twin_files" m="ln(1 + other files of the neighbourhood holding a row of the same leaf name)" splits="17" swing="0.6693"/>
<f i="25" n="twin_otherdir" m="1 when one of those files is in another directory" splits="7" swing="0.6655"/>
… [12174 more display lines; full output is 201118 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --for='who calls `rankGraphTeleport`'`

*A --for question that names its symbol in backticks and asks a call-graph question is ROUTED: the verb it asks for answers (here --callers), under a <route> row: kind=, the verb it ran, complete=not-proven, next= the unrouted --for call; a reason the row names (why=) also brings page 1 of the --for answer (page1=1).*

**wall time: 14.35s**

`````
<!-- ripwire callers schema=ripwire.callers/v1: 1-hop CALLERS of of= (defs= matched, count= distinct symbols): <s t= n= p=>. window: shown= total= capped= (capped=1 cut). counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. hop_tested=/hop_untested=. set=floor why=K:N unproven=: at least these, N sites of kind K unproven. <s sites_at=>: its leaf-name calls not proven elsewhere, as [file:]line (p=: def line, default file); not proof each binds. <def ix= t= sc= p=>: defs= groups: definition, then tied declarations (same ix=). sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. next=: the one pasteable follow-up. route from=for kind=who-calls|where-used|direct-radius|transitive verb= task= complete=not-proven next=: this ranked-lens question (task=) was answered by verb= alone, kind= read from its wording; a verb lists call edges and definitions only, so registrations, closures, class installs, macro aliases and declined calls are not in it; next= is the ranked lens answer, unrouted. route warn=1 why=: evidence this answer misses something a fold cannot list (macro:FILE:LINE a #define naming it; macro-row:NAME a caller that is a macro, whose callers are not listed; twin-defs:N same-stem definitions; value-hop:N:NAME a caller whose own callers are a floor; target-floor the symbol's callers are a floor, it is called through a slot; text-gap-capped:N / grep-capped the text-only list is cut; kind: no check ran); absent = none found, never proof of completeness. text_only n= capped=1: N files name the symbol as a whole word and no row above lists them (macro aliases, strings, shell, a call the resolver declined); text evidence, not resolved edges; capped=1: only the first 16 are listed. tx p=FILE:LINE: a text-only file and its first whole-word line. route page1=1: the first page of the ranked lens answer follows as this root's last child <ctx>, its legend inside, its next= the second page. bodies of=key: the definition body of each symbol the question names in backticks (at most 2), b t= l= p= n= as expand prints it, no callee rows, whole up to 4000 B (longer: truncated=1 lines= next=). -->
<callers schema="ripwire.callers/v1" of="rankGraphTeleport" defs="1" count="7" root="." hop_tested="0" hop_untested="7" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" next="--uses=rankGraphTeleport" set="floor" why="degraded">
<route from="for" kind="who-calls" verb="--callers=rankGraphTeleport" task="who calls `rankGraphTeleport`" complete="not-proven" warn="1" why="grep-capped" page1="1" next="--for='who calls `rankGraphTeleport`' --no-verb-route"/>
<text_only n="15">
<tx p="bench/capsweep/capsweep.py:173"/>
<tx p="bench/capsweep/screen.tsv:12"/>
<tx p="bench/capsweep/sweep.tsv:3"/>
<tx p="bench/nestcal/r1-2026-08-07/post-ripwire-src.tsv:651"/>
<tx p="bench/nestcal/r1-2026-08-07/pre-ripwire-src.tsv:651"/>
<tx p="bench/recalleval/labels_ranking.tsv:49"/>
<tx p="bench/recalleval/snapshot.mdpack:1706"/>
<tx p="present/deck5_ripwire_build.js:1269"/>
<tx p="src/cli.h:154"/>
<tx p="src/crossref.h:4309"/>
<tx p="src/didyoumean.h:238"/>
<tx p="src/mcp.h:2895"/>
<tx p="src/mcpverbs.h:6461"/>
<tx p="src/rankcache.h:5"/>
<tx p="src/selectorrefuse.h:7"/>
</text_only>
<def ix="1" t="fn" sc="rw" p="src/graph.h:12538"/>
<s t="fn" n="getIndex" p="src/mcpindex.h:1287" sites_at="1403"/>
<s t="fn" n="rankGraph" p="src/graph.h:12581" sites_at="12585"/>
<s t="fn" n="anchoredLexicalRank" p="src/graph.h:13250" sites_at="13301"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948" sites_at="2068"/>
<s t="fn" n="runEval" p="src/eval.h:171" sites_at="328"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473" sites_at="1487"/>
<s t="fn" n="churnRankedGraph" p="src/main.cpp:1512" sites_at="1526 1527 1541"/>
<bodies of="key" shown="1" total="1" capped="0">
<b t="fn" l="12538" p="src/graph.h" n="rankGraphTeleport">
… [183 more display lines; full output is 18715 bytes on 156 raw line(s)]
</tail>
<!-- ripwire for schema=ripwire.for/v1: bundle=/bodies=/reason= the body posture; d: cx= ccx= complexity, in= callers (absent cx/ccx/in = 0), churn= amp= change, clone= tested= 1, sc= scope, id=p::sc::n; total= shown= capped=1 if cut; task= the query; d pure=1 const/constexpr sig, next= the follow-up to paste; route= name-exact(X)|subtoken+body[:broad|:declined]; confidence=/margin_pct= head score drop (low=flat); callers by=subject of=: the function the subject names (several: the first with callers), on top of the conceptual answer: its callers, s t= n= sc= p=file:line (n=Owner.name folds sc= on a member; sites_at= its calls as [file:]line, sites_total= if cut; via=name by name only), shown= of total=; d=2 rows: their callers (via=name if every path has a by-name hop), shown_d2= of d2= (d2_capped=1 if cut, else 0); capped=1 if cut; floors; next= the radius; FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 6 docs, 3 symbols; doc_mentions=] -->
<!-- page=K of pages=N: this answer-first page; withheld_bytes= row bytes on later pages; continued= the section going on, deferred= sections starting later; next= the next page (the same call); root= the crawl root, p= relative to it; at= this commit; act read= P:L-E ranges of the top rows: Read ALL in ONE turn (parallel ranged Reads); demote: a sigs t with no ptr= is a lower same-file sibling (p= sym= r=), not the answer -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
</callers>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] applyAnswerGrade: the grade did not fit under the page's limit  (verbs_for.h:1065, void (anonymous namespace)::noteGradeOmitted(const GradeFit &, std::string_view, std::size_t) — logged once per site)
`````

## `./build/ripwire . --for='who calls `rankGraphTeleport`' --no-verb-route`

*Same question, never routed: the --for answer itself, answer-first and paged — contrast with the routed run above.*

**wall time: 10.23s**

`````
<ctx task="who calls `rankGraphTeleport`" route="subtoken+body:declined(calls;151-carriers,4-defs)" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="6" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="7000" doc_mentions_capped="1" doc_ment … [line truncated: 275 more bytes on this line]
<callers by="subject" of="rw::rankGraphTeleport" shown="7" total="7" capped="1" d2="55" shown_d2="4" d2_capped="1" windows="1" next_total="104" next="--impact=rw::rankGraphTeleport --format=columnar --limit=104" set="floor" why="degraded">
<s t="fn" n="getIndex" sc="rw" p="src/mcpindex.h:1287" sites_at="1403"/>
<s t="fn" n="rankGraph" sc="rw" p="src/graph.h:12581" sites_at="12585"/>
<s t="fn" n="anchoredLexicalRank" sc="rw" p="src/graph.h:13250" sites_at="13301"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948" sites_at="2068"/>
<s t="fn" n="runEval" sc="rw" p="src/eval.h:171" sites_at="328"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473" sites_at="1487"/>
<s t="fn" n="churnRankedGraph" p="src/main.cpp:1512" sites_at="1526 1527 1541"/>
<s t="fn" n="symbolQueryJson" sc="rw" p="src/mcpverbs.h:800" d="2"/>
<s t="fn" n="forTaskText" sc="rw" p="src/mcpverbs.h:2740" d="2"/>
<s t="fn" n="pathText" sc="rw" p="src/mcpverbs.h:4238" d="2"/>
<s t="fn" n="fetchBody" sc="rw" p="src/mcpverbs.h:6120" d="2"/>
</callers>
<!-- bodies of=key: the definition body of each symbol the question names in backticks (at most 5), b t= l= p= n= as expand prints it, no callee rows, whole up to 120 lines and 4000 B (a longer one is cut: truncated=1 lines= next=, and cap_lines=120 when the LINE cap is what cut it); shown= of total= definitions, capped=1 next= the first not shown; page 1 does not count these bytes -->
<bodies of="key" shown="1" total="1" capped="0">
<skip p="src/graph.h" n="rankGraphTeleport" l="12538" e="12566" bytes="1211" next="--expand=src/graph.h:12538:rankGraphTeleport"/>
</bodies>
<sigs shown="40" total="40" capped="1" past_target="14" docs_dropped="28" docs_after_code="2" files_first="13" next="--for='who calls `rankGraphTeleport`' --signatures-only --token-budget=6700" rseq="1">
<![CDATA[<d l="12538" e="12566" n="rankGraphTeleport" sc="rw" p="src/graph.h" cx="5" ccx="8" in="7" churn="784" amp="1026" r="1" next="--expand=src/graph.h:rankGraphTeleport">
<doc>PageRank with an explicit teleport / personalization vector p (Σp = 1). The prior is name-quali…</doc>inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )</d>
<d l="108" e="112" n="storedDefaultRank" sc="rw::warmsnap" p="src/warmsnap_graph.h" cx="1" in="4" churn="9" amp="48">
<doc>The default map&apos;s PageRank — uniform teleport, the one rank that is a function of the Graph al…</doc>inline std::optional&lt;RankedGraph&gt;&amp; storedDefaultRank() noexcept</d>
src/main.cpp:1512-1551 churnRankedGraph cx=10 ccx=12 in=1 churn=582 amp=774 | inline ChurnRanking churnRankedGraph( const MainDispatch& d )
<d l="2597" e="2601" n="kChurnRankLegend" sc="rw" p="src/serialize.h" churn="557" amp="667" pure="1">inline constexpr const char* kChurnRankLegend = &quot;&lt;!-- rank_by=churn: k= is PageRank re-run with the teleport BIASED by git CHANGE-FREQUENCY over window= &quot; &quot;(a c…</d>
<d l="3061" e="3087" n="churnTeleportWorkspace" sc="rw" p="src/gitmine.h" cx="6" ccx="9" in="1" churn="130" amp="191">inline std::vector&lt;float&gt; churnTeleportWorkspace( const std::vector&lt;std::string&gt;&amp; rootDirs, const IngestResult&amp; ing, const char* since = &quot;18 months ago&quot; … [line truncated: 15 more bytes on this line]
src/pagerank.h:48-49 pageRankDouble sc=rw cx=1 churn=8 amp=40 | PageRankRun pageRankDouble( const sparseCsr<float>& inEdges, std::span<const double> weightedOutDegree, std::span<const double> teleport, std::span<double> rank…
src/mcpverbs.h:511-551 rankByText sc=rw cx=8 ccx=13 in=1 churn=746 amp=787 | inline std::string rankByText( const std::string& root, std::string_view mode, int topK, bool stable = false )
<d l="205" e="205" n="kCompactWhoCallsLegend" sc="rw::answergrade" p="src/answergrade.h" churn="15" amp="38" pure="1">inline constexpr std::string_view kCompactWhoCallsLegend = &quot;</d>
<d l="12581" e="12586" n="rankGraph" sc="rw" p="src/graph.h" cx="2" ccx="1" in="14" churn="784" amp="1033"><doc>uniform-teleport PageRank (the default). A kRankFlagNotNamed unit (model.h) has no edge and a 0 …</doc>inline RankedGraph rankGraph( const Graph&amp; g, float alpha = 0.85f )</d>
… [35 more display lines; full output is 6950 bytes on 40 raw line(s)]
</compose>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 6 docs, 3 symbols; doc_mentions=] -->
<!-- body_form=pointer: no body text on this page; each body is a skip row in its place: l..e its source lines (no e=: unknown), bytes= its size, next= serves it; the page ends where it did -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="rankGraphTeleport" --page-bytes=4000:2`

*Page 2 of the answer-first --for answer cut at 4,000-byte pages: page=/pages= on the root, and what page 1 deferred (here its bodies and syms blocks) arrives here.*

**wall time: 11.05s**

`````
<ctx task="rankGraphTeleport" at="2d6423b14" schema="ripwire.for/v1" est_tokens="875" page="2" pages="2" withheld_bytes="0">
<bodies shown="1" total="1" capped="0">
<b t="fn" l="12538" p="src/graph.h" n="rankGraphTeleport">
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )
{
    PROFILE_SCOPE_DESCRIBE( "rankGraph: PageRank (power iteration)" );
    const std::vector<float> pw = biasPrior( g, p );
    const std::size_t N = pw.size();
    std::vector<double> teleport( pw.begin(), pw.end() );
    std::vector<double> rankDouble( N, 0.0 );
    PageRankRun         run{};   // an N == 0 graph never enters the kernel: { 0, converged } — see PageRankRun
    if( N )
    {
        double teleportMass = 0.0;
        for( const double value : teleport )
        {
            teleportMass += value;
        }
        if( teleportMass > 0.0 )
        {
            const double inverseMass = 1.0 / teleportMass;
            for( double& value : teleport )
            {
                value *= inverseMass;
            }
        }
        run = pageRankDouble( g.inEdges, g.wOutDeg, teleport, rankDouble, PageRankConfig{ .alpha = double( alpha ) } );
    }
    std::vector<float> r( N, 0.f );
    std::transform( rankDouble.begin(), rankDouble.end(), r.begin(), []( double value ) { return float( value ); } );
… [19 more display lines; full output is 2875 bytes on 29 raw line(s)]
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="rankGraphTeleport" --rows=elements`

*The same --for answer with its <sigs> and <tail> rows as XML elements, one per row, instead of the default text lines in one CDATA: the element form the line form decodes to byte for byte.*

**wall time: 7.73s**

`````
<ctx task="rankGraphTeleport" route="name-exact(rankGraphTeleport); anchors: rankGraphTeleport(src/graph.h)" root="." confidence="high" margin_pct="45" at="2d6423b14" doc_mentions="2" schema="ripwire.for/v1" bundle="auto" bodies="1" doc_mentions_capped="1" doc_mentions_total="14" est_tokens="2128" s … [line truncated: 27 more bytes on this line]
<sigs set="exact">
<d l="12538" e="12566" n="rankGraphTeleport" sc="rw" p="src/graph.h" cx="5" ccx="8" in="7" churn="784" amp="1026" r="1" next="--expand=src/graph.h:rankGraphTeleport">
<doc>PageRank with an explicit teleport / personalization vector p (Σp = 1). The prior is name-quality-biased through biasPrior() so all rank modes share one weighting seam; the transition matrix (edges</doc>inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&am … [line truncated: 31 more bytes on this line]
<d l="501" n="The convergence disclosure contract" sc="rank — Personalized PageRank" p="docs/ARCHITECTURE.md" churn="83" amp="227" r="2">#### The convergence disclosure contract</d>
<d l="6809" n="Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`" sc="6. Correctness and quality instruments" p="docs/EVALS.md" churn="1263" amp="1429" r="3">### Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`</d>
</sigs>
<tail total="3" shown="3" capped="0">
<t p="src/graph.h"/>
<t p="docs/ARCHITECTURE.md"/>
<t p="docs/EVALS.md"/>
</tail>
<callers of="rw::rankGraphTeleport" shown="7" total="7" capped="1" d2="55" shown_d2="4" d2_capped="1" windows="1" next_total="104" next="--impact=rw::rankGraphTeleport --format=columnar --limit=104" set="floor" why="degraded">
<s t="fn" n="getIndex" sc="rw" p="src/mcpindex.h:1287" sites_at="1403"/>
<s t="fn" n="rankGraph" sc="rw" p="src/graph.h:12581" sites_at="12585"/>
<s t="fn" n="anchoredLexicalRank" sc="rw" p="src/graph.h:13250" sites_at="13301"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948" sites_at="2068"/>
<s t="fn" n="runEval" sc="rw" p="src/eval.h:171" sites_at="328"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473" sites_at="1487"/>
<s t="fn" n="churnRankedGraph" p="src/main.cpp:1512" sites_at="1526 1527 1541"/>
<s t="fn" n="symbolQueryJson" sc="rw" p="src/mcpverbs.h:800" d="2"/>
<s t="fn" n="forTaskText" sc="rw" p="src/mcpverbs.h:2740" d="2"/>
<s t="fn" n="pathText" sc="rw" p="src/mcpverbs.h:4238" d="2"/>
<s t="fn" n="fetchBody" sc="rw" p="src/mcpverbs.h:6120" d="2"/>
</callers>
<bodies shown="1" total="1" capped="0">
<b t="fn" l="12538" p="src/graph.h" n="rankGraphTeleport">
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )
{
    PROFILE_SCOPE_DESCRIBE( "rankGraph: PageRank (power iteration)" );
… [39 more display lines; full output is 6006 bytes on 29 raw line(s)]
</syms>
<!-- ripwire for schema=ripwire.for/v1: bundle=/bodies=/reason= the body posture; d: cx= ccx= complexity, in= callers (absent cx/ccx/in = 0), churn= amp= change, clone= tested= 1, sc= scope, id=p::sc::n; total= shown= capped=1 if cut; task= the query; d pure=1 const/constexpr sig, next= the follow-up to paste; route= name-exact(X)|subtoken+body[:broad|:declined]; confidence=/margin_pct= head score drop (low=flat); b t= n= p= l= full bodies, c n= l= p= callee signatures (p= if not b's); callers of=: the one function's 1-hop callers, s t= n= sc= p=file:line (n=Owner.name folds sc= on a member; sites_at= its calls as [file:]line, sites_total= if cut; via=name by name only), shown= of total=; d=2 rows: their callers (via=name if every path has a by-name hop), shown_d2= of d2= (d2_capped=1 if cut, else 0); capped=1 if cut; floors; next= the radius; FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 2 docs, 1 symbol; doc_mentions=] [floor: kept 3 of 40] -->
<!-- root= the crawl root, p= relative to it; at= this commit -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="rankGraphTeleport" --bodies=pointer`

*The same --for answer with every body its first page would carry served as the skip row that names it (l..e its source lines, next= the --expand that serves it), the page ending at the row it ended at: off by default, the pointer form a live check is pre-registered to judge.*

**wall time: 7.17s**

`````
<ctx task="rankGraphTeleport" route="name-exact(rankGraphTeleport); anchors: rankGraphTeleport(src/graph.h)" root="." confidence="high" margin_pct="45" at="2d6423b14" doc_mentions="2" schema="ripwire.for/v1" bundle="auto" bodies="1" doc_mentions_capped="1" doc_mentions_total="14" est_tokens="1733" b … [line truncated: 47 more bytes on this line]
<sigs rseq="1" set="exact">
<![CDATA[<d l="12538" e="12566" n="rankGraphTeleport" sc="rw" p="src/graph.h" cx="5" ccx="8" in="7" churn="784" amp="1026" r="1" next="--expand=src/graph.h:rankGraphTeleport">
<doc>PageRank with an explicit teleport / personalization vector p (Σp = 1). The prior is name-quality-biased through biasPrior() so all rank modes share one weighting seam; the transition matrix (edges</doc>inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&am … [line truncated: 31 more bytes on this line]
<d l="501" n="The convergence disclosure contract" sc="rank — Personalized PageRank" p="docs/ARCHITECTURE.md" churn="83" amp="227">#### The convergence disclosure contract</d>
<d l="6809" n="Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`" sc="6. Correctness and quality instruments" p="docs/EVALS.md" churn="1263" amp="1429">### Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`</d>]]>
</sigs>
<tail total="3" shown="3" capped="0">
<![CDATA[src/graph.h
docs/ARCHITECTURE.md
docs/EVALS.md]]>
</tail>
<callers of="rw::rankGraphTeleport" shown="7" total="7" capped="1" d2="55" shown_d2="4" d2_capped="1" windows="1" next_total="104" next="--impact=rw::rankGraphTeleport --format=columnar --limit=104" set="floor" why="degraded">
<s t="fn" n="getIndex" sc="rw" p="src/mcpindex.h:1287" sites_at="1403"/>
<s t="fn" n="rankGraph" sc="rw" p="src/graph.h:12581" sites_at="12585"/>
<s t="fn" n="anchoredLexicalRank" sc="rw" p="src/graph.h:13250" sites_at="13301"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948" sites_at="2068"/>
<s t="fn" n="runEval" sc="rw" p="src/eval.h:171" sites_at="328"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473" sites_at="1487"/>
<s t="fn" n="churnRankedGraph" p="src/main.cpp:1512" sites_at="1526 1527 1541"/>
<s t="fn" n="symbolQueryJson" sc="rw" p="src/mcpverbs.h:800" d="2"/>
<s t="fn" n="forTaskText" sc="rw" p="src/mcpverbs.h:2740" d="2"/>
<s t="fn" n="pathText" sc="rw" p="src/mcpverbs.h:4238" d="2"/>
<s t="fn" n="fetchBody" sc="rw" p="src/mcpverbs.h:6120" d="2"/>
</callers>
<bodies shown="1" total="1" capped="0">
<skip p="src/graph.h" n="rankGraphTeleport" l="12538" e="12566" bytes="1211" next="--expand=src/graph.h:12538:rankGraphTeleport"/>
</bodies>
<!-- syms: leads, not the answer: first 6 shown files' symbols it lacks, p=file:line n=Owner.name; by=name task word, by=callee a head <d> row calls it (via=name name-only, prov=split one arm); name_total= callee_total= files_total= cut by the 3-row, 6-file cap; files= head= if under 6, 8 -->
<syms files="3" head="3" name_total="15">
<y p="src/graph.h:18945" n="graphCountFloorAttrXml" by="name"/>
<y p="src/graph.h:18954" n="graphGaugeClauses" by="name"/>
<y p="src/graph.h:11188" n="buildGraph" by="name"/>
</syms>
<!-- ripwire for schema=ripwire.for/v1: bundle=/bodies=/reason= the body posture; d: cx= ccx= complexity, in= callers (absent cx/ccx/in = 0), churn= amp= change, clone= tested= 1, sc= scope, id=p::sc::n; total= shown= capped=1 if cut; task= the query; d pure=1 const/constexpr sig, next= the follow-up to paste; route= name-exact(X)|subtoken+body[:broad|:declined]; confidence=/margin_pct= head score drop (low=flat); b t= n= p= l= full bodies, c n= l= p= callee signatures (p= if not b's); callers of=: the one function's 1-hop callers, s t= n= sc= p=file:line (n=Owner.name folds sc= on a member; sites_at= its calls as [file:]line, sites_total= if cut; via=name by name only), shown= of total=; d=2 rows: their callers (via=name if every path has a by-name hop), shown_d2= of d2= (d2_capped=1 if cut, else 0); capped=1 if cut; floors; next= the radius; FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 2 docs, 1 symbol; doc_mentions=] [floor: kept 3 of 40] -->
<!-- root= the crawl root, p= relative to it; at= this commit -->
<!-- body_form=pointer: no body text on this page; each body is a skip row in its place: l..e its source lines (no e=: unknown), bytes= its size, next= serves it; the page ends where it did -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="who calls rankGraphTeleport" --answer-grade=off`

*The same who-calls --for answer without the report-only grade: by default its callers block says set="exact" (every caller in the indexed tree) or set="floor" why= (at least these, and which kinds of site are unproven); --answer-grade=off drops the attribute and its legend clause, byte for byte the answer before the grade existed.*

**wall time: 8.96s**

`````
<ctx task="who calls rankGraphTeleport" route="subtoken+body:declined(calls;151-carriers,4-defs)" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="6" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="7000" doc_mentions_capped="1" doc_mentio … [line truncated: 233 more bytes on this line]
<callers by="subject" of="rw::rankGraphTeleport" shown="7" total="7" capped="1" d2="55" shown_d2="4" d2_capped="1" windows="1" next_total="104" next="--impact=rw::rankGraphTeleport --format=columnar --limit=104">
<s t="fn" n="getIndex" sc="rw" p="src/mcpindex.h:1287" sites_at="1403"/>
<s t="fn" n="rankGraph" sc="rw" p="src/graph.h:12581" sites_at="12585"/>
<s t="fn" n="anchoredLexicalRank" sc="rw" p="src/graph.h:13250" sites_at="13301"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948" sites_at="2068"/>
<s t="fn" n="runEval" sc="rw" p="src/eval.h:171" sites_at="328"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473" sites_at="1487"/>
<s t="fn" n="churnRankedGraph" p="src/main.cpp:1512" sites_at="1526 1527 1541"/>
<s t="fn" n="symbolQueryJson" sc="rw" p="src/mcpverbs.h:800" d="2"/>
<s t="fn" n="forTaskText" sc="rw" p="src/mcpverbs.h:2740" d="2"/>
<s t="fn" n="pathText" sc="rw" p="src/mcpverbs.h:4238" d="2"/>
<s t="fn" n="fetchBody" sc="rw" p="src/mcpverbs.h:6120" d="2"/>
</callers>
<sigs shown="40" total="40" capped="1" past_target="14" docs_dropped="28" docs_after_code="2" files_first="13" next="--for='who calls rankGraphTeleport' --signatures-only --token-budget=6700" rseq="1">
<![CDATA[<d l="12538" e="12566" n="rankGraphTeleport" sc="rw" p="src/graph.h" cx="5" ccx="8" in="7" churn="784" amp="1026" r="1" next="--expand=src/graph.h:rankGraphTeleport">
<doc>PageRank with an explicit teleport / personalization vector p (Σp = 1). The prior is name-quali…</doc>inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )</d>
<d l="108" e="112" n="storedDefaultRank" sc="rw::warmsnap" p="src/warmsnap_graph.h" cx="1" in="4" churn="9" amp="48">
<doc>The default map&apos;s PageRank — uniform teleport, the one rank that is a function of the Graph al…</doc>inline std::optional&lt;RankedGraph&gt;&amp; storedDefaultRank() noexcept</d>
src/main.cpp:1512-1551 churnRankedGraph cx=10 ccx=12 in=1 churn=582 amp=774 | inline ChurnRanking churnRankedGraph( const MainDispatch& d )
<d l="2597" e="2601" n="kChurnRankLegend" sc="rw" p="src/serialize.h" churn="557" amp="667" pure="1">inline constexpr const char* kChurnRankLegend = &quot;&lt;!-- rank_by=churn: k= is PageRank re-run with the teleport BIASED by git CHANGE-FREQUENCY over window= &quot; &quot;(a c…</d>
<d l="3061" e="3087" n="churnTeleportWorkspace" sc="rw" p="src/gitmine.h" cx="6" ccx="9" in="1" churn="130" amp="191">inline std::vector&lt;float&gt; churnTeleportWorkspace( const std::vector&lt;std::string&gt;&amp; rootDirs, const IngestResult&amp; ing, const char* since = &quot;18 months ago&quot; … [line truncated: 15 more bytes on this line]
src/pagerank.h:48-49 pageRankDouble sc=rw cx=1 churn=8 amp=40 | PageRankRun pageRankDouble( const sparseCsr<float>& inEdges, std::span<const double> weightedOutDegree, std::span<const double> teleport, std::span<double> rank…
src/mcpverbs.h:511-551 rankByText sc=rw cx=8 ccx=13 in=1 churn=746 amp=787 | inline std::string rankByText( const std::string& root, std::string_view mode, int topK, bool stable = false )
<d l="205" e="205" n="kCompactWhoCallsLegend" sc="rw::answergrade" p="src/answergrade.h" churn="15" amp="38" pure="1">inline constexpr std::string_view kCompactWhoCallsLegend = &quot;</d>
<d l="12581" e="12586" n="rankGraph" sc="rw" p="src/graph.h" cx="2" ccx="1" in="14" churn="784" amp="1033"><doc>uniform-teleport PageRank (the default). A kRankFlagNotNamed unit (model.h) has no edge and a 0 …</doc>inline RankedGraph rankGraph( const Graph&amp; g, float alpha = 0.85f )</d>
src/graph.h:12529-12534 RankedGraph sc=RankedGraph churn=784 amp=1019 | struct RankedGraph
src/graph.h takeRank
src/graph.h:12497-12521 biasPrior
src/main.cpp:1473-1510 churnDecayRanking
… [44 more display lines; full output is 6987 bytes on 50 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 6 docs, 3 symbols; doc_mentions=] -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --defs=rankGraphTeleport --lookup-stop=off`

*The same --defs answer without the stop page: by default an answer graded set="exact" says so in stop= on its root (every definition of the name is a row here) and drops next=; --lookup-stop=off serves it byte for byte as before.*

**wall time: 3.10s**

`````
<!-- ripwire defs schema=ripwire.defs/v1: per <name q= defs=> the parsed definitions the name binds (defs= groups; a prototype with its definition is one): <d n= t= p= sel= lang= class=source|test in=>, sel= binds that one alone in any SYM verb, in= distinct callers (a floor); source first, then in=, then path. root=: p= relative to it. <d in=N>: N callers in the index (absent: not measured). d e=: last line. d by=: its callers in other non-test files when 1-6, file:L name. name set=exact: every parsed definition the name binds is a row here. d sig=: the signature up to the body, cut past 90 B with an ellipsis. -->
<defs schema="ripwire.defs/v1" root=".">
<name q="rankGraphTeleport" defs="1" set="exact">
<d n="rankGraphTeleport" t="fn" p="src/graph.h:12538" sel="rankGraphTeleport" lang="cpp" class="source" in="7" e="12566" by="src/eval.h:171 runEval, src/main.cpp:1473 churnDecayRanking, src/mcpindex.h:1287 getIndex, src/main.cpp:1512 churnRankedGraph, src/main.cpp:1948 runDefaultMap" sig="inline Ran … [line truncated: 100 more bytes on this line]
</name>
</defs>
`````

## `./build/ripwire . --for='Where is `rankGraphTeleport` defined?' --qsubject=off`

*The same where-defined question with the subject reading off: by default the question's subject is read from its words (subject= on the root) and a plain where-defined question is answered by the defs verb; --qsubject=off prints no subject= and routes as before.*

**wall time: 8.20s**

`````
<ctx task="Where is `rankGraphTeleport` defined?" route="name-exact(`rankGraphTeleport`); anchors: `rankGraphTeleport`(syntax)" root="." at="2d6423b14" schema="ripwire.for/v1" shape="tiny" stop="exact: every definition of rankGraphTeleport in the indexed tree, with its lines. Nothing more to find."  … [line truncated: 67 more bytes on this line]
<!-- root= is the crawl root; p= below is RELATIVE to it (single-root only; absent => p= is ingest's own path, unchanged); at=this commit(+dirty). weak="1" [cut: doc_mentions_capped="1" doc_mentions_total="14" — an indexing cap dropped content not shown here] est_tokens= prices this bundle in tokens -->
<!-- lookup page (a named location): each sigs line is P:L-E N, a definition (path:first-last line, name), best first; a definition of the named symbol adds | SIG, its signature up to the body (cut with an ellipsis past 90 B); stop= says every definition of the named symbol is a line here -->
<sigs shown="3" total="3" set="exact">
<![CDATA[src/graph.h:12538-12566 rankGraphTeleport | <doc>PageRank with an explicit teleport / personalization vector p (Σp = 1). The prior is…
docs/ARCHITECTURE.md:501 The convergence disclosure contract
docs/EVALS.md:6809 Wave-2 adversarial verification (2026-08-19) — six probes against `aa97c9e`]]>
</sigs>
<edges shown="3" total="3">
<![CDATA[calls src/infra/profileScope.h:1282 PROFILE_SCOPE_DESCRIBE, src/pagerank.cpp:99 pageRankDouble, src/infra/profileScope.h:1296 PROFILE_SCOPE_DESCRIBE]]>
</edges>
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="tree-sitter parse of a source file" --adaptive`

*Cut the result at the relevance cliff (Adaptive-k) — on this flat ranking nothing is cut (`sigs shown="40" total="40"`). The cut's own legend note is not on this default page 1: the core legend (1 KiB) ends before it, and the same call with --legend=last prints it.*

**wall time: 7.19s**

`````
<ctx task="tree-sitter parse of a source file" route="subtoken+body" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="1" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="10000" est_tokens="4631" page="1" pages="2" withheld_bytes="10634" co … [line truncated: 156 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="7" docs_dropped="28" files_first="5" next="--for='tree-sitter parse of a source file' --signatures-only --adaptive --token-budget=5600" rseq="1">
<![CDATA[src/pythonrunner.h:28-63 topLevelEvidence sc=rw::pythonrunner cx=4 ccx=3 in=2 churn=5 amp=15 r=1 next=--expand=src/pythonrunner.h:topLevelEvidence | inline bool topLevelEvidence( std::string_view source, const TSLanguage* language, const Predicate& predicate )
<d l="46" e="46" n="kDefaultMaxFileBytes" sc="rw" p="src/ingest.h" churn="81" amp="221" pure="1"><doc>The crawl&apos;s per-file byte ceiling. A text file larger than this is skipped: at this size it is o…</doc>constexpr std::size_t kDefaultMaxFileBytes = 4u * 1024u * 1024u</d>
<d l="947" e="947" n="kParseTreeBytesPerSourceByte" p="src/ingest_parsepool.h" churn="86" amp="220" pure="1"><doc>The tree term, one worker, single-file corpora, peak at the pool join minus the empty run&apos;s (MEM…</doc>inline constexpr std::uint64_t kParseTreeBytesPerSourceByte = 80</d>
src/ingest_sidecap.h:1427-1435 parseTree cx=1 in=5 churn=207 amp=401 tested=1 | TSTree* parseTree( TSParser* parser, std::string_view src )
src/verbs_doctor.h:593-668 doctorProbeGrammars cx=7 ccx=17 in=1 churn=52 amp=156 | inline DoctorGrammarProbe doctorProbeGrammars()
src/forselfhook.h:528-566 SourceReader sc=SourceReader churn=14 amp=20 r=6 mem=parsed | class SourceReader
src/ingest_declwrap.h:73-105 ParsedMemo sc=ParsedMemo churn=3 amp=10 r=7 mem=operator= | struct ParsedMemo
src/ingest_crawl.h:104-238 kLangTable churn=95 amp=234 pure=1 | constexpr std::array<LangEntry, 58> kLangTable =
src/forselfhook.h:139-153 ParsedFile::ParsedFile cx=2 ccx=1 churn=14 amp=20 | explicit ParsedFile( std::string bytes ) : m_bytes( std::move( bytes ) )
src/forselfhook.h:136-178 ParsedFile sc=ParsedFile churn=14 amp=20 r=10 mem=operator=,usable,root,text | class ParsedFile
src/ingest_declwrap.h:85-104 ParsedMemo::treeOf
src/model.h:2525-2540 FileHealth
src/ingest.h AstWalk
src/ingest_sidecap.h astroFenceTailIsBlank
src/ingest_parsepool.h kParseWorkerFixedBytes
src/slice.h:308-343 SliceScan
src/slicediff.h:386-459 sliceAtRev
src/ingest_astquery.h:2162-2191 collectGatedLocalNames
src/jsrunner.h:927-978 scanModule
src/ingest.h kMaxKotlinStringNestDepth
src/pythonrunner.h:87-97 hasMainGuard
src/slice.h DisclosureWhy
src/ingest_names.h:223-227 hasPhantomScopeSeparator
src/ingest_crawl.h jsonNestsTooDeep
src/ingest_astquery.h astQueryOneFile
src/ingest.h kMaxYamlNestDepth
src/ingest_astquery.h spanTiersOfFiles
src/ingest_parsepool.h parsePoolSizing
… [94 more display lines; full output is 9966 bytes on 113 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [adaptive: kept 40 of 40 - no relevance cliff (broad query saturates the score); capped at the ceiling] [doc mentions: 1 doc, 1 symbol; doc_mentions=] -->
<!-- body_form=pointer: no body text on this page; each body is a skip row in its place: l..e its source lines (no e=: unknown), bytes= its size, next= serves it; the page ends where it did -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="why does src/lexical.h chooseForRanker pick name-exact BM25"`

*Mention anchoring (default-on): a path and a Symbol literally named in the task get lifted; the header says what anchored.*

**wall time: 11.26s**

`````
<ctx task="why does src/lexical.h chooseForRanker pick name-exact BM25" route="subtoken+body" root="." confidence="low" margin_pct="0" at="2d6423b14" mention_anchored="3" doc_mentions="2" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="10000" doc_mentions_cap … [line truncated: 284 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="13" docs_dropped="26" docs_after_code="2" next="--for='why does src/lexical.h chooseForRanker pick name-exact BM25' --signatures-only --token-budget=6400" rseq="1">
<![CDATA[<d l="2071" e="2077" n="lexicalScoresNameExactRanked" sc="rw" p="src/lexical.h" cx="1" in="4" churn="106" amp="184" r="1" next="--expand=src/lexical.h:lexicalScoresNameExactRanked">
<doc>The name-exact ranker AS THE RETRIEVAL LENS SERVES IT: whole-name BM25 plus the definition-over-…</doc>inline std::vector&lt;float&gt; lexicalScoresNameExactRanked( const IngestResult&amp; ing, std::string_view query, const std::vector&lt;float&gt;* symbolScoreMul )</d>
<d l="158" e="169" n="printEvalRankerNote" sc="rw" p="src/eval.h" cx="1" in="1" churn="18" amp="52"><doc>P11.12: the interpretive footer for --eval&apos;s ranker table, pulled into its own function so the 9…</doc>inline void printEvalRankerNote()</d>
<d l="197" e="197" n="kWeakLexicalScoreThreshold" sc="rw" p="src/lexical.h" churn="106" amp="180" pure="1"><doc>calling agent knows to reformulate rather than trust the ranking. Calibrated empirically (2026-0…</doc>inline constexpr float kWeakLexicalScoreThreshold = 1.0f</d>
<d l="2935" e="3050" n="chooseForRanker" sc="rw" p="src/lexical.h" cx="19" ccx="24" in="6" churn="106" amp="186">
<doc>QSUBJECT: one of the question-subject binders card S1 lists; the single place is now questionsub…</doc>inline RouteChoice chooseForRanker( const IngestResult&amp; ing, std::string_view query )</d>
src/eval.h:716-795 runEvalRetrieval sc=rw cx=7 ccx=10 in=1 churn=18 amp=52 | inline int runEvalRetrieval( const IngestResult& ing, const Graph& g )
src/subjectanchor.h:1143-1180 chooseSubjectRouteUnchecked sc=rw cx=14 ccx=11 in=1 churn=57 amp=61 | inline SubjectRoute chooseSubjectRouteUnchecked( const IngestResult& ing, const Graph& g, std::string_view task, bool servesBodiesAndCallers )
src/serialize.h:7432-7445 candidatesRootTag sc=rw cx=5 ccx=4 in=1 churn=557 amp=668 | inline std::string candidatesRootTag( std::size_t keep, std::size_t corpusCount, const CandidateProvenance& prov )
src/subjectanchor.h:1503-1520 chooseSubjectRoute sc=rw cx=6 ccx=5 in=3 churn=57 amp=63 | inline SubjectRoute chooseSubjectRoute( const IngestResult& ing, const Graph& g, std::string_view task, bool servesBodiesAndCallers )
src/lexical.h:1768-1928 lexicalScoresNameExactTiered sc=rw cx=40 ccx=68 in=2 churn=106 amp=182 | inline std::vector<float> lexicalScoresNameExactTiered( const IngestResult& ing, std::string_view query, const std::vector<float>* symbolScoreMul )
src/naminglens.h:803-807 NameCorpusStats sc=NameCorpusStats churn=24 amp=63 | struct NameCorpusStats
src/subjectanchor.h routeAnchorFallThrough
src/eval.h:1089-1190 runEvalMined
src/infra/namesplit.h:48-63 hasIdentifierShape
src/packtask.h:54-105 LensRanking
src/subjectanchor.h:1447-1499 applyAnchorHonesty
src/skilleval.h:687-972 runEvalSkills
src/lexical.h Bm25Params
src/eval.h:171-380 runEval
src/lexical.h bm25ImpactBound
src/lexical.h kMaxAnchorDefs
src/lexindex.h:31-31 kLexWeightDoc
src/lexical.h lexicalScoresTiered
src/lexical.h:1931-1934 lexicalScoresNameExact
src/lexical.h isNameExactRouteTag
src/lexical.h LexMatchTfTable::foldRowInto
src/exemplar.h:351-365 hedgeOffTaskPick
… [74 more display lines; full output is 9990 bytes on 91 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [mention anchor: 1 file + 2 symbols; mention_anchored=] [doc mentions: 2 docs, 1 symbol; doc_mentions=] -->
<!-- body_form=pointer: no body text on this page; each body is a skip row in its place: l..e its source lines (no e=: unknown), bytes= its size, next= serves it; the page ends where it did -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="why does src/lexical.h chooseForRanker pick name-exact BM25" --no-mention-boost`

*Same task with the anchor disabled — the contrast the flag exists for.*

**wall time: 13.61s**

`````
<ctx task="why does src/lexical.h chooseForRanker pick name-exact BM25" route="subtoken+body" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="2" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="10000" doc_mentions_capped="1" doc_mentions_ … [line truncated: 256 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="12" docs_dropped="29" sigs_next="--for='why does src/lexical.h chooseForRanker pick name-exact BM25' --signatures-only --no-mention-boost --token-budget=6100" next="--expand=src/eval.h:716:runEvalRetrieval" rseq="1">
<![CDATA[<d l="2071" e="2077" n="lexicalScoresNameExactRanked" sc="rw" p="src/lexical.h" cx="1" in="4" churn="106" amp="184" r="1" next="--expand=src/lexical.h:lexicalScoresNameExactRanked">
<doc>The name-exact ranker AS THE RETRIEVAL LENS SERVES IT: whole-name BM25 plus the definition-over-…</doc>inline std::vector&lt;float&gt; lexicalScoresNameExactRanked( const IngestResult&amp; ing, std::string_view query, const std::vector&lt;float&gt;* symbolScoreMul )</d>
<d l="158" e="169" n="printEvalRankerNote" sc="rw" p="src/eval.h" cx="1" in="1" churn="18" amp="52"><doc>P11.12: the interpretive footer for --eval&apos;s ranker table, pulled into its own function so the 9…</doc>inline void printEvalRankerNote()</d>
src/eval.h:716-795 runEvalRetrieval sc=rw cx=7 ccx=10 in=1 churn=18 amp=52 | inline int runEvalRetrieval( const IngestResult& ing, const Graph& g )
<d l="1143" e="1180" n="chooseSubjectRouteUnchecked" sc="rw" p="src/subjectanchor.h" cx="14" ccx="11" in="1" churn="57" amp="61">
<doc>The route the subject reading picks, before the CONFIDENCE-ANCHOR check. `servesBodiesAndCallers…</doc>inline SubjectRoute chooseSubjectRouteUnchecked( const IngestResult&amp; ing, const Graph&amp; g, std::string_view task, bool servesBodiesAndCallers )</d>
src/lexical.h:197-197 kWeakLexicalScoreThreshold sc=rw churn=106 amp=180 pure=1 | inline constexpr float kWeakLexicalScoreThreshold = 1.0f
src/serialize.h:7432-7445 candidatesRootTag sc=rw cx=5 ccx=4 in=1 churn=557 amp=668 | inline std::string candidatesRootTag( std::size_t keep, std::size_t corpusCount, const CandidateProvenance& prov )
src/subjectanchor.h:1503-1520 chooseSubjectRoute sc=rw cx=6 ccx=5 in=3 churn=57 amp=63 | inline SubjectRoute chooseSubjectRoute( const IngestResult& ing, const Graph& g, std::string_view task, bool servesBodiesAndCallers )
src/lexical.h:1768-1928 lexicalScoresNameExactTiered sc=rw cx=40 ccx=68 in=2 churn=106 amp=182 | inline std::vector<float> lexicalScoresNameExactTiered( const IngestResult& ing, std::string_view query, const std::vector<float>* symbolScoreMul )
src/naminglens.h:803-807 NameCorpusStats sc=NameCorpusStats churn=24 amp=63 | struct NameCorpusStats
src/subjectanchor.h:1273-1292 routeAnchorFallThrough sc=rw cx=5 ccx=5 in=1 churn=57 amp=61 | inline RouteChoice routeAnchorFallThrough( std::string_view query, const RouteChoice& anchored )
src/eval.h:1089-1190 runEvalMined
src/infra/namesplit.h:48-63 hasIdentifierShape
src/packtask.h:54-105 LensRanking
src/subjectanchor.h:1447-1499 applyAnchorHonesty
src/skilleval.h:687-972 runEvalSkills
src/lexical.h Bm25Params
src/lexical.h:2935-3050 chooseForRanker
src/eval.h:171-380 runEval
src/lexical.h bm25ImpactBound
src/lexical.h kMaxAnchorDefs
src/lexindex.h:31-31 kLexWeightDoc
src/lexical.h:1681-1737 lexicalScoresTiered
src/lexical.h:1931-1934 lexicalScoresNameExact
src/lexical.h isNameExactRouteTag
src/lexical.h LexMatchTfTable::foldRowInto
src/exemplar.h:351-365 hedgeOffTaskPick
… [79 more display lines; full output is 9985 bytes on 96 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 2 docs, 1 symbol; doc_mentions=] -->
<!-- body_form=pointer: no body text on this page; each body is a skip row in its place: l..e its source lines (no e=: unknown), bytes= its size, next= serves it; the page ends where it did -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --lego=Vehicle`

*Interface -> implementors view: every existing impl of the named interface; the method contract is extracted for the C-family/Java/TS/Python tiers — for a Rust trait (this fixture) it discloses caveat="not-extracted-for-lang" rather than an empty list.*

**wall time: 3.21s**

`````
<ctx schema="ripwire.lego/v1" root=".">
<!-- ripwire lego schema=ripwire.lego/v1: ONE interface/base type: <iface n= p= defs= implementors=>, its <m> method contract, every implementor. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. methods=0 caveat=not-extracted-for-lang: no <m> contract read for this language. -->
<lego graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1">
<iface n="Vehicle" p="test/legofix/vehicle.rs" methods="0" caveat="not-extracted-for-lang" defs="1" implementors="2">
<impl n="Car" p="test/legofix/vehicle.rs:12"/>
<impl n="Bike" p="test/legofix/vehicle.rs:13"/>
</iface>
</lego>
</ctx>
`````

## `./build/ripwire . --exemplar="format byte sizes for humans"`

*The repo's best-in-class instance to imitate before writing new code (picked by ROLE).*

**wall time: 3.13s**

`````
<!-- ripwire exemplar schema=ripwire.exemplar/v1: the best-in-class instance of kind= for the task, chosen by role: n= p= in= ccx= tested=, <bodies>
<b> to imitate. window: shown= total= capped= (capped=1 cut). root=: p= relative to it. candidates=N: instances of kind= under the ccx ceiling the pick was ranked from. low_confidence=1: weak task-to-kind match, fell back to fn unless off_task=1; pass a kind (fn|method|class...). b t= l=: the body's … [line truncated: 25 more bytes on this line]
<exemplar schema="ripwire.exemplar/v1" kind="fn" candidates="25317" n="kindIs" p="src/infra/nodekind.h:46" in="490" ccx="3" root="." tested="1" low_confidence="1">
<bodies shown="1" total="1" capped="0">
<b t="fn" l="46" p="src/infra/nodekind.h" n="kindIs">
<![CDATA[template< std::size_t N >
inline bool kindIs( const char* t, const char ( &lit )[N] ) noexcept
{
    for( std::size_t i = 0; i < N; ++i )   // N includes lit's NUL — comparing it is what makes this equality, not a prefix test
    {
        if( t[i] != lit[i] )
        {
            return false;
        }
    }
    return true;
}]]></b></bodies></exemplar>
`````

## `./build/ripwire . --help-task="calls(runDefaultMap, rankGraphTeleport)"`

*Deterministic enhanced help: a closed claim in the task is a structured shape, so the router recommends the ONE command that answers it (--verify) with the evidence behind the pick. Advice only — nothing executes.*

**wall time: 3.99s**

`````
<!-- ripwire help-task schema=ripwire.help-task/v1: which verb answers this task: status=recommend|abstain confidence= score= margin=, <facts> the evidence. choice intent= skill= reason=: the route matched, the skill owning it, the evidence in words. git=/dirty=: the root is a git repo / its tree differs from HEAD (the stamp's +dirty). trace=1: the task text has a stack/sanitizer trace shape; it routes to from-trace. resolved_symbols=N: indexed names the task NAMES; a bare short/common word needs backticks or F(). -->
<task-route schema="ripwire.help-task/v1" status="recommend" confidence="high" score="100" margin="100">
<facts git="1" dirty="0" trace="0" resolved_symbols="2"/>
<choice intent="verify-claim" skill="ripwire-navigate" reason="closed claim grammar" score="100">
<run>ripwire &apos;.&apos; --verify=&apos;calls(runDefaultMap, rankGraphTeleport)&apos;</run>
</choice>
</task-route>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````

## `./build/ripwire . --help-task="write a cheerful release announcement"`

*The honest half of the contract: a task with no ripwire-shaped evidence ABSTAINS with zero commands rather than guessing.*

**wall time: 4.39s**

`````
<!-- ripwire help-task schema=ripwire.help-task/v1: which verb answers this task: status=recommend|abstain confidence= score= margin=, <facts> the evidence. next=: the one pasteable follow-up. git=/dirty=: the root is a git repo / its tree differs from HEAD (the stamp's +dirty). trace=1: the task text has a stack/sanitizer trace shape; it routes to from-trace. resolved_symbols=N: indexed names the task NAMES; a bare short/common word needs backticks or F(). -->
<task-route schema="ripwire.help-task/v1" status="abstain" confidence="none" score="0" margin="0" next="--for='write a cheerful release announcement'">
<facts git="1" dirty="0" trace="0" resolved_symbols="0"/>
</task-route>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````

## `./build/ripwire . --recall="quality delta gating exit codes"`

*Most relevant DOCS' full bodies (markdown only) — recall what is already written down.*

**wall time: 2.94s**

`````
ripwire recall — "quality delta gating exit codes" — 171 relevant of 418 document files, best-first — total=171 shown=6 capped=1 truncated=5 generated_demoted=2 generated_demoted_paths="docs/TUNING.md,docs/LIMITS.md" max_tokens=8000 share_bytes=2813 est_tokens=5445

━━ changelog.d/qd-precision.md  (relevance 22.804) ━━  [sections: 1 of 1, section-granular; whole doc 1706 B; lines="1-15"]
### Fixed — `--quality-delta` stops counting docstrings as code and stops gating on decorated thin-forwarder families

Two misfires from one agent session (adding a parameter to one `@mcp.tool()` function). First, the verbosity kind counted a
Python docstring as code, so a row at bar 60 pushed the agent to cut the docstring. Docstrings are now left out like comments:
Python docstrings (a nested def's too), Ruby `=begin`/`=end`, Lua `--[[ ]]`, Elixir `@moduledoc`/`@doc`/`@typedoc` heredocs,
Clojure docstrings and `;` comments. The C family's `///`, `//!` and `/** */` already counted as comments, and a test now pins
22 languages and file types (CUDA and Metal included). Second, six gating duplication rows paired the tool with its sibling
forwarders. When every member of a group carries a decorator, annotation, attribute or registration macro, its body is one or
two statements that only pass arguments to functions the repository defines, and no member's callees are a subset of
another's, the group is reported minor with `why="thin forwarders, different targets"`. The row still prints. Measured on
50 commit ranges of four repositories (ripwire, fmt, hono, textual) against the previous binary: all 178 clone rows are kept
unchanged (none lost, none demoted) and exit codes are identical. Only textual has Python verbosity rows: 111 change value, 20
fall under the bar and leave the report, and gating verbosity rows go from 22 to 18 (7 stop gating and 3 start; each flip
follows the code-line count once docstrings are left out). On the reproduction fixture (code-review-graph, one parameter added
to an `@mcp.tool()` function) gating goes from 7 rows to 0. Gate: test/qdprecisioncheck.sh.


━━ docs/REFERENCE_GUIDE.md  (relevance 21.635) ━━  [sections: 2 of 12 selected (27 in doc), section-granular; whole doc 44566 B; lines="405-417,418-425"; dropped_by_budget=10]
#### 6.2 Exit codes

This is the part to wire into a script.

| Code | Meaning |
| --- | --- |
| 0 | The command completed. |
| 1 | The command refused the request. A refusal names the reason on stderr. When `--callers`, `--callees`, `--uses`, `--impact` or `--path` refuse a selector that matches no indexed definition, they also print an answer on stdout: the verb's element with `found="0"` and the name to retry with. |
| 2 | A policy gate fired: `--arch` found a layering violation, `--scan-skill` found a CRITICAL, `--quality-delta` found new debt. |
… [149 more lines, 13904 bytes total]
`````

## `./build/ripwire <scratch>/aux/kbcorpus --recall="field affinity cache line data layout which fields are read together" --top-k=3 --max-tokens=1200`

*The directory-as-knowledge-base pattern: --recall pointed at a 1563829-byte scratch dir of DUMPED TOOL OUTPUT (a git log, this repo's own generated command reference, --help text, an architecture doc, a fabricated JSON access log) instead of a source repo — no index to build, no daemon.*

**wall time: 1.59s**

`````
ripwire recall — "field affinity cache line data layout which fields are read together" — 2 relevant of 2 document files, best-first — total=2 shown=1 capped=1 truncated=1 max_tokens=1200 share_bytes=2040 est_tokens=957

━━ commands.md  (relevance 34.389) ━━  [sections: 1 of 183 selected (210 in doc), section-granular; whole doc 669405 B; lines="3987-3991"; dropped_by_budget=182]  [truncated: 1865 of 7801 bytes]
### `--field-affinity[=STRUCT]`

**Answers:** find fields that are read together but declared far apart — the cache-locality lens the CACHE-LOCALITY lens: which fields are READ TOGETHER but declared FAR APART.

Builds a static field CO-ACCESS affinity graph (one observation per indexed C-family function body) and diffs it against the DECLARED field order and 64-byte cache-line geometry, reusing --layout's LP64 offset model. Bare = every aggregate in the repo, ranked by separation cost; =STRUCT narrows the  … [line truncated: 1355 more bytes on this line]

(capped: 1 of 2 relevant document files omitted — raise --max-tokens/budget_tokens or narrow the query for 1 more (~2548-byte budget))
`````

stderr:

`````
ripwire: redacted 1 secret from emitted context (keyword-gated-secret=1) — pass --no-redact to disable
`````

## `./build/ripwire . --tree`

*File-by-file orientation map (top symbols per file).*

**wall time: 2.29s**

`````
<!-- ripwire tree schema=ripwire.tree/v1: each file with its top 3 symbols by rank, files by best symbol: <file p= symbols=> of <s t= n=>; of files= indexed, files_unlisted= have none. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). symbols_capped=: 1 = cut. root=: p= relative to it. pr_iters=N: PageRank iterations. shown_symbols=: <s> rows printed. next=: the one pasteable follow-up. -->
<tree schema="ripwire.tree/v1" files="5324" files_unlisted="110" shown="80" capped="1" total="5214" has_more="1" next_offset="80" offset="0" limit="0" pr_iters="38" root="." shown_symbols="232" symbols_capped="1" next="--tree --offset=80">
<file p="src/infra/namesplit.h" symbols="15">
<s t="fn" n="isIdentChar"/>
<s t="fn" n="afterLast"/>
<s t="fn" n="anyField"/>
</file>
<file p="src/infra/nodekind.h" symbols="1">
<s t="fn" n="kindIs"/>
</file>
<file p="src/infra/Diagnostics.h" symbols="102">
<s t="macro" n="EXPECTS"/>
<s t="macro" n="RW_ASSUME_"/>
<s t="macro" n="RW_ASSUME_"/>
</file>
<file p="src/model.h" symbols="265">
<s t="fn" n="relForHash"/>
<s t="fn" n="rootRelPath"/>
<s t="fn" n="isStructOrNamedType"/>
</file>
<file p="src/infra/sortutil.h" symbols="33">
<s t="fn" n="runPartition"/>
<s t="fn" n="lowerBoundN"/>
<s t="fn" n="binarySearchN"/>
</file>
<file p="src/ingest_metrics.h" symbols="144">
<s t="fn" n="nodeTextOf"/>
<s t="fn" n="nodeFieldText"/>
<s t="fn" n="tangleKindOf"/>
</file>
… [365 more display lines; full output is 10936 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --html=<scratch>/aux/map2.html`

*Self-contained HTML force-directed call graph.*

**wall time: 11.03s**

`````
(empty)
`````

Artifact written:

`````
  157606 <scratch>/aux/map2.html
`````

## `./build/ripwire . --order=stable --top-k=5`

*Stable (path/id) emit order — provider KV-cache hits across re-runs.*

**wall time: 3.46s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. lens=: attributes another form of this answer serves, withheld here. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<r schema="ripwire.map/v1" root="." pr_iters="38" lens="k,est_tokens">
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw">
</s>
</f>
<f p="src/infra/sortutil.h" layer="infra">
<s t="fn" n="runPartition" sc="search_detail">
<c n="partitionPointBranchless"/>
<c n="partitionPointBisect"/>
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw">
</s>
</f>
<inv listed="5" unlisted="5319">
<entry p="scripts/changelog_assemble.py" n="main">
<c n="repoRoot"/>
<c n="fragmentNames"/>
… [95 more display lines; full output is 11627 bytes on 1 raw line(s)]
</inv>
</r>
<!-- files=5324 symbols=53440 edges=55370 shown=5 est_tokens=4681 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=stable -->
`````


---

# navigate / answer a question

## `./build/ripwire . --around=rankGraphTeleport`

*Ego graph around one symbol — depth 1 BY DEFAULT now (the root's depth= says so): ~6 KB where the 2-hop neighbourhood is ~64 KB on this repo.*

**wall time: 2.90s**

`````
<!-- ripwire around schema=ripwire.around/v1: call neighbourhood of of=: depth= hops, fanout= kept per hop; absent rows lie outside that boundary. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. overloads=N: N same-name defs merged in this row; shown= counts each. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none. f p=: a file; s t= n=: kind, name; c n=: a resolved callee. s k=: rank. -->
<!-- a bound BIT this walk, so raising it would return more: depth_truncated=1 means at least one symbol one hop past depth= is absent; fanout_cut=N means N distinct symbols were dropped by the fanout= cap and appear NOWHERE here (exact, not a floor: a neighbour another hub re-admitted is not counted). Neither attribute is emitted when its bound cut nothing, so absent means that bound did not bind and raising it returns nothing new. The knobs are around-depth=N and around-fanout=K. -->
<!-- files=5324 symbols=53440 edges=55370 shown=12 est_tokens=3116 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.around/v1" root="." of="rankGraphTeleport" depth="1" fanout="32" depth_truncated="1" est_tokens="3116">
<f p="src/graph.h">
<s t="fn" n="rankGraphTeleport" sc="rw" amb="1" k="1.0000">
<c n="biasPrior"/>
<c n="PROFILE_SCOPE_DESCRIBE" prov="split"/>
<c n="PROFILE_SCOPE_DESCRIBE" prov="split"/>
<c n="pageRankDouble"/>
</s>
<s t="fn" n="biasPrior" sc="rw" k="0.5000">
<c n="ASSUME_NO_ALIAS_BUF"/>
</s>
<s t="fn" n="rankGraph" sc="rw" k="0.5000">
<c n="rankGraphTeleport"/>
</s>
<s t="fn" n="anchoredLexicalRank" sc="rw" k="0.5000">
<c n="localityKeyAt"/>
<c n="rankGraphTeleport"/>
<c n="blendMaxNorm"/>
<c n="ASSUME"/>
<c n="NodeId"/>
</s>
</f>
<f p="src/eval.h">
<s t="fn" n="runEval" sc="rw" amb="4" k="0.5000">
<c n="rankFiles"/>
<c n="addRecall"/>
<c n="bm25Seeded"/>
… [172 more display lines; full output is 7702 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --around=rankGraphTeleport --around-depth=2`

*The restoring knob: --around-depth=2 brings back the whole 2-hop neighbourhood (depth="2" on the root) — pay for it only when the 1-hop view was not enough.*

**wall time: 2.96s**

`````
<ctx schema="ripwire.pack-signatures/v1">
<!-- ripwire pack-signatures schema=ripwire.pack-signatures/v1: the ranked map plus <sigs>
<d l= n= sc= pure=> signature rows. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locali … [line truncated: 1576 more bytes on this line]
<!-- t=alias|functype-in-C++-and-.h:alias=using-X=Y(also-templated-or-class-scope)or-namespace-L=lib(defs=X-prints-its-written-target-as-to=),functype=a-typedef-of-a-function-or-function-pointer-type(typedef-void(*F)(int));other-typedefs-read-t=struct -->
<!-- a bound BIT this walk, so raising it would return more: depth_truncated=1 means at least one symbol one hop past depth= is absent; fanout_cut=N means N distinct symbols were dropped by the fanout= cap and appear NOWHERE here (exact, not a floor: a neighbour another hub re-admitted is not counted). Neither attribute is emitted when its bound cut nothing, so absent means that bound did not bind and raising it returns nothing new. The knobs are around-depth=N and around-fanout=K. -->
<!-- files=5324 symbols=53440 edges=55370 shown=163 est_tokens=29288 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r root="." of="rankGraphTeleport" depth="2" fanout="32" depth_truncated="1" fanout_cut="155" est_tokens="30104">
<f p="src/graph.h">
<s t="fn" n="rankGraphTeleport" sc="rw" amb="1" k="1.0000">
<c n="biasPrior"/>
<c n="PROFILE_SCOPE_DESCRIBE" prov="split"/>
<c n="PROFILE_SCOPE_DESCRIBE" prov="split"/>
<c n="pageRankDouble"/>
</s>
<s t="fn" n="biasPrior" sc="rw" k="0.5000">
<c n="ASSUME_NO_ALIAS_BUF"/>
</s>
<s t="fn" n="rankGraph" sc="rw" k="0.5000">
<c n="rankGraphTeleport"/>
</s>
<s t="fn" n="anchoredLexicalRank" sc="rw" k="0.5000">
<c n="localityKeyAt"/>
<c n="rankGraphTeleport"/>
<c n="blendMaxNorm"/>
<c n="ASSUME"/>
<c n="NodeId"/>
</s>
<s t="method" n="localityKeyAt" sc="Graph" k="0.3333">
</s>
<s t="fn" n="buildGraph" sc="rw" amb="29" k="0.3333">
… [2348 more display lines; full output is 72675 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --around=rankGraphTeleport --around-fanout=4`

*The other knob: --around-fanout=4 keeps only the 4 strongest edges per node (default 32) — the same 1-hop depth, a quarter of the rows.*

**wall time: 2.99s**

`````
<!-- ripwire around schema=ripwire.around/v1: call neighbourhood of of=: depth= hops, fanout= kept per hop; absent rows lie outside that boundary. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. f p=: a file; s t= n=: kind, name; c n=: a resolved callee. s k=: rank. -->
<!-- a bound BIT this walk, so raising it would return more: depth_truncated=1 means at least one symbol one hop past depth= is absent; fanout_cut=N means N distinct symbols were dropped by the fanout= cap and appear NOWHERE here (exact, not a floor: a neighbour another hub re-admitted is not counted). Neither attribute is emitted when its bound cut nothing, so absent means that bound did not bind and raising it returns nothing new. The knobs are around-depth=N and around-fanout=K. -->
<!-- files=5324 symbols=53440 edges=55370 shown=5 est_tokens=1404 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.around/v1" root="." of="rankGraphTeleport" depth="1" fanout="4" depth_truncated="1" fanout_cut="7" est_tokens="1404">
<f p="src/graph.h">
<s t="fn" n="rankGraphTeleport" sc="rw" amb="1" k="1.0000">
<c n="biasPrior"/>
<c n="PROFILE_SCOPE_DESCRIBE" prov="split"/>
<c n="PROFILE_SCOPE_DESCRIBE" prov="split"/>
<c n="pageRankDouble"/>
</s>
<s t="fn" n="biasPrior" sc="rw" k="0.5000">
<c n="ASSUME_NO_ALIAS_BUF"/>
</s>
<s t="fn" n="rankGraph" sc="rw" k="0.5000">
<c n="rankGraphTeleport"/>
</s>
<s t="fn" n="anchoredLexicalRank" sc="rw" k="0.5000">
<c n="localityKeyAt"/>
<c n="rankGraphTeleport"/>
<c n="blendMaxNorm"/>
<c n="ASSUME"/>
<c n="NodeId"/>
</s>
</f>
<f p="src/main.cpp">
<s t="fn" n="churnRankedGraph" k="0.5000">
<c n="resolveSinceScope"/>
<c n="defaultWindowLabel"/>
<c n="churnTeleport"/>
… [11 more display lines; full output is 3467 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --callers=rankGraphTeleport`

*Who calls SYM (1-hop in-edges).*

**wall time: 3.24s**

`````
<!-- ripwire callers schema=ripwire.callers/v1: 1-hop CALLERS of of= (defs= matched, count= distinct symbols): <s t= n= p=>. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. hop_tested=/hop_untested=. set=floor why=K:N unproven=: at least these, N sites of kind K unproven. <s sites_at=>: its leaf-name calls not proven elsewhere, as [file:]line (p=: def line, default file); not proof each binds. <def ix= t= sc= p=>: defs= groups: definition, then tied declarations (same ix=). sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. next=: the one pasteable follow-up. -->
<callers schema="ripwire.callers/v1" of="rankGraphTeleport" defs="1" count="7" root="." hop_tested="0" hop_untested="7" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" next="--uses=rankGraphTeleport" set="floor" why="degraded">
<def ix="1" t="fn" sc="rw" p="src/graph.h:12538"/>
<s t="fn" n="getIndex" p="src/mcpindex.h:1287" sites_at="1403"/>
<s t="fn" n="rankGraph" p="src/graph.h:12581" sites_at="12585"/>
<s t="fn" n="anchoredLexicalRank" p="src/graph.h:13250" sites_at="13301"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948" sites_at="2068"/>
<s t="fn" n="runEval" p="src/eval.h:171" sites_at="328"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473" sites_at="1487"/>
<s t="fn" n="churnRankedGraph" p="src/main.cpp:1512" sites_at="1526 1527 1541"/>
</callers>
`````

## `./build/ripwire . --callers=rankGraphTeleport --legend=full`

*The same rows under --legend=full: the default is the compact dialect (one compact comment plus schema="ripwire.callers/v1" on the root), and --legend=full restores the prose legend — every row byte and every completeness attribute (counts_floor=, graph_ambiguous=, next=) identical, ~3 KB more legend. Works on EVERY XML verb.*

**wall time: 2.67s**

`````
<!-- ripwire callers/callees: the 1-hop call hierarchy read off the call graph — the callers form lists symbols that CALL of=; the callees form lists symbols of= itself calls. of= is the selector you passed, defs= how many DEFINITIONS it resolved to (rows UNION every def's neighbours), count= the DISTINCT neighbour symbols (a floor, per counts_floor=), windowed by limit= and offset=. A neighbour that is an indexed function-like #define is a macro row (t="macro", role="macro" on the XML row): the edge crosses a macro expansion, not a plain call — rows carry no role= otherwise. Rows are ordered SOURCE first, then test/bench, then docs; within a tier callers rank by each row's own caller count (most-called first); callees keep path order. hop_tested=/hop_untested= partition count= by the tested= lens below (1-hop, never transitive). tested="1" on a row means an indexed test transitively reaches it over call edges; reached, not asserted (never 0, omitted when it does not). BLIND SPOT the test-gate legend also names: only a CALL EDGE from an INDEXED test symbol counts here, so a shell or CLI-level test running a built binary as a SUBPROCESS is invisible to it and a repo tested that way reads all-untested. Read untested= as no in-process test reaches it, not as no test covers it. next= is the one pasteable follow-up (the uses verb on this selector: the call sites). <def ix=1 t= sc= p=> alone: the ONE defs= group: the definition measured, at file:line, then its tied declarations (same ix); bodyless=1 no body; no row carries of_def. set=exact: the whole caller set in the indexed tree (one definition, every site of the name proven; by-name, framework and outside calls unseen). set=floor why=K:N unproven=: at least these, N sites of kind K unproven. sites_at= on a caller row: its calls of the called LEAF name, bar ones proven elsewhere, as [file:]line (space-separated, ascending; two calls on a line are one site; no file: p='s); p= stays where the caller is DEFINED. Matched by name like the uses verb's call rows, so not proof each binds here; absent when no call there is spelled like it (an aliased import). counts_floor="1" means every count here is a FLOOR, never a total: edges are extracted from source TEXT by NAME. Missing: dynamic dispatch (virtual/interface/duck-typed), a most-vexing-parse declaration with no call expression, a function-pointer/callback bound to more than one function in scope (reassigned, table-indexed, lambda-bound, or address-taken/reference-bound), and a plain-name binding (fp=handler) whose variable type is not PROVABLY a function pointer (a same-file typedef/declarator; a HEADER typedef is missed; auto/template types are read as unpinned, so KEPT). A macro-generated call site is role="macro" only when its name uniquely names an indexed function-like #define (C-family, t="macro"); a shared name stays a plain call, an unindexed macro is no edge. Read a zero as "none found", never as "none exists". graph_ambiguous=/graph_unresolved= are the whole graph's resolver gauge (calls split over several defs / calls whose in-repo defs were all language-filtered), the map header's ambiguous=/unresolved=. graph_unindexed=N is a third gauge: files no grammar could read (the map header's unindexed=), whose calls raise neither gauge above; absent when zero, and so is this sentence. COUNTING UNIT differs by verb: callers, callees, edit-check, graph-query and pr-context counts are DISTINCT SYMBOLS (repeated calls from one caller, and calls to two overloads, collapse into ONE row; multiplicity survives only in the call graph's edge weight). The reach counts (impact's reaches=, pr-context's dependents=) are the size of a transitive reach SET, each symbol counted once. The uses verb counts call SITES, one row per occurrence — a larger count there for the same symbol is these units agreeing, not disagreeing. The map header's edges= is a unit again different — distinct (caller,callee) PAIRS — and that document carries neither this marker nor this clause. -->
<!-- root= on this element is the crawl root every p= below is RELATIVE to (single-root runs only; absent => p= is the path ingest itself used, unchanged). -->
<callers of="rankGraphTeleport" defs="1" count="7" root="." hop_tested="0" hop_untested="7" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" next="--uses=rankGraphTeleport" set="floor" why="degraded">
<def ix="1" t="fn" sc="rw" p="src/graph.h:12538"/>
<s t="fn" n="getIndex" p="src/mcpindex.h:1287" sites_at="1403"/>
<s t="fn" n="rankGraph" p="src/graph.h:12581" sites_at="12585"/>
<s t="fn" n="anchoredLexicalRank" p="src/graph.h:13250" sites_at="13301"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948" sites_at="2068"/>
<s t="fn" n="runEval" p="src/eval.h:171" sites_at="328"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473" sites_at="1487"/>
<s t="fn" n="churnRankedGraph" p="src/main.cpp:1512" sites_at="1526 1527 1541"/>
</callers>
`````

## `./build/ripwire . --callers=DoesNotExist`

*Unknown-symbol REFUSAL shape (exit 1) with a did-you-mean from real edit distance.*

**exit code: 1** — **wall time: 6.46s**

`````
<!-- ripwire callers schema=ripwire.callers/v1: 1-hop CALLERS of of= (defs= matched, count= distinct symbols): <s t= n= p=>. next=: the one pasteable follow-up. found=0: no indexed definition matched the selector, nothing listed or counted (zero = none found, not none exists); exit stays 1. text_hits=N: beside found=0, the name as a whole word on N lines: PLAIN TEXT, never a call or use. text_files=K: the files holding them (<text> rows, at most 20). <text p=FILE:LINE n=N>: one file of that text, its first such line, n= its lines (text, not a call). -->
<callers schema="ripwire.callers/v1" of="DoesNotExist" found="0" text_hits="22" text_files="6" next="--grep=DoesNotExist">
<text p="src/mcpedit.h:200" n="1"/>
<text p="bench/capsweep/capsweep.py:279" n="2"/>
<text p="test/didyoumeancheck.sh:182" n="8"/>
<text p="test/graphqueryrefusecheck.sh:4" n="2"/>
<text p="test/showcase_capture.py:461" n="4"/>
<text p="docs/COMMANDS.md:781" n="5"/>
</callers>
`````

stderr:

`````
ripwire: --callers symbol not found: DoesNotExist (note: the lexical definition scan stopped at its budget, 4096 files or 16 MiB, before reading every file, so this miss is not proof the bytes define nothing; --grep=DoesNotExist lists its text uses)
`````

## `./build/ripwire . --callees=rankGraphTeleport`

*What SYM calls (1-hop out-edges).*

**wall time: 3.18s**

`````
<!-- ripwire callees schema=ripwire.callees/v1: 1-hop CALLEES of of= (defs= matched, count= distinct symbols): <s t= n= p= role= tested=>. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. stdm n= calls=: of declined_calls=, calls named like a standard-type member of their language (C++ container/string/optional/smart pointer, Rust collection/string/Option/Result; n=) on a receiver no rule tied to an in-tree class (Rust: one of an in-tree type no rule typed too: a generic bound, dyn or impl Trait, a type alias, a glob of a glob, a tuple-struct field, a non-plain pattern, behind Option / Result / Rc / Arc / RefCell / Cell / Mutex / RwLock); no edge or row (may be the std member). unres n= calls= more=: called names defined in-tree, yet no edge, row or dc (every def ruled out: other language, the qualifier, a local/indirect call); calls= sites, more= names not shown; not a reach claim. root=: p= relative to it. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. <s tested=1>: a non-test row an indexed test transitively reaches over call edges; reached, not asserted (absent otherwise, never 0). <s asserted=1>: beside tested=1, an ASSERTING test reaches the row (an assertion call in its body or a test-scoped helper it calls; not counted for an anonymous test callback, whose calls belong to its file; not proof it checks this row); absent = none found, never none exists. declined_calls=K: K call sites left unbound, in no count; <dc n= l=|in= p= cands=K via=declined>: one such call SITE (callees: called name, line; callers: calling def, file:line); NOT an edge or a caller/callee claim; cands=K: K in-tree defs it could have meant (K may be 1), the resolver proved none; not a claim this call reaches any of them. dc gate=: builtin or std, a name gate declined it; side, a Ruby call whose in-reach defs answer on the other side of self. next=: the one pasteable follow-up. hop_tested=/hop_untested=: count= split by whether an indexed test reaches the row (in-process calls only). -->
<callees schema="ripwire.callees/v1" of="rankGraphTeleport" defs="1" count="4" root="." hop_tested="3" hop_untested="1" declined_calls="6" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" next="--expand=rankGraphTeleport">
<s t="fn" n="biasPrior" p="src/graph.h:12497"/>
<s t="macro" n="PROFILE_SCOPE_DESCRIBE" p="src/infra/profileScope.h:1282" role="macro" tested="1" asserted="1" prov="split"/>
<s t="macro" n="PROFILE_SCOPE_DESCRIBE" p="src/infra/profileScope.h:1296" role="macro" tested="1" asserted="1" prov="split"/>
<s t="fn" n="pageRankDouble" p="src/pagerank.cpp:99" tested="1" asserted="1"/>
<stdm n="begin,end,size" calls="6"/>
<unres n="transform" calls="1"/>
<dc n="size" l="12542" cands="3" via="declined" gate="std"/>
<dc n="begin" l="12543" cands="7" via="declined"/>
<dc n="end" l="12543" cands="7" via="declined"/>
<dc n="begin" l="12564" cands="7" via="declined"/>
<dc n="end" l="12564" cands="7" via="declined"/>
<dc n="begin" l="12564" cands="7" via="declined"/>
</callees>
`````

## `./build/ripwire . --uses=rankGraphTeleport`

*The resolvable use-sites (call/read/write/import/extends) with file:line; count= is a floor.*

**wall time: 3.18s**

`````
<!-- ripwire uses schema=ripwire.uses/v1: resolvable use-sites of of=: <u role=call|macro|read|write|import|extends|type p=file:line in_id=>. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. <def ix= t= sc= p=>: defs= groups: definition, then tied declarations (same ix=). sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. defs=N: definitions the selector matched; qualify file:name to narrow the call sites. external=1: of= has no definition in the indexed tree under any spelling (stdlib/third-party). count=N: unhedged use-site rows (a floor). -->
<uses schema="ripwire.uses/v1" of="rankGraphTeleport" defs="1" external="0" count="9" root="." graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1">
<def ix="1" t="fn" sc="rw" p="src/graph.h:12538"/>
<u role="call" p="src/mcpindex.h:1403" in_id="src/mcpindex.h::rw::getIndex"/>
<u role="call" p="src/graph.h:12585" in_id="src/graph.h::rw::rankGraph"/>
<u role="call" p="src/graph.h:13301" in_id="src/graph.h::rw::anchoredLexicalRank"/>
<u role="call" p="src/main.cpp:2068" in_id="runDefaultMap"/>
<u role="call" p="src/eval.h:328" in_id="src/eval.h::rw::runEval"/>
<u role="call" p="src/main.cpp:1487" in_id="churnDecayRanking"/>
<u role="call" p="src/main.cpp:1526" in_id="churnRankedGraph"/>
<u role="call" p="src/main.cpp:1527" in_id="churnRankedGraph"/>
<u role="call" p="src/main.cpp:1541" in_id="churnRankedGraph"/>
</uses>
`````

## `./build/ripwire . --graph-query='and(callers(name("rankGraphTeleport"),2),kind(all,fn))'`

*Composable node-set query: functions within 2 caller-hops of rankGraphTeleport.*

**wall time: 2.79s**

`````
<!-- ripwire graph-query schema=ripwire.graph-query/v1: graph-query expression over the symbol graph: <s t= n= p=> matching rows. window: shown= capped= (capped=1 cut). counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. pr_iters=N: PageRank iterations. expr=: the expression as given; count=: symbols it matched (rows page by shown=/total=). -->
<query schema="ripwire.graph-query/v1" expr="and(callers(name(&quot;rankGraphTeleport&quot;),2),kind(all,fn))" count="62" shown="62" capped="0" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" root="." pr_iters="38">
<s t="fn" n="getIndex" p="src/mcpindex.h:1287"/>
<s t="fn" n="anchoredLexicalRank" p="src/graph.h:13250"/>
<s t="fn" n="rankGraph" p="src/graph.h:12581"/>
<s t="fn" n="emitCommunitiesReport" p="src/verbs_report.h:2944"/>
<s t="fn" n="emitCommunityDrill" p="src/verbs_report.h:3105"/>
<s t="fn" n="computeLensRanking" p="src/verbs_for.h:132"/>
<s t="fn" n="dispatchMainBody" p="src/main.cpp:5483"/>
<s t="fn" n="forTaskText" p="src/mcpverbs.h:2740"/>
<s t="fn" n="plainGraphRank" p="src/rankcache.h:72"/>
<s t="fn" n="buildGraphRecorded" p="src/warmsnap_graph.h:592"/>
<s t="fn" n="postCheckJsonBuilt" p="src/mcpedit.h:1123"/>
<s t="fn" n="fetchBody" p="src/mcpverbs.h:6120"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948"/>
<s t="fn" n="runImpact" p="src/verbs_navigate.h:4118"/>
<s t="fn" n="runEvalRetrieval" p="src/eval.h:716"/>
<s t="fn" n="runEvalMined" p="src/eval.h:1089"/>
<s t="fn" n="defaultRank" p="src/warmsnap_graph.h:113"/>
<s t="fn" n="dispatchMcpLine" p="src/mcp.h:1157"/>
<s t="fn" n="runEditVerb" p="src/mcpedit.h:1264"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473"/>
<s t="fn" n="skeletonPage" p="src/forskeleton.h:720"/>
<s t="fn" n="fetchBodyByName" p="src/mcpverbs.h:6043"/>
<s t="fn" n="symbolQueryJson" p="src/mcpverbs.h:800"/>
<s t="fn" n="anchoredFileScore" p="src/eval.h:111"/>
<s t="fn" n="pathText" p="src/mcpverbs.h:4238"/>
<s t="fn" n="analyzeToString" p="src/mcpverbs.h:470"/>
<s t="fn" n="grepHitsJson" p="src/mcpverbs.h:1395"/>
<s t="fn" n="cochangePartnersJson" p="src/mcpverbs.h:1586"/>
… [35 more display lines; full output is 4045 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --external-surface`

*Names referenced but never defined in-corpus (stdlib/third-party surface). The root carries names/shown/capped; the default is a 100-row window now, so total= and a pasteable next= join them when it bites (the explicit --limit form carries the same quintet). The sh BUILTINS (cd/echo/set…) are dropped and COUNTED as builtins_excluded= — grep/sed/git stay, they ARE the surface.*

**wall time: 2.97s**

`````
<!-- ripwire external-surface schema=ripwire.external-surface/v1: names used but never defined in the index: <x n= lang= refs= calls=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). next=: the one pasteable follow-up. names=N: distinct external names (the x rows' total). builtins_excluded=N: sh BUILTIN rows (echo printf cd exit test ...) dropped from names=; the include-builtins flag keeps them. -->
<external-surface schema="ripwire.external-surface/v1" names="4049" builtins_excluded="21" shown="100" capped="1" total="4049" has_more="1" next_offset="100" offset="0" limit="0" next="--external-surface --offset=100">
<x n="grep" lang="sh" refs="19918" calls="19918"/>
<x n="cat" lang="sh" refs="4187" calls="4187"/>
<x n="tr" lang="sh" refs="3188" calls="3188"/>
<x n="python3" lang="sh" refs="2871" calls="2871"/>
<x n="sed" lang="sh" refs="2587" calls="2587"/>
<x n="string_view" lang="cpp" refs="1865" calls="1865"/>
<x n="to_string" lang="cpp" refs="1593" calls="1593"/>
<x n="wc" lang="sh" refs="1445" calls="1445"/>
<x n="ts_node_is_null" lang="cpp" refs="1251" calls="1251"/>
<x n="mktemp" lang="sh" refs="1209" calls="1209"/>
<x n="dirname" lang="sh" refs="1208" calls="1208"/>
<x n="print" lang="py" refs="1153" calls="1153"/>
<x n="cmp" lang="sh" refs="1130" calls="1130"/>
<x n="uint32_t" lang="cpp" refs="1061" calls="1061"/>
<x n="size_t" lang="cpp" refs="1055" calls="1055"/>
<x n="ts_node_type" lang="cpp" refs="1002" calls="1002"/>
<x n="starts_with" lang="cpp" refs="957" calls="957"/>
<x n="xmllint" lang="sh" refs="780" calls="780"/>
<x n="stderr" lang="cpp" refs="747" calls="0"/>
<x n="stdout" lang="cpp" refs="722" calls="0"/>
<x n="awk" lang="sh" refs="699" calls="699"/>
<x n="diff" lang="sh" refs="630" calls="630"/>
<x n="rm" lang="sh" refs="614" calls="614"/>
<x n="any_of" lang="cpp" refs="554" calls="554"/>
<x n="rfind" lang="cpp" refs="532" calls="532"/>
<x n="ends_with" lang="cpp" refs="385" calls="385"/>
<x n="vector" lang="?" refs="363" calls="0"/>
<x n="string_view" lang="?" refs="358" calls="0"/>
… [73 more display lines; full output is 5645 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --external-surface --include-builtins`

*The restoring knob: --include-builtins keeps the shell builtins in the same 100-row window (they now compete for rows, so the window's tail differs).*

**wall time: 2.53s**

`````
<!-- ripwire external-surface schema=ripwire.external-surface/v1: names used but never defined in the index: <x n= lang= refs= calls=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). next=: the one pasteable follow-up. names=N: distinct external names (the x rows' total). -->
<external-surface schema="ripwire.external-surface/v1" names="4070" shown="100" capped="1" total="4070" has_more="1" next_offset="100" offset="0" limit="0" next="--external-surface --include-builtins --offset=100">
<x n="grep" lang="sh" refs="19918" calls="19918"/>
<x n="printf" lang="sh" refs="19371" calls="19371"/>
<x n="echo" lang="sh" refs="11476" calls="11476"/>
<x n="exit" lang="sh" refs="4428" calls="4428"/>
<x n="cat" lang="sh" refs="4187" calls="4187"/>
<x n="cd" lang="sh" refs="3511" calls="3511"/>
<x n="tr" lang="sh" refs="3188" calls="3188"/>
<x n="python3" lang="sh" refs="2871" calls="2871"/>
<x n="sed" lang="sh" refs="2587" calls="2587"/>
<x n="return" lang="sh" refs="2207" calls="2207"/>
<x n="string_view" lang="cpp" refs="1865" calls="1865"/>
<x n="to_string" lang="cpp" refs="1593" calls="1593"/>
<x n="wc" lang="sh" refs="1445" calls="1445"/>
<x n="command" lang="sh" refs="1401" calls="1401"/>
<x n="ts_node_is_null" lang="cpp" refs="1251" calls="1251"/>
<x n="mktemp" lang="sh" refs="1209" calls="1209"/>
<x n="dirname" lang="sh" refs="1208" calls="1208"/>
<x n="print" lang="py" refs="1153" calls="1153"/>
<x n="cmp" lang="sh" refs="1130" calls="1130"/>
<x n="pwd" lang="sh" refs="1125" calls="1125"/>
<x n="trap" lang="sh" refs="1064" calls="1064"/>
<x n="uint32_t" lang="cpp" refs="1061" calls="1061"/>
<x n="size_t" lang="cpp" refs="1055" calls="1055"/>
<x n="ts_node_type" lang="cpp" refs="1002" calls="1002"/>
<x n="starts_with" lang="cpp" refs="957" calls="957"/>
<x n="xmllint" lang="sh" refs="780" calls="780"/>
<x n="stderr" lang="cpp" refs="747" calls="0"/>
<x n="stdout" lang="cpp" refs="722" calls="0"/>
… [73 more display lines; full output is 5529 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --path=main,rankGraphTeleport`

*Shortest directed call-path SRC -> DST. CHANGED: now reports from_p/to_p/from_defs and resolves the right `main` (was reachable="0").*

**wall time: 1.91s**

`````
<!-- ripwire path schema=ripwire.path/v1: one DIRECTED call path from= to to=, each <s t= n= p=> a hop; reachable=0 hops=0 when none shown. alts_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. next=: the one pasteable follow-up. s site=: a call of this row's name in the row above (arity fit, then owner, first); by name, not proof. s sites=N: N such lines. s call=: its text, <=3 lines/120 B, U+2026=cut; pair 1 only. s sig=: this row's signature, <=160 B; pair 1 only. alts side=from|to of=: further definitions that endpoint's name binds, not printed above (the pick is not provably unique): <d p= sel= class=>, sel= pastes as that endpoint. alts shown_alts=K defs=N: K of the other rows shown; alts_capped=1 they are cut; next= pages the rest. from_p=/to_p=: the definitions from= and to= were bound to. from_defs=/to_defs=: definitions of each name, all searched; above 1, qualify file:name. -->
<path schema="ripwire.path/v1" from="main" to="rankGraphTeleport" from_p="src/main.cpp:5068" to_p="src/graph.h:12538" from_defs="206" to_defs="1" reachable="1" hops="6" next="--expand=src/main.cpp:5133:finishMainRun" root="." graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" coun … [line truncated: 13 more bytes on this line]
<s t="fn" n="main" p="src/main.cpp:5068"/>
<s t="fn" n="finishMainRun" p="src/main.cpp:5133" site="src/main.cpp:5127" call="const int rc = finishMainRun( cfg, argv );" sig="static int finishMainRun( const rw::Config&amp; cfg, char** argv )"/>
<s t="fn" n="runWithCompactLegend" p="src/main.cpp:4862" site="src/main.cpp:5136" call="const int rc = runWithCompactLegend( cfg, argv );" sig="static int runWithCompactLegend( const rw::Config&amp; cfg, char** argv )"/>
<s t="fn" n="dispatchMain" p="src/main.cpp:7161" site="src/main.cpp:4868" sites="4" call="return dispatchMain( cfg, argv );" sig="static int dispatchMain( const rw::Config&amp; cfg, char** argv )"/>
<s t="fn" n="dispatchMainBody" p="src/main.cpp:5483" site="src/main.cpp:7165" call="return dispatchMainBody( cfg, argv );" sig="static int dispatchMainBody( const rw::Config&amp; cfg, char** argv )"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948" site="src/main.cpp:6922" call="return runDefaultMap( dsp );" sig="int runDefaultMap( const MainDispatch&amp; d )"/>
<s t="fn" n="rankGraphTeleport" p="src/graph.h:12538" site="src/main.cpp:2068" call="rank = rw::takeRank( rankGraphTeleport( g, diffTeleport( ing, changed ) ), rankDisclosure );" sig="inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f … [line truncated: 5 more bytes on this line]
<alts side="from" of="main" shown_alts="16" alts_capped="1" defs="200" next="--defs=main --offset=17">
<d p="docs/counts_snapshot.py:230" sel="docs/counts_snapshot.py:main" class="source"/>
<d p="docs/docs_commands_build.py:900" sel="docs/docs_commands_build.py:main" class="source"/>
<d p="scripts/changelog_assemble.py:170" sel="scripts/changelog_assemble.py:main" class="source"/>
<d p="scripts/merge_resolve.py:208" sel="scripts/merge_resolve.py:main" class="source"/>
<d p="scripts/optremarks.py:300" sel="scripts/optremarks.py:main" class="source"/>
<d p="scripts/pgocorpus.py:565" sel="scripts/pgocorpus.py:main" class="source"/>
<d p="scripts/tidyadvisory_diff.py:313" sel="scripts/tidyadvisory_diff.py:main" class="source"/>
<d p="src/tsprobe.cpp:70" sel="src/tsprobe.cpp:main" class="source"/>
<d p="bench/agentloop/analyze.py:512" sel="bench/agentloop/analyze.py:main" class="test"/>
<d p="bench/agentloop/backfill_claude_transcripts.py:104" sel="bench/agentloop/backfill_claude_transcripts.py:main" class="test"/>
<d p="bench/agentloop/editsuite/gen_expected.py:47" sel="bench/agentloop/editsuite/gen_expected.py:main" class="test"/>
<d p="bench/agentloop/followup_calls.py:160" sel="bench/agentloop/followup_calls.py:main" class="test"/>
<d p="bench/agentloop/grade_answers.py:609" sel="bench/agentloop/grade_answers.py:main" class="test"/>
<d p="bench/agentloop/power_sim.py:209" sel="bench/agentloop/power_sim.py:main" class="test"/>
<d p="bench/agentloop/run_agentloop.py:1358" sel="bench/agentloop/run_agentloop.py:main" class="test"/>
<d p="bench/agentloop/run_editsuite.py:530" sel="bench/agentloop/run_editsuite.py:main" class="test"/>
</alts>
</path>
`````

## `./build/ripwire . --defs=main,rankGraphTeleport`

*Which definitions each name binds, one row per definition group with sel= (the spelling that picks it alone in any verb), class=source|test and in= callers; source first.*

**wall time: 2.82s**

`````
<!-- ripwire defs schema=ripwire.defs/v1: per <name q= defs=> the parsed definitions the name binds (defs= groups; a prototype with its definition is one): <d n= t= p= sel= lang= class=source|test in=>, sel= binds that one alone in any SYM verb, in= distinct callers (a floor); source first, then in=, then path. window: shown= offset= (capped=1 cut). root=: p= relative to it. <d in=N>: N callers in the index (absent: not measured). next=: the one pasteable follow-up. name data_defs=K: data keys or doc headings of that name (JSON/YAML key, markdown heading), not code, not in defs=. name shown=K offset=M: rows M..M+K of defs=; next= pages the rest. name next=: the next page, or (defs=0) the single-name call whose refusal names near names. d e=: last line. d by=: its callers in other non-test files when 1-6, file:L name. name set=exact: every parsed definition the name binds is a row here. name set=floor why=: at least these, cut (a window of defs=), defs:K (K untied, unproven_defs=). d sig=: the signature up to the body, cut past 90 B with an ellipsis. -->
<defs schema="ripwire.defs/v1" root=".">
<name q="main" defs="200" data_defs="6" shown="16" offset="0" next="--defs=main --offset=16" set="floor" why="cut">
<d n="main" t="fn" p="docs/counts_snapshot.py:230" sel="docs/counts_snapshot.py:main" lang="py" class="source" in="1" e="265" sig="def main( argv ):"/>
<d n="main" t="fn" p="docs/docs_commands_build.py:900" sel="docs/docs_commands_build.py:main" lang="py" class="source" in="1" e="980" sig="def main():"/>
<d n="main" t="fn" p="scripts/changelog_assemble.py:170" sel="scripts/changelog_assemble.py:main" lang="py" class="source" in="1" e="204" sig="def main( argv ):"/>
<d n="main" t="fn" p="scripts/merge_resolve.py:208" sel="scripts/merge_resolve.py:main" lang="py" class="source" in="1" e="255" sig="def main():"/>
<d n="main" t="fn" p="scripts/optremarks.py:300" sel="scripts/optremarks.py:main" lang="py" class="source" in="1" e="385" sig="def main():"/>
<d n="main" t="fn" p="scripts/pgocorpus.py:565" sel="scripts/pgocorpus.py:main" lang="py" class="source" in="1" e="584" sig="def main():"/>
<d n="main" t="fn" p="scripts/tidyadvisory_diff.py:313" sel="scripts/tidyadvisory_diff.py:main" lang="py" class="source" in="1" e="338" sig="def main():"/>
<d n="main" t="fn" p="src/main.cpp:5068" sel="src/main.cpp:main" lang="cpp" class="source" in="0" e="5130" sig="int main( int argc, char** argv )"/>
<d n="main" t="fn" p="src/tsprobe.cpp:70" sel="src/tsprobe.cpp:main" lang="cpp" class="source" in="0" e="191" sig="int main( int argc, char** argv )"/>
<d n="main" t="fn" p="bench/agentloop/analyze.py:512" sel="bench/agentloop/analyze.py:main" lang="py" class="test" in="1" e="527" sig="def main():"/>
<d n="main" t="fn" p="bench/agentloop/backfill_claude_transcripts.py:104" sel="bench/agentloop/backfill_claude_transcripts.py:main" lang="py" class="test" in="1" e="116" sig="def main():"/>
<d n="main" t="fn" p="bench/agentloop/editsuite/gen_expected.py:47" sel="bench/agentloop/editsuite/gen_expected.py:main" lang="py" class="test" in="1" e="63" sig="def main():"/>
<d n="main" t="fn" p="bench/agentloop/followup_calls.py:160" sel="bench/agentloop/followup_calls.py:main" lang="py" class="test" in="1" e="172" sig="def main():"/>
<d n="main" t="fn" p="bench/agentloop/grade_answers.py:609" sel="bench/agentloop/grade_answers.py:main" lang="py" class="test" in="1" e="658" sig="def main():"/>
<d n="main" t="fn" p="bench/agentloop/power_sim.py:209" sel="bench/agentloop/power_sim.py:main" lang="py" class="test" in="1" e="291" sig="def main():"/>
<d n="main" t="fn" p="bench/agentloop/run_agentloop.py:1358" sel="bench/agentloop/run_agentloop.py:main" lang="py" class="test" in="1" e="1571" sig="def main():"/>
</name>
<name q="rankGraphTeleport" defs="1" set="exact">
<d n="rankGraphTeleport" t="fn" p="src/graph.h:12538" sel="rankGraphTeleport" lang="cpp" class="source" in="7" e="12566" by="src/eval.h:171 runEval, src/main.cpp:1473 churnDecayRanking, src/mcpindex.h:1287 getIndex, src/main.cpp:1512 churnRankedGraph, src/main.cpp:1948 runDefaultMap" sig="inline Ran … [line truncated: 100 more bytes on this line]
</name>
</defs>
`````

## `./build/ripwire . --defs=main,rankGraphTeleport --def-sigs=off`

*The same --defs answer without the signature line: by default each row carries sig= (its signature up to the body, whitespace folded, cut past 90 B with an ellipsis); --def-sigs=off drops it and its legend clause, byte for byte the answer before it existed.*

**wall time: 2.37s**

`````
<!-- ripwire defs schema=ripwire.defs/v1: per <name q= defs=> the parsed definitions the name binds (defs= groups; a prototype with its definition is one): <d n= t= p= sel= lang= class=source|test in=>, sel= binds that one alone in any SYM verb, in= distinct callers (a floor); source first, then in=, then path. window: shown= offset= (capped=1 cut). root=: p= relative to it. <d in=N>: N callers in the index (absent: not measured). next=: the one pasteable follow-up. name data_defs=K: data keys or doc headings of that name (JSON/YAML key, markdown heading), not code, not in defs=. name shown=K offset=M: rows M..M+K of defs=; next= pages the rest. name next=: the next page, or (defs=0) the single-name call whose refusal names near names. d e=: last line. d by=: its callers in other non-test files when 1-6, file:L name. name set=exact: every parsed definition the name binds is a row here. name set=floor why=: at least these, cut (a window of defs=), defs:K (K untied, unproven_defs=). -->
<defs schema="ripwire.defs/v1" root=".">
<name q="main" defs="200" data_defs="6" shown="16" offset="0" next="--defs=main --offset=16 --def-sigs=off" set="floor" why="cut">
<d n="main" t="fn" p="docs/counts_snapshot.py:230" sel="docs/counts_snapshot.py:main" lang="py" class="source" in="1" e="265"/>
<d n="main" t="fn" p="docs/docs_commands_build.py:900" sel="docs/docs_commands_build.py:main" lang="py" class="source" in="1" e="980"/>
<d n="main" t="fn" p="scripts/changelog_assemble.py:170" sel="scripts/changelog_assemble.py:main" lang="py" class="source" in="1" e="204"/>
<d n="main" t="fn" p="scripts/merge_resolve.py:208" sel="scripts/merge_resolve.py:main" lang="py" class="source" in="1" e="255"/>
<d n="main" t="fn" p="scripts/optremarks.py:300" sel="scripts/optremarks.py:main" lang="py" class="source" in="1" e="385"/>
<d n="main" t="fn" p="scripts/pgocorpus.py:565" sel="scripts/pgocorpus.py:main" lang="py" class="source" in="1" e="584"/>
<d n="main" t="fn" p="scripts/tidyadvisory_diff.py:313" sel="scripts/tidyadvisory_diff.py:main" lang="py" class="source" in="1" e="338"/>
<d n="main" t="fn" p="src/main.cpp:5068" sel="src/main.cpp:main" lang="cpp" class="source" in="0" e="5130"/>
<d n="main" t="fn" p="src/tsprobe.cpp:70" sel="src/tsprobe.cpp:main" lang="cpp" class="source" in="0" e="191"/>
<d n="main" t="fn" p="bench/agentloop/analyze.py:512" sel="bench/agentloop/analyze.py:main" lang="py" class="test" in="1" e="527"/>
<d n="main" t="fn" p="bench/agentloop/backfill_claude_transcripts.py:104" sel="bench/agentloop/backfill_claude_transcripts.py:main" lang="py" class="test" in="1" e="116"/>
<d n="main" t="fn" p="bench/agentloop/editsuite/gen_expected.py:47" sel="bench/agentloop/editsuite/gen_expected.py:main" lang="py" class="test" in="1" e="63"/>
<d n="main" t="fn" p="bench/agentloop/followup_calls.py:160" sel="bench/agentloop/followup_calls.py:main" lang="py" class="test" in="1" e="172"/>
<d n="main" t="fn" p="bench/agentloop/grade_answers.py:609" sel="bench/agentloop/grade_answers.py:main" lang="py" class="test" in="1" e="658"/>
<d n="main" t="fn" p="bench/agentloop/power_sim.py:209" sel="bench/agentloop/power_sim.py:main" lang="py" class="test" in="1" e="291"/>
<d n="main" t="fn" p="bench/agentloop/run_agentloop.py:1358" sel="bench/agentloop/run_agentloop.py:main" lang="py" class="test" in="1" e="1571"/>
</name>
<name q="rankGraphTeleport" defs="1" set="exact">
<d n="rankGraphTeleport" t="fn" p="src/graph.h:12538" sel="rankGraphTeleport" lang="cpp" class="source" in="7" e="12566" by="src/eval.h:171 runEval, src/main.cpp:1473 churnDecayRanking, src/mcpindex.h:1287 getIndex, src/main.cpp:1512 churnRankedGraph, src/main.cpp:1948 runDefaultMap"/>
</name>
</defs>
`````

## `./build/ripwire . --connect=rankGraphTeleport,runEval,getIndex`

*Minimal connecting subgraph over 3 symbols (finds shared-caller joins).*

**wall time: 2.05s**

`````
<!-- ripwire connect schema=ripwire.connect/v1: minimal joining subgraph: <g> groups, <t> terminals, <s connects=> joins, <e f= t=> edges, <unconnected>. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. hub_floor=D: connects= >= D is hub=1, vacuous. nodes=N: symbols printed, terminals plus joins (a floor). radius=N: undirected hop bound searched (default 6, max 12); raise it with connect-radius=N. e site=: a call of t= in f= (arity fit, then owner, first); by name, not proof. e call=: its text, <=3 lines/120 B, U+2026=cut. e sig=: t='s signature, <=160 B, once per callee. terminals=/groups=/edges=: task symbols resolved, connected groups (g), e edges printed. t n= / s n=: a terminal's / a join's symbol name. -->
<connect schema="ripwire.connect/v1" terminals="3" nodes="3" edges="2" radius="6" groups="1" est_tokens="754" hub_floor="334" root="." graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1">
<g terminals="3">
<t n="runEval" t="fn" p="src/eval.h:171"/>
<t n="rankGraphTeleport" t="fn" p="src/graph.h:12538"/>
<t n="getIndex" t="fn" p="src/mcpindex.h:1287"/>
<e f="runEval" t="rankGraphTeleport" site="src/eval.h:328" call="const std::vector&lt;float&gt; r = rankGraphTeleport( g, diffTeleport( ing, seedMask ) ).rank;" sig="inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<e f="getIndex" t="rankGraphTeleport" site="src/mcpindex.h:1403" call="const auto [ wsRank, wsIters, wsConverged ] = rankGraphTeleport( ix.g, diffTeleport( ix.ing, changed ) );"/>
</g>
</connect>
`````

## `./build/ripwire . --impact=rankGraphTeleport`

*Transitive blast radius — everything that reaches SYM. NOW carries shown/capped.*

**wall time: 2.35s**

`````
<!-- ripwire impact schema=ripwire.impact/v1: transitive blast radius of of=: <s t= n= p=> reach set, <f p=> importers; defs= matched, reaches= their transitive callers, radius_tested= non-tests an indexed test reaches, radius_untested= the rest; importers= files that #include/import a def's file. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). importers_capped=/files_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. pr_iters=N: PageRank iterations. shown_importers=: <f> rows (limit= sizes them). importers_next=: the call listing every importer. importers_tests=/importers_dirs=: over EVERY importer of a cut tier: test/bench/fixture files / the 3 dirs (2 path segments) holding most, dir:count. files files=/shown_files=: files the WHOLE reach set touches (rides beside a cut symbol window) / listed; rf syms= reached symbols there, d= fewest hops; files_capped=1 + files_next= when cut. <f> with no lazy=: at least one of its edges into a def file is load-time. <def ix= t= sc= p=>: defs= groups: definition, then tied declarations (same ix=). declined_calls=K: K call sites left unbound, in no count; <dc n= l=|in= p= cands=K via=declined>: one such call SITE (callees: called name, line; callers: calling def, file:line); NOT an edge or a caller/callee claim; cands=K: K in-tree defs it could have meant (K may be 1), the resolver proved none; not a claim this call reaches any of them. all_next=: the ONE call listing every row of total= (same rows, columnar); next_offset= pages. <s d=N>: hops to of= (1 = direct caller), set where it changes. by_depth=k:n: n of reaches= at depth k, shallowest rows first. <t p= sym=>: the cut window's rows past the first 10, one per file: sym= names each function there as name:L, without its row attributes. rows_next=: the call serving the t rows as s rows. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. next=: the one pasteable follow-up. -->
<impact schema="ripwire.impact/v1" of="rankGraphTeleport" defs="1" reaches="104" by_depth="1:7,2:55,3:15,4:13,5:12,6:2" importers="85" shown_importers="40" importers_capped="1" importers_next="--impact=rankGraphTeleport --limit=85" importers_tests="2" importers_dirs="src:83,test:2" radius_tested="0" … [line truncated: 406 more bytes on this line]
<def ix="1" t="fn" sc="rw" p="src/graph.h:12538"/>
<files files="20" shown_files="20" files_capped="0">
<rf p="src/main.cpp" syms="14" d="1"/>
<rf p="src/eval.h" syms="4" d="1"/>
<rf p="src/graph.h" syms="2" d="1"/>
<rf p="src/mcpindex.h" syms="1" d="1"/>
<rf p="src/mcpverbs.h" syms="30" d="2"/>
<rf p="src/verbs_for.h" syms="12" d="2"/>
<rf p="src/verbs_report.h" syms="6" d="2"/>
<rf p="src/editplan.h" syms="4" d="2"/>
<rf p="src/mcpedit.h" syms="3" d="2"/>
<rf p="src/lsp.h" syms="2" d="2"/>
<rf p="src/mcp.h" syms="2" d="2"/>
<rf p="src/verbs_change.h" syms="2" d="2"/>
<rf p="src/verbs_navigate.h" syms="2" d="2"/>
<rf p="src/warmsnap_graph.h" syms="2" d="2"/>
<rf p="src/forskeleton.h" syms="1" d="2"/>
<rf p="src/mcpserver.h" syms="1" d="2"/>
<rf p="src/rankcache.h" syms="1" d="2"/>
<rf p="src/verbs_forroute.h" syms="11" d="3"/>
<rf p="src/verbs_lint.h" syms="3" d="3"/>
<rf p="src/forpage.h" syms="1" d="3"/>
</files>
<s t="fn" n="getIndex" p="src/mcpindex.h:1287" d="1"/>
<s t="fn" n="anchoredLexicalRank" p="src/graph.h:13250"/>
<s t="fn" n="rankGraph" p="src/graph.h:12581"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948"/>
<s t="fn" n="churnDecayRanking" p="src/main.cpp:1473"/>
… [58 more display lines; full output is 6396 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --impact=rankGraph --exploratory-stop=off`

*The coverage page's kill switch. By default this answer's root says stop="covered: every file with a function that reaches rankGraph in the indexed call graph is listed (N files). …" (the symbol window is cut, the file rollup is not); a cut rollup says covered_d=K on <files> and stop="covered to d=K: …"; an uncut answer, "covered: every function that reaches …". --exploratory-stop=off drops stop=, covered_d= and their legend readings: byte for byte the answer before the page existed.*

**wall time: 2.40s**

`````
<!-- ripwire impact schema=ripwire.impact/v1: transitive blast radius of of=: <s t= n= p=> reach set, <f p=> importers; defs= matched, reaches= their transitive callers, radius_tested= non-tests an indexed test reaches, radius_untested= the rest; importers= files that #include/import a def's file. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). importers_capped=/files_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. pr_iters=N: PageRank iterations. shown_importers=: <f> rows (limit= sizes them). importers_next=: the call listing every importer. importers_tests=/importers_dirs=: over EVERY importer of a cut tier: test/bench/fixture files / the 3 dirs (2 path segments) holding most, dir:count. files files=/shown_files=: files the WHOLE reach set touches (rides beside a cut symbol window) / listed; rf syms= reached symbols there, d= fewest hops; files_capped=1 + files_next= when cut. <f> with no lazy=: at least one of its edges into a def file is load-time. <def ix= t= sc= p=>: defs= groups: definition, then tied declarations (same ix=). all_next=: the ONE call listing every row of total= (same rows, columnar); next_offset= pages. <s d=N>: hops to of= (1 = direct caller), set where it changes. by_depth=k:n: n of reaches= at depth k, shallowest rows first. <t p= sym=>: the cut window's rows past the first 10, one per file: sym= names each function there as name:L, without its row attributes. rows_next=: the call serving the t rows as s rows. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. next=: the one pasteable follow-up. -->
<impact schema="ripwire.impact/v1" of="rankGraph" defs="1" reaches="56" by_depth="1:14,2:11,3:11,4:12,5:6,6:2" importers="85" shown_importers="40" importers_capped="1" importers_next="--impact=rankGraph --limit=85 --exploratory-stop=off" importers_tests="2" importers_dirs="src:83,test:2" radius_test … [line truncated: 412 more bytes on this line]
<def ix="1" t="fn" sc="rw" p="src/graph.h:12581"/>
<files files="14" shown_files="14" files_capped="0">
<rf p="src/main.cpp" syms="9" d="1"/>
<rf p="src/mcpverbs.h" syms="6" d="1"/>
<rf p="src/verbs_report.h" syms="6" d="1"/>
<rf p="src/verbs_navigate.h" syms="2" d="1"/>
<rf p="src/warmsnap_graph.h" syms="2" d="1"/>
<rf p="src/forskeleton.h" syms="1" d="1"/>
<rf p="src/rankcache.h" syms="1" d="1"/>
<rf p="src/verbs_change.h" syms="1" d="1"/>
<rf p="src/verbs_forroute.h" syms="11" d="2"/>
<rf p="src/verbs_for.h" syms="10" d="2"/>
<rf p="src/verbs_lint.h" syms="3" d="2"/>
<rf p="src/mcp.h" syms="2" d="2"/>
<rf p="src/forpage.h" syms="1" d="2"/>
<rf p="src/mcpserver.h" syms="1" d="3"/>
</files>
<s t="fn" n="emitCommunitiesReport" p="src/verbs_report.h:2944" d="1"/>
<s t="fn" n="emitCommunityDrill" p="src/verbs_report.h:3105"/>
<s t="fn" n="plainGraphRank" p="src/rankcache.h:72"/>
<s t="fn" n="buildGraphRecorded" p="src/warmsnap_graph.h:592"/>
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948"/>
<s t="fn" n="runImpact" p="src/verbs_navigate.h:4118"/>
<s t="fn" n="defaultRank" p="src/warmsnap_graph.h:113"/>
<s t="fn" n="skeletonPage" p="src/forskeleton.h:720"/>
<s t="fn" n="impactText" p="src/mcpverbs.h:3665"/>
<s t="fn" n="runExercises" p="src/verbs_change.h:137"/>
<t p="src/verbs_navigate.h" sym="runGraphQuery:623"/>
… [50 more display lines; full output is 5736 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --mentions=rankGraphTeleport`

*Markdown docs that name SYM in a backtick (doc<->code edges).*

**wall time: 2.24s**

`````
<!-- ripwire mentions schema=ripwire.mentions/v1: markdown FILES naming of= in backticks (docs=, sections=): <doc p= mentions=>; not a call edge. root=: p= relative to it. defs=N: definitions of= resolved to; rows union their doc mentions. -->
<!-- unbackticked_docs=N: N more markdown files, over readable indexed markdown, name of= as a whole word but not as a clean one-line backtick span (prose, a code block, a span broken across lines) - not in docs=; a text match, so a ceiling -->
<mentions schema="ripwire.mentions/v1" of="rankGraphTeleport" defs="1" docs="6" sections="14" unbackticked_docs="5" root=".">
<doc p="docs/ARCHITECTURE.md" mentions="1"/>
<doc p="docs/EVALS.md" mentions="4"/>
<doc p="prompts/help-wanted/certified-ranking-order.md" mentions="2"/>
<doc p="prompts/help-wanted/correctness-fuzzers.md" mentions="1"/>
<doc p="prompts/help-wanted/graph-unit-tests.md" mentions="5"/>
<doc p="prompts/help-wanted/next-uses-bare-name.md" mentions="1"/>
</mentions>
`````

## `./build/ripwire . --affected=src/graph.h`

*Test files that transitively reach the changed file.*

**wall time: 3.67s**

`````
<!-- ripwire affected schema=ripwire.affected/v1: test files that transitively reach the changed files/symbols: <test p= partner= hops= run=> in evidence order (order= partners=); seeded_by= the reading taken. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. run_unknown=1: no runner derivable (a guess would be worse). root=: p= relative to it. seeds=N: symbols the argument matched; only those outside test files seed the caller walk. seed_test_files=N: matched files that are TESTS; listed to run (seed_kind=test), never walk seeds. tests=N: test files listed to run (the rows). reached=N: symbols the transitive caller walk reached from the seeds (seeds excluded). script_gates_unmodelled=N: test/*.sh runners; their subprocess reach is unmodelled, never in tests=/reached=. run_first=N: the first N test files have the most direct evidence (changed/partner/hops=1, else nearest hops=); not a skip list. changed=: the files/symbols argument as given. -->
<affected schema="ripwire.affected/v1" changed="src/graph.h" seeded_by="file" seeds="884" seed_test_files="0" tests="13" reached="1226" script_gates_unmodelled="1118" run_first="5" order="evidence" partners="0" root="." graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_flo … [line truncated: 7 more bytes on this line]
<test p="test/connectcore_harness.cpp" hops="1" run="bash test/connectcorecheck.sh"/>
<test p="test/cppqualtmplfix/member.cpp" hops="1" run="bash test/cppqualcheck.sh"/>
<test p="test/extentfix/control/leak.cpp" hops="1" run="bash test/compactlegendcheck.sh"/>
<test p="test/extentfix/leak.cpp" hops="1" run="bash test/compactlegendcheck.sh"/>
<test p="test/verify_csr.cpp" hops="1" run="bash test/a9disclosurecheck.sh"/>
<test p="test/fuzz/readers/readers_ingest.cpp" hops="2" run_unknown="1"/>
<test p="test/columnarcommafix/columnar_comma_test.cpp" hops="3" run="bash test/columnarcommacheck.sh"/>
<test p="test/includeprecise_unit.cpp" hops="3" run="bash test/includeprecisecheck.sh"/>
<test p="test/rustimport_unit.cpp" hops="3" run="bash test/rustimportprecisecheck.sh"/>
<test p="test/cloneband_harness.cpp" hops="6" run="bash test/clonebandcheck.sh"/>
<test p="test/fuzz/readers/readers_light.cpp" hops="6" run_unknown="1"/>
<test p="test/type3clone_harness.cpp" hops="6" run="bash test/type3clonecheck.sh"/>
<test p="test/shstatus_harness.cpp" hops="7" run="bash test/gateexitcheck.sh"/>
</affected>
`````

## `./build/ripwire . --situ`

*Mid-task situational report for the current git diff — recorded against a CLEAN tree (contrast with the sandbox run below).*

**wall time: 6.39s**

`````
ripwire situational-awareness — 0 changed file(s), 0 symbols in them
root: .
at: 2d6423b14
  (0 changed files — working tree is clean, nothing to analyze)
  last commit: 2d6423b14 "quality ack: similarRunsByKey keeps 4 params (the row 730d89…" — 1 file(s): .ripwire_quality_acks; committed, so outside this diff (both: --pr-context=HEAD~1)
`````

## `./build/ripwire . --test-gate`

*Pre-PR gate on a CLEAN tree: no obligations, exit 0.*

**wall time: 12.64s**

`````
<!-- ripwire test-gate schema=ripwire.test-gate/v1: tests <t p= changed= partner= hops= run=> + untested blast radius <u sym= p= l= ccx=>; exit 4 while either exists. tests_capped=/untested_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. at=: commit+dirty+shallow. next=: the one pasteable follow-up. impacted=N: symbols that transitively call the change (changed symbols excluded). shown_tests=/shown_untested=: t rows and u rows printed, two independent counts. script_gates_unmodelled=N: test/*.sh runners in the corpus, a path count; not call-graph modelled. script_gates_registered=N: shell gates test/regression.sh registers as suite members. script_gates_mapped=N: registered gates with exact dependency evidence (literal paths or RIPWIRE_TEST_DEPS). script_gates_unresolved_dynamic=N: registered gates with no mappable deps; they may cover the change unlisted. ccx_bar=N: the cognitive-complexity bar a u row's ccx= is read against. untested_modscope=N: <file-scope> owners excluded from untested= (#324, uncallable); still in impacted=. tests=/untested=: tests to run (t total) / impacted symbols no test reaches (u total). -->
<test-gate schema="ripwire.test-gate/v1" changed="0" impacted="0" tests="0" untested="0" untested_modscope="0" shown_tests="0" tests_capped="0" shown_untested="0" untested_capped="0" script_gates_unmodelled="1118" script_gates_registered="1049" script_gates_mapped="336" script_gates_unresolved_dynam … [line truncated: 138 more bytes on this line]
</test-gate>
`````

## `./build/ripwire . --grep=DISCLOSE`

*Literal trigram-indexed search. Each hit carries its MATCHED line as the <hit> element's own CDATA (the <m> wrapper is gone), plus shown/capped/hits_capped and a pasteable next= on the root.*

**wall time: 3.55s**

`````
<!-- ripwire grep schema=ripwire.grep/v1: literal/regex scan grouped by file: <f p=>
<hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). c … [line truncated: 2178 more bytes on this line]
<grep pattern="DISCLOSE" schema="ripwire.grep/v1" root="." files="331" hits="1189" shown="84" capped="1" total="1189" has_more="1" next_offset="84" offset="0" limit="0" hits_capped="0" set="floor" why="cut,tier:82" unproven="82" suppressed_comment="80" suppressed_string="2" tier_parsed="85" tier_unc … [line truncated: 428 more bytes on this line]
<f p=".coderabbit.yaml">
<hit l="33" in="path_instructions" occ="2">
<![CDATA[        A degrade path uses DISCLOSE( sink, why ), never ASSUME(false): a one-argument DISCLOSE( msg ) is a debug trace]]>
</hit>
</f>
<f p="src/abicheck.h" parse_degraded="1">
<hit l="111">
<![CDATA[#include "infra/Diagnostics.h"  // ASSUME / DISCLOSE]]>
</hit>
<hit l="258" in="AbiResult::disclose">
<![CDATA[    void disclose( DisclosureWhy ) noexcept   // the DISCLOSE sink: the field the emitter reads]]>
</hit>
<hit l="517" in="abicheck::collectAuthoredSites">
<![CDATA[            DISCLOSE( result, AbiResult::DisclosureWhy::NoMergeBase, "abi: no merge-base for a ref (unrelated history?) — that ref is counted, not compared" );]]>
</hit>
</f>
<f p="src/answergrade.h">
<hit l="1056" in="detail::nameBuildScan">
<![CDATA[        DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building scan did not read every indexed file (why=unread)" );]]>
</hit>
<hit l="1071" in="detail::nameBuildHitText">
<![CDATA[        DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building hit file could not be read back (why=unread)" );]]>
</hit>
<hit l="1084" in="detail::nameBuildHitStill">
<![CDATA[    DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building hit file changed after the scan (why=unread)" );]]>
</hit>
<hit l="1280" in="detail::definitionFacts">
… [317 more display lines; full output is 22509 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --grep=DISCLOSE --grep-context=1`

*Same search with one line of source context either side.*

**wall time: 3.01s**

`````
<!-- ripwire grep schema=ripwire.grep/v1: literal/regex scan grouped by file: <f p=>
<hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). c … [line truncated: 2071 more bytes on this line]
<grep pattern="DISCLOSE" schema="ripwire.grep/v1" root="." files="331" hits="1189" shown="49" capped="1" total="1189" has_more="1" next_offset="49" offset="0" limit="0" hits_capped="0" set="floor" why="cut,tier:82" unproven="82" suppressed_comment="80" suppressed_string="2" tier_parsed="85" tier_unc … [line truncated: 428 more bytes on this line]
<f p=".coderabbit.yaml">
<hit l="33" in="path_instructions" occ="2">
<b>
<![CDATA[        External input (files, git, env, argv, MCP/JSON, data read back from a cache) is checked with VALIDATE.]]>
</b>
<![CDATA[        A degrade path uses DISCLOSE( sink, why ), never ASSUME(false): a one-argument DISCLOSE( msg ) is a debug trace]]>
<a>
<![CDATA[        that ships nothing, and a Diagnostics::answerUnchanged reason must be true. A count that cannot be a total must be]]>
</a>
</hit>
</f>
<f p="src/abicheck.h" parse_degraded="1">
<hit l="111">
<b>
<![CDATA[#include "serialize.h"          // escapeXml]]>
</b>
<![CDATA[#include "infra/Diagnostics.h"  // ASSUME / DISCLOSE]]>
</hit>
<hit l="258" in="AbiResult::disclose">
<b>
<![CDATA[    };]]>
</b>
<![CDATA[    void disclose( DisclosureWhy ) noexcept   // the DISCLOSE sink: the field the emitter reads]]>
<a>
<![CDATA[    {]]>
</a>
</hit>
… [484 more display lines; full output is 22332 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --grep=DISCLOSE --grep-before=1 --grep-after=2 --limit=3`

*The asymmetric spelling of the same context: one line before and two after each hit (ripgrep's -B/-A), on a three-hit window.*

**wall time: 2.05s**

`````
<!-- ripwire grep schema=ripwire.grep/v1: literal/regex scan grouped by file: <f p=>
<hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). c … [line truncated: 2015 more bytes on this line]
<grep pattern="DISCLOSE" schema="ripwire.grep/v1" root="." files="331" hits="1189" shown="3" capped="1" total="1189" has_more="1" next_offset="3" offset="0" limit="3" hits_capped="0" set="floor" why="cut,tier:82" unproven="82" suppressed_comment="80" suppressed_string="2" tier_parsed="85" tier_uncla … [line truncated: 424 more bytes on this line]
<f p=".coderabbit.yaml">
<hit l="33" in="path_instructions" occ="2">
<b>
<![CDATA[        External input (files, git, env, argv, MCP/JSON, data read back from a cache) is checked with VALIDATE.]]>
</b>
<![CDATA[        A degrade path uses DISCLOSE( sink, why ), never ASSUME(false): a one-argument DISCLOSE( msg ) is a debug trace]]>
<a>
<![CDATA[        that ships nothing, and a Diagnostics::answerUnchanged reason must be true. A count that cannot be a total must be
        labelled a floor; a zero means none found. Flag silent zeros, undisclosed truncation, and gate arms]]>
</a>
</hit>
</f>
<f p="src/abicheck.h" parse_degraded="1">
<hit l="111">
<b>
<![CDATA[#include "serialize.h"          // escapeXml]]>
</b>
<![CDATA[#include "infra/Diagnostics.h"  // ASSUME / DISCLOSE]]>
<a>
<![CDATA[
#include "btree.hpp"        // gtl::btree_map — sorted iteration (house rule: never std::map)]]></a></hit><hit l="258" in="AbiResult::disclose"><b><![CDATA[    };]]></b><![CDATA[    void disclose( DisclosureWhy ) noexcept   // the DISCLOSE sink: the field the emitter reads]]><a><![CDATA[    {
        ++unrelated;]]>
</a>
</hit>
</f>
<unindexed count="15" shown="3" capped="1">
<f p="CMakeLists.txt">
… [12 more display lines; full output is 4732 bytes on 4 raw line(s)]
`````

## `./build/ripwire . --regex='fnv1a\w+'`

*Regex search + enclosing symbol.*

**wall time: 3.16s**

`````
<!-- ripwire grep schema=ripwire.grep/v1: literal/regex scan grouped by file: <f p=>
<hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). c … [line truncated: 2199 more bytes on this line]
<grep pattern="fnv1a\w+" schema="ripwire.grep/v1" root="." files="41" hits="223" shown="100" capped="1" total="223" has_more="1" next_offset="100" offset="0" limit="0" hits_capped="0" set="floor" why="cut,regex,tier:60" unproven="60" suppressed_comment="36" suppressed_string="24" tier_parsed="55" ti … [line truncated: 485 more bytes on this line]
<f p="src/arch.h">
<hit l="767" in="rw::fnv1a64">
<![CDATA[inline std::uint64_t fnv1a64( std::string_view s ) noexcept]]>
</hit>
<hit l="769" in="rw::fnv1a64">
<![CDATA[    return hashutil::fnv1a64( s );]]>
</hit>
<hit l="872" in="rw::archViolHash">
<![CDATA[            h = hashutil::fnv1aAbsorb( h, c );]]>
</hit>
<hit l="875" in="rw::archViolHash">
<![CDATA[        h = hashutil::fnv1aMultiply( h ); // NUL separator byte]]>
</hit>
</f>
<f p="src/cloneblock.h">
<hit l="448" in="LiteralTexts::of">
<![CDATA[                                    out.push_back( literal ? ( hashutil::fnv1a64( token ) | 1u ) : 0u );]]>
</hit>
</f>
<f p="src/cloneidiom.h">
<hit l="941" in="rw::idiomParamTypeKey">
<![CDATA[    return spelled.empty() ? 0 : fnv1a64( spelled );]]>
</hit>
<hit l="1131" in="rw::oneStatementFacts">
<![CDATA[        f.ids.push_back( fnv1a64( w ) );]]>
</hit>
<hit l="1134" in="rw::oneStatementFacts">
… [413 more display lines; full output is 20492 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --match='(if_statement)'`

*Tree-sitter structural query WITHOUT a capture — a bare node query gets a capture AUTO-ADDED (auto_captured="1") and matches the same nodes the explicit form does.*

**wall time: 4.82s**

`````
<!-- ripwire match schema=ripwire.match/v1: tree-sitter structural query: <m p= in=> captured nodes with their enclosing symbol; grammars=/eligible_files= the scope. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). counts_floor=1: every count is a FLOOR, never a total. hits_capped=1: hits= is a floor. root=: p= relative to it. auto_captured=1: the query bound no @capture, so @m was appended to its single top-level pattern. of_files=: indexed files in all (eligible_files= of them are in the query's languages). -->
<match schema="ripwire.match/v1" hits="5000" shown="100" capped="1" total="5000" has_more="1" next_offset="100" offset="0" limit="0" counts_floor="1" hits_capped="1" auto_captured="1" grammars="cpp,c,python,go,typescript,tsx,swift,objc,javascript,bash,java,csharp,php,dart,lua,gdscript" eligible_file … [line truncated: 34 more bytes on this line]
<m p="bench/agentloop/analyze.py:38" in="load_results">if data.get( "schema" ) != SCHEMA:         raise SystemExit( f"{path}: unexpected schema {data.get('schema')!r} (expecte</m>
<m p="bench/agentloop/analyze.py:49" in="load_results">if not str( data.get( "tasks_lock_content_sha256", "" ) ).startswith( "questions:" ):         train_repos = select_tasks</m>
<m p="bench/agentloop/analyze.py:51" in="load_results">if train_repos:             raise SystemExit(                 f"{path}: records from repo(s) that re-derive to LocBench </m>
<m p="bench/agentloop/analyze.py:73" in="pair_by_task_seed">if base and ctx and base["status"] == "ok" and ctx["status"] == "ok":             paired.append( ( instance_id, base["re</m>
<m p="bench/agentloop/analyze.py:102" in="clustered_bootstrap_lower">if not repos: return 0.0, []</m>
<m p="bench/agentloop/analyze.py:118" in="loc_hit_delta">if base["localization_hit"] is None or ctx["localization_hit"] is None: return 0.0</m>
<m p="bench/agentloop/analyze.py:127" in="paired_ratio">if bv: ratios.append( cv / bv - 1 )</m>
<m p="bench/agentloop/analyze.py:128" in="paired_ratio">if not ratios: return None, None</m>
<m p="bench/agentloop/analyze.py:147" in="substitution_rate">if rw is None or native is None:         return None</m>
<m p="bench/agentloop/analyze.py:166" in="_events_path">if path and not pathlib.Path( path ).exists() and results_dir is not None:         moved = pathlib.Path( results_dir ) /</m>
<m p="bench/agentloop/analyze.py:178" in="run_accounting">if not _is_old_record( rec ):         return { f: rec.get( f ) for f in cost_accounting.ACCOUNTING_FIELDS }</m>
<m p="bench/agentloop/analyze.py:190" in="normalize_headline">if rec.get( "harness" ) != "opencode" or not _is_old_record( rec ):         return rec</m>
<m p="bench/agentloop/analyze.py:197" in="normalize_headline">if any( v is not None for v in sums.values() ):         return dict( rec, **sums )</m>
<m p="bench/agentloop/analyze.py:199" in="normalize_headline">if any( rec.get( f ) is not None for f in HEADLINE_FIELDS ):         return dict( rec, headline_floor=True )</m>
<m p="bench/agentloop/analyze.py:214" in="cost_rollup">if v is None:                 continue</m>
<m p="bench/agentloop/analyze.py:219" in="cost_rollup">if any( vals.get( f ) is None for f in ( "split_uncached_in", "split_cache_read", "split_output" ) ):             unmeas</m>
<m p="bench/agentloop/analyze.py:247" in="consistency">if r.get( "status" ) != "ok" or r.get( field ) is None:             excluded[ r["arm"] ] = excluded.get( r["arm"], 0 ) +</m>
<m p="bench/agentloop/analyze.py:282" in="analyze">if not paired:         out["note"] = "zero complete paired (baseline,ripwire_cli) runs — nothing to analyze yet"      </m>
<m p="bench/agentloop/analyze.py:321" in="print_report">if contaminated:         print( f"  ** {contaminated} baseline run(s) invoked ripwire despite the no-ripwire contract " </m>
<m p="bench/agentloop/analyze.py:327" in="print_report">if "note" in out:         print( f"  {out['note']}" ); return</m>
<m p="bench/agentloop/analyze.py:351" in="_cell">if not c["n"]:         return "n/a"</m>
<m p="bench/agentloop/analyze.py:369" in="print_cost_accounting">if not arms:         return</m>
<m p="bench/agentloop/analyze.py:375" in="print_cost_accounting">if row["n_split_unmeasured"]:             print( f"      ^ {row['n_split_unmeasured']} of {row['runs']} {arm} run(s) car</m>
<m p="bench/agentloop/analyze.py:379" in="print_cost_accounting">if out.get( "n_headline_floor_runs" ):         print( f"    ** {out['n_headline_floor_runs']} opencode run(s) predate th</m>
<m p="bench/agentloop/analyze.py:390" in="print_consistency">if not row["n_tasks"]:                 continue</m>
<m p="bench/agentloop/analyze.py:462" in="self_test">if out["n_pairs"] != 27: failures.append( f"expected 27 paired runs, got {out['n_pairs']}" )</m>
<m p="bench/agentloop/analyze.py:463" in="self_test">if out["n_incomplete"] != 2:         failures.append( f"expected 2 incomplete pairs (the orphan + the contaminated-basel</m>
<m p="bench/agentloop/analyze.py:466" in="self_test">if out["n_repos"] != 3: failures.append( f"expected 3 repos, got {out['n_repos']}" )</m>
… [73 more display lines; full output is 17074 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --match='(if_statement) @i'`

*The same shape query WITH an explicit capture — identical hits, no auto_captured= attribute.*

**wall time: 4.64s**

`````
<!-- ripwire match schema=ripwire.match/v1: tree-sitter structural query: <m p= in=> captured nodes with their enclosing symbol; grammars=/eligible_files= the scope. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). counts_floor=1: every count is a FLOOR, never a total. hits_capped=1: hits= is a floor. root=: p= relative to it. of_files=: indexed files in all (eligible_files= of them are in the query's languages). -->
<match schema="ripwire.match/v1" hits="5000" shown="100" capped="1" total="5000" has_more="1" next_offset="100" offset="0" limit="0" counts_floor="1" hits_capped="1" grammars="cpp,c,python,go,typescript,tsx,swift,objc,javascript,bash,java,csharp,php,dart,lua,gdscript" eligible_files="4030" of_files= … [line truncated: 16 more bytes on this line]
<m p="bench/agentloop/analyze.py:38" in="load_results">if data.get( "schema" ) != SCHEMA:         raise SystemExit( f"{path}: unexpected schema {data.get('schema')!r} (expecte</m>
<m p="bench/agentloop/analyze.py:49" in="load_results">if not str( data.get( "tasks_lock_content_sha256", "" ) ).startswith( "questions:" ):         train_repos = select_tasks</m>
<m p="bench/agentloop/analyze.py:51" in="load_results">if train_repos:             raise SystemExit(                 f"{path}: records from repo(s) that re-derive to LocBench </m>
<m p="bench/agentloop/analyze.py:73" in="pair_by_task_seed">if base and ctx and base["status"] == "ok" and ctx["status"] == "ok":             paired.append( ( instance_id, base["re</m>
<m p="bench/agentloop/analyze.py:102" in="clustered_bootstrap_lower">if not repos: return 0.0, []</m>
<m p="bench/agentloop/analyze.py:118" in="loc_hit_delta">if base["localization_hit"] is None or ctx["localization_hit"] is None: return 0.0</m>
<m p="bench/agentloop/analyze.py:127" in="paired_ratio">if bv: ratios.append( cv / bv - 1 )</m>
<m p="bench/agentloop/analyze.py:128" in="paired_ratio">if not ratios: return None, None</m>
<m p="bench/agentloop/analyze.py:147" in="substitution_rate">if rw is None or native is None:         return None</m>
<m p="bench/agentloop/analyze.py:166" in="_events_path">if path and not pathlib.Path( path ).exists() and results_dir is not None:         moved = pathlib.Path( results_dir ) /</m>
<m p="bench/agentloop/analyze.py:178" in="run_accounting">if not _is_old_record( rec ):         return { f: rec.get( f ) for f in cost_accounting.ACCOUNTING_FIELDS }</m>
<m p="bench/agentloop/analyze.py:190" in="normalize_headline">if rec.get( "harness" ) != "opencode" or not _is_old_record( rec ):         return rec</m>
<m p="bench/agentloop/analyze.py:197" in="normalize_headline">if any( v is not None for v in sums.values() ):         return dict( rec, **sums )</m>
<m p="bench/agentloop/analyze.py:199" in="normalize_headline">if any( rec.get( f ) is not None for f in HEADLINE_FIELDS ):         return dict( rec, headline_floor=True )</m>
<m p="bench/agentloop/analyze.py:214" in="cost_rollup">if v is None:                 continue</m>
<m p="bench/agentloop/analyze.py:219" in="cost_rollup">if any( vals.get( f ) is None for f in ( "split_uncached_in", "split_cache_read", "split_output" ) ):             unmeas</m>
<m p="bench/agentloop/analyze.py:247" in="consistency">if r.get( "status" ) != "ok" or r.get( field ) is None:             excluded[ r["arm"] ] = excluded.get( r["arm"], 0 ) +</m>
<m p="bench/agentloop/analyze.py:282" in="analyze">if not paired:         out["note"] = "zero complete paired (baseline,ripwire_cli) runs — nothing to analyze yet"      </m>
<m p="bench/agentloop/analyze.py:321" in="print_report">if contaminated:         print( f"  ** {contaminated} baseline run(s) invoked ripwire despite the no-ripwire contract " </m>
<m p="bench/agentloop/analyze.py:327" in="print_report">if "note" in out:         print( f"  {out['note']}" ); return</m>
<m p="bench/agentloop/analyze.py:351" in="_cell">if not c["n"]:         return "n/a"</m>
<m p="bench/agentloop/analyze.py:369" in="print_cost_accounting">if not arms:         return</m>
<m p="bench/agentloop/analyze.py:375" in="print_cost_accounting">if row["n_split_unmeasured"]:             print( f"      ^ {row['n_split_unmeasured']} of {row['runs']} {arm} run(s) car</m>
<m p="bench/agentloop/analyze.py:379" in="print_cost_accounting">if out.get( "n_headline_floor_runs" ):         print( f"    ** {out['n_headline_floor_runs']} opencode run(s) predate th</m>
<m p="bench/agentloop/analyze.py:390" in="print_consistency">if not row["n_tasks"]:                 continue</m>
<m p="bench/agentloop/analyze.py:462" in="self_test">if out["n_pairs"] != 27: failures.append( f"expected 27 paired runs, got {out['n_pairs']}" )</m>
<m p="bench/agentloop/analyze.py:463" in="self_test">if out["n_incomplete"] != 2:         failures.append( f"expected 2 incomplete pairs (the orphan + the contaminated-basel</m>
<m p="bench/agentloop/analyze.py:466" in="self_test">if out["n_repos"] != 3: failures.append( f"expected 3 repos, got {out['n_repos']}" )</m>
… [73 more display lines; full output is 16958 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --query="teleport pagerank" --top-k=5`

*Raw BM25 ranking (debug lens; --for is the real verb).*

**wall time: 2.84s**

`````
<!-- routed: subtoken+body:broad -->
<!-- ripwire query schema=ripwire.query/v1: lexical-rank map for the query term, the map's row vocabulary. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. f p=: a file; s t= n=: kind, name; c n=: a resolved callee. s k=: rank. -->
<!-- files=5324 symbols=53440 edges=55370 shown=5 est_tokens=1197 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.query/v1" root="." est_tokens="1197">
<f p="src/serialize.h">
<s t="var" n="kChurnRankLegend" sc="rw" k="20.1369">
</s>
</f>
<f p="src/mcpverbs.h">
<s t="fn" n="rankByText" sc="rw" k="16.2629">
<c n="takeRank"/>
<c n="rankGraph"/>
<c n="hits"/>
<c n="rrfFuse"/>
<c n="getIndex"/>
<c n="captureXml"/>
<c n="serialize"/>
</s>
</f>
<f p="src/gitmine.h">
<s t="fn" n="churnPriorFromFreq" sc="rw" k="13.7496">
<c n="DISCLOSE"/>
</s>
</f>
<f p="src/pagerank.cpp">
<s t="fn" n="pageRankDouble" sc="rw" amb="3" k="13.6031">
<c n="ASSUME"/>
<c n="DASSERT"/>
<c n="DISCLOSE"/>
<c n="verifyCsr"/>
… [20 more display lines; full output is 2996 bytes on 1 raw line(s)]
`````


---

# zoom the detail ladder

## `./build/ripwire . --for="pagerank power iteration" --detail=2`

*Importance-weighted detail: FULL bodies for top-2, signatures for the rest.*

**wall time: 7.49s**

`````
<ctx task="pagerank power iteration" route="subtoken+body" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="6" schema="ripwire.for/v1" budget_bytes="10000" doc_mentions_capped="1" doc_mentions_total="19" est_tokens="4560" page="1" pages="3" withheld_bytes="12062" continued="tail … [line truncated: 110 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="13" docs_dropped="22" docs_after_code="7" files_first="6" next="--for='pagerank power iteration' --signatures-only --token-budget=6000" rseq="1">
<![CDATA[<d l="422" e="422" n="kScoreTieAbsEps" sc="rw" p="src/eval.h" churn="18" amp="51" pure="1" r="1" next="--expand=src/eval.h:kScoreTieAbsEps">
<doc>NodeId order. Renumbering an otherwise-identical graph (the exact &quot;same probe file, different so…</doc>inline constexpr float kScoreTieAbsEps = 1e-6f</d>
<d l="99" e="206" n="pageRankDouble" sc="rw" p="src/pagerank.cpp" cx="19" ccx="34" in="2" churn="14" amp="47" tested="1">
<doc>The PageRank power iteration itself — the numeric kernel every ranked document&apos;s order comes f…</doc>PageRankRun pageRankDouble( const sparseCsr&lt;float&gt;&amp; inEdges, std::span&lt;const double&gt; weightedOutDegree, std::span&lt;const double&gt; teleport, std::span&lt;double&gt; r … [line truncated: 10 more bytes on this line]
<d l="31" e="44" n="PageRankRun" sc="PageRankRun" p="src/pagerank.h" churn="8" amp="40"><doc>maxIterationCount` with the L1 residual still above `tolerance`, so `rank` is a TRUNCATION of th…</doc>struct PageRankRun</d>
<d l="51" e="56" n="RankDisclosure" sc="RankDisclosure" p="src/prconverge.h" churn="3" amp="27"><doc>What a ranked document discloses about the power iteration that ordered it. `isPageRank == false…</doc>struct RankDisclosure</d>
src/mcpverbs.h:511-551 rankByText sc=rw cx=8 ccx=13 in=1 churn=746 amp=787 | inline std::string rankByText( const std::string& root, std::string_view mode, int topK, bool stable = false )
src/graph.h:12529-12534 RankedGraph sc=RankedGraph churn=784 amp=1019 | struct RankedGraph
src/slice.h:1372-1393 sliceRdIterationCeiling sc=slicev cx=9 ccx=12 in=1 churn=56 amp=106 | inline std::uint32_t sliceRdIterationCeiling() noexcept
<d l="2597" e="2601" n="kChurnRankLegend" sc="rw" p="src/serialize.h" churn="557" amp="667" pure="1">inline constexpr const char* kChurnRankLegend = &quot;&lt;!-- rank_by=churn: k= is PageRank re-run with the teleport BIASED by git CHANGE-FREQUENCY over window= &quot; &quot;(a c…</d>
src/prconverge.h:73-144 renderDisclosure sc=rw cx=12 ccx=15 in=15 churn=3 amp=42 | inline std::string renderDisclosure( const RankDisclosure& d, DiscloseAs as )
src/pagerank.h:11-16 PageRankConfig sc=PageRankConfig churn=8 amp=40 | struct PageRankConfig
scripts/optremarks.py:151-176 COLD_FILES
src/graph.h navRelevanceWeight
src/pagerank.cpp:54-75 testIterationCeiling
src/graph.h:12538-12566 rankGraphTeleport
src/infra/os_win32_logic.h:1247-1247 kPowerShellPathPrependScope
src/infra/os_win32_logic.h powerShellPathPrependHint
src/infra/os.h:1346-1346 path_prepend_hint
src/infra/os_win32_logic.h powerShellSingleQuote
src/infra/dynamic_map.hpp:2198-2206 dynamic_map::leftmost_leaf
src/pagerank.h PageRankRun::disclose
src/infra/dynamic_map.hpp reverse_iterator
src/serialize.h rankByLegendFor
scripts/optremarks.py HOT_FILES
src/main.cpp:1447-1466 discloseUniformChurnFallback
src/verbs_doctor.h:294-299 doctorPathPrependLine
src/verbs_doctor.h doctorWhichRipwire
… [93 more display lines; full output is 9963 bytes on 115 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 6 docs, 4 symbols; doc_mentions=] -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --pack-signatures --top-k=10`

*Body-elided decl skeletons — recounted on this corpus. Measured as element bytes: the <d> signature+doc elements --pack-signatures emits, against the SAME symbols' full <b> bodies from --expand, with the CORPUS-ROOT PREFIX SUBTRACTED FROM BOTH SIDES. That subtraction is the whole methodology and the figure is meaningless without it: the root repeats inside every element's id= and p=, it is not what this verb elides, and counting it makes the headline a function of how deep the checkout happens to sit on disk — on one corpus, three spellings of the same root read 18.6 points apart before the subtraction and agree exactly after it. Root-neutralised on THIS repo: 88.3% fewer bytes at top-10, 87.4% at top-50, 88.6% at top-100 (re-derived 2026-11-21 when train 1118a's qualified C++ calls began binding the namespace their qualifier names (qual-ns-call-bind; with the train's other lanes this repo's graph went from 44,435 to 44,883 edges on main 5df5a26be): the ranked top-10 lost the RW_CHECK_ macro and gained enumcount.h's enumTableAt, whose signature is most of its short body, from 89.7/88.0/87.8 (main 5df5a26be recounts 90.0/88.5/88.8); before that, re-derived 2026-10-10 when the C++ standard-member gate stopped std::vector/std::string calls such as out.push_back() and s.empty() from binding to in-tree namesakes by name: the ranked top-10/50 lost one-line container accessors (svector::push_back, WidePath::c_str, every empty) and gained one-line forwarding helpers and macros (kindIs, ASSUME, formatTo, emitTo) whose signature is nearly the whole body, so less of the set is elidable, from 92.7/88.7/87.6; before that, re-derived 2026-09-20 when the native Windows port landed: src/infra/os_win32.cpp and os_win32_logic.h are ~3,900 lines of new, heavily commented infra that the ranked top-10/50/100 now reach, and their bodies are this ratio's DENOMINATOR, so the figure rises without --pack-signatures eliding anything new, from top-50 87.1. Measured by test/showcasecapturecheck.sh's own recount arm on the combined tree, which is the gate that would otherwise report the drift; before that, re-derived 2026-09-17 at the self-check macro vocabulary rename: VERIFY/VERIFY_TEXT/VERIFY_DEBUG_ONLY/VERIFY_NOT_REACHED/VERIFY_SAME_THREAD/VERIFY_NO_ALIAS*/DYNMAP_VERIFY/DEGRADED_PATH_ALERT renamed to ASSUME/EXPECTS/ENSURES/DASSERT/UNREACHABLE/ASSUME_SAME_THREAD*/ASSUME_NO_ALIAS*/DYNMAP_ASSUME/DISCLOSE (plus new VALIDATE sites) across 839 identifier renames in 179 files, and a hand-written Diagnostics.h/diagnostics.cpp replacing the old ones outright: this moves both WHICH symbols the ranked top-10/50/100 hold and how large their bodies are, from top-50 85.2. A real re-derivation of a corpus that changed, not a tolerance edit; previously re-derived 2026-09-12 when the <d> rows dropped the path-repeating id= for the short sc= scope: the signature side shrank, the bodies did not; before that, 89.5% / 81.8% / 84.3% re-derived 2026-09-10 at the sibs= cap raise: kMaxExpandSibs went 8 -> 100, so --expand's <b> bodies now carry the file context the old cap hid — 89.3% of all sibling names — and the body side is this ratio's DENOMINATOR, so the figure rises without --pack-signatures eliding anything new. Measured on a fixed tree with the top-50 membership and the signature side unchanged: top-50 from 71.0. A real re-derivation of a corpus that changed, not a tolerance edit; previously re-derived 2026-09-09 at the printf-family -> std::print conversion: converting ~1,500 emitter call sites to rw::emitTo/emitRaw/formatTo across 93 files changes how large the ranked symbols' BODIES are, and the body side is this ratio's denominator — top-50 from 72.3. A real re-derivation of a corpus that changed, not a tolerance edit; previously re-derived 2026-09-08 at the confident-zero round, issues #62/#63/#66: that change adds symbols to src/graphlegend.h and the new src/preprocdead.h and re-homes two long comment blocks from call sites onto the helpers they explain, which moves both WHICH symbols the ranked top-50 holds and how large their bodies are — top-50 from 74.0. A real re-derivation of a corpus that changed, not a tolerance edit; previously re-derived 2026-09-06 at the stranger-audit fix round: the doctor, cache-sweep and html-provenance bodies grew this corpus's BODY side, moving top-50 from 75.6 — a real re-derivation, not a tolerance edit; before that, re-derived 2026-09-05 at the capture-audit close: lane L7's P16 caps --expand's sibs= at 8 names, which SHRINKS the body side of this ratio and moved the figure down from 84.5/80.2/80.6 — the V1 2026-08-15 re-center, when sibs=/inc= first grew the body side from 70.0/61.0/63.8, in reverse; both were real re-derivations, not tolerance edits). top-50 is the number to quote, because the sigs payload is top-50 regardless of --top-k and is therefore what THIS command emits. A single small/trivial body can still invert it (signature+doc bigger than the body), like the --format=columnar sibling below. test/showcasecapturecheck.sh (C) re-derives all three from this repo every run, in the same quantity, and fails if the caption and the recount drift apart.*

**wall time: 2.87s**

`````
<ctx schema="ripwire.pack-signatures/v1">
<!-- ripwire pack-signatures schema=ripwire.pack-signatures/v1: the ranked map plus <sigs>
<d l= n= sc= pure=> signature rows. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven  … [line truncated: 1430 more bytes on this line]
<!-- files=5324 symbols=53440 edges=55370 shown=10 est_tokens=5537 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r root="." est_tokens="6690" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
<s t="macro" n="RW_ASSUME_" overloads="2" k="0.0017">
<c n="RW_CHECK_"/>
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw" k="0.0019">
</s>
<s t="fn" n="rootRelPath" sc="rw" k="0.0017">
<c n="relForHash"/>
</s>
</f>
<f p="src/infra/sortutil.h" layer="infra">
… [130 more display lines; full output is 13822 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --outline=rankGraphTeleport --top-k=0`

*Control-flow skeleton of one symbol, payload-only via the new --top-k=0.*

**wall time: 2.37s**

`````
<!-- ripwire pack-signatures schema=ripwire.pack-signatures/v1: the ranked map plus <sigs>
<d l= n= sc= pure=> signature rows. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. -->
<ctx schema="ripwire.pack-signatures/v1" root="." est_tokens="327">
<outline>
<o t="fn" l="12538" p="src/graph.h" n="rankGraphTeleport">
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )
{
    PROFILE_SCOPE_DESCRIBE( "rankGraph: PageRank (power iteration)" );
    const std::vector<float> pw = biasPrior( g, p );
    const std::size_t N = pw.size();
    std::vector<double> teleport( pw.begin(), pw.end() );
    std::vector<double> rankDouble( N, 0.0 );
    PageRankRun         run{};   // an N == 0 graph never enters the kernel: { 0, converged } — see PageRankRun
    if( N )
    {
  ...
    }
    std::vector<float> r( N, 0.f );
    std::transform( rankDouble.begin(), rankDouble.end(), r.begin(), []( double value ) { return float( value ); } );
    return { std::move( r ), run.iterationCount, run.hasConverged };
}
]]></o></outline></ctx>
`````

## `./build/ripwire . --outline=rankGraphTeleport:1-10 --top-k=0`

*CHANGED: a line range on --outline is now STRIPPED with a stderr note (it used to refuse).*

**wall time: 2.49s**

`````
<!-- ripwire pack-signatures schema=ripwire.pack-signatures/v1: the ranked map plus <sigs>
<d l= n= sc= pure=> signature rows. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. -->
<ctx schema="ripwire.pack-signatures/v1" root="." est_tokens="327">
<outline>
<o t="fn" l="12538" p="src/graph.h" n="rankGraphTeleport">
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )
{
    PROFILE_SCOPE_DESCRIBE( "rankGraph: PageRank (power iteration)" );
    const std::vector<float> pw = biasPrior( g, p );
    const std::size_t N = pw.size();
    std::vector<double> teleport( pw.begin(), pw.end() );
    std::vector<double> rankDouble( N, 0.0 );
    PageRankRun         run{};   // an N == 0 graph never enters the kernel: { 0, converged } — see PageRankRun
    if( N )
    {
  ...
    }
    std::vector<float> r( N, 0.f );
    std::transform( rankDouble.begin(), rankDouble.end(), r.begin(), []( double value ) { return float( value ); } );
    return { std::move( r ), run.iterationCount, run.hasConverged };
}
]]></o></outline></ctx>
`````

stderr:

`````
ripwire: --outline=rankGraphTeleport:1-10: --outline has no line-range form — outlining the whole symbol (use --expand=rankGraphTeleport:1-10 for a body slice)
`````

## `./build/ripwire . --expand=rankGraphTeleport --top-k=0`

*Full body + inline callee signatures.*

**wall time: 2.34s**

`````
<ctx schema="ripwire.expand/v1" root="." est_tokens="1223">
<!-- ripwire expand schema=ripwire.expand/v1: full bodies: <bodies shown= total= capped=> of <b t= l= p= n= sibs= sibs_total= sibs_capped= inc=>; <calls>
<c n= l= p=> resolved callees (p= when not the b's file). window: shown= total= capped= (capped=1 cut). sibs_capped=/inc_capped=: 1 = cut. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. inc_total=N: the file's true include/import count; inc= lists the first 2 … [line truncated: 303 more bytes on this line]
<bodies shown="1" total="1" capped="0">
<b t="fn" l="12538" p="src/graph.h" n="rankGraphTeleport" sibs="&lt;file-scope&gt;,DeclinedSiteKind,kNoDeclinedList,ProvenSite,operator&lt;=&gt;,provenSiteCountsFor,Graph,localityKeyAt,ImplementorRow,implementorClosure,LegoClosure,LegoClosureWalk,LegoClosureWalk,take,boundOf,add,expand,legoImplement … [line truncated: 1643 more bytes on this line]
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )
{
    PROFILE_SCOPE_DESCRIBE( "rankGraph: PageRank (power iteration)" );
    const std::vector<float> pw = biasPrior( g, p );
    const std::size_t N = pw.size();
    std::vector<double> teleport( pw.begin(), pw.end() );
    std::vector<double> rankDouble( N, 0.0 );
    PageRankRun         run{};   // an N == 0 graph never enters the kernel: { 0, converged } — see PageRankRun
    if( N )
    {
        double teleportMass = 0.0;
        for( const double value : teleport )
        {
            teleportMass += value;
        }
        if( teleportMass > 0.0 )
        {
            const double inverseMass = 1.0 / teleportMass;
            for( double& value : teleport )
            {
                value *= inverseMass;
            }
        }
        run = pageRankDouble( g.inEdges, g.wOutDeg, teleport, rankDouble, PageRankConfig{ .alpha = double( alpha ) } );
    }
… [13 more display lines; full output is 4684 bytes on 29 raw line(s)]
`````

## `./build/ripwire . --expand=rankGraphTeleport:1-12 --top-k=0`

*Body SLICE: lines 1..12 of the symbol's own body, with lines="lo-hi/total" marking it partial.*

**wall time: 4.20s**

`````
<ctx schema="ripwire.expand/v1" root="." est_tokens="1062">
<!-- ripwire expand schema=ripwire.expand/v1: full bodies: <bodies shown= total= capped=> of <b t= l= p= n= sibs= sibs_total= sibs_capped= inc=>; <calls>
<c n= l= p=> resolved callees (p= when not the b's file). window: shown= total= capped= (capped=1 cut). sibs_capped=/inc_capped=: 1 = cut. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. inc_total=N: the file's true include/import count; inc= lists the first 2 … [line truncated: 303 more bytes on this line]
<bodies shown="1" total="1" capped="0">
<b t="fn" l="12538" p="src/graph.h" n="rankGraphTeleport" lines="1-12/29" sibs="&lt;file-scope&gt;,DeclinedSiteKind,kNoDeclinedList,ProvenSite,operator&lt;=&gt;,provenSiteCountsFor,Graph,localityKeyAt,ImplementorRow,implementorClosure,LegoClosure,LegoClosureWalk,LegoClosureWalk,take,boundOf,add,expa … [line truncated: 1659 more bytes on this line]
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )
{
    PROFILE_SCOPE_DESCRIBE( "rankGraph: PageRank (power iteration)" );
    const std::vector<float> pw = biasPrior( g, p );
    const std::size_t N = pw.size();
    std::vector<double> teleport( pw.begin(), pw.end() );
    std::vector<double> rankDouble( N, 0.0 );
    PageRankRun         run{};   // an N == 0 graph never enters the kernel: { 0, converged } — see PageRankRun
    if( N )
    {
        double teleportMass = 0.0;
        for( const double value : teleport )]]>
<calls total="4">
<c n="biasPrior" l="12497">inline std::vector&lt;float&gt; biasPrior( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p )</c>
<c n="PROFILE_SCOPE_DESCRIBE" l="1282" p="src/infra/profileScope.h">#define PROFILE_SCOPE_DESCRIBE( desc )</c>
<c n="PROFILE_SCOPE_DESCRIBE" l="1296" p="src/infra/profileScope.h">#define PROFILE_SCOPE_DESCRIBE( desc )</c>
<c n="pageRankDouble" l="99" p="src/pagerank.cpp">PageRankRun pageRankDouble( const sparseCsr&lt;float&gt;&amp; inEdges, std::span&lt;const double&gt; weightedOutDegree, std::span&lt;const double&gt; teleport, std::span&lt;double&gt; rank, PageRankConfig config )</c>
</calls>
</b>
</bodies>
</ctx>
`````

## `./build/ripwire . --expand=collapseBlankLineRuns --top-k=0 --compress`

*Comments stripped + blank runs collapsed — collapseBlankLineRuns is --compress's own second step (compressBody is now the one-line stripCommentsKeepLiterals-then-collapse pipeline, with nothing left to strip), chosen because it is comment-heavy enough to show a real reduction (a symbol with no comments or blank runs reads byte-identical, or a few bytes larger for the compress attribute, under a caption promising a difference).*

**wall time: 3.32s**

`````
<ctx schema="ripwire.expand/v1" root="." est_tokens="1044">
<!-- ripwire expand schema=ripwire.expand/v1: full bodies: <bodies shown= total= capped=> of <b t= l= p= n= sibs= sibs_total= sibs_capped= inc=>; <calls>
<c n= l= p=> resolved callees (p= when not the b's file). window: shown= total= capped= (capped=1 cut). sibs_capped=/inc_capped=: 1 = cut. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. inc_total=N: the file's true include/import count; inc= lists the first 2 … [line truncated: 200 more bytes on this line]
<bodies shown="1" total="1" capped="0" compress="1">
<b t="fn" l="5226" p="src/serialize.h" n="collapseBlankLineRuns" sibs="&lt;file-scope&gt;,xmlSafeByte,xmlScrubIsLossy,xmlControlCharRef,eraseAbsentClause,spliceClauseAfter,kXmlEscapeByteset,escapeXml,kMultiRootTableLegend,multiRootTableLegend,xmlCommentText,ctxRootOpen,ctxRootOpenParts,ctxRootJsonSc … [line truncated: 2025 more bytes on this line]
<![CDATA[inline std::string collapseBlankLineRuns( std::string_view text )
{
    std::string result;
    result.reserve( text.size() );
    std::size_t blanks = 0;   
    std::size_t pos    = 0;
    while( pos < text.size() )
    {
        const std::size_t      eol  = std::min( text.find( '\n', pos ), text.size() );
        const std::string_view line = text.substr( pos, eol - pos );
        if( line.find_first_not_of( " \t\r" ) != std::string_view::npos )   
        {
            blanks = 0;
            result.append( line );
            if( eol < text.size() )
            {
                result += '\n';
            }
        }

        else if( !result.empty() && ++blanks <= 2 )
        {
            result += '\n';   
        }
        pos = eol + 1;
    }
    while( !result.empty() && result.back() == '\n' )
    {
        result.pop_back();
    }
    return result;
}]]></b></bodies></ctx>
`````

## `./build/ripwire . --expand=readAckRecords --top-k=0 --no-redact`

*--no-redact: emit bodies verbatim (credential redaction is on by default).*

**wall time: 3.52s**

`````
<ctx schema="ripwire.expand/v1" root="." est_tokens="3127">
<!-- ripwire expand schema=ripwire.expand/v1: full bodies: <bodies shown= total= capped=> of <b t= l= p= n= sibs= sibs_total= sibs_capped= inc=>; <calls>
<c n= l= p=> resolved callees (p= when not the b's file). window: shown= total= capped= (capped=1 cut). sibs_capped=/inc_capped=: 1 = cut. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. <c via="name">: that callee matched by name alone (receiver unproven); it … [line truncated: 410 more bytes on this line]
<bodies shown="3" total="3" capped="0">
<b t="fn" l="11730" p="src/quality.h" n="readAckRecords" sibs="&lt;file-scope&gt;,QualityScanCounters,qualityScanCounters,qscanAdd,QualityScanCounterReporter,kBaselineFile,kMinCloneTokens,kCcxBar,kLocBar,kNestBar,kParamBar,kShortHorizonDays,kShortHorizonMinCommits,kReusedHelperMinFanin,kMinorCcxDelt … [line truncated: 1801 more bytes on this line]
<![CDATA[inline gtl::btree_map<std::string, AckRecord> readAckRecords( const std::string& path, std::size_t& badLines );]]>
</b>
<b t="fn" l="11732" p="src/quality.h" n="readAckRecords" sibs="&lt;file-scope&gt;,QualityScanCounters,qualityScanCounters,qscanAdd,QualityScanCounterReporter,kBaselineFile,kMinCloneTokens,kCcxBar,kLocBar,kNestBar,kParamBar,kShortHorizonDays,kShortHorizonMinCommits,kReusedHelperMinFanin,kMinorCcxDelt … [line truncated: 1801 more bytes on this line]
<![CDATA[inline gtl::btree_map<std::string, AckRecord> readAckRecords( const std::string& path )
{
    std::size_t ignored = 0;
    return readAckRecords( path, ignored );
}]]>
<calls total="1">
<c n="readAckRecords" l="11738">inline gtl::btree_map&lt;std::string, AckRecord&gt; readAckRecords( const std::string&amp; path, std::size_t&amp; badLines )</c>
</calls>
</b>
<b t="fn" l="11738" p="src/quality.h" n="readAckRecords" sibs="&lt;file-scope&gt;,QualityScanCounters,qualityScanCounters,qscanAdd,QualityScanCounterReporter,kBaselineFile,kMinCloneTokens,kCcxBar,kLocBar,kNestBar,kParamBar,kShortHorizonDays,kShortHorizonMinCommits,kReusedHelperMinFanin,kMinorCcxDelt … [line truncated: 1801 more bytes on this line]
<![CDATA[inline gtl::btree_map<std::string, AckRecord> readAckRecords( const std::string& path, std::size_t& badLines )
{
    badLines = 0;
    gtl::btree_map<std::string, AckRecord> out;
    // openRegularFileStream, not a stream opened on the name: a FIFO planted at the ledger's name blocked that open until
    // a writer appeared, so --quality-delta hung before any output, and a link to /dev/zero never reached end of file.
    // Anything that is not a regular file now reads as no ledger, and stderr says so (docparse.h). Still one line at a
    // time, as the std::ifstream it replaces read it: a large ledger is never held whole.
    rw::pathguard::NoFollowRead ledger = docparse::detail::openRegularFileStream( "the quality-acks ledger", path );
    std::string                 line;
    while( ledger.readLine( line ) )
    {
… [67 more display lines; full output is 11920 bytes on 68 raw line(s)]
`````

## `./build/ripwire . --pack-top-n=3 --top-k=0`

*Pack the top-3 ranked symbols' full bodies (deprecated verb; see stderr).*

**wall time: 3.28s**

`````
<ctx schema="ripwire.pack-top-n/v1" root="." est_tokens="17453">
<!-- ripwire pack-top-n schema=ripwire.pack-top-n/v1: the ranked map plus <src p=> bodies of the top-N symbols. window: shown= total= capped= (capped=1 cut). est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. <src truncated=1 lines=1-K/T>: cut at a line end at the byte budget; K of its T lines. <src_cut shown= total= capped=1 budget_bytes=>: files served of the top-N asked, the rest over the byte ceiling; unreadable=N not readable. -->
<src_cut shown="1" total="3" capped="1" budget_bytes="65536"/>
<src p="./src/graph.h" truncated="1" lines="1-980/19269">
<![CDATA[#pragma once

// graph.h — resolve references → graph, build the in-edge CSR for PageRank, and the
// resolved out-edges for serialization. Ranking lives in pagerank.cpp.

#include "model.h"
#include "elixir_resolve.h"      // lexical module/name/arity resolution; reuses cached Binding records
#include "filter.h"              // isTestPath — for the Q2 tested= post-pass
#include "pageview.h"            // LB-H: kImportReachRowCap — the import tier's display cap lives with the rest of the truncation vocabulary
#include "nextverb.h"            // cut-fix E: nextFlag / nextAttrXml — the import tier's importers_next=
#include "graphlegend.h"         // M15: graphGaugeAttrXml/Json + kGraphCountFloorAttrXml/Json — graphCountFloorAttrXml( g ) below
#include "lintrules.h"           // langOfPath / dependencyDialect — the file-language classification
                                 // restrictDependencyHealth() needs (owns the extension table, kept in sync
                                 // by hand with ingest.cpp's kLangTable per its own header comment)
#include "infra/sparseCsr.h"     // first-party infra math (src/infra/)
#include "infra/csrverify.h"     // structural gate, ASSUME'd after every production CSR build
#include "infra/hashutil.h"      // packPair — composite integer keys
#include "poolworkers.h"         // rw::choosePoolWorkers — ONE statement of a thread pool's worker count: its knob, its work, its ceiling, its memory
#include "memguard.h"            // rw::memguard::limits — the ONE hard memory limit; the resolve pool's cap reads it, never a second policy
#include "infra/os.h"            // rw::os::mem_footprint — what ingest has already spent, which that cap subtracts
#include "pagerank.h"            // double-precision PageRank kernel over float CSR storage
#include "prconverge.h"          // RankDisclosure — the power iteration's own account, carried with its result
#include "smallvec.h"            // rw::SmallVec — THE ONE ALIAS (src/smallvec.h picks the implementation)
#include "resolve.h"             // P2-D one-hop type narrowing (Rule 1: class membership) — applied before the name-based fallback
#include "receiverevidence.h"    // FE-B: typed receivers RESOLVE; a call nothing proves keeps its rows marked via="name"
#include "ifacedispatch.h"       // lane L6: a call on an interface-typed receiver names its implementors' methods (BaseBound)
… [954 more display lines; full output is 66219 bytes on 980 raw line(s)]
`````

stderr:

`````
ripwire: --pack-top-n is deprecated — use --pack-task/--detail instead (unchanged behavior for now)
`````


---

# assess quality / structure

## `./build/ripwire . --metrics --top-k=10`

*Fan-in/out + complexity annotations on the map.*

**wall time: 6.22s**

`````
<!-- ripwire metrics schema=ripwire.metrics/v1: the ranked map with per-symbol metrics. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <s tested=1>: a non-test row an indexed test transitively reaches over call edges; reached, not asserted (absent otherwise, never 0). <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. locals_floor=1: locals= is a floor. role=hub: in= is 8 or more. s in= out= cx= ccx= loc= params= nest= cbo= lcom4= amp=: callers, callees, cyclomatic/cognitive complexity, lines, parameters, nesting depth, out-coupling (distinct in-repo targets; never summed with in=), class cohesion, callers + co-changed files. ev=/ev_why=: essential complexity (2+: jumps block extract-method; absent: 1) / the jumps behind it, tag:count. ev_floor=1: ev= is a FLOOR; noreturn calls, macro-hidden exits and unresolved gotos are unseen. layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none. l=N: start line; only on a same-name overload's row, one row per body (bodyless decls fold into overloads=). f p=: a file; s t= n=: kind, name; c n=: a resolved callee. s k=: rank. -->
<!-- files=5324 symbols=53440 edges=55370 shown=10 est_tokens=5702 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.metrics/v1" root="." est_tokens="5702" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" in="134" out="0" cx="7" ccx="4" role="hub" loc="4" params="1" nest="0" locals="0" locals_floor="1" cbo="0" amp="221" tested="1" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" in="490" out="0" cx="3" ccx="3" role="hub" loc="11" params="2" nest="2" locals="0" locals_floor="1" cbo="0" amp="503" tested="1" k="0.0028" ev="3" ev_floor="1" ev_why="guard-return:1">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" in="166" out="2" cx="0" ccx="0" role="hub" loc="2" cbo="2" amp="237" tested="1" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
<s t="macro" n="RW_ASSUME_" l="328" in="3" out="1" cx="0" ccx="0" loc="2" cbo="1" amp="74" tested="1" k="0.0017">
<c n="RW_CHECK_"/>
</s>
<s t="macro" n="RW_ASSUME_" l="370" in="3" out="3" cx="0" ccx="0" loc="7" cbo="3" amp="74" tested="1" amb="1" k="0.0017">
<c n="RW_ASSUME_RELEASE_" prov="split"/>
<c n="RW_ASSUME_RELEASE_" prov="split"/>
<c n="RW_ASSUME_RELEASE_" prov="split"/>
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw" in="70" out="0" cx="17" ccx="13" role="hub" loc="35" params="2" nest="2" locals="2" locals_floor="1" cbo="0" amp="652" tested="1" k="0.0019">
</s>
<s t="fn" n="rootRelPath" sc="rw" in="279" out="1" cx="2" ccx="1" role="hub" loc="5" params="2" nest="1" locals="1" locals_floor="1" cbo="1" amp="861" tested="1" k="0.0017">
<c n="relForHash"/>
… [116 more display lines; full output is 14153 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --deps`

*File->file dependency graph (god-files, cycles).*

**wall time: 2.43s**

`````
<!-- ripwire deps schema=ripwire.deps/v1: file-to-file include/import view, heaviest cone first: <f p= afferent= includes= instab= transitive=>, <health>, <godfiles>, <cycles>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). graph_partial=1: measured over resolved edges; unresolved imports could add, merge or remove cycles and change ratios. no_file_edges=LANGS: this build resolves almost none of these languages' imports to files (Go only across go.mod replace); counts over them (ca/ce and violations= of the arch verb) are floors over the resolved edges only, and a coupling number absent beside it is unknown, not zero. unmeasured_files=N: files in the no_file_edges= languages; an edge to or from them is in a count only where this build resolved it. masked_files=N: no_file_edges= files, left out of dep_files=/ccd/nccd/shape and propagation_cost (an edgeless one would count as a cone of one; one with an edge has only a floor). health cyclic_files=N: dep_files= files inside an include cycle (all cycles, not only the listed ones); absent at 0. health containment_edges=N: Rust mod x; pairs whose only directive is the declaration, out of transitive=/cycles/ccd/shape, in Ca/Ce. root=: p= relative to it. files=N: files with at least one include/import directive; this listing's denominator (health files= = corpus). violations=N: edges into a file more unstable by over 0.05 (Martin I); only the worst 12 are listed. from=: the including file of a stable-deps violation; it depends on the more unstable to=. gap=: instab of to= minus instab of from=, project includes only; worst first. godfiles f layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none. layer=test only for a file under a test directory whose dependents are all test paths, by path. health dep_files=N: dependency-capable files (dep_langs=), the ccd/acd/nccd denominator. health dep_langs=: the languages dep_files= counts; compare its numbers across builds only when equal. ccd=/acd=/nccd=: Lakos: sum of per-file transitive cones (self incl) / per file / over a balanced tree's. health shape=: tangled when cyclic_files= is 1 in 20 of dep_files= or more, else nccd= below 1 horizontal, from 1 vertical (a heuristic). health lazy_edges=N: in-closure (lazy) include pairs kept OUT of cones, cycles and ccd; absent at 0. cycle size=/cost=: files in that include cycle / size squared, the cycle's share of ccd=. cycle cut=/cutrefs=: SUGGESTED edge to break it (fewest directives) / that edge's directive count; nothing cut. inc t=: one include/import target as written; one with no edge did not resolve to an indexed file. -->
<deps schema="ripwire.deps/v1" files="2166" shown="40" capped="1" total="2166" has_more="1" next_offset="40" offset="0" limit="0" root="." no_file_edges="go,swift,java,cs,php,dart,kt,gd,clj" unmeasured_files="415" graph_partial="1">
<health files="5324" dep_files="4200" ccd="35521" acd="8.5" nccd="0.77" shape="horizontal" cyclic_files="15" masked_files="400" lazy_edges="82" containment_edges="147" dep_langs="cpp,py,ts,go,rs,swift,objc,js,sh,java,rb,cs,c,php,lua,ex,kt"/>
<godfiles total="1058" shown="12" capped="1">
<f p="test/lib/clean-env.sh" afferent="385" layer="test"/>
<f p="src/model.h" afferent="160"/>
<f p="src/infra/sortutil.h" afferent="132" layer="infra"/>
<f p="src/infra/emit.h" afferent="113" layer="infra"/>
<f p="src/infra/Diagnostics.h" afferent="92" layer="infra"/>
<f p="src/serialize.h" afferent="92"/>
<f p="src/graph.h" afferent="86"/>
<f p="src/infra/namesplit.h" afferent="57" layer="infra"/>
<f p="src/nextverb.h" afferent="52"/>
<f p="src/infra/os.h" afferent="49" layer="infra"/>
<f p="src/filter.h" afferent="46"/>
<f p="src/langfacts.h" afferent="40"/>
</godfiles>
<stabledeps violations="108">
<v from="src/graph.h" to="src/ifacedispatch.h" gap="0.56"/>
<v from="src/docparse.h" to="src/htmldoc.h" gap="0.55"/>
<v from="src/graph.h" to="src/argtypepick.h" gap="0.54"/>
<v from="src/graph.h" to="src/pincensus.h" gap="0.54"/>
<v from="src/graph.h" to="src/pyscopepin.h" gap="0.54"/>
<v from="src/graph.h" to="src/restlinks.h" gap="0.54"/>
<v from="src/gitstamp.h" to="src/quality.h" gap="0.51"/>
<v from="src/serialize.h" to="src/expandwindow.h" gap="0.50"/>
<v from="test/declinedsitefix/rb/lib/rake/task.rb" to="test/legotransitivefix/rb/task.rb" gap="0.50"/>
<v from="test/ifacedispatchfix/rs/src/render/mod.rs" to="test/ifacedispatchfix/rs/src/render/impls.rs" gap="0.47"/>
<v from="src/serialize.h" to="src/countfloor.h" gap="0.39"/>
<v from="src/quality.h" to="src/qcoupling.h" gap="0.33"/>
… [922 more display lines; full output is 26644 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --hotspots`

*Complexity x recent git churn (maintenance pain).*

**wall time: 10.81s**

`````
<!-- ripwire hotspots schema=ripwire.hotspots/v1: maintenance pain = churn x ccx over window=: <f p= churn= ccx= score= top= top_ccx= top_l=>; unranked_*= no churn/complexity. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). at=: commit+dirty+shallow. root=: p= relative to it. files=/ranked=: files in the window / those with both churn and complexity; ranked + unranked_no_churn + unranked_no_complexity = files. unranked_no_churn=/unranked_no_complexity=: files left out for no commit in window= / no measured complexity. -->
<!-- extent_suspect_syms=K on a row = K of the file's functions failed an extent/scope containment check (the map, the bundles and the skipped verb mark each one, reasons and all) and are LEFT OUT of that row's ccx=, score= and top=, so its ccx= is a FLOOR of the file's true sum rather than a total. unranked_extent_suspect= counts files with commits whose every scorable function was left out that way (or whose trusted remainder scores 0), so ranked= + unranked_no_churn= + unranked_no_complexity= + unranked_extent_suspect= = files= exactly. Absent = nothing excluded. -->
<hotspots schema="ripwire.hotspots/v1" window="12mo@HEAD" files="5324" ranked="1413" unranked_no_churn="0" unranked_no_complexity="3909" unranked_extent_suspect="2" shown="40" capped="1" total="1413" has_more="1" next_offset="40" offset="0" limit="0" root="." at="2d6423b14">
<f p="src/graph.h" churn="784" ccx="5225" score="4096400" top="buildGraph" top_ccx="382" top_l="11188"/>
<f p="src/quality.h" churn="823" ccx="3315" score="2728245" top="computeDelta" top_ccx="294" top_l="15501"/>
<f p="src/serialize.h" churn="557" ccx="2568" score="1430376" top="packSignatures" top_ccx="235" top_l="6673"/>
<f p="src/mcpverbs.h" churn="746" ccx="1402" score="1045892" top="runBatchSub" top_ccx="146" top_l="6558"/>
<f p="src/main.cpp" churn="582" ccx="1503" score="874746" top="dispatchMainBody" top_ccx="528" top_l="5483"/>
<f p="src/verbs_for.h" churn="527" ccx="1620" score="853740" top="runForLensPass" top_ccx="727" top_l="3913"/>
<f p="src/resolve.h" churn="257" ccx="2696" score="692872" top="buildPreciseIncludeAdjWithContext" top_ccx="106" top_l="5652"/>
<f p="src/cli.h" churn="795" ccx="785" score="624075" top="parseArgs" top_ccx="215" top_l="6449"/>
<f p="src/verbs_navigate.h" churn="383" ccx="1135" score="434705" top="runVerify" top_ccx="144" top_l="2493"/>
<f p="src/ingest_binds.h" churn="156" ccx="2605" score="406380" top="bindsVisitNode" top_ccx="103" top_l="7864"/>
<f p="src/compactlegend.h" churn="668" ccx="373" score="249164" top="applyCompactDialectOnce" top_ccx="49" top_l="3072"/>
<f p="src/mcp.h" churn="217" ccx="1005" score="218085" top="dispatchMcpLine" top_ccx="808" top_l="1157"/>
<f p="src/verbs_quality.h" churn="264" ccx="802" score="211728" top="runQualityViews" top_ccx="122" top_l="4427"/>
<f p="src/receiverevidence.h" churn="126" ccx="1629" score="205254" top="bareClassAt" top_ccx="77" top_l="816"/>
<f p="src/verbs_report.h" churn="133" ccx="1224" score="162792" top="runStructureText" top_ccx="270" top_l="3570"/>
<f p="src/ingest_sidecap.h" churn="207" ccx="776" score="160632" top="ffiVisitNode" top_ccx="63" top_l="219"/>
<f p="src/ingest_cache.h" churn="434" ccx="370" score="160580" top="saveCache" top_ccx="100" top_l="3805"/>
<f p="src/crossref.h" churn="115" ccx="1155" score="132825" top="mergeBasesByOneWalk" top_ccx="45" top_l="1627"/>
<f p="src/ingest_valuerefs.h" churn="88" ccx="1507" score="132616" top="classify" top_ccx="119" top_l="2533"/>
<f p="src/forliteral.h" churn="69" ccx="1794" score="123786" top="renderForLiteral" top_ccx="277" top_l="4198"/>
<f p="src/ingest_names.h" churn="102" ccx="1078" score="109956" top="braceBlockHoldsStatement" top_ccx="33" top_l="3090"/>
<f p="src/gitmine.h" churn="130" ccx="836" score="108680" top="applyCoChangeBoost" top_ccx="95" top_l="4261"/>
<f p="src/defectshape.h" churn="40" ccx="2618" score="104720" top="lexCpp" top_ccx="107" top_l="354"/>
<f p="src/valuerefindex.h" churn="85" ccx="1038" score="88230" top="resolveName" top_ccx="48" top_l="2251"/>
<f p="src/ingest_relations.h" churn="98" ccx="788" score="77224" top="captureFields" top_ccx="99" top_l="1565"/>
<f p="src/lexical.h" churn="106" ccx="720" score="76320" top="lexicalScoresNameExactTiered" top_ccx="68" top_l="1768"/>
<f p="src/packtask.h" churn="113" ccx="603" score="68139" top="packTaskBundleText" top_ccx="217" top_l="2407"/>
… [13 more display lines; full output is 6470 bytes on 1 raw line(s)]
</hotspots>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

## `./build/ripwire . --clones`

*Token-normalized duplicate bodies.*

**wall time: 13.44s**

`````
<!-- ripwire clones schema=ripwire.clones/v1: similar normalized-token bodies: <group type=2|3 gid= tokens= n= similarity=> of <f n= p=>; dup_loc=/dup_pct=; a group can span LANGUAGES and prints none, read p=. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). root=: p= relative to it. next=: the one pasteable follow-up. groups=/type3=: Type-2 and Type-3 group totals over all groups; total= is their sum. exempt_groups=N: groups whose members all sit on fixture/shell-runner paths quality-delta duplication ignores. idiom_groups=/demoted_groups=: groups of one recognized idiom / those quality-delta demotes to minor; floors. clone_groups=N: clusters after merging pairs (rows sharing gid=); a floor under type3_capped=1. total_loc=N: lines of every function body the detector considered; dup_pct= is dup_loc= over it. block=N: type=block rows, two bodies not alike as wholes sharing one contiguous 60+ token run; block_capped=1: the seed list was cut, a floor. group exempt=fixture|shell-runner: every member is on such a path; quality-delta duplication ignores it. group idiom=: the recognized shape every member spells: threshold-ladder, switch-name-table, builder-chain, one-statement, call-sequence. group type=block share=/lines=: the shared run over the smaller body / its line span; each f p= is the line the run starts on in that member. -->
<clones schema="ripwire.clones/v1" groups="214" type3="1216" exempt_groups="1020" idiom_groups="82" demoted_groups="46" clone_groups="560" dup_loc="12898" total_loc="388847" dup_pct="3.3" block="329" shown="83" capped="1" total="1759" has_more="1" next_offset="83" offset="0" limit="0" root="." next= … [line truncated: 23 more bytes on this line]
<group type="2" gid="374" tokens="605" n="2" exempt="fixture">
<f n="deskFiller" p="test/expandwindowfix/desk.ts:123"/>
<f n="gadgetFiller" p="test/expandwindowfix/gadget.h:131"/>
</group>
<group type="2" gid="49" tokens="338" n="3">
<f n="rw_is_ripwire_call" p="hooks/ripwire-claude-route.sh:191"/>
<f n="rw_is_ripwire_call" p="hooks/ripwire-codex-route.sh:104"/>
<f n="rw_is_ripwire_call" p="hooks/ripwire-nudge.sh:714"/>
</group>
<group type="2" gid="337" tokens="213" n="2" exempt="shell-runner">
<f n="call_sites" p="test/declinecheck.sh:116"/>
<f n="call_sites" p="test/usesselectorcheck.sh:55"/>
</group>
<group type="2" gid="467" tokens="211" n="4" exempt="shell-runner">
<f n="batch_sub" p="test/mcpclidiffcheck.sh:64"/>
<f n="batch_sub" p="test/mcptranchecheck.sh:55"/>
<f n="batch_sub" p="test/mcpw2fixcheck.sh:52"/>
<f n="batch_sub" p="test/mcpw3fixcheck.sh:51"/>
</group>
<group type="2" gid="279" tokens="210" n="2" exempt="shell-runner">
<f n="mcpfor" p="test/anchorhonestycheck.sh:41"/>
<f n="mcpfor" p="test/foranchornscheck.sh:33"/>
</group>
<group type="2" gid="494" tokens="198" n="2" exempt="shell-runner">
<f n="classify" p="test/preludevetocheck.sh:41"/>
<f n="classify" p="test/rustmacropathcheck.sh:53"/>
</group>
<group type="2" gid="330" tokens="175" n="2" exempt="shell-runner">
… [417 more display lines; full output is 23230 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --cochange`

*Files that change together in git (hidden coupling).*

**wall time: 11.03s**

`````
<!-- ripwire cochange schema=ripwire.cochange/v1: files that change together in git: <pair a= b= together= deg= conf_ab= conf_ba= surprising=>, or for of= <f p= together= conf_rev=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). at=: commit+dirty+shallow. root=: p= relative to it. pairs=N: file pairs with 3+ shared commits in window= (after min_recur), surprising or not. sub_windows=N: equal-commit-count slices of window=; the denominator of recur=. driver=a|b: the side whose changes best imply the other's, look there first; absent on a tie. recur=K: slices of sub_windows= the pair co-changed in; 1 = one burst, not a standing coupling. -->
<cochange schema="ripwire.cochange/v1" pairs="6625" window="18mo@HEAD" sub_windows="3" shown="30" capped="1" total="6625" has_more="1" next_offset="30" offset="0" limit="0" root="." at="2d6423b14">
<pair a="src/aliasdef.h" b="src/ingest_sidecap.h" together="5" deg="1.00" conf_ab="1.00" conf_ba="0.03" driver="a" recur="1" surprising="1"/>
<pair a="test/headsnapcachecheck.sh" b="test/qsnapcachecheck.sh" together="5" deg="1.00" conf_ab="1.00" conf_ba="0.83" driver="a" recur="3" surprising="1"/>
<pair a="test/mcplisttrimcheck.sh" b="test/mcpmanifestcheck.sh" together="5" deg="1.00" conf_ab="1.00" conf_ba="0.10" driver="a" recur="1" surprising="1"/>
<pair a="test/luacheck.sh" b="test/phpcheck.sh" together="4" deg="1.00" conf_ab="0.67" conf_ba="1.00" driver="b" recur="3" surprising="1"/>
<pair a="bench/scip_match_diag.py" b="bench/scip_pin_precision.py" together="4" deg="1.00" conf_ab="1.00" conf_ba="0.67" driver="a" recur="2" surprising="1"/>
<pair a="src/compactlegend.h" b="src/partialwarn.h" together="4" deg="1.00" conf_ab="0.01" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="src/layout.h" b="test/layoutfix/attrfields.h" together="4" deg="1.00" conf_ab="0.11" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="src/graph.h" b="test/fileset_unit.cpp" together="3" deg="1.00" conf_ab="0.00" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="src/binstale.h" b="src/crossref.h" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.03" driver="a" recur="2" surprising="1"/>
<pair a="test/elixircheck.sh" b="test/elixirsemanticcheck.sh" together="3" deg="1.00" conf_ab="0.12" conf_ba="1.00" driver="b" recur="2" surprising="1"/>
<pair a="test/fnslotcpp2/dep.cc" b="test/fnslotcpp2/use_bnd.cc" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.75" driver="a" recur="1" surprising="1"/>
<pair a="test/mcpslicecheck.sh" b="test/mcpverbscheck.sh" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.19" driver="a" recur="2" surprising="1"/>
<pair a="src/forroute.h" b="src/questionsubjectswitch.h" together="3" deg="1.00" conf_ab="0.18" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="src/fieldaffinity.h" b="test/accessshapefix/walks.cpp" together="3" deg="1.00" conf_ab="0.33" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="test/grepcontextcheck.sh" b="test/grepscancheck.sh" together="3" deg="1.00" conf_ab="1.00" conf_ba="1.00" recur="1" surprising="1"/>
<pair a="test/grepcheck.sh" b="test/grepscancheck.sh" together="3" deg="1.00" conf_ab="0.38" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="src/compactlegend.h" b="src/similarargs.h" together="3" deg="1.00" conf_ab="0.00" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="test/grepcheck.sh" b="test/grepcontextcheck.sh" together="3" deg="1.00" conf_ab="0.38" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="src/accessshape.h" b="test/accessshapefix/walks.cpp" together="3" deg="1.00" conf_ab="0.60" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="test/lib/sweeproot.sh" b="test/substrfiltercheck.sh" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.27" driver="a" recur="1" surprising="1"/>
<pair a="bench/scip_amb_precision.py" b="bench/svectorab.py" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.60" driver="a" recur="1" surprising="1"/>
<pair a="bench/scip_amb_precision.py" b="bench/slice/run_slicerecall.py" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.30" driver="a" recur="1" surprising="1"/>
<pair a="test/gatecountcheck.sh" b="test/regression.sh" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.00" driver="a" recur="2" surprising="1"/>
<pair a="test/pincensuscheck.sh" b="test/scipjoincheck.sh" together="3" deg="1.00" conf_ab="0.38" conf_ba="1.00" driver="b" recur="2" surprising="1"/>
<pair a="bench/mcp_session_timing.py" b="bench/svectorab.py" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.60" driver="a" recur="1" surprising="1"/>
<pair a="bench/mcp_session_timing.py" b="bench/slice/run_slicerecall.py" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.30" driver="a" recur="1" surprising="1"/>
<pair a="bench/mcp_session_timing.py" b="bench/scip_amb_precision.py" together="3" deg="1.00" conf_ab="1.00" conf_ba="1.00" recur="1" surprising="1"/>
<pair a="bench/headtohead/r3-headroom-2026-08-03/timing_determinism.py" b="bench/scip_amb_precision.py" together="3" deg="1.00" conf_ab="0.60" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="bench/headtohead/r3-headroom-2026-08-03/timing_determinism.py" b="bench/mcp_session_timing.py" together="3" deg="1.00" conf_ab="0.60" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
<pair a="src/ingest_valuerefs.h" b="src/pydottedpath.h" together="3" deg="1.00" conf_ab="0.04" conf_ba="1.00" driver="b" recur="1" surprising="1"/>
</cochange>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

## `./build/ripwire . --hotspots --since="2 weeks ago"`

*Hotspots scoped to RECENT churn (the regression lens).*

**wall time: 11.34s**

`````
<!-- ripwire hotspots schema=ripwire.hotspots/v1: maintenance pain = churn x ccx over window=: <f p= churn= ccx= score= top= top_ccx= top_l=>; unranked_*= no churn/complexity. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). at=: commit+dirty+shallow. root=: p= relative to it. files=/ranked=: files in the window / those with both churn and complexity; ranked + unranked_no_churn + unranked_no_complexity = files. unranked_no_churn=/unranked_no_complexity=: files left out for no commit in window= / no measured complexity. -->
<hotspots schema="ripwire.hotspots/v1" window="2 weeks ago" files="5324" ranked="581" unranked_no_churn="4272" unranked_no_complexity="471" shown="40" capped="1" total="581" has_more="1" next_offset="40" offset="0" limit="0" root="." at="2d6423b14">
<f p="src/quality.h" churn="125" ccx="3315" score="414375" top="computeDelta" top_ccx="294" top_l="15501"/>
<f p="src/graph.h" churn="29" ccx="5225" score="151525" top="buildGraph" top_ccx="382" top_l="11188"/>
<f p="src/verbs_for.h" churn="68" ccx="1620" score="110160" top="runForLensPass" top_ccx="727" top_l="3913"/>
<f p="src/cli.h" churn="109" ccx="785" score="85565" top="parseArgs" top_ccx="215" top_l="6449"/>
<f p="src/main.cpp" churn="54" ccx="1503" score="81162" top="dispatchMainBody" top_ccx="528" top_l="5483"/>
<f p="src/serialize.h" churn="31" ccx="2568" score="79608" top="packSignatures" top_ccx="235" top_l="6673"/>
<f p="src/mcpverbs.h" churn="47" ccx="1402" score="65894" top="runBatchSub" top_ccx="146" top_l="6558"/>
<f p="src/verbs_quality.h" churn="64" ccx="802" score="51328" top="runQualityViews" top_ccx="122" top_l="4427"/>
<f p="src/defectshape.h" churn="16" ccx="2618" score="41888" top="lexCpp" top_ccx="107" top_l="354"/>
<f p="src/resolve.h" churn="13" ccx="2696" score="35048" top="buildPreciseIncludeAdjWithContext" top_ccx="106" top_l="5652"/>
<f p="src/compactlegend.h" churn="85" ccx="373" score="31705" top="applyCompactDialectOnce" top_ccx="49" top_l="3072"/>
<f p="src/verbs_navigate.h" churn="24" ccx="1135" score="27240" top="runVerify" top_ccx="144" top_l="2493"/>
<f p="src/resolveworker.h" churn="16" ccx="1604" score="25664" top="resolveRange" top_ccx="1275" top_l="1379"/>
<f p="src/ingest_sidecap.h" churn="26" ccx="776" score="20176" top="ffiVisitNode" top_ccx="63" top_l="219"/>
<f p="src/gitmine.h" churn="24" ccx="836" score="20064" top="applyCoChangeBoost" top_ccx="95" top_l="4261"/>
<f p="src/mcp.h" churn="19" ccx="1005" score="19095" top="dispatchMcpLine" top_ccx="808" top_l="1157"/>
<f p="src/ingest_metrics.h" churn="19" ccx="992" score="18848" top="ev_finalize" top_ccx="91" top_l="2133"/>
<f p="src/verbs_report.h" churn="12" ccx="1224" score="14688" top="runStructureText" top_ccx="270" top_l="3570"/>
<f p="src/skillscan.h" churn="17" ccx="731" score="12427" top="scanSkillTextOn" top_ccx="68" top_l="2351"/>
<f p="src/ingest_cache.h" churn="33" ccx="370" score="12210" top="saveCache" top_ccx="100" top_l="3805"/>
<f p="src/loopfacts.h" churn="13" ccx="840" score="10920" top="readHead" top_ccx="52" top_l="893"/>
<f p="src/ingest_names.h" churn="9" ccx="1078" score="9702" top="braceBlockHoldsStatement" top_ccx="33" top_l="3090"/>
<f p="src/valuerefindex.h" churn="9" ccx="1038" score="9342" top="resolveName" top_ccx="48" top_l="2251"/>
<f p="src/answergrade.h" churn="15" ccx="578" score="8670" top="importTokenAt" top_ccx="22" top_l="963"/>
<f p="src/lexical.h" churn="12" ccx="720" score="8640" top="lexicalScoresNameExactTiered" top_ccx="68" top_l="1768"/>
<f p="src/shstatus.h" churn="7" ccx="1211" score="8477" top="isBareRedirect" top_ccx="58" top_l="1679"/>
<f p="src/ingest_binds.h" churn="3" ccx="2605" score="7815" top="bindsVisitNode" top_ccx="103" top_l="7864"/>
<f p="src/situ.h" churn="14" ccx="477" score="6678" top="writeSituation" top_ccx="44" top_l="1482"/>
… [12 more display lines; full output is 5767 bytes on 1 raw line(s)]
</hotspots>
<!--history_policy bots_skipped=0: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=1093: kept commits whose Co-Authored-By trailer names a coding agent. renames=112: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

## `./build/ripwire . --arch=test/archfix/rules.txt`

*Enforce layering rules (exit 2 on violation) — run against the repo's own test fixture rules.*

**wall time: 2.09s**

`````
<!-- ripwire arch schema=ripwire.arch/v1: layering rules fit: v from= fromLayer= to= toLayer=: a file-to-file include/import a rule denies, with each end's layer (fromLayer=path: a regex path-rule, toLayer= that rule); layers= rules= pathRules= declared; violations= the v rows; baselined= those the baseline sidecar accepts, baselined=1 on the row (under baseline-update: every hash it now holds); a row without it is NEW, exit 2 if any; rules match root-relative paths. graph_partial=1: measured over resolved edges; unresolved imports could add, merge or remove cycles and change ratios. no_file_edges=LANGS: this build resolves almost none of these languages' imports to files (Go only across go.mod replace); counts over them (ca/ce and violations= of the arch verb) are floors over the resolved edges only, and a coupling number absent beside it is unknown, not zero. unmeasured_files=N: files in the no_file_edges= languages; an edge to or from them is in a count only where this build resolved it. masked_files=N: no_file_edges= files, left out of dep_files=/ccd/nccd/shape and propagation_cost (an edgeless one would count as a cone of one; one with an edge has only a floor). unqualified=N: files on a rule's FROM side whose imports were never read (no_file_edges= language or an unindexed code extension); rule text= unqualified= verdict=unknown: a rule they sit under, UNKNOWN, never PASS, whatever the exit code. root=: from=/to=/path= relative to it. metrics: Martin metrics per directory, estimated from name-based deps; descriptive, never a gate. modules= the m rows, typed_modules= those with types>0; zone_pain= zone_useless= zone_ok= zone_na= partition modules=: the two main-sequence corners (a heuristic with no outcome-based validation: folklore, not proof), typed modules in neither, types=0 modules (no abstractness score). zone_unknown=: modules holding a file in a no_file_edges= language: zone and coupling unknown, not zero; a fifth part of the partition. propagation_cost=: density of the file-dep transitive closure (MacCormack): the fraction of files reachable from an average file. m path= ca= ce= types= abstract= I= A= D= zone= reachable=: a directory module: ca= modules depending on it, ce= modules it depends on, types= declared, abstract= abstract ones, I=ce/(ca+ce), A=abstract/types, D=|A+I-1| (distance from the main sequence), zone=pain|useless: D past 0.5 with A+I below|not below 1, else ok; n/a at types=0; reachable=0: no main and no module nothing depends on reaches it; isolated=1: ca=ce=0; leaf=1: ce=0 under ca>0. -->
<arch schema="ripwire.arch/v1" layers="2" rules="1" pathRules="0" violations="0" baselined="0" no_file_edges="go,swift,java,cs,php,dart,kt,gd,clj" unmeasured_files="415" graph_partial="1" unqualified="415" root=".">
<rule text="deny test -&gt; render" unqualified="415" verdict="unknown"/>
<metrics modules="1503" typed_modules="740" zone_pain="405" zone_useless="3" zone_ok="159" zone_na="689" zone_unknown="247" propagation_cost="0.002" masked_files="400">
<m path="." ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path=".codex-plugin" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path=".github" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path=".github/workflows" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench" ca="0" ce="1" types="32" abstract="2" I="1.00" A="0.06" D="0.06" zone="ok" reachable="1"/>
<m path="bench/agentloop" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/agentloop/editsuite" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/agentloop/editsuite/fixture" ca="0" ce="0" types="2" abstract="0" I="0.00" A="0.00" D="1.00" zone="pain" reachable="1" isolated="1"/>
<m path="bench/agentloop/editsuite/fixture/test" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/agentloop/fixtures/cost" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/agentloop/fixtures/grader" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/agentloop/results" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/arb" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/arise-h2h" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/arise-h2h/swe_agent_bundle_ripwire" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/capsweep" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/cochange" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/cppbench" ca="0" ce="0" types="1" abstract="0" I="0.00" A="0.00" D="1.00" zone="pain" reachable="1" isolated="1"/>
<m path="bench/cppbench/results" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/ensemblecal" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/fixround" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/graft-h2h" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/h4fixtures/bash" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
<m path="bench/h4fixtures/c" ca="0" ce="0" types="1" abstract="0" I="0.00" A="0.00" D="1.00" zone="pain" reachable="1" isolated="1"/>
<m path="bench/h4fixtures/cpp" ca="0" ce="0" types="2" abstract="1" I="0.00" A="0.50" D="0.50" zone="ok" reachable="1" isolated="1"/>
<m path="bench/h4fixtures/cppvex" ca="0" ce="0" types="0" abstract="0" I="0.00" A="0.00" D="1.00" zone="n/a" reachable="1" isolated="1"/>
… [1479 more display lines; full output is 206115 bytes on 1 raw line(s)]
`````

stderr:

`````
ripwire arch: 415 file(s) in go,swift,java,cs,php,dart,kt,gd,clj: this build resolves almost none of their imports to files, so an edge through one was mostly never judged: violations= is a floor
ripwire arch: 415 file(s) on a rule's FROM side have imports this build never read (a no_file_edges= language, or a code extension it does not index): 1 rule(s) are UNKNOWN, never PASS — the exit code answers the judged edges only
`````

## `./build/ripwire . --lint`

*Built-in AST checks (c-style-cast, goto, unsafe-c-fn, ...).*

**wall time: 7.64s**

`````
<!-- ripwire lint schema=ripwire.lint/v1: AST-only checks, facts not gates: <rule name= count= shown_rows= rows_capped= count_capped=> of <f rule= p= in=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). findings_capped=/rows_capped=/count_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. root=: p= relative to it. next=: the one pasteable follow-up. findings=N: findings over the printed rules; a floor when findings_capped=1. findings_next=: the call counting the floored rules' rest (count_capped=1 rules only, 10x per-rule budget). zero_rules n= ran= inert=: the n rules that found nothing; ran= matched none here, inert= no language here. f rows run most important first: authored, then tool/vendored/generated/minified files; error, warn, info; source, then tests; PageRank place; path:line. -->
<lint schema="ripwire.lint/v1" findings="9886" shown="145" capped="1" total="9886" has_more="1" next_offset="145" offset="0" limit="0" counts_floor="1" findings_capped="1" findings_next="--lint --lint-select=magic-number --lint-max-per-rule=50000" root="." next="--lint --offset=145">
<rule name="c-style-cast" count="825" shown_rows="142" rows_capped="1"/>
<rule name="goto" count="17" shown_rows="0" rows_capped="1"/>
<rule name="do-while" count="25" shown_rows="0" rows_capped="1"/>
<rule name="unsafe-c-fn" count="2" shown_rows="2" rows_capped="0"/>
<rule name="typedef-over-using" count="50" shown_rows="0" rows_capped="1"/>
<rule name="magic-number" count="378" shown_rows="0" rows_capped="1" count_capped="1"/>
<rule name="empty-catch" count="1" shown_rows="0" rows_capped="1"/>
<rule name="self-assign" count="3" shown_rows="1" rows_capped="1"/>
<rule name="large-function" count="408" shown_rows="0" rows_capped="1"/>
<rule name="deep-nesting" count="617" shown_rows="0" rows_capped="1"/>
<rule name="inconsistent-return" count="3" shown_rows="0" rows_capped="1"/>
<rule name="unreachable-code" count="5" shown_rows="0" rows_capped="1"/>
<rule name="naming-short" count="2653" shown_rows="0" rows_capped="1"/>
<rule name="naming-wordy" count="214" shown_rows="0" rows_capped="1"/>
<rule name="naming-series" count="1235" shown_rows="0" rows_capped="1"/>
<rule name="naming-underscore" count="2" shown_rows="0" rows_capped="1"/>
<rule name="naming-case" count="144" shown_rows="0" rows_capped="1"/>
<rule name="naming-predicate" count="1" shown_rows="0" rows_capped="1"/>
<rule name="naming-setter" count="5" shown_rows="0" rows_capped="1"/>
<rule name="naming-confusable" count="1284" shown_rows="0" rows_capped="1"/>
<rule name="atom-comma-operator" count="5" shown_rows="0" rows_capped="1"/>
<rule name="atom-embedded-crement" count="284" shown_rows="0" rows_capped="1"/>
<rule name="atom-assign-as-value" count="115" shown_rows="0" rows_capped="1"/>
<rule name="atom-nested-ternary" count="465" shown_rows="0" rows_capped="1"/>
<rule name="atom-implicit-predicate" count="3" shown_rows="0" rows_capped="1"/>
<rule name="atom-octal-literal" count="47" shown_rows="0" rows_capped="1"/>
<rule name="cache-node-container" count="59" shown_rows="0" rows_capped="1"/>
<rule name="cache-vector-of-raw-ptr" count="190" shown_rows="0" rows_capped="1"/>
… [153 more display lines; full output is 18908 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --lint-rules=test/lintrulesfix/rules`

*User lint rules (YAML, ast-grep style) from a directory.*

**wall time: 3.02s**

`````
<!-- ripwire lint schema=ripwire.lint/v1: AST-only checks, facts not gates: <rule name= count= shown_rows= rows_capped= count_capped=> of <f rule= p= in=>. window: shown= capped= (capped=1 cut). rows_capped=: 1 = cut. root=: p= relative to it. findings=N: findings over the printed rules; a floor when findings_capped=1. f rows run most important first: authored, then tool/vendored/generated/minified files; error, warn, info; source, then tests; PageRank place; path:line. -->
<lint schema="ripwire.lint/v1" findings="5" shown="5" capped="0" root=".">
<rule name="broken-query" sev="error" count="0" shown_rows="0" rows_capped="0" compiled="0"/>
<rule name="no-printf" sev="warn" count="5" shown_rows="5" rows_capped="0"/>
<f rule="no-printf" sev="warn" p="test/coplintfix/position.cpp:41" in="demo">use LOG() instead of printf</f>
<f rule="no-printf" sev="warn" p="test/coplintfix/safe.cpp:15" in="safe_demo">use LOG() instead of printf</f>
<f rule="no-printf" sev="warn" p="test/coplintfix/safe.cpp:27" in="safe_demo">use LOG() instead of printf</f>
<f rule="no-printf" sev="warn" p="test/lintrulesfix/sample.cpp:8" in="greet">use LOG() instead of printf</f>
<f rule="no-printf" sev="warn" p="test/usesfix/store.cpp:24" in="run">use LOG() instead of printf</f>
</lint>
`````

stderr:

`````
ripwire: lint-rules: test/lintrulesfix/rules/malformed.yaml:5: expected 'key: value' — file skipped
[math degraded] lint-rules: malformed rule file skipped  (lintrules.h:466, auto rw::parseLintRuleFile(const std::string &, std::string_view, std::vector<LintRule> &)::(anonymous class)::operator()(std::size_t, const char *) const — logged once per site)
ripwire: AST query did not compile for any grammar: (this_is_not_a_real_node @x @@@ ((( )
`````

## `./build/ripwire . --lint --with-profile=report.txt`

*Join MEASURED heat onto --lint findings — runs in a tiny fabricated demo corpus (one cache-pointer-chase-loop finding under a PROFILE_SCOPE site) because a real report needs a RIPWIRE_PROFILE build; the finding inside the profiled scope gains heat_* columns from the report's #PROF_TSV row.*

**wall time: 1.05s**

Input file:

`````
#PROF_TSV_BEGIN	one row per scope, aggregated across threads; counters are RAW integers
scope	file	line	calls	total_ms	l1d_mpki
walk: chase pass	x.cpp	9	12	48.500	7.250
#PROF_TSV_END
`````

`````
<!-- ripwire lint schema=ripwire.lint/v1: AST-only checks, facts not gates: <rule name= count= shown_rows= rows_capped= count_capped=> of <f rule= p= in=>. window: shown= capped= (capped=1 cut). rows_capped=: 1 = cut. root=: p= relative to it. findings=N: findings over the printed rules; a floor when findings_capped=1. zero_rules n= ran= inert=: the n rules that found nothing; ran= matched none here, inert= no language here. f rows run most important first: authored, then tool/vendored/generated/minified files; error, warn, info; source, then tests; PageRank place; path:line. -->
<lint schema="ripwire.lint/v1" findings="1" shown="1" capped="0" heat_joined="1" root=".">
<rule name="cache-pointer-chase-loop" count="1" shown_rows="1" rows_capped="0"/>
<zero_rules n="38" ran="c-style-cast,goto,do-while,unsafe-c-fn,weak-crypto,redundant-parens,suspicious-semicolon,typedef-over-using,magic-number,empty-catch,self-assign,large-function,deep-nesting,inconsistent-return,unreachable-code,naming-short,naming-wordy,naming-series,naming-underscore,naming-c … [line truncated: 392 more bytes on this line]
<f rule="cache-pointer-chase-loop" p="src/x.cpp:11" in="walk" heat_scope="walk: chase pass" heat_calls="12" heat_total_ms="48.500" heat_l1d_mpki="7.250">p = p-&gt;next</f>
</lint>
`````

The joined finding — past the display cut above, extracted so the join is visible:

`````
<f rule="cache-pointer-chase-loop" p="src/x.cpp:11" in="walk" heat_scope="walk: chase pass" heat_calls="12" heat_total_ms="48.500" heat_l1d_mpki="7.250">p = p-&gt;next</f>
`````

## `./build/ripwire . --communities`

*Cluster the call graph into cohesive modules.*

**wall time: 2.47s**

`````
<!-- ripwire communities schema=ripwire.communities/v1: call-graph modules (Louvain): <community id= size= dir= label=> of <member t= n= p=>; drill= the verb taking a row's id=; shown_modules=/shown_bridges= <community>/<bridge> rows listed; bridges= community pairs joined by a call edge; isolated= symbols with no call edge: isolated_doc= doc sections, isolated_decl= other bodyless, isolated_header= other header defs, isolated_source= the rest; modules= modules of 2+ symbols; connected_singletons= 1-symbol modules with a call edge; symbols= indexed symbols. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). modules_capped=/bridges_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. pr_iters=N: PageRank iterations. <bridge a= b=>: two module ids joined by call edges. from_label=/to_label=: the label= of a=/b=. <bridge edges=>: call edges between the two, either direction. -->
<communities schema="ripwire.communities/v1" drill="--community=ID" modules="6200" shown_modules="30" modules_capped="1" bridges="11656" shown_bridges="12" bridges_capped="1" isolated="25089" isolated_decl="6802" isolated_header="4238" isolated_source="5008" isolated_doc="9041" connected_singletons= … [line truncated: 194 more bytes on this line]
<community id="8281" size="785" dir="src" label="src::DISCLOSE@infra/Diagnostics.h:622:43913 [read,write,scan]" shown="5" capped="1">
<member t="fn" n="relForHash" p="src/model.h:2780"/>
<member t="fn" n="tokText" p="src/defectshape.h:199"/>
<member t="macro" n="DISCLOSE" p="src/infra/Diagnostics.h:622"/>
<member t="fn" n="tokIs" p="src/defectshape.h:209"/>
<member t="fn" n="isStructOrNamedType" p="src/model.h:147"/>
</community>
<community id="8317" size="737" dir="src" label="src::kindIs@infra/nodekind.h:46:3271 [push,emit,collect]" shown="5" capped="1">
<member t="fn" n="kindIs" p="src/infra/nodekind.h:46"/>
<member t="fn" n="nodeTextOf" p="src/ingest_metrics.h:217"/>
<member t="fn" n="enumTableAt" p="src/infra/enumcount.h:106"/>
<member t="fn" n="langFacts" p="src/langfacts.h:877"/>
<member t="fn" n="fieldChild" p="src/infra/fieldid.h:223"/>
</community>
<community id="3174" size="721" dir="src" label="src::emitTo@infra/emit.h:53:2760 [write,run,emit]" shown="5" capped="1">
<member t="fn" n="emitTo" p="src/infra/emit.h:53"/>
<member t="fn" n="emitTo" p="src/infra/emit.h:78"/>
<member t="fn" n="escapeMcp" p="src/infra/jsonesc.h:247"/>
<member t="fn" n="emitRaw" p="src/infra/emit.h:104"/>
<member t="method" n="load" p="src/clones.h:1086"/>
</community>
<community id="8324" size="535" dir="src" label="src::escapeXml@serialize.h:188:12252 [append,render,pack]" shown="5" capped="1">
<member t="fn" n="escapeXml" p="src/serialize.h:188"/>
<member t="fn" n="utf8SeqLen" p="src/infra/jsonesc.h:59"/>
<member t="fn" n="nextFlag" p="src/nextverb.h:131"/>
<member t="fn" n="rootRelativeUri" p="src/sarif.h:147"/>
<member t="fn" n="nextAttrXml" p="src/nextverb.h:91"/>
</community>
… [188 more display lines; full output is 16815 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --zoom`

*Nested module hierarchy (multi-level Louvain) + cross-module bridges — shown_levels="2" of levels= BY DEFAULT over the 40 largest top modules (~8 KB, where the whole tree is ~220 KB); a module AT the cut carries children=.*

**wall time: 2.93s**

`````
<!-- ripwire zoom schema=ripwire.zoom/v1: nested module hierarchy: <module level= id= size= dir= shown= capped=> of <member t= n= p=>; symbols= = isolated= + size= of all top_modules=. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). levels_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. pr_iters=N: PageRank iterations. shown_levels=N: of levels= printed; levels_capped=1 deeper ones unprinted. children=K: K child modules below the shown_levels= cut, unprinted. next=: the one pasteable follow-up. -->
<zoom schema="ripwire.zoom/v1" levels="5" shown_levels="2" levels_capped="1" top_modules="1812" symbols="53441" isolated="25089" shown="40" capped="1" total="1812" has_more="1" next_offset="40" offset="0" limit="0" pr_iters="38" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" c … [line truncated: 42 more bytes on this line]
<module level="4" id="3049" size="14186" dir="./src">
<module level="3" id="3050" size="13720" dir="./src" children="39">
</module>
<module level="3" id="3062" size="431" dir="./src/infra" children="4">
</module>
<module level="3" id="9984" size="35" dir="./src" children="2">
</module>
</module>
<module level="4" id="7006" size="3706" dir="./test">
<module level="3" id="7008" size="3706" dir="./test" children="16">
</module>
</module>
<module level="4" id="2785" size="714" dir="./bench/agentloop">
<module level="3" id="2865" size="536" dir="./test/lib" children="9">
</module>
<module level="3" id="2785" size="178" dir="./bench/agentloop" children="3">
</module>
</module>
<module level="4" id="1634" size="338" dir="./docs">
<module level="3" id="1634" size="338" dir="./docs" children="1">
</module>
</module>
<module level="4" id="23465" size="84" dir="./test/quadratichoistfix/oneside">
<module level="3" id="23468" size="84" dir="./test/quadratichoistfix/oneside" children="1">
</module>
</module>
<module level="4" id="22874" size="106" dir="./test/ownerhopfix/py/pkg">
<module level="3" id="22877" size="106" dir="./test/ownerhopfix/py/pkg" children="1">
… [139 more display lines; full output is 7695 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --zoom --zoom-levels=3`

*The restoring knob: --zoom-levels=N prints N levels (0 = the whole tree); here three, ~11 KB.*

**wall time: 3.76s**

`````
<!-- ripwire zoom schema=ripwire.zoom/v1: nested module hierarchy: <module level= id= size= dir= shown= capped=> of <member t= n= p=>; symbols= = isolated= + size= of all top_modules=. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). levels_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. pr_iters=N: PageRank iterations. shown_levels=N: of levels= printed; levels_capped=1 deeper ones unprinted. children=K: K child modules below the shown_levels= cut, unprinted. next=: the one pasteable follow-up. -->
<zoom schema="ripwire.zoom/v1" levels="5" shown_levels="3" levels_capped="1" top_modules="1812" symbols="53441" isolated="25089" shown="40" capped="1" total="1812" has_more="1" next_offset="40" offset="0" limit="0" pr_iters="38" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" c … [line truncated: 58 more bytes on this line]
<module level="4" id="3049" size="14186" dir="./src">
<module level="3" id="3050" size="13720" dir="./src">
<module level="2" id="3052" size="10921" dir="./src" children="129">
</module>
<module level="2" id="7975" size="687" dir="./src" children="39">
</module>
<module level="2" id="8258" size="329" dir="./src" children="11">
</module>
<module level="2" id="7925" size="290" dir="./src" children="11">
</module>
<module level="2" id="7880" size="215" dir="./src" children="10">
</module>
<module level="2" id="3062" size="206" dir="./src" children="11">
</module>
<module level="2" id="10518" size="38" dir="./src/infra" children="4">
</module>
<module level="2" id="8223" size="95" dir="./src" children="4">
</module>
<module level="2" id="8213" size="116" dir="./src" children="8">
</module>
<module level="2" id="8191" size="15" dir="./src" children="2">
</module>
<module level="2" id="8143" size="68" dir="./src" children="6">
</module>
<module level="2" id="8766" size="48" dir="./src" children="5">
</module>
<module level="2" id="7953" size="57" dir="./src" children="5">
</module>
… [363 more display lines; full output is 15993 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --report`

*Architecture summary (modules, god-files, cycles) as markdown.*

**wall time: 2.44s**

`````
<!-- ripwire markdown: no run of 4-or-more backticks in this output — safe to embed inside a wider fence -->

# ripwire architecture report

5324 files · 53441 symbols · 55370 edges · 6200 modules (25089 call-graph isolated)

Root: `.`

Call-graph isolate provenance: 6802 declaration, 4238 header, 5008 source, 9041 document; 0 connected Louvain singletons

## Modules (call-graph clusters; showing 12 of 6200)
- **src::DISCLOSE@infra/Diagnostics.h:622:43913 [read,write,scan]** — 785 symbols
- **src::kindIs@infra/nodekind.h:46:3271 [push,emit,collect]** — 737 symbols
- **src::emitTo@infra/emit.h:53:2760 [write,run,emit]** — 721 symbols
- **src::escapeXml@serialize.h:188:12252 [append,render,pack]** — 535 symbols
- **src::ASSUME@infra/Diagnostics.h:392:26054 [count,resolve,mark]** — 227 symbols
- **src::EXPECTS@infra/Diagnostics.h:393:26163 [call,emit,split]** — 220 symbols
- **docs::`--top-k=N`@COMMANDS.md:59:9881 [pack,allow,insert]** — 199 symbols
- **src::close@infra/os.h:191:10434 [open,write,read]** — 167 symbols
- **src::str@infra/internedtext.h:323:16987 [resolve,add,collect]** — 148 symbols
- **test/ownerhopfix/py/pkg::big_handler_001@broadcast.py:3:72** — 106 symbols
- **src/infra::fail@os_win32.cpp:63:2553 [get,open,close]** — 101 symbols
- **src::node@defectshape.h:2141:85873 [visit,call,bind]** — 97 symbols

Not measured: 415 files in go,swift,java,cs,php,dart,kt,gd,clj (imports almost never resolved to files), so the god files and cycles below cover the resolved edges only.

## God files (most depended-on; showing 10 of 415)
- `src/model.h` — 160 dependents
- `src/infra/sortutil.h` — 132 dependents
- `src/infra/emit.h` — 113 dependents
… [38 more lines, 4408 bytes total]
`````

## `./build/ripwire . --seams`

*Cross-module call seams no test reaches. NOW carries seam_pairs/shown/capped.*

**wall time: 2.98s**

`````
<!-- ripwire seams schema=ripwire.seams/v1: cross-directory call edges NO test reaches: <seam from= to= untested= shown= capped=> of <edge caller= p= callee= cp=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. pr_iters=N: PageRank iterations. modules=N: directories holding indexed symbols (a module = parent dir). bridges=N: cross-directory call edges, tested or not; untested= is those no test reaches. test_files=N: test files whose calls seed the reach; 0 means every seam reads untested. seam_pairs=N: directed dir pairs with an untested edge (the seam rows' total). doc_links=N: cross-directory links between two document sections, not in bridges= or untested= (no test exercises a document link); absent at 0. <file-scope> (t=modscope): a file's MODULE SCOPE — where a top-level call and an anonymous callback body's calls live; a CALLER, never a callee, with no body to expand. -->
<seams schema="ripwire.seams/v1" modules="1496" bridges="7950" untested="4377" doc_links="95" test_files="4340" seam_pairs="52" shown="20" capped="1" total="52" has_more="1" next_offset="20" offset="0" limit="0" pr_iters="38" root="." graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed=" … [line truncated: 22 more bytes on this line]
<seam from="src" to="src/infra" untested="4172" shown="5" capped="1">
<edge caller="isWordAt" p="src/forroute.h:95" callee="isIdentChar" cp="src/infra/namesplit.h:35"/>
<edge caller="jsonStr" p="src/serialize.h:11927" callee="escapeMcp" cp="src/infra/jsonesc.h:247"/>
<edge caller="baseNameOf" p="src/mention.h:338" callee="afterLast" cp="src/infra/namesplit.h:213"/>
<edge caller="appendNextValueXml" p="src/nextverb.h:50" callee="utf8SeqLen" cp="src/infra/jsonesc.h:59"/>
<edge caller="tokensForEmittedBytes" p="src/serialize.h:1339" callee="ASSUME" cp="src/infra/Diagnostics.h:392"/>
</seam>
<seam from="bench" to="src/infra" untested="85" shown="5" capped="1">
<edge caller="infraSortSmall" p="bench/bench_radix_ab.cpp:73" callee="sortKeySmall" cp="src/infra/radixSort.h:91"/>
<edge caller="lowerBound" p="bench/bench_search_ab.cpp:174" callee="RW_UNPREDICTABLE" cp="src/infra/platform.h:170"/>
<edge caller="lowerBound" p="bench/bench_search_ab.cpp:174" callee="svLess" cp="src/infra/sortutil.h:56"/>
<edge caller="lowerBound" p="bench/bench_search_ab.cpp:174" callee="RW_UNPREDICTABLE" cp="src/infra/platform.h:174"/>
<edge caller="isSorted" p="bench/bench_sort_large.cpp:42" callee="lessByFromTo" cp="src/infra/sortutil.h:431"/>
</seam>
<seam from="src/infra" to="src" untested="9" shown="5" capped="1">
<edge caller="addEvents" p="src/infra/profileScope.h:323" callee="store" cp="src/verbfs_slotreg.h:117"/>
<edge caller="retire" p="src/infra/profileScope.h:458" callee="store" cp="src/verbfs_slotreg.h:117"/>
<edge caller="liveThreadCount" p="src/infra/os.h:649" callee="increment" cp="src/ingest_crawl.h:2057"/>
<edge caller="dynamic_map" p="src/infra/dynamic_map.hpp:699" callee="Compare" cp="src/silentcap.h:249"/>
<edge caller="ScopedTimer" p="src/infra/profileScope.h:585" callee="store" cp="src/verbfs_slotreg.h:117"/>
</seam>
<seam from="bench/multiswe" to="bench/locbench" untested="8" shown="5" capped="1">
<edge caller="main" p="bench/multiswe/run_multiswe.py:301" callee="run_ctx" cp="bench/locbench/run_locbench.py:166"/>
<edge caller="main" p="bench/multiswe/run_multiswe.py:301" callee="parse_candidates" cp="bench/locbench/run_locbench.py:223"/>
<edge caller="main" p="bench/multiswe/run_multiswe.py:301" callee="norm_path" cp="bench/locbench/run_locbench.py:241"/>
<edge caller="main" p="bench/multiswe/run_multiswe.py:301" callee="ranked_files_from_candidates" cp="bench/locbench/run_locbench.py:245"/>
<edge caller="main" p="bench/multiswe/run_multiswe.py:301" callee="file_ranks" cp="bench/locbench/run_locbench.py:251"/>
</seam>
… [89 more display lines; full output is 12683 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --mermaid`

*Module (directory) dependency graph as a Mermaid diagram.*

**wall time: 2.20s**

`````
%% ripwire --mermaid: module (directory) dependency graph — node = dir (symbol count), edge = inter-module calls (>= 3). Render at mermaid.live.
flowchart LR
  subgraph sg0 ["src"]
    n111["src<br/>18931"]
    n112["src/infra<br/>1771"]
  end
  subgraph sg1 ["test"]
    n113["test<br/>8447"]
    n760["test/legochargefix<br/>546"]
    n1122["test/quadratichoistfix/recall<br/>402"]
    n924["test/lib<br/>370"]
    n482["test/fixtures/recallpassage<br/>314"]
    n501["test/fnslotcpp2<br/>285"]
    n722["test/ifacepeelfix/cpp<br/>206"]
    n1334["test/skillfix/adv353<br/>196"]
    n1337["test/slotjoinfix<br/>182"]
    n421["test/expandwindowfix<br/>181"]
    n1089["test/ownerhopfix/py/pkg<br/>158"]
    n417["test/expandmodefix<br/>151"]
    n419["test/expandsibsfix<br/>149"]
    n1120["test/quadratichoistfix/handler<br/>133"]
  end
  n2[".github<br/>1541"]
  n81["docs<br/>1327"]
  n0["(root)<br/>1068"]
  subgraph sg5 ["bench"]
    n65["bench/sectionfront<br/>1033"]
    n4["bench<br/>594"]
    n5["bench/agentloop<br/>367"]
    n52["bench/locbench/results/r5_pooling<br/>237"]
… [23 more lines, 1643 bytes total]
`````

## `./build/ripwire . --owners`

*Bus-factor: recency-weighted author ownership per file.*

**wall time: 6.88s**

`````
<!-- ripwire owners schema=ripwire.owners/v1: recency-weighted author ownership (half-life 6mo): <f p= authors= bf= top= share=>; bf=1 = one person holds it. at=: commit+dirty+shallow. root=: p= relative to it. files=N: files analysed. files=N: single-author files folded into this one row; detail=1 lists each. -->
<owners schema="ripwire.owners/v1" files="5324" root="." at="2d6423b14">
<uniform authors="1" bf="1" share="1.00" files="4036"/>
<f p=".coderabbit.yaml" authors="2" bf="0" top="<author>" share="0.59"/>
<f p=".github/binoverride-weights.json" authors="2" bf="1" top="<author>" share="0.83"/>
<f p=".github/pargates-shard-weights.json" authors="3" bf="0" top="<author>" share="0.54"/>
<f p=".github/workflows/ci.yml" authors="6" bf="0" top="<author>" share="0.42"/>
<f p=".github/workflows/nightly.yml" authors="3" bf="0" top="<author>" share="0.49"/>
<f p=".github/workflows/release.yml" authors="3" bf="0" top="<author>" share="0.52"/>
<f p=".github/workflows/windows-package.yml" authors="2" bf="1" top="<author>" share="0.81"/>
<f p="AGENTS.md" authors="2" bf="0" top="<author>" share="0.71"/>
<f p="CHANGELOG.md" authors="18" bf="0" top="<author>" share="0.50"/>
<f p="CLAUDE.md" authors="5" bf="0" top="<author>" share="0.45"/>
<f p="CONTRIBUTING.md" authors="9" bf="0" top="<author>" share="0.35"/>
<f p="INSTALL.md" authors="3" bf="0" top="<author>" share="0.65"/>
<f p="README.md" authors="23" bf="0" top="<author>" share="0.52"/>
<f p="SECURITY.md" authors="3" bf="0" top="<author>" share="0.46"/>
<f p="THIRD_PARTY.md" authors="8" bf="0" top="<author>" share="0.41"/>
<f p="bench/ANSWERQUALITY.md" authors="2" bf="0" top="<author>" share="0.72"/>
<f p="bench/PROFILE.md" authors="5" bf="0" top="<author>" share="0.78"/>
<f p="bench/agentloop/README.md" authors="2" bf="1" top="<author>" share="0.91"/>
<f p="bench/agentloop/grade_answers.py" authors="4" bf="0" top="<author>" share="0.39"/>
<f p="bench/agentloop/run_agentloop.py" authors="3" bf="1" top="<author>" share="0.91"/>
<f p="bench/agentloop/run_editsuite.py" authors="2" bf="0" top="<author>" share="0.80"/>
<f p="bench/arb/run_arb.py" authors="2" bf="0" top="<author>" share="0.72"/>
<f p="bench/bench_proof.py" authors="2" bf="0" top="<author>" share="0.56"/>
<f p="bench/capsweep/capsweep.py" authors="3" bf="0" top="<author>" share="0.78"/>
<f p="bench/headtohead/r3-headroom-2026-08-03/timing_determinism.py" authors="2" bf="0" top="<author>" share="0.69"/>
<f p="bench/mcp_session_timing.py" authors="2" bf="0" top="<author>" share="0.70"/>
<f p="bench/mine_traces.py" authors="2" bf="0" top="<author>" share="0.72"/>
… [1262 more display lines; full output is 141498 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --dead-code=src`

*Internal functions with no caller found in the index — a name-based graph reading, not a confidence score. NOTE the filter is a path-COMPONENT match: 'src' matches any .../src/... segment; use ./src to pin the root directory.*

**wall time: 4.82s**

`````
<!-- ripwire dead-code schema=ripwire.dead-code/v1: internal-linkage functions with no caller found in the index (not a confidence score): <d n= t= p= l=>; filter= path component. window: shown= total= (capped=1 cut). counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. value-ref-excluded=N: internal functions kept off because a table, field or argument in another function or at file scope holds them (matched by name, not a proven call); a floor. root=: p= relative to it. evidence=: the rule every row met, internal linkage and no caller in the index; verify before deleting. register-macro-excluded=N: symbols skipped as self-registering test/bench macros (TEST, BENCHMARK...) or Rust #[test]; a floor. exported linkage=exported evidence=no-non-test-caller: PUBLIC free functions of the filtered files with no non-test caller in the graph, <e> rows after d/to; not dead, not in count=, code outside the tree may call them (zero means none found here); total= found, shown= printed (capped=1 rows cut), files= read of files_total= filtered files holding a non-internal free function with no non-test caller (first by path; total=0 can follow), unseen=N a floor on text files unread, unseen_by= the cap or failure behind each, extra=skipped verdicts fixed by indexed files so unindexed ones unread (counts, at= are floors). e n= t= p= l= v=unused no mention in any text file under the root outside its def (prose docs not read)|test-only only tests|file-only same-file words only|unknown why= names what may reach it: string (__all__, getattr, a registry key)|value|framework (decorator, hook)|import (re-export)|barrel|api|name|by-name|declined|built-name|dispatch|members|manifest|in-file|unimported|unseen; tests= text= str= imp= same= word counts, defs= overloads, at= sites to read. count=N: candidates meeting evidence= (a floor). -->
<dead-code schema="ripwire.dead-code/v1" count="1" evidence="internal-linkage+zero-callers" register-macro-excluded="0" value-ref-excluded="10" filter="src" root="." graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1">
<d n="unused_helper" t="fn" p="test/archmetricsfix/src/orphan/util.cpp" l="1"/>
<exported linkage="exported" evidence="no-non-test-caller" total="9" shown="9" files="1" files_total="1" unseen="1" unseen_by="size=1,total=0,files=0,read=0,walk=0">
<e n="Unique" t="cls" p="src/infra/os_win32.cpp" l="85" v="unknown" defs="3" why="name,members,unseen" text="7" same="13" at="src/pincensus.h:57,src/pincensus.h:83"/>
<e n="StreamLock" t="cls" p="src/infra/os_win32.cpp" l="205" v="unknown" defs="2" why="unseen" same="6"/>
<e n="NativePath" t="cls" p="src/infra/os_win32.cpp" l="370" v="unknown" defs="2" why="members,unseen" tests="1" same="14"/>
<e n="SocketTable" t="cls" p="src/infra/os_win32.cpp" l="425" v="unknown" defs="2" why="unseen" same="5"/>
<e n="WinsockSession" t="cls" p="src/infra/os_win32.cpp" l="439" v="unknown" defs="2" why="members,unseen" same="6"/>
<e n="memoryStreamMutex" t="fn" p="src/infra/os_win32.cpp" l="1331" v="unknown" why="unseen" same="3"/>
<e n="ProcThreadAttributes" t="cls" p="src/infra/os_win32.cpp" l="2091" v="unknown" defs="2" why="members,unseen" same="6"/>
<e n="childMutex" t="fn" p="src/infra/os_win32.cpp" l="2237" v="unknown" why="unseen" same="5"/>
<e n="threadTrampoline" t="fn" p="src/infra/os_win32.cpp" l="2583" v="unknown" why="value,unseen" same="1"/>
</exported>
</dead-code>
`````

## `./build/ripwire . --exercises=test/regression.sh`

*Which symbols a TEST FILE exercises — the reverse direction of --affected.*

**wall time: 2.64s**

`````
<!-- ripwire exercises schema=ripwire.exercises/v1: NON-TEST symbols this test transitively calls (what it covers): <t p= run=>; the inverse of affected. window: shown= capped= (capped=1 cut). seed_files_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. pr_iters=N: PageRank iterations. seed_files=N: test files the pattern matched. shown_seed_files=N: of those, printed as t rows (at most 20). test_symbols=N: symbols in those test files, the walk's seeds. reaches=N: non-test symbols the tests transitively call (the s rows' total). harness=script|mixed: seeds include shell gates, whose subprocess coverage is unseen; note= says so. of=: the test file pattern given. -->
<exercises schema="ripwire.exercises/v1" of="test/regression.sh" seed_files="1" shown_seed_files="1" seed_files_capped="0" test_symbols="4" reaches="0" harness="script" note="a shell gate invokes the compiled binary as a subprocess; script-to-binary edges are not modelled, so reaches= counts call-gr … [line truncated: 189 more bytes on this line]
<t p="test/regression.sh" run="bash test/regression.sh"/>
</exercises>
`````

## `./build/ripwire . --community=0`

*Drill into ONE call-graph community by id — the drill= the --communities output itself advertises.*

**wall time: 2.72s**

`````
<!-- ripwire community schema=ripwire.community/v1: ONE module id=: <member t= n= p=> ranked members, its <bridge> edges; size= the TRUE count; dir= its members' most common directory (a top-level file's own path); label= dir::name@file:line:byte of its top fan-in member (non-accessors first) [up to 3 top name verbs]; bridges= modules a call edge joins to it; partition= module count incl. singletons (ids 0..partition-1); modules= those of 2+ symbols; shown_bridges= <bridge> rows listed. window: shown= capped= (capped=1 cut). bridges_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. pr_iters=N: PageRank iterations. -->
<community schema="ripwire.community/v1" id="0" size="1" dir=".coderabbit.yaml" label=".coderabbit.yaml::reviews@.coderabbit.yaml:12:928" bridges="0" shown_bridges="0" bridges_capped="0" partition="31289" modules="6200" shown="1" capped="0" pr_iters="38" root="." graph_ambiguous="4731" graph_unresol … [line truncated: 51 more bytes on this line]
<member t="sec" n="reviews" p=".coderabbit.yaml:12"/>
</community>
`````

## `./build/ripwire . --quality-delta`

*The regression-free answer on a clone whose ledger holds stale acknowledgements (its HEAD's own history plus one demo row keyed to a finding that no longer measures as worse): the verdict-only document, every stale row collapsed to stale= and stale_by_kind=, with stale_next= naming the call below. Recorded in a throwaway clone of the clean HEAD whose ONE uncommitted change is that demo row in the tracked ledger, so its at= stamp reads <sha>+dirty by construction; the contrast is structural — not a race with the release checkout's drift — and every regeneration on every machine sees the same pair.*

**wall time: 103.54s**

`````
<!-- ripwire quality-delta schema=ripwire.quality-delta/v1: only what the change made WORSE vs baseline=: regressions= minor= gating=; <r kind= sym= p= was= now= gating= bar=>, <sa> acked. value-ref-excluded=N: internal functions kept off because a table, field or argument in another function or at file scope holds them (matched by name, not a proven call); a floor. at=: commit+dirty+shallow. stale=N: ack ledger rows whose target no longer applies (sa rows); never gating. stale_by_kind=: stale= split by ack kind (kind:N,...); the sa rows are collapsed. stale_next=: the call printing the sa rows and the full header. preexisting-worse=N: regressions on symbols that existed at baseline; they gate when major. new-symbol=N: NEW code; new-symbol rows never gate, except defect-shape format-arity, ceiling=, tangle. register-macro-excluded=N: symbols skipped: self-registering test/bench macros or Rust #[test]; a floor. declined-call-excluded=N: symbols kept out of dead-code only because a declined call may mean them; a floor. api-new-surface=N: new PUBLIC symbols; a count, never gates, not in regressions=. renames=/rename_window_commits=: git rename pairs read over that many commits, to re-file baseline and acks. acked_by_rename=/acked_by_content=: acked= suppressions matched via git renames / an equal body hash. renames_window_truncated=1: history is deeper than the rename window, older renames unread. acked=N: findings suppressed by the ack ledger, listed as sa rows; never gating. -->
<quality-delta schema="ripwire.quality-delta/v1" baseline="git-HEAD" regressions="0" minor="0" acked="0" stale="237" preexisting-worse="0" new-symbol="0" gating="0" register-macro-excluded="65" api-new-surface="0" at="2d6423b14+dirty" renames="203" rename_window_commits="400" acked_by_rename="0" ack … [line truncated: 308 more bytes on this line]
</quality-delta>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
`````

## `./build/ripwire . --quality-delta --show-stale`

*The same run, the same clone, the folded rows printed back: each stale acknowledgement as an <sa kind= key= why=> row under the full header — the demo row included, and no quarter of the bytes saved by silence. Refused without --quality-delta.*

**wall time: 28.48s**

`````
<!-- ripwire quality-delta schema=ripwire.quality-delta/v1: only what the change made WORSE vs baseline=: regressions= minor= gating=; <r kind= sym= p= was= now= gating= bar=>, <sa> acked. value-ref-excluded=N: internal functions kept off because a table, field or argument in another function or at file scope holds them (matched by name, not a proven call); a floor. at=: commit+dirty+shallow. stale=N: ack ledger rows whose target no longer applies (sa rows); never gating. preexisting-worse=N: regressions on symbols that existed at baseline; they gate when major. new-symbol=N: NEW code; new-symbol rows never gate, except defect-shape format-arity, ceiling=, tangle. register-macro-excluded=N: symbols skipped: self-registering test/bench macros or Rust #[test]; a floor. declined-call-excluded=N: symbols kept out of dead-code only because a declined call may mean them; a floor. api-new-surface=N: new PUBLIC symbols; a count, never gates, not in regressions=. renames=/rename_window_commits=: git rename pairs read over that many commits, to re-file baseline and acks. acked_by_rename=/acked_by_content=: acked= suppressions matched via git renames / an equal body hash. renames_window_truncated=1: history is deeper than the rename window, older renames unread. acked=N: findings suppressed by the ack ledger, listed as sa rows; never gating. sa key=/why=: the stale ack's ledger hash / target-gone (names nothing now) or finding-gone (no longer fires). -->
<quality-delta schema="ripwire.quality-delta/v1" baseline="git-HEAD" regressions="0" minor="0" acked="0" stale="237" preexisting-worse="0" new-symbol="0" gating="0" register-macro-excluded="65" api-new-surface="0" at="2d6423b14+dirty" renames="203" rename_window_commits="400" acked_by_rename="0" ack … [line truncated: 100 more bytes on this line]
<sa kind="api-surface" key="0123456789abcdef" why="target-gone"/>
<sa kind="api-surface" key="085e3d408c2c4a35" why="target-gone"/>
<sa kind="api-surface" key="0d6e1106ea5949d5" why="target-gone"/>
<sa kind="api-surface" key="155d74d341a49f3c" why="target-gone"/>
<sa kind="api-surface" key="1a15386c2d1e47af" why="target-gone"/>
<sa kind="api-surface" key="298e798c7f075715" why="target-gone"/>
<sa kind="api-surface" key="56acdf9b5c314a14" why="target-gone"/>
<sa kind="api-surface" key="5a07390012b46e06" why="target-gone"/>
<sa kind="api-surface" key="6eef859578c8c376" why="target-gone"/>
<sa kind="api-surface" key="6f2394762f82a855" why="target-gone"/>
<sa kind="api-surface" key="7f2c3eefdf6e512e" why="target-gone"/>
<sa kind="api-surface" key="802e513731103806" why="target-gone"/>
<sa kind="api-surface" key="a19d61c3fa72bcf8" why="target-gone"/>
<sa kind="api-surface" key="b6a24afef32a68a8" why="target-gone"/>
<sa kind="api-surface" key="c923e661c197b265" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="1926b0d9e94541a0" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="1d3814ba687a4aef" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="1db76028879244ef" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="25c9f0504fd376a4" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="26aa7c55d54c4341" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="26e3f9a6bff9ea57" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="36e39c7ab0fc1686" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="4bce64bd920de0c3" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="61f0e361ef7dee27" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="79625906f9f71ad0" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="8ecb190954dce18a" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="995375dfa4e63104" why="target-gone"/>
<sa kind="api-surface:new-symbol" key="ee71e4fffa361902" why="target-gone"/>
… [209 more display lines; full output is 22983 bytes on 1 raw line(s)]
</quality-delta>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
`````

## `./build/ripwire . --edit-check=rankGraphTeleport`

*Fast per-symbol post-edit contract check vs git HEAD (unchanged on a clean tree).*

**wall time: 30.72s**

`````
<!-- ripwire edit-check schema=ripwire.edit-check/v1: sym='s contract NOW vs HEAD: status=unchanged|new-symbol|contract-change; <c n= p= incompatible=1 sites_l=> callers. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. next=: the one pasteable follow-up. defs=N: overloads at this site (same file, scope, name) folded into one contract; params compared by MAX. callers=N: callers of sym= (the c rows' total; a floor). t=: sym='s kind (fn|cls|...). -->
<edit-check schema="ripwire.edit-check/v1" sym="rankGraphTeleport" t="fn" p="src/graph.h:12538" status="unchanged" defs="1" callers="7" incompatible="0" at="2d6423b14" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" root="." next="--test-gate=src/graph.h" est_t … [line truncated: 12 more bytes on this line]
<c n="runEval" p="src/eval.h:171"/>
<c n="rankGraph" p="src/graph.h:12581"/>
<c n="anchoredLexicalRank" p="src/graph.h:13250"/>
<c n="churnDecayRanking" p="src/main.cpp:1473"/>
<c n="churnRankedGraph" p="src/main.cpp:1512"/>
<c n="runDefaultMap" p="src/main.cpp:1948"/>
<c n="getIndex" p="src/mcpindex.h:1287"/>
</edit-check>
`````

## `./build/ripwire . --pr-context`

*No-LLM review-evidence bundle for the working-tree diff (clean tree = empty).*

**wall time: 6.48s**

`````
<!-- ripwire pr-context schema=ripwire.pr-context/v1: review bundle per changed file vs base=: symbols, callers, blast radius, tests, owners. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. truncated=: what the trim ladder dropped to fit budget_tokens= (budget-floor-exceeded: still over). direction=: side reviewed: worktree-since-head, head-since-fork or head-since-ref-tip. skipped_mode_only=N: mode-only (chmod) diffs left out of the changed files; renames stay in. trim_level=0-4: trim ladder step taken to fit budget_tokens= (0 none, 4 counts only); raise token-budget. budget_default=1: the default 8000-token budget applied (no token-budget or max-tokens given). files=N: changed files in the diff (shown= of them listed). -->
<pr-context schema="ripwire.pr-context/v1" base="working-tree" root="." direction="worktree-since-head" files="0" skipped_mode_only="0" budget_tokens="8000" est_tokens="584" trim_level="0" truncated="none" budget_default="1" at="2d6423b14" graph_ambiguous="4731" graph_unresolved="22968" graph_uninde … [line truncated: 27 more bytes on this line]
<!-- no changed files in the index (clean tree, or the diff touched only non-indexed files) -->
</pr-context>
`````

## `./build/ripwire . --pr-context=HEAD~1`

*The BASEREF form: diffed against merge-base(BASEREF, HEAD), never the ref tip — here the previous commit on the current line (a ref with NO merge base falls back to a disclosed two-dot diff: anchor="ref-tip-two-dot").*

**wall time: 10.61s**

`````
<!-- ripwire pr-context schema=ripwire.pr-context/v1: review bundle per changed file vs base=: symbols, callers, blast radius, tests, owners. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. truncated=: what the trim ladder dropped to fit budget_tokens= (budget-floor-exceeded: still over). anchor=merge-base: diffed from merge base(base, HEAD); ref-tip-two-dot = no merge base, two-dot view. base_sha=: the merge-base commit (9 hex) the diff is anchored at. base_moved=N: paths the base ref changed since the fork that this work never touched; excluded. direction=: side reviewed: worktree-since-head, head-since-fork or head-since-ref-tip. skipped_mode_only=N: mode-only (chmod) diffs left out of the changed files; renames stay in. trim_level=0-4: trim ladder step taken to fit budget_tokens= (0 none, 4 counts only); raise token-budget. budget_default=1: the default 8000-token budget applied (no token-budget or max-tokens given). no-ref-work note=: the base ref's tip is the merge base, so it has no work of its own; rows are HEAD's. files=N: changed files in the diff (shown= of them listed). -->
<pr-context schema="ripwire.pr-context/v1" base="HEAD~1" root="." anchor="merge-base" base_sha="5e1a55e6a" base_moved="0" direction="head-since-fork" files="0" skipped_mode_only="0" budget_tokens="8000" est_tokens="825" trim_level="0" truncated="none" budget_default="1" at="2d6423b14" graph_ambiguou … [line truncated: 73 more bytes on this line]
<no-ref-work note="HEAD~1 tip == merge-base, so that ref has no divergent work of its own; this bundle is HEAD's work since the fork. For the ref's OWN diff see merge-scout or stray-content"/>
<!-- no changed files in the index (clean tree, or the diff touched only non-indexed files) -->
</pr-context>
`````

## `./build/ripwire . --merge-scout=HEAD~2,HEAD~1`

*Pairwise cross-arm conflict sites + suggested landing order (any committish sharing a merge base with HEAD works as an arm; one that does not is reported ok="0", never compared).*

**wall time: 40.64s**

`````
<!-- ripwire merge-scout schema=ripwire.merge-scout/v1: cross-branch overlap of arms= refs: <arm ref= base= changed= head_conflicts=>, <pair a= b= conflicts= risks=>, <landing order=>. at=: commit+dirty+shallow. head=: the HEAD commit, bare 9-hex sha (at= adds +dirty). ok=1 on an arm row means the comparison RAN, so changed=/head_conflicts= are real and may legitimately be 0 (an empty but materialized tree is a real index); ok=0 means it did not run at all. no-work note=: arm compared and has no divergent work vs its merge base, so no landing slot. -->
<merge-scout schema="ripwire.merge-scout/v1" arms="2" head="2d6423b14" at="2d6423b14">
<arm ref="HEAD~2" base="30808e13d" ok="1" changed="0" head_conflicts="0">
<no-work note="no divergent work vs merge-base — see --stray-content"/>
</arm>
<arm ref="HEAD~1" base="5e1a55e6a" ok="1" changed="0" head_conflicts="0">
<no-work note="no divergent work vs merge-base — see --stray-content"/>
</arm>
<pair a="HEAD~2" b="HEAD~1" conflicts="0" risks="0"/>
<landing order=""/>
</merge-scout>
`````

## `./build/ripwire . --stray-content=lane/`

*Which refs of the `lane/` ref family still hold divergent authored work vs HEAD, with verdicts.*

**wall time: 19.85s**

`````
<!-- ripwire stray-content schema=ripwire.stray-content/v1: per local ref, lines/symbols NOT in HEAD: <ref ok= v= base= stray=>; v=unknown = no merge base. at=: commit+dirty+shallow. refs_omitted=K: past the ref window (512 refs; whereis: 2097152 tree entries) the newest refs by committer date were read; K older local branches were not, in no count or row (a ref-name SUBSTR filter picks which; detail=1 reads all). head=: the HEAD commit, bare 9-hex sha (at= adds +dirty). head_ref=: HEAD's branch (HEAD when detached); that branch itself is not scanned. refs=N: local branches scanned (refs/heads only); unmerged + superseded + merged + unknown = refs. blobs=N: distinct git blobs read for the sweep. unmerged=N: refs whose authored work the live line genuinely lacks. superseded=N: refs whose work the live line re-implemented (removed the same base code). merged=N: refs whose work HEAD already has; omitted from the rows. name=: the local branch. tip=: the branch tip commit (9 hex). date=: the tip's committer date, YYYY-MM-DD. files=N: files with stray lines; rows capped at 12, a more element counts the rest (detail=1 lists all). ref superseded=N>: of this ref's stray= lines, those in files the live line re-implemented. authored=N: lines this ref authored in the file vs its merge base. del=N: base lines this ref removed (0 = pure addition). redone=N: of del=, the base lines HEAD removed too (the supersession evidence). sim=: minhash containment, 0 to 1, of the ref's blob in HEAD's (pure-addition evidence). head-touched=1: the live line changed this path since the merge base. more files=N: N more file rows of this ref withheld; shown + N = the ref's files=; detail=1 lists all. unknown=N: refs that could not be analysed (v=unknown, e.g. no merge base); never counted merged. file p=: the stray file, repo-relative. -->
<stray-content schema="ripwire.stray-content/v1" head="2d6423b14" head_ref="integration/train-072-r" refs="512" blobs="5598" unmerged="170" superseded="70" merged="272" unknown="0" filter="lane/" refs_omitted="227" at="2d6423b14">
<ref name="lane/cap-decay-1a" tip="3835a59b4" date="2026-11-29" base="9c53d4283" ok="1" v="unmerged" stray="14800" files="58" superseded="9">
<file p="test/capdecayfixtures/cpp/gold-head/lexical.h.in" v="unmerged" stray="3178" authored="3178" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="test/capdecayfixtures/cpp/gold-base/lexical.h.in" v="unmerged" stray="3119" authored="3119" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="src/capdecay_cpp.h" v="unmerged" stray="1878" authored="1878" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="src/reach_cpp.h" v="unmerged" stray="1352" authored="1352" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="src/capdecay.h" v="unmerged" stray="1130" authored="1130" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="src/reach.h" v="unmerged" stray="727" authored="727" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="test/capdecayfixtures/cpp/gold-head/forqsites.h.in" v="unmerged" stray="726" authored="726" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="test/capdecayfixtures/cpp/gold-base/forqsites.h.in" v="unmerged" stray="649" authored="649" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="test/capdecaycheck.sh" v="unmerged" stray="236" authored="236" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="test/costlyreachcheck.sh" v="unmerged" stray="200" authored="200" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="test/capdecayfixtures/cpp/shapes/sl_lookalikes.cpp.in" v="unmerged" stray="164" authored="164" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="src/caplang.h" v="unmerged" stray="160" authored="160" del="0" redone="0" sim="0.00" head-touched="0"/>
<more files="46"/>
</ref>
<ref name="lane/recv-xfile" tip="71ca3b56f" date="2026-11-05" base="292a26dec" ok="1" v="unmerged" stray="9278" files="34" superseded="585">
<file p="docs/captures/COMMANDS_showcase_2026-11-05.md" v="unmerged" stray="6707" authored="6707" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="docs/captures/COMMANDS_showcase_2026-11-04.md" v="unmerged" stray="1266" authored="1288" del="1146" redone="0" sim="0.40" head-touched="1"/>
<file p="docs/COMMANDS.md" v="superseded" stray="419" authored="437" del="424" redone="409" sim="0.48" head-touched="1"/>
<file p="test/recvxfilecheck.sh" v="unmerged" stray="298" authored="298" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="src/receiverevidence.h" v="unmerged" stray="156" authored="253" del="4" redone="1" sim="0.61" head-touched="1"/>
<file p="src/graph.h" v="superseded" stray="143" authored="212" del="12" redone="12" sim="0.79" head-touched="1"/>
<file p="src/ingest_binds.h" v="unmerged" stray="70" authored="135" del="2" redone="0" sim="0.86" head-touched="1"/>
<file p="src/callhierarchy.h" v="unmerged" stray="65" authored="99" del="1" redone="0" sim="0.61" head-touched="1"/>
<file p="test/fordispatchhopcheck.sh" v="unmerged" stray="24" authored="24" del="3" redone="1" sim="0.27" head-touched="1"/>
<file p="src/declinedsites.h" v="unmerged" stray="15" authored="18" del="8" redone="4" sim="0.64" head-touched="1"/>
<file p="test/fordispatchhopfix/recvexpr/rc.cc" v="unmerged" stray="15" authored="15" del="0" redone="0" sim="0.00" head-touched="0"/>
<file p="src/mcpverbs.h" v="unmerged" stray="13" authored="13" del="7" redone="2" sim="0.86" head-touched="1"/>
… [2656 more display lines; full output is 288756 bytes on 1 raw line(s)]
`````

stderr:

`````
ripwire: warning: --stray-content read the newest 512 of 739 local branches; 227 older were not read (limit: 512 refs); pass --detail=1 to read every branch, or narrow the branches with a ref-name filter
`````

## `./build/ripwire . --stray-content=fix/`

*A second selection, the `fix/` ref family, picked at capture time from the refs this checkout really has and never the selection above: merged refs are OMITTED from the rows and counted in merged=; refs sharing no merge base with HEAD (a shallow clone, or a pre-rewrite history) land in unknown= with ok="0" — the counters always reconcile against refs=.*

**wall time: 8.69s**

`````
<!-- ripwire stray-content schema=ripwire.stray-content/v1: per local ref, lines/symbols NOT in HEAD: <ref ok= v= base= stray=>; v=unknown = no merge base. at=: commit+dirty+shallow. head=: the HEAD commit, bare 9-hex sha (at= adds +dirty). head_ref=: HEAD's branch (HEAD when detached); that branch itself is not scanned. refs=N: local branches scanned (refs/heads only); unmerged + superseded + merged + unknown = refs. blobs=N: distinct git blobs read for the sweep. unmerged=N: refs whose authored work the live line genuinely lacks. superseded=N: refs whose work the live line re-implemented (removed the same base code). merged=N: refs whose work HEAD already has; omitted from the rows. name=: the local branch. tip=: the branch tip commit (9 hex). date=: the tip's committer date, YYYY-MM-DD. files=N: files with stray lines; rows capped at 12, a more element counts the rest (detail=1 lists all). ref superseded=N>: of this ref's stray= lines, those in files the live line re-implemented. authored=N: lines this ref authored in the file vs its merge base. del=N: base lines this ref removed (0 = pure addition). redone=N: of del=, the base lines HEAD removed too (the supersession evidence). sim=: minhash containment, 0 to 1, of the ref's blob in HEAD's (pure-addition evidence). head-touched=1: the live line changed this path since the merge base. unknown=N: refs that could not be analysed (v=unknown, e.g. no merge base); never counted merged. file p=: the stray file, repo-relative. -->
<stray-content schema="ripwire.stray-content/v1" head="2d6423b14" head_ref="integration/train-072-r" refs="2" blobs="48" unmerged="0" superseded="1" merged="1" unknown="0" filter="fix/" at="2d6423b14">
<ref name="fix/cr984-r4" tip="1a9e927bc" date="2026-12-03" base="49b3af707" ok="1" v="superseded" stray="4" files="4" superseded="4">
<file p="src/answergrade.h" v="superseded" stray="1" authored="20" del="13" redone="11" sim="0.98" head-touched="1"/>
<file p="src/forpages.h" v="superseded" stray="1" authored="16" del="5" redone="5" sim="0.95" head-touched="1"/>
<file p="src/verbs_for.h" v="superseded" stray="1" authored="8" del="4" redone="4" sim="0.96" head-touched="1"/>
<file p="src/verbs_forroute.h" v="superseded" stray="1" authored="4" del="3" redone="3" sim="0.98" head-touched="1"/>
</ref>
</stray-content>
`````

## `./build/ripwire . --stray-content=lane/ --plan`

*Select the genuinely-unmerged refs of the `lane/` ref family and feed them to merge-scout for a landing order (a fully merged selection yields an empty landing set — still a measurement, disclosed on the root).*

**wall time: 53.02s**

`````
<!-- ripwire landing-plan schema=ripwire.landing-plan/v1: stranded-work landing order across refs, fewest conflicts first. at=: commit+dirty+shallow. refs_omitted=K: past the ref window (512 refs; whereis: 2097152 tree entries) the newest refs by committer date were read; K older local branches were not, in no count or row (a ref-name SUBSTR filter picks which; detail=1 reads all). -->
<landing-plan schema="ripwire.landing-plan/v1" head="2d6423b14" refs="512" unmerged="170" superseded="70" merged="272" undetermined="0" scouted="1" bounded="169" scout-ok="1" at="2d6423b14" refs_omitted="227">
<ref name="lane/cap-decay-1a" v="unmerged" stray="14800" files="58" scouted="1"/>
<ref name="lane/recv-xfile" v="unmerged" stray="9278" files="34" scouted="0"/>
<ref name="lane/stop-page" v="unmerged" stray="8379" files="40" scouted="0"/>
<ref name="lane/grep-zero-fallback" v="unmerged" stray="8305" files="20" scouted="0"/>
<ref name="lane/exploratory-stop" v="unmerged" stray="8288" files="44" scouted="0"/>
<ref name="lane/s3s6" v="unmerged" stray="8120" files="28" scouted="0"/>
<ref name="lane/answer-grade" v="unmerged" stray="8013" files="16" scouted="0"/>
<ref name="lane/answer-grade-r" v="unmerged" stray="7982" files="17" scouted="0"/>
<ref name="lane/silent-cap2" v="unmerged" stray="7875" files="13" scouted="0"/>
<ref name="lane/py-local-bind" v="unmerged" stray="7118" files="10" scouted="0"/>
<ref name="lane/train-b-pre-8797" v="unmerged" stray="6362" files="52" scouted="0"/>
<ref name="lane/train-b-pre-9c53" v="unmerged" stray="6360" files="52" scouted="0"/>
<ref name="lane/train-b-prerebase-e6b" v="unmerged" stray="6355" files="51" scouted="0"/>
<ref name="lane/train-b" v="unmerged" stray="6327" files="49" scouted="0"/>
<ref name="lane/train-b-pre-7447" v="unmerged" stray="6327" files="49" scouted="0"/>
<ref name="lane/subagent-primer" v="unmerged" stray="6077" files="47" scouted="0"/>
<ref name="lane/brief-r3" v="unmerged" stray="5637" files="45" scouted="0"/>
<ref name="lane/brief-r2" v="unmerged" stray="5216" files="34" scouted="0"/>
<ref name="lane/brief-cochange" v="unmerged" stray="4801" files="41" scouted="0"/>
<ref name="lane/brief-verb" v="unmerged" stray="4101" files="33" scouted="0"/>
<ref name="lane/costly-reach-1" v="unmerged" stray="3165" files="37" scouted="0"/>
<ref name="lane/qd-kinds-migrate" v="unmerged" stray="2888" files="33" scouted="0"/>
<ref name="lane/qual-ns-call-bind" v="unmerged" stray="2630" files="46" scouted="0"/>
<ref name="lane/xs-1119-d2-pin" v="unmerged" stray="2617" files="47" scouted="0"/>
<ref name="lane/import-proved-splits" v="unmerged" stray="2612" files="46" scouted="0"/>
<ref name="lane/parse-budget-det" v="unmerged" stray="2397" files="64" scouted="0"/>
<ref name="lane/clear-sweep" v="unmerged" stray="2318" files="18" scouted="0"/>
<ref name="lane/louvain-memset" v="unmerged" stray="2318" files="18" scouted="0"/>
… [709 more display lines; full output is 56901 bytes on 1 raw line(s)]
`````

stderr:

`````
ripwire: warning: --stray-content read the newest 512 of 739 local branches; 227 older were not read (limit: 512 refs); pass --detail=1 to read every branch, or narrow the branches with a ref-name filter
ripwire: warning: --plan scouted 1 of 170 unmerged branches for conflicts and landing order (limit: 12 arms, and 8192 indexed files across the arms); pass --detail=1 to scout every unmerged branch
`````

## `./build/ripwire . --stray-content=zzzz-no-such-ref --plan`

*A --plan filter that selects NO ref REFUSES (exit 1) naming the substring — before the wave-3 close this fell through to the '>512 refs match' sentence, and --abi under the same filter answered an empty measurement at exit 0.*

**exit code: 1** — **wall time: 5.58s**

`````
(empty)
`````

stderr:

`````
ripwire: --plan: --stray-content=zzzz-no-such-ref matches no local ref — a zero here would be a failure, not a measurement
  (the filter is a substring match against refs/heads names; run bare --stray-content to list them, e.g. --stray-content=feat/)
`````

## `./build/ripwire . --stray-content=lane/ --abi`

*Cross-branch ABI-break gate over the `lane/` ref family: struct byte-contract drift on each ref's AUTHORED paths — exit 2 when any drift row is found (the only kind that gates), 0 when the compared refs are clean, and exit 1 if the --stray-content filter matches no ref at all.*

**exit code: 2** — **wall time: 150.68s**

`````
<!-- ripwire abi schema=ripwire.abi/v1: cross-branch ABI-break gate: each local branch's structs on paths it authored (its diff from its merge base with HEAD), laid out lexically, compared with HEAD's; a match is omitted; exit 2 on a drift. head_ref= HEAD's branch, refs= branches read, candidates= structs HEAD declares and locates, compared= sites modelled on both sides, blobs= git blobs read; dropped= listed rows past the 12-per-ref cap; head_only= sites on paths only HEAD changed (out of scope); unmodelable= sites skipped: HEAD's copy has no model; unrelated= refs with no merge base, never compared, also in quiet=; broken_refs= refs with a drift; quiet= refs with no row (none differed or none compared); excluded_refs= refs with unlisted kinds only. window: shown= total= capped= (capped=1 cut). at=: commit+dirty+shallow. root=: p= relative to it. refs_omitted=K: past the ref window (512 refs; whereis: 2097152 tree entries) the newest refs by committer date were read; K older local branches were not, in no count or row (a ref-name SUBSTR filter picks which; detail=1 reads all). ref name= tip= date=: a branch with rows, its tip commit and date; the window and kind counts are its own. struct n= p= l= kind= head_size=: a struct, its file and line at HEAD, sizeof there. kind=drift: the byte contract differs (the kind that exits 2); unknown: the ref's copy could not be modelled, never read as same; absent: the ref does not define it at that path. drift= unknown= absent= count them on abi and ref; each row is on one kind count (absent at 0): their sum is every row, total= the listed ones. ref_size= size_delta=: sizeof on the ref and its distance from head_size=, only where the ref's copy was sized; size_delta=0 is the same size, not the same layout. d n= a= b=: a differing field as type@offset at HEAD (a=) and on the ref (b=), or absent. ref_caveat k= d=: why the ref's copy is unmodelled: kind, detail. head_caveat k= d=: a limit of HEAD's own model of the struct: kind, detail. rename=N: same slots and field types, other field names (or a same-type reorder): no byte moved; counted, listed under detail=1. spelling=N: same bytes, other type names; counted, listed under detail=1. stub=N: one side is an empty placeholder aggregate; counted, listed under detail=1. head-moved=N: the ref's copy equals its merge base's, so HEAD changed; counted, listed under detail=1. -->
<abi schema="ripwire.abi/v1" head_ref="integration/train-072-r" refs="512" candidates="3612" compared="50581" blobs="2127" total="260" shown="260" capped="0" dropped="0" head_only="1085250" unmodelable="18294" unrelated="0" broken_refs="83" quiet="287" excluded_refs="107" refs_omitted="227" at="2d64 … [line truncated: 105 more bytes on this line]
<ref name="lane/ge721-1123" tip="c415fc3a7" date="2026-11-25" total="10" shown="10" capped="0" head_only="1975" drift="8" unknown="2" head-moved="49">
<struct n="QdReport" p="src/verbs_quality.h" l="3299" kind="drift" head_size="1192" ref_size="64" size_delta="1128">
<d n="c" a="const QdComparison&amp;@0" b="absent"/>
<d n="staleAcks" a="std::vector&lt;rw::quality::StaleAck&gt;@8" b="absent"/>
<d n="saRows" a="std::vector&lt;rw::quality::StaleAck&gt;@32" b="absent"/>
<d n="counts" a="QdCounts@56" b="absent"/>
<d n="baselineAbsorbed" a="std::size_t@88" b="absent"/>
<d n="configDiag" a="rw::quality::RegisterMacroConfigDiagnostics@96" b="absent"/>
<d n="kd" a="KindsDisclosure@144" b="absent"/>
<d n="root" a="QdRootFields@232" b="absent"/>
<d n="outOfScope" a="absent" b="std::vector&lt;rw::quality::Regression&gt;@0"/>
<d n="foreignAcks" a="absent" b="std::vector&lt;rw::quality::StaleAck&gt;@24"/>
<d n="scopedOutGating" a="absent" b="std::size_t@48"/>
<d n="ackedCount" a="absent" b="std::size_t@56"/>
<head_caveat k="reference-member" d="c: a reference member&apos;s storage is unspecified"/>
</struct>
<struct n="LexMatchTfTable" p="src/lexical.h" l="781" kind="drift" head_size="256" ref_size="88" size_delta="168">
<d n="matchToks" a="const std::vector&lt;LexMatchTok&gt;&amp;@0" b="absent"/>
<d n="uniqueCount" a="std::size_t@8" b="std::size_t@0"/>
<d n="margin" a="LexTermMargin@16" b="LexTermMargin@80"/>
<d n="headIndex" a="LexHeadIndex@24" b="absent"/>
<d n="dl" a="std::vector&lt;int&gt;@160" b="std::vector&lt;int&gt;@8"/>
<d n="tf" a="std::vector&lt;int&gt;@184" b="std::vector&lt;int&gt;@32"/>
<d n="nameDf" a="std::vector&lt;int&gt;@208" b="std::vector&lt;int&gt;@56"/>
<d n="variantDocDf" a="std::vector&lt;std::uint32_t&gt;@232" b="absent"/>
<head_caveat k="reference-member" d="matchToks: a reference member&apos;s storage is unspecified"/>
</struct>
<struct n="QdRootFields" p="src/verbs_quality.h" l="3257" kind="drift" head_size="960" ref_size="816" size_delta="144">
… [2248 more display lines; full output is 146863 bytes on 1 raw line(s)]
`````

stderr:

`````
ripwire: warning: --abi read the newest 512 of 739 local branches; 227 older were not read (limit: 512 refs); pass --detail=1 to read every branch, or narrow the branches with a ref-name filter
`````

## `./build/ripwire . --whereis=rankGraphTeleport`

*Which ref's tree defines or mentions SYM — HEAD first, then every local branch. The default renders two pages under the same 60-row cap, the definitions page (kind="def" rows and the kind="text" lines no parse read, the references counted in <refs count= next=>) and the whole list, and serves the definitions page when it shows more definitions, whatever its bytes, else only when it is strictly shorter. Which page a run serves depends on the branches it reads, and the root says which: listing="defs" is the definitions page, no listing= is the whole list. In this capture the definitions page shows more definitions, so the default serves it (listing="defs"): HEAD's definition, then the branches' kind="text" rows, with HEAD's references counted rather than listed; some branch copies sit in blobs past the parse guard (<unparsed>).*

**wall time: 47.72s**

`````
<!-- ripwire whereis schema=ripwire.whereis/v1: every LOCAL ref whose tree holds sym= (refs_scanned=, blobs=), HEAD first: <hit ref= tip= date= p= l= kind= t=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). at=: commit+dirty+shallow. next=: the one pasteable follow-up. refs_omitted=K: past the ref window (512 refs; whereis: 2097152 tree entries) the newest refs by committer date were read; K older local branches were not, in no count or row (a ref-name SUBSTR filter picks which; detail=1 reads all). hits=N: occurrences in HEAD plus every scanned local ref's full tree (the total rows). on-head=1|0: whether HEAD's tree holds it; 0 beside hits = it lives only on a branch. head_labels=index: HEAD kind= from the parsed index; lexical: text heuristic. ref_labels=parsed: another ref's kind= from the index's own tags parse of its blob (one per blob and path; HEAD's own blob takes HEAD's labels); a blob with no line a loose lexical test calls worth parsing is not parsed and its rows read ref; kind=text: such a line no parse read, never a def. unparsed blobs=N: other refs' blobs holding a line worth parsing that no parse read (past the runaway guard, or the parser could not finish); those lines read kind=text; next= lifts the guard. unparsed rows=N: the kind=text rows those blobs gave. hit refs=N: N scanned refs hold this same definition (or kind=text) line (path + text); printed once for the first by name, whose ref= tip= date= l= it carries; defs page only, absent = one ref; hits= counts every copy, listing=all prints each. folded=N: def (or text) rows of other refs a listed row's refs= stands for; shown + more + folded + refs count = hits on the first page. more hits=N: rows after this page; page on with offset=next_offset. listing=defs|refs: only those kind= rows listed (defs: def and text); under defs <refs count=N next=> counts the kind=ref rows and next= lists them; the window counts listed rows; default: defs if it lists more defs than all, else if shorter; a def the parser does not model (define_method, setattr, assignment) is a counted ref. head_date=: a hit without tip= date= has tip= at=, date= this. -->
<whereis schema="ripwire.whereis/v1" sym="rankGraphTeleport" on-head="1" refs_scanned="336" blobs="10582" hits="3459493" head_labels="index" refs_omitted="670" shown="60" capped="1" total="111" has_more="1" next_offset="60" offset="0" limit="0" listing="defs" folded="1969" ref_labels="parsed" head_d … [line truncated: 32 more bytes on this line]
<unparsed blobs="280" rows="1942" next="--whereis=rankGraphTeleport --detail=1"/>
<hit ref="HEAD" p="src/graph.h" l="12538" kind="def" t="inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/act-edges-cc599f0ed" tip="cc599f0ed" date="2026-11-29" p="src/graph.h" l="15117" kind="text" refs="199" t="inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/act-edges-cc599f0ed" tip="cc599f0ed" date="2026-11-29" p="src/main.cpp" l="1527" kind="text" refs="261" t="rw::RankedGraph    ranked = isDecay ? rankGraphTeleport( d.g, churnDecayTeleportWorkspace( rootDirs, d.ing, &amp;hasChurnEvidence ) )"/>
<hit ref="backup/act-edges-cc599f0ed" tip="cc599f0ed" date="2026-11-29" p="test/grepbytescheck.sh" l="129" kind="text" refs="90" t="# rankGraphTeleport (24 hits: one function and its doc mentions)."/>
<hit ref="backup/act-edges-cc599f0ed" tip="cc599f0ed" date="2026-11-29" p="docs/COMMANDS.md" l="1635" kind="text" refs="108" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/act-edges-cc599f0ed" tip="cc599f0ed" date="2026-11-29" p="docs/COMMANDS.md" l="1666" kind="text" refs="108" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/act-edges-cc599f0ed" tip="cc599f0ed" date="2026-11-29" p="docs/COMMANDS.md" l="4717" kind="text" refs="108" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/act-edges-cc599f0ed" tip="cc599f0ed" date="2026-11-29" p="docs/EVALS.md" l="14502" kind="text" refs="282" t="- **(i) Static.** A&apos;s diff leaves `priorwt::weight`, graph.h:4378, `biasPrior`, `rankGraphTeleport`, `rankGraph` and `diffTeleport` byte-unchanged. `rankDefaultMap`&apos … [line truncated: 37 more bytes on this line]
<hit ref="backup/act-edges-cc599f0ed" tip="cc599f0ed" date="2026-11-29" p="docs/EVALS.md" l="14620" kind="text" refs="282" t="- Gate S (i): `priorwt::weight`, the `priorWeight` assignment, `biasPrior`, `rankGraphTeleport`, `rankGraph`, `diffTeleport`"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="149" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="307" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="453" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="501" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="537" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="570" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="632" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="1961" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="1990" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="2025" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="2063" kind="text" refs="8" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="3252" kind="text" refs="8" t="&lt;hit ref=&quot;d2split/snapshot-e795983f&quot; tip=&quot;e795983f8&quot; date=&quot;2026-09-16&quot; p=&quot;test/crossrefcheck.sh&quo … [line truncated: 245 more bytes on this line]
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="3846" kind="text" refs="4" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="backup/tangle-rule-pre-main-rebase" tip="5559c884d" date="2026-11-24" p="docs/captures/COMMANDS_showcase_2026-11-23.md" l="5858" kind="text" refs="4" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="community/994-rebase" tip="fb5537dcc" date="2026-12-05" p="src/graph.h" l="12538" kind="def" refs="137" t="inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="integration/train-072-community" tip="c6d09a72b" date="2026-12-07" p="docs/captures/COMMANDS_showcase_2026-12-07.md" l="149" kind="text" refs="2" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="integration/train-072-community" tip="c6d09a72b" date="2026-12-07" p="docs/captures/COMMANDS_showcase_2026-12-07.md" l="314" kind="text" refs="2" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="integration/train-072-community" tip="c6d09a72b" date="2026-12-07" p="docs/captures/COMMANDS_showcase_2026-12-07.md" l="475" kind="text" refs="2" t="&lt;![CDATA[inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
… [36 more display lines; full output is 19847 bytes on 1 raw line(s)]
`````

stderr:

`````
ripwire: warning: --whereis read the newest 336 of 1006 local branches; 670 older were not read (limit: 2097152 tree entries across all refs, 337 refs with HEAD at this tree's size); pass --detail=1 to read every branch, or narrow the branches with a ref-name filter
ripwire: warning: --whereis left 280 branch blobs unparsed, their rows kind=text (limit: 256 blobs or 64 MB per answer); pass --detail=1 to parse every one
`````

## `./build/ripwire . --whereis=rankGraphTeleport --whereis-listing=all`

*The whole hit list asked for by name: under the same 60-row cap HEAD's references fill the list before any branch row arrives, so it can show fewer definitions than the definitions page. The default serves this page only when both show the same definitions and the definitions page is not strictly shorter (a tie serves this page); in this capture the default above served the definitions page instead, so the two outputs differ: this page is HEAD's one definition, then its references.*

**wall time: 66.58s**

`````
<!-- ripwire whereis schema=ripwire.whereis/v1: every LOCAL ref whose tree holds sym= (refs_scanned=, blobs=), HEAD first: <hit ref= tip= date= p= l= kind= t=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). at=: commit+dirty+shallow. next=: the one pasteable follow-up. refs_omitted=K: past the ref window (512 refs; whereis: 2097152 tree entries) the newest refs by committer date were read; K older local branches were not, in no count or row (a ref-name SUBSTR filter picks which; detail=1 reads all). hits=N: occurrences in HEAD plus every scanned local ref's full tree (the total rows). on-head=1|0: whether HEAD's tree holds it; 0 beside hits = it lives only on a branch. head_labels=index: HEAD kind= from the parsed index; lexical: text heuristic. ref_labels=parsed: another ref's kind= from the index's own tags parse of its blob (one per blob and path; HEAD's own blob takes HEAD's labels); a blob with no line a loose lexical test calls worth parsing is not parsed and its rows read ref; kind=text: such a line no parse read, never a def. unparsed blobs=N: other refs' blobs holding a line worth parsing that no parse read (past the runaway guard, or the parser could not finish); those lines read kind=text; next= lifts the guard. unparsed rows=N: the kind=text rows those blobs gave. hit t_bytes=N: t= previews an N-byte line (over 300 B): 200 B at most, its first bytes cut on a UTF-8 boundary plus an ellipsis. t_cut rows=N: rows of this page whose t= is a preview (each carries t_bytes=); next= replays this page (same listing, window, rows) with every line whole. more hits=N: rows after this page; page on with offset=next_offset. head_date=: a hit without tip= date= has tip= at=, date= this. -->
<whereis schema="ripwire.whereis/v1" sym="rankGraphTeleport" on-head="1" refs_scanned="336" blobs="10582" hits="3459493" head_labels="index" refs_omitted="670" shown="60" capped="1" total="3459493" has_more="1" next_offset="60" offset="0" limit="0" ref_labels="parsed" head_date="2026-12-08" at="2d64 … [line truncated: 7 more bytes on this line]
<unparsed blobs="280" rows="1942" next="--whereis=rankGraphTeleport --whereis-listing=all --detail=1"/>
<t_cut rows="4" next="--whereis=rankGraphTeleport --whereis-listing=all --whereis-full-text"/>
<hit ref="HEAD" p="src/graph.h" l="12538" kind="def" t="inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="HEAD" p="present/deck5_ripwire_build.js" l="1269" kind="ref" t="s.addText(&quot;$ ripwire . --callers=rankGraphTeleport&quot;, { x: 8.68, y: 2.1, w: 3.8, h: 0.3, fontFace: MONO, fontSize: 10, color: MUTED, margin: 0 });"/>
<hit ref="HEAD" p="present/deck5_ripwire_build.js" l="1271" kind="ref" t="{ text: &quot;&lt;callers of=\&quot;rankGraphTeleport\&quot;\n  defs=\&quot;1\&quot; count=\&quot;7\&quot; &quot;, options: { color: TEXT } },"/>
<hit ref="HEAD" p="present/deck5_ripwire_build.js" l="1285" kind="ref" t_bytes="478" t="&quot;- The --callers example: `ripwire . --callers=rankGraphTeleport` answered defs=\&quot;1\&quot; count=\&quot;6\&quot; counts_floor=\&quot;1\&quot;, with runEval and rankGraph as its first two rows, on main 4 … [line truncated: 26 more bytes on this line]
<hit ref="HEAD" p="src/cli.h" l="154" kind="ref" t="// tokens on --around=rankGraphTeleport vs 5,860 B at depth 1; the root&apos;s"/>
<hit ref="HEAD" p="src/crossref.h" l="4309" kind="ref" t="// code above the real definition: `--whereis=rankGraphTeleport` opened with three kind=&quot;def&quot; rows into"/>
<hit ref="HEAD" p="src/didyoumean.h" l="238" kind="ref" t="// `--path=rankGraphTeleport,` printed &quot;endpoint not found:  (did you mean &apos;A&apos;?)&quot;. Guarded at the shared walk"/>
<hit ref="HEAD" p="src/eval.h" l="328" kind="ref" t="const std::vector&lt;float&gt; r = rankGraphTeleport( g, diffTeleport( ing, seedMask ) ).rank;"/>
<hit ref="HEAD" p="src/graph.h" l="299" kind="ref" t="// renormalized to Σ=1 in rankGraphTeleport — so every teleport-based"/>
<hit ref="HEAD" p="src/graph.h" l="12469" kind="ref" t="// prior (never the edges) and renormalized in rankGraphTeleport. Every symbol whose name is missing from"/>
<hit ref="HEAD" p="src/graph.h" l="12526" kind="ref" t="// discard out. That is what this used to be: rankGraphTeleport called pageRankDouble, threw away its return,"/>
<hit ref="HEAD" p="src/graph.h" l="12571" kind="ref" t="// `rank = takeRank( rankGraphTeleport( … ), d )` is the only spelling, and it fills both or neither."/>
<hit ref="HEAD" p="src/graph.h" l="12585" kind="ref" t="return rankGraphTeleport( g, std::vector&lt;float&gt;( N, ranked ? 1.0f / float( ranked ) : 0.f ), alpha );"/>
<hit ref="HEAD" p="src/graph.h" l="13231" kind="ref" t="// the anchor-count is not a cliff), run the EXISTING PPR machinery (rankGraphTeleport — the same"/>
<hit ref="HEAD" p="src/graph.h" l="13301" kind="ref" t="const std::vector&lt;float&gt; ppr = rankGraphTeleport( g, p ).rank;"/>
<hit ref="HEAD" p="src/main.cpp" l="1487" kind="ref" t="rw::RankedGraph ranked  = stubbed ? rw::RankedGraph{} : rankGraphTeleport( d.g, churnPriorFromDecayed( d.ing, mined.weights, mined.anyHistory ) );"/>
<hit ref="HEAD" p="src/main.cpp" l="1526" kind="ref" t="rw::RankedGraph    ranked = isDecay ? rankGraphTeleport( d.g, churnDecayTeleportWorkspace( rootDirs, d.ing, &amp;hasChurnEvidence ) )"/>
<hit ref="HEAD" p="src/main.cpp" l="1527" kind="ref" t=": rankGraphTeleport( d.g, churnTeleportWorkspace( rootDirs, d.ing, &quot;18 months ago&quot;, &amp;hasChurnEvidence ) );"/>
<hit ref="HEAD" p="src/main.cpp" l="1541" kind="ref" t="rw::RankedGraph    ranked = rankGraphTeleport( d.g, churnTeleport( d.root, d.ing, &quot;18 months ago&quot;, d.cfg.since.empty() ? nullptr : &amp;sinceScope, &amp;hasChurnEvidence ) );"/>
<hit ref="HEAD" p="src/main.cpp" l="2068" kind="ref" t="rank = rw::takeRank( rankGraphTeleport( g, diffTeleport( ing, changed ) ), rankDisclosure );"/>
<hit ref="HEAD" p="src/mcp.h" l="2895" kind="ref" t="//   queries:[&quot;callers:rankGraphTeleport&quot;, {&quot;verb&quot;:&quot;slice&quot;,&quot;symbol&quot;:&quot;…&quot;}]"/>
<hit ref="HEAD" p="src/mcpindex.h" l="1367" kind="ref" t="// symbols, the rest uniform, then rankGraphTeleport (which also applies the name-quality biasPrior"/>
<hit ref="HEAD" p="src/mcpindex.h" l="1403" kind="ref" t="const auto [ wsRank, wsIters, wsConverged ] = rankGraphTeleport( ix.g, diffTeleport( ix.ing, changed ) );"/>
<hit ref="HEAD" p="src/mcpverbs.h" l="6461" kind="ref" t="// the colon is a SEPARATOR, and `callers: rankGraphTeleport` is how a human writes one. Untrimmed, the"/>
<hit ref="HEAD" p="src/mcpverbs.h" l="6463" kind="ref" t="//   symbol not found: &apos; rankGraphTeleport&apos; (did you mean &apos;rankGraphTeleport&apos;?)"/>
<hit ref="HEAD" p="src/rankcache.h" l="5" kind="ref" t="// out-degrees, the name-quality prior weights and the count of unranked units (graph.h rankGraphTeleport / rankGraph). Nothing"/>
… [36 more display lines; full output is 13532 bytes on 1 raw line(s)]
`````

stderr:

`````
ripwire: warning: --whereis read the newest 336 of 1006 local branches; 670 older were not read (limit: 2097152 tree entries across all refs, 337 refs with HEAD at this tree's size); pass --detail=1 to read every branch, or narrow the branches with a ref-name filter
ripwire: warning: --whereis left 280 branch blobs unparsed, their rows kind=text (limit: 256 blobs or 64 MB per answer); pass --detail=1 to parse every one
`````

## `./build/ripwire . --quality-delta=HEAD~1..HEAD --quality-kinds=complexity,dead-code`

*A ref range run for two of the sixteen kinds only: the named kinds' rows are exactly their rows in the full answer, the header names the others (kinds_skipped=, skipped_why="selector"), and a pass no named kind needs does not run. The replay a memory-stopped range answer hands back (kinds_next=) is this flag. It needs --quality-delta (either form); refused beside --quality-ack or --quality-baseline.*

**wall time: 30.21s**

`````
<!-- ripwire quality-delta schema=ripwire.quality-delta/v1: only what the change made WORSE vs baseline=: regressions= minor= gating=; <r kind= sym= p= was= now= gating= bar=>, <sa> acked. value-ref-excluded=N: internal functions kept off because a table, field or argument in another function or at file scope holds them (matched by name, not a proven call); a floor. stale=N: ack ledger rows whose target no longer applies (sa rows); never gating. stale_by_kind=: stale= split by ack kind (kind:N,...); the sa rows are collapsed. stale_next=: the call printing the sa rows and the full header. preexisting-worse=N: regressions on symbols that existed at baseline; they gate when major. new-symbol=N: NEW code; new-symbol rows never gate, except defect-shape format-arity, ceiling=, tangle. register-macro-excluded=N: symbols skipped: self-registering test/bench macros or Rust #[test]; a floor. declined-call-excluded=N: symbols kept out of dead-code only because a declined call may mean them; a floor. api-new-surface=N: new PUBLIC symbols; a count, never gates, not in regressions=. renames=/rename_window_commits=: git rename pairs read over that many commits, to re-file baseline and acks. acked_by_rename=/acked_by_content=: acked= suppressions matched via git renames / an equal body hash. kinds_skipped=: kinds NOT run, so none of their rows is here and every count covers the rest; a count only they feed is absent. skipped_why=selector (the caller chose; stale acks judged for those kinds only) | memory (see ingest_scope=) | selector,memory (both). acked=N: findings suppressed by the ack ledger, listed as sa rows; never gating. base_ref=/target_ref=: the two resolved full shas a range compared (committed trees; at= omitted). churn=unavailable: range form; short-horizon-churn cannot be measured, so its silence is not no churn. -->
<quality-delta schema="ripwire.quality-delta/v1" baseline="ref-pair" regressions="0" minor="0" acked="0" stale="31" preexisting-worse="0" new-symbol="0" gating="0" register-macro-excluded="65" api-new-surface="0" base_ref="5e1a55e6a0540560777ef5dcdd45a248c5726632" target_ref="2d6423b142829ddc95db30b … [line truncated: 589 more bytes on this line]
</quality-delta>
`````

## `./build/ripwire . --whereis=rankGraphTeleport --whereis-listing=all --whereis-full-text`

*The --whereis-listing=all page with every t= line whole: that page previews each line over 300 B (200 B and t_bytes=, its <t_cut rows= next=> naming this call), and --whereis-full-text replays it with the same listing, window, rows and labels. MCP: full_text=true.*

**wall time: 34.98s**

`````
<!-- ripwire whereis schema=ripwire.whereis/v1: every LOCAL ref whose tree holds sym= (refs_scanned=, blobs=), HEAD first: <hit ref= tip= date= p= l= kind= t=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). at=: commit+dirty+shallow. next=: the one pasteable follow-up. refs_omitted=K: past the ref window (512 refs; whereis: 2097152 tree entries) the newest refs by committer date were read; K older local branches were not, in no count or row (a ref-name SUBSTR filter picks which; detail=1 reads all). hits=N: occurrences in HEAD plus every scanned local ref's full tree (the total rows). on-head=1|0: whether HEAD's tree holds it; 0 beside hits = it lives only on a branch. head_labels=index: HEAD kind= from the parsed index; lexical: text heuristic. ref_labels=parsed: another ref's kind= from the index's own tags parse of its blob (one per blob and path; HEAD's own blob takes HEAD's labels); a blob with no line a loose lexical test calls worth parsing is not parsed and its rows read ref; kind=text: such a line no parse read, never a def. unparsed blobs=N: other refs' blobs holding a line worth parsing that no parse read (past the runaway guard, or the parser could not finish); those lines read kind=text; next= lifts the guard. unparsed rows=N: the kind=text rows those blobs gave. more hits=N: rows after this page; page on with offset=next_offset. head_date=: a hit without tip= date= has tip= at=, date= this. -->
<whereis schema="ripwire.whereis/v1" sym="rankGraphTeleport" on-head="1" refs_scanned="336" blobs="10582" hits="3459493" head_labels="index" refs_omitted="670" shown="60" capped="1" total="3459493" has_more="1" next_offset="60" offset="0" limit="0" ref_labels="parsed" head_date="2026-12-08" at="2d64 … [line truncated: 7 more bytes on this line]
<unparsed blobs="280" rows="1942" next="--whereis=rankGraphTeleport --whereis-listing=all --detail=1"/>
<hit ref="HEAD" p="src/graph.h" l="12538" kind="def" t="inline RankedGraph rankGraphTeleport( const Graph&amp; g, const std::vector&lt;float&gt;&amp; p, float alpha = 0.85f )"/>
<hit ref="HEAD" p="present/deck5_ripwire_build.js" l="1269" kind="ref" t="s.addText(&quot;$ ripwire . --callers=rankGraphTeleport&quot;, { x: 8.68, y: 2.1, w: 3.8, h: 0.3, fontFace: MONO, fontSize: 10, color: MUTED, margin: 0 });"/>
<hit ref="HEAD" p="present/deck5_ripwire_build.js" l="1271" kind="ref" t="{ text: &quot;&lt;callers of=\&quot;rankGraphTeleport\&quot;\n  defs=\&quot;1\&quot; count=\&quot;7\&quot; &quot;, options: { color: TEXT } },"/>
<hit ref="HEAD" p="present/deck5_ripwire_build.js" l="1285" kind="ref" t="&quot;- The --callers example: `ripwire . --callers=rankGraphTeleport` answered defs=\&quot;1\&quot; count=\&quot;6\&quot; counts_floor=\&quot;1\&quot;, with runEval and rankGraph as its first two rows, on main 40a1895b. On ma … [line truncated: 355 more bytes on this line]
<hit ref="HEAD" p="src/cli.h" l="154" kind="ref" t="// tokens on --around=rankGraphTeleport vs 5,860 B at depth 1; the root&apos;s"/>
<hit ref="HEAD" p="src/crossref.h" l="4309" kind="ref" t="// code above the real definition: `--whereis=rankGraphTeleport` opened with three kind=&quot;def&quot; rows into"/>
<hit ref="HEAD" p="src/didyoumean.h" l="238" kind="ref" t="// `--path=rankGraphTeleport,` printed &quot;endpoint not found:  (did you mean &apos;A&apos;?)&quot;. Guarded at the shared walk"/>
<hit ref="HEAD" p="src/eval.h" l="328" kind="ref" t="const std::vector&lt;float&gt; r = rankGraphTeleport( g, diffTeleport( ing, seedMask ) ).rank;"/>
<hit ref="HEAD" p="src/graph.h" l="299" kind="ref" t="// renormalized to Σ=1 in rankGraphTeleport — so every teleport-based"/>
<hit ref="HEAD" p="src/graph.h" l="12469" kind="ref" t="// prior (never the edges) and renormalized in rankGraphTeleport. Every symbol whose name is missing from"/>
<hit ref="HEAD" p="src/graph.h" l="12526" kind="ref" t="// discard out. That is what this used to be: rankGraphTeleport called pageRankDouble, threw away its return,"/>
<hit ref="HEAD" p="src/graph.h" l="12571" kind="ref" t="// `rank = takeRank( rankGraphTeleport( … ), d )` is the only spelling, and it fills both or neither."/>
<hit ref="HEAD" p="src/graph.h" l="12585" kind="ref" t="return rankGraphTeleport( g, std::vector&lt;float&gt;( N, ranked ? 1.0f / float( ranked ) : 0.f ), alpha );"/>
<hit ref="HEAD" p="src/graph.h" l="13231" kind="ref" t="// the anchor-count is not a cliff), run the EXISTING PPR machinery (rankGraphTeleport — the same"/>
<hit ref="HEAD" p="src/graph.h" l="13301" kind="ref" t="const std::vector&lt;float&gt; ppr = rankGraphTeleport( g, p ).rank;"/>
<hit ref="HEAD" p="src/main.cpp" l="1487" kind="ref" t="rw::RankedGraph ranked  = stubbed ? rw::RankedGraph{} : rankGraphTeleport( d.g, churnPriorFromDecayed( d.ing, mined.weights, mined.anyHistory ) );"/>
<hit ref="HEAD" p="src/main.cpp" l="1526" kind="ref" t="rw::RankedGraph    ranked = isDecay ? rankGraphTeleport( d.g, churnDecayTeleportWorkspace( rootDirs, d.ing, &amp;hasChurnEvidence ) )"/>
<hit ref="HEAD" p="src/main.cpp" l="1527" kind="ref" t=": rankGraphTeleport( d.g, churnTeleportWorkspace( rootDirs, d.ing, &quot;18 months ago&quot;, &amp;hasChurnEvidence ) );"/>
<hit ref="HEAD" p="src/main.cpp" l="1541" kind="ref" t="rw::RankedGraph    ranked = rankGraphTeleport( d.g, churnTeleport( d.root, d.ing, &quot;18 months ago&quot;, d.cfg.since.empty() ? nullptr : &amp;sinceScope, &amp;hasChurnEvidence ) );"/>
<hit ref="HEAD" p="src/main.cpp" l="2068" kind="ref" t="rank = rw::takeRank( rankGraphTeleport( g, diffTeleport( ing, changed ) ), rankDisclosure );"/>
<hit ref="HEAD" p="src/mcp.h" l="2895" kind="ref" t="//   queries:[&quot;callers:rankGraphTeleport&quot;, {&quot;verb&quot;:&quot;slice&quot;,&quot;symbol&quot;:&quot;…&quot;}]"/>
<hit ref="HEAD" p="src/mcpindex.h" l="1367" kind="ref" t="// symbols, the rest uniform, then rankGraphTeleport (which also applies the name-quality biasPrior"/>
<hit ref="HEAD" p="src/mcpindex.h" l="1403" kind="ref" t="const auto [ wsRank, wsIters, wsConverged ] = rankGraphTeleport( ix.g, diffTeleport( ix.ing, changed ) );"/>
<hit ref="HEAD" p="src/mcpverbs.h" l="6461" kind="ref" t="// the colon is a SEPARATOR, and `callers: rankGraphTeleport` is how a human writes one. Untrimmed, the"/>
<hit ref="HEAD" p="src/mcpverbs.h" l="6463" kind="ref" t="//   symbol not found: &apos; rankGraphTeleport&apos; (did you mean &apos;rankGraphTeleport&apos;?)"/>
<hit ref="HEAD" p="src/rankcache.h" l="5" kind="ref" t="// out-degrees, the name-quality prior weights and the count of unranked units (graph.h rankGraphTeleport / rankGraph). Nothing"/>
<hit ref="HEAD" p="src/selectorrefuse.h" l="7" kind="ref" t="// (&quot;that file defines no &apos;rankGraphTeleport&apos;&quot;), names the files that DO define the name, and hands back a"/>
… [35 more display lines; full output is 14039 bytes on 1 raw line(s)]
`````

stderr:

`````
ripwire: warning: --whereis read the newest 336 of 1006 local branches; 670 older were not read (limit: 2097152 tree entries across all refs, 337 refs with HEAD at this tree's size); pass --detail=1 to read every branch, or narrow the branches with a ref-name filter
ripwire: warning: --whereis left 280 branch blobs unparsed, their rows kind=text (limit: 256 blobs or 64 MB per answer); pass --detail=1 to parse every one
`````

## `./build/ripwire . --whereis=computeOnePairOverlap --with-history`

*Same, plus a git-history <fate> row (never / removed-by-commit) for names no tree carries.*

**wall time: 50.48s**

`````
<!-- ripwire whereis schema=ripwire.whereis/v1: every LOCAL ref whose tree holds sym= (refs_scanned=, blobs=), HEAD first: <hit ref= tip= date= p= l= kind= t=>. window: shown= capped= (capped=1 cut). at=: commit+dirty+shallow. next=: the one pasteable follow-up. refs_omitted=K: past the ref window (512 refs; whereis: 2097152 tree entries) the newest refs by committer date were read; K older local branches were not, in no count or row (a ref-name SUBSTR filter picks which; detail=1 reads all). hits=N: occurrences in HEAD plus every scanned local ref's full tree (the total rows). on-head=1|0: whether HEAD's tree holds it; 0 beside hits = it lives only on a branch. head_labels=index: HEAD kind= from the parsed index; lexical: text heuristic. ref_labels=parsed: another ref's kind= from the index's own tags parse of its blob (one per blob and path; HEAD's own blob takes HEAD's labels); a blob with no line a loose lexical test calls worth parsing is not parsed and its rows read ref; kind=text: such a line no parse read, never a def. hit refs=N: N scanned refs hold this same definition (or kind=text) line (path + text); printed once for the first by name, whose ref= tip= date= l= it carries; defs page only, absent = one ref; hits= counts every copy, listing=all prints each. folded=N: def (or text) rows of other refs a listed row's refs= stands for; shown + more + folded + refs count = hits on the first page. listing=defs|refs: only those kind= rows listed (defs: def and text); under defs <refs count=N next=> counts the kind=ref rows and next= lists them; the window counts listed rows; default: defs if it lists more defs than all, else if shorter; a def the parser does not model (define_method, setattr, assignment) is a counted ref. head_date=: a hit without tip= date= has tip= at=, date= this. -->
<whereis schema="ripwire.whereis/v1" sym="computeOnePairOverlap" on-head="1" refs_scanned="336" blobs="10582" hits="174700" head_labels="index" refs_omitted="670" shown="2" capped="0" listing="defs" folded="335" ref_labels="parsed" head_date="2026-12-08" at="2d6423b14">
<history probed="1" head="2d6423b14" commits="8822" removed-names="66724"/>
<hit ref="HEAD" p="src/mergescout.h" l="743" kind="def" t="inline PairOverlap computeOnePairOverlap( std::size_t a, std::size_t b, const Arm&amp; armA, const Arm&amp; armB )"/>
<hit ref="backup/act-edges-cc599f0ed" tip="cc599f0ed" date="2026-11-29" p="src/mergescout.h" l="696" kind="def" refs="336" t="inline PairOverlap computeOnePairOverlap( std::size_t a, std::size_t b, const Arm&amp; armA, const Arm&amp; armB )"/>
<refs count="174363" next="--whereis=computeOnePairOverlap --whereis-listing=refs"/>
</whereis>
`````

stderr:

`````
ripwire: warning: --whereis read the newest 336 of 1006 local branches; 670 older were not read (limit: 2097152 tree entries across all refs, 337 refs with HEAD at this tree's size); pass --detail=1 to read every branch, or narrow the branches with a ref-name filter
`````

## `./build/ripwire . --flags`

*The dark-content dashboard: gates BUILT but OFF. CHANGED: no longer invents gates from comments/heredocs, so the count only reflects real ifndef/define, CMake option(), and getenv gates.*

**wall time: 5.71s**

`````
<!-- ripwire flags schema=ripwire.flags/v1: BUILT but DARK: <gate name= kind=compile|cmake|env default= dark= regions=/loc=(#if only) reads= p= l=> with <read p= l=> sites. writes_capped=/reads_capped=: 1 = cut. next=: the one pasteable follow-up. gates=/dark_gates=: gate rows (never cut) / those whose default keeps the guarded code out of the build. compile=/cmake=/env=: gates by kind: ifndef/define header gate, CMake option(), getenv read. files=N: files this verb scanned for gates (source + CMakeLists), wider than the map's corpus. -->
<!-- BASH: a parameter expansion in a .sh/.bash/.zsh file is an env read (kind="env") unless the same file assigned that name before it (lexical order in one file: no flow, no source following). An assignment takes effect where its command ends, so X="${X:-d}" or a quoted value spanning lines still reads the caller's X. Each Bash read row carries form= (required for :? and ?, default for :-, unset-default for -, settest for + and :+ and a -n/-z operand of [, [[ or test, assign for := and =, plain for $X and ${X}); colon="1" when the colon spelling makes an EMPTY value count as unset (colon="0" when not, absent when the expansion has no operator); default= the literal default word, possibly empty; test="n" or "z" when the read is the operand of that test. writes= on a gate counts, and write rows list, every Bash assignment of the name anywhere in the repo (X=, export X=, local, declare, readonly, read, for, mapfile, getopts, printf -v, := expansions, and the REPLY, OPTARG or MAPFILE that read, select, getopts and mapfile set themselves; not a prefix X=v cmd, which reaches only that command). A local, or a declare inside a function, hides reads only to the end of that function; a write inside $( ) or ( ) only to that subshell's end; an element write X[i]= hides only subscripted ${X[i]} reads, never the scalar $X. Write rows are paged like the reads (shown_writes= writes_capped= and more writes= as for reads). ambient="1": a name Bash or the login always sets (BASH_*, PWD, HOME, PATH, RANDOM and the like), never unsupplied. generated_skipped=N on the root: shell files this verb read but did not harvest because a GENERATED and DO NOT EDIT banner opens them. nesting_cut=N on the root: shell files where an expansion nested more than 32 deep inside another's word (${A:-${B:-…}}) was not read past that depth, so a read there may be missing. -->
<!-- ROWS AND WHAT IS NEVER CUT: the gate rows ARE the answer this verb was asked for and are never windowed, capped or paged, and gates/dark_gates/compile/cmake/env/files on the root plus regions/loc/reads/dark on every gate are counted over the FULL set before any cap exists. What pages is the read SITES under one gate, at 8 a gate by default: a gate whose sites were cut says shown_reads= (the rows this run printed) with reads_capped="1", against the reads= total already on the same element, and the more reads= child keeps naming the remainder. The pair is emitted ONLY on a gate that was cut, never as a capped="0" on the gates that fit. limit=N raises the per gate cap (offset=M skips that many sites in every gate), detail lifts it entirely, and next= on the root is the exact pasteable invocation that shows every site this run dropped. -->
<flags schema="ripwire.flags/v1" gates="595" dark_gates="584" compile="15" cmake="13" env="567" files="5333" generated_skipped="1" next="--flags --limit=1041">
<gate name="ARM" kind="env" default="unset" dark="1" regions="1" loc="816" reads="4" p="test/langcensuscheck.sh" l="93" writes="1">
<read p="src/infra/profilePmc.h" l="89"/>
<read p="test/langcensuscheck.sh" l="93" form="default" colon="1" default="arm1"/>
<read p="test/langcensuscheck.sh" l="96" form="default" colon="1" default="arm1"/>
<read p="test/langcensuscheck.sh" l="98" form="default" colon="1" default="arm1"/>
<write p="test/cppextqualcheck.sh" l="109"/>
</gate>
<gate name="FIXTURE_DARK_FEATURE" kind="compile" default="0" dark="1" regions="2" loc="13" reads="2" p="test/flagsfix/wiringFlags.h" l="10">
<read p="test/flagsfix/feature.cpp" l="10"/>
<read p="test/flagsfix/sub/nested.cpp" l="5"/>
</gate>
<gate name="PROFILE_PMC_VERBOSE" kind="compile" default="0" dark="1" regions="2" loc="11" reads="2" p="src/infra/profilePmc.h" l="78">
<read p="src/infra/profilePmc.h" l="81"/>
<read p="src/infra/profilePmc.h" l="480"/>
</gate>
<gate name="ALIASFIX_ALL" kind="compile" default="0" dark="1" regions="0" loc="0" reads="2" p="test/flagsaliasfix/aliases.h" l="7">
<aliases n="2" regions="2" loc="8"/>
<read p="test/flagsaliasfix/aliases.h" l="11"/>
<read p="test/flagsaliasfix/aliases.h" l="15"/>
</gate>
<gate name="ALIASFIX_TURNS" kind="compile" default="0" dark="1" regions="1" loc="4" reads="1" p="test/flagsaliasfix/aliases.h" l="15">
<alias-of name="ALIASFIX_ALL"/>
<read p="test/flagsaliasfix/use.cpp" l="10"/>
</gate>
<gate name="ALIASFIX_WALLS" kind="compile" default="0" dark="1" regions="1" loc="4" reads="1" p="test/flagsaliasfix/aliases.h" l="11">
<alias-of name="ALIASFIX_ALL"/>
… [2974 more display lines; full output is 186320 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --flags --flip=RIPWIRE_ASAN`

*Blast radius of turning ONE gate on: live code, symbols, transitive reach, covering tests.*

**wall time: 5.46s**

`````
<!-- ripwire flip schema=ripwire.flip/v1: the blast radius of flipping one build gate: the regions and symbols it toggles. root=: p= relative to it. -->
<flip schema="ripwire.flip/v1" gate="RIPWIRE_ASAN" kind="cmake" default="unset" dark="1" runtime="0" p="CMakeLists.txt" l="14" family="1" regions="0" loc="0" branches="0" bindings="0" hosts="0" filescope="0" downstream="0" dependents="0" tests="0" untested="0" files="5333" root=".">
<parent name="OFF" siblings="9"/>
<member name="RIPWIRE_ASAN" via="self" regions="0" loc="0" branches="0"/>
<lights r="0" b="0">
</lights>
<hosts n="0">
</hosts>
<downstream n="0">
</downstream>
<tests n="0">
</tests>
<untested n="0">
</untested>
<build n="15" note="CMake read sites: a switch here can add whole translation units or link targets, which this verb does NOT follow">
<c p="CMakeLists.txt" l="14"/>
<c p="CMakeLists.txt" l="18"/>
<c p="CMakeLists.txt" l="24"/>
<c p="CMakeLists.txt" l="36"/>
<c p="CMakeLists.txt" l="38"/>
<c p="CMakeLists.txt" l="772"/>
<c p="CMakeLists.txt" l="829"/>
<c p="CMakeLists.txt" l="1143"/>
<c p="CMakeLists.txt" l="1148"/>
<c p="CMakeLists.txt" l="1184"/>
<c p="CMakeLists.txt" l="1197"/>
<c p="CMakeLists.txt" l="1202"/>
<c p="CMakeLists.txt" l="1241"/>
<c p="CMakeLists.txt" l="1304"/>
<c p="CMakeLists.txt" l="1306"/>
</build>
</flip>
`````

## `./build/ripwire . --flags --flip=RIPWIRE_ASA`

*Unknown-gate refusal (exit 1) with a did-you-mean from a real edit distance (one character off RIPWIRE_ASAN).*

**exit code: 1** — **wall time: 4.57s**

`````
(empty)
`````

stderr:

`````
ripwire: --flip: no gate named 'RIPWIRE_ASA' in . (did you mean 'RIPWIRE_ASAN', 'RIPWIRE_ASAN_BIN', 'RIPWIRE_ASAN_PROBE_SEC', 'RIPWIRE_ASAN_PROBE_WHY'?)
ripwire: run `ripwire . --flags` for the gate table
`````

## `./build/ripwire . --plan-lanes=3 --task="add a --since filter to the doc-drift verb and cover it with tests"`

*NEW VERB: pre-hoc lane plan — which of 3 parallel worktrees would COLLIDE, before a line is written. JSON on stdout.*

**wall time: 9.66s**

`````
{"v":1,"verb":"plan-lanes","at":"2d6423b14","root":".","task":"add a --since filter to the doc-drift verb and cover it with tests","source":"partition","requested":3,"lane_count":3,"claim_key":"path+scope+name","on_conflict":"producing-lane-rebases","corpus":{"files":5324,"symbols":53441,"edges":553 … [line truncated: 339 more bytes on this line]
"symbols":[{"p":"./src/docdrift.h","n":"DriftResult","scope":"DriftResult","l":287,"id":"./src/docdrift.h::DriftResult::DriftResult"},
{"p":"./src/docdrift.h","n":"computeDocDrift","scope":"docdrift","l":2423,"id":"./src/docdrift.h::docdrift::computeDocDrift"},
{"p":"./src/docdrift.h","n":"kDocDriftLegend","scope":"docdrift","l":2721,"id":"./src/docdrift.h::docdrift::kDocDriftLegend"},
{"p":"./src/docdrift.h","n":"writeDocDriftPage","scope":"docdrift","l":2891,"id":"./src/docdrift.h::docdrift::writeDocDriftPage"},
{"p":"./src/mcpverbs.h","n":"docDriftText","scope":"rw","l":691,"id":"./src/mcpverbs.h::rw::docDriftText"},
{"p":"./src/verbs_change.h","n":"runDocDrift","scope":"","l":1700,"id":null}]},"lanes":[{"id":"lane-0","task":"add a --since filter to the doc-drift verb and cover it with tests","claims":{"symbols":[{"p":"./src/gitmine.h","n":"gitWindowBoundarySha","scope":"rw","key":"18627516699d7062","id":"./src/ … [line truncated: 158 more bytes on this line]
{"p":"./src/docdrift.h","n":"writeGateability","scope":"docdrift","key":"42c456dfb55faee4","id":"./src/docdrift.h::docdrift::writeGateability","id_addressable":true,"id_collides_with":0,"l":2667,"ord":0,"overloads":1,"amb":2,"cx":6,"ccx":6,"churn":39,"tested":0},
{"p":"./src/serialize.h","n":"kForFileTailCodeFirstLegend","scope":"rw","key":"5289e55d3d76c1b9","id":"./src/serialize.h::rw::kForFileTailCodeFirstLegend","id_addressable":true,"id_collides_with":0,"l":1232,"ord":0,"overloads":1,"amb":0,"cx":0,"ccx":0,"churn":557,"tested":0},
{"p":"./src/docdrift.h","n":"recordWeakDisclosures","scope":"docdrift","key":"972779210e49c0cf","id":"./src/docdrift.h::docdrift::recordWeakDisclosures","id_addressable":true,"id_collides_with":0,"l":2412,"ord":0,"overloads":1,"amb":0,"cx":2,"ccx":1,"churn":39,"tested":0},
{"p":"./src/main.cpp","n":"scanReportVerbPrecedence","scope":"","key":"9ab981e987e8108e","id":null,"id_addressable":false,"id_collides_with":0,"l":3243,"ord":0,"overloads":1,"amb":0,"cx":8,"ccx":11,"churn":582,"tested":0},
{"p":"./src/gitmine.h","n":"resolveSinceScope","scope":"rw","key":"9caaa3dbeaa688d0","id":"./src/gitmine.h::rw::resolveSinceScope","id_addressable":true,"id_collides_with":0,"l":361,"ord":0,"overloads":1,"amb":0,"cx":7,"ccx":7,"churn":130,"tested":0},
{"p":"./src/pageview.h","n":"secondaryCutAttrs","scope":"rw","key":"a10ea8d3bdca1dfb","id":"./src/pageview.h::rw::secondaryCutAttrs","id_addressable":true,"id_collides_with":0,"l":430,"ord":0,"overloads":1,"amb":0,"cx":3,"ccx":2,"churn":31,"tested":0},
{"p":"./src/resolveworker.h","n":"narrowTo","scope":"ResolveWorker","key":"a2b6616063af3f42","id":"./src/resolveworker.h::ResolveWorker::narrowTo","id_addressable":true,"id_collides_with":0,"l":407,"ord":0,"overloads":1,"amb":0,"cx":5,"ccx":7,"churn":16,"tested":0},
{"p":"./src/ensemble.h","n":"kEnsembleChurnSince","scope":"ensemble","key":"a34fc78c05bf56a8","id":"./src/ensemble.h::ensemble::kEnsembleChurnSince","id_addressable":true,"id_collides_with":0,"l":121,"ord":0,"overloads":1,"amb":0,"cx":0,"ccx":0,"churn":26,"tested":0},
{"p":"./src/main.cpp","n":"emitNoteAddUnprovenDefs","scope":"","key":"a950332ccfce6b8d","id":null,"id_addressable":false,"id_collides_with":0,"l":750,"ord":0,"overloads":1,"amb":1,"cx":2,"ccx":1,"churn":582,"tested":0},
{"p":"./src/docdrift.h","n":"sortDocsByLiveDrift","scope":"docdrift","key":"d5de682411b9a9a9","id":"./src/docdrift.h::docdrift::sortDocsByLiveDrift","id_addressable":true,"id_collides_with":0,"l":2372,"ord":0,"overloads":1,"amb":0,"cx":2,"ccx":2,"churn":39,"tested":0},
{"p":"./src/mcpverbs.h","n":"unknownSubVerbRefusal","scope":"rw","key":"e336d39b0a6addea","id":"./src/mcpverbs.h::rw::unknownSubVerbRefusal","id_addressable":true,"id_collides_with":0,"l":6529,"ord":0,"overloads":1,"amb":0,"cx":3,"ccx":2,"churn":746,"tested":0}],
"files":[{"p":"./src/docdrift.h","symbols":3,"churn":39,"ccx":9,"hotspot_rank":56},
{"p":"./src/ensemble.h","symbols":1,"churn":26,"ccx":0,"hotspot_rank":146},
{"p":"./src/gitmine.h","symbols":2,"churn":130,"ccx":11,"hotspot_rank":22},
{"p":"./src/main.cpp","symbols":2,"churn":582,"ccx":12,"hotspot_rank":5},
{"p":"./src/mcpverbs.h","symbols":1,"churn":746,"ccx":2,"hotspot_rank":4},
{"p":"./src/pageview.h","symbols":1,"churn":31,"ccx":2,"hotspot_rank":196},
{"p":"./src/resolveworker.h","symbols":1,"churn":16,"ccx":7,"hotspot_rank":50},
{"p":"./src/serialize.h","symbols":1,"churn":557,"ccx":0,"hotspot_rank":3}]},"blast_radius":{"reaches":122,"files_total":24,"capped":false,"files":["./src/darkflags.h","./src/docdrift.h","./src/editcheck.h","./src/editplan.h","./src/editpreview.h","./src/flipimpact.h","./src/gitmine.h","./src/graph. … [line truncated: 373 more bytes on this line]
"tests_total":1,"tests_capped":false,"tests_granularity":"claimed-symbols","untested":118,"module_span":6,"notes":[],
"execution":{"policy":"codex-lane/v1","model":"gpt-5.6-sol","reasoning":"xhigh","rule":"wide-contract-work","basis":"structural-only","signals":{"claims":12,"files":8,"module_span":6,"max_ccx":11,"sum_ccx":43,"ambiguous_calls":4,"blast_reaches":122,"contract_touches":0,"conflicts":0,"untested":118," … [line truncated: 121 more bytes on this line]
{"id":"lane-1","task":"add a --since filter to the doc-drift verb and cover it with tests","claims":{"symbols":[{"p":"./src/taskroute.h","n":"classifyRoutesUncapped","scope":"rw::taskroute","key":"0c5e6053e914484d","id":"./src/taskroute.h::rw::taskroute::classifyRoutesUncapped","id_addressable":true … [line truncated: 101 more bytes on this line]
{"p":"./src/cli.h","n":"kViewFlags","scope":"rw","key":"2a2f2487082cc6d8","id":"./src/cli.h::rw::kViewFlags","id_addressable":true,"id_collides_with":0,"l":3825,"ord":0,"overloads":1,"amb":0,"cx":0,"ccx":0,"churn":795,"tested":0},
… [66 more display lines; full output is 21031 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --plan-lanes --brief=<scratch>/aux/lanes_brief.txt`

*NEW VERB, explicit form: one line per lane, lane boundaries are the ones you wrote (the defensible mode).*

**wall time: 10.21s**

Input file:

`````
add a --since filter to the doc-drift verb
add the CLI parse arm and help text for the new filter
write regression tests for the new filter
`````

`````
{"v":1,"verb":"plan-lanes","at":"2d6423b14","root":".","task":null,"source":"brief","requested":3,"lane_count":3,"claim_key":"path+scope+name","on_conflict":"producing-lane-rebases","corpus":{"files":5324,"symbols":53441,"edges":55370,"ambiguous":4731,"unresolved":22968},"carve":null,"core":{"files" … [line truncated: 4 more bytes on this line]
"symbols":[]},"lanes":[{"id":"lane-0","task":"add a --since filter to the doc-drift verb","claims":{"symbols":[{"p":"./src/docdrift.h","n":"recordUnchecked","scope":"docdrift","key":"12641dab14abc8fd","id":"./src/docdrift.h::docdrift::recordUnchecked","id_addressable":true,"id_collides_with":0,"l":2 … [line truncated: 72 more bytes on this line]
{"p":"./src/docdrift.h","n":"sortWeakGroupsByPath","scope":"docdrift","key":"1944ba506280ff80","id":"./src/docdrift.h::docdrift::sortWeakGroupsByPath","id_addressable":true,"id_collides_with":0,"l":2383,"ord":0,"overloads":1,"amb":0,"cx":1,"ccx":0,"churn":39,"tested":0},
{"p":"./src/mcpverbs.h","n":"docDriftText","scope":"rw","key":"1fa68e8d93c05a59","id":"./src/mcpverbs.h::rw::docDriftText","id_addressable":true,"id_collides_with":0,"l":691,"ord":0,"overloads":1,"amb":0,"cx":1,"ccx":0,"churn":746,"tested":0},
{"p":"./src/recall.h","n":"docFileMask","scope":"rw","key":"3149a219f599664c","id":"./src/recall.h::rw::docFileMask","id_addressable":true,"id_collides_with":0,"l":114,"ord":0,"overloads":1,"amb":0,"cx":4,"ccx":4,"churn":51,"tested":0},
{"p":"./src/docdrift.h","n":"writeDocDriftPage","scope":"docdrift","key":"380b7de5df1cfd73","id":"./src/docdrift.h::docdrift::writeDocDriftPage","id_addressable":true,"id_collides_with":0,"l":2891,"ord":0,"overloads":1,"amb":10,"cx":14,"ccx":15,"churn":39,"tested":0},
{"p":"./src/docdrift.h","n":"computeDocDrift","scope":"docdrift","key":"3b19cc3d8996c3b2","id":"./src/docdrift.h::docdrift::computeDocDrift","id_addressable":true,"id_collides_with":0,"l":2423,"ord":0,"overloads":1,"amb":1,"cx":26,"ccx":38,"churn":39,"tested":0},
{"p":"./src/docdrift.h","n":"DriftResult","scope":"DriftResult","key":"422ab39546b6e0bd","id":"./src/docdrift.h::DriftResult::DriftResult","id_addressable":true,"id_collides_with":0,"l":287,"ord":0,"overloads":1,"amb":0,"cx":0,"ccx":0,"churn":39,"tested":0},
{"p":"./src/docdrift.h","n":"writeGateability","scope":"docdrift","key":"42c456dfb55faee4","id":"./src/docdrift.h::docdrift::writeGateability","id_addressable":true,"id_collides_with":0,"l":2667,"ord":0,"overloads":1,"amb":2,"cx":6,"ccx":6,"churn":39,"tested":0},
{"p":"./src/verbs_change.h","n":"runDocDrift","scope":"","key":"904831e5c0f66b39","id":null,"id_addressable":false,"id_collides_with":0,"l":1700,"ord":0,"overloads":1,"amb":1,"cx":5,"ccx":4,"churn":97,"tested":0},
{"p":"./src/ensemble.h","n":"kEnsembleChurnSince","scope":"ensemble","key":"a34fc78c05bf56a8","id":"./src/ensemble.h::ensemble::kEnsembleChurnSince","id_addressable":true,"id_collides_with":0,"l":121,"ord":0,"overloads":1,"amb":0,"cx":0,"ccx":0,"churn":26,"tested":0},
{"p":"./src/mcpverbs.h","n":"unknownSubVerbRefusal","scope":"rw","key":"e336d39b0a6addea","id":"./src/mcpverbs.h::rw::unknownSubVerbRefusal","id_addressable":true,"id_collides_with":0,"l":6529,"ord":0,"overloads":1,"amb":0,"cx":3,"ccx":2,"churn":746,"tested":0},
{"p":"./src/docdrift.h","n":"kDocDriftLegend","scope":"docdrift","key":"ff2ba74637bbbebf","id":"./src/docdrift.h::docdrift::kDocDriftLegend","id_addressable":true,"id_collides_with":0,"l":2721,"ord":0,"overloads":1,"amb":0,"cx":0,"ccx":0,"churn":39,"tested":0}],
"files":[{"p":"./src/docdrift.h","symbols":7,"churn":39,"ccx":60,"hotspot_rank":56},
{"p":"./src/ensemble.h","symbols":1,"churn":26,"ccx":0,"hotspot_rank":146},
{"p":"./src/mcpverbs.h","symbols":2,"churn":746,"ccx":2,"hotspot_rank":4},
{"p":"./src/recall.h","symbols":1,"churn":51,"ccx":4,"hotspot_rank":51},
{"p":"./src/verbs_change.h","symbols":1,"churn":97,"ccx":4,"hotspot_rank":41}],
"symbols_total":4772,"symbols_capped":true},"blast_radius":{"reaches":35,"files_total":9,"capped":false,"files":["./src/docdrift.h","./src/fordocbody.h","./src/main.cpp","./src/mcp.h","./src/mcpserver.h","./src/mcpverbs.h","./src/recall.h","./src/verbs_for.h","./src/verbs_forroute.h"]},"tests_to_run … [line truncated: 5 more bytes on this line]
"tests_total":0,"tests_capped":false,"tests_granularity":"claimed-symbols","untested":35,"module_span":6,"notes":[],
"execution":{"policy":"codex-lane/v1","model":"gpt-5.6-sol","reasoning":"xhigh","rule":"wide-contract-work","basis":"structural-only","signals":{"claims":12,"files":5,"module_span":6,"max_ccx":38,"sum_ccx":70,"ambiguous_calls":14,"blast_reaches":35,"contract_touches":1,"conflicts":0,"untested":35,"t … [line truncated: 139 more bytes on this line]
{"id":"lane-1","task":"add the CLI parse arm and help text for the new filter","claims":{"symbols":[{"p":"./scripts/optremarks.py","n":"main","scope":"","key":"01b3b880f77d1512","id":null,"id_addressable":false,"id_collides_with":205,"l":300,"ord":0,"overloads":1,"amb":0,"cx":39,"ccx":31,"churn":27, … [line truncated: 12 more bytes on this line]
{"p":"./scripts/merge_resolve.py","n":"main","scope":"","key":"0618162fab697309","id":null,"id_addressable":false,"id_collides_with":205,"l":208,"ord":0,"overloads":1,"amb":0,"cx":22,"ccx":34,"churn":4,"tested":0},
{"p":"./src/cli.h","n":"HelpLine","scope":"rw","key":"1489844dbc310b82","id":"./src/cli.h::rw::HelpLine","id_addressable":true,"id_collides_with":0,"l":3443,"ord":0,"overloads":1,"amb":0,"cx":0,"ccx":0,"churn":795,"tested":0},
{"p":"./src/cli.h","n":"HelpFilter","scope":"HelpFilter","key":"3103a5e8bfc33d38","id":"./src/cli.h::HelpFilter::HelpFilter","id_addressable":true,"id_collides_with":0,"l":3522,"ord":0,"overloads":1,"amb":0,"cx":0,"ccx":0,"churn":795,"tested":0},
{"p":"./docs/docs_commands_build.py","n":"main","scope":"","key":"4015853681ded3bc","id":null,"id_addressable":false,"id_collides_with":205,"l":900,"ord":0,"overloads":1,"amb":0,"cx":25,"ccx":28,"churn":19,"tested":0},
{"p":"./src/mcprefusal.h","n":"kMcpValueFields","scope":"rw::mcprefuse","key":"4a7106e488a2aa80","id":"./src/mcprefusal.h::rw::mcprefuse::kMcpValueFields","id_addressable":true,"id_collides_with":0,"l":304,"ord":0,"overloads":1,"amb":0,"cx":0,"ccx":0,"churn":53,"tested":0},
{"p":"./src/cli.h","n":"serveHelpSelector","scope":"rw","key":"4b247ee064fc4e94","id":"./src/cli.h::rw::serveHelpSelector","id_addressable":true,"id_collides_with":0,"l":3587,"ord":0,"overloads":1,"amb":1,"cx":4,"ccx":3,"churn":795,"tested":0},
{"p":"./src/query.h","n":"tryParsePredicateOnAll","scope":"query","key":"786acc4dbfec612b","id":"./src/query.h::query::tryParsePredicateOnAll","id_addressable":false,"id_collides_with":1,"l":115,"ord":0,"overloads":2,"amb":0,"cx":1,"ccx":0,"churn":24,"tested":0},
{"p":"./src/cli.h","n":"printUsageTier","scope":"rw","key":"82b7af67acdca479","id":"./src/cli.h::rw::printUsageTier","id_addressable":true,"id_collides_with":0,"l":3573,"ord":0,"overloads":1,"amb":0,"cx":2,"ccx":1,"churn":795,"tested":0},
… [58 more display lines; full output is 18734 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --plan-lanes=99 --task=x`

*Out-of-range refusal shape for the lane count.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --plan-lanes=99 is out of range — N must be 2..16 (1 is not a fan-out)
`````

## `./build/ripwire . --dump-graph --role=import`

*NEW VERB (#477): the whole file/import graph as ONE uncapped, versioned JSON document for a tool consumer. totals are totals; omitted counts what this graph leaves out by design; languages says per language whether its edges are a total (unmeasured is not zero). JSON on stdout.*

**wall time: 2.91s**

`````
{"schemaVersion":1,"schema":"ripwire.graph/v1","role":"import","at":"2d6423b14","nodes":[{"id":0,"path":".coderabbit.yaml","lang":"yaml"},
{"id":1,"path":".codex-plugin/plugin.json","lang":"json"},
{"id":2,"path":".github/binoverride-weights.json","lang":"json"},
{"id":3,"path":".github/pargates-shard-weights.json","lang":"json"},
{"id":4,"path":".github/workflows/ci.yml","lang":"yaml"},
{"id":5,"path":".github/workflows/nightly.yml","lang":"yaml"},
{"id":6,"path":".github/workflows/release.yml","lang":"yaml"},
{"id":7,"path":".github/workflows/windows-package.yml","lang":"yaml"},
{"id":8,"path":".mcp.json","lang":"json"},
{"id":9,"path":"AGENTS.md","lang":"md"},
{"id":10,"path":"CHANGELOG.md","lang":"md"},
{"id":11,"path":"CLAUDE.md","lang":"md"},
{"id":12,"path":"CODE_OF_CONDUCT.md","lang":"md"},
{"id":13,"path":"CONTRIBUTING.md","lang":"md"},
{"id":14,"path":"INSTALL.md","lang":"md"},
{"id":15,"path":"README.md","lang":"md"},
{"id":16,"path":"SECURITY.md","lang":"md"},
{"id":17,"path":"THIRD_PARTY.md","lang":"md"},
{"id":18,"path":"bench/ANSWERQUALITY.md","lang":"md"},
{"id":19,"path":"bench/BENCHMARK.md","lang":"md"},
{"id":20,"path":"bench/FILEGRAPH.md","lang":"md"},
{"id":21,"path":"bench/PROFILE.md","lang":"md"},
{"id":22,"path":"bench/SVECTORAB.md","lang":"md"},
{"id":23,"path":"bench/agentloop/PREREG-stage2.md","lang":"md"},
{"id":24,"path":"bench/agentloop/README.md","lang":"md"},
{"id":25,"path":"bench/agentloop/analyze.py","lang":"py"},
{"id":26,"path":"bench/agentloop/backfill_claude_transcripts.py","lang":"py"},
{"id":27,"path":"bench/agentloop/cost_accounting.py","lang":"py"},
{"id":28,"path":"bench/agentloop/editsuite/fixture/geometry.cpp","lang":"cpp"},
{"id":29,"path":"bench/agentloop/editsuite/fixture/geometry.h","lang":"cpp"},
… [9305 more display lines; full output is 508792 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --dump-graph --role=call`

*Slice-1 refusal shape: call edges are a later slice, so --role=call exits 1 with one stderr line rather than an import-only answer.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --dump-graph --role=call is not served yet: slice 1 dumps import edges only (--role=import, the default)
`````

## `./build/ripwire . --layout=Symbol`

*CPU/GPU contract view of one struct: computed offsets/sizes/padding + mirror check.*

**wall time: 2.40s**

`````
<!-- ripwire layout schema=ripwire.layout/v1: struct field layout vs cache lines: offsets, padding, hot/cold split candidates. root=: p= relative to it. sym=: the aggregate name asked for. found=1: a C-family struct/class/union body was located for sym=. defs=N: same-name aggregate defs found; a more element counts any not shown. mirror=: single|match|mismatch (byte drift, exits nonzero)|stub|spelling, over same-name defs. asserts=N: static_assert tripwires in indexed files that mention sym=. conflicts=N: asserts contradicting the computed size (agree=0 rows); nonzero exits nonzero. scanned=N: indexed C-family files read for asserts. agg=: struct, class or union. fields=N: member rows listed. modeled=0: size/align/tail pad not computed; off= only up to the first unknown. ty=: the field type as written, before macro expansion (as= gives the expansion). sz=N: field bytes incl. array extent (LP64 model); sized=0 instead when unknown. al=N: field alignment in bytes (LP64 model). off=N: computed byte offset; absent after an earlier field of unknown size. bits=N bit=B: a bitfield N bits wide from bit B of its 1-byte unit at off=. std_abi=: the C++ standard library (libc++|libstdc++) whose std:: member sizes were used: the one this binary was built against. def size=/align=/tail_pad=: computed bytes, alignment, trailing padding (modeled=1 only). -->
<layout schema="ripwire.layout/v1" sym="Symbol" found="1" defs="1" mirror="single" asserts="3" conflicts="0" scanned="1305" std_abi="libc++" root=".">
<def p="src/model.h" l="919" agg="struct" modeled="1" fields="31" size="112" align="8" tail_pad="0">
<f n="id" ty="NodeId" as="std::uint32_t" sz="4" al="4" off="0"/>
<f n="kind" ty="SymKind" as="std::uint8_t" sz="1" al="1" off="4"/>
<f n="lang" ty="Lang" as="std::uint8_t" sz="1" al="1" off="5"/>
<f n="ppAlt" ty="std::uint16_t" sz="2" al="2" off="6"/>
<f n="fileId" ty="std::uint32_t" sz="4" al="4" off="8"/>
<f n="line" ty="std::uint32_t" sz="4" al="4" off="12"/>
<f n="sigStartByte" ty="std::uint32_t" sz="4" al="4" off="16"/>
<f n="sigEndByte" ty="std::uint32_t" sz="4" al="4" off="20"/>
<f n="endByte" ty="std::uint32_t" sz="4" al="4" off="24"/>
<f n="cx" ty="std::uint32_t" sz="4" al="4" off="28"/>
<f n="ccx" ty="std::uint32_t" sz="4" al="4" off="32"/>
<f n="loc" ty="std::uint32_t" sz="4" al="4" off="36"/>
<f n="locals" ty="std::uint16_t" sz="2" al="2" off="40"/>
<f n="steer" ty="std::uint8_t" sz="1" al="1" off="42"/>
<f n="dispatchShare" ty="std::uint8_t" sz="1" al="1" off="43"/>
<f n="humps" ty="std::uint16_t" sz="2" al="2" off="44"/>
<f n="deepLoc" ty="std::uint16_t" sz="2" al="2" off="46"/>
<f n="ev" ty="std::uint16_t" sz="2" al="2" off="48"/>
<f n="evWhy" ty="std::array&lt;std::uint8_t, kEvWhyTagCount&gt;" sz="8" al="1" off="50"/>
<f n="params" ty="std::uint16_t" sz="2" al="2" off="58"/>
<f n="maxNest" ty="std::uint8_t" sz="1" al="1" off="60"/>
<f n="arityExact" ty="std::uint8_t" sz="1" al="1" off="61"/>
<f n="testScope" ty="std::uint8_t" bits="1" bit="0" sz="1" al="1" off="62"/>
<f n="internalLinkage" ty="std::uint8_t" bits="1" bit="1" sz="1" al="1" off="62"/>
<f n="scopeRootsStd" ty="std::uint8_t" bits="1" bit="2" sz="1" al="1" off="62"/>
<f n="fnLocal" ty="std::uint8_t" bits="1" bit="3" sz="1" al="1" off="62"/>
<f n="paramsMin" ty="std::uint8_t" bits="4" bit="4" sz="1" al="1" off="62"/>
<f n="extentSuspect" ty="std::uint8_t" bits="4" bit="0" sz="1" al="1" off="63"/>
<f n="rankFlags" ty="std::uint8_t" bits="4" bit="4" sz="1" al="1" off="63"/>
<f n="name" ty="std::string" sz="24" al="8" off="64"/>
<f n="scope" ty="std::string" sz="24" al="8" off="88"/>
</def>
<assert p="src/model.h" l="1143" kind="mention" t="static_assert( sizeof( Symbol ) == 64 + 2 * sizeof( std::string ), &quot;Symbol size changed — verify the new field uses the smallest type + is grouped (SoA); see model.h&quot; )"/>
<assert p="src/renamemine.h" l="617" kind="mention" t="static_assert( kRuleCount &lt;= std::numeric_limits&lt;decltype( firedRuleMask( std::declval&lt;const Symbol&amp;&gt;(), std::string_view() ) )&gt;::digits, &quot;firedRuleMask holds one bit per naming rule — widen it before kRuleCount outgro" … [line truncated: 2 more bytes on this line]
<assert p="src/warmsnap_model.h" l="35" kind="mention" t="static_assert( sizeof( IngestResult ) == 1272 &amp;&amp; sizeof( Symbol ) == 112 &amp;&amp; sizeof( Reference ) == 64 &amp;&amp; sizeof( Binding ) == 36 &amp;&amp; sizeof( RefColdText ) == 20, &quot;the model changed shape: store and load the … [line truncated: 18 more bytes on this line]
</layout>
`````

## `./build/ripwire . --layout=Lang`

*The honest refusal (exit 1): Lang is an `enum class`, not a struct — no offsets are fabricated.*

**exit code: 1** — **wall time: 2.67s**

`````
(empty)
`````

stderr:

`````
ripwire: --layout: 'Lang' is an enum, --layout models structs (a scoped/unscoped enum's underlying type is not a byte layout)
`````

## `./build/ripwire . --doc-drift`

*Which of this repo's doc claims are now false. CHANGED: row attribute at= renamed to tgt= (at= is now only the root sha stamp).*

**wall time: 4.71s**

`````
<!-- ripwire doc-drift schema=ripwire.doc-drift/v1: markdown anchors that no longer hold: <doc p=> of <a k= l= c= why= ref= want= got= tgt=>; unchecked/dated rows disclose the rest. failed_capped=/weak_capped=: 1 = cut. at=: commit+dirty+shallow. next=: the one pasteable follow-up. docs=N: markdown docs scanned for anchors; docs minus clean = the doc rows. clean=N: docs with no failed anchor (drift and dated 0); not proof every anchor was checked. checked=N: anchors verified against the index; checked + unchecked = anchors. prose=N: value anchors dropped as prose (name not in code); subtracted from anchors=, never checked. corpus=N: files the anchors were checked against (index + config/build exts); 0 = no anchor shape, no scan. drift=/dated=: anchors that no longer hold / anchors skipped as dated (unverifiable by date). unchecked=N: anchors not proved (the unchecked rows give each reason); checked + unchecked = anchors. doc shown_failed=/failed_total=: a rows printed / all failed anchors (drift+dated); cut at 12, detail=1 lifts. a kind=/rec=: dated-record, an author-dated failed anchor in dated= / its evidence: line|block|title|stamp. a sym=: the symbol the doc names on that file:line; line-moved = that symbol no longer spans the line. more weak=N: w rows of this group withheld; shown_weak + N = its n=; detail=1 lists all. shown_weak=N: w rows printed of n= (cut at 12 a doc, weak_capped=1); detail=1 lists all. w resolves-to=: the indexed symbol spanning that line; not proof it is the one the doc meant. unchecked r=/note=: why n= anchors were not proved, and what was still checked for them. dated r=/note=: the dating mark that moved n= failed anchors into dated= instead of drift=. -->
<doc-drift schema="ripwire.doc-drift/v1" docs="415" clean="385" anchors="9097" checked="4301" unchecked="4796" drift="111" dated="146" prose="26" corpus="5491" at="2d6423b14" next="--doc-drift --detail=1">
<doc p="CHANGELOG.md" anchors="2671" checked="1067" drift="28" dated="22" shown_failed="12" failed_capped="1" failed_total="50">
<a k="const" l="33" c="1016" why="const-value" kind="dated-record" rec="block" ref="RIPWIRE_EXPLORATORY_CAP=12000" want="12000" got="0" tgt="test/readhintcheck.sh:216"/>
<a k="symbol" l="281" c="142" why="undefined" kind="dated-record" rec="block" ref="std::ranges::find_last_if"/>
<a k="file-line" l="988" c="84" why="line-moved" ref="src/backhops.h:841" sym="putsIn" got="forwardHops" tgt="src/backhops.h:444"/>
<a k="file-line" l="1159" c="24" why="missing-file" kind="dated-record" rec="block" ref="spec.md:59"/>
<a k="symbol" l="1241" c="554" why="undefined" ref="findNoCase"/>
<a k="symbol" l="1241" c="786" why="undefined" ref="findNoCase"/>
<a k="symbol" l="1372" c="166" why="undefined" ref="SelectionDAG"/>
<a k="const" l="1416" c="348" why="const-value" ref="kGitWalkMaxSeconds = 20" want="20" got="90" tgt="src/gitmine.h:1014"/>
<a k="symbol" l="1416" c="626" why="undefined" ref="gitWalkBudgetValue"/>
<a k="file-line" l="1476" c="98" why="missing-file" ref="copy.cpp:2"/>
<a k="const" l="1542" c="617" why="const-value" ref="RIPWIRE_EXPLORATORY_CAP=12000" want="12000" got="0" tgt="test/readhintcheck.sh:216"/>
<a k="file-line" l="1907" c="569" why="missing-file" kind="dated-record" rec="block" ref="proc.c:129" sym="kParserVer"/>
<more drift="38"/>
</doc>
<doc p="docs/research/answer-completeness.md" anchors="187" checked="84" drift="15" dated="0" shown_failed="12" failed_capped="1" failed_total="15">
<a k="file-line" l="341" c="25" why="line-moved" ref="src/pageview.h:292" sym="pageDisclosure" got="(file scope)" tgt="src/pageview.h:381"/>
<a k="file-line" l="349" c="99" why="line-moved" ref="src/serialize.h:4169" sym="kForLensDefaultTopN" got="rowResolverGuessAttrs" tgt="src/serialize.h:1125"/>
<a k="file-line" l="353" c="89" why="line-moved" ref="src/serialize.h:4435" sym="kForPayloadBudgetBytes" got="writeSymbolMapStub" tgt="src/serialize.h:1014"/>
<a k="file-line" l="356" c="42" why="line-moved" ref="src/serialize.h:1010" sym="kForFileTailShownCap" got="(file scope)" tgt="src/serialize.h:1202"/>
<a k="file-line" l="358" c="89" why="line-moved" ref="src/serialize.h:5481" sym="kForAnchorBodyBudgetBytes" got="mayCarryEndLine" tgt="src/serialize.h:1178"/>
<a k="file-line" l="360" c="88" why="line-moved" ref="src/serialize.h:5800" sym="kForCompactSurfaceBudgetBytes" got="headRoundRobinOrder" tgt="src/serialize.h:1297"/>
<a k="file-line" l="366" c="43" why="line-moved" ref="src/serialize.h:6534" sym="kWithGraphNodeCap" got="sigsOpenTag" tgt="src/serialize.h:10423"/>
<a k="file-line" l="367" c="51" why="line-moved" ref="src/forpage.h:287" sym="kForPageRowsDefault" got="forCandidatePageDoc" tgt="src/forpage.h:77"/>
<a k="file-line" l="380" c="44" why="line-moved" ref="src/serialize.h:2460" sym="kFillOrderThreshold" got="writeRecentRows" tgt="src/serialize.h:1669"/>
<a k="file-line" l="399" c="48" why="line-moved" ref="src/serialize.h:5317" sym="kMaxExpandSibs" got="SigRowFacts" tgt="src/serialize.h:8330"/>
<a k="file-line" l="400" c="50" why="line-moved" ref="src/serialize.h:5342" sym="kMaxExpandIncludes" got="(file scope)" tgt="src/serialize.h:8339"/>
<a k="file-line" l="403" c="62" why="line-moved" ref="src/search.h:1386" sym="kGrepCollectionBudget" got="GrepCollection" tgt="src/search.h:1338"/>
… [259 more display lines; full output is 26086 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --doc-drift --gateability`

*The finishable to-do list: docs whose LIVE failing anchors a date-stamp would reclassify.*

**wall time: 3.78s**

`````
<!-- ripwire doc-drift schema=ripwire.doc-drift/v1: markdown anchors that no longer hold: <doc p=> of <a k= l= c= why= ref= want= got= tgt=>; unchecked/dated rows disclose the rest. failed_capped=/weak_capped=: 1 = cut. at=: commit+dirty+shallow. next=: the one pasteable follow-up. docs=N: markdown docs scanned for anchors; docs minus clean = the doc rows. clean=N: docs with no failed anchor (drift and dated 0); not proof every anchor was checked. checked=N: anchors verified against the index; checked + unchecked = anchors. prose=N: value anchors dropped as prose (name not in code); subtracted from anchors=, never checked. corpus=N: files the anchors were checked against (index + config/build exts); 0 = no anchor shape, no scan. drift=/dated=: anchors that no longer hold / anchors skipped as dated (unverifiable by date). unchecked=N: anchors not proved (the unchecked rows give each reason); checked + unchecked = anchors. doc shown_failed=/failed_total=: a rows printed / all failed anchors (drift+dated); cut at 12, detail=1 lifts. a kind=/rec=: dated-record, an author-dated failed anchor in dated= / its evidence: line|block|title|stamp. a sym=: the symbol the doc names on that file:line; line-moved = that symbol no longer spans the line. more weak=N: w rows of this group withheld; shown_weak + N = its n=; detail=1 lists all. shown_weak=N: w rows printed of n= (cut at 12 a doc, weak_capped=1); detail=1 lists all. w resolves-to=: the indexed symbol spanning that line; not proof it is the one the doc meant. unchecked r=/note=: why n= anchors were not proved, and what was still checked for them. dated r=/note=: the dating mark that moved n= failed anchors into dated= instead of drift=. -->
<doc-drift schema="ripwire.doc-drift/v1" docs="415" clean="385" anchors="9097" checked="4301" unchecked="4796" drift="111" dated="146" prose="26" corpus="5491" at="2d6423b14" next="--doc-drift --detail=1">
<doc p="CHANGELOG.md" anchors="2671" checked="1067" drift="28" dated="22" shown_failed="12" failed_capped="1" failed_total="50">
<a k="const" l="33" c="1016" why="const-value" kind="dated-record" rec="block" ref="RIPWIRE_EXPLORATORY_CAP=12000" want="12000" got="0" tgt="test/readhintcheck.sh:216"/>
<a k="symbol" l="281" c="142" why="undefined" kind="dated-record" rec="block" ref="std::ranges::find_last_if"/>
<a k="file-line" l="988" c="84" why="line-moved" ref="src/backhops.h:841" sym="putsIn" got="forwardHops" tgt="src/backhops.h:444"/>
<a k="file-line" l="1159" c="24" why="missing-file" kind="dated-record" rec="block" ref="spec.md:59"/>
<a k="symbol" l="1241" c="554" why="undefined" ref="findNoCase"/>
<a k="symbol" l="1241" c="786" why="undefined" ref="findNoCase"/>
<a k="symbol" l="1372" c="166" why="undefined" ref="SelectionDAG"/>
<a k="const" l="1416" c="348" why="const-value" ref="kGitWalkMaxSeconds = 20" want="20" got="90" tgt="src/gitmine.h:1014"/>
<a k="symbol" l="1416" c="626" why="undefined" ref="gitWalkBudgetValue"/>
<a k="file-line" l="1476" c="98" why="missing-file" ref="copy.cpp:2"/>
<a k="const" l="1542" c="617" why="const-value" ref="RIPWIRE_EXPLORATORY_CAP=12000" want="12000" got="0" tgt="test/readhintcheck.sh:216"/>
<a k="file-line" l="1907" c="569" why="missing-file" kind="dated-record" rec="block" ref="proc.c:129" sym="kParserVer"/>
<more drift="38"/>
</doc>
<doc p="docs/research/answer-completeness.md" anchors="187" checked="84" drift="15" dated="0" shown_failed="12" failed_capped="1" failed_total="15">
<a k="file-line" l="341" c="25" why="line-moved" ref="src/pageview.h:292" sym="pageDisclosure" got="(file scope)" tgt="src/pageview.h:381"/>
<a k="file-line" l="349" c="99" why="line-moved" ref="src/serialize.h:4169" sym="kForLensDefaultTopN" got="rowResolverGuessAttrs" tgt="src/serialize.h:1125"/>
<a k="file-line" l="353" c="89" why="line-moved" ref="src/serialize.h:4435" sym="kForPayloadBudgetBytes" got="writeSymbolMapStub" tgt="src/serialize.h:1014"/>
<a k="file-line" l="356" c="42" why="line-moved" ref="src/serialize.h:1010" sym="kForFileTailShownCap" got="(file scope)" tgt="src/serialize.h:1202"/>
<a k="file-line" l="358" c="89" why="line-moved" ref="src/serialize.h:5481" sym="kForAnchorBodyBudgetBytes" got="mayCarryEndLine" tgt="src/serialize.h:1178"/>
<a k="file-line" l="360" c="88" why="line-moved" ref="src/serialize.h:5800" sym="kForCompactSurfaceBudgetBytes" got="headRoundRobinOrder" tgt="src/serialize.h:1297"/>
<a k="file-line" l="366" c="43" why="line-moved" ref="src/serialize.h:6534" sym="kWithGraphNodeCap" got="sigsOpenTag" tgt="src/serialize.h:10423"/>
<a k="file-line" l="367" c="51" why="line-moved" ref="src/forpage.h:287" sym="kForPageRowsDefault" got="forCandidatePageDoc" tgt="src/forpage.h:77"/>
<a k="file-line" l="380" c="44" why="line-moved" ref="src/serialize.h:2460" sym="kFillOrderThreshold" got="writeRecentRows" tgt="src/serialize.h:1669"/>
<a k="file-line" l="399" c="48" why="line-moved" ref="src/serialize.h:5317" sym="kMaxExpandSibs" got="SigRowFacts" tgt="src/serialize.h:8330"/>
<a k="file-line" l="400" c="50" why="line-moved" ref="src/serialize.h:5342" sym="kMaxExpandIncludes" got="(file scope)" tgt="src/serialize.h:8339"/>
<a k="file-line" l="403" c="62" why="line-moved" ref="src/search.h:1386" sym="kGrepCollectionBudget" got="GrepCollection" tgt="src/search.h:1338"/>
… [286 more display lines; full output is 27337 bytes on 1 raw line(s)]
`````

Tail of the same output — the `<gateability>` section:

`````
<gateability docs="25" projected_drift="0">
<fix p="CHANGELOG.md" live="28"/>
<fix p="docs/research/answer-completeness.md" live="15"/>
<fix p="docs/COMMANDS.md" live="10"/>
<fix p="CONTRIBUTING.md" live="8"/>
<fix p="test/docdriftfix/NOTES.md" live="7"/>
<fix p="THIRD_PARTY.md" live="6"/>
<fix p="prompts/help-wanted/graph-unit-tests.md" live="5"/>
<fix p="docs/LSP.md" live="4"/>
<fix p="docs/QUALITY_PANEL.md" live="4"/>
<fix p="prompts/help-wanted/kotlin-scope-functions.md" live="4"/>
<fix p="docs/LINEAGE.md" live="2"/>
<fix p="prompts/help-wanted/kotlin-expect-actual.md" live="2"/>
<fix p="prompts/help-wanted/uses-qualified-selector.md" live="2"/>
<fix p="test/docdriftfix/live_notes.md" live="2"/>
<fix p="test/gateabilityfix/UNDATED.md" live="2"/>
<fix p="README.md" live="1"/>
<fix p="bench/nestcal/r1-2026-08-07/REPORT.md" live="1"/>
<fix p="docs/EVALS.md" live="1"/>
<fix p="docs/OPTREMARKS.md" live="1"/>
<fix p="prompts/help-wanted/nesting-refusals-visible.md" live="1"/>
<fix p="prompts/help-wanted/ts-literal-receivers.md" live="1"/>
<fix p="skills/ripwire-fresh-eyes/owners.md" live="1"/>
<fix p="skills/ripwire-mcp/read-verbs.md" live="1"/>
<fix p="test/docdriftfix/record_line.md" live="1"/>
`````

## `./build/ripwire . --doc-drift --with-history`

*Same report, with git history splitting stale mentions into deleted-by-commit vs never-existed.*

**wall time: 3.09s**

`````
<!-- ripwire doc-drift schema=ripwire.doc-drift/v1: markdown anchors that no longer hold: <doc p=> of <a k= l= c= why= ref= want= got= tgt=>; unchecked/dated rows disclose the rest. failed_capped=/weak_capped=: 1 = cut. at=: commit+dirty+shallow. next=: the one pasteable follow-up. docs=N: markdown docs scanned for anchors; docs minus clean = the doc rows. clean=N: docs with no failed anchor (drift and dated 0); not proof every anchor was checked. checked=N: anchors verified against the index; checked + unchecked = anchors. prose=N: value anchors dropped as prose (name not in code); subtracted from anchors=, never checked. corpus=N: files the anchors were checked against (index + config/build exts); 0 = no anchor shape, no scan. drift=/dated=: anchors that no longer hold / anchors skipped as dated (unverifiable by date). unchecked=N: anchors not proved (the unchecked rows give each reason); checked + unchecked = anchors. doc shown_failed=/failed_total=: a rows printed / all failed anchors (drift+dated); cut at 12, detail=1 lifts. a kind=/rec=: dated-record, an author-dated failed anchor in dated= / its evidence: line|block|title|stamp. a sym=: the symbol the doc names on that file:line; line-moved = that symbol no longer spans the line. more weak=N: w rows of this group withheld; shown_weak + N = its n=; detail=1 lists all. shown_weak=N: w rows printed of n= (cut at 12 a doc, weak_capped=1); detail=1 lists all. w resolves-to=: the indexed symbol spanning that line; not proof it is the one the doc meant. unchecked r=/note=: why n= anchors were not proved, and what was still checked for them. dated r=/note=: the dating mark that moved n= failed anchors into dated= instead of drift=. -->
<doc-drift schema="ripwire.doc-drift/v1" docs="415" clean="390" anchors="9097" checked="4281" unchecked="4816" drift="100" dated="137" prose="26" corpus="5491" at="2d6423b14" next="--doc-drift --detail=1">
<history probed="1" head="2d6423b14" commits="8822" removed-names="66724"/>
<doc p="CHANGELOG.md" anchors="2671" checked="1065" drift="27" dated="21" shown_failed="12" failed_capped="1" failed_total="48">
<a k="const" l="33" c="1016" why="const-value" kind="dated-record" rec="block" ref="RIPWIRE_EXPLORATORY_CAP=12000" want="12000" got="0" tgt="test/readhintcheck.sh:216"/>
<a k="symbol" l="281" c="142" why="deleted" kind="dated-record" rec="block" ref="std::ranges::find_last_if" got="removed in a1e62109c (2026-11-29)" tgt="src/forfilesyms.h"/>
<a k="file-line" l="988" c="84" why="line-moved" ref="src/backhops.h:841" sym="putsIn" got="forwardHops" tgt="src/backhops.h:444"/>
<a k="file-line" l="1159" c="24" why="missing-file" kind="dated-record" rec="block" ref="spec.md:59"/>
<a k="symbol" l="1241" c="554" why="deleted" ref="findNoCase" got="removed in ec4c5911e (2026-11-27)" tgt="src/docdrift.h"/>
<a k="symbol" l="1241" c="786" why="deleted" ref="findNoCase" got="removed in ec4c5911e (2026-11-27)" tgt="src/docdrift.h"/>
<a k="symbol" l="1372" c="166" why="deleted" ref="SelectionDAG" got="removed in f323dfb61 (2026-12-08)" tgt="docs/captures/COMMANDS_showcase_2026-12-04.md"/>
<a k="const" l="1416" c="348" why="const-value" ref="kGitWalkMaxSeconds = 20" want="20" got="90" tgt="src/gitmine.h:1014"/>
<a k="symbol" l="1416" c="626" why="deleted" ref="gitWalkBudgetValue" got="removed in f35000688 (2026-11-30)" tgt="scripts/ci-xplat-outputs.sh"/>
<a k="file-line" l="1476" c="98" why="missing-file" ref="copy.cpp:2"/>
<a k="const" l="1542" c="617" why="const-value" ref="RIPWIRE_EXPLORATORY_CAP=12000" want="12000" got="0" tgt="test/readhintcheck.sh:216"/>
<a k="file-line" l="1907" c="569" why="missing-file" kind="dated-record" rec="block" ref="proc.c:129" sym="kParserVer"/>
<more drift="36"/>
</doc>
<doc p="docs/research/answer-completeness.md" anchors="187" checked="84" drift="15" dated="0" shown_failed="12" failed_capped="1" failed_total="15">
<a k="file-line" l="341" c="25" why="line-moved" ref="src/pageview.h:292" sym="pageDisclosure" got="(file scope)" tgt="src/pageview.h:381"/>
<a k="file-line" l="349" c="99" why="line-moved" ref="src/serialize.h:4169" sym="kForLensDefaultTopN" got="rowResolverGuessAttrs" tgt="src/serialize.h:1125"/>
<a k="file-line" l="353" c="89" why="line-moved" ref="src/serialize.h:4435" sym="kForPayloadBudgetBytes" got="writeSymbolMapStub" tgt="src/serialize.h:1014"/>
<a k="file-line" l="356" c="42" why="line-moved" ref="src/serialize.h:1010" sym="kForFileTailShownCap" got="(file scope)" tgt="src/serialize.h:1202"/>
<a k="file-line" l="358" c="89" why="line-moved" ref="src/serialize.h:5481" sym="kForAnchorBodyBudgetBytes" got="mayCarryEndLine" tgt="src/serialize.h:1178"/>
<a k="file-line" l="360" c="88" why="line-moved" ref="src/serialize.h:5800" sym="kForCompactSurfaceBudgetBytes" got="headRoundRobinOrder" tgt="src/serialize.h:1297"/>
<a k="file-line" l="366" c="43" why="line-moved" ref="src/serialize.h:6534" sym="kWithGraphNodeCap" got="sigsOpenTag" tgt="src/serialize.h:10423"/>
<a k="file-line" l="367" c="51" why="line-moved" ref="src/forpage.h:287" sym="kForPageRowsDefault" got="forCandidatePageDoc" tgt="src/forpage.h:77"/>
<a k="file-line" l="380" c="44" why="line-moved" ref="src/serialize.h:2460" sym="kFillOrderThreshold" got="writeRecentRows" tgt="src/serialize.h:1669"/>
<a k="file-line" l="399" c="48" why="line-moved" ref="src/serialize.h:5317" sym="kMaxExpandSibs" got="SigRowFacts" tgt="src/serialize.h:8330"/>
<a k="file-line" l="400" c="50" why="line-moved" ref="src/serialize.h:5342" sym="kMaxExpandIncludes" got="(file scope)" tgt="src/serialize.h:8339"/>
… [237 more display lines; full output is 26476 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --from-trace=-`

*Map a pasted stack trace onto indexed symbols. CHANGED: in_corpus= now reports the real count (was 0).*

**wall time: 1.13s**

Input file:

`````
AddressSanitizer:DEADLYSIGNAL
=================================================================
==41337==ERROR: AddressSanitizer: SEGV on unknown address 0x000000000018 (pc 0x000102f4a1c8 bp 0x00016d2f1a40 sp 0x00016d2f19e0 T0)
    #0 0x102f4a1c8 in rw::(anonymous namespace)::probabilityMass(std::span<double const, 18446744073709551615ul>) src/pagerank.cpp:79
    #1 0x102f3e884 in rw::pageRankDouble(rw::sparseCsr<float> const&, std::span<double const, 18446744073709551615ul>, std::span<double const, 18446744073709551615ul>, std::span<double, 18446744073709551615ul>, rw::PageRankConfig) src/pagerank.cpp:102
    #2 0x102e11f30 in runDefaultMap(MainDispatch const&) src/main.cpp:1950
    #3 0x102e01a44 in main src/main.cpp:5070
    #4 0x1a2b3c0dc in start+0x9dc (dyld:arm64e+0x60dc)
==41337==ABORTING
`````

`````
<ctx schema="ripwire.from-trace/v1" task="&lt;stdin&gt;" next="--slice=@src/pagerank.cpp:79" est_tokens="1541">
<!-- ripwire from-trace schema=ripwire.from-trace/v1: trace frames mapped to indexed symbols, innermost first; the innermost in-corpus body included. window: shown= total= capped= (capped=1 cut). est_tokens=: price as emitted (an upper bound under compact). <d r=N>: rank N in this ranking, rows in r= order. <d cx= ccx=>: cyclomatic/cognitive complexity. <d in=N>: N callers in the index (absent: not measured). sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. next=: the one pasteable follow-up. task=: the trace source this bundle maps, verbatim (a file path, stdin, or an MCP label). src=/format=: the trace read and its dominant frame format, python|asan|node|compiler|generic. frame_lines=/parsed=: frame-shaped input lines / those yielding a path:line; the rest matched no format. in_corpus=: parsed frames in indexed files; always suspects= + merged= + unresolved=. suspects=/merged=/unresolved=: frame rows / folded into a claimed symbol / unresolved rows (indexed file, no def). skipped=N: frames outside every root, listed as skipped rows, never ranked. rank=N: frame order, innermost in-corpus first; p= is the trace's own path:line, defs are sigs l=. resolved_by=name|line: bound by the frame's own name, else by the def enclosing its line. innermost=1: the innermost in-corpus frame (rank 1); its full body is served. frame n= t=: the bound symbol's name and kind (fn|cls|...); d, b and c n=: a ranked row's, a body's, a callee's name. -->
<!-- ledger: budget=7500 bytes (allowance 9583 bytes = ceiling + the single-entry overshoot a whole first signature costs) -->
<trace src="&lt;stdin&gt;" format="asan" frame_lines="5" parsed="4" in_corpus="4" skipped="0" merged="0" unresolved="0" suspects="4">
<frame rank="1" n="probabilityMass" t="fn" p="src/pagerank.cpp:79" resolved_by="name" innermost="1"/>
<frame rank="2" n="pageRankDouble" t="fn" p="src/pagerank.cpp:102" resolved_by="name"/>
<frame rank="3" n="runDefaultMap" t="fn" p="src/main.cpp:1950" resolved_by="name"/>
<frame rank="4" n="main" t="fn" p="src/main.cpp:5070" resolved_by="name"/>
</trace>
<sigs>
<d l="77" n="probabilityMass" p="src/pagerank.cpp" cx="3" ccx="3" in="1" r="1" next="--expand=src/pagerank.cpp:probabilityMass">double probabilityMass( std::span&lt;const double&gt; values ) noexcept</d>
<d l="99" n="pageRankDouble" sc="rw" p="src/pagerank.cpp" cx="19" ccx="34" in="2" r="2">
<doc>The PageRank power iteration itself — the numeric kernel every ranked document&apos;s order comes from. Each round: gather rank along in-edges (rank / weighted out-degree), spread dangling mass back thro</doc>PageRankRun pageRankDouble( const sparseCsr&lt;float&gt;&amp; inEdges, std::span&lt; … [line truncated: 133 more bytes on this line]
<d l="1948" n="runDefaultMap" p="src/main.cpp" cx="204" ccx="278" in="2" r="3">int runDefaultMap( const MainDispatch&amp; d )</d>
<d l="5068" n="main" p="src/main.cpp" cx="15" ccx="12" in="0" r="4">int main( int argc, char** argv )</d>
</sigs>
<bodies shown="1" total="1" capped="0">
<b t="fn" l="77" p="src/pagerank.cpp" n="probabilityMass">
<![CDATA[double probabilityMass( std::span<const double> values ) noexcept
{
    double total = 0.0;
    for( std::size_t blockBegin = 0; blockBegin < values.size(); blockBegin += kReductionBlockSize )
    {
        const std::size_t blockEnd = std::min( blockBegin + kReductionBlockSize, values.size() );
        double partial = 0.0;
        for( std::size_t valueIndex = blockBegin; valueIndex < blockEnd; ++valueIndex )
        {
            partial += values[valueIndex];
        }
        total += partial;
    }
    return total;
}]]></b></bodies></ctx>
`````

## `./build/ripwire . --notes`

*List all field notes (write-side memory) — the committed .ripwire_notes at the repo root, each with the sha/branch it was recorded at.*

**wall time: 1.88s**

`````
<ctx schema="ripwire.notes/v1">
<!-- ripwire notes schema=ripwire.notes/v1: field notes by target: <target id= dangling=> holds <note d= sha= branch=>; the kept count comment: notes= rows, targets= <target> rows, dangling= targets matching nothing indexed (listed, surfaced nowhere). dangling=1: matches nothing indexed. <note stale=1 changed_since=SHA>: the note's target (symbol definition or file) changed since that commit; the note is still served, read the code before following it. changed_since=SHA: the commit a stale note's target was compared against (its sha=). -->
<!-- notes=2 targets=2 dangling=0 -->
<!-- stale="1" changed_since=SHA: this note's target (the symbol's definition, or the file) changed since that commit; the note is still listed: read the code before following it. Absent: unchanged, or not checkable (no sha=, git unavailable) -->
<notes>
<target id="src/infra/Diagnostics.h" dangling="0">
<note d="2026-09-12" sha="42b7c8d" branch="lane/noalias-docs" stale="1" changed_since="42b7c8d">
<![CDATA[ASSUME_NO_ALIAS is an optimizer fact in release (separate_storage) only where the compiler consumes it: clang 18+ by default, LLVM 17/AppleClang 16 via the CMake -mllvm flag (scalars only), GCC never (debug check only); never on two members of one object; ASSUME_NO_ALIAS_BUF for OWNING cont … [line truncated: 22 more bytes on this line]
</note>
</target>
<target id="test/manifestcheck.sh" dangling="0">
<note d="2026-08-23" sha="42634f5" branch="claude/fervent-volhard-ddfd9f" stale="1" changed_since="42634f5">
<![CDATA[README.md's single '<N> gate scripts' claim (~line 1305) is NOT enforced — the derived-vs-stated sibling loop here covers docs/EVALS.md only. It drifted 407→451 unnoticed (fixed 2026-08-23). To close: grep both files ('file:line:' parsing) in the gateCountClaims arm.]]>
</note>
</target>
</notes>
</ctx>
`````

## `./build/ripwire . --pack-task="add a new output format flag to the CLI"`

*ONE budget-shared bundle: ranking + top bodies + caller sigs + notes + tests_to_run. CHANGED: <d> rows now carry n=/id=.*

**wall time: 4.96s**

`````
<ctx schema="ripwire.pack-task/v1" task="add a new output format flag to the CLI" route="subtoken+body:declined(add;252-carriers,76-defs)" root="." dropped_positive="6" est_tokens="5290" budget_tokens="6000">
<!-- ripwire pack-task schema=ripwire.pack-task/v1: one-call task bundle for task= under budget_tokens=: <sigs>
<d n= sc= l= e= p=> ranking (the for head) > <bodies>
<b t= n= p= l=> the ONE key body, with <calls>
<c n= l= p=> callees; <bn t= n= p= l= next=> a candidate not served (next= its expand); shown=/total= count SERVED bodies; bodyless= have no body at all > <callers>
<s rel=caller> its 1-hop callers (of_top=1) > notes > <tests>
<test p= run=> (run= when derivable) > <tail>
<t p= sym=> file-grain rows, weaker than ranked: total= positive-score files, next= the file page from the first row unprinted. window: shown= total= capped= (capped=1 cut). est_tokens=: price as emitted (an upper bound under compact). dropped_positive=N: N ranked candidates cut by the ceiling. root … [line truncated: 1218 more bytes on this line]
<!-- ledger: budget=12744 bytes (6000-token target, ceiling 14160) | ranking: capped | bodies: kept 1 of 1, 5 as next= | callers: 1 of 1 | notes: none | tests: none | tail: kept 61 of 712 (capped; next= on the tail) [docs_dropped=N: N shown rows have a doc comment not printed (r>24 always, r5..24 if capped)] [files_first=N: N rows moved so r=1..8 are distinct files' best rows, score order, a repeated name once; same rows; fold, hops keep score order] | partners: kept 4 of 42 -->
<sigs shown="22" total="40" capped="1" docs_dropped="24" files_first="10" fold="22" next="--for='add a new output format flag to the CLI'">
<d l="3583" e="3583" n="printUsage" sc="rw" p="src/cli.h" cx="1" ccx="0" in="1" r="1" next="--expand=src/cli.h:printUsage">
<doc>Print the authoritative CLI usage and flag catalog to the caller-provided output stream</doc>inline void printUsage( std::FILE* out ) noexcept</d>
<d l="698" e="706" n="wrapCliAddPost" sc="rw" p="src/wrap.h" cx="4" ccx="2" in="1" r="2">
<doc>claude&apos;s `mcp add … -- ripwire --mcp`: the flag goes on the end of that command line, ahead of…</doc>inline std::string wrapCliAddPost( const AgentTarget&amp; row, std::string_view toolsArg )</d>
<d l="958" e="978" n="gitHistoryPolicySentence" sc="rw" p="src/gitmine.h" cx="5" ccx="3" in="2" r="3">
<doc>The one sentence the CLI prints after a history-signal verb&apos;s answer, and the MCP envelope&apos;s _hi…</doc>inline std::string gitHistoryPolicySentence()</d>
<d l="117" e="149" n="cliBatchPage" sc="rw" p="src/batchpage.h" cx="7" ccx="6" in="1" r="4">[[nodiscard]] inline CliBatchPage cliBatchPage( const BatchRowSplit&amp; split, std::size_t offset, std::string_view batchFlag, std::string_view replayFlags, std::s…</d>
<d l="5271" e="5308" n="printCliBatch" p="src/main.cpp" cx="11" ccx="12" in="1" r="5">static int printCliBatch( const rw::Config&amp; cfg, const std::string&amp; whole, const rw::RedactCounts&amp; redacted )</d>
<d l="2349" e="2380" n="classNewGroupXml" sc="rw" p="src/testmap.h" cx="8" ccx="11" in="1" r="6">inline std::string classNewGroupXml( const IngestResult&amp; ing, std::span&lt;const ClassNewRow&gt; rows, std::string_view rootPrefix, EscapeFn ex )</d>
<d l="222" e="227" n="callHierarchyPageNext" sc="rw" p="src/nextverb.h" cx="4" ccx="3" in="4" r="7">inline std::string callHierarchyPageNext( bool wantCallers, std::string_view selector, int pageLimit, std::size_t nextOffset, bool columnar = false, bool json = false )</d>
<d l="232" e="242" n="cliRefusesFileList" sc="rw" p="src/situ.h" cx="2" ccx="1" in="1" r="8">inline bool cliRefusesFileList( const IngestResult&amp; ing, std::string_view flag, const std::string&amp; root, std::string_view csv, const ChangedList&amp; list )</d>
<d l="4249" e="4288" n="applyIntFlag" sc="rw" p="src/cli.h" cx="9" ccx="14" in="1" r="9">inline IntFlagMatch applyIntFlag( std::string_view arg, Config&amp; c )</d>
<d l="4588" e="4594" n="kTopKGuard" sc="rw" p="src/cli.h" cx="0" ccx="0" in="0" pure="1" r="10">inline constexpr PagingFamilyFlagGuard kTopKGuard</d>
<d l="718" n="refusePageValue" sc="rw" p="src/cli.h" r="11"/>
<d l="954" n="wrapEmitCliFirst" sc="rw" p="src/wrap.h" r="12"/>
<t p="src/forfilepage.h" sym="fileSubjectNote" r="15"/>
<t p="src/tracein.h" sym="toUint" r="17"/>
<t p="src/mcprefusal.h" sym="McpValueSpec" r="18"/>
<t p="src/forliteral.h" sym="definesFlagByKeyword" r="20"/>
<t p="src/recall.h" sym="formatRecallSeparator,formatRecallCappedNote" r="23"/>
… [92 more display lines; full output is 12511 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --pack-task="add a new output format flag to the CLI" --partition=3`

*Fan-out form: one shared core + 3 per-agent slices carved along call-graph communities.*

**wall time: 3.44s**

`````
<ctx-partitions schema="ripwire.pack-task/v1" partitions="3" requested="3" core_symbols="6" surface="42" modules="19" split="0" budget_per_agent_tokens="6000" core_budget_tokens="2040" partition_budget_tokens="3960" total_bytes="22323" overlap_mean="0.013" overlap_max="0.040" shared_symbols="1" unio … [line truncated: 36 more bytes on this line]
<!-- ripwire pack-task schema=ripwire.pack-task/v1: N minimally overlapping agent bundles carved along call-graph communities plus one shared core; each <bundle> wraps a <ctx>; bundle role=core|partition i= symbols= modules= bytes= tokens=: one agent's ctx, symbols= ids assigned, bytes= its size; tokens= = est_tokens= = bytes/2.36 (flat, the densest rate, the inner ctx est_tokens= too). Inner ctx task= root= budget_tokens= dropped_positive=: the task, p= base, the slice's token target, ranked candidates its budget cut. of_top=: the key body (callers); s rel=caller: its 1-hop callers; d e=: the definition's end line; sigs files_first=: the head's round robin by file; sigs docs_dropped=: shown rows whose doc comment the ladder shed; bn t= n=: a body candidate not served, next= the expand call that serves it. window: shown= total= capped= (capped=1 cut). run_unknown=1: no runner derivable (a guess would be worse). est_tokens=: price as emitted (an upper bound under compact). <d r=N>: rank N in this ranking, rows in r= order. <d cx= ccx=>: cyclomatic/cognitive complexity. <d in=N>: N callers in the index (absent: not measured). route=: the ranker: name-exact(X) = the task names symbol X (anchors: its evidence), subtoken+body = conceptual BM25 (:broad = 1-2 plain words, plain rg may also win; :declined(...) = a name hit refused as a common name). sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. next=: the one pasteable follow-up. <b truncated=1 lines=lo-hi/T>: cut at the byte budget, or at cap_lines= when that is present; lines= shown of its T. pure=1: const/constexpr signature (Swift: non-mutating) and no transitive side effect found; a hint. partitions=/requested=: partitions carved / asked for. modules=/split=: call-graph groups found / cuts forced to split one. core_symbols=/surface=: ids in the shared core / core plus the assignable remainder. budget_per_agent_tokens=: one agent's budget, core_budget_tokens= plus partition_budget_tokens=. total_bytes=N: bytes of all bundles together. overlap_mean=/overlap_max=: pairwise Jaccard over the ids partitions name, before trimming. shared_symbols=/union_symbols=: ids two or more partitions name / ids any partition names. core_overlap=: share of the core surface a partition reaches anyway. c p=: the file a body callee's l= is in, printed when it is not the b row's own (no p=: the b's file). -->
<bundle role="core" symbols="6" bytes="2886" tokens="1223" est_tokens="1223">
<ctx task="add a new output format flag to the CLI" route="subtoken+body:declined(add;252-carriers,76-defs)" root="." est_tokens="1214" budget_tokens="2040">
<!-- slice budget=4332 bytes (2040-token target, ceiling 4814) | ranking: capped | bodies: kept 1 of 1, 5 as next= | callers: 1 of 1 | notes: none | tests: none [sigs capped=1 with shown=total: rows shrunk, none dropped] [files_first=N: N rows moved so r=1..8 are distinct files' best rows, score order, a repeated name once; same rows; fold, hops keep score order] -->
<sigs shown="6" total="6" capped="1" files_first="2">
<d l="3583" e="3583" n="printUsage" sc="rw" p="src/cli.h" cx="1" ccx="0" in="1" r="1" next="--expand=src/cli.h:printUsage">
<doc>Print the authoritative CLI usage and flag catalog to the caller-provided output stream</doc>inline void printUsage( std::FILE* out ) noexcept</d>
<d l="698" e="706" n="wrapCliAddPost" sc="rw" p="src/wrap.h" cx="4" ccx="2" in="1" r="2">
<doc>claude&apos;s `mcp add … -- ripwire --mcp`: the flag goes on the end of that command line, ahead of…</doc>inline std::string wrapCliAddPost( const AgentTarget&amp; row, std::string_view toolsArg )</d>
<d l="958" e="978" n="gitHistoryPolicySentence" sc="rw" p="src/gitmine.h" cx="5" ccx="3" in="2" r="3">
<doc>The one sentence the CLI prints after a history-signal verb&apos;s answer, and the MCP envelope&apos;s _hi…</doc>inline std::string gitHistoryPolicySentence()</d>
<d l="4249" e="4288" n="applyIntFlag" sc="rw" p="src/cli.h" cx="9" ccx="14" in="1" r="4">inline IntFlagMatch applyIntFlag( std::string_view arg, Config&amp; c )</d>
<d l="4588" e="4594" n="kTopKGuard" sc="rw" p="src/cli.h" cx="0" ccx="0" in="0" pure="1" r="5">inline constexpr PagingFamilyFlagGuard kTopKGuard</d>
<d l="718" n="refusePageValue" sc="rw" p="src/cli.h" r="6"/>
</sigs>
<bodies shown="1" total="1" capped="0">
<b t="fn" l="3583" p="src/cli.h" n="printUsage">
<![CDATA[inline void printUsage( std::FILE* out ) noexcept { printUsageTier( out, HelpTier::Full, {} ); }]]>
<calls total="1">
<c n="printUsageTier" l="3573">inline bool printUsageTier( std::FILE* out, HelpTier tier, std::string_view want ) noexcept</c>
</calls>
</b>
<bn t="fn" n="wrapCliAddPost" p="src/wrap.h" l="698" next="--expand=src/wrap.h:698:wrapCliAddPost"/>
<bn t="fn" n="applyIntFlag" p="src/cli.h" l="4249" next="--expand=src/cli.h:4249:applyIntFlag"/>
<bn t="fn" n="gitHistoryPolicySentence" p="src/gitmine.h" l="958" next="--expand=src/gitmine.h:958:gitHistoryPolicySentence"/>
<bn t="var" n="kTopKGuard" p="src/cli.h" l="4588" next="--expand=src/cli.h:4588:kTopKGuard"/>
<bn t="fn" n="refusePageValue" p="src/cli.h" l="718" next="--expand=src/cli.h:718:refusePageValue"/>
</bodies>
<callers of_top="1" shown="1" total="1" capped="0">
… [199 more display lines; full output is 25516 bytes on 68 raw line(s)]
`````

## `./build/ripwire . --for="pagerank power iteration" --with-graph`

*Task lens + a compact Mermaid flowchart of the top anchors' 1-hop edges.*

**wall time: 4.56s**

`````
<ctx task="pagerank power iteration" route="subtoken+body" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="6" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="10000" doc_mentions_capped="1" doc_mentions_total="19" est_tokens="4516" page=" … [line truncated: 186 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="13" docs_dropped="22" docs_after_code="7" files_first="6" sigs_next="--for='pagerank power iteration' --signatures-only --token-budget=6000" next="--expand=src/pagerank.cpp:99:pageRankDouble" rseq="1">
<![CDATA[<d l="422" e="422" n="kScoreTieAbsEps" sc="rw" p="src/eval.h" churn="18" amp="51" pure="1" r="1" next="--expand=src/eval.h:kScoreTieAbsEps">
<doc>NodeId order. Renumbering an otherwise-identical graph (the exact &quot;same probe file, different so…</doc>inline constexpr float kScoreTieAbsEps = 1e-6f</d>
<d l="99" e="206" n="pageRankDouble" sc="rw" p="src/pagerank.cpp" cx="19" ccx="34" in="2" churn="14" amp="47" tested="1">
<doc>The PageRank power iteration itself — the numeric kernel every ranked document&apos;s order comes f…</doc>PageRankRun pageRankDouble( const sparseCsr&lt;float&gt;&amp; inEdges, std::span&lt;const double&gt; weightedOutDegree, std::span&lt;const double&gt; teleport, std::span&lt;double&gt; r … [line truncated: 10 more bytes on this line]
<d l="31" e="44" n="PageRankRun" sc="PageRankRun" p="src/pagerank.h" churn="8" amp="40"><doc>maxIterationCount` with the L1 residual still above `tolerance`, so `rank` is a TRUNCATION of th…</doc>struct PageRankRun</d>
<d l="51" e="56" n="RankDisclosure" sc="RankDisclosure" p="src/prconverge.h" churn="3" amp="27"><doc>What a ranked document discloses about the power iteration that ordered it. `isPageRank == false…</doc>struct RankDisclosure</d>
src/mcpverbs.h:511-551 rankByText sc=rw cx=8 ccx=13 in=1 churn=746 amp=787 | inline std::string rankByText( const std::string& root, std::string_view mode, int topK, bool stable = false )
src/graph.h:12529-12534 RankedGraph sc=RankedGraph churn=784 amp=1019 | struct RankedGraph
src/slice.h:1372-1393 sliceRdIterationCeiling sc=slicev cx=9 ccx=12 in=1 churn=56 amp=106 | inline std::uint32_t sliceRdIterationCeiling() noexcept
<d l="2597" e="2601" n="kChurnRankLegend" sc="rw" p="src/serialize.h" churn="557" amp="667" pure="1">inline constexpr const char* kChurnRankLegend = &quot;&lt;!-- rank_by=churn: k= is PageRank re-run with the teleport BIASED by git CHANGE-FREQUENCY over window= &quot; &quot;(a c…</d>
src/prconverge.h:73-144 renderDisclosure sc=rw cx=12 ccx=15 in=15 churn=3 amp=42 | inline std::string renderDisclosure( const RankDisclosure& d, DiscloseAs as )
src/pagerank.h:11-16 PageRankConfig sc=PageRankConfig churn=8 amp=40 | struct PageRankConfig
scripts/optremarks.py:151-176 COLD_FILES
src/graph.h 15864-15873 navRelevanceWeight
src/pagerank.cpp:54-75 testIterationCeiling
src/graph.h:12538-12566 rankGraphTeleport
src/infra/os_win32_logic.h:1247-1247 kPowerShellPathPrependScope
src/infra/os_win32_logic.h 1241-1246 powerShellPathPrependHint
src/infra/os.h:1346-1346 path_prepend_hint
src/infra/os_win32_logic.h 1207-1231 powerShellSingleQuote
src/infra/dynamic_map.hpp:2198-2206 dynamic_map::leftmost_leaf
src/pagerank.h 40-43 PageRankRun::disclose
src/infra/dynamic_map.hpp 1147-1147 reverse_iterator
src/serialize.h 2537-2551 rankByLegendFor
scripts/optremarks.py 58-94 HOT_FILES
src/main.cpp:1447-1466 discloseUniformChurnFallback
src/verbs_doctor.h:294-299 doctorPathPrependLine
src/verbs_doctor.h 236-244 doctorWhichRipwire
… [93 more display lines; full output is 9876 bytes on 110 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 6 docs, 4 symbols; doc_mentions=] -->
<!-- body_form=pointer: no body text on this page; each body is a skip row in its place: l..e its source lines (no e=: unknown), bytes= its size, next= serves it; the page ends where it did -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
<!-- 'P L-E SYMS' is <t p=P sym=SYMS l=L e=E/> -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --export=cc.json:<scratch>/aux/ripwire2.cc.json`

*Per-file metrics as CodeCharta cc.json.*

**wall time: 7.75s**

`````
(empty)
`````

Artifact written:

`````
  811279 <scratch>/aux/ripwire2.cc.json
{"projectName":"project","apiVersion":"1.3","attributeDescriptors":{"loc":{"title":"Lines of Code","description":"Physical line count","direction":-1},"symbols":{"title":"Symbols","description":"Definitions in the file","direction":-1},"cx":{"title":"Cyclomatic Complexity","description":"Sum of per-symbol cyclomatic complexity","direction":-1},"cognitive_cx":{"title":"Cognitive Complexity","descri
`````

## `./build/ripwire . --batch=<scratch>/aux/batch2.txt`

*One-turn sweep: 4 newline-delimited verb:arg sub-queries answered in ONE deduped <batch>.*

**wall time: 10.06s**

Input file:

`````
for:incremental cache invalidation
callers:rankGraphTeleport
grep:DISCLOSE
lego:Vehicle
`````

`````
<batch schema="ripwire.batch/v1" n="4" requested="4" cap="16" offset="0" shown="1" has_more="1" next_offset="1" next="--batch=<scratch>/aux/batch2.txt --offset=1">
<!-- ripwire batch schema=ripwire.batch/v1: n= read sub-queries in one sweep (requested=, cap=): each <q> wraps one sub-answer verbatim in CDATA. window: shown= has_more= next_offset= offset= (capped=1 cut; next_offset= pastes as offset=). next=: the one pasteable follow-up. i=/verb=/ok=: sub-query index, its verb text, 1 answered (payload in CDATA) or 0 failed. -->
<q i="0" verb="for" ok="1">
<![CDATA[<ctx task="incremental cache invalidation" route="subtoken+body" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="3" bundle="sigs" lens="churn,amp,tested" budget_bytes="7500" est_tokens="10072">
<!-- ripwire lens for "incremental cache invalidation" [doc mentions: 3 docs discussing 2 top-ranked symbols surfaced; doc_mentions= on the root repeats the doc count]: reusable building blocks (cx=complexity, in=reuse-count; an absent cx/ccx/in is 0) — prefer composing/reusing these over reimplementing; sc=scope (full id p::sc::n); route= name-exact(X)|subtoken+body[:broad|:declined]; bundle=sigs: signatures only in this bundle, no inline bodies — fetch a symbol's full body with the fetch_body verb [confidence= derives from the ranked head's largest relative score drop (margin_pct=, whole percent, 0 = none; the same gap the adaptive flag cuts at). low = flat ranking: treat the set as a starting point, not an answer]; lens="churn,amp,tested": the three per-row quality columns the CLI for lens carries and this dialect does NOT (they need a git and a quality pass this server does not run per request); an absent column here means NOT MEASURED, never measured-and-zero; est_tokens= prices this bundle in tokens; tail: file-grain rows, WEAKER evidence than the ranked rows: first the positive-score files NOT among the shown sigs rows, the files of trimmed rows first, best-symbol rank order; then the file page's first 40 rows not listed above, file-first (the IDF share of the query's subtokens its top 8 symbols cover); sym= its top symbols by lens rank, minus names a sigs row or the syms block shows (a pointer, not the answer); total=every positive-score file, shown=printed, capped=1 when they differ, next= the page from its first unprinted row. r= on a ranked row is its 1-based rank in this lens ranking, rows in r= order, p= the file (a gap = a budget-trimmed row); tail order on this code question: every code file of both parts first, each part in the order above, then the doc files (.md, .rst, a Sphinx .txt page) in that order; tail walk: the page rows go on to the file page's first 160 rows (a code question: its first 160 code rows, plus the doc rows within its first 160 rows); a row past page 0 (a code question: past its first 40 code rows, a doc past row 40) comes after every page 0 row, skips files the head shows and carries sym= too; past 120 such rows p= only, p_only= counts them; tail folded=class=N: on a code question, N rows past page 0 of that file class (doc, config, script, testdata, other) are not listed, unless the task names the class (adding a new X, or a quoted message, keeps doc and config); next= pages from the first one; e= on a d row: the 1-based line where that definition ends, body-inclusive; absent when the extent is not known (extent_suspect, docs, config), never 0; l= is the line of the definition's name, so a definition can start above l=; lego/compose collapse to a counted stub by default (a disclosed cut): total= that section's own pre-cap row count, shown="0" capped="1" (nothing rendered here), next= names the sections=lego,compose flag that restores both sections byte-identically in one call -->
<!-- root= is the crawl root; p= below is RELATIVE to it (single-root only; absent => p= is ingest's own path, unchanged); at=this commit(+dirty). [budget_bytes= is the default BYTE target this ranked payload was shaped toward: row text shortens toward it, no row of the ranked head is removed for it (sigs past_target=)] [sigs capped=1 with shown=total: rows shrunk, none dropped] [sigs past_target=K: K shown rows are past the budget_bytes target; none is cut] [sigs next_budget_tokens=: call this tool again with that budget_tokens to get all total= rows uncut] [docs_dropped=N: N shown rows have a doc comment not printed (r>24 always, r5..24 if capped)] [docs_after_code=N: N doc rows of the shown set moved below its code rows; same rows, reordered, none added or removed; a question naming docs keeps score order] [files_first=N: N rows moved so r=1..8 are distinct files' best rows, score order, a repeated name once; same rows; fold, hops keep score order] -->
<!-- <d cx= ccx=>: cyclomatic/cognitive complexity. layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none. task=: the query. d n= l=: the symbol's name and def line. d pure=1: const/constexpr signature (Swift: non-mutating) and no transitive side effect found; a hint. -->
<!-- the act line: read= P:L-E of the top 3 sigs d rows by r=: Read ALL in ONE turn, parallel ranged Reads, except a served body; search only for what no row lists; absent if one lacks e= -->
<sigs shown="40" total="40" capped="1" past_target="9" docs_dropped="14" docs_after_code="1" files_first="7" next_budget_tokens="5600" rseq="1">
<![CDATA[<d l="158" e="158" n="kCacheMagic" p="src/ingest_cache.h" pure="1" r="1" next="--expand=src/ingest_cache.h:kCacheMagic">
<doc>incremental cache (--cache): per-file content hash + raw facts so a re-run re-parses ONLY      c…</doc>constexpr std::uint32_t kCacheMagic = 0x4b505443</d>
<d l="1675" e="1680" n="spanTierMemoPath" sc="rw" p="src/ingest_astquery.h" cx="1" in="3"><doc>Composed exactly the way every OTHER blob family is (quality.h): one fixed-width identity hex pe…</doc>inline std::string spanTierMemoPath( const std::string&amp; diskPath )</d>
<d l="969" e="972" n="mcpRefreshedThisRequest" sc="rw" p="src/mcpindex.h" cx="1" in="2"><doc>P1-15 — the `_reingest` envelope field for a response whose handling ran an INCREMENTAL pass, …</doc>inline bool mcpRefreshedThisRequest( std::uint64_t passesAtEntry )</d>
<d l="277" e="306" n="ingestCommitTree" sc="rw::dmm" p="src/dmm.h" cx="6" ccx="5" in="1">
<doc>Ingest the tree at `sha`, materialized out of `root`&apos;s object store. The HEAD side reuses the SA…</doc>inline bool ingestCommitTree( const std::string&amp; root, const std::string&amp; sha, const std::vector&lt;std::string&gt;&amp; excludes, std::size_t maxFileBytes, IngestResult&amp;… … [line truncated: 4 more bytes on this line]
src/gitstampcache.h:103-108 StampMutant sc=rw::gitstampcache in=1 | enum class StampMutant : std::uint8_t
src/model.h:2525-2540 FileHealth sc=FileHealth | struct FileHealth
src/serialize.h:10899-10930 legoImplementorsOnSurface sc=rw cx=10 ccx=13 in=2 | inline std::vector<std::vector<NodeId>> legoImplementorsOnSurface( const IngestResult& ing, const std::vector<std::vector<NodeId>>& implementors, const std::vec…
src/quality.h:6637-6758 computeHeadSnapshot sc=quality cx=21 ccx=23 in=4 | inline std::pair<Snapshot, bool> computeHeadSnapshot( const std::string& root, const std::string_view* cacheNever = nullptr, std::size_t maxFileBytes = kDefault…
src/mcpindex.h:836-843 mcpRebuildBaseline sc=rw cx=2 ccx=1 in=1 | inline McpRebuildBaseline mcpRebuildBaseline( const McpIndex& ix, bool isIncrementalPass )
src/mcpindex.h:1001-1008 mcpFreshFields sc=rw cx=2 ccx=1 in=1 | inline std::string mcpFreshFields( std::uint64_t passesAtEntry )
<!-- demote: a <t> in sigs with no ptr= is a lower same-file sibling past answer row 10, a pointer (p= file, sym= name, r= rank), not the answer -->
src/mcpindex.h 1287-1462 getIndex
src/ingest_parsepool.h:1203-1399 runParsePool cx=26 ccx=48 in=1 | inline RawFacts runParsePool( IngestResult& result, const char* rootDir, std::string_view cacheFile, bool captureValueUses, CacheRecords& cache, const CacheLoadStats& cacheStats, IngestFileScan& scan, QueryPrewarm& prewarm, memguard:: … [line truncated: 9 more bytes on this line]
src/mcpindex.h 541-634 McpIndex
scripts/pgobuild.sh:78-96 train_tree cx=1 in=1 | train_tree()
src/mcpedit.h:1106-1119 receiptNextFor sc=mcpedit cx=4 ccx=3 in=1 | inline std::string receiptNextFor( const std::string& fileIdentity, const std::string& symbolName, const std::string& foldJson, const std::string& firstTestRun )
src/notestale.h:265-270 StaleRun::StaleRun cx=3 ccx=2 in=1 | StaleRun( std::vector<Note>& notes, const std::string& root, bool useCache ) : notes( notes ), root( root ), useCache( useCache ), cachePath( useCache ? staleCachePath( root ) : std::string() ), cached( useCache ? readStaleCache( cachePath … [line truncated: 4 more bytes on this line]
src/infra/tsparent.h:177-186 AncestorCacheScope::AncestorCacheScope layer=infra cx=2 ccx=1 | AncestorCacheScope( TSNode root, bool enabled ) : previous( tAncestorCache )
src/infra/tsparent.h AncestorCacheScope
… [222 more display lines; full output is 23672 bytes on 218 raw line(s)]
`````

stderr:

`````
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````


---

# self-diagnosis

## `./build/ripwire . --doctor`

*Environment self-check: binary staleness, grammars, cache dir, git, tracked-binary staleness — exit 1 when any check fails (here: the PATH install is older than ./build).*

**exit code: 1** — **wall time: 32.79s**

`````
<!-- ripwire doctor schema=ripwire.doctor/v1: setup health: <c n= ok=> checks; exit 1 when one fails. at=: commit+dirty+shallow. n=: the check's name (binary-path, grammars, cache-dir, git, tree-sitter, index-cache, layout ...). loaded=/expected=: grammars whose tags query compiled / grammars compiled in; a shortfall fails the row. dir=: the per-user cache directory scanned (TMPDIR/XDG_CACHE_HOME ladder); unwritable fails the row. blobs=N: ripwire cache blobs in dir=; the scan stops at 4096 (blobs_floor=1 then). bytes=N: total size in bytes of the blobs counted (short when truncated=1). many=1: more than 50 blobs; an eviction-sanity flag, informational, never fails the row. truncated=1: cache-dir, blob scan cut (cap or I/O error); tracked-binaries, scan SKIPPED, stale=0 unmeasured. locks=N: advisory edit-lock files under locks/; unheld ones over a day old are swept on a cache write. volatile=: this row's attributes that read LIVE machine state; a determinism diff strips them, never the row. git=0|1: git runs from PATH; 0 fails the row (churn verbs need it). repo=0|1: the root is inside a git work tree; 0 is a diagnosis, not a failure. history=0|1: the repo has at least one commit; head= prints only when it does. head=: HEAD's short sha (9 hex, the at= width). core_abi=/cpp_grammar_abi=: tree-sitter core language ABI / the C++ grammar's ABI; informational. languages=N: distinct compiled-in grammars (the grammars row's expected=). tracked=N: git ls-files count, printed even when truncated=1 (over 20000 files skips the scan). binaries=N: tracked paths that sniff as binary content. non_git=1: no git history to compare; the row passes unscanned. stale=N: tracked binaries committed before a same-dir same-stem source changed; any fails the row. cache_version=/parser_ver_lean=/parser_ver_rich=/artifact_arch=: index identity; reuse needs all four. rich_verbs=: the verbs that consume the rich artifact (rich=); every other verb reads the lean one. source=: auto (per-root blob), cache-flag (named by the cache flag) or disabled (no-cache: nothing read). lean_path=/rich_path=: the artifact files checked; one path when the cache flag named it. lean=/rich=: can THIS binary open that artifact (ok, absent, parser-version ...); format, never freshness. fsmonitor=: the checkout's core.fsmonitor at startup: unset, builtin, off, or hook (a command git runs). neutralised=1: a hook fsmonitor was overridden to false for this run; 0 when none was needed. filter_drivers=N: filter drivers the repository's own config defines; filter_scope= local|all, filter_pinned= 1 (run with an empty command) or refused. state=: layout records agree, disagree (mixed binary: rebuild clean-first), not-checked or no-records. checked=1: the cross-unit layout comparison ran; 0 = under two comparable records. units=N: translation units that registered a layout record. types=N: layout types recorded (only those registered in src/model.h); omitted on state=disagree. checks=/passed=: checks run / how many passed; exit 1 when passed= is below checks=. built_from=: the commit this binary was built from; at= is the tree HEAD now, a mismatch is normal. self=/which=: this binary's path and the one which ripwire finds on PATH; which_version= is the version line that one prints when they differ. on_path=0|1: whether a ripwire is on PATH; 0 fails the row and hint= carries the export line. same_file=1: the PATH copy is this very file (same device and inode). same_bytes=1: a different file with identical content, a copied install (ok); 0 fails the row; unknown: a file was unreadable; the row fails unverified (hint= names it). self_mtime=/self_size=/which_mtime=/which_size=: epoch mtime and byte size of each binary. hint=: the row's verdict and fix in plain text (which binary is stale, what to run). -->
<doctor schema="ripwire.doctor/v1" checks="9" passed="8" at="2d6423b14" built_from="2d6423b14">
<c n="binary-path" ok="0" self="./build/ripwire" which="<path>" on_path="1" same_file="0" same_bytes="0" self_mtime="1796720368" self_size="69689624" which_mtime="1796154264" which_size="64500280 … [line truncated: 733 more bytes on this line]
<c n="grammars" ok="1" loaded="27" expected="27"/>
<c n="cache-dir" ok="1" dir="<path>" blobs="126" bytes="1002635847" many="1" truncated="0" locks="0" volatile="blobs,blobs_floor,bytes,many,truncated,locks"/>
<c n="git" ok="1" git="1" repo="1" history="1" head="2d6423b14"/>
<c n="tree-sitter" ok="1" core_abi="15" cpp_grammar_abi="14" languages="27"/>
<c n="tracked-binaries" ok="1" tracked="6208" binaries="34" non_git="0" truncated="0" stale="0"/>
<c n="index-cache" ok="1" cache_version="60" parser_ver_lean="372" parser_ver_rich="372" artifact_arch="16" rich_verbs="for,uses,metrics,exemplar,context-ratio,nonlocal-state,quality-panel,verify,eval-retrieval,eval-mined,eval-skills" source="auto" lean_path="<path> … [line truncated: 271 more bytes on this line]
<c n="git-config-trust" ok="1" fsmonitor="unset" neutralised="0" filter_drivers="0"/>
<c n="layout" ok="1" state="agree" checked="1" units="2" types="12"/>
</doctor>
`````


---

# security

## `./build/ripwire --scan-skill=skills/ripwire-orient/SKILL.md`

*Scan a single skill file for injection/exfiltration patterns before installing.*

`````
<!-- ripwire scan-skills schema=ripwire.scan-skills/v1: injection/exfiltration/path-traversal scan of skill files: files= findings= skipped= verdict=. files=N: files scanned (unscannable ones are skipped=). findings=N: pattern hits; rows print up to 200 (shown= capped=1 past that). verdict=clean|warn|critical: the worst finding's severity, the same as exit 0/1/2. -->
<skillscan schema="ripwire.scan-skills/v1" files="1" findings="0" verdict="clean">
</skillscan>
`````

stderr:

`````
ripwire scan: 0 finding(s) in skills/ripwire-orient/SKILL.md
`````

## `./build/ripwire --scan-skills=skills`

*Scan a whole skills directory (exit 2 = CRITICAL, 1 = WARN). Explicit-DIR form only.*

`````
<!-- ripwire scan-skills schema=ripwire.scan-skills/v1: injection/exfiltration/path-traversal scan of skill files: files= findings= skipped= verdict=. files=N: files scanned (unscannable ones are skipped=). findings=N: pattern hits; rows print up to 200 (shown= capped=1 past that). verdict=clean|warn|critical: the worst finding's severity, the same as exit 0/1/2. -->
<skillscan schema="ripwire.scan-skills/v1" files="70" findings="0" verdict="clean">
</skillscan>
`````

stderr:

`````
ripwire scan: 0 finding(s) total (70 skill file(s) scanned, 0 unscannable file(s) skipped, 0 denylisted subtree(s) not descended)
`````


---

# knobs / modes

## `./build/ripwire . --rank-by=churn --top-k=5`

*Rank by git change-frequency prior instead of PageRank.*

**wall time: 9.29s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. pr_iters=N: PageRank iterations. rank_by=: the ranker behind k=. window=: the git span mined. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. -->
<!-- files=5324 symbols=53440 edges=55370 shown=5 est_tokens=956 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" at="2d6423b14" root="." rank_by="churn" window="18mo@HEAD" est_tokens="956" pr_iters="22">
<f p="src/infra/enumcount.h" layer="infra">
<s t="fn" n="enumTableAt" sc="rw" k="0.0033">
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw" k="0.0032">
</s>
</f>
<f p="src/langfacts.h">
<s t="fn" n="langFacts" sc="rw" k="0.0032">
<c n="enumTableAt"/>
</s>
</f>
<f p="src/resolve.h">
<s t="method" n="appendUint" sc="Narrower" k="0.0031">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="RW_ASSUME_" k="0.0029">
<c n="RW_CHECK_"/>
</s>
</f>
</r>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

## `./build/ripwire . --rank-by=churn --include-bots --top-k=5`

*The same churn prior with bot-authored commits KEPT — they are left out by default (gitmine.h WHOSE HISTORY), so this is the switch that says whose history the ranking counted.*

**wall time: 11.90s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. pr_iters=N: PageRank iterations. rank_by=: the ranker behind k=. window=: the git span mined. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. -->
<!-- files=5324 symbols=53440 edges=55370 shown=5 est_tokens=956 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" at="2d6423b14" root="." rank_by="churn" window="18mo@HEAD" est_tokens="956" pr_iters="22">
<f p="src/infra/enumcount.h" layer="infra">
<s t="fn" n="enumTableAt" sc="rw" k="0.0033">
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw" k="0.0032">
</s>
</f>
<f p="src/langfacts.h">
<s t="fn" n="langFacts" sc="rw" k="0.0032">
<c n="enumTableAt"/>
</s>
</f>
<f p="src/resolve.h">
<s t="method" n="appendUint" sc="Narrower" k="0.0031">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="RW_ASSUME_" k="0.0029">
<c n="RW_CHECK_"/>
</s>
</f>
</r>
<!--history_policy bots_included=23: bot-authored commits (a [bot] name or email, or a listed automation account) were KEPT in churn and co-change, as the include-bots flag asks. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

## `./build/ripwire . --rank-by=churn-decay --since=HEAD~4 --exclude=test --exclude=docs --exclude=skills --exclude=changelog.d --in=src --limit=3`

*Scope the recent-changes answer to ONE directory. The global <recent> block stays byte-identical, a second <recent scope="src"> page follows it — n=/of= are its counts (of= IS the total, so the paging half carries no total=), capped="1" has_more="1" next_offset= offset= limit= page it, and next= replays THIS run's own corpus flags (--since/--exclude) so the page it names is a page of the same answer. The symbol map collapses to a disclosed <symbols stubbed="1" would_show= next=/> stub — the map was not asked for and was not ranked at all, which is why the header carries no pr_iters=. merge_bombs_skipped= stays on the global block: it counts the window's skipped commits, not the directory's.*

**wall time: 6.13s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. window: capped= has_more= next_offset= (capped=1 cut; next_offset= pastes as offset=). est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. rank_by=: the ranker behind k=. window=: the git span mined. declined=K: K calls left unbound (no evidence chose one def). external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). <recent n= of=>: the n= newest-touched of of= touched files; <rc age_d=> days since its last commit, w= decayed weight. merge_bombs_skipped=N: N commits touching more than 100 INDEXED files skipped, uncounted; a file only they touched is absent; the window's count, so the global block only. <recent scope=DIR>: a second block riding when the global one does, DIR's files only (p= root-relative); of= is its total; capped=/has_more=/next_offset=/offset=/limit= page it, next= is that page. <symbols stubbed=1 would_show=N next=>: the symbol map in= did not ask for was not rendered; N is that run's own shown= — definitions counted individually as shown= counts them, so its rows follow from rows+sum(overloads-1)=shown (not the header's symbols= corpus count); next= fetches it. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. next=: the one pasteable follow-up. -->
<!-- files=764 symbols=28143 edges=38419 shown=0 est_tokens=1335 ambiguous=3452 unresolved=5854 locality_pinned=10 external=9401 declined=47121 skipped_oversize=15 unindexed="tsv:60,jsonl:30,txt:30,scm:25,expected:15,lock:7" unindexed_exts=13 order=important-first -->
<r schema="ripwire.map/v1" at="2d6423b14" root="." rank_by="churn-decay" window="HEAD~4 half-life=90d" est_tokens="1335">
<recent n="7" of="7" merge_bombs_skipped="0">
<rc p="src/memguard.h" age_d="0" w="2"/>
<rc p="src/cloneidiom.h" age_d="0" w="1"/>
<rc p="src/mergescoutcontract.h" age_d="0" w="1"/>
<rc p="src/quality.h" age_d="0" w="1"/>
<rc p="src/silentcap.h" age_d="0" w="1"/>
<rc p="src/tracelog.h" age_d="0" w="1"/>
<rc p="src/verbs_quality.h" age_d="0" w="1"/>
</recent>
<recent scope="src" n="3" of="7" capped="1" has_more="1" next_offset="3" offset="0" limit="3" next="--rank-by=churn-decay --since=HEAD~4 --exclude=test --exclude=docs --exclude=skills --exclude=changelog.d --in=src --offset=3 --limit=3">
<rc p="src/memguard.h" age_d="0" w="2"/>
<rc p="src/cloneidiom.h" age_d="0" w="1"/>
<rc p="src/mergescoutcontract.h" age_d="0" w="1"/>
</recent>
<symbols stubbed="1" would_show="200" next="--rank-by=churn-decay --since=HEAD~4 --exclude=test --exclude=docs --exclude=skills --exclude=changelog.d"/>
</r>
<!--history_policy bots_skipped=0: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=4: kept commits whose Co-Authored-By trailer names a coding agent. renames=0: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

## `./build/ripwire . --rank-by=bogus --top-k=5`

*An unknown value REFUSES (exit 1), NAMED, with the supported set listed.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --rank-by: unknown value 'bogus' (supported: pagerank|authority|hub|rrf|churn|churn-decay)
`````

## `./build/ripwire . --callers=rankGraphTeleport --format=columnar`

*Columnar output: paths table + parallel arrays, ~15-60% fewer tokens on MANY-row lists — small results can be LARGER (the columnar legend is a fixed cost).*

**wall time: 1.99s**

`````
<!-- ripwire callers schema=ripwire.callers/v1: 1-hop CALLERS of of= (defs= matched, count= distinct symbols): <s t= n= p=>. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. format=columnar: parallel arrays, not row attributes: <paths> maps I=path, each <cols> array holds n= comma-separated values in one row order, fields= naming them (the path column indexes <paths>; &#44; is a comma). <tested> column: 1 = a non-test row an indexed test transitively reaches over call edges; reached, not asserted; 0 = none found, or a test row. hop_tested=/hop_untested=. <sites_at> column: each row's leaf-name calls not proven elsewhere, as [file:]line (default: its path), space-separated; not proof each binds. <def ix= t= sc= p=>: defs= groups: definition, then tied declarations (same ix=). sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. next=: the one pasteable follow-up. -->
<callers schema="ripwire.callers/v1" of="rankGraphTeleport" defs="1" count="7" hop_tested="0" hop_untested="7" root="." graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" next="--uses=rankGraphTeleport" format="columnar">
<paths>0=src/mcpindex.h 1=src/graph.h 2=src/main.cpp 3=src/eval.h</paths>
<def ix="1" t="fn" sc="rw" p="src/graph.h:12538"/>
<cols n="7" fields="path,name,line,kind,tested,sites_at">
<path>0,1,1,2,3,2,2</path>
<name>getIndex,rankGraph,anchoredLexicalRank,runDefaultMap,runEval,churnDecayRanking,churnRankedGraph</name>
<line>1287,12581,13250,1948,171,1473,1512</line>
<kind>fn,fn,fn,fn,fn,fn,fn</kind>
<tested>0,0,0,0,0,0,0</tested>
<sites_at>1403,12585,13301,2068,328,1487,1526 1527 1541</sites_at>
</cols>
</callers>
`````

## `./build/ripwire . --for="cache invalidation" --format=candidates --top-k=5`

*Flat top-K export for an external reranker.*

**wall time: 6.15s**

`````
<!-- ripwire candidates: flat top K export for an external reranker. r=rank(1 based) s=SCORE n=name id=canonical k=KIND-tag p=path l=line. Note k= is the kind here and the PageRank score in the ranked map; on this row the score is s=. Root: count= rows exported of total= RANKED CORPUS symbols (total is the corpus size, never a match count), capped="1" means the top-k cut dropped some; route= names the ranker (s= is comparable only within one route); anchored= counts query-mention lifts (0 = the anchor ran and moved nothing); weak="1" means the top raw lexical score is below the confidence bar, so these rows rest on thin textual evidence; doc_tier= names the query SHAPE (a pasted trace, a pasted bug-report form) that scored documents down for this run, absent when none did. -->
<candidates count="5" total="53441" capped="1" route="subtoken+body" anchored="0">
<cand r="1" s="14.7121" n="spanTierMemoPath" id="src/ingest_astquery.h::rw::spanTierMemoPath" k="fn" p="src/ingest_astquery.h" l="1675">
<sig>inline std::string spanTierMemoPath( const std::string&amp; diskPath )</sig>
</cand>
<cand r="2" s="11.6387" n="StampMutant" id="src/gitstampcache.h::rw::gitstampcache::StampMutant" k="struct" p="src/gitstampcache.h" l="103">
<sig>enum class StampMutant : std::uint8_t</sig>
</cand>
<cand r="3" s="9.31719" n="legoImplementorsOnSurface" id="src/serialize.h::rw::legoImplementorsOnSurface" k="fn" p="src/serialize.h" l="10899">
<sig>inline std::vector&lt;std::vector&lt;NodeId&gt;&gt; legoImplementorsOnSurface( const IngestResult&amp; ing, const std::vector&lt;std::vector&lt;NodeId&gt;&gt;&amp; implementors, const std::vector&lt;NodeId&gt;&amp; surfaceIds )</sig>
</cand>
<cand r="4" s="8.09163" n="See the map — not just the numbers" id="README.md::Rip&apos;n Fast. Fewer Tokens. Better Code.::See the map — not just the numbers" k="sec" p="README.md" l="474">
<sig>### See the map — not just the numbers</sig>
</cand>
<cand r="5" s="7.16139" n="train_tree" id="train_tree" k="fn" p="scripts/pgobuild.sh" l="78">
<sig>train_tree()</sig>
</cand>
</candidates>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````

## `./build/ripwire . --callers=rankGraphTeleport --format=bogus`

*An unknown --format value REFUSES (exit 1), named, with the supported set listed.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --format: unknown value 'bogus' (supported: xml|columnar|rows|candidates)
`````

## `./build/ripwire . --callers=rankGraphTeleport --json`

*Machine-parseable JSON, same content, keys mirror the XML attrs.*

**wall time: 2.58s**

`````
{"of":"rankGraphTeleport","defs":1,"count":7,"def_table":[{"ix":1,"t":"fn","sc":"rw","p":"src/graph.h:12538"}],
"root":".","hop_tested":0,"hop_untested":7,"graph_ambiguous":4731,"graph_unresolved":22968,"graph_unindexed":445,"counts_floor":true,"callers":[{"t":"fn","n":"getIndex","p":"src/mcpindex.h:1287","sites_at":["1403"]},
{"t":"fn","n":"rankGraph","p":"src/graph.h:12581","sites_at":["12585"]},
{"t":"fn","n":"anchoredLexicalRank","p":"src/graph.h:13250","sites_at":["13301"]},
{"t":"fn","n":"runDefaultMap","p":"src/main.cpp:1948","sites_at":["2068"]},
{"t":"fn","n":"runEval","p":"src/eval.h:171","sites_at":["328"]},
{"t":"fn","n":"churnDecayRanking","p":"src/main.cpp:1473","sites_at":["1487"]},
{"t":"fn","n":"churnRankedGraph","p":"src/main.cpp:1512","sites_at":["1526","1527","1541"]}]}
`````

## `./build/ripwire . --hotspots --json`

*JSON refusal shape: an unsupported verb refuses loudly instead of silently falling back to XML.*

**exit code: 1** — **wall time: 2.58s**

`````
(empty)
`````

stderr:

`````
ripwire: --json is not yet supported for --hotspots — supported: the default map, --for, --pack-task, --callers/--callees, --impact, --quality-delta, --test-gate, --metrics, --defs, --flags, and --plan-lanes and --dump-graph which are JSON-native (e.g. ripwire <dir> --callers=SYM --json)
`````

## `./build/ripwire . --hotspots --limit=3 --offset=3`

*Pagination: 3 items, skipping the first 3 (deterministic seams).*

**wall time: 7.14s**

`````
<!-- ripwire hotspots schema=ripwire.hotspots/v1: maintenance pain = churn x ccx over window=: <f p= churn= ccx= score= top= top_ccx= top_l=>; unranked_*= no churn/complexity. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). at=: commit+dirty+shallow. root=: p= relative to it. files=/ranked=: files in the window / those with both churn and complexity; ranked + unranked_no_churn + unranked_no_complexity = files. unranked_no_churn=/unranked_no_complexity=: files left out for no commit in window= / no measured complexity. -->
<!-- extent_suspect_syms=K on a row = K of the file's functions failed an extent/scope containment check (the map, the bundles and the skipped verb mark each one, reasons and all) and are LEFT OUT of that row's ccx=, score= and top=, so its ccx= is a FLOOR of the file's true sum rather than a total. unranked_extent_suspect= counts files with commits whose every scorable function was left out that way (or whose trusted remainder scores 0), so ranked= + unranked_no_churn= + unranked_no_complexity= + unranked_extent_suspect= = files= exactly. Absent = nothing excluded. -->
<hotspots schema="ripwire.hotspots/v1" window="12mo@HEAD" files="5324" ranked="1413" unranked_no_churn="0" unranked_no_complexity="3909" unranked_extent_suspect="2" shown="3" capped="1" total="1413" has_more="1" next_offset="6" offset="3" limit="3" root="." at="2d6423b14">
<f p="src/mcpverbs.h" churn="746" ccx="1402" score="1045892" top="runBatchSub" top_ccx="146" top_l="6558"/>
<f p="src/main.cpp" churn="582" ccx="1503" score="874746" top="dispatchMainBody" top_ccx="528" top_l="5483"/>
<f p="src/verbs_for.h" churn="527" ccx="1620" score="853740" top="runForLensPass" top_ccx="727" top_l="3913"/>
</hotspots>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

## `./build/ripwire . --ignore-tests --top-k=5`

*Drop test paths from the corpus before ranking.*

**wall time: 3.54s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K calls left unbound (no evidence chose one def). external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=5324 symbols=30343 edges=39570 shown=5 est_tokens=4620 ambiguous=3480 unresolved=6068 locality_pinned=10 external=9788 declined=47986 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="4620" pr_iters="34">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0040">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0039">
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw" k="0.0027">
</s>
</f>
<f p="src/infra/sortutil.h" layer="infra">
<s t="fn" n="runPartition" sc="search_detail" k="0.0027">
<c n="partitionPointBranchless"/>
<c n="partitionPointBisect"/>
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0027">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<inv listed="5" unlisted="5319">
<entry p="scripts/changelog_assemble.py" n="main">
<c n="repoRoot"/>
… [98 more display lines; full output is 11478 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --exclude=present --exclude=bench --top-k=5`

*Drop matching paths (repeatable) before ranking.*

**wall time: 5.93s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=5041 symbols=48923 edges=53686 shown=5 est_tokens=4617 ambiguous=4676 unresolved=21958 locality_pinned=15 external=11422 declined=50841 extent_suspect_syms=12 macro_blanked_files=7 unindexed="tsv:75,txt:70,xml:62,mod:33,scm:25,golden:7" unindexed_exts=18 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="4617" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0030">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0030">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0020">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw" k="0.0020">
</s>
</f>
<f p="src/infra/sortutil.h" layer="infra">
<s t="fn" n="runPartition" sc="search_detail" k="0.0020">
<c n="partitionPointBranchless"/>
<c n="partitionPointBisect"/>
</s>
</f>
<inv listed="5" unlisted="5036">
<entry p="scripts/changelog_assemble.py" n="main">
<c n="repoRoot"/>
… [96 more display lines; full output is 11464 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --map-diff --top-k=5`

*Full map re-ranked with teleport toward git-changed files — clean tree, so changed=0 and it degrades to the plain map.*

**wall time: 4.35s**

`````
<!-- ripwire map-diff schema=ripwire.map-diff/v1: the ranked map anchored at at=: what the diff touched, the map's row vocabulary. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. pr_iters=N: PageRank iterations. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). changed=K: K indexed git-changed files seed the PageRank teleport (0: uniform, incl. no git). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none. f p=: a file; s t= n=: kind, name; c n=: a resolved callee. s k=: rank. -->
<!-- files=5324 symbols=53440 edges=55370 shown=5 est_tokens=1164 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 changed=0 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map-diff/v1" at="2d6423b14" root="." est_tokens="1164" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw" k="0.0019">
</s>
</f>
<f p="src/infra/sortutil.h" layer="infra">
<s t="fn" n="runPartition" sc="search_detail" k="0.0019">
<c n="partitionPointBranchless"/>
<c n="partitionPointBisect"/>
</s>
</f>
</r>
`````

## `./build/ripwire . --no-cache --top-k=3`

*Force a cold parse (bypass the warm TMPDIR cache) — shows the cold-vs-warm cost.*

**wall time: 11.77s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=5324 symbols=53440 edges=55370 shown=3 est_tokens=4585 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="4585" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<inv listed="3" unlisted="5321">
<entry p="scripts/changelog_assemble.py" n="main">
<c n="repoRoot"/>
<c n="fragmentNames"/>
<c n="check"/>
<c n="assembledEntries"/>
<c n="release"/>
</entry>
<entry p="scripts/merge_resolve.py" n="main">
<c n="generator_constants"/>
<c n="git"/>
<c n="parse"/>
<c n="reshape_sides"/>
… [88 more display lines; full output is 11399 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --cache=<scratch>/aux/warm2.ripwirecache --top-k=3`

*Explicit incremental cache at a path OUTSIDE the repo (first call writes it).*

**wall time: 9.93s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=5324 symbols=53440 edges=55370 shown=3 est_tokens=4585 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="4585" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<inv listed="3" unlisted="5321">
<entry p="scripts/changelog_assemble.py" n="main">
<c n="repoRoot"/>
<c n="fragmentNames"/>
<c n="check"/>
<c n="assembledEntries"/>
<c n="release"/>
</entry>
<entry p="scripts/merge_resolve.py" n="main">
<c n="generator_constants"/>
<c n="git"/>
<c n="parse"/>
<c n="reshape_sides"/>
… [88 more display lines; full output is 11399 bytes on 1 raw line(s)]
`````

Artifact written:

`````
 97657620 <scratch>/aux/warm2.ripwirecache
`````

## `./build/ripwire . --max-file-size=8K --top-k=3`

*Skip files above a size bound before parsing (note the corpus shrink in the header).*

**wall time: 3.35s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. -->
<!-- files=3829 symbols=15325 edges=5013 shown=3 est_tokens=2136 ambiguous=388 unresolved=1358 locality_pinned=5 external=1434 declined=1848 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=1510 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="2136" pr_iters="37">
<f p="test/forcallerhopfix/d2inherit/pycap/m.py" layer="test">
<s t="fn" n="post_entry" sc="Ledger" k="0.0015">
</s>
</f>
<f p="test/forcallerhopfix/c/fan.c" layer="test">
<s t="fn" n="fan_target" k="0.0015">
</s>
</f>
<f p="test/stdnamesakefix/tree/rs/lib.rs" layer="test">
<s t="method" n="map" sc="Shelf" k="0.0012">
</s>
</f>
<inv listed="3" unlisted="3826">
<entry p="src/tsprobe.cpp" n="main">
<c n="langIndex"/>
<c n="kindIndex"/>
<c n="langName"/>
</entry>
<ls p="." n="8"/>
<ls p=".codex-plugin" n="1"/>
<ls p="bench" n="145"/>
<ls p="changelog.d" n="18"/>
<ls p="docs" n="6"/>
<ls p="hooks" n="4" f="ripwire-claudemd.sh"/>
<ls p="hooks/opencode" n="1" f="ripwire-legend-seen.js"/>
<ls p="paper" n="1"/>
<ls p="present" n="2"/>
… [27 more display lines; full output is 5299 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --scip=does_not_exist.scip --callers=rankGraphTeleport`

*SCIP overlay with a missing index REFUSES (exit 1) naming the file — never silently serves the name-based map you named a precision index to improve on (it used to degrade in silence).*

**exit code: 1** — **wall time: 1.26s**

`````
(empty)
`````

stderr:

`````
ripwire: --scip=does_not_exist.scip: cannot open the index — refusing rather than serving the name-based map you named a precision index to improve on (generate one with scip-clang/scip-python, or drop --scip)
`````

## `./build/ripwire src test --top-k=5`

*Multi-root workspace: ONE merged graph over two roots, paths labeled <root>/<rel>.*

**wall time: 12.21s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). <root label= p=>: a workspace root; label= prefixes every p=/id=. pr_iters=N: PageRank iterations. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). roots=N: N workspace roots. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=4833 symbols=43751 edges=52377 shown=5 est_tokens=1063 ambiguous=4557 unresolved=16190 locality_pinned=15 external=9421 declined=50183 extent_suspect_syms=12 macro_blanked_files=7 roots=2 unindexed="tsv:71,txt:66,xml:62,mod:33,golden:7,am:4" unindexed_exts=16 order=important-first -->
<r schema="ripwire.map/v1" est_tokens="1063" pr_iters="39">
<root label="src" p="src"/>
<root label="test" p="test"/>
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0033">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0033">
</s>
</f>
<f p="src/model.h">
<s t="fn" n="relForHash" sc="rw" k="0.0022">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0022">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<f p="src/infra/sortutil.h" layer="infra">
<s t="fn" n="runPartition" sc="search_detail" k="0.0022">
<c n="partitionPointBranchless"/>
<c n="partitionPointBisect"/>
</s>
</f>
</r>
`````

## `./build/ripwire . --eval`

*Self-eval: co-change recall vs BM25.*

**wall time: 46.12s**

`````
ripwire --eval  (co-change recovery, averaged over 80 historical commits)
  ranker     recall@5  recall@10  recall@20
  ripwire        0.9%       1.7%       2.8%
  BM25           7.3%       9.2%      11.7%
  BM25sub       11.9%      13.9%      15.7%
  BM25body       8.4%      14.2%      19.9%
  fused          1.9%       8.4%      15.9%
  anchored       8.4%      13.8%      19.2%
  same-dir       0.7%       1.0%       3.7%
  random         0.1%       0.2%       0.4%   <- floor (random ranking over F=5324 files)
  note: `ripwire` here is the DEFAULT MAP's structural-only PageRank (importance, not
        relatedness) — it is NOT what a --for/--query retrieval call ranks with. BM25 /
        BM25sub / BM25body are QUERY-TIME lexical rankers (whole-name / subtoken /
        subtoken+body); fused = RRF(ripwire, BM25sub); anchored = BM25body + anchored PPR
        expansion (--for --anchor, EXPERIMENTAL). The SHIPPED default for --for/--query is
        the subtoken+body lexical family (routed to name-exact only for an identifier-shaped
        query — lexical.h chooseForRanker), so a gap between the ripwire and BM25* rows here
        is structural-importance-vs-lexical-relatedness on a co-change task, not the shipped
        retrieval path losing to an alternative it was never running.
`````

## `./build/ripwire . --eval-retrieval`

*Known-item retrieval eval: MRR + recall@k per ranker per query mode.*

**wall time: 345.91s**

`````
ripwire --eval-retrieval  (known-item, 4000 doc-commented symbols; gold is in-corpus by construction)
  sample: population=14952 scored=4000 rule=smallest-key CAPPED — a SUBSET, not the population
          (smallest fnv1a64(scope::name) over the population, cut on the key so an identity is never split;
           path- and order-independent, but a corpus this size is NOT graded exhaustively — say so when citing it)
  ingest: lex=rich (persisted subtoken stats; no per-query corpus re-tokenize)
  ranker    query-mode     MRR  recall@1  recall@5 recall@10
  subtoken  name         0.657     52.4%     82.3%     87.8%
  subtoken  doc-phrase   0.880     85.8%     90.0%     90.9%
  name-exact name         0.883     80.5%     94.1%     96.3%
  name-exact doc-phrase   0.006      0.2%      0.9%      1.4%
  anchored  name         0.670     55.0%     81.7%     86.6%
  anchored  doc-phrase   0.871     84.7%     89.5%     90.2%
  routed    name         0.884     80.6%     94.2%     96.4%
  routed    doc-phrase   0.878     85.8%     89.9%     90.7%
  note: routing chose name-exact on 3992/4000 NAME queries (a NAME query is always identifier-shaped);
        the confidence gate routes doc-phrase queries to name-exact ONLY when EVERY content word names a symbol
        (or an explicit camel/snake token appears) AND every matched name is specific enough to anchor on —
        a common name (many definitions, or a subtoken carried by many symbol names) declines the route — so
        conceptual prose falls back to subtoken+body; routed tracks the better ranker on BOTH modes
        (routed==name-exact on name, ~=subtoken+body on doc-phrase).
`````

## `./build/ripwire . --eval-stray=<scratch>/aux/stray_labels2.tsv`

*Labelled verdict-accuracy eval for --stray-content — three labels over REAL local refs (names resolved at capture time); exit 3 when accuracy is under the floor. Read got= against v= in the stray-content run: a ref the verb could not analyse (unknown) must never be credited as a merged hit.*

**exit code: 3** — **wall time: 35.32s**

Input file:

`````
# ref<TAB>verdict labels for --eval-stray (the first three local branches, resolved at capture time; a missing branch is padded with a nonexistent name on purpose)
arm/for-howitworks-067-f2add	merged
arm/for-howitworks-067-placebo	unmerged
arm/orient-map-067-narrow	merged
`````

`````
<!-- ripwire stray-content eval: labelled verdict accuracy. Each row is one branch whose true state was established by hand; want= is the label, got= is what the classifier said. A branch absent from the report scores as merged ONLY when it is a real ref this repo has (merged refs are omitted by design); a label naming a ref that does not exist is refused, not scored (see badRefs on refusal). unknown= on the root counts cases whose verdict is unknown (no merge-base / unrelated history); its own bucket, never folded into merged. labels_omitted= (present only when non-zero) counts labelled refs past the sweep's 512-ref window (it keeps every labelled ref first, so only more than 512 labels leave any out): never scored. Use this to MEASURE a threshold change instead of eyeballing it. -->
<stray-eval cases="3" correct="1" unknown="0" accuracy="33.3">
<case ref="arm/for-howitworks-067-f2add" want="merged" got="unmerged" hit="0" reported="1"/>
<case ref="arm/for-howitworks-067-placebo" want="unmerged" got="unmerged" hit="1" reported="1"/>
<case ref="arm/orient-map-067-narrow" want="merged" got="unmerged" hit="0" reported="1"/>
</stray-eval>
`````

stderr:

`````
ripwire: warning: --stray-content read the newest 512 of 1006 local branches; 494 older were not read (limit: 512 refs); pass --detail=1 to read every branch, or narrow the branches with a ref-name filter
`````

## `./build/ripwire skills --eval-skills=<scratch>/aux/skills_labels2.tsv`

*Labelled skill-ROUTING eval over the repo's own skills/ directory (4 hand-labelled prompts).*

**wall time: 3.24s**

Input file:

`````
orient in an unfamiliar codebase fast	ripwire-orient	judged
who calls this function and what is the blast radius	ripwire-navigate	judged
plan parallel worktrees so the lanes do not collide	ripwire-change-check	judged
what is the weather in Paris	none	neg
`````

`````
ripwire --eval-skills  (skill routing over K=16 candidate skills [ripwire-router excluded]; 3 positive + 1 negative prompts; corpus '<scratch>/aux/skills_labels2.tsv'; split test=4 dev=0)
  arm           hit@1   hit@2     mrr   sep-auc   fire/abstain@ORACLE-th (upper bound)
  overlap       33.3%   66.7%   0.524     0.167    25.0% (th=-1.000)
  name          33.3%   66.7%   0.537     0.667    50.0% (th=0.000)
  bm25-desc     66.7%   66.7%   0.690     0.667    75.0% (th=3.373)
  bm25-full     33.3%  100.0%   0.667     1.000    50.0% (th=0.850)
  for-routed    66.7%  100.0%   0.833     1.000    75.0% (th=0.731)
  random         6.2%   12.5%   0.211     0.500   <- floor (uniform-random ranking; auc 0.5 by definition)
  provenance hit@1 (bm25-desc): router 0/0, desc 0/0, judged 2/3 (desc rows quote the descriptions - expect them easiest; judged is the honest number)
  judged-only hit@1 per arm: overlap 1/3, name 1/3, bm25-desc 2/3, bm25-full 1/3, for-routed 2/3
  router-magnet: with ripwire-router ADMITTED as a candidate it takes top-1 on 0/3 positive prompts (bm25-desc arm) - why it is excluded above
  per-skill (bm25-desc): name / permitted-rows / won / pos-fires / false-fires / neg-fires
    ripwire-before-you-build     0     0     1     1     0
    ripwire-change-check         1     0     0     0     0
    ripwire-find-bug             0     0     0     0     0
    ripwire-fresh-eyes           0     0     0     0     0
    ripwire-graph-query          0     0     0     0     0
    ripwire-handoff              0     0     0     0     0
    ripwire-layers               0     0     0     0     0
    ripwire-mcp                  0     0     0     0     0
    ripwire-navigate             1     1     1     0     0
    ripwire-opt-remarks          0     0     0     0     0
    ripwire-orient               1     1     1     0     1
    ripwire-perf-target          0     0     0     0     0
    ripwire-quality-bar          0     0     0     0     0
    ripwire-reuse-first          0     0     0     0     0
    ripwire-security-scan        0     0     0     0     0
    ripwire-write-tests          0     0     0     0     0
  misses (overlap):
    line 2   want=ripwire-navigate got=ripwire-layers "who calls this function and what is the blast radius"
… [19 more lines, 3692 bytes total]
`````

## `./build/ripwire wrap claude`

*Print the recipe to wire ripwire into Claude Code as an MCP server.*

`````
# ripwire -> Claude Code (CLI-first)
# RECOMMENDED — this agent can run shell commands, so call the CLI directly. It costs
# nothing until you invoke it, and it reads CLAUDE.md, so the paste block below IS the wiring:
ripwire . --for="<your task>"
#
# ...every follow-up call answers with the compact legend by default (terse definitions of only the
# attributes the answer carries; the payload is byte-identical either way). Add --legend=full only after an
# answer leaves a definition's reasoning unclear (it lengthens the legend, not the page) -- `ripwire
# --help` carries the measured saving (one place, gate-held) -- this line does not repeat it, because
# two copies of a number is one that goes stale:
#   ripwire . --callers=SYM --legend=full
#
# ALTERNATIVE — register the MCP server instead, for a warm index across calls:
claude mcp add ripwire -- ripwire --mcp --mcp-tools=no-edit
# verbs the agent can then call mid-task (30 total):
#   read:             analyze, rank_by, find_symbol, find_referencing_symbols, grep, cochange, memory_recall, situational_awareness, mentions, for, lego, owners, fetch_body, batch, flags, doc_drift, slice
#   flagship reflex:  exemplar, quality_delta, quality_baseline, impact, uses, affected, path_between, connect, explore, from_trace, edit_check, whereis, stray_content
bash skills/install.sh   # deploy to ${CLAUDE_CONFIG_DIR:-~/.claude}/skills (drift-gated)
bash skills/install.sh --hook   # RECOMMENDED: advisory Read/Grep -> ripwire CLI nudge + session primer (opt-in, never blocks)
# ON BY DEFAULT with the hook install above, and it REWRITES your ripwire commands: bash skills/install.sh --hook-legend-seen
#   installs it alone. It adds --legend-seen=<session file> to each ripwire call so legend definitions you
#   already received are not re-sent (lossless: rows and bodies unchanged; forgotten on compaction). Off with
#   --no-hook-legend-seen at install time, or RIPWIRE_LEGEND_SEEN=0 at run time.
# The hook install above also registers a SubagentStart note: under 400 B of routing context for each new Explore
#   or Plan subagent, the two built-in types that do not load CLAUDE.md. It is a floor, not the lever: what a subagent
#   acts on is its BRIEF, so paste the block the CLAUDE.md text below gives. RIPWIRE_SUBAGENT_ROUTE=0 turns the note off.
# The hook install above also sends the block below at session start, and skips it when a CLAUDE.md Claude Code
#   loads already holds it word for word. Pasting it is the reliable path: the hook sends it only in sessions where
#   the primer is on, and a meter.conf arm=auto or arm=control puts sessions in its control arm, which gets no primer.
#
… [20 more lines, 5438 bytes total]
`````

## `./build/ripwire --version`

*Version + short build info.*

`````
ripwire 0.7.1-dev.117+g2d6423b14 (dev, AppleClang 21.0.0.21000101, emit=std::print, qsites=on, tiny=on, pagebudget=on, classbudget=on, act=on, rows=lines, built_from=2d6423b14)
`````


---

# navigate — seeds, claims, slices, shapes

## `./build/ripwire . --at=src/pagerank.cpp:102`

*Hold a LOCATION, not a name: the enclosing-definition chain at FILE:LINE (a compiler error, a diff hunk, a stack frame), outermost -> innermost.*

**wall time: 1.51s**

`````
<!-- ripwire at schema=ripwire.at/v1: enclosing-definition chain at p=:l=: sym= innermost, chain= outermost-first, <s n= t= l= el=> spans. root=: p= relative to it. -->
<at schema="ripwire.at/v1" p="src/pagerank.cpp" l="102" sym="pageRankDouble" chain="1" root=".">
<s n="pageRankDouble" t="fn" l="99" el="206"/>
</at>
`````

## `./build/ripwire . --callers=@src/pagerank.cpp:102`

*The same seed in a SELECTOR position: @FILE:LINE resolves to the innermost enclosing definition, then --callers runs on it.*

**wall time: 1.19s**

`````
<!-- ripwire callers schema=ripwire.callers/v1: 1-hop CALLERS of of= (defs= matched, count= distinct symbols): <s t= n= p=>. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. hop_tests=: TEST definitions among the rows, listed but counted apart; hop_tested=/hop_untested= are production rows only. <s test=1>: a test or fixture definition (absent otherwise, never 0). hop_tested=/hop_untested=. set=floor why=K:N unproven=: at least these, N sites of kind K unproven. <s sites_at=>: its leaf-name calls not proven elsewhere, as [file:]line (p=: def line, default file); not proof each binds. <def ix= t= sc= p=>: defs= groups: definition, then tied declarations (same ix=). sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. next=: the one pasteable follow-up. -->
<callers schema="ripwire.callers/v1" of="@src/pagerank.cpp:102" defs="1" count="2" root="." hop_tested="0" hop_untested="1" hop_tests="1" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" next="--uses=@src/pagerank.cpp:102" set="floor" why="degraded">
<def ix="1" t="fn" sc="rw" p="src/pagerank.cpp:99"/>
<s t="fn" n="rankGraphTeleport" p="src/graph.h:12538" sites_at="12561"/>
<s t="fn" n="double PageRank numeric, dangling, and top-K contracts" p="test/verify_pagerank.cpp:57" test="1" sites_at="67 81 96 115 133"/>
</callers>
`````

## `./build/ripwire . --at=src/pagerank.cpp:999999`

*A seed past the end of the file — the refusal shape for a faulted location.*

**exit code: 1** — **wall time: 1.23s**

`````
(empty)
`````

stderr:

`````
ripwire: the at flag's seed 'src/pagerank.cpp:999999' named no location (./src/pagerank.cpp has only 208 lines — the seed asked for line 999999)
`````

## `./build/ripwire . --verify="calls(runDefaultMap, rankGraphTeleport)"`

*VERIFY a closed claim in one call: three-valued verdict (confirmed / refuted / not-established) with the evidence rows inline.*

**wall time: 1.34s**

`````
<!-- ripwire verify schema=ripwire.verify/v1: ONE structured claim, verdict=confirmed|refuted|unknown, its witness rows <s t= n= p=> inline. window: shown= capped= (capped=1 cut). counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. claim=/shape=: the claim as given and its shape; from_defs=/to_defs=: defs each name resolved to. hops=N: call edges on the witness path (a confirmed reach claim only). -->
<verify schema="ripwire.verify/v1" claim="calls(runDefaultMap, rankGraphTeleport)" shape="calls" verdict="confirmed" from_defs="1" to_defs="1" hops="1" root="." graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" shown="2" capped="0">
<s t="fn" n="runDefaultMap" p="src/main.cpp:1948"/>
<s t="fn" n="rankGraphTeleport" p="src/graph.h:12538"/>
</verify>
`````

## `./build/ripwire . --verify="unused(rankGraphTeleport)"`

*A claim that is FALSE — the refuted shape, with the references that refute it.*

**wall time: 1.05s**

`````
<!-- ripwire verify schema=ripwire.verify/v1: ONE structured claim, verdict=confirmed|refuted|unknown, its witness rows <s t= n= p=> inline. window: shown= capped= (capped=1 cut). counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. claim=/shape=: the claim as given and its shape; from_defs=/to_defs=: defs each name resolved to. -->
<verify schema="ripwire.verify/v1" claim="unused(rankGraphTeleport)" shape="unused" verdict="refuted" defs="1" external="0" count="9" root="." graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" shown="9" capped="0">
<u role="call" p="src/eval.h:328" in_id="src/eval.h::rw::runEval"/>
<u role="call" p="src/graph.h:12585" in_id="src/graph.h::rw::rankGraph"/>
<u role="call" p="src/graph.h:13301" in_id="src/graph.h::rw::anchoredLexicalRank"/>
<u role="call" p="src/main.cpp:1487" in_id="churnDecayRanking"/>
<u role="call" p="src/main.cpp:1526" in_id="churnRankedGraph"/>
<u role="call" p="src/main.cpp:1527" in_id="churnRankedGraph"/>
<u role="call" p="src/main.cpp:1541" in_id="churnRankedGraph"/>
<u role="call" p="src/main.cpp:2068" in_id="runDefaultMap"/>
<u role="call" p="src/mcpindex.h:1403" in_id="src/mcpindex.h::rw::getIndex"/>
</verify>
`````

## `./build/ripwire . --verify="contains(src/graph.h, \"no such literal anywhere\")"`

*A literal-scan absence: refuted only with complete= evidence, never on a partial scan.*

**wall time: 1.15s**

`````
<!-- ripwire verify schema=ripwire.verify/v1: ONE structured claim, verdict=confirmed|refuted|unknown, its witness rows <s t= n= p=> inline. window: shown= capped= (capped=1 cut). root=: p= relative to it. claim=/shape=: the claim as given and its shape; from_defs=/to_defs=: defs each name resolved to. -->
<verify schema="ripwire.verify/v1" claim="contains(src/graph.h, &quot;no such literal anywhere&quot;)" shape="contains" verdict="refuted" hits="0" root="." complete="1" shown="0" capped="0">
</verify>
`````

## `./build/ripwire . --verify="frobnicate(x)"`

*An unparseable claim — the refusal names the accepted shapes.*

**exit code: 1** — **wall time: 1.21s**

`````
(empty)
`````

stderr:

`````
ripwire: --verify claim not recognized: 'frobnicate(x)' — unknown shape word. The claim language is CLOSED; the shapes are: calls(A, B) does A transitively call B · uses(SYM) is SYM referenced anywhere · unused(SYM) is SYM referenced nowhere · contains(FILE, "LITERAL") do FILE's bytes contain t … [line truncated: 218 more bytes on this line]
`````

## `./build/ripwire . --slice=rankGraphTeleport`

*Bare --slice=SYM: the INVENTORY of sliceable locals (<v n= l= t=/>), so a caller can pick VAR.*

**wall time: 2.95s**

`````
<!-- ripwire slice schema=ripwire.slice/v1: name-based def-use rows of one variable in one definition: <s l= k=def|use|both|scope t= [b= pp= rd=]> (rd= reaching-def lines per reach=cfg|linear), <v n= l= t=> inventory; steps=/depth= flow. at=: commit+dirty+shallow. root=: p= relative to it. sym=/lang=: the sliced definition's name and language; p= is its file:line. vars=N: sliceable local bindings in the definition, one v row each; name one to slice it. counts=as-classified: defs=/uses=/vars=/steps= count what the name classifier rowed; neither floors nor totals. -->
<slice sym="rankGraphTeleport" p="src/graph.h:12538" t="fn" lang="cpp" schema="ripwire.slice/v1" vars="14" at="2d6423b14" root="." counts="as-classified">
<v n="alpha" l="12538" t="param"/>
<v n="g" l="12538" t="param"/>
<v n="p" l="12538" t="param"/>
<v n="pw" l="12541" t="decl"/>
<v n="N" l="12542" t="decl"/>
<v n="teleport" l="12543" t="decl"/>
<v n="rankDouble" l="12544" t="decl"/>
<v n="run" l="12545" t="decl"/>
<v n="teleportMass" l="12548" t="decl"/>
<v n="value" l="12549" t="decl"/>
<v n="inverseMass" l="12555" t="decl"/>
<v n="value" l="12556" t="decl"/>
<v n="r" l="12563" t="decl"/>
<v n="value" l="12564" t="param"/>
</slice>
`````

## `./build/ripwire . --slice=rankGraphTeleport:teleport`

*Intra-procedural def-use slice of ONE variable: one <s> row per line touching it, k=def|use|both, reaching definitions flow-sensitive (reach=cfg).*

**wall time: 3.20s**

`````
<!-- ripwire slice schema=ripwire.slice/v1: name-based def-use rows of one variable in one definition: <s l= k=def|use|both|scope t= [b= pp= rd=]> (rd= reaching-def lines per reach=cfg|linear), <v n= l= t=> inventory; steps=/depth= flow. at=: commit+dirty+shallow. root=: p= relative to it. sym=/lang=: the sliced definition's name and language; p= is its file:line. order=defuse: seed s rows (no v=) ranked among these rows by def-use coverage (distinct local names on the line) desc, then line; not source order, not a whole-function ranking (measured at chance — docs/EVALS.md) — flow s rows (v=) keep their (d=,l=,v=) order. counts=as-classified: defs=/uses=/vars=/steps= count what the name classifier rowed; neither floors nor totals. -->
<slice sym="rankGraphTeleport" p="src/graph.h:12538" t="fn" lang="cpp" schema="ripwire.slice/v1" var="teleport" defs="1" uses="3" reach="cfg" order="defuse" at="2d6423b14" root="." counts="as-classified">
<s l="12561" k="use" t="call-arg" rd="12543">
<![CDATA[run = pageRankDouble( g.inEdges, g.wOutDeg, teleport, rankDouble, PageRankConfig{ .alpha = double( alpha ) } );]]>
</s>
<s l="12543" k="def" t="decl">
<![CDATA[std::vector<double> teleport( pw.begin(), pw.end() );]]>
</s>
<s l="12549" k="use" t="read" rd="12543">
<![CDATA[for( const double value : teleport )]]>
</s>
<s l="12556" k="use" t="read" rd="12543">
<![CDATA[for( double& value : teleport )]]>
</s>
</slice>
`````

## `./build/ripwire . --slice=rankGraphTeleport:teleport --slice-flow=back --slice-depth=3`

*TRANSITIVE backward value-flow from the seed variable, bounded BFS (depth= disclosed; a cut frontier says flow_truncated=1).*

**wall time: 3.05s**

`````
<!-- ripwire slice schema=ripwire.slice/v1: name-based def-use rows of one variable in one definition: <s l= k=def|use|both|scope t= [b= pp= rd=]> (rd= reaching-def lines per reach=cfg|linear), <v n= l= t=> inventory; steps=/depth= flow. at=: commit+dirty+shallow. root=: p= relative to it. sym=/lang=: the sliced definition's name and language; p= is its file:line. order=defuse: seed s rows (no v=) ranked among these rows by def-use coverage (distinct local names on the line) desc, then line; not source order, not a whole-function ranking (measured at chance — docs/EVALS.md) — flow s rows (v=) keep their (d=,l=,v=) order. counts=as-classified: defs=/uses=/vars=/steps= count what the name classifier rowed; neither floors nor totals. -->
<slice sym="rankGraphTeleport" p="src/graph.h:12538" t="fn" lang="cpp" schema="ripwire.slice/v1" var="teleport" defs="1" uses="3" reach="cfg" flow="back" depth="3" steps="3" order="defuse" at="2d6423b14" root="." counts="as-classified">
<s l="12561" k="use" t="call-arg" rd="12543">
<![CDATA[run = pageRankDouble( g.inEdges, g.wOutDeg, teleport, rankDouble, PageRankConfig{ .alpha = double( alpha ) } );]]>
</s>
<s l="12543" k="def" t="decl">
<![CDATA[std::vector<double> teleport( pw.begin(), pw.end() );]]>
</s>
<s l="12549" k="use" t="read" rd="12543">
<![CDATA[for( const double value : teleport )]]>
</s>
<s l="12556" k="use" t="read" rd="12543">
<![CDATA[for( double& value : teleport )]]>
</s>
<s l="12541" k="def" t="decl" v="pw" d="1" f="12543">
<![CDATA[const std::vector<float> pw = biasPrior( g, p );]]>
</s>
<s l="12538" k="def" t="param" v="g" d="2" f="12541">
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )]]>
</s>
<s l="12538" k="def" t="param" v="p" d="2" f="12541">
<![CDATA[inline RankedGraph rankGraphTeleport( const Graph& g, const std::vector<float>& p, float alpha = 0.85f )]]>
</s>
</slice>
`````

## `./build/ripwire . --slice=rankGraphTeleport:teleport --slice-flow=fwd`

*Forward flow: which statements the seed's value reaches, at the default depth bound.*

**wall time: 2.42s**

`````
<!-- ripwire slice schema=ripwire.slice/v1: name-based def-use rows of one variable in one definition: <s l= k=def|use|both|scope t= [b= pp= rd=]> (rd= reaching-def lines per reach=cfg|linear), <v n= l= t=> inventory; steps=/depth= flow. at=: commit+dirty+shallow. root=: p= relative to it. sym=/lang=: the sliced definition's name and language; p= is its file:line. order=defuse: seed s rows (no v=) ranked among these rows by def-use coverage (distinct local names on the line) desc, then line; not source order, not a whole-function ranking (measured at chance — docs/EVALS.md) — flow s rows (v=) keep their (d=,l=,v=) order. counts=as-classified: defs=/uses=/vars=/steps= count what the name classifier rowed; neither floors nor totals. -->
<slice sym="rankGraphTeleport" p="src/graph.h:12538" t="fn" lang="cpp" schema="ripwire.slice/v1" var="teleport" defs="1" uses="3" reach="cfg" flow="fwd" depth="8" steps="7" order="defuse" at="2d6423b14" root="." counts="as-classified">
<s l="12561" k="use" t="call-arg" rd="12543">
<![CDATA[run = pageRankDouble( g.inEdges, g.wOutDeg, teleport, rankDouble, PageRankConfig{ .alpha = double( alpha ) } );]]>
</s>
<s l="12543" k="def" t="decl">
<![CDATA[std::vector<double> teleport( pw.begin(), pw.end() );]]>
</s>
<s l="12549" k="use" t="read" rd="12543">
<![CDATA[for( const double value : teleport )]]>
</s>
<s l="12556" k="use" t="read" rd="12543">
<![CDATA[for( double& value : teleport )]]>
</s>
<s l="12551" k="use" t="read" v="value" d="2" f="12549" b="12549">
<![CDATA[teleportMass += value;]]>
</s>
<s l="12558" k="both" t="assign" v="value" d="2" f="12556" b="12556">
<![CDATA[value *= inverseMass;]]>
</s>
<s l="12565" k="use" t="read" v="run" d="2" f="12561">
<![CDATA[return { std::move( r ), run.iterationCount, run.hasConverged };]]>
</s>
<s l="12551" k="both" t="assign" v="teleportMass" d="3" f="12551">
<![CDATA[teleportMass += value;]]>
</s>
<s l="12553" k="use" t="read" v="teleportMass" d="3" f="12551">
<![CDATA[if( teleportMass > 0.0 )]]>
</s>
<s l="12555" k="use" t="read" v="teleportMass" d="3" f="12551">
<![CDATA[const double inverseMass = 1.0 / teleportMass;]]>
</s>
<s l="12558" k="use" t="read" v="inverseMass" d="4" f="12555">
<![CDATA[value *= inverseMass;]]>
</s>
</slice>
`````

## `./build/ripwire . --slice=rankGraphTeleport:nosuchvar`

*A variable the definition does not bind — the refusal shape, naming the inventory.*

**exit code: 1** — **wall time: 1.55s**

`````
(empty)
`````

stderr:

`````
ripwire: --slice: no occurrence of 'nosuchvar' in rankGraphTeleport — sliceable locals: alpha, g, p, pw, N, teleport, rankDouble, run, teleportMass, value, inverseMass, r (bare --slice=rankGraphTeleport lists them with first-def lines)
`````

## `./build/ripwire . --slice-depth=3`

*--slice-depth without --slice-flow is refused loudly rather than silently ignored.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --slice-depth bounds the --slice-flow BFS — pass both (e.g. ripwire <dir> --slice=parseArgs:argIndex --slice-flow=fwd --slice-depth=4)
`````

## `./build/ripwire . --slice=rankGraphTeleport:teleport --legend=compact`

*The compact legend posture: rows byte-identical, a versioned schema id replaces the repeated explanatory prose — for a many-small-calls loop.*

**wall time: 3.66s**

`````
<!-- ripwire slice schema=ripwire.slice/v1: name-based def-use rows of one variable in one definition: <s l= k=def|use|both|scope t= [b= pp= rd=]> (rd= reaching-def lines per reach=cfg|linear), <v n= l= t=> inventory; steps=/depth= flow. at=: commit+dirty+shallow. root=: p= relative to it. sym=/lang=: the sliced definition's name and language; p= is its file:line. order=defuse: seed s rows (no v=) ranked among these rows by def-use coverage (distinct local names on the line) desc, then line; not source order, not a whole-function ranking (measured at chance — docs/EVALS.md) — flow s rows (v=) keep their (d=,l=,v=) order. counts=as-classified: defs=/uses=/vars=/steps= count what the name classifier rowed; neither floors nor totals. -->
<slice sym="rankGraphTeleport" p="src/graph.h:12538" t="fn" lang="cpp" schema="ripwire.slice/v1" var="teleport" defs="1" uses="3" reach="cfg" order="defuse" at="2d6423b14" root="." counts="as-classified">
<s l="12561" k="use" t="call-arg" rd="12543">
<![CDATA[run = pageRankDouble( g.inEdges, g.wOutDeg, teleport, rankDouble, PageRankConfig{ .alpha = double( alpha ) } );]]>
</s>
<s l="12543" k="def" t="decl">
<![CDATA[std::vector<double> teleport( pw.begin(), pw.end() );]]>
</s>
<s l="12549" k="use" t="read" rd="12543">
<![CDATA[for( const double value : teleport )]]>
</s>
<s l="12556" k="use" t="read" rd="12543">
<![CDATA[for( double& value : teleport )]]>
</s>
</slice>
`````

## `./build/ripwire . --pattern='rankGraphTeleport($A, $B, $C)'`

*Structural search written in CODE: $NAME binds one node; grammars=/shapes= disclose what the pattern became per grammar (a 3-argument call shape — the 2-argument spelling has no call site in this repo and correctly reports hits=0).*

**wall time: 4.27s**

`````
<!-- ripwire pattern schema=ripwire.pattern/v1: structural pattern hits with their enclosing symbol. window: shown= capped= (capped=1 cut). hits_capped=1: hits= is a floor. root=: p= relative to it. q=: the pattern as given; grammars=/shapes=: grammars it resolved for and the node kind it became in each; unsupported=: families this verb never serves. eligible_files=/skipped_files=/of_files=: files scanned / served-language files it did not resolve for, never read / all indexed. m p= in=: the hit's file:line and its enclosing symbol; the text is the matched node. -->
<pattern schema="ripwire.pattern/v1" hits="1" shown="1" capped="0" hits_capped="0" q="rankGraphTeleport($A, $B, $C)" grammars="cpp,cpp/cu,c,python,go,rust,typescript,tsx,swift,objc,javascript,java,csharp" shapes="cpp:call_expression,cpp/cu:call_expression,c:call_expression,python:call,go:call_expres … [line truncated: 309 more bytes on this line]
<m p="src/graph.h:12585" in="rankGraph">rankGraphTeleport( g, std::vector&lt;float&gt;( N, ranked ? 1.0f / float( ranked ) : 0.f ), alpha )</m>
</pattern>
`````

## `./build/ripwire . --pattern='DISCLOSE(...)'`

*The ellipsis form over a macro-shaped call site; unsupported= names the families this verb does not serve.*

**wall time: 5.01s**

`````
<!-- ripwire pattern schema=ripwire.pattern/v1: structural pattern hits with their enclosing symbol. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). ellipsis_capped=: 1 = cut. hits_capped=1: hits= is a floor. root=: p= relative to it. q=: the pattern as given; grammars=/shapes=: grammars it resolved for and the node kind it became in each; unsupported=: families this verb never serves. eligible_files=/skipped_files=/of_files=: files scanned / served-language files it did not resolve for, never read / all indexed. ellipsis=first-match: one first-match-wins probe, not exhaustive; ellipsis_bound= its sibling cap; ellipsis_skipped= nodes abandoned over it (a floor). m p= in=: the hit's file:line and its enclosing symbol; the text is the matched node. -->
<pattern schema="ripwire.pattern/v1" hits="440" shown="100" capped="1" total="440" has_more="1" next_offset="100" offset="0" limit="0" hits_capped="0" q="DISCLOSE(...)" grammars="cpp,cpp/cu,c,python,go,rust,typescript,tsx,swift,objc,javascript,java,csharp" shapes="cpp:call_expression,cpp/cu:call_exp … [line truncated: 446 more bytes on this line]
<m p="src/abicheck.h:517" in="collectAuthoredSites">DISCLOSE( result, AbiResult::DisclosureWhy::NoMergeBase, "abi: no merge-base for a ref (unrelated history?) — that ref</m>
<m p="src/answergrade.h:1056" in="nameBuildScan">DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building scan did not read every indexe</m>
<m p="src/answergrade.h:1071" in="nameBuildHitText">DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building hit file could not be read bac</m>
<m p="src/answergrade.h:1084" in="nameBuildHitStill">DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building hit file changed after the sca</m>
<m p="src/answergrade.h:1280" in="definitionFacts">DISCLOSE( out.unread, UnreadSink::DisclosureWhy::DefinitionFile, "answergrade: a target definition's file could not be r</m>
<m p="src/answergrade.h:1641" in="run">DISCLOSE( unread, UnreadSink::DisclosureWhy::LiteralScan, "answergrade: the literal scan did not read every indexed file</m>
<m p="src/answergrade.h:1682" in="scanFiles">DISCLOSE( unread, UnreadSink::DisclosureWhy::HitFile, "answergrade: a hit file could not be read back for its spans (why</m>
<m p="src/answergrade.h:1693" in="scanFiles">DISCLOSE( unread, UnreadSink::DisclosureWhy::HitFile, "answergrade: a hit file changed after the literal scan (why=unrea</m>
<m p="src/answergrade.h:1729" in="unindexedHits">DISCLOSE( unread, UnreadSink::DisclosureWhy::AuxScan, "answergrade: the unindexed-file scan did not read every candidate</m>
<m p="src/arch.h:497" in="parseArchRules">DISCLOSE( Diagnostics::answerRefused, "--arch exits 1 with path:line and the reason on stderr; no report is printed",   </m>
<m p="src/arch.h:930" in="readArchBaselineSidecar">DISCLOSE( baseline, ArchBaselineRead::DisclosureWhy::SymlinkRefused, "arch: refusing to read the arch baseline sidecar t</m>
<m p="src/arch.h:981" in="openArchBaselineSidecar">DISCLOSE( Diagnostics::answerRefused, "--baseline exits 1: pathguard names the refused link on stderr and the verb says </m>
<m p="src/atoms.h:372" in="collectExclusions">DISCLOSE( ex, Exclusions::DisclosureWhy::ForHeaderSaturated, "atoms: the for-header exclusion stream spent its whole bud</m>
<m p="src/atoms.h:376" in="collectExclusions">DISCLOSE( ex, Exclusions::DisclosureWhy::StmtCrementSaturated, "atoms: the statement-crement exclusion stream spent its </m>
<m p="src/atoms.h:380" in="collectExclusions">DISCLOSE( ex, Exclusions::DisclosureWhy::StmtAssignSaturated, "atoms: the statement-assign exclusion stream spent its wh</m>
<m p="src/atoms.h:384" in="collectExclusions">DISCLOSE( ex, Exclusions::DisclosureWhy::InnerCommaSaturated, "atoms: the inner-comma exclusion stream spent its whole b</m>
<m p="src/clones.h:1422" in="walkByBucket">DISCLOSE( st_, Type3Stats::DisclosureWhy::PairCapHit, "clones: Type-3 pair cap hit — first N compared (both-gate-survi</m>
<m p="src/clones.h:1491" in="findClonesType3">DISCLOSE( st, Type3Stats::DisclosureWhy::PairCapHit, "clones: Type-3 pair cap hit — first N compared (both-gate-surviv</m>
<m p="src/commentcoherence.h:216" in="computeCommentCoherence">DISCLOSE( scan, CommentCoherenceScan::DisclosureWhy::UnreadableFile, "comment-coherence: an indexed file could not be re</m>
<m p="src/crossref.h:604" in="streamOversizeInPieces">DISCLOSE( st, StreamBlobStats::DisclosureWhy::StreamEndedMidBlob,                   "crossref: git cat-file stream ended</m>
<m p="src/crossref.h:641" in="streamBlobs">DISCLOSE( st, StreamBlobStats::DisclosureWhy::ListUnwritable, "crossref: cannot write the blob-batch list — cross-bran</m>
<m p="src/crossref.h:657" in="streamBlobs">DISCLOSE( st, StreamBlobStats::DisclosureWhy::BatchNotStarted, "crossref: git cat-file --batch failed to start — cross</m>
<m p="src/crossref.h:711" in="streamBlobs">DISCLOSE( st, StreamBlobStats::DisclosureWhy::StreamEndedMidBlob,                       "crossref: git cat-file stream e</m>
<m p="src/crossref.h:978" in="refCommitTime">DISCLOSE( sink, RefEnumeration::DisclosureWhy::DateUnreadable, "crossref: for-each-ref yielded a ref with no readable co</m>
<m p="src/crossref.h:1014" in="enumerateRefs">DISCLOSE( dropSink, RefEnumeration::DisclosureWhy::TipNotObjectName, "crossref: for-each-ref yielded a ref whose tip is </m>
<m p="src/crossref.h:1112" in="diffRaw">DISCLOSE( "crossref: refusing a diff whose revision arguments are not resolved object names" )</m>
<m p="src/crossref.h:1198" in="parallelIndexed">DISCLOSE( sweep, ParallelSweep::DisclosureWhy::WorkerThrew, "crossref: a git worker threw — this shard of the sweep is</m>
<m p="src/crossref.h:1266" in="streamBlobsInSlices">DISCLOSE( stats, StreamBlobStats::DisclosureWhy::BatchNotStarted, "crossref: a blob-stream slice was never read — comp</m>
… [73 more display lines; full output is 18313 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --pattern='x'`

*A pattern that collapses to a bare token is REFUSED — never reported as hits=0.*

**exit code: 1** — **wall time: 2.85s**

`````
(empty)
`````

stderr:

`````
ripwire: --pattern: this pattern collapses to a single bare token, which is a TEXT search, not a structural one — a clean parse is not enough (a bare word parses fine in most grammars and means nothing structural). Give it a shape (foo($X), $A + $B, if ($C) { ... }) or use the grep flag for litera … [line truncated: 176 more bytes on this line]
`````

## `./build/ripwire . --grep=DISCLOSE --and=cache`

*Boolean grep: hits where BOTH literals share the matched line (--grep-scope=line is the default).*

**wall time: 3.72s**

`````
<!-- ripwire grep schema=ripwire.grep/v1: literal/regex scan grouped by file: <f p=>
<hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index. window: shown= capped= (capped=1 cut). hits_capped=1: hits= is a floor. root=: p= relative to it. parse_degraded=1: E … [line truncated: 1929 more bytes on this line]
<grep pattern="DISCLOSE" schema="ripwire.grep/v1" root="." terms="DISCLOSE +cache" scope="line" terms_suppressed="1260" files="11" hits="32" shown="32" capped="0" hits_capped="0" set="floor" why="tier:9" unproven="9" suppressed_comment="1" suppressed_string="8" tier_parsed="14" tier_unclassified="5" … [line truncated: 309 more bytes on this line]
<f p="src/ingest_cache.h">
<hit l="2450" in="openCacheFrame" n="6">
<![CDATA[            DISCLOSE( Diagnostics::answerUnchanged, "a rejected cache is rebuilt from source: this run parses and answers byte-identically",]]>
<at l="2458" in="openCacheFrame"/>
<at l="2466" in="openCacheFrame"/>
<at l="2538" in="openCacheFrame"/>
<at l="2704" in="ByteR::fitsBelow"/>
<at l="3133" in="readFileRecord"/>
</hit>
<hit l="2498" in="openCacheFrame" n="6">
<![CDATA[        DISCLOSE( Diagnostics::answerUnchanged, "a rejected cache is rebuilt from source: this run parses and answers byte-identically",]]>
<at l="2516" in="openCacheFrame"/>
<at l="2879" in="readRefQualifier"/>
<at l="2946" in="readDef"/>
<at l="2956" in="readDef"/>
<at l="3142" in="readFileRecord"/>
</hit>
<hit l="3178" in="readFileRecord" n="2">
<![CDATA[                DISCLOSE( Diagnostics::answerUnchanged, "a rejected cache is rebuilt from source: this run parses and answers byte-identically",]]>
<at l="3559" in="loadCache"/>
</hit>
<hit l="4145" in="saveCache">
<![CDATA[        DISCLOSE( Diagnostics::answerUnchanged, "this answer is already computed in memory: only the next run starts cold", "ingest: saveCache rename(tmp -> cache) failed — old cache preserved" );]]>
</hit>
</f>
<f p="src/ingest_crawl.h" parse_degraded="1">
<hit l="2591" in="isReadableCacheBlob">
… [127 more display lines; full output is 11356 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --grep=DISCLOSE --not=test --grep-scope=file`

*Drop every hit in a file that ALSO contains the --not literal anywhere (file scope).*

**wall time: 2.77s**

`````
<!-- ripwire grep schema=ripwire.grep/v1: literal/regex scan grouped by file: <f p=>
<hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index. window: shown= capped= (capped=1 cut). hits_capped=1: hits= is a floor. root=: p= relative to it. parse_degraded=1: E … [line truncated: 1825 more bytes on this line]
<grep pattern="DISCLOSE" schema="ripwire.grep/v1" root="." terms="DISCLOSE -test" scope="file" terms_suppressed="1256" files="9" hits="22" shown="22" capped="0" hits_capped="0" set="floor" why="tier:24" unproven="24" suppressed_comment="21" suppressed_string="3" tier_parsed="25" tier_unclassified="7 … [line truncated: 339 more bytes on this line]
<f p="src/commentcoherence.h" parse_degraded="1">
<hit l="64">
<![CDATA[#include "infra/Diagnostics.h"  // DISCLOSE — an unreadable file degrades the scan, never aborts it]]>
</hit>
<hit l="172" in="CommentCoherenceScan::disclose">
<![CDATA[    void disclose( DisclosureWhy ) noexcept   // the DISCLOSE sink: the field the emitter reads]]>
</hit>
<hit l="216" in="rw::computeCommentCoherence">
<![CDATA[                DISCLOSE( scan, CommentCoherenceScan::DisclosureWhy::UnreadableFile, "comment-coherence: an indexed file could not be read — its functions are absent from the report" );]]>
</hit>
</f>
<f p="src/fieldaffinity.h" parse_degraded="1">
<hit l="98">
<![CDATA[// loops up into a per-field tally. This file consumes that tally in exactly two ways, both DISCLOSED, not]]>
</hit>
<hit l="116">
<![CDATA[#include "infra/Diagnostics.h"  // ASSUME / DISCLOSE]]>
</hit>
</f>
<f p="src/forctorhop.h">
<hit l="167" in="rw::spliceCtorHop">
<![CDATA[        DISCLOSE( Diagnostics::answerUnchanged, "no row carries ctor_l=: the answer is the one without the constructor hop",]]>
</hit>
</f>
<f p="src/forrowfeatures.h">
<hit l="128" in="rw::armRowFeatures">
<![CDATA[        DISCLOSE( Diagnostics::answerUnchanged, "the dump is a side file; the answer never reads it", "RIPWIRE_ROW_FEATURES: not a path" );]]>
… [113 more display lines; full output is 9577 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --grep=DISCLOSE --grep=cache`

*A second --grep= REFUSES and names --and= as the AND spelling — no silent overwrite.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --grep given twice; did you mean --grep='A' --and='B'?
`````

## `./build/ripwire . --grep=DISCLOSE --grep-in=any`

*Span tiers off: the exhaustive view — the comment and string hits the default tier held back (suppressed_comment=96 / suppressed_string=29 in the plain --grep block above) now print alongside the code hits; hits= grows accordingly.*

**wall time: 2.42s**

`````
<!-- ripwire grep schema=ripwire.grep/v1: literal/regex scan grouped by file: <f p=>
<hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). h … [line truncated: 1457 more bytes on this line]
<grep pattern="DISCLOSE" schema="ripwire.grep/v1" root="." files="347" hits="1270" shown="100" capped="1" total="1270" has_more="1" next_offset="100" offset="0" limit="0" hits_capped="0" set="floor" why="cut" corpus_oversize="15" corpus_pruned_dirs="6" unindexed_hits="15" unindexed_files_scanned="45 … [line truncated: 97 more bytes on this line]
<f p=".coderabbit.yaml">
<hit l="33" in="path_instructions" occ="2">
<![CDATA[        A degrade path uses DISCLOSE( sink, why ), never ASSUME(false): a one-argument DISCLOSE( msg ) is a debug trace]]>
</hit>
</f>
<f p=".github/workflows/ci.yml">
<hit l="429" in="release">
<![CDATA[    #   Release — defines NDEBUG, which compiles the DISCLOSE( msg ) trace out; the optimizer-visible build.]]>
</hit>
<hit l="430" in="release">
<![CDATA[    #   plain   — NDEBUG off, so the DISCLOSE( msg ) trace compiles in and the degrade-path gates can observe]]>
</hit>
<hit l="448" in="release">
<![CDATA[    # job (DISCLOSE traces compiled in, so degrade-path gates can observe them) is still done on BOTH Linux plain]]>
</hit>
</f>
<f p="docs/limits_build.py">
<hit l="3">
<![CDATA[# whether the file it lives in DISCLOSES a truncation when it fires.]]>
</hit>
</f>
<f p="scripts/optremarks.py">
<hit l="167" in="COLD_FILES">
<![CDATA[      "the ASSUME / DISCLOSE handlers. They run on a degrade path: once, after something has already gone wrong." ),]]>
</hit>
</f>
<f p="src/abicheck.h" parse_degraded="1">
… [371 more display lines; full output is 23777 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --grep=deterministic`

*A literal whose classified hits are all prose: the answer serves tier="comment+string" rather than an empty code tier, and tier_unclassified= says how many hits the fixed parse budget never classified.*

**wall time: 2.31s**

`````
<!-- ripwire grep schema=ripwire.grep/v1: literal/regex scan grouped by file: <f p=>
<hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). c … [line truncated: 2185 more bytes on this line]
<grep pattern="deterministic" schema="ripwire.grep/v1" root="." files="670" hits="1598" shown="55" capped="1" total="1598" has_more="1" next_offset="55" offset="0" limit="0" hits_capped="0" set="floor" why="cut,tier:99" unproven="99" suppressed_comment="99" tier="code+string" tier_partial="1" tier_p … [line truncated: 481 more bytes on this line]
<f p=".github/workflows/ci.yml">
<hit l="1067" in="windows">
<![CDATA[          # on the machine is not one deterministic build step (G3). Read it back rather than assume it took.]]>
</hit>
<hit l="1104" in="windows">
<![CDATA[          # 951-byte legend plus one bare <r>, is deterministic across two runs, and parses as well-formed]]>
</hit>
</f>
<f p="hooks/ripwire-nudge.sh" parse_degraded="1">
<hit l="2150">
<![CDATA[# Planner model call; this one is a deterministic tool answer and spends no model call. The registered readout for]]>
</hit>
</f>
<f p="present/deck5_ripwire_build.js">
<hit l="127">
<![CDATA[  s.addText("A zero-runtime-dependency C++23 CLI that maps any codebase into a ranked, deterministic call graph for coding agents — and puts a tripwire on every claim it emits.",]]>
</hit>
<hit l="505">
<![CDATA[    ["Kotlin", "by @xCatG: calls resolve between Kotlin and Java, both ways; no sanitizer finding across 501 real .kt files, deterministic on ~9,500 more (#126)", CYAN],]]>
</hit>
<hit l="531" line_bytes="574">
<![CDATA[    "- Kotlin — merged: #126, merge commit 1ad9184a (2026-09-11); PR body, PR author xCatG: “vendored fwcd/tree-sitter-kotlin grammar … a JVM interop bridge that resolves Kotlin↔Java calls bidirectionally”; “Zero ASan/UBSan/LSan findings across 501 real .kt files (8 local Androi … [line truncated: 224 more bytes on this line]
</hit>
<hit l="601" line_bytes="532">
<![CDATA[    "FOOTER (the instruments). From the release notes' Highlights: 'Three readouts, all registered before the work began, and none of them a model's opinion. A frozen bank of 30 retrieval questions, each answered in ONE call on a 2,066-file C++ corpus pinned at one commit, scored on the gol … [line truncated: 224 more bytes on this line]
</hit>
<hit l="1467">
… [368 more display lines; full output is 22368 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --grep=DISCLOSE --handles`

*h= on each editable enclosing-symbol row: a freshness-pinned identity an edit verb can target and must refuse on after any file change.*

**wall time: 2.52s**

`````
<!-- ripwire grep schema=ripwire.grep/v1: literal/regex scan grouped by file: <f p=>
<hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). c … [line truncated: 2773 more bytes on this line]
<grep pattern="DISCLOSE" schema="ripwire.grep/v1" root="." files="331" hits="1189" shown="58" capped="1" total="1189" has_more="1" next_offset="58" offset="0" limit="0" hits_capped="0" set="floor" why="cut,tier:82" unproven="82" suppressed_comment="80" suppressed_string="2" tier_parsed="85" tier_unc … [line truncated: 415 more bytes on this line]
<f p=".coderabbit.yaml">
<hit l="33" in="path_instructions" occ="2">
<![CDATA[        A degrade path uses DISCLOSE( sink, why ), never ASSUME(false): a one-argument DISCLOSE( msg ) is a debug trace]]>
</hit>
</f>
<f p="src/abicheck.h" parse_degraded="1">
<hit l="111">
<![CDATA[#include "infra/Diagnostics.h"  // ASSUME / DISCLOSE]]>
</hit>
<hit l="258" in="AbiResult::disclose">
<![CDATA[    void disclose( DisclosureWhy ) noexcept   // the DISCLOSE sink: the field the emitter reads]]>
</hit>
<hit l="517" in="abicheck::collectAuthoredSites">
<![CDATA[            DISCLOSE( result, AbiResult::DisclosureWhy::NoMergeBase, "abi: no merge-base for a ref (unrelated history?) — that ref is counted, not compared" );]]>
</hit>
</f>
<f p="src/answergrade.h">
<hit l="1056" in="detail::nameBuildScan">
<![CDATA[        DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building scan did not read every indexed file (why=unread)" );]]>
</hit>
<hit l="1071" in="detail::nameBuildHitText">
<![CDATA[        DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building hit file could not be read back (why=unread)" );]]>
</hit>
<hit l="1084" in="detail::nameBuildHitStill">
<![CDATA[    DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building hit file changed after the scan (why=unread)" );]]>
</hit>
<hit l="1280" in="detail::definitionFacts">
… [265 more display lines; full output is 22318 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --grep=DISCLOSE --legend=compact`

*The grep compact legend (ripwire.grep/v1).*

**wall time: 3.15s**

`````
<!-- ripwire grep schema=ripwire.grep/v1: literal/regex scan grouped by file: <f p=>
<hit l= in=>CDATA text</hit> (<b>/<a> context around it); complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only); <unindexed> = off-index. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). c … [line truncated: 2178 more bytes on this line]
<grep pattern="DISCLOSE" schema="ripwire.grep/v1" root="." files="331" hits="1189" shown="84" capped="1" total="1189" has_more="1" next_offset="84" offset="0" limit="0" hits_capped="0" set="floor" why="cut,tier:82" unproven="82" suppressed_comment="80" suppressed_string="2" tier_parsed="85" tier_unc … [line truncated: 428 more bytes on this line]
<f p=".coderabbit.yaml">
<hit l="33" in="path_instructions" occ="2">
<![CDATA[        A degrade path uses DISCLOSE( sink, why ), never ASSUME(false): a one-argument DISCLOSE( msg ) is a debug trace]]>
</hit>
</f>
<f p="src/abicheck.h" parse_degraded="1">
<hit l="111">
<![CDATA[#include "infra/Diagnostics.h"  // ASSUME / DISCLOSE]]>
</hit>
<hit l="258" in="AbiResult::disclose">
<![CDATA[    void disclose( DisclosureWhy ) noexcept   // the DISCLOSE sink: the field the emitter reads]]>
</hit>
<hit l="517" in="abicheck::collectAuthoredSites">
<![CDATA[            DISCLOSE( result, AbiResult::DisclosureWhy::NoMergeBase, "abi: no merge-base for a ref (unrelated history?) — that ref is counted, not compared" );]]>
</hit>
</f>
<f p="src/answergrade.h">
<hit l="1056" in="detail::nameBuildScan">
<![CDATA[        DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building scan did not read every indexed file (why=unread)" );]]>
</hit>
<hit l="1071" in="detail::nameBuildHitText">
<![CDATA[        DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building hit file could not be read back (why=unread)" );]]>
</hit>
<hit l="1084" in="detail::nameBuildHitStill">
<![CDATA[    DISCLOSE( unread, UnreadSink::DisclosureWhy::NameBuildScan, "answergrade: a name-building hit file changed after the scan (why=unread)" );]]>
</hit>
<hit l="1280" in="detail::definitionFacts">
… [317 more display lines; full output is 22509 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --for="tree-sitter parse of a source file" --legend=compact`

*The --for compact legend (ripwire.for/v1) — every data/completeness attribute kept.*

**wall time: 6.93s**

`````
<ctx task="tree-sitter parse of a source file" route="subtoken+body" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="1" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="10000" est_tokens="4661" page="1" pages="2" withheld_bytes="10433" co … [line truncated: 145 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="7" docs_dropped="28" files_first="5" next="--for='tree-sitter parse of a source file' --signatures-only --token-budget=5600" rseq="1">
<![CDATA[src/pythonrunner.h:28-63 topLevelEvidence sc=rw::pythonrunner cx=4 ccx=3 in=2 churn=5 amp=15 r=1 next=--expand=src/pythonrunner.h:topLevelEvidence | inline bool topLevelEvidence( std::string_view source, const TSLanguage* language, const Predicate& predicate )
<d l="46" e="46" n="kDefaultMaxFileBytes" sc="rw" p="src/ingest.h" churn="81" amp="221" pure="1"><doc>The crawl&apos;s per-file byte ceiling. A text file larger than this is skipped: at this size it is o…</doc>constexpr std::size_t kDefaultMaxFileBytes = 4u * 1024u * 1024u</d>
<d l="947" e="947" n="kParseTreeBytesPerSourceByte" p="src/ingest_parsepool.h" churn="86" amp="220" pure="1"><doc>The tree term, one worker, single-file corpora, peak at the pool join minus the empty run&apos;s (MEM…</doc>inline constexpr std::uint64_t kParseTreeBytesPerSourceByte = 80</d>
src/ingest_sidecap.h:1427-1435 parseTree cx=1 in=5 churn=207 amp=401 tested=1 | TSTree* parseTree( TSParser* parser, std::string_view src )
src/verbs_doctor.h:593-668 doctorProbeGrammars cx=7 ccx=17 in=1 churn=52 amp=156 | inline DoctorGrammarProbe doctorProbeGrammars()
src/forselfhook.h:528-566 SourceReader sc=SourceReader churn=14 amp=20 r=6 mem=parsed | class SourceReader
src/ingest_declwrap.h:73-105 ParsedMemo sc=ParsedMemo churn=3 amp=10 r=7 mem=operator= | struct ParsedMemo
src/ingest_crawl.h:104-238 kLangTable churn=95 amp=234 pure=1 | constexpr std::array<LangEntry, 58> kLangTable =
src/forselfhook.h:139-153 ParsedFile::ParsedFile cx=2 ccx=1 churn=14 amp=20 | explicit ParsedFile( std::string bytes ) : m_bytes( std::move( bytes ) )
src/forselfhook.h:136-178 ParsedFile sc=ParsedFile churn=14 amp=20 r=10 mem=operator=,usable,root,text | class ParsedFile
src/ingest_declwrap.h:85-104 ParsedMemo::treeOf
src/model.h:2525-2540 FileHealth
src/ingest.h AstWalk
src/ingest_sidecap.h astroFenceTailIsBlank
src/ingest_parsepool.h kParseWorkerFixedBytes
src/slice.h:308-343 SliceScan
src/slicediff.h:386-459 sliceAtRev
src/ingest_astquery.h:2162-2191 collectGatedLocalNames
src/jsrunner.h:927-978 scanModule
src/ingest.h kMaxKotlinStringNestDepth
src/pythonrunner.h:87-97 hasMainGuard
src/slice.h DisclosureWhy
src/ingest_names.h:223-227 hasPhantomScopeSeparator
src/ingest_crawl.h jsonNestsTooDeep
src/ingest_astquery.h astQueryOneFile
src/ingest.h kMaxYamlNestDepth
src/ingest_astquery.h spanTiersOfFiles
src/ingest_parsepool.h parsePoolSizing
… [97 more display lines; full output is 9999 bytes on 116 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 1 doc, 1 symbol; doc_mentions=] -->
<!-- body_form=pointer: no body text on this page; each body is a skip row in its place: l..e its source lines (no e=: unknown), bytes= its size, next= serves it; the page ends where it did -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="tree-sitter parse of a source file" --sections=lego,compose`

*Restore the <lego>/<compose> sections the --for bundle collapses to a counted stub by default (this is the stub's own next= spelling).*

**wall time: 5.17s**

`````
<ctx task="tree-sitter parse of a source file" route="subtoken+body" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="1" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="10000" est_tokens="4528" page="1" pages="2" withheld_bytes="11928" co … [line truncated: 156 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="7" docs_dropped="28" files_first="5" next="--for='tree-sitter parse of a source file' --signatures-only --token-budget=5600" rseq="1">
<![CDATA[src/pythonrunner.h:28-63 topLevelEvidence sc=rw::pythonrunner cx=4 ccx=3 in=2 churn=5 amp=15 r=1 next=--expand=src/pythonrunner.h:topLevelEvidence | inline bool topLevelEvidence( std::string_view source, const TSLanguage* language, const Predicate& predicate )
<d l="46" e="46" n="kDefaultMaxFileBytes" sc="rw" p="src/ingest.h" churn="81" amp="221" pure="1"><doc>The crawl&apos;s per-file byte ceiling. A text file larger than this is skipped: at this size it is o…</doc>constexpr std::size_t kDefaultMaxFileBytes = 4u * 1024u * 1024u</d>
<d l="947" e="947" n="kParseTreeBytesPerSourceByte" p="src/ingest_parsepool.h" churn="86" amp="220" pure="1"><doc>The tree term, one worker, single-file corpora, peak at the pool join minus the empty run&apos;s (MEM…</doc>inline constexpr std::uint64_t kParseTreeBytesPerSourceByte = 80</d>
src/ingest_sidecap.h:1427-1435 parseTree cx=1 in=5 churn=207 amp=401 tested=1 | TSTree* parseTree( TSParser* parser, std::string_view src )
src/verbs_doctor.h:593-668 doctorProbeGrammars cx=7 ccx=17 in=1 churn=52 amp=156 | inline DoctorGrammarProbe doctorProbeGrammars()
src/forselfhook.h:528-566 SourceReader sc=SourceReader churn=14 amp=20 r=6 mem=parsed | class SourceReader
src/ingest_declwrap.h:73-105 ParsedMemo sc=ParsedMemo churn=3 amp=10 r=7 mem=operator= | struct ParsedMemo
src/ingest_crawl.h:104-238 kLangTable churn=95 amp=234 pure=1 | constexpr std::array<LangEntry, 58> kLangTable =
src/forselfhook.h:139-153 ParsedFile::ParsedFile cx=2 ccx=1 churn=14 amp=20 | explicit ParsedFile( std::string bytes ) : m_bytes( std::move( bytes ) )
src/forselfhook.h:136-178 ParsedFile sc=ParsedFile churn=14 amp=20 r=10 mem=operator=,usable,root,text | class ParsedFile
src/ingest_declwrap.h:85-104 ParsedMemo::treeOf
src/model.h:2525-2540 FileHealth
src/ingest.h AstWalk
src/ingest_sidecap.h astroFenceTailIsBlank
src/ingest_parsepool.h kParseWorkerFixedBytes
src/slice.h:308-343 SliceScan
src/slicediff.h:386-459 sliceAtRev
src/ingest_astquery.h:2162-2191 collectGatedLocalNames
src/jsrunner.h:927-978 scanModule
src/ingest.h kMaxKotlinStringNestDepth
src/pythonrunner.h:87-97 hasMainGuard
src/slice.h DisclosureWhy
src/ingest_names.h:223-227 hasPhantomScopeSeparator
src/ingest_crawl.h jsonNestsTooDeep
src/ingest_astquery.h astQueryOneFile
src/ingest.h kMaxYamlNestDepth
src/ingest_astquery.h spanTiersOfFiles
src/ingest_parsepool.h parsePoolSizing
… [100 more display lines; full output is 9975 bytes on 94 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 1 doc, 1 symbol; doc_mentions=] -->
<!-- body_form=pointer: no body text on this page; each body is a skip row in its place: l..e its source lines (no e=: unknown), bytes= its size, next= serves it; the page ends where it did -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="tree-sitter parse of a source file" --auto-bodies`

*Opt OUT of compact conceptual serving: restore the rank-first auto <bodies> walk (bundle="auto").*

**wall time: 4.58s**

`````
<ctx task="tree-sitter parse of a source file" route="subtoken+body" root="." confidence="low" margin_pct="0" at="2d6423b14" doc_mentions="1" schema="ripwire.for/v1" bundle="auto" bodies="5" budget_bytes="10000" est_tokens="4219" page="1" pages="2" withheld_bytes="11117" continued="tail" deferred="l … [line truncated: 128 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="7" docs_dropped="28" files_first="5" next="--for='tree-sitter parse of a source file' --signatures-only --token-budget=5600" rseq="1">
<![CDATA[src/pythonrunner.h:28-63 topLevelEvidence sc=rw::pythonrunner cx=4 ccx=3 in=2 churn=5 amp=15 r=1 next=--expand=src/pythonrunner.h:topLevelEvidence | inline bool topLevelEvidence( std::string_view source, const TSLanguage* language, const Predicate& predicate )
<d l="46" e="46" n="kDefaultMaxFileBytes" sc="rw" p="src/ingest.h" churn="81" amp="221" pure="1"><doc>The crawl&apos;s per-file byte ceiling. A text file larger than this is skipped: at this size it is o…</doc>constexpr std::size_t kDefaultMaxFileBytes = 4u * 1024u * 1024u</d>
<d l="947" e="947" n="kParseTreeBytesPerSourceByte" p="src/ingest_parsepool.h" churn="86" amp="220" pure="1"><doc>The tree term, one worker, single-file corpora, peak at the pool join minus the empty run&apos;s (MEM…</doc>inline constexpr std::uint64_t kParseTreeBytesPerSourceByte = 80</d>
src/ingest_sidecap.h:1427-1435 parseTree cx=1 in=5 churn=207 amp=401 tested=1 | TSTree* parseTree( TSParser* parser, std::string_view src )
src/verbs_doctor.h:593-668 doctorProbeGrammars cx=7 ccx=17 in=1 churn=52 amp=156 | inline DoctorGrammarProbe doctorProbeGrammars()
src/forselfhook.h:528-566 SourceReader sc=SourceReader churn=14 amp=20 | class SourceReader
src/ingest_declwrap.h:73-105 ParsedMemo sc=ParsedMemo churn=3 amp=10 | struct ParsedMemo
src/ingest_crawl.h:104-238 kLangTable churn=95 amp=234 pure=1 | constexpr std::array<LangEntry, 58> kLangTable =
src/forselfhook.h:139-153 ParsedFile::ParsedFile cx=2 ccx=1 churn=14 amp=20 | explicit ParsedFile( std::string bytes ) : m_bytes( std::move( bytes ) )
src/forselfhook.h:136-178 ParsedFile sc=ParsedFile churn=14 amp=20 | class ParsedFile
src/ingest_declwrap.h:85-104 ParsedMemo::treeOf
src/model.h:2525-2540 FileHealth
src/ingest.h 543-578 AstWalk
src/ingest_sidecap.h 1496-1499 astroFenceTailIsBlank
src/ingest_parsepool.h 956-956 kParseWorkerFixedBytes
src/slice.h:308-343 SliceScan
src/slicediff.h:386-459 sliceAtRev
src/ingest_astquery.h:2162-2191 collectGatedLocalNames
src/jsrunner.h:927-978 scanModule
src/ingest.h 135-135 kMaxKotlinStringNestDepth
src/pythonrunner.h:87-97 hasMainGuard
src/slice.h 326-332 DisclosureWhy
src/ingest_names.h:223-227 hasPhantomScopeSeparator
src/ingest_crawl.h 727-766 jsonNestsTooDeep
src/ingest_astquery.h 974-1074 astQueryOneFile
src/ingest.h 105-105 kMaxYamlNestDepth
src/ingest_astquery.h 1859-2012 spanTiersOfFiles
src/ingest_parsepool.h 987-1005 parsePoolSizing
… [84 more display lines; full output is 9295 bytes on 100 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 1 doc, 1 symbol; doc_mentions=] -->
<!-- body_form=pointer: no body text on this page; each body is a skip row in its place: l..e its source lines (no e=: unknown), bytes= its size, next= serves it; the page ends where it did -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
<!-- 'P L-E SYMS' is <t p=P sym=SYMS l=L e=E/> -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="quality delta acks ledger rubber stamp"`

*Doc-mention surfacing (default ON): a markdown doc naming a top-resolved symbol in a backtick rides in below that symbol — the root's doc_mentions= attribute counts the docs it surfaced.*

**wall time: 3.88s**

`````
<ctx task="quality delta acks ledger rubber stamp" route="subtoken+body" root="." confidence="high" margin_pct="0" file_gap_pct="24" at="2d6423b14" doc_mentions="1" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="10000" est_tokens="4638" page="1" pages="4" wi … [line truncated: 161 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="13" docs_dropped="26" files_first="35" sigs_next="--for='quality delta acks ledger rubber stamp' --signatures-only --token-budget=6400" next="--expand=src/verbs_quality.h:3059:refuseUnmatchedAckOnly" rseq="1">
<![CDATA[<d l="3144" e="3189" n="runQualityAckWrite" p="src/verbs_quality.h" cx="10" ccx="10" in="1" churn="264" amp="369" r="1" next="--expand=src/verbs_quality.h:runQualityAckWrite">
<doc>WRITE ACKS — the --quality-ack arm: fold the VISIBLE findings --ack-only selects into the ledg…</doc>int runQualityAckWrite( const rw::Config&amp; cfg, const rw::quality::Scope&amp; scope, const QdPartition&amp; part, DeltaBasis&amp; basis, const std::string&amp; acksFile )</d>
src/mcpverbs.h:5105-5190 computeQualityDelta sc=rw cx=5 ccx=5 in=1 churn=746 amp=787 | inline QualityDeltaOutcome computeQualityDelta( const std::string& root )
src/quality.h:13393-13408 staleByKindValue sc=quality cx=5 ccx=7 in=2 churn=823 amp=990 | inline std::string staleByKindValue( const std::vector<StaleAck>& staleAcks )
<d l="2558" e="2560" n="kAtStampLegend" sc="rw" p="src/serialize.h" churn="557" amp="667" pure="1">inline constexpr const char* kAtStampLegend = &quot;&lt;!-- at= is the git commit these numbers were com…</d>
src/verbs_for.h:7034-7044 runForLensPosture cx=5 ccx=3 in=3 churn=527 amp=583 | std::optional<int> runForLensPosture( const MainDispatch& d, rw::ForAnswerLedger* ledger )
<d l="3059" e="3084" n="refuseUnmatchedAckOnly" p="src/verbs_quality.h" cx="4" ccx="3" in="1" churn="264" amp="369">
<doc>An --ack-only that matched NO finding: refused with exit 1, and nothing accepted. M1 FOLLOW-UP (…</doc>int refuseUnmatchedAckOnly( std::string_view ackOnly, const std::string&amp; acksFile, const gtl::btree_map&lt;std::string, rw::quality::AckRecord&gt;&amp; acks, std::size_t …</d>
<d l="2910" e="2925" n="applyScopeAndAcks" p="src/verbs_quality.h" cx="1" in="1" churn="264" amp="369">
<doc>SCOPE + RATCHET — split basis.regs by --scope, then suppress what the ack ledger already accep…</doc>QdPartition applyScopeAndAcks( const rw::quality::Scope&amp; scope, DeltaBasis&amp; basis )</d>
<d l="2682" e="2691" n="refPairStaleAcks" p="src/verbs_quality.h" cx="2" ccx="1" in="1" churn="264" amp="369">
<doc>L2 stale acks in the range form. A changed-files answer holds no whole target tree to check the …</doc>std::vector&lt;rw::quality::StaleAck&gt; refPairStaleAcks( const gtl::btree_map&lt;std::string, rw::quality::AckRecord&gt;&amp; acks, const RefPairDelta&amp; refs )</d>
src/verbs_quality.h:1111-1137 refPairBasis cx=4 ccx=3 in=1 churn=264 amp=369 | void refPairBasis( const rw::Config& cfg, const std::string& root, RefPairDelta& refs, DeltaBasis& out )
src/verbs_quality.h:3839-3968 runQualityDelta cx=17 ccx=18 in=2 churn=264 amp=370 | std::optional<int> runQualityDelta( const MainDispatch& d )
src/verbs_quality.h:1409-1444 refuseForeignAckSelection
src/verbs_quality.h:3372-3402 computeQdReport
src/verbs_quality.h:2482-2507 ackNothingToAccept
src/quality.h 340-340 kAcksFile
src/verbs_quality.h:3097-3125 writeAcceptedAcks
src/verbs_quality.h 1067-1107 DeltaBasis
src/quality.h staleAcksXml
src/verbs_quality.h inspectDirtyBaselinePin
src/quality.h:11986-11999 writeAckRecords
src/quality.h IdentityHealing
src/verbs_quality.h emitQdVerdict
src/verbs_quality.h QdPartition
src/verbs_quality.h:3299-3313 QdReport
src/verbs_quality.h emitQdJsonDocument
… [95 more display lines; full output is 9995 bytes on 115 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag [doc mentions: 1 doc, 1 symbol; doc_mentions=] -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
<!-- 'P L-E SYMS' is <t p=P sym=SYMS l=L e=E/> -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --for="quality delta acks ledger rubber stamp" --no-doc-mention`

*The same task with doc-mention surfacing OFF — the contrast the flag exists for (no doc_mentions= on the root).*

**wall time: 5.54s**

`````
<ctx task="quality delta acks ledger rubber stamp" route="subtoken+body" root="." confidence="high" margin_pct="0" file_gap_pct="24" at="2d6423b14" schema="ripwire.for/v1" bundle="compact" bodies="0" reason="compact-route" budget_bytes="10000" est_tokens="4664" page="1" pages="4" withheld_bytes="273 … [line truncated: 161 more bytes on this line]
<sigs shown="40" total="40" capped="1" past_target="13" docs_dropped="26" files_first="35" sigs_next="--for='quality delta acks ledger rubber stamp' --signatures-only --no-doc-mention --token-budget=6300" next="--expand=src/verbs_quality.h:3059:refuseUnmatchedAckOnly" rseq="1">
<![CDATA[<d l="3144" e="3189" n="runQualityAckWrite" p="src/verbs_quality.h" cx="10" ccx="10" in="1" churn="264" amp="369" r="1" next="--expand=src/verbs_quality.h:runQualityAckWrite">
<doc>WRITE ACKS — the --quality-ack arm: fold the VISIBLE findings --ack-only selects into the ledg…</doc>int runQualityAckWrite( const rw::Config&amp; cfg, const rw::quality::Scope&amp; scope, const QdPartition&amp; part, DeltaBasis&amp; basis, const std::string&amp; acksFile )</d>
src/mcpverbs.h:5105-5190 computeQualityDelta sc=rw cx=5 ccx=5 in=1 churn=746 amp=787 | inline QualityDeltaOutcome computeQualityDelta( const std::string& root )
src/quality.h:13393-13408 staleByKindValue sc=quality cx=5 ccx=7 in=2 churn=823 amp=990 | inline std::string staleByKindValue( const std::vector<StaleAck>& staleAcks )
<d l="2558" e="2560" n="kAtStampLegend" sc="rw" p="src/serialize.h" churn="557" amp="667" pure="1">inline constexpr const char* kAtStampLegend = &quot;&lt;!-- at= is the git commit these numbers were com…</d>
src/verbs_for.h:7034-7044 runForLensPosture cx=5 ccx=3 in=3 churn=527 amp=583 | std::optional<int> runForLensPosture( const MainDispatch& d, rw::ForAnswerLedger* ledger )
<d l="3059" e="3084" n="refuseUnmatchedAckOnly" p="src/verbs_quality.h" cx="4" ccx="3" in="1" churn="264" amp="369">
<doc>An --ack-only that matched NO finding: refused with exit 1, and nothing accepted. M1 FOLLOW-UP (…</doc>int refuseUnmatchedAckOnly( std::string_view ackOnly, const std::string&amp; acksFile, const gtl::btree_map&lt;std::string, rw::quality::AckRecord&gt;&amp; acks, std::size_t …</d>
<d l="2910" e="2925" n="applyScopeAndAcks" p="src/verbs_quality.h" cx="1" in="1" churn="264" amp="369">
<doc>SCOPE + RATCHET — split basis.regs by --scope, then suppress what the ack ledger already accep…</doc>QdPartition applyScopeAndAcks( const rw::quality::Scope&amp; scope, DeltaBasis&amp; basis )</d>
<d l="2682" e="2691" n="refPairStaleAcks" p="src/verbs_quality.h" cx="2" ccx="1" in="1" churn="264" amp="369">
<doc>L2 stale acks in the range form. A changed-files answer holds no whole target tree to check the …</doc>std::vector&lt;rw::quality::StaleAck&gt; refPairStaleAcks( const gtl::btree_map&lt;std::string, rw::quality::AckRecord&gt;&amp; acks, const RefPairDelta&amp; refs )</d>
src/verbs_quality.h:1111-1137 refPairBasis cx=4 ccx=3 in=1 churn=264 amp=369 | void refPairBasis( const rw::Config& cfg, const std::string& root, RefPairDelta& refs, DeltaBasis& out )
src/verbs_quality.h:3839-3968 runQualityDelta cx=17 ccx=18 in=2 churn=264 amp=370 | std::optional<int> runQualityDelta( const MainDispatch& d )
src/verbs_quality.h:1409-1444 refuseForeignAckSelection
src/verbs_quality.h:3372-3402 computeQdReport
src/verbs_quality.h:2482-2507 ackNothingToAccept
src/quality.h kAcksFile
src/verbs_quality.h:3097-3125 writeAcceptedAcks
src/verbs_quality.h DeltaBasis
src/quality.h staleAcksXml
src/verbs_quality.h inspectDirtyBaselinePin
src/quality.h:11986-11999 writeAckRecords
src/quality.h IdentityHealing
src/verbs_quality.h emitQdVerdict
src/verbs_quality.h QdPartition
src/verbs_quality.h:3299-3313 QdReport
src/verbs_quality.h emitQdJsonDocument
… [97 more display lines; full output is 9999 bytes on 117 raw line(s)]
</tail>
<!-- FULL LEGEND (every definition): this call with the legend=last flag -->
<!-- sigs rseq=1: a row with no r= has the previous row's r= plus 1 -->
<!-- sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/> (a space between), then tab-separated k=v are its other attributes; 'P:L-E N k=v.. | SIG' is <d p=P l=L e=E n=N k=v..>SIG</d>; values are unescaped; a line starting with &lt; is the row verbatim; est_tokens= may price the element form: an upper bound -->
</ctx>
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `./build/ripwire . --safe-delete=rankGraphTeleport`

*"Can I delete this?" — callers + transitive impact + every use site + how much of the radius is tested, composed in ONE call; risk= names what was found, never a verdict.*

**wall time: 1.80s**

`````
<!-- ripwire safe-delete schema=ripwire.safe-delete/v1: can sym= go, a READ never a verdict: callers= impact_reaches= uses= tested_self= risk=; <c n= p= amb=>; radius_tested= non-tests of impact_reaches= an indexed test reaches, radius_untested= the rest; t= p= its tower-front match's kind and file:line; defs= matched; ambiguous_callers= callers with a call split over several defs; dead_code_candidate=1 only at defs=1 with no caller, for a t=fn with a body, outside .h/.hpp/.hh/.hxx, whose signature spells static (0 never means in use). window: shown= capped= (capped=1 cut). counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. amb=K: K calls split over several defs. c sites_at=: its leaf-name calls not proven elsewhere, as [file:]line (p=: def line, default file); not proof each binds. -->
<safe-delete schema="ripwire.safe-delete/v1" sym="rankGraphTeleport" t="fn" p="src/graph.h:12538" defs="1" callers="7" ambiguous_callers="2" impact_reaches="104" uses="9" tested_self="0" radius_tested="0" radius_untested="104" dead_code_candidate="0" risk="untested-radius" shown="7" capped="0" graph … [line truncated: 91 more bytes on this line]
<c n="runEval" p="src/eval.h:171" sites_at="328" amb="4"/>
<c n="rankGraph" p="src/graph.h:12581" sites_at="12585"/>
<c n="anchoredLexicalRank" p="src/graph.h:13250" sites_at="13301"/>
<c n="churnDecayRanking" p="src/main.cpp:1473" sites_at="1487"/>
<c n="churnRankedGraph" p="src/main.cpp:1512" sites_at="1526 1527 1541"/>
<c n="runDefaultMap" p="src/main.cpp:1948" sites_at="2068" amb="10"/>
<c n="getIndex" p="src/mcpindex.h:1287" sites_at="1403"/>
</safe-delete>
`````

## `./build/ripwire . --safe-delete=DoesNotExist`

*Unknown-symbol refusal shape for --safe-delete.*

**exit code: 1** — **wall time: 1.91s**

`````
(empty)
`````

stderr:

`````
ripwire: --safe-delete symbol not found: DoesNotExist (note: the lexical definition scan stopped at its budget, 4096 files or 16 MiB, before reading every file, so this miss is not proof the bytes define nothing; --grep=DoesNotExist lists its text uses)
`````

## `./build/ripwire . --handoff`

*The continuation packet for the NEXT session: <verified> disk truth (branch/sha, changed symbols, blast radius, tests) + <heuristic> labeled suggestions. Recorded against a CLEAN tree.*

**wall time: 11.93s**

`````
<!-- ripwire handoff schema=ripwire.handoff/v1: continuation packet for the NEXT session: <verified changed= blast_files=>, <tests n=>, <heuristic n= candidates=>, <note>, <doc p=>. window: capped= (capped=1 cut). est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. branch=/subject=: the checked out branch and HEAD commit subject; gitok=0: the git diff probe failed, changed counts are floors. cochange_window=/cochange_commits=: the git window the cochange rows were mined in and the commits it held (0: could not look). doc s=: lexical score of that plan/design doc for the branch+subject query. note target=/txt=: a committed notes row on this work (symbol id or path) and its text; a suggestion. -->
<handoff schema="ripwire.handoff/v1" at="2d6423b14" root="." branch="integration/train-072-r" subject="quality ack: similarRunsByKey keeps 4 params (the row 730d896db reasoned about but never wrote to the ledger)" gitok="1" est_tokens="880">
<verified changed="0" blast_files="0">
<tests n="0">
</tests>
</verified>
<heuristic n="6" candidates="318" capped="1" cochange_window="18mo@HEAD" cochange_commits="9398">
<note target="src/infra/Diagnostics.h" txt="ASSUME_NO_ALIAS is an optimizer fact in release (separate_storage) only where the compiler consumes it: clang 18+ by default, LLVM 17/AppleClang 16 via the CMake -mllvm flag (scalars only), GCC never (debug check only); never on two members of one object;  … [line truncated: 57 more bytes on this line]
<note target="test/manifestcheck.sh" txt="README.md&apos;s single &apos;&lt;N&gt; gate scripts&apos; claim (~line 1305) is NOT enforced — the derived-vs-stated sibling loop here covers docs/EVALS.md only. It drifted 407→451 unnoticed (fixed 2026-08-23). To close: grep both files (&apos;file:line … [line truncated: 47 more bytes on this line]
<doc p="CHANGELOG.md" s="13.293"/>
<doc p="docs/COMMANDS.md" s="11.828"/>
<doc p="changelog.d/stale-ack-fold.md" s="10.437"/>
<doc p="skills/ripwire-quality-bar/loop.md" s="9.806"/>
</heuristic>
</handoff>
`````

## `./build/ripwire . --handoff --token-budget=1200`

*The same packet under a hard ceiling: heuristic rows drop tail-first (withheld= disclosed), verified rows never drop.*

**wall time: 9.78s**

`````
<!-- ripwire handoff schema=ripwire.handoff/v1: continuation packet for the NEXT session: <verified changed= blast_files=>, <tests n=>, <heuristic n= candidates=>, <note>, <doc p=>. window: capped= (capped=1 cut). est_tokens=: price as emitted (an upper bound under compact). over_ceiling=1: budget not met. withheld=: rows the budget cut. at=: commit+dirty+shallow. root=: p= relative to it. branch=/subject=: the checked out branch and HEAD commit subject; gitok=0: the git diff probe failed, changed counts are floors. cochange_window=/cochange_commits=: the git window the cochange rows were mined in and the commits it held (0: could not look). note target=/txt=: a committed notes row on this work (symbol id or path) and its text; a suggestion. budget=: the token-budget cap this packet was fitted to; est_tokens= prices what it delivers. withheld_rows=N: heuristic rows the budget dropped (withheld=1 says so); verified rows are never dropped. -->
<handoff schema="ripwire.handoff/v1" at="2d6423b14" root="." branch="integration/train-072-r" subject="quality ack: similarRunsByKey keeps 4 params (the row 730d896db reasoned about but never wrote to the ledger)" gitok="1" budget="1200" withheld="1" withheld_rows="4" est_tokens="904" over_ceiling=" … [line truncated: 3 more bytes on this line]
<verified changed="0" blast_files="0">
<tests n="0">
</tests>
</verified>
<heuristic n="2" candidates="318" capped="1" cochange_window="18mo@HEAD" cochange_commits="9398">
<note target="src/infra/Diagnostics.h" txt="ASSUME_NO_ALIAS is an optimizer fact in release (separate_storage) only where the compiler consumes it: clang 18+ by default, LLVM 17/AppleClang 16 via the CMake -mllvm flag (scalars only), GCC never (debug check only); never on two members of one object;  … [line truncated: 57 more bytes on this line]
<note target="test/manifestcheck.sh" txt="README.md&apos;s single &apos;&lt;N&gt; gate scripts&apos; claim (~line 1305) is NOT enforced — the derived-vs-stated sibling loop here covers docs/EVALS.md only. It drifted 407→451 unnoticed (fixed 2026-08-23). To close: grep both files (&apos;file:line … [line truncated: 47 more bytes on this line]
</heuristic>
</handoff>
`````

## `./build/ripwire . --skipped`

*WHY a file is not in the index (oversize / excluded / unsupported-ext / gitignored) and which indexed files it cannot vouch for (degraded-parse, minified-suspect), plus the per-language census.*

**wall time: 1.67s**

`````
<ctx schema="ripwire.skipped/v1">
<!-- ripwire skipped schema=ripwire.skipped/v1: why the index lacks a file <f p= why= bytes= limit= ext=>; indexed but unvouched <h p= why= err= err_ratio=>; <lang> census. root=: p= relative to it. indexed=N: the map's files=; indexed= + oversize= + excluded= + ignored= = every file the crawl enumerated. oversize=N: files dropped for exceeding a size ceiling (row limit= names which). excluded=N: files dropped by an exclude substring you passed. unsupported_ext=N: source/text files no grammar reads; binary assets and excluded/ignored files not counted. excluded_dirs=N: subtrees an exclude pruned; their files are UNKNOWN, not zero, and in no count here. pruned_dirs=N: subtrees pruned by built-in policy (vendor/build, CMakeCache.txt dirs); contents UNKNOWN. ignored=/ignored_dirs=: files / subtrees git ignore rules hid (else indexed); subtree contents UNKNOWN. ignore_mode=: git (rules applied), off (no-ignore flag), unavailable/root-ignored (not consulted, full walk). degraded_parse=/minified_suspect=: counts of the h rows of each why=; those files stay indexed. unmeasured=N: indexed files never parsed (doc pass, binary sniff, nest guard, read error); not health-counted. max_file_size=B: the effective per-file size ceiling in bytes (the max-file-size flag raises it). json_ceiling=/yaml_ceiling=: fixed .json/.yaml byte ceilings the max-file-size flag does NOT raise. ws_freq=R: whitespace share of the leading 4096 bytes; under 0.070 = minified-suspect (never under 256 B). x=/files=: an unindexed extension and its file count (full list; the map's unindexed= is the top 6). files=/symbols=: per language, files with its symbols (FLOOR: symbol-less files uncounted) / symbols (exact). lang n=: a language this build extracted symbols from; files=/symbols= its counts. -->
<!-- why=extent-suspect on an <h> row = the file holds extent_suspect_syms= definitions whose extent, scope or kind FAILED a containment check (the map and bundle rows carry the reasons as extent_suspect=: name, head, scope, error); joined to the parse-health reasons comma-separated, and rowed even when the parse itself is clean. extent_suspect_files= on the root counts such rows. Nothing is dropped. -->
<!-- why=macro-blanked on an <h> row = this file's symbols come from a SECOND parse. Its first parse held error bytes, so macro_blanked= semicolon-less ALL-CAPS function-like macro invocations, each alone on its line directly inside a class/struct/union body (a shape the C-family grammars misread as a field missing its semicolon, letting one body swallow what follows it), were replaced by spaces with every offset and line unchanged, and that re-parse was adopted because it held STRICTLY FEWER error bytes; names, spans and bodies still read the original bytes. err=, err_ratio= and degraded-parse on such a row describe the ADOPTED parse: a row without degraded-parse parsed clean once blanked. A blanked invocation stays a use of the macro name for the uses verb (role=type, as the unrepaired parse recorded it) but is no call edge, and identifiers inside its parentheses are not recorded. macro_blanked_files= on the root counts such rows. Nothing is dropped. -->
<!-- why=use-bounds-blanked on an <h> row = this Rust file's symbols come from a SECOND parse. Its first parse held error bytes, so use_bounds_blanked= precise-capturing bounds (a use<..> list on an impl Trait, which this build's Rust grammar predates) were replaced by spaces with every offset and line unchanged, and that re-parse was adopted because it held STRICTLY FEWER error bytes; names, spans and bodies still read the original bytes. A use<..> list names only generic parameters and lifetimes already in scope, so no definition, call or type use is lost. err=, err_ratio= and degraded-parse on such a row describe the ADOPTED parse. use_bounds_blanked_files= on the root counts such rows. Nothing is dropped. -->
<skipped indexed="5324" oversize="15" excluded="0" unsupported_ext="445" excluded_dirs="0" pruned_dirs="6" ignored="0" ignored_dirs="0" ignore_mode="git" degraded_parse="229" minified_suspect="10" extent_suspect_files="4" macro_blanked_files="7" use_bounds_blanked_files="2" unmeasured="42" max_file_ … [line truncated: 68 more bytes on this line]
<f p="bench/locbench/full560.json" why="oversize" bytes="679702" limit="262144"/>
<f p="bench/locbench/results/r1_anchorhop/heldout_baseline_release.json" why="oversize" bytes="365776" limit="262144"/>
<f p="bench/locbench/results/r1_anchorhop/heldout_candidate_release.json" why="oversize" bytes="365761" limit="262144"/>
<f p="bench/locbench/results/r3_pathtok/heldout_baseline.json" why="oversize" bytes="440937" limit="262144"/>
<f p="bench/locbench/results/r3_pathtok/heldout_candidate_w3.json" why="oversize" bytes="440925" limit="262144"/>
<f p="bench/locbench/results/r3_pathtok/train_w0.json" why="oversize" bytes="342194" limit="262144"/>
<f p="bench/locbench/results/r3_pathtok/train_w1.json" why="oversize" bytes="342123" limit="262144"/>
<f p="bench/locbench/results/r3_pathtok/train_w2.json" why="oversize" bytes="342117" limit="262144"/>
<f p="bench/locbench/results/r3_pathtok/train_w3.json" why="oversize" bytes="342138" limit="262144"/>
<f p="bench/locbench/results/r4_siblift/train_1x1.json" why="oversize" bytes="342197" limit="262144"/>
<f p="bench/locbench/results/r4_siblift/train_1x2.json" why="oversize" bytes="342194" limit="262144"/>
<f p="bench/locbench/results/r4_siblift/train_2x1.json" why="oversize" bytes="342187" limit="262144"/>
<f p="bench/locbench/results/r4_siblift/train_2x2.json" why="oversize" bytes="342210" limit="262144"/>
<f p="bench/locbench/results/r4_siblift/train_base.json" why="oversize" bytes="342194" limit="262144"/>
<f p="bench/locbench/results/vt2_pooling_freestat/vt2_train_base.json" why="oversize" bytes="342396" limit="262144"/>
<f p=".clang-tidy-baseline.txt" why="unsupported-ext" bytes="143562" ext=".txt"/>
<f p=".github/pargates-load-timing.txt" why="unsupported-ext" bytes="1614" ext=".txt"/>
<f p="CMakeLists.txt" why="unsupported-ext" bytes="119341" ext=".txt"/>
<f p="bench/agentloop/editsuite/expected/i1/stats.py.expected" why="unsupported-ext" bytes="603" ext=".expected"/>
<f p="bench/agentloop/editsuite/expected/i2/matrix.cpp.expected" why="unsupported-ext" bytes="973" ext=".expected"/>
<f p="bench/agentloop/editsuite/expected/i3/text.py.expected" why="unsupported-ext" bytes="338" ext=".expected"/>
<f p="bench/agentloop/editsuite/expected/p1/geometry.cpp.expected" why="unsupported-ext" bytes="723" ext=".expected"/>
<f p="bench/agentloop/editsuite/expected/p2/stats.py.expected" why="unsupported-ext" bytes="575" ext=".expected"/>
<f p="bench/agentloop/editsuite/expected/p2/text.py.expected" why="unsupported-ext" bytes="312" ext=".expected"/>
… [741 more display lines; full output is 77238 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --no-ignore --top-k=3`

*Crawl paths the repo's own .gitignore covers (default honours it and discloses ignored_files=/ignored_dirs= only when it dropped anything — this repo's crawl drops nothing, so the header is identical to the default map's; --skipped's ignore_mode= says which rule applied).*

**wall time: 5.00s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=5324 symbols=53440 edges=55370 shown=3 est_tokens=4585 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="4585" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<inv listed="3" unlisted="5321">
<entry p="scripts/changelog_assemble.py" n="main">
<c n="repoRoot"/>
<c n="fragmentNames"/>
<c n="check"/>
<c n="assembledEntries"/>
<c n="release"/>
</entry>
<entry p="scripts/merge_resolve.py" n="main">
<c n="generator_constants"/>
<c n="git"/>
<c n="parse"/>
<c n="reshape_sides"/>
… [88 more display lines; full output is 11399 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --no-stable --top-k=3`

*--no-stable outside --mcp: what the flag does (or says) when there is no stable-by-default ordering to opt out of.*

**wall time: 2.77s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=5324 symbols=53440 edges=55370 shown=3 est_tokens=4585 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="4585" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<inv listed="3" unlisted="5321">
<entry p="scripts/changelog_assemble.py" n="main">
<c n="repoRoot"/>
<c n="fragmentNames"/>
<c n="check"/>
<c n="assembledEntries"/>
<c n="release"/>
</entry>
<entry p="scripts/merge_resolve.py" n="main">
<c n="generator_constants"/>
<c n="git"/>
<c n="parse"/>
<c n="reshape_sides"/>
… [88 more display lines; full output is 11399 bytes on 1 raw line(s)]
`````

stderr:

`````
ripwire: --no-stable is read only by --mcp/--listen (it opts out of the stable ordering the server turns on) — it changed nothing here; the CLI map orders important-first unless you pass --order=stable
`````

## `./build/ripwire . --run-trace="cat <scratch>/aux/asan_trace_now.txt; exit 1"`

*EXEC-MODE --from-trace: run a command, and on a non-zero exit map its captured output onto indexed symbols in the same call — the whole fix-loop entry. ripwire exits 4 here because the wrapped command failed, which is the signal, not an incident.*

**exit code: 4** — **wall time: 2.11s**

`````
<ctx schema="ripwire.from-trace/v1" task="run-trace: cat <scratch>/aux/asan_trace_now.txt; exit 1" next="--slice=@src/pagerank.cpp:79" est_tokens="2203">
<!-- ripwire from-trace schema=ripwire.from-trace/v1: trace frames mapped to indexed symbols, innermost first; the innermost in-corpus body included. window: shown= total= capped= (capped=1 cut). est_tokens=: price as emitted (an upper bound under compact). <d r=N>: rank N in this ranking, rows in r= order. <d cx= ccx=>: cyclomatic/cognitive complexity. <d in=N>: N callers in the index (absent: not measured). sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. next=: the one pasteable follow-up. task=: the trace source this bundle maps, verbatim (a file path, stdin, or an MCP label). src=/format=: the trace read and its dominant frame format, python|asan|node|compiler|generic. frame_lines=/parsed=: frame-shaped input lines / those yielding a path:line; the rest matched no format. in_corpus=: parsed frames in indexed files; always suspects= + merged= + unresolved=. suspects=/merged=/unresolved=: frame rows / folded into a claimed symbol / unresolved rows (indexed file, no def). skipped=N: frames outside every root, listed as skipped rows, never ranked. rank=N: frame order, innermost in-corpus first; p= is the trace's own path:line, defs are sigs l=. resolved_by=name|line: bound by the frame's own name, else by the def enclosing its line. innermost=1: the innermost in-corpus frame (rank 1); its full body is served. run exit=: the command's OWN exit code; signal=: the signal that killed it; timed_out=1: the timeout_s= cap did. run duration_ms=: wall clock, MEASURED, not deterministic; timeout_s=: the cap it ran under. run lines=: non-empty captured lines; bytes=: the whole capture; dropped_bytes=: middle bytes the cap dropped. lines view=tail: the last shown= of total= output lines; view=relevant: shown= of relevant= error/frame-shaped ones. lines relevant=N: captured lines that are error-marked or frame-shaped; the relevant view picks from these. frame n= t=: the bound symbol's name and kind (fn|cls|...); d, b and c n=: a ranked row's, a body's, a callee's name. -->
<!-- ledger: budget=7500 bytes (allowance 9583 bytes = ceiling + the single-entry overshoot a whole first signature costs) -->
<run exit="1" duration_ms="449" timeout_s="600" lines="9" bytes="807"/>
<lines view="relevant" shown="7" relevant="7" total="9">
<![CDATA[AddressSanitizer:DEADLYSIGNAL
==41337==ERROR: AddressSanitizer: SEGV on unknown address 0x000000000018 (pc 0x000102f4a1c8 bp 0x00016d2f1a40 sp 0x00016d2f19e0 T0)
    #0 0x102f4a1c8 in rw::(anonymous namespace)::probabilityMass(std::span<double const, 18446744073709551615ul>) src/pagerank.cpp:79
    #1 0x102f3e884 in rw::pageRankDouble(rw::sparseCsr<float> const&, std::span<double const, 18446744073709551615ul>, std::span<double const, 18446744073709551615ul>, std::span<double, 18446744073709551615ul>, rw::PageRankConfig) src/pagerank.cpp:102
    #2 0x102e11f30 in runDefaultMap(MainDispatch const&) src/main.cpp:1950
    #3 0x102e01a44 in main src/main.cpp:5070
    #4 0x1a2b3c0dc in start+0x9dc (dyld:arm64e+0x60dc)]]>
</lines>
<trace src="run-trace: cat <scratch>/aux/asan_trace_now.txt; exit 1" format="asan" frame_lines="5" parsed="4" in_corpus="4" skipped="0" merged="0" unresolved="0" suspects="4">
<frame rank="1" n="probabilityMass" t="fn" p="src/pagerank.cpp:79" resolved_by="name" innermost="1"/>
<frame rank="2" n="pageRankDouble" t="fn" p="src/pagerank.cpp:102" resolved_by="name"/>
<frame rank="3" n="runDefaultMap" t="fn" p="src/main.cpp:1950" resolved_by="name"/>
<frame rank="4" n="main" t="fn" p="src/main.cpp:5070" resolved_by="name"/>
</trace>
<sigs>
<d l="77" n="probabilityMass" p="src/pagerank.cpp" cx="3" ccx="3" in="1" r="1" next="--expand=src/pagerank.cpp:probabilityMass">double probabilityMass( std::span&lt;const double&gt; values ) noexcept</d>
<d l="99" n="pageRankDouble" sc="rw" p="src/pagerank.cpp" cx="19" ccx="34" in="2" r="2">
<doc>The PageRank power iteration itself — the numeric kernel every ranked document&apos;s order comes from. Each round: gather rank along in-edges (rank / weighted out-degree), spread dangling mass back thro</doc>PageRankRun pageRankDouble( const sparseCsr&lt;float&gt;&amp; inEdges, std::span&lt; … [line truncated: 133 more bytes on this line]
<d l="1948" n="runDefaultMap" p="src/main.cpp" cx="204" ccx="278" in="2" r="3">int runDefaultMap( const MainDispatch&amp; d )</d>
<d l="5068" n="main" p="src/main.cpp" cx="15" ccx="12" in="0" r="4">int main( int argc, char** argv )</d>
</sigs>
<bodies shown="1" total="1" capped="0">
<b t="fn" l="77" p="src/pagerank.cpp" n="probabilityMass">
<![CDATA[double probabilityMass( std::span<const double> values ) noexcept
{
… [13 more display lines; full output is 5504 bytes on 21 raw line(s)]
`````

## `./build/ripwire . --run-trace="true"`

*A command that exits 0: a minimal success record (exit, measured duration, disclosed output tail) and NO bundle — nothing failed, nothing to map.*

**wall time: 2.30s**

`````
<ctx schema="ripwire.from-trace/v1" task="run-trace: true">
<!-- ripwire from-trace schema=ripwire.from-trace/v1: trace frames mapped to indexed symbols, innermost first; the innermost in-corpus body included. task=: the trace source this bundle maps, verbatim (a file path, stdin, or an MCP label). run exit=: the command's OWN exit code; signal=: the signal that killed it; timed_out=1: the timeout_s= cap did. run duration_ms=: wall clock, MEASURED, not deterministic; timeout_s=: the cap it ran under. run lines=: non-empty captured lines; bytes=: the whole capture; dropped_bytes=: middle bytes the cap dropped. -->
<run exit="0" duration_ms="364" timeout_s="600" lines="0" bytes="0"/>
</ctx>
`````

## `./build/ripwire . --run-trace="sleep 30" --run-timeout=2`

*A command still running at the cap: its process group is killed and the run reports timed_out=1 — an honest timeout, never an empty success.*

**exit code: 4** — **wall time: 4.36s**

`````
<ctx schema="ripwire.from-trace/v1" task="run-trace: sleep 30">
<!-- ripwire from-trace schema=ripwire.from-trace/v1: trace frames mapped to indexed symbols, innermost first; the innermost in-corpus body included. task=: the trace source this bundle maps, verbatim (a file path, stdin, or an MCP label). run duration_ms=: wall clock, MEASURED, not deterministic; timeout_s=: the cap it ran under. run lines=: non-empty captured lines; bytes=: the whole capture; dropped_bytes=: middle bytes the cap dropped. run frames=0: the command FAILED but its output carried no mappable frame, so no bundle follows. -->
<run timed_out="1" signal="9" duration_ms="2003" timeout_s="2" lines="0" bytes="0" frames="0"/>
</ctx>
`````

stderr:

`````
ripwire: --run-trace: TIMEOUT — the command exceeded the 2 s cap; its process group was killed
`````

## `./build/ripwire . --run-timeout=5`

*--run-timeout alone is refused loudly (it only modifies --run-trace).*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --run-timeout=SECONDS modifies --run-trace — pass it too (e.g. ripwire <dir> --run-trace="make -j" --run-timeout=60)
`````


---

# assess quality — the wider lens family

## `./build/ripwire . --quality-panel`

*THE single wide-angle quality read: six families in one pass, an eligible/ranked shortlist rather than a firehose.*

**wall time: 19.63s**

`````
<!-- ripwire quality-panel schema=ripwire.quality-panel/v1: every quality family in ONE report, ranked by distinct families fired: <s p= n= fam= of= fired= join=>; bar_*= thresholds. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). at=: commit+dirty+shallow. root=: p= relative to it. preset=: strict (5 stable families, cut 2), default (6, cut 2), lenient (6, cut 1); selects, never weights. families=6: evidence families: structural lexical confusion historical colocation state. enabled=/enabled_n=: the families this preset COUNTS, and how many. cut=N: distinct enabled families that must fire for a row to rank. cut_reachable=0: cut= exceeds the evaluable families (of=); a corpus fact, never a clean bill of health. eligible=N: functions/methods with a body; ranked= + below_cut= + no_family= = eligible=, always. ranked=N: rows that met the cut (total=); only shown= print, page with offset=. below_cut=N: fired at least one enabled family, but fewer than cut=. no_family=N: no enabled family fired; unavailable= families were never measured. bar_ccx=/bar_loc=/bar_nest=/bar_params=: absolute bars: cognitive complexity, lines, nesting, params. rcut=/rmeasured=: readability decile width (rrank= under it fires) / functions measured. hcut=/hranked=: file churn decile width / files with an in-window commit (hranked=0 voids historical). window=: the git churn window hrank= and churn= are counted over (RELATIVE to this corpus). ccut=/cranked=: colocation decile width / functions reading any outside definition (0 voids it). cfiles=/cscope=: files the confusion atom rules read / eligible symbols in them. lscope=N: symbols the lexical naming rules read. sfiles=/sscope=: files the state lens reads / symbols in them. cells=N: non-local mutable cells the state lens found. tested_scope=N: symbols an indexed test reaches; at 0 no row can carry join=deep+untested. deep_untested=N: rows carrying join=deep+untested across the WHOLE set, not just this page. e f=: the fired family this evidence row belongs to. counted=1: this preset counts the family toward fam=; 0 = fired, not counted. why=: the measurements that crossed (rule*N fired N times; hrank=/churn= are the file's, inherited). -->
<quality_panel schema="ripwire.quality-panel/v1" preset="default" families="6" enabled="structural,lexical,confusion,historical,colocation,state" enabled_n="6" cut="2" cut_reachable="1" eligible="29819" ranked="1622" below_cut="9880" no_family="18317" bar_ccx="15" bar_loc="60" bar_nest="4" bar_param … [line truncated: 335 more bytes on this line]
<s p="src/gitmine.h:2361" n="addRootFilesToGitPathIndex" fam="4" of="6" fired="structural,lexical,confusion,historical">
<e f="structural" counted="1" why="ccx=25 ev=6"/>
<e f="lexical" counted="1" why="naming-wordy"/>
<e f="confusion" counted="1" why="atom-embedded-crement*2"/>
<e f="historical" counted="1" why="hrank=32 churn=130"/>
</s>
<s p="src/graph.h:11188" n="buildGraph" fam="4" of="6" fired="structural,confusion,historical,colocation">
<e f="structural" counted="1" why="ccx=382 loc=1301 nest=5 humps=7 deep=21 ev=72 rrank=4"/>
<e f="confusion" counted="1" why="atom-embedded-crement*2"/>
<e f="historical" counted="1" why="hrank=7 churn=784"/>
<e f="colocation" counted="1" why="crank=4"/>
</s>
<s p="src/graphlegend.h:689" n="callHierarchyLegendOpen" fam="4" of="6" fired="structural,lexical,confusion,historical">
<e f="structural" counted="1" why="params=5"/>
<e f="lexical" counted="1" why="naming-confusable"/>
<e f="confusion" counted="1" why="atom-nested-ternary"/>
<e f="historical" counted="1" why="hrank=19 churn=278"/>
</s>
<s p="src/graphlegend.h:893" n="declinedSitesLegend" fam="4" of="6" fired="structural,lexical,confusion,historical">
<e f="structural" counted="1" why="ccx=24 ev=2"/>
<e f="lexical" counted="1" why="naming-confusable"/>
<e f="confusion" counted="1" why="atom-nested-ternary*4"/>
<e f="historical" counted="1" why="hrank=19 churn=278"/>
</s>
<s p="src/ingest.cpp:431" n="ingest" fam="4" of="6" fired="structural,historical,colocation,state">
<e f="structural" counted="1" why="ccx=41 loc=309 params=8 ev=3"/>
<e f="historical" counted="1" why="hrank=22 churn=251"/>
<e f="colocation" counted="1" why="crank=16"/>
… [189 more display lines; full output is 15527 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --biggest-first --limit=8`

*Per-function size ranking, largest Halstead volume/token entropy/lines first — a size proxy, not a readability order (withdrawn, docs/EVALS.md §8) — a RANKING lens, not a grade.*

**wall time: 4.33s**

`````
<!-- ripwire readability schema=ripwire.readability/v1: Posnett/Hindle/Devanbu lens, largest Halstead volume first (a size proxy): <fn p= n= lines= toks= ops= vocab= vol= ent= posnett=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). root=: p= relative to it. functions=N: functions and methods measured (bodyless declarations are not). -->
<readability schema="ripwire.readability/v1" functions="29819" shown="8" capped="1" total="29819" has_more="1" next_offset="8" offset="0" limit="8" root=".">
<fn p="src/verbs_for.h:3913" n="runForLensPass" lines="2033" toks="12870" ops="7869" vocab="963" vol="127559.6" ent="6.62" posnett="0.000"/>
<fn p="src/resolveworker.h:1379" n="resolveRange" lines="1994" toks="11329" ops="7276" vocab="734" vol="107848.0" ent="6.50" posnett="0.000"/>
<fn p="src/mcp.h:1157" n="dispatchMcpLine" lines="1904" toks="9652" ops="6131" vocab="854" vol="93992.1" ent="6.59" posnett="0.000"/>
<fn p="src/main.cpp:5483" n="dispatchMainBody" lines="1674" toks="8656" ops="5527" vocab="801" vol="83492.8" ent="6.46" posnett="0.000"/>
<fn p="src/graph.h:11188" n="buildGraph" lines="1301" toks="8643" ops="5364" vocab="697" vol="81633.3" ent="6.64" posnett="0.000"/>
<fn p="test/forbodyslotfix/src/c/render.c:7" n="render_screen" lines="176" toks="9485" ops="6322" vocab="181" vol="71136.0" ent="4.54" posnett="0.000"/>
<fn p="src/main.cpp:1948" n="runDefaultMap" lines="1202" toks="6253" ops="3842" vocab="536" vol="56690.3" ent="6.49" posnett="0.000"/>
<fn p="src/quality.h:15501" n="computeDelta" lines="944" toks="5456" ops="3445" vocab="443" vol="47964.6" ent="6.40" posnett="0.000"/>
</readability>
`````

## `./build/ripwire . --comment-coherence --limit=8`

*Functions WITH a doc comment, most name-restating first: c_coeff (high = the comment repeats the name) and cic (Jaccard of comment vs identifier vocabulary), both reported, never collapsed.*

**wall time: 3.58s**

`````
<!-- ripwire comment-coherence schema=ripwire.comment-coherence/v1: two comment/name content measures per documented function, most name-restating first: <fn p= n= c_coeff= cic=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). root=: p= relative to it. documented=N: functions with a doc comment, measured (the rows); a FLOOR when unreadable_files= shows. no_comment=N: eligible symbols with no measurable comment; UNAVAILABLE, never scored as zero. words=/restate=: comment word count (c_coeff= denominator, stopwords kept) / words matching a name word. c_terms=/i_terms=/shared=: comment term set / identifiers the body uses / overlap; cic= shared over union. -->
<comment_coherence schema="ripwire.comment-coherence/v1" documented="9415" no_comment="20404" shown="8" capped="1" total="9415" has_more="1" next_offset="8" offset="0" limit="8" root=".">
<fn p="src/infra/os.h:680" n="socket" c_coeff="1.000" words="1" restate="1" cic="0.000" c_terms="1" i_terms="5" shared="0"/>
<fn p="src/lsp.h:541" n="lspLocationJson" c_coeff="1.000" words="1" restate="1" cic="0.000" c_terms="1" i_terms="26" shared="0"/>
<fn p="src/query.h:303" n="sourceAll" c_coeff="1.000" words="1" restate="1" cic="0.000" c_terms="1" i_terms="12" shared="0"/>
<fn p="src/warmsnap.h:1154" n="recordTree" c_coeff="1.000" words="2" restate="2" cic="0.022" c_terms="2" i_terms="90" shared="2"/>
<fn p="src/warmsnap.h:1212" n="replayTree" c_coeff="1.000" words="2" restate="2" cic="0.027" c_terms="2" i_terms="73" shared="2"/>
<fn p="src/verbs_quality.h:4005" n="runDmm" c_coeff="1.000" words="1" restate="1" cic="0.029" c_terms="1" i_terms="35" shared="1"/>
<fn p="src/infra/dynamic_map.hpp:1955" n="erase_rec" c_coeff="1.000" words="1" restate="1" cic="0.048" c_terms="1" i_terms="21" shared="1"/>
<fn p="test/verify_os_win32_logic.cpp:249" n="WidePath: separators, the Git Bash drive spelling, and nothing else rewritten" c_coeff="1.000" words="2" restate="2" cic="0.133" c_terms="2" i_terms="15" shared="2"/>
</comment_coherence>
`````

## `./build/ripwire . --context-ratio --limit=8`

*The local-reasoning lens: to understand this symbol, how much must you know that is NOT in front of you (ent_ratio= edge share, read_ratio= token-weighted).*

**wall time: 4.65s**

`````
<!-- ripwire context-ratio schema=ripwire.context-ratio/v1: LOCAL-REASONING lens: the share of a unit's context outside its file: <s p= n= sites= ents_out= ent_ratio= read_ratio=>. window: total= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). syms_capped=/files_capped=/defs_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. root=: p= relative to it. units=N: symbols measured (the s row population). file_units=N: files measured (the f row population). defs_per_name_cap=N: most defs one name adds (lowest ids); defs_capped=1 = cut, ents=/rtok= floors. body_bytes_per_token=: the bytes-per-token rate rtok= is estimated at. shown_syms=N: symbol rows printed; the rest page with offset=next_offset. shown_files=N: file rows printed (fixed cap 40, not paged); files_capped=1 = rows dropped. ents=N: distinct in-corpus defs its reference sites resolve to, by name (a FLOOR). files=N: distinct files holding those defs (a FLOOR). files_out=N: of files=, those other than the unit's own file. rtok=N: est. tokens of every resolved def, what a reader must read. rtok_out=N: the part of rtok= defined outside the unit's own file. ext=N: referenced names with no in-corpus def; mostly locals/params, NOT external deps; in neither ratio. amb_names=N: referenced names with 2+ defs, each counted (per name; not the map's per-call amb=). ents=N: distinct in-corpus defs the file's sites resolve to (a FLOOR; a union, not the sum of s rows). files=N: distinct files holding those defs (a FLOOR). files_out=N: of files=, those other than this file. rtok=N: est. tokens of every resolved def, what a reader must read. rtok_out=N: the part of rtok= defined outside this file. ext=N: referenced names with no in-corpus def; mostly locals/params, NOT external deps; in neither ratio. amb_names=N: referenced names with 2+ defs, each counted (per name; not the map's per-call amb=). s t=: the unit's kind (fn|cls|...). -->
<contextratio schema="ripwire.context-ratio/v1" units="43991" file_units="4517" defs_per_name_cap="8" body_bytes_per_token="3.80" shown_syms="8" syms_capped="1" shown_files="40" files_capped="1" total="43991" has_more="1" next_offset="8" offset="0" limit="8" defs_capped="1" counts_floor="1" root="." … [line truncated: 1 more bytes on this line]
<s p="src/main.cpp:5483" n="dispatchMainBody" t="fn" sites="1286" ents="304" ents_out="272" ent_ratio="0.895" files="94" files_out="93" rtok="206515" rtok_out="167292" read_ratio="0.810" ext="139" amb_names="39"/>
<s p="src/resolveworker.h:191" n="ResolveRefs" t="cls" sites="49" ents="35" ents_out="34" ent_ratio="0.971" files="9" files_out="8" rtok="103606" rtok_out="102439" read_ratio="0.989" ext="1" amb_names="6"/>
<s p="src/mcp.h:1157" n="dispatchMcpLine" t="fn" sites="1378" ents="262" ents_out="237" ent_ratio="0.905" files="63" files_out="62" rtok="100582" rtok_out="95525" read_ratio="0.950" ext="174" amb_names="24"/>
<s p="src/legenddict.h:321" n="unqualifiedReadingId" t="fn" sites="17" ents="25" ents_out="23" ent_ratio="0.920" files="16" files_out="15" rtok="77053" rtok_out="77014" read_ratio="0.999" ext="0" amb_names="3"/>
<s p="src/verbs_for.h:3913" n="runForLensPass" t="fn" sites="2443" ents="351" ents_out="294" ent_ratio="0.838" files="105" files_out="104" rtok="89785" rtok_out="75217" read_ratio="0.838" ext="276" amb_names="28"/>
<s p="src/graph.h:10722" n="StdWrittenReceiverRule" t="cls" sites="14" ents="13" ents_out="11" ent_ratio="0.846" files="6" files_out="5" rtok="74541" rtok_out="74459" read_ratio="0.999" ext="4" amb_names="4"/>
<s p="src/graph.h:11188" n="buildGraph" t="fn" sites="1101" ents="273" ents_out="221" ent_ratio="0.810" files="69" files_out="68" rtok="79101" rtok_out="63523" read_ratio="0.803" ext="166" amb_names="35"/>
<s p="src/resolveworker.h:381" n="ResolveWorker" t="cls" sites="70" ents="35" ents_out="31" ent_ratio="0.886" files="13" files_out="12" rtok="56511" rtok_out="54525" read_ratio="0.965" ext="11" amb_names="9"/>
<f p="src/main.cpp" sites="4998" ents="760" ents_out="630" ent_ratio="0.829" files="177" files_out="176" rtok="423835" rtok_out="335068" read_ratio="0.791" ext="645" amb_names="84"/>
<f p="src/mcpverbs.h" sites="5919" ents="918" ents_out="825" ent_ratio="0.899" files="175" files_out="174" rtok="369501" rtok_out="292776" read_ratio="0.792" ext="736" amb_names="66"/>
<f p="src/graph.h" sites="13066" ents="1375" ents_out="762" ent_ratio="0.554" files="206" files_out="205" rtok="368983" rtok_out="239634" read_ratio="0.649" ext="1138" amb_names="159"/>
<f p="src/verbs_for.h" sites="6132" ents="839" ents_out="627" ent_ratio="0.747" files="191" files_out="190" rtok="315586" rtok_out="210727" read_ratio="0.668" ext="657" amb_names="68"/>
<f p="src/resolveworker.h" sites="3586" ents="580" ents_out="511" ent_ratio="0.881" files="119" files_out="118" rtok="254749" rtok_out="186804" read_ratio="0.733" ext="412" amb_names="81"/>
<f p="src/verbs_navigate.h" sites="4825" ents="698" ents_out="625" ent_ratio="0.895" files="142" files_out="141" rtok="166273" rtok_out="138557" read_ratio="0.833" ext="469" amb_names="52"/>
<f p="src/quality.h" sites="9411" ents="1270" ents_out="719" ent_ratio="0.566" files="220" files_out="219" rtok="233781" rtok_out="125112" read_ratio="0.535" ext="943" amb_names="141"/>
<f p="src/verbs_quality.h" sites="3256" ents="671" ents_out="474" ent_ratio="0.706" files="134" files_out="133" rtok="176282" rtok_out="117391" read_ratio="0.666" ext="272" amb_names="65"/>
<f p="src/mcp.h" sites="1939" ents="347" ents_out="291" ent_ratio="0.839" files="83" files_out="82" rtok="154935" rtok_out="104047" read_ratio="0.672" ext="247" amb_names="34"/>
<f p="src/legenddict.h" sites="1089" ents="266" ents_out="199" ent_ratio="0.748" files="67" files_out="66" rtok="110483" rtok_out="101137" read_ratio="0.915" ext="88" amb_names="31"/>
<f p="src/verbs_change.h" sites="1318" ents="284" ents_out="257" ent_ratio="0.905" files="83" files_out="82" rtok="91914" rtok_out="86331" read_ratio="0.939" ext="129" amb_names="32"/>
<f p="src/forpage.h" sites="1220" ents="273" ents_out="218" ent_ratio="0.799" files="90" files_out="89" rtok="82737" rtok_out="74685" read_ratio="0.903" ext="176" amb_names="32"/>
<f p="src/ingest_sidecap.h" sites="2028" ents="473" ents_out="353" ent_ratio="0.746" files="105" files_out="104" rtok="97795" rtok_out="70803" read_ratio="0.724" ext="248" amb_names="47"/>
<f p="src/mcpindex.h" sites="767" ents="278" ents_out="236" ent_ratio="0.849" files="79" files_out="78" rtok="77806" rtok_out="70061" read_ratio="0.900" ext="125" amb_names="46"/>
<f p="src/verbs_report.h" sites="4083" ents="387" ents_out="322" ent_ratio="0.832" files="98" files_out="97" rtok="87353" rtok_out="61075" read_ratio="0.699" ext="434" amb_names="37"/>
<f p="src/packtask.h" sites="2147" ents="370" ents_out="273" ent_ratio="0.738" files="87" files_out="86" rtok="86194" rtok_out="60504" read_ratio="0.702" ext="271" amb_names="40"/>
<f p="src/backhops.h" sites="1281" ents="390" ents_out="296" ent_ratio="0.759" files="105" files_out="104" rtok="73826" rtok_out="56229" read_ratio="0.762" ext="144" amb_names="66"/>
<f p="src/mcpserver.h" sites="448" ents="133" ents_out="118" ent_ratio="0.887" files="45" files_out="44" rtok="55228" rtok_out="52544" read_ratio="0.951" ext="64" amb_names="23"/>
<f p="src/serialize.h" sites="7644" ents="815" ents_out="439" ent_ratio="0.539" files="152" files_out="151" rtok="126136" rtok_out="49929" read_ratio="0.396" ext="730" amb_names="70"/>
<f p="src/ifacedispatch.h" sites="407" ents="168" ents_out="145" ent_ratio="0.863" files="56" files_out="55" rtok="55115" rtok_out="48884" read_ratio="0.887" ext="63" amb_names="26"/>
… [21 more display lines; full output is 11289 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --nonlocal-state --limit=8`

*Per function, the non-local MUTABLE state it can reach (transitively), most writes first — unsound by construction, and the legend says where.*

**wall time: 7.44s**

`````
<!-- ripwire nonlocal-state schema=ripwire.nonlocal-state/v1: per function, the non-local MUTABLE state it reaches: <fn p= n= writes= reads=> over <cell n= p= dir= via=> rows. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). cells_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. root=: p= relative to it. cells=N: mutable non-local cells found in the corpus (globals, statics, Python module globals; FLOOR). functions=N: functions reaching at least one cell, directly or via callees (all rows, before paging). direct_writes=/direct_reads=: the writes=/reads= cells this function's OWN body writes/reads. cells_total=N: distinct cells reached (read and written counts once); at most 12 cell rows print. at=/at_dir=: one own-body use site (may be more) and what own-body sites do (can be narrower than dir=). shown_cells=N: cell rows printed of cells_total= (cap 12); cells_capped=1 on the row is the cut. unanalyzed_langs=/unanalyzed_files=: indexed languages (and their files) this lens skips; NOT zero cells. -->
<nonlocal_state schema="ripwire.nonlocal-state/v1" cells="1315" functions="1980" shown="8" capped="1" total="1980" has_more="1" next_offset="8" offset="0" limit="8" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" unanalyzed_langs="c,go,rust,javascript,typescrip … [line truncated: 108 more bytes on this line]
<fn p="bench/bench_svector_wave.cpp:346" n="main" writes="8" reads="14" direct_writes="0" direct_reads="4" cells_total="14" shown_cells="12" cells_capped="1">
<cell n="kNames" p="bench/bench_svector_wave.cpp:98" dir="rw" at="bench/bench_svector_wave.cpp:358" at_dir="r"/>
<cell n="kPush" p="bench/bench_svector_wave.cpp:99" dir="rw" at="bench/bench_svector_wave.cpp:358" at_dir="r"/>
<cell n="kReads" p="bench/bench_svector_wave.cpp:100" dir="rw" at="bench/bench_svector_wave.cpp:358" at_dir="r"/>
<cell n="kSamples" p="bench/bench_svector_wave.cpp:101" dir="rw" at="bench/bench_svector_wave.cpp:358" at_dir="r"/>
<cell n="g_api" p="src/infra/profilePmc.h:140" dir="rw" via="ensure_thread_counting"/>
<cell n="g_keyOf" p="bench/bench_svector_wave.cpp:145" dir="rw" via="regenerate"/>
<cell n="g_perf" p="src/infra/profilePmc.h:289" dir="rw" via="ensure_thread_counting"/>
<cell n="g_readOf" p="bench/bench_svector_wave.cpp:146" dir="rw" via="regenerate"/>
<cell n="g_arm" p="bench/bench_svector_wave.cpp:65" dir="r" via="runArm"/>
<cell n="g_bytes" p="bench/bench_svector_wave.cpp:67" dir="r" via="runArm"/>
<cell n="g_count" p="bench/bench_svector_wave.cpp:66" dir="r" via="runArm"/>
<cell n="g_once" p="src/infra/profilePmc.h:290" dir="r" via="ensure_thread_counting"/>
</fn>
<fn p="bench/bench_svector_wave.cpp:295" n="sweep" writes="6" reads="13" direct_writes="4" direct_reads="1" cells_total="13" shown_cells="12" cells_capped="1">
<cell n="kNames" p="bench/bench_svector_wave.cpp:98" dir="rw" at="bench/bench_svector_wave.cpp:317" at_dir="w"/>
<cell n="kPush" p="bench/bench_svector_wave.cpp:99" dir="rw" at="bench/bench_svector_wave.cpp:318" at_dir="w"/>
<cell n="kReads" p="bench/bench_svector_wave.cpp:100" dir="rw" at="bench/bench_svector_wave.cpp:319" at_dir="rw"/>
<cell n="kSamples" p="bench/bench_svector_wave.cpp:101" dir="rw" at="bench/bench_svector_wave.cpp:313" at_dir="w"/>
<cell n="g_keyOf" p="bench/bench_svector_wave.cpp:145" dir="rw" via="regenerate"/>
<cell n="g_readOf" p="bench/bench_svector_wave.cpp:146" dir="rw" via="regenerate"/>
<cell n="g_api" p="src/infra/profilePmc.h:140" dir="r" via="read"/>
<cell n="g_arm" p="bench/bench_svector_wave.cpp:65" dir="r" via="runArm"/>
<cell n="g_bytes" p="bench/bench_svector_wave.cpp:67" dir="r" via="runArm"/>
<cell n="g_count" p="bench/bench_svector_wave.cpp:66" dir="r" via="runArm"/>
<cell n="g_perf" p="src/infra/profilePmc.h:289" dir="r" via="read"/>
<cell n="g_pool" p="bench/bench_svector_wave.cpp:144" dir="r" via="regenerate"/>
</fn>
… [60 more display lines; full output is 8927 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --ensemble --limit=8`

*The family join: per function, which of four orthogonal evidence families fire, ranked by how many agree.*

**wall time: 10.38s**

`````
<!-- ripwire ensemble schema=ripwire.ensemble/v1: four orthogonal evidence families joined, ranked by DISTINCT families fired (no composite score): <s p= n= fam= of= fired=>. window: total= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). syms_capped=/files_capped=: 1 = cut. at=: commit+dirty+shallow. root=: p= relative to it. eligible=N: functions and methods with a body, the denominator; ranked + no_family = eligible. no_family=N: eligible symbols where no family fired. bar_ccx=/bar_loc=/bar_nest=/bar_params=: absolute structural bars: cognitive cx, lines, nesting, params. rcut=N: ranks the worst readability decile covers (1 to 40); rrank= inside it fires structural. rmeasured=N: functions the readability lens measured. hcut=N: file ranks the worst churn decile covers (1 to 40); hrank= inside it fires historical. hranked=N: files with any in-window commit; 0 = historical family unavailable. cfiles=N: indexed files the confusion (atom) pack can read: C/C++/ObjC/CUDA. cscope=N: eligible symbols in those files; 0 = confusion family unavailable. lscope=N: eligible symbols in a language the naming pack reads; 0 = lexical family unavailable. shown_syms=N: symbol rows printed; the rest page with offset=next_offset. shown_files=N: file rows printed (fixed cap 20, not paged); files_capped=1 = rows dropped. e f=: the fired family: structural, lexical, confusion or historical. why=: the measurements that crossed, space separated; rule*N = that rule fired N times. top=: the file's most corroborated symbol (most families on one symbol). top_l=: that symbol's line. top_fam=N: families fired on top=, the stronger claim; file rows rank by it. union_fam=N: distinct families firing anywhere in the file (weaker: may be different symbols). union=: the names of those families. syms=N: symbols in the file where at least one family fired. families=N: evidence families joined; ranked=N: symbols at least one fired on; window=: the git span the historical family read. -->
<ensemble schema="ripwire.ensemble/v1" families="4" eligible="29819" ranked="10987" no_family="18832" bar_ccx="15" bar_loc="60" bar_nest="4" bar_params="5" rcut="40" rmeasured="29819" hcut="40" hranked="5324" window="12mo" cfiles="1305" cscope="16881" lscope="29819" shown_syms="8" syms_capped="1" sh … [line truncated: 120 more bytes on this line]
<s p="src/gitmine.h:2361" n="addRootFilesToGitPathIndex" fam="4" of="4" fired="structural,lexical,confusion,historical">
<e f="structural" why="ccx=25 ev=6"/>
<e f="lexical" why="naming-wordy"/>
<e f="confusion" why="atom-embedded-crement*2"/>
<e f="historical" why="hrank=32 churn=130"/>
</s>
<s p="src/graphlegend.h:689" n="callHierarchyLegendOpen" fam="4" of="4" fired="structural,lexical,confusion,historical">
<e f="structural" why="params=5"/>
<e f="lexical" why="naming-confusable"/>
<e f="confusion" why="atom-nested-ternary"/>
<e f="historical" why="hrank=19 churn=278"/>
</s>
<s p="src/graphlegend.h:893" n="declinedSitesLegend" fam="4" of="4" fired="structural,lexical,confusion,historical">
<e f="structural" why="ccx=24 ev=2"/>
<e f="lexical" why="naming-confusable"/>
<e f="confusion" why="atom-nested-ternary*4"/>
<e f="historical" why="hrank=19 churn=278"/>
</s>
<s p="src/resolve.h:9985" n="guardedBaseWalked" fam="4" of="4" fired="structural,lexical,confusion,historical">
<e f="structural" why="params=6 ev=6"/>
<e f="lexical" why="naming-confusable"/>
<e f="confusion" why="atom-embedded-crement"/>
<e f="historical" why="hrank=21 churn=257"/>
</s>
<s p="src/serialize.h:11524" n="packDeps" fam="4" of="4" fired="structural,lexical,confusion,historical">
<e f="structural" why="ccx=125 loc=360 nest=5 params=16 humps=4 deep=14 ev=5 rrank=19"/>
<e f="lexical" why="naming-confusable"/>
<e f="confusion" why="atom-nested-ternary"/>
… [38 more display lines; full output is 7660 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --field-affinity`

*The cache-locality lens over every aggregate: fields READ TOGETHER but declared FAR APART (split-line / straddle findings, Chilimbi separation weight) — advice only, never a rewrite.*

**wall time: 5.13s**

`````
<!-- ripwire field-affinity schema=ripwire.field-affinity/v1: fields read together but declared far apart vs 64-byte lines: <s n= p=> structs, <pair a= b= fns= dist=>, <finding k= f= g=>. window: shown= capped= (capped=1 cut). counts_floor=1: every count is a FLOOR, never a total. root=: p= relative to it. block=64: ASSUMED cache-line bytes; all geometry (dist= wt= ln= lines= findings) is against it. model=lp64-approx: sizes/offsets are the layout verb's LP64 standard-layout MODEL, not the real ABI. weighting=fanin-floor: w= sums 1 + fan-in per co-accessing fn; a reachability proxy, not a frequency. aggregates=N: C-family structs/classes the layout model located a body for (the scanned universe). files=N: C-family files declaring at least one struct/class the modelling pass visited. fns_scanned=N: C-family functions/methods with a readable body scanned for dot/arrow member accesses. accesses=N: member-access sites tied to one aggregate field (FLOOR: bare in-method names uncounted). amb_skipped=N: access sites REFUSED, not guessed: 2+ aggregates declare that field name; in no count here. structs=N: aggregates with 1+ attributed access; the top 20 by sepcost= print (shown=/capped=). findings=N: split-line + straddle findings over ALL structs=, not just the printed rows. min_fns=2: a pair fires split-line only when co-accessed by this many distinct functions. as_loops=N: for-loops the static advance-shape pass classified corpus-wide; report-only, never ranks. as_index=/as_chase=/as_mixed=/as_unknown=: as_loops= by advance shape (chase = pointer chase). agg=: the aggregate keyword (struct, class ...). modeled=1: layout model placed the fields; 0 = affinity only, no geometry, no finding (why= says why). fields=N: fields declared (before the touched-only filter). touched=N: fields with 1+ attributed access; at most 32 f rows print. pairs=N: co-accessed field pairs in all; at most 12 pair rows print (most fns= first). sepcost=: sum over measured pairs of fns x (1 - wt); the struct ranking key. findings=N: this struct's findings, every one printed. size=/align=/lines=: modeled sizeof, alignment, cache lines spanned (modeled=1 only). acc=N: member-access sites attributed to this field (FLOOR). sz=B: the field's modeled size in bytes (absent when the model could not size it). off=/ln=: modeled byte offset and its cache line (off/64); placed=0 instead when the model refused. w=: sum of 1 + fan-in over the co-accessing functions; a static reachability proxy, never a frequency. wt=: separation weight (64 - dist)/64, 0.00 = the two can never share a line; measured=0 instead when unplaced. wt=0.00: split-line fires only when the pair can never share a 64-byte line. w=: the split-line pair's 1 + fan-in weight sum (proxy); straddle rows carry none. off=/sz=/crosses=: straddle field offset, size, and the line its last byte lands on (lines start at off/64). fanin=N: this function's caller count (the w= proxy input). touched=N: distinct fields of this struct the function touches (named in f=); at most 8 fn rows of fns= print. scope=: the function's PROFILE_SCOPE description (first 120 chars), a counter to confirm with. scopes=N: distinct PROFILE_SCOPEs among the co-accessing functions (the scope children). status=: instrumented (a scope exists to measure) or uninstrumented (no witness yet). counter=: the hardware counter to compare across the two layouts. hint=: how to add the missing instrumentation (uninstrumented only). as_stem_ambiguous=/as_stem_unowned=/as_stem_nonptr=: chase names REFUSED - 2+ owners / no owner / owner type has no pointer marker. -->
<fieldaffinity schema="ripwire.field-affinity/v1" block="64" model="lp64-approx" counts_floor="1" weighting="fanin-floor" aggregates="3612" files="714" fns_scanned="18118" accesses="17951" amb_skipped="62955" structs="1330" shown="20" capped="1" findings="897" min_fns="2" as_loops="5306" as_index="1 … [line truncated: 78 more bytes on this line]
<s n="Graph" p="src/graph.h" l="107" agg="struct" modeled="1" fields="49" touched="26" fns="170" pairs="321" sepcost="831.25" findings="249" size="1560" align="8" lines="25">
<f n="inEdges" acc="158" fns="71" sz="48" off="0" ln="0"/>
<f n="wOutDeg" acc="43" fns="36" sz="24" off="48" ln="0"/>
<f n="outVals" acc="9" fns="6" sz="24" off="120" ln="1"/>
<f n="outAnchorMiss" acc="30" fns="19" sz="24" off="192" ln="3"/>
<f n="scipDocsSeen" acc="1" fns="1" sz="8" off="216" ln="3"/>
<f n="scipEdgesPinned" acc="1" fns="1" sz="8" off="224" ln="3"/>
<f n="baseOutsideClauses" acc="13" fns="8" sz="24" off="280" ln="4"/>
<f n="rubyMainMixins" acc="5" fns="5" sz="24" off="304" ln="4"/>
<f n="unindexedFiles" acc="8" fns="8" sz="8" off="424" ln="6"/>
<f n="rubyBasesUnscoped" acc="7" fns="7" sz="8" off="432" ln="6"/>
<f n="importAdj" acc="7" fns="5" sz="48" off="440" ln="6"/>
<f n="declinedListCand" acc="19" fns="13" sz="24" off="576" ln="9"/>
<f n="declinedListCallCount" acc="18" fns="8" sz="24" off="600" ln="9"/>
<f n="declinedSiteCaller" acc="30" fns="17" sz="24" off="624" ln="9"/>
<f n="declinedSiteList" acc="22" fns="16" sz="24" off="648" ln="10"/>
<f n="declinedSiteRef" acc="29" fns="15" sz="24" off="672" ln="10"/>
<f n="declinedSiteKind" acc="10" fns="7" sz="24" off="696" ln="10"/>
<f n="declinedSiteBound" acc="5" fns="4" sz="24" off="720" ln="11"/>
<f n="gateDeclinedTarget" acc="8" fns="4" sz="24" off="744" ln="11"/>
<f n="localityKey" acc="5" fns="3" sz="24" off="960" ln="15"/>
<f n="canonId" acc="89" fns="32" sz="24" off="984" ln="15"/>
<f n="composeEdges" acc="32" fns="9" sz="24" off="1008" ln="15"/>
<f n="routeEdges" acc="22" fns="6" sz="24" off="1032" ln="16"/>
<f n="bindLabel" acc="8" fns="5" sz="24" off="1056" ln="16"/>
<f n="unrankedNodeCount" acc="5" fns="5" sz="4" off="1080" ln="16"/>
<f n="priorWeight" acc="12" fns="5" sz="24" off="1088" ln="17"/>
<pair a="inEdges" b="wOutDeg" fns="19" w="19" dist="48" wt="0.25"/>
… [1351 more display lines; full output is 125117 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --field-affinity=Symbol`

*The same lens narrowed to ONE struct — the one --layout=Symbol shows the offsets for.*

**wall time: 5.03s**

`````
<!-- ripwire field-affinity schema=ripwire.field-affinity/v1: fields read together but declared far apart vs 64-byte lines: <s n= p=> structs, <pair a= b= fns= dist=>, <finding k= f= g=>. window: shown= capped= (capped=1 cut). counts_floor=1: every count is a FLOOR, never a total. root=: p= relative to it. sym=: the struct asked for; only its own fields and pairs are reported. block=64: ASSUMED cache-line bytes; all geometry (dist= wt= ln= lines= findings) is against it. model=lp64-approx: sizes/offsets are the layout verb's LP64 standard-layout MODEL, not the real ABI. weighting=fanin-floor: w= sums 1 + fan-in per co-accessing fn; a reachability proxy, not a frequency. aggregates=N: C-family structs/classes the layout model located a body for (the scanned universe). files=N: C-family files declaring at least one struct/class the modelling pass visited. fns_scanned=N: C-family functions/methods with a readable body scanned for dot/arrow member accesses. accesses=N: member-access sites tied to one aggregate field (FLOOR: bare in-method names uncounted). amb_skipped=N: access sites REFUSED, not guessed: 2+ aggregates declare that field name; in no count here. structs=N: aggregates with 1+ attributed access; the top 20 by sepcost= print (shown=/capped=). findings=N: split-line + straddle findings over ALL structs=, not just the printed rows. min_fns=2: a pair fires split-line only when co-accessed by this many distinct functions. as_loops=N: for-loops the static advance-shape pass classified corpus-wide; report-only, never ranks. as_index=/as_chase=/as_mixed=/as_unknown=: as_loops= by advance shape (chase = pointer chase). agg=: the aggregate keyword (struct, class ...). modeled=1: layout model placed the fields; 0 = affinity only, no geometry, no finding (why= says why). fields=N: fields declared (before the touched-only filter). touched=N: fields with 1+ attributed access; at most 32 f rows print. pairs=N: co-accessed field pairs in all; at most 12 pair rows print (most fns= first). sepcost=: sum over measured pairs of fns x (1 - wt); the struct ranking key. findings=N: this struct's findings, every one printed. size=/align=/lines=: modeled sizeof, alignment, cache lines spanned (modeled=1 only). acc=N: member-access sites attributed to this field (FLOOR). sz=B: the field's modeled size in bytes (absent when the model could not size it). off=/ln=: modeled byte offset and its cache line (off/64); placed=0 instead when the model refused. fanin=N: this function's caller count (the w= proxy input). touched=N: distinct fields of this struct the function touches (named in f=); at most 8 fn rows of fns= print. scopes=N: distinct PROFILE_SCOPEs among the co-accessing functions (the scope children). status=: instrumented (a scope exists to measure) or uninstrumented (no witness yet). counter=: the hardware counter to compare across the two layouts. as_stem_ambiguous=/as_stem_unowned=/as_stem_nonptr=: chase names REFUSED - 2+ owners / no owner / owner type has no pointer marker. -->
<fieldaffinity schema="ripwire.field-affinity/v1" block="64" model="lp64-approx" counts_floor="1" weighting="fanin-floor" aggregates="3612" files="714" fns_scanned="18118" accesses="17951" amb_skipped="62955" structs="1" shown="1" capped="0" findings="0" min_fns="2" as_loops="5306" as_index="10" as_ … [line truncated: 85 more bytes on this line]
<s n="Symbol" p="src/model.h" l="919" agg="struct" modeled="1" fields="31" touched="1" fns="15" pairs="0" sepcost="0.00" findings="0" size="112" align="8" lines="2">
<f n="fnLocal" acc="15" fns="15" sz="1" off="62" ln="0"/>
<fn n="fileDefsInLineOrder" p="src/forfilepage.h" l="418" fanin="0" touched="1" f="fnLocal"/>
<fn n="renderForFilePage" p="src/forfilepage.h" l="616" fanin="0" touched="1" f="fnLocal"/>
<fn n="applyFileSubjectLift" p="src/forfilepage.h" l="722" fanin="0" touched="1" f="fnLocal"/>
<fn n="receiverOf" p="src/forselfhook.h" l="928" fanin="0" touched="1" f="fnLocal"/>
<fn n="withTaskNamedMembers" p="src/forselfhook.h" l="1044" fanin="0" touched="1" f="fnLocal"/>
<fn n="coneDefsOf" p="src/forselfhook.h" l="1101" fanin="0" touched="1" f="fnLocal"/>
<fn n="renderForSelfHooks" p="src/forselfhook.h" l="1292" fanin="0" touched="1" f="fnLocal"/>
<fn n="localDefOutOfReach" p="src/graph.h" l="2103" fanin="0" touched="1" f="fnLocal"/>
<validate scopes="2" status="instrumented" counter="l1d-cache-misses">
<scope n="buildGraph/3a: hedge ladder (ladderProves over one call&apos;s candidates)"/>
<scope n="ingest/build-model: lex stats CSR + file signatures (B0)"/>
</validate>
</s>
</fieldaffinity>
`````

## `./build/ripwire . --naming-consistency --limit=8`

*The corpus's OWN case-convention vote per (language, kind) group; off-convention names get a mechanical propose= (a suggestion, never a blind rename).*

**wall time: 1.91s**

`````
<!-- ripwire naming-consistency schema=ripwire.naming-consistency/v1: the corpus's case-convention vote per (language, kind): <g lang= kind= style= agree= total=>, <f p= n= propose=> outliers. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). root=: p= relative to it. component_exempt=N: PascalCase .tsx/.jsx functions (read as JSX components by extension alone), kept out of voting and flagging. groups=N: (language, kind) groups with at least one styled name. candidates=N: multi-token styled names scanned. decided=N: groups whose leading style cleared both the sample and agreement floors. flagged=N: off-convention names in decided groups (the f rows). g why=insufficient-sample|no-clear-convention: which bar a style=UNAVAILABLE group missed. -->
<naming-consistency schema="ripwire.naming-consistency/v1" groups="32" candidates="23227" decided="10" flagged="883" component_exempt="8" shown="8" capped="1" total="883" has_more="1" next_offset="8" offset="0" limit="8" root=".">
<g lang="cpp" kind="fn" style="camel" agree="13165" total="13829"/>
<g lang="cpp" kind="var" style="camel" agree="3021" total="3042"/>
<g lang="py" kind="fn" style="snake" agree="1599" total="1662"/>
<g lang="py" kind="var" style="UNAVAILABLE" why="no-clear-convention" total="612"/>
<g lang="ts" kind="fn" style="UNAVAILABLE" why="no-clear-convention" total="406"/>
<g lang="ts" kind="var" style="UNAVAILABLE" why="insufficient-sample" total="5"/>
<g lang="go" kind="fn" style="UNAVAILABLE" why="no-clear-convention" total="114"/>
<g lang="go" kind="var" style="UNAVAILABLE" why="insufficient-sample" total="13"/>
<g lang="rs" kind="fn" style="snake" agree="314" total="325"/>
<g lang="rs" kind="var" style="UNAVAILABLE" why="insufficient-sample" total="14"/>
<g lang="swift" kind="fn" style="UNAVAILABLE" why="no-clear-convention" total="50"/>
<g lang="swift" kind="var" style="UNAVAILABLE" why="insufficient-sample" total="17"/>
<g lang="objc" kind="fn" style="UNAVAILABLE" why="insufficient-sample" total="18"/>
<g lang="js" kind="fn" style="camel" agree="182" total="185"/>
<g lang="js" kind="var" style="UNAVAILABLE" why="insufficient-sample" total="3"/>
<g lang="sh" kind="fn" style="UNAVAILABLE" why="no-clear-convention" total="1879"/>
<g lang="java" kind="fn" style="camel" agree="112" total="112"/>
<g lang="java" kind="var" style="UNAVAILABLE" why="insufficient-sample" total="1"/>
<g lang="rb" kind="fn" style="snake" agree="55" total="55"/>
<g lang="rb" kind="var" style="UNAVAILABLE" why="insufficient-sample" total="17"/>
<g lang="cs" kind="fn" style="pascal" agree="39" total="39"/>
<g lang="cs" kind="var" style="UNAVAILABLE" why="insufficient-sample" total="3"/>
<g lang="c" kind="fn" style="UNAVAILABLE" why="no-clear-convention" total="511"/>
<g lang="c" kind="var" style="UNAVAILABLE" why="no-clear-convention" total="20"/>
<g lang="php" kind="fn" style="UNAVAILABLE" why="insufficient-sample" total="9"/>
<g lang="php" kind="var" style="UNAVAILABLE" why="insufficient-sample" total="1"/>
<g lang="lua" kind="fn" style="UNAVAILABLE" why="insufficient-sample" total="15"/>
<g lang="ex" kind="fn" style="snake" agree="23" total="23"/>
… [13 more display lines; full output is 4436 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --naming-calibration`

*Score the naming-* rules against this repo's own rename history: proxy=old/(old+new) per rule, 0.50 = chance; read pairs= (sample size) first.*

**wall time: 38.93s**

`````
<!-- ripwire naming-calibration schema=ripwire.naming-calibration/v1: naming lint rules scored against this repo's OWN rename history (a noisy proxy): <r n= old= new= fired= proxy=>. at=: commit+dirty+shallow. probed=0: no history to mine, nothing scored (r= says why); 1 = the git walk ran. pairs=N: labelled rename pairs that survived the join, the SAMPLE SIZE; a small one means nothing. candidates=N: raw substitutions mined from the patch stream before the join; FLOOR when truncated=1. commits=N: non-merge commits walked (the walk stops at 40000). hunks=N: diff hunks with content on both sides. wide_hunks=N: hunks DROPPED for exceeding the 24-line per-side pairing cap; never mined. drop_old_alive=N: candidates dropped: the old spelling is still an indexed name. drop_new_absent=N: candidates dropped: the new spelling is no eligible indexed symbol at HEAD. drop_ambiguous=N: candidates dropped: a name on both sides of several (split, rework, revert). drop_old_skipped=N: candidates dropped: the lens skips the old spelling, no rule could fire. scope=group-rule: the rule judges co-visible names, which one pair cannot evidence; unscored, not 0/0. o=/n=: one labelled pair's old (abandoned) and new (chosen) spelling. sup=N: distinct hunks that showed this substitution. p at=: path:line of the symbol the pair joined to, not a commit (the root at= is). old_fires=: rules that fired on the old spelling; absent when none. new_fires=: rules that fired on the new spelling; absent when none. -->
<naming-calibration schema="ripwire.naming-calibration/v1" probed="1" pairs="244" candidates="3905" commits="8822" hunks="182859" wide_hunks="1852" drop_old_alive="1158" drop_new_absent="2249" drop_ambiguous="254" drop_old_skipped="0" at="2d6423b14">
<r n="naming-short" old="2" new="4" fired="6" proxy="0.333"/>
<r n="naming-wordy" old="2" new="1" fired="3" proxy="0.667"/>
<r n="naming-series" scope="group-rule"/>
<r n="naming-underscore" old="0" new="0" fired="0"/>
<r n="naming-case" old="0" new="1" fired="1" proxy="0.000"/>
<r n="naming-predicate" old="0" new="0" fired="0"/>
<r n="naming-setter" old="0" new="0" fired="0"/>
<r n="naming-confusable" scope="group-rule"/>
<!-- 4 rename rows withheld: the project's own rebrand, which names a private pre-release identifier -->
<p o="DEGRADED_PATH_ALERT" n="DISCLOSE" sup="330" at="./test/showcase_coverage_check.py:154"/>
<p o="InRepoImportCounter" n="ImportResolver" sup="1" at="./src/resolve.h:4843"/>
<p o="LABELS" n="labels" sup="1" at="./test/slrank/judge.py:64"/>
<p o="LexTfTable" n="LexMatchTfTable" sup="3" at="./src/lexical.h:792"/>
<p o="RunEval" n="DriveEval" sup="2" at="./test/attribmultideffix/cpp/eval_user.cc:4"/>
<p o="RunPiece" n="DrivePiece" sup="3" at="./test/attribmultideffix/cpp/piece_user.cc:4"/>
<p o="Rust" n="Go" sup="1" at="./test/fnslotcpp/src/twin_a.cc:1" new_fires="naming-short"/>
<p o="Subtoken" n="Member" sup="1" at="./test/callformfix/csharp/Main.cs:9"/>
<p o="TTCA" n="answer" sup="1" at="./src/gitcallmemo.h:233"/>
<p o="_famBIsFamily" n="_famBKind" sup="1" at="./test/showcase_capture.py:569"/>
<p o="above" n="below" sup="1" at="./scripts/pgocorpus.py:58"/>
<p o="answerWords" n="answerTokens" sup="1" at="./src/forfilesyms.h:249"/>
<p o="appendSubjectGraphVerb" n="appendSubjectGraphVerbBlock" sup="4" at="./src/verbs_for.h:3766"/>
<p o="atomicWriteQSnap" n="atomicWriteFile" sup="4" at="./src/quality.h:6120"/>
<p o="bindOrder" n="keyed" sup="2" at="./test/slrank/judge.py:84"/>
<p o="bodyOwnerClimb" n="adoptBodyOwnerOrTypeUse" sup="2" at="./src/ingest_sidecap.h:2505" new_fires="naming-wordy"/>
… [225 more display lines; full output is 21251 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --lint --naming-locals`

*The opt-in --lint modifier: naming predicates over LOCAL variable names too, C/C++ only, only inside functions already past a size/complexity gate.*

**wall time: 6.38s**

`````
<!-- ripwire lint schema=ripwire.lint/v1: AST-only checks, facts not gates: <rule name= count= shown_rows= rows_capped= count_capped=> of <f rule= p= in=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). findings_capped=/rows_capped=/count_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. root=: p= relative to it. next=: the one pasteable follow-up. findings=N: findings over the printed rules; a floor when findings_capped=1. findings_next=: the call counting the floored rules' rest (count_capped=1 rules only, 10x per-rule budget). zero_rules n= ran= inert=: the n rules that found nothing; ran= matched none here, inert= no language here. f rows run most important first: authored, then tool/vendored/generated/minified files; error, warn, info; source, then tests; PageRank place; path:line. -->
<lint schema="ripwire.lint/v1" findings="11841" shown="145" capped="1" total="11841" has_more="1" next_offset="145" offset="0" limit="0" counts_floor="1" findings_capped="1" findings_next="--lint --naming-locals --lint-select=magic-number --lint-max-per-rule=50000" naming_locals="1" root="." next="- … [line truncated: 36 more bytes on this line]
<rule name="c-style-cast" count="825" shown_rows="142" rows_capped="1"/>
<rule name="goto" count="17" shown_rows="0" rows_capped="1"/>
<rule name="do-while" count="25" shown_rows="0" rows_capped="1"/>
<rule name="unsafe-c-fn" count="2" shown_rows="2" rows_capped="0"/>
<rule name="typedef-over-using" count="50" shown_rows="0" rows_capped="1"/>
<rule name="magic-number" count="378" shown_rows="0" rows_capped="1" count_capped="1"/>
<rule name="empty-catch" count="1" shown_rows="0" rows_capped="1"/>
<rule name="self-assign" count="3" shown_rows="1" rows_capped="1"/>
<rule name="large-function" count="408" shown_rows="0" rows_capped="1"/>
<rule name="deep-nesting" count="617" shown_rows="0" rows_capped="1"/>
<rule name="inconsistent-return" count="3" shown_rows="0" rows_capped="1"/>
<rule name="unreachable-code" count="5" shown_rows="0" rows_capped="1"/>
<rule name="naming-short" count="4603" shown_rows="0" rows_capped="1"/>
<rule name="naming-wordy" count="219" shown_rows="0" rows_capped="1"/>
<rule name="naming-series" count="1235" shown_rows="0" rows_capped="1"/>
<rule name="naming-underscore" count="2" shown_rows="0" rows_capped="1"/>
<rule name="naming-case" count="144" shown_rows="0" rows_capped="1"/>
<rule name="naming-predicate" count="1" shown_rows="0" rows_capped="1"/>
<rule name="naming-setter" count="5" shown_rows="0" rows_capped="1"/>
<rule name="naming-confusable" count="1284" shown_rows="0" rows_capped="1"/>
<rule name="atom-comma-operator" count="5" shown_rows="0" rows_capped="1"/>
<rule name="atom-embedded-crement" count="284" shown_rows="0" rows_capped="1"/>
<rule name="atom-assign-as-value" count="115" shown_rows="0" rows_capped="1"/>
<rule name="atom-nested-ternary" count="465" shown_rows="0" rows_capped="1"/>
<rule name="atom-implicit-predicate" count="3" shown_rows="0" rows_capped="1"/>
<rule name="atom-octal-literal" count="47" shown_rows="0" rows_capped="1"/>
<rule name="cache-node-container" count="59" shown_rows="0" rows_capped="1"/>
<rule name="cache-vector-of-raw-ptr" count="190" shown_rows="0" rows_capped="1"/>
… [153 more display lines; full output is 18960 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --lint-catalog`

*The built-in rule registry — one row per rule with sev=/category=/rationale/lang=/since=; no corpus needed.*

**wall time: 1.89s**

`````
<!-- ripwire lint-catalog schema=ripwire.lint-catalog/v1: the built-in lint rule registry: <rule name= sev= cat= lang= since=>. rules=N: rules in the built-in registry, one rule row each, never cut. -->
<lintcatalog schema="ripwire.lint-catalog/v1" rules="39">
<rule name="c-style-cast" sev="warn" cat="style" lang="cpp,c,objc,java,cs" since="v0.1.0">a C-style cast — cppcoreguidelines-pro-type-cstyle-cast prefers the explicit static_cast/const_cast/reinterpret_cast</rule>
<rule name="goto" sev="warn" cat="control-flow" lang="cpp,c,objc,go,cs" since="v0.1.0">a goto statement — cppcoreguidelines-avoid-goto</rule>
<rule name="do-while" sev="info" cat="style" lang="cpp,c,objc,ts,js,swift,java,cs" since="v0.1.0">a do/while loop shape (on Swift, its do/catch block shares the same grammar node and also matches)</rule>
<rule name="unsafe-c-fn" sev="error" cat="security" lang="cpp,c,objc,ts,js,go,rs" since="v0.1.0">a call to an unbounded C string function (strcpy/strcat/sprintf/gets)</rule>
<rule name="weak-crypto" sev="error" cat="security" lang="cpp,c,objc,ts,js,go,rs" since="v0.1.0">a call to a broken hash or cipher (MD5/SHA1/MD4/RC4)</rule>
<rule name="redundant-parens" sev="info" cat="style" lang="cpp,c,objc,py,ts,js,go,rs,java,cs" since="v0.1.0">a doubly-parenthesized expression — readability-redundant-parentheses</rule>
<rule name="suspicious-semicolon" sev="warn" cat="correctness" lang="cpp,c,objc" since="v0.1.0">an if-body that is just `;` — bugprone-suspicious-semicolon</rule>
<rule name="typedef-over-using" sev="info" cat="style" lang="cpp,c,objc" since="v0.1.0">a C-style typedef struct/union where `using` is preferred</rule>
<rule name="magic-number" sev="info" cat="maintainability" lang="cpp,c,objc" since="v0.1.0">a non-trivial numeric literal inside a function body, outside a const/constexpr init</rule>
<rule name="empty-catch" sev="warn" cat="error-masking" lang="cpp,c,objc" since="v0.1.0">a catch block with an empty body</rule>
<rule name="self-assign" sev="warn" cat="correctness" lang="cpp,c,objc,ts,js,rs,java,cs" since="v0.1.0">x = x — almost always a copy-paste bug</rule>
<rule name="large-function" sev="info" cat="maintainability" lang="cpp,c" since="v0.1.0">a function body over 80 lines</rule>
<rule name="deep-nesting" sev="info" cat="maintainability" lang="cpp,c" since="v0.1.0">brace nesting depth over 4 inside a function body</rule>
<rule name="inconsistent-return" sev="info" cat="maintainability" lang="cpp,c" since="v0.1.0">a bare `return;` mixed with a value-returning return in the same function</rule>
<rule name="unreachable-code" sev="warn" cat="correctness" lang="cpp,c,objc,py,ts,js,go,java,cs" since="v0.1.0">a statement after an unconditional return/break/continue/throw/raise in the same block</rule>
<rule name="naming-short" sev="info" cat="naming" lang="cpp,c,objc,py,ts,js,go,rs,swift,java,cs,rb,sh,php,lua,ex,dart,kt,gd,clj" since="v0.2.2">a 1-2 letter Function/Method/Var name — visible far beyond any tiny scope [Beniamini/Hofmeister]</rule>
<rule name="naming-wordy" sev="info" cat="naming" lang="cpp,c,objc,py,ts,js,go,rs,swift,java,cs,rb,sh,php,lua,ex,dart,kt,gd,clj" since="v0.2.2">more than 5 words in one name; a k or C-family g_/m_/s_ marker prefix is not a word [Butler; AlSuhaibani]</rule>
<rule name="naming-series" sev="info" cat="naming" lang="cpp,c,objc,py,ts,js,go,rs,swift,java,cs,rb,sh,php,lua,ex,dart,kt,gd,clj" since="v0.2.2">foo1/foo2/... digit-suffix siblings sharing a base name in one scope [Butler]</rule>
<rule name="naming-underscore" sev="info" cat="naming" lang="cpp,c,objc,py,ts,js,go,rs,swift,java,cs,rb,sh,php,lua,ex,dart,kt,gd,clj" since="v0.2.2">internal consecutive underscores, or a C-family reserved __x/_X form [Butler]</rule>
<rule name="naming-case" sev="info" cat="naming" lang="cpp,c,objc,py,ts,js,go,rs,swift,java,cs,rb,sh,php,lua,ex,dart,kt,gd,clj" since="v0.2.2">snake_case and camelCase mixed inside one name [Butler]</rule>
<rule name="naming-predicate" sev="info" cat="naming" lang="cpp,c,objc,py,ts,js,go,rs,swift,java,cs,rb,sh,php,lua,ex,dart,kt,gd,clj" since="v0.2.2">an is/has/can/should/was-prefixed name whose KNOWN return type is not bool-like [LAPD A2]</rule>
<rule name="naming-setter" sev="info" cat="naming" lang="cpp,c,objc,py,ts,js,go,rs,swift,java,cs,rb,sh,php,lua,ex,dart,kt,gd,clj" since="v0.2.2">a set-prefixed name whose KNOWN return type is not void-like [LAPD A3]</rule>
<rule name="naming-confusable" sev="info" cat="naming" lang="cpp,c,objc,py,ts,js,go,rs,swift,java,cs,rb,sh,php,lua,ex,dart,kt,gd,clj" since="v0.2.2">a co-visible pair within edit distance &lt;=2, reordered tokens, or a bare/digit-suffixed twin [Namesake]</rule>
<rule name="naming-uninformative" sev="info" cat="naming" lang="cpp,c,objc,py,ts,js,go,rs,swift,java,cs,rb,sh,php,lua,ex,dart,kt,gd,clj" since="v0.2.2">every split subtoken is corpus-ubiquitous (BM25 idf) on a body past the size floor — fires only at the low end [Sparck Jones 1972]</rule>
<rule name="atom-comma-operator" sev="info" cat="readability" lang="cpp,c,objc" since="v0.2.2">the comma operator inside an expression (never a for-header comma) [Gopstein FSE 2017]</rule>
<rule name="atom-embedded-crement" sev="info" cat="readability" lang="cpp,c,objc" since="v0.2.2">++/-- evaluated inside a larger expression (never a whole statement) [Gopstein FSE 2017]</rule>
<rule name="atom-assign-as-value" sev="info" cat="readability" lang="cpp,c,objc" since="v0.2.2">an assignment whose VALUE is consumed (a condition, an argument, ...) [Gopstein FSE 2017]</rule>
<rule name="atom-nested-ternary" sev="info" cat="readability" lang="cpp,c,objc" since="v0.2.2">a conditional expression inside a conditional expression [Gopstein FSE 2017]</rule>
… [12 more display lines; full output is 7847 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --legend-dict`

*The session legend dictionary the MCP server serves as ripwire://legend-dict/full — one definition per line, headed by its dictv= version; no corpus needed. =roster lists the completeness attributes it defines.*

`````
ripwire legend dictionary ripwire.dict/v1 dictv=ee86eb1996add82b entries=1476
<about legend="ref" dict= dictv=>: this LAST child is only the legend pointer; the root keeps every attribute it carries inline, unchanged (schema=, each count, cut and floor); rows follow it; legend="ref": a definition is sent once per session (this dictionary's core, or the first answer that needs … [line truncated: 80 more bytes on this line]
schema=ripwire.KEY/v1: the line ripwire.KEY/v1 below reads the answer's rows
window: shown= total= capped= has_more= next_offset= offset= limit= page a list (capped=1 cut; next_offset= pastes as offset=)
X_capped= (any attribute ending _capped): 1 = cut
under ref, est_tokens= and over_ceiling= price the answer with its inline legend: an upper bound
under ref, a <g n= p=> group of n <= 8 runner-less rows prints as its n single rows, each run_unknown=1
ripwire.map/v1 <r>: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data
ripwire.map-diff/v1 <r>: the ranked map anchored at at=: what the diff touched, the map's row vocabulary
ripwire.metrics/v1 <r>: the ranked map with per-symbol metrics
ripwire.around/v1 <r>: call neighbourhood of of=: depth= hops, fanout= kept per hop; absent rows lie outside that boundary
ripwire.query/v1 <r>: lexical-rank map for the query term, the map's row vocabulary
ripwire.pack-signatures/v1 <ctx>: the ranked map plus <sigs><d l= n= sc= pure=> signature rows
ripwire.pack-top-n/v1 <ctx>: the ranked map plus <src p=> bodies of the top-N symbols
ripwire.skipped/v1 <ctx>: why the index lacks a file <f p= why= bytes= limit= ext=>; indexed but unvouched <h p= why= err= err_ratio=>; <lang> census
ripwire.notes/v1 <ctx>: field notes by target: <target id= dangling=> holds <note d= sha= branch=>; the kept count comment: notes= rows, targets= <target> rows, dangling= targets matching nothing indexed (listed, surfaced nowhere)
ripwire.lego/v1 <ctx>: ONE interface/base type: <iface n= p= defs= implementors=>, its <m> method contract, every implementor
ripwire.expand/v1 <ctx>: full bodies: <bodies shown= total= capped=> of <b t= l= p= n= sibs= sibs_total= sibs_capped= inc=>; <calls><c n= l= p=> resolved callees (p= when not the b's file)
ripwire.expand-file/v1 <ctx>: the file's own text: <src p= sym=>
ripwire.candidate-page/v1 <sigs>: budgeted-bundle candidate page: a resumable window over the ranked candidate set the bundle cuts, for task= under budget_tokens=, one tier per page, ranks global across pages
ripwire.pack-task/v1 <ctx>: one-call task bundle for task= under budget_tokens=: <sigs>
<d n= sc= l= e= p=> ranking (the for head) > <bodies>
<b t= n= p= l=> the ONE key body, with <calls>
<c n= l= p=> callees; <bn t= n= p= l= next=> a candidate not served (next= its expand); shown=/total= count SERVED bodies; bodyless= have no body at all > <callers>
<s rel=caller> its 1-hop callers (of_top=1) > notes > <tests>
<test p= run=> (run= when derivable) > <tail>
<t p= sym=> file-grain rows, weaker than ranked: total= positive-score files, next= the file page from the first row unprinted
ripwire.from-trace/v1 <ctx>: trace frames mapped to indexed symbols, innermost first; the innermost in-corpus body included
ripwire.exemplar/v1 <ctx>: the best-in-class instance of kind= for the task, chosen by role: <exemplar n= p= in= ccx= tested=>, <bodies><b> to imitate
ripwire.pack-task/v1 <ctx-partitions>: N minimally overlapping agent bundles carved along call-graph communities plus one shared core; each <bundle> wraps a <ctx>; bundle role=core|partition i= symbols= modules= bytes= tokens=: one agent's ctx, symbols= ids assigned, bytes= its size; tokens= = est_t … [line truncated: 503 more bytes on this line]
… [1399 more display lines; full output is 181023 bytes on 1423 raw line(s)]
`````

## `./build/ripwire . --lint --lint-select=cache-`

*Run ONLY one rule family; the root carries selected="K of N" so a filtered zero is never confusable with an unfiltered one.*

**wall time: 5.63s**

`````
<!-- ripwire lint schema=ripwire.lint/v1: AST-only checks, facts not gates: <rule name= count= shown_rows= rows_capped= count_capped=> of <f rule= p= in=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). rows_capped=: 1 = cut. root=: p= relative to it. next=: the one pasteable follow-up. findings=N: findings over the printed rules; a floor when findings_capped=1. f rows run most important first: authored, then tool/vendored/generated/minified files; error, warn, info; source, then tests; PageRank place; path:line. -->
<lint schema="ripwire.lint/v1" findings="1095" shown="134" capped="1" total="1095" has_more="1" next_offset="134" offset="0" limit="0" selected="8 of 39" select="cache-" root="." next="--lint --lint-select=cache- --offset=134">
<rule name="cache-node-container" count="59" shown_rows="12" rows_capped="1"/>
<rule name="cache-vector-of-raw-ptr" count="190" shown_rows="21" rows_capped="1"/>
<rule name="cache-vector-of-indirect" count="346" shown_rows="52" rows_capped="1"/>
<rule name="cache-heap-alloc-in-loop" count="7" shown_rows="0" rows_capped="1"/>
<rule name="cache-pointer-chase-loop" count="8" shown_rows="0" rows_capped="1"/>
<rule name="cache-gather-subscript" count="460" shown_rows="49" rows_capped="1"/>
<rule name="cache-shared-ptr-by-value" count="22" shown_rows="0" rows_capped="1"/>
<rule name="cache-manual-prefetch" count="3" shown_rows="0" rows_capped="1"/>
<f rule="cache-node-container" p="src/model.h:48" in="HashMap">unordered_map</f>
<f rule="cache-node-container" p="src/model.h:49" in="HashSet">unordered_set</f>
<f rule="cache-node-container" p="src/model.h:51" in="HashMap">map</f>
<f rule="cache-node-container" p="src/model.h:52" in="HashSet">set</f>
<f rule="cache-gather-subscript" p="src/serialize.h:1729" in="estimateTokens">ing.symbols[ outTargets[e] ]</f>
<f rule="cache-gather-subscript" p="src/serialize.h:1846" in="perDefinitionRows">groups[ memberGroup[i] ]</f>
<f rule="cache-gather-subscript" p="src/serialize.h:1858" in="perDefinitionRows">rowOfGroup[ memberGroup[i] ]</f>
<f rule="cache-gather-subscript" p="src/serialize.h:2185" in="codeFirstKeep">isKept[ keptSections[ keptSections.size() - 1 - s ] ]</f>
<f rule="cache-gather-subscript" p="src/serialize.h:2186" in="codeFirstKeep">isKept[ excludedCode[ s ] ]</f>
<f rule="cache-vector-of-indirect" p="src/serialize.h:2287" in="addMapStemRows">vector&lt;std::vector&lt;NodeId&gt;&gt;</f>
<f rule="cache-gather-subscript" p="src/serialize.h:2301" in="addMapStemRows">slotOf[ fileOrder[i] ]</f>
<f rule="cache-gather-subscript" p="src/serialize.h:2313" in="addMapStemRows">ing.files[ fileOrder[slot] ]</f>
<f rule="cache-gather-subscript" p="src/serialize.h:2350" in="addMapStemRows">buckets[ fileOrder[slot] ]</f>
<f rule="cache-vector-of-indirect" p="src/serialize.h:2373" in="pickMapStemRows">vector&lt;std::vector&lt;NodeId&gt;&gt;</f>
<f rule="cache-vector-of-indirect" p="src/serialize.h:2385" in="pickMapStemRows">vector&lt;std::vector&lt;NodeId&gt;&gt;</f>
<f rule="cache-gather-subscript" p="src/serialize.h:3195" in="writeMapCalleeRows">ing.symbols[ outTargets[ e ] ]</f>
<f rule="cache-vector-of-indirect" p="src/serialize.h:3497" in="putMapGroupsInEmitOrder">vector&lt;std::vector&lt;NodeId&gt;&gt;</f>
<f rule="cache-vector-of-indirect" p="src/serialize.h:3525" in="MapFileGroups">vector&lt;std::vector&lt;NodeId&gt;&gt;</f>
<f rule="cache-gather-subscript" p="src/serialize.h:4824" in="packSource">ing.files[ order[k] ]</f>
<f rule="cache-gather-subscript" p="src/serialize.h:5727" in="applyShownOrder">entries[ newOrder[k] ]</f>
… [115 more display lines; full output is 16632 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --lint --lint-ignore=naming-,cache-`

*DROP two families, applied after selection; the raw select=/ignore= you passed rides on the root.*

**wall time: 7.35s**

`````
<!-- ripwire lint schema=ripwire.lint/v1: AST-only checks, facts not gates: <rule name= count= shown_rows= rows_capped= count_capped=> of <f rule= p= in=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). findings_capped=/rows_capped=/count_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. root=: p= relative to it. next=: the one pasteable follow-up. findings=N: findings over the printed rules; a floor when findings_capped=1. findings_next=: the call counting the floored rules' rest (count_capped=1 rules only, 10x per-rule budget). zero_rules n= ran= inert=: the n rules that found nothing; ran= matched none here, inert= no language here. f rows run most important first: authored, then tool/vendored/generated/minified files; error, warn, info; source, then tests; PageRank place; path:line. -->
<lint schema="ripwire.lint/v1" findings="3253" shown="145" capped="1" total="3253" has_more="1" next_offset="145" offset="0" limit="0" counts_floor="1" findings_capped="1" findings_next="--lint --lint-select=magic-number --lint-max-per-rule=50000" selected="22 of 39" ignore="naming-,cache-" root="." … [line truncated: 57 more bytes on this line]
<rule name="c-style-cast" count="825" shown_rows="142" rows_capped="1"/>
<rule name="goto" count="17" shown_rows="0" rows_capped="1"/>
<rule name="do-while" count="25" shown_rows="0" rows_capped="1"/>
<rule name="unsafe-c-fn" count="2" shown_rows="2" rows_capped="0"/>
<rule name="typedef-over-using" count="50" shown_rows="0" rows_capped="1"/>
<rule name="magic-number" count="378" shown_rows="0" rows_capped="1" count_capped="1"/>
<rule name="empty-catch" count="1" shown_rows="0" rows_capped="1"/>
<rule name="self-assign" count="3" shown_rows="1" rows_capped="1"/>
<rule name="large-function" count="408" shown_rows="0" rows_capped="1"/>
<rule name="deep-nesting" count="617" shown_rows="0" rows_capped="1"/>
<rule name="inconsistent-return" count="3" shown_rows="0" rows_capped="1"/>
<rule name="unreachable-code" count="5" shown_rows="0" rows_capped="1"/>
<rule name="atom-comma-operator" count="5" shown_rows="0" rows_capped="1"/>
<rule name="atom-embedded-crement" count="284" shown_rows="0" rows_capped="1"/>
<rule name="atom-assign-as-value" count="115" shown_rows="0" rows_capped="1"/>
<rule name="atom-nested-ternary" count="465" shown_rows="0" rows_capped="1"/>
<rule name="atom-implicit-predicate" count="3" shown_rows="0" rows_capped="1"/>
<rule name="atom-octal-literal" count="47" shown_rows="0" rows_capped="1"/>
<zero_rules n="4" ran="weak-crypto,redundant-parens,suspicious-semicolon,atom-reversed-subscript"/>
<f rule="unsafe-c-fn" p="test/loopfix/c/P1/site.c:9" in="joinAll">strcat</f>
<f rule="unsafe-c-fn" p="test/loopfix/c/P1/site.c:11" in="joinAll">strcpy</f>
<f rule="c-style-cast" p="src/infra/Diagnostics.h:822" in="DoNotOptimize">(void)p</f>
<f rule="c-style-cast" p="src/infra/Diagnostics.h:828" in="DoNotOptimize">(void)*p</f>
<f rule="self-assign" p="src/infra/Diagnostics.h:834" in="ClobberMemory">barrier = barrier</f>
<f rule="c-style-cast" p="src/ingest_metrics.h:3257" in="callArity">(void)lang</f>
<f rule="c-style-cast" p="src/serialize.h:12280" in="writeJsonUnindexed">( unsigned long long ) ue.files</f>
<f rule="c-style-cast" p="src/serialize.h:12356" in="writeJsonMapHeader">( unsigned long long ) h.ing.crawlSkips.escapedFiles</f>
<f rule="c-style-cast" p="src/serialize.h:12361" in="writeJsonMapHeader">( unsigned long long ) h.ing.crawlSkips.untrackedBuildFiles</f>
… [137 more display lines; full output is 17749 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --lint --lint-select=goto --lint-max-per-rule=4`

*A rule that spends its own match budget (here 4, set BELOW the default 5000 so the floor shows on this repo): goto carries count_capped="1", its count= is a FLOOR, and the root names the call that counts the rest — findings_next= re-runs only the floored rules under a 10x budget.*

**wall time: 7.16s**

`````
<!-- ripwire lint schema=ripwire.lint/v1: AST-only checks, facts not gates: <rule name= count= shown_rows= rows_capped= count_capped=> of <f rule= p= in=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). findings_capped=/rows_capped=/count_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. root=: p= relative to it. findings=N: findings over the printed rules; a floor when findings_capped=1. findings_next=: the call counting the floored rules' rest (count_capped=1 rules only, 10x per-rule budget). f rows run most important first: authored, then tool/vendored/generated/minified files; error, warn, info; source, then tests; PageRank place; path:line. -->
<lint schema="ripwire.lint/v1" findings="4" shown="4" capped="1" total="4" has_more="0" next_offset="4" offset="0" limit="0" counts_floor="1" findings_capped="1" findings_next="--lint --lint-select=goto --lint-max-per-rule=40" selected="1 of 39" select="goto" root=".">
<rule name="goto" count="4" shown_rows="4" rows_capped="0" count_capped="1"/>
<f rule="goto" p="src/infra/timsort.hpp:508" in="mergeLo">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:517" in="mergeLo">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:534" in="mergeLo">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:541" in="mergeLo">goto epilogue;</f>
</lint>
`````

## `./build/ripwire . --lint --lint-select=goto --lint-max-per-rule=40`

*Pasting that findings_next=: the same rule under a 10x budget counts its true total — no count_capped=, no findings_next=.*

**wall time: 7.47s**

`````
<!-- ripwire lint schema=ripwire.lint/v1: AST-only checks, facts not gates: <rule name= count= shown_rows= rows_capped= count_capped=> of <f rule= p= in=>. window: shown= capped= (capped=1 cut). rows_capped=: 1 = cut. root=: p= relative to it. findings=N: findings over the printed rules; a floor when findings_capped=1. f rows run most important first: authored, then tool/vendored/generated/minified files; error, warn, info; source, then tests; PageRank place; path:line. -->
<lint schema="ripwire.lint/v1" findings="17" shown="17" capped="0" selected="1 of 39" select="goto" root=".">
<rule name="goto" count="17" shown_rows="17" rows_capped="0"/>
<f rule="goto" p="src/infra/timsort.hpp:508" in="mergeLo">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:517" in="mergeLo">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:534" in="mergeLo">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:541" in="mergeLo">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:551" in="mergeLo">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:558" in="mergeLo">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:633" in="mergeHi">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:644" in="mergeHi">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:663" in="mergeHi">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:670" in="mergeHi">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:683" in="mergeHi">goto epilogue;</f>
<f rule="goto" p="src/infra/timsort.hpp:689" in="mergeHi">goto epilogue;</f>
<f rule="goto" p="test/forbodyslotfix/src/c/cmd-find.c:101" in="cmd_find_target">goto error;</f>
<f rule="goto" p="test/forbodyslotfix/src/c/cmd-find.c:103" in="cmd_find_target">goto error;</f>
<f rule="goto" p="test/forbodyslotfix/src/c/cmd-find.c:105" in="cmd_find_target">goto error;</f>
<f rule="goto" p="test/unreachablefix/dead.cpp:48" in="withGoto">goto done;</f>
<f rule="goto" p="test/sliceflowsensfix/disclosed.cpp:22" in="cd03">goto done;</f>
</lint>
`````

## `./build/ripwire . --lint --lint-select=cach-`

*An unresolvable PREFIX refuses (exit 1) with a did-you-mean from a real edit distance (one character off cache-).*

**exit code: 1** — **wall time: 5.14s**

`````
(empty)
`````

stderr:

`````
ripwire: --lint-select: 'cach-' matches no rule or family (did you mean 'cache-'?) — see --lint-catalog for the full registry
`````

## `./build/ripwire . --lint --lint-select=nosuchfamily`

*A PREFIX with no near miss at all: the refusal points at --lint-catalog instead of guessing.*

**exit code: 1** — **wall time: 7.99s**

`````
(empty)
`````

stderr:

`````
ripwire: --lint-select: 'nosuchfamily' matches no rule or family — see --lint-catalog for the full registry
`````

## `./build/ripwire . --lint --sarif`

*The SAME findings as SARIF 2.1.0 (what github/codeql-action/upload-sarif consumes) — pure re-serialization, results count == the native run's.*

**wall time: 7.29s**

`````
{"version":"2.1.0","$schema":"https://raw.githubusercontent.com/oasis-tcs/sarif-spec/master/Schemata/sarif-schema-2.1.0.json","runs":[{"tool":{"driver":{"name":"ripwire","rules":[{"id":"c-style-cast","shortDescription":{"text":"c-style-cast"},"properties":{"builtin":true,"capped":false,"applicable": … [line truncated: 7 more bytes on this line]
{"id":"goto","shortDescription":{"text":"goto"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"do-while","shortDescription":{"text":"do-while"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"unsafe-c-fn","shortDescription":{"text":"unsafe-c-fn"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"weak-crypto","shortDescription":{"text":"weak-crypto"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"redundant-parens","shortDescription":{"text":"redundant-parens"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"suspicious-semicolon","shortDescription":{"text":"suspicious-semicolon"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"typedef-over-using","shortDescription":{"text":"typedef-over-using"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"magic-number","shortDescription":{"text":"magic-number"},"properties":{"builtin":true,"capped":true,"applicable":true}},
{"id":"empty-catch","shortDescription":{"text":"empty-catch"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"self-assign","shortDescription":{"text":"self-assign"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"large-function","shortDescription":{"text":"large-function"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"deep-nesting","shortDescription":{"text":"deep-nesting"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"inconsistent-return","shortDescription":{"text":"inconsistent-return"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"unreachable-code","shortDescription":{"text":"unreachable-code"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"naming-short","shortDescription":{"text":"naming-short"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"naming-wordy","shortDescription":{"text":"naming-wordy"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"naming-series","shortDescription":{"text":"naming-series"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"naming-underscore","shortDescription":{"text":"naming-underscore"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"naming-case","shortDescription":{"text":"naming-case"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"naming-predicate","shortDescription":{"text":"naming-predicate"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"naming-setter","shortDescription":{"text":"naming-setter"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"naming-confusable","shortDescription":{"text":"naming-confusable"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"naming-uninformative","shortDescription":{"text":"naming-uninformative"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"atom-comma-operator","shortDescription":{"text":"atom-comma-operator"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"atom-embedded-crement","shortDescription":{"text":"atom-embedded-crement"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"atom-assign-as-value","shortDescription":{"text":"atom-assign-as-value"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"atom-nested-ternary","shortDescription":{"text":"atom-nested-ternary"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"atom-implicit-predicate","shortDescription":{"text":"atom-implicit-predicate"},"properties":{"builtin":true,"capped":false,"applicable":true}},
{"id":"atom-octal-literal","shortDescription":{"text":"atom-octal-literal"},"properties":{"builtin":true,"capped":false,"applicable":true}},
… [19781 more display lines; full output is 2822641 bytes on 1 raw line(s)]
`````

Parsed summary of the same SARIF (past the display cut):

`````
sarif 2.1.0 rules= 39 results= 9886
`````

## `./build/ripwire . --lint --sarif --limit=5`

*SARIF is always the FULL result set: paging alongside it refuses loudly.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --sarif always emits the full result set — drop --limit=N/--offset=M
`````

## `./build/ripwire . --dmm`

*The Delta Maintainability Model scalar for the WORKING TREE vs HEAD — recorded against a CLEAN tree (the sandbox section shows a real delta). UNAVAILABLE is a stated reason, never 0 or 1.*

**wall time: 14.61s**

`````
<!-- ripwire dmm schema=ripwire.dmm/v1: Delta Maintainability Model base=→target=: dmm= good/(good+bad) units by size_metric=; <p k= dmm= good= bad= d_low= d_high=>. at=: commit+dirty+shallow. available=0: no score at all (dmm=UNAVAILABLE, reason= says why); never read as 1.000 or 0.000. combine=pooled: root dmm= is summed good over summed good+bad of the 3 properties (ripwire's own). low_loc=/low_cx=/low_params=: a unit is LOW risk at or under these lines / cyclomatic / params. base_units=/base_volume=/target_units=/target_volume=: units with a body and their line span per side. reason=: why no score (no unit's size, complexity or params moved; a tree failed to parse ...). -->
<dmm schema="ripwire.dmm/v1" base="2d6423b142829ddc95db30b278cd72de13184df3" target="working-tree" at="2d6423b14" available="0" combine="pooled" size_metric="physical-loc" low_loc="15" low_cx="5" low_params="2" dmm="UNAVAILABLE" good="0" bad="0" base_units="29819" base_volume="388847" target_units=" … [line truncated: 147 more bytes on this line]
<p k="size" dmm="UNAVAILABLE" good="0" bad="0" d_low="0" d_high="0"/>
<p k="complexity" dmm="UNAVAILABLE" good="0" bad="0" d_low="0" d_high="0"/>
<p k="interfacing" dmm="UNAVAILABLE" good="0" bad="0" d_low="0" d_high="0"/>
</dmm>
`````

## `./build/ripwire . --dmm=HEAD`

*The per-commit scalar: HEAD vs its first parent, with the three separately actionable sub-scores.*

**wall time: 39.21s**

`````
<!-- ripwire dmm schema=ripwire.dmm/v1: Delta Maintainability Model base=→target=: dmm= good/(good+bad) units by size_metric=; <p k= dmm= good= bad= d_low= d_high=>. at=: commit+dirty+shallow. available=0: no score at all (dmm=UNAVAILABLE, reason= says why); never read as 1.000 or 0.000. combine=pooled: root dmm= is summed good over summed good+bad of the 3 properties (ripwire's own). low_loc=/low_cx=/low_params=: a unit is LOW risk at or under these lines / cyclomatic / params. base_units=/base_volume=/target_units=/target_volume=: units with a body and their line span per side. reason=: why no score (no unit's size, complexity or params moved; a tree failed to parse ...). -->
<dmm schema="ripwire.dmm/v1" base="5e1a55e6a0540560777ef5dcdd45a248c5726632" target="2d6423b142829ddc95db30b278cd72de13184df3" at="2d6423b14" available="0" combine="pooled" size_metric="physical-loc" low_loc="15" low_cx="5" low_params="2" dmm="UNAVAILABLE" good="0" bad="0" base_units="29819" base_vo … [line truncated: 175 more bytes on this line]
<p k="size" dmm="UNAVAILABLE" good="0" bad="0" d_low="0" d_high="0"/>
<p k="complexity" dmm="UNAVAILABLE" good="0" bad="0" d_low="0" d_high="0"/>
<p k="interfacing" dmm="UNAVAILABLE" good="0" bad="0" d_low="0" d_high="0"/>
</dmm>
`````

## `./build/ripwire . --dmm=HEAD~3..HEAD`

*The range form: tree HEAD vs tree HEAD~3.*

**wall time: 47.10s**

`````
<!-- ripwire dmm schema=ripwire.dmm/v1: Delta Maintainability Model base=→target=: dmm= good/(good+bad) units by size_metric=; <p k= dmm= good= bad= d_low= d_high=>. at=: commit+dirty+shallow. available=0: no score at all (dmm=UNAVAILABLE, reason= says why); never read as 1.000 or 0.000. combine=pooled: root dmm= is summed good over summed good+bad of the 3 properties (ripwire's own). low_loc=/low_cx=/low_params=: a unit is LOW risk at or under these lines / cyclomatic / params. base_units=/base_volume=/target_units=/target_volume=: units with a body and their line span per side. -->
<dmm schema="ripwire.dmm/v1" base="4964de44301a45e06ad24ce12fc11ab9fcaf1d8d" target="2d6423b142829ddc95db30b278cd72de13184df3" at="2d6423b14" available="1" combine="pooled" size_metric="physical-loc" low_loc="15" low_cx="5" low_params="2" dmm="0.066" good="6" bad="85" base_units="29818" base_volume= … [line truncated: 53 more bytes on this line]
<p k="size" dmm="0.000" good="0" bad="41" d_low="-14" d_high="27"/>
<p k="complexity" dmm="0.462" good="6" bad="7" d_low="6" d_high="7"/>
<p k="interfacing" dmm="0.000" good="0" bad="37" d_low="-12" d_high="25"/>
</dmm>
`````

## `./build/ripwire . --cochange --cochange-groups`

*Modularity-violation GROUPS instead of pairs: "X co-changes with {A,B,C}, none of which it depends on" — a greedy cover, disclosed as greedy.*

**wall time: 10.74s**

`````
<!-- ripwire cochange schema=ripwire.cochange/v1: files that change together in git: <pair a= b= together= deg= conf_ab= conf_ba= surprising=>, or for of= <f p= together= conf_rev=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). no_file_edges=LANGS: this build resolves almost none of these languages' imports to files (Go only across go.mod replace); counts over them (ca/ce and violations= of the arch verb) are floors over the resolved edges only, and a coupling number absent beside it is unknown, not zero. unknown_pairs=N: pairs left out of groups= because surprising= is unknown for them, not 0; drop the cochange-groups flag to list them. at=: commit+dirty+shallow. root=: p= relative to it. sub_windows=N: equal-commit-count slices of window=; the denominator of recur=. recur=K: slices of sub_windows= the pair co-changed in; 1 = one burst, not a standing coupling. no_file_edges=LANGS: with unknown_pairs=N, pairs whose side imports are almost never resolved to files and none links them are in no group; groups= may be low. -->
<cochange schema="ripwire.cochange/v1" groups="197" pairs_covered="1503" cover="greedy" window="18mo@HEAD" sub_windows="3" no_file_edges="java" unknown_pairs="1" shown="30" capped="1" total="197" has_more="1" next_offset="30" offset="0" limit="0" root="." at="2d6423b14">
<group core="test/regression.sh" partners="113">
<f p="hooks/ripwire-codex-route.sh" together="3" recur="2" conf_core="0.00"/>
<f p="hooks/ripwire-nudge.sh" together="4" recur="2" conf_core="0.00"/>
<f p="scripts/merge_main.sh" together="3" recur="1" conf_core="0.00"/>
<f p="skills/install.sh" together="13" recur="2" conf_core="0.01"/>
<f p="test/anchorcheck.sh" together="5" recur="2" conf_core="0.00"/>
<f p="test/answergradecheck.sh" together="4" recur="1" conf_core="0.00"/>
<f p="test/atomscheck.sh" together="4" recur="2" conf_core="0.00"/>
<f p="test/attribmultidefcheck.sh" together="5" recur="2" conf_core="0.00"/>
<f p="test/binoverridecheck.sh" together="31" recur="3" conf_core="0.02"/>
<f p="test/bundleidcheck.sh" together="3" recur="1" conf_core="0.00"/>
<f p="test/cachefuzzcheck.sh" together="7" recur="3" conf_core="0.01"/>
<f p="test/callformcheck.sh" together="3" recur="1" conf_core="0.00"/>
<f p="test/codexdoctorcheck.sh" together="3" recur="2" conf_core="0.00"/>
<f p="test/compactlegendcheck.sh" together="41" recur="3" conf_core="0.03"/>
<f p="test/completecheck.sh" together="3" recur="2" conf_core="0.00"/>
<f p="test/corelegendcheck.sh" together="4" recur="1" conf_core="0.00"/>
<f p="test/countfloorcheck.sh" together="3" recur="2" conf_core="0.00"/>
<f p="test/cppqualcheck.sh" together="21" recur="3" conf_core="0.02"/>
<f p="test/crashsweepcheck.sh" together="9" recur="3" conf_core="0.01"/>
<f p="test/crootincludecheck.sh" together="3" recur="2" conf_core="0.00"/>
<f p="test/defectshapecheck.sh" together="5" recur="2" conf_core="0.00"/>
<f p="test/docdemotecheck.sh" together="9" recur="3" conf_core="0.01"/>
<f p="test/doctorcheck.sh" together="3" recur="1" conf_core="0.00"/>
<f p="test/donelegendcheck.sh" together="3" recur="2" conf_core="0.00"/>
<f p="test/droppedpositivecheck.sh" together="3" recur="1" conf_core="0.00"/>
<f p="test/editpreviewcheck.sh" together="3" recur="1" conf_core="0.00"/>
<f p="test/elixircheck.sh" together="3" recur="1" conf_core="0.00"/>
… [1091 more display lines; full output is 74849 bytes on 1 raw line(s)]
</group>
</cochange>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

## `./build/ripwire . --cochange --cochange-recur=2`

*Only pairs whose co-change RECURS in 2+ sub-windows of the mined window (sub_windows= is the denominator) — a one-off sprint stops reading like a structural defect.*

**wall time: 8.74s**

`````
<!-- ripwire cochange schema=ripwire.cochange/v1: files that change together in git: <pair a= b= together= deg= conf_ab= conf_ba= surprising=>, or for of= <f p= together= conf_rev=>. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). at=: commit+dirty+shallow. root=: p= relative to it. pairs=N: file pairs with 3+ shared commits in window= (after min_recur), surprising or not. sub_windows=N: equal-commit-count slices of window=; the denominator of recur=. driver=a|b: the side whose changes best imply the other's, look there first; absent on a tie. recur=K: slices of sub_windows= the pair co-changed in; 1 = one burst, not a standing coupling. -->
<cochange schema="ripwire.cochange/v1" pairs="4132" window="18mo@HEAD" sub_windows="3" min_recur="2" shown="30" capped="1" total="4132" has_more="1" next_offset="30" offset="0" limit="0" root="." at="2d6423b14">
<pair a="test/headsnapcachecheck.sh" b="test/qsnapcachecheck.sh" together="5" deg="1.00" conf_ab="1.00" conf_ba="0.83" driver="a" recur="3" surprising="1"/>
<pair a="test/luacheck.sh" b="test/phpcheck.sh" together="4" deg="1.00" conf_ab="0.67" conf_ba="1.00" driver="b" recur="3" surprising="1"/>
<pair a="bench/scip_match_diag.py" b="bench/scip_pin_precision.py" together="4" deg="1.00" conf_ab="1.00" conf_ba="0.67" driver="a" recur="2" surprising="1"/>
<pair a="test/mcpslicecheck.sh" b="test/mcpverbscheck.sh" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.19" driver="a" recur="2" surprising="1"/>
<pair a="src/binstale.h" b="src/crossref.h" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.03" driver="a" recur="2" surprising="1"/>
<pair a="test/cachesplitcheck.sh" b="test/portablecachecheck.sh" together="3" deg="1.00" conf_ab="0.50" conf_ba="1.00" driver="b" recur="3" surprising="1"/>
<pair a="test/pincensuscheck.sh" b="test/scipjoincheck.sh" together="3" deg="1.00" conf_ab="0.38" conf_ba="1.00" driver="b" recur="2" surprising="1"/>
<pair a="test/gatecountcheck.sh" b="test/regression.sh" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.00" driver="a" recur="2" surprising="1"/>
<pair a="test/gatecountcheck.sh" b="test/manifestcheck.sh" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.23" driver="a" recur="2" surprising="1"/>
<pair a="test/lintcatalogcheck.sh" b="test/regression.sh" together="3" deg="1.00" conf_ab="1.00" conf_ba="0.00" driver="a" recur="2" surprising="1"/>
<pair a="test/elixircheck.sh" b="test/elixirsemanticcheck.sh" together="3" deg="1.00" conf_ab="0.12" conf_ba="1.00" driver="b" recur="2" surprising="1"/>
<pair a="bench/agentloop/analyze.py" b="bench/agentloop/run_agentloop.py" together="10" deg="0.91" conf_ab="0.91" conf_ba="0.50" driver="a" recur="2" surprising="1"/>
<pair a="src/cli.h" b="src/sarif.h" together="6" deg="0.86" conf_ab="0.01" conf_ba="0.86" driver="b" recur="2" surprising="1"/>
<pair a="src/abicheck.h" b="src/landingplan.h" together="6" deg="0.86" conf_ab="0.38" conf_ba="0.86" driver="b" recur="3" surprising="1"/>
<pair a="hooks/ripwire-claude-route.sh" b="hooks/ripwire-codex-route.sh" together="21" deg="0.84" conf_ab="0.78" conf_ba="0.84" driver="b" recur="3" surprising="1"/>
<pair a="test/headsnapcachecheck.sh" b="test/qsnapprefetchcheck.sh" together="4" deg="0.80" conf_ab="0.80" conf_ba="0.67" driver="a" recur="2" surprising="1"/>
<pair a="src/ingest_cache.h" b="src/quality.h" together="323" deg="0.78" conf_ab="0.78" conf_ba="0.41" driver="a" recur="3" surprising="1"/>
<pair a="test/forrankordercheck.sh" b="test/forwidencheck.sh" together="3" deg="0.75" conf_ab="0.05" conf_ba="0.75" driver="b" recur="2" surprising="1"/>
<pair a="test/dartcheck.sh" b="test/elixircheck.sh" together="3" deg="0.75" conf_ab="0.75" conf_ba="0.12" driver="a" recur="2" surprising="1"/>
<pair a="test/forctorhopcheck.sh" b="test/forinitslotscheck.sh" together="3" deg="0.75" conf_ab="0.50" conf_ba="0.75" driver="b" recur="2" surprising="1"/>
<pair a="src/ingest_model.h" b="src/model.h" together="56" deg="0.73" conf_ab="0.73" conf_ba="0.17" driver="a" recur="3" surprising="1"/>
<pair a="src/quality.h" b="src/tsprobe.cpp" together="8" deg="0.73" conf_ab="0.01" conf_ba="0.73" driver="b" recur="3" surprising="1"/>
<pair a="hooks/ripwire-claude-route.sh" b="hooks/ripwire-claude-toolroute.sh" together="8" deg="0.73" conf_ab="0.30" conf_ba="0.73" driver="b" recur="3" surprising="1"/>
<pair a="hooks/ripwire-claude-route.sh" b="test/routehookcheck.sh" together="15" deg="0.71" conf_ab="0.56" conf_ba="0.71" driver="b" recur="3" surprising="1"/>
<pair a="test/anchorcheck.sh" b="test/routecheck.sh" together="15" deg="0.71" conf_ab="0.71" conf_ba="0.65" driver="a" recur="3" surprising="1"/>
<pair a="install.sh" b="skills/install.sh" together="5" deg="0.71" conf_ab="0.71" conf_ba="0.10" driver="a" recur="2" surprising="1"/>
<pair a="hooks/ripwire-claude-toolroute.sh" b="test/toolcallroutecheck.sh" together="5" deg="0.71" conf_ab="0.45" conf_ba="0.71" driver="b" recur="3" surprising="1"/>
<pair a="src/ingest_relations.h" b="src/ingest_ruby.h" together="7" deg="0.70" conf_ab="0.08" conf_ba="0.70" driver="b" recur="2" surprising="1"/>
<pair a="hooks/ripwire-codex-route.sh" b="test/codexpromptroutecheck.sh" together="7" deg="0.70" conf_ab="0.28" conf_ba="0.70" driver="b" recur="2" surprising="1"/>
<pair a="src/ingest_ruby.h" b="src/model.h" together="7" deg="0.70" conf_ab="0.70" conf_ba="0.02" driver="a" recur="2" surprising="1"/>
</cochange>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

## `./build/ripwire . --html=<scratch>/aux/map2.html --color-by=community`

*The HTML graph with the initial colour mode set to community (the page embeds all five modes and keeps a live selector).*

**wall time: 7.25s**

`````
(empty)
`````

Artifact written:

`````
  157611 <scratch>/aux/map2.html
`````

## `./build/ripwire . --index-out=<scratch>/aux/ci_index`

*CI generate-and-exit: cold-parse once and write the committable parse blob under both names (lean + rich), no map on stdout.*

**wall time: 8.44s**

`````
(empty)
`````

stderr:

`````
ripwire: --index-out wrote <scratch>/aux/ci_index.lean.ripwirecache (97657620 bytes, lean family)
ripwire: --index-out wrote <scratch>/aux/ci_index.rich.ripwirecache (97657620 bytes, rich family)
`````

Artifact written:

`````
 97657620 <scratch>/aux/ci_index.lean.ripwirecache
 97657620 <scratch>/aux/ci_index.rich.ripwirecache
 195315240 total
`````

## `./build/ripwire . --cache=<scratch>/aux/ci_index.lean.ripwirecache --top-k=3`

*Consume the lean artifact in a PR job: restore-equivalence, never blob-byte-identity.*

**wall time: 4.89s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=5324 symbols=53440 edges=55370 shown=3 est_tokens=4585 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="4585" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<inv listed="3" unlisted="5321">
<entry p="scripts/changelog_assemble.py" n="main">
<c n="repoRoot"/>
<c n="fragmentNames"/>
<c n="check"/>
<c n="assembledEntries"/>
<c n="release"/>
</entry>
<entry p="scripts/merge_resolve.py" n="main">
<c n="generator_constants"/>
<c n="git"/>
<c n="parse"/>
<c n="reshape_sides"/>
… [88 more display lines; full output is 11399 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --pin-census=<scratch>/aux/pin_census.tsv --top-k=3`

*Eval-only: a per-call-site census of WHICH mechanism resolved each call, and the canonical id of every surviving target.*

**wall time: 4.48s**

`````
<!-- ripwire map schema=ripwire.map/v1: ranked symbol map: <f p= layer=> groups <s t= n= sc= k= amb=> rows (k= rank), <c n=> resolved callees; the header comment is data. est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. pr_iters=N: PageRank iterations. <inv listed= unlisted=>: files the ranked rows show / do not (sum = files=), each named or counted below. <entry p= n=>: a program entry by its language's convention (C/Go/Rust main, Java/C# static main, a script main its module scope calls, __main__.py), callees as c rows; manifest entries not read. <ls p= n= f=>: n= unshown files under dir p=; f= names its code files, the rest (tests, docs, config, test/doc/example dirs) counted. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. <c via="name">: that callee matched by name alone (receiver unproven); it does NOT mean the edge is false. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. -->
<!-- files=5324 symbols=53440 edges=55370 shown=3 est_tokens=4585 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53471 extent_suspect_syms=12 macro_blanked_files=7 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map/v1" root="." est_tokens="4585" pr_iters="38">
<f p="src/infra/namesplit.h" layer="infra">
<s t="fn" n="isIdentChar" sc="namesplit" k="0.0028">
</s>
</f>
<f p="src/infra/nodekind.h" layer="infra">
<s t="fn" n="kindIs" sc="rw" k="0.0028">
</s>
</f>
<f p="src/infra/Diagnostics.h" layer="infra">
<s t="macro" n="EXPECTS" amb="1" k="0.0019">
<c n="RW_ASSUME_" prov="split"/>
<c n="RW_ASSUME_" prov="split"/>
</s>
</f>
<inv listed="3" unlisted="5321">
<entry p="scripts/changelog_assemble.py" n="main">
<c n="repoRoot"/>
<c n="fragmentNames"/>
<c n="check"/>
<c n="assembledEntries"/>
<c n="release"/>
</entry>
<entry p="scripts/merge_resolve.py" n="main">
<c n="generator_constants"/>
<c n="git"/>
<c n="parse"/>
<c n="reshape_sides"/>
… [88 more display lines; full output is 11399 bytes on 1 raw line(s)]
`````

Artifact written:

`````
# ripwire pin-census v3	C=kind\tmech\tpre\tpost\tflags\tcaller_id\tcallee\ttargets(|-sep)\tline
# v3 field escape: every id and callee field is escaped, so no separator occurs inside one. A backslash is
#   written \\, TAB \t, LF \n, CR \r, every other control byte 0x00-0x1f and the targets separator | as \xHH
#   (lowercase hex). Split lines on LF, fields on TAB and targets on |, THEN decode. Columns are unchanged
#   from v2 and an id without those bytes is spelled exactly as in v2; a C++ out-of-line template member
#   whose template-argument list spans lines keeps its line break as \n instead of splitting the row.
# line is the 1-based call-site line in the caller's file (v2, appended LAST so v1 readers are unchanged):
#   the key a SCIP occurrence joins on, so a coverage loss can be classified per site instead of guessed.
  213326 <scratch>/aux/pin_census.tsv
`````

## `./build/ripwire . --plan-lint=test/planlintfix/wave.md`

*The house PLAN/DESIGN format's STRUCTURE check — never semantics; exit 2 when a card or ledger row gates.*

**exit code: 2** — **wall time: 9.62s**

`````
<!-- ripwire plan-lint schema=ripwire.plan-lint/v1: structural lint of a plan document: each finding names the section and the rule. at=: commit+dirty+shallow. file=/dialect=: the plan read and whether the PLAN dialect was detected (dialect=0: nothing to lint). cards=/ledger=: card rows found / whether the doc carries a ledger (ledger_line= names its line). git=1: git was available, so the staleness read ran; stale_commits=N: a waiting card N commits behind HEAD is stale. gating=N: findings that fail the plan (exit 2); the rest are advisory. -->
<plan-lint schema="ripwire.plan-lint/v1" file="test/planlintfix/wave.md" dialect="1" cards="3" ledger="1" ledger_line="21" at="2d6423b14" git="1" stale_commits="20" gating="3">
<card id="T1" line="10" status="check" tline="12"/>
<card id="T2" line="14" status="cross" tline="16"/>
<card id="T5" line="18" status="missing" tline="19" why="unlaunched" gating="1"/>
<ledger-orphan id="T9" line="24" gating="1"/>
<owed line="22">
<![CDATA[- 2026-08-01 — T2 owed a re-check]]>
</owed>
<owed line="24" gating="1">
<![CDATA[- 2026-08-03 — T9 owed a kickoff review, still pending]]>
</owed>
</plan-lint>
`````

## `./build/ripwire . --plan-lint=test/planlintfix/wave_ledger.md`

*The ledger-shaped fixture through the same check (exit 2: one gating card).*

**exit code: 2** — **wall time: 5.78s**

`````
<!-- ripwire plan-lint schema=ripwire.plan-lint/v1: structural lint of a plan document: each finding names the section and the rule. at=: commit+dirty+shallow. file=/dialect=: the plan read and whether the PLAN dialect was detected (dialect=0: nothing to lint). cards=/ledger=: card rows found / whether the doc carries a ledger (ledger_line= names its line). git=1: git was available, so the staleness read ran; stale_commits=N: a waiting card N commits behind HEAD is stale. gating=N: findings that fail the plan (exit 2); the rest are advisory. -->
<plan-lint schema="ripwire.plan-lint/v1" file="test/planlintfix/wave_ledger.md" dialect="1" cards="4" ledger="1" ledger_line="17" at="2d6423b14" git="1" stale_commits="20" gating="1">
<card id="T1" line="4" status="check" tline="6"/>
<card id="T2" line="8" status="check" tline="18" src="ledger"/>
<card id="T5" line="11" status="missing" tline="12" why="unlaunched" gating="1"/>
<card id="T7" line="14" status="check" tline="20" src="ledger"/>
</plan-lint>
`````

## `./build/ripwire . --doctor --agent=claude`

*--doctor plus a LIVE integration inspection for one agent: PATH binary, installed-skill manifest parity, hook executability, MCP wiring — read-only, fixed repair commands, never config contents; exit 1 when any check fails.*

**exit code: 1** — **wall time: 35.27s**

`````
<!-- ripwire doctor schema=ripwire.doctor/v1: setup health: <c n= ok=> checks; exit 1 when one fails. at=: commit+dirty+shallow. n=: the check's name (binary-path, grammars, cache-dir, git, tree-sitter, index-cache, layout ...). agent=: the agent named by the agent flag; its live-integration c rows follow the built-in checks. loaded=/expected=: grammars whose tags query compiled / grammars compiled in; a shortfall fails the row. dir=: the per-user cache directory scanned (TMPDIR/XDG_CACHE_HOME ladder); unwritable fails the row. blobs=N: ripwire cache blobs in dir=; the scan stops at 4096 (blobs_floor=1 then). bytes=N: total size in bytes of the blobs counted (short when truncated=1). many=1: more than 50 blobs; an eviction-sanity flag, informational, never fails the row. truncated=1: cache-dir, blob scan cut (cap or I/O error); tracked-binaries, scan SKIPPED, stale=0 unmeasured. locks=N: advisory edit-lock files under locks/; unheld ones over a day old are swept on a cache write. volatile=: this row's attributes that read LIVE machine state; a determinism diff strips them, never the row. git=0|1: git runs from PATH; 0 fails the row (churn verbs need it). repo=0|1: the root is inside a git work tree; 0 is a diagnosis, not a failure. history=0|1: the repo has at least one commit; head= prints only when it does. head=: HEAD's short sha (9 hex, the at= width). core_abi=/cpp_grammar_abi=: tree-sitter core language ABI / the C++ grammar's ABI; informational. languages=N: distinct compiled-in grammars (the grammars row's expected=). tracked=N: git ls-files count, printed even when truncated=1 (over 20000 files skips the scan). binaries=N: tracked paths that sniff as binary content. non_git=1: no git history to compare; the row passes unscanned. stale=N: tracked binaries committed before a same-dir same-stem source changed; any fails the row. cache_version=/parser_ver_lean=/parser_ver_rich=/artifact_arch=: index identity; reuse needs all four. rich_verbs=: the verbs that consume the rich artifact (rich=); every other verb reads the lean one. source=: auto (per-root blob), cache-flag (named by the cache flag) or disabled (no-cache: nothing read). lean_path=/rich_path=: the artifact files checked; one path when the cache flag named it. lean=/rich=: can THIS binary open that artifact (ok, absent, parser-version ...); format, never freshness. fsmonitor=: the checkout's core.fsmonitor at startup: unset, builtin, off, or hook (a command git runs). neutralised=1: a hook fsmonitor was overridden to false for this run; 0 when none was needed. filter_drivers=N: filter drivers the repository's own config defines; filter_scope= local|all, filter_pinned= 1 (run with an empty command) or refused. state=: layout records agree, disagree (mixed binary: rebuild clean-first), not-checked or no-records. checked=1: the cross-unit layout comparison ran; 0 = under two comparable records. units=N: translation units that registered a layout record. types=N: layout types recorded (only those registered in src/model.h); omitted on state=disagree. checks=/passed=: checks run / how many passed; exit 1 when passed= is below checks=. built_from=: the commit this binary was built from; at= is the tree HEAD now, a mismatch is normal. self=/which=: this binary's path and the one which ripwire finds on PATH; which_version= is the version line that one prints when they differ. on_path=0|1: whether a ripwire is on PATH; 0 fails the row and hint= carries the export line. same_file=1: the PATH copy is this very file (same device and inode). same_bytes=1: a different file with identical content, a copied install (ok); 0 fails the row; unknown: a file was unreadable; the row fails unverified (hint= names it). self_mtime=/self_size=/which_mtime=/which_size=: epoch mtime and byte size of each binary. hint=: the row's verdict and fix in plain text (which binary is stale, what to run). -->
<doctor schema="ripwire.doctor/v1" checks="14" passed="12" agent="claude" at="2d6423b14" built_from="2d6423b14">
<c n="binary-path" ok="0" self="./build/ripwire" which="<path>" on_path="1" same_file="0" same_bytes="0" self_mtime="1796720368" self_size="69689624" which_mtime="1796154264" which_size="64500280 … [line truncated: 733 more bytes on this line]
<c n="grammars" ok="1" loaded="27" expected="27"/>
<c n="cache-dir" ok="1" dir="<path>" blobs="150" bytes="1146316421" many="1" truncated="0" locks="0" volatile="blobs,blobs_floor,bytes,many,truncated,locks"/>
<c n="git" ok="1" git="1" repo="1" history="1" head="2d6423b14"/>
<c n="tree-sitter" ok="1" core_abi="15" cpp_grammar_abi="14" languages="27"/>
<c n="tracked-binaries" ok="1" tracked="6208" binaries="34" non_git="0" truncated="0" stale="0"/>
<c n="index-cache" ok="1" cache_version="60" parser_ver_lean="372" parser_ver_rich="372" artifact_arch="16" rich_verbs="for,uses,metrics,exemplar,context-ratio,nonlocal-state,quality-panel,verify,eval-retrieval,eval-mined,eval-skills" source="auto" lean_path="<path> … [line truncated: 271 more bytes on this line]
<c n="git-config-trust" ok="1" fsmonitor="unset" neutralised="0" filter_drivers="0"/>
<c n="layout" ok="1" state="agree" checked="1" units="2" types="12"/>
<c n="claude-binary" ok="0" on_path="1" same_file="0" copied_heuristic="0" hint="reinstall the current build so Claude Code shell calls and this doctor resolve the same ripwire binary"/>
<c n="claude-skills" ok="1" manifest="1" declared="16" live="16"/>
<c n="claude-hooks" ok="1" configured="1" nudge_refs="2" route_hook="1"/>
<c n="claude-legend-seen" ok="1" installed="0" refs="0" events_ok="0" exec="1" jq="1"/>
<c n="claude-subagent-route" ok="1" installed="0" refs="0" events_ok="0" exec="1" jq="1"/>
</doctor>
`````

## `./build/ripwire . --doctor --agent=nosuch`

*Other --agent values refuse.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: unsupported --agent value 'nosuch' (supported: codex, claude)
`````


---

# the dirty-tree verbs (throwaway clone, NOT the read-only repo)

Everything below runs with `cwd` = the throwaway clone at `<scratch>/dirty` (`git clone --local` of this repo, then one deliberate regression in `src/infra/sortutil.h`). The read-only repo is never touched. The binary is the same `build/ripwire`, addressed absolutely.

## `./build/ripwire . --situ`

*Situational report for a real diff: blast radius + tests + co-change + forgotten co-change partners.*

**wall time: 18.19s**

`````
ripwire situational-awareness — 1 changed file(s), 35 symbols in them
root: .
at: 2d6423b14+dirty
  changed: 1 file(s), 0 symbol(s), 1 kept whole — what the diff touched; "← f" = direct-caller files outside the diff
        src/infra/sortutil.h (whole file: 35 symbols)
  last commit: 2d6423b14 "quality ack: similarRunsByKey keeps 4 params (the row 730d89…" — 1 file(s): .ripwire_quality_acks; committed, so outside this diff (both: --pr-context=HEAD~1)
  change_set: granularity=file changed_symbols=35 file_symbols=35 files_narrowed=0 files_file_granular=1 diff_hunks=7 diff_hunks_located=6 diff_hunks_unlocated=1 — seeds = symbols a diff -U0-vs-HEAD hunk overlaps (function/method body spans only); an unlocated hunk (module-level, deletion, rename) … [line truncated: 34 more bytes on this line]
  [1] blast radius: 2347 symbols across 231 files transitively depend on these changes (showing 8 of 231 files — shown=8 total=231 capped=1 prcontext_cap=20 (--pr-context's own per-file list is cut at 20 too); next: --situ --limit=231)
        counts_floor=1 graph_ambiguous=4731 graph_unresolved=22968 graph_unindexed=445 (files no grammar in this build could read at all) (the map header's own gauges) — every count above is a FLOOR, never a total: call edges are name-based, so dynamic dispatch, callbacks and macros can be missing … [line truncated: 45 more bytes on this line]
        src/graph.h  (166 dependent symbols)
        src/quality.h  (123 dependent symbols)
        src/resolve.h  (102 dependent symbols)
        src/receiverevidence.h  (100 dependent symbols)
        src/defectshape.h  (69 dependent symbols)
        src/valuerefindex.h  (57 dependent symbols)
        src/verbs_for.h  (48 dependent symbols)
        src/serialize.h  (47 dependent symbols)
  [2] tests to run (19) order=evidence: [changed] you edited it, [partner] named after a changed file, then hops asc (1 = direct); "(n): a, b" = n runner-less files sharing that evidence; a (run: …) is relative to root:
        test/searchkernel_harness.cpp [hops=1]   (run: bash test/binoverridecheck.sh)
        test/verify_radix.cpp [hops=1]   (run: bash test/greptiercheck.sh)
        test/adaptivecutshapefix/adaptive_cut_shape_test.cpp [hops=2]   (run: bash test/adaptivecutshapecheck.sh)
        test/cloneband_harness.cpp [hops=2]   (run: bash test/clonebandcheck.sh)
        test/connectcore_harness.cpp [hops=2]   (run: bash test/connectcorecheck.sh)
        test/forrowfeatures_unit.cpp [hops=2]   (run: bash test/forrowfeaturescheck.sh)
        [hops=2] (2): test/fuzz/readers/readers_domain.cpp, test/fuzz/readers/readers_ingest.cpp   (run: not derivable)
        test/type3clone_harness.cpp [hops=2]   (run: bash test/type3clonecheck.sh)
        test/verify_csr.cpp [hops=2]   (run: bash test/a9disclosurecheck.sh)
        test/whereelse_unit.cpp [hops=2]   (run: bash test/listedincheck.sh)
        test/clonepersist_harness.cpp [hops=3]   (run: bash test/clonepersistcheck.sh)
        test/extentsuspect_unit.cpp [hops=3]   (run: bash test/extentcheck.sh)
… [13 more display lines; full output is 4820 bytes on 44 raw line(s)]
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

## `./build/ripwire . --test-gate`

*The pre-PR gate with real obligations — exit 4 when tests-to-run or untested blast radius is non-empty.*

**exit code: 4** — **wall time: 12.17s**

`````
<!-- ripwire test-gate schema=ripwire.test-gate/v1: tests <t p= changed= partner= hops= run=> + untested blast radius <u sym= p= l= ccx=>; exit 4 while either exists. window: total= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). tests_capped=/untested_capped=: 1 = cut. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. declined_calls=K: K call sites left unbound (no evidence chose one def), in no count or row. run_unknown=1: no runner derivable (a guess would be worse). <g n= p=a,b,c>: n runner-less rows with equal attrs as ONE row, paths verbatim; a path holding ',' is never grouped, so p= splits into exactly n=; shown=/total= over these rows counts test FILES. at=: commit+dirty+shallow. root=: p= relative to it. next=: the one pasteable follow-up. impacted=N: symbols that transitively call the change (changed symbols excluded). shown_tests=/shown_untested=: t rows and u rows printed, two independent counts. script_gates_unmodelled=N: test/*.sh runners in the corpus, a path count; not call-graph modelled. run_first=N: the first N t rows have the most direct evidence (changed/partner/hops=1, else nearest hops=); not a skip list. script_gates_registered=N: shell gates test/regression.sh registers as suite members. script_gates_mapped=N: registered gates with exact dependency evidence (literal paths or RIPWIRE_TEST_DEPS). script_gates_unresolved_dynamic=N: registered gates with no mappable deps; they may cover the change unlisted. t evidence=script_literal|manifest_declared: why a shell gate joins tests=, its text names the changed path or its RIPWIRE_TEST_DEPS does. ccx_bar=N: the cognitive-complexity bar a u row's ccx= is read against. change_granularity=: how the change set seeded — symbol = only symbols a git hunk (diff -U0 vs HEAD) locates inside a function/method body; file = whole changed files (an unlocated hunk — module-level, deletion, rename — returns its file to file-granular); mixed = both. changed_symbols=/file_symbols=: the seeds the walk used vs all symbols of the changed files. files_narrowed=/files_file_granular=: changed files under each treatment. diff_hunks=/diff_hunks_located=/diff_hunks_unlocated=: the hunk tally; an unlocated hunk is WHY a file went file-granular. untested_modscope=N: <file-scope> owners excluded from untested= (#324, uncallable); still in impacted=. tests=/untested=: tests to run (t total) / impacted symbols no test reaches (u total). -->
<test-gate schema="ripwire.test-gate/v1" changed="1" impacted="2347" tests="21" untested="1709" untested_modscope="1" shown_tests="21" tests_capped="0" shown_untested="25" untested_capped="1" script_gates_unmodelled="1118" script_gates_registered="1049" script_gates_mapped="336" script_gates_unresol … [line truncated: 456 more bytes on this line]
<t p="test/searchkernel_harness.cpp" hops="1" run="bash test/binoverridecheck.sh"/>
<t p="test/verify_radix.cpp" hops="1" run="bash test/greptiercheck.sh"/>
<t p="test/adaptivecutshapefix/adaptive_cut_shape_test.cpp" hops="2" run="bash test/adaptivecutshapecheck.sh"/>
<t p="test/cloneband_harness.cpp" hops="2" run="bash test/clonebandcheck.sh"/>
<t p="test/connectcore_harness.cpp" hops="2" run="bash test/connectcorecheck.sh"/>
<t p="test/forrowfeatures_unit.cpp" hops="2" run="bash test/forrowfeaturescheck.sh"/>
<g hops="2" n="2" p="test/fuzz/readers/readers_domain.cpp,test/fuzz/readers/readers_ingest.cpp" run_unknown="1"/>
<t p="test/type3clone_harness.cpp" hops="2" run="bash test/type3clonecheck.sh"/>
<t p="test/verify_csr.cpp" hops="2" run="bash test/a9disclosurecheck.sh"/>
<t p="test/whereelse_unit.cpp" hops="2" run="bash test/listedincheck.sh"/>
<t p="test/clonepersist_harness.cpp" hops="3" run="bash test/clonepersistcheck.sh"/>
<t p="test/extentsuspect_unit.cpp" hops="3" run="bash test/extentcheck.sh"/>
<t p="test/fileset_unit.cpp" hops="3" run="bash test/filesetcheck.sh"/>
<t p="test/fuzz/readers/readers_light.cpp" hops="3" run_unknown="1"/>
<t p="test/includeprecise_unit.cpp" hops="3" run="bash test/includeprecisecheck.sh"/>
<t p="test/rustimport_unit.cpp" hops="3" run="bash test/rustimportprecisecheck.sh"/>
<t p="test/shstatus_harness.cpp" hops="3" run="bash test/gateexitcheck.sh"/>
<t p="test/columnarcommafix/columnar_comma_test.cpp" hops="5" run="bash test/columnarcommacheck.sh"/>
<t p="test/binoverridecheck.sh" evidence="script_literal" run="bash test/binoverridecheck.sh"/>
<t p="test/searchcallcheck.sh" evidence="script_literal" run="bash test/searchcallcheck.sh"/>
<u sym="dispatchMcpLine" p="src/mcp.h" l="1157" ccx="808"/>
<u sym="runForLensPass" p="src/verbs_for.h" l="3913" ccx="727"/>
<u sym="dispatchMainBody" p="src/main.cpp" l="5483" ccx="528"/>
<u sym="computeDelta" p="src/quality.h" l="15501" ccx="294"/>
<u sym="runDefaultMap" p="src/main.cpp" l="1948" ccx="278"/>
<u sym="renderForLiteral" p="src/forliteral.h" l="4198" ccx="277"/>
<u sym="runStructureText" p="src/verbs_report.h" l="3570" ccx="270"/>
<u sym="runMaintenanceViews" p="src/verbs_report.h" l="1554" ccx="242"/>
… [18 more display lines; full output is 6685 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --quality-delta`

*Every row carries p="file:line", the gating rows are marked gating="1" and now bar= (the threshold each numeric row is judged against), and the exit-2 refusal prints a naming line on stderr; a gating row carries a pasteable next=.*

**exit code: 2** — **wall time: 55.99s**

`````
<!-- ripwire quality-delta schema=ripwire.quality-delta/v1: only what the change made WORSE vs baseline=: regressions= minor= gating=; <r kind= sym= p= was= now= gating= bar=>, <sa> acked. value-ref-excluded=N: internal functions kept off because a table, field or argument in another function or at file scope holds them (matched by name, not a proven call); a floor. at=: commit+dirty+shallow. next=: the one pasteable follow-up. stale=N: ack ledger rows whose target no longer applies (sa rows); never gating. stale_by_kind=: stale= split by ack kind (kind:N,...); the sa rows are collapsed. stale_next=: the call printing the sa rows and the full header. preexisting-worse=N: regressions on symbols that existed at baseline; they gate when major. new-symbol=N: NEW code; new-symbol rows never gate, except defect-shape format-arity, ceiling=, tangle. register-macro-excluded=N: symbols skipped: self-registering test/bench macros or Rust #[test]; a floor. declined-call-excluded=N: symbols kept out of dead-code only because a declined call may mean them; a floor. api-new-surface=N: new PUBLIC symbols; a count, never gates, not in regressions=. renames=/rename_window_commits=: git rename pairs read over that many commits, to re-file baseline and acks. acked_by_rename=/acked_by_content=: acked= suppressions matched via git renames / an equal body hash. renames_window_truncated=1: history is deeper than the rename window, older renames unread. r surface=: the api-surface tier, new-symbol or contract-change. acked=N: findings suppressed by the ack ledger, listed as sa rows; never gating. r sev=minor: a small numeric delta, counted in minor=, never gating (absent: major). r origin=new-symbol: a finding on NEW code; moved: its body left another name or file, never gating (absent: preexisting-worse). r at=class|file|dir: what a coupling-change row counts over: types (proven calls), files, or directories (the arch verb); on a clone row, each member's file:line in members=/sym= order. r tokens=: clone group size in normalized tokens (near pair: larger member; merged row: largest), on its duplication row or on the new-clone-of-reused-helper row that replaces it. r helper=: on new-clone-of-reused-helper, the reused helper (now= is its fan-in). r sim=/cover=: clone % alike (exact 100; near 2*LCS/(|a|+|b|), 80-99) / % of a member's body shared (LCS/|body|); floored, least. -->
<quality-delta schema="ripwire.quality-delta/v1" baseline="git-HEAD" regressions="8" minor="1" acked="0" stale="236" preexisting-worse="5" new-symbol="3" gating="4" register-macro-excluded="65" api-new-surface="2" at="2d6423b14+dirty" renames="203" rename_window_commits="400" acked_by_rename="0" ack … [line truncated: 308 more bytes on this line]
<r kind="api-surface" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey" was="1" now="2" surface="contract-change" p="src/infra/sortutil.h:373" gating="1" next="--expand=src/infra/sortutil.h:nonNegativeFloatDescKey"/>
<r kind="complexity" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="1" now="67" bar="15" p="src/infra/sortutil.h:313" gating="1" next="--expand=src/infra/sortutil.h:lessByScoreDescId"/>
<r kind="dead-code" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy" origin="new-symbol" p="src/infra/sortutil.h:383"/>
<r kind="dead-code" sym="src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions" origin="new-symbol" p="src/infra/sortutil.h:393"/>
<r kind="nesting" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="1" now="6" bar="4" p="src/infra/sortutil.h:313" gating="1" next="--expand=src/infra/sortutil.h:lessByScoreDescId"/>
<r kind="new-clone-of-reused-helper" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy | src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey" was="0" now="4" p="src/infra/sortutil.h:383" gating="1" tokens="59" sim="100" cover="100" at="src/infra/sortutil.h:383 | src/infra/s … [line truncated: 85 more bytes on this line]
<r kind="params" sym="src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions" was="0" now="8" bar="5" origin="new-symbol" p="src/infra/sortutil.h:393"/>
<r kind="verbosity" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="8" now="47" bar="60" sev="minor" p="src/infra/sortutil.h:313"/>
</quality-delta>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
ripwire: --quality-delta gating: 4 preexisting-worse major finding(s); first: api-surface src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey at src/infra/sortutil.h:373 (was=1 now=2)
`````

## `./build/ripwire . --quality-delta --legend=full`

*The same gating report under --legend=full — same rows, same exit 2; the default compact comment (schema="ripwire.quality-delta/v1", the shape an agent's edit loop should run) becomes ~4 KB of prose legend.*

**exit code: 2** — **wall time: 25.41s**

`````
<!-- ripwire quality-delta: only what a change made WORSE against the floor baseline= names below. Descriptive: weigh and fix the real ones, do not game the number (a wrong abstraction beats a low score). SIXTEEN KINDS; kind= on every row names which one: complexity over the ccx bar, verbosity (LOC), nesting, params, duplication, dead-code, api-surface (new public contract drift), error-masking, short-horizon-churn, new-clone-of-reused-helper, placeholder (added stub/TODO), defect-shape (defect= names it), tangle (a long function's nesting, deep share and steering locals), coupling, super-linear (report-only), perf-shape (a hint: rule= names the shape). THREE independent axes, in this order: (1) acked findings are suppressed entirely (acked= counts them); (2) ORIGIN — a finding on a symbol that EXISTED at the baseline is preexisting-worse (no origin attribute), one that exists only because the code is NEW carries origin="new-symbol"; (3) MATERIALITY — a small numeric delta is sev="minor", and minor= counts them. EXIT 2 fires only on a gating row (gating=): unacked, in-scope, major, and preexisting-worse or a new-symbol exception — new-symbol rows never gate, except defect-shape format-arity, a new function at the ceiling and a tangled new function. Exit 0 is no verdict on new or minor rows: read them. Clone kinds are new-symbol only when EVERY member is new; short-horizon-churn is preexisting by construction. preexisting-worse= and new-symbol= partition regressions=. stale= is a FOURTH axis, never gating and never counted in regressions=: rows in the .ripwire_quality_acks ledger whose target no longer applies. api-new-surface= COUNTS the new PUBLIC symbols (never gates, not in regressions=, printed even at zero). register-macro-excluded= is a FLOOR, not a finding: symbols this run excluded from the dead-code kind because their own definition is a registered self-registering test/benchmark macro call. Never gates, never counted in regressions=, printed even at zero (zero: none excluded, not a skipped check). A gating row's next= is the one pasteable follow-up: expand on FILE:NAME, the body to fix (a duplication row names a SET and carries none). bar= on a complexity/verbosity/nesting/params row is the threshold now= is judged against (ccx 15, loc 60, nest 4, params 5). baseline="git-HEAD" means no sidecar existed, so the working tree was auto-compared against the HEAD tree — anything already committed cannot appear. at= is the git commit (plus a dirty marker when the working tree differs) this list was computed at. The registered families are doctest/Catch2 TEST_CASE, GoogleTest TEST/TEST_F/TEST_P, Google Benchmark BENCHMARK, plus any name a .ripwire_config register_macros= line adds; each registers itself through a static initializer the call graph cannot see, so zero in-edges on one is not evidence of anything. Rust #[test] and #[tokio::test] functions count too: the test harness calls them, and no call in the tree names them. declined-call-excluded= is a FLOOR, not a finding: symbols this run kept out of the dead-code kind only because a call the resolver declined to bind (the map's declined=) could have meant them. Never gates; absent at zero. value-ref-excluded= is a FLOOR, not a finding: symbols this run kept out of the dead-code kind only because a table, field, argument or registering decorator holds them as a VALUE (matched by name; it is not a proven call; the callers verb lists the sites; @classmethod-style wrappers do not count), the --dead-code verb's own rule. Never gates; absent at zero. IDENTITY across a rename or a move: a finding is keyed path::scope::name, which a rename would destroy, so the baseline and the .ripwire_quality_acks ledger are both re-filed into the CURRENT tree's identity before either is read, by two EXACT mechanisms — git's own rename record, and equality of a whitespace-and-name-scrubbed body hash — never a similarity heuristic. renames= is how many rename pairs were read (with no ledger, only the uncommitted renames or the A..B range, and the family appears only when one was read), rename_window_commits= how deep the commit window went, acked_by_rename= and acked_by_content= how many of the acked= suppressions each mechanism is responsible for. Three appear ONLY when true, so an absent one is not a silent no: renames_window_truncated= (history is deeper than the window), renames_truncated= (the pair cap was hit), renames_ambiguous= (an ancestor two current symbols both claim — refused rather than guessed). ORIGIN reads the re-filed baseline too, so a regression carried in with a rename is judged preexisting-worse and GATES instead of slipping through as new-symbol. FLOORS, stated because silence here would read as a guarantee: the two clone kinds key on a member-SET hash and are NOT re-filed, so a clone ack still dies on a rename (a clone group itself is held across a file rename git recorded); ORIGIN follows the rename record and an unchanged body (whitespace and its own name aside): a function keeps its identity across a rename or move git recorded no rename for when its body did not change; one whose body also changed reads as new-symbol, or as moved (never gating) when it is over a bar and nearly unchanged. ROWS: sym= is the canonical id the finding regressed on; was= and now= carry the before/after value for the numeric kinds; p="path:line" is the locator (root-relative; the first-sorting member for the clone kinds; omitted, never faked, when none resolves). churn= and surface= are per-kind classification facets (short-horizon-churn's self/ambient split; api-surface's new-symbol/contract-change tier). churn= facets never gate alone: the kind gates only on 2+ COMMITTED in-window rewrites of the edited lines. Every row the header's gating= counter counts also carries a gating attribute set to 1 — marked positively, never by the ABSENCE of sev or origin. CLONE ROWS name the whole group: members= its ids (sym= on new-clone-of-reused-helper, whose now= is the helper's fan-in), tokens= its size in normalized tokens (a near pair's larger member), at= each member's file:line, in members=/sym= order. idiom= is a RECOGNIZED BODY SHAPE all members spell, from a closed set of five (threshold-ladder, switch-name-table, builder-chain, one-statement, call-sequence). idiom= alone changes nothing; a group that ALSO shares no non-keyword identifier between any two members, sits in pairwise-distinct enclosing contexts, and stays under 80 normalized tokens is an idiom COLLISION rather than a copy, and is reported minor instead of gating. Break any one of those and it gates as before, idiom= and all: two bucketing ladders over the SAME enum are a copy. The shape is read off the body's token stream and not a parse tree, so a macro-assembled body classifies as whatever its raw tokens spell — the name is printed so a reader can overrule it. sim= % alike, floored: 100 exact, else 2*LCS/(|a|+|b|) over the whole normalized bodies (the near matcher's ratio, 80-99); cover= % of a member's own body the copy shares, LCS/|body|, least over members (200 tokens sharing 40 reads 20); both absent if a body was unreadable, changed since the scan, or past 4096 tokens. new-clone-of-reused-helper is the one row for its clone group: duplication finds the same group, so no duplication row is printed beside it. sym= is the member list, helper= the reused helper, now= its fan-in (tokens= and at= read as on every clone row). stale_by_kind= splits stale= by ack kind (kind:N, comma-separated): the stale sa rows are always collapsed to these counts (r rows never are), and stale_next= is the call that prints them. -->
<quality-delta baseline="git-HEAD" regressions="8" minor="1" acked="0" stale="236" preexisting-worse="5" new-symbol="3" gating="4" register-macro-excluded="65" api-new-surface="2" at="2d6423b14+dirty" renames="203" rename_window_commits="400" acked_by_rename="0" acked_by_content="0" renames_window_t … [line truncated: 274 more bytes on this line]
<r kind="api-surface" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey" was="1" now="2" surface="contract-change" p="src/infra/sortutil.h:373" gating="1" next="--expand=src/infra/sortutil.h:nonNegativeFloatDescKey"/>
<r kind="complexity" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="1" now="67" bar="15" p="src/infra/sortutil.h:313" gating="1" next="--expand=src/infra/sortutil.h:lessByScoreDescId"/>
<r kind="dead-code" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy" origin="new-symbol" p="src/infra/sortutil.h:383"/>
<r kind="dead-code" sym="src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions" origin="new-symbol" p="src/infra/sortutil.h:393"/>
<r kind="nesting" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="1" now="6" bar="4" p="src/infra/sortutil.h:313" gating="1" next="--expand=src/infra/sortutil.h:lessByScoreDescId"/>
<r kind="new-clone-of-reused-helper" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy | src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey" was="0" now="4" p="src/infra/sortutil.h:383" gating="1" tokens="59" sim="100" cover="100" at="src/infra/sortutil.h:383 | src/infra/s … [line truncated: 85 more bytes on this line]
<r kind="params" sym="src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions" was="0" now="8" bar="5" origin="new-symbol" p="src/infra/sortutil.h:393"/>
<r kind="verbosity" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="8" now="47" bar="60" sev="minor" p="src/infra/sortutil.h:313"/>
</quality-delta>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
ripwire: --quality-delta gating: 4 preexisting-worse major finding(s); first: api-surface src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey at src/infra/sortutil.h:373 (was=1 now=2)
`````

## `./build/ripwire . --quality-delta --json`

*The same findings as JSON (one of the CI/scripting verbs --json supports) — same exit 2 as the XML form.*

**exit code: 2** — **wall time: 33.10s**

`````
{"baseline":"git-HEAD","regressions":8,"minor":1,"acked":0,"stale":236,"preexisting-worse":5,"new-symbol":3,"gating":4,"register-macro-excluded":65,"api-new-surface":2,"at":"2d6423b14+dirty","renames":203,"rename_window_commits":400,"acked_by_rename":0,"acked_by_content":0,"renames_window_truncated" … [line truncated: 241 more bytes on this line]
{"kind":"complexity","sym":"src/infra/sortutil.h::rw::sortutil::lessByScoreDescId","was":1,"now":67,"p":"src/infra/sortutil.h:313","gating":true},
{"kind":"dead-code","sym":"src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy","p":"src/infra/sortutil.h:383","origin":"new-symbol"},
{"kind":"dead-code","sym":"src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions","p":"src/infra/sortutil.h:393","origin":"new-symbol"},
{"kind":"nesting","sym":"src/infra/sortutil.h::rw::sortutil::lessByScoreDescId","was":1,"now":6,"p":"src/infra/sortutil.h:313","gating":true},
{"kind":"new-clone-of-reused-helper","sym":"src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy | src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey","was":0,"now":4,"p":"src/infra/sortutil.h:383","gating":true,"tokens":59,"sim":100,"cover":100,"at":"src/infra/sortutil.h:383 | sr … [line truncated: 96 more bytes on this line]
{"kind":"params","sym":"src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions","was":0,"now":8,"p":"src/infra/sortutil.h:393","origin":"new-symbol"},
{"kind":"verbosity","sym":"src/infra/sortutil.h::rw::sortutil::lessByScoreDescId","was":8,"now":47,"p":"src/infra/sortutil.h:313","sev":"minor"}],
"stale_by_kind":"api-surface:27,complexity:22,dead-code:9,duplication:83,nesting:6,new-clone-of-reused-helper:34,params:3,short-horizon-churn:17,tangle:1,verbosity:34","stale_next":"--quality-delta --show-stale --json"}
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
ripwire: --quality-delta gating: 4 preexisting-worse major finding(s); first: api-surface src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey at src/infra/sortutil.h:373 (was=1 now=2)
ripwire: history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file mo … [line truncated: 331 more bytes on this line]
`````

## `./build/ripwire . --quality-delta --quality-ack --ack-only=zzznope`

*NEW FLAG: --ack-only matching nothing REFUSES rather than falling back to acking everything.*

**exit code: 1** — **wall time: 23.52s**

`````
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
ripwire: ack provenance backfill — 0 clone row(s) reconstructed from the current tree, 178 re-derived, 57 left UNVERIFIED (their group was not found here — a floor, not proof it is gone), 55 left legacy (member set not found cloning here — a floor, not proof it is gone), 1284 ineligible (no cu … [line truncated: 200 more bytes on this line]
ripwire: --ack-only=zzznope matched none of the 9 finding(s) — nothing written
`````

## `./build/ripwire . --quality-delta --quality-ack --ack-only=api-surface`

*NEW FLAG: ack only the api-surface findings — a per-finding ratchet instead of a rubber stamp.*

**wall time: 17.57s**

`````
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
ripwire: ack provenance backfill — 0 clone row(s) reconstructed from the current tree, 178 re-derived, 57 left UNVERIFIED (their group was not found here — a floor, not proof it is gone), 55 left legacy (member set not found cloning here — a floor, not proof it is gone), 1284 ineligible (no cu … [line truncated: 200 more bytes on this line]
ripwire: acknowledged 1 of 9 finding(s) (8 left UNACKED by --ack-only, 0 already acked) → ./.ripwire_quality_acks
`````

## `./build/ripwire . --quality-delta`

*Re-run after the partial ack: acked=3, the rest still gate (exit 2).*

**exit code: 2** — **wall time: 21.11s**

`````
<!-- ripwire quality-delta schema=ripwire.quality-delta/v1: only what the change made WORSE vs baseline=: regressions= minor= gating=; <r kind= sym= p= was= now= gating= bar=>, <sa> acked. value-ref-excluded=N: internal functions kept off because a table, field or argument in another function or at file scope holds them (matched by name, not a proven call); a floor. at=: commit+dirty+shallow. next=: the one pasteable follow-up. stale=N: ack ledger rows whose target no longer applies (sa rows); never gating. stale_by_kind=: stale= split by ack kind (kind:N,...); the sa rows are collapsed. stale_next=: the call printing the sa rows and the full header. preexisting-worse=N: regressions on symbols that existed at baseline; they gate when major. new-symbol=N: NEW code; new-symbol rows never gate, except defect-shape format-arity, ceiling=, tangle. register-macro-excluded=N: symbols skipped: self-registering test/bench macros or Rust #[test]; a floor. declined-call-excluded=N: symbols kept out of dead-code only because a declined call may mean them; a floor. api-new-surface=N: new PUBLIC symbols; a count, never gates, not in regressions=. renames=/rename_window_commits=: git rename pairs read over that many commits, to re-file baseline and acks. acked_by_rename=/acked_by_content=: acked= suppressions matched via git renames / an equal body hash. renames_window_truncated=1: history is deeper than the rename window, older renames unread. acked=N: findings suppressed by the ack ledger, listed as sa rows; never gating. r sev=minor: a small numeric delta, counted in minor=, never gating (absent: major). r origin=new-symbol: a finding on NEW code; moved: its body left another name or file, never gating (absent: preexisting-worse). r at=class|file|dir: what a coupling-change row counts over: types (proven calls), files, or directories (the arch verb); on a clone row, each member's file:line in members=/sym= order. r tokens=: clone group size in normalized tokens (near pair: larger member; merged row: largest), on its duplication row or on the new-clone-of-reused-helper row that replaces it. r helper=: on new-clone-of-reused-helper, the reused helper (now= is its fan-in). r sim=/cover=: clone % alike (exact 100; near 2*LCS/(|a|+|b|), 80-99) / % of a member's body shared (LCS/|body|); floored, least. -->
<quality-delta schema="ripwire.quality-delta/v1" baseline="git-HEAD" regressions="7" minor="1" acked="1" stale="236" preexisting-worse="4" new-symbol="3" gating="3" register-macro-excluded="65" api-new-surface="2" at="2d6423b14+dirty" renames="203" rename_window_commits="400" acked_by_rename="0" ack … [line truncated: 308 more bytes on this line]
<r kind="complexity" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="1" now="67" bar="15" p="src/infra/sortutil.h:313" gating="1" next="--expand=src/infra/sortutil.h:lessByScoreDescId"/>
<r kind="dead-code" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy" origin="new-symbol" p="src/infra/sortutil.h:383"/>
<r kind="dead-code" sym="src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions" origin="new-symbol" p="src/infra/sortutil.h:393"/>
<r kind="nesting" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="1" now="6" bar="4" p="src/infra/sortutil.h:313" gating="1" next="--expand=src/infra/sortutil.h:lessByScoreDescId"/>
<r kind="new-clone-of-reused-helper" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy | src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey" was="0" now="4" p="src/infra/sortutil.h:383" gating="1" tokens="59" sim="100" cover="100" at="src/infra/sortutil.h:383 | src/infra/s … [line truncated: 85 more bytes on this line]
<r kind="params" sym="src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions" was="0" now="8" bar="5" origin="new-symbol" p="src/infra/sortutil.h:393"/>
<r kind="verbosity" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="8" now="47" bar="60" sev="minor" p="src/infra/sortutil.h:313"/>
</quality-delta>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
ripwire: --quality-delta gating: 3 preexisting-worse major finding(s); first: complexity src/infra/sortutil.h::rw::sortutil::lessByScoreDescId at src/infra/sortutil.h:313 (was=1 now=67)
`````

## `./build/ripwire . --ack-only=gating`

*--ack-only WITHOUT --quality-ack REFUSES loudly (exit 1, the pairing named) — it used to be silently ignored.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --ack-only=SUBSTR narrows --quality-ack — pass both (e.g. ripwire <dir> --quality-delta --ack-only=contract-change --quality-ack="reason")
`````

## `./build/ripwire . --edit-check=nonNegativeFloatDescKey`

*A real contract-change: was=1 now=2 params, with the call sites that are now provably incompatible, and a pasteable next= (--uses=SYM) on the root.*

**wall time: 2.96s**

`````
<!-- ripwire edit-check schema=ripwire.edit-check/v1: sym='s contract NOW vs HEAD: status=unchanged|new-symbol|contract-change; <c n= p= incompatible=1 sites_l=> callers. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. next=: the one pasteable follow-up. defs=N: overloads at this site (same file, scope, name) folded into one contract; params compared by MAX. callers=N: callers of sym= (the c rows' total; a floor). t=: sym='s kind (fn|cls|...). -->
<edit-check schema="ripwire.edit-check/v1" sym="nonNegativeFloatDescKey" t="fn" p="src/infra/sortutil.h:373" status="contract-change" defs="1" params_was="1" params_now="2" public_was="1" public_now="1" defs_was="1" defs_now="1" change="params,broken-callers" callers="4" incompatible="4" at="2d6423b … [line truncated: 161 more bytes on this line]
<c n="benchScores" p="bench/bench_radix_ab.cpp:133" incompatible="1" sites_l="146,152"/>
<c n="benchAdaptive" p="bench/bench_radix_ab.cpp:157" incompatible="1" sites_l="162"/>
<c n="radixSortNonNegativeFloatsDesc" p="src/infra/sortutil.h:402" incompatible="1" sites_l="411"/>
<c n="radixSortByScoreDescId" p="src/infra/sortutil.h:417" incompatible="1" sites_l="477"/>
</edit-check>
`````

## `./build/ripwire . --edit-check=nonNegativeFloatDescKey --legend=full`

*The same verdict under --legend=full: the default's one compact comment (the post-edit reflex at its cheapest) becomes ~5.7 KB of prose legend, every <c incompatible=> row identical.*

**wall time: 2.02s**

`````
<!-- ripwire edit-check: SYM's contract (param count + publicness) NOW vs git HEAD — unchanged/new-symbol/contract-change, or no-baseline when the root has no git HEAD to compare against (not a repository, or no commit yet): then NOTHING is claimed about the contract, and a symbol is never called new for want of a baseline — plus its 1-hop callers. A caller is flagged incompatible="1" when its argument count was reliably counted and NO definition in the folded set could accept it: every one's accepted arity RANGE excludes it. A variadic or defaulted definition accepts a range (read off the signature for C, C++, Rust and Go; elsewhere a wildcard), and an implicit-receiver definition (a Python/Ruby method, whose params counts the self/cls the call site never writes) is never flagged. That makes the ARITY half one-sided — a call the compared definitions could accept is never flagged — but it is NOT a proof that the call site binds to THIS definition. Call edges are matched by NAME, so a receiver-qualified call to a same-named callee this tool does not index (a standard-library or third-party method) is measured against the one definition it does index; a clean, compiling tree can therefore carry a nonzero incompatible= with nothing edited at all, and on a widely-shared name it can be most of that name's callers. Read incompatible= as a fact about the tree as it stands — call sites worth OPENING, not a verdict — and status= as a fact about the edit. Warm path hits the qheadsnap/qsnap cache — never a full quality-delta style recompute. defs= is how many DEFINITIONS at this site (same file, same scope, same name — the overload set) are folded into this one contract; a selector matching more than one SITE is refused instead, so defs= only ever counts overloads. params_was and params_now are the MAX over that set on each side (the same MAX the baseline snapshot stores), and publicness is the OR. That MAX has TWO consequences, in opposite directions. It can read like a break and not be one: adding a WIDER overload beside an unchanged one raises params_now with no existing definition altered, so it reports status="contract-change" with incompatible="0" and a def row still carrying the old parameter count — no seen caller breaks. And it can read like safety and not be: REMOVING an overload whose parameter count is BELOW the MAX moves neither number, because the MAX survives on both sides, while the call site that used the removed definition no longer binds. defs_was=/defs_now= is what closes that: the count of definitions sharing this symbol's DEFINITION SITE — same file, same scope, same name — on each side. That is the population the baseline snapshot buckets by, so the two numbers answer the same question and are equal on an unedited tree. A same-named definition in ANOTHER FILE is a different contract and is counted on neither side, so defs_now= agrees with the root's defs= by construction and only defs_was= can move it. status is therefore the join of THREE was-vs-now facts — the params MAX, publicness, and the definition COUNT — and change= names which of them carried it. change= adds broken-callers when a seen caller is also flagged, but never on its own — for the reason stated at the top: incompatible= describes the TREE and status= describes the EDIT, so a headline must not turn on it. RESIDUAL: an overload whose arity changes BELOW the MAX while the COUNT stays the same moves none of the three. The root's incompatible= is the COUNT of flagged callers (a c row's incompatible="1" is the per-caller flag). sites_l= rides on a flagged row only: a c row's p= is where that CALLER is DEFINED, and sites_l= is the ascending LINE list of its call-role reference sites to this name — the lines to open, the same rows the uses verb prints, including the ones whose argument count could not be counted (so sites_l= can be wider than the evidence the flag rests on). Two calls on one line are ONE site. p= is the definition the selector resolved to; when defs is above 1 EVERY folded definition is listed as its own def row (p=, t=, params=), which is what tells a widened single definition apart from an added overload. At defs="1" no def row is emitted: the root's own p=/t= is that definition, and params_now is its parameter count. next= is the one pasteable follow-up: on a contract-change the uses verb on SYM (the call sites), otherwise the test gate on the definition's file. est_tokens= prices THIS document, through the tool's ONE emitted-bytes estimator. counts_floor="1" means every count here is a FLOOR, never a total: edges are extracted from source TEXT by NAME. Missing: dynamic dispatch (virtual/interface/duck-typed), a most-vexing-parse declaration with no call expression, a function-pointer/callback bound to more than one function in scope (reassigned, table-indexed, lambda-bound, or address-taken/reference-bound), and a plain-name binding (fp=handler) whose variable type is not PROVABLY a function pointer (a same-file typedef/declarator; a HEADER typedef is missed; auto/template types are read as unpinned, so KEPT). A macro-generated call site is role="macro" only when its name uniquely names an indexed function-like #define (C-family, t="macro"); a shared name stays a plain call, an unindexed macro is no edge. Read a zero as "none found", never as "none exists". graph_ambiguous=/graph_unresolved= are the whole graph's resolver gauge (calls split over several defs / calls whose in-repo defs were all language-filtered), the map header's ambiguous=/unresolved=. graph_unindexed=N is a third gauge: files no grammar could read (the map header's unindexed=), whose calls raise neither gauge above; absent when zero, and so is this sentence. COUNTING UNIT differs by verb: callers, callees, edit-check, graph-query and pr-context counts are DISTINCT SYMBOLS (repeated calls from one caller, and calls to two overloads, collapse into ONE row; multiplicity survives only in the call graph's edge weight). The reach counts (impact's reaches=, pr-context's dependents=) are the size of a transitive reach SET, each symbol counted once. The uses verb counts call SITES, one row per occurrence — a larger count there for the same symbol is these units agreeing, not disagreeing. The map header's edges= is a unit again different — distinct (caller,callee) PAIRS — and that document carries neither this marker nor this clause. -->
<edit-check sym="nonNegativeFloatDescKey" t="fn" p="src/infra/sortutil.h:373" status="contract-change" defs="1" params_was="1" params_now="2" public_was="1" public_now="1" defs_was="1" defs_now="1" change="params,broken-callers" callers="4" incompatible="4" at="2d6423b14+dirty" graph_ambiguous="4731 … [line truncated: 131 more bytes on this line]
<c n="benchScores" p="bench/bench_radix_ab.cpp:133" incompatible="1" sites_l="146,152"/>
<c n="benchAdaptive" p="bench/bench_radix_ab.cpp:157" incompatible="1" sites_l="162"/>
<c n="radixSortNonNegativeFloatsDesc" p="src/infra/sortutil.h:402" incompatible="1" sites_l="411"/>
<c n="radixSortByScoreDescId" p="src/infra/sortutil.h:417" incompatible="1" sites_l="477"/>
</edit-check>
`````

## `./build/ripwire . --pr-context`

*The review-evidence bundle with an actual changed file.*

**wall time: 8.25s**

`````
<!-- ripwire pr-context schema=ripwire.pr-context/v1: review bundle per changed file vs base=: symbols, callers, blast radius, tests, owners. window: shown= capped= (capped=1 cut). counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. run_unknown=1: no runner derivable (a guess would be worse). <g n= p=a,b,c>: n runner-less rows with equal attrs as ONE row, paths verbatim; a path holding ',' is never grouped, so p= splits into exactly n=; shown=/total= over these rows counts test FILES. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. truncated=: what the trim ladder dropped to fit budget_tokens= (budget-floor-exceeded: still over). direction=: side reviewed: worktree-since-head, head-since-fork or head-since-ref-tip. skipped_mode_only=N: mode-only (chmod) diffs left out of the changed files; renames stay in. trim_level=0-4: trim ladder step taken to fit budget_tokens= (0 none, 4 counts only); raise token-budget. budget_default=1: the default 8000-token budget applied (no token-budget or max-tokens given). commits=N: this file's commits in window=; 0 = the window could not look, not no partners. partners=N: co-change partners NOT in the diff; rows are its top shown= (the cochange verb lists all). dependents=N: distinct symbols transitively calling this file's symbols (reach set, a FLOOR). files_other=N: non-changed files among those reached; the f rows are its top shown=. authors=N: distinct authors of this file (0 = no git data). bf=1: one author holds over 80% of recency-weighted commits (bus-factor risk). files=N: changed files in the diff (shown= of them listed). file symbols=: indexed symbols in that changed file. changed-symbols count= / tests count=: that section's full count (shown= of it listed). tests count=: test files reaching this file (shown= of them listed). impact files=: files holding the transitive callers (dependents=). impactf deps=: transitive callers in that file. test run=: the command that runs that test file (run_unknown=1: none derivable). author email=/share=: a committer of this file / its fraction of the recency-weighted commits. s callers=N: direct callers of that changed symbol; caller rows are its top shown= (callers verb: all). s t= n= / caller t= n=: a changed symbol's / one of its callers' kind and name. -->
<pr-context schema="ripwire.pr-context/v1" base="working-tree" root="." direction="worktree-since-head" files="1" skipped_mode_only="0" budget_tokens="8000" est_tokens="5489" trim_level="1" truncated="list-caps-reduced" budget_default="1" at="2d6423b14+dirty" graph_ambiguous="4731" graph_unresolved= … [line truncated: 47 more bytes on this line]
<file p="src/infra/sortutil.h" symbols="35">
<impact dependents="2347" files="231" files_other="231" shown="8" capped="1">
<f p="src/graph.h" deps="166"/>
<f p="src/quality.h" deps="123"/>
<f p="src/resolve.h" deps="102"/>
<f p="src/receiverevidence.h" deps="100"/>
<f p="src/defectshape.h" deps="69"/>
<f p="src/valuerefindex.h" deps="57"/>
<f p="src/verbs_for.h" deps="48"/>
<f p="src/serialize.h" deps="47"/>
</impact>
<tests count="19" shown="12" capped="1">
<test p="test/adaptivecutshapefix/adaptive_cut_shape_test.cpp" run="bash test/adaptivecutshapecheck.sh"/>
<test p="test/cloneband_harness.cpp" run="bash test/clonebandcheck.sh"/>
<test p="test/clonepersist_harness.cpp" run="bash test/clonepersistcheck.sh"/>
<test p="test/columnarcommafix/columnar_comma_test.cpp" run="bash test/columnarcommacheck.sh"/>
<test p="test/connectcore_harness.cpp" run="bash test/connectcorecheck.sh"/>
<test p="test/extentsuspect_unit.cpp" run="bash test/extentcheck.sh"/>
<test p="test/fileset_unit.cpp" run="bash test/filesetcheck.sh"/>
<test p="test/forrowfeatures_unit.cpp" run="bash test/forrowfeaturescheck.sh"/>
<g n="3" p="test/fuzz/readers/readers_domain.cpp,test/fuzz/readers/readers_ingest.cpp,test/fuzz/readers/readers_light.cpp" run_unknown="1"/>
<test p="test/includeprecise_unit.cpp" run="bash test/includeprecisecheck.sh"/>
</tests>
<changed-symbols count="35">
<s t="fn" n="svCompare" p="src/infra/sortutil.h:40" callers="3" shown="3" capped="0">
<caller t="method" n="operator&lt;=&gt;" p="src/infra/internedtext.h:347"/>
<caller t="method" n="operator&lt;=&gt;" p="src/infra/internedtext.h:353"/>
<caller t="fn" n="svLess" p="src/infra/sortutil.h:56"/>
… [169 more display lines; full output is 13722 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --map-diff --top-k=5`

*The map re-ranked with a teleport toward the changed file (changed=1 here, not 0).*

**wall time: 3.85s**

`````
<!-- ripwire map-diff schema=ripwire.map-diff/v1: the ranked map anchored at at=: what the diff touched, the map's row vocabulary. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. pr_iters=N: PageRank iterations. declined=K: K call sites without edges, including inert Elixir quote sites after unquote/unquote_splicing re-entry. external=K: K calls proven outside the tree, no edge. locality_pinned=K: K calls pinned by locality alone (a guess). extent_suspect_syms=K: K defs failed containment, corpus-wide. macro_blanked_files=K: K files indexed from a macro-blanked re-parse. prov=scip|binding|import|split|final-segment: how that <c> edge bound (absent: one unique name); split = one arm of an amb= pick; final-segment = a qualified type matched by last name only. files=/symbols=: files and symbols indexed; edges= distinct call edges; shown= symbols printed, a merged row counting each def; ambiguous= calls split over several defs, corpus-wide; unresolved= calls with in-tree evidence and no edge (every def language-filtered or unreachable, or binding refused); order= rows by rank (important-first, important-last; (auto:fill) = flipped past a size threshold) or by path (stable). changed=K: K indexed git-changed files seed the PageRank teleport (0: uniform, incl. no git). skipped_oversize=K: K files over a size ceiling, not indexed. unindexed=ext:N: N text files of that extension no grammar reads (6 extensions at most). unindexed_exts=E: E such extensions in all, the list cut. sc=: enclosing scope; the full id is p::sc::n (p= of the row or its <f>) and selectors take it. amb=K: K calls split over several defs. layer=: built-in arch layer (game|infra|render|math|audio|ai|test) from a dir name in p=; absent if none. f p=: a file; s t= n=: kind, name; c n=: a resolved callee. s k=: rank. -->
<!-- files=5324 symbols=53442 edges=55371 shown=5 est_tokens=1151 ambiguous=4731 unresolved=22968 locality_pinned=15 external=14230 declined=53474 extent_suspect_syms=12 macro_blanked_files=7 changed=1 skipped_oversize=15 unindexed="tsv:135,txt:96,xml:62,jsonl:33,mod:33,scm:25" unindexed_exts=24 order=important-first -->
<r schema="ripwire.map-diff/v1" at="2d6423b14+dirty" root="." est_tokens="1151" pr_iters="28">
<f p="src/infra/sortutil.h" layer="infra">
<s t="fn" n="runPartition" sc="search_detail" k="0.0947">
<c n="partitionPointBranchless"/>
<c n="partitionPointBisect"/>
</s>
<s t="fn" n="lowerBoundN" sc="search_detail" k="0.0629">
<c n="runPartition"/>
</s>
<s t="fn" n="partitionPointBranchless" sc="search_detail" amb="1" k="0.0512">
<c n="RW_UNPREDICTABLE" prov="split"/>
<c n="RW_UNPREDICTABLE" prov="split"/>
</s>
<s t="fn" n="partitionPointBisect" sc="search_detail" k="0.0512">
</s>
<s t="fn" n="upperBoundN" sc="search_detail" k="0.0356">
<c n="runPartition"/>
</s>
</f>
</r>
`````

## `./build/ripwire . --clones`

*The duplicated helper the sandbox edit introduced shows up as a clone group.*

**wall time: 6.84s**

`````
<!-- ripwire clones schema=ripwire.clones/v1: similar normalized-token bodies: <group type=2|3 gid= tokens= n= similarity=> of <f n= p=>; dup_loc=/dup_pct=; a group can span LANGUAGES and prints none, read p=. window: shown= total= capped= has_more= next_offset= offset= limit= (capped=1 cut; next_offset= pastes as offset=). root=: p= relative to it. next=: the one pasteable follow-up. groups=/type3=: Type-2 and Type-3 group totals over all groups; total= is their sum. exempt_groups=N: groups whose members all sit on fixture/shell-runner paths quality-delta duplication ignores. idiom_groups=/demoted_groups=: groups of one recognized idiom / those quality-delta demotes to minor; floors. clone_groups=N: clusters after merging pairs (rows sharing gid=); a floor under type3_capped=1. total_loc=N: lines of every function body the detector considered; dup_pct= is dup_loc= over it. block=N: type=block rows, two bodies not alike as wholes sharing one contiguous 60+ token run; block_capped=1: the seed list was cut, a floor. group exempt=fixture|shell-runner: every member is on such a path; quality-delta duplication ignores it. group idiom=: the recognized shape every member spells: threshold-ladder, switch-name-table, builder-chain, one-statement, call-sequence. group type=block share=/lines=: the shared run over the smaller body / its line span; each f p= is the line the run starts on in that member. -->
<clones schema="ripwire.clones/v1" groups="215" type3="1216" exempt_groups="1020" idiom_groups="82" demoted_groups="46" clone_groups="561" dup_loc="12907" total_loc="388901" dup_pct="3.3" block="329" shown="83" capped="1" total="1760" has_more="1" next_offset="83" offset="0" limit="0" root="." next= … [line truncated: 23 more bytes on this line]
<group type="2" gid="375" tokens="605" n="2" exempt="fixture">
<f n="deskFiller" p="test/expandwindowfix/desk.ts:123"/>
<f n="gadgetFiller" p="test/expandwindowfix/gadget.h:131"/>
</group>
<group type="2" gid="49" tokens="338" n="3">
<f n="rw_is_ripwire_call" p="hooks/ripwire-claude-route.sh:191"/>
<f n="rw_is_ripwire_call" p="hooks/ripwire-codex-route.sh:104"/>
<f n="rw_is_ripwire_call" p="hooks/ripwire-nudge.sh:714"/>
</group>
<group type="2" gid="338" tokens="213" n="2" exempt="shell-runner">
<f n="call_sites" p="test/declinecheck.sh:116"/>
<f n="call_sites" p="test/usesselectorcheck.sh:55"/>
</group>
<group type="2" gid="468" tokens="211" n="4" exempt="shell-runner">
<f n="batch_sub" p="test/mcpclidiffcheck.sh:64"/>
<f n="batch_sub" p="test/mcptranchecheck.sh:55"/>
<f n="batch_sub" p="test/mcpw2fixcheck.sh:52"/>
<f n="batch_sub" p="test/mcpw3fixcheck.sh:51"/>
</group>
<group type="2" gid="280" tokens="210" n="2" exempt="shell-runner">
<f n="mcpfor" p="test/anchorhonestycheck.sh:41"/>
<f n="mcpfor" p="test/foranchornscheck.sh:33"/>
</group>
<group type="2" gid="495" tokens="198" n="2" exempt="shell-runner">
<f n="classify" p="test/preludevetocheck.sh:41"/>
<f n="classify" p="test/rustmacropathcheck.sh:53"/>
</group>
<group type="2" gid="331" tokens="175" n="2" exempt="shell-runner">
… [417 more display lines; full output is 23230 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --stray-content=zz-orphan`

*CHANGED: a ref with NO merge base with HEAD now reports v="unknown" ok="0" in its own bucket — the absence of an answer, never a claim it is merged. (The sandbox carries a deliberately parentless branch built with `git commit-tree`; a shallow CI clone puts every ref here.)*

**wall time: 2.32s**

`````
<!-- ripwire stray-content schema=ripwire.stray-content/v1: per local ref, lines/symbols NOT in HEAD: <ref ok= v= base= stray=>; v=unknown = no merge base. at=: commit+dirty+shallow. head=: the HEAD commit, bare 9-hex sha (at= adds +dirty). head_ref=: HEAD's branch (HEAD when detached); that branch itself is not scanned. refs=N: local branches scanned (refs/heads only); unmerged + superseded + merged + unknown = refs. blobs=N: distinct git blobs read for the sweep. unmerged=N: refs whose authored work the live line genuinely lacks. superseded=N: refs whose work the live line re-implemented (removed the same base code). merged=N: refs whose work HEAD already has; omitted from the rows. name=: the local branch. tip=: the branch tip commit (9 hex). date=: the tip's committer date, YYYY-MM-DD. files=N: files with stray lines; rows capped at 12, a more element counts the rest (detail=1 lists all). ref superseded=N>: of this ref's stray= lines, those in files the live line re-implemented. unknown=N: refs that could not be analysed (v=unknown, e.g. no merge base); never counted merged. -->
<stray-content schema="ripwire.stray-content/v1" head="2d6423b14" head_ref="integration/train-072-r" refs="1" blobs="0" unmerged="0" superseded="0" merged="0" unknown="1" filter="zz-orphan" at="2d6423b14+dirty">
<ref name="zz-orphan-lane" tip="2dd2f74a3" date="2026-12-08" base="" ok="0" v="unknown" stray="0" files="0" superseded="0">
</ref>
</stray-content>
`````

stderr:

`````
[math degraded] crossref: no merge-base for ref (shallow clone or unrelated history?) — verdict is unknown, not merged  (crossref.h:1752, std::vector<RefPlumbing> rw::crossref::probeRefBases(const std::string &, const std::vector<RefInfo> &, const std::string &) — logged once per site)
`````

## `./build/ripwire . --stray-content=zz-orphan --plan`

*CHANGED: --plan surfaces those same refs as an <undetermined> row rather than silently dropping them.*

**wall time: 3.75s**

`````
<!-- ripwire landing-plan schema=ripwire.landing-plan/v1: stranded-work landing order across refs, fewest conflicts first. at=: commit+dirty+shallow. -->
<landing-plan schema="ripwire.landing-plan/v1" head="2d6423b14" refs="1" unmerged="0" superseded="0" merged="0" undetermined="1" scouted="0" bounded="0" scout-ok="1" at="2d6423b14+dirty">
<undetermined name="zz-orphan-lane" v="unknown" reason="no merge base with HEAD (shallow clone or unrelated history) — this ref could not be analysed, it is NOT known to be merged; deepen the clone and re-run"/>
</landing-plan>
`````

stderr:

`````
[math degraded] crossref: no merge-base for ref (shallow clone or unrelated history?) — verdict is unknown, not merged  (crossref.h:1752, std::vector<RefPlumbing> rw::crossref::probeRefBases(const std::string &, const std::vector<RefInfo> &, const std::string &) — logged once per site)
`````

## `./build/ripwire . --dmm`

*The DMM scalar on a REAL delta: the sandbox edit grew one unit past the nesting/complexity thresholds and added an 8-parameter one, so dmm is low and the three sub-scores say which property moved.*

**wall time: 10.95s**

`````
<!-- ripwire dmm schema=ripwire.dmm/v1: Delta Maintainability Model base=→target=: dmm= good/(good+bad) units by size_metric=; <p k= dmm= good= bad= d_low= d_high=>. at=: commit+dirty+shallow. available=0: no score at all (dmm=UNAVAILABLE, reason= says why); never read as 1.000 or 0.000. combine=pooled: root dmm= is summed good over summed good+bad of the 3 properties (ripwire's own). low_loc=/low_cx=/low_params=: a unit is LOW risk at or under these lines / cyclomatic / params. base_units=/base_volume=/target_units=/target_volume=: units with a body and their line span per side. -->
<dmm schema="ripwire.dmm/v1" base="2d6423b142829ddc95db30b278cd72de13184df3" target="working-tree" at="2d6423b14+dirty" available="1" combine="pooled" size_metric="physical-loc" low_loc="15" low_cx="5" low_params="2" dmm="0.142" good="23" bad="139" base_units="29819" base_volume="388847" target_unit … [line truncated: 33 more bytes on this line]
<p k="size" dmm="0.130" good="7" bad="47" d_low="7" d_high="47"/>
<p k="complexity" dmm="0.130" good="7" bad="47" d_low="7" d_high="47"/>
<p k="interfacing" dmm="0.167" good="9" bad="45" d_low="9" d_high="45"/>
</dmm>
`````

## `./build/ripwire . --quality-delta --scope=src/graph.h`

*OWNERSHIP partition for a shared tree: every regression here lives in src/infra/, so under a scope naming src/graph.h they ALL print under <out-of-scope> with a do-not-ack banner and never gate — scoped-out-gating= says how many would have.*

**wall time: 23.63s**

`````
<!-- ripwire quality-delta schema=ripwire.quality-delta/v1: only what the change made WORSE vs baseline=: regressions= minor= gating=; <r kind= sym= p= was= now= gating= bar=>, <sa> acked. value-ref-excluded=N: internal functions kept off because a table, field or argument in another function or at file scope holds them (matched by name, not a proven call); a floor. at=: commit+dirty+shallow. stale=N: ack ledger rows whose target no longer applies (sa rows); never gating. stale_by_kind=: stale= split by ack kind (kind:N,...); the sa rows are collapsed. stale_next=: the call printing the sa rows and the full header. preexisting-worse=N: regressions on symbols that existed at baseline; they gate when major. new-symbol=N: NEW code; new-symbol rows never gate, except defect-shape format-arity, ceiling=, tangle. register-macro-excluded=N: symbols skipped: self-registering test/bench macros or Rust #[test]; a floor. declined-call-excluded=N: symbols kept out of dead-code only because a declined call may mean them; a floor. api-new-surface=N: new PUBLIC symbols; a count, never gates, not in regressions=. renames=/rename_window_commits=: git rename pairs read over that many commits, to re-file baseline and acks. acked_by_rename=/acked_by_content=: acked= suppressions matched via git renames / an equal body hash. renames_window_truncated=1: history is deeper than the rename window, older renames unread. r surface=: the api-surface tier, new-symbol or contract-change. acked=N: findings suppressed by the ack ledger, listed as sa rows; never gating. r sev=minor: a small numeric delta, counted in minor=, never gating (absent: major). r origin=new-symbol: a finding on NEW code; moved: its body left another name or file, never gating (absent: preexisting-worse). r at=class|file|dir: what a coupling-change row counts over: types (proven calls), files, or directories (the arch verb); on a clone row, each member's file:line in members=/sym= order. r members=: a duplication row's clone member ids (a merged overlap: the union). r tokens=: clone group size in normalized tokens (near pair: larger member; merged row: largest), on its duplication row or on the new-clone-of-reused-helper row that replaces it. r helper=: on new-clone-of-reused-helper, the reused helper (now= is its fan-in). r sim=/cover=: clone % alike (exact 100; near 2*LCS/(|a|+|b|), 80-99) / % of a member's body shared (LCS/|body|); floored, least. -->
<quality-delta schema="ripwire.quality-delta/v1" baseline="git-HEAD" regressions="0" minor="0" acked="0" stale="236" preexisting-worse="0" new-symbol="0" gating="0" register-macro-excluded="65" api-new-surface="2" at="2d6423b14+dirty" renames="203" rename_window_commits="400" acked_by_rename="0" ack … [line truncated: 385 more bytes on this line]
<out-of-scope n="9" would-gate="4" note="not yours - do not ack: these rows lie outside the scope this run named. They are disclosed rather than hidden, they never gate this exit code, and the ack refuses to write them.">
<r kind="api-surface" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey" was="1" now="2" surface="contract-change" p="src/infra/sortutil.h:373"/>
<r kind="complexity" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="1" now="67" bar="15" p="src/infra/sortutil.h:313"/>
<r kind="dead-code" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy" origin="new-symbol" p="src/infra/sortutil.h:383"/>
<r kind="dead-code" sym="src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions" origin="new-symbol" p="src/infra/sortutil.h:393"/>
<r kind="duplication" members="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy | src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey" tokens="59" p="src/infra/sortutil.h:383" sim="100" cover="100" at="src/infra/sortutil.h:383 | src/infra/sortutil.h:373"/>
<r kind="nesting" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="1" now="6" bar="4" p="src/infra/sortutil.h:313"/>
<r kind="new-clone-of-reused-helper" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy | src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey" was="0" now="4" p="src/infra/sortutil.h:383" tokens="59" sim="100" cover="100" at="src/infra/sortutil.h:383 | src/infra/sortutil.h:3 … [line truncated: 74 more bytes on this line]
<r kind="params" sym="src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions" was="0" now="8" bar="5" origin="new-symbol" p="src/infra/sortutil.h:393"/>
<r kind="verbosity" sym="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" was="8" now="47" bar="60" sev="minor" p="src/infra/sortutil.h:313"/>
</out-of-scope>
</quality-delta>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
`````

## `./build/ripwire . --quality-delta --quality-ack --scope=src/graph.h --ack-only=api-surface`

*The rubber-stamp guard: an --ack-only that names an OUT-OF-SCOPE row refuses (exit 1) and writes nothing.*

**exit code: 1** — **wall time: 18.85s**

`````
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
ripwire: --ack-only=api-surface selects 1 finding(s) OUT OF SCOPE for --scope=src/graph.h — refusing, and writing nothing at all:
    api-surface src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey at src/infra/sortutil.h:373
  those rows belong to whoever is editing those paths. Acking them here writes their debt into a committed ledger under YOUR
  reason string, which is how a per-finding ratchet becomes a rubber stamp. Narrow the pattern, or widen the scope if they really are yours.
`````

## `./build/ripwire . --handoff`

*The continuation packet with a REAL diff: verified changed symbols + blast radius + tests-to-run, then the heuristic rows.*

**wall time: 11.44s**

`````
<!-- ripwire handoff schema=ripwire.handoff/v1: continuation packet for the NEXT session: <verified changed= blast_files=>, <tests n=>, <heuristic n= candidates=>, <note>, <doc p=>. window: capped= (capped=1 cut). run_unknown=1: no runner derivable (a guess would be worse). <g n= p=a,b,c>: n runner-less rows with equal attrs as ONE row, paths verbatim; a path holding ',' is never grouped, so p= splits into exactly n=; shown=/total= over these rows counts test FILES. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. branch=/subject=: the checked out branch and HEAD commit subject; gitok=0: the git diff probe failed, changed counts are floors. cochange_window=/cochange_commits=: the git window the cochange rows were mined in and the commits it held (0: could not look). cochange deg=: how often that file is edited with the changed ones (co-change degree). doc s=: lexical score of that plan/design doc for the branch+subject query. t run=: the command that runs that test (run_unknown=1: none derivable). -->
<handoff schema="ripwire.handoff/v1" at="2d6423b14+dirty" root="." branch="integration/train-072-r" subject="quality ack: similarRunsByKey keeps 4 params (the row 730d896db reasoned about but never wrote to the ledger)" gitok="1" est_tokens="1714">
<verified changed="1" blast_files="231">
<f p="src/infra/sortutil.h">
<s n="svCompare"/>
<s n="svLess"/>
<s n="sortUnique"/>
<s n="CheapKey"/>
<s n="HouseLess"/>
<s n="operator()"/>
<s n="partitionPointBranchless"/>
<s n="partitionPointBisect"/>
<s n="Variant"/>
<s n="runPartition"/>
<s n="lowerBoundN"/>
<s n="upperBoundN"/>
<s n="equalRangeN"/>
<s n="binarySearchN"/>
<s n="spanOf"/>
<s n="lowerBound"/>
<s n="upperBound"/>
<s n="equalRange"/>
<s n="binarySearch"/>
<s n="lowerBound"/>
<s n="upperBound"/>
<s n="equalRange"/>
<s n="binarySearch"/>
<s n="findSorted"/>
<s n="lessByScoreDescId"/>
<s n="radixSortUint32ByKey"/>
… [42 more display lines; full output is 4052 bytes on 1 raw line(s)]
`````

## `./build/ripwire . --note-add="lessByScoreDescId: keep this branch-free — it sits inside the PageRank sort comparator"`

*Pin a field note (write-side memory) to a symbol; committed to .ripwire_notes in the sandbox. The BARE name is resolved through the same resolver the read verbs use and stored as the canonical id — the rewrite is echoed on stderr, because a silent one is not a disclosure.*

**wall time: 2.80s**

`````
src/infra/sortutil.h::rw::sortutil::lessByScoreDescId	2026-12-08	keep this branch-free — it sits inside the PageRank sort comparator	2d6423b142829ddc95db30b278cd72de13184df3	integration/train-072-r
`````

stderr:

`````
ripwire: --note-add: tip: notes that say "chose X over Y because Z" surface better — consider adding the why
ripwire: --note-add: target 'lessByScoreDescId' canonicalised to 'src/infra/sortutil.h::rw::sortutil::lessByScoreDescId' — that is the id --for/--expand key notes by
`````

## `./build/ripwire . --notes`

*The note is listed under the canonical id, dangling="0" — i.e. it will actually surface. (Before the H1 fix the bare name was stored verbatim and read dangling="1": recorded, and surfaced nowhere.)*

**wall time: 3.28s**

`````
<ctx schema="ripwire.notes/v1">
<!-- ripwire notes schema=ripwire.notes/v1: field notes by target: <target id= dangling=> holds <note d= sha= branch=>; the kept count comment: notes= rows, targets= <target> rows, dangling= targets matching nothing indexed (listed, surfaced nowhere). dangling=1: matches nothing indexed. <note stale=1 changed_since=SHA>: the note's target (symbol definition or file) changed since that commit; the note is still served, read the code before following it. changed_since=SHA: the commit a stale note's target was compared against (its sha=). -->
<!-- notes=3 targets=3 dangling=0 -->
<!-- stale="1" changed_since=SHA: this note's target (the symbol's definition, or the file) changed since that commit; the note is still listed: read the code before following it. Absent: unchanged, or not checkable (no sha=, git unavailable) -->
<notes>
<target id="src/infra/Diagnostics.h" dangling="0">
<note d="2026-09-12" sha="42b7c8d" branch="lane/noalias-docs" stale="1" changed_since="42b7c8d">
<![CDATA[ASSUME_NO_ALIAS is an optimizer fact in release (separate_storage) only where the compiler consumes it: clang 18+ by default, LLVM 17/AppleClang 16 via the CMake -mllvm flag (scalars only), GCC never (debug check only); never on two members of one object; ASSUME_NO_ALIAS_BUF for OWNING cont … [line truncated: 22 more bytes on this line]
</note>
</target>
<target id="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId" dangling="0">
<note d="2026-12-08" sha="2d6423b" branch="integration/train-072-r" stale="1" changed_since="2d6423b">
<![CDATA[keep this branch-free — it sits inside the PageRank sort comparator]]>
</note>
</target>
<target id="test/manifestcheck.sh" dangling="0">
<note d="2026-08-23" sha="42634f5" branch="claude/fervent-volhard-ddfd9f" stale="1" changed_since="42634f5">
<![CDATA[README.md's single '<N> gate scripts' claim (~line 1305) is NOT enforced — the derived-vs-stated sibling loop here covers docs/EVALS.md only. It drifted 407→451 unnoticed (fixed 2026-08-23). To close: grep both files ('file:line:' parsing) in the gateCountClaims arm.]]>
</note>
</target>
</notes>
</ctx>
`````

## `./build/ripwire . --note-add="gitOneLine: which one?"`

*Two definitions carry this name, so the write REFUSES rather than pick one: a note keys ONE canonical id, and an ambiguous selector is refused, never silently narrowed. Every candidate is named, with a runnable retry.*

**exit code: 1** — **wall time: 2.50s**

`````
(empty)
`````

stderr:

`````
ripwire: --note-add: tip: notes that say "chose X over Y because Z" surface better — consider adding the why
ripwire: --note-add: target 'gitOneLine' is ambiguous — it matches 2 definitions in 2 distinct contracts, and a note keys ONE canonical id (it would surface on one of them and look absent on the rest). Qualify one: ./src/handoff.h:gitOneLine, ./src/quality.h:gitOneLine — e.g. --note-add="./src/h … [line truncated: 33 more bytes on this line]
`````

## `./build/ripwire . --note-add="lessByScoreDescIdd: typo"`

*A name that resolves to nothing is refused with the read verbs' own did-you-mean — never written as a dead note.*

**exit code: 1** — **wall time: 1.26s**

`````
(empty)
`````

stderr:

`````
ripwire: --note-add: tip: notes that say "chose X over Y because Z" surface better — consider adding the why
ripwire: --note-add: target not found: lessByScoreDescIdd (did you mean 'lessByScoreDescId'?) (note: the lexical definition scan stopped at its budget, 4096 files or 16 MiB, before reading every file, so this miss is not proof the bytes define nothing; --grep=lessByScoreDescIdd lists its text uses)  … [line truncated: 170 more bytes on this line]
`````

## `./build/ripwire . --note-add="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId: chose the flat two-branch compare over the nested ladder because the comparator sits inside the PageRank sort"`

*The same symbol addressed by its CANONICAL id: already canonical, so nothing is rewritten and both notes land on ONE target.*

**wall time: 2.75s**

`````
src/infra/sortutil.h::rw::sortutil::lessByScoreDescId	2026-12-08	chose the flat two-branch compare over the nested ladder because the comparator sits inside the PageRank sort	2d6423b142829ddc95db30b278cd72de13184df3	integration/train-072-r
`````

## `./build/ripwire . --expand=lessByScoreDescId --top-k=0`

*Both notes riding along with the symbol's body — the <note> elements follow the body, past the display cut, so they are extracted below.*

**wall time: 2.05s**

`````
<ctx schema="ripwire.expand/v1" root="." est_tokens="972">
<!-- ripwire expand schema=ripwire.expand/v1: full bodies: <bodies shown= total= capped=> of <b t= l= p= n= sibs= sibs_total= sibs_capped= inc=>; <calls>
<c n= l= p=> resolved callees (p= when not the b's file). window: shown= total= capped= (capped=1 cut). est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. <note stale=1 changed_since=SHA>: the note's target (symbol definition or file) changed since that commit; t … [line truncated: 247 more bytes on this line]
<bodies shown="1" total="1" capped="0">
<b t="fn" l="313" p="src/infra/sortutil.h" n="lessByScoreDescId" sibs="svCompare,svLess,sortUnique,CheapKey,HouseLess,operator(),partitionPointBranchless,partitionPointBisect,Variant,runPartition,lowerBoundN,upperBoundN,equalRangeN,binarySearchN,spanOf,lowerBound,upperBound,equalRange,binarySearch,l … [line truncated: 457 more bytes on this line]
<![CDATA[inline bool lessByScoreDescId( const std::vector<float>& scores, std::uint32_t a, std::uint32_t b ) noexcept
{
    if( a < scores.size() )
    {
        if( b < scores.size() )
        {
            if( scores[ a ] != scores[ b ] )
            {
                if( scores[ a ] > scores[ b ] )
                {
                    if( scores[ a ] > 0.0f && scores[ b ] > 0.0f ) return true;
                    else if( scores[ a ] > 0.0f && scores[ b ] == 0.0f ) return true;
                    else if( scores[ a ] == 0.0f || scores[ b ] == 0.0f ) return true;
                    else return true;
                }
                else
                {
                    if( scores[ b ] > 0.0f && scores[ a ] > 0.0f ) return false;
                    else if( scores[ b ] > 0.0f && scores[ a ] == 0.0f ) return false;
                    else if( scores[ b ] == 0.0f || scores[ a ] == 0.0f ) return false;
                    else return false;
                }
            }
            else
            {
… [31 more display lines; full output is 3723 bytes on 47 raw line(s)]
`````

The <note> element on the same output — past the 30-line display cut above:

`````
<c n= l= p=> resolved callees (p= when not the b's file). window: shown= total= capped= (capped=1 cut). est_tokens=: price as emitted (an upper bound under compact). root=: p= relative to it. <note stale=1 changed_since=SHA>: the note's target (symbol definition or file) changed since that commit; the note is still served, read the code before following it. changed_since=SHA: the commit a stale note's target was compared against (its sha=). inc_total=N: the file's true include/import count; inc= lists the first 24, inc_capped=1 when cut. -->
<bodies shown="1" total="1" capped="0">
<b t="fn" l="313" p="src/infra/sortutil.h" n="lessByScoreDescId" sibs="svCompare,svLess,sortUnique,CheapKey,HouseLess,operator(),partitionPointBranchless,partitionPointBisect,Variant,runPartition,lowerBoundN,upperBoundN,equalRangeN,binarySearchN,spanOf,lowerBound,upperBound,equalRange,binarySearch,lowerBound,upperBound,equalRange,binarySearch,findSorted,radixSortUint32ByKey,nonNegativeFloatDescKey,nonNegativeFloatAscKeyCopy,sortScoredIdsWithOptions,radixSortNonNegativeFloatsDesc,radixSortByScoreDescId,radixSortByScoreDescId,lessByFromTo,radixSortByFromTo,radixSortByFromTo" sibs_total="34" inc="platform.h,radixSort.h,algorithm,bit,cmath,compare,cstddef,cstdint,functional,iterator,ranges,string,type_traits,utility,string_view,vector" inc_total="16">
--
<note d="2026-12-08" sha="2d6423b" branch="integration/train-072-r" stale="1" changed_since="2d6423b">
<![CDATA[chose the flat two-branch compare over the nested ladder because the comparator sits inside the PageRank sort]]>
</note>
<note d="2026-12-08" sha="2d6423b" branch="integration/train-072-r" stale="1" changed_since="2d6423b">
<![CDATA[keep this branch-free — it sits inside the PageRank sort comparator]]>
</note>
`````

## `./build/ripwire . --replace-symbol-body=lessByScoreDescId --edit-payload=<scratch>/aux/empty_payload.h`

*An EMPTY payload refuses — it never implies deletion.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --edit-payload is empty; empty never means delete
`````

## `./build/ripwire . --replace-symbol-body=lessByScoreDescId --edit-payload=<scratch>/aux/payload_lessByScoreDescId.h`

*Whole-symbol replace without a whole-file read: the payload is the ORIGINAL flat body, so this edit undoes the sandbox's deep-nesting regression. The receipt's span is the POST-edit byte range; replaced_bytes counts the old bytes overwritten.*

**wall time: 15.53s**

Input file:

`````
inline bool lessByScoreDescId( const std::vector<float>& scores, std::uint32_t a, std::uint32_t b ) noexcept
{
    if( scores[a] != scores[b] )
    {
        return scores[a] > scores[b];
    }
    return a < b;
}
`````

`````
{"applied":"replace_symbol_body","symbol":"lessByScoreDescId","file":"src/infra/sortutil.h","span":{"start":15260,"end":15473},"lines":{"start":313,"end":320},"replaced_bytes":1718,"old_file_bytes":23016,"new_file_bytes":21511,"file_eol":"lf","eol_normalized":false,"trailing_newline_folded":true,"se … [line truncated: 828 more bytes on this line]
"graph_ambiguous":4731,"graph_unresolved":22968,"graph_unindexed":445,"counts_floor":true},"tests_to_run":[{"p":"test/searchkernel_harness.cpp","hops":1,"run":"bash test/binoverridecheck.sh"},
{"p":"test/verify_radix.cpp","hops":1,"run":"bash test/greptiercheck.sh"},
{"p":"test/adaptivecutshapefix/adaptive_cut_shape_test.cpp","hops":2,"run":"bash test/adaptivecutshapecheck.sh"},
{"p":"test/cloneband_harness.cpp","hops":2,"run":"bash test/clonebandcheck.sh"},
{"p":"test/connectcore_harness.cpp","hops":2,"run":"bash test/connectcorecheck.sh"},
{"p":"test/forrowfeatures_unit.cpp","hops":2,"run":"bash test/forrowfeaturescheck.sh"},
{"p":["test/fuzz/readers/readers_domain.cpp","test/fuzz/readers/readers_ingest.cpp"],
"hops":2,"n":2,"run_unknown":true},
{"p":"test/type3clone_harness.cpp","hops":2,"run":"bash test/type3clonecheck.sh"},
{"p":"test/verify_csr.cpp","hops":2,"run":"bash test/a9disclosurecheck.sh"},
{"p":"test/whereelse_unit.cpp","hops":2,"run":"bash test/listedincheck.sh"},
{"p":"test/clonepersist_harness.cpp","hops":3,"run":"bash test/clonepersistcheck.sh"},
{"p":"test/extentsuspect_unit.cpp","hops":3,"run":"bash test/extentcheck.sh"},
{"p":"test/fileset_unit.cpp","hops":3,"run":"bash test/filesetcheck.sh"},
{"p":"test/fuzz/readers/readers_light.cpp","hops":3,"run_unknown":true},
{"p":"test/includeprecise_unit.cpp","hops":3,"run":"bash test/includeprecisecheck.sh"},
{"p":"test/rustimport_unit.cpp","hops":3,"run":"bash test/rustimportprecisecheck.sh"},
{"p":"test/shstatus_harness.cpp","hops":3,"run":"bash test/gateexitcheck.sh"},
{"p":"test/columnarcommafix/columnar_comma_test.cpp","hops":5,"run":"bash test/columnarcommacheck.sh"}],
"order":"evidence","partners":0,"run_first":2,"tests":19,"script_gates_unmodelled":1118,"graph_ambiguous":4731,"graph_unresolved":22968,"graph_unindexed":445,"counts_floor":true,"memory_ceiling":"suspended for this check (the write is committed, so a refusal here could not be reported and a retry co … [line truncated: 95 more bytes on this line]
`````

stderr:

`````
ripwire edit: applied atomically; receipt carries region, blob_sha, edit_check, tests_to_run; next: bash test/binoverridecheck.sh
`````

## `./build/ripwire . --edit-check=lessByScoreDescId`

*The closed loop: contract unchanged (same params, same publicness) after the replace — nothing provably incompatible.*

**wall time: 5.89s**

`````
<!-- ripwire edit-check schema=ripwire.edit-check/v1: sym='s contract NOW vs HEAD: status=unchanged|new-symbol|contract-change; <c n= p= incompatible=1 sites_l=> callers. counts_floor=1: every count is a FLOOR, never a total. graph_ambiguous=/graph_unresolved=: resolver gauge. graph_unindexed=N: N files no grammar could read (the map header's unindexed=); their calls raise neither gauge. est_tokens=: price as emitted (an upper bound under compact). at=: commit+dirty+shallow. root=: p= relative to it. next=: the one pasteable follow-up. defs=N: overloads at this site (same file, scope, name) folded into one contract; params compared by MAX. callers=N: callers of sym= (the c rows' total; a floor). t=: sym='s kind (fn|cls|...). -->
<edit-check schema="ripwire.edit-check/v1" sym="lessByScoreDescId" t="fn" p="src/infra/sortutil.h:313" status="unchanged" defs="1" callers="4" incompatible="0" at="2d6423b14+dirty" graph_ambiguous="4731" graph_unresolved="22968" graph_unindexed="445" counts_floor="1" root="." next="--test-gate=src/i … [line truncated: 34 more bytes on this line]
<note d="2026-12-08" sha="2d6423b" branch="integration/train-072-r">
<![CDATA[chose the flat two-branch compare over the nested ladder because the comparator sits inside the PageRank sort]]>
</note>
<note d="2026-12-08" sha="2d6423b" branch="integration/train-072-r">
<![CDATA[keep this branch-free — it sits inside the PageRank sort comparator]]>
</note>
<c n="benchScores" p="bench/bench_radix_ab.cpp:133"/>
<c n="benchScoreCase" p="bench/bench_sort_large.cpp:230"/>
<c n="radixSortByScoreDescId" p="src/infra/sortutil.h:378"/>
<c n="verifyRipwireWrappers" p="test/verify_radix.cpp:249"/>
</edit-check>
`````

## `./build/ripwire . --insert-after-symbol=lessByScoreDescId --edit-payload=<scratch>/aux/payload_note.h`

*Insert immediately AFTER one uniquely-resolved definition; replaced_bytes=0 because the insert verbs never overwrite. The receipt carries the folded post-edit verification (lines=, edit_check, tests_to_run) so the loop closes in one call.*

**wall time: 18.25s**

`````
{"applied":"insert_after_symbol","symbol":"lessByScoreDescId","file":"src/infra/sortutil.h","span":{"start":15473,"end":15561},"lines":{"start":320,"end":322},"replaced_bytes":0,"old_file_bytes":21511,"new_file_bytes":21599,"file_eol":"lf","eol_normalized":false,"trailing_newline_folded":true,"separ … [line truncated: 658 more bytes on this line]
"graph_ambiguous":4731,"graph_unresolved":22968,"graph_unindexed":445,"counts_floor":true},"tests_to_run":[{"p":"test/searchkernel_harness.cpp","hops":1,"run":"bash test/binoverridecheck.sh"},
{"p":"test/verify_radix.cpp","hops":1,"run":"bash test/greptiercheck.sh"},
{"p":"test/adaptivecutshapefix/adaptive_cut_shape_test.cpp","hops":2,"run":"bash test/adaptivecutshapecheck.sh"},
{"p":"test/cloneband_harness.cpp","hops":2,"run":"bash test/clonebandcheck.sh"},
{"p":"test/connectcore_harness.cpp","hops":2,"run":"bash test/connectcorecheck.sh"},
{"p":"test/forrowfeatures_unit.cpp","hops":2,"run":"bash test/forrowfeaturescheck.sh"},
{"p":["test/fuzz/readers/readers_domain.cpp","test/fuzz/readers/readers_ingest.cpp"],
"hops":2,"n":2,"run_unknown":true},
{"p":"test/type3clone_harness.cpp","hops":2,"run":"bash test/type3clonecheck.sh"},
{"p":"test/verify_csr.cpp","hops":2,"run":"bash test/a9disclosurecheck.sh"},
{"p":"test/whereelse_unit.cpp","hops":2,"run":"bash test/listedincheck.sh"},
{"p":"test/clonepersist_harness.cpp","hops":3,"run":"bash test/clonepersistcheck.sh"},
{"p":"test/extentsuspect_unit.cpp","hops":3,"run":"bash test/extentcheck.sh"},
{"p":"test/fileset_unit.cpp","hops":3,"run":"bash test/filesetcheck.sh"},
{"p":"test/fuzz/readers/readers_light.cpp","hops":3,"run_unknown":true},
{"p":"test/includeprecise_unit.cpp","hops":3,"run":"bash test/includeprecisecheck.sh"},
{"p":"test/rustimport_unit.cpp","hops":3,"run":"bash test/rustimportprecisecheck.sh"},
{"p":"test/shstatus_harness.cpp","hops":3,"run":"bash test/gateexitcheck.sh"},
{"p":"test/columnarcommafix/columnar_comma_test.cpp","hops":5,"run":"bash test/columnarcommacheck.sh"}],
"order":"evidence","partners":0,"run_first":2,"tests":19,"script_gates_unmodelled":1118,"graph_ambiguous":4731,"graph_unresolved":22968,"graph_unindexed":445,"counts_floor":true,"memory_ceiling":"suspended for this check (the write is committed, so a refusal here could not be reported and a retry co … [line truncated: 95 more bytes on this line]
`````

stderr:

`````
ripwire edit: applied atomically; receipt carries region, blob_sha, edit_check, tests_to_run; next: bash test/binoverridecheck.sh
`````

## `./build/ripwire . --insert-after-symbol=lessByScoreDescId --edit-payload=<scratch>/aux/payload_note.h --no-post-check`

*The opt-out: the same insert with the folded verification skipped — lines= still rides (it is free), edit_check/tests_to_run do not, and the two pasteable commands stay on stderr.*

**wall time: 7.77s**

`````
{"applied":"insert_after_symbol","symbol":"lessByScoreDescId","file":"src/infra/sortutil.h","span":{"start":15473,"end":15561},"lines":{"start":320,"end":322},"replaced_bytes":0,"old_file_bytes":21599,"new_file_bytes":21687,"file_eol":"lf","eol_normalized":false,"trailing_newline_folded":true,"separ … [line truncated: 578 more bytes on this line]
`````

stderr:

`````
ripwire edit: applied atomically; receipt carries region, blob_sha (post-check skipped); next: --edit-check=src/infra/sortutil.h:lessByScoreDescId
`````

## `./build/ripwire . --insert-before-symbol=nonNegativeFloatDescKey --edit-payload=<scratch>/aux/payload_note.h --edit-target-file=src/infra/sortutil.h`

*Insert BEFORE, with --edit-target-file pinning which same-named definition (here unambiguous — the disambiguator is simply honoured).*

**wall time: 14.91s**

`````
{"applied":"insert_before_symbol","symbol":"nonNegativeFloatDescKey","file":"src/infra/sortutil.h","span":{"start":15993,"end":16081},"lines":{"start":338,"end":339},"replaced_bytes":0,"old_file_bytes":21687,"new_file_bytes":21775,"file_eol":"lf","eol_normalized":false,"trailing_newline_folded":fals … [line truncated: 761 more bytes on this line]
{"n":"benchAdaptive","p":"bench/bench_radix_ab.cpp:157","l":[162]},
{"n":"radixSortNonNegativeFloatsDesc","p":"src/infra/sortutil.h:369","l":[378]},
{"n":"radixSortByScoreDescId","p":"src/infra/sortutil.h:384","l":[444]}],
"graph_ambiguous":4731,"graph_unresolved":22968,"graph_unindexed":445,"counts_floor":true},"tests_to_run":[{"p":"test/searchkernel_harness.cpp","hops":1,"run":"bash test/binoverridecheck.sh"},
{"p":"test/verify_radix.cpp","hops":1,"run":"bash test/greptiercheck.sh"},
{"p":"test/adaptivecutshapefix/adaptive_cut_shape_test.cpp","hops":2,"run":"bash test/adaptivecutshapecheck.sh"},
{"p":"test/cloneband_harness.cpp","hops":2,"run":"bash test/clonebandcheck.sh"},
{"p":"test/connectcore_harness.cpp","hops":2,"run":"bash test/connectcorecheck.sh"},
{"p":"test/forrowfeatures_unit.cpp","hops":2,"run":"bash test/forrowfeaturescheck.sh"},
{"p":["test/fuzz/readers/readers_domain.cpp","test/fuzz/readers/readers_ingest.cpp"],
"hops":2,"n":2,"run_unknown":true},
{"p":"test/type3clone_harness.cpp","hops":2,"run":"bash test/type3clonecheck.sh"},
{"p":"test/verify_csr.cpp","hops":2,"run":"bash test/a9disclosurecheck.sh"},
{"p":"test/whereelse_unit.cpp","hops":2,"run":"bash test/listedincheck.sh"},
{"p":"test/clonepersist_harness.cpp","hops":3,"run":"bash test/clonepersistcheck.sh"},
{"p":"test/extentsuspect_unit.cpp","hops":3,"run":"bash test/extentcheck.sh"},
{"p":"test/fileset_unit.cpp","hops":3,"run":"bash test/filesetcheck.sh"},
{"p":"test/fuzz/readers/readers_light.cpp","hops":3,"run_unknown":true},
{"p":"test/includeprecise_unit.cpp","hops":3,"run":"bash test/includeprecisecheck.sh"},
{"p":"test/rustimport_unit.cpp","hops":3,"run":"bash test/rustimportprecisecheck.sh"},
{"p":"test/shstatus_harness.cpp","hops":3,"run":"bash test/gateexitcheck.sh"},
{"p":"test/columnarcommafix/columnar_comma_test.cpp","hops":5,"run":"bash test/columnarcommacheck.sh"}],
"order":"evidence","partners":0,"run_first":2,"tests":19,"script_gates_unmodelled":1118,"graph_ambiguous":4731,"graph_unresolved":22968,"graph_unindexed":445,"counts_floor":true,"memory_ceiling":"suspended for this check (the write is committed, so a refusal here could not be reported and a retry co … [line truncated: 117 more bytes on this line]
`````

stderr:

`````
ripwire edit: applied atomically; receipt carries region, blob_sha, edit_check, tests_to_run; next: --uses=src/infra/sortutil.h:nonNegativeFloatDescKey
`````

## `./build/ripwire . --replace-symbol-body=DoesNotExist --edit-payload=<scratch>/aux/payload_note.h`

*An unknown TARGET refuses and leaves every file byte-identical.*

**exit code: 1** — **wall time: 6.21s**

`````
(empty)
`````

stderr:

`````
ripwire: --replace-symbol-body: symbol 'DoesNotExist' not found
`````

## `./build/ripwire . --edit-plan=<scratch>/aux/edit_plan.json --dry-run`

*A versioned multi-edit TRANSACTION preflighted without writing: the receipt shows what each op would read and touch.*

**wall time: 6.26s**

Input file:

`````
{
 "version": 1,
 "edits": [
  {
   "op": "insert_before_symbol",
   "target": "nonNegativeFloatDescKey",
   "payload": "plan_note.h"
  }
 ]
}
`````

`````
{"schema":"ripwire.edit-plan/v1","mode":"dry-run","edits":1,"files":1,"callers_union":4,"graph_ambiguous":4731,"graph_unresolved":22968,"graph_unindexed":445,"counts_floor":true,"atomic_scope":"per-file","rollback_on_write_error":true,"recheck_before_each_write":true,"multifile_crash_atomic":false," … [line truncated: 360 more bytes on this line]
`````

## `./build/ripwire . --edit-plan=<scratch>/aux/edit_plan.json --apply`

*The same plan committed: per-file locks, re-verify-before-write, atomic rename, rollback on a later failure.*

**wall time: 18.58s**

`````
{"schema":"ripwire.edit-plan/v1","mode":"apply","edits":1,"files":1,"callers_union":4,"graph_ambiguous":4731,"graph_unresolved":22968,"graph_unindexed":445,"counts_floor":true,"applied":1,"atomic_files":1,"atomic_scope":"per-file","rollback_on_write_error":true,"recheck_before_each_write":true,"mult … [line truncated: 544 more bytes on this line]
{"n":"benchAdaptive","p":"bench/bench_radix_ab.cpp:157","l":[162]},
{"n":"radixSortNonNegativeFloatsDesc","p":"src/infra/sortutil.h:371","l":[380]},
{"n":"radixSortByScoreDescId","p":"src/infra/sortutil.h:386","l":[446]}],
"graph_ambiguous":4731,"graph_unresolved":22968,"graph_unindexed":445,"counts_floor":true},"memory_ceiling":"suspended for this check (the write is committed, so a refusal here could not be reported and a retry could insert twice); the 10649 MiB limit was not reached"}]}
`````

## `./build/ripwire . --edit-plan=<scratch>/aux/edit_plan.json`

*Neither --dry-run nor --apply: the mode is explicit, so this refuses.*

**exit code: 1**

`````
(empty)
`````

stderr:

`````
ripwire: --edit-plan requires exactly one of --dry-run or --apply
`````

## `./build/ripwire . --quality-delta`

*After the agent's edits: the complexity/nesting rows on lessByScoreDescId are gone (the replace undid them), the rest still gate (exit 2).*

**exit code: 2** — **wall time: 36.61s**

`````
<!-- ripwire quality-delta schema=ripwire.quality-delta/v1: only what the change made WORSE vs baseline=: regressions= minor= gating=; <r kind= sym= p= was= now= gating= bar=>, <sa> acked. value-ref-excluded=N: internal functions kept off because a table, field or argument in another function or at file scope holds them (matched by name, not a proven call); a floor. at=: commit+dirty+shallow. stale=N: ack ledger rows whose target no longer applies (sa rows); never gating. stale_by_kind=: stale= split by ack kind (kind:N,...); the sa rows are collapsed. stale_next=: the call printing the sa rows and the full header. preexisting-worse=N: regressions on symbols that existed at baseline; they gate when major. new-symbol=N: NEW code; new-symbol rows never gate, except defect-shape format-arity, ceiling=, tangle. register-macro-excluded=N: symbols skipped: self-registering test/bench macros or Rust #[test]; a floor. declined-call-excluded=N: symbols kept out of dead-code only because a declined call may mean them; a floor. api-new-surface=N: new PUBLIC symbols; a count, never gates, not in regressions=. renames=/rename_window_commits=: git rename pairs read over that many commits, to re-file baseline and acks. acked_by_rename=/acked_by_content=: acked= suppressions matched via git renames / an equal body hash. renames_window_truncated=1: history is deeper than the rename window, older renames unread. acked=N: findings suppressed by the ack ledger, listed as sa rows; never gating. r origin=new-symbol: a finding on NEW code; moved: its body left another name or file, never gating (absent: preexisting-worse). r at=class|file|dir: what a coupling-change row counts over: types (proven calls), files, or directories (the arch verb); on a clone row, each member's file:line in members=/sym= order. r tokens=: clone group size in normalized tokens (near pair: larger member; merged row: largest), on its duplication row or on the new-clone-of-reused-helper row that replaces it. r helper=: on new-clone-of-reused-helper, the reused helper (now= is its fan-in). r sim=/cover=: clone % alike (exact 100; near 2*LCS/(|a|+|b|), 80-99) / % of a member's body shared (LCS/|body|); floored, least. -->
<quality-delta schema="ripwire.quality-delta/v1" baseline="git-HEAD" regressions="4" minor="0" acked="1" stale="236" preexisting-worse="1" new-symbol="3" gating="1" register-macro-excluded="65" api-new-surface="2" at="2d6423b14+dirty" renames="203" rename_window_commits="400" acked_by_rename="0" ack … [line truncated: 308 more bytes on this line]
<r kind="dead-code" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy" origin="new-symbol" p="src/infra/sortutil.h:352"/>
<r kind="dead-code" sym="src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions" origin="new-symbol" p="src/infra/sortutil.h:362"/>
<r kind="new-clone-of-reused-helper" sym="src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy | src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey" was="0" now="4" p="src/infra/sortutil.h:352" gating="1" tokens="59" sim="100" cover="100" at="src/infra/sortutil.h:352 | src/infra/s … [line truncated: 85 more bytes on this line]
<r kind="params" sym="src/infra/sortutil.h::rw::sortutil::sortScoredIdsWithOptions" was="0" now="8" bar="5" origin="new-symbol" p="src/infra/sortutil.h:362"/>
</quality-delta>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````

stderr:

`````
ripwire: no ./.ripwire_quality_baseline — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)
ripwire: --quality-delta gating: 1 preexisting-worse major finding(s); first: new-clone-of-reused-helper src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy | src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey at src/infra/sortutil.h:352 (was=0 now=4)
`````

## `./build/ripwire . --quality-baseline`

*REFUSES, exit 1: this sandbox tree is already regressed, and pinning here would swallow that debt into the floor so every later delta read clean. It names how many gating findings it would absorb, the first of them, and the way forward.*

**exit code: 1** — **wall time: 22.06s**

`````
(empty)
`````

stderr:

`````
ripwire: --quality-baseline: this tree already holds 1 gating finding(s) against HEAD — pinning here would absorb
  them into the floor, and every later --quality-delta would read clean. First: new-clone-of-reused-helper src/infra/sortutil.h::rw::sortutil::nonNegativeFloatAscKeyCopy | src/infra/sortutil.h::rw::sortutil::nonNegativeFloatDescKey (was=0 now=4)
  Commit the tree first, or pass --allow-dirty to pin anyway (the sidecar then records the 1 absorbed, and every
  report against it carries baseline_absorbed="1").
`````

## `./build/ripwire . --quality-baseline --allow-dirty`

*The consent form: pin anyway. The sidecar is stamped with the dirty pin and the absorbed count, so the fact outlives the process that knew it.*

**wall time: 36.68s**

`````
(empty)
`````

stderr:

`````
ripwire: --quality-baseline --allow-dirty: pinned with 1 gating finding(s) ABSORBED into the floor (stamped in the sidecar; every --quality-delta against it carries baseline_absorbed="1")
ripwire: wrote ./.ripwire_quality_baseline (snapshot of 51035 per-symbol rows, 53443 indexed symbols total)
`````

Artifact written:

`````
 11554517 .ripwire_quality_baseline
# ripwire quality baseline v6 — regenerate with --quality-baseline; do not hand-edit
producer 69e75f13b124a4a92e4ce2e69cb514cbf851b071258de14f4508a40b7c85a883
head 2d6423b142829ddc95db30b278cd72de13184df3
dirty 1
absorbed 1
ccx 67c15011ee8b 0
ccx d19d7c13cbc7 2
ccx 1f7edbff929e5 16
ccx 5e15b58d675
`````

## `./build/ripwire . --quality-delta`

*Against that sidecar the same tree reads regressions=0 — but baseline_absorbed= is on the root, so this green means clean SINCE THE PIN, never clean. A baseline is a floor YOU chose, and it belongs BEFORE the change.*

**wall time: 31.79s**

`````
<!-- ripwire quality-delta schema=ripwire.quality-delta/v1: only what the change made WORSE vs baseline=: regressions= minor= gating=; <r kind= sym= p= was= now= gating= bar=>, <sa> acked. value-ref-excluded=N: internal functions kept off because a table, field or argument in another function or at file scope holds them (matched by name, not a proven call); a floor. at=: commit+dirty+shallow. stale=N: ack ledger rows whose target no longer applies (sa rows); never gating. stale_by_kind=: stale= split by ack kind (kind:N,...); the sa rows are collapsed. stale_next=: the call printing the sa rows and the full header. coupling_base=unread: the baseline has no coupling record (a sidecar); no coupling row was judged. preexisting-worse=N: regressions on symbols that existed at baseline; they gate when major. new-symbol=N: NEW code; new-symbol rows never gate, except defect-shape format-arity, ceiling=, tangle. register-macro-excluded=N: symbols skipped: self-registering test/bench macros or Rust #[test]; a floor. declined-call-excluded=N: symbols kept out of dead-code only because a declined call may mean them; a floor. api-new-surface=N: new PUBLIC symbols; a count, never gates, not in regressions=. renames=/rename_window_commits=: git rename pairs read over that many commits, to re-file baseline and acks. acked_by_rename=/acked_by_content=: acked= suppressions matched via git renames / an equal body hash. renames_window_truncated=1: history is deeper than the rename window, older renames unread. acked=N: findings suppressed by the ack ledger, listed as sa rows; never gating. -->
<quality-delta schema="ripwire.quality-delta/v1" baseline="sidecar" regressions="0" minor="0" acked="0" stale="236" preexisting-worse="0" new-symbol="0" gating="0" register-macro-excluded="65" api-new-surface="0" at="2d6423b14+dirty" renames="203" rename_window_commits="400" acked_by_rename="0" acke … [line truncated: 352 more bytes on this line]
</quality-delta>
<!--history_policy bots_skipped=23: bot-authored commits (a [bot] name or email, or a listed automation account) were left out of churn and co-change; the include-bots flag keeps them. agent_commits=8707: kept commits whose Co-Authored-By trailer names a coding agent. renames=146: exact file moves, which add no churn or co-change, and each moved file's older history is followed to its current path; a block of lines moved inside or between files is one edit of each file it touches. Each count is the most any one history walk behind this answer read, and bots_* is a floor (a bot committing as a person is counted as one).-->
`````


---

# the MCP dialect — the same verbs over stdio JSON-RPC (one-shot exchange, not a persistent server)

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' | ./build/ripwire --mcp`

*initialize + tools/list: the manifest an agent host loads at session start — every verb's name, description and input schema.*

**wall time: 1.17s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":"analyze","description":"Architecture map for a directory: signatures and the call graph for the top symbols. Use when landing cold, before reading files ('for' for a task, find_symbol for one symbol). MEMBERSHIP is the PageRank top-K; rows come in  … [line truncated: 539 more bytes on this line]
{"name":"rank_by","description":"The SAME architecture map 'analyze' serves, ranked by a different signal instead of plain PageRank. rank_by = pagerank (default; unbiased, so it can differ from 'analyze' on a tree with uncommitted changes), authority (core APIs), hub (entrypoints) or rrf (all three  … [line truncated: 805 more bytes on this line]
{"name":"find_symbol","description":"A symbol's 1-hop neighborhood: the symbol (with a fetch_body handle) plus direct callers (calledBy) and callees (calls). Transitive reach: 'impact'; read/write/import sites: 'uses'. JSON; both arrays are FLOORS and the payload says why. valueRefs/valueCallees: va … [line truncated: 967 more bytes on this line]
{"name":"find_referencing_symbols","description":"Direct (1-hop) callers of a symbol, each with a fetch_body handle. Transitive blast radius: 'impact'; read/write/import sites: 'uses'. JSON; calledBy is a FLOOR and the payload says why; declined_calls: same-named calls left unbound; valueRefs: value … [line truncated: 751 more bytes on this line]
{"name":"grep","description":"Trigram literal search; each hit annotated with its enclosing symbol (which function/class it is in). Hits carry text; enclosing rows a fetch_body handle. in=any lifts the span tiering (default: the tightest non-empty tier; the rest rides as suppressed_comment/suppresse … [line truncated: 748 more bytes on this line]
{"name":"cochange","description":"Files that historically change together with this file — the co-edit partners. dep_capable=false (sh/md/json/binary) or no_file_edges (Go, Java) makes surprising undefined, not a finding. The root names the mined window.","inputSchema":{"type":"object","properties … [line truncated: 532 more bytes on this line]
{"name":"memory_recall","description":"Most relevant memory notes / docs for a task, full text — the few that matter, not the whole corpus. path = the docs/memory dir. top_k = 1..1000 (default 6), refused outside that band; budget_tokens (default 8000) SHAPES the bodies to fit like the CLI --recal … [line truncated: 681 more bytes on this line]
{"name":"situational_awareness","description":"The 5 things to know about a diff, as JSON: blast_radius, tests_to_run, forgotten (usual co-change partners missing from this diff), hotspot_alert, modules_touched. diff/files default to 'git diff HEAD'; files is a comma-separated STRING (an array is re … [line truncated: 1074 more bytes on this line]
{"name":"mentions","description":"Docs (markdown plans/designs) that name a code symbol in a backtick. An @FILE:LINE line-seed rebinds to the innermost definition enclosing that line and answers for it, disclosing the rebound name as 'sym'.","inputSchema":{"type":"object","properties":{"path":{"type … [line truncated: 526 more bytes on this line]
{"name":"for","description":"Task-lens ranked, signatures-only inventory of the building blocks most relevant to a task (cx=complexity, in=reuse-count). budget_tokens = an optional soft row target. The header carries route= (which ranker answered), confidence=/margin_pct= (low means a starting point … [line truncated: 1107 more bytes on this line]
{"name":"lego","description":"Interface-to-impls view for ONE named interface/base: its method contract plus EVERY implementor (own-language only), each with file path. Use when implementing against a KNOWN interface ('for' sprays top interfaces for a task).","inputSchema":{"type":"object","properti … [line truncated: 709 more bytes on this line]
{"name":"owners","description":"Bus-factor: recency-weighted (6-month half-life) author ownership per file. at= is the commit computed at (+dirty = the tree differed). An @FILE:LINE line-seed rebinds to the innermost definition enclosing that line and answers for it, disclosing the rebound name as ' … [line truncated: 727 more bytes on this line]
{"name":"replace_symbol_body","description":"Replace a symbol's ENTIRE definition (signature through closing brace) with new_body — splices over the full def span, preserving every byte outside it verbatim; new_body must be a complete, well-formed definition. One trailing newline folds (trailing_n … [line truncated: 1048 more bytes on this line]
{"name":"insert_before_symbol","description":"Insert text immediately BEFORE a symbol's definition (its first byte); padded to the file's own blank-line seam (separator_padded=N). Same refusal contract as replace_symbol_body; symbol accepts @FILE:LINE. The receipt's span is the POST-EDIT range of th … [line truncated: 720 more bytes on this line]
{"name":"insert_after_symbol","description":"Insert text immediately AFTER a symbol's definition (past its final byte, which is preserved exactly); padded to the file's own blank-line seam (separator_padded=N); one trailing newline folds (trailing_newline_folded). Same refusal contract as replace_sy … [line truncated: 804 more bytes on this line]
{"name":"fetch_body","description":"Full (or partial-range) source of a symbol's definition, addressed by the stable `handle` a read verb attached to it (bodies on request, not by default). start_line/end_line: optional, 1-based, INCLUSIVE, BODY-RELATIVE (line 1 = the def's first line), clamped; the … [line truncated: 868 more bytes on this line]
{"name":"exemplar","description":"BEFORE writing a function / method / class / struct / interface / variable, get the repo's single best-in-class instance of that kind to imitate — signature AND full body. The pick is chosen by ROLE, NEVER by text similarity to your task (complexity ceiling, then  … [line truncated: 789 more bytes on this line]
{"name":"quality_delta","description":"Your PR self-check, run every time you think a change is DONE — pairs with the CLI-only --test-gate (names the tests to run + the untested blast radius; not MCP-exposed) to form the pre-PR gate. Reports ONLY what your tree made WORSE vs baseline, in 16 kinds  … [line truncated: 867 more bytes on this line]
{"name":"quality_baseline","description":"PIN the quality floor: writes .ripwire_quality_baseline stamped with the current git HEAD sha, snapshotting every kind quality_delta reports except coupling. Call once before non-trivial work; quality_delta then compares against it instead of HEAD. Writes a  … [line truncated: 335 more bytes on this line]
{"name":"impact","description":"IS IT SAFE TO CHANGE X? — the TRANSITIVE blast radius of a symbol via calls, nearest first (d= hop depth), then PageRank. Use before modifying or deleting a symbol; find_referencing_symbols is direct callers only, 'uses' adds read/write/import sites. Call edges are  … [line truncated: 877 more bytes on this line]
{"name":"uses","description":"The STATICALLY RESOLVABLE use-sites of a symbol, not just calls: role (call | read | write | import | extends), file:line, and enclosing symbol. Use before renaming. symbol = the bare name, the union across same-named defs (file:name narrowing is CLI-only); an @FILE:LIN … [line truncated: 895 more bytes on this line]
{"name":"affected","description":"WHICH TESTS TO RUN for a change — test files that transitively reach the changed files/symbols, ranked by evidence (edited > partner-named > hop distance). seeded_by= says whether files read as paths or symbols; a test file named in files gets seed_kind=test, not  … [line truncated: 834 more bytes on this line]
{"name":"path_between","description":"Does A REACH B, and HOW? — the shortest directed CALL path between two symbols, hop-by-hop. reachable=0 is a valid 'not reachable' answer: call edges are name-based, so a missing dynamic/callback edge can hide a real path.","inputSchema":{"type":"object","prop … [line truncated: 568 more bytes on this line]
{"name":"connect","description":"When a task touches 2..16 named symbols, returns the minimal subgraph RELATING them - terminals, the fewest joining intermediaries (with signatures), and call edges in true direction - finding the shared-caller joins a directed path_between cannot; unrelated symbols  … [line truncated: 796 more bytes on this line]
{"name":"explore","description":"ONE-call task orientation: the routed+anchored ranking, full bodies of the top hits, their 1-hop callers, field notes, and tests_to_run — ALL under one deterministic byte budget, in a fixed section order (ranking > bodies > callers > notes > tests) that degrades gr … [line truncated: 1780 more bytes on this line]
{"name":"from_trace","description":"Paste a stack trace / sanitizer report / compiler error and get it mapped onto indexed symbols, ranked INNERMOST-first: the parsed <trace> frame map, the ranked suspects' signatures, and the innermost in-corpus symbol's FULL body. Out-of-corpus frames are counted, … [line truncated: 829 more bytes on this line]
{"name":"edit_check","description":"Just edited a symbol? Did its CONTRACT (param count + publicness) change vs git HEAD, and which 1-hop callers are NOW INCOMPATIBLE with the new arity by fixed-arity evidence (not a guess — every folded definition disagrees)? This is call sites worth OPENING, not … [line truncated: 1526 more bytes on this line]
{"name":"whereis","description":"WHERE DOES THIS CONTENT LIVE? Which branch's tree defines or mentions a symbol, HEAD first, with on-head=0 naming the case this verb exists for: content that lives only on a branch (a finished fix stranded on 1 of 30 refs). kind=def rows are parsed (HEAD's from the i … [line truncated: 1319 more bytes on this line]
{"name":"stray_content","description":"Per branch: the lines its own divergent work AUTHORED (vs its merge-base with HEAD) that the live line does NOT have. Verdicts (unmerged+superseded+merged+unknown=refs): v=unmerged is genuinely absent; v=superseded means the live line re-implemented it, the cas … [line truncated: 915 more bytes on this line]
{"name":"flags","description":"WHAT IS BUILT BUT DARK here — the answer to 'why don't I see feature X?'. Harvests header ifndef/define gates, CMake option() and getenv reads: kind, DEFAULT, guarded size, read sites. Lexical: the in-repo default, never your build's value. kind = optional gate-name  … [line truncated: 1092 more bytes on this line]
{"name":"doc_drift","description":"WHICH OF THIS REPO'S DOC CLAIMS ARE NOW FALSE. Checks every markdown file's CHECKABLE anchors (file:line refs, backticked symbols, `= N` constants, `[N]` extents) against the live index and returns ONLY those that no longer hold. Use BEFORE trusting a doc you did n … [line truncated: 871 more bytes on this line]
{"name":"slice","description":"WHERE IS THIS VARIABLE DEFINED AND USED inside one function — NAME-BASED intra-procedural def-use rows of one variable inside ONE uniquely-resolved definition (the ARISE slicer, arXiv:2605.03117). symbol alone lists the sliceable locals; add var (or SYM:VAR) for per- … [line truncated: 1358 more bytes on this line]
{"name":"batch","description":"ONE-TURN CONTEXT SWEEP: answer up to 16 heterogeneous READ sub-queries in a single call (the deterministic $0 counterpart of a parallel-search agent). queries = array over the SAME path: {verb, ...args} objects, or the CLI --batch file's \"verb:arg\" strings (\"callers … [line truncated: 1820 more bytes on this line]
`````

The manifest, summarised (name / description bytes / required args) — what the host pays in context every session:

`````
tools= 33  manifest_bytes= 40043  (~tokens at 4 bytes/token: 10010 )
batch                        desc_bytes=  986 schema_bytes=  997 required=['queries']
explore                      desc_bytes=  987 schema_bytes=  958 required=['task']
edit_check                   desc_bytes=  802 schema_bytes=  889 required=['symbol']
slice                        desc_bytes=  593 schema_bytes=  932 required=['symbol']
whereis                      desc_bytes=  545 schema_bytes=  941 required=['symbol']
for                          desc_bytes=  338 schema_bytes=  940 required=['task']
flags                        desc_bytes=  539 schema_bytes=  720 required=[]
situational_awareness        desc_bytes=  646 schema_bytes=  581 required=[]
replace_symbol_body          desc_bytes=  594 schema_bytes=  610 required=['symbol', 'new_body']
find_symbol                  desc_bytes=  540 schema_bytes=  590 required=['symbol']
stray_content                desc_bytes=  472 schema_bytes=  604 required=[]
uses                         desc_bytes=  383 schema_bytes=  682 required=['symbol']
impact                       desc_bytes=  377 schema_bytes=  666 required=['symbol']
doc_drift                    desc_bytes=  432 schema_bytes=  604 required=[]
fetch_body                   desc_bytes=  444 schema_bytes=  588 required=['handle']
quality_delta                desc_bytes=  747 schema_bytes=  279 required=[]
affected                     desc_bytes=  394 schema_bytes=  610 required=['files']
from_trace                   desc_bytes=  434 schema_bytes=  559 required=['trace']
insert_after_symbol          desc_bytes=  384 schema_bytes=  577 required=['symbol', 'text']
rank_by                      desc_bytes=  494 schema_bytes=  481 required=[]
connect                      desc_bytes=  383 schema_bytes=  580 required=['symbols']
exemplar                     desc_bytes=  368 schema_bytes=  591 required=[]
grep                         desc_bytes=  356 schema_bytes=  562 required=['pattern']
find_referencing_symbols     desc_bytes=  311 schema_bytes=  590 required=['symbol']
owners                       desc_bytes=  273 schema_bytes=  625 required=[]
insert_before_symbol         desc_bytes=  298 schema_bytes=  578 required=['symbol', 'text']
lego                         desc_bytes=  228 schema_bytes=  651 required=['type']
memory_recall                desc_bytes=  340 schema_bytes=  500 required=['task']
path_between                 desc_bytes=  222 schema_bytes=  506 required=['from', 'to']
cochange                     desc_bytes=  220 schema_bytes=  476 required=['file']
mentions                     desc_bytes=  206 schema_bytes=  486 required=['symbol']
analyze                      desc_bytes=  345 schema_bytes=  318 required=[]
quality_baseline             desc_bytes=  299 schema_bytes=  193 required=[]
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' | ./build/ripwire --mcp --mcp-tools=core`

*--mcp-tools=core: the server lists only the core profile's tools (explore, batch, from_trace, impact, uses, fetch_body, edit_check, quality_delta), so a host that loads every schema at session start pays only for those.*

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 976 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":"fetch_body","description":"Full (or partial-range) source of a symbol's definition, addressed by the stable `handle` a read verb attached to it (bodies on request, not by default). start_line/end_line: optional, 1-based, INCLUSIVE, BODY-RELATIVE (l … [line truncated: 911 more bytes on this line]
{"name":"quality_delta","description":"Your PR self-check, run every time you think a change is DONE — pairs with the CLI-only --test-gate (names the tests to run + the untested blast radius; not MCP-exposed) to form the pre-PR gate. Reports ONLY what your tree made WORSE vs baseline, in 16 kinds  … [line truncated: 867 more bytes on this line]
{"name":"impact","description":"IS IT SAFE TO CHANGE X? — the TRANSITIVE blast radius of a symbol via calls, nearest first (d= hop depth), then PageRank. Use before modifying or deleting a symbol; find_referencing_symbols is direct callers only, 'uses' adds read/write/import sites. Call edges are  … [line truncated: 877 more bytes on this line]
{"name":"uses","description":"The STATICALLY RESOLVABLE use-sites of a symbol, not just calls: role (call | read | write | import | extends), file:line, and enclosing symbol. Use before renaming. symbol = the bare name, the union across same-named defs (file:name narrowing is CLI-only); an @FILE:LIN … [line truncated: 895 more bytes on this line]
{"name":"explore","description":"ONE-call task orientation: the routed+anchored ranking, full bodies of the top hits, their 1-hop callers, field notes, and tests_to_run — ALL under one deterministic byte budget, in a fixed section order (ranking > bodies > callers > notes > tests) that degrades gr … [line truncated: 1780 more bytes on this line]
{"name":"from_trace","description":"Paste a stack trace / sanitizer report / compiler error and get it mapped onto indexed symbols, ranked INNERMOST-first: the parsed <trace> frame map, the ranked suspects' signatures, and the innermost in-corpus symbol's FULL body. Out-of-corpus frames are counted, … [line truncated: 829 more bytes on this line]
{"name":"edit_check","description":"Just edited a symbol? Did its CONTRACT (param count + publicness) change vs git HEAD, and which 1-hop callers are NOW INCOMPATIBLE with the new arity by fixed-arity evidence (not a guess — every folded definition disagrees)? This is call sites worth OPENING, not … [line truncated: 1526 more bytes on this line]
{"name":"batch","description":"ONE-TURN CONTEXT SWEEP: answer up to 16 heterogeneous READ sub-queries in a single call (the deterministic $0 counterpart of a parallel-search agent). queries = array over the SAME path: {verb, ...args} objects, or the CLI --batch file's \"verb:arg\" strings (\"callers … [line truncated: 1820 more bytes on this line]
`````

The core manifest, summarised (name / description bytes / required args):

`````
tools= 8  manifest_bytes= 11920  (~tokens at 4 bytes/token: 2980 )
batch                        desc_bytes=  986 schema_bytes=  997 required=['queries']
explore                      desc_bytes=  987 schema_bytes=  958 required=['task']
edit_check                   desc_bytes=  802 schema_bytes=  889 required=['symbol']
uses                         desc_bytes=  383 schema_bytes=  682 required=['symbol']
impact                       desc_bytes=  377 schema_bytes=  666 required=['symbol']
fetch_body                   desc_bytes=  444 schema_bytes=  588 required=['handle']
quality_delta                desc_bytes=  747 schema_bytes=  279 required=[]
from_trace                   desc_bytes=  434 schema_bytes=  559 required=['trace']
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"for","arguments":{"path":".","task":"pagerank power iteration"}}}' | ./build/ripwire --mcp`

*MCP `for`: always bundle=sigs (never the CLI's compact route), the same ranked signatures as --for.*

**wall time: 12.10s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"<ctx task=\"pagerank power iteration\" route=\"subtoken+body\" root=\".\" confidence=\"low\" margin_pct=\"0\" at=\"2d6423b14\" doc_mentions=\"6\" doc_mentions_capped=\"1\" doc_mentions_total=\"19\" bundle=\"sigs\" lens=\"churn,amp,t … [line truncated: 18920 more bytes on this line]
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"whereis","arguments":{"path":".","symbol":"rankGraphTeleport"}}}' '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"whereis","arguments":{"path":".","symbol":"computeOnePairOverlap"}}}' | ./build/ripwire --mcp --mcp-legend=inline`

*--mcp-legend=inline: every answer of the stdio session carries its own legend (the default, session, sends each definition once per session after the first answer).*

**wall time: 156.23s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 756 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"<!-- ripwire whereis schema=ripwire.whereis/v1: every LOCAL ref whose tree holds sym= (refs_scanned=, blobs=), HEAD first: <hit ref= tip= date= p= l= kind= t=>. window: shown= total= capped= has_more= next_offset= offset= limit= (ca … [line truncated: 20625 more bytes on this line]
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
{"jsonrpc":"2.0","id":3,"result":{"content":[{"type":"text","text":"<!-- ripwire whereis schema=ripwire.whereis/v1: every LOCAL ref whose tree holds sym= (refs_scanned=, blobs=), HEAD first: <hit ref= tip= date= p= l= kind= t=>. window: shown= capped= (capped=1 cut). at=: commit+dirty+shallow. next= … [line truncated: 2436 more bytes on this line]
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
ripwire: warning: --whereis read the newest 336 of 1006 local branches; 670 older were not read (limit: 2097152 tree entries across all refs, 337 refs with HEAD at this tree's size); pass --detail=1 to read every branch, or narrow the branches with a ref-name filter
ripwire: warning: --whereis left 281 branch blobs unparsed, their rows kind=text (limit: 256 blobs or 64 MB per answer); pass --detail=1 to parse every one
ripwire: warning: --whereis read the newest 336 of 1006 local branches; 670 older were not read (limit: 2097152 tree entries across all refs, 337 refs with HEAD at this tree's size); pass --detail=1 to read every branch, or narrow the branches with a ref-name filter
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"explore","arguments":{"path":".","task":"add a new output format flag to the CLI","budget_tokens":2000}}}' | ./build/ripwire --mcp`

*MCP `explore` = --pack-task under a token budget, one call.*

**wall time: 10.92s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"<ctx schema=\"ripwire.pack-task/v1\" task=\"add a new output format flag to the CLI\" route=\"subtoken+body:declined(add;252-carriers,76-defs)\" root=\".\" dropped_positive=\"34\" est_tokens=\"2083\" budget_tokens=\"2000\"><!-- ripw … [line truncated: 4950 more bytes on this line]
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"fetch_body","arguments":{"path":".","handle":"rankGraphTeleport"}}}' | ./build/ripwire --mcp`

*MCP `fetch_body`: the lazy-body handle posture — bodies only after ranked retrieval, by bare name here.*

**wall time: 10.73s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"{\"resolved_from_name\":\"rankGraphTeleport\",\"handle\":\"sym#cfb3dc25a9d1fa2c@43260f4b553c853d\",\"name\":\"rankGraphTeleport\",\"kind\":\"fn\",\"file\":\"src/graph.h\",\"line\":12538,\"start_line\":1,\"end_line\":29,\"total_lines … [line truncated: 1330 more bytes on this line]
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"grep","arguments":{"path":".","pattern":"DISCLOSE","limit":3}}}' | ./build/ripwire --mcp`

*MCP `grep` with paging args.*

**wall time: 8.87s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"{\"pattern\":\"DISCLOSE\",\"root\":\".\",\"files\":331,\"shown\":3,\"capped\":true,\"total\":1189,\"has_more\":true,\"next_offset\":3,\"offset\":0,\"limit\":3,\"hits_capped\":false,\"set\":\"floor\",\"why\":\"cut,tier:82\",\"unprove … [line truncated: 874 more bytes on this line]
{\"file\":\"src/abicheck.h\",\"line\":111,\"parse_degraded\":true,\"text\":\"#include \\\"infra/Diagnostics.h\\\"  // ASSUME / DISCLOSE\"},
{\"file\":\"src/abicheck.h\",\"line\":258,\"in\":\"AbiResult::disclose\",\"parse_degraded\":true,\"text\":\"    void disclose( DisclosureWhy ) noexcept   // the DISCLOSE sink: the field the emitter reads\"}],\"parse_degraded_note\":\"a hit carrying parse_degraded:true sits in a file whose parse hold … [line truncated: 458 more bytes on this line]
{\"file\":\"CMakeLists.txt\",\"line\":347},
{\"file\":\"CMakeLists.txt\",\"line\":942}]},\"enclosing\":[{\"n\":\"path_instructions\",\"callers\":0,\"handle_omitted\":\"non-code\"},
{\"n\":\"AbiResult::disclose\",\"callers\":0,\"cx\":1,\"handle\":\"sym#794435d2d5809fb1@22ef29794548891f\"}]}"}],
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"slice","arguments":{"path":".","symbol":"rankGraphTeleport","var":"teleport","flow":"back","depth":3}}}' | ./build/ripwire --mcp`

*MCP `slice` — the CLI's --slice/--slice-flow/--slice-depth as one verb.*

**wall time: 9.95s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"<!-- ripwire slice schema=ripwire.slice/v1: name-based def-use rows of one variable in one definition: <s l= k=def|use|both|scope t= [b= pp= rd=]> (rd= reaching-def lines per reach=cfg|linear), <v n= l= t=> inventory; steps=/depth=  … [line truncated: 1777 more bytes on this line]
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"find_symbol","arguments":{"path":".","symbol":"DoesNotExist"}}}' | ./build/ripwire --mcp`

*MCP error shape: an unknown symbol comes back as a JSON-RPC error/refusal, not an empty success.*

**wall time: 11.74s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"error":{"code":-32602,"message":"symbol not found: 'DoesNotExist' — pass the final name segment; add scope to disambiguate — or @FILE:LINE when you hold a location — note: the lexical definition scan stopped at its budget, 4096 files or 16 MiB, before reading every fil … [line truncated: 165 more bytes on this line]
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"batch","arguments":{"path":".","queries":[{"verb":"for","task":"incremental cache invalidation"},{"verb":"find_referencing_symbols","symbol":"rankGraphTeleport"},{"verb":"grep","pattern":"DISCLOSE","limit":2}]}}}' | ./build/ripwire --mcp`

*MCP `batch`: three independent read queries answered in ONE round-trip — NOTE the sub-query grammar is {verb, ...args} objects with MCP verb names, not the CLI --batch file's verb:arg lines.*

**wall time: 12.66s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"<batch schema=\"ripwire.batch/v1\" n=\"3\" requested=\"3\" cap=\"16\"><!-- ripwire batch schema=ripwire.batch/v1: n= read sub-queries in one sweep (requested=, cap=): each <q> wraps one sub-answer verbatim in CDATA. i=/verb=/ok=: su … [line truncated: 24370 more bytes on this line]
{\"name\":\"rankGraph\",\"kind\":\"fn\",\"file\":\"src/graph.h\",\"line\":12581,\"handle\":\"sym#b90da690b120eeb3@43260f4b553c853d\",\"sites_at\":[\"12585\"]},
{\"name\":\"anchoredLexicalRank\",\"kind\":\"fn\",\"file\":\"src/graph.h\",\"line\":13250,\"handle\":\"sym#b3a5ca7873636567@43260f4b553c853d\",\"sites_at\":[\"13301\"]},
{\"name\":\"runDefaultMap\",\"kind\":\"fn\",\"file\":\"src/main.cpp\",\"line\":1948,\"handle\":\"sym#6e2725cb96590ec8@72c4947f73b1c8ae\",\"sites_at\":[\"2068\"]},
{\"name\":\"runEval\",\"kind\":\"fn\",\"file\":\"src/eval.h\",\"line\":171,\"handle\":\"sym#358fe2cb69804698@1f9d26ff6c500240\",\"sites_at\":[\"328\"]},
{\"name\":\"churnDecayRanking\",\"kind\":\"fn\",\"file\":\"src/main.cpp\",\"line\":1473,\"handle\":\"sym#f43b7580f05a651a@72c4947f73b1c8ae\",\"sites_at\":[\"1487\"]},
{\"name\":\"churnRankedGraph\",\"kind\":\"fn\",\"file\":\"src/main.cpp\",\"line\":1512,\"handle\":\"sym#4b5b63d3932ca0ff@72c4947f73b1c8ae\",\"sites_at\":[\"1526\",\"1527\",\"1541\"]}],\"sites_note\":\"sites_at= on a caller row: its calls of the called LEAF name, bar ones proven elsewhere, as [file:] … [line truncated: 1760 more bytes on this line]
{\"file\":\"src/abicheck.h\",\"line\":111,\"parse_degraded\":true,\"text\":\"#include \\\"infra/Diagnostics.h\\\"  // ASSUME / DISCLOSE\"}],\"parse_degraded_note\":\"a hit carrying parse_degraded:true sits in a file whose parse holds ERROR/MISSING nodes (the skipped verb itemizes err=/err_ratio=): s … [line truncated: 390 more bytes on this line]
{\"file\":\"CMakeLists.txt\",\"line\":347}]},\"enclosing\":[{\"n\":\"path_instructions\",\"callers\":0,\"handle_omitted\":\"non-code\"}]}]]></q></batch>"}],
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"batch","arguments":{"path":".","queries":["for:incremental cache invalidation","callers:rankGraphTeleport"]}}}' | ./build/ripwire --mcp`

*The CLI --batch spelling handed to MCP `batch`: refused, with the accepted shape named.*

**wall time: 10.48s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"<batch schema=\"ripwire.batch/v1\" n=\"2\" requested=\"2\" cap=\"16\"><!-- ripwire batch schema=ripwire.batch/v1: n= read sub-queries in one sweep (requested=, cap=): each <q> wraps one sub-answer verbatim in CDATA. i=/verb=/ok=: su … [line truncated: 24353 more bytes on this line]
{\"name\":\"rankGraph\",\"kind\":\"fn\",\"file\":\"src/graph.h\",\"line\":12581,\"handle\":\"sym#b90da690b120eeb3@43260f4b553c853d\",\"sites_at\":[\"12585\"]},
{\"name\":\"anchoredLexicalRank\",\"kind\":\"fn\",\"file\":\"src/graph.h\",\"line\":13250,\"handle\":\"sym#b3a5ca7873636567@43260f4b553c853d\",\"sites_at\":[\"13301\"]},
{\"name\":\"runDefaultMap\",\"kind\":\"fn\",\"file\":\"src/main.cpp\",\"line\":1948,\"handle\":\"sym#6e2725cb96590ec8@72c4947f73b1c8ae\",\"sites_at\":[\"2068\"]},
{\"name\":\"runEval\",\"kind\":\"fn\",\"file\":\"src/eval.h\",\"line\":171,\"handle\":\"sym#358fe2cb69804698@1f9d26ff6c500240\",\"sites_at\":[\"328\"]},
{\"name\":\"churnDecayRanking\",\"kind\":\"fn\",\"file\":\"src/main.cpp\",\"line\":1473,\"handle\":\"sym#f43b7580f05a651a@72c4947f73b1c8ae\",\"sites_at\":[\"1487\"]},
{\"name\":\"churnRankedGraph\",\"kind\":\"fn\",\"file\":\"src/main.cpp\",\"line\":1512,\"handle\":\"sym#4b5b63d3932ca0ff@72c4947f73b1c8ae\",\"sites_at\":[\"1526\",\"1527\",\"1541\"]}],\"sites_note\":\"sites_at= on a caller row: its calls of the called LEAF name, bar ones proven elsewhere, as [file:] … [line truncated: 623 more bytes on this line]
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
[math degraded] qsites: the crawl dropped a file over its size ceiling and this scan does not read it; n= is a floor  (forqsites.h:564, std::vector<TokenSites> rw::qsites::collectSites(const IngestResult &, std::span<const Token>, std::string_view) — logged once per site)
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"edit_check","arguments":{"path":".","symbol":"rankGraphTeleport"}}}' | ./build/ripwire --mcp`

*MCP `edit_check` on a CLEAN tree.*

**wall time: 21.99s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"<!-- ripwire edit-check schema=ripwire.edit-check/v1: sym='s contract NOW vs HEAD: status=unchanged|new-symbol|contract-change; <c n= p= incompatible=1 sites_l=> callers. counts_floor=1: every count is a FLOOR, never a total. graph_ … [line truncated: 1200 more bytes on this line]
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"edit_check","arguments":{"path":".","symbol":"rankGraphTeleport","legend":"compact"}}}' | ./build/ripwire --mcp`

*The same MCP `edit_check` with legend:"compact" — the CLI --legend=compact dialect on the MCP side (declared on the 16 XML verbs): ~5.5 KB of legend down to ~600 B, rows identical; an unknown or empty legend value is refused, never read as the default.*

**wall time: 15.36s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"<!-- ripwire edit-check schema=ripwire.edit-check/v1: sym='s contract NOW vs HEAD: status=unchanged|new-symbol|contract-change; <c n= p= incompatible=1 sites_l=> callers. counts_floor=1: every count is a FLOOR, never a total. graph_ … [line truncated: 1200 more bytes on this line]
"_index":"[index: files=5324 symbols=53441 hash=59afeb02]","_fresh":"ok"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````

## `printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"nosuchverb","arguments":{"path":"."}}}' | ./build/ripwire --mcp`

*An unknown verb name — the JSON-RPC error shape.*

**wall time: 1.75s**

`````
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"ripwire","version":"0.7.1-dev.117+g2d6423b14"},"capabilities":{"tools":{},"resources":{}},"instructions":"Map before reading files. Start a new task with explore; use from_trace for an error; use impact plus uses  … [line truncated: 759 more bytes on this line]
{"jsonrpc":"2.0","id":2,"error":{"code":-32602,"message":"unknown tool: 'nosuchverb' — call tools/list for the 33 available tools"}}
`````

stderr:

`````
[math degraded] Diagnostics::answerUnchanged <- "no STAMP record this run: every small git question is asked, as without one"  (gitstampcache.h:494, void rw::gitstampcache::Session::arm(const std::string &, bool) — logged once per site)
`````
