#pragma once
// metalmask.h — THE METAL QUALIFIER MASK: Metal Shading Language rides the C++ grammar (ingest_crawl.h kLangTable says
// why), and the C++ grammar has no keyword for what MSL adds to a declaration. Wired into the ingest by ingest_sidecap.h
// (measureHealthAdoptingMemberMacroReparse — the same blank-and-re-parse layer src/macroreparse.h owns, with the same
// adoption rule). Gate: test/metalcheck.sh (M arms, fixture test/metalmaskfix — one file per construct).
//
// MEASURED (2026-12-04, `--match='(ERROR) @e'`): llama.cpp's ggml-metal kernels 3,332 ERROR nodes in 25 of 39 .metal
// files; mlx's Metal kernels 402 in 41 of 50 .metal and a floor of 4,598 in 78 of 98 .h. Definitions survived; what
// was lost is every reference inside an ERROR region. The ERROR texts name the cause: `char`/`float`/`T`/`int` (an
// address-space qualifier pushes the TYPE that follows it into ERROR), `thread`, `device`, `constant`, and the loop
// header after an unroll macro.
//
// THE PASS. Only a Metal source whose FIRST parse holds error bytes. findMetalMask names the spans; applyMask writes
// them into the re-parse copy (spaces, or a C++ keyword of at most the span's length followed by spaces — MaskWrite) —
// same length, newlines untouched, so every offset and line of the copy is the original's — and the second tree is adopted only when it holds STRICTLY FEWER error bytes (macroreparse::adoptsReparse).
// Extraction then reads the adopted tree against the ORIGINAL bytes, so a signature still says `device float*`.
//
// THE SPANS (comments, literals and preprocessor lines are never touched — the macroreparse lexer skips them):
//   stage      `kernel` / `vertex` / `fragment` opening a declaration: after `;` `}` `{` `>` `]` or the file start, and
//              followed by an identifier (the return type). `float4 vertex;` and `kernel = 3;` are not that shape.
//              Written as `inline` + spaces, not blanked: the definition node must still start at the qualifier's
//              byte, so the definition's span, signature and body begin where they did (`kernel void f(`).
//   address    `device` / `constant` / `threadgroup` / `thread` / `threadgroup_imageblock` / `ray_data` /
//              `object_data` qualifying a type: followed by an identifier and not preceded by one (other than a
//              declaration qualifier — `const device vec<T, 4>*`); or trailing a member function's parameter list
//              (`) thread {`, `) threadgroup : real(0)`). `in.device`, `x->thread`, `id device;` are not that shape.
//   attribute  the `[[…]]` run between `template` and the declaration it explicitly instantiates
//              (`template [[host_name("k")]] [[kernel]] decltype(k<float>) k<float>;`) — the grammar takes an
//              attribute in most positions, not that one.
//   specifier  an ALL-CAPS macro where a declaration's specifiers start (`METAL_FUNC void f(`, `MLX_MTL_CONST int N`):
//              followed by two identifiers, the type and the name (isSpecifierMacro has the exact shape). Written as
//              `inline` + spaces, for the same reason.
//   pragma     an ALL-CAPS identifier directly before `for` (`MLX_MTL_PRAGMA_UNROLL for (…)`): a macro that expands to
//              a `_Pragma`.
//   loop       an ALL-CAPS identifier whose parenthesised argument holds exactly two top-level `;` and is followed by
//              `{` (`FOR_UNROLL (short i = 0; i < n; ++i) {`): a macro that IS a `for`. Written as `for` + spaces:
//              blanking the name leaves a header no grammar reads, and blanking the header loses the references in it.
//
// WHICH FILE IS A METAL SOURCE. `.metal` always. A `.h` only on METAL-ONLY evidence in its own bytes (never its path): one
// of the kMetalMarkers spellings (`<metal_stdlib>`, `using namespace metal`, `[[kernel]]`, `[[buffer(`, …). Address-space
// words alone are no evidence (review e1 G2): `constant`, `thread` and `device` are ordinary C++ names too (an OpenCL-style
// header with `constant int kA = 1;` and a `struct thread` was masked, and `thread worker(…)` lost its type use). The
// cost is a header of Metal helpers with no include and no attribute (llama.cpp kernels/dequantize.h): it keeps its first
// parse (metalcheck M4 pins that gap).
//
// NO CALL IS LOST TO A MASK. The file-level rule (strictly fewer error bytes) is not enough on its own: a mask can make its
// own region worse while the file improves. ingest_sidecap.h parseMaskedKeepingMetalRegions drops the Metal spans on the
// lines of any error region the first parse did not have (metalcheck M9), and isSpecifierMacro refuses the cv-qualifier
// shape that produced one (`ACC_TYPE const x = f();`).

