#pragma once
// PY-PROTOCOL (#386, langfacts.h methodSetDispatch): Python's structural rule. A class satisfies a `typing.Protocol` P when it holds
// every member P declares — and Python writes no clause naming P, so the extends/implements map lists only the classes that name it.
// A call `x.m()` on a receiver typed P reaches P's own `m` (its `...` stub, the static target) and the `m` of every in-tree class
// covering P: each one an edge, every one proven by the rule.
//
// WHICH P. The class the receiver's bare annotation means in the caller's file, by that file's own class or import (graph.h
// buildPythonProtocolNames): a class of the same name imported from outside the tree is not P.
//
// THE SOURCE IS READ (PyClassReader), as gomethodset.h reads Go's: the index keeps no decorator, no default, no `*` of a parameter
// list. One file's tokens give every class of it its base clause and the statements of its body; nothing is kept but those facts.
//
// EXACT OR NO ANSWER. P's method set is CLOSED when `Protocol` is a direct base that the file's imports bind to typing or
// typing_extensions (`asyncio.Protocol` is no such base), every other base is an in-tree Protocol whose set is closed (its members are
// P's too), and P's body holds plain `def`s alone: an attribute, a property, `__call__`, a decorated method or a nested class is a
// member this reader does not compare, and leaves the set open. A closed set of ONE method answers nothing either: `close()` or
// `run()` alone is satisfied by half a tree, by accident. No closed set, or no class covering it: the answer is today's.
//
// COVERS (coversSet). Every name of the set is a method the class holds, its own or the one Python's lookup order over its in-tree bases
// reaches first (mroOf), that takes every call P's takes (pyTakes): no more required positional parameters and no fewer in all, P's
// keyword-only names, `*args` and `**kwargs` where P has them, and a result awaited the same way. Parameter and result TYPES are not
// compared. An abstract method, an unread decorator, a name some branch of the body may rebind, or a base outside the tree ahead of the
// name drops the class: the list is a floor, never a guess.

#include "defectshape.h"   // detail::lexPython — the Python tokens; splitArgs / matchClose over them
#include "docparse.h"      // detail::readWholeFile — a file's classes are read off its source
#include "infra/namesplit.h"   // afterLast — a dotted name's own name
#include "infra/sortutil.h"
#include "model.h"
#include "receiverevidence.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{

// what the caller does with a method's result: use it, `await` it, or iterate it with `async for`
enum class PyResult : std::uint8_t { Value, Awaitable, AsyncIterator };

struct PyParam
{
    std::string name;
    bool        required       = false;   // no default
    bool        positionalOnly = false;   // written before a `/`: no keyword reaches it
};

// one method's parameters after `self` / `cls`
struct PyParams
{
    std::vector<PyParam> positional;
    std::vector<PyParam> keywordOnly;
    bool                 rest       = false;   // `*args`
    bool                 anyKeyword = false;   // `**kwargs`
    bool                 untyped    = false;   // both of them, unannotated or `Any`: typing's "any arguments from here on"
};

// one name a class body binds
struct PyMember
{
    std::string   name;
    std::uint32_t at         = 0;       // the byte of the name in its file
    bool          method     = false;   // a `def` whose parameter list is the caller's (no decorator that may change it)
    bool          isAbstract = false;
    PyParams      params;
    PyResult      result = PyResult::Value;
};

struct PyClass
{
    bool                     protocol  = false;   // typing's Protocol is a direct base
    bool                     plainBody = true;    // plain `def`s, docstrings, `...` and `pass` alone
    std::vector<std::string> bases;               // the other bases, last name each, in order ("" = a base expression not read)
    std::vector<PyMember>    members;             // one per name, the last binding
};

// does every call `want` takes run against `have`
inline bool pyTakes( const PyMember& have, const PyMember& want )
{
    const PyParams& h     = have.params;
    const PyParams& w     = want.params;
    const auto      named = []( const std::vector<PyParam>& list, const PyParam& p, bool requiredOnly )   // a keyword one of `list` and `p` share
    { return !p.positionalOnly && std::ranges::any_of( list, [ & ]( const PyParam& q ) { return q.name == p.name && !q.positionalOnly && ( q.required || !requiredOnly ); } ); };
    if( !have.method || have.result != want.result || ( h.positional.size() < w.positional.size() && !h.rest ) )
    {
        return false;
    }
    if( w.untyped )
    {
        return true;
    }
    if( ( w.rest && !h.rest ) || ( w.anyKeyword && !h.anyKeyword ) )
    {
        return false;
    }
    const auto alwaysPassed = [ & ]( const PyParam& p ) { return !p.required || named( w.keywordOnly, p, /*requiredOnly=*/true ); };
    for( std::size_t i = 0; i < h.positional.size(); ++i )   // a parameter past those P always passes needs a default, or P's keyword
    {
        if( !( i < w.positional.size() && w.positional[ i ].required ) && !alwaysPassed( h.positional[ i ] ) )
        {
            return false;
        }
    }
    return std::ranges::all_of( h.keywordOnly, alwaysPassed )
           && std::ranges::all_of( w.keywordOnly, [ & ]( const PyParam& p ) { return h.anyKeyword || named( h.keywordOnly, p, false ) || named( h.positional, p, false ); } );
}

