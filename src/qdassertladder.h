#pragma once
// Q3 ASSERTION-STRENGTH LADDER — REPORT-ONLY. The defect-shape kind's vacuous-assert facet asks whether a Bash test script's judgment
// can pass on a run that failed; this asks the next question of a named test function in a language with a framework table: what is
// the STRONGEST thing it checks? Each new test, and each existing test whose body the change rewrote, is graded by its strongest
// assertion (Pinto, "Do AI-Generated Tests Verify Anything?", arXiv 2612.22284, 2026-12-14):
//   strong     a value is compared: assertEqual / assert_eq! / testify Equal / XCTAssertEqual, `assert a == b`, `if got != want { t.Errorf }`
//   weak       truthiness or presence only: assertTrue / assertIsNotNone / NotNil / `assert x`, `is None`, `len(x) > 0`, `err != nil`
//   mock-only  the only checks are on a mock's calls: assert_called_with / verify( / AssertExpectations
//   trivial    a tautology: both sides literals (`assert 1 == 1`, assertTrue(True))
//   none       no assertion the table knows
// A grade is a reading aid, not a verdict: no correlation between it and mutation score has been established (the paper's own
// three-project check), so the section is never a row, never counted and never gating. base_below= is the same grading over a sample of
// the tree's untouched tests, so a change's share of tests below strong reads against the tree's own.
//
// Scope, disclosed in the legend: a function or method in a test file or test scope (filter.h isTestSymbol) whose name starts with
// test/Test or that carries a test attribute just above it (@Test, #[test], [Fact], ...). JS/TS it()/test() blocks are anonymous and are
// not graded; Bash test scripts have vacuous-assert instead.
#include "clones.h"   // scanCodeTokens + stringAwareScanOptions — THE code scanner (comments and strings dropped or kept whole)
#include "filter.h"   // isTestSymbol — the one test-partition predicate
#include "model.h"
#include "infra/bracketdepth.h"   // bracketStep / depthCloseOf
#include "infra/enumcount.h"   // enumCountIsExact — kAssertGradeCount proven exact beside the enum
#include "infra/jsonesc.h"    // escapeMcp — the JSON twin
#include "infra/shellword.h"  // trimView — an attribute line read bare
#include "infra/sortutil.h"   // lowerBound
#include "qdsection.h"         // reportSectionXml / reportSectionJson — the report-only sections' one shape

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <span>
#include <tuple>
#include <vector>

