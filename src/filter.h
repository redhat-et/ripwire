#pragma once

// filter.h — --ignore-tests: drop symbols/references in test files so the token
// window is packed with production logic. Post-ingest, densifies symbol ids.

#include "model.h"
#include "docparse.h"     // lowerExtOf / isDocExtension — the single source of truth for "this file is a DOCUMENT"
#include "queryshape.h"   // the QUERY half of the shape-conditional document demotion below
#include "infra/namesplit.h"   // isIdentChar — the word byte the doc-mention cue matcher bounds on
#include "infra/sortutil.h"    // svLess — string_view order without libstdc++'s length subtraction (portablebuildcheck #6)

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// Does `p` contain `seg` (which must end in '/') as a whole leading directory component? Factored out of
// isTestPath so pathTierOf below can ask the same question about bench/fixture dirs without a second copy
// of the scan — the copy is what would drift. dirSegmentAt answers WHERE the first such component starts (npos when
// none), for the Apple rule below that asks which of two components comes first.
inline std::size_t dirSegmentAt( std::string_view p, std::string_view seg ) noexcept
{
    std::size_t pos = 0;
    while( ( pos = p.find( seg, pos ) ) != std::string_view::npos )
    {
        if( pos == 0 || p[pos - 1] == '/' )
        {
            return pos;
        }
        ++pos;
    }
    return std::string_view::npos;
}

inline bool hasDirSegment( std::string_view p, std::string_view seg ) noexcept
{
    return dirSegmentAt( p, seg ) != std::string_view::npos;
}

// True when s ends with the lowercase suffix e, ignoring ASCII case in s. The crawl lowercases an extension before it
// picks a language (ingest_crawl.h), so test-widget.SH is indexed as Bash and has to read as a shell script here too.
inline bool endsWithLowerAscii( std::string_view s, std::string_view e ) noexcept
{
    return s.size() >= e.size()
        && std::ranges::equal( s.substr( s.size() - e.size() ), e, []( char a, char b ) { return ( a >= 'A' && a <= 'Z' ? static_cast<char>( a + ( 'a' - 'A' ) ) : a ) == b; } );
}

// rv-test-gate-tsjs G2 (delta review, treated as a real defect, not advisory): jest's OWN default
// `testMatch` collects every file under a `__tests__/` directory, named or not — a real, common JS/TS
// convention this function did not recognize, so such a file was invisible to `--test-gate` (and every
// other tested=/untested= partition) before this fix: `src/__tests__/lib.js` read as an untestable
// module-scope owner even though jest runs it by default. Added HERE (not scoped to a JS/TS extension
// check) because isTestPath is the ONE language-neutral test-path convention every verb shares
// (this file's own banner) — a directory NAMING convention, unlike a file extension, is not inherently
// tied to one language (Dart/Flutter's own test tooling uses the same directory name), and BRIEF_COMMON's
// language-neutrality rule prefers one shared mechanism over a per-language special case when the
// mechanism itself does not need to differ. Verified zero-risk to every OTHER language's existing
// fixtures/goldens: no `__tests__` directory exists anywhere in this repo's tree today (a directory this
// convention did not previously recognize cannot have been counted as test code by any committed fixture
// or pinned gate), confirmed by a repo-wide `find -type d -name __tests__` returning nothing before this
// change landed. jest's OTHER default pattern half — a bare `test.js`/`spec.js` filename with no leading
// dot or underscore (`?(*.)+(spec|test).[tj]s?(x)`) — is a narrower, separate gap this fix does not close.
// The FILENAME half of isTestPath, factored out so isTestTreeHelperPath below asks the same question without a second
// copy of the heuristics: test_*.*, the shell test-*.sh / *-test.sh allowlist, the dotted Angular/Nest suffixes, and
// *_test.* / *.test.* / *_spec.* / *.spec.*.
inline bool isTestFileName( std::string_view fn ) noexcept
{
    if( fn.rfind( "test_", 0 ) == 0 )
    {
        return true; // test_*.*
    }
    // Hyphen forms are an allowlist (a false match hides real source from every verb): shell/batch test scripts, and the
    // dotted Angular/Nest suffixes. attest-spec.ts, pod-spec.ts, ab-test.ts, self-test.c, test-and-set.c stay source.
    const auto fnEnds = [ & ]( std::string_view e ) { return endsWithLowerAscii( fn, e ); };
    if( ( fnEnds( ".sh" ) || fnEnds( ".bash" ) || fnEnds( ".zsh" ) || fnEnds( ".ps1" ) || fnEnds( ".bat" ) )
        && ( fn.rfind( "test-", 0 ) == 0 || fn.find( "-test." ) != std::string_view::npos ) )
    {
        return true; // test-*.sh, *-test.sh
    }
    if( fn.find( ".e2e-spec." ) != std::string_view::npos || fn.find( ".perf-spec." ) != std::string_view::npos )
    {
        return true; // *.e2e-spec.ts, *.perf-spec.ts
    }
    for( std::string_view m : { std::string_view( "_test." ), std::string_view( ".test." ),
                                std::string_view( "_spec." ), std::string_view( ".spec." ) } )
    {
        if( fn.find( m ) != std::string_view::npos )
        {
            return true;
        }
    }
    return false;
}

// The test DIRECTORY names every language shares: test/, tests/, Tests/ (SwiftPM's, Symfony's and Cython's spelling of the
// same tree) and jest's __tests__/. isTestTreeHelperPath asks the same question, so the list lives once.
inline bool hasTestDirSegment( std::string_view p ) noexcept
{
    static constexpr std::string_view kTestDirs[] = { "test/", "tests/", "Tests/", "__tests__/" };
    return std::ranges::any_of( kTestDirs, [ & ]( std::string_view seg ) { return hasDirSegment( p, seg ); } );
}

// ── S3 (audit lang-apple): the Apple test-target conventions, for Swift and Objective-C sources only ─────────────
// XCTest finds tests by class, so the project layout is the only path evidence: SwiftPM puts a target's tests in
// Tests/<Target>Tests/, Xcode in <App>Tests/ and <App>UITests/, and the files are named <Subject>Tests.swift (ObjC
// <Subject>Tests.m / .mm). Scoped to .swift/.m/.mm because a `FooTests/` folder or a `FooTests.java` / `FooTest.cs` name
// is another toolchain's question (Java's isTestTreeHelperPath row reads *Test names only inside a test tree). True when:
//   - a directory component ends in `Tests` (CoreTests/, ShopUITests/, JSONTests/; not Contests/, TestsSupportKit/), or
//   - the file stem ends in `Tests` after at least one character (CartTests.swift),
// and, in both cases, no `Sources/` or `Source/` component comes first. Those are SwiftPM's production roots
// (`swift package init` writes Sources/ and Tests/), so `Sources/ABTests/Experiment.swift` or `Sources/App/ABTests.swift`
// is a shipped module, while `AppTests/Sources/Login.swift` (a test target with its own Sources/ folder) still reads as test.
// PRECISION FIRST, as for L8 (ingest_names.h): a production file read as a test vanishes from --ignore-tests and drops out
// of the --affected walk, which is worse than a missed test. So the singular `*Test` stem is NOT a rule: health, speed-test
// and diagnostics apps name model types BloodTest / SpeedTest / NetworkTest, and MATLAB functions share the .m extension
// (grubbsTest.m). What is left for MATLAB: a `*Tests.m` file or a `*Tests/` folder reads as test, which MATLAB's own
// runtests naming also uses for tests; the path alone cannot tell the two languages apart.
// Gate: test/swifttestpathcheck.sh.
inline bool isAppleTestTargetPath( std::string_view p ) noexcept
{
    const std::size_t      sl = p.rfind( '/' );
    const std::string_view fn = ( sl == std::string_view::npos ) ? p : p.substr( sl + 1 );
    const std::size_t      dot = fn.rfind( '.' );
    if( dot == std::string_view::npos || !( endsWithLowerAscii( fn, ".swift" ) || endsWithLowerAscii( fn, ".m" ) || endsWithLowerAscii( fn, ".mm" ) ) )
    {
        return false;
    }
    const std::string_view dir = ( sl == std::string_view::npos ) ? std::string_view{} : p.substr( 0, sl + 1 );
    const std::size_t      productionRoot = std::min( dirSegmentAt( dir, "Sources/" ), dirSegmentAt( dir, "Source/" ) );
    // every "Tests/" inside the directory part ends a component, so the first find is the first component ending in Tests
    const std::size_t testsFolder = dir.find( "Tests/" );
    if( testsFolder != std::string_view::npos && testsFolder < productionRoot )
    {
        return true;
    }
    const std::string_view stem = fn.substr( 0, dot );
    return productionRoot == std::string_view::npos && stem.size() > 5 && stem.ends_with( "Tests" );
}

inline bool isTestPath( std::string_view p ) noexcept
{
    if( hasTestDirSegment( p ) || isAppleTestTargetPath( p ) )
    {
        return true;
    }
    const std::size_t sl = p.rfind( '/' );
    return isTestFileName( ( sl == std::string_view::npos ) ? p : p.substr( sl + 1 ) );
}

