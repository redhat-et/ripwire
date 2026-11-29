#pragma once

// reach_cpp.h — the C/C++ reader of the shared reach module (COSTLY-REACH part 1; DESIGN.md R1, R3, R11).
//
// Per function, on the tokens defectshape.h's lexCpp produces: the costly primitives written in the body (the constexpr
// table below) with the parameters their inputs derive from (S), the guards in front of them, the parameters the body
// writes or forwards unchanged, and one CallFact per call to a name an in-repo callable carries, with an argument record
// per kept slot. Derivation closes over local definitions and loop iterables inside the function: in
// `for( f = 0; f < ing.files.size(); ++f ) read( path( ing, f ) )` the read's input derives from `ing`. An input the reader
// cannot trace to a parameter, member or literal sets `other` and claims nothing.
//
// Stated limits (token reading, not an AST): an alias through a reference local keeps its source's derivation; a local
// declared in a shape the statement reader does not parse reads as member state (writes) or not at all (derivation); a
// macro body is not read (lexCpp drops directives). The loop-relative argument classes (Single, Capped, Item, Whole) and
// the loop index come from stage 1's loop tree in part 2: part 1 records the derivation, Param and Literal only.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "defectshape.h"   // lexCpp, Tok, matchClose, splitArgs: the one C++ tokenizer the qd scanners share
#include "infra/ownedfile.h"    // openOwnedFile — the dump file's one owner
#include "infra/tablelookup.h"   // findIndexByField, isOneOf
#include "reach.h"

namespace rw::reach::cpp
{

namespace ds = rw::defectshape::detail;

// ─── R11: the costly-primitive table ────────────────────────────────────────────────────────────────────────────────
// No project function is here: a project wrapper is costly because its body reaches a row. `inputs` bit i = argument i is
// an input of the primitive (0xFF: every argument). Construct rows are types: `T( args )`, `T{ args }`, `T name( args )`,
// `T name{ args }`, and for a file stream a later `name.open( path )`.
enum class PrimForm : std::uint8_t
{
    Call,          // name( args ), unqualified, std::- or ::-qualified, or under a namespace no in-repo callable of that name lives in
    Construct,     // a type constructed with arguments
    PatternLast,   // std::regex_match / regex_search whose last argument is a string literal (a pattern, not a std::regex object)
};

struct PrimRow
{
    std::string_view spelling;
    Prim             cls;
    PrimForm         form;
    std::uint8_t     inputs;
};

inline constexpr std::array<PrimRow, 38> kPrimTable = { {
    { "fopen", Prim::FileRead, PrimForm::Call, 0x01 },
    { "_wfopen", Prim::FileRead, PrimForm::Call, 0x01 },
    { "freopen", Prim::FileRead, PrimForm::Call, 0x01 },
    { "open", Prim::FileRead, PrimForm::Call, 0x01 },
    { "openat", Prim::FileRead, PrimForm::Call, 0x02 },
    { "ifstream", Prim::FileRead, PrimForm::Construct, 0xFF },
    { "wifstream", Prim::FileRead, PrimForm::Construct, 0xFF },
    { "fstream", Prim::FileRead, PrimForm::Construct, 0xFF },
    { "basic_ifstream", Prim::FileRead, PrimForm::Construct, 0xFF },
    { "directory_iterator", Prim::DirList, PrimForm::Construct, 0x01 },
    { "recursive_directory_iterator", Prim::DirList, PrimForm::Construct, 0x01 },
    { "opendir", Prim::DirList, PrimForm::Call, 0x01 },
    { "_wopendir", Prim::DirList, PrimForm::Call, 0x01 },
    { "scandir", Prim::DirList, PrimForm::Call, 0x01 },
    { "regex", Prim::RegexBuild, PrimForm::Construct, 0x01 },
    { "wregex", Prim::RegexBuild, PrimForm::Construct, 0x01 },
    { "basic_regex", Prim::RegexBuild, PrimForm::Construct, 0x01 },
    { "regcomp", Prim::RegexBuild, PrimForm::Call, 0x02 },
    { "regex_match", Prim::RegexBuild, PrimForm::PatternLast, 0x00 },
    { "regex_search", Prim::RegexBuild, PrimForm::PatternLast, 0x00 },
    { "ts_parser_parse_string", Prim::Parse, PrimForm::Call, 0x0C },
    { "ts_parser_parse_string_encoding", Prim::Parse, PrimForm::Call, 0x0C },
    { "ts_parser_parse", Prim::Parse, PrimForm::Call, 0x04 },
    { "ts_query_new", Prim::Parse, PrimForm::Call, 0x06 },
    { "popen", Prim::Spawn, PrimForm::Call, 0x01 },
    { "_popen", Prim::Spawn, PrimForm::Call, 0x01 },
    { "system", Prim::Spawn, PrimForm::Call, 0x01 },
    { "posix_spawn", Prim::Spawn, PrimForm::Call, 0x12 },
    { "posix_spawnp", Prim::Spawn, PrimForm::Call, 0x12 },
    { "execv", Prim::Spawn, PrimForm::Call, 0x03 },
    { "execvp", Prim::Spawn, PrimForm::Call, 0x03 },
    { "execve", Prim::Spawn, PrimForm::Call, 0x03 },
    { "execvpe", Prim::Spawn, PrimForm::Call, 0x03 },
    { "execl", Prim::Spawn, PrimForm::Call, 0xFF },
    { "execlp", Prim::Spawn, PrimForm::Call, 0xFF },
    { "execle", Prim::Spawn, PrimForm::Call, 0xFF },
    { "CreateProcessW", Prim::Spawn, PrimForm::Call, 0x03 },
    { "CreateProcessA", Prim::Spawn, PrimForm::Call, 0x03 },
} };

inline constexpr std::array<std::string_view, kPrimTable.size()> kPrimSpellings = []
{
    std::array<std::string_view, kPrimTable.size()> out{};
    for( std::size_t i = 0; i < kPrimTable.size(); ++i )
    {
        out[i] = kPrimTable[i].spelling;
    }
    return out;
}();

inline constexpr std::uint8_t kNoPrim = 0xFF;

inline std::uint8_t primRowOf( std::string_view w ) noexcept
{
    const std::size_t row = rw::findIndexByField( kPrimTable, &PrimRow::spelling, w );
    return row < kPrimTable.size() ? std::uint8_t( row ) : kNoPrim;
}

// Words that are never a value a primitive input derives from, nor a local, nor a callee.
inline constexpr std::array<std::string_view, 64> kKeywords = {
        "return", "if", "else", "for", "while", "do", "switch", "case", "default", "break", "continue", "goto", "const", "constexpr",
        "consteval", "constinit", "static", "auto", "void", "bool", "char", "int", "long", "short", "unsigned", "signed", "float",
        "double", "true", "false", "nullptr", "NULL", "sizeof", "alignof", "decltype", "typename", "template", "class", "struct",
        "enum", "union", "using", "namespace", "new", "delete", "operator", "static_cast", "const_cast", "reinterpret_cast",
        "dynamic_cast", "noexcept", "mutable", "volatile", "inline", "throw", "try", "catch", "co_await", "co_return", "co_yield",
        "requires", "thread_local", "extern", "typedef",
};

// Calls that change their receiver: a parameter receiver is written, a member receiver is member state written.
inline constexpr std::array<std::string_view, 18> kMutators = {
        "push_back", "emplace_back", "emplace", "insert", "erase", "clear", "resize", "assign", "append", "pop_back",
        "push_front", "pop_front", "emplace_front", "swap", "insert_or_assign", "try_emplace", "replace", "reset",
};

// Keywords a declaration may start with (a statement starting with any other keyword declares nothing).
inline constexpr std::array<std::string_view, 18> kDeclStarts = { "const", "constexpr", "auto", "static", "unsigned", "signed", "int", "long", "short",
                                                                  "bool", "char", "double", "float", "volatile", "typename", "struct", "class", "enum" };
inline constexpr std::array<std::string_view, 4> kStreamTypes = { "ifstream", "wifstream", "fstream", "basic_ifstream" };
inline constexpr std::array<std::string_view, 2> kReturns     = { "return", "co_return" };

inline bool isKeyword( std::string_view w ) noexcept
{
    return rw::isOneOf( w, kKeywords );
}

// A constant or a type by the house spelling: kName, ALL_CAPS, PascalCase, foo_t. None is data a call derives from.
inline bool isConstOrTypeName( std::string_view w ) noexcept
{
    if( w.empty() )
    {
        return true;
    }
    if( w.size() > 1 && w[0] == 'k' && w[1] >= 'A' && w[1] <= 'Z' )
    {
        return true;
    }
    if( w[0] >= 'A' && w[0] <= 'Z' )
    {
        return true;
    }
    return w.size() > 2 && w.ends_with( "_t" );
}

inline bool isMemberSpelling( std::string_view w ) noexcept
{
    return w == "this" || w.starts_with( "m_" ) || ( w.size() > 1 && w.back() == '_' );
}

struct Deriv
{
    std::uint8_t mask    = 0;
    bool         other   = false;
    bool         partial = false;
};

// The reader of ONE function body. Holds views into the file text and its tokens; writes the LocalFacts and appends the
// function's CallFacts.
class FnReader
{
public:
    struct Local
    {
        std::string_view name;
        std::uint8_t     mask   = 0;
        bool             other  = false;
        bool             stream = false;
        bool             isStatic = false;
    };

