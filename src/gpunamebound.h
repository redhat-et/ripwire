#pragma once
// gpunamebound.h — METAL-NAMEBOUND (AUDIT-1227 finding M1, work-list row 3): a GPU entry point a host loads BY NAME.
//
// WHY. `kernel void blurKernel(…)` in a .metal file is loaded by Swift `library.makeFunction(name: "blurKernel")`, ObjC
// `[library newFunctionWithName:@"vertexShader"]`, the CUDA driver API `cuModuleGetFunction(&fn, module, "addKernel")`: a
// string, never a call edge. --safe-delete answered risk="none-found" for such a live shader, byte for byte the answer of a
// truly unused one, while --affected on the same file already said name_bound= and --grep already saw the string.
//
// WHAT. When a definition the selector matched is a GPU entry point (testmap.h gpuEntryPoint: the one test --affected's
// name_bound= uses), --callers, --uses and --safe-delete carry name_bound="1" and one legend clause, whatever else is found.
// --uses / --safe-delete also count, as a use (role="string" rows on --uses), each string literal that is PLAUSIBLY A BY-NAME LOAD:
//   1. its whole text is the name (`"blurKernelV2"`, `"use blurKernel here"`, a comment, `"a" "blurKernel"` are not);
//   2. it sits in a non-test file (filter.h isTestPath) of a language that hosts GPU loading (kNameLoadCallShapes below);
//   3. it is ONE WHOLE ARGUMENT OF A CALL (nameLoadArgumentAt): the next code byte closes or continues the argument list, the
//      previous one opens or continues it (after the language's own label: Swift `name:`, Python `name=`, an ObjC selector
//      keyword inside `[ ]`), and the list belongs to a call: its `(` follows a callee that is not a keyword, not a declaration's
//      own name (`def pick(name="relu")`) and, in the C preprocessor languages, not an ALL-CAPS macro (`AT_DISPATCH_…(t, "k",
//      [&]{…})` labels a dispatch; it loads nothing);
//   4. it is not inside the entry point's own body (`kda_unsupported_arch( "kda_chunk_fused" )` is the kernel naming itself).
// So a dict key, a default parameter, a comparison or membership test (`"k" in op_name`), an assert, a macro label and anything
// in a test file are NOT counted and NOT listed: name_bound="1" is the warning those answers keep, and --grep lists the
// literals themselves. Measured on vLLM 3b3ffc9 (review rev-3fix): all 14 whole-name literals of the previous rule were labels,
// profiler matchers, test asserts or a CI symbol map — none a load. No edge is added: --callers' count, --impact and --path stay
// what the call graph proves (the host-to-shader edge is work-list row 9).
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
#include "infra/strkern.h"    // strkern::find / isAsciiSpace / isAsciiUpper / isAsciiLower
#include "lintrules.h"        // langOfPath — a file's language by extension (the checked mirror of the crawl's table)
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

// The string span that is the quoted name at [open, open + len) of `text` as a literal of its own, or npos: its opening quote is
// not escaped, and the outermost string span holding it (the grep string tier's) ends at its closing quote and starts at most a
// prefix (`@`, `u8`, `L`, `b`, `r`, `f`: no quote) before it. A literal glued to another (`"a" "name"`, one concatenated span) is not.
inline std::size_t wholeLiteralSpan( const SpanTierMap& spans, std::string_view text, std::size_t open, std::size_t len ) noexcept
{
    if( !spans.isParsed || ( open > 0 && text[ open - 1 ] == '\\' ) )
    {
        return std::string_view::npos;
    }
    const auto it = rw::sortutil::upperBound( spans.startByte.begin(), spans.startByte.end(), std::uint32_t( open + 1 ) );
    if( it == spans.startByte.begin() )
    {
        return std::string_view::npos;
    }
    const std::size_t at = std::size_t( it - spans.startByte.begin() ) - 1;
    if( SpanTier( spans.tier[ at ] ) != SpanTier::String || spans.endByte[ at ] != open + len || spans.startByte[ at ] > open )
    {
        return std::string_view::npos;
    }
    const std::string_view prefix = text.substr( spans.startByte[ at ], open - spans.startByte[ at ] );
    return std::ranges::all_of( prefix, []( char c ) { return c == '@' || namesplit::isIdentChar( c ); } ) ? at : std::string_view::npos;
}