// ── E9 (r1204): a HELPER inside a test tree — test-path by DIRECTORY, source by its language's own rule ──────────
// isTestPath reads every file under test/ or tests/ as a test. For a language whose toolchain discovers tests by FILE
// NAME, that is wrong for the helpers those trees hold: `go test` compiles only *_test.go, so kubernetes'
// test/e2e/framework/cgroups/cgroups.go is ordinary package code with its own cgroups_test.go beside it. Read as a
// test, a changed helper was listed to run and never walked, so `--affected=…/cgroups.go` answered
// seed_test_files="7" reached="0" and never named cgroups_test.go (expts SWEEP_C E9, sha 6bfa7f0074).
//
// True when `p` is a test path ONLY because of a test directory, its filename is not a test by the generic rule
// (isTestFileName), and its extension belongs to a language whose test discovery is name-based:
//   Go          *_test.go only (the go tool's rule; no directory convention exists)
//   Python      unittest's default pattern test*.py (test_x.py, tests.py) or pytest's *_test.py; conftest.py,
//               models.py, __init__.py under tests/ are helpers
//   Java/Kotlin/Scala/Groovy  Surefire/Failsafe defaults: Test*, *Test, *Tests, *TestCase, IT*, *IT, *ITCase; Spock *Spec
//   Ruby        *_test.rb, test_*.rb (minitest), *_spec.rb (RSpec)
//   JS/TS       *.test.* / *.spec.* (jest's name half); a file under __tests__/ stays a test (jest's directory half)
// A language whose test tree IS its convention (C/C++, ObjC, Bash, Rust's tests/NAME.rs crates, C#'s attribute-discovered
// projects) has no such file: its test-tree files stay tests, exactly as before. Callers keep the file a test (it is
// still listed) and ADD it as a walk seed, so the classification can only add rows, never hide one.
inline bool isTestTreeHelperPath( std::string_view p ) noexcept
{
    if( hasDirSegment( p, "__tests__/" ) || !hasTestDirSegment( p ) )
    {
        return false;
    }
    const std::size_t      sl = p.rfind( '/' );
    const std::string_view fn = ( sl == std::string_view::npos ) ? p : p.substr( sl + 1 );
    if( isTestFileName( fn ) )
    {
        return false;
    }
    const std::size_t dot = fn.rfind( '.' );
    if( dot == std::string_view::npos || dot == 0 )
    {
        return false;
    }
    const std::string_view stem = fn.substr( 0, dot );
    const auto             extIs = [ & ]( std::initializer_list<std::string_view> es )
    {
        return std::ranges::any_of( es, [ & ]( std::string_view e ) { return endsWithLowerAscii( fn.substr( dot ), e ); } );
    };
    const auto startsWith = [ & ]( std::string_view k ) { return stem.rfind( k, 0 ) == 0; };
    const auto endsWith   = [ & ]( std::string_view k ) { return stem.size() >= k.size() && stem.substr( stem.size() - k.size() ) == k; };
    if( extIs( { ".go" } ) )
    {
        return true;   // isTestFileName already said it is not *_test.go
    }
    if( extIs( { ".py" } ) )
    {
        return !startsWith( "test" );   // unittest's test*.py; pytest's *_test.py is isTestFileName's
    }
    if( extIs( { ".java", ".kt", ".scala", ".groovy" } ) )
    {
        return !( startsWith( "Test" ) || startsWith( "IT" ) || endsWith( "Test" ) || endsWith( "Tests" ) || endsWith( "TestCase" )
                  || endsWith( "IT" ) || endsWith( "ITCase" ) || endsWith( "Spec" ) );
    }
    if( extIs( { ".js", ".jsx", ".mjs", ".cjs", ".ts", ".tsx", ".mts", ".cts" } ) )
    {
        return stem != "test" && stem != "spec";   // jest's bare half, ?(*.)+(spec|test).[tj]s?(x): tests/test.js is a test
    }
    return extIs( { ".rb" } );   // names already ruled by isTestFileName
}

// ── L8: the WHOLE test partition — path OR in-file convention ────────────────────────────────────────────
// isTestPath above is a FILE question and cannot see the four mainstream conventions that put test code
// inside a production source file (Rust's own `#[cfg(test)] mod tests`, Python `class Test*` / module-level
// `def test_*`, a JS/TS helper inside `describe(`/`it(`/`test(`, a C# `[Fact]`/`[Test]`/`[TestMethod]`
// member). Measured on astral-sh/ruff: `--ignore-tests` dropped 15,811 path-classified symbols and left the
// top-5 of the map untouched, because every one of them was a `#[cfg(test)]` helper inside `src/`.
//
// ingest.cpp fills the syntactic half into Symbol::testScope at extraction. THIS predicate is the only
// place the two halves meet, and every SYMBOL-keyed consumer of "is this a test?" must ask it rather than
// re-deriving either half — the second copy is what would drift, exactly as hasDirSegment was factored out
// above for the same reason.
//
// Deliberately NOT rerouted through this predicate: the FILE-keyed verbs (--affected / --situ /
// --test-gate / --pr-context / --exercises) which answer "which test FILES should I run?". An in-file test
// gives an agent no separate file to run, and naming a `src/` file as a test to run would be a wrong
// answer, not a better one. Those keep asking isTestPath, and test/testscopecheck.sh arm 10b pins it.
inline bool isTestSymbol( const IngestResult& ing, std::size_t symbolIndex ) noexcept
{
    if( symbolIndex >= ing.symbols.size() )
    {
        return false;
    }
    const Symbol& s = ing.symbols[symbolIndex];
    if( s.testScope != 0 )
    {
        return true;
    }
    return s.fileId < ing.files.size() && isTestPath( rootRelPath( ing, s.fileId ) );
}

// ── §P11 first-screen ORDERING tiers ─────────────────────────────────────────────────────────────────────
// Several LISTING verbs serialized their rows in plain path-alphabetical order, which on a doc-heavy repo is
// a systematic bias against code: `AGENTS.md` and other long-named docs sort above `src/`, and a fixed row cap then cuts
// the deepest paths — usually the code — first (`--grep=DISCLOSE` showed 34 src + 66 doc rows and
// not one `test/` or `third_party/` row, the macro's own definition site included).
//
// This is a pure ORDERING key and nothing else: no row is dropped, no attribute is added or changed, and
// within one tier the pre-existing order (path-alphabetical, or rank) is preserved exactly. A reader who
// wants the old shape still gets every row, just later.
enum class PathTier : std::uint8_t { Source = 0, TestOrBench = 1, Doc = 2 };

// Extension decides DOC first (a `.md` under `test/` is prose, not a test), then the directory convention
// decides TEST/BENCH, and everything left is source. The question here is the READER's — is this file
// prose? — so it asks docparse::isProseExtension, which answers for the unindexed prose (`.txt`, `.tsv`)
// as well as for everything the index carries. This used to spell its own `.md`/`.markdown`/`.rst`/`.txt`
// list beside the extractor test; four other headers spelled four different ones (see docparse.h's
// vocabulary note), which is how `.adoc` and `.org` ended up prose to nobody.
inline PathTier pathTierOf( std::string_view p ) noexcept
{
    if( docparse::isProseExtension( docparse::lowerExtOf( p ) ) )
    {
        return PathTier::Doc;
    }

    if( isTestPath( p ) )
    {
        return PathTier::TestOrBench;
    }
    for( std::string_view seg : { std::string_view( "bench/" ),   std::string_view( "benches/" ),
                                  std::string_view( "fixture/" ), std::string_view( "fixtures/" ),
                                  std::string_view( "testdata/" ) } )
    {
        if( hasDirSegment( p, seg ) )
        {
            return PathTier::TestOrBench;
        }
    }

    return PathTier::Source;
}

// The TEST CLASS: a definition in the test partition (isTestSymbol: a test path or an in-file test scope) or in a
// fixture/bench/testdata directory (pathTierOf). --path's test twin, --defs class="test", the --for M1 narrowing and
// --connect's source joint (graph.h connectSourceJoint) all ask this one rule.
inline bool pathDefInTests( const IngestResult& ing, NodeId n ) noexcept
{
    return isTestSymbol( ing, n ) || pathTierOf( rootRelPath( ing, ing.symbols[n].fileId ) ) == PathTier::TestOrBench;
}

// ── LB-G (r10 GitNexus round) — the ORDERING key, in ONE place for every verb that sorts rows by it ──────
// --grep has ordered SOURCE > TEST/BENCH > DOC since the span-tier round; --callers/--callees/--uses joined
// it in the r10 fix round. Three verbs sorting by "tier then path" is three chances to spell the key
// differently, which is the echo-site drift class this tree keeps re-finding, so the key is stated once.
//
// The index is materialized ONCE PER DISTINCT FILE the row list actually touches, never inside a
// comparator: pathTierOf() lowercases an extension into a fresh std::string, so an O(n log n) comparator
// that called it would allocate millions of times on a large --grep. search.h derives the same fact the
// same way for the same reason; this is that reasoning hoisted rather than a second copy of it.
// 0xFF = not computed (PathTier has three values, so the sentinel can never collide with a real tier).
template<class RowRange, class FileIdOf>
inline std::vector<std::uint8_t> pathTierIndexOver( const IngestResult& ing, const RowRange& rows, FileIdOf fileIdOf )
{
    std::vector<std::uint8_t> tierOfFile( ing.files.size(), 0xFFu );
    for( const auto& row : rows )
    {
        const std::uint32_t f = fileIdOf( row );
        if( f < tierOfFile.size() && tierOfFile[f] == 0xFFu )
        {
            tierOfFile[f] = std::uint8_t( pathTierOf( rootRelPath( ing, f ) ) );
        }
    }
    return tierOfFile;
}

// Three-way compare on the (tier, path) key of two FILES. 0 means "the same file" — the row-level tiebreak
// (line, name, role …) is the caller's, because it differs per verb; everything above it does not.
// Three-way rather than a `less` predicate so a caller spends ONE branch on the file key instead of the two
// nested ones each open-coded copy needed.
inline int compareTierThenPath( const IngestResult& ing, const std::vector<std::uint8_t>& tierOfFile,
                                std::uint32_t a, std::uint32_t b ) noexcept
{
    if( a == b )
    {
        return 0;
    }
    if( tierOfFile[a] != tierOfFile[b] )
    {
        return tierOfFile[a] < tierOfFile[b] ? -1 : 1;
    }
    return ing.files[a] < ing.files[b] ? -1 : 1;
}

