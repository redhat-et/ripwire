#pragma once

// mirrors.h — the two detectors behind `--clones --mirrors`: re-implementations whose BODIES differ.
//   (1) Shape overlap: two named member sets that mostly coincide. A shape is a struct/record's indexed fields (every
//       language whose grammar captures @definition.field), or a LEXICAL read where the grammar captures none:
//       Rust struct bodies, and in JavaScript/TypeScript an interface / type literal, a class's public fields and
//       accessors, a destructured parameter object or `= props`, this.props reads, and the object or list handed to a
//       name ending in `Props`/`props`. A component rebuilt from scratch still takes the inputs of the one it imitates.
//       No rule names a framework. .vue and .svelte files are not indexed, so they are not read.
//   (2) Module call mirrors: two files calling the same set of names that neither side defines (IDF-weighted cosine).
//   (3) Function call mirrors: two functions sharing 2+ RARE calls that neither side defines. A call is rare when few
//       functions in the comparison make it, so styling and builder calls drop out without a list. Test functions
//       are left out: a library's tests call its own API the way a rebuild would.
// DEPENDENCY SCOPING: a file under a node_modules/ directory belongs to that PACKAGE. With any such file present, the
// project's own files are compared with one package at a time, so a score never depends on which other packages are
// installed, and package-to-package pairs are never reported.
// Both are lexical leads, not proofs; the output says so.

#include "clones.h"             // rw::scanCodeTokens, rw::readCloneSourceFile
#include "model.h"
#include "filter.h"             // isTestSymbol
#include "infra/tablelookup.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{

inline constexpr std::size_t kShapeMinShared      = 4;
inline constexpr float       kShapeMinContainment = 0.60f;   // shared / the SMALLER shape
inline constexpr std::size_t kShapeMaxSizeRatio   = 8;       // a 5-member shape inside a 200-member one says nothing
inline constexpr std::size_t kMirrorMinShared     = 5;
inline constexpr float       kMirrorMinCosine     = 0.30f;
inline constexpr std::size_t kFnMirrorMinShared   = 2;    // rare calls two functions must share
inline constexpr std::size_t kFnMirrorRarePercent = 1;    // a call is rare when at most this percent of the functions make it,
inline constexpr std::size_t kFnMirrorRareFloor   = 4;    //   but never fewer than this many (a small tree has no 1%)
inline constexpr std::size_t kFnMirrorRareCeiling = 64;   //   and never more: one name may not nominate a quadratic number of pairs

struct ShapePair
{
    std::uint32_t            fileA = 0, fileB = 0;
    std::uint32_t            lineA = 0, lineB = 0;
    std::string              nameA, nameB;
    std::size_t              shared      = 0;
    float                    containment = 0.0f;
    float                    jaccard     = 0.0f;
    std::size_t              alternates  = 0;   // other qualifying shapes of the same package, not listed
    std::vector<std::string> sharedFields;
};

struct ShapeResult
{
    std::size_t            candidates = 0;
    std::vector<ShapePair> pairs;
};

struct ModuleMirrorPair
{
    std::uint32_t            fileA = 0, fileB = 0;
    std::size_t              shared = 0;
    float                    cosine = 0.0f;
    std::size_t              alternates = 0;   // other matching files of b's package, not listed
    std::vector<std::string> topCallees;
};

struct FunctionMirrorPair
{
    NodeId                   symA = kNoNode, symB = kNoNode;
    std::size_t              shared     = 0;
    double                   score      = 0.0;   // sum of the shared calls' IDF
    std::size_t              alternates = 0;     // other matching functions for symA, not listed
    std::vector<std::string> calls;
};

struct FunctionMirrorResult
{
    std::size_t                     functions    = 0;   // non-test functions with a call
    std::size_t                     skippedTests = 0;   // test functions left out
    std::vector<FunctionMirrorPair> pairs;
};

struct ModuleMirrorResult
{
    std::size_t                   filesConsidered = 0;
    std::size_t                   packages        = 0;
    std::vector<ModuleMirrorPair> pairs;
};