// LANGUAGE LAYER: how a host written in each language passes a GPU entry point's name to the loader, the only languages whose
// literals can count. A language with no row (TS, Go, Java, data files…) counts none: name_bound="1" still warns.
struct NameLoadCallShape
{
    Lang lang;
    char label        = 0;       // the byte between an argument's label and its value: Python `name="k"`, Swift `name: "k"`, ObjC `sel:@"k"`
    bool messageSend  = false;   // the label may be a selector keyword inside `[receiver …]` (ObjC message send)
    bool macroCallees = false;   // the C preprocessor: an ALL-CAPS callee is a macro (a dispatch / check label), never a loader
};
inline constexpr NameLoadCallShape kNameLoadCallShapes[] = {
    { Lang::Cpp, 0, false, true },          // C++ / CUDA / Metal / .h: cuModuleGetFunction( &f, mod, "k" ), hipModuleGetFunction, cuLibraryGetKernel
    { Lang::C, 0, false, true },            // the same driver API from C
    { Lang::ObjC, ':', true, true },        // .m / .mm: [library newFunctionWithName:@"k"], and the C calls above
    { Lang::Swift, ':', false, false },     // library.makeFunction( name: "k" ), makeFunction( name: "k", constantValues: v )
    { Lang::Python, '=', false, false },    // PyCUDA mod.get_function( "k" ), CuPy RawKernel( code, "k" ) / RawKernel( code, name="k" )
    { Lang::Rust, 0, false, false },        // cudarc module.load_function( "k" ), metal-rs library.get_function( "k", None )
};

inline const NameLoadCallShape* nameLoadCallShape( Lang lang ) noexcept
{
    const auto it = std::ranges::find( kNameLoadCallShapes, lang, &NameLoadCallShape::lang );
    return it == std::ranges::end( kNameLoadCallShapes ) ? nullptr : &*it;
}

namespace detail
{
// The comment or string span holding byte `pos`, or npos.
inline std::size_t spanHolding( const SpanTierMap& spans, std::size_t pos ) noexcept
{
    const auto it = rw::sortutil::upperBound( spans.startByte.begin(), spans.startByte.end(), std::uint32_t( pos ) );
    if( it == spans.startByte.begin() )
    {
        return std::string_view::npos;
    }
    const std::size_t at = std::size_t( it - spans.startByte.begin() ) - 1;
    return pos < spans.endByte[ at ] ? at : std::string_view::npos;
}

// The last byte before `pos` that is neither whitespace nor inside a comment (a string's closing quote is such a byte), or npos.
inline std::size_t codeByteBefore( std::string_view text, const SpanTierMap& spans, std::size_t pos ) noexcept
{
    while( pos > 0 )
    {
        --pos;
        if( const std::size_t at = spanHolding( spans, pos ); at != std::string_view::npos && SpanTier( spans.tier[ at ] ) == SpanTier::Comment )
        {
            pos = spans.startByte[ at ];
        }
        else if( !strkern::isAsciiSpace( text[ pos ] ) )
        {
            return pos;
        }
    }
    return std::string_view::npos;
}

// The first byte at or after `pos` that is neither whitespace nor inside a comment, or npos.
inline std::size_t codeByteFrom( std::string_view text, const SpanTierMap& spans, std::size_t pos ) noexcept
{
    while( pos < text.size() )
    {
        if( const std::size_t at = spanHolding( spans, pos ); at != std::string_view::npos && SpanTier( spans.tier[ at ] ) == SpanTier::Comment )
        {
            pos = spans.endByte[ at ];
        }
        else if( strkern::isAsciiSpace( text[ pos ] ) )
        {
            ++pos;
        }
        else
        {
            return pos;
        }
    }
    return std::string_view::npos;
}

// The innermost bracket still open before `pos` (strings and comments skipped), or npos at file scope.
inline std::size_t openBracketBefore( std::string_view text, const SpanTierMap& spans, std::size_t pos ) noexcept
{
    std::size_t depth = 0;
    while( pos > 0 )
    {
        --pos;
        if( const std::size_t at = spanHolding( spans, pos ); at != std::string_view::npos )
        {
            pos = spans.startByte[ at ];
            continue;
        }
        const char c = text[ pos ];
        if( c == ')' || c == ']' || c == '}' )
        {
            ++depth;
        }
        else if( c == '(' || c == '[' || c == '{' )
        {
            if( depth == 0 )
            {
                return pos;
            }
            --depth;
        }
    }
    return std::string_view::npos;
}

// The identifier whose last byte is `last`; empty when `last` is npos or not an identifier byte.
inline std::string_view identifierEndingAt( std::string_view text, std::size_t last ) noexcept
{
    if( last == std::string_view::npos || !namesplit::isIdentChar( text[ last ] ) )
    {
        return {};
    }
    std::size_t first = last;
    while( first > 0 && namesplit::isIdentChar( text[ first - 1 ] ) )
    {
        --first;
    }
    return text.substr( first, last + 1 - first );
}

// Words that put a parenthesis after them without calling anything (`if (`, `return (`, `assert (`, `sizeof (`), and the
// words that open a declaration whose own parameter list follows its name (`def pick(name="relu")`, `func f(`).
inline constexpr std::string_view kNotCallees[] = { "alignas", "alignof", "and", "assert", "await", "case", "catch", "decltype", "defined",
                                                    "elif", "except", "for", "guard", "if", "in", "is", "match", "not", "or", "raise",
                                                    "return", "sizeof", "static_assert", "switch", "throw", "typeof", "when", "while",
                                                    "with", "yield" };
inline constexpr std::string_view kDeclarationWords[] = { "class", "def", "enum", "fn", "func", "lambda", "protocol", "struct" };

// A C preprocessor macro's spelling: upper-case letters, digits and `_` only, at least one letter (AT_DISPATCH_FLOATING_TYPES).
inline bool macroSpelling( std::string_view id ) noexcept
{
    return std::ranges::any_of( id, []( char c ) { return strkern::isAsciiUpper( c ); } )
        && std::ranges::none_of( id, []( char c ) { return strkern::isAsciiLower( c ); } );
}

// Does the `(` at `open` follow a callee: an expression's end (`f(x)("k")`, `table[i]("k")`) or an identifier that is no keyword,
// no declaration's own name and (C preprocessor languages) no macro?
inline bool callParenAt( const NameLoadCallShape& shape, std::string_view text, const SpanTierMap& spans, std::size_t open ) noexcept
{
    const std::size_t last = codeByteBefore( text, spans, open );
    if( last != std::string_view::npos && ( text[ last ] == ')' || text[ last ] == ']' ) )
    {
        return true;
    }
    const std::string_view callee = identifierEndingAt( text, last );
    if( callee.empty() || std::ranges::contains( kNotCallees, callee ) || ( shape.macroCallees && macroSpelling( callee ) ) )
    {
        return false;
    }
    const std::string_view word = identifierEndingAt( text, codeByteBefore( text, spans, last + 1 - callee.size() ) );
    return !std::ranges::contains( kDeclarationWords, word );
}
}   // namespace detail

