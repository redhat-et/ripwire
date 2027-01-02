#pragma once
#if !defined( RIPWIRE_QUALITY_TU )
#error "qdkind_churn.h is a SECTION of src/quality.h's translation unit - include it only from quality.h (see the kind-sections note there)"
#endif

// qdkind_churn.h — the short-horizon-churn kind of --quality-delta in its own header (QD-KINDS step 10): code this diff rewrites
// again within two weeks of commits that already rewrote it, whoever wrote it. Its window constants, the SELF / AMBIENT blame only
// it reads (blameIgnoresWhitespace, gitBlameRangeWindowCommits, churnEditWindowCommitCount) and how it judges a delta. It records
// nothing of its own: its baseline input is the shared raw-body hash (Snapshot::bodyHashBySym), which clones and perf-shape read
// too. It reopens `namespace rw::quality` below Origin and adds no API beyond `churn_kind`. Still in quality.h: the body hash and
// Facts::bodyHash, the window-ref body hashes and their qbody cache family (computeWindowRefBodyHashes, beside computeHeadSnapshot),
// gitWindowRefSha, the blame config pins (gitBlameConfigPins, shared with planlint.h), HistoryUnread and its disclosure, and the
// kind's legend sentences, which share paragraphs with other kinds' (churn= beside surface=; the unread_history= values).