namespace mirrorsdetail
{

// "…/node_modules/@scope/name" for a dependency file, "" for the project's own. The LAST node_modules wins (nested).
inline std::string_view packageKeyOf( std::string_view path ) noexcept
{
    constexpr std::string_view kDir = "node_modules/";
    std::size_t at = path.rfind( kDir );
    while( at != std::string_view::npos && at != 0 && path[ at - 1 ] != '/' )
    {
        at = path.rfind( kDir, at - 1 );
    }
    if( at == std::string_view::npos )
    {
        return {};
    }
    std::size_t end = path.find( '/', at + kDir.size() );
    if( end != std::string_view::npos && at + kDir.size() < path.size() && path[ at + kDir.size() ] == '@' )
    {
        end = path.find( '/', end + 1 );
    }
    return end == std::string_view::npos ? path : path.substr( 0, end );
}

inline bool hasAnySuffix( std::string_view path, std::initializer_list<std::string_view> suffixes ) noexcept
{
    return std::any_of( suffixes.begin(), suffixes.end(), [ & ]( std::string_view s ) { return path.ends_with( s ); } );
}

inline bool isJsFamilyPath( std::string_view path ) noexcept
{
    return hasAnySuffix( path, { ".js", ".jsx", ".mjs", ".cjs", ".ts", ".tsx", ".mts", ".cts" } );
}

// Prose and data files carry names that look like calls (a README's code fence); they re-implement nothing.
inline bool isProseOrDataPath( std::string_view path ) noexcept
{
    return hasAnySuffix( path, { ".md", ".mdx", ".markdown", ".rst", ".txt", ".json", ".yaml", ".yml", ".toml", ".html" } );
}

// Member names nearly every component or record carries: they never count toward a shape match.
inline constexpr std::string_view kUbiquitousMembers[] = { "as", "children", "className", "data", "default", "id", "key", "length",
    "name", "props", "ref", "state", "style", "type", "value" };

// Built-in container/string/promise methods: shared by almost any two files, so they never count toward a mirror.
inline constexpr std::string_view kUbiquitousCallees[] = {
    "Array", "Boolean", "Error", "Number", "Object", "String", "TypeError", "apply", "assign", "bind", "call", "catch", "concat",
    "create", "defineProperty", "entries", "every", "filter", "find", "findIndex", "forEach", "freeze", "from", "get", "has",
    "hasOwnProperty", "includes", "indexOf", "isArray", "join", "keys", "log", "map", "max", "min", "next", "pop", "push",
    "reduce", "reject", "replace", "require", "resolve", "reverse", "set", "shift", "slice", "some", "sort", "splice", "split",
    "stringify", "substring", "test", "then", "toString", "trim", "unshift", "values", "warn" };
static_assert( std::ranges::is_sorted( kUbiquitousMembers ) && std::ranges::is_sorted( kUbiquitousCallees ) );

inline bool isUbiquitousMember( std::string_view s ) noexcept
{
    return std::ranges::binary_search( kUbiquitousMembers, s );
}

inline bool isUbiquitousCallee( std::string_view s ) noexcept
{
    return std::ranges::binary_search( kUbiquitousCallees, s );
}

struct Tok
{
    std::string_view text;
    CodeTokenKind    kind = CodeTokenKind::Punctuation;
    bool word() const noexcept { return kind == CodeTokenKind::Identifier || kind == CodeTokenKind::Keyword; }
};

struct Shape
{
    std::uint32_t            fileId = 0;
    std::uint32_t            line   = 0;
    std::string              name;
    std::vector<std::string> fields;
    std::vector<std::string> bases;   // type names this declaration builds on, resolved within its own file
};

// +1 for an opening bracket, -1 for a closing one, 0 for any other token.
inline int bracketStep( std::string_view s ) noexcept
{
    return int( isOneOf( s, { "{", "(", "[" } ) ) - int( isOneOf( s, { "}", ")", "]" } ) );
}

// The index just past the bracket closing toks[open]; toks.size() when it never closes.
inline std::size_t pastClose( const std::vector<Tok>& t, std::size_t open ) noexcept
{
    int depth = 0;
    for( std::size_t i = open; i < t.size(); ++i )
    {
        const int step = bracketStep( t[ i ].text );
        depth += step;
        if( step < 0 && depth == 0 )
        {
            return i + 1;
        }
    }
    return t.size();
}

// Member names of the type literal opening at t[open] == "{": a word at the literal's own depth followed by `:`, `?:`
// or (a method signature) `(`.
inline void typeLiteralMembers( const std::vector<Tok>& t, std::size_t open, std::vector<std::string>& out )
{
    const std::size_t end = pastClose( t, open );
    for( std::size_t i = open + 1; i + 1 < end; ++i )
    {
        const std::string_view s = t[ i ].text;
        if( s == "{" || s == "(" || s == "[" )
        {
            i = pastClose( t, i ) - 1;
            continue;
        }
        if( !t[ i ].word() )
        {
            continue;
        }
        std::size_t k = i + 1;
        if( k < end && t[ k ].text == "?" )
        {
            ++k;
        }
        const std::string_view prev   = t[ i - 1 ].text;
        const bool             method = k < end && t[ k ].text == "(" && ( prev == "{" || prev == ";" || prev == "," );
        if( method || ( k < end && t[ k ].text == ":" ) )
        {
            out.emplace_back( s );
        }
    }
}

// Keys of the destructuring pattern opening at t[open] == "{": `{ a, b = 1, c: alias, ...rest }` → a b c.
inline void patternKeys( const std::vector<Tok>& t, std::size_t open, std::vector<std::string>& out )
{
    const std::size_t end     = pastClose( t, open );
    bool              atStart = true;
    for( std::size_t i = open + 1; i + 1 < end; ++i )
    {
        const std::string_view s = t[ i ].text;
        if( s == "{" || s == "(" || s == "[" )
        {
            i = pastClose( t, i ) - 1;
            atStart = false;
            continue;
        }
        if( s == "," )
        {
            atStart = true;
            continue;
        }
        if( atStart && t[ i ].word() )
        {
            out.emplace_back( s );
        }
        atStart = false;
    }
}

// `interface N … { }` and `type N = …` at t[i]. Brace blocks give members; words outside them are candidate bases.
inline std::size_t readTypeDecl( const std::vector<Tok>& t, std::size_t i, Shape& s )
{
    const bool isInterface = t[ i ].text == "interface";
    s.name                 = std::string( t[ i + 1 ].text );
    std::size_t k          = i + 2;
    while( k < t.size() )
    {
        const std::string_view w = t[ k ].text;
        if( w == "{" )
        {
            typeLiteralMembers( t, k, s.fields );
            k = pastClose( t, k );
            if( isInterface )
            {
                break;
            }
            continue;
        }
        if( w == ";" || w == "}" || w == "export" || w == "interface" || w == "declare" || w == "function" || w == "const" || w == "class" || w == "import" )
        {
            break;
        }
        if( t[ k ].word() )
        {
            s.bases.emplace_back( w );
        }
        ++k;
    }
    return k;
}

// `({ a, b }…) {` / `=>`: is t[i] == "(" a parameter list that starts with a destructuring pattern?
inline bool opensDestructuredParams( const std::vector<Tok>& t, std::size_t i ) noexcept
{
    if( i + 1 >= t.size() || t[ i ].text != "(" || t[ i + 1 ].text != "{" )
    {
        return false;
    }
    const std::size_t after = pastClose( t, i );
    if( after >= t.size() )
    {
        return false;
    }
    return t[ after ].text == "{" || t[ after ].text == ":" || t[ after ].text == "=>";
}

// The declared name that owns the parameter list at t[open]: `function N(`, `N = (`, `N = forwardRef((`, `N(`.
inline std::string_view ownerNameOf( const std::vector<Tok>& t, std::size_t open ) noexcept
{
    for( std::size_t back = 1; back <= 8 && back <= open; ++back )
    {
        const Tok& c = t[ open - back ];
        if( c.text == ";" || c.text == "{" || c.text == "}" )
        {
            break;
        }
        if( c.text == "=" && open >= back + 1 && t[ open - back - 1 ].word() )
        {
            return t[ open - back - 1 ].text;
        }
        if( c.text == "function" && back >= 2 && t[ open - back + 1 ].word() )
        {
            return t[ open - back + 1 ].text;
        }
    }
    return open >= 1 && t[ open - 1 ].word() && t[ open - 1 ].text != "function" ? t[ open - 1 ].text : std::string_view( "(anonymous)" );
}

// Is t[i] the first token on its line?
inline bool startsLine( const std::vector<Tok>& t, std::size_t i ) noexcept
{
    if( i == 0 )
    {
        return true;
    }
    const char* from = t[ i - 1 ].text.data() + t[ i - 1 ].text.size();
    return std::find( from, t[ i ].text.data(), '\n' ) != t[ i ].text.data();
}

// Public data members of the class body opening at t[open] == "{": fields and get/set accessors. Methods and
// private/protected/static members are not a component's inputs.
inline void classMembers( const std::vector<Tok>& t, std::size_t open, std::vector<std::string>& out )
{
    const std::size_t end      = pastClose( t, open );
    bool              atStart  = true;
    bool              hidden   = false;
    bool              accessor = false;
    for( std::size_t i = open + 1; i + 1 < end; ++i )
    {
        const std::string_view s = t[ i ].text;
        if( startsLine( t, i ) )
        {
            atStart = true;
        }
        if( s == "@" )   // a decorator and its arguments: the member name still follows
        {
            ++i;
            while( i + 2 < end && t[ i + 1 ].text == "." )
            {
                i += 2;
            }
            if( i + 1 < end && t[ i + 1 ].text == "(" )
            {
                i = pastClose( t, i + 1 ) - 1;
            }
            atStart = true;
            continue;
        }
        if( s == "{" || s == "(" || s == "[" )
        {
            i       = pastClose( t, i ) - 1;
            atStart = s == "{";
            hidden  = hidden && s != "{";
            continue;
        }
        if( s == ";" )
        {
            atStart = true;
            hidden  = false;
            continue;
        }
        if( !atStart )
        {
            continue;
        }
        if( s == "private" || s == "protected" || s == "static" )
        {
            hidden = true;
            continue;
        }
        if( s == "public" || s == "readonly" || s == "declare" || s == "override" || s == "abstract" || s == "accessor" )
        {
            continue;
        }
        if( ( s == "get" || s == "set" ) && t[ i + 1 ].word() )
        {
            accessor = true;
            continue;
        }
        const std::string_view next = t[ i + 1 ].text;
        const std::string_view then = i + 2 < end ? t[ i + 2 ].text : std::string_view();
        const bool optionalMethod   = next == "?" && then == "(";
        const bool arrow            = next == "=" && ( then == "(" || then == "async" );
        const bool field            = next == ":" || next == "=" || next == ";" || next == "?" || next == "!" || next == "}" || startsLine( t, i + 1 );
        if( t[ i ].word() && !hidden && ( accessor ? next == "(" : field && !optionalMethod && !arrow ) )
        {
            out.emplace_back( s );
        }
        atStart  = false;
        accessor = false;
    }
}

// The names in the `{ key: … }` object or `[ 'name', … ]` list opening at t[open].
inline void objectKeys( const std::vector<Tok>& t, std::size_t open, std::vector<std::string>& out )
{
    if( t[ open ].text == "{" )
    {
        typeLiteralMembers( t, open, out );
        patternKeys( t, open, out );
        return;
    }
    const std::size_t end = pastClose( t, open );
    for( std::size_t i = open + 1; i + 1 < end; ++i )
    {
        std::string_view s = t[ i ].text;
        if( t[ i ].kind == CodeTokenKind::String && s.size() >= 2 )
        {
            out.emplace_back( s.substr( 1, s.size() - 2 ) );
        }
        else if( t[ i ].word() )
        {
            out.emplace_back( s );
        }
    }
}

// Where the object or list a `…props` name introduces opens: `props: {`, `fooProps = [`, `buildProps({`, `defineProps<{`.
inline std::size_t propsObjectAt( const std::vector<Tok>& t, std::size_t i ) noexcept
{
    const std::string_view w = t[ i ].text;
    const bool named = w == "props" || w.ends_with( "Props" ) || w == "propTypes" || w == "propsFactory";
    if( !named || i + 2 >= t.size() )
    {
        return 0;
    }
    const std::string_view next = t[ i + 1 ].text;
    const std::string_view then = t[ i + 2 ].text;
    const bool introduces = next == ":" || next == "=" || ( next == "(" && w != "props" ) || ( next == "<" && then == "{" );
    return introduces && ( then == "{" || then == "[" ) ? i + 2 : 0;
}

// The `{` of a pattern assigned from props at t[close] == "}": `} = props`, `} = $props()`, `} = this.props`.
inline std::size_t propsPatternAt( const std::vector<Tok>& t, std::size_t close ) noexcept
{
    std::size_t k = close + 2;
    if( t[ close ].text != "}" || close + 2 >= t.size() || t[ close + 1 ].text != "=" )
    {
        return 0;
    }
    if( ( t[ k ].text == "this" || t[ k ].text == "$" ) && k + 1 < t.size() )
    {
        k += t[ k ].text == "this" ? 2 : 1;
    }
    if( k >= t.size() || ( t[ k ].text != "props" && t[ k ].text != "$props" ) || ( k + 1 < t.size() && t[ k + 1 ].text == "." ) )
    {
        return 0;
    }
    std::size_t depth = 0;
    for( std::size_t o = close + 1; o-- > 0; )   // back to the pattern's own `{`
    {
        if( t[ o ].text == "}" )
        {
            ++depth;
        }
        else if( t[ o ].text == "{" && --depth == 0 )
        {
            return o;
        }
    }
    return 0;
}

// The tokens of one file, and a line lookup that must be asked in increasing token order.
struct TokenFile
{
    std::vector<Tok> t;
    std::uint32_t    line = 1;
    const char*      seen = nullptr;