    FnReader( std::string_view src, const std::vector<ds::Tok>& toks, const HashMap<std::string_view, std::uint32_t>& nameIds, LocalFacts& lf,
              std::vector<CallFact>& facts, std::vector<std::string_view>& paramNames, ReachCounts& counts )
        : src_( src ), toks_( toks ), nameIds_( nameIds ), lf_( lf ), facts_( facts ), params_( paramNames ), counts_( counts )
    {
    }

    // [t0, t1): the function's tokens; `holes` the token ranges of functions nested in it (scanned on their own). false: no body.
    bool read( std::string_view fnName, std::size_t t0, std::size_t t1, const std::vector<std::pair<std::size_t, std::size_t>>& holes )
    {
        holes_ = &holes;
        std::size_t open = t1;
        for( std::size_t k = t0; k + 1 < t1; ++k )
        {
            if( toks_[k].kind == ds::TokKind::Ident && text( k ) == fnName && isP( k + 1, "(" ) )
            {
                open = k + 1;
                break;
            }
        }
        for( std::size_t k = t0; open == t1 && k < t1; ++k )
        {
            if( isP( k, "(" ) )
            {
                open = k;
            }
        }
        if( open >= t1 )
        {
            return false;
        }
        const std::size_t close = ds::matchClose( src_, toks_, open );
        if( close >= t1 )
        {
            return false;
        }
        const std::size_t body = bodyOpen( close + 1, t1 );
        if( body >= t1 )
        {
            return false;
        }
        bodyEnd_ = ds::matchClose( src_, toks_, body );
        if( bodyEnd_ >= toks_.size() )
        {
            return false;
        }
        readParams( open, close );
        walk( body + 1, bodyEnd_ );
        return true;
    }

private:
    std::string_view                                     src_;
    const std::vector<ds::Tok>&                          toks_;
    const HashMap<std::string_view, std::uint32_t>&      nameIds_;
    LocalFacts&                                          lf_;
    std::vector<CallFact>&                               facts_;
    std::vector<std::string_view>&                       params_;
    ReachCounts&                                         counts_;
    const std::vector<std::pair<std::size_t, std::size_t>>* holes_ = nullptr;
    std::vector<Local>                                   locals_;
    std::vector<std::pair<std::size_t, std::size_t>>     guards_;   // token ranges [a, b] the guard rules cover
    std::size_t                                          bodyEnd_ = 0;

    std::string_view text( std::size_t k ) const noexcept { return ds::tokText( src_, toks_[k] ); }
    bool isP( std::size_t k, std::string_view p ) const noexcept { return k < toks_.size() && toks_[k].kind == ds::TokKind::Punct && text( k ) == p; }
    bool isId( std::size_t k ) const noexcept { return k < toks_.size() && toks_[k].kind == ds::TokKind::Ident; }
    bool isW( std::size_t k, std::string_view w ) const noexcept { return isId( k ) && text( k ) == w; }

    int paramIndex( std::string_view w ) const noexcept
    {
        for( std::size_t j = 0; j < params_.size(); ++j )
        {
            if( params_[j] == w )
            {
                return int( j );
            }
        }
        return -1;
    }

    Local* local( std::string_view w ) noexcept
    {
        for( auto it = locals_.rbegin(); it != locals_.rend(); ++it )
        {
            if( it->name == w )
            {
                return &*it;
            }
        }
        return nullptr;
    }

    bool guarded( std::size_t k ) const noexcept
    {
        return std::any_of( guards_.begin(), guards_.end(), [ k ]( const auto& g ) { return k >= g.first && k <= g.second; } );
    }

