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

// `:keys`, `:syms` and `:strs` name a vector of locals, and so do the namespaced `:app/keys` and `:app/syms`.
bool clojureKeysDirective( std::string_view key ) noexcept
{
    return key == ":keys" || key == ":syms" || key == ":strs" || ( key.starts_with( ':' ) && ( key.ends_with( "/keys" ) || key.ends_with( "/syms" ) ) );
}

// An entry of a :keys-style vector binds its local name: `when`, `app/when`, `:when` and `:app/when` each bind `when`.
bool clojureKeysEntriesBind( TSNode entries, std::string_view name, std::string_view src ) noexcept
{
    if( !kindIs( ts_node_type( entries ), "vec_lit" ) )
    {
        return false;
    }
    bool found = false;
    clojureMetricForms( entries, [ & ]( TSNode entry, int )
    {
        const char* kind = ts_node_type( entry );
        auto local = nodeTextOf( entry, src );
        while( local.starts_with( ':' ) )
        {
            local.remove_prefix( 1 );
        }
        const auto slash = local.find( '/' );
        if( slash != std::string_view::npos && slash + 1 < local.size() )
        {
            local.remove_prefix( slash + 1 );
        }
        found = ( kindIs( kind, "sym_lit" ) || kindIs( kind, "kwd_lit" ) ) && local == name;
        return !found;
    } );
    return found;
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
            if( clojureKeysDirective( text ) )
            {
                found = clojureKeysEntriesBind( child, name, src );
            }
            else
            {
                found = text == ":as" ? clojureBindingNames( child, name, src, depth + 1 )
                                      : ( !kindIs( ts_node_type( key ), "kwd_lit" ) && clojureBindingNames( key, name, src, depth + 1 ) );
            }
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

// CX-SCAN-SCALE: a scope's answer to "do you bind `name` at byte `site`" is a byte range of sites that does not depend
// on who asks: sequential bindings are visible from the end of their initializer on, a parameter vector from its own end
// on, and an if-let/if-some binding stops at the else form. The three readers below return that range once per
// ( scope, name ) and clojureHeadIsLocal tests the site against it; rescanning the binding vector for every control head
// was quadratic in its width (test/cxscanscalecheck.sh).
constexpr std::uint32_t kClojureNoSite = UINT32_MAX;   // as a range start: no site sees the binding; as an end: unbounded

// The first site byte from which `bindings` binds `name` (comprehension :let clauses use the same rule), else kClojureNoSite.
std::uint32_t clojureVectorBindsFrom( TSNode bindings, std::string_view name, std::string_view src, int depth = 0 ) noexcept
{
    if( !kindIs( ts_node_type( bindings ), "vec_lit" ) )
    {
        return kClojureNoSite;
    }
    if( depth >= 64 )
    {
        return 0;   // conservatively keep an uninspected binding from inventing a decision
    }
    std::uint32_t from = kClojureNoSite;
    TSNode pattern {};
    clojureMetricForms( bindings, [ & ]( TSNode form, int slot )
    {
        ++tlCxScan.cljBindSlots;
        if( slot % 2 == 0 ) { pattern = form; }
        else if( nodeTextOf( pattern, src ) == ":let" ) { from = std::min( from, clojureVectorBindsFrom( form, name, src, depth + 1 ) ); }
        else if( clojureBindingNames( pattern, name, src ) ) { from = std::min( from, ts_node_end_byte( form ) ); }
        return true;   // every pair: the earliest of them all is the answer, and a capped :let answers 0 wherever it sits
    } );
    return from;
}

// { from, until }: `scope` binds `name` for a site with from <= site < until.
std::pair<std::uint32_t, std::uint32_t> clojureScopeBindSpan( TSNode scope, std::string_view name, std::string_view src ) noexcept
{
    constexpr std::string_view bindingHeads[] = {
        "let", "let*", "loop", "loop*", "if-let", "when-let", "if-some", "when-some", "doseq", "for", "dotimes", "with-open"
    };
    const auto head = clojureListHead( scope, src );
    std::uint32_t from = kClojureNoSite, until = kClojureNoSite;
    if( head == "catch" )
    {
        clojureMetricForms( scope, [ & ]( TSNode child, int index )
        {
            if( index == 2 && clojureBindingNames( child, name, src ) ) { from = 0; }
            return index < 2;
        } );
        return { from, until };
    }
    // A letfn binding vector holds one function spec per list: `(g [x] …)`, or `(g ([x] …) ([x y] …))` with one arity
    // clause per list, each clause its own parameter scope.
    const auto letfnSpec = [ & ]( TSNode list )
    {
        const TSNode bindings = ts_node_is_null( list ) ? TSNode{} : parentOf( list );
        return !ts_node_is_null( bindings ) && kindIs( ts_node_type( bindings ), "vec_lit" ) && clojureListHead( parentOf( bindings ), src ) == "letfn";
    };
    const TSNode parent = parentOf( scope );
    const bool function = clojureFunctionHead( head ) || letfnSpec( scope )
                          || ( head.empty() && ( clojureFunctionHead( clojureListHead( parent, src ) ) || letfnSpec( parent ) ) );
    const bool binding = std::find( std::begin( bindingHeads ), std::end( bindingHeads ), head ) != std::end( bindingHeads );
    if( !function && !binding && head != "letfn" )
    {
        return { from, until };
    }
    clojureMetricForms( scope, [ & ]( TSNode child, int index )
    {
        ++tlCxScan.cljBindSlots;
        if( ( head == "fn" || head == "fn*" ) && index == 1 && kindIs( ts_node_type( child ), "sym_lit" ) )
        {
            if( nodeTextOf( child, src ) == name ) { from = 0; }
            return from != 0;
        }
        if( head == "defmethod" && index < 3 ) { return true; }
        const bool vector = kindIs( ts_node_type( child ), "vec_lit" );
        if( head.empty() && index == 0 && !vector ) { return false; }   // only a leading parameter vector makes an arity clause
        if( !vector ) { return true; }
        if( function )
        {
            if( clojureBindingNames( child, name, src ) ) { from = ts_node_end_byte( child ); }
        }
        else if( head == "letfn" )
        {
            clojureMetricForms( child, [ & ]( TSNode form, int )
            {
                if( clojureListHead( form, src ) == name ) { from = 0; }
                return from != 0;
            } );
        }
        else
        {
            from = clojureVectorBindsFrom( child, name, src );
        }
        if( from != kClojureNoSite && ( head == "if-let" || head == "if-some" ) )
        {
            clojureMetricForms( scope, [ & ]( TSNode form, int slot )
            {
                if( slot == 3 ) { until = ts_node_start_byte( form ); }   // the else form does not see the binding
                return slot < 3;
            } );
        }
        return false;   // this scope's first parameter/binding vector is the only one
    } );
    return { from, until };
}

// clojureScopeBindSpan, taken once per ( scope, name ) of one function's walk.
std::pair<std::uint32_t, std::uint32_t> clojureScopeSpanOf( TSNode scope, std::string_view name, std::string_view src, ClojureScopeMemo& scopes )
{
    const std::uint64_t key = ( std::uint64_t{ ts_node_start_byte( scope ) } << 32 ) | ts_node_end_byte( scope );
    const auto [ slot, fresh ] = scopes.firstOf.try_emplace( key, kClojureNoSite );
    for( std::uint32_t at = slot->second; at != kClojureNoSite; at = scopes.spans[ at ].next )
    {
        if( scopes.spans[ at ].name == name )
        {
            return { scopes.spans[ at ].from, scopes.spans[ at ].until };
        }
    }
    const auto [ from, until ] = clojureScopeBindSpan( scope, name, src );
    scopes.spans.push_back( { name, from, until, slot->second } );   // `slot` is still valid: nothing was inserted since
    slot->second = static_cast< std::uint32_t >( scopes.spans.size() - 1 );
    return { from, until };
}

// Reuse the unbounded ancestor filter: a shadowed head is inert as a keyword, while its arguments stay live.
bool clojureHeadIsLocal( TSNode n, std::string_view name, std::string_view src, ClojureScopeMemo& scopes )
{
    const std::uint32_t site = ts_node_start_byte( n );
    return inInertRegion( n, [ & ]( TSNode scope, TSNode )
    {
        if( !kindIs( ts_node_type( scope ), "list_lit" ) )
        {
            return InertBoundary::None;
        }
        const auto [ from, until ] = clojureScopeSpanOf( scope, name, src, scopes );
        return from <= site && site < until ? InertBoundary::Inert : InertBoundary::None;
    } );
}

// One decision per test/result clause of a cond/condp/case. The fall-through arm is no decision, as a C-family `default:`
// is none (cc_isDefaultArm): a trailing unpaired default form, and a cond test that is a keyword (`:else`, always true).
// condp's `test :>> result-fn` clause is three forms; a case label list `(a b)` is one arm.
std::uint32_t clojureArmDecisions( TSNode n, std::string_view head, std::string_view src ) noexcept
{
    const int prefix = head == "cond" ? 1 : ( head == "condp" ? 3 : 2 );
    std::uint32_t decisions = 0;
    int clauseForms  = 0;   // forms of the current clause seen so far
    int clauseLength = 2;
    bool fallThrough = false;
    clojureMetricForms( n, [ & ]( TSNode child, int index )
    {
        if( index < prefix )
        {
            return true;
        }
        if( clauseForms == 0 )
        {
            // CX-PARITY: a literal `true` test is the same always-taken default as a keyword (`:else`).
            fallThrough  = head == "cond"
                           && ( kindIs( ts_node_type( child ), "kwd_lit" )
                                || ( kindIs( ts_node_type( child ), "bool_lit" ) && nodeTextOf( child, src ) == "true" ) );
            clauseLength = 2;
        }
        else if( clauseForms == 1 && head == "condp" && nodeTextOf( child, src ) == ":>>" )
        {
            clauseLength = 3;
        }
        if( ++clauseForms == clauseLength )
        {
            decisions += fallThrough ? 0u : 1u;
            clauseForms = 0;
        }
        return true;
    } );
    return decisions;   // an unfinished last clause is the trailing default
}

// A case test is a literal, even when it looks like a control list; the last unpaired form is the default expression, live.
// Recorded once per case list, in document order, so cc_walk reads each test as inert with one lookup (#997 review: the
// per-child rescan of the case's children was quadratic in its arm count).
void clojureRecordCaseTests( TSNode caseList, std::vector<std::pair<std::uint32_t, std::uint32_t>>& inertSpans )
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> tests;
    int formCount = 0;
    clojureMetricForms( caseList, [ & ]( TSNode child, int slot )
    {
        if( slot >= 2 && slot % 2 == 0 )
        {
            tests.emplace_back( ts_node_start_byte( child ), ts_node_end_byte( child ) );
        }
        formCount = slot + 1;
        return true;
    } );
    if( formCount % 2 == 1 && !tests.empty() )
    {
        tests.pop_back();   // an odd form count ends in the default
    }
    // Spans never overlap (a test is inert, so no case inside one is ever walked), so the block keeps the vector sorted.
    const auto at = std::lower_bound( inertSpans.begin(), inertSpans.end(), tests.empty() ? std::pair<std::uint32_t, std::uint32_t>{} : tests.front() );
    inertSpans.insert( at, tests.begin(), tests.end() );
}