// Is the string span `at` of `text` one whole argument of a call — the shape of a by-name load — in a file of `shape`'s language?
// Not a dict key or value, a default parameter, an operand (`kind == "k"`, `"k" in op_name`), an element of a list, set or
// initializer, an assignment's value, or an argument of a keyword-led parenthesis or a macro. See the WHAT rule 3 above.
inline bool nameLoadArgumentAt( const NameLoadCallShape& shape, std::string_view text, const SpanTierMap& spans, std::size_t at ) noexcept
{
    using namespace detail;
    const std::size_t start = spans.startByte[ at ];
    const std::size_t next  = codeByteFrom( text, spans, spans.endByte[ at ] );
    std::size_t       prev  = codeByteBefore( text, spans, start );
    if( prev != std::string_view::npos && prev + 1 == start && text[ prev ] == '@' )
    {
        prev = codeByteBefore( text, spans, prev );   // ObjC `@"k"` when the grammar's string span leaves the `@` out
    }
    if( next == std::string_view::npos || prev == std::string_view::npos )
    {
        return false;
    }
    bool message = false;
    // a labelled argument: `name: "k"` / `name="k"` / `sel:@"k"` — one label byte, not an operator's (`==`, `::`, `:=`, `<=`)
    if( shape.label != 0 && text[ prev ] == shape.label && prev > 0 && std::string_view( "=!<>+-*/%&|^:" ).find( text[ prev - 1 ] ) == std::string_view::npos )
    {
        const std::size_t      labelEnd = codeByteBefore( text, spans, prev );
        const std::string_view label    = identifierEndingAt( text, labelEnd );
        if( label.empty() )
        {
            return false;   // a dict entry `"key": "k"` / `@{@"key": @"k"}`, a ternary's `? "a" : "k"`
        }
        prev = codeByteBefore( text, spans, labelEnd + 1 - label.size() );
        if( prev == std::string_view::npos )
        {
            return false;
        }
        message = shape.messageSend && text[ prev ] != '(' && text[ prev ] != ',';   // [receiver sel:@"k"], [receiver a:x sel:@"k"]
    }
    if( message )
    {
        const std::size_t open = openBracketBefore( text, spans, start );
        return open != std::string_view::npos && text[ open ] == '[' && ( text[ next ] == ']' || namesplit::isIdentChar( text[ next ] ) );
    }
    if( ( text[ next ] != ',' && text[ next ] != ')' ) || ( text[ prev ] != '(' && text[ prev ] != ',' ) )
    {
        return false;
    }
    const std::size_t open = text[ prev ] == '(' ? prev : openBracketBefore( text, spans, prev );
    return open != std::string_view::npos && text[ open ] == '(' && callParenAt( shape, text, spans, open );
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

// One file's literals whose whole text is `name` (quoted the same on both sides, a literal of its own) and that are one whole
// argument of a call (nameLoadArgumentAt), appended in byte order with their lines.
inline void appendNameLoadLiterals( std::uint32_t fileId, std::string_view text, const SpanTierMap& spans, std::string_view name,
                                    const NameLoadCallShape& shape, std::vector<GrepRawHit>& raw )
{
    std::uint32_t line = 1;
    std::size_t   from = 0;
    for( std::size_t pos = strkern::find( text, name ); pos != std::string_view::npos; pos = strkern::find( text, name, pos + 1 ) )
    {
        const std::size_t close = pos + name.size();
        if( pos == 0 || close >= text.size() || ( text[ pos - 1 ] != '"' && text[ pos - 1 ] != '\'' ) || text[ close ] != text[ pos - 1 ] )
        {
            continue;
        }
        const std::size_t at = wholeLiteralSpan( spans, text, pos - 1, name.size() + 2 );
        if( at == std::string_view::npos || !nameLoadArgumentAt( shape, text, spans, at ) )
        {
            continue;
        }
        line += std::uint32_t( std::count( text.begin() + std::ptrdiff_t( from ), text.begin() + std::ptrdiff_t( pos ), '\n' ) );
        from = pos;
        raw.push_back( GrepRawHit{ fileId, line, std::uint32_t( pos - 1 ) } );
    }
}

// The by-name loads of `name` in indexed files (WHAT rules 1-3), in the use-site rows' tier-then-path, line order. A test file or a
// file of a language with no load shape is not read at all.
inline std::vector<NameStringSite> nameStringSites( const IngestResult& ing, std::string_view name, bool useMemo )
{
    std::vector<std::uint32_t>            files;
    std::vector<const NameLoadCallShape*> shapes;
    std::vector<std::string>              paths;
    for( const std::uint32_t f : name.empty() ? std::vector<std::uint32_t>{} : quotedNameFiles( ing, name ) )
    {
        const NameLoadCallShape* shape = nameLoadCallShape( langOfPath( ing.files[ f ] ) );
        if( shape != nullptr && !isTestPath( rootRelPath( ing, f ) ) )
        {
            files.push_back( f );
            shapes.push_back( shape );
            paths.push_back( diskPath( ing, f ) );
        }
    }
    const SpanTierBatch     batch = spanTiersOfFiles( std::span<const std::string>( paths ), useMemo );
    std::vector<GrepRawHit> raw;
    for( std::size_t i = 0; i < files.size(); ++i )
    {
        // unreadable, binary or a failed parse: the tier is unknown, so nothing is counted from that file
        if( const std::optional<std::string> text = batch.perFile[ i ].isParsed ? docparse::detail::readWholeFile( paths[ i ] ) : std::nullopt )
        {
            appendNameLoadLiterals( files[ i ], *text, batch.perFile[ i ], name, *shapes[ i ], raw );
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
    "role=\"string\": a string literal that is exactly the name and is a whole call argument (makeFunction(name: \"k\"), "
    "get_function(\"k\")), in a non-test C, C++, ObjC, Swift, Python or Rust file, outside the entry point's own body; counted in "
    "count=. A key, default, comparison, ALL-CAPS macro argument or test-file literal is not listed. ";
inline constexpr std::string_view kGpuNameStringUsesLegend =
    "uses= also counts each string literal that is exactly the name and is a whole call argument, in a non-test C, C++, ObjC, Swift, "
    "Python or Rust file, outside the entry point's own body (a by-name load such as makeFunction(name: \"k\"); the uses verb lists "
    "them as role=\"string\"). ";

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