// one Python file's classes, read off its tokens
class PyClassReader
{
public:
    explicit PyClassReader( std::string_view text ) : text_( text ), toks_( defectshape::detail::lexPython( text ) ) { readImports(); }

    // the class `name` whose `class` keyword is the first at or after byte `start` (a decorated class's span may open at its decorator)
    PyClass read( std::string_view name, std::uint32_t start, std::uint32_t end ) const
    {
        PyClass     out;
        std::size_t k = std::size_t( rw::sortutil::lowerBound( toks_, start, {}, &Tok::begin ) - toks_.begin() );
        while( k + 1 < toks_.size() && toks_[ k ].begin < end && !( is( k, "class" ) && is( k + 1, name ) ) )
        {
            ++k;
        }
        if( k + 1 >= toks_.size() || toks_[ k ].begin >= end )
        {
            out.plainBody = false;
            return out;
        }
        std::size_t at = pastTypeParams( k + 2 );
        if( is( at, "(" ) )
        {
            const std::size_t close = defectshape::detail::matchClose( text_, toks_, at );
            readBases( at, close, out );
            at = close + 1;
        }
        readBody( at + 1, out );   // past the `:`
        return out;
    }

private:
    using Tok      = defectshape::detail::Tok;
    using TokKind  = defectshape::detail::TokKind;
    using ArgRange = defectshape::detail::ArgRange;

    bool             is( std::size_t k, std::string_view s ) const noexcept { return defectshape::detail::tokAt( text_, toks_, k, s ); }
    std::string_view word( std::size_t k ) const noexcept { return defectshape::detail::tokText( text_, toks_[ k ] ); }
    std::string_view nameAt( std::size_t k ) const noexcept   // the identifier token k is, "" for any other token and past the end
    {
        return k < toks_.size() && toks_[ k ].kind == TokKind::Ident ? word( k ) : std::string_view{};
    }
    std::size_t      lineEnd( std::size_t k ) const   // the "\n" token that ends token k's logical line, or the token count
    {
        while( k < toks_.size() && !is( k, "\n" ) ) { ++k; }
        return k;
    }
    std::size_t column( std::size_t k ) const noexcept
    {
        const std::size_t nl = toks_[ k ].begin == 0 ? std::string_view::npos : text_.rfind( '\n', toks_[ k ].begin - 1 );
        return toks_[ k ].begin - ( nl == std::string_view::npos ? 0 : nl + 1 );
    }
    std::size_t pastTypeParams( std::size_t k ) const   // `class Box[T]`, `def get[T]`
    {
        return is( k, "[" ) ? defectshape::detail::matchClose( text_, toks_, k ) + 1 : k;
    }
    // `a.b.C` from token k: the dotted name, k left after it ("" when k starts none)
    std::string dotted( std::size_t& k ) const
    {
        std::string out;
        while( !nameAt( k ).empty() )
        {
            out.append( word( k++ ) );
            if( !is( k, "." ) || nameAt( k + 1 ).empty() )
            {
                break;
            }
            out.append( word( k++ ) );
        }
        return out;
    }

    // a `def` or a `class` statement starts at token k: the token of its keyword; the token count for any other statement
    std::size_t definitionAt( std::size_t k ) const
    {
        const std::size_t head = is( k, "async" ) ? k + 1 : k;
        return is( head, "def" ) || is( head, "class" ) ? head : toks_.size();
    }