namespace rw::quality
{

enum class AssertGrade : std::uint8_t { None, Trivial, MockOnly, Weak, Strong };
inline constexpr std::size_t kAssertGradeCount = static_cast<std::size_t>( AssertGrade::Strong ) + 1;
static_assert( enumCountIsExact<AssertGrade, kAssertGradeCount>(), "kAssertGradeCount must name the LAST AssertGrade value — move it with the append" );
inline constexpr std::array<std::string_view, kAssertGradeCount> kAssertGradeNames = { "none", "trivial", "mock-only", "weak", "strong" };
inline constexpr std::size_t kAssertBaseSample = 256;   // untouched tests graded for base_below=
inline constexpr std::size_t kAssertShown      = 20;    // rows listed, the rest counted in more=

struct AssertRow
{
    std::string   path;    // root-relative
    std::uint32_t line = 0;
    std::string   n;       // the test's name
    AssertGrade grade = AssertGrade::None;
    std::string via;       // the assertion that set the grade ("" for none)
    bool        changed = false;   // an existing test the change rewrote (else a new one)
};

struct AssertNotes
{
    std::vector<AssertRow>       rows;          // the judged tests graded below strong, in path order
    std::array<std::uint32_t, 5> byGrade{};     // judged tests per grade
    std::uint32_t                judged    = 0;
    std::uint32_t                baseN     = 0; // untouched tests graded
    std::uint32_t                baseBelow = 0; // of them, below strong
    bool                         ran       = false;
};

namespace assertladder
{

// How a table name is read. Call: the name's own grade (trivial when its compared arguments are all literals). Inspect: the first
// argument is a condition, graded by its shape. GoFail: t.Error / t.Fatal, graded by the `if` condition that guards it.
enum class AssertShape : std::uint8_t { Call, Inspect, GoFail };   // not `Shape`: --lego=Shape must keep resolving to the C++ interface fixture (a9disclosurecheck §A9.4)

struct Entry
{
    std::string_view name;
    std::string_view receiver;   // "" = any or none; else the identifier before the `.` ("Should()" = FluentAssertions' x.Should().Name)
    AssertGrade      grade;
    AssertShape      shape;
};

using G = AssertGrade;
using S = AssertShape;
// The per-framework table, sorted by (name, receiver) — the static_assert below holds it there.
inline constexpr Entry kTable[] = {
    { "ASSERT_EQ", "", G::Strong, S::Call },          { "ASSERT_FALSE", "", G::Weak, S::Inspect },     { "ASSERT_GE", "", G::Strong, S::Call },
    { "ASSERT_GT", "", G::Strong, S::Call },          { "ASSERT_LE", "", G::Strong, S::Call },         { "ASSERT_LT", "", G::Strong, S::Call },
    { "ASSERT_NE", "", G::Strong, S::Call },          { "ASSERT_STREQ", "", G::Strong, S::Call },      { "ASSERT_THROW", "", G::Strong, S::Call },
    { "ASSERT_TRUE", "", G::Weak, S::Inspect },       { "AreEqual", "Assert", G::Strong, S::Call },    { "AreEqual", "CollectionAssert", G::Strong, S::Call },
    { "AreNotEqual", "Assert", G::Strong, S::Call },  { "AssertCalled", "", G::MockOnly, S::Call },    { "AssertExpectations", "", G::MockOnly, S::Call },
    { "AssertNotCalled", "", G::MockOnly, S::Call },  { "AssertNumberOfCalls", "", G::MockOnly, S::Call },
    { "Be", "Should()", G::Strong, S::Call },         { "BeEquivalentTo", "Should()", G::Strong, S::Call }, { "BeFalse", "Should()", G::Weak, S::Call },
    { "BeNull", "Should()", G::Weak, S::Call },       { "BeTrue", "Should()", G::Weak, S::Call },      { "CHECK", "", G::Weak, S::Inspect },
    { "CHECK_EQ", "", G::Strong, S::Call },           { "CHECK_FALSE", "", G::Weak, S::Inspect },      { "Contains", "Assert", G::Strong, S::Call },
    { "Contains", "assert", G::Strong, S::Call },     { "Contains", "require", G::Strong, S::Call },   { "ElementsMatch", "assert", G::Strong, S::Call },
    { "ElementsMatch", "require", G::Strong, S::Call }, { "Empty", "assert", G::Weak, S::Call },       { "Empty", "require", G::Weak, S::Call },
    { "Equal", "Assert", G::Strong, S::Call },        { "Equal", "assert", G::Strong, S::Call },       { "Equal", "require", G::Strong, S::Call },
    { "EqualError", "assert", G::Strong, S::Call },   { "EqualError", "require", G::Strong, S::Call }, { "EqualValues", "assert", G::Strong, S::Call },
    { "EqualValues", "require", G::Strong, S::Call }, { "Error", "assert", G::Weak, S::Call },         { "Error", "b", G::Weak, S::GoFail },
    { "Error", "require", G::Weak, S::Call },         { "Error", "t", G::Weak, S::GoFail },            { "ErrorContains", "assert", G::Strong, S::Call },
    { "ErrorContains", "require", G::Strong, S::Call }, { "ErrorIs", "assert", G::Strong, S::Call },   { "ErrorIs", "require", G::Strong, S::Call },
    { "Errorf", "b", G::Weak, S::GoFail },            { "Errorf", "t", G::Weak, S::GoFail },           { "False", "Assert", G::Weak, S::Inspect },
    { "False", "assert", G::Weak, S::Inspect },       { "False", "require", G::Weak, S::Inspect },     { "Fatal", "b", G::Weak, S::GoFail },
    { "Fatal", "t", G::Weak, S::GoFail },             { "Fatalf", "b", G::Weak, S::GoFail },           { "Fatalf", "t", G::Weak, S::GoFail },
    { "HaveCount", "Should()", G::Strong, S::Call },  { "IsFalse", "Assert", G::Weak, S::Inspect },    { "IsNotNull", "Assert", G::Weak, S::Call },
    { "IsNull", "Assert", G::Weak, S::Call },         { "IsTrue", "Assert", G::Weak, S::Inspect },     { "IsType", "assert", G::Strong, S::Call },
    { "JSONEq", "assert", G::Strong, S::Call },       { "JSONEq", "require", G::Strong, S::Call },     { "Len", "assert", G::Strong, S::Call },
    { "Len", "require", G::Strong, S::Call },         { "Nil", "assert", G::Weak, S::Call },           { "Nil", "require", G::Weak, S::Call },
    { "NoError", "assert", G::Weak, S::Call },        { "NoError", "require", G::Weak, S::Call },      { "NotBeNull", "Should()", G::Weak, S::Call },
    { "NotEmpty", "Assert", G::Weak, S::Call },       { "NotEmpty", "assert", G::Weak, S::Call },      { "NotEmpty", "require", G::Weak, S::Call },
    { "NotEqual", "Assert", G::Strong, S::Call },     { "NotEqual", "assert", G::Strong, S::Call },    { "NotEqual", "require", G::Strong, S::Call },
    { "NotNil", "assert", G::Weak, S::Call },         { "NotNil", "require", G::Weak, S::Call },       { "NotNull", "Assert", G::Weak, S::Call },
    { "Null", "Assert", G::Weak, S::Call },           { "Panics", "assert", G::Strong, S::Call },      { "Panics", "require", G::Strong, S::Call },
    { "Same", "Assert", G::Strong, S::Call },         { "Single", "Assert", G::Strong, S::Call },      { "Throws", "Assert", G::Strong, S::Call },
    { "ThrowsAsync", "Assert", G::Strong, S::Call },  { "True", "Assert", G::Weak, S::Inspect },       { "True", "assert", G::Weak, S::Inspect },
    { "True", "require", G::Weak, S::Inspect },       { "Verify", "", G::MockOnly, S::Call },          { "VerifyAll", "", G::MockOnly, S::Call },
    { "XCTAssert", "", G::Weak, S::Inspect },         { "XCTAssertEqual", "", G::Strong, S::Call },    { "XCTAssertFalse", "", G::Weak, S::Inspect },
    { "XCTAssertGreaterThan", "", G::Strong, S::Call }, { "XCTAssertIdentical", "", G::Strong, S::Call }, { "XCTAssertLessThan", "", G::Strong, S::Call },
    { "XCTAssertNil", "", G::Weak, S::Call },         { "XCTAssertNoThrow", "", G::Weak, S::Call },    { "XCTAssertNotEqual", "", G::Strong, S::Call },
    { "XCTAssertNotNil", "", G::Weak, S::Call },      { "XCTAssertThrowsError", "", G::Strong, S::Call }, { "XCTAssertTrue", "", G::Weak, S::Inspect },
    { "assert", "", G::Weak, S::Inspect },            { "assertAlmostEqual", "", G::Strong, S::Call }, { "assertArrayEquals", "", G::Strong, S::Call },
    { "assertCountEqual", "", G::Strong, S::Call },   { "assertDictEqual", "", G::Strong, S::Call },   { "assertEqual", "", G::Strong, S::Call },
    { "assertEquals", "", G::Strong, S::Call },       { "assertFalse", "", G::Weak, S::Inspect },      { "assertGreater", "", G::Strong, S::Call },
    { "assertGreaterEqual", "", G::Strong, S::Call }, { "assertIn", "", G::Strong, S::Call },          { "assertIs", "", G::Strong, S::Call },
    { "assertIsInstance", "", G::Weak, S::Call },     { "assertIsNone", "", G::Weak, S::Call },        { "assertIsNotNone", "", G::Weak, S::Call },
    { "assertIterableEquals", "", G::Strong, S::Call }, { "assertLess", "", G::Strong, S::Call },      { "assertLessEqual", "", G::Strong, S::Call },
    { "assertListEqual", "", G::Strong, S::Call },    { "assertNotEqual", "", G::Strong, S::Call },    { "assertNotEquals", "", G::Strong, S::Call },
    { "assertNotIn", "", G::Strong, S::Call },        { "assertNotNull", "", G::Weak, S::Call },       { "assertNotSame", "", G::Strong, S::Call },
    { "assertNull", "", G::Weak, S::Call },           { "assertRaises", "", G::Strong, S::Call },      { "assertRaisesRegex", "", G::Strong, S::Call },
    { "assertRegex", "", G::Strong, S::Call },        { "assertSame", "", G::Strong, S::Call },        { "assertSequenceEqual", "", G::Strong, S::Call },
    { "assertSetEqual", "", G::Strong, S::Call },     { "assertThrows", "", G::Strong, S::Call },      { "assertTrue", "", G::Weak, S::Inspect },
    { "assertTupleEqual", "", G::Strong, S::Call },   { "assertWarns", "", G::Strong, S::Call },       { "assert_any_call", "", G::MockOnly, S::Call },
    { "assert_called", "", G::MockOnly, S::Call },    { "assert_called_once", "", G::MockOnly, S::Call }, { "assert_called_once_with", "", G::MockOnly, S::Call },
    { "assert_called_with", "", G::MockOnly, S::Call }, { "assert_eq", "", G::Strong, S::Call },      { "assert_equal", "", G::Strong, S::Call },
    { "assert_has_calls", "", G::MockOnly, S::Call }, { "assert_in_delta", "", G::Strong, S::Call },   { "assert_includes", "", G::Strong, S::Call },
    { "assert_match", "", G::Strong, S::Call },       { "assert_matches", "", G::Strong, S::Call },    { "assert_ne", "", G::Strong, S::Call },
    { "assert_nil", "", G::Weak, S::Call },           { "assert_not_called", "", G::MockOnly, S::Call }, { "assert_raises", "", G::Strong, S::Call },
    { "containsExactly", "", G::Strong, S::Call },    { "containsExactlyInAnyOrder", "", G::Strong, S::Call }, { "debug_assert", "", G::Weak, S::Inspect },
    { "debug_assert_eq", "", G::Strong, S::Call },    { "hasMessage", "", G::Strong, S::Call },        { "hasSize", "", G::Strong, S::Call },
    { "isEqualTo", "", G::Strong, S::Call },          { "isFalse", "", G::Weak, S::Call },             { "isNotEqualTo", "", G::Strong, S::Call },
    { "isNotNull", "", G::Weak, S::Call },            { "isNull", "", G::Weak, S::Call },              { "isSameAs", "", G::Strong, S::Call },
    { "isTrue", "", G::Weak, S::Call },               { "raises", "pytest", G::Strong, S::Call },      { "refute_equal", "", G::Strong, S::Call },
    { "refute_nil", "", G::Weak, S::Call },           { "verify", "", G::MockOnly, S::Call },          { "verifyNoInteractions", "", G::MockOnly, S::Call },
    { "verifyNoMoreInteractions", "", G::MockOnly, S::Call },
};
constexpr bool tableSorted()
{
    for( std::size_t i = 1; i < std::size( kTable ); ++i )
    {
        if( !( std::tie( kTable[i - 1].name, kTable[i - 1].receiver ) < std::tie( kTable[i].name, kTable[i].receiver ) ) )
        {
            return false;
        }
    }
    return true;
}
static_assert( tableSorted(), "kTable must stay sorted by (name, receiver), unique: lookup is a binary search" );

struct Tok
{
    std::string_view text;
    CodeTokenKind    kind = CodeTokenKind::Punctuation;
    std::size_t      off  = 0;   // byte offset in the file
};

inline bool isLiteral( const Tok& t ) noexcept
{
    static constexpr std::array<std::string_view, 8> kWords = { "True", "False", "None", "true", "false", "nil", "null", "undefined" };
    return t.kind == CodeTokenKind::Number || t.kind == CodeTokenKind::String || std::ranges::find( kWords, t.text ) != kWords.end();
}

inline bool allLiteral( std::span<const Tok> toks ) noexcept
{
    return !toks.empty() && std::ranges::all_of( toks, isLiteral );
}

// +1 for an opening bracket token, -1 for a closing one (braces count: a Go `if` block, a Rust closure), 0 otherwise.
inline int bracketDelta( std::string_view t ) noexcept
{
    return rw::bracketdepth::bracketStep( t, "([{", ")]}" );
}

// The index of the token that closes the bracket opened at `open`, or toks.size() when the span ends first.
inline std::size_t closeOf( std::span<const Tok> toks, std::size_t open ) noexcept
{
    const std::size_t at = rw::bracketdepth::depthCloseOf( toks, open, []( const Tok& t ) { return bracketDelta( t.text ); } );
    return at == std::string_view::npos ? toks.size() : at;
}

// The top-level comma-separated arguments of the bracketed span [open, close].
inline std::vector<std::span<const Tok>> argsOf( std::span<const Tok> toks, std::size_t open, std::size_t close )
{
    std::vector<std::span<const Tok>> out;
    std::size_t start = open + 1;
    for( std::size_t i = open + 1; i < close; ++i )
    {
        if( bracketDelta( toks[i].text ) > 0 )
        {
            i = closeOf( toks, i );
        }
        else if( toks[i].text == "," )
        {
            out.push_back( toks.subspan( start, i - start ) );
            start = i + 1;
        }
    }
    if( close > start )
    {
        out.push_back( toks.subspan( start, close - start ) );
    }
    return out;
}

// `lhs OP rhs`: a value compared is strong; a comparison with None / nil / a boolean, or `> 0`, checks presence only (weak); two
// literals compared are trivial.
inline AssertGrade gradeComparison( std::span<const Tok> lhs, std::string_view op, std::span<const Tok> rhs )
{
    static constexpr std::array<std::string_view, 7> kPresence = { "None", "nil", "null", "True", "False", "true", "false" };
    if( allLiteral( lhs ) && allLiteral( rhs ) )
    {
        return AssertGrade::Trivial;
    }
    const bool nullish  = rhs.size() == 1 && std::ranges::find( kPresence, rhs.front().text ) != kPresence.end();   // x is None, x == True
    const bool nonEmpty = rhs.size() == 1 && rhs.front().text == "0" && op != "==" && op != "===";                  // len(x) > 0
    return ( nullish || nonEmpty ) ? AssertGrade::Weak : AssertGrade::Strong;
}

// `c` without the grouping parentheses around all of it: `(a == b)` reads as `a == b`. A parenthesized list (a top-level comma
// inside, a Python tuple) is not a grouping and is kept whole.
inline std::span<const Tok> withoutGrouping( std::span<const Tok> c ) noexcept
{
    while( c.size() >= 2 && c.front().text == "(" && closeOf( c, 0 ) == c.size() - 1 )
    {
        const std::span<const Tok> inner = c.subspan( 1, c.size() - 2 );
        bool                       list  = false;
        for( std::size_t i = 0; i < inner.size() && !list; ++i )
        {
            if( bracketDelta( inner[i].text ) > 0 )
            {
                i = closeOf( inner, i );
            }
            else
            {
                list = inner[i].text == ",";
            }
        }
        if( list )
        {
            break;
        }
        c = inner;
    }
    return c;
}

// A condition's grade: its first top-level comparison (gradeComparison), else truthiness (weak), a lone literal trivial. Grouping
// parentheses around the whole condition are read through (withoutGrouping); a nested call's arguments are still skipped.
inline AssertGrade gradeCondition( std::span<const Tok> cond )
{
    static constexpr std::array<std::string_view, 10> kCompare = { "==", "!=", "<", ">", "<=", ">=", "===", "!==", "in", "is" };
    const std::span<const Tok> c = withoutGrouping( cond );
    if( c.empty() || allLiteral( c ) )
    {
        return AssertGrade::Trivial;
    }
    for( std::size_t i = 0; i < c.size(); ++i )
    {
        if( bracketDelta( c[i].text ) > 0 )
        {
            i = closeOf( c, i );
        }
        else if( std::ranges::find( kCompare, c[i].text ) != kCompare.end() )
        {
            const std::size_t rhsAt = i + 1 + ( i + 1 < c.size() && c[i + 1].text == "not" ? 1 : 0 );   // `is not`, `not in`
            return gradeComparison( c.first( i ), c[i].text, c.subspan( std::min( rhsAt, c.size() ) ) );
        }
    }
    return c.front().text == "matches" ? AssertGrade::Strong : AssertGrade::Weak;   // Rust assert!(matches!(..)) checks a shape
}

// The receiver of the call named at `i`: the identifier before its `.`, or "Should()" for FluentAssertions' x.Should().Name.
inline std::string_view receiverOf( std::span<const Tok> toks, std::size_t i ) noexcept
{
    if( i < 2 || toks[i - 1].text != "." )
    {
        return {};
    }
    if( i >= 5 && toks[i - 2].text == ")" && toks[i - 3].text == "(" && toks[i - 4].text == "Should" )
    {
        return "Should()";
    }
    return toks[i - 2].kind == CodeTokenKind::Identifier ? toks[i - 2].text : std::string_view();
}

// The table entry for the call named at `i` (a receiver-specific entry first, then the receiver-free one), or nullptr.
inline const Entry* entryAt( std::span<const Tok> toks, std::size_t i ) noexcept
{
    const std::string_view recv = receiverOf( toks, i );
    const Entry*           hit  = nullptr;
    for( const Entry* e = rw::sortutil::lowerBound( std::begin( kTable ), std::end( kTable ), toks[i].text, std::less<>{}, &Entry::name );
         e != std::end( kTable ) && e->name == toks[i].text; ++e )
    {
        if( e->receiver == recv )
        {
            return e;
        }
        hit = e->receiver.empty() ? e : hit;
    }
    return hit;
}

// t.Error / t.Fatal: the grade of the nearest `if` whose block holds the call (weak without one).
inline AssertGrade gradeGoFail( std::span<const Tok> toks, std::size_t at )
{
    for( std::size_t k = at; k > 0; --k )
    {
        const std::size_t kw = k - 1;
        if( toks[kw].text != "if" )
        {
            continue;
        }
        std::size_t brace = kw + 1;
        while( brace < at && toks[brace].text != "{" )
        {
            brace = toks[brace].text == "(" ? closeOf( toks, brace ) + 1 : brace + 1;
        }
        if( brace < at && closeOf( toks, brace ) > at )
        {
            return gradeCondition( toks.subspan( kw + 1, brace - kw - 1 ) );
        }
    }
    return AssertGrade::Weak;
}

// One call site's grade under its table entry; `open` is its `(`. testify's assert./require. calls take the TestingT first
// (assert.Equal( t, want, got )): the compared values start at the second argument.
inline AssertGrade gradeCall( std::span<const Tok> toks, std::size_t at, std::size_t open, const Entry& e )
{
    const std::vector<std::span<const Tok>> args = argsOf( toks, open, closeOf( toks, open ) );
    if( e.shape == AssertShape::GoFail )
    {
        return gradeGoFail( toks, at );
    }
    const std::size_t first = ( e.receiver == "assert" || e.receiver == "require" ) ? 1 : 0;
    if( e.shape == AssertShape::Inspect )
    {
        return args.size() <= first ? AssertGrade::Trivial : gradeCondition( args[first] );   // assertTrue( a == b ) compares a value
    }
    const bool literalsOnly = args.size() >= first + 2 && allLiteral( args[first] ) && allLiteral( args[first + 1] );
    return ( e.grade == AssertGrade::Strong && literalsOnly ) ? AssertGrade::Trivial : e.grade;
}

// Python's `assert EXPR[, msg]` statement: the expression runs to the end of its logical line (a bracket keeps the line open) or to a
// top-level `;` (the next statement; a `;` in a string is inside its String token).
inline AssertGrade gradePythonAssert( const std::string& src, std::span<const Tok> toks, std::size_t at )
{
    std::size_t end   = at + 1;
    int         depth = 0;
    for( ; end < toks.size(); ++end )
    {
        const std::size_t      prevEnd = toks[end - 1].off + toks[end - 1].text.size();
        const std::string_view gap( src.data() + prevEnd, toks[end].off - prevEnd );
        const bool             lineEnds = gap.find( '\n' ) != std::string_view::npos && gap.find( '\\' ) == std::string_view::npos;
        if( depth == 0 && ( ( end > at + 1 && lineEnds ) || toks[end].text == "," || toks[end].text == ";" ) )
        {
            break;   // the statement's end, or its message
        }
        depth += bracketDelta( toks[end].text );
    }
    return gradeCondition( toks.subspan( at + 1, end - at - 1 ) );
}

// The tokens of [a, b) of `src` in `lang`, operators munched (`==` is one token).
inline std::vector<Tok> tokensOf( const std::string& src, std::size_t a, std::size_t b, Lang lang )
{
    std::vector<Tok> toks;
    scanCodeTokens( src, a, b, stringAwareScanOptions( lang, true ),
                    [ & ]( std::string_view t, CodeTokenKind k ) { toks.push_back( { t, k, std::size_t( t.data() - src.data() ) } ); } );
    return toks;
}

// A call to an assertion-like helper the table cannot grade (a project's own assertFooEqual, expectBar, checkBaz, verifyQux).
inline bool helperLike( std::string_view name ) noexcept
{
    static constexpr std::array<std::string_view, 8> kStems = { "assert", "Assert", "expect", "Expect", "check", "Check", "verify", "Verify" };
    return name.size() > 6 && std::ranges::any_of( kStems, [ & ]( std::string_view st ) { return name.starts_with( st ) && name.size() > st.size(); } );
}

}   // namespace assertladder

struct GradedTest
{
    AssertGrade      grade = AssertGrade::None;
    std::string_view via;      // the assertion that set the grade; on none, an assertion-like helper the table cannot grade ("" = none seen)
};

// The grade of the token at `i`, when it opens an assertion (grade None with a via= when it names an ungradeable helper call).
inline GradedTest gradeSiteAt( const std::string& src, std::span<const assertladder::Tok> toks, std::size_t i, Lang lang )
{
    using namespace assertladder;
    if( langFacts( lang ).assertStatement && toks[i].text == "assert" )
    {
        return { gradePythonAssert( src, toks, i ), "assert" };
    }
    if( toks[i].kind != CodeTokenKind::Identifier && toks[i].kind != CodeTokenKind::Keyword )
    {
        return {};
    }
    const std::size_t open = i + 1 < toks.size() && toks[i + 1].text == "!" ? i + 2 : i + 1;   // a Rust macro: name!( ... )
    if( open >= toks.size() || toks[open].text != "(" )
    {
        return {};
    }
    const Entry* e = entryAt( toks, i );
    if( e == nullptr )
    {
        return { AssertGrade::None, helperLike( toks[i].text ) ? toks[i].text : std::string_view() };
    }
    return { gradeCall( toks, i, open, *e ), e->name };
}

// The strongest assertion in the definition [a, b) of `src`.
inline GradedTest gradeTestBody( const std::string& src, std::size_t a, std::size_t b, Lang lang )
{
    const std::vector<assertladder::Tok> v = assertladder::tokensOf( src, a, b, lang );
    GradedTest best;
    for( std::size_t i = 0; i < v.size(); ++i )
    {
        const GradedTest here = gradeSiteAt( src, v, i, lang );
        if( here.grade > best.grade || ( best.grade == AssertGrade::None && best.via.empty() && !here.via.empty() ) )
        {
            best = here;
        }
    }
    return best;
}

// Where the attributes attached to a definition starting at `sigStart` begin: the start of its own line, moved up over the lines directly
// above that are attribute lines (#[test], @Test, [Fact]) or blank. Any other line ends the run, so a helper written after a short test
// never borrows that test's attribute.
inline std::size_t attachedAttributesStart( std::string_view src, std::size_t sigStart ) noexcept
{
    const std::size_t at   = std::min( sigStart, src.size() );
    const std::size_t nl   = at == 0 ? std::string_view::npos : src.rfind( '\n', at - 1 );
    std::size_t       from = nl == std::string_view::npos ? 0 : nl + 1;
    while( from > 0 )
    {
        const std::size_t      prevNl = from >= 2 ? src.rfind( '\n', from - 2 ) : std::string_view::npos;
        const std::size_t      start  = prevNl == std::string_view::npos ? 0 : prevNl + 1;
        const std::string_view line   = rw::shellword::trimView( src.substr( start, from - 1 - start ) );
        if( !line.empty() && !line.starts_with( "#[" ) && !line.starts_with( '@' ) && !line.starts_with( '[' ) )
        {
            break;
        }
        from = start;
    }
    return from;
}

// Whether symbol `i` is a test function: in the test partition, a function or method with a body, not a Bash script (vacuous-assert's),
// and named test*/Test* or carrying a test attribute of its own: in its signature (Java / C# / Kotlin annotations sit inside the
// definition's span) or on the attribute lines directly above it (attachedAttributesStart: Rust's #[test] is a preceding sibling).
inline bool isTestFunction( const IngestResult& ing, std::size_t i, const std::string& src )
{
    static constexpr std::array<std::string_view, 9> kMarks = { "@Test", "@ParameterizedTest", "#[test]", "#[tokio::test]", "[Fact", "[Theory", "[Test", "[TestMethod", "[TestCase" };
    const Symbol& s = ing.symbols[i];
    if( !( s.kind == SymKind::Function || s.kind == SymKind::Method ) || !isDefinitionNotDeclaration( s ) || langFacts( s.lang ).shellScript || !isTestSymbol( ing, i ) )
    {
        return false;
    }
    if( s.name.starts_with( "test" ) || s.name.starts_with( "Test" ) )
    {
        return true;
    }
    const std::string_view text  = src;
    const std::size_t      from  = attachedAttributesStart( text, s.sigStartByte );
    const std::size_t      to    = std::min<std::size_t>( std::max( s.sigEndByte, s.sigStartByte ), text.size() );
    const std::string_view attrs = text.substr( from, to - std::min( from, to ) );
    return std::ranges::any_of( kMarks, [ & ]( std::string_view m ) { return attrs.find( m ) != std::string_view::npos; } );
}

// How the change touched a test-partition symbol (the delta's origin and body-rewrite tests).
enum class TestTouch : std::uint8_t { Untouched, New, Rewritten };

// The bytes of symbol `i`'s file when `i` is a gradeable test function, else nullptr.
template<class Read>
inline const std::string* testSourceOf( const IngestResult& ing, NodeId i, Read& read )
{
    const std::string& src = read( ing.symbols[i].fileId );
    return !src.empty() && isTestFunction( ing, i, src ) ? &src : nullptr;
}

// base_below=: a key-ordered sample (kAssertBaseSample) of the untouched tests, graded the same way.
template<class Read>
inline void gradeBaseSample( AssertNotes& notes, const IngestResult& ing, std::vector<std::pair<std::uint64_t, NodeId>> untouched, Read& read )
{
    std::ranges::sort( untouched );
    for( std::size_t k = 0; k < untouched.size() && notes.baseN < kAssertBaseSample; ++k )
    {
        const Symbol&            s   = ing.symbols[untouched[k].second];
        const std::string* const src = testSourceOf( ing, untouched[k].second, read );
        if( src != nullptr )
        {
            ++notes.baseN;
            notes.baseBelow += gradeTestBody( *src, s.sigStartByte, s.endByte, s.lang ).grade != AssertGrade::Strong ? 1u : 0u;
        }
    }
}

// The pass. `touch(node, key)` says how the change touched a test-partition symbol; `read(fileId)` returns the file's bytes ("" when it
// cannot be read: its tests are not graded). The judged tests are the new and rewritten ones; base_below= grades a sample of the rest.
template<class Touch, class Read>
inline AssertNotes gradeChangedTests( const IngestResult& ing, const std::vector<std::uint64_t>& keyByNode, std::string_view root, Touch&& touch, Read&& read )
{
    AssertNotes notes;
    notes.ran = true;
    std::vector<std::pair<std::uint64_t, NodeId>> untouched;
    for( std::size_t i = 0; i < std::min( ing.symbols.size(), keyByNode.size() ); ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( keyByNode[i] == 0 || !isTestSymbol( ing, i ) || s.fileId >= ing.files.size() )
        {
            continue;
        }
        const TestTouch how = touch( NodeId( i ), keyByNode[i] );
        if( how == TestTouch::Untouched )
        {
            untouched.push_back( { keyByNode[i], NodeId( i ) } );
            continue;
        }
        const std::string* const src = testSourceOf( ing, NodeId( i ), read );
        const GradedTest         t   = src != nullptr ? gradeTestBody( *src, s.sigStartByte, s.endByte, s.lang ) : GradedTest{};
        notes.judged += src != nullptr ? 1u : 0u;
        notes.byGrade[std::size_t( t.grade )] += src != nullptr ? 1u : 0u;
        if( src != nullptr && t.grade != AssertGrade::Strong )
        {
            notes.rows.push_back( { std::string( relForHash( ing.files[s.fileId], root ) ), s.line, s.name, t.grade, std::string( t.via ), how == TestTouch::Rewritten } );
        }
    }
    gradeBaseSample( notes, ing, std::move( untouched ), read );
    std::ranges::sort( notes.rows, {}, []( const AssertRow& r ) { return std::tie( r.path, r.line, r.n ); } );
    return notes;
}

// Whether the <asserts> section (and its legend) is in the document: the pass ran and judged a test.
inline bool sectionShown( const AssertNotes& a ) noexcept
{
    return a.ran && a.judged != 0;
}

// The <asserts> section as data (qdsection.h renders it). Never a row, never gating.
inline Section sectionOf( const AssertNotes& a )
{
    const auto& c = a.byGrade;
    Section     sec{ "asserts", "ta",
                 { { "judged", std::to_string( a.judged ) }, { "strong", std::to_string( c[4] ) }, { "weak", std::to_string( c[3] ) }, { "mock_only", std::to_string( c[2] ) },
                   { "trivial", std::to_string( c[1] ) }, { "none", std::to_string( c[0] ) },
                   { "base_below", a.baseN == 0 ? std::string( "-" ) : std::format( "{:.2f}", double( a.baseBelow ) / double( a.baseN ) ), true },
                   { "base_n", std::to_string( a.baseN ) } },
                 {}, a.rows.size() };
    for( std::size_t i = 0; i < a.rows.size() && i < kAssertShown; ++i )
    {
        const AssertRow& r = a.rows[i];
        sec.rows.push_back( { { "p", std::format( "{}:{}", r.path, r.line ), true }, { "n", r.n, true }, { "grade", std::string( kAssertGradeNames[std::size_t( r.grade )] ), true },
                              { "via", r.via, true, true }, { "changed", r.changed ? "1" : "", false, true } } );
    }
    return sec;
}

}   // namespace rw::quality
