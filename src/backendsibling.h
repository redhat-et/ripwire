#pragma once
// BACKEND SIBLINGS — the same op implemented in another GPU/CPU backend (GPU first class, audit MEDIUM-7, lane G4;
// gate test/backendsiblingcheck.sh, fixture test/gpusibfix/).
//
// ML repos implement one op several times: mlx/backend/cuda/softmax.cu beside mlx/backend/metal/kernels/softmax.h
// beside mlx/backend/cpu/softmax.cpp; llama.cpp's ggml-cuda/softmax.cu beside ggml-metal/kernels/softmax.metal.
// --clones finds the shared helpers, never the kernels (the bodies are different languages of the same idea), so an
// agent that edits the CUDA softmax kernel was told nothing about the Metal one that plays the same role.
//
// THE RELATION, and why it is a HINT. Two function definitions are backend siblings when
//   - their files classify to DIFFERENT backends (backendOfPath: the extension .cu/.cuh/.hip/.metal first, else the
//     deepest directory component naming a backend: cuda, hip, rocm, metal, sycl, vulkan, opencl, cpu — whole, or as the
//     last '-'/'_' part, so ggml-cuda and ggml-cpu count and mlx's backend/no_cpu stub does not), AND
//   - they are KERNEL-KIND: a GPU-backend function only when its declaration text carries a kernel marker
//     (__global__, [[kernel]], Metal's `kernel void`, OpenCL's __kernel), a CPU-backend function always — but a pair
//     always holds at least one GPU kernel (two CPU functions are never siblings), AND
//   - via=name: their NORMALIZED OP NAMES are equal (opKeyOf: template arguments and qualifiers cut, lowercased, one
//     backend prefix such as kernel_/k_/cuda_ stripped, then type/backend suffixes such as _f32/_f16/_bf16/_kernel/_cuda
//     stripped repeatedly; a key under 3 bytes matches nothing), OR
//   - via=stem: the focus is a GPU kernel and the other FILE shares its stem (basename before the first '.') — a
//     file-level row with no sym=, emitted only for a file no via=name row already names.
// Nothing here is read off the parse beyond the definition's span: Metal parses on the C++ grammar with ERROR nodes
// (audit MEDIUM-5), so the marker is read from the source TEXT before the name, and the relation keys on names and
// paths. It is matched, never traced: no call, include or build edge says the two are the same op. The rows say how
// they were matched (via=) so a reader can weigh them.
//
// BYTE-IDENTITY: a tree with no function definition in a backend-classified file whose text carries a kernel marker
// gets no row and no attribute on any verb; a focus outside a backend file returns before any index is built.
#include "model.h"
#include "infra/emit.h"       // rw::emitTo — the --situ block
#include "infra/ownedfile.h"
#include "infra/sortutil.h"   // svLess — string_view order without libstdc++'s length subtraction (#344)

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace rw::backendsib
{

enum class Backend : std::uint8_t
{
    None,
    Cuda,
    Hip,
    Metal,
    Sycl,
    Vulkan,
    OpenCl,
    Cpu,
};

inline constexpr std::string_view backendName( Backend b ) noexcept
{
    switch( b )
    {
        case Backend::Cuda:   return "cuda";
        case Backend::Hip:    return "hip";
        case Backend::Metal:  return "metal";
        case Backend::Sycl:   return "sycl";
        case Backend::Vulkan: return "vulkan";
        case Backend::OpenCl: return "opencl";
        case Backend::Cpu:    return "cpu";
        case Backend::None:   break;
    }
    return "";
}

struct BackendToken
{
    std::string_view token;
    Backend          backend;
};

inline constexpr BackendToken kBackendDirTokens[] = {
    { "cuda", Backend::Cuda },     { "hip", Backend::Hip },       { "rocm", Backend::Hip },     { "metal", Backend::Metal },
    { "sycl", Backend::Sycl },     { "vulkan", Backend::Vulkan }, { "opencl", Backend::OpenCl }, { "cpu", Backend::Cpu },
};

inline constexpr std::size_t kOpKeyMinBytes   = 3;      // a shorter normalized name (an op, fn or a bare type tag) names no op
inline constexpr std::size_t kSiblingRowCap   = 8;      // rows printed per focus; siblings= on the root is the whole count
inline constexpr std::size_t kMarkerWindowCap = 1024;   // bytes of declaration text read before the name for the marker

inline char lowerAscii( char c ) noexcept
{
    return ( c >= 'A' && c <= 'Z' ) ? char( c - 'A' + 'a' ) : c;
}

inline bool equalsLower( std::string_view s, std::string_view lowerToken ) noexcept
{
    if( s.size() != lowerToken.size() )
    {
        return false;
    }
    for( std::size_t i = 0; i < s.size(); ++i )
    {
        if( lowerAscii( s[i] ) != lowerToken[i] )
        {
            return false;
        }
    }
    return true;
}

inline Backend backendOfToken( std::string_view part ) noexcept
{
    for( const BackendToken& t : kBackendDirTokens )
    {
        if( equalsLower( part, t.token ) )
        {
            return t.backend;
        }
    }
    return Backend::None;
}

// One directory component: the whole of it, or its last '-'/'_' part (ggml-cuda, ggml-cpu). A component whose FIRST part
// is "no" (mlx's backend/no_cpu, the build-without stub) names the absence of that backend, so it classifies to none.
inline Backend backendOfComponent( std::string_view comp ) noexcept
{
    if( const Backend whole = backendOfToken( comp ); whole != Backend::None )
    {
        return whole;
    }
    const std::size_t cut = comp.find_last_of( "-_" );
    if( cut == std::string_view::npos )
    {
        return Backend::None;
    }
    const std::size_t firstCut = comp.find_first_of( "-_" );
    if( equalsLower( comp.substr( 0, firstCut ), "no" ) )
    {
        return Backend::None;
    }
    return backendOfToken( comp.substr( cut + 1 ) );
}

// `rel` is ROOT-RELATIVE: a backend-named directory above the crawl root says nothing about the tree.
inline Backend backendOfPath( std::string_view rel ) noexcept
{
    const std::size_t      slash = rel.rfind( '/' );
    const std::string_view base  = slash == std::string_view::npos ? rel : rel.substr( slash + 1 );
    const std::size_t      dot   = base.rfind( '.' );
    if( dot != std::string_view::npos )
    {
        const std::string_view ext = base.substr( dot );
        if( ext == ".cu" || ext == ".cuh" )
        {
            return Backend::Cuda;
        }
        if( ext == ".hip" )
        {
            return Backend::Hip;
        }
        if( ext == ".metal" )
        {
            return Backend::Metal;
        }
    }
    if( slash == std::string_view::npos )
    {
        return Backend::None;
    }
    std::string_view dirs = rel.substr( 0, slash );
    while( !dirs.empty() )   // deepest component first: the directory nearest the file decides
    {
        const std::size_t      cut  = dirs.rfind( '/' );
        const std::string_view comp = cut == std::string_view::npos ? dirs : dirs.substr( cut + 1 );
        if( const Backend b = backendOfComponent( comp ); b != Backend::None )
        {
            return b;
        }
        dirs = cut == std::string_view::npos ? std::string_view() : dirs.substr( 0, cut );
    }
    return Backend::None;
}

// The basename before its first '.', lowercased: softmax.cu, softmax.metal and softmax.cpp share "softmax".
inline std::string fileStem( std::string_view rel )
{
    const std::size_t      slash = rel.rfind( '/' );
    const std::string_view base  = slash == std::string_view::npos ? rel : rel.substr( slash + 1 );
    std::string            stem( base.substr( 0, base.find( '.' ) ) );
    std::transform( stem.begin(), stem.end(), stem.begin(), lowerAscii );
    return stem;
}

inline constexpr std::string_view kOpPrefixes[] = { "kernel_", "k_", "cuda_", "metal_", "hip_", "cpu_", "sycl_", "mtl_" };
inline constexpr std::string_view kOpSuffixes[] = { "_kernel", "_impl", "_f32",  "_f16", "_bf16", "_f64", "_i8",  "_i16", "_i32", "_i64",
                                                    "_u8",     "_u16",  "_u32",  "_u64", "_cuda", "_metal", "_hip", "_cpu", "_sycl" };

// The normalized op name, or "" when what is left is under kOpKeyMinBytes. One prefix comes off (the first in table
// order that applies); suffixes come off until none applies, so soft_max_f32_kernel and kernel_soft_max_f16 agree.
inline std::string opKeyOf( std::string_view name )
{
    name = name.substr( 0, name.find( '<' ) );
    if( const std::size_t q = name.find_last_of( ":." ); q != std::string_view::npos )
    {
        name = name.substr( q + 1 );
    }
    std::string key( name );
    std::transform( key.begin(), key.end(), key.begin(), lowerAscii );
    for( std::string_view p : kOpPrefixes )
    {
        if( key.size() > p.size() && key.starts_with( p ) )
        {
            key.erase( 0, p.size() );
            break;
        }
    }
    for( bool stripped = true; stripped; )
    {
        stripped = false;
        for( std::string_view s : kOpSuffixes )
        {
            if( key.size() > s.size() && key.ends_with( s ) )
            {
                key.resize( key.size() - s.size() );
                stripped = true;
            }
        }
    }
    return key.size() >= kOpKeyMinBytes ? key : std::string();
}

inline bool isIdentByte( char c ) noexcept
{
    return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '_';
}

// Does `text` hold `word` as a whole identifier at `at`?
inline bool wordAt( std::string_view text, std::size_t at, std::string_view word ) noexcept
{
    return text.substr( at, word.size() ) == word && ( at == 0 || !isIdentByte( text[at - 1] ) )
        && ( at + word.size() >= text.size() || !isIdentByte( text[at + word.size()] ) );
}

inline bool hasWord( std::string_view text, std::string_view word ) noexcept
{
    for( std::size_t at = text.find( word ); at != std::string_view::npos; at = text.find( word, at + 1 ) )
    {
        if( wordAt( text, at, word ) )
        {
            return true;
        }
    }
    return false;
}

// The kernel markers, read off the declaration text before the name: CUDA/HIP __global__, Metal [[kernel]] or the
// `kernel` qualifier followed by `void`, OpenCL __kernel. `kernel` alone is not a marker (a parameter, a type alias).
inline bool hasKernelMarker( std::string_view decl ) noexcept
{
    if( hasWord( decl, "__global__" ) || hasWord( decl, "__kernel" ) || decl.find( "[[kernel]]" ) != std::string_view::npos )
    {
        return true;
    }
    for( std::size_t at = decl.find( "kernel" ); at != std::string_view::npos; at = decl.find( "kernel", at + 1 ) )
    {
        if( !wordAt( decl, at, "kernel" ) )
        {
            continue;
        }
        std::size_t next = at + 6;
        while( next < decl.size() && ( decl[next] == ' ' || decl[next] == '\t' || decl[next] == '\n' || decl[next] == '\r' ) )
        {
            ++next;
        }
        if( wordAt( decl, next, "void" ) )
        {
            return true;
        }
    }
    return false;
}

// The declaration text a marker is read from: from the start of the line BEFORE the definition's first line up to the
// name (at most kMarkerWindowCap bytes). isGpuKernel drops // comments from it and then keeps only what follows its last
// ';', '{' or '}', so a previous statement's marker never counts.
inline std::size_t lineBegin( std::string_view file, std::size_t pos ) noexcept
{
    if( pos == 0 )
    {
        return 0;
    }
    const std::size_t nl = file.rfind( '\n', pos - 1 );
    return nl == std::string_view::npos ? 0 : nl + 1;
}

inline std::string_view markerWindow( std::string_view file, const Symbol& s ) noexcept
{
    const std::size_t start  = std::min<std::size_t>( s.sigStartByte, file.size() );
    const std::size_t stop   = std::min<std::size_t>( std::max( s.sigEndByte, s.sigStartByte ), file.size() );
    const std::size_t found  = file.substr( start, stop - start ).find( s.name );
    const std::size_t nameAt = found == std::string_view::npos ? stop : start + found;
    const std::size_t line   = lineBegin( file, start );
    std::size_t       from   = line == 0 ? 0 : lineBegin( file, line - 1 );
    if( nameAt - from > kMarkerWindowCap )
    {
        from = nameAt - kMarkerWindowCap;
    }
    return file.substr( from, nameAt - from );
}

// Reads each file at most once per answer and answers "is this definition a GPU kernel?". A file that cannot be read
// has no marker: the symbol is then not kernel-kind and pairs with nothing (a miss, never a false row).
class KernelProbe
{
public:
    explicit KernelProbe( const IngestResult& input ) : ing( input ) {}

    bool isGpuKernel( const Symbol& s )
    {
        const std::string& file = text( s.fileId );
        std::string        win( markerWindow( file, s ) );
        for( std::size_t c = win.find( "//" ); c != std::string::npos; c = win.find( "//" ) )
        {
            const std::size_t eol = win.find( '\n', c );
            win.erase( c, eol == std::string::npos ? std::string::npos : eol - c );
        }
        std::string_view decl( win );
        if( const std::size_t cut = decl.find_last_of( ";{}" ); cut != std::string_view::npos )
        {
            decl = decl.substr( cut + 1 );
        }
        return hasKernelMarker( decl );
    }

private:
    struct FileText
    {
        std::uint32_t fileId;
        std::string   body;
    };

    const std::string& text( std::uint32_t fileId )
    {
        for( const FileText& f : files )
        {
            if( f.fileId == fileId )
            {
                return f.body;
            }
        }
        std::string body;
        OwnedFile   in = openOwnedFile( diskPath( ing, fileId ).c_str(), "rb" );
        char        buf[ 4096 ];
        for( std::size_t n = 0; in && ( n = std::fread( buf, 1, sizeof( buf ), in.file ) ) > 0; )
        {
            body.append( buf, n );
        }
        files.push_back( FileText{ fileId, std::move( body ) } );
        return files.back().body;
    }

    const IngestResult&  ing;
    std::deque<FileText> files;   // a deque: a reference text() handed out stays valid while later files are appended
};

enum class Via : std::uint8_t
{
    Name,
    Stem,
};

inline constexpr std::string_view viaName( Via v ) noexcept
{
    return v == Via::Name ? "name" : "stem";
}

struct Sibling
{
    NodeId        sym     = kNoNode;   // kNoNode on a via=stem row: the FILE is the sibling
    std::uint32_t fileId  = 0;
    Backend       backend = Backend::None;
    Via           via     = Via::Name;
};

struct SiblingAnswer
{
    std::vector<Sibling> rows;    // at most kSiblingRowCap, in (via, backend, path, line) order
    std::size_t          total = 0;
};

inline bool isFunctionDef( const Symbol& s ) noexcept
{
    return ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && isDefinitionNotDeclaration( s );
}

// Every file's backend and stem, and every backend function definition's op key, sorted — built once per answer, and
// only once some focus is a function definition in a backend file (siblingIndexWanted), so a tree with no backend file
// never pays for it.
struct SiblingIndex
{
    struct Key
    {
        std::string key;
        NodeId      id;
    };
    std::vector<Backend>     backends;   // per file
    std::vector<std::string> stems;      // per file; empty for a file in no backend
    std::vector<Key>         keys;       // (key, id) ascending
};

template <typename PathRelFn>
inline SiblingIndex buildSiblingIndex( const IngestResult& ing, PathRelFn pathRel )
{
    SiblingIndex ix;
    ix.backends.assign( ing.files.size(), Backend::None );
    ix.stems.resize( ing.files.size() );
    for( std::uint32_t f = 0; f < ix.backends.size(); ++f )
    {
        ix.backends[f] = backendOfPath( pathRel( f ) );
        if( ix.backends[f] != Backend::None )
        {
            ix.stems[f] = fileStem( pathRel( f ) );
        }
    }
    for( NodeId i = 0; i < NodeId( ing.symbols.size() ); ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( ix.backends[s.fileId] == Backend::None || !isFunctionDef( s ) )
        {
            continue;
        }
        if( std::string key = opKeyOf( s.name ); !key.empty() )
        {
            ix.keys.push_back( SiblingIndex::Key{ std::move( key ), i } );
        }
    }
    std::sort( ix.keys.begin(), ix.keys.end(), []( const SiblingIndex::Key& a, const SiblingIndex::Key& b )
               { return a.key != b.key ? sortutil::svLess( a.key, b.key ) : a.id < b.id; } );
    return ix;
}

// Can `focus` have a sibling at all? The cheap test (a path, no file read) that decides whether an index is built.
template <typename PathRelFn>
inline bool siblingIndexWanted( const IngestResult& ing, NodeId focus, PathRelFn pathRel )
{
    const Symbol& f = ing.symbols[focus];
    return isFunctionDef( f ) && backendOfPath( pathRel( f.fileId ) ) != Backend::None;
}

// The siblings of one definition. `pathRel` maps a fileId to its ROOT-RELATIVE path (the spelling the rows print).
template <typename PathRelFn>
inline SiblingAnswer backendSiblingsOf( const IngestResult& ing, const SiblingIndex& ix, NodeId focus, PathRelFn pathRel, KernelProbe& probe )
{
    SiblingAnswer out;
    const Symbol& f  = ing.symbols[focus];
    const Backend fb = isFunctionDef( f ) && f.fileId < ix.backends.size() ? ix.backends[f.fileId] : Backend::None;
    if( fb == Backend::None )
    {
        return out;
    }
    const bool focusKernel = probe.isGpuKernel( f );
    if( !focusKernel && fb != Backend::Cpu )
    {
        return out;   // a host function in a GPU backend is nobody's sibling
    }
    const std::string    key = opKeyOf( f.name );
    std::vector<Sibling> rows;
    std::vector<char>    fileNamed( ing.files.size(), 0 );
    const auto           lo = std::lower_bound( ix.keys.begin(), ix.keys.end(), key,
                                                []( const SiblingIndex::Key& k, const std::string& v ) { return sortutil::svLess( k.key, v ); } );
    for( auto it = lo; !key.empty() && it != ix.keys.end() && it->key == key; ++it )
    {
        const Symbol& s  = ing.symbols[it->id];
        const Backend sb = ix.backends[s.fileId];
        if( it->id == focus || sb == fb )
        {
            continue;
        }
        // a CPU function pairs only with a GPU kernel; a GPU-backend function only when it is a kernel itself
        const bool kernelKind = sb == Backend::Cpu ? focusKernel : probe.isGpuKernel( s );
        if( kernelKind )
        {
            rows.push_back( Sibling{ it->id, s.fileId, sb, Via::Name } );
            fileNamed[s.fileId] = 1;
        }
    }
    const std::string& stem = ix.stems[f.fileId];
    for( std::uint32_t g = 0; focusKernel && stem.size() >= kOpKeyMinBytes && g < ix.backends.size(); ++g )
    {
        if( ix.backends[g] != Backend::None && ix.backends[g] != fb && !fileNamed[g] && ix.stems[g] == stem )
        {
            rows.push_back( Sibling{ kNoNode, g, ix.backends[g], Via::Stem } );
        }
    }
    std::sort( rows.begin(), rows.end(), [ & ]( const Sibling& a, const Sibling& b )
    {
        if( a.via != b.via )
        {
            return a.via < b.via;
        }
        if( a.backend != b.backend )
        {
            return sortutil::svLess( backendName( a.backend ), backendName( b.backend ) );
        }
        if( a.fileId != b.fileId )
        {
            return sortutil::svLess( pathRel( a.fileId ), pathRel( b.fileId ) );
        }
        const std::uint32_t la = a.sym == kNoNode ? 0 : ing.symbols[a.sym].line;
        const std::uint32_t lb = b.sym == kNoNode ? 0 : ing.symbols[b.sym].line;
        return la != lb ? la < lb : a.sym < b.sym;
    } );
    out.total = rows.size();
    if( rows.size() > kSiblingRowCap )
    {
        rows.resize( kSiblingRowCap );
    }
    out.rows = std::move( rows );
    return out;
}

// ── the --edit-check surface ──────────────────────────────────────────────────────────────────────────────────────
// Present-only: an answer with no sibling carries none of these bytes.
inline constexpr std::string_view kEditCheckSiblingLegend =
    "siblings=N (absent when 0) counts BACKEND SIBLINGS of SYM: function definitions in ANOTHER backend (cuda, hip, metal, "
    "sycl, vulkan, opencl, cpu: read off the file extension .cu/.cuh/.hip/.metal, else the nearest backend-named directory "
    "such as backend/metal or ggml-cuda) that implement the same op. Each is a sibling row, backend= sym= p= via=, at most 8 "
    "in (via, backend, path, line) order; siblings_capped=\"1\" when siblings= is larger than the rows. A pair always holds a "
    "GPU kernel (__global__, [[kernel]], kernel void or __kernel in the declaration text before the name); a GPU-backend "
    "function without that marker is never one, and a CPU-backend function pairs only with a kernel. via=name: the "
    "normalized op names are equal (template arguments and qualifiers cut, lowercased, one prefix such as kernel_, k_ or "
    "cuda_ stripped, then every type or backend suffix such as _f32, _f16, _bf16, _kernel, _cuda); via=stem: SYM is a kernel "
    "and the other file shares its file stem (softmax.cu beside softmax.metal), a FILE row with no sym=, only where no "
    "via=name row names that file. A HINT to check the other implementation when this one changes: matched by name and "
    "path, never traced, so no call, include or build edge says the two are the same op. ";

inline std::string siblingsAttrXml( const SiblingAnswer& a )
{
    if( a.total == 0 )
    {
        return {};
    }
    std::string out = " siblings=\"" + std::to_string( a.total ) + "\"";
    if( a.total > a.rows.size() )
    {
        out += " siblings_capped=\"1\"";
    }
    return out;
}

template <typename PathRelFn, typename EscapeFn>
inline std::string siblingRowsXml( const IngestResult& ing, const SiblingAnswer& a, PathRelFn pathRel, EscapeFn ex )
{
    std::string out;
    for( const Sibling& r : a.rows )
    {
        out += "<sibling backend=\"";
        out += backendName( r.backend );
        out += "\"";
        if( r.sym != kNoNode )
        {
            out += " sym=\"" + ex( ing.symbols[r.sym].name ) + "\" p=\"" + ex( pathRel( r.fileId ) ) + ":"
                 + std::to_string( ing.symbols[r.sym].line ) + "\"";
        }
        else
        {
            out += " p=\"" + ex( pathRel( r.fileId ) ) + "\"";
        }
        out += " via=\"";
        out += viaName( r.via );
        out += "\"/>";
    }
    return out;
}

// The one entry point --edit-check uses: the siblings of `focus`, or an empty answer after one path test when the focus is
// not a function definition in a backend file (no index is built, no file is read).
template <typename PathRelFn>
inline SiblingAnswer backendSiblingsFor( const IngestResult& ing, NodeId focus, PathRelFn pathRel )
{
    if( !siblingIndexWanted( ing, focus, pathRel ) )
    {
        return {};
    }
    const SiblingIndex ix = buildSiblingIndex( ing, pathRel );
    KernelProbe        probe( ing );
    return backendSiblingsOf( ing, ix, focus, pathRel, probe );
}

// ── the --situ surface ─────────────────────────────────────────────────────────────────────────────────────────────
// A lookup block beside the lexical siblings, before [1]: for each changed definition with a backend sibling, its rows.
// Present-only: zero bytes unless some changed definition has one. Rows past kSiblingRowCap are counted, not printed.
template <typename PathRelFn>
inline void writeSituBackendSiblingRows( std::FILE* out, const IngestResult& ing, const std::vector<NodeId>& seeds, PathRelFn pathRel )
{
    std::vector<NodeId> wanted;
    for( NodeId s : seeds )
    {
        if( siblingIndexWanted( ing, s, pathRel ) )
        {
            wanted.push_back( s );
        }
    }
    if( wanted.empty() )
    {
        return;
    }
    std::sort( wanted.begin(), wanted.end() );
    wanted.erase( std::unique( wanted.begin(), wanted.end() ), wanted.end() );
    const SiblingIndex       ix = buildSiblingIndex( ing, pathRel );
    KernelProbe              probe( ing );
    std::vector<std::string> lines;
    std::size_t              total = 0;
    std::size_t              withSiblings = 0;
    for( NodeId s : wanted )
    {
        const SiblingAnswer a = backendSiblingsOf( ing, ix, s, pathRel, probe );
        if( a.total == 0 )
        {
            continue;
        }
        ++withSiblings;
        total += a.total;
        for( const Sibling& r : a.rows )
        {
            std::string line = "          " + ing.symbols[s].name + " -> " + std::string( backendName( r.backend ) ) + "  ";
            if( r.sym != kNoNode )
            {
                line += ing.symbols[r.sym].name + "  " + std::string( pathRel( r.fileId ) ) + ":" + std::to_string( ing.symbols[r.sym].line );
            }
            else
            {
                line += std::string( pathRel( r.fileId ) );
            }
            line += "  via=";
            line += viaName( r.via );
            lines.push_back( std::move( line ) );
        }
    }
    if( total == 0 )
    {
        return;
    }
    const std::size_t shown = std::min( lines.size(), kSiblingRowCap );
    rw::emitTo( out, "        backend siblings ({} for {} changed definition(s)){} — the same op in ANOTHER backend (cuda, hip, metal, sycl, "
                     "vulkan, opencl, cpu: the file extension, else the nearest backend-named directory); a pair holds a GPU kernel. via=name: "
                     "the normalized op names agree (kernel_/k_/cuda_ prefix and _f32/_f16/_bf16/_kernel-style suffixes cut); via=stem: the "
                     "kernel's file stem agrees (a file, no symbol). A HINT matched by name and path, never traced\n",
                 total, withSiblings, shown < total ? " showing " + std::to_string( shown ) + " of " + std::to_string( total ) : std::string() );
    for( std::size_t i = 0; i < shown; ++i )
    {
        rw::emitTo( out, "{}\n", lines[i] );
    }
}

}   // namespace rw::backendsib
