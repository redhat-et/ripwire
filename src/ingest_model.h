#pragma once
#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_model.h is a SECTION of src/ingest.cpp's translation unit - include it only from ingest.cpp (see the ingest-family split note there)"
#endif

// ingest_model.h — the build-model tail of ingest(), moved VERBATIM out of the function body in the
// 2026-08-30 ingest() decomposition: everything after the doc post-pass that turns the merged raw
// fact lists into the deterministic IngestResult model — def dedup, the ObjC decl/def collapse,
// Symbol-id assignment (+ the B0 lex CSR flatten), the per-file def-span index with its sweep
// cursor, and the ordered emit of references/bindings/aliases/routes. Each phase is a named
// helper with the same body it had inline, so ingest() reads as the pipeline and each contract can
// be edited in isolation. Same contract as every ingest_*.h: reopens `namespace rw` and the unnamed
// namespace inside it — one TU, one unnamed namespace, internal linkage unchanged, zero new API
// surface — under the RIPWIRE_INGEST_TU guard.

namespace rw
{

namespace
{

struct RustTestMount
{
    std::uint32_t from, to;
    bool test;
};

struct RustTestReader
{
    std::uint32_t file;
    std::string directory;
    bool test, disabled = false;
};

struct RustTestMountGraph
{
    std::vector<RustTestMount> edges;
    std::vector<char> incoming;
    std::vector<std::uint32_t> off;
};

constexpr unsigned RustProductionMode = 1, RustTestsMode = 2, RustInputMode = 4;

inline std::vector<RustTestReader> rustFixtureReaders( const IngestResult& ing, const RustCrateRoots& roots,
                                                        std::span<const RawRustFixtureRead> reads )
{
    NearestManifest manifestOf( roots.manifestAt );
    std::vector<RustTestReader> readers;
    for( const auto& read : reads )
    {
        const auto source = rootRelPath( ing, read.fileId );
        const auto parent = includerDir( source );
        const auto manifest = manifestOf( source.substr( 0, parent.empty() ? 0 : parent.size() + 1 ) );
        if( manifest == kNoFile )
        {
            continue;
        }
        const auto dir = includerDir( rootRelPath( ing, roots.manifestFiles[manifest] ) );
        auto directory = dir.empty() ? lexicalNormalize( read.path ) : lexicalNormalize( std::string( dir ) + "/" + read.path );
        if( directory == "testdata" || directory.ends_with( "/testdata" ) )
        {
            readers.push_back( { read.fileId, std::move( directory ), read.testScope } );
        }
    }
    return readers;
}

// The RustSite resolve.h's buildPreciseIncludeAdjWithContext builds for a Rust `mod` include.
inline RustSite rustIncludeSite( const RustCrateRoots& roots, const Include& inc, std::vector<std::string_view>& inlineMods )
{
    const auto dir = roots.dirOf[inc.fileId];
    roots.inlineChainAt( inc.fileId, inc.byte, inlineMods );
    return { dir == kNoFile ? std::string_view() : std::string_view( roots.dirs[dir] ), dir != kNoFile,
             roots.isRoot[inc.fileId] != 0, inlineMods };
}

inline RustTestMountGraph buildRustTestMountGraph( const IngestResult& ing, const RustCrateRoots& roots,
                                                  const HashMap<std::string, std::uint32_t>& files )
{
    RustTestMountGraph mounts;
    mounts.incoming.resize( ing.files.size() );
    std::vector<std::string_view> inlineMods;
    for( const Include& inc : ing.includes )
    {
        const auto source = rootRelPath( ing, inc.fileId );
        if( !inc.target.starts_with( "mod:" ) || includeLangOf( source ) != IncludeLang::Rust )
        {
            continue;
        }
        inlineMods.clear();
        const RustSite site = rustIncludeSite( roots, inc, inlineMods );
        const auto to = resolveRustImport( source, inc.target, files, site );
        if( to != kNoFile && to != inc.fileId )
        {
            mounts.incoming[to] = 1;
            mounts.edges.push_back( { inc.fileId, to, inc.rustTestMount } );
        }
    }
    std::ranges::sort( mounts.edges, {}, &RustTestMount::from );
    mounts.off.resize( ing.files.size() + 1 );
    for( const auto& edge : mounts.edges )
    {
        ++mounts.off[edge.from + 1];
    }
    std::partial_sum( mounts.off.begin(), mounts.off.end(), mounts.off.begin() );
    return mounts;
}

struct RustTestReach
{
    const RustCrateRoots& roots;
    const RustTestMountGraph& mounts;
    std::vector<std::uint8_t> reached;
    std::vector<char> inputSeeds;
    std::vector<std::pair<std::uint32_t, unsigned>> work;

    RustTestReach( const RustCrateRoots& crateRoots, const RustTestMountGraph& graph, std::uint32_t count )
        : roots( crateRoots ), mounts( graph ), reached( count ), inputSeeds( count ) {}

    unsigned modes( std::uint32_t f ) const { return reached[f]; }

    void visit( std::uint32_t state, unsigned mode )
    {
        const auto fresh = mode & ~unsigned( reached[state] );
        if( fresh )
        {
            reached[state] |= std::uint8_t( fresh );
            work.emplace_back( state, fresh );
        }
    }

    void seedRoots( const IngestResult& ing )
    {
        for( std::uint32_t f = 0; f < inputSeeds.size(); ++f )
        {
            const auto path = rootRelPath( ing, f );
            if( path.ends_with( ".rs" ) && ( roots.isRoot[f] || ( !mounts.incoming[f] && !inputSeeds[f] ) ) )
            {
                visit( f, isTestPath( path ) ? RustTestsMode : RustProductionMode );
            }
            if( inputSeeds[f] )
            {
                visit( f, RustInputMode );
            }
        }
    }

    void classify( const IngestResult& ing )
    {
        std::ranges::fill( reached, 0 );
        work.clear();
        seedRoots( ing );
        for( std::size_t i = 0; i < work.size(); ++i )
        {
            const auto [ state, mode ] = work[i];
            if( mode == RustInputMode )
            {
                continue;
            }
            for( auto e = mounts.off[state]; e < mounts.off[state + 1]; ++e )
            {
                const auto& edge = mounts.edges[e];
                visit( edge.to, edge.test ? RustTestsMode : mode );
            }
        }
    }
};

// Keys borrow directory strings from readers after the last insertion into that vector.
using RustTestDataChildren = HashMap<std::string_view, std::vector<std::uint32_t>>;
using RustTestReaderModes = HashMap<std::string_view, unsigned>;

inline RustTestDataChildren indexRustTestDataChildren( const IngestResult& ing, std::uint32_t count, const std::vector<RustTestReader>& readers )
{
    RustTestDataChildren children;
    if( readers.empty() )
    {
        return children;
    }
    for( const auto& reader : readers )
    {
        children.try_emplace( reader.directory );
    }
    for( std::uint32_t f = 0; f < count; ++f )
    {
        if( const auto it = children.find( includerDir( rootRelPath( ing, f ) ) ); it != children.end() )
        {
            it->second.push_back( f );
        }
    }
    return children;
}

inline void seedRustTestInputs( const std::vector<RustTestReader>& readers, const RustTestDataChildren& children, RustTestReaderModes& readerModes,
                                RustTestReach& reach )
{
    readerModes.clear();
    for( const auto& reader : readers )
    {
        if( reader.disabled )
        {
            continue;
        }
        const bool test = reader.test || !( reach.modes( reader.file ) & RustProductionMode );
        readerModes[reader.directory] |= test ? RustTestsMode : RustProductionMode;
    }
    std::ranges::fill( reach.inputSeeds, 0 );
    for( const auto& [directory, mode] : readerModes )
    {
        if( mode == RustTestsMode )
        {
            for( auto f : children.find( directory )->second )
            {
                reach.inputSeeds[f] = 1;
            }
        }
    }
}

inline void disableRustTestInputReaders( std::vector<RustTestReader>& readers, const RustTestReach& reach )
{
    for( auto& reader : readers )
    {
        reader.disabled = reader.disabled || reach.modes( reader.file ) == RustInputMode;
    }
}

inline RustTestReaderModes stabilizeRustTestInputs( const IngestResult& ing, const RustTestDataChildren& children,
                                                   std::vector<RustTestReader>& readers, RustTestReach& reach )
{
    RustTestReaderModes readerModes;
    // A production reader vetoes data-only status. Seeding only removes reach, so a reader only loses its production bit
    // or is disabled as data, and the seeds settle. Stop when the seeds the last classify used are the ones its reach implies:
    // the returned modes and the reach then agree.
    std::vector<char> used;
    seedRustTestInputs( readers, children, readerModes, reach );
    while( !readers.empty() && used != reach.inputSeeds )
    {
        used = reach.inputSeeds;
        reach.classify( ing );
        disableRustTestInputReaders( readers, reach );
        seedRustTestInputs( readers, children, readerModes, reach );
    }
    return readerModes;
}

inline void emitRustTestFileRoles( IngestResult& ing, std::uint32_t count, const RustTestReach& reach )
{
    ing.rustTestFiles.assign( count, RustTestFileRole::Ordinary );
    for( std::uint32_t f = 0; f < count; ++f )
    {
        const auto mode = reach.modes( f );
        if( mode & RustProductionMode )
        {
            continue;
        }
        if( mode & RustTestsMode )
        {
            ing.rustTestFiles[f] = RustTestFileRole::Test;
        }
        else if( mode & RustInputMode )
        {
            ing.rustTestFiles[f] = RustTestFileRole::Input;
        }
    }
}

inline void emitRustTestInputReaders( IngestResult& ing, const std::vector<RustTestReader>& readers, const RustTestDataChildren& children,
                                      const RustTestReaderModes& readerModes )
{
    for( const auto& reader : readers )
    {
        const auto mode = readerModes.find( reader.directory );
        if( reader.disabled || mode == readerModes.end() || mode->second != RustTestsMode )
        {
            continue;
        }
        for( auto f : children.find( reader.directory )->second )
        {
            if( ing.rustTestFiles[f] == RustTestFileRole::Input )
            {
                ing.rustTestInputReaders.push_back( { f, reader.file } );
            }
        }
    }
    const auto key = []( const RustTestInputReader& p ) { return std::pair{ p.inputFileId, p.readerFileId }; };
    auto& pairs = ing.rustTestInputReaders;
    std::ranges::sort( pairs, {}, key );
    pairs.erase( std::ranges::unique( pairs, {}, key ).begin(), pairs.end() );
}

// Recompute across all files after reusing per-file facts: a one-file edit can change the status
// of an unchanged module. Production/test/input provenance are independent until the final cut.
inline void classifyRustTestFiles( IngestResult& ing, std::span<const RawRustFixtureRead> reads )
{
    if( reads.empty() && std::ranges::none_of( ing.includes, &Include::rustTestMount ) )
    {
        return;
    }

    const auto files = normalizedFileIndex( ing );
    const auto& roots = rustCrateRootsOf( ing, files );
    if( roots.empty() )
    {
        return;
    }
    const auto count = std::uint32_t( ing.files.size() );
    auto readers = rustFixtureReaders( ing, roots, reads );
    const auto mounts = buildRustTestMountGraph( ing, roots, files );
    RustTestReach reach( roots, mounts, count );
    reach.classify( ing );
    const auto children = indexRustTestDataChildren( ing, count, readers );
    const auto readerModes = stabilizeRustTestInputs( ing, children, readers, reach );
    emitRustTestFileRoles( ing, count, reach );
    emitRustTestInputReaders( ing, readers, children, readerModes );
}

// 3a) dedup definitions: some grammars' tags patterns overlap (Go: type_spec + the
//     struct/interface specializations both fire; Rust: a fn inside an impl matches both
//     the method and the function pattern). Two matches with the same (fileId, startByte,
//     name) are ONE definition. Collapse them, keeping the most specific kind so the
//     downstream graph sees one node per real symbol.
inline void dedupRawDefs( std::vector<RawDef>& rawDefs )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/build-model: dedup defs" );

