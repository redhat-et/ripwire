#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings


// lintrules.h — user-extensible lint rules, ast-grep style (Wave 4 #2). Load a directory of YAML
// rule files; each rule is a tree-sitter s-expression run through the EXISTING astQuery engine over
// files of one language, and every @-capture hit becomes a finding tagged with the rule's id /
// severity / message. This is a LOADER + a POST-FILTER only — it emits nothing itself; main.cpp owns
// the <lint> XML, so user findings share the built-ins' shape, sort, and escaping.
//
// Zero new dependencies: the YAML we accept is a tiny, fixed SUBSET, not a general YAML document —
//   - a top-level sequence of list items, each introduced by "- " at column 0
//   - within an item, "key: value" scalar fields (id | language | severity | message)
//   - one multi-line "query: |" block whose body is the indented lines that follow
// Anything outside this shape is a malformed rule → alert (file+line) + SKIP that file, keep going.
// We parse exactly this shape by hand; we do NOT try to be a YAML engine.
//
// Style: Allman braces; spaces inside parens; graceful degrade (never throw — the whole pipeline must
// survive a malformed rules dir); index-vs-count naming; declarative tables over switch chains.

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>              // std::getenv — RIPWIRE_QD_CONSTRUCTS_VERIFY
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "model.h"              // Lang enum
#include "langfacts.h"          // LangFacts::fileEdges — which languages can carry a file edge
#include "depdialect.h"         // DepDialect + dependencyDialect — moved out of here for #358
#include "ingest.h"             // AstQuerySpec, AstMatch, astQuery, IngestResult
#include "docparse.h"           // detail::readWholeFile — THE canonical whole-file byte read; never re-rolled
#include "infra/namesplit.h"   // namesplit::stripQuotePair — THE canonical quote-strip; never re-rolled
#include "infra/Diagnostics.h"  // DISCLOSE (no-op in release; the fprintf below is the visible line)
#include "infra/tablelookup.h"   // findByField
#include "infra/fileSetStore.h" // FileAdjacency: dependencyMeasure reads the file graph
#include "infra/strkern.h"   // strkern::asciiLower / lowerAsciiCopy — the house A-Z fold (one place per feature family)

namespace rw
{

// ── the parsed shape ────────────────────────────────────────────────────────────────────────────
// One user rule = one finding source. `tag` is a synthetic unique key ("<file>#<index>") threaded
// through astQuery's per-spec tag so results route back to THIS rule; id/severity/message are what
// the user wrote and what we emit. `lang` is the file-language this rule's query applies to.
struct LintRule
{
    std::string id;          // rule id — the emitted rule=" " and the human handle
    std::string severity;    // info | warn | error (validated; defaults to "warn")
    std::string message;     // the finding message (may be empty)
    std::string query;       // the tree-sitter s-expression (as written, newlines preserved)
    std::string tag;         // synthetic unique routing key (never emitted)
    Lang        lang = Lang::Cpp;   // which file-language the query runs over
    std::size_t queryKeyIndent = 0; // indent of the current block-scalar key (scratch: body must indent deeper)