#include "infra/tablelookup.h"   // rw::isOneOf — membership in a small constexpr table
#include "langfacts.h"            // kApiMetalEntryWords / kApiMetalFiles — the ONE list of Metal stage words and source extensions
#include "macroreparse.h"   // the lexer (comments, literals, directives), isMacroShapedName

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rw::metalmask
{

// What a span's bytes become in the re-parse copy. A keyword is written over the span's first bytes and the rest is
// spaces, so the copy keeps its length.
enum class MaskWrite : std::uint8_t
{
    Blank,    // spaces
    For,      // `for`: a loop macro's name — the header after it is then a for-header, references and all
    Inline,   // `inline`: a stage qualifier or specifier macro OPENING a declaration — blanking it would start the
              // definition node at the return type, and a definition's span must begin where its text does
};

struct MaskSpan
{
    std::uint32_t startByte = 0;
    std::uint32_t endByte   = 0;
    MaskWrite     write     = MaskWrite::Blank;
};

struct MetalMask
{
    std::vector<MaskSpan> spans;
};

inline constexpr std::string_view kMetalExt             = kApiMetalFiles[0];   // `.metal`: the API-surface row's own scope (langfacts.h)
inline constexpr std::string_view kHeaderExt            = ".h";
inline constexpr std::string_view kForKeyword           = "for";
inline constexpr std::string_view kInlineKeyword        = "inline";
inline constexpr std::size_t      kMinSpecifierMacroLength = kInlineKeyword.size();   // `inline` is written over it; also never a template parameter
inline constexpr std::array<std::string_view, 6> kMetalMarkers = { "<metal_stdlib>", "using namespace metal", "[[kernel]]", "[[host_name(", "[[buffer(",
                                                                    "_position_in_grid]]" };
inline constexpr const auto&                     kStageQualifiers = kApiMetalEntryWords;   // kernel / vertex / fragment (langfacts.h, shared with --api and name_bound)
inline constexpr std::array<std::string_view, 7> kAddressSpaces   = { "device", "constant", "threadgroup", "thread", "threadgroup_imageblock", "ray_data",
                                                                       "object_data" };
inline constexpr std::array<std::string_view, 6> kDeclQualifiers  = { "const", "static", "volatile", "constexpr", "inline", "typedef" };
inline constexpr std::array<std::string_view, 2>  kCvQualifiers   = { "const", "volatile" };   // after a type macro: the macro IS the type

// Does `at` sit after a `//` on its own line? A marker named in a line comment is prose about Metal, not Metal.
inline bool isInLineComment( std::string_view bytes, std::size_t at ) noexcept
{
    const std::string_view before  = bytes.substr( 0, at );
    const std::size_t      comment = before.rfind( "//" );   // the nearest // before the marker
    return comment != std::string_view::npos && before.find( '\n', comment ) == std::string_view::npos;   // and no line break since
}

inline bool hasMetalMarker( std::string_view bytes ) noexcept
{
    return std::any_of( kMetalMarkers.begin(), kMetalMarkers.end(), [ & ]( std::string_view marker )
                        {
                            for( std::size_t at = bytes.find( marker ); at != std::string_view::npos; at = bytes.find( marker, at + 1 ) )
                            {
                                if( !isInLineComment( bytes, at ) )
                                {
                                    return true;
                                }
                            }
                            return false;
                        } );
}

// What the scanner remembers of the token before the cursor.
struct PrevToken
{
    macroreparse::TokenKind kind     = macroreparse::TokenKind::End;   // End = the file start
    char                    punct    = 0;
    std::string_view        word;
    bool                    isMasked = false;
};

// The identifier's text; empty for every other token.
inline std::string_view wordOf( std::string_view src, const macroreparse::Token& t ) noexcept
{
    const std::uint32_t length = t.kind == macroreparse::TokenKind::Ident ? t.end - t.start : 0u;
    return src.substr( t.start, length );
}

inline bool isPunctIn( const PrevToken& prev, std::string_view set ) noexcept
{
    return prev.kind == macroreparse::TokenKind::Punct && prev.punct != 0 && set.find( prev.punct ) != std::string_view::npos;
}

// A statement or declaration can start after this token.
inline bool isStatementBoundary( const PrevToken& prev ) noexcept
{
    return prev.kind == macroreparse::TokenKind::End || prev.isMasked || isPunctIn( prev, ";{})" );
}

inline bool opensDeclaration( const PrevToken& prev ) noexcept
{
    return prev.kind == macroreparse::TokenKind::End || prev.isMasked || isPunctIn( prev, ";{}>]" );
}

// `) thread {`, `) const thread {`, `) threadgroup : member(0)`, `) device;` — the address space of `this`.
inline bool trailsParameterList( const PrevToken& prev, const macroreparse::Token& next ) noexcept
{
    const bool isAfterList = isPunctIn( prev, ")" ) || ( prev.kind == macroreparse::TokenKind::Ident && prev.word == "const" );
    return isAfterList && ( macroreparse::isPunct( next, '{' ) || macroreparse::isPunct( next, ';' ) || macroreparse::isPunct( next, ':' ) );
}

// `device`/`constant`/… in the position of a type qualifier, or trailing a parameter list.
inline bool qualifiesType( const PrevToken& prev, const macroreparse::Token& next ) noexcept
{
    const bool isAfterQualifier = prev.kind == macroreparse::TokenKind::Ident && ( prev.isMasked || isOneOf( prev.word, kDeclQualifiers ) );
    if( next.kind == macroreparse::TokenKind::Ident )
    {
        return prev.kind == macroreparse::TokenKind::End || isAfterQualifier || isPunctIn( prev, "(,;{}<>*&)]" );
    }
    return trailsParameterList( prev, next );
}

// The `[[…]]` run right after `template`: each attribute becomes a span and `lx` is left past the run.
inline void maskInstantiationAttributes( macroreparse::Lexer& lx, std::string_view src, std::vector<MaskSpan>& out )
{
    for( ;; )
    {
        macroreparse::Lexer             look = lx;
        const macroreparse::Token open = macroreparse::nextToken( look );
        if( !macroreparse::isPunct( open, '[' ) || !macroreparse::startsWith( src, open.end, "[" ) )
        {
            return;
        }
        std::uint32_t depth = 0;
        for( macroreparse::Token t = open; t.kind != macroreparse::TokenKind::End; t = macroreparse::nextToken( look ) )
        {
            depth += macroreparse::isPunct( t, '[' ) ? 1u : 0u;
            depth -= ( macroreparse::isPunct( t, ']' ) && depth > 0 ) ? 1u : 0u;
            if( depth == 0 )
            {
                out.push_back( { open.start, t.end, MaskWrite::Blank } );
                lx = look;
                break;
            }
        }
        if( depth != 0 )
        {
            return;   // an unterminated run: nothing masked, the first parse stands
        }
    }
}

// `NAME ( a ; b ; c ) {` — the closing parenthesis's end, or 0 when the argument is not a for-header followed by `{`.
inline std::uint32_t loopMacroHeaderEnd( macroreparse::Lexer look )
{
    if( !macroreparse::isPunct( macroreparse::nextToken( look ), '(' ) )
    {
        return 0;
    }
    std::uint32_t depth      = 1;
    std::uint32_t semicolons = 0;
    for( macroreparse::Token t = macroreparse::nextToken( look ); t.kind != macroreparse::TokenKind::End; t = macroreparse::nextToken( look ) )
    {
        depth += macroreparse::isPunct( t, '(' ) ? 1u : 0u;
        depth -= macroreparse::isPunct( t, ')' ) ? 1u : 0u;
        semicolons += ( depth == 1 && macroreparse::isPunct( t, ';' ) ) ? 1u : 0u;
        if( macroreparse::isPunct( t, '{' ) || macroreparse::isPunct( t, '}' ) )
        {
            return 0;   // a header holds no brace: this is not one
        }
        if( depth == 0 )
        {
            return ( semicolons == 2 && macroreparse::isPunct( macroreparse::nextToken( look ), '{' ) ) ? t.end : 0;
        }
    }
    return 0;
}

// `look` stands just past a `(`: is this parameter list — and an optional address space after it — followed by `:`?
// Then what the list belongs to is a constructor, and the macro in front of its name cannot be a return type.
inline bool opensConstructorInitializers( macroreparse::Lexer look )
{
    std::uint32_t depth = 1;
    for( macroreparse::Token t = macroreparse::nextToken( look ); t.kind != macroreparse::TokenKind::End; t = macroreparse::nextToken( look ) )
    {
        depth += macroreparse::isPunct( t, '(' ) ? 1u : 0u;
        depth -= macroreparse::isPunct( t, ')' ) ? 1u : 0u;
        if( macroreparse::isPunct( t, '{' ) || macroreparse::isPunct( t, '}' ) || macroreparse::isPunct( t, ';' ) )
        {
            return false;
        }
        if( depth == 0 )
        {
            macroreparse::Token after = macroreparse::nextToken( look );
            if( isOneOf( wordOf( look.src, after ), kAddressSpaces ) )
            {
                after = macroreparse::nextToken( look );
            }
            return macroreparse::isPunct( after, ':' );
        }
    }
    return false;
}

// `METAL_FUNC void f(`, `MLX_MTL_CONST int N = 6;` — a macro standing where a declaration's specifiers start: an
// ALL-CAPS name of kMinSpecifierMacroLength bytes or more with an inner `_` (so never a template parameter `T`, `U`,
// `T1`), opening a declaration, followed by an identifier that is itself followed by an identifier, `<` or `::` — the
// type and then the name — or by a constructor (`METAL_FUNC Loader(…) : field(…)`, opensConstructorInitializers).
// `SOME_TYPE value;` and `SOME_TYPE f();` have one identifier after them and keep their type.
inline bool isSpecifierMacro( std::string_view word, const PrevToken& prev, const macroreparse::Token& next, macroreparse::Lexer afterNext )
{
    const std::size_t inner = word.find( '_', word.find_first_not_of( '_' ) );
    if( word.size() < kMinSpecifierMacroLength || inner == std::string_view::npos || !opensDeclaration( prev ) )
    {
        return false;
    }
    const std::string_view nextWord = wordOf( afterNext.src, next );
    if( next.kind != macroreparse::TokenKind::Ident || nextWord == "for" || isOneOf( nextWord, kCvQualifiers ) )
    {
        return false;   // `ACC_TYPE const x = f();`: a type macro and its cv-qualifier, not a specifier (review e1 G1)
    }
    const macroreparse::Token second = macroreparse::nextToken( afterNext );
    if( second.kind == macroreparse::TokenKind::Ident || macroreparse::isPunct( second, '<' ) || macroreparse::startsWith( afterNext.src, second.start, "::" ) )
    {
        return true;
    }
    return macroreparse::isPunct( second, '(' ) && opensConstructorInitializers( afterNext );
}

// One identifier token: the span it earns (endByte 0 = none).
inline MaskSpan classifyWord( const macroreparse::Lexer& after, const macroreparse::Token& t, std::string_view word, const PrevToken& prev )
{
    macroreparse::Lexer             look = after;
    const macroreparse::Token next     = macroreparse::nextToken( look );
    const std::string_view    nextWord = wordOf( after.src, next );
    if( isOneOf( word, kAddressSpaces ) )
    {
        if( !qualifiesType( prev, next ) )
        {
            return {};
        }
        return { t.start, t.end, MaskWrite::Blank };
    }
    if( isOneOf( word, kStageQualifiers ) )
    {
        return ( opensDeclaration( prev ) && next.kind == macroreparse::TokenKind::Ident ) ? MaskSpan{ t.start, t.end, MaskWrite::Inline } : MaskSpan{};
    }
    if( !macroreparse::isMacroShapedName( word ) )
    {
        return {};
    }
    if( isSpecifierMacro( word, prev, next, look ) )
    {
        return { t.start, t.end, MaskWrite::Inline };
    }
    if( !isStatementBoundary( prev ) )
    {
        return {};
    }
    if( nextWord == "for" )
    {
        return { t.start, t.end, MaskWrite::Blank };
    }
    const std::uint32_t headerEnd = word.size() >= kForKeyword.size() ? loopMacroHeaderEnd( after ) : 0;
    return headerEnd != 0 ? MaskSpan{ t.start, t.end, MaskWrite::For } : MaskSpan{};
}

/// Every span of `src` the mask would write, in source order.
inline void findMetalMask( std::string_view src, MetalMask& out )
{
    out.spans.clear();
    macroreparse::Lexer lx{ src };
    PrevToken           prev;
    for( macroreparse::Token t = macroreparse::nextToken( lx ); t.kind != macroreparse::TokenKind::End; t = macroreparse::nextToken( lx ) )
    {
        const std::string_view word = wordOf( src, t );
        MaskSpan               span;
        if( word == "template" )
        {
            const std::size_t before = out.spans.size();
            maskInstantiationAttributes( lx, src, out.spans );
            prev = PrevToken{ t.kind, t.punct, word, out.spans.size() != before };   // a masked run: `kernel` may follow it
            continue;
        }
        else if( !word.empty() )
        {
            span = classifyWord( lx, t, word, prev );
        }
        if( span.endByte != 0 )
        {
            out.spans.push_back( span );
        }
        prev = PrevToken{ t.kind, t.punct, word, span.endByte != 0 };
    }
}

/// Can a file with this extension be a Metal source at all?
inline bool hasMetalExtension( std::string_view ext ) noexcept
{
    return ext == kMetalExt || ext == kHeaderExt;
}

/// Is this file a Metal source — by extension, or (a header) by what `mask`, scanned from its own bytes, found?
inline bool isMetalSource( std::string_view ext, std::string_view bytes, const MetalMask& mask ) noexcept
{
    if( ext == kMetalExt )
    {
        return true;
    }
    return ext == kHeaderExt && !mask.spans.empty() && hasMetalMarker( bytes );   // Metal-ONLY evidence (see the head note)
}

/// Write `spans` into `copy` (the same-length re-parse copy of the source): spaces, with the span's keyword over its
/// first bytes when it has one (every span that carries a keyword is at least that long — classifyWord).
inline void applyMask( const std::vector<MaskSpan>& spans, std::string& copy ) noexcept
{
    for( const MaskSpan& span : spans )
    {
        const std::uint32_t end = macroreparse::blankRangeInPlace( copy, span.startByte, span.endByte );
        const std::string_view keyword = span.write == MaskWrite::For ? kForKeyword : ( span.write == MaskWrite::Inline ? kInlineKeyword : std::string_view{} );
        if( span.startByte + keyword.size() <= end )
        {
            copy.replace( span.startByte, keyword.size(), keyword );
        }
    }
}

}   // namespace rw::metalmask