    // identity = the declared identifier itself: (fileId, name-token start byte). Two tags
    // patterns that both name the same identifier are the same symbol regardless of which
    // wrapper node each captured. The specificity ladder lives in model.h::kindSpecificity
    // (task C hoist — VERBATIM, same values) so the dedup and the resolver tower order from one table.
    std::sort( rawDefs.begin(), rawDefs.end(),
               []( const RawDef& a, const RawDef& b ) noexcept
               {
                   if( a.fileId != b.fileId )
                   {
                       return a.fileId < b.fileId;
                   }
                   if( a.nameByte != b.nameByte )
                   {
                       return a.nameByte < b.nameByte;
                   }
                   if( a.lang == Lang::Elixir && b.lang == Lang::Elixir )
                   {
                       if( a.scope != b.scope ) { return a.scope < b.scope; }
                       if( a.name != b.name ) { return a.name < b.name; }
                   }
                   // same identity: most-specific kind first so unique() keeps it
                   const int specificityA = kindSpecificity( a.kind ), specificityB = kindSpecificity( b.kind );
                   if( specificityA != specificityB )
                   {
                       return specificityA > specificityB;
                   }
                   // same identity AND same specificity with DIFFERENT spans (Go: `type Foo struct{}` fires
                   // two capture rows): finish the total order on span — startByte ascending, endByte
                   // DESCENDING (widest span first) — so the unique() survivor is input-order independent.
                   if( a.startByte != b.startByte )
                   {
                       return a.startByte < b.startByte;
                   }
                   return a.endByte > b.endByte;
               } );

    const auto sameIdentity = []( const RawDef& a, const RawDef& b ) noexcept
    {
        return a.fileId == b.fileId && a.nameByte == b.nameByte
            && ( a.lang != Lang::Elixir || ( a.scope == b.scope && a.name == b.name ) );
    };
    rawDefs.erase( std::unique( rawDefs.begin(), rawDefs.end(), sameIdentity ), rawDefs.end() );
}

// 3a-bis) same-FILE decl/def collapse (ObjC only) — the intra-file mirror of graph.h's cross-file byName
//     collapse. In C++ a header decl and its .cpp def live in DIFFERENT files, so (fileId, nameByte)
//     already keeps them as two legitimate nodes (one per file) and the graph.h byName pass merges them
//     only for resolution. ObjC breaks that symmetry: the @interface decl and the @implementation def sit
//     in the SAME .m/.mm file with different name-token bytes, so 3a leaves BOTH as nodes — every ObjC
//     method (and the class itself) lands twice, doubling <s> nodes AND call edges (token waste + rank
//     distortion in every ObjC file). Collapse it here, at the same "one node per real symbol" seam: within
//     a file, if a (name, scope, kind) group has ANY body-present definition (bodyByte > startByte — the
//     same predicate as graph.h's hasBody, made correct for ObjC by the body-child fallback above), drop
//     that group's bodyLESS declarations and keep the definition(s). A group with NO def anywhere in the
//     file (an @interface method with no @implementation, a protocol-only method) keeps its decls untouched
//     — the exact "no def anywhere keeps decls" escape hatch graph.h uses.
//
//     GATED to ObjC defs deliberately. (1) SCOPE: gate (d) requires C++/Python output to stay byte-for-byte
//     identical, and this bug is ObjC-only. (2) CORRECTNESS: the (fileId, name, scope, kind) key does NOT
//     distinguish C++ OVERLOADS — a header with `svector() = default;` (bodyLESS) + `svector(const&){...}`
//     (body) would wrongly drop the defaulted ctor as a "shadowed decl". ObjC selectors don't overload by
//     signature within a class, so for ObjC the key uniquely pairs exactly one decl with one def. A `.mm`'s
//     C++ functions carry Lang::ObjC too, but a C++ overload set inside a .mm is out of this fixture's scope
//     and the same key limitation applies — so we restrict to the observed ObjC node shapes by language and
//     rely on the byte-identical + langcheck gates. Never manufactures a symbol the tags query didn't capture.
// INDEX-ALIAS-CONST: a RawDef whose bodyByte carries its alias target's start. ingest_sidecap.h sets it only on an alias row of a
// LangFacts::aliasTargetDefs language, which has no body field of its own; any other alias row (Go `type A = B`) has bodyByte 0
// (aliasdefcheck pins the Go row), so the kind and the span are the whole test.
inline bool rawDefIsAliasRow( const RawDef& d ) noexcept
{
    return d.kind == SymKind::Alias && d.bodyByte > d.startByte && d.bodyByte < d.endByte;
}

// A RawDef's body start — its Symbol's sigEndByte: the body field's start, or endByte for a bodyless def and for an alias row (whose
// bodyByte transports its target's start). QD-SHRINK-PAIR's base bodies (ingest_astquery.h tangleInputsInBlobs) cut the same span.
inline std::uint32_t rawDefBodyStart( const RawDef& d ) noexcept
{
    return ( d.bodyByte > d.startByte && !rawDefIsAliasRow( d ) ) ? d.bodyByte : d.endByte;
}

inline void collapseObjCDeclDefs( std::vector<RawDef>& rawDefs )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/build-model: objc decl-def collapse" );

    const auto hasBody = []( const RawDef& d ) noexcept { return d.bodyByte > d.startByte; };

    // (fileId, name, scope, kind) → does the group contain at least one body-present ObjC def? one pass.
    // Only ObjC defs are keyed; non-ObjC defs are never grouped and always pass through unchanged.
    HashMap<std::string, bool> groupHasDef;
    groupHasDef.reserve( rawDefs.size() );
    std::string key;
    const auto makeKey = [ &key ]( const RawDef& d )
    {
        key.clear();
        key.append( std::to_string( d.fileId ) ).push_back( '\x1f' );
        key.append( d.name ).push_back( '\x1f' );
        key.append( d.scope ).push_back( '\x1f' );
        key.push_back( char( '0' + int( d.kind ) ) );
        return std::string_view( key );
    };
    for( const RawDef& d : rawDefs )
    {
        if( d.lang != Lang::ObjC )
        {
            continue; // C++/Python/… never participate (SCOPE + overload-safety)
        }
        const std::string_view k = makeKey( d );
        const auto [ it, inserted ] = groupHasDef.try_emplace( std::string( k ), hasBody( d ) );
        if( !inserted && hasBody( d ) )
        {
            it->second = true;
        }
    }

    // keep a def group's DEFS only; keep a decl-only group whole (escape hatch). Stable: preserves order.
    std::vector<RawDef> kept;
    kept.reserve( rawDefs.size() );
    for( RawDef& d : rawDefs )
    {
        if( d.lang == Lang::ObjC )                                // only ObjC symbols are eligible to be dropped
        {
            const auto it = groupHasDef.find( std::string( makeKey( d ) ) );
            const bool groupDef = ( it != groupHasDef.end() ) && it->second;
            if( groupDef && !hasBody( d ) )
            {
                continue; // a decl shadowed by a same-file ObjC def → drop
            }
        }
        kept.push_back( std::move( d ) );
    }
    rawDefs = std::move( kept );
}

// 3b) assign Symbol ids in (fileId, line, name) order — deterministic (model.h) — then, on rich
//     ingests, flatten the per-def lex stats into the per-symbol CSR. The two stay in ONE helper so
//     the "rawDefs is aligned 1:1 with result.symbols after the sort" invariant the CSR flatten
//     rides on is established and consumed in the same scope (and the profile nesting is unchanged).
// member-variable round (card A3): split the FIELD defs out of rawDefs BEFORE symbols are assigned, so
// result.symbols — and every 1:1 array aligned with it (the lex CSR, the def-span index) — never holds a
// field. Stable: both halves keep dedupRawDefs' order. The returned vector is what assignFields consumes.
inline std::vector<RawDef> partitionFieldDefs( std::vector<RawDef>& rawDefs )
{
    std::vector<RawDef> fieldDefs;
    const auto isField = []( const RawDef& d ) noexcept { return d.kind == SymKind::Field; };
    const auto firstField = std::stable_partition( rawDefs.begin(), rawDefs.end(), [ & ]( const RawDef& d ) noexcept { return !isField( d ); } );
    fieldDefs.reserve( static_cast<std::size_t>( rawDefs.end() - firstField ) );
    std::move( firstField, rawDefs.end(), std::back_inserter( fieldDefs ) );
    rawDefs.erase( firstField, rawDefs.end() );
    return fieldDefs;
}