// ── cut-fix C (2026-09-23): RANK BEFORE THE CAP — the navigation lists' ONE row order ─────────────────────
// --callers/--callees (and their MCP twins, find_symbol's calledBy array included), --uses (CLI, MCP and the
// member-field arm) and --impact's import tier sorted their rows by the key above — tier, then path, then line —
// and then cut at a default cap, so the cut dropped whatever sorted LAST: on a 342-caller answer the 40 survivors
// were the alphabetically-first files. docs/METHODOLOGY.md §9: the ceiling bounds the tail, never the head.
//
// The order is now tier first (LB-G's decision, unchanged: source before test/bench before docs), then
// `weightOf` DESCENDING, then the caller's own documented key (path, line, …) as the tie-break. It is the ONE
// total order the cap, the emitted rows and offset=/limit= paging all read, so:
//   * a cap keeps the heaviest rows and drops the lightest;
//   * page[0:k] + page[k:2k] == page[0:2k] (test/pagingsweepcheck.sh arm C): the pages ARE slices of the order,
//     which a select-then-re-sort-by-path page could not keep;
//   * the most relevant rows come first, which is the reading the owner asked the answer to lead with;
//   * the key is integer-exact (a uint32 weight; the incoming order is the caller's deterministic sort, and the
//     sort is stable), so there are no float ties and the result is byte-identical across runs.
// Rows whose weights tie keep the documented order, so a list of equal weights is byte-identical to before.
// `rows` must arrive in the documented order; it leaves as a permutation of itself (no row dropped or added).
template<class Row, class FileIdOf, class WeightOf>
inline void rankBeforeCap( const IngestResult& ing, std::vector<Row>& rows, FileIdOf fileIdOf, WeightOf weightOf )
{
    const std::size_t n = rows.size();
    EXPECTS( n <= std::size_t( UINT32_MAX ), "positions are carried as uint32 — a row list is bounded by the symbol/reference/file tables" );
    if( n < 2 )
    {
        return;
    }
    const std::vector<std::uint8_t> tierOfFile = pathTierIndexOver( ing, rows, fileIdOf );
    struct Key { std::uint8_t tier; std::uint32_t weight; std::uint32_t pos; };
    std::vector<Key>           key( n );
    std::vector<std::uint32_t> order( n );
    for( std::size_t i = 0; i < n; ++i )
    {
        const std::uint32_t f = fileIdOf( rows[i] );
        key[i]   = { f < tierOfFile.size() ? tierOfFile[f] : std::uint8_t( 0xFFu ), std::uint32_t( weightOf( rows[i] ) ), std::uint32_t( i ) };
        order[i] = std::uint32_t( i );
    }
    std::sort( order.begin(), order.end(), [ & ]( std::uint32_t a, std::uint32_t b )
    {
        const Key& ka = key[a];
        const Key& kb = key[b];
        if( ka.tier != kb.tier ) { return ka.tier < kb.tier; }
        if( ka.weight != kb.weight ) { return ka.weight > kb.weight; }
        return ka.pos < kb.pos;   // the incoming (documented) position: unique, so this is a TOTAL order
    } );
    std::vector<Row> ranked;
    ranked.reserve( n );
    for( const std::uint32_t i : order ) { ranked.push_back( std::move( rows[i] ) ); }
    ENSURES( ranked.size() == n, "a permutation: no row dropped, none repeated" );
    rows = std::move( ranked );
}

// ── §P4 de-prioritization tier (SCORING, not ordering) ───────────────────────────────────────────────────
// The retrieval lenses treated test fixtures and presentation decks as first-class source: a fixture stub
// outranked the real algorithm on the plan's cited example, and a deck-build local got bodied as a top hit.
// The decided fix (§P4) is NOT exclusion — those files stay indexed, findable by name, and anchorable by
// mention — but a path-keyed (0,1] down-weight folded into the scoring loop, generalizing the precedent
// src/exemplar.h INVARIANT 2 set (fixtures lose to real code — a sort key there, a down-weight here).
// Path-based, never language-based, so the tiers transfer unchanged to a C++ tree.
//
// ONE TABLE, ALL CONSUMERS: the classifier is pathTierOf (the §P11 ordering tiers above) plus the §P4 path
// families that are neither test nor source — decks, generated captures, and (2026-08-22) the vendored and
// machine-authored asset trees below. Extend THIS table; do not grow a second component list elsewhere
// (bench/recalleval's pollution predicate mirrors it). The extension carries the SAME 0.35 factor rather
// than a second constant: it is the same claim about the same kind of file, and a second knob would be a
// second calibration nobody re-derived. It is registered and band-judged in docs/EVALS.md, on an external
// slice, because THIS tree contains none of the new families — a gate here would be green while inert.
// The factor 0.35 is calibrated against bench/recalleval (2026-07-28), measured at 0.5 / 0.35 / 0.2:
// 0.5 left pollution@5 at 0.6% (one residual slot); 0.35 and 0.2 both reached 0.0% with byte-identical
// recall/MRR — so 0.35 is the GENTLEST factor that empties the measured pollution, keeping down-weighted
// files as close to the surface as the goal allows. DOC paths stay at 1.0 — the Section ×0.30 down-weight
// in lexical.h already covers prose, and the --recall docs lane is §P2b's, untouched here.
//
// NOTE ON THESE COMMENTS: deliberately no verbatim eval-query vocabulary in the per-function lines below —
// a doc comment quoting a benchmark phrase becomes a match for it (observed when this block first quoted
// the plan and promptly ranked itself #1 for the quoted words). Blank lines detach this banner from the
// functions (docCommentStart stops at a non-comment line).

// ONE declarative table of directory components that are shipped-but-not-authored: nobody edits them to
// change behaviour, so a task bundle that spends a slot on one has spent it on nothing. The first two rows
// are this repo's own decks and recorded captures; the rest are the cross-ecosystem asset trees a retrieval
// slice on outside repositories measured taking top slots on tasks that had nothing to do with them.
// A component must be whole (hasDirSegment) — `staticfiles/` is ordinary source and must not match.
//
// DELIBERATELY ABSENT: vendor/, node_modules/, dist/. The crawl already PRUNES those subtrees whole
// (ingest.h kCrawlSkipDirs), so a ranking tier for them would be a table row nothing can ever reach —
// dead weight that reads like coverage. The same check removed a *.min.js filename rule from this file:
// ingest_crawl.h isDenylistedName drops those before they are ever a symbol.
//
// ".yarn/releases/" (2026-08-29, SWE-Explore loss bucket 4) is the one exception to "the crawl already
// prunes it": Yarn Berry repos commit the package-manager's own executable release bundle
// (`.yarn/releases/yarn-3.1.0.cjs`) into version control, and nothing in kCrawlSkipDirs names `.yarn`, so
// it is crawled, parsed, and — measured on babel — ranked top-8 for ordinary task queries while being the
// only source of 90s+ `--expand` timeouts in that corpus. It is added here rather than to kCrawlSkipDirs
// on purpose: a hard prune would make the bundle unreachable even by an explicit `--expand`, and the
// §P4 contract is de-prioritize, never hide. A SOFT-max floor (see kVendoredBundleLineBytes below)
// generalizes the same claim to bundles that don't live under this exact path.
inline constexpr std::string_view kDemoOrGeneratedDirs[] = { "present/", "docs/captures/", "static/", "locale/", "min/",
                                                              ".yarn/releases/" };

// Yarn Plug'n'Play's own generated resolution manifest/loader — an exact, unambiguous basename (not a
// directory component: both files conventionally sit at a workspace ROOT, so hasDirSegment's "whole leading
// component" test cannot see them), regenerated by `yarn install` and never hand-edited. Same
// generated-not-authored fact isNumberedMigrationFileName below already carries for a numbered migration,
// keyed by basename instead of a digit run because that is the whole of what identifies this file.
inline bool isYarnPnpFileName( std::string_view fileName ) noexcept
{
    return fileName == ".pnp.cjs" || fileName == ".pnp.loader.mjs";
}

// 0001_initial.py — a numbered migration is machine-authored and append-only. The number is what makes it
// one: an UNnumbered file in the same directory (migrations/__init__.py) is ordinary source and stays so.
inline bool isNumberedMigrationFileName( std::string_view fileName ) noexcept
{
    std::size_t digitCount = 0;
    while( digitCount < fileName.size() && fileName[digitCount] >= '0' && fileName[digitCount] <= '9' )
    {
        ++digitCount;
    }
    return digitCount >= 2 && digitCount < fileName.size() && fileName[digitCount] == '_';
}

// tier check: deck / generated-capture / vendored-asset directories (neither test nor source; checked before
// pathTierOf because captures carry a doc extension and decks a source one). Same table-loop shape as
// pathTierOf, then the one FILENAME family a directory component alone cannot see.
inline bool isDemoOrGeneratedPath( std::string_view p ) noexcept
{
    for( std::string_view seg : kDemoOrGeneratedDirs )
    {
        if( hasDirSegment( p, seg ) )
        {
            return true;
        }
    }
    const std::size_t      slashPos = p.rfind( '/' );
    const std::string_view fileName = ( slashPos == std::string_view::npos ) ? p : p.substr( slashPos + 1 );
    return isYarnPnpFileName( fileName ) || ( hasDirSegment( p, "migrations/" ) && isNumberedMigrationFileName( fileName ) );
}

// A CI, tool or vendored copy: under a dot directory (.github, .circleci, .yarn), a vendoring directory, or the demo/generated tier. Such
// a file can define the subject's symbol, even first in path order (a bundled .github action defined Angular's UrlSerializer), and it
// is never what the subject means. The --for subject anchor (subjectanchor.h sourceClassDef) and the --callers two-copy bind
// (forgraphverb.h definitionIsCopy) read this one rule; it moved here from subjectanchor.h so both can.
inline bool isToolOrVendoredPath( std::string_view p ) noexcept
{
    if( isDemoOrGeneratedPath( p ) )
    {
        return true;
    }
    for( std::size_t start = 0, slash = p.find( '/' ); slash != std::string_view::npos; start = slash + 1, slash = p.find( '/', start ) )
    {
        const std::string_view dir = p.substr( start, slash - start );
        const bool             vendoring = dir == "vendor" || dir == "third_party" || dir == "node_modules" || dir == "bower_components";
        if( vendoring || ( dir.size() > 1 && dir.front() == '.' && dir != ".." ) )
        {
            return true;
        }
    }
    return false;
}

inline constexpr float kRankTierTestMul = 0.35f;
inline constexpr float kRankTierDemoMul = 0.35f;