    // ---- imports -----------------------------------------------------------------------------------------------------
    // every `import a.b as c` / `from m import x as y` of module scope, in a branch too (typing sits under `if TYPE_CHECKING:`): an
    // import in a `def` or a class body binds no name of the module's. A module's own unconditional `def x`, `class x` or `x = …`
    // takes the name from an import above it: ".x", which is no path an import binds.
    void readImports()
    {
        for( std::size_t k = 0; k < toks_.size(); )
        {
            const std::size_t def = definitionAt( k );
            const std::size_t own = def < toks_.size() ? def + 1 : is( k + 1, "=" ) ? k : toks_.size();
            if( !nameAt( own ).empty() && column( k ) == 0 )
            {
                imported_.insert_or_assign( std::string( word( own ) ), std::string( 1, '.' ).append( word( own ) ) );
            }
            if( def < toks_.size() )
            {
                k = statementEnd( k, column( k ) );
                continue;
            }
            const std::size_t next = lineEnd( k ) + 1;
            if( is( k, "import" ) )
            {
                readImportedNames( k + 1, {} );
            }
            else if( is( k, "from" ) )
            {
                std::string module;
                for( ++k; k < toks_.size() && !is( k, "import" ) && !is( k, "\n" ); ++k )
                {
                    module.append( word( k ) );
                }
                if( is( k, "import" ) )
                {
                    readImportedNames( k + 1, module + "." );
                }
            }
            k = next;
        }
    }
    void readImportedNames( std::size_t k, const std::string& prefix )
    {
        if( is( k, "(" ) )
        {
            ++k;
        }
        while( !nameAt( k ).empty() )
        {
            const std::string path  = dotted( k );
            std::string       local = path.substr( 0, path.find( '.' ) );   // `import a.b` binds a
            std::string       whole = prefix.empty() && !is( k, "as" ) ? local : prefix + path;
            if( is( k, "as" ) && !nameAt( k + 1 ).empty() )
            {
                local.assign( word( k + 1 ) );
                k += 2;
            }
            imported_.insert_or_assign( std::move( local ), std::move( whole ) );
            if( is( k, "," ) )
            {
                ++k;
            }
        }
    }
    // `t.Protocol` under `import typing as t` → "typing.Protocol"; a name the file does not import stays as written
    std::string importedPath( const std::string& path ) const
    {
        const std::size_t dot = path.find( '.' );
        const auto        hit = imported_.find( path.substr( 0, dot ) );
        return hit == imported_.end() ? path : hit->second + ( dot == std::string::npos ? std::string{} : path.substr( dot ) );
    }

    // the name typing gives what the file writes as `path`; "" for a name the file binds to anything else
    std::string typingName( const std::string& path ) const
    {
        const std::string whole = importedPath( path );
        const std::size_t dot   = whole.find( '.' );
        return dot != std::string::npos && rw::isOneOf( std::string_view( whole ).substr( 0, dot ), { "typing", "typing_extensions" } ) ? whole.substr( dot + 1 ) : std::string{};
    }

    // ---- the base clause ---------------------------------------------------------------------------------------------
    void readBases( std::size_t open, std::size_t close, PyClass& out ) const
    {
        for( const ArgRange& arg : defectshape::detail::splitArgs( text_, toks_, open, std::min( close, toks_.size() ) ) )
        {
            std::size_t       k    = arg.first;
            const std::string path = arg.empty() ? std::string{} : dotted( k );
            if( arg.empty() || is( k, "=" ) )
            {
                continue;   // a trailing comma, `metaclass=ABCMeta`
            }
            if( pastTypeParams( k ) != arg.last + 1 )   // `*bases`, `namedtuple( … )`
            {
                out.bases.emplace_back();
                continue;
            }
            const std::string whole  = importedPath( path );
            const std::string typing = typingName( path );
            if( typing == "Protocol" )
            {
                out.protocol = true;
            }
            else if( typing != "Generic" && !rw::isOneOf( whole, { "object", "abc.ABC" } ) )   // these hold no member
            {
                out.bases.emplace_back( namesplit::afterLast( whole, "." ) );
            }
        }
    }

    // ---- the body ----------------------------------------------------------------------------------------------------
    struct Decorators
    {
        bool isAbstract = false;
        bool isStatic   = false;
        bool bound      = false;   // `@staticmethod`, `@classmethod`: a method of the class, not a plain one
        bool overload   = false;
        bool unread     = false;   // any other: the call's parameters may not be the `def`'s
    };

