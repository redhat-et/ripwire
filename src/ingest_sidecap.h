#pragma once
#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_sidecap.h is a SECTION of src/ingest.cpp's translation unit - include it only from ingest.cpp (see the ingest-family split note there)"
#endif

#include "mapinventory.h"  // inventoryEntryStyle: the #452 extraction gate reads the style, not a Lang compare
#include "infra/shellword.h"   // trimView: the registration texts' blanks
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings

// ingest_sidecap.h — parse infrastructure + the fused side-capture passes, moved VERBATIM from
// ingest.cpp in the 2026-08-29 split: ParserGuard/grammarAbiOk (the block that sat between the
// metrics and relations families; its only users are here and downstream, so it travels with its
// family), FFI alias capture (pybind11 / extern "C" / ctypes), HTTP-route DEF/USE capture, the
// ABS-3 read/write use-site classifiers, prepareParserFor/parseTree/TreeGuard, the ONE pre-order
// SideFrame stream that fuses every whole-AST side pass (streamSideCaptures + the depth guards),
// captureSideFacts, and captureTagsFacts — the per-file extraction driver the ingest spine calls.
// Same contract as every ingest_*.h: reopens `namespace rw` and the unnamed namespace inside it —
// one TU, one unnamed namespace, internal linkage unchanged, zero new API surface — under the
// RIPWIRE_INGEST_TU guard.