// ROOT-LEVEL VENDORED tier (sprint073 r3). A C/C++ tree commonly carries its third-party libraries as source under one
// conventional directory at its ROOT; the crawl prunes only vendor/ and third_party/ (ingest.h kCrawlSkipDirs), so these
// are indexed, and a single-file library recites a whole subsystem's vocabulary in short rows that out-score the project's
// own code. Measured on an outside C++ commit benchmark: one vendored header sat in the --for top 10 for 52 of 120 tasks.
// The same calibrated 0.35 as the demo/generated family: down-weighted, never dropped; a file whose stem the task names keeps
// 1.0 (taskNamesFileStem, below), and the mention anchor (which runs after the tier) still lifts a vendored path or
// identifier the task names. ROOT-LEVEL ONLY: the first path component, so
// a package's own `external/` module (`pkg/external/`) is untouched. vendor/ and third_party/ are absent because the crawl
// prunes them (a row nothing can reach — the same rule kDemoOrGeneratedDirs states). Whole component, ASCII case-insensitive.
// RIPWIRE_NO_VENDOR_TIER=1 turns it off (byte-identical to the pre-tier answer).
inline constexpr std::string_view kRootVendoredDirs[] = { "extlibs", "external", "extern", "3rdparty", "thirdparty", "deps" };

// Is the root-relative path's FIRST component one of kRootVendoredDirs (and the tier on)? A root file is never one. The
// switch is read only for a path that matched, so a tree with no such directory never asks the environment.
inline bool isRootVendoredPath( std::string_view p ) noexcept
{
    const std::size_t slash = p.find( '/' );
    if( slash == std::string_view::npos )
    {
        return false;
    }
    const std::string_view first = p.substr( 0, slash );
    return std::ranges::any_of( kRootVendoredDirs, [ first ]( std::string_view d ) { return first.size() == d.size() && endsWithLowerAscii( first, d ); } )
        && std::getenv( "RIPWIRE_NO_VENDOR_TIER" ) == nullptr;
}

// whether a path is in one of the two down-weighted tier families (demo/generated, test/bench) — read as a bool so no
// caller compares the float factor to 1.0. NOT the root-vendored tier, which rankTierMultiplierOf also prices: this
// predicate's readers refuse a task-NAMED identifier's lift into the file (mention.h rule (b)), and a library function the
// task names is what the task means
inline bool isRankTierDownPath( std::string_view p ) noexcept
{
    return isDemoOrGeneratedPath( p ) || pathTierOf( p ) == PathTier::TestOrBench;
}

// tier factor for one path — 1.0 for anything not in the two down-weighted families or the root-vendored tier
inline float rankTierMultiplierOf( std::string_view p ) noexcept
{
    if( isRankTierDownPath( p ) )
    {
        return isDemoOrGeneratedPath( p ) ? kRankTierDemoMul : kRankTierTestMul;
    }
    return isRootVendoredPath( p ) ? kRankTierDemoMul : 1.0f;
}

// DECLARATION-TWIN tier (lane hrr, train 31; peer-scout P2 as corrected by mine-gortex-codanna §1(d)). A declaration file
// restates, as types, an API whose code lives in an implementation file of the same package: on a "how does X work" question
// its rows match the same words and crowd the code out (fastify: 7 of the 8 head rows of a request-handling question were
// .d.ts files under types/). Multiplicative and gentle — the declaration stays a ranked answer, one tier below its code — and GUARDED: it
// applies only when the declaration's PACKAGE has an implementation of its language family, so a types-only package (a .d.ts
// with no JS behind it, a .pyi that is a compiled core's whole Python surface) keeps 1.0. The package is the nearest
// enclosing directory holding one of the row's manifests, else the indexed root. min() with the other tiers (one claim per file).
// The language part is DATA (this table); the rule is common. Pure re-export barrels (an index.ts of `export … from`, an
// __init__.py of imports) get no row: a file that defines nothing has no definition row for a tier to reach — the same reason
// kDemoOrGeneratedDirs omits vendor/ (dead weight that reads like coverage).
struct DeclarationTwinRow
{
    std::span<const std::string_view> declSuffixes;     // the declaration files
    std::span<const std::string_view> implSuffixes;     // the implementation files (a declaration suffix never counts as one)
    std::span<const std::string_view> manifests;        // basenames that root a package
    std::span<const std::string_view> notImplBaseNames; // an implementation-suffixed file that is not evidence of code (a package marker)
    std::span<const std::string_view> declTestSuffixes; // a type test (tsd's index.test-d.ts): restates the declarations, is not code
};
inline constexpr std::string_view kTsDeclSuffixes[]    = { ".d.ts", ".d.mts", ".d.cts" };
inline constexpr std::string_view kTsImplSuffixes[]    = { ".js", ".mjs", ".cjs", ".jsx", ".ts", ".mts", ".cts", ".tsx" };
inline constexpr std::string_view kTsManifests[]       = { "package.json" };
inline constexpr std::string_view kTsDeclTestSuffixes[] = { ".test-d.ts", ".test-d.mts", ".test-d.cts", ".test-d.tsx" };
inline constexpr std::string_view kPyDeclSuffixes[]    = { ".pyi" };
inline constexpr std::string_view kPyImplSuffixes[]    = { ".py" };
inline constexpr std::string_view kPyManifests[]       = { "pyproject.toml", "setup.py", "setup.cfg" };
inline constexpr std::string_view kPyNotImplBaseNames[] = { "__init__.py" };
inline constexpr DeclarationTwinRow kDeclarationTwinRows[] = {
    { kTsDeclSuffixes, kTsImplSuffixes, kTsManifests, {}, kTsDeclTestSuffixes },
    { kPyDeclSuffixes, kPyImplSuffixes, kPyManifests, kPyNotImplBaseNames, {} },
};
inline constexpr float kRankTierDeclTwinMul = 0.7f;   // gortex's declaration tier (0.7), here a multiplier: one tier, not a demotion


// Per FILE: kRankTierDeclTwinMul for a declaration file whose package holds an implementation file of its row, else 1.0.
inline std::vector<float> declarationTwinFileMultipliers( const IngestResult& ing )
{
    // a path's directory ("" at the root) and file name; whether it ends with one of a row's suffixes
    const auto dirOf = []( std::string_view p ) noexcept { const std::size_t k = p.rfind( '/' ); return k == std::string_view::npos ? std::string_view() : p.substr( 0, k ); };
    const auto baseOf = [ & ]( std::string_view p ) noexcept { const std::string_view d = dirOf( p ); return d.empty() ? p : p.substr( d.size() + 1 ); };
    const auto endsWithAny = []( std::string_view p, std::span<const std::string_view> xs ) noexcept
    { return std::ranges::any_of( xs, [ & ]( std::string_view x ) { return p.ends_with( x ); } ); };
    // the package directory of `p`: the longest manifest directory (sorted `manifestDirs`) that encloses it, else "" (the root)
    const auto packageDirOf = [ & ]( std::string_view p, const std::vector<std::string_view>& manifestDirs ) noexcept
    {
        for( std::string_view d = dirOf( p ); !d.empty(); d = dirOf( d ) )
        {
            if( rw::sortutil::binarySearch( manifestDirs.begin(), manifestDirs.end(), d, sortutil::svLess ) )
            {
                return d;
            }
        }
        return std::string_view();
    };
    std::vector<float> mul( ing.files.size(), 1.f );
    for( const DeclarationTwinRow& row : kDeclarationTwinRows )
    {
        std::vector<std::string_view> manifestDirs, implPackages;
        std::vector<std::uint32_t>    decls;
        for( std::uint32_t f = 0; f < ing.files.size(); ++f )
        {
            const std::string_view p    = rootRelPath( ing, f );
            const std::string_view base = baseOf( p );
            if( std::ranges::find( row.manifests, base ) != row.manifests.end() )
            {
                manifestDirs.push_back( dirOf( p ) );
            }
            if( endsWithAny( p, row.declSuffixes ) )
            {
                decls.push_back( f );
            }
        }
        if( decls.empty() )
        {
            continue;   // no declaration file of this row: nothing to tier (and no second pass)
        }
        std::sort( manifestDirs.begin(), manifestDirs.end(), sortutil::svLess );
        for( std::uint32_t f = 0; f < ing.files.size(); ++f )
        {
            const std::string_view p    = rootRelPath( ing, f );
            const std::string_view base = baseOf( p );
            // IMPLEMENTATION EVIDENCE: an implementation suffix, and none of — a declaration or type-test suffix, a package marker,
            // the row's own manifest (setup.py is .py), or a path tier (tests/, demo, generated: code, but not the package's)
            if( endsWithAny( p, row.implSuffixes ) && !endsWithAny( p, row.declSuffixes ) && !endsWithAny( p, row.declTestSuffixes )
                && std::ranges::find( row.notImplBaseNames, base ) == row.notImplBaseNames.end()
                && std::ranges::find( row.manifests, base ) == row.manifests.end() && !isRankTierDownPath( p ) )
            {
                implPackages.push_back( packageDirOf( p, manifestDirs ) );
            }
        }
        std::sort( implPackages.begin(), implPackages.end(), sortutil::svLess );
        for( const std::uint32_t f : decls )
        {
            if( rw::sortutil::binarySearch( implPackages.begin(), implPackages.end(), packageDirOf( rootRelPath( ing, f ), manifestDirs ), sortutil::svLess ) )
            {
                mul[f] = std::min( mul[f], kRankTierDeclTwinMul );
            }
        }
    }
    return mul;
}

// EVIDENCE tier (2026-08-29, SWE-Explore loss bucket 4, the general class the path table above cannot
// enumerate): a minified/bundled single-file artifact packs a whole definition onto one or a handful of
// physical lines, so its bytes-per-line ratio is an order of magnitude past anything a human writes —
// true whether the file sits under `.yarn/releases/`, a `dist/` a repo kept out of the crawl denylist, or
// anywhere else. 2000 mirrors the "this line is generated, not authored" threshold renamemine.h's
// kMaxLineLen already uses for the SAME underlying claim in an unrelated lens (rename mining reads
// git-diff text; this reads a parsed Symbol's byte span) — independently re-derived rather than shared
// because coupling the two would tie ranking's cadence to rename-mining's.
//
// Computed from fields ingest ALREADY fills for every def (sigStartByte/endByte/loc) — no second file
// read, no new ingest plumbing, no cache-format change, and it runs once over every symbol here rather
// than once per file, so cost is O(symbols), not O(files × symbols).
inline constexpr std::uint32_t kVendoredBundleLineBytes = 2000;