    // The function body's opening brace after the parameter list: skips specifiers, a trailing return type, noexcept( ... )
    // and a constructor's member initializers (`: a( x ), b{ y }`). t1 when the span is a declaration.
    std::size_t bodyOpen( std::size_t k, std::size_t t1 ) const noexcept
    {
        bool inInit = false;
        while( k < t1 )
        {
            if( isP( k, "(" ) || isP( k, "[" ) )
            {
                k = ds::matchClose( src_, toks_, k ) + 1;
                continue;
            }
            if( isP( k, ";" ) || isP( k, "=" ) )
            {
                return t1;
            }
            if( isP( k, ":" ) )
            {
                inInit = true;
            }
            if( isP( k, "{" ) )
            {
                if( inInit && ( isId( k - 1 ) || isP( k - 1, ">" ) ) )
                {
                    k = ds::matchClose( src_, toks_, k ) + 1;
                    continue;
                }
                return k;
            }
            ++k;
        }
        return t1;
    }

    void readParams( std::size_t open, std::size_t close )
    {
        const std::vector<ds::ArgRange> args = ds::splitArgs( src_, toks_, open, close );
        if( args.size() == 1 && !args[0].empty() && args[0].first == args[0].last && isW( args[0].first, "void" ) )
        {
            return;
        }
        for( const ds::ArgRange& a : args )
        {
            if( a.empty() )
            {
                continue;
            }
            std::size_t end = a.last;
            int         depth = 0;
            for( std::size_t k = a.first; k <= a.last; ++k )
            {
                depth += isP( k, "(" ) || isP( k, "<" ) || isP( k, "[" ) || isP( k, "{" ) ? 1 : 0;
                depth -= isP( k, ")" ) || isP( k, ">" ) || isP( k, "]" ) || isP( k, "}" ) ? 1 : 0;
                if( depth == 0 && isP( k, "=" ) && k > a.first )
                {
                    end = k - 1;
                    break;
                }
            }
            bool pack = false, refPtr = false, isConst = false;
            for( std::size_t k = a.first; k <= end; ++k )
            {
                pack    = pack || isP( k, "..." );
                refPtr  = refPtr || isP( k, "&" ) || isP( k, "&&" ) || isP( k, "*" );
                isConst = isConst || isW( k, "const" );
            }
            std::size_t nameAt = end;
            if( isP( nameAt, "]" ) )
            {
                while( nameAt > a.first && !isP( nameAt, "[" ) )
                {
                    --nameAt;
                }
                nameAt = nameAt > a.first ? nameAt - 1 : nameAt;
            }
            const bool named = nameAt > a.first && isId( nameAt ) && !isKeyword( text( nameAt ) )
                            && ( isId( nameAt - 1 ) || isP( nameAt - 1, "&" ) || isP( nameAt - 1, "&&" ) || isP( nameAt - 1, "*" ) || isP( nameAt - 1, ">" )
                                 || isP( nameAt - 1, "..." ) );
            if( pack )
            {
                lf_.passMask |= kMemberState;   // R2 passMask bit 7: unknown (a pack)
            }
            const std::size_t j = params_.size();
            params_.push_back( named ? text( nameAt ) : std::string_view{} );
            if( refPtr && !isConst && j < kMaxParams )
            {
                lf_.writableMask |= std::uint8_t( 1u << j );
            }
        }
        lf_.paramCount = std::uint8_t( std::min<std::size_t>( params_.size(), 255 ) );
        if( params_.size() > kMaxParams )
        {
            lf_.passMask |= kMemberState;   // R2 passMask bit 7: unknown (more than 7 parameters)
        }
    }

    // ── derivation ─────────────────────────────────────────────────────────────────────────────────────────────────

    bool lambdaIntro( std::size_t k ) const noexcept
    {
        if( !isP( k, "[" ) || isP( k + 1, "[" ) || ( k > 0 && isP( k - 1, "[" ) ) )
        {
            return false;
        }
        if( k == 0 )
        {
            return true;
        }
        if( isId( k - 1 ) )
        {
            const std::string_view w = text( k - 1 );
            return w == "return" || w == "co_return" || w == "co_yield" || w == "throw" || w == "case";
        }
        if( isP( k - 1, ")" ) || isP( k - 1, "]" ) || isP( k - 1, ">" ) )
        {
            return false;
        }
        if( ( isP( k - 1, "&" ) || isP( k - 1, "&&" ) ) && k >= 2 && isW( k - 2, "auto" ) )
        {
            return false;   // auto& [ a, b ] = ...
        }
        return true;
    }

    // The last token of the lambda introduced at `k` (its body's closing brace), or the capture list's `]` when no body follows.
    std::size_t lambdaEnd( std::size_t k ) const noexcept
    {
        const std::size_t cap = ds::matchClose( src_, toks_, k );
        std::size_t       j   = cap + 1;
        while( j < toks_.size() && !isP( j, "{" ) )
        {
            if( isP( j, "(" ) )
            {
                j = ds::matchClose( src_, toks_, j ) + 1;
                continue;
            }
            if( isP( j, ";" ) || isP( j, ")" ) || isP( j, "," ) || isP( j, "}" ) )
            {
                return cap;
            }
            ++j;
        }
        return j < toks_.size() ? ds::matchClose( src_, toks_, j ) : cap;
    }

    Deriv deriv( std::size_t a, std::size_t b ) noexcept
    {
        Deriv d;
        for( std::size_t k = a; k <= b && k < toks_.size(); ++k )
        {
            if( lambdaIntro( k ) )
            {
                k = lambdaEnd( k );   // a lambda argument is code, not data: it contributes nothing
                continue;
            }
            if( toks_[k].kind != ds::TokKind::Ident )
            {
                continue;
            }
            const std::string_view w = text( k );
            if( k > 0 && ( isP( k - 1, "." ) || isP( k - 1, "->" ) || isP( k - 1, "::" ) ) )
            {
                continue;   // a member or qualified name: its receiver carries the derivation
            }
            if( w == "this" )
            {
                d.mask |= kMemberState;
                continue;
            }
            if( isKeyword( w ) || isP( k + 1, "::" ) )
            {
                continue;
            }
            if( const int j = paramIndex( w ); j >= 0 )
            {
                if( const Local* l = local( w ) )
                {
                    d.mask |= l->mask;   // a value parameter assigned in the body: its shadow
                    d.other = d.other || l->other;
                }
                else if( j < kMaxParams )
                {
                    d.mask |= std::uint8_t( 1u << j );
                }
                else
                {
                    d.partial = true;
                }
                continue;
            }
            if( const Local* l = local( w ) )
            {
                d.mask |= l->mask;
                d.other = d.other || l->other;
                continue;
            }
            if( isP( k + 1, "(" ) )
            {
                d.other = d.other || isP( k + 2, ")" );   // a call with no argument: its result depends on nothing the reader can name
                continue;
            }
            if( isP( k + 1, "<" ) || isP( k + 1, "{" ) || isConstOrTypeName( w ) )
            {
                continue;
            }
            d.mask |= kMemberState;   // member or file-scope state
        }
        return d;
    }