namespace rw
{
namespace quality
{
namespace churn_kind
{

inline constexpr std::string_view kName = "short-horizon-churn";

// The window (moved from quality.h's §D#4 / §E-17 constants, where kReusedHelperMinFanin stays).
constexpr std::uint32_t   kShortHorizonDays        = 14;   // "code rewritten again within two weeks of landing" window (costs a second review; an unsettled change, whoever wrote it) — from git COMMIT TIMESTAMPS vs HEAD's epoch, not wall-clock (det-gate safe)
constexpr std::uint32_t   kShortHorizonMinCommits  = 2;    // only flag a symbol whose FILE already had ≥2 commits in the window (a genuine rewrite churn, not a first touch)

// ─── B10.2d — short-horizon-churn SELF vs AMBIENT split ────────────────────────────────────────────────
//
// The three existing gates (file churn-hot / this diff rewrites the symbol / committed thrash evidence)
// establish that a symbol IS short-horizon churn. This pass answers a NARROWER question about the CURRENT
// uncommitted edit specifically: how many COMMITTED commits inside the churn window last wrote the
// pre-existing lines this edit modifies. One or more ⇒ the edit touches hot content, facet churn="self"; none
// (the edit only ADDS lines, or touches lines that predate the window) ⇒ churn="ambient".
//
// Q-DIAL-1 (2026-09-10) — SEVERITY no longer follows that facet. BOTH facets are informational; what GATES is
// the count reaching kShortHorizonMinCommits, i.e. "rewritten by >= 2 COMMITTED commits inside the window, the
// working edit not counted". SELF-gates was measured at 0% precision over twelve landed commits (135 of 171
// gating rows, audit Q1 §2b/§2d) for a structural reason: on an active branch every symbol you wrote this week
// and are touching again modifies a line you yourself committed inside the window.
//
// Mechanism: `git diff --unified=0 HEAD -- path` gives zero-context unified-diff hunks
// ("@@ -oldStart[,oldCount] +newStart[,newCount] @@"; git omits a count of 1). A hunk with oldCount==0 is a
// PURE INSERTION — no old line touched, can never itself prove SELF ("the diff only ADDS lines", verbatim).
// For an oldCount>0 hunk whose NEW-side range overlaps the symbol's CURRENT [line, line+loc-1] span (from the
// working-tree ingest — the only line numbers ripwire has), `git blame --porcelain HEAD -L
// oldStart,+oldCount -- path` reports each touched OLD line's real last-commit committer-time; ANY such time
// inside the window ⇒ SELF. No external diff/blame library — parsed by hand (sscanf against the two
// count-optional header forms), consistent with the rest of this file's popen-based git mining.
//
// Degrade-only, in every direction: an unparseable hunk header is skipped (that hunk contributes nothing);
// a failed diff/blame subprocess (no git, no HEAD, path absent at HEAD) yields no output, so the loop simply
// never sets `hot` → AMBIENT, the safe default that never inflates severity on missing evidence. Deterministic
// for a fixed HEAD + fixed working tree (both diff and blame are pure functions of on-disk/committed state).

// Is a whitespace-only change to `relPath` a non-change (so churn blame may read through it with `-w`)? TRUE only for a
// language whose grammar gives leading whitespace no meaning. Everything else stays plain blame, so a re-indent counts as
// the rewrite it is: Python and GDScript (indentation is block structure), YAML (nesting), Markdown (indented code), Bash
// (`<<-` heredocs strip tabs only), TOML, and every path no extension classifies (a Makefile's recipe tabs, Haskell's
// layout rule). Known limit, accepted: `-w` also ignores whitespace INSIDE a line, string literals included.
inline bool blameIgnoresWhitespace( std::string_view relPath ) noexcept
{
    switch( langOfPath( relPath ) )
    {
        case Lang::Cpp:
        case Lang::C:
        case Lang::ObjC:
        case Lang::Java:
        case Lang::CSharp:
        case Lang::Go:
        case Lang::Rust:
        case Lang::Swift:
        case Lang::TypeScript:
        case Lang::JavaScript:
        case Lang::Php:
        case Lang::Kotlin:
        case Lang::Dart:
        case Lang::Lua:
        case Lang::Ruby:
        case Lang::Elixir:
        case Lang::Clojure:
        case Lang::Json:
        case Lang::Proto:
        case Lang::Zig:
            return true;
        default:
            return false;   // indentation-significant, whitespace-sensitive or unclassified: a re-indent is a rewrite
    }
}

// Blame `root`'s HEAD over `relPath`'s [startLine, startLine+lineCount-1] and APPEND, to `outShas`, the
// fnv1a64 of every DISTINCT commit that last wrote a line in that range at or after `windowCutoffEpoch` (the
// same cutoff basis gitFileCommitCountsInDayWindow and gitWindowRefSha use: HEAD's own committer epoch minus
// the window, never wall-clock).
//
// Q-DIAL-1 (2026-09-10) — this used to answer a BOOL ("is any line in this range hot"), which is the SELF vs
// AMBIENT question and nothing more. The churn kind's GATING question is narrower and needs a count: was this
// symbol rewritten by >= kShortHorizonMinCommits COMMITTED commits inside the window, not counting the working
// edit? One in-window commit is a single touch — the branch you are on — and gating on it made 135 of 171
// gating rows on twelve landed commits the agent's own footprint (audit Q1 §2b/§2d). Blame runs on HEAD, so
// the uncommitted edit is excluded BY CONSTRUCTION rather than by subtraction.
//
// The accumulator is a caller-owned vector rather than a return value because one symbol spans several diff
// hunks and a commit that wrote lines in two of them must count ONCE; the caller sorts + uniques the union.
// Ordering: blame output order, which is deterministic for a fixed HEAD + path, and the caller's sort makes
// the count order-independent anyway. NO short-circuit any more (the bool arm could stop at the first hot
// line): the whole range is read, which costs the rest of ONE already-spawned blame and no extra subprocess.
//
// PORCELAIN SHAPE, and why the sha is tracked separately from the time: `git blame --porcelain` prints a
// commit's metadata (committer-time among it) only the FIRST time that commit appears; later lines from the
// same commit carry the bare "<sha> <orig> <final> <n>" header alone. So the header line sets the CURRENT
// sha and the committer-time line decides whether that sha counts — a repeat header with no metadata needs no
// second decision, because the sha is already in (or already out of) the set.
//
// hwh-fix4 (N1): returns false when git did not answer (spawn failed, or blame exited non-zero: on a partial clone an absent
// intermediate blob fails it in about a second). A failed blame is not "no window commit": the caller says unknown.
//
// WHITESPACE IS NOT A REWRITE (r1204 QD-CHURN-WHITESPACE, `-w`): a plain blame attributes a re-indented line to the re-indent
// commit, which both MANUFACTURED a second in-window "rewrite" out of a formatter pass and HID the real writes underneath one
// (gate: test/qchurnwhitespacecheck.sh arms W and M). Rahman, Begoug & Shihab, arXiv:2611.21784, measured 18.8% of follow-up
// content modifications as whitespace-only. `-w` reads attribution through whitespace-only changes: the same one spawn per
// hunk, no new process, and a blame-only flag (no history walk reaches it). The per-FILE window count (gate 1, now=) is
// `git log --raw` and still counts a whitespace-only commit — making it content-aware means reading blobs on the walk.
// PER LANGUAGE (T3 review): `-w` is applied only where leading whitespace carries no meaning (blameIgnoresWhitespace). In
// Python, YAML, a Makefile or Haskell a re-indent moves code between blocks, so there it IS a rewrite and blame stays plain.
inline bool gitBlameRangeWindowCommits( const std::string& root, const std::string& relPath,
                                        std::uint32_t startLine, std::uint32_t lineCount, std::int64_t windowCutoffEpoch,
                                        std::vector<std::uint64_t>& outShas )
{
    if( startLine == 0 || lineCount == 0 )
    {
        return true;
    }
    const std::string cmd = gitCmd( " -c core.quotepath=false" ) + gitBlameConfigPins( root ) + " -C " + shSingleQuote( root )
                          + " blame --no-ext-diff --no-textconv" + ( blameIgnoresWhitespace( relPath ) ? " -w" : "" ) + " --porcelain -L " + std::to_string( startLine ) + ",+" + std::to_string( lineCount )
                          + " HEAD -- " + shSingleQuote( relPath ) + " 2>/dev/null";
    std::FILE* pipe = os::popen( cmd.c_str(), "r" );
    if( !pipe )
    {
        return false;
    }
    const std::size_t shasBefore = outShas.size();
    std::uint64_t curSha = 0;
    char buf[ 512 ];
    while( std::fgets( buf, sizeof( buf ), pipe ) )
    {
        std::string_view ln( buf );
        while( !ln.empty() && ( ln.back() == '\n' || ln.back() == '\r' ) )
        {
            ln.remove_suffix( 1 );
        }
        // a porcelain block-header line: 40 lowercase-hex sha, then " <origLine> <finalLine>[ <numLines>]".
        const bool isHeaderSha = ln.size() >= 40
            && std::all_of( ln.begin(), ln.begin() + 40, []( char c ){ return std::isxdigit( static_cast<unsigned char>( c ) ); } )
            && ( ln.size() == 40 || ln[40] == ' ' );
        if( isHeaderSha )
        {
            curSha = fnv1a64( ln.substr( 0, 40 ) );   // the sha itself carries no date — wait for its committer-time line
            continue;
        }
        if( ln.rfind( "committer-time ", 0 ) == 0 )
        {
            const std::int64_t t = std::strtoll( std::string( ln.substr( 15 ) ).c_str(), nullptr, 10 );
            if( t >= windowCutoffEpoch && curSha != 0 )
            {
                outShas.push_back( curSha );
            }
        }
    }
    if( os::pclose( pipe ) != 0 )
    {
        outShas.resize( shasBefore );   // a failed blame's partial output is not evidence either way
        return false;
    }
    return true;
}

// DiffHunk / DiffHunkMemo / gitDiffHunksVsHead / diffHunksMemoized / parseHunkHeaderLine — MOVED to
// diffhunks.h (2026-09-27) when --situ grew the symbol-granular change set and needed the same primitive:
// one hunk parser, both consumers (this churn lens and situ.h's change-set narrowing), zero clones. The
// types and both per-path accessors are unchanged; churnEditWindowCommitCount below consumes them as before.

// HOW MANY DISTINCT in-window COMMITS last wrote the pre-existing lines that the CURRENT uncommitted edit to
// `relPath` (vs HEAD) modifies inside the symbol's [symStart, symStart+symLoc-1] span. See the section comment
// above for the full mechanism. `symStart`/`symLoc` come straight from the working-tree Symbol (s.line /
// s.loc). `memo` is the caller-owned per-run hunk cache (P3).
//
// Q-DIAL-1: the two facts the churn kind reads off this ONE number, so they cannot drift apart —
//   >= 1  the edit touches hot content at all  → churn="self" (informational; it was the GATING rule until
//         2026-09-10, and it is the agent's own edit window on any active branch);
//   >= kShortHorizonMinCommits  the lines were rewritten by that many COMMITTED commits inside the window,
//         the working edit excluded (blame is on HEAD) → this is the rewrite-thrash the kind exists to name,
//         and the only form of it that gates.
// 0 (no hunk) stays AMBIENT. hwh-fix4 (N1): a hunk diff or a blame git refused sets `unreadOut` — the count is then not known
// (it may be short of the truth), and the caller reports churn="unknown", never ambient: a failed read is not "no window commit".
inline std::uint32_t churnEditWindowCommitCount( DiffHunkMemo& memo, const std::string& root, const std::string& relPath,
                                                 std::uint32_t symStart, std::uint32_t symLoc, std::int64_t windowCutoffEpoch,
                                                 bool& unreadOut )
{
    unreadOut = false;
    if( symStart == 0 )
    {
        return 0;
    }
    std::vector<std::uint64_t> shas;
    const std::uint32_t symEnd = symStart + ( symLoc > 0 ? symLoc - 1 : 0 );

    const DiffHunkRead& read = diffHunksMemoized( memo, root, relPath );
    if( !read.ok )
    {
        unreadOut = true;
        return 0;
    }
    for( const DiffHunk& h : read.hunks )
    {
        if( h.oldCount == 0 )
        {
            continue; // pure insertion — never SELF by itself ("adds lines")
        }

        // Overlap test in NEW-file (working-tree) coordinates, matching the symbol's own line numbers.
        //
        // r27 PURE-DELETION FIX: a deletion hunk is `@@ -o,c +n,0 @@` — it has NO new-side lines, and git
        // reports n = the line AFTER which the deleted text sat. Computing the end as `n + newCount - 1`
        // collapsed that to the EMPTY range [n,n], which considers the line BEFORE the seam and never the line
        // AFTER it. That asymmetry has no justification in the diff format: the edit's footprint is the SEAM
        // between new lines n and n+1, and BOTH adjacent lines are equally "next to what was removed". Under
        // the old collapse a deletion at a symbol's leading edge (n = symStart-1) fell entirely before the
        // symbol, was never blamed, and the row silently downgraded from churn="self" (major, GATES) to
        // churn="ambient" (sev=minor, does not gate) — a gating finding lost to an off-by-one.
        // HONESTY, measured (r27): the asymmetry is real, but no fixture was found in which fixing it flips an
        // emitted row — the churn kind's gate 2 requires the symbol's own raw body to have changed, which in
        // practice always produces a second hunk that already overlaps. So this is a correctness fix to the
        // hunk math with a conservative blast radius, not a behavior change with a demonstrated before/after.
        // It cannot manufacture noise on its own either: SELF still requires `git blame` to prove the deleted
        // lines were themselves last committed inside the churn window.
        const std::uint32_t hunkNewStart = h.newStart;
        const std::uint32_t hunkNewEnd   = ( h.newCount > 0 ) ? hunkNewStart + h.newCount - 1 : hunkNewStart + 1;
        if( hunkNewEnd < symStart || hunkNewStart > symEnd )
        {
            continue; // this hunk falls outside the symbol
        }

        if( !gitBlameRangeWindowCommits( root, relPath, h.oldStart, h.oldCount, windowCutoffEpoch, shas ) )
        {
            unreadOut = true;   // keep reading the other hunks: their commits still count, but the total is now a floor
        }
    }
    rw::sortutil::sortUnique( shas );   // a commit spanning two hunks of one symbol counts ONCE
    return std::uint32_t( shas.size() );
}

// One symbol this diff rewrites in a file that may have churned: gate 2 and the exemptions passed; gates 1/3 follow.
struct ChurnCandidate
{
    NodeId        node;
    std::uint64_t key;
    std::uint64_t baseBody;
};

// Gate 2 and the exemptions, from the trees in hand: the history reads in appendRows (the window ref tree, the blame)
// are asked only for a symbol this diff rewrites, so an unread one is named only when it could have held a row
// (hwh-fix4, N1: a clean tree or an untouched file never reports history it did not need). A rewritten symbol in a
// file under the commit bar is not a candidate; when the count walk was cut short its count may be short, so it marks
// historyUnread.churnWindow.
inline std::vector<ChurnCandidate> rewrittenCandidates( const IngestResult& ing, const Graph& g, const Snapshot& base, std::string_view root, Facts& facts,
                                                        const std::vector<std::uint32_t>& commitCounts, bool walkUnread, HistoryUnread& historyUnread )
{
    std::vector<ChurnCandidate> candidates;
    const gtl::btree_map<std::uint64_t, std::uint64_t>& nowBody = facts.bodyHash( ing );

    // fixture exemption, hoisted per file (path scan once, not per symbol).
    std::vector<std::uint8_t> fixtureByFile( ing.files.size(), 0 );
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        fixtureByFile[f] = isFixturePath( rootRelPath( ing, f ) ) ? 1 : 0;
    }