    explicit TokenFile( const std::string& bytes ) : seen( bytes.data() )
    {
        scanCodeTokens( bytes, 0, bytes.size(), false, true, [ & ]( std::string_view text, CodeTokenKind kind ) { t.push_back( { text, kind } ); } );
    }
    std::uint32_t lineAt( std::size_t k ) noexcept
    {
        line += std::uint32_t( std::count( seen, t[ k ].text.data(), '\n' ) );
        seen = t[ k ].text.data();
        return line;
    }
};

// `struct Name … { field: Type, }` — for a grammar that captures no fields (Rust).
inline void structShapesOf( const std::string& bytes, std::uint32_t fileId, std::vector<Shape>& out )
{
    TokenFile               file( bytes );
    const std::vector<Tok>& t = file.t;
    for( std::size_t i = 0; i + 2 < t.size(); ++i )
    {
        if( t[ i ].text != "struct" || !t[ i + 1 ].word() )
        {
            continue;
        }
        std::size_t open = i + 2;
        while( open < t.size() && t[ open ].text != "{" && t[ open ].text != ";" && t[ open ].text != "(" )
        {
            ++open;
        }
        if( open < t.size() && t[ open ].text == "{" )
        {
            Shape s{ fileId, file.lineAt( i ), std::string( t[ i + 1 ].text ), {}, {} };
            typeLiteralMembers( t, open, s.fields );
            out.push_back( std::move( s ) );
        }
    }
}

inline void jsShapesOf( const std::string& bytes, std::uint32_t fileId, std::vector<Shape>& out )
{
    TokenFile               file( bytes );
    const std::vector<Tok>& t = file.t;

    Shape       classProps;
    std::size_t classEnd = 0;
    const auto  flushClass = [ & ]
    {
        if( !classProps.fields.empty() )
        {
            out.push_back( std::move( classProps ) );
        }
        classProps = {};
        classEnd   = 0;
    };

    for( std::size_t i = 0; i < t.size(); ++i )
    {
        if( classEnd != 0 && i >= classEnd )
        {
            flushClass();
        }
        const std::string_view w = t[ i ].text;
        if( ( w == "interface" || w == "type" ) && i + 2 < t.size() && t[ i + 1 ].word()
            && ( w == "interface" || t[ i + 2 ].text == "=" || t[ i + 2 ].text == "<" ) )
        {
            Shape s{ fileId, file.lineAt( i ), {}, {}, {} };
            const std::size_t next = readTypeDecl( t, i, s );
            out.push_back( std::move( s ) );
            i = next > i ? next - 1 : i;
        }
        else if( w == "class" && i + 1 < t.size() && ( t[ i + 1 ].word() || t[ i + 1 ].text == "{" ) )
        {
            std::size_t            open  = i + 1;
            const bool             named = t[ i + 1 ].word() && t[ i + 1 ].text != "extends";
            const std::string_view owner = named ? t[ i + 1 ].text : i >= 2 && t[ i - 1 ].text == "=" ? t[ i - 2 ].text : std::string_view( "(anonymous)" );
            while( open < t.size() && t[ open ].text != "{" )
            {
                ++open;
            }
            flushClass();
            const std::uint32_t at = file.lineAt( i );
            if( open < t.size() )
            {
                Shape members{ fileId, at, std::string( owner ), {}, {} };
                classMembers( t, open, members.fields );
                out.push_back( std::move( members ) );
            }
            classProps = { fileId, at, std::string( owner ) + ".props", {}, {} };
            classEnd   = open < t.size() ? pastClose( t, open ) : 0;
        }
        else if( classEnd != 0 && w == "this" && i + 4 < t.size() && t[ i + 2 ].text == "props" && t[ i + 3 ].text == "." && t[ i + 4 ].word() )
        {
            classProps.fields.emplace_back( t[ i + 4 ].text );
        }
        else if( const std::size_t open = propsPatternAt( t, i ); open != 0 )
        {
            if( classEnd != 0 && t[ i + 2 ].text == "this" )
            {
                patternKeys( t, open, classProps.fields );
                continue;
            }
            Shape s{ fileId, file.lineAt( i ), "props", {}, {} };
            patternKeys( t, open, s.fields );
            out.push_back( std::move( s ) );
        }
        else if( const std::size_t keys = propsObjectAt( t, i ); keys != 0 )
        {
            const bool  member = i >= 2 && t[ i - 1 ].text == "." && t[ i - 2 ].word();
            const bool  called = i >= 2 && t[ i + 1 ].text == "(" && t[ i - 1 ].text == "=";   // `const barProps = buildProps({`
            std::string name   = called ? std::string( t[ i - 2 ].text ) : ( member ? std::string( t[ i - 2 ].text ) + "." : std::string() ) + std::string( w );
            Shape       s{ fileId, file.lineAt( i ), std::move( name ), {}, {} };
            objectKeys( t, keys, s.fields );
            out.push_back( std::move( s ) );
        }
        else if( opensDestructuredParams( t, i ) )
        {
            Shape s{ fileId, file.lineAt( i ), std::string( ownerNameOf( t, i ) ), {}, {} };
            patternKeys( t, i + 1, s.fields );
            out.push_back( std::move( s ) );
        }
    }
    flushClass();
}

// Fold each base declared in the same file into the shape that names it (`extends`, `A & { }`, `Wrap<{ }>`).
inline void flattenBases( std::vector<Shape>& shapes, std::size_t from )
{
    HashMap<std::string, std::size_t> byName;
    for( std::size_t i = from; i < shapes.size(); ++i )
    {
        byName.emplace( shapes[ i ].name, i );
    }
    std::vector<std::vector<std::string>> flat( shapes.size() - from );
    for( std::size_t i = from; i < shapes.size(); ++i )
    {
        std::vector<std::size_t> work{ i };
        std::vector<std::size_t> visited{ i };
        while( !work.empty() && visited.size() < 64 )
        {
            const Shape& s = shapes[ work.back() ];
            work.pop_back();
            flat[ i - from ].insert( flat[ i - from ].end(), s.fields.begin(), s.fields.end() );
            for( const std::string& b : s.bases )
            {
                const auto it = byName.find( b );
                if( it != byName.end() && std::find( visited.begin(), visited.end(), it->second ) == visited.end() )
                {
                    visited.push_back( it->second );
                    work.push_back( it->second );
                }
            }
        }
    }
    for( std::size_t i = from; i < shapes.size(); ++i )
    {
        shapes[ i ].fields = std::move( flat[ i - from ] );
    }
}

inline std::vector<Shape> collectShapes( const IngestResult& ing )
{
    std::vector<Shape> shapes;
    HashMap<std::string, std::size_t> keyToIdx;
    for( const Symbol& f : ing.fields )
    {
        if( f.scope.empty() || f.name.empty() || f.fileId >= ing.files.size() || isJsFamilyPath( ing.files[ f.fileId ] ) )
        {
            continue;
        }
        const auto [ it, inserted ] = keyToIdx.emplace( std::to_string( f.fileId ) + '\x1f' + std::string( f.scope ), shapes.size() );
        if( inserted )
        {
            shapes.push_back( { f.fileId, f.line, std::string( f.scope ), {}, {} } );
        }
        shapes[ it->second ].fields.emplace_back( f.name );
    }
    std::string bytes;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const bool isRust = ing.files[ f ].ends_with( ".rs" );
        if( ( !isRust && !isJsFamilyPath( ing.files[ f ] ) ) || !readCloneSourceFile( ing, f, bytes ) )
        {
            continue;
        }
        const std::size_t from = shapes.size();
        ( isRust ? structShapesOf : jsShapesOf )( bytes, f, shapes );
        flattenBases( shapes, from );
    }
    for( Shape& s : shapes )
    {
        std::erase_if( s.fields, []( const std::string& n ) { return isUbiquitousMember( n ); } );
        std::sort( s.fields.begin(), s.fields.end() );
        s.fields.erase( std::unique( s.fields.begin(), s.fields.end() ), s.fields.end() );
    }
    std::erase_if( shapes, []( const Shape& s ) { return s.fields.size() < kShapeMinShared; } );
    std::sort( shapes.begin(), shapes.end(), [ & ]( const Shape& a, const Shape& b )
    {
        if( ing.files[ a.fileId ] != ing.files[ b.fileId ] ) { return ing.files[ a.fileId ] < ing.files[ b.fileId ]; }
        return a.line != b.line ? a.line < b.line : a.name < b.name;
    } );
    return shapes;
}