// The field side table (IngestResult::fields): the same (fileId, line, name, startByte) order assignSymbols
// uses, id = the index into `fields` (a FieldId — never a NodeId). Only the facts a member answer needs.
inline void assignFields( IngestResult& result, std::vector<RawDef>& fieldDefs )
{
    std::sort( fieldDefs.begin(), fieldDefs.end(),
               []( const RawDef& a, const RawDef& b ) noexcept
               {
                   if( a.fileId != b.fileId ) { return a.fileId < b.fileId; }
                   if( a.line != b.line )     { return a.line < b.line; }
                   if( a.name != b.name )     { return a.name < b.name; }
                   return a.startByte < b.startByte;
               } );
    result.fields.reserve( fieldDefs.size() );
    for( std::uint32_t fieldIndex = 0; fieldIndex < fieldDefs.size(); ++fieldIndex )
    {
        const RawDef& d = fieldDefs[ fieldIndex ];
        Symbol f;
        f.id           = fieldIndex;
        f.kind         = SymKind::Field;
        f.lang         = d.lang;
        f.fileId       = d.fileId;
        f.line         = d.line;
        f.sigStartByte = d.startByte;
        f.sigEndByte   = d.endByte;
        f.endByte      = d.endByte;
        f.loc          = d.loc;
        f.name         = d.name;
        f.scope        = d.scope;
        result.fields.push_back( std::move( f ) );
    }
}

// The spelling of the module-scope owner's name. Angle brackets are not a legal identifier in any indexed
// language, so this name can neither collide with real source nor be mistaken for a function to open.
inline constexpr const char* kModuleScopeName = "<file-scope>";

// 3a-quater) MODULE-SCOPE OWNERS — issue #60.
//
// A reference is attributed to the innermost @definition span that contains it (DefSweep, below). A call
// written OUTSIDE every definition therefore has no owner: `fromSymbol == kNoNode`, buildGraph buckets it
// `CallDisposition::FileScope`, and no edge is minted. Two ordinary source shapes land there — a module
// top-level statement (`setPhase('starting')`: framework registration, DI wiring, singleton init, route
// setup) and a call inside an ANONYMOUS callback body (`test("…", () => { assert.equal(bounded(…)) })`),
// since an arrow function is no tags.scm definition and so mints no span. Measured with --pin-census at
// 41def4c5d: 72.8% of vue-core's call sites, 54.8% of this repo's, 1.0% of llvm's.
//
// The fix is a missing NODE, not a missing analysis: mint ONE synthetic owner per file that has such a
// call, spanning the whole file. It sorts first in buildDefSpanIndex (startByte 0, widest endByte), so the
// sweep opens it first and every real definition still wins `activeSpanIndices.back()` — no reference that
// has an owner today can change owner. This is language-NEUTRAL by construction: it sits below every
// grammar, and twelve indexed languages were measured to carry the defect (sh, py, js, cpp, ts, rb, lua,
// java, php, kt, gd, c). Config/doc lanes emit no call edges, so the role/lang filter mints nothing there.
//
// TWO LANGUAGES ARE STATED RATHER THAN FIXED, because the gap is upstream of this pass and a silent scope
// would be indistinguishable from an oversight. A Ruby bare-word call written without parentheses
// (`rb_fn` on its own line) and a C# top-level-statements call (`CsFn();` in a file with no type
// declaration) produce NO Call reference at all — before this change and after — so there is nothing for
// the mint to own. Both are extraction gaps in the tags queries, not ownership gaps: a Ruby call WITH
// parentheses and a C# call inside a method are both minted normally. Go, Rust, Java and Swift have no
// executable top level to speak of (Go's `var x = f()` is owned by the var; a Rust item-level `m!()` IS
// minted, role macro), so their zero counts are the language, not a refusal.
//
// It owns REFERENCES only. Bindings and route uses keep the non-module answer (DefSweep::findOwnedDef),
// because `Binding::fromSymbol == kNoNode` is load-bearing for the file-scope var→fn table and the A5
// address-of escape guard in graph.h buildFnPtrTables.
inline void mintModuleScopeOwners( IngestResult& result, std::vector<RawDef>& rawDefs, const std::vector<RawRef>& rawRefs )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/build-model: module-scope owners" );

    // Runs between assignFields and assignSymbols: rawDefs is the post-dedup, post-field-partition set and
    // no Symbol exists yet, which is why this pass rebuilds the containment test from RawDefs instead of
    // reading the DefSpanIndex (that index needs the ids this pass changes).
    EXPECTS( result.symbols.empty(), "the symbol table is assigned after this pass, from the defs it appends to" );

    const std::size_t fileCount = result.files.size();
    if( fileCount == 0 || rawRefs.empty() )
    {
        return;
    }

    // Per-file definition intervals, start-sorted, with a running max of `end`. A position is covered by
    // some definition iff, among the intervals whose start <= pos, one reaches past pos — which the prefix
    // maximum answers in one comparison after the binary search.
    std::vector<std::size_t> fileDefStart( fileCount + 1, 0 );
    for( const RawDef& d : rawDefs )
    {
        if( d.fileId < fileCount )
        {
            ++fileDefStart[ d.fileId + 1 ];
        }
    }
    for( std::size_t fileId = 1; fileId <= fileCount; ++fileId )
    {
        fileDefStart[ fileId ] += fileDefStart[ fileId - 1 ];
    }

    struct DefIv
    {
        std::uint32_t startByte;
        std::uint32_t maxEnd;     // after the fold below: the furthest end among this file's spans up to here
    };
    std::vector<DefIv> ivs( fileDefStart[ fileCount ] );
    {
        std::vector<std::size_t> writeAt = fileDefStart;
        for( const RawDef& d : rawDefs )
        {
            if( d.fileId >= fileCount )
            {
                continue;
            }
            ivs[ writeAt[ d.fileId ]++ ] = { d.startByte, d.endByte };
        }
    }
    for( std::size_t fileId = 0; fileId < fileCount; ++fileId )
    {
        const auto begin = ivs.begin() + std::ptrdiff_t( fileDefStart[ fileId ] );
        const auto end   = ivs.begin() + std::ptrdiff_t( fileDefStart[ fileId + 1 ] );
        std::sort( begin, end,
                   []( const DefIv& a, const DefIv& b ) noexcept
                   {
                       if( a.startByte != b.startByte ) { return a.startByte < b.startByte; }
                       return a.maxEnd > b.maxEnd;
                   } );
        std::uint32_t running = 0;
        for( auto it = begin; it != end; ++it )
        {
            running    = ( it->maxEnd > running ) ? it->maxEnd : running;
            it->maxEnd = running;
        }
    }

    // Which files carry at least one file-scope reference that the CALL GRAPH could have used. The owner's
    // language is the MINIMUM Lang value among those references, not the first one seen: raw reference order
    // is a parallel-merge artifact, and the minimum is a property of the set.
    std::vector<std::uint8_t> needsOwner( fileCount, 0 );
    std::vector<std::uint8_t> ownerLang( fileCount, static_cast<std::uint8_t>( Lang::Unknown ) );
    for( const RawRef& r : rawRefs )
    {
        // The population is pincensus.h isResolvableCallReference's — the same predicate buildGraph's resolve
        // loop filters on — so every site it would bucket CallDisposition::FileScope gets an owner here, and
        // the two cannot drift apart into a call the graph counts but nothing owns. RefRole::Macro is in it
        // deliberately: a registration macro invoked at namespace scope is the same shape as a top-level call.
        if( r.fileId >= fileCount || r.isInherit || r.isDocLink || r.isCompose )
        {
            continue;
        }
        if( r.role != RefRole::Call && r.role != RefRole::Macro && r.role != RefRole::Inert )
        {
            continue;
        }
        if( !isCodeLang( r.lang ) )
        {
            continue;   // JSON/TOML/YAML/markdown emit no call or macro references at all, so this guard is
                        // inert today; it is here so a future data lane cannot mint a synthetic node in a
                        // file that has no executable scope to own.
        }
        const auto begin = ivs.begin() + std::ptrdiff_t( fileDefStart[ r.fileId ] );
        const auto end   = ivs.begin() + std::ptrdiff_t( fileDefStart[ r.fileId + 1 ] );
        const auto upper = rw::sortutil::upperBound( begin, end, r.startByte,
                                             []( std::uint32_t pos, const DefIv& iv ) noexcept { return pos < iv.startByte; } );
        if( upper != begin && ( upper - 1 )->maxEnd > r.startByte )
        {
            continue;   // some definition contains this reference — it already has an owner
        }
        ASSUME( upper == begin || ( upper - 1 ) >= begin, "upper_bound stays inside this file's own interval range" );
        const std::uint8_t lang = static_cast<std::uint8_t>( r.lang );
        if( needsOwner[ r.fileId ] == 0 || lang < ownerLang[ r.fileId ] )
        {
            ownerLang[ r.fileId ] = lang;
        }
        needsOwner[ r.fileId ] = 1;
    }

    // Append in ascending fileId — a total order that does not depend on reference order.
    const std::size_t defCountBefore = rawDefs.size();
    std::size_t       minted         = 0;
    for( std::uint32_t fileId = 0; fileId < fileCount; ++fileId )
    {
        if( needsOwner[ fileId ] == 0 )
        {
            continue;
        }
        RawDef d;
        d.fileId    = fileId;
        d.line      = 1;
        d.startByte = 0;
        // The span is only ever read by buildDefSpanIndex; the emitted Symbol extent is zeroed in
        // assignSymbols. An end past any real offset means the sweep never closes it before the file does,
        // which is what "the module scope runs to the end of the file" means without reading the file size.
        d.endByte   = std::numeric_limits<std::uint32_t>::max();
        d.kind      = SymKind::ModuleScope;
        d.lang      = static_cast<Lang>( ownerLang[ fileId ] );
        d.name      = kModuleScopeName;
        rawDefs.push_back( std::move( d ) );
        ++minted;
    }
    ENSURES( rawDefs.size() == defCountBefore + minted, "this pass only APPENDS: it never drops or rewrites a real definition" );
}

