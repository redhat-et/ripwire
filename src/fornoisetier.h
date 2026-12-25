#pragma once
// fornoisetier.h — NOISE-TIERS: three --for down-weights for files that compete with the code a task means but are never what it
// means. Each is the §P4 contract (filter.h): de-prioritized, never dropped; the calibrated x0.35 of the demo/generated family, no
// second constant; folded into the same tier vector BEFORE the mention anchor, so a file or identifier the task literally names is
// still lifted. Routed --for only, because route= is where the counts are said (noiseTierNote): the shape demotion's rule.
//
//   amalgam   an AMALGAMATED COPY, found by content: a file whose bodied definitions restate, by (kind, scope, name), the whole of at
//             least kAmalgamMinContained other files (each >= kAmalgamContainedPct inside it, and each a PART: at most kAmalgamPartMaxPct
//             of its size — sibling backends of one interface restate each other whole), and those copies — counted as a UNION, so
//             siblings restating one template count it once (vue-vben apps/*/adapter) — are at least kAmalgamMinCopiedPct of its own
//             definitions. A single-header build (single_include/<lib>.hpp, catch_amalgamated.cpp)
//             holds every definition of the tree it was generated from; the tree's own files hold their own few. Only a file that
//             CONTAINS several others is a copy, so the originals keep 1.0 and a name with a non-amalgamated definition is served
//             from that one. Keys held by more than kAmalgamMaxKeyFiles files (main, operator==, New) are not copy evidence. A file
//             at the REPOSITORY ROOT is never a copy: a committed build there (gun.js, chroma.js) is the project's own entry file,
//             edited in the same commits as its parts; the copies this tier means sit in single_include/, dist/, docs/libs/.
//   vendored  a THIRD-PARTY TREE nested anywhere below the root, found by content: its files' leading comments name a copyright holder
//             (FileHealth::copyrightHolder, ingest_crawl.h copyrightHolderOf) other than the tree's OWN holder — the plurality over
//             the code files, "no holder" counted as one — and other than any holder that signs kVendoredSpreadMinFiles code files
//             outside the top-level directory holding most of its files (a vendor signs its tree alone; geany's "The Geany
//             contributors" sign src/, plugins/ and doc/, outnumbered by scintilla/ and ctags/). The vendored root is the shallowest non-root directory whose code files are at
//             least kVendoredHolderShare that holder's, with at least two of them, AND that is SELF-CONTAINED: under kVendoredMaxHostRefPct
//             of its references to names the tree defines resolve only outside it (a holder line alone also marks a framework's per-author
//             model directories, which call the framework), and that holds under kVendoredMaxDefPct of the tree's bodied definitions (a
//             project whose own package alone carries headers, among many headerless test files, is not foreign to itself). Its
//             whole subtree is demoted. A task naming the root's directory or the
//             file's stem exempts it (filter.h taskNamesFileStem: "update decNumber" means the library).
//   docs      code under a TOP-LEVEL docs/, doc/, demos/, demo/, examples/, example/, stories/, storybook/ or __stories__/ directory
//             (nested in a package it is the package's code: impacket/examples/ntlmrelayx is imported), or a *.stories.* file anywhere, unless the task speaks of doc(s), documentation, demo(s), example(s), storybook,
//             story or stories (the singular too: "like the generate.js in the example project"). Prose is not this tier's: lexical.h's
//             Section down-weight and the shape tier already price it.
// Each tier is INERT when it would cover half the code files or more (docs: 90%, kDocsTierMaxCoverPct): then it is the tree, not noise in it.
// RIPWIRE_NOISE_TIERS: unset = all three; "0" = none (byte-identical to the pre-tier answer); else a comma list of amalgam,vendored,docs.
#include "filter.h"      // hasDirSegment, pathTierOf, taskNamesWord, taskNamesFileStem, kRankTierDemoMul
#include "model.h"
#include "infra/strkern.h"   // strkern::lowerAsciiCopy — the house A-Z fold
#include "infra/hashutil.h"
#include "infra/sortutil.h"
#include "pathgaps.h"     // kindCountsValue: the one "kind:N,kind:N" spelling

