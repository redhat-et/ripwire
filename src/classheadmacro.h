#pragma once
// classheadmacro.h — THE CLASS-HEAD MACRO BLANK: an export/visibility macro between a class key and the class name.
// Wired into the ingest by ingest_sidecap.h (measureHealthAdoptingMemberMacroReparse, the same per-file re-parse the
// member-macro pass of src/macroreparse.h uses). Gate: test/exportmacrocheck.sh (fixture test/exportmacrofix).
//
// WHAT IT REPAIRS. `class LIB_API Name { … };` — the idiom almost every C/C++ library uses to mark its exported types
// (`Q_CORE_EXPORT`, `LLVM_LIBRARY_VISIBILITY`, `FOO_EXPORT`, …). Without the macro's definition tree-sitter-cpp reads
// the macro as the class NAME and the real name as a declarator: `class LIB_API` becomes a bodyless class reference and
// `Name { … }` a FUNCTION DEFINITION whose body is the class body (tree-sitter-c does the same with `struct`). So the
// class has no row, a nested one is named after the macro, and every member declared inside lands as a free `fn` scoped
// to the enclosing namespace instead of the class. The first parse is often error-FREE, so this cannot wait for error
// bytes the way the member-macro pass does.
//
// THE PASS. findClassHeadMacros names every macro token in such a head; ingest_sidecap.h blanks exactly those bytes to
// spaces (newlines kept, so every offset and line is the original's), re-parses, and adopts the second tree unless it
// holds MORE error bytes than the first. Extraction then reads the ORIGINAL bytes at the same offsets. What the copy
// says is what the preprocessor says on every platform where the macro is empty, and the grammar already reads the
// non-empty expansions (`__declspec(…)`, `__attribute__((…))`, `[[…]]`, `alignas(…)`) in that very position.
//
// THE CANDIDATE, all of, on code tokens only (comments, literals and preprocessor lines are skipped by the shared lexer):
//   * a class key `class` / `struct` / `union`, followed by a HEAD: a run of items, each a bare identifier, a function-
//     like invocation `IDENT( … )` (balanced), or an attribute the grammar already reads (`[[…]]`, `__declspec( … )`,
//     `__attribute__( … )`, `alignas( … )`) — then optionally `< … >` (a specialization's arguments) and `final`;
//   * the head ends at `{` or at a single `:` (a base clause, which must reach `{` before any `;` or `}`);
//   * the LAST identifier item is a bare identifier — the class name, any spelling — and every OTHER identifier item is
//     ALL-CAPS (`_*[A-Z][A-Z0-9_]*`, macroreparse::isMacroShapedName); there is at least one such item;
//   * the body holds a `;` at its own brace depth before its closing `}` — a class body declares members; a brace-
//     initialiser (`struct POINT p { 1, 2 };`, `struct POINT q {};`) never does.
// What it never touches: a forward declaration (`class LIB_API X;` ends at `;`), an elaborated-type variable or
// parameter (`struct stat st;`, `f( struct FOO* p )`), a function returning an elaborated type (`struct POINT make( … )`
// — its last item is an invocation), a qualified name (`class API ns::X`), an enum.