// ── the SHAPE-CONDITIONAL document tier (the path half; queryshape.h is the query half) ─────────────────
// The tiers above are query-INDEPENDENT: a fixture is a fixture whatever was asked. This one is not. It
// fires only when the query itself says the answer cannot be prose — a pasted stack trace, sanitizer
// report or compiler diagnostic, or a pasted issue-template form. The mechanism is deliberately the tier
// multiplier and NOT a scoring change, a length floor, or a re-rank: the same shrink-only factor, folded
// into the same loop, with the same MaxScore-bound argument, and the same "de-prioritized is not absent"
// contract — those files stay indexed, still score, still surface when nothing else matches, and the
// query-mention anchor (which runs AFTER this) still lifts a document the query literally names.
//
// REPOSITORY META-PROSE takes the factor TWICE. A repository's documents ABOUT ITSELF — its issue and
// pull-request templates, its contributing / conduct / security / support policies, its changelog — are
// written in exactly the vocabulary a pasted bug report carries, and no failure ever lives in one. Twice
// the SAME factor, not a second constant: nothing new was calibrated here, the file is simply disqualified
// on two independent counts. Extend the stem table below rather than starting a third component list.
//
// The disclosure is not optional and not paraphrased — shapeDemotionNote() below is the one spelling, it
// rides in route= verbatim, and the callers gate the whole mechanism on the routed path precisely because
// route= is the only place it can be said.
inline constexpr int   kShapeDocMulPct = 35;                             // the calibrated tier factor, as a percent
inline constexpr float kShapeDocMul    = float( kShapeDocMulPct ) / 100.f;
static_assert( kShapeDocMul == kRankTierDemoMul,
               "the shape demotion REUSES the calibrated tier factor — it must never introduce a second one" );
static_assert( kShapeDocMulPct >= 10 && kShapeDocMulPct <= 99,
               "shapeFactorText() below prints exactly two decimals" );

// Basename stems, extension stripped and lowercased. `.github/` and `.gitlab/` are covered by the
// directory rule instead, so a template that keeps its upstream name is caught either way.
inline constexpr std::string_view kRepoMetaDocStems[] = {
    "contributing", "code_of_conduct", "code-of-conduct", "changelog", "changes", "history",
    "security", "support", "governance", "maintainers", "codeowners", "issue_template",
    "pull_request_template", "bug_report", "feature_request" };

// Only ever NARROWS the document tier: a source file is never repository meta-prose, whatever it is called.
inline bool isRepoMetaDocPath( std::string_view p ) noexcept
{
    if( pathTierOf( p ) != PathTier::Doc )
    {
        return false;
    }
    for( std::string_view seg : { std::string_view( ".github/" ), std::string_view( ".gitlab/" ) } )
    {
        if( hasDirSegment( p, seg ) )
        {
            return true;
        }
    }

    const std::size_t      slashPos = p.rfind( '/' );
    const std::string_view fileName = ( slashPos == std::string_view::npos ) ? p : p.substr( slashPos + 1 );
    const std::size_t      dotPos   = fileName.rfind( '.' );
    const std::string_view stem     = ( dotPos == std::string_view::npos ) ? fileName : fileName.substr( 0, dotPos );

    std::string lowerStem;
    lowerStem.reserve( stem.size() );
    for( const char ch : stem )   // EXPLICIT narrowing, as elsewhere in this tree
    {
        const unsigned char c = static_cast<unsigned char>( ch );
        lowerStem.push_back( ( c >= 'A' && c <= 'Z' ) ? char( c - 'A' + 'a' ) : char( c ) );
    }
    for( std::string_view knownStem : kRepoMetaDocStems )
    {
        if( lowerStem == knownStem )
        {
            return true;
        }
    }
    return false;
}

// the shape factor for one path — 1.0 for anything that is not a document
inline float shapeDocMultiplierOf( std::string_view p ) noexcept
{
    if( pathTierOf( p ) != PathTier::Doc )
    {
        return 1.0f;
    }
    return isRepoMetaDocPath( p ) ? kShapeDocMul * kShapeDocMul : kShapeDocMul;
}

// "0.35" from the integer percent, so the disclosure below cannot drift from the constant above and no
// float formatting (hence no locale) is involved in an emitted byte.
inline std::string shapeFactorText( int pct )
{
    std::string out = "0.";
    out.push_back( char( '0' + pct / 10 ) );
    out.push_back( char( '0' + pct % 10 ) );
    return out;
}

// The ONE spelling of what happened, appended to the routed reason so it lands in route= (and its JSON
// twin) verbatim. Empty when no shape fired — silence means nothing happened, the same convention route=
// and over_ceiling already use.
//
// PR #215 review item 4 — and the ONE PRODUCER of the whole route= value is routeNoteOf() below it, because the
// four sites that built this string by hand did not all build the same string. Row 6 made route= a CODE
// (`name-exact(X)`, `subtoken+body[:broad|:declined(…)]`) and dropped the "routed: " prose prefix at three of
// them; the MCP FILE PAGE kept `"routed: " + rc.reason`, so one server, on one query, answered its bundle with
// `route="name-exact(pick)"` and its page with `route="routed: name-exact(pick)"` — a spelling no legend in the
// product defines, and a parity break with both the CLI page and this server's own default serving. A value
// with a vocabulary needs a producer, not four spellings.
inline std::string shapeDemotionNote( const queryshape::Verdict& shape );

// `noRoute` is the caller's --no-route / no_route: the router never ran, so there is no route to report and the
// attribute is absent (ctxRootOpen omits it on an empty value). Every route= on every surface comes from here.
template<typename RouteChoiceT>
inline std::string routeNoteOf( const RouteChoiceT& rc, const queryshape::Verdict& shape, bool noRoute )
{
    return noRoute ? std::string() : rc.reason + shapeDemotionNote( shape );
}

inline std::string shapeDemotionNote( const queryshape::Verdict& shape )
{
    if( !shape.fires() )
    {
        return {};
    }
    const std::string factor = shapeFactorText( kShapeDocMulPct );

    std::string note = "; doc tier demoted (query is ";
    if( shape.trace )
    {
        note += "trace-shaped: " + std::to_string( shape.frameCount ) + " " + shape.frameFormat + " frame";
        note += shape.frameCount == 1 ? "" : "s";
    }
    if( shape.trace && shape.bugReport )
    {
        note += "; ";
    }
    if( shape.bugReport )
    {
        note += "bug-report-form-shaped: " + std::to_string( shape.formFamilies ) + " template label";
        note += shape.formFamilies == 1 ? "" : "s";
    }
    note += ") — documents x" + factor + ", repo meta-docs x" + factor + " twice";
    return note;
}

// The machine form of the same fact, for surfaces that carry attributes rather than prose (the candidates
// export's doc_tier=). nullptr ⇒ attribute absent ⇒ nothing happened, the same silence convention route=
// and weak= use. Static strings: an attribute value must not allocate on a per-row emit path.
inline const char* shapeDocTierTag( const queryshape::Verdict& shape ) noexcept
{
    // one row per (trace, bugReport) bit pair — the declarative-table rule, and it keeps the four cases
    // impossible to spell inconsistently with shapeDemotionNote above
    static constexpr const char* kDocTierTags[ 4 ] = { nullptr, "demoted:trace", "demoted:bug-report",
                                                       "demoted:trace+bug-report" };
    return kDocTierTags[ ( shape.trace ? 1u : 0u ) | ( shape.bugReport ? 2u : 0u ) ];
}

// The EVIDENCE tier's per-file verdict (kVendoredBundleLineBytes above): 1 for a file holding any def whose own span crams the
// bundle floor onto each of its lines. Lifted out of rankTierSymbolMultipliersShaped so --lint's order (verbs_lint.h
// lintShippedFiles) reads the SAME verdict the ranking lenses demote by, not a second copy of the rule.
inline std::vector<char> vendoredBundleFiles( const IngestResult& ing )
{
    std::vector<char> bundle( ing.files.size(), 0 );
    for( const Symbol& s : ing.symbols )
    {
        if( s.loc == 0 || s.endByte <= s.sigStartByte || s.fileId >= bundle.size() )
        {
            continue; // loc==0 is Symbol's own default (never-measured — a def path off ingest.cpp's own
                       // extractor always leaves loc>=1); guards the division below, not a kind filter.
        }
        if( ( s.endByte - s.sigStartByte ) / s.loc >= kVendoredBundleLineBytes )
        {
            bundle[s.fileId] = 1;
        }
    }
    return bundle;
}

// Each file's 1-based place in a symbol ranking, by its best symbol's score — the order the map prints its file groups in
// (serialize.h: files ordered by their best, first-seen rank; ties by id, radixSortByScoreDescId). 0: no symbol of the file
// has a positive score. Lifted from forrowfeatures.h (the row-feature dump's file place) so --lint's order reads the map's
// own file centrality rather than a new score.
inline std::vector<std::uint32_t> fileRanks( const IngestResult& ing, const std::vector<float>& rank )
{
    std::vector<float> best( ing.files.size(), 0.0f );
    for( std::size_t i = 0; i < ing.symbols.size() && i < rank.size(); ++i )
    {
        if( const std::uint32_t f = ing.symbols[i].fileId; f < best.size() )   // a file id past the table has no rank, and no slot
        {
            best[f] = std::max( best[f], rank[i] );
        }
    }
    std::vector<std::uint32_t> files( best.size() );
    for( std::uint32_t f = 0; f < files.size(); ++f )
    {
        files[f] = f;
    }
    rw::sortutil::radixSortByScoreDescId( files, best );
    std::vector<std::uint32_t> out( best.size(), 0 );
    for( std::size_t k = 0; k < files.size() && best[files[k]] > 0.0f; ++k )
    {
        out[files[k]] = std::uint32_t( k + 1 );
    }
    return out;
}

inline bool taskNamesWord( std::string_view lowerTask, std::string_view word ) noexcept;   // defined with the doc-noise cues below