    void readBody( std::size_t k, PyClass& out ) const
    {
        if( !is( k, "\n" ) )   // `class Marker( Protocol ): ...`
        {
            out.plainBody = isFiller( k );
            return;
        }
        if( ++k >= toks_.size() )
        {
            return;
        }
        const std::size_t indent = column( k );
        for( Decorators marks; k < toks_.size() && column( k ) >= indent; )
        {
            const std::size_t next = statementEnd( k, indent );
            if( is( k, "@" ) )
            {
                noteDecorator( k + 1, marks );
            }
            else
            {
                readStatement( k, next, marks, out );
                marks = {};
            }
            k = next;
        }
    }
    // past token k's statement: its logical line and the deeper-indented lines under it
    std::size_t statementEnd( std::size_t k, std::size_t indent ) const
    {
        do
        {
            k = lineEnd( k ) + 1;
        } while( k < toks_.size() && column( k ) > indent );
        return std::min( k, toks_.size() );
    }
    // a line binding nothing: a docstring, `...`, `pass`
    bool isFiller( std::size_t k ) const
    {
        for( const std::size_t end = lineEnd( k ); k < end; ++k )
        {
            if( toks_[ k ].kind != TokKind::String && !is( k, "..." ) && !is( k, "pass" ) && !is( k, ";" ) )
            {
                return false;
            }
        }
        return true;
    }
    void noteDecorator( std::size_t k, Decorators& marks ) const
    {
        const std::string path     = dotted( k );
        const std::string whole    = importedPath( path );
        const std::string typing   = typingName( path );
        const bool        isStatic = whole == "staticmethod";
        const bool        isClass  = whole == "classmethod";
        const bool        abstract = whole == "abc.abstractmethod";
        marks.isAbstract |= abstract;
        marks.isStatic |= isStatic;
        marks.bound |= isStatic || isClass;
        marks.overload |= typing == "overload";
        marks.unread |= !is( k, "\n" ) || !( abstract || isStatic || isClass || rw::isOneOf( typing, { "overload", "override", "final" } ) );
    }
    void readStatement( std::size_t k, std::size_t end, const Decorators& marks, PyClass& out ) const
    {
        // names the interpreter reads, no member of a protocol (typing's own list)
        static constexpr std::array<std::string_view, 7> kNoMember = { "__init__", "__new__", "__slots__", "__match_args__", "__doc__", "__subclasshook__", "__class_getitem__" };
        const std::size_t def = is( k, "async" ) ? k + 1 : k;
        if( isFiller( k ) )
        {
            return;
        }
        if( !is( def, "def" ) || nameAt( def + 1 ).empty() )
        {
            const bool counts = !std::ranges::contains( kNoMember, nameAt( k ) );
            out.plainBody     = out.plainBody && !counts;
            if( counts )
            {
                bindOthers( k, end, out );
            }
            return;
        }
        PyMember m;
        m.name.assign( word( def + 1 ) );
        if( std::ranges::contains( kNoMember, m.name ) )
        {
            return;
        }
        m.at          = toks_[ def + 1 ].begin;
        m.isAbstract  = marks.isAbstract;
        m.method      = !marks.unread && readSignature( def, end, marks.isStatic, m );
        out.plainBody = out.plainBody && m.method && !marks.bound && !marks.overload && m.name != "__call__";
        if( !marks.overload )   // an `@overload` line types the body that follows it
        {
            bind( std::move( m ), out );
        }
    }
    static void bind( PyMember m, PyClass& out )
    {
        std::erase_if( out.members, [ & ]( const PyMember& o ) { return o.name == m.name; } );
        out.members.push_back( std::move( m ) );
    }
    void bindOther( std::size_t k, PyClass& out ) const   // token k, when it is a name: bound to something that is no method read here
    {
        if( !nameAt( k ).empty() )
        {
            bind( PyMember{ .name = std::string( word( k ) ), .at = toks_[ k ].begin }, out );
        }
    }
    // the names a statement other than a `def` may bind: `size: int` and `class Meta:` their own, `a = b = …` its targets, and any other
    // one that can (an `if` and every other block, `del`, an import) each name written in it outside the `def`s and classes under it
    void bindOthers( std::size_t k, std::size_t end, PyClass& out ) const
    {
        const bool isClass = is( k, "class" );
        if( isClass || is( k + 1, ":" ) )
        {
            bindOther( isClass ? k + 1 : k, out );
            return;
        }
        const std::size_t targets = lastAssign( k );
        if( targets > k )
        {
            for( ; k < targets; ++k ) { bindOther( k, out ); }
            return;
        }
        while( k < end )
        {
            if( const std::size_t def = definitionAt( k ); def < toks_.size() )
            {
                bindOther( def + 1, out );
                k = statementEnd( k, column( k ) );
                continue;
            }
            for( const std::size_t stop = lineEnd( k ); k < stop; ++k ) { bindOther( k, out ); }
            ++k;   // the "\n"
        }
    }
    std::size_t lastAssign( std::size_t k ) const   // the last `=` of token k's line outside every bracket; k itself when it has none
    {
        std::size_t last = k;
        for( const std::size_t stop = lineEnd( k ); k < stop; ++k )
        {
            last = is( k, "=" ) ? k : last;
            k    = pastBrackets( k );
        }
        return last;
    }
    std::size_t pastBrackets( std::size_t k ) const   // the bracket closing the one token k opens, else k
    {
        return rw::isOneOf( word( k ), { "(", "[", "{" } ) ? defectshape::detail::matchClose( text_, toks_, k ) : k;
    }

