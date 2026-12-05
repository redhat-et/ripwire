// GPU-STRING-BIND (lane gpu-string-bind, audit r1204 HIGH-1; gate test/gpustringbindcheck.sh): a GPU kernel the host binds by
// its STRING name. Metal has no call from host to kernel: the host builds the kernel's name as a string
// (`snprintf( base, 256, "kernel_norm_%s", t )`, a literal handed to newFunctionWithName: / a get_kernel wrapper) and the shader
// source exports the name (`template [[host_name("kernel_norm_f32")]] kernel kernel_norm_t kernel_norm_impl<float>;`, a macro
// that wraps that line, or the kernel function's own name). The same thing as the Python/JS name-key lookup (valuerefindex.h
// PatternIndex): a name template with a literal side, matched against the names definitions are known by. So the facts are
// RefRole::Pattern records with a `k` scope and PatternIndex answers for them; this header owns the vocabulary both sides share
// (ingest_kernelnames.h writes the records) and the table that says which definitions a host string can name.
//
// What a row built from this MEANS: the string FITS a name the kernel is exported under, from a file whose directory holds the
// kernel's file. What it does NOT mean: no call, never proven — the hole's runtime values are unknown, a string that fits may
// never reach the shader library, and a name assembled from pieces (`name += "softmax_"`) or passed through a variable records
// no site at all. Hedged rows only: never in a count=, never an edge, never PageRank mass (graph.h skips RefRole::Pattern).
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "langfacts.h"          // langFacts( l ).api.mark: the C family the records are read in
#include "model.h"
#include "resolve.h"            // includerDir: a repo-relative path's directory
#include "infra/sortutil.h"    // sortutil::binarySearch / equalRange: the house ordered searches (searchcallcheck)
#include "infra/namesplit.h"   // namesplit::isIdentChar / isIdentStart: the one ASCII identifier pair