// The root-vendored tier's TASK-NAMED exemption: a vendored file whose own STEM the task names as a whole word (ASCII
// case-insensitive, at least kVendoredStemMinBytes) is the library the task means ("update <library> to …"), so that tier
// does not apply to it — the same "unless the task names the file" rule the doc-noise lift keeps. The stem only, never a
// directory name: a vendored tree's layout words (src, include, lib) would exempt whole libraries on any task naming a path.
inline constexpr std::size_t kVendoredStemMinBytes = 3;
inline bool taskNamesFileStem( std::string_view p, std::string_view lowerTask )
{
    const std::size_t      slash = p.rfind( '/' );
    const std::string_view base  = ( slash == std::string_view::npos ) ? p : p.substr( slash + 1 );
    const std::string_view stem  = base.substr( 0, base.rfind( '.' ) );
    return stem.size() >= kVendoredStemMinBytes && taskNamesWord( lowerTask, queryshape::detail::lowerAscii( stem ) );
}

// tier factors fanned out per def, via each def's file (every entry in (0,1] — shrink-only keeps the
// MaxScore bound in lexical.h safe, same argument as its Section down-weight).
// demoteDocTier: the shape-conditional document factor above, folded into the SAME per-file pass rather
// than a second multiplier vector the callers would have to remember to combine. A SEPARATE entry point
// rather than a defaulted parameter, exactly as lexicalScoresTiered is separate from lexicalScores: the
// query-independent contract every existing consumer holds does not change arity, so a caller that never
// heard of query shapes cannot accidentally acquire an opinion about it. The same argument made the task text a third entry
// point (this one; rankTierSymbolMultipliersShaped below passes none): the task is read only by the root-vendored tier's
// task-named exemption (empty: no exemption).
inline std::vector<float> rankTierSymbolMultipliersForTask( const IngestResult& ing, bool demoteDocTier, std::string_view task )
{
    std::vector<float> fileMul   = declarationTwinFileMultipliers( ing );
    const std::string  lowerTask = queryshape::detail::lowerAscii( task );
    for( std::size_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string_view p       = rootRelPath( ing, std::uint32_t( f ) );
        float                  pathMul = rankTierMultiplierOf( p );
        if( !lowerTask.empty() && isRootVendoredPath( p ) && !isRankTierDownPath( p ) && taskNamesFileStem( p, lowerTask ) )
        {
            pathMul = 1.0f;   // only the root-vendored tier priced this file: the task names it, so it is not demoted
        }
        // min(): the declaration-twin tier and the path tiers are one claim about one file, never compounded
        fileMul[f] = std::min( fileMul[f], pathMul );
        // min(), not assignment or a product: a file already down-weighted for being a deck or a fixture
        // must never be LIFTED by this line, and two independent de-prioritizations are one claim about
        // one file, not a compounding penalty.
        if( demoteDocTier )
        {
            fileMul[f] = std::min( fileMul[f], shapeDocMultiplierOf( p ) );
        }
    }

    // then the EVIDENCE tier above: any def whose own span trips the bundle floor demotes its whole file.
    const std::vector<char> bundle = vendoredBundleFiles( ing );
    for( std::size_t f = 0; f < fileMul.size(); ++f )
    {
        if( bundle[f] != 0 )
        {
            // min(), not assignment — a file a PATH rule already demoted further must never be lifted up.
            fileMul[f] = std::min( fileMul[f], kRankTierDemoMul );
        }
    }

    std::vector<float> mul( ing.symbols.size(), 1.f );
    for( std::size_t i = 0; i < ing.symbols.size(); ++i )
    {
        if( ing.symbols[i].fileId < fileMul.size() )
        {
            mul[i] = fileMul[ing.symbols[i].fileId];
        }
        // L8: an in-file test symbol earns the SAME tier factor its path-classified twin already gets —
        // the file it lives in is production, so fileMul above left it at 1.0. min(), not assignment, so a
        // file that is ALREADY down-weighted (a fixture, a deck) can never be lifted back up by this line.
        if( ing.symbols[i].testScope != 0 )
        {
            mul[i] = std::min( mul[i], kRankTierTestMul );
        }
    }
    return mul;
}

// the shaped fold without a task: no vendored file is exempted
inline std::vector<float> rankTierSymbolMultipliersShaped( const IngestResult& ing, bool demoteDocTier )
{
    return rankTierSymbolMultipliersForTask( ing, demoteDocTier, /*task=*/{} );
}

// the query-INDEPENDENT contract a lens that ranks without a task keeps (the path-gap router): same arity as always.
inline std::vector<float> rankTierSymbolMultipliers( const IngestResult& ing )
{
    return rankTierSymbolMultipliersShaped( ing, /*demoteDocTier=*/false );
}

// the tier's own inverse, for the weak-evidence honesty signal (R4 weak=): the strongest score with the
// tier factor divided back OUT — a corpus whose best evidence lives under a down-weighted path still HAS
// that evidence; de-prioritized is not absent. (Under MaxScore pruning a down-weighted entry outside the
// kept head stays 0 and escapes the divide-back — only material within a ~3x band of the threshold, far
// inside the calibrated margin documented at kWeakLexicalScoreThreshold.)
inline float maxScoreUndoingTier( const std::vector<float>& rank, const std::vector<float>& tierMul )
{
    ASSUME( rank.size() == tierMul.size() );
    float rawMax = 0.f;
    for( std::size_t i = 0; i < rank.size() && i < tierMul.size(); ++i )
    {
        rawMax = std::max( rawMax, tierMul[i] > 0.f ? rank[i] / tierMul[i] : rank[i] );
    }
    return rawMax;
}

// ── CHANGE LOGS and TRANSLATIONS in the doc-mention lift (query-conditional; path half + query half) ────────
// Dogfood 2026-09-26, a public Python repo (10,606 symbols): for a CODE question, three `### Added` sections of
// CHANGELOG.md and one section of README.hi-IN.md took 4 of the top 20 --for slots. They came in through
// doc-mention surfacing (mention.h applyDocMentionBoost), not through BM25: both kinds backtick the identifiers
// the code defines, and the lift's per-anchor cap spent in node-id order — path order — which hands
// `CHANGELOG.md` and `README.hi-IN.md` the slots ahead of `README.md`, whose section the Hindi one translates.
//
// This classifier feeds THAT lift only: the docs it marks are consulted after every other doc and lifted to
// target × kDocNoiseMul (the calibrated §P4 factor; no second constant). BM25 scoring is untouched, on purpose: a
// first version also scored these files ×0.35 in BM25, and on the pre-registered 92 held-out LocBench instances
// that pushed a GOLD change log out of the bundle three times — a bug fix edits CHANGELOG, so a change log is an
// edit target, not only noise. Nothing is dropped: the files stay indexed, scored and in the candidate pool, and
// `--mentions=SYM` still lists them.
//
// It does NOT apply when the question is ABOUT what these files hold (both exemptions are per file):
//   * a change log keeps the ordinary lift when the task carries a change cue (kChangeQuestionCues: "what changed
//     in 1.2", "when was X added", "which version …") or spells the file's own stem (`news`, `history`);
//   * a translation keeps it when the task carries a translation cue (kTranslationQuestionCues) or spells its
//     language tag (`zh-CN`, `ja`), which a task naming `README.zh-CN.md` does.
// Routed path only: --no-route is the A/B handle and restores the untiered lift.

// Change-log BASENAMES, lowercased: a stem matches as a PREFIX followed by the end or a non-letter, so
// CHANGELOG.md, CHANGES.rst, HISTORY.md, NEWS, RELEASE_NOTES.md and changelog-2023.md match while newsletter.md
// and historyoracle.md do not. `release.md` is deliberately absent: that name usually documents how to CUT a
// release, which is process, not a record of changes.
inline constexpr std::string_view kChangeLogStems[] = { "changelog", "changes", "history", "news",
                                                        "release-notes", "release_notes", "releasenotes", "releases" };

// Whole directory components that hold per-release notes (towncrier's changelog.d/, docs/releases/<ver>.rst).
inline constexpr std::string_view kChangeLogDirs[] = { "changelog/", "changelog.d/", "changelogs/", "release-notes/",
                                                       "release_notes/", "releasenotes/", "releases/" };

// Question cues, matched word-bounded in the lowercased task (namesplit::isIdentChar is a word byte); `prefix`
// lets the cue end inside a word (`release` covers releases/released, `version` covers versions). These are the
// only word lists the tier uses. A false cue is the cheap side to be wrong on: it restores the old lift.
struct DocNoiseCue
{
    std::string_view word;
    bool             prefix;
};
inline constexpr DocNoiseCue kChangeQuestionCues[] = { { "added", false },     { "changed", false }, { "changelog", true },
                                                       { "deprecat", true },   { "introduced", false }, { "release", true },
                                                       { "removed", false },   { "version", true } };
inline constexpr DocNoiseCue kTranslationQuestionCues[] = { { "i18n", false }, { "l10n", false }, { "locali", true },
                                                            { "translat", true } };

// English spellings a parallel docs tree names its DEFAULT-language directory with (docs/en/, docs/source/en/).
inline constexpr std::string_view kDefaultLanguageDirs[] = { "en", "en-gb", "en-us", "en_gb", "en_us" };

inline constexpr float kDocNoiseMul = kRankTierDemoMul;
static_assert( kDocNoiseMul > 0.f && kDocNoiseMul < 1.f, "a demoted doc is still lifted, just lower" );

// Does any cue occur in the (already lowercased) task, word-bounded before it and — unless `prefix` — after it?
inline bool taskHasCue( std::string_view lowerTask, std::span<const DocNoiseCue> cues ) noexcept
{
    for( const DocNoiseCue& cue : cues )
    {
        EXPECTS( !cue.word.empty(), "an empty cue would match everywhere" );
        for( std::size_t pos = lowerTask.find( cue.word ); pos != std::string_view::npos; pos = lowerTask.find( cue.word, pos + 1 ) )
        {
            const std::size_t end = pos + cue.word.size();
            if( ( pos == 0 || !namesplit::isIdentChar( lowerTask[pos - 1] ) )
             && ( cue.prefix || end == lowerTask.size() || !namesplit::isIdentChar( lowerTask[end] ) ) )
            {
                return true;
            }
        }
    }
    return false;
}