namespace rw
{

namespace
{

// RIPWIRE_NO_PARENT_CACHE (any value) turns infra/tsparent.h's ancestor cache off: same answers, the pre-cache cost (the A/B
// handle test/parentcachecheck.sh diffs against). Read once per process.
inline bool parentCacheOn()
{
    static const bool on = std::getenv( "RIPWIRE_NO_PARENT_CACHE" ) == nullptr;
    return on;
}

// One parser, reused across files (single-threaded). Language set per file.
struct ParserGuard
{
    TSParser* p = ts_parser_new();
    ~ParserGuard()
    {
        if( p )
        {
            ts_parser_delete( p );
        }
    }
};

// Verify the grammar's ABI is in range for the linked core. v0.26.9 renamed the
// accessor to ts_language_abi_version; the [MIN_COMPATIBLE, LANGUAGE_VERSION] band is unchanged.
bool grammarAbiOk( const TSLanguage* lang ) noexcept
{
    const uint32_t v = ts_language_abi_version( lang );
    return v >= TREE_SITTER_MIN_COMPATIBLE_LANGUAGE_VERSION && v <= TREE_SITTER_LANGUAGE_VERSION;
}

// ── #62 THE DECIDED-DEAD FILTER — the ONE spelling every capture driver in this file consults ────────
// #62 (2026-09-08, @mariadb-KyleHutchinson): the byte ranges this file's preprocessor DECIDES are dead
// (src/preprocdead.h — the same literal `#if 0` rule --slice has always used). Walked ONCE per file by
// the parse-pool worker, C-family only, and the helper's own `#if` text gate makes it a single find() on
// the overwhelming majority of files. A fact captured from one of these ranges describes source that
// cannot compile, so serving it makes a `counts_floor="1"` count LARGER than the truth — which breaks
// the floor's promise (true >= reported) rather than merely adding noise. That is why the row is DROPPED
// at capture rather than flagged downstream: a flagged row still counts. The filtered set is what the
// per-file cache record stores, so a warm run replays it (kParserVer bumped with this change).
//
// Non-C-family languages have no preproc_if nodes at all, so the empty return is the whole rule.
inline std::vector<PreprocDeadRange> preprocDeadRangesFor( const LangEntry& le, TSNode root, std::string_view src )
{
    if( le.lang != Lang::Cpp && le.lang != Lang::C && le.lang != Lang::ObjC )
    {
        return {};
    }
    return collectPreprocDeadRanges( root, src );
}

// #72 follow-up (2026-09-11): the consult is a POST-PASS over the window ONE file just appended, not a
// `continue` inside one capture branch. #62 put it inside captureTagsFacts' @reference.call /
// @reference.import arm — where the reported call site came from — and that covered two of the seven
// roles --uses publishes. The value-use pass (read/write), the type-mention pass (type), the base clause
// (extends), captureIncludes' own directive site (import — a SECOND emitter of the role the tags arm
// already filtered) and the blanked member-macro use each ran their own walk and never asked. Measured
// on test/ppdeadrolescheck.sh's fixture against the pre-fix binary: `--uses=Owner.field` answered
// count="4" where the truth is 2, on a root carrying counts_floor="1".
//
// A window filter rather than five more `continue`s, for two reasons. Five consult sites of one rule is
// the §B4 echo-site drift this tree has scar tissue for — and preprocdead.h's own header says why it
// would be worse than usual here, because the copies would disagree about which lines of a file exist.
// And the question "was this fact captured from dead source" is answerable from the RECORD (its site
// byte), so it need not be asked at each of the places a record is born. One stable partition, order
// preserved, no allocation — the same shape foldFieldDefs already uses on the def window.
template<typename RowT, typename SiteByteOf>
inline void dropPreprocDead( std::vector<RowT>& rows, std::size_t firstOfFile, const std::vector<PreprocDeadRange>& ppDead, SiteByteOf siteByteOf )
{
    if( ppDead.empty() || firstOfFile >= rows.size() )
    {
        return;   // the overwhelming majority of files: one compare, no scan
    }
    std::size_t write = firstOfFile;
    for( std::size_t read = firstOfFile; read < rows.size(); ++read )
    {
        if( inPreprocDead( ppDead, siteByteOf( rows[ read ] ) ) )
        {
            continue;
        }
        if( write != read )
        {
            rows[ write ] = std::move( rows[ read ] );
        }
        ++write;
    }
    rows.resize( write );
}

// The four site-byte readers, named once so no call site spells the wrong field. A REFERENCE is sited
// at its own reference node (`startByte` — the byte the enclosing-def scan already attributes it by). A
// DEFINITION is sited at its NAME identifier, NOT at its span start: a live function whose body holds an
// `#if 0` block has a span that overlaps a dead range and must survive, while a definition spelled
// inside one has its name there. An INCLUDE is sited at the directive node, the byte emitDirective
// already stores on the record. A local var→type BINDING is sited where it is declared.
//
// THE ONE FAMILY THIS CANNOT REACH, said out loud rather than left to be rediscovered: BindingAlias
// (the A4-R5 FFI aliases) carries fileId and names and NO site byte, so an `extern "C"` block spelled
// inside `#if 0` still contributes its aliases. Giving it a byte is a cache RECORD-SHAPE change
// (kCacheVersion, not kParserVer), which is a wider blast radius than the defect earns: an alias whose
// target has no live definition mints no edge at all, and one whose target IS live names a symbol that
// really is in the index. Left as a disclosed floor, not a silent one.
inline std::uint32_t refSiteByte ( const RawRef& r )  noexcept { return r.startByte; }
inline std::uint32_t defSiteByte ( const RawDef& d )  noexcept { return d.nameByte; }
inline std::uint32_t incSiteByte ( const Include& i ) noexcept { return i.byte; }
inline std::uint32_t bindSiteByte( const RawBind& b ) noexcept { return b.startByte; }

// ── A4-R5 CROSS-LANGUAGE FFI BINDING capture (pybind11 · extern "C" · ctypes handle) ─────────────────
// Walk a C/C++ or Python subtree and emit one BindingAlias per language-binding DECLARATION, so buildGraph
// can add a provenance-tagged FALLBACK edge across the language border. Pure-syntactic, deterministic. The
// pybind pass is GATED on a `pybind11`/`PYBIND11` signal in the file, so a repo without pybind captures
// NOTHING (the whole feature is inert → byte-identical output on any binding-free corpus). JNI needs no
// capture here — buildGraph decodes it straight from `Java_*` def names.
// strip one layer of "..." / '...'; leaves interior verbatim. pattern::stripQuotePair IS this same strip
// (measured: --quality-delta's duplication kind, once #60's jsrunner.h needed a third copy of it).
inline std::string ffiUnquote( std::string_view s )
{
    return std::string( pattern::stripQuotePair( s ) );
}

// "A::B::method" → { scope="B", name="method" }; "foo" → { "", "foo" }. Scope is the IMMEDIATE enclosing
// segment (matches buildGraph's canonByName keying); name is the final identifier segment.
inline std::pair<std::string, std::string> ffiSplitScopeName( std::string_view text )
{
    const std::size_t sep = text.rfind( "::" );
    if( sep == std::string_view::npos )
    {
        return { std::string(), finalSegment( text ) };
    }
    return { finalSegment( text.substr( 0, sep ) ), finalSegment( text.substr( sep + 2 ) ) };
}

// One visitor on the shared pre-order stream (streamSideCaptures below). The pass arms only on C++/ObjC/
// Python; the pybind sub-detector stays gated on a cheap file-level signal so ordinary `.def(` calls in
// non-pybind C++ never capture.
struct FfiCtx
{
    std::uint32_t              fileId = 0;
    std::string_view           src;
    std::vector<BindingAlias>* ffis = nullptr;
    bool                       cish      = false;
    bool                       py        = false;
    bool                       hasPybind = false;
    bool                       hasTorchLib = false;   // TORCH-OP-BRIDGE: the file spells a TORCH_LIBRARY* registration macro
    std::string                torchNs;               // the namespace of the TORCH_LIBRARY* block the walk is inside ("" none)
    std::uint32_t              torchEnd = 0;          // that block's end byte (blocks never nest; pre-order meets it first)
};

FfiCtx makeFfiCtx( std::uint32_t fileId, Lang lang, std::string_view src, std::vector<BindingAlias>& ffis )
{
    FfiCtx cx;
    cx.fileId    = fileId;
    cx.src       = src;
    cx.ffis      = &ffis;
    cx.cish      = ( lang == Lang::Cpp || lang == Lang::ObjC );
    cx.py        = ( lang == Lang::Python );
    cx.hasPybind = cx.cish && ( src.find( "pybind11" ) != std::string_view::npos
                             || src.find( "PYBIND11" ) != std::string_view::npos );
    cx.hasTorchLib = cx.cish && src.find( "TORCH_LIBRARY" ) != std::string_view::npos;   // also STABLE_TORCH_LIBRARY*, *_IMPL, *_EXPAND
    return cx;
}

// ── TORCH-OP-BRIDGE: PyTorch custom-op registrations (BindKind::TorchOp) ─────────────────────────────────────────────────
// `TORCH_LIBRARY_EXPAND( TORCH_EXTENSION_NAME, ops ) { ops.def( "rms_norm(Tensor! out, …) -> ()" ); ops.impl( "rms_norm",
// TORCH_BOX( &rms_norm ) ); }` makes `torch.ops._C.rms_norm( … )` in Python run the C++ rms_norm. The block is parsed as a
// function definition named by the macro; its first macro argument is the library namespace.

// `text` is one identifier (or, `qualified`, a `::`-joined path of them) and nothing else
inline bool torchIsName( std::string_view text, bool qualified = false ) noexcept
{
    return !text.empty() && std::ranges::all_of( text, [ qualified ]( char c ) { return pattern::isIdentChar( c ) || ( qualified && c == ':' ); } );
}

// A library namespace as the macro spells it: an identifier as written, TORCH_EXTENSION_NAME as `_C` (the name every
// torch-extension build defines it to for the main extension), CONCAT( a, b ) as the two joined; "" for anything else.
inline std::string torchLibraryNamespace( std::string_view arg )
{
    arg = rw::shellword::trimView( arg );
    if( arg == "TORCH_EXTENSION_NAME" )
    {
        return "_C";
    }
    if( arg.starts_with( "CONCAT(" ) && arg.ends_with( ')' ) )
    {
        const std::string_view inner = arg.substr( 7, arg.size() - 8 );
        const std::size_t      comma = inner.find( ',' );
        if( comma == std::string_view::npos )
        {
            return {};
        }
        const std::string head = torchLibraryNamespace( inner.substr( 0, comma ) );
        const std::string tail = torchLibraryNamespace( inner.substr( comma + 1 ) );
        return head.empty() || tail.empty() ? std::string() : head + tail;
    }
    return torchIsName( arg ) ? std::string( arg ) : std::string();
}

// The namespace a `TORCH_LIBRARY*( ns, … ) { … }` definition registers into, when `def` is one ("" otherwise): its text
// starts with the macro name (`STABLE_`, `_IMPL`, `_FRAGMENT`, `_EXPAND` spellings alike), then the parenthesized arguments.
inline std::string torchLibraryBlockNamespace( std::string_view def )
{
    std::string_view head = def;
    if( head.starts_with( "STABLE_" ) )
    {
        head.remove_prefix( 7 );
    }
    const std::size_t open = head.find( '(' );
    if( !head.starts_with( "TORCH_LIBRARY" ) || open == std::string_view::npos
        || !std::ranges::all_of( head.substr( 0, open ), []( char c ) { return std::isupper( static_cast<unsigned char>( c ) ) != 0 || c == '_'; } ) )
    {
        return {};
    }
    int         depth = 0;
    std::size_t end   = open + 1;
    for( ; end < head.size(); ++end )   // the first argument ends at a top-level ',' or the closing ')'
    {
        const char c = head[ end ];
        if( c == '(' ) { ++depth; }
        else if( c == ')' && depth-- == 0 ) { break; }
        else if( c == ',' && depth == 0 ) { break; }
    }
    return end < head.size() ? torchLibraryNamespace( head.substr( open + 1, end - open - 1 ) ) : std::string();
}

// The op name a registration's first argument names: the schema's name before `(` (def) or the name itself (impl), an
// overload suffix (`op.out`) dropped. "" when the argument is no string or the name is no identifier. A schema split over
// adjacent literals is a concatenated_string whose first literal holds the name.
inline std::string torchOpNameOf( TSNode arg, std::string_view src )
{
    if( kindIs( ts_node_type( arg ), "concatenated_string" ) )
    {
        arg = ts_node_named_child( arg, 0 );
    }
    if( ts_node_is_null( arg ) || !kindIs( ts_node_type( arg ), "string_literal" ) )
    {
        return {};
    }
    const std::string text = ffiUnquote( nodeTextOf( arg, src ) );
    const std::string_view name = rw::shellword::trimView( std::string_view( text ).substr( 0, text.find_first_of( "(." ) ) );
    return torchIsName( name ) ? std::string( name ) : std::string();
}

// The C++ function a registration argument names — `&fn`, `&ns::fn`, `TORCH_BOX( &fn )` — or "" (a dispatch key, a lambda,
// a template-id, a plain name without `&`).
inline std::string_view torchOpTargetOf( std::string_view text )
{
    text = rw::shellword::trimView( text );
    if( text.starts_with( "TORCH_BOX(" ) && text.ends_with( ')' ) )
    {
        text = rw::shellword::trimView( text.substr( 10, text.size() - 11 ) );
    }
    if( !text.starts_with( '&' ) )
    {
        return {};
    }
    text = rw::shellword::trimView( text.substr( 1 ) );
    return torchIsName( text, /*qualified=*/true ) ? text : std::string_view();
}

// Entering a `TORCH_LIBRARY*( ns, m ) { … }` definition names the namespace the registrations inside it go to.
inline void torchLibraryEnter( FfiCtx& cx, TSNode n, const char* t )
{
    if( !cx.hasTorchLib || !kindIs( t, "function_definition" ) || ts_node_start_byte( n ) < cx.torchEnd )
    {
        return;
    }
    if( std::string ns = torchLibraryBlockNamespace( nodeTextOf( n, cx.src ) ); !ns.empty() )
    {
        cx.torchNs  = std::move( ns );
        cx.torchEnd = ts_node_end_byte( n );
    }
}

// `X.def( "op(…)…", &target )` / `X.impl( "op", [key,] &target )` inside a TORCH_LIBRARY* block: one TorchOp alias
// "ns::op" → target. A schema-only def (no target) binds nothing; its impl elsewhere does.
inline void torchOpVisitCall( FfiCtx& cx, TSNode args )
{
    if( ts_node_is_null( args ) || ts_node_named_child_count( args ) < 2 )
    {
        return;
    }
    const std::string op = torchOpNameOf( ts_node_named_child( args, 0 ), cx.src );
    if( op.empty() )
    {
        return;
    }
    const std::uint32_t n = ts_node_named_child_count( args );
    for( std::uint32_t i = 1; i < n; ++i )
    {
        const std::string_view tgt = torchOpTargetOf( nodeTextOf( ts_node_named_child( args, i ), cx.src ) );
        if( tgt.empty() )
        {
            continue;
        }
        auto [ scope, name ] = ffiSplitScopeName( tgt );
        if( !name.empty() )
        {
            cx.ffis->push_back( BindingAlias{ cx.fileId, BindKind::TorchOp, false, cx.torchNs + "::" + op, std::move( name ), std::move( scope ) } );
        }
        return;
    }
}

// `m.def( "alias", &Scope::target )` — the alias string and the `&`-stripped target text of a pybind def
// call's argument_list, each empty when absent. O(children): the list owns every comment written between
// its arguments — 13x at 16 000 (test/childwalkscalecheck.sh, arm B31). Its own function so ffiVisitNode's
// nesting stays where it was: the cursor walk sits one level deeper than the loop it replaced.
inline std::pair<std::string, std::string> pybindDefParts( TSNode args, std::string_view src )
{
    std::string alias, tgt;
    if( ts_node_is_null( args ) )
    {
        return { alias, tgt };
    }
    ChildCursor cursor( args );
    forEachNamedChild( args, cursor.cur, [ & ]( TSNode c )   // named only: skips '(' ',' ')'
    {
        const std::string_view ct = ts_node_type( c );
        if( alias.empty() && ct == "string_literal" )
        {
            alias = ffiUnquote( nodeTextOf( c, src ) );
        }
        else if( tgt.empty() )
        {
            std::string_view txt = nodeTextOf( c, src );               // `&target` / `&Scope::method`
            if( !txt.empty() && txt.front() == '&' )
            {
                txt.remove_prefix( 1 );
                while( !txt.empty() && ( txt.front() == ' ' || txt.front() == '\t' ) )
                {
                    txt.remove_prefix( 1 );
                }
                tgt = std::string( txt );
            }
        }
        return true;
    } );
    return { alias, tgt };
}

void ffiVisitNode( FfiCtx& cx, TSNode n, const char* t )
{
    FUSEPROBE_BUMP( kFfi );
    const std::uint32_t        fileId    = cx.fileId;
    const std::string_view     src       = cx.src;
    std::vector<BindingAlias>& ffis      = *cx.ffis;
    const bool                 cish      = cx.cish;
    const bool                 py        = cx.py;
    const bool                 hasPybind = cx.hasPybind;

    const auto nodeSrc = [ & ]( TSNode nn ) noexcept -> std::string_view { return nodeTextOf( nn, src ); };

        torchLibraryEnter( cx, n, t );
        // pybind11:  m.def("alias", &target)  /  cls.def("alias", &Scope::method)  /  .def_static(...)
        // TORCH-OP-BRIDGE: m.def("op(…)", &target) / m.impl("op", …, &target) inside a TORCH_LIBRARY* block
        if( ( hasPybind || cx.hasTorchLib ) && kindIs( t, "call_expression" ) )
        {
            const TSNode fn = fieldChild( n, NodeField::Function );
            const bool inTorchLib = cx.hasTorchLib && ts_node_start_byte( n ) < cx.torchEnd;
            if( !ts_node_is_null( fn ) && kindIs( ts_node_type( fn ), "field_expression" ) )
            {
                const std::string_view meth = nodeSrc( fieldChild( fn, NodeField::Field ) );
                if( inTorchLib && ( meth == "def" || meth == "impl" ) )
                {
                    torchOpVisitCall( cx, fieldChild( n, NodeField::Arguments ) );
                }
                else if( hasPybind && ( meth == "def" || meth == "def_static" ) )
                {
                    auto [ alias, tgt ] = pybindDefParts( fieldChild( n, NodeField::Arguments ), src );
                    if( !alias.empty() && !tgt.empty() )
                    {
                        auto [ scope, name ] = ffiSplitScopeName( tgt );
                        if( !name.empty() )
                        {
                            ffis.push_back( BindingAlias{ fileId, BindKind::Pybind, false, std::move( alias ), std::move( name ), std::move( scope ) } );
                        }
                    }
                }
            }
        }
        // extern "C": every function DECLARED inside becomes reachable from ctypes/cffi/cgo by its bare name.
        else if( cish && kindIs( t, "linkage_specification" ) )
        {
            // confirm the linkage string is "C" (not "C++") before harvesting.
            // O(children): `extern /*…*/ "C"` puts the comments in the linkage_specification itself, before
            // the string — 13x at 16 000 (childwalkscalecheck B32; ffi/ floods the BODY, arm B4)
            const TSNode linkage = firstChildOfKind( n, /*namedOnly=*/false, { "string_literal" } );
            const bool   isC     = !ts_node_is_null( linkage ) && ffiUnquote( nodeSrc( linkage ) ) == "C";
            if( isC )
            {
                // inner DFS: collect the identifier of every function_declarator in the linkage body.
                std::vector<TSNode> inner;
                ChildCursor         cursor( n );   // reused across nodes — this walk never recurses
                inner.push_back( n );
                while( !inner.empty() )
                {
                    const TSNode m = inner.back();
                    inner.pop_back();
                    if( kindIs( ts_node_type( m ), "function_declarator" ) )
                    {
                        const TSNode decl = fieldChild( m, NodeField::Declarator );
                        if( !ts_node_is_null( decl ) )
                        {
                            const char* dt = ts_node_type( decl );
                            if( kindIs( dt, "identifier" ) || kindIs( dt, "field_identifier" ) )
                            {
                                std::string nm = finalSegment( nodeSrc( decl ) );
                                if( !nm.empty() )
                                {
                                    ffis.push_back( BindingAlias{ fileId, BindKind::ExternC, true, nm, nm, std::string() } );
                                }
                            }
                        }
                    }
                    // O(children), not O(children²): an `extern "C"` block's declaration list is one node
                    // holding every declaration in it AND every comment between them (extras land in the
                    // child array — src/infra/tschildren.h). 16 000 of them measured 14× the identical
                    // flood outside a linkage_specification before this became a cursor
                    // (test/childwalkscalecheck.sh, arm B5). `inner` IS the work list, so APPEND.
                    appendChildren( m, cursor.cur, inner );
                }
            }
        }
        // Python ctypes handle:  lib = CDLL(...)  /  lib = ctypes.CDLL(...)  /  lib = cdll.LoadLibrary(...)
        else if( py && kindIs( t, "assignment" ) )
        {
            const TSNode lhs = fieldChild( n, NodeField::Left );
            const TSNode rhs = fieldChild( n, NodeField::Right );
            if( !ts_node_is_null( lhs ) && kindIs( ts_node_type( lhs ), "identifier" )
                && !ts_node_is_null( rhs ) && kindIs( ts_node_type( rhs ), "call" ) )
            {
                const std::string_view ftext = nodeSrc( fieldChild( rhs, NodeField::Function ) );
                const std::string      seg   = finalSegment( ftext.substr( 0, ftext.find( '(' ) ) );   // final `.`/`::` segment
                const bool loader = seg == "CDLL" || seg == "WinDLL" || seg == "OleDLL" || seg == "PyDLL"
                                 || seg == "LoadLibrary" || seg == "dlopen";
                if( loader )
                {
                    std::string var( nodeSrc( lhs ) );
                    if( !var.empty() )
                    {
                        ffis.push_back( BindingAlias{ fileId, BindKind::CtypesHandle, true, std::move( var ), std::string(), std::string() } );
                    }
                }
            }
        }
}

// ── B6.3 HTTP-route DEF/USE capture (Express/Fastify · FastAPI/Flask decorators · fetch/axios/requests) ──
// Walk a JS/TS or Python subtree and emit a RouteDef per recognized server-side route registration and a
// RawRouteUse per recognized client-side HTTP call. Pure-syntactic, deterministic, table-driven (the verb
// name → HttpMethod lookup is model.h::kHttpMethodTable, shared by every detector below). Server detectors
// are GATED on a cheap file-level framework signal — the SAME posture as captureFfi's pybind gate above: a
// file that never mentions the framework captures NO route DEF, so the whole feature is inert (byte-
// identical output) on a framework-free corpus. Client detectors need no file gate: `fetch`, `axios.<verb>`,
// `requests.<verb>` are distinctive enough as bare shapes (the object identifier is checked EXACTLY).
// KNOWN LIMITATION (by design, never guessed): a path built from a template literal / f-string / variable
// is NOT a plain "string" node, so it is not captured — only static path literals are detected.

// the first NAMED argument in an `arguments`/`argument_list` node, iff it is a plain "string" literal
// starting with '/' once unquoted — a path-looking literal. "" for anything else (template/f-string,
// identifier, no args): a dynamic path is a deliberate non-detection, never a guess.
inline std::string firstPathStringArg( TSNode argsNode, std::string_view src )
{
    if( ts_node_is_null( argsNode ) || ts_node_named_child_count( argsNode ) == 0 )
    {
        return {};
    }
    const TSNode first = ts_node_named_child( argsNode, 0 );
    if( !kindIs( ts_node_type( first ), "string" ) )
    {
        return {}; // template_string/f-string/identifier → skip
    }
    const std::uint32_t a = ts_node_start_byte( first ), b = ts_node_end_byte( first );
    if( a > b || b > src.size() )
    {
        return {};
    }
    std::string path = ffiUnquote( src.substr( a, b - a ) );
    if( path.empty() || path.front() != '/' )
    {
        return {};
    }
    return path;
}

// the LAST named argument's handler name: a bare identifier, or the final `.property` segment of a member
// access (`userController.getUser` → "getUser"). "" for an inline function/arrow expression (anonymous —
// the DEF fact is still recorded; buildGraph just can never attach an edge to it).
inline std::string lastArgHandlerName( TSNode argsNode, std::string_view src )
{
    if( ts_node_is_null( argsNode ) )
    {
        return {};
    }
    const std::uint32_t nc = ts_node_named_child_count( argsNode );
    if( nc == 0 )
    {
        return {};
    }
    const TSNode last = hshape::unwrapSole( ts_node_named_child( argsNode, nc - 1 ), "parenthesized_expression" );   // `( handler )` names handler
    const char*  lt   = ts_node_type( last );
    const auto   text = [ & ]( TSNode nn ) -> std::string_view
    {
        const std::uint32_t a = ts_node_start_byte( nn ), b = ts_node_end_byte( nn );
        return ( a <= b && b <= src.size() ) ? src.substr( a, b - a ) : std::string_view{};
    };
    if( kindIs( lt, "identifier" ) )
    {
        return finalSegment( text( last ) );
    }
    if( kindIs( lt, "member_expression" ) )
    {
        const TSNode prop = fieldChild( last, NodeField::Property );
        if( !ts_node_is_null( prop ) )
        {
            return finalSegment( text( prop ) );
        }
    }
    return {};   // arrow_function / function_expression / anything else → inline, no name
}

// Flask `methods=[...]` keyword argument: a single-method list resolves to that verb; absent/empty/multi
// ⇒ the caller applies its own default (Flask defaults to GET when `methods=` is absent entirely).
// shared tail of every keyword-argument / options-object method extractor below: a "string" node's
// unquoted, lowercased text, resolved through model.h::kHttpMethodTable. Unknown for anything that isn't
// a plain string literal (never guess).
inline HttpMethod stringNodeToMethod( TSNode strNode, std::string_view src )
{
    if( ts_node_is_null( strNode ) || !kindIs( ts_node_type( strNode ), "string" ) )
    {
        return HttpMethod::Unknown;
    }
    const std::uint32_t a = ts_node_start_byte( strNode ), b = ts_node_end_byte( strNode );
    if( a > b || b > src.size() )
    {
        return HttpMethod::Unknown;
    }
    std::string verb = ffiUnquote( src.substr( a, b - a ) );
    for( char& ch : verb )
    {
        ch = char( std::tolower( static_cast<unsigned char>( ch ) ) );
    }
    return httpMethodFromName( verb );
}

inline HttpMethod pyMethodsKeyword( TSNode argsNode, std::string_view src, bool& hasKeyword )
{
    hasKeyword = false;
    if( ts_node_is_null( argsNode ) )
    {
        return HttpMethod::Unknown;
    }
    // O(children): `@app.route( "/x", # … methods=[…] )` — 58x at 16 000 (childwalkscalecheck B33)
    HttpMethod  method = HttpMethod::Unknown;
    ChildCursor cursor( argsNode );
    forEachNamedChild( argsNode, cursor.cur, [ & ]( TSNode c )
    {
        if( !kindIs( ts_node_type( c ), "keyword_argument" ) )
        {
            return true;
        }
        const TSNode nameN = fieldChild( c, NodeField::Name );
        if( ts_node_is_null( nameN ) )
        {
            return true;
        }
        const std::uint32_t na = ts_node_start_byte( nameN ), nb = ts_node_end_byte( nameN );
        if( na > nb || nb > src.size() || src.substr( na, nb - na ) != "methods" )
        {
            return true;
        }
        hasKeyword = true;
        const TSNode valueN = fieldChild( c, NodeField::Value );
        if( !ts_node_is_null( valueN ) && kindIs( ts_node_type( valueN ), "list" ) && ts_node_named_child_count( valueN ) == 1 )
        {
            method = stringNodeToMethod( ts_node_named_child( valueN, 0 ), src );   // else 0 or >1 verbs → ambiguous, path-only match
        }
        return false;
    } );
    return method;
}

// JS options-object `{ method: 'POST', ... }`: the `method` property's string-literal value, else Unknown
// (never guess — an absent/non-literal method key leaves the USE's method Unknown, which matches ANY DEF
// method per routematch::methodsCompatible in graph.h).
inline HttpMethod jsMethodProperty( TSNode objNode, std::string_view src )
{
    if( ts_node_is_null( objNode ) || !kindIs( ts_node_type( objNode ), "object" ) )
    {
        return HttpMethod::Unknown;
    }
    // O(children): `fetch( '/x', { /*…*/ method: 'POST' } )` — 55x at 16 000 (childwalkscalecheck B34)
    HttpMethod  method = HttpMethod::Unknown;
    ChildCursor cursor( objNode );
    forEachNamedChild( objNode, cursor.cur, [ & ]( TSNode c )
    {
        if( !kindIs( ts_node_type( c ), "pair" ) )
        {
            return true;
        }
        const TSNode keyN = fieldChild( c, NodeField::Key );
        if( ts_node_is_null( keyN ) )
        {
            return true;
        }
        const char* kt = ts_node_type( keyN );
        const std::uint32_t ka = ts_node_start_byte( keyN ), kb = ts_node_end_byte( keyN );
        if( ka > kb || kb > src.size() )
        {
            return true;
        }
        std::string key;
        if( kindIs( kt, "property_identifier" ) )
        {
            key = std::string( src.substr( ka, kb - ka ) );
        }
        else if( kindIs( kt, "string" ) )
        {
            key = ffiUnquote( src.substr( ka, kb - ka ) );
        }
        if( key != "method" )
        {
            return true;
        }
        method = stringNodeToMethod( fieldChild( c, NodeField::Value ), src );
        return false;
    } );
    return method;
}

// What a registrar call's receiver identifier was BOUND to in this file (CodeRabbit 6136091149 on #942), read
// from the `const|let|var name = value` declarations of each enclosing program / statement_block, nearest first.
// Each block reads at most kReceiverDeclScan statements, so a file of N registrations stays O(N) (the
// childwalkscalecheck rule); a receiver declared further down, or bound as a parameter or an import, is Unbound, and a
// parameter between the call and an outer declaration shadows it. A write after the declaration is not read
// (`let cache = new Map(); cache = express()` keeps MapStore): IDEAS_LIST ROUTE-RECEIVER-PROVENANCE.
enum class ReceiverBinding : std::uint8_t
{
    Unbound,    // no declaration in reach: the name is the only evidence
    Module,     // `= require( … )`: a module object (node's http, a client library)
    MapStore,   // `= new Map()` / `new WeakMap()`: a proven key-value store, never a router
    ClientMade, // a call or `new` rooted at a client name (`axios.create()`, `request( app )`)
    Made,       // any other call or `new` (`express()`, `new Hono()`, `Router()`): an app or router instance
    Other,      // an alias, a literal, an await, no initializer
};

// The receiver names that mean a client: a library on sight, a generic word only when this file did not make it a server.
struct ClientName
{
    std::string_view name;
    bool             generic;
};
inline constexpr ClientName kClientNames[] = { { "axios", false }, { "fetch", false }, { "$", false },
                                               { "request", true }, { "client", true }, { "http", true } };

// The leftmost name of a callee chain: `axios.create` → axios, `require( 'express' ).Router` → require; "" when not a name.
inline std::string_view calleeRootName( TSNode callee, std::string_view src )
{
    for( int depth = 0; depth < 32; ++depth )
    {
        const bool member = kindIs( ts_node_type( callee ), "member_expression" );
        if( !member && !kindIs( ts_node_type( callee ), "call_expression" ) )
        {
            break;
        }
        callee = fieldChild( callee, member ? NodeField::Object : NodeField::Function );
    }
    return kindIs( ts_node_type( callee ), "identifier" ) ? nodeTextOf( callee, src ) : std::string_view{};
}

inline ReceiverBinding bindingOfValue( TSNode value, std::string_view src )
{
    value = hshape::unwrapSole( value, "parenthesized_expression" );
    const bool isCall = kindIs( ts_node_type( value ), "call_expression" );
    if( !isCall && !kindIs( ts_node_type( value ), "new_expression" ) )
    {
        return ReceiverBinding::Other;
    }
    const TSNode           callee = fieldChild( value, isCall ? NodeField::Function : NodeField::Constructor );
    const std::string_view direct = kindIs( ts_node_type( callee ), "identifier" ) ? nodeTextOf( callee, src ) : std::string_view{};
    if( isCall && direct == "require" )
    {
        return ReceiverBinding::Module;
    }
    if( !isCall && ( direct == "Map" || direct == "WeakMap" ) )
    {
        return ReceiverBinding::MapStore;
    }
    return findByField( kClientNames, &ClientName::name, calleeRootName( callee, src ) ) != nullptr ? ReceiverBinding::ClientMade : ReceiverBinding::Made;
}

// The value a `const|let|var` statement binds `name` to; found=false when the statement does not declare it.
struct DeclaredValue
{
    bool   found = false;
    TSNode value{};
};

inline DeclaredValue declaredValue( TSNode stmt, std::string_view name, std::string_view src, TSTreeCursor& cur )
{
    DeclaredValue out;
    if( kindIs( ts_node_type( stmt ), "export_statement" ) )
    {
        stmt = fieldChild( stmt, NodeField::Declaration );   // `export const http = express()` declares as its unexported twin
    }
    if( ts_node_is_null( stmt ) || ( !kindIs( ts_node_type( stmt ), "lexical_declaration" ) && !kindIs( ts_node_type( stmt ), "variable_declaration" ) ) )
    {
        return out;
    }
    forEachNamedChild( stmt, cur, [ & ]( TSNode decl )
    {
        const TSNode nm = fieldChild( decl, NodeField::Name );
        out.found = kindIs( ts_node_type( decl ), "variable_declarator" ) && kindIs( ts_node_type( nm ), "identifier" ) && nodeTextOf( nm, src ) == name;
        out.value = out.found ? fieldChild( decl, NodeField::Value ) : TSNode{};
        return !out.found;
    } );
    return out;
}

// Does `scope` (a function's parameter list, an arrow's lone parameter, a catch clause's binding) bind `name`? Such a
// binding shadows every declaration further out, so the lookup stops there (CodeRabbit 6149224310 on #966).
inline bool parameterBinds( TSNode scope, std::string_view name, std::string_view src )
{
    for( const NodeField field : { NodeField::Parameters, NodeField::Parameter } )
    {
        const TSNode params = fieldChild( scope, field );
        if( ts_node_is_null( params ) )
        {
            continue;
        }
        // equality, never an ordered search: ranges::less over string vs string_view runs libstdc++'s _S_compare, whose
        // n1 - n2 wraps in size_type and trips the Linux asan leg's -fsanitize=integer (packtaskcheck ARM E on c08420b6f)
        const std::vector<std::string> names = jsPatternNames( params, src );
        if( std::ranges::find( names, name ) != names.end() )
        {
            return true;
        }
    }
    return false;
}

inline ReceiverBinding receiverBinding( TSNode call, std::string_view name, std::string_view src )
{
    constexpr int kReceiverDeclScan = 64;
    for( TSNode block = ts_node_parent( call ); !ts_node_is_null( block ); block = ts_node_parent( block ) )
    {
        if( parameterBinds( block, name, src ) )
        {
            return ReceiverBinding::Unbound;   // `function configure( http )`: the parameter, not an outer `http`, reaches the call
        }
        if( !kindIs( ts_node_type( block ), "program" ) && !kindIs( ts_node_type( block ), "statement_block" ) )
        {
            continue;
        }
        int           seen = 0;
        DeclaredValue hit;
        ChildCursor   stmtCursor( block );
        ChildCursor   declCursor( block );
        forEachNamedChild( block, stmtCursor.cur, [ & ]( TSNode stmt )
        {
            hit = declaredValue( stmt, name, src, declCursor.cur );
            return !hit.found && ++seen < kReceiverDeclScan;
        } );
        if( hit.found )
        {
            return ts_node_is_null( hit.value ) ? ReceiverBinding::Other : bindingOfValue( hit.value, src );
        }
    }
    return ReceiverBinding::Unbound;
}

// May `name.VERB( '/path', handler )` be a registration? Never on a client library, a client instance this file made
// (`const api = axios.create()`, CodeRabbit 6148679866) or a proven Map; a generic
// client-sounding name (`http`, `client`, `request`) only when this file made it (`const http = express()`).
inline bool receiverMayRegister( TSNode call, std::string_view name, std::string_view src )
{
    const ClientName* client = findByField( kClientNames, &ClientName::name, name );
    if( client != nullptr && !client->generic )
    {
        return false;
    }
    const ReceiverBinding bound = receiverBinding( call, name, src );
    return bound != ReceiverBinding::MapStore && bound != ReceiverBinding::ClientMade && ( client == nullptr || bound == ReceiverBinding::Made );
}

// #448: the tags queries capture the registrar shapes (`@route.def`); this arm re-checks what a query
// cannot — the verb table, the leading-'/' first argument (firstPathStringArg's own rule) and a
// function-valued handler — and pushes the same RouteDef the old text-gated walk did. The client
// shapes (fetch / axios.<verb> / requests.<verb>) stay in the walk below; they are route USES.
void routeDefFromCapture( std::uint32_t fileId, std::string_view src, TSNode n, std::vector<RouteDef>& routeDefs )
{
    const auto nodeSrc = [ & ]( TSNode nn ) noexcept -> std::string_view { return nodeTextOf( nn, src ); };

    // the two shapes are disjoint node names (each grammar emits only its own), so the dispatch
    // needs no Lang:: compare — the langidentity ratchet keeps shared-file predicates at ceiling
    if( kindIs( ts_node_type( n ), "call_expression" ) )
    {
        const TSNode fn = fieldChild( n, NodeField::Function );
        if( ts_node_is_null( fn ) || !kindIs( ts_node_type( fn ), "member_expression" ) )
        {
            return;
        }
        // a known client callee is never a registration, even with a matching
        // string+function shape (axios.get('/x', config), supertest .get)
        {
            const TSNode objN = fieldChild( fn, NodeField::Object );
            if( !ts_node_is_null( objN ) && kindIs( ts_node_type( objN ), "identifier" ) && !receiverMayRegister( n, nodeTextOf( objN, src ), src ) )
            {
                return;
            }
        }
        const TSNode propN      = fieldChild( fn, NodeField::Property );
        const HttpMethod method = httpMethodFromName( nodeSrc( propN ) );
        if( method == HttpMethod::Unknown )
        {
            return;   // not a recognized verb shortcut
        }
        const TSNode argsNode = fieldChild( n, NodeField::Arguments );
        const std::string path = firstPathStringArg( argsNode, src );
        if( path.empty() )
        {
            return;   // no leading-'/' string as the first argument
        }
        // the near-miss discriminator (#448): the LAST argument must be function-valued — an
        // identifier, a member access or an inline function/arrow, parenthesized or not. A
        // `Map.get('/x', fallback)` with a non-function default stops here, and a receiver bound to
        // `new Map()` in this file stopped above; `this.cache.get('/x', fn)` or an imported cache is the
        // residual (the false-positive count on the hono/starlette corpora rides the gate).
        const std::uint32_t argCount = ts_node_named_child_count( argsNode );
        if( ts_node_is_null( argsNode ) || argCount < 2 )
        {
            return;
        }
        const TSNode lastArg  = hshape::unwrapSole( ts_node_named_child( argsNode, argCount - 1 ), "parenthesized_expression" );
        const char*  lastKind = ts_node_type( lastArg );
        if( !( kindIs( lastKind, "identifier" ) || kindIs( lastKind, "member_expression" )
               || kindIs( lastKind, "arrow_function" ) || kindIs( lastKind, "function_expression" ) ) )
        {
            return;
        }
        routeDefs.push_back( RouteDef{ fileId, ts_node_start_point( n ).row + 1, method, path, lastArgHandlerName( argsNode, src ) } );
        return;
    }

    else if( kindIs( ts_node_type( n ), "decorator" ) )
    {
        // the capture is on the DECORATOR: one match per decorator, so stacked
        // decorators each produce exactly one route. The handler name climbs
        // to the enclosing decorated_definition's function_definition.
        const TSNode dd = ts_node_parent( n );
        std::string  handlerName;
        if( !ts_node_is_null( dd ) && kindIs( ts_node_type( dd ), "decorated_definition" ) )
        {
            const TSNode defNode = fieldChild( dd, NodeField::Definition );
            if( !ts_node_is_null( defNode ) && kindIs( ts_node_type( defNode ), "function_definition" ) )
            {
                const TSNode nameNode = fieldChild( defNode, NodeField::Name );
                if( !ts_node_is_null( nameNode ) )
                {
                    handlerName.assign( nodeTextOf( nameNode, src ) );
                }
            }
        }
        const TSNode expr = ts_node_named_child( n, 0 );
        if( ts_node_is_null( expr ) || !kindIs( ts_node_type( expr ), "call" ) )
        {
            return;
        }
        const TSNode fn = fieldChild( expr, NodeField::Function );
        if( ts_node_is_null( fn ) || !kindIs( ts_node_type( fn ), "attribute" ) )
        {
            return;
        }
        const std::string_view attrName = nodeTextOf( fieldChild( fn, NodeField::Attribute ), src );
        const TSNode argsNode = fieldChild( expr, NodeField::Arguments );
        const std::string path = firstPathStringArg( argsNode, src );
        if( path.empty() )
        {
            return;
        }
        HttpMethod method = HttpMethod::Unknown;
        if( attrName == "route" )
        {
            bool hasKeyword = false;
            const HttpMethod fromKeyword = pyMethodsKeyword( argsNode, src, hasKeyword );
            method = hasKeyword ? fromKeyword : HttpMethod::Get;
        }
        else
        {
            method = httpMethodFromName( attrName );
            if( method == HttpMethod::Unknown )
            {
                return;
            }
        }
        routeDefs.push_back( RouteDef{ fileId, ts_node_start_point( n ).row + 1, method, path, handlerName } );
    }
}

// One visitor on the shared pre-order stream (streamSideCaptures below). The pass arms only on Python/JS/TS;
// the SERVER detectors stay gated on a file-level framework signal, so a framework-free file still captures
// no route DEF and the whole feature stays byte-inert on a framework-free corpus.
struct RouteCtx
{
    std::uint32_t              fileId = 0;
    std::string_view           src;
    std::vector<RouteDef>*     routeDefs = nullptr;
    std::vector<RawRouteUse>*  routeUses = nullptr;
    bool                       py = false;
    bool                       js = false;
};

RouteCtx makeRouteCtx( std::uint32_t fileId, Lang lang, std::string_view src,
                       std::vector<RouteDef>& routeDefs, std::vector<RawRouteUse>& routeUses )
{
    RouteCtx cx;
    cx.fileId        = fileId;
    cx.src           = src;
    cx.routeDefs     = &routeDefs;
    cx.routeUses     = &routeUses;
    cx.py            = ( lang == Lang::Python );
    cx.js            = ( lang == Lang::TypeScript || lang == Lang::JavaScript );
    // #448: the SERVER detectors moved to the tags queries (routeDefFromCapture above) — the old
    // file-level framework gates (express/fastify, flask/fastapi text substrings) are gone with them;
    // a framework-free file that names a handler registers a route on shape alone now.
    return cx;
}

void routesVisitNode( RouteCtx& cx, TSNode n, const char* t )
{
    FUSEPROBE_BUMP( kRoutes );
    const std::uint32_t        fileId        = cx.fileId;
    const std::string_view     src           = cx.src;
    std::vector<RawRouteUse>&  routeUses     = *cx.routeUses;
    const bool                 py            = cx.py;
    const bool                 js            = cx.js;

    const auto nodeSrc = [ & ]( TSNode nn ) noexcept -> std::string_view { return nodeTextOf( nn, src ); };

        // JS/TS: ONE dispatch        // #448: the server side (`obj.VERB('/path', handler)`) reads as a tags capture now
        // (routeDefFromCapture above, queries/{javascript,typescript,tsx}/tags.scm); this walk keeps
        // the CLIENT shapes only — `fetch(...)` and `axios.<verb>(...)` — whose callee shape is
        // specific enough to have never needed a file gate.
        if( js && kindIs( t, "call_expression" ) )
        {
            const TSNode fn = fieldChild( n, NodeField::Function );

            if( !ts_node_is_null( fn ) && kindIs( ts_node_type( fn ), "identifier" ) && nodeSrc( fn ) == "fetch" )
            {
                const TSNode argsNode = fieldChild( n, NodeField::Arguments );
                const std::string path = firstPathStringArg( argsNode, src );
                if( !path.empty() )
                {
                    HttpMethod method = HttpMethod::Get;   // fetch's documented default when no options object
                    if( ts_node_named_child_count( argsNode ) >= 2 )
                    {
                        method = jsMethodProperty( ts_node_named_child( argsNode, 1 ), src );
                    }
                    routeUses.push_back( RawRouteUse{ fileId, ts_node_start_byte( n ), ts_node_start_point( n ).row + 1, method, path } );
                }
            }
            else if( !ts_node_is_null( fn ) && kindIs( ts_node_type( fn ), "member_expression" ) )
            {
                const TSNode objN = fieldChild( fn, NodeField::Object );
                if( !ts_node_is_null( objN ) && kindIs( ts_node_type( objN ), "identifier" ) && nodeSrc( objN ) == "axios" )
                {
                    const TSNode propN     = fieldChild( fn, NodeField::Property );
                    const HttpMethod method = httpMethodFromName( nodeSrc( propN ) );
                    if( method != HttpMethod::Unknown )
                    {
                        const TSNode argsNode = fieldChild( n, NodeField::Arguments );
                        const std::string path = firstPathStringArg( argsNode, src );
                        if( !path.empty() )
                        {
                            routeUses.push_back( RawRouteUse{ fileId, ts_node_start_byte( n ), ts_node_start_point( n ).row + 1, method, path } );
                        }
                    }
                }
            }
        }
                // Python client: requests.get('/path') / requests.post('/path', json=...)
        else if( py && kindIs( t, "call" ) )
        {
            const TSNode fn = fieldChild( n, NodeField::Function );
            if( !ts_node_is_null( fn ) && kindIs( ts_node_type( fn ), "attribute" ) )
            {
                const TSNode objN = fieldChild( fn, NodeField::Object );
                if( !ts_node_is_null( objN ) && kindIs( ts_node_type( objN ), "identifier" ) && nodeSrc( objN ) == "requests" )
                {
                    const TSNode attrN     = fieldChild( fn, NodeField::Attribute );
                    const HttpMethod method = httpMethodFromName( nodeSrc( attrN ) );
                    if( method != HttpMethod::Unknown )
                    {
                        const TSNode argsNode = fieldChild( n, NodeField::Arguments );
                        const std::string path = firstPathStringArg( argsNode, src );
                        if( !path.empty() )
                        {
                            routeUses.push_back( RawRouteUse{ fileId, ts_node_start_byte( n ), ts_node_start_point( n ).row + 1, method, path } );
                        }
                    }
                }
            }
        }
}

// ── ABS-3 READ / WRITE use-site capture ──────────────────────────────────────────────────────────────
// Walk a subtree and record every IDENTIFIER reference that is a value READ or an assignment WRITE, so the
// use-site index can report read-vs-write per site. The call sites (`f()` / `x.m()`) are already captured
// by the tags query as @reference.call (role=Call); the inheritance/import sites by captureBases/Includes —
// so this walk deliberately EXCLUDES those to avoid double-counting:
//   * the function-position identifier of a call (`foo` in `foo()`, `m` in `x.m()`) → already a Call ref.
//   * a definition's own name / declarator (`x` in `int x;`, `f` in `void f(){}`) → a DEF, not a use.
//   * type positions (`Foo` in `Foo x;`) → captured as inherit/compose where relevant, not a value use.
// WRITE classification (the precision-critical half): an identifier is a Write iff it is the LHS target of
//   an assignment_expression / augmented assignment (C++ `=` `+=` … are all assignment_expression; Python
//   `assignment` / `augmented_assignment`) OR the operand of a `++`/`--` (`update_expression`). Everything
//   else that references a name in a value position is a Read. Pure-syntactic, deterministic.

// two AST nodes refer to the SAME source token iff they span the identical [start,end) byte range. Used to
// test "is THIS identifier the node sitting in field X of its parent" without depending on ts_node_eq.
inline bool sameSpan( TSNode a, TSNode b ) noexcept
{
    return ts_node_start_byte( a ) == ts_node_start_byte( b ) && ts_node_end_byte( a ) == ts_node_end_byte( b );
}

// does `outer`'s [start,end) byte range contain ALL of `inner`? Used by the tags-pass body-climb to tell a
// def that IS an ancestor's signature (outside its body — adopt the ancestor's span) from a def spelled
// INSIDE that body (a nested JS/TS closure — adopting would broadcast the encloser's span onto it).
inline bool spanContains( TSNode outer, TSNode inner ) noexcept
{
    return ts_node_start_byte( inner ) >= ts_node_start_byte( outer ) && ts_node_end_byte( inner ) <= ts_node_end_byte( outer );
}

// is `id` the LHS write-target of its enclosing assignment/update? A4-F24: implements the documented contract
// — `a[i] = …` / `p->f = …` make the BASE OBJECT (`a`, `p`) the target, while the index `i` / member `f` stay
// reads. We climb through subscript/field chains while `id` is the base object (the leading sub-expression
// that shares its parent's start byte — the base always begins at the whole `a[i]`/`p->f` expression's first
// byte; the index/member begin later), then test the assignment/update parent of the climbed node.
// the TAIL both write-target tests share: is `node` (already climbed to the outermost expression it is the
// base of) an update operand, or exactly the `left` side of an assignment?
inline bool isUpdateOrAssignmentTarget( TSNode node ) noexcept
{
    const TSNode parent = parentOf( node );
    if( ts_node_is_null( parent ) )
    {
        return false;
    }
    const char* pt = ts_node_type( parent );

    // C++ `x++` / `--x` and Python aug targets handled via update_expression (the operand is the target).
    if( kindIs( pt, "update_expression" ) )
    {
        return true;
    }

    // direct LHS of an assignment: parent is the assignment node and `node` sits in its `left` field.
    const bool isAssign =    kindIs( pt, "assignment_expression" )       // C++ `=` `+=` `-=` …
                          || kindIs( pt, "assignment" )                  // Python `=`
                          || kindIs( pt, "augmented_assignment" );       // Python `+=` …
    if( isAssign )
    {
        const TSNode lhs = fieldChild( parent, NodeField::Left );
        return !ts_node_is_null( lhs ) && sameSpan( lhs, node );
    }
    return false;
}

// climb from `node` to the outermost expression it is the BASE of: through subscripts always (`a[i]` — the
// element write is the container's), and through member accesses only when `throughMemberAccess` (`a.b`:
// a bare identifier inherits the whole chain's target-ness; a member access does NOT climb further, because
// in `a.b.c = 1` only `c` is written and `b` is traversed).
inline TSNode outermostBaseOf( TSNode node, bool throughMemberAccess ) noexcept
{
    for( TSNode up = parentOf( node ); !ts_node_is_null( up ); up = parentOf( node ) )
    {
        const char* ut = ts_node_type( up );
        const bool isSubscript = kindIs( ut, "subscript_expression" ) || kindIs( ut, "subscript" );   // C/C++ · Python `a[i]`
        const bool isMember    = kindIs( ut, "field_expression" ) || kindIs( ut, "attribute" );       // C/C++ `p->f`,`a.b` · Python `a.b`
        const bool climbs      = isSubscript || ( throughMemberAccess && isMember );
        if( !( climbs && ts_node_start_byte( up ) == ts_node_start_byte( node ) ) )
        {
            break;                              // `node` is the index/member, or the chain ended → stop climbing
        }
        node = up;                              // `node` is the base object → it inherits the whole a[i]/p->f target-ness
    }
    return node;
}

inline bool isWriteTarget( TSNode id ) noexcept
{
    return isUpdateOrAssignmentTarget( outermostBaseOf( id, /*throughMemberAccess=*/ true ) );
}

// is `id` the callee/function-position name of a call (already captured as a Call ref by the tags query)?
inline bool isCallCallee( TSNode id ) noexcept
{
    const TSNode parent = parentOf( id );
    if( ts_node_is_null( parent ) )
    {
        return false;
    }
    const char* pt = ts_node_type( parent );

    // bare call `foo()` — the function field is the identifier itself.
    if( kindIs( pt, "call_expression" ) || kindIs( pt, "call" ) )
    {
        const TSNode fn = fieldChild( parent, NodeField::Function );
        return !ts_node_is_null( fn ) && sameSpan( fn, id );
    }
    // member call `x.m()` / `x->m()` — `id` is the field of a field_expression/attribute that is the
    // function of a call. (The receiver `x` is NOT the callee → still captured as a read below.)
    if( kindIs( pt, "field_expression" ) || kindIs( pt, "attribute" ) )
    {
        const TSNode fieldNode = fieldChild( parent, NodeField::Field );
        const TSNode attrNode  = fieldChild( parent, NodeField::Attribute );
        const bool   isField   = ( !ts_node_is_null( fieldNode ) && sameSpan( fieldNode, id ) )
                              || ( !ts_node_is_null( attrNode )  && sameSpan( attrNode,  id ) );
        if( !isField )
        {
            return false;
        }
        const TSNode gp = parentOf( parent );   // the field-access is the callee only when its parent is a call whose `function` is it
        if( ts_node_is_null( gp ) )
        {
            return false;
        }
        const char* gt = ts_node_type( gp );
        if( !kindIs( gt, "call_expression" ) && !kindIs( gt, "call" ) )
        {
            return false;
        }
        const TSNode fn = fieldChild( gp, NodeField::Function );
        return !ts_node_is_null( fn ) && sameSpan( fn, parent );
    }
    return false;
}

// A5 shadow fix round: is `id` a DECLARATION-SITE name isNonValueContext's single-`declarator`-field probe
// (arm 2) cannot see? Pre-fix each of these leaked the DECLARED name out as a role="read" site of its own
// declaration (`int& key` param/local, `auto& [key, w]`, `for (int key : arr)`, `[key = expr]`). An
// identifier directly under a reference_declarator or a structured_binding_declarator is ALWAYS a declared
// name (value expressions live under other node types); a range-for's is its `declarator` field; an
// init-capture's is its FIRST named child (the value side of `[a = b]` stays a genuine read of b).
// `variadic_declarator` (`Ts... key`) and `attributed_declarator` (`int key [[maybe_unused]]`) join the
// unconditional arm for the same grammar reason: each holds its inner declarator as an UNNAMED child, so
// arm 2's `declarator`-field probe returns null and sees nothing. Their only bare-identifier child is the
// declared name — a pack's attributes are `attribute_declaration` nodes, never loose identifiers.
// NOT fixable here, and deliberately left listed: `int (key);` — the most-vexing parse, which tree-sitter
// resolves to an `argument_list`, the same node every genuine call ARGUMENT lives under. Suppressing that
// parent would delete real reads corpus-wide to chase a shape that is vanishingly rare in real source.
// Iteration 4 adds the shape arm 2 looks straight at and still misses: a `declaration` carries one
// `declarator` FIELD PER DECLARED NAME, so a field read — which returns the FIRST — sees
// `a` in `int a, key;` and never `key`; a bare `int key;` it misses outright, the parent type not being in
// arm 2's list at all. Iterations 1-3 could not observe either, because the block-start span suppressed the
// declaration line along with the rest of the block; declaration-point spans stop covering it.
inline bool isDeclSiteName( TSNode id, TSNode parent, const char* pt ) noexcept
{
    if( kindIs( pt, "reference_declarator" ) || kindIs( pt, "structured_binding_declarator" )
        || kindIs( pt, "variadic_declarator" ) || kindIs( pt, "attributed_declarator" ) )
    {
        return true;
    }
    if( kindIs( pt, "declaration" ) )
    {
        // O(children) on the cursor's O(1) field name, and this runs PER IDENTIFIER of the declaration:
        // the indexed form was O(names × C²) in a width a comment run sets (src/infra/tschildren.h,
        // test/childwalkscalecheck.sh arm B7).
        bool        isSlot = false;
        ChildCursor cursor( parent );
        forEachChild( parent, cursor.cur, [ & ]( TSNode c )
        {
            const char* fieldName = ts_tree_cursor_current_field_name( &cursor.cur );
            if( fieldName == nullptr || !kindIs( fieldName, "declarator" ) || !sameSpan( c, id ) )
            {
                return true;
            }
            isSlot = true;
            return false;
        } );
        return isSlot;
    }
    if( kindIs( pt, "for_range_loop" ) )
    {
        const TSNode decl = fieldChild( parent, NodeField::Declarator );
        return !ts_node_is_null( decl ) && sameSpan( decl, id );
    }
    if( kindIs( pt, "lambda_capture_initializer" ) )
    {
        return ts_node_named_child_count( parent ) > 0 && sameSpan( ts_node_named_child( parent, 0 ), id );
    }
    return false;
}

// is `id` in a NON-VALUE context — a name being DEFINED, DECLARED, or part of a qualified/scoped name —
// so it must NOT be counted as a read/write use-site? (Definition NAMES are captured by the tags query;
// qualified-name segments and declarators are not value uses.) Conservative by construction: when in doubt
// we EXCLUDE rather than mislabel — a missed read is far better than reporting a def's own name as a "read".
inline bool isNonValueContext( TSNode id ) noexcept
{
    const TSNode parent = parentOf( id );
    if( ts_node_is_null( parent ) )
    {
        return false;
    }
    const char* pt = ts_node_type( parent );

    // (1) part of a qualified / scoped NAME (`A::process` def name, `A::b()` qualified call name, `ns::T`
    //     type, `A::kConst` qualified value): the segment is not a plain value identifier. Calls/defs of
    //     this shape are captured by the tags query; qualified value reads are intentionally out of scope.
    if( kindIs( pt, "qualified_identifier" ) || kindIs( pt, "scoped_identifier" ) || kindIs( pt, "scoped_type_identifier" ) || kindIs( pt, "qualified_type_identifier" ) || kindIs( pt, "template_function" ) || kindIs( pt, "template_type" ) )
    {
        return true;
    }

    // (2) a declarator's NAME (a DEF/declaration, not a use): `int x;`, `void f()`, `Foo* p`, parameters.
    // `optional_parameter_declaration` is `parameter_declaration`'s DEFAULTED sibling (`int x = 0`) and
    // carries the same `declarator` field — probing the field, not the node type, is what keeps a default
    // VALUE that names a symbol (`int v = probe()`, a different field) a genuine use.
    if(    kindIs( pt, "function_declarator" ) || kindIs( pt, "init_declarator" )
        || kindIs( pt, "parameter_declaration" ) || kindIs( pt, "pointer_declarator" )
        || kindIs( pt, "reference_declarator" )  || kindIs( pt, "array_declarator" )
        || kindIs( pt, "optional_parameter_declaration" ) )
    {
        const TSNode decl = fieldChild( parent, NodeField::Declarator );
        if( !ts_node_is_null( decl ) && sameSpan( decl, id ) )
        {
            return true;
        }
    }
    // (2b) A5 shadow fix round: declaration-site names the field probe above cannot see (isDeclSiteName).
    if( isDeclSiteName( id, parent, pt ) )
    {
        return true;
    }
    // (3) Python function / parameter NAME field (a DEF/param, not a use).
    if( kindIs( pt, "function_definition" ) || kindIs( pt, "parameters" )
        || kindIs( pt, "typed_parameter" ) || kindIs( pt, "default_parameter" )
        || kindIs( pt, "lambda_parameters" ) )
    {
        const TSNode nm = fieldChild( parent, NodeField::Name );
        if( ( !ts_node_is_null( nm ) && sameSpan( nm, id ) ) || kindIs( pt, "parameters" ) || kindIs( pt, "lambda_parameters" ) )
        {
            return true;   // every direct child of a parameter list is a param NAME, not a use
        }
    }
    return false;
}

// One visitor on the shared pre-order stream (streamSideCaptures below). It keeps its OWN 512-node depth
// cap — twice the other passes' — which the shared stream honours per visitor: past 256 the FFI/route/bind
// visitors stop being called while this one keeps receiving nodes, exactly as their separate walks behaved.
struct UseCtx
{
    std::uint32_t        fileId = 0;
    Lang                 lang {};
    std::string_view     src;
    std::vector<RawRef>* refs = nullptr;
};

// A bare TYPE-MENTION node — the RefRole::Type accept set. DELIBERATELY NARROWER than isBaseTypeNode
// above, which was written for base clauses and is a superset that would misfire here:
//   * `identifier` is in that table for TS/Python base clauses; here it is already the VALUE path below,
//     and accepting it twice would re-label every ordinary read as a type.
//   * `qualified_identifier` / `scoped_type_identifier` / `generic_type` / `generic_name` /
//     `qualified_name` are CONTAINERS whose own name segment is a `type_identifier` child. Accepting the
//     container as well would emit two refs for one mention, and `qualified_name` in particular is C#'s
//     dotted-value node — a value read wearing a type node's name.
// So: the leaf node that actually spells a type, and nothing else. `std::vector<Widget>` yields exactly
// one Type ref (`Widget`); `vector` is skipped by isNonValueContext's qualified-segment rule, the same
// rule that already keeps a qualified VALUE read out of the index. The value-uses pass is armed for
// C++/ObjC/Python only (see streamSideCaptures' arming), and Python spells its annotations with plain
// `identifier`, so `user_type` (Swift) / `type_identifier` (Rust, Java, TS) are unreachable today and are
// NOT listed — a kind in this table that no armed language can produce is a claim the gate cannot check.
inline bool isTypeMentionNode( const char* nt ) noexcept
{
    static const char* const kTypeMentionKinds[] = {
        "type_identifier",   // C/C++/ObjC — the leaf node that names a class, struct, enum or typedef
    };
    for( const char* k : kTypeMentionKinds )
    {
        if( std::strcmp( nt, k ) == 0 )
        {
            return true;
        }
    }
    return false;
}

// A type-name node that is NOT a mention of some other definition. Three shapes, and each would be a
// distinct kind of lie in the use-site index:
//   (a) the NAME of a type DEFINITION (`struct Widget {…}`, `enum class E : int`, `using A = B;`,
//       `typedef struct X Y;`) — a definition is not a use of itself, and emitting one would give every
//       indexed type a permanent self-reference and inflate every blast radius by exactly one row.
//   (b) a BASE CLAUSE — that position already has its own role (RefRole::Extends, emitted by
//       captureBases), so a second row would double-count the one relation the tool already models.
//   (c) a TYPE PARAMETER's own name (`template< typename T >`) — T is being declared here, not named.
inline bool isTypeDeclarationSite( TSNode id ) noexcept
{
    const TSNode parent = parentOf( id );
    if( ts_node_is_null( parent ) )
    {
        return false;
    }
    const char* pt = ts_node_type( parent );

    // (b) base clause — RefRole::Extends owns this position.
    if( kindIs( pt, "base_class_clause" ) )
    {
        return true;
    }

    // (c) a type parameter DECLARES its name.
    if(    kindIs( pt, "type_parameter_declaration" ) || kindIs( pt, "variadic_type_parameter_declaration" )
        || kindIs( pt, "optional_type_parameter_declaration" ) )
    {
        return true;
    }

    // (a) the `name` field of a type definition — probe the FIELD, not the node type, so a base name or a
    // member type sitting under the same parent kind stays a genuine mention.
    static const char* const kTypeDefParents[] = {
        "struct_specifier", "class_specifier", "union_specifier", "enum_specifier", "alias_declaration", "concept_definition",
    };
    for( const char* k : kTypeDefParents )
    {
        if( std::strcmp( pt, k ) == 0 )
        {
            const TSNode nm = fieldChild( parent, NodeField::Name );
            if( !ts_node_is_null( nm ) && sameSpan( nm, id ) )
            {
                return true;
            }
        }
    }
    // `typedef struct X Y;` — Y is the DECLARATOR field and is the new name; X keeps its mention.
    if( kindIs( pt, "type_definition" ) )
    {
        const TSNode dc = fieldChild( parent, NodeField::Declarator );
        if( !ts_node_is_null( dc ) && sameSpan( dc, id ) )
        {
            return true;
        }
    }
    return false;
}

// member-variable round (card A3): is `id` the FIELD half of a member access — C/C++ `a.f` / `p->f`
// (field_expression, `.field`), Python `o.f` (attribute, `.attribute`)? Returns the access node, or a null
// node. The receiver half (`a`, `p`, `o`) is NOT this shape and keeps its bare-identifier treatment.
inline TSNode memberAccessOfField( TSNode id, Lang lang ) noexcept
{
    const TSNode parent = parentOf( id );
    if( ts_node_is_null( parent ) || !isMemberAccessNode( ts_node_type( parent ), lang ) )
    {
        return TSNode{};
    }
    const TSNode fieldNode = memberAccessField( parent, lang );
    return ( !ts_node_is_null( fieldNode ) && sameSpan( fieldNode, id ) ) ? parent : TSNode{};
}

// The member twin of isWriteTarget: the ACCESS node (`a.f`), climbing only through subscripts (`a.buf[i] = v`
// writes the member array, the same rule the bare form applies to `arr[i] = v`), is an update operand or the
// LEFT side of an assignment. Deliberately NOT climbed through a further member access: in `a.b.c = 1` only
// `c` is written and `b` is traversed — a READ. Pass-by-non-const-reference (`mutate( a.f )`) and address-of
// (`&a.f`) are reads here; a write through either is a disclosed miss, never a claim.
inline bool isMemberWriteTarget( TSNode access ) noexcept
{
    return isUpdateOrAssignmentTarget( outermostBaseOf( access, /*throughMemberAccess=*/ false ) );
}

// What the value-use visitor accepts at one node, decided ONCE: `accept` false ⇒ nothing to record; else
// `typeMention` marks the role=Type set and `access` is the member-access node when the identifier is the
// FIELD half of `a.f` / `p->f` / Python `o.f` (null for a bare identifier).
struct UseSiteShape
{
    bool   accept      = false;
    bool   typeMention = false;
    TSNode access {};
};

inline UseSiteShape classifyUseSite( TSNode n, const char* t, Lang lang ) noexcept
{
    UseSiteShape shape;
    shape.typeMention = isTypeMentionNode( t );
    const bool isFieldIdent = kindIs( t, "field_identifier" );
    if( !shape.typeMention && !isFieldIdent && !kindIs( t, "identifier" ) )
    {
        return shape;
    }
    if( isCallCallee( n ) || isNonValueContext( n ) || ( shape.typeMention && isTypeDeclarationSite( n ) ) )
    {
        return shape;
    }
    shape.access = shape.typeMention ? TSNode{} : memberAccessOfField( n, lang );
    shape.accept = !isFieldIdent || !ts_node_is_null( shape.access );   // a field_identifier outside a member access is a declaration site
    return shape;
}

// The receiver shape of a member-access use, stamped on the ref so graph.h collectFieldUseSites can resolve
// the site to an OWNER: recv=ThisObj/NamedVar/FieldOfThis/FieldOfVar — on a Read/Write ref, recv != None
// MEANS "a member access", and FieldOfVar with an empty recvVar means the receiver was too rich to classify.
inline void stampMemberReceiver( RawRef& r, TSNode access, Lang lang, std::string_view src )
{
    const TSNode recvNode = memberAccessReceiver( access, lang );
    RecvShape    rs       = ts_node_is_null( recvNode ) ? RecvShape{} : classifyReceiver( recvNode, lang, src, /*allowChain=*/ true );
    r.recv      = rs.kind == RecvKind::None ? RecvKind::FieldOfVar : rs.kind;   // a member access is never a bare name
    r.recvVar   = rs.var;
    r.setFieldName( std::move( rs.field ) );
}

void usesVisitNode( UseCtx& cx, TSNode n, const char* t )
{
    FUSEPROBE_BUMP( kUses );
    // Three accept sets, one visitor. (1) bare value identifiers (C++ `identifier`, Python `identifier`) →
    // role=Read/Write, unchanged. (2) the FIELD half of a non-call member access (`obj.field` / `p->field` /
    // Python `o.field` — C/C++ `field_identifier`, Python `identifier` under an `attribute`) → role=Read/Write
    // with the RECEIVER shape recorded on the ref (recv=ThisObj/NamedVar/FieldOfThis/FieldOfVar — on a
    // Read/Write ref, recv != None MEANS "a member access", and FieldOfVar with an empty recvVar means the
    // receiver was too rich to classify), so graph.h collectFieldUseSites can resolve the site to an OWNER
    // instead of matching the bare name (the member-variable round, card A3). A field_identifier anywhere else
    // (a declarator, a designated initializer) is a declaration, never a use. (3) bare TYPE mentions
    // (`type_identifier`) → role=Type: a type named in a signature, a declaration or a template argument IS
    // a dependency on that type, and it was captured by NOTHING before this. All three roles stay OUT of the
    // call graph (buildGraph admits Call and Macro only), so the default ranked map is byte-identical either way.
    const UseSiteShape shape = classifyUseSite( n, t, cx.lang );
    if( !shape.accept )
    {
        return;
    }
    const std::string_view src      = cx.src;
    const std::uint32_t    a        = ts_node_start_byte( n ), b = ts_node_end_byte( n );
    const bool             isMember = !ts_node_is_null( shape.access );
    if( a < b && b <= src.size() )
    {
        RawRef r;
        r.fileId    = cx.fileId;
        r.startByte = a;
        r.line      = ts_node_start_point( n ).row + 1;
        r.lang      = cx.lang;
        const bool isWrite = isMember ? isMemberWriteTarget( shape.access ) : isWriteTarget( n );
        r.role      = shape.typeMention ? RefRole::Type : ( isWrite ? RefRole::Write : RefRole::Read );
        r.valueUse  = true;   // ONE-PARSE: a rich-family row; a lean ingest drops it (ingest_parsepool.h dropRichOnlyFacts)
        r.name      = finalSegment( src.substr( a, b - a ) );   // bare identifier → already final segment
        if( isMember )
        {
            stampMemberReceiver( r, shape.access, cx.lang, src );
        }
        cx.refs->push_back( std::move( r ) );
    }
}

bool prepareParserFor( TSParser* parser, const LangEntry& le )
{
    const TSLanguage* lang = le.grammar();
    if( lang == nullptr )
    {
        return false;
    }

    if( !ts_parser_set_language( parser, lang ) || !grammarAbiOk( lang ) )
    {
        // never emit a silently-empty tree — say which language we dropped.
        rw::emitTo( stderr, "[ripwire] grammar ABI mismatch or set_language failed for {} — skipping language\n",
                      std::string( le.querySub ).c_str() );
        return false;
    }
    return true;
}

// ── cold-ingest profile scopes by LANGUAGE FAMILY (cli-perf-068 STEP 0) ──────────────────────────────────────────
// A PROFILE_SCOPE names one code site, so the parse pool's per-file phases (parse, side captures, tags captures) are
// opened through underExtractScope, which picks one of eight family-named sites per phase: the self-profile then splits
// a cold index's parse and extraction cost by language family (the LLVM memory run reads these). In a build without
// RIPWIRE_PROFILE the macro is nothing and this is a switch that calls `work` — same work, same order, same answer.
enum class ExtractFamily : std::uint8_t { CFamily, Python, JsTs, JvmDotNet, GoRustSwiftDart, Scripting, Bash, DocsData, Count };
enum class ExtractPhase : std::uint8_t { Parse, SideFacts, TagsFacts, Count };

// One row per Lang, in enumerator order (model.h): the size assert below fails when a language is appended without a row.
inline constexpr ExtractFamily kExtractFamilyByLang[] = {
    ExtractFamily::CFamily,          // Cpp
    ExtractFamily::Python,           // Python
    ExtractFamily::JsTs,             // TypeScript
    ExtractFamily::GoRustSwiftDart,  // Go
    ExtractFamily::GoRustSwiftDart,  // Rust
    ExtractFamily::GoRustSwiftDart,  // Swift
    ExtractFamily::CFamily,          // ObjC
    ExtractFamily::DocsData,         // Markdown
    ExtractFamily::JsTs,             // JavaScript
    ExtractFamily::Bash,             // Bash
    ExtractFamily::JvmDotNet,        // Java
    ExtractFamily::Scripting,        // Ruby
    ExtractFamily::DocsData,         // Unknown
    ExtractFamily::DocsData,         // Json
    ExtractFamily::JvmDotNet,        // CSharp
    ExtractFamily::CFamily,          // C
    ExtractFamily::DocsData,         // Toml
    ExtractFamily::DocsData,         // Yaml
    ExtractFamily::Scripting,        // Php
    ExtractFamily::Scripting,        // Lua
    ExtractFamily::Scripting,        // Elixir
    ExtractFamily::GoRustSwiftDart,  // Dart
    ExtractFamily::JvmDotNet,        // Kotlin
    ExtractFamily::Scripting,        // GDScript
    ExtractFamily::Scripting,        // Clojure
    ExtractFamily::DocsData,         // Proto
    ExtractFamily::JvmDotNet,        // Smali — Dalvik bytecode, the same family as Java and Kotlin
    ExtractFamily::GoRustSwiftDart,  // Zig
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    ExtractFamily::CFamily,          // SystemVerilog (optional grammar) — C-like syntax, in the C-family bucket
#endif
};
static_assert( std::size( kExtractFamilyByLang ) == kLangCount, "one profile family row per Lang, in enumerator order" );
static_assert( kExtractFamilyByLang[ std::size_t( Lang::Kotlin ) ] == ExtractFamily::JvmDotNet && kExtractFamilyByLang[ std::size_t( Lang::C ) ] == ExtractFamily::CFamily,
               "the table follows Lang's enumerator order" );

constexpr ExtractFamily extractFamilyOf( Lang lang ) noexcept
{
    const std::size_t langIdx = static_cast<std::size_t>( lang );
    return langIdx < kLangCount ? kExtractFamilyByLang[ langIdx ] : ExtractFamily::DocsData;
}

inline constexpr const char* kExtractScopeNames[ std::size_t( ExtractPhase::Count ) ][ std::size_t( ExtractFamily::Count ) ] = {
    { "ingest/extract[c-family]: parse one file", "ingest/extract[python]: parse one file", "ingest/extract[js-ts]: parse one file",
      "ingest/extract[jvm-dotnet]: parse one file", "ingest/extract[go-rust-swift-dart]: parse one file", "ingest/extract[scripting]: parse one file",
      "ingest/extract[bash]: parse one file", "ingest/extract[docs-data]: parse one file" },
    { "ingest/extract[c-family]: side captures (relations, binds, includes, values)", "ingest/extract[python]: side captures (relations, binds, includes, values)",
      "ingest/extract[js-ts]: side captures (relations, binds, includes, values)", "ingest/extract[jvm-dotnet]: side captures (relations, binds, includes, values)",
      "ingest/extract[go-rust-swift-dart]: side captures (relations, binds, includes, values)", "ingest/extract[scripting]: side captures (relations, binds, includes, values)",
      "ingest/extract[bash]: side captures (relations, binds, includes, values)", "ingest/extract[docs-data]: side captures (relations, binds, includes, values)" },
    { "ingest/extract[c-family]: tags captures (defs, refs, metrics)", "ingest/extract[python]: tags captures (defs, refs, metrics)",
      "ingest/extract[js-ts]: tags captures (defs, refs, metrics)", "ingest/extract[jvm-dotnet]: tags captures (defs, refs, metrics)",
      "ingest/extract[go-rust-swift-dart]: tags captures (defs, refs, metrics)", "ingest/extract[scripting]: tags captures (defs, refs, metrics)",
      "ingest/extract[bash]: tags captures (defs, refs, metrics)", "ingest/extract[docs-data]: tags captures (defs, refs, metrics)" },
};

template<ExtractPhase Phase, ExtractFamily Family, class Work>
decltype( auto ) inExtractScope( Work&& work )
{
    PROFILE_SCOPE_DESCRIBE( kExtractScopeNames[ std::size_t( Phase ) ][ std::size_t( Family ) ] );
    return work();
}

template<ExtractPhase Phase, class Work>
decltype( auto ) underExtractScope( Lang lang, Work&& work )
{
    switch( extractFamilyOf( lang ) )
    {
        case ExtractFamily::CFamily:         return inExtractScope<Phase, ExtractFamily::CFamily>( work );
        case ExtractFamily::Python:          return inExtractScope<Phase, ExtractFamily::Python>( work );
        case ExtractFamily::JsTs:            return inExtractScope<Phase, ExtractFamily::JsTs>( work );
        case ExtractFamily::JvmDotNet:       return inExtractScope<Phase, ExtractFamily::JvmDotNet>( work );
        case ExtractFamily::GoRustSwiftDart: return inExtractScope<Phase, ExtractFamily::GoRustSwiftDart>( work );
        case ExtractFamily::Scripting:       return inExtractScope<Phase, ExtractFamily::Scripting>( work );
        case ExtractFamily::Bash:            return inExtractScope<Phase, ExtractFamily::Bash>( work );
        case ExtractFamily::DocsData:        break;
        case ExtractFamily::Count:           break;
    }
    return inExtractScope<Phase, ExtractFamily::DocsData>( work );
}

TSTree* parseTree( TSParser* parser, std::string_view src )
{
    TSTree* tree = nullptr;
    {
        PROFILE_SCOPE_DESCRIBE( "ingest/extractFile: tree-sitter parse" );
        tree = ts_parser_parse_string( parser, nullptr, src.data(), static_cast<uint32_t>( src.size() ) );
    }
    return tree;
}

struct TreeGuard
{
    TSTree* tree = nullptr;

