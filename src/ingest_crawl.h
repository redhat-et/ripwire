#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include "gitcmd.h"         // rw::gitCmd — every git child starts with --no-optional-locks -c core.fsmonitor=false

#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_crawl.h is a SECTION of src/ingest.cpp's translation unit - include it only from ingest.cpp (see the ingest-family split note there)"
#endif
#include "infra/tablelookup.h"   // findByField — the same lookup wrap's agentTarget uses
#include "infra/tschildren.h"    // ChildCursor — the RAII owner of a tree-sitter cursor
#include "infra/namesplit.h"     // namesplit::isIdentChar — the ONE ASCII identifier byte (G2 CUDA sniff token edges)
#include "infra/sortutil.h"      // svLess — string_view order without libstdc++'s length subtraction (#343)
#include "infra/namesplit.h"     // namesplit::isIdentifier — bareIdentifierKey's plain-identifier test
#include "memguard.h"            // #350: memguard::Watch — the crawl stops when the memory guard says so
#include "infra/strkern.h"   // strkern::asciiLower / lowerAsciiCopy — the house A-Z fold (one place per feature family)

// ingest_crawl.h — crawl + parse setup, moved VERBATIM from ingest.cpp in the 2026-08-29 split: the
// limits/skip config, the extension -> {lang, grammar, query} table (lookupLang), capture-role and
// DEF-name policy (roleOf/finalSegment/defNameFromCapture), skip rules, §L1 parse health, the
// JSON/YAML/MD nest-depth guards, the deterministic crawl with its drop taxonomy (collectSources),
// file IO (readFile/readFilePrefix), the A4-P7 stat-gate helpers, and the embedded tags-query text +
// compiled-query cache/prewarm. Everything the ingest pipeline needs BEFORE a file is parsed. Same
// contract as every ingest_*.h: reopens `namespace rw` and the unnamed namespace inside it — one TU,
// one unnamed namespace, internal linkage unchanged, zero new API surface — under the
// RIPWIRE_INGEST_TU guard.