    // ── statements: declarations, assignments, loop headers ──────────────────────────────────────────────────────────

    // One past the statement starting at `k`: its top-level `;`, or the bracket that closes its enclosing group.
    std::size_t stmtEnd( std::size_t k ) const noexcept
    {
        int depth = 0;
        for( std::size_t j = k; j < toks_.size(); ++j )
        {
            if( isP( j, "(" ) || isP( j, "[" ) || isP( j, "{" ) )
            {
                ++depth;
            }
            else if( isP( j, ")" ) || isP( j, "]" ) || isP( j, "}" ) )
            {
                if( --depth < 0 )
                {
                    return j;
                }
            }
            else if( depth == 0 && isP( j, ";" ) )
            {
                return j;
            }
        }
        return toks_.size();
    }

    bool typeish( std::size_t k ) const noexcept
    {
        return ( isId( k ) && !isKeyword( text( k ) ) ) || isW( k, "auto" ) || isW( k, "const" ) || isP( k, ">" ) || isP( k, ">>" ) || isP( k, "&" ) || isP( k, "&&" )
            || isP( k, "*" ) || isW( k, "int" ) || isW( k, "bool" ) || isW( k, "char" ) || isW( k, "double" ) || isW( k, "float" ) || isW( k, "long" )
            || isW( k, "unsigned" ) || isW( k, "short" );
    }

    // Does a token of [a, b] spell one of `words`?
    bool spansWord( std::size_t a, std::size_t b, std::span<const std::string_view> words ) const noexcept
    {
        const std::size_t end = std::max( a, std::min( b + 1, toks_.size() ) );
        return std::ranges::any_of( std::views::iota( a, end ), [ & ]( std::size_t k ) { return isId( k ) && rw::isOneOf( text( k ), words ); } );
    }

    void declare( std::string_view name, const Deriv& d, bool stream, bool isStatic )
    {
        locals_.push_back( { name, d.mask, d.other, stream, isStatic } );
    }

    // A write lands on the root identifier of an lvalue chain: a writable parameter's bit, member state, or a local's mask.
    void writeRoot( std::size_t a, std::size_t b, const Deriv& rhs )
    {
        std::size_t r = a;
        while( r <= b && ( isP( r, "*" ) || isP( r, "(" ) || isP( r, "++" ) || isP( r, "--" ) ) )
        {
            ++r;
        }
        if( r > b || !isId( r ) )
        {
            return;
        }
        const std::string_view w = text( r );
        if( Local* l = local( w ) )
        {
            l->mask |= rhs.mask;
            l->other = l->other || rhs.other;
            return;
        }
        if( const int j = paramIndex( w ); j >= 0 )
        {
            if( r == b && j < kMaxParams && ( lf_.writableMask >> j & 1u ) == 0 )
            {
                declare( w, Deriv{ std::uint8_t( ( 1u << j ) | rhs.mask ), rhs.other, false }, false, false );   // a value parameter reassigned
                return;
            }
            if( j < kMaxParams )
            {
                lf_.writeMask |= std::uint8_t( ( 1u << j ) & lf_.writableMask );
            }
            return;
        }
        if( isKeyword( w ) && w != "this" )
        {
            return;
        }
        if( isConstOrTypeName( w ) && !isMemberSpelling( w ) )
        {
            return;   // Type::member = ... / CONSTANT: a qualified static, read as undecided below
        }
        lf_.writeMask |= kMemberState;
    }

    // Declarations and assignments of the statement [s, e).
    void statement( std::size_t s, std::size_t e, bool isStatic )
    {
        if( s >= e || !isId( s ) || ( isKeyword( text( s ) ) && !rw::isOneOf( text( s ), kDeclStarts ) ) )
        {
            if( s < e && ( isP( s, "*" ) || isP( s, "(" ) ) )
            {
                assignment( s, e );
            }
            return;
        }
        if( assignment( s, e ) )
        {
            return;
        }
        for( std::size_t p = s + 1; p < e; ++p )
        {
            if( isP( p, "(" ) || isP( p, "=" ) || isP( p, "." ) || isP( p, "->" ) || isP( p, "{" ) )
            {
                return;
            }
            if( isId( p ) && !isKeyword( text( p ) ) && typeish( p - 1 ) && !isP( p - 1, "::" )
                && ( isP( p + 1, "(" ) || isP( p + 1, "{" ) || isP( p + 1, ";" ) || isP( p + 1, "," ) || p + 1 == e ) )
            {
                Deriv d;
                if( isP( p + 1, "(" ) || isP( p + 1, "{" ) )
                {
                    const std::size_t c = ds::matchClose( src_, toks_, p + 1 );
                    if( c > p + 2 && c < toks_.size() )
                    {
                        d = deriv( p + 2, c - 1 );
                    }
                }
                declare( text( p ), d, spansWord( s, p - 1, kStreamTypes ), isStatic );
                return;
            }
        }
    }

    bool isAssignOp( std::size_t k ) const noexcept
    {
        if( k >= toks_.size() || toks_[k].kind != ds::TokKind::Punct )
        {
            return false;
        }
        const std::string_view p = text( k );
        return p == "=" || p == "+=" || p == "-=" || p == "|=" || p == "&=" || p == "^=" || p == "*=" || p == "/=" || p == "%=" || p == "<<=" || p == ">>=";
    }

    bool assignment( std::size_t s, std::size_t e )
    {
        int         depth = 0;
        std::size_t q     = e;
        for( std::size_t k = s; k < e; ++k )
        {
            depth += isP( k, "(" ) || isP( k, "[" ) || isP( k, "{" ) ? 1 : 0;
            depth -= isP( k, ")" ) || isP( k, "]" ) || isP( k, "}" ) ? 1 : 0;
            if( depth == 0 && isAssignOp( k ) )
            {
                q = k;
                break;
            }
        }
        if( q == e || q == s )
        {
            return false;
        }
        const Deriv rhs = q + 1 < e ? deriv( q + 1, e - 1 ) : Deriv{};
        const std::size_t last = q - 1;
        if( isP( last, "]" ) && text( q ) == "=" )   // auto [ a, b ] = ... (a structured binding)
        {
            std::size_t o = last;
            while( o > s && !isP( o, "[" ) )
            {
                --o;
            }
            if( o > s && ( isW( o - 1, "auto" ) || ( ( isP( o - 1, "&" ) || isP( o - 1, "&&" ) ) && o >= s + 2 && isW( o - 2, "auto" ) ) ) )
            {
                for( std::size_t k = o + 1; k < last; ++k )
                {
                    if( isId( k ) )
                    {
                        declare( text( k ), rhs, false, false );
                    }
                }
                return true;
            }
        }
        const bool declares = text( q ) == "=" && last > s && isId( last ) && !isKeyword( text( last ) ) && typeish( last - 1 ) && !isP( last - 1, "::" )
                           && !isP( s, "*" );
        if( declares )
        {
            bool typeOnly = true;
            for( std::size_t k = s; k < last; ++k )
            {
                typeOnly = typeOnly && !isP( k, "." ) && !isP( k, "->" ) && !isP( k, "(" ) && !isP( k, "[" );
            }
            if( typeOnly )
            {
                declare( text( last ), rhs, spansWord( s, last - 1, kStreamTypes ), isW( s, "static" ) );
                return true;
            }
        }
        writeRoot( s, last, rhs );
        return true;
    }

