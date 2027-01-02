#pragma once
#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_relations.h is a SECTION of src/ingest.cpp's translation unit - include it only from ingest.cpp (see the ingest-family split note there)"
#endif

// ingest_relations.h — cross-symbol relation capture, moved VERBATIM from ingest.cpp in the
// 2026-08-29 split: base-clause type references (isBaseTypeNode/emitBaseRef/captureBases, and since slice 4d
// the reader of the Rust `impl Trait for Type` and Swift `extension Type: Protocol` captures, emitCapturedImplBase), function-like #define body call edges (the macro-edges round), field/composition
// capture (captureFields), and the import/include layer — importName and the per-language
// specifier readers (PHP use, JS module loads, preproc include/import; C# using moved to ingest_importcap.h in #358), the
// import-container tables by language, directiveTargetOf and captureIncludes. Everything that turns
// one file's AST into edges BETWEEN symbols and files. Same contract as every ingest_*.h: reopens
// `namespace rw` and the unnamed namespace inside it — one TU, one unnamed namespace, internal
// linkage unchanged, zero new API surface — under the RIPWIRE_INGEST_TU guard.

namespace rw
{

namespace
{

// A base/derived TYPE node in a base clause (the name a derived class names). Declarative table over
// the grammar node kinds we accept as a type reference — matches how byName keys symbols (final segment).
inline bool isBaseTypeNode( const char* nt ) noexcept
{
    static const char* const kBaseTypeKinds[] = {
        "type_identifier",        // C++/TS/Java class or interface name
        "identifier",             // TS `extends Foo` (JS grammar uses identifier), Python base
        "qualified_identifier",   // C++ A::Base
        "scoped_type_identifier", // C++/Rust A::Base
        "user_type",              // Swift base/protocol type
        "generic_type",           // Java/TS `implements List<T>` — final segment is still the raw name
        "generic_name",           // C# `class Foo : IList<T>` — final segment is still the raw name
        "qualified_name",         // C# `class Foo : Ns.Base` — dotted base/interface name
    };
    for( const char* k : kBaseTypeKinds )
    {
        if( std::strcmp( nt, k ) == 0 )
        {
            return true;
        }
    }
    return false;
}

// One use-site RawRef sited at node `at`: its start byte (the byte-span sweep attributes the ref to the enclosing def)
// and its 1-based line (ABS-3: --uses p="file:line"), with the role and name the caller decides; every other field keeps
// RawRef's default.
inline RawRef rawRefAt( TSNode at, std::uint32_t fileId, Lang lang, RefRole role, std::string_view name )
{
    RawRef r;
    r.fileId    = fileId;
    r.startByte = ts_node_start_byte( at );
    r.line      = ts_node_start_point( at ).row + 1;
    r.lang      = lang;
    r.role      = role;
    r.name.assign( name );
    return r;
}

// ---- lane lego-transitive fix 1: WHICH same-file declaration a base name binds to (parser evidence) ----------------
// `class Leaf(Mid)` used to reach the implementors builder as the bare NAME `Mid`, which graph.h bound to every class of
// that name in the tree — so `--lego=Base` listed b.py's `Leaf` under a.py's unrelated `Mid` as a depth-2 subtype. The
// parser can see what the language's own lookup sees for a name written in the file: a class declared in an enclosing
// scope (the innermost wins), reached the way the source writes it (`Outer.Changed` → the `Changed` inside `Outer`,
// `b::Mid` → the `Mid` inside `namespace b`, including a reopened `namespace b { }` block). It records the NAME BYTE of
// that declaration on the reference (RawRef::baseBind), and graph.h proves the edge to the one candidate whose span holds
// it. A name no enclosing scope declares records nothing here: graph.h then asks the file's imports / includes / package.
// What it does NOT read: a `using namespace`, a star import, an alias assignment (`Base = make_base()`), a class declared
// inside a function the reference is not in. Those leave the reference without a local binding — never a wrong one.
// kBaseBindNone / kBaseBindUnknown / kBaseBindTemplateParam live in model.h beside RawRef::baseBind (CR 5701607593: three readers share them).
inline bool                    baseNamesTemplateParameter( TSNode self, std::string_view base, std::string_view src );   // ingest_names.h
// kBaseScopeScanCap bounds the two SCANS only: the unindexed lookupInScope fallback and the reopened-namespace sibling scan
// (a runaway guard: past it those two bind nothing and the edge stays name-only). The indexed path (lookupInScopeIndexed,
// the one captureTagsFacts installs) reads the scope's table and has no cap: a 32,000-class module scope binds every base.
inline constexpr std::uint32_t kBaseScopeScanCap = 4096;        // statements the unindexed scope scans read (not the index)

// What a scope-level declaration can be to a base lookup: a class-like declaration (each with a `name:` field), a
// namespace a qualifier segment can name (C++/PHP namespace_definition, C# namespace_declaration, TS internal_module), or
// neither. Kotlin's class_declaration has no `name:` field (kotlinEnclosingScopeOf), so a Kotlin base never binds here.
enum class BaseScopeKind : std::uint8_t { None, Class, Namespace };

inline BaseScopeKind baseScopeKindOf( const char* t ) noexcept
{
    if( kindIs( t, "class_specifier" ) || kindIs( t, "struct_specifier" ) || kindIs( t, "class_definition" )   // C/C++, Python
        || kindIs( t, "class_declaration" ) || kindIs( t, "abstract_class_declaration" ) || kindIs( t, "interface_declaration" )
        || kindIs( t, "enum_declaration" ) || kindIs( t, "record_declaration" ) || kindIs( t, "struct_declaration" )
        || kindIs( t, "trait_declaration" ) || kindIs( t, "protocol_declaration" ) || kindIs( t, "class" ) )   // …JS class expression
    {
        return BaseScopeKind::Class;
    }
    if( kindIs( t, "namespace_definition" ) || kindIs( t, "namespace_declaration" ) || kindIs( t, "internal_module" ) )
    {
        return BaseScopeKind::Namespace;
    }
    return BaseScopeKind::None;
}

inline bool isNamespaceDeclKind( const char* t ) noexcept
{
    return baseScopeKindOf( t ) == BaseScopeKind::Namespace;
}

// the declaration a scope-level statement carries: `export class X`, a decorated Python class, a C++ template, a C++
// `struct X { } x;` declaration or a nested `struct In { };` member — the node itself for every other statement
inline TSNode baseDeclOf( TSNode stmt ) noexcept
{
    const char* t = ts_node_type( stmt );
    if( kindIs( t, "export_statement" ) )
    {
        return fieldChild( stmt, NodeField::Declaration );
    }
    if( kindIs( t, "decorated_definition" ) )
    {
        return fieldChild( stmt, NodeField::Definition );
    }
    if( kindIs( t, "template_declaration" ) )
    {
        const std::uint32_t n = ts_node_named_child_count( stmt );
        return n == 0 ? TSNode{} : ts_node_named_child( stmt, n - 1 );   // the templated entity is the last named child
    }
    if( kindIs( t, "declaration" ) || kindIs( t, "field_declaration" ) )
    {
        return fieldChild( stmt, NodeField::Type );
    }
    return stmt;
}

// JS/TS `const Node = class extends Obj {}` and the class factory `const BinOp = Node.extend('BinOp', …)`: the declarator's
// NAME is the class; whether a factory IS one is ingest_names.h's gate, and an edge to a declarator the gate dropped finds
// no candidate in graph.h (it stays name-only). Returns the declarator's name node, or a null node.
inline TSNode jsClassDeclaratorNamed( TSNode d, std::string_view name, std::string_view src ) noexcept
{
    TSNode      hit{};
    ChildCursor cursor( d );
    forEachNamedChild( d, cursor.cur, [ & ]( TSNode decl )
    {
        const TSNode nm  = fieldChild( decl, NodeField::Name );
        const TSNode val = fieldChild( decl, NodeField::Value );
        if( !kindIs( ts_node_type( decl ), "variable_declarator" ) || ts_node_is_null( nm ) || ts_node_is_null( val ) || nodeTextOf( nm, src ) != name )
        {
            return true;
        }
        if( kindIs( ts_node_type( val ), "class" ) || kindIs( ts_node_type( val ), "call_expression" ) )
        {
            hit = nm;
        }
        return false;
    } );
    return hit;
}

// does declaration `d` declare `name` as a class (or, when `scopeOwner`, as a class or namespace that a qualifier can
// name)? A C/C++ class must carry a body: `struct Mid;` declares a name whose definition lives elsewhere. Returns the name
// node, or a null node.
inline TSNode baseDeclNames( TSNode d, std::string_view name, bool scopeOwner, std::string_view src ) noexcept
{
    if( ts_node_is_null( d ) )
    {
        return TSNode{};
    }
    const char*         t    = ts_node_type( d );
    const BaseScopeKind kind = baseScopeKindOf( t );
    if( kind == BaseScopeKind::Class || ( scopeOwner && kind == BaseScopeKind::Namespace ) )
    {
        const bool   forward = ( kindIs( t, "class_specifier" ) || kindIs( t, "struct_specifier" ) ) && ts_node_is_null( fieldChild( d, NodeField::Body ) );
        const TSNode nm      = fieldChild( d, NodeField::Name );
        return ( !forward && !ts_node_is_null( nm ) && nodeTextOf( nm, src ) == name ) ? nm : TSNode{};
    }
    if( !scopeOwner && ( kindIs( t, "lexical_declaration" ) || kindIs( t, "variable_declaration" ) ) )
    {
        return jsClassDeclaratorNamed( d, name, src );
    }
    return TSNode{};
}

// One scope's lookup of `name`: the declaration among `scope`'s statements (skipping `self`, the class whose header
// writes the base). `ambiguous` is set when two bodied declarations answer (a Python redefinition, two C++ definitions),
// `cut` when the scope holds more than kBaseScopeScanCap statements. Returns the declaration node (name in `nameOut`).
struct BaseScopeHit
{
    TSNode decl{};
    TSNode name{};
    bool   ambiguous = false;
    bool   cut       = false;
};

// One scope's declarations, by name, in statement order — built ONCE per scope node per file (BaseScopeIndex), so the base
// lookup of every class in a 16 000-class module reads a table instead of rescanning the module (quadratic: the scale
// probe in the lane report measured 0.3 s → 12 s on 8 000 chained classes before the index). `kind` None = a JS/TS
// declarator whose value is a class expression or a call (a factory the M2 gate decides).
struct BaseScopeEntry
{
    TSNode        stmt{};
    TSNode        decl{};
    TSNode        name{};
    BaseScopeKind kind = BaseScopeKind::None;
};

struct BaseScopeTable
{
    HashMap<std::string_view, std::vector<BaseScopeEntry>> byName;
};

// the per-FILE memo: scope node id → its table. Lives in captureTagsFacts' frame (BaseScopeIndexGuard), so every key and
// every string_view it holds points into the one tree and source being read, and nothing outlives them.
struct BaseScopeIndex
{
    HashMap<const void*, BaseScopeTable> tables;