    // ---- a signature -------------------------------------------------------------------------------------------------
    // `async def name[T]( self, … ) -> R:` with its `def` at token `def` and its body ending at `end`; false: not read
    bool readSignature( std::size_t def, std::size_t end, bool isStatic, PyMember& m ) const
    {
        const std::size_t open  = pastTypeParams( def + 2 );
        const std::size_t close = is( open, "(" ) ? defectshape::detail::matchClose( text_, toks_, open ) : toks_.size();
        if( close >= end )
        {
            return false;
        }
        readParams( open, close, m.params );
        if( !isStatic && !m.params.positional.empty() )
        {
            m.params.positional.erase( m.params.positional.begin() );
        }
        else if( !isStatic && !m.params.rest )
        {
            return false;   // no `self` to bind
        }
        m.result = resultOf( def, close + 1, end );
        return true;
    }
    void readParams( std::size_t open, std::size_t close, PyParams& out ) const
    {
        bool keywordOnly = false;
        bool anyTyped    = true;   // every starred parameter unannotated or `Any`
        for( const ArgRange& arg : defectshape::detail::splitArgs( text_, toks_, open, close ) )
        {
            const bool star  = !arg.empty() && is( arg.first, "*" );
            const bool stars = !arg.empty() && is( arg.first, "**" );
            if( star || stars )
            {
                const bool named = arg.last > arg.first;   // a bare `*` only opens the keyword-only part
                keywordOnly      = true;
                out.rest |= star && named;
                out.anyKeyword |= stars;
                anyTyped = anyTyped && ( arg.last <= arg.first + 1 || ( arg.last == arg.first + 3 && is( arg.last, "Any" ) ) );
            }
            else if( !arg.empty() && is( arg.first, "/" ) )
            {
                std::ranges::for_each( out.positional, []( PyParam& p ) { p.positionalOnly = true; } );
            }
            else if( !arg.empty() && !nameAt( arg.first ).empty() )
            {
                ( keywordOnly ? out.keywordOnly : out.positional ).push_back( { .name = std::string( word( arg.first ) ), .required = !hasDefault( arg ) } );
            }
        }
        out.untyped = out.rest && out.anyKeyword && anyTyped;
    }
    bool hasDefault( const ArgRange& arg ) const   // `key: Annotated[ int, Field( gt=0 ) ] = 3`: the `=` outside every bracket
    {
        for( std::size_t k = arg.first; k <= arg.last; ++k )
        {
            if( is( k, "=" ) )
            {
                return true;
            }
            k = pastBrackets( k );
        }
        return false;
    }
    // how the result is consumed: an `async def` is awaited, with a `yield` in it iterated; a plain `def` as its annotation's head says
    PyResult resultOf( std::size_t def, std::size_t k, std::size_t end ) const
    {
        if( def > 0 && is( def - 1, "async" ) )
        {
            return yields( k, end ) ? PyResult::AsyncIterator : PyResult::Awaitable;
        }
        std::string head;
        if( is( k, "->" ) && k + 1 < end )
        {
            const Tok& t = toks_[ ++k ];
            head         = t.kind == TokKind::String ? std::string( defectshape::detail::tokContent( text_, t ) ) : dotted( k );
            head.erase( std::min( head.find( '[' ), head.size() ) );   // `"Awaitable[None]"`
        }
        const std::string whole = importedPath( head );
        const std::string name  = whole.starts_with( "collections.abc." ) ? whole.substr( std::string_view( "collections.abc." ).size() ) : typingName( head );
        return rw::isOneOf( name, { "Awaitable", "Coroutine" } ) || rw::isOneOf( whole, { "asyncio.Future", "asyncio.Task" } ) ? PyResult::Awaitable
               : rw::isOneOf( name, { "AsyncIterator", "AsyncIterable", "AsyncGenerator" } )                                   ? PyResult::AsyncIterator
                                                                                                                                 : PyResult::Value;
    }
    bool yields( std::size_t k, std::size_t end ) const   // a `yield` in [ k, end ) outside the functions and classes defined there
    {
        while( k < end )
        {
            if( definitionAt( k ) < toks_.size() )
            {
                k = statementEnd( k, column( k ) );
                continue;
            }
            for( const std::size_t stop = std::min( lineEnd( k ), end ); k < stop; ++k )
            {
                if( is( k, "yield" ) )
                {
                    return true;
                }
            }
            ++k;   // the "\n"
        }
        return false;
    }