    explicit TreeGuard( TSTree* treeIn = nullptr ) noexcept : tree( treeIn ) {}
    TreeGuard( const TreeGuard& ) = delete;
    TreeGuard& operator=( const TreeGuard& ) = delete;
    TreeGuard( TreeGuard&& other ) noexcept : tree( other.tree ) { other.tree = nullptr; }
    TreeGuard& operator=( TreeGuard&& other ) noexcept
    {
        if( this != &other )
        {
            if( tree != nullptr )
            {
                ts_tree_delete( tree );
            }
            tree = other.tree;
            other.tree = nullptr;
        }
        return *this;
    }
    ~TreeGuard()
    {
        if( tree != nullptr )
        {
            ts_tree_delete( tree );
        }
    }
    TSTree* get() const noexcept { return tree; }
    TSTree* release() noexcept
    {
        TSTree* out = tree;
        tree = nullptr;
        return out;
    }
};

// ── .astro frontmatter: the ONE included range this build sets ────────────────────────────────────
// An `.astro` file is `---`-fenced frontmatter (TypeScript) followed by a template the TypeScript
// grammar cannot read. Parsing one WHOLESALE was MEASURED before this code existed (issue #67 STEP 0,
// 1902 real .astro files over withastro/{docs,astro,starlight}, astrowind, astro-paper and two private
// sites): 1878 of 1902 files came back degraded, median ERROR-byte ratio 0.33-1.00 per corpus (the count
// docs/ARCHITECTURE.md#astro-extraction publishes). `.metal` ships at
// 0.0081 and the C grammar was REJECTED for CUDA at 0.123, so wholesale is 27x-120x worse than the
// option this project already turned down. The parse is therefore restricted to the frontmatter and the
// template is a DISCLOSED blind spot (README, docs/ARCHITECTURE.md#astro-extraction) rather than a
// poisoned tree.
//
// THE FENCES ARE FOUND BY BYTES, never by a parse. tree-sitter-astro lexes this whole block as ONE
// opaque external token (`frontmatter_js_block`, grammar.js:81) and ships no tags.scm — only
// highlights/injections — so vendoring it would buy exactly this scan and no definitions at all.
//
// WHY THE POINT IS SET AND NOT ONLY THE BYTES. tree-sitter's lexer takes its row/column straight from
// TSRange::start_point (lib/src/lexer.c), and ripwire never converts bytes->lines on the ingest path
// (`d.line = nameRow + 1` below). A range carrying {0,0} still yields correct BYTE spans, so --expand
// would look right while every p="file:line" lied by the fence offset. test/astrocheck.sh pins a
// frontmatter symbol's LINE for exactly that reason.
/// True when src[from, to) holds only what may trail a `---` fence on its own line.
/// npos (nothing but blanks to the end of the file) is >= `to`, which is the answer this wants.
inline bool astroFenceTailIsBlank( std::string_view src, std::size_t from, std::size_t to ) noexcept
{
    return src.find_first_not_of( " \t\r", from ) >= to;
}

/// True when the line src[lineStart, lineEnd) is a `---` fence and nothing else.
inline bool astroIsFenceLine( std::string_view src, std::size_t lineStart, std::size_t lineEnd ) noexcept
{
    return lineEnd - lineStart >= 3 && src.compare( lineStart, 3, "---" ) == 0
        && astroFenceTailIsBlank( src, lineStart + 3, lineEnd );
}

/// Advance `pos` past blank lines before the opening fence; returns how many rows were skipped.
/// Astro's compiler accepts them (@astrojs/compiler 4.0.0), and each one moves the frontmatter down a row,
/// which is what TSRange::start_point must carry.
inline std::uint32_t astroSkipBlankLines( std::string_view src, std::size_t& pos ) noexcept
{
    std::uint32_t rows = 0;
    for( std::size_t nl = src.find( '\n', pos ); nl != std::string_view::npos && astroFenceTailIsBlank( src, pos, nl ); nl = src.find( '\n', pos ) )
    {
        pos = nl + 1;
        ++rows;
    }
    return rows;
}

// A template-only .astro and a MALFORMED one are different answers and must not share one `false`.
// `None` is ordinary Astro and says nothing; `Unterminated` is a file whose frontmatter we can see the
// start of and cannot extract, which is a silent zero unless it is disclosed (guardrail: honesty in output).
enum class AstroFrontmatter : std::uint8_t { Ok, None, Unterminated };

/// Byte range of an .astro file's frontmatter, with absolute points.
inline AstroFrontmatter astroFrontmatterRange( std::string_view src, TSRange& out ) noexcept
{
    std::size_t pos = 0;
    if( src.size() >= 3 && src.compare( 0, 3, "\xEF\xBB\xBF" ) == 0 )   // UTF-8 BOM, then the fence
    {
        pos = 3;
    }
    const std::uint32_t fenceRow = astroSkipBlankLines( src, pos );
    const std::size_t   openEnd  = src.find( '\n', pos );
    // After any blank lines, the opening fence must be the first thing in the file; anything else is a template-only
    // component, which is legal and simply carries no TypeScript.
    if( openEnd == std::string_view::npos || !astroIsFenceLine( src, pos, openEnd ) )
    {
        return AstroFrontmatter::None;
    }

    const std::size_t   contentStart = openEnd + 1;
    const std::uint32_t contentRow   = fenceRow + 1;   // the opening fence owns fenceRow
    std::uint32_t       row          = contentRow;
    for( std::size_t lineStart = contentStart; lineStart <= src.size(); )
    {
        const std::size_t nl      = src.find( '\n', lineStart );
        const std::size_t lineEnd = ( nl == std::string_view::npos ) ? src.size() : nl;
        if( astroIsFenceLine( src, lineStart, lineEnd ) )
        {
            if( lineStart <= contentStart )
            {
                return AstroFrontmatter::None;   // empty frontmatter — a zero-length range is nothing to parse
            }
            out.start_byte  = static_cast<std::uint32_t>( contentStart );
            out.end_byte    = static_cast<std::uint32_t>( lineStart );
            out.start_point = TSPoint{ contentRow, 0u };
            out.end_point   = TSPoint{ row, 0u };
            return AstroFrontmatter::Ok;
        }
        if( nl == std::string_view::npos )
        {
            break;
        }
        lineStart = nl + 1;
        ++row;
    }
    return AstroFrontmatter::Unterminated;   // refused, never guessed — and disclosed by the caller
}

// ts_parser_set_included_ranges is LEXER state. It survives ts_parser_parse_string, `ts_parser_reset`
// does NOT clear it, and a TSParser is worker-local and REUSED for every file that worker draws. A
// missed reset therefore truncates some LATER file, in another language, nondeterministically by
// work-stealing order — so the reset is not left to the happy path or to an early `continue`.
struct IncludedRangeGuard
{
    TSParser* parser = nullptr;