#include <algorithm>
#include <array>
#include <ranges>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{
enum class NoiseKind : std::uint8_t { None = 0, Amalgam = 1, Vendored = 2, Docs = 3 };
inline constexpr std::array<std::string_view, 4> kNoiseKindTags = { "", "amalgam", "vendored", "docs" };

inline constexpr std::size_t kAmalgamMinContained     = 4;     // other files it restates whole
inline constexpr std::uint32_t kAmalgamContainedPct   = 60;    // ... each at least this % of its keys inside the copy
inline constexpr std::uint32_t kAmalgamMinCopiedPct   = 40;    // the restated files' keys are at least this % of the copy's own
inline constexpr std::size_t kAmalgamMinKeys          = 16;    // a copy holds at least this many bodied definitions
inline constexpr std::size_t kAmalgamMaxKeyFiles      = 8;     // a key in more files than this is a common name, not a copy
inline constexpr std::uint32_t kAmalgamPartMaxPct    = 50;    // a restated file is a PART only when it holds at most this % of the
                                                               // copy's keys: sibling backends of one interface each restate the others
inline constexpr std::uint32_t kVendoredHolderPct     = 60;
inline constexpr std::uint32_t kVendoredMaxDefPct     = 50;    // a vendored root holds under this % of the tree's bodied definitions: a
                                                               // third-party tree is never most of the code (meson's own package is)
inline constexpr std::size_t kVendoredSpreadMinFiles  = 2;     // a holder signing this many code files outside its main top-level
                                                               // directory is the project's own, never a vendor (geany's src/ + plugins/)
inline constexpr std::uint32_t kVendoredMaxHostRefPct = 10;    // a vendored root's references to names only the HOST defines stay under
                                                               // this % of its references to names the tree defines: third-party code
                                                               // does not know its host (a framework's per-author model dirs call it)
inline constexpr std::uint32_t kNoiseTierMaxCoverPct  = 50;    // a tier covering this % of code files or more is inert ...
inline constexpr std::uint32_t kDocsTierMaxCoverPct   = 90;    // ... except docs: a component library ships one demo per component, often
                                                               // twice (a JS and a TS twin), so its demos can outnumber it 2:1; only a
                                                               // tree that is nearly all docs (a docs site, an examples repo) is the tree
inline constexpr std::string_view kDocsTierDirs[]     = { "docs/", "doc/", "demos/", "demo/", "examples/", "example/", "stories/", "storybook/", "__stories__/" };
inline constexpr std::string_view kDocsTierTaskCues[] = { "doc", "docs", "documentation", "demo", "demos", "example", "examples",
                                                         "storybook", "story", "stories" };

struct NoiseTierSwitch
{
    bool amalgam = true, vendored = true, docs = true;
    bool any() const noexcept { return amalgam || vendored || docs; }
};
inline NoiseTierSwitch noiseTierSwitch() noexcept
{
    const char* const env = std::getenv( "RIPWIRE_NOISE_TIERS" );
    if( env == nullptr )
    {
        return {};
    }
    // exact comma-separated names (CodeRabbit #1071: `nodocs` read as docs, `vendor` as nothing); "0" or "" turns every tier off
    NoiseTierSwitch         sw { false, false, false };
    const std::string_view v( env );
    for( std::size_t at = 0; at <= v.size(); )
    {
        const std::size_t      comma = std::min( v.find( ',', at ), v.size() );
        const std::string_view name  = v.substr( at, comma - at );
        at                           = comma + 1;
        sw.amalgam                   = sw.amalgam || name == "amalgam";
        sw.vendored                  = sw.vendored || name == "vendored";
        sw.docs                      = sw.docs || name == "docs";
    }
    return sw;
}

struct NoiseTiers
{
    std::vector<std::uint8_t>   kindOfFile;            // NoiseKind per file; empty = no tier detected anything
    std::array<std::size_t, 4> demoted{};              // per kind: files the tier LOWERED (a file another tier already priced lower is not counted)
    std::array<std::size_t, 4> exempt{};               // per kind: files detected but exempted because the task names them
    bool any() const noexcept { return demoted[1] + demoted[2] + demoted[3] > 0; }
};