// the task names this one word (a change-log stem, a language tag) as a whole word
inline bool taskNamesWord( std::string_view lowerTask, std::string_view word ) noexcept
{
    const DocNoiseCue one[] = { { word, false } };
    return taskHasCue( lowerTask, one );
}

// The change-log stem a LOWERCASED root-relative path matches (a basename stem, or a kChangeLogDirs component
// without its slash); empty when it is not a change log. The caller has already established the file is prose.
inline std::string_view changeLogStemOf( std::string_view lowerPath ) noexcept
{
    for( const std::string_view dir : kChangeLogDirs )
    {
        if( hasDirSegment( lowerPath, dir ) )
        {
            return dir.substr( 0, dir.size() - 1 );
        }
    }
    const std::size_t      slashPos = lowerPath.rfind( '/' );
    const std::string_view fileName = ( slashPos == std::string_view::npos ) ? lowerPath : lowerPath.substr( slashPos + 1 );
    for( const std::string_view stem : kChangeLogStems )
    {
        if( fileName.starts_with( stem ) && ( fileName.size() == stem.size() || !( fileName[stem.size()] >= 'a' && fileName[stem.size()] <= 'z' ) ) )
        {
            return stem;
        }
    }
    return {};
}

// A LOWERCASED ISO 639-1-shaped language tag other than English: two letters, optionally joined by '-' or '_' to a
// region (two letters, or three digits as in es-419) or a script (four letters, zh-hant). SHAPE only — which is why
// every caller also demands a default-language twin before it calls a file a translation. English is the default
// language this assumes, so an `en` tag is never a translation, and a repository whose default README is in another
// language (README.md in Chinese beside README.en.md) is left alone: no file there has a non-English tag and a twin.
inline bool isForeignLanguageTag( std::string_view tag ) noexcept
{
    const auto letters = []( std::string_view s ) { return std::all_of( s.begin(), s.end(), []( char c ) { return c >= 'a' && c <= 'z'; } ); };
    if( tag.size() < 2 || !letters( tag.substr( 0, 2 ) ) || tag.starts_with( "en" ) )
    {
        return false;
    }
    if( tag.size() == 2 )
    {
        return true;
    }
    const std::string_view sub = tag.substr( 3 );
    if( tag[2] != '-' && tag[2] != '_' )
    {
        return false;
    }
    return sub.size() == 3 ? std::all_of( sub.begin(), sub.end(), []( char c ) { return c >= '0' && c <= '9'; } )
                           : ( sub.size() == 2 || sub.size() == 4 ) && letters( sub );
}

// The prose files of the index, lowercased root-relative, id-ascending — the only population either rule can match
// or twin against. `lowerOf` is indexed by file id and filled only for these.
struct ProseFiles
{
    std::vector<std::uint32_t> ids;
    std::vector<std::string>   lowerOf;
};

inline ProseFiles proseFilesOf( const IngestResult& ing )
{
    ProseFiles out;
    out.lowerOf.resize( ing.files.size() );
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string_view p = rootRelPath( ing, f );
        if( pathTierOf( p ) == PathTier::Doc )
        {
            out.ids.push_back( f );
            out.lowerOf[f] = queryshape::detail::lowerAscii( p );
        }
    }
    return out;
}

// mark every change log whose stem the task does not name
inline void markChangeLogs( const ProseFiles& prose, std::string_view lowerTask, std::vector<std::uint8_t>& demoted )
{
    for( const std::uint32_t f : prose.ids )
    {
        const std::string_view stem = changeLogStemOf( prose.lowerOf[f] );
        if( !stem.empty() && !taskNamesWord( lowerTask, stem ) )
        {
            demoted[f] = 1;
        }
    }
}

// A removal-twin candidate: `docs/ko/x.md` whose twin is `docs/x.md`. Weaker evidence than an English sibling tree
// (`ui/README.md` beside `README.md` is not a Ukrainian page), so it counts only for a tag with a subtag, or for a
// language directory holding two or more such files — a parallel tree, not a coincidence of one name.
struct RemovalTwin
{
    std::string   langDir;   // the path through the tag's slash
    std::uint32_t fileId;
    std::string   tag;
};

// The language tag that makes `lp` a translation with a present default-language twin, or "" — `has` answers
// "does the index hold this lowercased path". The basename form (README.zh-cn.md → README.md) and the English
// sibling tree (docs/ja/x.md → docs/en/x.md) decide here; a removal twin is only RECORDED for the caller's count.
template<class Has>
inline std::string translationTagOf( std::string_view lp, std::uint32_t fileId, Has has, std::vector<RemovalTwin>& removal )
{
    const std::size_t      slashPos = lp.rfind( '/' );
    const std::string      dirPart( ( slashPos == std::string_view::npos ) ? std::string_view() : lp.substr( 0, slashPos + 1 ) );
    const std::string_view fileName = lp.substr( dirPart.size() );
    const std::size_t      dotPos   = fileName.rfind( '.' );
    const std::string_view stem     = fileName.substr( 0, dotPos );
    const std::string_view ext      = ( dotPos == std::string_view::npos ) ? std::string_view() : fileName.substr( dotPos );
    for( std::size_t i = 1; i + 1 < stem.size(); ++i )
    {
        const std::string_view cand = stem.substr( i + 1 );
        if( ( stem[i] == '.' || stem[i] == '_' || stem[i] == '-' ) && isForeignLanguageTag( cand )
         && has( dirPart + std::string( stem.substr( 0, i ) ) + std::string( ext ) ) )
        {
            return std::string( cand );
        }
    }
    for( std::size_t begin = 0, end = 0; begin < dirPart.size(); begin = end + 1 )
    {
        end = dirPart.find( '/', begin );
        const std::string_view comp = std::string_view( dirPart ).substr( begin, end - begin );
        if( !isForeignLanguageTag( comp ) )
        {
            continue;
        }
        const std::string head = dirPart.substr( 0, begin );
        const std::string rest( lp.substr( end + 1 ) );
        const bool enTwin = std::any_of( std::begin( kDefaultLanguageDirs ), std::end( kDefaultLanguageDirs ),
                                         [ & ]( std::string_view en ) { return has( head + std::string( en ) + "/" + rest ); } );
        if( enTwin )
        {
            return std::string( comp );
        }
        if( has( head + rest ) )
        {
            removal.push_back( { dirPart.substr( 0, end + 1 ), fileId, std::string( comp ) } );
        }
    }
    return {};
}

// mark every translation whose language tag the task does not name
inline void markTranslations( const ProseFiles& prose, std::string_view lowerTask, std::vector<std::uint8_t>& demoted )
{
    std::vector<std::string_view> sortedLower;   // the twin index: binary-searched, so no hash order can reach output
    sortedLower.reserve( prose.ids.size() );
    for( const std::uint32_t f : prose.ids )
    {
        sortedLower.push_back( prose.lowerOf[f] );
    }
    std::sort( sortedLower.begin(), sortedLower.end(), rw::sortutil::svLess );
    const auto has = [ & ]( const std::string& p ) { return rw::sortutil::binarySearch( sortedLower.begin(), sortedLower.end(), std::string_view( p ), rw::sortutil::svLess ); };

    std::vector<RemovalTwin> removal;
    for( const std::uint32_t f : prose.ids )
    {
        const std::string tag = translationTagOf( prose.lowerOf[f], f, has, removal );
        if( !tag.empty() && !taskNamesWord( lowerTask, tag ) )
        {
            demoted[f] = 1;
        }
    }
    // removal twins, grouped per language directory (sorted, so the grouping is deterministic)
    std::sort( removal.begin(), removal.end(), []( const RemovalTwin& a, const RemovalTwin& b )
               { return a.langDir != b.langDir ? a.langDir < b.langDir : a.fileId < b.fileId; } );
    for( std::size_t i = 0, j = 0; i < removal.size(); i = j )
    {
        for( j = i; j < removal.size() && removal[j].langDir == removal[i].langDir; ++j ) {}
        for( std::size_t k = i; k < j; ++k )
        {
            if( ( removal[k].tag.size() > 2 || j - i >= 2 ) && !taskNamesWord( lowerTask, removal[k].tag ) )
            {
                demoted[removal[k].fileId] = 1;
            }
        }
    }
}

// Per-symbol factor for the doc-mention lift under THIS task: kDocNoiseMul on every symbol of a change log or a
// translation the rules above mark, 1 elsewhere. EMPTY when nothing is marked — the caller's cue that the lift is
// byte-identical to a build without this classifier.
inline std::vector<float> docNoiseSymbolMultipliers( const IngestResult& ing, std::string_view task )
{
    const std::string lowerTask      = queryshape::detail::lowerAscii( task );
    const bool        changeAsked    = taskHasCue( lowerTask, kChangeQuestionCues );
    const bool        translateAsked = taskHasCue( lowerTask, kTranslationQuestionCues );
    if( changeAsked && translateAsked )
    {
        return {};
    }
    const ProseFiles          prose = proseFilesOf( ing );
    std::vector<std::uint8_t> demoted( ing.files.size(), 0 );
    if( !changeAsked )
    {
        markChangeLogs( prose, lowerTask, demoted );
    }
    if( !translateAsked )
    {
        markTranslations( prose, lowerTask, demoted );
    }
    if( std::none_of( demoted.begin(), demoted.end(), []( std::uint8_t d ) { return d != 0; } ) )
    {
        return {};
    }
    std::vector<float> mul( ing.symbols.size(), 1.f );
    for( std::size_t i = 0; i < ing.symbols.size(); ++i )
    {
        const std::uint32_t f = ing.symbols[i].fileId;
        mul[i] = ( f < demoted.size() && demoted[f] != 0 ) ? kDocNoiseMul : 1.f;
    }
    ENSURES( mul.size() == ing.symbols.size(), "one factor per symbol, or none at all" );
    return mul;
}

