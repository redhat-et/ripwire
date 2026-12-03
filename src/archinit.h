#pragma once

// archinit.h — `ripwire <dir> --arch-init`: write, or bring up to date, the repo's `.ripwire_arch_rules` (the --arch grammar,
// arch.h parseArchRules), seeded from the tree's measured layout. The file is OPTIONAL: --quality-delta's class, file and dir
// coupling rows need none. It exists for a repo whose subsystems do not line up with directories (one subsystem over several
// directories, or one directory holding several), so the seed is a starting point the user edits, never an answer.
//
// THE SEED. One `layer` per top-level directory that holds an indexed file (hidden ones out). When every such file sits under
// ONE top-level directory (src/ alone), its subdirectories are the layers instead, with the directory itself last as the
// catch-all for its own files (first match wins, so the specific substrings must come first).
//
// A RERUN MERGES, NEVER CLOBBERS (owner 12-02):
//   - every existing line is kept verbatim and in order;
//   - a seed directory no existing layer covers (no indexed file under it maps to a layer) gets an appended `layer` line;
//   - an existing `layer` line whose substrings match no indexed file is kept and gets a `# stale:` comment line above it,
//     removed again once the layer matches;
//   - nothing changed → the bytes are identical, and the file is not rewritten;
//   - an existing file that does not parse is refused (exit 1) with the parser's path:line reason and left untouched.