namespace rw
{

namespace
{

// ---- limits / skip config (all in one place) ----
// The per-file byte ceiling is now a RUNTIME value (default kDefaultMaxFileBytes = 4 MB, ingest.h),
// threaded through collectSources so --max-file-size can override it. Kept here as the last-resort
// fallback for any caller that somehow crawls with a zero ceiling.
// (kBinarySniffCap moved to ingest.h — see rw::looksBinary there, now shared with grep's aux-file scan.)

// ---- the extension -> {lang, grammar fn, query file} table (DOD, no per-file switch) ----
using LangFn = const TSLanguage* (*)( void );

struct LangEntry
{
    std::string_view ext;        // file extension incl. leading dot
    Lang             lang;
    LangFn           grammar;
    std::string_view querySub;   // key into the configure-generated embedded tags.scm table
};

// The one extension whose parse is RESTRICTED to a sub-range of the file (its `---` frontmatter).
// Named once so the table row and ingest_sidecap.h's restrictAstroToFrontmatter cannot drift apart.
inline constexpr std::string_view kAstroExt = ".astro";

// The Ruby extension whose top level is a view (a Jbuilder template), named once for the row and ingest_sidecap.h's
// captureRubyBareCalls call, which binds the template's `json` there.
inline constexpr std::string_view kJbuilderExt = ".jbuilder";

// Order does not matter (linear scan); kept grouped by language for readability.
// The extent is EXACT, not headroom: it was 32 with 32 rows, .toml made it 33, .pyi made it 34 and the
// .yml/.yaml pair made it 36, the .php/.phtml/.lua trio made it 40, the .ex/.exs pair made it 42, the
// .rst/.adoc/.org/.mdx prose quartet made it 46, .dart made it 47, .kt made it 48, .hxx made it 49,
// .gd made it 50, .astro made it 51, two later extensions made it 53, Clojure's four made it 57, .proto makes it 58, .smali makes it 59, and .zig makes it 60 (64 in a build with the optional SystemVerilog grammar: .sv/.svh/.v/.vh). Sizing it to the row count makes
// `std::array<bool, kLangTable.size()> present` (the grammar-prewarm set,
// below) exact too, and it turns "added a row and forgot the extent" into a compile error rather than a
// silent drop.
//
// THE PLAIN-TEXT PROSE FORMATS (.rst/.adoc/.org/.mdx), on the SAME grammar and the same walk as markdown.
// docparse.h's kMarkdownGrammarExts is the NAME list every reader-facing prose lens consults; the
// static_assert under this table ties the two together so neither can grow alone. Four SINGLE-PURPOSE
// prose extensions — an extension that exists for nothing but documents — that the crawl indexed nowhere
// before 2026-09-09, so a repository whose decision history lives in `docs/adr/*.rst` got "0 relevant of 0
// document files" out of --recall.
//
// WHY THE MARKDOWN GRAMMAR AND NOT AN EXTRACTOR PER FORMAT. Measured, not assumed. reStructuredText's
// title underlines (`=====`, `-----`) ARE setext headings, so the existing section tier tiles a real .rst
// document with no new code at all and --recall serves the DECISION rather than the whole file. On a real
// 292-file, 2.28 MB astropy `.rst` documentation tree, five pre-registered questions at three budgets:
// heading-tiled answered 15/15 while the same prose with its setext underlines removed (the one-unit
// control) answered 9/15, and tiled was CHEAPER at every budget (mean est_tokens 1299/2659/5379 against
// 1436/2781/6041 at max-tokens 2000/4000/8000). An extractor per format would have bought that same
// benefit for a docText copy of every byte, a second body-resolution rule and a fifth parser to keep
// deterministic. `=` and `-` cover 1321 of that corpus's 1948 underlines (67.8%); `*`/`^`/`"`/`~`/`+`/`#`
// titles are read as prose, which costs recall precision inside a file and nothing else.
//
// SUPERSEDED FOR .rst (#409): the setext reading above got `=` and `-` titles and read every directive as a paragraph, so
// .rst now goes through ingest_rest.h's parser; the grammar row stays as its Lang::Markdown identity. The rest of this note
// stands for .adoc/.org/.mdx.
//
// WHAT THIS HONESTLY DOES NOT DO, disclosed because --recall says `section-granular` only when it is true:
// AsciiDoc's `== Section` and Org-mode's `* Heading` are NOT markdown headings (the former is a paragraph,
// the latter a list item), so those files carry the file-level node alone and serve as ONE whole-file
// unit. A heading detector per format is a later lane with its own measurement. `.mdx` is markdown with
// JSX, which the block grammar already reads as html blocks (opaque). Gate: test/textdocscheck.sh.
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
constexpr std::array<LangEntry, 64> kLangTable = {{
#else
constexpr std::array<LangEntry, 60> kLangTable = {{
#endif
    { ".cpp",  Lang::Cpp,        &tree_sitter_cpp,        "cpp"        },
    { ".cc",   Lang::Cpp,        &tree_sitter_cpp,        "cpp"        },
    { ".cxx",  Lang::Cpp,        &tree_sitter_cpp,        "cpp"        },
    // `.metal` = Metal Shading Language, a C++14 dialect — so it rides the C++ grammar and the C++
    // tags.scm, no grammar or query of its own (fixes a real bug: an entire shader half was invisible,
    // `--callers=ml_styleFor` returned 0). MEASURED on a real 45-shader Metal application tree (864 KB)
    // before this entry was added, not assumed: 0.81% of bytes land inside an ERROR subtree under the C++ grammar
    // (the C grammar: 12.3% — 15x worse; real C++ in the same repo: 0.00%), and every one of the 249
    // distinct `kernel`/`vertex`/`fragment` entry points is still captured, because tree-sitter's error
    // recovery localises the MSL-only qualifier to a single token and keeps the enclosing
    // function_definition intact. A control experiment that blanked every MSL-only keyword
    // (kernel/vertex/fragment/constant/device/threadgroup) before parsing cut ERROR nodes 1068->122 but
    // produced a BYTE-IDENTICAL def-name and ref-name set — so no pre-parse scrub is carried here; it
    // would be pure risk for zero graph gain. Residual known noise: an anonymous `enum : uint { ... }`
    // recovers as a NAMED enum, minting 18 junk t="type" symbols named `uint` across those 45 files
    // (0.04% of that repo's index) — accepted, not special-cased.
    // Lang::Cpp (not a new Lang::Metal) is deliberate: MSL and the C++/ObjC++ host share ONE call
    // namespace through dual-compile headers (`#if __METAL_VERSION__`), which is the whole point of
    // indexing shaders — a separate Lang would need a Metal<->Cpp bridge in langCompatible AND would
    // silently drop out of every `lang == Lang::Cpp` C-family behaviour (scope qualification, clone
    // detection, C-family lint) for no benefit.
    { ".metal", Lang::Cpp,       &tree_sitter_cpp,        "cpp"        },   // Metal Shading Language (MSL) — see above
    // `.cu`/`.cuh` = CUDA C++, on the VENDORED tree-sitter-cuda grammar — NOT the Metal-style ride on
    // the C++ grammar, and that difference is MEASURED, not assumed (2026-08-04 probe, the fixture now
    // at test/cudafix/): under tree_sitter_cpp every definition survived error recovery (__global__/
    // __device__/__launch_bounds__/template kernels — all 12 defs extracted) and device-side call edges
    // resolved, but every `kernel<<<grid, block>>>( args )` LAUNCH site produced no call reference at
    // all — `--callers=rk_reduceSum` returned count=0 — and a `__constant__` module table failed to
    // extract. Losing every host→kernel edge is the exact failure the Metal entry exists to prevent
    // (`--callers=ml_styleFor` = 0), so CUDA earns the real grammar Metal measurably did not need.
    // The former §7b limit (a `__constant__ float T[ 64 ];` module table yielded no symbol) is CLOSED as
    // of kParserVer 60: the real gap was the missing initializer — the r3 q10 patterns required an
    // init_declarator, and the cudaMemcpyToSymbol idiom never has one. tags.scm now carries structural
    // uninitialized-declaration patterns and cudaMemorySpaceQualifierOf gates them at capture time
    // (`__constant__` case-blind; `__device__`/`__managed__` behind the SCREAMING gate) — pinned positive
    // in test/cudacheck.sh §7b, which also pins the by-design non-goals: a lower-case mutable `__device__`
    // global stays out, and an uninitialized declaration with NO memory-space qualifier (the plain-C++
    // extern/static/alignas shapes) is dropped, so non-CUDA C++ maps are unchanged.
    // tree-sitter-cuda is a GENERATED superset of tree-sitter-cpp (grammar.js requires cpp's): its
    // `kernel_call_expression` is aliased to `call_expression` with a `function:` field, so the C++
    // tags.scm ("cpp" below) compiles against it unchanged and launches extract as ordinary calls.
    // Lang::Cpp (not a new Lang::Cuda) for the same deliberate reason as Metal: host and device share
    // ONE call namespace through dual-compile headers (`#ifdef __CUDACC__`), and a separate Lang would
    // need a bridge in langCompatible while dropping out of every C-family behaviour for no benefit.
    { ".cu",   Lang::Cpp,        &tree_sitter_cuda,       "cpp"        },   // CUDA C++ — see above
    { ".cuh",  Lang::Cpp,        &tree_sitter_cuda,       "cpp"        },   // CUDA header (dual-compile lives here)
    // `.h` stays C++-owned (deliberate, L3): a C header parses acceptably under the C++ grammar and
    // `.h` ownership between C/C++/ObjC is inherently ambiguous without a project-config signal this
    // tool doesn't have (an .m/.mm sibling reroutes via looksObjC() below; there is no analogous C
    // content-sniff — `#include <stdio.h>` alone isn't a reliable C-vs-C++ discriminant). graph.h's
    // langCompatible bridges Cpp<->C (like the existing Cpp<->ObjC bridge) so a `.c` DEFINITION still
    // resolves against a call/declaration living in its (C++-parsed) `.h`.
    { ".h",    Lang::Cpp,        &tree_sitter_cpp,        "cpp"        },
    { ".hpp",  Lang::Cpp,        &tree_sitter_cpp,        "cpp"        },
    { ".hh",   Lang::Cpp,        &tree_sitter_cpp,        "cpp"        },
    // A4 (found-items 2026-09-17): `.hxx` (a C++ header spelling, same status as `.hpp`/`.hh`) had no row
    // here — every OTHER per-extension table in the tree (flipimpact.h's dead-code header set, layout.h's
    // --layout scan, lintrules.h, quality.h's isHeaderPath/isTestScriptPath twin, resolve.h's include
    // resolver, verbs_lint.h) already lists `.hxx` alongside `.h`/`.hpp`/`.hh`, so a repository that spells
    // its headers `.hxx` was invisible to the crawl even though every downstream table was ready for it.
    { ".hxx",  Lang::Cpp,        &tree_sitter_cpp,        "cpp"        },
    { ".c",    Lang::C,          &tree_sitter_c,          "c"          },   // plain C (L3) — was entirely invisible before this table gained its own row
    { ".py",   Lang::Python,     &tree_sitter_python,     "python"     },
    { ".pyi",  Lang::Python,     &tree_sitter_python,     "python"     },   // typing stub — often a library's ONLY Python-visible API (a Rust/C core's whole Python surface lives in one .pyi)
    { ".go",   Lang::Go,         &tree_sitter_go,         "go"         },
    { ".rs",   Lang::Rust,       &tree_sitter_rust,       "rust"       },
    { ".ts",   Lang::TypeScript, &tree_sitter_typescript, "typescript" },
    // #285: .tsx gets its OWN querySub ("tsx", queries/tsx/tags.scm), not "typescript" — the tsx
    // grammar is a superset of the plain one, but a query naming a JSX-only node type (added for
    // JSX element call edges) fails to compile against the plain grammar WHOLESALE, which would have
    // taken every .ts symbol/reference down with it. See queries/typescript/tags.scm's header.
    { ".tsx",  Lang::TypeScript, &tree_sitter_tsx,        "tsx"        },
    { ".mts",  Lang::TypeScript, &tree_sitter_typescript, "typescript" },
    { ".cts",  Lang::TypeScript, &tree_sitter_typescript, "typescript" },
    // Astro: the FRONTMATTER ONLY, via the one ts_parser_set_included_ranges call this build makes
    // (ingest_sidecap.h). Rides Lang::TypeScript deliberately — langCompatible() admits only same-Lang
    // pairs, so a Lang of its own would not resolve a frontmatter call into the .ts service it names,
    // which is the entire point of issue #67. Same shape as .tsx/.mts above and .metal/.cu below.
    { kAstroExt, Lang::TypeScript, &tree_sitter_typescript, "typescript" },
    { ".swift", Lang::Swift,     &tree_sitter_swift,      "swift"      },
    { ".m",    Lang::ObjC,       &tree_sitter_objc,       "objc"       },   // Objective-C
    { ".mm",   Lang::ObjC,       &tree_sitter_objc,       "objc"       },   // Objective-C++ (ObjC layer + C-style; C++ partial)
    { ".js",   Lang::JavaScript, &tree_sitter_javascript, "javascript" },   // JavaScript — parent grammar of TypeScript
    { ".jsx",  Lang::JavaScript, &tree_sitter_javascript, "javascript" },   // JSX (the JS grammar parses jsx natively)
    { ".mjs",  Lang::JavaScript, &tree_sitter_javascript, "javascript" },   // ES module
    { ".cjs",  Lang::JavaScript, &tree_sitter_javascript, "javascript" },   // CommonJS module
    { ".sh",   Lang::Bash,       &tree_sitter_bash,       "bash"       },   // shell script
    { ".bash", Lang::Bash,       &tree_sitter_bash,       "bash"       },
    { ".zsh",  Lang::Bash,       &tree_sitter_bash,       "bash"       },   // zsh — parsed with the bash grammar (superset-ish; partial)
    { ".java", Lang::Java,       &tree_sitter_java,       "java"       },   // Java — classes/interfaces/enums/methods/ctors + calls
    { ".rb",   Lang::Ruby,       &tree_sitter_ruby,       "ruby"       },   // Ruby — class/module/def + method calls + require
    // A Rake task file and a Jbuilder view are plain Ruby (test/rubyrakejbuildercheck.sh, parser version 135): what a
    // task or a JSON view calls is a caller like any other. Outside any class their self is known — Rake's `main`, the
    // view — and graph.h RubyTopSelf reads it; a `.jbuilder` file's `json` is the template's (ingest_ruby.h).
    { ".rake", Lang::Ruby,       &tree_sitter_ruby,       "ruby"       },
    { kJbuilderExt, Lang::Ruby,  &tree_sitter_ruby,       "ruby"       },
    { ".json", Lang::Json,       &tree_sitter_json,       "json"       },   // JSON — top-level + 2nd-level object keys as t="sec"; DATA, no call edges
    { ".toml", Lang::Toml,       &tree_sitter_toml,       "toml"       },   // TOML — [table] headers + their keys as t="sec"; DATA, no call edges
    { ".yml",  Lang::Yaml,       &tree_sitter_yaml,       "yaml"       },   // YAML — mapping keys (mdepth<=2, seqs transparent) as t="sec"; DATA, no call edges
    { ".yaml", Lang::Yaml,       &tree_sitter_yaml,       "yaml"       },   // YAML sibling extension (k8s manifests favour it)
    { ".cs",   Lang::CSharp,     &tree_sitter_c_sharp,    "csharp"     },   // C# — classes/structs/interfaces/records/enums/methods/props + calls
    // PHP rides tree-sitter-php's `php/` sub-grammar (NOT `php_only/`) — see CMakeLists. That grammar
    // treats everything outside `<?php … ?>` as `text`, which is why a `.phtml` template and a Blade
    // view (`*.blade.php` — still a `.php` extension) index without an ERROR subtree instead of parsing
    // as one. Both extensions therefore share one row shape; no separate template tier exists or is needed.
    { ".php",  Lang::Php,        &tree_sitter_php,        "php"        },   // PHP — classes/interfaces/traits/enums/functions/methods + calls
    { ".phtml", Lang::Php,       &tree_sitter_php,        "php"        },   // PHP template (markup + <?php ?> islands) — same grammar, same query
    { ".ex",   Lang::Elixir,     &tree_sitter_elixir,     "elixir"     },
    { ".exs",  Lang::Elixir,     &tree_sitter_elixir,     "elixir"     },
    { ".dart", Lang::Dart,       &tree_sitter_dart,       "dart"       },
    // Lua: no classes, no imports. The five function-definition spellings and the one call node are the
    // whole extractable structure (queries/lua/tags.scm states the metatable/dynamic-dispatch floor).
    { ".lua",  Lang::Lua,        &tree_sitter_lua,        "lua"        },   // Lua — function/method defs (5 shapes) + calls
    // GDScript (.gd): Godot's language. A .gd FILE IS A CLASS BODY — `class_name` names it, top-level
    // `func`/`var` are its members — which is why queries/gdscript/tags.scm captures file-scope defs as
    // function/var rather than needing an enclosing class node. `.tscn`/`.tres`/`.gdshader` are NOT
    // indexed: they are scene/resource/shader formats with their own grammars, and none is vendored here.
    { ".gd",   Lang::GDScript,   &tree_sitter_gdscript,   "gdscript"   },   // GDScript — class/func/var/const/enum/signal defs + calls
    // Kotlin: `.kts` (Gradle script DSL) is deliberately NOT a row here yet — its trailing-lambda
    // density needs its own parse-quality probe before riding this grammar; `.kt` only for now.
    { ".kt",   Lang::Kotlin,     &tree_sitter_kotlin,     "kotlin"     },   // Kotlin — classes/objects/interfaces/functions + calls; JVM-bridged to Java (graph.h langCompatible)
    { ".clj",  Lang::Clojure,    &tree_sitter_clojure,    "clojure"    },
    { ".cljs", Lang::Clojure,    &tree_sitter_clojure,    "clojure"    },
    { ".cljc", Lang::Clojure,    &tree_sitter_clojure,    "clojure"    },
    { ".bb",   Lang::Clojure,    &tree_sitter_clojure,    "clojure"    },
    // Protocol Buffers: message / enum / service / rpc / enum value definitions, no call edges (queries/proto/tags.scm).
    { ".proto", Lang::Proto,     &tree_sitter_proto,      "proto"      },
    // Smali: one file is one class. The method's indexed name is class + "->" + signature, built at
    // capture time (ingest_sidecap.h), because the signature node does not repeat the class.
    { ".smali", Lang::Smali,     &tree_sitter_smali,      "smali"      },
    // Zig: .zig source files only (.zon deferred). @import file edges and qualified calls stay deferred in STEP 1.
    { ".zig",  Lang::Zig,        &tree_sitter_zig,        "zig"        },
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    // SystemVerilog/Verilog (optional grammar, -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON): modules, interfaces, packages, programs,
    // classes, functions and tasks; tf calls, method calls and module instantiations (queries/systemverilog/tags.scm).
    // `import pkg::*;` and `include are not file edges in STEP 1.
    { ".sv",   Lang::SystemVerilog, &tree_sitter_systemverilog, "systemverilog" },
    { ".svh",  Lang::SystemVerilog, &tree_sitter_systemverilog, "systemverilog" },
    { ".v",    Lang::SystemVerilog, &tree_sitter_systemverilog, "systemverilog" },
    { ".vh",   Lang::SystemVerilog, &tree_sitter_systemverilog, "systemverilog" },
#endif
    { ".md",   Lang::Markdown,   &tree_sitter_markdown,   ""           },   // Markdown DOC tier — headings/sections via extractMarkdown()'s custom tree walk; NO tags.scm (query stays "")
    { ".markdown", Lang::Markdown, &tree_sitter_markdown, ""           },   // sibling extension, same walk
    { ".rst",  Lang::Markdown,   &tree_sitter_markdown,   ""           },   // reStructuredText — read by ingest_rest.h, no parse with this grammar
    { ".adoc", Lang::Markdown,   &tree_sitter_markdown,   ""           },   // AsciiDoc — whole-file unit (see above)
    { ".org",  Lang::Markdown,   &tree_sitter_markdown,   ""           },   // Org-mode — whole-file unit (see above)
    { ".mdx",  Lang::Markdown,   &tree_sitter_markdown,   ""           },   // MDX — markdown with JSX islands
}};

// SIBLING-COMPLETENESS GUARD (METHODOLOGY §3), at COMPILE time. docparse.h owns the NAME list every
// reader-facing prose lens consults; this table owns the GRAMMAR rows. Adding a format to one and not the
// other is exactly the defect this lane fixed — `.rst` counted as prose for ordering while the crawl
// indexed it nowhere — so it is made impossible rather than merely documented.
constexpr bool everyMarkdownGrammarExtHasARow() noexcept
{
    for( const std::string_view ext : docparse::kMarkdownGrammarExts )
    {
        // findIndexByField, not findByField: GCC rejects the pointer-vs-null compare of an array-derived
        // address in constant evaluation under the sanitizer flags (#347); the index form is clean on
        // every front end.
        const std::size_t rowIdx = findIndexByField( kLangTable, &LangEntry::ext, ext );
        if( rowIdx == std::size( kLangTable ) || kLangTable[rowIdx].lang != Lang::Markdown )
        {
            return false;
        }
    }
    return true;
}

static_assert( everyMarkdownGrammarExtHasARow(),
               "every docparse::kMarkdownGrammarExts entry needs a kLangTable row on Lang::Markdown — "
               "a prose format admitted by one and not the other is indexed nowhere while every lens calls it prose" );

// SIBLING-COMPLETENESS GUARD #2, the same idea for the verb-time language classifier. lintrules.h's langOfPath buckets
// an indexed file by language for --lint-rules, --deps/--arch, co-change's dep_capable=, --nonlocal-state and the lint
// catalog, from its own kLintExtRows table. That table used to be "kept in sync by hand", and hand sync is how PR #233
// lost its `.gd` row. This is the one translation unit that sees both tables, so the sync is asserted here:
//   - every kLangTable row carries an extension and a grammar (a zero-filled tail row has neither);
//   - a CODE row (model.h isCodeLang) is in kLintExtRows with the SAME Lang, and a data/doc row is not;
//   - every kLintExtRows row names a kLangTable row with the same Lang (a lint row the crawl never admits is dead).
// Each check returns the first offending ROW INDEX, and the table's size when clean. It never returns an extension
// string: the first draft did, with "" for clean, and a zero-filled row's extension is also "", so the check passed
// the very defect it exists for. The index is what the compiler's note prints ("'41 == 48'").
constexpr std::size_t firstCrawlRowLangOfPathMisbuckets() noexcept
{
    for( std::size_t index = 0; index < kLangTable.size(); ++index )
    {
        const LangEntry&  row      = kLangTable[index];
        const std::size_t lintIdx  = findIndexByField( kLintExtRows, &LintExtRow::ext, row.ext );   // index form: #347
        const bool lintFound       = lintIdx != std::size( kLintExtRows );
        const bool isMirrored      = lintFound && kLintExtRows[lintIdx].lang == row.lang;
        // The grammar-pointer-vs-null clause is the ONE part of this guard GCC cannot constant-evaluate
        // when the grammar TUs are ASan-instrumented ("'(tree_sitter_cpp == 0)' is not a constant
        // expression", #347); clang accepts it under the same flags. The degrade is scoped to exactly
        // that front end + flag pair — the "REAL but reduced" posture CMakeLists announces for the GCC
        // sanitizer stack — and every other build asserts the grammar non-null in full.
#if defined( __SANITIZE_ADDRESS__ ) && !defined( __clang__ )
        const bool grammarNull = false;
#else
        const bool grammarNull = row.grammar == nullptr;
#endif
        if( row.ext.empty() || grammarNull || ( isCodeLang( row.lang ) ? !isMirrored : lintFound ) )
        {
            return index;
        }
    }
    return kLangTable.size();
}

constexpr std::size_t firstLangOfPathRowTheCrawlNeverAdmits() noexcept
{
    for( std::size_t index = 0; index < std::size( kLintExtRows ); ++index )
    {
        const LintExtRow& row      = kLintExtRows[index];
        const std::size_t crawlIdx = findIndexByField( kLangTable, &LangEntry::ext, row.ext );   // index form: #347
        if( crawlIdx == std::size( kLangTable ) || kLangTable[crawlIdx].lang != row.lang )
        {
            return index;
        }
    }
    return std::size( kLintExtRows );
}

static_assert( firstCrawlRowLangOfPathMisbuckets() == kLangTable.size(),
               "a kLangTable row is empty, or a CODE row is missing from lintrules.h kLintExtRows (or names another Lang), "
               "or a data/doc row is in it — langOfPath would call an indexed file the wrong language" );
static_assert( firstLangOfPathRowTheCrawlNeverAdmits() == std::size( kLintExtRows ),
               "a lintrules.h kLintExtRows row names an extension kLangTable does not admit under the same Lang" );

// The language of a file the crawl ALREADY admitted. A `.txt` reaches files[] only when SphinxTxtRoots declared it, so here
// it reads as reST; lookupLang itself keeps answering no, since it is the admission test for every other caller.
const LangEntry* lookupLang( std::string_view ext ) noexcept;
inline const LangEntry* lookupLangOfCrawledFile( std::string_view ext ) noexcept
{
    return lookupLang( ext == ".txt" ? std::string_view( ".rst" ) : ext );
}

const LangEntry* lookupLang( std::string_view ext ) noexcept
{
    return findByField( kLangTable, &LangEntry::ext, ext );
}

std::string lowerExtensionOf( std::string_view path )
{
    const std::size_t slash = path.find_last_of( '/' );
    const std::size_t base  = ( slash == std::string_view::npos ) ? 0 : slash + 1;
    const std::size_t dot   = path.find_last_of( '.' );
    if( dot == std::string_view::npos || dot <= base )
    {
        return {};
    }

    return strkern::lowerAsciiCopy( path.substr( dot ) );
}

// ---- capture-name prefix -> role. @definition.* -> DEF, @reference.* -> REF, @import.* -> IMP. ----
// `Import` is the shared import-capture vocabulary of #358: one `@import.path` per WRITTEN specifier,
// declared in the grammar's own tags.scm and normalised by ONE specifier normaliser per DepDialect
// (src/ingest_importcap.h), in place of the per-language extractors this replaces.
enum class CapRole : std::uint8_t { Ignore, NameOnly, Def, Ref, Import };

// Map the part AFTER "definition."/"reference." to a SymKind. Falls back to Other.
SymKind defKind( std::string_view tail ) noexcept
{
    if( tail == "function" )
    {
        return SymKind::Function;
    }
    if( tail == "method" )
    {
        return SymKind::Method;
    }
    if( tail == "class" )
    {
        return SymKind::Class;
    }
    if( tail == "struct" )
    {
        return SymKind::Struct;
    }
    if( tail == "interface" )
    {
        return SymKind::Interface;
    }
    if( tail == "var" )
    {
        return SymKind::Var;
    }
    if( tail == "constant" )
    {
        return SymKind::Var;
    }
    if( tail == "cjsexport" )      // JS `module.exports.NAME = fn` / `exports.NAME = fn` — gated (isCjsExportTarget)
    {
        return SymKind::Function;
    }
    if( tail == "classfactory" )   // JS/TS `const Sub = Base.extend('Sub', …)` — gated (isJsClassFactory)
    {
        return SymKind::Class;
    }
    if( tail == "protomethod" )    // JS `Foo.prototype.NAME = fn` — gated (isPrototypeMemberTarget)
    {
        return SymKind::Method;
    }
    if( tail == "enummember" )     // Python `NAME = value` in an enum-family class — gated (isPyEnumMemberTarget)
    {
        return SymKind::Var;
    }
    if( tail == "testmacroblock" )   // LB-E: doctest/Catch2 `TEST_CASE( "title" ) { … }` — gated (testMacroBlockPartsOf)
    {
        return SymKind::Function;
    }
    if( tail == "module" )
    {
        return SymKind::Other;
    }
    if( tail == "macro" )
    {
        // macro-edges round: honest kind (was Function). C preproc_def/preproc_function_def, C++
        // preproc_function_def, Rust macro_definition — t="macro", a disclosed-degraded callable.
        return SymKind::Macro;
    }
    if( tail == "field" )          // member variable (card A3) — gated (dropGatedCapture: static members / non-self targets drop)
    {
        return SymKind::Field;
    }
    if( tail == "type" )
    {
        return SymKind::Struct; // typedef/alias/enum bucket (every grammar but Go's; model.h NamedType note)
    }
    // honesty-small-068: the Go type_spec split — the grammar's `type:` field PROVES the form, so the kind says it.
    if( tail == "definedtype" )    // `type N string`, `type L[T any] []T`, `type W Other` — a defined type, not a struct
    {
        return SymKind::NamedType;
    }
    if( tail == "functype" )       // `type F func(...)`
    {
        return SymKind::FuncType;
    }
    if( tail == "alias" )          // `type A = B`
    {
        return SymKind::Alias;
    }
    if( tail == "section" )
    {
        return SymKind::Section; // JSON object keys (t="sec"), same kind as markdown headings
    }
    if( tail == "yamlkey" )        // YAML mapping keys — gated (yamlKeyCaptureDropped: depth cut + merge key)
    {
        return SymKind::Section;
    }
    return SymKind::Other;
}

CapRole roleOf( std::string_view cap, SymKind& kindOut ) noexcept
{
    constexpr std::string_view kDef = "definition.";
    constexpr std::string_view kRef = "reference.";
    constexpr std::string_view kImp = "import.";

    if( cap == "name" )
    {
        return CapRole::NameOnly;
    }

    if( cap.size() > kDef.size() && cap.substr( 0, kDef.size() ) == kDef )
    {
        kindOut = defKind( cap.substr( kDef.size() ) );
        return CapRole::Def;
    }
    if( cap.size() > kRef.size() && cap.substr( 0, kRef.size() ) == kRef )
    {
        return CapRole::Ref;
    }
    // @import.* is tested AFTER @reference.* on purpose: the two families must stay disjoint, and an
    // earlier arm silently swallowing an import capture would look like a working query.
    if( cap.size() > kImp.size() && cap.substr( 0, kImp.size() ) == kImp )
    {
        return CapRole::Import;
    }

    return CapRole::Ignore;   // @doc, @local.scope, etc.
}

// ---- final identifier segment (ns::f / pkg.F / mod::f -> last segment) ----
std::string finalSegment( std::string_view raw )   // allocates a std::string → not noexcept
{
    // A C++ OPERATOR name (`operator<`, `operator<<`, `operator<=>`, `operator bool`) is the one place a
    // name legitimately carries `<`/`::`-looking punctuation that is NOT a scope/type-arg separator — the
    // `<`-strip and "::"/"." splits below would mangle it to a bare `operator`. Detect the `operator`
    // keyword segment (bare `operator...` or the last `Scope::operator...`) and return it whole. Guarded on
    // a following non-identifier char so a normal identifier that merely starts with "operator" (e.g.
    // `operatorId`) still falls through to the generic path unchanged.
    if( const std::size_t op = raw.rfind( "operator" ); op != std::string_view::npos )
    {
        const bool atSegStart = ( op == 0 ) || ( raw[ op - 1 ] == ':' ) || ( raw[ op - 1 ] == '.' );
        const std::size_t after = op + 8;   // one-past `operator`
        const bool isOpToken = after >= raw.size()
                            || !( strkern::isAsciiAlnum( raw[ after ] ) || raw[ after ] == '_' );
        if( atSegStart && isOpToken )
        {
            return std::string( raw.substr( op ) );   // `operator<<`, `operator bool`, etc. — verbatim
        }
    }

    // FIX #1 (generic base/impl): drop a type-argument list before ANYTHING else. A base/impl name
    // handed back as `generic_type` carries `<...>` (Java `Base<String>`, Rust `Wrapper<T>`) whose
    // bare form (`Base`/`Wrapper`) is what byName keys on. The strip MUST precede the "::"/"." split,
    // or a `::` INSIDE the args (`Foo<A::B>`) would be mistaken for the segment separator. A name never
    // legitimately contains a bare '<' (only a type-argument list opens one), so truncating at the FIRST
    // '<' is safe; the C++/TS bare-identifier path has no '<' → no-op (byte-identical). One carve-out:
    // a type-argument list always FOLLOWS an identifier, so a name that STARTS with '<' is not a generic
    // — it is a Swift operator function (`<`, `<=`, `<+>`), which the strip would erase to "".
    if( const std::size_t lt = raw.find( '<' ); lt != std::string_view::npos && lt > 0 )
    {
        raw = raw.substr( 0, lt );
    }

    // already a bare identifier in nearly all cases; defensive split on '.' and "::".
    std::size_t pos = raw.rfind( "::" );
    if( pos != std::string_view::npos )
    {
        raw = raw.substr( pos + 2 );
    }
    pos = raw.rfind( '.' );
    if( pos != std::string_view::npos )
    {
        raw = raw.substr( pos + 1 );
    }

    // trim trailing whitespace a `Base <String>` / `Wrapper <T>` spacing left behind (grammars usually
    // hand back tight text, but a space before the '<' would otherwise leave `Base ` after the strip).
    while( !raw.empty() && ( raw.back() == ' ' || raw.back() == '\t' ) )
    {
        raw.remove_suffix( 1 );
    }
    return std::string( raw );
}

/// The key of an identifier the language may also spell quoted (LangFacts::quotedIdentifiers): Zig's `@"name"` is `name` when the
/// quotes are needless — `name` is a plain identifier ([A-Za-z_][A-Za-z0-9_]*) and neither a keyword, a primitive
/// (kZigReservedIdentifiers) nor an `i<N>` / `u<N>` integer type. Any other spelling is returned verbatim, so a definition and a
/// reference meet on one key whichever way each is written (CR 4970999385).
inline std::string bareIdentifierKey( QuotedIdentifier form, std::string_view raw )
{
    if( form != QuotedIdentifier::ZigAt || raw.size() < 4 || !raw.starts_with( "@\"" ) || !raw.ends_with( '"' ) )
    {
        return std::string( raw );
    }
    const std::string_view name    = raw.substr( 2, raw.size() - 3 );
    const bool             intType = name.size() > 1 && ( name.front() == 'i' || name.front() == 'u' )
                                     && std::ranges::all_of( name.substr( 1 ), []( char c ) noexcept { return strkern::isAsciiDigit( c ); } );
    if( !namesplit::isIdentifier( name ) || intType || rw::sortutil::binarySearch( kZigReservedIdentifiers, name, rw::sortutil::svLess ) )
    {
        return std::string( raw );
    }
    return std::string( name );
}

// ---- the DEF-name policy: which captured names get finalSegment's scope split, and which are whole ----
// Most code languages want the split — `ns::f` / `pkg.F` must key on the bare `f` that byName resolves.
// The DATA-CONFIG languages want the opposite, because there a `.` is part of the NAME and not a scope
// separator: a TOML table header IS its dotted spelling, so `[tool.ruff.lint]` must be findable as
// `tool.ruff.lint` rather than as `lint` — a name that collides with every other `lint` in a repo and makes
// `--grep=tool.ruff` miss the very table it names.
//
// JSON belongs here for the SAME reason and was ALREADY wrong before TOML existed: a package.json
// dependency `"lodash.merge"` was indexed as `merge` (measured; the TOML round's sibling sweep is what
// surfaced it). YAML is the third tenant: a `dotted.plain.key:` is one key whose name contains dots.
// Covering all three is the sibling-completeness rule docs/METHODOLOGY.md §3 calls the dominant
// defect class here — fixing the instance and leaving its sibling broken is the failure it names.
//
// For data-config languages, preserving dots cannot widen the call graph: they emit no @reference
// captures, and graph.h's langCompatible isolates them from code languages.
// Elixir DOES emit call references. Its module/protocol names retain their dotted spelling here;
// function-definition captures are already bare names. captureTagsFacts still applies finalSegment
// to reference names, so preserving Elixir definition captures does not create a byName mismatch.
//
// This lives beside finalSegment rather than inside captureTagsFacts on purpose — the caller is a very
// large function already over the complexity bar, and a policy branch buried in it is both invisible and
// a measured regression (--quality-delta scored the inline ternary at +3 ccx).
/// Return an owned definition lookup name, preserving config keys and Elixir module names verbatim.
std::string defNameFromCapture( Lang lang, std::string_view raw )
{
    if( const LangFacts& lf = langFacts( lang ); lf.verbatimIdentifierCaptures )
    {
        return bareIdentifierKey( lf.quotedIdentifiers, raw );
    }
    if( lang == Lang::Json || lang == Lang::Toml || lang == Lang::Yaml || lang == Lang::Elixir || lang == Lang::Clojure || lang == Lang::Smali )
    {
        return std::string( raw );
    }
    return finalSegment( raw );
}

// ---- skip rules ----
bool isDenylistedName( std::string_view name ) noexcept
{
    auto endsWith = [ name ]( std::string_view suf ) noexcept
    {
        return name.size() >= suf.size() && name.substr( name.size() - suf.size() ) == suf;
    };

    if( name == "package-lock.json" )
    {
        return true; // npm lockfile — huge, machine-generated, zero config value
    }
    if( name == "npm-shrinkwrap.json" )
    {
        return true; // npm lockfile variant (same shape/size as package-lock)
    }
    if( endsWith( ".min.js" ) )
    {
        return true;
    }
    if( endsWith( "_pb2.py" ) )
    {
        return true;
    }
    if( endsWith( ".pb.go" ) )
    {
        return true;
    }
    return false;
}

// (looksBinary moved to ingest.h as rw::looksBinary — unqualified lookup below still finds it, same namespace.)

// MINIFIED-LEX, per line (owner 12-08: "yes, switch it to per-line"). A line is MINIFIED when it is long, packed CODE: at least
// kMinifiedMinLineBytes, under kMinifiedWsPerMille whitespace, and — in a code language — still both once its string
// literals, regex literals and comments are set aside. A base64 table in a string, a long regex, a long comment or an inline source map is data, so its
// line stays indexed; so does every line that is unsure (precision over recall). Only a CODE language has minified lines: in
// JSON / YAML / TOML / Markdown the literals are the content, a packed line is data, and its keys stay indexed (the RECALL arm
// found package.json script keys among the drops a data-file rule made). The parse pool (ingest_parsepool.h
// pruneMinifiedLineFacts) drops the nested defs that start on a minified line and the references, binds and route uses on
// it; every other line of the file is indexed.
using ByteSpans = std::vector<std::pair<std::uint32_t, std::uint32_t>>;

inline bool isLiteralOrCommentNode( TSNode n )
{
    if( !ts_node_is_named( n ) )
    {
        return false;
    }
    const std::string_view type = ts_node_type( n );   // a regex literal is data too: openclaw's 2.5 KB route and phrase patterns
    return type.ends_with( "string" ) || type.ends_with( "string_literal" ) || type.ends_with( "comment" ) || type.ends_with( "regex" )
        || type.ends_with( "regex_literal" );
}

inline std::uint32_t asciiWhitespaceIn( std::string_view text ) noexcept
{
    std::uint32_t blanks = 0;   // a line's own bytes: no '\n'
    for( const char c : text )
    {
        switch( c )
        {
            case ' ': case '\t': case '\r': case '\f': case '\v':
                ++blanks;
                break;
            default:
                break;
        }
    }
    return blanks;
}

inline bool packedPerMille( std::uint64_t wsBytes, std::uint64_t judgedBytes ) noexcept
{
    return judgedBytes >= kMinifiedMinLineBytes && wsBytes * 1000ull < std::uint64_t( kMinifiedWsPerMille ) * judgedBytes;
}

// one candidate line: [start, end) without its '\n', its whitespace, and the literal/comment share of both
struct PackedLine
{
    std::uint32_t start = 0, end = 0, ws = 0, literalBytes = 0, literalWs = 0;
};

// the long, low-whitespace lines: the only ones the literal walk below looks at (most files have none)
inline std::vector<PackedLine> longPackedLines( std::string_view bytes )
{
    std::vector<PackedLine> lines;
    for( std::size_t start = 0; start < bytes.size(); )
    {
        const std::size_t newline = bytes.find( '\n', start );
        const std::size_t end     = newline == std::string_view::npos ? bytes.size() : newline;
        if( end - start >= kMinifiedMinLineBytes )
        {
            const std::uint32_t ws = asciiWhitespaceIn( bytes.substr( start, end - start ) );
            if( packedPerMille( ws, end - start ) )
            {
                lines.push_back( { std::uint32_t( start ), std::uint32_t( end ), ws } );
            }
        }
        start = end + 1;
    }
    return lines;
}

// adds a literal/comment node's overlap with the candidate lines (ascending, disjoint) to their literal tallies; false ⇒ the
// node overlaps none of them, so nothing beneath it can either
inline bool tallyLiteralOverlap( std::vector<PackedLine>& lines, std::string_view bytes, TSNode n, bool literal )
{
    const std::uint32_t nodeStart = ts_node_start_byte( n );
    const std::uint32_t nodeEnd   = ts_node_end_byte( n );
    auto line = rw::sortutil::upperBound( lines.begin(), lines.end(), nodeStart, std::less<>{}, &PackedLine::end );   // the first line ending past it
    if( line == lines.end() || line->start >= nodeEnd )
    {
        return false;
    }
    for( ; literal && line != lines.end() && line->start < nodeEnd; ++line )
    {
        const std::uint32_t lo = std::max( nodeStart, line->start );
        const std::uint32_t hi = std::min( nodeEnd, line->end );
        line->literalBytes += hi - lo;
        line->literalWs    += asciiWhitespaceIn( bytes.substr( lo, hi - lo ) );
    }
    return true;
}

// ONE walk of the tree that skips every subtree no candidate line overlaps and stops at each literal or comment
inline void tallyLiteralBytes( TSNode root, std::string_view bytes, std::vector<PackedLine>& lines )
{
    ChildCursor   owner( root );   // RAII: the cursor is freed on every exit, a throwing visit included
    TSTreeCursor& cursor  = owner.cur;
    bool          descend = true;
    const auto    visit   = [ & ]
    {
        const TSNode n       = ts_tree_cursor_current_node( &cursor );
        const bool   literal = isLiteralOrCommentNode( n );
        return tallyLiteralOverlap( lines, bytes, n, literal ) && !literal;
    };
    for( ;; )
    {
        if( descend && ts_tree_cursor_goto_first_child( &cursor ) )
        {
            descend = visit();
            continue;
        }
        while( !ts_tree_cursor_goto_next_sibling( &cursor ) )
        {
            if( !ts_tree_cursor_goto_parent( &cursor ) )
            {
                return;
            }
        }
        descend = visit();
    }
}

// THE per-line verdict: the file's minified lines, ascending ([start, end) byte spans, newline excluded)
inline ByteSpans minifiedLineSpans( TSNode root, std::string_view bytes, Lang lang )
{
    if( !isCodeLang( lang ) || ts_node_is_null( root ) )   // model.h: a data or doc language has no minified line
    {
        return {};
    }
    std::vector<PackedLine> lines = longPackedLines( bytes );
    if( !lines.empty() )
    {
        tallyLiteralBytes( root, bytes, lines );
    }
    ByteSpans spans;
    for( const PackedLine& l : lines )
    {
        if( packedPerMille( l.ws - l.literalWs, ( l.end - l.start ) - l.literalBytes ) )
        {
            spans.emplace_back( l.start, l.end );
        }
    }
    return spans;
}

// FileHealth::minifiedLineBytes: the bytes on the file's minified lines, saturating (the parse pool sets it beside the health)
inline std::uint32_t minifiedLineBytesOf( TSNode root, std::string_view bytes, Lang lang )
{
    std::uint64_t minifiedBytes = 0;
    for( const auto& [lineStart, lineEnd] : minifiedLineSpans( root, bytes, lang ) )
    {
        minifiedBytes += lineEnd - lineStart;
    }
    return std::uint32_t( std::min<std::uint64_t>( minifiedBytes, 0xFFFFFFFFull ) );
}

// FileHealth::copyrightHolder (NOISE-TIERS, fornoisetier.h): WHO the file's leading comment says holds its copyright, as a hash of
// the holder's first two words (lowercase ASCII letters; "the", "by" and the "(c)" sign skipped), 0 when the first
// kCopyrightScanBytes carry no such line. Only a COMMENT line counts — one inside a /* */ or <!-- --> block, or one opening with a
// line-comment marker (//, #, --, ;) — and only when, after the markers, it STARTS with "copyright" (or "(c) copyright"): "the above
// copyright notice" in a licence body is not a holder line. "Copyright (c) IBM Corporation, 2000" and "Copyright 2005, Google Inc."
// read as "ibm corporation" and "google inc". The rule is language-neutral: it reads bytes, not a grammar.
inline constexpr std::size_t kCopyrightScanBytes = 2048;
namespace copyright_detail
{
// One line of the leading region: is it a COMMENT line (inside a /* */ or <!-- --> block, or opening with //, #, -- or ;)? `inBlock`
// carries the block state to the next line. Returns the text after "copyright" when the comment line, its markers and an
// optional "(c)" stripped, starts with it; empty otherwise.
inline std::string_view holderTextOfLine( std::string_view line, bool& inBlock ) noexcept
{
    line = line.substr( std::min( line.size(), line.find_first_not_of( " \t\r" ) ) );   // leading blanks off
    bool comment = inBlock || line.starts_with( "//" ) || line.starts_with( "#" ) || line.starts_with( "--" ) || line.starts_with( ";" );
    if( line.starts_with( "/*" ) || line.starts_with( "<!--" ) )
    {
        comment = inBlock = true;
    }
    if( line.contains( "*/" ) || line.contains( "-->" ) )
    {
        inBlock = false;
    }
    const std::size_t words = line.find_first_not_of( "/*#-;!< \t" );
    line = comment && words != std::string_view::npos ? line.substr( words ) : std::string_view();
    if( strkern::lowerFoldedStartsWith( line, "(c)" ) )
    {
        line = line.substr( std::min( line.size(), line.find_first_not_of( " \t\r", 3 ) ) );
    }
    return strkern::lowerFoldedStartsWith( line, "copyright" ) ? line.substr( 9 ) : std::string_view();
}
// The holder's first two words, lowercase ASCII letters ("the", "by", "copyright" and the "(c)" sign skipped), as an FNV-1a hash;
// 0 when the text names no one ("Copyright 2005").
inline std::uint32_t holderHashOf( std::string_view text ) noexcept
{
    std::string holder;
    int         words = 0;
    for( std::size_t i = 0; i < text.size() && words < 2; )
    {
        std::size_t j = i;
        while( j < text.size() && strkern::isAsciiAlpha( text[j] ) )
        {
            ++j;
        }
        const std::string word = strkern::lowerAsciiCopy( text.substr( i, j - i ) );
        const bool parenC = word == "c" && i > 0 && text[i - 1] == '(';
        if( !word.empty() && !parenC && word != "the" && word != "by" && word != "copyright" )
        {
            holder += ( words++ == 0 ? "" : " " ) + word;
        }
        i = std::max( j, i + 1 );
    }
    // FNV-1a 32 (the value is stored in the cache's FileHealth record, so it must not change). The product is taken in 64 bits
    // and truncated explicitly: a wrapping uint32 multiply is fatal under G1's `integer` sanitizer group (rc=134 on the first
    // copyright header the asan crawl meets), and a 32 x 24-bit product cannot overflow 64 bits.
    std::uint32_t h = 2166136261u;
    for( const char c : holder )
    {
        const std::uint64_t product = std::uint64_t( h ^ hashutil::toByte( c ) ) * 16777619ull;
        h = static_cast<std::uint32_t>( product & 0xffffffffull );
    }
    return words == 0 ? 0u : ( h == 0 ? 1u : h );
}
}   // namespace copyright_detail

inline std::uint32_t copyrightHolderOf( std::string_view bytes ) noexcept
{
    const std::string_view head = bytes.substr( 0, std::min( bytes.size(), kCopyrightScanBytes ) );
    bool inBlock = false;
    for( std::size_t start = 0; start < head.size(); )
    {
        const std::size_t nl  = head.find( '\n', start );
        const std::size_t end = nl == std::string_view::npos ? head.size() : nl;
        const std::string_view text = copyright_detail::holderTextOfLine( head.substr( start, end - start ), inBlock );
        start = end + 1;
        if( const std::uint32_t h = copyright_detail::holderHashOf( text ); h != 0 )
        {
            return h;
        }
    }
    return 0;
}

// §L1 — PARSE HEALTH, measured on the tree the ingest ALREADY built (no second parse, no second read).
//
// What it answers: of the files that ARE in the index, which ones did the parser only partly understand,
// and which ones look machine-written? Before this, a corpus of 252 deliberately-invalid Python files
// reported oversize="0" — "index complete" — while every symbol drawn from it was garbage.
//
// COST. `ts_node_has_error` is a flag on the subtree, so a clean file pays one O(1) test and nothing
// else; the walk below descends only into children that carry the flag, so it is proportional to the
// damage rather than to the file. The whitespace sample is a bounded 4 KB scan of bytes already in cache.
//
// WHY TOP-MOST ERROR SPANS. An ERROR node's subtree is itself full of error-flagged nodes; summing all of
// them would count the same bytes many times and produce a ratio above 1. Descent stops at the outermost
// ERROR, so errBytes is a true byte measure of "what the parser could not interpret". MISSING nodes are
// zero-width by construction (the parser inserted a token that was not there), so they contribute to
// errNodes and nothing to errBytes — which is exactly why BOTH numbers are disclosed, not just a ratio.
//
// errNodes/errBytes ALSO count invalid UTF-8 byte sequences found in the leading whitespace-sample window
// (one per bad sequence, since tree-sitter's error recovery does not reliably flag them as ERROR/MISSING —
// a garbage byte run can parse as an unrecognized leaf with no error node at all).
FileHealth measureFileHealth( TSNode root, std::string_view bytes )
{
    FileHealth h;
    h.fileBytes = std::uint32_t( bytes.size() > 0xFFFFFFFFull ? 0xFFFFFFFFull : bytes.size() );

    // Walks the sample codepoint-by-codepoint (jsonesc::utf8SeqLen, already the shared UTF-8 validator
    // for mcp.h/ccjson.h) rather than byte-by-byte: a whitespace byte is only meaningful outside a
    // multi-byte sequence, and this lets the same pass also catch invalid UTF-8 — see below — for free.
    // A bad sequence resyncs one byte at a time, same as any decoder recovering from garbage. Bad
    // sequences are recorded as ascending START POSITIONS (the scan runs left to right), which is what
    // lets the ERROR walk below dedup against them with std::lower_bound instead of a per-span scan.
    const std::size_t         sample = bytes.size() < kHealthWsSampleBytes ? bytes.size() : kHealthWsSampleBytes;
    std::uint32_t              ws    = 0;
    std::vector<std::uint32_t> badUtf8Positions;
    for( std::size_t i = 0; i < sample; )
    {
        const int seqLen = jsonesc::utf8SeqLen( bytes.data(), i, bytes.size() );
        if( seqLen == 0 )
        {
            badUtf8Positions.push_back( std::uint32_t( i ) );
            ++i;
            continue;
        }
        if( seqLen == 1 )
        {
            const unsigned char c = ( unsigned char ) bytes[ i ];
            if( c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v' )
            {
                ++ws;
            }
        }
        i += std::size_t( seqLen );
    }
    h.wsBytes = ws;

    // Invalid UTF-8 in the leading sample is unparseable content by construction, but tree-sitter's own
    // error recovery does not reliably surface it as an ERROR/MISSING node (a garbage byte run can be
    // swallowed as an unrecognized leaf with no error flag at all — confirmed empirically on a random-byte
    // .kt file: ts_node_has_error(root) came back false). Fold it into errNodes/errBytes rather than adding
    // a parallel disclosure field: it is exactly what those two attributes already mean to a reader —
    // "bytes this build could not interpret" — just found by a byte-level scan instead of a tree walk.
    // A position that falls inside a top-most ERROR span below is the SAME problem tree-sitter already
    // flagged there, and counting it twice would push err_ratio (errBytes/fileBytes) past its documented
    // <=1.0 ceiling — so coverage is tallied WHILE walking and folded in ONCE, after, rather than adding
    // every position up front and backing out duplicates mid-walk: `h` holds a correct value at every
    // point in this function, never a transiently over-counted one a reader mid-function could observe.
    if( !ts_node_has_error( root ) )
    {
        // no ERROR span for a bad sequence to overlap — every one found is a genuinely new finding
        h.errNodes += std::uint32_t( badUtf8Positions.size() );
        h.errBytes += std::uint32_t( badUtf8Positions.size() );
        return h;
    }

    std::vector<TSNode> stack;
    ChildCursor         cursor( root );   // reused across nodes — this walk never recurses
    stack.push_back( root );
    std::uint32_t coveredBadUtf8 = 0;   // badUtf8Positions entries already inside a counted top-most ERROR span
    while( !stack.empty() )
    {
        const TSNode n = stack.back();
        stack.pop_back();
        if( ts_node_is_error( n ) )
        {
            ++h.errNodes;
            const std::uint32_t lo = ts_node_start_byte( n );
            const std::uint32_t hi = ts_node_end_byte( n );
            h.errBytes += hi > lo ? hi - lo : 0u;
            if( hi > lo && !badUtf8Positions.empty() )
            {
                const auto lo_it = rw::sortutil::lowerBound( badUtf8Positions.begin(), badUtf8Positions.end(), lo );
                const auto hi_it = rw::sortutil::lowerBound( lo_it, badUtf8Positions.end(), hi );
                coveredBadUtf8 += std::uint32_t( hi_it - lo_it );
            }
            continue;   // top-most only — see the note above
        }
        if( ts_node_is_missing( n ) )
        {
            ++h.errNodes;
            continue;
        }
        // O(children), not O(children²). The root of a RECOVERED file is exactly where the width is
        // largest and least controlled — one comment flood plus one unparseable token measured 56× the
        // identical flood with no error in it before this became a cursor (test/childwalkscalecheck.sh,
        // arm B4; the rule is on src/infra/tschildren.h). Filtered in place: `stack` is the work list,
        // and only the children that carry an error belong on it.
        forEachChild( n, cursor.cur, [ &stack ]( TSNode c )
        {
            if( ts_node_has_error( c ) || ts_node_is_missing( c ) )
            {
                stack.push_back( c );
            }
            return true;
        } );
    }
    // Fold in only the bad-UTF-8 positions NOT already covered by a top-most ERROR span above.
    const std::uint32_t uncoveredBadUtf8 = std::uint32_t( badUtf8Positions.size() ) - coveredBadUtf8;
    h.errNodes += uncoveredBadUtf8;
    h.errBytes += uncoveredBadUtf8;
    return h;
}

// True when raw bracket/brace nesting exceeds kMaxJsonNestDepth — degenerate or hostile DATA, never config
// (found live by bench/multiswe: tree-sitter-json's error recovery is superlinear on unclosed
// nesting; a 100 KB file of "[[[[…" from nlohmann/json's own parser-torture suite measured 43 s). One O(n)
// byte scan, quote-aware (a bracket inside a JSON string does not open a level), fully deterministic —
// never a wall-clock parse timeout, which would break the byte-identical-output contract.
bool jsonNestsTooDeep( std::string_view bytes ) noexcept
{
    std::uint32_t depth = 0;
    bool          inString = false, escaped = false;
    for( char c : bytes )
    {
        if( inString )
        {
            if( escaped )
            {
                escaped = false;
            }
            else if( c == '\\' )
            {
                escaped = true;
            }
            else if( c == '"' )
            {
                inString = false;
            }
            continue;
        }
        if( c == '"' )                       { inString = true; }
        else if( c == '[' || c == '{' )
        {
            if( ++depth > kMaxJsonNestDepth )
            {
                return true;
            }
        }
        else if( c == ']' || c == '}' )
        {
            if( depth > 0 )
            {
                --depth;
            }
        }
    }
    return false;
}

// True when block indentation implies a scanner indent stack anywhere near tree-sitter-yaml's
// serialize() cliff — see kMaxYamlNestDepth in ingest.h for the defect arithmetic. Like jsonNestsTooDeep,
// one deterministic O(n) byte scan BEFORE any parse — never a wall-clock timeout, which would break the
// byte-identical-output contract. It OVER-approximates the scanner's indent stack, and the direction is
// the whole design: an over-count skips a degenerate file with a disclosed stderr note; an under-count
// would hand the parser a file whose state serialization corrupts memory. Three over-approximations:
//   - a stack of open indent COLUMNS, popped when a line dedents to or past them; every content line
//     charges its own column (a wrapped plain-scalar continuation counts like a key line);
//   - each leading `- ` / `? ` / `: ` block marker after the indent opens one more level on its line
//     (`- - - x` builds three scanner levels on one unindented line);
//   - the verdict charges 2 stack slots per open column, because a block mapping and a block sequence
//     can open at the SAME column (`key:` over `- item` at indent 0 is two scanner pushes, one column).
// Lines inside block scalars and multi-line quoted values are indistinguishable without a parse and
// count like any other line — over-approximation again (a block scalar would need 30+ distinct
// increasing indents to trigger). Flow nesting (`{`/`[`) is deliberately NOT counted: the scanner's
// serialize stack grows only on BLOCK begins (verified against every push_ind site in the vendored
// scanner.c), so a deep one-line flow document is bounded by the generic parse path, not this one.
bool yamlNestsTooDeep( std::string_view bytes ) noexcept
{
    constexpr std::uint32_t kColCap = kMaxYamlNestDepth;   // more slots than can survive the 2x verdict below
    std::uint32_t openCols[ kColCap ];
    std::uint32_t openCount = 0;
    std::size_t   i = 0;
    const std::size_t byteCount = bytes.size();
    while( i < byteCount )
    {
        // leading indent (tabs are invalid YAML block indentation; charging them anyway only over-counts)
        std::uint32_t col = 0;
        while( i < byteCount && ( bytes[ i ] == ' ' || bytes[ i ] == '\t' ) ) { ++col; ++i; }
        // block markers: `- ` (sequence entry), `? ` (explicit key), `: ` (explicit value)
        std::uint32_t markerLevels = 0;
        while( i + 1 < byteCount && ( bytes[ i ] == '-' || bytes[ i ] == '?' || bytes[ i ] == ':' )
               && ( bytes[ i + 1 ] == ' ' || bytes[ i + 1 ] == '\t' ) )
        {
            ++markerLevels; i += 2; col += 2;
        }
        const bool blankOrComment = ( i >= byteCount || bytes[ i ] == '\n' || bytes[ i ] == '\r' || bytes[ i ] == '#' );
        if( !blankOrComment || markerLevels > 0 )
        {
            const std::uint32_t base = col - 2u * markerLevels;
            while( openCount > 0 && openCols[ openCount - 1 ] >= base ) { --openCount; }   // dedent pops
            for( std::uint32_t m = 0; m <= markerLevels; ++m )                             // this line's level + one per marker
            {
                if( openCount >= kColCap )
                {
                    return true;                        // proxy-stack overflow IS the too-deep verdict
                }
                openCols[ openCount ] = base + 2u * m;
                ++openCount;
            }
            if( 2u * openCount > kMaxYamlNestDepth )
            {
                return true;
            }
        }
        while( i < byteCount && bytes[ i ] != '\n' ) { ++i; }   // rest of line is content, not structure
        if( i < byteCount ) { ++i; }
    }
    return false;
}

// True when blockquote/list nesting implies an open-blocks stack anywhere near tree-sitter-markdown's
// serialize() cliff — see kMaxMdBlockDepth in ingest.h for the defect arithmetic. Like the json/yaml
// prescans: one deterministic O(n) byte scan BEFORE any parse, over-approximating in the safe
// direction (an over-count skips a degenerate file with a disclosed stderr note; an under-count would
// hand the parser a file whose state serialization corrupts memory). Per line, the estimate is:
//   - one slot per leading '>' blockquote marker (spaces/tabs may interleave: `> > >` is depth 3);
//   - one slot per list marker in the leading run (`-`/`*`/`+` or `N.`/`N)` followed by space —
//     CommonMark nests a NEW list per marker, so `- - - x` opens three blocks on one line);
//   - plus remaining leading indent width / 2 (a nested list level costs ~2 columns, so deep
//     indentation built across earlier lines shows up as this line's indent).
// The scanner's stack does accumulate ACROSS lines, but only by way of markers/indent that some line
// exhibits — the deepest line's estimate bounds the stack the scanner can hold there. Stateless per
// line, so a thematic break (`---`, 3 markers) or ASCII art never comes near 200.
bool mdNestsTooDeep( std::string_view bytes ) noexcept
{
    std::size_t       i         = 0;
    const std::size_t byteCount = bytes.size();
    while( i < byteCount )
    {
        std::uint32_t slots  = 0;
        std::uint32_t indent = 0;
        bool          leading = true;
        while( i < byteCount && bytes[ i ] != '\n' && leading )
        {
            const char c = bytes[ i ];
            if( strkern::isAsciiBlank( c ) )
            {
                ++indent; ++i;
            }
            else if( c == '>' )
            {
                ++slots; ++i;
            }
            else if( ( c == '-' || c == '*' || c == '+' ) && ( i + 1 >= byteCount || bytes[ i + 1 ] == ' ' || bytes[ i + 1 ] == '\t' || bytes[ i + 1 ] == '\n' ) )
            {
                ++slots; ++i;   // the marker only; its following space rides the indent branch (over-counts, safely)
            }
            else if( strkern::isAsciiDigit( c ) )
            {
                std::size_t d = i;
                while( d < byteCount && strkern::isAsciiDigit( bytes[ d ] ) ) { ++d; }
                if( d < byteCount && ( bytes[ d ] == '.' || bytes[ d ] == ')' ) && ( d + 1 >= byteCount || bytes[ d + 1 ] == ' ' || bytes[ d + 1 ] == '\t' || bytes[ d + 1 ] == '\n' ) )
                {
                    ++slots; i = d + 1;   // digits + the ./) delimiter; the space rides the indent branch
                }
                else
                {
                    leading = false;
                }
            }
            else
            {
                leading = false;
            }
        }
        if( slots + indent / 2u > kMaxMdBlockDepth )
        {
            return true;
        }
        while( i < byteCount && bytes[ i ] != '\n' ) { ++i; }
        if( i < byteCount ) { ++i; }
    }
    return false;
}

// ── the Kotlin string-template nesting prescan (kotlinStringsNestTooDeep) and its three lexical helpers ──────────────

// The byte length of the character literal that starts at bytes[ i ] == '\'', or 0 when none does. The grammar's shape
// is `'` (an escape, or ONE codepoint that is not a quote or a newline) `'`, and the parser's internal lexer takes it
// whole, so a quote inside one (`'"'`) is never offered to the external scanner as a string start.
inline std::size_t kotlinCharLiteralLength( std::string_view bytes, std::size_t i ) noexcept
{
    const auto byteAt = [ & ]( std::size_t k ) noexcept -> unsigned char { return k < bytes.size() ? static_cast<unsigned char>( bytes[ k ] ) : 0u; };
    const unsigned char first  = byteAt( i + 1 );
    std::size_t         length = 0;
    if( first == '\\' )
    {
        length = ( byteAt( i + 2 ) == 'u' ) ? 8u : 4u;   // '\uXXXX' or a one-character escape
    }
    else if( first != 0u && first != '\'' && first != '\n' && first != '\r' )
    {
        std::size_t codepointBytes = 1;
        if( ( first >> 5 ) == 0x6u )
        {
            codepointBytes = 2;
        }
        else if( ( first >> 4 ) == 0xEu )
        {
            codepointBytes = 3;
        }
        else if( ( first >> 3 ) == 0x1Eu )
        {
            codepointBytes = 4;
        }
        length = codepointBytes + 2u;
    }
    return ( length > 0 && byteAt( i + length - 1 ) == '\'' ) ? length : 0u;
}

// The index just past the `/* … */` comment whose `/*` starts at bytes[ i ], nesting exactly as the vendored scanner's
// scan_multiline_comment does — including its reading of an unterminated comment, which runs to end of input.
inline std::size_t kotlinBlockCommentEnd( std::string_view bytes, std::size_t i ) noexcept
{
    std::size_t k         = i + 2;
    std::size_t depth     = 1;
    bool        afterStar = false;
    while( k < bytes.size() )
    {
        const char c = bytes[ k ];
        ++k;
        if( c == '*' )
        {
            afterStar = true;
        }
        else if( c == '/' && afterStar )
        {
            afterStar = false;
            if( --depth == 0 )
            {
                return k;
            }
        }
        else
        {
            afterStar = false;
            if( c == '/' && k < bytes.size() && bytes[ k ] == '*' )
            {
                ++depth;
                ++k;
            }
        }
    }
    return k;
}

// In Kotlin CODE: the index just past a token that is consumed WHOLE before the external scanner can see a quote inside
// it — a `//` comment, a nested `/* */` comment, a character literal, a backtick identifier — or `i` itself when none
// starts at bytes[ i ].
inline std::size_t kotlinCodeTriviaEnd( std::string_view bytes, std::size_t i ) noexcept
{
    const std::size_t byteCount = bytes.size();
    const char        c         = bytes[ i ];
    const char        next      = ( i + 1 < byteCount ) ? bytes[ i + 1 ] : '\0';
    if( c == '/' && next == '/' )
    {
        const std::size_t newline = bytes.find( '\n', i );
        return ( newline == std::string_view::npos ) ? byteCount : newline;
    }
    if( c == '/' && next == '*' )
    {
        return kotlinBlockCommentEnd( bytes, i );
    }
    if( c == '\'' )
    {
        return i + kotlinCharLiteralLength( bytes, i );
    }
    if( c == '`' )
    {
        const std::size_t close = bytes.find_first_of( "`\r\n", i + 1 );
        const bool        named = close != std::string_view::npos && bytes[ close ] == '`' && close > i + 1;
        return named ? close + 1 : i;
    }
    return i;
}

enum class KotlinStringEvent : std::uint8_t { None, OpenInterpolation, CloseString };

// One step of the vendored scanner's scan_string_content at bytes[ i ], inside an open string of the given shape: the
// index after the bytes it consumes, and whether those bytes opened an interpolation or closed the string.
//   `$`  a run of at least the string's `$` prefix followed by `{` opens an interpolation; any other run is content.
//   `\`  skips the byte after it, and `\$` the byte after the `$` too: the scanner's loop falls through to its bottom
//        advance, so `\$${` is content, never an interpolation. Before a quote the string's shape decides. In a
//        single-quoted string `\$"` CLOSES it (upstream's own reading, mirrored because the stack follows it) and `\"` is
//        content. In a triple-quoted string `\` is no escape before a quote, bare or as `\$` (vendored patch 002), so the
//        quote is read again by the triple-quote close test.
//   `"`  closes a single-quoted string; a run of three or more closes a triple-quoted one, and shorter runs are content.
inline std::pair<std::size_t, KotlinStringEvent> kotlinStringStep( std::string_view bytes, std::size_t i, bool tripleQuoted,
                                                                   std::size_t dollars ) noexcept
{
    const std::size_t byteCount = bytes.size();
    const auto        byteAt    = [ & ]( std::size_t k ) noexcept -> char { return k < byteCount ? bytes[ k ] : '\0'; };
    const auto        runOf     = [ & ]( char c ) noexcept
    {
        std::size_t run = 0;
        while( i + run < byteCount && bytes[ i + run ] == c )
        {
            ++run;
        }
        return run;
    };
    switch( bytes[ i ] )
    {
        case '$':
        {
            const std::size_t run   = runOf( '$' );
            const bool        opens = run >= dollars && byteAt( i + run ) == '{';
            return { i + run + ( opens ? 1u : 0u ), opens ? KotlinStringEvent::OpenInterpolation : KotlinStringEvent::None };
        }
        case '\\':
        {
            const bool        escapesDollar = byteAt( i + 1 ) == '$';
            const std::size_t quoteAt       = i + ( escapesDollar ? 2u : 1u );
            if( tripleQuoted && byteAt( quoteAt ) == '"' )
            {
                return { quoteAt, KotlinStringEvent::None };   // the triple-quote close test reads this quote again
            }
            if( escapesDollar )
            {
                return { i + 3, byteAt( i + 2 ) == '"' ? KotlinStringEvent::CloseString : KotlinStringEvent::None };
            }
            return { i + 2, KotlinStringEvent::None };
        }
        case '"':
        {
            if( !tripleQuoted )
            {
                return { i + 1, KotlinStringEvent::CloseString };
            }
            const std::size_t run = runOf( '"' );
            return { i + run, run >= 3 ? KotlinStringEvent::CloseString : KotlinStringEvent::None };
        }
        default:
        {
            return { i + 1, KotlinStringEvent::None };
        }
    }
}

// True when string-template nesting would take tree-sitter-kotlin's scanner string stack past kMaxKotlinStringNestDepth —
// see that constant in ingest.h for the defect. Like the json/yaml/markdown prescans: one deterministic O(n) byte scan
// BEFORE any parse, never a wall-clock timeout. Unlike them it is not a shape ESTIMATE, because the stack it bounds
// changes in exactly two places — a string START pushes one entry and a string END pops one — so this scan MIRRORS the
// vendored scanner's state machine (scan_string_start / scan_string_content; kotlinStringStep above carries the string
// half). In code — top level, or inside an interpolation, which closes at the `}` balancing its `${` — a quote after an
// optional `$` run is a string START, and kotlinCodeTriviaEnd skips what the parser's internal lexer takes whole first.
// What a byte mirror cannot see is the parser's ERROR RECOVERY, which is why the ceiling sits 4x under the cliff rather
// than at it, and why the vendored patch that turns the scanner's own abort() into a refused push is a second,
// independent layer and not a formality.
bool kotlinStringsNestTooDeep( std::string_view bytes ) noexcept
{
    struct NestFrame
    {
        bool        isString     = false;
        bool        tripleQuoted = false;
        std::size_t dollars      = 1;   // a string: how long a `$` run must be to open an interpolation inside it
        std::size_t openBraces   = 0;   // an interpolation: `{` opened inside this `${ … }` and not yet closed
    };
    // String and interpolation frames strictly alternate above top-level code, so twice the ceiling bounds the stack —
    // and the string push that would pass the ceiling IS the verdict, so it is reached before the array could fill.
    std::array<NestFrame, 2u * kMaxKotlinStringNestDepth> frames {};
    std::size_t       frameCount  = 0;
    std::uint32_t     stringDepth = 0;
    const std::size_t byteCount   = bytes.size();
    std::size_t       i           = 0;
    while( i < byteCount )
    {
        NestFrame* const top = ( frameCount > 0 ) ? &frames[ frameCount - 1 ] : nullptr;
        if( top != nullptr && top->isString )
        {
            const auto [ next, event ] = kotlinStringStep( bytes, i, top->tripleQuoted, top->dollars );
            i = next;
            if( event == KotlinStringEvent::CloseString )
            {
                --frameCount;
                --stringDepth;
            }
            else if( event == KotlinStringEvent::OpenInterpolation && frameCount < frames.size() )
            {
                frames[ frameCount ] = NestFrame{};
                ++frameCount;
            }
            continue;
        }
        const std::size_t afterTrivia = kotlinCodeTriviaEnd( bytes, i );
        if( afterTrivia != i )
        {
            i = afterTrivia;
            continue;
        }
        std::size_t dollarRun = 0;
        while( i + dollarRun < byteCount && bytes[ i + dollarRun ] == '$' )
        {
            ++dollarRun;
        }
        if( i + dollarRun < byteCount && bytes[ i + dollarRun ] == '"' )
        {
            if( stringDepth >= kMaxKotlinStringNestDepth || frameCount >= frames.size() )
            {
                return true;
            }
            const std::size_t quote  = i + dollarRun;
            const bool        triple = quote + 2 < byteCount && bytes[ quote + 1 ] == '"' && bytes[ quote + 2 ] == '"';
            frames[ frameCount ] = NestFrame{ true, triple, std::clamp<std::size_t>( dollarRun, 1u, 255u ), 0u };   // the scanner caps its prefix at 255
            ++frameCount;
            ++stringDepth;
            i = quote + ( triple ? 3u : 1u );
            continue;
        }
        if( top != nullptr && bytes[ i ] == '{' )
        {
            ++top->openBraces;
        }
        else if( top != nullptr && bytes[ i ] == '}' )
        {
            if( top->openBraces == 0 )
            {
                --frameCount;   // the brace that balances `${` closes the interpolation: back inside its string
            }
            else
            {
                --top->openBraces;
            }
        }
        i += ( dollarRun > 0 ) ? dollarRun : 1u;
    }
    return false;
}

// A .h defaults to C++, but an Objective-C header (@interface/@protocol) must use the objc grammar or its
// class/protocol structure is lost to the C++ parser. Cheap content peek (first 8 KB) for the distinctive
// '@' declarations. @ is not valid C++ outside a string/comment — and "outside a string/comment" is load-
// bearing, not negligible (kParserVer 74): a C++ header ABOUT Objective-C handling says "@interface" in a
// doc comment (src/ingest_model.h's collapseObjCDeclDefs contract did), and the raw substring search this
// replaces rerouted the whole header to the objc grammar, which cannot parse namespaces/lambdas/noexcept —
// every C++ symbol in the file was shredded at EXTRACTION with no --skipped row and no floor. So the scan
// masks // and /* */ comments plus string/char literals (raw strings included) and only counts an '@' that
// sits in live code. Truncation honesty: a comment/string/raw-delimiter left OPEN at the 8 KB window edge
// masks the rest of the window — a real @interface past an 8 KB leading comment is missed, exactly as it
// was under the substring search's window.
// The two literal-skip helpers, shared shape: given the opening byte's index, return the index of the
// LAST byte the literal consumed (the caller's ++i steps past it), or npos when the window ends inside
// the literal (the caller stops scanning — the truncation-honesty case above).
//
// Ordinary "…" / '…' with backslash escapes: namesplit::skipQuoted (shared with quality.h's documentation line rule).

// R"delim( … )delim" — no escapes, so skip to its exact closing sequence, allocation-free (rIndex names
// the R; the prefix letters u8/u/U/L before it are plain identifier chars to this scan and need no
// special casing — the R adjacent to the quote is the discriminant).
std::size_t sniffSkipRawString( std::string_view head, std::size_t rIndex ) noexcept
{
    const std::size_t open = head.find( '(', rIndex + 2 );
    if( open == std::string_view::npos ) { return std::string_view::npos; }
    const std::string_view delim = head.substr( rIndex + 2, open - ( rIndex + 2 ) );
    for( std::size_t close = open + 1; ; ++close )
    {
        close = head.find( ')', close );
        if( close == std::string_view::npos ) { return std::string_view::npos; }
        if( head.compare( close + 1, delim.size(), delim ) == 0
            && close + 1 + delim.size() < head.size() && head[ close + 1 + delim.size() ] == '"' )
        {
            return close + 1 + delim.size();                         // the closing '"'
        }
    }
}

// One masked-region dispatch: does a comment or literal START at index i? Returns the region's last
// byte (the caller's ++i steps past it), npos when the region is open at the window edge, or i itself
// when no region starts here (i.e. head[ i ] is live code). Comment notes: line comments end at EOL (a
// trailing backslash-continuation only matters to a real compiler; the next line re-enters the scan
// harmlessly). The char-literal guard: a ' whose LEFT neighbor is an identifier/digit char is a C++14
// digit separator (1'000'000) or a literal-suffix boundary, not a literal opener — treating it as one
// would swallow real code up to the next stray quote.
std::size_t sniffSkipMaskedRegion( std::string_view head, std::size_t i ) noexcept
{
    const std::size_t npos = std::string_view::npos;
    const char        c    = head[ i ];
    const char        next = ( i + 1 < head.size() ) ? head[ i + 1 ] : '\0';

    if( c == '/' && next == '/' ) { return head.find( '\n', i + 2 ); }
    if( c == '/' && next == '*' ) { const std::size_t close = head.find( "*/", i + 2 ); return ( close == npos ) ? npos : close + 1; }
    if( c == 'R' && next == '"' ) { return sniffSkipRawString( head, i ); }
    if( c == '"' )                { return namesplit::skipQuoted( head, i, '"' ); }
    const bool identBefore = i > 0 && namesplit::isIdentChar( head[ i - 1 ] );
    if( c == '\'' && !identBefore ) { return namesplit::skipQuoted( head, i, '\'' ); }
    return i;
}

// THE live-code scan both content sniffs share (looksObjC, looksCuda): walk `text` skipping comments and string/char/raw-string
// literals (sniffSkipMaskedRegion) and answer whether `isMarkerAt( text, i )` holds at some LIVE byte i. A region still open
// at the end of `text` ends the scan: nothing live follows it.
template <typename MarkerAt>
bool anyLiveMarker( std::string_view text, MarkerAt isMarkerAt )
{
    for( std::size_t i = 0; i < text.size(); ++i )
    {
        const std::size_t last = sniffSkipMaskedRegion( text, i );
        if( last != i )
        {
            if( last == std::string_view::npos ) { return false; }   // region open at the window edge
            i = last;
            continue;
        }
        if( isMarkerAt( text, i ) )
        {
            return true;
        }
    }
    return false;
}

bool looksObjC( std::string_view bytes ) noexcept
{
    const std::string_view head = bytes.substr( 0, bytes.size() < 8192 ? bytes.size() : 8192 );
    // live code: the three distinctive ObjC declaration keywords, same tokens as the substring era.
    return anyLiveMarker( head, []( std::string_view text, std::size_t i )
                          {
                              return text[ i ] == '@'
                                     && (    text.compare( i + 1, 9,  "interface" )      == 0
                                          || text.compare( i + 1, 8,  "protocol" )       == 0
                                          || text.compare( i + 1, 14, "implementation" ) == 0 );
                          } );
}

// G2 (GPU first class, 2026-12-04): CUDA that lives in a C++-SPELLED header. `.cu`/`.cuh` get tree_sitter_cuda by
// extension (kLangTable), but a CUDA library keeps most kernels and launchers in `.h`/`.hpp` — cutlass has 1,213 of them —
// and under tree_sitter_cpp a `kernel<<<grid, block>>>( args )` launch produces NO call reference: measured at 89c597dd4,
// 72 of cutlass's 139 `__global__` kernels had zero callers and 44 of those were textually launched in a header. So such a
// header is routed to the CUDA grammar by content, the same reroute shape looksObjC gives an Objective-C `.h`.
//
// A marker counts only in LIVE code (the looksObjC masking: comments, string/char and raw-string literals are skipped), and
// only as a whole token: `__global__`/`__device__`/`__shared__` with no identifier char on either side (OpenCL's `__global`
// and an include guard `FOO__device__H` never match), or a launch's `<<<` that is exactly three '<' (a merge-conflict
// marker is seven) and does not follow the keyword `operator` (`operator<<<T>` names a specialization of operator<<).
// Cost: a header with no marker anywhere in its bytes is rejected by substring searches over the buffer the caller already
// holds (no second read); only a header with a raw marker pays the masked scan, which stops at the first live marker. The
// whole buffer is scanned, not an 8 KB window: a launch sits wherever its host function does (mixed_dtype_utils.hpp's is at
// line 175). Deterministic: a pure function of the bytes.
// Is a launch `<<<` at index i (already known to be live code)? The launched name may sit flush against it (`k<<<`).
bool cudaLaunchAt( std::string_view head, std::size_t i ) noexcept
{
    if( head.compare( i, 3, "<<<" ) != 0 || ( i > 0 && head[ i - 1 ] == '<' ) || ( i + 3 < head.size() && head[ i + 3 ] == '<' ) )
    {
        return false;   // not three '<', or four or more in a row (a conflict marker, a shift chain): not a launch
    }
    std::size_t k = i;
    while( k > 0 && ( head[ k - 1 ] == ' ' || head[ k - 1 ] == '\t' ) )
    {
        --k;
    }
    const bool afterOperator = k >= 8 && head.compare( k - 8, 8, "operator" ) == 0 && ( k == 8 || !namesplit::isIdentChar( head[ k - 9 ] ) );
    return !afterOperator;
}

// Is a CUDA keyword token (`__global__`/`__device__`/`__shared__`) at index i (already known to be live code)?
bool cudaKeywordAt( std::string_view head, std::size_t i ) noexcept
{
    if( i > 0 && namesplit::isIdentChar( head[ i - 1 ] ) )
    {
        return false;   // mid-identifier
    }
    std::size_t end = i;
    while( end < head.size() && namesplit::isIdentChar( head[ end ] ) )
    {
        ++end;
    }
    const std::string_view word = head.substr( i, end - i );   // the WHOLE token, so `__device__guard` is not a marker
    return word == "__global__" || word == "__device__" || word == "__shared__";
}

// The raw pre-filter: does any marker spelling occur ANYWHERE in the bytes (comments included)? False ⇒ not CUDA, decided
// without the masked scan — the path every header of a non-CUDA tree takes.
bool hasRawCudaMarker( std::string_view bytes ) noexcept
{
    if( bytes.find( "<<<" ) != std::string_view::npos )
    {
        return true;
    }
    for( std::size_t at = bytes.find( "__" ); at != std::string_view::npos; at = bytes.find( "__", at + 1 ) )
    {
        const std::string_view rest = bytes.substr( at + 2 );
        if( rest.starts_with( "global__" ) || rest.starts_with( "device__" ) || rest.starts_with( "shared__" ) )
        {
            return true;
        }
    }
    return false;
}

bool looksCuda( std::string_view bytes ) noexcept
{
    if( !hasRawCudaMarker( bytes ) )
    {
        return false;
    }
    return anyLiveMarker( bytes, []( std::string_view text, std::size_t i )
                          { return ( text[ i ] == '<' && cudaLaunchAt( text, i ) ) || ( text[ i ] == '_' && cudaKeywordAt( text, i ) ); } );
}

// The C++-spelled header extensions the CUDA sniff may reroute (kLangTable's tree_sitter_cpp header rows).
inline bool isCudaSniffHeaderExt( std::string_view ext ) noexcept
{
    return ext == ".h" || ext == ".hpp" || ext == ".hh" || ext == ".hxx";
}

// THE content reroute, one definition for every site that picks a file's grammar (parse pool, prewarm, AST query walk, span
// tier, blob parse, tangle detail): an Objective-C `.h` -> the ObjC row; a CUDA C++-spelled header -> the `.cuh` row
// (tree_sitter_cuda under the same Lang::Cpp and querySub "cpp", so symbols, scopes and langCompatible are unchanged — only
// the grammar differs). Anything else keeps its extension's row.
const LangEntry* rerouteByContent( const LangEntry* le, std::string_view bytes ) noexcept
{
    if( le == nullptr )
    {
        return le;
    }
    if( le->ext == ".h" && looksObjC( bytes ) )
    {
        const LangEntry* objcLe = lookupLang( ".m" );
        return objcLe != nullptr ? objcLe : le;
    }
    if( isCudaSniffHeaderExt( le->ext ) && looksCuda( bytes ) )
    {
        const LangEntry* cudaLe = lookupLang( ".cuh" );
        return cudaLe != nullptr ? cudaLe : le;
    }
    return le;
}

// Every row rerouteByContent can answer for a file crawled as `le`, BEFORE its bytes are sniffed: the row itself, ObjC's for
// a `.h`, CUDA's for any C++-spelled header (absent slots are nullptr). A site that must compile queries ahead of the worker's
// sniff (late misses, the no-cache prewarm) compiles all of them.
inline std::array<const LangEntry*, 3> rerouteCandidates( const LangEntry* le ) noexcept
{
    if( le == nullptr )
    {
        return { nullptr, nullptr, nullptr };
    }
    return { le, le->ext == ".h" ? lookupLang( ".m" ) : nullptr, isCudaSniffHeaderExt( le->ext ) ? lookupLang( ".cuh" ) : nullptr };
}

// ---- deterministic crawl: collect candidate source paths, then SORT ----
// excludeLabel (multi-root A12): non-empty ⇒ --exclude substrings match `<label>/<root-relative>` instead
// of the crawled spelling (one excludes namespace across roots). Empty ⇒ byte-identical to today.
// §P0.5d: the crawl also reports WHICH otherwise-indexable files it dropped for exceeding A SIZE CEILING,
// so the map header can say `skipped_oversize=` (the count) and --skipped can name the rows, instead of
// presenting a truncated corpus as the whole tree.
// §B13.1: "a size ceiling" is TWO ceilings — maxFileBytes (--max-file-size) and the fixed kMaxJsonConfigBytes
// the .json lane applies on top of it — and the list covers both, because a file the reader cannot see is
// equally invisible whichever ceiling dropped it. They are mutually exclusive per file (see the drop sites);
// each row records the ceiling that dropped it as limitBytes.
// §L1: record ONE non-size drop. The count is exact and always incremented; the ROW is collected only
// while the class is under its ceiling, and `file_size()` is only paid for a row that will actually be
// printed — the tally itself must not cost a stat per asset file on a monorepo crawl. Extracted rather
// than written twice inside the crawl loop: two copies added a nesting level and 27 points of complexity
// to collectSources, which is what ripwire's own --quality-delta said about the first draft of this lane.

void recordCrawlDrop( std::vector<SkippedFile>& rows, std::uint64_t& exactCount,
                      const std::string& path, std::string_view ext, const fs::directory_entry& entry )
{
    ++exactCount;
    if( rows.size() >= kMaxSkipRowsPerClass )
    {
        return;
    }
    std::error_code     ec;
    const std::uintmax_t sz = entry.file_size( ec );
    rows.push_back( { path, ec ? 0ull : std::uint64_t( sz ), std::string( ext ) } );
}

// Audit 1227 fix round 2: an unsupported-ext file the zero-caller scan reads (lintrules.h unindexedCodeCandidateExt) also rows in
// CrawlSkips::unindexedCode, under its own ceiling, whatever the 500-row unsupported class kept (rev-h1b fxtox: a root tox.ini walked
// after 600 .txt files set unindexed_candidates_capped on every answer in the tree). The count is the extension histogram's.
template< typename PathFn >
void recordUnindexedCode( std::vector<SkippedFile>& rows, PathFn&& fullPath, std::string_view ext, const fs::directory_entry& entry )
{
    if( rows.size() >= kMaxUnindexedCodeRows || !unindexedCodeCandidateExt( ext ) )
    {
        return;
    }
    std::error_code      ec;
    const std::uintmax_t sz = entry.file_size( ec );
    rows.push_back( { fullPath(), ec ? 0ull : std::uint64_t( sz ), std::string( ext ) } );
}

// θ11 (CrawlSkips::extensionless): an extensionless text candidate. The rows keep the kMaxSkipRowsPerClass shallowest paths (depth,
// then path) whatever order the walk meets them in: a max-heap on that order, its top replaced by a shallower path once full.
inline bool extensionlessRowBefore( const SkippedFile& a, const SkippedFile& b ) noexcept
{
    const auto depth = []( const std::string& p ) { return std::count( p.begin(), p.end(), '/' ); };
    const auto da = depth( a.path ), db = depth( b.path );
    return da != db ? da < db : a.path < b.path;
}
void recordExtensionless( CrawlSkips& skips, std::string path, const fs::directory_entry& entry )
{
    ++skips.extensionlessFiles;
    std::vector<SkippedFile>& rows = skips.extensionless;
    SkippedFile row{ std::move( path ), 0ull, std::string() };
    if( rows.size() >= kMaxSkipRowsPerClass )
    {
        if( !extensionlessRowBefore( row, rows.front() ) )
        {
            return;
        }
        std::pop_heap( rows.begin(), rows.end(), extensionlessRowBefore );
        rows.pop_back();
    }
    std::error_code      ec;
    const std::uintmax_t sz = entry.file_size( ec );
    row.sizeBytes           = ec ? 0ull : std::uint64_t( sz );
    rows.push_back( std::move( row ) );
    std::push_heap( rows.begin(), rows.end(), extensionlessRowBefore );
}

// §SEC1 — a file the crawl REFUSED because its link left the root. Its own recorder rather than
// recordCrawlDrop, and the difference is the point: recordCrawlDrop pays `entry.file_size()`, which FOLLOWS
// the link and would therefore measure the very out-of-root file the refusal exists to leave unread. bytes=0
// here is the NOT-MEASURED sentinel, not a claim of an empty file (see CrawlSkips::escaped in model.h).
// The count is EXACT and always incremented; only the row is capped, exactly like every sibling class.
void recordRootEscape( CrawlSkips& skips, const std::string& path, std::string_view ext )
{
    DISCLOSE( skips, CrawlSkips::DisclosureWhy::SymlinkEscapesRoot, "ingest: a symlink's target leaves the crawl root — file refused (see --skipped why=escaped-root)" );
    if( skips.escaped.size() < kMaxSkipRowsPerClass )
    {
        skips.escaped.push_back( { path, 0ull, std::string( ext ) } );
    }
}

// §L1: the crawl's two NON-SIZE drop tests, together, because they are one decision with one ordering
// contract — is this file a crawl candidate at all, and if not, is its absence something the reader needs
// told about? Returns true when the caller must skip the file (the drop, if reportable, is already
// recorded).
//
// ORDER IS THE CONTRACT. The EXTENSION is classified first and the --exclude match second, so `excluded`
// only ever describes a file that would OTHERWISE have been indexed (an --exclude'd .png is not a
// disclosure, it is a picture the user asked not to see) and `unsupported-ext` only ever describes a file
// the user did NOT ask to hide (an --exclude'd .ml is requested absence, not a language this build cannot
// read). Swap the two and both classes start lying.
//
// THE THIRD TEST, FOR ONE CLASS ONLY (§N6-C, closed 2026-09-09). The unsupported-ext population is not
// merely reported — grep's aux scan (search.h grepCollectAux) READS it and SERVES its hits — so it must
// hold only files the REPOSITORY did not ask to hide either, on exactly the rule it already applies to
// --exclude. Before this test existed the crawl asked the ignore set only about files that survived
// here, so a file that was both gitignored and of an unindexed extension was rowed as unsupported-ext:
// measured, --regex='^#include' served four hits from a `.cpp.bak` beside its source that the
// repository's own .gitignore names (rg does not open it), while unindexed_files_scanned= and
// unsupported_ext= both counted it, so nothing disclosed that an ignored file had been read.
// test/grepignorecheck.sh pins the fix. `ignored` is a LAZY predicate for the same reason fullPath is:
// the lookup stringifies the path, so it is paid only once the two cheaper tests have already admitted
// the file to this class — never for a binary asset or an --exclude'd file, and never for an indexable
// file, which takes the crawl's own ignore test after this returns false. A file dropped here is in NO
// class — neither this one nor ignored=, exactly as an --exclude'd unsupported-ext file is in neither
// this one nor excluded=: ignored= describes only what would OTHERWISE HAVE BEEN INDEXED (the number the
// map header's accounting invariant carries), and a language this build cannot read that the repository
// hid is not a disclosure the reader is owed. --no-ignore makes the predicate false, so the escape hatch
// restores the row and both counts with it.
//
// `fullPath` is the caller's LAZY path materializer, taken as a template parameter rather than a
// std::string: a monorepo crawl walks far more non-source files than source ones, and stringifying every
// one of them to record the handful that are reportable would be a real per-file cost for nothing.
//
// `declaredDoc`: a `.txt` that a Sphinx project declares (SphinxTxtRoots), which this class would otherwise row as unsupported.
template< typename PathFn, typename IgnoredFn >
bool recordPreSizeDrop( CrawlSkips& skips, HashMap<std::string, std::uint64_t>& extTally,
                        const std::string& ext, bool excluded, bool declaredDoc, const fs::directory_entry& entry, PathFn&& fullPath, IgnoredFn&& ignored )
{
    if( lookupLang( ext ) == nullptr && !docparse::isDocExtension( ext ) && !declaredDoc )
    {
        if( !excluded && !isNonTextExtension( ext ) && !ignored() )
        {
            ++extTally[ ext ];
            recordCrawlDrop( skips.unsupported, skips.unsupportedFiles, fullPath(), ext, entry );
            recordUnindexedCode( skips.unindexedCode, fullPath, ext, entry );
        }
        else if( ext.empty() && !excluded && !ignored() )
        {
            recordExtensionless( skips, fullPath(), entry );   // θ11: no class rows it, so no count above moves
        }
        return true;
    }
    if( excluded )
    {
        recordCrawlDrop( skips.excluded, skips.excludedFiles, fullPath(), ext, entry );
        return true;
    }
    return false;
}

// ── §N6-C: THE IGNORE PROBE — what a repository already told us it does not want indexed ─────────────
//
// ripwire is named for ripgrep, whose defining default is that ignored files are not searched. Everything
// below exists to make the crawl's default agree with that.
//
// WHY GIT, AND NOT A .gitignore MATCHER OF OUR OWN. Measured, then decided. A native matcher has to be
// bug-compatible with git across nested .gitignore precedence, negation (`!keep.c`), `**`, the trailing-
// slash directory form, `core.excludesFile`, `.git/info/exclude`, and macOS case folding — and the moment
// it diverges it deletes source from a corpus while claiming the repository asked for that. Shelling to
// git costs ONE fork per root and is exact by construction: measured 0.02 s (ugrep, rocksdb), 0.15 s
// (duckdb), 0.02 s on this repository's own root with `--directory` (bench/PROFILE.md carries the row).
// This is not a new dependency — gitmine.h, crossref.h, prcontext.h, quality.h and binstale.h all already
// popen git, and the zero-runtime-dependency guardrail (G3) is about what the BINARY links, not about an
// optional tool whose absence degrades. Its absence degrades here exactly as it does there: no git work
// tree, or no git binary, and the crawl is today's full walk with IgnoreMode::Unavailable saying so.
//
// `--directory` is load-bearing for the cost, not a convenience: it collapses a wholly-ignored directory
// to one entry, so a 150K-file node_modules/ costs one line of output and one prune, never an enumeration.
// The price is that a pruned subtree's file count is UNKNOWN — which is precisely what ignoredDirs= says,
// on the same contract excludedDirs=/prunedDirs= already carry.
// `-z` (NUL-separated) rather than the default: git QUOTES paths containing unusual bytes, and a quoted
// path silently fails to match the walk's own spelling, i.e. under-prunes with no diagnostic.
struct GitIgnoreSet
{
    bool                     available = false;   // git answered; dirs/files are authoritative for this root
    bool                     rootIgnored = false; // git answered "./" — the ROOT is itself ignored (see IgnoreMode)
    std::vector<std::string> dirs;                // root-relative, NO trailing '/', sorted
    std::vector<std::string> files;               // root-relative, sorted
    // The DISCLOSE sink for a probe git could not answer whole: `available` stays false, which --skipped prints as
    // ignore_mode="unavailable" (and the crawl walks everything, never a partial ignore set).
    enum class DisclosureWhy : std::uint8_t
    {
        GitNotRunnable,
        ProbeOverCeiling,
        ProbeFailed,   // git ran but exited non-zero (not a work tree, no git binary reachable via the shell, …)
    };
    void disclose( DisclosureWhy ) noexcept
    {
        available = false;
    }
};

// A probe answer larger than this is refused whole rather than applied in part: a PARTIAL ignore set
// under-prunes silently, which is the one failure mode this lane exists to remove. With `--directory` the
// realistic ceiling is kilobytes (26 entries on this repository), so this is a hostile-input guard, not a
// working limit.
constexpr std::size_t kMaxIgnoreProbeBytes = 64ull * 1024ull * 1024ull;

// Ask git which paths under `rootDir` its own ignore rules cover. Never throws; every failure mode returns
// `available=false`, which the caller reads as "walk everything, and say that is what happened".
// A root with no `.git` anywhere above it is not a git root: say so without spawning git at all. The
// nongitqmetricscheck contract — non-git retrieval never invokes git merely to degrade — covers this probe
// exactly as it covers churn. Worktrees and submodules keep `.git` as a FILE, so the test is existence, not
// directory-ness; the walk stops at the filesystem root.
bool underGitRoot( const char* rootDir )
{
    std::string dir = rootDir == nullptr ? std::string( "." ) : std::string( rootDir );
    char        resolved[ PATH_MAX ];
    if( os::realpath( dir.c_str(), resolved ) != nullptr )
    {
        dir = resolved;
    }
    for( ;; )
    {
        os::stat_t st;
        if( os::stat( ( dir + "/.git" ).c_str(), &st ) == 0 )
        {
            return true;
        }
        const std::size_t slash = dir.find_last_of( '/' );
        if( slash == std::string::npos || slash == 0 )
        {
            return false;
        }
        dir.resize( slash );
    }
}

// The probe's PROCESS half, split from its parse so it can run off the main thread (IgnoreProbeSpeculation below): one
// `git ls-files --others --ignored` popen, read whole, classified exactly as collectGitIgnored always classified it —
// a non-zero exit outranks an overflow (the overflow break still reaches pclose, and its status is read first). No
// DISCLOSE and no parse here: the parse below runs on the thread that applies the answer, so the disclosure ledger
// sees exactly the degrades of the answer the crawl used.
struct GitIgnoreProbeRaw
{
    enum class State : std::uint8_t
    {
        NotGit,        // no `.git` above the root: no git child was started (nongitqmetricscheck)
        NotRunnable,   // popen failed
        Failed,        // git exited non-zero
        OverCeiling,   // more than kMaxIgnoreProbeBytes
        Answered,      // `bytes` is git's whole -z answer
    };
    State       state = State::NotGit;
    std::string bytes;
    bool operator==( const GitIgnoreProbeRaw& ) const = default;
};

// One `git -C <root> -c core.quotepath=false ls-files <args>` listing, read whole under kMaxIgnoreProbeBytes and
// classified — the process half both crawl probes share (the ignore probe below, and TrackedBuildDirs' tracked probe).
// The caller has already established that the root is under a `.git` (underGitRoot), so `NotGit` never comes from here.
GitIgnoreProbeRaw runGitLsFiles( const char* rootDir, std::string_view lsFilesArgs )
{
    GitIgnoreProbeRaw raw;
    const std::string cmd = gitCmd( " -C " ) + shSingleQuote( rootDir == nullptr ? std::string( "." ) : std::string( rootDir ) )
                          + " -c core.quotepath=false ls-files " + std::string( lsFilesArgs ) + " 2>/dev/null";
    std::FILE* pipe = os::popen( cmd.c_str(), "r" );
    if( pipe == nullptr )
    {
        raw.state = GitIgnoreProbeRaw::State::NotRunnable;
        return raw;
    }
    char chunk[ 8192 ];
    bool overflowed = false;
    for( std::size_t n = std::fread( chunk, 1, sizeof( chunk ), pipe ); n > 0; n = std::fread( chunk, 1, sizeof( chunk ), pipe ) )
    {
        if( raw.bytes.size() + n > kMaxIgnoreProbeBytes )
        {
            overflowed = true;
            break;
        }
        raw.bytes.append( chunk, n );
    }
    const int rc = os::pclose( pipe );
    raw.state    = rc != 0 ? GitIgnoreProbeRaw::State::Failed : overflowed ? GitIgnoreProbeRaw::State::OverCeiling : GitIgnoreProbeRaw::State::Answered;
    if( raw.state != GitIgnoreProbeRaw::State::Answered )
    {
        raw.bytes.clear();   // only an answer carries bytes, so two probes that failed the same way compare equal
    }
    ENSURES( raw.state == GitIgnoreProbeRaw::State::Answered || raw.bytes.empty(), "a probe that did not answer carries no bytes" );
    return raw;
}

GitIgnoreProbeRaw runGitIgnoreProbe( const char* rootDir )
{
    PROFILE_SCOPE_DESCRIBE( "ingest: git ignore probe (the git process; off the main thread when speculated)" );
    if( !underGitRoot( rootDir ) )
    {
        return {};
    }
    return runGitLsFiles( rootDir, "--others --ignored --exclude-standard --directory -z" );
}

// The probe's PARSE half: every degrade disclosed exactly where collectGitIgnored disclosed it, then the -z entries.
GitIgnoreSet parseGitIgnoreProbe( const GitIgnoreProbeRaw& raw )
{
    GitIgnoreSet out;
    switch( raw.state )
    {
        case GitIgnoreProbeRaw::State::NotGit:
        {
            return out;
        }
        case GitIgnoreProbeRaw::State::NotRunnable:
        {
            DISCLOSE( out, GitIgnoreSet::DisclosureWhy::GitNotRunnable, "ingest: cannot run git for the ignore probe — full walk" );
            return out;
        }
        case GitIgnoreProbeRaw::State::Failed:
        {
            // Not a git work tree, or no git binary — the DESIGNED degrade: the fallback (a full walk, no
            // ignore-set pruning) is safe either way. `available` is already false here (its default), so this
            // changes no output — it disclose()s the fact for the self-check ledger instead of leaving the
            // degrade to a bare `return`, matching the GitNotRunnable/ProbeOverCeiling sites just above/below.
            DISCLOSE( out, GitIgnoreSet::DisclosureWhy::ProbeFailed, "ingest: the git ignore probe exited non-zero — full walk" );
            return out;
        }
        case GitIgnoreProbeRaw::State::OverCeiling:
        {
            DISCLOSE( out, GitIgnoreSet::DisclosureWhy::ProbeOverCeiling, "ingest: git ignore probe exceeded its byte ceiling — full walk" );
            return out;
        }
        case GitIgnoreProbeRaw::State::Answered:
        {
            break;
        }
    }

    const std::string& buf = raw.bytes;
    for( std::size_t i = 0; i < buf.size(); )
    {
        const std::size_t nul     = buf.find( '\0', i );
        const std::size_t rawEnd  = nul == std::string::npos ? buf.size() : nul;   // one past the entry's last byte
        // A trailing-slash entry is a DIRECTORY in git's output; anything else is one file. Read off the RAW
        // bytes before the trims below remove the slash — and off rawEnd > i, so an empty entry (two NULs in
        // a row, which -z should never produce and this must not index out of) is simply not a directory.
        const bool        isDir   = rawEnd > i && buf[ rawEnd - 1 ] == '/';
        std::string_view  ent( buf.data() + i, rawEnd - i );
        i = rawEnd + 1;
        while( !ent.empty() && ent.back() == '/' )
        {
            ent.remove_suffix( 1 );
        }
        while( ent.size() >= 2 && ent[ 0 ] == '.' && ent[ 1 ] == '/' )
        {
            ent.remove_prefix( 2 );
        }
        if( ent.empty() )
        {
            continue;   // an empty record: not an answer about any path, so it is skipped, not interpreted
        }
        if( ent == "." )
        {
            // git named the root itself ("./"): this root lives inside an ignored subtree. Honouring that
            // empties the map, so the whole answer is discarded and the mode records why (RootIgnored).
            out.rootIgnored = true;
            return out;
        }
        if( isDir ) { out.dirs.emplace_back( ent ); }
        else        { out.files.emplace_back( ent ); }
    }
    std::sort( out.dirs.begin(),  out.dirs.end() );
    std::sort( out.files.begin(), out.files.end() );
    out.available = true;
    return out;
}

GitIgnoreSet collectGitIgnored( const char* rootDir )
{
    return parseGitIgnoreProbe( runGitIgnoreProbe( rootDir ) );
}

// ── the ignore probe, SPECULATED (cli-perf-068) ───────────────────────────────────────────────────────
//
// The probe is one git process on every call — ~60 ms of a ~400 ms warm call on this repository, measured, and most of
// it git walking the same tree the crawl is about to walk. Its answer rarely changes between two calls, but WHAT can
// change it is wide: any .gitignore in the tree, .git/info/exclude, the index, core.excludesFile and the config that
// names it, and the untracked files themselves (a new `x.log` under an existing `*.log` rule changes the answer while
// no ignore FILE changed). A cache keyed on the files that hold rules would miss that last one; this does not key on
// anything. It SPECULATES: the crawl walks with the answer the previous call got for this root (a sidecar under the
// cache dir) while git computes this call's answer on a worker, and ingest() compares the two — byte for byte, the
// raw -z stream — before anything downstream of the crawl has run (crawlStands). Equal: the crawl that ran IS the
// crawl the fresh answer gives, so nothing is redone. Different: the crawl and the cache load are run again on the
// fresh answer, and the sidecar is replaced. Every answer is therefore git's own answer for THIS call, exactly as
// before; what is saved is the wait — git runs beside the walk and the cache load instead of before them.
//
// Spawn conditions are the ones the probe always had: it starts at the same point of collectSources (a directory root
// whose walk opened), only under a `.git` (no child at all otherwise), and not under --no-ignore. With the cache off
// (--no-cache) there is no sidecar, so the probe runs on the calling thread, as before. One per ingest() call.
class IgnoreProbeSpeculation
{
public:
    explicit IgnoreProbeSpeculation( bool sidecarEnabled ) noexcept : sidecarEnabled_( sidecarEnabled ) {}

    // collectSources' one consult, at the point the probe always ran. On the redo pass (after a lost speculation) it
    // hands back the fresh answer the join already holds.
    GitIgnoreSet setFor( const char* rootDir, const std::string& rootReal )
    {
        if( fresh_ )
        {
            return parseGitIgnoreProbe( *fresh_ );
        }
        if( !sidecarEnabled_ || !underGitRoot( rootDir ) )
        {
            fresh_ = runGitIgnoreProbe( rootDir );   // no sidecar to speculate from, or no git child to overlap: as before
            return parseGitIgnoreProbe( *fresh_ );
        }
        // Named by the house root key (quality::cacheRootKeyHex, realpath-normalized), so the eviction sweep pins this
        // file with every other family of the root (test/evictioncheck.sh (k)/(l)); the header still names the root.
        sidecarPath_ = quality::resolveCacheBlobPath( quality::cacheDirLadder(), "ripwire-ignoreprobe-" + quality::cacheRootKeyHex( rootDir ) + ".bin" );
        sidecarHeader_ = std::string( kSidecarMagic ) + rootReal + '\0';
        pending_     = std::async( std::launch::async, [ root = std::string( rootDir ) ] { return runGitIgnoreProbe( root.c_str() ); } );
        speculation_ = loadSidecar();
        if( !speculation_ )
        {
            return parseGitIgnoreProbe( join() );   // nothing to speculate from (first call on this root): wait, as before
        }
        return parseGitIgnoreProbe( *speculation_ );
    }

    // ingest()'s check, before the parse pool: true when the crawl that ran used this call's own git answer — the fresh
    // answer itself, or a speculation byte-identical to it. False means the caller redoes the crawl (setFor now returns
    // the fresh answer). Publishes the fresh answer for the next call whenever it differs from what was speculated.
    bool crawlStands()
    {
        PROFILE_SCOPE_DESCRIBE( "ingest: ignore probe join (wait for git, compare with the speculation)" );
        if( pending_.valid() )
        {
            (void)join();
        }
        if( !speculation_ )
        {
            return true;   // the crawl waited for the fresh answer, or no probe ran at all
        }
        const bool stands = *speculation_ == *fresh_;
        speculation_.reset();   // decided: a redo pass reads fresh_, and a second call to this is a no-op
        return stands;
    }

private:
    static constexpr std::string_view kSidecarMagic = "ripwire-ignore-speculation/1\n";

    // The previous call's answer for this root, or nothing. The header names the root in full, so two roots whose names
    // hash alike never read each other's answer; anything unreadable or misshapen is simply no speculation.
    std::optional<GitIgnoreProbeRaw> loadSidecar() const
    {
        std::optional<std::string> blob = pathguard::readRegularFileNoFollow( sidecarPath_ );
        if( !blob || blob->size() > sidecarHeader_.size() + kMaxIgnoreProbeBytes || !blob->starts_with( sidecarHeader_ ) )
        {
            return std::nullopt;
        }
        return GitIgnoreProbeRaw{ GitIgnoreProbeRaw::State::Answered, blob->substr( sidecarHeader_.size() ) };
    }

    const GitIgnoreProbeRaw& join()
    {
        fresh_ = pending_.get();   // a throw on the worker (allocation) surfaces here, where the synchronous probe threw
        if( fresh_->state == GitIgnoreProbeRaw::State::Answered && ( !speculation_ || !( *speculation_ == *fresh_ ) ) )
        {
            if( !quality::atomicWriteFile( sidecarPath_, sidecarHeader_ + fresh_->bytes ) )
            {
                DISCLOSE( Diagnostics::answerUnchanged, "this call used git's own ignore answer; only the next call's speculation is not saved",
                          "ingest: the ignore-probe sidecar could not be written — the next call waits for git, as before" );
            }
        }
        else if( fresh_->state != GitIgnoreProbeRaw::State::Answered && speculation_ )
        {
            os::unlink( sidecarPath_.c_str() );   // git stopped answering here: a stale answer must not be speculated on again
        }
        return *fresh_;
    }

    bool                              sidecarEnabled_ = false;
    std::string                       sidecarPath_;
    std::string                       sidecarHeader_;
    std::future<GitIgnoreProbeRaw>    pending_;
    std::optional<GitIgnoreProbeRaw>  speculation_;
    std::optional<GitIgnoreProbeRaw>  fresh_;
};

// Sorted-vector membership. A binary search over a contiguous, already-sorted vector beats a hash map at
// these sizes and costs no allocation, and — unlike a HashMap — has no iteration order that could reach
// output (the G2 container rule's standing caveat).
//
// WHERE THE CALLER MUST TEST IT, because the ordering is the contract. The FILE test runs AFTER the
// extension classification and the --exclude match (the same reason recordPreSizeDrop's header gives for
// its own two): `ignored` then only ever describes a file that would OTHERWISE HAVE BEEN INDEXED, which is
// what lets the header's accounting invariant carry it — indexed= + oversize= + excluded= + ignored= = the
// population the crawl enumerated. The ONE earlier consult is recordPreSizeDrop's unsupported-ext branch,
// which asks the same predicate before it records a row and records NOTHING when the answer is yes: that
// class is served by grep's aux scan, so unsupported_ext=/unindexed= describe the population grep actually
// reads, and an ignored file of an unindexed extension is counted in neither class (its header has the
// measured leak). The DIRECTORY test runs after the built-in denylist for the mirror reason: ignoredDirs=
// then counts only the subtrees no rule this build already carried had pruned.
bool pathInIgnoreSet( const std::vector<std::string>& sorted, std::string_view rel ) noexcept
{
    // lower_bound + the explicit found-check, not a binary_search one-liner: svLess because libstdc++'s
    // string_view::_S_compare computes n1 - n2 in size_type and the wrap aborts the Linux G1 leg on the
    // first prefix-equal, length-differing probe (#343 — `.git` against `.github/…`); the lower_bound
    // shape because --quality-delta files a third `binary_search( …, svLess )` membership wrapper as a
    // duplication clone of docparse's and externalnames' (measured: gating, tokens=35). Found ⟺ the
    // first not-less element is not greater: svLess is the same total order operator< defines, so the
    // vector sorted under operator< above stays sorted under this (infra/sortutil.h's contract).
    const auto it = rw::sortutil::lowerBound( sorted.begin(), sorted.end(), rel, rw::sortutil::svLess );
    return it != sorted.end() && !rw::sortutil::svLess( rel, *it );
}

// §N6-C — the probe AND the mode it implies, as one decision, so collectSources reads the answer instead
// of computing it. One fork per root, paid only for a directory root the walk actually opened: the probe
// is worthless on a single-file root and must not be charged to a root the walk already refused.
// `speculation` (ingest()'s, see IgnoreProbeSpeculation) lets the git process run beside the walk; without one the probe
// runs here, on this thread, as it always did.
GitIgnoreSet probeIgnoreSet( const char* rootDir, bool respectGitignore, IgnoreMode& modeOut, IgnoreProbeSpeculation* speculation,
                             const std::string& rootReal )
{
    if( !respectGitignore )
    {
        return {};   // modeOut was already set to Off by the caller, before any early return could skip it
    }
    PROFILE_SCOPE_DESCRIBE( "ingest: crawl (git ignore probe)" );
    GitIgnoreSet set = speculation != nullptr ? speculation->setFor( rootDir, rootReal ) : collectGitIgnored( rootDir );
    modeOut = set.available ? IgnoreMode::Git : set.rootIgnored ? IgnoreMode::RootIgnored : IgnoreMode::Unavailable;
    return set;
}

// ── M1: TRACKED BUILD DIRECTORIES ARE SOURCE ─────────────────────────────────────────────────────────────
//
// kCrawlSkipDirs prunes build/ by NAME, a guess that it holds generated output. git can falsify it: a build/ whose files
// git TRACKS is committed source (bat's build/ is its Cargo build script; LP1 measured all 5 gold functions of one DEV
// task under it, missed by the name prune, on page 1 once it was renamed). So the walk enters such a directory when git
// tracks files under it and keeps pruning it otherwise — and inside it indexes ONLY the files git tracks: the guess was
// falsified for those, not for whatever a build left beside them (CrawlSkips::untrackedBuild counts the rest).
// kTrackedBuildOutputDirs (ingest.h) says why build/ alone, with the GA3 numbers.
//
// ONE git child per root, never one per directory, and only when it can matter: the walk meets a build/ that git's ignore
// answer did not already collapse whole (an ignored directory holds nothing tracked — `--directory` never collapses a
// directory with a tracked path in it), so this repository's own ignored build/ never asks. The answer is every tracked
// path under any build/ (`:(glob)**/build/**`, relative to the root as the walk's own paths are): kept as the file list
// the untracked test reads, and folded to the directories it proves (nested ones too: tracked `a/build/x.rs` admits
// `a/build`).
//
// The INDEX becomes an input of the walk, so the probe tells the warm snapshot (TreeCapture::gitIndexRead), which then
// watches the index's signature — under --no-ignore too, where no ignore probe ran to make it watch. Under --no-ignore a
// tracked build/ is entered the same way and every file in it is indexed (the flag stops filtering; it never lifted the
// built-in denylist, so an UNTRACKED build/ stays pruned there as before). A non-git root and a git that cannot answer
// keep the name prune. A materialized commit tree is decided without git (ingest.h CrawlTreeAllTracked).
struct TrackedBuildDirs
{
    bool                     asked     = false;   // the probe has run for this walk (its answer, good or bad, stands)
    bool                     available = false;   // git answered; `dirs` and `files` are authoritative
    std::vector<std::string> dirs;                // root-relative, NO trailing '/', sorted, unique
    std::vector<std::string> files;               // the tracked files under them, root-relative, sorted
    enum class DisclosureWhy : std::uint8_t
    {
        GitNotRunnable,
        ProbeFailed,
        ProbeOverCeiling,
    };
    void disclose( DisclosureWhy ) noexcept
    {
        available = false;   // the name prune stands: never index a directory git was not heard to vouch for
    }
};

// The -z listing → its files, and the directories they prove tracked: every '/'-terminated prefix whose LAST component is
// a kTrackedBuildOutputDirs name.
inline void readTrackedListing( std::string_view listing, TrackedBuildDirs& out )
{
    for( std::size_t i = 0; i < listing.size(); )
    {
        const std::size_t nul = std::min( listing.find( '\0', i ), listing.size() );
        const std::string_view ent = listing.substr( i, nul - i );
        i = nul + 1;
        for( std::size_t from = 0, slash = ent.find( '/' ); slash != std::string_view::npos; from = slash + 1, slash = ent.find( '/', from ) )
        {
            if( isTrackedBuildOutputName( ent.substr( from, slash - from ) ) )
            {
                out.dirs.emplace_back( ent.substr( 0, slash ) );
            }
        }
        if( !ent.empty() )
        {
            out.files.emplace_back( ent );
        }
    }
    std::sort( out.dirs.begin(), out.dirs.end() );
    out.dirs.erase( std::unique( out.dirs.begin(), out.dirs.end() ), out.dirs.end() );
    std::sort( out.files.begin(), out.files.end() );
}

inline TrackedBuildDirs collectTrackedBuildDirs( const char* rootDir )
{
    PROFILE_SCOPE_DESCRIBE( "ingest: crawl (git tracked-build-dir probe, one per root, only when a build/ is met)" );
    TrackedBuildDirs out;
    out.asked = true;
    std::string args = "-z --";
    for( const std::string_view name : kTrackedBuildOutputDirs )
    {
        args += " " + shSingleQuote( ":(glob)**/" + std::string( name ) + "/**" );
    }
    const GitIgnoreProbeRaw raw = runGitLsFiles( rootDir, args );
    switch( raw.state )
    {
        case GitIgnoreProbeRaw::State::NotGit:        // not produced by runGitLsFiles; the name prune stands
        case GitIgnoreProbeRaw::State::NotRunnable:
        {
            DISCLOSE( out, TrackedBuildDirs::DisclosureWhy::GitNotRunnable, "ingest: cannot run git for the tracked-build-dir probe — build/ stays pruned" );
            return out;
        }
        case GitIgnoreProbeRaw::State::Failed:
        {
            DISCLOSE( out, TrackedBuildDirs::DisclosureWhy::ProbeFailed, "ingest: the tracked-build-dir probe exited non-zero — build/ stays pruned" );
            return out;
        }
        case GitIgnoreProbeRaw::State::OverCeiling:
        {
            DISCLOSE( out, TrackedBuildDirs::DisclosureWhy::ProbeOverCeiling, "ingest: the tracked-build-dir probe exceeded its byte ceiling — build/ stays pruned" );
            return out;
        }
        case GitIgnoreProbeRaw::State::Answered:
        {
            break;
        }
    }
    readTrackedListing( raw.bytes, out );
    out.available = true;
    return out;
}

// The walk's two M1 questions. prunes(): is directory `name` pruned by the built-in denylist? A build/ git tracks files
// under is not (TrackedBuildDirs' header). untracked(): is this file inside such a directory without being tracked itself
// (default mode only; --no-ignore and a commit tree index everything they enter)? `rel` is the walk's LAZY root-relative
// spelling, stringified only for a build/ directory, or for a file once a tracked build/ has been entered at all.
// How the walk runs, as CrawlNamePrune reads it: a materialized commit tree (every file tracked), whether git's ignore rules
// are honoured (false under --no-ignore), and the warm snapshot's capture, told when the probe reads the index
// (TreeCapture::gitIndexRead; null records nothing).
struct CrawlNameMode
{
    bool                   allTracked       = false;
    bool                   respectGitignore = true;
    warmsnap::TreeCapture* seen             = nullptr;
};

class CrawlNamePrune
{
public:
    CrawlNamePrune( const char* rootDir, const GitIgnoreSet& ignoreSet, CrawlNameMode mode ) noexcept
        : rootDir_( rootDir ), ignoreSet_( ignoreSet ), respectGitignore_( mode.respectGitignore ), allTracked_( mode.allTracked ), seen_( mode.seen ) {}

    template< typename RelFn >
    bool prunes( std::string_view name, RelFn&& rel )
    {
        return isSkippedCrawlDir( name ) && !( isTrackedBuildOutputName( name ) && tracked( rel() ) );
    }

    template< typename RelFn >
    bool untracked( RelFn&& rel ) const
    {
        if( !respectGitignore_ || allTracked_ || !probe_.available || probe_.dirs.empty() )
        {
            return false;
        }
        const std::string_view r = rel();
        bool inside = false;
        for( std::size_t slash = r.find( '/' ); slash != std::string_view::npos && !inside; slash = r.find( '/', slash + 1 ) )
        {
            inside = pathInIgnoreSet( probe_.dirs, r.substr( 0, slash ) );
        }
        return inside && !pathInIgnoreSet( probe_.files, r );
    }

private:
    bool tracked( std::string_view rel )
    {
        if( allTracked_ )
        {
            return true;   // a materialized commit tree: every file is tracked (ingest.h CrawlTreeAllTracked)
        }
        const bool gitAnswers = respectGitignore_ ? ignoreSet_.available && !pathInIgnoreSet( ignoreSet_.dirs, rel ) : underGit();
        if( !gitAnswers )
        {
            return false;  // no git (the name prune stands), or git ignored this directory whole (nothing under it is tracked)
        }
        if( !probe_.asked )
        {
            probe_ = collectTrackedBuildDirs( rootDir_ );
            if( seen_ != nullptr )
            {
                seen_->gitIndexRead();
            }
        }
        return probe_.available && pathInIgnoreSet( probe_.dirs, rel );
    }

    bool underGit()   // --no-ignore ran no ignore probe, so the root's git-ness is asked here, once, without a git child
    {
        if( underGit_ == 0 )
        {
            underGit_ = underGitRoot( rootDir_ ) ? 1 : 2;
        }
        return underGit_ == 1;
    }

    const char*            rootDir_;
    const GitIgnoreSet&    ignoreSet_;
    bool                   respectGitignore_;
    bool                   allTracked_;
    warmsnap::TreeCapture* seen_;
    TrackedBuildDirs       probe_;
    std::uint8_t           underGit_ = 0;   // 0 not asked, 1 yes, 2 no
};

// The drops git's answers decide, tested AFTER the extension and the --exclude match (pathInIgnoreSet's header has why): a
// file git's ignore rules cover (§N6-C), then (M1) an untracked file inside a build/ the walk entered only because git
// tracks files under it — so untrackedBuild, like ignored, counts only what would OTHERWISE HAVE BEEN INDEXED. True when
// the file was dropped and recorded.
template< typename PathFn, typename IgnoredFn, typename RelFn >
bool recordGitDrop( CrawlSkips& skips, const CrawlNamePrune& namePrune, const std::string& ext, const fs::directory_entry& entry,
                    PathFn&& fullPath, IgnoredFn&& ignored, RelFn&& rel )
{
    if( ignored() )
    {
        recordCrawlDrop( skips.ignored, skips.ignoredFiles, fullPath(), ext, entry );
        return true;
    }
    if( namePrune.untracked( rel ) )
    {
        recordCrawlDrop( skips.untrackedBuild, skips.untrackedBuildFiles, fullPath(), ext, entry );
        return true;
    }
    return false;
}

// §L1/§N6-C — WHY the walk stopped at this directory, recorded. Contents are UNKNOWN past here whichever
// rule stopped us, but WHICH rule is itself the disclosure, so the three classes carry three counters
// (CrawlSkips::excludedDirs / ::ignoredDirs / ::prunedDirs). `excluded` is the only user-driven prune;
// `ignoredDir` is the repository's own declaration; everything else that reaches here is built-in policy
// (kCrawlSkipDirs, or the CMakeCache.txt build-output sentinel). The ignore class is ROWED as well as
// counted: a pruned subtree's contents are unknown, but its PATH is the one fact a reader chasing a
// vanished symbol needs, and it costs one capped row per subtree.
// #478 gap 3: is this pruned directory a real package (pip's `operations/build`)? An ALLOWLIST of two proven facts: the name is a
// build-output name the denylist guesses at, not a vendoring or tool name, and the directory holds its own __init__.py. A
// setuptools `build/lib/pkg/` has none at its top; `vendor/` and `third_party/` are vendored whatever they hold.
inline bool isPrunedPythonPackage( const fs::directory_entry& entry )
{
    static constexpr std::string_view kBuildOutputNames[] = { "build", "dist", "out", "target", "captures" };
    const std::string name = entry.path().filename().string();
    if( std::find( std::begin( kBuildOutputNames ), std::end( kBuildOutputNames ), std::string_view( name ) ) == std::end( kBuildOutputNames ) )
    {
        return false;
    }
    std::error_code ec;
    return fs::is_regular_file( entry.path() / "__init__.py", ec );
}

template< typename PathFn >
void recordDirPrune( CrawlSkips& skips, bool excluded, bool ignoredDir, const fs::directory_entry& entry, PathFn&& fullPath )
{
    if( excluded )        { ++skips.excludedDirs;  return; }
    if( ignoredDir )      { recordCrawlDrop( skips.ignoredDirRows, skips.ignoredDirs, fullPath(), {}, entry );  return; }
    if( isPrunedPythonPackage( entry ) )
    {
        recordCrawlDrop( skips.prunedPackageRows, skips.prunedPackages, fullPath(), {}, entry );
    }
    else if( skips.prunedDirRows.size() < kMaxSkipRowsPerClass )
    {
        skips.prunedDirRows.push_back( { fullPath(), 0ull, std::string() } );
    }
    ++skips.prunedDirs;
}

// §L1: establish the ordering contract on everything the crawl collected out of order. The row vectors
// sort by path; the extension histogram comes out of a HashMap, whose iteration order is an implementation
// detail, so it sorts by count DESC then extension ASC. That last one matters more than usual: it rides
// the DEFAULT map header, where an order that depended on hash iteration would be a determinism bug.
void finalizeCrawlSkips( CrawlSkips& skips, const HashMap<std::string, std::uint64_t>& extTally )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/crawl: finalize skip rows" );
    const auto byPath = []( const SkippedFile& a, const SkippedFile& b ) noexcept { return a.path < b.path; };
    std::sort( skips.excluded.begin(), skips.excluded.end(), byPath );
    std::sort( skips.unsupported.begin(), skips.unsupported.end(), byPath );
    std::sort( skips.unindexedCode.begin(), skips.unindexedCode.end(), byPath );   // audit 1227 fix round 2, same contract
    std::sort( skips.ignored.begin(), skips.ignored.end(), byPath );               // §N6-C, same contract
    std::sort( skips.ignoredDirRows.begin(), skips.ignoredDirRows.end(), byPath ); // §N6-C, same contract
    std::sort( skips.prunedDirRows.begin(), skips.prunedDirRows.end(), byPath );   // #478 gap 3, same contract
    std::sort( skips.prunedPackageRows.begin(), skips.prunedPackageRows.end(), byPath );
    std::sort( skips.escaped.begin(), skips.escaped.end(), byPath );               // §SEC1, same contract
    std::sort( skips.untrackedBuild.begin(), skips.untrackedBuild.end(), byPath ); // M1, same contract
    std::sort( skips.extensionless.begin(), skips.extensionless.end(), byPath );   // θ11: was a heap on (depth, path)
    skips.unindexedExts.reserve( extTally.size() );
    for( const auto& [ ext, count ] : extTally )
    {
        skips.unindexedExts.push_back( { ext, count } );
    }
    std::sort( skips.unindexedExts.begin(), skips.unindexedExts.end(), lessUnindexedExt );
}

// §L1: the same walk now also reports the OTHER two ways a file leaves the corpus — an --exclude hit and
// an extension with no grammar — plus the unindexed-extension histogram the map header rolls up. Nothing
// new is dropped here: every one of those files was already absent, it was merely absent ANONYMOUSLY, so
// `--skipped` could answer "oversize=0" on a tree it had passed over wholesale. See model.h::CrawlSkips.
struct CrawlResult
{
    std::vector<std::string>     paths;
    std::vector<SkippedOversize> skipped;
    CrawlSkips                   skips;
};

// The crawl's directory walk in a DETERMINISTIC order: pre-order, each directory's entries visited in byte order of
// their file name. fs::recursive_directory_iterator yields the filesystem's own readdir order (ext4: hash order, tmpfs:
// creation order, APFS: neither, measured), and the memory guard stops the walk after N entries — so WHICH files survive a cut
// depended on the filesystem: the same tree under the same limit answered from different corpora (notfound-on-cut; CI
// memguardcheck B6b on ubuntu only). Sorting the finished list afterwards cannot fix that, the cut is already made.
// Same surface as the iterator the loop used (*it, it->, disable_recursion_pending, increment(ec), != end): symlinked
// directories are not entered (recursive_directory_iterator's default), a directory that cannot be opened is skipped,
// and a directory's entries are held (sorted) only while it is being walked, so a pruned subtree is never listed.
// `dir`'s entries in file-name byte order; empty when it cannot be opened (ec says why) or has none. An error part-way keeps
// the entries read so far.
inline std::vector<fs::directory_entry> sortedDirEntries( const fs::path& dir, fs::directory_options opts, std::error_code& ec )
{
    std::vector<fs::directory_entry> entries;
    for( fs::directory_iterator it( dir, opts, ec ), last; !ec && it != last; it.increment( ec ) )
    {
        entries.push_back( *it );
    }
    if( !entries.empty() )
    {
        ec.clear();
    }
    // the whole native path, not filename(): every entry here shares `dir` + separator as a prefix, so the order is the file-name
    // order and a comparison allocates nothing (filename() builds a path per call)
    std::sort( entries.begin(), entries.end(), []( const fs::directory_entry& a, const fs::directory_entry& b )
               { return a.path().native() < b.path().native(); } );
    return entries;
}

class SortedDirWalk
{
public:
    SortedDirWalk( const fs::path& root, fs::directory_options opts, std::error_code& ec ) : opts_( opts ) { push( root, ec ); }
    [[nodiscard]] bool atEnd() const noexcept { return levels_.empty(); }
    [[nodiscard]] const fs::directory_entry& operator*() const noexcept { return levels_.back().entries[ levels_.back().next ]; }
    [[nodiscard]] const fs::directory_entry* operator->() const noexcept { return &**this; }
    void disable_recursion_pending() noexcept { recurse_ = false; }
    // the next entry: the current directory's first child when it is a real directory and not pruned, else its next sibling
    void increment( std::error_code& ec )
    {
        ec.clear();
        if( levels_.empty() )
        {
            return;
        }
        const bool descend = recurse_;
        recurse_           = true;
        std::error_code tec;
        if( descend && ( **this ).is_directory( tec ) && !( **this ).is_symlink( tec ) && push( ( **this ).path(), tec ) )
        {
            return;
        }
        for( ++levels_.back().next; levels_.back().next == levels_.back().entries.size(); ++levels_.back().next )
        {
            levels_.pop_back();
            if( levels_.empty() )
            {
                return;
            }
        }
    }

private:
    struct Level
    {
        std::vector<fs::directory_entry> entries;
        std::size_t                      next = 0;
    };
    bool push( fs::path dir, std::error_code& ec )   // by value: `dir` may name an entry of a level that growing levels_ moves
    {
        Level level{ sortedDirEntries( dir, opts_, ec ), 0 };
        const bool any = !level.entries.empty();
        if( any )
        {
            levels_.push_back( std::move( level ) );
        }
        return any;
    }
    fs::directory_options opts_;
    std::vector<Level>    levels_;
    bool                  recurse_ = true;
};

// #350: `memWatch` (null = unguarded) is consulted once per directory entry — memguard::Watch decides how rarely it
// actually measures — and a stop ends the walk where it is. What was seen so far is sorted and returned exactly as a
// finished walk's list is, and the walk itself is in SortedDirWalk's order, so a partial corpus is a deterministic one; ingest() discloses the stop.
// Which directories hold `.txt` documents, by the nearest Sphinx conf.py at or above them, up to the crawl root. Found by
// structure: the path of the directory plays no part. Asked only when the walk meets a `.txt`, and memoized per directory,
// so a tree with no `.txt` pays nothing and one with many pays one stat per directory that holds them, plus its ancestors
// once. A conf.py past kMaxSphinxConfBytes or not a regular file is not read and says nothing: such a `.txt` stays in
// `unindexed=`, which is the disclosure.
class SphinxTxtRoots
{
public:
    // A trailing '/' on the root stops the walk at the root all the same: the walk reads a directory's conf.py before it
    // compares that directory to the root, so the root's own conf.py is always read.
    explicit SphinxTxtRoots( std::string root ) : root_( std::move( root ) ) {}

    bool declares( const std::string& dir )
    {
        if( const auto hit = memo_.find( dir ); hit != memo_.end() )
        {
            return hit->second != 0;
        }
        bool answer = false;
        switch( readConf( dir ) )
        {
            case docparse::SphinxTxt::Declared: answer = true; break;
            case docparse::SphinxTxt::Refused:  answer = false; break;
            case docparse::SphinxTxt::Unknown:
            {
                const std::size_t slash = dir.find_last_of( '/' );
                if( dir != root_ && dir.size() > root_.size() && slash != std::string::npos )
                {
                    answer = declares( dir.substr( 0, slash ) );   // depth bounded by the path, memoized
                }
                break;
            }
        }
        memo_.try_emplace( dir, answer ? char( 1 ) : char( 0 ) );
        return answer;
    }

private:
    static constexpr std::uintmax_t kMaxSphinxConfBytes = 256u * 1024u;

    static docparse::SphinxTxt readConf( const std::string& dir )
    {
        std::error_code ec;
        const fs::path  conf   = fs::path( dir ) / "conf.py";
        const auto      status = fs::symlink_status( conf, ec );
        if( ec || status.type() != fs::file_type::regular )
        {
            return docparse::SphinxTxt::Unknown;
        }
        const std::uintmax_t size = fs::file_size( conf, ec );
        if( ec || !VALIDATE( size <= kMaxSphinxConfBytes, "a conf.py past the read bound says nothing about its .txt files" ) )
        {
            return docparse::SphinxTxt::Unknown;
        }
        const std::optional<std::string> text = docparse::detail::readWholeFile( conf.string() );
        return text ? docparse::sphinxConfDeclaresTxt( *text ) : docparse::SphinxTxt::Unknown;
    }

    std::string                root_;
    HashMap<std::string, char> memo_;
};

CrawlResult collectSources( const char* rootDir, const std::vector<std::string>& excludeSubstr,
                            std::size_t maxFileBytes, std::string_view excludeLabel = {}, bool respectGitignore = true,
                            memguard::Watch* memWatch = nullptr, IgnoreProbeSpeculation* ignoreSpeculation = nullptr,
                            warmsnap::TreeCapture* capture = nullptr )
{
    // `capture` (the warm snapshot's, warmsnap.h): every path this walk LOOKS at is handed over, so a later run can tell
    // from their stat signatures alone that the walk would answer the same. A walk a replay cannot stand for says so.
    warmsnap::TreeCapture  nobody;                                          // off: every seen.* call below is a test and a return
    warmsnap::TreeCapture& seen = capture != nullptr ? *capture : nobody;
    std::vector<std::string>     out;
    std::vector<SkippedOversize> skipped;
    CrawlSkips                   skips;
    HashMap<std::string, std::uint64_t> extTally;   // unindexed source/text-looking ext -> file count

    // §N6-C: the mode is set before ANY early return, so a single-file root, an unopenable root and a
    // refused probe all report what was consulted rather than inheriting a default that implies more.
    skips.ignoreMode = respectGitignore ? IgnoreMode::Unavailable : IgnoreMode::Off;

    std::error_code ec;
    fs::path root = fs::path( rootDir );

    // §SEC1 — the boundary, canonicalized ONCE for the whole walk (ingest.h carries the rule and the reasons).
    // Computed before the single-file branch because that branch is its own boundary: a user who names a file
    // directly has selected it, and realpath'ing the root makes the file trivially inside itself.
    const std::string rootReal = canonicalCrawlRoot( rootDir == nullptr ? std::string_view{} : std::string_view( rootDir ) );

    // If the root is a regular file, index just that one file instead of refusing.
    if( fs::is_regular_file( root, ec ) && !ec )
    {
        seen.unreplayable();   // a single-file root has no walk to replay
        // Process this single file through the same validation pipeline as directory walk would.
        const std::string name = root.filename().string();
        if( !isDenylistedName( name ) )
        {
            const std::string ext = lowerExtensionOf( name );
            // Check if extension is supported (source language or doc format).
            if( lookupLang( ext ) != nullptr || docparse::isDocExtension( ext ) )
            {
                const std::uintmax_t sz = fs::file_size( root, ec );
                if( !ec && sz <= maxFileBytes )
                {
                    out.push_back( rootDir );
                }
                else if( !ec && sz > maxFileBytes )
                {
                    skipped.push_back( { rootDir, sz, maxFileBytes } );
                }
            }
            else if( !isNonTextExtension( ext ) )
            {
                ++extTally[ ext ];
            }
        }
        ec.clear();
        return { std::move( out ), std::move( skipped ), std::move( skips ) };
    }

    // Otherwise treat root as a directory.
    auto opts = fs::directory_options::skip_permission_denied;
    SortedDirWalk it( root, opts, ec );
    if( ec )
    {
        DISCLOSE( "ingest: cannot open root directory — empty result" );
        seen.unreplayable();
        return { std::move( out ), std::move( skipped ), std::move( skips ) };
    }

    const GitIgnoreSet ignoreSet = probeIgnoreSet( rootDir, respectGitignore, skips.ignoreMode, ignoreSpeculation, rootReal );   // §N6-C
    SphinxTxtRoots     sphinxTxtRoots( os::program_path( root ) );
    seen.root( os::program_path( root ) );
    CrawlNamePrune     namePrune( rootDir, ignoreSet, { tlCrawlTreeAllTracked, respectGitignore, &seen } );   // M1; the scope is read on this thread

    {
        PROFILE_SCOPE_DESCRIBE( "ingest/crawl: directory walk (stat + classify)" );
        std::uint64_t entryCount = 0;
        for( ; !it.atEnd(); it.increment( ec ) )
        {
            if( memWatch != nullptr && memWatch->crawlShouldStop( entryCount++ ) )
            {
                seen.unreplayable();
                break;   // #350: the memory guard's crawl line — ingest() records the stop from the watch
            }
            if( ec )
            {
                seen.unreplayable();
                ec.clear();
                continue;
            }

            const fs::path& p = it->path();
            std::string     full;
            const auto fullPath = [ & ]() -> const std::string&
            {
                if( full.empty() )
                {
                    full = os::program_path( p );   // the logical path the model carries: '/' on every platform
                }
                return full;
            };

            // user --exclude substrings prune dirs and drop files (vendored/generated trees). #228/A1: match
            // against the ROOT-RELATIVE spelling (relForHash), never the raw typed path — an absolute or
            // trailing-slash root spelling must not let an --exclude substring hit the checkout location
            // above the root (the same defect class rootRelPath fixes for the index-builder seams). Multi-root
            // (A12): match against the LABELED spelling so one excludes list applies uniformly across roots.
            bool excluded = false;
            if( !excludeSubstr.empty() )
            {
                std::string             labeledBuf;
                const std::string_view  rel       = relForHash( fullPath(), rootDir );
                std::string_view        matchPath = rel;
                if( !excludeLabel.empty() )
                {
                    labeledBuf.assign( excludeLabel );
                    if( !rel.empty() ) { labeledBuf.push_back( '/' );  labeledBuf.append( rel ); }
                    matchPath = labeledBuf;
                }
                for( const std::string& ex : excludeSubstr )
                {
                    if( !ex.empty() && matchPath.find( ex ) != std::string_view::npos ) { excluded = true; break; }
                }
            }

            // prune noise/vendor/build subtrees entirely (a .gitignore-lite default denylist)
            if( it->is_directory( ec ) )
            {
                seen.entry( *it, fullPath, /*follow=*/0 );
                // The denylist itself now lives in ingest.h (kCrawlSkipDirs / isSkippedCrawlDir) so darkflags.h's
                // CMake walk prunes exactly the same subtrees — see the note there.
                bool skip = excluded;
                if( !skip )
                {
                    // M1: a build-output NAME is a guess; git tracking files under it falsifies the guess (CrawlNamePrune).
                    skip = namePrune.prunes( p.filename().string(), [ & ] { return relForHash( fullPath(), rootDir ); } );
                }
                // skip any dir that contains a CMakeCache.txt — it's a build output tree
                if( !skip )
                {
                    const fs::path cache_sentinel = p / "CMakeCache.txt";
                    if( fs::exists( cache_sentinel, ec ) )
                    {
                        skip = true;
                    }
                    ec.clear();
                }
                // §N6-C: the ignore rule is tested LAST, so ignoredDirs= counts only the subtrees no rule this
                // build already carried had pruned — every existing counter keeps the meaning it had, and the
                // new one is exactly "what honouring .gitignore additionally removed".
                bool ignoredDir = false;
                if( !skip && ignoreSet.available )
                {
                    ignoredDir = pathInIgnoreSet( ignoreSet.dirs, relForHash( fullPath(), rootDir ) );
                    skip       = ignoredDir;
                }
                if( skip )
                {
                    it.disable_recursion_pending();
                    seen.ignoredDir( ignoredDir, fullPath );
                    recordDirPrune( skips, excluded, ignoredDir, *it, fullPath );   // §L1/§N6-C: see its header
                }
                continue;
            }

            seen.entry( *it, fullPath, /*follow=*/1 );
            if( !it->is_regular_file( ec ) )
            {
                continue;
            }

            const std::string name = p.filename().string();
            if( isDenylistedName( name ) )
            {
                continue;
            }

            // §SEC1 — THE CRAWL BOUNDARY, and it is tested BEFORE the extension is classified. Order is the
            // contract here exactly as it is for the two drops below, but for a different reason: the
            // unsupported-ext class is READ AND SERVED by grep's aux scan (search.h grepCollectAux), so a
            // boundary test placed after the classification leaves a `.txt` link to an out-of-root file
            // serving its bytes through --grep with every other arm of the fix green. Measured; it is arm 5
            // of test/crawlescapecheck.sh. After isDenylistedName for the mirror reason the other tests sit
            // where they do: this class then holds only files that would OTHERWISE HAVE BEEN READ.
            //
            // `is_symlink()` reads the cached readdir type, so the cost of this line on a symlink-free tree
            // is a branch; only a symlink pays the realpath inside crawlPathStaysInRoot.
            const bool isLink = it->is_symlink( ec );
            ec.clear();
            if( isLink && !crawlPathStaysInRoot( fullPath(), rootReal ) )
            {
                recordRootEscape( skips, fullPath(), lowerExtensionOf( name ) );
                continue;
            }

            // extension must be a known source language OR a doc format (P1-B: notebooks/html/csv are collected
            // like code so they get a fileId; they're skipped by the tree-sitter parse loop and handled in the
            // doc post-pass instead). Use the filename here so rejected regular files do not pay to stringify the
            // full path; materialize the full path only after the extension survives.
            //
            // §N6-C: the repository's own verdict on this file, ONE lazy predicate shared by the two sites that
            // ask it — the lookup stringifies the path (relForHash over fullPath), so it is evaluated only where
            // a class actually consults it, never for a binary asset or an --exclude'd file. False under
            // --no-ignore, on a non-git root, and when git could not answer (ignoreSet.available).
            const auto ignored = [ & ]() -> bool
            {
                return ignoreSet.available && pathInIgnoreSet( ignoreSet.files, relForHash( fullPath(), rootDir ) );
            };

            // §L1: the two NON-SIZE drops are classified and recorded together (recordPreSizeDrop) — see its
            // header for why the tests must run in that order, why the unsupported-ext class alone consults the
            // ignore verdict BEFORE it records a row, and why none of it is written inline here.
            const std::string ext         = lowerExtensionOf( name );
            const bool        declaredDoc = ext == ".txt" && !excluded && sphinxTxtRoots.declares( os::program_path( p.parent_path() ) );
            if( recordPreSizeDrop( skips, extTally, ext, excluded, declaredDoc, *it, fullPath, ignored ) )
            {
                continue;
            }

            // §N6-C: AFTER the extension and the --exclude match — see pathInIgnoreSet's header for the ordering; M1's
            // untracked-in-build/ class right after it (recordGitDrop).
            if( recordGitDrop( skips, namePrune, ext, *it, fullPath, ignored, [ & ] { return relForHash( fullPath(), rootDir ); } ) )
            {
                continue;
            }

            const std::uintmax_t sz = it->file_size( ec );
            if( ec || sz > maxFileBytes )
            {
                if( !ec && sz > maxFileBytes )
                {
                    // §P0.5d: a size drop is reportable, not invisible — path + size + the ceiling that dropped it
                    skipped.push_back( { fullPath(), std::uint64_t( sz ), std::uint64_t( maxFileBytes ) } );
                }
                ec.clear();
                continue;
            }

            // JSON-lane ceiling (see kMaxJsonConfigBytes): big .json is data, not config — skip it before it
            // mints a symbol-table explosion. Applies only to the .json extension; --max-file-size does not
            // override it upward (config files this large do not exist; data files this large are the hazard).
            //
            // §B13.1: COUNTED, exactly like the generic size drop 8 lines above. Both are "an otherwise-indexable
            // file the crawl dropped for exceeding a size ceiling", which is what skipped_oversize means, and the
            // two are mutually exclusive BY CONSTRUCTION — the generic ceiling is tested first, so a .json over
            // both ceilings is counted once, there — which is why one list serves both and no file is counted
            // twice. Uncounted, this drop broke the header's own accounting invariant
            // (files= + skipped_oversize= = the candidate population the crawl considered): on this repo the
            // DEFAULT map reported files=866 with the attribute absent (implying 866) while --max-file-size=256K
            // reported files=861 + skipped_oversize=8 = 869. Three files — the >256 KB .json under
            // bench/locbench/ — vanished with no counter, no stderr and no legend clause, which is the exact
            // class skipped_oversize exists to kill. The ceiling itself is deliberately NOT lifted here: it is a
            // content-class guard (data vs config) that merely uses size as its proxy, so letting a SIZE flag
            // override it would trade a disclosure defect for a corpus one.
            if( sz > kMaxJsonConfigBytes && ext == ".json" )
            {
                skipped.push_back( { fullPath(), std::uint64_t( sz ), std::uint64_t( kMaxJsonConfigBytes ) } );
                continue;
            }

            // YAML-lane ceiling (see kMaxYamlConfigBytes): the same hazard class as .json — a machine-written
            // DATA population behind a config extension — at YAML's own measured calibration: 512 KB, because
            // JSON's 256 KB would drop real hand-maintained config (NeMo's 293 KB cicd-main.yml). Counted in
            // skipped_oversize exactly like its two siblings above, for the same accounting invariant.
            if( sz > kMaxYamlConfigBytes && ( ext == ".yml" || ext == ".yaml" ) )
            {
                skipped.push_back( { fullPath(), std::uint64_t( sz ), std::uint64_t( kMaxYamlConfigBytes ) } );
                continue;
            }

            // binary sniff: the parse pool's looksBinary() already guards against binary content;
            // removing the crawl-time sniff here avoids 3 syscalls × N files on every warm run
            // (Win 3 from PERF.md). Any binary file that slips through produces zero defs/refs and
            // is invisible in the ranked map; its phantom fileId has no downstream effect.
            out.push_back( fullPath() );
        }
    }

    // LOAD-BEARING: lexicographic (byte-order) sort fixes node-id assignment run-to-run.
    std::sort( out.begin(), out.end() );
    // Same discipline for the drop list: collection order is the filesystem's, so sort before it can
    // reach output (--skipped rows are emitted in this order).
    std::sort( skipped.begin(), skipped.end(),
               []( const SkippedOversize& a, const SkippedOversize& b ) noexcept { return a.path < b.path; } );
    finalizeCrawlSkips( skips, extTally );   // §L1: the two new row classes + the extension histogram
    return { std::move( out ), std::move( skipped ), std::move( skips ) };
}

// ---- read a file's bytes (false when it cannot be opened, sized or read in full) ----
// Deliberately an out-parameter, unlike docparse::detail::readWholeFile: the parse pool and the AST-query pass
// each hand in one worker-local buffer and reuse it for every file they read, so its capacity carries over.
//
// The stream is OWNED (rw::OwnedFile), so every return closes it. It used to be a raw FILE* closed inside
// `( got == want ) && ( std::fclose( fp ) == 0 )`, which short-circuited past the close on every short read: a
// file truncated between the size probe and the read leaked one descriptor per read, per re-ingest of a long-lived
// server, until nothing more could be opened and every later file dropped out of the answer with exit 0.
bool readFile( const std::string& path, std::string& out )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/readFile: fopen+read whole file" );

    OwnedFile fp = openOwnedFile( path.c_str(), "rb" );
    if( !fp )
    {
        return false;
    }

    if( std::fseek( fp.file, 0, SEEK_END ) != 0 )
    {
        return false;
    }
    const long len = std::ftell( fp.file );
    if( len < 0 || std::fseek( fp.file, 0, SEEK_SET ) != 0 )
    {
        return false;
    }

    out.resize( static_cast<std::size_t>( len ) );
    const std::size_t want = out.size();
    const std::size_t got  = want == 0 ? 0 : std::fread( out.data(), 1, want, fp.file );
    const bool        closedOk = fp.close();
    if( got != want || !closedOk )
    {
        out.clear();
        return false;
    }
    return true;
}

// The first `maxBytes` of a file, into `out` for the same reason as readFile: each prewarm hash worker reuses one
// header-prefix buffer for every file it probes.
bool readFilePrefix( const std::string& path, std::string& out, std::size_t maxBytes )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/readFilePrefix: fopen+read prefix" );

    OwnedFile fp = openOwnedFile( path.c_str(), "rb" );
    if( !fp )
    {
        return false;
    }

    out.resize( maxBytes );
    const std::size_t got      = maxBytes == 0 ? 0 : std::fread( out.data(), 1, maxBytes, fp.file );
    const bool        readOk   = std::ferror( fp.file ) == 0 && ( got > 0 || std::feof( fp.file ) != 0 );
    const bool        closedOk = fp.close();
    if( !readOk || !closedOk )
    {
        out.clear();
        return false;
    }
    out.resize( got );
    return true;
}

// ---- A4-P7 stat-gate helpers: (size,mtime,ctime) probe + cache-write wall clock ----
// The warm-run shortcut trusts a cached parse WITHOUT reading/hashing the file when its size AND mtime
// AND ctime still match the cache, and the cached mtime is not "racy" (see saveCache/kCacheVersion).
//
// WHY ctime IS THE THIRD FIELD AND NOT A CONTENT HASH (card A3 follow-up, docs/EVALS.md). (size, mtime)
// alone leaves one hole, and it is reachable by ordinary tools rather than only by an attacker: an editor
// that preserves mtime, a `git checkout` of an older revision, a `cp -p`/`touch -r` restore, all paired
// with an edit that happens to keep the byte length. The gate then trusts a file whose content changed
// and the answer is silently stale — reproduced on argv, and now gated (statgatecheck (b2),
// freshnesscheck arms 6/7). The obvious fix, re-hashing every stat-equal file, is the whole warm path:
// on the common no-change run EVERY file is stat-equal, so it degenerates to a whole-tree re-read and
// deletes the reason the gate exists.
//
// st_ctime — inode CHANGE time on POSIX, not creation time — closes it for free. It moves on any write to
// the file AND on the utimes() that performs the mtime restore, and POSIX exposes no interface for setting
// it: an unprivileged process cannot put it back. It costs no syscall here, because this ::stat already
// returns it. What it does NOT cover: a caller who can move the system clock backward, raw block-device
// manipulation, and a filesystem that maintains no distinct ctime (FAT/exFAT, some SMB mounts) — there the
// gate degrades to exactly the pre-ctime behaviour, which is why the racy rule below is KEPT, not replaced.
//
// GRANULARITY: both timestamps carry whatever the platform/filesystem exposes — APFS and ext4 give true
// nanoseconds, HFS+/some network mounts only whole seconds (the sub-ns field reads 0). The racy-git
// rule makes coarse granularity SAFE rather than merely lossy: any file whose mtime lands in the same
// granule as the cache write is force-re-hashed, so a same-granule post-hash edit can never be trusted.
struct StatInfo { long long mtimeNs; long long sizeBytes; long long ctimeNs; };   // all -1 if the path cannot be stat'd
inline StatInfo statSizeTimes( const std::string& path ) noexcept
{
    os::stat_t st;
    if( os::stat( path.c_str(), &st ) != 0 )
    {
        return { -1, -1, -1 };
    }
    // saturatingNanoseconds (infra/statclock.h): a timestamp past 2262 overflowed the plain product — undefined
    // behaviour in release and an abort under the sanitizer build, on any ext4/XFS/tmpfs file or tar restore
    // carrying one. os::st_mtim/st_ctim already abstract the field name (Darwin st_mtimespec vs POSIX st_mtim,
    // whole-second fallback elsewhere), so no platform switch is needed at this call site.
    const long long m = saturatingNanoseconds( os::st_mtim( st ) );
    const long long c = saturatingNanoseconds( os::st_ctim( st ) );
    return { m, (long long)st.st_size, c };
}

// L1 (Linux runtime probe) — what KIND of thing is at `path`? The cache seams need all three answers, so
// this is a tri-state and not a bool: absent is a silent miss, regular is the only usable shape, and
// anything else (directory, fifo, socket, device) is an unexpected shape worth disclosing once.
//
// The platform split it exists for: `fopen( "<a directory>", "rb" )` FAILS on macOS and SUCCEEDS on
// Linux/glibc. readFile above then fseek/ftell's that directory handle, gets a nonsense length, and
// `out.resize()`s to it — the Ubuntu probe measured `--cache=<existing directory>` dying with
// std::bad_alloc → SIGABRT (exit 134) where the same argument on macOS took the quiet cold-parse path.
// A cache blob is a REGULAR file by construction (saveCache renames one into place), so every other shape
// is the same self-healing "corrupt cache" state, on every platform.
//
// Checked BEFORE the open, never after: a FIFO at the path would BLOCK inside fopen( "rb" ) until a writer
// appeared, which no post-open fstat can undo. Race-wise it is advisory only — a path that changes shape
// between this stat and the open still lands in a degrade path, because a degrade path is all a cache miss
// has. ::stat, not ::lstat: a symlink TO a regular file is a legitimate cache blob.
enum class PathShape : std::uint8_t { Absent, RegularFile, Other };

inline PathShape shapeOfPath( const std::string& path ) noexcept
{
    os::stat_t st;
    const bool  isStatable = os::stat( path.c_str(), &st ) == 0;
    return !isStatable ? PathShape::Absent : ( S_ISREG( st.st_mode ) ? PathShape::RegularFile : PathShape::Other );
}

// The READ seam's use of it, named so loadCache reads as one decision instead of three lines of shape
// analysis. Absent stays silent (the ordinary cold-start miss); an odd shape is disclosed here, once, from
// the one site that knows the read is what got refused.
inline bool isReadableCacheBlob( const std::string& path ) noexcept
{
    const PathShape shape = shapeOfPath( path );
    if( shape == PathShape::Other )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "a rejected cache is rebuilt from source: this run parses and answers byte-identically",
                  "ingest: cache path is not a regular file (directory/device/fifo) — cache treated as corrupt (full reparse)" );
    }
    return shape == PathShape::RegularFile;
}