struct Scoping
{
    std::vector<std::string_view> package;   // per file; "" = the project's own
    CloneSides                    sides;   // --cross-root only (clones.h cloneSidesOf)
    bool                          hasOwn = false;

    // May files x (the reporting side) and y form a pair?
    bool admits( std::uint32_t x, std::uint32_t y ) const noexcept
    {
        if( !sides.empty() && sides[ x ] == sides[ y ] )
        {
            return false;
        }
        return !hasOwn || package[ x ].empty();   // with project files present, the reporting side is always one of them
    }
};

inline Scoping scopingOf( const IngestResult& ing, bool crossRootOnly )
{
    Scoping s;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        s.package.push_back( packageKeyOf( diskPath( ing, f ) ) );
    }
    s.hasOwn    = std::any_of( s.package.begin(), s.package.end(), []( std::string_view k ) { return k.empty(); } );
    if( crossRootOnly )
    {
        s.sides = cloneSidesOf( ing );
    }
    return s;
}

}   // namespace mirrorsdetail

inline ShapeResult findShapeOverlaps( const IngestResult& ing, bool crossRootOnly )
{
    using namespace mirrorsdetail;
    ShapeResult res;
    const std::vector<Shape> shapes = collectShapes( ing );
    const Scoping            scope  = scopingOf( ing, crossRootOnly );
    res.candidates                  = shapes.size();

    HashMap<std::string, std::vector<std::uint32_t>> byField;
    for( std::uint32_t i = 0; i < shapes.size(); ++i )
    {
        for( const std::string& n : shapes[ i ].fields )
        {
            byField[ n ].push_back( i );
        }
    }

    std::vector<std::uint32_t> hits( shapes.size(), 0 );
    std::vector<std::uint32_t> touched;
    for( std::uint32_t a = 0; a < shapes.size(); ++a )
    {
        const Shape& sa = shapes[ a ];
        if( scope.hasOwn && !scope.package[ sa.fileId ].empty() )
        {
            continue;
        }
        for( const std::string& n : sa.fields )
        {
            for( const std::uint32_t b : byField[ n ] )
            {
                if( b != a && hits[ b ]++ == 0 )
                {
                    touched.push_back( b );
                }
            }
        }
        std::sort( touched.begin(), touched.end() );
        const std::size_t first = res.pairs.size();
        std::vector<std::string_view> pairPackage;   // parallel to res.pairs[first..]
        for( const std::uint32_t b : touched )
        {
            const std::size_t shared = std::exchange( hits[ b ], 0u );
            const Shape&      sb     = shapes[ b ];
            const bool        bIsOwn = scope.package[ sb.fileId ].empty();
            if( shared < kShapeMinShared || !scope.admits( sa.fileId, sb.fileId ) || ( bIsOwn && scope.hasOwn && b < a ) )
            {
                continue;
            }
            const std::size_t smaller = std::min( sa.fields.size(), sb.fields.size() );
            const std::size_t larger  = std::max( sa.fields.size(), sb.fields.size() );
            const float       contain = float( shared ) / float( smaller );
            if( contain < kShapeMinContainment || larger > smaller * kShapeMaxSizeRatio )
            {
                continue;
            }
            ShapePair p;
            p.fileA = sa.fileId;  p.lineA = sa.line;  p.nameA = sa.name;
            p.fileB = sb.fileId;  p.lineB = sb.line;  p.nameB = sb.name;
            p.shared      = shared;
            p.containment = contain;
            p.jaccard     = float( shared ) / float( sa.fields.size() + sb.fields.size() - shared );
            std::set_intersection( sa.fields.begin(), sa.fields.end(), sb.fields.begin(), sb.fields.end(), std::back_inserter( p.sharedFields ) );

            // One row per (shape, package): a package ships the same type in its cjs, esm and .d.ts builds.
            const std::string_view pkg = scope.package[ sb.fileId ];
            const auto             it  = pkg.empty() ? pairPackage.end() : std::find( pairPackage.begin(), pairPackage.end(), pkg );
            if( it == pairPackage.end() )
            {
                pairPackage.push_back( pkg );
                res.pairs.push_back( std::move( p ) );
                continue;
            }
            ShapePair&        kept = res.pairs[ first + std::size_t( it - pairPackage.begin() ) ];
            const std::size_t alts = kept.alternates + 1;
            if( p.shared > kept.shared || ( p.shared == kept.shared && p.jaccard > kept.jaccard ) )
            {
                kept = std::move( p );
            }
            kept.alternates = alts;
        }
        touched.clear();
    }

    HashMap<std::string, bool> said;
    std::erase_if( res.pairs, [ & ]( const ShapePair& x )
    {
        std::string key = std::to_string( x.fileA ) + '\x1f' + std::to_string( x.fileB ) + '\x1f' + x.nameB;
        for( const std::string& n : x.sharedFields )
        {
            key += '\x1f' + n;
        }
        return !said.emplace( std::move( key ), true ).second;
    } );

    std::stable_sort( res.pairs.begin(), res.pairs.end(), []( const ShapePair& x, const ShapePair& y )
    {
        if( x.shared != y.shared ) { return x.shared > y.shared; }
        return x.containment != y.containment ? x.containment > y.containment : x.jaccard > y.jaccard;
    } );
    return res;
}