namespace rw
{

// The record kinds, Reference::qualifier of a RefRole::Pattern record. The first character is the scope PatternIndex and
// NameKeyHops read (valuerefindex.h scopeOf): `k` = a kernel-name record, never one of the Python/JS template scopes.
inline constexpr char             kKernelNameScope       = 'k';
inline constexpr std::string_view kKernelSiteTemplate    = "ks";   // host: a printf identifier template. name = the literal, fieldName = its prefix, composeRel = its suffix, recvVar = the function's identifier literals before it, comma-joined
inline constexpr std::string_view kKernelSiteExact       = "ke";   // host: a whole identifier literal in a value position. name = the literal
inline constexpr std::string_view kKernelExportAlias     = "ka";   // shader: [[host_name( NAME )]] … impl. name = NAME (`pre*suf` with a stringized hole), fieldName = impl
inline constexpr std::string_view kKernelExportMacroUse  = "kb";   // shader: M( "lit" #x, impl, … ). name = `lit*`, fieldName = impl, recvVar = M; counts only when M is a `km`
inline constexpr std::string_view kKernelExportMacroDef  = "km";   // shader: #define M( name, func, … ) … [[host_name( name )]] … func<…>. name = M
inline constexpr std::string_view kKernelExportSelf      = "kd";   // shader: `kernel void K(` / `[[kernel]] void K(`. name = K

// The literal floor: a template's identifier prefix, and a whole-identifier literal, under this many characters name nothing
// (`"ker%s"`, `"v_"`): the same idea as ingest_valuerefs.h kVrPatternMinLiteral, set wider because a C string is not a lookup.
inline constexpr std::size_t kKernelNameMinLiteral = 6;

// The languages the records are read in: the C family whose files hold both the shader sources (Metal rides the C++ grammar)
// and their hosts. Language-neutral inside the family; a host in another language (Swift, Python bindings) records nothing.
// The family is read off the LangFacts column that already names it (api.mark HeaderFile: C, C++, Objective-C), not a
// Lang:: compare (test/langidentity/ratchet.tsv).
inline constexpr bool kernelNameLang( Lang l ) noexcept
{
    return langFacts( l ).api.mark == ApiMark::HeaderFile;
}

// One printf conversion at s[at] == '%': the index one past it, or `at` when it is no conversion this reading knows (`%%`, a
// `*` width, a positional `%1$s`): the literal is then no identifier template.
inline constexpr std::size_t kernelNameConversionEnd( std::string_view s, std::size_t at ) noexcept
{
    std::size_t i = at + 1;
    while( i < s.size() && ( s[i] == '-' || s[i] == '0' || s[i] == '.' || ( s[i] >= '1' && s[i] <= '9' ) ) )
    {
        ++i;
    }
    while( i < s.size() && ( s[i] == 'l' || s[i] == 'h' || s[i] == 'z' || s[i] == 'j' || s[i] == 't' ) )
    {
        ++i;
    }
    const bool conv = i < s.size() && ( s[i] == 's' || s[i] == 'd' || s[i] == 'i' || s[i] == 'u' || s[i] == 'x' || s[i] == 'X' || s[i] == 'c' || s[i] == '@' );
    return conv ? i + 1 : at;
}

// The literal runs of an identifier template, in order: `kernel_mul_%s_%s%s` → { "kernel_mul_", "_", "", "" }. The first is
// the prefix and the last the suffix (either may be empty). Empty result: `s` holds something that is neither an identifier
// character nor a conversion — not an identifier template.
inline std::vector<std::string_view> kernelNameSegments( std::string_view s )
{
    std::vector<std::string_view> out;
    std::size_t                   from = 0;
    for( std::size_t i = 0; i < s.size(); )
    {
        if( s[i] == '%' )
        {
            const std::size_t end = kernelNameConversionEnd( s, i );
            if( end == i )
            {
                return {};
            }
            out.push_back( s.substr( from, i - from ) );
            from = end;
            i    = end;
        }
        else if( namesplit::isIdentChar( s[i] ) )
        {
            ++i;
        }
        else
        {
            return {};
        }
    }
    out.push_back( s.substr( from ) );
    return out;
}

// Does the printf identifier template `tmpl` fit the whole name `name`? Literal characters as written; a hole may be empty
// (`"kernel_norm_f32%s"` with an empty suffix argument IS kernel_norm_f32), except an integer hole (%d %i %u), which takes one
// or more digits: `"kernel_tri_%s_%d"` is kernel_tri_f32_0 and never kernel_tri_f32_f16. One pass over the template with the
// set of name positions reached so far: no backtracking, O( |tmpl| x |name| ).
inline bool kernelTemplateFitsName( std::string_view tmpl, std::string_view name )
{
    if( kernelNameSegments( tmpl ).size() < 2 )
    {
        return false;   // no hole, or not an identifier template
    }
    const std::size_t n = name.size();
    std::vector<char> at( n + 1, 0 ), next;
    at[0] = 1;
    for( std::size_t i = 0; i < tmpl.size(); )
    {
        next.assign( n + 1, 0 );
        if( tmpl[i] == '%' )
        {
            const std::size_t end    = kernelNameConversionEnd( tmpl, i );
            const char        conv   = tmpl[ end - 1 ];
            const bool        digits = conv == 'd' || conv == 'i' || conv == 'u';
            for( std::size_t p = 0; p <= n; ++p )
            {
                if( at[p] == 0 )
                {
                    continue;
                }
                if( !digits )
                {
                    std::fill( next.begin() + std::ptrdiff_t( p ), next.end(), char( 1 ) );   // any run, the empty one included
                    break;
                }
                for( std::size_t q = p; q < n && name[q] >= '0' && name[q] <= '9'; ++q )
                {
                    next[ q + 1 ] = 1;
                }
            }
            i = end;
        }
        else
        {
            for( std::size_t p = 0; p < n; ++p )
            {
                if( at[p] != 0 && name[p] == tmpl[i] )
                {
                    next[ p + 1 ] = 1;
                }
            }
            ++i;
        }
        at.swap( next );
    }
    return at[n] != 0;
}

// kernelTemplateFillsName's two halves. The literals of a comma-joined list:
inline std::vector<std::string_view> kernelFillLiterals( std::string_view fills )
{
    std::vector<std::string_view> lits;
    for( std::size_t from = 0; from <= fills.size(); )
    {
        const std::size_t comma = std::min( fills.find( ',', from ), fills.size() );
        if( comma > from )
        {
            lits.push_back( fills.substr( from, comma - from ) );
        }
        from = comma + 1;
    }
    return lits;
}
// One hole entered at name position p, reached plain and/or filled: every run it can take (an integer hole one or more
// digits, any other hole any run, the empty one included) keeps both flags; a run that is exactly one of `lits` is filled.
struct KernelFillSets
{
    std::vector<char> plain, filled;
};
inline void kernelFillAcrossHole( std::string_view name, std::size_t p, bool digits, const std::vector<std::string_view>& lits, const KernelFillSets& at, KernelFillSets& next )
{
    for( std::size_t q = digits ? p + 1 : p; q <= name.size(); ++q )
    {
        if( digits && ( name[ q - 1 ] < '0' || name[ q - 1 ] > '9' ) )
        {
            break;
        }
        next.plain[q]  = char( next.plain[q] | at.plain[p] );
        next.filled[q] = char( next.filled[q] | at.filled[p] );
    }
    for( const std::string_view lit : lits )
    {
        if( !digits && name.substr( p ).starts_with( lit ) )
        {
            next.filled[ p + lit.size() ] = 1;
        }
    }
}
// The same fit with evidence: does the template fit `name` with at least one non-integer hole filled by one of `fills`
// (comma-joined identifier literals written in the site's own function before it: `op_str = "add_id"`)? Two position
// sets, without and with a filled hole.
inline bool kernelTemplateFillsName( std::string_view tmpl, std::string_view name, std::string_view fills )
{
    if( fills.empty() || kernelNameSegments( tmpl ).size() < 2 )
    {
        return false;
    }
    const std::vector<std::string_view> lits = kernelFillLiterals( fills );
    const std::size_t                   n    = name.size();
    KernelFillSets at{ std::vector<char>( n + 1, 0 ), std::vector<char>( n + 1, 0 ) };
    at.plain[0] = 1;
    for( std::size_t i = 0; i < tmpl.size(); )
    {
        KernelFillSets    next{ std::vector<char>( n + 1, 0 ), std::vector<char>( n + 1, 0 ) };
        const bool        hole = tmpl[i] == '%';
        const std::size_t end  = hole ? kernelNameConversionEnd( tmpl, i ) : i + 1;
        const char        conv = tmpl[ end - 1 ];
        for( std::size_t p = 0; p <= n; ++p )
        {
            if( at.plain[p] == 0 && at.filled[p] == 0 )
            {
                continue;
            }
            if( hole )
            {
                kernelFillAcrossHole( name, p, conv == 'd' || conv == 'i' || conv == 'u', lits, at, next );
            }
            else if( p < n && name[p] == tmpl[i] )
            {
                next.plain[ p + 1 ]  = at.plain[p];
                next.filled[ p + 1 ] = at.filled[p];
            }
        }
        at = std::move( next );
        i  = end;
    }
    return at.filled[n] != 0;
}

// Is directory `host` the directory `kernel` or one of its ancestors? (directories as resolve.h includerDir gives them: "" = the root)
inline bool kernelNameDirHolds( std::string_view host, std::string_view kernel ) noexcept
{
    return host.empty() || kernel == host || ( kernel.size() > host.size() && kernel.starts_with( host ) && kernel[ host.size() ] == '/' );
}

inline bool isKernelNameSite( const Reference& r ) noexcept
{
    const std::string_view q = r.qualifier;
    return r.role == RefRole::Pattern && ( q == kKernelSiteTemplate || q == kKernelSiteExact );
}

// Does a host literal fit an exported name? `exact`: the literal is a whole identifier (`ke`), else a printf identifier template
// (`ks`, `litPrefix` its literal prefix). `exported` is a whole name, or `pre*suf` when the export line stringizes a macro
// parameter into it. One copy: the ingest prune (ingest_kernelnames.h) and KernelNameTable::reaches agree by construction.
inline bool kernelSiteFitsExport( bool exact, std::string_view lit, std::string_view litPrefix, std::string_view exported )
{
    const std::size_t star = exported.find( '*' );
    if( star == std::string_view::npos )
    {
        return exact ? lit == exported : kernelTemplateFitsName( lit, exported );
    }
    const std::string_view pre = exported.substr( 0, star );
    const std::string_view suf = exported.substr( star + 1 );
    if( exact )
    {
        return lit.size() > pre.size() + suf.size() && lit.starts_with( pre ) && lit.ends_with( suf );
    }
    // two templates: their literal prefixes must agree as far as both are written
    return litPrefix.starts_with( pre ) || pre.starts_with( litPrefix );
}

// The names the tree's kernels are exported under, and which host string can name which definition. Built from the `k`
// records of one IngestResult; a tree with no host site never builds it (PatternIndex).
class KernelNameTable
{
public:
    explicit KernelNameTable( const IngestResult& ing ) : m_ing( ing )
    {
        struct Raw
        {
            std::string_view name;
            std::string_view impl;
            std::uint32_t    fileId;
            bool             self;
        };
        std::vector<Raw>              raws;
        std::vector<std::string_view> macros;      // the `km` macro names
        std::vector<const Reference*> macroUses;
        for( const Reference& r : ing.references )
        {
            const std::string_view q = r.qualifier;
            if( r.role != RefRole::Pattern || q.empty() || q[0] != kKernelNameScope )
            {
                continue;
            }
            if( q == kKernelExportAlias )
            {
                raws.push_back( Raw{ r.calleeName, r.fieldName(), r.fileId, false } );
            }
            else if( q == kKernelExportSelf )
            {
                raws.push_back( Raw{ r.calleeName, r.calleeName, r.fileId, true } );
            }
            else if( q == kKernelExportMacroDef )
            {
                macros.push_back( r.calleeName );
            }
            else if( q == kKernelExportMacroUse )
            {
                macroUses.push_back( &r );
            }
        }
        std::ranges::sort( macros );
        for( const Reference* r : macroUses )
        {
            if( sortutil::binarySearch( macros, std::string_view( r->recvVar ) ) )
            {
                raws.push_back( Raw{ r->calleeName, r->fieldName(), r->fileId, false } );
            }
        }
        // the implementing definitions, by name: one pass over the symbols, only for the names an export wrote
        std::vector<std::string_view> wanted;
        wanted.reserve( raws.size() );
        for( const Raw& x : raws )
        {
            wanted.push_back( x.impl );
        }
        std::ranges::sort( wanted );
        wanted.erase( std::ranges::unique( wanted ).begin(), wanted.end() );
        std::vector<std::pair<std::string_view, NodeId>> defs;   // (name, definition), sorted
        for( NodeId id = 0; id < ing.symbols.size(); ++id )
        {
            const Symbol& s = ing.symbols[id];
            if( kernelNameLang( s.lang ) && sortutil::binarySearch( wanted, std::string_view( s.name ) ) )
            {
                defs.emplace_back( std::string_view( s.name ), id );
            }
        }
        std::ranges::sort( defs );
        for( const Raw& x : raws )
        {
            const auto [ lo, hi ] = sortutil::equalRange( defs, x.impl, {}, &std::pair<std::string_view, NodeId>::first );
            // the definition the export line means: of the export's own file (a self export), else of its directory (the shader
            // source includes the header that defines it), else every definition of that name — the candidate count says so
            const std::string_view dir = includerDir( ing.files[ x.fileId ] );
            bool                   any = false;
            for( int pass = 0; pass < 3 && !any; ++pass )
            {
                if( pass >= 1 && x.self )
                {
                    break;   // a kernel's own name exports the definition in that file only
                }
                for( auto it = lo; it != hi; ++it )
                {
                    const std::uint32_t f    = ing.symbols[ it->second ].fileId;
                    const bool          inScope = pass == 0 ? f == x.fileId : pass == 1 ? includerDir( ing.files[f] ) == dir : true;
                    if( inScope )
                    {
                        m_exports.push_back( Export{ it->second, std::string( x.name ) } );
                        any = true;
                    }
                }
            }
        }
        std::ranges::sort( m_exports, [ ]( const Export& a, const Export& b ) { return a.impl != b.impl ? a.impl < b.impl : a.name < b.name; } );
        m_exports.erase( std::ranges::unique( m_exports, [ ]( const Export& a, const Export& b ) { return a.impl == b.impl && a.name == b.name; } ).begin(), m_exports.end() );
        // the listing rule's inputs, per kernel: the most literal characters any fitting site writes, and whether some template
        // site fits it with a hole filled by a literal of its own function (the sites are the few the ingest prune kept)
        m_best.assign( ing.symbols.size(), 0 );
        m_filled.assign( ing.symbols.size(), 0 );
        for( const Reference& r : ing.references )
        {
            if( !isKernelNameSite( r ) )
            {
                continue;
            }
            const std::uint32_t lit = std::uint32_t( siteLiteral( r ) );
            for( const Export& e : m_exports )
            {
                if( ( lit > m_best[ e.impl ] || m_filled[ e.impl ] == 0 ) && fitsExport( r, e ) )
                {
                    m_best[ e.impl ]   = std::max( m_best[ e.impl ], lit );
                    m_filled[ e.impl ] = m_filled[ e.impl ] != 0 || fillsExport( r, e ) ? 1 : 0;
                }
            }
        }
    }