namespace noise_detail
{
inline constexpr SymKind kCodeKinds[] = { SymKind::Function, SymKind::Method, SymKind::Class, SymKind::Struct, SymKind::Interface };
inline bool isCodeKind( SymKind k ) noexcept
{
    return std::ranges::find( kCodeKinds, k ) != std::ranges::end( kCodeKinds );
}
// files that hold a code definition and are not prose: the population every tier's share is taken over
inline std::vector<char> codeFiles( const IngestResult& ing )
{
    std::vector<char> code( ing.files.size(), 0 );
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId < code.size() && code[s.fileId] == 0 && isCodeKind( s.kind ) && pathTierOf( rootRelPath( ing, s.fileId ) ) != PathTier::Doc )
        {
            code[s.fileId] = 1;
        }
    }
    return code;
}
inline bool overCoverCap( std::size_t covered, std::size_t code, std::uint32_t capPct ) noexcept
{
    return code == 0 || covered * 100 >= std::size_t( capPct ) * code;
}

// the end of the run of elements `same` as v[i], starting at i: one sorted run, so its length is a count
template<class V, class Same>
inline std::size_t runEnd( const V& v, std::size_t i, Same same )
{
    const auto first = v.begin() + std::ptrdiff_t( i );
    return i + std::size_t( std::find_if( first, v.end(), [ & ]( const auto& x ) { return !same( x, *first ); } ) - first );
}
// the longest run of equal elements in sorted [i, j)
template<class V>
inline std::size_t longestRun( const V& v, std::size_t i, std::size_t j )
{
    std::size_t most = 0;
    for( std::size_t k = i, e = i; k < j; k = e )
    {
        e = std::min( j, runEnd( v, k, std::equal_to<>{} ) );
        most = std::max( most, e - k );
    }
    return most;
}
inline bool sameKey( const std::pair<std::uint64_t, std::uint32_t>& a, const std::pair<std::uint64_t, std::uint32_t>& b ) noexcept
{
    return a.first == b.first;
}
// a key held by 2..kAmalgamMaxKeyFiles files is copy evidence; more is a common name (main, operator==, New)
inline bool copyEvidence( std::size_t holders ) noexcept
{
    return holders >= 2 && holders <= kAmalgamMaxKeyFiles;
}

// (key, file) of every bodied code definition, sorted and unique; the key is (kind family, scope, name): a function and a method
// share a family
inline std::vector<std::pair<std::uint64_t, std::uint32_t>> amalgamKeys( const IngestResult& ing, const std::vector<char>& code )
{
    std::vector<std::pair<std::uint64_t, std::uint32_t>> keyFile;
    for( const Symbol& s : ing.symbols )
    {
        if( !isCodeKind( s.kind ) || s.fileId >= code.size() || code[s.fileId] == 0 || s.endByte <= s.sigEndByte )
        {
            continue;   // a declaration without a body restates an API, not code
        }
        const bool callable = s.kind == SymKind::Function || s.kind == SymKind::Method;
        std::uint64_t h = hashutil::fnv1a64( callable ? "f" : "t" );
        h = hashutil::fnv1a64( "::", hashutil::fnv1a64( s.scope, h ) );
        keyFile.emplace_back( hashutil::fnv1a64( s.name, h ), s.fileId );
    }
    sortutil::sortUnique( keyFile );
    return keyFile;
}

// (F, G) once per key F and G both hold, over the copy-evidence keys; sorted, so a run's length is the shared key count
inline std::vector<std::pair<std::uint32_t, std::uint32_t>> coHeldPairs( const std::vector<std::pair<std::uint64_t, std::uint32_t>>& keyFile )
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> pairs;
    for( std::size_t i = 0, j = 0; i < keyFile.size(); i = j )
    {
        j = runEnd( keyFile, i, sameKey );
        for( std::size_t a = i; a < j && copyEvidence( j - i ); ++a )
        {
            for( std::size_t b = i; b < j; ++b )
            {
                if( a != b )
                {
                    pairs.emplace_back( keyFile[a].second, keyFile[b].second );
                }
            }
        }
    }
    std::sort( pairs.begin(), pairs.end() );
    return pairs;
}

