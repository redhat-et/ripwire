#pragma once
// warmsnap_model.h — the MODEL section of the warm snapshot (warmsnap.h): the assembled IngestResult, stored whole.
//
// WHAT A LOAD SKIPS. On a tree the TREE section vouches for, ingest() returns this instead of opening the parse cache:
// no record is read or decoded, no definition is deduplicated, no reference sorted or attributed, no post-pass run.
// Every family is here — symbols, fields, references, bindings, includes, the side tables — so every verb reads the
// model it always read; there is no "light" model and no list of verbs that may use it.
//
// LAYOUT: fat, fixed-stride rows (the owner's ruling: spend disk and resident bytes for CPU). A family whose rows hold
// pool ids (Reference, Binding) is a raw row array over ONE name table: each distinct text is stored once, interned
// once at load (in parallel — TextPool::intern is sharded), and a row is then filled with no hashing at all. Pool ids
// themselves never reach the file: they are a property of one process.
//
// WHEN IT IS SERVED. Only after replayTree() succeeded in this run (every crawled file still carries the signature
// recorded when this model was built from it), only while the parse cache blob still carries ITS recorded signature
// (so "the blob was deleted" or "another configuration rewrote it" is a cold run, as it always was), and never for a
// tree holding a document a bridge extracts (its text depends on whether markitdown ran, not on the tree).
//
// A new IngestResult field that is not stored here would load as its default. The size pin below makes that a compile
// error; the fields deliberately NOT stored are listed at it.
#include "warmsnap.h"

#include "scip.h"     // scipwire::Reader::varint
#include "infra/emit.h"   // rw::emitTo — the RIPWIRE_SNAP_MODEL_PROBE line (modelProbe)
#include "memstats.h"     // memstats::note — the RIPWIRE_STATS reading after the MODEL-RICH splice (readRich)

#include <numeric>   // std::iota
#include <ranges>    // std::views::iota + filter: refRowsOf
#include <span>      // decodeRefRows: the rows it fills, and MODEL-RICH's places
#include "docparse.h"   // markitdownMayRun: a bridge document's text depends on it