inline void assignSymbols( IngestResult& result, std::vector<RawDef>& rawDefs, bool captureValueUses )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/build-model: assign symbols" );

    std::sort( rawDefs.begin(), rawDefs.end(),
               []( const RawDef& a, const RawDef& b ) noexcept
               {
                   if( a.fileId != b.fileId )
                   {
                       return a.fileId < b.fileId;
                   }
                   if( a.line != b.line )
                   {
                       return a.line < b.line;
                   }
                   if( a.name != b.name )
                   {
                       return a.name < b.name;
                   }
                   if( a.startByte != b.startByte ) { return a.startByte < b.startByte; }
                   return a.scope < b.scope;   // shared Elixir implementation bodies have distinct module scopes
               } );

    result.symbols.reserve( rawDefs.size() );
    result.cloneKeys.resize( rawDefs.size() );   // CLONES-PERSIST: aligned 1:1 with result.symbols
    for( std::uint32_t i = 0; i < rawDefs.size(); ++i )
    {
        const RawDef& d = rawDefs[ i ];
        result.cloneKeys[ i ] = d.cloneKey;
        Symbol s;
        s.id     = i;
        s.kind   = d.kind;
        s.lang   = d.lang;
        s.fileId = d.fileId;
        s.line   = d.line;
        s.sigStartByte = d.startByte;
        s.sigEndByte   = rawDefBodyStart( d );   // an alias row's whole declaration is its signature (no body)
        s.endByte      = d.endByte;
        s.cx           = d.cx;
        s.ccx          = d.ccx;
        s.loc          = d.loc;      // Q4: physical line span
        s.locals       = std::uint16_t( d.locals > 65535u ? 65535u : d.locals );   // Phase 1: local-decl floor count (C/C++ only; LangFacts::localsCounted); u16 saturating (model.h)
        s.steer        = d.steer;    // QD-TANGLE steering locals (model.h Symbol::steer; 0 where langfacts.h steerDecl is None and at 50 lines or fewer)
        s.dispatchShare = tangleDispatchShare( d.deepLoc, d.deepDispatch, d.nestArmCut );   // QD-TANGLE (model.h)
        if( d.maxBlock10 != kTangleNoCap )   // QD-TANGLE BLOCK FACTS: the side table, ascending id like aliasTargets
        {
            result.tangleBlocks.push_back( TangleBlockFacts{ s.id, std::uint16_t( std::min( d.maxBlock10, kTangleBlockMax10 ) ), d.cross, 0 } );
        }
        s.ppAlt        = d.ppAlt;    // ppalt disclosure: preproc alternative branches in the body (model.h)
        s.params       = d.params;   // Q4: parameter count (fns/methods)
        s.paramsMin    = std::uint8_t( d.paramsMin < 15 ? d.paramsMin : 15 );   // B2.2: fewest arguments a call can pass (0 = no bound); a 4-bit field — saturating LOWERS it, which only keeps candidates
        s.arityExact   = d.arityExact;   // B2.2: params is a fixed call-comparable arity
        // Both are 1-bit fields on Symbol, so this assignment is where a RawDef byte gets TRUNCATED: a cached blob that
        // carries 2 would read as 0. Coerce "any non-zero" to 1 here — testScope's reading has always been "non-zero
        // means the convention encloses it" — so a corrupt or hand-edited record errs toward the claim, never past it.
        s.testScope    = ( d.testScope != 0 ) ? 1 : 0;       // L8: an in-file test convention encloses this def
        s.internalLinkage = ( d.internalLinkage != 0 ) ? 1 : 0;   // C/C++ anonymous-namespace or namespace-scope `static` def (model.h)
        s.scopeRootsStd   = ( d.scopeRootsStd   != 0 ) ? 1 : 0;   // #150: this def's full enclosing-namespace chain roots at std (model.h)
        s.rankFlags       = std::uint8_t( d.rankFlags & 0x0Fu );  // DOCS-UNITS-FIX: kRankFlag* (model.h), set by the doc post-pass
        // RANK-PROTO: a schema definition (.proto: langfacts.h generatedSchema) is no lexical document. --for reaches it through
        // the generated-name rung, --defs/--whereis/--expand and a file-qualified ask, never by competing with code for slots or
        // shifting the code's IDF. Set here, not at the parse, because the cache record never holds rankFlags (ingest_cache.h).
        if( langFacts( d.lang ).generatedSchema )
        {
            s.rankFlags |= kRankFlagNotLexRanked;
        }
        s.maxNest      = d.maxNest;  // Q4: max control nesting (fns/methods)
        s.humps        = d.humps;   // nesting profile: regions reaching quality::kNestBar (model.h)
        s.deepLoc      = d.deepLoc; // nesting profile: lines inside them, a FLOOR (model.h)
        s.ev           = d.ev;      // essential complexity, a FLOOR (model.h; 0 outside LangFacts::evCounted)
        s.evWhy        = d.evWhy;   // per-tag contributing-jump counts (model.h kEvWhyTagTable order)
        s.name   = d.name;
        s.scope  = d.scope;
        // A module-scope owner's SPAN belongs to the attribution index, not to the document. The RawDef
        // runs to the end of the file so the sweep can own every top-level statement; the Symbol's own
        // extent is EMPTY, so `--expand` on it returns no body (there is nothing to open — the honest
        // answer, and the one that keeps an agent from reading it as a function), the lexical index has no
        // document for it, and every body-shaped metric (LOC, complexity, dead code) reads zero. The two
        // are separate reads — buildDefSpanIndex reads RawDefs, every display surface reads the Symbol.
        // INDEX-ALIAS-CONST: an alias row's RawDef bodyByte is its target's start (ingest_sidecap.h captureTagsFacts); the Symbol keeps the
        // whole declaration as its signature and no body, and the target start goes to the side table (model.h AliasTarget)
        if( rawDefIsAliasRow( d ) )
        {
            result.aliasTargets.push_back( AliasTarget{ s.id, d.bodyByte } );
        }
        if( d.kind == SymKind::ModuleScope )
        {
            s.sigStartByte = 0;
            s.sigEndByte   = 0;
            s.endByte      = 0;
        }
        if( d.fnScopeEnd != 0 )   // a function-local def: its binding function's span, ascending id by construction
        {
            s.fnLocal = 1;
            result.fnLocalScopes.push_back( FnLocalScope{ s.id, d.fnScopeStart, d.fnScopeEnd } );
        }
        // #452: the Swift @main entry-type fact rides a sorted-id side table (model.h entryDeclTypes,
        // the fnLocalScopes shape) — pushed ONLY for a def that carries it (ids ascend with the loop,
        // so the list stays sorted) and an empty vector on a repo with no Swift.
        if( d.entryDecl != 0 ) { result.entryDeclTypes.push_back( s.id ); }
        result.symbols.push_back( std::move( s ) );
    }

    // B0.1/B0.2 (rich ingests only): flatten the per-def stats into the per-symbol CSR (rawDefs is
    // aligned 1:1 with result.symbols after the sort above) and derive the per-FILE pre-filter
    // signatures from the same hashes — the B0.1 Bloom is a pure function of the persisted postings,
    // so it costs the cache format nothing and can never disagree with the stats it gates.
    if( captureValueUses )
    {
        PROFILE_SCOPE_DESCRIBE( "ingest/build-model: lex stats CSR + file signatures (B0)" );

        const std::size_t symbolCount = result.symbols.size();
        std::size_t       pairCount   = 0;
        for( const RawDef& d : rawDefs )
        {
            pairCount += d.lex.tokenHashes.size();
        }

        result.hasLexStats = true;
        result.lexDocBodyDl.resize( symbolCount );
        result.lexTokenRowOffsets.resize( symbolCount + 1 );
        result.lexTokenIds.resize( pairCount );
        result.lexTokenTfs.reserve( pairCount );
        result.lexFileSig.assign( result.files.size() * kLexFileSigWords, 0 );

        // OPENCLAW-SNAP memory: the distinct hashes once, ascending (each row is sorted and duplicate-free, so a set of them is
        // the dictionary); every entry then stores its 4 B index, and ascending ids stay ascending hashes
        {
            HashSet<std::uint64_t> distinct;
            distinct.reserve( pairCount / 8 + 1024 );
            for( const RawDef& d : rawDefs )
            {
                for( const std::uint64_t hash : d.lex.tokenHashes )
                {
                    distinct.insert( hash );
                }
            }
            result.lexTokenDict.assign( distinct.begin(), distinct.end() );
            std::ranges::sort( result.lexTokenDict );
        }

        result.lexTokenRowOffsets[ 0 ] = 0;
        for( std::size_t i = 0; i < symbolCount; ++i )
        {
            const RawDefLex& lx = rawDefs[ i ].lex;
            result.lexDocBodyDl[ i ] = lx.dlWeighted;
            result.lexTokenTfs.insert( result.lexTokenTfs.end(), lx.tokenTfs.begin(), lx.tokenTfs.end() );
            result.lexTokenRowOffsets[ i + 1 ] = std::uint32_t( result.lexTokenTfs.size() );

            const std::uint32_t fileId = rawDefs[ i ].fileId;
            if( fileId < result.files.size() )
            {
                std::uint64_t* const sig = result.lexFileSig.data() + std::size_t( fileId ) * kLexFileSigWords;
                for( const std::uint64_t hash : lx.tokenHashes )
                {
                    sig[lexSigWord( hash )] |= lexSigBit( hash );
                }
            }
        }
        // each entry's index: one ordered search per entry, rows in parallel (each row writes only its own entries)
        rw::parallelFor( symbolCount, std::max<unsigned>( std::thread::hardware_concurrency(), 1u ), 256, [ & ]( std::size_t i ) noexcept
        {
            const std::vector<std::uint64_t>& hashes = rawDefs[ i ].lex.tokenHashes;
            std::uint32_t* const              out    = result.lexTokenIds.data() + result.lexTokenRowOffsets[ i ];
            for( std::size_t k = 0; k < hashes.size(); ++k )
            {
                out[ k ] = std::uint32_t( rw::sortutil::lowerBound( result.lexTokenDict.begin(), result.lexTokenDict.end(), hashes[ k ] ) - result.lexTokenDict.begin() );
            }
        } );
    }
}