// Wall-clock now in ns since the Unix epoch — the SAME clock domain as st_mtime, so the racy-rule
// comparison (cached file mtime >= cache-blob write time ⇒ re-hash) is meaningful across the two.
inline long long wallClockNs() noexcept
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::system_clock::now().time_since_epoch() ).count();
}

// ---- the tags-query string per language, embedded in the executable at configure time ----
std::string_view queryFor( std::string_view querySub ) noexcept
{
    return embedded_queries::queryFor( querySub );
}

// ---- the COMPILED tags query per grammar, built ONCE and shared read-only across worker threads ----
// ts_query_new (query *compilation*) is far costlier than parsing and depends only on (grammar, tags.scm) —
// compiling it per file wasted ~80% of cold-parse CPU (measured). Compile once per grammar; workers fetch
// the shared immutable TSQuery* and create only a cheap per-thread TSQueryCursor. INVARIANT: the cache is
// written ONLY by ingest()'s prewarm (which compiles the present grammars in parallel into locals, then
// installs here single-threaded after the join), so the parse-pool workers only READ it — lock-free.
//
// OWNERSHIP (N2). The cache is the SOLE owner of every TSQuery it holds; every other holder — the parse
// pool, captureTagsFacts — only borrows the raw pointer for the length of a call, which is why ownership
// lives in the CONTAINER and not in the entries (a per-entry move-only guard would have to survive the
// map's rehash-and-move for no benefit). Same shape as ParserGuard/TreeGuard below: a struct whose
// destructor frees the tree-sitter object it holds.
//
// Before this struct existed there was no owner at all. The install loop in ingest() deletes a DISPLACED
// query on an in-process re-ingest (A652/A4-F16), which bounds growth in a long-lived MCP server, but the
// queries finally resident in the map were never freed: the map's own destructor drops the pointers at
// exit and the blocks go unreachable. Real LeakSanitizer — Linux only, absent from Apple clang, and
// therefore invisible on this repo's whole history of macOS runs — reports exactly that:
//   Direct leak of 672 B in 3 objects:  ts_malloc_default -> ts_query_new (query.c:2995)
//                                       -> compileQueryStandalone (ingest.cpp) -> ingest thread lambda
// fired by the cachefuzzcheck arms whose cache is unusable (/dev/null, a directory at the cache path), i.e.
// exactly the arms that take the L1 guard's full-reparse route and therefore compile every grammar cold.
// A suppression would have been the wrong tool: lsan_suppressions.txt exists for tree-sitter's INTERNED,
// never-freed data, and these are ordinary per-run allocations with a well-defined lifetime.
struct CompiledQueryCache
{
    HashMap<const TSLanguage*, TSQuery*> byGrammar;   // grammar → compiled query (owned)