// (F, G) where G is a PART F restates whole: G holds >= 2 keys, at most kAmalgamPartMaxPct of F's (siblings of one interface
// are not parts), and at least kAmalgamContainedPct of them inside F. Sorted (pairs is).
inline std::vector<std::pair<std::uint32_t, std::uint32_t>> partsOf( const std::vector<std::pair<std::uint32_t, std::uint32_t>>& pairs,
                                                                     const std::vector<std::uint32_t>& keysOf )
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> partOf;
    for( std::size_t j = 0, k = 0; j < pairs.size(); j = k )
    {
        k = runEnd( pairs, j, std::equal_to<>{} );
        const auto [f, g] = pairs[j];
        const bool part = keysOf[g] * 100 <= std::size_t( kAmalgamPartMaxPct ) * keysOf[f];
        if( keysOf[g] >= 2 && part && ( k - j ) * 100 >= std::size_t( kAmalgamContainedPct ) * keysOf[g] )
        {
            partOf.push_back( pairs[j] );
        }
    }
    return partOf;
}

// per file F, its keys some part of F also holds: a UNION, so sibling parts restating one template count its keys once
// (vue-vben apps/*/adapter: four siblings share four keys, 16 summed, 4 distinct)
inline std::vector<std::uint32_t> copiedKeysOf( const std::vector<std::pair<std::uint64_t, std::uint32_t>>& keyFile,
                                               const std::vector<std::pair<std::uint32_t, std::uint32_t>>& partOf, std::size_t nFiles )
{
    std::vector<std::uint32_t> copied( nFiles, 0 );
    for( std::size_t i = 0, j = 0; i < keyFile.size() && !partOf.empty(); i = j )
    {
        j = runEnd( keyFile, i, sameKey );
        for( std::size_t a = i; a < j && copyEvidence( j - i ); ++a )   // bounded: at most kAmalgamMaxKeyFiles holders per key
        {
            const auto restates = [ & ]( std::size_t b )
            { return b != a && sortutil::binarySearch( partOf.begin(), partOf.end(), std::pair{ keyFile[a].second, keyFile[b].second } ); };
            copied[keyFile[a].second] += std::ranges::any_of( std::views::iota( i, j ), restates ) ? 1 : 0;
        }
    }
    return copied;
}

// AMALGAM: see the banner.
inline std::vector<char> amalgamFiles( const IngestResult& ing, const std::vector<char>& code )
{
    const std::vector<std::pair<std::uint64_t, std::uint32_t>> keyFile = amalgamKeys( ing, code );
    std::vector<std::uint32_t> keysOf( ing.files.size(), 0 );
    for( const auto& kf : keyFile )
    {
        ++keysOf[kf.second];
    }
    const std::vector<std::pair<std::uint32_t, std::uint32_t>> partOf = partsOf( coHeldPairs( keyFile ), keysOf );
    std::vector<std::uint32_t> contained( ing.files.size(), 0 );
    for( const auto& fg : partOf )
    {
        ++contained[fg.first];
    }
    const std::vector<std::uint32_t> copied = copiedKeysOf( keyFile, partOf, ing.files.size() );
    std::vector<char> amalgam( ing.files.size(), 0 );
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const bool copy = contained[f] >= kAmalgamMinContained && keysOf[f] >= kAmalgamMinKeys
                       && std::size_t( copied[f] ) * 100 >= std::size_t( kAmalgamMinCopiedPct ) * keysOf[f];
        // a build at the repository root is the project's own entry file (gun.js, chroma.js: edited in the same commits as its
        // parts), not a copy tucked into single_include/ or dist/
        amalgam[f] = copy && rootRelPath( ing, f ).contains( '/' ) ? 1 : 0;
    }
    return amalgam;
}

// every proper ancestor directory of `p` ("a/b/c.h" -> "a", "a/b"), shallowest first
inline std::vector<std::string_view> ancestorDirs( std::string_view p )
{
    std::vector<std::string_view> dirs;
    std::size_t end = 0;   // the byte just past the current segment
    for( const auto segment : std::views::split( p, '/' ) )
    {
        end += std::ranges::size( segment );
        if( end > 0 && end < p.size() )   // the last segment is the file itself; a leading '/' gives no "" dir
        {
            dirs.push_back( p.substr( 0, end ) );
        }
        ++end;
    }
    return dirs;
}

