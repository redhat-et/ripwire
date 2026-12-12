#pragma once
// GO-DISPATCH (BRIEF-5 PR2, langfacts.h methodSetDispatch): Go's own implements rule. A type implements an interface I when
// its method set holds every method of I's method set with an IDENTICAL signature — and Go writes no clause naming I, so the
// extends/implements map lists nothing. A call `x.M()` on a receiver typed I reaches I's own method M (the static target,
// bodiless) and the M of every in-tree type implementing I: each one an edge, every one proven by the rule.
//
// SIGNATURES (GoSigReader) are read off the source: Symbol::params holds a Go method's RECEIVER list (editcheckarity.h's
// RESIDUAL), and the index keeps no parameter or result types. Each parameter and result type is written in one canonical
// spelling every file shares — a named type as its package's import path (the go.mod's, else its directory) and its name, so
// `ctx context.Context` and `c ctxpkg.Context` agree, as do `PredicateFunc` and `contracts.PredicateFunc`; a predeclared
// one by its name (`byte` is `uint8`); parameter names dropped — so two signatures match when their entries do.
// A type parameter (`Getter[T any]`'s T, `func ( b *Box[T] )`'s T) matches any entry: a generic interface compares arity there.
// A signature the reader cannot hold (an inline struct, an array length named by a constant, a qualifier the file imports
// twice) is UNREAD: never equal to anything.
//
// EXACT OR NO ANSWER. I's method set is CLOSED when every element of its body is read: its method specs, an embedded in-tree
// interface (by the package identity resolve.h's Go import paths give `pkg.J`, else I's own package), the predeclared `error`
// (Error() string) and `any`. A type-set term (`~int | float64`), `comparable`, an embedded interface outside the tree, one
// whose set is open or an unread spec leave it OPEN: the tier answers nothing and the call keeps the name tiers (a decline,
// as before). A type's method set is its own methods (receiver methods in its package directory) and, when no other package
// declares a type of its name (receiverevidence.h embeds are keyed by NAME), those its embedded fields promote: an in-tree
// struct's, recursively, or an embedded interface's. Missing promotion or an unread signature only drops an implementor (the
// list is a floor, like every count); neither ever adds one.

