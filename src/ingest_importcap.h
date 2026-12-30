#pragma once
#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_importcap.h is a SECTION of src/ingest.cpp's translation unit - include it only from ingest.cpp (see the ingest-family split note there)"
#endif

// ingest_importcap.h — the C++ half of the shared import-capture vocabulary (issue #358).
//
// THE SHAPE OF THE ROUND. What every per-language import extractor did was the same three steps: find the
// directive's node, pick the one child that carries the written specifier, normalise that child's text.
// Step one is now the tags query's job — `@import.path` in queries/<lang>/tags.scm names the specifier
// node, one capture name for every language, and an UNANCHORED pattern so a directive nested in a guard
// is found without the C++ walk descending to meet it. Steps two and three are what is left here, and
// they are ONE function per DepDialect instead of one per language: the dialect is the unit at which
// "what does a written specifier mean" actually varies (a C-family `<x.h>` carries a quote-vs-angle bit,
// a TS `'./x'` carries quote delimiters, a Ruby `require_relative` carries a file-relative rule), and
// dependencyDialect already groups languages by exactly that. Dependency RESOLUTION stays in
// src/resolve.h and is untouched by this round.
//
// WHAT IS STILL IN C++, AND WHY IT CANNOT LEAVE. Tags-pass predicates did not run before #355 here (stated in
// queries/python/tags.scm, pinned by test/matchgrammarcheck.sh, and the reason `using namespace ns;` is
// gated in ingest.cpp rather than excluded by a query). So every gate that needs to READ TEXT stays in
// C++: which preprocessor directive a captured `preproc_call` argument belongs to, whether a callee is
// the bare name `require`, whether an argument is a single string literal. Those are normaliser arms, not
// extractors — one per dialect, not one per language.
//
// THE VOCABULARY IS A FAMILY. Python is the first dialect to use `@import.names` / `@import.alias`
// for bindings only, never extra dependency targets. The names remain reserved for later dialects.
// `@import.path` is the dependency-target capture, because C-family imports have no other part: `#include` names a path and nothing else — no
// alias to record, no list of imported names — and because Go's alias/dot/blank spellings ride inside the
// declaration clause its Include has always carried (see DepDialect::Go below), not in a field of their own.
// `@import.alias` is the local name an import renames a target to (`import a.b as c`, `use Foo\Bar as Baz`, `using X = Foo.Bar`).
// `@import.names` names the imported clauses of a directive (`use Foo\{A, B}`, `alias MyApp.{Bar, Baz}`).
// A query emits one names clause and its optional alias in the SAME match; the shared binds channel
// (emitCapturedImportBind, below) turns the pair into a RawBind through one normaliser arm per dialect.
// Python has the only arm today. Later dialects may need a per-directive helper for groups; a capture
// names one node, and a group is many. No unused enum arm pretends to support a dialect.
//
// SECOND MEMBER: DepDialect::Web (TypeScript, TSX, JavaScript, the .astro frontmatter that rides TypeScript).
// Its three spellings are three patterns on the SAME capture name — `import … from 'x'`, a re-export
// `export … from 'x'`, and the CommonJS / dynamic call `require('x')` / `import('x')` — and one normaliser.
// Neither `@import.alias` nor `@import.names` is used for it, for the same reason C-family has none: the
// Include record a TS/JS import produces names a MODULE and nothing else. The bound names (`import { a as b }`)
// are a different record — captureJsImportFacts' RawBinds, in src/ingest_jsimports.h — which this slice does
// not touch, so there is no current JS/TS semantics for those two names to carry yet.
//
// ORDERING. ts_query_cursor_next_match yields matches by the match's start byte, so a capture arrives in
// SOURCE order and the emitted Includes do too — the same order captureIncludes' walk produced, because
// emitCapturedImport runs straight from the capture dispatch with nothing staging it in between. The
// import-role use-site refs move into the tags pass's own window, where orderReferences re-sorts them by
// (startByte, name, role, isInherit) — a total key, so the move cannot reorder a published row.
//
// WHAT THE WALK USED TO OWN, AND DOES NOT TRAVEL WITH THE MOVE. Three things captureIncludes computed from
// its own frame are re-derived here rather than dropped: the import-container nesting bound
// (importContainerReach + the same DISCLOSE, below), the lazy bit a TS/JS require needs from `insideFn`
// (the same ancestor loop, one more bit), and Ruby's innermost-open index for the constant-receiver dedupe.
// The first two are recovered because each is one parent hop per import; the third is why Ruby cannot move
// until the emission can re-derive it from ancestry too — the tags pass never sees a walk frame.

#include "depdialect.h"   // DepDialect + dependencyDialect — the unit one normaliser is written per

