#pragma once
#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_rustmacroargs.h is a section of ingest.cpp; include it only there"
#endif
// ingest_rustmacroargs.h — RUST-MACRO-ARGS: the calls written inside a macro invocation's arguments.
// Gate: test/rustmacropathcheck.sh, the A arms (fixture test/rustmacropathfix/args).
//
// WHAT WAS MISSING. tree-sitter-rust reads the arguments of `name!( … )` as one opaque `token_tree`: a macro decides
// what its tokens mean, so the grammar parses none of them. The tags query therefore saw the macro and nothing inside
// it. Every call written in `assert_eq!( f(), 1 )`, `format!( "{}", g() )`, `write!( out, "{}", x.name() )` or a user
// macro's block arm (`tap_inner!( self, mut this => { this.inner.route( path ) } )`) had no reference: tests reached
// nothing through their asserts, and a method whose body is one macro had no callees.
//
// THE RE-READ (per file, pure, deterministic). After the tags pass, each macro invocation it recorded is revisited:
//   (1) its token tree, delimiters included, is parsed AS WRITTEN as one Rust statement: `( a, b )` is a tuple or a
//       parenthesized expression, `[ a, b ]` and `[ x; n ]` an array, `{ … }` a block;
//   (2) the calls are kept only when that parse holds NO error and NO missing token and is exactly that one expression.
//       The same tags query then runs over the fragment, so a call inside an argument carries the receiver, qualifier
//       and arity facts of a call written anywhere else, at its real byte and line;
//   (3) a macro invocation found inside an accepted fragment is revisited the same way (`assert!( matches!( f(), P ) )`);
//   (4) a token tree that is NOT one expression (a pattern, a `=>` arm, a DSL) emits nothing itself. Two kinds of its
//       direct pieces are tried, each by rule (1)-(2): an ARM BODY, the tokens after a top-level `=>` up to the next
//       top-level `,` or `;` (Rust's own match-arm spelling: `map_inner!( self, this => Inner { a: this.a.f() } )`,
//       `hashmap!{ "k" => make( 1 ) }`), read as one expression; and a `{ … }` group, read as a block (a macro arm's
//       body: `tap_inner!( self, mut this => { … } )`). The tokens around them (the arm's pattern, a DSL's words) are
//       never read: a list is not split at its commas, so one call-shaped word inside a DSL sentence emits nothing.
//
// WHAT IS NEVER READ. A `macro_rules!` definition (a `macro_definition` node, never an invocation: its `$x:expr`
// metavariables and transcriber are not calls of the enclosing code). The token-quoting macros (kTokenQuotingMacros):
// their arguments are code as DATA. `cfg!`, whose `any( … )` / `all( … )` / `not( … )` are predicates spelled like
// calls. For the pattern macros (kPatternArgMacros) only the first argument is an expression; the pattern after it
// (`Some( x )`, `Foo::Bar( _ )`) is spelled like a call and is not one.
//
// A MATCHER'S LITERAL WORDS ARE NOT CALLS (test/rustmacrocallcheck.sh [N] matcher_fn, [K1]). A `macro_rules!` matcher may spell
// a word as a literal token: `( matcher_fn ( $x:expr ), $f:ident ) => …` matches `wrap!( matcher_fn( 3 ), drop )`, whose tokens
// parse clean as a tuple holding the call `matcher_fn( 3 )`. That word is consumed by the matcher, never called. So when the
// invoked macro is a `macro_rules!` THIS FILE defines, a bare call (no qualifier, no receiver) whose name one of its matchers
// spells as a literal word before a `( … )` group is dropped from that invocation's own fragment (a nested invocation of
// another macro reads its own matchers). Scope, stated: the matchers are read from this file's own definitions only — the
// re-read is a per-file pass (one parse worker, no other file's tree), and a re-read reference does not record its
// invocation, so a macro defined in another file (a `#[macro_use] mod` sibling, an exported macro) is not consulted and its
// literal words stay calls. The cost of the rule is the opposite miss: an `$x:expr` argument that calls a function spelled
// like one of the macro's literal words is not read either.
//
// ITEMS (RS-MACRO-ITEMS, gate test/rustmacroitemscheck.sh). A macro invoked where an item stands (a file, a `mod`, an `impl` or a
// `trait` body) with braces, `cfg_coop! { fn poll_proceed( … ) { … } … }`, is how crates such as tokio gate whole modules on a
// feature. Its `{ … }` is first read AS ITEMS: the tokens between the braces are parsed as one Rust file and, when that parse
// holds no error and no missing token, the tags pass over it keeps its DEFINITIONS too, not only its calls, so the functions,
// types, impls and constants written there are symbols and the calls inside them have a caller. A definition with no owner
// inside the fragment takes the invocation's place: the enclosing `mod`'s or impl type's scope, and a `fn` written straight
// into an `impl` or `trait` body through the macro is that type's method; one written into a `mod` body is a `fn` of that module
// (the tags query names a `fn` written straight into a `mod` body a method: the macro's reading is the one Rust means). The same
// holds for a macro nested in the items, and for the `{ … }` groups rule (4) tries in such an invocation
// (`cfg_if! { if #[cfg( unix )] { … } else { … } }`, `cfg_metrics_variant! { stable: { … }, unstable: { … } }`), except a
// function's body (a group after a `fn` in its piece: a DSL's `fn f() -> u32 { … }`), which is read by rules (1)-(4) alone. An arm body (the tokens after a top-level `=>`, as in
// `router! { GET "/u" => { fn list() { … } } }`) is an expression, never items: it is read by rules (1)-(4) alone. A body that is
// not items (a DSL, a `static ref`) falls back to rules (1)-(4) unchanged and defines nothing, so where the items parse fails
// the rows are byte-for-byte what they were before ITEMS. Where it succeeds the fragment's relation rows (an `impl Trait for T`
// base, a field's type) are kept with its definitions, as they are for the same items written outside a macro. A
// `macro_rules!` definition is never an invocation, so its transcriber's items (`$name` templates) define nothing and make no
// edge.
//
// CFG TWINS ARE ONE DEFINITION (test/rustmacroitemscheck.sh T arms). Rust refuses two items of one name in one scope unless a
// `cfg` keeps all but one out of every build, and that is exactly the `cfg_x! { fn f … }` / `cfg_not_x! { fn f … }` pair (or a
// `#[cfg( x )] fn f` beside `cfg_not_x! { fn f }`, or a `cfg_if!`'s two arms). A definition a macro body writes under the name,
// scope and kind of one this file already defines (outside a macro, or in an earlier macro body) is that definition's twin: it
// is not added, so a call to the name stays the one resolved edge it was, never a two-way split. The first one in the file
// stands for both; the twin's calls are kept and belong to the file, as every call in a macro body did before ITEMS. Stated
// cost: two impls of one type in one file each writing a same-named method through macros (`impl Display` and `impl Debug`,
// each `fmt`) keep the first `fmt` only, which is no fewer than before ITEMS. Two plain `#[cfg]` twins written outside any
// macro are untouched: they are two definitions in the index as before.
//
// HONESTY. A re-read reference is an ordinary Call or Macro reference: the resolver proves it, declines it or binds it
// by name exactly as it would outside a macro. No binding or import is taken from a fragment, and no definition outside
// ITEMS, so a `let` inside a macro block types no receiver and such a call stays declined rather than guessed. A macro can
// do anything with its tokens, which is why rule (2) demands a whole clean parse before a single call is believed. An item
// read from a macro body is indexed as written: whether the macro emits it (a `cfg_*!` gate's feature, say) is not decided.
//
// COST. Only a token tree that holds a `(` is parsed by rules (1)-(4) (no call can be written without one); an item-position
// `{ … }` body up to kMacroItemsMaxBytes is parsed as items whatever it holds. The fragment parse reads
// the source bytes in place through an included range: no copy of the file is made. A parse whose every branch holds
// an error is cancelled (macroArgParseIsHopeless), so tokens that are not Rust are not error-recovered. Nesting past kMacroArgNestingDepth
// is not followed and the file is disclosed extract-partial.