    ScratchMap<std::uint8_t> churnSeen( ing.symbols.size() );
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        if( i >= g.canonId.size() || g.canonId[i].empty() )
        {
            continue;
        }
        const Symbol& s = ing.symbols[i];
        if( s.kind == SymKind::Section || s.kind == SymKind::ModuleScope )
        {
            continue; // doc sections churn by design; a module scope has no body to churn (exempt)
        }
        if( s.fileId >= commitCounts.size() || fixtureByFile[s.fileId] )
        {
            continue; // fixtures churn by design (exempt)
        }
        // W1-S2: join on the path-qualified identity, NOT keyByNode — a scope-less symbol's
        // bare-canonId key folded every same-named symbol in the tree into one identity, so
        // gates 2+3 judged cross-file FOLDS (see bodyHashesBySym's doc; gate: §1d).
        const std::uint64_t key = pathQualifiedKey( relForHash( ing.files[ s.fileId ], root ), s );
        if( !insertScratchSeen( churnSeen, key ) )
        {
            continue; // one report per (file, scope, name) identity — same-file overloads fold (one key = one file, one gate 1)
        }
        const auto nb = nowBody.find( key );
        if( nb == nowBody.end() )
        {
            continue; // no hashable body now (decl only) → nothing to rewrite
        }
        const auto bb = base.bodyHashBySym.find( key );
        if( bb == base.bodyHashBySym.end() || bb->second == nb->second )
        {
            continue; // gate 2: absent from baseline = a first write, never churn; equal = this diff does not rewrite it
        }
        if( commitCounts[s.fileId] < kShortHorizonMinCommits )
        {
            historyUnread.churnWindow = historyUnread.churnWindow || walkUnread;   // gate 1 not met, or not known to be
            continue;
        }
        candidates.push_back( { i, key, bb->second } );
    }
    return candidates;
}

// Gate 3 plus the SELF/AMBIENT facet for each candidate (gates 1-2 already passed), one row each (see the section
// comment above churnEditWindowCommitCount). `refBody` = body hashes at the window reference commit, already loaded.
inline void appendRows( const IngestResult& ing, const Graph& g, const Origin& origin, std::string_view root, const std::vector<std::uint32_t>& commitCounts,
                        const std::vector<ChurnCandidate>& candidates, const gtl::btree_map<std::uint64_t, std::uint64_t>& refBody,
                        HistoryUnread& historyUnread, std::vector<Regression>& rows )
{
    // B10.2d — SELF-vs-AMBIENT window cutoff, same basis as gates 1/3 (HEAD's own committer epoch
    // minus the window, never wall-clock). A failed lookup leaves churnCutoffEpoch==0, and every
    // candidate below then reads churn="unknown" (the blame cannot be asked).
    const std::int64_t churnHeadEpoch   = gitHeadCommitEpoch( std::string( root ) );   // the same `log -1 --format=%ct HEAD` read, 0 on failure
    const std::int64_t churnCutoffEpoch = churnHeadEpoch > 0 ? churnHeadEpoch - std::int64_t( kShortHorizonDays ) * 86400 : 0;

    // P3 (r27) — ONE `git diff --unified=0 HEAD -- <path>` spawn per PATH for the whole loop. The
    // diff is a pure function of (HEAD, working tree), both fixed for this call, yet it used to be
    // re-spawned per symbol (measured: 8 byte-identical spawns for a single dirty file).
    DiffHunkMemo churnHunkMemo;
    for( const ChurnCandidate& c : candidates )
    {
        const Symbol& s  = ing.symbols[c.node];
        const auto    rb = refBody.find( c.key );
        // gate 3: rewritten across window commits (ref ≠ baseline body), or first COMMITTED inside the window.
        if( rb != refBody.end() && rb->second == c.baseBody )
        {
            continue;
        }

        // B10.2d: SELF vs AMBIENT — does THIS diff modify a pre-existing line that was itself
        // last committed inside the window? See the section comment above churnEditWindowCommitCount.
        // Q-DIAL-1 — ONE blame-derived number decides both the facet and the severity (see
        // churnEditWindowCommitCount): >=1 in-window commit on the edited lines is SELF, and it
        // is now INFORMATIONAL exactly as AMBIENT already was; >= kShortHorizonMinCommits is the
        // rewrite-thrash that gates. Measured on twelve LANDED commits of this repo (audit Q1
        // §2b): the old "SELF gates" rule fired 135 of 171 gating rows, 0% of them a finding a
        // reviewer would act on, because on an active branch the symbol you wrote this week and
        // are touching again is churn="self" by construction.
        bool                blameUnread   = churnCutoffEpoch <= 0;   // no HEAD epoch: the blame cannot be asked
        const std::uint32_t windowCommits = churnCutoffEpoch > 0
                                          ? churnEditWindowCommitCount( churnHunkMemo, std::string( root ),
                                                                        std::string( relForHash( ing.files[ s.fileId ], root ) ),
                                                                        s.line, s.loc, churnCutoffEpoch, blameUnread )
                                          : 0u;
        const bool gates = windowCommits >= kShortHorizonMinCommits;   // a floor at the bar already proves it, read or not
        // hwh-fix4 (N1): a refused read under the bar is unknown, never ambient (and never a gating claim it cannot prove)
        const bool unknown = blameUnread && !gates;
        historyUnread.churnRows += unknown ? 1u : 0u;
        const bool self = windowCommits > 0;
        rows.push_back( { std::string( kName ), g.canonId[c.node], 0, commitCounts[ s.fileId ], c.key,
                          !gates, unknown ? "unknown" : self ? "self" : "ambient", false } );   // now = window commit count on the file; origin: ALWAYS preexisting (gate 2 above required a baseline body)
        origin.stamp( rows, c.node );
    }
}

// ── §D#4-2 short-horizon churn (code rewritten again within two weeks of landing, whoever wrote it) ───────────────────
// A symbol flags iff THREE independent gates all hold (signal-to-noise round, 2026-07-13):
//   1. its FILE had ≥ kShortHorizonMinCommits commits in the last kShortHorizonDays (git COMMIT TIMESTAMPS
//      vs HEAD's epoch — deterministic, NOT wall-clock);
//   2. THIS diff rewrites it: the symbol exists in the baseline AND its RAW-body hash differs (a raw-byte
//      hash, not metrics — `return 2` → `return 3` moves no metric yet IS a rewrite). A symbol ABSENT from
//      the baseline is a FIRST write, not a REwrite — brand-new symbols never flag (the old behavior fired
//      on every added symbol in an active file by construction, drowning real thrash);
//   3. COMMITTED thrash evidence: the symbol's baseline (HEAD) body differs from its body at the churn-
//      window reference commit — or it first appeared inside the window — i.e. commits ALREADY rewrote it
//      recently and the working tree is rewriting it AGAIN. Without this gate the current uncommitted edit
//      alone counted as churn, flagging every touched symbol in any active file. Markdown Sections and
//      test-fixture paths are exempt (docs and fixtures churn by design — the noise rules).
// All three gates join on pathQualifiedKey, never the bare canonId — see bodyHashesBySym's doc
// (W1-S2 cross-file misattribution; gate: test/qualitysignalcheck.sh §1d).
// Git access uses computeDelta's own `root` (= cfg.rootPath on the CLI, the real repo root over MCP);
// no git / no HEAD / no obtainable window ref → this kind simply reports nothing (degrade, precision-first).
inline void judge( const IngestResult& ing, const Graph& g, const Origin& origin, std::string_view root, Facts& facts,
                   const std::vector<std::string>& excludes, std::size_t maxFileBytes, HistoryUnread& historyUnread, std::vector<Regression>& rows )
{
    PROFILE_SCOPE_DESCRIBE( "qd delta: churn_kind::judge" );
    const Snapshot& base = origin.base();
    // qd-memory-degrade: no window mining when the kind is not asked for (computeDelta calls judge only when it is selected)
    bool walkUnread = false;   // hwh-fix4 (N1): the count walk ended before the window floor, so a count can be short
    const std::vector<std::uint32_t> commitCounts = gitFileCommitCountsInDayWindow( std::string( root ), ing, kShortHorizonDays, &walkUnread );
    const bool anyChurn = std::any_of( commitCounts.begin(), commitCounts.end(),
                                       []( std::uint32_t c ){ return c >= kShortHorizonMinCommits; } );
    const std::vector<ChurnCandidate> candidates = ( anyChurn || walkUnread )
                                                 ? rewrittenCandidates( ing, g, base, root, facts, commitCounts, walkUnread, historyUnread )
                                                 : std::vector<ChurnCandidate>{};

    // The window ref tree is read only when a candidate needs it (an empty candidate list reads nothing and loses nothing);
    // a file reached the window threshold, so history exists: a ref tree that did not load is unread, not absent.
    using RefBodies = std::pair<gtl::btree_map<std::uint64_t, std::uint64_t>, bool>;
    const auto [ refBody, refOk ] = candidates.empty() ? RefBodies{ {}, true }
                                                       : computeWindowRefBodyHashes( std::string( root ), kShortHorizonDays, excludes, maxFileBytes );
    historyUnread.churnTree = !refOk;
    if( refOk && !candidates.empty() )
    {
        appendRows( ing, g, origin, root, commitCounts, candidates, refBody, historyUnread, rows );
    }
}

}   // namespace churn_kind
}   // namespace quality
}   // namespace rw