#include "macroreparse.h"   // the shared lexer, BlankSpan, isMacroShapedName

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace rw::macroreparse
{

// A head holds at most this many items (macros + name); a longer run is not this idiom and is left alone.
inline constexpr std::uint32_t kMaxClassHeadItems = 8;

inline constexpr std::array<std::string_view, 5> kGrammarReadAttributes = { "__declspec", "__attribute__", "__attribute", "alignas", "_Alignas" };

inline bool isClassKey( std::string_view word ) noexcept
{
    return word == "class" || word == "struct" || word == "union";
}

inline bool isGrammarReadAttribute( std::string_view word ) noexcept
{
    return std::find( kGrammarReadAttributes.begin(), kGrammarReadAttributes.end(), word ) != kGrammarReadAttributes.end();
}

// One identifier item of a head: [startByte, endByte) covers the name and, for an invocation, through its `)`.
struct HeadItem
{
    BlankSpan span;
    bool      isInvocation = false;
};

struct ClassHead
{
    std::array<HeadItem, kMaxClassHeadItems> items{};
    std::uint32_t                            count = 0;
};

// The body after its `{` (`lx` sits just past it): true when a `;` sits at the body's own depth before its `}`.
inline bool bodyDeclaresMembers( Lexer lx )
{
    std::uint32_t depth = 1;
    for( Token t = nextToken( lx ); t.kind != TokenKind::End; t = nextToken( lx ) )
    {
        if( depth == 1 && isPunct( t, ';' ) )
        {
            return true;
        }
        depth += isPunct( t, '{' ) ? 1u : 0u;
        depth -= isPunct( t, '}' ) ? 1u : 0u;
        if( depth == 0 )
        {
            return false;
        }
    }
    return false;
}

// After a single `:` (`lx` just past it): the base clause must reach `{` before any `;` `}`; then the body test.
inline bool baseClauseOpensBody( Lexer lx )
{
    for( Token t = nextToken( lx ); t.kind != TokenKind::End; t = nextToken( lx ) )
    {
        if( isPunct( t, '{' ) )
        {
            return bodyDeclaresMembers( lx );
        }
        if( isPunct( t, ';' ) || isPunct( t, '}' ) )
        {
            return false;
        }
    }
    return false;
}

// The head ended at `end` (`lx` just past it): `{` or `:` with a member-declaring body, a bare last item, every other
// item macro-shaped, and at least one of them.
inline bool headIsMacroClass( const ClassHead& head, const Token& end, const Lexer& lx, std::string_view src )
{
    if( head.count < 2 || head.items[ head.count - 1 ].isInvocation )
    {
        return false;
    }
    for( std::uint32_t index = 0; index + 1 < head.count; ++index )
    {
        const BlankSpan& span = head.items[ index ].span;
        if( !isMacroShapedName( src.substr( span.startByte, span.nameEndByte - span.startByte ) ) )
        {
            return false;
        }
    }
    return isPunct( end, '{' ) ? bodyDeclaresMembers( lx ) : baseClauseOpensBody( lx );
}

enum class HeadStep : std::uint8_t { Continue, Matched, Rejected };

inline HeadStep continueIf( bool isAccepted ) noexcept
{
    return isAccepted ? HeadStep::Continue : HeadStep::Rejected;
}

// `lx` sits just past an identifier. When `(` follows: consume through its balancing `)` and advance `lx` past it — the
// `)`, or nothing on an unbalanced list (`lx` untouched). `isCall` says whether a `(` followed at all.
inline std::optional<Token> takeArguments( Lexer& lx, bool& isCall )
{
    Lexer probe = lx;
    isCall      = isPunct( nextToken( probe ), '(' );
    std::optional<Token> close = isCall ? closeBalanced( probe, '(', ')' ) : std::nullopt;
    if( close )
    {
        lx = probe;
    }
    return close;
}

// An identifier of a head: an attribute the grammar reads (skipped), `final` after the name, or an item.
inline HeadStep stepHeadIdentifier( Lexer& lx, const Token& t, ClassHead& head, bool& isAfterName, std::string_view src )
{
    const std::string_view     word   = src.substr( t.start, t.end - t.start );
    bool                       isCall = false;
    const std::optional<Token> close  = takeArguments( lx, isCall );
    if( isCall && !close )
    {
        return HeadStep::Rejected;
    }
    if( isGrammarReadAttribute( word ) )
    {
        return continueIf( isCall );
    }
    if( word == "final" && !isCall && head.count > 0 )
    {
        isAfterName = true;
        return HeadStep::Continue;
    }
    if( head.count == kMaxClassHeadItems )
    {
        return HeadStep::Rejected;
    }
    head.items[ head.count++ ] = HeadItem{ BlankSpan{ t.start, close ? close->end : t.end, t.end, t.line }, isCall };
    return HeadStep::Continue;
}

// `lx` sits just past a `[`: a `[[…]]` attribute is consumed (true); anything else is not this idiom (false).
inline bool skipAttributeBrackets( Lexer& lx )
{
    Lexer probe = lx;
    return isPunct( nextToken( probe ), '[' ) && closeBalanced( lx, '[', ']' ).has_value();
}

// One token of a head. Identifiers become items (an attribute the grammar reads is skipped, not an item); `[[…]]` is
// skipped; `<…>` and `final` may follow the name; `{` or a single `:` ends the head; anything else rejects it.
inline HeadStep stepClassHead( Lexer& lx, const Token& t, ClassHead& head, bool& isAfterName, std::string_view src )
{
    if( isPunct( t, '{' ) || isPunct( t, ':' ) )
    {
        return headIsMacroClass( head, t, lx, src ) ? HeadStep::Matched : HeadStep::Rejected;
    }
    if( isAfterName )
    {
        const bool isFinal = t.kind == TokenKind::Ident && src.substr( t.start, t.end - t.start ) == "final";
        return continueIf( isFinal || ( isPunct( t, '<' ) && closeBalanced( lx, '<', '>' ) ) );
    }
    if( isPunct( t, '[' ) )
    {
        return continueIf( skipAttributeBrackets( lx ) );
    }
    if( isPunct( t, '<' ) )
    {
        isAfterName = true;   // `<` right after the name: what follows may only be `final`, `{` or `:`
        return continueIf( head.count > 0 && closeBalanced( lx, '<', '>' ) );
    }
    return t.kind == TokenKind::Ident ? stepHeadIdentifier( lx, t, head, isAfterName, src ) : HeadStep::Rejected;
}

// `lx` sits just past a class key. On a match, append every macro item of the head (all but the name) to `out`.
inline void matchClassHead( Lexer lx, std::string_view src, std::vector<BlankSpan>& out )
{
    ClassHead head;
    bool      isAfterName = false;
    for( Token t = nextToken( lx ); t.kind != TokenKind::End; t = nextToken( lx ) )
    {
        const HeadStep step = stepClassHead( lx, t, head, isAfterName, src );
        if( step == HeadStep::Rejected )
        {
            return;
        }
        if( step == HeadStep::Matched )
        {
            for( std::uint32_t index = 0; index + 1 < head.count; ++index )
            {
                out.push_back( head.items[ index ].span );
            }
            return;
        }
    }
}

// Every class-head macro in `src`, in source order (see THE CANDIDATE). Deterministic in the bytes alone. The scan
// does not advance past a matched head, so a class nested in a matched body is found on its own key.
inline void findClassHeadMacros( std::string_view src, std::vector<BlankSpan>& out )
{
    out.clear();
    if( src.size() >= 0xFFFFFFFFull )
    {
        return;   // offsets are 32-bit; the crawl's size ceiling keeps every indexed file far below this
    }
    Lexer lx{ src };
    for( Token t = nextToken( lx ); t.kind != TokenKind::End; t = nextToken( lx ) )
    {
        if( t.kind == TokenKind::Ident && isClassKey( src.substr( t.start, t.end - t.start ) ) )
        {
            matchClassHead( lx, src, out );
        }
    }
}

}   // namespace rw::macroreparse
