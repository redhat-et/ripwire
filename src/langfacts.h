#pragma once
// langfacts.h — the per-language FACTS table (the "6c" step of the language-specific layer): one row per `Lang`, one column
// per fact that shared code reads about a language, instead of a `== Lang::X` compare at the point of use.
//
// WHY A TABLE. A shared file that says `if( r.lang == Lang::Ruby )` hides the reason (what does Ruby have that the others do not?)
// and hides the next language that has it. A column is named for its REASON, reads down the table beside every other language,
// and a new language is one more row instead of an edit at every site. CONTRIBUTING's rule applies: a new `== Lang::X` in a shared
// file is a red flag, and test/langidentitycheck.sh's ratchet counts them.
//
// THE RULES.
//   * A column is a fact about a language, decided per language: a bool, an enum or a small list. Never a function.
//   * A column is named for its reason (`overloadSignatures`), never for a language (`isTypeScript`) or a family (`isCFamily`).
//   * An OPTIONAL column defaults to the conservative answer: `false` = "the shared path", so a new language that says nothing
//     gets the behaviour every other language without the fact gets.
//   * A REQUIRED column is typed `Must<T>`: it has no default constructor, so a row that leaves it out of its designated
//     initializer does not compile. Today only the row's own key (`lang`) is required; a column every new language must decide
//     (and cannot sensibly default) is declared `Must<...>` the day it is added.
//   * The table is `std::array<LangFacts, kLangCount>`: a missing row is a compile error (the unwritten element has no `lang`),
//     and `firstMisorderedRow` proves each row sits at its own `Lang` index, so langFacts(l) is one load.
//   * Reading a language past the enum (a corrupt cache byte) answers the all-default row, like the other enum-indexed tables.
//
// WHAT IS NOT HERE. Hooks (an algorithm that differs over the tree or the graph) and family-owned sparse rows live beside their
// shared handler (reports/lang-specific-layer.md §2); this header holds only the values. It includes nothing but lang.h (and
// infra/enumcount.h), so model.h can include it and read a column itself; both translation units (ingest.cpp and main.cpp) read it
// through model.h. THE DIRECTION: lang.h <- langfacts.h <- model.h <- everything else. This header must never include model.h
// (test/langidentitycheck.sh's "include direction" arm fails if it does).