// ── CODE ABOVE DOCS (--for and MCP `for`, routed path only; serialize.h reorderDocsAfterCode; gate forsigspancheck (R)) ──
// Markdown headings that repeat a question's words sat ABOVE the code that defines the answer in the ranked rows. A
// question about CODE now shows the code rows of its SHOWN set first and the doc rows after them — the same rows, only
// reordered: the score order and the byte ladder still choose which rows are shown, so the reorder never evicts a doc
// row. A question that ASKS about docs keeps the plain score order: a docs cue (kDocsQuestionCues), a change or
// translation cue (the doc-noise lists above: those questions are about prose too), or a named doc file. A false cue
// is the cheap side to be wrong on — it restores the old order. Under an explicit ceiling TIGHTER than the default signature
// share, or a body ceiling (serialize.h explicitCeilingTighterThanDefault) the reorder and its uncharged note do not apply: the answer is the plain
// score-order one, so est_tokens <= the budget keeps holding. RIPWIRE_NO_DOCS_AFTER_CODE=1 is the A/B handle (the
// RIPWIRE_NO_DOC_MENTION precedent): the same answer in plain score order, which the gate compares the row SET against.
inline constexpr DocNoiseCue kDocsQuestionCues[] = { { "doc", true },      { "readme", true }, { "guide", true }, { "tutorial", true },
                                                     { "manual", true },   { "markdown", false }, { "wiki", false }, { "faq", false },
                                                     { "howto", false } };
// Does the question ask for doc TEXT: a docs cue (kDocsQuestionCues) or a named .md/.rst file? The narrower half of
// taskAsksAboutDocs, without its change and translation cues: those misfire on code wording (`django.utils.deprecation`,
// ld2-django-01), and the two rules that read this (the code-first --for tail, forpage.h computeFileTail; the Sphinx .txt
// statistics below) keep every doc row and score every doc unit either way, so a code reading of a change question loses none.
inline bool taskAsksForDocText( std::string_view task )
{
    const std::string lowerTask = queryshape::detail::lowerAscii( task );
    return lowerTask.contains( ".md" ) || lowerTask.contains( ".rst" ) || taskHasCue( lowerTask, kDocsQuestionCues );
}

// taskAsksForDocText (a named .md/.rst file — the B8 mention anchor lifts it, this rule must not push it back down — or a docs
// cue), or a change or translation cue
inline bool taskAsksAboutDocs( std::string_view task )
{
    if( taskAsksForDocText( task ) )
    {
        return true;
    }
    const std::string lowerTask = queryshape::detail::lowerAscii( task );
    return taskHasCue( lowerTask, kChangeQuestionCues ) || taskHasCue( lowerTask, kTranslationQuestionCues );
}

// ── SPHINX .txt PAGES STAY OUT OF A CODE QUESTION'S CORPUS STATISTICS (--for and MCP `for`; gate restdocscheck (H)) ─────
// A `.txt` file enters the index only as a declared Sphinx source (docparse.h sphinxConfDeclaresTxt): django's 679 pages
// arrived at once and, through BM25's document frequencies and average length, re-ranked code rows on code questions
// (ld2-django-15 lost a sig row and a hop). On a question that does not ask for doc text (taskAsksForDocText), those pages are still scored, against the whole corpus as before, but the code is scored against statistics
// without them (lexical.h lexicalScoresTiered statsOut). Empty = nothing to leave out: the historical pass, byte-identical.
// `.rst` and Markdown keep counting: they were in the statistics before Sphinx `.txt` pages were indexed.
// A doc unit of an indexed `.txt` file: a Sphinx page (only a declared Sphinx source is indexed with that extension)
inline bool isSphinxTxtUnit( const IngestResult& ing, const Symbol& s )
{
    return isDocLang( s.lang ) && s.fileId < ing.files.size() && ing.files[ s.fileId ].ends_with( ".txt" );
}

// A reST label unit (`.. _name:`, ingest_rest.h (4)): a Markdown-lang unit named `_…` in a .rst/.txt file. It names the title
// beside it, so ranked name lists (the --for file page and tail sym=, forpage.h) leave it out; :ref: still binds it.
inline bool isRestLabelUnit( const IngestResult& ing, const Symbol& s )
{
    return isDocLang( s.lang ) && s.name.starts_with( '_' ) && s.fileId < ing.files.size()
        && ( ing.files[ s.fileId ].ends_with( ".rst" ) || ing.files[ s.fileId ].ends_with( ".txt" ) );
}

inline std::vector<char> sphinxTxtStatsExclusion( const IngestResult& ing, std::string_view task )
{
    std::vector<char> out;
    if( taskAsksForDocText( task ) )
    {
        return out;
    }
    std::vector<char> txtFile( ing.files.size(), 0 );
    bool              anyTxt = false;
    for( std::size_t f = 0; f < ing.files.size(); ++f )
    {
        txtFile[f] = docparse::lowerExtOf( ing.files[f] ) == ".txt" ? 1 : 0;
        anyTxt     = anyTxt || txtFile[f] != 0;
    }
    if( !anyTxt )
    {
        return out;
    }
    out.assign( ing.symbols.size(), 0 );
    std::size_t marked = 0;
    for( std::size_t i = 0; i < ing.symbols.size(); ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( isDocLang( s.lang ) && s.fileId < txtFile.size() && txtFile[ s.fileId ] != 0 )
        {
            out[i] = 1;
            ++marked;
        }
    }
    if( marked == 0 )
    {
        out.clear();
    }
    return out;
}

// Order a file-id list by a per-id KEY descending, PATH ascending as the tiebreak — the shared
// "most-consequential-first, and deterministically so" ordering the first-screen verbs need (§P11.7
// --pr-context by blast radius, §P11.8 --tree by best-symbol rank). Templated on the key because one of
// those is a dependent COUNT and the other a PageRank score; the path tiebreak is what makes the result a
// TOTAL order rather than merely a stable one, so two runs over the same corpus agree byte for byte.
template<class Key>
inline void orderIdsByKeyDescPathAsc( std::vector<std::uint32_t>& ids, const std::vector<Key>& key,
                                      const std::vector<std::string>& paths )
{
    std::sort( ids.begin(), ids.end(), [ & ]( std::uint32_t a, std::uint32_t b )
               { return key[a] != key[b] ? key[a] > key[b] : paths[a] < paths[b]; } );
}

// The #452 entry-decl side table is keyed by symbol id — left unremapped, a dropped test def's id shift would
// re-point a Swift @main entry fact at whatever PRODUCTION symbol inherits the id (maintainer point 1 on #486:
// `--ignore-tests` named the wrong type). Rides applyIgnoreTests' remap like the refs and binds; the remap is
// monotone, so the kept ids stay ascending — the sort is free certainty, not a fix.
inline void remapEntryDeclTypes( std::vector<NodeId>& entryDeclTypes, const std::vector<NodeId>& remap )
{
    std::vector<NodeId> kept;
    kept.reserve( entryDeclTypes.size() );
    for( const NodeId id : entryDeclTypes )
    {
        if( const NodeId nid = id < remap.size() ? remap[ id ] : kNoNode; nid != kNoNode )
        {
            kept.push_back( nid );
        }
    }
    std::sort( kept.begin(), kept.end() );
    entryDeclTypes = std::move( kept );
}

// remove defs + refs in test files; remap remaining symbol ids to a dense [0,N) range.
//
// L8: the DEF side is now SYMBOL-keyed (isTestSymbol), so a `#[cfg(test)] mod` member inside a production
// .rs file is dropped like a symbol under `tests/`. The REF/BINDING side stays FILE-keyed on purpose: a
// whole test FILE contributes nothing, while a production file that merely contains a test module still
// holds production references that must survive. What that leaves behind is exactly the FILE-SCOPE
// references inside an in-file test block (fromSymbol == kNoNode, so no dropped owner identifies them) —
// a floor, not a claim of completeness, and the same honest shape the resolver's `amb=` already takes.
inline void applyIgnoreTests( IngestResult& ing )
{
    std::vector<char> drop( ing.files.size(), 0 );
    for( std::size_t f = 0; f < ing.files.size(); ++f )
    {
        drop[f] = isTestPath( rootRelPath( ing, std::uint32_t( f ) ) ) ? 1 : 0;   // #228: a tests/ ABOVE the root is not this tree's
    }

    std::vector<NodeId> remap( ing.symbols.size(), kNoNode );
    std::vector<Symbol> keptSyms;
    keptSyms.reserve( ing.symbols.size() );
    for( std::size_t i = 0; i < ing.symbols.size(); ++i )
    {
        if( !isTestSymbol( ing, i ) )
        {
            const Symbol& s   = ing.symbols[i];
            const NodeId  nid = NodeId( keptSyms.size() );
            remap[ s.id ] = nid;
            Symbol c = s;  c.id = nid;
            keptSyms.push_back( std::move( c ) );
        }
    }

    std::vector<Reference> keptRefs;
    keptRefs.reserve( ing.references.size() );
    for( const Reference& r : ing.references )
    {
        if( drop[r.fileId] )
        {
            continue;
        }
        Reference c = r;
        if( c.fromSymbol != kNoNode )
        {
            const NodeId nf = remap[ c.fromSymbol ];
            if( nf == kNoNode )
            {
                continue; // caller was a test symbol → drop
            }
            c.fromSymbol = nf;
        }
        keptRefs.push_back( std::move( c ) );
    }

    // bindings carry fromSymbol ids too — left unremapped they key Rule-2 narrowing to whatever PRODUCTION
    // symbol inherits a dropped test symbol's id, producing confidently WRONG call edges.
    std::vector<Binding> keptBinds;
    keptBinds.reserve( ing.bindings.size() );
    for( const Binding& b : ing.bindings )
    {
        if( drop[b.fileId] )
        {
            continue;
        }
        Binding c = b;
        if( c.fromSymbol != kNoNode )
        {
            const NodeId nf = remap[ c.fromSymbol ];
            if( nf == kNoNode )
            {
                continue; // scope was a test symbol → drop
            }
            c.fromSymbol = nf;
        }
        keptBinds.push_back( c );
    }

    remapEntryDeclTypes( ing.entryDeclTypes, remap );

    ing.symbols    = std::move( keptSyms );
    ing.references = std::move( keptRefs );
    ing.bindings   = std::move( keptBinds );
}

}   // namespace rw