    // Can host site `r` (a `ks` / `ke` record) name definition `s`? An exported name of s fits the string and the site's
    // directory holds s's file; and, because `"kernel_%s"` fits every kernel_ name, a TEMPLATE is listed only on evidence:
    //   - a hole filled by a string literal of the site's own function (`op_str = "add_id"` → kernel_add_id), or
    //   - when no template has that for s: it writes the most literal characters of every string that fits s.
    // A whole-name literal is always listed. The rule hides sites, so the legend says it (valuerefs.h kKernelNameDispatchLegend).
    bool reaches( const Reference& r, const Symbol& s ) const
    {
        const auto [ lo, hi ] = sortutil::equalRange( m_exports, s.id, {}, &Export::impl );   // empty: s is no kernel
        return std::any_of( lo, hi, [ & ]( const Export& e ) { return lists( r, e ); } );
    }
    // Does site `r` name any kernel at all? A string that lists under nothing is no site: no row on either side.
    bool reachesAny( const Reference& r ) const
    {
        return std::ranges::any_of( m_exports, [ & ]( const Export& e ) { return lists( r, e ); } );
    }

private:
    struct Export
    {
        NodeId      impl;
        std::string name;   // the exported name; `pre*suf` when the export line stringizes a macro parameter into it
    };
    // The literal characters a site writes: a whole identifier's length, a template's literal runs summed.
    static std::size_t siteLiteral( const Reference& r )
    {
        const std::string_view lit = r.calleeName;
        if( std::string_view( r.qualifier ) == kKernelSiteExact )
        {
            return lit.size();
        }
        std::size_t n = 0;
        for( const std::string_view seg : kernelNameSegments( lit ) )
        {
            n += seg.size();
        }
        return n;
    }
    // The listing rule for one exported name (reaches() has the contract).
    bool lists( const Reference& r, const Export& e ) const
    {
        if( !fitsExport( r, e ) )
        {
            return false;
        }
        if( std::string_view( r.qualifier ) == kKernelSiteExact )
        {
            return true;
        }
        return m_filled[ e.impl ] != 0 ? fillsExport( r, e ) : siteLiteral( r ) == m_best[ e.impl ];
    }
    // A template site whose hole one of its function's own literals fills, for a whole exported name (recvVar: the literals).
    static bool fillsExport( const Reference& r, const Export& e )
    {
        return std::string_view( r.qualifier ) == kKernelSiteTemplate && e.name.find( '*' ) == std::string::npos
            && kernelTemplateFillsName( r.calleeName, e.name, r.recvVar );
    }
    // The fit alone: the exported name fits the literal and the site's directory holds the kernel's file.
    bool fitsExport( const Reference& r, const Export& e ) const
    {
        return kernelNameDirHolds( includerDir( m_ing.files[ r.fileId ] ), includerDir( m_ing.files[ m_ing.symbols[ e.impl ].fileId ] ) )
            && kernelSiteFitsExport( std::string_view( r.qualifier ) == kKernelSiteExact, r.calleeName, r.fieldName(), e.name );
    }
    const IngestResult&        m_ing;
    std::vector<Export>        m_exports;   // sorted by ( impl, name ), distinct
    std::vector<std::uint32_t> m_best;      // per symbol: the most literal characters a fitting site writes (0 = no site fits)
    std::vector<std::uint8_t>  m_filled;    // per symbol: 1 = a template site fits it with a hole filled by its function's own literal
};

}   // namespace rw