    IncludedRangeGuard() noexcept = default;
    IncludedRangeGuard( const IncludedRangeGuard& )            = delete;
    IncludedRangeGuard& operator=( const IncludedRangeGuard& ) = delete;

    /// Restrict `parserIn` to `range`; the restriction is lifted when this guard dies.
    void set( TSParser* parserIn, const TSRange& range ) noexcept
    {
        parser = parserIn;
        ts_parser_set_included_ranges( parser, &range, 1 );
    }
    ~IncludedRangeGuard()
    {
        if( parser != nullptr )
        {
            ts_parser_set_included_ranges( parser, nullptr, 0 );
        }
    }
};

/// Restrict `parser` to this file's frontmatter when it is an .astro. `Ok` = parse; anything else = skip,
/// and the caller must DISCLOSE an `Unterminated` rather than drop it quietly.
inline AstroFrontmatter restrictAstroToFrontmatter( TSParser* parser, const LangEntry& le, std::string_view src, IncludedRangeGuard& guard ) noexcept
{
    if( le.ext != kAstroExt )
    {
        return AstroFrontmatter::Ok;
    }
    TSRange range{};
    const AstroFrontmatter status = astroFrontmatterRange( src, range );
    if( status == AstroFrontmatter::Ok )
    {
        guard.set( parser, range );
    }
    return status;
}

// ── THE MEMBER-MACRO RE-PARSE (src/macroreparse.h; gate test/macroreparsecheck.sh) ──────────────────────────────────
// Per-worker scratch, reused across files: the scanner's scope stack, the spans the CURRENT file's adopted re-parse
// blanked (cleared for every file; non-empty only after an adoption), the blanked copy of the bytes, and whether this
// ingest records value uses (the rich family) — which decides whether a blanked invocation stays a --uses site.
struct MemberMacroReparse
{
    macroreparse::ScanScratch            scan;
    std::vector<macroreparse::BlankSpan> spans;
    std::vector<macroreparse::BlankSpan> headSpans;   // class-head macros found (src/classheadmacro.h); blanked in every re-parse
    std::string                          blanked;
    metalmask::MetalMask                 metal;            // the Metal layer (src/metalmask.h): the CURRENT file's qualifier mask, empty unless adopted
    bool                                 isHeadBlankAdopted = false;   // the adopted tree was parsed with headSpans blanked
    bool                                 captureValueUses   = false;
};

// THE CLASS-HEAD MACRO BLANK (src/classheadmacro.h; gate test/exportmacrocheck.sh). Runs on EVERY C-family file, clean or
// not — the `class LIB_API Name {` misreading is usually error-free. Blank the head macros, re-parse, and swap `tree` for
// the copy's parse unless it holds MORE error bytes than the first (work.isHeadBlankAdopted). The member-macro pass below
// blanks its invocations on top of the same head macros, adopted or not: a class body the head blank opens can expose a
// member-macro derailment that only the two blanks together repair. Not counted in FileHealth::macroBlanked: that gauge
// discloses a REPAIRED derailment, and this is the reading the preprocessor gives.
inline FileHealth adoptClassHeadMacroReparse( TSParser* parser, std::string_view bytes, TreeGuard& tree, MemberMacroReparse& work, const FileHealth& first )
{
    macroreparse::findClassHeadMacros( bytes, work.headSpans );
    if( work.headSpans.empty() )
    {
        return first;
    }
    PROFILE_SCOPE_DESCRIBE( "ingest/extractFile: class-head macro re-parse" );
    macroreparse::blankInvocations( bytes, work.headSpans, work.blanked );
    TreeGuard second( parseTree( parser, work.blanked ) );
    if( second.get() == nullptr )
    {
        return first;
    }
    const FileHealth reparsed = measureFileHealth( ts_tree_root_node( second.get() ), bytes );
    if( reparsed.errBytes > first.errBytes )
    {
        return first;
    }
    work.isHeadBlankAdopted = true;
    tree                    = std::move( second );
    return reparsed;
}

// The Metal layer (src/metalmask.h): MSL rides the C++ grammar, so the spans it has no keyword for are masked in the
// re-parse copy. `work.metal.spans` = this file's, empty unless it is a Metal source: a .metal file always, a .h only on
// evidence in its own bytes. Which language row carries Metal is a LangFacts column (metalMask: C++), not a Lang:: test here;
// a .h the Objective-C sniff re-routed is not on that row and is never one.
inline void findMetalLayerSpans( const LangEntry& le, std::string_view bytes, MemberMacroReparse& work )
{
    work.metal.spans.clear();
    if( !langFacts( le.lang ).metalMask || !metalmask::hasMetalExtension( le.ext ) )
    {
        return;
    }
    metalmask::findMetalMask( bytes, work.metal );
    if( !metalmask::isMetalSource( le.ext, bytes, work.metal ) )
    {
        work.metal.spans.clear();
    }
}

// THE METAL REGION RULE (review e1 G1). The adoption rule below compares error bytes over the WHOLE file, so a copy can be
// kept in which one Metal span made its own region worse: `ACC_TYPE const scale = helper(2.0f);` masked to
// `inline const scale = …` is an ERROR the first parse never had, and the call inside it is lost while the file improves.
// A Metal span may therefore never open a NEW error region — an ERROR/MISSING range of the masked parse that no error range
// of the first parse covers. The Metal spans on the lines of such a region are dropped and the copy re-parsed (at most
// kMetalRegionPasses times); spans still beside a new region after that are all dropped. Files with no Metal span parse
// exactly once, as before.
struct ErrorRange
{
    std::uint32_t startByte = 0;
    std::uint32_t endByte   = 0;   // == startByte for a MISSING node
};
inline constexpr int kMetalRegionPasses = 2;

// The top-most ERROR and MISSING ranges of a parse (measureFileHealth's walk, keeping the ranges instead of a sum).
inline std::vector<ErrorRange> topErrorRanges( TSNode root )
{
    std::vector<ErrorRange> out;
    if( !ts_node_has_error( root ) )
    {
        return out;
    }
    std::vector<TSNode> stack{ root };
    ChildCursor         cursor( root );
    while( !stack.empty() )
    {
        const TSNode n = stack.back();
        stack.pop_back();
        if( ts_node_is_error( n ) || ts_node_is_missing( n ) )
        {
            out.push_back( { ts_node_start_byte( n ), ts_node_end_byte( n ) } );
            continue;
        }
        forEachChild( n, cursor.cur, [ &stack ]( TSNode c )
        {
            if( ts_node_has_error( c ) || ts_node_is_missing( c ) )
            {
                stack.push_back( c );
            }
            return true;
        } );
    }
    return out;
}

inline bool isCoveredByFirstErrors( const ErrorRange& r, std::span<const ErrorRange> firstErrors ) noexcept
{
    return std::ranges::any_of( firstErrors, [ & ]( const ErrorRange& f ) { return f.startByte <= r.startByte && r.endByte <= f.endByte; } );
}

// Drop the Metal spans that start on a line of a NEW error region of `masked`; returns how many were dropped.
inline std::size_t dropMetalSpansBesideNewErrors( std::string_view bytes, std::span<const ErrorRange> firstErrors, TSNode masked,
                                                  std::vector<metalmask::MaskSpan>& spans )
{
    const std::size_t before = spans.size();
    for( const ErrorRange& r : topErrorRanges( masked ) )
    {
        if( isCoveredByFirstErrors( r, firstErrors ) )
        {
            continue;
        }
        const std::size_t   lineBreakBefore = r.startByte == 0 ? std::string_view::npos : bytes.rfind( '\n', r.startByte - 1 );
        const std::uint32_t lineStart       = lineBreakBefore == std::string_view::npos ? 0u : std::uint32_t( lineBreakBefore + 1 );
        const std::size_t   lineBreakAfter  = bytes.find( '\n', r.endByte );
        const std::uint32_t lineEnd         = lineBreakAfter == std::string_view::npos ? std::uint32_t( bytes.size() ) : std::uint32_t( lineBreakAfter );
        std::erase_if( spans, [ & ]( const metalmask::MaskSpan& span ) { return span.startByte >= lineStart && span.startByte <= lineEnd; } );
    }
    return before - spans.size();
}

// The re-parse under the Metal region rule: the class-head macros, the member-macro spans and the Metal spans masked in one
// same-length copy and parsed. A Metal span beside an error region the first parse did not have is dropped and the copy
// re-parsed, at most kMetalRegionPasses times, then every Metal span goes. Null when no span is left to re-parse with.
inline TreeGuard parseMaskedKeepingMetalRegions( TSParser* parser, std::string_view bytes, TSNode firstRoot, MemberMacroReparse& work )
{
    std::vector<ErrorRange> firstErrors;   // the first parse's error regions, read once a Metal span is in play
    for( int pass = 0;; ++pass )
    {
        macroreparse::blankInvocations( bytes, work.headSpans, work.blanked );   // the class-head macros (none outside C-family)
        macroreparse::blankSpansInPlace( work.blanked, work.spans );
        metalmask::applyMask( work.metal.spans, work.blanked );   // the Metal layer's spans, in the same copy
        TreeGuard second( parseTree( parser, work.blanked ) );
        if( second.get() == nullptr || work.metal.spans.empty() )
        {
            return second;
        }
        if( pass == 0 )
        {
            firstErrors = topErrorRanges( firstRoot );
        }
        if( dropMetalSpansBesideNewErrors( bytes, firstErrors, ts_tree_root_node( second.get() ), work.metal.spans ) == 0 )
        {
            return second;   // no new error region beside a Metal span
        }
        if( pass + 1 >= kMetalRegionPasses )
        {
            work.metal.spans.clear();   // still beside a new region: no Metal span at all
        }
        if( work.spans.empty() && work.metal.spans.empty() )
        {
            return TreeGuard( nullptr );
        }
    }
}

// §L1 health of the parse this file's symbols will come from. For a C-family file whose FIRST parse holds error bytes,
// try the re-parse with its semicolon-less member macro invocations blanked (for a Rust file: its precise-capturing
// `use<..>` bounds, src/rustusebounds.h, counted in useBoundsBlanked instead), and swap `tree` for it only when
// macroreparse::adoptsReparse says it holds strictly fewer error bytes. The returned health then describes the ADOPTED
// tree (errNodes/errBytes measured on it, wsBytes on the original bytes) and carries macroBlanked; otherwise it is the
// first parse's, byte for byte what measureFileHealth always returned. A clean first parse pays one comparison, and a
// C-family one also the class-head scan (one linear lex, adoptClassHeadMacroReparse) and, only when it names a head, a parse.
inline FileHealth measureHealthAdoptingMemberMacroReparse( TSParser* parser, const LangEntry& le, std::string_view bytes, TreeGuard& tree, MemberMacroReparse& work )
{
    const Lang lang  = le.lang;
    FileHealth first = measureFileHealth( ts_tree_root_node( tree.get() ), bytes );
    work.spans.clear();
    work.headSpans.clear();
    work.metal.spans.clear();
    work.isHeadBlankAdopted = false;
    const bool isRust = rustusebounds::isUseBoundsReparseLang( lang );   // the Rust layer (src/rustusebounds.h): use<..> bounds
    if( !isRust && langFacts( lang ).macroReparse )
    {
        first = adoptClassHeadMacroReparse( parser, bytes, tree, work, first );   // the "first" parse from here on
    }
    if( first.errBytes == 0 || ( !isRust && !langFacts( lang ).macroReparse ) )
    {
        return first;
    }
    if( isRust )
    {
        rustusebounds::findPreciseCaptureBounds( bytes, work.spans );
    }
    else
    {
        macroreparse::findMemberMacroInvocations( bytes, work.spans, work.scan );
    }
    findMetalLayerSpans( le, bytes, work );   // masked in the same copy the member-macro layer blanks
    if( work.spans.empty() && work.metal.spans.empty() )
    {
        return first;
    }
    PROFILE_SCOPE_DESCRIBE( "ingest/extractFile: blank-and-re-parse" );
    TreeGuard  second = parseMaskedKeepingMetalRegions( parser, bytes, ts_tree_root_node( tree.get() ), work );
    FileHealth reparsed = second.get() != nullptr ? measureFileHealth( ts_tree_root_node( second.get() ), bytes ) : first;
    if( second.get() == nullptr || !macroreparse::adoptsReparse( first.errBytes, reparsed.errBytes ) )
    {
        work.spans.clear();
        work.metal.spans.clear();
        return first;
    }
    ( isRust ? reparsed.useBoundsBlanked : reparsed.macroBlanked ) = std::uint32_t( work.spans.size() + work.metal.spans.size() );
    work.isHeadBlankAdopted = !work.headSpans.empty();
    tree                    = std::move( second );
    return reparsed;
}

// The Metal layer for a pass that parses on its own (the AST-query worker behind --match and --lint): the ERROR nodes it
// reports for a Metal source must be the ones the index kept, so it adopts the same re-parse the ingest does. Only a
// file the Metal layer names; every other file keeps the tree the pass built, as it always did.
inline bool isMetalReparseCandidate( const LangEntry& le, std::string_view bytes, const TSTree* tree, MemberMacroReparse& work )
{
    if( !ts_node_has_error( ts_tree_root_node( tree ) ) )
    {
        return false;
    }
    findMetalLayerSpans( le, bytes, work );
    return !work.metal.spans.empty();
}

inline void adoptMetalMaskReparse( TSParser* parser, const LangEntry& le, std::string_view bytes, TSTree*& tree, MemberMacroReparse& work )
{
    if( !isMetalReparseCandidate( le, bytes, tree, work ) )
    {
        return;
    }
    TreeGuard guard( tree );
    (void)measureHealthAdoptingMemberMacroReparse( parser, le, bytes, guard, work );
    tree = guard.release();
}

// A blanked invocation stays a use of the macro NAME: role=Type, the role the unrepaired parse gave it (it read
// `NAME(X)` as a declaration whose type is NAME), so --uses=NAME lists the same sites whether or not the re-parse was
// adopted. Only where that parse recorded uses at all — the rich family, C++/ObjC, captureSideFacts' own arming. Type
// never enters the call graph, so PageRank and the default map are untouched by these rows. Identifiers inside the
// parentheses are NOT re-recorded (disclosed in the skipped verb's legend).
inline void appendBlankedMacroUses( const MemberMacroReparse& work, Lang lang, std::uint32_t fileId, std::string_view bytes, std::vector<RawRef>& refs,
                                    const std::vector<PreprocDeadRange>& ppDead )
{
    if( !work.captureValueUses || ( lang != Lang::Cpp && lang != Lang::ObjC ) )
    {
        return;
    }
    const std::size_t firstRefOfFile = refs.size();   // #72 follow-up: dropPreprocDead's window
    const auto        appendUse      = [ & ]( const macroreparse::BlankSpan& span )
    {
        RawRef use;
        use.fileId    = fileId;
        use.startByte = span.startByte;
        use.line      = span.line;
        use.lang      = lang;
        use.role      = RefRole::Type;
        use.valueUse  = true;   // ONE-PARSE: a rich-family row (dropRichOnlyFacts)
        use.name      = std::string( bytes.substr( span.startByte, span.nameEndByte - span.startByte ) );
        refs.push_back( std::move( use ) );
    };
    if( work.isHeadBlankAdopted )
    {
        std::ranges::for_each( work.headSpans, appendUse );   // a class-head macro is a use of its name too (classheadmacro.h)
    }
    std::ranges::for_each( work.spans, appendUse );
    dropPreprocDead( refs, firstRefOfFile, ppDead, refSiteByte );   // #72 follow-up: a macro invoked inside `#if 0` is not invoked
}

// ── ONE pre-order stream for every whole-AST side-capture pass ────────────────────────────────────────
// FFI, routes, Rust impls, bindings and value-uses each used to run their OWN iterative pre-order walk of
// the same tree, back to back. Measured with a per-pass node-pop probe on a 1659-file ObjC++/C++ corpus:
// 95.0% of files ran captureFfi AND captureBindings, 93.4% ran three passes, and every node was streamed
// 2.01x on a default run / 3.01x with --uses armed. That re-streaming — not the per-node matching, which
// is a strcmp or two — is why the `side captures` profile scope showed ~2x tree-sitter's L1D MPKI and ~2x
// its LLC misses on half the instructions. The passes now share one stream; the per-node work is unchanged.
//
// ENTRY RULES. This is the union of what the fused passes need, and it is exactly "every node", because
// FFI / bindings / value-uses each already descended unconditionally. captureIncludes is deliberately NOT
// fused: it enters only ALLOWLISTED import containers (isImportContainer) and cost 59 node pops per file
// against ~7,800 for a full walk — 0.4% of all pops. Folding it in would either make it visit ~130x more
// nodes or force a per-frame "still inside an allowlisted chain" bit, and its restricted entry set is what
// DEFINES which directives it captures. It keeps its own walk.
//
// DEPTH. Each pass's own pathological-AST cap survives as a per-visitor `maxDepth`: past its cap a visitor
// simply stops being called while the others keep descending — which is what that pass's own `continue`
// did (it skipped the node AND its subtree, and depth only grows). The stream descends while ANY armed
// visitor still wants nodes, so the heap stack's high-water mark is max(caps) — 512 with --uses armed,
// exactly what captureUses' own walk already reached, and 256 otherwise. No frame got fatter either: the
// fused frame is one TSNode + one depth, the same shape (and the same 40 bytes) as each pass's old frame.
//
// EMISSION ORDER. Every fused pass appends to its OWN output vector, so within a vector the order is that
// pass's own node order — byte-identical to running the passes back to back. Value-uses is the one visitor
// that writes `refs` during the walk (type aliases collect apart and join after it; Rust's `impl … for`
// inherit references left the stream for queries/rust/tags.scm in slice 4d, #489). Visitors are still
// invoked in the ORIGINAL pass order at each node, so the reading order matches the old call order.
// depth is 32-bit, not the 16-bit each pass used to carry: same 40 bytes after padding either way, and a
// tree deeper than 65535 can no longer WRAP the counter back under a cap and re-enable a visitor that
// should have stopped. Unreachable on a <= 1 MB file, but the old shape was the fragile one.
struct SideFrame
{
    TSNode        node;
    std::uint32_t depth;
};
static_assert( sizeof( SideFrame ) == sizeof( TSNode ) + 8, "the fused frame must not outgrow one node + a depth" );

constexpr std::uint32_t kSideDepthStd  = 256;   // FFI / routes / bindings / type aliases — their own guard
constexpr std::uint32_t kSideDepthUses = 512;   // value-uses — twice the others, as it always was

// The armed set for one file. A pass whose context pointer is null is not armed and costs one predictable
// branch per node; that is what keeps a file-level gate from turning into an always-on walk.
struct SideArms
{
    FfiCtx*      ffi   = nullptr;
    RouteCtx*    route = nullptr;
    BindCtx*     bind  = nullptr;
    UseCtx*      uses  = nullptr;
    TypeAliasCtx* alias = nullptr;   // C/C++/ObjC typedef / using → target class (writes its own vector, not refs)
};

void streamSideCaptures( TSNode root, const SideArms& arms )
{
    std::uint32_t deepest = 0;
    if( arms.ffi   != nullptr ) { deepest = std::max( deepest, kSideDepthStd ); }
    if( arms.route != nullptr ) { deepest = std::max( deepest, kSideDepthStd ); }
    if( arms.bind  != nullptr ) { deepest = std::max( deepest, kSideDepthStd ); }
    if( arms.uses  != nullptr ) { deepest = std::max( deepest, kSideDepthUses ); }
    if( arms.alias != nullptr ) { deepest = std::max( deepest, kSideDepthStd ); }
    if( deepest == 0 )
    {
        return;   // nothing armed — do not touch the tree at all
    }

    // Iterative, never recursive: worker threads get 512 KB stacks on macOS and a deep AST overflows the
    // call stack well inside any depth guard. Children are pushed in REVERSE so pops preserve left-to-right
    // source order — the determinism contract is byte-identity, and an order that depended on the walk
    // shape would break it.
    std::vector<SideFrame> stack;
    stack.reserve( 64 );
    stack.push_back( { root, 0 } );
    ChildCursor         cursor( root );
    std::vector<TSNode> kids;
    kids.reserve( 64 );

    while( !stack.empty() )
    {
        const SideFrame frame = stack.back();
        stack.pop_back();
        FUSEPROBE_POP();
        if( frame.depth > deepest )
        {
            continue;   // past every armed visitor's cap — this subtree is nobody's business
        }
        const TSNode n = frame.node;
        const char*  t = ts_node_type( n );

        // original pass order: FFI, routes, bindings, value-uses; type aliases (2026-09-17) last.
        if( arms.ffi   != nullptr && frame.depth <= kSideDepthStd )  { ffiVisitNode   ( *arms.ffi,   n, t ); }
        if( arms.route != nullptr && frame.depth <= kSideDepthStd )  { routesVisitNode( *arms.route, n, t ); }
        if( arms.bind  != nullptr && frame.depth <= kSideDepthStd )  { bindsVisitNode ( *arms.bind,  n, t ); }
        if( arms.uses  != nullptr && frame.depth <= kSideDepthUses ) { usesVisitNode  ( *arms.uses,  n, t ); }
        if( arms.alias != nullptr && frame.depth <= kSideDepthStd )  { captureTypeAlias( *arms.alias, n, t ); }

        collectChildren( n, cursor.cur, kids );
        for( std::size_t i = kids.size(); i > 0; --i )
        {
            stack.push_back( { kids[i - 1], frame.depth + 1 } );
        }
    }
}

// The languages the binds pass (ingest_binds.h bindsVisitNode) visits: the Rule-2 / L3 / shadow families, and the languages
// that join for the receiver-evidence records alone (FE-B; train 29 call-result typing adds Rust).
inline constexpr std::array<Lang, 12> kBindPassLangs = {
    Lang::Cpp, Lang::ObjC, Lang::C, Lang::Python, Lang::TypeScript, Lang::JavaScript, Lang::Java,
    Lang::Go, Lang::CSharp, Lang::Kotlin, Lang::Swift, Lang::Rust,
};
inline bool bindPassLang( Lang l ) noexcept { return extent::inSet( kBindPassLangs, l ); }   // the shared membership test

void captureSideFacts( const LangEntry& le, std::uint32_t fileId, std::string_view src, TSNode root,
                       std::vector<RawRef>& refs, std::vector<Include>& incs, std::vector<RawBind>& binds,
                       std::vector<BindingAlias>& ffis, std::vector<RouteDef>& routeDefs,
                       std::vector<RawRouteUse>& routeUses, std::vector<ConstOpen>& constOpens, bool captureValueUses,
                       const std::vector<PreprocDeadRange>& ppDead, ExtractShortfall& shortfall )
{
    AncestorCacheScope ancestors( root, parentCacheOn() );   // parent-carry: the side walk's visitors climb through one cached root-descent path (infra/tsparent.h)
    const std::size_t firstRefOfFile  = refs.size();
    const std::size_t firstIncOfFile  = incs.size();
    const std::size_t firstBindOfFile = binds.size();
    {
        PROFILE_SCOPE_DESCRIBE( "ingest/extractFile: side captures" );

#ifdef RIPWIRE_FUSE_PROBE
        std::uint64_t probeBefore[ fuseprobe::kPassCount ];
        for( int p = 0; p < fuseprobe::kPassCount; ++p )
        {
            probeBefore[ p ] = fuseprobe::tlNodes[ p ];
        }
#endif

        // Elixir directives share the lexical tags context below (ElixirContext), and as of #358 so do the
        // C-family, C#, Go, Python and TypeScript/JavaScript ones: their `@import.path` captures are normalised and emitted
        // by captureTagsFacts, and captureIncludes no longer reads a preproc_include / preproc_call /
        // import_statement / export_statement / require() call at all. The walk is pure cost for those
        // languages — it descends only allowlisted containers, and the tags query already reaches the same
        // nodes unanchored (importsFromCapture names the dialects; ingest_importcap.h keeps the reach rule).
        if( le.lang != Lang::Elixir && !importsFromCapture( dependencyDialect( le.lang ) ) )
        {
            captureIncludes( root, le.lang, fileId, src, incs, refs, binds, constOpens, shortfall );
        }
        captureJsImportFacts( root, le.lang, fileId, src, binds );
        captureJsRebindFacts( root, le.lang, fileId, src, binds );   // FC3: written bindings → JsRebind (graph.h: the call is undecided)
        captureGoImportFacts( root, le.lang, fileId, src, binds );   // FE-A: Go import specs → ModuleAlias (graph.h FalseEdgeRules)
        capturePhpNamespaces( root, le.lang, fileId, src, binds );   // #552: PHP `namespace` bodies → Namespace (graph.h renamedReceiverPin)

        // A4-R5: cross-language FFI binding declarations (pybind11 / extern "C" / ctypes handle). Inert on a
        // binding-free file (pybind gated on a file signal; extern-C/ctypes only fire on their exact shapes).
        FfiCtx   ffiCtx   = makeFfiCtx( fileId, le.lang, src, ffis );

        // B6.3: HTTP-route DEF/USE facts (Express/Fastify · FastAPI/Flask · fetch/axios/requests). Server
        // detectors gated on a file-level framework signal; inert on a framework-free / non-JS/Python file.
        RouteCtx routeCtx = makeRouteCtx( fileId, le.lang, src, routeDefs, routeUses );

        // P2-D Rule 2: local var→type bindings (`Foo x;`), for receiver-variable narrowing. C++/ObjC/Python/TS
        // (the languages whose receiver shape `receiverOf` captures as a recvVar) — others have no consumer yet.
        // Java contributes declaration-name vetoes only, for issue #74's ambiguous Identifier::method receiver.
        // L3 adds Lang::C for the fn-pointer/callback var→function capture only: the Rule-2 branches inside
        // gate themselves on Cpp/ObjC/Python/TS, so type narrowing is byte-identical on C files.
        BindCtx bindCtx;
        bindCtx.fileId    = fileId;
        bindCtx.lang      = le.lang;
        bindCtx.src       = src;
        bindCtx.pyGlobals.src = src;   // the Python global/nonlocal memo reads the same file
        bindCtx.binds     = &binds;
        bindCtx.cFamilyFn = ( le.lang == Lang::Cpp || le.lang == Lang::C || le.lang == Lang::ObjC );

        // ABS-3: read/write use-site capture (bare value identifiers + assignment targets). C++/ObjC/Python —
        // the languages whose assignment/update grammar shapes isWriteTarget knows. role=Read/Write refs NEVER
        // enter the call graph (buildGraph skips role != Call), so PageRank and the default map are unchanged.
        UseCtx useCtx { fileId, le.lang, src, &refs };

        // C/C++/ObjC type aliases → their target class, for the resolver's base walk (ingest_relations.h captureTypeAlias).
        TypeAliasCtx aliasCtx { fileId, le.lang, src, {} };

        SideArms arms;
        if( ffiCtx.cish || ffiCtx.py )
        {
            arms.ffi = &ffiCtx;
        }
        if( routeCtx.py || routeCtx.js )
        {
            arms.route = &routeCtx;
        }
        // FE-B: JavaScript and Go (and, review B3, C#, Kotlin and Swift; train 29, Rust) join for the receiver-evidence records
        // alone (captureReceiverEvidence); every other branch of the pass gates its own language, so their record streams gain
        // exactly those kinds.
        if( bindPassLang( le.lang ) )
        {
            arms.bind = &bindCtx;
        }
        if( captureValueUses && ( le.lang == Lang::Cpp || le.lang == Lang::ObjC || le.lang == Lang::Python ) )
        {
            arms.uses = &useCtx;
        }
        if( le.lang == Lang::Cpp || le.lang == Lang::ObjC || le.lang == Lang::C || langFacts( le.lang ).typeDeclarationAliases )
        {
            arms.alias = &aliasCtx;   // SystemVerilog's typedefs too (ingest_relations.h svCaptureTypeAlias)
        }

        streamSideCaptures( root, arms );

        if( arms.bind != nullptr )
        {
            bindsFinalize( bindCtx );   // L3 noise gates + clobber sweep — the tail of the old captureBindings
            if( callResultFamilyOf( le.lang ) == CallResultFamily::Rust )
            {
                dropUnreadRustSpines( binds, firstBindOfFile, bindCtx.rustReceiverRoots );   // std-namesake: a spine no member access reads
                pruneRustTombstones( binds, firstBindOfFile );   // (L) only a typed name's tombstones hide anything
            }
        }
        refs.insert( refs.end(), std::make_move_iterator( aliasCtx.out.begin() ), std::make_move_iterator( aliasCtx.out.end() ) );

#ifdef RIPWIRE_FUSE_PROBE
        {
            int           sawNode = 0;
            std::uint64_t maxPass = 0;
            for( int p = 0; p < fuseprobe::kPassCount; ++p )
            {
                const std::uint64_t d = fuseprobe::tlNodes[ p ] - probeBefore[ p ];
                if( d != 0 )
                {
                    ++sawNode;
                    fuseprobe::gFiles[ p ].fetch_add( 1, std::memory_order_relaxed );
                }
                if( d > maxPass )
                {
                    maxPass = d;
                }
                fuseprobe::gNodes[ p ].fetch_add( d, std::memory_order_relaxed );
            }
            fuseprobe::gNodesMaxPass.fetch_add( maxPass, std::memory_order_relaxed );
            fuseprobe::gHist[ sawNode ].fetch_add( 1, std::memory_order_relaxed );
            fuseprobe::gFilesTotal.fetch_add( 1, std::memory_order_relaxed );
        }
#endif

        // Reference-as-value round: a function NAMED in a value position (an initialiser, an argument, an
        // assignment, a decorator…) and every call THROUGH such a value. Both lean and rich families capture it —
        // --callers/--callees/--impact/--dead-code read it — and neither role enters the call graph (model.h RefRole).
        captureValueRefs( le.lang, fileId, src, root, refs );

        // #72 follow-up: everything the side passes just appended for THIS file, filtered through the one
        // decided-dead rule.
        //   refs  — captureIncludes' import sites plus the value-use / type-mention rows and the type-alias records.
        //   incs  — the FILE dependency the same directive minted. Dropping the use-site while keeping
        //           the dependency would leave the two halves of one `#include` disagreeing about
        //           whether the line exists.
        //   binds — the P2-D Rule 2 var→type bindings, which is the ambiguity half of the same defect
        //           rather than a counting one: a `Bar x;` inside `#if 0` above a live `Foo x;` gave
        //           `x.m()` amb="1" and two prov="split" edges, where deleting the dead block outright
        //           resolves it to one. Gated (arm 12) with that exact pair as the control.
        dropPreprocDead( refs,  firstRefOfFile,  ppDead, refSiteByte );
        dropPreprocDead( incs,  firstIncOfFile,  ppDead, incSiteByte );
        dropPreprocDead( binds, firstBindOfFile, ppDead, bindSiteByte );
    }
}

// member-variable round (card A3): the FIELD post-pass over ONE file's freshly captured defs (defs[first..)).
// Two rules, both applied after the match loop so the loop itself gains no branch:
//   * a field with no owner NAME (an anonymous struct/union member, or a `.c` file — Lang::C computes no
//     scope) has no `Owner.field` address → dropped, disclosed in the member legend (C fields in `.h` headers
//     extract under the C++ grammar and keep their owner);
//   * Python: every `self.x = …` fires the pattern, and ONE symbol per (class, name) survives — the lowest
//     nameByte is the definition, the rest are role="write" use-sites. Decided by a sorted key set so the
//     survivor never depends on the cursor's match order.
// Non-field defs are untouched and keep their relative order (a stable partition, not a sort).
inline void foldFieldDefs( std::vector<RawDef>& defs, std::size_t first, Lang lang )
{
    std::vector<std::string> seenPyField;   // "scope\x1fname" of every Python field kept so far, sorted
    std::size_t write = first;
    for( std::size_t read = first; read < defs.size(); ++read )
    {
        RawDef& d = defs[ read ];
        bool keep = d.kind != SymKind::Field || !d.scope.empty();
        if( keep && d.kind == SymKind::Field && lang == Lang::Python )
        {
            const std::string key = d.scope + '\x1f' + d.name;
            const auto        at  = rw::sortutil::lowerBound( seenPyField.begin(), seenPyField.end(), key );
            keep = at == seenPyField.end() || *at != key;
            if( keep )
            {
                seenPyField.insert( at, key );
            }
        }
        if( keep )
        {
            if( write != read )
            {
                defs[ write ] = std::move( d );
            }
            ++write;
        }
    }
    defs.resize( write );
}

// A C/C++ enum/struct/union/class SPECIFIER node — the tags query's type-definition captures. When one has no body
// (`enum cmd_retval` as a return or parameter type) the def-span climb in captureTagsFacts must not adopt the enclosing
// function_definition for it (comparison table tmux-07/15, test/ccheck.sh): only a function declarator owns that body.
inline bool isCFamilyTypeSpecifier( Lang lang, TSNode node ) noexcept
{
    if( lang != Lang::C && lang != Lang::Cpp )
    {
        return false;
    }
    const char* t = ts_node_type( node );
    return kindIs( t, "enum_specifier" ) || kindIs( t, "struct_specifier" ) || kindIs( t, "union_specifier" ) || kindIs( t, "class_specifier" );
}

// MACRO-P1 (ingest_names.h annotatedDefinitionAfter): `T f( a ) ABSL_LOCKS_EXCLUDED( mu ) { body }` reads as a prototype closed
// by a MISSING ";" and a typeless definition named after the annotation; the annotation is a macro use, and a C-family
// function prototype with no body of its own adopts that definition's body. `body` comes back unchanged otherwise.
inline TSNode annotatedSiblingBody( TSNode body, Lang lang, SymKind kind, TSNode roleNode, std::string_view src ) noexcept
{
    if( !ts_node_is_null( body ) || !langFacts( lang ).preprocessorDefine || !( kind == SymKind::Function || kind == SymKind::Method )
        || !kindIs( ts_node_type( roleNode ), "function_declarator" ) )
    {
        return body;
    }
    const TSNode annotated = annotatedDefinitionAfter( roleNode, src );
    return ts_node_is_null( annotated ) ? body : fieldChild( annotated, NodeField::Body );
}

// MACRO-P1: the kind of the real function an annotation's definition is renamed to (ingest_names.h annotationRenamedName) —
// a method when it is a class member or qualified, as the tags query's own patterns would have captured it.
inline SymKind renamedAnnotationKind( TSNode name ) noexcept
{
    const TSNode qualifier = parentOf( name );
    const bool   member    = kindIs( ts_node_type( name ), "field_identifier" ) || ( !ts_node_is_null( qualifier ) && kindIs( ts_node_type( qualifier ), "qualified_identifier" ) );
    return member ? SymKind::Method : SymKind::Function;
}

// The two postures of one tags pass. Full: every fact the index keeps. DefinitionsOnly (definitionLinesInBlobs, --whereis on
// other refs): the SAME definitions — every step that decides a definition's existence, name, line, kind or scope runs
// unchanged — without the work only references, imports and metrics read: the @reference arm, @import emission,
// complexityOf, the function-scope span, the def arm's IS-A / HAS-A / macro-body reference minting and Ruby's
// reference and bind passes. Measured on 104 C++ header blobs: those were ~60% of this function's samples (cc_walk alone
// ~30%, the reference arm's qualifier / receiver parent walks ~30%).
// DefinitionsAndShape (QD-TANGLE D4): DefinitionsOnly plus each callable's cc_walk facts (ccx, nesting, deep lines, steering locals) —
// the best-since store's reading of a history blob (ingest.h tangleInputsOfBlob).
enum class TagsCapture : std::uint8_t { Full, DefinitionsOnly, DefinitionsAndShape };

// ── captureTagsFacts, as named steps (GE-CAPTURETAGS) ────────────────────────────────────────────────────────────────────────
// One file's facts (TagsFile, read-only) and its output sinks (TagsSinks: a step whose signature takes them emits; one that does
// not is a pure reader). readTagsMatch reads one match's captures ONCE into an immutable TagsMatch; definitionIdentityOf decides a
// definition's name and kind ONCE into an immutable DefIdentity; captureTagsMatch runs the capture-time drop rules in their
// load-bearing order (its own comment lists it); then the definition arm writes each RawDef field in exactly one step, and the
// reference arm qualifies one RawRef. Every fact is decided as the single loop body this replaced decided it: byte-identical output.

// One file's facts, read by every step. Nothing here is written during the pass but pyRaiseMemo, a cache whose every answer is the one
// a recomputation gives.
struct TagsFile
{
    const LangEntry&     le;
    std::uint32_t        fileId;
    std::string_view     src;
    TSNode               root;
    const ElixirContext& elixir;         // Elixir's per-file module/alias/keyword tables (prepared before the match loop)
    std::string_view     fileStem;       // the name of a bare `module.exports = <anonymous fn>` (JS)
    bool                 full;           // TagsCapture::Full: references, imports and the def arm's IS-A / HAS-A / macro-body edges too
    bool                 shape;          // the callables' cc_walk facts (Full or DefinitionsAndShape)
    bool                 fileHasError;   // extent honesty: the recovered-bit walk (parseRecoveredBits) only exists in a file the parser had to recover
    PyRaiseBindMemo&     pyRaiseMemo;    // PY-RAISE-CTOR: the bare-raise binding answers, once per (function, name) and (module, name)
};

// Where the pass writes. A step that takes a TagsSinks& may append to these; no other step can.
struct TagsSinks
{
    std::vector<RawDef>&  defs;
    std::vector<RawRef>&  refs;
    std::vector<RawBind>& binds;
    std::vector<Include>& includes;
    ExtractShortfall&     shortfall;   // a capture the pass could not read whole says so here
};

// What a step decided about the match — the ONE drop protocol of this pass. Every step that can end a match returns a fate, and
// its caller stops at the first one that is not Keep. Drop: the match writes nothing more. Emitted: the step wrote the match's own
// fact, and nothing more follows.
enum class CaptureFate : std::uint8_t { Keep, Drop, Emitted };

// What one tags match captured, read once by readTagsMatch and never written after. A tags pattern yields one
// @definition/@reference node plus a child @name.
struct TagsMatch
{
    SymKind          kind  = SymKind::Other;   // the role capture's kind, as the query spelled it (a definition's final kind: DefIdentity)
    bool             isDef = false;
    bool             isRef = false;
    std::string_view defCap;      // the @definition capture's name — dropGatedCapture keys the constant/cjsexport/protomethod gates on it
    std::string_view refCap;      // the @reference capture's name — "reference.import" routes the using-declaration role (r9 loss bucket 1)
    TSNode           roleNode {};
    DefNameFacts     name {};     // the @name identifier as captured: its node, text, start byte and 0-based row
    bool             keywordHead = false;   // #355: the pattern carried @_keyword, a head its tags.scm predicates accepted — Elixir's
                                            // def heads: queries/elixir/tags.scm is its only pattern, so the capture IS the language gate
    TSNode           implementor {};        // slice 4d (#489): the @implementor capture — the implementing type of a @reference.base
                                            // that is a sibling `impl Trait for Type` (queries/rust/tags.scm, its only emitter); null otherwise