namespace rw
{

namespace
{

// What importContainerReach reads off one directive's ancestry.
struct ImportReach
{
    std::uint16_t depth     = 0;       // containers above the directive, stopped at kMaxImportContainerDepth + 1
    bool          reachable = true;    // every node between the file root and the directive is an import container
    bool          insideFn  = false;   // some such container is a function body (kJsFunctionContainers): TS/JS lazy bit
};

// The import-container REACH of a captured directive, its DEPTH and its function-body bit — the walk's own
// rules, re-derived from the captured node because the walk no longer runs for this language.
//
// REACH. captureIncludes seeded the frame stack with root's DIRECT children and then entered only
// `isImportContainer` nodes, so a directive was reachable exactly when every node between the file root
// and it was an import container. A flat tags query has no such notion: `(preproc_include path: (_)
// @import.path)` is unanchored and matches at any depth. Without this test the round would WIDEN the
// C-family graph by 10 edges on the maintainer's probe tree — `extern "C" { #include "n.h" }` (the
// standard C-header idiom), `namespace ns { #include "d.inc" }`, an `#include` inside a function body
// (the X-macro `.def` pattern), and an include under an ERROR node in a header whose guard arm failed
// to parse: main 17, this 27. All four are real dependencies and capturing them is arguably a FIX, which
// is exactly why it cannot ride along in this PR — #358's rule is that each slice is byte-identical.
// So reach is restored here and the widening is left as its own follow-up.
//
// The file root is deliberately NOT tested: its children are what the walk always started from, so
// `isImportContainer(root)` being false must not reject a file-scope include. The ancestors read are the
// nodes STRICTLY BETWEEN the root and the directive.
//
// ONE DESCENT FROM THE ROOT, not an upward walk. tree-sitter nodes hold no parent pointer, so every
// ts_node_parent is itself a descent from the root and walking k ancestors up costs k of them (the precedent
// and its measurement: ingest_names.h::enclosingFunctionScope — 600 nested blocks, 19.7 s upward against
// 9.4 s down). The first version of this function walked up, bounded to kMaxImportContainerDepth hops, and
// that bound capped the HOPS, not the cost: a TS/JS file of 2 000 nested `foo( "x", foo( "x", … ) )` calls
// (a hyperscript tree; every one matches the call pattern) took 152 s against 0.5 s for the walk it replaced.
// Descending once is O(depth) per directive, and what the upward loop answered is read off the same descent:
// `run` is how many container ancestors sit directly above the directive (the loop's reach before it met a
// non-container or the bound), `total` is how many ancestors there are. Reachable means the run is all of them.
// A run PAST the bound is reported by `depth` (clamped one past it), which the caller tests BEFORE `reachable`: the
// upward loop stopped at the bound without ever seeing a non-container above it, so a too-deep import is announced
// whether or not the walk would have entered it — the one LOUDER disclosure difference test/importcapcheck.sh pins.
ImportReach importContainerReach( TSNode directive, Lang lang ) noexcept
{
    const bool directiveIsNode = !ts_node_is_null( directive );   // hoisted: a promise holds no call (selfcheckcheck C)
    EXPECTS( directiveIsNode, "the directive is a node of the parsed tree: importDirectiveOf never returns null for a captured specifier" );
    std::uint32_t total = 0;
    std::uint32_t run   = 0;        // container ancestors directly above the directive (reset by a non-container)
    bool          fnInRun = false;  // some container in `run` is a function body
    TSNode        n     = ts_node_child_with_descendant( ts_tree_root_node( directive.tree ), directive );
    for( ; !ts_node_is_null( n ) && !ts_node_eq( n, directive ); n = ts_node_child_with_descendant( n, directive ) )
    {
        const char* t = ts_node_type( n );
        ++total;
        if( isImportContainer( lang, t ) )
        {
            ++run;
            // The walk's `childInsideFn = frame.insideFn || isFunctionLike( lang, t )` is sticky downward, so the
            // directive is inside a function exactly when ANY container above it is a function-body kind.
            fnInRun = fnInRun || isFunctionLike( lang, t );
        }
        else
        {
            run     = 0;
            fnInRun = false;
        }
    }
    ImportReach reach;
    if( ts_node_is_null( n ) )
    {
        reach.reachable = false;    // the descent lost the directive: read as "the walk would not have entered", a floor
        return reach;
    }
    reach.depth     = static_cast<std::uint16_t>( std::min<std::uint32_t>( run, kMaxImportContainerDepth + 1u ) );
    reach.reachable = ( run == total );
    reach.insideFn  = fnInRun;
    ENSURES( reach.depth <= kMaxImportContainerDepth + 1, "the depth is clamped one past the bound" );
    return reach;
}

// #995: a Python import that does not run when its module loads (Include::isDeferred) — one inside a function or method
// body, or in the consequence block of an `if TYPE_CHECKING:` / `if typing.TYPE_CHECKING:` (or such an `elif`). The `else:`
// arm runs, a class body runs at import time, and `try: … except ImportError:` runs, so none of those is deferred. One
// descent from the root, the importContainerReach shape (tree-sitter nodes hold no parent pointer).
bool pythonImportDeferred( TSNode directive, std::string_view src ) noexcept
{
    const auto typeCheckingArm = [ src ]( TSNode n, TSNode next )
    {
        const std::string_view cond = nodeTextOf( fieldChild( n, NodeField::Condition ), src );
        return ( cond == "TYPE_CHECKING" || cond == "typing.TYPE_CHECKING" ) && ts_node_eq( next, fieldChild( n, NodeField::Consequence ) );
    };
    for( TSNode n = ts_node_child_with_descendant( ts_tree_root_node( directive.tree ), directive ); !ts_node_is_null( n ) && !ts_node_eq( n, directive ); )
    {
        const TSNode next = ts_node_child_with_descendant( n, directive );
        const char*  t    = ts_node_type( n );
        if( kindIs( t, "function_definition" ) || ( ( kindIs( t, "if_statement" ) || kindIs( t, "elif_clause" ) ) && typeCheckingArm( n, next ) ) )
        {
            return true;
        }
        n = next;
    }
    return false;
}

// One captured `@import.path`, normalised. `text` empty is the "not an import after all" signal and the
// caller emits nothing: that is how a dropped directive reads (a floor), which is the honest direction
// for this graph — a wrong edge is worse than a missing one.
struct ImportSpec
{
    std::string text;
    bool        isAngle = false;   // CFamily: <x.h> is external (unresolvable without a build system), "x.h" is not
    bool        lazyInClosure = false;   // Web: this is a require()/import() CALL, so it is Include::isLazy iff it sits in a function body
};

// ── DepDialect::CFamily ───────────────────────────────────────────────────────────────────────────────
// `<dir/x.h>` / `"dir/x.h"` → `dir/x.h`, with the quote-vs-angle bit read from the delimiter BEFORE it
// is stripped. A spelling with no recognised opening delimiter — a macro include, `#include HEADER` —
// comes back verbatim in quote-form, which is pre-existing behaviour preserved byte-for-byte.
//
// THE ONE GATE, and it is a gate on TEXT because a predicate cannot run. Under the C and C++ grammars
// `#import` has no rule of its own, so it parses as a generic preproc_call whose `directive:` field holds
// the spelling — and so do `#pragma once`, `#error "…"`, `#warning`, and every unknown directive, all of
// which the query above captures and NONE of which is a physical dependency. Under the ObjC grammar
// `#import` IS a preproc_include and needs no gate, which is why this branch tests the node kind rather
// than the text alone. Every non-`#import` spelling is dropped: a floor, never a fabricated edge.
//
// DISCLOSED FLOOR, unchanged by this round and named here rather than left to be rediscovered:
// `#include_next "x.h"` also parses as a preproc_call, so it fails this same gate and is NOT captured —
// before and after, on main exactly as here. It is a real dependency and the fix is its own arm (a
// `#include_next` spelling admitted alongside `#import`); it is out of scope for a pure refactor.
ImportSpec normaliseCFamilyImport( TSNode directive, std::string_view raw, std::string_view src )
{
    ImportSpec out;
    if( kindIs( ts_node_type( directive ), "preproc_call" )
        && nodeFieldText( directive, NodeField::Directive, src ) != "#import" )
    {
        return out;
    }
    out.text = includePathOf( raw, out.isAngle );
    return out;
}

// ── DepDialect::Web ──────────────────────────────────────────────────────────────────────────────────
// TypeScript, TSX, JavaScript and the .astro frontmatter. Two directive shapes reach this normaliser, told
// apart by the DIRECTIVE node (the captured string's statement, or its call):
//   import_statement / export_statement — `import … from 'x'`, `import 'x'`, `import type …`, and the re-exports
//       `export * from`, `export * as n from`, `export { a as b } from`, `export type { T } from`. The grammar
//       gives all of them the same `source:` string, which is the whole capture; every other export_statement
//       has no `source:` and is not matched by the query at all.
//   call_expression — the CommonJS `require('x')` and the dynamic `import('x')`. A query cannot say "the
//       callee's TEXT is require" (tags-pass predicates did not run before #355), so the three guards that keep an ordinary
//       call out of the dependency graph stay C++: jsModuleLoadTarget (src/ingest_relations.h), UNCHANGED by
//       this round and shared with captureJsImportFacts, reads the callee text, the argument count and the
//       string. The query only says where a candidate call is; the guards say whether it is a module load.
//       Whether the hit is LAZY (written inside a function body) is the ancestry's answer, not the text's: this
//       arm only says the directive is a call (`lazyInClosure`), and emitCapturedImport ANDs it with the walk up.
// `import x = require('y')` (TS) is `import_require_clause` with its own `source:` and matches no pattern —
// the extractor never read it either, so it is still not an edge: a disclosed floor, unchanged by the round.
ImportSpec normaliseWebImport( TSNode directive, std::string_view raw, std::string_view src )
{
    ImportSpec out;
    if( kindIs( ts_node_type( directive ), "call_expression" ) )
    {
        out.text          = jsModuleLoadTarget( directive, src );
        out.lazyInClosure = !out.text.empty();   // kParserVer 72: a hit found inside a function body is LAZY (the caller knows where it sits)
        return out;
    }
    out.text = std::string( pattern::stripQuotePair( raw ) );   // the captured node is a `string`: strip the one quote pair
    return out;
}

// ── DepDialect::Go ───────────────────────────────────────────────────────────────────────────────────
// A Go import is ONE `import_declaration` — `import "fmt"`, `import f "fmt"` (aliased), `import . "x"` (dot),
// `import _ "x"` (blank), cgo's `import "C"`, or a parenthesised group of any of those — and the Include
// target it has always carried is the declaration's own CLAUSE (importClauseTarget, shared with the one
// language that still reads it from the walk), not a per-spec specifier. So the captured node is the
// declaration itself (queries/go/tags.scm: `(import_declaration) @import.path`) and the normaliser is the
// clause reader, nothing more. A GROUPED import therefore stays ONE record whose text is the whole group cut
// at 96 bytes, exactly as before: resolve.h's resolveGoImport documents that ("grouped imports collapse to
// one node upstream and are left unresolved"), and splitting a group into one record per spec would add
// edges — a behaviour change, so its own slice. The alias / dot / blank spellings are the same: they ride
// INSIDE the clause text (`f "fmt"`), which is why `@import.alias` and `@import.names` are NOT used here —
// today's Go semantics have no separate alias or names field on an Include. (The alias a Go import binds is
// a different record altogether, the ModuleAlias RawBind captureGoImportFacts writes; it is not a dependency
// edge and is left where it is.)
ImportSpec normaliseGoImport( TSNode declaration, std::string_view src )
{
    ImportSpec out;
    out.text = importClauseTarget( declaration, src );
    return out;
}

// ── DepDialect::Python ───────────────────────────────────────────────────────────────────────────────
// The capture is an import_from_statement's `module_name:` (`pkg.mod`, `.`, `..rel`), or the FIRST `name:` of an
// import_statement, which tree-sitter-python types as dotted_name OR aliased_import. For `import a.b as c` that span
// reads `a.b as c`, a module no resolver can find, so the file lost its edge in --deps, --arch, cycles and the Rule 3
// narrow (#478 gap 2). The Include target is the aliased_import's own `name:`; the alias `c` is the binds channel's
// business (pythonImportBindOf below), not the dependency record's. Every other spelling is returned as captured,
// byte for byte. A multi-clause `import a, b` still records only its first clause (the query's anchor), a disclosed floor.
ImportSpec normalisePythonImport( TSNode directive, std::string_view raw, std::string_view src )
{
    if( kindIs( ts_node_type( directive ), "import_statement" ) )
    {
        const TSNode first = fieldChild( directive, NodeField::Name );
        if( !ts_node_is_null( first ) && kindIs( ts_node_type( first ), "aliased_import" ) )
        {
            return { std::string( nodeTextOf( fieldChild( first, NodeField::Name ), src ) ) };
        }
    }
    return { std::string( raw ) };
}

// ── DepDialect::CSharp ───────────────────────────────────────────────────────────────────────────────
// The class name `using R = Lib.Real;` aliases (#488), null when the directive has no alias or aliases something else: a `global using`,
// which holds in every file of the project and not in this one alone, a generic, tuple, array, nullable or pointer type, and a name
// that starts at `global::` or an extern alias. Whether the name is a class or a namespace is not written here.
inline TSNode csharpAliasedName( TSNode directive, std::string_view src )
{
    const TSNode alias = fieldChild( directive, NodeField::Name );
    if( ts_node_is_null( alias ) || kindIs( ts_node_type( ts_node_child( directive, 0 ) ), "global" ) )
    {
        return TSNode{};
    }
    TSNode target = ts_node_next_named_sibling( alias );
    while( !ts_node_is_null( target ) && kindIs( ts_node_type( target ), "comment" ) )
    {
        target = ts_node_next_named_sibling( target );
    }
    const bool plain = !ts_node_is_null( target ) && ( kindIs( ts_node_type( target ), "qualified_name" ) || kindIs( ts_node_type( target ), "identifier" ) )
                    && nodeTextOf( target, src ).find_first_of( "<:" ) == std::string_view::npos;
    return plain ? target : TSNode{};
}

// The Include target of a `using`: the namespace or class it names, and for an alias the aliased name (`Lib.Real`, not `R`; #488). An
// alias csharpAliasedName refuses keeps the alias as its target, as before. Namespaces remain deferred in resolve.h.
ImportSpec normaliseCSharpImport( TSNode directive, std::string_view src )
{
    if( const TSNode aliased = csharpAliasedName( directive, src ); !ts_node_is_null( aliased ) )
    {
        return { importSpecifierText( aliased, src ) };
    }
    // Grammar-bump insurance: never taken on the pinned grammar (an alias directive has no `type` field), no arm pins it.
    if( const TSNode aliasType = fieldChild( directive, NodeField::Type ); !ts_node_is_null( aliasType ) )
    {
        return { importSpecifierText( aliasType, src ) };
    }
    // One cursor scan, including comment-heavy directives (childwalkscalecheck B16).
    const TSNode c = firstChildOfKind( directive, /*namedOnly=*/true, { "qualified_name", "identifier", "generic_name", "alias_qualified_name" } );
    return { ts_node_is_null( c ) ? std::string {} : importSpecifierText( c, src ) };
}

// ── DepDialect::Dart ─────────────────────────────────────────────────────────────────────────────────
// The capture is the URI `string_literal` of an `import` or `export` (#551), in any spelling Dart has for one literal: one quote
// or three, with or without the raw prefix `r`. Whether the URI is relative, `package:` or another scheme is resolve.h's
// resolveDartImport's business; the Include target is the URI as written. An empty URI, an interpolation or escape in a non-raw
// literal, and two adjacent literals (the quote then sits inside the text) name no file here and are not recorded.
ImportSpec normaliseDartImport( std::string_view literal )
{
    ImportSpec out;
    const bool isRaw = literal.starts_with( 'r' );
    literal.remove_prefix( isRaw ? 1 : 0 );
    const std::string_view fence = literal.substr( 0, literal.starts_with( "'''" ) || literal.starts_with( "\"\"\"" ) ? 3 : 1 );
    if( literal.size() <= 2 * fence.size() || !literal.ends_with( fence ) )
    {
        return out;
    }
    const std::string_view uri = literal.substr( fence.size(), literal.size() - 2 * fence.size() );
    if( uri.find( fence.front() ) == std::string_view::npos && ( isRaw || uri.find_first_of( "$\\" ) == std::string_view::npos ) )
    {
        out.text = std::string( uri );
    }
    return out;
}

// ── the dispatch: ONE normaliser per DepDialect ──────────────────────────────────────────────────────
// CFamily, Web, Go, Python, CSharp and Dart have moved over so far; every other arm returns an empty ImportSpec,
// which is what makes the capture INERT rather than wrong on a language whose tags.scm has not adopted
// `@import.path` yet. Each `case` is deleted as its language moves, and the compiler then names every
// other dialect still to do — the same "one language at a time" landing the issue asks for.
ImportSpec normaliseImportSpecifier( DepDialect dialect, TSNode directive, std::string_view raw, std::string_view src )
{
    switch( dialect )
    {
        case DepDialect::CFamily: return normaliseCFamilyImport( directive, raw, src );
        case DepDialect::Web:     return normaliseWebImport( directive, raw, src );
        case DepDialect::Go:      return normaliseGoImport( directive, src );
        case DepDialect::Python:  return normalisePythonImport( directive, raw, src );
        case DepDialect::CSharp:  return normaliseCSharpImport( directive, src );
        case DepDialect::Dart:    return normaliseDartImport( raw );
        default:                  return {};   // no other language captures @import.path yet
    }
}

// True for a dialect whose directives come from `@import.path` and NOT from captureIncludes' walk. The one
// place the walk is switched off (captureSideFacts) asks this, so a dialect cannot be moved in the normaliser
// above and still be walked a second time, or walked-off without a normaliser.
inline bool importsFromCapture( DepDialect dialect ) noexcept
{
    switch( dialect )   // one case per dialect normaliseImportSpecifier has an arm for
    {
        case DepDialect::CFamily:
        case DepDialect::Web:
        case DepDialect::Go:
        case DepDialect::Python:
        case DepDialect::CSharp:
        case DepDialect::Dart:
            return true;
        default:
            return false;
    }
}

// The DIRECTIVE a captured specifier belongs to — the node both records are SITED at. For a C include or a
// JS import/re-export it is the specifier's parent; for a call it is the call, one hop further, because the
// specifier sits in the call's `arguments`. A Dart URI sits four or five levels under its statement (uri, configurable_uri,
// import_specification, library_import / library_export, import_or_export): the statement is the first import_or_export above it.
TSNode importDirectiveOf( DepDialect dialect, TSNode pathNode ) noexcept
{
    if( dialect == DepDialect::Go || dialect == DepDialect::CSharp )
    {
        return pathNode;   // these captures ARE whole directives
    }
    if( dialect == DepDialect::Dart )
    {
        TSNode n = parentOf( pathNode );
        for( int hop = 0; hop < 5 && !ts_node_is_null( n ) && !kindIs( ts_node_type( n ), "import_or_export" ); ++hop )
        {
            n = parentOf( n );
        }
        return !ts_node_is_null( n ) && kindIs( ts_node_type( n ), "import_or_export" ) ? n : parentOf( pathNode );
    }
    const TSNode parent = parentOf( pathNode );
    const bool hasParent = !ts_node_is_null( parent );
    ASSUME( hasParent, "a captured specifier is a string or path token, never the file root" );
    const TSNode directive = kindIs( ts_node_type( parent ), "arguments" ) ? parentOf( parent ) : parent;
    const bool hasDirective = !ts_node_is_null( directive );
    ENSURES( hasDirective, "an `arguments` list always belongs to a call" );
    return directive;
}

// THE BINDS CHANNEL (CONTRIBUTING family 2, slice 2a). One `@import.names` clause and its optional `@import.alias`, from
// ANY language's tags query, become one RawBind here. What a written rename MEANS varies by dialect (which node is the
// directive, which name is bound, which text is the target, what importedName records), so that is one normaliser arm per
// DepDialect below, exactly as importDirectiveOf / normaliseImportSpecifier split @import.path. What does not vary is shared:
// the reach and depth bound, the statement-byte siting, the empty-name refusals and the record itself. A dialect with no arm
// emits nothing — Python's tags.scm writes these captures for imports and the TS/TSX/JS ones for RE-EXPORTS (kind ReExport, lane alias-import);
// slice 2b ports one language per PR onto this function.
struct CapturedImportBind
{
    TSNode           directive {};      // the statement both the bind and its Include are sited at
    std::string_view bound;             // the local name the directive binds
    std::string      target;            // the module (or path) the name comes from
    std::string      importedName;      // the dialect's extra bit (Python: "module", "from:<member>" or empty)
    LocalBindKind    kind = LocalBindKind::Import;   // what the record IS: an import binding, or (Web) a re-export clause
    bool             typeOnly = false;               // Web: `export type { a } from` / `export { type a } from` — binds no value
};

// Python: `import a.b` binds `a` → module a.b; `import a.b as c` binds c → module a.b; `from m import x [as y]` binds x (or y) → m.
// The query selects the clause; normalization keeps the plain-import module marker and from-import member distinction (#287), and
// `from m import x as y` with y != x records "from:x" (kPythonFromMemberMark): y alone names no member of m. A multi-clause import
// still has only its FIRST Include, but every clause binds a name; the old walk bound one only after a nonempty first target.
inline bool pythonImportBindOf( TSNode namesNode, TSNode aliasNode, std::string_view src, CapturedImportBind& out )
{
    const bool   hasAlias = !ts_node_is_null( aliasNode );
    const TSNode clause   = hasAlias ? parentOf( namesNode ) : namesNode;
    out.directive         = parentOf( clause );
    const bool   isFrom   = kindIs( ts_node_type( out.directive ), "import_from_statement" );
    const TSNode first    = fieldChild( out.directive, isFrom ? NodeField::ModuleName : NodeField::Name );
    if( nodeTextOf( first, src ).empty() )
    {
        return false;
    }
    out.bound = nodeTextOf( hasAlias ? aliasNode : namesNode, src );
    if( !isFrom && !hasAlias )
    {
        out.bound = out.bound.substr( 0, out.bound.find( '.' ) );   // `import a.b` binds `a`, not `a.b`
    }
    out.target         = importSpecifierText( isFrom ? first : namesNode, src );
    const bool renamed = isFrom && hasAlias && nodeTextOf( namesNode, src ) != out.bound;
    out.importedName   = !isFrom ? "module" : renamed ? std::string( kPythonFromMemberMark ).append( nodeTextOf( namesNode, src ) ) : std::string{};
    return true;
}

// TS-EXPORT-PINS: `node` has a `type` keyword child — `export type { a } from` (the statement) or `export { type a } from` (the specifier).
// COUPLING-NARROW-A: the grammar (tree-sitter-typescript 0.23) has no `export type * [as ns] from` (TS 5.0) and recovers it as an
// ERROR child holding the lone `type` keyword, so that child counts too.
inline bool hasDirectTypeToken( TSNode node )
{
    for( std::uint32_t i = 0; !ts_node_is_null( node ) && i < ts_node_child_count( node ); ++i )
    {
        const TSNode child = ts_node_child( node, i );
        if( kindIs( ts_node_type( child ), "type" )
            || ( ts_node_is_error( child ) && ts_node_child_count( child ) == 1 && kindIs( ts_node_type( ts_node_child( child, 0 ) ), "type" ) ) )
        {
            return true;
        }
    }
    return false;
}

// Web (lane alias-import): a RE-EXPORT — `export { a [as b] } from 'm'` (one record per specifier) and `export * from 'm'`. The
// tags query captures the specifier's `name:` (with its `alias:` when written) or, for a star, the `source:` string itself. The
// record binds no local name: var = the exported spelling ("*" for a star), typeName = the module, importedName = the name taken
// from it ("*"), kind = ReExport (model.h). `export * as ns from 'm'` (BARREL-SHORT-KEY) is a NAMESPACE re-export: var = ns,
// importedName = "*" (the whole module, published under one name). A string-named specifier (`export { "a b" as c }`,
// `export * as "a b" from`) is not an identifier and is refused here.
inline bool webReexportBindOf( TSNode namesNode, TSNode aliasNode, std::string_view src, CapturedImportBind& out )
{
    static constexpr std::string_view kStar = "*";
    const bool star      = kindIs( ts_node_type( namesNode ), "string" );
    const bool namespc   = !star && kindIs( ts_node_type( parentOf( namesNode ) ), "namespace_export" );
    out.directive        = star ? parentOf( namesNode )
                         : namespc ? parentOf( parentOf( namesNode ) )
                                   : parentOf( parentOf( parentOf( namesNode ) ) );
    if( ts_node_is_null( out.directive ) || !kindIs( ts_node_type( out.directive ), "export_statement" )   // a capture the query did not
        || ( !star && !kindIs( ts_node_type( namesNode ), "identifier" ) ) )                                // shape this way is refused
    {
        return false;
    }
    out.kind         = LocalBindKind::ReExport;
    out.bound        = star ? kStar : nodeTextOf( ts_node_is_null( aliasNode ) ? namesNode : aliasNode, src );
    out.importedName = star || namespc ? std::string( kStar ) : std::string( nodeTextOf( namesNode, src ) );
    out.target       = std::string( pattern::stripQuotePair( nodeTextOf( fieldChild( out.directive, NodeField::Source ), src ) ) );
    // TS-EXPORT-PINS: a type-only re-export is recorded with isFromAssignment, so graph.h's import pin never follows it to a value
    out.typeOnly = hasDirectTypeToken( out.directive ) || ( !star && !namespc && hasDirectTypeToken( parentOf( namesNode ) ) );
    return true;
}

// PHP (#552): `use Lib\Real as R;`, one clause of `use A\B as C, D\E as F;`, or a group's `use Lib\{Real as Q};`, whose prefix is the
// statement's own namespace name. The record binds var = the alias to typeName = the class's last segment, importedName = its full
// name without the one leading `\` PHP allows. `use function` / `use const` import no class: the keyword is the `type:` field of the
// statement, or of the clause in a mixed group, and either one refuses the clause.
inline bool phpUseAliasBindOf( TSNode namesNode, TSNode aliasNode, std::string_view src, CapturedImportBind& out )
{
    const TSNode clause = parentOf( namesNode );
    const TSNode holder = parentOf( clause );
    const bool   group  = !ts_node_is_null( holder ) && kindIs( ts_node_type( holder ), "namespace_use_group" );
    out.directive       = group ? parentOf( holder ) : holder;
    if( ts_node_is_null( out.directive ) || !kindIs( ts_node_type( out.directive ), "namespace_use_declaration" )
        || !ts_node_is_null( fieldChild( clause, NodeField::Type ) ) || !ts_node_is_null( fieldChild( out.directive, NodeField::Type ) ) )
    {
        return false;
    }
    std::string path;
    for( std::uint32_t i = 0; group && path.empty() && i < ts_node_named_child_count( out.directive ); ++i )
    {
        if( const TSNode child = ts_node_named_child( out.directive, i ); kindIs( ts_node_type( child ), "namespace_name" ) )
        {
            path.append( nodeTextOf( child, src ) ).append( 1, '\\' );
        }
    }
    path.append( nodeTextOf( namesNode, src ) );
    path.erase( 0, path.starts_with( '\\' ) ? 1 : 0 );
    const std::size_t mark = path.rfind( '\\' );
    out.bound        = nodeTextOf( aliasNode, src );
    out.target       = mark == std::string::npos ? path : path.substr( mark + 1 );   // a class of the global namespace is its own last segment
    out.importedName = std::move( path );
    out.kind         = LocalBindKind::TypeImport;
    return true;
}

// C# (#488): `using R = Lib.Real;`. The record binds var = the alias to typeName = the class's last segment, importedName = its full name,
// blanks removed. A comment inside the name refuses it.
inline bool csharpUsingAliasBindOf( TSNode namesNode, TSNode aliasNode, std::string_view src, CapturedImportBind& out )
{
    out.directive = parentOf( namesNode );
    std::string path( nodeTextOf( csharpAliasedName( out.directive, src ), src ) );
    std::erase_if( path, []( char c ) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; } );
    if( path.empty() || path.find( '/' ) != std::string::npos )
    {
        return false;
    }
    const std::size_t dot = path.rfind( '.' );
    out.bound        = nodeTextOf( aliasNode, src );
    out.target       = dot == std::string::npos ? path : path.substr( dot + 1 );   // `using R = Real;`: a class outside every namespace
    out.importedName = std::move( path );
    out.kind         = LocalBindKind::TypeImport;
    return true;
}

// the shared emitter: the dialect arm reads the clause, then reach and depth apply to bindings as to Includes (a cut or
// ERROR-wrapped import must not narrow a call), and the record is sited at the STATEMENT byte with empty spans.
void emitCapturedImportBind( TSNode namesNode, TSNode aliasNode, std::uint32_t fileId, Lang lang, std::string_view src, std::vector<RawBind>& binds )
{
    CapturedImportBind c;
    bool               read = false;
    switch( dependencyDialect( lang ) )
    {
        case DepDialect::Python: read = pythonImportBindOf( namesNode, aliasNode, src, c ); break;
        case DepDialect::Web:    read = webReexportBindOf( namesNode, aliasNode, src, c ); break;   // re-exports only (lane alias-import)
        case DepDialect::Php:    read = phpUseAliasBindOf( namesNode, aliasNode, src, c ); break;   // aliased class imports only (#552)
        case DepDialect::CSharp: read = csharpUsingAliasBindOf( namesNode, aliasNode, src, c ); break;   // aliased classes only (#488)
        default:                 break;   // no arm: this dialect's query writes no @import.names (slice 2b adds one per PR)
    }
    if( !read )
    {
        return;
    }
    const ImportReach reach = importContainerReach( c.directive, lang );
    if( reach.depth > kMaxImportContainerDepth || !reach.reachable || c.bound.empty() || c.target.empty() )
    {
        return;
    }
    RawBind b;
    b.fileId       = fileId;
    b.startByte    = ts_node_start_byte( c.directive );
    b.lang         = lang;
    b.kind         = c.kind;
    b.var.assign( c.bound );
    b.typeName     = c.target;
    b.importedName = c.importedName;
    b.isFromAssignment = c.typeOnly;
    binds.push_back( b );
}

// One captured `@import.path` → the Include record plus its ABS-3 import-role use-site ref, which is
// exactly the pair captureIncludes' `emitDirective` lambda minted for a C-family directive.
//
// IT TAKES THE CAPTURED NODE, not a (node, text) pair, because the whole shape of this file is "one node
// in, everything else derived here": the specifier's text is its own source span, and the DIRECTIVE it
// belongs to is its parent — the `#include` / `#import` statement itself. Handing the caller a `directive`
// and a `raw` string instead would push that rule out to every call site and make this function correct
// only while its callers obey an unwritten contract.
//
// The directive is also the node both records are SITED at, so an include nested inside an `#if` reports
// its own line and byte, not the guard's (captureIncludes' own rule, kept because resolve.h's Ruby
// containment reads the byte and --deps reports the line). The use-site ref's name is the importable final
// segment — `dir/x.h` → `x`, `<vector>` → `vector` — and a target with no identifier head (a relative
// `../x`) names nothing and emits no ref, since there is nothing for the resolver to key on.
//
// THE NESTING BOUND AND THE REACH, both kept deliberately. A flat tags query has no depth limit and no
// container allowlist of its own, so nothing about THIS path forces either — but the contract the walk
// carried is a real one: past kMaxImportContainerDepth a file's deeper imports are NOT captured, the file
// still indexes, and the fact is announced (test/preproccondcheck.sh's 600-deep arm pins all three), and
// an import under a non-container ancestor was NEVER captured at all. Re-deriving both from ancestry
// keeps the round a pure refactor; the widening an unanchored query would otherwise buy is real, and
// belongs in its own PR.
//
// SEVEN PARAMETERS, and that is the house shape rather than an accident. --quality-delta's `params` check
// bars 5, and this is over it; the siblings it sits between take 5 (captureBases, captureFields,
// emitCapturedImportBind above) and 9 (captureIncludes — the very function this round moved C-family OUT of),
// with the two per-file drivers at 10. Four of the seven are the sink set (includes, refs, shortfall) plus
// the file id every capture records carry. Collapsing them into a context struct would take this one call
// under the bar while leaving every sibling over it, i.e. a local abstraction that makes the family harder
// to read, not easier. The count is the convention; the bar is generic.
void emitCapturedImport( TSNode pathNode, std::uint32_t fileId, Lang lang, std::string_view src,
                         std::vector<Include>& includes, std::vector<RawRef>& refs, ExtractShortfall& shortfall )
{
    const TSNode     directive = importDirectiveOf( dependencyDialect( lang ), pathNode );
    // TEXT FIRST, ancestry second. The Web call pattern matches every bare `f( "s" … )`, so most captures here are
    // not imports at all, and the reach read below is a descent from the root — paying it to learn that `t( "key" )`
    // is not a dependency is the cost that made a 2 000-deep hyperscript tree 300x slower. Dropping a non-import
    // BEFORE the bound test also means a `#pragma once` / `foo( "x" )` under a too-deep nest no longer announces
    // "an import was cut" when none was (the walk announced on any too-deep container, import or not).
    const ImportSpec spec = normaliseImportSpecifier( dependencyDialect( lang ), directive, nodeTextOf( pathNode, src ), src );
    if( spec.text.empty() )
    {
        return;
    }
    const ImportReach reach = importContainerReach( directive, lang );
    if( reach.depth > kMaxImportContainerDepth )
    {
        DISCLOSE( shortfall, ExtractShortfall::DisclosureWhy::ImportNestingTooDeep,
                  "ingest: import-container nesting past the depth bound — deeper imports not captured" );
        return;   // the same degrade the walk performed: not captured, file still indexed
    }
    if( !reach.reachable )
    {
        return;   // a non-container ancestor the walk would never have entered — see importContainerReach
    }
    if( std::string name = importName( spec.text ); !name.empty() )
    {
        RawRef r;
        r.fileId    = fileId;
        r.startByte = ts_node_start_byte( directive );   // the DIRECTIVE, never its enclosing #if
        r.line      = ts_node_start_point( directive ).row + 1;
        r.role      = RefRole::Import;
        r.name      = name;
        refs.push_back( std::move( r ) );
    }
    // Include::isDeferred: a Python import that does not run at module load (#995), or (COUPLING-NARROW-A, kParserVer 392) a TS
    // `import type … from` / `export type … from` — the statement's own `type` keyword — which the compiler erases.
    const DepDialect dialect  = dependencyDialect( lang );
    const bool       deferred = ( dialect == DepDialect::Python && reach.depth > 0 && pythonImportDeferred( directive, src ) )
                             || ( dialect == DepDialect::Web && hasDirectTypeToken( directive ) );
    includes.push_back( { fileId, spec.isAngle, spec.lazyInClosure && reach.insideFn, false, ts_node_start_byte( directive ), false, spec.text,
                          deferred } );
}

}   // namespace

}   // namespace rw