    std::string_view                  text_;
    std::vector<Tok>                  toks_;
    HashMap<std::string, std::string> imported_;   // a local name → the dotted path its import binds
};

class PyProtocolSets
{
public:
    PyProtocolSets( const IngestResult& ing, const ReceiverEvidence& recvEv, const std::vector<std::vector<NodeId>>& implementors, const std::vector<std::vector<std::uint8_t>>& bound )
        : ing_( ing ), recvEv_( recvEv ), implementors_( implementors ), bound_( bound ) {}

    static constexpr std::uint8_t kBaseBoundProven = 0;   // BaseBound::Proven, which ifacedispatch.h defines after this header (and asserts the value)

    // `callee` called on a receiver typed `type`: the Protocol's own declaration of it and the body every in-tree class covering the
    // Protocol runs, into `out`. false: `type` is no Protocol, no closed set of two methods or more holds `callee`, or no class covers it.
    bool dispatch( NodeId type, std::string_view callee, std::vector<NodeId>& out ) const
    {
        if( !mayBeProtocol( type ) )
        {
            return false;
        }
        const std::string key = std::to_string( type ).append( 1, '#' ).append( callee );
        auto              hit = answers_.find( key );
        if( hit == answers_.end() )
        {
            hit = answers_.emplace( key, bodiesOf( type, callee ) ).first;
        }
        out.insert( out.end(), hit->second.begin(), hit->second.end() );
        return !hit->second.empty();
    }

private:
    struct Held   // a member and the class whose body binds it
    {
        const PyMember* member = nullptr;
        NodeId          cls    = kNoNode;
    };
    struct MethodSet
    {
        bool              closed = false;
        std::vector<Held> members;   // one per name
    };

    // cheap: is `type` one of the classes graph.h buildPythonProtocolNames found; its file's imports decide it (PyClassReader)
    bool mayBeProtocol( NodeId type ) const
    {
        if( recvEv_.types.pyProtocolNames != nullptr && protocols_.empty() )
        {
            for( const auto& named : *recvEv_.types.pyProtocolNames ) { protocols_.insert( named.second ); }
        }
        return protocols_.contains( type );
    }

    std::vector<NodeId> bodiesOf( NodeId type, std::string_view callee ) const
    {
        const MethodSet set  = setOf( type );   // a copy: setOf adds entries to the table
        const auto      want = std::ranges::find( set.members, callee, []( const Held& h ) { return std::string_view( h.member->name ); } );
        if( !set.closed || set.members.size() < 2 || want == set.members.end() )
        {
            return {};
        }
        std::vector<NodeId> out;
        for( NodeId cls : classesHolding( callee ) )
        {
            if( const NodeId body = coversSet( cls, set, callee ); body != kNoNode )
            {
                out.push_back( body );
            }
        }
        if( const NodeId decl = symbolOf( *want ); !out.empty() && decl != kNoNode )
        {
            out.push_back( decl );
        }
        return out;
    }

    // the method set of Protocol `type`, its in-tree Protocol bases' members after its own; open for anything else
    const MethodSet& setOf( NodeId type ) const
    {
        const auto [ slot, isNew ] = sets_.try_emplace( type );
        MethodSet& set             = slot->second;
        set.closed                 = set.closed || isNew;
        for( std::size_t i = 0; isNew && set.closed && i < mroOf( type ).size(); ++i )
        {
            const NodeId   at = mroOf( type )[ i ];
            const PyClass* c  = at == kNoNode ? nullptr : &classOf( at );
            set.closed        = c != nullptr && c->protocol && c->plainBody;
            for( std::size_t m = 0; set.closed && m < c->members.size(); ++m )
            {
                if( std::ranges::none_of( set.members, [ & ]( const Held& h ) { return h.member->name == c->members[ m ].name; } ) )
                {
                    set.members.push_back( { &c->members[ m ], at } );
                }
            }
        }
        return set;
    }

