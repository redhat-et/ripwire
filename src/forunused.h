#pragma once
#include "infra/profileScope.h"  // PROFILE_SCOPE self-profiling — gated by PROFILE_ENABLED, ((void)0) in the normal build
// forunused.h — UNUSED-IN-FILE (practice-60 group E, widens IDEAS A2 TESTONLY-DEAD): the --for table for "which public X in <file> are unused".
//
// --dead-code answers a different question on purpose: internal linkage plus zero callers, so `--dead-code=util/network.py` says
// count=0 about a file of public functions. It keeps that meaning. This table takes a --for subject with an unused cue that names a file
// or a directory, and prints each public def of the file with the evidence for and against a use.
//
// THE ROW SAYS WHAT WAS PROVEN, because this answer tells an agent code is safe to delete, and a wrong row is expensive. The verdict words:
//   used       a non-test caller in another file bound by more than the name, or an in-file chain from one (or from the file's top level).
//              Proves one such caller. Not that the caller itself is live.
//   unknown    something may reach it that this tool cannot follow; why= names each reason. NOT a claim either way.
//   file-only  only same-file references, none chained from a used or unknown def. Proves no reference from another file.
//   test-only  every reference found is in a test. Proves no non-test reference in this tree, nothing about a consumer outside it (why=api).
//   unused     the name appears in no text file under the root (indexed or not, vendored or generated included; prose docs .md .rst .adoc and
//              changelogs are the one kind not read) outside its own definition, its declarations and comments, and no row of the table below applies. Proves that about this tree only: a consumer outside it is
//              not seen (why=api names the surfaces that have them). A file the scan could not read makes every such row `unknown why=unseen`.
// The evidence runs in that order and a stronger word never hides a hedge: `used` wins, then any why= makes `unknown`.
//
// WHY THE TEXT SCAN. The graph is a floor: a member call on an unproved receiver, a table, a string lookup are no edge. So no row says
// unused from zero callers alone. One pass over every indexed file reads each name as a word: a non-test word that no resolved edge
// explains makes the row `unknown`, with its site. This is what makes the class of false row small and language-independent.
//
// THE HONESTY TABLE, per language (kept here, in the legend and in docs/COMMANDS.md; test/forunusedcheck.sh pins each row):
//   why=         reads as unknown when                                                Python  TS/JS  Go  Rust  C/C++
//   name         a non-test code word names it and no edge is resolved                  x       x    x    x     x     (member call, callback, value)
//   by-name      its only non-test callers were bound by name alone or split            x       x    x    x     x
//   declined     the resolver declined a call whose candidates hold it                  x       x    x    x     x
//   value        a table, field or argument holds it (the value index)                  x       x    x    x     x     (registries)
//   string       a string literal is exactly its name                                   x       x    x    x     x     (__all__, getattr, MethodByName)
//   built-name   a string or macro builds names it could be: "on_{x}", `on_${x}`, a##b, paste [<on_ $e>]; the module or the file itself indexed (globals()[n]); Go plugin Lookup(n)  x  x  x  x  x
//   import       a non-test import or re-export names it, and nothing else does         x       x    x    x     x
//   barrel       its file is star re-exported: `export *`, `from m import *`, `pub use m::*`  x  x         x
//   dispatch     a method a base, trait or interface may call                           class(bases) extends/implements  every method  (not pub)  virtual/override/base
//   framework    the language or a framework calls it with no call in the tree          decorator, dunder, runner hook, pytest_*  decorator  init, Test*, //export  #[attr], extern "C", main  __attribute__, extern "C", main, ctor
//   api          a surface consumers outside this tree may use                          -       -    exported outside internal/, not package main  pub in a lib crate ([lib] or src/lib.rs)  a header under include/ or one no file includes
//   members      its members are reached without naming it: a member row has evidence   x       x    x    x     x     (and every unscoped C/C++ enum)
//   manifest     a build or package file beside it names it                             pyproject, setup.cfg  package.json  -  Cargo.toml  CMakeLists, Makefile, BUILD
//   unimported   no non-test file imports its module by a path no other indexed module shares (an entry point, a plugin, a convention file, or dead as a whole)  x  x  -  -  -
//   unseen       a text file under the root could not be read, or the walk hit its cap   x       x    x    x     x     (the block says unseen=N unseen_by=)
// Beyond the table: a Python class whose base defines `__init_subclass__` or a metaclass reads dispatch; a file under a route directory
// (pages/, app/, routes/, views.py ...) reads framework; a literal joined by `+` or `%` beside a lookup is a built-name stem; a dynamic
// import of a directory (`import(`./routes/${n}`)`, `import_module("pkg.plugins." + n)`) reads built-name on every def of the directory.
//
// PRESENT-ONLY: no cue or no file, no block, and the answer is byte-identical. The block takes its own allowance, like the file page: it draws
// nothing from the bytes that fund bodies. Caps are runaway guards, each cut disclosed.
#include "binstale.h" // binstale::looksBinary: the house NUL sniff
#include "docdrift.h" // hasWholeWord
#include "filter.h" // isTestPath, isTestSymbol
#include "forfilepage.h" // resolveFileAnchors, FileAnchor, filepage::fileDefsInLineOrder, trimWordPunct
#include "infra/namesplit.h" // isIdentChar
#include "infra/ownedfile.h" // OwnedFile: readTextUnlessBinary's one open
#include "graph.h" // Graph, edgeNameOnly, declinedCallsNaming, graphCountFloorAttrXml
#include "langfacts.h" // langFacts(l).hashComment
#include "lexical.h" // splitRouteWords, routeLower
#include "lintrules.h" // langOfPath
#include "model.h"
#include "quality.h" // pythonDecoratedDef, pythonRunnerRoot, languageInvokedSymbol, symbolHasStaticLinkage, isHeaderPath
#include "serialize.h" // escapeXml
#include "infra/tablelookup.h" // isOneOf
#include "valuerefindex.h" // ValueRefIndex::isValueReferenced
#include "infra/sortutil.h"   // lowerBound / binarySearch — the house ordered search

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{

// Runaway guards (knob census ADDENDUM), never size targets: every cut is disclosed.
inline constexpr std::size_t kForUnusedRowsPerFile = 150; // printed rows of one file (shown= capped=1 and the counts stay whole)
inline constexpr std::size_t kForUnusedDirFiles = 6; // files of a named directory given a table
inline constexpr std::size_t kForUnusedMaxBytes = 32768; // the whole block: no further file starts past it
inline constexpr std::size_t kForUnusedSitesShown = 2; // at= sites on one row
inline constexpr std::size_t kForUnusedExtraFileBytes = std::size_t( 32 ) << 20; // one unindexed text file; a larger one is unseen
inline constexpr std::size_t kForUnusedExtraBytes = std::size_t( 768 ) << 20; // all unindexed text read in one answer; past it the rest is unseen
inline constexpr std::size_t kForUnusedExtraFiles = 400000; // unindexed files visited in one answer
inline constexpr std::size_t kForUnusedMinPrefix = 3; // a built-name stem this long reads as evidence anywhere in a non-test file
inline constexpr std::size_t kForUnusedMinStem = 2; // a 2-byte stem reads only beside a lookup that takes a name

inline bool forUnusedOn()
{
    PROFILE_SCOPE_DESCRIBE( "for/gate: forUnusedOn (is the unused-in-file table on?)" );
    return std::getenv( "RIPWIRE_NO_UNUSED_TABLE" ) == nullptr;
}

namespace unusedfile
{

// Hedge bits, in the order why= prints them.
enum Why : std::uint16_t
{
    kWhyName = 1,
    kWhyByName = 2,
    kWhyDeclined = 4,
    kWhyValue = 8,
    kWhyString = 16,
    kWhyBuilt = 32,
    kWhyImport = 64,
    kWhyBarrel = 128,
    kWhyDispatch = 256,
    kWhyFramework = 512,
    kWhyApi = 1024,
    kWhyManifest = 2048,
    kWhyInFile = 4096,
    kWhyMembers = 8192,
    kWhyUnseen = 16384,
    kWhyUnimported = 32768
};
inline constexpr std::array<std::pair<std::uint16_t, std::string_view>, 16> kWhyWords = { { { kWhyName, "name" }, { kWhyByName, "by-name" }, { kWhyDeclined, "declined" }, { kWhyValue, "value" }, { kWhyString, "string" }, { kWhyBuilt, "built-name" }, { kWhyImport, "import" }, { kWhyBarrel, "barrel" }, { kWhyDispatch, "dispatch" }, { kWhyFramework, "framework" }, { kWhyApi, "api" }, { kWhyManifest, "manifest" }, { kWhyInFile, "in-file" }, { kWhyMembers, "members" }, { kWhyUnseen, "unseen" }, { kWhyUnimported, "unimported" } } };

// isTestPath plus the support trees a test run alone loads. A caller here reads as a test: row at= names the path, so a reader can see it.
inline bool isTestLikePath( std::string_view p ) noexcept
{
    if( isTestPath( p ) || p.ends_with( "conftest.py" ) )
    {
        return true;
    }
    static constexpr std::array<std::string_view, 9> kDirs = { "harness/", "testRunner/", "testing/", "testutil/", "testutils/", "test-utils/", "test_utils/", "testdata/", "e2e/" };
    return std::ranges::any_of( kDirs, [&]( std::string_view d )
                                {
        for( std::size_t at = p.find( d ); at != std::string_view::npos; at = p.find( d, at + 1 ) )
        {
            if( at == 0 || p[at - 1] == '/' )
            {
                return true;
            }
        }
        return false; } );
}

// ---- the trigger: an ALLOWLIST of phrasings, read from the stored argv's own words ----

inline bool isTableNoun( std::string_view w ) noexcept
{
    static constexpr std::string_view kNouns[] = { "function", "functions", "func", "funcs", "fn", "fns", "method", "methods", "export", "exports", "exported", "public", "class",
                                                   "classes", "def", "defs", "definition", "definitions", "symbol", "symbols", "helper", "helpers", "api", "apis", "code", "name", "names",
                                                   "type", "types", "constant", "constants", "const", "consts", "utility", "utilities", "util", "utils", "member", "members", "routine",
                                                   "routines", "procedure", "procedures", "item", "items", "thing", "things", "entry", "entries", "struct", "structs", "macro", "macros", "enum", "enums", "interface", "interfaces", "trait", "traits", "global", "globals", "hook", "hooks", "component", "components" };
    return isOneOf( w, kNouns );
}

// May an unused/dead word's object be the table's rows? The next word is a row noun, a linking word, a file token or the end of the subject:
// `unused imports`, `dead store`, `unused parameter` are other questions and do not fire.
inline bool cueObjectFits( std::span<const std::string> words, std::size_t next ) noexcept
{
    if( next >= words.size() )
    {
        return true;
    }
    const std::string_view w = words[next];
    static constexpr std::string_view kLinks[] = { "in", "from", "of", "inside", "within", "here", "at", "or", "and" };
    return isTableNoun( w ) || isOneOf( w, kLinks ) || w.find_first_of( "./" ) != std::string_view::npos;
}

// `safely delete` / `can be removed` ask for the table only when what goes is the rows (`the functions`, `unused code`, `from pkg/x.py`, nothing at all),
// not a thing the sentence is about (`a message`, `from the queue`): a behaviour question must not print rows that read as permission to delete.
inline bool deleteObjectFits( std::span<const std::string> words, std::size_t next, bool afterLink = false ) noexcept
{
    constexpr std::array<std::string_view, 8> kArticles = { "a", "an", "the", "these", "those", "any", "all", "unused" };
    while( next < words.size() && std::ranges::contains( kArticles, std::string_view( words[next] ) ) )
    {
        ++next;
    }
    if( next >= words.size() )
    {
        return true;
    }
    const std::string_view w = words[next];
    if( isTableNoun( w ) || w.find_first_of( "./" ) != std::string_view::npos )
    {
        return true;
    }
    constexpr std::array<std::string_view, 6> kLinks = { "in", "from", "of", "inside", "within", "at" };
    return !afterLink && std::ranges::contains( kLinks, w ) && deleteObjectFits( words, next + 1, true );
}


// The cue vocabulary, one table per role; membership is one helper.
inline constexpr std::array<std::string_view, 14> kGapWords = { "being", "get", "gets", "getting", "ever", "even", "actually", "currently", "be", "been", "really", "yet", "directly", "anywhere" }; // `never get called`, `not being used`
inline constexpr std::array<std::string_view, 6> kUseVerbs = { "called", "used", "referenced", "invoked", "imported", "exercised" };
inline constexpr std::array<std::string_view, 8> kCallVerbs = { "calls", "uses", "references", "imports", "invokes", "call", "use", "reference" };
inline constexpr std::array<std::string_view, 9> kCallerNouns = { "caller", "callers", "users", "usages", "references", "callsites", "call-sites", "call-site", "callsite" };

inline bool inWords( std::string_view w, std::span<const std::string_view> set ) noexcept
{
    return std::ranges::contains( set, w );
}

inline bool isGapWord( std::string_view w ) noexcept { return inWords( w, kGapWords ); }
inline bool isUseVerb( std::string_view w ) noexcept { return inWords( w, kUseVerbs ); }
inline bool isCallVerb( std::string_view w ) noexcept { return inWords( w, kCallVerbs ); }
inline bool isCallerNoun( std::string_view w ) noexcept { return inWords( w, kCallerNouns ); }

inline bool subjectAsksUnused( std::string_view task )
{
    std::vector<std::string> words;
    for( const std::string_view raw : splitRouteWords( task ) )
    {
        if( const std::string_view w = filepage::trimWordPunct( raw ); !w.empty() )
        {
            words.push_back( routeLower( w ) );
        }
    }
    const auto at = [&]( std::size_t k ) -> std::string_view
    { return k < words.size() ? std::string_view( words[k] ) : std::string_view {}; };
    // `no one`, `nobody`, `nothing`, `noone` at k: the index after them, or 0
    const auto nobodyEnd = [&]( std::size_t k ) -> std::size_t
    {
        if( isOneOf( at( k ), { "nobody", "nothing", "noone" } ) )
        {
            return k + 1;
        }
        return at( k ) == "no" && at( k + 1 ) == "one" ? k + 2 : 0;
    };
    for( std::size_t k = 0; k < words.size(); ++k )
    {
        const std::string_view w = words[k];
        if( isOneOf( w, { "unused", "uncalled", "unreferenced", "unexercised-by-code", "orphaned", "orphan", "unreachable", "stale" } ) && cueObjectFits( words, k + 1 ) )
        {
            return true;
        }
        if( w == "dead" )
        {
            // `dead code elimination` / `dead store` are other subjects; `dead code in f`, `dead functions`, `are any dead` fire
            const bool analysis = at( k + 1 ) == "code" && isOneOf( at( k + 2 ), { "elimination", "removal", "detection", "analysis", "pass", "analyzer", "stripping" } );
            if( !analysis && cueObjectFits( words, k + 1 ) )
            {
                return true;
            }
        }
        if( isOneOf( w, { "never", "not", "isn't", "aren't", "isnt", "arent" } ) )
        {
            std::size_t j = k + 1;
            for( int gap = 0; gap < 2 && isGapWord( at( j ) ); ++gap )
            {
                ++j;
            }
            if( isUseVerb( at( j ) ) )
            {
                return true;
            }
        }
        if( const std::size_t after = nobodyEnd( k ); after != 0 && isCallVerb( at( after ) ) )
        {
            return true;
        }
        if( isOneOf( w, { "no", "without", "zero" } ) )
        {
            std::size_t j = k + 1;
            if( isOneOf( at( j ), { "a", "an", "any", "the" } ) )
            {
                ++j;
            }
            const bool callSites = at( j ) == "call" && isOneOf( at( j + 1 ), { "site", "sites" } );
            if( isCallerNoun( at( j ) ) || callSites || ( isOneOf( at( j ), { "non-test", "production", "library", "external", "outside" } ) && isCallerNoun( at( j + 1 ) ) ) )
            {
                return true;
            }
        }
        if( w == "by" && isOneOf( at( k - 1 ), { "used", "called", "referenced", "imported", "invoked" } ) && nobodyEnd( k + 1 ) != 0 )
        {
            return true; // `used by nothing`, `called by no one`
        }
        if( w == "test-only" )
        {
            return true;
        }
        if( w == "only" && isUseVerb( at( k + 1 ) ) && isOneOf( at( k + 2 ), { "by", "from", "in" } ) && isOneOf( at( k + 3 ), { "test", "tests" } ) )
        {
            return true;
        }
        if( w == "only" && isOneOf( at( k + 1 ), { "test", "tests" } ) && isCallVerb( at( k + 2 ) ) )
        {
            return true; // `only tests use`
        }
        // delete intent: the question is whether code can go
        if( isOneOf( w, { "safe", "safely" } ) && isOneOf( at( k + 1 ), { "delete", "remove", "drop", "deleted", "removed", "dropped" } ) && deleteObjectFits( words, k + 2 ) )
        {
            return true;
        }
        if( w == "can" && at( k + 1 ) == "be" && isOneOf( at( k + 2 ), { "removed", "deleted", "dropped" } ) && deleteObjectFits( words, k + 3 ) )
        {
            return true;
        }
        if( isOneOf( w, { "removable", "deletable" } ) )
        {
            return true;
        }
        // `does anything call the functions in f`
        if( w == "anything" && isCallVerb( at( k + 1 ) ) && ( isTableNoun( at( k + 2 ) ) || ( at( k + 2 ) == "the" && isTableNoun( at( k + 3 ) ) ) ) )
        {
            return true;
        }
    }
    return false;
}

// ---- which defs are public, per language (an allowlist: an unserved language gets no verdict at all) ----

inline constexpr std::array<Lang, 7> kServedLangs = { Lang::Python, Lang::TypeScript, Lang::JavaScript, Lang::Go, Lang::Rust, Lang::C, Lang::Cpp };
inline constexpr std::array<Lang, 2> kCFamilyLangs = { Lang::C, Lang::Cpp };
inline constexpr std::array<Lang, 2> kJsFamilyLangs = { Lang::TypeScript, Lang::JavaScript };
inline constexpr std::array<Lang, 1> kPythonLangs = { Lang::Python };
inline constexpr std::array<Lang, 3> kScopedMemberLangs = { Lang::Python, Lang::TypeScript, Lang::JavaScript }; // a scoped function is a member here


inline std::string_view scopeTail( const Symbol& s ) noexcept
{
    const std::string_view scope = s.scope;
    const std::size_t sep = scope.rfind( "::" );
    return sep == std::string_view::npos ? scope : scope.substr( sep + 2 );
}

// A class attribute is a field, not a row: `r`, `x`, `red` read as words everywhere and no one asks whether they are unused here.
inline bool rowKind( const Symbol& s ) noexcept
{
    const SymKind k = s.kind;
    return k == SymKind::Function || k == SymKind::Method || k == SymKind::Class || k == SymKind::Struct || k == SymKind::Interface || k == SymKind::NamedType || k == SymKind::Alias || k == SymKind::FuncType || ( k == SymKind::Var && s.scope.empty() ) || k == SymKind::Macro;
}

// a member of a class or type: Python keeps a method as a scoped function
inline bool isMemberDef( const Symbol& s ) noexcept
{
    const bool scopedFunctionIsMember = std::ranges::contains( kScopedMemberLangs, s.lang );
    return s.kind == SymKind::Method || ( scopedFunctionIsMember && s.kind == SymKind::Function && !s.scope.empty() );
}

// the text before byte `at` on its own line and the lines just above: what an attribute, a decorator or `//export` sits on
inline std::string_view lineBefore( std::string_view src, std::size_t lineStartByte ) noexcept
{
    if( lineStartByte < 2 || lineStartByte > src.size() )
    {
        return {};
    }
    const std::size_t prevEnd = lineStartByte - 1;
    const std::size_t nl = src.rfind( '\n', prevEnd - 1 );
    const std::size_t prevStart = nl == std::string_view::npos ? 0 : nl + 1;
    return trimWs( src.substr( prevStart, prevEnd - prevStart ) );
}

inline std::size_t lineStartOf( std::string_view src, std::size_t at ) noexcept
{
    if( at == 0 || at > src.size() )
    {
        return 0;
    }
    const std::size_t nl = src.rfind( '\n', at - 1 );
    return nl == std::string_view::npos ? 0 : nl + 1;
}

// C and C++ mint a type symbol at `enum E x;` and `struct S *p;`: that line uses the type. A definition opens a body or typedefs one.
inline bool cTypeMentionNotDefinition( const Symbol& s, std::string_view src ) noexcept
{
    if( !std::ranges::contains( kCFamilyLangs, s.lang ) || ( s.kind != SymKind::Class && !isStructOrNamedType( s.kind ) ) || s.kind == SymKind::Alias )
    {
        return false;
    }
    const std::size_t ls = lineStartOf( src, s.sigStartByte );
    const std::size_t e1 = src.find( '\n', ls );
    if( e1 == std::string_view::npos )
    {
        return src.substr( ls ).find( '{' ) == std::string_view::npos;
    }
    const std::size_t e2 = src.find( '\n', e1 + 1 );
    const std::string_view twoLines = src.substr( ls, e2 == std::string_view::npos ? std::string_view::npos : e2 - ls );
    return twoLines.find( '{' ) == std::string_view::npos && src.substr( ls, e1 - ls ).find( "typedef" ) == std::string_view::npos;
}

inline bool jsIsExported( const IngestResult& ing, const Symbol& s, std::string_view src, std::span<const std::string_view> exportedNames ) noexcept
{
    (void)ing;
    if( rw::sortutil::binarySearch( exportedNames, std::string_view( s.name ), sortutil::svLess ) )
    {
        return true;
    }
    const std::size_t ls = lineStartOf( src, s.sigStartByte );
    return src.substr( ls ).starts_with( "export " );
}

inline bool sigOpensPub( const Symbol& s, std::string_view src ) noexcept
{
    const std::size_t ls = lineStartOf( src, s.sigStartByte );
    return s.sigStartByte <= src.size() && trimWs( src.substr( ls, s.sigStartByte - ls + 4 ) ).starts_with( "pub" );
}

inline bool sigOpensRestrictedPub( const Symbol& s, std::string_view src ) noexcept
{
    const std::size_t ls = lineStartOf( src, s.sigStartByte );
    return s.sigStartByte <= src.size() && trimWs( src.substr( ls, s.sigStartByte - ls + 5 ) ).starts_with( "pub(" );
}

// Is the def a public row of its language? `owner` is the class symbol of a method, when the file holds one.
inline bool isPublicDef( const IngestResult& ing, const Symbol& s, std::string_view src, std::span<const std::string_view> jsExports, const Symbol* owner ) noexcept
{
    if( !rowKind( s ) || ( s.kind != SymKind::Class && !isStructOrNamedType( s.kind ) && s.kind != SymKind::Interface && quality::languageInvokedSymbol( s ) ) )
    {
        return false;
    }
    switch( s.lang )
    {
        case Lang::Python:
            return !s.name.starts_with( '_' ) && !scopeTail( s ).starts_with( '_' );
        case Lang::Go:
            return !s.name.empty() && s.name.front() >= 'A' && s.name.front() <= 'Z';
        case Lang::Rust:
            return sigOpensPub( s, src );
        case Lang::TypeScript:
        case Lang::JavaScript:
            if( isMemberDef( s ) )
            {
                const std::size_t ls = lineStartOf( src, s.sigStartByte );
                const std::string_view head = trimWs( src.substr( ls, s.sigStartByte > ls ? s.sigStartByte - ls + 8 : 8 ) );
                return owner != nullptr && jsIsExported( ing, *owner, src, jsExports ) && !s.name.starts_with( '#' ) && !head.starts_with( "private" ) && !head.starts_with( "protected" );
            }
            return jsIsExported( ing, s, src, jsExports );
        case Lang::C:
        case Lang::Cpp:
            return !quality::symbolHasStaticLinkage( s, src );
        default:
            return false;
    }
}

// ---- the hedges a def carries before any scan: the language's own ways of reaching it ----

inline bool sigHolds( const Symbol& s, std::string_view src, std::string_view word ) noexcept
{
    const std::size_t end = std::min<std::size_t>( s.sigEndByte, src.size() );
    return s.sigStartByte < end && src.substr( s.sigStartByte, end - s.sigStartByte ).find( word ) != std::string_view::npos;
}

// A Python decorator registers its function unless it is one of these, which only reshape it. An allowlist: an unlisted decorator hedges.
inline bool pythonDecoratorsMayRegister( std::string_view src, std::size_t lineStart ) noexcept
{
    static constexpr std::array<std::string_view, 16> kShapers = { "dataclass", "dataclasses.dataclass", "attr.s", "attrs.define", "attrs.frozen", "staticmethod", "classmethod", "property", "cached_property",
                                                                   "functools.cached_property", "functools.wraps", "functools.lru_cache", "functools.cache", "lru_cache", "overload", "typing.overload" };
    for( std::size_t ls = lineStart; ls > 0; )
    {
        const std::string_view line = lineBefore( src, ls );
        if( !line.starts_with( '@' ) )
        {
            return false;
        }
        const std::size_t cut = line.find_first_of( "( \t" );
        const std::string_view name = line.substr( 1, cut == std::string_view::npos ? std::string_view::npos : cut - 1 );
        if( std::ranges::find( kShapers, name ) == kShapers.end() )
        {
            return true;
        }
        const std::size_t nl = src.rfind( '\n', ls - 2 );
        ls = nl == std::string_view::npos ? 0 : nl + 1;
    }
    return false;
}

// A framework that routes by FILE PATH calls the defs of a file nothing in the tree names: Next, Nuxt, SvelteKit, Remix and Astro (pages/, app/, routes/,
// page.tsx, +server.ts), Django and Flask conventions (views.py, urls.py, admin.py, management/commands/). These are framework conventions, not rows of any
// corpus. A path component that matches reads framework on every public def of the file.
inline bool frameworkRoutedPath( std::string_view rel, Lang lang ) noexcept
{
    static constexpr std::array<std::string_view, 12> kJsDirs = { "pages", "app", "routes", "route", "api", "layouts", "middleware", "handlers", "controllers", "plugins", "endpoints", "server" };
    static constexpr std::array<std::string_view, 12> kJsStems = { "page", "layout", "route", "loading", "error", "template", "middleware", "+page", "+layout", "+server", "root", "entry.server" };
    static constexpr std::array<std::string_view, 9> kPyDirs = { "commands", "templatetags", "migrations", "routes", "api", "handlers", "plugins", "blueprints", "views" };
    static constexpr std::array<std::string_view, 12> kPyStems = { "views", "urls", "admin", "apps", "signals", "consumers", "routing", "tasks", "serializers", "forms", "models", "wsgi" };
    const bool js = std::ranges::contains( kJsFamilyLangs, lang );
    if( !js && !std::ranges::contains( kPythonLangs, lang ) )
    {
        return false;
    }
    const std::size_t slash = rel.rfind( '/' );
    std::string_view dirs = slash == std::string_view::npos ? std::string_view {} : rel.substr( 0, slash );
    while( !dirs.empty() )
    {
        const std::size_t cut = dirs.rfind( '/' );
        const std::string_view part = cut == std::string_view::npos ? dirs : dirs.substr( cut + 1 );
        if( js ? std::ranges::contains( kJsDirs, part ) : std::ranges::contains( kPyDirs, part ) )
        {
            return true;
        }
        dirs = cut == std::string_view::npos ? std::string_view {} : dirs.substr( 0, cut );
    }
    const std::string_view stem = mention_detail::stripExt( mention_detail::baseNameOf( rel ) );
    return js ? std::ranges::contains( kJsStems, stem ) : std::ranges::contains( kPyStems, stem );
}

// Names the language runtime, the loader or a test harness calls with no call anywhere in the tree (the tree is not the only caller of a program). A small
// table per language, exact names and prefixes; `main` is every language's.
inline bool runtimeCalledName( Lang lang, std::string_view n ) noexcept
{
    static constexpr std::array<std::string_view, 15> kCNames = { "main", "wmain", "WinMain", "wWinMain", "_tmain", "_tWinMain", "DllMain", "DllGetClassObject", "DllCanUnloadNow",
                                                                  "DllRegisterServer", "DllUnregisterServer", "JNI_OnLoad", "JNI_OnUnload", "ServiceMain", "android_main" };
    static constexpr std::array<std::string_view, 5> kCPrefixes = { "LLVMFuzzer", "Java_", "PyInit_", "luaopen_", "Init_" }; // libFuzzer, JNI, CPython, Lua and Ruby extension entry points
    static constexpr std::array<std::string_view, 7> kPyNames = { "main", "setup_module", "teardown_module", "setup_function", "teardown_function", "load_tests", "lambda_handler" };
    static constexpr std::array<std::string_view, 9> kJsNames = { "main", "activate", "deactivate", "toJSON", "then", "next", "toString", "valueOf", "connectedCallback" }; // an editor extension's entry points; what JSON.stringify, await, for..of, coercion and the DOM call
    static constexpr std::array<std::string_view, 12> kCppInvoked = { "begin", "end", "cbegin", "cend", "rbegin", "rend", "swap", "to_json", "from_json", "get", "hash_value", "to_string" }; // what range-for, ADL and structured bindings call
    if( std::ranges::contains( kCFamilyLangs, lang ) )
    {
        return std::ranges::contains( kCNames, n ) || std::ranges::contains( kCppInvoked, n ) || std::ranges::any_of( kCPrefixes, [n]( std::string_view p )
                                                                                                                      { return n.starts_with( p ); } );
    }
    if( std::ranges::contains( kPythonLangs, lang ) )
    {
        return std::ranges::contains( kPyNames, n );
    }
    return n == "main" || ( std::ranges::contains( kJsFamilyLangs, lang ) && std::ranges::contains( kJsNames, n ) );
}

// Does a decorator (`@..`) or an attribute (`#[..]`) open the block of lines right above the def? The walk goes up while the lines continue one statement: a blank
// line, or a line ending in `;` or `}`, ends it, so a multi-line `@Controller({ .. })`, an attribute followed by a doc comment and a stack of them are all seen.
inline bool attributeAbove( std::string_view src, std::size_t lineStart, std::string_view head ) noexcept
{
    constexpr int kMaxLinesUp = 24;
    std::size_t ls = lineStart;
    for( int up = 0; up < kMaxLinesUp && ls > 0; ++up )
    {
        const std::string_view line = lineBefore( src, ls );
        if( line.empty() || line.back() == ';' || line.back() == '}' )
        {
            return false;
        }
        if( line.starts_with( head ) )
        {
            return true;
        }
        const std::size_t nl = ls >= 2 ? src.rfind( '\n', ls - 2 ) : std::string_view::npos;
        ls = nl == std::string_view::npos ? 0 : nl + 1;
    }
    return false;
}

inline std::uint16_t languageHedges( const Symbol& s, std::string_view rel, std::string_view src, const Symbol* owner, bool rustLibCrate )
{
    std::uint16_t why = 0;
    const std::size_t ls = lineStartOf( src, s.sigStartByte );
    const std::string_view above = lineBefore( src, ls );
    const bool isMethod = isMemberDef( s );
    if( runtimeCalledName( s.lang, s.name ) || frameworkRoutedPath( rel, s.lang ) )
    {
        why |= kWhyFramework;
    }
    switch( s.lang )
    {
        case Lang::Python:
            if( ( quality::pythonDecoratedDef( s, src ) && pythonDecoratorsMayRegister( src, ls ) ) || quality::pythonRunnerRoot( rel, s, src ) || s.name.starts_with( "pytest_" ) )
            {
                why |= kWhyFramework;
            }
            if( isMethod && owner != nullptr && sigHolds( *owner, src, "(" ) && !sigHolds( *owner, src, "(object)" ) )
            {
                why |= kWhyDispatch;
            }
            break;
        case Lang::TypeScript:
        case Lang::JavaScript:
            if( attributeAbove( src, ls, "@" ) )
            {
                why |= kWhyFramework;
            }
            if( isMethod && owner != nullptr && ( sigHolds( *owner, src, " extends " ) || sigHolds( *owner, src, " implements " ) ) )
            {
                why |= kWhyDispatch;
            }
            break;
        case Lang::Go:
            if( s.name == "init" || s.name.starts_with( "Test" ) || s.name.starts_with( "Benchmark" ) || s.name.starts_with( "Fuzz" ) || s.name.starts_with( "Example" ) || above.starts_with( "//export " ) || above.starts_with( "//go:linkname " ) )
            {
                why |= kWhyFramework;
            }
            if( isMethod )
            {
                why |= kWhyDispatch; // Go interfaces are implicit: any method may satisfy one, inside or outside the tree
            }
            if( rel.find( "internal/" ) == std::string_view::npos && !src.starts_with( "package main" ) && src.find( "\npackage main" ) == std::string_view::npos )
            {
                why |= kWhyApi;
            }
            break;
        case Lang::Rust:
            if( attributeAbove( src, ls, "#[" ) || sigHolds( s, src, "extern \"" ) )
            {
                why |= kWhyFramework;
            }
            if( rustLibCrate && !sigOpensRestrictedPub( s, src ) ) // pub(crate), pub(super), pub(in ..) cannot be named outside the crate
            {
                why |= kWhyApi;
            }
            break;
        case Lang::C:
        case Lang::Cpp:
            if( sigHolds( s, src, "__attribute__" ) || sigHolds( s, src, "extern \"C\"" ) || above.starts_with( "extern \"C\"" ) )
            {
                why |= kWhyFramework;
            }
            // an out-of-class definition's class is in another file: its bases and `virtual` are not read here, so it hedges
            if( isMethod && ( owner == nullptr || sigHolds( s, src, "virtual" ) || sigHolds( s, src, "override" ) || sigHolds( *owner, src, ":" ) ) )
            {
                why |= kWhyDispatch;
            }
            // the enumerators of an unscoped enum are used without ever naming it, so its own name proves nothing
            if( s.kind != SymKind::Function && s.kind != SymKind::Method && src.substr( lineStartOf( src, s.sigStartByte ) ).starts_with( "enum " ) && !sigHolds( s, src, "enum class" ) && !sigHolds( s, src, "enum struct" ) )
            {
                why |= kWhyMembers;
            }
            if( rel.starts_with( "include/" ) || rel.starts_with( "Include/" ) || rel.find( "/include/" ) != std::string_view::npos || rel.find( "/Include/" ) != std::string_view::npos )
            {
                why |= kWhyApi;
            }
            break;
        default:
            break;
    }
    return why;
}

// ---- one name's evidence, grouped over the same-named defs of the file (an overload set is one row) ----

struct Site
{
    std::uint32_t fileId = 0;
    std::uint32_t line = 0;
};

struct Row
{
    std::string_view name;
    std::vector<NodeId> defs;
    std::vector<std::uint64_t> ownLines; // (fileId << 32) | line of each def: a word there is the def itself, sorted
    bool listed = false; // has a def in the named file (its pair's other defs read as evidence only)
    std::uint16_t why = 0;
    bool isPublic = false;
    std::string_view ownerName; // the class of a member def, when this file holds it
    bool defaultExport = false; // `export default function f`, `module.exports = f`: importers name it by anything
    bool derived = false; // a Python class with a base: an `__init_subclass__` or metaclass hook in the tree may register it
    bool top = false; // the file's own top-level code calls it
    bool viaFile = false; // `used` came down an in-file chain
    std::uint32_t outPlain = 0; // non-test callers in another file, bound by more than the name
    std::uint32_t inFile = 0; // non-test callers in this file
    std::uint32_t tests = 0; // test callers and test-file words
    std::uint32_t text = 0; // non-test code words outside this file, past the def lines
    std::uint32_t strings = 0;
    std::uint32_t imports = 0;
    std::uint32_t sameText = 0; // words in this file past the def lines
    std::uint32_t decls = 0;
    std::vector<Site> at;
    std::vector<Site> testAt;
    NodeId byInFile = kNoNode;
};

inline void noteSite( std::vector<Site>& sites, std::uint32_t fileId, std::uint32_t line )
{
    if( sites.size() < kForUnusedSitesShown )
    {
        sites.push_back( { fileId, line } );
    }
}

// A class reached only through its members never has its name read: a member with any evidence keeps the class row from `unused`.
inline void hedgeOwnersOfMembers( std::span<Row> rows )
{
    for( const Row& r : rows )
    {
        const bool evidence = r.outPlain > 0 || r.inFile > 0 || r.text > 0 || r.tests > 0 || r.sameText > 0 || ( r.why & ( kWhyByName | kWhyDeclined | kWhyString | kWhyValue ) ) != 0;
        if( !evidence || r.ownerName.empty() )
        {
            continue;
        }
        const auto owner = rw::sortutil::lowerBound( rows, r.ownerName, sortutil::svLess, &Row::name );
        if( owner != rows.end() && owner->name == r.ownerName && owner->name != r.name )
        {
            owner->why |= kWhyMembers;
        }
    }
}

// A byte of an identifier: ASCII letters, digits, `_`, `$`, and every byte of a UTF-8 sequence (`café`, `描画` are one name).
inline bool isIdent( char c ) noexcept { return namesplit::isIdentChar( c ) || c == '$' || static_cast<unsigned char>( c ) >= 0x80; }

// The text ahead of a declared name is TYPE WORDS only: identifiers, `*`, `&`, `::`, and a template's `<..>` (commas inside it). A paren, an operator, a keyword
// or a bare comma ahead makes it a call: `foo(1, helper(2));`, `(void) helper(y);`, `y && helper(y);`, `else helper(y);`, `case 1: helper(y);`.
inline bool onlyTypeWordsAhead( std::string_view head ) noexcept
{
    static constexpr std::array<std::string_view, 12> kStatementWords = { "return", "else", "do", "case", "goto", "throw", "new", "delete", "sizeof", "co_return", "co_yield", "co_await" };
    int angle = 0;
    for( std::size_t i = 0; i < head.size(); )
    {
        const char c = head[i];
        if( isIdent( c ) )
        {
            std::size_t e = i + 1;
            while( e < head.size() && isIdent( head[e] ) )
            {
                ++e;
            }
            if( std::ranges::contains( kStatementWords, head.substr( i, e - i ) ) )
            {
                return false;
            }
            i = e;
            continue;
        }
        const bool pair = c == ':' && i + 1 < head.size() && head[i + 1] == ':';
        const bool andAnd = c == '&' && i + 1 < head.size() && head[i + 1] == '&';
        if( andAnd )
        {
            return false;
        }
        if( c == '<' )
        {
            ++angle;
        }
        else if( c == '>' )
        {
            if( --angle < 0 )
            {
                return false;
            }
        }
        else if( c == ',' )
        {
            if( angle == 0 )
            {
                return false;
            }
        }
        else if( c != ' ' && c != '\t' && c != '*' && c != '&' && c != '"' && !pair )
        {
            return false;
        }
        i += pair ? 2 : 1;
    }
    return angle == 0;
}

// a word on a line that only DECLARES it (C/C++: a prototype or a forward declaration) is the definition's other half, not a use
inline bool isPrototypeLine( std::string_view line, std::size_t col, std::size_t nameLen ) noexcept
{
    const std::string_view t = trimWs( line );
    if( t.empty() || t.starts_with( "return" ) || t.find( '=' ) != std::string_view::npos )
    {
        return false;
    }
    if( col + nameLen >= line.size() || line[col + nameLen] != '(' || col == 0 )
    {
        return false;
    }
    const char before = line[col - 1];
    if( before != ' ' && before != '\t' && before != '*' && before != '&' )
    {
        return false;
    }
    if( trimWs( line.substr( 0, col ) ).empty() || !onlyTypeWordsAhead( line.substr( 0, col ) ) || ( col > 0 && line[col - 1] == ':' ) )
    {
        return false; // no type ahead of the name, more than a type, or `ns::name(`: a call
    }
    const char last = t.back();
    return last == ';' || last == ',' || last == '(';
}

inline constexpr auto opensWithAny = []( std::string_view t, std::span<const std::string_view> heads ) noexcept
{ return std::ranges::contains( heads, true, [t]( std::string_view head )
                                { return t.starts_with( head ); } ); };

// Is the line at `lineStart` a comment line? The heads come from the language facts: where `#` opens a comment (Python, shell, Ruby and the like) it is the ONLY
// head, since `//`, `/*` and a leading `*` are operators there (`// o.f(a)` is a floor division, `* o.f(a)` a multiplication, both from a black-wrapped line);
// elsewhere `//` and `/*` open one, `#` is NOT one (a Rust attribute, a C directive, a JS private field), and a line led by `*` is one only inside a block
// comment. `/* note */ call()` is code after the comment: only a line that ends with its comment is skipped whole. A language no table row knows reads `#` as code.
inline bool starLineInBlockComment( std::string_view src, std::size_t lineStart ) noexcept
{
    constexpr int kMaxLinesUp = 400;
    std::size_t ls = lineStart;
    for( int up = 0; up < kMaxLinesUp && ls > 0; ++up )
    {
        const std::string_view line = lineBefore( src, ls );
        if( line.starts_with( "/*" ) )
        {
            return line.find( "*/", 2 ) == std::string_view::npos;
        }
        if( !line.starts_with( '*' ) || line.starts_with( "*/" ) )
        {
            return false;
        }
        const std::size_t nl = ls >= 2 ? src.rfind( '\n', ls - 2 ) : std::string_view::npos;
        ls = nl == std::string_view::npos ? 0 : nl + 1;
    }
    return false;
}

inline bool isCommentLine( std::string_view src, std::size_t lineStart, bool hashComments ) noexcept
{
    const std::size_t e = src.find( '\n', lineStart );
    const std::string_view t = trimWs( src.substr( lineStart, e == std::string_view::npos ? std::string_view::npos : e - lineStart ) );
    if( hashComments )
    {
        return t.starts_with( '#' );
    }
    if( t.starts_with( "/*" ) || t.starts_with( "*/" ) )
    {
        const std::size_t close = t.starts_with( "*/" ) ? 0 : t.find( "*/", 2 );
        if( close != std::string_view::npos )
        {
            const std::string_view rest = trimWs( t.substr( close + 2 ) );
            return rest.empty() || rest.starts_with( "//" );
        }
        return true;
    }
    if( t.starts_with( "//" ) )
    {
        return true;
    }
    return ( t.starts_with( "* " ) || t == "*" ) && starLineInBlockComment( src, lineStart );
}

inline constexpr std::array<std::string_view, 7> kImportHeads = { "import ", "from ", "export {", "export type {", "use ", "pub use ", "pub(crate) use " };
inline bool isImportLine( std::string_view line ) noexcept { return opensWithAny( trimWs( line ), kImportHeads ); }

inline constexpr std::array<Lang, 1> kNoLanguage = { Lang::Unknown }; // a path no language claims
inline bool isDocPath( std::string_view p ) noexcept
{
    const auto ends = [&]( std::string_view e )
    { return p.ends_with( e ); };
    return ends( ".md" ) || ends( ".rst" ) || ends( ".adoc" ) || ( mention_detail::baseNameOf( p ).starts_with( "CHANGELOG" ) && std::ranges::contains( kNoLanguage, langOfPath( p ) ) ); // prose; .mdx holds imports and calls, .txt holds linker lists, CHANGELOG_tool.py is code
}

inline std::string_view stemOf( std::string_view rel ) noexcept
{
    const std::string_view base = mention_detail::baseNameOf( rel );
    return mention_detail::stripExt( base );
}

// The module name a file is imported by: its stem, or its directory's when the stem is `index`, `__init__` or `mod`.
inline std::string moduleStem( std::string_view rel )
{
    std::string_view stem = stemOf( rel );
    if( stem == "index" || stem == "__init__" || stem == "mod" )
    {
        const std::size_t sl = rel.rfind( '/' );
        stem = sl == std::string_view::npos ? stem : mention_detail::baseNameOf( rel.substr( 0, sl ) );
    }
    return std::string( stem );
}

inline std::string withoutExt( std::string_view rel )
{
    const std::size_t sl = rel.rfind( '/' );
    const std::size_t dot = rel.rfind( '.' );
    return std::string( dot != std::string_view::npos && ( sl == std::string_view::npos || dot > sl ) ? rel.substr( 0, dot ) : rel );
}

// Whose import syntax names the target's module. None: a language this scan reads no module object in (a C header, a Go package, a Rust `use`).
enum class ModuleSyntax : std::uint8_t
{
    None,
    Python,
    Js
};
inline constexpr std::array<std::string_view, 4> kLoadCalls = { "require(", "import(", "import_module(", "__import__(" };

// The one pass: every word of every scanned file, looked up in the table's sorted names. A two-byte prefilter keeps the lookup off most words.
class NameScan
{
public:
    // `sameStem`: every other indexed module of the target's syntax with one of its stems (root-relative, no extension); a path tail they share proves nothing.
    NameScan( std::span<Row> rows, std::span<const std::uint32_t> targetFiles, std::vector<std::string> targetModules, std::vector<std::string> targetStems, ModuleSyntax syntax,
              std::vector<std::string> sameStem = {} )
        : rows_( rows ), targets_( targetFiles ), first2_( 1u << 16, 0 ), modules_( std::move( targetModules ) ), stems_( std::move( targetStems ) ), sameStem_( std::move( sameStem ) ), syntax_( syntax )
    {
        for( const Row& r : rows_ )
        {
            if( r.name.size() >= 2 )
            {
                first2_[key2( r.name[0], r.name[1] )] = 1;
            }
            else if( r.name.size() == 1 )
            {
                single_[static_cast<unsigned char>( r.name[0] )] = 1;
            }
            names_.push_back( r.name );
        }
    }

    // rows_ is sorted by name, so names_ is too
    void scanFile( std::uint32_t fileId, std::string_view path, std::string_view src, bool manifest )
    {
        scanFiles( std::span<NameScan>( this, 1 ), first2_, single_, fileId, path, src, manifest );
    }

    // Every table's filter in one: a word that passes no table's two-byte filter is looked up in none (scanFiles' union filter).
    void orFilterInto( std::vector<std::uint8_t>& first2, std::array<std::uint8_t, 256>& single ) const
    {
        for( std::size_t k = 0; k < first2.size() && k < first2_.size(); ++k )
        {
            first2[k] = std::uint8_t( first2[k] | first2_[k] );
        }
        for( std::size_t k = 0; k < single.size(); ++k )
        {
            single[k] = std::uint8_t( single[k] | single_[k] );
        }
    }

    // One tokenizer pass over a file for every table: the per-file facts, the line and comment tracking and the word, string and paste
    // lexing are the same for each table, so they run once; each table still sees its own imports, shapes and row hits, in its own order.
    // `first2`/`single` is the union of the tables' filters (one table: its own).
    static void scanFiles( std::span<NameScan> scans, const std::vector<std::uint8_t>& first2, const std::array<std::uint8_t, 256>& single, std::uint32_t fileId,
                           std::string_view path, std::string_view src, bool manifest )
    {
        const bool isTest = !manifest && isTestLikePath( path );
        const bool isDoc = !manifest && isDocPath( path );
        if( isDoc || scans.empty() )
        {
            return; // a doc naming a function is no use of it
        }
        const bool cFamily = path.ends_with( ".c" ) || path.ends_with( ".h" ) || path.ends_with( ".cc" ) || path.ends_with( ".cpp" ) || path.ends_with( ".hpp" ) || path.ends_with( ".cxx" ) || path.ends_with( ".hh" );
        const Lang pathLang = langOfPath( path );
        const bool hashComments = langFacts( pathLang ).hashComment;
        const bool commentsKnown = !std::ranges::contains( kNoLanguage, pathLang ); // an unknown language has no comment line: `//` is an operator in some, `#` code in others
        const auto isTargetOf = [&]( const NameScan& scan ) { return !manifest && std::ranges::contains( scan.targets_, fileId ); };
        for( NameScan& scan : scans )
        {
            if( !manifest && scan.syntax_ != ModuleSyntax::None )
            {
                scan.noteImports( fileId, path, src, isTest, hashComments, isTargetOf( scan ) );
            }
            if( !manifest )
            {
                scan.noteLanguageShapes( path, src, isTest, isTargetOf( scan ) );
            }
        }
        std::size_t lineStart = 0;
        std::uint32_t lineNo = 1;
        bool commentLine = false;
        bool lineRead = false;
        const auto lineText = [&]() -> std::string_view
        {
            const std::size_t e = src.find( '\n', lineStart );
            return src.substr( lineStart, e == std::string_view::npos ? std::string_view::npos : e - lineStart );
        };
        // one candidate word at byte `at`: a row name makes a hit unless the line is a comment or the def's own line
        const auto look = [&]( std::string_view w, std::size_t at )
        {
            const std::size_t k2 = w.size() == 1 ? 0 : key2( w[0], w[1] );
            if( ( w.size() == 1 ? single[static_cast<unsigned char>( w[0] )] == 0 : first2[k2] == 0 ) )
            {
                return;
            }
            for( NameScan& scan : scans )
            {
                if( ( w.size() == 1 ? scan.single_[static_cast<unsigned char>( w[0] )] == 0 : scan.first2_[k2] == 0 ) )
                {
                    continue;
                }
                Row* r = scan.find( w );
                if( r == nullptr )
                {
                    continue;
                }
                if( !lineRead )
                {
                    commentLine = commentsKnown && isCommentLine( src, lineStart, hashComments );
                    lineRead = true;
                }
                const std::uint64_t here = ( std::uint64_t( fileId ) << 32 ) | lineNo;
                if( !commentLine && !( !manifest && rw::sortutil::binarySearch( r->ownLines, here ) ) )
                {
                    scan.hit( *r, fileId, lineNo, lineText(), at - lineStart, isTest, isTargetOf( scan ), cFamily, manifest );
                }
                else if( commentLine && manifest )
                {
                    scan.hit( *r, fileId, lineNo, lineText(), at - lineStart, isTest, isTargetOf( scan ), cFamily, manifest );
                }
            }
        };
        for( std::size_t i = 0; i < src.size(); )
        {
            const char c = src[i];
            if( c == '\n' )
            {
                ++i;
                lineStart = i;
                ++lineNo;
                lineRead = false;
                continue;
            }
            if( !isIdent( c ) )
            {
                if( ( c == '"' || c == '\'' || c == '`' ) && !isTest )
                {
                    std::size_t next = i + 1;
                    for( NameScan& scan : scans )
                    {
                        next = scan.quoted( i, src, fileId, lineNo ); // where the literal ends is the source's, the same for every table
                    }
                    i = next;
                    continue;
                }
                if( c == '#' && !hashComments && i + 1 < src.size() && src[i + 1] == '#' && !isTest )
                {
                    for( NameScan& scan : scans )
                    {
                        scan.pasted( i, src );
                    }
                }
                ++i;
                continue;
            }
            std::size_t e = i + 1;
            bool high = static_cast<unsigned char>( c ) >= 0x80;
            while( e < src.size() && isIdent( src[e] ) )
            {
                high = high || static_cast<unsigned char>( src[e] ) >= 0x80;
                ++e;
            }
            const std::string_view word = src.substr( i, e - i );
            if( word.size() >= 6 && !isTest && !manifest )
            {
                for( NameScan& scan : scans )
                {
                    scan.noteHook( word, e, src );
                }
            }
            look( word, i );
            if( high )
            {
                // a name beside non-ASCII text (`“name”`, `name…`) is still that name: read each ASCII run of the word too
                for( std::size_t k = 0; k < word.size(); )
                {
                    if( static_cast<unsigned char>( word[k] ) >= 0x80 )
                    {
                        ++k;
                        continue;
                    }
                    std::size_t r = k + 1;
                    while( r < word.size() && static_cast<unsigned char>( word[r] ) < 0x80 )
                    {
                        ++r;
                    }
                    if( r - k < word.size() )
                    {
                        look( word.substr( k, r - k ), i + k );
                    }
                    k = r;
                }
            }
            i = e;
        }
    }

    // After every file is read: what the whole tree said about all the rows at once.
    bool importsTarget() const noexcept { return importsTarget_; }
    bool pluginLookup() const noexcept { return pluginLookup_; }
    bool headerIncluded() const noexcept { return headerIncluded_; }
    void setHeaderNames( std::vector<std::string> names ) { headerNames_ = std::move( names ); }

    void finish() noexcept
    {
        for( Row& r : rows_ )
        {
            if( dynamicDir_ )
            {
                r.why |= kWhyBuilt; // a directory import with a computed name: any module of it, any def of the module
            }
            if( registryHook_ && r.derived )
            {
                r.why |= kWhyDispatch; // `__init_subclass__` or a metaclass may register a subclass at its definition
            }
            if( moduleAsValue_ )
            {
                r.why |= kWhyBuilt; // the module object is indexed, looked into or passed along: any def of it may be reached by a name no file spells
            }
            if( importsTarget_ && r.defaultExport )
            {
                r.why |= kWhyImport; // `import anything from './t'`, `React.lazy(() => import('./t'))`: the default export is reached under no name of its own
            }
        }
    }

private:
    static std::size_t key2( char a, char b ) noexcept { return ( std::size_t( static_cast<unsigned char>( a ) ) << 8 ) | static_cast<unsigned char>( b ); }

    Row* find( std::string_view w ) noexcept
    {
        const auto it = rw::sortutil::lowerBound( names_, w, sortutil::svLess );
        return it != names_.end() && *it == w ? &rows_[std::size_t( it - names_.begin() )] : nullptr;
    }

    // Does another file name the target's module (an import, an alias)? Cached per file.
    bool namesTargetModule( std::uint32_t fileId, std::string_view src )
    {
        if( mentionFile_ != fileId )
        {
            mentionFile_ = fileId;
            mentionVal_ = std::ranges::any_of( stems_, [&]( const std::string& st )
                                               { return !st.empty() && docdrift::hasWholeWord( src, st ); } );
        }
        return mentionVal_;
    }

    // The target's module as an import writes it: root-relative, no extension, `x/index`, `x/__init__` and `x/mod` read as `x`.
    static std::string_view dropIndexTail( std::string_view k ) noexcept
    {
        for( const std::string_view tail : { "index", "__init__", "mod" } )
        {
            if( k == tail )
            {
                return {};
            }
            if( k.size() > tail.size() && k.ends_with( tail ) && k[k.size() - tail.size() - 1] == '/' )
            {
                return k.substr( 0, k.size() - tail.size() - 1 );
            }
        }
        return k;
    }

    // Is `spec` (a module path as written, slash-separated) the target? A relative one resolves from the importing file; any other is a tail of the target's path,
    // since the import root is not known here. A word that merely equals the stem is not enough: `from django.conf import settings` is not proj/settings.py and a
    // bare `'ops'` is an npm package. An allowlist: what this does not prove keeps the `unimported` hedge.
    bool specNamesTarget( std::string spec, std::string_view importer ) const
    {
        if( syntax_ == ModuleSyntax::Js )
        {
            for( const std::string_view ext : { ".js", ".jsx", ".ts", ".tsx", ".mjs", ".cjs", ".mts", ".cts", ".vue", ".svelte" } )
            {
                if( spec.ends_with( ext ) )
                {
                    spec.resize( spec.size() - ext.size() );
                    break;
                }
            }
        }
        const bool relative = spec == "." || spec == ".." || spec.starts_with( "./" ) || spec.starts_with( "../" );
        std::string_view key = spec;
        std::string resolved;
        if( relative )
        {
            const std::size_t sl = importer.rfind( '/' );
            resolved = ( std::filesystem::path( sl == std::string_view::npos ? std::string_view() : importer.substr( 0, sl ) ) / spec ).lexically_normal().generic_string();
            while( !resolved.empty() && resolved.back() == '/' )
            {
                resolved.pop_back();
            }
            resolved = resolved == "." ? std::string() : resolved;
            key = resolved;
        }
        else if( syntax_ == ModuleSyntax::Js )
        {
            if( key.starts_with( "@/" ) || key.starts_with( "~/" ) || key.starts_with( "#/" ) )
            {
                key.remove_prefix( 2 ); // a path alias of the source root
            }
            else if( !key.contains( '/' ) )
            {
                return false; // a package
            }
        }
        key = dropIndexTail( key );
        if( relative )
        {
            return std::ranges::any_of( modules_, [&]( const std::string& m )
                                        { return dropIndexTail( m ) == key; } );
        }
        if( key.empty() )
        {
            return false;
        }
        const auto tailIs = [key]( std::string_view m )
        {
            const std::string_view t = dropIndexTail( m );
            return t == key || ( t.size() > key.size() && t.ends_with( key ) && t[t.size() - key.size() - 1] == '/' );
        };
        if( syntax_ == ModuleSyntax::Python )
        {
            // a script's own directory is first on its path: `import settings` beside scripts/settings.py is that file
            const std::size_t sl = importer.rfind( '/' );
            const std::string sibling = sl == std::string_view::npos ? std::string( key ) : std::string( importer.substr( 0, sl + 1 ) ) + std::string( key );
            if( std::ranges::any_of( modules_, [&]( const std::string& m )
                                     { return dropIndexTail( m ) == sibling; } ) )
            {
                return true;
            }
            if( std::ranges::any_of( sameStem_, [&]( const std::string& m )
                                     { return dropIndexTail( m ) == sibling; } ) )
            {
                return false;
            }
        }
        // a tail another indexed module also ends with names either: ambiguous keeps the hedge
        return std::ranges::any_of( modules_, tailIs ) && std::ranges::none_of( sameStem_, tailIs );
    }

    // `.ops.x` -> `./ops/x`, `..` -> `../`, `a.b` -> `a/b`
    static std::string pyPathToSpec( std::string_view dotted )
    {
        std::string out;
        std::size_t dots = 0;
        while( dots < dotted.size() && dotted[dots] == '.' )
        {
            ++dots;
        }
        out += dots == 1 ? "./" : "";
        for( std::size_t k = 1; k < dots; ++k )
        {
            out += "../";
        }
        for( const char c : dotted.substr( dots ) )
        {
            out += c == '.' ? '/' : c;
        }
        return out;
    }

    // One import statement, Python: `import a.b as c, d` and `from a import (b as c, d)`. Only a name that holds the module object goes to `bound`:
    // `from pkg.ops import add` imports the target and binds no module.
    void readPyImport( std::string_view stmt, std::string_view importer, bool& imports, std::vector<std::string>& bound ) const
    {
        std::string clean; // no comments, no parens, one space for any run of white space
        for( std::size_t k = 0; k < stmt.size(); ++k )
        {
            if( stmt[k] == '#' )
            {
                k = std::min( stmt.find( '\n', k ), stmt.size() - 1 );
            }
            const bool ws = stmt[k] == '\n' || stmt[k] == '\t' || stmt[k] == ' ' || stmt[k] == '(' || stmt[k] == ')' || stmt[k] == '\\' || stmt[k] == '#';
            if( !ws || ( !clean.empty() && clean.back() != ' ' ) )
            {
                clean += ws ? ' ' : stmt[k];
            }
        }
        const std::string_view t = clean;
        const auto eachItem = [&]( std::string_view list, auto&& fn )
        {
            while( !list.empty() )
            {
                const std::size_t c = list.find( ',' );
                const std::string_view item = trimWs( list.substr( 0, c ) );
                const std::size_t as = item.find( " as " );
                fn( item.substr( 0, as ), as == std::string_view::npos ? std::string_view() : trimWs( item.substr( as + 4 ) ) );
                list = c == std::string_view::npos ? std::string_view() : list.substr( c + 1 );
            }
        };
        if( t.starts_with( "import " ) )
        {
            eachItem( t.substr( 7 ), [&]( std::string_view mod, std::string_view alias )
                      {
                if( specNamesTarget( pyPathToSpec( mod ), importer ) )
                {
                    imports = true;
                    const std::size_t dot = mod.rfind( '.' );
                    bound.emplace_back( !alias.empty() ? alias : dot == std::string_view::npos ? mod : mod.substr( dot + 1 ) );
                } } );
        }
        else if( const std::size_t im = t.find( " import " ); t.starts_with( "from " ) && im != std::string_view::npos )
        {
            const std::string_view from = trimWs( t.substr( 5, im - 5 ) );
            imports = imports || specNamesTarget( pyPathToSpec( from ), importer );
            eachItem( t.substr( im + 8 ), [&]( std::string_view name, std::string_view alias )
                      {
                std::string whole( from );
                whole += from.ends_with( '.' ) ? "" : ".";
                whole += name;
                if( specNamesTarget( pyPathToSpec( whole ), importer ) )
                {
                    imports = true;
                    bound.emplace_back( !alias.empty() ? alias : name );
                } } );
        }
    }

    // `, "name")` or `["name"]` right after a module: a lookup of one spelled name, which the word scan reads, so it reaches no def by a name no file spells.
    static bool literalLookup( std::string_view rest ) noexcept
    {
        if( !rest.starts_with( ',' ) && !rest.starts_with( '[' ) )
        {
            return false;
        }
        std::size_t k = 1;
        while( k < rest.size() && rest[k] == ' ' )
        {
            ++k;
        }
        if( k >= rest.size() || ( rest[k] != '"' && rest[k] != '\'' ) )
        {
            return false;
        }
        const char quote = rest[k];
        std::size_t e = k + 1;
        while( e < rest.size() && isIdent( rest[e] ) )
        {
            ++e;
        }
        return e > k + 1 && e < rest.size() && rest[e] == quote;
    }

    // A call that loads a module by a literal: `const ops = require('./ops')`, `m = import_module("pkg.ops")`, `require('./ops')[n]()`. Its result assigned binds a
    // name; used in place other than as `.name` it IS the module as a value (a destructuring `{ a } = require(..)` is neither). `import('./x')` alone is a lazy
    // load that reads the default export, so it counts only before `[` or `.then`.
    void readImportCalls( std::string_view t, std::string_view importer, bool& imports, std::vector<std::string>& bound, bool& inPlace ) const
    {
        for( const std::string_view call : kLoadCalls )
        {
            for( std::size_t p = t.find( call ); p != std::string_view::npos; p = t.find( call, p + 1 ) )
            {
                std::size_t q = p + call.size();
                while( q < t.size() && t[q] == ' ' )
                {
                    ++q;
                }
                if( q >= t.size() || ( t[q] != '\'' && t[q] != '"' && t[q] != '`' ) )
                {
                    continue;
                }
                const std::size_t qe = t.find( t[q], q + 1 );
                if( qe == std::string_view::npos )
                {
                    continue;
                }
                const std::string_view lit = t.substr( q + 1, qe - q - 1 );
                if( !specNamesTarget( syntax_ == ModuleSyntax::Python ? pyPathToSpec( lit ) : std::string( lit ), importer ) )
                {
                    continue;
                }
                imports = true;
                const std::size_t close = t.find( ')', qe );
                const std::string_view after = close == std::string_view::npos ? std::string_view() : t.substr( close + 1 );
                if( ( after.starts_with( '[' ) && !literalLookup( after ) ) || after.starts_with( ".then" ) )
                {
                    inPlace = true; // `v = require('./ops')[n]`, `p = import('./ops').then(..)`: assigned or not, the module is the value
                    continue;
                }
                if( const std::size_t eq = t.substr( 0, p ).rfind( " = " ); eq != std::string_view::npos )
                {
                    std::size_t b = eq;
                    while( b > 0 && isIdent( t[b - 1] ) )
                    {
                        --b;
                    }
                    std::string_view name = t.substr( b, eq - b );
                    // `const ops: any = await import(..)`: the annotation is a type; the name follows the declaring keyword
                    for( const std::string_view kw : { "const ", "let ", "var " } )
                    {
                        if( const std::size_t d = t.substr( 0, eq ).rfind( kw ); d != std::string_view::npos && ( d == 0 || !isIdent( t[d - 1] ) ) )
                        {
                            std::size_t e = d + kw.size();
                            while( e < eq && isIdent( t[e] ) )
                            {
                                ++e;
                            }
                            name = e > d + kw.size() ? t.substr( d + kw.size(), e - d - kw.size() ) : name;
                            break;
                        }
                    }
                    if( !name.empty() )
                    {
                        bound.emplace_back( name );
                    }
                    continue;
                }
                if( call != "import(" )
                {
                    inPlace = inPlace || !( after.empty() || after.starts_with( '.' ) || after.starts_with( ';' ) || literalLookup( after ) );
                }
            }
        }
    }

    // One import statement, JS and TS: the specifier is the line's last quoted text. `import * as ops` binds the module; a default or a named import binds a def of it.
    void readJsImport( std::string_view t, std::string_view importer, bool& imports, std::vector<std::string>& bound ) const
    {
        const std::size_t qe = t.find_last_of( "'\"" );
        if( qe == std::string_view::npos || qe == 0 )
        {
            return;
        }
        const std::size_t q = t.find_last_of( t[qe], qe - 1 );
        if( q == std::string_view::npos || !specNamesTarget( std::string( t.substr( q + 1, qe - q - 1 ) ), importer ) )
        {
            return;
        }
        imports = true;
        if( const std::size_t as = t.find( "* as " ); as != std::string_view::npos )
        {
            std::size_t e = as + 5;
            while( e < t.size() && isIdent( t[e] ) )
            {
                ++e;
            }
            bound.emplace_back( t.substr( as + 5, e - as - 5 ) );
        }
    }

    // An import statement that opens a list and closes it on a later line: where it ends, else npos. Only `from a import (`, `import {`, `import x, {`,
    // `import type {`, `export {` and `export type {` open one: `export function f() {`, `export class C {`, `export const t = {` and `export default {` are code.
    static std::size_t listCloses( std::string_view src, std::size_t lineEnd, std::string_view t ) noexcept
    {
        const std::size_t brace = t.find( '{' );
        const bool pyList = t.starts_with( "from " ) && t.contains( " import " ) && t.contains( '(' ) && !t.contains( ')' );
        const bool importList = t.starts_with( "import " ) && brace != std::string_view::npos && t.find_first_of( "(=" ) > brace;
        const bool jsList = ( importList || t.starts_with( "export {" ) || t.starts_with( "export type {" ) ) && brace != std::string_view::npos && !t.contains( '}' );
        return pyList ? src.find( ')', lineEnd ) : jsList ? src.find( '}', lineEnd )
                                                          : std::string_view::npos;
    }

    // A line that only imports or re-exports: `import ..`, `from a import ..`, `export { .. } from '..'`, `export * from '..'`, the `} from '..'` that closes a list.
    // `export const all = Object.values(ops) // from here` is code.
    static bool importOnlyLine( std::string_view t ) noexcept
    {
        const bool reExport = t.starts_with( "export {" ) || t.starts_with( "export *" ) || t.starts_with( "export type {" ) || t.starts_with( "export type *" ) || t.starts_with( "} from " );
        return t.starts_with( "import " ) || ( t.starts_with( "from " ) && t.contains( " import " ) ) || ( reExport && t.contains( " from " ) );
    }

    // Is one of `bound` a VALUE on a code line (not an import): a whole word not followed by `.name`? `ops[n]`, `getattr(ops, n)`, `Object.values(ops)`, `dir(ops)`,
    // `ops.__dict__[n]`, `run(pkg.ops)` hand the module object on, so any def of it may be reached by a name this scan never reads. The line that loads it is no use.
    static bool usesAsValue( std::string_view src, std::span<const std::string> bound, bool hashComments ) noexcept
    {
        for( std::size_t ls = 0; ls < src.size(); )
        {
            const std::size_t le = std::min( src.find( '\n', ls ), src.size() );
            const std::string_view line = src.substr( ls, le - ls );
            const std::string_view t = trimWs( line );
            if( const std::size_t close = listCloses( src, le, t ); close != std::string_view::npos )
            {
                ls = close;
                continue;
            }
            if( !importOnlyLine( t ) && !isCommentLine( src, ls, hashComments ) )
            {
                for( const std::string& n : bound )
                {
                    for( std::size_t p = line.find( n ); p != std::string_view::npos; p = line.find( n, p + 1 ) )
                    {
                        const std::size_t after = p + n.size();
                        const bool whole = ( p == 0 || !isIdent( line[p - 1] ) ) && ( after >= line.size() || !isIdent( line[after] ) );
                        std::size_t k = after;
                        while( k < line.size() && ( line[k] == ' ' || line[k] == '\t' ) )
                        {
                            ++k;
                        }
                        const std::string_view rest = line.substr( k );
                        const bool member = rest.starts_with( '.' ) && !rest.starts_with( ".__dict__" );
                        const bool quotedWord = p > 0 && after < line.size() && line[after] == line[p - 1] && ( line[after] == '"' || line[after] == '\'' );
                        const bool loader = rest.starts_with( '=' ) && std::ranges::any_of( kLoadCalls, [rest]( std::string_view c )
                                                                                            { return rest.contains( c ); } );
                        if( whole && !member && !quotedWord && !loader && !literalLookup( rest ) )
                        {
                            return true;
                        }
                    }
                }
            }
            ls = le + 1;
        }
        return false;
    }

    // Shapes one language builds or reaches names by, read once per file:
    // Rust `paste!` `[<on_ $e>]` (a literal stem joined to a macro variable: prefix, suffix or inner rows; all literal: the joined name);
    // Go `p.Lookup(n)` with a computed name in a file that imports "plugin" (any exported def of a `package main` may be the plugin symbol);
    // C and C++ `#include "t.h"` / `#import <x/t.h>` of a target header by its file name.
    void noteLanguageShapes( std::string_view path, std::string_view src, bool isTest, bool isTarget )
    {
        if( path.ends_with( ".rs" ) && !isTest )
        {
            for( std::size_t p = src.find( "[<" ); p != std::string_view::npos; p = src.find( "[<", p + 2 ) )
            {
                const std::size_t e = src.find( ">]", p + 2 );
                const std::size_t nl = src.find( '\n', p );
                if( e != std::string_view::npos && ( nl == std::string_view::npos || e < nl ) )
                {
                    pasteGroup( src.substr( p + 2, e - p - 2 ) );
                }
            }
        }
        if( path.ends_with( ".go" ) && !isTest && !pluginLookup_ && src.contains( "\"plugin\"" ) )
        {
            for( std::size_t p = src.find( ".Lookup(" ); p != std::string_view::npos && !pluginLookup_; p = src.find( ".Lookup(", p + 1 ) )
            {
                std::size_t k = p + 8;
                while( k < src.size() && src[k] == ' ' )
                {
                    ++k;
                }
                pluginLookup_ = k < src.size() && src[k] != '"' && src[k] != '`';
            }
        }
        if( !headerNames_.empty() && !isTarget && !headerIncluded_ )
        {
            headerIncluded_ = includesHeader( src );
        }
    }

    // `#include "zz.h"`, `# include <lib/zz.h>`, `#import "zz.h"`: a target header named by its file name (a same-named header elsewhere counts too: a floor on
    // the hedge, not a proof)
    bool includesHeader( std::string_view src ) const noexcept
    {
        for( std::size_t p = src.find( '#' ); p != std::string_view::npos; p = src.find( '#', p + 1 ) )
        {
            std::size_t k = p + 1;
            while( k < src.size() && ( src[k] == ' ' || src[k] == '\t' ) )
            {
                ++k;
            }
            const std::string_view rest = src.substr( k );
            if( !rest.starts_with( "include" ) && !rest.starts_with( "import" ) )
            {
                continue;
            }
            const std::size_t le = std::min( rest.find( '\n' ), rest.size() );
            const std::string_view line = rest.substr( 0, le );
            const std::size_t open = line.find_first_of( "\"<" );
            const std::size_t close = open == std::string_view::npos ? open : line.find_first_of( "\">", open + 1 );
            if( close == std::string_view::npos )
            {
                continue;
            }
            const std::string_view spec = line.substr( open + 1, close - open - 1 );
            const std::size_t sl = spec.rfind( '/' );
            const std::string_view base = sl == std::string_view::npos ? spec : spec.substr( sl + 1 );
            if( std::ranges::contains( headerNames_, base ) )
            {
                return true;
            }
        }
        return false;
    }

    // One `[< .. >]` group of paste: literal words and `$var` pieces. A literal beside a variable is a prefix, a suffix or an inner part of the built name.
    void pasteGroup( std::string_view g ) noexcept
    {
        std::vector<std::string_view> parts;
        for( std::size_t k = 0; k < g.size(); )
        {
            if( g[k] == ' ' || g[k] == '\t' )
            {
                ++k;
                continue;
            }
            std::size_t e = k;
            while( e < g.size() && g[e] != ' ' && g[e] != '\t' )
            {
                ++e;
            }
            parts.push_back( g.substr( k, e - k ) );
            k = e;
        }
        const auto literal = []( std::string_view w ) noexcept
        { return !w.empty() && std::ranges::all_of( w, []( char c ) noexcept
                                                    { return c != '$' && isIdent( c ); } ); };
        if( std::ranges::all_of( parts, literal ) )
        {
            std::string joined;
            for( const std::string_view w : parts )
            {
                joined += w;
            }
            if( !joined.empty() )
            {
                markPrefixRows( joined ); // every piece literal: the exact name the word scan never reads
            }
            return;
        }
        for( std::size_t k = 0; k < parts.size(); ++k )
        {
            if( !literal( parts[k] ) || !stemReads( parts[k].size(), false ) )
            {
                continue;
            }
            if( k == 0 )
            {
                markPrefixRows( parts[k] );
            }
            else if( k + 1 == parts.size() )
            {
                markSuffixRows( parts[k] );
            }
            else
            {
                markInnerRows( parts[k] );
            }
        }
    }

    // Does the target reach its own defs by a computed name? `globals()[n]`, `vars()`, `getattr(sys.modules[__name__], n)`, `import_module(__name__)`,
    // `module.exports[n]`, `exports[n]`: any def of it may be called by a name no file spells. A literal key (`globals()["x"]`) is a name the word scan reads.
    static bool selfDispatch( std::string_view src ) noexcept
    {
        static constexpr std::array<std::string_view, 4> kSelf = { "globals()", "vars()", "locals()", "exports[" };
        for( const std::string_view w : kSelf )
        {
            for( std::size_t p = src.find( w ); p != std::string_view::npos; p = src.find( w, p + 1 ) )
            {
                const bool wordStart = p == 0 || !isIdent( src[p - 1] );
                const std::string_view rest = src.substr( p + w.size() - ( w.ends_with( '[' ) ? 1 : 0 ) );
                if( wordStart && !literalLookup( rest ) )
                {
                    return true;
                }
            }
        }
        // `sys.modules[__name__]`, `sys.modules.get(__name__)`, `import_module(__name__)`, `__import__(__name__)` on one line
        for( std::size_t p = src.find( "__name__" ); p != std::string_view::npos; p = src.find( "__name__", p + 1 ) )
        {
            const std::size_t ls = src.rfind( '\n', p );
            const std::size_t le = src.find( '\n', p );
            const std::string_view line = src.substr( ls == std::string_view::npos ? 0 : ls + 1, le == std::string_view::npos ? std::string_view::npos : le - ( ls == std::string_view::npos ? 0 : ls + 1 ) );
            if( line.contains( "sys.modules" ) || line.contains( "import_module(" ) || line.contains( "__import__(" ) )
            {
                return true;
            }
        }
        return false;
    }

    // What a file says about the target as a MODULE: does a non-test file import it, and does a non-test one hand the module object around instead of naming
    // a def of it. The target itself (`self`) never counts as its own importer; its self-dispatch and `import * as me from './self'` do hand the module on.
    void noteImports( std::uint32_t fileId, std::string_view path, std::string_view src, bool isTest, bool hashComments, bool self )
    {
        if( self && !moduleAsValue_ && selfDispatch( src ) )
        {
            moduleAsValue_ = true;
            return;
        }
        if( !namesTargetModule( fileId, src ) )
        {
            return;
        }
        bool imports = false;
        bool inPlace = false;
        std::vector<std::string> bound;
        const bool py = syntax_ == ModuleSyntax::Python;
        for( std::size_t ls = 0; ls < src.size(); )
        {
            const std::size_t le = std::min( src.find( '\n', ls ), src.size() );
            const std::string_view t = trimWs( src.substr( ls, le - ls ) );
            const std::size_t lineAt = ls;
            ls = le + 1;
            const bool head = t.starts_with( "import " ) || t.starts_with( "from " ) || t.starts_with( "export " ) || t.starts_with( "} from" );
            const bool loads = std::ranges::any_of( kLoadCalls, [t]( std::string_view c )
                                                    { return t.contains( c ); } );
            if( ( !head && !loads ) || isCommentLine( src, lineAt, hashComments ) )
            {
                continue;
            }
            std::string_view stmt = t;
            if( const std::size_t close = py ? listCloses( src, le, t ) : std::string_view::npos; close != std::string_view::npos )
            {
                stmt = src.substr( lineAt, close - lineAt );
                ls = close + 1;
            }
            if( head && py )
            {
                readPyImport( trimWs( stmt ), path, imports, bound );
            }
            else if( head )
            {
                readJsImport( t, path, imports, bound );
            }
            if( loads )
            {
                readImportCalls( t, path, imports, bound, inPlace );
            }
        }
        importsTarget_ = importsTarget_ || ( imports && !isTest && !self );
        if( ( !isTest || self ) && !moduleAsValue_ && imports )
        {
            std::erase_if( bound, []( const std::string& n )
                           { return n.empty(); } );
            moduleAsValue_ = inPlace || usesAsValue( src, bound, hashComments );
        }
    }

    // a stem builds a NAME only where a lookup that takes one is near, when the stem is as short as two bytes; a longer one is a name's start anywhere
    static bool nearDynamicLookup( std::string_view src, std::size_t at ) noexcept
    {
        std::size_t b = at;
        for( int up = 0; up < 3 && b > 0; ++up )
        {
            const std::size_t nl = src.rfind( '\n', b - 1 );
            b = nl == std::string_view::npos ? 0 : nl;
        }
        std::size_t e = at;
        for( int down = 0; down < 4 && e != std::string_view::npos; ++down )
        {
            e = src.find( '\n', e + 1 );
        }
        const std::string_view near = src.substr( b, e == std::string_view::npos ? std::string_view::npos : e - b );
        static constexpr std::array<std::string_view, 15> kLookups = { "globals()", "locals()", "vars(", "import_module(", "__import__(", "sys.modules", "dlsym(", "GetProcAddress(", "eval(",
                                                                       "getattr(", "hasattr(", "__getattribute__", "MethodByName(", "FieldByName(", ".send(" };
        return ( at > 0 && src[at - 1] == '[' ) || near.contains( "Reflect.get(" ) || std::ranges::any_of( kLookups, [&]( std::string_view w )
                                                                                                           { return near.contains( w ); } );
    }

    // A stem of 3 bytes or more joined to anything computed names a def it could be, in any non-test file; a 2-byte stem names too much unless a lookup is beside it.
    static bool stemReads( std::size_t len, bool lookupNear ) noexcept
    {
        return len >= kForUnusedMinPrefix || ( len >= kForUnusedMinStem && lookupNear );
    }

    void markPrefixRows( std::string_view prefix ) noexcept
    {
        for( auto it = rw::sortutil::lowerBound( names_, prefix, sortutil::svLess ); it != names_.end() && it->starts_with( prefix ); ++it )
        {
            rows_[std::size_t( it - names_.begin() )].why |= kWhyBuilt;
        }
    }

    void markInnerRows( std::string_view mid ) noexcept
    {
        for( std::size_t k = 0; k < names_.size(); ++k )
        {
            if( names_[k].contains( mid ) )
            {
                rows_[k].why |= kWhyBuilt;
            }
        }
    }

    void markSuffixRows( std::string_view tail ) noexcept
    {
        for( std::size_t k = 0; k < names_.size(); ++k )
        {
            if( names_[k].ends_with( tail ) )
            {
                rows_[k].why |= kWhyBuilt;
            }
        }
    }

    // `"render" + kind`, `.concat(` : the literal is joined to something computed
    static bool joinedAfter( std::string_view src, std::size_t pos ) noexcept
    {
        while( pos < src.size() && ( src[pos] == ' ' || src[pos] == '\t' ) )
        {
            ++pos;
        }
        return pos < src.size() && ( ( src[pos] == '+' && ( pos + 1 >= src.size() || src[pos + 1] != '+' ) ) || src.substr( pos ).starts_with( ".concat(" ) );
    }

    static bool joinedBefore( std::string_view src, std::size_t pos ) noexcept
    {
        while( pos > 0 && ( src[pos - 1] == ' ' || src[pos - 1] == '\t' ) )
        {
            --pos;
        }
        return pos > 0 && src[pos - 1] == '+' && ( pos < 2 || src[pos - 2] != '+' );
    }

    // The text after a computed hole in a literal is a built name's TAIL: `f"{kind}_handler"`, `` `${k}Handler` ``, `"%s_cb" % k`.
    void markHoleTail( std::size_t holeAt, std::string_view src, std::size_t quoteAt ) noexcept
    {
        std::size_t k = holeAt;
        if( src[k] == '$' && k + 1 < src.size() && src[k + 1] == '{' )
        {
            ++k;
        }
        if( src[k] == '{' )
        {
            const std::size_t close = src.find( '}', k );
            const std::size_t nl = src.find( '\n', k );
            if( close == std::string_view::npos || ( nl != std::string_view::npos && nl < close ) )
            {
                return;
            }
            k = close + 1;
        }
        else if( src[k] == '%' && k + 1 < src.size() && std::isalpha( static_cast<unsigned char>( src[k + 1] ) ) != 0 )
        {
            k += 2;
        }
        else
        {
            return;
        }
        std::size_t t = k;
        while( t < src.size() && isIdent( src[t] ) && !( src[t] == '$' && t + 1 < src.size() && src[t + 1] == '{' ) )
        {
            ++t;
        }
        const std::string_view tail = src.substr( k, t - k );
        if( !stemReads( tail.size(), nearDynamicLookup( src, quoteAt ) ) )
        {
            return;
        }
        if( t < src.size() && ( src[t] == '{' || src[t] == '%' || src.substr( t ).starts_with( "${" ) ) ) // `f"{a}_mid_{b}"`: the text sits anywhere inside the name
        {
            markInnerRows( tail );
        }
        else
        {
            markSuffixRows( tail );
        }
    }

    // a literal that is a name (string), or that opens or ends with a stem a built name could extend (built-name). Returns where the scan resumes:
    // past the identifier run; a quote that opens no such run moves one byte, so the words of the string's text still read as words.
    std::size_t quoted( std::size_t at, std::string_view src, std::uint32_t fileId, std::uint32_t lineNo ) noexcept
    {
        const char q = src[at];
        std::size_t e = at + 1;
        while( e < src.size() && isIdent( src[e] ) && !( src[e] == '$' && e + 1 < src.size() && src[e + 1] == '{' ) ) // `${` opens a hole: its `$` is no name byte
        {
            ++e;
        }
        const std::string_view lit = src.substr( at + 1, e - at - 1 );
        if( e >= src.size() )
        {
            return at + 1;
        }
        if( lit.empty() )
        {
            markHoleTail( e, src, at );
            return at + 1;
        }
        const char close = src[e];
        if( close == q )
        {
            if( Row* r = find( lit ); r != nullptr && rw::sortutil::binarySearch( r->ownLines, ( std::uint64_t( fileId ) << 32 ) | lineNo ) )
            {
                // `T = TypeVar("T")`: the def's own line naming itself is no use of it
            }
            else if( r != nullptr )
            {
                r->why |= kWhyString;
                ++r->strings;
                noteSite( r->at, fileId, lineNo );
            }
            else
            {
                const bool after = joinedAfter( src, e + 1 );
                const bool before = joinedBefore( src, at );
                if( lit.back() == '_' || after || before )
                {
                    const bool reads = stemReads( lit.size(), nearDynamicLookup( src, at ) );
                    if( reads && ( lit.back() == '_' || after ) )
                    {
                        markPrefixRows( lit );
                    }
                    if( reads && before )
                    {
                        markSuffixRows( lit );
                    }
                }
            }
            return e + 1;
        }
        if( close == '{' || close == '%' || ( close == '$' && q == '`' ) )
        {
            if( stemReads( lit.size(), nearDynamicLookup( src, at ) ) )
            {
                markPrefixRows( lit );
            }
            markHoleTail( e, src, at );
        }
        return at + 1;
    }

    // `import(`./routes/${n}`)`, `import_module("pkg.plugins." + n)`: a computed module name under a literal directory. Every def of a target under that directory
    // may be reached by the member lookup that follows, so the table reads built-name. A fully computed name (no literal head) names no directory and is not read.
    void dynamicImport( std::size_t open, std::string_view src ) noexcept
    {
        std::size_t k = open + 1;
        while( k < src.size() && ( src[k] == ' ' || src[k] == '\t' ) )
        {
            ++k;
        }
        for( int pre = 0; pre < 3 && k < src.size() && ( src[k] == 'f' || src[k] == 'r' || src[k] == 'b' ); ++pre )
        {
            ++k;
        }
        if( k >= src.size() || ( src[k] != '"' && src[k] != '\'' && src[k] != '`' ) )
        {
            return;
        }
        const char q = src[k++];
        std::string lit;
        bool computed = false;
        for( ; k < src.size() && src[k] != q && src[k] != '\n'; ++k )
        {
            if( src[k] == '{' || src[k] == '%' || ( src[k] == '$' && k + 1 < src.size() && src[k + 1] == '{' ) )
            {
                computed = true;
                break;
            }
            lit += src[k];
        }
        if( !computed && ( k >= src.size() || src[k] != q || !joinedAfter( src, k + 1 ) ) )
        {
            return; // a whole literal: the import graph already follows it
        }
        if( lit.find( '/' ) == std::string::npos )
        {
            std::ranges::replace( lit, '.', '/' );
        }
        while( lit.starts_with( "./" ) || lit.starts_with( "../" ) )
        {
            lit.erase( 0, lit.find( '/' ) + 1 );
        }
        if( lit.empty() )
        {
            return;
        }
        for( const std::string& m : modules_ )
        {
            const std::size_t p = m.find( lit );
            if( p != std::string::npos && ( p == 0 || m[p - 1] == '/' ) )
            {
                dynamicDir_ = true;
            }
        }
    }

    // words that say something about the whole tree: dynamic imports, class-registration hooks
    void noteHook( std::string_view word, std::size_t end, std::string_view src ) noexcept
    {
        if( word == "__init_subclass__" || word == "__subclasses__" || word == "metaclass" )
        {
            registryHook_ = true;
        }
        else if( end < src.size() && src[end] == '(' && ( word == "import" || word == "import_module" || word == "__import__" || word == "require" ) )
        {
            dynamicImport( end, src );
        }
    }

    void pasted( std::size_t at, std::string_view src ) noexcept
    {
        std::size_t b = at;
        while( b > 0 && isIdent( src[b - 1] ) )
        {
            --b;
        }
        if( const std::string_view head = src.substr( b, at - b ); stemReads( head.size(), false ) )
        {
            markPrefixRows( head );
        }
        std::size_t e = at + 2;
        while( e < src.size() && isIdent( src[e] ) )
        {
            ++e;
        }
        if( const std::string_view tail = src.substr( at + 2, e - at - 2 ); stemReads( tail.size(), false ) )
        {
            markSuffixRows( tail );
        }
    }

    void hit( Row& r, std::uint32_t fileId, std::uint32_t lineNo, std::string_view line, std::size_t col, bool isTest, bool isTarget, bool cFamily, bool manifest ) noexcept
    {
        if( manifest )
        {
            r.why |= kWhyManifest;
            return;
        }
        if( cFamily && isPrototypeLine( line, col, r.name.size() ) )
        {
            ++r.decls;
            return;
        }
        if( isTest )
        {
            ++r.tests;
            noteSite( r.testAt, fileId, lineNo );
            return;
        }
        if( isTarget )
        {
            ++r.sameText;
            return;
        }
        if( isImportLine( line ) )
        {
            ++r.imports;
        }
        else
        {
            ++r.text;
        }
        noteSite( r.at, fileId, lineNo );
    }

    std::span<Row> rows_;
    std::span<const std::uint32_t> targets_;
    std::vector<std::uint8_t> first2_;
    std::array<std::uint8_t, 256> single_ {};
    std::vector<std::string_view> names_;
    std::vector<std::string> modules_; // the target files' paths without extension: what a computed import's literal head is matched against
    std::vector<std::string> stems_; // the names the target files are imported by
    std::vector<std::string> sameStem_; // other indexed modules of the target's syntax with one of its stems
    std::uint32_t mentionFile_ = ~std::uint32_t( 0 );
    bool mentionVal_ = false;
    bool dynamicDir_ = false;
    bool registryHook_ = false;
    bool pluginLookup_ = false; // a Go file that imports "plugin" looks a symbol up by a computed name
    bool headerIncluded_ = false; // some file `#include`s a target header by its file name
    std::vector<std::string> headerNames_; // the file names of the target's C and C++ headers
    bool importsTarget_ = false; // some non-test file other than the target holds an import line that names the target's module and no other indexed one
    bool moduleAsValue_ = false; // a non-test file that imports it hands the module object around: `ops[n]()`, `getattr(ops, n)`, `Object.values(ops)`
    ModuleSyntax syntax_ = ModuleSyntax::None;
};

// `export * from "./x"`, `from x import *`, `pub use x::*`: the stem right beside the star, in any non-test file
// `export * from`, `export * as ns from`, `export type * from`
inline bool isExportStar( std::string_view t ) noexcept
{
    static constexpr std::array<std::string_view, 2> kHeads = { "export *", "export type *" };
    return opensWithAny( t, kHeads );
}

inline bool lineStarExportsStem( std::string_view line, std::string_view stem, Lang lang ) noexcept
{
    const std::string_view t = trimWs( line );
    const auto holdsStem = [&]( std::string_view hay )
    {
        for( std::size_t p = hay.find( stem ); p != std::string_view::npos; p = hay.find( stem, p + 1 ) )
        {
            const bool leftOk = p == 0 || !isIdent( hay[p - 1] );
            const bool rightOk = p + stem.size() >= hay.size() || !isIdent( hay[p + stem.size()] );
            if( leftOk && rightOk )
            {
                return true;
            }
        }
        return false;
    };
    if( isExportStar( t ) )
    {
        return std::ranges::contains( kJsFamilyLangs, lang ) && holdsStem( t );
    }
    if( t.starts_with( "from " ) && t.ends_with( "import *" ) )
    {
        return std::to_underlying( lang ) == std::to_underlying( Lang::Python ) && holdsStem( t );
    }
    if( ( t.starts_with( "pub use " ) || t.starts_with( "pub(crate) use " ) ) && t.find( "::*" ) != std::string_view::npos )
    {
        return std::to_underlying( lang ) == std::to_underlying( Lang::Rust ) && holdsStem( t );
    }
    return false;
}

inline bool fileIsStarExported( std::string_view rel, Lang lang, std::uint32_t self, std::span<const std::string> texts, std::span<const std::uint32_t> ids )
{
    std::string_view stem = stemOf( rel );
    if( stem == "index" || stem == "__init__" || stem == "mod" )
    {
        const std::string_view dir = rel.substr( 0, rel.rfind( '/' ) == std::string_view::npos ? 0 : rel.rfind( '/' ) );
        stem = mention_detail::baseNameOf( dir );
    }
    for( std::size_t k = 0; k < texts.size(); ++k )
    {
        if( ids[k] != self && lineStarExportsStem( texts[k], stem, lang ) )
        {
            return true;
        }
    }
    return false;
}

// the star-export lines of a file, kept while the one pass reads it
inline void collectStarLines( std::string_view src, std::uint32_t fileId, std::vector<std::string>& texts, std::vector<std::uint32_t>& ids )
{
    for( std::size_t p = src.find( '*' ); p != std::string_view::npos; p = src.find( '*', p + 1 ) )
    {
        const std::size_t ls = lineStartOf( src, p );
        const std::size_t le = src.find( '\n', p );
        const std::string_view line = src.substr( ls, le == std::string_view::npos ? std::string_view::npos : le - ls );
        const std::string_view t = trimWs( line );
        if( isExportStar( t ) || ( t.starts_with( "from " ) && t.ends_with( "import *" ) ) || ( ( t.starts_with( "pub use " ) || t.starts_with( "pub(crate) use " ) ) && t.find( "::*" ) != std::string_view::npos ) )
        {
            texts.emplace_back( t );
            ids.push_back( fileId );
        }
        if( le == std::string_view::npos )
        {
            break;
        }
        p = le;
    }
}

// the build and package files on the way from the file up to the root: a name in one is a `[project.scripts]`, a `bin`, a linker list
inline std::vector<std::string> manifestsAbove( std::string_view diskAbs, std::string_view rel )
{
    static constexpr std::array<std::string_view, 10> kManifests = { "pyproject.toml", "setup.cfg", "setup.py", "package.json", "Cargo.toml", "CMakeLists.txt", "Makefile", "Makefile.am", "BUILD", "BUILD.bazel" };
    std::vector<std::string> out;
    if( !diskAbs.ends_with( rel ) )
    {
        return out;
    }
    const std::string root( diskAbs.substr( 0, diskAbs.size() - rel.size() ) );
    std::string_view dir = rel;
    while( true )
    {
        const std::size_t sl = dir.rfind( '/' );
        dir = sl == std::string_view::npos ? std::string_view {} : dir.substr( 0, sl );
        for( const std::string_view m : kManifests )
        {
            out.push_back( root + ( dir.empty() ? std::string() : std::string( dir ) + "/" ) + std::string( m ) );
        }
        if( dir.empty() )
        {
            break;
        }
    }
    return out;
}

// The one read of this lane's scan: every indexed file, every unindexed text file and every manifest comes through here.
inline std::optional<std::string> readText( const std::string& path )
{
    return docparse::detail::readWholeFile( path );
}

// An unindexed file in ONE open: binstale::looksBinary's sniff (a NUL in the first 8000 bytes) on the first bytes read, then the whole file
// as readText reads it. binary: a NUL was found and nothing more is read; bytes nullopt otherwise: it could not be opened or read in full.
struct SniffedText
{
    std::optional<std::string> bytes;
    bool binary = false;
};
inline SniffedText readTextUnlessBinary( const std::string& path )
{
    OwnedFile fp = openOwnedFile( path.c_str(), "rb" );
    if( !fp )
    {
        return {};
    }
    std::array<char, 8000> head; // binstale::looksBinary's window
    const std::size_t n = std::fread( head.data(), 1, head.size(), fp.file );
    if( std::memchr( head.data(), '\0', n ) != nullptr )
    {
        return { std::nullopt, true };
    }
    std::optional<std::string> out = docparse::detail::readAllOfStream( fp.file );
    if( !fp.close() )
    {
        return {};
    }
    return { std::move( out ), false };
}

// A `[lib]` table header on its own line (comments and spacing allowed): `[lib]`, `[ lib ]`.
inline bool cargoHasLib( std::string_view toml ) noexcept
{
    for( std::size_t ls = 0; ls < toml.size(); )
    {
        const std::size_t le = std::min( toml.find( '\n', ls ), toml.size() );
        std::string_view t = trimWs( toml.substr( ls, le - ls ) );
        ls = le + 1;
        if( !t.starts_with( '[' ) || t.starts_with( "[[" ) )
        {
            continue;
        }
        t = trimWs( t.substr( 1, t.find( ']' ) == std::string_view::npos ? std::string_view::npos : t.find( ']' ) - 1 ) );
        if( t == "lib" )
        {
            return true;
        }
    }
    return false;
}

// a `pub` def in a crate with a library target (src/lib.rs or a `[lib]` table): consumers outside the tree may use it. An unreadable Cargo.toml hedges.
inline bool inRustLibCrate( std::string_view diskAbs )
{
    namespace fs = std::filesystem;
    std::string dir( diskAbs );
    std::error_code ec;
    for( std::size_t sl = dir.rfind( '/' ); sl != std::string::npos && sl > 0; sl = dir.rfind( '/' ) )
    {
        dir.resize( sl );
        if( fs::is_regular_file( dir + "/Cargo.toml", ec ) )
        {
            // a `[lib]` table names a library target wherever its `path` points; else Cargo's default src/lib.rs
            const std::optional<std::string> toml = readText( dir + "/Cargo.toml" );
            return fs::is_regular_file( dir + "/src/lib.rs", ec ) || !toml || cargoHasLib( *toml );
        }
    }
    return false;
}

// A package.json that publishes something: a main, module, exports, types or bin, or a name and a version (npm's default entry), and not `"private": true`. Its exported defs have consumers outside the tree.
inline bool packageJsonPublishes( std::string_view json ) noexcept
{
    if( const std::size_t p = json.find( "\"private\"" ); p != std::string_view::npos )
    {
        std::size_t k = p + 9;
        while( k < json.size() && ( json[k] == ' ' || json[k] == ':' || json[k] == '\t' || json[k] == '\n' || json[k] == '\r' ) )
        {
            ++k;
        }
        if( json.substr( k ).starts_with( "true" ) )
        {
            return false;
        }
    }
    static constexpr std::array<std::string_view, 6> kKeys = { "\"main\"", "\"module\"", "\"exports\"", "\"types\"", "\"typings\"", "\"bin\"" };
    // npm publishes any package with a name and a version; with no main its entry is index.js
    return std::ranges::any_of( kKeys, [json]( std::string_view k )
                                { return json.contains( k ); } ) ||
           ( json.contains( "\"name\"" ) && json.contains( "\"version\"" ) );
}

// A pyproject.toml that builds a distribution: a [project] or [tool.poetry] table, or a [build-system].
inline bool pyprojectBuilds( std::string_view toml ) noexcept
{
    static constexpr std::array<std::string_view, 3> kTables = { "[project]", "[tool.poetry]", "[build-system]" };
    return std::ranges::any_of( kTables, [toml]( std::string_view t )
                                { return toml.contains( t ); } );
}

// A Python module path with a private component (`_impl/`, `_compat.py`) is not a public surface; `__init__` and `__main__` are.
inline bool pythonModulePrivate( std::string_view rel ) noexcept
{
    for( std::size_t p = 0; p < rel.size(); )
    {
        const std::size_t sl = rel.find( '/', p );
        const std::string_view part = rel.substr( p, sl == std::string_view::npos ? std::string_view::npos : sl - p );
        if( part.starts_with( '_' ) && !part.starts_with( "__init__" ) && !part.starts_with( "__main__" ) )
        {
            return true;
        }
        if( sl == std::string_view::npos )
        {
            break;
        }
        p = sl + 1;
    }
    return false;
}

// The text files under the root that the index did not take (a .vue, a Procfile, vendor/, dist/, a file over the size limit), read once each. A caller can sit in
// any of them, so the scan reads them all. `unseen` counts what it could not read or was too large to read: those make every claim of absence `unknown`, and
// `unseen_by=` on the block says which limit fired. A binary is no text: it is sniffed first and counts toward no cap.
enum class UnseenBy : std::uint8_t
{
    BigFile, // a text file over kForUnusedExtraFileBytes
    OverTotal, // the answer's text budget kForUnusedExtraBytes was spent
    OverFiles, // more than kForUnusedExtraFiles files
    NoRead, // a file could not be opened, sized or read
    NoWalk // a directory could not be entered, or there is no single root to walk
};
inline constexpr std::array<std::string_view, 5> kUnseenByWords = { "size", "total", "files", "read", "walk" };

struct ExtraFiles
{
    std::vector<std::string> paths; // root-relative, by extra id: an id of ing.files.size() + k is paths[k]
    std::array<std::size_t, kUnseenByWords.size()> by {};
    void miss( UnseenBy why ) noexcept { ++by[std::to_underlying( why )]; }
    std::size_t unseen() const noexcept { return std::ranges::fold_left( by, std::size_t( 0 ), std::plus<>() ); }
};

template<class Visit>
inline void walkUnindexed( const IngestResult& ing, ExtraFiles& st, Visit&& visit )
{
    namespace fs = std::filesystem;
    if( ing.crawlRoot.empty() )
    {
        st.miss( UnseenBy::NoWalk ); // a merged multi-root index: no one root to walk
        return;
    }
    std::vector<std::string_view> indexed;
    indexed.reserve( ing.files.size() );
    for( std::uint32_t k = 0; k < ing.files.size(); ++k )
    {
        indexed.push_back( rootRelPath( ing, k ) );
    }
    std::ranges::sort( indexed, sortutil::svLess );
    std::error_code ec;
    fs::recursive_directory_iterator it( ing.crawlRoot, fs::directory_options::none, ec ); // a directory that cannot be entered is an error to count, not to skip
    if( ec )
    {
        st.miss( UnseenBy::NoWalk );
        return;
    }
    const fs::recursive_directory_iterator end;
    std::size_t visited = 0;
    std::size_t bytes = 0;
    // A directory that cannot be entered ends this iterator with an error, in both standard libraries. That one count is enough: any unseen file makes every claim of
    // absence `unknown`, so the entries it would have gone on to read could only add evidence to a hedge already printed.
    for( ; it != end && !ec; it.increment( ec ) )
    {
        const fs::file_status ls = it->symlink_status( ec );
        if( ec )
        {
            ec.clear();
            st.miss( UnseenBy::NoRead );
            continue;
        }
        if( fs::is_directory( ls ) )
        {
            if( it->path().filename() == ".git" )
            {
                it.disable_recursion_pending();
            }
            continue;
        }
        if( !fs::is_regular_file( ls ) ) // a symlink, FIFO, socket or device is never opened
        {
            continue;
        }
        if( ++visited > kForUnusedExtraFiles )
        {
            st.miss( UnseenBy::OverFiles );
            break;
        }
        const std::string rel = it->path().lexically_relative( ing.crawlRoot ).generic_string();
        if( rw::sortutil::binarySearch( indexed, std::string_view( rel ), sortutil::svLess ) )
        {
            continue;
        }
        const std::uintmax_t size = it->file_size( ec );
        if( ec )
        {
            ec.clear();
            st.miss( UnseenBy::NoRead );
            continue;
        }
        if( size == 0 )
        {
            continue;
        }
        // a binary holds no caller a text scan could read, whatever its size: a file over a cap is only sniffed, any other is read once
        if( size > kForUnusedExtraFileBytes || bytes + size > kForUnusedExtraBytes )
        {
            if( !binstale::looksBinary( it->path().string() ) )
            {
                st.miss( size > kForUnusedExtraFileBytes ? UnseenBy::BigFile : UnseenBy::OverTotal );
            }
            continue;
        }
        const SniffedText sniffed = readTextUnlessBinary( it->path().string() );
        if( sniffed.binary )
        {
            continue;
        }
        const std::optional<std::string>& data = sniffed.bytes;
        if( !data )
        {
            st.miss( UnseenBy::NoRead );
            continue;
        }
        bytes += data->size();
        visit( rel, *data );
    }
    if( ec )
    {
        st.miss( UnseenBy::NoWalk );
    }
}

inline std::string_view verdictOf( const Row& r ) noexcept
{
    if( r.outPlain > 0 || r.top || r.viaFile )
    {
        return "used";
    }
    if( r.why != 0 )
    {
        return "unknown";
    }
    if( r.inFile > 0 || r.sameText > 0 )
    {
        return "file-only";
    }
    return r.tests > 0 ? "test-only" : "unused";
}

inline int verdictRank( std::string_view v ) noexcept
{
    return v == "unused" ? 0 : v == "test-only" ? 1
                           : v == "file-only"   ? 2
                           : v == "unknown"     ? 3
                                                : 4;
}

// A C/C++ header and its source are one surface: `quoteString.h` declares what `quoteString.cpp` defines, so the table reads both.
inline std::vector<std::uint32_t> pairedFiles( const IngestResult& ing, std::uint32_t f )
{
    std::vector<std::uint32_t> out { f };
    const std::string_view rel = rootRelPath( ing, f );
    static constexpr std::array<std::string_view, 7> kExts = { ".h", ".hpp", ".hh", ".c", ".cc", ".cpp", ".cxx" };
    const auto isC = []( std::string_view p )
    { return std::ranges::any_of( kExts, [&]( std::string_view e )
                                  { return p.ends_with( e ); } ); };
    if( !isC( rel ) )
    {
        return out;
    }
    const std::string_view stem = stemOf( rel );
    for( std::uint32_t k = 0; k < ing.files.size(); ++k )
    {
        const std::string_view other = rootRelPath( ing, k );
        if( k != f && isC( other ) && stemOf( other ) == stem )
        {
            out.push_back( k );
        }
    }
    if( out.size() != 2 ) // the same stem three times over is no pair
    {
        out.resize( 1 );
    }
    return out;
}

// One file's rows, the evidence read off the graph, then the scan, then the in-file chain.
struct FileTable
{
    std::uint32_t file = 0;
    std::vector<Row> rows; // by name
    std::vector<std::uint32_t> pair; // the named file, and its C/C++ other half when it has one
    std::size_t privateDefs = 0;
    bool unread = false;
    bool servedLanguage = true;
};

// the caller's edge to `id` is one of several to same-named defs: the resolver did not pick, so it proves neither
inline bool callSplitOverNamesakes( const IngestResult& ing, const Graph& g, NodeId caller, NodeId id ) noexcept
{
    if( std::size_t( caller ) + 1 >= g.outOff.size() )
    {
        return false;
    }
    const std::string_view name = ing.symbols[id].name;
    for( std::uint32_t k = g.outOff[caller]; k < g.outOff[caller + 1]; ++k )
    {
        const NodeId other = g.outTargets[k];
        if( other != id && other < ing.symbols.size() && ing.symbols[other].name == name )
        {
            return true;
        }
    }
    return false;
}

// The names a JS/TS file exports as its default, which importers call by anything: `export default function f`, `export default f`, `module.exports = f`,
// `export { f as default }`.
inline std::vector<std::string_view> defaultExportedNames( std::string_view src )
{
    constexpr std::array<std::string_view, 10> kSkip = { "async", "function", "class", "abstract", "interface", "enum", "const", "let", "var", "type" };
    std::vector<std::string_view> out;
    for( std::size_t ls = 0; ls < src.size(); )
    {
        const std::size_t le = std::min( src.find( '\n', ls ), src.size() );
        std::string_view t = trimWs( src.substr( ls, le - ls ) );
        ls = le + 1;
        if( const std::size_t as = t.find( " as default" ); as != std::string_view::npos ) // `export { f as default }`, one line or several
        {
            std::size_t b = as;
            while( b > 0 && isIdent( t[b - 1] ) )
            {
                --b;
            }
            out.push_back( t.substr( b, as - b ) );
            continue;
        }
        if( t.starts_with( "export default " ) )
        {
            t.remove_prefix( 15 );
        }
        else if( t.starts_with( "module.exports = " ) )
        {
            t.remove_prefix( 17 );
        }
        else if( t.starts_with( "exports.default = " ) )
        {
            t.remove_prefix( 18 );
        }
        else
        {
            continue;
        }
        for( bool more = true; more; )
        {
            more = false;
            t = trimWs( t );
            if( t.starts_with( '*' ) )
            {
                t.remove_prefix( 1 );
                more = true;
                continue;
            }
            std::size_t e = 0;
            while( e < t.size() && isIdent( t[e] ) )
            {
                ++e;
            }
            if( std::ranges::contains( kSkip, t.substr( 0, e ) ) )
            {
                t.remove_prefix( e );
                more = true;
            }
            else if( e > 0 )
            {
                out.push_back( t.substr( 0, e ) );
            }
        }
    }
    return out;
}

// The names a TS/JS file exports by an export list or a re-export (`export { a, b as c }`), sorted: isPublicDef's `jsExports`.
inline std::vector<std::string_view> jsExportsOf( const IngestResult& ing, std::uint32_t f )
{
    std::vector<std::string_view> jsExports;
    for( const Binding& b : ing.bindings )
    {
        if( b.kind == LocalBindKind::JsExport && b.fileId == f )
        {
            jsExports.push_back( b.var );
            if( !b.importedName.empty() )
            {
                jsExports.push_back( b.importedName );
            }
        }
    }
    std::ranges::sort( jsExports, sortutil::svLess );
    return jsExports;
}

inline FileTable buildFileTable( const IngestResult& ing, const Graph& g, const ValueRefIndex& vri, std::uint32_t f )
{
    FileTable table;
    table.file = f;
    const filepage::FileText text = filepage::loadFileText( ing, f );
    table.unread = text.src.empty();
    table.pair = pairedFiles( ing, f );
    bool modScope = false;
    std::vector<NodeId> defs = filepage::fileDefsInLineOrder( ing, f, modScope );
    for( std::size_t k = 1; k < table.pair.size(); ++k )
    {
        const std::vector<NodeId> more = filepage::fileDefsInLineOrder( ing, table.pair[k], modScope );
        defs.insert( defs.end(), more.begin(), more.end() );
    }

    const std::vector<std::string_view> jsExports = jsExportsOf( ing, f );

    const std::string_view rel = rootRelPath( ing, f );
    const std::string disk = diskPath( ing, f );
    const bool rustLib = !defs.empty() && std::to_underlying( ing.symbols[defs.front()].lang ) == std::to_underlying( Lang::Rust ) && inRustLibCrate( disk );
    table.servedLanguage = defs.empty() || std::ranges::contains( kServedLangs, ing.symbols[defs.front()].lang );

    const auto ownerOf = [&]( const Symbol& s ) -> const Symbol*
    {
        if( !isMemberDef( s ) )
        {
            return nullptr;
        }
        const std::string_view tail = scopeTail( s );
        for( const NodeId d : defs )
        {
            const Symbol& o = ing.symbols[d];
            if( o.kind != SymKind::Class && !isStructOrNamedType( o.kind ) && o.kind != SymKind::Interface )
            {
                continue;
            }
            // a C++ or Python member names its class in scope; TS and JS leave scope empty, and the class's span holds the member
            const bool holds = tail.empty() && o.fileId == s.fileId && o.sigStartByte < s.sigStartByte && s.sigStartByte < o.endByte;
            if( o.name == tail || holds )
            {
                return &o;
            }
        }
        return nullptr;
    };

    // the rows, by name: an overload set or two same-named members is one row
    for( const NodeId id : defs )
    {
        const Symbol& s = ing.symbols[id];
        if( !rowKind( s ) )
        {
            continue;
        }
        const filepage::FileText pairText = s.fileId == f ? filepage::FileText {} : filepage::loadFileText( ing, s.fileId );
        const std::string_view defSrc = s.fileId == f ? std::string_view( text.src ) : std::string_view( pairText.src );
        if( cTypeMentionNotDefinition( s, defSrc ) )
        {
            continue; // the word stays a use: the scan reads this line as one
        }
        auto it = rw::sortutil::lowerBound( table.rows, std::string_view( s.name ), sortutil::svLess, &Row::name );
        if( it == table.rows.end() || it->name != s.name )
        {
            Row fresh;
            fresh.name = s.name;
            it = table.rows.insert( it, std::move( fresh ) );
        }
        const Symbol* owner = ownerOf( s );
        it->ownerName = owner != nullptr ? std::string_view( owner->name ) : it->ownerName;
        it->defs.push_back( id );
        it->ownLines.push_back( ( std::uint64_t( s.fileId ) << 32 ) | s.line );
        if( s.fileId == f )
        {
            it->listed = true;
            it->isPublic = it->isPublic || isPublicDef( ing, s, text.src, jsExports, owner );
            it->derived = it->derived || ( std::ranges::contains( kPythonLangs, s.lang ) && s.kind == SymKind::Class && sigHolds( s, text.src, "(" ) && !sigHolds( s, text.src, "(object)" ) );
            it->why = std::uint16_t( it->why | languageHedges( s, rel, text.src, owner, rustLib ) );
        }
        else
        {
            // the pair's other half: read for the hedges through its own bytes
            it->why = std::uint16_t( it->why | languageHedges( s, rootRelPath( ing, s.fileId ), defSrc, owner, rustLib ) );
        }
        if( vri.isValueReferenced( id ) )
        {
            it->why |= kWhyValue;
        }
    }
    for( Row& r : table.rows )
    {
        std::ranges::sort( r.ownLines );
    }
    if( !defs.empty() && std::ranges::contains( kJsFamilyLangs, ing.symbols[defs.front()].lang ) )
    {
        for( const std::string_view n : defaultExportedNames( text.src ) )
        {
            if( const auto it = rw::sortutil::lowerBound( table.rows, n, sortutil::svLess, &Row::name ); it != table.rows.end() && it->name == n )
            {
                it->defaultExport = true;
            }
        }
    }

    // the graph's evidence
    const std::uint32_t* ro = g.inEdges.rowOffsets();
    const std::uint32_t* ci = g.inEdges.colIndices();
    for( Row& r : table.rows )
    {
        for( const NodeId id : r.defs )
        {
            if( ro == nullptr || ci == nullptr || id >= ing.symbols.size() )
            {
                continue;
            }
            for( std::uint32_t k = ro[id]; k < ro[id + 1]; ++k )
            {
                const NodeId caller = ci[k];
                if( caller == id || caller >= ing.symbols.size() )
                {
                    continue;
                }
                const Symbol& c = ing.symbols[caller];
                if( isTestSymbol( ing, caller ) || isTestLikePath( rootRelPath( ing, c.fileId ) ) )
                {
                    ++r.tests;
                    continue;
                }
                if( std::ranges::contains( table.pair, c.fileId ) )
                {
                    if( c.kind == SymKind::ModuleScope || c.name == "main" )
                    {
                        r.top = true; // top-level code or the entry point runs: this is what `used` chains from
                    }
                    ++r.inFile;
                    r.byInFile = r.byInFile == kNoNode ? caller : r.byInFile;
                    continue;
                }
                if( edgeNameOnly( g, caller, id ) || callSplitOverNamesakes( ing, g, caller, id ) )
                {
                    r.why |= kWhyByName;
                }
                else
                {
                    ++r.outPlain;
                }
            }
            const NodeId one[] = { id };
            if( declinedCallsNaming( g, one ) > 0 )
            {
                r.why |= kWhyDeclined;
            }
        }
    }
    return table;
}

// The in-file chain, once the scan has set each row's hedges: a def called by a used def is used; by an unknown one, unknown.
inline void chainWithinFile( const IngestResult& ing, const Graph& g, FileTable& t )
{
    const std::uint32_t* ro = g.inEdges.rowOffsets();
    const std::uint32_t* ci = g.inEdges.colIndices();
    if( ro == nullptr || ci == nullptr )
    {
        return;
    }
    struct Edge
    {
        std::uint32_t caller, callee;
    };
    std::vector<Edge> edges;
    for( std::uint32_t r = 0; r < t.rows.size(); ++r )
    {
        for( const NodeId id : t.rows[r].defs )
        {
            for( std::uint32_t k = ro[id]; k < ro[id + 1]; ++k )
            {
                const NodeId caller = ci[k];
                if( caller >= ing.symbols.size() || caller == id || !std::ranges::contains( t.pair, ing.symbols[caller].fileId ) )
                {
                    continue;
                }
                const auto it = rw::sortutil::lowerBound( t.rows, std::string_view( ing.symbols[caller].name ), sortutil::svLess, &Row::name );
                if( it != t.rows.end() && it->name == ing.symbols[caller].name && std::ranges::contains( it->defs, caller ) )
                {
                    edges.push_back( { std::uint32_t( it - t.rows.begin() ), r } );
                }
            }
        }
    }
    bool moved = true;
    for( std::size_t pass = 0; moved && pass <= t.rows.size(); ++pass )
    {
        moved = false;
        for( const Edge& e : edges )
        {
            const Row& from = t.rows[e.caller];
            Row& to = t.rows[e.callee];
            const bool fromUsed = from.outPlain > 0 || from.top || from.viaFile;
            if( fromUsed && !( to.outPlain > 0 || to.top || to.viaFile ) )
            {
                to.viaFile = true;
                moved = true;
            }
            else if( !fromUsed && from.why != 0 && to.why == 0 && !( to.outPlain > 0 || to.top || to.viaFile ) )
            {
                to.why = kWhyInFile;
                moved = true;
            }
        }
    }
}

inline void appendWhy( std::string& out, std::uint16_t why )
{
    bool first = true;
    for( const auto& [bit, word] : kWhyWords )
    {
        if( ( why & bit ) != 0 )
        {
            out += first ? " why=\"" : ",";
            out += word;
            first = false;
        }
    }
    if( !first )
    {
        out += '"';
    }
}

// a site's path: an indexed file's, or an unindexed one (id past the index) read off the extra list
inline std::string_view sitePath( const IngestResult& ing, const ExtraFiles& extra, std::uint32_t fileId ) noexcept
{
    return fileId < ing.files.size() ? rootRelPath( ing, fileId ) : std::string_view( extra.paths[fileId - ing.files.size()] );
}

inline void appendSites( std::string& out, const IngestResult& ing, const ExtraFiles& extra, std::span<const Site> sites, std::vector<char>& esc )
{
    bool first = true;
    for( const Site& s : sites )
    {
        out += first ? " at=\"" : ",";
        out += escapeXml( sitePath( ing, extra, s.fileId ), esc );
        out += std::format( ":{}", s.line );
        first = false;
    }
    if( !first )
    {
        out += '"';
    }
}

// A row's evidence after its v=: shared by the table's <u> rows and --dead-code's exported <e> rows, so the two read alike.
inline void appendRowEvidence( std::string& out, const IngestResult& ing, const ExtraFiles& extra, const Row& r, std::string_view verdict, std::vector<char>& esc )
{
    if( r.defs.size() > 1 )
    {
        out += std::format( " defs=\"{}\"", r.defs.size() );
    }
    if( r.outPlain > 0 ) { out += std::format( " out=\"{}\"", r.outPlain ); }
    if( r.inFile > 0 ) { out += std::format( " in=\"{}\"", r.inFile ); }
    if( verdict == "used" )
    {
        out += "/>"; // a used row needs no more: why= would hedge what out= or in= already proves
        return;
    }
    appendWhy( out, r.why );
    if( r.tests > 0 ) { out += std::format( " tests=\"{}\"", r.tests ); }
    if( r.text > 0 ) { out += std::format( " text=\"{}\"", r.text ); }
    if( r.strings > 0 ) { out += std::format( " str=\"{}\"", r.strings ); }
    if( r.imports > 0 ) { out += std::format( " imp=\"{}\"", r.imports ); }
    if( r.sameText > 0 && r.inFile == 0 ) { out += std::format( " same=\"{}\"", r.sameText ); }
    if( r.byInFile != kNoNode && verdict != "used" )
    {
        out += " by=\"";
        out += escapeXml( ing.symbols[r.byInFile].name, esc );
        out += '"';
    }
    if( verdict != "used" )
    {
        appendSites( out, ing, extra, verdict == "test-only" ? std::span<const Site>( r.testAt ) : std::span<const Site>( r.at ), esc );
    }
    out += "/>";
}

inline void appendRow( std::string& out, const IngestResult& ing, const ExtraFiles& extra, const Row& r, std::string_view verdict, std::vector<char>& esc )
{
    const Symbol& s = ing.symbols[r.defs.front()];
    out += "<u n=\"";
    out += escapeXml( r.name, esc );
    out += "\" t=\"";
    out += symTag( s.kind );
    out += std::format( "\" l=\"{}\" v=\"{}\"", s.line, verdict );
    appendRowEvidence( out, ing, extra, r, verdict, esc );
}

inline std::string renderFileTable( const IngestResult& ing, const Graph& g, const FileTable& t, const ExtraFiles& extra, std::vector<char>& esc )
{
    std::array<std::size_t, 5> tally {};
    std::vector<std::pair<int, const Row*>> shownRows;
    std::size_t privateRows = 0;
    for( const Row& r : t.rows )
    {
        if( !r.listed )
        {
            continue;
        }
        if( !r.isPublic )
        {
            ++privateRows;
            continue;
        }
        const int rank = verdictRank( verdictOf( r ) );
        ++tally[std::size_t( rank )];
        shownRows.emplace_back( rank, &r );
    }
    std::ranges::stable_sort( shownRows, [&]( const auto& a, const auto& b )
                              { return a.first != b.first ? a.first < b.first : ing.symbols[a.second->defs.front()].line < ing.symbols[b.second->defs.front()].line; } );
    std::string out = "<unused_in_file p=\"";
    out += escapeXml( rootRelPath( ing, t.file ), esc );
    out += std::format( "\" public=\"{}\" private=\"{}\" unused=\"{}\" test_only=\"{}\" file_only=\"{}\" unknown=\"{}\" used=\"{}\"", shownRows.size(), privateRows, tally[0], tally[1], tally[2], tally[3], tally[4] );
    if( t.unread ) { out += " unread=\"1\""; }
    if( extra.unseen() > 0 )
    {
        out += std::format( " unseen=\"{}\" unseen_by=\"", extra.unseen() );
        bool first = true;
        for( std::size_t k = 0; k < kUnseenByWords.size(); ++k )
        {
            if( extra.by[k] > 0 )
            {
                out += std::format( "{}{}={}", first ? "" : ",", kUnseenByWords[k], extra.by[k] );
                first = false;
            }
        }
        out += '"';
    }
    if( !t.servedLanguage ) { out += " lang_unserved=\"1\""; }
    if( shownRows.size() > kForUnusedRowsPerFile ) { out += std::format( " shown=\"{}\" capped=\"1\"", kForUnusedRowsPerFile ); }
    out += graphCountFloorAttrXml( g );
    out += '>';
    for( std::size_t k = 0; k < shownRows.size() && k < kForUnusedRowsPerFile; ++k )
    {
        appendRow( out, ing, extra, *shownRows[k].second, verdictOf( *shownRows[k].second ), esc );
    }
    out += "</unused_in_file>";
    return out;
}

// The evidence for the public and private defs of `files`: one table per file, then ONE pass over every text file under the root.
// renderForUnusedTable prints it as the --for table; --dead-code=PATH reads the same rows for its exported group (verbs_quality.h),
// so both verbs say the same thing about one def.
struct Classified
{
    std::vector<FileTable> tables;
    ExtraFiles extra;
    bool walkSkipped = false; // settledSkipsWalk: every row's verdict was fixed after the indexed files, so no unindexed file was read
};

// the shape --dead-code's own rows have (quality::deadCodeEligibleKind: a free function with a body, outside headers), in library code
inline bool exportedCandidateShape( const IngestResult& ing, const Symbol& s ) noexcept
{
    return quality::deadCodeEligibleKind( ing, s ) && !isMemberDef( s ) && !isTestLikePath( rootRelPath( ing, s.fileId ) ) && !isTestSymbol( ing, s.id );
}

// A row more text cannot move: a graph caller made it used, or it already holds a why= (only ever OR-ed, and any why reads unknown), or a
// code or import word that the pass after the scan turns into why=name / why=import. Counts and at= sites could still grow; the verdict cannot.
inline bool verdictSettled( const Row& r ) noexcept
{
    return r.outPlain > 0 || r.top || r.viaFile || r.why != 0 || r.text > 0 || r.imports > 0;
}

// `held(fileId)`: the bytes of an indexed file the caller already holds (nullptr: not held, read it here). Only a non-empty held copy is
// used, so an unreadable file still reads as unread here. `settledSkipsWalk` (--dead-code's group, never the --for table): when every row
// the group could print (a listed public free-function row of a served language) is verdictSettled after the indexed files, or sits in a library file
// (why=api), the unindexed walk is skipped and walkSkipped says so. The other rows cannot move a settled one: chainWithinFile makes a row used only from graph callers, and gives
// why=in-file only to a row with no why yet; hedgeOwnersOfMembers only adds a why.
template<class Held>
inline Classified classifyFiles( const IngestResult& ing, const Graph& g, const ValueRefIndex& vri, std::span<const std::uint32_t> files, Held&& held, bool settledSkipsWalk = false )
{
    Classified c;
    std::vector<FileTable>& tables = c.tables;
    ExtraFiles& extra = c.extra;
    tables.reserve( files.size() );
    for( const std::uint32_t f : files )
    {
        tables.push_back( buildFileTable( ing, g, vri, f ) );
    }

    // The one pass over the tree: each file read once, whatever the number of tables.
    std::vector<std::string> starTexts;
    std::vector<std::uint32_t> starIds;
    std::vector<NameScan> scans;
    scans.reserve( tables.size() );
    // every indexed file's module stem and import syntax, once for all tables (the same-stem lists below)
    std::vector<std::string> stemOf;
    std::vector<ModuleSyntax> syntaxOf;
    const auto syntaxOfLang = []( Lang l ) { return std::ranges::contains( kPythonLangs, l ) ? ModuleSyntax::Python : std::ranges::contains( kJsFamilyLangs, l ) ? ModuleSyntax::Js
                                                                                                                                                              : ModuleSyntax::None; };
    for( FileTable& table : tables )
    {
        std::vector<std::string> modules;
        std::vector<std::string> stems;
        for( const std::uint32_t pf : table.pair )
        {
            modules.push_back( withoutExt( rootRelPath( ing, pf ) ) );
            stems.push_back( moduleStem( rootRelPath( ing, pf ) ) );
        }
        const Lang lang = table.rows.empty() ? Lang::Unknown : ing.symbols[table.rows.front().defs.front()].lang;
        const ModuleSyntax syntax = syntaxOfLang( lang );
        std::vector<std::string> sameStem;
        if( syntax != ModuleSyntax::None )
        {
            if( stemOf.empty() && !ing.files.empty() )
            {
                stemOf.reserve( ing.files.size() );
                syntaxOf.reserve( ing.files.size() );
                for( std::uint32_t k = 0; k < ing.files.size(); ++k )
                {
                    stemOf.push_back( moduleStem( rootRelPath( ing, k ) ) );
                    syntaxOf.push_back( syntaxOfLang( langOfPath( rootRelPath( ing, k ) ) ) );
                }
            }
            for( std::uint32_t k = 0; k < ing.files.size(); ++k )
            {
                if( syntaxOf[k] == syntax && !std::ranges::contains( table.pair, k ) && std::ranges::contains( stems, stemOf[k] ) )
                {
                    sameStem.push_back( withoutExt( rootRelPath( ing, k ) ) );
                }
            }
        }
        scans.emplace_back( table.rows, table.pair, std::move( modules ), std::move( stems ), syntax, std::move( sameStem ) );
        std::vector<std::string> headers;
        for( const std::uint32_t pf : table.pair )
        {
            const std::string_view rel = rootRelPath( ing, pf );
            if( quality::isHeaderPath( rel ) )
            {
                headers.emplace_back( mention_detail::baseNameOf( rel ) );
            }
        }
        scans.back().setHeaderNames( std::move( headers ) );
    }
    // the union of the tables' word filters: one tokenizer pass per file serves every table (NameScan::scanFiles)
    std::vector<std::uint8_t> first2( 1u << 16, 0 );
    std::array<std::uint8_t, 256> single {};
    for( const NameScan& scan : scans )
    {
        scan.orFilterInto( first2, single );
    }
    const auto scanAll = [&]( std::uint32_t id, std::string_view rel, std::string_view bytes )
    {
        NameScan::scanFiles( scans, first2, single, id, rel, bytes, false );
        if( !isTestLikePath( rel ) )
        {
            collectStarLines( bytes, id, starTexts, starIds );
        }
    };
    for( std::uint32_t k = 0; k < ing.files.size(); ++k )
    {
        const std::string* bytes = held( k );
        std::optional<std::string> read;
        if( bytes == nullptr || bytes->empty() )
        {
            read = readText( diskPath( ing, k ) );
            if( !read )
            {
                extra.miss( UnseenBy::NoRead ); // an indexed file that cannot be read may hold a caller
                continue;
            }
            bytes = &*read;
        }
        scanAll( k, rootRelPath( ing, k ), *bytes );
    }
    // The build and package files above each table's file, read once (the walk's skip test below and the pass after it share them):
    // a packaged Python module or a published JS one is a library, so every row of it gets why=api whatever the walk finds.
    std::map<std::string, std::optional<std::string>, std::less<>> manifestBytes;
    const auto manifestOf = [&]( const std::string& m ) -> const std::optional<std::string>&
    {
        auto mb = manifestBytes.find( m );
        if( mb == manifestBytes.end() )
        {
            mb = manifestBytes.emplace( m, readText( m ) ).first;
        }
        return mb->second;
    };
    const auto fileLangOf = [&]( const FileTable& table ) { return table.rows.empty() ? Lang::Unknown : ing.symbols[table.rows.front().defs.front()].lang; };
    const auto libraryOf = [&]( const FileTable& table )
    {
        bool pyPackaged = false;
        bool jsPublished = false;
        bool sawPackageJson = false;
        for( const std::string& m : manifestsAbove( diskPath( ing, table.file ), rootRelPath( ing, table.file ) ) )
        {
            if( const std::optional<std::string>& bytes = manifestOf( m ); bytes )
            {
                if( m.ends_with( "/pyproject.toml" ) )
                {
                    pyPackaged = pyPackaged || pyprojectBuilds( *bytes );
                }
                else if( m.ends_with( "/setup.py" ) || m.ends_with( "/setup.cfg" ) )
                {
                    pyPackaged = true;
                }
                else if( m.ends_with( "/package.json" ) && !sawPackageJson )
                {
                    sawPackageJson = true; // the nearest one decides
                    jsPublished = packageJsonPublishes( *bytes );
                }
            }
        }
        const Lang fileLang = fileLangOf( table );
        return ( std::ranges::contains( kPythonLangs, fileLang ) && pyPackaged && !pythonModulePrivate( rootRelPath( ing, table.file ) ) ) || ( std::ranges::contains( kJsFamilyLangs, fileLang ) && jsPublished );
    };
    c.walkSkipped = settledSkipsWalk && std::ranges::all_of( tables, [&]( const FileTable& t )
                                                             {
                                                                 const auto printable = [&]( const Row& r )
                                                                 { return r.listed && r.isPublic && std::ranges::any_of( r.defs, [&]( NodeId id ) { return ing.symbols[id].fileId == t.file && exportedCandidateShape( ing, ing.symbols[id] ); } ); };
                                                                 return !t.servedLanguage || libraryOf( t ) || std::ranges::all_of( t.rows, [&]( const Row& r ) { return !printable( r ) || verdictSettled( r ); } );
                                                             } );
    if( !c.walkSkipped )
    {
        walkUnindexed( ing, extra, [&]( const std::string& rel, const std::string& bytes )
                       {
            extra.paths.push_back( rel );
            scanAll( std::uint32_t( ing.files.size() + extra.paths.size() - 1 ), rel, bytes ); } );
    }
    for( std::size_t t = 0; t < tables.size(); ++t )
    {
        FileTable& table = tables[t];
        for( const std::string& m : manifestsAbove( diskPath( ing, table.file ), rootRelPath( ing, table.file ) ) )
        {
            if( const std::optional<std::string>& bytes = manifestOf( m ); bytes )
            {
                scans[t].scanFile( table.file, m, *bytes, true ); // a name in a manifest: why=manifest
            }
        }
        scans[t].finish();
        const Lang fileLang = fileLangOf( table );
        const bool pyOrJs = std::ranges::contains( kPythonLangs, fileLang ) || std::ranges::contains( kJsFamilyLangs, fileLang );
        const bool barrel = fileIsStarExported( rootRelPath( ing, table.file ), fileLang, table.file, starTexts, starIds );
        const bool library = libraryOf( table );
        // a header no file of the tree includes is there for an outside includer (a root-level library header), or dead as a whole
        const bool lonelyHeader = quality::isHeaderPath( rootRelPath( ing, table.file ) ) && !scans[t].headerIncluded();
        // `p.Lookup(name)` in a plugin host: an exported def of a `package main` is a plugin symbol a computed name may reach
        bool pluginMain = false;
        if( rootRelPath( ing, table.file ).ends_with( ".go" ) && scans[t].pluginLookup() )
        {
            const std::optional<std::string> own = readText( diskPath( ing, table.file ) );
            pluginMain = !own || own->starts_with( "package main" ) || own->contains( "\npackage main" );
        }
        for( Row& r : table.rows )
        {
            if( barrel )
            {
                r.why |= kWhyBarrel;
            }
            if( library || lonelyHeader )
            {
                r.why |= kWhyApi; // a distribution's public surface has consumers this tree does not hold
            }
            if( pluginMain && !r.name.empty() && std::isupper( static_cast<unsigned char>( r.name[0] ) ) != 0 )
            {
                r.why |= kWhyBuilt;
            }
            if( pyOrJs && !scans[t].importsTarget() && r.inFile == 0 && r.sameText == 0 )
            {
                r.why |= kWhyUnimported; // no file imports this module: an entry point, a plugin, a convention file (settings.py), or dead as a whole
            }
            if( extra.unseen() > 0 && r.outPlain == 0 && !r.top )
            {
                r.why |= kWhyUnseen;
            }
            if( r.text > 0 )
            {
                r.why |= kWhyName;
            }
            if( r.imports > 0 && r.text == 0 )
            {
                r.why |= kWhyImport;
            }
        }
        hedgeOwnersOfMembers( table.rows );
        chainWithinFile( ing, g, table );
    }
    return c;
}

inline Classified classifyFiles( const IngestResult& ing, const Graph& g, const ValueRefIndex& vri, std::span<const std::uint32_t> files )
{
    return classifyFiles( ing, g, vri, files, []( std::uint32_t ) -> const std::string* { return nullptr; } );
}

// DEAD-CODE-SCOPE: --dead-code=PATH lists, after its internal-linkage rows, the PUBLIC free functions of the filtered files that no
// non-test caller reaches (the exported group, linkage="exported"). Public is this table's isPublicDef, so code outside the tree may
// call them: zero means none found in this tree, never unused. Each row carries this table's verdict and why=, so a name a string,
// registry, decorator, __all__ or re-export holds reads v=unknown with the reason, never as a bare candidate.
inline bool noNonTestCaller( const IngestResult& ing, const Graph& g, NodeId id ) noexcept
{
    const std::uint32_t* ro = g.inEdges.rowOffsets();
    const std::uint32_t* ci = g.inEdges.colIndices();
    if( ro == nullptr || ci == nullptr || id >= ing.symbols.size() )
    {
        return true;
    }
    for( std::uint32_t k = ro[id]; k < ro[id + 1]; ++k )
    {
        const NodeId caller = ci[k];
        // a test caller as the table's own graph pass counts one (tests=): the shared test rule or a test-support tree
        if( caller != id && caller < ing.symbols.size() && !isTestSymbol( ing, caller ) && !isTestLikePath( rootRelPath( ing, ing.symbols[caller].fileId ) ) )
        {
            return false;
        }
    }
    return true;
}

struct ExportedRow
{
    int rank = 0; // verdictRank: unused, test-only, file-only, unknown
    const Row* row = nullptr;
    NodeId def = 0; // the def the row's p= and l= name: the row's first def, or its first in-file def a d/to row does not already list
};

struct ExportedGroup
{
    Classified classified;
    std::vector<ExportedRow> rows; // by rank, then path, line
};

template<class Skip, class Held>
inline ExportedGroup collectExportedGroup( const IngestResult& ing, const Graph& g, const ValueRefIndex& vri, std::span<const std::uint32_t> files, Skip&& skip, Held&& held )
{
    ExportedGroup out{ classifyFiles( ing, g, vri, files, held, true ), {} };
    for( const FileTable& t : out.classified.tables )
    {
        if( !t.servedLanguage )
        {
            continue; // no verdicts for this language: the row would carry no evidence
        }
        for( const Row& r : t.rows )
        {
            if( !r.listed || !r.isPublic )
            {
                continue;
            }
            const auto inFile = [&]( NodeId id ) { return ing.symbols[id].fileId == t.file; };
            // per def: an overload a d or to row already lists (a `static f(int)`) leaves its uncalled public sibling (`f(double)`) to this group
            const auto open = [&]( NodeId id ) { return inFile( id ) && exportedCandidateShape( ing, ing.symbols[id] ) && !skip( id ); };
            const auto firstOpen = std::ranges::find_if( r.defs, open );
            const bool reached = std::ranges::any_of( r.defs, [&]( NodeId id ) { return !noNonTestCaller( ing, g, id ); } );
            const std::string_view v = verdictOf( r );
            if( firstOpen == r.defs.end() || reached || v == "used" )
            {
                continue;
            }
            out.rows.push_back( { verdictRank( v ), &r, skip( r.defs.front() ) ? *firstOpen : r.defs.front() } );
        }
    }
    std::ranges::stable_sort( out.rows, [&]( const auto& a, const auto& b )
                              {
        if( a.rank != b.rank ) { return a.rank < b.rank; }
        const Symbol& x = ing.symbols[a.def];
        const Symbol& y = ing.symbols[b.def];
        const std::string_view px = rootRelPath( ing, x.fileId );
        const std::string_view py = rootRelPath( ing, y.fileId );
        return px != py ? px < py : x.line < y.line; } );
    return out;
}

} // namespace unusedfile

// The block: "" unless the subject carries a cue and names a file or a directory.
// The files the named directories hold together (renderForUnusedTable's dirTotal): every distinct file a directory anchor
// lists, plus the files each one counts but does not list (an anchor's own list is capped). It was the LARGEST anchor's
// total while the table shows their UNION, so two directories of 5 files each showed 6 of 10 with no <unused_cut>
// (LARGE-PARTIAL-1 item 5); now a cut of the union is always disclosed.
inline std::size_t namedDirFileTotal( std::span<const FileAnchor> anchors )
{
    std::vector<std::uint32_t> named;
    std::size_t                unlisted = 0;
    for( const FileAnchor& a : anchors )
    {
        if( !a.picksOne() && a.kind != 'd' )
        {
            continue;
        }
        for( const std::uint32_t f : a.files )
        {
            if( !std::ranges::contains( named, f ) )
            {
                named.push_back( f );
            }
        }
        unlisted += a.total - std::min<std::size_t>( a.total, a.files.size() );
    }
    return named.size() + unlisted;
}

inline std::string renderForUnusedTable( const IngestResult& ing, const Graph& g, std::string_view task )
{
    PROFILE_SCOPE_DESCRIBE( "for/section: renderForUnusedTable (the unused-in-file table)" );
    using namespace unusedfile;
    if( !subjectAsksUnused( task ) )
    {
        return {};
    }
    const std::vector<FileAnchor> anchors = resolveFileAnchors( ing, task );
    std::vector<std::uint32_t> files;
    std::string nameList;
    std::vector<char> esc;
    const std::size_t dirTotal = namedDirFileTotal( anchors );
    for( const FileAnchor& a : anchors )
    {
        if( a.picksOne() || a.kind == 'd' )
        {
            for( const std::uint32_t f : a.files )
            {
                if( !std::ranges::contains( files, f ) && ( files.size() < kForUnusedDirFiles ) )
                {
                    files.push_back( f );
                }
            }
        }
        else
        {
            nameList += std::format( "<unused_names s=\"{}\" total=\"{}\">", std::string( escapeXml( a.token, esc ) ), a.total );
            for( const std::uint32_t f : a.files )
            {
                nameList += "<f p=\"";
                nameList += escapeXml( rootRelPath( ing, f ), esc );
                nameList += "\"/>";
            }
            nameList += "</unused_names>";
        }
    }
    if( files.empty() )
    {
        return nameList;
    }

    const ValueRefIndex vri( ing );
    const Classified classified = classifyFiles( ing, g, vri, files );
    const std::vector<FileTable>& tables = classified.tables;
    const ExtraFiles& extra = classified.extra;

    std::string out = nameList;
    for( const FileTable& table : tables )
    {
        if( out.size() > kForUnusedMaxBytes )
        {
            out += "<unused_cut bytes_capped=\"1\"/>";
            break;
        }
        out += renderFileTable( ing, g, table, extra, esc );
    }
    if( dirTotal > files.size() )
    {
        out += std::format( "<unused_cut total=\"{}\" shown=\"{}\"/>", dirTotal, files.size() );
    }
    return out;
}

inline constexpr std::string_view kForUnusedLegend =
    "; unused_in_file p= public= private=: the task asks what is unused in a named file; its public defs, private ones counted and not listed. u n= t= l=: a def, defs= an overload set. "
    "v=used: a non-test caller in another file bound by more than the name, or an in-file chain from one or from top-level code (proves one caller, not that it is live); "
    "v=unknown: something may reach it that no index follows, why= says what, no claim either way; v=file-only: only same-file references; v=test-only: every reference found is in a test (a consumer outside this tree is not seen, see why=api); "
    "v=unused: the name appears in no text file under the root outside its definition, declarations and comments (prose docs .md .rst .adoc and changelogs are not read), and no why= applies: proves that of this tree only. "
    "why=name a non-test word no edge explains (a member call, a callback), by-name its callers bound by name alone or split over same-named defs, declined a declined call may mean it, value a table or argument holds it, "
    "string a string literal is its name (__all__, getattr), built-name a string or macro builds names it could be, or a file indexes or passes the module object along, import only an import or re-export names it, or a default export an importer names by anything, barrel its file is star re-exported, "
    "dispatch a base, trait or interface may call it, framework the language or a framework calls it (decorator, attribute, entry point), api consumers outside this tree may use it (a published package or lib crate, a header under include/ or included by no file), "
    "members a type whose members are reached without its name (a member has evidence, or an unscoped enum), manifest a build or package file names it, in-file an unknown def in this file calls it, "
    "unimported no non-test file imports its module by a path that names it alone (Python, TS, JS: an entry point, a plugin, a convention file such as settings.py, or dead as a whole), unseen a text file could not be read or a limit was hit (unseen=N, unseen_by=size|total|files|read|walk on the block). "
    "out= non-test callers elsewhere, in= in this file, by= one of them, tests= test callers and words, text= str= imp= same= non-test code, string, import and same-file words, at= sites to read. "
    "lang_unserved=1 no verdicts for this language; unread=1; unseen=N files that could not be read or a limit hit; shown= capped=1 rows cut; unused_cut: files or bytes cut; unused_names: several files match, none picked";
inline constexpr std::string_view kForCompactUnusedLegend =
    "; unused_in_file p= public= private=: public defs of the named file. u n= t= l= defs= v=used|unknown|file-only|test-only|unused: used a non-test caller elsewhere, or a chain from one; unknown why= says what may reach it; "
    "file-only same-file refs only; test-only tests only; unused no mention in any text file under the root (prose docs not read). why=name|by-name|declined|value|string|built-name|import|barrel|dispatch|framework|api|members|manifest|in-file|unimported|unseen. "
    "out= in= by= tests= text= str= imp= same= at= the evidence; lang_unserved=1 unread=1 unseen= unseen_by= shown= capped=1 unused_cut unused_names";

} // namespace rw