// 4) attribute each reference to its enclosing definition (innermost span containing it).
//    Per file: the enclosing def is the one with the latest startByte <= ref.startByte
//    whose endByte > ref.startByte. We index defs by file via a sorted view.
struct DefSpan
{
    std::uint32_t startByte;
    std::uint32_t endByte;
    NodeId        id;
    std::uint8_t  moduleScope;   // 1 ⇒ the file's synthetic module-scope owner, which only REFERENCES may take
};

// group def spans by fileId in one flat array (rawDefs aligned 1:1 with result.symbols after the
// assignSymbols sort). The previous vector<vector<...>> shape allocated twice per file; offsets keep the
// same per-file ranges with contiguous storage, which matters on C++ repos with many small headers.
struct DefSpanIndex
{
    std::vector<std::size_t> fileSpanStart;   // per-fileId [begin,end) offsets into spans — size nfiles+1
    std::vector<DefSpan>     spans;           // grouped by fileId, start-sorted within each file's range
};

inline DefSpanIndex buildDefSpanIndex( const IngestResult& result, const std::vector<RawDef>& rawDefs )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/build-model: def-span index" );

    DefSpanIndex index;
    index.fileSpanStart.assign( result.files.size() + 1, 0 );
    for( const RawDef& d : rawDefs )
    {
        ++index.fileSpanStart[ d.fileId + 1 ];
    }
    for( std::size_t fileId = 1; fileId < index.fileSpanStart.size(); ++fileId )
    {
        index.fileSpanStart[ fileId ] += index.fileSpanStart[ fileId - 1 ];
    }

    index.spans.resize( rawDefs.size() );
    std::vector<std::size_t> fileSpanWrite = index.fileSpanStart;
    for( std::uint32_t i = 0; i < rawDefs.size(); ++i )
    {
        const std::size_t spanIndex = fileSpanWrite[ rawDefs[ i ].fileId ]++;
        index.spans[ spanIndex ] = { rawDefs[ i ].startByte, rawDefs[ i ].endByte, result.symbols[ i ].id,
                                     static_cast<std::uint8_t>( rawDefs[ i ].kind == SymKind::ModuleScope ? 1 : 0 ) };
    }

    for( std::size_t fileId = 0; fileId < result.files.size(); ++fileId )
    {
        const std::size_t begin = index.fileSpanStart[ fileId ];
        const std::size_t end   = index.fileSpanStart[ fileId + 1 ];
        // A4-F23a: startByte alone is not a total order — equal-start spans (a markdown file node and its
        // first-line heading both at byte 0) would get stdlib-dependent innermost attribution. Tie-break on
        // endByte DESCENDING (wider container first, so the sweep opens it before the nested span), then id
        // for totality → cross-platform byte-identical output.
        std::sort( index.spans.begin() + begin, index.spans.begin() + end,
                   []( const DefSpan& a, const DefSpan& b ) noexcept
                   {
                       if( a.startByte != b.startByte )
                       {
                           return a.startByte < b.startByte;
                       }
                       if( a.endByte != b.endByte )
                       {
                           return a.endByte > b.endByte;
                       }
                       return a.id < b.id;
                   } );
    }
    return index;
}

// 4a) extent honesty (src/extentsuspect.h, gate test/extentcheck.sh): classify every file's definitions against
//     the containment rules and record the failed reasons on the Symbol. Rides the span order buildDefSpanIndex
//     just produced (startByte ascending, endByte descending — exactly the order the classifier's stack needs), so
//     the pass adds no sort of its own. Every input is a fact the cache already carries (the extents, nameByte,
//     RawDef::recovered), so the bits are recomputed on every load and never persisted: a warm run and a cold run
//     classify identically, and a rule change needs no parser bump.
inline void markExtentSuspects( IngestResult& result, const std::vector<RawDef>& rawDefs, const DefSpanIndex& index )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/build-model: extent honesty (containment check)" );

    std::vector<extent::ExtentDef> fileDefs;
    std::vector<std::size_t>       spanOfDef;   // fileDefs index → its span index, module-scope owners skipped
    std::vector<std::uint8_t>      fileBits;
    extent::ExtentScratch          scratch;
    for( std::size_t fileId = 0; fileId < result.files.size(); ++fileId )
    {
        const std::size_t begin = index.fileSpanStart[ fileId ];
        const std::size_t end   = index.fileSpanStart[ fileId + 1 ];
        if( end == begin )
        {
            continue;
        }

        // A module-scope owner is not a parsed definition, so it is not classified and cannot perturb the
        // classification of the real ones: it is left out of fileDefs entirely, and spanOfDef carries the
        // mapping back. Its own extentSuspect bit stays 0 — there is no extent to be suspicious of.
        fileDefs.clear();
        spanOfDef.clear();
        for( std::size_t spanIndex = begin; spanIndex < end; ++spanIndex )
        {
            if( index.spans[ spanIndex ].moduleScope != 0 )
            {
                continue;
            }
            const NodeId  id = index.spans[ spanIndex ].id;
            const Symbol& s  = result.symbols[ id ];
            const RawDef& d  = rawDefs[ id ];   // aligned 1:1 with result.symbols after assignSymbols' sort
            fileDefs.push_back( { s.sigStartByte, s.sigEndByte, s.endByte, d.nameByte, s.kind, s.lang, d.recovered, s.name, s.scope } );
            spanOfDef.push_back( spanIndex );
        }
        if( fileDefs.empty() )
        {
            continue;
        }
        fileBits.assign( fileDefs.size(), 0 );
        extent::classifyFileExtents( fileDefs, fileBits, scratch );
        ENSURES( spanOfDef.size() == fileBits.size(), "one classified bit per def we handed the classifier" );
        for( std::size_t defIndex = 0; defIndex < spanOfDef.size(); ++defIndex )
        {
            result.symbols[ index.spans[ spanOfDef[ defIndex ] ].id ].extentSuspect = std::uint8_t( fileBits[ defIndex ] & 0x0Fu );   // four reason bits (extentsuspect.h)
        }
    }
}

// innermost enclosing def of a byte position: the container span with the LARGEST start ≤ pos whose end
// is past pos (spans are start-sorted per file). Refs/bindings are consumed in deterministic
// (fileId,startByte,...) order, so a single per-file sweep replaces one binary search per fact. The active
// stack's back is the latest-start span still open, which is exactly the previous lookup's chosen container.
struct DefSweep
{
    const std::vector<DefSpan>&    spans;
    const std::vector<std::size_t>& fileStart;
    std::uint32_t                  currentFileId = std::numeric_limits<std::uint32_t>::max();
    std::size_t                    nextSpanIndex = 0;
    std::size_t                    endSpanIndex  = 0;
    std::vector<std::size_t>       activeSpanIndices;

    NodeId find( std::uint32_t fileId, std::uint32_t pos )
    {
        if( fileId != currentFileId )
        {
            currentFileId = fileId;
            nextSpanIndex = fileStart[ fileId ];
            endSpanIndex  = fileStart[ fileId + 1 ];
            activeSpanIndices.clear();
        }

        while( nextSpanIndex < endSpanIndex && spans[ nextSpanIndex ].startByte <= pos )
        {
            activeSpanIndices.push_back( nextSpanIndex++ );
        }
        while( !activeSpanIndices.empty() && spans[ activeSpanIndices.back() ].endByte <= pos )
        {
            activeSpanIndices.pop_back();
        }

        return activeSpanIndices.empty() ? kNoNode : spans[ activeSpanIndices.back() ].id;
    }

    // The same sweep, refusing the synthetic module-scope owner. A module owner starts at byte 0 and never
    // closes, so it is the BOTTOM of the active stack: if it is `back()`, nothing else is open and the
    // honest answer for this caller is "no enclosing definition". Bindings and route uses read this one,
    // because graph.h's file-scope var→fn table and the A5 address-of escape guard both key on
    // `Binding::fromSymbol == kNoNode` — giving those records an owner would silently delete both.
    NodeId findOwnedDef( std::uint32_t fileId, std::uint32_t pos )
    {
        const NodeId id = find( fileId, pos );
        if( id != kNoNode && spans[ activeSpanIndices.back() ].moduleScope != 0 )
        {
            return kNoNode;
        }
        return id;
    }
};

