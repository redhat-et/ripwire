#pragma once
// gpunamebound.h — METAL-NAMEBOUND (AUDIT-1227 finding M1, work-list row 3): a GPU entry point a host loads BY NAME.
//
// WHY. `kernel void blurKernel(…)` in a .metal file is loaded by Swift `library.makeFunction(name: "blurKernel")`, ObjC
// `[library newFunctionWithName:@"vertexShader"]`, the CUDA driver API `cuModuleGetFunction(&fn, module, "addKernel")`: a
// string, never a call edge. --safe-delete answered risk="none-found" for such a live shader, byte for byte the answer of a
// truly unused one, while --affected on the same file already said name_bound= and --grep already saw the string.
//
// WHAT. When a definition the selector matched is a GPU entry point (testmap.h gpuEntryPoint: the one test --affected's
// name_bound= uses), --callers, --uses and --safe-delete carry name_bound="1" and one legend clause, and --uses / --safe-delete
// count each string literal whose WHOLE text is the name, in an indexed file, as a use (role="string" rows on --uses). A literal
// that only contains the name (`"blurKernelV2"`, `"use blurKernel here"`), the name in a comment, a literal glued to another
// (`"a" "blurKernel"`), a literal inside the entry point's own body and a file the index does not hold are not counted. No edge is added: --callers' count, --impact and
// --path stay what the call graph proves (the host-to-shader edge is work-list row 9).
//
// COST. Only an entry point pays the scan: the literal grep's own collection (search.h grepCollectEach — on a cached run it skips
// every file whose stored trigram filter proves the quoted name absent) for `"name"` and `'name'`, then the grep string tier's
// classifier (ingest.h spanTiersOfFiles) over the few files that hold one. Every other selector pays one read of a definition's
// file when that definition is a function of a language row that reads shader entry words (the head test), and nothing otherwise.

#include "docparse.h"         // docparse::detail::readWholeFile — the canonical whole-file byte read
#include "filter.h"           // pathTierIndexOver / compareTierThenPath — the use-site rows' tier-then-path order
#include "ingest.h"           // spanTiersOfFiles / SpanTierMap — the grep string tier's classifier
#include "infra/namesplit.h"  // namesplit::isIdentChar — a string prefix (`u8`, `L`, `b`, `r`, `f`) is identifier bytes
#include "infra/sortutil.h"   // sortutil::upperBound / sortUnique
#include "infra/strkern.h"    // strkern::find
#include "model.h"
#include "search.h"           // grepCollectEach / grepEnrich — the literal scan and its enclosing-symbol read
#include "testmap.h"          // gpuEntryCandidate / gpuEntryPoint — the name_bound= entry-point test

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// Is any of `defs` a GPU entry point? One read per distinct definition file, and only for a definition the head test can apply to.
// A file that cannot be read back leaves its definition unread, never counted as an entry point.
inline bool anyGpuEntryPoint( const IngestResult& ing, std::span<const NodeId> defs )
{
    std::uint32_t              textFile = rw::kNoFile;
    std::optional<std::string> text;
    for( const NodeId def : defs )
    {
        if( !gpuEntryCandidate( ing, def ) )
        {
            continue;
        }
        if( ing.symbols[ def ].fileId != textFile )
        {
            textFile = ing.symbols[ def ].fileId;
            text     = docparse::detail::readWholeFile( diskPath( ing, textFile ) );
        }
        if( text && gpuEntryPoint( ing, def, *text ) )
        {
            return true;
        }
    }
    return false;
}

// One string literal whose whole text is the name: where it sits and the definition enclosing it (kNoNode at file scope).
struct NameStringSite
{
    std::uint32_t fileId;
    std::uint32_t line;
    NodeId        from;
};

// Is the quoted name at [open, open + len) of `text` a literal of its own: its opening quote is not escaped, and the outermost
// string span holding it (the grep string tier's) ends at its closing quote and starts at most a prefix (`@`, `u8`, `L`, `b`,
// `r`, `f`: no quote) before it. A literal glued to another (`"a" "name"`, one concatenated span) is not.
inline bool wholeLiteralAt( const SpanTierMap& spans, std::string_view text, std::size_t open, std::size_t len ) noexcept
{
    if( !spans.isParsed || ( open > 0 && text[ open - 1 ] == '\\' ) )
    {
        return false;
    }
    const auto it = rw::sortutil::upperBound( spans.startByte.begin(), spans.startByte.end(), std::uint32_t( open + 1 ) );
    if( it == spans.startByte.begin() )
    {
        return false;
    }
    const std::size_t at = std::size_t( it - spans.startByte.begin() ) - 1;
    if( SpanTier( spans.tier[ at ] ) != SpanTier::String || spans.endByte[ at ] != open + len || spans.startByte[ at ] > open )
    {
        return false;
    }
    const std::string_view prefix = text.substr( spans.startByte[ at ], open - spans.startByte[ at ] );
    return std::ranges::all_of( prefix, []( char c ) { return c == '@' || namesplit::isIdentChar( c ); } );
}

// The indexed files that hold `"name"` or `'name'` anywhere: the literal grep's own collection (its trigram sieve on a cached
// run), sorted unique.
inline std::vector<std::uint32_t> quotedNameFiles( const IngestResult& ing, std::string_view name )
{
    const std::array<std::string, 2> quoted { "\"" + std::string( name ) + "\"", "'" + std::string( name ) + "'" };
    std::vector<std::uint32_t>       files;
    for( const GrepCollection& c : grepCollectEach( ing, quoted, /*regex=*/false, /*noPrefilter=*/false ) )
    {
        for( const GrepRawHit& r : c.raw )
        {
            files.push_back( r.fileId );
        }
    }
    rw::sortutil::sortUnique( files );
    return files;
}