namespace rw
{
namespace
{

// How deep a re-read follows macro invocations inside macro arguments, and `{ … }` groups inside a rejected token tree.
// Each level parses a strict sub-range of the one above it, so the work on a file is at most this many times its bytes.
constexpr std::uint32_t kMacroArgNestingDepth = 16;

// ITEMS: the largest macro body (bytes between its braces) read as items. A body that is almost items but not quite (a DSL
// whose last line is not Rust) parses to its end before it fails, and rules (1)-(4) then parse it again; above this size the
// body takes rules (1)-(4) alone, as it did before ITEMS (its items stay unindexed, its calls are read as before).
constexpr std::uint32_t kMacroItemsMaxBytes = 256u * 1024u;

enum class MacroArgPolicy : std::uint8_t
{
    Whole,           // the token tree is tried as one expression
    FirstArgument,   // only the tokens before the first top-level comma are (the rest is a pattern)
    Never,           // the arguments are not code of the enclosing function
};

// Arguments are code as data: tokens to paste into another program, or to print.
inline constexpr std::array<std::string_view, 6> kTokenQuotingMacros = { "quote", "quote_spanned", "parse_quote", "parse_quote_spanned", "stringify",
                                                                         "concat_idents" };
// `cfg!( any( unix, feature = "x" ) )`: configuration predicates, spelled like calls.
inline constexpr std::array<std::string_view, 1> kPredicateMacros = { "cfg" };
// `matches!( expr, pattern )`: one expression, then a pattern (and an optional guard).
inline constexpr std::array<std::string_view, 3> kPatternArgMacros = { "matches", "assert_matches", "debug_assert_matches" };

inline MacroArgPolicy macroArgPolicy( std::string_view macroName ) noexcept
{
    const auto names = [ macroName ]( const auto& table ) { return std::find( table.begin(), table.end(), macroName ) != table.end(); };
    if( names( kTokenQuotingMacros ) || names( kPredicateMacros ) )
    {
        return MacroArgPolicy::Never;
    }
    return names( kPatternArgMacros ) ? MacroArgPolicy::FirstArgument : MacroArgPolicy::Whole;
}

// One macro invocation the tags pass recorded: where its node starts, and what its name allows.
struct MacroArgSite
{
    std::uint32_t  startByte = 0;
    MacroArgPolicy policy    = MacroArgPolicy::Whole;
};

// The bytes one fragment parse reads: [startByte, endByte) of the source, then one `;` that is not in the source.
struct MacroArgSpan
{
    std::uint32_t startByte = 0;
    std::uint32_t endByte   = 0;
    TSPoint       startPoint{};
    TSPoint       endPoint{};
};

enum class MacroArgShape : std::uint8_t
{
    DelimitedGroup,   // a whole token tree with its delimiters: must read as a tuple, parenthesized, array, unit or block expression
    Expression,       // one argument: any one expression
};

// Per-worker scratch, reused across files: the fragment parser (its included range never touches the worker's own
// parser) and the rows a fragment's tags pass writes that the re-read does not keep.
struct MacroArgScratch
{
    ParserGuard          parser;
    std::vector<RawDef>  defs;
    std::vector<RawBind> binds;
    std::vector<Include> includes;
};

// A `macro_rules!` this file defines: its name, and the words its matchers spell as literal tokens before a `( … )` group
// (views into the file's bytes and its definition rows, both alive for the whole pass).
struct MacroMatcherWords
{
    std::string_view              name;
    std::vector<std::string_view> words;
};

// ITEMS: where an item-position invocation's items stand. A definition with no owner inside its fragment takes `scope`, and
// in an `impl` or `trait` body (`memberBody`) a function there is a method.
struct MacroItemPlace
{
    std::string scope;
    bool        memberBody = false;
    bool        testScope  = false;   // the invocation stands in test code (`#[cfg(test)] mod tests { wrap! { … } }`): its items are too
};

// One file's re-read.
struct MacroArgPass
{
    MacroArgScratch&     work;
    TSQueryCursor*       cursor;
    const LangEntry&     le;
    std::uint32_t        fileId;
    std::string_view     src;
    std::vector<RawRef>& refs;
    std::vector<RawDef>& itemDefs;   // ITEMS: the definitions read from item-position macro bodies, in the order they were read
    ExtractShortfall&    shortfall;
    const MacroItemPlace* items = nullptr;   // ITEMS: non-null while an item-position invocation is re-read
    std::span<const MacroMatcherWords>        matchers{};       // this file's `macro_rules!` matcher words (fileMacroMatcherWords)
    std::span<const std::string_view>         matcherWords{};   // the invocation being re-read: its macro's literal call-shaped words
};

// What a fragment's document ends with: an expression's statement `;`, or nothing after a list of items.
enum class MacroArgEnd : std::uint8_t
{
    Statement,
    Items,
};

inline std::uint32_t macroArgEndBytes( MacroArgEnd end ) noexcept
{
    return end == MacroArgEnd::Statement ? 1u : 0u;
}

// The fragment's document: the source up to `endByte`, where the statement's `;` stands in for whatever the source
// holds there (the argument's comma, or the byte after the closing delimiter), and nothing after it. ITEMS end at
// `endByte` itself (the closing brace is not read).
struct MacroArgInput
{
    std::string_view src;
    std::uint32_t    endByte = 0;
    MacroArgEnd      end     = MacroArgEnd::Statement;
};

inline const char* readMacroArgBytes( void* payload, std::uint32_t byteIndex, TSPoint, std::uint32_t* bytesRead )
{
    const MacroArgInput& input = *static_cast<const MacroArgInput*>( payload );
    if( byteIndex < input.endByte )
    {
        *bytesRead = input.endByte - byteIndex;
        return input.src.data() + byteIndex;
    }
    *bytesRead = byteIndex == input.endByte ? macroArgEndBytes( input.end ) : 0u;
    return ";";
}

// The parser reports, every hundred steps or so, whether EVERY parse it still follows holds an error. From there the
// tree can only be one rule (2) rejects, so the parse is cancelled: a DSL body costs its first few tokens, not the
// error recovery of all of it.
inline bool macroArgParseIsHopeless( TSParseState* state )
{
    return state->has_error;
}

// Null when the fragment cannot be code (cancelled as hopeless) or the range is refused.
inline TSTree* parseMacroArgFragment( TSParser* parser, std::string_view src, const MacroArgSpan& span, MacroArgEnd end = MacroArgEnd::Statement )
{
    const std::uint32_t endBytes = macroArgEndBytes( end );
    const TSRange       range{ span.startPoint, TSPoint{ span.endPoint.row, span.endPoint.column + endBytes }, span.startByte, span.endByte + endBytes };
    if( !ts_parser_set_included_ranges( parser, &range, 1 ) )
    {
        return nullptr;
    }
    MacroArgInput payload{ src, span.endByte, end };
    TSInput       input{};
    input.payload  = &payload;
    input.read     = readMacroArgBytes;
    input.encoding = TSInputEncodingUTF8;
    TSParseOptions options{};
    options.progress_callback = macroArgParseIsHopeless;
    TSTree* tree = ts_parser_parse_with_options( parser, nullptr, input, options );
    if( tree == nullptr )
    {
        ts_parser_reset( parser );   // a cancelled parse would otherwise RESUME on the next call
    }
    return tree;
}

// Rule (2): the fragment is exactly one clean expression statement that starts where the span starts.
inline bool macroArgFragmentIsCode( TSNode root, const MacroArgSpan& span, MacroArgShape shape )
{
    if( ts_node_has_error( root ) )   // an ERROR or a MISSING token anywhere
    {
        return false;
    }
    const std::uint32_t statements = ts_node_named_child_count( root );
    if( statements == 0 || statements > 2 )
    {
        return false;
    }
    const TSNode statement = ts_node_named_child( root, 0 );
    if( !kindIs( ts_node_type( statement ), "expression_statement" ) || ts_node_start_byte( statement ) != span.startByte )
    {
        return false;
    }
    if( statements == 2 && !kindIs( ts_node_type( ts_node_named_child( root, 1 ) ), "empty_statement" ) )   // `{ … }` then the `;`
    {
        return false;
    }
    if( shape == MacroArgShape::Expression )
    {
        return true;
    }
    static constexpr std::array<std::string_view, 5> kGroupKinds = { "tuple_expression", "parenthesized_expression", "array_expression", "unit_expression",
                                                                     "block" };
    const TSNode           expression = ts_node_named_child( statement, 0 );
    const std::string_view kind       = ts_node_is_null( expression ) ? std::string_view{} : std::string_view( ts_node_type( expression ) );
    return std::find( kGroupKinds.begin(), kGroupKinds.end(), kind ) != kGroupKinds.end();
}

// A fragment that declares a type makes the tags pass's definition arm mint relation rows (a base, a member's type).
// They belong to a definition the re-read does not keep. Every other row a Rust fragment yields is a call or a macro.
inline bool isRelationRow( const RawRef& r ) noexcept
{
    return r.isInherit || r.isCompose;
}

// A bare call the invoked macro's matcher spells as a literal word: the matcher consumes the word, nothing calls it.
inline bool isMatcherLiteralCall( const RawRef& r, std::span<const std::string_view> matcherWords ) noexcept
{
    return r.role == RefRole::Call && !r.memberCall && r.qualifier.empty() && std::ranges::contains( matcherWords, std::string_view( r.name ) );
}

// The words one matcher token tree [begin, end) spells as literal tokens right before a `( … )` group. A metavariable
// (`$x`), a fragment specifier or path segment after `:`, a number and anything in a literal or comment is not one.
inline void appendMatcherLiteralCallWords( std::string_view src, std::uint32_t begin, std::uint32_t end, std::vector<std::string_view>& words )
{
    using namespace rust_transcriber_scan;
    std::uint32_t line = 0;   // skipLiteralOrComment counts newlines; no line is read here
    std::uint32_t at   = begin;
    while( at < end )
    {
        if( skipLiteralOrComment( src, at, end, line ) )
        {
            continue;
        }
        if( !namesplit::isIdentChar( src[ at ] ) || ( at > begin && namesplit::isIdentChar( src[ at - 1 ] ) ) )
        {
            ++at;
            continue;
        }
        std::uint32_t wordEnd = at;
        while( wordEnd < end && namesplit::isIdentChar( src[ wordEnd ] ) )
        {
            ++wordEnd;
        }
        std::uint32_t before = 0;
        const char    prev   = prevNonBlank( src, begin, at, before );
        const auto    next   = skipBlanks( src, wordEnd, end );
        const bool    digit  = src[ at ] >= '0' && src[ at ] <= '9';
        if( !digit && prev != '$' && prev != ':' && next < end && src[ next ] == '(' )
        {
            words.push_back( src.substr( at, wordEnd - at ) );
        }
        at = wordEnd;
    }
}

// Each rule's matcher (`macro_rule`'s left:) of `macroDef`: its literal call-shaped words.
inline void appendMacroMatcherWords( TSNode macroDef, std::string_view src, std::vector<std::string_view>& words )
{
    ChildCursor cursor( macroDef );
    forEachChild( macroDef, cursor.cur, [ & ]( TSNode rule )
    {
        const TSNode left = kindIs( ts_node_type( rule ), "macro_rule" ) ? fieldChild( rule, NodeField::Left ) : TSNode{};
        if( !ts_node_is_null( left ) && ts_node_end_byte( left ) <= src.size() )
        {
            appendMatcherLiteralCallWords( src, ts_node_start_byte( left ), ts_node_end_byte( left ), words );
        }
        return true;
    } );
}

// This file's `macro_rules!` definitions (its Macro rows `defs`, each spanning exactly its `macro_definition` node) and the
// literal call-shaped words each one's matchers spell. A definition whose matchers spell none is left out.
inline std::vector<MacroMatcherWords> fileMacroMatcherWords( TSNode root, std::string_view src, std::span<const RawDef> defs )
{
    std::vector<MacroMatcherWords> matchers;
    for( const RawDef& def : defs )
    {
        const TSNode node = def.kind == SymKind::Macro ? ts_node_descendant_for_byte_range( root, def.startByte, def.endByte ) : TSNode{};
        if( ts_node_is_null( node ) || !kindIs( ts_node_type( node ), "macro_definition" ) )
        {
            continue;
        }
        MacroMatcherWords entry{ def.name, {} };
        appendMacroMatcherWords( node, src, entry.words );
        if( !entry.words.empty() )
        {
            matchers.push_back( std::move( entry ) );
        }
    }
    return matchers;
}

// The literal call-shaped words of the macro an invocation names (its last path segment: `wrap` in `crate::wrap!( … )`)
// among this file's definitions; empty when the file defines none. A name defined twice (a fn-local macro beside a module
// one) reads the first definition's words: which scope wins at the invocation is not resolved here.
inline std::span<const std::string_view> invokedMacroMatcherWords( std::span<const MacroMatcherWords> matchers, TSNode invocation,
                                                                   std::string_view src ) noexcept
{
    TSNode path = ts_node_named_child( invocation, 0 );
    if( !ts_node_is_null( path ) && kindIs( ts_node_type( path ), "scoped_identifier" ) )
    {
        path = fieldChild( path, NodeField::Name );
    }
    const std::string_view name = ts_node_is_null( path ) ? std::string_view{} : nodeTextOf( path, src );
    for( const MacroMatcherWords& macro : matchers )
    {
        if( !name.empty() && macro.name == name )
        {
            return macro.words;
        }
    }
    return {};
}

// The macro invocations among refs[ first, end ), ordered by position. A `Never` macro is not a site at all.
inline std::vector<MacroArgSite> macroArgSitesIn( const std::vector<RawRef>& refs, std::size_t first )
{
    std::vector<MacroArgSite> sites;
    for( std::size_t index = first; index < refs.size(); ++index )
    {
        const RawRef& r = refs[ index ];
        if( r.role != RefRole::Macro )
        {
            continue;
        }
        const MacroArgPolicy policy = macroArgPolicy( std::string_view( r.name ) );
        if( policy != MacroArgPolicy::Never )
        {
            sites.push_back( { r.startByte, policy } );
        }
    }
    std::sort( sites.begin(), sites.end(), []( const MacroArgSite& a, const MacroArgSite& b ) { return a.startByte < b.startByte; } );
    return sites;
}

// Leave the current node's subtree: the next node in document order that is not inside it. False at the end of the tree.
inline bool gotoNextOutsideSubtree( TSTreeCursor& cur ) noexcept
{
    while( !ts_tree_cursor_goto_next_sibling( &cur ) )
    {
        if( !ts_tree_cursor_goto_parent( &cur ) )
        {
            return false;
        }
    }
    return true;
}

// Visit the `macro_invocation` node that starts at each site, in order. One forward walk: a subtree that ends before
// the next site is skipped whole, so the cost follows the paths to the sites, not the size of the tree.
template<class Visit>
inline void forEachMacroInvocationAt( TSNode root, const std::vector<MacroArgSite>& sites, const Visit& visit )
{
    ChildCursor   cursor( root );
    TSTreeCursor& cur  = cursor.cur;
    std::size_t   next = 0;
    bool          more = true;
    while( more && next < sites.size() )
    {
        const TSNode        node = ts_tree_cursor_current_node( &cur );
        const std::uint32_t want = sites[ next ].startByte;
        const std::uint32_t at   = ts_node_start_byte( node );
        if( at > want )
        {
            ++next;   // every node that could hold this site has been entered: no invocation node starts there
        }
        else if( at == want && kindIs( ts_node_type( node ), "macro_invocation" ) )
        {
            visit( node, sites[ next ] );
            ++next;
        }
        else if( ts_node_end_byte( node ) <= want || !ts_tree_cursor_goto_first_child( &cur ) )
        {
            more = gotoNextOutsideSubtree( cur );
        }
    }
}

inline MacroArgSpan macroArgSpanOf( TSNode tokenTree ) noexcept
{
    return { ts_node_start_byte( tokenTree ), ts_node_end_byte( tokenTree ), ts_node_start_point( tokenTree ), ts_node_end_point( tokenTree ) };
}

// No call is written without a `(` after the opening delimiter.
inline bool macroArgHoldsCallShape( std::string_view src, const MacroArgSpan& span ) noexcept
{
    if( span.endByte > src.size() || span.endByte < span.startByte + 2u )
    {
        return false;
    }
    return src.substr( span.startByte + 1u, span.endByte - span.startByte - 2u ).find( '(' ) != std::string_view::npos;
}

inline void discloseMacroArgNesting( MacroArgPass& pass )
{
    DISCLOSE( pass.shortfall, ExtractShortfall::DisclosureWhy::MacroArgsNestedTooDeep,
              "ingest: Rust macro arguments nested past the re-read's depth bound — the deeper calls are not captured (--skipped why=extract-partial)" );
}

void rereadMacroInvocation( MacroArgPass& pass, TSNode invocation, MacroArgPolicy policy, std::uint32_t depth );

// ITEMS: a definition read from a macro body takes the invocation's place when nothing inside the fragment owns it.
inline void placeMacroItem( RawDef& def, const MacroItemPlace& place )
{
    def.testScope = std::max( def.testScope, std::uint8_t( place.testScope ) );
    if( !def.scope.empty() )
    {
        return;
    }
    def.scope = place.scope;
    if( place.memberBody && def.kind == SymKind::Function && def.fnScopeEnd == 0 )
    {
        def.kind = SymKind::Method;   // a `fn` the macro writes into an impl or trait body, as the query names one written there
    }
}

// The tags pass over an accepted fragment: its calls are kept (and, for ITEMS, its definitions and the relation rows they mint),
// then each macro invocation it holds is re-read in turn.
inline void captureMacroFragment( MacroArgPass& pass, TSNode root, std::uint32_t depth, MacroArgEnd end )
{
    const std::size_t firstRef = pass.refs.size();
    pass.work.defs.clear();
    pass.work.binds.clear();
    pass.work.includes.clear();
    ExtractShortfall                    fragmentShortfall;   // the fragment's tags pass has nothing of its own to disclose: the query ran for this file already
    const std::vector<PreprocDeadRange> noDeadRanges;
    captureTagsFacts( pass.cursor, pass.le, pass.fileId, pass.src, root, pass.work.defs, pass.refs, pass.work.binds, pass.work.includes, noDeadRanges,
                      fragmentShortfall );
    const bool items = end == MacroArgEnd::Items && pass.items != nullptr;
    if( !items )
    {
        pass.refs.erase( std::remove_if( pass.refs.begin() + std::ptrdiff_t( firstRef ), pass.refs.end(), isRelationRow ), pass.refs.end() );
    }
    pass.refs.erase( std::remove_if( pass.refs.begin() + std::ptrdiff_t( firstRef ), pass.refs.end(),
                                     [ & ]( const RawRef& r ) { return isMatcherLiteralCall( r, pass.matcherWords ); } ),
                     pass.refs.end() );
    if( items )
    {
        for( RawDef& def : pass.work.defs )
        {
            placeMacroItem( def, *pass.items );
            pass.itemDefs.push_back( std::move( def ) );
        }
        pass.work.defs.clear();   // the nested re-reads below reuse the scratch
    }
    const std::vector<MacroArgSite> nested = macroArgSitesIn( pass.refs, firstRef );
    forEachMacroInvocationAt( root, nested, [ & ]( TSNode invocation, const MacroArgSite& site )
    {
        rereadMacroInvocation( pass, invocation, site.policy, depth + 1u );
    } );
}

// Rules (1)-(3) for one span. True when the span was accepted as code (its calls are in pass.refs).
inline bool rereadMacroArgSpan( MacroArgPass& pass, const MacroArgSpan& span, MacroArgShape shape, std::uint32_t depth )
{
    TreeGuard fragment( parseMacroArgFragment( pass.work.parser.p, pass.src, span ) );
    if( fragment.get() == nullptr )
    {
        return false;
    }
    const TSNode root = ts_tree_root_node( fragment.get() );
    if( !macroArgFragmentIsCode( root, span, shape ) )
    {
        return false;
    }
    captureMacroFragment( pass, root, depth, MacroArgEnd::Statement );
    return true;
}

// ITEMS: a clean Rust file may still hold statements, which no item position takes: `wrap! { { fn ghost() {} } }` parses as an
// expression_statement around a block. Such a fragment is not items (the expression reread keeps its calls, not its definitions);
// a macro invocation written as a statement (`m!( … );`) is an item.
inline bool macroItemsHoldExpression( TSNode root ) noexcept
{
    bool        expression = false;
    ChildCursor cursor( root );
    forEachChild( root, cursor.cur, [ & ]( TSNode child )
    {
        const TSNode only = ts_node_named_child_count( child ) == 1 ? ts_node_named_child( child, 0 ) : TSNode{};
        expression        = kindIs( ts_node_type( child ), "expression_statement" ) && ( ts_node_is_null( only ) || !kindIs( ts_node_type( only ), "macro_invocation" ) );
        return !expression;
    } );
    return expression;
}

// ITEMS: a `{ … }` group of an item-position invocation, its tokens between the braces read as one Rust file. True when that
// parse holds no error and no missing token (its definitions are in pass.itemDefs, its calls in pass.refs).
inline bool rereadMacroItems( MacroArgPass& pass, const MacroArgSpan& group, std::uint32_t depth )
{
    if( group.endByte < group.startByte + 3u || group.endPoint.column == 0   // `{}`: no items; a closing brace always ends past column 0
     || group.endByte - group.startByte - 2u > kMacroItemsMaxBytes )
    {
        return false;
    }
    const MacroArgSpan inner{ group.startByte + 1u, group.endByte - 1u, TSPoint{ group.startPoint.row, group.startPoint.column + 1u },
                              TSPoint{ group.endPoint.row, group.endPoint.column - 1u } };
    TreeGuard fragment( parseMacroArgFragment( pass.work.parser.p, pass.src, inner, MacroArgEnd::Items ) );
    if( fragment.get() == nullptr )
    {
        return false;
    }
    const TSNode root = ts_tree_root_node( fragment.get() );
    if( ts_node_has_error( root ) || ts_node_named_child_count( root ) == 0 || macroItemsHoldExpression( root ) )
    {
        return false;
    }
    captureMacroFragment( pass, root, depth, MacroArgEnd::Items );
    return true;
}

// ITEMS: where an invocation's items would stand, or nothing when it is not at item position. A file's top level (depth 0) is
// the crate scope; the top level of an ITEMS fragment is the place of the invocation it was read from (`outer`); a `mod` body is
// that module's, an `impl` or `trait` body that type's. A statement inside a function body, an argument or an `extern` block is
// not an item position.
inline std::optional<MacroItemPlace> macroItemPlaceOf( TSNode invocation, const MacroItemPlace* outer, std::uint32_t depth, std::string_view src )
{
    const TSNode parent = ts_node_parent( invocation );
    if( ts_node_is_null( parent ) )
    {
        return std::nullopt;
    }
    if( kindIs( ts_node_type( parent ), "source_file" ) )
    {
        if( depth == 0 )
        {
            return MacroItemPlace{};
        }
        return outer != nullptr ? std::optional<MacroItemPlace>( *outer ) : std::nullopt;
    }
    const TSNode owner = kindIs( ts_node_type( parent ), "declaration_list" ) ? ts_node_parent( parent ) : TSNode{};
    if( ts_node_is_null( owner ) )
    {
        return std::nullopt;
    }
    const char* kind     = ts_node_type( owner );
    const bool  isImpl   = kindIs( kind, "impl_item" );
    const bool  isMember = isImpl || kindIs( kind, "trait_item" );
    if( !isMember && !kindIs( kind, "mod_item" ) )
    {
        return std::nullopt;
    }
    const TSNode name = fieldChild( owner, isImpl ? NodeField::Type : NodeField::Name );
    return MacroItemPlace{ ts_node_is_null( name ) ? std::string{} : rustPathSegment( nodeTextOf( name, src ) ), isMember };
}

void rereadMacroArgGroup( MacroArgPass& pass, TSNode tokenTree, std::uint32_t depth );

inline bool isMacroArgBlockGroup( TSNode node, std::string_view src ) noexcept
{
    return kindIs( ts_node_type( node ), "token_tree" ) && src[ ts_node_start_byte( node ) ] == '{';
}

// ITEMS: while a group that is not at item position is re-read (an arm body, a DSL's function body), the invocation's item place
// is set aside.
class MacroItemsOffScope
{
public:
    explicit MacroItemsOffScope( MacroArgPass& pass ) noexcept : pass_( pass ), items_( pass.items ) { pass.items = nullptr; }
    ~MacroItemsOffScope() { pass_.items = items_; }
    MacroItemsOffScope( const MacroItemsOffScope& )            = delete;
    MacroItemsOffScope& operator=( const MacroItemsOffScope& ) = delete;

private:
    MacroArgPass&         pass_;
    const MacroItemPlace* items_;
};

// ITEMS: a rule-(4) `{ … }` group is a function's body, not items, when a `fn` stands between it and the previous `{ … }` group
// of its piece (a DSL's `fn f0( x: u32 ) -> u32 { … }`). Every other group may hold items: `cfg_if!`'s `#[cfg( unix )] { … }`,
// a labelled variant's `stable: { … }`, an `impl<> Waiter { … }` a generator macro rewrites.
inline bool isMacroFnBodyGroupAt( std::span<const TSNode> piece, std::size_t index, std::string_view src ) noexcept
{
    for( std::size_t at = index; at > 0; --at )
    {
        const TSNode before = piece[ at - 1 ];
        if( isMacroArgBlockGroup( before, src ) )
        {
            return false;
        }
        if( nodeTextOf( before, src ) == "fn" )
        {
            return true;
        }
    }
    return false;
}

// The `{ … }` groups among one piece of a rejected token tree's direct children, each tried as a block. A group that opens a piece
// right after a top-level `=>` (`afterArrow`) is an arm body, and one after a `fn` (isMacroFnBodyGroupAt) a function's body:
// neither is read as items.
inline void rereadMacroArgBlocks( MacroArgPass& pass, std::span<const TSNode> piece, std::uint32_t depth, bool afterArrow )
{
    for( std::size_t index = 0; index < piece.size(); ++index )
    {
        if( !isMacroArgBlockGroup( piece[ index ], pass.src ) )
        {
            continue;
        }
        if( pass.items != nullptr && ( ( afterArrow && index == 0 ) || isMacroFnBodyGroupAt( piece, index, pass.src ) ) )
        {
            const MacroItemsOffScope body( pass );
            rereadMacroArgGroup( pass, piece[ index ], depth );
        }
        else
        {
            rereadMacroArgGroup( pass, piece[ index ], depth );
        }
    }
}

// Rule (4) for an arm body, the direct children [first, stop): tried as one expression; when it is not one, its
// `{ … }` groups are tried as blocks.
inline void rereadMacroArm( MacroArgPass& pass, std::span<const TSNode> children, std::size_t first, std::size_t stop, std::uint32_t depth )
{
    if( first >= stop )
    {
        return;
    }
    const MacroItemsOffScope armBody( pass );
    const MacroArgSpan span{ ts_node_start_byte( children[ first ] ), ts_node_start_byte( children[ stop ] ), ts_node_start_point( children[ first ] ),
                             ts_node_start_point( children[ stop ] ) };
    const bool holdsCall = pass.src.substr( span.startByte, span.endByte - span.startByte ).find( '(' ) != std::string_view::npos;
    if( holdsCall && !rereadMacroArgSpan( pass, span, MacroArgShape::Expression, depth ) )
    {
        rereadMacroArgBlocks( pass, children.subspan( first, stop - first ), depth, false );
    }
}

// Rule (4) over a rejected token tree's direct children. A top-level `=>`, `,` or `;` (and the closing delimiter)
// ends a piece. A piece that follows a `=>` and ends at a `,`, a `;` or the closing delimiter is an arm body. In every
// other piece (an arm's pattern, or the tokens between two arrows when the arms are not separated) only the `{ … }`
// groups are tried.
inline void rereadRejectedMacroArgGroup( MacroArgPass& pass, TSNode tokenTree, std::uint32_t depth )
{
    std::vector<TSNode> children;
    ChildCursor         cursor( tokenTree );
    collectChildren( tokenTree, cursor.cur, children );
    std::size_t pieceFirst  = 1;       // [0] is the opening delimiter
    bool        isAfterArrow = false;
    for( std::size_t index = 1; index < children.size(); ++index )
    {
        const char* kind    = ts_node_type( children[ index ] );
        const bool  isArrow = kindIs( kind, "=>" );
        const bool  isStop  = index + 1 == children.size() || kindIs( kind, "," ) || kindIs( kind, ";" );
        if( !isArrow && !isStop )
        {
            continue;
        }
        if( isAfterArrow && isStop )
        {
            rereadMacroArm( pass, children, pieceFirst, index, depth );
        }
        else
        {
            rereadMacroArgBlocks( pass, std::span<const TSNode>( children ).subspan( pieceFirst, index - pieceFirst ), depth, isAfterArrow );
        }
        pieceFirst   = index + 1;
        isAfterArrow = isArrow;
    }
}

// A whole token tree: ITEMS first at item position (a `{ … }` group), then rule (1), and on rejection rule (4).
void rereadMacroArgGroup( MacroArgPass& pass, TSNode tokenTree, std::uint32_t depth )
{
    const MacroArgSpan span = macroArgSpanOf( tokenTree );
    if( pass.items != nullptr && isMacroArgBlockGroup( tokenTree, pass.src ) && rereadMacroItems( pass, span, depth ) )
    {
        return;
    }
    // the `(` filter is rule (1)'s cost gate (no call is written without one); at item position a group may hold items with no
    // `(` at all (`variants! { stable: { pub struct OnlyType; } }`), so there rule (4) still runs
    const bool callShaped = macroArgHoldsCallShape( pass.src, span );
    if( ( !callShaped && pass.items == nullptr ) || ( callShaped && rereadMacroArgSpan( pass, span, MacroArgShape::DelimitedGroup, depth ) ) )
    {
        return;
    }
    if( depth >= kMacroArgNestingDepth )
    {
        discloseMacroArgNesting( pass );
        return;
    }
    rereadRejectedMacroArgGroup( pass, tokenTree, depth + 1u );
}

// A pattern macro's first argument: the tokens between the opening delimiter and the first top-level comma.
inline void rereadMacroFirstArgument( MacroArgPass& pass, TSNode tokenTree, std::uint32_t depth )
{
    TSNode      open{};
    TSNode      stop{};   // the first top-level `,`, else the closing delimiter
    ChildCursor cursor( tokenTree );
    forEachChild( tokenTree, cursor.cur, [ & ]( TSNode child )
    {
        if( ts_node_is_null( open ) )
        {
            open = child;
            return true;
        }
        stop = child;
        return !kindIs( ts_node_type( child ), "," );
    } );
    if( ts_node_is_null( stop ) || ts_node_end_byte( open ) >= ts_node_start_byte( stop ) )
    {
        return;
    }
    const MacroArgSpan span{ ts_node_end_byte( open ), ts_node_start_byte( stop ), ts_node_end_point( open ), ts_node_start_point( stop ) };
    if( pass.src.substr( span.startByte, span.endByte - span.startByte ).find( '(' ) != std::string_view::npos )
    {
        (void)rereadMacroArgSpan( pass, span, MacroArgShape::Expression, depth );
    }
}

void rereadMacroInvocation( MacroArgPass& pass, TSNode invocation, MacroArgPolicy policy, std::uint32_t depth )
{
    if( depth > kMacroArgNestingDepth )
    {
        discloseMacroArgNesting( pass );
        return;
    }
    TSNode      tokenTree{};
    ChildCursor cursor( invocation );
    forEachChild( invocation, cursor.cur, [ & ]( TSNode child )
    {
        if( kindIs( ts_node_type( child ), "token_tree" ) )
        {
            tokenTree = child;
        }
        return ts_node_is_null( tokenTree );
    } );
    if( ts_node_is_null( tokenTree ) || ts_node_end_byte( tokenTree ) > pass.src.size() )
    {
        return;
    }
    const std::span<const std::string_view> outer = pass.matcherWords;   // a nested invocation reads its own macro's matchers
    pass.matcherWords = invokedMacroMatcherWords( pass.matchers, invocation, pass.src );
    const MacroItemPlace*               outerItems = pass.items;   // a nested invocation stands in its own place
    std::optional<MacroItemPlace>       place = policy == MacroArgPolicy::Whole ? macroItemPlaceOf( invocation, outerItems, depth, pass.src ) : std::nullopt;
    if( place )
    {
        place->testScope = ( outerItems != nullptr && outerItems->testScope ) || inFileTestScope( invocation, pass.src, Lang::Rust );
    }
    pass.items = place ? &*place : nullptr;
    if( policy == MacroArgPolicy::FirstArgument )
    {
        rereadMacroFirstArgument( pass, tokenTree, depth );
    }
    else
    {
        rereadMacroArgGroup( pass, tokenTree, depth );
    }
    pass.items        = outerItems;
    pass.matcherWords = outer;
}

// The file a tags pass just read: `root` is the tree it read, `src` its bytes.
struct MacroArgFile
{
    const LangEntry& le;
    std::uint32_t    fileId;
    std::string_view src;
    TSNode           root;
    std::span<const RawDef> defs;   // the definition rows the tags pass added for this file (its `macro_rules!` matchers)
};

// The rows the re-read appends to: the calls, and (ITEMS) the definitions.
struct MacroArgRows
{
    std::vector<RawRef>& refs;
    std::vector<RawDef>& defs;
};

// CFG TWINS (header): what makes two definitions one item of the file — the name, the owner scope, the enclosing function (a
// function-local item) and the kind, where a `fn` and a method are one kind (the tags query and the macro read may name the same
// `fn` differently: a `mod` body's).
inline std::string macroItemTwinKey( const RawDef& def )
{
    const bool  callable = def.kind == SymKind::Function || def.kind == SymKind::Method;
    std::string key      = std::to_string( callable ? -1 : int( def.kind ) );
    key += '\x1f';
    key += std::to_string( def.fnScopeStart );
    key += '\x1f';
    key += def.scope;
    key += '\x1f';
    key += def.name;
    return key;
}

// CFG TWINS: drop each macro-body definition `fileDefs` (the file's own tags rows) or an earlier macro-body definition already
// defines.
inline void dropMacroItemTwins( std::span<const RawDef> fileDefs, std::vector<RawDef>& itemDefs )
{
    if( itemDefs.empty() )
    {
        return;
    }
    HashSet<std::string> defined;
    defined.reserve( fileDefs.size() + itemDefs.size() );
    for( const RawDef& def : fileDefs )
    {
        defined.insert( macroItemTwinKey( def ) );
    }
    std::erase_if( itemDefs, [ & ]( const RawDef& def ) { return !defined.insert( macroItemTwinKey( def ) ).second; } );
}

/// RUST-MACRO-ARGS, right after one file's tags pass: append the calls written inside the arguments of the macro
/// invocations that pass recorded, and (ITEMS) the definitions written in an item-position macro body to `rows.defs`. Its rows are
/// the trailing rows of `rows.refs` that carry this file's id. A language without `name!` macros costs one test; a file without
/// one, one scan of those rows.
inline void rereadMacroArguments( MacroArgScratch& work, TSQueryCursor* cursor, const MacroArgFile& file, const MacroArgRows& rows, ExtractShortfall& shortfall )
{
    std::vector<RawRef>& refs = rows.refs;
    if( !langFacts( file.le.lang ).bangMacros || cursor == nullptr )
    {
        return;
    }
    std::size_t firstRefOfFile = refs.size();
    while( firstRefOfFile > 0 && refs[ firstRefOfFile - 1 ].fileId == file.fileId )
    {
        --firstRefOfFile;
    }
    const std::vector<MacroArgSite> sites = macroArgSitesIn( refs, firstRefOfFile );
    if( sites.empty() || !ts_parser_set_language( work.parser.p, file.le.grammar() ) )
    {
        return;
    }
    std::vector<RawDef> itemDefs;   // appended to `rows.defs` only after the pass: `file.defs` and the matchers view into it
    {
        MacroArgPass pass{ work, cursor, file.le, file.fileId, file.src, refs, itemDefs, shortfall };
        const std::vector<MacroMatcherWords> matchers = fileMacroMatcherWords( file.root, file.src, file.defs );
        pass.matchers                                 = matchers;
        forEachMacroInvocationAt( file.root, sites, [ & ]( TSNode invocation, const MacroArgSite& site )
        {
            rereadMacroInvocation( pass, invocation, site.policy, 0 );
        } );
    }
    dropMacroItemTwins( file.defs, itemDefs );
    rows.defs.insert( rows.defs.end(), std::make_move_iterator( itemDefs.begin() ), std::make_move_iterator( itemDefs.end() ) );
}

}   // namespace
}   // namespace rw