#include "arch.h"        // ArchRules, parseArchRules, archLayerOf — the grammar the file is written in
#include "pathguard.h"   // createExclTempFile / readRegularFileNoFollow — the write is a no-follow temp + rename
#include "model.h"
#include "infra/sortutil.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rw::archinit
{

inline constexpr std::string_view kFileName     = ".ripwire_arch_rules";
inline constexpr std::string_view kStaleComment = "# stale: this layer matches no file now; kept, --arch-init never deletes a layer";

// One seeded layer: its name and the root-relative directory substring ("src/core/").
struct SeedLayer
{
    std::string name;
    std::string dir;
};

// A layer name from a directory: its last segment, every byte outside [A-Za-z0-9_-] as '_'.
inline std::string layerNameOf( std::string_view dir )
{
    std::string_view seg = dir;
    while( !seg.empty() && seg.back() == '/' )
    {
        seg.remove_suffix( 1 );
    }
    if( const std::size_t slash = seg.rfind( '/' ); slash != std::string_view::npos )
    {
        seg.remove_prefix( slash + 1 );
    }
    std::string name;
    for( const char c : seg )
    {
        const bool plain = ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '_' || c == '-';
        name.push_back( plain ? c : '_' );
    }
    return name.empty() ? std::string( "root" ) : name;
}

// The layout's directories, sorted: the top level, or one level down when a single top-level directory holds every file.
// `relPaths` are root-relative file paths.
inline std::vector<std::string> seedDirs( const std::vector<std::string>& relPaths )
{
    const auto firstSegment = []( std::string_view p ) -> std::string_view
    {
        const std::size_t slash = p.find( '/' );
        return slash == std::string_view::npos ? std::string_view() : p.substr( 0, slash + 1 );
    };
    std::vector<std::string> top;
    bool                     rootFiles = false;
    for( const std::string& p : relPaths )
    {
        const std::string_view seg = firstSegment( p );
        if( seg.empty() )
        {
            rootFiles = true;
        }
        else if( seg.front() != '.' )
        {
            top.emplace_back( seg );
        }
    }
    rw::sortutil::sortUnique( top );
    if( top.size() != 1 || rootFiles )
    {
        return top;
    }
    // one top-level directory: its subdirectories, then itself as the catch-all when it holds files directly
    std::vector<std::string> sub;
    bool                     ownFiles = false;
    for( const std::string& p : relPaths )
    {
        const std::string_view rest = std::string_view( p ).substr( top[0].size() );
        const std::string_view seg  = firstSegment( rest );
        if( seg.empty() )
        {
            ownFiles = true;
        }
        else if( seg.front() != '.' )
        {
            sub.push_back( top[0] + std::string( seg ) );
        }
    }
    rw::sortutil::sortUnique( sub );
    if( sub.size() < 2 )
    {
        return top;   // nothing finer to say than the one directory
    }
    if( ownFiles )
    {
        sub.push_back( top[0] );
    }
    return sub;
}

// One `layer` line of the file text, split the way parseArchRules splits it; nullopt for any other line.
struct LayerLine
{
    std::string              name;
    std::vector<std::string> subs;
};
inline std::optional<LayerLine> layerLineOf( std::string_view line )
{
    if( const std::size_t h = line.find( '#' ); h != std::string_view::npos )
    {
        line = line.substr( 0, h );
    }
    std::vector<std::string_view> tok;
    std::size_t                   i = 0;
    while( i < line.size() )
    {
        while( i < line.size() && ( line[i] == ' ' || line[i] == '\t' || line[i] == '\r' ) )
        {
            ++i;
        }
        const std::size_t start = i;
        while( i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r' )
        {
            ++i;
        }
        if( i > start )
        {
            tok.push_back( line.substr( start, i - start ) );
        }
    }
    if( tok.size() < 4 || tok[0] != "layer" || tok[2] != "=" )
    {
        return std::nullopt;
    }
    LayerLine out{ std::string( tok[1] ), {} };
    for( std::size_t t = 3; t < tok.size(); ++t )
    {
        out.subs.emplace_back( tok[t] );
    }
    return out;
}

// The new file's text and what changed. `existing` is the current file's bytes (nullopt = none); it already parsed.
struct Plan
{
    std::string text;
    int         added     = 0;   // appended layer lines
    int         stale     = 0;   // layer lines carrying the stale comment after this run
    int         unchanged = 0;   // existing layer lines that still match a file
    int         layers    = 0;   // layer lines in the result
};

inline constexpr std::string_view kHeader =
    "# .ripwire_arch_rules: this repo's subsystems, for `ripwire <dir> --arch=.ripwire_arch_rules` and the at=\"module\" rows of\n"
    "# --quality-delta's coupling kind. OPTIONAL: class, file and directory coupling need no file. Seeded by --arch-init from the\n"
    "# directory layout: edit it so each layer is a subsystem. A rerun keeps every line you wrote and only appends new directories.\n"
    "#   layer NAME = SUB [SUB ...]    a file is in the FIRST layer one of whose substrings its root-relative path contains\n"
    "#   deny FROM -> TO               --arch exits 2 when a file in layer FROM depends on one in layer TO (* = any layer)\n"
    "#   allow FROM -> TO              once FROM has an allow line, only its allowed targets pass\n"
    "#   deny path FROM_RE -> TO_RE    the same over regexes of root-relative paths\n";

// The lines of `text`, without their newlines (a final newline ends the last line, it does not start an empty one).
inline std::vector<std::string> linesOf( std::string_view text )
{
    std::vector<std::string> lines;
    while( !text.empty() )
    {
        const std::size_t nl = text.find( '\n' );
        lines.emplace_back( text.substr( 0, nl ) );
        text = nl == std::string_view::npos ? std::string_view() : text.substr( nl + 1 );
    }
    return lines;
}

// Does any file's path contain one of the substrings?
inline bool matchesAnyFile( const std::vector<std::string>& relPaths, const std::vector<std::string>& subs )
{
    return std::any_of( relPaths.begin(), relPaths.end(), [ & ]( const std::string& p )
                        { return std::any_of( subs.begin(), subs.end(), [ & ]( const std::string& sub ) { return p.find( sub ) != std::string::npos; } ); } );
}

// The kept lines with a stale comment above each layer line that matches no file (any earlier stale comment dropped first, so
// the marks are re-derived every run), counting the layers in `plan`. `layers` receives the file's layers in order.
inline std::vector<std::string> markStale( const std::vector<std::string>& lines, const std::vector<std::string>& relPaths, Plan& plan, ArchRules& layers )
{
    std::vector<std::string> out;
    out.reserve( lines.size() + 8 );
    for( const std::string& line : lines )
    {
        if( line == kStaleComment )
        {
            continue;
        }
        if( std::optional<LayerLine> layer = layerLineOf( line ) )
        {
            const bool matches = matchesAnyFile( relPaths, layer->subs );
            ++plan.layers;
            ++( matches ? plan.unchanged : plan.stale );
            if( !matches )
            {
                out.emplace_back( kStaleComment );
            }
            layers.layerNames.push_back( layer->name );
            layers.layerSubs.push_back( std::move( layer->subs ) );
        }
        out.push_back( line );
    }
    return out;
}

// A `layer` line for each seed directory no layer of the file covers. Coverage is judged against the file's layers as they
// were before this run, and for a catch-all parent (src/ after src/core/) only over the files no more specific seed takes.
inline void appendSeeds( std::vector<std::string>& out, const std::vector<std::string>& relPaths, const ArchRules& before, Plan& plan )
{
    std::vector<std::string>       taken = before.layerNames;
    const std::vector<std::string> seeds = seedDirs( relPaths );
    for( const std::string& dir : seeds )
    {
        const auto ownedHere = [ & ]( const std::string& p )
        {
            return p.starts_with( dir ) && std::none_of( seeds.begin(), seeds.end(), [ & ]( const std::string& e )
                                                         { return e.size() > dir.size() && e.starts_with( dir ) && p.starts_with( e ); } );
        };
        if( std::any_of( relPaths.begin(), relPaths.end(), [ & ]( const std::string& p ) { return ownedHere( p ) && archLayerOf( before, p ) >= 0; } ) )
        {
            continue;
        }
        std::string name = layerNameOf( dir );
        for( int n = 2; std::find( taken.begin(), taken.end(), name ) != taken.end(); ++n )
        {
            name = layerNameOf( dir ) + "_" + std::to_string( n );
        }
        taken.push_back( name );
        out.push_back( "layer " + name + " = " + dir );
        ++plan.added;
        ++plan.layers;
    }
}

inline Plan planFile( const std::vector<std::string>& relPaths, const std::optional<std::string>& existing )
{
    Plan                     plan;
    ArchRules                before;   // the file's layers, in file order
    std::vector<std::string> out = markStale( linesOf( existing ? std::string_view( *existing ) : kHeader ), relPaths, plan, before );
    appendSeeds( out, relPaths, before, plan );
    for( const std::string& line : out )
    {
        plan.text += line;
        plan.text += '\n';
    }
    if( existing && !existing->empty() && existing->back() != '\n' && plan.added == 0 && !plan.text.empty() )
    {
        plan.text.pop_back();   // a file that ended without a newline and gained no line keeps its last byte
    }
    return plan;
}

// Write `text` to `path` through a no-follow exclusive temp file and a rename, so a reader never sees half a file.
inline bool writeFile( const std::string& path, std::string_view text )
{
    rw::pathguard::ExclTempFile temp = rw::pathguard::createExclTempFile( path + ".", ".tmp", 0666 );
    return temp.ok() && temp.write( text ) && temp.commit( path );
}

} // namespace rw::archinit