    // the body of `callee` an instance of `cls` runs when `cls` covers `set`; kNoNode when it does not. A Protocol has no instances.
    NodeId coversSet( NodeId cls, const MethodSet& set, std::string_view callee ) const
    {
        NodeId body = kNoNode;
        if( classOf( cls ).protocol )
        {
            return kNoNode;
        }
        for( const Held& want : set.members )
        {
            const std::optional<Held> have = memberOf( cls, want.member->name );
            if( !have || have->member == nullptr || have->member->isAbstract || !pyTakes( *have->member, *want.member ) )
            {
                return kNoNode;
            }
            body = want.member->name == callee ? symbolOf( *have ) : body;
        }
        return body;
    }

    // what a lookup of `name` on `cls` finds. A null member: nothing binds it. nullopt: a class this tree does not show comes first, and may.
    std::optional<Held> memberOf( NodeId cls, std::string_view name ) const
    {
        for( const NodeId at : mroOf( cls ) )
        {
            if( at == kNoNode )
            {
                return std::nullopt;
            }
            const PyClass& c = classOf( at );
            if( const auto own = std::ranges::find( c.members, name, []( const PyMember& m ) { return std::string_view( m.name ); } ); own != c.members.end() )
            {
                return Held{ &*own, at };
            }
        }
        return Held{};
    }
    // The classes a lookup on `cls` asks, in Python's order (C3): `cls`, then again and again the first head of its bases' own orders, and
    // of the base list itself, that no other one of them still holds further down. kNoNode ends it where a base outside the tree (or one
    // no evidence binds) is next: that one is taken to have no ancestor in the tree. It stands alone when no order holds: a base cycle, or
    // bases Python refuses.
    const std::vector<NodeId>& mroOf( NodeId cls ) const
    {
        if( const auto hit = orders_.find( cls ); hit != orders_.end() )
        {
            return hit->second;
        }
        orders_.emplace( cls, std::vector<NodeId>{ kNoNode } );   // while it is built: a base cycle has no order
        std::vector<std::vector<NodeId>> rest;
        std::vector<NodeId>              direct;
        for( const std::string& written : classOf( cls ).bases )
        {
            direct.push_back( baseOf( cls, written ) );
            rest.push_back( direct.back() == kNoNode ? std::vector<NodeId>{ kNoNode } : mroOf( direct.back() ) );
        }
        rest.push_back( std::move( direct ) );
        std::vector<NodeId> order = { cls };
        for( ;; )
        {
            std::erase_if( rest, []( const auto& r ) { return r.empty(); } );
            if( rest.empty() || order.back() == kNoNode )
            {
                break;
            }
            const auto blocked = [ & ]( NodeId c ) { return c != kNoNode && std::ranges::any_of( rest, [ & ]( const auto& r ) { return std::find( r.begin() + 1, r.end(), c ) != r.end(); } ); };
            const auto first   = std::ranges::find_if( rest, [ & ]( const auto& r ) { return !blocked( r.front() ); } );
            if( first == rest.end() )
            {
                order.assign( 1, kNoNode );
                break;
            }
            const NodeId next = first->front();
            order.push_back( next );
            std::ranges::for_each( rest, [ & ]( auto& r ) { r.erase( r.begin(), r.begin() + ( r.front() == next ) ); } );
        }
        return orders_.insert_or_assign( cls, std::move( order ) ).first->second;
    }

    // ---- the tree's classes ------------------------------------------------------------------------------------------
    // the classes whose own body defines a method named `callee`, and every class below them (it may hold the name through them)
    std::vector<NodeId> classesHolding( std::string_view callee ) const
    {
        indexOnce();
        std::vector<NodeId> out;
        if( const auto named = methods_.find( callee ); named != methods_.end() )
        {
            for( NodeId m : named->second )
            {
                const Symbol& s = ing_.symbols[ m ];
                if( const NodeId cls = recvEv_.classAt( s.fileId, s.sigStartByte, s.endByte ); cls != kNoNode )
                {
                    out.push_back( cls );
                }
            }
        }
        HashSet<NodeId> seen( out.begin(), out.end() );
        for( std::size_t i = 0; i < out.size(); ++i )
        {
            const NodeId base = out[ i ];
            for( std::size_t k = 0; base < implementors_.size() && k < implementors_[ base ].size(); ++k )
            {
                if( proven( base, k ) && seen.insert( implementors_[ base ][ k ] ).second )
                {
                    out.push_back( implementors_[ base ][ k ] );
                }
            }
        }
        return out;
    }
    bool proven( NodeId base, std::size_t k ) const { return bound_.empty() || bound_[ base ][ k ] == kBaseBoundProven; }   // only evidence hands a class its base's methods