namespace mirrorsdetail
{

// One term's posting list for sharedTermPairs: the docs (local indices) that hold it and the weight a pair gains from it.
struct TermPosting
{
    std::uint32_t                     term   = 0;
    const std::vector<std::uint32_t>* docs   = nullptr;
    double                            weight = 0.0;
};

struct PairAcc
{
    double                     weight = 0.0;
    std::vector<std::uint32_t> terms;
};

// Every pair of docs sharing a term that wanted( x, y ) or wanted( y, x ) admits (x, y local indices), with its summed
// weight and shared terms, sorted by key ( a << 32 | b, a < b ). Terms are added in `postings` order: a fixed FP sum.
template<class Wanted>
inline std::vector<std::pair<std::uint64_t, PairAcc>> sharedTermPairs( const std::vector<TermPosting>& postings, Wanted&& wanted )
{
    HashMap<std::uint64_t, std::size_t>          index;
    std::vector<std::pair<std::uint64_t, PairAcc>> out;
    for( const TermPosting& tp : postings )
    {
        const std::vector<std::uint32_t>& list = *tp.docs;
        for( std::size_t a = 0; a < list.size(); ++a )
        {
            for( std::size_t b = a + 1; b < list.size(); ++b )
            {
                if( !wanted( list[ a ], list[ b ] ) && !wanted( list[ b ], list[ a ] ) )
                {
                    continue;
                }
                const std::uint64_t key = ( std::uint64_t( list[ a ] ) << 32 ) | list[ b ];
                const auto [ it, inserted ] = index.try_emplace( key, out.size() );
                if( inserted )
                {
                    out.emplace_back( key, PairAcc() );
                }
                PairAcc& acc = out[ it->second ].second;
                acc.weight += tp.weight;
                acc.terms.push_back( tp.term );
            }
        }
    }
    std::sort( out.begin(), out.end(), []( const auto& x, const auto& y ) { return x.first < y.first; } );
    return out;
}

// One comparison: the files of `docs`, reporting a pair when wanted( x, y ) says so.
template<class Wanted>
inline void scoreCallScope( const IngestResult& ing, const std::vector<std::uint32_t>& docs,
                            const std::vector<std::vector<std::string_view>>& calls,
                            const std::vector<std::vector<std::string_view>>& defines, Wanted&& wanted,
                            std::vector<ModuleMirrorPair>& out )
{
    HashMap<std::string_view, bool> inTree;   // a name EITHER side defines is not an external call
    for( const std::uint32_t f : docs )
    {
        for( const std::string_view n : defines[ f ] )
        {
            inTree.emplace( n, true );
        }
    }
    HashMap<std::string_view, std::vector<std::uint32_t>> postings;
    for( std::uint32_t d = 0; d < docs.size(); ++d )
    {
        for( const std::string_view n : calls[ docs[ d ] ] )
        {
            if( !inTree.contains( n ) )
            {
                postings[ n ].push_back( d );
            }
        }
    }
    std::vector<std::string_view> terms;
    terms.reserve( postings.size() );
    for( const auto& kv : postings )
    {
        terms.push_back( kv.first );
    }
    std::sort( terms.begin(), terms.end() );   // canonical order: deterministic FP accumulation

    // IDF over THIS scope only, and every external name weighs in its file's norm, so a few shared calls inside a large
    // file score low.
    std::vector<double>      normSq( docs.size(), 0.0 );
    std::vector<TermPosting> nominating;
    for( std::uint32_t ti = 0; ti < terms.size(); ++ti )
    {
        const std::vector<std::uint32_t>& list = postings[ terms[ ti ] ];
        const double idf = std::log( 1.0 + double( docs.size() ) / double( list.size() ) );
        const double w2  = idf * idf;
        for( const std::uint32_t d : list )
        {
            normSq[ d ] += w2;
        }
        if( list.size() <= 32 )   // a ubiquitous name still weighs in each norm, but never nominates a pair
        {
            nominating.push_back( { ti, &list, w2 } );
        }
    }
    for( const auto& [ key, pa ] : sharedTermPairs( nominating, [ & ]( std::uint32_t x, std::uint32_t y ) { return wanted( docs[ x ], docs[ y ] ); } ) )
    {
        const std::uint32_t a = std::uint32_t( key >> 32 ), b = std::uint32_t( key );
        if( pa.terms.size() < kMirrorMinShared )
        {
            continue;
        }
        const float cosine = float( pa.weight / ( std::sqrt( normSq[ a ] ) * std::sqrt( normSq[ b ] ) ) );
        if( cosine < kMirrorMinCosine )
        {
            continue;
        }
        const bool          forward = wanted( docs[ a ], docs[ b ] );
        ModuleMirrorPair    p;
        p.fileA  = forward ? docs[ a ] : docs[ b ];
        p.fileB  = forward ? docs[ b ] : docs[ a ];
        p.shared = pa.terms.size();
        p.cosine = cosine;
        for( std::size_t k = 0; k < pa.terms.size() && k < 8; ++k )
        {
            p.topCallees.emplace_back( terms[ pa.terms[ k ] ] );
        }
        out.push_back( std::move( p ) );
    }
}

}   // namespace mirrorsdetail