// CX-PARITY: `for` is a comprehension, scored like Python's: one decision per binding and per `:when` / `:while`
// modifier (a `:let` adds none), no cognitive increment, no nesting. `(for [x xs y x :when y] y)` is 3 decisions.
std::uint32_t clojureForClauses( TSNode n, std::string_view src ) noexcept
{
    TSNode bindings {};
    clojureMetricForms( n, [ & ]( TSNode child, int slot )
    {
        if( slot == 1 ) { bindings = child; }
        return slot < 1;
    } );
    if( ts_node_is_null( bindings ) || !kindIs( ts_node_type( bindings ), "vec_lit" ) )
    {
        return 1;   // no binding vector: count the form once, as a loop
    }
    std::uint32_t decisions = 0;
    clojureMetricForms( bindings, [ & ]( TSNode child, int slot )
    {
        const bool isLet = kindIs( ts_node_type( child ), "kwd_lit" ) && nodeTextOf( child, src ) == ":let";
        decisions += ( slot % 2 == 0 && !isLet ) ? 1u : 0u;
        return true;
    } );
    return decisions;
}

// CX-PARITY: `clojure.core/when` names the same control form as `when`; the qualifier is stripped. A qualified head is
// never a local binding, so only a bare head pays the shadowing test (callers ask it last, on a control head only).
constexpr std::string_view kClojureCore = "clojure.core/";
std::string_view clojureCoreForm( std::string_view head ) noexcept
{
    return head.starts_with( kClojureCore ) ? head.substr( kClojureCore.size() ) : head;
}