// the tree's OWN copyright holder: the plurality over the code files, "no holder" (0) counted as one; ties keep the smaller hash
inline std::uint32_t ownHolder( const IngestResult& ing, const std::vector<char>& code )
{
    std::vector<std::uint32_t> holders;
    for( std::uint32_t f = 0; f < code.size(); ++f )
    {
        if( code[f] != 0 )
        {
            holders.push_back( ing.fileHealth[f].copyrightHolder );
        }
    }
    std::sort( holders.begin(), holders.end() );
    std::uint32_t own = 0;
    std::size_t   ownCount = 0;
    for( std::size_t i = 0, j = 0; i < holders.size(); i = j )
    {
        j = runEnd( holders, i, std::equal_to<>{} );
        if( j - i > ownCount )
        {
            own = holders[i];
            ownCount = j - i;
        }
    }
    return own;
}

// the holders (other than `own`) that sign kVendoredSpreadMinFiles code files OUTSIDE the top-level directory holding most of
// their files: the project's own, whatever the plurality says (geany: "The Geany contributors" sign src/, plugins/ and doc/,
// outnumbered by scintilla/'s and ctags/'s holders and the unsigned tests) — a third-party tree's holder signs that tree alone.
// Sorted.
inline std::vector<std::uint32_t> projectHolders( const IngestResult& ing, const std::vector<char>& code, std::uint32_t own )
{
    std::vector<std::pair<std::uint32_t, std::string_view>> holderTop;   // (holder, first path segment; "" at the root)
    for( std::uint32_t f = 0; f < code.size(); ++f )
    {
        const std::uint32_t h = code[f] != 0 ? ing.fileHealth[f].copyrightHolder : 0;
        if( h != 0 && h != own )
        {
            const std::string_view p = rootRelPath( ing, f );
            const std::size_t slash = p.find( '/' );
            holderTop.emplace_back( h, slash == std::string_view::npos ? std::string_view() : p.substr( 0, slash ) );
        }
    }
    const auto topLess = []( const std::pair<std::uint32_t, std::string_view>& a, const std::pair<std::uint32_t, std::string_view>& b ) noexcept
    { return a.first != b.first ? a.first < b.first : sortutil::svLess( a.second, b.second ); };
    std::sort( holderTop.begin(), holderTop.end(), topLess );
    const auto sameHolder = []( const auto& a, const auto& b ) noexcept { return a.first == b.first; };
    std::vector<std::uint32_t> out;   // built in holder order: sorted
    for( std::size_t i = 0, j = 0; i < holderTop.size(); i = j )
    {
        j = runEnd( holderTop, i, sameHolder );
        if( ( j - i ) - longestRun( holderTop, i, j ) >= kVendoredSpreadMinFiles )   // outside its main top-level directory
        {
            out.push_back( holderTop[i].first );
        }
    }
    return out;
}

// VENDORED: the roots of foreign-holder subtrees (see the banner), sorted; empty when the tree has no foreign holder.
inline std::vector<std::string_view> vendoredRoots( const IngestResult& ing, const std::vector<char>& code )
{
    if( ing.fileHealth.size() != ing.files.size() )
    {
        return {};
    }
    const std::uint32_t own = ownHolder( ing, code );
    const std::vector<std::uint32_t> project = projectHolders( ing, code, own );
    // (dir, holder) per code file per ancestor, and dir alone: sorted runs are the counts
    std::vector<std::pair<std::string_view, std::uint32_t>> dirHolder;
    std::vector<std::string_view> dirCode;
    bool anyForeign = false;
    for( std::uint32_t f = 0; f < code.size(); ++f )
    {
        if( code[f] == 0 )
        {
            continue;
        }
        const std::uint32_t h = ing.fileHealth[f].copyrightHolder;
        anyForeign = anyForeign || ( h != 0 && h != own );
        for( const std::string_view d : ancestorDirs( rootRelPath( ing, f ) ) )
        {
            dirHolder.emplace_back( d, h );
            dirCode.push_back( d );
        }
    }
    if( !anyForeign )
    {
        return {};
    }
    const auto pairLess = []( const std::pair<std::string_view, std::uint32_t>& a, const std::pair<std::string_view, std::uint32_t>& b ) noexcept
    { return a.first != b.first ? sortutil::svLess( a.first, b.first ) : a.second < b.second; };
    std::sort( dirHolder.begin(), dirHolder.end(), pairLess );
    std::sort( dirCode.begin(), dirCode.end(), sortutil::svLess );
    const auto countHolder = [ & ]( std::string_view d, std::uint32_t h )
    {
        const auto [lo, hi] = sortutil::equalRange( dirHolder.begin(), dirHolder.end(), std::pair{ d, h }, pairLess );
        return std::size_t( hi - lo );
    };
    const auto countCode = [ & ]( std::string_view d )
    {
        const auto [lo, hi] = sortutil::equalRange( dirCode.begin(), dirCode.end(), d, sortutil::svLess );
        return std::size_t( hi - lo );
    };
    std::vector<std::string_view> roots;
    for( std::uint32_t f = 0; f < code.size(); ++f )
    {
        const std::uint32_t h = code[f] != 0 ? ing.fileHealth[f].copyrightHolder : 0;
        if( h == 0 || h == own || sortutil::binarySearch( project.begin(), project.end(), h ) )
        {
            continue;
        }
        for( const std::string_view d : ancestorDirs( rootRelPath( ing, f ) ) )
        {
            const std::size_t mine = countHolder( d, h );
            if( mine >= 2 && mine * 100 >= std::size_t( kVendoredHolderPct ) * countCode( d ) )
            {
                roots.push_back( d );
                break;   // the shallowest qualifying directory is the root
            }
        }
    }
    std::sort( roots.begin(), roots.end(), sortutil::svLess );
    roots.erase( std::unique( roots.begin(), roots.end() ), roots.end() );
    return roots;
}