    CompiledQueryCache()                                       = default;
    CompiledQueryCache( const CompiledQueryCache& )            = delete;
    CompiledQueryCache& operator=( const CompiledQueryCache& ) = delete;

    // Only ever runs at process teardown, single-threaded, after every parse pool has joined. Each entry is
    // a distinct query (the compile set is deduplicated BY GRAMMAR, so no two keys can alias one TSQuery)
    // and a displaced entry is deleted at the moment it is overwritten, never left in the map — so nothing
    // here can be a second delete of the same pointer.
    ~CompiledQueryCache()
    {
        for( const auto& entry : byGrammar )
        {
            if( entry.second != nullptr )
            {
                ts_query_delete( entry.second );
            }
        }
    }
};

HashMap<const TSLanguage*, TSQuery*>& compiledQueryCache()
{
    static CompiledQueryCache cache;   // grammar → compiled query; owns every TSQuery it hands out
    return cache.byGrammar;
}

struct QueryReadyGate
{
    std::atomic<bool>*       isReady = nullptr;
    std::mutex*              mutex   = nullptr;
    std::condition_variable* cv      = nullptr;
};

void waitForQueryPrewarm( const QueryReadyGate* gate )
{
    if( gate == nullptr || gate->isReady == nullptr || gate->isReady->load( std::memory_order_acquire ) )
    {
        return;
    }

    std::unique_lock<std::mutex> lock( *gate->mutex );
    gate->cv->wait( lock, [ gate ]() { return gate->isReady->load( std::memory_order_acquire ); } );
}

