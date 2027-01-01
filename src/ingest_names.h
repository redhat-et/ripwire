#pragma once
#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_names.h is a SECTION of src/ingest.cpp's translation unit - include it only from ingest.cpp (see the ingest-family split note there)"
#endif

// ingest_names.h — name/scope resolution and capture policy, moved VERBATIM from ingest.cpp in the
// 2026-08-29 split: the H4 qualified-name machinery (immediateScope, the C++ operator/scope
// re-split with its phantom-separator guards, cppDefNameReseat, qualifierOf, the Rust path/scope
// readers, enclosingScopeOf), in-file test-scope detection across five languages plus the LB-E
// doctest/catch2 test-macro block reader, and the capture drop gates (SCREAMING_SNAKE const
// policy, CUDA memory-space qualifiers, YAML key gating, CJS export / prototype-member / Python
// enum-member targets, dropGatedCapture). The policy layer that decides WHAT a captured name is
// and whether it deserves a symbol. Same contract as every ingest_*.h: reopens `namespace rw` and
// the unnamed namespace inside it — one TU, one unnamed namespace, internal linkage unchanged,
// zero new API surface — under the RIPWIRE_INGEST_TU guard.

namespace rw
{

namespace
{

// E#4 canonical-resolution helpers (C++; node-type names are tree-sitter-cpp's). For a call `A::b()` the
// @name node `b` sits in a qualified_identifier whose `scope` is `A` → qualifierOf returns the IMMEDIATE
// scope component ("A", or "B" from `A::B::b`). enclosingScopeOf walks ancestors to the nearest
// class/struct/namespace and returns its name (for in-class method DEFS). Both "" when absent → caller
// falls back to bare-name resolution (so non-C++ langs and unqualified calls are unaffected).
//
// The C++ `template` DISAMBIGUATOR is a KEYWORD, never part of a name. `X::template make<int>()` and
// `X::template Rebind<int>::f()` spell it in front of a dependent template name, and tree-sitter-cpp keeps it
// inside the dependent_name node whose TEXT the reference path reads. Returns `text` past one leading
// `template` token and the whitespace/comments after it, or `text` unchanged when it does not start with
// that token — the keyword must be followed by a separator, so `templateFn` stays a plain identifier.
// Measured before this existed (test/cppqualcheck.sh §12 (c)/(d)): `X::template tqDepQualTmpl<int>()` minted
// a reference NAMED `template tqDepQualTmpl`, which resolves to nothing, and
// `X::template TqRebind<int>::tqScopedFn()` keyed its qualifier as `template TqRebind`, so the canonical tier
// missed and the call split over a same-named decoy in another scope.
inline std::string_view skipTemplateDisambiguator( std::string_view text ) noexcept
{
    constexpr std::string_view kKeyword = "template";
    if( !text.starts_with( kKeyword ) )
    {
        return text;
    }
    std::string_view rest = text.substr( kKeyword.size() );
    while( !rest.empty() )
    {
        if( std::isspace( static_cast<unsigned char>( rest.front() ) ) )
        {
            rest.remove_prefix( 1 );
        }
        else if( rest.starts_with( "/*" ) )
        {
            const std::size_t close = rest.find( "*/", 2 );
            rest.remove_prefix( close == std::string_view::npos ? rest.size() : close + 2 );
        }
        else if( rest.starts_with( "//" ) )
        {
            const std::size_t eol = rest.find( '\n' );
            rest.remove_prefix( eol == std::string_view::npos ? rest.size() : eol + 1 );
        }
        else
        {
            break;
        }
    }
    const bool separated = rest.size() < text.size() - kKeyword.size();
    return separated && !rest.empty() ? rest : text;
}

inline std::string immediateScope( std::string_view full )
{
    const std::string_view lastSegment = rw::namesplit::afterLast( full, "::" );
    return std::string( skipTemplateDisambiguator( lastSegment ) );
}

// ── H4 qualified-call re-split helpers ───────────────────────────────────────────────────────────────────
// The widened C++ call pattern (`qualified_identifier name: (_)`) binds the INNER node at every depth, so
// the captured text of a 3+-segment call still carries scope (`inner::targetFn`,
// `numeric_limits<std::size_t>::max`). These two helpers turn that text back into the (name, immediate
// qualifier) pair the canonical resolution tier keys on — the plain finalSegment() path cannot, because it
// truncates at the FIRST '<' and would name the second example `numeric_limits`.

// The four C++ cast keywords. tree-sitter-cpp parses `static_cast<T>( x )` as
// `call_expression function: (template_function name: (identifier))` — structurally identical to a real
// explicit-template-argument call — so the template_function reference pattern matches every cast in the
// tree (171 sites in this repo's src/ alone). A cast is not a call and must not mint a reference: it is
// VALID INPUT, not a corrupt invariant, so the capture loop simply skips it (never ASSUME, never
// DISCLOSE — nothing degraded). Query predicates could not do this before #355: the tags pass ran
// none (measured — a `#not-eq?` left --uses=static_cast at 165). It runs the string ones now, so this can move into the query.
inline bool isCppCastKeyword( std::string_view name ) noexcept
{
    return name == "static_cast" || name == "reinterpret_cast" || name == "const_cast" || name == "dynamic_cast";
}

// #285: a JSX element invocation (`<Foo />`, `<Foo>…</Foo>`) is a call to Foo, exactly like `Foo()` —
// but tree-sitter's jsx_self_closing_element/jsx_opening_element `name:` field binds an (identifier)
// for BOTH a real component (`<Widget />`) and an intrinsic HTML/SVG tag (`<div>`, `<h1>`); the
// grammar carries no case distinction, so an intrinsic tag would otherwise mint a phantom call edge
// to a symbol that is never defined. react.dev's own rule is the filter: a user component's tag name
// MUST start with an uppercase letter for JSX to treat it as one rather than an HTML tag, so a
// lower-case-first-letter name at this shape is never a component. Query predicates could not do this before
// #355, when the tags pass ran none (the same measured fact
// isCppCastKeyword's note above relies on) — so, exactly like that cast filter, this is VALID INPUT,
// skipped at capture time, never ASSUME/DISCLOSE.
//
// Scope is deliberately narrow: only the bare-(identifier) shape is tested. A qualified tag
// (`<Foo.Bar />`) binds through a *different* tags.scm pattern (member_expression), never reaches
// this function, and is always kept — a property access is never mistaken for an intrinsic tag,
// upper-case or not, the same convention `Foo.Bar()` already gets as a plain member call. A
// namespaced tag (`<svg:rect />`) needs no test here at all: its name field is a distinct grammar
// node (jsx_namespace_name) that no tags.scm pattern names, so it never reaches captureTagsFacts as
// a reference in the first place — verified with `--match`, not assumed.
inline bool isJsxIntrinsicTagIdentifier( TSNode roleNode, TSNode nameNode, std::string_view name ) noexcept
{
    if( name.empty() || !kindIs( ts_node_type( nameNode ), "identifier" ) )
    {
        return false;
    }
    const char* roleType = ts_node_type( roleNode );
    if( !kindIs( roleType, "jsx_self_closing_element" ) && !kindIs( roleType, "jsx_opening_element" ) )
    {
        return false;
    }
    // Only an ASCII-lowercase first letter is an intrinsic tag (react.dev's own convention: anything else is
    // treated as a component). `_Widget` and `$Widget` start with legal, non-lowercase JS identifier
    // characters, so the old test (`!( c is uppercase )`) wrongly kept them as intrinsic; testing lower-case
    // directly keeps them — and any non-ASCII-letter name — as components instead.
    const unsigned char c = static_cast<unsigned char>( name.front() );
    return c >= 'a' && c <= 'z';
}

// #375: a call written `obj["save"]()` names its method by the string's content, which is any text: `"tasks:canDelete"`, `"a.b"`
// and `"/users"` are keys of a table, and no definition carries such a name (finalSegment would read `a.b` as `b`). TRUE for such a
// key, so the capture is dropped. The string's own node kind is the test, so a name captured from an identifier is never asked.
// `#match?` does not run in the tags pass, which is why the query cannot say this.
inline bool isLiteralKeyNoName( TSNode nameNode, std::string_view name ) noexcept
{
    const auto isNameByte = []( char c ) noexcept { return namesplit::isIdentChar( c ) || c == '$' || static_cast<unsigned char>( c ) >= 0x80; };
    const bool isName     = !name.empty() && !( name.front() >= '0' && name.front() <= '9' ) && std::ranges::all_of( name, isNameByte );
    return !isName && kindIs( ts_node_type( nameNode ), "string_fragment" );
}

// using-declaration re-exports (r9 loss bucket 1): TRUE when a C++ `using_declaration` node is a grammar
// KEYWORD form rather than a single-symbol re-export — `using namespace ns;` (its qualified spelling
// `using namespace lib::nested;` carries a qualified_identifier and so matches the tags pattern) or
// `using enum E;` (C++20; re-exports the ENUMERATORS, not the named type, so an import row for the type
// would over-claim). Both are VALID INPUT, skipped at capture time exactly like the cast keywords above:
// the grammar puts the keyword in an anonymous child with no field name, which a tags-query pattern
// cannot negate (and before #355 the tags pass ran no predicate that could test its text).
inline bool usingDeclarationIsDirective( TSNode n ) noexcept
{
    return !ts_node_is_null( firstChildOfType( n, "namespace" ) ) || !ts_node_is_null( firstChildOfType( n, "enum" ) );
}

// SystemVerilog `bind target_scope monitor inst( ... );` (CodeRabbit #1075): the bind directive instantiates `monitor`
// INSIDE `target_scope`, not inside the module whose text holds the directive, so the generic instantiation capture
// would hand the directive's enclosing module a call edge it does not have. TRUE when the captured instantiation node's
// parent is a `bind_directive`; the edge is a stated STEP 1 floor (queries/systemverilog/tags.scm). Only the
// SystemVerilog grammar has that node kind, so no language test is needed.
inline bool instantiationIsBindDirective( TSNode n ) noexcept
{
    const TSNode p = ts_node_is_null( n ) ? TSNode{} : ts_node_parent( n );
    return !ts_node_is_null( p ) && kindIs( ts_node_type( p ), "bind_directive" );
}

// Start index of `text`'s trailing C++ OPERATOR NAME (`operator>`, `operator<<`, `operator()`, `operator bool`),
// or npos when the name is a plain identifier. This must be consulted BEFORE any angle-depth scanning.
//
// WHY (found by the adversarial verifier, not by construction): an operator name is the one place a NAME
// legitimately carries `<`/`>` punctuation that is not a template-argument delimiter. Scanning
// `inner::operator>` right-to-left, the trailing `>` opens a group that never closes, so
// lastTopLevelScopeSep finds NO separator, the re-split is skipped, and the qualifier falls back to
// qualifierOf()'s OUTERMOST scope — measured binding `outer::inner::operator>( x, y )` to a decoy
// `outer::operator>` with ambiguous=0 and no disclosure at all. `operator>`, `operator>>`, `operator>=` and
// `operator->` are all poisoned that way; `operator<<` merely survived by luck (depth is clamped at zero, so
// its `<`s are ignored rather than balanced). Detecting the operator tail up front cures the whole family.
//
// The first two guards mirror finalSegment()'s own operator exemption (see it above) so the two cannot
// drift: the keyword must start a SEGMENT (index 0, or right after a `::`/`.`), and the character after it
// must not continue an identifier — so `operatorId` stays a plain name and takes the ordinary path.
//
// The third guard is what makes the name TRAILING, as the contract says (V3-L-2: `rfind` alone accepted
// `op::operator>::go` and split it into name `operator>::go` / qualifier `op` — unreachable from valid C++,
// since an operator cannot name a scope, but the function promised npos for anything that is not a trailing
// operator name and did not deliver it). A SYMBOLIC operator's name is the keyword plus a run of operator
// punctuation, and it must reach the END of the text; anything after that run means a further segment
// follows, so this is not the trailing name. A SPACE after the keyword instead marks the
// `operator <type>` family (conversion operators, `operator new`/`operator delete`), whose type half may
// itself contain `::` (`operator ns::Type`) — that IS the trailing name, so the punctuation run is not
// applied to it.
inline std::size_t operatorNameStart( std::string_view text ) noexcept
{
    constexpr std::string_view kOperator      = "operator";
    constexpr std::string_view kOperatorPunct = "+-*/%^&|~!=<>()[],";   // every char a C++ operator name may use

    const std::size_t op = text.rfind( kOperator );
    if( op == std::string_view::npos )
    {
        return std::string_view::npos;
    }

    const bool atSegmentStart = ( op == 0 ) || ( text[ op - 1 ] == ':' ) || ( text[ op - 1 ] == '.' );
    if( !atSegmentStart )
    {
        return std::string_view::npos;
    }

    // `operator` must be a whole token: `operatorId` is a plain identifier that merely starts with it.
    const std::size_t after = op + kOperator.size();                    // one-past `operator`
    if( after >= text.size() )
    {
        return op; // the bare keyword ends the text
    }
    if( std::isalnum( static_cast<unsigned char>( text[ after ] ) ) || text[ after ] == '_' )
    {
        return std::string_view::npos;
    }

    // `operator <type>` — the type half owns the rest of the text, `::` and all.
    if( std::isspace( static_cast<unsigned char>( text[after] ) ) )
    {
        return op;
    }

    // symbolic: the punctuation run IS the name, and it must run to the end or this is not the tail.
    std::size_t punctEnd = after;
    while( punctEnd < text.size() && kOperatorPunct.find( text[punctEnd] ) != std::string_view::npos )
    {
        ++punctEnd;
    }
    return punctEnd == text.size() ? op : std::string_view::npos;
}

// lastTopLevelScopeSep: infra/namesplit.h (moved there so graph-side readers split a scope by the same rule).

// True when a qualified_identifier's `::` separator is a MISSING node — a zero-width token tree-sitter
// INSERTED during error recovery, not one that is written in the source. Recovery reaches for this shape
// whenever two identifiers sit adjacent where the grammar expected one, so `<ReturnType> name(...)` after
// an unknown leading keyword parses as `ReturnType::name` with a phantom `::`. That is exactly what MSL's
// `vertex GalleryVertexOut gallery_vertexSphere( … )` does under the C++ grammar (L4) — and the invented
// "scope" is the RETURN TYPE, so honouring it would publish `Out::f` for a free function and try to
// resolve calls against a class that never had that member. Valid C++ never produces a MISSING `::`, so
// this guard is inert on every well-formed parse.
inline bool hasPhantomScopeSeparator( TSNode qualified ) noexcept
{
    const TSNode sep = firstChildOfType( qualified, "::" );
    return !ts_node_is_null( sep ) && ts_node_is_missing( sep );   // no separator child at all → pre-existing behaviour untouched (false)
}
// The innermost `name:` link of a C++ qualified_identifier chain (C1 — the DEFINITION half of the §H4
// recursion). tree-sitter-cpp nests qualified_identifier RIGHT-recursively, so the tags pattern for an
// out-of-line definition at 2+ segments binds an INNER qualified_identifier rather than the identifier
// itself: for `void nsD::OuterD::InnerD::deep3()` the capture spans `OuterD::InnerD::deep3`. Descending to
// the last link hands back exactly the node the depth-1 pattern binds directly, which is what makes the
// widened capture need no special case anywhere downstream — three properties are restored at once:
//   * TEXT is the bare final name, so defNameFromCapture()/finalSegment() need no text re-split (the one
//     the REFERENCE side needs, because its capture may carry template arguments a '<'-truncation would
//     mangle — see lastTopLevelScopeSep). A def's captured chain is a declarator, and its final link is an
//     identifier or an operator_name, never a template_function.
//   * START BYTE is the identifier's own, so `nameByte`/`nameRow` keep pointing at the name a selector
//     (--expand=file:line, --grep attribution, the flipimpact line index) matches on.
//   * PARENT is the IMMEDIATE scope's qualified_identifier, which is the node qualifierOf() reads — so
//     `deep3` keys as `InnerD::deep3` rather than the outermost `nsD::deep3`, and the phantom-`::`
//     error-recovery guard is applied to the separator that actually qualifies the name.
// Returns `n` unchanged for every node that is not a qualified_identifier — i.e. for every capture that
// existed before this fix — so it is inert by construction on the depth-1 path.
// The hop cap is defensive only: each step moves strictly down a finite tree, so it cannot spin. A chain
// deeper than the cap would return a still-qualified node, which finalSegment() still names correctly (it
// splits on the last `::`); only the immediate-scope precision would degrade, so there is nothing here a
// DISCLOSE could truthfully claim. cppScopeNameText below walks the same chain under the same cap.
constexpr int kMaxQualifierHops = 32;   // `a::b::c::…` past 32 segments is not written C++
inline TSNode innermostQualifiedName( TSNode n ) noexcept
{
    for( int hop = 0; hop < kMaxQualifierHops; ++hop )
    {
        if( ts_node_is_null( n ) || !kindIs( ts_node_type( n ), "qualified_identifier" ) )
        {
            break;
        }
        const TSNode inner = fieldChild( n, NodeField::Name );
        if( ts_node_is_null( inner ) )
        {
            break;
        }
        n = inner;
    }
    return n;
}

// The four name facts captureTagsFacts carries per match: the @name node itself, its text, its start byte
// and its 0-based row. Named as a struct so the re-seat below can hand back all four at once and be
// consumed by a structured binding.
struct DefNameFacts
{
    TSNode           node;
    std::string_view text;
    std::uint32_t    byte;
    std::uint32_t    row;
};

// C1 (memgraph F1): the re-seat a C++ out-of-line DEFINITION needs when the tags pattern bound an INNER
// qualified_identifier — i.e. when the definition was written with two or more qualifier segments. Returns
// the innermost link's four facts, or a NULL node meaning "nothing to re-seat", which is the answer for
// every capture that existed before this fix (a bare identifier/operator_name is not a qualified_identifier,
// so innermostQualifiedName hands it straight back).
//
// `applies` carries the caller's whole precondition (this is a DEFINITION capture, in a C++ file) rather
// than being tested at the call site: captureTagsFacts is the file's largest function and every branch
// point spent there is measured — see the note at the bottom of this comment.
//
// The descent has to happen before ANY consumer reads the facts — the gated-capture drop, the RawDef built
// from them, and qualifierOf()'s parent lookup must all see exactly what the depth-1 pattern hands over.
//
// DEFS ONLY, deliberately. The REFERENCE path's capture may carry template arguments (`numeric_limits<
// std::size_t>::max`) that its own text re-split (operatorNameStart + lastTopLevelScopeSep) is written to
// survive; descending there would change resolved edges, which §H4's arms pin and this fix has no business
// moving. A definition's chain is a declarator, whose final link is an identifier or an operator_name.
//
// This lives OUTSIDE captureTagsFacts for the reason defNameFromCapture states above: that function is
// already the file's largest and well over the complexity bar, and a branch buried in it is both invisible
// and a measured --quality-delta regression (this one scored +11 cx / +27 LOC inline before it moved here).
inline DefNameFacts cppDefNameReseat( bool applies, TSNode nameNode, std::string_view src ) noexcept
{
    constexpr DefNameFacts kNoReseat { TSNode {}, {}, 0u, 0u };
    if( !applies || ts_node_is_null( nameNode ) )
    {
        return kNoReseat;
    }
    const TSNode inner = innermostQualifiedName( nameNode );
    if( ts_node_eq( inner, nameNode ) )
    {
        return kNoReseat;
    }
    const std::uint32_t a = ts_node_start_byte( inner );
    const std::uint32_t b = ts_node_end_byte( inner );
    if( a > b || b > src.size() )
    {
        return kNoReseat;   // out-of-range span — keep the capture's own facts, exactly as the caller did
    }
    return { inner, src.substr( a, b - a ), a, ts_node_start_point( inner ).row };
}

// ── C++ template scopes: the primary's member keys the template name, a specialization keeps its id ──────────
// A scope is half of an IDENTITY — the map's sc=, the canonical `path::scope::name` id the S6-C locality tie-break
// and the census key on, the `A::b` a selector names. tree-sitter-cpp hands a template scope over as a
// `template_type` (`name:` + `arguments:`) in three places: the `scope:` of a qualified declarator (`void
// Box<T>::grow()`), the `name:` of a class specialization (`struct Slot<bool> { … }`), and a link of a qualified
// class name (`struct Tree<T>::Leaf { … }`). Reading those nodes' raw TEXT made one member two identities — the
// in-class declaration `Box::grow` and the out-of-line body `Box<T>::grow` — so --callers=Box::grow resolved to the
// declaration and answered 0; a list broken over lines put the line break into the id; and `Slot<std::string>`,
// whose `::` sits INSIDE the list, was cut by immediateScope to `string>`.
//
// Two identities are genuinely different, and the reading keeps them apart (test/cpptmplscopecheck.sh):
//   * the PRIMARY template's own member — its declarator's template-id names exactly the parameters its own
//     `template <…>` introduces, `template <class T, int N> void Box<T, N>::grow()` — keys the bare name `Box`;
//   * a SPECIALIZATION (explicit or partial, a whole class or one member) keeps its template-id, spelled canonically
//     (canonicalTemplateIdText), because a call spelled `Traits<int>::encode( 1 )` names exactly that body and a
//     delegation from one specialization into another (`DenseMapInfo<APInt>::getHashValue` inside
//     `DenseMapInfo<APSInt>`) is a call to a different body. Joining them to the primary was measured on llvm ADT +
//     Support: 58 precise edges became splits and that delegation vanished.
// A REFERENCE keeps the template-id it writes; the resolver retries the template's family when no definition is keyed
// by it (resolve.h appendCanonicalCandidates).

inline bool isCppTemplateType( TSNode n ) noexcept
{
    return !ts_node_is_null( n ) && kindIs( ts_node_type( n ), "template_type" );
}

// Index just past a `//` or `/* */` comment starting at `i`, or `i` itself when none starts there. An unclosed comment
// runs to the end of `text`.
inline std::size_t cppCommentEnd( std::string_view text, std::size_t i ) noexcept
{
    if( text[i] != '/' || i + 1 >= text.size() || ( text[i + 1] != '/' && text[i + 1] != '*' ) )
    {
        return i;
    }
    const bool        lineComment = text[i + 1] == '/';
    const std::size_t close       = text.find( lineComment ? std::string_view( "\n" ) : std::string_view( "*/" ), i + 2 );
    return close == std::string_view::npos ? text.size() : close + ( lineComment ? 1 : 2 );
}

// One spelling for a template-id, so a definition and a call written differently still key one identity: whitespace
// and comments are dropped except for a single space between two identifier characters (`unsigned int`), and a comma
// is followed by one space. `Traits< int >` → "Traits<int>"; `Map<std::string,\n V>` → "Map<std::string, V>".
inline std::string canonicalTemplateIdText( std::string_view text )
{
    std::string canonical;
    canonical.reserve( text.size() );
    bool        separated = false;   // whitespace or a comment since the last kept character
    std::size_t i         = 0;
    while( i < text.size() )
    {
        const char        c         = text[i];
        const std::size_t afterSkip = std::isspace( static_cast<unsigned char>( c ) ) ? i + 1 : cppCommentEnd( text, i );
        if( afterSkip != i )
        {
            separated = true;
            i         = afterSkip;
            continue;
        }
        if( separated && !canonical.empty() && namesplit::isIdentChar( canonical.back() ) && namesplit::isIdentChar( c ) )
        {
            canonical.push_back( ' ' );
        }
        separated = false;
        canonical.push_back( c );
        if( c == ',' )
        {
            canonical.push_back( ' ' );
        }
        ++i;
    }
    return canonical;
}

// Where a template parameter's top-level default begins (its `=`), or `text.size()` when it has none. Angle,
// parenthesis, bracket and brace depth is tracked so `template <class U = int> class C` keeps its inner `=`.
inline std::size_t templateParameterDefaultStart( std::string_view text ) noexcept
{
    std::size_t depth = 0;
    for( std::size_t i = 0; i < text.size(); ++i )
    {
        const char c = text[i];
        if( c == '=' && depth == 0 )
        {
            return i;
        }
        const bool opens  = c == '<' || c == '(' || c == '[' || c == '{';
        const bool closes = c == '>' || c == ')' || c == ']' || c == '}';
        depth = opens ? depth + 1 : ( closes && depth > 0 ? depth - 1 : depth );
    }
    return text.size();
}

// The last identifier in `text`, or an empty view when it holds none.
inline std::string_view lastIdentifierIn( std::string_view text ) noexcept
{
    std::string_view last;
    std::size_t      i = 0;
    while( i < text.size() )
    {
        std::size_t runEnd = i;
        while( runEnd < text.size() && namesplit::isIdentChar( text[runEnd] ) )
        {
            ++runEnd;
        }
        if( runEnd > i && namesplit::isIdentStart( text[i] ) )
        {
            last = text.substr( i, runEnd - i );
        }
        i = runEnd > i ? runEnd : i + 1;
    }
    return last;
}

// The name one template parameter declares, read off its text: the last identifier before its top-level default `=`,
// with `...` appended for a pack — `class T` → "T", `int N = 4` → "N", `class... Ts` → "Ts...", `template <class U =
// int> class C` → "C". An unnamed parameter yields its keyword (`class`), which no template argument can equal.
inline std::string cppTemplateParameterName( std::string_view text )
{
    const std::string_view declared = text.substr( 0, templateParameterDefaultStart( text ) );
    std::string            name { lastIdentifierIn( declared ) };
    if( declared.find( "..." ) != std::string_view::npos )
    {
        name.append( "..." );
    }
    return name;
}

// True when `templateType`'s argument list names exactly the parameters `parameterList` declares, in order: the
// template-id a primary template's out-of-line member writes (`Box<T, N>` under `template <class T, int N>`).
inline bool templateIdNamesItsParameters( TSNode templateType, TSNode parameterList, std::string_view src )
{
    const TSNode arguments = fieldChild( templateType, NodeField::Arguments );
    if( ts_node_is_null( arguments ) || ts_node_is_null( parameterList ) )
    {
        return false;
    }
    const auto nextNamed = []( TSNode list, std::uint32_t index ) noexcept
    {
        const std::uint32_t count = ts_node_named_child_count( list );
        while( index < count && kindIs( ts_node_type( ts_node_named_child( list, index ) ), "comment" ) )
        {
            ++index;
        }
        return index;
    };
    const std::uint32_t argumentCount  = ts_node_named_child_count( arguments );
    const std::uint32_t parameterCount = ts_node_named_child_count( parameterList );
    std::uint32_t       a              = nextNamed( arguments, 0 );
    std::uint32_t       p              = nextNamed( parameterList, 0 );
    for( ; a < argumentCount && p < parameterCount; a = nextNamed( arguments, a + 1 ), p = nextNamed( parameterList, p + 1 ) )
    {
        const std::string argument = canonicalTemplateIdText( nodeTextOf( ts_node_named_child( arguments, a ), src ) );
        if( argument != cppTemplateParameterName( nodeTextOf( ts_node_named_child( parameterList, p ), src ) ) )
        {
            return false;
        }
    }
    return a >= argumentCount && p >= parameterCount && parameterCount > 0;
}

// The `template <…>` parameter lists that introduce the declaration `node` belongs to, INNERMOST first: the run of
// template_declaration ancestors directly above it. The walk passes through declarator and declaration wrappers and
// stops at the first body or namespace boundary, so nothing inside a function or class body reaches an enclosing
// template's list. On the way up it also counts the template-id `scope:` links of the qualified_identifier chain
// ABOVE `node` — the pairing index of `node`'s own scope. Stores at most kMaxQualifierHops lists — the chain cap, and
// past it only precision degrades.
struct TemplateParameterLists
{
    std::array<TSNode, static_cast<std::size_t>( kMaxQualifierHops )> innerFirst {};
    std::size_t                                                         count              = 0;
    std::size_t                                                         templateLinksAbove = 0;
};
inline TemplateParameterLists templateParameterListsAbove( TSNode node ) noexcept
{
    TemplateParameterLists lists;
    for( TSNode p = parentOf( node ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const char* t = ts_node_type( p );
        if( kindIs( t, "qualified_identifier" ) )
        {
            lists.templateLinksAbove += isCppTemplateType( fieldChild( p, NodeField::Scope ) ) ? 1u : 0u;
            continue;
        }
        if( kindIs( t, "template_declaration" ) )
        {
            if( lists.count < lists.innerFirst.size() )
            {
                lists.innerFirst[ lists.count++ ] = fieldChild( p, NodeField::Parameters );
            }
            continue;
        }
        const bool boundary = kindIs( t, "compound_statement" ) || kindIs( t, "field_declaration_list" ) || kindIs( t, "declaration_list" )
                           || kindIs( t, "translation_unit" );
        if( lists.count > 0 || boundary )
        {
            break;
        }
    }
    return lists;
}

// fn-slot S2 fix 2: does `base` (a bare identifier, as written in a class header) name a type parameter of a `template <…>` list above
// the class `self`? Then it is a dependent base: no in-tree class of that name is meant (kBaseBindTemplateParam).
inline bool baseNamesTemplateParameter( TSNode self, std::string_view base, std::string_view src )
{
    if( ts_node_is_null( self ) || base.empty() )
    {
        return false;
    }
    const TemplateParameterLists lists = templateParameterListsAbove( self );
    for( std::size_t l = 0; l < lists.count; ++l )
    {
        for( std::uint32_t p = 0, n = ts_node_named_child_count( lists.innerFirst[ l ] ); p < n; ++p )
        {
            const TSNode param = ts_node_named_child( lists.innerFirst[ l ], p );
            if( kindIs( ts_node_type( param ), "parameter_declaration" ) )
            {
                continue;   // a non-type parameter names a value, never a base
            }
            if( cppTemplateParameterName( nodeTextOf( param, src ) ) == base )
            {
                return true;
            }
        }
    }
    return false;
}

// How many `scope:` links of the qualified class name `name` are template-ids.
inline std::size_t templateScopeLinksIn( TSNode name ) noexcept
{
    std::size_t count = 0;
    for( int hop = 0; hop < kMaxQualifierHops && !ts_node_is_null( name ) && kindIs( ts_node_type( name ), "qualified_identifier" ); ++hop )
    {
        count += isCppTemplateType( fieldChild( name, NodeField::Scope ) ) ? 1u : 0u;
        name   = fieldChild( name, NodeField::Name );
    }
    return count;
}

// The scope text a DECLARATION's template-id link contributes: the bare template name when it is the primary's own
// id, its canonical template-id otherwise. The link is paired with the `template <…>` list that introduces it:
// outermost first when there are at least as many lists as template-id links (a member function template's own list
// is the extra, innermost one: `template <class T> template <class U> void Box<T>::convert( U )`), innermost first
// when there are fewer (the outer links then belong to an explicit specialization, which has no list of its own).
inline std::string cppDeclaratorLinkText( TSNode link, std::size_t linkIndex, std::size_t linkCount, const TemplateParameterLists& lists,
                                          std::string_view src )
{
    const std::size_t fromInner = lists.count >= linkCount ? lists.count - 1 - linkIndex : linkCount - 1 - linkIndex;
    if( fromInner < lists.count && templateIdNamesItsParameters( link, lists.innerFirst[ fromInner ], src ) )
    {
        return std::string( nodeFieldText( link, NodeField::Name, src ) );
    }
    return canonicalTemplateIdText( nodeTextOf( link, src ) );
}

// A class's written `name:` read as a scope. `struct Slot<bool>` is a specialization → "Slot<bool>";
// `template <class T> struct Tree<T>::Leaf` → "Tree::Leaf". A name with no template-id keeps its written text byte for
// byte — `Outer::Inner`, a Python class, a namespace — and a NULL `name` (an anonymous class) reads "".
inline std::string cppScopeNameText( TSNode name, std::string_view src )
{
    const std::string_view written = nodeTextOf( name, src );
    if( isCppTemplateType( name ) )
    {
        return canonicalTemplateIdText( written );
    }
    if( written.find( '<' ) == std::string_view::npos || !kindIs( ts_node_type( name ), "qualified_identifier" ) )
    {
        return std::string( written );
    }
    const std::size_t            linkCount = templateScopeLinksIn( name );
    const TemplateParameterLists lists     = templateParameterListsAbove( name );
    std::string                  scope;
    std::size_t                  linkIndex = 0;
    TSNode                       link      = name;
    for( int hop = 0; hop < kMaxQualifierHops && !ts_node_is_null( link ) && kindIs( ts_node_type( link ), "qualified_identifier" ); ++hop )
    {
        const TSNode segment = fieldChild( link, NodeField::Scope );             // null for a leading `::`
        scope.append( isCppTemplateType( segment ) ? cppDeclaratorLinkText( segment, linkIndex++, linkCount, lists, src )
                                                   : std::string( nodeTextOf( segment, src ) ) ).append( "::" );
        link = fieldChild( link, NodeField::Name );
    }
    return scope.append( canonicalTemplateIdText( nodeTextOf( link, src ) ) );
}

// A C++ class SPECIALIZATION header's base clause (`template <> struct Info<char> : CharBase {}`), captured by the tags
// query as @definition.specialization and never made a symbol. Each base becomes an inherit ref (captureBases) whose
// DERIVED name is the specialization's canonical template-id, carried in `qualifier` exactly as the Rust impl pass
// carries its implementor: byte-span attribution cannot name a derived class that is not a symbol. buildGraph's CHA
// name graph then knows what the specialization inherits (resolve.h appendCanonicalCandidates reads it); the Lego
// view resolves `qualifier` by symbol name and finds none, so its rows are unchanged.
// Returns true when the capture WAS a specialization header (and so must not continue to the definition path). The
// whole precondition is tested here rather than at the call site, which is captureTagsFacts: every branch spent there is
// measured (see cppDefNameReseat).
inline bool captureSpecializationHeader( bool isDef, Lang lang, std::string_view defCapture, TSNode classNode, TSNode nameNode, std::uint32_t fileId,
                                         std::string_view src, std::vector<RawRef>& refs )
{
    if( !isDef || lang != Lang::Cpp || defCapture != "definition.specialization" )
    {
        return false;
    }
    const std::size_t firstBase = refs.size();
    captureBases( classNode, fileId, Lang::Cpp, src, refs );
    const std::string derived = canonicalTemplateIdText( nodeTextOf( nameNode, src ) );
    for( std::size_t i = firstBase; i < refs.size(); ++i )
    {
        refs[i].qualifier = derived;
    }
    return true;
}

// The scope that qualifies `nameNode` — "" when it is unqualified, or qualified only by a separator error recovery
// invented (hasPhantomScopeSeparator). A plain scope reads its immediate segment (`a::B::c` → "B"). A template-id
// scope depends on who asks: a REFERENCE keeps the id it wrote, canonically (`Traits<int>::encode()` → "Traits<int>",
// never cut inside the list); a DEFINITION keys the bare name when the id is its primary template's own (`template
// <class T> void Box<T>::grow()` → "Box") and the canonical id otherwise (`template <> … Traits<long>::encode` →
// "Traits<long>"). An out-of-range span reads "", as before.
inline std::string cppQualifierText( TSNode nameNode, std::string_view src, bool isDefinition )
{
    const TSNode parent = parentOf( nameNode );
    if( ts_node_is_null( parent ) || !kindIs( ts_node_type( parent ), "qualified_identifier" ) || hasPhantomScopeSeparator( parent ) )
    {
        return {};
    }
    const TSNode scope = fieldChild( parent, NodeField::Scope );   // null for a leading `::`
    if( !isCppTemplateType( scope ) )
    {
        return immediateScope( nodeTextOf( scope, src ) );
    }
    if( !isDefinition )
    {
        return canonicalTemplateIdText( nodeTextOf( scope, src ) );
    }
    const TemplateParameterLists lists = templateParameterListsAbove( parent );   // `nameNode` is the chain's last link
    return cppDeclaratorLinkText( scope, lists.templateLinksAbove, lists.templateLinksAbove + 1, lists, src );
}
inline std::string qualifierOf( TSNode nameNode, std::string_view src )
{
    return cppQualifierText( nameNode, src, /*isDefinition=*/false );
}
inline std::string qualifierOfDefinition( TSNode nameNode, std::string_view src )
{
    return cppQualifierText( nameNode, src, /*isDefinition=*/true );
}

// #150 — NESTED std NAMESPACES. `qualifierOf`/`qualifierOfDefinition` above return only the IMMEDIATE scope
// segment ("ranges" for `std::ranges::move`), which cannot be told from a user's own `mylib::ranges::move`:
// that ambiguity is exactly the gap `keepStdQualifiedCandidates` (graph.h) could not close. These two
// helpers answer a different, narrower question — is the chain ROOTED in namespace std, at any depth? — by
// reading the FULL text tree-sitter already gives the outermost node, never by re-deriving it from the
// (already-truncated) immediate qualifier.
//
// `nameNode` here is always the SAME @name node qualifierOf/qualifierOfDefinition read: for a call, the tags
// query capture (queries/cpp/tags.scm's "QUALIFIED CALLS AT ANY DEPTH" pattern); for an out-of-line
// definition, the definition pattern's own @name. tree-sitter-cpp nests qualified_identifier
// RIGHT-recursively — `A::B::C` is qualified_identifier(scope: A, name: qualified_identifier(scope: B, name:
// C)) — and that outermost node's own TEXT SPAN is the entire chain exactly as written, leading `::`
// included, so reading only its first segment is safe with a plain `find` (never the template-aware
// last-segment scanners used elsewhere in this file): nothing can appear before a call's own root, template
// arguments included — a template argument list is always part of a LATER segment, never a prefix of the
// first one.
//
// `ts_node_parent( nameNode )` reaches that OUTERMOST node directly for a CALL (queries/cpp/tags.scm's call
// pattern captures @name at the call's own `function:` field, one hop from the outermost identifier — see
// its "QUALIFIED CALLS AT ANY DEPTH" comment). It does NOT for a 3+-segment OUT-OF-LINE DEFINITION: ingest_names.h
// re-seats a definition's @name to the INNERMOST link of the chain (queries/cpp/tags.scm's own comment on the
// method pattern: "ingest_names.h descends it to the innermost name:" — cppDefNameReseat), so `std::detail::f`'s
// nameNode there is `f` and its immediate parent is only the INNER `detail::f` node, not the outer
// `std::detail::f` one. Found by review (redhat-et/ripwire #150, adversarial pass 2026-09-23): the prior
// version of this function trusted `ts_node_parent` alone and read "detail" as the root, wrongly refusing a
// real std-rooted out-of-line definition. The climb below walks OUTWARD through every further
// qualified_identifier ancestor (a no-op for a call — its outermost node's own parent is a call_expression,
// never another qualified_identifier, so the loop tests once and stops) until nothing higher is still part of
// the chain, and reads the root from THAT node's text instead.
// The written chain's first segment, and whether it was written from the global scope (`::std::…`); nullopt when
// nameNode is not the name of a (well-formed) qualified_identifier. The root test below reads `root` alone;
// cppDefinitionRootsStd also reads `global`, so both answers come from the ONE climb.
struct CppWrittenChainRoot
{
    std::string_view root;
    bool             global = false;
};
inline std::optional<CppWrittenChainRoot> cppWrittenChainRoot( TSNode nameNode, std::string_view src )
{
    TSNode outer = parentOf( nameNode );
    if( ts_node_is_null( outer ) || !kindIs( ts_node_type( outer ), "qualified_identifier" ) || hasPhantomScopeSeparator( outer ) )
    {
        return std::nullopt;
    }
    for( TSNode up = parentOf( outer ); !ts_node_is_null( up ) && kindIs( ts_node_type( up ), "qualified_identifier" ); up = parentOf( up ) )
    {
        outer = up;
    }
    std::string_view text   = nodeTextOf( outer, src );
    const bool       global = text.starts_with( "::" );
    if( global )
    {
        text.remove_prefix( 2 );   // `::std::move` — the leading global-scope operator names no segment
    }
    const std::size_t sep = text.find( "::" );
    return CppWrittenChainRoot{ sep == std::string_view::npos ? text : text.substr( 0, sep ), global };
}

inline bool cppQualifiedChainRootsStd( TSNode nameNode, std::string_view src )
{
    const std::optional<CppWrittenChainRoot> written = cppWrittenChainRoot( nameNode, src );
    return written.has_value() && written->root == "std";
}

// OBJCXX-STD-QUALIFIER — the ObjC++ (.mm, Lang::ObjC) twin of cppQualifiedChainRootsStd. tree-sitter-objc has no `::`
// token: `std::unreachable()` parses as error recovery spelling `std::` beside a bare `unreachable()` call, so the call
// name has no qualified_identifier parent and the C++ path above answers nothing. The qualifier is read back LEXICALLY:
// the `ident ::` pairs written immediately before the call name, blanks allowed, out to the chain's root (a leading `::`
// names no segment). Kept only when (a) that root is `std` — the guard (graph.h keepStdQualifiedCandidates) is std-ONLY,
// so a non-std chain keeps its unchanged bare-call ladder, a stated floor — and (b) one of the nearest separator's two
// bytes lies inside an ERROR (or MISSING) node, so a `::` the grammar DID parse, or one ending a comment just above the
// call, is never mistaken for a qualifier. Returns the IMMEDIATE segment (`std`, `__1`, `ranges`), the value
// qualifierOf gives a C++ call with the same written chain; nullopt otherwise. A template-id segment (`std::vector<int>::`)
// stops the scan at `>`, so it is not recovered (floor). The segment cap bounds a pathological run of `a::a::…`.
inline bool byteInErrorRecovery( TSNode nameNode, std::uint32_t at ) noexcept
{
    TSNode cover = nameNode;
    while( !ts_node_is_null( cover ) && ts_node_start_byte( cover ) > at )
    {
        cover = parentOf( cover );
    }
    if( ts_node_is_null( cover ) )
    {
        return false;
    }
    for( TSNode n = ts_node_descendant_for_byte_range( cover, at, at + 1 ); !ts_node_is_null( n ); n = parentOf( n ) )
    {
        if( ts_node_is_error( n ) || ts_node_is_missing( n ) )
        {
            return true;
        }
        if( ts_node_eq( n, cover ) )
        {
            break;
        }
    }
    return false;
}
inline std::optional<std::string_view> objcxxStdQualifierBefore( TSNode nameNode, std::string_view src )
{
    constexpr std::size_t kMaxChainSegments = 16;
    const auto skipBlanksBack = [ src ]( std::size_t k ) noexcept
    {
        while( k > 0 && rw::isJsonWs( src[ k - 1 ] ) ) { --k; }
        return k;
    };
    const std::size_t nameByte = ts_node_start_byte( nameNode );
    if( nameByte > src.size() )
    {
        return std::nullopt;
    }
    std::size_t      at         = skipBlanksBack( nameByte );
    std::size_t      nearestSep = std::string_view::npos;
    std::string_view immediate;
    std::string_view root;
    for( std::size_t segmentIndex = 0; segmentIndex < kMaxChainSegments && at >= 2 && src.substr( at - 2, 2 ) == "::"; ++segmentIndex )
    {
        if( segmentIndex == 0 )
        {
            nearestSep = at - 2;
        }
        const std::size_t identEnd   = skipBlanksBack( at - 2 );
        std::size_t       identBegin = identEnd;
        while( identBegin > 0 && namesplit::isIdentChar( src[ identBegin - 1 ] ) )
        {
            --identBegin;
        }
        if( identBegin == identEnd )
        {
            break;   // a leading `::` (`::std::x`): the global scope names no segment
        }
        root = src.substr( identBegin, identEnd - identBegin );
        if( immediate.empty() )
        {
            immediate = root;
        }
        at = skipBlanksBack( identBegin );
    }
    if( root != "std" )
    {
        return std::nullopt;
    }
    const auto sep = static_cast<std::uint32_t>( nearestSep );
    if( !byteInErrorRecovery( nameNode, sep ) && !byteInErrorRecovery( nameNode, sep + 1 ) )
    {
        return std::nullopt;
    }
    return immediate;
}

// The definition-side twin for an IN-CLASS / in-namespace def (`namespace std { namespace ranges { … } }`,
// or the C++17 nested spelling `namespace std::ranges { … }`) — the shape `cppQualifiedChainRootsStd` above
// does not reach, because such a def's @name node is never the `name:` field of a qualified_identifier at
// all. Walks EVERY enclosing namespace_definition out to the translation unit — not just the nearest one
// enclosingScopeOf reads — because a class sitting inside std must not stop the walk: `namespace std {
// struct Pair { auto first() {…} } }` needs `first`'s chain walked THROUGH Pair to reach std. Each
// namespace level's OWN `name:` text is read for only its FIRST written segment, so `namespace std::ranges {
// … }` (whichever way the grammar nests that C++17 spelling) and `namespace std { namespace ranges { … } }`
// answer identically. An anonymous namespace (`namespace { … }`, `name:` null) is transparent — the walk
// continues through it unchanged. The LAST namespace level found while climbing (i.e. the OUTERMOST one) is
// what decides the answer, which is why `namespace mylib { namespace std { … } }` is correctly NOT
// std-rooted: the outermost level there is "mylib", and the language itself permits reopening the real
// `::std` only at file scope ([namespace.std]), never nested inside another namespace.
// The first written segment of the OUTERMOST named namespace enclosing `node`, or nullopt when no named namespace
// encloses it (anonymous ones are transparent). cppEnclosingChainRootsStd asks whether it is "std";
// cppDefinitionRootsStd asks only whether there is one.
inline std::optional<std::string_view> cppOutermostNamedNamespaceRoot( TSNode node, std::string_view src )
{
    std::string_view outermostNsRoot;
    bool              sawNamespace = false;
    for( TSNode p = parentOf( node ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        if( !kindIs( ts_node_type( p ), "namespace_definition" ) )
        {
            continue;
        }
        const TSNode nm = fieldChild( p, NodeField::Name );
        if( ts_node_is_null( nm ) )
        {
            continue;   // anonymous namespace — transparent, keep climbing
        }
        const std::string_view text = nodeTextOf( nm, src );
        const std::size_t      sep  = text.find( "::" );
        outermostNsRoot = sep == std::string_view::npos ? text : text.substr( 0, sep );
        sawNamespace    = true;
    }
    return sawNamespace ? std::optional<std::string_view>( outermostNsRoot ) : std::nullopt;
}

inline bool cppEnclosingChainRootsStd( TSNode node, std::string_view src )
{
    return cppOutermostNamedNamespaceRoot( node, src ) == std::optional<std::string_view>( "std" );
}

// A WRITTEN `std::` qualifier is resolved against where the def sits (CodeRabbit on #331). A qualified definition
// names an entity of a namespace that ENCLOSES it ([namespace.memdef]), so `void std::ranges::f() {}` written inside
// `namespace vendor { … }` defines `vendor::std::ranges::f` — the real `::std` can only be re-opened out of line at
// file scope. Such a def used to be marked std-rooted anyway, and keepStdQualifiedCandidates could then keep it as the
// target of a call to the real `std::ranges::f`: a false edge to a same-spelled def. So the qualified test holds only
// when no NAMED namespace encloses the def (an anonymous one stays transparent, as in the walk above) or the chain is
// written from the global scope (`::std::…`); every other case falls to the enclosing walk, whose outermost-root rule
// already answers `vendor` there.
// The definition-side dispatcher: an out-of-line qualified def (`std::SomeType::f() {…}`, rare but legal —
// re-opening a std entity out of line) is std-rooted exactly as a CALL with the same written chain would be,
// so it tries cppQualifiedChainRootsStd first. OR, not either/or (found by the same review pass as the climb
// above): a def can be qualified AND still need the enclosing-namespace walk — `namespace std { int
// detail::innerHelper(int) {} }` writes only the PARTIAL qualifier `detail::innerHelper` at the declarator
// (chain root "detail", not "std"), and the real answer lives in the surrounding `namespace std { … }` block
// the qualified check never looks at. Every def shape that is std-rooted at all is std-rooted by exactly one
// of the two tests — a bare in-class/in-namespace def only ever reaches the enclosing walk (its declarator is
// never a qualified_identifier, so the qualified check is a cheap, safe false) — so this is never redundant
// work pretending to be a belt-and-suspenders check.
inline bool cppDefinitionRootsStd( TSNode nameNode, std::string_view src )
{
    const std::optional<CppWrittenChainRoot> written = cppWrittenChainRoot( nameNode, src );
    if( written.has_value() && written->root == "std"
        && ( written->global || !cppOutermostNamedNamespaceRoot( nameNode, src ).has_value() ) )
    {
        return true;
    }
    return cppEnclosingChainRootsStd( nameNode, src );   // also `namespace std { int detail::f() {} }` (partial qualifier)
}

// The qualifier the 3+-segment re-split keys a REFERENCE on, from the scope half of its captured text: the last
// top-level segment, a template-id kept whole and canonical (`numeric_limits<std::size_t>` stays itself; the resolver
// falls back to the family when nothing is keyed by it). PRECONDITION: `scopeText` holds no operator tail — it is the
// part BEFORE the name's separator, and an operator never names a scope.
inline std::string cppRefQualifierText( std::string_view scopeText )
{
    const std::size_t      sep  = namesplit::lastTopLevelScopeSep( scopeText );
    const std::string_view last = skipTemplateDisambiguator( sep == std::string_view::npos ? scopeText : scopeText.substr( sep + 2 ) );
    return last.ends_with( '>' ) ? canonicalTemplateIdText( last ) : immediateScope( last );
}

// H4 RE-SPLIT of a C++ call reference's (name, qualifier), moved out of captureTagsFacts (whose complexity is
// measured). The widened qualified-call pattern binds the INNER node, so a 3+-segment call's captured text
// still carries scope (`inner::targetFn`). Recover the pair the canonical tier keys on — name = the final
// segment, qualifier = the IMMEDIATE scope — from the text itself. This must run AFTER the reference's
// finalSegment() name and qualifierOf() qualifier are set, and overwrites both when it splits: finalSegment
// truncates at the first '<', which would name `numeric_limits<std::size_t>::max` as `numeric_limits` and mint
// an edge to the wrong symbol. Inert for every 2-segment call (`rw::midFn` binds a bare identifier — no
// top-level `::` in the text) and for `ns::tmplFn<int>()` (whose captured text is just `tmplFn<int>`), so
// those keep their qualifierOf() result untouched.
//
// An OPERATOR tail is recognised first: its `<`/`>` are part of the NAME, so handing it to the angle-depth
// scan binds the wrong scope for the whole `>` family. See operatorNameStart. When the operator spelling
// starts at index 0 the capture IS the bare operator name, its parent is the qualified_identifier, and
// qualifierOf() already put the immediate scope in r.qualifier — nothing to re-split.
//
// The `template` disambiguator (see skipTemplateDisambiguator) is stepped over on the NAME half here — at
// 2 segments too, where the capture is the dependent_name itself (`template make<int>`) and nothing splits —
// and on the QUALIFIER half inside immediateScope.
inline void cppResplitRefName( RawRef& r, std::string_view nameTxt )
{
    const std::size_t opStart  = operatorNameStart( nameTxt );
    const bool        opScoped = opStart != std::string_view::npos && opStart >= 2 && nameTxt[ opStart - 1 ] == ':' && nameTxt[ opStart - 2 ] == ':';
    if( opScoped )
    {
        r.name      = finalSegment( nameTxt.substr( opStart ) );                                  // `operator>` verbatim
        r.qualifier = cppRefQualifierText( nameTxt.substr( 0, opStart - 2 ) );
        return;
    }
    if( opStart != std::string_view::npos )
    {
        return;
    }
    const std::size_t      sep    = namesplit::lastTopLevelScopeSep( nameTxt );
    const bool             hasSep = sep != std::string_view::npos;
    const std::string_view tail   = hasSep ? nameTxt.substr( sep + 2 ) : nameTxt;
    const std::string_view bare   = skipTemplateDisambiguator( tail );
    if( hasSep || bare.size() != tail.size() )   // neither a split nor a keyword: finalSegment( nameTxt ) already named it
    {
        r.name = finalSegment( bare );
    }
    if( hasSep )
    {
        r.qualifier = cppRefQualifierText( nameTxt.substr( 0, sep ) );
    }
}
// ── H4 RUST qualified-call helpers (W1-MEASURE verdict) ─────────────────────────────────────────────────
// W1 measured that the Rust PATTERN ALONE under-delivers: Rust defs carried scope="" (canonByName was fed
// only by the C++/Python arms) and Rust refs carried qualifier="", so every widened `Widget::new()` fell to
// the BARE-NAME spray — and two types defining `new` in DIFFERENT directories then hit the tier-3
// unique-or-DROP rule, killing BOTH edges with no `amb=` and no `unresolved=` movement. So the pattern ships
// WITH a qualifier (ref side) and a scope (def side); together they key the canonical `qualifier::name` tier
// that C++ already uses, and idiomatic Rust resolves PRECISELY instead of silently vanishing.


// True when `s` is spelled as a plain Rust identifier. The qualifier is a canonByName KEY half, so a segment
// that is not an identifier (`<T as Trait>`, a stray `>` from an unbalanced spelling) can only ever produce a
// key that matches nothing — returning "" instead routes the ref to the bare-name ladder, which is the honest
// fallback. Cheap, and it keeps garbage out of a lookup table.
inline bool isRustIdentifier( std::string_view s ) noexcept
{
    if( s.empty() || ( s[0] >= '0' && s[0] <= '9' ) )
    {
        return false;
    }
    for( const char c : s )
    {
        if( !( ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '_' ) )
        {
            return false;
        }
    }
    return true;
}

// The LAST segment of a Rust path spelling — the qualifier a `path::name` call keys on.
//   `Widget`                          → "Widget"        (2-segment `Widget::new()`)
//   `util::deep`                      → "deep"          (3-segment `util::deep::deepfn()`; immediate scope, as C++)
//   `Vec::<u32>`                      → "Vec"           (TURBOFISH, decided below)
//   `std::collections::HashMap::<K,V>` → "HashMap"
//   `<T as Trait>`                    → ""              (not an identifier → bare-name ladder)
// TURBOFISH DECISION (the round owes this one explicitly): Rust spells type arguments in expression position
// as `Vec::<u32>`, i.e. the `::` SURVIVES stripping the `<…>` group, where C++'s `Vec<u32>` does not. So the
// order is: strip the trailing balanced group FIRST (namesplit::stripTemplateArgs — never rfind, which would
// split inside `Foo<a::B>`), THEN drop the separator the turbofish left behind, THEN take the last TOP-LEVEL
// `::` segment. `Vec::<u32>` → `Vec::` → `Vec` → qualifier "Vec", which is the type the call actually names.
inline std::string rustPathSegment( std::string_view pathText ) noexcept
{
    std::string_view text = namesplit::stripTemplateArgs( pathText );          // `Vec::<u32>` → `Vec::`
    if( text.size() >= 2 && text.substr( text.size() - 2 ) == "::" )
    { // the turbofish `::<` separator
        text.remove_suffix( 2 );
    }
    const std::size_t sep = namesplit::lastTopLevelScopeSep( text );
    const std::string_view seg = ( sep == std::string_view::npos ) ? text : text.substr( sep + 2 );
    return isRustIdentifier( seg ) ? std::string( seg ) : std::string{};
}

// The nearest enclosing Rust scope owner's NAME, walking ancestors from `node`.
//   `impl Widget { … }` / `impl Trait for Widget { … }` → the `type:` field ("Widget") — the IMPLEMENTOR in
//        both spellings, which is exactly what a caller writes before `::`. `impl<T> Foo<T>` → "Foo".
//   `trait Shape { fn area(&self) { … } }` → "Shape"  (a defaulted trait method is called `Shape::area`)
//   `mod util { … }`                      → "util"    (only when `includeModules`)
// `includeModules=false` is the `Self::` resolution mode: `Self` is only meaningful inside an impl/trait, so a
// module must NOT be allowed to answer for it. Node kinds are Rust-unique, which is why this stays a separate
// function from enclosingScopeOf rather than three more arms in its shared list.
inline std::string rustEnclosingScopeOf( TSNode node, std::string_view src, bool includeModules )
{
    for( TSNode p = parentOf( node ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const char* t = ts_node_type( p );
        const bool  isImpl  = kindIs( t, "impl_item" );
        const bool  isTrait = kindIs( t, "trait_item" );
        const bool  isMod   = includeModules && kindIs( t, "mod_item" );
        if( !isImpl && !isTrait && !isMod )
        {
            continue;
        }

        // impl carries the implementor under `type:`; trait/mod carry their own `name:`. Anonymous/ill-formed
        // (empty text) yields "" — no usable scope — which is the same degrade as "no owner above".
        const TSNode owner = isImpl ? fieldChild( p, NodeField::Type ) : fieldChild( p, NodeField::Name );
        // V3 L-1: a container is not its OWN scope. `mod util { … }`'s definition node IS that `name:` child, so
        // the first ancestor found is the module itself and `util` would be published as `util::util` (likewise
        // `Shape::Shape`) — a self-scope in the canonical-id space, which is what ids are keyed on. Keep walking
        // to the NEXT owner instead, so a nested `mod deep` inside `mod util` still scopes to "util".
        if( !ts_node_is_null( owner ) && ts_node_eq( owner, node ) )
        {
            continue;
        }
        return rustPathSegment( nodeTextOf( owner, src ) );                      // `Foo<T>` → "Foo"; `a::B` → "B"
    }
    return {};
}

// RUST-UFCS-QUALIFIED: is `name` a type parameter of an item enclosing `node` — `fn f<T>`, `impl<T> … for T`, `trait Tr<T>`? Each
// parameter's own name is its first identifier (`T` in `T: Bound`), never a bound. A path written through one names no type.
inline bool rustEnclosingTypeParam( TSNode node, std::string_view name, std::string_view src )
{
    for( TSNode p = parentOf( node ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const char* t = ts_node_type( p );
        if( !kindIs( t, "function_item" ) && !kindIs( t, "impl_item" ) && !kindIs( t, "trait_item" ) )
        {
            continue;
        }
        const TSNode params = fieldChild( p, NodeField::TypeParameters );
        for( std::uint32_t i = 0, k = ts_node_is_null( params ) ? 0u : ts_node_named_child_count( params ); i < k; ++i )
        {
            TSNode id = ts_node_named_child( params, i );
            if( !kindIs( ts_node_type( id ), "type_identifier" ) )
            {
                const TSNode named = fieldChild( id, NodeField::Name );
                id = !ts_node_is_null( named ) ? named : ts_node_named_child_count( id ) > 0 ? ts_node_named_child( id, 0 ) : TSNode{};
            }
            if( !ts_node_is_null( id ) && kindIs( ts_node_type( id ), "type_identifier" ) && nodeTextOf( id, src ) == name )
            {
                return true;
            }
        }
    }
    return false;
}

// RUST-UFCS-QUALIFIED: the ONE type a bracketed path's written type names — `Where`, `a::Where` and `Where<T>` → "Where", a
// primitive `u8` → "u8", `Self` → the enclosing impl's type. "" when it names no one type: a type parameter, `Self` of an impl
// for one, an associated type reached through either (`B::Owned`, `Self::Item`), and every shape that is not a path (`&T`,
// `dyn Tr`, `[T]`, a tuple).
inline std::string rustBracketedTypeName( TSNode type, TSNode at, std::string_view src )
{
    const TSNode base = kindIs( ts_node_type( type ), "generic_type" ) ? fieldChild( type, NodeField::Type ) : type;
    if( ts_node_is_null( base ) )
    {
        return {};
    }
    const char*            kind = ts_node_type( base );
    const std::string_view text = nodeTextOf( base, src );
    if( kindIs( kind, "primitive_type" ) )
    {
        return std::string( text );
    }
    if( !kindIs( kind, "type_identifier" ) && !kindIs( kind, "scoped_type_identifier" ) )
    {
        return {};
    }
    const std::size_t      sep  = text.find( "::" );
    const std::string_view root = sep == std::string_view::npos ? text : text.substr( 0, sep );
    if( root == "Self" )
    {
        const std::string self = rustEnclosingScopeOf( at, src, /*includeModules=*/false );
        return sep != std::string_view::npos || self.empty() || rustEnclosingTypeParam( at, self, src ) ? std::string{} : self;
    }
    return rustEnclosingTypeParam( at, root, src ) ? std::string{} : rustPathSegment( text );
}

// RUST-UFCS-QUALIFIED: the qualifier of a call whose path is a bracketed type. `<Where as Command>::run( .. )` names Where's impl of
// Command::run and `<Where>::helper( .. )` Where's own helper, so the qualifier is the type's name, which keepRustQualifiedCandidates
// (graph.h) holds the call to — a type the tree does not define declines it, never every same-named method. A written type that
// names no one type (rustBracketedTypeName "") qualifies by the trait it is cast to or is (`<T as Tr>::m`, `<dyn Tr>::m`): the
// call dispatches to Tr's implementors. "" for any other shape (`<&T>::m`), which keeps the bare-name resolution.
inline std::string rustBracketedQualifier( TSNode bracketed, TSNode at, std::string_view src )
{
    const TSNode inner = ts_node_named_child_count( bracketed ) == 1 ? ts_node_named_child( bracketed, 0 ) : TSNode{};
    if( ts_node_is_null( inner ) )
    {
        return {};
    }
    const bool   cast  = kindIs( ts_node_type( inner ), "qualified_type" );
    const TSNode type  = cast ? fieldChild( inner, NodeField::Type ) : inner;
    std::string  named = ts_node_is_null( type ) ? std::string{} : rustBracketedTypeName( type, at, src );
    if( !named.empty() )
    {
        return named;
    }
    const TSNode trait = cast ? fieldChild( inner, NodeField::Alias )
                       : kindIs( ts_node_type( inner ), "dynamic_type" ) ? fieldChild( inner, NodeField::Trait ) : TSNode{};
    return ts_node_is_null( trait ) ? std::string{} : rustPathSegment( nodeTextOf( trait, src ) );
}

// Qualifier of a Rust CALL reference whose @name is the final segment of a `scoped_identifier`:
// `Widget::new()` → "Widget", `util::deep::deepfn()` → "deep", `Vec::<u32>::new()` → "Vec", `<Where as Command>::run()` → "Where"
// (rustBracketedQualifier). Returns "" for every other shape (bare `free()`, `w.bump()`, `generic::<u32>()`, and the crate-root `::f()`
// spelling, which has no `path:` child) → those keep the pre-existing bare-name resolution untouched.
// This is a CALL ref (isInherit=false). graph.h's Rust `impl Trait for T` CHA path reads `qualifier` too, but
// only behind `if( !ir.isInherit ) continue;`, so the two uses of the field cannot collide — gated by
// test/rustqualcheck.sh §8.
inline std::string rustQualifierOf( TSNode nameNode, std::string_view src )
{
    const TSNode parent = parentOf( nameNode );
    if( ts_node_is_null( parent ) || !kindIs( ts_node_type( parent ), "scoped_identifier" ) )
    {
        return {};
    }
    if( const TSNode path = fieldChild( parent, NodeField::Path ); !ts_node_is_null( path ) && kindIs( ts_node_type( path ), "bracketed_type" ) )
    {
        return rustBracketedQualifier( path, nameNode, src );
    }

    std::string qualifier = rustPathSegment( nodeTextOf( fieldChild( parent, NodeField::Path ), src ) );
    // `Self::helper()` — resolve `Self` to the ENCLOSING impl/trait type at EXTRACTION time, so the ref keys
    // the same canonical entry the def side wrote (`Widget::helper`). Precedent: the Rust inherit ref already
    // reads an impl header's `type:` (queries/rust/tags.scm @implementor). Falls back to bare-name when there is no impl above.
    if( qualifier == "Self" )
    {
        qualifier = rustEnclosingScopeOf( nameNode, src, /*includeModules=*/false );
    }
    return qualifier;
}

// RULE3-MEMBER-GUARD fix 4: the WHOLE qualifier a Rust path call is written with when it has more than one segment — `crate::far` for
// `crate::far::helper()`, `super::far::deep` for `super::far::deep::dd()`, `std::io` for `std::io::stdout()` — blanks dropped. "" for a
// one-segment qualifier (rustQualifierOf already holds it whole), a bare call, and a path with a generic or `<T as Trait>` segment or a
// leading `::`. rustQualifierOf keeps only the last segment, so a reader that walks the path from its root (graph.h W3, receiverevidence.h
// rustRule3Proves) reads this one; stored in Reference::fieldName (model.h), which a Rust call reference does not otherwise use.
inline std::string rustWrittenQualifier( TSNode nameNode, std::string_view src )
{
    const TSNode parent = parentOf( nameNode );
    const TSNode path   = ts_node_is_null( parent ) || !kindIs( ts_node_type( parent ), "scoped_identifier" ) ? TSNode{} : fieldChild( parent, NodeField::Path );
    if( ts_node_is_null( path ) || !kindIs( ts_node_type( path ), "scoped_identifier" ) )
    {
        return {};
    }
    std::string out;
    for( const char c : nodeTextOf( path, src ) )
    {
        if( c != ' ' && c != '\t' && c != '\n' && c != '\r' )
        {
            out.push_back( c );
        }
    }
    return out.find_first_of( "<>" ) != std::string::npos || out.starts_with( "::" ) ? std::string{} : out;
}

// RUST-MACRO-PATH: a path macro invocation's qualifier from its written path (`crate`, `axum_core`, `$crate::a`), `$crate` (the crate
// of the macro whose transcriber spells it) read as `crate`: the last segment into `qualifier`, and the whole path, blanks dropped, into
// `written` when it has more than one segment — the pair rustQualifierOf / rustWrittenQualifier give a path call. A generic or
// `<T as Trait>` segment, a leading `::` or a non-identifier segment leaves both empty (the site reads as a bare name).
inline void rustMacroPathOf( std::string_view pathText, std::string& qualifier, std::string& written )
{
    qualifier.clear();
    written.clear();
    std::string out;
    for( const char c : pathText )
    {
        if( c != ' ' && c != '\t' && c != '\n' && c != '\r' )
        {
            out.push_back( c );
        }
    }
    if( out.starts_with( "$crate" ) && ( out.size() == 6 || out[ 6 ] == ':' ) )
    {
        out.erase( 0, 1 );
    }
    if( out.empty() || out.starts_with( "::" ) || out.find_first_of( "<>$" ) != std::string::npos )
    {
        return;
    }
    const std::size_t      sep  = out.rfind( "::" );
    const std::string_view last = sep == std::string::npos ? std::string_view( out ) : std::string_view( out ).substr( sep + 2 );
    if( !isRustIdentifier( last ) )
    {
        return;
    }
    qualifier.assign( last );
    if( sep != std::string::npos )
    {
        written = std::move( out );
    }
}

// RUST-MACRO-PATH: the `$crate::…::name!` invocations a `macro_rules!` transcriber spells, as Macro references at their own byte, so
// the macro definition's span owns them and the graph connects THROUGH the macro (`wrap_thing` → `other_thing`, axum's
// `__define_rejection` → `__log_rejection`). A token tree is not parsed, so this is a lexical scan over the definition, kept to the
// `$crate`-rooted path: the one spelling that names the defining crate's macro by construction (a bare `name!` in a transcriber may
// name a macro of the expansion site: not read, a floor). String, raw-string and char literals and (nested) comments are skipped;
// `$crate::x != y` is no call.
namespace rust_transcriber_scan
{
// blanks: space, tab, CR, LF (rw::isJsonWs is exactly that set); identifier bytes: namesplit::isIdentChar (ASCII)
inline std::uint32_t skipBlanks( std::string_view src, std::uint32_t k, std::uint32_t end ) noexcept
{
    while( k < end && rw::isJsonWs( src[ k ] ) )
    {
        ++k;
    }
    return k;
}
// A string literal at `i` (`"` to its unescaped close): moves `i` past it, adding the newlines it holds to `line`, the one an escape
// skips included (a string continuation, `"a \<newline> b"`: CodeRabbit #633).
inline void skipStringLiteral( std::string_view src, std::uint32_t& i, std::uint32_t end, std::uint32_t& line ) noexcept
{
    for( ++i; i < end && src[ i ] != '"'; i += ( src[ i ] == '\\' && i + 1 < end ) ? 2u : 1u )
    {
        const bool escaped = src[ i ] == '\\' && i + 1 < end;
        line += src[ escaped ? i + 1 : i ] == '\n' ? 1u : 0u;
    }
    ++i;
}
// A comment at `i` (`//` or `/*`): moves `i` past it (a line comment stops at its newline, which the caller counts), adding the
// newlines a block comment holds to `line`. Rust block comments nest (`/* a /* b */ still a comment */`), so the outer `*/` closes
// it (CodeRabbit #627). False, `i` unmoved, when `i` starts none.
inline bool skipComment( std::string_view src, std::uint32_t& i, std::uint32_t end, std::uint32_t& line ) noexcept
{
    const char next = i + 1 < end ? src[ i + 1 ] : '\0';
    if( src[ i ] != '/' || ( next != '/' && next != '*' ) )
    {
        return false;
    }
    if( next == '/' )
    {
        i = static_cast<std::uint32_t>( std::min<std::size_t>( src.find( '\n', i ), end ) );
        return true;
    }
    std::uint32_t depth = 1;
    for( i += 2; i < end && depth > 0; )
    {
        const std::string_view two = src.substr( i, 2 );
        line += src[ i ] == '\n' ? 1u : 0u;
        depth += two == "/*" ? 1u : 0u;
        depth -= two == "*/" ? 1u : 0u;
        i += two == "/*" || two == "*/" ? 2u : 1u;
    }
    return true;
}
// A raw string at `i` (`r"…"`, `r#"…"#`, `br##"…"##`: no escapes, closed only by `"` and as many `#` as opened it): moves `i` past
// it, adding the newlines it holds to `line` (CodeRabbit #627: an embedded `"` does not close it). False, `i` unmoved, when the `r`
// is part of an identifier or no raw string starts there.
inline bool skipRawString( std::string_view src, std::uint32_t& i, std::uint32_t end, std::uint32_t& line ) noexcept
{
    const bool tokenStart = i == 0 || !namesplit::isIdentChar( src[ i - 1 ] ) || ( src[ i - 1 ] == 'b' && ( i == 1 || !namesplit::isIdentChar( src[ i - 2 ] ) ) );
    if( src[ i ] != 'r' || !tokenStart )
    {
        return false;
    }
    std::uint32_t q = i + 1;
    while( q < end && src[ q ] == '#' )
    {
        ++q;
    }
    if( q >= end || src[ q ] != '"' )
    {
        return false;
    }
    const std::string closer = "\"" + std::string( q - i - 1, '#' );
    const std::size_t close  = src.substr( 0, end ).find( closer, q + 1 );
    const std::uint32_t stop = close == std::string_view::npos ? end : static_cast<std::uint32_t>( close + closer.size() );
    line += static_cast<std::uint32_t>( std::count( src.begin() + i, src.begin() + stop, '\n' ) );
    i = stop;
    return true;
}
// A char literal at `i` (`'"'`, `'\''`, `'\u{22}'`): moves `i` past it, so its quote opens no string. False for a lifetime or label
// (`'a`), which has no closing `'` right after one character or an escape.
inline bool skipCharLiteral( std::string_view src, std::uint32_t& i, std::uint32_t end ) noexcept
{
    if( src[ i ] != '\'' || i + 2 >= end )
    {
        return false;
    }
    if( src[ i + 1 ] != '\\' )
    {
        if( src[ i + 2 ] != '\'' )
        {
            return false;   // a lifetime or a label
        }
        i += 3;
        return true;
    }
    const std::size_t close = src.substr( 0, end ).find( '\'', i + 3 );
    if( close == std::string_view::npos || close > i + 12 )
    {
        return false;
    }
    i = static_cast<std::uint32_t>( close + 1 );
    return true;
}
// Any literal or comment at `i` that the scan must not read calls in: moves `i` past it. False, `i` unmoved, when none starts.
inline bool skipLiteralOrComment( std::string_view src, std::uint32_t& i, std::uint32_t end, std::uint32_t& line ) noexcept
{
    if( src[ i ] == '"' )
    {
        skipStringLiteral( src, i, end, line );
        return true;
    }
    return skipRawString( src, i, end, line ) || skipCharLiteral( src, i, end ) || skipComment( src, i, end, line );
}
// `$crate` at `at` followed by ( `::` ident )+ `!` (not `!=`): the last segment's [nameAt, nameEnd). Only peeks.
inline bool cratePathMacroAt( std::string_view src, std::uint32_t at, std::uint32_t end, std::uint32_t& nameAt, std::uint32_t& nameEnd ) noexcept
{
    nameAt = nameEnd = 0;
    std::uint32_t j  = at + 6;
    for( ;; )
    {
        std::uint32_t k = skipBlanks( src, j, end );
        if( k + 1 >= end || src[ k ] != ':' || src[ k + 1 ] != ':' )
        {
            break;
        }
        const std::uint32_t segAt = skipBlanks( src, k + 2, end );
        for( k = segAt; k < end && namesplit::isIdentChar( src[ k ] ); ++k )
        {
        }
        if( k == segAt )
        {
            break;
        }
        nameAt  = segAt;
        nameEnd = k;
        j       = k;
    }
    j = skipBlanks( src, j, end );
    return nameEnd > nameAt && j < end && src[ j ] == '!' && ( j + 1 >= end || src[ j + 1 ] != '=' );
}
// Where one `$crate::a::name!` sits: `$crate` at byte `at`, the macro name at [nameAt, nameEnd), in file `fileId` on 1-based `line`
// (five uint32_t, named at the call).
struct CrateMacroSite
{
    std::uint32_t at      = 0;
    std::uint32_t nameAt  = 0;
    std::uint32_t nameEnd = 0;
    std::uint32_t fileId  = 0;
    std::uint32_t line    = 0;
};
// The Macro reference for `$crate::a::name!` at `site.at`, its written path read by rustMacroPathOf (`$crate` as `crate`).
inline RawRef cratePathMacroRef( std::string_view src, CrateMacroSite site )
{
    const std::uint32_t at      = site.at;
    const std::uint32_t nameAt  = site.nameAt;
    const std::uint32_t nameEnd = site.nameEnd;
    const std::uint32_t fileId  = site.fileId;
    const std::uint32_t line    = site.line;
    std::string_view path = src.substr( at, nameAt - at );   // `$crate::a::` — its trailing `::` dropped
    while( !path.empty() && ( rw::isJsonWs( path.back() ) || path.back() == ':' ) )
    {
        path.remove_suffix( 1 );
    }
    RawRef r;
    r.fileId    = fileId;
    r.startByte = at;
    r.line      = line;
    r.lang      = Lang::Rust;
    r.role      = RefRole::Macro;
    r.name      = std::string( src.substr( nameAt, nameEnd - nameAt ) );
    std::string qualifier;
    std::string written;
    rustMacroPathOf( path, qualifier, written );
    r.qualifier = qualifier;
    if( !written.empty() )
    {
        r.setFieldName( std::move( written ) );
    }
    return r;
}

// BX2 FIX 5 — CALLS IN A TRANSCRIBER (test/rustmacrocallcheck.sh). axum calls Route::oneshot_inner_owned twice only inside the
// fn-local `call!` macro_rules of MethodRouter::call_with_state (`return route.oneshot_inner_owned($req);`): a token tree is not
// parsed, so no tags pattern saw the call and --callers missed the file. The same lexical floor the C macro-body scan keeps
// (ingest_relations.h captureMacroBodyCalls), over each rule's TRANSCRIBER only (the right of `=>`; a matcher holds fragment
// specifiers, never calls): a call-shaped `name(`, `.name(` (a member call) or `a::b::name(` / `$crate::a::name(` (a path call,
// its qualifier and written path read as a macro path's are, `$crate` as `crate`), one Call reference at the name's byte, so the
// macro's span owns it and the graph connects THROUGH the macro, as it does for C. Not read: a metavariable (`$f(`), a keyword
// (`if (`, `match (`), a definition (`fn name(`), a macro (`name!(`), a turbofish or generic path segment (`Vec::<T>::new(`,
// a floor), anything in a literal or comment. `Self::` names the impl of the EXPANSION site: read as a bare name.
inline constexpr std::array<std::string_view, 32> kTranscriberKeywords = {
    "if", "while", "match", "for", "return", "loop", "in", "as", "let", "mut", "ref", "move", "unsafe", "async", "await", "fn",
    "impl", "where", "dyn", "else", "break", "continue", "struct", "enum", "union", "type", "use", "mod", "pub", "const", "static", "trait" };
// The previous non-blank byte before `at` within [begin, at), or '\0'; `before` receives its index.
inline char prevNonBlank( std::string_view src, std::uint32_t begin, std::uint32_t at, std::uint32_t& before ) noexcept
{
    for( std::uint32_t k = at; k > begin; --k )
    {
        if( !rw::isJsonWs( src[ k - 1 ] ) )
        {
            before = k - 1;
            return src[ k - 1 ];
        }
    }
    before = begin;
    return '\0';
}
// True when the word right before `at` (blanks skipped) is `fn`: `fn name(` defines, it does not call.
inline bool afterFnKeyword( std::string_view src, std::uint32_t begin, std::uint32_t at ) noexcept
{
    std::uint32_t before = 0;
    if( prevNonBlank( src, begin, at, before ) != 'n' || before < begin + 1 || src[ before - 1 ] != 'f' )
    {
        return false;
    }
    return before - 1 == begin || !namesplit::isIdentChar( src[ before - 2 ] );
}
// RUST-TURBOFISH: one past the block or line comment that starts at `k` (`k` itself when none starts there; `end + 1` when it never
// closes inside [k, end)). A comment is whitespace to Rust, so a `>`, `;` or `{` inside one belongs to no type list.
inline std::uint32_t pastComment( std::string_view src, std::uint32_t k, std::uint32_t end ) noexcept
{
    if( src[ k ] != '/' || k + 1 >= end || ( src[ k + 1 ] != '*' && src[ k + 1 ] != '/' ) )
    {
        return k;
    }
    const std::string_view stop = src[ k + 1 ] == '*' ? "*/" : "\n";
    const std::size_t      at   = src.find( stop, k + 2 );
    return at == std::string_view::npos || at >= end ? end + 1 : static_cast< std::uint32_t >( at + stop.size() );
}
// RUST-TURBOFISH: the bracket depths of a generic-argument list being scanned: `<`/`>` pairs and `[`/`]` pairs.
struct ArgDepth
{
    std::uint32_t angle  = 0;
    std::uint32_t square = 0;
    // A byte no type list holds: `{`, `}`, or a `;` outside `[..]` (an array type `[u8; 4]` holds one).
    [[nodiscard]] bool rejects( char c ) const noexcept { return c == '{' || c == '}' || ( c == ';' && square == 0 ); }
    // Counts `c`; true when it is the `>` that closes the whole list. `->` (a `Fn(u8) -> u8` argument) closes nothing.
    bool closes( char c, char prev ) noexcept
    {
        square += c == '[';
        square -= c == ']' && square > 0;
        angle += c == '<';
        return c == '>' && prev != '-' && --angle == 0;
    }
};
// RUST-TURBOFISH: the end of the generic-argument list whose `<` sits at `open` — one past its matching `>` — or `open` itself
// when the list does not close inside [open, end) or meets a byte no type list holds (see ArgDepth::rejects).
inline std::uint32_t pastGenericArgs( std::string_view src, std::uint32_t open, std::uint32_t end ) noexcept
{
    ArgDepth depth;
    for( std::uint32_t k = open; k < end; ++k )
    {
        const std::uint32_t after = pastComment( src, k, end );
        if( after > end )
        {
            return open;
        }
        if( after != k )
        {
            k = after - 1;
            continue;
        }
        if( depth.rejects( src[ k ] ) )
        {
            return open;
        }
        if( depth.closes( src[ k ], src[ k - 1 ] ) )
        {
            return k + 1;
        }
    }
    return open;
}
// A path segment `seg::` followed at `at` by something other than an identifier: true when it is a turbofish that ENDS the path —
// `f::<T>` with no `::` after its `>` — and then `at` sits past the `>`. False (`at` unmoved) for an unclosed `::<`, a metavariable
// `x::$m` and anything else; false with `at` past the `>` for a turbofish on a TYPE segment (`Vec::<T>::new`), which reads no call.
inline bool endsAtTurbofish( std::string_view src, std::uint32_t& at, std::uint32_t end ) noexcept
{
    const std::uint32_t past = at < end && src[ at ] == '<' ? pastGenericArgs( src, at, end ) : at;
    if( past == at )
    {
        return false;
    }
    at                        = past;
    const std::uint32_t after = skipBlanks( src, at, end );
    return !( after + 1 < end && src[ after ] == ':' && src[ after + 1 ] == ':' );
}
// One path `seg ( :: seg )*` starting at `at` (an identifier or `$crate`): moves `at` past it, the last segment's bytes into
// [nameAt, nameEnd). A turbofish on the LAST segment (`f::<T>`, `a::f::<Vec<T>>`) is read past, so the `(` after it makes the
// path a call of `f` (RUST-TURBOFISH). False when a segment is not an identifier (a metavariable, a turbofish on a TYPE segment
// `Vec::<T>::new`, an unclosed `::<`): `at` then sits past what was read.
inline bool readCallPath( std::string_view src, std::uint32_t& at, std::uint32_t end, std::uint32_t& nameAt, std::uint32_t& nameEnd ) noexcept
{
    for( bool first = true;; first = false )
    {
        std::uint32_t k = at;
        if( first && src[ k ] == '$' )
        {
            k += 6;   // `$crate`, checked by the caller
        }
        else
        {
            while( k < end && namesplit::isIdentChar( src[ k ] ) )
            {
                ++k;
            }
        }
        if( k == at )
        {
            return false;
        }
        nameAt  = at;
        nameEnd = k;
        at      = k;
        const std::uint32_t sep = skipBlanks( src, k, end );
        if( sep + 1 >= end || src[ sep ] != ':' || src[ sep + 1 ] != ':' )
        {
            return true;
        }
        at = skipBlanks( src, sep + 2, end );
        if( at >= end || !namesplit::isIdentChar( src[ at ] ) )
        {
            return endsAtTurbofish( src, at, end );   // `f::<T>` ends the path; `x::$m`, `Vec::<T>::new`: not a plain path
        }
    }
}
// The Call reference for the call whose path starts at `pathAt` and whose last segment is [nameAt, nameEnd).
inline RawRef transcriberCallRef( std::string_view src, std::uint32_t pathAt, std::uint32_t nameAt, std::uint32_t nameEnd, bool member,
                                  std::uint32_t fileId, std::uint32_t line )
{
    RawRef r;
    r.fileId     = fileId;
    r.startByte  = nameAt;
    r.line       = line;
    r.lang       = Lang::Rust;
    r.role       = RefRole::Call;
    r.memberCall = member;
    r.name       = std::string( src.substr( nameAt, nameEnd - nameAt ) );
    if( nameAt > pathAt )
    {
        std::string_view path = src.substr( pathAt, nameAt - pathAt );   // `a::b::` — its trailing `::` dropped
        while( !path.empty() && ( rw::isJsonWs( path.back() ) || path.back() == ':' ) )
        {
            path.remove_suffix( 1 );
        }
        std::string qualifier;
        std::string written;
        rustMacroPathOf( path, qualifier, written );
        if( qualifier != "Self" )
        {
            r.qualifier = qualifier;
            if( !written.empty() )
            {
                r.setFieldName( std::move( written ) );   // the whole written qualifier, as a path call's (model.h Reference::fieldName)
            }
        }
    }
    return r;
}
// The calls one transcriber token tree [begin, end) spells, starting on 1-based line `line`.
inline void scanTranscriberCalls( std::string_view src, std::uint32_t begin, std::uint32_t end, std::uint32_t line, std::uint32_t fileId,
                                  std::vector<RawRef>& refs )
{
    std::uint32_t i = begin;
    while( i < end )
    {
        if( src[ i ] == '\n' )
        {
            ++line;
            ++i;
            continue;
        }
        if( skipLiteralOrComment( src, i, end, line ) )
        {
            continue;
        }
        const bool atCrate = src[ i ] == '$' && src.substr( i, 6 ) == "$crate" && !( i + 6 < end && namesplit::isIdentChar( src[ i + 6 ] ) );
        const bool atWord  = namesplit::isIdentChar( src[ i ] ) && !( src[ i ] >= '0' && src[ i ] <= '9' ) && ( i == begin || !namesplit::isIdentChar( src[ i - 1 ] ) );
        if( !atCrate && !atWord )
        {
            ++i;
            continue;
        }
        if( atWord && i > begin && src[ i - 1 ] == '$' )
        {
            while( i < end && namesplit::isIdentChar( src[ i ] ) )   // a metavariable `$name`: never a callee here
            {
                ++i;
            }
            continue;
        }
        std::uint32_t       before  = 0;
        const char          prev    = prevNonBlank( src, begin, i, before );
        const bool          member  = prev == '.' && !( before > begin && src[ before - 1 ] == '.' );   // `x.f(`, never a range `..f(`
        const bool          pathed  = prev == ':' && before > begin && src[ before - 1 ] == ':';       // mid-path: a start this scan does not read
        const std::uint32_t pathAt  = i;
        std::uint32_t       nameAt  = 0;
        std::uint32_t       nameEnd = 0;
        const bool          plain   = readCallPath( src, i, end, nameAt, nameEnd );
        const std::uint32_t toName  = static_cast<std::uint32_t>( std::count( src.begin() + pathAt, src.begin() + nameAt, '\n' ) );
        const std::uint32_t inPath  = static_cast<std::uint32_t>( std::count( src.begin() + pathAt, src.begin() + i, '\n' ) );
        const std::uint32_t next    = skipBlanks( src, i, end );
        const bool          call    = plain && !pathed && next < end && src[ next ] == '(' && !( atCrate && nameAt == pathAt )
                                   && !std::ranges::contains( kTranscriberKeywords, src.substr( nameAt, nameEnd - nameAt ) ) && !( nameAt == pathAt && afterFnKeyword( src, begin, pathAt ) );
        if( call )
        {
            refs.push_back( transcriberCallRef( src, pathAt, nameAt, nameEnd, member && nameAt == pathAt, fileId, line + toName ) );
        }
        line += inPath;   // the scan resumes past the path; a newline inside it is counted here
    }
}
// Each rule's transcriber (`macro_rule`'s right:) of `macroDef`, in source order.
inline void scanMacroTranscribers( TSNode macroDef, std::uint32_t fileId, std::string_view src, std::vector<RawRef>& refs )
{
    const std::uint32_t rules = ts_node_named_child_count( macroDef );
    for( std::uint32_t c = 0; c < rules; ++c )
    {
        const TSNode rule  = ts_node_named_child( macroDef, c );
        const TSNode right = kindIs( ts_node_type( rule ), "macro_rule" ) ? fieldChild( rule, NodeField::Right ) : TSNode{};
        if( !ts_node_is_null( right ) && ts_node_end_byte( right ) <= src.size() )
        {
            scanTranscriberCalls( src, ts_node_start_byte( right ), ts_node_end_byte( right ), ts_node_start_point( right ).row + 1, fileId, refs );
        }
    }
}
}   // namespace rust_transcriber_scan

inline void captureRustTranscriberMacroCalls( TSNode macroDef, std::uint32_t fileId, std::string_view src, std::vector<RawRef>& refs )
{
    using namespace rust_transcriber_scan;
    scanMacroTranscribers( macroDef, fileId, src, refs );   // BX2 FIX 5: the calls each transcriber spells
    const std::uint32_t end  = std::min<std::uint32_t>( ts_node_end_byte( macroDef ), static_cast<std::uint32_t>( src.size() ) );
    std::uint32_t       line = ts_node_start_point( macroDef ).row + 1;
    std::uint32_t       i    = ts_node_start_byte( macroDef );
    while( i < end )
    {
        if( src[ i ] == '\n' )
        {
            ++line;
            ++i;
            continue;
        }
        if( skipLiteralOrComment( src, i, end, line ) )
        {
            continue;
        }
        const bool atCrate = src[ i ] == '$' && src.substr( i, 6 ) == "$crate" && !( i + 6 < end && namesplit::isIdentChar( src[ i + 6 ] ) );
        if( !atCrate )
        {
            ++i;
            continue;
        }
        std::uint32_t nameAt  = 0;
        std::uint32_t nameEnd = 0;
        if( cratePathMacroAt( src, i, end, nameAt, nameEnd ) )
        {
            refs.push_back( cratePathMacroRef( src, { .at = i, .nameAt = nameAt, .nameEnd = nameEnd, .fileId = fileId, .line = line } ) );
        }
        i += 6;   // resume past `$crate` so a newline inside the path is still counted
    }
}

// The name a written type ends in: `Deb`, `*Deb` → "Deb"; `Stack[T]`, `*Stack[T]`, `Foo<T>` → the name, never the
// argument list; Go `pkg.T` → "T"; a TS `a.b.C` member chain → "C". "" for any other form (a slice, map, func type).
// Shared by the receiver evidence in ingest_binds.h and the Go receiver row of kScopeOwners below.
inline std::string_view finalTypeSegment( TSNode typeNode, std::string_view src )
{
    for( int guard = 0; guard < 8 && !ts_node_is_null( typeNode ); ++guard )
    {
        const char* t = ts_node_type( typeNode );
        if( kindIs( t, "type_identifier" ) || kindIs( t, "identifier" ) || kindIs( t, "simple_identifier" ) )
        {
            return pattern::nodeText( typeNode, src );
        }
        if( kindIs( t, "qualified_type" ) )                  // Go `pkg.T`
        {
            typeNode = fieldChild( typeNode, NodeField::Name );
        }
        else if( kindIs( t, "pointer_type" ) || kindIs( t, "generic_type" ) || kindIs( t, "parenthesized_type" ) )
        {
            typeNode = ts_node_named_child_count( typeNode ) > 0 ? ts_node_named_child( typeNode, ts_node_named_child_count( typeNode ) - 1 ) : TSNode{};
            if( !ts_node_is_null( typeNode ) && kindIs( t, "generic_type" ) )
            {
                typeNode = ts_node_named_child( parentOf( typeNode ), 0 );   // `Foo<T>`: the name, never the argument list
            }
        }
        else if( kindIs( t, "member_expression" ) || kindIs( t, "scoped_type_identifier" ) || kindIs( t, "nested_identifier" ) )
        {
            const std::uint32_t n = ts_node_named_child_count( typeNode );
            typeNode = n > 0 ? ts_node_named_child( typeNode, n - 1 ) : TSNode{};
            if( !ts_node_is_null( typeNode ) && kindIs( ts_node_type( typeNode ), "property_identifier" ) )
            {
                return pattern::nodeText( typeNode, src );
            }
        }
        else
        {
            return {};
        }
    }
    return {};
}

// Slice 9a: the enclosing-scope walker as ROWS. A row names a scope-owner node kind, how the owner's name is read, and
// which definitions under it the owner scopes. The kinds are grammar spellings, and a kind another grammar also spells
// would silently scope that grammar too; so only the grammars whose owner kinds collide with no other routed grammar sit
// here (C++, Python, Go — see LangFacts::defScopeWalker). Rust, Kotlin and Ruby keep their own walkers for the reasons in
// the notes above each (Kotlin's and Ruby's kinds collide with Java/Swift/TS/JS; Rust's impl/trait/mod reading differs).
enum class ScopeNameRead : std::uint8_t
{
    NameField,      // the owner's `name:` field, through cppScopeNameText (C++ template ids; every other name verbatim)
    ReceiverType,   // Go method_declaration: the receiver parameter's type with `*` and type arguments stripped
};
enum class ScopeReach : std::uint8_t
{
    SelfAndInside,   // C++/Python: every def under the owner, the owner's own name included (`class Foo` sc="Foo", kept as is)
    InsideOnly,      // Go type_spec / type_alias: its members (an interface's method_elem), never the type's own name
    SelfOnly,        // Go method_declaration: the method's own name; a def in its body (a local var, a func literal) is a local
};
struct ScopeOwnerRow
{
    std::string_view kind;
    ScopeNameRead    read;
    ScopeReach       reach;
};
inline constexpr std::array<ScopeOwnerRow, 7> kScopeOwners = { {
    { "class_specifier", ScopeNameRead::NameField, ScopeReach::SelfAndInside },        // C++
    { "struct_specifier", ScopeNameRead::NameField, ScopeReach::SelfAndInside },       // C++
    { "namespace_definition", ScopeNameRead::NameField, ScopeReach::SelfAndInside },   // C++
    { "class_definition", ScopeNameRead::NameField, ScopeReach::SelfAndInside },       // Python
    { "method_declaration", ScopeNameRead::ReceiverType, ScopeReach::SelfOnly },       // Go (test/goscopecheck.sh)
    { "type_spec", ScopeNameRead::NameField, ScopeReach::InsideOnly },                 // Go (test/goscopecheck.sh)
    { "type_alias", ScopeNameRead::NameField, ScopeReach::InsideOnly },                // Go `type A = interface{…}` (arm I)
} };

// Does owner `p` (matched to `row`) scope the definition named by `node`? The reach column: a Go type's own name and a
// def inside a method body are NOT its members.
inline bool ownerScopes( const ScopeOwnerRow& row, TSNode p, TSNode node ) noexcept
{
    if( row.reach == ScopeReach::SelfAndInside )
    {
        return true;
    }
    const bool self = ts_node_eq( fieldChild( p, NodeField::Name ), node );
    return self == ( row.reach == ScopeReach::SelfOnly );
}

// Go `func (d *Deb) m()` / `func (Stack[T]) m()`: the receiver's type name; "" when the declaration has no receiver.
inline std::string_view receiverTypeName( TSNode method, std::string_view src )
{
    const TSNode list = fieldChild( method, NodeField::Receiver );
    // the parameter_declaration, not named child 0: a comment in the list is a named child too (arm I)
    const TSNode decl = ts_node_is_null( list ) ? TSNode{} : firstChildOfKind( list, /*namedOnly=*/true, { "parameter_declaration" } );
    return ts_node_is_null( decl ) ? std::string_view{} : finalTypeSegment( fieldChild( decl, NodeField::Type ), src );
}

// The nearest owner row that scopes `node` (a definition's name node), read per its row; "" at file level and for an
// anonymous C++/Python owner. The scope is what canonical resolution and P2-D Rule-1 narrowing key on (a
// `self.m()`/`this->m()`/bare member call resolves to scope::m) and what a `Type::m` selector matches.
inline std::string enclosingScopeOf( TSNode node, std::string_view src )
{
    for( TSNode p = parentOf( node ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const std::string_view kind( ts_node_type( p ) );   // one strlen per ancestor, then a compare per row
        for( const ScopeOwnerRow& row : kScopeOwners )
        {
            if( row.kind != kind || !ownerScopes( row, p, node ) )
            {
                continue;
            }
            if( row.read == ScopeNameRead::NameField )
            {
                // `struct Slot<bool>` → "Slot"; every non-template name keeps its written text; anonymous (no `name:`) → ""
                return cppScopeNameText( fieldChild( p, NodeField::Name ), src );
            }
            const std::string_view recv = receiverTypeName( p, src );
            if( !recv.empty() )
            {
                return std::string( recv );
            }
            // no receiver read: not this row's shape (another grammar's method_declaration), so the walk goes on
        }
    }
    return {};
}

// Kotlin: the enclosing class/object/companion-object of a definition. Not folded into the shared
// enclosingScopeOf for two reasons, each sufficient alone. (1) Its scope-owner kinds carry NO `name:`
// field in this grammar — class_declaration/object_declaration/companion_object expose the name only as
// a positional `type_identifier` child — so the shared walker's field lookup would read "no scope" on
// every call rather than fail loudly. (2) `class_declaration` is also a node kind in the Java, C#,
// TypeScript and Swift grammars, WITH a `name:` field there, so listing it in the shared walker would
// silently start scoping those languages' definitions too — Ruby's bare-word collision argument (below)
// in a different spelling. Anonymous companion objects (`companion object { ... }`) have no
// type_identifier child and are walked THROUGH, exactly like Ruby's `class << self` singleton_class,
// so a member of one scopes to the class that owns it.
inline std::string kotlinEnclosingScopeOf( TSNode nameNode, std::string_view src )
{
    for( TSNode p = parentOf( nameNode ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const char* t = ts_node_type( p );
        const bool scopeOwner =    kindIs( t, "class_declaration" )
                                 || kindIs( t, "object_declaration" )
                                 || kindIs( t, "companion_object" );
        if( !scopeOwner )
        {
            continue;
        }
        const TSNode nm = firstChildOfType( p, "type_identifier" );
        if( ts_node_is_null( nm ) || ts_node_eq( nm, nameNode ) )
        {
            continue;   // anonymous companion object (walk through to whatever encloses IT), OR this
                         // IS the definition being scoped (its scope is what encloses it) — same outcome
        }
        return std::string( nodeTextOf( nm, src ) );
    }
    return {};
}

// Proto (PROTO-INDEX): the enclosing message, enum or service of a definition: a nested message's or enum's owner, an
// enum value's enum, an rpc's service. The grammar names none of these by field, so the name is the one named child of the
// owner's *_name kind. The definition's own node is walked through (its name node lies inside it). "" at file level.
inline std::string protoEnclosingScopeOf( TSNode nameNode, std::string_view src )
{
    for( TSNode p = parentOf( nameNode ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const char* t        = ts_node_type( p );
        const char* nameKind = ( kindIs( t, "message" ) || kindIs( t, "group" ) ) ? "message_name"
                             : kindIs( t, "enum" )                               ? "enum_name"
                             : kindIs( t, "service" )                            ? "service_name"
                                                                                 : nullptr;
        if( nameKind == nullptr )
        {
            continue;
        }
        const TSNode nm = firstChildOfKind( p, /*namedOnly=*/true, { nameKind } );
        if( ts_node_is_null( nm ) )
        {
            return {};
        }
        const std::uint32_t a = ts_node_start_byte( nm ), b = ts_node_end_byte( nm );
        if( a <= ts_node_start_byte( nameNode ) && ts_node_end_byte( nameNode ) <= b )
        {
            continue;   // this IS the definition being scoped
        }
        return ( a <= b && b <= src.size() ) ? std::string( src.substr( a, b - a ) ) : std::string{};
    }
    return {};
}

// Zig: the enclosing named container (struct / enum / union / opaque bound by a variable_declaration) of a
// definition. Not folded into shared kScopeOwners because container nodes carry no `name:` field (the name is
// the enclosing variable_declaration's identifier) and `struct_declaration` / `variable_declaration` are node
// kinds in C# and JavaScript too. An unnamed container (such as `return struct { ... }` in a type constructor)
// stops the walk and returns "" rather than leaking an outer container's name onto its methods.
inline std::string zigEnclosingScopeOf( TSNode nameNode, std::string_view src )
{
    for( TSNode p = parentOf( nameNode ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const char* t = ts_node_type( p );
        if( !kindIs( t, "struct_declaration" ) && !kindIs( t, "enum_declaration" )
            && !kindIs( t, "union_declaration" ) && !kindIs( t, "opaque_declaration" ) )
        {
            continue;
        }
        const TSNode decl = parentOf( p );
        if( ts_node_is_null( decl ) || !kindIs( ts_node_type( decl ), "variable_declaration" ) )
        {
            return {};
        }
        const TSNode nm = firstChildOfKind( decl, /*namedOnly=*/true, { "identifier" } );
        if( ts_node_is_null( nm ) || ts_node_eq( nm, nameNode ) )
        {
            return {};
        }
        return bareIdentifierKey( QuotedIdentifier::ZigAt, nodeTextOf( nm, src ) );   // keyed as the container's definition is (defNameFromCapture)
    }
    return {};
}

// SystemVerilog: the name node of a scope owner — a class, package, interface class, checker, or a module / interface / program
// (whose name sits in its ANSI or non-ANSI header, or directly on the declaration for the `(.*)` and extern forms). Null when
// `p` owns no scope.
inline TSNode svScopeOwnerName( TSNode p )
{
    const char* t = ts_node_type( p );
    const bool  named = kindIs( t, "class_declaration" ) || kindIs( t, "package_declaration" ) || kindIs( t, "interface_class_declaration" )
                     || kindIs( t, "checker_declaration" );
    const bool  headed = kindIs( t, "module_declaration" ) || kindIs( t, "interface_declaration" ) || kindIs( t, "program_declaration" );
    if( !named && !headed )
    {
        return TSNode{};
    }
    const TSNode direct = fieldChild( p, NodeField::Name );
    if( !ts_node_is_null( direct ) || named )
    {
        return direct;
    }
    const TSNode header = firstChildOfKind( p, /*namedOnly=*/true, { "module_ansi_header", "module_nonansi_header", "interface_ansi_header",
                                                                     "interface_nonansi_header", "program_ansi_header", "program_nonansi_header" } );
    return ts_node_is_null( header ) ? TSNode{} : fieldChild( header, NodeField::Name );
}

// SystemVerilog: the class name of an out-of-body method (`function void Base::m();`: a class_scope beside the name in its
// function / task body declaration `head`), or null for any other head. The grammar lays a qualified scope out FLAT, every
// segment a direct simple_identifier child of class_type (`Outer::Inner::m` -> Outer, Inner; `pkg::Cls::m` -> pkg, Cls), so
// the class that owns the method is the LAST one: the same scope an in-class method of Inner (or Cls) is given.
inline TSNode svOutOfBodyClassName( TSNode head )
{
    if( ts_node_is_null( head ) || !( kindIs( ts_node_type( head ), "function_body_declaration" ) || kindIs( ts_node_type( head ), "task_body_declaration" ) ) )
    {
        return TSNode{};
    }
    const TSNode classScope = firstChildOfKind( head, /*namedOnly=*/true, { "class_scope" } );
    const TSNode classType  = ts_node_is_null( classScope ) ? TSNode{} : firstChildOfKind( classScope, /*namedOnly=*/true, { "class_type" } );
    TSNode       last {};
    if( !ts_node_is_null( classType ) )
    {
        ChildCursor cursor( classType );
        forEachChild( classType, cursor.cur, [ & ]( TSNode child )
        {
            if( kindIs( ts_node_type( child ), "simple_identifier" ) )
            {
                last = child;
            }
            return true;
        } );
    }
    return last;
}

// SystemVerilog: a definition's scope. An out-of-body method (`function void Base::m(); … endfunction`, a class_scope beside
// the name) belongs to its class; every other definition to the innermost enclosing class, package, module, interface,
// program, interface class or checker (`my_pkg::add1`, `Base::run`, a task inside a module). The owner's own name is walked
// through (a module's name node lies inside the module). "" at file level ($unit).
inline std::string svEnclosingScopeOf( TSNode nameNode, std::string_view src )
{
    const auto textOf = [ src ]( TSNode n ) -> std::string
    {
        const std::uint32_t a = ts_node_start_byte( n ), b = ts_node_end_byte( n );
        return ( a <= b && b <= src.size() ) ? std::string( src.substr( a, b - a ) ) : std::string{};
    };
    const TSNode body = parentOf( nameNode );
    if( const TSNode className = svOutOfBodyClassName( body ); !ts_node_is_null( className ) )
    {
        return textOf( className );
    }
    for( TSNode p = body; !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const TSNode nm = svScopeOwnerName( p );
        if( ts_node_is_null( nm ) || ts_node_eq( nm, nameNode ) )
        {
            continue;   // owns no scope, or IS the definition being scoped
        }
        return textOf( nm );
    }
    return {};
}

// SystemVerilog: the header kinds a module, interface or program carries its name and ports in.
inline constexpr std::array<std::string_view, 6> kSvHeaderKinds = { "module_ansi_header", "module_nonansi_header", "interface_ansi_header",
                                                                    "interface_nonansi_header", "program_ansi_header", "program_nonansi_header" };

// SystemVerilog: where a definition's body starts (LangFacts::itemsAfterHeader). The grammar names no `body:` field and has no
// braces: a module, interface or program's items follow its ANSI / non-ANSI header; a class, interface class or package's items,
// and a function or task's declarations and statements, follow the `;` that ends its head, which for a function or task sits in
// its *_body_declaration child. The body starts at the next child, the closing keyword (`endmodule`, `endfunction`) when there are
// no items. Null when neither marker is found (the `module m(.*);` form): the definition then stays bodyless. Walks the children
// up to the marker only, so a module of ten thousand items costs a header's worth of steps.
inline TSNode svBodyStart( TSNode defNode )
{
    TSNode owner = defNode;
    if( kindIs( ts_node_type( defNode ), "function_declaration" ) || kindIs( ts_node_type( defNode ), "task_declaration" ) )
    {
        owner = firstChildOfKind( defNode, /*namedOnly=*/true, { "function_body_declaration", "task_body_declaration" } );
    }
    if( ts_node_is_null( owner ) )
    {
        return TSNode{};
    }
    TSNode      body {};
    bool        marked = false;
    ChildCursor cursor( owner );
    forEachChild( owner, cursor.cur, [ & ]( TSNode child )
    {
        if( marked )
        {
            body = child;
            return false;
        }
        const char* t = ts_node_type( child );
        marked = kindIs( t, ";" ) || isOneOf( t, kSvHeaderKinds );
        return true;
    } );
    return body;
}

// The owner a Swift ancestor names for a type declared inside it, or nullopt when the ancestor is no owner: a struct / class / enum /
// actor / protocol its own name; an extension the last segment of its extended type as written (`extension Foundation.
// PredicateExpressions` → "PredicateExpressions"); a function, init, deinit or subscript its name (a function-local type); a closure
// "{closure}", which no written path segment can spell (`let make = { struct Local {} }`: a closure-local type is never top level,
// #1164 review).
inline constexpr std::string_view kSwiftClosureOwner = "{closure}";
inline std::optional<std::string> swiftOwnerNameOf( TSNode p, std::string_view src )
{
    const char* t = ts_node_type( p );
    if( kindIs( t, "class_declaration" ) || kindIs( t, "protocol_declaration" ) )
    {
        const TSNode name = fieldChild( p, NodeField::Name );
        if( ts_node_is_null( name ) )
        {
            return std::nullopt;
        }
        if( !kindIs( ts_node_type( name ), "user_type" ) )
        {
            return std::string( nodeTextOf( name, src ) );
        }
        return finalSegment( swiftWrittenTypePath( name, src ) );   // an extension
    }
    if( kindIs( t, "function_declaration" ) )
    {
        return std::string( nodeTextOf( fieldChild( p, NodeField::Name ), src ) );
    }
    if( kindIs( t, "init_declaration" ) || kindIs( t, "deinit_declaration" ) || kindIs( t, "subscript_declaration" ) )
    {
        const std::string_view kind( t );
        return std::string( kind.substr( 0, kind.find( '_' ) ) );   // the keyword the definition is named by (tags.scm)
    }
    if( kindIs( t, "lambda_literal" ) )
    {
        return std::string( kSwiftClosureOwner );
    }
    return std::nullopt;
}

// Swift parse recovery (an interface file's bodyless members): an ERROR node can swallow `struct S {` or `extension A.B {` whole,
// leaving a type declared inside it with no owner node above. The layout still says it: the owner is the header on the nearest
// line above that is indented less than the line that names the type (`extension Foundation.PredicateExpressions {` above an
// indented `public struct Range`). Read only under an ERROR; nullopt when that line is no type header, and for a name on an
// unindented line (top level; swiftTypeOwnerOf also reads such a name as top level inside a declaration that holds an error,
// where the layout closed that declaration above it: swiftLayoutClosesBefore).
inline constexpr std::array<std::string_view, 6> kSwiftOwnerKeywords = { "struct", "class", "enum", "actor", "extension", "protocol" };

// the words `class` modifies when it is no header (`class func f() {`, `class var v: T {`)
inline constexpr std::array<std::string_view, 9> kSwiftClassMemberWords = { "func", "var", "let", "subscript", "init", "deinit", "typealias", "override", "final" };

// the next word of a header line at or after `at`, skipping punctuation and an attribute's parenthesised arguments; a dotted path
// stays one word when `dotted`. {"", line.size()} past the last word.
struct HeaderWord
{
    std::string_view word;
    std::size_t      end = 0;
};
inline HeaderWord nextHeaderWord( std::string_view line, std::size_t at, bool dotted )
{
    while( at < line.size() && !rw::strkern::isAsciiAlpha( line[ at ] ) && line[ at ] != '_' )
    {
        at = line[ at ] == '(' ? std::min( line.find( ')', at ), line.size() ) : at + 1;
    }
    std::size_t end = at;
    while( end < line.size() && ( rw::strkern::isAsciiAlnum( line[ end ] ) || line[ end ] == '_' || ( dotted && line[ end ] == '.' ) ) )
    {
        ++end;
    }
    return { line.substr( at, end - at ), end };
}

// the name a header line declares (`@available(…) public extension Foundation.X<T> : P {` → "X"), "" when it is no header
inline std::string swiftHeaderNameOf( std::string_view line )
{
    const std::size_t last = line.find_last_not_of( " \t\r" );
    if( last == std::string_view::npos || line[ last ] != '{' )
    {
        return {};
    }
    for( HeaderWord w = nextHeaderWord( line, 0, false ); !w.word.empty(); w = nextHeaderWord( line, w.end, false ) )
    {
        if( isOneOf( w.word, kSwiftOwnerKeywords ) )
        {
            const std::string_view name = nextHeaderWord( line, w.end, true ).word;
            return name.empty() || isOneOf( name, kSwiftClassMemberWords ) ? std::string() : finalSegment( name );
        }
    }
    return {};
}

// the start of the line that holds byte `at`, and how far that line is indented before `at`
struct LineIndent
{
    std::size_t lineStart = 0;
    std::size_t indent    = 0;
};
inline LineIndent lineIndentAt( std::string_view src, std::size_t at )
{
    at                          = std::min( at, src.size() );
    const std::size_t lineStart = lineStartAt( src, at );   // decoratorrun.h
    return { lineStart, std::min( lintdetail::indentOf( src.substr( lineStart ) ), at - lineStart ) };
}

inline std::optional<std::string> swiftOwnerFromLayout( TSNode nameNode, std::string_view src )
{
    const auto [ lineStart, indent ] = lineIndentAt( src, ts_node_start_byte( nameNode ) );
    if( indent == 0 )
    {
        return std::nullopt;
    }
    for( std::size_t end = lineStart; end > 0; )
    {
        const LineIndent       above = lineIndentAt( src, end - 1 );   // the line whose newline sits at end - 1
        const std::string_view line  = src.substr( above.lineStart, end - 1 - above.lineStart );
        if( above.indent < line.size() && above.indent < indent )
        {
            std::string name = swiftHeaderNameOf( line.substr( above.indent ) );
            return name.empty() ? std::nullopt : std::optional<std::string>( std::move( name ) );
        }
        end = above.lineStart;
    }
    return std::nullopt;
}

// Did the layout close the declaration starting at byte `ownerStart` above the line holding byte `at`? A line between the two whose
// first character is `}`, at no deeper indent than the declaration's own first line (iface/Dims.swift: the `}` that closes
// `extension Dims` above the `struct Fixed` recovery nested in it). An unindented type with no such line (`public struct Outer {`
// over `public struct Inner {}`, an error later in Outer) sits where the parse put it.
inline bool swiftLayoutClosesBefore( std::string_view src, std::size_t ownerStart, std::size_t at )
{
    const LineIndent owner = lineIndentAt( src, ownerStart );
    for( std::size_t end = lineIndentAt( src, at ).lineStart; end > owner.lineStart; )
    {
        const LineIndent       above = lineIndentAt( src, end - 1 );   // the line whose newline sits at end - 1
        const std::string_view line  = src.substr( above.lineStart, end - 1 - above.lineStart );
        if( above.lineStart > owner.lineStart && above.indent <= owner.indent && above.indent < line.size() && line[ above.indent ] == '}' )
        {
            return true;
        }
        end = above.lineStart;
    }
    return false;
}

inline constexpr std::array<std::string_view, 4> kSwiftTypeDeclKinds = { "class_declaration", "protocol_declaration", "typealias_declaration",
                                                                        "associatedtype_declaration" };

// The member definitions an `extension T { … }` body can hold (queries/swift/tags.scm captures each).
inline constexpr std::array<std::string_view, 5> kSwiftMemberDeclKinds = { "function_declaration", "property_declaration", "init_declaration",
                                                                          "deinit_declaration", "subscript_declaration" };

// The type the sugared extended type of `extension [T]` / `extension [K: V]` / `extension T?` names; "" for any other name node.
inline std::string_view swiftSugarTypeOf( TSNode name ) noexcept
{
    const char* t = ts_node_type( name );
    return kindIs( t, "array_type" ) ? "Array" : kindIs( t, "dictionary_type" ) ? "Dictionary" : kindIs( t, "optional_type" ) ? "Optional" : "";
}

// Swift (lang-apple audit S1): the type an EXTENSION member belongs to, read off its nearest owner: the last segment of the
// extended type as written (`extension A.B where …: P` → "B", the immediate-segment contract of swiftTypeOwnerOf), or the
// sugar's type (`extension [Int]` → "Array"). The type need not be in the tree (`extension Array`): the scope names it, and nothing
// defines it. "" when the nearest owner is a type BODY (that member's owner is its container, as before), a function or closure
// (a local), none (top level), or an ERROR node, and for an unindented member the layout closed the extension above
// (swiftLayoutClosesBefore, the rule swiftTypeOwnerOf applies to a recovered type). A property is no owner of its own, but a
// definition inside one (a `func` in a computed getter, a setter or an observer body) is a local of that body, never a member.
inline std::string swiftExtensionMemberOwnerOf( TSNode def, TSNode nameNode, std::string_view src )
{
    for( TSNode p = parentOf( def ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        if( ts_node_is_error( p ) || kindIs( ts_node_type( p ), "property_declaration" ) )
        {
            return {};
        }
        const bool typeDecl = kindIs( ts_node_type( p ), "class_declaration" );
        if( !typeDecl && !swiftOwnerNameOf( p, src ) )
        {
            continue;   // a body, a statement, an `#if` block: no owner of its own
        }
        const TSNode name = typeDecl ? fieldChild( p, NodeField::Name ) : TSNode{};
        if( ts_node_is_null( name ) || kindIs( ts_node_type( name ), "type_identifier" ) )
        {
            return {};   // a type body, a function, init, subscript or closure: not an extension
        }
        const std::size_t at = ts_node_start_byte( nameNode );
        if( ts_node_has_error( p ) && lineIndentAt( src, at ).indent == 0 && swiftLayoutClosesBefore( src, ts_node_start_byte( p ), at ) )
        {
            return {};
        }
        const std::string_view sugar = swiftSugarTypeOf( name );
        return !sugar.empty() ? std::string( sugar )
             : kindIs( ts_node_type( name ), "user_type" ) ? finalSegment( swiftWrittenTypePath( name, src ) ) : std::string();
    }
    return {};
}

// Swift (DefScopeWalker::SwiftTypes, #1153 review): a nested TYPE's immediate owner (swiftOwnerNameOf of the nearest owner above it,
// or, under an ERROR node the parse recovered, the header the layout shows: swiftOwnerFromLayout),
// the IMMEDIATE-segment contract every scope walker keeps (`struct A { struct B { struct C {} } }` → C's "B"). graph.h
// siblingPathAdmits reads it to match an `extension A.B: P` against the type it names. A function-local type scopes to its
// function and a closure-local one to "{closure}", so neither reads as top-level. "" for a top-level type. A member of an
// extension scopes to the extended type (swiftExtensionMemberOwnerOf); a member of a type body keeps no scope, as before.
inline std::string swiftTypeOwnerOf( TSNode nameNode, std::string_view src )
{
    const TSNode def = parentOf( nameNode );
    if( !ts_node_is_null( def ) && isOneOf( ts_node_type( def ), kSwiftMemberDeclKinds ) )
    {
        return swiftExtensionMemberOwnerOf( def, nameNode, src );
    }
    if( ts_node_is_null( def ) || !isOneOf( ts_node_type( def ), kSwiftTypeDeclKinds ) )
    {
        return {};
    }
    for( TSNode p = parentOf( def ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const bool                 error = ts_node_is_error( p );
        std::optional<std::string> owner = error ? swiftOwnerFromLayout( nameNode, src ) : swiftOwnerNameOf( p, src );
        if( owner )
        {   // recovery can also nest an unindented (top-level) type in the open declaration before it: the layout wins there too, but
            // only where the layout closed that declaration above the type (swiftLayoutClosesBefore, #1164 review)
            const std::size_t at = ts_node_start_byte( nameNode );
            const bool displaced = !error && ts_node_has_error( p ) && lineIndentAt( src, at ).indent == 0 && swiftLayoutClosesBefore( src, ts_node_start_byte( p ), at );
            return displaced ? std::string() : std::move( *owner );
        }
    }
    return {};
}

// The scope the language's walker gives the definition named by `nameNode`; "" for a language with no row.
inline std::string defScopeOf( Lang lang, TSNode nameNode, std::string_view src )
{
    switch( langFacts( lang ).defScopeWalker )
    {
    case DefScopeWalker::Shared: return enclosingScopeOf( nameNode, src );
    case DefScopeWalker::Rust:   return rustEnclosingScopeOf( nameNode, src, /*includeModules=*/true );
    case DefScopeWalker::Kotlin: return kotlinEnclosingScopeOf( nameNode, src );
    case DefScopeWalker::Proto:  return protoEnclosingScopeOf( nameNode, src );
    case DefScopeWalker::Zig:    return zigEnclosingScopeOf( nameNode, src );
    case DefScopeWalker::SystemVerilog: return svEnclosingScopeOf( nameNode, src );
    case DefScopeWalker::SwiftTypes: return swiftTypeOwnerOf( nameNode, src );
    case DefScopeWalker::None:   break;
    }
    return {};
}

// Ruby: the enclosing `class` / `module` of a definition — the Ruby arm of the P2-D Rule-1 scope that
// enclosingScopeOf gives C++ and Python. Kept separate rather than folded into enclosingScopeOf because
// tree-sitter-ruby's kinds are bare words (`class`, `module`) that several other grammars also spell — JS
// has a named `class` expression — and enclosingScopeOf is shared; a Ruby-only walker cannot collide.
// Three shapes the shared walker would get wrong (every one pinned by test/rubyscopecheck.sh):
//   * `class << self … end` is a `singleton_class` with NO name field — it is walked THROUGH, so a def
//     inside it scopes to the class that owns the singleton (the reading `def self.m` already gets);
//   * the definition's OWN node is skipped — `class Widget` inside `module Outer` scopes to "Outer", not
//     to itself (enclosingScopeOf's Python arm does report a class as its own scope; that quirk is not
//     copied here — a scope is what ENCLOSES a def);
//   * `class Foo::Bar` names itself with a scope_resolution — the IMMEDIATE scope is its final segment
//     ("Bar"), the same contract C++'s qualifierOf keeps for `A::B::m`.
// Returns "" at file level, so a top-level `def` keeps no scope and no id= (the file is not a scope).
inline std::string rubyEnclosingScopeOf( TSNode nameNode, std::string_view src )
{
    for( TSNode p = parentOf( nameNode ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const char* t = ts_node_type( p );
        if( !kindIs( t, "class" ) && !kindIs( t, "module" ) )
        {
            continue;
        }
        TSNode nm = fieldChild( p, NodeField::Name );
        if( ts_node_is_null( nm ) )
        {
            return {};   // anonymous → no usable scope (the grammar always names these; guard, don't assert)
        }
        if( ts_node_eq( nm, nameNode ) )
        {
            continue;    // this IS the definition being scoped — its scope is what encloses it
        }
        if( kindIs( ts_node_type( nm ), "scope_resolution" ) )
        {
            const TSNode last = fieldChild( nm, NodeField::Name );
            if( !ts_node_is_null( last ) )
            {
                nm = last;
            }
        }
        const std::uint32_t a = ts_node_start_byte( nm ), b = ts_node_end_byte( nm );
        return ( a <= b && b <= src.size() ) ? std::string( src.substr( a, b - a ) ) : std::string{};
    }
    return {};
}

// Ruby: is this captured call name the METHOD of a (call) that is the `left:` field of an (assignment)?
// `obj.name = v` parses to (assignment left: (call receiver: … method: (identifier))) — the SAME (call)
// shape as the read `obj.name`, so queries/ruby/tags.scm's call rule captures both and only the parent
// tells them apart. True ⇒ the site calls the setter `name=`. Deliberately plain `assignment` only: an
// `operator_assignment` (`obj.count += 1`, `obj.count ||= 1`) reads AND writes, and one capture carries one
// name — it keeps the getter edge, a floor test/rubysettercheck.sh pins. A `left_assignment_list`
// (`a.x, b.y = 1, 2`) wraps its targets one level deeper and is not read here either (same gate, same
// reason). The receiver's DEPTH is irrelevant on purpose — `obj.inner.name = v` is still an (assignment)
// whose `left:` is the outer (call), so it renames too; and the explicit call spelling `obj.name=(v)` is
// the same (assignment) node to this grammar, so it needs no separate arm. Both are gated.
inline bool rubyCallIsAssignmentTarget( TSNode nameNode ) noexcept
{
    const TSNode call = parentOf( nameNode );
    if( ts_node_is_null( call ) || !kindIs( ts_node_type( call ), "call" ) )
    {
        return false;
    }
    const TSNode assign = parentOf( call );
    if( ts_node_is_null( assign ) || !kindIs( ts_node_type( assign ), "assignment" ) )
    {
        return false;
    }
    const TSNode left = fieldChild( assign, NodeField::Left );
    return !ts_node_is_null( left ) && ts_node_eq( left, call );
}

// Parser version 121 (test/rubyattrscheck.sh): Ruby's class-level attribute DSL DEFINES symbols. The getter's
// nameByte rides the symbol's first TEXT byte (after the ':'), the setter's the token's first byte (the ':'):
// both stay inside [startByte, endByte) — the extentsuspect R1 head rule — and the two defs of one token can
// never collide with each other or with another token's pair (tokens never overlap and every simple_symbol is
// ≥ 2 bytes), so both survive dedupRawDefs' (fileId, nameByte) identity. Placed here rather than in
// captureIncludes because it mints DEFS: called from captureTagsFacts it lands inside the same per-file defs
// window the tags pass writes, so warm lex and the cache round-trip treat it exactly like any other captured
// def. The walk is the same iterative pre-order captureIncludes uses — explicit stack, no recursion, source
// order preserved (byte-identity determinism).
//
// Per-call emitter: one Var def per simple_symbol argument (the name minus the leading ':'), plus the `<x>=`
// setter where the family spells writers — attr_writer/accessor/attribute; attr_reader (getter only) and the
// plural `attributes` (third-party DSLs measured readers-only: AMS, jsonapi-serializer, dry-struct) spell no
// setter. Keyword args (`default:`, a type) and non-symbol args are data, not defs: the singular
// `attribute` stops at its first argument (a comment before it is skipped, it is no argument). defs come ONLY from the call's own argument_list — a do-block
// body is not one of the call's fields, so a block body can never leak defs.
inline void captureRubyAttrDefsCall( TSNode n, std::uint32_t fileId, std::string_view src,
                                     std::string_view fam, std::vector<RawDef>& defs )
{
    const TSNode args = fieldChild( n, NodeField::Arguments );
    if( ts_node_is_null( args ) )
    {
        return;
    }
    const bool reader        = fam != "attr_writer";
    const bool writer        = fam != "attr_reader" && fam != "attributes";   // plural `attributes` is readers-only (measured: AMS / jsonapi-serializer / dry-struct define no setters)
    const bool firstNameOnly = fam == "attribute";   // trailing type/metadata args are data, not defs
    ChildCursor ac( args );
    forEachNamedChild( args, ac.cur, [ & ]( TSNode a )
    {
        if( ts_node_is_extra( a ) )
        {
            return true;   // a comment is a named child too (`attribute( # note` then `:name )`); it is no argument
        }
        if( !kindIs( ts_node_type( a ), "simple_symbol" ) )
        {
            return !firstNameOnly;   // a non-symbol argument: the singular stops at its first arg whatever it is
        }
        std::string_view txt = nodeTextOf( a, src );
        if( !txt.empty() && txt.front() == ':' )
        {
            txt.remove_prefix( 1 );
        }
        if( txt.empty() )
        {
            return !firstNameOnly;   // defensive: an empty symbol text is no name; same first-arg stop as any non-symbol
        }
        const std::uint32_t s = ts_node_start_byte( a );
        RawDef d;
        d.fileId = fileId; d.line = ts_node_start_point( a ).row + 1; d.startByte = s; d.endByte = ts_node_end_byte( a );
        d.loc = 1; d.kind = SymKind::Var; d.lang = Lang::Ruby; d.scope = rubyEnclosingScopeOf( a, src );
        if( reader )
        {
            d.nameByte = s + 1; d.name = txt; defs.push_back( d );
        }
        if( writer )
        {
            d.nameByte = s; d.name = std::string( txt ) + '='; defs.push_back( std::move( d ) );
        }
        return !firstNameOnly;   // `attribute :x, :decimal, …`: stop at the first named child (unknown spellings there define nothing)
    } );
}

// ONE pre-order walk of the whole tree dispatching BOTH Ruby def-side lanes — the class-level
// attribute DSL and the rendered-schema column capture — from the same explicit stack (the duplication
// the maintainer's quality-delta flagged: two byte-identical walkers). The per-file signals (contains
// "attr" / contains "create_table") decide which dispatch fires before the walk starts, exactly like
// each lane's former early-out. Everything else in each lane is unchanged.
// The schema lane's helpers live in ingest_ruby.h (included later in this TU); this walker keeps the attr lane
// and reaches the schema minting through the declaration below.
inline void rubySchemaTableCall( TSNode n, std::uint32_t fileId, std::string_view src, std::vector<RawDef>& defs );
inline void captureRubyDefs( TSNode root, std::uint32_t fileId, std::string_view src, std::vector<RawDef>& defs )
{
    const bool wantAttr   = src.find( "attr" ) != std::string_view::npos;          // every family name contains "attr"
    const bool wantSchema = src.find( "create_table" ) != std::string_view::npos;  // the schema gate name must appear
    if( !wantAttr && !wantSchema )
    {
        return;
    }
    ChildCursor         cursor( root );
    std::vector<TSNode> kids;
    kids.reserve( 64 );
    std::vector<TSNode> stack;
    stack.reserve( 64 );
    collectChildren( root, cursor.cur, kids );   // root's width is file-controlled — never index it (O(C²))
    for( std::size_t i = kids.size(); i > 0; --i )
    {
        stack.push_back( kids[i - 1] );
    }
    while( !stack.empty() )
    {
        const TSNode n = stack.back();
        stack.pop_back();
        if( kindIs( ts_node_type( n ), "call" ) )
        {
            if( wantAttr )
            {
                const std::string_view fam = rubyNamedDirective( n, src, kRubyAttrFamilyNames );
                if( !fam.empty() && rubyAttrAtClassBodyLevel( n, src ) )
                {
                    captureRubyAttrDefsCall( n, fileId, src, fam, defs );
                }
            }
            if( wantSchema && fieldIdentifierText( n, NodeField::Method, src ) == "create_table" )
            {
                rubySchemaTableCall( n, fileId, src, defs );
            }
        }
        collectChildren( n, cursor.cur, kids );
        for( std::size_t i = kids.size(); i > 0; --i )
        {
            stack.push_back( kids[i - 1] );
        }
    }
}


// F5: a Swift LOCAL binding — `let a = f()` / `var b = ...` inside a function/closure body — parses to the
// same `property_declaration` node as a real stored/computed MEMBER property, so the @definition.var pattern
// captures it as a spurious top-level `var` symbol AND (being the nearest enclosing symbol above the body's
// call sites) STEALS the enclosing function's call edges. The discriminant: a `statements` node is the body of
// an executable block (function_body / lambda_literal / if/for/while/… ) and NEVER wraps a member property
// directly — a stored member is a child of class_body/enum_class_body/source_file, and a computed member's
// `statements` live inside its `computed_property` CHILD, below (not above) the property_declaration. So a
// `statements` ANCESTOR uniquely marks a local binding. Walk up from the property node; a `statements` before
// any type-body/file scope ⇒ local. Swift-only (gated by the caller); no other grammar reaches here.
// Which kind of scope owner an ancestor walk from `node` reaches FIRST: true for one of `inside`, false for one of `outside`
// (or neither, at the root). The one walk behind "is this declaration local to an executable body" for every grammar that
// asks it — Swift's local binding below and C++'s block-scope direct-initialized local (cppBlockScopeDirectInit).
inline bool nearestScopeOwnerIs( TSNode node, std::initializer_list<std::string_view> inside, std::initializer_list<std::string_view> outside ) noexcept
{
    for( TSNode p = parentOf( node ); !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const std::string_view kind( ts_node_type( p ) );
        if( std::find( inside.begin(), inside.end(), kind ) != inside.end() )
        {
            return true;
        }
        if( std::find( outside.begin(), outside.end(), kind ) != outside.end() )
        {
            return false;
        }
    }
    return false;
}

inline bool isSwiftLocalBinding( TSNode declNode ) noexcept
{
    // inside an executable block → local binding; a member property's wrappers reached first → NOT a local
    return nearestScopeOwnerIs( declNode, { "statements" }, { "class_body", "enum_class_body", "protocol_body", "source_file" } );
}

// ── L8: IN-FILE TEST SCOPE ───────────────────────────────────────────────────────────────────────────
// filter.h::isTestPath answers "is this a test?" from the PATH alone. Four mainstream conventions put
// test code INSIDE a production source file, where no path signal exists:
//
//   Rust    `#[cfg(test)] mod tests { … }` / `#[test] fn …` inside src/*.rs — the language's OWN
//           documented convention, so essentially every crate is affected.
//   Python  `class TestFoo:` / a module-level `def test_bar():` beside production defs.
//   JS/TS   helpers declared inside a `describe(…)` / `it(…)` / `test(…)` block.
//   C#      a `[Fact]` / `[Test]` / `[TestMethod]` member beside a production class.
//
// Measured on astral-sh/ruff (5945 files) before this existed: the #1-ranked symbol of the entire map
// was `CursorTest::builder`, a `#[cfg(test)]` helper inside `crates/ty_ide/src/lib.rs`, and
// `--ignore-tests` dropped 15,811 path-classified symbols WITHOUT changing the top-5 — the top-5 were
// all in-file tests the path filter cannot see.
//
// The bit is SYNTACTIC and PRECISION-FIRST. A mis-marked production symbol vanishes from
// --ignore-tests output and is de-prioritized in retrieval, which is strictly worse than a missed
// test — so every rule below keys on a convention that is unambiguous in its own language, and
// nothing is inferred from a name that merely looks test-ish. The negative controls that pin this
// live in test/testscopecheck.sh: a non-test `mod utils`, a Python `class Testament`, a JS function
// named `describe_thing`, and an unattributed C# class next to an attributed method. What each rule
// deliberately does NOT cover is recorded at the rule itself — a documented gap, never a guess.
//
// Consumed by Symbol::testScope, which filter.h::isTestSymbol ORs with the path signal; it rides the
// per-file cache record, so kParserVer gates it like every other extraction fact.

// `a` equals `b` after every ASCII space/tab/CR/LF in `a` is removed. Attribute spellings vary
// (`cfg(test)` and `cfg( test )` are the same attribute), and the whitespace is the only variation a
// syntactic comparison must absorb — `b` is always a caller-supplied literal with none.
inline bool equalsIgnoringAsciiSpace( std::string_view a, std::string_view b ) noexcept
{
    std::size_t matched = 0;
    for( char c : a )
    {
        if( c == ' ' || c == '\t' || c == '\n' || c == '\r' )
        {
            continue;
        }
        if( matched >= b.size() || b[matched] != c )
        {
            return false;
        }
        ++matched;
    }
    return matched == b.size();
}

// One Rust attribute's inner text (the `cfg(test)` of `#[cfg(test)]`), judged as a test marker.
// MATCHES: `cfg(test)`, `test`, and any path attribute whose FINAL segment is `test` (`tokio::test`,
// `async_std::test`, `actix_rt::test` — every async runtime spells its harness that way).
// DELIBERATELY NOT MATCHED: the compound `cfg(all(test, …))` / `cfg(any(test, …))` forms. Deciding
// that such a module is test-only means reasoning about which arm a build selects, which depends on
// feature flags ripwire never sees — the same "never quietly guess" rule that keeps ppalt a
// disclosure instead of a branch choice.
inline bool rustAttrIsTestMarker( std::string_view attr ) noexcept
{
    if( equalsIgnoringAsciiSpace( attr, "cfg(test)" ) || equalsIgnoringAsciiSpace( attr, "test" ) )
    {
        return true;
    }
    const std::size_t sep = attr.rfind( "::" );
    return sep != std::string_view::npos && equalsIgnoringAsciiSpace( attr.substr( sep + 2 ), "test" );
}

// Does the contiguous attribute run PRECEDING `item` carry a test marker? Rust attributes are SIBLING
// `attribute_item` nodes in front of the item they decorate, not children of it (verified by --match
// probes on real parses, not assumed) — so the scan walks backwards and stops at the first sibling
// that is neither an attribute nor a comment, which is where this item's own attribute run began.
// The run is walked once by rustItemAttrRunAny; `marks( attribute_item )` says whether one attribute of it is the one asked for.
template< class Marks >
inline bool rustItemAttrRunAny( TSNode item, const Marks& marks )
{
    // the run is attributes and comments (a doc comment may sit between an attribute and its item); any other sibling ends it
    const auto inRun = []( const char* k ) { return kindIs( k, "attribute_item" ) || kindIs( k, "line_comment" ) || kindIs( k, "block_comment" ); };
    TSNode prev = ts_node_prev_sibling( item );
    while( !ts_node_is_null( prev ) && inRun( ts_node_type( prev ) ) )
    {
        const bool attr = kindIs( ts_node_type( prev ), "attribute_item" );
        if( attr && marks( prev ) )
        {
            return true;
        }
        prev = ts_node_prev_sibling( prev );
    }
    return false;
}
inline bool rustItemCarriesTestAttr( TSNode item, std::string_view src ) noexcept
{
    return rustItemAttrRunAny( item, [ & ]( TSNode attr )
    {
        // O(children): `#[ /*…*/ test ]` puts the comments in the attribute_item — 56x at 16 000
        // (test/childwalkscalecheck.sh, arm B23). The sibling climb this sits in is a different scan:
        // ts_node_prev_sibling restarts from the parent's first child too (the parent-chain family).
        // One level down (maxDepth 1): the attribute_item's own children, stopping at the first test marker (train 33: the
        // shared tschildren.h walk, not a second hand-written cursor loop — quality-delta paired it with vrStaticMember).
        return anyChildBelow( attr, 1, /*namedOnly=*/false, [ & ]( TSNode ch )
                              { return kindIs( ts_node_type( ch ), "attribute" ) && rustAttrIsTestMarker( nodeTextOf( ch, src ) ); } );
    } );
}
// lane L6 fix round 1 (B1 iii): a mock attribute in the run — mockall's `#[automock]` in any spelling (`#[mockall::automock]`,
// `#[cfg_attr(any(test, feature = "mock"), automock)]`), or any attribute naming a mock (case-insensitive) — writes an
// implementor of the trait (`MockT`) no source holds.
inline bool rustItemCarriesMockAttr( TSNode item, std::string_view src )
{
    return rustItemAttrRunAny( item, [ & ]( TSNode attr )
    {
        const std::string_view text = nodeTextOf( attr, src );
        for( std::size_t at = 0; at + 4 <= text.size(); ++at )
        {
            if( ( text[ at ] | 0x20 ) == 'm' && ( text[ at + 1 ] | 0x20 ) == 'o' && ( text[ at + 2 ] | 0x20 ) == 'c' && ( text[ at + 3 ] | 0x20 ) == 'k' )
            {
                return true;
            }
        }
        return false;
    } );
}

// Does a direct child of `n` of kind `groupKind` (C# `attribute_list`, Swift `modifiers`) hold an `attribute` that
// `matches`? Two cursors, never ts_node_child( n, i ): the attribute walk runs while the group walk is mid-iteration, and
// an indexed walk is O(C^2) on a comment flood (test/childwalkscalecheck.sh B24, B40).
template< std::size_t N, class Pred >
inline bool childGroupHasAttribute( TSNode n, const char ( &groupKind )[N], const Pred& matches )
{
    bool        found = false;
    ChildCursor groups( n );
    ChildCursor attrs( n );
    forEachChild( n, groups.cur, [ & ]( TSNode group )
    {
        if( kindIs( ts_node_type( group ), groupKind ) )
        {
            forEachChild( group, attrs.cur, [ & ]( TSNode attr )
            {
                found = kindIs( ts_node_type( attr ), "attribute" ) && matches( attr );
                return !found;
            } );
        }
        return !found;
    } );
    return found;
}

// #452: does this Swift type declaration carry the `@main` attribute — the language's program-entry
// convention (`@main struct Tool { static func main() { … } }`)? Node shape VERIFIED with --match probes
// on alex-pinkus/tree-sitter-swift, not assumed (the grammar's own names differ from what a guess would
// spell): the attribute is an `attribute` child of the `modifiers` child of `class_declaration`, and
// only a declaration with a `name:` field introduces a NEW type — an `extension` parses to the same
// class_declaration kind but has no `name:` field, so it is excluded here (Swift itself rejects
// `@main` on an extension; an illegal spelling must not claim an entry).
inline bool swiftDeclCarriesMainAttr( TSNode decl, std::string_view src ) noexcept
{
    if( ts_node_is_null( fieldChild( decl, NodeField::Name ) ) )   // the field-id table's ONE warm lookup (test/fieldidcheck.sh arm E), not a per-node by-name scan
    {
        return false;   // an extension (or otherwise not a new-type declaration): never the entry
    }
    // a cursor walk: the indexed one was O(C^2) on every Swift type without @main (childwalkscalecheck B40, CodeRabbit 6149224310)
    return childGroupHasAttribute( decl, "modifiers", [ & ]( TSNode attr ) { return nodeTextOf( attr, src ) == "@main"; } );
}

// Python `class Test<Something>` — the unittest/pytest convention. The character after `Test` MUST be
// uppercase or '_', which is exactly what stops `class Testament` (a real English word, and the
// gate's negative control) from matching. A class named exactly `Test` is also left alone: four
// characters are too short to be a convention and it is a plausible production type name.
inline bool pyTestClassName( std::string_view name ) noexcept
{
    if( name.size() < 5 || name.compare( 0, 4, "Test" ) != 0 )
    {
        return false;
    }
    const unsigned char after = static_cast<unsigned char>( name[4] );
    return ( after >= 'A' && after <= 'Z' ) || after == '_';
}

// A C# attribute's name, judged as a test marker: the three framework markers that are unambiguous
// across xUnit (`Fact`), NUnit (`Test`) and MSTest (`TestMethod`), matched on the FINAL segment so a
// fully-qualified `Xunit.FactAttribute`-style spelling still resolves. DELIBERATELY NOT MATCHED:
// `Theory`/`TestCase` (data-driven variants) and the class-level `[TestFixture]`/`[TestClass]` — each
// is a separate convention that deserves its own probe and its own gate arm rather than a guess here.
inline bool csharpAttrIsTestMarker( std::string_view name ) noexcept
{
    const std::size_t      dot = name.rfind( '.' );
    const std::string_view fin = ( dot == std::string_view::npos ) ? name : name.substr( dot + 1 );
    return fin == "Test" || fin == "Fact" || fin == "TestMethod";
}

// Does `n` carry a test-marking attribute? C# attribute lists are direct CHILDREN of the declaration
// they decorate (the mirror image of Rust's sibling placement — again verified by --match probe).
inline bool csharpNodeCarriesTestAttr( TSNode n, std::string_view src ) noexcept
{
    // O(children) at both levels — and this runs on every ANCESTOR of a def (anySelfOrAncestor), so the
    // declaration_list and the compilation_unit scan their whole child lists too: `public /*…*/ void M()`
    // measured 37x its control at 16 000 comments (test/childwalkscalecheck.sh, arm B24).
    return childGroupHasAttribute( n, "attribute_list", [ & ]( TSNode attr )
    {
        return csharpAttrIsTestMarker( nodeTextOf( fieldChild( attr, NodeField::Name ), src ) );
    } );
}

// Python's rule, written as its own pass because the two halves are ORDERED: a `def test_*` counts
// only at MODULE level (the pytest convention), so the enclosing-class question must be answered
// before the name question. Walking outward once and testing names as they appear would mark a method
// named `test_bar` inside a production class — precisely the over-trigger this shape forbids.
inline bool pythonInFileTestScope( TSNode defNode, std::string_view src ) noexcept
{
    bool enclosedByClass = false;
    for( TSNode n = defNode; !ts_node_is_null( n ); n = parentOf( n ) )
    {
        if( !kindIs( ts_node_type( n ), "class_definition" ) )
        {
            continue;
        }
        if( pyTestClassName( nodeTextOf( fieldChild( n, NodeField::Name ), src ) ) )
        {
            return true;    // a member of a Test* class, at any nesting depth
        }
        enclosedByClass = true;
    }
    if( enclosedByClass || !kindIs( ts_node_type( defNode ), "function_definition" ) )
    {
        return false;
    }
    return nodeTextOf( fieldChild( defNode, NodeField::Name ), src ).rfind( "test_", 0 ) == 0;
}

// Is `pred` true of `node` itself or of any of its ancestors? Three of the four in-file test rules ask
// exactly that and differ ONLY in the predicate, so the walk lives here once. Written after
// --quality-delta flagged the first hand-rolled copy as a 101-token clone of yamlKeyCaptureDropped's
// unrelated ancestor scan — the detector was right that the loop is one body, and three more copies of
// it would have been three more.
template<class NodePred>
inline bool anySelfOrAncestor( TSNode node, NodePred pred ) noexcept
{
    for( TSNode n = node; !ts_node_is_null( n ); n = parentOf( n ) )
    {
        if( pred( n ) )
        {
            return true;
        }
    }
    return false;
}

// The `recovered` extraction bit (RawDef::recovered; extentsuspect.h rule `error`). Two shapes, both measured on the
// scope-leak fixture family (test/extentfix): a CLASS whose own body holds an error while an ERROR node encloses it —
// the struct whose body swallowed the definitions after it — and a C++ `method` with NO scope inside an ERROR node — a
// member of a class the recovery dissolved (a field_identifier declarator only exists inside a class body). A clean
// class inside a recovered file is NOT marked: its body parsed, so its members' scope is the one the source gave them.
// The ancestor walk (anySelfOrAncestor, above) runs only for those rare candidates, in a file whose root has an error.
inline std::uint8_t parseRecoveredBits( TSNode defNode, SymKind kind, Lang lang, bool isScopeless )
{
    const bool isContainerShape = extent::inSet( extent::kExtentClassKinds, kind ) && ts_node_has_error( defNode );
    const bool isOrphanShape    = lang == Lang::Cpp && kind == SymKind::Method && isScopeless;
    if( !isContainerShape && !isOrphanShape )
    {
        return 0;
    }
    const bool hasErrorAncestor = anySelfOrAncestor( parentOf( defNode ), []( TSNode n ) noexcept { return ts_node_is_error( n ); } );
    if( !hasErrorAncestor )
    {
        return 0;
    }
    return isContainerShape ? extent::kRecoveredContainer : extent::kRecoveredOrphan;
}

// Rust: the def itself, or any enclosing `mod`/`fn`, carries a test attribute.
inline bool rustInFileTestScope( TSNode defNode, std::string_view src ) noexcept
{
    return anySelfOrAncestor( defNode, [ & ]( TSNode n ) noexcept
                                       {
                                           const char* t = ts_node_type( n );
                                           return    ( kindIs( t, "mod_item" ) || kindIs( t, "function_item" ) )
                                                  && rustItemCarriesTestAttr( n, src );
                                       } );
}

// JS/TS: the harness block is a CALL whose callee is one of three bare identifiers, and the def is
// declared somewhere inside its arguments. The member forms (`it.only`, `test.each`, `describe.skip`)
// are a DOCUMENTED GAP, not an oversight — they need their own probe and gate arm, and the bare forms
// are what the measured corpora spell.
inline bool jsInFileTestScope( TSNode defNode, std::string_view src ) noexcept
{
    return anySelfOrAncestor( defNode, [ & ]( TSNode n ) noexcept
                                       {
                                           if( !kindIs( ts_node_type( n ), "call_expression" ) )
                                           {
                                               return false;
                                           }
                                           const std::string_view callee = nodeTextOf( fieldChild( n, NodeField::Function ), src );
                                           return callee == "describe" || callee == "it" || callee == "test";
                                       } );
}

// C#: the def itself, or an enclosing declaration, carries a test-marking attribute list.
inline bool csharpInFileTestScope( TSNode defNode, std::string_view src ) noexcept
{
    return anySelfOrAncestor( defNode, [ & ]( TSNode n ) noexcept { return csharpNodeCarriesTestAttr( n, src ); } );
}

// The one entry point: is this def (or an enclosing scope of it) test code by an IN-FILE convention?
// A language with no modeled convention returns false and keeps path-only classification — a zero
// here means "no in-file convention found", never "this is production" (filter.h::isTestSymbol ORs
// the path signal back in). One flat dispatch, one walk per language: the rules have genuinely
// different SHAPES (Rust reads preceding siblings, Python must answer the enclosing-class question
// before the name question, JS/TS reads a callee, C# reads child attribute lists, Zig tests are
// `test_declaration` nodes), so folding them into a single loop bought a nested language test on
// every ancestor and nothing else.
inline bool inFileTestScope( TSNode defNode, std::string_view src, Lang lang ) noexcept
{
    if( ts_node_is_null( defNode ) )
    {
        return false;
    }
    switch( lang )
    {
        case Lang::Rust:       return rustInFileTestScope( defNode, src );
        case Lang::Python:     return pythonInFileTestScope( defNode, src );
        case Lang::TypeScript:
        case Lang::JavaScript: return jsInFileTestScope( defNode, src );
        case Lang::CSharp:     return csharpInFileTestScope( defNode, src );
        case Lang::Zig:        return anySelfOrAncestor( defNode, []( TSNode n ) noexcept { return kindIs( ts_node_type( n ), "test_declaration" ); } );
        default:               return false;
    }
}

// ---- a FUNCTION-LOCAL definition: a name bound inside another function's body ----------------------------------
// `const start = () => {…}` inside `createTracker = () => {…}`, a `def helper()` inside a `def`, a `local function`
// inside a Lua function, a `const run = …` inside an `it( "…", () => {…} )` callback: the NAME is a binding of the
// enclosing function's scope, so a call can reach it BY NAME only from inside that function — never through an
// import, never from another function in the file. Outside it the def is reachable only as a VALUE the function hands
// out (`return { start }` → `tracker.start()`). graph.h's resolve loop reads the span recorded here (RawDef::fnScope*,
// model.h IngestResult::fnLocalScopes) to rank such a def BELOW every candidate a call can reach by name; see
// graph.h reachableByName.
//
// Language-neutral by construction: the enclosing function is the first ancestor that isFunctionBoundaryKind (the ev
// arena's own probe-verified list: a named function, a method, an arrow/lambda/closure/func literal, in every grammar),
// and the walk stops — NOT local — at the first ancestor that is a MEMBER container (a class/impl/record body): a
// method of a class declared inside a function is reached through its instance by dispatch, from anywhere. A
// language joins by its grammar's spelling appearing in either list, never by a branch here. A nested name the grammar
// binds OUTSIDE the function (kEscapingNestedBindings, above) is never local.
// NOT every nested name is a binding of the enclosing function's scope. Where the grammar makes a nested named function
// bind OUTSIDE it, the def never enters fnLocal (a bare call from anywhere can name it, and letting it yield hands that
// call to an unrelated same-named def in the same directory — measured on PHP and Lua fixtures). One row per shape:
//   PHP   a nested `function f()` is declared GLOBALLY once the outer function runs;
//   Bash  a nested `f() { … }` likewise defines a global shell function when the outer one runs;
//   Lua   `function f()` / `function M.f()` / `f = function` / `M.f = function` without `local` bind a global or a field
//         of an outer table — only `local function f` (a `local` token child) and `local f = function` (the assignment
//         under a variable_declaration) are scope bindings;
//   JS    an assignment-bound def (`exports.f = function`, `obj.f = () => …`) writes a property of an outer object.
// Surveyed and NOT listed: Ruby's nested `def` also escapes (it defines a method on the class) but is a Method, which
// fnLocal never takes; Python's nested `def` is local unless a `global` statement says otherwise (not read — a floor);
// Rust/Kotlin/Swift/C#/Dart local functions and GCC nested C functions are lexically scoped; Go and Java have no nested
// named function; a JS/TS object-literal member (`{ run: () => … }`) and a Lua table field stay local — reached only
// through the returned value, the member-call case the yield rule already weighs.
struct EscapingNestedBinding
{
    Lang             lang;
    std::string_view roleKind;          // the captured def node's kind
    std::string_view localChildToken;   // a first child of this kind makes it a scope binding after all ("" = never)
    std::string_view localParentKind;   // a parent of this kind makes it a scope binding after all ("" = never)
};
inline constexpr std::array<EscapingNestedBinding, 5> kEscapingNestedBindings = { {
    { Lang::Php,        "function_definition",   {},      {} },
    { Lang::Bash,       "function_definition",   {},      {} },
    { Lang::Lua,        "function_declaration",  "local", {} },
    { Lang::Lua,        "assignment_statement",  {},      "variable_declaration" },
    { Lang::JavaScript, "assignment_expression", {},      {} },
} };
inline bool bindsOutsideItsFunction( TSNode roleNode, Lang lang ) noexcept
{
    const std::string_view kind( ts_node_type( roleNode ) );
    for( const EscapingNestedBinding& e : kEscapingNestedBindings )
    {
        if( e.lang != lang || kind != e.roleKind )
        {
            continue;
        }
        const bool localToken  = !e.localChildToken.empty() && ts_node_child_count( roleNode ) > 0
                                 && std::string_view( ts_node_type( ts_node_child( roleNode, 0 ) ) ) == e.localChildToken;
        const TSNode parent      = parentOf( roleNode );   // null above the root: no parent kind, never ts_node_type( null )
        const bool   localParent = !e.localParentKind.empty() && !ts_node_is_null( parent ) && std::string_view( ts_node_type( parent ) ) == e.localParentKind;
        return !localToken && !localParent;
    }
    return false;
}

inline constexpr std::array<std::string_view, 5> kMemberContainerKinds = {
    "class_body", "class_definition", "declaration_list", "field_declaration_list", "enum_body"
};
struct FnScope
{
    std::uint32_t start = 0;
    std::uint32_t end   = 0;   // 0: the def is not function-local (a real function span always ends past byte 0)
};
//
// ONE descent from the root, not an upward walk: tree-sitter nodes hold no parent pointer, so every ts_node_parent is
// itself a descent from the root, and walking k ancestors up costs k of them. The innermost function-or-container
// above the def is the LAST one met on the way down (measured: 600 nested `if` blocks each binding a closure, --metrics
// 19.7 s with the upward walk against 9.4 s before this table existed).
inline FnScope enclosingFunctionScope( TSNode root, TSNode defNode ) noexcept
{
    FnScope scope;
    for( TSNode n = root; !ts_node_is_null( n ) && !ts_node_is_null( defNode ) && !ts_node_eq( n, defNode ); n = ts_node_child_with_descendant( n, defNode ) )
    {
        const char* t = ts_node_type( n );
        if( isOneOf( t, kMemberContainerKinds ) )
        {
            scope = {};   // a member of a class/impl body below here, unless a function nests deeper still
        }
        else if( isFunctionBoundaryKind( t ) )
        {
            scope = { ts_node_start_byte( n ), ts_node_end_byte( n ) };
        }
    }
    return scope;
}

// ---- LB-E (r10 gitnexus harvest 2026-08-20): macro-defined test bodies ----------------------------------
// `TEST_CASE( "title" ) { … }` — doctest/Catch2's block-forming test macros — cannot be expanded by
// tree-sitter, so the source parses as TWO SIBLING nodes: an (expression_statement (call_expression …)
// (MISSING ";")) and a bare (compound_statement …). Neither is a definition, so pre-kParserVer-70 the
// body's calls attributed to NOTHING (measured on this repo: five pageRankDouble sites invisible to
// --callers) — and --test-gate/--affected/tested= all rest on exactly those test→subject edges.
// queries/cpp/tags.scm captures the SHAPE only (@definition.testmacroblock); the real gates live here.
//
// The known block-forming test macros — doctest/Catch2 STRING-TITLE forms only. The GoogleTest family
// (TEST/TEST_F/TEST_P — identifier arguments) parses as a plain function_definition and never reaches
// this shape; TEST_CASE_TEMPLATE/SCENARIO_TEMPLATE lose their block INTO the argument list to error
// recovery (no sibling compound_statement — the documented gap in queries/cpp/tags.scm); SUBCASE/
// SECTION/GIVEN/WHEN/THEN are deliberately absent because they nest INSIDE a captured test body, and
// splitting one test's calls across subcase symbols would be a worse answer than one spanning symbol.
inline constexpr std::array<std::string_view, 5> kTestBlockMacroNames = { "TEST_CASE", "TEST_CASE_FIXTURE", "TEST_CASE_METHOD", "SCENARIO", "TEST_SUITE" };

// The capture-time gate + parts for a @definition.testmacroblock candidate. PRECISION OVER RECALL: ok
// only when ALL of — the callee identifier is a known test macro (an unknown `WIDGET_DEF( "x" ) { … }`
// could be anything, and minting a phantom test symbol is worse than staying blind); the statement
// carries the error-recovery MISSING ";" (a real `logCall( "x" );` before an unrelated block inside a
// function body is the same query shape with a REAL semicolon, and must not trigger); the next named
// sibling is the compound_statement body; and a non-empty title string literal sits in the argument
// list (FIRST string wins: TEST_CASE_FIXTURE/TEST_CASE_METHOD put a fixture identifier before the
// title, Catch2's "[tags]" literal comes after it).
struct TestMacroBlockParts
{
    bool   ok = false;
    TSNode body {};    // the sibling compound_statement — adopted as the def's body
    TSNode title {};   // the title string_literal node — its content becomes the symbol's name
};

inline TestMacroBlockParts testMacroBlockPartsOf( TSNode exprStmtNode, std::string_view src ) noexcept
{
    if( ts_node_is_null( exprStmtNode ) || !kindIs( ts_node_type( exprStmtNode ), "expression_statement" ) )
    {
        return {};
    }

    // the MISSING ";" — the one structural mark separating a macro-with-block from a real statement.
    // O(children): the recovered expression_statement owns every comment between `)` and the block —
    // 16 000 of them measured 29x the identical flood after the block (childwalkscalecheck B26)
    bool        hasMissingSemicolon = false;
    ChildCursor cursor( exprStmtNode );
    forEachChild( exprStmtNode, cursor.cur, [ & ]( TSNode c ) { hasMissingSemicolon = ts_node_is_missing( c ); return !hasMissingSemicolon; } );
    if( !hasMissingSemicolon )
    {
        return {};
    }

    const TSNode body = ts_node_next_named_sibling( exprStmtNode );
    if( ts_node_is_null( body ) || !kindIs( ts_node_type( body ), "compound_statement" ) )
    {
        return {};
    }

    // the callee must be a KNOWN test macro
    const TSNode call = ts_node_named_child( exprStmtNode, 0 );
    if( ts_node_is_null( call ) || !kindIs( ts_node_type( call ), "call_expression" ) )
    {
        return {};
    }
    const std::string_view callee = nodeTextOf( fieldChild( call, NodeField::Function ), src );
    bool isKnownMacro = false;
    for( const std::string_view macroName : kTestBlockMacroNames )
    {
        if( callee == macroName )
        {
            isKnownMacro = true;
            break;
        }
    }
    if( !isKnownMacro )
    {
        return {};
    }

    // the FIRST string literal among the arguments is the title — O(children): `TEST_CASE( /*…*/ "t" )`
    // measured 28x at 16 000 (childwalkscalecheck B25); the cursor above is free again, its walk is done
    const TSNode args  = fieldChild( call, NodeField::Arguments );
    TSNode       title = {};
    if( !ts_node_is_null( args ) )
    {
        forEachNamedChild( args, cursor.cur, [ & ]( TSNode arg )
        {
            if( kindIs( ts_node_type( arg ), "string_literal" ) && ts_node_end_byte( arg ) > ts_node_start_byte( arg ) + 2 )   // "" is not a name
            {
                title = arg;
                return false;
            }
            return true;
        } );
    }
    return ts_node_is_null( title ) ? TestMacroBlockParts {} : TestMacroBlockParts { true, body, title };
}

// the title text: the string_literal's content with the delimiting quotes stripped. Escape sequences
// stay as written — the title is a DISPLAY string, not an identifier (its consumer bypasses
// defNameFromCapture on purpose: finalSegment would split a dotted title like "rank.step determinism").
inline std::string_view testMacroTitleOf( TSNode titleNode, std::string_view src ) noexcept
{
    std::string_view raw = nodeTextOf( titleNode, src );
    if( raw.size() >= 2 && raw.front() == '"' && raw.back() == '"' )
    {
        raw.remove_prefix( 1 );
        raw.remove_suffix( 1 );
    }
    return raw;
}

// r3 q10 (bench/headtohead/r3-headroom-2026-08-03 REPORT.md §(v) item 1): SCREAMING_SNAKE — an
// ALL-CAPS identifier of ≥2 chars ([A-Z][A-Z0-9_]+), the cross-language naming convention for a
// module-level settings/config constant. The ≥2 floor drops single-letter names (a top-level `X = …`
// is a scratch binding, not a settings table). Pure ASCII on purpose: the convention IS ASCII.
inline bool isScreamingSnakeName( std::string_view name ) noexcept
{
    if( name.size() < 2 || name[0] < 'A' || name[0] > 'Z' )
    {
        return false;
    }
    for( const char c : name )
    {
        const bool ok = ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '_';
        if( !ok )
        {
            return false;
        }
    }
    return true;
}

// Was this @name bound through an init_declarator (the r3 q10 initialized-binding patterns), or through
// the UNINITIALIZED CUDA memory-space patterns (cudacheck §7b close-out)? The two pattern families share
// one capture name, and pattern_index would be brittle against .scm reordering — the name node's ancestry
// up to the captured declaration is the robust discriminator.
inline bool nameBoundByInitDeclarator( TSNode nameNode, TSNode declNode ) noexcept
{
    for( TSNode walk = parentOf( nameNode ); !ts_node_is_null( walk ) && !ts_node_eq( walk, declNode ); walk = parentOf( walk ) )
    {
        if( kindIs( ts_node_type( walk ), "init_declarator" ) )
        {
            return true;
        }
    }
    return false;
}

// The one direct-child token scanner behind the three qualifier tests below (CUDA memory-space,
// const evidence, static storage). Filters `node`'s DIRECT children to named `namedChildType` nodes
// — plus, when acceptAnonymousToken, anonymous token children (the CUDA `__device__` shape, which
// tree-sitter-cuda parses as an anonymous child; see cudaMemorySpaceQualifierOf's contract note) —
// and returns the first child whose source text is one of `tokens` ("" = none).
inline std::string_view childTokenAmong( TSNode node, std::string_view src, const char* namedChildType, bool acceptAnonymousToken, std::initializer_list<std::string_view> tokens ) noexcept
{
    // O(children): a declaration with no `static` scans its whole child list, comments included — `int /*…*/ m;`
    // measured 16x its control at 16 000 (test/childwalkscalecheck.sh, arm B27)
    std::string_view hit;
    ChildCursor      cursor( node );
    forEachChild( node, cursor.cur, [ & ]( TSNode child )
    {
        const bool isNamed = ts_node_is_named( child );
        if( ( isNamed && std::strcmp( ts_node_type( child ), namedChildType ) != 0 ) || ( !isNamed && !acceptAnonymousToken ) )
        {
            return true;
        }
        const std::uint32_t beginByte = ts_node_start_byte( child );
        const std::uint32_t endByte   = ts_node_end_byte( child );
        if( endByte > src.size() || beginByte >= endByte )
        {
            return true;
        }
        const std::string_view text = src.substr( beginByte, endByte - beginByte );
        for( const std::string_view token : tokens )
        {
            if( text == token )
            {
                hit = text;
                return false;
            }
        }
        return true;
    } );
    return hit;
}

// CUDA memory-space qualifier of a module-scope declaration ("" = none). The uninitialized-declaration
// patterns in queries/cpp/tags.scm are STRUCTURAL and unconstrained on purpose — that query also
// compiles against tree-sitter-cpp (.cpp/.h/.metal), which has no `__constant__` token, so naming it
// there would make ts_query_new reject the whole query; tags-pass predicates did not run before #355 (measured; see
// the cast-keyword note in tags.scm); and a `(type_qualifier)` child constraint cannot see `__device__`
// anyway — tree-sitter-cuda parses `__constant__`/`__managed__` as NAMED type_qualifier nodes but
// `__device__` as an ANONYMOUS token child of the declaration. The qualifier test therefore lives here,
// isCppCastKeyword's home, scanning ALL children and accepting the three spellings from exactly two node
// shapes: a named type_qualifier, or an anonymous token. The anonymous-only restriction on the second
// arm is a correctness guard, not pedantry: tree-sitter-cpp error-recovers `__device__ float x;` in a
// plain .cpp by parsing `__device__` as a NAMED type_identifier — text alone would false-positive there.
// This function is what makes the unconstrained patterns safe: every non-CUDA raw match returns "" and
// drops. Verified the strong way on the 2026-08-10 port round — the full maps of ripwire's own src/ and
// of four real C++/CUDA trees (xformers 6e10bd2, dgl f0b7cc9, MONAI 052dbb4, transformers 343c8cb86)
// are byte-identical to the pre-port binary's except for rows carrying a memory-space qualifier in a
// .cu/.cuh. (Measurement trap, recorded so it isn't re-tripped: baseline against a build of the tree you
// started from, never the PATH-installed ripwire, which can predate the r3 q10 patterns entirely.)
inline std::string_view cudaMemorySpaceQualifierOf( TSNode declNode, std::string_view src ) noexcept
{
    return childTokenAmong( declNode, src, "type_qualifier", /*acceptAnonymousToken=*/true, { "__constant__", "__device__", "__managed__" } );
}

// CUDA-CONST-DEFS: the body start that makes a module-scope CUDA memory-space VARIABLE a definition (0 = leave the def as it is).
// `__constant__ SimParams cudaParams;` owns its storage — CUDA has no tentative definition, and only `extern __constant__` (the
// -rdc shape) declares one defined elsewhere — but its span ends at its declarator, so the house test (model.h
// isDefinitionNotDeclaration: a span past its signature owns a body) read every one as a declaration and --defs printed
// decl_only="1". The terminating `;` becomes the body start: endByte > sigEndByte, and the signature (cleanSig stops at the `;`)
// is unchanged. A declaration with no memory-space qualifier or with `extern` is untouched, so non-CUDA C++ keeps its bytes.
inline std::uint32_t cudaModuleVariableBodyByte( TSNode declNode, std::string_view src ) noexcept
{
    const std::uint32_t endByte = ts_node_end_byte( declNode );
    const bool          defines = kindIs( ts_node_type( declNode ), "declaration" ) && endByte > 0 && endByte <= src.size() && src[ endByte - 1 ] == ';'
                         && !cudaMemorySpaceQualifierOf( declNode, src ).empty()
                         && childTokenAmong( declNode, src, "storage_class_specifier", /*acceptAnonymousToken=*/false, { "extern" } ).empty();
    return defines ? endByte - 1 : 0u;
}

// Does this C-family declaration (or field_declaration) carry const evidence — a `const` /
// `constexpr` / `constinit` type_qualifier as a DIRECT child? The keyword, not the name case, is
// what marks a deliberate module constant (the Rust const_item rationale, already applied to CUDA
// `__constant__` above), and it is what the 2026-08-12 census said agents actually hunt: 613 of
// 2 870 symbol-name lookups were constant-shaped, and this repo's own `constexpr std::uint32_t
// kParserVer` was invisible to its own `--for`/`--uses` because the r3 q10 gate is SCREAMING-only.
// Direct children only, on purpose: a declaration-level qualifier (`const char* k = …`, east-const
// `int const k = …`, `static const int k = …`) is the module-constant shape; a qualifier nested
// inside a pointer_declarator (`char* const k = …`, a const POINTER) stays outside this test and
// keeps the old SCREAMING-only behavior — a disclosed boundary, not a silent miss. `consteval` is
// function-only and cannot appear here; `volatile`/`restrict`/`_Atomic` are not const evidence.
inline bool declarationCarriesConstQualifier( TSNode declNode, std::string_view src ) noexcept
{
    return !childTokenAmong( declNode, src, "type_qualifier", /*acceptAnonymousToken=*/false, { "const", "constexpr", "constinit" } ).empty();
}

// The keep decision for the class-static-constant field_declaration captures (queries/cpp/tags.scm,
// module-constant round). The pattern is deliberately loose — it matches EVERY default-member-
// initializer, because tags-pass predicates did not run before #355 and static/constexpr child order is free — so
// this is where the real contract lives: keep iff the field carries BOTH a `static`
// storage_class_specifier AND a const/constexpr/constinit type_qualifier. That keeps
// `static constexpr int kMaxDepth = 3;` case-blind (one per-class constant, the census target) and
// drops the two per-instance shapes the fixture pins as negatives: a plain default-initialized
// member (`int retries = 3;` — no static, no const) and a const NON-static member (`const int x = 1;`
// — per-instance state that happens to be immutable, not a class constant).
inline bool fieldConstantCaptureKept( TSNode fieldDeclNode, std::string_view src ) noexcept
{
    const bool isStaticMember = !childTokenAmong( fieldDeclNode, src, "storage_class_specifier", /*acceptAnonymousToken=*/false, { "static" } ).empty();
    return isStaticMember && declarationCarriesConstQualifier( fieldDeclNode, src );
}

// The keep decision for the @definition.field captures (member-variable round, card A3; queries/cpp,
// queries/c, queries/python tags.scm). The patterns are LOOSE on purpose — tags-pass predicates did not run before #355
// — so the contract lives here, per language:
//   C/C++ : keep iff the field_declaration carries NO `static` storage_class_specifier. A class-static
//           CONSTANT keeps its own @definition.constant row (t="var", fieldConstantCaptureKept); a mutable
//           static member is not per-object state and is not extracted at all (disclosed in the member
//           legend). Bitfields, references, pointers and arrays all keep — the declarator shape is the
//           query's business, the storage class is this function's.
//   Python: the `self.x = …` form (@name's parent is an `attribute`) keeps iff the receiver is the bare
//           identifier `self` AND the assignment
//           sits inside a function_definition that sits inside a class_definition — `obj.x = …` in a free
//           function, `cls.x = …`, and a module-level `self.x` (no class) all drop. The per-(class, name)
//           first-wins dedup is ingest_sidecap.h's, after this gate.
// Pure syntactic, allocation-free; `noexcept` like its siblings.
inline bool fieldCaptureKept( Lang lang, TSNode nameNode, TSNode roleNode, std::string_view src ) noexcept
{
    if( lang == Lang::Cpp || lang == Lang::C )
    {
        return childTokenAmong( roleNode, src, "storage_class_specifier", /*acceptAnonymousToken=*/false, { "static" } ).empty();
    }
    if( lang != Lang::Python )
    {
        return false;   // no other grammar carries the capture — a query that grew one would need its own arm here
    }
    const TSNode parent = parentOf( nameNode );
    if( ts_node_is_null( parent ) )
    {
        return false;
    }
    if( !kindIs( ts_node_type( parent ), "attribute" ) )
    {
        return false;
    }
    const TSNode object = fieldChild( parent, NodeField::Object );
    if( ts_node_is_null( object ) || !kindIs( ts_node_type( object ), "identifier" ) || nodeTextOf( object, src ) != "self" )
    {
        return false;   // `obj.x = …` / `cls.x = …` — not an instance attribute of the enclosing class
    }
    bool sawFunction = false;
    for( TSNode up = parentOf( roleNode ); !ts_node_is_null( up ); up = parentOf( up ) )
    {
        const char* ut = ts_node_type( up );
        if( kindIs( ut, "function_definition" ) )
        {
            sawFunction = true;
        }
        else if( kindIs( ut, "class_definition" ) )
        {
            return sawFunction;   // a method of this class (or a closure inside one) → keep; a class-body `self.x` → drop
        }
    }
    return false;       // no enclosing class — `self` is just a name here
}

// INTERNAL LINKAGE of a C/C++ definition (model.h Symbol::internalLinkage; gate test/decltodefcheck.sh arm B2).
// `defNode` is the node that OWNS the definition — the function_definition a function_declarator climbed to
// (ingest_sidecap.h), the declaration for a namespace-scope variable — so its direct children carry the storage
// class and its ancestors are the enclosing scopes. Two shapes, either one suffices:
//   1. an anonymous `namespace { … }` anywhere above it — the `name` field is null (enclosingScopeOf reads the
//      same field and answers "no usable scope" for it). A NAMED class or namespace nested inside one is still
//      internal, so the walk does not stop at the nearest scope owner the way enclosingScopeOf does;
//   2. a `static` storage_class_specifier among defNode's direct children — the same scanner fieldCaptureKept
//      uses for a class-static FIELD — unless the parent is a field_declaration_list: a class-scope `static`
//      member has EXTERNAL linkage and must not be marked (a bodied in-class static method is the case).
// Not covered, all on the "not marked" side, which keeps today's behaviour: an unnamed-struct member, a `static`
// inside a linkage_specification (`extern "C" { static … }` is still internal, but the specifier sits on the
// declaration, which this does see), and an `inline` variable/function in a header (external, correctly).
inline bool cppInternalLinkage( TSNode defNode, std::string_view src ) noexcept
{
    if( ts_node_is_null( defNode ) )
    {
        return false;
    }
    const TSNode parent      = parentOf( defNode );
    const bool   classMember = !ts_node_is_null( parent ) && kindIs( ts_node_type( parent ), "field_declaration_list" );
    if( !classMember && !childTokenAmong( defNode, src, "storage_class_specifier", /*acceptAnonymousToken=*/false, { "static" } ).empty() )
    {
        return true;   // shape 2
    }
    for( TSNode p = parent; !ts_node_is_null( p ); p = parentOf( p ) )
    {
        if( kindIs( ts_node_type( p ), "namespace_definition" ) && ts_node_is_null( fieldChild( p, NodeField::Name ) ) )
        {
            return true;   // shape 1
        }
    }
    return false;
}

// The RawDef::internalLinkage value for a def of `lang`: cppInternalLinkage for C and C++, 0 (the SAFE state) for
// every other grammar. The language test lives here so the capture loop in ingest_sidecap.h gains a call, not
// decision points.
inline std::uint8_t internalLinkageBit( Lang lang, TSNode defNode, std::string_view src ) noexcept
{
    // EDGE-PRELUDE-VETO: a Rust `macro_rules!` without #[macro_export] is textually scoped (graph.h rustMacroScopeOf): its own file,
    // its child modules, and a `#[macro_use] mod` parent's. An exported one (any attribute of its run naming macro_export, also inside a
    // cfg_attr) is crate-wide and keeps 0. LangFacts::bangMacros names the language (Rust).
    if( langFacts( lang ).bangMacros )
    {
        if( !kindIs( ts_node_type( defNode ), "macro_definition" ) )
        {
            return 0;
        }
        const bool exported = rustItemAttrRunAny( defNode, [ & ]( TSNode attr ) { return nodeTextOf( attr, src ).find( "macro_export" ) != std::string_view::npos; } );
        return exported ? std::uint8_t( 0 ) : std::uint8_t( 1 );
    }
    if( lang != Lang::Cpp && lang != Lang::C )
    {
        return 0;
    }
    return cppInternalLinkage( defNode, src ) ? std::uint8_t( 1 ) : std::uint8_t( 0 );
}

// One parameter of a block-scope function declarator that an ARGUMENT expression also produces: a bare, qualified or
// template-id type name with no declarator (`Rem`, `Env::Default`), read as a function type (`nextSeed()`) or an array
// (`seeds[ 0 ]`), and nothing else on the node. A primitive type, a cv-qualifier, a named declarator (`Foo other`,
// `Foo* p`, `Foo& r`), an abstract `*` / `&` and an attribute are written only by a prototype.
inline bool cppArgumentShapedParameter( TSNode parameter ) noexcept
{
    const TSNode type       = fieldChild( parameter, NodeField::Type );
    const TSNode declarator = fieldChild( parameter, NodeField::Declarator );
    if( ts_node_is_null( type ) )
    {
        return false;
    }
    const char* typeKind = ts_node_type( type );
    if( !kindIs( typeKind, "type_identifier" ) && !kindIs( typeKind, "qualified_identifier" ) && !kindIs( typeKind, "template_type" ) )
    {
        return false;
    }
    if( !ts_node_is_null( declarator ) && !kindIs( ts_node_type( declarator ), "abstract_function_declarator" )
        && !kindIs( ts_node_type( declarator ), "abstract_array_declarator" ) )
    {
        return false;
    }
    bool        onlyTypeAndDeclarator = true;
    ChildCursor cursor( parameter );
    forEachChild( parameter, cursor.cur, [ & ]( TSNode child )
    {
        if( ts_node_eq( child, type ) || ( !ts_node_is_null( declarator ) && ts_node_eq( child, declarator ) ) || kindIs( ts_node_type( child ), "comment" ) )
        {
            return true;
        }
        onlyTypeAndDeclarator = false;
        return false;
    } );
    return onlyTypeAndDeclarator;
}

// cppBlockScopeDirectInit's declaration question: `extern`, `inline`, `virtual` or `explicit` on the declaration, or a `void`
// return not behind `*` / `&` (`wrapped`) — each written only by a prototype.
inline bool cppDeclarationPrototypeOnly( TSNode decl, bool wrapped, std::string_view src ) noexcept
{
    const TSNode returnType = fieldChild( decl, NodeField::Type );
    if( !wrapped && !ts_node_is_null( returnType ) && kindIs( ts_node_type( returnType ), "primitive_type" ) && nodeTextOf( returnType, src ) == "void" )
    {
        return true;
    }
    bool        prototypeOnly = false;
    ChildCursor cursor( decl );
    forEachChild( decl, cursor.cur, [ & ]( TSNode child )
    {
        const char* kind = ts_node_type( child );
        prototypeOnly    = kindIs( kind, "explicit_function_specifier" )
                        || ( !ts_node_is_named( child ) && kindIs( kind, "virtual" ) )
                        || ( kindIs( kind, "storage_class_specifier" ) && ( nodeTextOf( child, src ) == "extern" || nodeTextOf( child, src ) == "inline" ) );
        return !prototypeOnly;
    } );
    return prototypeOnly;
}

// cppBlockScopeDirectInit's declarator question: nothing but a name and a parameter list (no `const`, `override`, `noexcept`,
// ref-qualifier or trailing return type after it), and that list holds at least one parameter, every one argument-shaped,
// with no `...`.
inline bool cppArgumentListDeclarator( TSNode fnDeclarator ) noexcept
{
    const TSNode name       = fieldChild( fnDeclarator, NodeField::Declarator );
    const TSNode parameters = fieldChild( fnDeclarator, NodeField::Parameters );
    if( ts_node_is_null( name ) || ts_node_is_null( parameters ) )
    {
        return false;
    }
    bool        argumentShaped = true;
    ChildCursor fnCursor( fnDeclarator );
    forEachNamedChild( fnDeclarator, fnCursor.cur, [ & ]( TSNode child )
    {
        argumentShaped = ts_node_eq( child, name ) || ts_node_eq( child, parameters ) || kindIs( ts_node_type( child ), "comment" );
        return argumentShaped;
    } );
    if( !argumentShaped )
    {
        return false;
    }
    std::uint32_t argumentCount = 0;
    ChildCursor   parameterCursor( parameters );
    forEachChild( parameters, parameterCursor.cur, [ & ]( TSNode child )
    {
        const char* kind       = ts_node_type( child );
        const bool  isArgument = ts_node_is_named( child ) && kindIs( kind, "parameter_declaration" );
        argumentCount += isArgument ? 1u : 0u;
        argumentShaped = isArgument ? cppArgumentShapedParameter( child )
                                    : ( ts_node_is_named( child ) ? kindIs( kind, "comment" ) : ( kindIs( kind, "(" ) || kindIs( kind, ")" ) || kindIs( kind, "," ) ) );
        return argumentShaped;
    } );
    return argumentShaped && argumentCount > 0;
}

// Most-vexing-parse round (test/narrowcheck.sh arms 52-60) — the C++ twin of F5's Swift local binding. A block-scope
// DIRECT-INITIALIZED local whose every argument is a plain name — `IRBuilder<> Builder(Rem);`, `std::lock_guard<std::mutex>
// Lock(Mtx);` — is, to a grammar that cannot tell a name from a type, a local FUNCTION declaration: a function_declarator
// with one parameter_declaration per argument. queries/cpp/tags.scm minted a function symbol for the variable, and since a
// symbol's span is the innermost cover of its own declaration, the local's Rule 2 type binding was attributed to that phantom
// instead of to the function the local lives in: Rule 2 looked up `<enclosing fn>#Builder`, found nothing, and every
// `Builder.CreateX()` fell to the name ladder. The phantom also answered bare-name lookups for `lock`, `end`, `iter`.
//
// The language's own rule — a declaration that CAN be a function declaration IS one — turns on whether `Rem` names a type,
// which a tags pass cannot know. So the decision is syntactic and one-sided: the declarator reads as a VARIABLE only when it
// is block-scope (a function or lambda body is the nearest scope owner) and nothing in it is written only by a prototype.
// Any of these keeps the function symbol, exactly as before:
//   * `extern`, `inline`, `virtual` or `explicit` on the declaration, or a `void` return not behind `*` / `&`;
//   * anything after the parameter list — `const`, `override`, `noexcept`, a ref-qualifier, a trailing return type. A class
//     body the grammar misreads as a function body (an export macro before the class name) lands here with its members;
//   * an empty parameter list — `Foo x();` declares a function by the language's own rule;
//   * a parameter an argument cannot produce (cppArgumentShapedParameter), a default value, or `...`.
// Measured 2026-09-17, --pin-census S rows before and after: 12,543 function symbols gone on llvm-project 4d5358b1d and 2,443
// on rocksdb 0e2801ac3, none added — every sampled one a direct-initialized local (or a macro statement, which declares no
// function either). FLOOR, pinned by arm 60: `Widget w( a * b )` parses as the pointer parameter `a* b`, which a prototype
// writes too, so it stays a function symbol.
inline bool cppBlockScopeDirectInit( TSNode fnDeclarator, std::string_view src ) noexcept
{
    // the declarator of a DECLARATION, through the `*` / `&` it may sit under. A definition's, a member's or a parameter's
    // function_declarator stops at the first parent — almost every capture this pattern makes.
    TSNode decl    = parentOf( fnDeclarator );
    bool   wrapped = false;
    for( int guard = 0; guard < 8 && !ts_node_is_null( decl ) && ( kindIs( ts_node_type( decl ), "pointer_declarator" ) || kindIs( ts_node_type( decl ), "reference_declarator" ) ); ++guard )
    {
        wrapped = true;
        decl    = parentOf( decl );
    }
    if( ts_node_is_null( decl ) || !kindIs( ts_node_type( decl ), "declaration" ) )
    {
        return false;
    }
    // block scope: a function or lambda body owns the declaration before any class, namespace or file scope does
    return !cppDeclarationPrototypeOnly( decl, wrapped, src ) && cppArgumentListDeclarator( fnDeclarator )
        && nearestScopeOwnerIs( decl, { "function_definition", "lambda_expression" }, { "field_declaration_list", "declaration_list", "translation_unit" } );
}

// ---- MACRO-P0: a macro INVOCATION the grammar reads as a typeless declarator (test/macroedgecheck.sh section 9) ----
// tree-sitter cannot expand a macro, so an invocation written where a declaration may stand parses as a function
// declarator with no type: `REGISTER_FACTORY( F, B ){ "name" };` as a function_definition whose "body" is the brace
// initialiser, `FALSE_RUNTIME_GUARD( x );` / a class-member `MOCK_METHOD( … );` / `DECLARE_LUA_FUNCTION( C, f );` as a
// declaration, and an in-function `ASSIGN_OR_CO_RETURN( auto e, co_await f() );` inside an ERROR node. queries/c|cpp|objc
// tags.scm minted a function definition named after the MACRO for each one (envoy 1,664, cpython 1,135). Worse than the
// phantom rows: a phantom makes the macro's name non-unique, so model.h retagMacroCallReferences — which may only retag a
// name that is UNIQUELY a macro — skipped every real invocation, and envoy's REGISTER_FACTORY read in=0 against 573
// sites. THE TRAP: removing all but one phantom changes nothing (the name is still shared), so the rule must catch every
// shape, which is why the gate counts phantoms and FAILs on any.
//
// The rule is syntactic and one-sided: the capture is an invocation only when ALL of these hold —
//   * the name is SCREAMING_SNAKE (the macro convention) and not a block-forming test macro (kBlockFormingTestMacros: an
//     empty `TEST( S, N ) {}` keeps its def, the documented floor of quality.h kBuiltinRegisterMacros);
//   * the declarator names a plain identifier: a qualified `HSV::HSV() {}` is a member, and a macro is never qualified;
//   * its owner (a function_definition, declaration or field_declaration, through `*` / `&` / init declarators) carries
//     no type; or the owner is an ERROR node and no type node stands right before the declarator;
//   * it is not a constructor (the enclosing class's own name: `struct RGB { RGB() {} };`);
//   * a definition's braces hold no `;` before their own closing brace, or they do not follow the invocation's own closed
//     `( … )` (bodyFollowsClosedParameters: error recovery read a later body): a body with a statement right after the
//     parentheses is a block-forming macro (`TEST_F( S, N ) { … ; }`, cpython `TARGET( op ) { … ; }`) and keeps its def,
//     named after the macro.
// A trailing annotation macro (`T f() ABSL_EXCLUSIVE_LOCKS_REQUIRED( mu ) { body }`) is one too, though its body holds `;`:
// MACRO-P1 below (annotationHostDeclarator), and the prototype half adopts the body.
inline constexpr std::array<std::string_view, 10> kBlockFormingTestMacros = {
    "TEST", "TEST_F", "TEST_P", "TYPED_TEST", "TYPED_TEST_P",                                   // GoogleTest
    "BENCHMARK", "BENCHMARK_F", "BENCHMARK_DEFINE_F", "BENCHMARK_TEMPLATE", "BENCHMARK_CAPTURE" // Google Benchmark
};

// Does a declarator name a plain identifier? A qualified `HSV::HSV() {}` is a member, and a macro is never qualified.
inline bool plainDeclaratorName( TSNode declared ) noexcept
{
    return !ts_node_is_null( declared ) && ( kindIs( ts_node_type( declared ), "identifier" ) || kindIs( ts_node_type( declared ), "field_identifier" ) );
}

// A name a macro invocation can carry: SCREAMING_SNAKE (the macro convention), and not a block-forming test macro.
inline bool macroInvocationName( std::string_view name ) noexcept
{
    return isScreamingSnakeName( name ) && std::ranges::find( kBlockFormingTestMacros, name ) == kBlockFormingTestMacros.end();
}

// Is the `'` at `i` a C++14 digit separator (`1'000`, `0x1'FF`) — inside a numeric literal, i.e. the token it splits starts with a
// digit — rather than a character literal's quote (`'a'`, and the prefixed `L'a'` / `u8'a'`, whose token starts with a letter)?
inline bool digitSeparatorAt( std::string_view text, std::size_t i ) noexcept
{
    if( i == 0 || i + 1 >= text.size() || !std::isalnum( static_cast<unsigned char>( text[i + 1] ) ) )
    {
        return false;
    }
    std::size_t start = i;
    while( start > 0 && ( std::isalnum( static_cast<unsigned char>( text[start - 1] ) ) || text[start - 1] == '\'' || text[start - 1] == '.' ) )
    {
        --start;
    }
    return start < i && std::isdigit( static_cast<unsigned char>( text[start] ) );
}

// Does a brace block's text hold a `;` before the `}` that closes its own `{`? Strings, character literals and comments
// are skipped (a digit separator is no quote: digitSeparatorAt). Bounded by the matching brace on purpose: error recovery
// can stretch a recovered body past it (`F( a, b ){ X( 1, { { … } } ) };` read the next declaration into the body).
inline bool braceBlockHoldsStatement( std::string_view block ) noexcept
{
    int depth = 0;
    for( std::size_t i = 0; i < block.size(); ++i )
    {
        const char c = block[i];
        if( c == '\'' && digitSeparatorAt( block, i ) )
        {
            continue;
        }
        if( c == '"' || c == '\'' )
        {
            for( ++i; i < block.size() && block[i] != c; ++i )
            {
                i += block[i] == '\\' ? 1u : 0u;
            }
        }
        else if( c == '/' && i + 1 < block.size() && ( block[i + 1] == '/' || block[i + 1] == '*' ) )
        {
            const std::size_t end = block[i + 1] == '/' ? block.find( '\n', i ) : block.find( "*/", i + 2 );
            i                     = end == std::string_view::npos ? block.size() : end;
        }
        else if( c == '{' || c == '}' )
        {
            depth += c == '{' ? 1 : -1;
            if( depth == 0 )
            {
                return false;
            }
        }
        else if( c == ';' )
        {
            return true;
        }
    }
    return false;
}

// Is this ERROR-recovered declarator typeless — no type node right before it (cFamilyMacroInvocationDecl's ERROR arm)?
// A macro_type_specifier (`NAME( x )`) does not count as a type here: in a C run of `;`-less invocations
// (`EXPORT_FUNC( a )` `EXPORT_FUNC( b )`, cpython PC/python3dll.c) tree-sitter-c reads the previous invocation as one.
inline bool errorDeclaratorUntyped( TSNode fnDeclarator ) noexcept
{
    static constexpr std::string_view kTypeKinds[] = { "primitive_type", "type_identifier", "qualified_identifier", "template_type", "sized_type_specifier",
                                                       "struct_specifier", "class_specifier", "union_specifier", "enum_specifier", "type_qualifier",
                                                       "storage_class_specifier", "placeholder_type_specifier" };
    const TSNode prev = ts_node_prev_named_sibling( fnDeclarator );
    if( ts_node_is_null( prev ) )
    {
        return true;
    }
    const std::string_view kind = ts_node_type( prev );
    return std::ranges::find( kTypeKinds, kind ) == std::end( kTypeKinds );
}

// Does a definition's body follow its declarator's own CLOSED parameter list, with only blanks and comments between? A
// block-forming macro does (`TEST_F( S, N ) { … }`, `WASM_EXPORT( T, f, ( a ) ) { … }`). Error recovery that read an
// invocation's arguments past its `)` does not: `CONSTRUCT_ON_FIRST_USE( int, []() -> int { … }() );` closes the list with a
// MISSING ")" and reads the argument lambda's body as the def's, and envoy's multi-line MOCK_METHOD( …, ( a, ( b ) ), (const) );
// recovers with the NEXT method's body, error nodes between.
inline bool bodyFollowsClosedParameters( TSNode fnDeclarator, TSNode body, std::string_view src ) noexcept
{
    const TSNode        parameters = fieldChild( fnDeclarator, NodeField::Parameters );
    const std::uint32_t childCount = ts_node_is_null( parameters ) ? 0u : ts_node_child_count( parameters );
    if( childCount == 0 )
    {
        return false;
    }
    const TSNode close = ts_node_child( parameters, childCount - 1 );
    if( ts_node_is_missing( close ) || !kindIs( ts_node_type( close ), ")" ) || ts_node_start_byte( body ) < ts_node_end_byte( parameters ) )
    {
        return false;
    }
    const std::string_view gap = src.substr( ts_node_end_byte( parameters ), ts_node_start_byte( body ) - ts_node_end_byte( parameters ) );
    for( std::size_t i = 0; i < gap.size(); )
    {
        const std::string_view rest = gap.substr( i );
        if( rest[0] == ' ' || rest[0] == '\t' || rest[0] == '\n' || rest[0] == '\r' )
        {
            ++i;
            continue;
        }
        if( !rest.starts_with( "//" ) && !rest.starts_with( "/*" ) )
        {
            return false;
        }
        const std::size_t close = rest.starts_with( "//" ) ? rest.find( '\n' ) : rest.find( "*/", 2 );
        i                       = close == std::string_view::npos ? gap.size() : i + close + ( rest[1] == '*' ? 2u : 1u );
    }
    return true;
}

// Is the definition/declaration `owner` a constructor of the class whose member list holds it? A templated constructor
// (`template <class T> RGB( T ) {}`) sits under a template_declaration inside that list.
inline bool ownerIsConstructorOf( TSNode owner, std::string_view name, std::string_view src ) noexcept
{
    TSNode list = parentOf( owner );
    if( !ts_node_is_null( list ) && kindIs( ts_node_type( list ), "template_declaration" ) )
    {
        list = parentOf( list );
    }
    const bool   inMember = !ts_node_is_null( list ) && kindIs( ts_node_type( list ), "field_declaration_list" );
    return inMember && nodeFieldText( parentOf( list ), NodeField::Name, src ) == name;
}

// ---- MACRO-P1: a trailing ANNOTATION macro (test/macroedgecheck.sh section 10) ----
// `T f( a ) ABSL_EXCLUSIVE_LOCKS_REQUIRED( mu ) { body }` — an ALL-CAPS macro call between a declarator's `)` (or its
// const/noexcept/override) and the body — parses as a prototype `f` closed by a MISSING ";" and a typeless definition named
// after the annotation that OWNS f's body and calls (envoy: 41 sites, CondVar::waitFor at thread.h:70). A constructor's or
// destructor's prototype half is an ERROR node instead (it has no type to make a declaration of). The annotation is a use of
// the macro (cFamilyMacroInvocationDecl), and the prototype adopts the body (annotatedDefinitionAfter, ingest_sidecap.h).
// The syntax decides, never a name list: Q_INVOKABLE-style LEADING annotations and no-argument trailing ones in a class
// parse cleanly already.

// The last named child of `n` that is not a comment (null when there is none).
inline TSNode lastNamedNonComment( TSNode n ) noexcept
{
    for( std::uint32_t i = ts_node_named_child_count( n ); i > 0; --i )
    {
        const TSNode c = ts_node_named_child( n, i - 1 );
        if( !kindIs( ts_node_type( c ), "comment" ) )
        {
            return c;
        }
    }
    return {};
}

// The function declarator under a declaration's `declarator:` field, through `*` / `&` wrappers (null when it is not one).
inline TSNode functionDeclaratorOf( TSNode owner ) noexcept
{
    TSNode d = fieldChild( owner, NodeField::Declarator );
    for( int guard = 0; guard < 8 && !ts_node_is_null( d ) && ( kindIs( ts_node_type( d ), "pointer_declarator" ) || kindIs( ts_node_type( d ), "reference_declarator" ) ); ++guard )
    {
        d = fieldChild( d, NodeField::Declarator );
    }
    return !ts_node_is_null( d ) && kindIs( ts_node_type( d ), "function_declarator" ) ? d : TSNode {};
}

// Does the function declarator `fn`, the last child of the ERROR node `error`, declare a constructor or destructor: `~A()`,
// `A::A( … )`, `A::~A()`, or in a class body `A( … )` named after its class? Only those have no type to make a declaration of;
// anything else in an ERROR before a definition is a different recovery (cpython's `Py_LOCAL_INLINE( void * )` line before
// `CHECK_CALL( Parser* p, … ) { … }`, a real function).
inline bool constructorOrDestructorDeclarator( TSNode error, TSNode fn, std::string_view src ) noexcept
{
    const TSNode declared = fieldChild( fn, NodeField::Declarator );
    if( ts_node_is_null( declared ) )
    {
        return false;
    }
    const char* kind = ts_node_type( declared );
    if( kindIs( kind, "destructor_name" ) )
    {
        return true;
    }
    if( kindIs( kind, "qualified_identifier" ) )
    {
        TSNode innermost = declared;   // tree-sitter-cpp nests `a::B::B` right-recursively
        for( int guard = 0; guard < 16; ++guard )
        {
            const TSNode name = fieldChild( innermost, NodeField::Name );
            if( ts_node_is_null( name ) || !kindIs( ts_node_type( name ), "qualified_identifier" ) )
            {
                break;
            }
            innermost = name;
        }
        const TSNode name = fieldChild( innermost, NodeField::Name );
        return !ts_node_is_null( name ) && ( kindIs( ts_node_type( name ), "destructor_name" ) || nodeTextOf( name, src ) == nodeFieldText( innermost, NodeField::Scope, src ) );
    }
    return kindIs( kind, "identifier" ) && ownerIsConstructorOf( error, nodeTextOf( declared, src ), src );
}

// The prototype half of an annotated function that stands right before `owner` (comments skipped): the function declarator
// of a declaration closed by a MISSING ";" (inside a template_declaration too), or of an ERROR node's last child when that
// declares a constructor or destructor, or an out-of-line destructor's `A::~A()` the grammar read as a call (inside an
// ERROR, or as an expression statement closed by a MISSING ";"). Null when `owner` follows anything else.
inline TSNode annotationHostDeclarator( TSNode owner, std::string_view src ) noexcept
{
    TSNode prev = ts_node_prev_named_sibling( owner );
    while( !ts_node_is_null( prev ) && kindIs( ts_node_type( prev ), "comment" ) )
    {
        prev = ts_node_prev_named_sibling( prev );
    }
    if( ts_node_is_null( prev ) )
    {
        return {};
    }
    const TSNode inner = kindIs( ts_node_type( prev ), "template_declaration" ) ? lastNamedNonComment( prev ) : prev;
    if( ts_node_is_null( inner ) )
    {
        return {};
    }
    const char*         kind    = ts_node_type( inner );
    const std::uint32_t count   = ts_node_child_count( inner );
    const bool          missing = count != 0 && ts_node_is_missing( ts_node_child( inner, count - 1 ) );
    if( kindIs( kind, "declaration" ) || kindIs( kind, "field_declaration" ) )
    {
        return missing ? functionDeclaratorOf( inner ) : TSNode {};
    }
    if( !( kindIs( kind, "ERROR" ) || ( missing && kindIs( kind, "expression_statement" ) ) ) )
    {
        return {};
    }
    const TSNode last = lastNamedNonComment( inner );
    if( ts_node_is_null( last ) )
    {
        return {};
    }
    if( kindIs( ts_node_type( last ), "function_declarator" ) )
    {
        return constructorOrDestructorDeclarator( inner, last, src ) ? last : TSNode {};
    }
    const TSNode callee = kindIs( ts_node_type( last ), "call_expression" ) ? fieldChild( last, NodeField::Function ) : TSNode {};
    const TSNode tail   = ts_node_is_null( callee ) || !kindIs( ts_node_type( callee ), "qualified_identifier" ) ? TSNode {} : fieldChild( callee, NodeField::Name );
    return !ts_node_is_null( tail ) && kindIs( ts_node_type( tail ), "destructor_name" ) ? last : TSNode {};
}

// The empty-parentheses shape: `void A::f() ABSL_EXCLUSIVE_LOCKS_REQUIRED( mu ) { … }` reads `A::f()` as a variable
// initialised by an empty argument list (an init_declarator), so tags.scm captures no prototype and the function is MISSING
// from the index (envoy: AdminResponse::sendErrorLockHeld, SymbolTable::newSymbol, ReleasableLockGuard::release). The name
// node such an init_declarator declares — an identifier or field_identifier, the innermost of a qualified one, never an
// ALL-CAPS one — or null.
inline TSNode emptyCallInitName( TSNode init, std::string_view src ) noexcept
{
    if( ts_node_is_null( init ) || !kindIs( ts_node_type( init ), "init_declarator" ) )
    {
        return {};
    }
    const TSNode value = fieldChild( init, NodeField::Value );
    if( ts_node_is_null( value ) || !kindIs( ts_node_type( value ), "argument_list" ) || ts_node_named_child_count( value ) != 0 )
    {
        return {};
    }
    TSNode name = fieldChild( init, NodeField::Declarator );
    for( int guard = 0; guard < 16 && !ts_node_is_null( name ) && kindIs( ts_node_type( name ), "qualified_identifier" ); ++guard )
    {
        name = fieldChild( name, NodeField::Name );
    }
    const bool plain = !ts_node_is_null( name ) && ( kindIs( ts_node_type( name ), "identifier" ) || kindIs( ts_node_type( name ), "field_identifier" ) );
    return plain && !isScreamingSnakeName( nodeTextOf( name, src ) ) ? name : TSNode {};
}

// The annotation definition that must carry the REAL function's name, because no prototype half was captured: where the
// definition (`macroDeclarator`'s function_definition) and the node its span starts at. `start` is the declaration closed by
// a MISSING ";" for a typeless definition, and null for a typed one (whose ERROR child already lies inside its span).
struct AnnotationRename
{
    TSNode name;
    TSNode start;
};
inline AnnotationRename annotationRenamedName( TSNode macroDeclarator, std::string_view src ) noexcept
{
    const TSNode owner = parentOf( macroDeclarator );
    if( ts_node_is_null( owner ) || !kindIs( ts_node_type( owner ), "function_definition" ) )
    {
        return {};
    }
    if( !ts_node_is_null( fieldChild( owner, NodeField::Type ) ) )
    {
        const TSNode prev = ts_node_prev_named_sibling( macroDeclarator );
        return { !ts_node_is_null( prev ) && kindIs( ts_node_type( prev ), "ERROR" ) ? emptyCallInitName( lastNamedNonComment( prev ), src ) : TSNode {}, {} };
    }
    TSNode prev = ts_node_prev_named_sibling( owner );
    while( !ts_node_is_null( prev ) && kindIs( ts_node_type( prev ), "comment" ) )
    {
        prev = ts_node_prev_named_sibling( prev );
    }
    const std::uint32_t count = ts_node_is_null( prev ) ? 0u : ts_node_child_count( prev );
    if( count == 0 || !ts_node_is_missing( ts_node_child( prev, count - 1 ) ) )
    {
        return {};
    }
    const char* kind = ts_node_type( prev );
    TSNode      name {};
    if( ( kindIs( kind, "declaration" ) || kindIs( kind, "field_declaration" ) ) && !ts_node_is_null( fieldChild( prev, NodeField::Type ) ) )
    {
        name = emptyCallInitName( fieldChild( prev, NodeField::Declarator ), src );
    }
    else if( kindIs( kind, "expression_statement" ) )
    {
        // `absl::flat_hash_set<const D*>& active()` read as the expression `a::b<…> & active()`: a reference or pointer
        // return type taken for a multiplication or bitwise and, whose right side calls the real function's name
        const TSNode expr     = ts_node_named_child( prev, 0 );
        const bool   typeLike = !ts_node_is_null( expr ) && kindIs( ts_node_type( expr ), "binary_expression" )
                              && ( nodeFieldText( expr, NodeField::Operator, src ) == "&" || nodeFieldText( expr, NodeField::Operator, src ) == "*" );
        const TSNode call     = typeLike ? fieldChild( expr, NodeField::Right ) : TSNode {};
        const TSNode callee   = !ts_node_is_null( call ) && kindIs( ts_node_type( call ), "call_expression" ) ? fieldChild( call, NodeField::Function ) : TSNode {};
        const TSNode args     = ts_node_is_null( callee ) ? TSNode {} : fieldChild( call, NodeField::Arguments );
        const bool   empty    = !ts_node_is_null( args ) && ts_node_named_child_count( args ) == 0;
        name                  = empty && kindIs( ts_node_type( callee ), "identifier" ) && !isScreamingSnakeName( nodeTextOf( callee, src ) ) ? callee : TSNode {};
    }
    return { name, ts_node_is_null( name ) ? TSNode {} : prev };
}

// A TYPED owner whose real declarator the grammar read into an ERROR right before the macro's: `bool tryLock()
// DISABLE( ABSL_UNLOCK_FUNCTION() ) { … }` (the ERROR holds `tryLock()`, which keeps the def and its body) and a data
// member `int g_ ABSL_GUARDED_BY( mu_ );` (the ERROR holds `g_`). An ALL-CAPS identifier there is a calling-convention
// macro in front of a real function (`int WINAPI CAPS_FN( int )`), so it does not count.
inline bool annotationAfterErrorDeclarator( TSNode fnDeclarator, std::string_view src ) noexcept
{
    const TSNode wrapper = parentOf( fnDeclarator );
    const TSNode anchor  = !ts_node_is_null( wrapper ) && ( kindIs( ts_node_type( wrapper ), "pointer_declarator" ) || kindIs( ts_node_type( wrapper ), "reference_declarator" ) ) ? wrapper : fnDeclarator;
    TSNode       prev    = ts_node_prev_named_sibling( fnDeclarator );
    if( ts_node_is_null( prev ) || !kindIs( ts_node_type( prev ), "ERROR" ) )
    {
        prev = ts_node_eq( anchor, fnDeclarator ) ? TSNode {} : ts_node_prev_named_sibling( anchor );
    }
    if( ts_node_is_null( prev ) || !kindIs( ts_node_type( prev ), "ERROR" ) )
    {
        return false;
    }
    const TSNode last = lastNamedNonComment( prev );
    if( ts_node_is_null( last ) )
    {
        return false;
    }
    const char* kind = ts_node_type( last );
    if( kindIs( kind, "function_declarator" ) || !ts_node_is_null( emptyCallInitName( last, src ) ) )
    {
        return true;   // the real function: kept by its own capture, or renamed onto this definition (annotationRenamedName)
    }
    return ( kindIs( kind, "identifier" ) || kindIs( kind, "field_identifier" ) ) && !isScreamingSnakeName( nodeTextOf( last, src ) );
}

// A definition whose `type` is an ALL-CAPS type_identifier right after an annotated prototype: the first of two trailing
// annotations, read as the type of a definition the second one names.
inline bool annotationTypedAsType( TSNode definition, std::string_view src ) noexcept
{
    const TSNode type = fieldChild( definition, NodeField::Type );
    return !ts_node_is_null( type ) && kindIs( ts_node_type( type ), "type_identifier" ) && isScreamingSnakeName( nodeTextOf( type, src ) )
        && !ts_node_is_null( annotationHostDeclarator( definition, src ) );
}

inline bool cFamilyMacroInvocationDecl( TSNode fnDeclarator, std::string_view name, std::string_view src ) noexcept
{
    if( !macroInvocationName( name ) )
    {
        return false;
    }
    if( !plainDeclaratorName( fieldChild( fnDeclarator, NodeField::Declarator ) ) )
    {
        return false;
    }
    TSNode owner = parentOf( fnDeclarator );
    for( int guard = 0; guard < 8 && !ts_node_is_null( owner ) && ( kindIs( ts_node_type( owner ), "pointer_declarator" ) || kindIs( ts_node_type( owner ), "reference_declarator" ) ); ++guard )
    {
        owner = parentOf( owner );
    }
    if( !ts_node_is_null( owner ) && kindIs( ts_node_type( owner ), "init_declarator" ) )   // `F( a, b ){ { … } };` reads as a brace-initialised declarator
    {
        owner = parentOf( owner );
    }
    if( ts_node_is_null( owner ) )
    {
        return false;
    }
    const char* ownerKind = ts_node_type( owner );
    if( kindIs( ownerKind, "ERROR" ) )
    {
        return errorDeclaratorUntyped( fnDeclarator );
    }
    const bool isDefinition = kindIs( ownerKind, "function_definition" );
    if( !( isDefinition || kindIs( ownerKind, "declaration" ) || kindIs( ownerKind, "field_declaration" ) ) || !ts_node_is_null( fieldChild( owner, NodeField::Type ) )
        || ownerIsConstructorOf( owner, name, src ) )
    {
        return false;
    }
    const TSNode body = isDefinition ? fieldChild( owner, NodeField::Body ) : TSNode {};
    return ts_node_is_null( body ) || !bodyFollowsClosedParameters( fnDeclarator, body, src ) || !braceBlockHoldsStatement( nodeTextOf( body, src ) );
}

// The node that owns a declarator: its parent, through `*` / `&` wrappers (null at the root).
inline TSNode declaratorOwner( TSNode fnDeclarator ) noexcept
{
    TSNode owner = parentOf( fnDeclarator );
    for( int guard = 0; guard < 8 && !ts_node_is_null( owner ) && ( kindIs( ts_node_type( owner ), "pointer_declarator" ) || kindIs( ts_node_type( owner ), "reference_declarator" ) ); ++guard )
    {
        owner = parentOf( owner );
    }
    return owner;
}

// `T name ABSL_GUARDED_BY( mu );` at namespace scope recovered as `name ::ABSL_GUARDED_BY( mu )` behind a MISSING "::": the
// "scope" is the variable, the "name" the annotation. A real qualified name has its own `::`.
inline bool qualifiedBehindMissingScope( TSNode declared ) noexcept
{
    if( ts_node_is_null( declared ) || !kindIs( ts_node_type( declared ), "qualified_identifier" ) || !ts_node_has_error( declared ) )
    {
        return false;
    }
    for( std::uint32_t i = 0; i < ts_node_child_count( declared ); ++i )
    {
        if( ts_node_is_missing( ts_node_child( declared, i ) ) )
        {
            return true;
        }
    }
    return false;
}

// MACRO-P1: is the ALL-CAPS function declarator `fnDeclarator` a trailing ANNOTATION — a use of the macro, never a definition?
// A typeless definition right after the annotated prototype (annotationHostDeclarator) or after a real function the grammar
// read as a variable (annotationRenamedName); a typed definition or declaration whose real declarator sits in an ERROR
// before it (annotationAfterErrorDeclarator) or whose type is a first annotation (annotationTypedAsType); a qualified name
// behind a MISSING "::". P0's cFamilyMacroInvocationDecl keeps every one of these as a definition.
inline bool cFamilyAnnotationDecl( TSNode fnDeclarator, std::string_view name, std::string_view src ) noexcept
{
    const TSNode declared = fieldChild( fnDeclarator, NodeField::Declarator );
    if( !macroInvocationName( name ) )
    {
        return false;
    }
    if( qualifiedBehindMissingScope( declared ) )
    {
        return true;
    }
    if( !plainDeclaratorName( declared ) )
    {
        return false;
    }
    const TSNode owner = declaratorOwner( fnDeclarator );
    const char*  kind  = ts_node_is_null( owner ) ? "" : ts_node_type( owner );
    const bool   isDefinition = kindIs( kind, "function_definition" );
    if( !( isDefinition || kindIs( kind, "declaration" ) || kindIs( kind, "field_declaration" ) ) )
    {
        return false;
    }
    if( !ts_node_is_null( fieldChild( owner, NodeField::Type ) ) )
    {
        return annotationAfterErrorDeclarator( fnDeclarator, src ) || ( isDefinition && annotationTypedAsType( owner, src ) );
    }
    return isDefinition && ( !ts_node_is_null( annotationHostDeclarator( owner, src ) ) || !ts_node_is_null( annotationRenamedName( fnDeclarator, src ).name ) );
}

// MACRO-P1, the prototype side: the annotated definition whose body the prototype declarator `fnDeclarator` owns — the
// typeless definition right after it whose annotationHostDeclarator is this very declarator. Null for every other
// declarator; only a declaration closed by a MISSING ";", or an ERROR's last child, looks at its next sibling.
inline TSNode annotatedDefinitionAfter( TSNode fnDeclarator, std::string_view src ) noexcept
{
    const TSNode owner = declaratorOwner( fnDeclarator );
    if( ts_node_is_null( owner ) )
    {
        return {};
    }
    const char* kind = ts_node_type( owner );
    TSNode      outer {};
    if( kindIs( kind, "declaration" ) || kindIs( kind, "field_declaration" ) )
    {
        const std::uint32_t count = ts_node_child_count( owner );
        if( count == 0 || !ts_node_is_missing( ts_node_child( owner, count - 1 ) ) )
        {
            return {};
        }
        const TSNode up = parentOf( owner );
        outer           = !ts_node_is_null( up ) && kindIs( ts_node_type( up ), "template_declaration" ) ? up : owner;
    }
    else if( kindIs( kind, "ERROR" ) && ts_node_eq( lastNamedNonComment( owner ), fnDeclarator ) )
    {
        outer = owner;
    }
    else
    {
        return {};
    }
    TSNode next = ts_node_next_named_sibling( outer );
    while( !ts_node_is_null( next ) && kindIs( ts_node_type( next ), "comment" ) )
    {
        next = ts_node_next_named_sibling( next );
    }
    if( ts_node_is_null( next ) || !kindIs( ts_node_type( next ), "function_definition" )
        || !( ts_node_is_null( fieldChild( next, NodeField::Type ) ) || annotationTypedAsType( next, src ) ) )
    {
        return {};
    }
    const TSNode macro = fieldChild( next, NodeField::Declarator );
    if( ts_node_is_null( macro ) || !kindIs( ts_node_type( macro ), "function_declarator" ) || !ts_node_eq( annotationHostDeclarator( next, src ), fnDeclarator )
        || !cFamilyAnnotationDecl( macro, nodeFieldText( macro, NodeField::Declarator, src ), src ) )
    {
        return {};
    }
    return next;
}

// The capture-side question: a C-family @definition.function/@definition.method on a function_declarator that
// cFamilyMacroInvocationDecl reads as a macro invocation. Asked BEFORE dropGatedCapture (ingest_sidecap.h), because the
// site does not vanish: it becomes a call-shaped use of the macro, which model.h retags role="macro".
inline bool cFamilyMacroInvocationCapture( std::string_view defCapSv, Lang lang, std::string_view name, TSNode roleNode, std::string_view src ) noexcept
{
    return langFacts( lang ).preprocessorDefine && ( defCapSv == "definition.function" || defCapSv == "definition.method" ) && kindIs( ts_node_type( roleNode ), "function_declarator" )
        && ( cFamilyMacroInvocationDecl( roleNode, name, src ) || cFamilyAnnotationDecl( roleNode, name, src ) );
}

// forward declarations for dropGatedCapture below — the helpers live after nodeTextOf's section.
inline bool isCjsExportTarget( TSNode nameNode, std::string_view src ) noexcept;
inline bool isCjsModuleExportsItself( TSNode nameNode, std::string_view src ) noexcept;
inline bool isPrototypeMemberTarget( TSNode nameNode, std::string_view src ) noexcept;
inline bool isPyEnumMemberTarget( TSNode nameNode, std::string_view src ) noexcept;
inline TSNode jsClassFactoryReceiver( TSNode nameNode, std::string_view src ) noexcept;
inline bool   jsClassFactoryMakesClass( TSNode nameNode, std::string_view src, int depth = 0 );   // allocates (the scope index)

// The @definition.constant drop decision, in its own function for the same reason isCjsExportTarget and
// isPyEnumMemberTarget have theirs: dropGatedCapture is a dispatcher, and this is the one arm with a
// policy rather than a predicate. r3 q10 gates on SCREAMING_SNAKE; the §7b close-out adds the CUDA
// memory-space policy, C++ ONLY, as ONE decision covering both declaration shapes queries/cpp/tags.scm
// now captures. `__constant__` keeps case-blind whether initialized or not (constant by construction:
// device-read-only, host-filled via cudaMemcpyToSymbol or an initializer — the Rust const_item
// rationale; measured against NVIDIA/cuda-samples, where dxtc's initialized `kColorMetric = {…}` and
// bilateralFilter's uninitialized `cGaussian[64]` are the same kind of table). `__device__`/`__managed__`
// are MUTABLE device globals and keep only under the convention gate. An uninitialized capture with NO
// memory-space qualifier drops — the extern-const/static/alignas/volatile shape plain C++ produces by the
// hundred, which reaches here ONLY through the new structural patterns.
//
// The C-family narrowing is load-bearing, NOT a restatement of the old gate's language set:
// nameBoundByInitDeclarator is a C-family node test, and the other gated languages bind their
// @definition.constant through variable_declarator (TS/JS), field_declaration (Java/C#) or a bare
// assignment (Ruby) — every one of them would read "uninitialized" here and, having no memory-space
// qualifier either, drop WHOLESALE. Lang::C takes its own arm (module-constant round, 2026-08-12):
// queries/c/tags.scm still has no uninitialized pattern, so const-evidence-or-SCREAMING on the
// initialized shape is C's whole decision. (The 2026-08-10 measurement below predates that arm and
// pinned the CUDA port's zero-regression claim: byte-identical maps on ripwire's own src/ and 0
// added / 0 REMOVED rows on cpython 8463cb5, numpy a905925, meson f0851c9e, xformers 6e10bd2,
// dgl f0b7cc9 and transformers 343c8cb86 — ~250K symbol rows of C/C++. The module-constant round
// deliberately ADDS rows on those trees — const-qualified camel constants — which is the fix, and
// test/moduleconstcheck.sh is the gate that measures it.)
inline bool dropConstantCapture( Lang lang, std::string_view name, TSNode nameNode, TSNode roleNode, std::string_view src ) noexcept
{
    // MODULE-CONSTANT ROUND (2026-08-12): in the C family, a const/constexpr/constinit qualifier on the
    // captured declaration keeps the binding CASE-BLIND — the keyword is the evidence, exactly the
    // `__constant__` / Rust const_item rationale below. C first: its tags.scm binds only initialized
    // file-scope declarations, so const evidence (or the r3 q10 SCREAMING convention) is the whole test.
    if( lang == Lang::C )
    {
        return !( isScreamingSnakeName( name ) || declarationCarriesConstQualifier( roleNode, src ) );
    }
    if( lang != Lang::Cpp )
    {
        return langFacts( lang ).constNeedsScreamingGate && !isScreamingSnakeName( name );
    }
    // Class-static constants bind through a field_declaration (the loose default_value pattern), never
    // through init_declarator — their whole keep contract lives in fieldConstantCaptureKept.
    if( kindIs( ts_node_type( roleNode ), "field_declaration" ) )
    {
        return !fieldConstantCaptureKept( roleNode, src );
    }
    // Cost ordering: the common plain-C++ case (initialized + SCREAMING) resolves before any node scan,
    // and the qualifier/CUDA scans run only for non-SCREAMING names or the uninitialized CUDA patterns.
    const bool initialized = nameBoundByInitDeclarator( nameNode, roleNode );
    if( initialized && ( isScreamingSnakeName( name ) || declarationCarriesConstQualifier( roleNode, src ) ) )
    {
        return false;                                                    // r3 q10 convention keep, or const-keyword evidence
    }
    const std::string_view memSpace = cudaMemorySpaceQualifierOf( roleNode, src );
    if( memSpace == "__constant__" )
    {
        return false;                                                    // constant by construction — case-blind
    }
    if( initialized )
    {
        return true;                                                     // initialized MUTABLE non-SCREAMING global
    }
    return !( !memSpace.empty() && isScreamingSnakeName( name ) );        // uninitialized: __device__/__managed__ gated
}

// YAML's @definition.yamlkey gate — the yaml tier's one in-C++ predicate (see queries/yaml/tags.scm's
// header for why the depth cut cannot live in the query: sequence nesting between a pair and its
// document is unbounded, so no finite pattern set expresses it, and tags-pass predicates did not run before #355).
// A mapping key is a symbol iff its MAPPING depth is <= 2 — block and flow mappings counted alike
// (flow is a presentation style of the same mapping node), sequences counted NOT AT ALL (sequence
// transparency: 25.3% of real keys sit directly inside a sequence element — the steps:/containers:/
// tasks: shape — and a root-depth rule drops every one of them; 44.0% captured vs JSON's-rule 27.1%,
// measured on the 90-repo breadth corpus). Depth = the number of mapping nodes on the ancestor chain
// from the pair to the root, the pair's own mapping included; multi-document streams need no special
// case because documents never nest. The merge key `<<` (0.22% of files) is the one TEXTUAL drop —
// it parses as an ordinary plain_scalar key and a symbol named `<<` helps nobody. Alias-as-key
// (measured 0 in 4 449 files) and explicit block-node keys are dropped STRUCTURALLY by the query's
// scalar-only alternation and never reach here.
inline bool yamlKeyCaptureDropped( std::string_view name, TSNode roleNode ) noexcept
{
    if( name == "<<" )
    {
        return true;
    }
    std::uint32_t mappingDepth = 0;
    for( TSNode p = roleNode; !ts_node_is_null( p ); p = parentOf( p ) )
    {
        const char* pt = ts_node_type( p );
        if( kindIs( pt, "block_mapping" ) || kindIs( pt, "flow_mapping" ) )
        {
            if( ++mappingDepth > 2u )
            {
                return true;
            }
        }
    }
    return false;
}

// The whole drop decision for every GATED definition capture, kept out of captureTagsFacts (which is
// already the file's densest dispatch point) behind ONE call, keyed on the @definition capture's own
// name. @definition.constant delegates to dropConstantCapture above (r3 q10's SCREAMING_SNAKE gate plus
// the §7b CUDA memory-space policy); @definition.enummember (the Python shape round,
// test/pyshapecheck.sh) drops when the enclosing class's base NAME is not an enum family;
// @definition.cjsexport / @definition.protomethod (the JS shape round, test/jsshapecheck.sh) drop when
// the LEFT side is not really exports/module.exports/.prototype. — the query captures every `a.b = fn`
// shape and cannot text-test, because tags-pass predicates did not run before #355 (see LangFacts::constNeedsScreamingGate
// in langfacts.h).
inline bool dropGatedCapture( std::string_view defCapSv, Lang lang, std::string_view name, TSNode nameNode, TSNode roleNode, std::string_view src )   // NOT noexcept: the class-factory gate's scope lookup allocates
{
    if( defCapSv == "definition.function" )
    {
        return lang == Lang::Cpp && cppBlockScopeDirectInit( roleNode, src );   // most-vexing-parse round: a local variable, not a function
    }
    if( defCapSv == "definition.constant" )
    {
        return dropConstantCapture( lang, name, nameNode, roleNode, src );
    }
    if( defCapSv == "definition.field" )
    {
        return !fieldCaptureKept( lang, nameNode, roleNode, src );   // member-variable round: static members / non-self targets drop
    }
    if( defCapSv == "definition.cjsexport" )
    {
        return !isCjsExportTarget( nameNode, src ) && !isCjsModuleExportsItself( nameNode, src );   // the bare form is named by captureTagsFacts
    }
    if( defCapSv == "definition.classfactory" )
    {
        return !jsClassFactoryMakesClass( nameNode, src );   // lane lego-transitive (M2; fix 1: the receiver must be a class)
    }
    if( defCapSv == "definition.protomethod" )
    {
        return !isPrototypeMemberTarget( nameNode, src );
    }
    if( defCapSv == "definition.enummember" )
    {
        return !isPyEnumMemberTarget( nameNode, src );
    }
    if( defCapSv == "definition.yamlkey" )
    {
        return yamlKeyCaptureDropped( name, roleNode );
    }
    if( defCapSv == "definition.testmacroblock" )
    {
        // LB-E: the query captures the shape only (any identifier-call statement before a block) —
        // the name-list, MISSING-";", sibling-body and title gates all live in testMacroBlockPartsOf.
        return !testMacroBlockPartsOf( roleNode, src ).ok;
    }
    if( defCapSv == "definition.macro" )
    {
        // macro-edges round: an EMPTY-body function-like `#define NOOP(x)` defines nothing callable — drop
        // it before it mints a symbol. The @name capture's parent IS the preproc node; object-like
        // preproc_def and Rust macro_definition fail the node-type test and are never gated.
        const TSNode defineNode = parentOf( nameNode );
        return !ts_node_is_null( defineNode )
            && kindIs( ts_node_type( defineNode ), "preproc_function_def" )
            && !preprocFunctionDefHasBody( defineNode, src );
    }
    return false;
}

// JS shape round (test/jsshapecheck.sh): the two assignment-shape gates dropGatedCapture dispatches to.
// Both helpers take the @name capture — the `property:` field of the assignment's LEFT
// member_expression — and inspect that node's `object:` sibling.

// `exports.NAME = fn` (object is the bare identifier `exports`) or `module.exports.NAME = fn` (object is
// the member_expression `module.exports`, tested segment-by-segment, not as flat text — `module . exports`
// with interior spacing would still pass, a decoy like `moduleLike.exports` cannot).
inline bool isCjsExportTarget( TSNode nameNode, std::string_view src ) noexcept
{
    const TSNode member = parentOf( nameNode );
    if( ts_node_is_null( member ) )
    {
        return false;
    }
    const TSNode obj = fieldChild( member, NodeField::Object );
    if( ts_node_is_null( obj ) )
    {
        return false;
    }
    const char* objType = ts_node_type( obj );
    if( kindIs( objType, "identifier" ) )
    {
        return nodeTextOf( obj, src ) == "exports";
    }
    if( kindIs( objType, "member_expression" ) )
    {
        const TSNode oo = fieldChild( obj, NodeField::Object );
        return kindIs( ts_node_type( oo ), "identifier" )
            && nodeTextOf( oo, src ) == "module"
            && nodeTextOf( fieldChild( obj, NodeField::Property ), src ) == "exports";
    }
    return false;
}

// Lane js-def-naming (koa-11: lib/is-stream.js): the bare `module.exports = ( … ) => …` / `module.exports = function ( … ) {…}`. The
// @name capture is then the `exports` property itself — the left side IS module.exports — so the function the module exports has no
// name of its own (a named function expression already defines its own, the query's `!name`). captureTagsFacts names it by the
// file's stem, the rule a Markdown file's own node is named by (ingest_parsepool.h: `fs::path( path ).stem()`).
inline bool isCjsModuleExportsItself( TSNode nameNode, std::string_view src ) noexcept
{
    const TSNode member = parentOf( nameNode );
    if( ts_node_is_null( member ) || !kindIs( ts_node_type( member ), "member_expression" ) || nodeTextOf( nameNode, src ) != "exports" )
    {
        return false;
    }
    const TSNode obj = fieldChild( member, NodeField::Object );
    return !ts_node_is_null( obj ) && kindIs( ts_node_type( obj ), "identifier" ) && nodeTextOf( obj, src ) == "module";
}

// `Foo.prototype.NAME = fn` at any qualifier depth: the member_expression under `object:` must name
// `prototype` as its property. Instance-slot assignments (`sock.onclose = fn`, `this.state.h = fn`)
// share the captured shape and fail exactly this test.
inline bool isPrototypeMemberTarget( TSNode nameNode, std::string_view src ) noexcept
{
    const TSNode member = parentOf( nameNode );
    if( ts_node_is_null( member ) )
    {
        return false;
    }
    const TSNode obj = fieldChild( member, NodeField::Object );
    if( ts_node_is_null( obj ) || !kindIs( ts_node_type( obj ), "member_expression" ) )
    {
        return false;
    }
    return nodeTextOf( fieldChild( obj, NodeField::Property ), src ) == "prototype";
}

// lane lego-transitive (M2): the RECEIVER of a JS/TS class factory `const Sub = Base.extend('Sub', …)` — the class the
// factory's result extends — or a null node when `nameNode` (the declarator's name) is not that shape. The shape is all
// three: the value is a call of a member `X.extend`, its first argument is a string literal, and that literal spells the
// declared name. The name test is what tells a class factory from an object merge: `$.extend({}, a)`, `_.extend(o, p)`
// and Backbone's unnamed `Base.extend({…})` have the same call shape and no name, and `const A = B.extend('C')` binds a
// class to a name other than the one it was made under. The receiver is an identifier or a member chain
// (`nodes.Node.extend`); a call or `this` receiver is not a class this tool can name. Floors, stated: a template
// literal name, an assignment without a declaration (`Sub = Base.extend('Sub')`), and `exports.Sub = …` are not read.
inline TSNode jsClassFactoryReceiver( TSNode nameNode, std::string_view src ) noexcept
{
    const TSNode decl = parentOf( nameNode );
    if( ts_node_is_null( decl ) || !kindIs( ts_node_type( decl ), "variable_declarator" ) )
    {
        return TSNode{};
    }
    const TSNode call = fieldChild( decl, NodeField::Value );
    const TSNode fn   = ts_node_is_null( call ) ? call : fieldChild( call, NodeField::Function );
    if( ts_node_is_null( fn ) || !kindIs( ts_node_type( fn ), "member_expression" )
        || nodeTextOf( fieldChild( fn, NodeField::Property ), src ) != "extend" )
    {
        return TSNode{};
    }
    const TSNode args = fieldChild( call, NodeField::Arguments );
    if( ts_node_is_null( args ) || ts_node_named_child_count( args ) == 0 )
    {
        return TSNode{};
    }
    const TSNode           first = ts_node_named_child( args, 0 );
    const std::string_view lit   = nodeTextOf( first, src );
    if( !kindIs( ts_node_type( first ), "string" ) || lit.size() < 2 || lit.substr( 1, lit.size() - 2 ) != nodeTextOf( nameNode, src ) )
    {
        return TSNode{};
    }
    const TSNode recv = fieldChild( fn, NodeField::Object );
    if( ts_node_is_null( recv ) || !( kindIs( ts_node_type( recv ), "identifier" ) || kindIs( ts_node_type( recv ), "member_expression" ) ) )
    {
        return TSNode{};
    }
    return recv;
}

// lane lego-transitive fix 1 (M2, orchestrator ruling 2): the shape above is not yet a class. The `debug` package's sub-logger
// `const error = log.extend('error')` has it exactly — a string literal spelling the declared name — and so does an object
// merge that happens to pass a matching string. A factory MAKES a class only when the parser shows one: the
// factory is handed a class BODY (an object literal holding a method, jsFactoryHasClassBody), or its
// receiver is an identifier that the file's own lexical lookup (ingest_relations.h findOutward) binds to a class declaration
// (`class Node extends Obj { }`), a class expression (`const Node = class { }`), or another declarator this same rule keeps
// (`const BinOp = Node.extend('BinOp', …)` makes `const Add = BinOp.extend('Add')` a class, chained up to kExtendChainCap).
// What it does NOT read without a class body, each a stated floor (test/legotransitivecheck.sh M2): a receiver imported
// from another file (`const { Node } = require('./a')` — the index, not the parser, would have to say that `Node` is a
// class), a member chain receiver (`nodes.Node.extend('X')`), and a receiver reassigned after its declaration.
inline constexpr int kExtendChainCap = 16;   // factory-of-a-factory links the receiver rule follows (nunjucks: 2); past it, no class

// a class BODY passed to the factory: an object literal argument after the name holding at least one method
// (`Base.extend('View', { render() { … } })`, `{ init: function() { … } }`). A data object (`{ a: 1 }`, nunjucks'
// `{ fields: [ … ] }`) is not one — such a factory is a class only by its receiver.
inline bool jsFactoryHasClassBody( TSNode nameNode ) noexcept
{
    const TSNode call = fieldChild( parentOf( nameNode ), NodeField::Value );
    const TSNode args = ts_node_is_null( call ) ? call : fieldChild( call, NodeField::Arguments );
    const std::uint32_t n = ts_node_is_null( args ) ? 0u : ts_node_named_child_count( args );
    for( std::uint32_t i = 1; i < n; ++i )
    {
        const TSNode obj = ts_node_named_child( args, i );
        if( !kindIs( ts_node_type( obj ), "object" ) )
        {
            continue;
        }
        bool        method = false;
        ChildCursor cursor( obj );
        forEachNamedChild( obj, cursor.cur, [ & ]( TSNode member )
        {
            const char*  mt  = ts_node_type( member );
            const TSNode val = kindIs( mt, "pair" ) ? fieldChild( member, NodeField::Value ) : TSNode{};
            method = kindIs( mt, "method_definition" )
                  || ( !ts_node_is_null( val ) && ( kindIs( ts_node_type( val ), "function_expression" ) || kindIs( ts_node_type( val ), "function" )
                                                   || kindIs( ts_node_type( val ), "arrow_function" ) ) );
            return !method;
        } );
        if( method )
        {
            return true;
        }
    }
    return false;
}

inline bool jsClassFactoryMakesClass( TSNode nameNode, std::string_view src, int depth )
{
    const TSNode recv = jsClassFactoryReceiver( nameNode, src );
    if( ts_node_is_null( recv ) || depth >= kExtendChainCap )
    {
        return false;
    }
    if( jsFactoryHasClassBody( nameNode ) )
    {
        return true;   // the parser shows the class itself: its body is the argument
    }
    if( !kindIs( ts_node_type( recv ), "identifier" ) )
    {
        return false;
    }
    const TSNode declarator = parentOf( nameNode );   // jsClassFactoryReceiver proved it a variable_declarator
    const TSNode statement  = parentOf( declarator );
    const BaseScopeHit hit  = findOutward( recv, statement, nodeTextOf( recv, src ), /*scopeOwner=*/false, src );
    if( hit.cut || hit.ambiguous || ts_node_is_null( hit.decl ) )
    {
        return false;
    }
    const char* kind = ts_node_type( hit.decl );
    if( kindIs( kind, "class_declaration" ) || kindIs( kind, "abstract_class_declaration" ) || kindIs( kind, "class" ) )
    {
        return true;
    }
    // a declarator: baseDeclNames answered with its NAME node, whose parent is the variable_declarator
    const TSNode boundDecl = parentOf( hit.name );
    const TSNode value     = ts_node_is_null( boundDecl ) ? boundDecl : fieldChild( boundDecl, NodeField::Value );
    if( ts_node_is_null( value ) )
    {
        return false;
    }
    if( kindIs( ts_node_type( value ), "class" ) )
    {
        return true;
    }
    return jsClassFactoryMakesClass( hit.name, src, depth + 1 );
}

// Constructor identifier of `Foo.prototype.NAME` (the object of the inner `.prototype` member).
// `String.prototype.shout` → "String"; `net.Socket.prototype.x` → "Socket". Empty if the shape
// is not a prototype member. Used as RawDef::scope so a Lit* call can bind only an extension of
// that built-in (issue #163).
inline std::string_view prototypeCtorName( TSNode nameNode, std::string_view src ) noexcept
{
    if( !isPrototypeMemberTarget( nameNode, src ) )
    {
        return {};
    }
    const TSNode member     = parentOf( nameNode );
    const TSNode protoMember = fieldChild( member, NodeField::Object );
    const TSNode ctor       = fieldChild( protoMember, NodeField::Object );
    if( ts_node_is_null( ctor ) )
    {
        return {};
    }
    const char* ct = ts_node_type( ctor );
    if( kindIs( ct, "identifier" ) )
    {
        return nodeTextOf( ctor, src );
    }
    if( kindIs( ct, "member_expression" ) )
    {
        return nodeTextOf( fieldChild( ctor, NodeField::Property ), src );
    }
    return {};
}

// Python shape round (test/pyshapecheck.sh): `NAME = value` in a class body is a definition only when
// the class IS an enum table — otherwise it is the plain data attr the tags.scm scope line keeps out
// (12 131 django sites, re-measured 2026-08-10 at @c334c1a8ff). Enum-ness is read off the base NAME
// list (the class_definition's `superclasses` argument_list): the stdlib enum family plus django's
// Choices family, which is enum.Enum-derived and carries the bulk of django's own member sites.
// A base the name does not reveal (a subclass-of-a-subclass behind an alias) stays out: base names
// are checked statically, never resolved — the gate pins that direction too.
inline bool isPyEnumMemberTarget( TSNode nameNode, std::string_view src ) noexcept
{
    const TSNode assign = parentOf( nameNode );                                    // assignment
    const TSNode stmt   = ts_node_is_null( assign ) ? assign : parentOf( assign );  // expression_statement
    const TSNode body   = ts_node_is_null( stmt )   ? stmt   : parentOf( stmt );    // block
    const TSNode cls    = ts_node_is_null( body )   ? body   : parentOf( body );    // class_definition
    if( ts_node_is_null( cls ) || !kindIs( ts_node_type( cls ), "class_definition" ) )
    {
        return false;
    }
    const TSNode bases = fieldChild( cls, NodeField::Superclasses );
    if( ts_node_is_null( bases ) )
    {
        return false;
    }
    // O(children): the superclasses argument_list owns every comment between its names — `class C( # …
    // Enum ):` measured 54x its control at 16 000 (test/childwalkscalecheck.sh, arm B28)
    bool        isEnum = false;
    ChildCursor cursor( bases );
    forEachNamedChild( bases, cursor.cur, [ & ]( TSNode base )
    {
        if( kindIs( ts_node_type( base ), "attribute" ) )                      // models.TextChoices → TextChoices
        {
            base = fieldChild( base, NodeField::Attribute );
            if( ts_node_is_null( base ) )
            {
                return true;
            }
        }
        if( !kindIs( ts_node_type( base ), "identifier" ) )
        {
            return true;
        }
        const std::string_view baseName = nodeTextOf( base, src );
        isEnum =    baseName == "Enum" || baseName == "IntEnum" || baseName == "StrEnum"
                 || baseName == "Flag" || baseName == "IntFlag" || baseName == "ReprEnum"
                 || baseName == "Choices" || baseName == "TextChoices" || baseName == "IntegerChoices";
        return !isEnum;
    } );
    return isEnum;
}
}   // namespace — ingest_names.h section of ingest.cpp

}   // namespace rw