inline ModuleMirrorResult findModuleCalleeMirrors( const IngestResult& ing, bool crossRootOnly )
{
    using namespace mirrorsdetail;
    ModuleMirrorResult res;
    const Scoping      scope = scopingOf( ing, crossRootOnly );

    std::vector<std::vector<std::string_view>> calls( ing.files.size() ), defines( ing.files.size() );
    for( const Reference& r : ing.references )
    {
        const std::string_view name( r.calleeName );
        if( r.role == RefRole::Call && r.fileId < ing.files.size() && name.size() >= 2 && !isUbiquitousCallee( name )
            && !isProseOrDataPath( ing.files[ r.fileId ] ) )
        {
            calls[ r.fileId ].push_back( name );
        }
    }
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId < ing.files.size() && !s.name.empty() )
        {
            defines[ s.fileId ].push_back( s.name );
        }
    }

    std::vector<std::uint32_t> own;
    HashMap<std::string_view, std::size_t>  packageIndex;
    std::vector<std::vector<std::uint32_t>> packages;   // in first-file order, which is path order
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        std::sort( calls[ f ].begin(), calls[ f ].end() );
        calls[ f ].erase( std::unique( calls[ f ].begin(), calls[ f ].end() ), calls[ f ].end() );
        if( scope.package[ f ].empty() )
        {
            if( !calls[ f ].empty() )
            {
                own.push_back( f );
            }
            continue;
        }
        const auto [ it, inserted ] = packageIndex.emplace( scope.package[ f ], packages.size() );
        if( inserted )
        {
            packages.emplace_back();
        }
        if( !calls[ f ].empty() )
        {
            packages[ it->second ].push_back( f );
        }
    }
    res.packages        = packages.size();
    res.filesConsidered = own.size();
    for( const auto& p : packages )
    {
        res.filesConsidered += p.size();
    }

    if( own.empty() )   // every root is a dependency: compare them with each other, the only question left to ask
    {
        for( const auto& p : packages )
        {
            own.insert( own.end(), p.begin(), p.end() );
        }
        std::sort( own.begin(), own.end() );
        packages.clear();
    }
    {
        scoreCallScope( ing, own, calls, defines, [ & ]( std::uint32_t x, std::uint32_t y ) { return scope.admits( x, y ) && x < y; }, res.pairs );
    }
    for( const std::vector<std::uint32_t>& pkg : packages )
    {
        if( pkg.empty() )
        {
            continue;
        }
        std::vector<std::uint32_t> docs = own;
        docs.insert( docs.end(), pkg.begin(), pkg.end() );
        std::sort( docs.begin(), docs.end() );
        scoreCallScope( ing, docs, calls, defines, [ & ]( std::uint32_t x, std::uint32_t y )
        {
            return scope.package[ x ].empty() && !scope.package[ y ].empty() && scope.admits( x, y );
        }, res.pairs );
    }

    std::stable_sort( res.pairs.begin(), res.pairs.end(), []( const ModuleMirrorPair& a, const ModuleMirrorPair& b )
    {
        return a.cosine != b.cosine ? a.cosine > b.cosine : a.shared > b.shared;
    } );

    // One row per (project file, package), its best: a package ships the same module as cjs, esm and umd builds.
    HashMap<std::string, std::size_t> kept;
    std::vector<ModuleMirrorPair>     best;
    for( ModuleMirrorPair& m : res.pairs )
    {
        const std::string_view pkg = scope.package[ m.fileB ];
        if( !pkg.empty() )
        {
            const auto [ it, inserted ] = kept.emplace( std::to_string( m.fileA ) + '\x1f' + std::string( pkg ), best.size() );
            if( !inserted )
            {
                ++best[ it->second ].alternates;
                continue;
            }
        }
        best.push_back( std::move( m ) );
    }
    res.pairs = std::move( best );
    return res;
}