// One file's literals whose whole text is `name` (quoted the same on both sides, a literal of its own), appended in byte order
// with their lines.
inline void appendWholeNameLiterals( std::uint32_t fileId, std::string_view text, const SpanTierMap& spans, std::string_view name,
                                     std::vector<GrepRawHit>& raw )
{
    std::uint32_t line = 1;
    std::size_t   from = 0;
    for( std::size_t pos = strkern::find( text, name ); pos != std::string_view::npos; pos = strkern::find( text, name, pos + 1 ) )
    {
        const std::size_t close = pos + name.size();
        if( pos == 0 || close >= text.size() || ( text[ pos - 1 ] != '"' && text[ pos - 1 ] != '\'' ) || text[ close ] != text[ pos - 1 ]
            || !wholeLiteralAt( spans, text, pos - 1, name.size() + 2 ) )
        {
            continue;
        }
        line += std::uint32_t( std::count( text.begin() + std::ptrdiff_t( from ), text.begin() + std::ptrdiff_t( pos ), '\n' ) );
        from = pos;
        raw.push_back( GrepRawHit{ fileId, line, std::uint32_t( pos - 1 ) } );
    }
}

// The string literals in indexed files whose whole text is `name`, in the use-site rows' tier-then-path, line order.
inline std::vector<NameStringSite> nameStringSites( const IngestResult& ing, std::string_view name, bool useMemo )
{
    const std::vector<std::uint32_t> files = name.empty() ? std::vector<std::uint32_t>{} : quotedNameFiles( ing, name );
    std::vector<std::string>         paths;
    for( const std::uint32_t f : files )
    {
        paths.push_back( diskPath( ing, f ) );
    }
    const SpanTierBatch     batch = spanTiersOfFiles( std::span<const std::string>( paths ), useMemo );
    std::vector<GrepRawHit> raw;
    for( std::size_t i = 0; i < files.size(); ++i )
    {
        // no grammar, unreadable or binary: the tier is unknown, so nothing is counted from that file
        if( const std::optional<std::string> text = batch.perFile[ i ].isParsed ? docparse::detail::readWholeFile( paths[ i ] ) : std::nullopt )
        {
            appendWholeNameLiterals( files[ i ], *text, batch.perFile[ i ], name, raw );
        }
    }
    std::vector<NameStringSite> out;
    for( const GrepHit& h : grepEnrich( ing, raw ) )
    {
        out.push_back( NameStringSite{ h.fileId, h.line, h.enclosingId } );
    }
    const std::vector<std::uint8_t> tierOfFile = pathTierIndexOver( ing, out, []( const NameStringSite& s ) { return s.fileId; } );
    std::stable_sort( out.begin(), out.end(), [ & ]( const NameStringSite& a, const NameStringSite& b )
                      {
                          const int c = compareTierThenPath( ing, tierOfFile, a.fileId, b.fileId );
                          return c != 0 ? c < 0 : a.line < b.line;
                      } );
    return out;
}

// What one answer knows: whether the selector names a GPU entry point, and (for the verbs that count uses) its string sites.
struct GpuNameBound
{
    bool                        entry = false;
    std::vector<NameStringSite> strings;
};

// The facts for a selector whose definitions are `defs` and whose use sites are matched by `name`; `wantStrings` false = the
// callers verb, which counts no use. Every selector that names no entry point gets {} and pays no scan.
inline GpuNameBound gpuNameBound( const IngestResult& ing, std::span<const NodeId> defs, std::string_view name, bool wantStrings, bool useMemo )
{
    GpuNameBound nb;
    nb.entry = anyGpuEntryPoint( ing, defs );
    if( nb.entry && wantStrings )
    {
        nb.strings = nameStringSites( ing, name, useMemo );
        // a literal inside one of the definitions' own bodies (`kda_unsupported_arch( "kda_chunk_fused" )` in kda_chunk_fused) is
        // the function naming itself, never a host binding it
        std::erase_if( nb.strings, [ & ]( const NameStringSite& s ) { return std::ranges::contains( defs, s.from ); } );
    }
    return nb;
}

// name_bound="1" on the answer root, absent unless the selector names an entry point (every other answer keeps its bytes).
inline std::string_view gpuNameBoundAttrXml( bool entry ) noexcept
{
    return entry ? std::string_view( " name_bound=\"1\"" ) : std::string_view();
}

// The legend clauses, each exactly when the answer carries what it defines.
inline constexpr std::string_view kGpuNameBoundLegend =
    "name_bound=1: a definition of this name is a GPU entry point (a CUDA __global__ kernel, a Metal kernel/vertex/fragment function), "
    "which a host can bind by a name string that the call graph does not walk. ";
inline constexpr std::string_view kGpuNameStringRowLegend =
    "role=\"string\": a string literal whose whole text is the name, in an indexed file; counted in count=. ";
inline constexpr std::string_view kGpuNameStringUsesLegend =
    "uses= counts the string literals whose whole text is the name, in indexed files. ";

enum class GpuNameBoundVerb : std::uint8_t { Callers, Uses, SafeDelete };

inline std::string gpuNameBoundLegend( const GpuNameBound& nb, GpuNameBoundVerb verb )
{
    if( !nb.entry )
    {
        return {};
    }
    std::string clause( kGpuNameBoundLegend );
    if( !nb.strings.empty() && verb != GpuNameBoundVerb::Callers )
    {
        clause += verb == GpuNameBoundVerb::Uses ? kGpuNameStringRowLegend : kGpuNameStringUsesLegend;
    }
    return clause;
}

}   // namespace rw