// the vendored root enclosing `p`, or empty
inline std::string_view enclosingRoot( std::string_view p, const std::vector<std::string_view>& roots )
{
    for( const std::string_view d : ancestorDirs( p ) )
    {
        if( sortutil::binarySearch( roots.begin(), roots.end(), d, sortutil::svLess ) )
        {
            return d;
        }
    }
    return {};
}

// SELF-CONTAINED (see the banner): keep the roots whose files' references to names the tree defines (bodied code, in at most
// kAmalgamMaxKeyFiles files: a common name is no evidence) resolve inside the root at least (100 - kVendoredMaxHostRefPct)% of the
// time. A root with no such reference is kept: it shows no knowledge of its host.
inline constexpr std::uint32_t kNoRoot = ~0u;

// per file, the index into `roots` (sorted) of the root enclosing it, or kNoRoot
inline std::vector<std::uint32_t> rootIndexOfFiles( const IngestResult& ing, const std::vector<char>& code, const std::vector<std::string_view>& roots )
{
    std::vector<std::uint32_t> rootOf( ing.files.size(), kNoRoot );
    for( std::uint32_t f = 0; f < code.size(); ++f )
    {
        const std::string_view r = code[f] != 0 ? enclosingRoot( rootRelPath( ing, f ), roots ) : std::string_view();
        if( !r.empty() )
        {
            rootOf[f] = std::uint32_t( sortutil::lowerBound( roots.begin(), roots.end(), r, sortutil::svLess ) - roots.begin() );
        }
    }
    return rootOf;
}

// (name hash, defining file) of every bodied code definition, sorted and unique
inline std::vector<std::pair<std::uint64_t, std::uint32_t>> bodiedNameFiles( const IngestResult& ing, const std::vector<char>& code )
{
    std::vector<std::pair<std::uint64_t, std::uint32_t>> nameFile;
    for( const Symbol& s : ing.symbols )
    {
        if( isCodeKind( s.kind ) && s.fileId < code.size() && code[s.fileId] != 0 && s.endByte > s.sigEndByte )
        {
            nameFile.emplace_back( hashutil::fnv1a64( s.name ), s.fileId );
        }
    }
    std::sort( nameFile.begin(), nameFile.end() );
    nameFile.erase( std::unique( nameFile.begin(), nameFile.end() ), nameFile.end() );
    return nameFile;
}

// bodied code definitions per root index, and in the whole tree (the last slot)
inline std::vector<std::size_t> rootDefCounts( const IngestResult& ing, const std::vector<char>& code, const std::vector<std::uint32_t>& rootOf, std::size_t nRoots )
{
    std::vector<std::size_t> defs( nRoots + 1, 0 );
    for( const Symbol& s : ing.symbols )
    {
        if( isCodeKind( s.kind ) && s.fileId < code.size() && code[s.fileId] != 0 && s.endByte > s.sigEndByte )
        {
            ++defs[nRoots];
            if( rootOf[s.fileId] != kNoRoot )
            {
                ++defs[rootOf[s.fileId]];
            }
        }
    }
    return defs;
}