namespace mirrorsdetail
{

// One comparison over the functions `units`: pairs sharing kFnMirrorMinShared+ rare calls, when wanted( x, y ) says so.
template<class Wanted>
inline void scoreFunctionScope( const std::vector<NodeId>& units, const std::vector<std::vector<std::string_view>>& calls,
                                const HashMap<std::string_view, bool>& inTree, Wanted&& wanted, std::vector<FunctionMirrorPair>& out )
{
    HashMap<std::string_view, std::vector<std::uint32_t>> postings;
    for( std::uint32_t u = 0; u < units.size(); ++u )
    {
        for( const std::string_view n : calls[ units[ u ] ] )
        {
            if( !inTree.contains( n ) )
            {
                postings[ n ].push_back( u );
            }
        }
    }
    const std::size_t maxDf = std::clamp( units.size() * kFnMirrorRarePercent / 100, kFnMirrorRareFloor, kFnMirrorRareCeiling );
    std::vector<std::string_view> terms;
    for( const auto& kv : postings )
    {
        if( kv.second.size() >= 2 && kv.second.size() <= maxDf )
        {
            terms.push_back( kv.first );
        }
    }
    std::sort( terms.begin(), terms.end() );   // canonical order: deterministic FP accumulation
    std::vector<TermPosting> rare;
    for( std::uint32_t ti = 0; ti < terms.size(); ++ti )
    {
        const std::vector<std::uint32_t>& list = postings[ terms[ ti ] ];
        rare.push_back( { ti, &list, std::log( 1.0 + double( units.size() ) / double( list.size() ) ) } );
    }
    for( const auto& [ key, pa ] : sharedTermPairs( rare, [ & ]( std::uint32_t x, std::uint32_t y ) { return wanted( units[ x ], units[ y ] ); } ) )
    {
        if( pa.terms.size() < kFnMirrorMinShared )
        {
            continue;
        }
        const NodeId x = units[ std::uint32_t( key >> 32 ) ], y = units[ std::uint32_t( key ) ];
        FunctionMirrorPair p;
        p.symA   = wanted( x, y ) ? x : y;
        p.symB   = wanted( x, y ) ? y : x;
        p.shared = pa.terms.size();
        p.score  = pa.weight;
        for( std::size_t k = 0; k < pa.terms.size() && k < 8; ++k )
        {
            p.calls.emplace_back( terms[ pa.terms[ k ] ] );
        }
        out.push_back( std::move( p ) );
    }
}

}   // namespace mirrorsdetail