    // for( ... ), if( ... ), while( ... ), switch( ... ): the locals the header declares, and the loop variable's iterable.
    void header( std::size_t kw, std::size_t open, std::size_t close )
    {
        int         depth = 0;
        std::size_t colon = close, semi1 = close;
        for( std::size_t k = open + 1; k < close; ++k )
        {
            depth += isP( k, "(" ) || isP( k, "[" ) || isP( k, "{" ) ? 1 : 0;
            depth -= isP( k, ")" ) || isP( k, "]" ) || isP( k, "}" ) ? 1 : 0;
            if( depth != 0 )
            {
                continue;
            }
            if( isP( k, ":" ) && colon == close && semi1 == close )
            {
                colon = k;
            }
            else if( isP( k, ";" ) && semi1 == close )
            {
                semi1 = k;
            }
        }
        if( isW( kw, "for" ) && colon < close )
        {
            const Deriv it = deriv( colon + 1, close - 1 );
            if( isP( colon - 1, "]" ) )
            {
                for( std::size_t k = colon - 2; k > open && !isP( k, "[" ); --k )
                {
                    if( isId( k ) )
                    {
                        declare( text( k ), it, false, false );
                    }
                }
            }
            else if( isId( colon - 1 ) )
            {
                declare( text( colon - 1 ), it, false, false );
            }
            return;
        }
        const std::size_t before = locals_.size();
        statement( open + 1, semi1 < close ? semi1 : close, false );
        if( isW( kw, "for" ) && semi1 < close )
        {
            const Deriv bound = deriv( semi1 + 1, close - 1 );
            for( std::size_t i = before; i < locals_.size(); ++i )
            {
                locals_[i].mask |= bound.mask;   // the loop variable derives from its bound and step
            }
        }
    }

    // ── guards (R2 costly bit 7): static and once-only initialization, a memo hit, a preloaded-value parameter ──────────

    enum class Test : std::uint8_t { None, Null, NonNull };

    // Member or function-local static state at token k (a memo's home).
    bool stateAt( std::size_t k ) const noexcept
    {
        if( !isId( k ) )
        {
            return false;
        }
        const std::string_view w = text( k );
        for( auto it = locals_.rbegin(); it != locals_.rend(); ++it )
        {
            if( it->name == w )
            {
                return it->isStatic;
            }
        }
        return isMemberSpelling( w );
    }

    // `( cond )` at [open, close]: a null / non-null test of a parameter, or a memo probe (a find / contains / count on any
    // receiver, a non-empty test of member or static state) — which reads as NonNull.
    Test testOf( std::size_t open, std::size_t close ) const noexcept
    {
        std::size_t a = open + 1;
        for( std::size_t k = open + 1; k < close; ++k )
        {
            if( isP( k, ";" ) )
            {
                a = k + 1;   // if( init; cond )
            }
            if( ( isP( k, "." ) || isP( k, "->" ) ) && ( isW( k + 1, "find" ) || isW( k + 1, "contains" ) || isW( k + 1, "count" ) ) && stateAt( chainStart( k - 1 ) ) )
            {
                return Test::NonNull;   // a memo probe on member or static state
            }
        }
        const std::size_t n   = close - a;
        const bool        neg = isP( a, "!" );
        const std::size_t p   = neg ? a + 1 : a;
        if( !isId( p ) )
        {
            return Test::None;
        }
        const std::string_view w       = text( p );
        const bool             isParam = paramIndex( w ) >= 0;
        const Local*           l       = nullptr;
        for( auto it = locals_.rbegin(); it != locals_.rend() && l == nullptr; ++it )
        {
            l = it->name == w ? &*it : nullptr;
        }
        const bool state = isMemberSpelling( w ) || ( l != nullptr && l->isStatic );
        const bool dotCall = ( isP( p + 1, "." ) || isP( p + 1, "->" ) ) && isP( p + 3, "(" ) && isP( p + 4, ")" ) && p + 5 == close;
        if( dotCall && ( isW( p + 2, "empty" ) || isW( p + 2, "has_value" ) ) && ( isParam || state ) )
        {
            const bool emptyTest = isW( p + 2, "empty" );
            const bool isNull    = emptyTest != neg;   // empty() and !has_value() say "nothing preloaded"
            if( state )
            {
                return isNull ? Test::None : Test::NonNull;
            }
            return isNull ? Test::Null : Test::NonNull;
        }
        if( !isParam )
        {
            return Test::None;
        }
        if( n == ( neg ? 2u : 1u ) )
        {
            return neg ? Test::Null : Test::NonNull;
        }
        if( !neg && n == 3 && ( isW( p + 2, "nullptr" ) || isW( p + 2, "NULL" ) ) )
        {
            return isP( p + 1, "==" ) ? Test::Null : isP( p + 1, "!=" ) ? Test::NonNull : Test::None;
        }
        return Test::None;
    }

    // The last token of the statement or block that starts at `k`.
    std::size_t branchEnd( std::size_t k ) const noexcept
    {
        if( isP( k, "{" ) )
        {
            return ds::matchClose( src_, toks_, k );
        }
        const std::size_t e = stmtEnd( k );
        return e < toks_.size() ? e : toks_.size() - 1;
    }

    // The closing brace of the block holding token k.
    std::size_t blockEnd( std::size_t k ) const noexcept
    {
        int depth = 0;
        for( std::size_t j = k; j < toks_.size(); ++j )
        {
            if( isP( j, "{" ) )
            {
                ++depth;
            }
            else if( isP( j, "}" ) && --depth < 0 )
            {
                return j;
            }
        }
        return bodyEnd_;
    }