inline std::vector<std::string_view> selfContainedRoots( const IngestResult& ing, const std::vector<char>& code, std::vector<std::string_view> roots )
{
    if( roots.empty() )
    {
        return roots;
    }
    const std::vector<std::uint32_t> rootOf = rootIndexOfFiles( ing, code, roots );
    const std::vector<std::pair<std::uint64_t, std::uint32_t>> nameFile = bodiedNameFiles( ing, code );
    std::vector<std::array<std::size_t, 2>> innerHost( roots.size(), { 0, 0 } );
    for( const Reference& r : ing.references )
    {
        const std::uint32_t root = r.fileId < rootOf.size() && !r.isDocLink && !r.isCompose ? rootOf[r.fileId] : kNoRoot;
        if( root == kNoRoot )
        {
            continue;
        }
        const auto [lo, hi] = sortutil::equalRange( nameFile.begin(), nameFile.end(), hashutil::fnv1a64( r.calleeName.str() ), {},
                                                    &std::pair<std::uint64_t, std::uint32_t>::first );
        if( lo == hi || std::size_t( hi - lo ) > kAmalgamMaxKeyFiles )
        {
            continue;
        }
        // bounded: at most kAmalgamMaxKeyFiles definitions per name reach this scan
        const bool inside = std::any_of( lo, hi, [ & ]( const std::pair<std::uint64_t, std::uint32_t>& d ) { return rootOf[d.second] == root; } );
        ++innerHost[root][inside ? 0 : 1];
    }
    const std::vector<std::size_t> defs = rootDefCounts( ing, code, rootOf, roots.size() );
    std::vector<std::string_view> kept;
    for( std::size_t k = 0; k < roots.size(); ++k )
    {
        const bool minority = defs[k] * 100 < std::size_t( kVendoredMaxDefPct ) * defs[roots.size()];
        const std::size_t seen = innerHost[k][0] + innerHost[k][1];
        if( minority && ( seen == 0 || innerHost[k][1] * 100 < std::size_t( kVendoredMaxHostRefPct ) * seen ) )
        {
            kept.push_back( roots[k] );
        }
    }
    return kept;
}

inline bool isDocsTierPath( std::string_view p ) noexcept
{
    const std::size_t slash = p.rfind( '/' );
    const std::string_view base = slash == std::string_view::npos ? p : p.substr( slash + 1 );
    return base.contains( ".stories." ) || std::ranges::any_of( kDocsTierDirs, [ p ]( std::string_view seg ) { return p.starts_with( seg ); } );
}
}   // namespace noise_detail