// Function call mirrors: per function, the external calls it makes; the project's functions are compared with one
// package at a time (module mirrors' scoping), and each project function keeps its best match.
inline FunctionMirrorResult findFunctionCallMirrors( const IngestResult& ing, bool crossRootOnly )
{
    using namespace mirrorsdetail;
    FunctionMirrorResult res;
    const Scoping        scope = scopingOf( ing, crossRootOnly );

    std::vector<std::vector<std::string_view>> calls( ing.symbols.size() );
    for( const Reference& r : ing.references )
    {
        const std::string_view name( r.calleeName );
        if( r.role == RefRole::Call && r.fromSymbol < ing.symbols.size() && r.fileId < ing.files.size() && name.size() >= 2
            && !isUbiquitousCallee( name ) && !isProseOrDataPath( ing.files[ r.fileId ] ) )
        {
            calls[ r.fromSymbol ].push_back( name );
        }
    }
    std::vector<std::vector<std::string_view>> defines( ing.files.size() );
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId < ing.files.size() && !s.name.empty() )
        {
            defines[ s.fileId ].push_back( s.name );
        }
    }

    std::vector<NodeId>                    own;
    HashMap<std::string_view, std::size_t> packageIndex;
    std::vector<std::vector<NodeId>>       packages;   // in first-symbol order, which is path order
    for( NodeId id = 0; id < ing.symbols.size(); ++id )
    {
        std::vector<std::string_view>& c = calls[ id ];
        if( c.empty() || ing.symbols[ id ].kind == SymKind::ModuleScope || ing.symbols[ id ].fileId >= ing.files.size() )
        {
            continue;
        }
        if( isTestSymbol( ing, id ) )
        {
            ++res.skippedTests;
            continue;
        }
        std::sort( c.begin(), c.end() );
        c.erase( std::unique( c.begin(), c.end() ), c.end() );
        ++res.functions;
        const std::string_view pkg = scope.package[ ing.symbols[ id ].fileId ];
        if( pkg.empty() )
        {
            own.push_back( id );
            continue;
        }
        const auto [ it, inserted ] = packageIndex.emplace( pkg, packages.size() );
        if( inserted )
        {
            packages.emplace_back();
        }
        packages[ it->second ].push_back( id );
    }
    if( own.empty() )   // every root is a dependency: compare them with each other, as module mirrors does
    {
        for( const auto& p : packages )
        {
            own.insert( own.end(), p.begin(), p.end() );
        }
        std::sort( own.begin(), own.end() );
        packages.clear();
    }
    const auto fileOf  = [ & ]( NodeId id ) { return ing.symbols[ id ].fileId; };
    // Which side reports: a project function, so each one keeps its own best row. Without node_modules there is no
    // project marker, so the root with fewer functions reports (a project is usually smaller than the library it uses).
    std::vector<std::size_t> rootFunctions( ing.rootLabels.size(), 0 );
    for( const NodeId id : own )
    {
        if( fileOf( id ) < ing.fileRoot.size() && ing.fileRoot[ fileOf( id ) ] < rootFunctions.size() )
        {
            ++rootFunctions[ ing.fileRoot[ fileOf( id ) ] ];
        }
    }
    const auto reportsBefore = [ & ]( NodeId x, NodeId y )
    {
        const std::uint32_t rx = fileOf( x ) < ing.fileRoot.size() ? ing.fileRoot[ fileOf( x ) ] : 0u;
        const std::uint32_t ry = fileOf( y ) < ing.fileRoot.size() ? ing.fileRoot[ fileOf( y ) ] : 0u;
        if( rx == ry || rx >= rootFunctions.size() || ry >= rootFunctions.size() )
        {
            return x < y;
        }
        return rootFunctions[ rx ] != rootFunctions[ ry ] ? rootFunctions[ rx ] < rootFunctions[ ry ] : rx < ry;
    };
    const auto inTreeOf = [ & ]( const std::vector<NodeId>& units )   // a name EITHER side defines is not an external call
    {
        HashMap<std::string_view, bool> inTree;
        for( const NodeId id : units )
        {
            for( const std::string_view n : defines[ fileOf( id ) ] )
            {
                inTree.emplace( n, true );
            }
        }
        return inTree;
    };
    scoreFunctionScope( own, calls, inTreeOf( own ), [ & ]( NodeId x, NodeId y )
    {
        return scope.admits( fileOf( x ), fileOf( y ) ) && reportsBefore( x, y );
    }, res.pairs );
    for( const std::vector<NodeId>& pkg : packages )
    {
        std::vector<NodeId> units = own;
        units.insert( units.end(), pkg.begin(), pkg.end() );
        std::sort( units.begin(), units.end() );
        scoreFunctionScope( units, calls, inTreeOf( units ), [ & ]( NodeId x, NodeId y )
        {
            return scope.package[ fileOf( x ) ].empty() && !scope.package[ fileOf( y ) ].empty() && scope.admits( fileOf( x ), fileOf( y ) );
        }, res.pairs );
    }

    std::stable_sort( res.pairs.begin(), res.pairs.end(), []( const FunctionMirrorPair& a, const FunctionMirrorPair& b )
    {
        return a.shared != b.shared ? a.shared > b.shared : a.score > b.score;
    } );
    // One row per project function, its best match; the rest are counted in more=.
    HashMap<NodeId, std::size_t>    kept;
    std::vector<FunctionMirrorPair> best;
    for( FunctionMirrorPair& m : res.pairs )
    {
        const auto [ it, inserted ] = kept.emplace( m.symA, best.size() );
        if( !inserted )
        {
            ++best[ it->second ].alternates;
            continue;
        }
        best.push_back( std::move( m ) );
    }
    res.pairs = std::move( best );
    return res;
}

}   // namespace rw
