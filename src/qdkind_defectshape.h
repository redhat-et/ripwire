#pragma once
#if !defined( RIPWIRE_QUALITY_TU )
#error "qdkind_defectshape.h is a SECTION of src/quality.h's translation unit - include it only from quality.h (see the kind-sections note there)"
#endif

// qdkind_defectshape.h — the defect-shape kind of --quality-delta in its own header (QD-KINDS step 6): what it records into the
// snapshot, how it judges a delta, and its row legends. The facts are the gather step's (Facts::defects: defectSitesOf /
// the FileWalk's defectSitesOfFile over the C-family tables, in quality.h) and the per-file scanners countdrift.h's and
// defectshape.h's; this header is the kind's surface to the engine (addKindPasses, computeDelta, the verb's row readings).
// It reopens `namespace rw::quality` below Origin, sees every type quality.h declared above its include, and adds no API
// beyond `defectshape_kind`. Still in quality.h: the site record (DefectSiteKey, the blob and sidecar I/O), the row key
// (defectRowKey), the gating exception in rowGates, the stale-ack rule (staleForDefectShape) and the scheme aliases.

namespace rw
{
namespace quality
{
namespace defectshape_kind
{

inline constexpr std::string_view kName = "defect-shape";

// Record: the snapshot's part — every offending site (a sorted multiset of anchor + site identity) and each scanned file's presence
// record, filtered to the baseline files inside defectSitesOf (IDENTITY BASIS). The masked variant (fileInBaseline or a macro
// override: the C-family tables built from the baseline files only) is a different value, so Facts::defects computes it into
// `ownSites` instead of the shared memo.
inline void record( const IngestResult& ing, const std::vector<char>* fileInBaseline, const std::vector<std::string>* macroOverride, Facts& facts,
                    Snapshot& part )
{
    std::vector<DefectSiteAt>        ownSites;
    const std::vector<DefectSiteAt>& sites = facts.defects( ing, fileInBaseline, macroOverride, ownSites, nullptr );
    part.defectSites.resize( sites.size() );
    std::ranges::transform( sites, part.defectSites.begin(), &DefectSiteAt::key );
}

// Judge: a site is NEW when its identity (facet + normalized text) occurs more often in the current tree than in
// the baseline, REPO-WIDE: an untouched, moved or renamed defect is not new, an edited one is, and a swap
// (one site fixed and another added in the same definition) still is. The excess of each identity is
// credited to the anchors that hold more copies of it now than at the baseline, in anchor-key order
// (deterministic). An anchor credited with a new site of a facet gets ONE row for that facet; was= and now=
// count the anchor's sites of that facet on each side. format-arity gates on ANY origin — a placeholder /
// argument mismatch is a defect, not debt; npos-wrap and unsigned-wrap gate only on a row anchored in a CHANGED function (one the
// baseline did not hold, or whose raw body differs from the baseline's: bodyRewritten), so an existing site the change did not
// touch never gates, whatever made it read as new; the other facets are report-only: sev="minor" by facet, not by size. A file the baseline could not read judges none of its sites.
// Called from computeDelta with its Origin (the healed floor, the existed oracle and the locator).
inline void judge( const IngestResult& ing, const Graph& g, const Origin& origin, std::string_view root, Facts& facts,
                   const std::vector<std::string>* macroOverride, std::uint32_t& shellCut, std::vector<Regression>& rows )
{
    PROFILE_SCOPE_DESCRIBE( "qd delta: defectshape_kind::judge" );
    const Snapshot&                  base     = origin.base();
    std::vector<DefectSiteAt>        ownSites;
    const std::vector<DefectSiteAt>& nowSites = facts.defects( ing, nullptr, macroOverride, ownSites, &shellCut );   // QD-PASS-ONCE
    const auto isRealSite = []( std::uint64_t v ) { return v != kDefectFilePresent && v != kDefectFileUnreadable; };
    std::vector<std::uint64_t> baseVals, nowVals, baseUnreadable;
    for( const DefectSiteKey& d : base.defectSites )
    {
        if( isRealSite( d.site ) )
        {
            baseVals.push_back( d.site );
        }
        else if( d.site == kDefectFileUnreadable )
        {
            baseUnreadable.push_back( d.anchor );
        }
    }
    for( const DefectSiteAt& d : nowSites )
    {
        if( isRealSite( d.key.site ) )
        {
            nowVals.push_back( d.key.site );
        }
    }
    std::sort( baseVals.begin(), baseVals.end() );
    std::sort( nowVals.begin(), nowVals.end() );
    std::sort( baseUnreadable.begin(), baseUnreadable.end() );
    const auto countOf = []( const std::vector<std::uint64_t>& v, std::uint64_t x )
    {
        const auto r = rw::sortutil::equalRange( v.begin(), v.end(), x );
        return static_cast<std::uint32_t>( r.second - r.first );
    };
    // the repo-wide excess still to credit, per identity
    std::vector<std::pair<std::uint64_t, std::uint32_t>> excess;
    for( std::size_t k = 0; k < nowVals.size(); )
    {
        const std::uint64_t v  = nowVals[k];
        const std::uint32_t nN = countOf( nowVals, v );
        const std::uint32_t nB = countOf( baseVals, v );
        if( nN > nB )
        {
            excess.push_back( { v, nN - nB } );
        }
        k += nN;
    }
    const auto baseAnchorCount = [ & ]( std::uint64_t anchor, std::uint64_t site )
    {
        const auto r = rw::sortutil::equalRange( base.defectSites.begin(), base.defectSites.end(), DefectSiteKey{ anchor, site } );
        return static_cast<std::uint32_t>( r.second - r.first );
    };
    const auto facetCount = []( const auto& sites, std::uint64_t anchor, defectshape::Facet f, auto keyOf )
    {
        std::uint32_t n = 0;
        for( const auto& s : sites )
        {
            const DefectSiteKey& k = keyOf( s );
            n += ( k.anchor == anchor && k.site != kDefectFilePresent && k.site != kDefectFileUnreadable && defectFacetOf( k.site ) == f ) ? 1u : 0u;
        }
        return n;
    };
    struct Credited
    {
        std::uint64_t      anchor = 0;
        defectshape::Facet facet  = defectshape::Facet::FormatArity;
        const DefectSiteAt* first = nullptr;
    };
    // ── ROW 8 of the super-linear audit (2026-11-28) ──────────────────────────────────────────────────
    // `credited` is the ORDERED TRUTH and stays a vector: the row loop below reads it in insertion order,
    // and the probe DEREFERENCES what it finds (`seen->first = &at`, the row's earliest new site). So the
    // hash structure is a pure membership SIDE-TABLE over it — anchor -> the indexes of that anchor's
    // entries — never a replacement for it. Swapping the container out from under an ordered consumer is
    // the mistake the sibling lane's row 3556 recorded; this does not.
    // The probe was a linear find_if over a GROWING vector, so a tree with N distinct new (anchor, facet)
    // rows paid N^2/2 compares: 4,000 new sites measured 7,998,000, and 16,000 measured 127,992,000.
    // Exactness: the key is the anchor ITSELF (an exact 64-bit compare inside the bucket, not a hash
    // match), and the facet is compared exactly against each candidate entry. A list holds at most one
    // entry per facet, so it is bounded by the facet count, not by the tree.
    std::vector<Credited>                                 credited;
    HashMap<std::uint64_t, rw::SmallVec<std::uint32_t, 4>> creditedAt;
    const auto creditedIndexOf = [ & ]( std::uint64_t anchor, defectshape::Facet f ) -> std::uint32_t
    {
        const auto at = creditedAt.find( anchor );
        if( at == creditedAt.end() )
        {
            return UINT32_MAX;
        }
        for( const std::uint32_t idx : at->second )
        {
            qscanAdd( qualityScanCounters().defectCreditCmp );   // row 8's instrument: one credited entry compared
            if( credited[ idx ].facet == f )
            {
                return idx;
            }
        }
        return UINT32_MAX;
    };
    for( std::size_t k = 0; k < nowSites.size(); )
    {
        const DefectSiteKey key = nowSites[k].key;
        std::size_t         e   = k;
        while( e < nowSites.size() && nowSites[e].key == key )
        {
            ++e;
        }
        const std::uint32_t headA = static_cast<std::uint32_t>( e - k );
        const DefectSiteAt& at    = nowSites[k];
        k                         = e;
        if( !isRealSite( key.site ) || at.fileId >= ing.files.size()
            || rw::sortutil::binarySearch( baseUnreadable.begin(), baseUnreadable.end(), defectFileAnchor( relForHash( ing.files[ at.fileId ], root ) ) ) )
        {
            continue;
        }
        const std::uint32_t baseA = baseAnchorCount( key.anchor, key.site );
        const auto ex = rw::sortutil::lowerBound( excess.begin(), excess.end(), std::pair<std::uint64_t, std::uint32_t>{ key.site, 0 } );
        if( headA <= baseA || ex == excess.end() || ex->first != key.site || ex->second == 0 )
        {
            continue;
        }
        ex->second -= std::min( ex->second, headA - baseA );
        const defectshape::Facet f    = defectFacetOf( key.site );
        const std::uint32_t      seen = creditedIndexOf( key.anchor, f );
        if( seen == UINT32_MAX )
        {
            creditedAt[ key.anchor ].push_back( static_cast<std::uint32_t>( credited.size() ) );
            credited.push_back( { key.anchor, f, &at } );
        }
        else if( defectshape::facetNamesSite( f ) && at.line < credited[ seen ].first->line )
        {
            credited[ seen ].first = &at;   // the row names its earliest new site (p= is the site's line); key order is not line order
        }
    }
    for( const Credited& c : credited )
    {
        const std::uint32_t was = facetCount( base.defectSites, c.anchor, c.facet, []( const DefectSiteKey& d RW_LIFETIMEBOUND ) -> const DefectSiteKey& { return d; } );
        const std::uint32_t now = facetCount( nowSites, c.anchor, c.facet, []( const DefectSiteAt& d RW_LIFETIMEBOUND ) -> const DefectSiteKey& { return d.key; } );
        const NodeId        owner = c.first->owner;
        const std::string   rel( relForHash( ing.files[ c.first->fileId ], root ) );
        const bool          isNew = ( owner != kNoNode )
                                      ? !origin.existed( c.anchor )
                                      : !rw::sortutil::binarySearch( base.defectSites.begin(), base.defectSites.end(), DefectSiteKey{ c.anchor, kDefectFilePresent } );
        const std::string   sym = ( owner != kNoNode && owner < g.canonId.size() && !g.canonId[owner].empty() ) ? g.canonId[owner] : rel;
        const std::uint64_t rowKey = defectRowKey( c.anchor, c.facet, defectSiteValsOf( nowSites, c.anchor, c.facet, []( const DefectSiteAt& d RW_LIFETIMEBOUND ) -> const DefectSiteKey& { return d.key; } ) );
        // npos-wrap / unsigned-wrap: gating only in a CHANGED function — one the baseline did not hold, or whose body the change edited
        const bool inChangedFn = owner != kNoNode && ( isNew || bodyRewritten( ing, base, facts, c.anchor ) );
        const bool gates       = defectshape::facetGatesOnAnyOrigin( c.facet ) || ( defectshape::facetGatesInChangedFunction( c.facet ) && inChangedFn );
        rows.push_back( { std::string( kName ), sym, was, now, rowKey, !gates, std::string( defectshape::facetName( c.facet ) ), isNew } );
        // unchecked-status and unhandled-arm name their SITE, not the definition: p= is the first new site's line, and
        // call= the call whose status is dropped / why= what the classifier leaves out, so the row reads without opening
        // the body (a 300-line function holds many calls and switches)
        const bool atSite = defectshape::facetNamesSite( c.facet );
        if( owner != kNoNode && !atSite )
        {
            origin.stamp( rows, owner );
        }
        else
        {
            rows.back().path = rel;
            rows.back().line = c.first->line;
        }
        rows.back().call = atSite ? std::string( c.first->call ) : std::string();
        rows.back().why  = c.first->why;
    }
}

// Emitted only when a defect-shape row is in the document: the facets defect= names, which one gates and
// why, what a file-anchored row's sym= is, and what the kind does NOT check (so no row is not a verdict there).
inline constexpr const char* kLegend =
    "defect-shape rows name a known defect SHAPE this change added, in defect=: format-arity (a literal "
    "std::format/print/format_to, fmt::, rw::emitTo/formatTo or Python \"literal\".format format whose "
    "fields do not match its arguments), utf8-cut (C++ display text cut at a byte cap and given an ellipsis "
    "with no UTF-8 boundary back-off in the function), dedup-first (C++ std::unique keeping the first of a "
    "run over a type with a severity field that neither the predicate nor the sort before it reads) and "
    "vacuous-assert (a Bash test script's assertion that PASSES on an empty text - an absence grep, [ -z ], a "
    "cmp/diff/= of two texts - read off a run whose failure nothing checks: a capture, a pipe without pipefail, a "
    "file it redirected into, a wrapper whose status is dropped; also a FAIL reporter called inside $( ), whose "
    "flag dies with the subshell, an rc=$? no test reads, and a `| head || fallback` that reads head's status), "
    "so a crash reads as PASS. A site is new only when its normalized text occurs more often than "
    "at the baseline (repo-wide, per shape), so a moved or renamed one is not; was= and now= count the shape's sites "
    "in the anchor, the innermost definition or, for top-level code, the file (then sym= is the path). "
    "format-arity gates on any origin: a placeholder/argument mismatch is a defect, not debt; npos-wrap and unsigned-wrap "
    "gate in a changed function. utf8-cut, "
    "dedup-first and vacuous-assert are always sev=\"minor\": report-only by facet, not by size. Python "
    "percent-formatting and f-strings are not checked, nor the C printf family (printf, fprintf, snprintf), nor a format held in a named constant, a macro or a "
    "runtime wrapper, a pack expansion, an argument that may be a macro (a name the file #defines, a function-like "
    "macro the tree defines, or an ALL_CAPS name called; an object-like macro defined only in another file is not "
    "seen), a call with a preprocessor directive inside it or under a literal #if 0 (#if false, #if (0), #if 0 && X "
    "and the #else of #if 1 read as live), an escape that "
    "spells a brace, an unqualified format() call, a named dedup predicate, a utf8 cut in a function that "
    "backs off a continuation byte anywhere, or a vacuous-assert comparison of counts (a failed run counts 0 rows), "
    "a text read off stderr, or a sentinel a helper prints on failure: no row there is no verdict. ";

// Emitted only when a defect-shape unchecked-status row is in the document (beside kLegend): the shape, what
// its p= and call= name, the fix, and the floors.
inline constexpr const char* kUncheckedStatusLegend =
    "unchecked-status: a call whose return is an I/O or child status, dropped, so a failure reads as success - C/C++ "
    "pclose, rename, write, system or fflush, an fclose of a stream or a close of a descriptor the function wrote, or a waitpid "
    "that drops the child's status too, made as a whole statement; Python subprocess.run with no check=, subprocess.call or "
    "os.system as a whole statement or bound to a name no later line reads, or subprocess.run( ... ).stdout. p= is the first new "
    "site's line and call= the call. Fix: check the status (check=True), or cast to (void) / bind to _ with a reason. Not "
    "checked: a call inside a macro or helper argument, a stream written through another spelling, Go's _ = f() and Rust's "
    "let _ = f(): no row there is no verdict. ";

// Emitted only when a defect-shape unhandled-arm row is in the document (beside kLegend): the shape, what
// its p= and why= name, the fix, and the floors.
inline constexpr const char* kUnhandledArmLegend =
    "unhandled-arm: a classifier over a closed set that gives a value it does not name no outcome - a C/C++ switch with no "
    "default: over an in-tree enum that decides a value (an arm returns one, or every arm assigns one name) and leaves "
    "an enumerator out (count sentinels and aliases are owed no arm); a shell case with no *) arm that ends its function with "
    "every arm a return/echo/printf, or whose arms each set one name read after esac; a Python if/elif chain or match that "
    "ends a value-returning function with no else, so an unmatched value returns None (an Enum this file defines is checked "
    "for coverage). p= is the first new site's line and why= what is left without an outcome. Fix: add the arm, or a "
    "default/else/*) that states the decision. Not checked: an enum defined outside the indexed tree or under #if, a switch "
    "over an int, a comment in the switch that states the omission, a Python enum from another module, a chain of range "
    "tests (score >= 90 ... elif score >= 80: only equality against a closed set is read), TypeScript (no never-check "
    "reading) and Rust (the compiler checks match): no row there is no verdict. ";

// Emitted only when a defect-shape zero-evidence row is in the document (beside kLegend): the shape, its
// twin rule, and the floors.
inline constexpr const char* kZeroEvidenceLegend =
    "zero-evidence: a Bash test script's arm that PASSES when every run it reads exits 0 and prints nothing - an "
    "absence grep, a cmp/diff/= of two answers (a determinism or warm==cold arm) - and that no TWIN can catch: no other "
    "arm that reads the same run, the file its stdout or stderr went to, or a variable captured from them can go red "
    "on that empty answer. A checked exit status does not help: exit 0 with an empty answer passes it. Not a row: an arm "
    "whose claim IS emptiness ([ -z ], [ ! -s ] and no text compared), a statement a vacuous-assert shape already names. "
    "Fix: add the positive twin - assert the answer holds the row or root the absence is judged in. Not checked: a twin "
    "reached only through a helper's parameterized path ($TMP/$1.out), a verdict echoed by a helper (say $(hasnt ...)), and a "
    "file two runs write in turn (a twin on the first write counts for the second): no row there is no verdict. One line, "
    "one row: when the arm also chains `&& ok ... || no ...`, this row stands for the line and no borrowed-verdict row is added. ";

// Emitted only when a defect-shape status-unread row is in the document (beside kLegend): the shape, what it
// shares with vacuous-assert, the fix, and the floors.
inline constexpr const char* kStatusUnreadLegend =
    "status-unread: a Bash test script that captures a command under test, x=$( cmd ), reads that command's exit status nowhere "
    "(no rc=$? that is tested, no ||, no if around it, no set -e), and then judges $x with an arm that NEEDS text: a grep -q "
    "without -v, a [ \"$x\" = LITERAL ], a case whose passing arm is a specific pattern. A run that prints the expected line and "
    "then crashes passes that arm: the test reports a binary that died as one that worked. It is vacuous-assert's other half: "
    "a crash that prints nothing passes an ABSENCE arm, a crash that prints the line passes a PRESENCE arm, and both come "
    "from the same dropped status. The status verdict is the exit-status matcher's (the one gateexitcheck holds equal to "
    "test/lib/exitstatus.py). Fix: read it, `x=$( cmd ) || exit 1` or `rc=$?` and a test of rc before the judgment. "
    "Report-only: the row is a question, since a run meant to fail may be judged on its message alone. Not a row: a "
    "capture whose status is read, a negative arm (grep -qv, [ -z ], a case whose only passing arm is *) or one for \"\"), a bare [ -n ] "
    "or [ -s ] (the premise zero-evidence asks for), a command the exit-status matcher does not call under test (jq, a python3 "
    "script, ls), an arm that also reads a run whose status IS read, an rc=$? taken and never compared (the unread-rc shape owns "
    "that statement), a statement a vacuous-assert or zero-evidence row already names (one line, one row), a run read inline "
    "(\"$( cmd )\" in the test), a pipe straight into the arm, and a [[ ]] test: no row there is no verdict. The run may instead "
    "write a FILE the arm reads, `cmd >\"$out\"` then `grep -q X \"$out\"` or `cmp \"$out\" GOLDEN` (also through a function whose "
    "writer takes the file as an argument): the same status rule, and a `>>` append is not read. ";

// Emitted only when a defect-shape silent-cap row is in the document (beside kLegend): the stop shapes, what
// counts as a trace, and the floors. The measured precision is stated: 12 of 17 rows on this project's own tree are real
// (docs/EVALS.md, SILENT-CAP-2), so the row is a question to answer, not a verdict.
inline constexpr const char* kSilentCapLegend =
    "silent-cap: a C++ loop or walk that STOPS at a constant limit and leaves no trace. The site: a counter the function "
    "grows (++n, n + 1 passed on, C.size() of a list it appends to) against a constant or a fixed array's size, as a loop "
    "condition beside another one (more && n < kMax), a bare stop (if n >= kMax: break / continue / return), a keep with no "
    "else (if n < kMax: append), or X.substr( a, kMax ). Silent: the limit is named nowhere else in the function or in "
    "another function of the tree outside such a stop, no static_assert names it, nothing counts or flags beside the stop, "
    "the counter and the walked list's size are not read after it, and a returned value is one the function returns "
    "elsewhere too. Also not a row: a loop that appends nothing and calls nothing, a list that grows again after the "
    "loop, a keep whose caller counts beside the call, a name with total in it beside the list. why= names the limit. Fix: record the stop where a reader sees it (a capped / floor attribute, a "
    "DISCLOSE), or say why it cannot change an answer and ack the row. About six rows in ten are real on the measured trees; "
    "the others are work bounds that cut no answer and stops disclosed in a way this check does not read. Not checked: a "
    "number as the limit (a runaway guard), a limit that is a parameter or a member (the caller's requested size), a "
    "search that leaves on a find, a size filter on one input (if x.size() > kMax: skip), a std::min clamp, a fixed "
    "format buffer, a flag the stop sets that no reader emits, C and the other languages: no row there is no verdict. ";

// Emitted only when a defect-shape count-drift row is in the document (beside kLegend): the two checks and
// the floors.
inline constexpr const char* kCountDriftLegend =
    "count-drift: a count word that introduces a list of names (\"the six facets: a, b, ...\", \"three verbs (a, b, c)\") in "
    "Markdown or a C/C++ string literal, and the count is wrong: the list holds another number of names, or every name is "
    "in one of the tree's string-literal name arrays (a kind table, a facet table) and that array holds another number - "
    "why= says which, and names the members the list leaves out. Fix: correct the count or the list (a new member of the "
    "array is usually what the text missed). Not checked: a count with no list after it, a list of prose or of glosses "
    "that list (memguardcheck (B6b, B21)), a set held in an enum, a switch or a struct rather than a string array, a "
    "Markdown file's own tables, and in an ingest_scope=\"changed-files\" answer an array in an unchanged file: no row "
    "there is no verdict. ";

// Emitted only when a defect-shape borrowed-verdict row is in the document (beside kLegend): the shape, where
// its definition lives, and why the wrapped spelling is not one.
inline constexpr const char* kBorrowedVerdictLegend =
    "borrowed-verdict: a Bash test script that reports a verdict through `cmd && ok \"...\" || no \"...\"` on ONE physical "
    "line. `||` binds to the whole `&&` chain, so the FAIL reporter fires when the PASS reporter ITSELF returns non-zero: a "
    "failed write of the PASS line (a closed stdout, a full disk) runs the FAIL reporter for an arm that PASSED, in that "
    "arm's own words. Fix: give the PASS reporter a contract it cannot break (`...; return 0`, so the `||` can only read "
    "the condition), or split the two reports so that neither one's status reaches the other: an if/else, or a "
    "`|| { no \"...\"; return 1; }` whose FAIL arm ends the arm before the `ok \"...\"` on the next statement (a bare "
    "`|| no \"...\"` falls through and prints both). Report-only: whether a given chain misreports "
    "depends on that reporter's return contract, which this check does not read. Not a row: the same chain spelled across "
    "backslash-continued lines (the identical construct, left alone on purpose), the reverse polarity (`&& no ... || ok "
    "...`, whose FAIL arm runs first), a chain inside a $( ) or a heredoc body, a PASS reporter the script never defines "
    "and does not name like one, a script outside a test path, and a line a zero-evidence or vacuous-assert row already "
    "names (one line, one row: that row is the deeper defect): no row there is no verdict. ";

// Emitted only when a defect-shape npos-wrap row is in the document (beside kLegend): the shape, where it gates,
// what clears it, the fix, and the floors.
inline constexpr const char* kNposWrapLegend =
    "npos-wrap: C++ `x.find( c ) + K` (find, rfind or a find_*_of; K any addend but a literal 0) with no npos test of that value "
    "earlier in the function. On a miss npos + K wraps to K - 1 (npos + 1 is 0, the start of the text): a Release build silently "
    "reads it as a position, and -fsanitize=integer "
    "traps it. GATES in a changed function (one the change added or edited); in a function it did not edit the row is "
    "sev=\"minor\". p= is the first new site's line. Cleared by any earlier test the scan "
    "can read: the same call, or a name bound to it, compared with npos (a ?: arm, an if, an early return, a loop condition); "
    "a find on the same receiver whose literal holds this needle, compared with npos (find( \"::\" ) proves rfind( ':' ); a find "
    "that has a start position is cleared only by one with the same start, token for token, searching the same way: not by "
    "one with no start, another start, or the other direction, rfind for find); or a "
    "starts_with / ends_with / contains on it with such a literal. Fix: branch on npos (`p == npos ? whole : s.substr( p + 1 )`), "
    "or ack the row naming the invariant that makes the byte present. Not checked: a guard after the site, a helper or "
    "invariant that proves the byte, a value parenthesized before the +, `K + x.find( c )`: no row there is no verdict. ";

// Emitted only when a defect-shape npos-stored row is in the document (beside kLegend): the shape and why it is
// report-only.
inline constexpr const char* kNposStoredLegend =
    "npos-stored: C++ `p = x.find( c ); ... p + K` where nothing compares p (==, !=, <, >, a std::min / std::max clamp) "
    "earlier in the function and no presence test clears the find. p= is the first new use's line. Report-only: whether a "
    "test the scan sees dominates the use is not proven, so it is debt to read; npos-wrap is the gating inline form. ";

// Emitted only when a defect-shape unsigned-wrap row is in the document (beside kLegend): the shape, where it
// gates, the fix, and the floors.
inline constexpr const char* kUnsignedWrapLegend =
    "unsigned-wrap: a C++ counter n post-decremented inside its own test against zero (the `> 0` and `== 0` forms) where the "
    "nearest declaration of n in scope earlier in the function (its parameters included) is unsigned (size_t, size_type, "
    "unsigned, a uintN_t) and nothing rules a zero n out first: no left operand of && tests n nonzero, and no earlier "
    "`if( n == 0 )` / `if( !n )` in the same or an enclosing block leaves on zero (return, continue, break, throw, co_return) "
    "with n unwritten and unaliased (no &n or std::addressof, no reference or std::ref to it, no [&] lambda) and the "
    "decrement running once past it (not in a loop, lambda or local class opened after it, no case label, #if arm or "
    "structured binding of n between, no goto in the function). The final test still decrements, so a counter at 0 "
    "wraps to its type's maximum: a Release build is silent, and -fsanitize=integer traps it. GATES in a changed function, like "
    "npos-wrap. p= is the first new site's line. Fix: count a 1-based cursor down (test c > 0, then pre-decrement c; index "
    "c - 1), or ack the row. Not checked: a member, global or auto counter, a post-decrement alone or tested with != 0, a "
    "pre-decrement, `size() - 1`, n passed by reference to a call between the guard and the decrement (std::swap, >>), a "
    "preprocessor directive that does not begin its line (`/* c */ #ifdef`): no row there is no verdict. ";

}   // namespace defectshape_kind
}   // namespace quality
}   // namespace rw