CcKeywordFacts clojureControlFacts( TSNode n, std::string_view src, std::vector<std::pair<std::uint32_t, std::uint32_t>>& inertSpans, ClojureScopeMemo& scopes )
{
    const char* kind = ts_node_type( n );
    if( kindIs( kind, "quoting_lit" ) || kindIs( kind, "syn_quoting_lit" ) || kindIs( kind, "dis_expr" ) || kindIs( kind, "meta_lit" ) )
    {
        return { 0, false, true };
    }
    if( std::binary_search( inertSpans.begin(), inertSpans.end(), std::pair{ ts_node_start_byte( n ), ts_node_end_byte( n ) } ) )
    {
        return { 0, false, true };
    }
    const auto bareHead = clojureListHead( n, src );
    if( bareHead == "quote" || ( bareHead == "comment" && !clojureHeadIsLocal( n, bareHead, src, scopes ) ) )
    {
        return { 0, false, true };
    }
    const std::string_view head = clojureCoreForm( bareHead );
    const auto             core = [ & ] { return head.size() != bareHead.size() || !clojureHeadIsLocal( n, head, src, scopes ); };
    // CX-PARITY: `and`/`or` are short-circuit joins — (and a b c) is a && b && c, one decision per extra operand (cx);
    // their cognitive run is scored through cc_boolOp (clojureJoinHead). Not a control: no nesting.
    if( ( head == "and" || head == "or" ) && core() )
    {
        int formCount = 0;
        clojureMetricForms( n, [ & ]( TSNode, int slot ) { formCount = slot + 1; return true; } );
        return { formCount > 2 ? static_cast< std::uint32_t >( formCount - 2 ) : 0u, false, false };
    }
    if( head == "for" && core() )
    {
        return { clojureForClauses( n, src ), false, false };
    }
    // CX-PARITY: `catch` is a handler like every other language's catch clause (cx +1, ccx +1+nesting, one nesting
    // level); `try` itself is neither, as in the C family. `when-first` is a `when-let`. `cond->` / `cond->>` thread
    // through every true test: each test is an arm of one container, like `cond`. `some->` / `some->>` only propagate
    // nil, like `?.`, and are not decisions.
    constexpr std::string_view decisions[] = {
        "if", "if-not", "when", "when-not", "if-let", "when-let", "if-some", "when-some", "when-first", "doseq", "dotimes",
        "while", "loop", "catch"
    };
    const bool decision = std::find( std::begin( decisions ), std::end( decisions ), head ) != std::end( decisions );
    const bool container = head == "cond" || head == "condp" || head == "case" || head == "cond->" || head == "cond->>";
    if( ( !decision && !container ) || !core() )
    {
        return {};
    }
    if( head == "case" )
    {
        clojureRecordCaseTests( n, inertSpans );
    }
    return { decision ? 1u : clojureArmDecisions( n, head, src ), true, false };
}

// CX-PARITY: the operator a Clojure `(and …)` / `(or …)` list spells, for cc_operatorText's cognitive boolean runs —
// `(and a (and b c))` is one run, `(and a (or b c))` two, exactly as the infix spellings score. "" for any other list.
std::string_view clojureJoinHead( TSNode list, std::string_view src, ClojureScopeMemo& scopes )
{
    const std::string_view bareHead = clojureListHead( list, src );
    const std::string_view head     = clojureCoreForm( bareHead );
    if( head != "and" && head != "or" )
    {
        return {};
    }
    return head.size() != bareHead.size() || !clojureHeadIsLocal( list, head, src, scopes ) ? head : std::string_view{};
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