    // ── phase-2 combinators (Wave 4 #2 phase 2) — pure span-algebra constraints over the SAME astQuery
    // engine, zero dataflow. Each entry is a tree-sitter query; repeated keys accumulate → AND-ed. A
    // candidate span (the main query's collapsed @hit) is filtered against each constraint's span set:
    //   inside:      KEEP the candidate iff it is fully contained in ≥1 span of EVERY inside query
    //   not-inside:  DROP the candidate iff it is fully contained in ≥1 span of ANY not-inside query
    //   not-matches: DROP the candidate iff a span of ANY not-matches query EQUALS or fully covers it
    std::vector<std::string> inside;      // AND: candidate must sit inside one match of each
    std::vector<std::string> notInside;   // OR:  candidate dropped if inside any match of any
    std::vector<std::string> notMatches;  // OR:  candidate dropped if any match equals/covers it
};

// severity → its emitted sev=" " string, validated against this closed set (declarative, not a switch).
inline constexpr std::array<std::string_view, 3> kLintSeverities = { "info", "warn", "error" };
inline bool isValidSeverity( std::string_view s ) noexcept
{
    for( std::string_view v : kLintSeverities )
    {
        if( v == s )
        {
            return true;
        }
    }
    return false;
}

// language token (as written in `language:`) → Lang enum. Declarative table, not an if-chain. Only the
// grammar-bearing CODE languages are accepted (Markdown has no tree-sitter grammar → no AST rules; JSON/TOML/YAML
// are data). The table lives at namespace scope, with a DEDUCED extent, so main.cpp's registration asserts can read
// it: a spelled extent turns a forgotten row into a zero-filled { "", Cpp } tail that compiles silently.
struct LangTokenRow
{
    std::string_view name;
    Lang             lang;
};
inline constexpr LangTokenRow kLangTokenRows[] = {
    { "cpp",        Lang::Cpp        },
    { "python",     Lang::Python     },
    { "typescript", Lang::TypeScript },
    { "go",         Lang::Go         },
    { "rust",       Lang::Rust       },
    { "swift",      Lang::Swift      },
    { "objc",       Lang::ObjC       },
    { "javascript", Lang::JavaScript },
    { "bash",       Lang::Bash       },
    { "java",       Lang::Java       },
    { "ruby",       Lang::Ruby       },
    { "csharp",     Lang::CSharp     },
    { "c",          Lang::C          },
    { "php",        Lang::Php        },
    { "lua",        Lang::Lua        },
    { "elixir",     Lang::Elixir     },
    { "dart",       Lang::Dart       },
    { "kotlin",     Lang::Kotlin     },
    { "gdscript",   Lang::GDScript   },
    { "clojure",    Lang::Clojure    },
    { "clj",        Lang::Clojure    },
    { "smali",      Lang::Smali      },
    { "zig",        Lang::Zig        },
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    { "systemverilog", Lang::SystemVerilog },
    { "verilog",    Lang::SystemVerilog },
#endif
};

/// Parse a supported language token; assign out only on success and otherwise return false.
inline bool langFromToken( std::string_view tok, Lang& out ) noexcept
{
    for( const LangTokenRow& r : kLangTokenRows )
    {
        if( r.name == tok )
        {
            out = r.lang;
            return true;
        }
    }
    return false;
}

// file extension → Lang, mirroring ingest_crawl.h's kLangTable so we can bucket a finding's file by language WITHOUT
// reaching into ingest internals (lookupLang is not exported, and kLangTable names the tree-sitter grammars).
//
// THE MIRROR IS CHECKED, NOT KEPT BY HAND. ingest_crawl.h asserts, in the one translation unit that sees both tables,
// that every CODE row of kLangTable appears here with the same Lang, that no data/doc row does, and that every row here
// names a kLangTable row. That check found the table five CODE extensions short of the crawl on main: `.metal`, `.cu`
// and `.cuh` (C++ on the C++ and CUDA grammars) and `.pyi` and `.phtml` (Python and PHP). The index parses all five
// under their language, and langOfPath called them Unknown. So a `language: cpp` rule silently dropped every match in a
// CUDA or Metal file, `--deps`/`--arch` left them out of the dependency denominator, --nonlocal-state left `.pyi` stubs
// and Metal/CUDA state unanalysed while never naming them unanalysed, and a `.phtml` corpus was not disclosed as PHP.
// atoms.h carried a private workaround for the first three. The check also found `.hxx` HERE and not in the crawl, whose
// then-missing row made this one unreachable, so it was dropped; the crawl now admits `.hxx` (A4, lane/small-fixes-0917),
// and the same check requires the row back.
//
// A header (.h) is Cpp here, the same conservative choice kLangTable makes (`.h` ownership is inherently ambiguous; see
// model.h's Lang-enum comment). Documented degrade: an ObjC .h rule may not match, so prefer .m/.mm fixtures for ObjC.
// `.c` (L3) is its OWN language, NOT Cpp.
struct LintExtRow
{
    std::string_view ext;
    Lang             lang;
};
inline constexpr LintExtRow kLintExtRows[] = {
    { ".cpp", Lang::Cpp }, { ".cc", Lang::Cpp }, { ".cxx", Lang::Cpp }, { ".metal", Lang::Cpp }, { ".cu", Lang::Cpp }, { ".cuh", Lang::Cpp },
    { ".h", Lang::Cpp }, { ".hpp", Lang::Cpp }, { ".hh", Lang::Cpp }, { ".hxx", Lang::Cpp }, { ".c", Lang::C },
    { ".py", Lang::Python }, { ".pyi", Lang::Python },
    { ".go", Lang::Go },
    { ".rs", Lang::Rust },
    { ".ts", Lang::TypeScript }, { ".tsx", Lang::TypeScript }, { ".mts", Lang::TypeScript }, { ".cts", Lang::TypeScript },
    { ".astro", Lang::TypeScript },
    { ".swift", Lang::Swift },
    { ".m", Lang::ObjC }, { ".mm", Lang::ObjC },
    { ".js", Lang::JavaScript }, { ".jsx", Lang::JavaScript }, { ".mjs", Lang::JavaScript }, { ".cjs", Lang::JavaScript },
    { ".sh", Lang::Bash }, { ".bash", Lang::Bash }, { ".zsh", Lang::Bash },
    { ".java", Lang::Java },
    { ".rb", Lang::Ruby }, { ".rake", Lang::Ruby }, { ".jbuilder", Lang::Ruby },
    { ".cs", Lang::CSharp },
    { ".php", Lang::Php }, { ".phtml", Lang::Php },
    { ".lua", Lang::Lua },
    { ".ex", Lang::Elixir }, { ".exs", Lang::Elixir },
    { ".dart", Lang::Dart },
    { ".kt", Lang::Kotlin },
    { ".gd", Lang::GDScript },
    { ".clj", Lang::Clojure }, { ".cljs", Lang::Clojure }, { ".cljc", Lang::Clojure }, { ".bb", Lang::Clojure },
    { ".smali", Lang::Smali },
    { ".zig", Lang::Zig },
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    { ".sv", Lang::SystemVerilog }, { ".svh", Lang::SystemVerilog }, { ".v", Lang::SystemVerilog }, { ".vh", Lang::SystemVerilog },
#endif
};

// The extensions of PROGRAMMING languages this build may not index: one table for every reader of the crawl's unsupported-ext rows
// that wants code only (arch.h archUnindexedCodeExt: a FROM-side file no rule could judge; answergrade.h unindexedSites: a line there
// may be a caller). The unsupported-ext population also holds .txt, .css, .html, lock files, snapshots and every other text file
// nothing reads; none carries an import a layering rule judges, and a whole-word mention there is not a call (audit 1227 fix round 1:
// 0 of 40 hand-graded --impact / --callers changes on three trees were code). An entry this build does index is inert (the crawl never
// rows it as unsupported): .cuh, and .sv / .v under the optional SystemVerilog grammar. .scm is left OUT on purpose: in a code tree it
// is overwhelmingly tree-sitter query files (`#eq?` predicates), not Scheme. Lower-case with the leading dot: SkippedFile::ext's spelling
// (so `.s` covers `.S`). Fix round 2 (rev-h1b fxe): Cython (.pyx .pxd .pxi), assembly (.s .asm), Bats tests, OpenCL, SWIG interfaces
// (.i .swg), Gradle / Kotlin scripts, fixed-form and later Fortran, Ada bodies and Perl XS hold calls too. Templates (.jinja .hbs ...)
// and .sql stay OUT of this table: the zero-caller floor reads code only (zulip .hbs x357, sqlfluff .sql x3026 were its noise).
inline constexpr std::array<std::string_view, 65> kUnindexedCodeExts = {{
    ".scala", ".sc", ".hs", ".lhs", ".ml", ".mli", ".fs", ".fsi", ".fsx", ".vb", ".zig", ".nim", ".jl", ".r", ".pl", ".pm",
    ".groovy", ".erl", ".hrl", ".cr", ".d", ".f90", ".f95", ".pas", ".adb", ".ads", ".cob", ".cbl", ".vue", ".svelte", ".astro",
    ".elm", ".purs", ".rkt", ".lisp", ".el", ".coffee", ".hx", ".sol", ".tcl", ".v", ".sv", ".vhd",
    ".hip", ".inl", ".ipp", ".tcc", ".cuh",
    ".pyx", ".pxd", ".pxi", ".s", ".asm", ".bats", ".cl", ".i", ".swg", ".kts", ".gradle", ".f", ".for", ".f03", ".f08", ".ada", ".xs",
}};
inline bool isUnindexedCodeExt( std::string_view ext ) noexcept
{
    return isOneOf( ext, kUnindexedCodeExts );
}
// Not code, but read by the callers grade's scan too: config formats whose values name a callable that a tool runs (setuptools
// `entry_points` in setup.cfg, pytest / tox plugin and hook keys in .ini). answergradecheck (A2) `tool = pkg.lib:cfg_entry`.
inline constexpr std::array<std::string_view, 2> kUnindexedEntryPointExts = {{ ".cfg", ".ini" }};
inline bool isUnindexedEntryPointExt( std::string_view ext ) noexcept
{
    return isOneOf( ext, kUnindexedEntryPointExts );
}
// The zero-caller scan's candidates (answergrade.h UnindexedScope::Code), which the crawl rows in CrawlSkips::unindexedCode under its own ceiling
inline bool unindexedCodeCandidateExt( std::string_view ext ) noexcept
{
    return isUnindexedCodeExt( ext ) || isUnindexedEntryPointExt( ext );
}
// Of those, the languages whose identifiers may hold `-` (Lisp family, COBOL): there `fetch-http-handler` is one word, not three.
inline constexpr std::array<std::string_view, 5> kHyphenIdentExts = {{ ".rkt", ".lisp", ".el", ".cob", ".cbl" }};
inline bool hyphenIdentPath( std::string_view path )
{
    const std::size_t dot   = path.rfind( '.' );
    const std::size_t slash = path.rfind( '/' );
    if( dot == std::string_view::npos || ( slash != std::string_view::npos && dot < slash ) )
    {
        return false;
    }
    std::string ext( path.substr( dot ) );
    strkern::lowerAsciiInPlace( ext );
    return isOneOf( ext, kHyphenIdentExts );
}

/// Classify a path by its supported extension, returning Unknown when no extension matches.
inline Lang langOfPath( std::string_view path ) noexcept
{
    const std::size_t dot = path.rfind( '.' );
    if( dot == std::string_view::npos )
    {
        return Lang::Unknown;
    }
    std::string ext( path.substr( dot ) );
    strkern::lowerAsciiInPlace( ext );

    for( const LintExtRow& r : kLintExtRows )
    {
        if( r.ext == ext )
        {
            return r.lang;
        }
    }
    return Lang::Unknown;
}

// §P9.4: which languages can appear as a NODE in the #include/import dependency graph at all — a file
// whose language has no include/import syntax (or no grammar) can never be a source or a meaningful
// target of a physical dependency edge, so counting it in `--deps <health>`'s N or `--arch`'s
// propagation_cost N dilutes both toward 0 for no structural reason (measured on this repo: 385 of 760
// files are .sh/.md, nccd=0.27 "horizontal" over all files vs ~1.1-1.25 "vertical" over the 233 C-family
// files alone — the denominator was making the verdict, not the arithmetic). Derived empirically from the
// current extractors: `@import.path` in each language's tags.scm, normalised in ingest_importcap.h, covers the C family
// (Cpp/C/ObjC's preproc_include/#import), TS/JS (import_statement / export_statement source and the require/import
// call), Python (import_statement/import_from_statement), Go (the whole import_declaration) and C# (the whole
// using_directive). ingest_relations.h's captureIncludes walk still covers Rust (use_declaration/mod_item), Swift and
// Java (their shared import_declaration SPELLING — Java is best-effort resolved), Kotlin (import_header), PHP
// (namespace_use_declaration), Bash (command), Lua (function_call) and Ruby (call/superclass). Elixir's
// alias/import/require/use are captured in the tags pass by ElixirContext (ingest_elixir.h), not by the walk.
//
// kParserVer 81 (the four-language import round) ADDED Bash/Ruby/Lua/Elixir. Each now has its own
// branch in directiveTargetOf and its own Step-A in resolve.h, so each is a real node in this graph:
//   Bash    `source FILE` / `. FILE`   — a LITERAL path (no name→path convention to model at all)
//   Lua     `require "a.b"`            — package.path's dotted convention (`a.b` → `a/b.lua`)
//   Ruby    `require_relative` / `require` — path-relative, and a bounded load-path probe; parser version 82
//           adds the CONSTANT spellings a Rails codebase actually depends through — `class X < Base`,
//           include/extend/prepend, `autoload :Name` — resolved through the corpus's own class/module
//           index (resolve.h::RubyConstantIndex), never by a name→path convention; parser version 83 adds
//           the constant RECEIVER (`User.find`), one directive per (file, nesting, spelling)
//   Elixir  `alias`/`import`/`require`/`use` — resolved through the corpus's OWN defmodule index
// The paragraph this replaced said the opposite ("`require "mod"` LOOKS like an import and is not one")
// and was TRUE of the extractor, never of the language: a Lua `require` is dispatched through
// package.loaders onto a FILE, and reading it as an ordinary global call is what made a 695-file Lua or
// Ruby tree report `<deps files="0">` — the same shape, and the same wrong conclusion, as webpack's
// CommonJS `require` before kParserVer 71. THIS COMMENT IS THE DENOMINATOR'S DOCUMENTATION: every number
// derived from it (ccd/acd/nccd, propagation_cost, dep_files=) MOVES on a corpus holding these four
// languages, in the direction of counting files that were always structurally able to carry an edge.
//
// MARKDOWN stays FALSE, and its exclusion is now explicit rather than a side effect of having no
// extractor. Markdown DOES mint doc→doc edges (`[B](b.md)` is captured, and shows up as a `<c>` in the
// map), so "no import syntax" is simply not the reason. The reason is that `--deps`/`--arch` measure
// PROPAGATION COST — "how far does a change to this file travel" — and a README that links twelve design
// docs is not twelve files' worth of change amplification: docs are read, not compiled, and a doc link
// obliges no rebuild, no re-test and no re-review of the target. Counting them would put a hub with
// ~O(all docs) fan-out into the same N² closure as a header, which is exactly the denominator distortion
// the §P9.4 restriction exists to prevent. The doc→doc edges remain in the MAP (where they answer "what
// does this document reference"); they are excluded from the DEPENDENCY verbs on purpose.
// JSON/TOML/YAML stay FALSE for the original reason, unchanged: TOML LOOKS like a counterexample because
// a Cargo.toml [dependencies] table names real dependencies. They are PACKAGE deps, not the physical
// file-include edges this graph is built from, and inventing a node for one would put a name with no
// in-repo file behind it into a denominator that propagation_cost divides by.
//
// The predicate itself is `dependencyDialect( l ) != DepDialect::None` (depdialect.h): the capable set and the dialect map were two switches
// that agreed on every enumerator, so slice 6d (#490) deleted the copy. DART and GDSCRIPT, the two languages with code and no capability,
// are decided by name in depdialect.h, with the paragraph that records why.

// DepDialect + dependencyDialect now live in depdialect.h: the import-capture round (#358) picks a
// specifier normaliser per dialect from the ingest TU, which cannot include this header. The enum's
// rationale moved with it, unchanged.

// Could a physical dependency edge exist between a file of language `a` and one of language `b`, in
// EITHER direction? Both sides must be dependency-capable AND share a dialect. Bash is the one language
// whose resolver probes a written path with no extension ladder (`source ./config`), so it CAN in
// principle land on a file this predicate calls a different dialect; that direction under-claims (the
// pair reads "not defined" instead of "not surprising"), which is the safe way to be wrong here — the
// alternative over-claims hidden coupling, which is the finding §A9.3 removed.
inline bool dependencyPairCapable( Lang a, Lang b ) noexcept
{
    const DepDialect da = dependencyDialect( a );
    return da != DepDialect::None && da == dependencyDialect( b );
}

// The terse labels of the languages a predicate holds for, comma-joined in Lang-enum order, so an answer's bytes never depend on file order.
template<class Pred>
inline std::string langTagsWhere( Pred holds )
{
    std::string      out;
    std::string_view sep;
    for( std::size_t i = 0; i < kLangCount; ++i )
    {
        if( holds( Lang( i ) ) )
        {
            out.append( sep ).append( langTag( Lang( i ) ) );
            sep = ",";
        }
    }
    return out;
}

// The capable SET, as the terse output labels, comma-joined in Lang-enum order — derived from
// dependencyDialect() and langTag() so it can never drift from the predicate it documents. `--deps
// <health dep_langs=>` publishes it: a `dep_files=` denominator that changed between two releases is
// otherwise an unexplained number, and this makes the set that produced it readable off the same line.
inline std::string dependencyCapableLangTags()
{
    return langTagsWhere( []( Lang l ) { return l != Lang::Unknown && dependencyDialect( l ) != DepDialect::None; } );
}

// One mask, built once, shared by --deps <health> (graph.h::dependencyHealth) and --arch's
// propagation_cost (arch.h::dsmPropagationCost) so the two verbs' N is provably the SAME denominator —
// the plan's explicit requirement, not just a coincidence of two independent counts.
inline std::vector<char> dependencyCapableMask( const IngestResult& ing )
{
    std::vector<char> mask( ing.files.size(), 0 );
    for( std::size_t f = 0; f < ing.files.size(); ++f )
    {
        mask[f] = dependencyDialect( langOfPath( ing.files[f] ) ) != DepDialect::None ? 1 : 0;
    }
    return mask;
}

// Lane arch-honest: the files of this index in a language that cannot carry a file edge (LangFacts::fileEdges), the count and the
// languages. Every coupling number over them is unknown, not zero. Absent from an answer when files == 0, so a tree with no such
// file is byte-identical to the build before it.
struct NoFileEdgeFiles
{
    std::size_t   files = 0;
    std::uint32_t langs = 0;   // bit i = Lang( i )
};
static_assert( kLangCount <= 32, "NoFileEdgeFiles::langs is one bit per Lang" );

inline bool langHasNoFileEdges( Lang lang ) noexcept
{
    return langFacts( lang ).fileEdges == FileEdges::Unmeasured;
}
inline std::uint32_t noFileEdgeLangBit( Lang lang ) noexcept
{
    return langHasNoFileEdges( lang ) ? std::uint32_t( 1 ) << static_cast<std::uint32_t>( lang ) : 0;
}
inline NoFileEdgeFiles noFileEdgeFiles( const IngestResult& ing )
{
    NoFileEdgeFiles out;
    for( const auto& path : ing.files )
    {
        if( const std::uint32_t bit = noFileEdgeLangBit( langOfPath( path ) ); bit != 0 )
        {
            ++out.files;
            out.langs |= bit;
        }
    }
    return out;
}
// The value of no_file_edges=.
inline std::string noFileEdgeLangTags( std::uint32_t langs )
{
    return langTagsWhere( [ langs ]( Lang l ) { return ( ( langs >> static_cast<std::uint32_t>( l ) ) & 1u ) != 0; } );
}
// no_file_edges="go" (present-only, leading space): the one spelling every row and root that names these languages shares.
inline std::string noFileEdgesAttrXml( std::uint32_t langs )
{
    return langs == 0 ? std::string() : " no_file_edges=\"" + noFileEdgeLangTags( langs ) + "\"";
}

// The files a SYSTEM-level number (ccd, nccd, shape, propagation_cost) can be computed over: dependencyCapableMask minus EVERY file
// in a no-edge language, whether or not it drew an observed edge. An edgeless one sits in the denominator as a cone of one, and with
// enough of them a tangled tree reads horizontal (cockroach: nccd 0.81 printed, ~9.16 over the rest). One that drew an edge (Go across
// a go.mod replace) has a cone that is only a floor, because its other imports are unseen, so it stays out too. The numbers over `mask`
// are then exact over the rest. A tree with no no-edge file gets dependencyCapableMask itself, byte for byte.
// `measuredEdge` says whether any edge has both ends inside `mask`: with none, a cone is a file alone and nothing behind ccd/nccd/shape or
// propagation_cost is a measurement (one edgeless sh file beside masked Go files read propagation_cost 1.000 on a tree with no edge).
struct DependencyMeasure
{
    std::vector<char> mask;                 // 1 = in the denominator
    std::size_t       depFiles = 0;         // mask's population: dep_files=
    std::size_t       masked   = 0;         // no-edge files left out: masked_files=
    bool              measuredEdge = false; // an edge with both ends in mask
};
inline DependencyMeasure dependencyMeasure( const IngestResult& ing, const FileAdjacency& adj )
{
    DependencyMeasure m;
    m.mask = dependencyCapableMask( ing );
    const std::size_t F = m.mask.size();
    for( std::size_t f = 0; f < F; ++f )
    {
        if( m.mask[f] && langHasNoFileEdges( langOfPath( ing.files[f] ) ) )
        {
            m.mask[f] = 0;
            ++m.masked;
        }
    }
    for( std::size_t f = 0; f < adj.size() && f < F && !m.measuredEdge; ++f )
    {
        if( !m.mask[f] ) { continue; }
        for( const std::uint32_t g : adj[f] )
        {
            if( g < F && m.mask[g] ) { m.measuredEdge = true; break; }
        }
    }
    m.depFiles = std::size_t( std::count( m.mask.begin(), m.mask.end(), char( 1 ) ) );
    return m;
}
// healthUnknown / shownPropCost: a system number is withheld exactly when a no-edge file exists and no edge is measured.
inline bool systemNumbersUnknown( const NoFileEdgeFiles& noEdge, const DependencyMeasure& m ) noexcept
{
    return noEdge.files != 0 && !m.measuredEdge;
}

// ── the tiny YAML-subset parser ──────────────────────────────────────────────────────────────────
namespace lintdetail
{

inline std::string_view rtrim( std::string_view s ) noexcept
{
    while( !s.empty() && ( s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n' ) )
    {
        s.remove_suffix( 1 );
    }
    return s;
}
inline std::string_view ltrim( std::string_view s ) noexcept
{
    while( !s.empty() && ( s.front() == ' ' || s.front() == '\t' ) )
    {
        s.remove_prefix( 1 );
    }
    return s;
}
inline std::string_view trim( std::string_view s ) noexcept { return rtrim( ltrim( s ) ); }

// leading-space count (indentation) of a raw line (tabs count as one column each — good enough for the
// block-scalar boundary test; we never mix tabs and spaces in the fixtures).
inline std::size_t indentOf( std::string_view line ) noexcept
{
    std::size_t n = 0;
    while( n < line.size() && ( line[n] == ' ' || line[n] == '\t' ) )
    {
        ++n;
    }
    return n;
}

// strip surrounding matched quotes from a scalar value (either '...' or "..."). No escape processing —
// the values we accept (ids, messages, severities) don't need it. namesplit::stripQuotePair IS this same
// strip (measured: --quality-delta's duplication kind, once #60's jsrunner.h needed a third copy of it).
inline std::string_view unquote( std::string_view v ) noexcept
{
    return namesplit::stripQuotePair( v );
}

}   // namespace lintdetail

// Parse ONE rules file into `rules` (appending). Returns false and leaves a stderr diagnostic (file +
// 1-based line) on the first shape violation — the caller then skips the whole file. `tagPrefix` makes
// each rule's synthetic tag unique across files (the file's basename); `ruleBase` is the running rule
// count so tags stay unique even within a file.
//
// Accepted shape (exactly):
//   - id: NAME                 <- a "- " at column 0 opens a new rule; the rest is its first field
//     language: cpp
//     severity: warn
//     message: some text
//     query: |
//       (s-expression ...)
//       (... multi line ...)
inline bool parseLintRuleFile( const std::string& path, std::string_view src, std::vector<LintRule>& rules )
{
    using namespace lintdetail;

    // Split into raw lines (keep line numbers 1-based for diagnostics).
    std::vector<std::string_view> lines;
    {
        std::size_t start = 0;
        for( std::size_t i = 0; i <= src.size(); ++i )
        {
            if( i == src.size() || src[i] == '\n' ) { lines.emplace_back( src.data() + start, i - start ); start = i + 1; }
        }
    }

    const auto badLine = [ & ]( std::size_t lineNo, const char* why ) -> bool
    {
        rw::emitTo( stderr, "ripwire: lint-rules: {}:{}: {} — file skipped\n", path.c_str(), lineNo + 1, why );
        DISCLOSE( "lint-rules: malformed rule file skipped" );
        return false;
    };

    std::vector<LintRule> parsed;   // stage locally; only commit to `rules` if the whole file is clean
    LintRule*             cur = nullptr;
    bool                  inQuery = false;      // inside a `<key>: |` block (query / inside / not-inside / not-matches)
    std::size_t           queryIndent = 0;      // the block's minimum body indent (first body line sets it)
    bool                  sawQueryLine = false;
    std::string           queryBuf;
    std::string*          queryDest = nullptr;  // where the flushed block body lands (a field, or a pushed-back vector slot)

    const auto flushQuery = [ & ]()
    {
        if( cur && inQuery && queryDest )
        {
            *queryDest = rtrim( queryBuf ); // trailing newline trimmed; interior preserved
        }
        inQuery = false;
        sawQueryLine = false;
        queryIndent = 0;
        queryBuf.clear();
        queryDest = nullptr;
    };

    for( std::size_t li = 0; li < lines.size(); ++li )
    {
        const std::string_view raw = lines[li];

        // Inside a block scalar: a line is body if it is blank OR indented deeper than the "query:" key.
        if( inQuery )
        {
            const std::string_view noNl = rtrim( raw );
            const bool             blank = trim( noNl ).empty();
            const std::size_t      ind   = indentOf( raw );
            const bool             isBody = blank || ind > cur->queryKeyIndent;
            if( isBody )
            {
                if( !sawQueryLine ) { queryIndent = blank ? 0 : ind; sawQueryLine = true; }
                // strip exactly the block's base indent from each body line; keep deeper indent (nested s-exprs)
                std::string_view body = raw;
                for( std::size_t k = 0; k < queryIndent && !body.empty() && ( body.front() == ' ' || body.front() == '\t' ); ++k )
                {
                    body.remove_prefix( 1 );
                }
                queryBuf.append( body );
                queryBuf.push_back( '\n' );
                continue;
            }
            flushQuery();   // dedent → block ended; fall through to normal handling of this line
        }

        const std::string_view content = trim( raw );
        if( content.empty() )
        {
            continue; // blank line between items — ignore
        }
        if( content.front() == '#' )
        {
            continue; // full-line comment — ignore
        }

        // A new rule opens with "- " at column 0 (no leading indent).
        const std::size_t ind = indentOf( raw );
        std::string_view  keyPart;
        if( ind == 0 && content.size() >= 2 && content[0] == '-' && ( content[1] == ' ' || content[1] == '\t' ) )
        {
            flushQuery();
            parsed.emplace_back();
            cur     = &parsed.back();
            keyPart = trim( content.substr( 1 ) );      // the field after "- "
        }
        else if( ind == 0 && content == "-" )
        {
            flushQuery();
            parsed.emplace_back();
            cur = &parsed.back();
            continue;                                    // "- " alone: the field is on following lines
        }
        else
        {
            if( cur == nullptr )
            {
                return badLine( li, "content before any '- ' list item" );
            }
            keyPart = content;                           // an item field line ("key: value")
        }

        // keyPart is "key: value" (value may be empty, or "|" to open a block scalar).
        const std::size_t colon = keyPart.find( ':' );
        if( colon == std::string_view::npos )
        {
            return badLine( li, "expected 'key: value'" );
        }
        const std::string_view key = trim( keyPart.substr( 0, colon ) );
        const std::string_view val = trim( keyPart.substr( colon + 1 ) );

        // A block-scalar or inline query lands in `dest`. Opening a "| block" arms the block-scalar state
        // pointed at `dest`; an inline value writes it directly. `dest` MUST stay valid until flushQuery —
        // for the combinator vectors we push_back first, then hand the stable back() slot's address here.
        const auto takeQuery = [ & ]( std::string* dest, const char* whatNeedsValue ) -> bool
        {
            if( val == "|" || val == "|-" || val == "|+" )
            {
                inQuery = true;  sawQueryLine = false;  queryIndent = 0;  queryBuf.clear();
                queryDest = dest;  cur->queryKeyIndent = ind;
            }
            else if( !val.empty() )
            {
                *dest = std::string( val ); // single-line inline query
            }
            else
            {
                return badLine( li, whatNeedsValue );
            }
            return true;
        };

        if( key == "id" )
        {
            cur->id = std::string( unquote( val ) );
        }
        else if( key == "severity" )
        {
            cur->severity = std::string( unquote( val ) );
        }
        else if( key == "message" )
        {
            cur->message = std::string( unquote( val ) );
        }
        else if( key == "language" )
        {
            if( !langFromToken( unquote( val ), cur->lang ) )
            {
                return badLine( li, "unknown 'language' (want cpp|python|typescript|go|rust|swift|objc)" );
            }
        }
        else if( key == "query" )
        {
            if( !takeQuery( &cur->query, "'query:' needs a value or a '|' block" ) )
            {
                return false;
            }
        }
        else if( key == "inside" )
        {
            cur->inside.emplace_back();                                  // repeated key → AND (new slot each time)
            if( !takeQuery( &cur->inside.back(), "'inside:' needs a value or a '|' block" ) )
            {
                return false;
            }
        }
        else if( key == "not-inside" )
        {
            cur->notInside.emplace_back();                              // repeated key → OR (new slot each time)
            if( !takeQuery( &cur->notInside.back(), "'not-inside:' needs a value or a '|' block" ) )
            {
                return false;
            }
        }
        else if( key == "not-matches" )
        {
            cur->notMatches.emplace_back();                            // repeated key → OR (new slot each time)
            if( !takeQuery( &cur->notMatches.back(), "'not-matches:' needs a value or a '|' block" ) )
            {
                return false;
            }
        }
        else
        {
            return badLine( li, "unknown key (want id|language|severity|message|query|inside|not-inside|not-matches)" );
        }
    }
    flushQuery();

    // Validate + finalise each staged rule. Any invalid rule dooms the file (skip it whole).
    for( std::size_t ri = 0; ri < parsed.size(); ++ri )
    {
        LintRule& r = parsed[ri];
        if( r.id.empty() )
        {
            return badLine( 0, "a rule is missing 'id'" );
        }
        if( r.query.empty() )
        {
            return badLine( 0, "rule has no 'query'" );
        }
        if( r.severity.empty() )
        {
            r.severity = "warn";
        }
        if( !isValidSeverity( r.severity ) )
        {
            return badLine( 0, "invalid 'severity' (want info|warn|error)" );
        }
        // A combinator block that opened with '|' but got no body is malformed — empty constraint queries would
        // silently no-op (inside → drop everything, not-inside/not-matches → filter nothing); refuse the file.
        for( const std::string& q : r.inside )
        {
            if( q.empty() )
            {
                return badLine( 0, "empty 'inside' query" );
            }
        }
        for( const std::string& q : r.notInside )
        {
            if( q.empty() )
            {
                return badLine( 0, "empty 'not-inside' query" );
            }
        }
        for( const std::string& q : r.notMatches )
        {
            if( q.empty() )
            {
                return badLine( 0, "empty 'not-matches' query" );
            }
        }
    }

    // Commit — assign globally-unique synthetic routing tags now that the file is known clean.
    for( std::size_t ri = 0; ri < parsed.size(); ++ri )
    {
        parsed[ri].tag = path + "#" + std::to_string( rules.size() );
        rules.push_back( std::move( parsed[ri] ) );
    }
    return true;
}

// ── the public loader ────────────────────────────────────────────────────────────────────────────
// Load every *.yml / *.yaml file in `dir` (SORTED, for determinism) into a flat rule list. Malformed
// files are alerted + skipped (never abort). Returns the rules; the caller decides exit-1-on-empty.
inline std::vector<LintRule> loadLintRules( const std::string& dir )
{
    namespace fs = std::filesystem;
    std::vector<LintRule> rules;

    std::error_code ec;
    if( !fs::is_directory( dir, ec ) )
    {
        // No DISCLOSE (M7/F20): the caller REFUSES on an empty rule list, so the alert stamped a
        // "this run continued in a reduced mode" notice on stderr in front of a refusal that continued
        // nothing. The user-facing sentence is the whole message.
        rw::emitTo( stderr, "ripwire: --lint-rules: not a directory: {}\n", dir.c_str() );
        return rules;
    }

    // Collect + sort the rule-file paths for a deterministic load order.
    std::vector<std::string> files;
    for( fs::directory_iterator it( dir, ec ), end; !ec && it != end; it.increment( ec ) )
    {
        if( ec )
        {
            break;
        }
        if( !it->is_regular_file( ec ) || ec )
        {
            continue;
        }
        std::string ext = it->path().extension().string();
        strkern::lowerAsciiInPlace( ext );
        if( ext == ".yml" || ext == ".yaml" )
        {
            files.push_back( it->path().string() );
        }
    }
    std::sort( files.begin(), files.end() );

    for( const std::string& path : files )
    {
        // read the file
        std::FILE* fp = std::fopen( path.c_str(), "rb" );
        if( fp == nullptr ) { rw::emitTo( stderr, "ripwire: --lint-rules: cannot read {} — skipped\n", path.c_str() ); DISCLOSE( "lint-rules: unreadable file" ); continue; }
        std::string buf;
        {
            std::fseek( fp, 0, SEEK_END );
            const long sz = std::ftell( fp );
            std::fseek( fp, 0, SEEK_SET );
            if( sz > 0 )
            {
                buf.resize( std::size_t( sz ) );
                if( std::fread( buf.data(), 1, std::size_t( sz ), fp ) != std::size_t( sz ) )
                {
                    buf.clear();
                }
            }
            std::fclose( fp );
        }

        const std::size_t before = rules.size();
        if( !parseLintRuleFile( path, buf, rules ) )
        {
            rules.resize( before );   // roll back any rules this file half-committed (parse commits atomically, but be safe)
        }
    }
    return rules;
}

// ── run the loaded rules → findings, tagged back to id/severity/message ──────────────────────────
// A user finding, shaped like the built-in AstMatch so main.cpp emits it identically. We keep the
// per-rule id/severity/message alongside so the <f> element can carry rule=" " sev=" ".
struct LintFinding
{
    std::uint32_t fileId    = 0;
    std::uint32_t startByte = 0;
    std::uint32_t line      = 0;
    std::string   id;         // rule id  → rule="
    std::string   severity;   // sev="
    std::string   message;    // element text
};

// ── span-algebra helpers (phase-2 combinators) ────────────────────────────────────────────────────
namespace lintdetail
{

// A candidate/constraint span, tagged with which rule + constraint-slot produced it. `group` bundles the
// rule index with the constraint kind+slot so collapse and lookup never cross rules or combinator blocks.
struct Span
{
    std::uint32_t fileId    = 0;
    std::uint32_t startByte = 0;
    std::uint32_t endByte   = 0;
    std::uint32_t line      = 0;
    std::size_t   group     = 0;   // opaque routing key (rule index for candidates; encoded rule+kind+slot for constraints)
};

// Collapse enclosed captures per (group, file): drop any span fully contained in ANOTHER kept span of the
// SAME group+file, so a multi-capture pattern yields one span per match (`@hit`/`@scope` outer survives,
// inner `@fn`/`@t` captures fold away). Equal spans (same start AND end) keep the FIRST after the stable
// sort and drop the duplicate — a zero-set difference. Same O(n log n) sort + linear sweep as phase 1.
inline void collapseEnclosed( std::vector<Span>& spans )
{
    std::sort( spans.begin(), spans.end(), []( const Span& a, const Span& b )
               {
                   if( a.group != b.group )
                   {
                       return a.group < b.group;
                   }
                   if( a.fileId != b.fileId )
                   {
                       return a.fileId < b.fileId;
                   }
                   if( a.startByte != b.startByte )
                   {
                       return a.startByte < b.startByte; // outer (smaller start) first
                   }
                   return a.endByte > b.endByte;                                        // ...and widest span first
               } );
    std::vector<char> keep( spans.size(), 1 );
    for( std::size_t i = 0; i < spans.size(); ++i )
    {
        if( !keep[i] )
        {
            continue;
        }
        for( std::size_t j = i + 1; j < spans.size(); ++j )
        {
            if( spans[j].group != spans[i].group || spans[j].fileId != spans[i].fileId )
            {
                break;
            }
            if( spans[j].startByte >= spans[i].endByte )
            {
                break; // past the enclosing span
            }
            if( spans[j].endByte <= spans[i].endByte )
            {
                keep[j] = 0; // fully contained (or equal) → inner/dup
            }
        }
    }
    std::size_t w = 0;
    for( std::size_t i = 0; i < spans.size(); ++i )
    {
        if( keep[i] )
        {
            spans[w++] = spans[i];
        }
    }
    spans.resize( w );
}

// Span predicates (half-open [start,end) byte ranges; same file assumed by the caller).
inline bool contains( const Span& outer, const Span& inner ) noexcept   // inner fully inside outer (equal spans count as inside)
{
    return inner.startByte >= outer.startByte && inner.endByte <= outer.endByte;
}
inline bool coversOrEquals( const Span& cover, const Span& c ) noexcept  // cover spans the whole of c (equal or wider)
{
    return cover.startByte <= c.startByte && cover.endByte >= c.endByte;
}

}   // namespace lintdetail

// Run every rule through the shared astQuery engine, then keep only findings whose FILE-language matches
// the rule's language, collapse each match's captures to its widest span (the `@hit` node encloses inner
// predicate captures like `@fn`), and APPLY the phase-2 combinators (inside / not-inside / not-matches) as
// pure span algebra over the candidate + constraint span sets. Deterministically sorted like the built-ins.
//
// Span-algebra contract (documented edge cases):
//   • CANDIDATE span   = the main query's widest per-match span (the collapse above).
//   • CONSTRAINT spans = each combinator query's widest per-match spans (collapsed the SAME way), so
//     `(function_definition) @scope` / `(comment) @x` give the outer region. For not-matches, CAPTURE THE
//     NODE YOU WANT COMPARED (an outer `@`): the constraint span is what you captured, and a candidate is
//     dropped iff some constraint span EQUALS or COVERS it — an inner-only capture (e.g. a lone `@t` deep in
//     the pattern) is smaller than the candidate and will NOT cover it, so it would not drop.
//   • inside      : AND across blocks — kept iff, for EVERY inside query, the candidate is contained in ≥1
//                   of that query's spans in the same file. (A rule with an inside query but zero constraint
//                   spans in a file → nothing kept there.)
//   • not-inside  : OR across blocks — dropped iff contained in ≥1 span of ANY not-inside query (same file).
//   • not-matches : OR across blocks — dropped iff some span of ANY not-matches query equals/covers it.
//   • equal spans : "contained" and "covers" are inclusive, so a constraint span exactly equal to the
//                   candidate satisfies inside and triggers not-inside / not-matches.
//   • zero-width  : astQuery already drops zero/negative-width captures (a >= b), so no zero-width spans reach here.
//   • cross-file  : constraints are matched ONLY within the candidate's own file (span bytes are per-file).
//
// §P0.2: every spec below spends its OWN astQuery budget (kUserRuleMaxPerRule), so a user rule matching
// every number literal can no longer starve the rule next to it out of the pool. A rule whose raw candidate
// stream lands ON that budget has a count= that is a FLOOR; its id comes back in `saturatedRuleIds` so the
// caller can disclose it rather than print a truncated tally as a total.
struct LintRulesRun
{
    std::vector<LintFinding> findings;
    std::vector<std::string> saturatedRuleIds;   // rule ids whose candidate stream spent its whole budget
    // §L10: rule ids whose MAIN query compiled for NO linked grammar (a malformed/misspelled tree-sitter
    // pattern) — astQuery already alerts on stderr and silently contributes zero matches for these, which
    // made a broken query byte-identical, on stdout, to a well-formed query that legitimately found
    // nothing. The caller marks these rows compiled="0" instead of a bare count="0" (see printLintRuleTallyRow).
    std::vector<std::string> uncompiledRuleIds;
    // src/regexguard.h: the rules are the user's, so a #match?/#not-match? pattern the guard refused, or an evaluation
    // it could not decide, refuses the run by name (see AstQueryGroup::regexRefusedOut / regexUndecidedOut).
    std::vector<std::string> regexRefused;
    AstRegexUndecidedReport  regexUndecided;
};

// The per-rule astQuery budget shared by the built-in checks (--lint) and the user rules (--lint-rules).
// ONE constant so the two tallies are capped on the same scale and `capped="1"` means the same thing in both.
inline constexpr std::size_t kLintMaxPerRule = 5000;

// knob-honesty-068: the budget a run actually spends — --lint-max-per-rule=N when given, else the default above. A floored
// rule (count_capped="1") is then one call from its total: the answer's findings_next= re-runs it under a 10x budget.
inline std::size_t lintMaxPerRuleOf( int flagValue ) noexcept
{
    return flagValue > 0 ? std::size_t( flagValue ) : kLintMaxPerRule;
}

// The budget a floored answer's findings_next= asks for: 10x the one that floored it — a re-run still floored names its own,
// so the chain terminates (the raw capture stream is finite). Saturating at `most`, the flag's own domain ceiling
// (cli.h kLintMaxPerRuleMost): it used to saturate at INT_MAX, above that ceiling, so a run floored at a budget over
// most/10 named a --lint-max-per-rule= value the parser refuses (CodeRabbit 5468003465 follow-through).
constexpr std::size_t lintNextMaxPerRule( std::size_t spent, std::size_t most ) noexcept
{
    constexpr std::size_t kGrowth = 10;
    return spent >= most / kGrowth ? most : spent * kGrowth;
}

inline LintRulesRun runLintRules( const IngestResult& ing, const std::vector<LintRule>& rules, std::size_t maxPerRule = kLintMaxPerRule )
{
    EXPECTS( maxPerRule > 0, "runLintRules: a zero budget would floor every rule at nothing (lintMaxPerRuleOf never returns 0)" );
    using namespace lintdetail;
    std::vector<LintFinding> out;
    std::vector<std::string> saturatedRuleIds;
    if( rules.empty() || ing.files.empty() )
    {
        return { std::move( out ), std::move( saturatedRuleIds ) };
    }

    // Constraint-group encoding: pack (ruleIdx, kind, slot) into one std::size_t `group` distinct from any
    // candidate group (a bare ruleIdx). kind ∈ {1:inside, 2:not-inside, 3:not-matches}; slot = block index.
    const auto constraintGroup = []( std::size_t ruleIdx, std::size_t kind, std::size_t slot ) noexcept -> std::size_t
    {
        // reserve the low bit-band for candidates (kind 0); shift so candidate ruleIdx (kind 0) never collides.
        return ( ruleIdx << 8 ) | ( kind << 4 ) | ( slot & 0xF );   // ≤16 blocks/kind, ≤2^56 rules — ample
    };
    const std::size_t kindInside = 1, kindNotInside = 2, kindNotMatches = 3;

    // Build astQuery specs: the main query per rule PLUS one spec per combinator query. Each combinator spec
    // gets a UNIQUE tag ("<rule tag>\x1c<kind><slot>", \x1c never appears in a path) so its spans route back
    // to the right (rule, kind, slot). Invalid ts queries alert+drop inside astQuery — a bad combinator query
    // simply contributes no constraint spans (inside → the rule matches nothing; not-* → nothing filtered).
    std::vector<AstQuerySpec>                     specs;
    HashMap<std::string, std::size_t>             tagToGroup;   // combinator tag → encoded constraint group
    HashMap<std::string, std::size_t>             tagToRule;    // main-query tag → rule index (candidates)
    specs.reserve( rules.size() * 2 );  tagToGroup.reserve( rules.size() * 2 );  tagToRule.reserve( rules.size() );

    const auto addCombinator = [ & ]( std::size_t ruleIdx, std::size_t kind, const std::vector<std::string>& qs )
    {
        for( std::size_t slot = 0; slot < qs.size(); ++slot )
        {
            std::string tag = rules[ruleIdx].tag + "\x1c" + char( '0' + kind ) + std::to_string( slot );
            specs.push_back( { qs[slot], tag } );
            tagToGroup.emplace( std::move( tag ), constraintGroup( ruleIdx, kind, slot ) );
        }
    };
    for( std::size_t i = 0; i < rules.size(); ++i )
    {
        specs.push_back( { rules[i].query, rules[i].tag } );
        tagToRule.emplace( rules[i].tag, i );
        addCombinator( i, kindInside,     rules[i].inside );
        addCombinator( i, kindNotInside,  rules[i].notInside );
        addCombinator( i, kindNotMatches, rules[i].notMatches );
    }

    std::vector<std::string>    uncompiledQueries;   // §L10: query TEXT of every spec that compiled for no grammar
    std::vector<std::string>    regexRefused;        // src/regexguard.h: the rules' #match? patterns are user-authored
    AstRegexUndecided           regexUndecided;
    AstQueryGroup               userRules{ &specs, maxPerRule, &uncompiledQueries };
    userRules.regexRefusedOut   = &regexRefused;
    userRules.regexUndecidedOut = &regexUndecided;
    const std::vector<AstMatch> ms = std::move( astQueryGrouped( ing, { userRules } )[0] );

    for( const LintRule& r : rules )    // saturation is measured on the RAW candidate stream, before the combinators thin it
    {
        std::size_t rawForRule = 0;
        for( const AstMatch& m : ms )
        {
            if( m.tag == r.tag )
            {
                ++rawForRule;
            }
        }
        if( rawForRule >= maxPerRule )
        {
            saturatedRuleIds.push_back( r.id );
        }
    }

    // §L10: a rule whose MAIN query (not a combinator — those degrade silently by design, see addCombinator's
    // comment above) is in uncompiledQueries never contributed a single AstMatch, so it is indistinguishable
    // from a well-formed query that legitimately matched nothing. Matched by query TEXT (astQuery's own
    // uncompiledOut contract carries no tag) — two rules sharing byte-identical broken query text both get
    // marked, which is the conservative, honest direction (never hides a real compile failure).
    std::vector<std::string> uncompiledRuleIds;
    if( !uncompiledQueries.empty() )
    {
        for( const LintRule& r : rules )
        {
            if( std::find( uncompiledQueries.begin(), uncompiledQueries.end(), r.query ) != uncompiledQueries.end() )
            {
                uncompiledRuleIds.push_back( r.id );
            }
        }
    }

    // Split matches into candidate spans (main query, keyed by rule index) and constraint spans (combinator
    // queries, keyed by the encoded group). Language-gate BOTH by the owning rule's language so a constraint
    // never fires on a foreign-language file (a candidate can only exist on a rule-language file anyway).
    std::vector<Span> candidates;   candidates.reserve( ms.size() );
    std::vector<Span> constraints;  constraints.reserve( ms.size() );
    for( const AstMatch& m : ms )
    {
        if( const auto it = tagToRule.find( m.tag ); it != tagToRule.end() )
        {
            const LintRule& r = rules[ it->second ];
            if( langOfPath( ing.files[m.fileId] ) != r.lang )
            {
                continue;
            }
            candidates.push_back( { m.fileId, m.startByte, m.endByte, m.line, it->second } );
        }
        else if( const auto jt = tagToGroup.find( m.tag ); jt != tagToGroup.end() )
        {
            const std::size_t ruleIdx = jt->second >> 8;
            if( langOfPath( ing.files[m.fileId] ) != rules[ruleIdx].lang )
            {
                continue;
            }
            constraints.push_back( { m.fileId, m.startByte, m.endByte, m.line, jt->second } );
        }
    }

    // Collapse both sets to widest-per-match spans (candidate `@hit`, constraint `@scope`/`@x`/…).
    collapseEnclosed( candidates );
    collapseEnclosed( constraints );

    // Index constraint spans by (group, file) → contiguous ranges for O(1)-ish lookup during filtering.
    // constraints is already sorted by (group, file, start) from collapseEnclosed; record range starts.
    struct Range { std::size_t begin, end; };
    HashMap<std::uint64_t, Range> constraintIndex;   // key = group<<32 | fileId  → [begin,end) in constraints
    constraintIndex.reserve( constraints.size() );
    for( std::size_t i = 0; i < constraints.size(); )
    {
        std::size_t j = i + 1;
        while( j < constraints.size() && constraints[j].group == constraints[i].group && constraints[j].fileId == constraints[i].fileId )
        {
            ++j;
        }
        const std::uint64_t key = ( std::uint64_t( constraints[i].group ) << 32 ) | constraints[i].fileId;
        constraintIndex.emplace( key, Range{ i, j } );
        i = j;
    }
    const auto lookup = [ & ]( std::size_t group, std::uint32_t fileId ) -> Range
    {
        const std::uint64_t key = ( std::uint64_t( group ) << 32 ) | fileId;
        const auto it = constraintIndex.find( key );
        return it == constraintIndex.end() ? Range{ 0, 0 } : it->second;
    };

    // Filter each candidate through its rule's combinators, then emit the survivors.
    for( const Span& cand : candidates )
    {
        const std::size_t ruleIdx = cand.group;
        const LintRule&   r       = rules[ruleIdx];

        // inside: AND across every inside block — the candidate must be contained in ≥1 span of EACH.
        bool keptByInside = true;
        for( std::size_t slot = 0; slot < r.inside.size() && keptByInside; ++slot )
        {
            const Range rg = lookup( constraintGroup( ruleIdx, kindInside, slot ), cand.fileId );
            bool anyContains = false;
            for( std::size_t k = rg.begin; k < rg.end && !anyContains; ++k )
            {
                if( contains( constraints[k], cand ) )
                {
                    anyContains = true;
                }
            }
            keptByInside = anyContains;                                 // this block unsatisfied ⇒ candidate dropped
        }
        if( !keptByInside )
        {
            continue;
        }

        // not-inside: OR across blocks — dropped if contained in ≥1 span of ANY not-inside query.
        bool droppedByNotInside = false;
        for( std::size_t slot = 0; slot < r.notInside.size() && !droppedByNotInside; ++slot )
        {
            const Range rg = lookup( constraintGroup( ruleIdx, kindNotInside, slot ), cand.fileId );
            for( std::size_t k = rg.begin; k < rg.end; ++k )
            {
                if( contains( constraints[k], cand ) ) { droppedByNotInside = true; break; }
            }
        }
        if( droppedByNotInside )
        {
            continue;
        }

        // not-matches: OR across blocks — dropped if some constraint span equals/covers the candidate.
        bool droppedByNotMatches = false;
        for( std::size_t slot = 0; slot < r.notMatches.size() && !droppedByNotMatches; ++slot )
        {
            const Range rg = lookup( constraintGroup( ruleIdx, kindNotMatches, slot ), cand.fileId );
            for( std::size_t k = rg.begin; k < rg.end; ++k )
            {
                if( coversOrEquals( constraints[k], cand ) ) { droppedByNotMatches = true; break; }
            }
        }
        if( droppedByNotMatches )
        {
            continue;
        }

        out.push_back( { cand.fileId, cand.startByte, cand.line, r.id, r.severity, r.message } );
    }

    // Deterministic final order: by (file path, startByte, id) — identical discipline to the built-ins.
    std::sort( out.begin(), out.end(), [ & ]( const LintFinding& a, const LintFinding& b )
               {
        if( ing.files[a.fileId] != ing.files[b.fileId] ) { return ing.files[a.fileId] < ing.files[b.fileId];
}
        if( a.startByte != b.startByte ) { return a.startByte < b.startByte;
}
        return a.id < b.id; } );
    return { std::move( out ), std::move( saturatedRuleIds ), std::move( uncompiledRuleIds ), std::move( regexRefused ),
             regexUndecided.report() };
}

// ── built-in ERROR-MASKING rule table (GitClear 2026: +47% error-masking constructs in AI-authored code,
//    2023→2026) ──────────────────────────────────────────────────────────────────────────────────────────
//
// A DECLARATIVE constexpr table (house rule: tables over scattered ifs) of the deterministic error-masking
// shapes ripwire's --quality-delta flags as a NEW regression. Each row is one tree-sitter query that captures
// the SUPPRESSING BLOCK (`@m`) — the catch body, the except handler body, or the swallowing arrow body — plus
// an `emptyOnly` bit: when set, a hit counts ONLY if the captured block is EMPTY (its collapsed source is just
// `{}`), so a catch that actually logs/rethrows is not a false positive. Python's `pass`/`...` handler bodies
// are matched structurally (the query already narrows to a pass/ellipsis-only block) so `emptyOnly` is off.
//
// A query that names a node-type absent from a given grammar simply fails to compile for that grammar and is
// dropped silently by astQuery (verified in ingest.cpp) — so a cross-language table is safe: each row only
// fires on the grammars where its node-types exist. Zero new dependencies; runs the SAME astQuery engine.
struct ErrorMaskRule
{
    std::string_view query;      // tree-sitter s-expression capturing the suppressing block as @m
    std::string_view id;         // stable rule id (also the --lint-style handle if ever surfaced)
    bool             emptyOnly;  // true → count only when the @m block's collapsed source is exactly "{}"
};

// The table. C-family (C/C++/ObjC), Java, TS/JS empty catches; Python bare/pass/ellipsis except handlers;
// swallowed promise rejections (`.catch(()=>{})` / `.then(...,()=>{})` empty handler); Go's and Rust's empty
// error branches (QD-K6E-GO / QD-K6E-RUST, below). Go's ignored-error `_ =` discard and Rust's `let _ =
// fallible();` are deliberately OMITTED: a spot check of 10 such sites across axum, promgo and vuln found 0
// defects (`_ = recover()` in a deferred guard, `let _ = buf.write_char(..)` into an in-memory buffer, a
// compile-only test helper), and telling an error-typed discard from a benign one needs type info ripwire
// does not have (documented skip).
//
// GO: `if <err> != nil {}` with no else, where <err> is error-named (isGoErrName's spelling as a regex) AND is
// the left-hand result of a CALL — in the if's own initializer (`if _, err := f(); err != nil {}`) or in the
// statement immediately before it (`err := f()` / `err = f()`). The binding is what makes it the error branch
// of that call rather than a nil test on some long-lived variable. RUST: `if let Err(..) = <expr> {}` with no
// else, and an unguarded match arm `Err(..) => {}` or `Err(..) => ()` — the Err variant makes it a Result by
// construction. Any binding inside Err(..) counts (`_`, `_e`, `e`): rustc warns on an unused `e`, so `_` is
// the real spelling, and an unused binding swallows the same. Both languages' rows always gate, exactly as
// Python's `except: pass` does. Every non-block capture (`err`, `Err`) is dropped by the emptyOnly filter,
// as the promise rules' @p is.
// Go: <err> bound from a CALL, position-matched. A single call on the right (`_, err := f()`, `err = f()`) feeds
// every name on the left; a two-value right-hand side feeds each name from the expression in ITS position
// (`err, n := f(), 3` binds err to the call; `err, _ := savedErr, len(items)` binds it to a variable — CR #632).
// Three or more values are not matched: a miss, never a false row. Spelled once for both Go rows below.
#define RW_GO_ERR_FROM_CALL_IN( stmt )                                                                               \
    "(" stmt " left: (expression_list (identifier) @e) right: (expression_list . (call_expression) .)) "             \
    "(" stmt " left: (expression_list . (identifier) @e . (_) .) right: (expression_list . (call_expression) . (_) .)) " \
    "(" stmt " left: (expression_list . (_) . (identifier) @e .) right: (expression_list . (_) . (call_expression) .)) "
#define RW_GO_ERR_FROM_CALL "[" RW_GO_ERR_FROM_CALL_IN( "short_var_declaration" ) RW_GO_ERR_FROM_CALL_IN( "assignment_statement" ) "]"

inline constexpr std::array<ErrorMaskRule, 11> kErrorMaskRules = { {
    { "(catch_clause body: (compound_statement) @m)",                                    "empty-catch-cfamily", true  },  // C/C++/ObjC
    { "(catch_clause body: (block) @m)",                                                 "empty-catch-java",    true  },  // Java
    { "(catch_clause body: (statement_block) @m)",                                       "empty-catch-tsjs",    true  },  // TS/JS
    { "(except_clause (block (pass_statement)) @m)",                                      "swallow-except-pass", false },  // Python: except ...: pass
    { "(except_clause (block (expression_statement (ellipsis))) @m)",                    "swallow-except-dots", false },  // Python: except ...: ...
    { "(call_expression function: (member_expression property: (property_identifier) @p (#eq? @p \"catch\")) arguments: (arguments (arrow_function body: (statement_block) @m)))", "swallow-catch-arrow", true  },  // .catch(()=>{})
    { "(call_expression function: (member_expression property: (property_identifier) @p (#eq? @p \"then\"))  arguments: (arguments (_) (arrow_function body: (statement_block) @m)))", "swallow-then-arrow",  true  },  // .then(_, ()=>{})
    { "(if_statement initializer: " RW_GO_ERR_FROM_CALL
      " condition: (binary_expression left: (identifier) @l operator: \"!=\" right: (nil)) consequence: (block) @m !alternative (#eq? @e @l) (#match? @l \"^(.*[eE]rr|err[A-Z].*)$\"))",
      "empty-err-go-init", true },   // Go: if _, err := f(); err != nil {}
    { "(" RW_GO_ERR_FROM_CALL
      " . (if_statement !initializer condition: (binary_expression left: (identifier) @l operator: \"!=\" right: (nil)) consequence: (block) @m !alternative) (#eq? @e @l) (#match? @l \"^(.*[eE]rr|err[A-Z].*)$\"))",
      "empty-err-go-prev", true },   // Go: err := f() <NL> if err != nil {}
    { "(if_expression condition: (let_condition pattern: (tuple_struct_pattern type: (identifier) @t) value: (_)) consequence: (block) @m !alternative (#eq? @t \"Err\"))",
      "empty-err-rust-iflet", true },   // Rust: if let Err(_) = f() {}
    { "(match_arm pattern: (match_pattern (tuple_struct_pattern type: (identifier) @t) !condition) value: [(block) (unit_expression)] @m (#eq? @t \"Err\"))",
      "empty-err-rust-arm", true },     // Rust: Err(_) => {} / Err(_) => ()   (a guarded arm handles the error)
} } ;

#undef RW_GO_ERR_FROM_CALL
#undef RW_GO_ERR_FROM_CALL_IN

// Does the captured block SWALLOW — is there nothing in it that could handle the error? astQuery returns the
// @m span text with \n/\r/\t already flattened to spaces and truncated to 120 chars; an empty `{}` (even
// `{  }` / `{ }`) is far under 120, so the collapsed check is exact for the shapes we target. Deterministic.
//
// Q-DIAL-6 (2026-09-10) — A COMMENT IS NOT A HANDLER. This asked one question, "is the collapsed text exactly
// {}", and audit lane Q1's synthetic S2b — `catch( const std::exception& ) { /* ignore */ }` — walked straight
// past it, as does every `// intentionally ignored`. The comment is where the intent is WRITTEN DOWN; it is
// the most likely spelling of a deliberate swallow, and it was the one spelling the kind could not see. A
// block whose only content is a comment counts. Measured on 40 replayed commits of this repo: +0 rows — the
// widening finds nothing in this history and turns S2b from a silent miss into a reported row.
//
// TWO FLOORS, stated. (1) astQuery truncates the span at 120 characters, so a comment-only block longer than
// that does not end in '}' here and is not recognized — a miss, never a false hit. (2) The scan is over
// flattened text, so a ';' or a '{' anywhere inside means "a statement survives" and the block is not a
// swallow, which is what keeps `catch { log( x ); }` out; a semicolon inside the comment PROSE therefore also
// keeps the block out. Both directions of the imprecision lose recall rather than manufacturing a finding.
// The @p capture filter in findErrorMasking depends on a bare identifier ("catch"/"then") answering false
// here, and it still does: no braces, no match.
// The comment-only half, factored out so neither this test nor its caller crosses a complexity bar: is
// `collapsed` a brace pair whose entire interior is one comment? Called only after the exact-`{}` test has
// already failed.
inline bool errorMaskBlockIsCommentOnly( std::string_view collapsed ) noexcept
{
    std::string_view t = collapsed;
    while( !t.empty() && ( t.front() == ' ' || t.front() == '\t' ) ) { t.remove_prefix( 1 ); }
    while( !t.empty() && ( t.back()  == ' ' || t.back()  == '\t' ) ) { t.remove_suffix( 1 ); }
    if( t.size() < 2 || t.front() != '{' || t.back() != '}' )
    {
        return false;
    }
    const std::string_view mid = t.substr( 1, t.size() - 2 );
    if( mid.find( ';' ) != std::string_view::npos || mid.find( '{' ) != std::string_view::npos )
    {
        return false;   // a statement survives inside it — not a swallow
    }
    std::size_t first = std::string_view::npos;
    for( std::string_view opener : { std::string_view( "//" ), std::string_view( "/*" ), std::string_view( "#" ) } )
    {
        const std::size_t at = mid.find( opener );
        if( at != std::string_view::npos && ( first == std::string_view::npos || at < first ) ) { first = at; }
    }
    if( first == std::string_view::npos )
    {
        return false;   // content that is not a comment at all
    }
    return mid.substr( 0, first ).find_first_not_of( " \t" ) == std::string_view::npos;
}

// ── the EXACT answer, over the block's UNFLATTENED bytes (CodeRabbit #127 / 3985249701) ─────────────
// The test above is a PREFILTER and nothing more: it proves a comment OPENS the interior, never that the
// comment CLOSES it. `catch( e ) { /* ignore */ recover() }` is valid JavaScript, holds no ';' and no inner
// '{', and opens with a comment — so the prefilter said "comment-only" about a block that handles the
// error, and the kind manufactured a finding. That is the one direction §Q-DIAL-6's own floors forbid.
//
// It cannot be fixed on the flattened text. astQuery scrubs '\n' to ' ' (makeAstMatch, the ONE cut), and a
// `//` comment ends at a newline that is no longer there: `{ // ignore <NL> recover() }` and
// `{ // ignore recover() }` are the same 23 bytes after the scrub, and the first is a handler while the
// second is a swallow. So the confirm reads the block's RAW bytes and asks the only question that decides
// it — does comment text consume the WHOLE interior?
//
//   /* … */   spans to its closer; an unterminated one is NOT comment-only (it cannot be, the block closed)
//   //  #     run to the end of THEIR line — the fact the scrub destroyed
//   between   only spaces, tabs, CR and LF
//
// `raw` is the block's bytes cut to exactly the length astQuery cut its text to, so the 120-byte floor
// §Q-DIAL-6 states is preserved character for character: this confirm can only REMOVE rows, never add one.
inline bool errorMaskCommentConsumesBlock( std::string_view raw ) noexcept
{
    const auto isSpace = []( char c ) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };

    std::string_view t = raw;
    while( !t.empty() && isSpace( t.front() ) ) { t.remove_prefix( 1 ); }
    while( !t.empty() && isSpace( t.back()  ) ) { t.remove_suffix( 1 ); }
    if( t.size() < 2 || t.front() != '{' || t.back() != '}' )
    {
        return false;
    }

    const std::string_view mid = t.substr( 1, t.size() - 2 );
    std::size_t            at  = 0;
    while( at < mid.size() )
    {
        if( isSpace( mid[ at ] ) )
        {
            ++at;
            continue;
        }
        if( mid.compare( at, 2, "/*" ) == 0 )
        {
            const std::size_t close = mid.find( "*/", at + 2 );
            if( close == std::string_view::npos )
            {
                return false;      // the block closed but the comment did not — not decidable as a swallow
            }
            at = close + 2;
            continue;
        }
        if( mid.compare( at, 2, "//" ) == 0 || mid[ at ] == '#' )
        {
            const std::size_t nl = mid.find( '\n', at );
            if( nl == std::string_view::npos )
            {
                return true;       // the line comment runs to the end of the interior
            }
            at = nl + 1;
            continue;
        }
        return false;              // code survives inside the block — a handler, not a swallow
    }
    return true;
}

// A brace pair with nothing at all between them. Split out from errorMaskBlockIsEmpty so the caller can
// tell WHICH half answered: this one needs no confirm (there is no comment to mis-read), the comment half
// does.
// Rust's unit `()` is the same empty body as an arm value (`Err(_) => ()`); no other row captures a node that can
// spell it.
inline bool errorMaskBlockIsBareBraces( std::string_view collapsed ) noexcept
{
    std::string stripped;
    for( char c : collapsed )
    {
        if( c != ' ' && c != '\t' && c != '\n' && c != '\r' )
        {
            stripped.push_back( c );
        }
    }
    return stripped == "{}" || stripped == "()";
}

// THE PREFILTER, over astQuery's flattened span text. Cheap and deliberately over-accepting on its comment
// half — findErrorMasking confirms every row this admits through a comment against the block's RAW bytes
// (errorMaskCommentConsumesBlock). Never call this alone to decide a finding.
inline bool errorMaskBlockIsEmpty( std::string_view collapsed ) noexcept
{
    return errorMaskBlockIsBareBraces( collapsed ) || errorMaskBlockIsCommentOnly( collapsed );
}

// THE CONFIRM (CodeRabbit #127 / 3985249701), as its own step so findErrorMasking stays under the bars.
// The flattened prefilter cannot see where a `//` comment ends, because astQuery scrubbed the newline
// that ended it — so a block admitted through its COMMENT half is re-asked of the file's own bytes. A
// bare `{}` never reaches here: there is no comment there to mis-read, and skipping it keeps the cost at
// "one read per file that has a comment-shaped candidate", a handful of files rather than the corpus.
//
// `m.text.size()` IS the cut length makeAstMatch used (the scrub is byte-for-byte), so the raw slice is
// the same span — the 120-byte floor §Q-DIAL-6 discloses is preserved exactly. `memoFileId`/`memoBytes`
// are the caller's ONE-ENTRY memo: astQuery already sorts (file, startByte, tag), so one slot holds a
// whole file's candidates. An UNREADABLE or MOVED file answers false — a finding that cannot be
// substantiated is not reported. Never throws.
inline bool errorMaskConfirmOnDisk( const IngestResult& ing, const AstMatch& m,
                                    std::uint32_t& memoFileId, std::string& memoBytes )
{
    if( m.fileId != memoFileId )
    {
        memoFileId = m.fileId;
        std::optional<std::string> bytes = docparse::detail::readWholeFile( diskPath( ing, m.fileId ) );
        if( !bytes )
        {
            DISCLOSE( "lintrules: error-mask confirm cannot re-read the block's file" );
        }
        memoBytes = std::move( bytes ).value_or( std::string() );
    }
    if( std::size_t( m.startByte ) + m.text.size() > memoBytes.size() )
    {
        return false;
    }
    return errorMaskCommentConsumesBlock( std::string_view( memoBytes ).substr( m.startByte, m.text.size() ) );
}

// The confirm over bytes the caller already holds for the match's file (the parse worker's own read, at ingest). The
// disk form above asks the same question of the bytes it reads, over the same slice.
inline bool errorMaskConfirmInBytes( std::string_view fileBytes, const AstMatch& m ) noexcept
{
    if( std::size_t( m.startByte ) + m.text.size() > fileBytes.size() )
    {
        return false;
    }
    return errorMaskCommentConsumesBlock( fileBytes.substr( m.startByte, m.text.size() ) );
}

// One error-masking hit: the suppressing block's file + start byte (so a caller can attribute it to the
// enclosing symbol by span containment), the 1-based line, and the rule id. Shaped for span attribution,
// not for direct emission — quality.h owns the delta accounting. The same shape carries a PLACEHOLDER hit
// (id "stub" or "todo"), which quality.h counts under its own kind.
struct ErrorMaskHit
{
    std::uint32_t fileId    = 0;
    std::uint32_t startByte = 0;
    std::uint32_t line      = 0;
    std::string   id;
};

// ── which WIDENED error-masking shapes GATE, per language (noise control: only a measured-precise rule gates) ──
// The kErrorMaskRules rows above (empty / pass / `...` / comment-only) always gate. The two handler shapes
// from src/handlershape.h gate ONLY where a row below says so: their precision was hand-labelled on a sample
// of real hits (docs/EVALS.md, "error-masking widened: log-only and rethrow-only") and a (shape, language)
// pair gates only at a measured precision of 0.8 or better on at least 20 labelled hits. Every other pair —
// including every language the sample could not reach — is REPORT-ONLY: its row is still printed, as
// sev="minor", and never fires exit 2. A declarative table, so moving a pair across the line is one row.
struct HandlerShapeGate
{
    Lang lang;
    bool logOnlyGates;       // kShapeLogOnly gates in this language
    bool rethrowOnlyGates;   // kShapeRethrowOnly gates in this language
};

inline constexpr HandlerShapeGate kHandlerShapeGates[] = {
    { Lang::Python, true, true },   // log-only 40 of 41 hand-labelled hits TRUE (0.976); rethrow-only 33 of 33 (1.000)
};

inline bool handlerShapeGates( std::string_view shape, Lang lang ) noexcept
{
    const HandlerShapeGate* row = findByField( kHandlerShapeGates, &HandlerShapeGate::lang, lang );
    return row != nullptr && ( shape == kShapeLogOnly ? row->logOnlyGates : row->rethrowOnlyGates );
}

// Is this error-masking hit one of the classic always-gating rows, or a widened shape that gates in `lang`?
// failure-default gates in no language: its hand-read precision as a defect is under the 0.8 bar everywhere.
inline bool errorMaskHitGates( std::string_view id, Lang lang ) noexcept
{
    if( id == kShapeFailureDefault )
    {
        return false;
    }
    return !( id == kShapeLogOnly || id == kShapeRethrowOnly ) || handlerShapeGates( id, lang );
}

// Both families --quality-delta counts per symbol, from ONE read and parse of the tree: the error-masking
// hits (the kErrorMaskRules query rows plus the log-only / rethrow-only walk shapes), the placeholder
// hits (stub / todo) and the debug-leftover hits (debug-print). Each list is in (file path, startByte, id) order.
struct QualityConstructHits
{
    std::vector<ErrorMaskHit> mask;
    std::vector<ErrorMaskHit> placeholder;
    std::vector<ErrorMaskHit> debug;   // the debug-leftover kind: a native debug print starting a code line (handlershape.h debugPrintRule)
};

// The rule index a query row was tagged with (its position in kErrorMaskRules), or kErrorMaskRules.size()
// for a tag that is not one.
inline std::size_t errorMaskRuleIndex( std::string_view tag ) noexcept
{
    std::uint64_t v = 0;
    for( char c : tag )
    {
        if( strkern::isAsciiDigit( c ) )
        {
            v = v * 10 + std::uint64_t( c - '0' );
        }
    }
    return v < kErrorMaskRules.size() ? std::size_t( v ) : kErrorMaskRules.size();
}

// The query half: keep a row only when its rule's empty-block filter (and, for a comment-only block, the
// raw-bytes confirm) says the block swallows. The @p identifier capture of the two promise rules is
// dropped here too — a bare "catch"/"then" is never "{}".
// `confirm( m )` answers the comment-only confirm for one row: from disk (keepErrorMaskQueryRows) or from the bytes
// the parse worker holds (appendFileConstructHits) — one filter, two byte sources.
template <class Confirm>
inline void keepErrorMaskQueryRowsWith( const std::vector<AstMatch>& rows, std::vector<ErrorMaskHit>& out, Confirm&& confirm )
{
    for( const AstMatch& m : rows )
    {
        const std::size_t r = errorMaskRuleIndex( m.tag );
        if( r >= kErrorMaskRules.size() )
        {
            continue;
        }
        const ErrorMaskRule& rule = kErrorMaskRules[r];
        if( rule.emptyOnly && !errorMaskBlockIsEmpty( m.text ) )
        {
            continue;
        }
        if( rule.emptyOnly && !errorMaskBlockIsBareBraces( m.text ) && !confirm( m ) )
        {
            continue;       // a comment OPENS the block but code follows it — that is a handler
        }
        out.push_back( { m.fileId, m.startByte, m.line, std::string( rule.id ) } );
    }
}

inline void keepErrorMaskQueryRows( const IngestResult& ing, const std::vector<AstMatch>& rows, std::vector<ErrorMaskHit>& out )
{
    // one-entry raw-bytes memo for the confirm: astQuery already sorts (file, startByte, tag), so the
    // candidates of one file arrive together and a single slot is the whole cache.
    std::uint32_t rawFileId = ~std::uint32_t( 0 );
    std::string   rawBytes;
    keepErrorMaskQueryRowsWith( rows, out, [ & ]( const AstMatch& m ) { return errorMaskConfirmOnDisk( ing, m, rawFileId, rawBytes ); } );
}

// ── QD-CONSTRUCTS-AT-INGEST: the construct-tag byte a model.h ConstructHit carries ──────────────────────────────
// 0 .. kErrorMaskRules.size()-1 name a query row; the five walk shapes follow. The order is part of the ingest cache
// record (ingest_cache.h kCacheVersion 52): appending is safe, reordering needs a version bump. failure-default was
// appended in 52, which a bump still needed: a record an older build wrote carries no failure-default hits; debug-print was appended in
// 60 for the same reason.
inline constexpr std::array<std::string_view, 6> kConstructShapeTags = { kShapeLogOnly, kShapeRethrowOnly, kShapeStub, kShapeTodo,
                                                                         kShapeFailureDefault, kShapeDebugPrint };   // debug-print appended in 60
inline constexpr std::size_t kConstructTagCount = kErrorMaskRules.size() + kConstructShapeTags.size();
static_assert( kConstructTagCount <= 0xFF, "a construct tag is one byte, and 0xFF stays free as the unknown answer" );

inline constexpr std::string_view constructTagName( std::uint8_t tag ) noexcept
{
    return tag < kErrorMaskRules.size() ? kErrorMaskRules[tag].id
         : tag < kConstructTagCount     ? kConstructShapeTags[tag - kErrorMaskRules.size()]
                                        : std::string_view();
}

// The byte for a rule id or shape tag; 0xFF for a string that is neither (never produced by the two passes).
inline constexpr std::uint8_t constructTagOf( std::string_view id ) noexcept
{
    for( std::size_t tag = 0; tag < kConstructTagCount; ++tag )
    {
        if( constructTagName( std::uint8_t( tag ) ) == id )
        {
            return std::uint8_t( tag );
        }
    }
    return 0xFF;
}
static_assert( constructTagOf( kShapeDebugPrint ) == kConstructTagCount - 1 && constructTagOf( kErrorMaskRules[0].id ) == 0,
               "the tag table round-trips its first and last entries" );

// The two groups findQualityConstructs hands the shared walk — the kErrorMaskRules specs and the HandlerShapes walk —
// spelled once for the re-parse below and the parse worker's own pass (ingest_astquery.h collectConstructHits).
// BOTH budgets are unbounded: see findQualityConstructs' header for why.
inline std::vector<AstQuerySpec> errorMaskQuerySpecs()
{
    std::vector<AstQuerySpec> specs;
    for( const ErrorMaskRule& rule : kErrorMaskRules )
    {
        specs.push_back( { std::string( rule.query ), std::to_string( specs.size() ) } );   // tag = row index (errorMaskRuleIndex)
    }
    return specs;
}
inline std::vector<AstQueryGroup> constructQueryGroups( const std::vector<AstQuerySpec>& specs )
{
    return { { &specs, std::numeric_limits<std::size_t>::max(), nullptr },
             { nullptr, std::numeric_limits<std::size_t>::max(), nullptr, AstWalk::HandlerShapes } };
}

// One file's hits, from the two buckets the shared walk fills for it (query rows, walk rows), with the confirm
// answered from the bytes the caller parsed. The parse worker's half of findQualityConstructs: the same filter and the
// same split, so a carried hit list equals the re-parsed one file for file.
inline void appendFileConstructHits( const std::vector<AstMatch>& queryRows, const std::vector<AstMatch>& walkRows, std::string_view fileBytes,
                                     std::vector<ConstructHit>& out )
{
    std::vector<ErrorMaskHit> kept;
    keepErrorMaskQueryRowsWith( queryRows, kept, [ & ]( const AstMatch& m ) { return errorMaskConfirmInBytes( fileBytes, m ); } );
    for( const ErrorMaskHit& h : kept )
    {
        out.push_back( { h.fileId, h.startByte, h.line, constructTagOf( h.id ) } );
    }
    for( const AstMatch& m : walkRows )
    {
        out.push_back( { m.fileId, m.startByte, m.line, constructTagOf( m.tag ) } );
    }
}

// Deterministic order: (file path, startByte, id) — astQuery sorts (file, startByte, tag), and this re-sort
// makes the tiebreak the rule id rather than its numeric tag.
inline void sortConstructHits( const IngestResult& ing, std::vector<ErrorMaskHit>& hits )
{
    std::sort( hits.begin(), hits.end(), [ & ]( const ErrorMaskHit& a, const ErrorMaskHit& b )
               { return std::tie( ing.files[a.fileId], a.startByte, a.id ) < std::tie( ing.files[b.fileId], b.startByte, b.id ); } );
}

// Run the built-in error-masking table AND the handler/placeholder walk over the tree, in ONE shared read
// and parse (astQueryGrouped: a spec group and an AstWalk::HandlerShapes group). BOTH groups' budgets are
// unbounded on purpose: a per-tag cap truncates a PATH-sorted list, so the two sides of a delta would be cut
// at different files and a TODO or a swallowing catch past the cap would read as added or removed — a phantom
// preexisting-worse row that gates on untouched code. The spec group used to be capped at 5000 per tag, and
// empty-catch-java / empty-catch-cfamily capture EVERY catch body (keepErrorMaskQueryRows filters after the
// query), so a tree with more than 5000 catches crossed it. A match row is a few words; the cost stays linear in
// the matches. Never throws (astQuery degrades per file internally).
inline bool isPlaceholderTag( std::string_view tag ) noexcept
{
    return tag == kShapeStub || tag == kShapeTodo;
}

// The list a walk or carried tag belongs in: debug-print to the debug-leftover kind, stub / todo to placeholder, the rest to error-masking.
inline std::vector<ErrorMaskHit>& constructBucketOf( QualityConstructHits& hits, std::string_view tag ) noexcept
{
    return tag == kShapeDebugPrint ? hits.debug : isPlaceholderTag( tag ) ? hits.placeholder : hits.mask;
}

// QD-CONSTRUCTS-AT-INGEST: the hits the parse worker found in the tree it built (a warm run read them from the cache
// record), so this reads and parses nothing. The cache reader refuses an unknown tag byte. Unsorted.
inline QualityConstructHits carriedConstructHits( const IngestResult& ing )
{
    QualityConstructHits out;
    for( const ConstructHit& h : ing.constructHits )
    {
        const std::string_view tag = constructTagName( h.tag );
        ASSUME( !tag.empty(), "a carried construct tag names a rule or a shape (ingest_cache.h readFileRecord bounds it)" );
        constructBucketOf( out, tag ).push_back( { h.fileId, h.startByte, h.line, std::string( tag ) } );
    }
    return out;
}

// The same hits by reading and parsing every file again (the path every call took before the hits were carried, and
// the one an IngestResult without a whole-tree claim still takes). Unsorted.
inline QualityConstructHits reparsedConstructHits( const IngestResult& ing )
{
    QualityConstructHits               out;
    const std::vector<AstQuerySpec>    specs  = errorMaskQuerySpecs();
    std::vector<std::vector<AstMatch>> groups = astQueryGrouped( ing, constructQueryGroups( specs ) );
    ASSUME( groups.size() == 2, "astQueryGrouped returns exactly one bucket per group it was given" );
    keepErrorMaskQueryRows( ing, groups[0], out.mask );
    for( const AstMatch& m : groups[1] )
    {
        constructBucketOf( out, m.tag ).push_back( { m.fileId, m.startByte, m.line, m.tag } );
    }
    return out;
}

inline bool sameConstructHits( const std::vector<ErrorMaskHit>& a, const std::vector<ErrorMaskHit>& b ) noexcept
{
    return std::equal( a.begin(), a.end(), b.begin(), b.end(), []( const ErrorMaskHit& x, const ErrorMaskHit& y )
                       { return x.fileId == y.fileId && x.startByte == y.startByte && x.line == y.line && x.id == y.id; } );
}

// RIPWIRE_QD_CONSTRUCTS_VERIFY=1 (test/qdconstructscheck.sh): compute BOTH lists for an ingest that carries its hits and
// say on stderr whether they are equal, with the counts, so the identity gate needs no second binary. Off by default:
// no output and no second pass on any normal run.
inline void verifyCarriedConstructHits( const IngestResult& ing, const QualityConstructHits& carried )
{
    QualityConstructHits reparsed = reparsedConstructHits( ing );
    sortConstructHits( ing, reparsed.mask );
    sortConstructHits( ing, reparsed.placeholder );
    sortConstructHits( ing, reparsed.debug );
    const bool equal = sameConstructHits( carried.mask, reparsed.mask ) && sameConstructHits( carried.placeholder, reparsed.placeholder )
                    && sameConstructHits( carried.debug, reparsed.debug );
    rw::emitTo( stderr, "ripwire: qd-constructs-verify equal={} carried_mask={} carried_placeholder={} reparsed_mask={} reparsed_placeholder={}\n",
                equal ? 1 : 0, carried.mask.size(), carried.placeholder.size(), reparsed.mask.size(), reparsed.placeholder.size() );
}

inline QualityConstructHits findQualityConstructs( const IngestResult& ing )
{
    if( ing.files.empty() )
    {
        return {};
    }
    const bool           carried = ing.constructHitsForFiles == ing.files.size();
    QualityConstructHits out     = carried ? carriedConstructHits( ing ) : reparsedConstructHits( ing );
    sortConstructHits( ing, out.mask );
    sortConstructHits( ing, out.placeholder );
    sortConstructHits( ing, out.debug );
    if( carried && std::getenv( "RIPWIRE_QD_CONSTRUCTS_VERIFY" ) != nullptr )
    {
        verifyCarriedConstructHits( ing, out );
    }
    return out;
}

}   // namespace rw