    void ifGuard( std::size_t open, std::size_t close )
    {
        const Test t = testOf( open, close );
        if( t == Test::None || close + 1 >= bodyEnd_ )
        {
            return;
        }
        const std::size_t thenEnd = branchEnd( close + 1 );
        if( t == Test::Null )
        {
            guards_.push_back( { close + 1, thenEnd } );   // if( !preloaded ) { read } — the read runs only when nothing was handed in
            return;
        }
        if( isW( thenEnd + 1, "else" ) )
        {
            guards_.push_back( { thenEnd + 2, branchEnd( thenEnd + 2 ) } );   // if( preloaded ) use; else read
        }
        else if( spansWord( close + 1, thenEnd, kReturns ) )
        {
            guards_.push_back( { thenEnd + 1, blockEnd( thenEnd + 1 ) } );   // a memo hit or a preloaded value returns early
        }
    }

    // ── primitives and calls ───────────────────────────────────────────────────────────────────────────────────────────

    // The first token of the postfix chain that ends at `e` (`a.b[ i ]->c( x )` ends at `)`).
    std::size_t chainStart( std::size_t e ) const noexcept
    {
        std::size_t j = e;
        while( true )
        {
            if( isP( j, ")" ) || isP( j, "]" ) )
            {
                int depth = 0;
                for( ; j > 0; --j )
                {
                    depth += isP( j, ")" ) || isP( j, "]" ) ? 1 : 0;
                    depth -= isP( j, "(" ) || isP( j, "[" ) ? 1 : 0;
                    if( depth == 0 )
                    {
                        break;
                    }
                }
                if( j > 0 && isId( j - 1 ) )
                {
                    --j;
                }
            }
            if( j >= 2 && ( isP( j - 1, "." ) || isP( j - 1, "->" ) || isP( j - 1, "::" ) ) )
            {
                j -= 2;
                continue;
            }
            return j;
        }
    }

    void primSite( std::size_t k, std::uint8_t row, const std::vector<ds::ArgRange>& args )
    {
        const PrimRow& r = kPrimTable[row];
        Deriv          d;
        for( std::size_t i = 0; i < args.size(); ++i )
        {
            if( !args[i].empty() && ( r.inputs == 0xFF || ( i < 8 && ( r.inputs >> i & 1u ) != 0 ) ) )
            {
                const Deriv a = deriv( args[i].first, args[i].last );
                d.mask |= a.mask;
                d.partial = d.partial || a.partial;
            }
        }
        const bool         g   = guarded( k );
        const std::uint8_t bit = primBit( r.cls );
        if( g )
        {
            lf_.costlyG |= bit;
            lf_.costInG |= d.mask;
        }
        else
        {
            lf_.costlyU |= bit;
            lf_.costInU |= d.mask;
            lf_.costInPartial = lf_.costInPartial || d.partial;
        }
        if( lf_.primRow == kNoPrim || ( guardedPrim_ && !g ) )
        {
            lf_.primRow  = row;
            lf_.primByte = toks_[k].begin;
            guardedPrim_ = g;
        }
    }
    bool guardedPrim_ = false;

    std::vector<ds::ArgRange> argsAt( std::size_t open ) const
    {
        const std::size_t close = ds::matchClose( src_, toks_, open );
        return close < toks_.size() ? ds::splitArgs( src_, toks_, open, close ) : std::vector<ds::ArgRange>{};
    }

    // A table spelling written bare, or under std:: / :: / fs::, is the primitive even when the tree declares a function of
    // that name (a vendored C API's prototype is an in-repo symbol); under any other qualifier it is the primitive only when
    // no in-repo callable carries the name (else it is a call fact to the project's own function).
    bool qualifiedOk( std::size_t k, bool inRepo ) const noexcept
    {
        if( k > 0 && ( isP( k - 1, "." ) || isP( k - 1, "->" ) ) )
        {
            return false;
        }
        if( k > 0 && isP( k - 1, "::" ) )
        {
            if( k < 2 || !isId( k - 2 ) || isKeyword( text( k - 2 ) ) )
            {
                return true;   // ::fopen, return ::popen( … )
            }
            const std::string_view q = text( k - 2 );
            return q == "std" || q == "filesystem" || q == "fs" || !inRepo;
        }
        return true;
    }

    // true when token k is a costly primitive (its site recorded): it is then no call fact.
    bool primitive( std::size_t k )
    {
        const std::string_view w = text( k );
        if( w == "open" && k >= 2 && ( isP( k - 1, "." ) || isP( k - 1, "->" ) ) && isP( k + 1, "(" ) && isId( k - 2 ) )
        {
            if( const Local* l = local( text( k - 2 ) ); l != nullptr && l->stream )
            {
                std::vector<ds::ArgRange> a = argsAt( k + 1 );
                a.resize( std::min<std::size_t>( a.size(), 1 ) );
                primSite( k, primRowOf( "ifstream" ), a );
                return true;
            }
            return false;
        }
        const std::uint8_t row = primRowOf( w );
        if( row == kNoPrim || !qualifiedOk( k, nameIds_.contains( w ) ) )
        {
            return false;
        }
        const PrimRow& r = kPrimTable[row];
        if( r.form == PrimForm::Call && isP( k + 1, "(" ) )
        {
            primSite( k, row, argsAt( k + 1 ) );
            return true;
        }
        else if( r.form == PrimForm::Construct )
        {
            const std::size_t open = isP( k + 1, "(" ) || isP( k + 1, "{" ) ? k + 1 : ( isId( k + 1 ) && ( isP( k + 2, "(" ) || isP( k + 2, "{" ) ) ? k + 2 : 0 );
            if( open != 0 && !isP( open + 1, ")" ) && !isP( open + 1, "}" ) )
            {
                primSite( k, row, argsAt( open ) );
                return true;
            }
        }
        else if( r.form == PrimForm::PatternLast && isP( k + 1, "(" ) )
        {
            const std::vector<ds::ArgRange> a = argsAt( k + 1 );
            if( !a.empty() && !a.back().empty() && a.back().first == a.back().last && toks_[a.back().first].kind == ds::TokKind::String )
            {
                primSite( k, row, {} );
                return true;
            }
        }
        return false;
    }

    std::uint16_t argRecordOf( std::size_t a, std::size_t b )
    {
        const Deriv d = deriv( a, b );
        ArgClass    c = ArgClass::Unread;
        if( a == b && isId( a ) )
        {
            const int j = paramIndex( text( a ) );
            if( j >= 0 && j < kMaxParams && local( text( a ) ) == nullptr )
            {
                c = ArgClass::Param;
                lf_.passMask |= std::uint8_t( 1u << j );
            }
        }
        if( c == ArgClass::Unread )
        {
            bool lit = true;
            for( std::size_t k = a; k <= b && lit; ++k )
            {
                const ds::TokKind kind = toks_[k].kind;
                lit = kind == ds::TokKind::String || kind == ds::TokKind::Number || kind == ds::TokKind::Char || isW( k, "true" ) || isW( k, "false" )
                   || isW( k, "nullptr" ) || isP( k, "-" ) || ( isId( k ) && isConstOrTypeName( text( k ) ) && !isMemberSpelling( text( k ) ) ) || isP( k, "::" );
            }
            c = lit ? ArgClass::Literal : ArgClass::Unread;
        }
        return argRecord( d.mask, c, d.other || d.partial );
    }