    // the one class a base clause of `cls` names `written` is bound to; kNoNode when none is, or two are
    NodeId baseOf( NodeId cls, std::string_view written ) const
    {
        indexOnce();
        NodeId     one = kNoNode;
        const auto ups = bases_.find( cls );
        for( std::size_t i = 0; ups != bases_.end() && i < ups->second.size(); ++i )
        {
            if( const NodeId b = ups->second[ i ]; ing_.symbols[ b ].name == written )
            {
                if( one != kNoNode )
                {
                    return kNoNode;
                }
                one = b;
            }
        }
        return one;
    }
    void indexOnce() const
    {
        if( indexed_ )
        {
            return;
        }
        indexed_ = true;
        for( const Symbol& s : ing_.symbols )
        {
            if( s.lang == Lang::Python && ReceiverEvidence::callableKind( s.kind ) )
            {
                methods_[ s.name ].push_back( s.id );
            }
        }
        for( NodeId base = 0; base < implementors_.size(); ++base )
        {
            for( std::size_t k = 0; ing_.symbols[ base ].lang == Lang::Python && k < implementors_[ base ].size(); ++k )
            {
                if( proven( base, k ) )
                {
                    bases_[ implementors_[ base ][ k ] ].push_back( base );
                }
            }
        }
    }
    // the symbol of a held member: the innermost callable of its name around the name's own byte
    NodeId symbolOf( const Held& h ) const
    {
        NodeId              best = kNoNode;
        const std::uint32_t f    = ing_.symbols[ h.cls ].fileId;
        for( NodeId c : recvEv_.fnsByFile[ f ] )   // ascending starts
        {
            const Symbol& s = ing_.symbols[ c ];
            best            = s.name == h.member->name && s.sigStartByte <= h.member->at && h.member->at < s.endByte ? c : best;
        }
        return best;
    }
    // class `cls` as its source writes it
    const PyClass& classOf( NodeId cls ) const
    {
        if( !slot_.contains( cls ) )
        {
            readFileOf( cls );
        }
        return read_[ slot_[ cls ] ];
    }
    // keep every Python class of `cls`'s file, and nothing of the text. A `cls` this leaves out (no Python class, no readable file) is
    // kept as a class whose bases are unknown.
    void readFileOf( NodeId cls ) const
    {
        const std::uint32_t f    = ing_.symbols[ cls ].fileId;
        const std::string   text = docparse::detail::readWholeFile( diskPath( ing_, f ) ).value_or( std::string{} );
        const PyClassReader reader( text );
        for( NodeId c : recvEv_.classesByFile[ f ] )
        {
            const Symbol& s = ing_.symbols[ c ];
            if( s.lang == Lang::Python && !text.empty() )
            {
                keep( c, reader.read( s.name, s.sigStartByte, s.endByte ) );
            }
        }
        if( !slot_.contains( cls ) )
        {
            PyClass unread;
            unread.plainBody = false;
            unread.bases.emplace_back();
            keep( cls, std::move( unread ) );
        }
    }
    const PyClass& keep( NodeId cls, PyClass c ) const
    {
        slot_.insert_or_assign( cls, std::uint32_t( read_.size() ) );
        return read_.emplace_back( std::move( c ) );
    }

    const IngestResult&                                    ing_;
    const ReceiverEvidence&                                recvEv_;
    const std::vector<std::vector<NodeId>>&                implementors_;
    const std::vector<std::vector<std::uint8_t>>&          bound_;
    mutable std::deque<PyClass>                            read_;      // a deque: members are pointed at while more classes are read
    mutable HashMap<NodeId, std::uint32_t>                 slot_;      // class id → its entry of read_
    mutable HashMap<NodeId, MethodSet>                     sets_;      // Protocol id → its method set
    mutable HashMap<NodeId, std::vector<NodeId>>           orders_;    // class id → mroOf's answer
    mutable HashSet<NodeId>                                protocols_; // the classes buildPythonProtocolNames found
    mutable HashMap<std::string, std::vector<NodeId>>      answers_;   // "type#callee" → dispatch's answer, empty for none
    mutable HashMap<std::string_view, std::vector<NodeId>> methods_;   // name → the Python callables so named
    mutable HashMap<NodeId, std::vector<NodeId>>           bases_;     // class id → the in-tree bases its clause is bound to
    mutable bool                                           indexed_ = false;
};

}   // namespace rw
