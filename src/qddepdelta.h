#pragma once
// qddepdelta.h — DEP-DELTA: --quality-delta states the dependency changes a diff makes to a manifest, one <dep> fact per change.
//
// WHY. Agents add a package instead of reusing what the tree already has (the reuse-first skill exists for it), and loosen or lower
// a version to make an install pass. The diff shows it, but in a hunk nobody reads. This reads the manifests the change touched,
// base side and judged side, and says per dependency: added, removed, downgraded or loosened, with the manifest line, the version
// text before and after, and the in-tree package or the other manifest that already has it when the tree holds one.
//
// A FACT, NEVER A VERDICT. The <deps> section is never a row: regressions=, gating= and the exit code never read it (like <improved>).
// No allowlist file is read. Bytes: a change that touches no manifest dependency prints nothing at all.
//
// MANIFESTS. package.json (dependencies, devDependencies, peerDependencies, optionalDependencies: formanifest.h's JSON walk);
// Cargo.toml (every Cargo dependency table, through formanifest.h's TOML reader); pyproject.toml (PEP 621 `dependencies`,
// `[project.optional-dependencies]`, `[dependency-groups]`, `[build-system] requires`, and Poetry's dependency tables through
// formanifest.h); requirements*.txt; go.mod (require lines: an `// indirect` one is in the build already, so it never makes an add
// or a remove, and a module a `replace` points at a local directory is this tree's own); CMakeLists.txt find_package and
// FetchContent_Declare (formanifest.h's CMake call walk). Lockfiles are never read. A manifest under node_modules/, vendor/,
// third_party/, fixtures/, testdata/ or benchmarks/ is someone else's (formanifest.h kManifestSkipDirs).
//
// WHAT IS A CHANGE. A dependency is its name within one manifest: a move between tables of one manifest is no change. In-tree
// dependencies (a Cargo or Poetry `path =`, npm `workspace:` / `file:` / `link:`, a go module replaced by a
// local directory) are this tree's code: never an add or a remove. A version is read as a range [lo, hi): downgrade = lo fell to a
// lower version; loosen = lo was dropped (any version now), or lo is unchanged and hi rose (an exact pin became a range, a caret
// became >=). An upgrade, a tightening, and a spec this cannot read as a range (a git source, an npm `||` set, a commit tag) print
// nothing.
#include "crossref.h"      // crossref::catFileBatch / isBlobSha — the read-only blob reader qd's base side already uses (qdbestsince.h)
#include "formanifest.h"   // manifest_detail: forEachJsonKey, readToml + cargoTable / pyprojectTable, forEachCMakeCall, kManifestSkipDirs
#include "quality.h"       // forEachGitNulRecord: the streamed `git -z` reader changedFilesBetween uses

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace rw::quality
{

// ── one manifest, one side ───────────────────────────────────────────────────────────────────────────────────────────────────────
enum class DepDialect : std::uint8_t
{
    Npm,      // bare 1.2.3 is exact, 1.2 / 1.x a wildcard, ^ ~ caret / tilde
    Cargo,    // bare 1.2 is a caret
    Poetry,   // bare 1.2.3 is exact (also a FetchContent GIT_TAG that is a version)
    Pep440,   // == ~= >= <= != > < ===, comma-separated (requirements, PEP 621 arrays, find_package's >= / ==)
    Go,       // one minimum version (minimal version selection): only a downgrade is a change
    Opaque    // no range: a git source, a commit tag
};

// One dependency a manifest declares: its name as the ecosystem compares it (Python names as pip compares them), the version text,
// the line, the table it sits in.
struct DepDecl
{
    std::string   name;
    std::string   spec;            // the version text as written ("" = any version)
    std::uint32_t line = 0;
    std::string   table;           // dependencies, dev-dep, requirements, require, find_package, ..
    DepDialect    dialect = DepDialect::Pep440;
    bool          inTree  = false; // this tree's own code: never an add or a remove
};

// What one manifest text declares and defines.
struct DepManifest
{
    std::vector<DepDecl>     decls;   // the first declaration of each name, in reading order
    std::vector<std::string> known;   // go: indirect requirements (in the build already: never an add or a remove)
    std::string              self;    // the package, crate or module this manifest defines ("" = none)
    std::uint32_t            selfLine = 0;
};

namespace depdetail
{
// A Python distribution name as pip compares it (PEP 503): lowercase, every run of `-` `_` `.` one `-`.
inline std::string pyName( std::string_view n )
{
    std::string out;
    for( const char c : n )
    {
        const bool sep = c == '-' || c == '_' || c == '.';
        if( !( sep && !out.empty() && out.back() == '-' ) )
        {
            out += sep ? '-' : char( lexLowerByte( static_cast<unsigned char>( c ) ) );
        }
    }
    return out;
}

// Keep the first declaration of each name (a target-specific Cargo table repeats a crate; the first one is the one compared).
inline void addDecl( DepManifest& m, DepDecl d )
{
    if( !d.name.empty() && !std::ranges::contains( m.decls, d.name, &DepDecl::name ) )
    {
        m.decls.push_back( std::move( d ) );
    }
}

// An npm version text that is this tree's own code: a workspace, a local file or directory, a link.
inline bool npmInTree( std::string_view spec ) noexcept
{
    return spec.starts_with( "workspace:" ) || spec.starts_with( "file:" ) || spec.starts_with( "link:" ) || spec.starts_with( "portal:" )
        || spec.starts_with( "./" ) || spec.starts_with( "../" );
}

inline DepManifest readNpm( std::string_view text )
{
    DepManifest m;
    manifest_detail::forEachJsonKey( text, [ & ]( int depth, std::string_view top, std::string_view key, std::string_view val, std::uint32_t line )
    {
        if( depth == 1 && key == "name" && m.self.empty() )
        {
            m.self.assign( val );
            m.selfLine = line;
        }
        const std::optional<ManifestKind> k = depth == 2 ? manifest_detail::packageJsonMemberKind( top ) : std::nullopt;
        if( k && manifest_detail::isDependencyKind( *k ) )
        {
            addDecl( m, DepDecl{ std::string( key ), std::string( val ), line, std::string( top ), DepDialect::Npm, npmInTree( val ) } );
        }
    } );
    return m;
}

// The value of `key = ..` inside a TOML inline table text (`{ version = "1", features = [..] }`), or nullopt.
inline std::optional<std::string_view> inlineTableValue( std::string_view table, std::string_view key )
{
    for( std::size_t at = table.find( key ); at != std::string_view::npos; at = table.find( key, at + 1 ) )
    {
        const bool             starts = at > 0 && ( table[at - 1] == '{' || table[at - 1] == ',' || table[at - 1] == ' ' );
        const std::string_view rest   = trimWs( table.substr( at + key.size() ) );
        if( starts && rest.starts_with( '=' ) )
        {
            return trimWs( rest.substr( 1 ) );
        }
    }
    return std::nullopt;
}

// One sub-key of a TOML dependency (`version`, `git`, `path`, `workspace`, from an inline table, a dotted key or a [dependencies.x] table).
// `workspace = true` (Cargo) takes the dependency the workspace root declares: an external dependency whose version is read there, so
// its spec is "workspace", a text no range is read from. `path =` is this tree's own code. `package =` (Cargo) renames: the key is
// the name the code uses, the package is the one fetched, so the dependency is named by `package =`.
inline void applyTomlSubKey( std::string_view sub, std::string_view value, DepDecl& d )
{
    if( sub == "version" )
    {
        d.spec.assign( epdetail::tomlStringValue( value ).value_or( std::string_view() ) );
    }
    else if( sub == "git" || sub == "workspace" )
    {
        d.spec.assign( sub );
        d.dialect = DepDialect::Opaque;
    }
    else if( sub == "package" && !epdetail::tomlStringValue( value ).value_or( std::string_view() ).empty() )
    {
        d.name.assign( *epdetail::tomlStringValue( value ) );
    }
    d.inTree = d.inTree || sub == "path";
}

// One TOML dependency value: a string is the version; an inline table's `version`, `git`, `path`, `workspace` and `package` keys are read.
inline void tomlDepValue( std::string_view value, DepDecl& d )
{
    value = trimWs( value );
    if( const std::optional<std::string_view> s = epdetail::tomlStringValue( value ) )
    {
        d.spec.assign( *s );
        return;
    }
    for( const std::string_view sub : { std::string_view( "git" ), std::string_view( "version" ), std::string_view( "path" ), std::string_view( "workspace" ),
                                       std::string_view( "package" ) } )
    {
        if( const std::optional<std::string_view> v = value.starts_with( '{' ) ? inlineTableValue( value, sub ) : std::nullopt )
        {
            applyTomlSubKey( sub, *v, d );
        }
    }
}

// A TOML `key = value` line: its key parts (empty when the line holds no key) and its value text.
using TomlKeyValue = std::pair<std::vector<std::string>, std::string_view>;
inline TomlKeyValue tomlKeyValue( std::string_view t )
{
    const std::size_t eq    = epdetail::tomlKeyEnd( t );
    const bool        keyed = eq != std::string_view::npos && !t.starts_with( '#' );
    return keyed ? TomlKeyValue{ epdetail::tomlKeyParts( t.substr( 0, eq ) ), t.substr( eq + 1 ) } : TomlKeyValue{};
}

// The value `first` that line `at` starts, joined with the lines after it while an inline table it opens stays open (TOML 1.1 lets
// `multi = { version = "2",` continue on the next line).
inline std::string tomlValueFrom( std::string_view text, std::uint32_t at, std::string_view first )
{
    std::string value( first );
    int         open = manifest_detail::tomlDelimDelta( first, '{', '}' );
    darkflags::forEachLine( text, [ & ]( std::string_view raw, std::uint32_t n )
    {
        if( n > at && open > 0 )
        {
            const std::string_view t = trimWs( raw );
            value.append( " " ).append( t );
            open += manifest_detail::tomlDelimDelta( t, '{', '}' );
        }
    } );
    return value;
}

// The keys under the `[dependencies.name]` header on line `at`, up to the next table.
inline void tomlTableKeysAt( std::string_view text, std::uint32_t at, DepDecl& d )
{
    bool done = false;
    darkflags::forEachLine( text, [ & ]( std::string_view raw, std::uint32_t n )
    {
        const std::string_view t = trimWs( raw );
        done = done || ( n > at && t.starts_with( '[' ) );
        const auto [ key, value ] = n > at && !done ? tomlKeyValue( t ) : TomlKeyValue{};
        if( !key.empty() )
        {
            applyTomlSubKey( key.back(), value, d );
        }
    } );
}

// The spec of the dependency a formanifest TOML reader found on line `d.line`: `name = <value>`, a dotted `name.<sub> = ..`, or a
// `[dependencies.name]` header whose keys follow.
inline void tomlDepAt( std::string_view text, DepDecl& d )
{
    const std::string_view t = manifest_detail::lineOf( text, d.line );
    if( t.starts_with( '[' ) )
    {
        tomlTableKeysAt( text, d.line, d );
        return;
    }
    const auto [ key, value ] = tomlKeyValue( t );
    if( key.size() == 1 )
    {
        tomlDepValue( tomlValueFrom( text, d.line, trimWs( value ) ), d );   // name = "1.2" / name = { version = .. }
    }
    else if( !key.empty() )
    {
        applyTomlSubKey( key.back(), value, d );   // name.version = ..
    }
}

// The dependencies a formanifest TOML reader (cargoTable / pyprojectTable) finds, each one's spec read off its own line(s).
template<class TableOf>
inline void readTomlDeps( std::string_view text, TableOf&& tableOf, DepDialect dialect, bool python, DepManifest& m )
{
    std::vector<ManifestEntry> entries;
    manifest_detail::readToml( text, tableOf, entries );
    for( const ManifestEntry& e : entries )
    {
        if( e.kind == ManifestKind::Package && m.self.empty() )
        {
            m.self     = python ? pyName( e.name ) : e.name;
            m.selfLine = e.line;
        }
        if( !manifest_detail::isDependencyKind( e.kind ) )
        {
            continue;
        }
        DepDecl d{ python ? pyName( e.name ) : e.name, {}, e.line, std::string( kManifestKindTags[ std::to_underlying( e.kind ) ] ), dialect, false };
        tomlDepAt( text, d );
        addDecl( m, std::move( d ) );
    }
}

// A PEP 508 requirement (`name[extra] >=1.2, <2 ; marker`, `name @ url`): its pip-compared name and version text, or nullopt.
inline std::optional<std::pair<std::string, std::string>> pep508( std::string_view req )
{
    req = trimWs( req.substr( 0, req.find( ';' ) ) );
    const std::size_t nameEnd = std::min( req.find_first_not_of( "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-" ), req.size() );
    if( nameEnd == 0 )
    {
        return std::nullopt;
    }
    std::string_view rest = trimWs( req.substr( nameEnd ) );
    if( rest.starts_with( '[' ) )
    {
        rest = trimWs( rest.substr( std::min( rest.find( ']' ) + 1, rest.size() ) ) );   // npos + 1 == 0: an unclosed extra reads as no spec
    }
    if( rest.starts_with( '@' ) )
    {
        return std::pair{ pyName( req.substr( 0, nameEnd ) ), std::string( "url" ) };
    }
    if( rest.starts_with( '(' ) && rest.ends_with( ')' ) )
    {
        rest = trimWs( rest.substr( 1, rest.size() - 2 ) );
    }
    return std::pair{ pyName( req.substr( 0, nameEnd ) ), std::string( rest ) };
}

inline void addPep508( std::string_view req, std::uint32_t line, std::string_view table, DepManifest& m )
{
    if( const auto r = pep508( req ) )
    {
        addDecl( m, DepDecl{ r->first, r->second, line, std::string( table ), r->second == "url" ? DepDialect::Opaque : DepDialect::Pep440, false } );
    }
}

// requirements*.txt: one requirement per line; comments, options (-r, -e, --hash ..) and bare URLs are not requirements.
inline DepManifest readRequirements( std::string_view text )
{
    DepManifest m;
    darkflags::forEachLine( text, [ & ]( std::string_view raw, std::uint32_t n )
    {
        const std::size_t      hash = raw.find( " #" );
        const std::string_view t    = trimWs( raw.substr( 0, raw.starts_with( '#' ) ? 0 : hash ) );
        if( !t.empty() && t.front() != '-' && !t.substr( 0, t.find( '@' ) ).contains( "://" ) )
        {
            addPep508( t, n, "requirements", m );
        }
    } );
    return m;
}

// The PEP 621 array a pyproject table header + key opens, as the table name a row prints, or "" when it holds no requirements.
inline std::string pep621Table( const std::vector<std::string>& h, std::string_view key )
{
    const bool project = h.size() == 1 && h[0] == "project" && key == "dependencies";
    const bool extra   = h.size() == 2 && h[0] == "project" && h[1] == "optional-dependencies";
    const bool group   = h.size() == 1 && h[0] == "dependency-groups";
    const bool build   = h.size() == 1 && h[0] == "build-system" && key == "requires";
    return project ? "dependencies" : extra ? "optional:" + std::string( key ) : group ? "group:" + std::string( key ) : build ? "build-system" : std::string();
}

// Every quoted string of one line of a requirements array, each a PEP 508 requirement on that line.
inline void pep621Strings( std::string_view v, std::uint32_t line, std::string_view table, DepManifest& m )
{
    for( std::size_t i = 0; i < v.size() && v[i] != '#'; ++i )
    {
        if( v[i] == '"' || v[i] == '\'' )
        {
            const std::size_t close = manifest_detail::tomlQuotedEnd( v, i );
            addPep508( v.substr( i + 1, close - i - 1 ), line, table, m );
            i = close;
        }
    }
}

// pyproject.toml PEP 621 requirement arrays (a single line or many): [project] dependencies, [project.optional-dependencies] X,
// [dependency-groups] X, [build-system] requires.
inline void readPep621( std::string_view text, DepManifest& m )
{
    std::vector<std::string> header;
    std::string              table;   // the array being read ("" = none)
    int                      depth = 0;
    darkflags::forEachLine( text, [ & ]( std::string_view raw, std::uint32_t n )
    {
        const std::string_view t = trimWs( raw );
        if( depth > 0 )
        {
            pep621Strings( t, n, table, m );
            depth = std::max( 0, depth + manifest_detail::tomlBracketDelta( t ) );
            return;
        }
        if( t.starts_with( '[' ) )
        {
            bool array = false;
            header     = epdetail::tomlHeaderParts( t, array );
            return;
        }
        const auto [ key, rest ] = tomlKeyValue( t );
        table = key.size() == 1 ? pep621Table( header, key[0] ) : std::string();
        const std::string_view value = table.empty() ? std::string_view() : trimWs( rest );
        if( value.starts_with( '[' ) )
        {
            pep621Strings( value, n, table, m );
            depth = std::max( 0, manifest_detail::tomlBracketDelta( value ) );
        }
    } );
}

inline DepManifest readPyproject( std::string_view text )
{
    DepManifest m;
    readTomlDeps( text, manifest_detail::pyprojectTable, DepDialect::Poetry, /*python=*/true, m );
    readPep621( text, m );
    return m;
}

inline DepManifest readCargo( std::string_view text )
{
    DepManifest m;
    readTomlDeps( text, manifest_detail::cargoTable, DepDialect::Cargo, /*python=*/false, m );
    return m;
}

// A go.mod `replace` line's module, when it points at a local directory (`=> ./x`, `=> ../x`, `=> /x`), else "".
inline std::string_view goLocalReplace( std::string_view t )
{
    const std::size_t arrow = t.find( "=>" );
    const std::string_view target = arrow == std::string_view::npos ? std::string_view() : trimWs( t.substr( arrow + 2 ) );
    const bool local = target.starts_with( "./" ) || target.starts_with( "../" ) || target.starts_with( '/' );
    const std::string_view lhs = local ? trimWs( t.substr( 0, arrow ) ) : std::string_view();
    return lhs.substr( 0, lhs.find_first_of( " \t" ) );
}

// A go.mod line's directive and its arguments, the `//` comment cut: inside a `require (` / `replace (` block the block's directive
// and the whole line, else the line's first word and the rest.
inline std::pair<std::string_view, std::string_view> goDirective( std::string_view full, std::string_view block )
{
    const std::string_view t = trimWs( full.substr( 0, full.find( "//" ) ) );
    if( !block.empty() )
    {
        return { block, t };
    }
    const std::string_view verb = t.substr( 0, t.find_first_of( " \t" ) );
    return { verb, trimWs( t.substr( verb.size() ) ) };
}

// One `require` entry (`module version`): an `// indirect` one is in the build already (known), any other a declaration.
inline void addGoRequire( std::string_view args, std::string_view full, std::uint32_t n, DepManifest& m )
{
    const std::string_view mod = args.substr( 0, args.find_first_of( " \t" ) );
    if( mod.empty() )
    {
        return;
    }
    if( full.contains( "// indirect" ) )
    {
        m.known.emplace_back( mod );
        return;
    }
    addDecl( m, DepDecl{ std::string( mod ), std::string( trimWs( args.substr( mod.size() ) ) ), n, "require", DepDialect::Go, false } );
}

// go.mod: `module`, `require` lines and blocks (indirect ones known, not declared), `replace` lines and blocks (a local target makes
// that module this tree's own).
inline DepManifest readGoMod( std::string_view text )
{
    DepManifest              m;
    std::vector<std::string> local;
    std::string_view         block;   // "require" / "replace" while inside `require (` / `replace (`
    darkflags::forEachLine( text, [ & ]( std::string_view raw, std::uint32_t n )
    {
        const std::string_view full          = trimWs( raw );
        const auto             [ verb, args ] = goDirective( full, block );
        if( !block.empty() && args.starts_with( ')' ) )
        {
            block = {};
        }
        else if( args == "(" )
        {
            block = verb == "require" || verb == "replace" ? verb : std::string_view();
        }
        else if( verb == "module" )
        {
            m.self.assign( args );
            m.selfLine = n;
        }
        else if( verb == "replace" && !goLocalReplace( args ).empty() )
        {
            local.emplace_back( goLocalReplace( args ) );
        }
        else if( verb == "require" )
        {
            addGoRequire( args, full, n, m );
        }
    } );
    for( DepDecl& d : m.decls )
    {
        d.inTree = std::ranges::contains( local, d.name );
    }
    return m;
}

// A find_package version argument (`1.2`, `1.2...3`, `1.2...<3`) as the spec a row prints: `>=1.2` (or `==1.2` with EXACT).
inline std::string findPackageSpec( std::string_view ver, bool exact )
{
    if( ver.empty() || ver.front() < '0' || ver.front() > '9' )
    {
        return {};
    }
    const std::size_t dots = ver.find( "..." );
    if( dots == std::string_view::npos )
    {
        return ( exact ? "==" : ">=" ) + std::string( ver );
    }
    const std::string_view max = ver.substr( dots + 3 );
    return ">=" + std::string( ver.substr( 0, dots ) ) + ( max.starts_with( '<' ) ? ",<" + std::string( max.substr( 1 ) ) : ",<=" + std::string( max ) );
}

// A FetchContent_Declare GIT_TAG (or "" for a URL source): a version-shaped tag (`v1.2.3`, `1.2`) is an exact pin, anything else
// (a commit, a branch) has no range.
inline DepDialect fetchTagDialect( std::string_view tag ) noexcept
{
    const std::string_view v = tag.starts_with( 'v' ) ? tag.substr( 1 ) : tag;
    const bool shaped = !v.empty() && v.front() >= '0' && v.front() <= '9' && v.contains( '.' )
                     && v.find_first_not_of( "0123456789." ) == std::string_view::npos;
    return shaped ? DepDialect::Poetry : DepDialect::Opaque;
}

inline constexpr std::array<manifest_detail::CMakeCommand, 2> kCMakeDepCommands { {
    { "find_package", ManifestKind::Dep },
    { "fetchcontent_declare", ManifestKind::Dep },
} };

// CMakeLists.txt: find_package( Name [version] [EXACT] .. ) and FetchContent_Declare( name .. GIT_TAG tag .. ).
inline DepManifest readCMake( std::string_view text )
{
    DepManifest m;
    manifest_detail::forEachCMakeCall( text, kCMakeDepCommands, [ & ]( const manifest_detail::CMakeCall& call )
    {
        const std::vector<std::string_view> w = manifest_detail::cmakeCallWords( call );
        if( w.empty() || w[0].contains( '$' ) )
        {
            return;
        }
        const bool find = call.command == kCMakeDepCommands[0].first;
        const auto tagAt = std::ranges::find( w, std::string_view( "GIT_TAG" ) );
        const std::string_view tag = tagAt != w.end() && tagAt + 1 != w.end() ? *( tagAt + 1 ) : std::string_view();
        DepDecl d{ std::string( w[0] ), find ? findPackageSpec( w.size() > 1 ? w[1] : std::string_view(), std::ranges::contains( w, std::string_view( "EXACT" ) ) ) : std::string( tag ),
                   call.line, find ? "find_package" : "FetchContent_Declare", find ? DepDialect::Pep440 : fetchTagDialect( tag ), false };
        addDecl( m, std::move( d ) );
    } );
    return m;
}

// The manifest formats this reads, by file name; requirements files by their `requirements*.txt` shape.
enum class DepEcosystem : std::uint8_t
{
    None,
    Npm,
    Cargo,
    Python,
    Go,
    CMake
};
inline constexpr std::array<std::pair<std::string_view, DepEcosystem>, 5> kDepManifestNames{ {
    { "package.json", DepEcosystem::Npm },
    { "Cargo.toml", DepEcosystem::Cargo },
    { "pyproject.toml", DepEcosystem::Python },
    { "go.mod", DepEcosystem::Go },
    { "CMakeLists.txt", DepEcosystem::CMake },
} };
inline DepEcosystem ecosystemOf( std::string_view rel ) noexcept
{
    const std::string_view b = manifest_detail::baseName( rel );
    if( b.starts_with( "requirements" ) && b.ends_with( ".txt" ) )
    {
        return DepEcosystem::Python;
    }
    const auto it = std::ranges::find( kDepManifestNames, b, &std::pair<std::string_view, DepEcosystem>::first );
    return it != kDepManifestNames.end() ? it->second : DepEcosystem::None;
}

inline DepManifest depsOfText( std::string_view rel, std::string_view text )
{
    switch( ecosystemOf( rel ) )
    {
        case DepEcosystem::Npm: return readNpm( text );
        case DepEcosystem::Cargo: return readCargo( text );
        case DepEcosystem::Python: return manifest_detail::baseName( rel ) == "pyproject.toml" ? readPyproject( text ) : readRequirements( text );
        case DepEcosystem::Go: return readGoMod( text );
        case DepEcosystem::CMake: return readCMake( text );
        case DepEcosystem::None: break;
    }
    return {};
}

// A manifest path this reads: a known format, not under a directory that holds someone else's package or a test's sample tree.
inline bool readsManifest( std::string_view rel )
{
    return ecosystemOf( rel ) != DepEcosystem::None
        && std::ranges::none_of( manifest_detail::kManifestSkipDirs, [ & ]( std::string_view seg ) { return hasDirSegment( rel, seg ); } );
}
}   // namespace depdetail

// ── versions as ranges ─────────────────────────────────────────────────────────────────────────────────────────────────────────────
using DepVersion = std::array<std::uint32_t, 4>;
inline constexpr DepVersion kDepVersionTop{ UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX };

// [lo, hi): every version the spec admits.
struct DepRange
{
    DepVersion lo{};
    DepVersion hi = kDepVersionTop;
};

namespace depdetail
{
// A version token: its numeric parts (a `v` prefix, then digits and dots; a suffix such as `-rc1`, `.post1`, `+build` is not
// compared), how many were written, and whether a wildcard part (`x`, `X`, `*`) ended them.
struct VersionText
{
    DepVersion  v{};
    std::size_t given    = 0;
    bool        wildcard = false;
};
inline std::optional<VersionText> parseVersion( std::string_view s )
{
    VersionText out;
    s = s.starts_with( 'v' ) ? s.substr( 1 ) : s;
    while( out.given < out.v.size() && !s.empty() )
    {
        if( s.front() == 'x' || s.front() == 'X' || s.front() == '*' )
        {
            out.wildcard = true;
            break;
        }
        const std::size_t digits = std::min( s.find_first_not_of( "0123456789" ), s.size() );
        if( digits == 0 || digits > 9 )
        {
            break;
        }
        std::uint32_t part = 0;
        for( const char c : s.substr( 0, digits ) )
        {
            part = part * 10u + std::uint32_t( c - '0' );
        }
        out.v[ out.given++ ] = part;
        s = s.substr( digits );
        s = s.size() > 1 && s.front() == '.' && ( std::isdigit( static_cast<unsigned char>( s[1] ) ) || s[1] == 'x' || s[1] == 'X' || s[1] == '*' ) ? s.substr( 1 ) : std::string_view();
    }
    return out.given > 0 || out.wildcard ? std::optional( out ) : std::nullopt;
}

// The first version past every version that starts with the parts through `at`: 1.2.3 bumped at 1 is 1.3.0.
inline DepVersion bumpedAt( const DepVersion& v, std::size_t at )
{
    DepVersion out{};
    for( std::size_t k = 0; k < at; ++k )
    {
        out[k] = v[k];
    }
    out[at] = v[at] + 1u;
    return out;
}

// The version right after `v` (the end of an exact pin's range).
inline DepVersion justPast( DepVersion v )
{
    v[3] += 1u;
    return v;
}

// ^: the leftmost non-zero written part may not change (^1.2 < 2, ^0.2 < 0.3, ^0.0.3 < 0.0.4; ^0 < 1).
inline DepVersion caretTop( const VersionText& t )
{
    std::size_t at = 0;
    while( at + 1 < t.given && t.v[at] == 0 )
    {
        ++at;
    }
    return bumpedAt( t.v, at );
}

// The ceiling a comparator that admits the version and what follows it up to a bound (`==` `=` `*` `^` `~` `~=`) puts over it, or
// nullopt for another operator.
inline std::optional<DepVersion> prefixCeiling( std::string_view op, const VersionText& t )
{
    const std::size_t last = t.given == 0 ? 0 : t.given - 1;
    if( op == "==" || op == "===" || op == "=" )
    {
        return t.wildcard || ( t.given < 3 && op == "=" ) ? bumpedAt( t.v, last ) : justPast( t.v );
    }
    if( op == "*" )
    {
        return t.given == 0 ? kDepVersionTop : bumpedAt( t.v, last );
    }
    if( op == "^" )
    {
        return caretTop( t );
    }
    if( op == "~" )
    {
        return bumpedAt( t.v, t.given >= 2 ? 1 : 0 );
    }
    if( op == "~=" )
    {
        return t.given >= 2 ? bumpedAt( t.v, t.given - 2 ) : kDepVersionTop;
    }
    return std::nullopt;
}

// One comparator applied to the range: lo rises, hi falls. False when `op` is no comparator this reads.
inline bool applyClause( std::string_view op, const VersionText& t, DepRange& r )
{
    DepVersion lo = t.v, hi = kDepVersionTop;
    if( const std::optional<DepVersion> top = prefixCeiling( op, t ) )
    {
        hi = *top;
    }
    else if( op == ">" )
    {
        lo = justPast( t.v );
    }
    else if( op == "<" || op == "<=" )
    {
        lo = {};
        hi = op == "<" ? t.v : justPast( t.v );
    }
    else if( op != ">=" )
    {
        return op == "!=";   // != excludes one version: the range stays as it is
    }
    r.lo = std::max( r.lo, lo );
    r.hi = std::min( r.hi, hi );
    return true;
}

// A bare version's comparator in each dialect: Cargo a caret; npm and Poetry exact when fully written, a wildcard otherwise; Go
// a minimum.
inline std::string_view bareOp( DepDialect d, const VersionText& t ) noexcept
{
    if( d == DepDialect::Cargo )
    {
        return "^";
    }
    if( d == DepDialect::Go )
    {
        return ">=";
    }
    return t.wildcard || ( d == DepDialect::Npm && t.given < 3 ) ? std::string_view( "*" ) : std::string_view( "==" );
}

inline constexpr std::array<std::string_view, 11> kDepOps{ "===", "==", "~=", ">=", "<=", "!=", "^", "~", ">", "<", "=" };
}   // namespace depdetail

// The range a version spec admits, or nullopt when it is not one this reads (a git source, an npm `||` set or hyphen range, a tag).
inline std::optional<DepRange> depRangeOf( std::string_view spec, DepDialect dialect )
{
    spec = trimWs( spec );
    if( dialect == DepDialect::Opaque || spec.contains( "||" ) || spec.contains( " - " ) || ( dialect == DepDialect::Go && spec.empty() ) )
    {
        return std::nullopt;
    }
    DepRange r;
    if( spec.empty() || spec == "*" || spec == "x" || spec == "latest" )
    {
        return r;
    }
    while( true )
    {
        spec = spec.substr( std::min( spec.find_first_not_of( " \t," ), spec.size() ) );
        if( spec.empty() )
        {
            return r;
        }
        const auto op = std::ranges::find_if( depdetail::kDepOps, [ & ]( std::string_view o ) { return spec.starts_with( o ); } );
        const std::string_view opText = op == depdetail::kDepOps.end() ? std::string_view() : *op;
        spec = trimWs( spec.substr( opText.size() ) );
        const std::size_t end = std::min( spec.find_first_of( " \t," ), spec.size() );
        const std::optional<depdetail::VersionText> t = depdetail::parseVersion( spec.substr( 0, end ) );
        if( !t || !depdetail::applyClause( opText.empty() ? depdetail::bareOp( dialect, *t ) : opText, *t, r ) )
        {
            return std::nullopt;
        }
        spec = spec.substr( end );
    }
}

// ── the change of one manifest ────────────────────────────────────────────────────────────────────────────────────────────────────
enum class DepChange : std::uint8_t
{
    Add,
    Remove,
    Downgrade,
    Loosen
};
inline constexpr std::array<std::string_view, 4> kDepChangeNames{ "add", "remove", "downgrade", "loosen" };

// One fact: what changed, the dependency, its version text before and after, the manifest line (a removal: the base version's).
struct DepFact
{
    DepChange     change = DepChange::Add;
    std::string   pkg;
    std::string   was;
    std::string   now;
    std::string   path;
    std::uint32_t line = 0;
    std::string   table;
    std::string   inTree;       // an add: `path:line` of this tree's package of that name ("" = none)
    std::string   declaredIn;   // an add: `path:line` of another manifest that already declares it ("" = none)
};

// Downgrade or loosen when the range `now` admits lower versions, or the same floor and more above; nothing otherwise.
inline std::optional<DepChange> versionChange( const DepDecl& was, const DepDecl& now )
{
    const std::optional<DepRange> a = was.spec == now.spec ? std::nullopt : depRangeOf( was.spec, was.dialect );
    const std::optional<DepRange> b = a ? depRangeOf( now.spec, now.dialect ) : std::nullopt;
    if( !b )
    {
        return std::nullopt;
    }
    if( b->lo < a->lo )
    {
        return b->lo == DepVersion{} && now.dialect != DepDialect::Go ? DepChange::Loosen : DepChange::Downgrade;   // a dropped floor admits any version
    }
    return b->lo == a->lo && b->hi > a->hi && now.dialect != DepDialect::Go ? std::optional( DepChange::Loosen ) : std::nullopt;
}

namespace depdetail
{
inline const DepDecl* declOf( const DepManifest& m, std::string_view name )
{
    const auto it = std::ranges::find( m.decls, name, &DepDecl::name );
    return it == m.decls.end() ? nullptr : &*it;
}
// A declaration that is a dependency on another package: not in-tree. A Go module the other side requires indirectly is in the
// build already, so it is not "absent" there.
inline bool external( const DepDecl* d ) noexcept
{
    return d != nullptr && !d->inTree;
}
inline DepFact factOf( DepChange c, const DepDecl* was, const DepDecl* now, const std::string& oldRel, const std::string& newRel )
{
    const DepDecl& at = now != nullptr ? *now : *was;
    return DepFact{ c, at.name, was != nullptr ? was->spec : std::string(), now != nullptr ? now->spec : std::string(), c == DepChange::Remove ? oldRel : newRel, at.line, at.table, {}, {} };
}
}   // namespace depdetail

// The facts of one manifest change: `was` / `now` the two sides (nullptr: the file did not exist there).
inline std::vector<DepFact> depFactsOf( const DepManifest* was, const std::string& oldRel, const DepManifest* now, const std::string& newRel )
{
    static const DepManifest none;
    const DepManifest& a = was != nullptr ? *was : none;
    const DepManifest& b = now != nullptr ? *now : none;
    std::vector<DepFact> out;
    for( const DepDecl& d : b.decls )
    {
        const DepDecl* old = depdetail::declOf( a, d.name );
        if( !d.inTree && !depdetail::external( old ) && !std::ranges::contains( a.known, d.name ) )
        {
            out.push_back( depdetail::factOf( DepChange::Add, nullptr, &d, oldRel, newRel ) );
        }
        const std::optional<DepChange> c = depdetail::external( old ) && !d.inTree ? versionChange( *old, d ) : std::nullopt;
        if( c )
        {
            out.push_back( depdetail::factOf( *c, old, &d, oldRel, newRel ) );
        }
    }
    for( const DepDecl& d : a.decls )
    {
        if( !d.inTree && !depdetail::external( depdetail::declOf( b, d.name ) ) && !std::ranges::contains( b.known, d.name ) )
        {
            out.push_back( depdetail::factOf( DepChange::Remove, &d, nullptr, oldRel, newRel ) );
        }
    }
    return out;
}

// ── the manifests a change touched (git) ──────────────────────────────────────────────────────────────────────────────────────────
// Every fact of a comparison, and what it could not read (a git call that failed, a manifest over the size ceiling): unread= on <deps>.
struct DepFacts
{
    std::vector<DepFact> rows;
    std::uint32_t        unread = 0;
    enum class DisclosureWhy : std::uint8_t
    {
        Unread
    };
    void disclose( DisclosureWhy ) noexcept { ++unread; }
};

// One touched manifest: its path on each side ("" = absent there) and its blob there (the judged side of the working-tree form is
// read from disk: newSha "").
struct ManifestTouch
{
    std::string oldRel, newRel;
    std::string oldSha, newSha;
    bool        untracked = false;
};


namespace depdetail
{
inline constexpr std::string_view kDepPathspecs = " -- ':(glob)**/package.json' ':(glob)**/Cargo.toml' ':(glob)**/pyproject.toml' ':(glob)**/requirements*.txt'"
                                                  " ':(glob)**/go.mod' ':(glob)**/CMakeLists.txt'";

inline std::string blobShaOf( std::string_view s )
{
    return s.find_first_not_of( '0' ) == std::string_view::npos ? std::string() : std::string( s );   // all zeros: absent, or not hashed (the working tree)
}
inline bool twoPaths( std::string_view status ) noexcept
{
    return status.starts_with( 'R' ) || status.starts_with( 'C' );
}

// `git diff --raw -z -M` over `range` (one commit: against the working tree): ":<mode> <mode> <sha> <sha> <status>", then one path
// (two for a rename or a copy). False when git did not answer.
inline bool rawDiffTouches( const std::string& root, const std::string& range, std::vector<ManifestTouch>& out )
{
    std::string status;
    std::size_t pending = 0;
    return forEachGitNulRecord( root, "diff --raw -z -M --no-abbrev --relative --no-ext-diff " + range + std::string( kDepPathspecs ), [ & ]( std::string_view rec )
    {
        if( pending == 0 )
        {
            const std::vector<std::string_view> meta = wsdetail::segmentsOf( rec, ' ' );
            if( rec.starts_with( ':' ) && meta.size() == 5 )
            {
                status.assign( meta[4] );
                pending = twoPaths( status ) ? 2 : 1;
                out.push_back( ManifestTouch{ {}, {}, blobShaOf( meta[2] ), blobShaOf( meta[3] ), false } );
            }
            return;
        }
        ManifestTouch& t = out.back();
        if( pending == 2 )
        {
            t.oldRel.assign( rec );   // a rename's source
        }
        else if( twoPaths( status ) || status != "D" )
        {
            t.newRel.assign( rec );
        }
        if( pending == 1 && !twoPaths( status ) && status != "A" )
        {
            t.oldRel.assign( rec );   // a modification or a deletion: the base side has this path
        }
        --pending;
    } );
}

// The working tree's untracked manifests (not ignored): added files git's diff does not list.
inline bool untrackedTouches( const std::string& root, std::vector<ManifestTouch>& out )
{
    return forEachGitNulRecord( root, "ls-files -z --others --exclude-standard" + std::string( kDepPathspecs ), [ & ]( std::string_view rec )
    {
        out.push_back( ManifestTouch{ {}, std::string( rec ), {}, {}, true } );
    } );
}

// A manifest file on disk, or nullopt when it is unreadable or over the size ceiling every manifest reader uses.
inline std::optional<std::string> readManifestFile( const std::string& disk )
{
    std::error_code      ec;
    const std::uintmax_t bytes = std::filesystem::file_size( disk, ec );
    std::optional<std::string> text = !ec && bytes <= kDefaultMaxFileBytes ? docparse::detail::readRegularFile( "manifest", disk ) : std::nullopt;
    return text && text->size() <= kDefaultMaxFileBytes ? text : std::nullopt;
}

// One touched manifest, both sides read.
struct TouchedManifest
{
    ManifestTouch              touch;
    std::optional<DepManifest> was, now;
};

// The blobs of every touch's git sides (the base side; the target's too in the pair form) through ONE `git cat-file --batch`: whether
// the batch answered, and the blobs by sha.
inline std::pair<bool, gtl::btree_map<std::string, std::string>> readTouchBlobs( const std::string& root, const std::vector<ManifestTouch>& touches, bool worktree )
{
    std::vector<std::string> shas;
    for( const ManifestTouch& t : touches )
    {
        for( const std::string* s : { &t.oldSha, worktree ? nullptr : &t.newSha } )
        {
            if( s != nullptr && crossref::isBlobSha( *s ) )
            {
                shas.push_back( *s );
            }
        }
    }
    sortutil::sortUnique( shas );
    gtl::btree_map<std::string, std::string> blob;
    const bool batched = crossref::catFileBatch( root, shas, [ & ]( const std::string& sha, std::string_view type, std::string_view bytes )
    {
        if( type == "blob" && bytes.size() <= kDefaultMaxFileBytes )
        {
            blob.emplace( sha, std::string( bytes ) );
        }
        return true;
    } );
    return { batched, std::move( blob ) };
}

// Read both sides of every touch: base blobs (and the target's in the pair form) from git, the working tree's side from disk. A side
// that could not be read is disclosed and the touch dropped (a half-read manifest would invent adds).
inline std::vector<TouchedManifest> readTouches( const std::string& root, const std::vector<ManifestTouch>& touches, bool worktree, DepFacts& facts )
{
    const auto [ batched, blob ] = readTouchBlobs( root, touches, worktree );
    std::vector<TouchedManifest> out;
    for( const ManifestTouch& t : touches )
    {
        const auto side = [ & ]( const std::string& rel, const std::string& sha, bool disk ) -> std::optional<std::string>
        {
            const auto it = blob.find( sha );
            return disk ? readManifestFile( root + "/" + rel ) : it != blob.end() ? std::optional( it->second ) : std::nullopt;
        };
        const std::optional<std::string> was = t.oldRel.empty() ? std::nullopt : side( t.oldRel, t.oldSha, false );
        const std::optional<std::string> now = t.newRel.empty() ? std::nullopt : side( t.newRel, t.newSha, worktree );
        if( ( !t.oldRel.empty() && !was ) || ( !t.newRel.empty() && !now ) || !batched )
        {
            DISCLOSE( facts, DepFacts::DisclosureWhy::Unread, "deps: a touched manifest could not be read (git, size ceiling): its facts are missing" );
            continue;
        }
        out.push_back( { t, was ? std::optional( depsOfText( t.oldRel, *was ) ) : std::nullopt, now ? std::optional( depsOfText( t.newRel, *now ) ) : std::nullopt } );
    }
    return out;
}

// How many of `a`'s declared names `b` declares too.
inline std::size_t sharedNames( const DepManifest& a, const DepManifest& b )
{
    return std::size_t( std::ranges::count_if( a.decls, [ & ]( const DepDecl& d ) { return declOf( b, d.name ) != nullptr; } ) );
}

// The one deleted (or untracked) touch of file name `base`, or nullptr when there is none or more than one.
inline TouchedManifest* soleTouchNamed( std::vector<TouchedManifest>& ts, std::string_view base, bool deleted )
{
    TouchedManifest* hit = nullptr;
    std::size_t      n   = 0;
    for( TouchedManifest& t : ts )
    {
        const bool         del = !t.touch.oldRel.empty() && t.touch.newRel.empty();
        const std::string& rel = deleted ? t.touch.oldRel : t.touch.newRel;
        if( ( deleted ? del : t.touch.untracked ) && manifest_detail::baseName( rel ) == base )
        {
            hit = &t;
            ++n;
        }
    }
    return n == 1 ? hit : nullptr;
}

// An unstaged move: git lists the old path as deleted and the new one as untracked. A deleted manifest and an untracked one are the
// same manifest moved when each is the only one of its file name on its side and at least half of the old one's names are in the new.
inline void pairUntrackedMoves( std::vector<TouchedManifest>& ts )
{
    const auto only = [ & ]( std::string_view base, bool deleted ) { return soleTouchNamed( ts, base, deleted ); };
    for( TouchedManifest& gone : ts )
    {
        TouchedManifest* moved = gone.was && !gone.now && gone.touch.newRel.empty() && only( manifest_detail::baseName( gone.touch.oldRel ), true ) == &gone
                               ? only( manifest_detail::baseName( gone.touch.oldRel ), false ) : nullptr;
        if( moved != nullptr && moved->now && 2 * sharedNames( *gone.was, *moved->now ) >= gone.was->decls.size() && !gone.was->decls.empty() )
        {
            gone.touch.newRel = moved->touch.newRel;
            gone.now          = std::move( moved->now );
            moved->now.reset();
            moved->touch.newRel.clear();   // folded into `gone`: no facts of its own
        }
    }
}

// The ecosystem a pointer compares within (requirements and pyproject both name Python distributions).
inline bool pointerEcosystem( DepEcosystem e ) noexcept
{
    return e == DepEcosystem::Npm || e == DepEcosystem::Cargo || e == DepEcosystem::Python;
}

// Point each add at this tree's own package of that name, else at another indexed manifest that already declares it.
inline void addPointers( const IngestResult& judged, std::vector<DepFact>& rows )
{
    for( std::uint32_t f = 0; f < judged.files.size(); ++f )
    {
        const std::string_view rel = rootRelPath( judged, f );
        const DepEcosystem     eco = ecosystemOf( rel );
        const std::optional<std::string> text = pointerEcosystem( eco ) && readsManifest( rel ) ? readManifestFile( diskPath( judged, f ) ) : std::nullopt;
        const DepManifest m = text ? depsOfText( rel, *text ) : DepManifest{};
        for( DepFact& r : rows )
        {
            const bool candidate = r.change == DepChange::Add && r.inTree.empty() && r.path != rel && ecosystemOf( r.path ) == eco;
            const DepDecl* d = candidate ? declOf( m, r.pkg ) : nullptr;
            if( candidate && !m.self.empty() && m.self == r.pkg )
            {
                r.inTree = std::string( rel ) + ":" + std::to_string( m.selfLine );
            }
            else if( d != nullptr && !d->inTree && r.declaredIn.empty() )
            {
                r.declaredIn = std::string( rel ) + ":" + std::to_string( d->line );
            }
        }
    }
}
}   // namespace depdetail

// The dependency facts of the comparison `base`..`target` (`target` "": the working tree, its untracked manifests included), each
// add pointed at what the judged tree's indexed manifests already hold.
inline DepFacts dependencyDelta( const std::string& root, const std::string& base, const std::string& target, const IngestResult& judged )
{
    DepFacts                   facts;
    std::vector<ManifestTouch> touches;
    const bool                 worktree = target.empty();
    const bool listed = depdetail::rawDiffTouches( root, shSingleQuote( base ) + ( worktree ? std::string() : " " + shSingleQuote( target ) ), touches )
                     && ( !worktree || depdetail::untrackedTouches( root, touches ) );
    if( !listed )
    {
        DISCLOSE( facts, DepFacts::DisclosureWhy::Unread, "deps: git could not list the changed manifests: no dependency facts" );
        return facts;
    }
    for( ManifestTouch& t : touches )
    {
        t.oldRel = depdetail::readsManifest( t.oldRel ) ? t.oldRel : std::string();   // a side under a skipped directory is not read
        t.newRel = depdetail::readsManifest( t.newRel ) ? t.newRel : std::string();
    }
    std::erase_if( touches, []( const ManifestTouch& t ) { return t.oldRel.empty() && t.newRel.empty(); } );
    std::vector<depdetail::TouchedManifest> read = depdetail::readTouches( root, touches, worktree, facts );
    depdetail::pairUntrackedMoves( read );
    for( const depdetail::TouchedManifest& t : read )
    {
        std::vector<DepFact> rows = depFactsOf( t.was ? &*t.was : nullptr, t.touch.oldRel, t.now ? &*t.now : nullptr, t.touch.newRel );
        std::ranges::move( rows, std::back_inserter( facts.rows ) );
    }
    if( std::ranges::any_of( facts.rows, []( const DepFact& r ) { return r.change == DepChange::Add; } ) )
    {
        depdetail::addPointers( judged, facts.rows );
    }
    std::ranges::sort( facts.rows, {}, []( const DepFact& r ) { return std::tie( r.path, r.line, r.pkg, r.change ); } );
    return facts;
}

// ── render ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
inline constexpr std::size_t kDepShown = 20;   // <deps> lists at most this many (path and line order), the rest counted in more=

// The legend sentence, present only when the document carries a <deps> section.
inline constexpr const char* kQdDepsLegend =
    "deps lists the dependency changes this diff makes to a manifest (package.json, Cargo.toml, pyproject.toml, requirements*.txt, go.mod, "
    "CMakeLists.txt find_package and FetchContent_Declare); it is never a row, never counted in regressions= and never gating. Each dep: change= "
    "add, remove, downgrade (the lowest version the range admits fell) or loosen (the floor was dropped, or it stayed and the ceiling rose); "
    "pkg= the dependency (Python names as pip compares them, a Cargo rename by its package =), was= and now= its version text before and after (\"\" = any version), p= the "
    "manifest line (a removal: the base version's), table= where it is declared; in_tree= this tree's own package of that name, declared_in= "
    "another manifest that already declares it. A Cargo dependency taken from the workspace root reads now=\"workspace\". An upgrade, a "
    "tightening, an in-tree (path, npm workspace:, local replace) dependency, a go indirect requirement, a lockfile and a version change to or "
    "from a text read as no range (git source, workspace, commit, || set) print nothing. n= is the count, more= the entries past the first 20, "
    "unread= manifests (or the git listing) that could not be read: the list is then a floor. ";

template<class Escape>
inline std::string depsXml( const DepFacts& f, Escape&& ex )
{
    if( f.rows.empty() && f.unread == 0 )
    {
        return {};
    }
    std::string out = "<deps n=\"" + std::to_string( f.rows.size() ) + "\"";
    out += f.rows.size() > kDepShown ? " more=\"" + std::to_string( f.rows.size() - kDepShown ) + "\"" : std::string();
    out += f.unread > 0 ? " unread=\"" + std::to_string( f.unread ) + "\"" : std::string();
    out += ">";
    for( std::size_t i = 0; i < f.rows.size() && i < kDepShown; ++i )
    {
        const DepFact& r = f.rows[i];
        out += "<dep change=\"" + std::string( kDepChangeNames[ std::to_underlying( r.change ) ] ) + "\" pkg=\"" + ex( r.pkg ) + "\"";
        out += r.change != DepChange::Add ? " was=\"" + ex( r.was ) + "\"" : std::string();
        out += r.change != DepChange::Remove ? " now=\"" + ex( r.now ) + "\"" : std::string();
        out += " p=\"" + ex( r.path ) + ":" + std::to_string( r.line ) + "\" table=\"" + ex( r.table ) + "\"";
        out += r.inTree.empty() ? std::string() : " in_tree=\"" + ex( r.inTree ) + "\"";
        out += r.declaredIn.empty() ? std::string() : " declared_in=\"" + ex( r.declaredIn ) + "\"";
        out += "/>";
    }
    return out + "</deps>";
}

// `,"deps":[...]` (and "deps_more", "deps_unread"), "" when there is nothing to say.
inline std::string depsJson( const DepFacts& f )
{
    if( f.rows.empty() && f.unread == 0 )
    {
        return {};
    }
    const auto q = []( std::string_view s ) { return "\"" + rw::jsonesc::escapeMcp( s ) + "\""; };
    std::string out = ",\"deps\":[";
    for( std::size_t i = 0; i < f.rows.size() && i < kDepShown; ++i )
    {
        const DepFact& r = f.rows[i];
        out += ( i == 0 ? "{\"change\":" : ",{\"change\":" ) + q( kDepChangeNames[ std::to_underlying( r.change ) ] ) + ",\"pkg\":" + q( r.pkg );
        out += r.change != DepChange::Add ? ",\"was\":" + q( r.was ) : std::string();
        out += r.change != DepChange::Remove ? ",\"now\":" + q( r.now ) : std::string();
        out += ",\"p\":" + q( r.path + ":" + std::to_string( r.line ) ) + ",\"table\":" + q( r.table );
        out += r.inTree.empty() ? std::string() : ",\"in_tree\":" + q( r.inTree );
        out += r.declaredIn.empty() ? std::string() : ",\"declared_in\":" + q( r.declaredIn );
        out += "}";
    }
    out += "]";
    out += f.rows.size() > kDepShown ? ",\"deps_more\":" + std::to_string( f.rows.size() - kDepShown ) : std::string();
    out += f.unread > 0 ? ",\"deps_unread\":" + std::to_string( f.unread ) : std::string();
    return out;
}
}   // namespace rw::quality