namespace rw::warmsnap
{

#if defined( _LIBCPP_VERSION ) && defined( __LP64__ )
// Not stored: files / crawlRoot / crawlRootPrefixes / skippedOversize (the TREE section's), reparsedFiles (0: nothing was
// re-extracted), memoryStop (a stopped ingest is never recorded), rustCrateRoots and includeAdjMemo (derived on first use), and the five
// multi-root vectors (MULTIROOT-WARMSNAP: a workspace load rebuilds them, with the labeled files, from each root's replayed crawl
// and the roots themselves: workspace.h appendLabeledCrawl / setWorkspaceRootTables).
static_assert( sizeof( IngestResult ) == 1368 && sizeof( Symbol ) == 112 && sizeof( Reference ) == 64 && sizeof( Binding ) == 36 && sizeof( RefColdText ) == 20,
               "the model changed shape: store and load the new field in writeModel / readModel below, bump warmsnap::kVersion, then re-pin these sizes" );
#endif

// ── rows ────────────────────────────────────────────────────────────────────────────────────────────────────────────
struct SymRow
{
    std::uint32_t fileId, line, sigStartByte, sigEndByte, endByte, cx, ccx, loc, locals;
    std::uint16_t ppAlt, humps, deepLoc, ev, params;
    std::uint8_t  kind, lang;
    std::array<std::uint8_t, kEvWhyTagCount> evWhy;
    std::uint8_t  maxNest, arityExact, bits, paramsMin, extentSuspect, rankFlags;   // bits: testScope 1, internalLinkage 2, scopeRootsStd 4, fnLocal 8
    std::uint8_t  steer, dispatchShare;                                             // QD-TANGLE (model.h Symbol::steer / ::dispatchShare)
};
static_assert( RawRow<SymRow> && sizeof( SymRow ) == 64, "SymRow is a raw 64 B row" );

// ── references and bindings: a delta + varint row stream ────────────────────────────────────────────────────────────
// These two families are most of the model (vscode: 2.0 M references, 1.5 M bindings), and as fixed 52 B / 36 B rows they
// alone took the snapshot past the registered disk ceiling. A row is instead: its SHAPE (one index into a small table of
// the distinct flag / enum / which-optional-fields-follow combinations), the position fields as deltas against the row
// before, and name-table indices — the table ordered by use count, so a hot name is one or two bytes. About 12 B a
// reference. The stream is cut every kRowsPerChunk rows, each chunk starting from zero state, so chunks decode in
// parallel straight into the model's rows.
inline constexpr std::size_t kRowsPerChunk = 4096;

struct VarOut
{
    std::string bytes;
    void v( std::uint64_t x )
    {
        for( ; x >= 0x80; x >>= 7 ) { bytes.push_back( char( std::uint8_t( x & 0x7f ) | 0x80 ) ); }
        bytes.push_back( char( std::uint8_t( x ) ) );
    }
    void z( std::int64_t x ) { v( x >= 0 ? std::uint64_t( x ) * 2 : std::uint64_t( -( x + 1 ) ) * 2 + 1 ); }   // zigzag, without a wrapping shift
};
struct VarIn
{
    const unsigned char* p  = nullptr;
    const unsigned char* e  = nullptr;
    bool                 ok = true;
    std::uint64_t v() noexcept   // scipwire::Reader's LEB128 reader: one bounds- and overlong-checked varint in the tree
    {
        scipwire::Reader reader{ p, e };
        std::uint64_t    x = 0;
        if( !reader.varint( x ) ) { ok = false; }
        p = reader.p;
        return ok ? x : 0;
    }
    std::int64_t z() noexcept
    {
        const std::uint64_t u = v();
        return ( u & 1 ) != 0 ? -std::int64_t( u / 2 ) - 1 : std::int64_t( u / 2 );
    }
    std::uint32_t u32() noexcept
    {
        const std::uint64_t x = v();
        if( x > 0xFFFFFFFFull ) { ok = false; }
        return std::uint32_t( x & 0xFFFFFFFFull );
    }
    // a field stored as a delta against `prev`: the sum must be a u32 again
    std::uint32_t delta( std::uint32_t prev ) noexcept
    {
        const std::int64_t x = std::int64_t( prev ) + z();
        if( x < 0 || x > 0xFFFFFFFFll ) { ok = false; }
        return ok ? std::uint32_t( x ) : 0u;
    }
};

enum : std::uint16_t
{
    kRefInherit = 1, kRefDocLink = 2, kRefCompose = 4, kRefArgCountKnown = 8, kRefViaArrow = 16, kRefQualifierRootsStd = 32, kRefMemberCall = 64,
    kRefMemberFactory = 128, kRefForwarded = 256, kRefTrailingLambda = 512
};
// which optional fields follow a reference row's fixed ones
enum : std::uint8_t { kHasQualifier = 1, kHasRecvVar = 2, kHasMemberRoot = 4, kHasBaseBind = 8, kHasLitAt = 16, kHasCold = 32, kHasArgCount = 64 };

// a row stream's frame: its chunk offsets, then its bytes
inline void writeStream( Out& o, std::size_t rowCount, const std::vector<std::uint64_t>& chunkAt, const std::string& bytes )
{
    o.u64( rowCount );
    o.vec( chunkAt );
    o.u64( bytes.size() );
    o.put( bytes.data(), bytes.size() );
}
struct Stream
{
    std::size_t                rowCount = 0;
    std::vector<std::uint64_t> chunkAt;
    std::string_view           bytes;
    VarIn chunk( std::size_t c ) const noexcept
    {
        const unsigned char* const base = reinterpret_cast<const unsigned char*>( bytes.data() );
        return VarIn{ base + chunkAt[ c ], base + chunkAt[ c + 1 ], true };
    }
};
inline bool readStream( In& in, Stream& st )
{
    st.rowCount = std::size_t( in.u64() );
    in.vec( st.chunkAt );
    const std::size_t n  = in.count( 1 );
    const char* const at = in.take( n );
    st.bytes             = at != nullptr ? std::string_view( at, n ) : std::string_view{};
    const bool fits = in.ok && st.rowCount <= n && st.chunkAt.size() == ( st.rowCount + kRowsPerChunk - 1 ) / kRowsPerChunk + 1 && std::ranges::is_sorted( st.chunkAt )
                   && st.chunkAt.front() == 0 && st.chunkAt.back() == n;
    if( !VALIDATE( fits, "warmsnap: a row stream's chunk table does not fit its bytes" ) ) { in.ok = false; }
    return in.ok;
}

// The distinct pool texts of one section, in first-use order. A pool text's std::string has one address for the life of
// the process (TextPool never moves a slot), so the address IS the identity and writing a row hashes a pointer, not a text.
struct NameTable
{
    HashMap<const std::string*, std::uint32_t> index;
    std::vector<const std::string*>            texts;
    std::uint32_t of( const std::string& text )
    {
        const auto [ it, fresh ] = index.try_emplace( &text, std::uint32_t( texts.size() ) );
        if( fresh ) { texts.push_back( &text ); }
        return it->second;
    }
};

inline void writeTexts( Out& o, const std::vector<std::string_view>& texts )
{
    std::vector<std::uint32_t> ends;
    ends.reserve( texts.size() );
    std::string blob;
    for( const std::string_view t : texts )
    {
        blob.append( t );
        ends.push_back( std::uint32_t( blob.size() ) );
    }
    o.vec( ends );
    o.u64( blob.size() );
    o.put( blob.data(), blob.size() );
}
// the texts as views into the section: `ends` and the blob stay where the file's bytes are
inline bool readTexts( In& in, std::vector<std::uint32_t>& ends, std::string_view& blob )
{
    in.vec( ends );
    const std::size_t n  = in.count( 1 );
    const char* const at = in.take( n );
    blob                 = at != nullptr ? std::string_view( at, n ) : std::string_view{};
    const bool fits = in.ok && std::ranges::is_sorted( ends ) && ( ends.empty() ? n == 0 : ends.back() == n );
    if( !VALIDATE( fits, "warmsnap: a text table's bounds do not fit its bytes" ) ) { in.ok = false; }
    return in.ok;
}
inline std::string_view textAt( const std::vector<std::uint32_t>& ends, std::string_view blob, std::size_t i ) noexcept
{
    const std::uint32_t from = i == 0 ? 0u : ends[ i - 1 ];
    return blob.substr( from, ends[ i ] - from );
}

// The blob facts a recorded model carries: what this run's load read, or, on a run that opened with no blob
// (Session::coldBlob), what the next run's load reads from the blob this run just published: one record per crawled file.
inline BlobFacts recordedBlobFacts( const Session& s, std::uint64_t recordsRead, std::uint64_t blobEntries, std::size_t files )
{
    return s.coldBlob ? BlobFacts{ files, files, {} } : BlobFacts{ recordsRead, blobEntries, {} };
}

inline bool bridgeDocsStillEmpty( const std::vector<std::string>& bridgeBlobs )
{
    if( bridgeBlobs.empty() )
    {
        return true;
    }
    return !docparse::markitdownMayRun() && std::ranges::none_of( bridgeBlobs, []( const std::string& path ) { os::stat_t st; return os::stat( path.c_str(), &st ) == 0; } );
}

// one symbol family (symbols, then fields): raw rows and two text tables
inline void writeSymbolFamily( Out& o, const std::vector<Symbol>& family )
{
    std::vector<SymRow>           rows( family.size() );
    std::vector<std::string_view> names, scopes;
    names.reserve( family.size() );
    scopes.reserve( family.size() );
    for( std::size_t i = 0; i < family.size(); ++i )
    {
        const Symbol& s = family[ i ];
        ENSURES( s.id == i, "a symbol's id is its index in its family" );
        rows[ i ] = SymRow{ s.fileId, s.line, s.sigStartByte, s.sigEndByte, s.endByte, s.cx, s.ccx, s.loc, s.locals, s.ppAlt, s.humps, s.deepLoc, s.ev, s.params,
                            std::uint8_t( s.kind ), std::uint8_t( s.lang ), s.evWhy, s.maxNest, s.arityExact,
                            std::uint8_t( s.testScope | ( s.internalLinkage << 1 ) | ( s.scopeRootsStd << 2 ) | ( s.fnLocal << 3 ) ), std::uint8_t( s.paramsMin ),
                            std::uint8_t( s.extentSuspect ), std::uint8_t( s.rankFlags ), s.steer, s.dispatchShare };
        names.push_back( s.name );
        scopes.push_back( s.scope );
    }
    o.vec( rows );
    writeTexts( o, names );
    writeTexts( o, scopes );
}

// Every reference's and binding's texts as name-table indices, and the table itself written to `o`.
struct RefNameIds { std::uint32_t callee, qualifier, recvVar, memberRoot, cold[ 5 ]; };
struct BindNameIds { std::uint32_t var, importedName, typeName; };
struct RowNameIds
{
    std::vector<RefNameIds>      refNames;    // first-use numbering
    std::vector<BindNameIds>     bindNames;
    std::vector<std::uint32_t> stored;      // first-use index -> the index the file stores (by use count)
};
// `refRows`: the indices of ing.references this section stores, in order (refRowsOf); `binds`: the bindings it stores.
inline RowNameIds numberNames( Out& o, const IngestResult& ing, std::span<const std::uint32_t> refRows, std::span<const Binding> binds )
{
    // references + bindings: one name table (ordered by use), two shape tables, two row streams
    NameTable names;
    names.index.reserve( ing.references.size() / 4 + 1024 );
    names.of( kNoRefColdText );   // index 0 is the empty text
    std::vector<std::uint32_t> uses{ 0 };
    const auto name = [ & ]( const std::string& text )
    {
        const std::uint32_t at = text.empty() ? 0u : names.of( text );
        if( at == uses.size() ) { uses.push_back( 0 ); }
        ++uses[ at ];
        return at;
    };
    // pass 1: every row's name indices in first-use numbering (so the use counts exist before a byte is written)
    RowNameIds n;
    n.refNames.resize( refRows.size() );
    n.bindNames.resize( binds.size() );
    for( std::size_t i = 0; i < refRows.size(); ++i )
    {
        const Reference& r = ing.references[ refRows[ i ] ];
        n.refNames[ i ] = { name( r.calleeName.str() ), name( r.qualifier.str() ), name( r.recvVar.str() ), name( r.memberRoot.str() ),
                          { name( r.fieldName() ), name( r.composeRel() ), name( r.memberPath() ), name( r.memberCtor() ), name( r.memberVia() ) } };
    }
    for( std::size_t i = 0; i < binds.size(); ++i )
    {
        const Binding& b = binds[ i ];
        n.bindNames[ i ] = { name( b.var.str() ), name( b.importedName.str() ), name( b.typeName.str() ) };
    }
    // the stored numbering: the empty text stays 0, the rest by use count descending (ties in first-use order: deterministic)
    std::vector<std::uint32_t> order( names.texts.size() );
    std::iota( order.begin(), order.end(), 0u );
    std::stable_sort( order.begin() + 1, order.end(), [ & ]( std::uint32_t a, std::uint32_t b ) { return uses[ a ] > uses[ b ]; } );
    n.stored.resize( order.size() );
    {
        std::vector<std::string_view> texts( order.size() );
        for( std::uint32_t at = 0; at < order.size(); ++at )
        {
            n.stored[ order[ at ] ] = at;
            texts[ at ]           = *names.texts[ order[ at ] ];
        }
        writeTexts( o, texts );
    }
    return n;
}

inline void writeRefRows( Out& o, const IngestResult& ing, std::span<const std::uint32_t> refRows, const RowNameIds& names )
{
    HashMap<std::uint64_t, std::uint32_t> shapeIndex;
    std::vector<std::uint64_t>            shapes, chunkAt;
    VarOut                                rows;
    std::uint32_t prevFile = 0, prevStart = 0, prevLine = 0, prevFrom = 0;
    for( std::size_t i = 0; i < refRows.size(); ++i )
    {
        if( i % kRowsPerChunk == 0 )
        {
            chunkAt.push_back( rows.bytes.size() );
            prevFile = prevStart = prevLine = prevFrom = 0;
        }
        const Reference& r = ing.references[ refRows[ i ] ];
        const RefNameIds&  n = names.refNames[ i ];
        const std::uint64_t flags = std::uint64_t( ( r.isInherit ? kRefInherit : 0 ) | ( r.isDocLink ? kRefDocLink : 0 ) | ( r.isCompose ? kRefCompose : 0 )
                                  | ( r.argCountKnown ? kRefArgCountKnown : 0 ) | ( r.viaArrow ? kRefViaArrow : 0 ) | ( r.qualifierRootsStd ? kRefQualifierRootsStd : 0 )
                                  | ( r.memberCall ? kRefMemberCall : 0 ) | ( r.memberFactory ? kRefMemberFactory : 0 ) | ( r.forwarded ? kRefForwarded : 0 )
                                  | ( r.trailingLambda ? kRefTrailingLambda : 0 ) );
        const std::uint64_t has = std::uint64_t( ( n.qualifier != 0 ? kHasQualifier : 0 ) | ( n.recvVar != 0 ? kHasRecvVar : 0 ) | ( n.memberRoot != 0 ? kHasMemberRoot : 0 )
                                | ( r.baseBind != 0 ? kHasBaseBind : 0 ) | ( r.litAt != 0 ? kHasLitAt : 0 ) | ( r.hasColdBlock() ? kHasCold : 0 ) | ( r.argCount != 0 ? kHasArgCount : 0 ) );
        const std::uint64_t shape = flags | ( std::uint64_t( r.lang ) << 16 ) | ( std::uint64_t( r.role ) << 24 ) | ( std::uint64_t( r.recv ) << 32 ) | ( has << 40 );
        const auto [ it, fresh ] = shapeIndex.try_emplace( shape, std::uint32_t( shapes.size() ) );
        if( fresh ) { shapes.push_back( shape ); }
        rows.v( it->second );
        rows.z( std::int64_t( r.fileId ) - prevFile );
        rows.z( std::int64_t( r.startByte ) - prevStart );
        rows.z( std::int64_t( r.line ) - prevLine );
        rows.z( std::int64_t( r.fromSymbol ) - prevFrom );
        rows.v( names.stored[ n.callee ] );
        if( ( has & kHasQualifier ) != 0 ) { rows.v( names.stored[ n.qualifier ] ); }
        if( ( has & kHasRecvVar ) != 0 ) { rows.v( names.stored[ n.recvVar ] ); }
        if( ( has & kHasMemberRoot ) != 0 ) { rows.v( names.stored[ n.memberRoot ] ); }
        if( ( has & kHasBaseBind ) != 0 ) { rows.v( r.baseBind ); }
        if( ( has & kHasLitAt ) != 0 ) { rows.v( r.litAt ); }
        if( ( has & kHasCold ) != 0 ) { for( const std::uint32_t c : n.cold ) { rows.v( names.stored[ c ] ); } }
        if( ( has & kHasArgCount ) != 0 ) { rows.v( r.argCount ); }
        prevFile = r.fileId;  prevStart = r.startByte;  prevLine = r.line;  prevFrom = r.fromSymbol;
    }
    chunkAt.push_back( rows.bytes.size() );
    o.vec( shapes );
    writeStream( o, refRows.size(), chunkAt, rows.bytes );
}

inline void writeBindRows( Out& o, const IngestResult& ing, const RowNameIds& names )
{
    HashMap<std::uint64_t, std::uint32_t> shapeIndex;
    std::vector<std::uint64_t>            shapes, chunkAt;
    VarOut                                rows;
    std::uint32_t prevFile = 0, prevStart = 0, prevFrom = 0;
    for( std::size_t i = 0; i < ing.bindings.size(); ++i )
    {
        if( i % kRowsPerChunk == 0 )
        {
            chunkAt.push_back( rows.bytes.size() );
            prevFile = prevStart = prevFrom = 0;
        }
        const Binding&   b = ing.bindings[ i ];
        const BindNameIds& n = names.bindNames[ i ];
        const std::uint64_t shape = std::uint64_t( b.kind ) | ( std::uint64_t( b.isFromAssignment ? 1 : 0 ) << 8 ) | ( std::uint64_t( b.resultIndex ) << 16 )
                                  | ( std::uint64_t( b.unwrapDepth ) << 24 ) | ( std::uint64_t( n.importedName != 0 ? 1 : 0 ) << 32 );
        const auto [ it, fresh ] = shapeIndex.try_emplace( shape, std::uint32_t( shapes.size() ) );
        if( fresh ) { shapes.push_back( shape ); }
        rows.v( it->second );
        rows.z( std::int64_t( b.fileId ) - prevFile );
        rows.z( std::int64_t( b.startByte ) - prevStart );
        rows.z( std::int64_t( b.spanStart ) - b.startByte );
        rows.z( std::int64_t( b.spanEnd ) - b.spanStart );
        rows.z( std::int64_t( b.fromSymbol ) - prevFrom );
        rows.v( names.stored[ n.var ] );
        rows.v( names.stored[ n.typeName ] );
        if( n.importedName != 0 ) { rows.v( names.stored[ n.importedName ] ); }
        prevFile = b.fileId;  prevStart = b.startByte;  prevFrom = b.fromSymbol;
    }
    chunkAt.push_back( rows.bytes.size() );
    o.vec( shapes );
    writeStream( o, ing.bindings.size(), chunkAt, rows.bytes );
}

// MINIFIED-NEUTRAL: IngestResult::prunedLex, the dropped minified-line defs' corpus statistics (lexical.h tallyPrunedLex) —
// one row per file, ascending fileId, each row's hashes strictly ascending (what the cache record and the parse pool produce).
inline void writePrunedLexRows( Out& o, const std::vector<PrunedLexStats>& rows )
{
    o.u64( rows.size() );
    for( const PrunedLexStats& pl : rows )
    {
        o.u32( pl.fileId );
        o.u32( pl.defCount );
        o.u64( pl.dlWeighted );
        o.vec( pl.tokenHashes );
        o.vec( pl.tokenDfs );
    }
}

inline void readPrunedLexRows( In& in, std::vector<PrunedLexStats>& rows, std::size_t fileCount )
{
    for( std::size_t i = 0, n = in.count( 32 ); i < n && in.ok; ++i )   // 2×u32 + u64 + two empty arrays' u64 counts
    {
        PrunedLexStats pl;
        pl.fileId     = in.u32();
        pl.defCount   = in.u32();
        pl.dlWeighted = in.u64();
        in.vec( pl.tokenHashes );
        in.vec( pl.tokenDfs );
        in.ok = in.ok && VALIDATE( pl.fileId < fileCount && pl.tokenHashes.size() == pl.tokenDfs.size()
                                   && ( rows.empty() || rows.back().fileId < pl.fileId )
                                   && std::ranges::adjacent_find( pl.tokenHashes, std::greater_equal<>{} ) == pl.tokenHashes.end()
                                   && std::ranges::all_of( pl.tokenDfs, [ & ]( std::uint32_t df ) { return df >= 1 && df <= pl.defCount; } ),   // as readPrunedLexFamily
                                   "warmsnap: a pruned-def statistics row does not fit this model" );
        rows.push_back( std::move( pl ) );
    }
}

// the small families: includes, constant opens, construct hits, FFI aliases, routes, document text, the lexical statistics
inline void writeSideFamilies( Out& o, const IngestResult& ing )
{
    o.u64( ing.includes.size() );
    for( const Include& i : ing.includes )
    {
        o.u32( i.fileId );
        o.u32( i.byte );
        o.u8( std::uint8_t( ( i.isAngle ? 1 : 0 ) | ( i.isLazy ? 2 : 0 ) | ( i.isSymbolic ? 4 : 0 ) | ( i.isValueUse ? 8 : 0 ) | ( std::uint8_t( i.isDeferred ) << 4 ) | ( std::uint8_t( i.rustTestMount ) << 5 ) ) );
        o.str( i.target );
    }
    o.u64( ing.constOpens.size() );
    for( const ConstOpen& c : ing.constOpens ) { o.u32( c.fileId ); o.u32( c.startByte ); o.u32( c.endByte ); o.u8( c.namespaceOnly ? 1 : 0 ); o.str( c.written ); }
    o.u64( ing.constructHits.size() );
    for( const ConstructHit& h : ing.constructHits ) { o.u32( h.fileId ); o.u32( h.startByte ); o.u32( h.line ); o.u8( h.tag ); }
    o.u8( ing.constructHitsForFiles == ing.files.size() ? 1 : 0 );
    writePrunedLexRows( o, ing.prunedLex );
    o.u64( ing.bindingAliases.size() );
    for( const BindingAlias& a : ing.bindingAliases ) { o.u32( a.fileId ); o.u8( std::uint8_t( a.kind ) ); o.u8( a.lowConf ? 1 : 0 ); o.str( a.aliasName ); o.str( a.targetName ); o.str( a.targetScope ); }
    o.u64( ing.routeDefs.size() );
    for( const RouteDef& d : ing.routeDefs ) { o.u32( d.fileId ); o.u32( d.line ); o.u8( std::uint8_t( d.method ) ); o.str( d.path ); o.str( d.handlerName ); }
    o.u64( ing.routeUses.size() );
    for( const RouteUse& u : ing.routeUses ) { o.u32( u.fileId ); o.u32( u.line ); o.u32( u.fromSymbol ); o.u8( std::uint8_t( u.method ) ); o.str( u.path ); }
    {
        // ascending fileId: the order the doc pass inserts in, so a reader that walks the map meets the same order
        std::vector<std::uint32_t> docFiles;
        for( const auto& [ fileId, text ] : ing.docText ) { docFiles.push_back( fileId ); }
        std::ranges::sort( docFiles );
        o.u64( docFiles.size() );
        for( const std::uint32_t fileId : docFiles ) { o.u32( fileId ); o.str( ing.docText.find( fileId )->second ); }
    }
    o.vec( ing.rustTestFiles );
    o.vec( ing.rustTestInputReaders );
    // the lexical statistics are rich-only: MODEL-RICH (writeRich)
}

// OPENCLAW-SNAP: the indices of ing.references whose valueUse is `valueUse`, ascending. MODEL stores the false rows — exactly the
// rows a lean ingest holds, in its order (the lean facts are a projection of the rich ones: ingest_parsepool.h dropRichOnlyFacts)
// — and MODEL-RICH the true ones, with these indices as their places in the rich model.
inline std::vector<std::uint32_t> refRowsOf( const IngestResult& ing, bool valueUse )
{
    auto rows = std::views::iota( std::uint32_t( 0 ), std::uint32_t( ing.references.size() ) )
              | std::views::filter( [ & ]( std::uint32_t i ) noexcept { return ing.references[ i ].valueUse == valueUse; } );
    return { rows.begin(), rows.end() };
}

// The MODEL section, into `o` (a streaming Out on a recording run: warmsnap.h recordSection).
inline void writeModel( Out& o, const IngestResult& ing, const BlobFacts& blob )
{
    PROFILE_SCOPE_DESCRIBE( "warmsnap: serialize the model section" );
    o.u64( blob.cachedRecords );
    o.u64( blob.blobEntries );
    o.strs( blob.bridgeBlobs );
    o.u64( ing.files.size() );
    writeCrawlSkips( o, ing.crawlSkips );
    o.vec( ing.fileHealth );
    o.vec( ing.nestRefusedFile );

    writeSymbolFamily( o, ing.symbols );
    writeSymbolFamily( o, ing.fields );
    o.vec( ing.aliasTargets );
    o.vec( ing.fnLocalScopes );
    o.vec( ing.tangleBlocks );   // QD-TANGLE BLOCK FACTS (model.h TangleBlockFacts)
    o.vec( ing.entryDeclTypes );   // #452: the Swift @main entry-type ids (model.h IngestResult::entryDeclTypes)
    o.vec( ing.cloneKeys );

    {
        const std::vector<std::uint32_t> leanRows = refRowsOf( ing, false );
        const RowNameIds names = numberNames( o, ing, leanRows, ing.bindings );
        writeRefRows( o, ing, leanRows, names );
        writeBindRows( o, ing, names );
    }
    writeSideFamilies( o, ing );
    o.u64( 0x454e'444d'4f44'454cull );
}

// The subtoken CSR's entries as a row stream (OPENCLAW-SNAP: 8 B an entry stored raw, about a third of that here): one row per
// symbol, each entry its dictionary id as the gap from the entry before it (rows ascend, so after the first every gap is >= 1)
// and its tf, as varints; chunked like the reference rows so a reader decodes the chunks in parallel. The row offsets stay raw.
inline void writeLexRows( Out& o, const IngestResult& ing )
{
    const std::size_t          symbolCount = ing.lexTokenRowOffsets.empty() ? 0 : ing.lexTokenRowOffsets.size() - 1;
    VarOut                     rows;
    std::vector<std::uint64_t> chunkAt;
    for( std::size_t i = 0; i < symbolCount; ++i )
    {
        if( i % kRowsPerChunk == 0 )
        {
            chunkAt.push_back( rows.bytes.size() );
        }
        std::uint32_t prev = 0;
        for( std::uint32_t e = ing.lexTokenRowOffsets[ i ]; e < ing.lexTokenRowOffsets[ i + 1 ]; ++e )
        {
            rows.v( ing.lexTokenIds[ e ] - prev );
            rows.v( ing.lexTokenTfs[ e ] );
            prev = ing.lexTokenIds[ e ];
        }
    }
    chunkAt.push_back( rows.bytes.size() );
    writeStream( o, symbolCount, chunkAt, rows.bytes );
}

// writeLexRows, read back into ing.lexTokenIds / lexTokenTfs at the row offsets already read (and held sorted, ending at the
// entry count). False: a chunk does not decode to its rows, an id leaves the dictionary, or a row does not ascend.
inline bool readLexRows( const Stream& st, IngestResult& ing )
{
    const std::vector<std::uint32_t>& offsets = ing.lexTokenRowOffsets;
    const std::uint64_t               dictSize = ing.lexTokenDict.size();
    const std::size_t                 entryCount = offsets.empty() ? 0 : offsets.back();
    if( offsets.size() != st.rowCount + 1 || entryCount > st.bytes.size() / 2 )   // two varints an entry: no claim past the bytes
    {
        return false;
    }
    ing.lexTokenIds.resize( entryCount );
    ing.lexTokenTfs.resize( entryCount );
    std::atomic<bool> bad{ false };
    parallelFor( st.chunkAt.size() - 1, [ & ]( std::size_t c )
    {
        VarIn             in    = st.chunk( c );
        const std::size_t first = c * kRowsPerChunk;
        const std::size_t last  = std::min( first + kRowsPerChunk, st.rowCount );
        for( std::size_t i = first; i < last && in.ok; ++i )
        {
            std::uint64_t id = 0;
            for( std::uint32_t e = offsets[ i ]; e < offsets[ i + 1 ] && in.ok; ++e )
            {
                const std::uint64_t gap = in.v();
                id += gap;
                in.ok = in.ok && ( gap != 0 || e == offsets[ i ] ) && id < dictSize;
                ing.lexTokenIds[ e ] = std::uint32_t( id );
                ing.lexTokenTfs[ e ] = in.u32();
            }
        }
        if( !in.ok || in.p != in.e )
        {
            bad.store( true, std::memory_order_relaxed );
        }
    } );
    return !bad.load();
}

// The MODEL-RICH section (OPENCLAW-SNAP): what a rich ingest holds beyond the lean MODEL — the value-use references, each with
// its index in the rich model's reference order, and the lexical statistics CSR. Written by a rich run only; a lean run never
// reads it, so it is never paged in or verified there.
inline void writeRich( Out& o, const IngestResult& ing )
{
    PROFILE_SCOPE_DESCRIBE( "warmsnap: serialize the model-rich section" );
    const std::vector<std::uint32_t> richRows = refRowsOf( ing, true );
    o.u64( ing.references.size() );
    o.vec( richRows );
    const RowNameIds names = numberNames( o, ing, richRows, {} );
    writeRefRows( o, ing, richRows, names );
    o.u8( ing.hasLexStats ? 1 : 0 );
    o.vec( ing.lexTokenRowOffsets );
    o.vec( ing.lexTokenDict );
    writeLexRows( o, ing );
    o.vec( ing.lexDocBodyDl );
    o.vec( ing.lexFileSig );
    o.u64( 0x454e'4452'4943'4821ull );   // "!HCIRDNE": the end mark
}

inline bool readSymbolFamily( In& in, std::vector<Symbol>& family, std::size_t fileCount )
{
    std::vector<SymRow>        rows;
    std::vector<std::uint32_t> nameEnds, scopeEnds;
    std::string_view           nameBlob, scopeBlob;
    in.vec( rows );
    if( !readTexts( in, nameEnds, nameBlob ) || !readTexts( in, scopeEnds, scopeBlob ) || !VALIDATE( nameEnds.size() == rows.size() && scopeEnds.size() == rows.size(), "warmsnap: a symbol family's tables disagree on its size" ) )
    {
        return false;
    }
    family.resize( rows.size() );
    std::atomic<bool> bad{ false };
    parallelFor( rows.size(), [ & ]( std::size_t i )
    {
        const SymRow& r = rows[ i ];
        Symbol&       s = family[ i ];
        if( r.kind >= kSymKindCount || r.lang >= kLangCount || r.fileId >= fileCount )
        {
            bad.store( true, std::memory_order_relaxed );
            return;
        }
        s.id = NodeId( i );              s.kind = SymKind( r.kind );      s.lang = Lang( r.lang );           s.ppAlt = r.ppAlt;
        s.fileId = r.fileId;             s.line = r.line;                 s.sigStartByte = r.sigStartByte;   s.sigEndByte = r.sigEndByte;
        s.endByte = r.endByte;           s.cx = r.cx;                     s.ccx = r.ccx;                     s.loc = r.loc;
        s.locals = r.locals;             s.humps = r.humps;               s.deepLoc = r.deepLoc;             s.ev = r.ev;
        s.evWhy = r.evWhy;               s.params = r.params;             s.maxNest = r.maxNest;             s.arityExact = r.arityExact;
        s.testScope = r.bits & 1;        s.internalLinkage = ( r.bits >> 1 ) & 1;  s.scopeRootsStd = ( r.bits >> 2 ) & 1;  s.fnLocal = ( r.bits >> 3 ) & 1;
        s.paramsMin = r.paramsMin & 15;  s.extentSuspect = r.extentSuspect & 15;   s.rankFlags = r.rankFlags & 15;
        s.steer = r.steer;               s.dispatchShare = r.dispatchShare;
        s.name  = textAt( nameEnds, nameBlob, i );
        s.scope = textAt( scopeEnds, scopeBlob, i );
    } );
    if( !VALIDATE( !bad.load(), "warmsnap: a symbol row names a kind, language or file this model does not have" ) )
    {
        return false;
    }
    return true;
}

// what a row needs to resolve an index: the name table (texts, and the same texts interned), and the bounds an id must respect
struct RowTables
{
    const std::vector<std::uint32_t>& nameEnds;
    std::string_view                  nameBlob;
    std::vector<rw::InternedText>     names;
    std::size_t                       fileCount   = 0;
    std::size_t                       symbolCount = 0;
    // the name table's texts are interned here, once per section read (TextPool::intern is sharded, so in parallel)
    RowTables( const std::vector<std::uint32_t>& ends, std::string_view blob, std::size_t files, std::size_t syms )
        : nameEnds( ends ), nameBlob( blob ), names( ends.size() ), fileCount( files ), symbolCount( syms )
    {
        parallelFor( names.size(), [ this ]( std::size_t i ) { names[ i ] = textAt( nameEnds, nameBlob, i ); } );
    }
    bool symOk( NodeId id ) const noexcept { return id == kNoNode || id < symbolCount; }
};

// Decode one row stream chunk by chunk, in parallel, straight into the model's rows: row i into refs[ i ], or with `at`
// (MODEL-RICH) into refs[ at[ i ] ], a slot the caller sized, reset and placed. False: some row did not decode.
inline bool decodeRefRows( const Stream& refStream, const std::vector<std::uint64_t>& refShapes, const RowTables& t, std::span<Reference> refs,
                           std::span<const std::uint32_t> at )
{
    std::atomic<bool> bad{ false };
    parallelFor( refStream.chunkAt.size() - 1, [ & ]( std::size_t c )
    {
        VarIn         row = refStream.chunk( c );
        std::uint32_t prevFile = 0, prevStart = 0, prevLine = 0, prevFrom = 0;
        const std::size_t last = std::min( refStream.rowCount, ( c + 1 ) * kRowsPerChunk );
        for( std::size_t i = c * kRowsPerChunk; i < last && row.ok; ++i )
        {
            const std::uint32_t shapeAt = row.u32();
            if( shapeAt >= refShapes.size() ) { row.ok = false; break; }
            const std::uint64_t shape = refShapes[ shapeAt ];
            const std::uint16_t flags = std::uint16_t( shape & 0xffff );
            const std::uint8_t  has   = std::uint8_t( ( shape >> 40 ) & 0xff );
            Reference& x = refs[ at.empty() ? i : at[ i ] ];
            x.fileId     = prevFile  = row.delta( prevFile );
            x.startByte  = prevStart = row.delta( prevStart );
            x.line       = prevLine  = row.delta( prevLine );
            x.fromSymbol = prevFrom  = row.delta( prevFrom );
            const auto nameIn = [ & ]() noexcept
            {
                const std::uint32_t at = row.u32();
                if( at >= t.names.size() ) { row.ok = false; }
                return row.ok ? at : 0u;
            };
            x.calleeName = t.names[ nameIn() ];
            if( ( has & kHasQualifier ) != 0 ) { x.qualifier = t.names[ nameIn() ]; }
            if( ( has & kHasRecvVar ) != 0 ) { x.recvVar = t.names[ nameIn() ]; }
            if( ( has & kHasMemberRoot ) != 0 ) { x.memberRoot = t.names[ nameIn() ]; }
            if( ( has & kHasBaseBind ) != 0 ) { x.baseBind = row.u32(); }
            if( ( has & kHasLitAt ) != 0 ) { x.litAt = row.u32(); }
            if( ( has & kHasCold ) != 0 )
            {
                std::uint32_t cold[ 5 ];
                for( std::uint32_t& at : cold ) { at = nameIn(); }
                // a block exists once any text is non-empty and keeps its empty ones: the same block the build's five setters left
                x.setFieldName( textAt( t.nameEnds, t.nameBlob, cold[ 0 ] ) );
                x.setComposeRel( textAt( t.nameEnds, t.nameBlob, cold[ 1 ] ) );
                x.setMemberPath( textAt( t.nameEnds, t.nameBlob, cold[ 2 ] ) );
                x.setMemberCtor( textAt( t.nameEnds, t.nameBlob, cold[ 3 ] ) );
                x.setMemberVia( textAt( t.nameEnds, t.nameBlob, cold[ 4 ] ) );
            }
            if( ( has & kHasArgCount ) != 0 )
            {
                const std::uint32_t args = row.u32();
                if( args > 0xFFFFu ) { row.ok = false; }
                x.argCount = std::uint16_t( args & 0xFFFFu );
            }
            x.lang = Lang( ( shape >> 16 ) & 0xff );  x.role = RefRole( ( shape >> 24 ) & 0xff );  x.recv = RecvKind( ( shape >> 32 ) & 0xff );
            x.isInherit = ( flags & kRefInherit ) != 0;                  x.isDocLink = ( flags & kRefDocLink ) != 0;        x.isCompose = ( flags & kRefCompose ) != 0;
            x.argCountKnown = ( flags & kRefArgCountKnown ) != 0;        x.viaArrow = ( flags & kRefViaArrow ) != 0;        x.qualifierRootsStd = ( flags & kRefQualifierRootsStd ) != 0;
            x.memberCall = ( flags & kRefMemberCall ) != 0;              x.memberFactory = ( flags & kRefMemberFactory ) != 0;
            x.forwarded = ( flags & kRefForwarded ) != 0;                x.trailingLambda = ( flags & kRefTrailingLambda ) != 0;
            if( x.fileId >= t.fileCount || !t.symOk( x.fromSymbol ) ) { row.ok = false; }
        }
        if( !row.ok || row.p != row.e ) { bad.store( true, std::memory_order_relaxed ); }
    } );
    return !bad.load();
}

inline bool readBindRows( const Stream& bindStream, const std::vector<std::uint64_t>& bindShapes, const RowTables& t, IngestResult& ing )
{
    std::atomic<bool> bad{ false };
    const std::size_t rowCount = bindStream.rowCount;
    if( rowCount > bindStream.bytes.size() )
    {
        return false;
    }
    ing.bindings.resize( rowCount );
    parallelFor( bindStream.chunkAt.size() - 1, [ & ]( std::size_t c )
    {
        VarIn         row = bindStream.chunk( c );
        std::uint32_t prevFile = 0, prevStart = 0, prevFrom = 0;
        const std::size_t last = std::min( bindStream.rowCount, ( c + 1 ) * kRowsPerChunk );
        for( std::size_t i = c * kRowsPerChunk; i < last && row.ok; ++i )
        {
            const std::uint32_t shapeAt = row.u32();
            if( shapeAt >= bindShapes.size() ) { row.ok = false; break; }
            const std::uint64_t shape = bindShapes[ shapeAt ];
            Binding& b = ing.bindings[ i ];
            b.fileId     = prevFile  = row.delta( prevFile );
            b.startByte  = prevStart = row.delta( prevStart );
            b.spanStart  = row.delta( b.startByte );
            b.spanEnd    = row.delta( b.spanStart );
            b.fromSymbol = prevFrom  = row.delta( prevFrom );
            const auto nameIn = [ & ]() noexcept
            {
                const std::uint32_t at = row.u32();
                if( at >= t.names.size() ) { row.ok = false; }
                return row.ok ? at : 0u;
            };
            b.var      = t.names[ nameIn() ];
            b.typeName = t.names[ nameIn() ];
            if( ( ( shape >> 32 ) & 1 ) != 0 ) { b.importedName = t.names[ nameIn() ]; }
            b.kind = LocalBindKind( shape & 0xff );  b.isFromAssignment = ( ( shape >> 8 ) & 1 ) != 0;
            b.resultIndex = std::uint8_t( ( shape >> 16 ) & 0xff );  b.unwrapDepth = std::uint8_t( ( shape >> 24 ) & 0xff );
            if( b.fileId >= t.fileCount || !t.symOk( b.fromSymbol ) ) { row.ok = false; }
        }
        if( !row.ok || row.p != row.e ) { bad.store( true, std::memory_order_relaxed ); }
    } );
    return !bad.load();
}

inline bool refShapesKnown( const std::vector<std::uint64_t>& refShapes )
{
    return VALIDATE( std::ranges::all_of( refShapes, []( std::uint64_t shape ) noexcept
                     { return ( ( shape >> 16 ) & 0xff ) < kLangCount && ( ( shape >> 24 ) & 0xff ) < kRefRoleCount && ( ( shape >> 32 ) & 0xff ) < kRecvKindCount && ( shape >> 48 ) == 0; } ),
                     "warmsnap: a reference shape names a language, role or receiver this build does not know" );
}

// richSection: the MODEL-RICH section readRich splices in after this one (empty for a lean run); its first field is `total`, the
// rows the spliced model holds.
inline bool readRowStreams( In& in, IngestResult& ing, std::size_t fileCount, std::string_view richSection )
{
    std::vector<std::uint32_t> nameEnds;
    std::string_view           nameBlob;
    std::vector<std::uint64_t> refShapes, bindShapes;
    Stream                     refStream, bindStream;
    if( !readTexts( in, nameEnds, nameBlob ) )
    {
        return false;
    }
    in.vec( refShapes );
    if( !readStream( in, refStream ) )
    {
        return false;
    }
    in.vec( bindShapes );
    if( !readStream( in, bindStream ) || !VALIDATE( !nameEnds.empty(), "warmsnap: the name table has no empty text" ) )
    {
        return false;
    }
    RowTables t( nameEnds, nameBlob, fileCount, ing.symbols.size() );
    if( !refShapesKnown( refShapes ) )
    {
        return false;
    }
    for( const std::uint64_t shape : bindShapes )
    {
        if( !VALIDATE( ( shape & 0xff ) < kLocalBindKindCount && ( shape >> 33 ) == 0, "warmsnap: a binding shape names a kind this build does not know" ) )
        {
            return false;
        }
    }
    if( refStream.rowCount > refStream.bytes.size() )   // readStream already held the count to the stream's bytes (a row is at least six): said again at the allocation
    {
        return false;
    }
    // REF-TRANSIENTS: a rich load splices MODEL-RICH's rows in after these (readRich), so the array is reserved once for both. A
    // rich row takes at least a byte of its section: a total past that reserves nothing extra, and readRich refuses the section.
    std::uint64_t richTotal = 0;
    if( richSection.size() >= sizeof( richTotal ) )
    {
        std::memcpy( &richTotal, richSection.data(), sizeof( richTotal ) );
    }
    const std::size_t room = richTotal <= refStream.rowCount + richSection.size() ? std::size_t( richTotal ) : 0;
    ing.references.reserve( std::max( refStream.rowCount, room ) );
    ing.references.resize( refStream.rowCount );
    const bool decoded = decodeRefRows( refStream, refShapes, t, ing.references, {} ) && readBindRows( bindStream, bindShapes, t, ing );
    return VALIDATE( decoded, "warmsnap: a reference or binding row stream does not decode to this model" );
}

inline Include readModelInclude( In& in )
{
    Include inc;
    inc.fileId = in.u32();
    inc.byte   = in.u32();
    const std::uint8_t flags = in.u8();
    inc.isAngle = ( flags & 1 ) != 0;     inc.isLazy = ( flags & 2 ) != 0;        inc.isSymbolic = ( flags & 4 ) != 0;
    inc.isValueUse = ( flags & 8 ) != 0;  inc.isDeferred = ( flags & 16 ) != 0;   inc.rustTestMount = ( flags & 32 ) != 0;
    inc.target = in.str();
    return inc;
}

inline void readSideFamilies( In& in, IngestResult& ing, std::size_t fileCount )
{
    for( std::size_t i = 0, n = in.count( 13 ); i < n && in.ok; ++i )
    {
        ing.includes.push_back( readModelInclude( in ) );
    }
    for( std::size_t i = 0, n = in.count( 17 ); i < n && in.ok; ++i )
    {
        ConstOpen c;
        c.fileId = in.u32();  c.startByte = in.u32();  c.endByte = in.u32();  c.namespaceOnly = in.u8() != 0;  c.written = in.str();
        ing.constOpens.push_back( std::move( c ) );
    }
    for( std::size_t i = 0, n = in.count( 13 ); i < n && in.ok; ++i )
    {
        ConstructHit h;
        h.fileId = in.u32();  h.startByte = in.u32();  h.line = in.u32();  h.tag = in.u8();
        ing.constructHits.push_back( h );
    }
    ing.constructHitsForFiles = in.u8() != 0 ? fileCount : SIZE_MAX;
    readPrunedLexRows( in, ing.prunedLex, fileCount );
    for( std::size_t i = 0, n = in.count( 18 ); i < n && in.ok; ++i )
    {
        BindingAlias a;
        a.fileId = in.u32();
        const std::uint8_t kind = in.u8();
        if( !VALIDATE( kind < kBindKindCount, "warmsnap: a binding kind this build does not know" ) ) { in.ok = false; }
        a.kind = BindKind( kind );  a.lowConf = in.u8() != 0;  a.aliasName = in.str();  a.targetName = in.str();  a.targetScope = in.str();
        ing.bindingAliases.push_back( std::move( a ) );
    }
    const auto method = [ & ]() noexcept
    {
        const std::uint8_t m = in.u8();
        if( !VALIDATE( m < kHttpMethodCount, "warmsnap: an HTTP method this build does not know" ) ) { in.ok = false; }
        return in.ok ? HttpMethod( m ) : HttpMethod::Unknown;
    };
    for( std::size_t i = 0, n = in.count( 17 ); i < n && in.ok; ++i )
    {
        RouteDef d;
        d.fileId = in.u32();  d.line = in.u32();  d.method = method();  d.path = in.str();  d.handlerName = in.str();
        ing.routeDefs.push_back( std::move( d ) );
    }
    for( std::size_t i = 0, n = in.count( 17 ); i < n && in.ok; ++i )
    {
        RouteUse u;
        u.fileId = in.u32();  u.line = in.u32();  u.fromSymbol = in.u32();  u.method = method();  u.path = in.str();
        ing.routeUses.push_back( std::move( u ) );
    }
    for( std::size_t i = 0, n = in.count( 8 ); i < n && in.ok; ++i )
    {
        const std::uint32_t fileId = in.u32();
        ing.docText.emplace( fileId, in.str() );
    }
    in.vec( ing.rustTestFiles );
    in.vec( ing.rustTestInputReaders );
}

inline bool validRustTestFiles( const IngestResult& ing, std::size_t fileCount )
{
    const auto& roles = ing.rustTestFiles;
    if( !roles.empty() && ( roles.size() != fileCount
        || !std::ranges::all_of( roles, []( RustTestFileRole role ) { return role <= RustTestFileRole::Input; } ) ) )
    {
        return false;
    }
    return std::ranges::all_of( ing.rustTestInputReaders, [&]( const RustTestInputReader& row )
    {
        return row.inputFileId < roles.size() && row.readerFileId < fileCount && roles[row.inputFileId] == RustTestFileRole::Input;
    } );
}

// Fill `ing` (whose crawl fields replayTree already set) from the section. False: nothing in `ing` may be used.
// richSection: the MODEL-RICH section readRich will splice in after this one, empty for a lean run (readRowStreams reserves the
// reference array for the spliced model: REF-TRANSIENTS, one array, never a second).
inline bool readModel( std::string_view section, std::string_view richSection, IngestResult& ing, BlobFacts& blob )
{
    PROFILE_SCOPE_DESCRIBE( "warmsnap: load the model section" );
    In in{ section };
    blob.cachedRecords = in.u64();
    blob.blobEntries   = in.u64();
    in.strs( blob.bridgeBlobs );
    if( !in.ok || !bridgeDocsStillEmpty( blob.bridgeBlobs ) )
    {
        return false;
    }
    const std::size_t fileCount = std::size_t( in.u64() );
    if( !VALIDATE( in.ok && fileCount == ing.files.size(), "warmsnap: the model section describes another crawl" ) )
    {
        return false;
    }
    readCrawlSkips( in, ing.crawlSkips );
    in.vec( ing.fileHealth );
    in.vec( ing.nestRefusedFile );

    if( !readSymbolFamily( in, ing.symbols, fileCount ) || !readSymbolFamily( in, ing.fields, fileCount ) )
    {
        return false;
    }
    in.vec( ing.aliasTargets );
    in.vec( ing.fnLocalScopes );
    in.vec( ing.tangleBlocks );   // QD-TANGLE BLOCK FACTS (model.h TangleBlockFacts)
    in.vec( ing.entryDeclTypes );   // #452
    in.vec( ing.cloneKeys );

    if( !readRowStreams( in, ing, fileCount, richSection ) )
    {
        return false;
    }

    readSideFamilies( in, ing, fileCount );
    const std::size_t symbolCount = ing.symbols.size();
    const auto        symOk       = [ & ]( NodeId id ) noexcept { return id == kNoNode || id < symbolCount; };
    const std::uint64_t endMark = in.u64();
    const bool shaped = in.ok && endMark == 0x454e'444d'4f44'454cull && in.p == in.e && ing.fileHealth.size() == fileCount && ing.nestRefusedFile.size() == fileCount
                     && ( ing.cloneKeys.empty() || ing.cloneKeys.size() == symbolCount )
                     && std::ranges::all_of( ing.aliasTargets, [ & ]( const AliasTarget& t ) { return t.id < symbolCount; } )
                     && std::ranges::all_of( ing.fnLocalScopes, [ & ]( const FnLocalScope& f ) { return f.id < symbolCount; } )
                     && std::ranges::all_of( ing.tangleBlocks, [ & ]( const TangleBlockFacts& f ) { return f.id < symbolCount; } )
                     && std::ranges::is_sorted( ing.tangleBlocks, {}, &TangleBlockFacts::id )
                     && std::ranges::all_of( ing.entryDeclTypes, [ & ]( NodeId id ) noexcept { return id < symbolCount; } )
                     && std::ranges::is_sorted( ing.entryDeclTypes )
                     && std::ranges::all_of( ing.routeUses, [ & ]( const RouteUse& u ) { return symOk( u.fromSymbol ) && u.fileId < fileCount; } )
                     && std::ranges::all_of( ing.includes, [ & ]( const Include& i ) { return i.fileId < fileCount; } )
                     && validRustTestFiles( ing, fileCount );
    return VALIDATE( shaped, "warmsnap: the model section does not parse to this crawl's shape" );
}

// MODEL PROBE (OPENCLAW-SNAP, RIPWIRE_SNAP_MODEL_PROBE=1; a test seam, no answer reads it): the model's reference rows in
// order, as one digest — site, role, name and value-use flag per row. A rich model spliced from MODEL + MODEL-RICH must hold
// the rows in the order the build makes (test/snapsharecheck.sh arm (G) compares a built run's line with a loaded run's).
inline void modelProbe( const IngestResult& ing )
{
    if( std::getenv( "RIPWIRE_SNAP_MODEL_PROBE" ) == nullptr )
    {
        return;
    }
    Out o;
    for( const Reference& r : ing.references )
    {
        o.u32( r.fileId );  o.u32( r.startByte );  o.u32( r.line );  o.u8( std::uint8_t( r.role ) );  o.u8( r.valueUse ? 1 : 0 );
        o.str( std::string_view( r.calleeName ) );
    }
    rw::emitTo( stderr, "ripwire: model-probe refs={} value_use_rows={} order={:016x}\n", ing.references.size(),
                std::ranges::count_if( ing.references, []( const Reference& r ) noexcept { return r.valueUse; } ), depwatch::digest64( o.bytes ) );
}

// Splice MODEL-RICH into the lean model readModel just filled: each value-use reference at its index in the rich order, and the
// lexical statistics. False: the section is not this model's, and the caller must not serve `ing` (it may hold half a splice).
inline bool readRich( std::string_view section, IngestResult& ing )
{
    PROFILE_SCOPE_DESCRIBE( "warmsnap: load the model-rich section (splice)" );
    In in{ section };
    const std::uint64_t        total = in.u64();
    std::vector<std::uint32_t> at;
    in.vec( at );
    std::vector<std::uint32_t> nameEnds;
    std::string_view           nameBlob;
    std::vector<std::uint64_t> refShapes;
    Stream                     refStream;
    if( !in.ok || !VALIDATE( total == ing.references.size() + at.size() && std::ranges::adjacent_find( at, std::greater_equal<>{} ) == at.end()
                                 && ( at.empty() || at.back() < total ),
                             "warmsnap: the model-rich section's reference places do not fit the model" )
        || !readTexts( in, nameEnds, nameBlob ) )
    {
        return false;
    }
    in.vec( refShapes );
    if( !readStream( in, refStream ) || !refShapesKnown( refShapes ) || !VALIDATE( !nameEnds.empty() && refStream.rowCount == at.size(), "warmsnap: the model-rich rows do not fit their places" ) )
    {
        return false;
    }
    const std::size_t symbolCount = ing.symbols.size(), fileCount = ing.files.size();
    RowTables         t( nameEnds, nameBlob, fileCount, symbolCount );
    // the splice, in place (REF-TRANSIENTS): readModel reserved `total` rows, so the lean rows move up to their places from the
    // back — a lean row only ever moves to a higher index, so the walk never overwrites one it has not moved yet — and each rich
    // slot is reset; then the rich rows decode straight into their slots. No second array of rows is ever alive.
    std::vector<Reference>& refs = ing.references;
    std::size_t             lean = refs.size(), next = at.size();
    refs.resize( std::size_t( total ) );
    for( std::size_t i = refs.size(); next > 0; )   // once every rich slot is placed, the lean rows below it are in place
    {
        --i;
        if( at[ next - 1 ] == i )
        {
            refs[ i ]          = Reference{};
            refs[ i ].valueUse = true;
            --next;
        }
        else if( --lean != i )
        {
            refs[ i ] = std::move( refs[ lean ] );
        }
    }
    if( !VALIDATE( decodeRefRows( refStream, refShapes, t, refs, at ), "warmsnap: a model-rich reference row does not decode to this model" ) )
    {
        return false;
    }
    memstats::note( "rich-splice" );   // REF-TRANSIENTS: the lifetime peak here holds the splice's own
    ing.hasLexStats = in.u8() != 0;
    in.vec( ing.lexTokenRowOffsets );
    in.vec( ing.lexTokenDict );
    Stream lexStream;
    readStream( in, lexStream );
    in.vec( ing.lexDocBodyDl );
    in.vec( ing.lexFileSig );
    const std::uint64_t endMark = in.u64();
    const bool shaped = in.ok && endMark == 0x454e'4452'4943'4821ull && in.p == in.e
                     && ( !ing.hasLexStats || ( ing.lexTokenRowOffsets.size() == symbolCount + 1 && ing.lexDocBodyDl.size() == symbolCount
                                                && lexStream.rowCount == symbolCount && ing.lexTokenRowOffsets.front() == 0
                                                && std::ranges::is_sorted( ing.lexTokenRowOffsets ) && ing.lexFileSig.size() == fileCount * kLexFileSigWords
                                                && ing.lexTokenRowOffsets.back() <= lexStream.bytes.size() / 2   // two varints an entry: no claim past the bytes
                                                && std::ranges::adjacent_find( ing.lexTokenDict, std::greater_equal<>{} ) == ing.lexTokenDict.end() ) )
                     && ( ing.hasLexStats || lexStream.rowCount == 0 );
    if( !VALIDATE( shaped, "warmsnap: the model-rich section does not parse to this model's shape" )
        || !VALIDATE( !ing.hasLexStats || readLexRows( lexStream, ing ), "warmsnap: the model-rich subtoken rows do not decode to this model" ) )
    {
        return false;
    }
    return true;
}

// A rich run needs MODEL-RICH beside the model (the value-use references and the lexical statistics): without an intact one
// for this tree the run builds its model from the blob, as before, and records the section (OPENCLAW-SNAP). Ok for a lean run.
inline Why richSectionWhy( Session& snap )
{
    if( !snap.richView )
    {
        return Why::Ok;
    }
    if( snap.richSection.empty() )
    {
        return Why::NoSection;
    }
    return sectionIntact( snap, Sec::Rich ) ? Why::Ok : Why::Checksum;
}

// OPENCLAW-SNAP: a rich run's own rows (the value-use references, the lexical statistics), beside the MODEL it stored or
// carries. A lean run has none to store, and one already on disk for this tree is carried as it is.
inline bool richStoredFor( Session& snap )
{
    return !snap.richView || ( snap.fileOk && snap.fileTreeKey == snap.treeKey && !snap.richSection.empty() && sectionIntact( snap, Sec::Rich ) );
}
inline void recordWarmRich( Session& snap, const IngestResult& result )
{
    if( richStoredFor( snap ) )
    {
        return;
    }
    recordSection( snap, Sec::Rich, [ & ]( Out& o ) { writeRich( o, result ); } );
}

}   // namespace rw::warmsnap