#include "docparse.h"   // detail::readWholeFile — a Go file's signatures and interface bodies are read off its bytes
#include "infra/namesplit.h"   // namesplit::isIdentChar / isIdentStart — the one ASCII identifier-byte pair
#include "infra/shellword.h"   // shellword::trimView — the one both-ends ASCII whitespace trim
#include "model.h"
#include "receiverevidence.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace rw
{

// one Go signature's parameter and result types, each in GoSigReader's canonical spelling
struct GoSig
{
    bool                     read = false;   // false: the reader could not hold it — equal to nothing
    std::vector<std::string> params;
    std::vector<std::string> results;
};

inline constexpr char kGoTypeParam = '\x01';   // a type parameter's canonical spelling, then its position byte: matches any entry
inline constexpr char kGoTypeParamIndexBase = '0';   // the position byte: '0' + the parameter's index in the declaring list
inline constexpr std::size_t kGoTypeParamMax = 64;   // a list longer than this is unread (the position byte stays printable)

// a Go identifier visible outside its package (an ASCII capital first; a non-ASCII first letter is read as unexported, which only
// ever drops a match)
inline bool goExported( std::string_view name ) noexcept
{
    return !name.empty() && std::isupper( static_cast<unsigned char>( name.front() ) ) != 0;
}

// does canonical spelling `t` hold a type parameter
inline bool goHasTypeParam( std::string_view t ) noexcept
{
    return t.find( kGoTypeParam ) != std::string_view::npos;
}
inline bool goSigHasTypeParam( const GoSig& sig ) noexcept
{
    return std::ranges::any_of( sig.params, goHasTypeParam ) || std::ranges::any_of( sig.results, goHasTypeParam );
}

// `sig` with each type parameter slot replaced by the canonical spelling of its type argument (`args[i]` for parameter i);
// unread when a slot's position has no argument. A slot an argument fills with the caller's own type parameter stays one.
inline GoSig goSubstituted( const GoSig& sig, std::span<const std::string> args )
{
    GoSig      out{ sig.read, {}, {} };
    const auto fill = [ & ]( const std::vector<std::string>& from, std::vector<std::string>& to )
    {
        for( const std::string& t : from )
        {
            std::string& s = to.emplace_back();
            for( std::size_t i = 0; i < t.size(); ++i )
            {
                const std::size_t at = i + 1 < t.size() && t[ i ] == kGoTypeParam ? std::size_t( t[ i + 1 ] - kGoTypeParamIndexBase ) : kGoTypeParamMax;
                if( t[ i ] != kGoTypeParam )
                {
                    s.push_back( t[ i ] );
                }
                else if( at < args.size() )
                {
                    s.append( args[ at ] );
                    ++i;
                }
                else
                {
                    out.read = false;
                    return;
                }
            }
        }
    };
    fill( sig.params, out.params );
    fill( sig.results, out.results );
    return out;
}

// Go's identical-signature test, a type parameter on either side matching any entry (a generic interface compares arity there)
inline bool goSigMatches( const GoSig& a, const GoSig& b ) noexcept
{
    const auto same = []( const std::vector<std::string>& x, const std::vector<std::string>& y )
    {
        return std::ranges::equal( x, y, []( std::string_view p, std::string_view q )
        {
            return p == q || p.find( kGoTypeParam ) != std::string_view::npos || q.find( kGoTypeParam ) != std::string_view::npos;
        } );
    };
    return a.read && b.read && same( a.params, b.params ) && same( a.results, b.results );
}

// What a candidate method's signature proves against a wanted one that holds no type parameter (CR #1030): No when no reading
// of the candidate's own type parameters makes the two identical (`Get() []T` is never `Get() int`), Yes when they are
// identical with none, Unsure when a binding of its parameters would make them so (`Get() T` as `Get() int`): the type's
// constraints and its other methods' bindings are not read, so a type parameter is never proof.
enum class GoProof : std::uint8_t { No, Yes, Unsure };

namespace gosig
{
// can `s` be the spelling of ONE type: nonempty, its brackets and parentheses balanced, no top-level comma or entry separator
inline bool oneTypeSpelling( std::string_view s ) noexcept
{
    int depth = 0;
    for( const char c : s )
    {
        depth += c == '(' || c == '[' ? 1 : c == ')' || c == ']' ? -1 : 0;
        if( depth < 0 || ( depth == 0 && c == ',' ) || c == '\x1c' || c == '\x1d' )
        {
            return false;
        }
    }
    return !s.empty() && depth == 0;
}
// does pattern `p` (canonical, its type parameters free or bound in `bound`) spell `w` exactly
inline bool unify( std::string_view p, std::string_view w, std::array<std::string_view, kGoTypeParamMax>& bound, std::array<bool, kGoTypeParamMax>& set )
{
    while( !p.empty() && p.front() != kGoTypeParam )
    {
        if( w.empty() || p.front() != w.front() )
        {
            return false;
        }
        p.remove_prefix( 1 );
        w.remove_prefix( 1 );
    }
    if( p.empty() )
    {
        return w.empty();
    }
    const std::size_t at = p.size() > 1 ? std::size_t( p[ 1 ] - kGoTypeParamIndexBase ) : kGoTypeParamMax;
    if( at >= kGoTypeParamMax )
    {
        return false;
    }
    p.remove_prefix( 2 );
    if( set[ at ] )
    {
        return w.starts_with( bound[ at ] ) && unify( p, w.substr( bound[ at ].size() ), bound, set );
    }
    set[ at ] = true;
    for( std::size_t n = 1; n <= w.size(); ++n )
    {
        if( bound[ at ] = w.substr( 0, n ); oneTypeSpelling( bound[ at ] ) && unify( p, w.substr( n ), bound, set ) )
        {
            return true;
        }
    }
    set[ at ] = false;
    return false;
}
// a signature's entries as one string, params and results apart
inline std::string joined( const GoSig& sig )
{
    std::string s;
    for( const std::string& t : sig.params )
    {
        s.append( t ).push_back( '\x1d' );
    }
    s.push_back( '\x1c' );
    for( const std::string& t : sig.results )
    {
        s.append( t ).push_back( '\x1d' );
    }
    return s;
}
}   // namespace gosig

inline GoProof goSigProof( const GoSig& cand, const GoSig& want )
{
    if( !cand.read || !want.read || cand.params.size() != want.params.size() || cand.results.size() != want.results.size() )
    {
        return GoProof::No;
    }
    if( goSigHasTypeParam( want ) )
    {
        return GoProof::Unsure;
    }
    if( !goSigHasTypeParam( cand ) )
    {
        return cand.params == want.params && cand.results == want.results ? GoProof::Yes : GoProof::No;
    }
    std::array<std::string_view, kGoTypeParamMax> bound{};
    std::array<bool, kGoTypeParamMax>             set{};
    return gosig::unify( gosig::joined( cand ), gosig::joined( want ), bound, set ) ? GoProof::Unsure : GoProof::No;
}

namespace gosig
{
using shellword::trimView;
using namesplit::isIdentifier;
// the end of the identifier bytes starting at `at`
inline std::size_t identEnd( std::string_view s, std::size_t at ) noexcept
{
    const std::string_view rest = s.substr( std::min( at, s.size() ) );
    return s.size() - rest.size() + std::size_t( std::ranges::find_if_not( rest, namesplit::isIdentChar ) - rest.begin() );
}
// the first non-whitespace byte at or after `at`; text.size() when none
inline std::size_t skipSpace( std::string_view text, std::size_t at ) noexcept
{
    const std::string_view rest = trimView( text.substr( std::min( at, text.size() ) ) );
    return rest.empty() ? text.size() : std::size_t( rest.data() - text.data() );
}
// the byte of the bracket closing the one at `open` (comments skipped); text.size() when unmatched
inline std::size_t matchClose( std::string_view text, std::size_t open, char o, char c ) noexcept
{
    int depth = 0;
    for( std::size_t i = open; i < text.size(); ++i )
    {
        if( text[ i ] == '/' && i + 1 < text.size() && ( text[ i + 1 ] == '/' || text[ i + 1 ] == '*' ) )
        {
            const bool        line = text[ i + 1 ] == '/';
            const std::size_t end  = text.find( line ? "\n" : "*/", i + 2 );
            i = end == std::string_view::npos ? text.size() : end + ( line ? 0 : 1 );
            continue;
        }
        depth += text[ i ] == o ? 1 : text[ i ] == c ? -1 : 0;
        if( depth == 0 )
        {
            return i;
        }
    }
    return text.size();
}
inline void blankComments( std::string& body )
{
    for( std::size_t i = 0; i + 1 < body.size(); ++i )
    {
        if( body[ i ] == '/' && ( body[ i + 1 ] == '/' || body[ i + 1 ] == '*' ) )
        {
            const bool        line = body[ i + 1 ] == '/';
            const std::size_t end  = std::min( body.find( line ? "\n" : "*/", i + 2 ), body.size() );
            const std::size_t stop = line ? end : std::min( end + 2, body.size() );
            std::replace_if( body.begin() + std::ptrdiff_t( i ), body.begin() + std::ptrdiff_t( stop ), []( char ch ) { return ch != '\n'; }, ' ' );
            i = stop == 0 ? 0 : stop - 1;
        }
    }
}
// the depth-0 comma-separated entries of a list's inside, trimmed (a trailing comma adds none)
inline std::vector<std::string_view> entries( std::string_view list )
{
    std::vector<std::string_view> out;
    int                           depth = 0;
    std::size_t                   from  = 0;
    for( std::size_t i = 0; i <= list.size(); ++i )
    {
        const char c = i < list.size() ? list[ i ] : ',';
        depth += ( c == '(' || c == '[' || c == '{' ) ? 1 : ( c == ')' || c == ']' || c == '}' ) ? -1 : 0;
        if( c == ',' && depth == 0 )
        {
            out.push_back( trimView( list.substr( from, i - from ) ) );
            from = i + 1;
        }
    }
    if( !out.empty() && out.back().empty() )
    {
        out.pop_back();
    }
    return out;
}
// the names a type-parameter list's inside declares: `K comparable, V any` and `K, V any` both declare K and V
inline void typeParamNames( std::string_view inside, std::vector<std::string_view>& out )
{
    for( std::string_view e : entries( inside ) )
    {
        const std::string_view name = e.substr( 0, identEnd( e, 0 ) );
        if( !name.empty() )
        {
            out.push_back( name );
        }
    }
}
// Go's predeclared types, the aliases (`byte`, `rune`, `interface{}`) spelled as what they alias
inline std::string_view predeclared( std::string_view t ) noexcept
{
    static constexpr std::string_view kNames[] = { "bool", "complex64", "complex128", "error", "float32", "float64", "int", "int8",
                                                   "int16", "int32", "int64", "string", "uint", "uint8", "uint16", "uint32",
                                                   "uint64", "uintptr", "any", "comparable" };
    if( t == "byte" )
    {
        return "uint8";
    }
    if( t == "rune" )
    {
        return "int32";
    }
    const auto it = std::ranges::find( kNames, t );
    return it == std::end( kNames ) ? std::string_view{} : *it;
}
inline bool typeKeyword( std::string_view w ) noexcept
{
    return w == "map" || w == "chan" || w == "func" || w == "struct" || w == "interface";
}
}   // namespace gosig

// reads the parameter and result types of one Go signature written in file `fileId` (at byte `at`, inside package directory
// `dir`), `typeParams` the type parameters in scope, into GoSig's canonical spellings
class GoSigReader
{
public:
    GoSigReader( const IngestResult& ing, const CallResultTypes& types, std::uint32_t fileId, std::uint32_t at, std::span<const std::string_view> typeParams )
        : ing_( ing ), types_( types ), fileId_( fileId ), at_( at ), typeParams_( typeParams ),
          dotImport_( !types.importPathOf( fileId, "." ).empty() )
    {
    }

    // `( params ) results` — the part of a signature after the method's name — into `params` and `results`; false: unread
    bool signature( std::string_view s, std::vector<std::string>& params, std::vector<std::string>& results ) const
    {
        s = gosig::trimView( s );
        const std::size_t close = !s.empty() && s.front() == '(' ? gosig::matchClose( s, 0, '(', ')' ) : s.size();
        if( close >= s.size() || !list( s.substr( 1, close - 1 ), params ) )
        {
            return false;
        }
        const std::string_view rest = gosig::trimView( s.substr( close + 1 ) );
        if( rest.empty() )
        {
            return true;
        }
        if( rest.front() == '(' && gosig::matchClose( rest, 0, '(', ')' ) + 1 == rest.size() )
        {
            return list( rest.substr( 1, rest.size() - 2 ), results );
        }
        std::string one;
        const bool  ok = type( rest, one );
        results.push_back( std::move( one ) );
        return ok;
    }

    // one written type (`int`, `pkg.T`, `[]T`) into its canonical spelling; false: unread
    bool typeOf( std::string_view s, std::string& out ) const
    {
        return type( s, out );
    }

private:
    // a parameter (or result) list's inside: every entry named (`a, b int`, the bare names sharing the next type) or none
    bool list( std::string_view inside, std::vector<std::string>& out ) const
    {
        const std::vector<std::string_view> es    = gosig::entries( inside );
        const bool                          named = std::ranges::any_of( es, [ & ]( std::string_view e ) { return !nameOf( e ).empty(); } );
        std::size_t                         pending = 0;   // bare names waiting for the type that follows them
        for( std::string_view e : es )
        {
            const std::string_view name = named ? nameOf( e ) : std::string_view{};
            if( named && name.empty() )
            {
                if( !gosig::isIdentifier( e ) )
                {
                    return false;
                }
                ++pending;
                continue;
            }
            std::string t;
            if( !type( named ? e.substr( name.size() ) : e, t ) )
            {
                return false;
            }
            out.insert( out.end(), pending + 1, t );
            pending = 0;
        }
        return pending == 0;
    }
    // the name of an entry written `name Type` (gofmt puts a space between them); empty for a bare type or a bare name
    static std::string_view nameOf( std::string_view e ) noexcept
    {
        const std::size_t      w    = gosig::identEnd( e, 0 );
        const std::string_view word = e.substr( 0, w );
        if( w == 0 || w == e.size() || gosig::typeKeyword( word ) || std::isspace( static_cast<unsigned char>( e[ w ] ) ) == 0 )
        {
            return {};
        }
        const std::size_t rest = gosig::skipSpace( e, w );
        return rest < e.size() && ( e[ rest ] != '.' || e.substr( rest ).starts_with( "..." ) ) ? word : std::string_view{};   // `xs ...T` is named
    }

    // one type, written into `out` in its canonical spelling
    bool type( std::string_view s, std::string& out ) const
    {
        s = gosig::trimView( s );
        if( s.empty() )
        {
            return false;
        }
        if( s.front() == '*' || s.starts_with( "<-" ) || s.starts_with( "..." ) )
        {
            const std::size_t n = s.front() == '*' ? 1 : s.front() == '<' ? 2 : 3;
            out.append( s.substr( 0, n ) );
            return type( s.substr( n ), out );
        }
        if( s.front() == '[' )
        {
            return arrayOrSlice( s, out );
        }
        if( s.front() == '(' )
        {
            const std::size_t close = gosig::matchClose( s, 0, '(', ')' );
            return close + 1 == s.size() && type( s.substr( 1, close - 1 ), out );
        }
        const std::size_t      w    = gosig::identEnd( s, 0 );
        const std::string_view word = s.substr( 0, w );
        if( word == "map" )
        {
            return mapType( s.substr( w ), out );
        }
        if( word == "chan" )
        {
            const std::string_view rest = gosig::trimView( s.substr( w ) );
            const bool             send = rest.starts_with( "<-" );
            out.append( send ? "chan<- " : "chan " );
            return type( send ? rest.substr( 2 ) : rest, out );
        }
        if( word == "func" )
        {
            return funcType( s.substr( w ), out );
        }
        if( word == "interface" || word == "struct" )
        {
            const std::string_view rest = gosig::trimView( s.substr( w ) );
            const bool             empty = rest.size() >= 2 && rest.front() == '{' && rest.back() == '}' && gosig::trimView( rest.substr( 1, rest.size() - 2 ) ).empty();
            out.append( word == "interface" ? "any" : "struct{}" );
            return empty;   // an inline interface or struct with members: unread
        }
        return named( s, w, out );
    }
    bool arrayOrSlice( std::string_view s, std::string& out ) const
    {
        const std::size_t      close = gosig::matchClose( s, 0, '[', ']' );
        const std::string_view len   = close < s.size() ? gosig::trimView( s.substr( 1, close - 1 ) ) : std::string_view{ "?" };
        if( !std::ranges::all_of( len, []( char c ) { return std::isdigit( static_cast<unsigned char>( c ) ) != 0; } ) )
        {
            return false;   // a length named by a constant (or `...`): the same spelling may be two lengths
        }
        out.push_back( '[' );
        out.append( len ).push_back( ']' );
        return type( s.substr( close + 1 ), out );
    }
    bool mapType( std::string_view s, std::string& out ) const
    {
        s = gosig::trimView( s );
        const std::size_t close = !s.empty() && s.front() == '[' ? gosig::matchClose( s, 0, '[', ']' ) : s.size();
        if( close >= s.size() )
        {
            return false;
        }
        out.append( "map[" );
        if( !type( s.substr( 1, close - 1 ), out ) )
        {
            return false;
        }
        out.push_back( ']' );
        return type( s.substr( close + 1 ), out );
    }
    bool funcType( std::string_view s, std::string& out ) const
    {
        std::vector<std::string> params, results;
        if( !signature( s, params, results ) )
        {
            return false;
        }
        const auto join = [ & ]( const std::vector<std::string>& xs )
        {
            out.push_back( '(' );
            for( std::size_t i = 0; i < xs.size(); ++i )
            {
                out.append( i == 0 ? "" : "," ).append( xs[ i ] );
            }
            out.push_back( ')' );
        };
        out.append( "func" );
        join( params );
        join( results );
        return true;
    }
    // `T`, `pkg.T`, either with type arguments `[A, B]`; `w` ends the first identifier
    bool named( std::string_view s, std::size_t w, std::string& out ) const
    {
        if( w == 0 )
        {
            return false;
        }
        std::size_t p = w;
        if( p < s.size() && s[ p ] == '.' )
        {
            p = gosig::identEnd( s, p + 1 );
            if( p == w + 1 )
            {
                return false;
            }
        }
        if( !name( s.substr( 0, w ), s.substr( 0, p ), out ) )
        {
            return false;
        }
        if( p < s.size() && s[ p ] == '[' )
        {
            const std::size_t close = gosig::matchClose( s, p, '[', ']' );
            if( close >= s.size() )
            {
                return false;
            }
            const char* sep = "[";
            for( std::string_view arg : gosig::entries( s.substr( p + 1, close - p - 1 ) ) )
            {
                out.append( sep );
                sep = ",";
                if( !type( arg, out ) )
                {
                    return false;
                }
            }
            out.append( *sep == '[' ? "[]" : "]" );
            p = close + 1;
        }
        return gosig::trimView( s.substr( p ) ).empty();
    }
    // a type name `first` (bare) or `whole` (`pkg.T`): `package.T` (an in-tree class by its own file's package, an outside one
    // by the import path, a bare one the index holds no class for by this file's package), a predeclared one by its name, a type
    // parameter as kGoTypeParam
    bool name( std::string_view first, std::string_view whole, std::string& out ) const
    {
        const bool             qualified = whole.size() > first.size();
        const std::string_view cls       = qualified ? whole.substr( first.size() + 1 ) : whole;
        if( const auto tp = std::ranges::find( typeParams_, cls ); !qualified && tp != typeParams_.end() )
        {
            const std::size_t index = std::size_t( tp - typeParams_.begin() );
            out.push_back( kGoTypeParam );
            out.push_back( char( kGoTypeParamIndexBase + char( std::min( index, kGoTypeParamMax ) ) ) );
            return index < kGoTypeParamMax;
        }
        if( const NodeId c = types_.goResultClass( fileId_, at_, qualified ? whole : std::string_view{}, cls ); c != kNoNode )
        {
            packageOf( ing_.symbols[ c ].fileId, out );
            out.push_back( '.' );
            out.append( cls );
            return true;
        }
        if( qualified )
        {
            const std::string_view path = types_.importPathOf( fileId_, first );
            out.append( path ).push_back( '.' );
            out.append( cls );
            return !path.empty();   // a qualifier the file does not import once: unread
        }
        if( const std::string_view p = gosig::predeclared( cls ); !p.empty() )
        {
            out.append( p );
            return true;
        }
        packageOf( fileId_, out );   // a type of this package the index holds no class for (`type PredicateFunc func(…) bool`)
        out.push_back( '.' );
        out.append( cls );
        return !dotImport_;   // a dot-import could supply the bare name from another package
    }
    // file `f`'s package, spelled as the import path its go.mod gives it (what `pkg.T` names from another package), else its
    // directory: one package, one spelling, whichever file writes the type
    void packageOf( std::uint32_t f, std::string& out ) const
    {
        const std::string_view path = types_.goPackages != nullptr ? GoPackagePaths::pathIn( types_.goPackages->nearest, f ) : std::string_view{};
        if( path.empty() )
        {
            out.push_back( '@' );
            out.append( types_.dirOf( f ) );
            return;
        }
        out.append( path );
    }

    const IngestResult&               ing_;
    const CallResultTypes&            types_;
    std::uint32_t                     fileId_;
    std::uint32_t                     at_;
    std::span<const std::string_view> typeParams_;
    bool                              dotImport_;
};

class GoMethodSets
{
public:
    GoMethodSets( const IngestResult& ing, const ReceiverEvidence& recvEv ) : ing_( ing ), recvEv_( recvEv ) {}

    struct Member
    {
        std::string_view name;
        GoSig            sig;
        NodeId           decl = kNoNode;   // kNoNode: the predeclared `error`'s Error(), with no declaration in the tree
    };
    struct MethodSet
    {
        bool                closed = false;
        std::vector<Member> members;   // one per name, in element order
    };

    // the method set of Go interface `iface`; open for anything else
    const MethodSet& setOf( NodeId iface ) const
    {
        if( const auto hit = sets_.find( iface ); hit != sets_.end() )
        {
            return hit->second;
        }
        sets_.emplace( iface, MethodSet{} );   // open while it is built: an embedding cycle reads it open
        MethodSet  built = buildSet( iface );
        MethodSet& kept  = sets_[ iface ];
        kept             = std::move( built );
        return kept;
    }

    // `callee` called on a receiver typed `type`: the declarations of `callee` in the interface's set, then the bodies of `callee`
    // of every in-tree type implementing it, into `out`. `type` is the interface, or a Go type that holds no `callee` of its own
    // and promotes it from exactly one embedded interface (a struct embedding `fwksched.Scorer`). false: no closed set answers.
    // A member whose signature holds the interface's type parameter is compared after substituting the type arguments the
    // receiver's declaration writes (`g Getter[int]`, a parameter of the calling function: receiverTypeArgs); with none to read, or a
    // slot still a type parameter after it (`g Getter[T]` in a generic caller), no closed set answers: a type parameter is never
    // proof of a match (CR #1023: `StringBox.Get() string` was proven for a `Getter[int]` call).
    bool dispatch( NodeId type, std::string_view callee, const Reference& call, std::vector<NodeId>& out ) const
    {
        const Symbol& t     = ing_.symbols[ type ];
        const NodeId  iface = t.kind == SymKind::Interface ? type : promotingInterface( t.name, recvEv_.types.dirOf( t.fileId ), callee );
        if( iface == kNoNode )
        {
            return false;
        }
        const MethodSet set = setOf( iface );   // a copy: the implements walk below may add sets, and the table moves its entries
        const auto      m   = std::ranges::find( set.members, callee, &Member::name );
        if( !set.closed || m == set.members.end() || std::ranges::count( set.members, callee, &Member::name ) > 1 )
        {
            return false;   // two packages' unexported namesakes: which one the call names is its package's, not read here
        }
        std::string argsKey;   // the type arguments the set was instantiated with, for implements' memo; empty when none
        MethodSet   inst = set;
        if( !instantiate( inst, iface == type ? &call : nullptr, ing_.symbols[ iface ].name, argsKey ) )
        {
            return false;
        }
        const Member& want = inst.members[ std::size_t( m - set.members.begin() ) ];
        if( want.decl != kNoNode )
        {
            out.push_back( want.decl );
        }
        return implementorBodies( inst, iface, argsKey, want, out );
    }

private:
    static constexpr std::size_t kPromoteDepth = 4;   // embedded levels a promotion walk reads

    // the bodies named `want` of every in-tree type implementing `inst` (interface `iface`, instantiated with `argsKey`), into
    // `out`. false: a generic type whose own type parameters may make it an implementor, so no closed set answers (CR #1030).
    bool implementorBodies( const MethodSet& inst, NodeId iface, const std::string& argsKey, const Member& want, std::vector<NodeId>& out ) const
    {
        for( NodeId b : bodiedNamed( want.name ) )   // an unexported `b` of another package is another method (ue.T.seal is no ud.seal)
        {
            const Symbol& s = ing_.symbols[ b ];
            if( !namesMember( recvEv_.types.dirOf( s.fileId ), want ) )
            {
                continue;
            }
            const GoProof own = goSigProof( sigOf( b ), want.sig );
            const GoProof all = own == GoProof::No ? GoProof::No : implements( inst, iface, argsKey, recvEv_.ownerClass[ b ], recvEv_.types.dirOf( s.fileId ) );
            if( all == GoProof::Unsure || ( all == GoProof::Yes && own == GoProof::Unsure ) )
            {
                return false;
            }
            if( all == GoProof::Yes )
            {
                out.push_back( b );
            }
        }
        return true;
    }

    // ---- a receiver's type arguments ---------------------------------------------------------------------------------
    // `set` (interface `iface`'s) with its type parameters replaced by the arguments `call`'s receiver is declared with, and those
    // arguments into `argsKey`; a set with none is left as it is. false: a member holds a type parameter and no argument for it
    // could be read (`call` null: the receiver promotes the interface, and an embedded field's arguments are not read), or a slot
    // is still a type parameter after the substitution.
    bool instantiate( MethodSet& set, const Reference* call, std::string_view iface, std::string& argsKey ) const
    {
        if( std::ranges::none_of( set.members, [ ]( const Member& k ) { return goSigHasTypeParam( k.sig ); } ) )
        {
            return true;
        }
        const std::optional<std::vector<std::string>> args = call != nullptr ? receiverTypeArgs( *call, iface ) : std::nullopt;
        if( !args )
        {
            return false;
        }
        for( Member& k : set.members )
        {
            k.sig = goSubstituted( k.sig, *args );
            if( !k.sig.read || goSigHasTypeParam( k.sig ) )
            {
                return false;
            }
        }
        for( const std::string& a : *args )
        {
            argsKey.append( a ).push_back( '\x1e' );
        }
        return true;
    }
    // The type arguments `call`'s receiver root is declared with, in canonical spellings: the root must be a parameter of the
    // calling Go function written `name Iface[A, B]` (`iface` the interface's name). nullopt for anything else (a local, a
    // field path, a pointer, a bare or differently named type): the caller declines.
    // The parameter's arguments are read once per ( caller, root, interface ) and kept with the body offsets that declare the
    // root again (CR #1030: every call re-read the whole file); a call after such a declaration may name the inner binding
    // (`{ var g Getter[string] = …; g.Get() }` inside `func Use( g Getter[int] )`), so it declines.
    std::optional<std::vector<std::string>> receiverTypeArgs( const Reference& call, std::string_view iface ) const
    {
        const ReceiverEvidence::Chain ch = ReceiverEvidence::chainOf( call );
        if( !ch.valid || !ch.path.empty() || !ch.ctor.empty() || ch.root.empty() || call.fromSymbol >= ing_.symbols.size() )
        {
            return std::nullopt;
        }
        key_.assign( std::to_string( call.fromSymbol ) ).push_back( '\x1f' );
        key_.append( ch.root ).push_back( '\x1f' );
        key_.append( iface );
        auto [ it, fresh ] = argsMemo_.try_emplace( key_ );
        if( fresh )
        {
            it->second = parameterTypeArgs( ing_.symbols[ call.fromSymbol ], ch.root, iface );
        }
        const ParamArgs& got = it->second;
        if( !got.args || ( !got.redeclared.empty() && got.redeclared.front() < call.startByte ) )
        {
            return std::nullopt;
        }
        return got.args;
    }
    struct ParamArgs
    {
        std::optional<std::vector<std::string>> args;
        std::vector<std::uint32_t>              redeclared;   // ascending file offsets in the body where the root is declared again
    };
    // `root`'s type arguments as parameter `root Iface[A, B]` of Go function `fn` writes them, and where its body declares the name again
    ParamArgs parameterTypeArgs( const Symbol& fn, std::string_view root, std::string_view iface ) const
    {
        ParamArgs out;
        const std::optional<std::string> text = fn.lang == Lang::Go ? docparse::detail::readWholeFile( diskPath( ing_, fn.fileId ) ) : std::nullopt;
        const std::size_t end = text ? std::min<std::size_t>( fn.endByte > fn.sigEndByte ? fn.sigEndByte : fn.endByte, text->size() ) : 0;
        if( !text || fn.sigStartByte >= end )
        {
            return out;
        }
        const std::size_t bodyEnd = std::min<std::size_t>( fn.endByte, text->size() );
        out.redeclared = redeclarations( std::string_view( *text ).substr( end, bodyEnd > end ? bodyEnd - end : 0 ), root, std::uint32_t( end ) );
        out.args = writtenTypeArgs( fn, *text, end, root, iface );
        return out;
    }
    // The offsets (`base` + position in `body`) where `body` may declare `root` again: `root :=` and `a, root, b :=`, after `var` /
    // `const`, and `root Type` / `root, b Type` (a function literal's parameter, a `var ( … )` line). A string or comment holding
    // such a spelling only adds an offset, which only declines.
    static std::vector<std::uint32_t> redeclarations( std::string_view body, std::string_view root, std::uint32_t base )
    {
        std::vector<std::uint32_t> out;
        const auto blank = [ & ]( std::size_t at ) { while( at < body.size() && ( body[ at ] == ' ' || body[ at ] == '\t' ) ) { ++at; } return at; };
        for( std::size_t at = body.find( root ); at != std::string_view::npos; at = body.find( root, at + 1 ) )
        {
            const std::size_t after = at + root.size();
            if( ( at > 0 && namesplit::isIdentChar( body[ at - 1 ] ) ) || ( after < body.size() && namesplit::isIdentChar( body[ after ] ) ) )
            {
                continue;
            }
            std::size_t before = at;
            while( before > 0 && ( body[ before - 1 ] == ' ' || body[ before - 1 ] == '\t' ) )
            {
                --before;
            }
            const std::size_t word = before - std::min<std::size_t>( before, 5 );
            const bool keyword = ( before >= 3 && body.substr( before - 3, 3 ) == "var" && ( before == 3 || !namesplit::isIdentChar( body[ before - 4 ] ) ) )
                              || ( before >= 5 && body.substr( word, 5 ) == "const" && ( word == 0 || !namesplit::isIdentChar( body[ word - 1 ] ) ) );
            std::size_t p = blank( after );
            while( p < body.size() && body[ p ] == ',' )   // `root, b, c` then what follows the list
            {
                p = blank( p + 1 );
                const std::size_t e = gosig::identEnd( body, p );
                p = e == p ? body.size() : blank( e );
            }
            const bool typed = p > after && p < body.size() && body[ p - 1 ] != ',' && body[ p ] != '\n'
                            && ( namesplit::isIdentStart( body[ p ] ) || body[ p ] == '[' || body.substr( p ).starts_with( "..." )
                                 || ( body[ p ] == '*' && p + 1 < body.size() && body[ p + 1 ] != ' ' ) || body.substr( p ).starts_with( "<-chan" ) );
            if( keyword || body.substr( std::min( p, body.size() ) ).starts_with( ":=" ) || typed )
            {
                out.push_back( base + std::uint32_t( at ) );
            }
        }
        return out;
    }
    // the type arguments of `root`'s written parameter type, when it is `Iface[A, B]` (`end`: the signature's end in `text`)
    std::optional<std::vector<std::string>> writtenTypeArgs( const Symbol& fn, const std::string& text, std::size_t end, std::string_view root, std::string_view iface ) const
    {
        std::string sig( text.substr( fn.sigStartByte, end - fn.sigStartByte ) );
        gosig::blankComments( sig );
        std::vector<std::string_view> typeParams;   // the caller's own: an argument naming one stays a type parameter
        const std::optional<std::string_view> params = paramListOf( sig, fn.name, typeParams );
        const std::optional<std::string_view> written = params ? paramTypeOf( *params, root ) : std::nullopt;
        const std::size_t open = written ? written->find( '[' ) : std::string_view::npos;
        if( open == std::string_view::npos || gosig::matchClose( *written, open, '[', ']' ) + 1 != written->size() )
        {
            return std::nullopt;
        }
        const std::string_view named = written->substr( 0, open );
        if( namesplit::afterLast( named, "." ) != iface )   // no dot: the whole name
        {
            return std::nullopt;
        }
        const GoSigReader        reader( ing_, recvEv_.types, fn.fileId, fn.sigStartByte, typeParams );
        std::vector<std::string> args;
        for( std::string_view arg : gosig::entries( written->substr( open + 1, written->size() - open - 2 ) ) )
        {
            if( !reader.typeOf( arg, args.emplace_back() ) )
            {
                return std::nullopt;
            }
        }
        return args;
    }
    // `func [( recv )] name [TypeParams] ( params ) …`: the inside of the parameter list, with the receiver's and the function's own
    // type parameters into `typeParams`; nullopt when the shape is not that
    static std::optional<std::string_view> paramListOf( std::string_view sig, std::string_view name, std::vector<std::string_view>& typeParams )
    {
        if( !sig.starts_with( "func" ) || ( sig.size() > 4 && namesplit::isIdentChar( sig[ 4 ] ) ) )
        {
            return std::nullopt;
        }
        std::size_t p = gosig::skipSpace( sig, 4 );
        if( p < sig.size() && sig[ p ] == '(' )
        {
            const std::size_t close = gosig::matchClose( sig, p, '(', ')' );
            receiverTypeParams( sig.substr( p, close - p ), typeParams );
            p = gosig::skipSpace( sig, close + 1 );
        }
        if( sig.substr( p, name.size() ) != name )
        {
            return std::nullopt;
        }
        p = gosig::skipSpace( sig, p + name.size() );
        if( p < sig.size() && sig[ p ] == '[' )
        {
            const std::size_t close = gosig::matchClose( sig, p, '[', ']' );
            gosig::typeParamNames( sig.substr( p + 1, close - std::min( close, p + 1 ) ), typeParams );
            p = gosig::skipSpace( sig, close + 1 );
        }
        if( p >= sig.size() || sig[ p ] != '(' )
        {
            return std::nullopt;
        }
        const std::size_t close = gosig::matchClose( sig, p, '(', ')' );
        return close < sig.size() ? std::optional<std::string_view>( sig.substr( p + 1, close - p - 1 ) ) : std::nullopt;
    }
    // the written type of parameter `root` in a parameter list's inside (`a, g Getter[int]`: bare names share the next type)
    static std::optional<std::string_view> paramTypeOf( std::string_view params, std::string_view root )
    {
        bool waiting = false;   // `root` was a bare name: the next written type is its
        for( std::string_view e : gosig::entries( params ) )
        {
            const std::size_t      w    = gosig::identEnd( e, 0 );
            const std::string_view rest = gosig::trimView( e.substr( w ) );
            if( rest.empty() )
            {
                waiting = waiting || e == root;
                continue;
            }
            if( waiting || e.substr( 0, w ) == root )
            {
                return rest;
            }
        }
        return std::nullopt;
    }

    // ---- an interface's set ------------------------------------------------------------------------------------------
    MethodSet buildSet( NodeId iface ) const
    {
        MethodSet     set;
        const Symbol& t = ing_.symbols[ iface ];
        if( t.lang != Lang::Go || t.kind != SymKind::Interface )
        {
            return set;
        }
        const std::optional<std::string> text = docparse::detail::readWholeFile( diskPath( ing_, t.fileId ) );
        const InterfaceBody              at   = text ? interfaceBody( *text, t ) : InterfaceBody{};
        if( at.close <= at.open )
        {
            return set;
        }
        std::vector<std::string_view> typeParams;
        gosig::typeParamNames( std::string_view( *text ).substr( at.paramsOpen, at.paramsClose - at.paramsOpen ), typeParams );
        std::string body = text->substr( at.open, at.close - at.open );   // the elements, blanked as they are read
        bool        read = true;                                          // every method spec's signature was read
        for( NodeId m : membersIn( t.fileId ) )
        {
            const Symbol& s = ing_.symbols[ m ];
            if( s.sigStartByte >= at.open && s.endByte <= at.close && recvEv_.ownerClass[ m ] == t.name )
            {
                GoSig sig = goSig( *text, s, typeParams );
                read      = read && sig.read;
                addMember( set, Member{ s.name, std::move( sig ), m } );
                std::fill( body.begin() + std::ptrdiff_t( s.sigStartByte - at.open ), body.begin() + std::ptrdiff_t( s.endByte - at.open ), ' ' );
            }
        }
        gosig::blankComments( body );
        set.closed = read;
        std::size_t from = 0;
        while( set.closed && from < body.size() )
        {
            const std::size_t      end  = std::min( body.find_first_of( "\n;", from ), body.size() );
            const std::string_view elem = gosig::trimView( std::string_view( body ).substr( from, end - from ) );
            set.closed = elem.empty() || embed( set, elem, t.fileId, std::uint32_t( at.open + std::size_t( elem.data() - body.data() ) ) );
            from = end + 1;
        }
        return set;
    }

    // one embedded element `elem` (at byte `at` of file `fileId`) into `set`; false when it leaves the set open
    // `any` and `error` are the predeclared ones only when no in-tree type of that name is in scope: a package may declare its
    // own (`type any interface{ Name() string }`), and the written name is resolved first (CR #1023)
    bool embed( MethodSet& set, std::string_view elem, std::uint32_t fileId, std::uint32_t at ) const
    {
        const bool predeclaredName = elem == "any" || elem == "error";
        if( predeclaredName && recvEv_.types.goResultClass( fileId, at, {}, elem ) == kNoNode )
        {
            if( elem == "error" )
            {
                addMember( set, Member{ "Error", GoSig{ true, {}, { "string" } }, kNoNode } );
            }
            return true;
        }
        const std::size_t      dot  = elem.find( '.' );
        const std::string_view name = dot == std::string_view::npos ? elem : elem.substr( dot + 1 );
        if( !gosig::isIdentifier( name ) || ( dot != std::string_view::npos && !gosig::isIdentifier( elem.substr( 0, dot ) ) ) )
        {
            return false;   // a type-set term, a generic instantiation, anything not a plain (qualified) type name
        }
        const NodeId j = recvEv_.types.goResultClass( fileId, at, dot == std::string_view::npos ? std::string_view{} : elem, name );
        if( j == kNoNode || ing_.symbols[ j ].kind != SymKind::Interface )
        {
            return false;   // outside the tree, `comparable`, or no interface
        }
        const MethodSet& inner = setOf( j );
        for( const Member& m : inner.members )
        {
            addMember( set, m );
        }
        return inner.closed;
    }

    // one member per method name, an unexported name's package being part of it (namesMember): `ua.J` and `ub.K` embedded in one
    // interface each bring their own `seal()`, two methods that both stay in the set (CR #1023)
    void addMember( MethodSet& set, Member m ) const
    {
        const std::string_view home = m.decl == kNoNode ? std::string_view{} : recvEv_.types.dirOf( ing_.symbols[ m.decl ].fileId );
        if( std::ranges::none_of( set.members, [ & ]( const Member& k ) { return k.name == m.name && ( m.decl == kNoNode || namesMember( home, k ) ); } ) )
        {
            set.members.push_back( std::move( m ) );
        }
    }

    // ---- a type's set ------------------------------------------------------------------------------------------------
    // does the type named `type` in package directory `dir` hold every member of `set` (interface `iface`'s)
    GoProof implements( const MethodSet& set, NodeId iface, std::string_view argsKey, std::string_view type, std::string_view dir ) const
    {
        if( type.empty() )
        {
            return GoProof::No;
        }
        key_.assign( std::to_string( iface ) ).push_back( '\x1f' );   // the id ends here: no type argument can extend it (CR #1030)
        key_.append( argsKey ).push_back( '\x1f' );
        key_.append( type ).push_back( '\x1f' );
        key_.append( dir );
        if( const auto hit = implMemo_.find( key_ ); hit != implMemo_.end() )
        {
            return GoProof( hit->second );
        }
        std::string memoKey = key_;
        GoProof     all     = GoProof::Yes;   // No at the first member it lacks; Unsure when one is held only through a type parameter
        for( const Member& m : set.members )
        {
            const GoProof one = holds( type, dir, m );
            all = one == GoProof::Yes ? all : one;
            if( all == GoProof::No )
            {
                break;
            }
        }
        implMemo_.emplace( std::move( memoKey ), char( all ) );
        return all;
    }

    // An UNEXPORTED method name is qualified by its package (the Go spec's "identical" names): `m` is held only by a method
    // declared in the package directory of m's own declaration, so another package's `seal()` never satisfies it (CR #1023). A
    // promotion carries that: gRPC's `mustEmbedUnimplementedFooServer` comes from the pb package's own Unimplemented struct.
    bool namesMember( std::string_view providerDir, const Member& m ) const
    {
        return goExported( m.name ) || m.decl == kNoNode || recvEv_.types.dirOf( ing_.symbols[ m.decl ].fileId ) == providerDir;
    }

    // one provider at a depth: a named Go type in its package directory, or an embedded interface (its set, flattened)
    struct Provider
    {
        std::string_view type;
        std::string      dir;
        NodeId           iface = kNoNode;
    };
    // Does the type named `type` in `dir` hold method `m` (name and signature)? Go's selector rule, read as a walk over embedding
    // depths (CR #1023): depth 0 is the type's own methods, depth d+1 what the depth-d types embed. At each depth the PROVIDERS of
    // m's NAME are counted whatever their signature: none, go one deeper; exactly one, its signature decides (a direct method of
    // the same name with another signature shadows every promoted one); more than one, the selector is ambiguous and nothing is
    // promoted. Past kPromoteDepth levels the answer is no (a floor: it only drops an implementor).
    GoProof holds( std::string_view type, std::string_view dir, const Member& m ) const
    {
        std::vector<Provider> level{ Provider{ type, std::string( dir ), kNoNode } };
        std::vector<Provider> next;
        for( std::size_t depth = 0; !level.empty(); ++depth )
        {
            if( const std::optional<GoProof> verdict = levelVerdict( level, m ) )
            {
                return *verdict;
            }
            if( depth == kPromoteDepth )
            {
                break;   // the last level read: its embeds are never asked (CR #1030: that frontier was built and dropped)
            }
            next.clear();
            for( const Provider& p : level )
            {
                appendEmbedded( p, next );
            }
            keepTwoOfEach( next );
            level.swap( next );
        }
        return GoProof::No;
    }
    // one level's providers with each distinct one kept at most twice: a provider reached by two paths makes its name ambiguous at
    // that depth whatever the count past two, so the level stays as long as its distinct providers, not their paths (CR #1030:
    // four layers of 24 types each embedding the next built 24^4 providers)
    static void keepTwoOfEach( std::vector<Provider>& level )
    {
        std::ranges::stable_sort( level, []( const Provider& a, const Provider& b )
        {
            return std::tie( a.iface, a.type, a.dir ) < std::tie( b.iface, b.type, b.dir );
        } );
        std::size_t kept = 0;
        for( std::size_t i = 0; i < level.size(); ++i )
        {
            const bool third = kept >= 2 && sameProvider( level[ kept - 1 ], level[ i ] ) && sameProvider( level[ kept - 2 ], level[ i ] );
            if( !third && kept++ != i )
            {
                level[ kept - 1 ] = std::move( level[ i ] );   // never onto itself: a self-moved string may come back empty
            }
        }
        level.resize( kept );
    }
    static bool sameProvider( const Provider& a, const Provider& b ) noexcept
    {
        return a.iface == b.iface && a.type == b.type && a.dir == b.dir;
    }

    // one depth's verdict on `m`: nullopt when no provider at this depth has m's name; else true only for exactly one provider
    // whose signature matches (two or more: an ambiguous selector)
    std::optional<GoProof> levelVerdict( const std::vector<Provider>& level, const Member& m ) const
    {
        std::size_t providers = 0;
        GoProof     verdict   = GoProof::No;
        for( const Provider& p : level )
        {
            if( const std::optional<GoProof> v = p.iface != kNoNode ? interfaceProvides( p.iface, m ) : typeProvides( p.type, p.dir, m ) )
            {
                ++providers;
                verdict = *v;
            }
        }
        return providers == 0 ? std::nullopt : std::optional<GoProof>( providers == 1 ? verdict : GoProof::No );
    }

    // what provider `p` embeds, one provider per embedded field (an interface embeds nothing further: its set is flat)
    void appendEmbedded( const Provider& p, std::vector<Provider>& out ) const
    {
        if( p.iface != kNoNode )
        {
            return;
        }
        for( NodeId base : embeddedOf( p.type ) )
        {
            const Symbol& b = ing_.symbols[ base ];
            out.push_back( b.kind == SymKind::Interface ? Provider{ {}, {}, base } : Provider{ b.name, std::string( recvEv_.types.dirOf( b.fileId ) ), kNoNode } );
        }
    }
    // nullopt: the type named `type` in `dir` declares no method of m's name (another package's unexported namesake is another
    // name: namesMember); else whether one of its methods of that name has m's signature
    std::optional<GoProof> typeProvides( std::string_view type, std::string_view dir, const Member& m ) const
    {
        if( !namesMember( dir, m ) )
        {
            return std::nullopt;
        }
        recvEv_.found.clear();
        recvEv_.collectMethods( type, m.name, kNoNode );
        const auto mine = [ & ]( NodeId c )
        {
            const Symbol& s = ing_.symbols[ c ];
            return s.lang == Lang::Go && s.endByte > s.sigEndByte && recvEv_.types.dirOf( s.fileId ) == dir;
        };
        if( std::ranges::none_of( recvEv_.found, mine ) )
        {
            return std::nullopt;
        }
        GoProof best = GoProof::No;   // Yes from any one of them, else Unsure from any one (sigOf never reads this scratch)
        for( const NodeId c : recvEv_.found )
        {
            const GoProof one = mine( c ) ? goSigProof( sigOf( c ), m.sig ) : GoProof::No;
            best = one == GoProof::Yes || best == GoProof::No ? one : best;
        }
        return best;
    }
    // nullopt: embedded interface `iface`'s set holds no member of m's name (an unexported one only as the same declaration); an
    // open set may hold anything, so it is a provider that proves nothing. A member still holding its own type parameter (a struct
    // embedding `Getter[string]` is read by name, without its arguments) proves nothing either.
    std::optional<GoProof> interfaceProvides( NodeId iface, const Member& m ) const
    {
        const MethodSet& set = setOf( iface );
        if( !set.closed )
        {
            return GoProof::No;
        }
        const auto k = std::ranges::find_if( set.members, [ & ]( const Member& x )
        {
            return x.name == m.name && namesMember( x.decl == kNoNode ? std::string_view{} : recvEv_.types.dirOf( ing_.symbols[ x.decl ].fileId ), m );
        } );
        if( k == set.members.end() )
        {
            return std::nullopt;
        }
        return !goSigHasTypeParam( k->sig ) && goSigMatches( k->sig, m.sig ) ? GoProof::Yes : GoProof::No;
    }

    // the one class each embedded field of the type named `type` names; none when another package declares a type of
    // that name (the embeds table merges every namesake's fields) or a field names no one class
    std::vector<NodeId> embeddedOf( std::string_view type ) const
    {
        std::vector<NodeId> out;
        if( !recvEv_.types.goTypeNameIsOnePackage( type, kNoNode ) )
        {
            return out;
        }
        std::vector<std::string_view> bases;
        recvEv_.forEachBase( type, [ & ]( std::string_view base ) { bases.push_back( base ); } );
        for( std::string_view base : bases )
        {
            NodeId one = kNoNode;
            if( const std::vector<NodeId>* homes = recvEv_.baseHomes( type, base ); homes != nullptr )
            {
                one = homes->size() == 1 ? homes->front() : kNoNode;
            }
            else if( recvEv_.types.classesNamed( base, CallResultFamily::Go, []( NodeId ) { return true; }, one ) != 1 )
            {
                one = kNoNode;
            }
            if( one != kNoNode && ing_.symbols[ one ].lang == Lang::Go )
            {
                out.push_back( one );
            }
        }
        return out;
    }

    // the one embedded interface that promotes `callee` to the type named `type` in `dir`, which holds no `callee` of its own:
    // kNoNode when the type has its own, when two embedded fields could, or when a struct's promotes it
    NodeId promotingInterface( std::string_view type, std::string_view dir, std::string_view callee ) const
    {
        recvEv_.found.clear();
        recvEv_.collectMethods( type, callee, kNoNode );
        if( std::ranges::any_of( recvEv_.found, [ & ]( NodeId c ) { return recvEv_.types.dirOf( ing_.symbols[ c ].fileId ) == dir; } ) )
        {
            return kNoNode;
        }
        NodeId      only      = kNoNode;
        std::size_t providers = 0;
        for( const NodeId base : embeddedOf( type ) )
        {
            const Symbol& b = ing_.symbols[ base ];
            if( b.kind == SymKind::Interface && std::ranges::contains( setOf( base ).members, callee, &Member::name ) )
            {
                only = base;
                ++providers;
            }
            else if( b.kind != SymKind::Interface )
            {
                recvEv_.found.clear();
                recvEv_.collectMethods( b.name, callee, kNoNode );
                providers += recvEv_.found.empty() ? 0u : 2u;   // a struct's own body (or deeper promotion): not this tier's
            }
        }
        return providers == 1 ? only : kNoNode;
    }

    // ---- indexes, built on first use ---------------------------------------------------------------------------------
    // the bodied Go methods named `name` (a receiver: an owner class)
    const std::vector<NodeId>& bodiedNamed( std::string_view name ) const
    {
        indexOnce();
        static const std::vector<NodeId> kNone;
        const auto                       it = bodied_.find( name );
        return it == bodied_.end() ? kNone : it->second;
    }
    // the bodiless Go callables of file `fileId` (an interface's method specs)
    const std::vector<NodeId>& membersIn( std::uint32_t fileId ) const
    {
        indexOnce();
        static const std::vector<NodeId> kNone;
        const auto                       it = specs_.find( fileId );
        return it == specs_.end() ? kNone : it->second;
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
            if( s.lang != Lang::Go || !ReceiverEvidence::callableKind( s.kind ) || s.id >= recvEv_.ownerClass.size() || recvEv_.ownerClass[ s.id ].empty() )
            {
                continue;
            }
            if( s.endByte > s.sigEndByte )
            {
                bodied_[ s.name ].push_back( s.id );
            }
            else
            {
                specs_[ s.fileId ].push_back( s.id );
            }
        }
    }
    // the signature of bodied Go method `m`, read off its file's source with every other bodied callable of that file on the
    // first ask (the bytes are not kept); unread when the file or the signature could not be read
    const GoSig& sigOf( NodeId m ) const
    {
        if( const auto hit = sigs_.find( m ); hit != sigs_.end() )
        {
            return hit->second;
        }
        const std::uint32_t              f    = ing_.symbols[ m ].fileId;
        const std::optional<std::string> text = docparse::detail::readWholeFile( diskPath( ing_, f ) );
        if( text && f < recvEv_.fnsByFile.size() )
        {
            for( NodeId c : recvEv_.fnsByFile[ f ] )
            {
                const Symbol& s = ing_.symbols[ c ];
                if( s.lang == Lang::Go && s.endByte > s.sigEndByte )
                {
                    sigs_.try_emplace( c, goSig( *text, s, {} ) );
                }
            }
        }
        return sigs_.try_emplace( m ).first->second;
    }
    // `func ( r *T[P] ) Name( a, b int, xs ...T ) ( R, error )`, or a method spec `Name( … ) R` whose interface declares the
    // type parameters `specParams`: the parameter and result types after the name
    GoSig goSig( std::string_view text, const Symbol& s, std::span<const std::string_view> specParams ) const
    {
        const std::size_t end = std::min<std::size_t>( s.endByte > s.sigEndByte ? s.sigEndByte : s.endByte, text.size() );
        if( s.sigStartByte >= end )
        {
            return {};
        }
        std::string sig( text.substr( s.sigStartByte, end - s.sigStartByte ) );
        gosig::blankComments( sig );
        std::vector<std::string_view> typeParams( specParams.begin(), specParams.end() );
        std::size_t                   p = 0;
        if( sig.starts_with( "func" ) && ( sig.size() == 4 || !namesplit::isIdentChar( sig[ 4 ] ) ) )
        {
            p = gosig::skipSpace( sig, 4 );
            if( p < sig.size() && sig[ p ] == '(' )
            {
                const std::size_t close = gosig::matchClose( sig, p, '(', ')' );
                receiverTypeParams( std::string_view( sig ).substr( p, close - p ), typeParams );
                p = gosig::skipSpace( sig, close + 1 );
            }
        }
        if( std::string_view( sig ).substr( p, s.name.size() ) != std::string_view( s.name ) )
        {
            return {};
        }
        p = gosig::skipSpace( sig, p + s.name.size() );
        if( p < sig.size() && sig[ p ] == '[' )
        {
            const std::size_t close = gosig::matchClose( sig, p, '[', ']' );
            gosig::typeParamNames( std::string_view( sig ).substr( p + 1, close - std::min( close, p + 1 ) ), typeParams );
            p = gosig::skipSpace( sig, close + 1 );
        }
        const GoSigReader reader( ing_, recvEv_.types, s.fileId, s.sigStartByte, typeParams );
        GoSig             out;
        out.read = reader.signature( std::string_view( sig ).substr( std::min( p, sig.size() ) ), out.params, out.results );
        return out;
    }
    // the type parameters a receiver `( b *Box[T, U] )` names
    static void receiverTypeParams( std::string_view recv, std::vector<std::string_view>& out )
    {
        const std::size_t open = recv.find( '[' );
        if( open == std::string_view::npos )
        {
            return;
        }
        const std::size_t close = gosig::matchClose( recv, open, '[', ']' );
        gosig::typeParamNames( recv.substr( open + 1, std::min( close, recv.size() ) - open - 1 ), out );
    }

    // ---- reading an interface body -----------------------------------------------------------------------------------
    struct InterfaceBody
    {
        std::size_t open = 0, close = 0;               // the bytes between the braces
        std::size_t paramsOpen = 0, paramsClose = 0;   // the inside of `[TypeParams]`, empty when none
    };
    // `t`'s `Name [TypeParams] interface {` … `}` inside its span (a grouped `type ( … )` declaration spans every spec);
    // open == close when not found
    static InterfaceBody interfaceBody( std::string_view text, const Symbol& t )
    {
        const std::size_t last = std::min<std::size_t>( t.endByte, text.size() );
        for( std::size_t at = text.find( t.name, t.sigStartByte ); at != std::string_view::npos && at < last; at = text.find( t.name, at + 1 ) )
        {
            if( ( at > 0 && namesplit::isIdentChar( text[ at - 1 ] ) ) || ( at + t.name.size() < text.size() && namesplit::isIdentChar( text[ at + t.name.size() ] ) ) )
            {
                continue;
            }
            InterfaceBody body;
            std::size_t   p = gosig::skipSpace( text, at + t.name.size() );
            if( p < last && text[ p ] == '[' )
            {
                const std::size_t close = gosig::matchClose( text, p, '[', ']' );
                body.paramsOpen         = p + 1;
                body.paramsClose        = std::max( body.paramsOpen, std::min( close, last ) );
                p                       = gosig::skipSpace( text, close + 1 );
            }
            if( text.substr( std::min( p, text.size() ), 9 ) != "interface" || ( p + 9 < text.size() && namesplit::isIdentChar( text[ p + 9 ] ) ) )
            {
                continue;
            }
            p = gosig::skipSpace( text, p + 9 );
            if( p >= last || text[ p ] != '{' )
            {
                continue;
            }
            const std::size_t close = gosig::matchClose( text, p, '{', '}' );
            if( close < last )
            {
                body.open  = p + 1;
                body.close = close;
            }
            return body;
        }
        return {};
    }

    const IngestResult&                                    ing_;
    const ReceiverEvidence&                                recvEv_;
    mutable bool                                           indexed_ = false;
    mutable HashMap<std::string_view, std::vector<NodeId>> bodied_;     // name → the bodied Go methods so named
    mutable HashMap<std::uint32_t, std::vector<NodeId>>    specs_;      // file → its bodiless Go methods (interface specs)
    mutable HashMap<NodeId, GoSig>                         sigs_;       // bodied Go callable → its signature (sigOf)
    mutable HashMap<NodeId, MethodSet>                     sets_;       // interface → its method set
    mutable HashMap<std::string, char>                     implMemo_;   // "iface\x1fargs\x1fType\x1fdir" → implements (a GoProof)
    mutable HashMap<std::string, ParamArgs>                argsMemo_;   // "caller\x1froot\x1fiface" → receiverTypeArgs' reading
    mutable std::string                                    key_;
};

}   // namespace rw