// references: emit in deterministic (fileId, startByte, name) order. A RawRef is FAT (5 std::strings ≈
// 160 B), so we order a uint32 INDEX permutation instead of the objects themselves. Bucket by file first,
// radix-sort each file's indices by the numeric startByte, then comparison-sort only equal-byte name ties.
// Same ordering contract as the old comparator, but it moves the hot path onto byte histograms.
inline std::vector<std::uint32_t> orderReferences( const std::vector<RawRef>& rawRefs, std::size_t fileCount )
{
    std::vector<std::uint32_t> refOrder( rawRefs.size() );
    PROFILE_SCOPE_DESCRIBE( "ingest/build-model: sort ref index" );

    std::vector<std::size_t> refStartByFile( fileCount + 1, 0 );
    for( const RawRef& r : rawRefs )
    {
        ++refStartByFile[ r.fileId + 1 ];
    }
    for( std::size_t fileId = 1; fileId < refStartByFile.size(); ++fileId )
    {
        refStartByFile[ fileId ] += refStartByFile[ fileId - 1 ];
    }

    std::vector<std::size_t> refWriteByFile = refStartByFile;
    for( std::uint32_t i = 0; i < rawRefs.size(); ++i )
    {
        refOrder[ refWriteByFile[ rawRefs[ i ].fileId ]++ ] = i;
    }

    std::vector<std::uint32_t> refScratch( rawRefs.size() );
    // A4-F23b: (startByte,name) is NOT a total order — Python `class A(Foo)` captures `Foo` twice at one
    // byte with different roles (Extends + Read), so the stdlib sort's residual order was implementation-
    // dependent. Extend the key with role then isInherit for a total, cross-platform-stable ordering.
    const auto lessRefResidual = [ &rawRefs ]( const RawRef& a, const RawRef& b ) noexcept
    {
        if( a.name != b.name )
        {
            return a.name < b.name;
        }
        if( a.role != b.role )
        {
            return static_cast<std::uint8_t>( a.role ) < static_cast<std::uint8_t>( b.role );
        }
        return static_cast<int>( a.isInherit ) < static_cast<int>( b.isInherit );
    };
    const auto lessRefByByteName = [ &rawRefs, &lessRefResidual ]( std::uint32_t ia, std::uint32_t ib ) noexcept
    {
        const RawRef& a = rawRefs[ ia ];
        const RawRef& b = rawRefs[ ib ];
        if( a.startByte != b.startByte )
        {
            return a.startByte < b.startByte;
        }
        return lessRefResidual( a, b );
    };
    const auto lessRefByName = [ &rawRefs, &lessRefResidual ]( std::uint32_t ia, std::uint32_t ib ) noexcept
    {
        return lessRefResidual( rawRefs[ ia ], rawRefs[ ib ] );
    };
    const auto radixSortRefSegment = [ & ]( std::size_t begin, std::size_t end )
    {
        constexpr std::size_t kRadixThreshold = 64;
        const std::size_t count = end - begin;
        if( count < kRadixThreshold )
        {
            std::sort( refOrder.begin() + begin, refOrder.begin() + end, lessRefByByteName );
            return;
        }

        bool isAlreadySorted = true;
        for( std::size_t i = begin + 1; i < end; ++i )
        {
            if( lessRefByByteName( refOrder[ i ], refOrder[ i - 1 ] ) )
            {
                isAlreadySorted = false;
                break;
            }
        }
        if( isAlreadySorted )
        {
            return;
        }

        std::uint32_t* src = refOrder.data() + begin;
        std::uint32_t* dst = refScratch.data() + begin;
        bool inScratch = false;

        for( unsigned shift = 0; shift < 32; shift += 8 )
        {
            std::uint32_t hist[ 256 ] = {};
            for( std::size_t i = 0; i < count; ++i )
            {
                ++hist[ ( rawRefs[ src[ i ] ].startByte >> shift ) & 0xffu ];
            }

            bool singleBucket = false;
            for( std::uint32_t h : hist )
            {
                if( h == count ) { singleBucket = true; break; }
            }
            if( singleBucket )
            {
                continue;
            }

            std::uint32_t offsets[ 256 ];
            std::uint32_t sum = 0;
            for( std::size_t i = 0; i < 256; ++i )
            {
                offsets[ i ] = sum;
                sum += hist[ i ];
            }
            for( std::size_t i = 0; i < count; ++i )
            {
                const std::uint32_t idx = src[ i ];
                const std::uint32_t bin = ( rawRefs[ idx ].startByte >> shift ) & 0xffu;
                dst[ offsets[ bin ]++ ] = idx;
            }
            std::swap( src, dst );
            inScratch = !inScratch;
        }

        if( inScratch )
        {
            std::copy( src, src + count, refOrder.data() + begin );
        }

        std::size_t tieBegin = begin;
        while( tieBegin < end )
        {
            std::size_t tieEnd = tieBegin + 1;
            const std::uint32_t byte = rawRefs[ refOrder[ tieBegin ] ].startByte;
            while( tieEnd < end && rawRefs[ refOrder[ tieEnd ] ].startByte == byte )
            {
                ++tieEnd;
            }
            if( tieEnd - tieBegin > 1 )
            {
                std::sort( refOrder.begin() + tieBegin, refOrder.begin() + tieEnd, lessRefByName );
            }
            tieBegin = tieEnd;
        }
    };

    for( std::size_t fileId = 0; fileId < fileCount; ++fileId )
    {
        const std::size_t begin = refStartByFile[ fileId ];
        const std::size_t end   = refStartByFile[ fileId + 1 ];
        radixSortRefSegment( begin, end );
    }
    return refOrder;
}

// A multi-target defimpl shares written spans; give each implementation its own attributed references.
//
// ORDER: the clones are spliced in BESIDE the reference they were cloned from, never appended to the tail.
// emitReferences hands this function a vector in (fileId, startByte, name, role, isInherit) order, and two
// consumers read that order rather than re-deriving it: graph.h's chaUpDeclared records a derived type's
// direct bases in source order (`super()` resolution), and editpreview.h splices a re-parsed file in by
// partitioning ing.references on fileId, which only reproduces a real re-ingest while each file's refs are
// one contiguous ascending run. A clone shares its original's whole sort key — only fromSymbol and the
// rewritten qualifier differ — so the position next to it is exactly where a sort would have put it.
inline void expandElixirImplementationReferences( IngestResult& result )
{
    HashMap<std::string, std::vector<NodeId>> sharedSpans;
    const auto keyOf = []( const Symbol& symbol )
    {
        return std::to_string( symbol.fileId ) + ":" + std::to_string( symbol.sigStartByte ) + ":" + std::to_string( symbol.endByte );
    };
    std::size_t count = 0;
    for( const Symbol& symbol : result.symbols ) { count += symbol.lang == Lang::Elixir ? 1 : 0; }
    if( count == 0 ) { return; }
    sharedSpans.reserve( count );
    for( const Symbol& symbol : result.symbols )
    {
        if( symbol.lang == Lang::Elixir ) { sharedSpans[ keyOf( symbol ) ].push_back( symbol.id ); }
    }
    std::vector<std::pair<std::size_t, Reference>> expanded;   // (index of the original, the clone) — spliced in below
    for( std::size_t refIndex = 0; refIndex < result.references.size(); ++refIndex )
    {
        Reference& ref = result.references[ refIndex ];
        if( ref.lang != Lang::Elixir || ref.fromSymbol >= result.symbols.size() ) { continue; }
        const auto found = sharedSpans.find( keyOf( result.symbols[ ref.fromSymbol ] ) );
        if( found == sharedSpans.end() || found->second.size() < 2 ) { continue; }
        const auto& nodes = found->second;
        const std::string& primary = result.symbols[ nodes.front() ].scope;
        const Reference original = ref;
        for( NodeId node : nodes )
        {
            Reference clone = original;
            clone.fromSymbol = node;
            const std::string& scope = result.symbols[ node ].scope;
            if( clone.recv == RecvKind::None && clone.role != RefRole::Import && clone.role != RefRole::Extends ) { clone.qualifier = scope; }
            else if( clone.recv == RecvKind::ElixirSelfModule && !primary.empty() && clone.qualifier.str().starts_with( primary ) )
            {
                clone.qualifier = std::string( clone.qualifier ).replace( 0, primary.size(), scope );
            }
            if( node == original.fromSymbol ) { ref = std::move( clone ); }
            else { expanded.emplace_back( refIndex, std::move( clone ) ); }
        }
    }
    if( expanded.empty() ) { return; }
    std::vector<Reference> merged;
    merged.reserve( result.references.size() + expanded.size() );
    std::size_t nextClone = 0;                                 // expanded is already in ascending original-index order
    for( std::size_t refIndex = 0; refIndex < result.references.size(); ++refIndex )
    {
        merged.push_back( std::move( result.references[ refIndex ] ) );
        while( nextClone < expanded.size() && expanded[ nextClone ].first == refIndex )
        {
            merged.push_back( std::move( expanded[ nextClone ].second ) );
            ++nextClone;
        }
    }
    result.references = std::move( merged );
}

// Put the rows in reverse output order in place: rows[ n - 1 - k ] ends up holding the row refOrder puts at k. Cycle by cycle,
// one move per row and no second array (REF-TRANSIENTS). refOrder is spent: each slot placed marks itself done there.
inline void placeRefsReversed( std::vector<RawRef>& rows, std::vector<std::uint32_t>& refOrder )
{
    const std::size_t n = rows.size();
    ASSUME( refOrder.size() == n, "placeRefsReversed: refOrder is orderReferences' permutation of every row" );
    const auto sourceOf = [ & ]( std::size_t slot ) noexcept -> std::uint32_t& { return refOrder[ n - 1 - slot ]; };
    for( std::size_t start = 0; start < n; ++start )
    {
        if( sourceOf( start ) == start )
        {
            continue;   // in place already, or placed by an earlier cycle
        }
        RawRef      held = std::move( rows[ start ] );
        std::size_t slot = start;
        for( ;; )
        {
            const std::size_t from = sourceOf( slot );
            sourceOf( slot )       = std::uint32_t( slot );
            if( from == start )
            {
                rows[ slot ] = std::move( held );
                break;
            }
            rows[ slot ] = std::move( rows[ from ] );
            slot         = from;
        }
    }
}

// emitReferences hands the dead tail of rawRefs back to the OS every this many rows (4 MiB of 64 B rows)
inline constexpr std::size_t kRefDiscardStride = 65536;