// Compile one grammar's tags query WITHOUT touching the shared cache. Pure (ts_query_new is a per-query
// allocation reading immutable inputs), so it is safe to run concurrently for DISTINCT grammars. The
// configure-generated query table is immutable read-only data. The caller installs the compiled result.
TSQuery* compileQueryStandalone( const LangEntry& le )
{
    if( le.grammar == nullptr )
    {
        return nullptr;                                  // markdown — no grammar/query
    }
    const std::string_view scm = queryFor( le.querySub );
    if( scm.empty() )
    {
        return nullptr;
    }
    std::uint32_t errOff  = 0;
    TSQueryError  errType = TSQueryErrorNone;
    TSQuery*      q       = ts_query_new( le.grammar(), scm.data(), static_cast<std::uint32_t>( scm.size() ), &errOff, &errType );
    if( q == nullptr )
    {
        rw::emitTo( stderr, "[ripwire] tags.scm compile error for {} at byte {} (err {}) — skipping language\n",
                      std::string( le.querySub ).c_str(), errOff, (int)errType );
    }
    return q;
}

// ---- the [grammar][field] TSFieldId table, filled ONCE per grammar (src/infra/fieldid.h) ----
// Same shape and same invariant as the compiled-query cache above: written single-threaded before any
// parse worker exists, read lock-free per AST node afterwards. It warms EVERY grammar the table can
// name rather than the crawl's miss set, for two reasons. First, the miss set is empty on a fully-warm
// run, and the AST walks that read this table are not: --slice, --lint and the preprocessor reader parse
// outside the tags prewarm entirely. Second, the cost is a fixed few hundred microseconds — 23 grammars
// x 41 field names, each one linear-scan resolved ONCE — against a per-AST-node saving, so paying it for
// a grammar the run never uses is cheaper than reasoning about which runs need which.
//
// The function-local static is what makes it idempotent and thread-safe at the seam (ingest() can be
// re-entered in a long-lived MCP server); rw::warmFieldIds itself is neither, which is why nothing else
// may call it. Gate: test/fieldidcheck.sh arm E-warm.
// A 65th extension row must be a compile error, not a run that silently keeps the by-name path: the row
// count bounds the DISTINCT grammar count the loop below registers, so this assert bounds the registry.
static_assert( kLangTable.size() <= kFieldIdCapacity,
               "kLangTable has more rows than rw::kFieldIdCapacity — raise the capacity in src/infra/fieldid.h" );

inline void warmFieldIdTable()
{
    static const bool warmed = []()
    {
        for( const LangEntry& le : kLangTable )
        {
            if( le.grammar != nullptr )
            {
                warmFieldIds( le.grammar() );      // nullptr-safe and idempotent; markdown rows have no grammar
            }
        }
        return true;
    }();
    (void) warmed;
}

TSQuery* compiledQueryFor( const LangEntry& le )
{
    if( le.grammar == nullptr )
    {
        return nullptr;                                  // markdown — no grammar/query
    }
    const TSLanguage* lang  = le.grammar();
    auto&             cache = compiledQueryCache();
    if( const auto it = cache.find( lang ); it != cache.end() )
    {
        return it->second;
    }

    // not prewarmed — a transient readFile failure can make the prewarm miss-detection skip a grammar the
    // pool later needs. Compiling here would WRITE the shared cache from a worker thread (data race on the
    // non-thread-safe map). Degrade instead: nullptr, which captureTagsFacts discloses into the file's
    // ExtractShortfall (an extract-partial --skipped row, and no cache record, so the next run re-extracts).
    return nullptr;
}
}   // namespace — ingest_crawl.h section of ingest.cpp

}   // namespace rw
