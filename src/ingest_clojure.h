#pragma once

#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_clojure.h is a section of ingest.cpp; include it only there"
#endif

namespace rw
{
namespace
{

struct ClojureDefinitionShape
{
    bool    matches = false;
    SymKind kind    = SymKind::Other;
};

std::string_view clojureListHead( TSNode list, std::string_view src ) noexcept
{
    if( ts_node_is_null( list ) )
    {
        return {};
    }
    // An anonymous function literal `#(f %)` reads as `(fn* [x] (f x))`, so its head is a call head too (#548 arm 2).
    const char* listKind = ts_node_type( list );
    if( !kindIs( listKind, "list_lit" ) && !kindIs( listKind, "anon_fn_lit" ) )
    {
        return {};
    }
    // The head is the first named child that is not a comment, a `#_` discard or reader metadata (`^:tag`, `^{…}`):
    // the same leading slot queries/clojure/tags.scm's call pattern skips.
    const std::uint32_t childCount = ts_node_named_child_count( list );
    for( std::uint32_t childIndex = 0; childIndex < childCount; ++childIndex )
    {
        const TSNode child = ts_node_named_child( list, childIndex );
        const char*  kind  = ts_node_type( child );
        if( kindIs( kind, "comment" ) || kindIs( kind, "dis_expr" ) || kindIs( kind, "meta_lit" ) )
        {
            continue;
        }
        return kindIs( kind, "sym_lit" ) ? nodeTextOf( child, src ) : std::string_view{};
    }
    return {};
}

// Reader decorations occupy grammar children but not Clojure form slots.
template< class Fn >
void clojureMetricForms( TSNode n, const Fn& visit )
{
    int formIndex = 0;
    ChildCursor cursor( n );
    forEachNamedChild( n, cursor.cur, [ & ]( TSNode child )
    {
        const char* kind = ts_node_type( child );
        if( kindIs( kind, "comment" ) || kindIs( kind, "dis_expr" ) || kindIs( kind, "meta_lit" ) )
        {
            return true;
        }
        return visit( child, formIndex++ );
    } );
}

// Only binding positions count: map lookup keys and :or defaults are data, not declarations.
bool clojureBindingNames( TSNode pattern, std::string_view name, std::string_view src, int depth = 0 ) noexcept
{
    const char* kind = ts_node_type( pattern );
    if( kindIs( kind, "sym_lit" ) )
    {
        return nodeTextOf( pattern, src ) == name;
    }
    if( !kindIs( kind, "vec_lit" ) && !kindIs( kind, "map_lit" ) )
    {
        return false;
    }
    if( depth >= 64 )
    {
        return true;   // an uninspected binding may shadow the head; do not invent a decision
    }
    bool found = false;
    TSNode key {};
    clojureMetricForms( pattern, [ & ]( TSNode child, int index )
    {
        if( kindIs( kind, "vec_lit" ) )
        {
            found = clojureBindingNames( child, name, src, depth + 1 );
        }
        else if( index % 2 == 0 )
        {
            key = child;
        }
        else
        {
            const auto text = nodeTextOf( key, src );
            const bool names = text == ":keys" || text == ":syms" || text == ":strs" || text == ":as";
            found = names ? clojureBindingNames( child, name, src, depth + 1 )
                          : ( !kindIs( ts_node_type( key ), "kwd_lit" ) && clojureBindingNames( key, name, src, depth + 1 ) );
        }
        return !found;
    } );
    return found;
}

bool clojureFunctionHead( std::string_view head ) noexcept
{
    constexpr std::string_view heads[] = { "defn", "defn-", "defmacro", "defmethod", "fn", "fn*" };
    return std::find( std::begin( heads ), std::end( heads ), head ) != std::end( heads );
}

// Sequential bindings become visible after their initializer; comprehension :let clauses use the same rule.
bool clojureVectorBinds( TSNode bindings, std::string_view name, std::string_view src, std::uint32_t site, int depth = 0 ) noexcept
{
    if( !kindIs( ts_node_type( bindings ), "vec_lit" ) )
    {
        return false;
    }
    if( depth >= 64 )
    {
        return true;   // conservatively keep an uninspected binding from inventing a decision
    }
    bool found = false;
    TSNode pattern {};
    clojureMetricForms( bindings, [ & ]( TSNode form, int slot )
    {
        if( slot % 2 == 0 ) { pattern = form; }
        else if( nodeTextOf( pattern, src ) == ":let" ) { found = clojureVectorBinds( form, name, src, site, depth + 1 ); }
        else if( site >= ts_node_end_byte( form ) ) { found = clojureBindingNames( pattern, name, src ); }
        return !found;
    } );
    return found;
}

bool clojureScopeBinds( TSNode scope, std::string_view name, std::string_view src, std::uint32_t site ) noexcept
{
    constexpr std::string_view bindingHeads[] = {
        "let", "let*", "loop", "loop*", "if-let", "when-let", "if-some", "when-some", "doseq", "for", "dotimes", "with-open"
    };
    const auto head = clojureListHead( scope, src );
    bool found = false;
    if( head == "catch" )
    {
        clojureMetricForms( scope, [ & ]( TSNode child, int index )
        {
            if( index == 2 ) { found = clojureBindingNames( child, name, src ); }
            return index < 2;
        } );
        return found;
    }
    const TSNode parent = parentOf( scope );
    const bool function = clojureFunctionHead( head )
                          || ( head.empty() && clojureFunctionHead( clojureListHead( parent, src ) ) )
                          || ( !ts_node_is_null( parent ) && kindIs( ts_node_type( parent ), "vec_lit" )
                               && clojureListHead( parentOf( parent ), src ) == "letfn" );
    const bool binding = std::find( std::begin( bindingHeads ), std::end( bindingHeads ), head ) != std::end( bindingHeads );
    if( !function && !binding && head != "letfn" )
    {
        return false;
    }
    clojureMetricForms( scope, [ & ]( TSNode child, int index )
    {
        if( ( head == "fn" || head == "fn*" ) && index == 1 && kindIs( ts_node_type( child ), "sym_lit" ) )
        {
            found = nodeTextOf( child, src ) == name;
            return !found;
        }
        if( head == "defmethod" && index < 3 ) { return true; }
        const bool vector = kindIs( ts_node_type( child ), "vec_lit" );
        if( head.empty() && index == 0 && !vector ) { return false; }   // only a leading parameter vector makes an arity clause
        if( !vector ) { return true; }
        if( function )
        {
            found = site >= ts_node_end_byte( child ) && clojureBindingNames( child, name, src );
        }
        else if( head == "letfn" )
        {
            clojureMetricForms( child, [ & ]( TSNode form, int )
            {
                found = clojureListHead( form, src ) == name;
                return !found;
            } );
        }
        else
        {
            found = clojureVectorBinds( child, name, src, site );
        }
        if( found && ( head == "if-let" || head == "if-some" ) )
        {
            clojureMetricForms( scope, [ & ]( TSNode form, int slot )
            {
                if( slot == 3 && site >= ts_node_start_byte( form ) ) { found = false; }
                return slot < 3;
            } );
        }
        return false;   // this scope's first parameter/binding vector is the only one
    } );
    return found;
}

// Reuse the unbounded ancestor filter: a shadowed head is inert as a keyword, while its arguments stay live.
bool clojureHeadIsLocal( TSNode n, std::string_view name, std::string_view src ) noexcept
{
    return inInertRegion( n, [ & ]( TSNode scope, TSNode )
    {
        return kindIs( ts_node_type( scope ), "list_lit" ) && clojureScopeBinds( scope, name, src, ts_node_start_byte( n ) )
                   ? InertBoundary::Inert : InertBoundary::None;
    } );
}

std::uint32_t clojureSimpleArms( TSNode n, std::string_view head, std::string_view src ) noexcept
{
    const int prefix = head == "cond" ? 1 : ( head == "condp" ? 3 : 2 );
    int formCount = 0;
    bool simple = true;
    clojureMetricForms( n, [ & ]( TSNode child, int index )
    {
        formCount = index + 1;
        if( index >= prefix )
        {
            const auto text = nodeTextOf( child, src );
            if( head == "condp" && text == ":>>" ) { simple = false; }
            if( ( index - prefix ) % 2 == 0 )
            {
                if( head == "cond" && text == ":else" ) { simple = false; }
                if( head == "case" )
                {
                    const char* kind = ts_node_type( child );
                    simple = simple && ( kindIs( kind, "sym_lit" ) || kindIs( kind, "kwd_lit" ) || kindIs( kind, "num_lit" )
                                         || kindIs( kind, "str_lit" ) || kindIs( kind, "char_lit" ) || kindIs( kind, "bool_lit" ) || kindIs( kind, "nil_lit" ) );
                }
            }
        }
        return true;
    } );
    // KNOWN GAP #874: :>>, trailing defaults and composite case labels need a clause parser.
    // Keep container nesting, but do not guess arm counts for these layouts (test/clojurecheck.sh).
    const int tailCount = formCount - prefix;
    return simple && tailCount >= 0 && tailCount % 2 == 0 ? static_cast<std::uint32_t>( tailCount / 2 ) : 0u;
}

CcKeywordFacts clojureControlFacts( TSNode n, std::string_view src ) noexcept
{
    const char* kind = ts_node_type( n );
    if( kindIs( kind, "quoting_lit" ) || kindIs( kind, "syn_quoting_lit" ) || kindIs( kind, "dis_expr" ) || kindIs( kind, "meta_lit" ) )
    {
        return { 0, false, true };
    }
    // A case test is a literal, even when it looks like a control list. The last unpaired form is a default expression.
    const TSNode parent = parentOf( n );
    if( clojureListHead( parent, src ) == "case" && !clojureHeadIsLocal( parent, "case", src ) )
    {
        int index = -1;
        int formCount = 0;
        clojureMetricForms( parent, [ & ]( TSNode child, int slot )
        {
            if( ts_node_eq( child, n ) ) { index = slot; }
            formCount = slot + 1;
            return true;
        } );
        if( index >= 2 && index % 2 == 0 && index < formCount - 1 )
        {
            return { 0, false, true };
        }
    }
    const auto head = clojureListHead( n, src );
    if( head == "quote" || head == "comment" )
    {
        return { 0, false, true };
    }
    constexpr std::string_view decisions[] = {
        "if", "if-not", "when", "when-not", "if-let", "when-let", "if-some", "when-some", "doseq", "for", "dotimes", "while", "loop"
    };
    const bool decision = std::find( std::begin( decisions ), std::end( decisions ), head ) != std::end( decisions );
    const bool container = head == "cond" || head == "condp" || head == "case";
    if( ( !decision && !container ) || clojureHeadIsLocal( n, head, src ) )
    {
        return {};
    }
    return { decision ? 1u : clojureSimpleArms( n, head, src ), true, false };
}

// Temporary keyword-head table: CONTRIBUTING slice 5a moves these decisions into tags-pass predicates.
ClojureDefinitionShape clojureDefinitionShape( TSNode list, std::string_view src ) noexcept
{
    const std::string_view head = clojureListHead( list, src );
    if( head == "ns" )                                     { return { true, SymKind::Other }; }
    if( head == "def" || head == "defonce" )              { return { true, SymKind::Var }; }
    if( head == "defn" || head == "defn-" || head == "defmulti" || head == "defmethod" )
    {
        return { true, SymKind::Function };
    }
    if( head == "defmacro" )                               { return { true, SymKind::Macro }; }
    if( head == "defprotocol" || head == "definterface" ) { return { true, SymKind::Interface }; }
    if( head == "defrecord" || head == "deftype" )        { return { true, SymKind::Class }; }
    return {};
}

bool clojureDeclarationMethod( TSNode list, std::string_view src ) noexcept
{
    const TSNode parent = parentOf( list );
    if( ts_node_is_null( parent ) || std::strcmp( ts_node_type( parent ), "list_lit" ) != 0 )
    {
        return false;
    }
    const std::string_view owner = clojureListHead( parent, src );
    return owner == "defprotocol" || owner == "definterface" || owner == "defrecord" || owner == "deftype";
}

bool clojureKeepCapture( TSNode role, bool isDef, std::string_view src ) noexcept
{
    if( inInertRegion( role, [ & ]( TSNode ancestor, TSNode )
    {
        const char* type = ts_node_type( ancestor );
        if( kindIs( type, "quoting_lit" ) || kindIs( type, "syn_quoting_lit" ) || kindIs( type, "dis_expr" )
            || ( kindIs( type, "list_lit" ) && clojureListHead( ancestor, src ) == "comment" ) )
        {
            return InertBoundary::Inert;
        }
        return InertBoundary::None;
    } ) )
    {
        return false;
    }
    const ClojureDefinitionShape definition = clojureDefinitionShape( role, src );
    if( isDef )
    {
        return definition.matches;
    }
    if( definition.matches || clojureDeclarationMethod( role, src ) )
    {
        return false;
    }
    // Temporary keyword-head exclusions: CONTRIBUTING slice 5a moves this table into tags-pass predicates.
    constexpr std::string_view specialForms[] = {
        "if", "if-not", "when", "when-not", "cond", "case", "do", "let", "letfn", "loop", "recur",
        "fn", "fn*", "quote", "var", "set!", "new", ".", "throw", "try", "catch", "finally", "monitor-enter",
        "monitor-exit", "locking", "binding", "with-open", "doseq", "for", "dotimes", "doto", "->", "->>", "as->",
        "some->", "some->>", "cond->", "cond->>", "and", "or", "comment"
    };
    const std::string_view head = clojureListHead( role, src );
    return !head.empty() && std::find( std::begin( specialForms ), std::end( specialForms ), head ) == std::end( specialForms );
}

std::uint16_t clojureParams( TSNode definition, std::string_view src ) noexcept
{
    TSNode params {};
    const bool isDefmethod = clojureListHead( definition, src ) == "defmethod";
    std::uint32_t formIndex = 0;
    for( std::uint32_t i = 0; i < ts_node_named_child_count( definition ); ++i )
    {
        const TSNode child = ts_node_named_child( definition, i );
        if( kindIs( ts_node_type( child ), "comment" ) || kindIs( ts_node_type( child ), "dis_expr" ) )
        {
            continue;
        }
        if( isDefmethod && formIndex++ < 3 )
        {
            continue;
        }
        if( std::strcmp( ts_node_type( child ), "vec_lit" ) == 0 )
        {
            params = child;
            break;
        }
    }
    std::uint32_t count = 0;
    for( std::uint32_t i = 0; !ts_node_is_null( params ) && i < ts_node_named_child_count( params ); ++i )
    {
        const TSNode child = ts_node_named_child( params, i );
        if( std::strcmp( ts_node_type( child ), "comment" ) != 0 && nodeTextOf( child, src ) != "&" )
        {
            ++count;
        }
    }
    return std::uint16_t( std::min( count, std::uint32_t( 65535 ) ) );
}

} // namespace
} // namespace rw