    bool hasRole() const noexcept { return isDef || isRef; }
    bool hasName() const noexcept { return !ts_node_is_null( name.node ); }
};

// The four name facts of `node`, spelled `text`.
inline DefNameFacts nameFactsAt( TSNode node, std::string_view text ) noexcept
{
    return DefNameFacts{ node, text, ts_node_start_byte( node ), ts_node_start_point( node ).row };
}

// A C++ conversion operator's declarator is an `operator_cast` node whose text spans the WHOLE `operator <type>() const` (the
// tags query captures the declarator itself — there is no sub-node spanning just `operator bool`). Its name ends at the end of
// the `type` field, so the symbol name is `operator bool` / `operator MyType`, not the param list. Symbolic ops
// (operator==/[]/()) go through operator_name and are untouched — trimming at `(` there would wrongly cut `operator()`, so
// this is operator_cast-only. Every other @name ends where its node does.
inline std::uint32_t capturedNameEnd( TSNode node ) noexcept
{
    const std::uint32_t end = ts_node_end_byte( node );
    if( !kindIs( ts_node_type( node ), "operator_cast" ) )
    {
        return end;
    }
    const TSNode typeNode = fieldChild( node, NodeField::Type );
    if( ts_node_is_null( typeNode ) )
    {
        return end;
    }
    const std::uint32_t typeEnd = ts_node_end_byte( typeNode );
    return typeEnd > ts_node_start_byte( node ) && typeEnd <= end ? typeEnd : end;
}

// The @name capture's four facts; a null node when its span falls outside `src` (the match then has no name from this capture).
inline DefNameFacts capturedNameOf( TSNode node, std::string_view src ) noexcept
{
    const std::uint32_t start = ts_node_start_byte( node );
    const std::uint32_t end   = capturedNameEnd( node );
    if( end > src.size() || start > end )
    {
        return DefNameFacts{};
    }
    return DefNameFacts{ node, src.substr( start, end - start ), start, ts_node_start_point( node ).row };
}

// #358: an `@import.*` capture, emitted here in capture order, not in a second pass. Matches arrive by start byte and captures
// within a match in query order, so a staging vector would produce the identical order while costing an allocation and a drain
// block. `import.names` / `import.alias` are one clause's target and its optional alias, paired once the match is read.
inline void noteImportCapture( const TagsFile& file, TagsSinks& sinks, std::string_view capSv, TSNode node, TSNode& importNames, TSNode& importAlias )
{
    if( !file.full )
    {
        return;
    }
    if( capSv == "import.path" )
    {
        emitCapturedImport( node, file.fileId, file.le.lang, file.src, sinks.includes, sinks.refs, sinks.shortfall );
    }
    else if( capSv == "import.names" )
    {
        importNames = node;
    }
    else if( capSv == "import.alias" )
    {
        importAlias = node;
    }
}

// Walk one match's captures into a TagsMatch: the role node and its capture, the name, the keyword head. The match's imports are
// emitted on the way (noteImportCapture), and its import clause's bind (emitCapturedImportBind) after the walk.
inline TagsMatch readTagsMatch( const TagsFile& file, TagsSinks& sinks, TSQuery* query, const TSQueryMatch& match )
{
    TagsMatch m;
    TSNode    importNames {};
    TSNode    importAlias {};
    for( uint16_t ci = 0; ci < match.capture_count; ++ci )
    {
        const TSQueryCapture& cap = match.captures[ ci ];

        uint32_t               nameLen = 0;
        const char*            capName = ts_query_capture_name_for_id( query, cap.index, &nameLen );
        const std::string_view capSv( capName, nameLen );
        if( capSv == "_keyword" )
        {
            m.keywordHead = true;   // a predicate-only capture: roleOf ignores it, the definition keyword is its pattern's #any-of?
        }
        m.implementor = capSv == "implementor" ? cap.node : m.implementor;   // slice 4d: a neutral auxiliary capture (roleOf ignores it)

        SymKind k = SymKind::Other;
        switch( roleOf( capSv, k ) )
        {
            case CapRole::Def:
            {
                m.isDef    = true;
                m.kind     = k;
                m.defCap   = capSv;
                m.roleNode = cap.node;
            }
            break;

            case CapRole::Ref:
            {
                m.isRef    = true;
                m.refCap   = capSv;
                m.roleNode = cap.node;
            }
            break;

            case CapRole::NameOnly:
            {
                if( const DefNameFacts name = capturedNameOf( cap.node, file.src ); !ts_node_is_null( name.node ) )
                {
                    m.name = name;
                }
            }
            break;

            case CapRole::Ignore:
            break;

            case CapRole::Import:
            {
                noteImportCapture( file, sinks, capSv, cap.node, importNames, importAlias );
            }
            break;
        }
    }
    if( !ts_node_is_null( importNames ) )
    {
        emitCapturedImportBind( importNames, importAlias, file.fileId, file.le.lang, file.src, sinks.binds );
    }
    return m;
}

// A definition's identity: the name it is indexed under and its kind, decided once (definitionIdentityOf) and never written after.
struct DefIdentity
{
    DefNameFacts     declarator {};   // the @name as declared — C++: the innermost name of a qualified out-of-line declarator (C1)
    DefNameFacts     name {};         // the name the definition is indexed under: the declarator, the real function behind a macro
                                      // annotation (MACRO-P1) or a test macro block's title (LB-E)
    SymKind          kind = SymKind::Other;   // the definition's kind: the capture's, or the renamed function's, Clojure's head shape,
                                              // Var for an Elixir module attribute. Spans, metrics, scopes and edges read THIS kind;
                                              // only the index row of an Elixir defimpl/defprotocol module shows another (elixirIndexedName)
    AnnotationRename renamed {};      // MACRO-P1: the real function's name and start when a macro annotation hid it; null otherwise
    bool             macroUse = false;   // MACRO-P0: the declarator is a macro invocation — a call site of the macro (emitMacroInvocationCall)
    bool             exUnitTest = false; // an ExUnit `test "title"` block: indexed as `test <title>`, in the file's test scope
    TSNode           testMacroBody {};   // LB-E: a test macro block's sibling block (its title is `name`); null otherwise
    CaptureFate      fate = CaptureFate::Keep;   // Drop: mints no definition — a macro use with no function behind it, a test macro
                                                 // block without its parts (dropGatedCapture's own veto, guarded here, not asserted)
};

// Decide a definition's name and kind, in one place:
//   - C1 (memgraph F1, ingest_names.h cppDefNameReseat): a C++ out-of-line definition is named by the innermost name of its
//     qualified declarator.
//   - MACRO-P0/P1 (ingest_names.h): a macro invocation read as a typeless declarator mints no definition of its own; when the grammar
//     read the real function's own `f()` as a variable (annotationRenamedName), this definition is the only one f gets — it carries
//     f's name and kind (renamedAnnotationKind), from f's own start.
//   - LB-E testmacroblock: the def is TWO SIBLING nodes (testMacroBlockPartsOf); its name is the title literal (a display string).
//   - Clojure: the kind is the head's shape (`defn`, `defmacro`, `defprotocol` …); Elixir: a module attribute (`@doc`, `@type`) is a
//     Var, and an ExUnit `test` block is a test.
// Pure: what a later step drops, it drops on these facts.
inline DefIdentity definitionIdentityOf( const TagsFile& file, const TagsMatch& m )
{
    const Lang lang = file.le.lang;
    DefIdentity id;
    id.kind = m.kind;
    const DefNameFacts reseated = cppDefNameReseat( lang == Lang::Cpp, m.name.node, file.src );   // a null node: nothing to re-seat
    id.declarator = ts_node_is_null( reseated.node ) ? m.name : reseated;
    id.name       = id.declarator;
    id.macroUse   = cFamilyMacroInvocationCapture( m.defCap, lang, id.declarator.text, m.roleNode, file.src );
    if( id.macroUse )
    {
        id.renamed = annotationRenamedName( m.roleNode, file.src );
        if( ts_node_is_null( id.renamed.name ) )
        {
            id.fate = CaptureFate::Drop;
            return id;
        }
        id.name = nameFactsAt( id.renamed.name, nodeTextOf( id.renamed.name, file.src ) );
        id.kind = renamedAnnotationKind( id.renamed.name );
    }
    else if( m.defCap == "definition.testmacroblock" )
    {
        const TestMacroBlockParts parts = testMacroBlockPartsOf( m.roleNode, file.src );
        if( !parts.ok )
        {
            id.fate = CaptureFate::Drop;
            return id;
        }
        id.name          = nameFactsAt( parts.title, testMacroTitleOf( parts.title, file.src ) );
        id.testMacroBody = parts.body;
    }
    else if( lang == Lang::Clojure )
    {
        id.kind = clojureDefinitionShape( m.roleNode, file.src ).kind;
    }
    else if( lang == Lang::Elixir )
    {
        id.kind       = m.defCap == "definition.attribute" ? SymKind::Var : m.kind;
        id.exUnitTest = elixirTarget( m.roleNode, file.src ) == "test";
    }
    return id;
}

// MACRO-P0: a macro invocation's site is a call-shaped use of the macro (model.h retagMacroCallReferences makes it role="macro" when
// the #define is indexed and its name is uniquely a macro). No argument count: the "parameters" are macro arguments.
inline void emitMacroInvocationCall( const TagsFile& file, TagsSinks& sinks, const TagsMatch& m, const DefIdentity& id )
{
    if( !id.macroUse )
    {
        return;
    }
    RawRef r;
    r.fileId    = file.fileId;
    r.startByte = ts_node_start_byte( m.roleNode );
    r.line      = ts_node_start_point( m.roleNode ).row + 1;
    r.lang      = file.le.lang;
    r.role      = RefRole::Call;
    r.name      = id.declarator.text;
    sinks.refs.push_back( std::move( r ) );
}

// INDEX-ALIAS-CONST (src/aliasdef.h, the one alias reader): a C++ alias form (`using X = Y;`, a namespace alias) is a definition.
inline bool isAliasDefinition( Lang lang, const TagsMatch& m ) noexcept
{
    return m.isDef && langFacts( lang ).aliasTargetDefs && m.defCap == "definition.alias";
}

// INDEX-ALIAS-CONST: where an alias definition's written target starts when it ENDS the declaration (--defs to=), else 0 (a typedef,
// or no alias). The target is a suffix when every child after it is the `;` or a comment (`using X = Y /* c */ ;` keeps its target;
// the printer drops the comment, defslookup.h aliasTargetText); one cursor walk (infra/tschildren.h). Only `using`/namespace alias
// rows reach the walk (a typedef capture is never definition.alias).
inline std::uint32_t aliasTargetStartOf( const TagsFile& file, const TagsMatch& m )
{
    if( !isAliasDefinition( file.le.lang, m ) )
    {
        return 0u;
    }
    const AliasShape aliasShape = aliasShapeOf( Lang::Cpp, m.roleNode );
    if( aliasShape.form == AliasForm::None )
    {
        return 0u;
    }
    const std::uint32_t tEnd   = ts_node_end_byte( aliasShape.target );
    bool                suffix = true;
    ChildCursor         cursor( m.roleNode );
    forEachChild( m.roleNode, cursor.cur, [ & ]( TSNode c )
                  {
                      const char* k = ts_node_type( c );
                      suffix = ts_node_start_byte( c ) < tEnd || kindIs( k, ";" ) || kindIs( k, "comment" );
                      return suffix;
                  } );
    return suffix ? ts_node_start_byte( aliasShape.target ) : 0u;
}

// Elixir's capture filters a tags pattern cannot state, on the capture AS CAPTURED (its query kind): elixirKeepCapture's syntax
// filters; a bare name is a call only off a pipe (bare pipe targets have their own capture) and past lexical variable exclusion;
// the special-form operators are no calls.
inline CaptureFate elixirFilterFate( const TagsFile& file, const TagsMatch& m )
{
    if( !elixirKeepCapture( m.roleNode, m.name.node, ElixirCaptureRole{ m.isDef, m.kind, m.keywordHead }, file.src, file.elixir.keywords ) )
    {
        return CaptureFate::Drop;
    }
    if( m.refCap == "reference.bare" )
    {
        const TSNode parent     = parentOf( m.name.node );
        const bool   pipeTarget = elixirNodeIs( parent, "binary_operator" ) && nodeFieldText( parent, NodeField::Operator, file.src ) == "|>"
                                  && ts_node_eq( fieldChild( parent, NodeField::Right ), m.name.node );
        return !pipeTarget && file.elixir.bareCall( m.name.node ) ? CaptureFate::Keep : CaptureFate::Drop;
    }
    if( m.refCap == "reference.operator" )
    {
        constexpr std::string_view special[] = { "=", "<-", "\\\\", "::", "|>", "when", "|", "^", "&", "@" };
        if( std::find( std::begin( special ), std::end( special ), m.name.text ) != std::end( special ) )
        {
            return CaptureFate::Drop;
        }
        const TSNode parent  = parentOf( m.roleNode );
        const bool   capture = m.name.text == "/" && elixirNodeIs( parent, "unary_operator" ) && nodeFieldText( parent, NodeField::Operator, file.src ) == "&";
        return capture ? CaptureFate::Drop : CaptureFate::Keep;
    }
    return CaptureFate::Keep;
}

// The per-language capture filters: Elixir's, and Clojure's (a definition needs a defining head, a reference must not be a special form).
inline CaptureFate languageFilterFate( const TagsFile& file, const TagsMatch& m )
{
    switch( file.le.lang )
    {
        case Lang::Elixir:
        return elixirFilterFate( file, m );

        case Lang::Clojure:
        return clojureKeepCapture( m.roleNode, m.isDef, file.src ) ? CaptureFate::Keep : CaptureFate::Drop;

        default:
        return CaptureFate::Keep;
    }
}

// An Elixir reference's arity and whether it is known: an operator reference is binary or unary by its node, always known; any
// other reference counts its call's arguments (elixirCallArity).
inline std::pair<std::uint16_t, bool> elixirReferenceArity( const TagsMatch& m, std::string_view src ) noexcept
{
    if( m.refCap == "reference.operator" )
    {
        return { static_cast<std::uint16_t>( elixirNodeIs( m.roleNode, "binary_operator" ) ? 2 : 1 ), true };
    }
    return elixirCallArity( m.roleNode, m.name.node, src );
}

// A capture inside an inert quote region ends here: call/operator/named-capture candidates are kept as declined facts, never edges
// (Emitted); every other capture is dropped. Heads, special forms and non-call operators already failed their syntax filters. Bare
// AST names remain variable-shaped syntax unless they explicitly name a function capture.
inline CaptureFate inertQuoteFate( const TagsFile& file, TagsSinks& sinks, const TagsMatch& m )
{
    if( !langFacts( file.le.lang ).hasInertQuoteRegions || !elixirInert( m.roleNode, file.src ) )
    {
        return CaptureFate::Keep;
    }
    const bool candidate = m.isRef && ( m.refCap == "reference.call" || m.refCap == "reference.operator"
                                        || ( m.refCap == "reference.bare" && file.elixir.namedCapture( m.name.node ) ) );
    if( !candidate )
    {
        return CaptureFate::Drop;
    }
    RawRef r;
    r.fileId    = file.fileId;
    r.startByte = ts_node_start_byte( m.roleNode );
    r.line      = m.name.row + 1;
    r.lang      = Lang::Elixir;
    r.role      = RefRole::Inert;
    const auto [ count, known ] = elixirReferenceArity( m, file.src );
    r.name = known ? elixirFunctionName( m.name.text, count ) : std::string( m.name.text );
    sinks.refs.push_back( std::move( r ) );
    return CaptureFate::Emitted;
}

// A callable definition kind: what complexity, parameters and Ruby's class-side binds are read for.
inline bool isCallable( SymKind kind ) noexcept
{
    switch( kind )
    {
        case SymKind::Function:
        case SymKind::Method:
        return true;

        default:
        return false;
    }
}

// Where a definition's code lives: the node its span covers, its body (null: a declaration), the function literal a name is bound
// to (kFnLiteralBinding: params/cx/nest read from it), and whether the body is a SIBLING the span runs through.
struct DefCodeNodes
{
    TSNode      defNode {};
    TSNode      body {};
    TSNode      literal {};
    bool        testMacroBlock  = false;   // LB-E: the def is TWO SIBLING nodes (testMacroBlockPartsOf): the macro statement and its block
    bool        spanThroughBody = false;   // the code this symbol owns lives in a SIBLING node: byte/row extents and complexity run through it
    CaptureFate fate            = CaptureFate::Keep;   // Drop: no definition — a body-less C/C++ specifier in a function's signature is a type use
    bool        adoptedBodyOwner = false;  // the declarator climb took an ENCLOSING declaration's span (adoptBodyOwnerOrTypeUse): its clauses are not the def's
};

// The declarator climb's STOP set: a type/namespace/file scope — a function's body never lives above one of these, so reaching
// one means the role node is a prototype/declaration with no body (without this, an in-class method declaration would climb into
// class_specifier and wrongly grab the whole CLASS body as its span — corrupting spans + ref attribution) — and a C-family
// function BODY: a block-scope `Type v(args);` (most-vexing-parse) must not climb up and steal its enclosing function's span. A
// real function definition's declarator parents directly to function_definition (found at hop 1), so that never fires for it.
inline constexpr std::string_view kDeclaratorClimbStops[] = {
    "class_specifier",        "struct_specifier",
    "field_declaration_list", "declaration_list",
    "namespace_definition",   "enum_specifier",
    "translation_unit",       "source_file",            // Swift top
    "class_body",             "protocol_body",          // Swift type bodies
    "enum_class_body",
    "class_interface",        "class_implementation",   // ObjC
    "implementation_definition", "protocol_declaration",
    "compound_statement",     "block",
};

// What the declarator climb found: the span to adopt (null: keep the capture's own), the body it owns, and whether the role node
// is a body-less C/C++ type specifier in a function's signature (a type use, never a definition).
struct DeclaratorClimb
{
    TSNode span {};
    TSNode body {};
    bool   typeUseInSignature = false;
};

// At a scope stop: the member/decl wrapper the climb came up through (a prototype's span, so the RETURN TYPE is included), else null.
inline TSNode declarationWrapperOrNull( TSNode child ) noexcept
{
    return isOneOf( ts_node_type( child ), { "field_declaration", "declaration" } ) ? child : TSNode{};
}

// At the first ancestor owning a body: adopt it when the role node is its signature (outside the body) and not a body-less type
// specifier; a body-less type specifier outside the body is a type use in the signature.
inline DeclaratorClimb adoptBodyOwnerOrTypeUse( TSNode owner, TSNode ownerBody, TSNode roleNode, bool bodylessTypeSpec )
{
    const bool outsideBody = !spanContains( ownerBody, roleNode );
    if( outsideBody && !bodylessTypeSpec )
    {
        return DeclaratorClimb{ .span = owner, .body = ownerBody };
    }
    return DeclaratorClimb{ .typeUseInSignature = outsideBody && bodylessTypeSpec };
}

// The C++ tags query captures @definition on the function_declarator (name+params) — its span excludes the return type AND the
// body. Walk up to the nearest ancestor owning a "body" field (the real function_definition) so [startByte,endByte) spans the
// WHOLE def: return type + signature + body. Fixes --expand bodies, --pack-signatures return-types, AND reference
// enclosing-attribution (a call in a body is now inside its function span). At a scope stop, a prototype/declaration takes its
// member/decl wrapper as the span so the RETURN TYPE is included (not just the declarator), WITHOUT grabbing the class body.
//
// An ancestor's span is adopted only if the role node sits OUTSIDE its body — i.e. it is the ancestor's own signature/declarator
// (the C++ function_declarator → function_definition hop this climb exists for). A def spelled INSIDE the body is a different,
// NESTED definition — a JS/TS named const-closure (`const f = (..) => {..}` in a function body) — and adopting here broadcast the
// encloser's whole span (loc/cx/params/nest) onto every such closure (webpack lib/html/syntax.js: eight closures inside the
// 3439-line `tokenize` all reported loc=3439 cx=487). The enclosing statement_block is not in the scope-stop list (only C-family
// compound_statement/block are), so nested defs escaped upward; containment is the grammar-agnostic stop. Gate:
// test/jsnestedcheck.sh.
//
// A BODY-LESS C/C++ type specifier — `enum cmd_retval` as a return type (`static enum cmd_retval⏎fn(…)`, tmux's style) or a
// parameter type — is captured by the tags query's bare enum/class pattern, and the climb ADOPTED the enclosing
// function_definition, whose body it sits outside of: the specifier took the WHOLE function's span, so --at chained
// `struct cmd_retval` around the function, --grep labelled its hits in="cmd_retval" and its calls were attributed to a `struct
// box_lines` caller (comparison table tmux-07/15, test/ccheck.sh). The adoption is for a function DECLARATOR. A type specifier
// whose climb reaches a body owner it sits outside of is a type USE in that function's signature, not a definition, so it mints
// NO def: keeping it as a small def of its own put a span in the return-type position wholly before the name — extentsuspect.h
// R3's derailed-parse signature — and flagged clean functions extent_suspect="head" (review of this lane, ccheck arm (f)). The
// declaration-wrapper rule at a scope stop is unchanged (`enum E : int;`, a prototype).
inline DeclaratorClimb climbDeclaratorToDefinition( TSNode roleNode, bool bodylessTypeSpec )
{
    TSNode child = roleNode;
    TSNode p     = parentOf( roleNode );
    for( int guard = 0; !ts_node_is_null( p ) && guard < 4; ++guard )
    {
        if( isOneOf( ts_node_type( p ), kDeclaratorClimbStops ) )
        {
            return DeclaratorClimb{ .span = declarationWrapperOrNull( child ) };
        }
        if( const TSNode pb = fieldChild( p, NodeField::Body ); !ts_node_is_null( pb ) )
        {
            return adoptBodyOwnerOrTypeUse( p, pb, roleNode, bodylessTypeSpec );
        }
        child = p;
        p     = parentOf( p );
    }
    return DeclaratorClimb{};
}

// ObjC/Kotlin body-field fallback for the grammars that expose a body as an unnamed CHILD, not a named "body" field. C++
// function_definition owns a "body" field (found by the climb); the ObjC grammar never does, so the field lookup returns null and
// bodyByte would stay 0 for a real definition — making an @implementation def indistinguishable from its @interface DECL (both
// bodyByte==0). That breaks BOTH the same-file decl/def collapse (3a-bis) and graph.h's cross-file hasBody
// (endByte > sigEndByte), doubling every ObjC symbol node AND its call edges. Recover the body-present signal from a direct child:
//   - a METHOD def: a bare `compound_statement` / `function_body` / `block` child (the `{...}`).
//   - an ObjC CLASS: an @implementation carries `implementation_definition` member children; the
//     matching @interface carries only `method_declaration`s → so an `implementation_definition`
//     child is exactly "this is the class's definition, not its forward @interface".
//   - Kotlin: `function_body` / `class_body` / `enum_class_body` are positional children too
//     (function_declaration's only named field is `receiver`), and the cost of missing them is
//     the same collapse bug in the other direction — a Kotlin definition read as bodyless is
//     deleted from the candidate pool as a forward declaration whenever a same-named Java
//     definition exists (test/kotlincheck.sh §5). `enum_class_body` (`enum class Status { … }`)
//     was the one omission a second-opinion review caught: `class_declaration`'s enum-class form
//     nests its members under that node, not `class_body` — verified via a raw parse of
//     `enum class Status { READY, DONE }` → `(class_declaration (type_identifier)
//     (enum_class_body (enum_entry …) (enum_entry …)))`.
// A bodyLESS declaration (@interface method / @interface class) has none of these children → bodyByte stays 0 → it stays a decl
// (a bodyless KOTLIN TYPE does too, and is still a definition: model.h isDefinitionNotDeclaration). GATED to ObjC and Kotlin so
// C++/Python/Rust/Go/TS/Swift bodyByte — and therefore their sigEndByte, spans, and node/edge output — are BYTE-for-byte unchanged
// (a .mm's C++ functions take the C "body"-field path and never reach here). See test/langcheck.sh c.m and the byte-identical
// src/ regression gate. O(children): `- (void) m /*…*/ { }` puts the comments in the method_definition, before its body — 24x at
// 16 000 (test/childwalkscalecheck.sh, arm B35).
//
// Proto (PROTO-INDEX): the grammar names no `body:` field. A message's or enum's body is its *_body child; a service's, an rpc's
// option block's and a oneof's body starts at its `{` token (an rpc ending in `;` has none).
// Value-bound containers (`const T = struct|enum|union|opaque|error { ... };`) and positional-block
// `test_declaration` nodes (LangFacts::valueBoundContainers, Zig): returns the block or the bound container's
// `{` via cursor walks so comments inside the declaration stay O(children). Bodyless `extern fn` returns null.
inline TSNode valueBoundContainerBody( TSNode defNode )
{
    const char* kind = ts_node_type( defNode );
    if( kindIs( kind, "test_declaration" ) )
    {
        return firstChildOfKind( defNode, /*namedOnly=*/true, { "block" } );
    }
    if( !kindIs( kind, "variable_declaration" ) )
    {
        return {};
    }
    bool        seenAssign = false;
    TSNode      container {};
    ChildCursor cursor( defNode );
    forEachChild( defNode, cursor.cur, [ & ]( TSNode c )
    {
        const char* ck = ts_node_type( c );
        if( !seenAssign )
        {
            seenAssign = kindIs( ck, "=" );
            return true;
        }
        if( kindIs( ck, "struct_declaration" ) || kindIs( ck, "enum_declaration" )
            || kindIs( ck, "union_declaration" ) || kindIs( ck, "opaque_declaration" )
            || kindIs( ck, "error_set_declaration" ) )
        {
            container = c;
            return false;
        }
        return true;
    } );
    return ts_node_is_null( container ) ? TSNode{} : firstChildOfKind( container, /*namedOnly=*/false, { "{" } );
}

inline TSNode positionalBodyOf( Lang lang, TSNode defNode )
{
    TSNode body {};
    if( lang == Lang::ObjC || lang == Lang::Kotlin )
    {
        body = firstChildOfKind( defNode, /*namedOnly=*/false,
                                 { "compound_statement", "function_body", "block", "implementation_definition", "class_body", "enum_class_body" } );
    }
    if( ts_node_is_null( body ) && langFacts( lang ).generatedSchema )
    {
        body = firstChildOfKind( defNode, /*namedOnly=*/false, { "message_body", "enum_body", "{" } );
    }
    // Smali's statements are positional children of method_definition, not a body field, so a method with
    // code would otherwise keep bodyByte 0 and read as bodyless (sigEndByte == endByte).
    if( ts_node_is_null( body ) && langFacts( lang ).statementsAfterSignature )
    {
        body = smaliFirstStatement( defNode );
    }
    if( ts_node_is_null( body ) && langFacts( lang ).valueBoundContainers )
    {
        body = valueBoundContainerBody( defNode );
    }
    if( ts_node_is_null( body ) && langFacts( lang ).itemsAfterHeader )
    {
        body = svBodyStart( defNode );   // SystemVerilog: no body field and no braces
    }
    return body;
}

// A definition's code nodes. defBodyNodeOf = the `body:` field, PLUS the macro-edges round's one addition: a #define's replacement
// text (`value:` field) is adopted as a macro symbol's body, set before the climb so the climb is skipped for macros — PLUS a name
// bound to a function literal (kFnLiteralBinding): the literal's body, with `literal` the node params/cx/nest read from. Grammars
// whose @definition node already owns the body (class/struct/enum) don't climb. LB-E: a test macro block's body is its sibling
// block, so it never climbs either.
//
// A Var's span is its own declaration — never climb. The climb exists to find a FUNCTION's body; for a var it can only steal a
// container's span (a Ruby class-level constant's parent chain is body_statement → class, and class owns a "body" field, so the
// climb would hand the constant THE WHOLE CLASS — the exact Rust-method span bug the H4 W3 note describes). No-op for every
// pre-existing Var capture (Swift/C#/Go/Python parents hit a scope-stop or the file root before any "body"-owning ancestor —
// verified byte-identical on the gate corpora). A Field's span is its own field_declaration / defining assignment — the Var rule,
// same reason. Drop (DefCodeNodes::fate): a body-less C/C++ specifier in a function's signature is a type use.
inline DefCodeNodes definitionCodeOf( const TagsFile& file, const TagsMatch& m, const DefIdentity& id )
{
    const Lang         lang = file.le.lang;
    // defBodyNodeOf reads the name node only to find a literal a name is bound to (fnLiteralBoundTo); a test macro block, whose name
    // node is its title, comes from queries/cpp/tags.scm alone, a language outside that walk.
    DASSERT( m.defCap != "definition.testmacroblock" || !extent::inSet( kFnLiteralBinding.langs, lang ), "a test macro block is never literal-bound" );
    const DefBodyNodes own  = lang == Lang::Elixir ? DefBodyNodes{ elixirBody( m.roleNode, file.src ), {}, m.roleNode }
                                                   : defBodyNodeOf( m.roleNode, id.name.node, id.kind, lang );
    DefCodeNodes code;
    code.defNode        = own.span;
    code.body           = own.body;
    code.literal        = own.literal;
    code.testMacroBlock = m.defCap == "definition.testmacroblock";
    if( code.testMacroBlock )
    {
        code.body = id.testMacroBody;   // its parts were read once, by definitionIdentityOf
    }
    if( ts_node_is_null( code.body ) && id.kind != SymKind::Var && id.kind != SymKind::Field && lang != Lang::Elixir )
    {
        const DeclaratorClimb climb = climbDeclaratorToDefinition( m.roleNode, isCFamilyTypeSpecifier( lang, m.roleNode ) );
        if( climb.typeUseInSignature )
        {
            return DefCodeNodes{ .fate = CaptureFate::Drop };
        }
        code.defNode          = ts_node_is_null( climb.span ) ? code.defNode : climb.span;
        code.body             = climb.body;
        code.adoptedBodyOwner = !ts_node_is_null( climb.body );
    }

    // MACRO-P1: a prototype adopts its trailing annotation's definition body, its span running THROUGH that sibling
    const TSNode ownBody = code.body;
    code.body            = annotatedSiblingBody( code.body, lang, id.kind, m.roleNode, file.src );
    bool siblingBody     = !ts_node_eq( code.body, ownBody );
    if( ts_node_is_null( code.body ) )
    {
        code.body = positionalBodyOf( lang, code.defNode );
    }
    // Dart's body is a SIBLING of the signature, so neither defBodyNodeOf nor the climb can find it and the span would stop at the
    // signature — see dartFollowingBody (ingest_relations.h) for the measurement and for why an abstract member still comes back null.
    if( ts_node_is_null( code.body ) && lang == Lang::Dart )
    {
        code.body   = dartFollowingBody( code.defNode );
        siblingBody = !ts_node_is_null( code.body );
    }
    code.spanThroughBody = code.testMacroBlock || siblingBody;
    return code;
}

// The definition's extent — its byte span (LB-E: through the sibling block), name byte, body byte and line count (Q4 size smell:
// physical LOC = span line count). MACRO-P1: a renamed annotation definition's span and rows start at the real function's own
// declaration. INDEX-ALIAS-CONST: a body-less alias row's target start rides bodyByte to the model, which moves it to
// IngestResult::aliasTargets and keeps the whole declaration as the signature (ingest_model.h rawDefIsAliasRow); 0 when the target
// is not a suffix.
inline void fillDefinitionExtent( RawDef& d, const DefCodeNodes& code, const DefIdentity& id, std::uint32_t aliasTargetStart ) noexcept
{
    const std::uint32_t spanStart = ts_node_start_byte( code.defNode );
    const TSNode        spanEnd   = code.spanThroughBody ? code.body : code.defNode;
    const TSNode        realStart = ts_node_is_null( id.renamed.name ) ? TSNode{} : id.renamed.start;
    d.endByte  = ts_node_end_byte( spanEnd );
    d.nameByte = id.name.byte;
    d.bodyByte = ts_node_is_null( code.body ) ? 0u : ts_node_start_byte( code.body );
    if( d.bodyByte == 0 && aliasTargetStart > spanStart && aliasTargetStart < d.endByte )
    {
        d.bodyByte = aliasTargetStart;   // INDEX-ALIAS-CONST: the transport only (ingest_model.h rawDefIsAliasRow)
    }
    if( !ts_node_is_null( realStart ) )
    {
        d.startByte = ts_node_start_byte( realStart );
        d.loc       = ts_node_end_point( code.defNode ).row - ts_node_start_point( realStart ).row + 1u;
        return;
    }
    const std::uint32_t startRow = ts_node_start_point( code.defNode ).row;
    const std::uint32_t endRow   = ts_node_end_point( spanEnd ).row;
    d.startByte = spanStart;
    d.loc       = ( endRow >= startRow ) ? ( endRow - startRow + 1u ) : 1u;
}

// A callable's cc_walk facts (complexityOf) onto its definition. complexityOf runs on a callable only (and only with `shape`); off a
// callable every fact is 0 — the zero Complexity below, which is what keeps ppAlt, maxNest, the nesting profile and ev absent on a
// type. LB-E: a test macro block's body SIBLING is where the code lives — complexityOf walks INSIDE its root node, so handing it
// defNode, the bare macro statement, would count nothing; a literal-bound name measures its LITERAL; every other def measures defNode.
// The narrower fields saturate on purpose — ppalt (model.h Symbol::ppAlt): a def past 65535 is beyond every triage threshold, and the
// attribute's claim ("the body carries alternatives") is already made at 1; the nesting profile (model.h Symbol::humps/deepLoc):
// deepLoc is a floor already, so a clamp there stays honest in the direction the attribute already claims; essential complexity
// (model.h Symbol::ev) is already saturated inside ev_finalize, 0 outside LangFacts::evCounted, matching the emitters' omission rule;
// QD-TANGLE's steering locals and dispatch share (model.h Symbol::steer, ::dispatchShare); its block facts (model.h TangleBlockFacts).
inline void fillDefinitionComplexity( RawDef& d, const TagsFile& file, const DefIdentity& id, const DefCodeNodes& code )
{
    const TSNode     measured = code.spanThroughBody ? code.body : ( ts_node_is_null( code.literal ) ? code.defNode : code.literal );
    const Complexity c        = isCallable( id.kind ) && file.shape ? complexityOf( measured, file.src, file.le.lang )
                                                       : Complexity{ 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, {}, 0u, 0u, 0u, kTangleNoCap, 0u };
    d.cx           = c.cx;
    d.ccx          = c.ccx;
    d.locals       = c.locals;   // Phase 1: floor count, C/C++ only (LangFacts::localsCounted) — 0 elsewhere, never emitted there
    d.ppAlt        = saturatedTo<std::uint16_t>( c.ppAlt );
    d.maxNest      = saturatedTo<std::uint8_t>( c.maxNest );
    d.steer        = saturatedTo<std::uint8_t>( c.steer );
    d.deepDispatch = saturatedTo<std::uint16_t>( c.deepDispatch );
    d.nestArmCut   = saturatedTo<std::uint8_t>( c.nestArmCut );
    d.maxBlock10   = c.maxBlock10 == kTangleNoCap ? kTangleNoCap : std::min( c.maxBlock10, kTangleBlockMax10 );   // QD-TANGLE BLOCK FACTS
    d.cross        = saturatedTo<std::uint8_t>( c.cross );
    d.humps        = saturatedTo<std::uint16_t>( c.humps );
    d.deepLoc      = saturatedTo<std::uint16_t>( c.deepLoc );
    d.ev           = saturatedTo<std::uint16_t>( c.ev );
    d.evWhy        = c.evWhy;
}

// A callable's parameter count: Elixir's and Clojure's heads have their own readers; a grammar with no list node (Swift,
// LangFacts::defChildParams) counts the def's own parameter children; every other language counts the list.
inline std::uint16_t definitionParamCount( Lang lang, TSNode defNode, TSNode metricNode, bool literalBound, std::string_view src )
{
    if( lang == Lang::Elixir )
    {
        return elixirParams( defNode, src );
    }
    if( const std::string_view defChildParams = langFacts( lang ).defChildParams; !defChildParams.empty() )
    {
        return countDefChildParams( metricNode, defChildParams );
    }
    return lang == Lang::Clojure ? clojureParams( defNode, src ) : paramCountOf( metricNode, literalBound );
}

// The definition's parameter surface: how many (functions/methods only, 0 otherwise, absent in emit), the fewest a call can pass
// and whether the count is exact (B2.2: one scan of the list). A minimum above the counted params (a literal-bound bare parameter
// countParams cannot see) is not trusted. LB-E: a test macro block's parameter surface is the MACRO's business, not visible here —
// claimed inexact so the resolver's arity narrowing never trusts params=0 on a test-title symbol. MACRO-P1: a renamed annotation
// definition's list is the ANNOTATION's (`( mu_ )`); the real one was the empty `()` emptyCallInitName requires. B2.2 for an Elixir
// def head: a clause's arity IS its parameter count (no variadic form), so `params` is call-comparable unless a `\\` default widens
// the callable to more than one arity; cc_paramShape's language gate leaves it at 0, which made every Elixir caller unflaggable by
// --edit-check (test/elixirnamearitycheck.sh arm C: run(x) -> run(x, y) must flag run(x) callers; run(x, y \\ 1) must flag none).
inline void fillDefinitionParameters( RawDef& d, const TagsFile& file, const TagsMatch& m, const DefIdentity& id, const DefCodeNodes& code )
{
    if( !ts_node_is_null( id.renamed.name ) )
    {
        d.params     = 0;
        d.paramsMin  = 0;
        d.arityExact = 1;
        return;
    }
    const Lang       lang         = file.le.lang;
    const bool       callable     = isCallable( id.kind );
    const bool       literalBound = !ts_node_is_null( code.literal );
    const TSNode     metricNode   = literalBound ? code.literal : code.defNode;
    const auto       counted      = callable ? definitionParamCount( lang, code.defNode, metricNode, literalBound, file.src ) : std::uint16_t( 0 );
    const ParamShape paramShape   = ( callable && !code.testMacroBlock && lang != Lang::Clojure ) ? cc_paramShape( metricNode, lang, id.kind, file.src ) : ParamShape{};
    d.params     = counted;
    d.paramsMin  = paramShape.minimum <= counted ? paramShape.minimum : std::uint16_t( 0 );
    // m.keywordHead is an Elixir def head: @_keyword is captured by queries/elixir/tags.scm alone (TagsMatch::keywordHead)
    d.arityExact = ( m.keywordHead ? elixirHeadDefaultCount( m.roleNode, file.src ) == 0 : paramShape.exact ) ? std::uint8_t( 1 ) : std::uint8_t( 0 );
}

// An Elixir module attribute's definition name: a typed attribute (@type/@callback and kin) is named with its arity, any other
// attribute is `@name`.
inline std::string elixirAttributeDefName( std::string_view attribute, const DefNameFacts& name )
{
    if( !elixirTypedAttribute( attribute ) )
    {
        return "@" + std::string( name.text );
    }
    const TSNode  args  = elixirArguments( parentOf( name.node ) );
    std::uint32_t arity = 0;
    for( std::uint32_t i = 0; !ts_node_is_null( args ) && i < ts_node_named_child_count( args ); ++i )
    {
        arity += elixirNodeIs( ts_node_named_child( args, i ), "comment" ) ? 0u : 1u;
    }
    return ( attribute == "callback" || attribute == "macrocallback" ? "@callback " : "@type " ) + elixirFunctionName( name.text, arity );
}

// The kind an Elixir defimpl/defprotocol module is INDEXED as: a protocol is an Interface, a module that defines a struct (or
// exception) a Struct, any other a Class.
inline SymKind elixirModuleKind( const TagsFile& file, TSNode roleNode, const std::string& module )
{
    const SymKind kind = elixirTarget( roleNode, file.src ) == "defprotocol" ? SymKind::Interface : SymKind::Class;
    for( TSNode call : file.elixir.calls )
    {
        const auto keyword = elixirTarget( call, file.src );
        if( ( keyword == "defstruct" || keyword == "defexception" ) && file.elixir.scopeOf( call ) == module )
        {
            return SymKind::Struct;
        }
    }
    return kind;
}

// The name a definition is indexed under, and its kind there. Drop: the capture mints no row.
struct IndexedName
{
    std::string name;
    SymKind     kind = SymKind::Other;
    CaptureFate fate = CaptureFate::Keep;
};

// An Elixir definition's index name and kind. A def head (#355: the match's own @_keyword capture, decided by tags.scm, not a C++
// keyword list) is named with its arity (`f/2`, `params`); a static ExUnit title (interpolation was rejected by elixirKeepCapture) is
// `test <title>`; a module attribute is elixirAttributeDefName's; a `defimpl P, for: T` — whose @name capture is just the protocol
// alias — is the module Elixir generates, `P.T`, which is what the impl's own defs carry as their scope (indexed as
// elixirModuleKind's kind; Drop when it has no name). Anything else keeps the capture's name.
inline IndexedName elixirIndexedName( const TagsFile& file, const TagsMatch& m, const DefIdentity& id, std::uint16_t params )
{
    const std::string_view attribute       = id.exUnitTest ? std::string_view{} : elixirAttribute( m.roleNode, file.src );
    const bool             generatedModule = !id.exUnitTest && attribute.empty() && id.kind == SymKind::Other;
    std::string            module          = generatedModule ? file.elixir.moduleName( m.roleNode ) : std::string{};
    if( generatedModule && module.empty() )
    {
        return IndexedName{ .fate = CaptureFate::Drop };
    }
    const SymKind kind = generatedModule ? elixirModuleKind( file, m.roleNode, module ) : id.kind;
    if( m.keywordHead )
    {
        return IndexedName{ elixirFunctionName( id.name.text, params ), kind };
    }
    if( id.exUnitTest )
    {
        return IndexedName{ "test " + std::string( id.name.text.substr( 1, id.name.text.size() - 2 ) ), kind };
    }
    if( !attribute.empty() )
    {
        return IndexedName{ elixirAttributeDefName( attribute, id.name ), kind };
    }
    return IndexedName{ generatedModule ? std::move( module ) : defNameFromCapture( Lang::Elixir, id.name.text ), kind };
}

// Prefixed test declaration name (Zig: `test "title"`, `test decl`, anonymous `test {}`): `"test <title>"` / `"test <ident>"` /
// `"test"` so a declaration-bound or string-titled test never collides with the function of the same name.
inline IndexedName prefixedTestName( const TagsFile& file, const DefIdentity& id )
{
    const char* nameKind = ts_node_type( id.name.node );
    if( kindIs( nameKind, "string" ) )
    {
        const std::string_view title = testMacroTitleOf( id.name.node, file.src );
        return IndexedName{ title.empty() ? std::string( "test" ) : "test " + std::string( title ), id.kind };
    }
    if( kindIs( nameKind, "identifier" ) )
    {
        return IndexedName{ "test " + std::string( id.name.text ), id.kind };
    }
    return IndexedName{ std::string( "test" ), id.kind };
}

// The definition's index name and kind: the identity's name (LB-E: a test title is a display string — see testMacroTitleOf), the
// file's stem for the module's own CommonJS export function (lane js-def-naming, ingest_names.h isCjsModuleExportsItself; Drop when
// there is no stem to name it by, as before), Elixir's own (elixirIndexedName).
inline IndexedName indexedNameOf( const TagsFile& file, const TagsMatch& m, const DefIdentity& id, const DefCodeNodes& code, std::uint16_t params,
                                  ExtractShortfall& shortfall )
{
    if( file.le.lang == Lang::Elixir )
    {
        return elixirIndexedName( file, m, id, params );
    }
    if( langFacts( file.le.lang ).classArrowSignatureKeys && id.kind == SymKind::Method )
    {
        const std::string qualified = smaliQualifiedMethodName( code.defNode, id.name.text, file.src );
        if( qualified.empty() )
        {
            DISCLOSE( shortfall, ExtractShortfall::DisclosureWhy::SmaliMethodUnqualified,
                      "smali method has no enclosing class identifier — definition not indexed" );
            return IndexedName{ .fate = CaptureFate::Drop };
        }
        return IndexedName{ defNameFromCapture( file.le.lang, qualified ), id.kind };
    }
    if( m.defCap == "definition.cjsexport" && isCjsModuleExportsItself( id.name.node, file.src ) )
    {
        return file.fileStem.empty() ? IndexedName{ .fate = CaptureFate::Drop } : IndexedName{ std::string( file.fileStem ), id.kind };
    }
    if( langFacts( file.le.lang ).prefixedTestDecl && kindIs( ts_node_type( code.defNode ), "test_declaration" ) )
    {
        return prefixedTestName( file, id );
    }
    return IndexedName{ code.testMacroBlock ? std::string( id.name.text ) : defNameFromCapture( file.le.lang, id.name.text ), id.kind };
}

// L8: the in-file test-scope bit, for EVERY kind (a `#[cfg(test)] mod` and a `class TestFoo` are themselves symbols, and dropping
// the members while keeping the shell would be a worse answer than either). Read on defNode, whose ancestors are the enclosing
// scopes. LB-E: a test macro IS the in-file convention; so is an ExUnit `test`.
inline std::uint8_t definitionTestScope( const TagsFile& file, const DefIdentity& id, const DefCodeNodes& code )
{
    if( code.testMacroBlock || id.exUnitTest )
    {
        return 1;
    }
    return std::uint8_t( inFileTestScope( code.defNode, file.src, file.le.lang ) );
}

// A FUNCTION bound inside another function's body records that function's span (ingest_names.h enclosingFunctionScope): graph.h
// reachableByName ranks it below every def a call outside it can name. Descend to the OUTER of the two def nodes: a C-family def's
// defNode climbed from its declarator (the role node) to the function_definition, which must not read as the function enclosing
// itself; a multi-name binding's defNode narrowed to one declarator, whose declaration (the role node) holds no scope node and is
// not a 20k-child list to rescan per name.
inline void noteEnclosingFunctionScope( RawDef& d, const TagsFile& file, const TagsMatch& m, const DefIdentity& id, TSNode defNode )
{
    if( !file.full || id.kind != SymKind::Function || bindsOutsideItsFunction( m.roleNode, file.le.lang ) )
    {
        return;
    }
    const bool    defIsOuter = ts_node_start_byte( defNode ) <= ts_node_start_byte( m.roleNode ) && ts_node_end_byte( defNode ) >= ts_node_end_byte( m.roleNode );
    const FnScope fnScope    = enclosingFunctionScope( file.root, defIsOuter ? defNode : m.roleNode );
    d.fnScopeStart = fnScope.start;
    d.fnScopeEnd   = fnScope.end;
}

// A definition's enclosing scope as the index records it, and (#150, C++ only) whether that scope chain roots at namespace std.
struct DefScope
{
    std::string name;             // "" where the language records none
    bool        rootsStd = false; // genuinely INSIDE namespace std at ANY nesting depth — not just a scope whose immediate segment
                                  // happens to spell one std also uses (model.h Symbol::scopeRootsStd)
};

// The definition's scope, per language.
inline DefScope definitionScopeOf( const TagsFile& file, const TagsMatch& m, const DefIdentity& id )
{
    const Lang lang = file.le.lang;
    if( lang == Lang::Cpp )
    { // E#4: out-of-line `A::b` → "A" (`Box<T>::grow` (primary) → "Box"; a specialization keeps its id), else the enclosing class/namespace
        std::string qualifier = qualifierOfDefinition( id.name.node, file.src );
        return DefScope{ qualifier.empty() ? enclosingScopeOf( id.name.node, file.src ) : std::move( qualifier ), cppDefinitionRootsStd( id.name.node, file.src ) };
    }
    if( langFacts( lang ).defScopeWalker != DefScopeWalker::None )
    { // Python, Go, Rust, Kotlin, Proto, Zig, SystemVerilog, Swift (types only): LangFacts::defScopeWalker
        return DefScope{ defScopeOf( lang, id.name.node, file.src ) };
    }
    if( lang == Lang::Elixir )
    {
        return DefScope{ id.kind == SymKind::Other ? std::string{} : file.elixir.scopeOf( m.roleNode ) };
    }
    if( lang == Lang::Ruby )
    { // enclosing class/module → id= addressability, per-class overload sets, editCheckImplicitReceiver
        return DefScope{ rubyEnclosingScopeOf( id.name.node, file.src ) };   // (test/rubyscopecheck.sh)
    }
    if( ( lang == Lang::JavaScript || lang == Lang::TypeScript ) && m.defCap == "definition.protomethod" )
    { // only the five built-in ctors: every Foo.prototype.bar gaining sc= would mint a new
      // canonical id and move quality baselines (node lib/ has ~163 anonymous protomethods)
        const std::string_view ctor = prototypeCtorName( id.name.node, file.src );
        return DefScope{ isJsTsBuiltinCtor( ctor ) ? std::string( ctor ) : std::string{} };
    }
    return DefScope{};
}

// `defdelegate f(x), to: M, as: g`: the delegating clause calls M.g with its own arity.
inline void emitElixirDelegate( const TagsFile& file, TagsSinks& sinks, const RawDef& d, const TagsMatch& m, const DefIdentity& id )
{
    RawRef delegated;
    delegated.fileId = file.fileId; delegated.startByte = d.startByte; delegated.line = d.line;
    delegated.lang = file.le.lang; delegated.recv = RecvKind::ElixirModule;
    delegated.qualifier = file.elixir.moduleOf( elixirKeywordValue( m.roleNode, "to:", file.src ), m.roleNode );
    const auto as = nodeTextOf( elixirKeywordValue( m.roleNode, "as:", file.src ), file.src );
    delegated.name = elixirFunctionName( as.starts_with( ":" ) ? as.substr( 1 ) : id.name.text, d.params );
    delegated.argCount = d.params; delegated.argCountKnown = true;
    if( !delegated.qualifier.empty() ) { sinks.refs.push_back( std::move( delegated ) ); }
}

// An Elixir def head's own facts, read off the finished definition: its callable (and default-arity) binds, and a defdelegate's call.
inline void emitElixirHeadFacts( const TagsFile& file, TagsSinks& sinks, const RawDef& d, const TagsMatch& m, const DefIdentity& id )
{
    if( !m.keywordHead )
    {
        return;
    }
    elixirDefinitionFacts( d, m.roleNode, file.src, sinks.binds, file.elixir.keywords );
    if( elixirTarget( m.roleNode, file.src ) == "defdelegate" )
    {
        emitElixirDelegate( file, sinks, d, m, id );
    }
}

// A definition's language-specific binds and calls, read off the finished row (Ruby's class-side methods, Elixir's def heads).
inline void emitLanguageDefinitionFacts( const TagsFile& file, TagsSinks& sinks, const RawDef& d, const TagsMatch& m, const DefIdentity& id, TSNode defNode )
{
    switch( file.le.lang )
    {
        case Lang::Ruby:
        {
            if( isCallable( id.kind ) )
            { // a method defined on the class object (`def self.m`, `class << self`): its bind (test/rubyclassrecvcheck.sh)
                rubyNoteClassSideDef( defNode, file.fileId, d.name, file.src, sinks.binds );
            }
        }
        break;

        case Lang::Elixir:
        {
            emitElixirHeadFacts( file, sinks, d, m, id );
        }
        break;

        default:
        break;
    }
}

// The reference edges a definition mints (TagsCapture::Full only): a type's IS-A and HAS-A edges, a macro's body calls. On the
// identity's kind — an Elixir module indexed as a Class/Struct/Interface is an Other capture here and mints none. `ownClauses`:
// defNode is the def's own declaration. A bodyless type the declarator climb gave an enclosing declaration's span (a Swift
// `typealias` parse recovery left in an ERROR before `extension A.B : P {`'s body) has no clauses of its own: the walk of that
// declaration read `P` as the typealias's base, its derived side whatever def spans the clause (#1164 review).
inline void captureDefinitionEdges( const TagsFile& file, TagsSinks& sinks, const TagsMatch& m, const DefIdentity& id, TSNode defNode, bool ownClauses )
{
    const Lang lang = file.le.lang;
    if( id.kind == SymKind::Class || isStructOrNamedType( id.kind ) || id.kind == SymKind::Interface )
    {
        // #446: a language on the bases-as-captures port reads its bases through the
        // @reference.base reader (LangFacts::basesAsCaptures; C++ is the first). The
        // others keep the walk; C++'s own walk survives for captureSpecializationHeader.
        if( !langFacts( lang ).basesAsCaptures && ownClauses )
        {
            captureBases( defNode, file.fileId, lang, file.src, sinks.refs );    // IS-A: inheritance edges (derived → base)
        }
        if( m.defCap == "definition.classfactory" )               // lane lego-transitive (M2): the factory's receiver is the base
        {
            emitBaseRef( jsClassFactoryReceiver( id.name.node, file.src ), file.fileId, lang, file.src, sinks.refs, defNode );
        }
        captureFields( defNode, file.fileId, lang, file.src, sinks.refs );   // HAS-A: member-variable type edges (S5-E)
    }
    else if( id.kind == SymKind::Macro )
    {
        captureMacroBodyCalls( m.roleNode, file.fileId, lang, file.src, sinks.refs, sinks.shortfall );   // macro-edges: the graph connects THROUGH the macro
        if( langFacts( lang ).bangMacros )   // Rust: `$crate` exists only where `name!` macros do
        {
            captureRustTranscriberMacroCalls( m.roleNode, file.fileId, file.src, sinks.refs );   // RUST-MACRO-PATH: `$crate::m!` in a transcriber
        }
    }
}

// The definition arm: one RawDef, each field written by exactly one step — extent, complexity, parameters, name and kind, test scope,
// linkage, enclosing function, scope, parse-recovery bits — then its own binds and calls, the row, and (Full) the edges it mints.
inline void captureDefinition( const TagsFile& file, TagsSinks& sinks, const TagsMatch& m, const DefIdentity& id )
{
    const DefCodeNodes code = definitionCodeOf( file, m, id );
    if( code.fate != CaptureFate::Keep )
    {
        return;
    }
    RawDef d;
    d.fileId = file.fileId;
    d.lang   = file.le.lang;
    d.line   = id.name.row + 1;   // the identifier's line — most accurate, dedup-stable (a test macro block's: its title's)
    fillDefinitionExtent( d, code, id, aliasTargetStartOf( file, m ) );
    fillDefinitionComplexity( d, file, id, code );
    fillDefinitionParameters( d, file, m, id, code );
    IndexedName indexed = indexedNameOf( file, m, id, code, d.params, sinks.shortfall );
    if( indexed.fate != CaptureFate::Keep )
    {
        return;
    }
    d.name      = std::move( indexed.name );
    d.kind      = indexed.kind;
    if( d.kind == SymKind::Var && d.bodyByte == 0 && file.le.lang == Lang::Cpp )
    {
        d.bodyByte = cudaModuleVariableBodyByte( code.defNode, file.src );   // CUDA-CONST-DEFS: a non-extern memory-space variable defines
    }
    d.testScope = definitionTestScope( file, id, code );
    // #452: Swift's entry-declaration type — `@main struct Tool { static func main() }`. Judged on the SAME defNode as
    // testScope (an existing channel, no new walk); only a Swift type declaration can carry it, so every other language
    // pays one style check.
    d.entryDecl = ( inventoryEntryStyle( file.le.lang ) == InventoryEntryStyle::EntryAttrType && d.kind == SymKind::Class
                    && swiftDeclCarriesMainAttr( code.defNode, file.src ) )
                      ? std::uint8_t( 1 )
                      : std::uint8_t( 0 );
    // Internal linkage (model.h Symbol::internalLinkage): C and C++ only, read off defNode — the node that owns
    // the storage class and whose ancestors are the enclosing namespaces (ingest_names.h::cppInternalLinkage).
    d.internalLinkage = internalLinkageBit( file.le.lang, code.defNode, file.src );
    noteEnclosingFunctionScope( d, file, m, id, code.defNode );
    DefScope scope  = definitionScopeOf( file, m, id );
    d.scope         = std::move( scope.name );
    d.scopeRootsStd = scope.rootsStd ? std::uint8_t( 1 ) : std::uint8_t( 0 );
    // extent honesty: did the parse RECOVER this def's container or kind? Only asked in a file whose root
    // holds an error (fileHasError, one O(1) flag test per file) — see parseRecoveredBits.
    d.recovered = file.fileHasError ? parseRecoveredBits( code.defNode, id.kind, file.le.lang, d.scope.empty() ) : std::uint8_t( 0 );
    emitLanguageDefinitionFacts( file, sinks, d, m, id, code.defNode );
    sinks.defs.push_back( std::move( d ) );
    if( file.full )   // TagsCapture::DefinitionsOnly: the reference edges feed no definition
    {
        captureDefinitionEdges( file, sinks, m, id, code.defNode, /*ownClauses=*/!code.adoptedBodyOwner );
    }
}

// A @reference.raise capture (`raise X`, `raise m.X`) whose raised name the file does not bind at module scope by a class or an
// import (ingest_binds.h pyRaiseNamesModuleBinding): it may raise an instance, so it is no construction call.
inline bool isUnboundRaiseCapture( const TagsFile& file, const TagsMatch& m )
{
    return m.refCap == "reference.raise" && !pyRaiseNamesModuleBinding( file.root, m.name.node, file.src, file.pyRaiseMemo );
}

// #446: a @reference.base capture is a base-clause type on the class-def path — queries/<lang>/tags.scm names the clause's
// type node, so the capture IS the language gate. The clause's parent is the class node (emitBaseRef's `self`), the same
// pairing the captureBases walk passed; C++ is the first language on this capture.
// Slice 4d (#489): a match that also carries @implementor is an implementation written BESIDE its type (Rust `impl Trait for
// Type`, Swift `extension Type: Protocol`, #1126): @name is the base and @implementor the implementing type. The capture's
// presence selects that reading, so no Lang:: test is spent here or in the reader (ingest_relations.h emitCapturedImplBase).
inline void emitCapturedBase( const TagsFile& file, TagsSinks& sinks, const TagsMatch& m )
{
    if( !ts_node_is_null( m.implementor ) )
    {
        emitCapturedImplBase( m.name.node, m.implementor, parentOf( m.implementor ), file.fileId, file.le.lang, file.src, sinks.refs );
        return;
    }
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    if( langFacts( file.le.lang ).typeParameterBaseDropped && svBaseNamesTypeParameter( parentOf( m.roleNode ), m.name.node, file.src ) )
    {
        return;   // `class C #(type T = B) extends T`: a dependent base names no class (ingest_relations.h svBaseNamesTypeParameter)
    }
#endif
    emitBaseRef( m.name.node, file.fileId, file.le.lang, file.src, sinks.refs, parentOf( m.roleNode ) );
}

// The reference captures that are not a plain use-site, each ending the match: an element access names its receiver class's
// subscript operator, a Ruby mixin and a base-clause type are base edges (Emitted); a C++ cast keyword, an intrinsic JSX tag and a
// using-DIRECTIVE are no reference at all (Drop). Keep: a plain use-site.
inline CaptureFate specialReferenceFate( const TagsFile& file, TagsSinks& sinks, const TagsMatch& m )
{
    const Lang lang = file.le.lang;
    // An element access, or a Python attribute read: @name is its RECEIVER, and the site names the receiver class's subscript
    // operator method (ingest_binds.h subscriptOperatorRef) or the property getter the read may run (propertyReadRef) — never
    // a call by itself (RefRole::Subscript).
    const bool subscript = m.refCap == "reference.subscript";
    if( subscript || m.refCap == "reference.property" )
    {
        std::optional<RawRef> site = subscript ? subscriptOperatorRef( m.roleNode, m.name.node, file.fileId, lang, file.src )
                                               : propertyReadRef( m.roleNode, m.name.node, file.fileId, lang, file.src );
        if( !site )
        {
            return CaptureFate::Drop;
        }
        sinks.refs.push_back( std::move( *site ) );
        return CaptureFate::Emitted;
    }
    // H4: a C++ cast keyword is not a call — see isCppCastKeyword. Valid input, skipped, no alert.
    // #285: an intrinsic JSX tag (`<div>`, `<h1>`) is not a call — see isJsxIntrinsicTagIdentifier.
    // Valid input, skipped, no alert; a qualified (`<Foo.Bar />`) or namespaced (`<svg:rect />`)
    // tag never reaches this test (see that function's note for why).
    // using-declaration re-exports (r9 loss bucket 1): @reference.import marks the C++
    // `using ns::name;` tags pattern. The site becomes a role="import" use-site of the target
    // (never a call edge — graph.h admits Call+Macro only), and the grammar KEYWORD forms
    // (`using namespace ns;` / `using enum E;`) are dropped here at capture time, where the
    // query predicate a tags pattern cannot express IS enforceable (see the helper's note).
    // PY-RAISE-CTOR: a bare `raise X` whose X the file does not bind at module scope (isUnboundRaiseCapture) may raise an
    // instance; the rest go on to the plain reference arm below as the call `X()`.
    if( ( lang == Lang::Cpp && isCppCastKeyword( m.name.text ) )
        || ( ( lang == Lang::TypeScript || lang == Lang::JavaScript ) && isJsxIntrinsicTagIdentifier( m.roleNode, m.name.node, m.name.text ) )
        || ( m.refCap == "reference.import" && usingDeclarationIsDirective( m.roleNode ) ) || isUnboundRaiseCapture( file, m )
        || ( m.refCap == "reference.call" && instantiationIsBindDirective( m.roleNode ) ) )
    {
        return CaptureFate::Drop;
    }
    // family 4 / slice 4a: a @reference.mixin capture is Ruby's `include`/`extend`/`prepend` — the shape
    // lives in queries/ruby/tags.scm, so the capture IS the language gate and no Lang:: branch is spent
    // here. The two guards a tags pattern cannot state (the directive's TEXT, and its POSITION) live in
    // the Ruby reader, ingest_ruby.h emitCapturedRubyMixinBase, which takes the language from this call
    // site and EXPECTS Ruby: Ruby is the capture's only emitter today, and a second language adds its own
    // reader and dispatch here rather than reusing Ruby's. The directive's own CALL reference is a
    // separate match.
    if( m.refCap == "reference.mixin" )
    {
        emitCapturedRubyMixinBase( m.roleNode, m.name.node, file.fileId, lang, file.src, sinks.refs );
        return CaptureFate::Emitted;
    }
    // #446 / slice 4d: a base relation read from a capture (emitCapturedBase).
    if( m.refCap == "reference.base" )
    {
        emitCapturedBase( file, sinks, m );
        return CaptureFate::Emitted;
    }
    return CaptureFate::Keep;
}

// An Elixir reference's module, role and arity-qualified name. Emitted: an attribute read, pushed as its own fact. Drop: a call
// whose module or arity is unknown. Keep: `r` is qualified and goes on.
inline CaptureFate qualifyElixirReference( const TagsFile& file, TagsSinks& sinks, const TagsMatch& m, RawRef& r )
{
    r.qualifier = file.elixir.scopeOf( m.roleNode );
    if( m.refCap == "reference.attribute" )
    {
        r.role = RefRole::Read; r.name = "@" + std::string( m.name.text );
        sinks.refs.push_back( std::move( r ) );
        return CaptureFate::Emitted;
    }
    const TSNode target = fieldChild( m.roleNode, NodeField::Target );
    if( !ts_node_is_null( target ) && kindIs( ts_node_type( target ), "dot" ) )
    {
        const TSNode receiver = fieldChild( target, NodeField::Left );
        r.qualifier = file.elixir.moduleOf( receiver, m.roleNode );
        if( r.qualifier.empty() ) { return CaptureFate::Drop; }
        // `__MODULE__` spelled, or an alias of it (`alias __MODULE__, as: Current`): the receiver names the
        // enclosing module, and the reference is re-attributed per implementation of a multi-target defimpl
        r.recv = nodeTextOf( receiver, file.src ).starts_with( "__MODULE__" ) || file.elixir.selfRelativeAlias( receiver, m.roleNode )
               ? RecvKind::ElixirSelfModule : RecvKind::ElixirModule;
    }
    const auto [ count, known ] = elixirReferenceArity( m, file.src );
    if( !known ) { return CaptureFate::Drop; }
    r.argCount = count; r.argCountKnown = true;
    r.name = elixirFunctionName( m.name.text, count );
    return CaptureFate::Keep;
}

// A C++, ObjC++ (std-rooted only) or Rust reference's qualifier as written. Returns RULE3-MEMBER-GUARD fix 4's Rust path-call qualifier as written, when
// longer than one segment ("" otherwise) — set by readReceiverFacts once the receiver fields are.
inline std::string qualifyPathReference( const TagsFile& file, const TagsMatch& m, RawRef& r )
{
    const Lang  lang = file.le.lang;
    std::string rustWritten;
    if( lang == Lang::Cpp )
    {
        r.qualifier = qualifierOf( m.name.node, file.src ); // `A::b()` → "A" (E#4 canonical resolve)
        // #150: the FULL written chain's root, BEFORE the H4 re-split below overwrites r.qualifier
        // with the immediate segment only (`std::ranges::move` loses "std", keeps "ranges") — see
        // Reference::qualifierRootsStd and graph.h::keepStdQualifiedCandidates.
        r.qualifierRootsStd = cppQualifiedChainRootsStd( m.name.node, file.src );
        cppResplitRefName( r, m.name.text );            // H4 RE-SPLIT at 3+ segments, operator tails, `template` disambiguator
    }
    else if( langFacts( lang ).lexicalStdQualifier && r.role == RefRole::Call )
    {
        // OBJCXX-STD-QUALIFIER: ObjC++'s `std::X()` arrives as error recovery beside a bare call (ingest_names.h
        // objcxxStdQualifierBefore), so the std-rooted chain is read back lexically and the call takes the same
        // keepStdQualifiedCandidates guard a .cpp/.cu/.metal call does. A non-std chain stays unqualified, as before.
        if( const std::optional<std::string_view> immediate = objcxxStdQualifierBefore( m.name.node, file.src ) )
        {
            r.qualifier         = std::string( *immediate );
            r.qualifierRootsStd = true;
        }
    }
    else if( langFacts( lang ).bangMacros && r.role == RefRole::Macro )
    {
        // RUST-MACRO-PATH: `crate::m!`, `axum_core::m!`, `serde_json::json!`: the written path, which graph.h requires to prove the macro
        const TSNode parent = parentOf( m.name.node );
        if( !ts_node_is_null( parent ) && kindIs( ts_node_type( parent ), "scoped_identifier" ) )
        {
            std::string qualifier;
            rustMacroPathOf( nodeTextOf( fieldChild( parent, NodeField::Path ), file.src ), qualifier, rustWritten );
            r.qualifier = qualifier;
        }
    }
    else if( lang == Lang::Rust )
    {
        r.qualifier = rustQualifierOf( m.name.node, file.src ); // H4: `Widget::new()` → "Widget"
        if( r.role == RefRole::Call )
        {
            rustWritten = rustWrittenQualifier( m.name.node, file.src );
        }
    }
    return rustWritten;
}

// A call site's receiver and argument facts (an import site has no receiver and no argument list — the defaults,
// RecvKind::None and argCountKnown=false, are the truth there; Elixir's were read by qualifyElixirReference).
inline void readReceiverFacts( const TagsFile& file, const TagsMatch& m, RawRef& r, std::string rustWritten )
{
    const Lang lang = file.le.lang;
    // FE-B: a Java method INVOCATION reads its receiver like every other language (a member call or a bare
    // implicit-this call); only a method REFERENCE (`T::m`) keeps issue #74's type-candidate shape.
    const bool javaMethodRef = lang == Lang::Java && !ts_node_is_null( m.roleNode ) && kindIs( ts_node_type( m.roleNode ), "method_reference" );
    RecvShape rs = javaMethodRef
                 ? javaMethodReferenceReceiver( m.roleNode, file.src )
                 : receiverOf( m.name.node, lang, file.src );              // P2-D: `this`/`self`/`x`/`base.field` shape
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    if( langFacts( lang ).superClassHandle && svSuperMethodCall( m.name.node, file.src ) )
    {
        rs = { RecvKind::SuperObj, {}, {} };                                //   `super.m()` / `this.super.m()`: the bases only
    }
#endif
    r.recv = rs.kind;  r.recvVar = rs.var;                                  //   → one-hop narrowing in resolve.h
    r.setFieldName( std::move( rs.field ) );                                //   depth-2 intermediate field; "" otherwise
    r.viaArrow  = rs.viaArrow;                                              //   `p->m()`: Rule 2b's smart-pointer pointee needs it
    r.memberCall = rs.member;  r.memberRoot = rs.root;                      //   FE-A: a Go/JS/TS/Rust member call and its receiver root
    r.setMemberPath( std::move( rs.path ) );  r.setMemberCtor( std::move( rs.ctor ) );   //   FE-B: the rest of that receiver chain
    if( lang == Lang::Ruby && r.recv == RecvKind::NamedVar )
    {
        r.setFieldName( rubyReceiverWrittenPath( m.name.node, r.recvVar, file.src ) );   // parser version 137: a constant's path as written
    }
    auto [ ac, ak ] = callArity( m.name.node, lang, file.src );             // B2.2: call-site positional arg count
    r.argCount = ac;  r.argCountKnown = ak;                                 //   → arity filter in graph.h
    if( langFacts( lang ).trailingLambdaScopeFns )
    {
        r.trailingLambda = kotlinTrailingLambda( m.roleNode );   // #155: `x.run { }` / `with( x ) { }` — graph.h FalseEdgeRules' Kotlin arm
    }
    if( !rustWritten.empty() )
    {
        r.setFieldName( std::move( rustWritten ) );   // a Rust path call's whole written qualifier (model.h Reference::fieldName)
    }
    if( isQueueLang( lang ) && isQueueCallName( r.name ) )
    {
        if( const std::uint8_t kw = callKeywords( m.name.node, file.src ); kw != 0 )
        {
            r.setComposeRel( pyKwTag( kw ) );                                // a queue call's keywords, for QueueHops (model.h pyKwTag)
        }
    }
}

// A reference's index name: the capture's final segment (`a.b.c` binds by `c`), verbatim where escaped identifiers can
// embed `.`/`<` (LangFacts verbatimIdentifierCaptures, Zig), or the whole class->signature spelling (LangFacts
// classArrowSignatureKeys, Smali — falling back to the raw capture when it cannot be read).
inline std::string referenceNameOf( const TagsFile& file, const TagsMatch& m )
{
    const LangFacts& lf = langFacts( file.le.lang );
    if( lf.classArrowSignatureKeys )
    {
        std::string key = smaliCallKey( m.name.node, file.src );
        return key.empty() ? std::string( m.name.text ) : key;
    }
    if( lf.verbatimIdentifierCaptures )
    {
        return bareIdentifierKey( lf.quotedIdentifiers, m.name.text );
    }
    return finalSegment( m.name.text );
}

// The reference arm (TagsCapture::Full only): a use-site's role, name, qualifier and receiver facts into one RawRef.
inline void captureReference( const TagsFile& file, TagsSinks& sinks, const TagsMatch& m )
{
    if( specialReferenceFate( file, sinks, m ) != CaptureFate::Keep )
    {
        return;
    }
    const Lang lang        = file.le.lang;
    const bool isImportRef = ( m.refCap == "reference.import" );
    RawRef     r;
    r.fileId    = file.fileId;
    r.startByte = ts_node_start_byte( m.roleNode );
    r.line      = ts_node_start_point( m.roleNode ).row + 1;   // ABS-3: 1-based use-site line for --uses
    r.lang      = lang;
    // ABS-3: @reference.call is a call use-site; @reference.import a using-decl re-export. EDGE-PRELUDE-VETO: @reference.macro is a macro
    // invocation the grammar spells as one (Rust `name!(..)`): role Macro, so it binds only to an indexed macro of the name (graph.h).
    r.role      = isImportRef ? RefRole::Import : ( m.refCap == "reference.macro" ? RefRole::Macro : RefRole::Call );
    r.name      = referenceNameOf( file, m );
    if( lang == Lang::Clojure )
    {
        r.qualifier = nodeFieldText( parentOf( m.name.node ), NodeField::Namespace, file.src );
    }
    if( lang == Lang::Elixir )
    {
        if( qualifyElixirReference( file, sinks, m, r ) != CaptureFate::Keep )
        {
            return;
        }
    }
    else if( lang == Lang::Ruby && rubyCallIsAssignmentTarget( m.name.node ) )
    {
        r.name.push_back( '=' );   // `obj.name = v` calls `name=`, never the getter `name` (test/rubysettercheck.sh)
    }
    std::string rustWritten = qualifyPathReference( file, m, r );
    if( !isImportRef && lang != Lang::Elixir )
    {
        readReceiverFacts( file, m, r, std::move( rustWritten ) );
    }
    sinks.refs.push_back( std::move( r ) );
}

// One match with a role and a name, through the capture-time rules, then into the definition or the reference arm. The ORDER is
// load-bearing — each rule reads only facts decided before it, and an emitting step must stay on the same side of every drop:
//   1. a C++ specialization header emits its base clause and ends the match; it reads the @name AS CAPTURED (before the C1 re-seat);
//   2. drops that need no identity: a Swift function-local `let`/`var`, a function-local C++ alias;
//   3. a macro invocation's call site is emitted — AFTER (2), whose drops would otherwise leak it — then a definition that mints
//      nothing (DefIdentity::fate) ends the match;
//   4. the gated capture classes (dropGatedCapture), on the name as declared;
//   5. the language filters (Elixir, Clojure), on the kind AS CAPTURED (Elixir's attribute→Var is the identity's, for the arm);
//   6. a capture in an inert quote region keeps its call candidates as declined facts and ends the match;
//   7. the definition arm, or (Full only) the reference arm.
inline void captureTagsMatch( const TagsFile& file, TagsSinks& sinks, const TagsMatch& m )
{
    const Lang lang = file.le.lang;
    if( captureSpecializationHeader( m.isDef, lang, m.defCap, m.roleNode, m.name.node, file.fileId, file.src, sinks.refs ) )
    {
        return;   // a C++ specialization header: its base clause only, never a symbol
    }
    // F5: drop Swift function-local `let`/`var` bindings — they are not module symbols and, left in,
    // they steal the enclosing function's call edges (the last local binding above the call sites
    // becomes the nearest enclosing symbol). roleNode is the `property_declaration`; a `statements`
    // ancestor marks it as local. Real stored/computed members (class/struct/enum/top-level) survive.
    if( m.isDef && m.kind == SymKind::Var && lang == Lang::Swift && isSwiftLocalBinding( m.roleNode ) )
    {
        return;
    }
    // INDEX-ALIAS-CONST: a function-local alias is a local name (ingest_relations.h insideFunctionBody, the local-const rule)
    if( isAliasDefinition( lang, m ) && insideFunctionBody( m.roleNode ) )
    {
        return;
    }

    const DefIdentity id = m.isDef ? definitionIdentityOf( file, m ) : DefIdentity{};   // a reference keeps its @name as captured
    emitMacroInvocationCall( file, sinks, m, id );
    if( id.fate != CaptureFate::Keep )
    {
        return;
    }
    // the gated capture classes — r3 q10 constants (plus the §7b CUDA memory-space policy for the
    // uninitialized C++ shape, which needs the captured declaration node), JS export/prototype
    // assignments — in one drop decision (see dropGatedCapture for the per-class rationale and why
    // none of this can live in the query as a #match?/#eq? predicate).
    // It judges the name AS DECLARED. Where identity re-named the definition (MACRO-P1) the capture is a function or method, whose
    // gate reads the role node only (dropGatedCapture: definition.function's arm; definition.method has none).
    ASSUME( !id.macroUse || m.defCap == "definition.function" || m.defCap == "definition.method", "cFamilyMacroInvocationCapture admits these two only" );
    if( m.isDef && dropGatedCapture( m.defCap, lang, id.declarator.text, id.declarator.node, m.roleNode, file.src ) )
    {
        return;
    }
    if( languageFilterFate( file, m ) != CaptureFate::Keep || inertQuoteFate( file, sinks, m ) != CaptureFate::Keep )
    {
        return;
    }

    if( m.isDef )
    {
        captureDefinition( file, sinks, m, id );
    }
    else if( m.isRef && file.full )
    {
        captureReference( file, sinks, m );
    }
}

// Ruby's own passes over the file, after the dead/field folds — neither touches Ruby (no preprocessor; Var is not a Field kind):
// Parser version 121 (test/rubyattrscheck.sh): the Ruby attr family's Var defs, inside the same defs window, so the lex build and
// cache round-trip treat these defs like captured ones.
// Parser version 130 (test/rubybarecallcheck.sh): Ruby's bare-word calls, by Ruby's own local rule, into the
// same refs window — the tags query cannot tell a bare call from a local read (both are an (identifier)).
// Parser version 132 (test/rubytypedrecvcheck.sh): the same walk types each call receiver the file builds, written
// into the call references this window holds; and FactoryBot's factory definitions, into binds.
// Parser version 135 (test/rubyrakejbuildercheck.sh): `helper_method` declarations into binds, and a Jbuilder
// template's `json` — a local, typed JbuilderTemplate — in the refs window.
// Parser version 137 (test/rubyclassrecvcheck.sh): the accessors a `class << self` declares, into binds as singleton
// methods — beside each singleton def, which the def capture notes.
// Parser version 145 (test/rubyclassrecvcheck.sh): the mixins the class object's lookup reaches — an `extend`, an
// `include` in `class << self` — into binds, beside the inherit reference each mixin already is.
// Parser version 462 (test/rubygroupselfcheck.sh): an RSpec example group's spans, the modules the groups mix in
// and the defs that hand their block on, into binds.
inline void captureRubyFilePasses( const TagsFile& file, TagsSinks& sinks )
{
    captureRubyDefs( file.root, file.fileId, file.src, sinks.defs );   // #339: the Definitions-only walker (attr defs + rendered db/schema.rb columns)
    if( !file.full )
    {
        return;   // TagsCapture::DefinitionsOnly: the passes below write references and binds only
    }
    captureRubyBareCalls( file.root, file.fileId, file.src, sinks.refs );
    captureRubyFactories( file.root, file.fileId, file.src, sinks.binds );
    captureRubyHelperMethods( file.root, file.fileId, file.src, sinks.binds );
    captureRubySingletonAccessors( file.root, file.fileId, file.src, sinks.binds );
    captureRubyClassMixins( file.root, file.fileId, file.src, sinks.binds );
    captureRubyMainMixins( file.root, file.fileId, file.src, sinks.binds );
    captureRubyExampleGroups( file.root, file.fileId, file.src, sinks.binds );
    captureRubyBlockTakers( file.root, file.fileId, file.src, sinks.binds );
    if( file.le.ext == kJbuilderExt )
    {
        typeRubyJbuilderLocal( file.fileId, sinks.refs );
    }
}

/// Append definitions and references captured by the language query, with language-specific filtering.
/// Captured spans refer to src and root; a null cursor appends nothing. Existing output rows are retained.
/// `ppDead` is this file's decided-dead byte ranges (preprocDeadRangesFor, computed ONCE per file by the
/// parse-pool worker and shared with captureSideFacts — the ranges outlive both calls because a queued
/// file's tags pass runs later, at the prewarm flush).

void captureTagsFacts( TSQueryCursor* cursor, const LangEntry& le, std::uint32_t fileId, std::string_view src, TSNode root,
                       std::vector<RawDef>& defs, std::vector<RawRef>& refs, std::vector<RawBind>& binds, std::vector<Include>& includes,
                       const std::vector<PreprocDeadRange>& ppDead, ExtractShortfall& shortfall, TagsCapture mode = TagsCapture::Full,
                       std::string_view fileStem = {},   // the file's stem: the name of a bare `module.exports = <anonymous fn>` (JS)
                       std::vector<RouteDef>* routeDefs = nullptr )   // #448: the @route.def capture's sink (a definitions-only pass passes none)
{
    if( cursor == nullptr )
    {
        return;
    }

    AncestorCacheScope  ancestors( root, parentCacheOn() );   // parent-carry: every parentOf climb in this file's capture reads one cached root-descent path
    BaseScopeIndexGuard baseScopes;   // lane lego-transitive fix 1 (mutable: lookups fill it): this file's base-lookup scope tables (ingest_relations.h)
    TSQuery* query = compiledQueryFor( le );   // shared immutable query, compiled once per grammar (pre-warmed) — do NOT delete
    if( query == nullptr )
    {
        if( le.grammar != nullptr )   // markdown has no grammar and no query: that is not a shortfall
        {
            // A transient readFile failure can make the prewarm miss-detection skip a grammar the pool later needs;
            // compiling here would WRITE the shared cache from a worker thread, so the file's definitions are not
            // extracted this run, and the sink says so (its row, and no cache record that reads as whole).
            DISCLOSE( shortfall, ExtractShortfall::DisclosureWhy::TagsQueryUnavailable, "ingest: tags query not prewarmed for a grammar — file skipped" );
        }
        return;
    }

    const std::size_t firstDefOfFile = defs.size();   // member-variable round: foldFieldDefs' window (below)
    const std::size_t firstRefOfFile = refs.size();   // #72 follow-up: dropPreprocDead's window (below)
    const std::size_t firstBindOfFile = binds.size();
    // #358: the `@import.*` window — dropPreprocDead's, now that this pass emits Includes too.
    const std::size_t firstIncOfFile = includes.size();

    ElixirContext elixir;
    elixir.shortfall = &shortfall;
    if( le.lang == Lang::Elixir ) { elixir.prepare( cursor, query, root, src, fileId, binds, includes, refs ); }

    PyRaiseBindMemo pyRaiseMemo;
    const TagsFile  file{ .le = le, .fileId = fileId, .src = src, .root = root, .elixir = elixir, .fileStem = fileStem,
                          .full = mode == TagsCapture::Full, .shape = mode != TagsCapture::DefinitionsOnly, .fileHasError = ts_node_has_error( root ),
                          .pyRaiseMemo = pyRaiseMemo };
    TagsSinks      sinks{ .defs = defs, .refs = refs, .binds = binds, .includes = includes, .shortfall = shortfall };
    {
        PROFILE_SCOPE_DESCRIBE( "ingest/extractFile: tags query exec+captures" );
        ts_query_cursor_exec( cursor, query, root );

        TSQueryMatch match;
        while( ts_query_cursor_next_match( cursor, &match ) )
        {
            // #355: a pattern's string predicates (#eq?/#any-of?/#not-any-of?) are part of the pattern. A match one of
            // them rejects never existed, so it is skipped before any capture is read or counted. #match? is not run
            // here (src/infra/tspredicates.h says why); a pattern without predicates pays one empty step-array lookup.
            if( !passesStringPredicates( query, match, src ) )
            {
                continue;
            }
            // #448: the route-registration capture — neither a def nor a reference; its pattern yields this one
            // capture only, so handling it here ends the match.
            if( match.capture_count == 1 )
            {
                uint32_t               capLen = 0;
                const char*            capName = ts_query_capture_name_for_id( query, match.captures[ 0 ].index, &capLen );
                if( std::string_view( capName, capLen ) == "route.def" )
                {
                    if( routeDefs != nullptr && file.full )
                    {
                        routeDefFromCapture( fileId, src, match.captures[ 0 ].node, *routeDefs );
                    }
                    continue;
                }
            }
            const TagsMatch m = readTagsMatch( file, sinks, query, match );
            // Some patterns (e.g. a bare (identifier) @name) carry no @definition/@reference wrapper: a name without a role is
            // skipped (avoids turning every identifier into an edge), and so is a role without a name.
            if( m.hasName() && m.hasRole() )
            {
                captureTagsMatch( file, sinks, m );
            }
        }
    }

    // #72 follow-up: the decided-dead filter over BOTH windows this function appended, before anything
    // else reads either one.
    //
    // REFERENCES — this is the site #62's own `continue` occupied, moved out of the @reference arm to
    // where it covers the file. The rows it dropped there are the rows it drops here (a reference is
    // sited at the same `startByte` either way); what it did NOT reach are the refs the isDef arm mints
    // through captureBases / captureFields / captureMacroBodyCalls — a base clause, a member's type, a
    // call inside a `#define` replacement — each of which can be spelled inside a dead range of a LIVE
    // enclosing definition, so no def-level test can stand in for it.
    //
    // DEFINITIONS — #72 stopped serving call SITES from dead ranges and left dead DEFINITIONS in the
    // index, where they went on splitting resolution: one `dup` defined inside `#if 0` and one live gave
    // the single caller amb="1", two prov="split" edges, overloads="2" on the survivor and
    // graph_ambiguous="1" on the <callers> root — four claims of ambiguity where the source admits one
    // candidate. That degrades exactly the trust calibration the tool sells ("read the source if
    // which-target matters"), so the definition goes the same way its references already did rather than
    // being disclosed: a disclosed phantom is still a phantom the resolver picks between. It is sited at
    // its NAME (defSiteByte), so a live function whose BODY holds an `#if 0` block keeps its row and only
    // the facts spelled inside the block are dropped. Before foldFieldDefs, so the Python
    // one-field-per-(class,name) fold can never elect a definition that cannot compile.
    //
    // BINDS / INCLUDES — this function appended to `binds` for Elixir (ElixirContext) only, and to
    // `includes` for Elixir until #358 moved the C-family dependency edges here from captureIncludes.
    // Elixir has no preprocessor, so its window needed no filter; C-family is the opposite case in every
    // sense — `#include` inside `#if 0` is the shape this whole filter exists for, and it arrives through
    // the tags query now (the query cannot know an arm is dead; that is preprocdead.h's one job). Without
    // this line the round would have RESURRECTED every dead include: measured on the test/importcapcheck.sh
    // fixture, the
    // `#if 0` block's dep_dead_if.h and the `#elif 0` arm's dep_elif.h both come back as edges.
    dropPreprocDead( refs, firstRefOfFile, ppDead, refSiteByte );
    dropPreprocDead( defs, firstDefOfFile, ppDead, defSiteByte );
    dropPreprocDead( includes, firstIncOfFile, ppDead, incSiteByte );

    if( le.lang == Lang::Elixir ) { elixirExpandImplementations( elixir, defs, firstDefOfFile, binds, firstBindOfFile ); }
    foldFieldDefs( defs, firstDefOfFile, le.lang );   // member-variable round: owner-less fields drop, Python fields fold to one per (class, name)

    if( le.lang == Lang::Ruby )
    {
        captureRubyFilePasses( file, sinks );
    }
}

}   // namespace — ingest_sidecap.h section of ingest.cpp

}   // namespace rw