    void callFact( std::size_t k )
    {
        const std::string_view w  = text( k );
        const auto             id = nameIds_.find( w );
        if( id == nameIds_.end() || paramIndex( w ) >= 0 || local( w ) != nullptr )
        {
            return;
        }
        std::size_t open = k + 1;
        if( isP( open, "<" ) )   // f<T>( ... )
        {
            int depth = 0;
            for( std::size_t j = open; j < toks_.size() && j < open + 64; ++j )
            {
                depth += isP( j, "<" ) ? 1 : isP( j, ">" ) ? -1 : isP( j, ">>" ) ? -2 : 0;
                if( isP( j, ";" ) || isP( j, "{" ) || isP( j, ")" ) )
                {
                    return;
                }
                if( depth <= 0 )
                {
                    open = j + 1;
                    break;
                }
            }
        }
        if( !isP( open, "(" ) )
        {
            return;
        }
        if( k > 0 )
        {
            if( isP( k - 1, "~" ) || isW( k - 1, "operator" ) )
            {
                return;
            }
            if( isP( k - 1, "::" ) && k >= 2 && isW( k - 2, "std" ) )
            {
                return;
            }
            if( isId( k - 1 ) && !isKeyword( text( k - 1 ) ) && text( k - 1 ) != "this" )
            {
                return;   // `Type name( args )`: a declaration, not a call
            }
        }
        const bool                      recv = k >= 2 && ( isP( k - 1, "." ) || isP( k - 1, "->" ) );
        const std::vector<ds::ArgRange> args = argsAt( open );
        CallFact                        c{};
        c.arg[0] = c.arg[1] = c.arg[2] = argRecord( 0, ArgClass::NoArgument, false );
        c.callee        = id->second;
        c.byte          = toks_[k].begin;
        c.loop          = kNoLoop;
        std::size_t slot = 0;
        if( recv )
        {
            c.loop |= kFactReceiver;
            c.arg[slot++] = argRecordOf( chainStart( k - 2 ), k - 2 );
        }
        for( const ds::ArgRange& a : args )
        {
            if( slot >= kArgSlots )
            {
                c.loop |= kFactOverflow;
                break;
            }
            c.arg[slot++] = a.empty() ? argRecord( 0, ArgClass::Literal, false ) : argRecordOf( a.first, a.last );
        }
        if( guarded( k ) )
        {
            c.loop |= kFactGuarded;
            ++counts_.guardedFacts;
        }
        counts_.overflow += ( c.loop & kFactOverflow ) != 0 ? 1u : 0u;
        facts_.push_back( c );
    }

    void incDec( std::size_t k )
    {
        if( isId( k + 1 ) )
        {
            writeRoot( k + 1, k + 1, Deriv{} );
        }
        else if( k > 0 && ( isId( k - 1 ) || isP( k - 1, "]" ) || isP( k - 1, ")" ) ) )
        {
            const std::size_t s = chainStart( k - 1 );
            writeRoot( s, s, Deriv{} );
        }
    }

    void mutatorCall( std::size_t k )
    {
        if( k >= 2 && ( isP( k - 1, "." ) || isP( k - 1, "->" ) ) && isP( k + 1, "(" ) && rw::isOneOf( text( k ), kMutators ) )
        {
            const std::size_t s = chainStart( k - 2 );
            writeRoot( s, s, Deriv{} );
            if( isId( s ) )
            {
                if( Local* l = local( text( s ) ) )
                {
                    const Deriv d = deriv( k + 2, ds::matchClose( src_, toks_, k + 1 ) - 1 );
                    l->mask |= d.mask;   // v.push_back( x ): v now holds x
                    l->other = l->other || d.other;
                }
            }
        }
    }

    void lambdaParams( std::size_t k )
    {
        const std::size_t cap = ds::matchClose( src_, toks_, k );
        if( cap >= toks_.size() || !isP( cap + 1, "(" ) )
        {
            return;
        }
        const std::size_t close = ds::matchClose( src_, toks_, cap + 1 );
        for( const ds::ArgRange& a : ds::splitArgs( src_, toks_, cap + 1, close ) )
        {
            if( !a.empty() && isId( a.last ) && a.last > a.first )
            {
                declare( text( a.last ), Deriv{ 0, true, false }, false, false );   // whoever calls the lambda picks it
            }
        }
    }