// rawRefs is consumed here (never read again) → MOVE its strings and its cold block into each Reference instead of copying.
// REF-TRANSIENTS: the rows never live twice. They are put in reverse output order in place, then taken from the back: each row
// leaves rawRefs (pop_back) as its Reference lands in result.references, whose reserved pages are touched only as rows land,
// and every kRefDiscardStride rows the emptied tail's pages go back to the OS (os::vm_discard). The peak was rawRefs and the
// references both whole (2 x 64 B a row); now it is one array, plus one batch.
inline void emitReferences( IngestResult& result, std::vector<RawRef>& rawRefs, std::vector<std::uint32_t>& refOrder, const DefSpanIndex& spanIndex )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/build-model: emit refs" );

    placeRefsReversed( rawRefs, refOrder );
    result.references.reserve( rawRefs.size() );
    char*       discardEnd   = reinterpret_cast<char*>( rawRefs.data() + rawRefs.capacity() );
    std::size_t sinceDiscard = 0;
    DefSweep refSweep{ spanIndex.spans, spanIndex.fileSpanStart };
    while( !rawRefs.empty() )
    {
        RawRef& r = rawRefs.back();
        Reference& ref = result.references.emplace_back();
        ref.fileId      = r.fileId;
        ref.line        = r.line;        // ABS-3: 1-based use-site line for --uses p="file:line"
        ref.lang        = r.lang;
        ref.calleeName  = r.name;
        ref.qualifier   = r.qualifier;
        ref.role        = r.role;        // ABS-3 use-site role (call/read/write/import/extends)
        ref.isInherit   = r.isInherit;
        ref.isDocLink   = r.isDocLink;
        ref.isCompose   = r.isCompose;   // S5-E: HAS-A member-variable type edge — NEVER enters call graph
        ref.recv        = r.recv;        // P2-D receiver shape (this/self/var) for one-hop narrowing
        ref.recvVar     = r.recvVar;
        ref.argCount    = r.argCount;        // B2.2: call-site positional arg count (when countable)
        ref.argCountKnown = r.argCountKnown; // B2.2: whether argCount is reliable (no spread/splat)
        ref.viaArrow    = r.viaArrow;    // a call written `->`; a compose ref's smart-pointer pointee (arm p)
        ref.qualifierRootsStd = r.qualifierRootsStd;   // #150: the FULL written qualifier chain is rooted at std
        ref.memberCall  = r.memberCall;                 // FE-A: a Go/JS/TS/Rust member call (recv stays None)
        ref.memberRoot  = r.memberRoot;    // FE-A: its receiver chain's root identifier
        ref.memberFactory = r.memberFactory;            // FE-B on #373: memberCtor names a FactoryBot factory
        ref.forwarded   = r.forwarded;                  // lane fcall-forward fix 1: an `f.call/f.apply` site standing for `f( … )`
        ref.trailingLambda = r.trailingLambda;          // #155: a Kotlin call whose lambda trails its argument list (scope-function arm)
        ref.valueUse    = r.valueUse;                   // OPENCLAW-SNAP: a rich-only row (the snapshot splits it into MODEL-RICH)
        ref.baseBind    = r.baseBind;                   // lane lego-transitive fix 1: an inherit ref's same-file base binding
        ref.litAt       = r.litAt;                      // MEM-R1a: a registrar Value ref's object literal (regindex.h)
        ref.takeColdFrom( r );   // fieldName, composeRel (S5-E), memberPath, memberCtor, memberVia (FE-B): one block, moved whole
        ref.startByte   = r.startByte;                // shadow fix round: for the block-span containment test
        // #60: the module-scope owner owns EXACTLY the references it was minted for — the call/macro
        // population of pincensus.h isResolvableCallReference. A module-level `import`/`read`/`type`
        // reference keeps fromSymbol == kNoNode, as it always had. Without this split the same import row
        // would carry in_id="<file-scope>" in a file that happens to hold a top-level call and no in_id in
        // one that does not, so one reference's spelling would depend on an unrelated fact about its file;
        // and --affected's import tier and graph.h's Binding tables both already read that kNoNode.
        const bool refTakesModuleScope = !r.isInherit && !r.isDocLink && !r.isCompose
                                      && ( r.role == RefRole::Call || r.role == RefRole::Macro || r.role == RefRole::Inert );
        ref.fromSymbol  = refTakesModuleScope ? refSweep.find( r.fileId, r.startByte )
                                              : refSweep.findOwnedDef( r.fileId, r.startByte );
        rawRefs.pop_back();
        if( ++sinceDiscard == kRefDiscardStride || rawRefs.empty() )
        {
            discardEnd   = os::vm_discard( rawRefs.data() + rawRefs.size(), discardEnd );
            sinceDiscard = 0;
        }
    }
    memstats::note( "emit-refs" );   // REF-TRANSIENTS: the lifetime peak here holds the conversion's own
    expandElixirImplementationReferences( result );
}

// member-variable round (card A3): a Python field is DEFINED by its first `self.x = …` assignment, and that very
// identifier is what the value-use visitor captured as a role="write" ref — the definition's own name is not a
// use of it (usescheck.sh 3c pins the same rule for C++ locals). `fieldDefs` is partitionFieldDefs' output, so a
// def's (fileId, nameByte) is the exact site to drop. C/C++ fields never reach here (a field_identifier in a
// declarator is not a value use), so the pass is a no-op there; every other ref keeps its position and order.
inline void dropFieldDefinitionSites( IngestResult& result, const std::vector<RawDef>& fieldDefs )
{
    HashSet<std::uint64_t>       defSite;
    for( const RawDef& d : fieldDefs )
    {
        defSite.insert( ( std::uint64_t( d.fileId ) << 32 ) | d.nameByte );
    }
    if( defSite.empty() )
    {
        return;
    }
    std::erase_if( result.references, [ & ]( const Reference& r )
                   {
                       return ( r.role == RefRole::Read || r.role == RefRole::Write )
                           && defSite.find( ( std::uint64_t( r.fileId ) << 32 ) | r.startByte ) != defSite.end();
                   } );
}

// BIND-SORT: the order emitBindings emits bindings in, as row indices. A RawBind is 88 B with three strings, so sort a
// (fileId, startByte) key beside a uint32 INDEX instead of the rows (orderReferences' posture). The packed key decides
// almost every compare in one u64 test; equal keys fall to the rest of the total order, and a row equal on every
// compared field keeps its input order (the index), so the order is deterministic and is the old comparator's order
// wherever that order was defined.
inline std::vector<std::uint32_t> orderBindings( const std::vector<RawBind>& rawBinds )
{
    const auto lessBindTail = []( const RawBind& a, const RawBind& b ) noexcept
    {
        if( a.var != b.var )
        {
            return a.var < b.var;
        }
        // L3: a decl can emit BOTH a Rule-2 type record and a fn record at one (file, byte, var) —
        // kind+typeName make the order strict, so the merged-across-threads sort is a total order.
        if( a.kind != b.kind )
        {
            return a.kind < b.kind;
        }
        if( a.typeName != b.typeName ) { return a.typeName < b.typeName; }
        if( a.resultIndex != b.resultIndex ) { return a.resultIndex < b.resultIndex; }   // ReturnType: one record per position
        if( a.unwrapDepth != b.unwrapDepth ) { return a.unwrapDepth < b.unwrapDepth; }
        return a.importedName < b.importedName;
    };
    struct KeyedBind
    {
        std::uint64_t key;     // fileId << 32 | startByte: the first two fields of the order
        std::uint32_t index;   // the row in rawBinds
    };
    ASSUME( rawBinds.size() <= UINT32_MAX, "a bind index is a uint32, as a reference's is (orderReferences)" );
    std::vector<KeyedBind> keyed( rawBinds.size() );
    for( std::uint32_t bindIndex = 0; bindIndex < keyed.size(); ++bindIndex )
    {
        keyed[ bindIndex ] = { hashutil::packPair( rawBinds[ bindIndex ].fileId, rawBinds[ bindIndex ].startByte ), bindIndex };
    }
    std::sort( keyed.begin(), keyed.end(),
               [ &rawBinds, &lessBindTail ]( const KeyedBind& a, const KeyedBind& b ) noexcept
               {
                   if( a.key != b.key )
                   {
                       return a.key < b.key;
                   }
                   const RawBind& ra = rawBinds[ a.index ];
                   const RawBind& rb = rawBinds[ b.index ];
                   if( lessBindTail( ra, rb ) )
                   {
                       return true;
                   }
                   return !lessBindTail( rb, ra ) && a.index < b.index;
               } );
    std::vector<std::uint32_t> bindOrder( keyed.size() );
    std::ranges::transform( keyed, bindOrder.begin(), &KeyedBind::index );
    return bindOrder;
}

// P2-D Rule 2: attribute each local var→type binding to its enclosing def (same containment scan as refs),
// in deterministic (file, byte, var) order. A binding whose position is file-scope (kNoNode) is kept too —
// buildGraph keys on (fromSymbol, var), so a file-scope binding only ever matches a file-scope recvVar call.
inline void emitBindings( IngestResult& result, std::vector<RawBind>& rawBinds, const DefSpanIndex& spanIndex )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/build-model: sort+emit binds" );

    const std::vector<std::uint32_t> bindOrder = orderBindings( rawBinds );
    result.bindings.resize( rawBinds.size() );
    DefSweep bindSweep{ spanIndex.spans, spanIndex.fileSpanStart };
    std::size_t outBindIndex = 0;
    for( const std::uint32_t bindIndex : bindOrder )   // rawBinds consumed here; the three texts are pool ids (MEM-B1), copied as 4 B each
    {
        RawBind& rb = rawBinds[ bindIndex ];
        Binding& b = result.bindings[ outBindIndex++ ];
        b.fileId     = rb.fileId;
        b.kind       = rb.kind;
        b.isFromAssignment = rb.isFromAssignment;
        b.resultIndex = rb.resultIndex;
        b.unwrapDepth = rb.unwrapDepth;
        b.startByte  = rb.startByte;   // the declaration a VarDecl and its typed record share (Rule 2 lexical lookup)
        b.spanStart  = rb.spanStart;   // shadow fix round: the declaring block's span rides through
        b.spanEnd    = rb.spanEnd;
        b.var        = rb.var;
        b.typeName   = rb.typeName;
        b.importedName = rb.importedName;
        // findOwnedDef, not find: a file-scope binding must keep fromSymbol == kNoNode (see DefSweep).
        b.fromSymbol = bindSweep.findOwnedDef( rb.fileId, rb.startByte );
    }
}