    const BaseScopeTable& tableFor( TSNode scope, std::string_view src )
    {
        const auto [ it, fresh ] = tables.try_emplace( scope.id );
        if( fresh )
        {
            fill( it->second, scope, src );
        }
        return it->second;
    }

private:
    static void fill( BaseScopeTable& table, TSNode scope, std::string_view src )
    {
        ChildCursor cursor( scope );
        forEachNamedChild( scope, cursor.cur, [ & ]( TSNode stmt )
        {
            const TSNode d = baseDeclOf( stmt );
            const char*  t = ts_node_is_null( d ) ? "" : ts_node_type( d );
            const BaseScopeKind kind = baseScopeKindOf( t );
            if( kind != BaseScopeKind::None )
            {
                const bool   forward = ( kindIs( t, "class_specifier" ) || kindIs( t, "struct_specifier" ) ) && ts_node_is_null( fieldChild( d, NodeField::Body ) );
                const TSNode nm      = fieldChild( d, NodeField::Name );
                if( !forward && !ts_node_is_null( nm ) )
                {
                    table.byName[ nodeTextOf( nm, src ) ].push_back( BaseScopeEntry{ stmt, d, nm, kind } );
                }
            }
            else if( kindIs( t, "lexical_declaration" ) || kindIs( t, "variable_declaration" ) )
            {
                addJsDeclarators( table, stmt, d, src );
            }
            return true;
        } );
    }
    static void addJsDeclarators( BaseScopeTable& table, TSNode stmt, TSNode d, std::string_view src )
    {
        ChildCursor cursor( d );
        forEachNamedChild( d, cursor.cur, [ & ]( TSNode decl )
        {
            const TSNode nm  = fieldChild( decl, NodeField::Name );
            const TSNode val = fieldChild( decl, NodeField::Value );
            if( kindIs( ts_node_type( decl ), "variable_declarator" ) && !ts_node_is_null( nm ) && !ts_node_is_null( val )
                && ( kindIs( ts_node_type( val ), "class" ) || kindIs( ts_node_type( val ), "call_expression" ) ) )
            {
                table.byName[ nodeTextOf( nm, src ) ].push_back( BaseScopeEntry{ stmt, d, nm, BaseScopeKind::None } );
            }
            return true;
        } );
    }
};

// the index captureTagsFacts arms for the file it is reading (null outside it: lookupInScope then scans, capped)
inline thread_local BaseScopeIndex* tBaseScopeIndex = nullptr;

struct BaseScopeIndexGuard
{
    BaseScopeIndex  index;
    BaseScopeIndex* previous;
    BaseScopeIndexGuard() noexcept : previous( tBaseScopeIndex ) { tBaseScopeIndex = &index; }
    ~BaseScopeIndexGuard() { tBaseScopeIndex = previous; }
    BaseScopeIndexGuard( const BaseScopeIndexGuard& ) = delete;
    BaseScopeIndexGuard& operator=( const BaseScopeIndexGuard& ) = delete;
};

// lookupInScope through the file's index: the same answer, read off the table (statement order kept)
inline BaseScopeHit lookupInScopeIndexed( BaseScopeIndex& index, TSNode scope, std::string_view name, bool scopeOwner, TSNode self, std::string_view src )
{
    BaseScopeHit         hit;
    const BaseScopeTable& table = index.tableFor( scope, src );
    const auto           it    = table.byName.find( name );
    if( it == table.byName.end() )
    {
        return hit;
    }
    for( const BaseScopeEntry& e : it->second )
    {
        const bool ns = e.kind == BaseScopeKind::Namespace;
        if( ts_node_eq( e.decl, self ) || ts_node_eq( e.stmt, self ) || ( ns && !scopeOwner ) || ( e.kind == BaseScopeKind::None && scopeOwner ) )
        {
            continue;
        }
        if( !ts_node_is_null( hit.name ) && !( scopeOwner && ns ) )
        {
            hit.ambiguous = true;   // a namespace reopened in one scope is ONE scope (handled by the caller); a class twice is two
            break;
        }
        if( ts_node_is_null( hit.name ) )
        {
            hit.decl = e.decl;
            hit.name = e.name;
        }
    }
    return hit;
}

inline BaseScopeHit lookupInScope( TSNode scope, std::string_view name, bool scopeOwner, TSNode self, std::string_view src )   // allocates (the file's scope index)
{
    if( tBaseScopeIndex != nullptr )
    {
        return lookupInScopeIndexed( *tBaseScopeIndex, scope, name, scopeOwner, self, src );
    }
    BaseScopeHit  hit;
    std::uint32_t seen = 0;
    ChildCursor   cursor( scope );
    forEachNamedChild( scope, cursor.cur, [ & ]( TSNode stmt )
    {
        if( ++seen > kBaseScopeScanCap )
        {
            hit.cut = true;
            return false;
        }
        const TSNode d = baseDeclOf( stmt );
        if( ts_node_is_null( d ) || ts_node_eq( d, self ) || ts_node_eq( stmt, self ) )
        {
            return true;
        }
        const TSNode nm = baseDeclNames( d, name, scopeOwner, src );
        if( ts_node_is_null( nm ) )
        {
            return true;
        }
        if( !ts_node_is_null( hit.name ) && !( scopeOwner && isNamespaceDeclKind( ts_node_type( d ) ) ) )
        {
            hit.ambiguous = true;   // a namespace reopened in one scope is ONE scope (handled by the caller); a class twice is two
            return false;
        }
        if( ts_node_is_null( hit.name ) )
        {
            hit.decl = d;
            hit.name = nm;
        }
        return true;
    } );
    return hit;
}

// the written segments of a base type node — `Outer.Changed` → {Outer, Changed}, `b::Mid` → {b, Mid}, `Base<T>` →
// {Base}, `::Mid` → {Mid} with `absolute` — read off the node the grammar already classified as a type name
inline std::vector<std::string_view> baseSegments( std::string_view text, bool& absolute )
{
    std::vector<std::string_view> segs;
    if( const std::size_t lt = text.find( '<' ); lt != std::string_view::npos && lt > 0 )
    {
        text = text.substr( 0, lt );   // a type-argument list is no segment (finalSegment's rule)
    }
    absolute = text.starts_with( "::" );
    for( std::size_t start = 0, i = 0; start <= text.size(); start = i + 1 )
    {
        i = std::min( text.find_first_of( ":.\\", start ), text.size() );   // C++/Rust `::`, Python/Java/JS/C# `.`, PHP `\\`
        const std::string_view seg   = text.substr( start, i - start );
        const std::size_t      first = seg.find_first_not_of( " \t" );
        if( first != std::string_view::npos )
        {
            segs.push_back( seg.substr( first, seg.find_last_not_of( " \t" ) - first + 1 ) );   // `Base <T>` leaves `Base `
        }
    }
    return segs;
}

// the body of a scope owner a qualifier named (a class body, a namespace body); null when it has none
inline TSNode scopeBodyOf( TSNode owner ) noexcept
{
    return fieldChild( owner, NodeField::Body );
}

// `name` in the OTHER blocks of the namespace `ns` (a node of kind `nsKind`) opens beside itself in its enclosing scope:
// `namespace a { … } namespace a { struct T : Mid {} }` (C++, C#'s `namespace A { }`, TS's `namespace a { }`; a PHP
// `namespace A;` statement has no block). Two answers, a cut or an ambiguous block set the hit's flags.
inline BaseScopeHit lookupInReopenedNamespace( TSNode ns, std::string_view name, bool scopeOwner, TSNode self, std::string_view src )   // allocates (the file's scope index)
{
    BaseScopeHit hit;
    const TSNode nsName = fieldChild( ns, NodeField::Name );
    const TSNode outer  = parentOf( ns );
    if( ts_node_is_null( nsName ) || ts_node_is_null( outer ) )
    {
        return hit;
    }
    const char*            nsKind = ts_node_type( ns );
    const std::string_view nsText = nodeTextOf( nsName, src );
    std::uint32_t          seen   = 0;
    ChildCursor            cursor( outer );
    forEachNamedChild( outer, cursor.cur, [ & ]( TSNode sib )
    {
        hit.cut = ++seen > kBaseScopeScanCap;
        const TSNode body = scopeBodyOf( sib );
        if( hit.cut || ts_node_eq( sib, ns ) || std::strcmp( ts_node_type( sib ), nsKind ) != 0 || ts_node_is_null( body )
            || nodeTextOf( fieldChild( sib, NodeField::Name ), src ) != nsText )
        {
            return !hit.cut;
        }
        const BaseScopeHit h = lookupInScope( body, name, scopeOwner, self, src );
        hit.ambiguous = h.cut || h.ambiguous || ( !ts_node_is_null( h.name ) && !ts_node_is_null( hit.name ) );
        if( !ts_node_is_null( h.name ) && !hit.ambiguous )
        {
            hit.decl = h.decl;
            hit.name = h.name;
        }
        return !hit.ambiguous;
    } );
    return hit;
}

// The innermost declaration of `name` visible from `site` (owned by `self`): every enclosing node's statements are read,
// innermost first, the way the language's lexical lookup reads them, a reopened namespace as one scope
// (lookupInReopenedNamespace). `scopeOwner`: the name is a qualifier segment, so a namespace answers too. A cut or
// ambiguous scope stops the walk with its flag set.
inline BaseScopeHit findOutward( TSNode site, TSNode self, std::string_view name, bool scopeOwner, std::string_view src )   // allocates (the file's scope index)
{
    for( TSNode p = parentOf( site ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        BaseScopeHit hit = lookupInScope( p, name, scopeOwner, self, src );
        if( ts_node_is_null( hit.name ) && !hit.cut && !hit.ambiguous && isNamespaceDeclKind( ts_node_type( p ) ) )
        {
            hit = lookupInReopenedNamespace( p, name, scopeOwner, self, src );
        }
        if( hit.cut || hit.ambiguous || !ts_node_is_null( hit.name ) )
        {
            return hit;
        }
    }
    return BaseScopeHit{};
}

// Resolve `segs` from the class header at `site` (owned by `self`) and return the binding's encoding for RawRef::baseBind:
// the FIRST segment through findOutward (only the global scope for an `absolute` `::X`), each further segment inside the
// body the previous one named.
inline std::uint32_t localBaseBinding( TSNode site, TSNode self, const std::vector<std::string_view>& segs, bool absolute,
                                       std::string_view src )   // allocates (the file's scope index)
{
    if( segs.empty() )
    {
        return kBaseBindNone;
    }
    const bool         qualified = segs.size() > 1;
    const BaseScopeHit first     = absolute ? lookupInScope( rootOf( site ), segs.front(), qualified, self, src )
                                            : findOutward( site, self, segs.front(), qualified, src );
    if( first.cut || first.ambiguous )
    {
        return kBaseBindUnknown;
    }
    TSNode found     = first.decl;
    TSNode foundName = first.name;
    if( ts_node_is_null( found ) )
    {
        return kBaseBindNone;
    }
    for( std::size_t i = 1; i < segs.size(); ++i )
    {
        const TSNode body = scopeBodyOf( found );
        const BaseScopeHit hit = ts_node_is_null( body ) ? BaseScopeHit{} : lookupInScope( body, segs[ i ], i + 1 < segs.size(), self, src );
        if( hit.cut || hit.ambiguous )
        {
            return kBaseBindUnknown;
        }
        if( ts_node_is_null( hit.name ) )
        {
            return kBaseBindNone;   // the qualifier names an in-file scope that does not declare it: nothing proven here
        }
        found     = hit.decl;
        foundName = hit.name;
    }
    return ts_node_start_byte( foundName ) + 1u;   // never 0 (kBaseBindNone) — and below ~0u: a TSNode byte is a u32 < src.size()
}

// RawRef::baseBind of a base clause written `text` (segments `segs`): a bare name that is a template parameter of the deriving
// class is a dependent base (kBaseBindTemplateParam), else the same-file declaration the name binds to.
inline std::uint32_t baseBindOf( TSNode site, TSNode self, std::string_view text, const std::vector<std::string_view>& segs, bool absolute, std::string_view src )
{
    return !absolute && segs.size() == 1 && baseNamesTemplateParameter( self, text, src ) ? kBaseBindTemplateParam : localBaseBinding( site, self, segs, absolute, src );
}

// Emit one inherit RawRef (derived → base) for a base-type node. startByte sits inside the class header
// (the type node's own start), so the byte-span enclosing attribution binds fromSymbol = the derived class.
// `self` is the declaration whose header writes the base (its own name never answers the lookup). lane lego-transitive
// fix 1: the reference also carries the written qualifier (memberRoot on an inherit ref: `Outer` for `Outer.Changed`) and
// the same-file declaration the name binds to (baseBind, localBaseBinding above). Ruby keeps its own constant lookup
// (resolve.h RubyBaseScope), so a Ruby base records neither.
inline void emitBaseRef( TSNode typeNode, std::uint32_t fileId, Lang lang, std::string_view src, std::vector<RawRef>& refs, TSNode self = TSNode{} )
{
    const uint32_t a = ts_node_start_byte( typeNode ), b = ts_node_end_byte( typeNode );
    if( a >= b || b > src.size() )
    {
        return;
    }
    const std::string_view text = src.substr( a, b - a );
    RawRef r    = rawRefAt( typeNode, fileId, lang, RefRole::Extends, finalSegment( text ) );   // a base-class / interface use-site
    r.isInherit = true;
    if( lang != Lang::Ruby && lang != Lang::Rust )
    {
        bool                                absolute = false;
        const std::vector<std::string_view> segs     = baseSegments( text, absolute );
        r.baseBind = baseBindOf( typeNode, self, text, segs, absolute, src );
        if( segs.size() > 1 )
        {
            const std::size_t last = text.rfind( segs.back() );
            std::string_view  qual = text.substr( 0, last == std::string_view::npos ? 0 : last );
            while( !qual.empty() && ( qual.back() == ':' || qual.back() == '.' || qual.back() == '\\' || qual.back() == ' ' ) ) { qual.remove_suffix( 1 ); }
            r.memberRoot = std::string( qual );
        }
    }
    refs.push_back( std::move( r ) );
}

// ---- macro-edges round: function-like `#define` body handling -------------------------------------------
// The C-family grammars expose a macro's replacement text as ONE opaque `preproc_arg` token — tree-sitter
// does not parse it, so no tags pattern can ever see a call inside it. Two helpers close that honestly:
//
//   preprocFunctionDefHasBody — the indexing gate: an empty (or all-whitespace) replacement defines nothing
//     callable, so `#define NOOP(x)` stays unindexed rather than minting a body-less callable symbol.
//
//   captureMacroBodyCalls — a LEXICAL scan of the replacement text for call-shaped identifiers (`ident (`),
//     emitting one role=Call RawRef per hit at its real byte position, so the existing byte-span sweep
//     attributes it to the macro symbol (whose span covers the whole #define) and the graph connects
//     THROUGH the macro (handler → LOG_ERR → logImpl). Disclosed-degraded by construction — this is a
//     lexer, not a parser — and conservative about the known noise sources: string/char literals are
//     skipped, C/C++ control keywords are skipped, the macro's OWN parameters are skipped (`x(` where x is
//     a param is the CALLER's token, not a body call), a `#`/`##`-preceded identifier is stringize/paste
//     operand (a synthetic token, never emitted), and the macro's own name is skipped (a self-reference
//     does not expand). Function-like macros ONLY — an object-like #define is not a call-edge participant.

// is `w` a C/C++ keyword that can legally precede `(` in a macro body without being a call?
bool macroBodyKeyword( std::string_view w ) noexcept
{
    static constexpr std::string_view kw[] = {
        "if", "for", "while", "switch", "return", "sizeof", "defined", "do", "else", "goto",
        "case", "default", "alignof", "typeof", "decltype", "throw", "catch", "new", "delete",
    };
    return std::find( std::begin( kw ), std::end( kw ), w ) != std::end( kw );
}

// lane gskip-1: a C++ keyword that a template argument list may follow, `static_cast<T>( x )`, and that is still no call
bool macroBodyTemplateKeyword( std::string_view w ) noexcept
{
    static constexpr std::string_view kw[] = { "static_cast", "dynamic_cast", "const_cast", "reinterpret_cast", "operator", "template" };
    return std::find( std::begin( kw ), std::end( kw ), w ) != std::end( kw );
}

// macroTemplateArgsEnd's scan window (below)
inline constexpr std::uint32_t kMacroTemplateArgsMaxBytes = 1024;

struct ExtractShortfall;   // defined with captureIncludes below
// a #define body's `<..>` that ran past kMacroTemplateArgsMaxBytes undecided: a call behind it is not captured, and the file says so
void discloseMacroTemplateArgsCap( ExtractShortfall& shortfall );

// macroTemplateArgsEnd's step over one opaque span at `k`: the byte past a block comment, a string or character literal, or a
// digit separator; `k` itself when none starts there; 0 when the span closes no list (a `//` comment, an unterminated one).
// tree-sitter-cpp ends a preproc_arg before `/*`, so the block-comment arm is defensive: the bytes it is handed hold none.
std::uint32_t macroArgOpaqueEnd( std::string_view src, std::uint32_t lt, std::uint32_t k, std::uint32_t stop ) noexcept
{
    const char c    = src[k];
    const char next = k + 1 < stop ? src[ k + 1 ] : '\0';
    if( c == '/' && next == '*' )
    {
        const std::size_t close = src.substr( 0, stop ).find( "*/", k + 2 );
        return close == std::string_view::npos ? 0u : static_cast<std::uint32_t>( close ) + 2;
    }
    if( c == '/' && next == '/' )
    {
        return 0;
    }
    if( c == '\'' && k > lt + 1 && namesplit::isIdentChar( src[ k - 1 ] ) && namesplit::isIdentChar( next ) )
    {
        return k + 1;   // a digit separator, `Fixed<1'000>`
    }
    if( c != '"' && c != '\'' )
    {
        return k;
    }
    std::uint32_t q = k + 1;
    while( q < stop && src[q] != c )
    {
        q += ( src[q] == '\\' && q + 1 < stop ) ? 2u : 1u;
    }
    return q < stop ? q + 1 : 0u;
}

// true when the `&&` at `k` joins two operands (`y && z`, `y && -z`, `y && ::z`), not an rvalue reference closing a type: only
// `>`, `,`, `)`, `]` or a pack's `...` follows one (`T&&>`, `T&&,`, `T&&...`), and an operand may start with any other byte
bool macroArgConjunctionAt( std::string_view src, std::uint32_t k, std::uint32_t stop ) noexcept
{
    std::uint32_t r = k + 2;
    while( r < stop && ( src[r] == ' ' || src[r] == '\t' || src[r] == '\r' || src[r] == '\n' || src[r] == '\\' ) )
    {
        ++r;
    }
    if( r >= stop )
    {
        return false;
    }
    const char c = src[r];
    return c != '>' && c != ',' && c != ')' && c != ']' && c != '.';
}

// lane gskip-1: the byte just past the `>` that closes the template argument list opening at `lt` (src[lt] == '<'), or 0
// when [lt, vb) holds no such list. A macro body is a lexer's view, so `make<int>( x )` (envoy's THROW_OR_RETURN_VALUE:
// `::Envoy::returnOrThrow<type>(expression)`) and a comparison `a < b > (c)` are the same tokens; what tells them apart is
// what the list may hold. Angle brackets nest (`make<List<int>>`), a `<`/`>` inside parentheses or brackets is an operand
// (`Cond<( 1 > 0 )>`), `->` closes nothing, and comments and string or character literals are skipped (`/* > */`, `">"`).
// It refuses what a type or constant argument does not spell: a `;`, `{` or `}`, an unbalanced `)`/`]`, `||`, an `&&`
// that joins two operands (`x < y && z > (w)`; `T&&` stays), a `<<` / `<=` opening, and a `//` comment (it runs to the end
// of the macro's logical line, so no `>` can follow). The caller adds the spacing rule (no blank between the name and `<`).
// A list longer than kMacroTemplateArgsMaxBytes is refused: the scan is per identifier, and the bound keeps a long body of
// comparisons linear; a real argument list is a few dozen bytes. A scan the bound stops undecided is disclosed
// (discloseMacroTemplateArgsCap: --skipped why=extract-partial), since a call behind it may be lost.
std::uint32_t macroTemplateArgsEnd( std::string_view src, std::uint32_t lt, std::uint32_t vb, ExtractShortfall& shortfall )
{
    const std::uint32_t stop = std::min( vb, lt + kMacroTemplateArgsMaxBytes );
    if( lt + 1 >= stop || src[ lt + 1 ] == '<' || src[ lt + 1 ] == '=' )
    {
        return 0;
    }
    std::uint32_t angles = 1;
    std::uint32_t groups = 0;   // open ( and [ — a `<` or `>` inside one is an operand
    std::uint32_t k      = lt + 1;
    while( k < stop )
    {
        if( const std::uint32_t past = macroArgOpaqueEnd( src, lt, k, stop ); past != k )
        {
            if( past == 0 )
            {
                return 0;
            }
            k = past;
            continue;
        }
        const char c    = src[k];
        const char next = k + 1 < stop ? src[ k + 1 ] : '\0';
        if( c == ';' || c == '{' || c == '}' || ( c == '|' && next == '|' ) || ( groups == 0 && c == '&' && next == '&' && macroArgConjunctionAt( src, k, stop ) ) )
        {
            return 0;
        }
        if( c == '(' || c == '[' )
        {
            ++groups;
        }
        else if( c == ')' || c == ']' )
        {
            if( groups == 0 )
            {
                return 0;
            }
            --groups;
        }
        else if( groups == 0 && c == '<' )
        {
            ++angles;
        }
        else if( groups == 0 && c == '>' && src[ k - 1 ] != '-' && --angles == 0 )
        {
            return k + 1;
        }
        ++k;
    }
    if( stop < vb )   // the bound, not the body's end, stopped the scan: the list may still close
    {
        discloseMacroTemplateArgsCap( shortfall );
    }
    return 0;
}

// whitespace and `\`-newline continuations from `at`: the gap a call-shaped `(` may sit behind
inline std::uint32_t macroSkipBlanks( std::string_view src, std::uint32_t at, std::uint32_t vb ) noexcept
{
    while( at < vb && ( src[at] == ' ' || src[at] == '\t' || src[at] == '\r' || ( src[at] == '\\' && at + 1 < vb && src[ at + 1 ] == '\n' ) ) )
    {
        at += ( src[at] == '\\' ) ? 2u : 1u;
    }
    return at;
}

// One byte of a launch configuration: track the ( [ { nesting — a configuration may brace-initialise (`dim3{1, 1}`, review e1
// G3); false at a statement byte (`;`) outside every group or an unbalanced `)`/`]`/`}`, where no configuration this lexer can
// read is still open. A `;` inside a group is the group's own (a lambda body, `([]{ return 1; }())`).
inline bool macroLaunchGroupStep( char c, std::uint32_t& groups ) noexcept
{
    const bool opens  = c == '(' || c == '[' || c == '{';
    const bool closes = c == ')' || c == ']' || c == '}';
    if( ( c == ';' && groups == 0 ) || ( closes && groups == 0 ) )
    {
        return false;
    }
    groups += opens ? 1u : 0u;
    groups -= closes ? 1u : 0u;
    return true;
}

// lane G6 (GPU audit HIGH-3, its macro leg): a CUDA launch `k<<<grid, block, smem, stream>>>( … )` in a macro body —
// llama.cpp ggml-cuda's `\`-continued LAUNCH_* macros (allreduce.cu `ggml_cuda_ar_kernel<T_dst, T_wire><<<…>>>(`) — puts
// its execution configuration between the name (or its template argument list) and the call's `(`, so the body read no
// call there and the kernel had no caller at all. Returns the byte past the closing `>>>` and its blanks, or `at` itself
// when no `<<<` opens at `at`: a body that never spells `<<<` reads exactly as before. A configuration is a few short
// expressions, so the scan skips literals and comments (macroArgOpaqueEnd), stops undecided at a statement byte (`;`) outside
// every group or an unbalanced `)`/`]`/`}`, and keeps
// kMacroTemplateArgsMaxBytes' bound; a scan the bound stops is disclosed the same way, since the launch behind it is lost.
inline std::uint32_t macroLaunchConfigEnd( std::string_view src, std::uint32_t at, std::uint32_t vb, ExtractShortfall& shortfall )
{
    if( at + 6 > vb || src.substr( at, 3 ) != "<<<" )
    {
        return at;
    }
    const std::uint32_t stop   = std::min( vb, at + kMacroTemplateArgsMaxBytes );
    std::uint32_t       groups = 0;   // open ( and [ — a `>` inside one is an operand
    for( std::uint32_t k = at + 3; k + 2 < stop; ++k )
    {
        if( groups == 0 && src.substr( k, 3 ) == ">>>" )
        {
            return macroSkipBlanks( src, k + 3, vb );
        }
        if( const std::uint32_t past = macroArgOpaqueEnd( src, at, k, stop ); past != k )   // a literal or comment: opaque (`sizeof( "(" )`)
        {
            if( past == 0 )
            {
                return at;
            }
            k = past - 1;
            continue;
        }
        if( !macroLaunchGroupStep( src[k], groups ) )
        {
            return at;
        }
    }
    if( stop < vb )   // the bound, not the body's end, stopped the scan: the configuration may still close
    {
        discloseMacroTemplateArgsCap( shortfall );
    }
    return at;
}

// where the byte that decides whether identifier `word` (ending at `wordEnd`) is call-shaped sits: past the blanks, and for
// C++ past an explicit template argument list. `name<..>(` (lane gskip-1) counts only written flush against the name, as every
// C++ style spells a template-id and none spells a comparison; macroTemplateArgsEnd judges the list itself. C has no templates
// (LangFacts::templateArgumentLists). Then past a CUDA launch configuration (macroLaunchConfigEnd).
inline std::uint32_t macroCallParenAt( std::string_view src, std::uint32_t wordEnd, std::uint32_t vb, Lang lang, std::string_view word,
                                       ExtractShortfall& shortfall )
{
    if( langFacts( lang ).templateArgumentLists && wordEnd < vb && src[ wordEnd ] == '<' && !macroBodyTemplateKeyword( word ) )
    {
        if( const std::uint32_t past = macroTemplateArgsEnd( src, wordEnd, vb, shortfall ); past != 0 )
        {
            return macroLaunchConfigEnd( src, macroSkipBlanks( src, past, vb ), vb, shortfall );
        }
    }
    return macroLaunchConfigEnd( src, macroSkipBlanks( src, wordEnd, vb ), vb, shortfall );
}

// the `value:` (preproc_arg) child of a preproc_function_def / preproc_def; null node if absent.
TSNode preprocValueNode( TSNode defineNode ) noexcept
{
    return fieldChild( defineNode, NodeField::Value );
}

// ---- a NAME BOUND TO A FUNCTION LITERAL owns that literal's body ------------------------------------------
// `const f = (x) => {…}`, `M.f = function(x) … end`, a class-body `f = lambda self, x: g(x)`: the tags query
// captures the BINDING (lexical_declaration / assignment_statement / assignment / pair / field) as the
// definition, and none of those nodes owns a `body:` field. Before this table the symbol read as bodyless
// everywhere — sigEndByte == endByte, `--callees=f` answered bodyless_defs="1", and every quality verb that
// skips bodyless symbols skipped it (measured on a TS agent repo: ~2,100 arrow-const functions, 63 measured).
//
// ONE table, not a branch per language (CONTRIBUTING "Adding a language: common stays common"): which
// languages capture such bindings, which node kinds are function literals, which fields carry a bound value,
// which positional lists carry one, and which wrappers sit between the binding and the literal. A language
// joins by adding its literal kind (and, if its grammar spells the value differently, its field) — never code.
// Languages that do NOT capture `name = <literal>` as a definition at all (Go `var f = func…`, Kotlin, Swift,
// Dart, PHP, Ruby, C# lambdas) are a different gap — the definition is missing, not its body — and stay out.
struct FnLiteralBindingTable
{
    std::array<Lang, 4>             langs;        // grammars whose tags.scm captures `name = <function literal>` as a def (TSX parses as TypeScript)
    std::array<std::string_view, 5> literals;     // node kinds that ARE a function literal — each owns its params and a `body:` field
    std::array<NodeField, 2>        valueFields;  // fields that carry the bound value: JS/TS declarator/pair/field `value:`, JS/Python assignment `right:`
    std::array<std::string_view, 1> valueLists;   // positional value lists — Lua `a = v`: the list's FIRST `value:` is the bound value (tags.scm anchors it)
    std::array<std::string_view, 3> wrappers;     // cast/paren wrappers between binding and literal: `((x) => …) as T` / `satisfies T`
    std::array<NodeField, 1>        bareParam;    // a literal's lone parameter spelled WITHOUT a list — JS/TS `x => …` — counts as one
};
inline constexpr FnLiteralBindingTable kFnLiteralBinding = {
    { Lang::JavaScript, Lang::TypeScript, Lang::Lua, Lang::Python },
    { "arrow_function", "function_expression", "generator_function", "function_definition", "lambda" },
    { NodeField::Value, NodeField::Right },
    { "expression_list" },
    { "parenthesized_expression", "as_expression", "satisfies_expression" },
    { NodeField::Parameter },
};

// the value `binding` binds, through the wrappers: a value field, else the first `value:` of a positional value
// list child. Null when the node binds nothing.
inline TSNode fnLiteralBoundValue( TSNode binding ) noexcept
{
    TSNode value = {};
    for( const NodeField f : kFnLiteralBinding.valueFields )
    {
        if( value = fieldChild( binding, f ); !ts_node_is_null( value ) )
        {
            break;
        }
    }
    for( std::uint32_t i = 0, n = ts_node_named_child_count( binding ); ts_node_is_null( value ) && i < n && i < 4; ++i )
    {
        // i < 4: a value list is a direct child of the assignment, after the name list — never deep in a long child run
        if( const TSNode c = ts_node_named_child( binding, i ); extent::inSet( kFnLiteralBinding.valueLists, std::string_view( ts_node_type( c ) ) ) )
        {
            value = fieldChild( c, NodeField::Value );
        }
    }
    for( int guard = 0; !ts_node_is_null( value ) && guard < 4 && extent::inSet( kFnLiteralBinding.wrappers, std::string_view( ts_node_type( value ) ) ); ++guard )
    {
        value = ts_node_named_child( value, 0 );   // the wrapped expression is a wrapper's first named child; the type follows it
    }
    return value;
}

// The literal a definition's @name is bound to, and the node that binds it. Walks UP from the name — the
// binding for THIS name, so `const a = () => 1, b = () => 2` hands each name its own literal — and stops at the
// captured def node. Null literal when the language is not in the table or the name binds no function literal.
struct FnLiteralBinding
{
    TSNode literal;
    TSNode binding;
};
inline FnLiteralBinding fnLiteralBoundTo( TSNode roleNode, TSNode nameNode, Lang lang ) noexcept
{
    if( !extent::inSet( kFnLiteralBinding.langs, lang ) )
    {
        return {};
    }
    TSNode binding = parentOf( nameNode );
    for( int hop = 0; !ts_node_is_null( binding ) && hop < 6; ++hop )
    {
        if( const TSNode value = fnLiteralBoundValue( binding ); !ts_node_is_null( value ) && extent::inSet( kFnLiteralBinding.literals, std::string_view( ts_node_type( value ) ) ) )
        {
            return { value, binding };
        }
        if( ts_node_eq( binding, roleNode ) )
        {
            break;
        }
        binding = parentOf( binding );
    }
    return {};
}

// the def's body node: the `body:` field for every function/class grammar, and — macro-edges round — a
// #define's `value:` (preproc_arg) replacement text. Adopting the value as the body gives a macro symbol a
// real signature/body split (sigEnd = replacement start), which is ALSO what makes graph.h's decl/def
// collapse treat an indexed macro as a DEFINITION (hasBody: endByte > sigEndByte) instead of a shadowable
// forward decl. Kept out of captureTagsFacts (the file's densest dispatch point) behind one call.
//
// A function/method whose def node owns no body and whose name is bound to a function literal
// (kFnLiteralBinding) takes the LITERAL's body, and `literal` names it so params/cx/nest read from the
// function itself rather than from the declaration around it (a typed const's annotation carries its own
// formal_parameters ahead of the arrow); null for every other def. `span` narrows to the one binding when the def node binds several
// names (`const a = …, b = …;`, a Lua table of function fields) so each name's calls attribute to it alone;
// a def node that binds one name keeps its own span, byte-for-byte.
struct DefBodyNodes
{
    TSNode body;      // null: a declaration
    TSNode literal;   // the function literal the name is bound to — metrics read from it; null: not literal-bound
    TSNode span;      // the node the symbol's byte/row span covers
};
inline DefBodyNodes defBodyNodeOf( TSNode roleNode, TSNode nameNode, SymKind kind, Lang lang ) noexcept
{
    TSNode body = fieldChild( roleNode, NodeField::Body );
    // A C `#define`'s replacement is its `value` field. Clojure names EVERY list child `value:`, so there the field's
    // first child is the `defmacro` head itself and the signature would end before the name (review N1 on #349).
    if( ts_node_is_null( body ) && kind == SymKind::Macro && lang != Lang::Clojure )
    {
        body = fieldChild( roleNode, NodeField::Value );
    }
    if( !ts_node_is_null( body ) || ( kind != SymKind::Function && kind != SymKind::Method ) )
    {
        return { body, {}, roleNode };
    }
    const auto [ literal, binding ] = fnLiteralBoundTo( roleNode, nameNode, lang );
    if( ts_node_is_null( literal ) )
    {
        return { body, {}, roleNode };
    }
    const bool oneOfSeveral = !ts_node_eq( binding, roleNode ) && ts_node_named_child_count( roleNode ) > 1
                              && ts_node_eq( parentOf( binding ), roleNode );
    return { fieldChild( literal, NodeField::Body ), literal, oneOfSeveral ? binding : roleNode };
}

// a def's parameter count, read from `metricNode` (the literal for a literal-bound name): its parameter list's
// count, or one for a literal whose lone parameter has no list (`x => …`), which countParams cannot see.
inline std::uint16_t paramCountOf( TSNode metricNode, bool literalBound )   // NOT noexcept — countParams allocates
{
    const std::uint16_t listed = countParams( metricNode );
    if( listed != 0 || !literalBound )
    {
        return listed;
    }
    for( const NodeField f : kFnLiteralBinding.bareParam )
    {
        if( !ts_node_is_null( fieldChild( metricNode, f ) ) )
        {
            return 1;
        }
    }
    return 0;
}

// DART's body is a SIBLING, not a field and not a child. tree-sitter-dart emits `function_body` next to
// `function_signature` / `method_signature`, so defBodyNodeOf finds nothing, the shared ancestor climb in
// captureTagsFacts finds nothing either, and the definition's span stops at the signature's closing paren —
// after which every call in the body attributes to the nearest ENCLOSING symbol. Measured on test/dartfix
// before this existed: `square` landed on the class `Calculator` rather than the method `accumulate`, and
// the three top-level edges were lost outright, 5 edges where 8 are expected. Scanning FORWARD to the next
// NAMED sibling is what keeps an abstract member honest: `void f();` has no function_body, the scan stops at
// the next declaration, the body stays null and the symbol stays a declaration. Same reason as
// defBodyNodeOf's: one call at the dispatch point instead of a loop inside it. Gate: test/dartcheck.sh.
TSNode dartFollowingBody( TSNode defNode ) noexcept
{
    for( TSNode sib = ts_node_next_sibling( defNode ); !ts_node_is_null( sib ); sib = ts_node_next_sibling( sib ) )
    {
        if( kindIs( ts_node_type( sib ), "function_body" ) )
        {
            return sib;
        }
        if( ts_node_is_named( sib ) )
        {
            break;   // the signature/body pair ended
        }
    }
    return {};
}

bool preprocFunctionDefHasBody( TSNode defineNode, std::string_view src ) noexcept
{
    const TSNode value = preprocValueNode( defineNode );
    if( ts_node_is_null( value ) )
    {
        return false;
    }
    const uint32_t a = ts_node_start_byte( value );
    const uint32_t b = ts_node_end_byte( value );
    if( a >= b || b > src.size() )
    {
        return false;
    }
    for( uint32_t i = a; i < b; ++i )
    {
        const char c = src[i];
        if( c != ' ' && c != '\t' && c != '\\' && c != '\n' && c != '\r' )
        {
            return true;   // at least one real token byte — a statement/expression body
        }
    }
    return false;
}

void captureMacroBodyCalls( TSNode defineNode, std::uint32_t fileId, Lang lang, std::string_view src, std::vector<RawRef>& refs, ExtractShortfall& shortfall )
{
    // function-like `#define` only: object-like preproc_def is not a call-edge participant, and the
    // non-C-family @definition.macro capture (Rust macro_definition) has no preproc replacement to scan.
    // Checked HERE so the captureTagsFacts call site stays a single kind test.
    if( !kindIs( ts_node_type( defineNode ), "preproc_function_def" ) )
    {
        return;
    }
    const TSNode value = preprocValueNode( defineNode );
    if( ts_node_is_null( value ) )
    {
        return;
    }
    const uint32_t va = ts_node_start_byte( value );
    const uint32_t vb = ts_node_end_byte( value );
    if( va >= vb || vb > src.size() )
    {
        return;
    }

    // the macro's own name (self-reference never expands) + its parameter names (a param used call-shaped
    // is the ARGUMENT's business, not a body call — `#define CALL(f) f()` has no resolvable callee here).
    std::string macroName;
    if( const TSNode nameNode = fieldChild( defineNode, NodeField::Name ); !ts_node_is_null( nameNode ) )
    {
        const uint32_t na = ts_node_start_byte( nameNode );
        const uint32_t nb = ts_node_end_byte( nameNode );
        if( na < nb && nb <= src.size() )
        {
            macroName.assign( src.substr( na, nb - na ) );
        }
    }
    std::vector<std::string> params;
    if( const TSNode paramsNode = fieldChild( defineNode, NodeField::Parameters ); !ts_node_is_null( paramsNode ) )
    {
        // O(children): a preproc_params list holds every block comment written between its names — extras
        // land in the child array (src/infra/tschildren.h); 16 000 of them measured 60x the identical flood
        // outside the #define (test/childwalkscalecheck.sh, arm B13).
        ChildCursor cursor( paramsNode );
        forEachChild( paramsNode, cursor.cur, [ & ]( TSNode ch )
        {
            if( kindIs( ts_node_type( ch ), "identifier" ) )
            {
                const uint32_t pa = ts_node_start_byte( ch );
                const uint32_t pb = ts_node_end_byte( ch );
                if( pa < pb && pb <= src.size() )
                {
                    params.emplace_back( src.substr( pa, pb - pa ) );
                }
            }
            return true;
        } );
    }
    const auto isParam = [ & ]( std::string_view w ) noexcept
    {
        for( const std::string& p : params )
        {
            if( w == p )
            {
                return true;
            }
        }
        return false;
    };

    const uint32_t baseRow  = ts_node_start_point( value ).row;   // 0-based row of the replacement's first byte
    uint32_t       newlines = 0;                                  // '\n' seen so far inside [va, i)
    const auto     isIdent  = []( char c ) noexcept
    { return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '_'; };

    uint32_t i = va;
    while( i < vb )
    {
        const char c = src[i];
        if( c == '\n' )
        {
            ++newlines;
            ++i;
            continue;
        }
        if( c == '"' || c == '\'' )                    // string / char literal: skip to the unescaped close
        {
            const char q = c;
            ++i;
            while( i < vb && src[i] != q )
            {
                if( src[i] == '\n' )
                {
                    ++newlines;
                }
                i += ( src[i] == '\\' && i + 1 < vb ) ? 2u : 1u;
            }
            ++i;
            continue;
        }
        if( !( isIdent( c ) && !( c >= '0' && c <= '9' ) ) )
        {
            ++i;
            continue;
        }
        // an identifier starts here. `#ident` / `##ident` is a stringize/paste operand — synthetic, skip.
        const uint32_t idStart = i;
        const bool     pasted  = idStart > va && src[ idStart - 1 ] == '#';
        while( i < vb && isIdent( src[i] ) )
        {
            ++i;
        }
        const std::string_view word = src.substr( idStart, i - idStart );
        // lookahead across whitespace + `\`-newline continuations (and a C++ template argument list) for the call-shaped `(`. j only PEEKS —
        // the main scan resumes at i (the identifier end), so a peeked-over '\n' is still line-counted there.
        if( pasted || macroBodyKeyword( word ) || isParam( word ) || word == macroName )
        {
            continue;   // a known non-callee, judged before the lookahead so a capped template scan discloses only a possible call
        }
        const uint32_t j = macroCallParenAt( src, i, vb, lang, word, shortfall );
        if( j >= vb || src[j] != '(' )
        {
            continue;   // not a call shape — resume the scan at the byte after the identifier
        }
        RawRef r;
        r.fileId    = fileId;
        r.startByte = idStart;                                   // real byte position → span-attributed to the macro symbol
        r.line      = baseRow + newlines + 1;                    // 1-based physical line of the identifier
        r.lang      = lang;
        r.role      = RefRole::Call;                             // a real call once expanded; target resolved by name like any call
        r.name      = std::string( word );
        refs.push_back( std::move( r ) );
    }
}

// Capture base classes for the inheritance/Lego view: walk a class node's base clause and emit an
// inherit RawRef per base (derived → base). startByte sits inside the class header, so the enclosing
// attribution assigns fromSymbol = the derived class. Languages with basesAsCaptures set (C++, Python, TypeScript,
// JavaScript, Java, Ruby, PHP, Kotlin; langfacts.h) read their clauses in tags.scm instead, so this walk serves Swift and C#.
// C++ still uses it for template specializations (captureSpecializationHeader, ingest_names.h).
// Lua is deliberately absent. Its inheritance idiom is
// `setmetatable( Derived, { __index = Base } )`, an ordinary runtime call over an ordinary table, so there
// is no syntax to read and a Lua corpus correctly reports no inheritance edges at all.
//
// The base type can sit at one of two depths under the class node (measured against the vendored grammars):
//   DIRECT  — a type node is an immediate child of the clause:
//               C++ base_class_clause → type_identifier ; Swift inheritance_specifier → user_type ;
//               Java superclass → type_identifier ;
//               C# base_list → identifier/generic_name/qualified_name (`class Foo : Base, IBar`) ;
//   WRAPPED — the clause holds a wrapper that in turn holds the type node(s):
//               Java super_interfaces → type_list → type_identifier
//               C# base_list → primary_constructor_base_type → (its `type` field child) — a record's
//               base with constructor args (`record Foo(int X) : Base(X)`)
// So after matching a clause we scan its children for type nodes AND recurse one level into any wrapper
// child, collecting type nodes at both depths. Rust's `impl Trait for T` is a SIBLING of T, not a clause of it, so it
// does not come through here: queries/rust/tags.scm captures it as @reference.base with @implementor (slice 4d, #489; Swift's
// `extension T: P` likewise, #1126, its class_declaration being no @definition),
// read by emitCapturedImplBase below through the same emitBaseRef.
void captureBases( TSNode classNode, std::uint32_t fileId, Lang lang, std::string_view src, std::vector<RawRef>& refs )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/relations: base classes of one class" );
    // O(children) at all three levels. These child lists LOOK grammar-bounded — a class node's clauses, a
    // clause's base types — and the earlier class-3 reasoning said so, but EXTRAS refute it: a comment run
    // between two base types is spliced straight into the clause's own child array (src/infra/tschildren.h),
    // and 16 000 of them measured 118× the same file with the flood outside the clause
    // (test/childwalkscalecheck.sh, arm B10). Each level owns its cursor — the loops nest.
    ChildCursor classCursor( classNode );
    forEachChild( classNode, classCursor.cur, [ & ]( TSNode clause )
    {
        const char* ct = ts_node_type( clause );
        const bool   isClause =    kindIs( ct, "base_class_clause" )     // C++    : public Base
                                || kindIs( ct, "superclass" )            // Java   extends Base
                                || kindIs( ct, "super_interfaces" )      // Java   implements I, J   (wraps type_list)
                                || kindIs( ct, "inheritance_specifier" ) // Swift  : Protocol
                                || kindIs( ct, "base_list" );            // C#     : Base, IBar
        if( !isClause )
        {
            return true;
        }

        ChildCursor clauseCursor( clause );
        forEachChild( clause, clauseCursor.cur, [ & ]( TSNode bn )
        {
            const char* bt = ts_node_type( bn );
            if( isBaseTypeNode( bt ) )                 // DIRECT: type node right under the clause
            {
                emitBaseRef( bn, fileId, lang, src, refs, classNode );
                return true;
            }
            // WRAPPED: descend ONE level into a wrapper (Java type_list / C# primary_constructor_base_type)
            // and emit each type node it holds; anything else in it names nothing. One level is enough for every
            // measured grammar shape. TypeScript's and JavaScript's bases (`implements ns.IFoo`, `extends ns.Base`)
            // were read here too; they are @reference.base captures now (#446 round 4).
            ChildCursor wrapCursor( bn );
            forEachChild( bn, wrapCursor.cur, [ & ]( TSNode wn )
            {
                if( isBaseTypeNode( ts_node_type( wn ) ) )
                {
                    emitBaseRef( wn, fileId, lang, src, refs, classNode );
                }
                return true;
            } );
            return true;
        } );
        return true;
    } );
}

// Swift: a written type path as dotted segments, generic arguments and whitespace dropped (emitCapturedImplBase below; ingest_names.h
// swiftTypeOwnerPathOf) — `Foundation.PredicateExpressions`,
// `Array<Int>` → `Array`. A user_type's segments are its type_identifier children (a type_arguments child holds its own).
inline std::string swiftWrittenTypePath( TSNode userType, std::string_view src )
{
    std::string out;
    ChildCursor cursor( userType );
    forEachNamedChild( userType, cursor.cur, [ & ]( TSNode seg )
    {
        if( kindIs( ts_node_type( seg ), "type_identifier" ) )
        {
            out.append( out.empty() ? "" : "." ).append( nodeTextOf( seg, src ) );
        }
        return true;
    } );
    return out;
}

// #1153 review: the type a base is written for when parse recovery folded several declarations into `self`. An interface file's
// bodyless members can merge `extension P384.PublicKey : A { … }` and the next `extension P521.PrivateKey : B { … }` into one
// declaration named by the first type, B's own header surviving in an ERROR child before B as a user_type whose first segment is
// the keyword (`extension`, `P521`, `KeyAgreement`, `PrivateKey`). The last such user_type between the declaration's name and the
// base is then B's type; with none, `typeNode` (the declaration's own name) stands. Only a base written after the name can be
// affected (Rust's `impl Trait for Type` writes the trait first).
inline bool startsWithExtensionWord( TSNode userType, std::string_view src )
{
    const TSNode first = ts_node_named_child_count( userType ) > 1 ? ts_node_named_child( userType, 0 ) : TSNode{};
    return !ts_node_is_null( first ) && nodeTextOf( first, src ) == "extension";
}
inline TSNode recoveredImplementorOf( TSNode self, TSNode typeNode, TSNode traitNode, std::string_view src )
{
    if( ts_node_is_null( self ) || !ts_node_has_error( self ) )
    {
        return typeNode;
    }
    const std::uint32_t from = ts_node_end_byte( typeNode ), to = ts_node_start_byte( traitNode );
    TSNode              found = typeNode;
    ChildCursor         cursor( self );
    forEachChild( self, cursor.cur, [ & ]( TSNode c )
    {
        if( ts_node_is_error( c ) && ts_node_start_byte( c ) >= from && ts_node_start_byte( c ) < to )
        {
            ChildCursor inner( c );
            forEachNamedChild( c, inner.cur, [ & ]( TSNode tok )
            {
                found = kindIs( ts_node_type( tok ), "user_type" ) && startsWithExtensionWord( tok, src ) ? tok : found;
                return true;
            } );
        }
        return ts_node_start_byte( c ) < to;
    } );
    return found;
}

// Rust `impl Trait for Type` (family 4, slice 4d, #489): the base relation a queries/rust/tags.scm @reference.base match
// names, read here when the match also carries the @implementor capture (ingest_sidecap.h specialReferenceFate). The impl
// is a SIBLING of `struct Type;`, not a child of it, so the inherit reference cannot name its derived type by byte span
// the way a class's own base clause does: emitBaseRef mints the trait's reference (name = the trait's final segment, at
// the trait's start), and the derived type's final segment rides `qualifier`, which buildGraph resolves by name. A
// qualified trait (`render::Renderer`) also keeps its path as written, generic arguments dropped and whitespace removed,
// in memberPath (model.h; graph.h provenBasesOf reads it like a written type at the impl); a bare trait keeps "".
// Both spans must be non-empty, as they had to be for the visitor this replaced: a zero-width MISSING `type:` (or trait)
// emits nothing. emitBaseRef's `lang != Ruby && != Rust` guard keeps baseBind / memberRoot empty for this reference.
//
// Language-neutral: the capture's presence selects this reader (ingest_sidecap.h emitCapturedBase), and the member separator that
// marks a qualified base is LangFacts::memberSeparator. Swift's `extension Type: Protocol` (#1126) is the second emitter. `self` is
// the declaration whose header writes the base (emitBaseRef): the impl or extension node.
inline void emitCapturedImplBase( TSNode traitNode, TSNode capturedType, TSNode self, std::uint32_t fileId, Lang lang, std::string_view src,
                                  std::vector<RawRef>& refs )
{
    const TSNode        typeNode = recoveredImplementorOf( self, capturedType, traitNode, src );
    const std::uint32_t da = ts_node_start_byte( typeNode ), db = ts_node_end_byte( typeNode );
    if( da >= db || db > src.size() )
    {
        return;
    }
    const std::size_t before = refs.size();
    emitBaseRef( traitNode, fileId, lang, src, refs, self );   // refuses an empty or out-of-range trait span itself
    if( refs.size() == before )
    {
        return;
    }
    RawRef& r   = refs.back();
    r.qualifier = finalSegment( src.substr( da, db - da ) );   // the DERIVED type name (Car/Bike) — resolved by name in buildGraph
    // #1153 review: Swift keeps the extended type's written path when it is qualified (`Right.Item`, `Swift.Range`), which
    // graph.h siblingPathAdmits matches against each candidate's declared owner (LangFacts::implementorWrittenPath); Rust keeps none
    if( langFacts( lang ).implementorWrittenPath && kindIs( ts_node_type( typeNode ), "user_type" ) && ts_node_named_child_count( typeNode ) > 1 )
    {
        const std::string path = swiftWrittenTypePath( typeNode, src );
        const std::size_t dot  = path.find( '.' );   // a recovered header's `extension` word is no segment
        r.setMemberVia( dot != std::string::npos && startsWithExtensionWord( typeNode, src ) ? std::string_view( path ).substr( dot + 1 ) : std::string_view( path ) );
    }
    // lane L6: the trait's path as written when qualified (`render::Renderer`; generic arguments dropped), which graph.h's
    // base evidence resolves like a written type at the impl (provenBasesOf); "" for a bare trait name (model.h memberPath)
    const std::uint32_t    ta      = ts_node_start_byte( traitNode ), tb = ts_node_end_byte( traitNode );
    const std::string_view written = src.substr( ta, tb - ta );
    const std::string_view path    = written.substr( 0, std::min( written.find( '<' ), written.size() ) );
    if( path.find( langFacts( lang ).memberSeparator ) != std::string_view::npos )
    {
        std::string spelled( path );
        std::erase_if( spelled, []( char ch ) { return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r'; } );
        r.setMemberPath( spelled );
    }
}

// the namespace a member's type was written in — `std` for `std::string name_;` — or "" for an unqualified type, a
// global `::Foo` and a class-template scope (`Outer<int>::Inner`, no namespace). captureFields reads only the two-
// segment spelling (a type_identifier directly under the qualified_identifier), so this is ONE segment; a class scope
// `Outer::Inner` parses the same way and records `Outer`. Its readers act on `std` alone (resolve.h fieldTypeWrittenInStd):
// no in-repo class IS a std:: type, so Rule 2b records no type for the field and the HAS-A edges draw none (kParserVer 99).
inline std::string_view writtenTypeNamespace( TSNode typeNode, std::string_view src ) noexcept
{
    if( !kindIs( ts_node_type( typeNode ), "qualified_identifier" ) )
    {
        return {};
    }
    const TSNode scope = fieldChild( typeNode, NodeField::Scope );
    return ( !ts_node_is_null( scope ) && kindIs( ts_node_type( scope ), "namespace_identifier" ) ) ? nodeTextOf( scope, src ) : std::string_view{};
}

// the class NAME a type specifier denotes by itself — its final segment with template arguments dropped: `IRBuilder<F, I>`
// and `llvm::IRBuilder<F>` → IRBuilder, `ir::QBase` → QBase, `struct Node` → Node. "" for every specifier that names no class
// on its own: a primitive, `auto`, `decltype( … )`, a dependent `typename T::X`, an enum, an anonymous struct. Also Go's
// `pkg.T` (qualified_type, a Go-only kind: ingest_valuerefs.h goValueSlot reads a composite literal's type through this).
inline std::string_view aliasTargetName( TSNode spec, std::string_view src ) noexcept
{
    for( int guard = 0; guard < 16 && !ts_node_is_null( spec ); ++guard )
    {
        const char* kind = ts_node_type( spec );
        if( kindIs( kind, "type_identifier" ) )
        {
            return nodeTextOf( spec, src );
        }
        if( !kindIs( kind, "qualified_identifier" ) && !kindIs( kind, "template_type" ) && !kindIs( kind, "qualified_type" )
            && !kindIs( kind, "struct_specifier" ) && !kindIs( kind, "class_specifier" ) && !kindIs( kind, "union_specifier" ) )
        {
            return {};
        }
        spec = fieldChild( spec, NodeField::Name );
    }
    return {};
}

// captureTypeAlias's arm on the shared side stream (ingest_sidecap.h streamSideCaptures). Records collect in `out` and join `refs`
// after the walk, so during it `refs` keeps at most one writer per file (EMISSION ORDER there: value-uses on C++).
struct TypeAliasCtx
{
    std::uint32_t       fileId = 0;
    Lang                lang {};
    std::string_view    src;
    std::vector<RawRef> out;
};

// the {type specifier, alias name} a PLAIN alias node declares; a null specifier when the node is no alias of a class itself. A
// typedef's names are its plain declarators — it can declare several (`typedef Foo A, *PA;` aliases Foo as A only) — so its name
// node is null and captureTypeAlias walks them.
inline std::pair<TSNode, TSNode> aliasSpecifierAndName( TSNode n, const char* t ) noexcept
{
    if( kindIs( t, "type_definition" ) )
    {
        return { fieldChild( n, NodeField::Type ), TSNode{} };
    }
    if( !kindIs( t, "alias_declaration" ) )
    {
        return {};
    }
    const TSNode descriptor = fieldChild( n, NodeField::Type );
    if( ts_node_is_null( descriptor ) || !ts_node_is_null( fieldChild( descriptor, NodeField::Declarator ) ) )
    {
        return {};   // `using P = Foo*;` / `using F = void( int );` — not the class itself
    }
    return { fieldChild( descriptor, NodeField::Type ), fieldChild( n, NodeField::Name ) };
}

// true ⇒ `n` sits in a function body or a lambda — or deeper than the side stream's own cap, where its enclosure is unknown
inline bool insideFunctionBody( TSNode n ) noexcept
{
    TSNode parent = parentOf( n );
    for( int depth = 0; !ts_node_is_null( parent ); ++depth, parent = parentOf( parent ) )
    {
        const char* pt = ts_node_type( parent );
        if( depth >= 256 || kindIs( pt, "compound_statement" ) || kindIs( pt, "function_definition" ) || kindIs( pt, "lambda_expression" ) )
        {
            return true;
        }
    }
    return false;
}

// The whole written text of a type written `std::<container><…>` for a standard container whose element access yields a template
// argument (externalnames.h cppStdElementArgIndex: `std::map<std::string, EvalString, Less>`, `std::vector<ns::Item>`); "" for
// every other type, a global `::std::…` included (writtenTypeNamespace reads two segments). graph.h stdElementType
// reads the argument out of it (parser version 165).
// The template_type node of a type written `std::NAME< … >` — two segments, so a global `::std::…` is not read
// (writtenTypeNamespace) — else a null node.
inline TSNode stdTemplateTypeOf( TSNode typeNode, std::string_view src ) noexcept
{
    const TSNode tmpl = ( !ts_node_is_null( typeNode ) && writtenTypeNamespace( typeNode, src ) == "std" ) ? fieldChild( typeNode, NodeField::Name ) : TSNode{};
    return !ts_node_is_null( tmpl ) && kindIs( ts_node_type( tmpl ), "template_type" ) ? tmpl : TSNode{};
}

inline std::string_view stdElementContainerText( TSNode typeNode, std::string_view src ) noexcept
{
    const TSNode tmpl = stdTemplateTypeOf( typeNode, src );
    if( ts_node_is_null( tmpl ) )
    {
        return {};
    }
    return externalnames::cppStdElementArgIndex( nodeFieldText( tmpl, NodeField::Name, src ) ) < 0 ? std::string_view{} : nodeTextOf( typeNode, src );
}

// The template's name of a type written `std::NAME< … >` (stdTemplateTypeOf), NAME a row of externalnames.h kCppStdReceiverTypes;
// "" for every other type.
inline std::string_view stdReceiverTemplateName( TSNode typeNode, std::string_view src ) noexcept
{
    const TSNode           tmpl = stdTemplateTypeOf( typeNode, src );
    const std::string_view name = ts_node_is_null( tmpl ) ? std::string_view{} : nodeFieldText( tmpl, NodeField::Name, src );
    return externalnames::inSortedTable( externalnames::kCppStdReceiverTypes, name ) ? name : std::string_view{};
}

// The std smart pointers whose `->` reaches their FIRST template argument. No other template is read through: an in-repo
// Holder<T> or util::Box<T> may overload `->` onto anything, std::weak_ptr has no `->`, and std::auto_ptr left in C++17.
inline constexpr std::array<std::string_view, 2> kStdSmartPointers{ "unique_ptr", "shared_ptr" };

// The pointee of a member type written `std::unique_ptr<T>` / `std::shared_ptr<T>`, spelled the way a compose ref spells a type:
// T's final segment and the namespace T was written in (`std` for `std::unique_ptr<std::string>`, which the readers refuse like
// any std type). An empty name for every other type — including a global `::std::…`, which the two-segment capture does not read
// (see writtenTypeNamespace) — and when T is not a plain type: `Widget`, `const gfx::Widget` and `Gen<int>` are; `Widget[]` (it
// has no `->`), `int`, an expression, a comment and a qualified template are not.
struct WrittenPointee
{
    std::string_view name;
    std::string_view qualifier;
};

inline WrittenPointee stdSmartPointee( TSNode typeNode, std::string_view src ) noexcept
{
    const TSNode tmpl = writtenTypeNamespace( typeNode, src ) == "std" ? fieldChild( typeNode, NodeField::Name ) : TSNode{};
    if( ts_node_is_null( tmpl ) || !kindIs( ts_node_type( tmpl ), "template_type" ) )
    {
        return {};
    }
    const std::string_view tmplName = nodeFieldText( tmpl, NodeField::Name, src );
    if( std::find( kStdSmartPointers.begin(), kStdSmartPointers.end(), tmplName ) == kStdSmartPointers.end() )
    {
        return {};
    }
    const TSNode args  = fieldChild( tmpl, NodeField::Arguments );
    const TSNode first = ( ts_node_is_null( args ) || ts_node_named_child_count( args ) == 0 ) ? TSNode{} : ts_node_named_child( args, 0 );
    if( ts_node_is_null( first ) || !kindIs( ts_node_type( first ), "type_descriptor" ) || !ts_node_is_null( fieldChild( first, NodeField::Declarator ) ) )
    {
        return {};
    }
    const TSNode      type = fieldChild( first, NodeField::Type );
    const char* const kind = ts_node_is_null( type ) ? "" : ts_node_type( type );
    if( kindIs( kind, "type_identifier" ) )
    {
        return { nodeTextOf( type, src ), {} };
    }
    if( kindIs( kind, "template_type" ) )
    {
        return { nodeFieldText( type, NodeField::Name, src ), {} };
    }
    const TSNode name = kindIs( kind, "qualified_identifier" ) ? fieldChild( type, NodeField::Name ) : TSNode{};
    if( !ts_node_is_null( name ) && kindIs( ts_node_type( name ), "type_identifier" ) )
    {
        return { nodeTextOf( name, src ), writtenTypeNamespace( type, src ) };
    }
    return {};
}

// The text of a class-like node's name with a template-id's arguments cut (`Box<T>` → Box); "" for an anonymous one.
inline std::string cppClassNameText( TSNode classNode, std::string_view src )
{
    const TSNode name = fieldChild( classNode, NodeField::Name );
    std::string  text = ts_node_is_null( name ) ? std::string() : std::string( nodeTextOf( name, src ) );
    text.resize( std::min( text.find( '<' ), text.size() ) );
    return text;
}

// The lexical scope `node` is declared in, as model.h kAnonScopeElement documents it (memberRoot of an alias / member record).
inline std::string cppScopePath( TSNode node, std::string_view src )
{
    std::vector<std::string> innerFirst;
    int                      guard = 0;
    for( TSNode up = parentOf( node ); !ts_node_is_null( up ) && guard < 128; up = parentOf( up ), ++guard )
    {
        const char* t = ts_node_type( up );
        if( kindIs( t, "function_definition" ) || kindIs( t, "compound_statement" ) || kindIs( t, "lambda_expression" ) )
        {
            return std::string( kLocalScope );
        }
        if( kindIs( t, "namespace_definition" ) )
        {
            const bool isInline = ts_node_child_count( up ) > 0 && kindIs( ts_node_type( ts_node_child( up, 0 ) ), "inline" );
            const TSNode name   = fieldChild( up, NodeField::Name );
            if( !isInline )
            {
                innerFirst.push_back( ts_node_is_null( name ) ? std::string( kAnonScopeElement ) : std::string( nodeTextOf( name, src ) ) );
            }
        }
        else if( kindIs( t, "class_specifier" ) || kindIs( t, "struct_specifier" ) || kindIs( t, "union_specifier" ) )
        {
            if( const std::string name = cppClassNameText( up, src ); !name.empty() )
            {
                innerFirst.push_back( "#" + name );   // an anonymous struct's members belong to the class around it
            }
        }
    }
    std::string path;
    for( auto it = innerFirst.rbegin(); it != innerFirst.rend(); ++it )
    {
        path.append( path.empty() ? "" : "::" ).append( *it );
    }
    return path;
}

inline std::vector<std::string> enclosingTemplateParameterNames( TSNode classNode, std::string_view src );   // below (one translation unit)

// one alias record: `aliasNode` names `target`, the class `spec` spells (see captureTypeAlias for the record's fields)
inline void emitTypeAlias( TypeAliasCtx& cx, TSNode aliasNode, TSNode spec, std::string_view target )
{
    const std::string_view alias = nodeTextOf( aliasNode, cx.src );
    if( alias.empty() || alias == target )
    {
        return;   // a self-alias (`typedef struct Node Node;`) adds nothing to walk
    }
    RawRef r;
    r.fileId     = cx.fileId;
    r.startByte  = ts_node_start_byte( aliasNode );
    r.line       = ts_node_start_point( aliasNode ).row + 1;
    r.lang       = cx.lang;
    r.isCompose  = true;
    r.setComposeRel( "alias" );
    r.name       = target;
    r.recvVar    = alias;
    r.qualifier  = writtenTypeNamespace( spec, cx.src );
    r.setMemberPath( stdElementContainerText( spec, cx.src ) );   // `typedef std::map<K, V> Bindings;`: the text its element type is read from
    if( langFacts( cx.lang ).aliasPeelsSmartPointer )
    {
        // lane iface-peel: `using FilterSharedPtr = std::shared_ptr<Filter>;` — the pointee `->` reaches (memberCtor) and the
        // namespace it was written in (memberVia; `std` is refused by the reader), beside the unchanged `shared_ptr` target
        // every other reader keeps reading (graph.h buildFieldNarrowTables is the one reader of the pair)
        if( const WrittenPointee pointee = stdSmartPointee( spec, cx.src ); !pointee.name.empty() )
        {
            // CR (review 5712563408, ingest_relations.h:1309): `template <class Handler> struct S { using HPtr = std::shared_ptr<Handler>; }`
            // names the PARAMETER, never an in-tree class `Handler`: no pointee is recorded (the member keeps its base reading)
            const std::vector<std::string> params = enclosingTemplateParameterNames( aliasNode, cx.src );
            if( pointee.qualifier.empty() && std::ranges::find( params, std::string( pointee.name ) ) != params.end() )
            {
                r.setMemberCtor( std::string_view() );
            }
            else
            {
                r.setMemberCtor( pointee.name );
                r.setMemberVia( pointee.qualifier );
            }
        }
        r.memberRoot = cppScopePath( aliasNode, cx.src );   // fix round 1: the lexical scope the alias is declared in (its target is looked up there)
    }
    cx.out.push_back( std::move( r ) );
}

#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
// SystemVerilog TYPE ALIAS → the class it names (LangFacts::typeDeclarationAliases), the same record captureTypeAlias writes for
// C/C++: `typedef tbase #(int) tbase_t; class tchild extends tbase_t;` walks tchild -> tbase_t -> tbase (resolve.h
// addTypeAliasBases), so `super.m()` in tchild reaches tbase::m instead of reading the base as out of tree (test/svsupercheck.sh
// arm F). A type_declaration whose data_type is ONE class_type or one bare name records, and its target is the class_type's LAST
// simple_identifier (`pkg::Base #(T)` -> Base, `Outer #(T)::Inner` -> Inner) — the rule tags.scm's `extends` capture uses. An
// unpacked dimension (`typedef Base arr_t [4];`), any other data type (enum, struct, logic [3:0]), a forward `typedef class C;`
// and a typedef inside a function or task body (the name graph has no scopes to keep it local) record nothing.
// true => `n` sits in a function or task body (SystemVerilog), where a typedef is local to it. The nearest function or task body,
// or the nearest scope that holds items (a class, package, module, interface, program, or the file), decides. An ancestor chain
// longer than ancestorWhere's 64 levels with neither in it answers true: an unsure typedef records nothing rather than entering
// the global alias graph (CodeRabbit on #1225: the first cut answered false past 64 hops).
inline bool svInsideSubroutine( TSNode n )
{
    const TSNode scope = ancestorOfKind( n, { "function_body_declaration", "task_body_declaration", "class_declaration", "package_declaration",
                                             "module_declaration", "interface_declaration", "program_declaration", "source_file" } );
    return ts_node_is_null( scope ) || kindIs( ts_node_type( scope ), "function_body_declaration" ) || kindIs( ts_node_type( scope ), "task_body_declaration" );
}

// The class a typedef's data_type names: its one class_type's LAST simple_identifier, or its one bare name; null otherwise.
// Cursor scans (src/infra/tschildren.h): comments are named children, so an indexed loop over a comment flood is quadratic.
inline TSNode svAliasTargetName( TSNode dataType )   // A4-F25: NOT noexcept — the cursor allocates
{
    if( ts_node_named_child_count( dataType ) != 1 )
    {
        return TSNode {};
    }
    const TSNode only = ts_node_named_child( dataType, 0 );
    if( kindIs( ts_node_type( only ), "simple_identifier" ) )
    {
        return only;
    }
    TSNode last {};
    if( kindIs( ts_node_type( only ), "class_type" ) )
    {
        ChildCursor cursor( only );
        forEachNamedChild( only, cursor.cur, [ & ]( TSNode c )
        {
            if( kindIs( ts_node_type( c ), "simple_identifier" ) )
            {
                last = c;
            }
            return true;
        } );
    }
    return last;
}

// A type_declaration's {alias name, target name} nodes: its data_type, then the simple_identifier the type_name field holds,
// with nothing named after it (an unpacked dimension: an array alias) — both null when the typedef is no plain class alias.
inline std::pair<TSNode, TSNode> svTypedefAliasAndTarget( TSNode n )   // A4-F25: NOT noexcept — the cursor allocates
{
    TSNode      dataType {};
    TSNode      aliasNode {};
    bool        arrayAlias = false;
    ChildCursor cursor( n );
    forEachNamedChild( n, cursor.cur, [ & ]( TSNode c )
    {
        const std::string_view ct = ts_node_type( c );
        if( ct.ends_with( "_comment" ) )
        {
            return true;   // block_comment / one_line_comment, the grammar's two comment kinds
        }
        if( !ts_node_is_null( aliasNode ) )
        {
            arrayAlias = true;   // an unpacked dimension after the name
            return false;
        }
        if( ts_node_is_null( dataType ) && ct == "data_type" )
        {
            dataType = c;
        }
        else if( !ts_node_is_null( dataType ) && ct == "simple_identifier" )
        {
            aliasNode = c;
        }
        return true;
    } );
    if( arrayAlias )
    {
        return {};
    }
    const TSNode target = ts_node_is_null( aliasNode ) ? TSNode {} : svAliasTargetName( dataType );
    return ts_node_is_null( target ) ? std::pair<TSNode, TSNode> {} : std::pair { aliasNode, target };
}

// SystemVerilog DEPENDENT BASE (LangFacts::typeParameterBaseDropped): is `nameNode`, the base tags.scm captured from a class's
// `extends` clause, written unqualified as one of that class's own type parameters (`class C #(type T = B) extends T`)? Then it
// names no class, even one called T elsewhere in the tree: the base is whatever T is bound to at each specialization. The C++
// counterpart is baseNamesTemplateParameter (ingest_names.h), which reads `template <…>` lists only.
inline bool svBaseNamesTypeParameter( TSNode classDecl, TSNode nameNode, std::string_view src )   // A4-F25: NOT noexcept — cursors allocate
{
    if( ts_node_is_null( classDecl ) || !ts_node_is_null( ts_node_prev_named_sibling( nameNode ) ) )
    {
        return false;   // `extends pkg::T`: a qualified name is a class
    }
    const std::string_view base   = nodeTextOf( nameNode, src );
    const TSNode           params = firstChildOfKind( classDecl, true, { "parameter_port_list" } );
    if( base.empty() || ts_node_is_null( params ) )
    {
        return false;
    }
    // parameter_port_list > parameter_port_declaration > [parameter_declaration >] type_parameter_declaration > list_of_type_assignments
    // > type_assignment: four levels for `#(type T = B)`, five for `#(parameter type T = B)`
    return anyChildBelow( params, 5, true, [ & ]( TSNode c )
    {
        return kindIs( ts_node_type( c ), "type_assignment" ) && ts_node_named_child_count( c ) > 0
            && nodeTextOf( ts_node_named_child( c, 0 ), src ) == base;   // `type T = B`: the assignment's first name is the parameter
    } );
}

inline void svCaptureTypeAlias( TypeAliasCtx& cx, TSNode n, const char* t )
{
    if( !kindIs( t, "type_declaration" ) || svInsideSubroutine( n ) )
    {
        return;
    }
    const auto [ aliasNode, target ] = svTypedefAliasAndTarget( n );
    if( ts_node_is_null( aliasNode ) )
    {
        return;
    }
    const std::string_view alias = nodeTextOf( aliasNode, cx.src );
    const std::string_view name  = nodeTextOf( target, cx.src );
    if( alias.empty() || name.empty() || alias == name )
    {
        return;
    }
    RawRef r;
    r.fileId    = cx.fileId;
    r.startByte = ts_node_start_byte( aliasNode );
    r.line      = ts_node_start_point( aliasNode ).row + 1;
    r.lang      = cx.lang;
    r.isCompose = true;
    r.setComposeRel( "alias" );
    r.name      = name;
    r.recvVar   = alias;
    cx.out.push_back( std::move( r ) );
}
#endif

// C/C++/ObjC TYPE ALIAS → the class it names, for the resolver's inheritance NAME graph (resolve.h addTypeAliasBases). An alias
// declares no class, so a base walk keyed by class names dead-ended at one: `class CGBuilderTy : public CGBuilderBaseTy` with
// `typedef llvm::IRBuilder<F, I> CGBuilderBaseTy;` stopped at CGBuilderBaseTy, and a member `CGBuilderTy Builder;` never reached
// IRBuilderBase::CreateCall (test/fieldnarrowcheck.sh arm t). Rides the compose record shape — cached field for field, so the blob
// format is unchanged — marked composeRel "alias" with an EMPTY fieldName, the one shape no member record has: `recvVar` = the
// alias, `name` = the target's class name, `qualifier` = the namespace the target was written in (a `std` target is refused by
// its reader), `memberPath` = the target's whole text when it is a std element container (stdElementContainerText, parser
// version 166; graph.h StdMemberGate's element receivers read it, nothing else does). Only a PLAIN alias of a named class records: a pointer/reference/array/function declarator, a target that names no
// class (aliasTargetName), a self-alias and an alias local to a function body (it types no member, and the name graph has no
// scopes to keep it local) record nothing.
inline void captureTypeAlias( TypeAliasCtx& cx, TSNode n, const char* t )
{
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    if( langFacts( cx.lang ).typeDeclarationAliases )
    {
        svCaptureTypeAlias( cx, n, t );
        return;
    }
#endif
    const auto [ spec, nameNode ] = aliasSpecifierAndName( n, t );
    const std::string_view target = aliasTargetName( spec, cx.src );
    if( target.empty() || insideFunctionBody( n ) )
    {
        return;
    }
    if( !ts_node_is_null( nameNode ) )
    {
        if( kindIs( ts_node_type( nameNode ), "type_identifier" ) )
        {
            emitTypeAlias( cx, nameNode, spec, target );
        }
        return;
    }
    ChildCursor cursor( n );
    forEachChild( n, cursor.cur, [ & ]( TSNode c )
    {
        const char* field = ts_tree_cursor_current_field_name( &cursor.cur );
        if( field != nullptr && kindIs( field, "declarator" ) && kindIs( ts_node_type( c ), "type_identifier" ) )
        {
            emitTypeAlias( cx, c, spec, target );
        }
        return true;
    } );
}

inline std::string cppTemplateParameterName( std::string_view text );   // ingest_names.h (included after this section; one translation unit)

// The names the `template <…>` declarations ENCLOSING a class declare as parameters (`template <class Handle, int N> class S`:
// Handle, N), innermost list first; empty for a class that is no template or nested in none. A member of the class that writes
// one of them as its type names the parameter, whatever alias of that spelling exists in the tree (captureFields marks it).
inline std::vector<std::string> enclosingTemplateParameterNames( TSNode classNode, std::string_view src )
{
    std::vector<std::string> names;
    int                      guard = 0;
    for( TSNode up = parentOf( classNode ); !ts_node_is_null( up ) && guard < 64; up = parentOf( up ), ++guard )
    {
        if( !kindIs( ts_node_type( up ), "template_declaration" ) )
        {
            continue;
        }
        const TSNode list = fieldChild( up, NodeField::Parameters );
        if( ts_node_is_null( list ) )
        {
            continue;
        }
        ChildCursor cursor( list );
        forEachChild( list, cursor.cur, [ & ]( TSNode p )
        {
            if( ts_node_is_named( p ) && !kindIs( ts_node_type( p ), "comment" ) )
            {
                names.push_back( cppTemplateParameterName( nodeTextOf( p, src ) ) );
            }
            return true;
        } );
    }
    return names;
}

// Lane ATOMIC-EDGE (#1117): a member written `std::NAME< … >` (stdReceiverTemplateName), neither a smart pointer nor an element
// container — `std::atomic<uint64_t> calls { 0 };`, `std::atomic<uint64_t> events[ 4 ];`, `std::optional<int> cached_;` — records
// its OWN std type, so graph.h StdWrittenReceiverRule can prove `calls.store( … )` / `events[ i ].store( … )` the standard
// library's member, never an in-tree namesake's. The "elem" record's shape: an EMPTY fieldName (Rule 2b's field tables never
// read it), qualifier `std` (no HAS-A edge), recvVar = the field, name = the template; composeRel kStdFieldRel, or
// kStdArrayFieldRel for a one-dimensional array of them. A pointer, a reference, a nested array and a second declarator record nothing
// (false).
// The "stdfield"-shaped compose record of member declaration `fdecl` (composeRel `rel`): an EMPTY fieldName, qualifier `std` (no
// HAS-A edge); the caller sets recvVar (the field) and name.
inline RawRef stdShapeFieldRef( TSNode fdecl, std::string_view rel, std::uint32_t fileId )
{
    RawRef r;
    r.fileId    = fileId;
    r.startByte = ts_node_start_byte( fdecl );
    r.lang      = Lang::Cpp;   // captureFields reads C++ alone
    r.isCompose = true;
    r.setComposeRel( rel );
    r.qualifier = "std";
    return r;
}

inline bool captureStdTemplateField( TSNode fdecl, std::string_view stdName, std::uint32_t fileId, std::string_view src, std::vector<RawRef>& refs )
{
    const TSNode      decl    = fieldChild( fdecl, NodeField::Declarator );
    const char* const kind    = ts_node_is_null( decl ) ? "" : ts_node_type( decl );
    const bool        isArray = kindIs( kind, "array_declarator" );
    const TSNode      field   = isArray ? fieldChild( decl, NodeField::Declarator ) : decl;
    if( ts_node_is_null( field ) || !kindIs( ts_node_type( field ), "field_identifier" ) )
    {
        return false;
    }
    RawRef r  = stdShapeFieldRef( fdecl, isArray ? kStdArrayFieldRel : kStdFieldRel, fileId );
    r.name    = std::string( stdName );
    r.recvVar = std::string( nodeTextOf( field, src ) );
    refs.push_back( std::move( r ) );
    return true;
}

// The member a field_declaration's declarator names, through array, pointer and reference declarators (`User events[ 4 ]`,
// `User* p`, `User& r`); "" for any other shape.
inline std::string_view cppFieldDeclName( TSNode decl, std::string_view src ) noexcept
{
    for( int hop = 0; hop < 4 && !ts_node_is_null( decl ); ++hop )
    {
        const char* const kind = ts_node_type( decl );
        if( kindIs( kind, "field_identifier" ) )
        {
            return nodeTextOf( decl, src );
        }
        const bool isRef = kindIs( kind, "reference_declarator" );
        if( !isRef && !kindIs( kind, "array_declarator" ) && !kindIs( kind, "pointer_declarator" ) )
        {
            return {};
        }
        const std::uint32_t named = ts_node_named_child_count( decl );
        decl = isRef ? ( named == 0 ? TSNode{} : ts_node_named_child( decl, named - 1 ) ) : fieldChild( decl, NodeField::Declarator );
    }
    return {};
}

// CodeRabbit (PR #1145): a member declaration no field table reads — an array of a non-std type, a member under `#if` — still
// declares its key, so it records model.h kRivalFieldRel (the "stdfield" shape, empty name): StdWrittenReceiverRule then proves no
// same-key std-template member std. Without it `b::R`'s `User events[ 4 ];` let `a::R`'s `std::atomic<int> events[ 4 ];` drop
// `events[ 0 ].store()`'s User::store candidate, and an `#else` branch's `User calls;` was invisible beside its `#if` std::atomic.
inline void captureRivalField( TSNode fdecl, std::uint32_t fileId, std::string_view src, std::vector<RawRef>& refs )
{
    if( const std::string_view field = cppFieldDeclName( fieldChild( fdecl, NodeField::Declarator ), src ); !field.empty() )
    {
        RawRef r  = stdShapeFieldRef( fdecl, kRivalFieldRel, fileId );   // qualifier std: the HAS-A edges draw none
        r.recvVar = std::string( field );
        refs.push_back( std::move( r ) );
    }
}

inline bool isPreprocBlock( const char* kind ) noexcept
{
    return kindIs( kind, "preproc_if" ) || kindIs( kind, "preproc_ifdef" ) || kindIs( kind, "preproc_else" ) || kindIs( kind, "preproc_elif" )
        || kindIs( kind, "preproc_elifdef" );
}

// The std-template members (captureStdTemplateField) a class body declares inside a conditional block — `#if PROFILE_PMC` around
// src/infra/profileScope.h's `std::atomic<uint64_t> events[ … ];`. captureFields reads the body's own children, so every other
// capture still skips such a member as before; this one record is read under the blocks, nested up to 8 deep. Every other member
// declared under them records a rival (captureRivalField), so a member declared in two branches as two types is refused by its
// reader (graph.h StdWrittenReceiverRule: "mixed"), and two std branches of one template still prove it.
inline void captureStdTemplateFieldsUnder( TSNode block, std::uint32_t fileId, std::string_view src, std::vector<RawRef>& refs, int depth = 0 )
{
    if( depth >= 8 )
    {
        return;
    }
    const std::uint32_t n = ts_node_named_child_count( block );
    for( std::uint32_t i = 0; i < n; ++i )
    {
        const TSNode      kid  = ts_node_named_child( block, i );
        const char* const kind = ts_node_type( kid );
        if( isPreprocBlock( kind ) )
        {
            captureStdTemplateFieldsUnder( kid, fileId, src, refs, depth + 1 );
        }
        else if( kindIs( kind, "field_declaration" ) )
        {
            const TSNode typeNode = fieldChild( kid, NodeField::Type );
            const std::string_view stdName = stdReceiverTemplateName( typeNode, src );
            if( stdName.empty() || !stdSmartPointee( typeNode, src ).name.empty() || !stdElementContainerText( typeNode, src ).empty()
                || !captureStdTemplateField( kid, stdName, fileId, src, refs ) )
            {
                captureRivalField( kid, fileId, src, refs );   // `#else  User calls;` beside `#if  std::atomic<int> calls;`
            }
        }
    }
}

// S5-E HAS-A composition edges: walk a class/struct node's field_declaration_list and emit a
// compose RawRef for each typed member variable whose type name matches a known class/struct name.
// Two sub-relations:
//   "creates" — the member is stored BY VALUE (SpherePool m_pool;) — the owner constructs it inline.
//   "uses"    — the member is a REFERENCE or POINTER (SoundEngine& m_sound; Foo* p;) — injected dep.
// These edges carry isCompose=true and are NEVER inserted into the call graph CSR; they live only in
// Graph::composeEdges for the <compose> block in --for and --around. C++ only (priority per PLAN).
// The name is the type's final segment and the qualifier the NAMESPACE it was written in (writtenTypeNamespace):
// the same (name, immediate qualifier) pair a call ref carries, so `std::string name_;` is `string` in `std`. A std smart
// pointer records its POINTEE with viaArrow set: `std::unique_ptr<Widget> w_;` is `Widget`, which `w_->m()` reaches and
// `w_.m()` does not (kParserVer 113). Every other qualified template (`std::vector<Widget> v_;`) still records nothing.
void captureFields( TSNode classNode, std::uint32_t fileId, Lang lang, std::string_view src, std::vector<RawRef>& refs )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/relations: fields of one class" );
    if( lang != Lang::Cpp )
    {
        return; // C++ only for S5-E; extend for Python/TS later
    }
    const std::vector<std::string> templateParams = enclosingTemplateParameterNames( classNode, src );
    std::string                    classScope     = cppScopePath( classNode, src );   // the members' scope: the class's own, then the class
    if( classScope != kLocalScope )
    {
        if( const std::string className = cppClassNameText( classNode, src ); !className.empty() )
        {
            classScope.append( classScope.empty() ? "#" : "::#" ).append( className );
        }
    }

    ChildCursor         cursor( classNode );
    std::vector<TSNode> kids;       kids.reserve( 32 );
    std::vector<TSNode> fieldKids;                       // the body's member list — width is file-controlled (comments!)
    collectChildren( classNode, cursor.cur, kids );
    for( const TSNode child : kids )
    {
        const char* ct = ts_node_type( child );

        // C++ class body is under field_declaration_list
        if( !kindIs( ct, "field_declaration_list" ) )
        {
            continue;
        }

        collectChildren( child, cursor.cur, fieldKids );
        for( const TSNode fdecl : fieldKids )
        {
            if( isPreprocBlock( ts_node_type( fdecl ) ) )
            {
                captureStdTemplateFieldsUnder( fdecl, fileId, src, refs );   // `#if PROFILE_PMC … std::atomic<uint64_t> events[ N ]; #endif`
                continue;
            }
            if( !kindIs( ts_node_type( fdecl ), "field_declaration" ) )
            {
                continue;
            }

            // The "type" field of a field_declaration. We look for:
            //   type_identifier — a plain class name (SpherePool)
            //   type_descriptor — a reference/pointer type containing a type_identifier
            // We consider type_identifier directly under type= as the declared type.
            const TSNode typeNode = fieldChild( fdecl, NodeField::Type );
            if( ts_node_is_null( typeNode ) )
            {
                continue;
            }

            const char* tnType = ts_node_type( typeNode );

            // Determine the type name and whether this is a reference/pointer (uses) or value (creates).
            std::string    typeName;
            bool           isRefOrPtr = false;   // reference (&) or pointer (*) → "uses"; else "creates"
            WrittenPointee pointee;              // `std::unique_ptr<Widget>` / `std::shared_ptr<Widget>`: Widget

            if( kindIs( tnType, "type_identifier" ) )
            {
                // `SpherePool m_pool;` — plain value member
                const uint32_t ta = ts_node_start_byte( typeNode ), tb = ts_node_end_byte( typeNode );
                if( ta >= tb || tb > src.size() )
                {
                    continue;
                }
                typeName = std::string( src.substr( ta, tb - ta ) );
                isRefOrPtr = false;
            }
            else if(    kindIs( tnType, "reference_declarator" )
                     || kindIs( tnType, "pointer_declarator" ) )
            {
                // The grammar sometimes puts a reference/pointer declarator AT the type level when there
                // is no explicit separate type node. Look for an identifier child.
                // In practice tree-sitter-cpp puts the ref/ptr in the "declarator" field, not "type".
                // This branch covers unusual parses; the main path is via the declarator below.
                continue;
            }
            else if( pointee = stdSmartPointee( typeNode, src ); !pointee.name.empty() )
            {
                // `std::unique_ptr<Widget> w_;` records Widget, reached through `->` alone (arm p). Not the other std templates:
                // recording `std::vector<Widget> v_;` as a std type would only tombstone same-named classes' same-named members,
                // and on rocksdb and llvm-project that lost six correct narrows and refused no wrong one (2026-09-17).
                typeName = std::string( pointee.name );
            }
            else if( const std::string_view containerText = stdElementContainerText( typeNode, src ); !containerText.empty() )
            {
                // `std::map<std::string, Item> items_;` — an ELEMENT record (parser version 165), for StdMemberGate's element
                // receivers (`items_[ k ].empty()`, graph.h stdReceiverOf) alone: composeRel "elem" with an EMPTY fieldName, so
                // Rule 2b's field tables never read the container as the field's type (see the vector note above), qualifier
                // `std`, so the HAS-A edges draw none; recvVar = the field, name = the container, memberPath = its whole text.
                // A plain value member only. No other record ever came from such a field (the walk below finds no
                // type_identifier directly under a qualified template), so continuing keeps every other capture as it was.
                const TSNode elemDecl = fieldChild( fdecl, NodeField::Declarator );
                if( !ts_node_is_null( elemDecl ) && kindIs( ts_node_type( elemDecl ), "field_identifier" ) )
                {
                    RawRef r;
                    r.fileId     = fileId;
                    r.startByte  = ts_node_start_byte( fdecl );
                    r.lang       = lang;
                    r.isCompose  = true;
                    r.setComposeRel( "elem" );
                    r.name       = std::string( nodeFieldText( fieldChild( typeNode, NodeField::Name ), NodeField::Name, src ) );
                    r.qualifier  = "std";
                    r.recvVar    = std::string( nodeTextOf( elemDecl, src ) );
                    r.setMemberPath( std::string( containerText ) );
                    refs.push_back( std::move( r ) );
                }
                continue;
            }
            else if( const std::string_view stdName = stdReceiverTemplateName( typeNode, src ); !stdName.empty() )
            {
                captureStdTemplateField( fdecl, stdName, fileId, src, refs );
                continue;   // as for the element container above: no other record ever came from such a field
            }
            else
            {
                // Not a plain type_identifier type — could be template, qualified, etc.
                // Walk the type node's children looking for the innermost type_identifier.
                // O(children): a qualified_identifier `ns /*…*/ ::T` owns every comment between its tokens —
                // 16 000 of them measured 16x the identical flood after the field (childwalkscalecheck B14).
                // `cursor` is free here: the enclosing loops walk materialised vectors, not the cursor.
                bool found = false;
                forEachChild( typeNode, cursor.cur, [ & ]( TSNode tc3 )
                {
                    if( kindIs( ts_node_type( tc3 ), "type_identifier" ) )
                    {
                        const uint32_t ta = ts_node_start_byte( tc3 ), tb = ts_node_end_byte( tc3 );
                        if( ta < tb && tb <= src.size() ) { typeName = std::string( src.substr( ta, tb - ta ) ); found = true; }
                    }
                    return !found;
                } );
                if( !found )
                {
                    continue;
                }
                // If the type node is type_specifier or similar, presume value unless declarator says otherwise.
                isRefOrPtr = false;
            }

            if( typeName.empty() )
            {
                continue;
            }

            // Now find the declarator field to extract the member name and confirm reference/pointer.
            // A C++ field_declaration declarator may be:
            //   field_identifier                       — plain value field: `SpherePool m_pool;`
            //   reference_declarator > field_identifier — reference field: `SoundEngine& m_sound;`
            //   pointer_declarator   > field_identifier — pointer field:   `Foo* m_foo;`
            const TSNode decl = fieldChild( fdecl, NodeField::Declarator );
            if( ts_node_is_null( decl ) )
            {
                continue;
            }

            const char* dt = ts_node_type( decl );

            std::string fieldName;
            bool        declIsRefOrPtr = false;

            if( kindIs( dt, "field_identifier" ) )
            {
                // plain value member
                const uint32_t da = ts_node_start_byte( decl ), db = ts_node_end_byte( decl );
                if( da >= db || db > src.size() )
                {
                    continue;
                }
                fieldName = std::string( src.substr( da, db - da ) );
                declIsRefOrPtr = false;
            }
            else if( !pointee.name.empty() && kindIs( dt, "pointer_declarator" ) )
            {
                continue;   // `std::unique_ptr<Widget>* p_;` — `p_->` reaches the smart pointer, not Widget
            }
            else if( kindIs( dt, "reference_declarator" ) || kindIs( dt, "pointer_declarator" ) )
            {
                declIsRefOrPtr = true;
                // Walk the declarator's children to find the field_identifier — O(children): `T & /*…*/ m` puts
                // the comments in the reference_declarator (14x at 16 000, childwalkscalecheck B15)
                forEachChild( decl, cursor.cur, [ & ]( TSNode dchild )
                {
                    if( kindIs( ts_node_type( dchild ), "field_identifier" ) )
                    {
                        const uint32_t da = ts_node_start_byte( dchild ), db = ts_node_end_byte( dchild );
                        if( da < db && db <= src.size() ) { fieldName = std::string( src.substr( da, db - da ) ); return false; }
                    }
                    return true;
                } );
            }
            else
            {
                // E.g. init_declarator, abstract_declarator, etc. — skip for now. An array of a class type (`User events[ 4 ];`)
                // records only its rival (captureRivalField), which no field table reads.
                if( kindIs( dt, "array_declarator" ) )
                {
                    captureRivalField( fdecl, fileId, src, refs );
                }
                continue;
            }

            if( fieldName.empty() )
            {
                continue;
            }

            // Build the compose RawRef. startByte is set to the start of the field_declaration so the
            // enclosing symbol attribution puts fromSymbol = the containing class (same logic as captureBases).
            RawRef r;
            r.fileId     = fileId;
            r.startByte  = ts_node_start_byte( fdecl );
            r.lang       = lang;
            r.isCompose  = true;
            r.name       = typeName;        // the member-type name (SpherePool, SoundEngine, ...)
            r.qualifier  = writtenTypeNamespace( typeNode, src );   // `std` for `std::string name_;`, "" unqualified
            r.setFieldName( std::move( fieldName ) );
            r.setComposeRel( ( isRefOrPtr || declIsRefOrPtr ) ? "uses" : "creates" );
            r.memberRoot = classScope;   // the lexical scope the written type is looked up in (model.h kAnonScopeElement)
            if( pointee.name.empty() && kindIs( dt, "pointer_declarator" ) )
            {
                r.setMemberVia( std::string( kPointerMemberType ) );   // CR (review 5712563408, :1612): `FilterSharedPtr* p_;` — `p_->` reaches the smart pointer
            }
            else if( pointee.name.empty() && std::ranges::find( templateParams, r.name ) != templateParams.end() )
            {
                r.setMemberVia( std::string( kTemplateParamMemberType ) );   // `Handle h_;` under `template <class Handle>`: the parameter, not an alias
            }
            if( !pointee.name.empty() )
            {
                r.qualifier = std::string( pointee.qualifier );   // the POINTEE's namespace: `std` for `std::unique_ptr<std::string>`
                r.viaArrow  = true;
            }
            refs.push_back( std::move( r ) );
        }
    }
}

// ABS-3: the importable NAME of an include/import target (final path segment, extension stripped). For a
// C++ `#include "dir/geometry.h"` → "geometry"; `<vector>` → "vector"; a `from pkg import x` target keeps
// its first identifier-ish run. Lets `--uses=geometry` surface the include site of geometry.h/.cpp.
inline std::string importName( std::string_view target )
{
    // take the last path segment (after the final '/'), then drop a trailing extension.
    const std::size_t sl = target.rfind( '/' );
    std::string_view  seg = ( sl == std::string_view::npos ) ? target : target.substr( sl + 1 );
    const std::size_t dot = seg.rfind( '.' );
    if( dot != std::string_view::npos && dot > 0 )
    {
        seg = seg.substr( 0, dot ); // strip ".h"/".hpp"/… (not a leading dot)
    }
    // keep only a leading identifier run (Python `pkg import x`, Rust `a::b` etc. → first token / segment)
    std::size_t e = 0;
    while( e < seg.size() && ( ( seg[e] >= 'A' && seg[e] <= 'Z' ) || ( seg[e] >= 'a' && seg[e] <= 'z' ) || ( seg[e] >= '0' && seg[e] <= '9' ) || seg[e] == '_' ) )
    {
        ++e;
    }
    return std::string( seg.substr( 0, e ) );
}

// LEVER-B B0: the clean written specifier of one import node, for path-precise resolution. Returns the
// node's source text — but for a TS/JS `string` specifier (`'./x'` / `"./x"`) strips the surrounding
// quote delimiters so the resolver gets `./x`, exactly as the C-family path strips `"`/`<`. A Python
// `dotted_name` (`pkg.mod`) / `relative_import` (`.rel`) / Rust `scoped_identifier` (`crate::a::b`) carry
// no quotes → returned verbatim. Determinism: a pure function of the node span + source bytes.
inline std::string importSpecifierText( TSNode node, std::string_view src )
{
    const uint32_t a = ts_node_start_byte( node ), b = ts_node_end_byte( node );
    if( a >= b || b > src.size() )
    {
        return {};
    }
    std::string_view s = src.substr( a, b - a );

    // TS/JS specifier is a `string` node whose text includes the quote delimiters; strip exactly one pair
    // (pattern::stripQuotePair — the one quote-strip this and jsrunner.h's node:test check both apply).
    if( kindIs( ts_node_type( node ), "string" ) )
    {
        s = pattern::stripQuotePair( s );
    }

    return std::string( s );
}

// PHP: the written specifier of a `use` statement. Node shapes read off
// tree-sitter-php v0.24.2's node-types.json and confirmed on a real parse:
//   use Foo\Bar;             namespace_use_declaration > namespace_use_clause > qualified_name
//   use Bar;                 namespace_use_declaration > namespace_use_clause > name
//   use Foo\Bar as Baz;      the same, plus an `alias:` field we deliberately ignore — the DEPENDENCY is
//                            the real name, not the local nickname
//   use function Foo\bar;    a `type:` field on the CLAUSE ("function"/"const"); the specifier is
//                            unchanged, so nothing here needs to branch on it
//   use Foo\{A, B};          namespace_use_declaration > namespace_name + namespace_use_group — the
//                            group prefix IS the dependency, so the namespace_name is the right answer
//
// DISCLOSED FLOOR: a comma-grouped `use A\B, C\D;` yields ONE Include (the first clause). One directive
// node can only carry one target through directiveTargetOf, and PSR-12 forbids the multi-clause form, so
// this is the cheap honest cut rather than a reshape of the include record. Same posture as the nesting
// limit above it: a `use` written inside a BRACED `namespace Foo { … }` block is not reached at all,
// because PHP has no entry in isImportContainer (the file-scoped `namespace Foo;` form PSR-12 mandates
// is top-level and unaffected). Both are misses, never wrong answers.
inline std::string phpUseTarget( TSNode useNode, std::string_view src )
{
    // O(children) at both levels: `use /*…*/ Foo\Bar;` floods the namespace_use_declaration (54x at 16 000,
    // test/childwalkscalecheck.sh arm B17), and the same comments inside a `{A, B}` group would flood the
    // clause. Two cursors, because the clause walk runs while the declaration walk is mid-iteration.
    std::string target;
    ChildCursor clauses( useNode );
    ChildCursor names( useNode );
    forEachNamedChild( useNode, clauses.cur, [ & ]( TSNode c )
    {
        const char* ct = ts_node_type( c );
        if( kindIs( ct, "namespace_name" ) )      // the `use Foo\{A, B}` group prefix
        {
            target = importSpecifierText( c, src );
            return false;
        }
        if( !kindIs( ct, "namespace_use_clause" ) )
        {
            return true;
        }
        bool hit = false;
        forEachNamedChild( c, names.cur, [ & ]( TSNode g )
        {
            const char* gt = ts_node_type( g );
            if( kindIs( gt, "qualified_name" ) || kindIs( gt, "name" ) )
            {
                target = importSpecifierText( g, src );
                hit    = true;
                return false;
            }
            return true;
        } );
        return !hit;
    } );
    return target;
}

// TS/JS `require("./x")` and dynamic `import("./x")` → the written specifier, or empty when this call
// expression is not a module load. Like phpUseTarget, one AST shape stays a one-line call at the use site
// rather than one branch plus a nested scan. #358: its readers are now the DepDialect::Web normaliser (src/ingest_importcap.h — the captured
// `require`/`import` call) and captureJsImportFacts (src/ingest_jsimports.h — the binding a destructured
// require makes); directiveTargetOf no longer reads it, because the walk no longer visits TS/JS.
//
// THREE conditions, all required, and each is what keeps an ordinary call out of the dependency graph:
//   * the callee is the BARE identifier `require` or `import` — a member expression
//     (`require.resolve("./x")`, `foo.import(x)`) has different `function` node text and is not a module
//     load, so it never matches;
//   * there is EXACTLY ONE argument — `require(a, b)` is not the CommonJS form;
//   * that argument is a STRING LITERAL. A computed specifier (`require(name)`, `require("./" + n)`, a
//     template string) carries no resolvable path, and guessing one would MANUFACTURE a wrong edge — the
//     one thing buildPreciseIncludeAdj's contract forbids. It is dropped, which reads downstream as an
//     unresolvable include: a floor, never a wrong answer.
inline std::string jsModuleLoadTarget( TSNode n, std::string_view src )
{
    const std::string_view callee = nodeFieldText( n, NodeField::Function, src );
    if( callee != "require" && callee != "import" )
    {
        return {};
    }
    const TSNode ar = fieldChild( n, NodeField::Arguments );
    if( ts_node_is_null( ar ) )
    {
        return {};
    }

    TSNode      only  = { };
    uint32_t    named = 0;
    ChildCursor cursor( ar );   // O(children): `require( /*…*/ 'x' )` — 54x at 16 000 (childwalkscalecheck B18)
    forEachNamedChild( ar, cursor.cur, [ & ]( TSNode c ) { only = c; ++named; return true; } );
    if( named != 1 || !kindIs( ts_node_type( only ), "string" ) )
    {
        return {};
    }
    return importSpecifierText( only, src );   // strips the one quote pair
}

// The bare header path inside a C-family include spelling: `"dir/x.h"` / `<dir/x.h>` → `dir/x.h`, with
// isAngleOut set from the delimiter BEFORE it is stripped (angle = external ⇒ path-precise resolution
// leaves it unresolved). ONE function for both spellings, so they can never drift apart:
//   * `#include` — preproc_include's `path` field, which is EXACTLY the delimited token;
//   * `#import`  — preproc_call's `argument` field, a preproc_arg that runs to end-of-line and so can
//     carry a trailing comment (`#import "Volumetrics.h"   // vol_skyColor`, real, MeshRenderer.metal).
// Hence the CLOSING delimiter, not the end of the spelling, ends the path. A spelling with no recognised
// opening delimiter (a macro include, `#include HEADER_MACRO`) is returned verbatim in quote-form — the
// pre-existing behaviour, preserved byte-for-byte. Allocates a std::string → not noexcept.
//
// #358: this is now the DepDialect::CFamily normaliser's own body (src/ingest_importcap.h), reached from
// one `@import.path` capture instead of two per-language extractors. It stays HERE rather than moving,
// because this file is the section that owns the spelling vocabulary and it is the one reader left.
std::string includePathOf( std::string_view spelling, bool& isAngleOut )
{
    if( spelling.size() < 2 || ( spelling.front() != '"' && spelling.front() != '<' ) )
    {
        return std::string( spelling );
    }

    isAngleOut = ( spelling.front() == '<' );
    const char closer = isAngleOut ? '>' : '"';
    const std::size_t end = spelling.find( closer, 1 );
    if( end == std::string_view::npos )
    {
        return std::string( spelling.substr( 1 ) );   // unterminated — degrade to "everything after the opener"
    }
    return std::string( spelling.substr( 1, end - 1 ) );
}

// ─── kParserVer 81: the four languages that had no directive branch at all ───────────────────────────
//
// Bash / Lua / Ruby / Elixir each spell a real FILE dependency, and each of the four spells it as an
// ordinary CALL rather than a reserved statement — which is why `directiveTargetOf` had no branch for
// them and why the dependency-capable set (depdialect.h::dependencyDialect) called all four None. That was a fact about this
// extractor, never about the languages: `source lib.sh`, `require "a.b"`, `require_relative "x"` and
// `alias MyApp.Foo` all name a file the way `#include "x.h"` does. The call-shaped spelling is the whole
// difficulty, because `call_expression`/`function_call`/`call`/`command` are node types EVERY grammar
// has: the language gate plus a literal-name check is what keeps a C++ function called `require`, or a
// Ruby method a user named `load`, from manufacturing a dependency edge — the same guard, for the same
// reason, that jsModuleLoadTarget already carries for CommonJS.
//
// Every one of the four reads its argument through the grammar's own STRING node and takes the
// `string_content` child, never a byte slice: an interpolated specifier (`require "#{x}"`,
// `source "$dir/$f"`) then has no single literal to read, and the honest outcome is no target at all
// rather than a guess assembled out of the parts.

// Defined in ingest_elixir.h, which ingest.cpp includes AFTER this file — declared, not copied: an
// Elixir call's `arguments` child is one shape and it already has one reader, and a second private copy
// here is exactly the duplication --quality-delta flags. Same TU, same anonymous namespace.
TSNode elixirArguments( TSNode node ) noexcept;

// The literal text a shell word/string argument names, or empty when the argument is not a literal at
// all. `word` is an unquoted argument (`source ./lib.sh`), `string`/`raw_string` a quoted one; a
// `concatenation` (unquoted `$ROOT/x.sh`) is returned VERBATIM, expansions included, because the
// resolver — not this extractor — is what decides whether an expansion leaves a resolvable literal tail
// (resolve.h::resolveBashSource). Returning it verbatim is also what puts the un-expandable specifier in
// `--deps`'s own `<inc t="$1">` row: a directive we cannot resolve is DISCLOSED at the site, exactly the
// way an unresolvable `#include <vector>` is, instead of vanishing.
inline std::string bashWordText( TSNode arg, std::string_view src )
{
    if( ts_node_is_null( arg ) )
    {
        return {};
    }
    const char* t = ts_node_type( arg );
    if( kindIs( t, "word" ) || kindIs( t, "concatenation" ) )
    {
        return std::string( nodeTextOf( arg, src ) );
    }
    if( kindIs( t, "string" ) || kindIs( t, "raw_string" ) )
    {
        std::string_view s = nodeTextOf( arg, src );
        if( s.size() >= 2 && ( s.front() == '"' || s.front() == '\'' ) && s.back() == s.front() )
        {
            s = s.substr( 1, s.size() - 2 );   // strip exactly one delimiter pair, as importSpecifierText does
        }
        return std::string( s );
    }
    return {};   // an expansion/substitution ALONE (`source $f`) carries no literal — no target
}

// Bash `source FILE` / `. FILE` — a `command` node whose name is one of the two spellings of the ONE
// builtin that reads another file into this shell. There is no name→path convention to model here at
// all: the argument IS the path, which makes Bash the only one of the four whose specifier needs no
// dialect rule, and the only one whose specifier is routinely a VARIABLE (`. "$ROOT/scripts/x.sh"` — 29
// of the 29 source lines in this repo's own test/ are that shape, so the expansion case is the common
// case here, not the corner). Only the FIRST argument is read: `source lib.sh a b` passes a and b as
// positional parameters to the sourced script, they are not further files.
inline std::string bashSourceTarget( TSNode n, std::string_view src )
{
    const std::string_view name = nodeFieldText( n, NodeField::Name, src );
    if( name != "source" && name != "." )
    {
        return {};
    }
    return bashWordText( fieldChild( n, NodeField::Argument ), src );
}

// The first STRING-literal argument of a call-shaped node, read through the grammar: `arguments`/
// `argument_list` → first named child must be a `string`, and its text comes from the `string_content`
// child so an interpolated or concatenated specifier yields nothing rather than a fragment. Shared by
// Lua and Ruby, whose argument nodes differ only in name.
inline std::string stringLiteralText( TSNode str, std::string_view src )
{
    if( ts_node_is_null( str ) || !kindIs( ts_node_type( str ), "string" ) )
    {
        return {};   // `require(mod)`, `require("a" .. b)`, `require "#{x}"` — no single literal to read
    }
    // Indexed on purpose: a string's children come from the external scanner, which owns every byte between
    // the delimiters, so no comment token is ever lexed into this list (src/infra/tschildren.h's one-line test).
    for( std::uint32_t i = 0; i < ts_node_named_child_count( str ); ++i )
    {
        const TSNode kid = ts_node_named_child( str, i );
        if( kindIs( ts_node_type( kid ), "string_content" ) )
        {
            return std::string( nodeTextOf( kid, src ) );
        }
    }
    return {};   // an empty string literal, or one whose only children are interpolations
}
inline std::string firstStringArgText( TSNode args, std::string_view src )
{
    if( ts_node_is_null( args ) || ts_node_named_child_count( args ) == 0 )
    {
        return {};
    }
    return stringLiteralText( ts_node_named_child( args, 0 ), src );
}

// Lua `require "a.b"` / `require("a.b")` — a `function_call` whose `name:` is the bare identifier
// `require`. The dotted specifier is package.path's convention, resolved in resolve.h::resolveLuaRequire
// (`a.b` → `a/b.lua`). `name:` must be an `identifier`, never a `dot_index_expression`: `pkg.require("x")`
// is somebody's own method, not the loader.
inline std::string luaRequireTarget( TSNode n, std::string_view src )
{
    const TSNode name = fieldChild( n, NodeField::Name );
    if( ts_node_is_null( name ) || !kindIs( ts_node_type( name ), "identifier" ) || nodeTextOf( name, src ) != "require" )
    {
        return {};
    }
    return firstStringArgText( fieldChild( n, NodeField::Arguments ), src );
}

// Ruby `require_relative "x"` / `require "lib/x"` / `load "x.rb"` — a `call` whose `method:` is one of
// the three Kernel loaders and which has NO receiver (`foo.require` is somebody's own method; the bare
// spelling is the only one that is provably Kernel's). `autoload :Foo, "lib/x"` was a disclosed floor here
// through kParserVer 81 (its path is argument TWO); rubyAutoloadTarget below lifts it, and the constant
// spellings — superclass, include/extend/prepend, path-less `autoload :Foo` — live in rubyNamedDirective
// and rubyMixinTargets, resolved by index rather than by path (Include::isSymbolic).
//
// The two resolution rules are encoded in the target the way Python's already are — by a LEADING DOT,
// not by a new prefix vocabulary. `require_relative`'s path is relative to the requiring FILE, so a
// specifier that does not already start with `.` gets `./` prepended (`lib/helper` → `./lib/helper`);
// `require`'s is searched on $LOAD_PATH, so it stays bare and resolve.h probes the load-path roots.
// `require "./x"` keeps its dot and is therefore read file-relative — an approximation (Ruby resolves
// it against the process CWD, which is not knowable here), and one that can only ever RESOLVE, never
// mis-resolve: unique-or-degrade means a wrong file-relative guess simply finds nothing.
inline std::string rubyRequireTarget( TSNode n, std::string_view src )
{
    if( !ts_node_is_null( fieldChild( n, NodeField::Receiver ) ) )
    {
        return {};
    }
    const TSNode method = fieldChild( n, NodeField::Method );
    if( ts_node_is_null( method ) || !kindIs( ts_node_type( method ), "identifier" ) )
    {
        return {};
    }
    const std::string_view m = nodeTextOf( method, src );
    if( m != "require" && m != "require_relative" && m != "load" )
    {
        return {};
    }
    std::string spec = firstStringArgText( fieldChild( n, NodeField::Arguments ), src );
    if( spec.empty() )
    {
        return {};
    }
    if( m == "require_relative" && spec.front() != '.' )
    {
        spec.insert( 0, "./" );
    }
    return spec;
}

// Ruby constant spellings (parser version 82). A Rails application spells almost none of its dependencies with
// `require`: a controller depends on a model by NAMING THE CONSTANT, and a gem declares its structure with
// `autoload :Name`. Measured on a Rails app of 3532 .rb files before this round (`--deps`, the uncapped
// <godfiles total=>): 103 files in the whole tree had an incoming dependency edge; after it, 385. The three
// readers below emit the constant AS WRITTEN (`Base`, `::App::User`,
// `ActiveRecord::Base`) with Include::isSymbolic set, so resolve.h resolves it by Ruby's own lexical rule
// against the corpus's class/module index and never probes it as a path (test/rubyconstcheck.sh).

// Ruby (parser version 82): does this `class`/`module` open DEFINE anything of its own constant, or is it a
// NAMESPACE WRAPPER — `module App … end` whose body holds nothing but nested class/module definitions?
// A wrapper adds nothing to `App`; the file that gives App a body (`VERSION = …`, `extend Autoload`,
// `def self.x`, `class << self`) is its definer. Structural, never a count: measured on a 3532-file Rails
// app, 124 constants were "defined in many files" by opens and 5 by bodies, and treating the wrappers as
// definers is exactly what made 246 superclass references ambiguous there. Comments are grammar extras and
// appear as named children, so they are skipped. An EMPTY open (`class Base; end`, `class NotFound <
// StandardError; end`, a marker module) is NOT a wrapper: it holds no nested open to be a namespace FOR,
// and it is how Ruby spells a constant whose whole definition is its existence — so it defines. Recorded on the ConstOpen captureIncludes emits; read by resolve.h::buildRubyConstantIndex (test/rubyconstcheck.sh, namespace arms).
inline bool rubyNamespaceOnly( TSNode defNode ) noexcept
{
    const TSNode body = fieldChild( defNode, NodeField::Body );
    if( ts_node_is_null( body ) )
    {
        return false;   // an empty open defines its constant
    }
    // O(children): the scan already skips `comment` by kind, which is the author knowing they land in this
    // list — 16 000 of them measured 58x the identical flood after the class (childwalkscalecheck B19)
    bool        nestedOpen = false;
    bool        ownBody    = false;
    ChildCursor cursor( body );
    forEachNamedChild( body, cursor.cur, [ & ]( TSNode c )
    {
        const char* ct = ts_node_type( c );
        if( kindIs( ct, "class" ) || kindIs( ct, "module" ) )
        {
            nestedOpen = true;
        }
        else if( !kindIs( ct, "comment" ) )
        {
            ownBody = true;   // a method, a call, a constant, `class << self` — a body of its own
            return false;
        }
        return true;
    } );
    return !ownBody && nestedOpen;
}

// The text of a constant-shaped node — `constant` (`Base`) or `scope_resolution` (`A::B`, `::Top`) — or
// empty for anything else (`include Object.const_get(:X)`, `class Foo < some_call` are not readable).
inline std::string rubyConstantText( TSNode n, std::string_view src )
{
    if( ts_node_is_null( n ) )
    {
        return {};
    }
    const char* t = ts_node_type( n );
    if( !kindIs( t, "constant" ) && !kindIs( t, "scope_resolution" ) )
    {
        return {};
    }
    return std::string( nodeTextOf( n, src ) );
}

// `class X < Base` — the `superclass` node's one named child is the base constant.
inline std::string rubySuperclassTarget( TSNode superclassNode, std::string_view src )
{
    const std::uint32_t n = ts_node_named_child_count( superclassNode );
    return n == 0 ? std::string{} : rubyConstantText( ts_node_named_child( superclassNode, 0 ), src );
}

// `autoload :Name` / `autoload :Name, "path"` — a receiver-less `call` whose method is `autoload` and whose
// first argument is a `simple_symbol`. TWO forms, ONE directive each, never both:
//   * with a string second argument (Kernel#autoload) the PATH is what Ruby loads — returned bare, so the
//     load-path rule resolves it exactly like a `require`; `symbolic` is false.
//   * with no second argument (ActiveSupport::Autoload, whose path is derived from the enclosing module) the
//     CONSTANT is the target; `symbolic` is true. The index resolves it whatever `autoload_under`/
//     `autoload_at` did to the path — a path rule would have had to model both.
//   * a second argument that is not a string literal (`autoload :X, some_path`) is nothing: the path is
//     unknowable and the constant alone would guess at what the path was meant to say.
// Both forms are LAZY by definition (Include::isLazy): the file loads on the constant's first use.
inline std::string rubyAutoloadTarget( TSNode n, std::string_view src, bool& symbolic )
{
    symbolic = false;
    const TSNode args = fieldChild( n, NodeField::Arguments );
    if( ts_node_is_null( args ) || ts_node_named_child_count( args ) == 0 )
    {
        return {};
    }
    const TSNode sym = ts_node_named_child( args, 0 );
    if( !kindIs( ts_node_type( sym ), "simple_symbol" ) )
    {
        return {};
    }
    if( ts_node_named_child_count( args ) >= 2 )
    {
        return stringLiteralText( ts_node_named_child( args, 1 ), src );   // empty when not a literal → nothing
    }
    std::string_view txt = nodeTextOf( sym, src );
    if( !txt.empty() && txt.front() == ':' )
    {
        txt.remove_prefix( 1 );
    }
    if( txt.empty() || !( txt.front() >= 'A' && txt.front() <= 'Z' ) )
    {
        return {};   // `autoload :"weird"` / a lowercase symbol is not a constant
    }
    symbolic = true;
    return std::string( txt );
}

// If the node's field child is of node kind `kind`, its text; else empty. The field-child-of-one-kind-and-give-
// me-its-text shape recurs across grammars: fieldIdentifierText below is its `identifier` case, and
// ingest_binds.h's rubyFinalConstant its `constant` case. The kind stays a literal, so kindIs keeps its
// compile-time length.
template< std::size_t N >
inline std::string_view fieldChildTextOfKind( TSNode n, NodeField field, const char ( &kind )[N], std::string_view src ) noexcept
{
    const TSNode c = fieldChild( n, field );
    return !ts_node_is_null( c ) && kindIs( ts_node_type( c ), kind ) ? nodeTextOf( c, src ) : std::string_view {};
}

// If the node's field child is a bare identifier, its text; else empty (elixirTarget, elixirDirectiveTarget,
// elixirAliasGroup, and the Ruby readers below all open with it).
inline std::string_view fieldIdentifierText( TSNode n, NodeField field, std::string_view src ) noexcept
{
    return fieldChildTextOfKind( n, field, "identifier", src );
}

// The two Ruby named-directive verb sets. `attributes` (plural) has no runtime meaning in base Rails
// (measured: NoMethodError at class level) — captured for third-party DSLs that define it; the
// disclosure lives in the CHANGELOG and the tags.scm header.
inline constexpr std::array<std::string_view, 4> kRubyConstantDirectives = { "include", "extend", "prepend", "autoload" };
// The MIXIN subset of the set above (family 4, slice 4a): the three directives that make each constant argument an
// ANCESTOR of the enclosing class. `autoload` is in the set above and not here — it names a file to load, never a base.
// The shared capture consumer (ingest_sidecap.h captureTagsFacts) reads this table for the @reference.mixin captures
// queries/ruby/tags.scm emits; a language whose bases come from a clause emits no such capture and needs no row.
inline constexpr std::array<std::string_view, 3> kRubyMixinDirectives = { "include", "extend", "prepend" };
inline constexpr std::array<std::string_view, 5> kRubyAttrFamilyNames    = { "attribute", "attributes", "attr_reader", "attr_writer", "attr_accessor" };
// `module_function` is NOT a visibility wrapper here: `module_function attr_accessor :x` raises in either position
// (measured, Ruby 4.0.7: NoMethodError in a class, which undefines module_function; TypeError in a module, which
// refuses the [:x, :x=] array attr_accessor returns), so no running program spells it and it defines nothing.
inline constexpr std::array<std::string_view, 3> kRubyVisibilityNames    = { "private", "protected", "public" };

// A receiver-less `call` node's method-name TEXT when it is one of `names`, else empty — the shared reader of
// the Ruby named directives (`obj.include X` / `obj.attr_writer :x` are somebody's own methods and read as
// nothing; empty is the "not a directive" signal for every caller).
inline std::string_view rubyNamedDirective( TSNode n, std::string_view src, std::span<const std::string_view> names )
{
    if( !ts_node_is_null( fieldChild( n, NodeField::Receiver ) ) )
    {
        return {};
    }
    const std::string_view m = fieldIdentifierText( n, NodeField::Method, src );
    return std::find( names.begin(), names.end(), m ) != names.end() ? m : std::string_view{};
}

// `include A, B` / `extend M` / `prepend P` — ONE directive naming N constants and therefore N Include
// records, in SOURCE order (the same shape as elixirAliasGroup). A non-constant argument (`include
// Object.const_get(:X)`, `include mod`) contributes nothing; the constant ones beside it still do. The constant
// NODES: this feeds the captureIncludes walk's Include records only. The inherit reference at each constant's byte is
// read separately by the @reference.mixin capture (ingest_ruby.h emitCapturedRubyMixinBase), which does not call this.
inline std::vector<TSNode> rubyConstantArguments( TSNode n );
inline std::vector<TSNode> rubyMixinTargets( TSNode n, std::string_view src )
{
    std::vector<TSNode>    out;
    const std::string_view m = rubyNamedDirective( n, src, kRubyConstantDirectives );
    if( m.empty() || m == "autoload" )
    {
        return out;
    }
    return rubyConstantArguments( n );
}

inline bool isRubyConstantNode( TSNode node ) noexcept;   // ingest_binds.h (included later in this translation unit)

// The constant (or constant-path) arguments of call `n`, in source order — a mixin directive's targets
inline std::vector<TSNode> rubyConstantArguments( TSNode n )
{
    std::vector<TSNode> out;
    const TSNode        args = fieldChild( n, NodeField::Arguments );
    if( ts_node_is_null( args ) )
    {
        return out;
    }
    ChildCursor cursor( args );   // O(children): `include A, # … B` — 58x at 16 000 (childwalkscalecheck B20)
    forEachNamedChild( args, cursor.cur, [ & ]( TSNode a )
    {
        if( isRubyConstantNode( a ) )
        {
            out.push_back( a );
        }
        return true;
    } );
    return out;
}

// Is this macro call at class-DSL position — a class/module/`class << self` body, optionally through the
// macro call's OWN do/{ } block wrapper or an INLINE VISIBILITY wrapper? In tree-sitter-ruby 0.23.1 the call's
// do/{ } block is a FIELD (`(call … block: (do_block (body_statement …)))`; `{ }` interposes `block_body`
// between the field and its statements), so the call itself sits directly at the class body — the fixture
// passes through the plain body_statement ascent and the `ownBlockWrapper` branch below is a conservatively-
// unreachable guard against a future grammar that reintroduces a wrapping `block` node. An INLINE visibility
// wrapper — `private attr_reader :x` (Ruby 3, RuboCop's Style/AccessModifierDeclarations: inline) — parses as
// the family call being the SOLE argument of a receiverless private/protected/public call:
// the visibility call's own parent chain must ALSO pass this gate (its argument is evaluated first — the
// macro runs and the method IS defined — then visibility applies). A method body, a lambda, or a block
// nested under anything else is not: a method body runs at call time, and a file top level
// (`attr_accessor :x` outside any class — defines on Object) is walked to nothing. A `begin`/modifier-`if`-
// guarded macro call and the do-block bodies of `included`/`class_methods`/`Struct.new`/`Class.new`/
// `Module.new` or a non-modifier `if … then … end` are disclosed floors (not unwrapped).
inline bool rubyAttrAtClassBodyLevel( TSNode n, std::string_view src ) noexcept
{
    TSNode cur = n;
    for( int guard = 0; guard < 4; ++guard )   // visibility wrapper + block wrapper + body_statement is the deepest real chain
    {
        const TSNode p = parentOf( cur );
        if( ts_node_is_null( p ) )
        {
            return false;
        }
        const char* const pt = ts_node_type( p );
        if( kindIs( pt, "class" ) || kindIs( pt, "module" ) )
        {
            return true;
        }
        if( kindIs( pt, "singleton_class" ) )
        {
            // `class << self` opens the ENCLOSING class's singleton, so its accessors are that class's and scope to
            // it. `class << Registry` opens ANOTHER object's singleton: its accessors are not the enclosing class's,
            // and rubyEnclosingScopeOf would name the enclosing class, so they define nothing (a disclosed floor).
            const TSNode value = fieldChild( p, NodeField::Value );
            return !ts_node_is_null( value ) && kindIs( ts_node_type( value ), "self" );
        }
        if( kindIs( pt, "argument_list" ) )
        {
            // Inline visibility: the sole argument of a receiverless visibility call, and the VISIBILITY
            // call's own parent chain must pass the same gate (next hop(s)) — this is what keeps
            // `def m; private attr_reader :x; end` out (`private` inside a method body fails the ascent).
            const TSNode outer = parentOf( p );
            if( !ts_node_is_null( outer ) && kindIs( ts_node_type( outer ), "call" )
                && !rubyNamedDirective( outer, src, kRubyVisibilityNames ).empty()
                && ts_node_named_child_count( p ) == 1 && ts_node_eq( ts_node_named_child( p, 0 ), cur ) )
            {
                cur = outer;   // one more ascent; the visibility call's own parent decides
                continue;
            }
            return false;
        }
        const bool ownBlockWrapper = kindIs( pt, "block" ) && ts_node_eq( ts_node_named_child( p, 0 ), cur );
        const bool statementList   = kindIs( pt, "body_statement" );   // class bodies wrap multi-statement lists; the next hop decides
        if( !ownBlockWrapper && !statementList )
        {
            return false;
        }
        cur = p;
    }
    return false;
}

// A Ruby MIXIN is an ancestor (parser version 131): `include A, B` / `extend M` / `prepend P` at class-DSL position
// (rubyAttrAtClassBodyLevel) puts each constant in the class's ancestor chain, so each emits one inherit reference at the
// CONSTANT's own byte — the shape a superclass has, so resolve.h's RubyBaseScope scopes it by Ruby's constant lookup and
// graph.h's inheritance graph and base walk read it unchanged. `extend` reaches the class's singleton, not its
// instances; the graph keeps one method namespace per class (instance and class methods alike), so it is an ancestor
// there too. So does one inside a module body's `included do … end` (rubyInConcernIncludedBlock). A directive anywhere
// else — a method body, another block, a file's top level — emits none (a top-level one mixes into Ruby's main object:
// ingest_ruby.h captureRubyMainMixins records it for --lego's main row instead). Since lane lego-transitive the reference is also an
// IMPLEMENTOR edge: graph.h's implementors builder admits a Ruby module as a base, so --lego=M lists every class (and
// module) that mixes M in, and test/rubyinheritcheck.sh floor (b) is closed.
// SLICE 4a moved the READ off the captureIncludes walk: queries/ruby/tags.scm captures the directive's call shape as
// @reference.mixin, and the reader that applies the two guards below — the directive's TEXT (kRubyMixinDirectives) and
// the POSITION — is ingest_ruby.h emitCapturedRubyMixinBase, which emits through the shared emitBaseRef. The two
// position readers stay HERE because a tags pattern cannot state them; the Ruby-only reader moved to the Ruby lane.
// Is `call` a statement of an ActiveSupport::Concern `included do … end` block written at a module's body level? When a
// class includes the concern the block runs in that class, so a mixin there joins the INCLUDER's ancestors; read as an
// ancestor of the concern itself, it reaches the includer through the concern — activerecord's AttributeMethods
// assembles its Read, Write and PrimaryKey modules exactly so.
inline bool rubyInConcernIncludedBlock( TSNode call, std::string_view src ) noexcept
{
    TSNode up = parentOf( call );
    if( !ts_node_is_null( up ) && ( kindIs( ts_node_type( up ), "body_statement" ) || kindIs( ts_node_type( up ), "block_body" ) ) )
    {
        up = parentOf( up );   // do … end wraps its statements in body_statement, { } in block_body
    }
    const TSNode block = up;
    const TSNode owner = ts_node_is_null( block ) ? block : parentOf( block );
    return !ts_node_is_null( owner ) && ( kindIs( ts_node_type( block ), "do_block" ) || kindIs( ts_node_type( block ), "block" ) )
        && kindIs( ts_node_type( owner ), "call" ) && rubyNamedDirective( owner, src, std::array<std::string_view, 1>{ "included" } ) == "included"
        && rubyAttrAtClassBodyLevel( owner, src );
}

// A CONSTANT CHAIN: `Name`, `A::B::C`, `::A::B` — every segment a constant, the head a constant or absent (`::A`).
// rubyConstantText above accepts any scope_resolution and is right for the positions Ruby's grammar already
// restricts to constants (a class name, a superclass, a mixin argument); a RECEIVER is not such a position —
// `repo::Finder.call` and `self.class::Foo.bar` are scope_resolutions whose head is an identifier or a call,
// and naming them as constants would invent a dependency on nothing. Empty when any segment is not a constant.
//
// A LOOP, not a recursion (parser version 86). `A::B::C` parses left-nested — scope_resolution(scope:
// scope_resolution(scope: A, name: B), name: C) — so the chain's depth is its segment count, and a recursive
// check spent one native frame per segment: a 5000-segment receiver overflowed a parse worker's stack (SIGBUS,
// measured on macOS) and took the whole run with it, before the depth-bounded walk in captureIncludes ever saw
// the node. The gate builds a 150 000-segment chain and expects one directive.
inline bool rubyIsConstantChain( TSNode n ) noexcept
{
    for( ;; )
    {
        if( ts_node_is_null( n ) )
        {
            return false;
        }
        const char* t = ts_node_type( n );
        if( kindIs( t, "constant" ) )
        {
            return true;
        }
        if( !kindIs( t, "scope_resolution" ) )
        {
            return false;
        }
        const TSNode name  = fieldChild( n, NodeField::Name );
        const TSNode scope = fieldChild( n, NodeField::Scope );
        if( ts_node_is_null( name ) || !kindIs( ts_node_type( name ), "constant" ) )
        {
            return false;
        }
        if( ts_node_is_null( scope ) )
        {
            return true;   // null scope = the absolute `::A` form: the chain's head
        }
        n = scope;   // one segment inward; the loop is the recursion, minus the frame
    }
}

// Parser version 83 (test/rubyrecvcheck.sh): a CONSTANT RECEIVER — `User.find`, `App::Mailer.deliver`,
// `Struct.new` — is the Zeitwerk dependency proper: the autoloader loads the constant's file on that first
// reference. The target is the receiver chain AS WRITTEN (`::Time` and `Time` are two spellings, two
// directives); a receiver that is not a constant chain — an identifier, `self.class`, an ivar, `repo::Finder`
// — yields nothing. A constant used as an ARGUMENT (`raise Errors::Boom`, `validates_with Foo`) or as a
// rescue class is NOT a receiver: that was round two's disclosed floor, and parser version 93 lifted it —
// rubyArgumentTargets / rubyRescueTargets below, test/rubyargcheck.sh.
inline std::string rubyReceiverTarget( TSNode n, std::string_view src )
{
    const TSNode recv = fieldChild( n, NodeField::Receiver );
    if( !rubyIsConstantChain( recv ) )
    {
        return {};
    }
    return std::string( nodeTextOf( recv, src ) );
}

// Parser version 93 (test/rubyargcheck.sh): a CONSTANT ARGUMENT — `raise Errors::Boom`, `validates_with Validator`,
// `delegate :x, to: Helper`, `obj.is_a?(User)`, `super(Validator)`, `yield User` — is evaluated when the call runs,
// and evaluating a constant is what makes the autoloader load its file: the same dependency a receiver is, in the
// OTHER position Ruby evaluates constants in. The `argument_list` is the grammar's one node for the arguments of a
// `call` (parenthesised or not), a `super` and a `yield`, so one read of that node covers all three. Read: every
// DIRECT named child that is a constant chain (the same rubyIsConstantChain test a receiver passes — `repo::Finder`
// is nothing here too), and the VALUE of a keyword `pair` written directly in the list. NOT read, the disclosed
// floor of this round and pinned by the gate to yield nothing: a hash literal inside the parens, a splat, and every
// constant in a value position that is not an argument (`when X`, `[X]`, `Y = X`, `"#{X}"`, `X || Z`) — each an
// evaluation Ruby performs that a later round may read. The argument list of `include`/`extend`/`prepend`/
// `autoload` belongs to round one (rubyMixinTargets, rubyAutoloadTarget): reading it here as well would double
// every mixin in the corpus, so a list whose call is one of those directives is skipped whole.
inline std::vector<std::string> rubyArgumentTargets( TSNode argList, std::string_view src )
{
    std::vector<std::string> out;
    const TSNode parent = parentOf( argList );
    if( !ts_node_is_null( parent ) && kindIs( ts_node_type( parent ), "call" ) && !rubyNamedDirective( parent, src, kRubyConstantDirectives ).empty() )
    {
        return out;
    }
    ChildCursor cursor( argList );   // O(children): a 16 000-argument list is one cursor pass, never an indexed scan
    forEachNamedChild( argList, cursor.cur, [ & ]( TSNode a )
    {
        const TSNode c = kindIs( ts_node_type( a ), "pair" ) ? fieldChild( a, NodeField::Value ) : a;
        if( rubyIsConstantChain( c ) )
        {
            out.emplace_back( nodeTextOf( c, src ) );
        }
        return true;
    } );
    return out;
}

// Parser version 93: a RESCUE CLASS — every constant chain in a `rescue` clause's exception list (`rescue A, B => e`);
// a bare `rescue => e` names no class and yields nothing, and so does an identifier there (`rescue klass`). Ruby
// evaluates the exception list only when an exception is being MATCHED against the clause, never when the clause is
// loaded (`class X; begin; 1; rescue Nope; end; end` is silent; the same begin with a `raise` inside names Nope in a
// NameError — measured on ruby 4.0.6), so captureIncludes marks the directive LAZY whatever encloses it: a class-body
// rescue is a use, not a load-time dependency. The `exceptions` node is a named child, not a field, so it is found
// by kind rather than through NodeField — one child per clause, the search stops at it.
inline std::vector<std::string> rubyRescueTargets( TSNode rescueNode, std::string_view src )
{
    std::vector<std::string> out;
    ChildCursor cursor( rescueNode );
    forEachNamedChild( rescueNode, cursor.cur, [ & ]( TSNode child )
    {
        if( !kindIs( ts_node_type( child ), "exceptions" ) )
        {
            return true;
        }
        ChildCursor inner( child );   // a second cursor: the outer one is mid-walk on rescueNode and cannot be reused (tschildren.h)
        forEachNamedChild( child, inner.cur, [ & ]( TSNode e )
        {
            if( rubyIsConstantChain( e ) )
            {
                out.emplace_back( nodeTextOf( e, src ) );
            }
            return true;
        } );
        return false;
    } );
    return out;
}

// Elixir `alias`/`import`/`require`/`use` — a `call` whose `target:` is one of the four directive
// identifiers. All four are compile-time dependencies on the named module's FILE (`use` most of all: it
// runs that module's `__using__` macro at compile time), so all four earn an edge.
//
// Two argument shapes, both read off a real parse: `alias MyApp.Foo` puts a single `(alias)` first in
// `arguments`; `alias MyApp.{Bar, Baz}` puts a `(dot left: (alias) right: (tuple (alias)…))` there,
// which is ONE directive naming N modules and therefore N Include records — see elixirAliasGroup below.
// A trailing `, as: F` / `, only: […]` is a later `arguments` child and is ignored here.
//
// NOT HANDLED, and disclosed rather than approximated: `alias A.B.C` also binds the NAME `C` in this
// module, so a later `C.f()` means `A.B.C.f`. That is a call-RESOLUTION fact, not a file-dependency one,
// and it needs the receiver of the call — which queries/elixir/tags.scm deliberately does not keep
// (`(dot right: (identifier) @name) @reference.call` captures `run`, not `Foo.run`). The file edge lands;
// the name alias does NOT narrow call resolution, exactly as that query's own comment already says.
inline std::string elixirDirectiveTarget( TSNode n, std::string_view src )
{
    const std::string_view kw = fieldIdentifierText( n, NodeField::Target, src );
    if( kw != "alias" && kw != "import" && kw != "require" && kw != "use" )
    {
        return {};
    }
    const TSNode args = elixirArguments( n );
    if( ts_node_is_null( args ) || ts_node_named_child_count( args ) == 0 )
    {
        return {};
    }
    const TSNode first = ts_node_named_child( args, 0 );
    if( ts_node_is_null( first ) || !kindIs( ts_node_type( first ), "alias" ) )
    {
        return {};   // a `dot` brace group is emitted by elixirAliasGroup; anything else is not a module name
    }
    return std::string( nodeTextOf( first, src ) );
}

// `alias MyApp.{Bar, Baz}` → the member module names, fully qualified. Empty for every other shape,
// including the single-alias form (which elixirDirectiveTarget already owns) — the two are exclusive by
// construction, so one directive can never emit both a target and a group.
inline std::vector<std::string> elixirAliasGroup( TSNode n, std::string_view src )
{
    std::vector<std::string> out;
    const std::string_view kw = fieldIdentifierText( n, NodeField::Target, src );
    if( kw != "alias" && kw != "import" && kw != "require" && kw != "use" )
    {
        return out;
    }
    const TSNode args = elixirArguments( n );
    if( ts_node_is_null( args ) || ts_node_named_child_count( args ) == 0 )
    {
        return out;
    }
    const TSNode first = ts_node_named_child( args, 0 );
    if( ts_node_is_null( first ) || !kindIs( ts_node_type( first ), "dot" ) )
    {
        return out;
    }
    const TSNode left  = fieldChild( first, NodeField::Left );
    const TSNode right = fieldChild( first, NodeField::Right );
    if( ts_node_is_null( left ) || ts_node_is_null( right )
        || !kindIs( ts_node_type( left ), "alias" ) || !kindIs( ts_node_type( right ), "tuple" ) )
    {
        return out;
    }
    const std::string_view prefix = nodeTextOf( left, src );
    ChildCursor            cursor( right );   // O(children): `{A, # … B}` — 86x at 16 000 (childwalkscalecheck B21)
    forEachNamedChild( right, cursor.cur, [ & ]( TSNode member )
    {
        if( kindIs( ts_node_type( member ), "alias" ) )
        {
            const std::string_view name = nodeTextOf( member, src );
            if( !prefix.empty() && !name.empty() )
            {
                out.emplace_back( std::string( prefix ) + "." + std::string( name ) );
            }
        }
        return true;
    } );
    return out;
}

// tree-sitter does NOT flatten the preprocessor. `#if` / `#ifdef` / `#ifndef` / `#else` / `#elif` /
// `#elifdef` each parse as a CONTAINER node that OWNS every directive written between it and its
// `#endif` — so a directive under a feature guard is a GRANDchild of the file root, not a child, and the
// top-level-only child scan captureIncludes used to do could not see it at all. It was not
// mis-resolved; it was never visited. The public node-type strings below are the same in every C-family
// grammar we vendor (tree-sitter-c / -cpp / -objc / -cuda) AND in tree-sitter-c-sharp, whose
// `preproc_if_in_top_level` / `_in_field_declaration_list` / `_in_enumerator_list` internal variants all
// report these same names to `ts_node_type` — one table therefore covers every grammar with a
// preprocessor, and no per-language branch is needed. `#region` is deliberately ABSENT: C#'s
// preproc_region is a flat directive, not a container, so a `using` under it was always a root child.
//
// EVERY ARM IS CAPTURED, on purpose. We do not read the build system's `-D` flags (G3: no host-installed
// dependencies, no compile database required), so which arm of an `#if`/`#else` a particular build
// selects is not knowable here. The dependency view is therefore the UNION over all arms — a superset of
// any one configuration, never a guess at which one. That is the honest direction for this graph: an
// include that some configuration really does pull in is a real dependency, and over-capture costs a
// spurious edge while under-capture costs a false `surprising="1"` on --cochange (the defect this fixes).
//
// Tables, not switches, per the declarative-tables rule: these lists are the whole contract, readable in
// one pass, and a grammar bump that renames a node kind is a one-line edit here.
inline constexpr std::array<std::string_view, 5> kPreprocConditionalNodes = { "preproc_if", "preproc_ifdef", "preproc_else", "preproc_elif", "preproc_elifdef" };

inline bool isPreprocConditional( const char* type ) noexcept
{
    return isOneOf( type, kPreprocConditionalNodes );
}

// ─── Non-preprocessor import containers, keyed by language ───────────────────────────────────────────
//
// The preprocessor is not the only thing that wraps a directive. Ordinary language constructs do it too,
// and the same top-level-only scan dropped every one of them:
//
//   Python  `if TYPE_CHECKING: import x` and `try: import ujson / except ImportError: import json` — the
//           two canonical spellings of a conditional dependency, the direct analogue of `#ifdef` — plus
//           every function-, method- and class-body import.
//   Rust    `use` inside `mod x { … }` (including `#[cfg(unix)] mod plat`, the Rust platform guard),
//           inside a fn / impl / trait body, and inside any block expression.
//   C#      `using` inside a BLOCK-scoped `namespace Foo { … }`. The file-scoped form (`namespace Foo;`)
//           does not nest — its usings stay compilation-unit children — so it needs no entry, and
//           test/nestedimportfix/filescoped.cs is the control that keeps it that way.
//
// KEYED BY LANGUAGE ON PURPOSE. `block` and `declaration_list` are node-type names in half a dozen of
// our grammars; a shared list would send the walk into every C++/TypeScript/Java function body hunting a
// directive form those languages do not have there — cost with no recall. Each language therefore names
// only the containers ITS directives really appear in. Languages absent from the switch below (C-family,
// Go, Swift, Java, Ruby) get the preprocessor set and nothing else, which is the whole of what their
// grammars nest: Go/Java imports are top-level by language rule.
//
// TS/JS used to be in that "nothing else" list, on the reasoning that ESM `import` is top-level-only and
// "a dynamic `import( … )` is a call expression, not an import_statement". Both halves were true and the
// conclusion was still wrong, because CommonJS `require("./x")` is a call expression too — and it is not
// a corner case, it is how an entire module system spells its dependencies. Measured on webpack: `--deps`
// over its 695-file CommonJS `lib/` reported files="0", i.e. ZERO file→file edges across the whole
// subsystem, and every consumer of that graph (--deps, --arch, cycles, the Lakos health verdict,
// --expand's sibling lift, the SameInclude call-resolution tier, and --impact's import tier) was reading
// an empty table and reporting the emptiness as a horizontal, cycle-free architecture. The four entries
// below are exactly the statement forms a top-level `require` is written in; the call node itself is read
// by jsModuleLoadTarget (read by the Web normaliser in src/ingest_importcap.h since #358), which is what keeps
// every OTHER call expression out.
//
// EVERY ENTRY HAS A FIXTURE ARM in test/nestedimportfix — an entry with no arm is an untested claim, and
// every parent chain below was read off a real parse with `--match`, never predicted from the grammar.
inline constexpr std::array<std::string_view, 16> kPythonImportContainers = {
    "block",                                                                    // every non-top-level import's DIRECT parent
    "if_statement", "elif_clause", "else_clause",                               // `if TYPE_CHECKING:` and its arms
    "try_statement", "except_clause", "except_group_clause", "finally_clause",  // `except ImportError:` / `except*`
    "with_statement", "for_statement", "while_statement",
    "match_statement", "case_clause",
    "class_definition", "function_definition", "decorated_definition"           // decorated_* wraps the def, so it needs its own entry
};

// `unsafe`/`async` blocks and `decorated_definition` above look redundant next to `block` /
// `function_definition` — they are not. They are the node the walk meets FIRST on the way down, so
// without them the descent stops one level short of the body that holds the directive.
inline constexpr std::array<std::string_view, 19> kRustImportContainers = {
    "block", "declaration_list",                                                 // the two body kinds
    "mod_item", "foreign_mod_item", "impl_item", "trait_item", "function_item",   // item containers
    "expression_statement", "let_declaration",                                    // Rust wraps a statement-position
                                                                                  // expression in one of these two, so
                                                                                  // every control-flow entry below is
                                                                                  // reachable ONLY through them
    "if_expression", "else_clause", "match_expression", "match_block", "match_arm",
    "loop_expression", "while_expression", "for_expression",
    "unsafe_block", "async_block"
};

inline constexpr std::array<std::string_view, 2> kCsharpImportContainers = { "namespace_declaration", "declaration_list" };

// kParserVer 81 — the four new languages' container sets. EVERY entry below was read off a real parse
// with `--match='(<node>) @c'`, never predicted from a grammar file; a node type that does not exist
// makes that query REFUSE to compile, which is how the absent ones (bash has no `until_statement`, lua no
// `local_declaration`) were found and dropped rather than left in as noise.
//
// BASH. A `source` is an ordinary command, so every construct that can hold a command is a container.
// The chains that matter and are NOT reachable without the intermediate: a function body is
// `function_definition -> compound_statement -> command`; a loop body is `for_statement -> do_group ->
// command`; a case arm is `case_statement -> case_item -> command`; and `[ -f x ] && source y` is a
// `list`. `redirected_statement` covers `. lib.sh >/dev/null`, `command_substitution` a `$( . x )`.
inline constexpr std::array<std::string_view, 17> kBashImportContainers = {
    "compound_statement", "subshell", "do_group",                                  // the three body kinds
    "function_definition", "for_statement", "c_style_for_statement", "while_statement",
    "if_statement", "elif_clause", "else_clause",
    "case_statement", "case_item",
    "list", "pipeline", "negated_command", "redirected_statement", "command_substitution"
};

// LUA. `local m = require "x"` is `variable_declaration -> assignment_statement -> expression_list ->
// function_call`, so all three intermediates are load-bearing; `function_declaration`/`block` reach a
// body; `table_constructor`/`field` reach `M.dep = require "x"` inside a returned table, which is how a
// module's dependency list is idiomatically written.
inline constexpr std::array<std::string_view, 16> kLuaImportContainers = {
    "block", "function_declaration", "function_definition",
    "variable_declaration", "assignment_statement", "expression_list", "return_statement",
    "if_statement", "elseif_statement", "else_statement",
    "while_statement", "repeat_statement", "for_statement", "do_statement",
    "table_constructor", "field"
};

// RUBY has NO container allowlist: the walk descends EVERY node (isImportContainer below). Through parser
// version 82 it had one — the statement-level shapes a `require`/`autoload`/`include`/`class X < Base` can sit
// under. Parser version 83 made a constant RECEIVER a directive, and a receiver is an EXPRESSION: it sits
// under an assignment (`DEFAULT = Helper.fmt(1)`), an argument list (`puts User.name`), a lambda, a binary,
// a conditional, a string interpolation — the whole expression grammar. An allowlist there would be ~40
// kinds long and every kind it missed would be a receiver silently dropped, a floor this tool could not
// disclose because it could not see it. The full descent is the same cost the reference pass already pays
// once per Ruby file (one visit per node, one directive test each) and reaches every receiver by
// construction. The depth bound still holds (kMaxImportContainerDepth); a Ruby tree past it degrades loudly.
// The CLOSURE kinds — where a receiver runs only when and if the closure runs — are kRubyClosureContainers.

// ELIXIR. `defmodule M do … end` is itself a `call` with a `do_block`, so `call` MUST be a container or
// no directive in any module body is ever visited — this is the one language here whose top-level form
// is a container. `stab_clause` is a `case`/`cond`/`fn` arm; `body` is a `stab_clause`'s own body.
// `arguments`/`keywords` reach the keyword-list body form (`if x, do: alias Y`).
// DISCLOSED over-capture: a `quote do … end` is also a `call` with a `do_block`, so an `alias` inside
// quoted AST is captured. That is the same union-over-arms posture the preprocessor tables take — a
// spurious edge, never a missing one — and it disagrees with queries/elixir/tags.scm's symbol side,
// which omits quoted AST. Excluding it would need the walk to read node TEXT to identify `quote`, which
// isImportContainer (a node-KIND predicate shared by every grammar) deliberately cannot do.
inline constexpr std::array<std::string_view, 6> kElixirImportContainers = {
    "call", "do_block", "stab_clause", "body", "arguments", "keywords"
};

// KOTLIN. Unlike every other language in this table, an `import` is not a general statement that CAN
// appear inside a function/class body — the language itself only allows it at file top level, before
// any other declaration. Empirically confirmed (not assumed from the grammar): every import_header in
// two real corpora (Nanidroid, the socialite sample app), across single- and multi-import files, has
// the SAME two-deep parent chain with no variation — `import_list -> source_file`. One entry.
inline constexpr std::array<std::string_view, 1> kKotlinImportContainers = { "import_list" };

// The FUNCTION-BODY node kinds — read off real parses, not predicted. Entering ANY one of these means
// everything inside it is written INSIDE a function's body, so a require()/import() found there only runs
// when and if that function runs: a real dependency (kParserVer 72's whole point — the importer tier must
// still name the file), but a WEAKER one than a top-level require, hence Include::isLazy. Kept as its own
// table, separate from kJsImportContainers below, because captureIncludes' walk tests membership in exactly
// this list — independently of the container-descent test — to flip `insideFn` for every descendant.
inline constexpr std::array<std::string_view, 6> kJsFunctionContainers = {
    "function_declaration", "function_expression", "generator_function", "generator_function_declaration",
    "arrow_function", "method_definition"
};

// RUBY's closure kinds (parser version 83, test/rubyrecvcheck.sh): a constant receiver written inside any of these
// runs when and if the closure runs — a method body, a singleton method, a `-> { }` lambda, a `{ }` block, a
// `do … end` block — so the directive is LAZY (Include::isLazy), exactly the parser-72 TS/JS rule on Ruby's
// own closure grammar. A receiver at class-body or file level runs at load and is not lazy. A `do`-block passed
// to a class-level macro (`included do`, `after_commit do`) is lazy under this rule even when the callee runs it
// at load: the tool cannot see the callee, and a block is a closure the callee may or may not run.
// A RESCUE class (parser version 93, rubyRescueTargets) is lazy without any of these around it: Ruby evaluates a
// rescue clause's exception list only while matching an exception, so the closure that defers it is the clause.
inline constexpr std::array<std::string_view, 5> kRubyClosureContainers = {
    "method", "singleton_method", "lambda", "block", "do_block"
};

inline bool isFunctionLike( Lang lang, const char* type ) noexcept
{
    if( lang == Lang::TypeScript || lang == Lang::JavaScript )
    {
        return isOneOf( type, kJsFunctionContainers );
    }
    if( lang == Lang::Ruby )
    {
        return isOneOf( type, kRubyClosureContainers );
    }
    return false;
}

// TS/JS: every container a `require("./x")` / `import("./x")` call can legitimately sit under. #358: no walk
// reads this table for TS/JS any more — it is now the REACH RULE src/ingest_importcap.h re-derives from a
// captured `@import.path` node's ancestry (a specifier under a node that is not listed here was never an edge,
// and still is not), and the `insideFn` source for the lazy bit (kJsFunctionContainers, below).
//
// The first five are the statement forms that wrap a TOP-LEVEL require, kParserVer 71's set — read off
// real parses, not predicted:
//   const X = require("./x");            lexical_declaration → variable_declarator → call_expression
//   const { a } = require("./x");        the same chain (the destructuring is in the declarator's NAME)
//   var X = require("./x");              variable_declaration → variable_declarator → call_expression
//   require("./x");                      expression_statement → call_expression
//   module.exports = require("./x");     expression_statement → assignment_expression → call_expression
//
// kParserVer 72 (fnbody-require lane) adds the rest: a top-level-only walk missed the real shape CommonJS
// LAZY loading takes — read off webpack's own lib/index.js, which the LB-H round (71) had already measured
// and left as a disclosed floor:
//   get ChunkGraph() { return require("./ChunkGraph"); }    — a getter (method_definition) inside an
//                                                               OBJECT LITERAL passed as a call argument
//   const fn = lazyFunction(() => require("./webpack"));    — an arrow_function's CONCISE body, itself a
//                                                               call argument
// Neither is a "function body" in isolation — reaching either one needs the WHOLE chain from the top-level
// statement down: call_expression (so `arguments` is visited) → arguments → object → method_definition
// (or → arrow_function directly) → its body. `statement_block` and `return_statement` cover the ordinary
// `function f() { return require("./x"); }` shape; the control-flow clauses (if/try/for/while/switch) are
// the direct analogue of Python's own body-container list two lanes up, added for the same reason: a
// `require` guarded by a runtime check (`if (!cached) { cached = require("./x"); }`) is still lazy-loaded,
// still a real dependency, and was never reachable through the pre-72 five-entry table either.
// `export_statement` earns its own entry for the same reason: `export function f() { … }` / `export class
// C { … }` / `export default function() { … }` wrap the function-body kinds in TypeScript source (probed
// against test/nestedimportfix/scope_control.ts — its `export async function loader()` body was invisible
// until this entry landed, exactly the pre-72 gap the file exists to prove). `await_expression` earns its
// own entry for the SAME probe: `const dyn = await import("./x")` puts an await_expression BETWEEN the
// variable_declarator and the call_expression, so the dynamic-import half of that same fixture line stayed
// invisible even after export_statement was added — read off the actual match (`--match='(call_expression
// function: (_) @f)'` returns a real `function:` field of text "import" here, so the earlier miss was the
// missing container, never a grammar shape jsModuleLoadTarget could not read).
// EVERY ENTRY still needs the SAME three jsModuleLoadTarget guards (bare require/import callee, one arg, a
// string literal) — this table only widens WHERE a specifier may sit, never what counts as a hit.
inline constexpr std::array<std::string_view, 34> kJsImportContainers = {
    "lexical_declaration", "variable_declaration", "variable_declarator", "expression_statement", "assignment_expression",
    "statement_block", "return_statement", "labeled_statement", "export_statement",
    "if_statement", "else_clause",
    "try_statement", "catch_clause", "finally_clause",
    "for_statement", "for_in_statement", "while_statement", "do_statement",
    "switch_statement", "switch_case", "switch_default",
    "class_body", "object", "pair", "arguments", "call_expression", "parenthesized_expression", "await_expression",
    // the six function-body KINDS themselves (== kJsFunctionContainers) — a container must also be entered
    // to reach ITS OWN body
    "function_declaration", "function_expression", "generator_function", "generator_function_declaration",
    "arrow_function", "method_definition"
};

// ONE TABLE, not a per-language switch. Adding the TS/JS row made this function an 87-token clone of
// inFileTestScope's dispatch as it stood then — a --quality-delta duplication finding, and a fair one: two
// hand-maintained per-language switches are two places to forget a language. The table form is also what
// CONTRIBUTING §3 asks for ("declarative constexpr tables over scattered switch/if"): which containers a
// language has is DATA, and a language absent from the table simply has none.
struct LangImportContainers { Lang lang; std::span<const std::string_view> nodes; };

inline constexpr std::array<LangImportContainers, 9> kImportContainersByLang = { {
    { Lang::Python,     kPythonImportContainers },
    { Lang::Rust,       kRustImportContainers   },
    { Lang::CSharp,     kCsharpImportContainers },
    { Lang::TypeScript, kJsImportContainers     },
    { Lang::JavaScript, kJsImportContainers     },
    { Lang::Bash,       kBashImportContainers   },
    { Lang::Lua,        kLuaImportContainers    },
    { Lang::Elixir,     kElixirImportContainers },
    { Lang::Kotlin,     kKotlinImportContainers }
} };

inline bool isImportContainer( Lang lang, const char* type ) noexcept
{
    if( isPreprocConditional( type ) )   // every grammar with a preprocessor: C/C++/ObjC/CUDA/Metal + C#
    {
        return true;
    }
    if( lang == Lang::Ruby )             // parser version 83: every node — a receiver is an expression (see the RUBY note above)
    {
        return true;
    }
    for( const LangImportContainers& e : kImportContainersByLang )
    {
        if( e.lang == lang )
        {
            return isOneOf( type, e.nodes );
        }
    }
    return false;
}

// Nesting bound for the container descent. Real preprocessor guards nest a handful deep (the deepest in
// any corpus measured here is 4); Python spends TWO levels per indent (statement + block), so this bound
// has to clear ~2x the deepest plausible indentation, not the guard depth. 256 is far past either and
// exists only so a hostile or generated file cannot turn the walk into unbounded heap-stack growth.
// Exceeding it DEGRADES — deeper imports are simply not captured, the file still indexes — never fails.
constexpr std::uint16_t kMaxImportContainerDepth = 256;

// ONE import/include directive node → the written specifier, or empty when this node is not a directive
// at all. Split out of captureIncludes so the walk that FINDS directives and the per-grammar table that
// READS them stay separately readable — the walk is one shape, this is one branch per grammar spelling.
//
// Node types confirmed per grammar: Swift import_declaration; Rust use_declaration + mod_item; plus the kParserVer-81 four (bash
// `command`, lua `function_call`, ruby `call`, elixir `call`). LEVER-B B0: non-C imports capture the
// CLEAN written specifier via grammar child fields (module path / quoted specifier / use argument), not a
// sliced clause — the sound resolver input.
//
// #358: the C-family rows are GONE from this list, and so is Go's (the Go `import_declaration` clause is read by
// the DepDialect::Go normaliser; only Swift still reaches the `import_declaration` branch below). C++ preproc_include (path field, "" local vs <>
// external) and C++ preproc_call with directive `#import` are captured as `@import.path` by the grammar's
// own query and read by the DepDialect::CFamily normaliser (src/ingest_importcap.h), so this function is
// never asked about a C-family node. The TS/JS rows (import_statement `source:`, the export_statement
// re-export, the CommonJS / dynamic call_expression) went the same way: `@import.path` in
// queries/{typescript,tsx,javascript}/tags.scm, DepDialect::Web normaliser. What is left is every language
// whose extraction needs the walk's own frame state — which is also the list of languages that have NOT
// moved over yet. Python's imports and bindings now use the capture path too (#358).
//
// `lang` exists for the language-gated branches: `call_expression` / `call` / `command` are node types in
// most of our grammars, and a C++ or Rust function that happens to be named `require` must never
// manufacture a dependency edge. The language gate makes that impossible by construction rather than by
// relying on where the walk goes.
//
// `isLazy` (Ruby since parser version 82/83; TS/JS since kParserVer 72, now computed in ingest_importcap.h):
// true when `insideFn` says this call sits inside a closure container — see the Ruby closure kinds and
// captureIncludes' `insideFn` propagation below — or when the directive is a Ruby `autoload`. Allocates a std::string →
// not noexcept. `isSymbolic` (parser version 82, Ruby only): the target is a CONSTANT resolved through the
// corpus's own class/module index, never a path — see model.h Include::isSymbolic.
//
// There is deliberately NO `isAngle` here any more. It was C-family-only (`<x.h>` vs `"x.h"`), the two arms
// that set it are the ones #358 deleted, and the CFamily normaliser writes Include::isAngle straight onto
// the record it builds (src/ingest_importcap.h). A field no path can set is a lie in the type, so it is
// gone rather than documented as always-false.
struct DirectiveTarget { std::string target; bool isLazy; bool isSymbolic; bool isReceiver; };

// The written CLAUSE of an `import_declaration` — the declaration's own text with its leading keyword
// dropped (everything after the first space), at most 96 bytes, trailing `;` / space / newline / CR
// trimmed. This is the Include target Go has always carried (`"fmt"`, `f "fmt"`, `. "x"`, `_ "x"`, or a
// whole `( … )` group collapsed to ONE record), and Swift's `import Foundation`. Shared by the Swift walk
// branch below and by the DepDialect::Go normaliser (src/ingest_importcap.h) so the two cannot drift; the
// quirks are PRE-EXISTING and preserved byte-for-byte on purpose (#358 is a pure refactor): the keyword is
// dropped at a SPACE, so `import<TAB>"os"` keeps the word `import`; a group is cut at 96 bytes, mid
// character if it lands there; a tab is not trimmed. Empty for an empty or out-of-range span.
std::string importClauseTarget( TSNode n, std::string_view src )
{
    std::string        target;
    const std::uint32_t a = ts_node_start_byte( n ), b = ts_node_end_byte( n );
    if( a < b && b <= src.size() )
    {
        std::string_view s  = src.substr( a, b - a );
        const std::size_t sp = s.find( ' ' );                        // drop the leading keyword
        if( sp != std::string_view::npos )
        {
            s = s.substr( sp + 1 );
        }
        target.assign( s.data(), s.size() < 96 ? s.size() : 96 );
        while( !target.empty() && ( target.back() == ';' || target.back() == ' ' || target.back() == '\n' || target.back() == '\r' ) )
        {
            target.pop_back();
        }
    }
    return target;
}

// `insideFn` is the walk's sticky "inside a closure" bit, now read by Ruby alone (a constant receiver written
// inside a method / lambda / block is lazy). TS/JS used to be the other reader: its require()/import() branch
// moved to `@import.path` (#358), whose lazy bit is re-derived from ancestry in src/ingest_importcap.h.
DirectiveTarget directiveTargetOf( TSNode n, const char* t, std::string_view src, Lang lang, bool insideFn )
{
    std::string target;
    bool        isLazy     = false;
    bool        isSymbolic = false;
    bool        isReceiver = false;

    if( kindIs( t, "command" ) && lang == Lang::Bash )              // Bash `source x.sh` / `. x.sh`
    {
        target = bashSourceTarget( n, src );
    }
    else if( kindIs( t, "function_call" ) && lang == Lang::Lua )         // Lua `require "a.b"`
    {
        target = luaRequireTarget( n, src );
    }
    else if( kindIs( t, "call" ) && lang == Lang::Ruby )                 // Ruby `require_relative "x"` / `require "x"` / `load "x"`
    {
        target = rubyRequireTarget( n, src );
        if( target.empty() && rubyNamedDirective( n, src, kRubyConstantDirectives ) == "autoload" )   // parser version 82: `autoload :Name[, "path"]`
        {
            target = rubyAutoloadTarget( n, src, isSymbolic );
            isLazy = !target.empty();   // an autoload is lazy by definition — the file loads on first use
        }
        if( target.empty() )                                                       // parser version 83: `User.find`, `App::Mailer.deliver`
        {
            target     = rubyReceiverTarget( n, src );                             // empty for every receiver-less call, so the
            isSymbolic = !target.empty();                                          // include/extend/prepend group below still runs
            isReceiver = isSymbolic;
            isLazy     = isSymbolic && insideFn;                                   // inside a closure (kRubyClosureContainers) ⇒ lazy
        }
        // include/extend/prepend name N constants and are emitted by captureIncludes through rubyMixinTargets.
    }
    else if( kindIs( t, "superclass" ) && lang == Lang::Ruby )           // Ruby `class X < Base` (parser version 82)
    {
        target     = rubySuperclassTarget( n, src );
        isSymbolic = !target.empty();
    }
    else if( kindIs( t, "call" ) && lang == Lang::Elixir )               // Elixir `alias`/`import`/`require`/`use`
    {
        // `call` is the node type of EVERY Elixir expression including `defmodule`, so the four-keyword
        // gate inside elixirDirectiveTarget is the whole guard — the same posture as the TS/JS
        // call_expression branch above. The `MyApp.{A, B}` group form returns empty here and is emitted
        // by captureIncludes through elixirAliasGroup, one Include per member.
        target = elixirDirectiveTarget( n, src );
    }
    else if( kindIs( t, "import_header" ) && lang == Lang::Kotlin )   // Kotlin `import a.b.C` / `import a.b.*`
    {
        // No `source:`/`name:` field (this grammar exposes none on import_header — verified against
        // node-types.json, same reason kotlinEnclosingScopeOf walks positionally): find the flat
        // `identifier` child and take its WHOLE span, preserving the written dotted module head. That span already covers every dotted segment (`kotlin.math.max`), including the
        // wildcard case (`import a.b.*` has `identifier`="a.b" plus a separate wildcard_import
        // sibling this branch does not need to read) and the aliased case (`import a.b.C as D` has
        // `identifier`="a.b.C" plus a separate import_alias sibling naming "D" — the alias is not
        // resolved here, matching every other language's import branch above: none of them resolve
        // a rename either, they all just name the imported target).
        if( const TSNode id = firstChildOfType( n, "identifier" );  !ts_node_is_null( id ) )
        {
            target = importSpecifierText( id, src );
        }
    }
    else if( kindIs( t, "use_declaration" ) )                  // Rust `use crate::a::b;`
    {
        // argument:(scoped_identifier|scoped_use_list|identifier|…)  → `crate::a::b`. A brace group
        // `crate::{a, b}` is kept verbatim; the resolver degrades on it (no unique single-file hit).
        if( const TSNode arg = fieldChild( n, NodeField::Argument );  !ts_node_is_null( arg ) )
        {
            target = importSpecifierText( arg, src );
        }
    }
    else if( kindIs( t, "mod_item" ) )                        // Rust `mod x;` (module-file declaration)
    {
        // A body-LESS `mod x;` declares module `x` in a sibling file (`x.rs` or `x/mod.rs`); a `mod x { … }`
        // with a body is INLINE (no file) → skip it. Prefix `mod:` so the Rust resolver applies the
        // module-file rule, distinct from a bare `use x;`. name:(identifier) → `x`.
        if( ts_node_is_null( fieldChild( n, NodeField::Body ) ) )
        {
            if( const TSNode nm = fieldChild( n, NodeField::Name );  !ts_node_is_null( nm ) )
            {
                if( std::string bare = importSpecifierText( nm, src );  !bare.empty() )
                {
                    target = "mod:" + bare;
                }
            }
        }
    }
    else if(    kindIs( t, "import_declaration" ) )            // Swift — captured but NOT precise-resolved
    {
        // #358: Go moved onto `@import.path` (queries/go/tags.scm + the DepDialect::Go normaliser in
        // src/ingest_importcap.h), so this branch is reached by Swift ALONE now. The clause reader is the
        // one both languages shared and is kept as ONE function (importClauseTarget) rather than copied:
        // Swift (whole-module, no path) is DEFERRED in the precise resolver, and its slice has its own
        // landing. Keep the best-effort target for --uses / --deps back-compat.
        target = importClauseTarget( n, src );
    }
    else if( kindIs( t, "namespace_use_declaration" ) )
    { // PHP `use Foo\Bar;` / `use Foo\Bar as Baz;` / `use function Foo\bar;` / `use Foo\{A, B};`
        // Captured for --uses / --deps visibility, NEVER precise-resolved: PHP has no entry in
        // resolve.h's includeLangOf table, so it falls through to IncludeLang::Other exactly as Java and
        // C# do. The reason is the same one stated there — a PHP namespace does not map 1:1 onto a file
        // (PSR-4 maps it onto a DIRECTORY through a composer.json `autoload` block this tool does not
        // read), so there is no sound string→fileId rule to write, and a wrong narrow is worse than none.
        target = phpUseTarget( n, src );                                 // see phpUseTarget for the shape rationale
    }
    return { std::move( target ), isLazy, isSymbolic, isReceiver };
}

// Capture #include / import directives (physical dependencies) by walking the file's top-level nodes —
// and the bodies of anything that WRAPS a directive, which tree-sitter does not flatten: preprocessor
// conditionals in C# (the C family and TS/JS read `@import.path` instead, #358), and ordinary language
// constructs in Python / Rust / C# (see isImportContainer). Each node is read by directiveTargetOf above.
// kParserVer 72 cost note (HISTORICAL for TS/JS since #358, which retired this walk for them — the cost is gone
// with it): TS/JS's kJsImportContainers included call_expression/object/arguments — containers a require()
// sits under with no other purpose — so the walk over a TS/JS file approached full AST size rather than
// "top-level statements only".
// ABS-3: each directive ALSO emits an import-role RawRef (name = the importable final segment) so the
// use-site index reports import sites. The ref is file-scope (fromSymbol=kNoNode) — that is correct for
// a directive at any container depth, and it NEVER enters the call graph (role != Call → skipped in
// buildGraph). The ref's line comes from the DIRECTIVE node, never from its enclosing `#if` or body.
// The DISCLOSE sink every extraction pass shares for ONE file: a pass that could not extract all of the file's facts
// (a nesting bound it will not descend past, a tags query that is not available) says so here, and the parse worker
// turns a short file into its --skipped row (why="extract-partial") and keeps its facts out of the cache, so a warm run
// re-extracts rather than reusing a partial answer as a whole one.
struct ExtractShortfall
{
    enum class DisclosureWhy : std::uint8_t
    {
        TagsQueryUnavailable,     // the grammar's tags query was not prewarmed: no definition was extracted
        ElixirScopeTooDeep,       // an Elixir module/alias chain past the resolver's depth bound: scope or name lost
        ImportNestingTooDeep,     // imports nested past kMaxImportContainerDepth containers: the deeper ones not captured
        AstroFrontmatterUnterminated,   // an .astro opened a `---` fence and never closed it: its frontmatter is not extracted
        RestUnitsCapped,          // a reST file past kMaxRestUnits or kMaxRestDepth: later units stay in the whole-file node
        MacroArgsNestedTooDeep,   // Rust macro arguments nested past kMacroArgNestingDepth: the deeper calls are not captured
        MacroTemplateArgsTooLong,   // a C++ #define body's `<..>` ran past kMacroTemplateArgsMaxBytes: a call behind it is not captured
        SmaliMethodUnqualified,   // a smali method_definition had no enclosing class identifier: that method is not indexed
        TreeDeeperThanQueryRange,   // a node sits deeper than kQueryEngineMaxStartDepth (ingest.h): every query over the tree may lose captures
    };
    bool isShort = false;
    void disclose( DisclosureWhy ) noexcept   // every reason records the same fact
    {
        isShort = true;
    }
};

void discloseMacroTemplateArgsCap( ExtractShortfall& shortfall )
{
    DISCLOSE( shortfall, ExtractShortfall::DisclosureWhy::MacroTemplateArgsTooLong,
              "ingest: a #define body's template argument list ran past the scan bound — a call behind it is not captured (--skipped why=extract-partial)" );
}

// Does a visible node of the tree under `root` sit more than `limit` visible levels below it (root = depth 0)? The query
// engine counts depth the same way (query.c ts_query_cursor__advance: +1 per VISIBLE child entered, which is the child set
// the cursor yields). A node at depth d whose subtree holds n visible nodes (itself included, ts_node_descendant_count, a
// stored count) reaches depth d + n - 1 at most, so:
//   * the root's O(1) count settles every tree under limit + 1 visible nodes — every ordinary file;
//   * past that, only a "heavy" node (one whose own count could still reach past `limit`) is ever entered: each heavy node's
//     children are read once and its heavy children kept on a work list, so the walk is bounded by the tree size and in
//     practice is a single spine (a 70 000-term expression chain), never a second full walk of the file.
// The limit is an argument so a test can ask it at a small depth (vendorpatchcheck arm N, RIPWIRE_TEST_QUERY_DEPTH_LIMIT);
// 64-bit arithmetic, so limit = UINT32_MAX cannot wrap.
inline bool treeDeeperThan( TSNode root, std::uint32_t limit )
{
    const auto canReachPast = [ limit ]( TSNode node, std::uint64_t depth )
    {
        return depth + std::uint64_t( ts_node_descendant_count( node ) ) - 1u > std::uint64_t( limit );
    };
    if( ts_node_is_null( root ) || !canReachPast( root, 0u ) )
    {
        return false;
    }
    std::vector<std::pair<TSNode, std::uint64_t>> heavy{ { root, 0u } };   // nodes that canReachPast, with their depth
    ChildCursor cursor( root );   // one cursor for the whole walk: nothing below recurses
    while( !heavy.empty() )
    {
        const auto [ node, depth ] = heavy.back();
        heavy.pop_back();
        if( depth > std::uint64_t( limit ) )
        {
            return true;
        }
        forEachChild( node, cursor.cur, [ &, depth = depth ]( TSNode child )
        {
            if( canReachPast( child, depth + 1u ) )
            {
                heavy.emplace_back( child, depth + 1u );
            }
            return true;
        } );
    }
    return false;
}

void captureIncludes( TSNode root, Lang lang, std::uint32_t fileId, std::string_view src, std::vector<Include>& incs, std::vector<RawRef>& refs,
                      std::vector<RawBind>& binds, std::vector<ConstOpen>& constOpens, ExtractShortfall& shortfall )
{
    ChildCursor         cursor( root );
    std::vector<TSNode> kids;
    kids.reserve( 64 );
    collectChildren( root, cursor.cur, kids );   // root's width is file-controlled — never index it (O(C²))

    // Iterative pre-order walk. An EXPLICIT frame stack, not recursion: worker threads get 512 KB stacks
    // on macOS, so a deep AST overflows the call stack well inside any depth guard — cc_walk above makes
    // the same choice for the same reason. Children are pushed in REVERSE so pops preserve left-to-right
    // order, which keeps `incs`/`refs` in SOURCE order: the determinism contract is byte-identity, and an
    // order that depended on the walk shape would break it. Only ALLOWLISTED containers are entered, so a
    // language whose imports are top-level by rule (Go, Java) still costs exactly the old scan.
    // `insideFn` (kParserVer 72, TS/JS; Ruby's closure kinds since 83): true once the walk has descended through a
    // function-body container (isFunctionLike) — sticky for every descendant, never cleared, exactly like `depth`
    // is monotonic. It rides the frame rather than being recomputed from ancestry because the walk never
    // keeps the ancestor chain around: this is the one bit of it a lazy-require call needs. #358: TS/JS no longer
    // walks (its lazy bit is re-derived from ancestry in ingest_importcap.h), so Ruby is its only reader here.
    // `openIdx` (parser version 83, Ruby only): the index in `constOpens` of the innermost class/module open the
    // frame sits inside — kNoOpenIdx at file level. It rides the frame for the same reason `insideFn` does (the
    // walk keeps no ancestor chain) and exists for the RECEIVER DEDUPE: a constant receiver is recorded once per
    // (file, innermost open, written name). Zeitwerk loads a constant once per process, on its first reference;
    // the second `User.find` in the same body is not a new dependency. The nesting is IN the key because `User`
    // under `module Admin` and `User` under the enclosing module may be two different constants — resolve.h
    // decides which by the same containment, so the two records it receives are exactly the two it can tell apart.
    constexpr std::uint32_t kNoOpenIdx = std::numeric_limits<std::uint32_t>::max();
    struct IncFrame { TSNode node; std::uint16_t depth; bool insideFn; std::uint32_t openIdx; };
    std::vector<IncFrame> stack;
    stack.reserve( 64 );
    for( std::size_t i = kids.size(); i > 0; --i )
    {
        stack.push_back( { kids[i - 1], 0, false, kNoOpenIdx } );   // nothing is inside a function or an open at the file root
    }
    HashMap<std::string, std::uint32_t> seenConstUses;   // (openIdx '\x1f' written) → index in incs; per file, constant USES only

    while( !stack.empty() )
    {
        const IncFrame frame = stack.back();
        stack.pop_back();
        FUSEPROBE_BUMP( kInc );
        FUSEPROBE_POP();
        const TSNode n = frame.node;
        const char*  t = ts_node_type( n );

        // READ, then DESCEND — both, never either/or. Rust's `mod_item` is the reason: a body-LESS
        // `mod x;` is itself a directive (emitted as `mod:x`, the module-FILE declaration) while a
        // `mod x { … }` is a container whose body holds `use`s. A walk that treated container-ness as a
        // reason to skip the read would silently drop every Rust module-file declaration in the corpus.
        // For every other container the read simply returns empty, so one uniform order covers all of them.
        auto [ target, isLazy, isSymbolic, isReceiver ] = directiveTargetOf( n, t, src, lang, frame.insideFn );

        // parser version 82: every Ruby class/module OPEN is recorded for resolve.h's constant index — the span
        // (nesting by containment), the own-body bit, the name as written (model.h ConstOpen). `class`/`module`
        // are containers, so the walk already stands on every open it needs to record; a `class << self` is a
        // singleton_class, not an open of a constant, and is not here.
        std::uint32_t childOpenIdx = frame.openIdx;
        if( lang == Lang::Ruby && ( kindIs( t, "class" ) || kindIs( t, "module" ) ) )
        {
            if( const TSNode nm = fieldChild( n, NodeField::Name ); !ts_node_is_null( nm ) )
            {
                if( std::string written = rubyConstantText( nm, src ); !written.empty() )
                {
                    ConstOpen co;
                    co.fileId        = fileId;
                    co.startByte     = ts_node_start_byte( n );
                    co.endByte       = ts_node_end_byte( n );
                    co.namespaceOnly = rubyNamespaceOnly( n );
                    co.written       = std::move( written );
                    constOpens.push_back( std::move( co ) );
                    childOpenIdx = static_cast<std::uint32_t>( constOpens.size() - 1 );   // everything under n is inside this open
                }
            }
        }

        if( isImportContainer( lang, t ) )
        {
            // `#else`/`#elif`/`#elifdef` hang off their `#if` as the `alternative:` child, and Python's
            // `elif_clause`/`else_clause` hang off their `if_statement` the same way, so one uniform
            // descent reaches every arm of a chain — no separate alternative-following pass.
            if( frame.depth >= kMaxImportContainerDepth )
            {
                DISCLOSE( shortfall, ExtractShortfall::DisclosureWhy::ImportNestingTooDeep,
                          "ingest: import-container nesting past the depth bound — deeper imports not captured" );
            }
            else
            {
                // kParserVer 72: crossing a function-body KIND flips `insideFn` for every descendant of n —
                // sticky, so a nested closure inside an already-lazy function stays lazy, never resets.
                const bool childInsideFn = frame.insideFn || isFunctionLike( lang, t );
                collectChildren( n, cursor.cur, kids );   // safe: the seed iteration above is finished
                for( std::size_t i = kids.size(); i > 0; --i )
                {
                    stack.push_back( { kids[i - 1], static_cast<std::uint16_t>( frame.depth + 1 ), childInsideFn, childOpenIdx } );
                }
            }
        }

        // One directive's emission — the Include record plus its ABS-3 import-role use-site ref. A LAMBDA
        // rather than the straight-line block it used to be for exactly one reason: an Elixir
        // `alias MyApp.{Bar, Baz}` is ONE directive node naming N modules, so N records come off it and
        // the second one cannot be written by falling through this code once.
        const auto emitDirective = [ & ]( std::string tgt, bool symbolic, bool lazy, bool valueUse )
        {
            // import-role use-site ref: name = the importable final segment (skip when the target has no
            // identifier head, e.g. a relative `../x` whose head strips to empty → nothing to resolve).
            // A SYMBOLIC (Ruby constant) target emits none: this round is FILE edges only (the same round
            // floor the kParserVer 81 languages state), and importName would read `A::B` as `A`.
            if( std::string nm = symbolic ? std::string{} : importName( tgt ); !nm.empty() )
            {
                RawRef r;
                r.fileId    = fileId;
                r.startByte = ts_node_start_byte( n );   // the DIRECTIVE, not its enclosing #if → file-scope attribution
                r.line      = ts_node_start_point( n ).row + 1;
                r.role      = RefRole::Import;
                r.name      = nm;
                refs.push_back( std::move( r ) );
            }
            // The site byte. A Ruby `superclass` carries its CLASS's own start byte: the superclass expression is
            // evaluated in the ENCLOSING scope (Ruby has not opened the class yet), and resolve.h's containment
            // is strict at the start, so that byte reads as outside the class — the nesting Ruby actually uses.
            const bool          superclassSite = ( lang == Lang::Ruby && kindIs( t, "superclass" ) );
            const std::uint32_t siteByte       = superclassSite ? ts_node_start_byte( parentOf( n ) ) : ts_node_start_byte( n );
            incs.push_back( { fileId, /*isAngle*/ false, lazy, symbolic, siteByte, valueUse, std::move( tgt ) } );
        };
        // The constant-USE dedupe (parser version 83 for receivers; arguments and rescue classes joined at 93). Key =
        // innermost open + the name as written; the FIRST occurrence in source order carries the byte. The lazy bit is
        // the AND over every occurrence (parser version 86): a receiver inside a method written ABOVE the same receiver
        // at class-body level used to leave the directive lazy, and resolve.h's pair rule — one load-time directive
        // makes the pair load-time — then never saw the load-time site, so the structure lost a real dependency and
        // the answer depended on statement order. A later load-time site clears the retained record's bit — and since
        // 93 the site may be of a different KIND: a `rescue Errors::Bust` (always lazy) above an `Errors::Bust.new` at
        // class-body level is one load-time directive. Declarative directives never come through here: each
        // `include`/`< Base`/`autoload` IS a statement, one record per occurrence.
        // `valueUse` (Include::isValueUse) is the AND over occurrences too, in the other direction: a record stays
        // import evidence for the call narrow only while EVERY occurrence is a receiver; one argument or rescue
        // site beside a receiver of the same name leaves the receiver's evidence standing (the bit clears), and a
        // value-only record never gains it.
        const auto emitConstUse = [ & ]( std::string tgt, bool lazy, bool valueUse )
        {
            std::string key = std::to_string( frame.openIdx );
            key += '\x1f';
            key += tgt;
            if( auto [ it, fresh ] = seenConstUses.try_emplace( std::move( key ), 0u ); fresh )
            {
                emitDirective( std::move( tgt ), true, lazy, valueUse );
                it->second = static_cast<std::uint32_t>( incs.size() - 1 );
            }
            else
            {
                if( !lazy )
                {
                    incs[ it->second ].isLazy = false;
                }
                if( !valueUse )
                {
                    incs[ it->second ].isValueUse = false;
                }
            }
        };

        if( !target.empty() && isReceiver )
        {
            emitConstUse( std::move( target ), isLazy, false );
        }
        else if( !target.empty() )
        {
            emitDirective( std::move( target ), isSymbolic, isLazy, false );
        }
        else if( lang == Lang::Ruby && kindIs( t, "call" ) )
        {
            // `include A, B` / `extend M` / `prepend P` (parser version 82): N constants off one directive node, in
            // SOURCE order, each a symbolic Include — the Ruby twin of the Elixir alias group below. The ANCESTOR half
            // of the same directive (the inherit reference each constant mints) is read by the shared base-relations
            // path from queries/ruby/tags.scm's @reference.mixin captures since slice 4a.
            const std::vector<TSNode> mixins = rubyMixinTargets( n, src );
            for( const TSNode member : mixins )
            {
                emitDirective( rubyConstantText( member, src ), true, isLazy, false );
            }
        }
        else if( lang == Lang::Ruby && kindIs( t, "argument_list" ) )
        {
            // Parser version 93: the constant ARGUMENTS of a call / super / yield — lazy exactly when a receiver on
            // this frame would be (inside a kRubyClosureContainers kind), load-time at class-body or file level.
            for( std::string& constant : rubyArgumentTargets( n, src ) )
            {
                emitConstUse( std::move( constant ), frame.insideFn, true );
            }
        }
        else if( lang == Lang::Ruby && kindIs( t, "rescue" ) )
        {
            // Parser version 93: the RESCUE classes — lazy whatever the frame says (see rubyRescueTargets).
            for( std::string& constant : rubyRescueTargets( n, src ) )
            {
                emitConstUse( std::move( constant ), true, true );
            }
        }
        else if( lang == Lang::Elixir && kindIs( t, "call" ) )
        {
            // The multi-alias group. Members come out in SOURCE order (elixirAliasGroup walks the tuple's
            // named children left to right), so `incs` stays source-ordered and the determinism contract
            // holds exactly as it does for the single-target path.
            for( std::string& member : elixirAliasGroup( n, src ) )
            {
                emitDirective( std::move( member ), false, isLazy, false );
            }
        }
    }
}
}   // namespace — ingest_relations.h section of ingest.cpp

}   // namespace rw