// The per-file verdict for this task. Pure over (ing, task, switch); every count is exact.
inline NoiseTiers classifyNoiseTiers( const IngestResult& ing, std::string_view task, NoiseTierSwitch sw = noiseTierSwitch() )
{
    NoiseTiers out;
    if( !sw.any() || ing.files.empty() )
    {
        return out;
    }
    const std::vector<char> code = noise_detail::codeFiles( ing );
    const std::size_t codeCount = std::size_t( std::ranges::count( code, char( 1 ) ) );
    const std::string lowerTask = strkern::lowerAsciiCopy( task );
    std::vector<std::uint8_t> kind( ing.files.size(), 0 );
    const auto commit = [ & ]( const std::vector<char>& hit, NoiseKind k )
    {
        const std::size_t covered = std::size_t( std::ranges::count( hit, char( 1 ) ) );
        if( covered == 0 || noise_detail::overCoverCap( covered, codeCount, k == NoiseKind::Docs ? kDocsTierMaxCoverPct : kNoiseTierMaxCoverPct ) )
        {
            return;
        }
        for( std::size_t f = 0; f < hit.size(); ++f )
        {
            if( hit[f] != 0 && kind[f] == 0 )
            {
                kind[f] = std::uint8_t( k );
            }
        }
    };
    if( sw.amalgam )
    {
        commit( noise_detail::amalgamFiles( ing, code ), NoiseKind::Amalgam );
    }
    if( sw.vendored )
    {
        const std::vector<std::string_view> roots = noise_detail::selfContainedRoots( ing, code, noise_detail::vendoredRoots( ing, code ) );
        std::vector<char> hit( ing.files.size(), 0 );
        for( std::uint32_t f = 0; f < ing.files.size() && !roots.empty(); ++f )
        {
            const std::string_view p = rootRelPath( ing, f );
            const std::string_view root = noise_detail::enclosingRoot( p, roots );
            if( root.empty() )
            {
                continue;
            }
            const std::size_t slash = root.rfind( '/' );
            const std::string_view rootName = slash == std::string_view::npos ? root : root.substr( slash + 1 );
            const bool named = ( rootName.size() >= kVendoredStemMinBytes && taskNamesWord( lowerTask, strkern::lowerAsciiCopy( rootName ) ) )
                            || taskNamesFileStem( p, lowerTask );
            if( named )
            {
                ++out.exempt[std::size_t( NoiseKind::Vendored )];
                continue;
            }
            hit[f] = 1;
        }
        commit( hit, NoiseKind::Vendored );
    }
    if( sw.docs && std::ranges::none_of( kDocsTierTaskCues, [ & ]( std::string_view cue ) { return taskNamesWord( lowerTask, cue ); } ) )
    {
        std::vector<char> hit( ing.files.size(), 0 );
        for( std::uint32_t f = 0; f < ing.files.size(); ++f )
        {
            if( code[f] != 0 && noise_detail::isDocsTierPath( rootRelPath( ing, f ) ) )
            {
                hit[f] = 1;
            }
        }
        commit( hit, NoiseKind::Docs );
    }
    if( std::ranges::any_of( kind, []( std::uint8_t k ) { return k != 0; } ) )
    {
        out.kindOfFile = std::move( kind );
    }
    return out;
}

// Fold the verdict into the per-symbol tier vector (min(): never lifts, never compounds) and count, per kind, the FILES it lowered.
inline void applyNoiseTiers( const IngestResult& ing, NoiseTiers& noise, std::vector<float>& tierMul )
{
    if( noise.kindOfFile.empty() )
    {
        return;
    }
    std::vector<char> lowered( ing.files.size(), 0 );
    for( std::size_t i = 0; i < ing.symbols.size() && i < tierMul.size(); ++i )
    {
        const std::uint32_t f = ing.symbols[i].fileId;
        if( f < noise.kindOfFile.size() && noise.kindOfFile[f] != 0 && tierMul[i] > kRankTierDemoMul )
        {
            tierMul[i] = kRankTierDemoMul;
            lowered[f] = 1;
        }
    }
    for( std::size_t f = 0; f < lowered.size(); ++f )
    {
        if( lowered[f] != 0 )
        {
            ++noise.demoted[noise.kindOfFile[f]];
        }
    }
}

// The disclosure, appended to route= (filter.h routeNoteOf's convention: empty when nothing was lowered). No "--" (XML comment).
inline std::string noiseTierNote( const NoiseTiers& noise )
{
    if( !noise.any() )
    {
        return {};
    }
    static constexpr std::array<std::string_view, 4> kWords = { "", "amalgamated copies", "vendored", "docs/demos" };
    std::string note = "; noise tiers x" + shapeFactorText( kShapeDocMulPct ) + ":";
    bool first = true;
    for( std::size_t k = 1; k < 4; ++k )
    {
        if( noise.demoted[k] == 0 )
        {
            continue;
        }
        note += first ? " " : ", ";
        first = false;
        note += std::string( kWords[k] ) + " " + std::to_string( noise.demoted[k] ) + ( noise.demoted[k] == 1 ? " file" : " files" );
        if( noise.exempt[k] > 0 )
        {
            note += " (" + std::to_string( noise.exempt[k] ) + " named by the task, kept)";
        }
    }
    return note;
}

// The machine form, for --format=candidates' noise_tiers= root attribute: "amalgam:2,vendored:31". Empty when nothing was lowered.
inline std::string noiseTierTag( const NoiseTiers& noise )
{
    return kindCountsValue( noise.demoted, kNoiseKindTags );
}
}   // namespace rw