    void walk( std::size_t b0, std::size_t b1 )
    {
        bool        atStmt     = true;
        std::size_t headerClose = SIZE_MAX;
        std::size_t hole       = 0;
        for( std::size_t k = b0; k < b1; ++k )
        {
            while( hole < holes_->size() && ( *holes_ )[hole].second < k )
            {
                ++hole;
            }
            if( hole < holes_->size() && k >= ( *holes_ )[hole].first && k <= ( *holes_ )[hole].second )
            {
                k      = ( *holes_ )[hole].second;
                atStmt = true;
                continue;
            }
            const bool stmt = atStmt;
            atStmt          = false;
            if( k == headerClose )
            {
                atStmt      = true;
                headerClose = SIZE_MAX;
                continue;
            }
            if( toks_[k].kind == ds::TokKind::Punct )
            {
                const std::string_view p = text( k );
                if( p == ";" || p == "{" || p == "}" )
                {
                    atStmt = true;
                    continue;
                }
                if( p == "++" || p == "--" )
                {
                    incDec( k );
                }
                if( lambdaIntro( k ) )
                {
                    lambdaParams( k );
                }
                continue;
            }
            if( toks_[k].kind != ds::TokKind::Ident )
            {
                continue;
            }
            const std::string_view w = text( k );
            if( stmt )
            {
                if( ( w == "for" || w == "if" || w == "while" || w == "switch" ) && isP( k + 1, "(" ) )
                {
                    const std::size_t close = ds::matchClose( src_, toks_, k + 1 );
                    if( close < b1 )
                    {
                        header( k, k + 1, close );
                        if( w == "if" )
                        {
                            ifGuard( k + 1, close );
                        }
                        headerClose = close;
                    }
                }
                else if( w == "else" || w == "do" || w == "try" )
                {
                    atStmt = true;
                }
                else if( w == "static" || w == "thread_local" )
                {
                    const std::size_t e = stmtEnd( k );
                    guards_.push_back( { k, e } );   // a function-local static: initialized once
                    statement( k + 1, std::min( e, b1 ), true );
                }
                else
                {
                    statement( k, std::min( stmtEnd( k ), b1 ), false );
                }
            }
            if( w == "call_once" && isP( k + 1, "(" ) )
            {
                guards_.push_back( { k + 1, ds::matchClose( src_, toks_, k + 1 ) } );
            }
            mutatorCall( k );
            if( !primitive( k ) )
            {
                callFact( k );
            }
        }
    }
};

// ─── the tree driver: every scanned C/C++ function, then bind and pass ────────────────────────────────────────────────

// The module's own phase timer (the dump's reach-cost line): lap() is the ms since the previous lap, or since construction.
struct PhaseClock
{
    std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now();
    double lap()
    {
        const auto now = std::chrono::steady_clock::now();
        const std::chrono::duration<double, std::milli> ms = now - last;
        last = now;
        return ms.count();
    }
};

// `keepFile( f )`: a C/C++ file the qd snapshot reads (the caller's baseline and scan filter). `readFile( f )`: its bytes.
template <class Keep, class Read>
inline ReachTree buildReachCpp( const IngestResult& ing, const Graph& g, Keep keepFile, Read readFile )
{
    ReachTree   t;
    PhaseClock  clock;
    const std::size_t N = ing.symbols.size();
    t.sums.assign( N, ReachSummary{} );
    t.localOf.assign( N, UINT32_MAX );
    t.primSpellings = kPrimSpellings;
    std::vector<std::vector<NodeId>> byFile( ing.files.size() );
    for( NodeId i = 0; i < N; ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && s.endByte > s.sigStartByte && s.fileId < byFile.size() )
        {
            byFile[s.fileId].push_back( i );
        }
    }
    std::vector<char> keep( ing.files.size(), 0 );
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        keep[f] = !byFile[f].empty() && keepFile( f ) ? 1 : 0;
    }
    HashMap<std::string_view, std::uint32_t> nameIds;
    nameIds.reserve( N / 2 + 16 );
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        for( NodeId i : byFile[f] )
        {
            if( !keep[f] )
            {
                break;
            }
            const std::string& name = ing.symbols[i].name;
            if( !name.empty() && nameIds.emplace( std::string_view( name ), std::uint32_t( t.names.size() ) ).second )
            {
                t.names.push_back( name );
            }
        }
    }
    t.paramOff.push_back( 0 );
    std::vector<std::string_view> paramNames;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( !keep[f] )
        {
            continue;
        }
        ++t.counts.files;
        const std::optional<std::string> bytes = readFile( f );
        if( !bytes )
        {
            ++t.counts.filesUnread;
            continue;
        }
        const std::string_view     src  = *bytes;
        const std::vector<ds::Tok> toks = ds::lexCpp( src );
        std::vector<NodeId>        fns  = byFile[f];
        std::sort( fns.begin(), fns.end(), [ & ]( NodeId a, NodeId b )
        {
            const Symbol& x = ing.symbols[a];
            const Symbol& y = ing.symbols[b];
            return x.sigStartByte != y.sigStartByte ? x.sigStartByte < y.sigStartByte : x.endByte != y.endByte ? x.endByte > y.endByte : a < b;
        } );
        const auto tokAt = [ & ]( std::uint32_t byte )
        {
            return std::size_t( std::lower_bound( toks.begin(), toks.end(), byte, []( const ds::Tok& tk, std::uint32_t b ) { return tk.begin < b; } ) - toks.begin() );
        };
        for( std::size_t fi = 0; fi < fns.size(); ++fi )
        {
            const Symbol& s = ing.symbols[ fns[fi] ];
            if( s.endByte > src.size() )
            {
                continue;
            }
            std::vector<std::pair<std::size_t, std::size_t>> holes;
            std::uint32_t                                    lastEnd = 0;
            for( std::size_t fj = fi + 1; fj < fns.size() && ing.symbols[ fns[fj] ].sigStartByte < s.endByte; ++fj )
            {
                const Symbol& n = ing.symbols[ fns[fj] ];
                const bool inside = n.endByte <= s.endByte && ( n.sigStartByte > s.sigStartByte || n.endByte < s.endByte );
                if( inside && n.sigStartByte >= lastEnd )
                {
                    const std::size_t h1 = tokAt( n.endByte );
                    holes.push_back( { tokAt( n.sigStartByte ), h1 > 0 ? h1 - 1 : 0 } );
                    lastEnd = n.endByte;
                }
            }
            LocalFacts lf;
            lf.fn        = fns[fi];
            lf.factBegin = std::uint32_t( t.facts.size() );
            paramNames.clear();
            FnReader reader( src, toks, nameIds, lf, t.facts, paramNames, t.counts );
            if( !reader.read( s.name, tokAt( s.sigStartByte ), tokAt( s.endByte ), holes ) )
            {
                t.facts.resize( lf.factBegin );
                ++t.counts.fnsNoBody;
                continue;
            }
            lf.factEnd = std::uint32_t( t.facts.size() );
            for( std::string_view p : paramNames )
            {
                t.paramText.emplace_back( p );
            }
            t.paramOff.push_back( std::uint32_t( t.paramText.size() ) );
            t.localOf[ lf.fn ] = std::uint32_t( t.local.size() );
            t.local.push_back( std::move( lf ) );
        }
    }
    t.counts.fns   = t.local.size();
    t.counts.facts = t.facts.size();
    t.counts.scanMs = clock.lap();
    bindCalls( t, ing, g );
    t.counts.bindMs = clock.lap();
    runPass( t, N );
    t.counts.passMs = clock.lap();
    return t;
}

// RW_REACH_DUMP=<path> appends one dump per snapshot computed ("-" writes it to stderr). Nothing reaches stdout.
template <class Keep, class Read>
inline void dumpTreeCpp( const IngestResult& ing, const Graph& g, std::string_view root, std::string_view path, Keep keepFile, Read readFile )
{
    const ReachTree t = buildReachCpp( ing, g, keepFile, readFile );
    if( path == "-" )
    {
        dumpReach( t, ing, root, stderr );
        return;
    }
    OwnedFile out = openOwnedFile( std::string( path ).c_str(), "ab" );
    if( !out )
    {
        rw::emitTo( stderr, "ripwire: RW_REACH_DUMP: cannot open {} for append; no reach dump written\n", path );
        return;
    }
    dumpReach( t, ing, root, out.file );
    if( !out.close() )
    {
        rw::emitTo( stderr, "ripwire: RW_REACH_DUMP: closing {} failed; the reach dump may be incomplete\n", path );
    }
}

}   // namespace rw::reach::cpp