#include "infra/enumcount.h"   // rw::enumTableAt — the enum-indexed table read behind langFacts( l )
#include "lang.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace rw
{

/// A required column of a LangFacts row: no default constructor, so a designated initializer that omits it fails to compile.
template<class T>
struct Must
{
    T value;
    constexpr Must( T v ) noexcept : value( v ) {}   // implicit on purpose: `.lang = Lang::Cpp` spells the row's key
    constexpr operator T() const noexcept { return value; }
};

/// Lane qn-input: how a WRITTEN seed prefix names this language's module (graph.h resolveAllByWrittenSpelling). FilePath: the
/// prefix's head names directories or the file stem of the definition's path, verbatim (`-` read as `_`), and the module — the
/// one-entity identity — is the file. PackageDir: the same reading, but the module is the directory (Go: a package is its
/// directory, so build-tag twins are one entity). ConstantPath: FilePath, and a CamelCase segment also reads as its snake_case
/// file or directory name (Ruby's loader convention: `Shop::Cart` in shop/cart.rb). SourceChain: no path is read; the
/// definition's enclosing namespaces and classes plus its written qualifier, off the source, are the module (C, C++). DirsOnly:
/// FilePath without the stem — a file is not a namespace (Swift, Kotlin, Java, C#: `Foo.bar` never names a top-level `bar` in Foo.swift).
enum class WrittenModuleRule : std::uint8_t
{
    FilePath,
    PackageDir,
    ConstantPath,
    SourceChain,
    DirsOnly,
};

/// Lane std-namesake (STD-RECEIVER-NAMESAKE): how a receiver WRITTEN as a standard type is proven, so a member call on it binds
/// no in-tree namesake (graph.h stdWrittenReceiverOf). None: the language records no such proof and its calls keep the name tier.
enum class WrittenStdReceiver : std::uint8_t
{
    None,
    RustSpine,        // the binding's written type spine, each name proven std's in the file (receiverevidence.h rustStdWrittenReceiver)
    CppStdTemplate,   // the declaration in scope written `std::NAME< … >` (externalnames.h kCppStdReceiverTypes; graph.h StdWrittenReceiverRule)
};

/// Lane fc2-lego-extparent: which of the file's own import facts can show that an extends / implements clause names a type
/// from OUTSIDE the tree (graph.h baseBoundOutsideTree), so no in-tree namesake is listed as its base. None: the language's
/// imports cannot rule one out here (a C# `using`, a Swift `import`, a C++ include: the clause keeps its by-name edge).
enum class BaseImportEvidence : std::uint8_t
{
    None,           // no import fact read
    PythonImport,   // `from ext import Base` / `import ext` + `ext.Base`: the Phase-5 import verdict ('x' = every binding outside)
    JsImport,       // `import { Base } from 'lib'` (the import tables' External outcome) / `lib.Base` (the qualifier verdict)
    RustUse,        // `use ext::Base;` whose first segment is not crate/self/super/an in-tree module (FE-A rustOutsideUse)
    JvmImport,      // `import org.ext.Base` / `extends org.ext.Base` of a package the tree does not declare
};

/// Which walker gives a definition its scope at capture (ingest_names.h defScopeOf, ingest_sidecap.h definitionScopeOf). None: no
/// walker here — C++ (an out-of-line qualifier comes first, then the shared walker), Ruby, Elixir and the JS/TS built-in prototype
/// methods keep their own arms there, and every other language records no scope. A language with a walker records an empty
/// Symbol::scope only for a definition no class, object, impl or message encloses (graph.h renamedImportPin reads that as
/// package level); without one, an empty scope says nothing (a Java method's is empty).
enum class DefScopeWalker : std::uint8_t
{
    None,
    Shared,   // Python (P2-D Rule 1: `self.m()` narrows to Class::m); Go (a method's receiver type, an interface's members)
    Rust,     // H4: `impl Widget { fn new() }` → "Widget"
    Kotlin,   // enclosing class/object/companion object; also keeps two classes' same-named methods apart under the Kotlin<->Java bridge
    Proto,    // a nested message's, enum value's or rpc's owner
    Zig,      // methods and nested types inside const-bound struct/enum/union/opaque containers (zigEnclosingScopeOf)
    SystemVerilog,   // the enclosing class/package/module/interface/program, or an out-of-body `Cls::m`'s class (svEnclosingScopeOf)
    SwiftTypes,      // #1153: a nested TYPE's immediate owner (a type, the extended type of an extension, a function), so an
                     //   `extension A.B: P` names it (graph.h siblingPathAdmits); an EXTENSION member the extended type's last segment
                     //   (audit S1: `T.m` selects it, a receiver call binds it); a type-body member records none and keeps its owner by
                     //   containment, as before (an empty scope proves no package level: Swift records no filePackage)
};

/// How a bare call written through a RENAMED import (`import a.f as g; g()`) is pinned to what it imports (graph.h, #487). None: the
/// language has no rename the resolver reads. Python: `from m import f as g`, read by pythonRenamedImportPin from the Import records.
/// DeclaredContainer: the import's path names a container the tree declares (a Kotlin `package`, a PHP `namespace`), read from the
/// TypeImport records. renamedImportCallee: renamedImportPin keeps the definitions of the member that container declares (`import
/// a.build as make`). renamedImportReceiver: renamedReceiverPin keeps the methods of the class it declares (`use Lib\Real as R`).
enum class RenamedImport : std::uint8_t
{
    None,
    Python,
    DeclaredContainer,
};

/// Lane arch-honest: can this language's files carry a file→file edge in this build? Resolved: a directive resolves to an indexed
/// file (resolve.h includeLangOf has a Step-A), so an absent edge means none was written. Unmeasured: the language has code, and no
/// sound string→file rule (a Go package path, a Java/Kotlin/C#/PHP namespace, a Swift whole-module import) or no import capture at
/// all (Dart, GDScript, Clojure), so an absent edge means nothing: its Ca/Ce/I/D/zone are unknown, not zero. NotApplicable: docs and
/// data, which the dependency verbs exclude by decision (depdialect.h dependencyDialect == None); a directory of them keeps its row.
/// Unmeasured is the default, the honest answer for a language that says nothing; test/archhonestcheck.sh (H) pins each row to the index.
/// The match-arm and case openers a language has beyond `case`/`default` labels, for the --for excerpt window that widens to the arm
/// holding a site (forliteral.h isArmHead, EXCERPT-ARM). ElseBranch: `else if (...) {` / `} else {` (the C family, Go, and the default).
/// FatArrow: Rust, C# and PHP `Pattern => {`. PythonElif: `elif` / `else:`. RubyWhen: `when` / `elsif` / `else`.
enum class ArmOpeners : std::uint8_t
{
    ElseBranch,
    FatArrow,
    PythonElif,
    RubyWhen
};

enum class FileEdges : std::uint8_t
{
    Unmeasured,
    Resolved,
    NotApplicable,
};

/// Lane lego-unread-for-lang: does this build read this language's IMPLEMENTOR relation — the derived → base
/// extends/implements edges `Graph::implementors` is built from? Read: the extractor has a rule for it (an explicit
/// base clause whose kind chain captureBases walks, src/ingest_relations.h; the Rust `impl Trait for T` pass; the
/// Ruby mixin capture), so an empty implementor list means none was WRITTEN. Unread: there is no such rule, either
/// because the language states conformance structurally and writes no clause at all (Go: a type implements an
/// interface by owning its method set) or because its clause is not in that chain (ObjC `@interface D : Base`,
/// GDScript `extends Base`, Clojure `defrecord .. Protocol`, C's vtable-struct idiom), so an empty list means
/// NOTHING WAS LOOKED AT. `--lego=TYPE` then omits implementors= and discloses implementors_unread_for_lang=
/// (serialize.h legoImplementorsUnreadAttr): unknown, not zero — the reading FileEdges::Unmeasured already carries
/// for an absent file edge. Unread is the DEFAULT, the honest answer for a language that says nothing, and
/// test/legounreadlangcheck.sh (D) pins every row to the index in BOTH directions.
enum class ImplementorEdges : std::uint8_t
{
    Unread,
    Read,
};

/// What proves a call Rule 3 narrowed (LangFacts::rule3NameProof): nothing (Rule 3 decides), a Rust `use` or module qualifier, a Python import binding.
enum class Rule3NameProof : std::uint8_t { None, RustUse, PythonImport };

/// How the language's own test runner finds the tests it calls (LangFacts::testRunnerEntry; quality.h testRunnerInvokedSymbol): no rule,
/// Go's `go test` naming (Test*/Benchmark*/Example*/Fuzz* in a `_test.go` file), Rust's test attribute (the in-file testScope bit),
/// or Zig's `test` declarations (`testScope` + `"test"` / `"test ..."` Function).
enum class TestRunnerEntry : std::uint8_t { None, GoTestName, RustTestAttr, ZigTestDecl };

/// How a member variable is declared, read lexically where the index extracts no field (LangFacts::memberDecl; fielduses.h
/// memberDeclShaped): the name first, then `:` / `=` / `;` (TS, Rust, Swift, Kotlin …); Go's name then its type; or the
/// C-family type first (`Type name;`), Java, C# and Dart. None: the language declares no member lexically (Ruby: instance
/// variables are `@ivar`s and the attr_* family is indexed as Var defs), so a class-body `has_many :posts` is a call, not a field.
enum class MemberDecl : std::uint8_t { NameFirst, NameThenType, TypeFirst, None };

/// DEFS-DECL-TYPED (defsdecl.h): where a declaration writes its type, read lexically from the declaration head. TypeFirst: the type
/// before the declarator, which a `,` `)` `=` `;` `[` or the end follows (C, C++, Java, C# and the default). NameColonType: `name: T`
/// (Rust, TypeScript). PythonAnnotation: `name: T` / `-> T` / `[T]` / `| T` only, and a head's block colon is punctuation.
/// Unwritten: the declarator is `name:` shaped but the source writes no type outside a class head (JavaScript). NameThenType: Go's
/// `name T` / `name *T` / `name []T`.
enum class DeclTypeSpelling : std::uint8_t { TypeFirst, NameColonType, PythonAnnotation, Unwritten, NameThenType };

/// --quality-delta defect-shape: the scanner a language's files go through (quality.h defectSitesOf; cFamilyDefectTables reads the
/// two C-family ones for unhandled-arm's enums and count-drift's name sets). Markdown has the count-drift facet only. None: the
/// language has no defect-shape sites.
enum class DefectScan : std::uint8_t { None, Cpp, C, Python, Bash, Markdown };
/// Which parameter-list reader --edit-check uses to give a definition its accepted arity RANGE (editcheckarity.h): C reads `(void)`,
/// a `...` tail and a prototype-less `()`; C++ defaults and packs; Rust a `self` receiver; Go `a, b int` grouping, a `...T` tail and
/// `<-` channel types. None keeps ingest's call-comparable arity (Symbol::arityExact) as the whole answer.
enum class ArityReader : std::uint8_t { None, C, Cpp, Rust, Go };

/// QSUBJECT (questionsubject.h): the import statement a question may quote in backticks to say what it asks about, read as the
/// imported names with the module as their scope: PythonFrom `from M import a, b`, EsNamed `import { a } from 'M'`, RustUse
/// `use m::{a, b}` / `use m::a`. None: no import form of this language is read.
enum class SubjectImportForm : std::uint8_t { None, PythonFrom, EsNamed, RustUse };
/// QSUBJECT: how a backticked span spells an annotation, read as the annotation's name: AtSigil `@cached` (a decorator, an
/// annotation, a Ruby instance variable, an Elixir module attribute), HashBracket `#[derive]` (a Rust or PHP attribute).
enum class SubjectAttributeForm : std::uint8_t { None, AtSigil, HashBracket };
/// WRAPPER-FAMILY (cloneidiom.h): how a line above a definition marks it for a registry or framework — a decorator, an annotation,
/// an attribute or a registration macro. AtSigil `@mcp.tool()` / `@GetMapping("/x")` / `@Get()`, HashBracket `#[tool]` (Rust, PHP 8),
/// Bracket `[HttpGet]` (C#), CapsMacro an all-caps macro call alone on its line (`UFUNCTION(BlueprintCallable)`, C/C++/ObjC).
/// None: the language has no such marker (Ruby's `@x` is an instance variable, Elixir's `@doc` a module attribute).
enum class DecoratorForm : std::uint8_t { None, AtSigil, HashBracket, Bracket, CapsMacro };
/// VERBOSITY-DOCSTRINGS (quality.h codeLinesInBody): a documentation block whose lines the line-comment markers alone do not reach.
/// RubyBeginEnd `=begin`..`=end` at column 0; LuaLongComment `--[[`..`]]` (and `--[==[`..`]==]`); ElixirDocAttribute an
/// `@moduledoc` / `@doc` / `@typedoc` line and the heredoc it opens; ClojureDocString the string after a `(defn name` head line.
/// Python's docstring is LangFacts::leadingDocstring, the C family's `///`, `//!` and `/** */` are comments already.
enum class DocBlockForm : std::uint8_t { None, RubyBeginEnd, LuaLongComment, ElixirDocAttribute, ClojureDocString };

/// ASSERTED (lane asserted-signal, LangFacts::assertionCalls): one spelling of an assertion call in a test framework. `name` is the
/// callee as written (a Reference's calleeName), matched whole or, with `prefix`, as its start (`assert` covers `assertEqual`,
/// `assert_eq!`, Elixir's `assert/1`). `receiver`, when set, is the written receiver the call must sit on (`assert` in Go's
/// `assert.Equal( t, … )`, `Assert` in C#'s `Assert.Equal( … )`), and an empty `name` beside it takes any member of that receiver.
struct AssertionCall
{
    std::string_view name;
    bool             prefix   = false;
    std::string_view receiver = {};

    constexpr bool matches( std::string_view callee, std::string_view written ) const noexcept
    {
        if( !receiver.empty() && written != receiver )
        {
            return false;
        }
        return name.empty() ? !receiver.empty() : prefix ? callee.starts_with( name ) : callee == name;
    }
};

/// How a language quotes an identifier that its plain spelling cannot carry (LangFacts::quotedIdentifiers). ZigAt: `@"..."`.
enum class QuotedIdentifier : std::uint8_t { None, ZigAt };

/// #404: which type definitions' --lego method contract (<m>) is read off the method symbols inside the type's own body
/// (serialize.h legoMethodContractSound). None keeps the rows suppressed and the named verb says so (caveat=).
enum class LegoContract : std::uint8_t
{
    None,             // members are not methods scoped to the type: TS/Java/Rust's span scan read the declaration line itself
    EveryType,        // C++, Objective-C: a class's or interface's methods are declared in its body, each scoped to it
    InterfacesOnly,   // Go: an interface's method_elem rows sit in its body; a struct's methods are declared by receiver outside it
};

/// The PUBLIC API surface: how a definition says code outside its package may use it. publicapi.h reads it, once for every language,
/// for --quality-delta's api-surface kind and the --for unused table. The shapes are few, and a language is a row of words over them.
enum class ApiMark : std::uint8_t
{
    Unread,        // not read: api-surface makes no row for the language and names it on the root when a change touches it (api-unread=)
    None,          // the language has no public surface to read: a shell function is no interface
    HeaderFile,    // C, C++, Objective-C: a definition in a header (`headers`) is the surface by convention; `words` mark an entry point
    Keyword,       // a word before the name opts in (`pub`, `public`, `export`); without one a definition is not public
    Default,       // public unless a word or the name prefix opts out (Kotlin, Python)
    CapitalName,   // Go: an exported identifier opens with an upper-case letter, wherever it is declared
};

/// One language's row of the surface (LangFacts::api). Every list is matched as whole whitespace-separated words on the text between
/// the start of the definition's line (or the last `{`, `}` or `;` before its name) and its name; a parenthesized group joins its word
/// (`pub(crate)`). An entry ending in `(` matches every word it starts (`pub(` is `pub(crate)`, `pub(super)` and `pub(in …)`).
struct ApiSurface
{
    ApiMark                           mark              = ApiMark::Unread;
    std::span<const std::string_view> words             = {};   // Keyword: opt in. HeaderFile: an entry point, in `wordFiles` only
    std::span<const std::string_view> privateWords      = {};   // opt out; wins over every other word
    std::span<const std::string_view> packageWords      = {};   // visible across the package, never outside it (`pub(crate)`, `internal`)
    std::string_view                  privateNamePrefix = {};   // Python `_`, JS `#`; a name that also closes with it doubled (`__init__`) is protocol
    bool                              membersByOwner    = false; // TS/JS: a member with no word of its own is public when its class is
    std::string_view                  nameList          = {};   // Python `__all__`: a module-level literal list of names replaces the name rule
    std::string_view                  declarationFiles  = {};   // TS `.d.ts`: every top-level declaration in such a file is the surface
    std::span<const std::string_view> headers           = {};   // HeaderFile: the header extensions
    std::span<const std::string_view> wordFiles         = {};   // HeaderFile: the extensions `words` are read in (Metal's .metal)
    std::span<const std::string_view> packageDirs       = {};   // Go `internal`: a path component whose surface stays inside its parent
    std::string_view                  packageLine       = {};   // Go `package main`: a file opening with this line is a program, not a library
    std::span<const std::string_view> programFiles      = {};   // Rust `main.rs`: a file (by name) that is a program's own, not a library's
    bool                              libraryTarget     = false; // Rust: only a crate with a library target has consumers (publicapi.h hook: a manifest read)
    bool                              rowsGate          = false; // a major api-surface row gates; else sev="minor" until the language's precision is measured
    std::span<const std::string_view> privateSections   = {};   // Ruby: a line holding only one of these makes its class's later members private
    std::span<const std::string_view> publicSections    = {};   // ...until a line holding only one of these
};

/// What shared code asks about a language. Every optional column is false for a language that says nothing.
struct LangFacts
{
    Must<Lang> lang;   // the row's own key — the order check below proves row i is Lang(i)

    /// The walker that records a definition's scope (DefScopeWalker).
    DefScopeWalker defScopeWalker = DefScopeWalker::None;

    /// TypeScript: a bodyless function, or a bodyless method that is not an interface / abstract / ambient contract, is an OVERLOAD
    /// SIGNATURE: the language requires the implementation to follow it in the same declaration list, so it joins that implementation
    /// as one definition (defattrib.h). In Java, Go, Rust, Swift or C# a bodyless member is a contract and a definition of its own.
    bool overloadSignatures = false;

    /// Ruby: an instance receiver resolves through the language's own class-object lookup (the singleton / instance sides of a
    /// class, a typed or closed receiver, `self` through included modules) before the shared receiver rules (graph.h).
    bool classObjectLookup = false;

    /// Ruby: a method's ancestors include mixed-in modules, so a base-class walk climbs the mixin-aware chain rather than the
    /// declared inheritance chain (graph.h).
    bool mixinAncestry = false;

    /// A class definition reads its base-clause types as @reference.base captures in tags.scm (#446).
    /// Other languages retain the captureBases walk, as do C++ template specializations.
    bool basesAsCaptures = false;

    /// SystemVerilog: `super.m()` / `this.super.m()` is a method call opened by an implicit class handle (ingest_binds.h
    /// svSuperMethodCall), read as RecvKind::SuperObj so the resolver walks the caller class's bases only.
    bool superClassHandle = false;

    /// SystemVerilog: `typedef Base #(int) base_t;` records the type-alias record C/C++ typedefs write (ingest_relations.h
    /// svCaptureTypeAlias), so a class that `extends base_t` walks on to Base (resolve.h addTypeAliasBases) and its `super.m()`
    /// binds Base::m instead of reading the base as out of tree.
    bool typeDeclarationAliases = false;

    /// SystemVerilog: a class's `extends` base written as one of the class's own type parameters (`class C #(type T = B) extends T`)
    /// names no class, so the base capture records nothing (ingest_relations.h svBaseNamesTypeParameter) and `super.m()` there binds
    /// nothing, never an unrelated class that happens to be called T.
    bool typeParameterBaseDropped = false;

    /// SystemVerilog: a class extends at most one class (IEEE 1800 §8.13), and classes are keyed without their package, so a class
    /// name with two declared bases is two namesake classes (`pa::C extends A`, `pb::C extends B`). `super.m()` there unions the
    /// bases that define m (a split) instead of taking the first declared one, Python's MRO shortcut (resolve.h rule1BaseWalk).
    bool singleBaseClass = false;

    /// Ruby: an element access `recv[ k ]` whose receiver the shape rules cannot classify (a call result, a richer expression) is
    /// still recorded as a site on that receiver, because the typing walk may type it later (`Report.new[ :x ]`). Python and the
    /// rest record nothing for such a receiver (ingest_binds.h subscriptOperatorRef).
    bool keepsUnshapedSubscript = false;

    /// Ruby: a constant receiver is a path as written (`Outer::Cache`), kept on the site so the resolver scopes it; a name has no
    /// other spelling in the languages without constant paths (ingest_binds.h subscriptOperatorRef).
    bool constantPathReceiver = false;

    /// Elixir: `quote` bodies are inert syntax (an AST being built, not code that runs), so a call candidate inside one is a
    /// declined fact, never an edge (ingest_sidecap.h; the predicate itself lives in ingest_elixir.h).
    bool hasInertQuoteRegions = false;

    /// Not a code language — prose, configuration or data (and no recognised language at all): a bare basename with such an
    /// extension (`book.toml`, `SUMMARY.md`) named in a --for task is context, never a file anchor (mention.h isCodeExtension).
    bool notCode = false;

    /// Protocol Buffers (PROTO-INDEX): an interface-definition schema whose definitions other languages reach only through GENERATED
    /// modules, usually not in the tree. Its grammar names no `body:` field (ingest_sidecap.h reads the *_body child or the `{`), and
    /// the --for not-found ladder links a generated name to these definitions by name only (forreexport.h gen rung).
    bool generatedSchema = false;

    /// Smali: a method is keyed by its whole `Lclass;->name(args)ret` spelling (the enclosing class token, `->`, the signature),
    /// and an invoke by the same three tokens, so a definition and a call meet on one name that no other class's method of the
    /// same short name shares (ingest_smali.h smaliQualifiedMethodName / smaliCallKey; a method outside a class is not indexed).
    bool classArrowSignatureKeys = false;

    /// Smali: a method_definition names no `body:` field; its statements are the named children after its method_signature,
    /// and the first one is the body start (ingest_smali.h smaliFirstStatement). A method with none stays bodyless.
    bool statementsAfterSignature = false;

    /// Value-bound containers (`const T = struct|enum|union|opaque|error { ... };`) and test declarations whose
    /// `block` is a positional child rather than a `body:` field (ingest_sidecap.h valueBoundContainerBody): the
    /// body starts at the block or the bound container's `{`, while a bodyless `extern fn` stays bodyless.
    bool valueBoundContainers = false;

    /// A `test_declaration` formats its indexed name under the `test ` prefix (string titles strip quotes,
    /// identifier-bound tests keep their name without colliding with the tested declaration, and anonymous or
    /// empty-titled tests index as `"test"`; ingest_sidecap.h indexedNameOf).
    bool prefixedTestDecl = false;

    /// Escaped identifier syntax (Zig `@"a.b"`, `@"x<y"`) can embed `.`, `::`, or `<` inside a single identifier
    /// token; keep captured definition and reference names verbatim rather than splitting via finalSegment
    /// (ingest_crawl.h defNameFromCapture, ingest_sidecap.h referenceNameOf).
    bool verbatimIdentifierCaptures = false;

    /// SystemVerilog: no `body:` field and no braces. A module / interface / program's items follow its header, and a class's,
    /// package's, function's or task's follow the `;` ending its head (ingest_names.h svBodyStart). Without it every definition
    /// would read as bodyless (decl_only).
    bool itemsAfterHeader = false;

    /// SystemVerilog: the if node holds its else-if arms and `case_statement` is the WHOLE case, so the shared decision and
    /// nesting predicates (ingest_metrics.h isDecisionType, cc_isNestingControl) name none of the language's kinds: its whole
    /// control vocabulary is its row of the keyword channel (cc_svControlFacts).
    bool controlViaKeywordFacts = false;

    /// SystemVerilog: the function LOC bar (--quality-delta verbosity, quality.h locBarJudges) judges functions and methods
    /// only. A module, interface, program, package or class is a container whose extent is its items: an 82-line module is a
    /// small one, and judged by the function bar every real module edit gated. Elsewhere a container's extent is still judged
    /// (a C++ struct, a Python class): that wider question was left open (audit 12-28 SV-3).
    bool locBarCallablesOnly = false;

    /// Zig: `@"name"` and `name` are one identifier when `name` needs no quoting (a plain identifier that is no keyword and no
    /// primitive type), so a definition and a reference written either way are keyed by the bare spelling (ingest_crawl.h
    /// bareIdentifierKey). A name that needs the quotes (`@"a.b"`, `@"x<y"`, `@"type"`, `@"u8"`) stays verbatim.
    QuotedIdentifier quotedIdentifiers = QuotedIdentifier::None;

    /// Zig: a bare call names the nearest enclosing scope's definition (the function or container around the call, then the one
    /// around that, then the file's top level), never a sibling container's; another file's declaration is reached only through
    /// `@import` and a qualified name, or through an alias, parameter or local the file writes (`const assert = std.debug.assert;`,
    /// which the index does not record: then the by-name ladder decides as before). FE-A narrows the bare call so (graph.h
    /// FalseEdgeRules::lexicalDecide); nothing in reach and no such declaration is unresolved=, never a guess.
    bool lexicalBareCalls = false;

    /// C++: defect-shape's whole-tree input is the macro-name set, and a changed C++ file (a .h reads as C++) can only be
    /// judged against the base's whole set. A changed C or Objective-C file does not need it, by today's behaviour
    /// (verbs_quality.h; pinned by test/qddegradecheck.sh (E3)).
    bool defectShapeNeedsMacroSet = false;

    /// C, C++: a parameter is written type first and name last, and defectshape.h's C++ lexer reads the signature. The
    /// similar-argument-list signal (similarargs.h, quality.h similarRunByNode) reads these two languages only.
    bool typeFirstParameters = false;

    /// Rust: a trait's bodyless method signature is no definition the index keeps (only a bodied default is), so a trait's contract
    /// cannot be read off its members. The dispatch tier (ifacedispatch.h) takes the implementors' methods of the called name without
    /// it, and leaves a standard-member name (`clone`, `iter`: graph.h StdMemberGate) to the name tiers as before.
    bool contractSignaturesUnindexed = false;

    /// Rust: a type's methods for a trait sit in that trait's own `impl T for X` block, apart from its inherent `impl X` methods,
    /// and a call through `dyn T` / `impl T` / a `T` bound reaches only the former and T's defaults (ingest_relations.h records each
    /// trait impl block as an ImplBlock binding; ifacedispatch.h keeps the candidates inside one).
    bool traitImplBlocks = false;

    /// Swift: an implementation written beside its type (`extension Type: Protocol`, a @reference.base match with @implementor) names
    /// the type by name, and several in-tree types may carry it. true = the ONE such type the extension's own file declares is
    /// meant, and otherwise the clause lists no implementor (implementors_floor= says so). false = the lowest id stands for all
    /// of them (Rust). Read by graph.h siblingImplementorOf, among the candidates implementorWrittenPath leaves.
    bool implementorTieNeedsSameFile = false;

    /// Swift (#1153 review): the type an `extension A.B: P` extends is the one its WRITTEN path names, not every type with its last
    /// segment. A bare name takes only a top-level type, `A.B` only a B declared directly in A (Symbol::scope, DefScopeWalker::
    /// SwiftTypes; recursively for `A.B.C`), and a leading segment that names no in-tree type (`Swift.`, `Foundation.`) may be
    /// dropped only where it names a directory of the candidate's path under writtenModule (a module directory: `Kit.Widget` in
    /// Sources/Kit/; #1164 review: `extension Swift.Result: P` never lists an in-tree `enum Result`); a protocol is never
    /// the extended type. The clause keeps the path in memberVia (ingest_relations.h emitCapturedImplBase). graph.h siblingPathAdmits.
    /// false: the last segment alone (Rust `impl T for a::X`, test/chacheck.sh section 10).
    bool implementorWrittenPath = false;

    /// Go, TypeScript, JavaScript: a type conforms to an interface (TS: to any object type) by its members alone, with no clause
    /// naming it — an object literal, a structurally matching class — so an implements list is never the whole set, and one
    /// candidate is never the only implementor (ifacedispatch.h: a list of two or more is still declined, as a floor).
    bool structuralTyping = false;

    /// Go: a type implements an interface by its METHOD SET alone, and the set is closed under the language's rules (a type's own
    /// methods, those its embedded fields promote, an embedded interface's), so a call on a receiver typed as an in-tree interface
    /// reaches the interface's method and the same-named method of every in-tree type whose method set holds the interface's
    /// methods by name and signature (gomethodset.h GoMethodSets): each one an edge. TypeScript types structurally too, but an
    /// object literal conforms unnamed, so its list stays a floor and declines.
    bool methodSetDispatch = false;

    /// Go: an embedded type promotes its methods into the embedder by NAME, and a name other packages share is settled to the
    /// classes the embeds name (receiverevidence.h settleGoEmbeds, embedHome), so a base walk from a class of this language
    /// collects those classes' members and never a namesake's.
    bool embedPromotion = false;

    /// Java: a lambda or a method reference implements any interface with exactly one abstract method, with no class the index
    /// keeps, so such an interface's implementors list is open (ifacedispatch.h). Kotlin opts in per interface (`fun interface`,
    /// recorded at ingest as an anonymous implementor) and, below, through Java.
    bool samLambdas = false;

    /// Kotlin: a Java file passes a lambda to ANY Kotlin interface with one abstract method (in bytecode it is a plain Java
    /// interface, `fun interface` or not), so with a samLambdas-language file in the tree such an interface's implementors list is
    /// open too (ifacedispatch.h). A Kotlin-only tree is unchanged.
    bool samFromJavaLambdas = false;

    /// Kotlin: `run`, `let`, `apply`, `also` and `with` are stdlib scope functions, and a call to one with a trailing lambda is
    /// that function, never a Java or other-language method of the same name (graph.h FE-A, kotlinScopeDecide; the call-site fact
    /// is captured in ingest_sidecap.h).
    bool trailingLambdaScopeFns = false;

    /// Python: unittest, Django and pytest call setUp, tearDown, setup_method and the other test-framework hooks themselves
    /// (quality.h pythonFrameworkInvokedSymbol).
    bool frameworkEntryHooks = false;

    /// Python: a closure inside a method can call `self.hook()` / `cls.hook()` for its host, so a receiver-bound call dispatches
    /// through the host's overrides (quality.h pythonReceiverParameters, pythonDispatchRequests). A separate fact from the hooks.
    bool closureReceiverDispatch = false;

    /// Python: a bare builtin or an import from outside the tree is bound there whatever namesake an imported file defines, so the
    /// Phase-5 external-name veto (graph.h ExternalVeto) decides a call BEFORE Rule 3 narrows it to that namesake.
    bool externalVetoBeforeRule3 = false;

    /// What proves a call Rule 3 narrowed that no receiver rule answers (RULE3-MEMBER-GUARD, graph.h): Rule 3 sees that the caller's
    /// import closure holds a file defining the name, which says nothing about what the call's own name is bound to. The written
    /// binding does. RustUse: a `use` of the name or a glob of the target's module, or a qualifier naming its module or type.
    /// PythonImport: an import binding of the name, or a star import of an indexed module. A call without it keeps the edge, hedged.
    /// None: Rule 3 keeps deciding as it did (hand samples of C, C++, TS, Go: reports/rule3-member-guard.md).
    Rule3NameProof rule3NameProof = Rule3NameProof::None;

    /// EDGE-PRELUDE-VETO: the names a bare call means in the language's prelude, bound outside the tree unless a binding of the name is
    /// written (a definition in the caller's file, or one the rule3NameProof writing proves: a Rust `use`). Such a call joins the Phase-5
    /// external-name veto beside Python's builtins and the C family's library names, BEFORE Rule 3 (graph.h preludeSite), so an
    /// associated `type Ok;` or a nested `fn drop` an imported file defines never takes `Ok(x)` / `drop(x)`. Rust only (kRustPreludeCalls).
    std::span<const std::string_view> preludeCalls = {};
    constexpr bool isPreludeCall( std::string_view name ) const noexcept { return std::ranges::contains( preludeCalls, name ); }

    /// EDGE-PRELUDE-VETO: the language invokes a macro only by a site the grammar spells as one (Rust `name!(..)`, queries/rust/tags.scm
    /// @reference.macro, role Macro), so a role Call site never binds to a macro (graph.h siteNamespaceCompatible), and a macro definition
    /// without an export attribute is textually scoped (ingest_names.h internalLinkageBit: Rust `macro_rules!` without #[macro_export]).
    /// False where a macro is called like a function (a Clojure `defmacro` invoked as `(name ..)`) and in the C family (a #define).
    bool bangMacros = false;

    /// Kotlin: an `interface` is a class_declaration like a class (queries/kotlin/tags.scm: "both land here as @definition.class"),
    /// so the symbol's kind cannot tell the two apart; shared code that needs an interface (ifacedispatch.h's lambda test) reads a
    /// class of such a language as a possible one.
    bool interfaceReadsAsClass = false;

    /// Java: the member names that never count toward an interface's single abstract method (JLS 9.8: a public method of
    /// java.lang.Object an interface redeclares, as java.util.Comparator does equals). Names only; an overload is still ignored,
    /// which can only open more lists. Empty for a language with no such rule.
    std::span<const std::string_view> samIgnoredMembers = {};

    /// Java, Kotlin: an expression can implement an interface or extend a class anonymously (`new T() { … }`, `object : T { … }`;
    /// Kotlin's `fun interface` lets a lambda do it), recorded at ingest as an ImplBlock binding with no implementor name, which
    /// opens that type's implementors list (ingest_binds.h anonymousImplementorOf).
    bool anonymousImplementors = false;

    /// Markdown: a link targets a section, so shared graph code treats this language's sections as link targets (graph.h).
    bool linkSections = false;

    /// C, C++, Objective-C: a function span the parser reports DIRECTLY inside a function's span is read as a misread (htop's
    /// `else if (…) {` inside a macro-heavy body read as a function named `if`), never a closure (src/closures.h; this fact
    /// decides only the closure relation, no symbol or edge). A lambda or a block is anonymous, and a C++ local class's
    /// methods sit inside the class's scope, not directly in the function, so neither is a closure either way.
    bool noNestedNamedFunctions = false;

    /// C++: a `using X = std::shared_ptr<I>;` / `typedef std::unique_ptr<I> X;` alias (the std smart pointers whose `->` reaches
    /// their first template argument, ingest_relations.h kStdSmartPointers) types a member written X as I for `->` alone, like a
    /// member written `std::shared_ptr<I>` itself (lane iface-peel; the alias record carries the pointee, graph.h
    /// buildFieldNarrowTables follows a bounded alias chain). A `.` call on such a member reaches the smart pointer, never I.
    bool aliasPeelsSmartPointer = false;

    /// Rust, C++: a `.` call on a local, parameter or field whose declaration is written as a standard type runs the standard
    /// library's own member, so a candidate an in-tree class owns under another name is dropped (lane std-namesake; the proof per
    /// language is WrittenStdReceiver's).
    WrittenStdReceiver writtenStdReceiver = WrittenStdReceiver::None;

    /// C++ (and every `.h`, which reads as C++; a `.c` file reads with the C grammar and its own query, untouched here, card
    /// C-FUNCTYPE-QUERY): a `using X = Y;` / `namespace L = lib;` definition (tags @definition.alias) records
    /// where its written target starts (src/aliasdef.h, model.h AliasTarget; the defs verb prints it as to=), and one written
    /// inside a function body or lambda is a local name, no definition. Go's `type A = B` is @definition.alias too and records
    /// none (lane index-alias-const).
    bool aliasTargetDefs = false;

    /// Rust: a function whose declared result is a trait object or an opaque type (`&dyn T`, `Box<dyn T>`, `impl T`) types the
    /// local its call initialises as SOME implementor of T, exactly as a local written `let x: &dyn T` (lane iface-peel; the
    /// dispatch tier, ifacedispatch.h, then declines the call on it or proves its one implementor). Only through the call's own
    /// ONE proven edge (graph.h typeCallResults); a by-name callee types nothing, and a generic `-> T` is never read.
    bool returnTypedDispatchLet = false;

    /// Rust: a construction is a call to the type's conventional constructor METHOD (`T::new( … )`), not to the type itself, so
    /// --affected's class-new backstop (testmap.h classNewTestRows) reads a call to this method of a class as building it. Empty =
    /// the language constructs by calling the class (`new T(` JS/TS/Java/C#, `T(` Python/Kotlin/C++), which needs no column.
    std::string_view constructorMethod = {};

    /// TypeScript / JavaScript: a construction (`new X()`, `new N.X()`) builds whatever its import binding resolves to, so --affected's
    /// class-new row takes its l= only from a construction the import resolver pins to the reached class (testmap.h ClassNewJsBinds,
    /// graph.h pinJsImport), never from the written name. The other languages keep the name test (classNewCallNames).
    bool importBoundConstruction = false;

    /// QUALNAME-1 (src/memberowner.h): the separator a member row prints between its owner and its name, as the language itself
    /// spells a member: `Owner::name` in C, C++, Rust and PHP (scope resolution; PHP methods store no scope today, so none prints), `Owner#name` in Ruby (the instance-method form
    /// RDoc uses; a `def self.x` singleton prints `#` too, since the index does not tell the two apart), `Owner.name` elsewhere.
    /// Every spelling is one the selectors resolve (graph.h resolveAllByScopeQualified / resolveAllByDottedScope).
    std::string_view memberSeparator = ".";

    /// Kotlin, C#: a method name may be overloaded and the index keeps no call-comparable arity for it (ingest_metrics.h
    /// cc_paramShape's language gate; Java has one), so the dispatch tier cannot tell an override from an overload by its
    /// parameter count (receiverevidence.h overloadedAbove; lane L6, folded from a `Lang::` compare in train 33).
    bool overloadsWithoutArity = false;

    /// The import facts that can prove a base clause names an outside type (BaseImportEvidence; graph.h baseBoundOutsideTree).
    BaseImportEvidence baseImportEvidence = BaseImportEvidence::None;

    /// A bare call through a renamed import is pinned to the imported member (RenamedImport; graph.h renamedImportPin, #487).
    RenamedImport renamedImport = RenamedImport::None;

    /// The renamed import names the CALLEE itself (`import a.build as make; make()`), not a receiver's type. Kotlin.
    bool renamedImportCallee = false;

    /// The renamed import names the class a static call is written on (`use Lib\Real as R; R::build()`; graph.h renamedReceiverPin, #552). PHP.
    bool renamedImportReceiver = false;

    /// Class and namespace names are read without case (`use lib\real as R` is `Lib\Real`; graph.h spellTargetsAsDeclared, #552). PHP.
    bool classNamesAnyCase = false;

    /// C, C++, Objective-C: a file sees every file its #includes reach, transitively (a header's own #include is in force in
    /// the includer), so the by-name hedge's import rule (pathgaps.h NamesakeRule, K5 rule 2b) follows the include closure;
    /// every other language's import names one module, so that rule reads the direct import edge only.
    bool transitiveIncludes = false;

    /// JavaScript, TypeScript: a bare call by a name whose binding is WRITTEN in its scope (`Eng = Foo; new Eng()`) is undecided —
    /// it names neither the declaration nor a same-spelled definition — so it binds nothing (FC3: the LocalBindKind::JsRebind
    /// records of ingest_jsimports.h captureJsRebindFacts, read by graph.h buildGraph).
    bool writtenBindingUndecided = false;

    /// Swift: a bare call by a name a parameter, closure parameter or local declares where the call sits (`run { send in send(1) }`,
    /// `func f(make: () -> T) { make() }`, `let g = …; g()`) calls that value — never a same-spelled definition — so it binds nothing
    /// (unresolved=). Read off FE-B's spanned local evidence (receiverevidence.h localSeenAt) in resolveworker.h.
    bool localHidesBareCall = false;

    /// How a written seed prefix names this language's module (WrittenModuleRule above).
    WrittenModuleRule writtenModule = WrittenModuleRule::FilePath;

    /// TypeScript: a `namespace` / `module` body holds members the index stores no owner for (the Namespace binds, model.h), so the
    /// written-spelling tier (graph.h resolveAllByWrittenSpelling) reads the body's name off those binds. The other languages' owners are symbols.
    bool namespaceBodies = false;

    /// Rust: `crate`, `self` and `super` lead a written path as keywords, so the written-spelling tier (graph.h
    /// resolveAllByWrittenSpelling) drops them before placing the prefix. Elsewhere they are segments like any other: a C++
    /// `self::` names a namespace called self, a Python `self.` a receiver (SELECTOR-SELF-ANY-LANG).
    bool selectorPathKeywords = false;

    /// TypeScript, JavaScript: an object literal's members are indexed with no owner (an unnamed container), so the written-spelling
    /// tier treats such a member as a candidate whose object name is unknown (graph.h resolveAllByWrittenSpelling).
    bool objectLiteralMembers = false;

    /// The keyword a method names its own instance by, as a receiver chain's ROOT spells it (lane receiver-fixes: a `this.f.m()` /
    /// `self.f.m()` field receiver, receiverevidence.h foreignFieldOwner / dispatchReceiverOf). `this` unless the language says
    /// otherwise; elsewhere the same text is an ordinary name (a JS `const self = …`, a Python local `this`) that proves nothing.
    std::string_view instanceReceiver = "this";

    /// TypeScript, JavaScript: a class member is indexed with no Symbol::scope; its owner is the one class whose body holds it
    /// (graph.h containedOwnersOf), the rule the written-spelling tier binds `Class.method` by and memberowner.h prints n= by.
    bool containmentOwners = false;

    /// Python: a leading underscore on a module-level name, or on a module/package path component, marks an internal interface (PEP 8),
    /// the language's only stand-in for the `static` linkage C/C++ spells; --dead-code's test-only rows read it (quality.h
    /// underscorePrivateDef). Elsewhere a leading underscore is a naming habit that hides nothing.
    bool underscorePrivacy = false;

    /// C, C++, Objective-C: the `static` keyword on a free function in its signature is INTERNAL LINKAGE (the storage class), the one
    /// internal-interface mark --dead-code's rows rest on (quality.h symbolHasStaticLinkage). Elsewhere the word is not that keyword: a
    /// Python parameter `static=False`, a TypeScript literal type `'static'`, a Rust `'static` lifetime, a string default all spell it
    /// without meaning linkage, and a function in those languages carries no `static` storage class at all.
    bool staticLinkage = false;

    /// Lua: a line starting `--` is a comment (elsewhere it is a decrement, `--n;`). hopbody.h isStatementLine reads it when it
    /// counts a thin delegator's statement lines (lane path-hop-body-fix1, review F3).
    bool dashDashComments = false;

    /// Python: a string literal as a function's FIRST statement is its docstring, not code; hopbody.h bodyStatementLines does not
    /// count it (lane path-hop-body-fix1, review F4: a documented one-line delegator is still thin).
    bool leadingDocstring = false;

    /// The languages where a bare `m()` inside a method is an implicit `this.m()` (or reaches a free/top-level function):
    /// Java, Kotlin, C#, Swift, C++, Ruby.
    bool implicitReceiver = false;

    /// The languages where a receiverless call is kept by what its own scope reaches (FE-A's rules, plus Rule 3's proof when an
    /// outside glob may bind the name — resolveworker.h rustOutsideGlobHedges), never by the by-name hedge ladder: Rust, C.
    /// Read by resolveworker.h ladderProves and ladderOpenPositions (LADDER-GROUPS), one column instead of a `Lang::` test each.
    bool scopeDecidesBareCalls = false;

    /// The languages where a call written on a receiver reaches a function only as a METHOD (or through a module alias):
    /// a free function is never what `x.f()` calls. Python, Go, C++, Rust, Ruby, Java, C#, Swift.
    bool memberNeverReachesFreeFunction = false;

    /// A call through a module alias (`pkg.F()`) reaches the module's package-level functions only, never a method: Go.
    bool moduleCallReachesFunctionsOnly = false;

    /// The languages where `Cls.m()` is a call on the CLASS (a static or an unbound method):
    /// JavaScript, TypeScript, Python, Java, Kotlin, C#, Swift.
    bool classNameReceiver = false;

    /// The languages where `#` opens a line comment (in the C family `#` opens a preprocessor directive):
    /// Python, Bash, Ruby, Elixir, Toml, Yaml, GDScript.
    bool hashComment = false;

    /// C, C++, Go: a function's signature is a unit other declarations repeat (a header prototype, a forward declaration, a Go interface
    /// method), so a signature change reaches those rows in step; fordeclrow.h counts only these languages' function and method rows
    /// (DECL-ROW). Objective-C is not here: its message selectors are not C signatures.
    bool signatureRows = false;

    /// Whether this language's files can carry a file→file edge in this build (FileEdges above).
    FileEdges fileEdges = FileEdges::Unmeasured;

    /// Whether this build reads this language's implementor relation at all (ImplementorEdges above). Unread by
    /// default: a new language draws no extends/implements edge until its clause is in captureBases' kind chain,
    /// and --lego says so rather than printing a zero it never measured.
    ImplementorEdges implementorEdges = ImplementorEdges::Unread;

    /// Python: `= (` and `return (` open a tuple, which holds data; in the other languages a `(` after `=` opens an arrow function's
    /// parameters (TS, JS) or a parenthesised expression, so it never opens a table (forliteral.h bracketReadingOf).
    bool tupleParens = false;

    /// TypeScript, JavaScript, Rust, Swift, Kotlin: a bare `{` assigned or returned inside a function body is an object literal (a
    /// call's options or a value), a block or a closure, never a table; in Python (a dict), C, C++, Java, Go it can hold data (forliteral.h).
    bool localBraceNotData = false;

    /// C++, Objective-C: a call's `Q::` qualifier names a namespace or class some definition holds, so an included file's namesake
    /// proves nothing about `Q::f()` when the tree defines no Q (graph.h CppQualifierScopes, CPP-EXTQUAL-VETO). The same scope can
    /// be named by a declaration in force instead — a namespace alias (`namespace h = a::b;`) or a using-declaration (`using a::b::f;`):
    /// ingest records both (ingest_binds.h kCppCallScopeFacts) and graph.h keys the call by it (CallResultTypes::cppScopeNamedAt).
    bool qualifierNamesScope = false;

    /// C, C++: a file-scope const object of a struct type is how a family registers its members (htop `const MeterClass
    /// CPUMeter_class = { … }`), so exemplarfamily.h's typed rule reads a Var's type from its first line. Elsewhere a typed constant
    /// is a value, and a family is a base, a registry or an attribute.
    bool typedInstanceRows = false;

    /// C, C++: a holder's existing rows are an X-macro list, a `#define LIST(M) \` block whose lines each call `M( name, … )`
    /// (ClickHouse's COMMON_SETTINGS), so exemplarfamily.h's into= rows read the largest such list in the holder's file. Elsewhere
    /// a backslash-continued macro is no list of rows.
    bool xMacroRows = false;

    /// C++, Objective-C, Go, Rust: a type's methods are written outside its body, and in another file as often as not (C++'s
    /// build.h / build.cc, an ObjC @implementation, a Go method beside its package's other files, a Rust `impl X` block), so a
    /// method scoped to the type in a file sharing its stem or directory is that type's member (forinfile.h collectTypeMembers).
    /// Elsewhere a same-named class in a sibling file is a different class, and its methods are no member of this one.
    bool outOfLineMembers = false;

    /// TypeScript, JavaScript: a holder's existing rows are the `name?: type` property lines inside the braces of its declaration
    /// (an `interface CompilerOptions { … }`), so exemplarfamily.h's into= rows read them when no macro list and no field defs exist.
    bool bracedPropertyRows = false;

    /// Which arm openers the language has (ArmOpeners above).
    ArmOpeners armOpeners = ArmOpeners::ElseBranch;

    /// Bash: a file of shell commands, a script rather than library code; --for's tail counts a widened row of one as `script`
    /// (forpage.h tailFoldClass, SIZE-2).
    bool shellScript = false;

    /// JSON, TOML, YAML: a configuration or data format; --for's tail counts a widened row of one as `config` (forpage.h tailFoldClass).
    bool configFormat = false;

    /// Go, Rust: the test runner calls a test by its naming or attribute, with no call in the tree (TestRunnerEntry above), so the
    /// dead-code kind's zero in-edges says nothing about it (quality.h testRunnerInvokedSymbol). Python's runner hooks are
    /// frameworkEntryHooks; JS/TS tests are anonymous callbacks and C++ test macros are register macros, so neither needs a rule here.
    TestRunnerEntry testRunnerEntry = TestRunnerEntry::None;

    /// C++ and ObjC: the C++ tags path deliberately captures no OBJECT-LIKE `#define` (queries/cpp/tags.scm), so a name such a
    /// line defines is unindexed by design and a selector refusal names the line (degradedscan.h lexicalDefHit). C captures them.
    bool objectMacrosUnindexed = false;

    /// The member declaration shape a bare member name is read by where the index has no field rows (MemberDecl above).
    MemberDecl memberDecl = MemberDecl::NameFirst;

    /// `'…'` delimits a STRING of any length (TS, JS, Python, Ruby, PHP, Lua, Dart, GDScript). Elsewhere a `'` opens only a char
    /// literal or is a Rust lifetime, so the member brace walk skips just the char-literal shape (fielduses.h OwnerBraceWalk).
    /// clones.h kSingleQuoteStringLangMask is a narrower consumer set on purpose: the clone/readability streams keep their bytes.
    bool singleQuoteStrings = false;

    /// Rust: a `#[test]` or `#[tokio::test]` attribute registers the function with the test harness, which calls it by name
    /// without any call in the tree (issue #493). quality.h's registersItself reads this column; nothing else does.
    bool attributeRegistersTests = false;

    /// Rust: a method named `drop` is `Drop::drop`, which the compiler runs when a value leaves scope, so no call names it
    /// (issue #494). rustDropImplMethodIds (quality.h) reads this column, and only for a method inside a Drop impl block.
    bool dropRunsAtScopeExit = false;
    /// The language whose bare-name world this one shares (C/ObjC with C++, Kotlin with Java); empty =
    /// alone. langCompatible's edge rule and the display order's family tier both read it, through
    /// langFamilyOf below — one per-Lang row, the single source CONTRIBUTING's language-facts rule asks for.
    std::optional<Lang> edgeFamily = {};


    /// The defect-shape scanner this language's files go through (DefectScan above).
    DefectScan defectScan = DefectScan::None;

    /// ASSERTED (lane asserted-signal): the calls a test body makes to CHECK a result, in this language's test frameworks
    /// (AssertionCall above). graph.h testSymbolForwardReach reads it to tell a test that asserts from one that only reaches it; a
    /// language with no rows never reads as asserted (absence = none found). Empty, for a stated reason: Bash (a shell test checks
    /// exit codes and `[ ]` tests, and its reach is subprocess-driven, outside the graph); Dart (package:test registers every test
    /// as an anonymous callback inside `main()`, so the index attributes all of a file's examples to the one NAMED function main,
    /// which graph.h's module-scope exclusion cannot see, and counting it would over-claim); Swift, Objective-C and PHP (no gate
    /// control holds: on the XCTest and PHPUnit fixtures tested= itself never fires — the test methods are not test symbols, or
    /// their calls do not resolve — so a vocabulary row could not be shown to work); the non-code rows; and Proto (a schema).
    /// Known misses in covered languages: Kotlin infix matchers (`x shouldBe y` is recorded as no call), busted's `assert.are.*`.
    /// ANONYMOUS CALLBACKS: where a test is an anonymous callback (Jest/Vitest/Mocha `test( …, () => … )`, RSpec `it`, busted `it`,
    /// clojure.test `deftest`), its calls belong to the file's module scope, which graph.h never counts as asserting (it stands in
    /// for every example in the file: an over-claim). Those rows keep these languages' vocabulary for NAMED test functions only.
    std::span<const AssertionCall> assertionCalls = {};
    constexpr bool isAssertionCall( std::string_view callee, std::string_view written ) const noexcept
    {
        return std::ranges::any_of( assertionCalls, [ & ]( const AssertionCall& a ) { return a.matches( callee, written ); } );
    }

    /// Objective-C++ (.mm, Lang::ObjC): tree-sitter-objc has no qualified_identifier, so `std::X()` arrives as error recovery beside a
    /// bare call. ingest_sidecap.h qualifyPathReference reads the std-rooted chain back lexically (ingest_names.h
    /// objcxxStdQualifierBefore), and the call takes the same keepStdQualifiedCandidates guard a .cpp/.cu/.metal call does. A grammar
    /// with real qualified names (C++) answers from the tree instead and leaves this false.
    bool lexicalStdQualifier = false;

    /// C++, Objective-C++ (.mm, Lang::ObjC): a call may carry explicit template arguments, `make<int>( x )`, so the lexical scan of a
    /// function-like #define body (ingest_relations.h macroCallParenAt) reads `name<..>(` as a call of `name` (lane gskip-1). C has no
    /// templates: there `a<b>( c )` can only be two comparisons.
    bool templateArgumentLists = false;

    /// C, C++, Rust, Go: --edit-check reads each definition's accepted arity range off its signature text with this reader
    /// (editcheckarity.h editCheckArityFromSignature); every other language keeps ingest's arityExact answer.
    ArityReader arityReader = ArityReader::None;

    /// Swift: the grammar has NO parameter-list node. A def's formal parameters are its own direct children of this kind (Swift's
    /// function_declaration, protocol_function_declaration, init_declaration and subscript_declaration splice the list's `(`,
    /// `parameter`s, `,` and `)` into the def), so the params= count reads them there (ingest_metrics.h countDefChildParams)
    /// instead of searching for a list. Each `parameter` is one, whatever its labels, `inout`, `...` or `= default` (the
    /// default is a sibling, not a `parameter`); a closure's own `lambda_parameter`s sit inside its literal, never directly
    /// under the def. Empty = the language counts its parameter-list node (countParams).
    std::string_view defChildParams = {};

    /// C, C++ (local-variable-indexing plan Phase 1 MVP scope, docs/LOCALS_INDEXING.md): a function's `locals` count is measured and
    /// reported. C/C++ only: it has the highest locals/function ratio in the survey (5-15/fn vs 3:1 Python, 0.2-0.8 Go/Rust), and
    /// `locals` is threaded through ingest.cpp's ALREADY C-family-only large-function/deep-nesting complexity walk, so this extends
    /// shipped code rather than building a new cross-language subsystem. ObjC/ObjC++ is a named fast-follow (ObjC's declaration-statement
    /// grammar differs enough to want its own fixture pass), not MVP. This is NOT evCounted's set: that one is longer and holds ObjC.
    /// ANY reader that needs to know whether `locals`/`locals_floor` can be trusted for a given Symbol (serialize.h's --metrics
    /// emitters, ingest_metrics.h's complexity walk, ingest_astquery.h's Phase-2 local-name walk behind naminglens.h) MUST read this
    /// column, so the covered-language set can never drift between the call sites. False = `locals=` is absent, never a bare "0".
    bool localsCounted = false;

    /// Essential-complexity coverage (Symbol::ev, evWhy): 13 of the 20 CODE languages — every one EXCEPT Bash, PHP, Elixir, Dart,
    /// Kotlin, GDScript and Clojure. Elixir and Dart landed without joining it, so their ev is withheld; so are GDScript's and Clojure's.
    /// Bash (the essential-complexity design note, §3.2.8: `break N`/`continue N` take a
    /// numeric level count, `exit` and `trap` are process-level, and function boundaries are weak — not worth a wrong number). PHP is
    /// out for the language-port round's own reason and it is a DISCLOSED NON-GOAL, not an oversight: ev's per-construct weights
    /// must mirror isDecisionType exactly (the ev <= cx containment depends on it), and PHP's exit vocabulary was not measured
    /// in that round — `goto`, `exit`/`die` as expression-position process exits and `match` arms. Lua is covered, with standalone
    /// goto labels unresolved (a floor, pinned by essentialcxcheck). Kotlin is excluded for the SAME reason: its decision vocabulary — `when` (pattern-match, not a
    /// switch), the elvis operator `?:`, `!!` non-null assertion as an implicit-throw exit, and `suspend`-function early-return/
    /// cancellation shapes — is not yet checked against isDecisionType, so ev would either double-count `when` arms against `if`-chain
    /// weights or silently omit the elvis/`!!` exits, either way an unmeasured number presented as measured. cx/ccx/nest ARE emitted for
    /// Kotlin (the shared walk covers `when`, `try`, loops); only ev is withheld, so the reading is "not measured", never "measured
    /// zero". Markdown/Json/Toml/Yaml/Unknown never carry a cx row, so listing them here would be vacuous either way. ANY reader asking
    /// whether Symbol::ev/evWhy can be trusted for a def (serialize.h's emitters, ensemble.h's annotation, ingest_metrics.h's walk) MUST
    /// read this column, for localsCounted's reason: the covered set must never drift between the emitter and any other reader.
    bool evCounted = false;

    /// C, C++, Objective-C: a member-macro invocation with no trailing `;` (`NAME_OF(Foo)` right before `};`) derails the grammar, and
    /// macroreparse.h's re-parse blanks it and keeps the second tree when it holds strictly fewer error bytes. C++ includes .cu/.cuh on
    /// tree_sitter_cuda and .metal, C and Objective-C(++) are the other two: all three grammars derail on the shape and are repaired by
    /// the blank (test/macroreparsefix holds one fixture per grammar). Read in ingest_sidecap.h measureHealthAdoptingMemberMacroReparse.
    bool macroReparse = false;

    /// C++ only: Metal Shading Language rides this row (.metal, and a .h whose own bytes name Metal), and the grammar has no
    /// keyword for MSL's stage qualifiers, address spaces or specifier/loop macros, so the same re-parse masks them (src/metalmask.h,
    /// which owns the words and the evidence rule). Read in ingest_sidecap.h findMetalLayerSpans; false = no Metal layer.
    bool metalMask = false;

    /// C++, Objective-C, Python: the read/write/type uses of a definition reach the use-site table in an ingest that captured value uses
    /// (ingest_sidecap.h arms that pass for these three only). In every other language `--uses` lists calls and value references but
    /// never a read, so the honest follow-up for a NotCalls symbol is the literal scan (countfloor.h countFloorNext, usesRolesUnindexed;
    /// grepcarrier.h grepCarrierReadsVisible; verbs_navigate.h). False = unarmed: the count says what was NOT read.
    bool valueUsesArmed = false;

    /// TypeScript, JavaScript, Ruby, Java, C#, C, C++: an @definition.constant capture is kept only for a SCREAMING_SNAKE name
    /// (ingest_names.h dropConstantCapture). These grammars' constant patterns (queries/*/tags.scm, r3 q10) structurally capture EVERY
    /// module-level binding of the right shape, so the name gate is what scopes extraction to settings modules / feature-flag tables
    /// instead of every literal. It is enforced in ingest_names.h because tags-pass predicates did not run before #355 (#match? is wired
    /// into --match/--lint only — measured; see the note in queries/cpp/tags.scm). Deliberately NOT gated: Python (vendored upstream
    /// pattern, case-blind since import — existing behavior pinned by constcheck), Go (const/var patterns predate this and Go constants
    /// are conventionally CamelCase), Rust (const_item/static_item are constants by construction — the keyword, not the case, is the
    /// evidence), Swift (property_declaration predates this, filtered by isSwiftLocalBinding instead).
    bool constNeedsScreamingGate = false;

    /// C++, Objective-C (every type), Go (interfaces): the --lego method contract is read off the type's own body (LegoContract).
    LegoContract legoContract = LegoContract::None;

    /// QSUBJECT (questionsubject.h): the declaration keywords a backticked span in a question may lead with (`struct window_pane`,
    /// `fn parse`, `def run`): a kind hint, never part of the name. A question does not say its language, so the binder reads the
    /// words and forms of EVERY row; the row is where a language's spellings live, and a new language adds its own here. Only the
    /// words QSUBJECT v1 froze are listed (questionsubject.h pins the union).
    std::span<const std::string_view> subjectDeclKeywords = {};

    /// QSUBJECT: the import statement this language's spans may be written as (SubjectImportForm above).
    SubjectImportForm subjectImportForm = SubjectImportForm::None;

    /// QSUBJECT, Go: a method expression `(*pkg.T).M` or `(T).M` names the method T.M (the receiver's type, then the method).
    bool parenReceiverSpelling = false;

    /// QSUBJECT: how this language spells an annotation in a span (SubjectAttributeForm above).
    SubjectAttributeForm subjectAttributeForm = SubjectAttributeForm::None;

    /// DEFS-DECL-TYPED: where a declaration head writes its type (DeclTypeSpelling above).
    DeclTypeSpelling declTypeSpelling = DeclTypeSpelling::TypeFirst;
    /// The public API surface (ApiSurface above; publicapi.h). Unread for a language whose surface no row reads yet.
    ApiSurface api = {};

    /// C, C++, Objective-C: printf / fprintf(stderr / iostream / puts are how these languages print their product output, so
    /// placeholder's debug-leftover facet counts such a line only when it carries a debug word (handlershape.h debugPrintRule).
    bool debugPrintNeedsDebugWord = false;

    /// Python: a function also marks itself deprecated by a `warnings.warn(…DeprecationWarning…)` statement leading its body, not only
    /// by a decorator or a doc tag (perfshape.h pythonBodyWarnsDeprecated; the perf-shape kind's deprecated-call rule).
    bool deprecationWarnInBody = false;

    /// WRAPPER-FAMILY: how a definition is marked for a registry (DecoratorForm above; cloneidiom.h's thin-forwarder family).
    DecoratorForm decoratorForm = DecoratorForm::None;

    /// #1031: the grammar leaves a definition's attribute or decorator lines outside its span (Rust's attribute_item is a sibling,
    /// TypeScript's method decorator and an exported class's decorator too, Dart's annotation), so the doc readers read past
    /// them, in decoratorForm, to the doc comment above. False: the span starts at the attribute (C#, Java, Kotlin, Swift, PHP) and
    /// the comment is directly above it already, or the form is a guess (C and C++'s all-caps macro line may be any statement).
    bool attributesAboveDef = false;

    /// Python (PY-PROPERTY-READ): the decorators that make a def a property GETTER, as a decorator value reference (role Value)
    /// spells its `into=` (ingest_valuerefs.h emitDecorators: "@" + the decorator expression); `@x.setter` / `@x.deleter` are
    /// not getters. A language that has them records an attribute read `recv.p` as a RefRole::Subscript site naming the getter
    /// it may run (ingest_binds.h propertyReadRef, model.h isPropertyReadSite). Empty: an attribute read runs no code.
    std::span<const std::string_view> propertyGetterDecorators = {};
    constexpr bool isPropertyGetterDecorator( std::string_view d ) const noexcept { return std::ranges::contains( propertyGetterDecorators, d ); }
    /// VERBOSITY-DOCSTRINGS: the documentation block form the verbosity kind's code-line count leaves out (DocBlockForm above).
    DocBlockForm docBlocks = DocBlockForm::None;
    /// Clojure: `;` opens a line comment (elsewhere it ends a statement). quality.h codeLinesInBody reads it.
    bool semicolonComments = false;
    /// Python (PY-RETURN-RECEIVERS): a call's result takes the class its callee's return annotation names (`-> Engine`), though the
    /// language's call-result family is None: CallResultTypes::pythonResultClass resolves it, ReceiverEvidence::narrowPythonCallReceiver
    /// reads `f().m()`, and graph.h buildPythonReturnClasses lists the classes an annotation may name.
    bool returnAnnotatedReceivers = false;
    /// Python (TORCH-OP-BRIDGE): a call written `torch.ops.<ns>.<op>( … )` dispatches to a PyTorch custom op, which a C++
    /// `TORCH_LIBRARY` block registers. ingest_binds.h receiverOf records the op in the call's memberPath (model.h kTorchOpPathMark)
    /// and resolveworker.h torchOpKeyOf reads it back; a language without the column records and reads nothing.
    bool torchOpCalls = false;
    /// C, C++, Objective-C: the grammar has a C preprocessor `#define`, so a call-shaped name can be a macro expansion (model.h retagMacroCallReferences; not macroReparse's reason).
    bool preprocessorDefine = false;
    /// Python: a `__x__` name is a protocol hook the language fixes (`__init__`, `__exit__`), not one the author chose, so two of them
    /// that read alike are never a confusable pair (naminglens.h ncProtocolDunder; #1064). Elsewhere `__x__` is an ordinary name.
    bool protocolDunderNames = false;
    /// Python: `assert` is a STATEMENT keyword (`assert x == y, msg`, no call parentheses), graded by its own reader (qdassertladder.h
    /// gradeSiteAt / gradePythonAssert); elsewhere an `assert` token is a call the assertion-call table grades.
    bool assertStatement = false;
};

/// The Rust prelude's bare-callable items (std::prelude::v1, every edition): the Option and Result variants a call constructs, and
/// std::mem::drop. `None` is never called; types (`Box`, `Vec`, `String`) are reached through a path (`Box::new`), and macros
/// (`assert!`, `vec!`) are role Macro (queries/rust/tags.scm). LangFacts::preludeCalls.
inline constexpr std::array<std::string_view, 4> kRustPreludeCalls = { "Err", "Ok", "Some", "drop" };

/// Python: `@property` and the functools cache that is one (LangFacts::propertyGetterDecorators).
inline constexpr std::array<std::string_view, 3> kPythonPropertyGetterDecorators = { "@property", "@cached_property", "@functools.cached_property" };

/// java.lang.Object's public methods an interface may redeclare abstract (LangFacts::samIgnoredMembers).
inline constexpr std::array<std::string_view, 3> kJavaObjectMethods = { "equals", "hashCode", "toString" };

// The surface words (LangFacts::api, ApiSurface). A language's row names its lists; two languages spelling the same rule share one.
/// C, C++, Objective-C headers, and CUDA's .cuh (CUDA and Metal are indexed as C++).
inline constexpr std::array<std::string_view, 5> kApiHeaderExts = { ".h", ".hpp", ".hh", ".hxx", ".cuh" };
/// Metal: a kernel, vertex or fragment function is a shader entry point the host looks up by name (MTLLibrary newFunctionWithName).
inline constexpr std::array<std::string_view, 3> kApiMetalEntryWords = { "kernel", "vertex", "fragment" };
inline constexpr std::array<std::string_view, 1> kApiMetalFiles      = { ".metal" };
inline constexpr std::array<std::string_view, 1> kApiExportWords     = { "export" };      // TypeScript
/// JavaScript: an ES export, or a CommonJS `exports.NAME =` / `module.exports.NAME =` (the head before NAME is the word itself).
inline constexpr std::array<std::string_view, 3> kApiJsExportWords   = { "export", "exports.", "module.exports." };
inline constexpr std::array<std::string_view, 1> kApiPrivateWords    = { "private" };     // TS, JS, Java, C#, Kotlin
inline constexpr std::array<std::string_view, 1> kApiRustWords       = { "pub" };
inline constexpr std::array<std::string_view, 2> kApiZigWords        = { "pub", "export" };   // `export fn`: C-ABI surface
inline constexpr std::array<std::string_view, 1> kApiRustPackage     = { "pub(" };        // pub(crate), pub(super), pub(self), pub(in path)
inline constexpr std::array<std::string_view, 2> kApiJvmWords        = { "public", "protected" };   // Java, C#: a subclass outside may call protected
inline constexpr std::array<std::string_view, 1> kApiInternalWords   = { "internal" };    // Kotlin (a module), Swift (the default, spelled)
inline constexpr std::array<std::string_view, 2> kApiSwiftWords      = { "public", "open" };
inline constexpr std::array<std::string_view, 2> kApiSwiftPrivate    = { "private", "fileprivate" };
inline constexpr std::array<std::string_view, 1> kApiInternalDirs    = { "internal" };    // Go (enforced), Java and Kotlin (the JVM convention)
inline constexpr std::array<std::string_view, 1> kApiRustBinDirs     = { "bin" };         // src/bin/: each file a binary target
inline constexpr std::array<std::string_view, 2> kApiRustProgramFiles = { "main.rs", "build.rs" };
inline constexpr std::array<std::string_view, 2> kApiRubyPrivate      = { "private", "protected" };   // `private def x`, or a section line
inline constexpr std::array<std::string_view, 1> kApiRubyPublic       = { "public" };
inline constexpr std::array<std::string_view, 1> kApiLuaPrivate       = { "local" };
inline constexpr std::array<std::string_view, 3> kApiElixirPrivate    = { "defp", "defmacrop", "defguardp" };
inline constexpr std::array<std::string_view, 1> kApiClojurePrivate   = { "(defn-" };      // the head is the form's opening `(defn-`

/// Zig (QuotedIdentifier::ZigAt): the names `@"..."` keeps quoted, as one sorted list: the keywords (async, await and
/// usingnamespace, keywords before 0.15, included) and the primitive values and types; `i<N>` / `u<N>` integer types are read by
/// shape (ingest_crawl.h bareIdentifierKey).
inline constexpr std::array<std::string_view, 79> kZigReservedIdentifiers = {
    "_", "addrspace", "align", "allowzero", "and", "anyerror", "anyframe", "anyopaque", "anytype", "asm", "async", "await",
    "bool", "break", "c_char", "c_int", "c_long", "c_longdouble", "c_longlong", "c_short", "c_uint", "c_ulong", "c_ulonglong",
    "c_ushort", "callconv", "catch", "comptime", "comptime_float", "comptime_int", "const", "continue", "defer", "else", "enum",
    "errdefer", "error", "export", "extern", "f128", "f16", "f32", "f64", "f80", "false", "fn", "for", "if", "inline", "isize",
    "linksection", "noalias", "noinline", "noreturn", "nosuspend", "null", "opaque", "or", "orelse", "packed", "pub", "resume",
    "return", "struct", "suspend", "switch", "test", "threadlocal", "true", "try", "type", "undefined", "union", "unreachable",
    "usingnamespace", "usize", "var", "void", "volatile", "while"
};

// ASSERTED vocabularies (LangFacts::assertionCalls), one per framework family. A name is matched only on a call a TEST symbol's own
// body makes (graph.h assertingTestSymbols), so a production function of the same name is never read as an assertion.
/// C, C++: <cassert> assert, GoogleTest EXPECT_*/ASSERT_*/FAIL/ADD_FAILURE, Catch2/doctest CHECK/REQUIRE(_*), Boost.Test,
/// Unity TEST_ASSERT*, Check ck_assert*, cmocka assert_*, XCTest XCTAssert*/XCTFail.
inline constexpr std::array<AssertionCall, 16> kCFamilyAssertionCalls = { {
    { "assert", true }, { "EXPECT_", true }, { "ASSERT_", true }, { "FAIL" }, { "ADD_FAILURE" }, { "CHECK" }, { "CHECK_", true },
    { "REQUIRE" }, { "REQUIRE_", true }, { "BOOST_CHECK", true }, { "BOOST_REQUIRE", true }, { "BOOST_TEST" }, { "TEST_ASSERT", true },
    { "ck_assert", true }, { "XCTAssert", true }, { "XCTFail" } } };
/// Python: the `assert` statement (queries/python/tags.scm records it as a call named `assert`), unittest self.assert*/self.fail,
/// numpy.testing assert_*, mock's assert_called*, pytest.raises/warns/fail.
inline constexpr std::array<AssertionCall, 5> kPythonAssertionCalls = { {
    { "assert", true }, { "fail", false, "self" }, { "raises", false, "pytest" }, { "warns", false, "pytest" }, { "fail", false, "pytest" } } };
/// TypeScript, JavaScript: Jest/Vitest/Chai expect*, node:assert and Chai's assert (called, or any member of it).
inline constexpr std::array<AssertionCall, 3> kJsAssertionCalls = { { { "expect", true }, { "assert", true }, { "", false, "assert" } } };
/// Go: testing.T/B's Errorf/Fatal/Fatalf/FailNow (Error and Fail only on a receiver written t: `err.Error()` is no check), any
/// member of testify's assert/require packages, Gomega's Expect.
inline constexpr std::array<AssertionCall, 9> kGoAssertionCalls = { {
    { "Errorf" }, { "Fatal" }, { "Fatalf" }, { "FailNow" }, { "Error", false, "t" }, { "Fail", false, "t" }, { "", false, "assert" },
    { "", false, "require" }, { "Expect" } } };
/// Rust: assert!/assert_eq!/assert_ne!/assert_matches! and the debug_ forms (role Macro sites).
inline constexpr std::array<AssertionCall, 2> kRustAssertionCalls = { { { "assert", true }, { "debug_assert", true } } };
/// Java: JUnit/AssertJ/Hamcrest/Truth assert*, JUnit fail, Mockito verify*.
inline constexpr std::array<AssertionCall, 3> kJavaAssertionCalls = { { { "assert", true }, { "fail" }, { "verify", true } } };
/// Kotlin: Java's, plus kotlin.test's and kotest's method forms (should*, `x.shouldBe( y )`).
inline constexpr std::array<AssertionCall, 4> kKotlinAssertionCalls = { { { "assert", true }, { "fail" }, { "verify", true }, { "should", true } } };
/// C#: any member of NUnit/xUnit/MSTest's Assert, CollectionAssert and StringAssert; FluentAssertions' Should; Moq's Verify.
inline constexpr std::array<AssertionCall, 5> kCSharpAssertionCalls = { {
    { "", false, "Assert" }, { "", false, "CollectionAssert" }, { "", false, "StringAssert" }, { "Should" }, { "Verify", true } } };
/// Ruby: minitest assert*/refute*/flunk and must_/wont_ expectations, RSpec expect/is_expected.
inline constexpr std::array<AssertionCall, 7> kRubyAssertionCalls = { {
    { "assert", true }, { "refute", true }, { "flunk" }, { "must_", true }, { "wont_", true }, { "expect" }, { "is_expected" } } };
/// Elixir: ExUnit assert/refute/flunk and their _raise/_receive forms (the index names them with an arity: `assert/1`).
inline constexpr std::array<AssertionCall, 3> kElixirAssertionCalls = { { { "assert", true }, { "refute", true }, { "flunk", true } } };
/// Lua: assert() (busted and plain) and luaunit's assert*. busted's `assert.are.equal( … )` chain is a known miss: the Lua
/// extractor records no receiver root for it, so only its last name (`equal`) reaches the reference.
inline constexpr std::array<AssertionCall, 1> kLuaAssertionCalls = { { { "assert", true } } };
/// GDScript: GUT's assert_*.
inline constexpr std::array<AssertionCall, 1> kGdAssertionCalls = { { { "assert", true } } };
/// Clojure: clojure.test is/are.
inline constexpr std::array<AssertionCall, 2> kClojureAssertionCalls = { { { "is" }, { "are" } } };

// QSUBJECT (LangFacts::subjectDeclKeywords): the declaration keywords a question's backticked span may lead with, per language. Only
// QSUBJECT v1's frozen words (questionsubject.h kFrozenKeywords); "method", a word no language spells, is the binder's own.
inline constexpr std::array<std::string_view, 6> kCSubjectKeywords        = { "struct", "enum", "union", "typedef", "const", "static" };
inline constexpr std::array<std::string_view, 8> kCppSubjectKeywords      = { "class", "struct", "enum", "union", "typedef", "namespace", "const", "static" };
inline constexpr std::array<std::string_view, 7> kObjCSubjectKeywords     = { "struct", "enum", "union", "typedef", "const", "static", "protocol" };
inline constexpr std::array<std::string_view, 3> kPythonSubjectKeywords   = { "class", "def", "async" };
inline constexpr std::array<std::string_view, 10> kTsSubjectKeywords      = { "class", "interface", "type", "function", "enum", "namespace", "module", "const", "abstract", "async" };
inline constexpr std::array<std::string_view, 4> kJsSubjectKeywords       = { "class", "function", "const", "async" };
inline constexpr std::array<std::string_view, 6> kGoSubjectKeywords       = { "type", "func", "struct", "interface", "package", "const" };
inline constexpr std::array<std::string_view, 13> kRustSubjectKeywords    = { "fn", "struct", "enum", "union", "trait", "type", "impl", "mod", "const", "static", "pub", "async", "macro" };
inline constexpr std::array<std::string_view, 6> kSwiftSubjectKeywords    = { "class", "struct", "enum", "protocol", "func", "static" };
inline constexpr std::array<std::string_view, 6> kJavaSubjectKeywords     = { "class", "interface", "enum", "abstract", "static", "package" };
inline constexpr std::array<std::string_view, 6> kKotlinSubjectKeywords   = { "class", "interface", "object", "enum", "abstract", "package" };
inline constexpr std::array<std::string_view, 8> kCSharpSubjectKeywords   = { "class", "struct", "interface", "enum", "namespace", "abstract", "static", "async" };
inline constexpr std::array<std::string_view, 3> kRubySubjectKeywords     = { "class", "module", "def" };
inline constexpr std::array<std::string_view, 7> kPhpSubjectKeywords      = { "class", "interface", "trait", "function", "abstract", "static", "namespace" };
inline constexpr std::array<std::string_view, 1> kLuaSubjectKeywords      = { "function" };
inline constexpr std::array<std::string_view, 1> kElixirSubjectKeywords   = { "def" };
inline constexpr std::array<std::string_view, 4> kDartSubjectKeywords     = { "class", "enum", "abstract", "async" };
inline constexpr std::array<std::string_view, 2> kGdSubjectKeywords       = { "func", "class" };

/// The rows, one per Lang in enum order. A language says only the facts it has.
inline constexpr std::array<LangFacts, kLangCount> kLangFacts = { {
    { .lang = Lang::Cpp, .basesAsCaptures = true, .defectShapeNeedsMacroSet = true, .typeFirstParameters = true, .noNestedNamedFunctions = true, .aliasPeelsSmartPointer = true, .writtenStdReceiver = WrittenStdReceiver::CppStdTemplate, .aliasTargetDefs = true, .memberSeparator = "::",
      .transitiveIncludes = true, .writtenModule = WrittenModuleRule::SourceChain, .staticLinkage = true,
      .implicitReceiver = true, .memberNeverReachesFreeFunction = true, .signatureRows = true, .fileEdges = FileEdges::Resolved, .implementorEdges = ImplementorEdges::Read, .qualifierNamesScope = true,
      .typedInstanceRows = true, .xMacroRows = true, .outOfLineMembers = true, .objectMacrosUnindexed = true, .edgeFamily = Lang::C, .defectScan = DefectScan::Cpp, .assertionCalls = kCFamilyAssertionCalls,
      .templateArgumentLists = true, .arityReader = ArityReader::Cpp, .localsCounted = true, .evCounted = true, .macroReparse = true, .metalMask = true, .valueUsesArmed = true, .constNeedsScreamingGate = true, .legoContract = LegoContract::EveryType, .subjectDeclKeywords = kCppSubjectKeywords, .api = { .mark = ApiMark::HeaderFile, .words = kApiMetalEntryWords, .headers = kApiHeaderExts, .wordFiles = kApiMetalFiles, .rowsGate = true }, .debugPrintNeedsDebugWord = true, .decoratorForm = DecoratorForm::CapsMacro, .preprocessorDefine = true },
    { .lang = Lang::Python, .defScopeWalker = DefScopeWalker::Shared, .basesAsCaptures = true, .frameworkEntryHooks = true, .closureReceiverDispatch = true, .externalVetoBeforeRule3 = true, .rule3NameProof = Rule3NameProof::PythonImport, .baseImportEvidence = BaseImportEvidence::PythonImport, .renamedImport = RenamedImport::Python,
      .instanceReceiver = "self", .underscorePrivacy = true, .leadingDocstring = true,
      .memberNeverReachesFreeFunction = true, .classNameReceiver = true, .hashComment = true, .fileEdges = FileEdges::Resolved, .implementorEdges = ImplementorEdges::Read, .tupleParens = true, .armOpeners = ArmOpeners::PythonElif, .singleQuoteStrings = true, .defectScan = DefectScan::Python, .assertionCalls = kPythonAssertionCalls, .evCounted = true, .valueUsesArmed = true, .subjectDeclKeywords = kPythonSubjectKeywords, .subjectImportForm = SubjectImportForm::PythonFrom, .subjectAttributeForm = SubjectAttributeForm::AtSigil, .declTypeSpelling = DeclTypeSpelling::PythonAnnotation, .api = { .mark = ApiMark::Default, .privateNamePrefix = "_", .nameList = "__all__" }, .deprecationWarnInBody = true, .decoratorForm = DecoratorForm::AtSigil, .propertyGetterDecorators = kPythonPropertyGetterDecorators, .returnAnnotatedReceivers = true, .torchOpCalls = true, .protocolDunderNames = true, .assertStatement = true },
    { .lang = Lang::TypeScript, .overloadSignatures = true, .basesAsCaptures = true, .structuralTyping = true, .importBoundConstruction = true, .baseImportEvidence = BaseImportEvidence::JsImport,
      .writtenBindingUndecided = true, .namespaceBodies = true, .objectLiteralMembers = true, .containmentOwners = true,
      .classNameReceiver = true, .fileEdges = FileEdges::Resolved, .implementorEdges = ImplementorEdges::Read, .localBraceNotData = true, .bracedPropertyRows = true, .singleQuoteStrings = true, .assertionCalls = kJsAssertionCalls, .evCounted = true, .constNeedsScreamingGate = true, .subjectDeclKeywords = kTsSubjectKeywords, .subjectImportForm = SubjectImportForm::EsNamed, .subjectAttributeForm = SubjectAttributeForm::AtSigil, .declTypeSpelling = DeclTypeSpelling::NameColonType, .api = { .mark = ApiMark::Keyword, .words = kApiExportWords, .privateWords = kApiPrivateWords, .privateNamePrefix = "#", .membersByOwner = true, .declarationFiles = ".d.ts", .rowsGate = true }, .decoratorForm = DecoratorForm::AtSigil, .attributesAboveDef = true },
    { .lang = Lang::Go, .defScopeWalker = DefScopeWalker::Shared, .structuralTyping = true, .methodSetDispatch = true, .embedPromotion = true, .writtenModule = WrittenModuleRule::PackageDir,
      .memberNeverReachesFreeFunction = true, .moduleCallReachesFunctionsOnly = true, .signatureRows = true, .outOfLineMembers = true,
      .testRunnerEntry = TestRunnerEntry::GoTestName, .memberDecl = MemberDecl::NameThenType, .assertionCalls = kGoAssertionCalls, .arityReader = ArityReader::Go, .evCounted = true, .legoContract = LegoContract::InterfacesOnly, .subjectDeclKeywords = kGoSubjectKeywords, .parenReceiverSpelling = true, .declTypeSpelling = DeclTypeSpelling::NameThenType, .api = { .mark = ApiMark::CapitalName, .packageDirs = kApiInternalDirs, .packageLine = "package main" } },
    { .lang = Lang::Rust, .defScopeWalker = DefScopeWalker::Rust, .contractSignaturesUnindexed = true, .traitImplBlocks = true, .rule3NameProof = Rule3NameProof::RustUse, .preludeCalls = kRustPreludeCalls, .bangMacros = true, .writtenStdReceiver = WrittenStdReceiver::RustSpine, .returnTypedDispatchLet = true, .constructorMethod = "new", .memberSeparator = "::", .baseImportEvidence = BaseImportEvidence::RustUse,
      .selectorPathKeywords = true, .instanceReceiver = "self", .scopeDecidesBareCalls = true, .memberNeverReachesFreeFunction = true, .fileEdges = FileEdges::Resolved, .implementorEdges = ImplementorEdges::Read, .localBraceNotData = true, .outOfLineMembers = true, .armOpeners = ArmOpeners::FatArrow,
      .testRunnerEntry = TestRunnerEntry::RustTestAttr, .attributeRegistersTests = true, .dropRunsAtScopeExit = true, .assertionCalls = kRustAssertionCalls, .arityReader = ArityReader::Rust, .evCounted = true, .subjectDeclKeywords = kRustSubjectKeywords, .subjectImportForm = SubjectImportForm::RustUse, .subjectAttributeForm = SubjectAttributeForm::HashBracket, .declTypeSpelling = DeclTypeSpelling::NameColonType, .api = { .mark = ApiMark::Keyword, .words = kApiRustWords, .packageWords = kApiRustPackage, .packageDirs = kApiRustBinDirs, .programFiles = kApiRustProgramFiles, .libraryTarget = true }, .decoratorForm = DecoratorForm::HashBracket, .attributesAboveDef = true },
    { .lang = Lang::Swift, .defScopeWalker = DefScopeWalker::SwiftTypes, .implementorTieNeedsSameFile = true, .implementorWrittenPath = true, .localHidesBareCall = true, .writtenModule = WrittenModuleRule::DirsOnly, .instanceReceiver = "self",
      .implicitReceiver = true, .memberNeverReachesFreeFunction = true, .classNameReceiver = true, .implementorEdges = ImplementorEdges::Read, .localBraceNotData = true, .defChildParams = "parameter", .evCounted = true, .subjectDeclKeywords = kSwiftSubjectKeywords, .subjectAttributeForm = SubjectAttributeForm::AtSigil, .api = { .mark = ApiMark::Keyword, .words = kApiSwiftWords, .privateWords = kApiSwiftPrivate, .packageWords = kApiInternalWords }, .decoratorForm = DecoratorForm::AtSigil },
    { .lang = Lang::ObjC, .noNestedNamedFunctions = true, .transitiveIncludes = true, .staticLinkage = true, .fileEdges = FileEdges::Resolved,
      .qualifierNamesScope = true, .outOfLineMembers = true, .objectMacrosUnindexed = true, .edgeFamily = Lang::C,
      .lexicalStdQualifier = true, .templateArgumentLists = true, .evCounted = true, .macroReparse = true, .valueUsesArmed = true, .legoContract = LegoContract::EveryType, .subjectDeclKeywords = kObjCSubjectKeywords, .api = { .mark = ApiMark::HeaderFile, .headers = kApiHeaderExts, .rowsGate = true }, .debugPrintNeedsDebugWord = true, .decoratorForm = DecoratorForm::CapsMacro, .preprocessorDefine = true },
    { .lang = Lang::Markdown, .notCode = true, .linkSections = true, .fileEdges = FileEdges::NotApplicable, .defectScan = DefectScan::Markdown },
    { .lang = Lang::JavaScript, .basesAsCaptures = true, .structuralTyping = true, .importBoundConstruction = true, .baseImportEvidence = BaseImportEvidence::JsImport,
      .writtenBindingUndecided = true, .objectLiteralMembers = true, .containmentOwners = true,
      .classNameReceiver = true, .fileEdges = FileEdges::Resolved, .implementorEdges = ImplementorEdges::Read, .localBraceNotData = true, .bracedPropertyRows = true, .singleQuoteStrings = true, .assertionCalls = kJsAssertionCalls, .evCounted = true, .constNeedsScreamingGate = true, .subjectDeclKeywords = kJsSubjectKeywords, .subjectImportForm = SubjectImportForm::EsNamed, .subjectAttributeForm = SubjectAttributeForm::AtSigil, .declTypeSpelling = DeclTypeSpelling::Unwritten, .api = { .mark = ApiMark::Keyword, .words = kApiJsExportWords, .privateWords = kApiPrivateWords, .privateNamePrefix = "#", .membersByOwner = true, .rowsGate = true }, .decoratorForm = DecoratorForm::AtSigil, .attributesAboveDef = true },
    { .lang = Lang::Bash, .hashComment = true, .fileEdges = FileEdges::Resolved, .shellScript = true, .defectScan = DefectScan::Bash, .api = { .mark = ApiMark::None } },
    { .lang = Lang::Java, .basesAsCaptures = true, .samLambdas = true, .samIgnoredMembers = kJavaObjectMethods, .anonymousImplementors = true, .baseImportEvidence = BaseImportEvidence::JvmImport,
      .writtenModule = WrittenModuleRule::DirsOnly,
      .implicitReceiver = true, .memberNeverReachesFreeFunction = true, .classNameReceiver = true, .implementorEdges = ImplementorEdges::Read, .memberDecl = MemberDecl::TypeFirst, .assertionCalls = kJavaAssertionCalls, .evCounted = true, .constNeedsScreamingGate = true, .subjectDeclKeywords = kJavaSubjectKeywords, .subjectAttributeForm = SubjectAttributeForm::AtSigil, .api = { .mark = ApiMark::Keyword, .words = kApiJvmWords, .privateWords = kApiPrivateWords, .packageDirs = kApiInternalDirs }, .decoratorForm = DecoratorForm::AtSigil },
    { .lang = Lang::Ruby, .classObjectLookup = true, .mixinAncestry = true, .basesAsCaptures = true, .keepsUnshapedSubscript = true, .constantPathReceiver = true,
      .memberSeparator = "#", .writtenModule = WrittenModuleRule::ConstantPath, .instanceReceiver = "self",
      .implicitReceiver = true, .memberNeverReachesFreeFunction = true, .hashComment = true, .fileEdges = FileEdges::Resolved, .implementorEdges = ImplementorEdges::Read, .armOpeners = ArmOpeners::RubyWhen, .memberDecl = MemberDecl::None, .singleQuoteStrings = true, .assertionCalls = kRubyAssertionCalls, .evCounted = true, .constNeedsScreamingGate = true, .subjectDeclKeywords = kRubySubjectKeywords, .subjectAttributeForm = SubjectAttributeForm::AtSigil, .api = { .mark = ApiMark::Default, .privateWords = kApiRubyPrivate, .privateSections = kApiRubyPrivate, .publicSections = kApiRubyPublic }, .docBlocks = DocBlockForm::RubyBeginEnd },
    { .lang = Lang::Unknown, .notCode = true, .fileEdges = FileEdges::NotApplicable },
    { .lang = Lang::Json, .notCode = true, .fileEdges = FileEdges::NotApplicable, .configFormat = true },
    { .lang = Lang::CSharp, .overloadsWithoutArity = true, .writtenModule = WrittenModuleRule::DirsOnly,
      .implicitReceiver = true, .memberNeverReachesFreeFunction = true, .classNameReceiver = true, .implementorEdges = ImplementorEdges::Read, .armOpeners = ArmOpeners::FatArrow, .memberDecl = MemberDecl::TypeFirst, .assertionCalls = kCSharpAssertionCalls, .evCounted = true, .constNeedsScreamingGate = true, .subjectDeclKeywords = kCSharpSubjectKeywords, .api = { .mark = ApiMark::Keyword, .words = kApiJvmWords, .privateWords = kApiPrivateWords, .rowsGate = true }, .decoratorForm = DecoratorForm::Bracket },
    { .lang = Lang::C, .typeFirstParameters = true, .noNestedNamedFunctions = true, .memberSeparator = "::", .transitiveIncludes = true, .writtenModule = WrittenModuleRule::SourceChain,
      .staticLinkage = true, .scopeDecidesBareCalls = true, .signatureRows = true, .fileEdges = FileEdges::Resolved, .typedInstanceRows = true, .xMacroRows = true, .defectScan = DefectScan::C, .assertionCalls = kCFamilyAssertionCalls, .arityReader = ArityReader::C, .localsCounted = true, .evCounted = true, .macroReparse = true, .constNeedsScreamingGate = true, .subjectDeclKeywords = kCSubjectKeywords, .api = { .mark = ApiMark::HeaderFile, .headers = kApiHeaderExts, .rowsGate = true }, .debugPrintNeedsDebugWord = true, .decoratorForm = DecoratorForm::CapsMacro, .preprocessorDefine = true },
    { .lang = Lang::Toml, .notCode = true, .hashComment = true, .fileEdges = FileEdges::NotApplicable, .configFormat = true },
    { .lang = Lang::Yaml, .notCode = true, .hashComment = true, .fileEdges = FileEdges::NotApplicable, .configFormat = true },
    { .lang = Lang::Php, .basesAsCaptures = true, .memberSeparator = "::", .renamedImport = RenamedImport::DeclaredContainer, .renamedImportReceiver = true, .classNamesAnyCase = true, .implementorEdges = ImplementorEdges::Read, .armOpeners = ArmOpeners::FatArrow, .singleQuoteStrings = true, .subjectDeclKeywords = kPhpSubjectKeywords, .subjectAttributeForm = SubjectAttributeForm::HashBracket, .api = { .mark = ApiMark::Default, .privateWords = kApiPrivateWords }, .decoratorForm = DecoratorForm::HashBracket },
    { .lang = Lang::Lua, .dashDashComments = true, .fileEdges = FileEdges::Resolved, .singleQuoteStrings = true, .assertionCalls = kLuaAssertionCalls, .evCounted = true, .subjectDeclKeywords = kLuaSubjectKeywords, .api = { .mark = ApiMark::Default, .privateWords = kApiLuaPrivate }, .docBlocks = DocBlockForm::LuaLongComment },
    { .lang = Lang::Elixir, .hasInertQuoteRegions = true, .hashComment = true, .fileEdges = FileEdges::Resolved, .implementorEdges = ImplementorEdges::Read, .assertionCalls = kElixirAssertionCalls, .subjectDeclKeywords = kElixirSubjectKeywords, .subjectAttributeForm = SubjectAttributeForm::AtSigil, .api = { .mark = ApiMark::Default, .privateWords = kApiElixirPrivate }, .docBlocks = DocBlockForm::ElixirDocAttribute },
    { .lang = Lang::Dart, .fileEdges = FileEdges::Resolved, .implementorEdges = ImplementorEdges::Read, .memberDecl = MemberDecl::TypeFirst, .singleQuoteStrings = true, .subjectDeclKeywords = kDartSubjectKeywords, .subjectAttributeForm = SubjectAttributeForm::AtSigil, .api = { .mark = ApiMark::Default, .privateNamePrefix = "_" }, .decoratorForm = DecoratorForm::AtSigil, .attributesAboveDef = true },
    { .lang = Lang::Kotlin, .defScopeWalker = DefScopeWalker::Kotlin, .basesAsCaptures = true, .samFromJavaLambdas = true, .trailingLambdaScopeFns = true, .interfaceReadsAsClass = true, .anonymousImplementors = true, .overloadsWithoutArity = true,
      .baseImportEvidence = BaseImportEvidence::JvmImport, .renamedImport = RenamedImport::DeclaredContainer, .renamedImportCallee = true, .writtenModule = WrittenModuleRule::DirsOnly,
      .implicitReceiver = true, .classNameReceiver = true, .implementorEdges = ImplementorEdges::Read, .localBraceNotData = true, .edgeFamily = Lang::Java, .assertionCalls = kKotlinAssertionCalls, .subjectDeclKeywords = kKotlinSubjectKeywords, .subjectAttributeForm = SubjectAttributeForm::AtSigil, .api = { .mark = ApiMark::Default, .privateWords = kApiPrivateWords, .packageWords = kApiInternalWords, .packageDirs = kApiInternalDirs }, .decoratorForm = DecoratorForm::AtSigil },
    { .lang = Lang::GDScript, .hashComment = true, .singleQuoteStrings = true, .assertionCalls = kGdAssertionCalls, .subjectDeclKeywords = kGdSubjectKeywords, .api = { .mark = ApiMark::Default, .privateNamePrefix = "_" }, .decoratorForm = DecoratorForm::AtSigil },
    { .lang = Lang::Clojure, .assertionCalls = kClojureAssertionCalls, .api = { .mark = ApiMark::Default, .privateWords = kApiClojurePrivate }, .docBlocks = DocBlockForm::ClojureDocString, .semicolonComments = true },
    { .lang = Lang::Proto, .defScopeWalker = DefScopeWalker::Proto, .generatedSchema = true, .fileEdges = FileEdges::NotApplicable },   // a schema: `import "x.proto"` is not read as a file edge yet
    { .lang = Lang::Smali, .classArrowSignatureKeys = true, .statementsAfterSignature = true, .hashComment = true },
    { .lang = Lang::Zig, .defScopeWalker = DefScopeWalker::Zig, .valueBoundContainers = true, .prefixedTestDecl = true, .verbatimIdentifierCaptures = true,
      .quotedIdentifiers = QuotedIdentifier::ZigAt, .lexicalBareCalls = true,
      .testRunnerEntry = TestRunnerEntry::ZigTestDecl, .api = { .mark = ApiMark::Keyword, .words = kApiZigWords } },
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    // Optional grammar. `pkg::f` and `Cls::m` are the language's own member spelling. Package imports and `include are not
    // read as file edges (DepDialect::None), so fileEdges stays Unmeasured and coupling verbs disclose no_file_edges=.
    // A class's `extends` base is a tags.scm @reference.base capture. The function LOC bar judges functions and tasks only.
    { .lang = Lang::SystemVerilog, .defScopeWalker = DefScopeWalker::SystemVerilog, .basesAsCaptures = true, .superClassHandle = true, .typeDeclarationAliases = true, .typeParameterBaseDropped = true, .singleBaseClass = true, .itemsAfterHeader = true, .controlViaKeywordFacts = true, .locBarCallablesOnly = true, .memberSeparator = "::" },
#endif
} };

/// The index of the first row that is not at its own Lang index, or the table size when every row is.
template<std::size_t N>
constexpr std::size_t firstMisorderedRow( const std::array<LangFacts, N>& table ) noexcept
{
    const auto misplaced = std::ranges::find_if( table, [ expected = std::size_t( 0 ) ]( const LangFacts& row ) mutable
                                                 { return static_cast<std::size_t>( static_cast<Lang>( row.lang ) ) != expected++; } );
    return static_cast<std::size_t>( misplaced - table.begin() );
}
static_assert( firstMisorderedRow( kLangFacts ) == kLangCount, "kLangFacts: one row per Lang, in enum order — the compiler's note 'evaluates to A == B' gives the first row out of place as A (B = kLangCount)" );

/// The row of `l`; a value past the enum (a corrupt cache byte) reads the all-default row.
inline constexpr LangFacts langFacts( Lang l ) noexcept
{
    return enumTableAt( kLangFacts, l, LangFacts { .lang = Lang::Unknown } );
}

// Slice 6c compile-time assertions: verify all 5 columns against the exact original language sets for every Lang.
static_assert( []() constexpr
{
    for( std::size_t i = 0; i < kLangCount; ++i )
    {
        const Lang l = static_cast<Lang>( i );
        const bool expectedImplicit = ( l == Lang::Java || l == Lang::Kotlin || l == Lang::CSharp ||
                                        l == Lang::Swift || l == Lang::Cpp || l == Lang::Ruby );
        const bool expectedMemberNeverReachesFree = ( l == Lang::Python || l == Lang::Go || l == Lang::Cpp ||
                                                     l == Lang::Rust || l == Lang::Ruby || l == Lang::Java ||
                                                     l == Lang::CSharp || l == Lang::Swift );
        const bool expectedModuleCallReachesFnsOnly = ( l == Lang::Go );
        const bool expectedClassNameReceiver = ( l == Lang::JavaScript || l == Lang::TypeScript ||
                                                l == Lang::Python || l == Lang::Java || l == Lang::Kotlin ||
                                                l == Lang::CSharp || l == Lang::Swift );
        const bool expectedHashComment = ( l == Lang::Python || l == Lang::Bash || l == Lang::Ruby ||
                                           l == Lang::Elixir || l == Lang::Toml || l == Lang::Yaml ||
                                           l == Lang::GDScript || l == Lang::Smali );

        const auto& f = kLangFacts[ i ];
        if( f.implicitReceiver != expectedImplicit ) return false;
        if( f.memberNeverReachesFreeFunction != expectedMemberNeverReachesFree ) return false;
        if( f.moduleCallReachesFunctionsOnly != expectedModuleCallReachesFnsOnly ) return false;
        if( f.classNameReceiver != expectedClassNameReceiver ) return false;
        if( f.hashComment != expectedHashComment ) return false;
    }
    return true;
}(), "Slice 6c: all 5 columns in kLangFacts must match the exact original language predicate sets" );
static_assert( !langFacts( Lang::Unknown ).implicitReceiver && !langFacts( Lang::Unknown ).memberNeverReachesFreeFunction );

// Slice 6d compile-time assertions (PR 1/2): LangFacts' five columns that replaced the per-Lang predicates — localsCounted,
// evCounted, macroReparse, valueUsesArmed and constNeedsScreamingGate — match, for every Lang, the sets those now-deleted
// functions spelled. localsCounted and evCounted are DIFFERENT columns on purpose: C and C++ are in both, ObjC and Lua are in
// evCounted alone, and a language in neither (Bash, PHP, Elixir, Dart, Kotlin) says nothing for both.
static_assert( []() constexpr
{
    for( std::size_t i = 0; i < kLangCount; ++i )
    {
        const Lang l = static_cast<Lang>( i );
        const bool expectedLocalsCounted = ( l == Lang::Cpp || l == Lang::C );
        const bool expectedEvCounted = ( l == Lang::Cpp || l == Lang::C || l == Lang::ObjC || l == Lang::Python ||
                                         l == Lang::TypeScript || l == Lang::JavaScript || l == Lang::Go || l == Lang::Rust ||
                                         l == Lang::Swift || l == Lang::Java || l == Lang::Ruby || l == Lang::CSharp || l == Lang::Lua );
        const bool expectedMacroReparse = ( l == Lang::Cpp || l == Lang::C || l == Lang::ObjC );
        const bool expectedValueUsesArmed = ( l == Lang::Cpp || l == Lang::ObjC || l == Lang::Python );
        const bool expectedConstNeedsScreamingGate = ( l == Lang::TypeScript || l == Lang::JavaScript || l == Lang::Ruby ||
                                                       l == Lang::Java || l == Lang::CSharp || l == Lang::C || l == Lang::Cpp );

        const auto& f = kLangFacts[ i ];
        if( f.localsCounted != expectedLocalsCounted ) return false;
        if( f.evCounted != expectedEvCounted ) return false;
        if( f.macroReparse != expectedMacroReparse ) return false;
        if( f.valueUsesArmed != expectedValueUsesArmed ) return false;
        if( f.constNeedsScreamingGate != expectedConstNeedsScreamingGate ) return false;
    }
    return true;
}(), "Slice 6d: localsCounted, evCounted, macroReparse, valueUsesArmed and constNeedsScreamingGate in kLangFacts must match the exact language sets the five predicates held" );
static_assert( !langFacts( Lang::Unknown ).localsCounted && !langFacts( Lang::Unknown ).evCounted && !langFacts( Lang::Unknown ).macroReparse
                   && !langFacts( Lang::Unknown ).valueUsesArmed && !langFacts( Lang::Unknown ).constNeedsScreamingGate );
static_assert( !langFacts( static_cast<Lang>( 99 ) ).localsCounted && !langFacts( static_cast<Lang>( 99 ) ).evCounted
                   && !langFacts( static_cast<Lang>( 99 ) ).macroReparse && !langFacts( static_cast<Lang>( 99 ) ).valueUsesArmed
                   && !langFacts( static_cast<Lang>( 99 ) ).constNeedsScreamingGate );
static_assert( langFacts( Lang::ObjC ).evCounted && !langFacts( Lang::ObjC ).localsCounted,
               "localsCounted and evCounted are two columns: ObjC has the second and not the first (model.h's own fast-follow note)" );

// #892 compile-time assertion: preprocessorDefine is the sixth predicate of slice 6d (macroRefLang, formerly in model.h, which could not read this
// table until lang.h became the leaf). It must match, for every Lang, the exact set the function held: { Cpp, C, ObjC }. It is NOT macroReparse,
// whose list is the same today: macroReparse is a parse-repair rule (three grammars derail on a semicolon-less member macro), this one is "the
// language has `#define`"; a C-family grammar that had one and not the other would split them.
static_assert( []() constexpr
{
    for( std::size_t i = 0; i < kLangCount; ++i )
    {
        const Lang l = static_cast<Lang>( i );
        const bool expectedPreprocessorDefine = ( l == Lang::Cpp || l == Lang::C || l == Lang::ObjC );
        if( kLangFacts[ i ].preprocessorDefine != expectedPreprocessorDefine ) return false;
    }
    return true;
}(), "#892: preprocessorDefine in kLangFacts must match the exact language set macroRefLang held: Cpp, C, ObjC" );
static_assert( !langFacts( Lang::Unknown ).preprocessorDefine && !langFacts( static_cast<Lang>( 99 ) ).preprocessorDefine );

/// The inverse of memberNeverReachesFreeFunction (CPP-FREE-VS-MEMBER): an unqualified call binds a free function only when the
/// caller's translation unit DECLARES it — in the caller's own file or a file it includes, as the body or as a prototype. A
/// namesake defined in a source file the caller never includes, with no prototype in reach, is not what the call names (graph.h
/// FreeDeclReach). C++; C keeps its own reach rules (FE-A).
inline constexpr std::array<Lang, 1> kBareCallNeedsDeclaration = { Lang::Cpp };
static_assert( std::ranges::find( kBareCallNeedsDeclaration, Lang::Cpp ) != kBareCallNeedsDeclaration.end() && langFacts( Lang::Cpp ).implicitReceiver
                   && std::ranges::find( kBareCallNeedsDeclaration, Lang::Unknown ) == kBareCallNeedsDeclaration.end(),
               "CPP-FREE-VS-MEMBER: the declaration rule is read on the implicit-receiver path of the resolve loop" );
static_assert( !langFacts( Lang::Unknown ).moduleCallReachesFunctionsOnly && !langFacts( Lang::Unknown ).classNameReceiver && !langFacts( Lang::Unknown ).hashComment );
static_assert( !langFacts( static_cast<Lang>( 99 ) ).implicitReceiver && !langFacts( static_cast<Lang>( 99 ) ).hashComment );

// The edge-bridging family of `l` (task D's table, folded into the facts row per CONTRIBUTING's
// one-row-per-language rule): langFamilyOf(a) == langFamilyOf(b) is exactly the bare-name admission
// graph.h's langCompatible decides — {C, C++, ObjC} share a world, {Java, Kotlin} share one, every
// other language is alone. The display order's SECOND tier reads this: a middle ground between "this
// language" and "all languages", never a synonym for either. The pair-for-pair equivalence assert in
// graph.h proves the data cannot quietly drift from the edge rule it mirrors — the derived-table lesson
// the repo already learned once (htmlexport's langColor carried 9 keys against langTag's 19).
constexpr std::uint8_t langFamilyOf( Lang l ) noexcept
{
    const std::size_t i = static_cast<std::size_t>( l );
    return i < kLangCount ? static_cast< std::uint8_t >( static_cast< std::size_t >( langFacts( l ).edgeFamily.value_or( l ) ) )
                          : static_cast< std::uint8_t>( i );   // past the enum: its own singleton, like isCodeLang
}

/// RUST-USE-PRINT-NAMESPACE: the languages whose call site never names a trait. A call names a function, a tuple struct or a tuple
/// variant; a trait's method is called by the METHOD's name (`Print::print( x )`, `x.print()`), so `Print( x )` over an in-tree
/// `trait Print` is no call of it (graph.h siteNamespaceCompatible). Rust.
inline constexpr std::array<Lang, 1> kCallNeverNamesTrait = { Lang::Rust };
/// GO-KIND-VETO: the languages where a selector reaches a TYPE only through a module alias (`pkg.T( v )`, a conversion the alias
/// proves), so a name-only member call (`local.Type()`) never names an in-tree type (graph.h, beside memberNeverReachesFreeFunction). Go.
inline constexpr std::array<Lang, 1> kSelectorTypeOnlyByModule = { Lang::Go };
static_assert( langFacts( Lang::Go ).memberNeverReachesFreeFunction && langFacts( Lang::Go ).moduleCallReachesFunctionsOnly,
               "GO-KIND-VETO is read inside the memberNeverReachesFreeFunction erase, on a call no module alias proved" );

// LangFacts::leadingDocstring's line form (hopbody.h bodyStatementLines, quality.h codeLinesInBody, forliteral.h): the triple quote
// that opens a Python docstring on this trimmed line (after an optional r/u/b/f prefix), a single quote for a
// one-line '…' / "…" docstring, or "" when the line is not a string literal.
inline constexpr std::string_view pythonDocstringQuote( std::string_view t ) noexcept
{
    std::size_t k = 0;
    while( k < t.size() && k < 2 && std::string_view( "rRuUbBfF" ).find( t[k] ) != std::string_view::npos )
    {
        ++k;
    }
    const std::string_view q = t.substr( k );
    for( const std::string_view open : { std::string_view( "\"\"\"" ), std::string_view( "'''" ), std::string_view( "\"" ), std::string_view( "'" ) } )
    {
        if( q.starts_with( open ) )
        {
            return open;
        }
    }
    return {};
}


}   // namespace rw