// RUST-MACRO-PATH: a macro invoked by the alias a `use … as` binds (`use crate::__define_rejection as define_rejection;` then
// `define_rejection! { … }`) names the macro the path ends in: the reference is renamed to that item and carries the path as its
// written qualifier, so graph.h binds it exactly as it binds `crate::__define_rejection!` (the path must prove the macro: an
// outside crate's `use serde_json::json as sj;` stays external), and --uses lists it under the macro's own name. In scope: a
// file-level `use`, or one in the invoking function. Two renames of one alias in scope that disagree (cfg alternatives) rename
// nothing. After emitBindings, from per-file facts only: a warm run renames what a cold run does, and no cache record changes.
// CodeRabbit #633: Rust keeps macros apart from functions and types, so `use crate::things::helper as m;` imports no macro unless
// `helper` is one, and `m!()` then names whatever macro `m` is. A rename survives only when nothing in the tree says otherwise: no Rust
// macro of the alias's name in the alias's own file (a local `macro_rules! m` is what `m!()` names), and the imported name is an in-tree
// Rust macro or names no in-tree Rust item at all (an outside crate's item: graph.h's path proof decides, and it binds only a macro).
// A renamed in-tree function or type with no macro of its name keeps the reference as written. One pass over the symbols, against the
// sorted names the renames ask about.
inline void keepMacroNamespaceRenames( const IngestResult& result, std::vector<std::uint32_t>& renames )
{
    std::vector<std::string_view> asked;
    asked.reserve( renames.size() * 2 );
    for( const std::uint32_t i : renames )
    {
        asked.push_back( result.bindings[ i ].typeName );
        asked.push_back( result.bindings[ i ].var );
    }
    sortutil::sortUnique( asked, sortutil::svLess );   // a byte order (portablebuildcheck #6: libstdc++'s default string_view order aborts the G1 leg)
    std::vector<std::uint8_t> macroNamed( asked.size(), 0 ), itemNamed( asked.size(), 0 );
    using FileMacro = std::pair<std::uint32_t, std::string_view>;   // (fileId, name) of an asked-about Rust macro
    std::vector<FileMacro> fileMacros;
    for( const Symbol& s : result.symbols )
    {
        if( !langFacts( s.lang ).bangMacros )
        {
            continue;
        }
        const auto at = rw::sortutil::lowerBound( asked, std::string_view( s.name ), sortutil::svLess );
        if( at == asked.end() || *at != s.name )
        {
            continue;
        }
        const std::size_t slot = std::size_t( at - asked.begin() );
        ( s.kind == SymKind::Macro ? macroNamed : itemNamed )[ slot ] = 1;
        if( s.kind == SymKind::Macro )
        {
            fileMacros.emplace_back( s.fileId, *at );
        }
    }
    const auto fileThenSvLess = []( const FileMacro& a, const FileMacro& b ) noexcept
    {
        return a.first != b.first ? a.first < b.first : sortutil::svLess( a.second, b.second );
    };
    std::ranges::sort( fileMacros, fileThenSvLess );
    const auto slotOf = [ & ]( std::string_view name ) { return std::size_t( rw::sortutil::lowerBound( asked, name, sortutil::svLess ) - asked.begin() ); };
    std::erase_if( renames, [ & ]( std::uint32_t i )
    {
        const Binding&         b      = result.bindings[ i ];
        const std::size_t      source = slotOf( b.typeName );
        const bool             local  = rw::sortutil::binarySearch( fileMacros, FileMacro( b.fileId, b.var ), fileThenSvLess );
        return local || ( macroNamed[ source ] == 0 && itemNamed[ source ] != 0 );
    } );
}

inline void retargetRustMacroAliases( IngestResult& result )
{
    std::vector<std::uint32_t> renames;   // indices of Rust `use … as` bindings whose alias differs from the item it names
    for( std::uint32_t i = 0; i < result.bindings.size(); ++i )
    {
        const Binding& b = result.bindings[ i ];
        if( b.kind == LocalBindKind::TypeImport && b.var != b.typeName && !b.typeName.empty() && b.var != "*" && std::string_view( b.importedName ).find( "::" ) != std::string_view::npos )
        {
            renames.push_back( i );   // bindings are sorted by file: so is this list (a Rust file's, as the reference read below is)
        }
    }
    if( renames.empty() )
    {
        return;
    }
    keepMacroNamespaceRenames( result, renames );
    if( renames.empty() )
    {
        return;
    }
    for( Reference& r : result.references )
    {
        if( !langFacts( r.lang ).bangMacros || r.role != RefRole::Macro || !std::string_view( r.qualifier ).empty() )
        {
            continue;
        }
        const auto first = rw::sortutil::lowerBound( renames, r.fileId, {}, [ & ]( std::uint32_t i ) { return result.bindings[ i ].fileId; } );
        const Binding* pick = nullptr;
        bool           clash = false;
        for( auto at = first; at != renames.end() && result.bindings[ *at ].fileId == r.fileId; ++at )
        {
            const Binding& b = result.bindings[ *at ];
            if( b.var != std::string_view( r.calleeName ) || ( b.fromSymbol != kNoNode && b.fromSymbol != r.fromSymbol ) )
            {
                continue;
            }
            clash = clash || ( pick != nullptr && pick->importedName != b.importedName );
            pick  = pick == nullptr ? &b : pick;
        }
        if( pick == nullptr || clash )
        {
            continue;
        }
        const std::string_view path   = pick->importedName;
        const std::string_view module = path.substr( 0, path.rfind( "::" ) );
        const std::size_t      sep    = module.rfind( "::" );
        r.calleeName = pick->typeName;
        r.qualifier  = sep == std::string_view::npos ? module : module.substr( sep + 2 );
        if( sep != std::string_view::npos )
        {
            r.setFieldName( std::string( module ) );   // the whole written qualifier, as a path macro's (model.h rustWrittenQualifierOf)
        }
    }
}

// A4-R5: FFI binding aliases in a deterministic total order (fileId, kind, aliasName, targetScope,
// targetName, lowConf) so buildGraph's alias tables are built identically warm-vs-cold, run-to-run.
inline void emitBindingAliases( IngestResult& result, std::vector<BindingAlias>& rawFfis )
{
    std::sort( rawFfis.begin(), rawFfis.end(),
               []( const BindingAlias& a, const BindingAlias& b ) noexcept
               {
                   if( a.fileId != b.fileId )
                   {
                       return a.fileId < b.fileId;
                   }
                   if( a.kind != b.kind )
                   {
                       return a.kind < b.kind;
                   }
                   if( a.aliasName != b.aliasName )
                   {
                       return a.aliasName < b.aliasName;
                   }
                   if( a.targetScope != b.targetScope )
                   {
                       return a.targetScope < b.targetScope;
                   }
                   if( a.targetName != b.targetName )
                   {
                       return a.targetName < b.targetName;
                   }
                   return a.lowConf < b.lowConf;   // DET-INCLUDES: every field is in the key, so std::sort's tie order never shows
               } );
    result.bindingAliases = std::move( rawFfis );
}

// B6.3: HTTP-route DEFs need no byte-span attribution (their handler is resolved by NAME, in the
// DEF's own file, by buildGraph) — just a deterministic total order.
inline void emitRouteDefs( IngestResult& result, std::vector<RouteDef>& rawRouteDefs )
{
    std::sort( rawRouteDefs.begin(), rawRouteDefs.end(),
               []( const RouteDef& a, const RouteDef& b ) noexcept
               {
                   if( a.fileId != b.fileId )
                   {
                       return a.fileId < b.fileId;
                   }
                   if( a.line != b.line )
                   {
                       return a.line < b.line;
                   }
                   if( a.method != b.method )
                   {
                       return a.method < b.method;
                   }
                   if( a.path != b.path )
                   {
                       return a.path < b.path;
                   }
                   return a.handlerName < b.handlerName;   // DET-INCLUDES: two registrations of one route on one line
               } );
    result.routeDefs = std::move( rawRouteDefs );
}

// B6.3: HTTP-route USEs attribute fromSymbol the same way refs/binds do above — byte-span containment
// over the SAME DefSpanIndex (a fresh DefSweep cursor; the previous ones are per-file stateful and
// already exhausted).
inline void emitRouteUses( IngestResult& result, std::vector<RawRouteUse>& rawRouteUses, const DefSpanIndex& spanIndex )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/build-model: sort+emit route uses" );

    std::sort( rawRouteUses.begin(), rawRouteUses.end(),
               []( const RawRouteUse& a, const RawRouteUse& b ) noexcept
               {
                   if( a.fileId != b.fileId )
                   {
                       return a.fileId < b.fileId;
                   }
                   if( a.startByte != b.startByte )
                   {
                       return a.startByte < b.startByte;
                   }
                   if( a.path != b.path )
                   {
                       return a.path < b.path;
                   }
                   return std::tie( a.line, a.method ) < std::tie( b.line, b.method );   // DET-INCLUDES: every field in the key
               } );
    result.routeUses.resize( rawRouteUses.size() );
    DefSweep routeSweep{ spanIndex.spans, spanIndex.fileSpanStart };
    std::size_t outRouteIndex = 0;
    for( RawRouteUse& ru : rawRouteUses )   // rawRouteUses consumed here → move its string into the RouteUse
    {
        RouteUse& out = result.routeUses[ outRouteIndex++ ];
        out.fileId     = ru.fileId;
        out.line       = ru.line;
        out.method     = ru.method;
        out.path       = std::move( ru.path );
        // findOwnedDef: a route registered at module scope keeps its existing empty from-name. Handing
        // route uses a module-scope owner is a separate behaviour change, not this fix's, so it is not taken.
        out.fromSymbol = routeSweep.findOwnedDef( ru.fileId, ru.startByte );
    }
}

}   // namespace

}   // namespace rw
